/* File descriptors for 68k Mac OS: the console (the ELinks window), pipes
 * between parts of ELinks, and files. Replaces the descriptor syscalls of
 * Retro68's runtime, so newlib's stdio uses them too, and provides pipe()
 * and select(). select() is where Mac OS events are handled. */

#include <errno.h>
#include <fcntl.h>
#include <reent.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#include <Files.h>
#include <OSUtils.h>

#include "osdep/macos/macintern.h"

struct mac_pipe {
	char *buf;
	size_t size;	/* allocated */
	size_t start;	/* first unread byte */
	size_t len;	/* unread bytes */
	int readers;
	int writers;
};

struct mac_fd {
	enum mac_fd_kind kind;
	void *sock;		/* MAC_FD_SOCKET: the ot.c socket */
	short refnum;		/* MAC_FD_FILE */
	unsigned int append:1;	/* MAC_FD_FILE */
	struct mac_pipe *pipe;	/* MAC_FD_PIPE_* */
	int flags;		/* open() and fcntl F_SETFL flags */
};

/* 0, 1 and 2 are the window, as stdin, stdout and stderr. */
static struct mac_fd fds[FD_SETSIZE] = {
	[0] = { .kind = MAC_FD_CONSOLE_IN, .flags = O_RDONLY },
	[1] = { .kind = MAC_FD_CONSOLE_OUT, .flags = O_WRONLY },
	[2] = { .kind = MAC_FD_CONSOLE_OUT, .flags = O_WRONLY },
};

/* Keyboard input waiting to be read from the console. */
static struct mac_pipe console_in;

static struct mac_fd *
get_fd(int fd)
{
	if (fd < 0 || fd >= FD_SETSIZE || fds[fd].kind == MAC_FD_FREE) {
		errno = EBADF;
		return NULL;
	}
	return &fds[fd];
}

int
mac_fd_alloc(enum mac_fd_kind kind)
{
	int fd;

	for (fd = 0; fd < FD_SETSIZE; fd++) {
		if (fds[fd].kind == MAC_FD_FREE) {
			memset(&fds[fd], 0, sizeof(fds[fd]));
			fds[fd].kind = kind;
			return fd;
		}
	}
	errno = EMFILE;
	return -1;
}

void
mac_fd_set_file(int fd, short refnum, int flags)
{
	fds[fd].refnum = refnum;
	fds[fd].flags = flags & (O_ACCMODE | O_APPEND);
	fds[fd].append = !!(flags & O_APPEND);
}

void
mac_fd_set_socket(int fd, void *sock)
{
	fds[fd].sock = sock;
	fds[fd].flags = O_RDWR;
}

void *
mac_fd_socket(int fd)
{
	struct mac_fd *f = get_fd(fd);

	if (!f) return NULL;
	if (f->kind != MAC_FD_SOCKET) {
		errno = ENOTSOCK;
		return NULL;
	}
	return f->sock;
}

/* Pipes */

static int
pipe_put(struct mac_pipe *p, const char *data, size_t len)
{
	if (p->start + p->len + len > p->size) {
		if (p->start) {
			memmove(p->buf, p->buf + p->start, p->len);
			p->start = 0;
		}
		if (p->len + len > p->size) {
			size_t size = p->size ? p->size : 1024;
			char *buf;

			while (size < p->len + len) size *= 2;
			buf = realloc(p->buf, size);
			if (!buf) {
				errno = ENOMEM;
				return -1;
			}
			p->buf = buf;
			p->size = size;
		}
	}
	memcpy(p->buf + p->start + p->len, data, len);
	p->len += len;
	return 0;
}

static size_t
pipe_get(struct mac_pipe *p, char *data, size_t len)
{
	if (len > p->len) len = p->len;
	memcpy(data, p->buf + p->start, len);
	p->start += len;
	p->len -= len;
	if (!p->len) p->start = 0;
	return len;
}

