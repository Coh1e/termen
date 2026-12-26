#include "core/capabilities.h"
#include "gui/keyboard.h"
#include <string.h>

// Termole v0.2.9 terminal descriptions. Parameterized strings are returned
// literally for the client to expand, never executed by the query handler.
static const struct { const char *name, *value; } fixed[] = {
#if defined(_WIN32)
    {"query-os-name", "Windows"},
#elif defined(__APPLE__)
    {"query-os-name", "Darwin"},
#elif defined(__linux__)
    {"query-os-name", "Linux"},
#endif
    {"AX", ""},
    {"BD", "\033[?2004l"},
    {"BE", "\033[?2004h"},
    {"Co", "256"},
    {"Cr", "\033]112\033\\"},
    {"Cs", "\033]12;%p1%s\033\\"},
    {"E3", "\033[3J"},
    {"Ms", "\033]52;%p1%s;%p2%s\033\\"},
    {"PE", "\033[201~"},
    {"PS", "\033[200~"},
    {"RGB", "8"},
    {"RV", "\033[>c"},
    {"Rect", "\033[%p1%d;%p2%d;%p3%d;%p4%d;%p5%d$x"},
    {"Se", "\033[ q"},
    {"Setulc", "\033[58:2::%p1%{65536}%/%d:%p1%{256}%/%{255}%&%d:%p1%{255}%&%d%;m"},
    {"Smulx", "\033[4:%p1%dm"},
    {"Ss", "\033[%p1%d q"},
    {"Su", ""},
    {"Sync", "\033[?2026%?%p1%{1}%-%tl%eh%;"},
    {"TS", "\033]2;"},
    {"Tc", ""},
    {"XF", ""},
    {"XM", "\033[?1006;1000%?%p1%{1}%=%th%el%;"},
    {"XR", "\033[>0q"},
    {"XT", ""},
    {"acsc", "``aaffggiijjkkllmmnnooppqqrrssttuuvvwwxxyyzz{{||}}~~"},
    {"am", ""},
    {"bce", ""},
    {"bel", "\a"},
    {"blink", "\033[5m"},
    {"bold", "\033[1m"},
    {"bw", ""},
    {"cbt", "\033[Z"},
    {"ccc", ""},
    {"civis", "\033[?25l"},
    {"clear", "\033[H\033[2J"},
    {"cnorm", "\033[?12l\033[?25h"},
    {"colors", "256"},
    {"cols", "80"},
    {"cr", "\r"},
    {"csr", "\033[%i%p1%d;%p2%dr"},
    {"cub", "\033[%p1%dD"},
    {"cub1", "\b"},
    {"cud", "\033[%p1%dB"},
    {"cud1", "\n"},
    {"cuf", "\033[%p1%dC"},
    {"cuf1", "\033[C"},
    {"cup", "\033[%i%p1%d;%p2%dH"},
    {"cuu", "\033[%p1%dA"},
    {"cuu1", "\033[A"},
    {"cvvis", "\033[?12;25h"},
    {"dch", "\033[%p1%dP"},
    {"dch1", "\033[P"},
    {"dim", "\033[2m"},
    {"dl", "\033[%p1%dM"},
    {"dl1", "\033[M"},
    {"dsl", "\033]2;\033\\"},
    {"ech", "\033[%p1%dX"},
    {"ed", "\033[J"},
    {"el", "\033[K"},
    {"el1", "\033[1K"},
    {"fd", "\033[?1004l"},
    {"fe", "\033[?1004h"},
    {"flash", "\033]555\033\\"},
    {"fsl", "\033\\"},
    {"home", "\033[H"},
    {"hpa", "\033[%i%p1%dG"},
    {"hs", ""},
    {"ht", "\t"},
    {"hts", "\033H"},
    {"ich", "\033[%p1%d@"},
    {"il", "\033[%p1%dL"},
    {"il1", "\033[L"},
    {"ind", "\n"},
    {"indn", "\033[%p1%dS"},
    {"initc", "\033]4;%p1%d;rgb:%p2%{255}%*%{1000}%/%2.2X/%p3%{255}%*%{1000}%/%2.2X/%p4%{255}%*%{1000}%/%2.2X\033\\"},
    {"invis", "\033[8m"},
    {"is2", "\033[!p\033[4l\033>"},
    {"it", "8"},
    {"kbs", "\177"},
    {"kcbt", "\033[Z"},
    {"kcub1", "\033OD"},
    {"kcud1", "\033OB"},
    {"kcuf1", "\033OC"},
    {"kcuu1", "\033OA"},
    {"kdch1", "\033[3~"},
    {"kend", "\033OF"},
    {"khome", "\033OH"},
    {"kich1", "\033[2~"},
    {"kind", "\033[1;2B"},
    {"kmous", "\033[<"},
    {"knp", "\033[6~"},
    {"kpp", "\033[5~"},
    {"kri", "\033[1;2A"},
    {"kxIN", "\033[I"},
    {"kxOUT", "\033[O"},
    {"lines", "24"},
    {"mir", ""},
    {"msgr", ""},
    {"nel", "\033E"},
    {"npc", ""},
    {"oc", "\033]104\033\\"},
    {"op", "\033[39;49m"},
    {"pairs", "65536"},
    {"rc", "\0338"},
    {"rep", "%p1%c\033[%p2%{1}%-%db"},
    {"rev", "\033[7m"},
    {"ri", "\033M"},
    {"rin", "\033[%p1%dT"},
    {"ritm", "\033[23m"},
    {"rmacs", "\033(B"},
    {"rmam", "\033[?7l"},
    {"rmcup", "\033[?1049l\033[23;0;0t"},
    {"rmir", "\033[4l"},
    {"rmkx", "\033[?1l\033>"},
    {"rmm", "\033[?1036h\033[?1034l"},
    {"rmso", "\033[27m"},
    {"rmul", "\033[24m"},
    {"rmxx", "\033[29m"},
    {"rs1", "\033c"},
    {"rs2", "\033[!p\033[4l\033>"},
    {"rv", "\033\\[>1;[0-9][0-9][0-9][0-9][0-9][0-9];0c"},
    {"sc", "\0337"},
    {"setab", "\033[%?%p1%{8}%<%t4%p1%d%e%p1%{16}%<%t10%p1%{8}%-%d%e48:5:%p1%d%;m"},
    {"setaf", "\033[%?%p1%{8}%<%t3%p1%d%e%p1%{16}%<%t9%p1%{8}%-%d%e38:5:%p1%d%;m"},
    {"setal", "\033[58:2::%p1%{65536}%/%d:%p1%{256}%/%{255}%&%d:%p1%{255}%&%d%;m"},
    {"setrgbb", "\033[48:2::%p1%d:%p2%d:%p3%dm"},
    {"setrgbf", "\033[38:2::%p1%d:%p2%d:%p3%dm"},
    {"sgr", "%?%p9%t\033(0%e\033(B%;\033[0%?%p6%t;1%;%?%p5%t;2%;%?%p2%t;4%;%?%p1%p3%|%t;7%;%?%p4%t;5%;%?%p7%t;8%;m"},
    {"sgr0", "\033(B\033[m"},
    {"sitm", "\033[3m"},
    {"smacs", "\033(0"},
    {"smam", "\033[?7h"},
    {"smcup", "\033[?1049h\033[22;0;0t"},
    {"smir", "\033[4h"},
    {"smkx", "\033[?1h\033="},
    {"smm", "\033[?1036l\033[?1034h"},
    {"smso", "\033[7m"},
    {"smul", "\033[4m"},
    {"smxx", "\033[9m"},
    {"tbc", "\033[3g"},
    {"tsl", "\033]2;"},
    {"u6", "\033[%i%d;%dR"},
    {"u7", "\033[6n"},
    {"u8", "\033[?%[;0123456789]c"},
    {"u9", "\033[c"},
    {"vpa", "\033[%i%p1%dd"},
    {"xenl", ""},
    {"xm", "\033[<%i%p3%d;%p1%d;%p2%d;%?%p4%tM%em%;"},
    {"xr", "\033P>\\|Termole\\([0-9]+\\.[0-9]+\\.[0-9]+\\)\033\\\\"},
};

