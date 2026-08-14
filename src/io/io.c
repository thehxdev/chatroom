#include <stdio.h>
#include <stddef.h>
#include <fcntl.h>
#include <assert.h>
#include <sys/socket.h>

#include "io.h"
#include "base/base.h"
#include "core/list.h"
#include "core/log.h"
#include "ev.h"
#include "io/buffer.h"

static void ev_read_cb(EV_P, ev_io *w, int revents);
static void ev_write_cb(EV_P, ev_io *w, int revents);

int io_fd_set_nonblocking(int fd) {
    int flags = fcntl(fd, F_GETFL);
    if (flags == -1)
        return CHATROOM_OSERR;
    if (fcntl(fd, F_SETFL, flags | O_NONBLOCK) == -1)
        return CHATROOM_OSERR;
    return CHATROOM_OK;
}

void IOWriteRequest_init(IOWriteRequest *self, Buffer buf, IOWriteCallback cb) {
    memset(self, 0, sizeof(*self));
    self->buf = buf;
    self->callback = cb;
}

void IOContext_init(IOContext *self, EV_P, int fd) {
    self->loop = EV_A;
    self->fd = fd;
    self->ev_read.data = self->ev_write.data = self;
    ev_io_init(&self->ev_read, ev_read_cb, fd, EV_READ);
    ev_io_init(&self->ev_write, ev_write_cb, fd, EV_WRITE);
    queue_init(&self->write_queue);
}

void IOContext_read_start(IOContext *self, IOReadCallback read_cb, IOBufferInitCallback bufinit_cb) {
    if (!ev_is_active(&self->ev_read))
        ev_io_start(self->loop, &self->ev_read);
    self->read_cb = read_cb;
    self->bufinit_cb = bufinit_cb;
}

void IOContext_read_stop(IOContext *self) {
    if (ev_is_active(&self->ev_read))
        ev_io_stop(self->loop, &self->ev_read);
}

void IOContext_write(IOContext *self, IOWriteRequest *wr) {
    queue_insert_head(&self->write_queue, wr);
    if (!ev_is_active(&self->ev_write))
        ev_io_start(self->loop, &self->ev_write);
}

void IOContext_destroy(IOContext *self) {
    if (ev_is_active(&self->ev_read))
        ev_io_stop(self->loop, &self->ev_read);

    if (ev_is_active(&self->ev_write))
        ev_io_stop(self->loop, &self->ev_write);

    IOWriteRequest *next;
    IOWriteRequest *wr = queue_head(&self->write_queue);
    while (wr != queue_sentinel(&self->write_queue)) {
        next = wr->next;
        wr->callback(self, wr, IO_CLOSED);
        wr = next;
    }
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

    ssize_t nread = recv(ctx->fd, buf.base, buf.cap, 0);
    if (nread <= 0) {
        ctx->read_cb(ctx, buf, IO_READ);
        return;
    }
    buf.filled = nread;

    Byte *base = buf.base;
    if (ctx->pending_read.expected > 0) {
        Buffer *pending = &ctx->pending_read;
        size_t to_copy = MIN(buf.filled, pending->expected);
        Buffer_write_expected(pending, base, to_copy);

        if (pending->expected > 0)
            return;

        ctx->read_cb(ctx, *pending, IO_READ);
        memset(&ctx->pending_read, 0, sizeof(ctx->pending_read));

        size_t delta = buf.filled - to_copy;
        buf.filled = delta;
        base += to_copy;
        memmove(buf.base, base, delta);
    }

    ctx->read_cb(ctx, buf, IO_READ);
}

static void ev_write_cb(EV_P, ev_io *w, int revents) {
    IOContext *ctx = w->data;

    IOWriteRequest *wr = queue_head(&ctx->write_queue);
    Buffer *buf = &wr->buf;

    ssize_t nsent = send(w->fd, &(buf->base[buf->ptr]), buf->filled - buf->ptr, 0);
    if (nsent <= 0) {
        // FIXME: decide what to do in this situation
        log_perror("send");
        return;
    }
    buf->ptr += nsent;

    if (buf->ptr == buf->filled) {
        queue_remove(wr);
        wr->callback(ctx, wr, IO_WRITE);
        if (queue_is_empty(&ctx->write_queue)) {
            ev_io_stop(EV_A, &ctx->ev_write);
        }
    }
}
