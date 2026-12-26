/* SPDX-License-Identifier: GPL-3.0-only */
/* @mwp title: Text Editor+ */
/* @mwp abi: 4 */
/* @mwp ring3 */
/* editplus.c -- a notepad with a live preview of Markdown and LaTeX (markup.h). Buttons: New, Open, Save, View (edit / preview / both), MD or TeX
 * (chosen by the file's ending: .tex is LaTeX). Typing is ASCII; a file with other text (Hangul) is shown and kept as it is. */
#include "miniwin.h"
#include "markup.h"

#define CAP 24000
#define ROWS 3000
#define BAR 18
#define STATUS 14

enum { V_BOTH, V_EDIT, V_VIEW, V_COUNT };
enum { ASK_NONE, ASK_OPEN, ASK_SAVE };

typedef struct {
    char text[CAP + 1], path[96], input[96], msg[64];
    int len, cur, top, row[ROWS], rows, view, latex, ask, dirty, scroll, confirm, sure;
    int ox, clip_top, clip_bottom;
    unsigned char w[128];
} ed_t;

/* 9 x 11 bitmaps, one bit per pixel, in the order of the SY_ list */
static const unsigned short glyph[SY_COUNT][11] = {
    {0,0,0,0x0D2,0x12C,0x108,0x108,0x12C,0x0D2,0,0},           /* alpha */
    {0x038,0x044,0x044,0x078,0x044,0x042,0x042,0x07C,0x040,0x040,0x040},
    {0,0,0,0x082,0x044,0x028,0x028,0x010,0x010,0x010,0},
    {0x038,0x040,0x030,0x018,0x024,0x042,0x042,0x024,0x018,0,0},
    {0,0,0,0x038,0x040,0x040,0x038,0x040,0x040,0x038,0},
    {0x038,0x044,0x082,0x082,0x0FE,0x082,0x082,0x044,0x038,0,0},
    {0x040,0x020,0x010,0x010,0x028,0x028,0x044,0x044,0x082,0,0},
    {0,0,0,0x084,0x084,0x084,0x08C,0x0F6,0x080,0x080,0x080},
    {0,0,0,0x1FE,0x048,0x048,0x048,0x048,0x08C,0,0},
    {0,0,0,0x07E,0x090,0x108,0x108,0x090,0x060,0,0},
    {0,0x010,0x010,0x07C,0x092,0x092,0x092,0x07C,0x010,0x010,0},
    {0,0,0,0x044,0x082,0x092,0x092,0x092,0x06C,0,0},
    {0x1FE,0x102,0x080,0x040,0x020,0x040,0x080,0x102,0x1FE,0,0},  /* Sigma */
    {0x010,0x028,0x028,0x044,0x044,0x082,0x082,0x102,0x1FE,0,0},
    {0x07C,0x082,0x082,0x082,0x082,0x044,0x028,0x028,0x0EE,0,0},
    {0x1FF,0x081,0x040,0x020,0x010,0x020,0x040,0x081,0x1FF,0,0},  /* sum */
    {0x00C,0x012,0x010,0x010,0x010,0x010,0x010,0x010,0x010,0x090,0x060},
    {0,0,0,0x0C6,0x129,0x111,0x129,0x0C6,0,0,0},                  /* infinity */
    {0x006,0x018,0x060,0x180,0x060,0x018,0x006,0,0x1FE,0,0},
    {0x180,0x060,0x018,0x006,0x018,0x060,0x180,0,0x1FE,0,0},
    {0,0,0x008,0x1FE,0x020,0x1FE,0x080,0,0,0,0},
    {0,0,0x082,0x044,0x028,0x010,0x028,0x044,0x082,0,0},
    {0,0,0x010,0x010,0,0x1FE,0,0x010,0x010,0,0},
    {0,0x010,0x010,0x1FE,0x010,0x010,0,0x1FE,0,0,0},
    {0,0,0x010,0x008,0x1FC,0x008,0x010,0,0,0,0},
    {0,0,0,0,0x030,0x030,0,0,0,0,0},
};

