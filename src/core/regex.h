#pragma once
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct termole_regex termole_regex;
typedef struct { size_t start, end; } regex_capture;
enum regex_status {
    REGEX_OK, REGEX_END, REGEX_INVALID, REGEX_MISSING_CAPTURE, REGEX_UNKNOWN_CLASS,
    REGEX_LIMIT, REGEX_TIMEOUT, REGEX_ERROR
};

/* A scan owns one budget across all logical lines. Offsets count UTF-16 units.
 * The cursor advances past the whole match. Only a nonempty first capture is returned. */
enum regex_status regex_open(const char *pattern,termole_regex **result);
enum regex_status regex_next(termole_regex *re,const uint16_t *line,size_t length,
                             size_t *cursor,regex_capture *match);
void regex_close(termole_regex *re);

#ifdef __cplusplus
}
#endif
