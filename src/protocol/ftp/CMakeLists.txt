target_sources(elinks PRIVATE ftp.c)

if(ELINKS_TEST)
	elinks_test_program(ftp-parser SOURCES ftp-parser.c ../date.c ../ftpparse.c
		DEFS HAVE_CONFIG_H INCLUDES . ../.. ../../.. LIBS ${ICONV_TARGET})
	elinks_script_test(ftp-parser test-ftp-parser SERIAL)
endif()
