#ifndef CHATROOM_NET_NET_H
#define CHATROOM_NET_NET_H

#include <netinet/in.h>
#include <sys/socket.h>
#include <netdb.h>

typedef struct addrinfo     addrinfo;
typedef struct sockaddr     sockaddr;
typedef struct sockaddr_in  sockaddr_in;
typedef struct sockaddr_in6  sockaddr_in6;

#define NET_ADDRSTR_LEN (INET6_ADDRSTRLEN + sizeof("[]:65535"))
#define NET_PORTSTR_LEN sizeof("65535")

in_port_t net_sockaddr_port(sockaddr *sa);
void *net_sockaddr_addr(sockaddr *sa);
void net_sockaddr_to_str(sockaddr *sa, char *buf, socklen_t buf_size);
void net_inet_ntop(sockaddr *sa, char *buf, socklen_t buf_size, in_port_t *out_port);

int net_socket_create_and_connect(const char *name, const char *service);
int net_socket_create_and_bind(const char *name, const char *service);
int net_socket_close(int fd);

#endif // CHATROOM_NET_NET_H
