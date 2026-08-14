#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <stdarg.h>

#include "xmalloc.h"
#include "string_builder.h"
#include "stb_sprintf.h"

static inline size_t StringBuilder_remaining_size(StringBuilder *sb) {
    return sb->cap - sb->filled;
}

static inline int StringBuilder_grow_if_needed(StringBuilder *sb, size_t size) {
    if (StringBuilder_remaining_size(sb) <= size) {
        while (sb->cap < (sb->filled + size))
            sb->cap *= 2;
        sb->buf = xrealloc(sb->buf, sb->cap);
        if (!sb->buf)
            return 1;
    }
    return 0;
}

int StringBuilder_init(StringBuilder *sb, size_t cap) {
    sb->cap = cap;
    sb->filled = 0;

    if (cap > 0) {
        sb->buf = xmalloc(cap);
        if (!sb->buf) {
            return 1;
        }
        *(sb->buf) = 0;
    } else {
        sb->buf = NULL;
    }

    return 0;
}

size_t StringBuilder_append(StringBuilder *sb, const char *str, size_t size) {
    if (StringBuilder_grow_if_needed(sb, size) != 0)
        return 0;
    memcpy(&(sb->buf[sb->filled]), str, size);
    sb->filled += size;
    sb->buf[sb->filled] = 0;
    return size;
}

size_t StringBuilder_appends(StringBuilder *sb, const char *str) {
    return StringBuilder_append(sb, str, strlen(str));
}

size_t StringBuilder_appendf(StringBuilder *sb, const char *fmt, ...) {
    va_list ap;
    size_t required_size, printed;

    va_start(ap, fmt);
    required_size = stbsp_vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);

    if (StringBuilder_grow_if_needed(sb, required_size) != 0)
        return 0;

    va_start(ap, fmt);
    printed = stbsp_vsnprintf(&(sb->buf[sb->filled]), required_size+1, fmt, ap);
    va_end(ap);
    sb->filled += printed;

    return printed;
}

void StringBuilder_destroy(StringBuilder *sb) {
    xfree(sb->buf);
    sb->buf = NULL;
    sb->cap = 0;
    sb->filled = 0;
}
