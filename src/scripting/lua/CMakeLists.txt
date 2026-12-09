#INCLUDES += $(LUA_CFLAGS)
target_sources(elinks PRIVATE lua.c hooks.c core.c)
