typedef struct addrinfo     addrinfo;
typedef struct sockaddr     sockaddr;
typedef struct sockaddr_in  sockaddr_in;
typedef struct sockaddr_in6  sockaddr_in6;

#define NET_ADDRSTR_LEN (INET6_ADDRSTRLEN + sizeof("[]:65535"))
#define NET_PORTSTR_LEN sizeof("65535")

static in_port_t net_sockaddr_port(sockaddr *sa) {
    if (sa->sa_family == AF_INET)
        return ntohs(((sockaddr_in*)sa)->sin_port);
    return ntohs(((sockaddr_in6*)sa)->sin6_port);
}

static void *net_sockaddr_addr(sockaddr *sa) {
    if (sa->sa_family == AF_INET)
        return &(((sockaddr_in*)sa)->sin_addr);
    return &(((sockaddr_in6*)sa)->sin6_addr);
}

static void net_inet_ntop(sockaddr *sa, char *buf, socklen_t buf_size, in_port_t *out_port) {
    inet_ntop(sa->sa_family, net_sockaddr_addr(sa), buf, buf_size);
    if (out_port)
        *out_port = net_sockaddr_port(sa);
}

static void net_sockaddr_to_str(sockaddr *sa, char *buf, socklen_t buf_size) {
    in_port_t port;
    net_inet_ntop(sa, buf, buf_size, &port);

    char *end = strchr(buf, 0);
    assert(end != NULL);

    uintptr_t remaining_space = (uintptr_t)end - (uintptr_t)buf;
    snprintf(end, remaining_space, ":%d", port);
}

static int net_socket_create_and_connect(const char *name, const char *service) {
    int status, fd;
    addrinfo hints = { 0 }, *res, *p;

    hints.ai_family = AF_UNSPEC;
    hints.ai_flags = AI_PASSIVE;
    hints.ai_socktype = SOCK_STREAM;

    if ((status = getaddrinfo(name, service, &hints, &res)) == -1) {
        log_e("getaddrinfo: %s", gai_strerror(status));
        return -1;
    }

    for (p = res; p != NULL; p = p->ai_next) {
        fd = socket(p->ai_family, p->ai_socktype, p->ai_protocol);
        if (fd == -1)
            continue;

        if (connect(fd, p->ai_addr, p->ai_addrlen) != -1)
            break;

        log_e("connect: %s", strerror(errno));
        log_e("connect: trying next address info");
        close(fd);
    }
    freeaddrinfo(res);

    if (p == NULL)
        return -1;
    return fd;
}

static int net_socket_create_and_bind(const char *name, const char *service) {
    int status, fd;
    addrinfo hints, *res, *p;
    int enable = 1;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_flags = AI_PASSIVE;
    hints.ai_socktype = SOCK_STREAM;

    if ((status = getaddrinfo(name, service, &hints, &res)) == -1) {
        log_e("getaddrinfo: %s", gai_strerror(status));
        return -1;
    }

    for (p = res; p != NULL; p = p->ai_next) {
        fd = socket(p->ai_family, p->ai_socktype, p->ai_protocol);
        if (fd == -1) {
            log_d("socket: %s", strerror(errno));
            log_d("socket: trying next address info");
            continue;
        }

        setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &enable, sizeof(enable));

        if (bind(fd, p->ai_addr, p->ai_addrlen) != -1)
            break;

        log_d("bind: %s", strerror(errno));
        log_d("bind: trying next address info");
        close(fd);
    }
    freeaddrinfo(res);

    if (p == NULL) {
        return -1;
    }
    return fd;
}

static int net_socket_close(int fd) {
    return close(fd);
}
