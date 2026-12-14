#include "calc.h"

CalcState CS;
static const char *p;

/* ---- Constants ---- */
static const Const k_consts[] = {
    {"pi",    {PI, 0},                    "pi",                   "باي"},
    {"e",     {E_, 0},                    "Euler's number",       "عدد أويلر"},
    {"tau",   {2 * PI, 0},                "2*pi",                 "2*باي"},
    {"phi",   {1.61803398874989485, 0},   "golden ratio",         "النسبة الذهبية"},
    {"i",     {0, 1},                     "imaginary unit",       "الوحدة التخيلية"},
    {"sqrt2", {1.41421356237309505, 0},   "sqrt(2)",              "جذر 2"},
    {"ln2",   {0.693147180559945309, 0},  "ln(2)",                "لن 2"},
    {"ln10",  {2.30258509299404568, 0},   "ln(10)",               "لن 10"},
    {"inf",   {INFINITY, 0},              "infinity",             "ما لا نهاية"},
    {"c",     {299792458.0, 0},           "speed of light (m/s)", "سرعة الضوء"},
    {"g",     {9.80665, 0},               "gravity (m/s^2)",      "الجاذبية"},
    {"G",     {6.67430e-11, 0},           "gravitational const",  "ثابت الجاذبية"},
    {"h",     {6.62607015e-34, 0},        "Planck constant",      "ثابت بلانك"},
    {"kB",    {1.380649e-23, 0},          "Boltzmann constant",   "ثابت بولتزمان"},
    {"NA",    {6.02214076e23, 0},         "Avogadro constant",    "ثابت أفوغادرو"},
    {"R",     {8.314462618, 0},           "gas constant",         "ثابت الغازات"},
    {"qe",    {1.602176634e-19, 0},       "elementary charge",    "الشحنة الأولية"},
    {"me",    {9.1093837015e-31, 0},      "electron mass",        "كتلة الإلكترون"},
};
const Const *get_consts(size_t *count) { *count = sizeof k_consts / sizeof k_consts[0]; return k_consts; }

void calc_init(void) {
    memset(&CS, 0, sizeof CS);
    CS.precision = 10;
}

static void cap_append(const char *s, size_t n) {
    if (!CS.cap_on) return;
    if (CS.cap_len + n + 1 > CS.cap_sz) {
        size_t ns = CS.cap_sz ? CS.cap_sz * 2 : 4096;
        while (ns < CS.cap_len + n + 1) ns *= 2;
        CS.cap_buf = realloc(CS.cap_buf, ns);
        CS.cap_sz = ns;
    }
    memcpy(CS.cap_buf + CS.cap_len, s, n);
    CS.cap_len += n;
    CS.cap_buf[CS.cap_len] = '\0';
}

void calc_capture_start(void) {
    free(CS.cap_buf);
    CS.cap_buf = malloc(4096); CS.cap_buf[0] = '\0';
    CS.cap_sz = 4096; CS.cap_len = 0; CS.cap_on = 1;
}

char *calc_capture_stop(void) {
    CS.cap_on = 0;
    char *r = CS.cap_buf; CS.cap_buf = NULL; CS.cap_len = CS.cap_sz = 0;
    return r ? r : strdup("");
}

void cprintf(const char *fmt, ...) {
    char buf[4096];
    va_list ap, ap2; va_start(ap, fmt); va_copy(ap2, ap);
    int n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n >= 0 && (size_t)n < sizeof buf) {
        if (CS.cap_on) cap_append(buf, (size_t)n);
        else fwrite(buf, 1, (size_t)n, stdout);
    } else if (n > 0) {
        char *h = malloc((size_t)n + 1);
        vsnprintf(h, (size_t)n + 1, fmt, ap2);
        if (CS.cap_on) cap_append(h, (size_t)n);
        else fwrite(h, 1, (size_t)n, stdout);
        free(h);
    }
    va_end(ap2);
}

void cputs(const char *s) { cprintf("%s\n", s); }

static void vset(int k, const char *fmt, va_list ap) {
    if (CS.err) return;
    CS.err = 1; CS.err_kind = k;
    vsnprintf(CS.errmsg, sizeof CS.errmsg, fmt, ap);
}
void fail(const char *fmt, ...)  { va_list a; va_start(a, fmt); vset(1, fmt, a); va_end(a); }
void mfail(const char *fmt, ...) { if (CS.dry) return; va_list a; va_start(a, fmt); vset(2, fmt, a); va_end(a); }

void out_error(const char *msg) {
    const char *e = CS.lang_ar ? "خطأ" : "Error";
    if (CS.cap_on) cprintf("%s: %s\n", e, msg);
    else fprintf(CS.oneshot ? stderr : stdout, "%s: %s\n", e, msg);
    CS.status = 1;
}