static int slen(const char *s) { int n = 0; while (s[n]) n++; return n; }
static void scopy(char *d, const char *s, int cap) { int i = 0; while (s[i] && i + 1 < cap) { d[i] = s[i]; i++; } d[i] = 0; }
static int step(const ed_t *e, int i) { i++; while (i < e->len && ((unsigned char)e->text[i] & 0xC0) == 0x80) i++; return i; }
static int back(const ed_t *e, int i) { i--; while (i > 0 && ((unsigned char)e->text[i] & 0xC0) == 0x80) i--; return i < 0 ? 0 : i; }

/* pixels of len bytes; ASCII from the table, anything else asked from the system once per character */
static int width(const ed_t *e, const char *s, int len) {
    int w = 0;
    for (int i = 0; i < len; ) {
        unsigned char c = (unsigned char)s[i];
        if (c < 128) { w += c >= 32 ? e->w[c] : 0; i++; continue; }
        char one[5]; int k = 0;
        do { one[k++] = s[i++]; } while (i < len && k < 4 && ((unsigned char)s[i] & 0xC0) == 0x80);
        one[k] = 0; w += sys.text_width(one);
    }
    return w;
}

static void draw_text(int x, int y, const char *s, int len, u32 color) {
    char part[96];
    while (len > 0) {
        int n = len < 95 ? len : 95;
        if (n < len) while (n > 1 && ((unsigned char)s[n] & 0xC0) == 0x80) n--;
        for (int i = 0; i < n; i++) part[i] = (unsigned char)s[i] < 32 ? ' ' : s[i];
        part[n] = 0;
        mw_text(x, y, part, color);
        x += sys.text_width(part); s += n; len -= n;
    }
}

/* the preview's callbacks; nothing outside clip_top..clip_bottom is drawn */
static int seen(const ed_t *e, int y) { return y > e->clip_top - 6 && y + 11 < e->clip_bottom; }
static int p_width(void *c, const char *s, int len, int style) { return width(c, s, len) + (style & MK_BOLD ? 1 : 0); }
static void p_text(void *c, int x, int y, const char *s, int len, int style) {
    ed_t *e = c;
    if (!seen(e, y)) return;
    u32 col = sys.theme_color(MW_TH_FIELD_TEXT);
    if (style & (MK_HEAD | MK_LINK)) col = sys.theme_color(MW_TH_ACCENT);
    if (style & MK_QUOTE) col = sys.theme_color(MW_TH_SHADOW);
    if (style & MK_CODE) sys.fill_rect(x, y - 1, width(e, s, len), MK_LINE - 1, sys.theme_color(MW_TH_FACE));
    if (style & MK_CODE) col = sys.theme_color(MW_TH_TEXT);
    draw_text(x, y, s, len, col);
    if (style & MK_BOLD) draw_text(x + 1, y, s, len, col);
    if (style & (MK_LINK | MK_ITALIC) && len > 1) sys.fill_rect(x, y + 11, width(e, s, len), 1, col);
}
static void p_symbol(void *c, int x, int y, int sym) {
    ed_t *e = c;
    if (!seen(e, y) || sym < 0 || sym >= SY_COUNT) return;
    u32 col = sys.theme_color(MW_TH_FIELD_TEXT);
    for (int r = 0; r < 11; r++) for (int b = 0; b < 9; b++) if (glyph[sym][r] & (0x100 >> b)) sys.fill_rect(x + b, y + r, 1, 1, col);
}
static void p_line(void *c, int x, int y, int w) {
    ed_t *e = c;
    if (y > e->clip_top && y < e->clip_bottom) sys.fill_rect(x, y, w, 1, sys.theme_color(MW_TH_SHADOW));
}

