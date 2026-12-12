#ifndef ELINKS_MACOS_DIRENT_H
#define ELINKS_MACOS_DIRENT_H

/* Directory reading for 68k Mac OS, implemented in src/osdep/macos on the
 * File Manager. Replaces newlib's <dirent.h>, which is not supported. */

#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

struct dirent {
	char d_name[256];
};

typedef struct elinks_mac_dir DIR;

DIR *opendir(const char *name);
struct dirent *readdir(DIR *dir);
int closedir(DIR *dir);

#ifdef __cplusplus
}
#endif

#endif
