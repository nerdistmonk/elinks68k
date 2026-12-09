if(CONFIG_SSL)
	add_subdirectory(ssl)
endif()
target_sources(elinks PRIVATE connection.c dns.c progress.c socket.c state.c)