static int modified_key(const char *name, unsigned *mods)
{
    if (name[0] != 'k') return SK_NONE;
    if (name[1] == 'f') {
        static const unsigned groups[] = {
            0, KM_SHIFT, KM_CTRL, KM_CTRL | KM_SHIFT, KM_ALT, KM_ALT | KM_SHIFT
        };
        if (name[2] < '1' || name[2] > '9') return SK_NONE;
        int n = name[2] - '0';
        if (name[3]) {
            if (name[3] < '0' || name[3] > '9' || name[4]) return SK_NONE;
            n = n * 10 + name[3] - '0';
        }
        if (n > 63) return SK_NONE;
        *mods = groups[(n - 1) / 12];
        return SK_F1 + (n - 1) % 12;
    }
    static const struct { const char *name; int key; } keys[] = {
        {"kDC", SK_DELETE}, {"kDN", SK_DOWN}, {"kEND", SK_END},
        {"kHOM", SK_HOME}, {"kIC", SK_INSERT}, {"kLFT", SK_LEFT},
        {"kNXT", SK_PAGE_DOWN}, {"kPRV", SK_PAGE_UP}, {"kRIT", SK_RIGHT},
        {"kUP", SK_UP}
    };
    for (size_t i = 0; i < sizeof keys / sizeof *keys; ++i) {
        size_t n = strlen(keys[i].name);
        if (strncmp(name, keys[i].name, n)) continue;
        if (!name[n]) *mods = KM_SHIFT;
        else if (name[n] >= '3' && name[n] <= '7' && !name[n + 1])
            *mods = (unsigned)(name[n] - '1');
        else return SK_NONE;
        return keys[i].key;
    }
    return SK_NONE;
}

const char *termole_capability(const char *name, char scratch[16])
{
    unsigned mods = 0;
    int key = modified_key(name, &mods);
    if (key != SK_NONE) {
        termole_modes modes = {0};
        modes.application_cursor = 1;
        size_t len = encode_special_key(key, mods, modes, 0, scratch, 15);
        scratch[len] = 0;
        return len ? scratch : NULL;
    }
    for (size_t i = 0; i < sizeof fixed / sizeof *fixed; ++i)
        if (!strcmp(name, fixed[i].name)) return fixed[i].value;
    return NULL;
}
