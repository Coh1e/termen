#pragma once
#include <stdint.h>

#include "confirmation.h"
#include "core/sixel.h"
#include <termole/core.h>
#include "core/clipboard.h"
#include <termole/grid.h>
#include <termole/zoom.h>
#include <termole/shortcuts.h>
#include "gui/mouse_bindings.h"
#include "gui/regex_rules.h"
#include "gui/opacity.h"
#include <stdbool.h>
#include <stdio.h>
#ifdef _WIN32
#include <wchar.h>
typedef wchar_t config_char;
#else
typedef char config_char;
#endif

typedef struct script_host script_host;
typedef enum { START_WINDOWED, START_MAXIMIZED, START_FULLSCREEN } initial_window_mode;

typedef struct {
    uint32_t rgb;
    float alpha;
    bool has_rgb, has_alpha;
} flash_colors;

typedef struct {
    uint32_t foreground, background;
    bool has_foreground, has_background;
    termole_style style;
    flash_colors flash;
    sixel_palette sixel;
    background_effect effect;
} theme_colors;


typedef struct {
    /* Borrowed from this window's argv, also used on reload and spawn. */
    const config_char *const *overrides;
    const config_char *cli_title, *cli_app_id;
    size_t override_count;
    initial_window_mode initial_mode;
    uint32_t render_lower_ns,render_upper_ns;
    osc52_policy osc52;
    termole_selection_target selection_target;
    bool has_word_delimiters;
    char word_delimiters[4096];
    char app_id[385]; /* At most 128 UTF-16 units, encoded in UTF-8. */
    char title[1024], family[256], shell[4096];
    config_char directory[4096];
    config_char confirmations[CONFIRM_COUNT][4096];
    /* Packed UTF-8 NAME=VALUE strings survive config copies and parser teardown. */
    char child_env[8192];
    size_t child_env_used, child_env_count;
    bool has_directory,directory_pending;
    uint16_t columns, rows;
    uint16_t client_width, client_height;
    char families[256];
    unsigned pixels, points;
    termole_face_sizes face_sizes;
    termole_zoom zoom;
    double font_step;
    enum { STEP_POINTS, STEP_PIXELS, STEP_PERCENT } step_unit;
    bool resize_keep_grid;
    enum { FRAME_SERVER, FRAME_CLIENT, FRAME_NONE } decorations;
    bool double_click_maximize;
    termole_face_list caption_font;
    uint32_t button_colors[3];
    uint32_t frame_colors[3]; /* caption, text, border in COLORREF order */
    grid_layout layout;
    uint32_t foreground, background;
    termole_style style;
    theme_colors inactive;
    flash_colors flash;
    sixel_palette sixel;
    background_effect effect;
    bool disable_sixel;
    bool disable_bell_system, bell_visual, bell_urgent, bell_notify, bell_command_focused;
    bool disable_notifications, allow_focused_notifications;
    char bell_command[4096],url_launch[4096];
    regex_rules rules;
    char notice_command[4096],notice_action[4096],notice_close[4096];
    char pipe_command[4][TERMOLE_PIPE_BYTES];
    uint32_t long_press_delay;
    mouse_bindings mouse;
    char mouse_command[4][TERMOLE_PIPE_BYTES];
    bool light, initial_light;
    termole_shortcuts shortcuts;
    uint32_t scrollback_lines;
    float scroll_multiplier;
    bool disable_alternate_scroll,hide_when_typing;
    termole_width_policy width_policy;
    bool file_loaded, no_config;
#ifdef _WIN32
    bool center;
    unsigned opacity;
#endif
    bool login_shell, locked_title, has_title, has_foreground, has_background;
} startup_config;

bool config_mouse_targets(startup_config *cfg,const char *key,const char *const *items,size_t count);
enum { CONFIG_MAX_FILES=128 };
bool config_import_paths(startup_config *out,const char *const *paths,size_t count);
bool config_pipe_targets(startup_config *cfg,const char *key,const char *const *items,size_t count);
static inline const char *config_pipe_command(const startup_config *cfg,unsigned action)
{
    const char *commands=action>=TERMOLE_MOUSE_PIPE ? cfg->mouse_command[termole_pipe_source(action)] :
                                                   cfg->pipe_command[termole_pipe_source(action)];
    return commands+termole_pipe_offset(action);
}

