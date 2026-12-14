#include "calc.h"

int split_args(char *s, char **tok, int max) {
    int n = 0, d = 0, has_comma = 0;
    for (char *q = s; *q; q++) {
        if (*q == '(') d++;
        else if (*q == ')') d--;
        else if (*q == ',' && d == 0) { has_comma = 1; break; }
    }
    char *start = s;
    d = 0;
    for (char *q = s;; q++) {
        int sep = 0;
        if (*q == '(') d++;
        else if (*q == ')') d--;
        else if (d == 0 && ((has_comma && *q == ',') || (!has_comma && isspace((unsigned char)*q)))) sep = 1;
        if (sep || *q == '\0') {
            char saved = *q;
            *q = '\0';
            char *t = trim(start);
            if (*t) { if (n < max) tok[n] = t; n++; }
            if (saved == '\0') break;
            start = q + 1;
        }
    }
    return n > max ? max : n;
}

int split_range(char *rest, double *a, double *b, int *has) {
    *has = 0;
    char *f = strstr(rest, " from ");
    if (!f) return 1;
    *f = '\0';
    char *q = f + 6;
    char *t = strstr(q, " to ");
    if (!t) { out_error("expected: EXPR from A to B"); return 0; }
    *t = '\0';
    if (!eval_report(q, a) || !eval_report(t + 4, b)) return 0;
    *has = 1;
    return 1;
}

void build_equation(const char *s, char *out, size_t sz) {
    const char *eq = NULL;
    for (const char *q = s; *q; q++) {
        if (*q == '=') {
            if (q[1] == '=') { q++; continue; }
            if (q > s && strchr("<>!", q[-1])) continue;
            eq = q;
            break;
        }
    }
    if (eq) snprintf(out, sz, "(%.*s)-(%s)", (int)(eq - s), s, eq + 1);
    else    snprintf(out, sz, "%s", s);
}

static const char *find_matching_brace(const char *open_brace) {
    int depth = 0;
    for (const char *p = open_brace; *p; p++) {
        if (*p == '{') depth++;
        else if (*p == '}') {
            depth--;
            if (depth == 0) return p;
        }
    }
    return NULL;
}

