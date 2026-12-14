#include "calc.h"

/* ================================================================== */
/*  Arbitrary-precision BigInt (base 10^9)                            */
/* ================================================================== */
void bi_init(BigInt *a) { a->d = NULL; a->len = 0; a->cap = 0; a->sign = 1; }
void bi_free(BigInt *a) { free(a->d); a->d = NULL; a->len = a->cap = 0; a->sign = 1; }

static void bi_reserve(BigInt *a, int n) {
    if (n <= a->cap) return;
    int nc = a->cap ? a->cap : 8;
    while (nc < n) nc *= 2;
    a->d = realloc(a->d, (size_t)nc * sizeof(uint32_t));
    a->cap = nc;
}

static void bi_norm(BigInt *a) {
    while (a->len > 0 && a->d[a->len - 1] == 0) a->len--;
    if (a->len == 0) a->sign = 1;
}

void bi_from_ll(BigInt *a, long long v) {
    a->len = 0;
    if (v < 0) { a->sign = -1; v = -v; } else a->sign = 1;
    unsigned long long u = (unsigned long long)v;
    while (u > 0) {
        bi_reserve(a, a->len + 1);
        a->d[a->len++] = (uint32_t)(u % BI_BASE);
        u /= BI_BASE;
    }
}

void bi_copy(BigInt *dst, const BigInt *src) {
    if (dst == src) return;
    bi_reserve(dst, src->len);
    if (src->len > 0) memcpy(dst->d, src->d, (size_t)src->len * sizeof(uint32_t));
    dst->len = src->len;
    dst->sign = src->sign;
}

static int bi_cmp_abs(const BigInt *a, const BigInt *b) {
    if (a->len != b->len) return a->len < b->len ? -1 : 1;
    for (int i = a->len - 1; i >= 0; i--)
        if (a->d[i] != b->d[i]) return a->d[i] < b->d[i] ? -1 : 1;
    return 0;
}

static void bi_add_abs(BigInt *r, const BigInt *a, const BigInt *b) {
    int n = a->len > b->len ? a->len : b->len;
    BigInt t; bi_init(&t); bi_reserve(&t, n + 1);
    uint64_t carry = 0;
    for (int i = 0; i < n || carry; i++) {
        uint64_t cur = carry + (i < a->len ? a->d[i] : 0) + (i < b->len ? b->d[i] : 0);
        t.d[t.len++] = (uint32_t)(cur % BI_BASE);
        carry = cur / BI_BASE;
    }
    bi_copy(r, &t); bi_free(&t);
}

static void bi_sub_abs(BigInt *r, const BigInt *a, const BigInt *b) {
    BigInt t; bi_init(&t); bi_reserve(&t, a->len);
    int64_t borrow = 0;
    for (int i = 0; i < a->len; i++) {
        int64_t cur = (int64_t)a->d[i] - borrow - (i < b->len ? (int64_t)b->d[i] : 0);
        if (cur < 0) { cur += BI_BASE; borrow = 1; } else borrow = 0;
        t.d[t.len++] = (uint32_t)cur;
    }
    bi_norm(&t); bi_copy(r, &t); bi_free(&t);
}

void bi_add(BigInt *r, const BigInt *a, const BigInt *b) {
    if (a->sign == b->sign) {
        int s = a->sign; bi_add_abs(r, a, b); r->sign = s;
    } else if (bi_cmp_abs(a, b) >= 0) {
        int s = a->sign; bi_sub_abs(r, a, b); r->sign = r->len ? s : 1;
    } else {
        int s = b->sign; bi_sub_abs(r, b, a); r->sign = r->len ? s : 1;
    }
}

void bi_sub(BigInt *r, const BigInt *a, const BigInt *b) {
    BigInt nb = *b; nb.sign = b->len ? -b->sign : 1;
    bi_add(r, a, &nb);
}

