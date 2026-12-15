typedef struct Buffer Buffer;
struct Buffer {
    size_t filled, cap, expected, offset;
    char *base;
};

#define new_buffer(back_buffer, capacity) \
    ((Buffer){ .filled = 0, .cap = (capacity), .expected = 0, .offset = 0, .base = (back_buffer) })

static ChatroomReturnCode write_to_buffer(Buffer *self, const void *data, size_t len) {
    if (len > (self->cap - self->filled))
        return CHATROOM_ERR;
    memmove(&(self->base[self->filled]), data, len);
    self->filled += len;
    if (self->expected > 0) {
        assert(len <= self->expected);
        self->expected -= len;
    }
    return CHATROOM_OK;
}

static void null_terminate_buffer(Buffer *self) {
    if (self->filled < self->cap) {
        self->base[self->filled] = '\0';
        self->filled++;
    }
}
