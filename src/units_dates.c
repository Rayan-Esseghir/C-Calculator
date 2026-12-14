#include "calc.h"

/* Dimensional exponents: [L(m), M(kg), T(s), Data(byte), Angle(rad)] */
typedef struct { const char *name; int d[5]; double f; int is_temp; } UnitDef;

static const UnitDef units[] = {
    {"m",   {1,0,0,0,0}, 1.0, 0},       {"km",  {1,0,0,0,0}, 1000.0, 0},
    {"cm",  {1,0,0,0,0}, 0.01, 0},      {"mm",  {1,0,0,0,0}, 0.001, 0},
    {"mi",  {1,0,0,0,0}, 1609.344, 0},  {"yd",  {1,0,0,0,0}, 0.9144, 0},
    {"ft",  {1,0,0,0,0}, 0.3048, 0},    {"in",  {1,0,0,0,0}, 0.0254, 0},
    {"kg",  {0,1,0,0,0}, 1.0, 0},       {"g",   {0,1,0,0,0}, 1e-3, 0},
    {"mg",  {0,1,0,0,0}, 1e-6, 0},      {"lb",  {0,1,0,0,0}, 0.45359237, 0},
    {"oz",  {0,1,0,0,0}, 0.028349523,0},{"t",   {0,1,0,0,0}, 1000.0, 0},
    {"s",   {0,0,1,0,0}, 1.0, 0},       {"ms",  {0,0,1,0,0}, 1e-3, 0},
    {"min", {0,0,1,0,0}, 60.0, 0},      {"h",   {0,0,1,0,0}, 3600.0, 0},
    {"day", {0,0,1,0,0}, 86400.0, 0},   {"week",{0,0,1,0,0}, 604800.0, 0},
    {"mps", {1,0,-1,0,0},1.0, 0},       {"kph", {1,0,-1,0,0},1000.0/3600, 0},
    {"mph", {1,0,-1,0,0},0.44704, 0},   {"kn",  {1,0,-1,0,0},1852.0/3600, 0},
    {"m2",  {2,0,0,0,0}, 1.0, 0},       {"km2", {2,0,0,0,0}, 1e6, 0},
    {"ha",  {2,0,0,0,0}, 1e4, 0},       {"l",   {3,0,0,0,0}, 1e-3, 0},
    {"ml",  {3,0,0,0,0}, 1e-6, 0},      {"gal", {3,0,0,0,0}, 3.785411784e-3, 0},
    {"j",   {2,1,-2,0,0},1.0, 0},       {"kj",  {2,1,-2,0,0},1000.0, 0},
    {"kwh", {2,1,-2,0,0},3.6e6, 0},     {"w",   {2,1,-3,0,0},1.0, 0},
    {"kw",  {2,1,-3,0,0},1000.0, 0},    {"hp",  {2,1,-3,0,0},745.69987, 0},
    {"byte",{0,0,0,1,0}, 1.0, 0},       {"kb",  {0,0,0,1,0}, 1e3, 0},
    {"mb",  {0,0,0,1,0}, 1e6, 0},       {"gb",  {0,0,0,1,0}, 1e9, 0},
    {"rad", {0,0,0,0,1}, 1.0, 0},       {"deg", {0,0,0,0,1}, PI/180.0, 0},
    {"c",   {0,0,0,0,0}, 1.0, 1},       {"f",   {0,0,0,0,0}, 1.0, 2},
    {"k",   {0,0,0,0,0}, 1.0, 3},
};
#define NUNITS (sizeof units / sizeof units[0])

static const UnitDef *find_unit(const char *n) {
    char low[32]; size_t i;
    for (i = 0; i < 31 && n[i]; i++) low[i] = (char)tolower((unsigned char)n[i]);
    low[i] = '\0';
    for (size_t k = 0; k < NUNITS; k++) if (!strcmp(units[k].name, low)) return &units[k];
    return NULL;
}

static int same_dim(const int a[5], const int b[5]) {
    for (int i = 0; i < 5; i++) if (a[i] != b[i]) return 0;
    return 1;
}

