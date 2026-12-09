target_sources(elinks PRIVATE cookies.c dialogs.c path.c parser.c)

if(ELINKS_TEST)
	elinks_test_program(cookies-t NO_TESTDEPS SOURCES cookies-t.c path.c INCLUDES ..)
	elinks_script_test(cookies test-cookies-t)

	elinks_test_program(parsetst SOURCES parser.c parsetst.c
		DEFS HAVE_CONFIG_H INCLUDES . .. ../.. LIBS ${ICONV_TARGET})
endif()