void bi_mul(BigInt *r, const BigInt *a, const BigInt *b) {
    if (a->len == 0 || b->len == 0) { bi_from_ll(r, 0); return; }
    BigInt t; bi_init(&t); bi_reserve(&t, a->len + b->len + 1);
    memset(t.d, 0, (size_t)(a->len + b->len + 1) * sizeof(uint32_t));
    t.len = a->len + b->len;
    for (int i = 0; i < a->len; i++) {
        uint64_t carry = 0;
        for (int j = 0; j < b->len || carry; j++) {
            uint64_t cur = t.d[i + j] + carry +
                           (j < b->len ? (uint64_t)a->d[i] * b->d[j] : 0);
            t.d[i + j] = (uint32_t)(cur % BI_BASE);
            carry = cur / BI_BASE;
        }
    }
    t.sign = a->sign * b->sign;
    bi_norm(&t); bi_copy(r, &t); bi_free(&t);
}

static void bi_mul_u32(BigInt *a, uint32_t m) {
    if (m == 0 || a->len == 0) { bi_from_ll(a, 0); return; }
    uint64_t carry = 0;
    for (int i = 0; i < a->len; i++) {
        uint64_t cur = (uint64_t)a->d[i] * m + carry;
        a->d[i] = (uint32_t)(cur % BI_BASE);
        carry = cur / BI_BASE;
    }
    if (carry) { bi_reserve(a, a->len + 1); a->d[a->len++] = (uint32_t)carry; }
}

static void bi_add_u32(BigInt *a, uint32_t v) {
    uint64_t carry = v;
    for (int i = 0; i < a->len && carry; i++) {
        uint64_t cur = (uint64_t)a->d[i] + carry;
        a->d[i] = (uint32_t)(cur % BI_BASE);
        carry = cur / BI_BASE;
    }
    if (carry) { bi_reserve(a, a->len + 1); a->d[a->len++] = (uint32_t)carry; }
}

int bi_divmod(BigInt *q, BigInt *rem, const BigInt *a, const BigInt *b) {
    if (b->len == 0) return 0;
    BigInt absb; bi_init(&absb); bi_copy(&absb, b); absb.sign = 1;
    BigInt cur, qt; bi_init(&cur); bi_init(&qt);
    bi_reserve(&qt, a->len + 1);
    qt.len = a->len;
    if (a->len > 0) memset(qt.d, 0, (size_t)a->len * sizeof(uint32_t));

    for (int i = a->len - 1; i >= 0; i--) {
        bi_mul_u32(&cur, BI_BASE);
        bi_add_u32(&cur, a->d[i]);
        /* Binary search quotient digit in [0, BI_BASE-1] */
        uint32_t lo = 0, hi = BI_BASE - 1, best = 0;
        if (bi_cmp_abs(&cur, &absb) >= 0) {
            while (lo <= hi) {
                uint32_t mid = lo + (hi - lo) / 2;
                BigInt prod; bi_init(&prod); bi_copy(&prod, &absb);
                bi_mul_u32(&prod, mid);
                int c = bi_cmp_abs(&prod, &cur);
                bi_free(&prod);
                if (c <= 0) { best = mid; lo = mid + 1; }
                else { if (mid == 0) break; hi = mid - 1; }
            }
            if (best > 0) {
                BigInt prod; bi_init(&prod); bi_copy(&prod, &absb);
                bi_mul_u32(&prod, best);
                bi_sub_abs(&cur, &cur, &prod);
                bi_free(&prod);
            }
        }
        qt.d[i] = best;
    }
    qt.sign = a->sign * b->sign; bi_norm(&qt);
    cur.sign = cur.len ? a->sign : 1;
    if (q) bi_copy(q, &qt);
    if (rem) bi_copy(rem, &cur);
    bi_free(&absb); bi_free(&cur); bi_free(&qt);
    return 1;
}

int bi_pow(BigInt *r, const BigInt *b, unsigned long e) {
    if (e > 200000) return 0;
    BigInt res, base; bi_init(&res); bi_init(&base);
    bi_from_ll(&res, 1); bi_copy(&base, b);
    while (e > 0) {
        if (e & 1) bi_mul(&res, &res, &base);
        e >>= 1;
        if (e) bi_mul(&base, &base, &base);
    }
    bi_copy(r, &res); bi_free(&res); bi_free(&base);
    return 1;
}

