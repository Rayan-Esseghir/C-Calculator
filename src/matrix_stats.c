#include "calc.h"

#define MR 12
#define MC 14

static int read_matrix(char *rest, double M[MR][MC], int *rows, int *cols) {
    *rows = 0; *cols = -1;
    char *row = rest;
    for (;;) {
        char *comma = strchr(row, ',');
        if (comma) *comma = '\0';
        char *tok[MC + 1];
        int nt = split_args(row, tok, MC + 1);
        if (nt == 0 || nt > MC) { out_error("invalid matrix row"); return 0; }
        if (*cols < 0) *cols = nt;
        else if (nt != *cols) { out_error("matrix rows must have equal length"); return 0; }
        if (*rows >= MR) { out_error("matrix too large (max 12x12)"); return 0; }
        for (int j = 0; j < nt; j++) if (!eval_report(tok[j], &M[*rows][j])) return 0;
        (*rows)++;
        if (!comma) break;
        row = comma + 1;
    }
    return 1;
}

static void print_matrix(double M[MR][MC], int r, int c) {
    for (int i = 0; i < r; i++) {
        for (int j = 0; j < c; j++) cprintf("%12s", fm(fabs(M[i][j]) < 1e-12 ? 0 : M[i][j]));
        cprintf("\n");
    }
}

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
            for (int j = 0; j < n; j++) A[r][j] -= f * A[c][j];
            for (int j = 0; j < m; j++) B[r][j] -= f * B[c][j];
        }
    }
    return 1;
}

void cmd_linsolve(char *rest) {
    double M[MR][MC]; int r, c;
    if (!read_matrix(rest, M, &r, &c)) return;
    if (c != r + 1) { out_error("each row needs n coefficients + RHS"); return; }
    double A[MR][MR], B[MR][MR];
    for (int i = 0; i < r; i++) { for (int j = 0; j < r; j++) A[i][j] = M[i][j]; B[i][0] = M[i][r]; }
    if (!gj_solve(A, B, r, 1)) { out_error("singular system"); return; }
    for (int i = 0; i < r; i++) cprintf("x%d = %s\n", i + 1, fm(fabs(B[i][0]) < 1e-12 ? 0 : B[i][0]));
}

void cmd_inv(char *rest) {
    double M[MR][MC]; int r, c;
    if (!read_matrix(rest, M, &r, &c)) return;
    if (r != c) { out_error("matrix must be square"); return; }
    double A[MR][MR], B[MR][MR];
    for (int i = 0; i < r; i++) for (int j = 0; j < r; j++) { A[i][j] = M[i][j]; B[i][j] = (i == j); }
    if (!gj_solve(A, B, r, r)) { out_error("matrix is singular"); return; }
    double out[MR][MC]; for (int i = 0; i < r; i++) for (int j = 0; j < r; j++) out[i][j] = B[i][j];
    print_matrix(out, r, r);
}

void cmd_det(char *rest) {
    double M[MR][MC]; int r, c;
    if (!read_matrix(rest, M, &r, &c)) return;
    if (r != c) { out_error("matrix must be square"); return; }
    double d = 1;
    for (int col = 0; col < r; col++) {
        int piv = col;
        for (int row = col + 1; row < r; row++) if (fabs(M[row][col]) > fabs(M[piv][col])) piv = row;
        if (M[piv][col] == 0) { d = 0; break; }
        if (piv != col) { for (int j = 0; j < r; j++) { double t = M[col][j]; M[col][j] = M[piv][j]; M[piv][j] = t; } d = -d; }
        d *= M[col][col];
        for (int row = col + 1; row < r; row++) {
            double f = M[row][col] / M[col][col];
            for (int j = col; j < r; j++) M[row][j] -= f * M[col][j];
        }
    }
    print_value(fabs(d) < 1e-12 ? 0 : d);
}

void cmd_matmul(char *rest) {
    char *sep = strchr(rest, '|');
    if (!sep) { out_error("usage: matmul 1 2, 3 4 | 5 6, 7 8"); return; }
    *sep = '\0';
    double A[MR][MC], B[MR][MC], C[MR][MC] = {{0}};
    int ra, ca, rb, cb;
    if (!read_matrix(rest, A, &ra, &ca) || !read_matrix(sep + 1, B, &rb, &cb)) return;
    if (ca != rb) { out_error("incompatible matrix dimensions for multiplication"); return; }
    for (int i = 0; i < ra; i++)
        for (int j = 0; j < cb; j++)
            for (int k = 0; k < ca; k++) C[i][j] += A[i][k] * B[k][j];
    print_matrix(C, ra, cb);
}

