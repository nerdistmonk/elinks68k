#INCLUDES += $(GUILE_CFLAGS)
target_sources(elinks PRIVATE guile.c hooks.c core.c)
