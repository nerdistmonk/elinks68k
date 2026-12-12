/* BSD socket interface for 68k Mac OS (src/osdep/macos/include/sys/socket.h
 * and friends): IPv4 TCP sockets on Open Transport (ot.c), which are
 * descriptors of vfd.c, so read(), write(), close() and select() work on
 * them. Also the IPv4 address conversions and name lookups. */

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>

#include "osdep/macos/macintern.h"
#include "osdep/macos/macos.h"

int h_errno;

int
socket(int domain, int type, int protocol)
{
	void *sock;
	int fd, err;

	if (domain != AF_INET) {
		errno = EAFNOSUPPORT;
		return -1;
	}
	if (type != SOCK_STREAM || (protocol && protocol != IPPROTO_TCP)) {
		errno = EPROTONOSUPPORT;
		return -1;
	}
	fd = mac_fd_alloc(MAC_FD_SOCKET);
	if (fd < 0) return -1;
	sock = mac_sock_open(&err);
	if (!sock) {
		close(fd);
		errno = err;
		return -1;
	}
	mac_fd_set_socket(fd, sock);
	return fd;
}

int
connect(int fd, const struct sockaddr *addr, socklen_t len)
{
	const struct sockaddr_in *sin = (const struct sockaddr_in *) addr;
	void *sock = mac_fd_socket(fd);
	int err;

	if (!sock) return -1;
	if (len < sizeof(*sin) || sin->sin_family != AF_INET) {
		errno = EAFNOSUPPORT;
		return -1;
	}
	err = mac_sock_connect(sock, sin->sin_addr.s_addr, sin->sin_port);
	if (err) {
		errno = err;
		return -1;
	}
	return 0;
}

/* Listening sockets are not supported (only active FTP would use them). */
int
bind(int fd, const struct sockaddr *addr, socklen_t len)
{
	if (!mac_fd_socket(fd)) return -1;
	errno = EOPNOTSUPP;
	return -1;
}

int
listen(int fd, int backlog)
{
	if (!mac_fd_socket(fd)) return -1;
	errno = EOPNOTSUPP;
	return -1;
}

int
accept(int fd, struct sockaddr *addr, socklen_t *len)
{
	if (!mac_fd_socket(fd)) return -1;
	errno = EOPNOTSUPP;
	return -1;
}

static int
put_addr(struct sockaddr *addr, socklen_t *len, unsigned long ip, unsigned short port)
{
	struct sockaddr_in sin;

	memset(&sin, 0, sizeof(sin));
	sin.sin_family = AF_INET;
	sin.sin_port = port;
	sin.sin_addr.s_addr = ip;
	memcpy(addr, &sin, *len < sizeof(sin) ? *len : sizeof(sin));
	*len = sizeof(sin);
	return 0;
}

int
getsockname(int fd, struct sockaddr *addr, socklen_t *len)
{
	void *sock = mac_fd_socket(fd);
	unsigned long ip;
	unsigned short port;
	int err;

	if (!sock) return -1;
	err = mac_sock_local(sock, &ip, &port);
	if (err) {
		errno = err;
		return -1;
	}
	return put_addr(addr, len, ip, port);
}

int
getpeername(int fd, struct sockaddr *addr, socklen_t *len)
{
	void *sock = mac_fd_socket(fd);
	unsigned long ip;
	unsigned short port;
	int err;

	if (!sock) return -1;
	err = mac_sock_peer(sock, &ip, &port);
	if (err) {
		errno = err;
		return -1;
	}
	return put_addr(addr, len, ip, port);
}

int
getsockopt(int fd, int level, int name, void *value, socklen_t *len)
{
	void *sock = mac_fd_socket(fd);
	int v;

	if (!sock) return -1;
	if (level != SOL_SOCKET || name != SO_ERROR || *len < sizeof(int)) {
		errno = ENOPROTOOPT;
		return -1;
	}
	v = mac_sock_error(sock);
	if (v == EINPROGRESS) v = 0;
	memcpy(value, &v, sizeof(v));
	*len = sizeof(v);
	return 0;
}

int
setsockopt(int fd, int level, int name, const void *value, socklen_t len)
{
	/* Accepted and ignored: Open Transport's defaults are used. */
	return mac_fd_socket(fd) ? 0 : -1;
}

ssize_t
send(int fd, const void *buf, size_t len, int flags)
{
	return write(fd, buf, len);
}

ssize_t
recv(int fd, void *buf, size_t len, int flags)
{
	return read(fd, buf, len);
}

int
shutdown(int fd, int how)
{
	void *sock = mac_fd_socket(fd);
	int err;

	if (!sock) return -1;
	err = mac_sock_shutdown(sock, how);
	if (err) {
		errno = err;
		return -1;
	}
	return 0;
}

/* Name lookups */

#define MAX_ADDRS 10

