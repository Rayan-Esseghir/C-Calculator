#ifndef CALC_H
#define CALC_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <time.h>

#ifndef PI
#define PI 3.14159265358979323846
#endif
#ifndef E_
#define E_ 2.71828182845904523536
#endif

#define MAXARGS  32
#define MAXDEPTH 150
#define MAXVARS  256
#define MAXUF    64
#define MAXLINE  4096

/* ---- Complex numbers ---- */
typedef struct { double re, im; } CVal;

static inline CVal c_make(double r, double i) { CVal v = {r, i}; return v; }
static inline CVal c_real(double r)           { CVal v = {r, 0.0}; return v; }
static inline int  c_is_real(CVal v)          { return fabs(v.im) <= 1e-12 * fmax(1.0, fabs(v.re)); }
static inline int  c_isnan(CVal v)            { return isnan(v.re) || isnan(v.im); }

/* ---- Arbitrary-precision BigInt (base 10^9) ---- */
#define BI_BASE 1000000000U
typedef struct {
    uint32_t *d;
    int len, cap, sign;
} BigInt;

void  bi_init(BigInt *a);
void  bi_free(BigInt *a);
void  bi_from_ll(BigInt *a, long long v);
void  bi_copy(BigInt *dst, const BigInt *src);
char *bi_to_str(const BigInt *a);
void  bi_add(BigInt *r, const BigInt *a, const BigInt *b);
void  bi_sub(BigInt *r, const BigInt *a, const BigInt *b);
void  bi_mul(BigInt *r, const BigInt *a, const BigInt *b);
int   bi_divmod(BigInt *q, BigInt *rem, const BigInt *a, const BigInt *b);
int   bi_pow(BigInt *r, const BigInt *b, unsigned long e);
int   bi_fact(BigInt *r, unsigned long n);
void  bi_gcd(BigInt *r, const BigInt *a, const BigInt *b);
int   bi_eval_expr(const char *s, BigInt *out, char *errbuf, size_t errsz);
int   bi_should_auto(const char *s);

/* ---- Exact Rationals ---- */
typedef struct { BigInt num, den; } Rat;
void  rat_init(Rat *r);
void  rat_free(Rat *r);
char *rat_to_str(const Rat *r);
int   rat_eval_expr(const char *s, Rat *out, char *errbuf, size_t errsz);

/* ---- State, variables & user functions ---- */
typedef struct { char name[32]; CVal val; } Var;
typedef struct { const char *name; CVal val; const char *desc; const char *desc_ar; } Const;
typedef struct { char name[32]; int np; char params[6][32]; char body[512]; } UFunc;
typedef struct { char name[32]; int had; CVal old; } SavedVar;

typedef struct {
    int   err, err_kind, dry, depth;
    char  errmsg[256];
    CVal  ans;
    int   angle_mode;   /* 0 rad, 1 deg, 2 grad */
    int   precision;
    int   exact_mode;   /* 1 = exact rational output */
    int   lang_ar;      /* 0 = EN, 1 = AR */
    int   oneshot, status, quit_flag, cur_line, load_depth;
    Var   vars[MAXVARS];
    int   nvars;
    UFunc ufuncs[MAXUF];
    int   nufuncs;
    char  hist_line[100][128];
    CVal  hist_val[100];
    int   nhist;
    /* Output capture for web UI & tests */
    char  *cap_buf;
    size_t cap_len, cap_sz;
    int    cap_on;
} CalcState;

extern CalcState CS;

/* ---- arabic.c ---- */
void        arabic_preprocess(const char *in, char *out, size_t outsz);
const char *tr(const char *en, const char *ar);

/* ---- complex_parser.c ---- */
void  calc_init(void);
void  calc_capture_start(void);
char *calc_capture_stop(void);
void  cprintf(const char *fmt, ...);
void  cputs(const char *s);
void  fail(const char *fmt, ...);
void  mfail(const char *fmt, ...);
void  out_error(const char *msg);
char *trim(char *s);
const char *fm(double v);
const char *fmc(CVal v);
void  print_cval(CVal v);
void  print_value(double v);

