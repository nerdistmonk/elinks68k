#INCLUDES += $(GNUTLS_CFLAGS) $(OPENSSL_CFLAGS)

target_sources(elinks PRIVATE bencoding.c bittorrent.c common.c connection.c dialogs.c peerconnect.c peerwire.c piececache.c tracker.c)
