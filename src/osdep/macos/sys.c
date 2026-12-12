/* Process and time syscalls for 68k Mac OS. Together with vfd.c and files.c
 * these replace the syscall layer of Retro68's runtime. */

#include <errno.h>
#include <reent.h>
#include <stddef.h>
#include <string.h>
#include <sys/time.h>
#include <sys/times.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include <OSUtils.h>
#include <Processes.h>
#include <Timer.h>

#include "osdep/macos/macintern.h"

void
_exit(int status)
{
	/* Open Transport must be closed before the application quits. */
	mac_net_done();
	ExitToShell();
	for (;;)
		;
}

void *
_sbrk_r(struct _reent *reent, ptrdiff_t increment)
{
	/* malloc() uses the Memory Manager directly. */
	reent->_errno = ENOMEM;
	return (void *) -1;
}

pid_t
_getpid_r(struct _reent *reent)
{
	return 1;
}

int
_kill_r(struct _reent *reent, pid_t pid, int sig)
{
	reent->_errno = EPERM;
	return -1;
}

int
_fork_r(struct _reent *reent)
{
	reent->_errno = ENOSYS;
	return -1;
}

int
_execve_r(struct _reent *reent, const char *path, char *const argv[], char *const envp[])
{
	reent->_errno = ENOSYS;
	return -1;
}

int
_wait_r(struct _reent *reent, int *status)
{
	reent->_errno = ECHILD;
	return -1;
}

pid_t
waitpid(pid_t pid, int *status, int options)
{
	errno = ECHILD;
	return -1;
}

clock_t
_times_r(struct _reent *reent, struct tms *buf)
{
	/* newlib's clock() expects CLOCKS_PER_SEC units. */
	clock_t now = (clock_t) ((unsigned long long) TickCount() * CLOCKS_PER_SEC / 60);

	if (buf) {
		buf->tms_utime = now;
		buf->tms_stime = 0;
		buf->tms_cutime = 0;
		buf->tms_cstime = 0;
	}
	return now;
}

int
_gettimeofday_r(struct _reent *reent, struct timeval *tv, void *tz)
{
	/* GetDateTime() counts whole seconds; TickCount() (1/60 s) supplies
	 * the fraction since the seconds counter last changed. */
	static unsigned long last_secs, ticks_at_last_secs;
	unsigned long secs, ticks, frac;

	GetDateTime(&secs);
	ticks = TickCount();
	if (secs != last_secs) {
		last_secs = secs;
		ticks_at_last_secs = ticks;
	}
	frac = ticks - ticks_at_last_secs;
	if (frac > 59) frac = 59;

	if (tv) {
		tv->tv_sec = mac_time_to_unix(secs);
		tv->tv_usec = frac * 1000000 / 60;
	}
	return 0;
}

int
_getentropy_r(struct _reent *reent, void *buf, size_t len)
{
	reent->_errno = ENOSYS;
	return -1;
}

unsigned long
mac_ticks(void)
{
	return TickCount();
}

unsigned int
sleep(unsigned int seconds)
{
	unsigned long final;

	Delay(seconds * 60, &final);
	return 0;
}

/* Entropy for BearSSL, which finds no system source on Mac OS. Timing
 * samples (Microseconds, TickCount) of events are folded into a pool;
 * ELinks hashes the whole pool into its random generator
 * (os_seed_random(), network/ssl/ssl.c). The pool is not a generator
 * itself, only an accumulator. */

#define POOL_SIZE 256

static unsigned char pool[POOL_SIZE];
static unsigned int pool_pos;
static unsigned long pool_added;

void
mac_entropy_add(const void *data, size_t len)
{
	const unsigned char *p = data;

	while (len--) {
		unsigned char b = pool[pool_pos];

		b = (unsigned char) ((b << 3) | (b >> 5));
		pool[pool_pos] = b ^ *p++ ^ pool[(pool_pos + 97) % POOL_SIZE];
		pool_pos = (pool_pos + 1) % POOL_SIZE;
		pool_added++;
	}
}

void
mac_entropy_sample(void)
{
	UnsignedWide us;
	unsigned long ticks = TickCount();

	Microseconds(&us);
	mac_entropy_add(&us, sizeof(us));
	mac_entropy_add(&ticks, sizeof(ticks));
}

size_t
mac_entropy_get(unsigned char *buf, size_t size)
{
	size_t n = size < POOL_SIZE ? size : POOL_SIZE;
	size_t i;

	mac_entropy_sample();
	memcpy(buf, pool, n);
	for (i = 0; i < sizeof(pool_added) && i < n; i++)
		buf[i] ^= (unsigned char) (pool_added >> (8 * i));
	return n;
}
