/* SSL support - wrappers for SSL routines */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#ifdef CONFIG_OPENSSL
#include <openssl/ssl.h>
#include <openssl/rand.h>
#define USE_OPENSSL
#elif defined(CONFIG_NSS_COMPAT_OSSL)
#include <nss_compat_ossl/nss_compat_ossl.h>
#define USE_OPENSSL
#elif defined(CONFIG_GNUTLS)
#include <gcrypt.h>
#include <gnutls/gnutls.h>
#include <gnutls/x509.h>
#elif defined(CONFIG_BEARSSL)
#include <stdio.h>
#include <time.h>
#include <bearssl.h>
#else
#error "Huh?! You have SSL enabled, but not OPENSSL nor GNUTLS!! And then you want exactly *what* from me?"
#endif

#include <limits.h>
#include <sys/types.h>
#ifdef HAVE_SYS_SOCKET_H
#include <sys/socket.h> /* OS/2 needs this after sys/types.h */
#endif

#include "elinks.h"

#include "config/home.h"
#include "intl/libintl.h"
#include "main/main.h"
#include "main/module.h"
#include "network/connection.h"
#include "network/socket.h"
#ifdef CONFIG_BEARSSL
#include "network/ssl/bearssl-ta.h"
#include "protocol/protocol.h"
#include "protocol/uri.h"
#endif
#include "network/ssl/ssl.h"
#include "osdep/osdep.h"
#include "util/conv.h"
#include "util/error.h"
#include "util/string.h"
#include "util/random.h"


/* FIXME: As you can see, SSL is currently implemented in very, erm,
 * decentralized manner. */

#ifdef USE_OPENSSL

#ifndef PATH_MAX
#define	PATH_MAX	256 /* according to my /usr/include/bits/posix1_lim.h */
#endif

#if OPENSSL_VERSION_MAJOR >= 3
#define WSK void **
#else
#define WSK void *
#endif

static SSL_CTX *context = NULL;
int socket_SSL_ex_data_idx = -1;

/** Prevent SSL_dup() if the SSL is associated with struct socket.
 * We cannot copy struct socket and it doesn't have a reference count
 * either.  */
static int
socket_SSL_ex_data_dup(CRYPTO_EX_DATA *to, const CRYPTO_EX_DATA *from,
		       WSK from_d, int idx, long argl, void *argp)
{
	ELOG
	/* The documentation of from_d in RSA_get_ex_new_index(3)
	 * is a bit unclear.  The caller does something like:
	 *
	 * void *data = CRYPTO_get_ex_data(from, idx);
	 * socket_SSL_dup(to, from, &data, idx, argl, argp);
	 * CRYPTO_set_ex_data(to, idx, data);
	 *
	 * i.e., from_d always points to a pointer, even though
	 * it is just a void * in the prototype.  */
	struct socket *socket = (struct socket *)*(void **)from_d;

	assert(idx == socket_SSL_ex_data_idx);
	if_assert_failed return 0;

	if (socket)
		return 0;	/* prevent SSL_dup() */
	else
		return 1;	/* allow SSL_dup() */
}


#ifdef CONFIG_OS_DOS

#define LINKS_CRT_FILE "links.crt"

static int
ssl_set_private_paths(SSL_CTX *ctx)
{
	ELOG
	char *path, *c;
	char *bundle = getenv("CURL_CA_BUNDLE");
	int r;

	if (bundle) {
		r = SSL_CTX_load_verify_locations(ctx, bundle, NULL);

		if (r) {
			return 0;
		}
	}
	path = stracpy(program.path);

	if (!path) {
		return -1;
	}

	for (c = path + strlen((const char *)path); c > path; c--) {
		if (dir_sep(c[-1])) {
			break;
		}
	}
	c[0] = 0;

	add_to_strn(&path, LINKS_CRT_FILE);
	r = SSL_CTX_load_verify_locations(ctx, (char *)path, NULL);
	mem_free(path);

	if (r != 1) {
		return -1;
	}
	return 0;
}
#endif

void
init_openssl(void)
{
	ELOG
	static int initialized;

	if (initialized) {
		return;
	}
	initialized = 1;

	char f_randfile[PATH_MAX];

	/* In a nutshell, on OS's without a /dev/urandom, the OpenSSL library
	 * cannot initialize the PRNG and so every attempt to use SSL fails.
	 * It's actually an OpenSSL FAQ, and according to them, it's up to the
	 * application coders to seed the RNG. -- William Yodlowsky */
	RAND_file_name(f_randfile, sizeof(f_randfile));
#ifdef HAVE_RAND_EGD
	if (RAND_egd(f_randfile) < 0) {
		/* Not an EGD, so read and write to it */
#endif
		if (RAND_load_file(f_randfile, -1))
			RAND_write_file(f_randfile);
#ifdef HAVE_RAND_EGD
	}
#endif

#if defined(HAVE_RAND_ADD) && defined(CONFIG_OS_DOS)
	{
		unsigned char *os_pool;
		int os_pool_size;
		os_seed_random(&os_pool, &os_pool_size);
		if (os_pool_size) RAND_add(os_pool, os_pool_size, os_pool_size);
			mem_free(os_pool);
	}
#endif
	SSLeay_add_ssl_algorithms();
	context = SSL_CTX_new(SSLv23_client_method());
	SSL_CTX_set_options(context, SSL_OP_ALL);

#ifdef CONFIG_OS_DOS
	ssl_set_private_paths(context);
#endif
	SSL_CTX_set_default_verify_paths(context);
	socket_SSL_ex_data_idx = SSL_get_ex_new_index(0, NULL,
						      NULL,
						      socket_SSL_ex_data_dup,
						      NULL);
}

static const char *
get_name_openssl(struct module *xxx)
{
	ELOG
	static char opensslversion[64];
	strncpy(opensslversion, SSLeay_version(OPENSSL_VERSION), 63);

	return opensslversion;
}