char *trim(char *s) {
    while (isspace((unsigned char)*s)) s++;
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) *--e = '\0';
    return s;
}

static void fmt_d(double v, char *buf, size_t sz) {
    if (isnan(v)) snprintf(buf, sz, "nan");
    else if (isinf(v)) snprintf(buf, sz, v < 0 ? "-inf" : "inf");
    else if (fabs(v) < 1e-14) snprintf(buf, sz, "0");
    else if (v == floor(v) && fabs(v) < 1e15) snprintf(buf, sz, "%.0f", v);
    else snprintf(buf, sz, "%.*g", CS.precision, v);
}

const char *fm(double v) {
    static char b[16][64]; static int k = 0;
    k = (k + 1) & 15; fmt_d(v, b[k], 64); return b[k];
}

const char *fmc(CVal v) {
    static char b[16][128]; static int k = 0; k = (k + 1) & 15;
    if (c_isnan(v)) { snprintf(b[k], 128, "nan"); return b[k]; }
    double r = fabs(v.re) < 1e-12 * fmax(1.0, fabs(v.im)) ? 0.0 : v.re;
    double m = fabs(v.im) < 1e-12 * fmax(1.0, fabs(v.re)) ? 0.0 : v.im;
    if (m == 0.0) { fmt_d(r, b[k], 128); return b[k]; }
    char rb[64], ib[64]; double am = fabs(m); fmt_d(am, ib, 64);
    int one = fabs(am - 1.0) < 1e-12;
    if (r == 0.0) snprintf(b[k], 128, one ? "%si" : "%s%si", m < 0 ? "-" : "", ib);
    else { fmt_d(r, rb, 64); snprintf(b[k], 128, one ? "%s %c i" : "%s %c %si", rb, m < 0 ? '-' : '+', ib); }
    return b[k];
}

void print_cval(CVal v) { if (CS.oneshot) cputs(fmc(v)); else cprintf("= %s\n", fmc(v)); }
void print_value(double v) { print_cval(c_real(v)); }

/* ---- Variable & Function Tables ---- */
Var *find_var(const char *n) {
    for (int i = 0; i < CS.nvars; i++) if (!strcmp(CS.vars[i].name, n)) return &CS.vars[i];
    return NULL;
}
int set_var_c(const char *n, CVal v) {
    Var *x = find_var(n);
    if (x) { x->val = v; return 1; }
    if (CS.nvars >= MAXVARS) return 0;
    snprintf(CS.vars[CS.nvars].name, 32, "%s", n);
    CS.vars[CS.nvars++].val = v;
    return 1;
}
int set_var(const char *n, double v) { return set_var_c(n, c_real(v)); }
void del_var(const char *n) {
    for (int i = 0; i < CS.nvars; i++) if (!strcmp(CS.vars[i].name, n)) { CS.vars[i] = CS.vars[--CS.nvars]; return; }
}
UFunc *find_ufunc(const char *n) {
    for (int i = 0; i < CS.nufuncs; i++) if (!strcmp(CS.ufuncs[i].name, n)) return &CS.ufuncs[i];
    return NULL;
}
int lookup_value(const char *name, CVal *out) {
    if (!strcmp(name, "ans")) { *out = CS.ans; return 1; }
    Var *v = find_var(name); if (v) { *out = v->val; return 1; }
    size_t nc; const Const *cs = get_consts(&nc);
    for (size_t i = 0; i < nc; i++) if (!strcmp(cs[i].name, name)) { *out = cs[i].val; return 1; }
    return 0;
}
void bind_var_c(SavedVar *s, const char *name, CVal v) {
    snprintf(s->name, 32, "%s", name);
    Var *x = find_var(name); s->had = (x != NULL); s->old = x ? x->val : c_real(0);
    set_var_c(name, v);
}
void bind_var(SavedVar *s, const char *name, double v) { bind_var_c(s, name, c_real(v)); }
void unbind_var(SavedVar *s) { if (s->had) set_var_c(s->name, s->old); else del_var(s->name); }

