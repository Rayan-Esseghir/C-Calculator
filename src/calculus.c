#include "calc.h"

void cmd_quad(char *r) {
    char *tok[4]; int n = split_args(r, tok, 4); double a, b, c;
    if (n != 3) { out_error("usage: quad a b c"); return; }
    if (!eval_report(tok[0], &a) || !eval_report(tok[1], &b) || !eval_report(tok[2], &c)) return;
    if (a == 0) { if (b == 0) out_error("not an equation"); else cprintf("x = %s\n", fm(-c/b)); return; }
    double D = b * b - 4 * a * c;
    cprintf("discriminant = %s\n", fm(D));
    CVal sD = c_sqrt(c_real(D));
    CVal x1 = c_div(c_sub(c_real(-b), sD), c_real(2 * a));
    CVal x2 = c_div(c_add(c_real(-b), sD), c_real(2 * a));
    cprintf("x1 = %s\nx2 = %s\n", fmc(x1), fmc(x2));
}

/* Complex roots of a polynomial of any degree: roots c_n ... c_1 c_0 */
void cmd_roots(char *rest) {
    char *tok[66];
    int n = split_args(rest, tok, 66);
    if (n < 2) { out_error("usage: roots a_n ... a_1 a_0   (e.g. roots 1 0 1 for x^2+1=0)"); return; }
    CVal coeffs[66], roots[65];
    for (int i = 0; i < n; i++) if (!eval_report_c(tok[i], &coeffs[i])) return;
    int deg = n - 1;
    if (coeffs[0].re == 0 && coeffs[0].im == 0) { out_error("leading coefficient cannot be zero"); return; }
    poly_roots_complex(coeffs, deg, roots);
    for (int i = 0; i < deg; i++) cprintf("r%d = %s\n", i + 1, fmc(roots[i]));
}

static void add_root(double *roots, int *nr, double r) {
    for (int i = 0; i < *nr; i++) if (fabs(roots[i] - r) < 1e-6 * (1 + fabs(r))) return;
    if (*nr < 64) roots[(*nr)++] = r;
}

void cmd_solve(char *rest) {
    double lo = -1000, hi = 1000; int has;
    if (!split_range(rest, &lo, &hi, &has)) return;
    char body[600]; build_equation(trim(rest), body, sizeof body);
    SavedVar sv; bind_var(&sv, "x", 1.0);
    if (!check_syntax(body, "x")) { unbind_var(&sv); return; }
    const int N = 100000; double step = (hi - lo) / N, roots[64]; int nr = 0;
    double py = eval_x(body, "x", lo), px = lo;
    for (int i = 1; i <= N; i++) {
        double x = lo + i * step, fy = eval_x(body, "x", x);
        if (isfinite(py) && isfinite(fy)) {
            if (py == 0) add_root(roots, &nr, px);
            else if (py * fy < 0) {
                double a = px, b = x, fa = py;
                for (int k = 0; k < 80; k++) {
                    double m = (a + b) / 2, fm_ = eval_x(body, "x", m);
                    if (fa * fm_ <= 0) b = m; else { a = m; fa = fm_; }
                }
                add_root(roots, &nr, (a + b) / 2);
            }
        }
        py = fy; px = x;
    }
    unbind_var(&sv);
    if (!nr) { cprintf("no real roots in [%s, %s]\n", fm(lo), fm(hi)); return; }
    qsort(roots, (size_t)nr, sizeof roots[0], cmpd);
    for (int i = 0; i < nr; i++) cprintf("x = %s\n", fm(fabs(roots[i]) < 1e-9 ? 0 : roots[i]));
}

