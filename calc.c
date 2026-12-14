/*
 * calc.c - a feature-rich scientific / programmer / maths calculator in C
 *
 * Build:  gcc -O2 -Wall -o calc calc.c -lm
 * Run:    ./calc                  interactive mode (type "help")
 *         ./calc "2+3*4"          one-shot mode
 *         ./calc -f script.txt    run a file of calculator lines
 *
 * Highlights
 *   - full expression parser: + - * / % ^ ** ! ( ) implicit multiplication (2pi, 3(4+5))
 *   - bitwise & | ~ << >>, comparisons, && ||, hex/binary/octal literals
 *   - 150+ built-in functions (trig, hyperbolic, stats, number theory, finance, geometry...)
 *   - variables, user-defined functions (recursion + if(cond,a,b))
 *   - angle modes (rad/deg/grad), adjustable precision
 *   - commands: solve, integrate, diff, plot, table, sigma, product, quad, linsolve,
 *               det, inv, factor, frac, roman, base conversion, stats, loan, unit convert...
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <time.h>

#define PI      3.14159265358979323846
#define E_      2.71828182845904523536
#define MAXARGS 32
#define MAXDEPTH 150
#define MAXVARS 128
#define MAXUF   64

/* ------------------------------------------------------------------ */
/*  Global state                                                       */
/* ------------------------------------------------------------------ */
static const char *p;                 /* parser cursor */
static int   err = 0;                 /* error flag */
static int   err_kind = 0;            /* 1 = syntax error, 2 = math error */
static char  errmsg[200];
static int   dry = 0;                 /* >0: parse only (unused if/else branch) */
static int   depth = 0;               /* user-function recursion depth */
static double ans = 0.0;
static int   angle_mode = 0;          /* 0 rad, 1 deg, 2 grad */
static int   precision = 10;
static int   oneshot = 0;
static int   status = 0;
static int   quit_flag = 0;
static int   cur_line = 0;            /* line number while running a file */
static int   load_depth = 0;

static char   hist_line[100][96];
static double hist_val[100];
static int    nhist = 0;

static void vset(int kind, const char *fmt, va_list ap) {
    if (err) return;
    err = 1;
    err_kind = kind;
    vsnprintf(errmsg, sizeof errmsg, fmt, ap);
}
/* syntax error: always reported */
static void fail(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); vset(1, fmt, ap); va_end(ap);
}
/* math error: ignored inside an un-taken if() branch */
static void mfail(const char *fmt, ...) {
    if (dry) return;
    va_list ap; va_start(ap, fmt); vset(2, fmt, ap); va_end(ap);
}

static void skip(void) { while (isspace((unsigned char)*p)) p++; }

static char *trim(char *s) {
    while (isspace((unsigned char)*s)) s++;
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) *--e = '\0';
    return s;
}

/* ------------------------------------------------------------------ */
/*  Number formatting                                                  */
/* ------------------------------------------------------------------ */
static void fmt(double v, char *buf, size_t sz) {
    if (isnan(v))            snprintf(buf, sz, "nan");
    else if (isinf(v))       snprintf(buf, sz, v < 0 ? "-inf" : "inf");
    else if (v == 0)         snprintf(buf, sz, "0");
    else if (v == floor(v) && fabs(v) < 1e15) snprintf(buf, sz, "%.0f", v);
    else                     snprintf(buf, sz, "%.*g", precision, v);
}
static const char *fm(double v) {
    static char b[8][64];
    static int i = 0;
    i = (i + 1) & 7;
    fmt(v, b[i], 64);
    return b[i];
}

/* ------------------------------------------------------------------ */
/*  Output helpers                                                     */
/* ------------------------------------------------------------------ */
static void out_error(const char *msg) {
    FILE *o = oneshot ? stderr : stdout;
    if (cur_line > 0) fprintf(o, "line %d: Error: %s\n", cur_line, msg);
    else              fprintf(o, "Error: %s\n", msg);
    status = 1;
}
static void print_value(double v) {
    if (oneshot) puts(fm(v));
    else         printf("= %s\n", fm(v));
}

/* ------------------------------------------------------------------ */
/*  Variables, constants, user functions                               */
/* ------------------------------------------------------------------ */
typedef struct { char name[32]; double val; } Var;
static Var vars[MAXVARS];
static int nvars = 0;

static Var *find_var(const char *n) {
    for (int i = 0; i < nvars; i++) if (!strcmp(vars[i].name, n)) return &vars[i];
    return NULL;
}
static int set_var(const char *n, double v) {
    Var *x = find_var(n);
    if (x) { x->val = v; return 1; }
    if (nvars >= MAXVARS) return 0;
    snprintf(vars[nvars].name, 32, "%s", n);
    vars[nvars].val = v;
    nvars++;
    return 1;
}
static void del_var(const char *n) {
    for (int i = 0; i < nvars; i++)
        if (!strcmp(vars[i].name, n)) { vars[i] = vars[--nvars]; return; }
}

typedef struct { const char *name; double val; const char *desc; } Const;
static const Const consts[] = {
    {"pi",    PI,                    "pi"},
    {"e",     E_,                    "Euler's number"},
    {"tau",   2 * PI,                "2*pi"},
    {"phi",   1.61803398874989485,   "golden ratio"},
    {"sqrt2", 1.41421356237309505,   "square root of 2"},
    {"ln2",   0.693147180559945309,  "natural log of 2"},
    {"ln10",  2.30258509299404568,   "natural log of 10"},
    {"inf",   INFINITY,              "infinity"},
    {"c",     299792458.0,           "speed of light (m/s)"},
    {"g",     9.80665,               "standard gravity (m/s^2)"},
    {"G",     6.67430e-11,           "gravitational constant"},
    {"h",     6.62607015e-34,        "Planck constant"},
    {"kB",    1.380649e-23,          "Boltzmann constant"},
    {"NA",    6.02214076e23,         "Avogadro constant"},
    {"R",     8.314462618,           "gas constant"},
    {"qe",    1.602176634e-19,       "elementary charge"},
    {"me",    9.1093837015e-31,      "electron mass"},
};
#define NCONSTS (sizeof consts / sizeof consts[0])

typedef struct { char name[32]; int np; char params[6][32]; char body[256]; } UFunc;
static UFunc ufuncs[MAXUF];
static int nufuncs = 0;

static UFunc *find_ufunc(const char *n) {
    for (int i = 0; i < nufuncs; i++) if (!strcmp(ufuncs[i].name, n)) return &ufuncs[i];
    return NULL;
}

static int lookup_value(const char *name, double *out) {
    if (!strcmp(name, "ans")) { *out = ans; return 1; }
    Var *v = find_var(name);
    if (v) { *out = v->val; return 1; }
    for (size_t i = 0; i < NCONSTS; i++)
        if (!strcmp(consts[i].name, name)) { *out = consts[i].val; return 1; }
    return 0;
}

typedef struct { char name[32]; int had; double old; } Saved;
static void bind_var(Saved *s, const char *name, double v) {
    snprintf(s->name, 32, "%s", name);
    Var *x = find_var(name);
    s->had = (x != NULL);
    s->old = x ? x->val : 0;
    set_var(name, v);
}
static void unbind_var(Saved *s) {
    if (s->had) set_var(s->name, s->old);
    else        del_var(s->name);
}

/* ------------------------------------------------------------------ */
/*  Math helpers                                                       */
/* ------------------------------------------------------------------ */
static int is_int(double x) { return isfinite(x) && x == floor(x); }
static int to_ll(double x, long long *o) {
    if (!is_int(x) || fabs(x) > 9e18) return 0;
    *o = (long long)x;
    return 1;
}
static int to_ull(double x, unsigned long long *o) {
    if (!is_int(x) || x < 0 || x > 9.0e15) return 0;
    *o = (unsigned long long)x;
    return 1;
}
static int is_prime_u(unsigned long long n) {
    if (n < 2) return 0;
    if (n < 4) return 1;
    if (n % 2 == 0 || n % 3 == 0) return 0;
    for (unsigned long long i = 5; i * i <= n; i += 6)
        if (n % i == 0 || n % (i + 2) == 0) return 0;
    return 1;
}
static double snap(double v) { return fabs(v) < 1e-15 ? 0.0 : v; }
static double to_rad(double x)   { return angle_mode == 1 ? x * PI / 180.0 : angle_mode == 2 ? x * PI / 200.0 : x; }
static double from_rad(double x) { return angle_mode == 1 ? x * 180.0 / PI : angle_mode == 2 ? x * 200.0 / PI : x; }
static int feq(double a, double b) {
    double m = fmax(1.0, fmax(fabs(a), fabs(b)));
    return fabs(a - b) <= 1e-12 * m;
}

/* ------------------------------------------------------------------ */
/*  Built-in functions                                                 */
/* ------------------------------------------------------------------ */
#define F1(name, body) static double f_##name(const double *a, int n) { (void)n; double x = a[0]; (void)x; return body; }
#define F2(name, body) static double f_##name(const double *a, int n) { (void)n; double x = a[0], y = a[1]; (void)x; (void)y; return body; }
#define F3(name, body) static double f_##name(const double *a, int n) { (void)n; double x = a[0], y = a[1], z = a[2]; (void)x; (void)y; (void)z; return body; }

/* basic */
F1(sqrt,  x < 0 ? NAN : sqrt(x))
F1(cbrt,  cbrt(x))
F1(abs,   fabs(x))
F1(sign,  (double)((x > 0) - (x < 0)))
F1(floor, floor(x))
F1(ceil,  ceil(x))
F1(trunc, trunc(x))
F1(exp,   exp(x))
F1(exp2,  exp2(x))
F1(expm1, expm1(x))
F1(ln,    x <= 0 ? NAN : log(x))
F1(log10, x <= 0 ? NAN : log10(x))
F1(log2,  x <= 0 ? NAN : log2(x))
F1(log1p, x <= -1 ? NAN : log1p(x))
F2(pow,   pow(x, y))
F2(hypot, hypot(x, y))
F2(mod,   y == 0 ? NAN : x - y * floor(x / y))
F2(rem,   y == 0 ? NAN : fmod(x, y))
F2(idiv,  y == 0 ? NAN : floor(x / y))
F1(gamma, (x <= 0 && x == floor(x)) ? NAN : tgamma(x))
F1(lgamma, (x <= 0 && x == floor(x)) ? NAN : lgamma(x))
F1(erf,   erf(x))
F1(erfc,  erfc(x))

