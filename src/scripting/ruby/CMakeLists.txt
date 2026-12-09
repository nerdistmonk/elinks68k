#INCLUDES += $(RUBY_CFLAGS)
target_sources(elinks PRIVATE ruby.c hooks.c core.c)