int try_script_statement(char *s) {
    const char *q = s;
    if (strncmp(q, "for", 3) == 0 && (isspace((unsigned char)q[3]) || q[3] == '\0')) {
        q += 3;
        while (isspace((unsigned char)*q)) q++;
        char var[32];
        int vn = 0;
        if (!isalpha((unsigned char)*q) && *q != '_') {
            out_error("usage: for i = 1 to 10 [step S] { statements }");
            return 1;
        }
        while ((isalnum((unsigned char)*q) || *q == '_') && vn < 31) var[vn++] = *q++;
        var[vn] = '\0';
        while (isspace((unsigned char)*q)) q++;
        if (*q != '=') {
            out_error("usage: for i = 1 to 10 [step S] { statements }");
            return 1;
        }
        q++;

        const char *brace = strchr(q, '{');
        const char *do_kw = brace ? NULL : strstr(q, " do ");
        if (!brace && !do_kw) {
            out_error("usage: for i = 1 to 10 [step S] { statements }");
            return 1;
        }

        const char *hdr_end = brace ? brace : do_kw;
        char header[512];
        size_t hlen = (size_t)(hdr_end - q);
        if (hlen >= sizeof(header)) hlen = sizeof(header) - 1;
        memcpy(header, q, hlen);
        header[hlen] = '\0';

        char *to_kw = strstr(header, " to ");
        if (!to_kw) {
            out_error("usage: for i = 1 to 10 [step S] { statements }");
            return 1;
        }
        *to_kw = '\0';
        char *start_str = trim(header);
        char *end_str = to_kw + 4;
        char *step_str = NULL;
        char *step_kw = strstr(end_str, " step ");
        if (step_kw) {
            *step_kw = '\0';
            step_str = trim(step_kw + 6);
        }
        end_str = trim(end_str);

        double start_v = 0.0, end_v = 0.0, step_v = 1.0;
        if (!eval_report(start_str, &start_v) || !eval_report(end_str, &end_v)) return 1;
        if (step_str && *step_str) {
            if (!eval_report(step_str, &step_v)) return 1;
            if (step_v == 0.0) { out_error("for loop step cannot be zero"); return 1; }
        } else {
            step_v = (start_v <= end_v) ? 1.0 : -1.0;
        }

        const char *body_start = NULL;
        size_t blen = 0;
        if (brace) {
            const char *close_brace = find_matching_brace(brace);
            if (!close_brace) { out_error("unclosed '{' in for loop"); return 1; }
            body_start = brace + 1;
            blen = (size_t)(close_brace - body_start);
        } else {
            body_start = do_kw + 4;
            blen = strlen(body_start);
        }

        char *body = (char *)malloc(blen + 1);
        if (!body) { out_error("out of memory"); return 1; }
        memcpy(body, body_start, blen);
        body[blen] = '\0';

        SavedVar sv;
        bind_var(&sv, var, start_v);
        int iters = 0;
        for (double cur = start_v;
             step_v > 0 ? (cur <= end_v + 1e-12) : (cur >= end_v - 1e-12);
             cur += step_v) {
            if (++iters > 1000000) { out_error("for loop exceeded 1,000,000 iterations"); break; }
            set_var(var, cur);
            char *copy = (char *)malloc(blen + 1);
            if (!copy) break;
            memcpy(copy, body, blen + 1);
            run_line(copy);
            free(copy);
            if (CS.quit_flag) break;
        }
        unbind_var(&sv);
        free(body);
        return 1;
    }

    if (strncmp(q, "while", 5) == 0 && (isspace((unsigned char)q[5]) || q[5] == '(')) {
        q += 5;
        const char *brace = strchr(q, '{');
        if (!brace) { out_error("usage: while COND { statements }"); return 1; }
        const char *close_brace = find_matching_brace(brace);
        if (!close_brace) { out_error("unclosed '{' in while loop"); return 1; }
        char cond[512];
        size_t clen = (size_t)(brace - q);
        if (clen >= sizeof(cond)) clen = sizeof(cond) - 1;
        memcpy(cond, q, clen);
        cond[clen] = '\0';

        size_t blen = (size_t)(close_brace - (brace + 1));
        char *body = (char *)malloc(blen + 1);
        if (!body) return 1;
        memcpy(body, brace + 1, blen);
        body[blen] = '\0';

        int iters = 0;
        for (;;) {
            double cv = 0.0;
            if (!eval_report(cond, &cv) || cv == 0.0) break;
            if (++iters > 1000000) { out_error("while loop exceeded 1,000,000 iterations"); break; }
            char *copy = (char *)malloc(blen + 1);
            if (!copy) break;
            memcpy(copy, body, blen + 1);
            run_line(copy);
            free(copy);
            if (CS.quit_flag) break;
        }
        free(body);
        return 1;
    }

    return 0;
}

void run_script_file(const char *filename) {
    if (!filename || !*filename) { out_error("usage: load FILE"); return; }
    if (CS.load_depth >= 8) { out_error("files nested too deeply"); return; }
    FILE *f = fopen(filename, "r");
    if (!f) { out_error("cannot open file"); return; }
    CS.load_depth++;
    char line[MAXLINE];
    int ln = 0, saved = CS.cur_line;
    while (!CS.quit_flag && fgets(line, sizeof(line), f)) {
        CS.cur_line = ++ln;
        run_line(line);
    }
    CS.cur_line = saved;
    CS.load_depth--;
    fclose(f);
}

static const char *cmd_names[] = {
    "help", "vars", "funcs", "consts", "units", "history", "clear", "del",
    "mode", "precision", "exact", "lang", "save", "restore", "load",
    "hex", "bin", "oct", "bases", "base", "factor", "frac", "roman", "unroman",
    "quad", "roots", "solve", "nsolve", "integrate", "integrate2", "integrate3",
    "diff", "symdiff", "simplify", "expand", "table", "plot", "sigma", "product",
    "linsolve", "det", "inv", "matmul", "transpose", "eigen",
    "stats", "fit", "corr", "ttest", "loan", "convert", "date", "print", "quit", "exit"
};

const char **get_command_names(size_t *count) {
    if (count) *count = sizeof(cmd_names) / sizeof(cmd_names[0]);
    return cmd_names;
}