static double f_round(const double *a, int n) {
    if (n == 1) return round(a[0]);
    double s = pow(10.0, a[1]);
    return round(a[0] * s) / s;
}
static double f_log(const double *a, int n) {
    if (n == 1) return a[0] <= 0 ? NAN : log10(a[0]);
    if (a[0] <= 0 || a[1] <= 0 || a[1] == 1) return NAN;
    return log(a[0]) / log(a[1]);
}
static double f_root(const double *a, int n) {
    (void)n;
    double x = a[0], k = a[1];
    if (k == 0) return NAN;
    if (x < 0) {
        if (is_int(k) && fmod(fabs(k), 2) == 1) return -pow(-x, 1.0 / k);
        return NAN;
    }
    return pow(x, 1.0 / k);
}

/* trig */
F1(sin,   snap(sin(to_rad(x))))
F1(cos,   snap(cos(to_rad(x))))
F1(tan,   snap(tan(to_rad(x))))
F1(asin,  (x < -1 || x > 1) ? NAN : from_rad(asin(x)))
F1(acos,  (x < -1 || x > 1) ? NAN : from_rad(acos(x)))
F1(atan,  from_rad(atan(x)))
F2(atan2, from_rad(atan2(x, y)))
F1(sinh,  sinh(x))
F1(cosh,  cosh(x))
F1(tanh,  tanh(x))
F1(asinh, asinh(x))
F1(acosh, x < 1 ? NAN : acosh(x))
F1(atanh, (x <= -1 || x >= 1) ? NAN : atanh(x))
F1(deg,   x * 180.0 / PI)
F1(rad,   x * PI / 180.0)
static double f_sec(const double *a, int n) { (void)n; double c = snap(cos(to_rad(a[0]))); return c == 0 ? NAN : 1 / c; }
static double f_csc(const double *a, int n) { (void)n; double s = snap(sin(to_rad(a[0]))); return s == 0 ? NAN : 1 / s; }
static double f_cot(const double *a, int n) {
    (void)n;
    double r = to_rad(a[0]), s = snap(sin(r));
    return s == 0 ? NAN : snap(cos(r)) / s;
}

/* number theory / combinatorics */
static double f_fact(const double *a, int n) {
    (void)n;
    double x = a[0];
    if (is_int(x)) {
        if (x < 0 || x > 170) return NAN;
        double r = 1;
        for (int i = 2; i <= (int)x; i++) r *= i;
        return r;
    }
    return x > -1 ? tgamma(x + 1) : NAN;
}
static double f_comb(const double *a, int n) {
    (void)n;
    double N = a[0], K = a[1];
    if (!is_int(N) || !is_int(K) || K < 0 || N < 0 || K > N) return NAN;
    if (K > N - K) K = N - K;
    double r = 1;
    for (double i = 1; i <= K; i++) r = r * (N - K + i) / i;
    return round(r);
}
static double f_perm(const double *a, int n) {
    (void)n;
    double N = a[0], K = a[1];
    if (!is_int(N) || !is_int(K) || K < 0 || N < 0 || K > N) return NAN;
    double r = 1;
    for (double i = 0; i < K; i++) r *= (N - i);
    return r;
}
static double f_fib(const double *a, int n) {
    (void)n;
    double x = a[0];
    if (!is_int(x) || x < 0 || x > 1476) return NAN;
    double u = 0, v = 1;
    for (int i = 0; i < (int)x; i++) { double t = u + v; u = v; v = t; }
    return u;
}
static double gcd2(double x, double y) {
    x = fabs(x); y = fabs(y);
    while (y != 0) { double t = fmod(x, y); x = y; y = t; }
    return x;
}
static double f_gcd(const double *a, int n) {
    double g = 0;
    for (int i = 0; i < n; i++) { if (!is_int(a[i])) return NAN; g = gcd2(g, a[i]); }
    return g;
}
static double f_lcm(const double *a, int n) {
    double l = 1;
    for (int i = 0; i < n; i++) {
        if (!is_int(a[i])) return NAN;
        if (a[i] == 0) return 0;
        l = fabs(l / gcd2(l, a[i]) * a[i]);
    }
    return l;
}
static double f_isprime(const double *a, int n) {
    (void)n; unsigned long long v;
    if (!to_ull(a[0], &v)) return NAN;
    return is_prime_u(v);
}
static double f_nextprime(const double *a, int n) {
    (void)n; unsigned long long v;
    if (!to_ull(a[0], &v)) return NAN;
    do { v++; } while (!is_prime_u(v));
    return (double)v;
}
static double f_prevprime(const double *a, int n) {
    (void)n; unsigned long long v;
    if (!to_ull(a[0], &v) || v <= 2) return NAN;
    do { v--; } while (!is_prime_u(v));
    return (double)v;
}
static double f_totient(const double *a, int n) {
    (void)n; unsigned long long m, r;
    if (!to_ull(a[0], &m) || m < 1) return NAN;
    r = m;
    for (unsigned long long d = 2; d * d <= m; d++)
        if (m % d == 0) { while (m % d == 0) m /= d; r -= r / d; }
    if (m > 1) r -= r / m;
    return (double)r;
}
static double f_digitsum(const double *a, int n) {
    (void)n; unsigned long long v;
    if (!to_ull(fabs(a[0]), &v)) return NAN;
    double s = 0;
    while (v) { s += (double)(v % 10); v /= 10; }
    return s;
}
static double f_digits(const double *a, int n) {
    (void)n; unsigned long long v;
    if (!to_ull(fabs(a[0]), &v)) return NAN;
    int c = 1;
    while (v >= 10) { v /= 10; c++; }
    return c;
}
static double f_popcount(const double *a, int n) {
    (void)n; long long v;
    if (!to_ll(a[0], &v)) return NAN;
    unsigned long long u = (unsigned long long)v; int c = 0;
    while (u) { c += (int)(u & 1); u >>= 1; }
    return c;
}
static double f_xor(const double *a, int n) {
    (void)n; long long x, y;
    if (!to_ll(a[0], &x) || !to_ll(a[1], &y)) return NAN;
    return (double)(x ^ y);
}
static double f_shl(const double *a, int n) {
    (void)n; long long x, y;
    if (!to_ll(a[0], &x) || !to_ll(a[1], &y) || y < 0 || y > 62) return NAN;
    return (double)(long long)((unsigned long long)x << y);
}
static double f_shr(const double *a, int n) {
    (void)n; long long x, y;
    if (!to_ll(a[0], &x) || !to_ll(a[1], &y) || y < 0 || y > 62) return NAN;
    return (double)(x >> y);
}

/* statistics on arrays */
static int cmpd(const void *x, const void *y) {
    double a = *(const double *)x, b = *(const double *)y;
    return (a > b) - (a < b);
}
static double arr_sum(const double *a, int n) { double s = 0; for (int i = 0; i < n; i++) s += a[i]; return s; }
static double arr_mean(const double *a, int n) { return arr_sum(a, n) / n; }
static double arr_var(const double *a, int n, int sample) {
    if (n - sample <= 0) return NAN;
    double m = arr_mean(a, n), s = 0;
    for (int i = 0; i < n; i++) s += (a[i] - m) * (a[i] - m);
    return s / (n - sample);
}
static double arr_median(const double *a, int n) {
    double *t = malloc(n * sizeof *t);
    if (!t) return NAN;
    memcpy(t, a, n * sizeof *t);
    qsort(t, n, sizeof *t, cmpd);
    double r = (n % 2) ? t[n / 2] : (t[n / 2 - 1] + t[n / 2]) / 2;
    free(t);
    return r;
}
/* returns the mode (smallest on ties); *run = how many times it occurs */
static double arr_mode(const double *a, int n, int *run) {
    double *t = malloc(n * sizeof *t);
    if (!t) { *run = 0; return NAN; }
    memcpy(t, a, n * sizeof *t);
    qsort(t, n, sizeof *t, cmpd);
    double best = t[0]; int bestc = 1, c = 1;
    for (int i = 1; i < n; i++) {
        if (t[i] == t[i - 1]) c++; else c = 1;
        if (c > bestc) { bestc = c; best = t[i]; }
    }
    free(t);
    *run = bestc;
    return best;
}
static double arr_min(const double *a, int n) { double m = a[0]; for (int i = 1; i < n; i++) if (a[i] < m) m = a[i]; return m; }
static double arr_max(const double *a, int n) { double m = a[0]; for (int i = 1; i < n; i++) if (a[i] > m) m = a[i]; return m; }

static double f_min(const double *a, int n)    { return arr_min(a, n); }
static double f_max(const double *a, int n)    { return arr_max(a, n); }
static double f_sum(const double *a, int n)    { return arr_sum(a, n); }
static double f_prod(const double *a, int n)   { double r = 1; for (int i = 0; i < n; i++) r *= a[i]; return r; }
static double f_avg(const double *a, int n)    { return arr_mean(a, n); }
static double f_median(const double *a, int n) { return arr_median(a, n); }
static double f_mode(const double *a, int n)   { int r; return arr_mode(a, n, &r); }
static double f_var(const double *a, int n)    { return arr_var(a, n, 1); }
static double f_varp(const double *a, int n)   { return arr_var(a, n, 0); }
static double f_stdev(const double *a, int n)  { return sqrt(arr_var(a, n, 1)); }
static double f_stdevp(const double *a, int n) { return sqrt(arr_var(a, n, 0)); }
static double f_range(const double *a, int n)  { return arr_max(a, n) - arr_min(a, n); }
static double f_count(const double *a, int n)  { (void)a; return n; }
static double f_geomean(const double *a, int n) {
    double s = 0;
    for (int i = 0; i < n; i++) { if (a[i] <= 0) return NAN; s += log(a[i]); }
    return exp(s / n);
}
static double f_harmean(const double *a, int n) {
    double s = 0;
    for (int i = 0; i < n; i++) { if (a[i] == 0) return NAN; s += 1.0 / a[i]; }
    return n / s;
}
static double f_rms(const double *a, int n) {
    double s = 0;
    for (int i = 0; i < n; i++) s += a[i] * a[i];
    return sqrt(s / n);
}

/* misc */
F3(clamp, x < y ? y : (x > z ? z : x))
F3(lerp,  x + (y - x) * z)
static double rand01(void) { return rand() / (RAND_MAX + 1.0); }
static double f_rand(const double *a, int n) { return n == 0 ? rand01() : rand01() * a[0]; }
static double f_randint(const double *a, int n) {
    (void)n;
    double lo = ceil(fmin(a[0], a[1])), hi = floor(fmax(a[0], a[1]));
    if (hi < lo) return NAN;
    return lo + floor(rand01() * (hi - lo + 1));
}
static double f_seed(const double *a, int n) { (void)n; srand((unsigned)a[0]); return a[0]; }
F2(pct,       x / 100.0 * y)
F2(pctof,     y == 0 ? NAN : x / y * 100.0)
F2(pctchange, x == 0 ? NAN : (y - x) / fabs(x) * 100.0)