static void
done_openssl(struct module *module)
{
	ELOG
	if (context) SSL_CTX_free(context);
	/* There is no function that undoes SSL_get_ex_new_index.  */
}

static union option_info openssl_options[] = {
	INIT_OPT_BOOL("connection.ssl", N_("Verify certificates"),
		"cert_verify", OPT_ZERO, 1,
		N_("Verify the peer's SSL certificate. Note that this "
		"needs extensive configuration of OpenSSL by the user.")),
#ifdef CONFIG_GEMINI
	INIT_OPT_BOOL("connection.ssl", N_("Verify certificates for gemini protocol"),
		"gemini_cert_verify", OPT_ZERO, 1,
		N_("Verify the peer's SSL certificate for gemini protocol. Note that this "
		"needs extensive configuration of OpenSSL by the user.")),
#endif
	INIT_OPT_BOOL("connection.ssl", N_("Use HTTPS by default"),
		"https_by_default", OPT_ZERO, 0,
		N_("Use HTTPS when a URL scheme is not provided.")),

	INIT_OPT_TREE("connection.ssl", N_("Client Certificates"),
		"client_cert", OPT_SORT,
		N_("X509 client certificate options.")),

	INIT_OPT_BOOL("connection.ssl.client_cert", N_("Enable"),
		"enable", OPT_ZERO, 0,
		N_("Enable or not the sending of X509 client certificates "
		"to servers which request them.")),

#ifdef CONFIG_NSS_COMPAT_OSSL
	INIT_OPT_STRING("connection.ssl.client_cert", N_("Certificate nickname"),
		"nickname", OPT_ZERO, "",
		N_("The nickname of the client certificate stored in NSS "
		"database. If this value is unset, the nickname from "
		"the X509_CLIENT_CERT variable is used instead. If you "
		"have a PKCS#12 file containing client certificate, you "
		"can import it into your NSS database with:\n"
		"\n"
		"$ pk12util -i mycert.p12 -d /path/to/database\n"
		"\n"
		"The NSS database location can be changed by SSL_DIR "
		"environment variable. The database can be also shared "
		"with Mozilla browsers.")),
#else
	INIT_OPT_STRING("connection.ssl.client_cert", N_("Certificate File"),
		"file", OPT_ZERO, "",
		N_("The location of a file containing the client certificate "
		"and unencrypted private key in PEM format. If unset, the "
		"file pointed to by the X509_CLIENT_CERT variable is used "
		"instead.")),
#endif

	NULL_OPTION_INFO,
};

static struct module openssl_module = struct_module(
	/* name: */		"OpenSSL",
	/* options: */		openssl_options,
	/* events: */		NULL,
	/* submodules: */	NULL,
	/* data: */		NULL,
	/* init: */		NULL,
	/* done: */		done_openssl,
	/* getname: */	get_name_openssl
);

#elif defined(CONFIG_GNUTLS)

static gnutls_anon_client_credentials_t anon_cred = NULL;
static gnutls_certificate_credentials_t xcred = NULL;

#if 0
const static int kx_priority[16] = {
	GNUTLS_KX_RSA, GNUTLS_KX_DHE_DSS, GNUTLS_KX_DHE_RSA, GNUTLS_KX_SRP,
	/* Do not use anonymous authentication, unless you know what that means */
	GNUTLS_KX_ANON_DH, GNUTLS_KX_RSA_EXPORT, 0
};
const static int cipher_priority[16] = {
	GNUTLS_CIPHER_RIJNDAEL_128_CBC, GNUTLS_CIPHER_ARCFOUR_128,
	GNUTLS_CIPHER_3DES_CBC, GNUTLS_CIPHER_AES_256_CBC, GNUTLS_CIPHER_ARCFOUR_40, 0
};
const static int cert_type_priority[16] = { GNUTLS_CRT_X509, GNUTLS_CRT_OPENPGP, 0 };
#endif

static void
init_gnutls(void)
{
	ELOG
	int ret = gnutls_global_init();
	char *ca_file = get_opt_str("connection.ssl.trusted_ca_file",
					     NULL);

	if (ret < 0)
		INTERNAL("GNUTLS init failed: %s", gnutls_strerror(ret));

	ret = gnutls_anon_allocate_client_credentials(&anon_cred);
	if (ret < 0)
		INTERNAL("GNUTLS anon credentials alloc failed: %s",
			 gnutls_strerror(ret));

	ret = gnutls_certificate_allocate_credentials(&xcred);
	if (ret < 0)
		INTERNAL("GNUTLS X509 credentials alloc failed: %s",
			 gnutls_strerror(ret));
	/* Here, we should load certificate files etc. */
	if (*ca_file) {
		/* FIXME: check returned values. --witekfl */
		gnutls_certificate_set_x509_trust_file(xcred, ca_file,
			GNUTLS_X509_FMT_PEM);
	} else {
#ifdef HAVE_GNUTLS_CERTIFICATE_SET_X509_SYSTEM_TRUST
		gnutls_certificate_set_x509_system_trust(xcred);
#endif
	}
	gnutls_certificate_set_verify_flags(xcred,
		GNUTLS_VERIFY_ALLOW_X509_V1_CA_CRT);

	if (get_opt_bool("connection.ssl.client_cert.enable", NULL)) {
		char *client_cert;

		client_cert = get_opt_str("connection.ssl.client_cert.file", NULL);
		if (!*client_cert) {
			client_cert = getenv("X509_CLIENT_CERT");
			if (client_cert && !*client_cert)
				client_cert = NULL;
		}

		if (client_cert) {
			gnutls_certificate_set_x509_key_file(xcred,
				client_cert, client_cert, GNUTLS_X509_FMT_PEM);
		}
	}
}

