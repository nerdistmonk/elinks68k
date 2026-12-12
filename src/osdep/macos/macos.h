#ifndef EL__OSDEP_MACOS_MACOS_H
#define EL__OSDEP_MACOS_MACOS_H

#ifdef CONFIG_OS_MACOS

#ifdef __cplusplus
extern "C" {
#endif

/* Starts an asynchronous lookup of @name. Returns the read end of a pipe
 * that receives the answer in network/dns.c's async format, or -1. */
int mac_start_dns_lookup(const char *name);

/* Timing entropy gathered since start-up, in a mem_alloc()ed buffer, for
 * seeding a random generator. *pool is NULL and *pool_size 0 on failure. */
void os_seed_random(unsigned char **pool, int *pool_size);

/* Ticks (1/60 s) since start-up, a clock that never jumps. */
unsigned long mac_ticks(void);

#ifdef __cplusplus
}
#endif

#endif /* CONFIG_OS_MACOS */

#endif
