#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include "base/base.h"
#include "base/xmalloc.h"
#include "buffer.h"

int Buffer_init(Buffer *self, size_t cap) {
    assert(cap > 0 && "Buffer capacity must be greater than 0");
    memset(self, 0, sizeof(*self));
    self->cap = cap;
    self->base = xmalloc(cap);
    if (!self->base)
        return CHATROOM_ERR;
    return CHATROOM_OK;
}

int Buffer_write(Buffer *self, const void *data, size_t len) {
    if (len > (self->cap - self->filled))
        return CHATROOM_ERR;
    memmove(&(self->base[self->filled]), data, len);
    self->filled += len;
    return CHATROOM_OK;
}

int Buffer_write_expected(Buffer *self, const void *data, size_t len) {
    if (Buffer_write(self, data, len) == CHATROOM_OK) {
        assert(self->expected >= len);
        self->expected -= len;
        return CHATROOM_OK;
    }
    return CHATROOM_ERR;
}

void Buffer_null_terminate(Buffer *self) {
    if (self->filled < self->cap) {
        self->base[self->filled] = 0;
        self->filled++;
    }
}

void Buffer_destroy(Buffer *self) {
    xfree(self->base);
}
