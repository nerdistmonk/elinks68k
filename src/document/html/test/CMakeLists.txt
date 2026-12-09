elinks_test_program(parse-meta-refresh-test
	SOURCES parse-meta-refresh-test.c ../parse-meta-refresh.c
	DEFS HAVE_CONFIG_H INCLUDES . .. ../.. ../../.. ../../../.. LIBS ${ICONV_TARGET})
add_test(NAME parse-meta-refresh COMMAND parse-meta-refresh-test)
set_tests_properties(parse-meta-refresh PROPERTIES TIMEOUT 30)
