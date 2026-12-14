#include "calc.h"

typedef enum { SN_NUM, SN_VAR, SN_ADD, SN_SUB, SN_MUL, SN_DIV, SN_POW, SN_NEG, SN_FN } SType;

typedef struct SNode {
    SType type;
    double num;
    char name[16];
    struct SNode *l, *r;
} SNode;

static SNode *sn_new(SType t, SNode *l, SNode *r) {
    SNode *n = calloc(1, sizeof *n); n->type = t; n->l = l; n->r = r; return n;
}
static SNode *sn_num(double v) { SNode *n = sn_new(SN_NUM, NULL, NULL); n->num = v; return n; }
static SNode *sn_var(const char *s) { SNode *n = sn_new(SN_VAR, NULL, NULL); snprintf(n->name, 16, "%s", s); return n; }
static SNode *sn_fn(const char *s, SNode *a) { SNode *n = sn_new(SN_FN, a, NULL); snprintf(n->name, 16, "%s", s); return n; }

static SNode *sn_clone(const SNode *n) {
    if (!n) return NULL;
    SNode *c = sn_new(n->type, sn_clone(n->l), sn_clone(n->r));
    c->num = n->num; memcpy(c->name, n->name, 16); return c;
}
static void sn_free(SNode *n) { if (!n) return; sn_free(n->l); sn_free(n->r); free(n); }

/* ---- Symbolic parser ---- */
static const char *sp;
static int sfail;
static void sskip(void) { while (isspace((unsigned char)*sp)) sp++; }
static SNode *s_expr(void);
static SNode *s_unary(void);

static SNode *s_primary(void) {
    sskip();
    if (*sp == '(') {
        sp++; SNode *n = s_expr(); sskip();
        if (*sp == ')') sp++; else sfail = 1;
        return n;
    }
    if (isdigit((unsigned char)*sp) || (*sp == '.' && isdigit((unsigned char)sp[1]))) {
        char *e; double v = strtod(sp, &e); sp = e; return sn_num(v);
    }
    if (isalpha((unsigned char)*sp)) {
        char id[16]; int k = 0;
        while (isalnum((unsigned char)*sp) && k < 15) id[k++] = *sp++;
        id[k] = '\0'; sskip();
        if (*sp == '(') {
            sp++; SNode *arg = s_expr(); sskip();
            if (*sp == ')') sp++; else sfail = 1;
            return sn_fn(id, arg);
        }
        return sn_var(id);
    }
    sfail = 1; return sn_num(0);
}
static SNode *s_power(void) {
    SNode *b = s_primary(); sskip();
    if (*sp == '^') { sp++; return sn_new(SN_POW, b, s_unary()); }
    return b;
}
static SNode *s_unary(void) {
    sskip();
    if (*sp == '-') { sp++; return sn_new(SN_NEG, s_unary(), NULL); }
    if (*sp == '+') { sp++; return s_unary(); }
    return s_power();
}
static SNode *s_term(void) {
    SNode *v = s_unary();
    for (;;) {
        sskip();
        if (*sp == '*') { sp++; v = sn_new(SN_MUL, v, s_unary()); }
        else if (*sp == '/') { sp++; v = sn_new(SN_DIV, v, s_unary()); }
        else if (*sp == '(' || isalpha((unsigned char)*sp)) { v = sn_new(SN_MUL, v, s_power()); }
        else return v;
    }
}
static SNode *s_expr(void) {
    SNode *v = s_term();
    for (;;) {
        sskip();
        if (*sp == '+') { sp++; v = sn_new(SN_ADD, v, s_term()); }
        else if (*sp == '-') { sp++; v = sn_new(SN_SUB, v, s_term()); }
        else return v;
    }
}