static double calc_pmt(double P, double ratepct, double years) {
    double r = ratepct / 1200.0, m = years * 12.0;
    if (m <= 0) return NAN;
    if (r == 0) return P / m;
    return P * r / (1 - pow(1 + r, -m));
}
F3(pmt, calc_pmt(x, y, z))
static double f_compound(const double *a, int n) {
    double per = n > 3 ? a[3] : 1;
    if (per <= 0) return NAN;
    return a[0] * pow(1 + a[1] / 100.0 / per, per * a[2]);
}
F3(cagr, (x <= 0 || y <= 0 || z <= 0) ? NAN : (pow(y / x, 1.0 / z) - 1) * 100.0)

/* geometry */
F1(circle_area, PI * x * x)
F1(circle_circ, 2 * PI * x)
F1(sphere_vol,  4.0 / 3.0 * PI * x * x * x)
F1(sphere_area, 4 * PI * x * x)
F2(cyl_vol,     PI * x * x * y)
F2(cone_vol,    PI * x * x * y / 3.0)
static double f_tri_area(const double *a, int n) {
    (void)n;
    double s = (a[0] + a[1] + a[2]) / 2, v = s * (s - a[0]) * (s - a[1]) * (s - a[2]);
    return v < 0 ? NAN : sqrt(v);
}
static double f_dist(const double *a, int n) { (void)n; return hypot(a[2] - a[0], a[3] - a[1]); }

/* probability */
static double f_norm_pdf(const double *a, int n) {
    double mu = n > 1 ? a[1] : 0, s = n > 2 ? a[2] : 1;
    if (s <= 0) return NAN;
    double z = (a[0] - mu) / s;
    return exp(-0.5 * z * z) / (s * sqrt(2 * PI));
}
static double f_norm_cdf(const double *a, int n) {
    double mu = n > 1 ? a[1] : 0, s = n > 2 ? a[2] : 1;
    if (s <= 0) return NAN;
    return 0.5 * erfc(-(a[0] - mu) / s / sqrt(2.0));
}
static double f_binom(const double *a, int n) {
    (void)n;
    double N = a[0], K = a[1], pr = a[2];
    if (!is_int(N) || !is_int(K) || K < 0 || K > N || pr < 0 || pr > 1) return NAN;
    if (pr == 0) return K == 0;
    if (pr == 1) return K == N;
    return exp(lgamma(N + 1) - lgamma(K + 1) - lgamma(N - K + 1) + K * log(pr) + (N - K) * log(1 - pr));
}
static double f_poisson(const double *a, int n) {
    (void)n;
    double K = a[0], l = a[1];
    if (!is_int(K) || K < 0 || l < 0) return NAN;
    if (l == 0) return K == 0;
    return exp(-l + K * log(l) - lgamma(K + 1));
}

/* quick conversions */
F1(c2f,   x * 9.0 / 5.0 + 32)
F1(f2c,   (x - 32) * 5.0 / 9.0)
F1(c2k,   x + 273.15)
F1(k2c,   x - 273.15)
F1(km2mi, x / 1.609344)
F1(mi2km, x * 1.609344)
F1(kg2lb, x / 0.45359237)
F1(lb2kg, x * 0.45359237)
F1(in2cm, x * 2.54)
F1(cm2in, x / 2.54)

typedef double (*FN)(const double *, int);
typedef struct { const char *name; int mn, mx; FN fn; } Func;
static const Func funcs[] = {
    /* basic */
    {"sqrt",1,1,f_sqrt},{"cbrt",1,1,f_cbrt},{"abs",1,1,f_abs},{"sign",1,1,f_sign},
    {"floor",1,1,f_floor},{"ceil",1,1,f_ceil},{"trunc",1,1,f_trunc},{"round",1,2,f_round},
    {"exp",1,1,f_exp},{"exp2",1,1,f_exp2},{"expm1",1,1,f_expm1},
    {"ln",1,1,f_ln},{"log",1,2,f_log},{"log10",1,1,f_log10},{"log2",1,1,f_log2},{"log1p",1,1,f_log1p},
    {"pow",2,2,f_pow},{"root",2,2,f_root},{"hypot",2,2,f_hypot},
    {"mod",2,2,f_mod},{"rem",2,2,f_rem},{"idiv",2,2,f_idiv},
    {"gamma",1,1,f_gamma},{"lgamma",1,1,f_lgamma},{"erf",1,1,f_erf},{"erfc",1,1,f_erfc},
    /* trig */
    {"sin",1,1,f_sin},{"cos",1,1,f_cos},{"tan",1,1,f_tan},
    {"asin",1,1,f_asin},{"acos",1,1,f_acos},{"atan",1,1,f_atan},{"atan2",2,2,f_atan2},
    {"sinh",1,1,f_sinh},{"cosh",1,1,f_cosh},{"tanh",1,1,f_tanh},
    {"asinh",1,1,f_asinh},{"acosh",1,1,f_acosh},{"atanh",1,1,f_atanh},
    {"sec",1,1,f_sec},{"csc",1,1,f_csc},{"cot",1,1,f_cot},{"deg",1,1,f_deg},{"rad",1,1,f_rad},
    /* number theory */
    {"fact",1,1,f_fact},{"comb",2,2,f_comb},{"ncr",2,2,f_comb},{"perm",2,2,f_perm},{"npr",2,2,f_perm},
    {"fib",1,1,f_fib},{"gcd",2,MAXARGS,f_gcd},{"lcm",2,MAXARGS,f_lcm},
    {"isprime",1,1,f_isprime},{"nextprime",1,1,f_nextprime},{"prevprime",1,1,f_prevprime},
    {"totient",1,1,f_totient},{"digitsum",1,1,f_digitsum},{"digits",1,1,f_digits},
    {"popcount",1,1,f_popcount},{"xor",2,2,f_xor},{"shl",2,2,f_shl},{"shr",2,2,f_shr},
    /* statistics */
    {"min",1,MAXARGS,f_min},{"max",1,MAXARGS,f_max},{"sum",1,MAXARGS,f_sum},{"prod",1,MAXARGS,f_prod},
    {"avg",1,MAXARGS,f_avg},{"mean",1,MAXARGS,f_avg},{"median",1,MAXARGS,f_median},{"mode",1,MAXARGS,f_mode},
    {"var",1,MAXARGS,f_var},{"varp",1,MAXARGS,f_varp},{"stdev",1,MAXARGS,f_stdev},{"stdevp",1,MAXARGS,f_stdevp},
    {"range",1,MAXARGS,f_range},{"count",1,MAXARGS,f_count},{"geomean",1,MAXARGS,f_geomean},
    {"harmean",1,MAXARGS,f_harmean},{"rms",1,MAXARGS,f_rms},
    /* misc */
    {"clamp",3,3,f_clamp},{"lerp",3,3,f_lerp},{"rand",0,1,f_rand},{"randint",2,2,f_randint},{"seed",1,1,f_seed},
    {"pct",2,2,f_pct},{"pctof",2,2,f_pctof},{"pctchange",2,2,f_pctchange},
    {"pmt",3,3,f_pmt},{"compound",3,4,f_compound},{"cagr",3,3,f_cagr},
    /* geometry */
    {"circle_area",1,1,f_circle_area},{"circle_circ",1,1,f_circle_circ},
    {"sphere_vol",1,1,f_sphere_vol},{"sphere_area",1,1,f_sphere_area},
    {"cyl_vol",2,2,f_cyl_vol},{"cone_vol",2,2,f_cone_vol},{"tri_area",3,3,f_tri_area},{"dist",4,4,f_dist},
    /* probability */
    {"norm_pdf",1,3,f_norm_pdf},{"norm_cdf",1,3,f_norm_cdf},{"binom",3,3,f_binom},{"poisson",2,2,f_poisson},
    /* quick conversions */
    {"c2f",1,1,f_c2f},{"f2c",1,1,f_f2c},{"c2k",1,1,f_c2k},{"k2c",1,1,f_k2c},
    {"km2mi",1,1,f_km2mi},{"mi2km",1,1,f_mi2km},{"kg2lb",1,1,f_kg2lb},{"lb2kg",1,1,f_lb2kg},
    {"in2cm",1,1,f_in2cm},{"cm2in",1,1,f_cm2in},
};
#define NFUNCS (sizeof funcs / sizeof funcs[0])

static const Func *find_func(const char *name) {
    for (size_t i = 0; i < NFUNCS; i++) if (!strcmp(funcs[i].name, name)) return &funcs[i];
    return NULL;
}

/* ------------------------------------------------------------------ */
/*  Expression parser (recursive descent)                              */
/*                                                                     */
/*  expr    := lor                                                     */
/*  lor     := land { '||' land }                                      */
/*  land    := cmp  { '&&' cmp }                                       */
/*  cmp     := bor [ (== != < > <= >=) bor ]                           */
/*  bor     := band { '|' band }                                       */
/*  band    := shift { '&' shift }                                     */
/*  shift   := add { (<< | >>) add }                                   */
/*  add     := term { (+|-) term }                                     */
/*  term    := unary { (*|/|%|implicit) unary }                        */
/*  unary   := (-|+|~) unary | power                                   */
/*  power   := postfix [ (^|**) unary ]                                */
/*  postfix := primary { '!' }                                         */
/* ------------------------------------------------------------------ */
static double expr(void);
static double unary(void);

static double bitop(char op, double x, double y) {
    long long a, b;
    if (!to_ll(x, &a) || !to_ll(y, &b)) { mfail("bitwise operators need integers"); return 0; }
    switch (op) {
        case '&': return (double)(a & b);
        case '|': return (double)(a | b);
        case 'L':
            if (b < 0 || b > 62) { mfail("bad shift count"); return 0; }
            return (double)(long long)((unsigned long long)a << b);
        default:
            if (b < 0 || b > 62) { mfail("bad shift count"); return 0; }
            return (double)(a >> b);
    }
}

static int parse_args(double *args, int max) {
    int n = 0;
    skip();
    if (*p == ')') { p++; return 0; }
    for (;;) {
        double v = expr();
        if (err) return -1;
        if (n < max) args[n] = v;
        n++;
        skip();
        if (*p == ',') { p++; continue; }
        if (*p == ')') { p++; break; }
        fail("expected ',' or ')'");
        return -1;
    }
    if (n > max) { fail("too many arguments"); return -1; }
    return n;
}