/* ---- Complex Math Operations ---- */
CVal c_add(CVal a, CVal b) { return c_make(a.re + b.re, a.im + b.im); }
CVal c_sub(CVal a, CVal b) { return c_make(a.re - b.re, a.im - b.im); }
CVal c_mul(CVal a, CVal b) { return c_make(a.re * b.re - a.im * b.im, a.re * b.im + a.im * b.re); }
CVal c_div(CVal a, CVal b) {
    double d = b.re * b.re + b.im * b.im;
    if (d == 0.0) return c_make(NAN, NAN);
    return c_make((a.re * b.re + a.im * b.im) / d, (a.im * b.re - a.re * b.im) / d);
}
double c_abs(CVal z) { return hypot(z.re, z.im); }
CVal c_sqrt(CVal z) {
    double r = hypot(z.re, z.im);
    double re = sqrt(0.5 * (r + z.re));
    double im = sqrt(0.5 * fmax(0.0, r - z.re));
    if (z.im < 0) im = -im;
    return c_make(re, im);
}
CVal c_exp(CVal z) { double e = exp(z.re); return c_make(e * cos(z.im), e * sin(z.im)); }
CVal c_ln(CVal z)  { double r = hypot(z.re, z.im); return r == 0 ? c_make(NAN, NAN) : c_make(log(r), atan2(z.im, z.re)); }
CVal c_pow(CVal a, CVal b) {
    if (a.re == 0 && a.im == 0) return (b.re == 0 && b.im == 0) ? c_real(1) : (b.re > 0 ? c_real(0) : c_make(NAN, NAN));
    if (c_is_real(a) && c_is_real(b) && (a.re > 0 || is_int_d(b.re))) return c_real(pow(a.re, b.re));
    return c_exp(c_mul(b, c_ln(a)));
}
static CVal c_sin_z(CVal z) { return c_make(sin(z.re) * cosh(z.im), cos(z.re) * sinh(z.im)); }
static CVal c_cos_z(CVal z) { return c_make(cos(z.re) * cosh(z.im), -sin(z.re) * sinh(z.im)); }
static CVal c_tan_z(CVal z) { return c_div(c_sin_z(z), c_cos_z(z)); }

/* Durand-Kerner complex polynomial root finder (any degree <= 64) */
int poly_roots_complex(const CVal *coeffs, int deg, CVal *roots) {
    if (deg < 1 || deg > 64) return 0;
    CVal a[65];
    for (int k = 0; k <= deg; k++) a[k] = c_div(coeffs[k], coeffs[0]);
    for (int k = 0; k < deg; k++) {
        double ang = 2.0 * PI * k / deg + 0.12345;
        double rad = 1.0 + 0.3 * k / deg;
        roots[k] = c_make(rad * cos(ang), rad * sin(ang));
    }
    for (int it = 0; it < 2000; it++) {
        double maxstep = 0;
        for (int k = 0; k < deg; k++) {
            CVal z = roots[k], pval = a[0];
            for (int j = 1; j <= deg; j++) pval = c_add(c_mul(pval, z), a[j]);
            CVal denom = c_real(1.0);
            for (int j = 0; j < deg; j++) if (j != k) denom = c_mul(denom, c_sub(z, roots[j]));
            CVal step = c_div(pval, denom);
            if (c_isnan(step)) continue;
            roots[k] = c_sub(z, step);
            double s = c_abs(step);
            if (s > maxstep) maxstep = s;
        }
        if (maxstep < 1e-13) break;
    }
    return deg;
}

/* ---- Helpers ---- */
int is_int_d(double x) { return isfinite(x) && x == floor(x); }
int to_ll(double x, long long *o) { if (!is_int_d(x) || fabs(x) > 9e18) return 0; *o = (long long)x; return 1; }
int to_ull(double x, unsigned long long *o) { if (!is_int_d(x) || x < 0 || x > 9e15) return 0; *o = (unsigned long long)x; return 1; }
int is_prime_u(unsigned long long n) {
    if (n < 2) return 0;
    if (n < 4) return 1;
    if (n % 2 == 0 || n % 3 == 0) return 0;
    for (unsigned long long i = 5; i * i <= n; i += 6) if (n % i == 0 || n % (i + 2) == 0) return 0;
    return 1;
}
double snap(double v) { return fabs(v) < 1e-14 ? 0.0 : v; }
static double to_rad_d(double x) { return CS.angle_mode == 1 ? x * PI / 180.0 : CS.angle_mode == 2 ? x * PI / 200.0 : x; }
static double from_rad_d(double x) { return CS.angle_mode == 1 ? x * 180.0 / PI : CS.angle_mode == 2 ? x * 200.0 / PI : x; }
static int feq_d(double a, double b) { return fabs(a - b) <= 1e-12 * fmax(1.0, fmax(fabs(a), fabs(b))); }

