add_subdirectory(qs_parse)

if(NOT CONFIG_SMALL)
	target_sources(elinks PRIVATE fastfind.c)
endif()
if(CONFIG_CSS OR CONFIG_BITTORRENT)
	target_sources(elinks PRIVATE scanner.c)
endif()

if(CONFIG_MEMCOUNT)
	target_sources(elinks PRIVATE memcount.cpp)
endif()

if(CONFIG_DEBUG)
	target_sources(elinks PRIVATE memdebug.c)
endif()

if(CONFIG_DOM)
	target_sources(elinks PRIVATE scanner.c)
endif()

if(CONFIG_BITTORRENT)
	if(CONFIG_OWN_LIBC OR NOT CONFIG_OPENSSL)
		target_sources(elinks PRIVATE sha1.c)
	endif()
endif()

target_sources(elinks PRIVATE base64.c color.c conv.c env.c error.c file.c hash.c md5.c memlist.c memory.c random.c secsave.c snprintf.c string.c time.c)
