#include "common.c"

static int verbosity = LL_ERR;
static char *addrstr = "127.0.0.1";
static in_port_t port = 8000;

static Peer *peer = NULL;
static struct ev_loop *loop = NULL;

static void stdin_read_cb(EV_P, ev_io *w, int revents);

static void peer_io_read_cb(IOContext *ctx, Buffer buf, enum IOEvent revents);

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
    set_log_level(verbosity);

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

    peer = malloc(sizeof(*peer));
    assert(peer);
    get_peer_ready_and_start_reading(peer, EV_A, sockfd, NULL, peer_io_read_cb);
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
    if (fgets(buf, sizeof(buf), stdin) == NULL) {
        log_i("EOF");
        ev_break(EV_A, EVBREAK_ALL);
        return;
    }
    write_to_peer(peer, (const Byte*)buf, strlen(buf) - 1);
}

static void peer_io_read_cb(IOContext *ctx, Buffer buf, enum IOEvent revents) {
    if (revents & IO_CLOSED) {
        close_peer(peer);
        ev_break(EV_A, EVBREAK_ALL);
    } else if ((revents & IO_READ) && buf.filled > 0) {
        size_t expected_to_read;
        if ((expected_to_read = get_buffer_unfilled_bytes_with_length_prefix(buf)) > 0) {
            IOContext_set_unfilled_buffer(ctx, buf, expected_to_read);
            return;
        }

        assert(buf.expected == 0);

        Buffer tmpbuf = strip_buffer_length_prefix_nocopy(buf);
        null_terminate_buffer(&tmpbuf);
        printf("> %s\n", tmpbuf.base);
    }
}
