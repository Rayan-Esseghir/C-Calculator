#include "calc.h"
#include <unistd.h>

static void usage(const char *p) {
    printf("Usage: %s [options] [expression...]\n"
           "  -e <expr>       evaluate expression/command\n"
           "  -f <file>       run script file\n"
           "  -d              degree mode (default: rad)\n"
           "  -g              gradian mode\n"
           "  -p <1..15>      display precision (default: 10)\n"
           "  -x              enable exact rational mode\n"
           "  -a              Arabic UI & messages\n"
           "  --web [port]    launch local Web UI server (default port 8080)\n"
           "  -h, --help      show this help\n", p);
}

int main(int argc, char **argv) {
    srand((unsigned)time(NULL));
    calc_init();
    autoload_rc();

    const char *file = NULL;
    char expr[MAXLINE] = "";
    int web_port = 0;

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) { usage(argv[0]); return 0; }
        else if (!strcmp(argv[i], "-d")) CS.angle_mode = 1;
        else if (!strcmp(argv[i], "-g")) CS.angle_mode = 2;
        else if (!strcmp(argv[i], "-x")) CS.exact_mode = 1;
        else if (!strcmp(argv[i], "-a")) CS.lang_ar = 1;
        else if (!strcmp(argv[i], "-p") && i + 1 < argc) {
            CS.precision = atoi(argv[++i]);
            if (CS.precision < 1 || CS.precision > 15) CS.precision = 10;
        } else if (!strcmp(argv[i], "-f") && i + 1 < argc) {
            file = argv[++i];
        } else if (!strcmp(argv[i], "-e") && i + 1 < argc) {
            if (expr[0]) strncat(expr, "; ", sizeof(expr) - strlen(expr) - 1);
            strncat(expr, argv[++i], sizeof(expr) - strlen(expr) - 1);
        } else if (!strcmp(argv[i], "--web")) {
            web_port = (i + 1 < argc && isdigit((unsigned char)argv[i + 1][0])) ? atoi(argv[++i]) : 8080;
        } else if (argv[i][0] == '-' && argv[i][1] && !isdigit((unsigned char)argv[i][1])) {
            fprintf(stderr, "unknown option '%s'\n", argv[i]); return 2;
        } else {
            if (expr[0]) strncat(expr, " ", sizeof(expr) - strlen(expr) - 1);
            strncat(expr, argv[i], sizeof(expr) - strlen(expr) - 1);
        }
    }

    if (web_port > 0) return run_web_server(web_port);

    if (file) {
        CS.oneshot = 1;
        char fn[512]; snprintf(fn, sizeof(fn), "%s", file);
        cmd_load(fn);
        return CS.status;
    }
    if (expr[0]) {
        CS.oneshot = 1;
        run_line(expr);
        return CS.status;
    }

    if (!isatty(STDIN_FILENO)) {
        CS.oneshot = 1;
        char line[MAXLINE]; int lno = 0;
        while (fgets(line, sizeof(line), stdin)) {
            CS.cur_line = ++lno;
            run_line(line);
            if (CS.quit_flag) break;
        }
        return CS.status;
    }

    lineedit_init();
    if (CS.lang_ar)
        puts("calc-pro — الآلة الحاسبة العلمية والرمزية (اكتب 'مساعدة' أو 'help'، و'خروج' للإنهاء)");
    else
        puts("calc-pro — Scientific, Complex, Symbolic & BigInt Calculator (type 'help', 'quit' to exit)");

    while (!CS.quit_flag) {
        char *line = lineedit_readline(CS.lang_ar ? "حاسبة> " : "calc> ");
        if (!line) break;
        if (*trim(line)) lineedit_add_history(line);
        run_line(line);
        free(line);
    }
    lineedit_cleanup();
    return 0;
}