void cmd_units(void) {
    cputs("length : m km cm mm mi yd ft in");
    cputs("mass   : kg g mg lb oz t");
    cputs("time   : s ms min h day week");
    cputs("speed  : mps kph mph kn");
    cputs("area/v : m2 km2 ha l ml gal");
    cputs("energy : j kj kwh w kw hp");
    cputs("data   : byte kb mb gb   | angle: rad deg   | temp: c f k");
}

void cmd_convert(char *rest) {
    char *tok[8]; int n = split_args(rest, tok, 8);
    if (n < 3) { out_error("usage: convert 5 km to mi"); return; }
    const char *u2 = tok[n - 1];
    const char *u1 = (!strcmp(tok[n - 2], "to") && n >= 4) ? tok[n - 3] : tok[n - 2];
    double v; if (!eval_report(tok[0], &v)) return;
    const UnitDef *a = find_unit(u1), *b = find_unit(u2);
    if (!a || !b) { out_error("unknown unit (type 'units')"); return; }
    if (a->is_temp && b->is_temp) {
        double c = a->is_temp == 1 ? v : a->is_temp == 2 ? (v - 32) * 5.0 / 9.0 : v - 273.15;
        double r = b->is_temp == 1 ? c : b->is_temp == 2 ? c * 9.0 / 5.0 + 32 : c + 273.15;
        cprintf("= %s %s\n", fm(r), b->name); return;
    }
    if (!same_dim(a->d, b->d)) { out_error("incompatible unit dimensions"); return; }
    cprintf("= %s %s\n", fm(v * a->f / b->f), b->name);
}

/* ---- Dimensional Inline Unit Arithmetic (e.g., 5 km + 3 mi, 60 mph * 2 h) ---- */
typedef struct { double val; int d[5]; const UnitDef *pref; } Qty;
static const char *up; static int ufail, uhas;
static void uskip(void) { while (isspace((unsigned char)*up)) up++; }

static Qty u_atom(void) {
    uskip(); Qty q = {0, {0}, NULL};
    char *e; double v = strtod(up, &e);
    if (e == up) { ufail = 1; return q; }
    up = e; q.val = v; uskip();
    if (isalpha((unsigned char)*up)) {
        char id[16]; int k = 0;
        while (isalnum((unsigned char)*up) && k < 15) id[k++] = *up++;
        id[k] = '\0';
        const UnitDef *u = find_unit(id);
        if (!u || u->is_temp) { ufail = 1; return q; }
        uhas = 1; q.val *= u->f;
        memcpy(q.d, u->d, sizeof q.d);
        q.pref = u;
    }
    return q;
}

static Qty u_term(void) {
    Qty a = u_atom();
    for (;;) {
        uskip(); if (ufail) return a;
        if (*up == '*' || *up == '/') {
            char op = *up++; Qty b = u_atom();
            if (op == '*') {
                a.val *= b.val;
                for (int i = 0; i < 5; i++) a.d[i] += b.d[i];
                a.pref = NULL;
            } else {
                if (b.val == 0) { ufail = 1; return a; }
                a.val /= b.val;
                for (int i = 0; i < 5; i++) a.d[i] -= b.d[i];
                a.pref = NULL;
            }
        } else return a;
    }
}

static Qty u_expr(void) {
    Qty a = u_term();
    for (;;) {
        uskip(); if (ufail) return a;
        if (*up == '+' || *up == '-') {
            char op = *up++; Qty b = u_term();
            if (!same_dim(a.d, b.d)) { ufail = 1; return a; }
            a.val = (op == '+') ? a.val + b.val : a.val - b.val;
        } else return a;
    }
}

