#ifndef SWKBD_UTIL_H
#define SWKBD_UTIL_H

#include <stddef.h>
#include <stdint.h>

/* Pop Switch full keyboard supporting extended Latin (á à í ì ...) */
int swkbd_edit_text(const char *header, const char *initial, char *out, size_t out_cap, int maxlen);

/* Pop Switch numeric keypad to edit a signed 64-bit integer */
int swkbd_edit_i64(const char *header, int64_t initial, int64_t minv, int64_t maxv, int64_t *out_val);

#endif
