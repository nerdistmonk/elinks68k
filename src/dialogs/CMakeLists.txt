if(CONFIG_EXMODE)
	target_sources(elinks PRIVATE exmode.c)
endif()
target_sources(elinks PRIVATE document.c download.c edit.c info.c menu.c options.c progress.c status.c tabs.c)
