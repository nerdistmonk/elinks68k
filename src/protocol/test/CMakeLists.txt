elinks_pkg(TEST_IDN2 libidn2 REQUIRED)

elinks_test_program(uri-test SOURCES uri-test.c stub.c ../protocol.c ../uri.c
	DEFS HAVE_CONFIG_H INCLUDES . .. ../.. ../../.. ../../../..
	LIBS ${ICONV_TARGET} ${TEST_IDN2_TARGET} ${LIBDOM_TARGET} ${MOZJS_TARGET}
		${QUICKJS_TARGET} ${WATT_TARGET})

elinks_script_test(normalize-uri test-normalize-uri)
elinks_script_test(get-translated-uri test-get-translated-uri)
