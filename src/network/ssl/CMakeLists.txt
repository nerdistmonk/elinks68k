target_sources(elinks PRIVATE match-hostname.c ssl.c socket.c)
if(ELINKS_TEST)
	add_subdirectory(test)
endif()
