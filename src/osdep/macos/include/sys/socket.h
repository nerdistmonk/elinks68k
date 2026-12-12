#ifndef ELINKS_MACOS_SYS_SOCKET_H
#define ELINKS_MACOS_SYS_SOCKET_H

/* BSD socket interface for 68k Mac OS, implemented in src/osdep/macos.
 * IPv4 stream sockets only. */

#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef unsigned int socklen_t;
typedef unsigned short sa_family_t;

struct sockaddr {
	sa_family_t sa_family;
	char sa_data[14];
};

struct sockaddr_storage {
	sa_family_t ss_family;
	char ss_pad[126];
} __attribute__((aligned(4)));

#define AF_UNSPEC	0
#define AF_INET		2
#define PF_UNSPEC	AF_UNSPEC
#define PF_INET		AF_INET

#define SOCK_STREAM	1
#define SOCK_DGRAM	2

#define SOL_SOCKET	0xffff
#define SO_REUSEADDR	0x0004
#define SO_KEEPALIVE	0x0008
#define SO_ERROR	0x1007

#define SHUT_RD		0
#define SHUT_WR		1
#define SHUT_RDWR	2

int socket(int domain, int type, int protocol);
int connect(int fd, const struct sockaddr *addr, socklen_t len);
int bind(int fd, const struct sockaddr *addr, socklen_t len);
int listen(int fd, int backlog);
int accept(int fd, struct sockaddr *addr, socklen_t *len);
int getsockname(int fd, struct sockaddr *addr, socklen_t *len);
int getpeername(int fd, struct sockaddr *addr, socklen_t *len);
int getsockopt(int fd, int level, int name, void *value, socklen_t *len);
int setsockopt(int fd, int level, int name, const void *value, socklen_t len);
ssize_t send(int fd, const void *buf, size_t len, int flags);
ssize_t recv(int fd, void *buf, size_t len, int flags);
int shutdown(int fd, int how);

#ifdef __cplusplus
}
#endif

#endif