static inline uint32_t config_flash(const startup_config *cfg)
{
    const flash_colors *color=&cfg->flash;
    unsigned alpha=color->has_alpha ? (unsigned)(color->alpha*255+0.5f) : 128;
    return (alpha<<24) | (color->has_rgb ? color->rgb : 0x7f7f00u);
}

bool config_frame_number(startup_config *cfg,const char *key,double value);
bool config_assign_bool(startup_config *cfg,const char *key,bool value);

static inline const char *config_word_delimiters(const startup_config *cfg)
{
    return cfg->has_word_delimiters ? cfg->word_delimiters : NULL;
}

static inline sixel_config config_sixel(const startup_config *cfg)
{
    return (sixel_config){cfg->sixel,cfg->disable_sixel};
}

static inline vt_graphics_config config_graphics(const startup_config *cfg)
{
    return (vt_graphics_config){config_sixel(cfg),cfg->effect.alpha,cfg->effect.specified,0,0};
}

static inline termole_color_defaults config_colors(const startup_config *cfg)
{
    return (termole_color_defaults){&cfg->style,cfg->foreground,cfg->background};
}

static inline uint8_t config_cursor_code(const startup_config *cfg)
{
    uint8_t shape = cfg->style.cursor_shape;
    return (uint8_t)((shape == 1 ? 6 : shape == 2 ? 4 : shape == 4 ? 8 : 2) - !!cfg->style.blink);
}

bool config_valid_shortcuts(const startup_config *cfg);
bool config_valid_settings(const startup_config *cfg);
void config_set_theme(startup_config *cfg, bool light);
bool config_zoom_action(startup_config *cfg, unsigned action,unsigned dpi,unsigned fallback);
bool config_font_step(startup_config *cfg,double value,const char *unit);
static inline double config_font_pixels(const startup_config *cfg,unsigned fallback)
{
    double base=cfg->points ? cfg->points*96.0/72 : cfg->pixels ? cfg->pixels : fallback;
    return termole_font_pixels(cfg->zoom,base,96);
}
bool config_theme_action(startup_config *cfg, enum config_action action);
bool config_path_absolute(const config_char *path);
bool config_load(const config_char *path, startup_config *out);
bool config_find_app(const config_char *name, config_char *path, size_t capacity);
bool config_chord(const char *s,size_t len,unsigned *out_key,unsigned *out_mods);
unsigned config_key(const char *name,unsigned *mods);
bool config_window_identity(startup_config *cfg,const config_char *title,const config_char *app_id);
void config_grid(startup_config *cfg,unsigned columns,unsigned rows);
static inline unsigned config_dimension_limit(bool pixels) { return pixels ? 32767 : 1000; }
struct lua_State;
bool config_lua_update(struct lua_State *L,startup_config *cfg);
bool config_assign(startup_config *c, const char *section, const char *key, const char *s);
bool config_resolve_directory(startup_config *cfg);
void config_client_directory(const config_char *base);
bool config_prepare_live(const config_char *path, const config_char *directory,
                         const startup_config *previous, startup_config *next, script_host *active, script_host **host);
typedef struct {
    const config_char *path;
    bool no_config, checking;
    script_host **lua_host;
#ifdef _WIN32
    struct selection_plugins *plugins;
#endif
} config_source;

bool config_begin(config_source source,const startup_config *previous,startup_config *candidate);
bool config_finish(startup_config *candidate,const startup_config *previous,const config_char *directory,
                   const config_char *const *items,size_t count);

bool config_prepare_options(config_source source, const config_char *directory,
                         const startup_config *previous, startup_config *next, script_host *active, script_host **host,
                         const config_char *const *items, size_t count);
bool config_prepare(const config_char *path,
                    const startup_config *previous, startup_config *next);
bool config_lua_text(const char *text,startup_config *out);
