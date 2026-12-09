if(CONFIG_INTERLINK)
	target_sources(elinks PRIVATE interlink.c)
endif()
target_sources(elinks PRIVATE event.c main.c module.c select.c timer.c version.c)
