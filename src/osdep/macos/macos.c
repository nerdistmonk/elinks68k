/* 68k Mac OS support: the parts that need ELinks' own headers. */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "elinks.h"

#include "main/main.h"
#include "main/timer.h"
#include "osdep/macos/macintern.h"
#include "osdep/osdep.h"
#include "terminal/color.h"
#include "util/memory.h"

static void (*terminal_resize_callback)(void);
static timer_id_T resize_timer = TIMER_ID_UNDEF;

void
mac_request_quit(void)
{
	program.terminate = 1;
}

static void
resize_timeout(void *data)
{
	resize_timer = TIMER_ID_UNDEF;
	if (terminal_resize_callback) terminal_resize_callback();
}

/* Called from the event handling inside select(); the callback runs from
 * ELinks' main loop once select() has returned. */
void
mac_terminal_resized(void)
{
	if (!terminal_resize_callback) return;
	if (resize_timer == TIMER_ID_UNDEF)
		install_timer(&resize_timer, 0, resize_timeout, NULL);
	mac_app_wake();
}

void
init_osdep(void)
{
	char prefs[512];
	int i;

	/* The window draws with the same colours ELinks matches against. */
	for (i = 0; i < 16; i++)
		mac_console_set_color(16, i, get_term_color16(i));
#ifdef CONFIG_256_COLORS
	for (i = 0; i < 256; i++)
		mac_console_set_color(256, i, get_term_color256(i));
#endif

	mac_app_init();
	setlocale(LC_ALL, "");

	/* The terminal options are kept under terminal.macos. */
	if (!getenv("TERM")) setenv("TERM", "macos", 1);

	/* The configuration lives in System Folder:Preferences:ELinks. */
	if (!getenv("ELINKS_CONFDIR")
	    && !mac_preferences_dir(prefs, sizeof(prefs) - sizeof("/ELinks"))) {
		strcat(prefs, "/ELinks");
		setenv("ELINKS_CONFDIR", prefs, 1);
	}
}

void
terminate_osdep(void)
{
	mac_app_done();
}

void
get_terminal_size(int fd, int *x, int *y, int *cw, int *ch)
{
	mac_app_terminal_size(x, y, cw, ch);
}

void
handle_terminal_resize(int fd, void (*fn)(void))
{
	terminal_resize_callback = fn;
}

void
unhandle_terminal_resize(int fd)
{
	terminal_resize_callback = NULL;
	kill_timer(&resize_timer);
}

#ifdef CONFIG_MOUSE
/* Clicks in the window come in as xterm mouse sequences on the console
 * descriptor; these only switch them on and off. */
static int mouse_handle;

void *
handle_mouse(int cons, void (*fn)(void *, char *, int), void *data)
{
	mac_console_mouse(1);
	return &mouse_handle;
}

void
unhandle_mouse(void *data)
{
	mac_console_mouse(0);
}

void
suspend_mouse(void *data)
{
	mac_console_mouse(0);
}

void
resume_mouse(void *data)
{
	mac_console_mouse(1);
}
#endif

int
is_xterm(void)
{
	return 0;
}

int
set_nonblocking_fd(int fd)
{
	/* Every descriptor already behaves as non-blocking. */
	return 0;
}

long
os_get_free_mem_in_mib(void)
{
	return mac_app_free_mem() / (1024L * 1024L);
}

void
os_seed_random(unsigned char **pool, int *pool_size)
{
	unsigned char buf[256];
	size_t n = mac_entropy_get(buf, sizeof(buf));

	*pool = (unsigned char *) mem_alloc(n);
	*pool_size = 0;
	if (!*pool) return;
	memcpy(*pool, buf, n);
	*pool_size = n;
}
