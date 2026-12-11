#ifndef EL__NETWORK_SSL_BEARSSL_TA_H
#define EL__NETWORK_SSL_BEARSSL_TA_H

#include <stddef.h>

#include <bearssl.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Built-in trust anchors (Mozilla's root store), generated into
 * bearssl-ta.c by contrib/mk-bearssl-ta.sh. */
extern const br_x509_trust_anchor elinks_bearssl_ta[];
extern const size_t elinks_bearssl_ta_num;

#ifdef __cplusplus
}
#endif

#endif
