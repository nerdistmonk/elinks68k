add_subdirectory(css)
add_subdirectory(sgml)
target_sources(elinks PRIVATE configuration.c node.c select.c stack.c scanner.c)

if(ELINKS_TEST)
	add_subdirectory(test)
endif()