int
pipe(int fd[2])
{
	struct mac_pipe *p = calloc(1, sizeof(*p));
	int r, w;

	if (!p) {
		errno = ENOMEM;
		return -1;
	}
	r = mac_fd_alloc(MAC_FD_PIPE_READ);
	if (r < 0) {
		free(p);
		return -1;
	}
	w = mac_fd_alloc(MAC_FD_PIPE_WRITE);
	if (w < 0) {
		fds[r].kind = MAC_FD_FREE;
		free(p);
		return -1;
	}
	fds[r].pipe = fds[w].pipe = p;
	fds[r].flags = O_RDONLY;
	fds[w].flags = O_WRONLY;
	p->readers = p->writers = 1;
	fd[0] = r;
	fd[1] = w;
	return 0;
}

void
mac_console_input(const char *data, int len)
{
	if (len > 0) pipe_put(&console_in, data, len);
}

/* Descriptor syscalls used by newlib */

ssize_t
_read_r(struct _reent *reent, int fd, void *buf, size_t count)
{
	struct mac_fd *f = get_fd(fd);
	long n;
	OSErr err;

	if (!f) {
		reent->_errno = EBADF;
		return -1;
	}

	switch (f->kind) {
	case MAC_FD_CONSOLE_IN:
		if (!console_in.len) {
			reent->_errno = EAGAIN;
			return -1;
		}
		return pipe_get(&console_in, buf, count);

	case MAC_FD_PIPE_READ:
		if (!f->pipe->len) {
			if (!f->pipe->writers) return 0;
			reent->_errno = EAGAIN;
			return -1;
		}
		return pipe_get(f->pipe, buf, count);

	case MAC_FD_SOCKET:
		n = mac_sock_read(f->sock, buf, count);
		if (n < 0) {
			reent->_errno = -n;
			return -1;
		}
		return n;

	case MAC_FD_FILE:
		n = count;
		err = FSRead(f->refnum, &n, buf);
		if (err != noErr && err != eofErr) {
			reent->_errno = mac_errno(err);
			return -1;
		}
		return n;

	default:
		reent->_errno = EBADF;
		return -1;
	}
}

ssize_t
_write_r(struct _reent *reent, int fd, const void *buf, size_t count)
{
	struct mac_fd *f = get_fd(fd);
	long n;
	OSErr err;

	if (!f) {
		reent->_errno = EBADF;
		return -1;
	}

	switch (f->kind) {
	case MAC_FD_CONSOLE_OUT:
		mac_console_output(buf, count);
		return count;

	case MAC_FD_PIPE_WRITE:
		if (!f->pipe->readers) {
			reent->_errno = EPIPE;
			return -1;
		}
		if (pipe_put(f->pipe, buf, count)) {
			reent->_errno = ENOMEM;
			return -1;
		}
		return count;

	case MAC_FD_SOCKET:
		n = mac_sock_write(f->sock, buf, count);
		if (n < 0) {
			reent->_errno = -n;
			return -1;
		}
		return n;

	case MAC_FD_FILE:
		if (f->append) {
			err = SetFPos(f->refnum, fsFromLEOF, 0);
			if (err != noErr) {
				reent->_errno = mac_errno(err);
				return -1;
			}
		}
		n = count;
		err = FSWrite(f->refnum, &n, buf);
		if (err != noErr) {
			reent->_errno = mac_errno(err);
			return -1;
		}
		return n;

	default:
		reent->_errno = EBADF;
		return -1;
	}
}

int
_close_r(struct _reent *reent, int fd)
{
	struct mac_fd *f = get_fd(fd);
	short vrefnum;
	OSErr err = noErr;

	if (!f) {
		reent->_errno = EBADF;
		return -1;
	}

	switch (f->kind) {
	case MAC_FD_PIPE_READ:
	case MAC_FD_PIPE_WRITE:
		if (f->kind == MAC_FD_PIPE_READ)
			f->pipe->readers--;
		else
			f->pipe->writers--;
		if (!f->pipe->readers && !f->pipe->writers) {
			free(f->pipe->buf);
			free(f->pipe);
		}
		break;

	case MAC_FD_SOCKET:
		mac_sock_close(f->sock);
		break;

	case MAC_FD_FILE:
		if (GetVRefNum(f->refnum, &vrefnum) != noErr) vrefnum = 0;
		err = FSClose(f->refnum);
		if (vrefnum) FlushVol(NULL, vrefnum);
		break;

	default:
		/* The console stays usable. */
		return 0;
	}

	memset(f, 0, sizeof(*f));
	if (err != noErr) {
		reent->_errno = mac_errno(err);
		return -1;
	}
	return 0;
}

