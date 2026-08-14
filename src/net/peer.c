#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "peer.h"
#include "base/base.h"
#include "base/xmalloc.h"
#include "io/buffer.h"
#include "io/io.h"
#include "net/net.h"
#include "lpt.h"

static void Peer_write_cb(IOContext *ctx, IOWriteRequest *wr, enum IOEvent revents) {
    Buffer_destroy(&wr->buf);
    xfree(wr);
}

int Peer_init(Peer *self, EV_P, int fd, sockaddr *addr) {
    memset(self, 0, sizeof(*self));
    if (addr) {
        net_sockaddr_to_str(addr, self->addrstr, sizeof(self->addrstr));
    } else {
        sockaddr_in peeraddr = { 0 };
        socklen_t peeraddr_len = sizeof(peeraddr);
        getpeername(fd, (sockaddr*)&peeraddr, &peeraddr_len);
        net_sockaddr_to_str((sockaddr*)&peeraddr, self->addrstr, sizeof(self->addrstr));
    }

    IOContext_init(&self->io, EV_A, fd);
    self->io.data = self;
    return CHATROOM_OK;
}

void Peer_close(Peer *self) {
    net_socket_close(self->io.fd);
    if (self->talking_to) {
        self->talking_to->talking_to = NULL;
        Peer_write_str(self->talking_to, "peer disconnected");
    }
    IOContext_destroy(&self->io);
}

void Peer_write(Peer *self, const Byte *msg, MessageLength len) {
    MessageLength msglen = MIN(len, MESSAGE_MAX_TEXT_LEN);

    Buffer buf;
    Buffer_init(&buf, MESSAGE_MAX_LEN);
    lpt_buffer_write(&buf, msg, msglen);

    // Null terminate the message before sending it
    Buffer_null_terminate(&buf);

    IOWriteRequest *wr = xmalloc(sizeof(*wr));
    assert(wr);
    IOWriteRequest_init(wr, buf, Peer_write_cb);

    IOContext_write(&self->io, wr);
}

void Peer_write_buf(Peer *self, Buffer buf) {
    Peer_write(self, buf.base, buf.filled);
}

void Peer_write_str(Peer *self, const char *msg) {
    Peer_write(self, (const Byte*)msg, strlen(msg));
}
