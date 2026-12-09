#INCLUDES += $(GNUTLS_CFLAGS) $(OPENSSL_CFLAGS)

target_sources(elinks PRIVATE auth.c dialogs.c digest.c)