int cmpd(const void *x, const void *y) { double a = *(const double *)x, b = *(const double *)y; return (a > b) - (a < b); }
double arr_sum(const double *a, int n) { double s = 0; for (int i = 0; i < n; i++) s += a[i]; return s; }
double arr_mean(const double *a, int n) { return arr_sum(a, n) / n; }
double arr_var(const double *a, int n, int sample) {
    if (n - sample <= 0) return NAN;
    double m = arr_mean(a, n), s = 0;
    for (int i = 0; i < n; i++) s += (a[i] - m) * (a[i] - m);
    return s / (n - sample);
}
double arr_median(const double *a, int n) {
    double *t = malloc((size_t)n * sizeof *t); memcpy(t, a, (size_t)n * sizeof *t);
    qsort(t, (size_t)n, sizeof *t, cmpd);
    double r = (n % 2) ? t[n / 2] : (t[n / 2 - 1] + t[n / 2]) / 2.0;
    free(t); return r;
}
double arr_mode(const double *a, int n, int *run) {
    double *t = malloc((size_t)n * sizeof *t); memcpy(t, a, (size_t)n * sizeof *t);
    qsort(t, (size_t)n, sizeof *t, cmpd);
    double best = t[0]; int bestc = 1, c = 1;
    for (int i = 1; i < n; i++) { if (t[i] == t[i - 1]) c++; else c = 1; if (c > bestc) { bestc = c; best = t[i]; } }
    free(t); *run = bestc; return best;
}
double arr_min(const double *a, int n) { double m = a[0]; for (int i = 1; i < n; i++) if (a[i] < m) m = a[i]; return m; }
double arr_max(const double *a, int n) { double m = a[0]; for (int i = 1; i < n; i++) if (a[i] > m) m = a[i]; return m; }
double arr_rms(const double *a, int n) { double s = 0; for (int i = 0; i < n; i++) s += a[i] * a[i]; return sqrt(s / n); }
double arr_geomean(const double *a, int n) {
    double s = 0; for (int i = 0; i < n; i++) { if (a[i] <= 0) return NAN; s += log(a[i]); }
    return exp(s / n);
}
double calc_pmt(double P, double ratepct, double years) {
    double r = ratepct / 1200.0, m = years * 12.0;
    if (m <= 0) return NAN;
    return r == 0 ? P / m : P * r / (1.0 - pow(1.0 + r, -m));
}

/* ---- Complex-aware built-in functions ---- */
typedef CVal (*CFN)(const CVal *, int);
static double gcd2(double x, double y) { x = fabs(x); y = fabs(y); while (y != 0) { double t = fmod(x, y); x = y; y = t; } return x; }

static CVal f_sqrt(const CVal *a, int n)  { (void)n; return c_sqrt(a[0]); }
static CVal f_cbrt(const CVal *a, int n)  { (void)n; return c_is_real(a[0]) ? c_real(cbrt(a[0].re)) : c_pow(a[0], c_real(1.0/3.0)); }
static CVal f_abs(const CVal *a, int n)   { (void)n; return c_real(c_abs(a[0])); }
static CVal f_re(const CVal *a, int n)    { (void)n; return c_real(a[0].re); }
static CVal f_im(const CVal *a, int n)    { (void)n; return c_real(a[0].im); }
static CVal f_conj(const CVal *a, int n)  { (void)n; return c_make(a[0].re, -a[0].im); }
static CVal f_arg(const CVal *a, int n)   { (void)n; return c_real(from_rad_d(atan2(a[0].im, a[0].re))); }
static CVal f_exp(const CVal *a, int n)   { (void)n; return c_exp(a[0]); }
static CVal f_ln(const CVal *a, int n)    { (void)n; return c_ln(a[0]); }
static CVal f_log(const CVal *a, int n)   { return n == 1 ? c_div(c_ln(a[0]), c_real(log(10.0))) : c_div(c_ln(a[0]), c_ln(a[1])); }
static CVal f_log10(const CVal *a, int n) { (void)n; return c_div(c_ln(a[0]), c_real(log(10.0))); }
static CVal f_log2(const CVal *a, int n)  { (void)n; return c_div(c_ln(a[0]), c_real(log(2.0))); }
static CVal f_pow(const CVal *a, int n)   { (void)n; return c_pow(a[0], a[1]); }
static CVal f_sin(const CVal *a, int n)   { (void)n; return c_is_real(a[0]) ? c_real(snap(sin(to_rad_d(a[0].re)))) : c_sin_z(a[0]); }
static CVal f_cos(const CVal *a, int n)   { (void)n; return c_is_real(a[0]) ? c_real(snap(cos(to_rad_d(a[0].re)))) : c_cos_z(a[0]); }
static CVal f_tan(const CVal *a, int n)   { (void)n; return c_is_real(a[0]) ? c_real(snap(tan(to_rad_d(a[0].re)))) : c_tan_z(a[0]); }
static CVal f_asin(const CVal *a, int n)  { (void)n; double x = a[0].re; return (x < -1 || x > 1) ? c_make(NAN,NAN) : c_real(from_rad_d(asin(x))); }
static CVal f_acos(const CVal *a, int n)  { (void)n; double x = a[0].re; return (x < -1 || x > 1) ? c_make(NAN,NAN) : c_real(from_rad_d(acos(x))); }
static CVal f_atan(const CVal *a, int n)  { (void)n; return c_real(from_rad_d(atan(a[0].re))); }
static CVal f_atan2(const CVal *a, int n) { (void)n; return c_real(from_rad_d(atan2(a[0].re, a[1].re))); }
static CVal f_sinh(const CVal *a, int n)  { (void)n; return c_real(sinh(a[0].re)); }
static CVal f_cosh(const CVal *a, int n)  { (void)n; return c_real(cosh(a[0].re)); }
static CVal f_tanh(const CVal *a, int n)  { (void)n; return c_real(tanh(a[0].re)); }
static CVal f_floor(const CVal *a, int n) { (void)n; return c_real(floor(a[0].re)); }
static CVal f_ceil(const CVal *a, int n)  { (void)n; return c_real(ceil(a[0].re)); }
static CVal f_round(const CVal *a, int n) { double s = n > 1 ? pow(10.0, a[1].re) : 1.0; return c_real(round(a[0].re * s) / s); }
static CVal f_sign(const CVal *a, int n)  { (void)n; return c_real((a[0].re > 0) - (a[0].re < 0)); }
static CVal f_gamma(const CVal *a, int n) { (void)n; return c_real(tgamma(a[0].re)); }
static CVal f_erf(const CVal *a, int n)   { (void)n; return c_real(erf(a[0].re)); }
static CVal f_hypot(const CVal *a, int n) { (void)n; return c_real(hypot(a[0].re, a[1].re)); }
static CVal f_deg(const CVal *a, int n)   { (void)n; return c_real(a[0].re * 180.0 / PI); }
static CVal f_rad(const CVal *a, int n)   { (void)n; return c_real(a[0].re * PI / 180.0); }