void cmd_transpose(char *rest) {
    double A[MR][MC], T[MR][MC]; int r, c;
    if (!read_matrix(rest, A, &r, &c)) return;
    for (int i = 0; i < r; i++) for (int j = 0; j < c; j++) T[j][i] = A[i][j];
    print_matrix(T, c, r);
}

/* Eigenvalues via Jacobi (symmetric) or QR iteration (general real matrices) */
void cmd_eigen(char *rest) {
    double A[MR][MC]; int n, c;
    if (!read_matrix(rest, A, &n, &c)) return;
    if (n != c) { out_error("eigen requires a square matrix"); return; }

    int sym = 1;
    for (int i = 0; i < n; i++)
        for (int j = i + 1; j < n; j++)
            if (fabs(A[i][j] - A[j][i]) > 1e-10) sym = 0;

    if (sym) {
        double V[MR][MR] = {{0}};
        for (int i = 0; i < n; i++) V[i][i] = 1.0;
        for (int it = 0; it < 500; it++) {
            int p = 0, q = 1; double mx = 0;
            for (int i = 0; i < n; i++)
                for (int j = i + 1; j < n; j++)
                    if (fabs(A[i][j]) > mx) { mx = fabs(A[i][j]); p = i; q = j; }
            if (mx < 1e-13) break;
            double th = 0.5 * atan2(2.0 * A[p][q], A[q][q] - A[p][p]);
            double cs = cos(th), sn = sin(th);
            for (int i = 0; i < n; i++) {
                if (i != p && i != q) {
                    double aip = A[i][p], aiq = A[i][q];
                    A[i][p] = A[p][i] = cs * aip - sn * aiq;
                    A[i][q] = A[q][i] = sn * aip + cs * aiq;
                }
            }
            double app = A[p][p], aqq = A[q][q], apq = A[p][q];
            A[p][p] = cs*cs*app - 2*sn*cs*apq + sn*sn*aqq;
            A[q][q] = sn*sn*app + 2*sn*cs*apq + cs*cs*aqq;
            A[p][q] = A[q][p] = 0;
            for (int i = 0; i < n; i++) {
                double vip = V[i][p], viq = V[i][q];
                V[i][p] = cs * vip - sn * viq;
                V[i][q] = sn * vip + cs * viq;
            }
        }
        for (int i = 0; i < n; i++) {
            cprintf("lambda%d = %s   v = [", i + 1, fm(A[i][i]));
            for (int j = 0; j < n; j++) cprintf("%s%s", j ? ", " : "", fm(V[j][i]));
            cprintf("]\n");
        }
        return;
    }

    /* General matrix: QR iteration (Gram-Schmidt) + 2x2 complex blocks */
    double H[MR][MR];
    for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) H[i][j] = A[i][j];
    for (int it = 0; it < 400; it++) {
        double Q[MR][MR] = {{0}}, R[MR][MR] = {{0}};
        for (int j = 0; j < n; j++) {
            double v[MR]; for (int i = 0; i < n; i++) v[i] = H[i][j];
            for (int k = 0; k < j; k++) {
                double dot = 0; for (int i = 0; i < n; i++) dot += Q[i][k] * v[i];
                R[k][j] = dot; for (int i = 0; i < n; i++) v[i] -= dot * Q[i][k];
            }
            double norm = 0; for (int i = 0; i < n; i++) norm += v[i] * v[i];
            norm = sqrt(norm); R[j][j] = norm;
            if (norm > 1e-14) for (int i = 0; i < n; i++) Q[i][j] = v[i] / norm;
        }
        double N[MR][MR] = {{0}};
        for (int i = 0; i < n; i++)
            for (int j = 0; j < n; j++)
                for (int k = 0; k < n; k++) N[i][j] += R[i][k] * Q[k][j];
        memcpy(H, N, sizeof H);
    }
    int idx = 1;
    for (int i = 0; i < n; i++) {
        if (i + 1 < n && fabs(H[i + 1][i]) > 1e-6) {
            double trv = H[i][i] + H[i + 1][i + 1];
            double dtv = H[i][i] * H[i + 1][i + 1] - H[i][i + 1] * H[i + 1][i];
            double disc = trv * trv - 4 * dtv;
            if (disc < 0) {
                CVal r1 = c_make(trv / 2.0, sqrt(-disc) / 2.0);
                CVal r2 = c_make(trv / 2.0, -sqrt(-disc) / 2.0);
                cprintf("lambda%d = %s\nlambda%d = %s\n", idx, fmc(r1), idx + 1, fmc(r2));
            } else {
                cprintf("lambda%d = %s\nlambda%d = %s\n", idx, fm((trv + sqrt(disc))/2), idx + 1, fm((trv - sqrt(disc))/2));
            }
            idx += 2; i++;
        } else {
            cprintf("lambda%d = %s\n", idx++, fm(H[i][i]));
        }
    }
}