static const char *
get_name_gnutls(struct module *xxx)
{
	ELOG
	static char gnutlsversion[64];
	snprintf(gnutlsversion, 63, "GnuTLS %s", gnutls_check_version(NULL));

	return gnutlsversion;
}

static void
done_gnutls(struct module *module)
{
	ELOG
	if (xcred) gnutls_certificate_free_credentials(xcred);
	if (anon_cred) gnutls_anon_free_client_credentials(anon_cred);
	gnutls_global_deinit();
}

static union option_info gnutls_options[] = {
	INIT_OPT_BOOL("connection.ssl", N_("Verify certificates"),
		"cert_verify", OPT_ZERO, 0,
		N_("Verify the peer's SSL certificate.  If you enable "
		"this, set also \"Trusted CA file\".")),
#ifdef CONFIG_GEMINI
	INIT_OPT_BOOL("connection.ssl", N_("Verify certificates for gemini protocol"),
		"gemini_cert_verify", OPT_ZERO, 1,
		N_("Verify the peer's SSL certificate for gemini protocol.  If you enable "
		"this, set also \"Trusted CA file\".")),
#endif
	INIT_OPT_BOOL("connection.ssl", N_("Use HTTPS by default"),
		"https_by_default", OPT_ZERO, 0,
		N_("Use HTTPS when a URL scheme is not provided.")),

	/* The default value of the following option points to a file
	 * generated by the ca-certificates Debian package.  Don't use
	 * CONFDIR here: if someone installs ELinks in $HOME and wants
	 * to have a user-specific trust list, he or she can just
	 * change the file name via the option manager.  Distributors
	 * of binary packages should of course change the default to
	 * suit their systems.
	 * TODO: If the file name is relative, look in xdg_config_home?  */
#ifdef HAVE_GNUTLS_CERTIFICATE_SET_X509_SYSTEM_TRUST
	INIT_OPT_STRING("connection.ssl", N_("Trusted CA file"),
		"trusted_ca_file", OPT_ZERO,
		"",
		N_("The location of a file containing certificates of "
		"trusted certification authorities in PEM format. "
		"ELinks then trusts certificates issued by these CAs.\n"
		"\n"
		"If you change this option or the file, you must "
		"restart ELinks for the changes to take effect. "
		"This option affects GnuTLS but not OpenSSL.")),
#else
	INIT_OPT_STRING("connection.ssl", N_("Trusted CA file"),
		"trusted_ca_file", OPT_ZERO,
		"/etc/ssl/certs/ca-certificates.crt",
		N_("The location of a file containing certificates of "
		"trusted certification authorities in PEM format. "
		"ELinks then trusts certificates issued by these CAs.\n"
		"\n"
		"If you change this option or the file, you must "
		"restart ELinks for the changes to take effect. "
		"This option affects GnuTLS but not OpenSSL.")),
#endif
	INIT_OPT_TREE("connection.ssl", N_("Client Certificates"),
		"client_cert", OPT_SORT,
		N_("X509 client certificate options.")),

	INIT_OPT_BOOL("connection.ssl.client_cert", N_("Enable"),
		"enable", OPT_ZERO, 0,
		N_("Enable or not the sending of X509 client certificates "
		"to servers which request them.")),

	INIT_OPT_STRING("connection.ssl.client_cert", N_("Certificate File"),
		"file", OPT_ZERO, "",
		N_("The location of a file containing the client certificate "
		"and unencrypted private key in PEM format. If unset, the "
		"file pointed to by the X509_CLIENT_CERT variable is used "
		"instead.")),

	NULL_OPTION_INFO,
};

static struct module gnutls_module = struct_module(
	/* name: */		"GnuTLS",
	/* options: */		gnutls_options,
	/* events: */		NULL,
	/* submodules: */	NULL,
	/* data: */		NULL,
	/* init: */		NULL,
	/* done: */		done_gnutls,
	/* getname: */	get_name_gnutls
);

#elif defined(CONFIG_BEARSSL)

/* The random generator for nonces and, where BearSSL finds no system
 * source (68k Mac OS), for seeding each TLS connection. */
static br_hmac_drbg_context bearssl_rng;
static int bearssl_rng_ready;
/* Whether it has had real entropy; only then does it seed TLS. */
static int bearssl_rng_strong;

#ifdef CONFIG_OS_MACOS
/* Part of the generator's output is kept in this file between runs, so
 * that a fresh start does not depend only on the timing gathered since
 * launch. It is rewritten as soon as it has been read. */
#define BEARSSL_SEED_FILE	"random_seed"
#define BEARSSL_SEED_SIZE	32

static char *
bearssl_seed_path(void)
{
	char *dir = get_xdg_config_home();

	return dir ? straconcat(dir, BEARSSL_SEED_FILE, (char *) NULL) : NULL;
}

static void
bearssl_write_seed(void)
{
	char *path = bearssl_seed_path();
	unsigned char seed[BEARSSL_SEED_SIZE];
	FILE *f;

	if (!path) return;
	br_hmac_drbg_generate(&bearssl_rng, seed, sizeof(seed));
	f = fopen(path, "wb");
	if (f) {
		fwrite(seed, 1, sizeof(seed), f);
		fclose(f);
	}
	mem_free(path);
}

static void
bearssl_read_seed(void)
{
	char *path = bearssl_seed_path();
	unsigned char seed[BEARSSL_SEED_SIZE];
	FILE *f;
	size_t n;

	if (!path) return;
	f = fopen(path, "rb");
	if (f) {
		n = fread(seed, 1, sizeof(seed), f);
		fclose(f);
		if (n) br_hmac_drbg_update(&bearssl_rng, seed, n);
	}
	mem_free(path);
}
#endif