int bi_fact(BigInt *r, unsigned long n) {
    if (n > 10000) return 0;
    bi_from_ll(r, 1);
    for (unsigned long i = 2; i <= n; i++) bi_mul_u32(r, (uint32_t)i);
    return 1;
}

void bi_gcd(BigInt *r, const BigInt *a, const BigInt *b) {
    BigInt x, y, rem; bi_init(&x); bi_init(&y); bi_init(&rem);
    bi_copy(&x, a); x.sign = 1;
    bi_copy(&y, b); y.sign = 1;
    while (y.len > 0) {
        bi_divmod(NULL, &rem, &x, &y);
        bi_copy(&x, &y);
        bi_copy(&y, &rem);
    }
    bi_copy(r, &x);
    bi_free(&x); bi_free(&y); bi_free(&rem);
}

char *bi_to_str(const BigInt *a) {
    if (a->len == 0) return strdup("0");
    size_t sz = (size_t)a->len * 9 + 4;
    char *buf = malloc(sz);
    int pos = 0;
    if (a->sign < 0) buf[pos++] = '-';
    pos += snprintf(buf + pos, sz - pos, "%u", a->d[a->len - 1]);
    for (int i = a->len - 2; i >= 0; i--)
        pos += snprintf(buf + pos, sz - pos, "%09u", a->d[i]);
    return buf;
}

/* ---- BigInt Expression Parser ---- */
static const char *bp;
static char *berr;
static size_t berrsz;
static int bfail;

static void bskip(void) { while (isspace((unsigned char)*bp)) bp++; }
static void bseterr(const char *m) { if (!bfail) { bfail = 1; snprintf(berr, berrsz, "%s", m); } }
static void bi_expr(BigInt *out);

static void bi_primary(BigInt *out) {
    bskip();
    if (bfail) return;
    if (*bp == '(') {
        bp++; bi_expr(out); bskip();
        if (*bp == ')') bp++; else bseterr("missing ')'");
        return;
    }
    if (isdigit((unsigned char)*bp)) {
        bi_from_ll(out, 0);
        while (isdigit((unsigned char)*bp)) {
            bi_mul_u32(out, 10);
            bi_add_u32(out, (uint32_t)(*bp - '0'));
            bp++;
        }
        return;
    }
    bseterr("expected integer in BigInt expression");
}

static void bi_postfix(BigInt *out) {
    bi_primary(out);
    for (;;) {
        bskip();
        if (!bfail && *bp == '!') {
            bp++;
            if (out->sign < 0 || out->len > 1) { bseterr("factorial out of range"); return; }
            unsigned long n = out->len ? out->d[0] : 0;
            if (!bi_fact(out, n)) bseterr("factorial too large (max 10000!)");
        } else break;
    }
}

static void bi_unary(BigInt *out);

static void bi_power(BigInt *out) {
    bi_postfix(out);
    bskip();
    if (!bfail && (*bp == '^' || (bp[0] == '*' && bp[1] == '*'))) {
        bp += (*bp == '^') ? 1 : 2;
        BigInt ex; bi_init(&ex); bi_unary(&ex);
        if (!bfail) {
            if (ex.sign < 0 || ex.len > 1) bseterr("BigInt exponent must be non-negative integer");
            else if (!bi_pow(out, out, ex.len ? ex.d[0] : 0)) bseterr("exponent too large");
        }
        bi_free(&ex);
    }
}

static void bi_unary(BigInt *out) {
    bskip();
    if (*bp == '-') { bp++; bi_unary(out); if (out->len) out->sign = -out->sign; return; }
    if (*bp == '+') { bp++; bi_unary(out); return; }
    bi_power(out);
}

static void bi_term(BigInt *out) {
    bi_unary(out);
    for (;;) {
        bskip(); if (bfail) return;
        if (*bp == '*' || *bp == '/' || *bp == '%') {
            char op = *bp++;
            BigInt r; bi_init(&r); bi_unary(&r);
            if (!bfail) {
                if (op == '*') bi_mul(out, out, &r);
                else if (op == '/') { if (!bi_divmod(out, NULL, out, &r)) bseterr("division by zero"); }
                else { if (!bi_divmod(NULL, out, out, &r)) bseterr("modulo by zero"); }
            }
            bi_free(&r);
        } else return;
    }
}