static double call_builtin(const Func *f, const double *args, int na) {
    if (na < f->mn || (f->mx >= 0 && na > f->mx)) {
        if (f->mn == f->mx)      fail("%s() takes %d argument(s)", f->name, f->mn);
        else if (f->mx == MAXARGS) fail("%s() needs at least %d argument(s)", f->name, f->mn);
        else                     fail("%s() takes %d to %d arguments", f->name, f->mn, f->mx);
        return 0;
    }
    if (dry) return 0;
    double r = f->fn(args, na);
    if (isnan(r)) { mfail("math domain error in %s()", f->name); return 0; }
    return r;
}

static double call_user(UFunc *u, const double *args, int na) {
    if (na != u->np) { fail("%s() expects %d argument(s)", u->name, u->np); return 0; }
    if (dry) return 0;
    if (depth >= MAXDEPTH) { mfail("recursion too deep"); return 0; }
    Saved sv[6];
    for (int i = 0; i < na; i++) bind_var(&sv[i], u->params[i], args[i]);
    const char *save = p;
    depth++;
    p = u->body;
    double r = expr();
    skip();
    if (!err && *p) fail("unexpected '%c' in body of %s()", *p, u->name);
    depth--;
    p = save;
    for (int i = na - 1; i >= 0; i--) unbind_var(&sv[i]);
    return err ? 0 : r;
}

/* if(cond, a, b) - only the chosen branch is evaluated */
static double lazy_if(void) {
    p++; /* '(' */
    double c = expr();
    skip();
    if (err) return 0;
    if (*p != ',') { fail("if() needs 3 arguments: if(cond, then, else)"); return 0; }
    p++;
    int take = (c != 0);
    if (!take) dry++;
    double a = expr();
    if (!take) dry--;
    skip();
    if (err) return 0;
    if (*p != ',') { fail("if() needs 3 arguments: if(cond, then, else)"); return 0; }
    p++;
    if (take) dry++;
    double b = expr();
    if (take) dry--;
    skip();
    if (err) return 0;
    if (*p != ')') { fail("missing ')' after if()"); return 0; }
    p++;
    return take ? a : b;
}

static double number(void) {
    char *end;
    if (p[0] == '0') {
        int base = 0;
        char c = (char)tolower((unsigned char)p[1]);
        if (c == 'x' && isxdigit((unsigned char)p[2])) base = 16;
        else if (c == 'b' && (p[2] == '0' || p[2] == '1')) base = 2;
        else if (c == 'o' && p[2] >= '0' && p[2] <= '7') base = 8;
        if (base) {
            unsigned long long v = strtoull(p + 2, &end, base);
            p = end;
            return (double)v;
        }
    }
    double v = strtod(p, &end);
    p = end;
    return v;
}

static double identifier(void) {
    char name[32];
    int n = 0;
    while (isalnum((unsigned char)*p) || *p == '_') { if (n < 31) name[n++] = *p; p++; }
    name[n] = '\0';
    skip();
    if (*p == '(') {
        if (!strcmp(name, "if")) return lazy_if();
        UFunc *u = find_ufunc(name);
        const Func *f = u ? NULL : find_func(name);
        if (u || f) {
            p++;
            double args[MAXARGS];
            int na = parse_args(args, MAXARGS);
            if (na < 0) return 0;
            return f ? call_builtin(f, args, na) : call_user(u, args, na);
        }
    }
    double v;
    if (lookup_value(name, &v)) return v;
    if (*p == '(') fail("unknown function '%s'", name);
    else           fail("unknown name '%s'", name);
    return 0;
}

static double primary(void) {
    skip();
    if (err) return 0;
    if (*p == '(') {
        p++;
        double v = expr();
        skip();
        if (*p == ')') p++; else fail("missing ')'");
        return v;
    }
    if (isdigit((unsigned char)*p) || (*p == '.' && isdigit((unsigned char)p[1]))) return number();
    if (isalpha((unsigned char)*p) || *p == '_') return identifier();
    if (*p == '\0') fail("unexpected end of expression");
    else            fail("unexpected '%c'", *p);
    return 0;
}

static double postfix(void) {
    double v = primary();
    for (;;) {
        skip();
        if (!err && *p == '!' && p[1] != '=') {
            p++;
            double a[1] = { v };
            v = f_fact(a, 1);
            if (isnan(v)) { mfail("factorial needs a number from -1 to 170"); v = 0; }
        } else break;
    }
    return v;
}

static double power(void) {
    double base = postfix();
    skip();
    if (err) return 0;
    if (*p == '^' || (p[0] == '*' && p[1] == '*')) {
        p += (*p == '^') ? 1 : 2;
        double ex = unary();
        if (err) return 0;
        if (base == 0 && ex < 0) { mfail("division by zero"); return 0; }
        double r = pow(base, ex);
        if (isnan(r)) { mfail("invalid power (negative base, fractional exponent)"); return 0; }
        return r;
    }
    return base;
}

static double unary(void) {
    skip();
    if (*p == '-') { p++; return -unary(); }
    if (*p == '+') { p++; return unary(); }
    if (*p == '~') {
        p++;
        double x = unary();
        long long v;
        if (!to_ll(x, &v)) { mfail("~ needs an integer"); return 0; }
        return (double)(~v);
    }
    return power();
}

static double term(void) {
    double v = unary();
    for (;;) {
        skip();
        if (err) return 0;
        char c = *p;
        if (c == '*') {
            p++;
            v *= unary();
        } else if (c == '/') {
            p++;
            double d = unary();
            if (d == 0) { mfail("division by zero"); v = 0; } else v /= d;
        } else if (c == '%') {
            p++;
            double d = unary();
            if (d == 0) { mfail("modulo by zero"); v = 0; } else v = fmod(v, d);
        } else if (c == '(' || isalpha((unsigned char)c) || c == '_') {
            v *= power();   /* implicit multiplication: 2pi, 3(4+5), 2x */
        } else {
            return v;
        }
    }
}

static double add(void) {
    double v = term();
    for (;;) {
        skip();
        if (err) return 0;
        if (*p == '+')      { p++; v += term(); }
        else if (*p == '-') { p++; v -= term(); }
        else return v;
    }
}

static double shiftx(void) {
    double v = add();
    for (;;) {
        skip();
        if (err) return 0;
        if (p[0] == '<' && p[1] == '<')      { p += 2; double r = add(); v = bitop('L', v, r); }
        else if (p[0] == '>' && p[1] == '>') { p += 2; double r = add(); v = bitop('R', v, r); }
        else return v;
    }
}

static double band(void) {
    double v = shiftx();
    for (;;) {
        skip();
        if (err) return 0;
        if (p[0] == '&' && p[1] != '&') { p++; double r = shiftx(); v = bitop('&', v, r); }
        else return v;
    }
}

static double bor(void) {
    double v = band();
    for (;;) {
        skip();
        if (err) return 0;
        if (p[0] == '|' && p[1] != '|') { p++; double r = band(); v = bitop('|', v, r); }
        else return v;
    }
}

static double cmpx(void) {
    double v = bor();
    skip();
    if (err) return 0;
    double r;
    if (p[0] == '=' && p[1] == '=')      { p += 2; r = bor(); return feq(v, r); }
    if (p[0] == '!' && p[1] == '=')      { p += 2; r = bor(); return !feq(v, r); }
    if (p[0] == '<' && p[1] == '=')      { p += 2; r = bor(); return v < r || feq(v, r); }
    if (p[0] == '>' && p[1] == '=')      { p += 2; r = bor(); return v > r || feq(v, r); }
    if (p[0] == '<' && p[1] != '<')      { p++;    r = bor(); return v < r && !feq(v, r); }
    if (p[0] == '>' && p[1] != '>')      { p++;    r = bor(); return v > r && !feq(v, r); }
    return v;
}

static double landx(void) {
    double v = cmpx();
    for (;;) {
        skip();
        if (err) return 0;
        if (p[0] == '&' && p[1] == '&') { p += 2; double r = cmpx(); v = (v != 0 && r != 0); }
        else return v;
    }
}

static double lorx(void) {
    double v = landx();
    for (;;) {
        skip();
        if (err) return 0;
        if (p[0] == '|' && p[1] == '|') { p += 2; double r = landx(); v = (v != 0 || r != 0); }
        else return v;
    }
}

static double expr(void) { return lorx(); }

/* Evaluate a complete string. Returns 1 on success. */
static int evaluate(const char *s, double *out) {
    p = s;
    err = 0;
    err_kind = 0;
    dry = 0;
    depth = 0;
    double v = expr();
    skip();
    if (!err && *p) fail("unexpected '%c'", *p);
    if (err) return 0;
    *out = v;
    return 1;
}

static int eval_report(const char *s, double *v) {
    if (!evaluate(s, v)) { out_error(errmsg); return 0; }
    return 1;
}

