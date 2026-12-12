#ifndef ELINKS_MACOS_UTIME_H
#define ELINKS_MACOS_UTIME_H

/* newlib's <utime.h> defines struct utimbuf but no utime(); it is
 * implemented in src/osdep/macos on the File Manager. */

#include <sys/utime.h>

#ifdef __cplusplus
extern "C" {
#endif

int utime(const char *path, const struct utimbuf *times);

#ifdef __cplusplus
}
#endif

#endif