static void cmd_help(char *t) {
    t = trim(t);
    if (!strcmp(t, "commands")) {
        cputs("Analysis  solve nsolve quad roots integrate integrate2 integrate3 diff\n");
        cputs("Symbolic  symdiff simplify expand\n");
        cputs("Plot      plot EXPR [from A to B] [save FILE.svg|FILE.png]   table\n");
        cputs("Series    sigma EXPR from A to B   product EXPR from A to B\n");
        cputs("Matrix    linsolve det inv matmul transpose eigen\n");
        cputs("Stats     stats fit corr ttest\n");
        cputs("Numbers   factor frac roman unroman hex bin oct bases base\n");
        cputs("Units     convert 5 km to mi   units   date 2026-12-31 - 2026-01-01\n");
        cputs("Settings  mode deg|rad|grad   precision N   exact on|off   lang en|ar\n");
        cputs("Session   vars funcs consts history clear del save restore load quit\n");
    } else if (!strcmp(t, "constants") || !strcmp(t, "consts")) {
        size_t n = 0;
        const Const *cs = get_consts(&n);
        for (size_t i = 0; i < n; i++) {
            cprintf("  %-6s = %-16s %s\n", cs[i].name, fmc(cs[i].val), CS.lang_ar && cs[i].desc_ar ? cs[i].desc_ar : cs[i].desc);
        }
        cprintf("  ans    = %s\n", fmc(CS.ans));
    } else {
        cputs("calc-pro - scientific, symbolic & programmer calculator\n");
        cputs("  Expressions: 2+3*4, 2(3+4), (3+4i)*(1-2i), 100!, 1/3 + 1/6, 0xFF + 0b101\n");
        cputs("  Units/Dates: 5 km + 300 m in m   |   100 C in F   |   date 2026-12-31 - 2026-01-01\n");
        cputs("  Functions:   f(x) = x^2 + 1      |   help commands | help constants\n");
    }
}

static void cmd_vars(void) {
    if (!CS.nvars) { cputs("(no variables)\n"); return; }
    for (int i = 0; i < CS.nvars; i++) cprintf("  %s = %s\n", CS.vars[i].name, fmc(CS.vars[i].val));
}

static void cmd_funcs(void) {
    if (!CS.nufuncs) { cputs("(no user-defined functions)\n"); return; }
    for (int i = 0; i < CS.nufuncs; i++) {
        cprintf("  %s(", CS.ufuncs[i].name);
        for (int j = 0; j < CS.ufuncs[i].np; j++) cprintf("%s%s", j ? ", " : "", CS.ufuncs[i].params[j]);
        cprintf(") = %s\n", CS.ufuncs[i].body);
    }
}

static void cmd_mode(char *r) {
    r = trim(r);
    if (!strcmp(r, "deg")) CS.angle_mode = 1;
    else if (!strcmp(r, "rad")) CS.angle_mode = 0;
    else if (!strcmp(r, "grad")) CS.angle_mode = 2;
    else if (*r) { out_error("usage: mode deg | rad | grad"); return; }
    cprintf("angle mode: %s\n", CS.angle_mode == 1 ? "degrees" : CS.angle_mode == 2 ? "gradians" : "radians");
}

static void cmd_precision(char *r) {
    r = trim(r);
    if (*r) {
        double v;
        if (!eval_report(r, &v)) return;
        if (v < 1 || v > 17 || v != floor(v)) { out_error("precision must be an integer from 1 to 17"); return; }
        CS.precision = (int)v;
    }
    cprintf("precision: %d significant digits\n", CS.precision);
}

static void cmd_exact(char *r) {
    r = trim(r);
    if (!strcmp(r, "on") || !strcmp(r, "1")) CS.exact_mode = 1;
    else if (!strcmp(r, "off") || !strcmp(r, "0")) CS.exact_mode = 0;
    else if (!*r) CS.exact_mode = !CS.exact_mode;
    else { out_error("usage: exact on | off"); return; }
    cprintf("exact mode: %s\n", CS.exact_mode ? "on" : "off");
}

static void cmd_lang(char *r) {
    r = trim(r);
    if (!strcmp(r, "ar") || !strcmp(r, "arabic")) CS.lang_ar = 1;
    else if (!strcmp(r, "en") || !strcmp(r, "english")) CS.lang_ar = 0;
    else { out_error("usage: lang en | ar"); return; }
    cprintf("language: %s\n", CS.lang_ar ? "Arabic" : "English");
}

