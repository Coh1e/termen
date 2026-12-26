#pragma once
#include <termole/core.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

bool termole_parse_alphabet(const char *utf8, termole_alphabet *out);
/* Negative offset selects the current viewport. The snapshot owns all returned pointers. */
termole_links *termole_links_capture(const termole_vt *vt, int offset,
                                     const termole_alphabet *alphabet, bool copy);
/* Named rules match visible text. URL rules retain explicit OSC 8 links and
 * restrict launching detected targets to web URLs. */
termole_links *termole_links_match(const termole_vt *vt,int offset,const termole_alphabet *alphabet,
                                   bool copy,const char *pattern,bool urls);
/* Replaces frame cells with a borrowed overlay until the next draw or free. */
bool termole_links_frame(termole_links *links, const termole_style *style,
                         termole_frame *frame, bool show_uri);
void termole_links_free(termole_links *links);
size_t termole_links_count(const termole_links *links);
const char *termole_links_hit(const termole_links *links, int column, int row);
const termole_cell *termole_links_cells(const termole_links *links);
const uint16_t *termole_links_suffix(const termole_links *links, size_t index);
const char *termole_links_target(const termole_links *links, size_t index,
                                 size_t *first, size_t *last);
/* Return the selected URI, or NULL while filtering. Backspace is 8. */
void termole_links_reset(termole_links *links);
const char *termole_links_input(termole_links *links, uint32_t codepoint);

#ifdef __cplusplus
}
namespace termole { class Terminal; struct Cell; }
termole_links *capture_links(const termole::Terminal&, int, const termole_alphabet&, bool,
                             termole_cell (*)(const termole::Cell&, const termole::Terminal&),
                             const char *pattern=nullptr,bool urls=false);
#endif
