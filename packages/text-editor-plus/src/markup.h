/* SPDX-License-Identifier: GPL-3.0-only */
/* markup.h -- lays out a useful subset of Markdown and of LaTeX. No MiniWin in here: it draws through the callbacks of mk_out_t, so test/host_test.c
 * can run it with AddressSanitizer. The text is not trusted (any file can be opened): every read is bounded by `n`, recursion by MK_DEPTH.
 *
 * Markdown: # headings, **bold**, *italic*, `code`, ``` fences, - and 1. lists, > quotes, ---, [text](url), $maths$ and $$maths$$.
 * LaTeX:    \title \section \subsection, \textbf \textit \emph \texttt, itemize / enumerate with \item, verbatim, % comments, $ $$ \[ \],
 *           \frac, \sqrt, ^ and _, Greek letters and common symbols. The preamble of a document (up to \begin{document}) is not shown. */
#ifndef MARKUP_H
#define MARKUP_H

#define MK_LINE 14                     /* height of a text line */
#define MK_DEPTH 6                     /* how deep {..} of maths and styles may nest */

enum { MK_PLAIN = 0, MK_BOLD = 1, MK_ITALIC = 2, MK_CODE = 4, MK_HEAD = 8, MK_QUOTE = 16, MK_LINK = 32 };
/* symbols the preview draws itself (order of the bitmaps in editplus.c) */
enum { SY_ALPHA, SY_BETA, SY_GAMMA, SY_DELTA, SY_EPSILON, SY_THETA, SY_LAMBDA, SY_MU, SY_PI, SY_SIGMA, SY_PHI, SY_OMEGA,
       SY_BIGSIGMA, SY_BIGDELTA, SY_BIGOMEGA, SY_SUM, SY_INT, SY_INF, SY_LE, SY_GE, SY_NE, SY_TIMES, SY_DIV, SY_PM, SY_TO, SY_CDOT, SY_COUNT };

typedef struct {
    int  (*width)(void *c, const char *s, int len, int style);                 /* pixels of len bytes (UTF-8) */
    void (*text)(void *c, int x, int y, const char *s, int len, int style);
    void (*symbol)(void *c, int x, int y, int sym);                            /* 9 pixels wide */
    void (*line)(void *c, int x, int y, int w);                                /* a horizontal rule */
    void *ctx;
} mk_out_t;

typedef struct { const mk_out_t *o; int left, right, x, y, quiet, drew; } mk_t;    /* quiet: measure, do not draw */

static int mk_is_alpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
static int mk_starts(const char *s, int n, const char *w) { int i = 0; for (; w[i]; i++) if (i >= n || s[i] != w[i]) return 0; return 1; }
static int mk_utf8(const char *s, int n) { int k = 1; while (k < n && k < 4 && ((unsigned char)s[k] & 0xC0) == 0x80) k++; return k; }

static void mk_newline(mk_t *m, int extra) { m->x = m->left; m->y += MK_LINE + extra; m->drew = 0; }

/* One unbreakable piece: wraps before it when it does not fit, then draws it dy pixels below the line. */
static void mk_put(mk_t *m, const char *s, int len, int style, int dy) {
    int w = m->o->width(m->o->ctx, s, len, style);
    if (m->x + w > m->right && m->x > m->left && !m->quiet) { mk_newline(m, 0); if (len == 1 && s[0] == ' ') return; }
    if (!m->quiet) m->o->text(m->o->ctx, m->x, m->y + dy, s, len, style);
    m->x += w; m->drew = 1;
}

static void mk_symbol(mk_t *m, int sym, int dy) {
    if (m->x + 10 > m->right && m->x > m->left && !m->quiet) mk_newline(m, 0);
    if (!m->quiet) m->o->symbol(m->o->ctx, m->x, m->y + dy, sym);
    m->x += 10; m->drew = 1;
}

/* s[0] == '{': the length up to and including its '}', or the whole rest when it is not closed. */
static int mk_group(const char *s, int n) {
    int depth = 0;
    for (int i = 0; i < n; i++) {
        if (s[i] == '\\' && i + 1 < n) { i++; continue; }
        if (s[i] == '{') depth++;
        else if (s[i] == '}' && !--depth) return i + 1;
    }
    return n;
}