static CVal f_fact(const CVal *a, int n) {
    (void)n; double x = a[0].re;
    if (is_int_d(x)) {
        if (x < 0 || x > 170) return c_make(NAN, NAN);
        double r = 1; for (int i = 2; i <= (int)x; i++) r *= i;
        return c_real(r);
    }
    return x > -1 ? c_real(tgamma(x + 1)) : c_make(NAN, NAN);
}
static CVal f_comb(const CVal *a, int n) {
    (void)n; double N = a[0].re, K = a[1].re;
    if (!is_int_d(N) || !is_int_d(K) || K < 0 || N < 0 || K > N) return c_make(NAN, NAN);
    if (K > N - K) K = N - K;
    double r = 1; for (double i = 1; i <= K; i++) r = r * (N - K + i) / i;
    return c_real(round(r));
}
static CVal f_perm(const CVal *a, int n) {
    (void)n; double N = a[0].re, K = a[1].re;
    if (!is_int_d(N) || !is_int_d(K) || K < 0 || N < 0 || K > N) return c_make(NAN, NAN);
    double r = 1; for (double i = 0; i < K; i++) r *= (N - i);
    return c_real(r);
}
static CVal f_fib(const CVal *a, int n) {
    (void)n; double x = a[0].re; if (!is_int_d(x) || x < 0 || x > 1476) return c_make(NAN, NAN);
    double u = 0, v = 1; for (int i = 0; i < (int)x; i++) { double t = u + v; u = v; v = t; }
    return c_real(u);
}
static CVal f_gcd(const CVal *a, int n) {
    double g = 0; for (int i = 0; i < n; i++) { if (!is_int_d(a[i].re)) return c_make(NAN,NAN); g = gcd2(g, a[i].re); }
    return c_real(g);
}
static CVal f_lcm(const CVal *a, int n) {
    double l = 1; for (int i = 0; i < n; i++) { if (!is_int_d(a[i].re)) return c_make(NAN,NAN); if (a[i].re == 0) return c_real(0); l = fabs(l / gcd2(l, a[i].re) * a[i].re); }
    return c_real(l);
}
static CVal f_isprime(const CVal *a, int n) { (void)n; unsigned long long u; return to_ull(a[0].re, &u) ? c_real(is_prime_u(u)) : c_make(NAN,NAN); }
static CVal f_min(const CVal *a, int n) { double m = a[0].re; for (int i = 1; i < n; i++) if (a[i].re < m) m = a[i].re; return c_real(m); }
static CVal f_max(const CVal *a, int n) { double m = a[0].re; for (int i = 1; i < n; i++) if (a[i].re > m) m = a[i].re; return c_real(m); }
static CVal f_sum(const CVal *a, int n) { CVal s = c_real(0); for (int i = 0; i < n; i++) s = c_add(s, a[i]); return s; }
static CVal f_avg(const CVal *a, int n) { return c_div(f_sum(a, n), c_real(n)); }
static CVal f_pmt(const CVal *a, int n) { (void)n; return c_real(calc_pmt(a[0].re, a[1].re, a[2].re)); }
static CVal f_norm_cdf(const CVal *a, int n) {
    double mu = n > 1 ? a[1].re : 0, s = n > 2 ? a[2].re : 1;
    return s <= 0 ? c_make(NAN,NAN) : c_real(0.5 * erfc(-(a[0].re - mu) / s / sqrt(2.0)));
}