/* Mixes in what the system has: its seeder, or on Mac OS the timing pool. */
static int
bearssl_rng_reseed(void)
{
	br_prng_seeder seeder = br_prng_seeder_system(NULL);
#ifdef CONFIG_OS_MACOS
	unsigned char *pool;
	int pool_size;

	os_seed_random(&pool, &pool_size);
	if (pool) {
		br_hmac_drbg_update(&bearssl_rng, pool, pool_size);
		mem_free(pool);
		return 1;
	}
#endif
	return seeder && seeder(&bearssl_rng.vtable);
}

static void
bearssl_rng_init(void)
{
	if (bearssl_rng_ready) return;
	br_hmac_drbg_init(&bearssl_rng, &br_sha256_vtable, NULL, 0);
	bearssl_rng_strong = bearssl_rng_reseed();
	if (!bearssl_rng_strong) {
		/* No entropy source at all: nonces stay unique but
		 * guessable, and TLS fails (BR_ERR_NO_RANDOM). */
		struct { time_t t; clock_t c; const void *p; } weak;

		weak.t = time(NULL);
		weak.c = clock();
		weak.p = &weak;
		br_hmac_drbg_update(&bearssl_rng, &weak, sizeof(weak));
	}
#ifdef CONFIG_OS_MACOS
	bearssl_read_seed();
	bearssl_write_seed();
#endif
	bearssl_rng_ready = 1;
}

/* Trust anchors in use: the built-in set, or the certificates loaded from
 * connection.ssl.trusted_ca_file. */
static const br_x509_trust_anchor *bearssl_ta;
static size_t bearssl_ta_num;
static br_x509_trust_anchor *bearssl_ta_loaded;

static void
bearssl_append_to_string(void *ctx, const void *buf, size_t len)
{
	ELOG
	add_bytes_to_string((struct string *)ctx, (const char *)buf, len);
}

static unsigned char *
bearssl_copy(const unsigned char *data, size_t len)
{
	ELOG
	unsigned char *copy = (unsigned char *)mem_alloc(len ? len : 1);

	if (copy) memcpy(copy, data, len);
	return copy;
}

static void
bearssl_free_ta(br_x509_trust_anchor *ta)
{
	ELOG
	mem_free_if(ta->dn.data);
	if (ta->pkey.key_type == BR_KEYTYPE_RSA) {
		mem_free_if(ta->pkey.key.rsa.n);
		mem_free_if(ta->pkey.key.rsa.e);
	} else if (ta->pkey.key_type == BR_KEYTYPE_EC) {
		mem_free_if(ta->pkey.key.ec.q);
	}
}

/* Append the DER certificate in @der to bearssl_ta_loaded. */
static void
bearssl_add_ta(const struct string *der)
{
	ELOG
	br_x509_decoder_context dc;
	const br_x509_pkey *pk;
	br_x509_trust_anchor *ta, *tas;
	struct string dn;

	if (!init_string(&dn)) return;

	br_x509_decoder_init(&dc, bearssl_append_to_string, &dn);
	br_x509_decoder_push(&dc, der->source, der->length);
	pk = br_x509_decoder_get_pkey(&dc);
	if (!pk || (pk->key_type != BR_KEYTYPE_RSA
		    && pk->key_type != BR_KEYTYPE_EC)) {
		done_string(&dn);
		return;
	}

	tas = (br_x509_trust_anchor *)mem_realloc(bearssl_ta_loaded,
		(bearssl_ta_num + 1) * sizeof(*tas));
	if (!tas) {
		done_string(&dn);
		return;
	}
	bearssl_ta_loaded = tas;
	ta = &tas[bearssl_ta_num];
	memset(ta, 0, sizeof(*ta));

	ta->dn.data = (unsigned char *)dn.source;
	ta->dn.len = dn.length;
	ta->flags = br_x509_decoder_isCA(&dc) ? BR_X509_TA_CA : 0;
	ta->pkey.key_type = pk->key_type;
	if (pk->key_type == BR_KEYTYPE_RSA) {
		ta->pkey.key.rsa.n = bearssl_copy(pk->key.rsa.n, pk->key.rsa.nlen);
		ta->pkey.key.rsa.nlen = pk->key.rsa.nlen;
		ta->pkey.key.rsa.e = bearssl_copy(pk->key.rsa.e, pk->key.rsa.elen);
		ta->pkey.key.rsa.elen = pk->key.rsa.elen;
		if (!ta->pkey.key.rsa.n || !ta->pkey.key.rsa.e) {
			bearssl_free_ta(ta);
			return;
		}
	} else {
		ta->pkey.key.ec.curve = pk->key.ec.curve;
		ta->pkey.key.ec.q = bearssl_copy(pk->key.ec.q, pk->key.ec.qlen);
		ta->pkey.key.ec.qlen = pk->key.ec.qlen;
		if (!ta->pkey.key.ec.q) {
			bearssl_free_ta(ta);
			return;
		}
	}
	bearssl_ta_num++;
}

/* Load the PEM certificates in @filename as the trust anchors. If none
 * can be loaded, no server certificate will verify. */
static void
bearssl_load_ta_file(const char *filename)
{
	ELOG
	br_pem_decoder_context pc;
	struct string der;
	char buf[4096];
	int is_cert = 0;
	int failed = 0;
	FILE *f;

	bearssl_ta = NULL;
	bearssl_ta_num = 0;

	f = fopen(filename, "rb");
	if (!f) return;
	if (!init_string(&der)) {
		fclose(f);
		return;
	}

	br_pem_decoder_init(&pc);
	while (!failed) {
		size_t len = fread(buf, 1, sizeof(buf), f);
		const char *data = buf;
		int last = (len == 0);

		/* A final newline ends the last line if the file lacks one. */
		if (last) {
			data = "\n";
			len = 1;
		}

		while (len > 0) {
			size_t used = br_pem_decoder_push(&pc, data, len);

			data += used;
			len -= used;

			switch (br_pem_decoder_event(&pc)) {
			case BR_PEM_BEGIN_OBJ: {
				const char *name = br_pem_decoder_name(&pc);

				is_cert = !strcmp(name, "CERTIFICATE")
					  || !strcmp(name, "X509 CERTIFICATE");
				der.length = 0;
				br_pem_decoder_setdest(&pc,
					is_cert ? bearssl_append_to_string : NULL,
					&der);
				break;
			}
			case BR_PEM_END_OBJ:
				if (is_cert) bearssl_add_ta(&der);
				is_cert = 0;
				break;
			case BR_PEM_ERROR:
				failed = 1;
				len = 0;
				break;
			}
		}

		if (last) break;
	}

	done_string(&der);
	fclose(f);

	if (failed) {
		size_t i;

		for (i = 0; i < bearssl_ta_num; i++)
			bearssl_free_ta(&bearssl_ta_loaded[i]);
		mem_free_set(&bearssl_ta_loaded, NULL);
		bearssl_ta_num = 0;
		return;
	}

	bearssl_ta = bearssl_ta_loaded;
}