off_t
_lseek_r(struct _reent *reent, int fd, off_t offset, int whence)
{
	struct mac_fd *f = get_fd(fd);
	short mode;
	long pos;
	OSErr err;

	if (!f) {
		reent->_errno = EBADF;
		return -1;
	}
	if (f->kind != MAC_FD_FILE) {
		reent->_errno = ESPIPE;
		return -1;
	}

	switch (whence) {
	case SEEK_SET: mode = fsFromStart; break;
	case SEEK_CUR: mode = fsFromMark; break;
	case SEEK_END: mode = fsFromLEOF; break;
	default:
		reent->_errno = EINVAL;
		return -1;
	}

	err = SetFPos(f->refnum, mode, offset);
	if (err == noErr) err = GetFPos(f->refnum, &pos);
	if (err != noErr) {
		reent->_errno = (err == eofErr || err == posErr) ? EINVAL : mac_errno(err);
		return -1;
	}
	return pos;
}

int
_fstat_r(struct _reent *reent, int fd, struct stat *st)
{
	struct mac_fd *f = get_fd(fd);
	FCBPBRec fcb;
	CInfoPBRec cat;
	Str63 name;
	long eof;
	OSErr err;

	if (!f) {
		reent->_errno = EBADF;
		return -1;
	}

	memset(st, 0, sizeof(*st));
	st->st_nlink = 1;

	switch (f->kind) {
	case MAC_FD_CONSOLE_IN:
	case MAC_FD_CONSOLE_OUT:
		st->st_mode = S_IFCHR | 0600;
		return 0;

	case MAC_FD_PIPE_READ:
	case MAC_FD_PIPE_WRITE:
		st->st_mode = S_IFIFO | 0600;
		return 0;

	case MAC_FD_SOCKET:
		st->st_mode = S_IFSOCK | 0600;
		return 0;

	case MAC_FD_FILE:
		err = GetEOF(f->refnum, &eof);
		if (err != noErr) {
			reent->_errno = mac_errno(err);
			return -1;
		}
		st->st_mode = S_IFREG | 0644;
		st->st_size = eof;

		memset(&fcb, 0, sizeof(fcb));
		fcb.ioRefNum = f->refnum;
		fcb.ioNamePtr = name;
		if (PBGetFCBInfoSync(&fcb) == noErr) {
			memset(&cat, 0, sizeof(cat));
			cat.hFileInfo.ioNamePtr = name;
			cat.hFileInfo.ioVRefNum = fcb.ioFCBVRefNum;
			cat.hFileInfo.ioDirID = fcb.ioFCBParID;
			if (PBGetCatInfoSync(&cat) == noErr) {
				st->st_mtime = mac_time_to_unix(cat.hFileInfo.ioFlMdDat);
				st->st_ctime = mac_time_to_unix(cat.hFileInfo.ioFlCrDat);
				st->st_atime = st->st_mtime;
				st->st_ino = cat.hFileInfo.ioDirID;
			}
			st->st_dev = fcb.ioFCBVRefNum;
		}
		return 0;

	default:
		reent->_errno = EBADF;
		return -1;
	}
}

int
_isatty_r(struct _reent *reent, int fd)
{
	struct mac_fd *f = get_fd(fd);

	if (!f) {
		reent->_errno = EBADF;
		return 0;
	}
	if (f->kind == MAC_FD_CONSOLE_IN || f->kind == MAC_FD_CONSOLE_OUT)
		return 1;
	reent->_errno = ENOTTY;
	return 0;
}

