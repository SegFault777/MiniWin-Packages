/* SPDX-License-Identifier: GPL-3.0-only */
/* The layout of markup.h on good, broken and random text, with AddressSanitizer and UBSan. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/markup.h"

static int texts, symbols, lines, fails;
static char all[20000];
static int width(void *c, const char *s, int len, int style) { (void)c; (void)s; (void)style; return 7 * len; }
static void text(void *c, int x, int y, const char *s, int len, int style) { (void)c; (void)x; (void)y; (void)style; texts++; if (strlen(all) + (size_t)len + 2 < sizeof all) { strncat(all, s, (size_t)len); } }
static void symbol(void *c, int x, int y, int sym) { (void)c; (void)x; (void)y; if (sym < 0 || sym >= SY_COUNT) fails++; symbols++; }
static void line(void *c, int x, int y, int w) { (void)c; (void)x; (void)y; (void)w; lines++; }
static const mk_out_t out = { width, text, symbol, line, 0 };
#define CHECK(x) do { if (!(x)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

static int render(const char *s, size_t n, int latex) {
    char *h = malloc(n ? n : 1); memcpy(h, s, n);                  /* exactly sized: reading past the end is seen */
    texts = symbols = lines = 0; all[0] = 0;
    int r = mk_render(&out, h, (int)n, latex, 0, 300, 0);
    free(h); return r;
}
#define MD(s) render(s, strlen(s), 0)
#define TEX(s) render(s, strlen(s), 1)

int main(void) {
    MD("# Title\n\n**bold** and *it* and `co de`\n- one\n2. two\n> q\n---\n```\nx = 1\n```\n[link](http://x)\n");
    CHECK(strstr(all, "Title") && strstr(all, "bold") && strstr(all, "co de") && strstr(all, "x = 1") && strstr(all, "link") && !strstr(all, "http") && !strchr(all, '#') && !strstr(all, "**") && lines >= 2);
    MD("$\\alpha + \\beta \\leq \\sum_{i=1}^{n}$\n\n$$\\frac{a}{b} + \\sqrt{x}$$");
    CHECK(symbols == 4 && lines == 2 && !strstr(all, "frac") && !strchr(all, '$'));
    TEX("\\documentclass{article}\n\\usepackage{x}\n\\begin{document}\n\\section{One}\nText \\textbf{b} % hidden\n\\begin{enumerate}\\item a \\item b\\end{enumerate}\n"
        "\\begin{verbatim}\n\\raw\n\\end{verbatim}\n\\[ \\pi \\]\n\\end{document}\nafter");
    CHECK(strstr(all, "One") && strstr(all, "1.") && strstr(all, "2.") && strstr(all, "\\raw") && !strstr(all, "hidden") && !strstr(all, "article") && !strstr(all, "after") && symbols == 1);
    static const char *const bad[] = { "$", "$$", "\\", "\\[", "\\frac", "\\frac{", "{{{{{{{{{{{{", "^^^^^^^^^^^^", "```", "**", "`", "[", "[a](", "\\begin{verbatim}", "#", "- ", "1.", "\\section{", "\xEA", "$\\frac{\\frac{\\frac{\\frac{\\frac{\\frac{\\frac{\\frac{\\frac{1}{2}}{}}{}}{}}{}}{}}{}}{}}{}$" };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) { MD(bad[i]); TEX(bad[i]); }
    static const char *const bits[] = { "$", "\\", "{", "}", "^", "_", "frac", "sqrt", "\n", " ", "*", "`", "#", "-", ">", "[", "]", "(", ")", "%", "begin", "end", "{verbatim}", "{itemize}", "item", "a", "1.", "\xED\x95\x9C", "\xEA", "section" };
    srand(1);
    for (int it = 0; it < 40000; it++) {
        char buf[600]; size_t n = 0;
        for (int k = rand() % 60; k > 0; k--) { const char *b = bits[rand() % (int)(sizeof bits / sizeof *bits)]; size_t l = strlen(b); if (n + l < sizeof buf) { memcpy(buf + n, b, l); n += l; } }
        render(buf, n, it & 1);
    }
    printf("markup: %d failed\n", fails);
    return fails != 0;
}
