#ifndef ELINKS_MACOS_NETINET_IN_H
#define ELINKS_MACOS_NETINET_IN_H

#include <stdint.h>
#include <sys/socket.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef uint32_t in_addr_t;
typedef uint16_t in_port_t;

struct in_addr {
	in_addr_t s_addr;
};

struct sockaddr_in {
	sa_family_t sin_family;
	in_port_t sin_port;
	struct in_addr sin_addr;
	char sin_zero[8];
};

#define IPPROTO_IP	0
#define IPPROTO_TCP	6
#define IPPROTO_UDP	17

#define INADDR_ANY		((in_addr_t) 0x00000000)
#define INADDR_LOOPBACK		((in_addr_t) 0x7f000001)
#define INADDR_NONE		((in_addr_t) 0xffffffff)

#define INET_ADDRSTRLEN	16
#define IN_LOOPBACKNET	127

/* The 68k is big-endian: network byte order is host byte order. */
#define htons(x)	((uint16_t) (x))
#define ntohs(x)	((uint16_t) (x))
#define htonl(x)	((uint32_t) (x))
#define ntohl(x)	((uint32_t) (x))

#ifdef __cplusplus
}
#endif

#endif