typedef struct { const char *name; int mn, mx; CFN fn; } Func;
static const Func funcs[] = {
    {"sqrt",1,1,f_sqrt},{"cbrt",1,1,f_cbrt},{"abs",1,1,f_abs},{"re",1,1,f_re},{"im",1,1,f_im},
    {"conj",1,1,f_conj},{"arg",1,1,f_arg},{"exp",1,1,f_exp},{"ln",1,1,f_ln},{"log",1,2,f_log},
    {"log10",1,1,f_log10},{"log2",1,1,f_log2},{"pow",2,2,f_pow},{"sin",1,1,f_sin},{"cos",1,1,f_cos},
    {"tan",1,1,f_tan},{"asin",1,1,f_asin},{"acos",1,1,f_acos},{"atan",1,1,f_atan},{"atan2",2,2,f_atan2},
    {"sinh",1,1,f_sinh},{"cosh",1,1,f_cosh},{"tanh",1,1,f_tanh},{"floor",1,1,f_floor},{"ceil",1,1,f_ceil},
    {"round",1,2,f_round},{"sign",1,1,f_sign},{"gamma",1,1,f_gamma},{"erf",1,1,f_erf},{"hypot",2,2,f_hypot},
    {"deg",1,1,f_deg},{"rad",1,1,f_rad},{"fact",1,1,f_fact},{"comb",2,2,f_comb},{"ncr",2,2,f_comb},
    {"perm",2,2,f_perm},{"npr",2,2,f_perm},{"fib",1,1,f_fib},{"gcd",2,MAXARGS,f_gcd},{"lcm",2,MAXARGS,f_lcm},
    {"isprime",1,1,f_isprime},{"min",1,MAXARGS,f_min},{"max",1,MAXARGS,f_max},{"sum",1,MAXARGS,f_sum},
    {"avg",1,MAXARGS,f_avg},{"mean",1,MAXARGS,f_avg},{"pmt",3,3,f_pmt},{"norm_cdf",1,3,f_norm_cdf},
};
#define NFUNCS (sizeof funcs / sizeof funcs[0])

static const Func *find_func(const char *name) {
    for (size_t i = 0; i < NFUNCS; i++) if (!strcmp(funcs[i].name, name)) return &funcs[i];
    return NULL;
}
int builtin_exists(const char *name) { return find_func(name) != NULL || !strcmp(name, "if"); }

const char **get_builtin_names(size_t *count) {
    static const char *names[NFUNCS];
    for (size_t i = 0; i < NFUNCS; i++) names[i] = funcs[i].name;
    *count = NFUNCS;
    return names;
}

/* ---- Recursive Descent Complex Expression Parser ---- */
static void skip(void) { while (isspace((unsigned char)*p)) p++; }
static CVal expr(void);
static CVal unary(void);

static CVal lazy_if(void) {
    p++;
    CVal c = expr(); skip(); if (CS.err) return c_real(0);
    if (*p != ',') { fail("if() needs 3 arguments"); return c_real(0); } p++;
    int take = (c.re != 0 || c.im != 0);
    if (!take) CS.dry++;
    CVal a = expr();
    if (!take) CS.dry--;
    skip(); if (CS.err) return c_real(0);
    if (*p != ',') { fail("if() needs 3 arguments"); return c_real(0); } p++;
    if (take) CS.dry++;
    CVal b = expr();
    if (take) CS.dry--;
    skip(); if (CS.err) return c_real(0);
    if (*p != ')') { fail("missing ')'"); return c_real(0); } p++;
    return take ? a : b;
}

static CVal number(void) {
    char *end;
    if (p[0] == '0') {
        int base = 0; char c = (char)tolower((unsigned char)p[1]);
        if (c == 'x' && isxdigit((unsigned char)p[2])) base = 16;
        else if (c == 'b' && (p[2] == '0' || p[2] == '1')) base = 2;
        else if (c == 'o' && p[2] >= '0' && p[2] <= '7') base = 8;
        if (base) { unsigned long long v = strtoull(p + 2, &end, base); p = end; return c_real((double)v); }
    }
    double v = strtod(p, &end); p = end;
    return c_real(v);
}

