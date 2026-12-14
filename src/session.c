#include "calc.h"
void run_script_file(const char *filename);

int save_session(const char *filename) {
    if (!filename || !*filename) return 0;
    FILE *f = fopen(filename, "w");
    if (!f) return 0;
    fprintf(f, "# calc session\n");
    fprintf(f, "SET angle_mode %d\n", CS.angle_mode);
    fprintf(f, "SET precision %d\n", CS.precision);
    fprintf(f, "SET exact_mode %d\n", CS.exact_mode);
    fprintf(f, "SET lang_ar %d\n", CS.lang_ar);
    fprintf(f, "ANS %.17g %.17g\n", CS.ans.re, CS.ans.im);
    for (int i = 0; i < CS.nvars; i++) {
        fprintf(f, "VAR %s %.17g %.17g\n", CS.vars[i].name, CS.vars[i].val.re, CS.vars[i].val.im);
    }
    for (int i = 0; i < CS.nufuncs; i++) {
        fprintf(f, "FUNC %s %d", CS.ufuncs[i].name, CS.ufuncs[i].np);
        for (int j = 0; j < CS.ufuncs[i].np; j++) {
            fprintf(f, " %s", CS.ufuncs[i].params[j]);
        }
        fprintf(f, " = %s\n", CS.ufuncs[i].body);
    }
    fclose(f);
    return 1;
}

int restore_session(const char *filename) {
    if (!filename || !*filename) return 0;
    FILE *f = fopen(filename, "r");
    if (!f) return 0;
    char line[MAXLINE];
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = '\0';
        char *s = trim(line);
        if (!*s || *s == '#') continue;
        if (!strncmp(s, "SET ", 4)) {
            char key[32];
            int val = 0;
            if (sscanf(s + 4, "%31s %d", key, &val) == 2) {
                if (!strcmp(key, "angle_mode")) CS.angle_mode = val;
                else if (!strcmp(key, "precision")) CS.precision = val;
                else if (!strcmp(key, "exact_mode")) CS.exact_mode = val;
                else if (!strcmp(key, "lang_ar")) CS.lang_ar = val;
            }
        } else if (!strncmp(s, "ANS ", 4)) {
            double re = 0.0, im = 0.0;
            if (sscanf(s + 4, "%lf %lf", &re, &im) >= 1) CS.ans = c_make(re, im);
        } else if (!strncmp(s, "VAR ", 4)) {
            char name[32];
            double re = 0.0, im = 0.0;
            if (sscanf(s + 4, "%31s %lf %lf", name, &re, &im) >= 2) set_var_c(name, c_make(re, im));
        } else if (!strncmp(s, "FUNC ", 5)) {
            char *eq = strstr(s + 5, " = ");
            if (eq) {
                *eq = '\0';
                char *body = eq + 3;
                char name[32];
                int np = 0, off = 0;
                if (sscanf(s + 5, "%31s %d%n", name, &np, &off) == 2 && np >= 0 && np <= 6) {
                    UFunc *u = find_ufunc(name);
                    if (!u && CS.nufuncs < MAXUF) u = &CS.ufuncs[CS.nufuncs++];
                    if (u) {
                        snprintf(u->name, sizeof(u->name), "%.31s", name);
                        u->np = np;
                        const char *p = s + 5 + off;
                        for (int j = 0; j < np; j++) {
                            int step = 0;
                            if (sscanf(p, "%31s%n", u->params[j], &step) == 1) p += step;
                            else u->params[j][0] = '\0';
                        }
                        snprintf(u->body, sizeof(u->body), "%.511s", body);
                    }
                }
            }
        } else {
            run_line(s);
        }
    }
    fclose(f);
    return 1;
}

void autoload_rc(void) {
    const char *local_paths[] = { ".calcrc", "calcrc" };
    for (size_t i = 0; i < 2; i++) {
        FILE *f = fopen(local_paths[i], "r");
        if (f) { fclose(f); run_script_file(local_paths[i]); return; }
    }
    const char *home = getenv("USERPROFILE");
    if (!home || !*home) home = getenv("HOME");
    if (home && *home) {
        char path[1024];
        snprintf(path, sizeof(path), "%.900s/.calcrc", home);
        FILE *f = fopen(path, "r");
        if (f) { fclose(f); run_script_file(path); }
    }
}

