if(CONFIG_GETTEXT)
	target_sources(elinks PRIVATE libintl.c)
elseif(CONFIG_NLS)
	add_subdirectory(gettext)
endif()

target_sources(elinks PRIVATE charsets.c)

if(CONFIG_UTF8)
	target_sources(elinks PRIVATE width.c)
endif()