/* Nonlinear system solver via multidimensional Newton-Raphson */
void cmd_nsolve(char *rest) {
    const char *vnames[4] = {"x", "y", "z", "w"};
    double guess[4] = {1.1, 0.9, 1.2, 0.8};
    char *at = strstr(rest, " at ");
    if (at) {
        *at = '\0';
        char *gt[4]; int ng = split_args(at + 4, gt, 4);
        for (int i = 0; i < ng && i < 4; i++) eval_report(gt[i], &guess[i]);
    }
    char eqs[4][300]; int n = 0;
    char *seg = rest;
    for (;;) {
        char *comma = strchr(seg, ',');
        if (comma) *comma = '\0';
        char *t = trim(seg);
        if (*t && n < 4) build_equation(t, eqs[n++], 300);
        if (!comma) break;
        seg = comma + 1;
    }
    if (n < 1) { out_error("usage: nsolve x^2+y^2=25, x-y=1 [at 3, 2]"); return; }
    SavedVar sv[4];
    for (int i = 0; i < n; i++) bind_var(&sv[i], vnames[i], guess[i]);

    double x[4]; memcpy(x, guess, sizeof x);
    int converged = 0;
    for (int it = 0; it < 100; it++) {
        double F[4], J[4][4];
        for (int i = 0; i < n; i++) set_var(vnames[i], x[i]);
        double norm = 0;
        for (int i = 0; i < n; i++) { evaluate(eqs[i], &F[i]); norm += F[i] * F[i]; }
        if (sqrt(norm) < 1e-11) { converged = 1; break; }
        double h = 1e-6;
        for (int j = 0; j < n; j++) {
            set_var(vnames[j], x[j] + h);
            for (int i = 0; i < n; i++) { double fp; evaluate(eqs[i], &fp); J[i][j] = (fp - F[i]) / h; }
            set_var(vnames[j], x[j]);
        }
        /* Solve J * dx = -F via Gaussian elimination */
        double A[4][5];
        for (int i = 0; i < n; i++) { for (int j = 0; j < n; j++) A[i][j] = J[i][j]; A[i][n] = -F[i]; }
        int sing = 0;
        for (int c = 0; c < n; c++) {
            int piv = c;
            for (int r = c + 1; r < n; r++) if (fabs(A[r][c]) > fabs(A[piv][c])) piv = r;
            if (fabs(A[piv][c]) < 1e-14) { sing = 1; break; }
            for (int j = c; j <= n; j++) { double t = A[c][j]; A[c][j] = A[piv][j]; A[piv][j] = t; }
            for (int r = 0; r < n; r++) if (r != c) {
                double f = A[r][c] / A[c][c];
                for (int j = c; j <= n; j++) A[r][j] -= f * A[c][j];
            }
        }
        if (sing) break;
        for (int i = 0; i < n; i++) x[i] += A[i][n] / A[i][i];
    }
    for (int i = 0; i < n; i++) unbind_var(&sv[i]);
    if (!converged) { out_error("nsolve did not converge (try specifying 'at x0, y0')"); return; }
    for (int i = 0; i < n; i++) cprintf("%s = %s\n", vnames[i], fm(fabs(x[i]) < 1e-10 ? 0 : x[i]));
}

/* Adaptive Simpson 1D */
static const char *g_body; static int g_fail;
static double G1(double x) { double y = eval_x(g_body, "x", x); if (!isfinite(y)) g_fail = 1; return y; }
static double simp(double fa, double fm_, double fb, double a, double b) { return (b - a) / 6.0 * (fa + 4 * fm_ + fb); }
static double asr(double a, double b, double eps, double w, double fa, double fm_, double fb, int d) {
    double m = (a + b) / 2, flm = G1((a + m) / 2), frm = G1((m + b) / 2);
    double L = simp(fa, flm, fm_, a, m), R = simp(fm_, frm, fb, m, b);
    if (d <= 0 || fabs(L + R - w) <= 15 * eps) return L + R + (L + R - w) / 15;
    return asr(a, m, eps/2, L, fa, flm, fm_, d-1) + asr(m, b, eps/2, R, fm_, frm, fb, d-1);
}