static const char *const mk_names[SY_COUNT] = { "alpha", "beta", "gamma", "delta", "epsilon", "theta", "lambda", "mu", "pi", "sigma", "phi", "omega",
    "Sigma", "Delta", "Omega", "sum", "int", "infty", "le", "ge", "ne", "times", "div", "pm", "to", "cdot" };

static void mk_math(mk_t *m, const char *s, int n, int dy, int depth);

/* The argument of ^ _ \sqrt \frac at s: a group, a command or one character. Returns its length; *a and *an are what is inside. */
static int mk_arg(const char *s, int n, const char **a, int *an) {
    int skip = 0;
    while (skip < n && s[skip] == ' ') skip++;
    if (skip >= n) { *a = s; *an = 0; return skip; }
    if (s[skip] == '{') { int g = mk_group(s + skip, n - skip); *a = s + skip + 1; *an = g - 2 > 0 ? g - 2 : 0; return skip + g; }
    int k = 1;
    if (s[skip] == '\\') while (skip + k < n && mk_is_alpha(s[skip + k])) k++;
    else k = mk_utf8(s + skip, n - skip);
    *a = s + skip; *an = k; return skip + k;
}

static int mk_math_width(mk_t *m, const char *s, int n, int depth) {
    mk_t q = *m; q.quiet = 1; q.x = 0; q.left = 0;
    mk_math(&q, s, n, 0, depth);
    return q.x;
}

static void mk_math(mk_t *m, const char *s, int n, int dy, int depth) {
    if (depth > MK_DEPTH) return;
    int i = 0;
    while (i < n) {
        char c = s[i];
        const char *a; int an;
        if (c == '^' || c == '_') {
            i++; i += mk_arg(s + i, n - i, &a, &an);
            mk_math(m, a, an, dy + (c == '^' ? -4 : 4), depth + 1);
        } else if (c == '{') {
            int g = mk_group(s + i, n - i);
            mk_math(m, s + i + 1, g - 2 > 0 ? g - 2 : 0, dy, depth + 1); i += g;
        } else if (c == '\\' && i + 1 < n && mk_is_alpha(s[i + 1])) {
            int k = 1;
            while (i + k < n && mk_is_alpha(s[i + k])) k++;
            const char *w = s + i + 1; int wl = k - 1;
            i += k;
            if (wl == 4 && mk_starts(w, wl, "frac")) {
                const char *b; int bn;
                i += mk_arg(s + i, n - i, &a, &an); i += mk_arg(s + i, n - i, &b, &bn);
                int wa = mk_math_width(m, a, an, depth + 1), wb = mk_math_width(m, b, bn, depth + 1), w2 = (wa > wb ? wa : wb) + 4;
                if (m->x + w2 > m->right && m->x > m->left && !m->quiet) mk_newline(m, 0);
                int x0 = m->x, y0 = m->y;
                m->x = x0 + (w2 - wa) / 2; mk_math(m, a, an, dy - 7, depth + 1);
                m->x = x0 + (w2 - wb) / 2; m->y = y0; mk_math(m, b, bn, dy + 7, depth + 1);
                if (!m->quiet) m->o->line(m->o->ctx, x0, y0 + dy + 6, w2);
                m->y = y0; m->x = x0 + w2 + 2;
            } else if (wl == 4 && mk_starts(w, wl, "sqrt")) {
                i += mk_arg(s + i, n - i, &a, &an);
                mk_put(m, "V", 1, MK_PLAIN, dy);
                int x0 = m->x;
                mk_math(m, a, an, dy, depth + 1);
                if (!m->quiet && m->x > x0) m->o->line(m->o->ctx, x0 - 1, m->y + dy - 1, m->x - x0 + 1);
            } else {
                int sym = -1;
                for (int k2 = 0; k2 < SY_COUNT && sym < 0; k2++) { int l = 0; while (mk_names[k2][l]) l++; if (l == wl && mk_starts(w, wl, mk_names[k2])) sym = k2; }
                if (wl == 3 && mk_starts(w, wl, "leq")) sym = SY_LE;
                if (wl == 3 && mk_starts(w, wl, "geq")) sym = SY_GE;
                if (wl == 3 && mk_starts(w, wl, "neq")) sym = SY_NE;
                if (sym >= 0) mk_symbol(m, sym, dy);
                else if (!(wl == 4 && mk_starts(w, wl, "left")) && !(wl == 5 && mk_starts(w, wl, "right"))) mk_put(m, w, wl, MK_PLAIN, dy);   /* sin, log, lim ... */
            }
        } else if (c == '\\') { if (i + 1 < n) mk_put(m, s + i + 1, 1, MK_PLAIN, dy); i += 2; }
        else if (c == ' ' || c == '\n') { m->x += 3; i++; }
        else { int k = mk_utf8(s + i, n - i); mk_put(m, s + i, k, MK_ITALIC, dy); i += k; }
    }
}

