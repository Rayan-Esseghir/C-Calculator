#include "calc.h"
#include <assert.h>

static int passed = 0, failed = 0;

static void expect_contains(const char *name, const char *input, const char *substr) {
    char line[MAXLINE];
    snprintf(line, sizeof(line), "%s", input);
    calc_capture_start();
    run_line(line);
    char *out = calc_capture_stop();
    if (strstr(out, substr)) {
        passed++;
    } else {
        failed++;
        fprintf(stderr, "[FAIL] %s\n  input:  %s\n  expect: %s\n  got:    %s\n", name, input, substr, out);
    }
    free(out);
}

int main(void) {
    calc_init();
    CS.oneshot = 1;

    /* 1. Arithmetic & Precedence */
    expect_contains("precedence",    "2 + 3 * 4^2", "50");
    expect_contains("implicit_mul",  "2(3+4)", "14");
    expect_contains("hex_bin",       "0xFF + 0b1010", "265");

    /* 2. Complex Numbers */
    expect_contains("complex_mul",   "(3+4i)*(1-2i)", "11 - 2i");
    expect_contains("complex_euler", "exp(i*pi) + 1", "0");
    expect_contains("complex_sqrt",  "sqrt(-16)", "4i");
    expect_contains("complex_roots", "roots 1 0 1", "i");

    /* 3. BigInt & Exact Rationals */
    expect_contains("bigint_fact",   "50!", "30414093201713378043612608166064768844377641568960512000000000000");
    expect_contains("bigint_pow",    "big 2^100", "1267650600228229401496703205376");
    expect_contains("rat_exact",     "rat 1/3 + 1/6 + 1/7", "9/14");

    /* 4. Symbolic Algebra */
    expect_contains("symdiff",       "symdiff sin(x^2)", "cos(x^2)*2*x");
    expect_contains("expand",        "expand (x+1)^2", "x*x");
    expect_contains("simplify",      "simplify (x + 0) * 1", "x");

    /* 5. Equations & Calculus */
    expect_contains("quad",          "quad 1 -5 6", "x2 = 3");
    expect_contains("solve",         "solve x^2 = 2 from 0 to 2", "1.414213562");
    expect_contains("nsolve",        "nsolve x^2+y^2=25, x-y=1 at 3 2", "x = 4");
    expect_contains("integrate1d",   "integrate sin(x) from 0 to pi", "2");
    expect_contains("integrate2d",   "integrate2 x*y x 0 1 y 0 2", "1");
    expect_contains("integrate3d",   "integrate3 x+y+z x 0 1 y 0 1 z 0 1", "1.5");
    expect_contains("diff",          "diff x^3 at 2", "12");

    /* 6. Linear Algebra */
    expect_contains("det",           "det 1 2, 3 4", "-2");
    expect_contains("matmul",        "matmul 1 2, 3 4 | 5 6, 7 8", "19");
    expect_contains("eigen",         "eigen 4 2, 1 3", "5");
    expect_contains("linsolve",      "linsolve 2 1 5, 1 -1 1", "x1 = 2");

    /* 7. Statistics & Regression */
    expect_contains("stats",         "stats 2 4 4 4 5 5 7 9", "mean      5");
    expect_contains("fit",           "fit 1 2, 2 4, 3 6, 4 8", "2*x");
    expect_contains("corr",          "corr 1 2, 2 4, 3 6", "r   = 1");
    expect_contains("ttest",         "ttest 10 11 12 11 10 | 10.8", "df = 4");

    /* 8. Dimensional Units & Dates */
    expect_contains("unit_inline",   "5 km + 300 m in m", "5300 m");
    expect_contains("unit_temp",     "100 C in F", "212 F");
    expect_contains("date_diff",     "date 2026-12-31 - 2026-01-01", "364");
    expect_contains("date_add",      "date 2026-01-01 + 31 days", "2026-02-01");

    /* 9. Scripting & User Functions */
    expect_contains("ufunc",         "f(x) = x^2 + 1; f(5)", "26");
    expect_contains("for_loop",      "s = 0; for k=1 to 5 { s += k }; print s", "15");

    /* 10. Arabic Numerals & Keywords */
    expect_contains("arabic_digits", "٢ + ٣ × ٤", "14");
    expect_contains("arabic_fn",     "جذر(١٤٤)", "12");

    /* 11. SVG & PNG Plot Export */
    expect_contains("plot_svg",      "plot sin(x),cos(x) from -pi to pi save /tmp/test_plot.svg", "saved plot");
    expect_contains("plot_png",      "plot sin(x) from -pi to pi save /tmp/test_plot.png", "saved plot");

    printf("calc-pro test suite: %d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}