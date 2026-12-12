/* 68k Mac OS support: the parts that need ELinks' own headers. */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include <locale.h>
#include <stdio.h>
#include <stdlib.h>

#include "elinks.h"

#include "main/main.h"
#include "osdep/macos/macintern.h"
#include "osdep/osdep.h"

static void (*terminal_resize_callback)(void);

void
mac_request_quit(void)
{
	program.terminate = 1;
}

void
init_osdep(void)
{
	char prefs[512];

	mac_app_init();
	setlocale(LC_ALL, "");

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
}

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
