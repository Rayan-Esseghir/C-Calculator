#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#ifdef _WIN32
#include <io.h>
#define isatty _isatty
#define fileno _fileno
extern int __cdecl _getch(void);
#else
#include <unistd.h>
#endif

#define LE_MAX_HIST 256
#define LE_MAX_LINE 4096

static char *le_hist[LE_MAX_HIST];
static int   le_nhist = 0;

void lineedit_init(void) {}

void lineedit_cleanup(void) {
    for (int i = 0; i < le_nhist; i++) {
        free(le_hist[i]);
        le_hist[i] = NULL;
    }
    le_nhist = 0;
}

void lineedit_add_history(const char *line) {
    if (!line || !*line) return;
    if (le_nhist > 0 && strcmp(le_hist[le_nhist - 1], line) == 0) return;
    size_t len = strlen(line);
    char *copy = (char *)malloc(len + 1);
    if (!copy) return;
    memcpy(copy, line, len + 1);
    if (le_nhist >= LE_MAX_HIST) {
        free(le_hist[0]);
        memmove(le_hist, le_hist + 1, (LE_MAX_HIST - 1) * sizeof(char *));
        le_nhist = LE_MAX_HIST - 1;
    }
    le_hist[le_nhist++] = copy;
}

static char *readline_fallback(const char *prompt) {
    if (prompt && isatty(fileno(stdin))) {
        fputs(prompt, stdout);
        fflush(stdout);
    }
    char buf[LE_MAX_LINE];
    if (!fgets(buf, sizeof(buf), stdin)) return NULL;
    size_t len = strlen(buf);
    while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r')) buf[--len] = '\0';
    char *out = (char *)malloc(len + 1);
    if (out) memcpy(out, buf, len + 1);
    return out;
}

#ifdef _WIN32
static const char *le_words[] = {
    "help", "vars", "funcs", "consts", "history", "clear", "del", "load",
    "save", "restore", "mode", "precision", "exact", "lang", "quit", "exit",
    "solve", "nsolve", "quad", "roots", "integrate", "integrate2", "integrate3",
    "diff", "symdiff", "simplify", "expand", "plot", "table", "sigma", "product",
    "linsolve", "det", "inv", "matmul", "transpose", "eigen", "trace",
    "stats", "fit", "corr", "ttest", "factor", "frac", "roman", "unroman",
    "hex", "bin", "oct", "bases", "base", "loan", "convert", "units", "date",
    "sin", "cos", "tan", "asin", "acos", "atan", "atan2", "sinh", "cosh", "tanh",
    "sqrt", "cbrt", "abs", "floor", "ceil", "round", "exp", "ln", "log", "log10", "log2",
    "fact", "comb", "perm", "fib", "gcd", "lcm", "isprime", "nextprime", "totient",
    "min", "max", "sum", "prod", "avg", "mean", "median", "mode", "stdev", "var",
    "pmt", "compound", "cagr", "pct", "pctof", "pctchange", "norm_pdf", "norm_cdf",
    NULL
};

static void redraw_line(const char *prompt, const char *buf, int len, int pos, int *prev_len) {
    int plen = prompt ? (int)strlen(prompt) : 0;
    putchar('\r');
    if (prompt) fputs(prompt, stdout);
    fwrite(buf, 1, (size_t)len, stdout);
    int total = plen + len;
    if (*prev_len > total) {
        for (int i = total; i < *prev_len; i++) putchar(' ');
        putchar('\r');
        if (prompt) fputs(prompt, stdout);
        fwrite(buf, 1, (size_t)len, stdout);
    }
    *prev_len = total;
    for (int i = len; i > pos; i--) putchar('\b');
    fflush(stdout);
}

static void do_complete(char *buf, int *len, int *pos) {
    int start = *pos;
    while (start > 0 && (isalnum((unsigned char)buf[start - 1]) || buf[start - 1] == '_')) start--;
    int wlen = *pos - start;
    if (wlen <= 0) return;
    const char *match = NULL;
    int matches = 0;
    for (int i = 0; le_words[i]; i++) {
        if (strncmp(le_words[i], buf + start, (size_t)wlen) == 0) {
            match = le_words[i];
            matches++;
        }
    }
    if (matches == 1 && match) {
        int mlen = (int)strlen(match);
        int add = mlen - wlen;
        if (*len + add < LE_MAX_LINE - 1) {
            memmove(buf + *pos + add, buf + *pos, (size_t)(*len - *pos + 1));
            memcpy(buf + start, match, (size_t)mlen);
            *len += add;
            *pos += add;
        }
    }
}
#endif

char *lineedit_readline(const char *prompt) {
    if (!isatty(fileno(stdin))) return readline_fallback(prompt);
#ifdef _WIN32
    char buf[LE_MAX_LINE];
    int len = 0, pos = 0, hidx = le_nhist, prev_len = 0;
    buf[0] = '\0';
    if (prompt) {
        fputs(prompt, stdout);
        prev_len = (int)strlen(prompt);
        fflush(stdout);
    }
    for (;;) {
        int ch = _getch();
        if (ch == '\r' || ch == '\n') {
            fputs("\r\n", stdout);
            fflush(stdout);
            char *out = (char *)malloc((size_t)len + 1);
            if (out) memcpy(out, buf, (size_t)len + 1);
            return out;
        } else if (ch == 3) {
            fputs("^C\r\n", stdout);
            fflush(stdout);
            char *out = (char *)malloc(1);
            if (out) out[0] = '\0';
            return out;
        } else if (ch == 4 || ch == 26) {
            if (len == 0) { fputs("\r\n", stdout); return NULL; }
        } else if (ch == '\t') {
            do_complete(buf, &len, &pos);
            redraw_line(prompt, buf, len, pos, &prev_len);
        } else if (ch == '\b' || ch == 127) {
            if (pos > 0) {
                memmove(buf + pos - 1, buf + pos, (size_t)(len - pos + 1));
                pos--; len--;
                redraw_line(prompt, buf, len, pos, &prev_len);
            }
        } else if (ch == 0 || ch == 224) {
            int ext = _getch();
            if (ext == 75 && pos > 0) { pos--; redraw_line(prompt, buf, len, pos, &prev_len); }
            else if (ext == 77 && pos < len) { pos++; redraw_line(prompt, buf, len, pos, &prev_len); }
            else if (ext == 71) { pos = 0; redraw_line(prompt, buf, len, pos, &prev_len); }
            else if (ext == 79) { pos = len; redraw_line(prompt, buf, len, pos, &prev_len); }
            else if (ext == 83 && pos < len) {
                memmove(buf + pos, buf + pos + 1, (size_t)(len - pos));
                len--; redraw_line(prompt, buf, len, pos, &prev_len);
            } else if (ext == 72 && hidx > 0) {
                hidx--; snprintf(buf, sizeof(buf), "%s", le_hist[hidx]);
                len = pos = (int)strlen(buf); redraw_line(prompt, buf, len, pos, &prev_len);
            } else if (ext == 80) {
                if (hidx < le_nhist - 1) { hidx++; snprintf(buf, sizeof(buf), "%s", le_hist[hidx]); }
                else { hidx = le_nhist; buf[0] = '\0'; }
                len = pos = (int)strlen(buf); redraw_line(prompt, buf, len, pos, &prev_len);
            }
        } else if (ch >= 32 && len < LE_MAX_LINE - 1) {
            memmove(buf + pos + 1, buf + pos, (size_t)(len - pos + 1));
            buf[pos] = (char)ch;
            pos++; len++;
            redraw_line(prompt, buf, len, pos, &prev_len);
        }
    }
#else
    return readline_fallback(prompt);
#endif
}
