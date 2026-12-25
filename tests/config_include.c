#include "config.h"
#include <string.h>

#define CHECK(e) do { if (!(e)) { fprintf(stderr, "line %d: %s\n", __LINE__, #e); return 1; } } while (0)

static bool save(const char *name, const char *text)
{
    FILE *f = fopen(name, "wb");
    if (!f) return false;
    int written = fputs(text, f);
    return fclose(f) == 0 && written >= 0;
}

int main(void)
{
    startup_config cfg = {0};
    CHECK(save("leaf.toml", "[main]\ntitle='base'\nlocked-title=true\n[colors]\nbackground='010203'\nforeground='abcdef'"));
    CHECK(save("one.toml", "[main]\ninclude='~/leaf.toml'\n[colors]\nbackground='ffffff'"));
    CHECK(save("two.toml", "[colors]\nbackground='443322'"));
    CHECK(config_read_text("[colors]\nforeground='123456'\n[main]\n"
                           "include=['~/one.toml','~/two.toml']", &cfg));
    CHECK(cfg.foreground == 0x123456 && cfg.background == 0x443322 && !strcmp(cfg.title, "base"));
    CHECK(config_read_text("[main]\ninclude=['~/leaf.toml','~/leaf.toml']", &cfg));
    CHECK(cfg.background == 0x010203 && cfg.locked_title);
    CHECK(!config_read_text("[main]\nlocked-title='true'", &cfg));
    CHECK(!config_read_text("[main]\ninclude='leaf.toml'", &cfg));
    CHECK(!config_read_text("[main]\ninclude=['~/leaf.toml',1]", &cfg));
    CHECK(save("cycle.toml", "[main]\ninclude='~/cycle.toml'"));
    CHECK(!config_read_text("[main]\ninclude='~/cycle.toml'", &cfg));
    CHECK(save("bad.toml", "[main]\ntitle='broken'\nunknown='x'"));
    CHECK(!config_assign(&cfg, "main", "include", "~/bad.toml"));
    CHECK(!strcmp(cfg.title, "base"));
    CHECK(config_assign(&cfg, "main", "include", "~/two.toml"));
    CHECK(cfg.background == 0x443322 && cfg.foreground == 0xabcdef);
    char imports[4096] = "[main]\ninclude=[";
    for (int i = 0; i < 127; ++i) strcat(imports, "'~/leaf.toml',");
    size_t end = strlen(imports);
    strcat(imports, "]");
    CHECK(config_read_text(imports, &cfg));
    strcpy(imports + end, "'~/leaf.toml']");
    CHECK(!config_read_text(imports, &cfg));
    for (int i = 1; i <= 15; ++i) {
        char file[32], text[128];
        snprintf(file, sizeof file, "level%d.toml", i);
        snprintf(text, sizeof text, "[main]\ninclude='~/level%d.toml'", i - 1);
        CHECK(save(file, text));
    }
    CHECK(save("level0.toml", "[main]\ntitle='deep'"));
    CHECK(config_read_text("[main]\ninclude='~/level14.toml'", &cfg));
    CHECK(!config_read_text("[main]\ninclude='~/level15.toml'", &cfg));
    CHECK(!strcmp(cfg.title, "deep"));
    return 0;
}
