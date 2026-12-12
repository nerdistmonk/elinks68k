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

/* heap.c: malloc() is dlmalloc over NewPtr segments. Returns empty
 * segments to the Memory Manager if anything was freed since the last
 * call, so the Toolbox can use them. */
void mac_heap_trim(void);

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

/* sys.c: entropy for the random generator. Samples are timing data;
 * mac_entropy_get() copies the pool (up to @size bytes) after a fresh
 * sample and returns the number of bytes copied. */
void mac_entropy_add(const void *data, size_t len);
void mac_entropy_sample(void);
size_t mac_entropy_get(unsigned char *buf, size_t size);

/* vfd.c: the file descriptor table. */
enum mac_fd_kind {
	MAC_FD_FREE,
	MAC_FD_CONSOLE_IN,
	MAC_FD_CONSOLE_OUT,
	MAC_FD_PIPE_READ,
	MAC_FD_PIPE_WRITE,
	MAC_FD_FILE,
	MAC_FD_SOCKET,
};

/* Returns a new descriptor of @kind, or -1 with errno set. */
int mac_fd_alloc(enum mac_fd_kind kind);
/* For MAC_FD_FILE descriptors: the File Manager reference number and the
 * open() flags (access mode, O_APPEND). */
void mac_fd_set_file(int fd, short refnum, int flags);
/* For MAC_FD_SOCKET descriptors: the ot.c socket. */
void mac_fd_set_socket(int fd, void *sock);
/* The ot.c socket of @fd, or NULL with errno set (EBADF, ENOTSOCK). */
void *mac_fd_socket(int fd);
/* Bytes typed in the window, read from the console descriptor. */
void mac_console_input(const char *data, int len);

/* ot.c: Open Transport. Errors are errno values; reads and writes return
 * the byte count or a negated errno value. Addresses and ports are in
 * network order (which is the 68k's). */
void mac_net_done(void);
/* Whether any socket or lookup exists, and whether one has had an event
 * since the flag was last cleared (@clear clears it). */
int mac_net_busy(void);
int mac_net_activity(int clear);
/* A new TCP endpoint, or NULL with the error in *err. */
void *mac_sock_open(int *err);
void mac_sock_close(void *sock);
/* 0, EINPROGRESS or an error. */
int mac_sock_connect(void *sock, unsigned long ip, unsigned short port);
/* The connection's error for SO_ERROR: 0, EINPROGRESS or an error. */
int mac_sock_error(void *sock);
long mac_sock_read(void *sock, void *buf, size_t len);
long mac_sock_write(void *sock, const void *buf, size_t len);
int mac_sock_readable(void *sock);
int mac_sock_writable(void *sock);
/* @how as shutdown(): 0 read, 1 write, 2 both. */
int mac_sock_shutdown(void *sock, int how);
int mac_sock_peer(void *sock, unsigned long *ip, unsigned short *port);
int mac_sock_local(void *sock, unsigned long *ip, unsigned short *port);
/* Asynchronous lookup: @fn is called from mac_dns_poll() with the IPv4
 * addresses found (@n is 0 if none). Returns 0 or an error. */
typedef void mac_dns_done_fn(void *ctx, const unsigned long *addrs, int n);
int mac_dns_start(const char *name, mac_dns_done_fn *fn, void *ctx);
void mac_dns_poll(void);
/* Blocking lookup: the number of addresses stored, or -1. */
int mac_dns_lookup(const char *name, unsigned long *addrs, int max);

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
