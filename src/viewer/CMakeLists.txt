add_subdirectory(dump)
add_subdirectory(text)
target_sources(elinks PRIVATE action.c timer.c viewer.c)
