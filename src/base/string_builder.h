#ifndef _STH_BASE_STRING_BUILDER_H_
#define _STH_BASE_STRING_BUILDER_H_

#include <stddef.h>

typedef struct {
    char *buf;
    size_t filled, cap;
} StringBuilder;

int StringBuilder_init(StringBuilder *sb, size_t cap);

size_t StringBuilder_append(StringBuilder *sb, const char *str, size_t size);

size_t StringBuilder_appends(StringBuilder *sb, const char *str);

size_t StringBuilder_appendf(StringBuilder *sb, const char *fmt, ...);

void StringBuilder_destroy(StringBuilder *sb);

#endif // _STH_BASE_STRING_BUILDER_H_