enum { U_LEN, U_MASS, U_TIME, U_VOL, U_AREA, U_SPEED, U_ENERGY, U_PRESS, U_POWER, U_DATA, U_ANGLE, U_TEMP };
typedef struct { const char *name; int cat; double f; } InlineUnitDef;
static const InlineUnitDef inline_udefs[] = {
    {"m",U_LEN,1},{"km",U_LEN,1000},{"cm",U_LEN,0.01},{"mm",U_LEN,0.001},{"um",U_LEN,1e-6},{"nm",U_LEN,1e-9},
    {"mi",U_LEN,1609.344},{"yd",U_LEN,0.9144},{"ft",U_LEN,0.3048},{"in",U_LEN,0.0254},{"nmi",U_LEN,1852},
    {"ly",U_LEN,9.4607304725808e15},{"au",U_LEN,1.495978707e11},
    {"kg",U_MASS,1},{"g",U_MASS,1e-3},{"mg",U_MASS,1e-6},{"ug",U_MASS,1e-9},{"lb",U_MASS,0.45359237},
    {"oz",U_MASS,0.028349523125},{"t",U_MASS,1000},{"st",U_MASS,6.35029318},
    {"s",U_TIME,1},{"ms",U_TIME,1e-3},{"us",U_TIME,1e-6},{"ns",U_TIME,1e-9},{"min",U_TIME,60},{"h",U_TIME,3600},
    {"day",U_TIME,86400},{"week",U_TIME,604800},{"month",U_TIME,2629800},{"year",U_TIME,31557600},
    {"l",U_VOL,1},{"ml",U_VOL,1e-3},{"m3",U_VOL,1000},{"cm3",U_VOL,1e-3},{"gal",U_VOL,3.785411784},{"qt",U_VOL,0.946352946},
    {"pt",U_VOL,0.473176473},{"cup",U_VOL,0.2365882365},{"floz",U_VOL,0.0295735295625},
    {"tbsp",U_VOL,0.01478676478125},{"tsp",U_VOL,0.00492892159375},
    {"m2",U_AREA,1},{"km2",U_AREA,1e6},{"cm2",U_AREA,1e-4},{"ha",U_AREA,1e4},{"acre",U_AREA,4046.8564224},
    {"ft2",U_AREA,0.09290304},{"in2",U_AREA,0.00064516},{"mi2",U_AREA,2589988.110336},
    {"mps",U_SPEED,1},{"kph",U_SPEED,1000.0/3600.0},{"mph",U_SPEED,0.44704},{"kn",U_SPEED,1852.0/3600.0},{"fps",U_SPEED,0.3048},
    {"j",U_ENERGY,1},{"kj",U_ENERGY,1000},{"cal",U_ENERGY,4.184},{"kcal",U_ENERGY,4184},{"wh",U_ENERGY,3600},
    {"kwh",U_ENERGY,3.6e6},{"ev",U_ENERGY,1.602176634e-19},{"btu",U_ENERGY,1055.05585262},
    {"pa",U_PRESS,1},{"kpa",U_PRESS,1000},{"bar",U_PRESS,1e5},{"atm",U_PRESS,101325},{"psi",U_PRESS,6894.757293168},
    {"mmhg",U_PRESS,133.322387415},{"torr",U_PRESS,101325.0/760.0},
    {"w",U_POWER,1},{"kw",U_POWER,1000},{"hp",U_POWER,745.69987158227},
    {"bit",U_DATA,0.125},{"byte",U_DATA,1},{"kb",U_DATA,1e3},{"mb",U_DATA,1e6},{"gb",U_DATA,1e9},{"tb",U_DATA,1e12},
    {"kib",U_DATA,1024},{"mib",U_DATA,1048576},{"gib",U_DATA,1073741824.0},{"tib",U_DATA,1099511627776.0},
    {"rad",U_ANGLE,1},{"deg",U_ANGLE,PI/180.0},{"grad",U_ANGLE,PI/200.0},{"turn",U_ANGLE,2.0*PI},
    {"c",U_TEMP,0},{"f",U_TEMP,0},{"k",U_TEMP,0}
};

static const InlineUnitDef *lookup_udef(const char *raw) {
    char lc[32];
    size_t n = strlen(raw);
    if (n == 0 || n >= sizeof(lc)) return NULL;
    for (size_t i = 0; i < n; i++) lc[i] = (char)tolower((unsigned char)raw[i]);
    lc[n] = '\0';
    for (size_t i = 0; i < sizeof(inline_udefs) / sizeof(inline_udefs[0]); i++) {
        if (!strcmp(inline_udefs[i].name, lc)) return &inline_udefs[i];
    }
    return NULL;
}

