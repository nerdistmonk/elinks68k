#ifndef EL__OSDEP_MACOS_SYSINFO_H
#define EL__OSDEP_MACOS_SYSINFO_H

#ifdef CONFIG_OS_MACOS

#define SYSTEM_NAME	"Mac OS"
#define SYSTEM_STR	"macos"
#define DEFAULT_SHELL	""
#define GETSHELL	NULL

/* ELinks keeps POSIX paths ("/Volume/Folder/file"); the file calls in
 * src/osdep/macos convert them to HFS paths. */
#define dir_sep(x) ((x) == '/')

#define NO_ASYNC_LOOKUP
#define NO_FG_EXEC
#define NO_FORK_ON_EXIT

#define ELINKS_TEMPNAME_PREFIX "elinks"

#endif
#endif