static void to_base(unsigned long long v, int base, char *buf) {
    char tmp[80]; int n = 0;
    if (v == 0) tmp[n++] = '0';
    while (v) { int d = (int)(v % base); tmp[n++] = (char)(d < 10 ? '0' + d : 'A' + d - 10); v /= base; }
    int j = 0;
    while (n) buf[j++] = tmp[--n];
    buf[j] = '\0';
}

static void cmd_bases(char *r, int which) {
    double x;
    long long v;
    if (!eval_report(r, &x)) return;
    if (!to_ll(x, &v)) { out_error("this command needs an integer"); return; }
    unsigned long long u = v < 0 ? (unsigned long long)(-v) : (unsigned long long)v;
    const char *sg = v < 0 ? "-" : "";
    char h[80], b[80], o[80];
    to_base(u, 16, h); to_base(u, 2, b); to_base(u, 8, o);
    if (which == 'h')      cprintf("= %s0x%s\n", sg, h);
    else if (which == 'b') cprintf("= %s0b%s\n", sg, b);
    else if (which == 'o') cprintf("= %s0o%s\n", sg, o);
    else cprintf("  dec  %lld\n  hex  %s0x%s\n  oct  %s0o%s\n  bin  %s0b%s\n", v, sg, h, sg, o, sg, b);
}

static void cmd_base(char *r) {
    char *tok[4];
    int n = split_args(r, tok, 4);
    if (n != 3) { out_error("usage: base STRING FROM TO"); return; }
    double f, t;
    if (!eval_report(tok[1], &f) || !eval_report(tok[2], &t)) return;
    if (f < 2 || f > 36 || t < 2 || t > 36) { out_error("bases must be between 2 and 36"); return; }
    char *end;
    unsigned long long v = strtoull(tok[0], &end, (int)f);
    if (*end || end == tok[0]) { out_error("not a valid number in that base"); return; }
    char buf[80];
    to_base(v, (int)t, buf);
    cprintf("= %s\n", buf);
}

static void cmd_factor(char *r) {
    double x;
    unsigned long long n;
    if (!eval_report(r, &x)) return;
    if (!to_ull(x, &n) || n < 2) { out_error("factor needs an integer from 2 to 9e15"); return; }
    char buf[600];
    int pos = snprintf(buf, sizeof buf, "%llu = ", n), first = 1, terms = 0, maxexp = 0;
    unsigned long long m = n;
    for (unsigned long long d = 2; d * d <= m; d += (d == 2 ? 1 : 2)) {
        if (m % d == 0) {
            int e = 0;
            while (m % d == 0) { m /= d; e++; }
            pos += snprintf(buf + pos, sizeof buf - pos, "%s%llu", first ? "" : " * ", d);
            if (e > 1) pos += snprintf(buf + pos, sizeof buf - pos, "^%d", e);
            first = 0; terms++; if (e > maxexp) maxexp = e;
        }
    }
    if (m > 1) {
        snprintf(buf + pos, sizeof buf - pos, "%s%llu", first ? "" : " * ", m);
        terms++; if (maxexp < 1) maxexp = 1;
    }
    if (terms == 1 && maxexp == 1) cprintf("%llu is prime\n", n);
    else cprintf("%s\n", buf);
}

static int approx_fraction(double x, long long *num, long long *den) {
    if (!isfinite(x) || fabs(x) > 1e12) return 0;
    int neg = x < 0;
    double ax = fabs(x), b = ax;
    long long h0 = 0, h1 = 1, k0 = 1, k1 = 0;
    for (int i = 0; i < 40; i++) {
        double fl = floor(b);
        long long a = (long long)fl;
        long long h2 = a * h1 + h0, k2 = a * k1 + k0;
        if (k2 > 1000000) break;
        h0 = h1; h1 = h2; k0 = k1; k1 = k2;
        if (fabs(ax - (double)h1 / (double)k1) < 1e-10 * fmax(1.0, ax)) break;
        double fr = b - fl;
        if (fr < 1e-12) break;
        b = 1.0 / fr;
    }
    *num = neg ? -h1 : h1;
    *den = k1;
    return k1 > 0;
}