/* splits the text into the rows the edit pane shows, `room` pixels wide */
static void wrap(ed_t *e, int room) {
    int i = 0, x = 0;
    e->rows = 1; e->row[0] = 0;
    while (i < e->len && e->rows < ROWS) {
        int j = step(e, i);
        if (e->text[i] == '\n') { e->row[e->rows++] = j; x = 0; i = j; continue; }
        int w = width(e, e->text + i, j - i);
        if (x + w > room && x) { e->row[e->rows++] = i; x = 0; }
        x += w; i = j;
    }
}
static int row_of(const ed_t *e, int at) { int r = 0; while (r + 1 < e->rows && e->row[r + 1] <= at) r++; return r; }

/* the byte of row r that is nearest to x pixels */
static int at_x(const ed_t *e, int r, int x) {
    int i = e->row[r], end = r + 1 < e->rows ? e->row[r + 1] : e->len, acc = 0;
    while (i < end && e->text[i] != '\n') {
        int j = step(e, i), w = width(e, e->text + i, j - i);
        if (acc + w / 2 >= x) break;
        acc += w; i = j;
    }
    return i;
}

static void put(ed_t *e, char c) {
    if (e->len >= CAP) { scopy(e->msg, "the file is full", sizeof e->msg); return; }
    for (int i = e->len; i > e->cur; i--) e->text[i] = e->text[i - 1];
    e->text[e->cur++] = c; e->len++; e->dirty = 1;
}
static void cut(ed_t *e, int from, int to) {
    for (int i = to; i < e->len; i++) e->text[from + i - to] = e->text[i];
    e->len -= to - from; e->cur = from; e->dirty = 1;
}

static void kind_from_path(ed_t *e) { int n = slen(e->path); e->latex = n > 4 && e->path[n - 4] == '.' && e->path[n - 3] == 't' && e->path[n - 2] == 'e' && e->path[n - 1] == 'x'; }

static void load(ed_t *e, const char *path) {
    int n = sys.file_read(path, e->text, CAP);
    if (n < 0) { scopy(e->msg, "cannot open it (missing, or over 23 KB)", sizeof e->msg); return; }
    int k = 0;
    for (int i = 0; i < n; i++) if (e->text[i] != '\r') e->text[k++] = e->text[i];
    e->len = k; e->cur = 0; e->top = 0; e->scroll = 0; e->dirty = 0;
    scopy(e->path, path, sizeof e->path); kind_from_path(e);
    scopy(e->msg, "opened", sizeof e->msg);
}
static void save(ed_t *e, const char *path) {
    int r = sys.file_write(path, e->text, (u32)e->len);
    if (r != 0) { scopy(e->msg, "cannot save: ", sizeof e->msg); scopy(e->msg + 13, sys.err_text(r), (int)sizeof e->msg - 13); return; }
    scopy(e->path, path, sizeof e->path); kind_from_path(e); e->dirty = 0;
    scopy(e->msg, "saved", sizeof e->msg);
}

static const char *const sample =
    "# Text Editor+\n\nType on the left, **see** the *result* on the right.\n\n- `Open` and `Save` take a path\n- a `.tex` file is read as LaTeX\n\n"
    "Maths: $E = mc^2$, $\\alpha + \\beta \\leq \\pi$\n\n$$\\sum_{i=1}^{n} i = \\frac{n(n+1)}{2}$$\n";

static const char *const view_name[V_COUNT] = { "Both", "Edit", "View" };