/* ---- Symbolic Differentiation ---- */
static SNode *sn_diff(const SNode *n, const char *v) {
    switch (n->type) {
        case SN_NUM: return sn_num(0);
        case SN_VAR: return sn_num(!strcmp(n->name, v) ? 1 : 0);
        case SN_NEG: return sn_new(SN_NEG, sn_diff(n->l, v), NULL);
        case SN_ADD: return sn_new(SN_ADD, sn_diff(n->l, v), sn_diff(n->r, v));
        case SN_SUB: return sn_new(SN_SUB, sn_diff(n->l, v), sn_diff(n->r, v));
        case SN_MUL: /* f'g + fg' */
            return sn_new(SN_ADD, sn_new(SN_MUL, sn_diff(n->l, v), sn_clone(n->r)),
                                  sn_new(SN_MUL, sn_clone(n->l), sn_diff(n->r, v)));
        case SN_DIV: /* (f'g - fg') / g^2 */
            return sn_new(SN_DIV,
                sn_new(SN_SUB, sn_new(SN_MUL, sn_diff(n->l, v), sn_clone(n->r)),
                               sn_new(SN_MUL, sn_clone(n->l), sn_diff(n->r, v))),
                sn_new(SN_POW, sn_clone(n->r), sn_num(2)));
        case SN_POW:
            if (n->r->type == SN_NUM) { /* c * f^(c-1) * f' */
                return sn_new(SN_MUL,
                    sn_new(SN_MUL, sn_num(n->r->num),
                           sn_new(SN_POW, sn_clone(n->l), sn_num(n->r->num - 1))),
                    sn_diff(n->l, v));
            }
            /* General f^g * (g' ln(f) + g f'/f) */
            return sn_new(SN_MUL, sn_clone(n),
                sn_new(SN_ADD,
                    sn_new(SN_MUL, sn_diff(n->r, v), sn_fn("ln", sn_clone(n->l))),
                    sn_new(SN_DIV, sn_new(SN_MUL, sn_clone(n->r), sn_diff(n->l, v)), sn_clone(n->l))));
        case SN_FN: {
            SNode *u = n->l, *du = sn_diff(u, v), *outer = NULL;
            if (!strcmp(n->name, "sin"))      outer = sn_fn("cos", sn_clone(u));
            else if (!strcmp(n->name, "cos")) outer = sn_new(SN_NEG, sn_fn("sin", sn_clone(u)), NULL);
            else if (!strcmp(n->name, "tan")) outer = sn_new(SN_DIV, sn_num(1), sn_new(SN_POW, sn_fn("cos", sn_clone(u)), sn_num(2)));
            else if (!strcmp(n->name, "exp")) outer = sn_fn("exp", sn_clone(u));
            else if (!strcmp(n->name, "ln"))  outer = sn_new(SN_DIV, sn_num(1), sn_clone(u));
            else if (!strcmp(n->name, "sqrt"))outer = sn_new(SN_DIV, sn_num(1), sn_new(SN_MUL, sn_num(2), sn_fn("sqrt", sn_clone(u))));
            else if (!strcmp(n->name, "sinh"))outer = sn_fn("cosh", sn_clone(u));
            else if (!strcmp(n->name, "cosh"))outer = sn_fn("sinh", sn_clone(u));
            else { sn_free(du); return sn_num(0); }
            return sn_new(SN_MUL, outer, du);
        }
    }
    return sn_num(0);
}

static int sn_eq(const SNode *a, const SNode *b) {
    if (!a && !b) return 1;
    if (!a || !b || a->type != b->type) return 0;
    if (a->type == SN_NUM) return fabs(a->num - b->num) < 1e-12;
    if (a->type == SN_VAR || a->type == SN_FN) if (strcmp(a->name, b->name)) return 0;
    return sn_eq(a->l, b->l) && sn_eq(a->r, b->r);
}

