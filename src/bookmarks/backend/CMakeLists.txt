if(CONFIG_XBEL_BOOKMARKS)
	target_sources(elinks PRIVATE xbel.c)
endif()
target_sources(elinks PRIVATE common.c default.c)