static void draw(ed_t *e) {
    int W = (int)sys.screen_w, H = (int)sys.screen_h, top = BAR, bottom = H - STATUS;
    int edit_w = e->view == V_EDIT ? W : e->view == V_BOTH ? W / 2 : 0;
    sys.fill_rect(0, 0, W, H, sys.theme_color(MW_TH_FIELD));
    if (edit_w) {
        wrap(e, edit_w - 12);
        int visible = (bottom - top - 4) / MK_LINE, cr = row_of(e, e->cur);
        if (visible < 1) visible = 1;
        if (cr < e->top) e->top = cr;
        if (cr >= e->top + visible) e->top = cr - visible + 1;
        for (int r = e->top; r < e->rows && r < e->top + visible; r++) {
            int a = e->row[r], b = r + 1 < e->rows ? e->row[r + 1] : e->len, y = top + 3 + (r - e->top) * MK_LINE;
            if (b > a && e->text[b - 1] == '\n') b--;
            draw_text(4, y, e->text + a, b - a, sys.theme_color(MW_TH_FIELD_TEXT));
            if (r == cr && !e->ask) sys.fill_rect(4 + width(e, e->text + a, e->cur - a), y - 1, 1, 13, sys.theme_color(MW_TH_FIELD_TEXT));
        }
    }
    if (e->view != V_EDIT) {
        mk_out_t o = { p_width, p_text, p_symbol, p_line, e };
        int left = edit_w + 8;
        if (edit_w) sys.fill_rect(edit_w, top, 1, bottom - top, sys.theme_color(MW_TH_SHADOW));
        e->clip_top = top; e->clip_bottom = bottom;
        mk_render(&o, e->text, e->len, e->latex, left, W - 8, top + 4 - e->scroll);
    }
    sys.fill_rect(0, 0, W, BAR, sys.theme_color(MW_TH_FACE));
    if (e->ask) {
        const char *what = e->ask == ASK_OPEN ? "Open: " : "Save as: ";
        mw_text(4, 3, what, sys.theme_color(MW_TH_TEXT));
        int x = 4 + sys.text_width(what);
        mw_text(x, 3, e->input, sys.theme_color(MW_TH_TEXT));
        sys.fill_rect(x + sys.text_width(e->input), 2, 1, 13, sys.theme_color(MW_TH_TEXT));
    } else {
        const char *const label[5] = { "New", "Open", "Save", view_name[e->view], e->latex ? "TeX" : "MD" };
        for (int i = 0; i < 5; i++) sys.button(2 + i * 46, 1, 44, 16, label[i], 0);
    }
    sys.fill_rect(0, bottom, W, STATUS, sys.theme_color(MW_TH_FACE));
    draw_text(4, bottom + 2, e->path, slen(e->path), sys.theme_color(MW_TH_TEXT));
    if (e->dirty) mw_text(8 + sys.text_width(e->path), bottom + 2, "*", sys.theme_color(MW_TH_TEXT));
    mw_text(W - 6 - sys.text_width(e->msg), bottom + 2, e->msg, sys.theme_color(MW_TH_TEXT));
    sys.present();
}

/* New and Open throw the text away: with unsaved changes they must be asked twice */
static int may_drop(ed_t *e, int what) {
    if (!e->dirty || e->sure == what) { e->sure = 0; return 1; }
    e->sure = what; scopy(e->msg, "not saved: click again to drop it", sizeof e->msg);
    return 0;
}

static void button(ed_t *e, int i) {
    if (i == 0 && may_drop(e, 1)) { e->len = e->cur = e->top = e->scroll = e->dirty = 0; scopy(e->path, "/home/docs/note.md", sizeof e->path); kind_from_path(e); e->msg[0] = 0; }
    if (i == 1 && may_drop(e, 2)) { e->ask = ASK_OPEN; scopy(e->input, e->path, sizeof e->input); }
    if (i == 2) { e->ask = ASK_SAVE; scopy(e->input, e->path, sizeof e->input); }
    if (i == 3) { e->view = (e->view + 1) % V_COUNT; e->scroll = 0; }
    if (i == 4) { e->latex = !e->latex; e->scroll = 0; }
}

