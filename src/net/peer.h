#ifndef CHATROOM_NET_PEER_H
#define CHATROOM_NET_PEER_H

#include <ev.h>
#include <stddef.h>

#include "base/base.h"
#include "io/buffer.h"
#include "io/io.h"
#include "net/net.h"

#define PEER_NAME_LEN   16

typedef struct Peer Peer;
struct Peer {
    IOContext io;
    Peer *talking_to, *prev, *next;
    char addrstr[NET_ADDRSTR_LEN + 1], name[PEER_NAME_LEN + 1];
};

int Peer_init(Peer *self, EV_P, int fd, sockaddr *addr);

void Peer_close(Peer *self);

void Peer_write(Peer *self, const Byte *msg, uint16_t len);

void Peer_write_buf(Peer *self, Buffer buf);

void Peer_write_str(Peer *self, const char *msg);

#endif // CHATROOM_NET_PEER_H