static void cmd_frac(char *r) {
    double x;
    long long nu, de;
    if (!eval_report(r, &x)) return;
    if (!approx_fraction(x, &nu, &de)) { out_error("cannot approximate that value"); return; }
    if (de == 1) { cprintf("= %lld\n", nu); return; }
    cprintf("= %lld/%lld\n", nu, de);
}

static const struct { int v; const char *s; } rom[] = {
    {1000,"M"},{900,"CM"},{500,"D"},{400,"CD"},{100,"C"},{90,"XC"},{50,"L"},{40,"XL"},{10,"X"},{9,"IX"},{5,"V"},{4,"IV"},{1,"I"}
};
static void to_roman(int n, char *out) {
    out[0] = '\0';
    for (size_t i = 0; i < sizeof rom / sizeof rom[0]; i++)
        while (n >= rom[i].v) { strcat(out, rom[i].s); n -= rom[i].v; }
}
static void cmd_roman(char *r) {
    double x;
    if (!eval_report(r, &x)) return;
    if (!is_int_d(x) || x < 1 || x > 3999) { out_error("roman numerals cover 1 to 3999"); return; }
    char buf[64];
    to_roman((int)x, buf);
    cprintf("= %s\n", buf);
}
static void cmd_unroman(char *r) {
    char s[64];
    snprintf(s, sizeof s, "%s", trim(r));
    for (char *q = s; *q; q++) *q = (char)toupper((unsigned char)*q);
    int total = 0;
    const char *q = s;
    if (!*q) { out_error("usage: unroman XIV"); return; }
    while (*q) {
        int matched = 0;
        for (size_t i = 0; i < sizeof rom / sizeof rom[0]; i++) {
            size_t l = strlen(rom[i].s);
            if (!strncmp(q, rom[i].s, l)) { total += rom[i].v; q += l; matched = 1; break; }
        }
        if (!matched) { out_error("not a valid roman numeral"); return; }
    }
    char check[64];
    to_roman(total, check);
    if (strcmp(check, s)) { out_error("not a valid roman numeral"); return; }
    print_value(total);
}

static void cmd_loan(char *rest) {
    char *tok[4];
    int n = split_args(rest, tok, 4);
    double P, r, y;
    if (n != 3) { out_error("usage: loan PRINCIPAL ANNUAL_PERCENT YEARS"); return; }
    if (!eval_report(tok[0], &P) || !eval_report(tok[1], &r) || !eval_report(tok[2], &y)) return;
    double pay = calc_pmt(P, r, y);
    if (isnan(pay)) { out_error("years must be positive"); return; }
    double total = pay * y * 12;
    cprintf("monthly payment  %.2f\ntotal paid       %.2f\ntotal interest   %.2f\n", pay, total, total - P);
}

static void cmd_history(void) {
    if (!CS.nhist) { cputs("(history is empty)\n"); return; }
    int start = CS.nhist > 20 ? CS.nhist - 20 : 0;
    for (int i = start; i < CS.nhist; i++) {
        cprintf("  %-40s = %s\n", CS.hist_line[i % 100], fmc(CS.hist_val[i % 100]));
    }
}

void cmd_load(char *r) {
    r = trim(r);
    if (!*r) { out_error("usage: load FILE"); return; }
    run_script_file(r);
}

static int is_ident_start(char c) { return isalpha((unsigned char)c) || c == '_'; }
static int is_ident_char(char c)  { return isalnum((unsigned char)c) || c == '_'; }

