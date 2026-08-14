#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <getopt.h>
#include <ctype.h>
#include <netinet/in.h>

#include <ev.h>

#include "base/xmalloc.h"
#include "base/string_builder.h"
#include "core/list.h"
#include "core/log.h"
#include "base/base.h"
#include "io/buffer.h"
#include "io/io.h"
#include "lpt.h"
#include "net/net.h"
#include "net/peer.h"

#include "common.c"

// Helper macro to compare a string to a command.
#define command_cmp(command, str)    strncmp((command), (str), strlen((command)))

static int verbosity = LL_ERR;
static char addrstr[NET_ADDRSTR_LEN + 1] = "0.0.0.0";
static in_port_t port = 8000;

// A linked list of all peers connected to the server.
static Peer peerlist;

static void server_accept_cb(EV_P, ev_io *w, int revents);
static void server_handle_message(Peer *peer, Buffer buf);
static void server_handle_command(Peer *peer, Buffer buf);
static void sigint_cb(EV_P, ev_signal *w, int revents);

static void usage(void) {
    fprintf(stderr, "Usage: server [-v] [-l <listen addr>] [-p <port>]\n");
}

int main(int argc, char *argv[]) {
    char opt;
    while ((opt = getopt(argc, argv, ":l:p:vh")) != -1) {
        switch (opt) {
            case 'l':
                strncpy(addrstr, optarg, sizeof(addrstr) - 1);
                break;

            case 'p':
                port = atoi(optarg);
                break;

            case 'v':
                verbosity++;
                break;

            case 'h':
                usage();
                exit(EXIT_FAILURE);
                break;
        }
    }
    log_level_set(verbosity);
    list_init(&peerlist);

    // Convert port number to string to be used inside `getaddrinfo`
    char portstr[NET_PORTSTR_LEN + 1] = { 0 };
    snprintf(portstr, sizeof(portstr), "%d", port);

    log_d(
        "trying to create and bind a socket to %s name and %s service",
        addrstr, portstr
    );

    int sockfd = net_socket_create_and_bind(addrstr, portstr);
    if (sockfd == -1) {
        log_perror("socket create/bind");
        return 1;
    }
    if (listen(sockfd, 128) == -1) {
        log_perror("listen");
        net_socket_close(sockfd);
        return 1;
    }
    if (io_fd_set_nonblocking(sockfd) == -1) {
        log_e("failed to set socket to non-blocking mode");
        net_socket_close(sockfd);
        return 1;
    }

    // Convert bind address of server's socket and update the `addrstr` and
    // `port` values.
    {
        sockaddr_in bind_addr = { 0 };
        socklen_t bind_addrlen = sizeof(bind_addr);
        getsockname(sockfd, (sockaddr*)&bind_addr, &bind_addrlen);
        net_inet_ntop((sockaddr*)&bind_addr, addrstr, sizeof(addrstr), &port);
    }

    struct ev_loop *loop = EV_DEFAULT;

    ev_signal sigint_watcher = { 0 };
    ev_signal_init(&sigint_watcher, sigint_cb, SIGINT);
    ev_signal_start(EV_A, &sigint_watcher);

    ev_io server_watcher = { 0 };

    ev_io_init(&server_watcher, server_accept_cb, sockfd, EV_READ);
    ev_io_start(EV_A, &server_watcher);

    log_i("server listening on %s:%d", addrstr, port);
    ev_run(loop, 0);

    log_i("server shutdown");
    net_socket_close(sockfd);
    return 0;
}

static void sigint_cb(EV_P, ev_signal *w, int revents) {
    // If SIGINT is received stop the event loop and stop the server
    log_i("got interrupt signal (SIGINT)");
    ev_break(loop, EVBREAK_ALL);
}

static void peer_io_read_cb(IOContext *ctx, Buffer buf, enum IOEvent revents) {
    Peer *peer = ctx->data;
    if (buf.filled == 0) {
        list_remove(peer);
        log_i("peer %s closed", peer->addrstr);
        Peer_close(peer);
    } else {
        size_t expected;
        if ((expected = lpt_buffer_has_shortread(buf)) > 0) {
            lpt_buffer_handle_shortread(ctx, buf, expected);
            return;
        }

        assert(buf.expected == 0);
        Buffer tmpbuf = lpt_buffer_strip_length(buf);

        // Strip whitespace from the end of message and null terminate it
        while (isspace(tmpbuf.base[tmpbuf.filled - 1]))
            tmpbuf.filled--;
        Buffer_null_terminate(&tmpbuf);

        server_handle_message(peer, tmpbuf);
    }
    Buffer_destroy(&buf);
}

