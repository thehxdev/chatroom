#include "common.c"

// Helper macro to compare a string to a command.
#define command_cmp(command, str)    strncmp((command), (str), strlen((command)))

static int verbosity = LL_ERR;
static char addrstr[NET_ADDRSTR_LEN + 1] = "0.0.0.0";
static in_port_t port = 8000;
static Allocator malloc_allocator;

// A linked list of all peers connected to the server.
static Peer peerlist;

static void server_accept_cb(EV_P, ev_io *w, int revents);
static void server_handle_message(Peer *peer, Buffer buf);
static void server_handle_command(Peer *peer, Buffer buf);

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
    set_log_level(verbosity);
    DLL_INIT(&peerlist);

    malloc_allocator = allocator_from_malloc();

    // Convert port number to string to be used inside `getaddrinfo`
    char portstr[NET_PORTSTR_LEN + 1] = { 0 };
    stbsp_snprintf(portstr, sizeof(portstr), "%d", port);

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
        return 1;
    }
    if (io_fd_set_nonblocking(sockfd) == -1) {
        log_e("failed to set socket to non-blocking mode");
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

static void peer_io_read_cb(IOContext *ctx, Buffer buf, enum IOEvent revents) {
    Peer *peer = ctx->data;

    if (revents & IO_CLOSED) {
        log_i("closing peer %s", peer->addrstr);
        DLL_REMOVE(peer);
        close_peer(peer);
        free(peer);
    } else if ((revents & IO_READ) && buf.filled > 0) {
        size_t expected_to_read;
        if ((expected_to_read = get_buffer_unfilled_bytes_with_length_prefix(buf)) > 0) {
            IOContext_set_unfilled_buffer(ctx, buf, expected_to_read);
            return;
        }

        assert(buf.expected == 0);
        Buffer tmpbuf = strip_buffer_length_prefix_nocopy(buf);

        // Strip whitespace from the end of message and null terminate it
        while (isspace(tmpbuf.base[tmpbuf.filled - 1]))
            tmpbuf.filled--;
        null_terminate_buffer(&tmpbuf);

        server_handle_message(peer, tmpbuf);
    }
}

static void server_accept_cb(EV_P, ev_io *w, int revents) {
    sockaddr paddr = { 0 };
    socklen_t paddr_len = sizeof(paddr);

    int peerfd = accept(w->fd, &paddr, &paddr_len);
    if (peerfd <= 0) {
        log_perror("accpet");
        return;
    }

    Peer *peer = malloc(sizeof(*peer));
    assert(peer);
    {
        memset(peer, 0, sizeof(*peer));
        get_peer_ready_and_start_reading(peer, EV_A, peerfd, &paddr, peer_io_read_cb);
        DLL_PUSH(&peerlist, peer);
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
        write_buffer_to_peer(other_end, buf);
    } else {
        write_string_to_peer(peer, "not connected to a peer");
    }
}

static Peer *peer_list_find(Peer *list, const char *name) {
    for (Peer *p = DLL_HEAD(list); p != DLL_SENTINEL(list); p = DLL_NEXT(p)) {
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
        do { data++; } while (isspace(*data));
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
            write_string_to_peer(peer, "short command");
            return;
        }

        if (!peer_list_find(&peerlist, cmd_data)) {
            strncpy(peer->name, cmd_data, PEER_NAME_LEN);
            write_string_to_peer(peer, "ok");
        } else {
            write_string_to_peer(peer, "name is not unique");
        }
    } else if (command_cmp(":talkto", cmd) == 0) {
        if (cmd_data == NULL) {
            write_string_to_peer(peer, "short command");
            return;
        }

        if (strcmp(cmd_data, peer->name) == 0) {
            write_string_to_peer(peer, "you cannot talk to yourself!");
            return;
        }

        if ((other_end = peer->talking_to)) {
            write_string_to_peer(other_end, "peer disconnected");
            other_end->talking_to = NULL;
        }

        if ((other_end = peer_list_find(&peerlist, cmd_data))) {
            if (!other_end->talking_to) {
                peer->talking_to = other_end;
                other_end->talking_to = peer;
                write_string_to_peer(peer, "ok");
            } else {
                write_string_to_peer(peer, "name is busy");
            }
        } else {
            write_string_to_peer(peer, "name not found");
        }
    } else if (command_cmp(":getonline", cmd) == 0) {
        StringBuilder sb = { 0 };
        string_builder_init(&sb, malloc_allocator, 256);

        string_builder_appends(&sb, "Online users: ");
        for (p = DLL_HEAD(&peerlist); p != DLL_SENTINEL(&peerlist); p = DLL_NEXT(p)) {
            if (p->talking_to == NULL && *p->name != '\0')
                string_builder_appendf(&sb, "%s, ", p->name);
        }

        write_to_peer(peer, (Byte*)string_builder_to_cstr_nocopy(&sb), sb.len);
        string_builder_destroy(&sb);
    } else if (command_cmp(":disconnect", cmd) == 0) {
        if ((other_end = peer->talking_to)) {
            peer->talking_to = NULL;
            other_end->talking_to = NULL;
            write_string_to_peer(peer, "disconnected");
            write_string_to_peer(other_end, "peer disconnected");
        } else {
            write_string_to_peer(peer, "you dont talking to anyone!");
        }
    }
}