static CVal identifier(void) {
    char name[32]; int n = 0;
    while (isalnum((unsigned char)*p) || *p == '_') { if (n < 31) name[n++] = *p; p++; }
    name[n] = '\0'; skip();
    if (*p == '(') {
        if (!strcmp(name, "if")) return lazy_if();
        UFunc *u = find_ufunc(name);
        const Func *f = u ? NULL : find_func(name);
        if (u || f) {
            p++;
            CVal args[MAXARGS]; int na = 0; skip();
            if (*p == ')') p++;
            else for (;;) {
                CVal v = expr(); if (CS.err) return c_real(0);
                if (na < MAXARGS) args[na++] = v;
                skip();
                if (*p == ',') { p++; continue; }
                if (*p == ')') { p++; break; }
                fail("expected ',' or ')'"); return c_real(0);
            }
            if (f) {
                if (na < f->mn || na > f->mx) { fail("wrong argument count for %s()", f->name); return c_real(0); }
                if (CS.dry) return c_real(0);
                CVal r = f->fn(args, na);
                if (c_isnan(r)) { mfail("math domain error in %s()", f->name); return c_real(0); }
                return r;
            } else {
                if (na != u->np) { fail("%s() expects %d args", u->name, u->np); return c_real(0); }
                if (CS.dry) return c_real(0);
                if (CS.depth >= MAXDEPTH) { mfail("recursion too deep"); return c_real(0); }
                SavedVar sv[6]; for (int i = 0; i < na; i++) bind_var_c(&sv[i], u->params[i], args[i]);
                const char *save = p; CS.depth++; p = u->body;
                CVal r = expr(); skip();
                if (!CS.err && *p) fail("unexpected '%c' in %s()", *p, u->name);
                CS.depth--; p = save;
                for (int i = na - 1; i >= 0; i--) unbind_var(&sv[i]);
                return CS.err ? c_real(0) : r;
            }
        }
    }
    CVal v;
    if (lookup_value(name, &v)) return v;
    fail("unknown identifier '%s'", name);
    return c_real(0);
}

static CVal primary(void) {
    skip(); if (CS.err) return c_real(0);
    if (*p == '(') { p++; CVal v = expr(); skip(); if (*p == ')') p++; else fail("missing ')'"); return v; }
    if (isdigit((unsigned char)*p) || (*p == '.' && isdigit((unsigned char)p[1]))) return number();
    if (isalpha((unsigned char)*p) || *p == '_') return identifier();
    fail(*p ? "unexpected '%c'" : "unexpected end of expression", *p);
    return c_real(0);
}

static CVal postfix(void) {
    CVal v = primary();
    for (;;) {
        skip();
        if (!CS.err && *p == '!' && p[1] != '=') {
            p++; v = f_fact(&v, 1);
            if (c_isnan(v)) { mfail("factorial domain error"); v = c_real(0); }
        } else break;
    }
    return v;
}

static CVal power(void) {
    CVal base = postfix(); skip(); if (CS.err) return c_real(0);
    if (*p == '^' || (p[0] == '*' && p[1] == '*')) {
        p += (*p == '^') ? 1 : 2;
        CVal ex = unary(); if (CS.err) return c_real(0);
        CVal r = c_pow(base, ex);
        if (c_isnan(r)) { mfail("invalid power"); return c_real(0); }
        return r;
    }
    return base;
}

static CVal unary(void) {
    skip();
    if (*p == '-') { p++; CVal v = unary(); return c_make(-v.re, -v.im); }
    if (*p == '+') { p++; return unary(); }
    if (*p == '~') { p++; CVal v = unary(); long long x; if (!to_ll(v.re, &x)) { mfail("~ needs integer"); return c_real(0); } return c_real((double)(~x)); }
    return power();
}

static CVal term(void) {
    CVal v = unary();
    for (;;) {
        skip(); if (CS.err) return c_real(0);
        char c = *p;
        if (c == '*') { p++; v = c_mul(v, unary()); }
        else if (c == '/') { p++; CVal d = unary(); if (d.re == 0 && d.im == 0) { mfail("division by zero"); return c_real(0); } v = c_div(v, d); }
        else if (c == '%') { p++; CVal d = unary(); if (d.re == 0) { mfail("modulo by zero"); return c_real(0); } v = c_real(fmod(v.re, d.re)); }
        else if (c == '(' || isalpha((unsigned char)c) || c == '_') { v = c_mul(v, power()); }
        else return v;
    }
}