int try_unit_expr(const char *expr_str, char *out_str, size_t out_sz) {
    (void)u_expr;
    if (!expr_str || !out_str || out_sz == 0) return 0;
    char buf[1024];
    snprintf(buf, sizeof(buf), "%s", expr_str);

    char *sep = NULL;
    int sep_len = 0, depth = 0;
    for (char *p = buf; *p; p++) {
        if (*p == '(') depth++;
        else if (*p == ')' && depth > 0) depth--;
        else if (depth == 0) {
            if (!strncmp(p, " in ", 4) || !strncmp(p, " to ", 4)) {
                sep = p;
                sep_len = 4;
            }
        }
    }
    if (!sep) return 0;

    *sep = '\0';
    char *lhs = trim(buf);
    char *rhs = trim(sep + sep_len);
    if (!*lhs || !*rhs) return 0;

    const InlineUnitDef *target_u = lookup_udef(rhs);
    if (!target_u) return 0;

    double total_base = 0.0;
    int nterms = 0;
    char *p = lhs;

    while (*p) {
        while (isspace((unsigned char)*p)) p++;
        if (!*p) break;

        double sign = 1.0;
        if (*p == '+') { p++; while (isspace((unsigned char)*p)) p++; }
        else if (*p == '-') { sign = -1.0; p++; while (isspace((unsigned char)*p)) p++; }

        char *tstart = p;
        int d = 0;
        char prev_nonspace = 0;
        char prev_prev = 0;
        while (*p) {
            if (*p == '(') d++;
            else if (*p == ')' && d > 0) d--;
            else if (d == 0 && (*p == '+' || *p == '-') && prev_nonspace != 0) {
                int is_sci = ((prev_nonspace == 'e' || prev_nonspace == 'E') && isdigit((unsigned char)prev_prev));
                int after_op = strchr("(+-*/^%", prev_nonspace) != NULL;
                if (!is_sci && !after_op) break;
            }
            if (!isspace((unsigned char)*p)) {
                prev_prev = prev_nonspace;
                prev_nonspace = *p;
            }
            p++;
        }

        char term[512];
        size_t tlen = (size_t)(p - tstart);
        if (tlen == 0 || tlen >= sizeof(term)) return 0;
        memcpy(term, tstart, tlen);
        term[tlen] = '\0';
        char *t = trim(term);
        size_t len = strlen(t);
        if (len == 0) return 0;

        size_t ustart = len;
        while (ustart > 0 && isalnum((unsigned char)t[ustart - 1])) ustart--;
        while (ustart < len && isdigit((unsigned char)t[ustart])) ustart++;
        if (ustart == len || ustart == 0) return 0;

        const char *ustr = t + ustart;
        const InlineUnitDef *u = lookup_udef(ustr);
        if (!u || u->cat != target_u->cat) return 0;

        t[ustart] = '\0';
        char *num_str = trim(t);
        if (!*num_str) return 0;

        int saved_err = CS.err;
        CS.err = 0;
        double val = 0.0;
        int ok = evaluate(num_str, &val);
        CS.err = saved_err;
        if (!ok || !isfinite(val)) return 0;

        if (u->cat == U_TEMP) {
            if (nterms > 0 || sign < 0.0) return 0;
            double c = !strcmp(u->name, "c") ? val
                     : !strcmp(u->name, "f") ? (val - 32.0) * 5.0 / 9.0
                     : val - 273.15;
            total_base = !strcmp(target_u->name, "c") ? c
                       : !strcmp(target_u->name, "f") ? c * 9.0 / 5.0 + 32.0
                       : c + 273.15;
        } else {
            total_base += sign * val * u->f;
        }
        nterms++;
    }

    if (nterms == 0) return 0;
    double res = (target_u->cat == U_TEMP) ? total_base : (total_base / target_u->f);
    CS.ans = c_real(res);
    snprintf(out_str, out_sz, "= %s %s", fm(res), rhs);
    return 1;
}

/* ---- Exact Gregorian Date Calculator (Howard Hinnant algorithm) ---- */
static long days_from_civil(int y, int m, int d) {
    y -= (m <= 2);
    long era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + (unsigned)d - 1;
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (long)doe - 719468;
}

static void civil_from_days(long z, int *y, int *m, int *d) {
    z += 719468;
    long era = (z >= 0 ? z : z - 146096) / 146097;
    unsigned doe = (unsigned)(z - era * 146097);
    unsigned yoe = (doe - doe/1460 + doe/36524 - doe/146096) / 365;
    *y = (int)yoe + (int)era * 400;
    unsigned doy = doe - (365 * yoe + yoe/4 - yoe/100);
    unsigned mp = (5 * doy + 2) / 153;
    *d = (int)(doy - (153 * mp + 2) / 5 + 1);
    *m = (int)(mp + (mp < 10 ? 3 : -9));
    *y += (*m <= 2);
}