static void
init_bearssl(void)
{
	ELOG
	char *ca_file = get_opt_str("connection.ssl.trusted_ca_file", NULL);

	if (ca_file && *ca_file) {
		bearssl_load_ta_file(ca_file);
	} else {
		bearssl_ta = elinks_bearssl_ta;
		bearssl_ta_num = elinks_bearssl_ta_num;
	}
}

static const char *
get_name_bearssl(struct module *xxx)
{
	ELOG
	return "BearSSL";
}

static void
done_bearssl(struct module *module)
{
	ELOG
	size_t i;

#ifdef CONFIG_OS_MACOS
	if (bearssl_rng_ready) {
		bearssl_rng_reseed();
		bearssl_write_seed();
	}
#endif
	if (!bearssl_ta_loaded) return;

	for (i = 0; i < bearssl_ta_num; i++)
		bearssl_free_ta(&bearssl_ta_loaded[i]);
	mem_free_set(&bearssl_ta_loaded, NULL);
	bearssl_ta = NULL;
	bearssl_ta_num = 0;
}

/* The no-verification validator. Only the first (server) certificate is
 * decoded; its key is all the handshake needs. */

static void
nv_start_chain(const br_x509_class **ctx, const char *server_name)
{
	ELOG
	struct elinks_bearssl_noverify *nv = (struct elinks_bearssl_noverify *)(void *)ctx;

	nv->cert_index = 0;
}

static void
nv_start_cert(const br_x509_class **ctx, uint32_t length)
{
	ELOG
	struct elinks_bearssl_noverify *nv = (struct elinks_bearssl_noverify *)(void *)ctx;

	if (nv->cert_index == 0)
		br_x509_decoder_init(&nv->decoder, NULL, NULL);
}

static void
nv_append(const br_x509_class **ctx, const unsigned char *buf, size_t len)
{
	ELOG
	struct elinks_bearssl_noverify *nv = (struct elinks_bearssl_noverify *)(void *)ctx;

	if (nv->cert_index == 0)
		br_x509_decoder_push(&nv->decoder, buf, len);
}

static void
nv_end_cert(const br_x509_class **ctx)
{
	ELOG
	struct elinks_bearssl_noverify *nv = (struct elinks_bearssl_noverify *)(void *)ctx;

	nv->cert_index++;
}

static unsigned
nv_end_chain(const br_x509_class **ctx)
{
	ELOG
	struct elinks_bearssl_noverify *nv = (struct elinks_bearssl_noverify *)(void *)ctx;

	if (nv->cert_index == 0)
		return BR_ERR_X509_EMPTY_CHAIN;
	return br_x509_decoder_get_pkey(&nv->decoder) ? 0 : BR_ERR_X509_INVALID_VALUE;
}

static const br_x509_pkey *
nv_get_pkey(const br_x509_class *const *ctx, unsigned *usages)
{
	ELOG
	struct elinks_bearssl_noverify *nv = (struct elinks_bearssl_noverify *)(void *)ctx;

	if (usages) *usages = BR_KEYTYPE_KEYX | BR_KEYTYPE_SIGN;
	return br_x509_decoder_get_pkey(&nv->decoder);
}

static const br_x509_class bearssl_noverify_vtable = {
	sizeof(struct elinks_bearssl_noverify),
	nv_start_chain,
	nv_start_cert,
	nv_append,
	nv_end_cert,
	nv_end_chain,
	nv_get_pkey
};

static union option_info bearssl_options[] = {
	INIT_OPT_BOOL("connection.ssl", N_("Verify certificates"),
		"cert_verify", OPT_ZERO, 1,
		N_("Verify the peer's SSL certificate against the trusted "
		"certification authorities and the server name.")),
	INIT_OPT_BOOL("connection.ssl", N_("Use HTTPS by default"),
		"https_by_default", OPT_ZERO, 0,
		N_("Use HTTPS when a URL scheme is not provided.")),
	INIT_OPT_STRING("connection.ssl", N_("Trusted CA file"),
		"trusted_ca_file", OPT_ZERO, "",
		N_("The location of a file containing certificates of "
		"trusted certification authorities in PEM format. "
		"ELinks then trusts these CAs instead of the built-in "
		"set (Mozilla's root store). If the file cannot be read, "
		"no certificate is trusted.\n"
		"\n"
		"If you change this option or the file, you must "
		"restart ELinks for the changes to take effect.")),

	NULL_OPTION_INFO,
};

static struct module bearssl_module = struct_module(
	/* name: */		"BearSSL",
	/* options: */		bearssl_options,
	/* events: */		NULL,
	/* submodules: */	NULL,
	/* data: */		NULL,
	/* init: */		NULL,
	/* done: */		done_bearssl,
	/* getname: */	get_name_bearssl
);

#endif /* USE_OPENSSL or CONFIG_GNUTLS or CONFIG_BEARSSL */