Var  *find_var(const char *n);
int   set_var_c(const char *n, CVal v);
int   set_var(const char *n, double v);
void  del_var(const char *n);
UFunc *find_ufunc(const char *n);
int   lookup_value(const char *name, CVal *out);
void  bind_var(SavedVar *s, const char *name, double v);
void  bind_var_c(SavedVar *s, const char *name, CVal v);
void  unbind_var(SavedVar *s);
const Const *get_consts(size_t *count);

int    is_int_d(double x);
int    to_ll(double x, long long *o);
int    to_ull(double x, unsigned long long *o);
int    is_prime_u(unsigned long long n);
double snap(double v);
int    cmpd(const void *x, const void *y);
double arr_sum(const double *a, int n);
double arr_mean(const double *a, int n);
double arr_var(const double *a, int n, int sample);
double arr_median(const double *a, int n);
double arr_mode(const double *a, int n, int *run);
double arr_min(const double *a, int n);
double arr_max(const double *a, int n);
double arr_rms(const double *a, int n);
double arr_geomean(const double *a, int n);
double calc_pmt(double P, double ratepct, double years);

CVal c_add(CVal a, CVal b);
CVal c_sub(CVal a, CVal b);
CVal c_mul(CVal a, CVal b);
CVal c_div(CVal a, CVal b);
CVal c_sqrt(CVal z);
CVal c_exp(CVal z);
CVal c_ln(CVal z);
CVal c_pow(CVal a, CVal b);
double c_abs(CVal z);
int  poly_roots_complex(const CVal *coeffs, int deg, CVal *roots);

int    evaluate_c(const char *s, CVal *out);
int    evaluate(const char *s, double *out);
int    eval_report_c(const char *s, CVal *out);
int    eval_report(const char *s, double *out);
double eval_x(const char *body, const char *var, double x);
int    check_syntax(const char *body, const char *var);
int    builtin_exists(const char *name);
const char **get_builtin_names(size_t *count);

/* ---- matrix_stats.c ---- */
void cmd_linsolve(char *rest);
void cmd_det(char *rest);
void cmd_inv(char *rest);
void cmd_matmul(char *rest);
void cmd_transpose(char *rest);
void cmd_eigen(char *rest);
void cmd_stats(char *rest);
void cmd_fit(char *rest);
void cmd_corr(char *rest);
void cmd_ttest(char *rest);

/* ---- symbolic.c ---- */
void cmd_symdiff(char *rest);
void cmd_simplify(char *rest);
void cmd_expand(char *rest);

/* ---- calculus.c ---- */
void cmd_quad(char *rest);
void cmd_roots(char *rest);
void cmd_solve(char *rest);
void cmd_nsolve(char *rest);
void cmd_integrate(char *rest);
void cmd_integrate2(char *rest);
void cmd_diff(char *rest);
void cmd_table(char *rest);
void cmd_series(char *rest, int is_product);

/* ---- units_dates.c ---- */
void cmd_convert(char *rest);
void cmd_units(void);
int  try_unit_expr(const char *s, char *out, size_t outsz);
void cmd_date(char *rest);

/* ---- plot_gfx.c ---- */
void cmd_plot(char *rest);
int  plot_to_svg(const char *exprs, double lo, double hi, const char *filename);
int  plot_to_png(const char *exprs, double lo, double hi, const char *filename);

/* ---- commands.c ---- */
int  split_args(char *s, char **tok, int max);
int  split_range(char *rest, double *a, double *b, int *has);
void build_equation(const char *s, char *out, size_t sz);
void run_statement(char *s);
void run_line(char *line);
void cmd_load(char *r);
int  save_session(const char *filename);
int  restore_session(const char *filename);
void autoload_rc(void);
const char **get_command_names(size_t *count);

/* ---- web.c ---- */
int  run_web_server(int port);


void lineedit_init(void);
void lineedit_cleanup(void);
char *lineedit_readline(const char *prompt);
void lineedit_add_history(const char *line);

void cmd_integrate3(char *rest);
#endif