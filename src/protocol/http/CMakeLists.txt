if(CONFIG_GSSAPI)
	target_sources(elinks PRIVATE http_negotiate.c)
endif()
target_sources(elinks PRIVATE blacklist.c codes.c http.c post.c)
