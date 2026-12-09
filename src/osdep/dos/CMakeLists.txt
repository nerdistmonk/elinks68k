configure_file(elinks.lsm.in elinks.lsm @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/elinks.lsm DESTINATION /appinfo)

target_sources(elinks PRIVATE dos.c)