static union option_info ssl_options[] = {
	INIT_OPT_TREE("connection", N_("SSL"),
		"ssl", OPT_SORT,
		N_("SSL options.")),

	NULL_OPTION_INFO,
};

static struct module *ssl_modules[] = {
#ifdef USE_OPENSSL
	&openssl_module,
#elif defined(CONFIG_GNUTLS)
	&gnutls_module,
#elif defined(CONFIG_BEARSSL)
	&bearssl_module,
#endif
	NULL,
};

struct module ssl_module = struct_module(
	/* name: */		N_("SSL"),
	/* options: */		ssl_options,
	/* events: */		NULL,
	/* submodules: */	ssl_modules,
	/* data: */		NULL,
	/* init: */		NULL,
	/* done: */		NULL,
	/* getname: */	NULL
);

#ifdef CONFIG_BEARSSL
/* Names of the cipher suites enabled by br_ssl_client_init_full(). */
static const struct {
	uint16_t id;
	const char *name;
} bearssl_suite_names[] = {
	{ BR_TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256, "ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256" },
	{ BR_TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256, "ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256" },
	{ BR_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256, "ECDHE_ECDSA_WITH_AES_128_GCM_SHA256" },
	{ BR_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256, "ECDHE_RSA_WITH_AES_128_GCM_SHA256" },
	{ BR_TLS_ECDHE_ECDSA_WITH_AES_256_GCM_SHA384, "ECDHE_ECDSA_WITH_AES_256_GCM_SHA384" },
	{ BR_TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384, "ECDHE_RSA_WITH_AES_256_GCM_SHA384" },
	{ BR_TLS_ECDHE_ECDSA_WITH_AES_128_CCM, "ECDHE_ECDSA_WITH_AES_128_CCM" },
	{ BR_TLS_ECDHE_ECDSA_WITH_AES_256_CCM, "ECDHE_ECDSA_WITH_AES_256_CCM" },
	{ BR_TLS_ECDHE_ECDSA_WITH_AES_128_CCM_8, "ECDHE_ECDSA_WITH_AES_128_CCM_8" },
	{ BR_TLS_ECDHE_ECDSA_WITH_AES_256_CCM_8, "ECDHE_ECDSA_WITH_AES_256_CCM_8" },
	{ BR_TLS_ECDHE_ECDSA_WITH_AES_128_CBC_SHA256, "ECDHE_ECDSA_WITH_AES_128_CBC_SHA256" },
	{ BR_TLS_ECDHE_RSA_WITH_AES_128_CBC_SHA256, "ECDHE_RSA_WITH_AES_128_CBC_SHA256" },
	{ BR_TLS_ECDHE_ECDSA_WITH_AES_256_CBC_SHA384, "ECDHE_ECDSA_WITH_AES_256_CBC_SHA384" },
	{ BR_TLS_ECDHE_RSA_WITH_AES_256_CBC_SHA384, "ECDHE_RSA_WITH_AES_256_CBC_SHA384" },
	{ BR_TLS_ECDHE_ECDSA_WITH_AES_128_CBC_SHA, "ECDHE_ECDSA_WITH_AES_128_CBC_SHA" },
	{ BR_TLS_ECDHE_RSA_WITH_AES_128_CBC_SHA, "ECDHE_RSA_WITH_AES_128_CBC_SHA" },
	{ BR_TLS_ECDHE_ECDSA_WITH_AES_256_CBC_SHA, "ECDHE_ECDSA_WITH_AES_256_CBC_SHA" },
	{ BR_TLS_ECDHE_RSA_WITH_AES_256_CBC_SHA, "ECDHE_RSA_WITH_AES_256_CBC_SHA" },
	{ BR_TLS_ECDH_ECDSA_WITH_AES_128_GCM_SHA256, "ECDH_ECDSA_WITH_AES_128_GCM_SHA256" },
	{ BR_TLS_ECDH_RSA_WITH_AES_128_GCM_SHA256, "ECDH_RSA_WITH_AES_128_GCM_SHA256" },
	{ BR_TLS_ECDH_ECDSA_WITH_AES_256_GCM_SHA384, "ECDH_ECDSA_WITH_AES_256_GCM_SHA384" },
	{ BR_TLS_ECDH_RSA_WITH_AES_256_GCM_SHA384, "ECDH_RSA_WITH_AES_256_GCM_SHA384" },
	{ BR_TLS_ECDH_ECDSA_WITH_AES_128_CBC_SHA256, "ECDH_ECDSA_WITH_AES_128_CBC_SHA256" },
	{ BR_TLS_ECDH_RSA_WITH_AES_128_CBC_SHA256, "ECDH_RSA_WITH_AES_128_CBC_SHA256" },
	{ BR_TLS_ECDH_ECDSA_WITH_AES_256_CBC_SHA384, "ECDH_ECDSA_WITH_AES_256_CBC_SHA384" },
	{ BR_TLS_ECDH_RSA_WITH_AES_256_CBC_SHA384, "ECDH_RSA_WITH_AES_256_CBC_SHA384" },
	{ BR_TLS_ECDH_ECDSA_WITH_AES_128_CBC_SHA, "ECDH_ECDSA_WITH_AES_128_CBC_SHA" },
	{ BR_TLS_ECDH_RSA_WITH_AES_128_CBC_SHA, "ECDH_RSA_WITH_AES_128_CBC_SHA" },
	{ BR_TLS_ECDH_ECDSA_WITH_AES_256_CBC_SHA, "ECDH_ECDSA_WITH_AES_256_CBC_SHA" },
	{ BR_TLS_ECDH_RSA_WITH_AES_256_CBC_SHA, "ECDH_RSA_WITH_AES_256_CBC_SHA" },
	{ BR_TLS_RSA_WITH_AES_128_GCM_SHA256, "RSA_WITH_AES_128_GCM_SHA256" },
	{ BR_TLS_RSA_WITH_AES_256_GCM_SHA384, "RSA_WITH_AES_256_GCM_SHA384" },
	{ BR_TLS_RSA_WITH_AES_128_CCM, "RSA_WITH_AES_128_CCM" },
	{ BR_TLS_RSA_WITH_AES_256_CCM, "RSA_WITH_AES_256_CCM" },
	{ BR_TLS_RSA_WITH_AES_128_CCM_8, "RSA_WITH_AES_128_CCM_8" },
	{ BR_TLS_RSA_WITH_AES_256_CCM_8, "RSA_WITH_AES_256_CCM_8" },
	{ BR_TLS_RSA_WITH_AES_128_CBC_SHA256, "RSA_WITH_AES_128_CBC_SHA256" },
	{ BR_TLS_RSA_WITH_AES_256_CBC_SHA256, "RSA_WITH_AES_256_CBC_SHA256" },
	{ BR_TLS_RSA_WITH_AES_128_CBC_SHA, "RSA_WITH_AES_128_CBC_SHA" },
	{ BR_TLS_RSA_WITH_AES_256_CBC_SHA, "RSA_WITH_AES_256_CBC_SHA" },
	{ BR_TLS_ECDHE_ECDSA_WITH_3DES_EDE_CBC_SHA, "ECDHE_ECDSA_WITH_3DES_EDE_CBC_SHA" },
	{ BR_TLS_ECDHE_RSA_WITH_3DES_EDE_CBC_SHA, "ECDHE_RSA_WITH_3DES_EDE_CBC_SHA" },
	{ BR_TLS_ECDH_ECDSA_WITH_3DES_EDE_CBC_SHA, "ECDH_ECDSA_WITH_3DES_EDE_CBC_SHA" },
	{ BR_TLS_ECDH_RSA_WITH_3DES_EDE_CBC_SHA, "ECDH_RSA_WITH_3DES_EDE_CBC_SHA" },
	{ BR_TLS_RSA_WITH_3DES_EDE_CBC_SHA, "RSA_WITH_3DES_EDE_CBC_SHA" },
};
#endif