void cmd_integrate(char *rest) {
    double a, b; int has;
    if (!split_range(rest, &a, &b, &has) || !has) { out_error("usage: integrate EXPR from A to B"); return; }
    SavedVar sv; bind_var(&sv, "x", 1.0);
    if (!check_syntax(trim(rest), "x")) { unbind_var(&sv); return; }
    g_body = trim(rest); g_fail = 0;
    int sgn = 1; if (a > b) { double t = a; a = b; b = t; sgn = -1; }
    double tot = 0;
    for (int i = 0; i < 16; i++) {
        double x0 = a + (b - a) * i / 16, x1 = a + (b - a) * (i + 1) / 16, xm = (x0 + x1) / 2;
        double f0 = G1(x0), fmid = G1(xm), f1 = G1(x1);
        tot += asr(x0, x1, 1e-11, simp(f0, fmid, f1, x0, x1), f0, fmid, f1, 12);
    }
    unbind_var(&sv);
    if (g_fail || !isfinite(tot)) { out_error("integral undefined on interval"); return; }
    print_value(sgn * tot);
}

/* 2D Double Integral: integrate2 EXPR from x=A to B, y=C to D */
void cmd_integrate2(char *rest) {
    char *fr = strstr(rest, " from ");
    if (!fr) { out_error("usage: integrate2 x*y from x=0 to 1, y=0 to 2"); return; }
    *fr = '\0';
    char *body = trim(rest), *ranges = fr + 6;
    char *comma = strchr(ranges, ',');
    if (!comma) { out_error("specify both x and y ranges separated by ','"); return; }
    *comma = '\0';
    char *r1 = trim(ranges), *r2 = trim(comma + 1);
    if (strncmp(r1, "x=", 2) == 0) r1 += 2;
    if (strncmp(r2, "y=", 2) == 0) r2 += 2;
    char *t1 = strstr(r1, " to "), *t2 = strstr(r2, " to ");
    if (!t1 || !t2) { out_error("usage: integrate2 EXPR from x=A to B, y=C to D"); return; }
    *t1 = '\0'; *t2 = '\0';
    double ax, bx, ay, by;
    if (!eval_report(r1, &ax) || !eval_report(t1 + 4, &bx) ||
        !eval_report(r2, &ay) || !eval_report(t2 + 4, &by)) return;

    /* 2D Composite Simpson's Rule (64x64 grid) */
    SavedVar svx, svy; bind_var(&svx, "x", ax); bind_var(&svy, "y", ay);
    const int N = 64;
    double hx = (bx - ax) / N, hy = (by - ay) / N, sum = 0;
    for (int i = 0; i <= N; i++) {
        double wx = (i == 0 || i == N) ? 1 : (i % 2 ? 4 : 2);
        set_var("x", ax + i * hx);
        for (int j = 0; j <= N; j++) {
            double wy = (j == 0 || j == N) ? 1 : (j % 2 ? 4 : 2);
            set_var("y", ay + j * hy);
            double v; if (!evaluate(body, &v)) { unbind_var(&svy); unbind_var(&svx); out_error("error in integrand"); return; }
            sum += wx * wy * v;
        }
    }
    unbind_var(&svy); unbind_var(&svx);
    print_value(sum * hx * hy / 9.0);
}

void cmd_diff(char *rest) {
    char *at = strstr(rest, " at ");
    if (!at) { out_error("usage: diff EXPR at X"); return; }
    *at = '\0'; double x0; if (!eval_report(at + 4, &x0)) return;
    SavedVar sv; bind_var(&sv, "x", x0);
    double h = 1e-3 * fmax(1.0, fabs(x0));
    double f1 = eval_x(trim(rest), "x", x0 - 2*h), f2 = eval_x(trim(rest), "x", x0 - h);
    double f3 = eval_x(trim(rest), "x", x0 + h),   f4 = eval_x(trim(rest), "x", x0 + 2*h);
    unbind_var(&sv);
    double d = (f1 - 8*f2 + 8*f3 - f4) / (12 * h);
    print_value(fabs(d) < 1e-9 ? 0 : d);
}

