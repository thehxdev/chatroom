#define PEER_NAME_LEN   16

typedef struct Peer Peer;
struct Peer {
    IOContext io;
    ArenaFreelist buffer_pool, write_request_pool;
    Arena *arena;
    Peer *talking_to, *prev, *next;
    char addrstr[NET_ADDRSTR_LEN + 1], name[PEER_NAME_LEN + 1];
};

static void write_string_to_peer(Peer *self, const char *msg);

static void close_peer(Peer *self) {
    if (self->io.closed) {
        return;
    }
    net_socket_close(self->io.fd);
    if (self->talking_to) {
        self->talking_to->talking_to = NULL;
        write_string_to_peer(self->talking_to, "peer disconnected");
    }
    IOContext_destroy(&self->io);
    arena_destroy(self->arena);
}

static void peer_write_cb(IOContext *ctx, IOWriteRequest *wr, enum IOEvent revents) {
    Peer *peer = ctx->data;
    arena_freelist_put(&peer->buffer_pool, wr->buf.base);
    arena_freelist_put(&peer->write_request_pool, wr);
    if (revents & IO_ERROR) {
        close_peer(peer);
    }
}

static void peer_buffer_init_cb(IOContext *ctx, Buffer *buf) {
    Peer *peer = ctx->data;
    Byte *back_buffer = arena_freelist_get(&peer->buffer_pool);
    *buf = new_buffer(back_buffer, MESSAGE_MAX_TEXT_LEN);
}

static void get_peer_ready_and_start_reading(Peer *peer, EV_P, int fd, sockaddr *addr, IOReadCallback read_cb) {
    peer->arena = arena_new(memory_base_from_malloc(), MB(8), MB(1), ARENA_FLAG_NONE);
    assert(peer->arena);

    peer->buffer_pool = arena_freelist_new(peer->arena, Byte[MESSAGE_MAX_TEXT_LEN]);
    peer->write_request_pool = arena_freelist_new(peer->arena, peer->write_request_pool);

    if (addr) {
        net_sockaddr_to_str(addr, peer->addrstr, sizeof(peer->addrstr));
    } else {
        sockaddr_in peeraddr = { 0 };
        socklen_t peeraddr_len = sizeof(peeraddr);
        getpeername(fd, (sockaddr*)&peeraddr, &peeraddr_len);
        net_sockaddr_to_str((sockaddr*)&peeraddr, peer->addrstr, sizeof(peer->addrstr));
    }

    IOContext_init(&peer->io, EV_A, fd, peer);
    IOContext_read_start(&peer->io, read_cb, peer_buffer_init_cb);
}

static void write_to_peer(Peer *self, const Byte *msg, MessageLength len) {
    MessageLength msglen = MIN(len, MESSAGE_MAX_TEXT_LEN);

    Buffer buf = new_buffer(arena_freelist_get(&self->buffer_pool), MESSAGE_MAX_TEXT_LEN);
    write_to_buffer_with_length_prefix(&buf, msg, msglen);

    null_terminate_buffer(&buf);

    IOWriteRequest *wr = arena_freelist_get(&self->write_request_pool);
    IOWriteRequest_init(wr, buf, peer_write_cb);

    IOContext_write(&self->io, wr);
}

static void write_buffer_to_peer(Peer *self, Buffer buf) {
    write_to_peer(self, buf.base, buf.filled);
}

static void write_string_to_peer(Peer *self, const char *msg) {
    write_to_peer(self, (const Byte*)msg, strlen(msg));
}