static void key(ed_t *e, int k) {
    if (e->ask) {
        int n = slen(e->input);
        if (k == MW_KEY_ESC) e->ask = ASK_NONE;
        else if (k == MW_KEY_ENTER || k == '\r') { if (e->ask == ASK_OPEN) load(e, e->input); else save(e, e->input); e->ask = ASK_NONE; }
        else if (k == MW_KEY_BACKSPACE && n) e->input[n - 1] = 0;
        else if (k >= 32 && k < 127 && n + 1 < (int)sizeof e->input) { e->input[n] = (char)k; e->input[n + 1] = 0; }
        return;
    }
    e->msg[0] = 0; e->sure = 0;
    if (e->view == V_VIEW) {                                    /* reading: the arrows scroll */
        if (k == MW_KEY_DOWN) e->scroll += 3 * MK_LINE;
        if (k == MW_KEY_UP && (e->scroll -= 3 * MK_LINE) < 0) e->scroll = 0;
        return;
    }
    int r = row_of(e, e->cur);
    if (k == MW_KEY_LEFT && e->cur) e->cur = back(e, e->cur);
    else if (k == MW_KEY_RIGHT && e->cur < e->len) e->cur = step(e, e->cur);
    else if ((k == MW_KEY_UP && r) || (k == MW_KEY_DOWN && r + 1 < e->rows)) {
        int x = width(e, e->text + e->row[r], e->cur - e->row[r]);
        e->cur = at_x(e, r + (k == MW_KEY_UP ? -1 : 1), x);
    }
    else if (k == MW_KEY_HOME) e->cur = e->row[r];
    else if (k == MW_KEY_END) { int end = r + 1 < e->rows ? back(e, e->row[r + 1]) : e->len; e->cur = end; }
    else if (k == MW_KEY_BACKSPACE && e->cur) cut(e, back(e, e->cur), e->cur);
    else if (k == MW_KEY_DELETE && e->cur < e->len) cut(e, e->cur, step(e, e->cur));
    else if (k == MW_KEY_ENTER || k == '\r') put(e, '\n');
    else if (k == '\t') { put(e, ' '); put(e, ' '); }
    else if (k >= 32 && k < 127) put(e, (char)k);
    if (e->view == V_BOTH && e->rows > 1) {                     /* the preview follows the cursor, roughly */
        int far = row_of(e, e->cur), room = (int)sys.screen_h - BAR - STATUS;
        e->scroll = far * MK_LINE - room / 2; if (e->scroll < 0) e->scroll = 0;
    }
}

void mwp_entry(void) {
    ed_t *e = sys.mem_alloc(sizeof(ed_t));
    if (!e) return;
    for (int c = 32; c < 127; c++) { char one[2] = { (char)c, 0 }; e->w[c] = (unsigned char)sys.text_width(one); }
    scopy(e->path, "/home/docs/note.md", sizeof e->path);
    scopy(e->text, sample, CAP); e->len = slen(e->text);
    if (mw_windowed()) sys.set_size(560, 320);
    int W = 0, H = 0, held = 0, redraw = 1;
    for (;;) {
        if (W != (int)sys.screen_w || H != (int)sys.screen_h) { W = (int)sys.screen_w; H = (int)sys.screen_h; redraw = 1; }
        for (int k; (k = sys.key_poll()) != 0; redraw = 1) key(e, k);
        int mx, my, mb;
        if (sys.mouse_poll(&mx, &my, &mb)) {
            if ((mb & 1) && !held) {
                int edit_w = e->view == V_EDIT ? W : e->view == V_BOTH ? W / 2 : 0;
                if (!e->ask && my >= 1 && my < BAR && mx >= 2 && mx < 2 + 5 * 46) button(e, (mx - 2) / 46);
                else if (!e->ask && mx >= 0 && mx < edit_w && my >= BAR && my < H - STATUS) {
                    int r = e->top + (my - BAR - 3) / MK_LINE;
                    e->cur = at_x(e, r < 0 ? 0 : r >= e->rows ? e->rows - 1 : r, mx - 4);
                }
                redraw = 1;
            }
            held = mb & 1;
        }
        if (redraw) { draw(e); redraw = 0; }
        sys.sleep_ms(15);
    }
}