/* ---- Statistics, Linear Regression, Correlation & t-test ---- */
void cmd_stats(char *rest) {
    char *tok[1000]; int n = split_args(rest, tok, 1000);
    if (n < 1) { out_error("usage: stats 4 8 15 16 23 42"); return; }
    double *v = malloc((size_t)n * sizeof *v);
    for (int i = 0; i < n; i++) if (!eval_report(tok[i], &v[i])) { free(v); return; }
    int run; double mo = arr_mode(v, n, &run);
    cprintf("count     %d\nsum       %s\nmean      %s\nmedian    %s\n", n, fm(arr_sum(v,n)), fm(arr_mean(v,n)), fm(arr_median(v,n)));
    if (run > 1) cprintf("mode      %s (x%d)\n", fm(mo), run); else cputs("mode      none");
    cprintf("min       %s\nmax       %s\n", fm(arr_min(v,n)), fm(arr_max(v,n)));
    if (n > 1) cprintf("std dev   %s (sample)\n", fm(sqrt(arr_var(v,n,1))));
    cprintf("pop stdev %s\nrms       %s\n", fm(sqrt(arr_var(v,n,0))), fm(arr_rms(v,n)));
    free(v);
}

static int read_xy_pairs(char *rest, double *xs, double *ys, int maxn) {
    int n = 0;
    char *seg = rest;
    for (;;) {
        char *comma = strchr(seg, ',');
        if (comma) *comma = '\0';
        char *tok[4]; int nt = split_args(seg, tok, 4);
        if (nt != 2 || n >= maxn) { out_error("expected pairs: x1 y1, x2 y2, ..."); return -1; }
        if (!eval_report(tok[0], &xs[n]) || !eval_report(tok[1], &ys[n])) return -1;
        n++;
        if (!comma) break;
        seg = comma + 1;
    }
    return n;
}

/* Regularized incomplete beta via Lentz continued fraction for Student-t p-value */
static double betacf(double a, double b, double x) {
    double qab = a + b, qap = a + 1, qam = a - 1, c = 1, d = 1 - qab * x / qap;
    if (fabs(d) < 1e-30) d = 1e-30;
    d = 1 / d; double h = d;
    for (int m = 1; m <= 200; m++) {
        int m2 = 2 * m;
        double aa = m * (b - m) * x / ((qam + m2) * (a + m2));
        d = 1 + aa * d; if (fabs(d) < 1e-30) d = 1e-30;
        c = 1 + aa / c; if (fabs(c) < 1e-30) c = 1e-30;
        d = 1 / d; h *= d * c;
        aa = -(a + m) * (qab + m) * x / ((a + m2) * (qap + m2));
        d = 1 + aa * d; if (fabs(d) < 1e-30) d = 1e-30;
        c = 1 + aa / c; if (fabs(c) < 1e-30) c = 1e-30;
        d = 1 / d; double del = d * c; h *= del;
        if (fabs(del - 1.0) < 1e-12) break;
    }
    return h;
}
static double betai(double a, double b, double x) {
    if (x <= 0) return 0;
    if (x >= 1) return 1;
    double bt = exp(lgamma(a + b) - lgamma(a) - lgamma(b) + a * log(x) + b * log(1 - x));
    if (x < (a + 1) / (a + b + 2)) return bt * betacf(a, b, x) / a;
    return 1.0 - bt * betacf(b, a, 1 - x) / b;
}
static double t_pvalue_2tail(double t, double df) {
    if (df <= 0) return NAN;
    return betai(df / 2.0, 0.5, df / (df + t * t));
}