int
init_ssl_connection(struct socket *socket,
		    const char *server_name)
{
	ELOG
	static int initialized;
#ifdef USE_OPENSSL
	if (!initialized) {
		init_openssl();
		initialized = 1;
	}
	socket->ssl = SSL_new(context);
	if (!socket->ssl) return S_SSL_ERROR;

	if (!SSL_set_ex_data((ssl_t *)socket->ssl, socket_SSL_ex_data_idx, socket)) {
		SSL_free((ssl_t *)socket->ssl);
		socket->ssl = NULL;
		return S_SSL_ERROR;
	}

	/* If the server name is known, pass it to OpenSSL.
	 *
	 * The return value of SSL_set_tlsext_host_name is not
	 * documented.  The source shows that it returns 1 if
	 * successful; on error, it calls SSLerr and returns 0.  */
	if (server_name
	    && !SSL_set_tlsext_host_name((ssl_t *)socket->ssl, server_name)) {
		SSL_free((ssl_t *)socket->ssl);
		socket->ssl = NULL;
		return S_SSL_ERROR;
	}

#elif defined(CONFIG_GNUTLS)
	if (!initialized) {
		init_gnutls();
		initialized = 1;
	}
	ssl_t *state = (ssl_t *)mem_alloc(sizeof(ssl_t));

	if (!state) return S_SSL_ERROR;

	if (gnutls_init(state, GNUTLS_CLIENT) < 0) {
		/* DBG("sslinit %s", gnutls_strerror(ret)); */
		mem_free(state);
		return S_SSL_ERROR;
	}

	if (gnutls_cred_set(*state, GNUTLS_CRD_ANON, anon_cred) < 0) {
		/* DBG("sslanoncred %s", gnutls_strerror(ret)); */
		gnutls_deinit(*state);
		mem_free(state);
		return S_SSL_ERROR;
	}

	if (gnutls_cred_set(*state, GNUTLS_CRD_CERTIFICATE, xcred) < 0) {
		/* DBG("sslx509cred %s", gnutls_strerror(ret)); */
		gnutls_deinit(*state);
		mem_free(state);
		return S_SSL_ERROR;
	}

#ifdef HAVE_GNUTLS_PRIORITY_SET_DIRECT
	/* Disable OpenPGP certificates because they are not widely
	 * used and ELinks does not yet support verifying them.
	 * Besides, in GnuTLS < 2.4.0, they require the gnutls-extra
	 * library, whose GPLv3+ is not compatible with GPLv2 of
	 * ELinks.
	 *
	 * Disable TLS1.1 because https://bugzilla.novell.com/ does
	 * not reply to it and leaves the connection open so that
	 * ELinks does not detect an SSL error but rather times out.
	 * http://bugs.debian.org/cgi-bin/bugreport.cgi?bug=528661#25
	 *
	 * There is another gnutls_priority_set_direct call elsewhere
	 * in ELinks.  If you change the priorities here, please check
	 * whether that one needs to be changed as well.  */
	if (gnutls_priority_set_direct(*state,
				       "NORMAL:-VERS-TLS1.1:-VERS-SSL3.0",
				       NULL)) {
		gnutls_deinit(*state);
		mem_free(state);
		return S_SSL_ERROR;
	}
#else
	gnutls_set_default_priority(*state);
#endif
#if 0
	/* Deprecated functions */
	/* gnutls_handshake_set_private_extensions(*state, 1); */
	gnutls_cipher_set_priority(*state, cipher_priority);
	gnutls_kx_set_priority(*state, kx_priority);
	/* gnutls_certificate_type_set_priority(*state, cert_type_priority); */
#endif

	if (server_name
	    && gnutls_server_name_set(*state, GNUTLS_NAME_DNS, server_name,
				      strlen(server_name))) {
		gnutls_deinit(*state);
		mem_free(state);
		return S_SSL_ERROR;
	}

	socket->ssl = state;
#elif defined(CONFIG_BEARSSL)
	struct connection *conn = (struct connection *)socket->conn;
	struct elinks_bearssl *state;
	char *host;
	int verify;

	if (!initialized) {
		init_bearssl();
		initialized = 1;
	}

	/* The server name is sent and checked in its DNS (A-label) form. */
	host = get_uri_string(conn->proxied_uri, URI_DNS_HOST);
	if (!host) return S_SSL_ERROR;

	verify = socket->verify
		 && get_opt_bool("connection.ssl.cert_verify", NULL);
#ifdef CONFIG_GEMINI
	/* Gemini servers mostly use self-signed certificates; they are
	 * not checked. */
	if (conn->proxied_uri->protocol == PROTOCOL_GEMINI)
		verify = 0;
#endif

	/* BearSSL matches only DNS names, so a certificate for an IP
	 * address cannot be checked. */
	if (verify && is_ip_address(host, strlen(host))) {
		mem_free(host);
		return S_SSL_ERROR;
	}

	state = (struct elinks_bearssl *)mem_calloc(1, sizeof(*state));
	if (!state) {
		mem_free(host);
		return S_SSL_ERROR;
	}

	br_ssl_client_init_full(&state->sc, &state->xc, bearssl_ta, bearssl_ta_num);
	br_ssl_engine_set_buffer(&state->sc.eng, state->iobuf,
				 sizeof(state->iobuf), 1);
	if (!verify) {
		state->nv.vtable = &bearssl_noverify_vtable;
		br_ssl_engine_set_x509(&state->sc.eng, &state->nv.vtable);
	}

	if (!br_prng_seeder_system(NULL)) {
		/* BearSSL cannot seed itself here: give it fresh output of
		 * ELinks' generator, reseeded with the timing gathered so far. */
		unsigned char seed[32];

		bearssl_rng_init();
		if (bearssl_rng_reseed()) bearssl_rng_strong = 1;
		/* Without real entropy BearSSL is left unseeded, so the
		 * handshake fails (BR_ERR_NO_RANDOM) rather than run on a
		 * guessable seed. */
		if (bearssl_rng_strong) {
			br_hmac_drbg_generate(&bearssl_rng, seed, sizeof(seed));
			br_ssl_engine_inject_entropy(&state->sc.eng, seed,
						     sizeof(seed));
		}
	}

	if (!br_ssl_client_reset(&state->sc,
				 is_ip_address(host, strlen(host)) ? NULL : host,
				 0)) {
		mem_free(host);
		mem_free(state);
		return S_SSL_ERROR;
	}
	mem_free(host);

	socket->ssl = state;
#endif

	return S_OK;
}

