#INCLUDES += $(TRE_CFLAGS)

if(CONFIG_MARKS)
	target_sources(elinks PRIVATE marks.c)
endif()

target_sources(elinks PRIVATE draw.c form.c link.c search.c textarea.c view.c vs.c)