void cmd_table(char *rest) {
    double step = NAN, lo, hi; int has;
    char *st = strstr(rest, " step ");
    if (st) { *st = '\0'; if (!eval_report(st + 6, &step)) return; }
    if (!split_range(rest, &lo, &hi, &has) || !has) { out_error("usage: table EXPR from A to B [step S]"); return; }
    if (isnan(step)) step = (hi - lo) / 10;
    SavedVar sv; bind_var(&sv, "x", lo);
    cprintf("%-14s %s\n", "x", "f(x)");
    for (double x = lo; x <= hi + step * 1e-9; x += step) {
        double y = eval_x(trim(rest), "x", x);
        cprintf("%-14s %s\n", fm(x), isnan(y) ? "undefined" : fm(y));
    }
    unbind_var(&sv);
}

void cmd_series(char *rest, int is_product) {
    double a, b; int has;
    if (!split_range(rest, &a, &b, &has) || !has) { out_error("usage: sigma|product EXPR from A to B"); return; }
    SavedVar sv; bind_var(&sv, "k", ceil(a));
    double acc = is_product ? 1 : 0;
    for (double k = ceil(a); k <= floor(b); k++) {
        double y = eval_x(trim(rest), "k", k);
        if (is_product) acc *= y; else acc += y;
    }
    unbind_var(&sv);
    print_value(acc);
}
void cmd_integrate3(char *rest) {
    char *end = rest + strlen(rest);
    while (end > rest && isspace((unsigned char)end[-1])) *--end = '\0';
    char *tok[9];
    for (int i = 8; i >= 0; i--) {
        while (end > rest && isspace((unsigned char)end[-1])) *--end = '\0';
        if (end == rest) { out_error("usage: integrate3 EXPR x a b y c d z e f"); return; }
        while (end > rest && !isspace((unsigned char)end[-1])) end--;
        tok[i] = end;
    }
    while (end > rest && isspace((unsigned char)end[-1])) *--end = '\0';
    char *body = trim(rest);
    if (!*body) { out_error("usage: integrate3 EXPR x a b y c d z e f"); return; }

    double a1, b1, a2, b2, a3, b3;
    if (!eval_report(tok[1], &a1) || !eval_report(tok[2], &b1) ||
        !eval_report(tok[4], &a2) || !eval_report(tok[5], &b2) ||
        !eval_report(tok[7], &a3) || !eval_report(tok[8], &b3)) return;

    static const double gx[8] = {
        -0.9602898564975363, -0.7966664774136267, -0.5255324099163290, -0.1834346424956498,
         0.1834346424956498,  0.5255324099163290,  0.7966664774136267,  0.9602898564975363
    };
    static const double gw[8] = {
        0.1012285362903763, 0.2223810344533745, 0.3137066458778873, 0.3626837833783620,
        0.3626837833783620, 0.3137066458778873, 0.2223810344533745, 0.1012285362903763
    };

    SavedVar s1, s2, s3;
    bind_var(&s1, tok[0], a1);
    bind_var(&s2, tok[3], a2);
    bind_var(&s3, tok[6], a3);

    double xm = 0.5 * (a1 + b1), xr = 0.5 * (b1 - a1);
    double ym = 0.5 * (a2 + b2), yr = 0.5 * (b2 - a2);
    double zm = 0.5 * (a3 + b3), zr = 0.5 * (b3 - a3);
    double sum = 0.0;

    for (int i = 0; i < 8; i++) {
        set_var(tok[0], xm + xr * gx[i]);
        for (int j = 0; j < 8; j++) {
            set_var(tok[3], ym + yr * gx[j]);
            for (int k = 0; k < 8; k++) {
                set_var(tok[6], zm + zr * gx[k]);
                double v = 0.0;
                if (!evaluate(body, &v)) {
                    unbind_var(&s3); unbind_var(&s2); unbind_var(&s1);
                    out_error(CS.errmsg);
                    return;
                }
                sum += gw[i] * gw[j] * gw[k] * v;
            }
        }
    }
    unbind_var(&s3); unbind_var(&s2); unbind_var(&s1);
    double res = sum * xr * yr * zr;
    CS.ans = c_real(res);
    cprintf("= %s\n", fm(res));
}