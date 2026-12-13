enum IOEvent {
    IO_READ     = (1 << 0),
    IO_WRITE    = (1 << 1),
    IO_CLOSED   = (1 << 2),
    IO_ERROR    = (1 << 3),
};

typedef struct IOContext IOContext;
typedef struct IOWriteRequest IOWriteRequest;

typedef void(*IOBufferInitCallback)(IOContext *ctx, Buffer *buf);
typedef void(*IOReadCallback)(IOContext *ctx, Buffer buf, enum IOEvent revents);
typedef void(*IOWriteCallback)(IOContext *ctx, IOWriteRequest *wr, enum IOEvent revents);

struct IOWriteRequest {
    Buffer buf;
    IOWriteCallback callback;
    IOWriteRequest *prev, *next;
};

struct IOContext {
    ev_io ev_read, ev_write;
    Buffer unfilled_buffer;
    IOWriteRequest write_queue;
    IOReadCallback read_cb;
    IOBufferInitCallback bufinit_cb;
    struct ev_loop *loop;
    void *data;
    int fd;
    bool closed;
};

static void ev_read_cb(EV_P, ev_io *w, int revents);
static void ev_write_cb(EV_P, ev_io *w, int revents);

static int io_fd_set_nonblocking(int fd) {
    int flags = fcntl(fd, F_GETFL);
    if (flags == -1)
        return CHATROOM_OSERR;
    if (fcntl(fd, F_SETFL, flags | O_NONBLOCK) == -1)
        return CHATROOM_OSERR;
    return CHATROOM_OK;
}

static inline void IOWriteRequest_init(IOWriteRequest *self, Buffer buf, IOWriteCallback cb) {
    memset(self, 0, sizeof(*self));
    self->buf = buf;
    self->callback = cb;
}

static void IOContext_init(IOContext *self, EV_P, int fd, void *user_data) {
    self->data = user_data;
    self->loop = EV_A;
    self->fd = fd;
    self->ev_read.data = self->ev_write.data = self;
    ev_io_init(&self->ev_read, ev_read_cb, fd, EV_READ);
    ev_io_init(&self->ev_write, ev_write_cb, fd, EV_WRITE);
    QUEUE_INIT(&self->write_queue);
}

static inline void IOContext_read_start(IOContext *self, IOReadCallback read_cb, IOBufferInitCallback bufinit_cb) {
    if (!ev_is_active(&self->ev_read))
        ev_io_start(self->loop, &self->ev_read);
    self->read_cb = read_cb;
    self->bufinit_cb = bufinit_cb;
}

static inline void IOContext_read_stop(IOContext *self) {
    if (ev_is_active(&self->ev_read))
        ev_io_stop(self->loop, &self->ev_read);
}

static inline void IOContext_write(IOContext *self, IOWriteRequest *wr) {
    QUEUE_ENQUEUE(&self->write_queue, wr);
    if (!ev_is_active(&self->ev_write))
        ev_io_start(self->loop, &self->ev_write);
}

static inline void IOContext_set_unfilled_buffer(IOContext *self, Buffer buf, size_t expected) {
    buf.expected = expected;
    self->unfilled_buffer = buf;
}

static void IOContext_destroy(IOContext *self) {
    if (self->closed)
        return;

    if (ev_is_active(&self->ev_read))
        ev_io_stop(self->loop, &self->ev_read);

    if (ev_is_active(&self->ev_write))
        ev_io_stop(self->loop, &self->ev_write);

    IOWriteRequest *prev, *wr = QUEUE_FIRST(&self->write_queue);
    while (wr != QUEUE_SENTINEL(&self->write_queue)) {
        prev = QUEUE_PREV(wr);
        wr->callback(self, wr, IO_CLOSED);
        wr = prev;
    }

    self->closed = true;
}

static void ev_read_cb(EV_P, ev_io *w, int revents) {
    IOContext *ctx = w->data;
    Buffer buf = { 0 };
    if (revents & EV_ERROR) {
        ctx->read_cb(ctx, buf, IO_ERROR);
        return;
    }

    ctx->bufinit_cb(ctx, &buf);
    assert(buf.base != NULL);

recv_again:
    ssize_t nread = recv(ctx->fd, buf.base, buf.cap, 0);
    if (nread == 0) {
        ctx->read_cb(ctx, buf, IO_CLOSED);
        return;
    }
    if (nread < 0) {
        if ((errno == EAGAIN) || (errno == EWOULDBLOCK)) {
            // Call the read callback with an empty buffer
            ctx->read_cb(ctx, buf, IO_READ);
        } else if (errno == EINTR) {
            goto recv_again;
        } else {
            ctx->read_cb(ctx, buf, IO_ERROR);
        }
        return;
    }
    buf.filled = nread;

    Byte *base = buf.base;
    if (ctx->unfilled_buffer.expected > 0) {
        Buffer *pending = &ctx->unfilled_buffer;
        size_t to_copy = MIN(buf.filled, pending->expected);
        write_to_buffer(pending, base, to_copy);

        if (pending->expected > 0)
            return;

        ctx->read_cb(ctx, *pending, IO_READ);
        memset(&ctx->unfilled_buffer, 0, sizeof(ctx->unfilled_buffer));

        size_t delta = buf.filled - to_copy;
        buf.filled = delta;
        base += to_copy;
        memmove(buf.base, base, delta);
    }

    ctx->read_cb(ctx, buf, IO_READ);
}

static void ev_write_cb(EV_P, ev_io *w, int revents) {
    IOContext *ctx = w->data;

    IOWriteRequest *wr = QUEUE_FIRST(&ctx->write_queue);
    Buffer *buf = &wr->buf;

send_again:
    ssize_t nsent = send(w->fd, &(buf->base[buf->offset]), buf->filled - buf->offset, 0);
    if (nsent < 0) {
        // FIXME: decide what to do in this situation
        log_perror("send");
        if (errno == EINTR) {
            goto send_again;
        } else if (errno != EAGAIN && errno != EWOULDBLOCK) {
            QUEUE_DEQUEUE(&ctx->write_queue);
            wr->callback(ctx, wr, IO_ERROR);
        }
        return;
    }
    buf->offset += nsent;

    if (buf->offset == buf->filled) {
        QUEUE_DEQUEUE(&ctx->write_queue);
        wr->callback(ctx, wr, IO_WRITE);
        if (QUEUE_IS_EMPTY(&ctx->write_queue)) {
            ev_io_stop(EV_A, &ctx->ev_write);
        }
    }
}