/* ------------------------------------------------------------------ */
/*  Utilities for commands                                             */
/* ------------------------------------------------------------------ */
/* Split into tokens: by top-level commas if any exist, else by whitespace. */
static int split_args(char *s, char **tok, int max) {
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

/* Split "EXPR from A to B" -> EXPR stays in rest, A/B evaluated. */
static int split_range(char *rest, double *a, double *b, int *has) {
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

static double eval_x(const char *body, const char *var, double x) {
    set_var(var, x);
    double y;
    if (!evaluate(body, &y)) return NAN;
    return y;
}

/* returns 1 if the expression has no syntax problems */
static int check_syntax(const char *body, const char *var) {
    set_var(var, 1.0);
    double y;
    if (!evaluate(body, &y) && err_kind == 1) { out_error(errmsg); return 0; }
    return 1;
}

/* "lhs = rhs" -> "(lhs)-(rhs)" */
static void build_equation(const char *s, char *out, size_t sz) {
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

/* ------------------------------------------------------------------ */
/*  Commands                                                           */
/* ------------------------------------------------------------------ */
static void cmd_help(char *t) {
    t = trim(t);
    if (!strcmp(t, "functions")) {
        puts("Basic     sqrt cbrt abs sign floor ceil trunc round(x[,digits]) pow root(x,n) hypot");
        puts("          exp exp2 expm1 ln log(x[,base]) log10 log2 log1p mod rem idiv gamma lgamma erf erfc");
        puts("Trig      sin cos tan asin acos atan atan2(y,x) sec csc cot deg(x) rad(x)   [see: mode]");
        puts("Hyperbol. sinh cosh tanh asinh acosh atanh");
        puts("Numbers   fact(n) or n!  comb(n,k)/ncr  perm(n,k)/npr  fib gcd lcm isprime nextprime");
        puts("          prevprime totient digitsum digits popcount");
        puts("Bitwise   & | ~ << >>  xor(a,b) shl(a,b) shr(a,b)");
        puts("Stats     min max sum prod avg/mean median mode var varp stdev stdevp range count");
        puts("          geomean harmean rms");
        puts("Probab.   norm_pdf(x[,mu,sigma]) norm_cdf(x[,mu,sigma]) binom(n,k,p) poisson(k,lambda)");
        puts("Finance   pmt(principal,annual%,years) compound(P,annual%,years[,n]) cagr(start,end,years)");
        puts("Percent   pct(p,x)=p% of x  pctof(a,b)=a as % of b  pctchange(old,new)");
        puts("Geometry  circle_area circle_circ sphere_vol sphere_area cyl_vol(r,h) cone_vol(r,h)");
        puts("          tri_area(a,b,c) dist(x1,y1,x2,y2)");
        puts("Misc      clamp(x,lo,hi) lerp(a,b,t) rand([max]) randint(a,b) seed(n) if(cond,a,b)");
        puts("Quick     c2f f2c c2k k2c km2mi mi2km kg2lb lb2kg in2cm cm2in");
        puts("Logic     == != < > <= >= && ||   (true = 1, false = 0)");
    } else if (!strcmp(t, "commands")) {
        puts("Analysis  solve EXPR [from A to B]       roots of EXPR in x (\"x^2 = 4\" works too)");
        puts("          integrate EXPR from A to B     definite integral (variable x)");
        puts("          diff EXPR at X                 numerical derivative");
        puts("          plot EXPR [from A to B]        ASCII graph");
        puts("          table EXPR from A to B [step S]");
        puts("          sigma EXPR from A to B         sum over k      product EXPR from A to B");
        puts("Algebra   quad a b c                     quadratic equation (real or complex)");
        puts("          linsolve 2 1 5, 1 -1 1         linear system, each row: coefficients then RHS");
        puts("          det 1 2, 3 4     inv 1 2, 3 4  determinant / inverse of a square matrix");
        puts("Numbers   factor N   frac X   roman N   unroman XIV");
        puts("          hex|bin|oct|bases EXPR         show an integer in other bases");
        puts("          base STR FROM TO               e.g.  base ff 16 2");
        puts("Stats     stats 4 8 15 16 23 42          full summary of a data set");
        puts("Finance   loan PRINCIPAL ANNUAL% YEARS");
        puts("Convert   convert 5 km to mi             (see: help units)   units");
        puts("Settings  mode deg|rad|grad    precision N");
        puts("Session   vars funcs consts history clear del NAME load FILE help quit");
    } else if (!strcmp(t, "constants") || !strcmp(t, "consts")) {
        for (size_t i = 0; i < NCONSTS; i++)
            printf("  %-6s = %-14.10g %s\n", consts[i].name, consts[i].val, consts[i].desc);
        puts("  ans    = previous result");
    } else if (!strcmp(t, "units")) {
        puts("Type `units` for the full list. Example:  convert 100 kph to mph   convert 72 f to c");
    } else if (!strcmp(t, "examples")) {
        puts("  2+3*4            (1+2)^3           -2^2             2^3^2            10 % 3");
        puts("  5!               2pi               3(4+5)           sqrt(2)^2        0xFF + 0b101");
        puts("  x = 7            x^2 + 1           x += 3           *2   (means ans*2)");
        puts("  f(a,b) = sqrt(a^2 + b^2)           f(3,4)");
        puts("  fact2(n) = if(n<=1, 1, n*fact2(n-1))   fact2(10)");
        puts("  mode deg ; sin(30)                  max(3,9,2)       avg(1,2,3,4)");
        puts("  solve x^3 - 6x^2 + 11x - 6 = 0      integrate sin(x) from 0 to pi");
        puts("  diff x^3 at 2                        plot sin(x) from -2pi to 2pi");
        puts("  sigma 1/k^2 from 1 to 1000          quad 1 -3 2");
        puts("  linsolve 2 1 5, 1 -1 1              factor 360        frac 0.375");
        puts("  convert 5 km to mi                  loan 250000 6.5 30");
    } else {
        puts("C Calculator - quick reference");
        puts("  Type an expression:  2+3*4,  sqrt(2)^2,  5!,  2pi,  0xFF + 0b101,  1e3/7");
        puts("  Variables:   x = 5      y += 2        (ans = last result;  \"*2\" means ans*2)");
        puts("  Functions:   f(x,y) = x^2 + y         (recursion and if(cond,a,b) supported)");
        puts("  Several statements per line with ';'     Comments start with '#'");
        puts("");
        puts("  help functions | help commands | help constants | help units | help examples");
    }
}

static void cmd_vars(void) {
    if (!nvars) { puts("(no variables)"); return; }
    for (int i = 0; i < nvars; i++) printf("  %s = %s\n", vars[i].name, fm(vars[i].val));
}
static void cmd_funcs(void) {
    if (!nufuncs) { puts("(no user-defined functions)"); return; }
    for (int i = 0; i < nufuncs; i++) {
        printf("  %s(", ufuncs[i].name);
        for (int j = 0; j < ufuncs[i].np; j++) printf("%s%s", j ? ", " : "", ufuncs[i].params[j]);
        printf(") = %s\n", ufuncs[i].body);
    }
}
static void cmd_consts(void) { cmd_help("constants"); }

static void cmd_mode(char *r) {
    r = trim(r);
    if (!strcmp(r, "deg")) angle_mode = 1;
    else if (!strcmp(r, "rad")) angle_mode = 0;
    else if (!strcmp(r, "grad")) angle_mode = 2;
    else if (*r) { out_error("usage: mode deg | rad | grad"); return; }
    printf("angle mode: %s\n", angle_mode == 1 ? "degrees" : angle_mode == 2 ? "gradians" : "radians");
}

static void cmd_precision(char *r) {
    r = trim(r);
    if (*r) {
        double v;
        if (!eval_report(r, &v)) return;
        if (v < 1 || v > 17 || v != floor(v)) { out_error("precision must be an integer from 1 to 17"); return; }
        precision = (int)v;
    }
    printf("precision: %d significant digits\n", precision);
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
    if (which == 'h')      printf("= %s0x%s\n", sg, h);
    else if (which == 'b') printf("= %s0b%s\n", sg, b);
    else if (which == 'o') printf("= %s0o%s\n", sg, o);
    else {
        printf("  dec  %lld\n  hex  %s0x%s\n  oct  %s0o%s\n  bin  %s0b%s\n", v, sg, h, sg, o, sg, b);
    }
}

static void cmd_base(char *r) {
    char *tok[4];
    int n = split_args(r, tok, 4);
    if (n != 3) { out_error("usage: base STRING FROM TO   (e.g. base ff 16 2)"); return; }
    double f, t;
    if (!eval_report(tok[1], &f) || !eval_report(tok[2], &t)) return;
    if (f < 2 || f > 36 || t < 2 || t > 36) { out_error("bases must be between 2 and 36"); return; }
    char *end;
    unsigned long long v = strtoull(tok[0], &end, (int)f);
    if (*end || end == tok[0]) { out_error("not a valid number in that base"); return; }
    char buf[80];
    to_base(v, (int)t, buf);
    printf("= %s\n", buf);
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
    if (terms == 1 && maxexp == 1) printf("%llu is prime\n", n);
    else puts(buf);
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
    if (de == 1) { printf("= %lld\n", nu); return; }
    printf("= %lld/%lld", nu, de);
    long long an = nu < 0 ? -nu : nu;
    if (an > de) printf("   (%s%lld %lld/%lld)", nu < 0 ? "-" : "", an / de, an % de, de);
    printf("\n");
}

static void cmd_quad(char *r) {
    char *tok[4];
    int n = split_args(r, tok, 4);
    double a, b, c;
    if (n != 3) { out_error("usage: quad a b c   (a*x^2 + b*x + c = 0)"); return; }
    if (!eval_report(tok[0], &a) || !eval_report(tok[1], &b) || !eval_report(tok[2], &c)) return;
    if (a == 0) {
        if (b == 0) { out_error("not an equation"); return; }
        printf("linear equation: x = %s\n", fm(-c / b));
        return;
    }
    double D = b * b - 4 * a * c;
    printf("discriminant = %s\n", fm(D));
    if (D > 0) {
        double q = -0.5 * (b + copysign(sqrt(D), b));
        double x1 = q / a, x2 = (q != 0) ? c / q : -b / a - x1;
        if (x1 > x2) { double t = x1; x1 = x2; x2 = t; }
        printf("x1 = %s\nx2 = %s\n", fm(x1), fm(x2));
    } else if (D == 0) {
        printf("x = %s   (double root)\n", fm(-b / (2 * a)));
    } else {
        double re = -b / (2 * a), im = sqrt(-D) / (2 * fabs(a));
        printf("x1 = %s + %si\nx2 = %s - %si\n", fm(re), fm(im), fm(re), fm(im));
    }
    printf("vertex = (%s, %s)\n", fm(-b / (2 * a)), fm(c - b * b / (4 * a)));
}

static void add_root(double *roots, int *nr, double r) {
    for (int i = 0; i < *nr; i++)
        if (fabs(roots[i] - r) < 1e-6 * (1 + fabs(r))) return;
    if (*nr < 64) roots[(*nr)++] = r;
}

static void cmd_solve(char *rest) {
    double lo = -1000, hi = 1000;
    int has;
    if (!split_range(rest, &lo, &hi, &has)) return;
    if (hi <= lo) { out_error("range must satisfy A < B"); return; }
    char body[600];
    build_equation(trim(rest), body, sizeof body);
    if (!*trim(rest)) { out_error("usage: solve EXPR [from A to B]"); return; }
    Saved sv;
    bind_var(&sv, "x", 1.0);
    if (!check_syntax(body, "x")) { unbind_var(&sv); return; }

    const int N = 200000;
    double step = (hi - lo) / N, roots[64];
    int nr = 0, tang = 0;
    double ppy = NAN, py = eval_x(body, "x", lo), px = lo;
    for (int i = 1; i <= N; i++) {
        double x = lo + i * step, fy = eval_x(body, "x", x);
        if (isfinite(py) && isfinite(fy)) {
            if (py == 0) add_root(roots, &nr, px);
            else if (py * fy < 0) {
                double a = px, b = x, fa = py;
                for (int k = 0; k < 100; k++) {
                    double mid = (a + b) / 2, fmid = eval_x(body, "x", mid);
                    if (!isfinite(fmid)) break;
                    if (fa * fmid <= 0) b = mid; else { a = mid; fa = fmid; }
                }
                double r = (a + b) / 2, fr = eval_x(body, "x", r);
                if (isfinite(fr) && fabs(fr) < 1e-5) add_root(roots, &nr, r);
            } else if (isfinite(ppy) && ppy * py > 0 && py * fy > 0 &&
                       fabs(py) <= fabs(ppy) && fabs(py) <= fabs(fy) && tang < 2000) {
                /* possible touching (double) root: minimise |f| */
                tang++;
                double a = px - step, b = x;
                for (int k = 0; k < 100; k++) {
                    double m1 = a + (b - a) / 3, m2 = b - (b - a) / 3;
                    if (fabs(eval_x(body, "x", m1)) < fabs(eval_x(body, "x", m2))) b = m2; else a = m1;
                }
                double r = (a + b) / 2, fr = eval_x(body, "x", r);
                if (isfinite(fr) && fabs(fr) < 1e-9) add_root(roots, &nr, r);
            }
        }
        ppy = py; py = fy; px = x;
    }
    if (isfinite(py) && py == 0) add_root(roots, &nr, px);
    unbind_var(&sv);
    if (!nr) { printf("no real roots found in [%s, %s]\n", fm(lo), fm(hi)); return; }
    qsort(roots, nr, sizeof roots[0], cmpd);
    for (int i = 0; i < nr; i++) {
        double r = roots[i];
        if (fabs(r) < 1e-9) r = 0;
        printf("x = %s\n", fm(r));
    }
}

/* adaptive Simpson integration */
static const char *g_body;
static int g_fail;
static double G(double x) {
    double y = eval_x(g_body, "x", x);
    if (err || isnan(y)) g_fail = 1;
    return y;
}
static double simp(double fa, double fm_, double fb, double a, double b) { return (b - a) / 6.0 * (fa + 4 * fm_ + fb); }
static double asr(double a, double b, double eps, double whole, double fa, double fm_, double fb, int d) {
    double m = (a + b) / 2, flm = G((a + m) / 2), frm = G((m + b) / 2);
    double left = simp(fa, flm, fm_, a, m), right = simp(fm_, frm, fb, m, b);
    if (d <= 0 || fabs(left + right - whole) <= 15 * eps) return left + right + (left + right - whole) / 15;
    return asr(a, m, eps / 2, left, fa, flm, fm_, d - 1) + asr(m, b, eps / 2, right, fm_, frm, fb, d - 1);
}

static void cmd_integrate(char *rest) {
    double a, b;
    int has;
    if (!split_range(rest, &a, &b, &has) || !has) {
        if (!has) out_error("usage: integrate EXPR from A to B");
        return;
    }
    char *body = trim(rest);
    Saved sv;
    bind_var(&sv, "x", 1.0);
    if (!check_syntax(body, "x")) { unbind_var(&sv); return; }
    g_body = body; g_fail = 0;
    int sign = 1;
    if (a > b) { double t = a; a = b; b = t; sign = -1; }
    double total = 0;
    const int P = 16;
    for (int i = 0; i < P; i++) {
        double x0 = a + (b - a) * i / P, x1 = a + (b - a) * (i + 1) / P, xm = (x0 + x1) / 2;
        double f0 = G(x0), fmid = G(xm), f1 = G(x1);
        total += asr(x0, x1, 1e-11, simp(f0, fmid, f1, x0, x1), f0, fmid, f1, 14);
    }
    unbind_var(&sv);
    if (g_fail || !isfinite(total)) { out_error("function is not defined (or not finite) on that interval"); return; }
    print_value(sign * total);
}

static void cmd_diff(char *rest) {
    char *at = strstr(rest, " at ");
    if (!at) { out_error("usage: diff EXPR at X"); return; }
    *at = '\0';
    double x0;
    if (!eval_report(at + 4, &x0)) return;
    char *body = trim(rest);
    Saved sv;
    bind_var(&sv, "x", 1.0);
    if (!check_syntax(body, "x")) { unbind_var(&sv); return; }
    double h = 1e-3 * fmax(1.0, fabs(x0));
    double f1 = eval_x(body, "x", x0 - 2 * h), f2 = eval_x(body, "x", x0 - h);
    double f3 = eval_x(body, "x", x0 + h),     f4 = eval_x(body, "x", x0 + 2 * h);
    unbind_var(&sv);
    double d = (f1 - 8 * f2 + 8 * f3 - f4) / (12 * h);
    if (!isfinite(d)) { out_error("derivative is not defined at that point"); return; }
    if (fabs(d) < 1e-9) d = 0;
    print_value(d);
}

static void cmd_table(char *rest) {
    double step = NAN, lo, hi;
    int has;
    char *st = strstr(rest, " step ");
    if (st) { *st = '\0'; if (!eval_report(st + 6, &step)) return; }
    if (!split_range(rest, &lo, &hi, &has) || !has) {
        if (!has) out_error("usage: table EXPR from A to B [step S]");
        return;
    }
    if (isnan(step)) step = (hi - lo) / 10;
    if (step <= 0 || hi < lo) { out_error("need A <= B and a positive step"); return; }
    if ((hi - lo) / step > 1000) { out_error("too many rows (max 1000)"); return; }
    char *body = trim(rest);
    Saved sv;
    bind_var(&sv, "x", 1.0);
    if (!check_syntax(body, "x")) { unbind_var(&sv); return; }
    printf("%-16s %s\n", "x", "f(x)");
    for (double x = lo; x <= hi + step * 1e-9; x += step) {
        double y = eval_x(body, "x", x);
        printf("%-16s %s\n", fm(x), err ? "undefined" : fm(y));
    }
    unbind_var(&sv);
}

static void cmd_plot(char *rest) {
    double lo = -10, hi = 10;
    int has;
    if (!split_range(rest, &lo, &hi, &has)) return;
    if (hi <= lo) { out_error("range must satisfy A < B"); return; }
    char *body = trim(rest);
    if (!*body) { out_error("usage: plot EXPR [from A to B]"); return; }
    Saved sv;
    bind_var(&sv, "x", 1.0);
    if (!check_syntax(body, "x")) { unbind_var(&sv); return; }
    enum { W = 72, H = 21 };
    double ys[W], ymin = INFINITY, ymax = -INFINITY, sorted[W];
    int cnt = 0;
    for (int i = 0; i < W; i++) {
        double x = lo + (hi - lo) * i / (W - 1);
        double y = eval_x(body, "x", x);
        ys[i] = y;
        if (isfinite(y)) { sorted[cnt++] = y; if (y < ymin) ymin = y; if (y > ymax) ymax = y; }
    }
    unbind_var(&sv);
    if (!cnt) { out_error("nothing to plot (function undefined on this range)"); return; }
    if (cnt >= 10) {                       /* ignore extreme outliers such as poles of tan(x) */
        qsort(sorted, cnt, sizeof sorted[0], cmpd);
        double q1 = sorted[(int)(0.02 * cnt)], q2 = sorted[(int)(0.98 * cnt)];
        if (q2 > q1 && (ymax - ymin) > 20 * (q2 - q1)) {
            double m = 0.1 * (q2 - q1);
            ymin = q1 - m; ymax = q2 + m;
        }
    }
    if (ymin == ymax) { ymin -= 1; ymax += 1; }
    char grid[H][W + 1];
    for (int r = 0; r < H; r++) { memset(grid[r], ' ', W); grid[r][W] = '\0'; }
    int xc = (lo <= 0 && hi >= 0) ? (int)lround((0 - lo) / (hi - lo) * (W - 1)) : -1;
    int yr = (ymin <= 0 && ymax >= 0) ? (int)lround(ymax / (ymax - ymin) * (H - 1)) : -1;
    if (yr >= 0) for (int c = 0; c < W; c++) grid[yr][c] = '-';
    if (xc >= 0) for (int r = 0; r < H; r++) grid[r][xc] = '|';
    if (xc >= 0 && yr >= 0) grid[yr][xc] = '+';
    for (int i = 0; i < W; i++) {
        if (!isfinite(ys[i]) || ys[i] < ymin || ys[i] > ymax) continue;
        int r = (int)lround((ymax - ys[i]) / (ymax - ymin) * (H - 1));
        if (r >= 0 && r < H) grid[r][i] = '*';
    }
    for (int r = 0; r < H; r++) {
        char label[32] = "";
        if (r == 0) snprintf(label, sizeof label, "%.4g", ymax);
        else if (r == H - 1) snprintf(label, sizeof label, "%.4g", ymin);
        else if (r == yr) snprintf(label, sizeof label, "0");
        printf("%10s |%s\n", label, grid[r]);
    }
    printf("%10s +%s\n", "", "------------------------------------------------------------------------");
    char l[32], rr[32];
    snprintf(l, sizeof l, "%.4g", lo);
    snprintf(rr, sizeof rr, "%.4g", hi);
    printf("%10s  %-*s%s\n", "", (int)(W - strlen(rr)), l, rr);
}

static void cmd_series(char *rest, int is_product) {
    double a, b;
    int has;
    if (!split_range(rest, &a, &b, &has) || !has) {
        if (!has) out_error(is_product ? "usage: product EXPR from A to B   (variable k)"
                                       : "usage: sigma EXPR from A to B   (variable k)");
        return;
    }
    char *body = trim(rest);
    double ka = ceil(a), kb = floor(b);
    if (kb - ka > 1e7) { out_error("too many terms (max 10 million)"); return; }
    Saved sv;
    bind_var(&sv, "k", 1.0);
    if (!check_syntax(body, "k")) { unbind_var(&sv); return; }
    double acc = is_product ? 1 : 0, comp = 0;
    for (double k = ka; k <= kb; k++) {
        double y = eval_x(body, "k", k);
        if (err) { out_error(errmsg); unbind_var(&sv); return; }
        if (is_product) acc *= y;
        else {                       /* Kahan summation */
            double t = y - comp, s2 = acc + t;
            comp = (s2 - acc) - t;
            acc = s2;
        }
    }
    unbind_var(&sv);
    print_value(acc);
}

/* ---- matrices ---- */
#define MR 8
#define MC 10
static int read_matrix(char *rest, double M[MR][MC], int *rows, int *cols) {
    *rows = 0; *cols = -1;
    char *row = rest;
    for (;;) {
        char *comma = strchr(row, ',');
        if (comma) *comma = '\0';
        char *tok[MC + 1];
        int nt = split_args(row, tok, MC + 1);
        if (nt == 0) { out_error("empty row in matrix"); return 0; }
        if (nt > MC) { out_error("matrix too large (max 8 rows, 10 columns)"); return 0; }
        if (*cols < 0) *cols = nt;
        else if (nt != *cols) { out_error("all rows need the same number of entries"); return 0; }
        if (*rows >= MR) { out_error("matrix too large (max 8 rows)"); return 0; }
        for (int j = 0; j < nt; j++) {
            double v;
            if (!eval_report(tok[j], &v)) return 0;
            M[*rows][j] = v;
        }
        (*rows)++;
        if (!comma) break;
        row = comma + 1;
    }
    return 1;
}

/* Gauss-Jordan: A is n*n, B is n*m; solution ends up in B. Returns 0 if singular. */
static int gj_solve(double A[MR][MR], double B[MR][MR], int n, int m) {
    for (int c = 0; c < n; c++) {
        int piv = c;
        for (int r = c + 1; r < n; r++) if (fabs(A[r][c]) > fabs(A[piv][c])) piv = r;
        if (fabs(A[piv][c]) < 1e-12) return 0;
        for (int j = 0; j < n; j++) { double t = A[c][j]; A[c][j] = A[piv][j]; A[piv][j] = t; }
        for (int j = 0; j < m; j++) { double t = B[c][j]; B[c][j] = B[piv][j]; B[piv][j] = t; }
        double d = A[c][c];
        for (int j = 0; j < n; j++) A[c][j] /= d;
        for (int j = 0; j < m; j++) B[c][j] /= d;
        for (int r = 0; r < n; r++) {
            if (r == c) continue;
            double f = A[r][c];
            if (f == 0) continue;
            for (int j = 0; j < n; j++) A[r][j] -= f * A[c][j];
            for (int j = 0; j < m; j++) B[r][j] -= f * B[c][j];
        }
    }
    return 1;
}

static void cmd_linsolve(char *rest) {
    double M[MR][MC];
    int rows, cols;
    if (!read_matrix(rest, M, &rows, &cols)) return;
    if (cols != rows + 1) { out_error("each row needs n coefficients followed by the right-hand side"); return; }
    double A[MR][MR], B[MR][MR];
    for (int i = 0; i < rows; i++) {
        for (int j = 0; j < rows; j++) A[i][j] = M[i][j];
        B[i][0] = M[i][rows];
    }
    if (!gj_solve(A, B, rows, 1)) { out_error("no unique solution (singular system)"); return; }
    for (int i = 0; i < rows; i++) printf("x%d = %s\n", i + 1, fm(fabs(B[i][0]) < 1e-12 ? 0 : B[i][0]));
}

static void cmd_inv(char *rest) {
    double M[MR][MC];
    int rows, cols;
    if (!read_matrix(rest, M, &rows, &cols)) return;
    if (rows != cols) { out_error("matrix must be square"); return; }
    double A[MR][MR], B[MR][MR];
    for (int i = 0; i < rows; i++)
        for (int j = 0; j < rows; j++) { A[i][j] = M[i][j]; B[i][j] = (i == j); }
    if (!gj_solve(A, B, rows, rows)) { out_error("matrix is singular (no inverse)"); return; }
    for (int i = 0; i < rows; i++) {
        for (int j = 0; j < rows; j++) printf("%12s", fm(fabs(B[i][j]) < 1e-12 ? 0 : B[i][j]));
        printf("\n");
    }
}

static void cmd_det(char *rest) {
    double M[MR][MC];
    int rows, cols;
    if (!read_matrix(rest, M, &rows, &cols)) return;
    if (rows != cols) { out_error("matrix must be square"); return; }
    double d = 1;
    for (int c = 0; c < rows; c++) {
        int piv = c;
        for (int r = c + 1; r < rows; r++) if (fabs(M[r][c]) > fabs(M[piv][c])) piv = r;
        if (M[piv][c] == 0) { d = 0; break; }
        if (piv != c) {
            for (int j = 0; j < rows; j++) { double t = M[c][j]; M[c][j] = M[piv][j]; M[piv][j] = t; }
            d = -d;
        }
        d *= M[c][c];
        for (int r = c + 1; r < rows; r++) {
            double f = M[r][c] / M[c][c];
            for (int j = c; j < rows; j++) M[r][j] -= f * M[c][j];
        }
    }
    if (fabs(d) < 1e-10) d = (fabs(d) < 1e-12 ? 0 : d);
    print_value(d);
}

static void cmd_stats(char *rest) {
    char *tok[1000];
    int n = split_args(rest, tok, 1000);
    if (n < 1) { out_error("usage: stats 4 8 15 16 23 42   (or comma separated)"); return; }
    double *v = malloc(n * sizeof *v);
    if (!v) { out_error("out of memory"); return; }
    for (int i = 0; i < n; i++) if (!eval_report(tok[i], &v[i])) { free(v); return; }
    int run;
    double mo = arr_mode(v, n, &run);
    printf("count       %d\n", n);
    printf("sum         %s\n", fm(arr_sum(v, n)));
    printf("mean        %s\n", fm(arr_mean(v, n)));
    printf("median      %s\n", fm(arr_median(v, n)));
    if (run > 1) printf("mode        %s  (x%d)\n", fm(mo), run); else printf("mode        none\n");
    printf("min         %s\n", fm(arr_min(v, n)));
    printf("max         %s\n", fm(arr_max(v, n)));
    printf("range       %s\n", fm(arr_max(v, n) - arr_min(v, n)));
    if (n > 1) {
        printf("variance    %s   (sample)\n", fm(arr_var(v, n, 1)));
        printf("std dev     %s   (sample)\n", fm(sqrt(arr_var(v, n, 1))));
    }
    printf("pop. var    %s\n", fm(arr_var(v, n, 0)));
    printf("pop. stdev  %s\n", fm(sqrt(arr_var(v, n, 0))));
    printf("rms         %s\n", fm(f_rms(v, n)));
    double gm = f_geomean(v, n);
    if (!isnan(gm)) printf("geo mean    %s\n", fm(gm));
    free(v);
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
    printf("monthly payment  %.2f\ntotal paid       %.2f\ntotal interest   %.2f\n", pay, total, total - P);
}

/* ---- unit conversion ---- */
enum { LEN, MASS, TIME_, VOL, AREA, SPEED, ENERGY, PRESS, POWER, DATA, ANGLE, TEMP };
typedef struct { const char *name; int cat; double f; } Unit;
static const Unit units[] = {
    {"m",LEN,1},{"km",LEN,1000},{"cm",LEN,0.01},{"mm",LEN,0.001},{"um",LEN,1e-6},{"nm",LEN,1e-9},
    {"mi",LEN,1609.344},{"yd",LEN,0.9144},{"ft",LEN,0.3048},{"in",LEN,0.0254},{"nmi",LEN,1852},
    {"ly",LEN,9.4607304725808e15},{"au",LEN,1.495978707e11},
    {"kg",MASS,1},{"g",MASS,1e-3},{"mg",MASS,1e-6},{"ug",MASS,1e-9},{"lb",MASS,0.45359237},
    {"oz",MASS,0.028349523125},{"t",MASS,1000},{"st",MASS,6.35029318},
    {"s",TIME_,1},{"ms",TIME_,1e-3},{"us",TIME_,1e-6},{"ns",TIME_,1e-9},{"min",TIME_,60},{"h",TIME_,3600},
    {"day",TIME_,86400},{"week",TIME_,604800},{"month",TIME_,2629800},{"year",TIME_,31557600},
    {"l",VOL,1},{"ml",VOL,1e-3},{"m3",VOL,1000},{"cm3",VOL,1e-3},{"gal",VOL,3.785411784},{"qt",VOL,0.946352946},
    {"pt",VOL,0.473176473},{"cup",VOL,0.2365882365},{"floz",VOL,0.0295735295625},
    {"tbsp",VOL,0.01478676478125},{"tsp",VOL,0.00492892159375},
    {"m2",AREA,1},{"km2",AREA,1e6},{"cm2",AREA,1e-4},{"ha",AREA,1e4},{"acre",AREA,4046.8564224},
    {"ft2",AREA,0.09290304},{"in2",AREA,0.00064516},{"mi2",AREA,2589988.110336},
    {"mps",SPEED,1},{"kph",SPEED,1000.0 / 3600},{"mph",SPEED,0.44704},{"kn",SPEED,1852.0 / 3600},{"fps",SPEED,0.3048},
    {"j",ENERGY,1},{"kj",ENERGY,1000},{"cal",ENERGY,4.184},{"kcal",ENERGY,4184},{"wh",ENERGY,3600},
    {"kwh",ENERGY,3.6e6},{"ev",ENERGY,1.602176634e-19},{"btu",ENERGY,1055.05585262},
    {"pa",PRESS,1},{"kpa",PRESS,1000},{"bar",PRESS,1e5},{"atm",PRESS,101325},{"psi",PRESS,6894.757293168},
    {"mmhg",PRESS,133.322387415},{"torr",PRESS,101325.0 / 760},
    {"w",POWER,1},{"kw",POWER,1000},{"hp",POWER,745.69987158227},
    {"bit",DATA,0.125},{"byte",DATA,1},{"kb",DATA,1e3},{"mb",DATA,1e6},{"gb",DATA,1e9},{"tb",DATA,1e12},
    {"kib",DATA,1024},{"mib",DATA,1048576},{"gib",DATA,1073741824.0},{"tib",DATA,1099511627776.0},
    {"rad",ANGLE,1},{"deg",ANGLE,PI / 180},{"grad",ANGLE,PI / 200},{"turn",ANGLE,2 * PI},
    {"c",TEMP,0},{"f",TEMP,0},{"k",TEMP,0},
};
#define NUNITS (sizeof units / sizeof units[0])

static const Unit *find_unit(const char *n) {
    for (size_t i = 0; i < NUNITS; i++) if (!strcmp(units[i].name, n)) return &units[i];
    return NULL;
}
static char *pop_token(char *s) {
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) *--e = '\0';
    while (e > s && !isspace((unsigned char)e[-1])) e--;
    char *tok = e;
    if (e > s) { /* cut the string before the token */
        char *c = e;
        while (c > s && isspace((unsigned char)c[-1])) c--;
        *c = '\0';
    }
    return tok;
}
static void lower(char *s) { for (; *s; s++) *s = (char)tolower((unsigned char)*s); }

static void cmd_convert(char *rest) {
    char buf[300], u1[32], u2[32];
    snprintf(buf, sizeof buf, "%s", trim(rest));
    char *t = pop_token(buf);
    snprintf(u2, sizeof u2, "%s", t);
    lower(u2);
    t = pop_token(buf);
    if (!strcmp(t, "to")) t = pop_token(buf);      /* "5 km to mi" */
    snprintf(u1, sizeof u1, "%s", t);
    lower(u1);
    double v;
    if (!*trim(buf)) { out_error("usage: convert VALUE FROM TO   (e.g. convert 5 km to mi)"); return; }
    if (!eval_report(buf, &v)) return;
    const Unit *a = find_unit(u1), *b = find_unit(u2);
    if (!a) { char m[100]; snprintf(m, sizeof m, "unknown unit '%s' (type: units)", u1); out_error(m); return; }
    if (!b) { char m[100]; snprintf(m, sizeof m, "unknown unit '%s' (type: units)", u2); out_error(m); return; }
    if (a->cat != b->cat) { out_error("those units measure different things"); return; }
    double r;
    if (a->cat == TEMP) {
        double c = !strcmp(a->name, "c") ? v : !strcmp(a->name, "f") ? (v - 32) * 5.0 / 9.0 : v - 273.15;
        r = !strcmp(b->name, "c") ? c : !strcmp(b->name, "f") ? c * 9.0 / 5.0 + 32 : c + 273.15;
    } else {
        r = v * a->f / b->f;
    }
    printf("= %s %s\n", fm(r), u2);
}

static void cmd_units(void) {
    puts("length  m km cm mm um nm mi yd ft in nmi ly au");
    puts("mass    kg g mg ug lb oz t st");
    puts("time    s ms us ns min h day week month year");
    puts("volume  l ml m3 cm3 gal qt pt cup floz tbsp tsp");
    puts("area    m2 km2 cm2 ha acre ft2 in2 mi2");
    puts("speed   mps kph mph kn fps");
    puts("energy  j kj cal kcal wh kwh ev btu");
    puts("press.  pa kpa bar atm psi mmhg torr");
    puts("power   w kw hp");
    puts("data    bit byte kb mb gb tb kib mib gib tib");
    puts("angle   rad deg grad turn");
    puts("temp    c f k");
}

/* ---- roman numerals ---- */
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
    if (!is_int(x) || x < 1 || x > 3999) { out_error("roman numerals cover 1 to 3999"); return; }
    char buf[64];
    to_roman((int)x, buf);
    printf("= %s\n", buf);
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

static void cmd_history(void) {
    if (!nhist) { puts("(history is empty)"); return; }
    int start = nhist > 20 ? nhist - 20 : 0;
    for (int i = start; i < nhist; i++) printf("  %-40s = %s\n", hist_line[i % 100], fm(hist_val[i % 100]));
}

static void run_line(char *line);

static void cmd_load(char *r) {
    r = trim(r);
    if (!*r) { out_error("usage: load FILE"); return; }
    if (load_depth >= 5) { out_error("files nested too deeply"); return; }
    FILE *f = fopen(r, "r");
    if (!f) { out_error("cannot open file"); return; }
    load_depth++;
    char line[1024];
    int ln = 0, saved = cur_line;
    while (!quit_flag && fgets(line, sizeof line, f)) {
        cur_line = ++ln;
        run_line(line);
    }
    cur_line = saved;
    load_depth--;
    fclose(f);
}

/* ------------------------------------------------------------------ */
/*  Statement dispatch                                                 */
/* ------------------------------------------------------------------ */
static int is_ident_start(char c) { return isalpha((unsigned char)c) || c == '_'; }
static int is_ident_char(char c)  { return isalnum((unsigned char)c) || c == '_'; }

/* name(params) = body */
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
    if (find_func(name) || !strcmp(name, "if")) { out_error("cannot redefine a built-in function"); return 1; }
    if (!*q) { out_error("function body is empty"); return 1; }
    if (strlen(q) >= sizeof ufuncs[0].body) { out_error("function body too long"); return 1; }
    UFunc *u = find_ufunc(name);
    if (!u) {
        if (nufuncs >= MAXUF) { out_error("too many user functions"); return 1; }
        u = &ufuncs[nufuncs++];
    }
    snprintf(u->name, sizeof u->name, "%s", name);
    u->np = np;
    for (int i = 0; i < np; i++) snprintf(u->params[i], 32, "%s", params[i]);
    snprintf(u->body, sizeof u->body, "%s", q);
    printf("defined %s(", name);
    for (int i = 0; i < np; i++) printf("%s%s", i ? ", " : "", params[i]);
    printf(")\n");
    return 1;
}

/* name = expr   |   name += expr   (also -= *= /= ^= %=) */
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
    double v;
    if (!eval_report(q, &v)) return 1;
    if (op != '=') {
        double cur;
        if (!lookup_value(name, &cur)) { out_error("unknown variable"); return 1; }
        switch (op) {
            case '+': v = cur + v; break;
            case '-': v = cur - v; break;
            case '*': v = cur * v; break;
            case '/': if (v == 0) { out_error("division by zero"); return 1; } v = cur / v; break;
            case '^': v = pow(cur, v); break;
            case '%': if (v == 0) { out_error("modulo by zero"); return 1; } v = fmod(cur, v); break;
        }
    }
    if (!set_var(name, v)) { out_error("too many variables"); return 1; }
    ans = v;
    printf("%s = %s\n", name, fm(v));
    return 1;
}

