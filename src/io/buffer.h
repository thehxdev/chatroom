#ifndef CHATROOM_IO_BUFFER_H
#define CHATROOM_IO_BUFFER_H

#include "base/base.h"
#include <stddef.h>

typedef struct Buffer Buffer;
struct Buffer {
    size_t filled, cap, expected, ptr;
    Buffer *prev, *next;
    Byte *base;
};

int Buffer_init(Buffer *self, size_t cap);

int Buffer_write(Buffer *self, const void *data, size_t len);

int Buffer_write_expected(Buffer *self, const void *data, size_t len);

void Buffer_null_terminate(Buffer *self);

void Buffer_destroy(Buffer *self);

#endif // CHATROOM_IO_BUFFER_H