static SNode *sn_simplify(SNode *n) {
    if (!n) return NULL;
    n->l = sn_simplify(n->l);
    n->r = sn_simplify(n->r);
    if (n->type == SN_NEG) {
        if (n->l->type == SN_NUM) { double v = -n->l->num; sn_free(n); return sn_num(v); }
        if (n->l->type == SN_NEG) { SNode *x = n->l->l; n->l->l = NULL; sn_free(n); return x; }
    }
    if (n->type == SN_ADD) {
        if (n->l->type == SN_NUM && n->r->type == SN_NUM) { double v = n->l->num + n->r->num; sn_free(n); return sn_num(v); }
        if (n->l->type == SN_NUM && n->l->num == 0) { SNode *x = n->r; n->r = NULL; sn_free(n); return x; }
        if (n->r->type == SN_NUM && n->r->num == 0) { SNode *x = n->l; n->l = NULL; sn_free(n); return x; }
        if (sn_eq(n->l, n->r)) { SNode *x = sn_clone(n->l); sn_free(n); return sn_simplify(sn_new(SN_MUL, sn_num(2), x)); }
    }
    if (n->type == SN_SUB) {
        if (n->l->type == SN_NUM && n->r->type == SN_NUM) { double v = n->l->num - n->r->num; sn_free(n); return sn_num(v); }
        if (n->r->type == SN_NUM && n->r->num == 0) { SNode *x = n->l; n->l = NULL; sn_free(n); return x; }
        if (n->l->type == SN_NUM && n->l->num == 0) { SNode *x = n->r; n->r = NULL; sn_free(n); return sn_simplify(sn_new(SN_NEG, x, NULL)); }
        if (sn_eq(n->l, n->r)) { sn_free(n); return sn_num(0); }
    }
    if (n->type == SN_MUL) {
        if (n->l->type == SN_NUM && n->r->type == SN_NUM) { double v = n->l->num * n->r->num; sn_free(n); return sn_num(v); }
        if ((n->l->type == SN_NUM && n->l->num == 0) || (n->r->type == SN_NUM && n->r->num == 0)) { sn_free(n); return sn_num(0); }
        if (n->l->type == SN_NUM && n->l->num == 1) { SNode *x = n->r; n->r = NULL; sn_free(n); return x; }
        if (n->r->type == SN_NUM && n->r->num == 1) { SNode *x = n->l; n->l = NULL; sn_free(n); return x; }
        if (n->r->type == SN_NUM) { SNode *t = n->l; n->l = n->r; n->r = t; }
        if (n->l->type == SN_NUM && n->r->type == SN_MUL && n->r->l->type == SN_NUM) {
            double c = n->l->num * n->r->l->num; SNode *rest = n->r->r; n->r->r = NULL; sn_free(n);
            return sn_simplify(sn_new(SN_MUL, sn_num(c), rest));
        }
    }
    if (n->type == SN_DIV) {
        if (n->l->type == SN_NUM && n->l->num == 0) { sn_free(n); return sn_num(0); }
        if (n->r->type == SN_NUM && n->r->num == 1) { SNode *x = n->l; n->l = NULL; sn_free(n); return x; }
        if (n->l->type == SN_NUM && n->r->type == SN_NUM && n->r->num != 0) { double v = n->l->num / n->r->num; sn_free(n); return sn_num(v); }
    }
    if (n->type == SN_POW) {
        if (n->r->type == SN_NUM && n->r->num == 0) { sn_free(n); return sn_num(1); }
        if (n->r->type == SN_NUM && n->r->num == 1) { SNode *x = n->l; n->l = NULL; sn_free(n); return x; }
        if (n->l->type == SN_NUM && n->r->type == SN_NUM) { double v = pow(n->l->num, n->r->num); sn_free(n); return sn_num(v); }
    }
    return n;
}