static void bi_expr(BigInt *out) {
    bi_term(out);
    for (;;) {
        bskip(); if (bfail) return;
        if (*bp == '+' || *bp == '-') {
            char op = *bp++;
            BigInt r; bi_init(&r); bi_term(&r);
            if (!bfail) { if (op == '+') bi_add(out, out, &r); else bi_sub(out, out, &r); }
            bi_free(&r);
        } else return;
    }
}

int bi_eval_expr(const char *s, BigInt *out, char *errbuf, size_t errsz) {
    bp = s; berr = errbuf; berrsz = errsz; bfail = 0;
    bi_from_ll(out, 0);
    bi_expr(out);
    bskip();
    if (!bfail && *bp) bseterr("unexpected token in BigInt expression");
    return !bfail;
}

/* Auto-detect large pure-integer factorial/power expressions like 100! or 2^200 */
int bi_should_auto(const char *s) {
    int has_big_op = 0;
    for (const char *q = s; *q; q++) {
        unsigned char c = (unsigned char)*q;
        if (c == '!' || c == '^') has_big_op = 1;
        else if (c == '.' || c == '/' || isalpha(c) || c == '_') return 0;
    }
    return has_big_op;
}

/* ================================================================== */
/*  Exact Rational Arithmetic (BigInt / BigInt)                       */
/* ================================================================== */
void rat_init(Rat *r) { bi_init(&r->num); bi_init(&r->den); bi_from_ll(&r->den, 1); }
void rat_free(Rat *r) { bi_free(&r->num); bi_free(&r->den); }

static void rat_reduce(Rat *r) {
    if (r->den.sign < 0) { r->den.sign = 1; if (r->num.len) r->num.sign = -r->num.sign; }
    if (r->num.len == 0) { bi_from_ll(&r->den, 1); return; }
    BigInt g; bi_init(&g); bi_gcd(&g, &r->num, &r->den);
    if (!(g.len == 1 && g.d[0] == 1)) {
        bi_divmod(&r->num, NULL, &r->num, &g);
        bi_divmod(&r->den, NULL, &r->den, &g);
    }
    bi_free(&g);
}

static void rat_add(Rat *o, const Rat *a, const Rat *b) {
    BigInt t1, t2; bi_init(&t1); bi_init(&t2);
    bi_mul(&t1, &a->num, &b->den); bi_mul(&t2, &b->num, &a->den);
    bi_add(&o->num, &t1, &t2);
    bi_mul(&o->den, &a->den, &b->den);
    bi_free(&t1); bi_free(&t2);
    rat_reduce(o);
}

static void rat_sub(Rat *o, const Rat *a, const Rat *b) {
    BigInt t1, t2; bi_init(&t1); bi_init(&t2);
    bi_mul(&t1, &a->num, &b->den); bi_mul(&t2, &b->num, &a->den);
    bi_sub(&o->num, &t1, &t2);
    bi_mul(&o->den, &a->den, &b->den);
    bi_free(&t1); bi_free(&t2);
    rat_reduce(o);
}

static void rat_mul(Rat *o, const Rat *a, const Rat *b) {
    bi_mul(&o->num, &a->num, &b->num);
    bi_mul(&o->den, &a->den, &b->den);
    rat_reduce(o);
}

static int rat_div(Rat *o, const Rat *a, const Rat *b) {
    if (b->num.len == 0) return 0;
    BigInt tn, td; bi_init(&tn); bi_init(&td);
    bi_mul(&tn, &a->num, &b->den);
    bi_mul(&td, &a->den, &b->num);
    bi_copy(&o->num, &tn); bi_copy(&o->den, &td);
    bi_free(&tn); bi_free(&td);
    rat_reduce(o);
    return 1;
}