/* A formula on its own lines, centred. */
static void mk_display(mk_t *m, const char *s, int n) {
    if (m->drew) mk_newline(m, 0);
    int w = mk_math_width(m, s, n, 0), room = m->right - m->left;
    m->y += 6; m->x = m->left + (w < room ? (room - w) / 2 : 0);
    mk_math(m, s, n, 0, 0);
    mk_newline(m, 8);
}

/* Running text of one Markdown line (or a span of it): styles, code, links, $maths$. */
static void mk_inline(mk_t *m, const char *s, int n, int style) {
    int i = 0;
    while (i < n) {
        char c = s[i];
        if (c == '*' && i + 1 < n && s[i + 1] == '*') { style ^= MK_BOLD; i += 2; }
        else if (c == '*') { style ^= MK_ITALIC; i++; }
        else if (c == '`') {
            int j = i + 1; while (j < n && s[j] != '`') j++;
            for (int k = i + 1; k < j; ) { int u = mk_utf8(s + k, j - k); mk_put(m, s + k, u, style | MK_CODE, 0); k += u; }
            i = j + 1;
        } else if (c == '$') {
            int j = i + 1; while (j < n && s[j] != '$') j++;
            if (j < n) { mk_math(m, s + i + 1, j - i - 1, 0, 0); i = j + 1; } else { mk_put(m, s + i, 1, style, 0); i++; }
        } else if (c == '[') {
            int j = i + 1; while (j < n && s[j] != ']') j++;
            if (j + 1 < n && s[j + 1] == '(') {
                int k = j + 2; while (k < n && s[k] != ')') k++;
                for (int t = i + 1; t < j; ) { int u = mk_utf8(s + t, j - t); mk_put(m, s + t, u, style | MK_LINK, 0); t += u; }
                i = k + 1;
            } else { mk_put(m, s + i, 1, style, 0); i++; }
        } else if (c == '\\' && i + 1 < n) { mk_put(m, s + i + 1, 1, style, 0); i += 2; }
        else if (c == ' ') { mk_put(m, " ", 1, style, 0); i++; }
        else {                                                  /* a word stays together */
            int j = i; while (j < n && s[j] != ' ' && s[j] != '*' && s[j] != '`' && s[j] != '$' && s[j] != '[' && s[j] != '\\') j++;
            if (j == i) j = i + 1;
            mk_put(m, s + i, j - i, style, 0); i = j;
        }
    }
}

