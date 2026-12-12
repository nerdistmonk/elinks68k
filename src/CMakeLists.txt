if(CONFIG_OS_MACOS)
	# Retro68: builds elinks.bin (MacBinary), elinks.dsk and elinks.APPL.
	# Memory partition (SIZE resource): scripted pages need much more.
	if(CONFIG_QUICKJS)
		set(ELINKS_MAC_PREFERRED_MB 32)
		set(ELINKS_MAC_MINIMUM_MB 16)
	else()
		set(ELINKS_MAC_PREFERRED_MB 16)
		set(ELINKS_MAC_MINIMUM_MB 8)
	endif()
	configure_file(osdep/macos/elinks.r.in
		${CMAKE_CURRENT_BINARY_DIR}/elinks.r @ONLY)
	add_application(elinks vernum.c
		${CMAKE_CURRENT_BINARY_DIR}/elinks.r
		osdep/macos/icons.r
		TYPE APPL CREATOR ELNK)
	# Only elinks.bin gets the flag (and so the icons).
	find_package(Python3 REQUIRED COMPONENTS Interpreter)
	add_custom_command(OUTPUT elinks.bin APPEND
		COMMAND Python3::Interpreter
			${CMAKE_CURRENT_SOURCE_DIR}/osdep/macos/set-bundle-bit.py
			elinks.bin)
	# Open Transport, from Apple's MPW libraries. Their objects keep one
	# section per function; -gc-sections drops the XTI and C++ parts,
	# which need MPW's runtime.
	target_link_libraries(elinks PRIVATE OpenTransport OpenTransportApp OpenTptInet)
	target_link_options(elinks PRIVATE -Wl,-gc-sections)
else()
	add_executable(elinks vernum.c)
endif()

set_source_files_properties(vernum.c PROPERTIES
	COMPILE_DEFINITIONS "BUILD_ID=\"${ELINKS_BUILD_ID}\"")

if(CONFIG_BOOKMARKS)
	add_subdirectory(bookmarks)
endif()
if(CONFIG_COOKIES)
	add_subdirectory(cookies)
endif()
if(CONFIG_DOM)
	add_subdirectory(dom)
endif()
if(CONFIG_ECMASCRIPT)
	add_subdirectory(js)
endif()
if(CONFIG_FORMHIST)
	add_subdirectory(formhist)
endif()
if(CONFIG_GLOBHIST)
	add_subdirectory(globhist)
endif()
if(CONFIG_SCRIPTING)
	add_subdirectory(scripting)
endif()

add_subdirectory(bfu)
add_subdirectory(cache)
add_subdirectory(config)
add_subdirectory(dialogs)
add_subdirectory(document)
add_subdirectory(encoding)
add_subdirectory(intl)
add_subdirectory(main)
add_subdirectory(mime)
add_subdirectory(network)
add_subdirectory(osdep)
add_subdirectory(protocol)
add_subdirectory(session)
add_subdirectory(terminal)
add_subdirectory(util)
add_subdirectory(viewer)

target_include_directories(elinks PRIVATE
	${PROJECT_BINARY_DIR} ${PROJECT_SOURCE_DIR}
	${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_CURRENT_SOURCE_DIR})

target_compile_definitions(elinks PRIVATE HAVE_CONFIG_H)
target_compile_options(elinks PRIVATE ${ELINKS_EXTRA_FLAGS}
	"$<$<COMPILE_LANGUAGE:CXX>:${ELINKS_EXTRA_CXX_FLAGS}>")
target_link_libraries(elinks PRIVATE ${ELINKS_DEPS})

if(ELINKS_STATIC)
	target_link_options(elinks PRIVATE -static)
endif()
if(ELINKS_TCC_LIB)
	target_link_libraries(elinks PRIVATE ${ELINKS_TCC_LIB})
endif()

if(NOT CONFIG_OS_MACOS)
	install(TARGETS elinks RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()
