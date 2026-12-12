/* Process and time syscalls for 68k Mac OS. Together with vfd.c and files.c
 * these replace the syscall layer of Retro68's runtime. */

#include <errno.h>
#include <reent.h>
#include <stddef.h>
#include <sys/time.h>
#include <sys/times.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include <OSUtils.h>
#include <Processes.h>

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

unsigned int
sleep(unsigned int seconds)
{
	unsigned long final;

	Delay(seconds * 60, &final);
	return 0;
}
