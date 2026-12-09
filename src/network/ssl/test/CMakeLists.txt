elinks_test_program(match-hostname-test SOURCES match-hostname-test.c ../match-hostname.c
	DEFS HAVE_CONFIG_H INCLUDES . .. ../.. ../../.. ../../../.. LIBS ${ICONV_TARGET})
add_test(NAME match-hostname-test COMMAND match-hostname-test)
set_tests_properties(match-hostname-test PROPERTIES TIMEOUT 30)