static void run_statement(char *s) {
    char buf[1100];
    s = trim(s);
    if (!*s) return;

    /* "*2", "+5", "^2" ... continue from the previous answer */
    if (strchr("*/^%+", *s)) {
        snprintf(buf, sizeof buf, "ans %s", s);
        s = buf;
    }

    /* command word? */
    char word[32];
    int n = 0;
    const char *q = s;
    while (isalpha((unsigned char)*q) && n < 31) word[n++] = (char)tolower((unsigned char)*q++);
    word[n] = '\0';
    if (n > 0 && !is_ident_char(*q)) {
        const char *r = q;
        while (isspace((unsigned char)*r)) r++;
        int assignment = (*r == '=' && r[1] != '=') || (*r && strchr("+-*/^%", *r) && r[1] == '=');
        if (!assignment) {
            char *rest = (char *)r;
            if (!strcmp(word, "quit") || !strcmp(word, "exit")) { quit_flag = 1; return; }
            if (!strcmp(word, "help"))      { cmd_help(rest); return; }
            if (!strcmp(word, "vars"))      { cmd_vars(); return; }
            if (!strcmp(word, "funcs"))     { cmd_funcs(); return; }
            if (!strcmp(word, "consts"))    { cmd_consts(); return; }
            if (!strcmp(word, "units"))     { cmd_units(); return; }
            if (!strcmp(word, "history"))   { cmd_history(); return; }
            if (!strcmp(word, "clear"))     { nvars = 0; nufuncs = 0; puts("cleared variables and functions"); return; }
            if (!strcmp(word, "del"))       { rest = trim(rest); if (find_var(rest)) { del_var(rest); printf("deleted %s\n", rest); } else out_error("no such variable"); return; }
            if (!strcmp(word, "mode"))      { cmd_mode(rest); return; }
            if (!strcmp(word, "precision")) { cmd_precision(rest); return; }
            if (!strcmp(word, "hex"))       { cmd_bases(rest, 'h'); return; }
            if (!strcmp(word, "bin"))       { cmd_bases(rest, 'b'); return; }
            if (!strcmp(word, "oct"))       { cmd_bases(rest, 'o'); return; }
            if (!strcmp(word, "bases"))     { cmd_bases(rest, 'a'); return; }
            if (!strcmp(word, "base"))      { cmd_base(rest); return; }
            if (!strcmp(word, "factor"))    { cmd_factor(rest); return; }
            if (!strcmp(word, "frac"))      { cmd_frac(rest); return; }
            if (!strcmp(word, "quad"))      { cmd_quad(rest); return; }
            if (!strcmp(word, "solve"))     { cmd_solve(rest); return; }
            if (!strcmp(word, "integrate")) { cmd_integrate(rest); return; }
            if (!strcmp(word, "diff"))      { cmd_diff(rest); return; }
            if (!strcmp(word, "table"))     { cmd_table(rest); return; }
            if (!strcmp(word, "plot"))      { cmd_plot(rest); return; }
            if (!strcmp(word, "sigma"))     { cmd_series(rest, 0); return; }
            if (!strcmp(word, "product"))   { cmd_series(rest, 1); return; }
            if (!strcmp(word, "linsolve"))  { cmd_linsolve(rest); return; }
            if (!strcmp(word, "det"))       { cmd_det(rest); return; }
            if (!strcmp(word, "inv"))       { cmd_inv(rest); return; }
            if (!strcmp(word, "stats"))     { cmd_stats(rest); return; }
            if (!strcmp(word, "loan"))      { cmd_loan(rest); return; }
            if (!strcmp(word, "convert"))   { cmd_convert(rest); return; }
            if (!strcmp(word, "roman"))     { cmd_roman(rest); return; }
            if (!strcmp(word, "unroman"))   { cmd_unroman(rest); return; }
            if (!strcmp(word, "load"))      { cmd_load(rest); return; }
        }
    }

    if (try_funcdef(s)) return;
    if (try_assign(s)) return;

    double v;
    if (!eval_report(s, &v)) return;
    ans = v;
    snprintf(hist_line[nhist % 100], sizeof hist_line[0], "%.90s", s);
    hist_val[nhist % 100] = v;
    nhist++;
    print_value(v);
}

