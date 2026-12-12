#ifndef EL__OSDEP_MACOS_MACINTERN_H
#define EL__OSDEP_MACOS_MACINTERN_H

/* Interfaces between the parts of src/osdep/macos. Only plain C types are
 * used here, so that files including Mac OS headers (app.c, files.c, sys.c,
 * vfd.c) and files including ELinks headers (macos.c) need not see each
 * other's declarations. */

#include <stddef.h>
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

/* app.c: the application, its window and the Toolbox events. */
void mac_app_init(void);
void mac_app_done(void);
/* Wait at most @ticks for an event and handle it. Returns nonzero when
 * select() should return at once: the user or the system has asked the
 * application to quit, or work was queued for ELinks (mac_app_wake()). */
int mac_app_events(long ticks);
/* Makes the current or next mac_app_events() return nonzero. */
void mac_app_wake(void);
void mac_app_terminal_size(int *cols, int *rows, int *cell_w, int *cell_h);
long mac_app_free_mem(void);

/* macos.c: called by app.c when the application must quit. */
void mac_request_quit(void);
/* macos.c: called by console.c when the window's grid has a new size. */
void mac_terminal_resized(void);

/* console.c: the window's terminal. */
/* Sets colour @index of the 16- or 256-colour palette (@table 16 or 256)
 * to 0xRRGGBB. */
void mac_console_set_color(int table, int index, unsigned long rgb);
/* Terminal output written to the console descriptors. */
void mac_console_output(const char *data, size_t len);
/* Whether clicks are sent to ELinks as mouse events. */
void mac_console_mouse(int on);
/* The clipboard's text, with LF line breaks, in a malloc()ed string, or
 * NULL if it has none. */
char *mac_clipboard_get(void);
/* Puts @text (LF line breaks) on the clipboard. */
void mac_clipboard_set(const char *text);

/* vfd.c: the file descriptor table. */
enum mac_fd_kind {
	MAC_FD_FREE,
	MAC_FD_CONSOLE_IN,
	MAC_FD_CONSOLE_OUT,
	MAC_FD_PIPE_READ,
	MAC_FD_PIPE_WRITE,
	MAC_FD_FILE,
};

/* Returns a new descriptor of @kind, or -1 with errno set. */
int mac_fd_alloc(enum mac_fd_kind kind);
/* For MAC_FD_FILE descriptors: the File Manager reference number and the
 * open() flags (access mode, O_APPEND). */
void mac_fd_set_file(int fd, short refnum, int flags);
/* Bytes typed in the window, read from the console descriptor. */
void mac_console_input(const char *data, int len);

/* files.c */
/* Converts a POSIX path to a full HFS path in a Pascal string. Returns 0,
 * or -1 with errno set (ENAMETOOLONG, ENOENT for "/"). */
int mac_path_to_hfs(const char *path, unsigned char hfs[256]);
/* POSIX path of a directory, or -1 with errno set. */
int mac_dir_to_posix(short vrefnum, long dirid, char *buf, size_t size);
/* Mac OS local time (seconds since 1904) to and from Unix time. */
time_t mac_time_to_unix(unsigned long mactime);
unsigned long mac_time_from_unix(time_t t);
/* POSIX path of the Preferences folder (created if missing). */
int mac_preferences_dir(char *buf, size_t size);
/* errno value for a Mac OS error code. */
int mac_errno(short err);

#ifdef __cplusplus
}
#endif

#endif
