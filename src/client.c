#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <getopt.h>

#include <ev.h>
#include "base/base.h"
#include "base/xmalloc.h"
#include "io/buffer.h"
#include "io/io.h"
#include "net/net.h"
#include "net/peer.h"

#include "common.c"

static int verbosity = LL_ERR;
static char *addrstr = "127.0.0.1";
static in_port_t port = 8000;

static Peer *peer = NULL;
static struct ev_loop *loop = NULL;

static void sigint_cb(EV_P, ev_signal *w, int revents);
static void stdin_read_cb(EV_P, ev_io *w, int revents);

static void peer_io_read_cb(IOContext *ctx, Buffer buf, enum IOEvent revents);
static void buffer_init_cb(IOContext *ctx, Buffer *buf);

static void usage(void) {
    fprintf(stderr, "Usage: client [-v] [-c <connect address>] [-p <port>]\n");
}

int main(int argc, char *argv[]) {
    char opt;
    while ((opt = getopt(argc, argv, ":c:p:hv")) != -1) {
        switch (opt) {
            case 'c':
                addrstr = strdup(optarg);
                break;

            case 'p':
                port = atoi(optarg);
                break;

            case 'v':
                verbosity++;
                break;

            case 'h':
                usage();
                return 1;
        }
    }
    log_level_set(verbosity);

    char portstr[NET_PORTSTR_LEN + 1] = { 0 };
    snprintf(portstr, sizeof(portstr), "%d", port);

    int stdin_fd = fileno(stdin);
    if (io_fd_set_nonblocking(stdin_fd) == -1) {
        log_perror("set stdin to non-blocking");
        return 1;
    }

    log_i("trying to create and connect a local socket to %s:%d", addrstr, port);
    int sockfd = net_socket_create_and_connect(addrstr, portstr);
    if (sockfd == -1) {
        log_perror("create socket and connect to server");
        return 1;
    }
    if (io_fd_set_nonblocking(sockfd) == -1) {
        log_perror("set socket to non-blocking");
        net_socket_close(sockfd);
        return 1;
    }

    loop = EV_DEFAULT;

    ev_signal sigint_watcher;
    ev_signal_init(&sigint_watcher, sigint_cb, SIGINT);
    ev_signal_start(EV_A, &sigint_watcher);

    peer = xmalloc(sizeof(*peer));
    assert(peer);
    {
        Peer_init(peer, EV_A, sockfd, NULL);
        IOContext_read_start(&peer->io, peer_io_read_cb, buffer_init_cb);
    }
    log_i("client connected to %s", peer->addrstr);

    ev_io stdin_watcher;
    ev_io_init(&stdin_watcher, stdin_read_cb, stdin_fd, EV_READ);
    ev_io_start(EV_A, &stdin_watcher);

    log_i("client connected to server");
    ev_run(EV_A, 0);

    log_i("client disconnected");
    return 0;
}

static void stdin_read_cb(EV_P, ev_io *w, int revents) {
    char buf[MESSAGE_MAX_LEN + 1];
    fgets(buf, sizeof(buf), stdin);
    Peer_write(peer, (const Byte*)buf, strlen(buf) - 1);
}

static void buffer_init_cb(IOContext *ctx, Buffer *buf) {
    Buffer_init(buf, MESSAGE_MAX_LEN);
}

static void sigint_cb(EV_P, ev_signal *w, int revents) {
    log_i("got interrupt signal (SIGINT)");
    ev_break(EV_A, EVBREAK_ALL);
}

static void peer_io_read_cb(IOContext *ctx, Buffer buf, enum IOEvent revents) {
    if (buf.filled == 0) {
        Peer_close(peer);
        ev_break(EV_A, EVBREAK_ALL);
    } else {
        size_t expected;
        if ((expected = lpt_buffer_has_shortread(buf)) > 0) {
            lpt_buffer_handle_shortread(ctx, buf, expected);
            return;
        }

        assert(buf.expected == 0);

        Buffer tmpbuf = lpt_buffer_strip_length(buf);
        Buffer_null_terminate(&tmpbuf);
        printf("> %s\n", tmpbuf.base);
    }
    Buffer_destroy(&buf);
}
