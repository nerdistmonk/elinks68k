/* BSD socket interface for 68k Mac OS (src/osdep/macos/include/sys/socket.h
 * and friends). The socket calls fail until Open Transport support (M5);
 * the IPv4 address conversions are complete. */

#include <errno.h>
#include <stdio.h>
#include <string.h>

#include <arpa/inet.h>
#include <netdb.h>
#include <sys/socket.h>

int h_errno;

int
socket(int domain, int type, int protocol)
{
	errno = ENETDOWN;
	return -1;
}

int
connect(int fd, const struct sockaddr *addr, socklen_t len)
{
	errno = EBADF;
	return -1;
}

int
bind(int fd, const struct sockaddr *addr, socklen_t len)
{
	errno = EBADF;
	return -1;
}

int
listen(int fd, int backlog)
{
	errno = EBADF;
	return -1;
}

int
accept(int fd, struct sockaddr *addr, socklen_t *len)
{
	errno = EBADF;
	return -1;
}

int
getsockname(int fd, struct sockaddr *addr, socklen_t *len)
{
	errno = EBADF;
	return -1;
}

int
getpeername(int fd, struct sockaddr *addr, socklen_t *len)
{
	errno = EBADF;
	return -1;
}

int
getsockopt(int fd, int level, int name, void *value, socklen_t *len)
{
	errno = EBADF;
	return -1;
}

int
setsockopt(int fd, int level, int name, const void *value, socklen_t len)
{
	errno = EBADF;
	return -1;
}

ssize_t
send(int fd, const void *buf, size_t len, int flags)
{
	errno = EBADF;
	return -1;
}

ssize_t
recv(int fd, void *buf, size_t len, int flags)
{
	errno = EBADF;
	return -1;
}

int
shutdown(int fd, int how)
{
	errno = EBADF;
	return -1;
}

struct hostent *
gethostbyname(const char *name)
{
	h_errno = NO_RECOVERY;
	return NULL;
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
