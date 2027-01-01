#pragma once
#include "core/sixel.h"
#include "core/notice_icon.h"
#include <termole/core.h>
#include "gui/find.h"
#include "core/clipboard.h"
#include <termole/tui.h>
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct posix_view posix_view;
posix_view *posix_open(char **args, int count, const char *directory, const char *const *env, int env_count, unsigned short cols, unsigned short rows,
                       bool pipe_io, bool pipe_error, const tui_options *tui, termole_width_policy policy, bool disable_scroll,
                       bool light, bool allow_focused, uint32_t history, uint8_t cursor_code, termole_color_defaults colors, vt_graphics_config graphics, bool shell_events, uint16_t width, uint16_t height, termole_window_pixels pixels, bool confirm_exec, const int *streams, bool login_shell, const char *configured_shell);
void posix_osc52_set(posix_view *,osc52_policy);
void posix_osc52_take(posix_view *,osc52_batch *);
bool posix_osc52_check(posix_view *,uint64_t,const char *,size_t);
void posix_active_notification(posix_view *v,const termole_notification *notice);
void posix_reset_shell_events(posix_view *v, bool enable);
bool posix_find(posix_view *,termole_find *,int,const char *,size_t);
termole_links *posix_links(posix_view *v,const termole_alphabet *alphabet,bool copy);
termole_links *posix_match_links(posix_view *,const termole_alphabet *,bool,const char *,bool);
bool posix_directory_uri(posix_view *v,char *buffer,size_t capacity);
bool posix_take_app_id(posix_view *v,char *id);
notice_icon *posix_notice_icon(posix_view *,unsigned);
void posix_take_shell_events(posix_view *v, termole_shell_batch *batch);
bool posix_set_word_delimiters(posix_view *view,const char *text);
void posix_set_colors(posix_view *view,termole_color_defaults colors,vt_graphics_config graphics);
void posix_set_cursor_default(posix_view *view, uint8_t code);
void posix_allow_focused_notifications(posix_view *view, bool allow);
void posix_set_light_theme(posix_view *view, bool light);
void posix_set_alternate_scroll(posix_view *view, bool enabled);
bool posix_report_mouse(posix_view *view, const termole_mouse_event *event);
bool posix_drag(posix_view *view, int row, int col, int begin);
/* Caller owns the returned UTF-8 selection and releases it with free(). */
bool posix_select_visible(posix_view *view,const int *coords,bool block);
char *posix_snapshot_text(posix_view *view,bool document,bool output,size_t *length);
char *posix_history_text(posix_view *view,size_t *length);
char *posix_selected_text(posix_view *view,size_t *length);
void posix_scroll_prompt(posix_view *view, int direction);
void posix_scroll_history(posix_view *view, int lines);
void posix_scroll(posix_view *view, int lines);
void posix_set_width(posix_view *view, termole_width_policy policy);
void posix_mouse(posix_view *view, const char *type, int x, int y);
void posix_close(posix_view *view);
enum { POSIX_INPUT_QUEUE_LIMIT = 32 * 1024 * 1024 };
bool posix_send(posix_view *view, const char *bytes, size_t size);
bool posix_resize(posix_view *view, unsigned short cols, unsigned short rows, uint16_t width, uint16_t height);
/* Borrowed nonblocking event counter, or -1 when unavailable. */
int posix_output_fd(posix_view *view);
int posix_app_fd(posix_view *view,bool input);
void posix_configure_render(posix_view *view,uint32_t lower_ns,uint32_t upper_ns);
/* 100 ns ticks to the next output deadline, or 0 if no output is pending. */
uint64_t posix_render_wait(posix_view *view);
bool posix_running(posix_view *view);
int posix_wait(posix_view *view);
int posix_hangup(posix_view *view);
void posix_window_pixels(posix_view *v, termole_window_pixels pixels);
void posix_visibility(posix_view *view, bool visible);
void posix_focus(posix_view *view, bool gained);
termole_modes posix_modes(posix_view *view);
/* The frame is borrowed until the next refresh or close. */
bool posix_refresh(posix_view *view, termole_frame *frame);
const char *posix_title(posix_view *view, const char *fallback, bool locked);
#ifdef __cplusplus
}
#endif