struct hostent *
gethostbyname(const char *name)
{
	static unsigned long addrs[MAX_ADDRS];
	static char *addr_list[MAX_ADDRS + 1];
	static char *no_aliases[1];
	static char host[256];
	static struct hostent he;
	int i, n;

	n = mac_dns_lookup(name, addrs, MAX_ADDRS);
	if (n <= 0) {
		h_errno = HOST_NOT_FOUND;
		return NULL;
	}
	for (i = 0; i < n; i++) addr_list[i] = (char *) &addrs[i];
	addr_list[n] = NULL;
	snprintf(host, sizeof(host), "%s", name);
	he.h_name = host;
	he.h_aliases = no_aliases;
	he.h_addrtype = AF_INET;
	he.h_length = sizeof(addrs[0]);
	he.h_addr_list = addr_list;
	return &he;
}

/* The answer of an asynchronous lookup is written into the pipe in the
 * form network/dns.c's async_dns_reader() reads: the number of addresses,
 * then one struct sockaddr_storage each. No answer means failure. */
static void
lookup_done(void *ctx, const unsigned long *addrs, int n)
{
	int fd = (int) (long) ctx;
	int i;

	if (n > 0 && write(fd, &n, sizeof(n)) == sizeof(n)) {
		for (i = 0; i < n; i++) {
			struct sockaddr_storage ss;
			struct sockaddr_in *sin = (struct sockaddr_in *) &ss;

			memset(&ss, 0, sizeof(ss));
			sin->sin_family = AF_INET;
			sin->sin_addr.s_addr = addrs[i];
			if (write(fd, &ss, sizeof(ss)) != sizeof(ss)) break;
		}
	}
	close(fd);
}

int
mac_start_dns_lookup(const char *name)
{
	int p[2];
	int err;

	if (pipe(p)) return -1;
	err = mac_dns_start(name, lookup_done, (void *) (long) p[1]);
	if (err) {
		close(p[0]);
		close(p[1]);
		errno = err;
		return -1;
	}
	return p[0];
}

/* Parses an IPv4 address. @strict allows only four decimal parts
 * (inet_pton); otherwise the inet_aton forms (1 to 4 parts, octal and
 * hexadecimal) are accepted. */
static int
parse_ipv4(const char *cp, int strict, in_addr_t *out)
{
	unsigned long parts[4];
	int n = 0;

	for (;;) {
		unsigned long v = 0;
		int base = 10, digits = 0;

		if (!strict && cp[0] == '0') {
			if (cp[1] == 'x' || cp[1] == 'X') {
				base = 16;
				cp += 2;
			} else {
				base = 8;
			}
		}
		for (;; cp++) {
			int d;

			if (*cp >= '0' && *cp <= '9') d = *cp - '0';
			else if (base == 16 && *cp >= 'a' && *cp <= 'f') d = *cp - 'a' + 10;
			else if (base == 16 && *cp >= 'A' && *cp <= 'F') d = *cp - 'A' + 10;
			else break;
			if (d >= base) return 0;
			v = v * base + d;
			if (v > 0xFFFFFFFFUL) return 0;
			digits++;
		}
		if (!digits && base != 8) return 0;
		if (strict && (v > 255 || digits > 3)) return 0;
		if (n == 4) return 0;
		parts[n++] = v;
		if (*cp != '.') break;
		cp++;
	}
	if (*cp) return 0;
	if (strict && n != 4) return 0;

	switch (n) {
	case 1:
		*out = parts[0];
		break;
	case 2:
		if (parts[0] > 255 || parts[1] > 0xFFFFFF) return 0;
		*out = (parts[0] << 24) | parts[1];
		break;
	case 3:
		if (parts[0] > 255 || parts[1] > 255 || parts[2] > 0xFFFF) return 0;
		*out = (parts[0] << 24) | (parts[1] << 16) | parts[2];
		break;
	default:
		if (parts[0] > 255 || parts[1] > 255 || parts[2] > 255 || parts[3] > 255)
			return 0;
		*out = (parts[0] << 24) | (parts[1] << 16) | (parts[2] << 8) | parts[3];
		break;
	}
	return 1;
}

int
inet_aton(const char *cp, struct in_addr *addr)
{
	in_addr_t a;

	if (!parse_ipv4(cp, 0, &a)) return 0;
	if (addr) addr->s_addr = htonl(a);
	return 1;
}

in_addr_t
inet_addr(const char *cp)
{
	in_addr_t a;

	return parse_ipv4(cp, 0, &a) ? htonl(a) : INADDR_NONE;
}

char *
inet_ntoa(struct in_addr addr)
{
	static char buf[INET_ADDRSTRLEN];

	return (char *) inet_ntop(AF_INET, &addr, buf, sizeof(buf));
}

int
inet_pton(int af, const char *src, void *dst)
{
	in_addr_t a;

	if (af != AF_INET) {
		errno = EAFNOSUPPORT;
		return -1;
	}
	if (!parse_ipv4(src, 1, &a)) return 0;
	a = htonl(a);
	memcpy(dst, &a, sizeof(a));
	return 1;
}

const char *
inet_ntop(int af, const void *src, char *dst, socklen_t size)
{
	const unsigned char *b = src;
	char buf[INET_ADDRSTRLEN];

	if (af != AF_INET) {
		errno = EAFNOSUPPORT;
		return NULL;
	}
	snprintf(buf, sizeof(buf), "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
	if (strlen(buf) >= size) {
		errno = ENOSPC;
		return NULL;
	}
	strcpy(dst, buf);
	return dst;
}