int
_fcntl_r(struct _reent *reent, int fd, int cmd, int arg)
{
	struct mac_fd *f = get_fd(fd);

	if (!f) {
		reent->_errno = EBADF;
		return -1;
	}

	switch (cmd) {
	case F_GETFL:
		return f->flags;
	case F_SETFL:
		/* Every descriptor already behaves as non-blocking. The
		 * access mode cannot be changed. */
		f->flags = (f->flags & O_ACCMODE) | (arg & ~O_ACCMODE);
		f->append = !!(f->flags & O_APPEND);
		return 0;
	case F_GETFD:
	case F_SETFD:
		return 0;
	default:
		reent->_errno = EINVAL;
		return -1;
	}
}

/* select() */

static int
fd_readable(int fd)
{
	struct mac_fd *f = &fds[fd];

	switch (f->kind) {
	case MAC_FD_CONSOLE_IN: return console_in.len > 0;
	case MAC_FD_PIPE_READ: return f->pipe->len > 0 || !f->pipe->writers;
	case MAC_FD_SOCKET: return mac_sock_readable(f->sock);
	case MAC_FD_FILE: return 1;
	default: return 0;
	}
}

static int
fd_writable(int fd)
{
	switch (fds[fd].kind) {
	case MAC_FD_CONSOLE_OUT:
	case MAC_FD_PIPE_WRITE:
	case MAC_FD_FILE:
		return 1;
	case MAC_FD_SOCKET:
		return mac_sock_writable(fds[fd].sock);
	default:
		return 0;
	}
}

int
select(int nfds, fd_set *rfds, fd_set *wfds, fd_set *efds, struct timeval *timeout)
{
	unsigned long deadline = 0;
	int fd;

	if (nfds < 0 || nfds > FD_SETSIZE) {
		errno = EINVAL;
		return -1;
	}
	for (fd = 0; fd < nfds; fd++) {
		if (fds[fd].kind == MAC_FD_FREE
		    && ((rfds && FD_ISSET(fd, rfds))
			|| (wfds && FD_ISSET(fd, wfds))
			|| (efds && FD_ISSET(fd, efds)))) {
			errno = EBADF;
			return -1;
		}
	}

	if (timeout) {
		unsigned long ticks = timeout->tv_sec * 60
				      + (timeout->tv_usec * 60 + 999999) / 1000000;

		deadline = TickCount() + ticks;
	}

	for (;;) {
		fd_set r, w;
		int ready = 0;
		int wake;
		long sleep;

		FD_ZERO(&r);
		FD_ZERO(&w);
		/* Finished lookups write their answers into pipes. */
		mac_dns_poll();
		if (mac_net_activity(1)) mac_entropy_sample();
		for (fd = 0; fd < nfds; fd++) {
			if (rfds && FD_ISSET(fd, rfds) && fd_readable(fd)) {
				FD_SET(fd, &r);
				ready++;
			}
			if (wfds && FD_ISSET(fd, wfds) && fd_writable(fd)) {
				FD_SET(fd, &w);
				ready++;
			}
		}

		if (ready) {
			if (rfds) *rfds = r;
			if (wfds) *wfds = w;
			if (efds) FD_ZERO(efds);
			return ready;
		}

		if (timeout) {
			unsigned long now = TickCount();

			sleep = now >= deadline ? 0 : (long) (deadline - now);
		} else {
			sleep = 0x7FFFFFFF;
		}
		/* Notifiers wake the process, but an event that came after the
		 * check above and before WaitNextEvent could be missed: look
		 * again soon while the network is in use. */
		if (mac_net_busy() && sleep > 30) sleep = 30;
		if (mac_net_activity(0)) sleep = 0;

		if (sleep) mac_heap_trim();
		wake = mac_app_events(sleep);

		if (wake || (timeout && TickCount() >= deadline)) {
			if (rfds) FD_ZERO(rfds);
			if (wfds) FD_ZERO(wfds);
			if (efds) FD_ZERO(efds);
			return 0;
		}
	}
}