void cmd_fit(char *rest) {
    double xs[512], ys[512];
    int n = read_xy_pairs(rest, xs, ys, 512);
    if (n < 2) { if (n >= 0) out_error("fit needs at least 2 (x,y) pairs"); return; }
    double mx = arr_mean(xs, n), my = arr_mean(ys, n);
    double sxx = 0, syy = 0, sxy = 0;
    for (int i = 0; i < n; i++) {
        double dx = xs[i] - mx, dy = ys[i] - my;
        sxx += dx * dx; syy += dy * dy; sxy += dx * dy;
    }
    if (sxx == 0) { out_error("x values have zero variance"); return; }
    double m = sxy / sxx, b = my - m * mx;
    double r = (syy > 0) ? sxy / sqrt(sxx * syy) : 1.0;
    cprintf("y = %s*x %c %s\n", fm(m), b < 0 ? '-' : '+', fm(fabs(b)));
    cprintf("slope (m)     = %s\nintercept (b) = %s\nr             = %s\nR^2           = %s\n",
            fm(m), fm(b), fm(r), fm(r * r));
}

void cmd_corr(char *rest) {
    double xs[512], ys[512];
    int n = read_xy_pairs(rest, xs, ys, 512);
    if (n < 3) { if (n >= 0) out_error("corr needs at least 3 (x,y) pairs"); return; }
    double mx = arr_mean(xs, n), my = arr_mean(ys, n), sxx = 0, syy = 0, sxy = 0;
    for (int i = 0; i < n; i++) {
        double dx = xs[i] - mx, dy = ys[i] - my;
        sxx += dx * dx; syy += dy * dy; sxy += dx * dy;
    }
    if (sxx == 0 || syy == 0) { out_error("zero variance"); return; }
    double r = sxy / sqrt(sxx * syy);
    double t = (fabs(r) >= 1.0) ? INFINITY : r * sqrt((n - 2.0) / (1.0 - r * r));
    cprintf("r   = %s\nR^2       = %s\nt-stat    = %s (df=%d)\np-value   = %s\n",
            fm(r), fm(r * r), fm(t), n - 2, fm(isinf(t) ? 0.0 : t_pvalue_2tail(t, n - 2)));
}

void cmd_ttest(char *rest) {
    char *bar = strchr(rest, '|');
    if (!bar) { out_error("usage: ttest x1 x2 x3 | y1 y2 y3   OR   ttest x1 x2 x3 | mu0"); return; }
    *bar = '\0';
    char *t1[512], *t2[512];
    int n1 = split_args(rest, t1, 512), n2 = split_args(bar + 1, t2, 512);
    if (n1 < 2 || n2 < 1) { out_error("need at least 2 values in sample 1"); return; }
    double a[512], b[512];
    for (int i = 0; i < n1; i++) if (!eval_report(t1[i], &a[i])) return;
    for (int i = 0; i < n2; i++) if (!eval_report(t2[i], &b[i])) return;
    double m1 = arr_mean(a, n1), v1 = arr_var(a, n1, 1);
    if (n2 == 1) {
        double se = sqrt(v1 / n1), t = (m1 - b[0]) / se, df = n1 - 1;
        cprintf("One-sample t-test (mu0 = %s)\nmean = %s, t = %s, df = %s, p-value (2-tail) = %s\n",
                fm(b[0]), fm(m1), fm(t), fm(df), fm(t_pvalue_2tail(t, df)));
    } else {
        double m2 = arr_mean(b, n2), v2 = arr_var(b, n2, 1);
        double se2 = v1 / n1 + v2 / n2, t = (m1 - m2) / sqrt(se2);
        double df = (se2 * se2) / ((v1/n1)*(v1/n1)/(n1-1) + (v2/n2)*(v2/n2)/(n2-1));
        cprintf("Welch two-sample t-test\nmean1 = %s, mean2 = %s\nt = %s, df = %s, p-value (2-tail) = %s\n",
                fm(m1), fm(m2), fm(t), fm(df), fm(t_pvalue_2tail(t, df)));
    }
}