static const char *weekday_name(long days) {
    static const char *wd_en[] = {"Thu","Fri","Sat","Sun","Mon","Tue","Wed"};
    static const char *wd_ar[] = {"Ø§Ù„Ø®Ù…ÙŠØ³","Ø§Ù„Ø¬Ù…Ø¹Ø©","Ø§Ù„Ø³Ø¨Øª","Ø§Ù„Ø£Ø­Ø¯","Ø§Ù„Ø¥Ø«Ù†ÙŠÙ†","Ø§Ù„Ø«Ù„Ø§Ø«Ø§Ø¡","Ø§Ù„Ø£Ø±Ø¨Ø¹Ø§Ø¡"};
    int idx = (int)((days % 7 + 7) % 7);
    return CS.lang_ar ? wd_ar[idx] : wd_en[idx];
}

static int parse_date(const char *s, int *y, int *m, int *d) {
    if (!strcmp(s, "today") || !strcmp(s, "now")) {
        time_t t = time(NULL); struct tm *lt = localtime(&t);
        *y = lt->tm_year + 1900; *m = lt->tm_mon + 1; *d = lt->tm_mday;
        return 1;
    }
    return sscanf(s, "%d-%d-%d", y, m, d) == 3 && *m >= 1 && *m <= 12 && *d >= 1 && *d <= 31;
}

void cmd_date(char *rest) {
    char *tok[6]; int n = split_args(rest, tok, 6);
    if (n < 1) { out_error("usage: date 2026-12-14 + 90 days  |  date 2026-12-14 - 2025-01-01"); return; }
    int y1, m1, d1;
    if (!parse_date(tok[0], &y1, &m1, &d1)) { out_error("invalid date (use YYYY-MM-DD or 'today')"); return; }
    long j1 = days_from_civil(y1, m1, d1);
    if (n == 1) {
        cprintf("= %04d-%02d-%02d (%s)\n", y1, m1, d1, weekday_name(j1));
        return;
    }
    if (n == 3 && !strcmp(tok[1], "-")) {
        int y2, m2, d2;
        if (parse_date(tok[2], &y2, &m2, &d2)) {
            long diff = j1 - days_from_civil(y2, m2, d2);
            cprintf("= %ld %s (%.2f %s)\n", diff, tr("days","Ø£ÙŠØ§Ù…"), diff / 7.0, tr("weeks","Ø£Ø³Ø§Ø¨ÙŠØ¹"));
            return;
        }
    }
    if (n >= 3 && (!strcmp(tok[1], "+") || !strcmp(tok[1], "-"))) {
        int sgn = tok[1][0] == '+' ? 1 : -1;
        double amt; if (!eval_report(tok[2], &amt)) return;
        const char *u = (n >= 4) ? tok[3] : "days";
        long delta = (long)llround(amt) * sgn;
        if (!strncmp(u, "week", 4)) delta *= 7;
        else if (!strncmp(u, "month", 5)) {
            int tm = (y1 * 12 + (m1 - 1)) + (int)delta;
            int ny = (tm >= 0 ? tm : tm - 11) / 12, nm = tm - ny * 12 + 1;
            int ny2, nm2, nd2; civil_from_days(days_from_civil(ny, nm, d1), &ny2, &nm2, &nd2);
            cprintf("= %04d-%02d-%02d (%s)\n", ny2, nm2, nd2, weekday_name(days_from_civil(ny2, nm2, nd2)));
            return;
        } else if (!strncmp(u, "year", 4)) {
            int ny = y1 + (int)delta;
            long j2 = days_from_civil(ny, m1, d1);
            int ny2, nm2, nd2; civil_from_days(j2, &ny2, &nm2, &nd2);
            cprintf("= %04d-%02d-%02d (%s)\n", ny2, nm2, nd2, weekday_name(j2));
            return;
        }
        int ny, nm, nd; civil_from_days(j1 + delta, &ny, &nm, &nd);
        cprintf("= %04d-%02d-%02d (%s)\n", ny, nm, nd, weekday_name(j1 + delta));
        return;
    }
    out_error("unrecognized date expression");
}