static int try_funcdef(const char *s) {
    const char *q = s;
    char name[32];
    int n = 0;
    if (!is_ident_start(*q)) return 0;
    while (is_ident_char(*q)) { if (n < 31) name[n++] = *q; q++; }
    name[n] = '\0';
    while (isspace((unsigned char)*q)) q++;
    if (*q != '(') return 0;
    q++;
    char params[6][32];
    int np = 0;
    for (;;) {
        while (isspace((unsigned char)*q)) q++;
        if (*q == ')') { q++; break; }
        if (!is_ident_start(*q)) return 0;
        if (np >= 6) { out_error("at most 6 parameters"); return 1; }
        int k = 0;
        while (is_ident_char(*q)) { if (k < 31) params[np][k++] = *q; q++; }
        params[np][k] = '\0';
        np++;
        while (isspace((unsigned char)*q)) q++;
        if (*q == ',') { q++; continue; }
        if (*q == ')') { q++; break; }
        return 0;
    }
    while (isspace((unsigned char)*q)) q++;
    if (*q != '=' || q[1] == '=') return 0;
    q++;
    while (isspace((unsigned char)*q)) q++;
    if (!strcmp(name, "if")) {
        out_error("cannot redefine a built-in function");
        return 1;
    }
    if (!*q) { out_error("function body is empty"); return 1; }
    if (strlen(q) >= sizeof(CS.ufuncs[0].body)) { out_error("function body too long"); return 1; }
    UFunc *u = find_ufunc(name);
    if (!u) {
        if (CS.nufuncs >= MAXUF) { out_error("too many user functions"); return 1; }
        u = &CS.ufuncs[CS.nufuncs++];
    }
    snprintf(u->name, sizeof(u->name), "%s", name);
    u->np = np;
    for (int i = 0; i < np; i++) snprintf(u->params[i], 32, "%.31s", params[i]);
    snprintf(u->body, sizeof(u->body), "%s", q);
    cprintf("defined %s(", name);
    for (int i = 0; i < np; i++) cprintf("%s%s", i ? ", " : "", params[i]);
    cprintf(")\n");
    return 1;
}

static int try_assign(const char *s) {
    const char *q = s;
    char name[32];
    int n = 0;
    if (!is_ident_start(*q)) return 0;
    while (is_ident_char(*q)) { if (n < 31) name[n++] = *q; q++; }
    name[n] = '\0';
    while (isspace((unsigned char)*q)) q++;
    char op = 0;
    if (q[0] == '=' && q[1] != '=') { op = '='; q++; }
    else if (q[0] && strchr("+-*/^%", q[0]) && q[1] == '=' && q[2] != '=') { op = q[0]; q += 2; }
    else return 0;
    if (!strcmp(name, "ans")) { out_error("'ans' is read-only"); return 1; }
    CVal v;
    if (!eval_report_c(q, &v)) return 1;
    if (op != '=') {
        CVal cur;
        if (!lookup_value(name, &cur)) { out_error("unknown variable"); return 1; }
        switch (op) {
            case '+': v = c_add(cur, v); break;
            case '-': v = c_sub(cur, v); break;
            case '*': v = c_mul(cur, v); break;
            case '/':
                if (cur.im == 0 && v.im == 0 && v.re == 0) { out_error("division by zero"); return 1; }
                v = c_div(cur, v);
                break;
            case '^': v = c_pow(cur, v); break;
            case '%':
                if (v.re == 0) { out_error("modulo by zero"); return 1; }
                v = c_real(fmod(cur.re, v.re));
                break;
        }
    }
    if (!set_var_c(name, v)) { out_error("too many variables"); return 1; }
    CS.ans = v;
    cprintf("%s = %s\n", name, fmc(v));
    return 1;
}