static void mk_markdown(mk_t *m, const char *s, int n) {
    int i = 0, fence = 0;
    while (i < n) {
        int e = i; while (e < n && s[e] != '\n') e++;
        const char *l = s + i; int len = e - i;
        i = e + 1;
        if (mk_starts(l, len, "```")) { fence = !fence; continue; }
        if (fence) { if (len) mk_put(m, l, len, MK_CODE, 0); mk_newline(m, 0); continue; }
        if (!len) { if (m->drew) mk_newline(m, 0); m->y += 6; continue; }
        if (mk_starts(l, len, "$$")) {                          /* $$ on one line, or up to the next $$ */
            int a = (int)(l - s) + 2, b = a;
            while (b + 1 < n && !(s[b] == '$' && s[b + 1] == '$')) b++;
            if (b + 1 >= n) b = n;
            mk_display(m, s + a, b - a);
            i = b + 2; if (i < n && s[i] == '\n') i++;
            continue;
        }
        int h = 0; while (h < len && h < 6 && l[h] == '#') h++;
        if (h && h < len && l[h] == ' ') {
            if (m->drew) mk_newline(m, 0);
            m->y += 4; mk_inline(m, l + h + 1, len - h - 1, MK_HEAD | MK_BOLD); mk_newline(m, 0);
            if (h <= 2 && !m->quiet) m->o->line(m->o->ctx, m->left, m->y - 1, m->right - m->left);
            m->y += 4; continue;
        }
        if (len >= 3 && mk_starts(l, len, "---")) { if (m->drew) mk_newline(m, 0); if (!m->quiet) m->o->line(m->o->ctx, m->left, m->y + 5, m->right - m->left); mk_newline(m, 0); continue; }
        int ind = 0; while (ind < len && l[ind] == ' ') ind++;
        int num = ind; while (num < len && l[num] >= '0' && l[num] <= '9') num++;
        int old = m->left;
        if (ind + 1 < len && (l[ind] == '-' || l[ind] == '*' || l[ind] == '+') && l[ind + 1] == ' ') {
            if (m->drew) mk_newline(m, 0);
            m->left += 8 + ind * 6; m->x = m->left; mk_symbol(m, SY_CDOT, 0); m->left += 12; m->x = m->left;
            mk_inline(m, l + ind + 2, len - ind - 2, MK_PLAIN); mk_newline(m, 0);
        } else if (num > ind && num + 1 < len && l[num] == '.' && l[num + 1] == ' ') {
            if (m->drew) mk_newline(m, 0);
            m->left += 8 + ind * 6; m->x = m->left; mk_put(m, l + ind, num - ind + 1, MK_PLAIN, 0); m->x += 4; m->left = m->x;
            mk_inline(m, l + num + 2, len - num - 2, MK_PLAIN); mk_newline(m, 0);
        } else if (l[0] == '>') {
            if (m->drew) mk_newline(m, 0);
            m->left += 12; m->x = m->left;
            mk_inline(m, l + (len > 1 && l[1] == ' ' ? 2 : 1), len - (len > 1 && l[1] == ' ' ? 2 : 1), MK_QUOTE); mk_newline(m, 0);
        } else {                                                /* a paragraph: following lines join it */
            if (m->drew) mk_put(m, " ", 1, MK_PLAIN, 0);
            mk_inline(m, l, len, MK_PLAIN);
        }
        m->left = old; if (!m->drew) m->x = old;
    }
}