static SNode *sn_expand(SNode *n) {
    if (!n) return NULL;
    n->l = sn_expand(n->l);
    n->r = sn_expand(n->r);
    if (n->type == SN_POW && n->r->type == SN_NUM && is_int_d(n->r->num) && n->r->num >= 2 && n->r->num <= 8) {
        int e = (int)n->r->num;
        SNode *acc = sn_clone(n->l);
        for (int i = 1; i < e; i++) acc = sn_expand(sn_new(SN_MUL, acc, sn_clone(n->l)));
        sn_free(n);
        return sn_simplify(acc);
    }
    if (n->type == SN_MUL) {
        if (n->l->type == SN_ADD || n->l->type == SN_SUB) {
            SType op = n->l->type;
            SNode *a = sn_expand(sn_new(SN_MUL, sn_clone(n->l->l), sn_clone(n->r)));
            SNode *b = sn_expand(sn_new(SN_MUL, sn_clone(n->l->r), sn_clone(n->r)));
            sn_free(n); return sn_simplify(sn_new(op, a, b));
        }
        if (n->r->type == SN_ADD || n->r->type == SN_SUB) {
            SType op = n->r->type;
            SNode *a = sn_expand(sn_new(SN_MUL, sn_clone(n->l), sn_clone(n->r->l)));
            SNode *b = sn_expand(sn_new(SN_MUL, sn_clone(n->l), sn_clone(n->r->r)));
            sn_free(n); return sn_simplify(sn_new(op, a, b));
        }
    }
    return sn_simplify(n);
}

static int prec(SType t) {
    if (t == SN_ADD || t == SN_SUB) return 1;
    if (t == SN_MUL || t == SN_DIV) return 2;
    if (t == SN_NEG) return 3;
    if (t == SN_POW) return 4;
    return 5;
}

static void sn_print(const SNode *n, int pprec) {
    int my = prec(n->type), par = my < pprec;
    if (par) cprintf("(");
    switch (n->type) {
        case SN_NUM: cprintf("%s", fm(n->num)); break;
        case SN_VAR: cprintf("%s", n->name); break;
        case SN_NEG: cprintf("-"); sn_print(n->l, my); break;
        case SN_ADD: sn_print(n->l, my); cprintf(" + "); sn_print(n->r, my); break;
        case SN_SUB: sn_print(n->l, my); cprintf(" - "); sn_print(n->r, my + 1); break;
        case SN_MUL: sn_print(n->l, my); cprintf("*"); sn_print(n->r, my); break;
        case SN_DIV: sn_print(n->l, my); cprintf("/"); sn_print(n->r, my + 1); break;
        case SN_POW: sn_print(n->l, my + 1); cprintf("^"); sn_print(n->r, my); break;
        case SN_FN:  cprintf("%s(", n->name); sn_print(n->l, 0); cprintf(")"); break;
    }
    if (par) cprintf(")");
}

void cmd_symdiff(char *rest) {
    char var[16] = "x";
    char *s = trim(rest);
    if (!strncmp(s, "d/d", 3) && isalpha((unsigned char)s[3])) {
        var[0] = s[3]; var[1] = '\0'; s = trim(s + 4);
    }
    sp = s; sfail = 0;
    SNode *ast = s_expr(); sskip();
    if (sfail || *sp) { sn_free(ast); out_error("could not parse symbolic expression"); return; }
    SNode *d = sn_simplify(sn_diff(ast, var));
    cprintf("= "); sn_print(d, 0); cprintf("\n");
    sn_free(ast); sn_free(d);
}

void cmd_simplify(char *rest) {
    sp = trim(rest); sfail = 0;
    SNode *ast = s_expr(); sskip();
    if (sfail || *sp) { sn_free(ast); out_error("could not parse expression"); return; }
    ast = sn_simplify(ast);
    cprintf("= "); sn_print(ast, 0); cprintf("\n");
    sn_free(ast);
}

void cmd_expand(char *rest) {
    sp = trim(rest); sfail = 0;
    SNode *ast = s_expr(); sskip();
    if (sfail || *sp) { sn_free(ast); out_error("could not parse expression"); return; }
    ast = sn_expand(ast);
    cprintf("= "); sn_print(ast, 0); cprintf("\n");
    sn_free(ast);
}