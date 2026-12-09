#INCLUDES += $(PERL_CFLAGS)

target_sources(elinks PRIVATE perl.c hooks.c core.c)