void run_statement(char *s) {
    char raw_buf[MAXLINE];
    char pre_buf[MAXLINE];

    s = trim(s);
    if (!*s) return;

    arabic_preprocess(s, pre_buf, sizeof(pre_buf));
    s = trim(pre_buf);
    if (!*s) return;

    if (try_script_statement(s)) return;

    if (strchr("*/^%+", *s)) {
        snprintf(raw_buf, sizeof(raw_buf), "ans %s", s);
        s = raw_buf;
    }

    char word[32];
    int n = 0;
    const char *q = s;
    while (isalnum((unsigned char)*q) && n < 31) word[n++] = (char)tolower((unsigned char)*q++);
    word[n] = '\0';

    if (n > 0 && !is_ident_char(*q)) {
        const char *r = q;
        while (isspace((unsigned char)*r)) r++;
        int assignment = (*r == '=' && r[1] != '=') || (*r && strchr("+-*/^%", *r) && r[1] == '=');
        if (!assignment) {
            char *rest = (char *)r;
            if (!strcmp(word, "quit") || !strcmp(word, "exit")) { CS.quit_flag = 1; return; }
            if (!strcmp(word, "help"))       { cmd_help(rest); return; }
            if (!strcmp(word, "vars"))       { cmd_vars(); return; }
            if (!strcmp(word, "funcs"))      { cmd_funcs(); return; }
            if (!strcmp(word, "consts"))     { cmd_help("constants"); return; }
            if (!strcmp(word, "units"))      { cmd_units(); return; }
            if (!strcmp(word, "history"))    { cmd_history(); return; }
            if (!strcmp(word, "clear"))      { CS.nvars = 0; CS.nufuncs = 0; cputs("cleared variables and functions\n"); return; }
            if (!strcmp(word, "del"))        { rest = trim(rest); if (find_var(rest)) { del_var(rest); cprintf("deleted %s\n", rest); } else out_error("no such variable"); return; }
            if (!strcmp(word, "mode"))       { cmd_mode(rest); return; }
            if (!strcmp(word, "precision"))  { cmd_precision(rest); return; }
            if (!strcmp(word, "exact"))      { cmd_exact(rest); return; }
            if (!strcmp(word, "lang"))       { cmd_lang(rest); return; }
            if (!strcmp(word, "save"))       { rest = trim(rest); if (save_session(rest)) cprintf("saved to %s\n", rest); else out_error("failed to save session"); return; }
            if (!strcmp(word, "restore"))    { rest = trim(rest); if (restore_session(rest)) cprintf("restored from %s\n", rest); else out_error("failed to restore session"); return; }
            if (!strcmp(word, "load"))       { cmd_load(rest); return; }
            if (!strcmp(word, "hex"))        { cmd_bases(rest, 'h'); return; }
            if (!strcmp(word, "bin"))        { cmd_bases(rest, 'b'); return; }
            if (!strcmp(word, "oct"))        { cmd_bases(rest, 'o'); return; }
            if (!strcmp(word, "bases"))      { cmd_bases(rest, 'a'); return; }
            if (!strcmp(word, "base"))       { cmd_base(rest); return; }
            if (!strcmp(word, "factor"))     { cmd_factor(rest); return; }
            if (!strcmp(word, "frac"))       { cmd_frac(rest); return; }
            if (!strcmp(word, "roman"))      { cmd_roman(rest); return; }
            if (!strcmp(word, "unroman"))    { cmd_unroman(rest); return; }
            if (!strcmp(word, "quad"))       { cmd_quad(rest); return; }
            if (!strcmp(word, "roots"))      { cmd_roots(rest); return; }
            if (!strcmp(word, "solve"))      { cmd_solve(rest); return; }
            if (!strcmp(word, "nsolve"))     { cmd_nsolve(rest); return; }
            if (!strcmp(word, "integrate"))  { cmd_integrate(rest); return; }
            if (!strcmp(word, "integrate2")) { cmd_integrate2(rest); return; }
            if (!strcmp(word, "integrate3")) { cmd_integrate3(rest); return; }
            if (!strcmp(word, "diff"))       { cmd_diff(rest); return; }
            if (!strcmp(word, "symdiff"))    { cmd_symdiff(rest); return; }
            if (!strcmp(word, "simplify"))   { cmd_simplify(rest); return; }
            if (!strcmp(word, "expand"))     { cmd_expand(rest); return; }
            if (!strcmp(word, "table"))      { cmd_table(rest); return; }
            if (!strcmp(word, "plot"))       { cmd_plot(rest); return; }
            if (!strcmp(word, "sigma"))      { cmd_series(rest, 0); return; }
            if (!strcmp(word, "product"))    { cmd_series(rest, 1); return; }
            if (!strcmp(word, "linsolve"))   { cmd_linsolve(rest); return; }
            if (!strcmp(word, "det"))        { cmd_det(rest); return; }
            if (!strcmp(word, "inv"))        { cmd_inv(rest); return; }
            if (!strcmp(word, "matmul"))     { cmd_matmul(rest); return; }
            if (!strcmp(word, "transpose"))  { cmd_transpose(rest); return; }
            if (!strcmp(word, "eigen"))      { cmd_eigen(rest); return; }
            if (!strcmp(word, "stats"))      { cmd_stats(rest); return; }
            if (!strcmp(word, "fit"))        { cmd_fit(rest); return; }
            if (!strcmp(word, "corr"))       { cmd_corr(rest); return; }
            if (!strcmp(word, "ttest"))      { cmd_ttest(rest); return; }
            if (!strcmp(word, "loan"))       { cmd_loan(rest); return; }
            if (!strcmp(word, "convert"))    { cmd_convert(rest); return; }
            if (!strcmp(word, "date"))       { cmd_date(rest); return; }
            if (!strcmp(word, "big")) {
                BigInt bi;
                bi_init(&bi);
                char ebuf[128];
                if (bi_eval_expr(rest, &bi, ebuf, sizeof(ebuf))) {
                    char *bs = bi_to_str(&bi);
                    if (bs) {
                        if (CS.oneshot) cprintf("%s\n", bs);
                        else            cprintf("= %s\n", bs);
                        free(bs);
                    }
                    double dv = 0.0;
                    if (evaluate(rest, &dv)) CS.ans = c_real(dv);
                } else {
                    out_error(ebuf[0] ? ebuf : "invalid big integer expression");
                }
                bi_free(&bi);
                return;
            }
            if (!strcmp(word, "rat")) {
                Rat rr;
                rat_init(&rr);
                char ebuf[128];
                if (rat_eval_expr(rest, &rr, ebuf, sizeof(ebuf))) {
                    char *rs = rat_to_str(&rr);
                    if (rs) {
                        if (CS.oneshot) cprintf("%s\n", rs);
                        else            cprintf("= %s\n", rs);
                        free(rs);
                    }
                    double dv = 0.0;
                    if (evaluate(rest, &dv)) CS.ans = c_real(dv);
                } else {
                    out_error(ebuf[0] ? ebuf : "invalid rational expression");
                }
                rat_free(&rr);
                return;
            }
            if (!strcmp(word, "print")) {
                CVal pv;
                if (eval_report_c(rest, &pv)) {
                    cprintf("%s\n", fmc(pv));
                }
                return;
            }
        }
    }

    if (try_funcdef(s)) return;
    if (try_assign(s)) return;

    char unit_out[256];
    if (try_unit_expr(s, unit_out, sizeof(unit_out))) {
        cprintf("%s\n", unit_out);
        return;
    }

    if (CS.exact_mode) {
        Rat rr;
        rat_init(&rr);
        char ebuf[128];
        if (rat_eval_expr(s, &rr, ebuf, sizeof(ebuf))) {
            char *rs = rat_to_str(&rr);
            if (rs) {
                if (CS.oneshot) cprintf("%s\n", rs);
                else            cprintf("= %s\n", rs);
                free(rs);
            }
            double dv = 0.0;
            if (evaluate(s, &dv)) CS.ans = c_real(dv);
            rat_free(&rr);
            return;
        }
        rat_free(&rr);
    }

    if (bi_should_auto(s)) {
        BigInt bi;
        bi_init(&bi);
        char ebuf[128];
        if (bi_eval_expr(s, &bi, ebuf, sizeof(ebuf))) {
            char *bs = bi_to_str(&bi);
            if (bs) {
                if (CS.oneshot) cprintf("%s\n", bs);
                else            cprintf("= %s\n", bs);
                free(bs);
            }
            double dv = 0.0;
            if (evaluate(s, &dv)) CS.ans = c_real(dv);
            bi_free(&bi);
            return;
        }
        bi_free(&bi);
    }

    CVal v;
    if (!eval_report_c(s, &v)) return;
    CS.ans = v;
    snprintf(CS.hist_line[CS.nhist % 100], sizeof(CS.hist_line[0]), "%.120s", s);
    CS.hist_val[CS.nhist % 100] = v;
    CS.nhist++;
    print_cval(v);
}

void run_line(char *line) {
    char *h = strchr(line, '#');
    if (h) *h = '\0';
    line[strcspn(line, "\r\n")] = '\0';
    char *s = line;
    int depth = 0;
    char *start = s;
    for (char *q = s;; q++) {
        if (*q == '{' || *q == '(') depth++;
        else if (*q == '}' || *q == ')') { if (depth > 0) depth--; }
        else if ((*q == ';' && depth == 0) || *q == '\0') {
            char saved = *q;
            *q = '\0';
            run_statement(start);
            if (CS.quit_flag || saved == '\0') break;
            start = q + 1;
        }
    }
}

