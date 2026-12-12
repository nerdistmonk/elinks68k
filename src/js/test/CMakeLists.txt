elinks_test_program(localstorage-file-test SOURCES localstorage-file-test.c ../localstorage-file.c
	DEFS HAVE_CONFIG_H INCLUDES . .. ../.. ../../.. LIBS ${ICONV_TARGET})
add_test(NAME localstorage-file-test COMMAND localstorage-file-test
	WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(localstorage-file-test PROPERTIES TIMEOUT 30)