char *rat_to_str(const Rat *r) {
    char *ns = bi_to_str(&r->num);
    if (r->den.len == 1 && r->den.d[0] == 1) return ns;
    char *ds = bi_to_str(&r->den);
    size_t sz = strlen(ns) + strlen(ds) + 2;
    char *res = malloc(sz);
    snprintf(res, sz, "%s/%s", ns, ds);
    free(ns); free(ds);
    return res;
}

static const char *rp;
static char *rerr;
static size_t rerrsz;
static int rfail;
static void rskip(void) { while (isspace((unsigned char)*rp)) rp++; }
static void rseterr(const char *m) { if (!rfail) { rfail = 1; snprintf(rerr, rerrsz, "%s", m); } }
static void rat_expr(Rat *o);
static void rat_unary(Rat *o);

static void rat_primary(Rat *o) {
    rskip();
    if (rfail) return;
    if (*rp == '(') {
        rp++; rat_expr(o); rskip();
        if (*rp == ')') rp++; else rseterr("missing ')'");
        return;
    }
    if (isdigit((unsigned char)*rp) || (*rp == '.' && isdigit((unsigned char)rp[1]))) {
        bi_from_ll(&o->num, 0); bi_from_ll(&o->den, 1);
        while (isdigit((unsigned char)*rp)) { bi_mul_u32(&o->num, 10); bi_add_u32(&o->num, (uint32_t)(*rp++ - '0')); }
        if (*rp == '.') {
            rp++;
            while (isdigit((unsigned char)*rp)) {
                bi_mul_u32(&o->num, 10); bi_add_u32(&o->num, (uint32_t)(*rp++ - '0'));
                bi_mul_u32(&o->den, 10);
            }
        }
        rat_reduce(o);
        return;
    }
    rseterr("non-rational token");
}

static void rat_power(Rat *o) {
    rat_primary(o);
    rskip();
    if (!rfail && *rp == '^') {
        rp++;
        Rat ex; rat_init(&ex); rat_unary(&ex);
        if (!rfail) {
            if (!(ex.den.len == 1 && ex.den.d[0] == 1) || ex.num.len > 1) {
                rseterr("non-integer exponent");
            } else {
                unsigned long e = ex.num.len ? ex.num.d[0] : 0;
                if (ex.num.sign < 0) {
                    if (o->num.len == 0) rseterr("division by zero");
                    else { BigInt tmp = o->num; o->num = o->den; o->den = tmp; }
                }
                if (!rfail && (!bi_pow(&o->num, &o->num, e) || !bi_pow(&o->den, &o->den, e)))
                    rseterr("exponent too large");
                rat_reduce(o);
            }
        }
        rat_free(&ex);
    }
}

static void rat_unary(Rat *o) {
    rskip();
    if (*rp == '-') { rp++; rat_unary(o); if (o->num.len) o->num.sign = -o->num.sign; return; }
    if (*rp == '+') { rp++; rat_unary(o); return; }
    rat_power(o);
}

static void rat_term(Rat *o) {
    rat_unary(o);
    for (;;) {
        rskip(); if (rfail) return;
        if (*rp == '*' || *rp == '/') {
            char op = *rp++;
            Rat r; rat_init(&r); rat_unary(&r);
            if (!rfail) {
                if (op == '*') rat_mul(o, o, &r);
                else if (!rat_div(o, o, &r)) rseterr("division by zero");
            }
            rat_free(&r);
        } else return;
    }
}

static void rat_expr(Rat *o) {
    rat_term(o);
    for (;;) {
        rskip(); if (rfail) return;
        if (*rp == '+' || *rp == '-') {
            char op = *rp++;
            Rat r; rat_init(&r); rat_term(&r);
            if (!rfail) { if (op == '+') rat_add(o, o, &r); else rat_sub(o, o, &r); }
            rat_free(&r);
        } else return;
    }
}

int rat_eval_expr(const char *s, Rat *out, char *errbuf, size_t errsz) {
    rp = s; rerr = errbuf; rerrsz = errsz; rfail = 0;
    rat_init(out);
    rat_expr(out);
    rskip();
    if (!rfail && *rp) rseterr("unexpected token");
    return !rfail;
}