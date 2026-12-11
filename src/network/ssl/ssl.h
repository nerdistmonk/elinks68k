
#ifndef EL__NETWORK_SSL_SSL_H
#define EL__NETWORK_SSL_SSL_H

#ifdef CONFIG_SSL

#include "main/module.h"

#ifdef __cplusplus
extern "C" {
#endif

struct socket;

extern struct module ssl_module;

/* Initializes the SSL connection data. Returns S_OK on success and S_SSL_ERROR
 * on failure.
 *
 * server_name is the DNS name of the server (in UTF-8), or NULL if
 * ELinks knows only the IP address.  ELinks reports that name to the
 * server so that the server can choose the correct certificate if it
 * has multiple virtual hosts on the same IP address.  See RFC 3546
 * section 3.1.
 *
 * server_name does not affect how ELinks verifies the certificate
 * after the server has returned it.  */
int init_ssl_connection(struct socket *socket,
			const char *server_name);

/* Releases the SSL connection data */
void done_ssl_connection(struct socket *socket);

char *get_ssl_connection_cipher(struct socket *socket);

#if defined(CONFIG_OPENSSL) || defined(CONFIG_NSS_COMPAT_OSSL)
void init_openssl(void);
extern int socket_SSL_ex_data_idx;
#endif

/* Internal type used in ssl module. */

#if defined(CONFIG_OPENSSL) || defined(CONFIG_NSS_COMPAT_OSSL)
#define	ssl_t	SSL
#elif defined(CONFIG_GNUTLS)
#define	ssl_t	gnutls_session_t
#elif defined(CONFIG_BEARSSL)
#define	ssl_t	struct elinks_bearssl
#endif

#ifdef CONFIG_BEARSSL
#include <bearssl.h>

/* Validator used when the certificate is not verified: it only decodes
 * the server certificate to get its public key. */
struct elinks_bearssl_noverify {
	const br_x509_class *vtable;
	br_x509_decoder_context decoder;
	int cert_index;
};

struct elinks_bearssl {
	br_ssl_client_context sc;
	br_x509_minimal_context xc;
	struct elinks_bearssl_noverify nv;
	/* Application bytes taken by ssl_write() whose records are not
	 * yet all on the wire; reported once they are. */
	int pending_write;
	unsigned char iobuf[BR_SSL_BUFSIZE_BIDI];
};
#endif

#ifdef __cplusplus
}
#endif

#endif /* CONFIG_SSL */

#endif
