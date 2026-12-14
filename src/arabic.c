#include "calc.h"

const char *tr(const char *en, const char *ar) {
    return CS.lang_ar ? ar : en;
}

typedef struct { const char *ar; const char *en; } ArMap;

static const ArMap ar_words[] = {
    /* Commands */
    {"مساعدة",      "help"},
    {"خروج",        "quit"},
    {"انهاء",       "quit"},
    {"متغيرات",     "vars"},
    {"دوال",        "funcs"},
    {"ثوابت",       "consts"},
    {"سجل",         "history"},
    {"مسح",         "clear"},
    {"حذف",         "del"},
    {"زاوية",       "mode"},
    {"وضع",         "mode"},
    {"دقة",         "precision"},
    {"دقيق",        "exact"},
    {"كسر",         "frac"},
    {"كسري",        "rat"},
    {"كبير",        "big"},
    {"عوامل",       "factor"},
    {"تربيعية",     "quad"},
    {"جذور",        "roots"},
    {"حل_نظام",     "nsolve"},
    {"حل",          "solve"},
    {"تكامل2",      "integrate2"},
    {"تكامل",       "integrate"},
    {"اشتقاق",      "diff"},
    {"اشتق",        "symdiff"},
    {"بسط",         "simplify"},
    {"فك",          "expand"},
    {"ارسم",        "plot"},
    {"جدول",        "table"},
    {"مجموع",       "sigma"},
    {"جداء",        "product"},
    {"خطي",         "linsolve"},
    {"محدد",        "det"},
    {"معكوس",       "inv"},
    {"ضرب_مصفوفات", "matmul"},
    {"منقول",       "transpose"},
    {"قيم_ذاتية",   "eigen"},
    {"احصاء",       "stats"},
    {"إحصاء",       "stats"},
    {"انحدار",      "fit"},
    {"ارتباط",      "corr"},
    {"اختبار_ت",    "ttest"},
    {"قرض",         "loan"},
    {"حول",         "convert"},
    {"وحدات",       "units"},
    {"تاريخ",       "date"},
    {"حفظ",         "save"},
    {"استعادة",     "restore"},
    {"تحميل",       "load"},
    {"لغة",         "lang"},
    {"اطبع",        "print"},
    /* Keywords & Scripting */
    {"لكل",         "for"},
    {"طالما",       "while"},
    {"إذا",         "if"},
    {"اذا",         "if"},
    {"وإلا",        "else"},
    {"والا",        "else"},
    {"من",          "from"},
    {"إلى",         "to"},
    {"الى",         "to"},
    {"عند",         "at"},
    {"خطوة",        "step"},
    {"درجة",        "deg"},
    {"راديان",      "rad"},
    {"غراد",        "grad"},
    {"عربي",        "ar"},
    {"انجليزي",     "en"},
    {"تشغيل",       "on"},
    {"ايقاف",       "off"},
    {"اليوم",       "today"},
    {"أيام",        "days"},
    {"ايام",        "days"},
    {"يوم",         "days"},
    {"أسابيع",      "weeks"},
    {"اسابيع",      "weeks"},
    {"أسبوع",       "weeks"},
    {"أشهر",        "months"},
    {"شهر",         "months"},
    {"سنوات",       "years"},
    {"سنة",         "years"},
    /* Functions & Constants */
    {"جا",          "sin"},
    {"جتا",         "cos"},
    {"ظا",          "tan"},
    {"جذر",         "sqrt"},
    {"مطلق",        "abs"},
    {"لن",          "ln"},
    {"لو",          "log"},
    {"باي",         "pi"},
    {"ط",           "pi"},
    {"ت",           "i"},
    {NULL, NULL}
};

static int is_boundary(unsigned char c) {
    return c == 0 || isspace(c) || strchr("+-*/%^!(),;=<>[]{}|&~", c) != NULL;
}

void arabic_preprocess(const char *in, char *out, size_t outsz) {
    size_t j = 0;
    const unsigned char *s = (const unsigned char *)in;
    while (*s && j + 16 < outsz) {
        /* Arabic-Indic digits ٠-٩ (UTF-8: D9 A0..A9) */
        if (s[0] == 0xD9 && s[1] >= 0xA0 && s[1] <= 0xA9) {
            out[j++] = (char)('0' + (s[1] - 0xA0));
            s += 2; continue;
        }
        /* Extended Arabic-Indic digits ۰-۹ (UTF-8: DB B0..B9) */
        if (s[0] == 0xDB && s[1] >= 0xB0 && s[1] <= 0xB9) {
            out[j++] = (char)('0' + (s[1] - 0xB0));
            s += 2; continue;
        }
        /* Arabic decimal separator ٫ (D9 AB) */
        if (s[0] == 0xD9 && s[1] == 0xAB) { out[j++] = '.'; s += 2; continue; }
        /* Arabic comma ، (D8 8C) */
        if (s[0] == 0xD8 && s[1] == 0x8C) { out[j++] = ','; s += 2; continue; }
        /* Arabic semicolon ؛ (D8 9B) */
        if (s[0] == 0xD8 && s[1] == 0x9B) { out[j++] = ';'; s += 2; continue; }
        /* Multiplication × (C3 97) and division ÷ (C3 B7) */
        if (s[0] == 0xC3 && s[1] == 0x97) { out[j++] = '*'; s += 2; continue; }
        if (s[0] == 0xC3 && s[1] == 0xB7) { out[j++] = '/'; s += 2; continue; }
        /* Unicode minus − (E2 88 92) */
        if (s[0] == 0xE2 && s[1] == 0x88 && s[2] == 0x92) { out[j++] = '-'; s += 3; continue; }

        /* Arabic keyword/function replacement */
        if (*s >= 0xD8 && *s <= 0xDB) {
            int matched = 0;
            int prev_ok = (j == 0) || is_boundary((unsigned char)out[j - 1]) || isdigit((unsigned char)out[j - 1]);
            if (prev_ok) {
                for (int k = 0; ar_words[k].ar; k++) {
                    size_t alen = strlen(ar_words[k].ar);
                    if (strncmp((const char *)s, ar_words[k].ar, alen) == 0 &&
                        (is_boundary(s[alen]) || s[alen] == '(' || (s[alen] == 0xD8 && s[alen+1] == 0x8C))) {
                        size_t elen = strlen(ar_words[k].en);
                        if (j + elen + 2 < outsz) {
                            memcpy(out + j, ar_words[k].en, elen);
                            j += elen;
                        }
                        s += alen;
                        matched = 1;
                        break;
                    }
                }
            }
            if (matched) continue;
        }
        out[j++] = (char)*s++;
    }
    out[j] = '\0';
}