static void mk_latex_span(mk_t *m, const char *s, int n, int style, int depth, int *item) {
    if (depth > MK_DEPTH) return;
    int i = 0;
    while (i < n) {
        char c = s[i];
        if (c == '%') { while (i < n && s[i] != '\n') i++; }
        else if (c == '$') {
            int two = i + 1 < n && s[i + 1] == '$', a = i + 1 + two, b = a;
            while (b < n && s[b] != '$') b += s[b] == '\\' ? 2 : 1;
            if (b > n) b = n;
            if (two) mk_display(m, s + a, b - a); else mk_math(m, s + a, b - a, 0, 0);
            i = b + 1 + two;
        } else if (c == '\\' && i + 1 < n && s[i + 1] == '[') {
            int b = i + 2; while (b + 1 < n && !(s[b] == '\\' && s[b + 1] == ']')) b++;
            if (b + 1 >= n) b = n;
            mk_display(m, s + i + 2, b - i - 2 > 0 ? b - i - 2 : 0); i = b + 2;
        } else if (c == '\\' && i + 1 < n && s[i + 1] == '\\') { mk_newline(m, 0); i += 2; }
        else if (c == '\\' && i + 1 < n && mk_is_alpha(s[i + 1])) {
            int k = 1; while (i + k < n && mk_is_alpha(s[i + k])) k++;
            const char *w = s + i + 1; int wl = k - 1;
            i += k;
            if (i < n && s[i] == '*') i++;
            const char *a = s + i; int an = 0, used = 0;
            if (i < n && s[i] == '{') { used = mk_group(s + i, n - i); a = s + i + 1; an = used - 2 > 0 ? used - 2 : 0; }
#define IS(name) (wl == (int)sizeof(name) - 1 && mk_starts(w, wl, name))
            if (IS("section") || IS("title") || IS("subsection") || IS("subsubsection")) {
                if (m->drew) mk_newline(m, 0);
                m->y += 4; mk_latex_span(m, a, an, MK_HEAD | MK_BOLD, depth + 1, item); mk_newline(m, 0);
                if (IS("section") || IS("title")) { if (!m->quiet) m->o->line(m->o->ctx, m->left, m->y - 1, m->right - m->left); }
                m->y += 4; i += used;
            } else if (IS("textbf")) { mk_latex_span(m, a, an, style | MK_BOLD, depth + 1, item); i += used; }
            else if (IS("textit") || IS("emph")) { mk_latex_span(m, a, an, style | MK_ITALIC, depth + 1, item); i += used; }
            else if (IS("texttt")) { mk_latex_span(m, a, an, style | MK_CODE, depth + 1, item); i += used; }
            else if (IS("item")) {
                if (m->drew) mk_newline(m, 0);
                m->x = m->left;
                if (*item > 0) {
                    char num[5]; int v = (*item)++ % 1000, d = 0;
                    if (v >= 100) num[d++] = (char)('0' + v / 100);
                    if (v >= 10) num[d++] = (char)('0' + v / 10 % 10);
                    num[d++] = (char)('0' + v % 10); num[d++] = '.';
                    mk_put(m, num, d, MK_PLAIN, 0); m->x += 4;
                } else { mk_symbol(m, SY_CDOT, 0); m->x += 2; }
                while (i < n && s[i] == ' ') i++;
            } else if (IS("begin") || IS("end")) {
                int begin = IS("begin");
                i += used;
                if (an == 8 && mk_starts(a, an, "verbatim") && begin) {
                    if (i < n && s[i] == '\n') i++;
                    while (i < n && !mk_starts(s + i, n - i, "\\end{verbatim}")) {
                        int e = i; while (e < n && s[e] != '\n' && !mk_starts(s + e, n - e, "\\end{verbatim}")) e++;
                        if (m->drew) mk_newline(m, 0);
                        if (e > i) mk_put(m, s + i, e - i, MK_CODE, 0); else m->y += MK_LINE;
                        i = e < n && s[e] == '\n' ? e + 1 : e;
                    }
                } else if ((an == 7 && mk_starts(a, an, "itemize")) || (an == 9 && mk_starts(a, an, "enumerate"))) {
                    if (m->drew) mk_newline(m, 0);
                    if (begin) { m->left += 14; *item = an == 9 ? 1 : 0; } else if (m->left >= 14) { m->left -= 14; }
                    m->x = m->left;
                }
            } else if (IS("usepackage") || IS("documentclass") || IS("label") || IS("maketitle") || IS("author") || IS("date")) i += used;
            else {                                               /* a symbol in running text, else the name itself */
                int sym = -1;
                for (int k2 = 0; k2 < SY_COUNT && sym < 0; k2++) { int l = 0; while (mk_names[k2][l]) l++; if (l == wl && mk_starts(w, wl, mk_names[k2])) sym = k2; }
                if (sym >= 0) mk_symbol(m, sym, 0); else if (!IS("LaTeX")) mk_put(m, w - 1, wl + 1, style, 0); else mk_put(m, w, wl, style, 0);
            }
#undef IS
        } else if (c == '\\' && i + 1 < n) { mk_put(m, s + i + 1, 1, style, 0); i += 2; }
        else if (c == '{' || c == '}') i++;
        else if (c == '\n') {                                    /* one newline is a space, an empty line ends the paragraph */
            int j = i + 1; while (j < n && s[j] == ' ') j++;
            if (j < n && s[j] == '\n') { if (m->drew) mk_newline(m, 0); m->y += 6; i = j + 1; }
            else { if (m->drew) mk_put(m, " ", 1, style, 0); i++; }
        } else if (c == ' ') { if (m->drew) mk_put(m, " ", 1, style, 0); i++; }
        else {
            int j = i; while (j < n && s[j] != ' ' && s[j] != '\n' && s[j] != '\\' && s[j] != '$' && s[j] != '%' && s[j] != '{' && s[j] != '}') j++;
            if (j == i) j = i + 1;
            mk_put(m, s + i, j - i, style, 0); i = j;
        }
    }
}

/* Draws the whole document between x = left and right, starting at y. Returns the height used. */
static int mk_render(const mk_out_t *o, const char *s, int n, int latex, int left, int right, int y) {
    mk_t m = { o, left, right, left, y, 0, 0 };
    if (latex) {
        int body = 0, item = 0;
        for (int i = 0; i + 16 <= n; i++) if (mk_starts(s + i, n - i, "\\begin{document}")) { body = i + 16; break; }
        int end = n;
        for (int i = body; i + 14 <= n; i++) if (mk_starts(s + i, n - i, "\\end{document}")) { end = i; break; }
        mk_latex_span(&m, s + body, end - body, MK_PLAIN, 0, &item);
    } else mk_markdown(&m, s, n);
    return m.y - y + MK_LINE;
}

#endif
