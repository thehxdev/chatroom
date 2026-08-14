#ifndef CHATROOM_IO_IO_H
#define CHATROOM_IO_IO_H

#include <ev.h>
#include "io/buffer.h"

enum IOEvent {
    IO_READ     = (1 << 0),
    IO_WRITE    = (1 << 1),
    IO_CLOSED   = (1 << 2),
    IO_ERROR    = (1 << 3),
};

int io_fd_set_nonblocking(int fd);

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

void IOWriteRequest_init(IOWriteRequest *self, Buffer buf, IOWriteCallback cb);

struct IOContext {
    ev_io ev_read, ev_write;
    Buffer pending_read;
    IOWriteRequest write_queue;
    IOReadCallback read_cb;
    IOBufferInitCallback bufinit_cb;
    struct ev_loop *loop;
    void *data;
    int fd;
};

void IOContext_init(IOContext *self, EV_P, int fd);

void IOContext_read_start(IOContext *self, IOReadCallback read_cb, IOBufferInitCallback bufinit_cb);

void IOContext_read_stop(IOContext *self);

void IOContext_write(IOContext *self, IOWriteRequest *wr);

void IOContext_destroy(IOContext *self);

#endif // CHATROOM_IO_IO_H