static void buffer_init_cb(IOContext *ctx, Buffer *buf) {
    Buffer_init(buf, MESSAGE_MAX_LEN);
}

static void server_accept_cb(EV_P, ev_io *w, int revents) {
    sockaddr paddr = { 0 };
    socklen_t paddr_len = sizeof(paddr);

    int peerfd = accept(w->fd, &paddr, &paddr_len);
    if (peerfd <= 0) {
        log_perror("accpet");
        return;
    }

    Peer *peer = xmalloc(sizeof(*peer));
    assert(peer);
    {
        Peer_init(peer, EV_A, peerfd, &paddr);
        IOContext_read_start(&peer->io, peer_io_read_cb, buffer_init_cb);
        list_insert_tail(&peerlist, peer);
    }

    log_i("accepted peer %s", peer->addrstr);
}

static void server_handle_message(Peer *peer, Buffer buf) {
    Peer *other_end;
    if (buf.base[0] == ':') {
        server_handle_command(peer, buf);
        return;
    }

    if ((other_end = peer->talking_to)) {
        Peer_write_buf(other_end, buf);
    } else {
        Peer_write_str(peer, "not connected to a peer");
    }
}

static Peer *peer_list_find(Peer *list, const char *name) {
    for (
            Peer *p = list_head(list);
            p != list_sentinel(list);
            p = p->next
        )
    {
        if (strcmp(p->name, name) == 0)
            return p;
    }
    return NULL;
}

static void server_tokenize_command(const char *msg, char **cmd, char **cmd_data) {
    *cmd = (char*)msg;

    char *data = strchr(msg, ' ');
    if (data != NULL) {
        *data = 0;

        // Skip any whitespace between command and it's data
        do {
            data++;
        } while (isspace(*data));
        *cmd_data = data;
    } else {
        *cmd_data = NULL;
    }
}

static void server_handle_command(Peer *peer, Buffer buf) {
    Peer *other_end, *p;
    char *cmd, *cmd_data;
    server_tokenize_command((const char*) buf.base, &cmd, &cmd_data);

    log_d("cmd: '%s' | cmd_data: '%s'", cmd, cmd_data);
    if (command_cmp(":setname", cmd) == 0) {
        if (cmd_data == NULL) {
            Peer_write_str(peer, "short command");
            return;
        }

        if (!peer_list_find(&peerlist, cmd_data)) {
            strncpy(peer->name, cmd_data, sizeof(peer->name));
            Peer_write_str(peer, "ok");
        } else {
            Peer_write_str(peer, "name is not unique");
        }
    } else if (command_cmp(":talkto", cmd) == 0) {
        if (cmd_data == NULL) {
            Peer_write_str(peer, "short command");
            return;
        }

        if (strcmp(cmd_data, peer->name) == 0) {
            Peer_write_str(peer, "you cannot talk to yourself!");
            return;
        }

        if ((other_end = peer->talking_to)) {
            Peer_write_str(other_end, "peer disconnected");
            other_end->talking_to = NULL;
        }

        if ((other_end = peer_list_find(&peerlist, cmd_data))) {
            if (!other_end->talking_to) {
                peer->talking_to = other_end;
                other_end->talking_to = peer;
                Peer_write_str(peer, "ok");
            } else {
                Peer_write_str(peer, "name is busy");
            }
        } else {
            Peer_write_str(peer, "name not found");
        }
    } else if (command_cmp(":getonline", cmd) == 0) {
        StringBuilder sb = { 0 };
        StringBuilder_init(&sb, 256);

        StringBuilder_appends(&sb, "Online users: ");
        for (
                p = list_head(&peerlist);
                p != list_sentinel(&peerlist);
                p = p->next
            )
        {
            if (p->talking_to == NULL && *p->name != '\0')
                StringBuilder_appendf(&sb, "%s, ", p->name);
        }

        Peer_write(peer, (const Byte*)sb.buf, sb.filled);
        StringBuilder_destroy(&sb);
    } else if (command_cmp(":disconnect", cmd) == 0) {
        if ((other_end = peer->talking_to)) {
            peer->talking_to = NULL;
            other_end->talking_to = NULL;
            Peer_write_str(peer, "disconnected");
            Peer_write_str(other_end, "peer disconnected");
        } else {
            Peer_write_str(peer, "you dont talking to anyone!");
        }
    }
}