void
done_ssl_connection(struct socket *socket)
{
	ELOG
	ssl_t *ssl = (ssl_t *)socket->ssl;

	if (!ssl) return;
#ifdef USE_OPENSSL
	SSL_free(ssl);
#elif defined(CONFIG_GNUTLS)
	gnutls_deinit(*ssl);
	mem_free(ssl);
#elif defined(CONFIG_BEARSSL)
	mem_free(ssl);
#endif
	socket->ssl = NULL;
}

char *
get_ssl_connection_cipher(struct socket *socket)
{
	ELOG
	ssl_t *ssl = (ssl_t *)socket->ssl;
	struct string str;

	if (!init_string(&str)) return NULL;

#ifdef USE_OPENSSL
	add_format_to_string(&str, "%ld-bit %s %s",
		SSL_get_cipher_bits(ssl, NULL),
		SSL_get_cipher_version(ssl),
		SSL_get_cipher_name(ssl));
#elif defined(CONFIG_GNUTLS)
	/* XXX: How to get other relevant parameters? */
	add_format_to_string(&str, "%s - %s - %s - %s - %s",
		gnutls_protocol_get_name(gnutls_protocol_get_version(*ssl)),
		gnutls_kx_get_name(gnutls_kx_get(*ssl)),
		gnutls_cipher_get_name(gnutls_cipher_get(*ssl)),
		gnutls_mac_get_name(gnutls_mac_get(*ssl)),
		gnutls_certificate_type_get_name(gnutls_certificate_type_get(*ssl)));
#elif defined(CONFIG_BEARSSL)
	br_ssl_session_parameters params;
	const char *version;
	const char *suite = NULL;
	size_t i;

	br_ssl_engine_get_session_parameters(&ssl->sc.eng, &params);
	switch (br_ssl_engine_get_version(&ssl->sc.eng)) {
	case BR_TLS10: version = "TLSv1.0"; break;
	case BR_TLS11: version = "TLSv1.1"; break;
	case BR_TLS12: version = "TLSv1.2"; break;
	default: version = "TLS"; break;
	}
	for (i = 0; i < sizeof_array(bearssl_suite_names); i++) {
		if (bearssl_suite_names[i].id == params.cipher_suite) {
			suite = bearssl_suite_names[i].name;
			break;
		}
	}
	if (suite)
		add_format_to_string(&str, "%s %s", version, suite);
	else
		add_format_to_string(&str, "%s 0x%04X", version,
				     (unsigned) params.cipher_suite);
#endif

	return str.source;
}

/* When CONFIG_SSL is defined, this implementation replaces the one in
 * src/util/random.c.  */
void
random_nonce(unsigned char buf[], size_t size)
{
	ELOG
#ifdef USE_OPENSSL
#ifdef HAVE_RAND_BYTES
	RAND_bytes(buf, size);
#else
	RAND_pseudo_bytes(buf, size);
#endif
#elif defined(CONFIG_GNUTLS)
	gcry_create_nonce(buf, size);
#elif defined(CONFIG_BEARSSL)
	bearssl_rng_init();
	br_hmac_drbg_generate(&bearssl_rng, buf, size);
#else
# error unsupported SSL library
#endif
}
