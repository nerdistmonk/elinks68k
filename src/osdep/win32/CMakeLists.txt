target_sources(elinks PRIVATE overrides.c win32.c)
if(NOT CONFIG_WIN32_VT100_NATIVE)
	target_sources(elinks PRIVATE vt100.c)
endif()
