if(CONFIG_DGI)
	target_sources(elinks PRIVATE dgi.c)
endif()
if(CONFIG_MAILCAP)
	target_sources(elinks PRIVATE mailcap.c)
endif()
if(CONFIG_MIMETYPES)
	target_sources(elinks PRIVATE mimetypes.c)
endif()

target_sources(elinks PRIVATE common.c default.c)

if(CONFIG_MAILCAP AND (ELINKS_TEST_MAILCAP OR ELINKS_TEST))
	set(mailcap_cache_files common.c mailcap.c ${PROJECT_SOURCE_DIR}/src/osdep/osdep.c)

	if(CONFIG_NLS AND NOT CONFIG_GETTEXT)
		foreach(f bindtextdom dcgettext dcigettext dcngettext dgettext dngettext explodename
				finddomain gettext intl-compat l10nflist libintl loadmsgcat localcharset
				localealias ngettext plural textdomain)
			list(APPEND mailcap_cache_files ${PROJECT_SOURCE_DIR}/src/intl/gettext/${f}.c)
		endforeach()
	endif()

	if(CONFIG_GETTEXT)
		list(APPEND mailcap_cache_files
			${PROJECT_SOURCE_DIR}/src/intl/libintl.c
			${PROJECT_SOURCE_DIR}/src/util/env.c)
	endif()

	elinks_test_program(mailcap-cache SOURCES ${mailcap_cache_files}
		DEFS HAVE_CONFIG_H TEST_MAILCAP INCLUDES . .. ../.. ../../..
		LIBS ${MOZJS_TARGET} ${QUICKJS_TARGET} ${X11_TARGET})
	elinks_script_test(mailcap-cache test-mailcap-cache)
endif()