static CVal add(void) {
    CVal v = term();
    for (;;) {
        skip(); if (CS.err) return c_real(0);
        if (*p == '+') { p++; v = c_add(v, term()); }
        else if (*p == '-') { p++; v = c_sub(v, term()); }
        else return v;
    }
}

static CVal bitop(char op, CVal x, CVal y) {
    long long a, b;
    if (!to_ll(x.re, &a) || !to_ll(y.re, &b)) { mfail("bitwise op needs integers"); return c_real(0); }
    if (op == '&') return c_real((double)(a & b));
    if (op == '|') return c_real((double)(a | b));
    if (op == 'L') return c_real((double)(long long)((unsigned long long)a << b));
    return c_real((double)(a >> b));
}

static CVal shiftx(void) {
    CVal v = add();
    for (;;) {
        skip(); if (CS.err) return c_real(0);
        if (p[0] == '<' && p[1] == '<') { p += 2; v = bitop('L', v, add()); }
        else if (p[0] == '>' && p[1] == '>') { p += 2; v = bitop('R', v, add()); }
        else return v;
    }
}
static CVal band(void) {
    CVal v = shiftx();
    for (;;) { skip(); if (CS.err) return c_real(0); if (p[0] == '&' && p[1] != '&') { p++; v = bitop('&', v, shiftx()); } else return v; }
}
static CVal bor(void) {
    CVal v = band();
    for (;;) { skip(); if (CS.err) return c_real(0); if (p[0] == '|' && p[1] != '|') { p++; v = bitop('|', v, band()); } else return v; }
}
static CVal cmpx(void) {
    CVal v = bor(); skip(); if (CS.err) return c_real(0);
    if (p[0] == '=' && p[1] == '=') { p += 2; CVal r = bor(); return c_real(feq_d(v.re, r.re) && feq_d(v.im, r.im)); }
    if (p[0] == '!' && p[1] == '=') { p += 2; CVal r = bor(); return c_real(!(feq_d(v.re, r.re) && feq_d(v.im, r.im))); }
    if (p[0] == '<' && p[1] == '=') { p += 2; CVal r = bor(); return c_real(v.re <= r.re || feq_d(v.re, r.re)); }
    if (p[0] == '>' && p[1] == '=') { p += 2; CVal r = bor(); return c_real(v.re >= r.re || feq_d(v.re, r.re)); }
    if (p[0] == '<' && p[1] != '<') { p++;    CVal r = bor(); return c_real(v.re < r.re && !feq_d(v.re, r.re)); }
    if (p[0] == '>' && p[1] != '>') { p++;    CVal r = bor(); return c_real(v.re > r.re && !feq_d(v.re, r.re)); }
    return v;
}
static CVal landx(void) {
    CVal v = cmpx();
    for (;;) { skip(); if (CS.err) return c_real(0); if (p[0] == '&' && p[1] == '&') { p += 2; CVal r = cmpx(); v = c_real((v.re!=0||v.im!=0) && (r.re!=0||r.im!=0)); } else return v; }
}
static CVal lorx(void) {
    CVal v = landx();
    for (;;) { skip(); if (CS.err) return c_real(0); if (p[0] == '|' && p[1] == '|') { p += 2; CVal r = landx(); v = c_real((v.re!=0||v.im!=0) || (r.re!=0||r.im!=0)); } else return v; }
}
static CVal expr(void) { return lorx(); }

int evaluate_c(const char *s, CVal *out) {
    p = s; CS.err = 0; CS.err_kind = 0; CS.dry = 0; CS.depth = 0;
    CVal v = expr(); skip();
    if (!CS.err && *p) fail("unexpected '%c'", *p);
    if (CS.err) return 0;
    *out = v; return 1;
}
int evaluate(const char *s, double *out) {
    CVal v; if (!evaluate_c(s, &v)) return 0;
    *out = v.re; return 1;
}
int eval_report_c(const char *s, CVal *out) {
    if (!evaluate_c(s, out)) { out_error(CS.errmsg); return 0; }
    return 1;
}
int eval_report(const char *s, double *out) {
    if (!evaluate(s, out)) { out_error(CS.errmsg); return 0; }
    return 1;
}
double eval_x(const char *body, const char *var, double x) {
    set_var(var, x); CVal y;
    if (!evaluate_c(body, &y) || !c_is_real(y)) return NAN;
    return y.re;
}
int check_syntax(const char *body, const char *var) {
    set_var(var, 1.0); CVal y;
    if (!evaluate_c(body, &y) && CS.err_kind == 1) { out_error(CS.errmsg); return 0; }
    return 1;
}