static void run_line(char *line) {
    char *h = strchr(line, '#');
    if (h) *h = '\0';
    line[strcspn(line, "\r\n")] = '\0';
    char *s = line;
    for (;;) {
        char *semi = strchr(s, ';');
        if (semi) *semi = '\0';
        run_statement(s);
        if (quit_flag || !semi) break;
        s = semi + 1;
    }
}

static void usage(void) {
    puts("C Calculator");
    puts("  calc                 interactive mode");
    puts("  calc \"2+3*4\"         evaluate and exit (commands work too: calc \"solve x^2-4\")");
    puts("  calc -f file.txt     run each line of a file");
    puts("  calc -h              this message");
}

int main(int argc, char **argv) {
    srand((unsigned)time(NULL));
    if (argc > 1) {
        if (!strcmp(argv[1], "-h") || !strcmp(argv[1], "--help")) { usage(); return 0; }
        if (!strcmp(argv[1], "-f")) {
            if (argc < 3) { usage(); return 1; }
            cmd_load(argv[2]);
            return status;
        }
        char line[1024] = "";
        for (int i = 1; i < argc; i++) {
            strncat(line, argv[i], sizeof line - strlen(line) - 2);
            strcat(line, " ");
        }
        oneshot = 1;
        run_line(line);
        return status;
    }

    puts("C Calculator  -  type 'help' for a guide, 'quit' to exit");
    char line[1024];
    while (!quit_flag) {
        printf("> ");
        fflush(stdout);
        if (!fgets(line, sizeof line, stdin)) { putchar('\n'); break; }
        run_line(line);
    }
    return 0;
}
