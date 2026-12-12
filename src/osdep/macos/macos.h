#ifndef EL__OSDEP_MACOS_MACOS_H
#define EL__OSDEP_MACOS_MACOS_H

#ifdef CONFIG_OS_MACOS

#ifdef __cplusplus
extern "C" {
#endif

/* Starts an asynchronous lookup of @name. Returns the read end of a pipe
 * that receives the answer in network/dns.c's async format, or -1. */
int mac_start_dns_lookup(const char *name);

#ifdef __cplusplus
}
#endif

#endif /* CONFIG_OS_MACOS */

#endif
