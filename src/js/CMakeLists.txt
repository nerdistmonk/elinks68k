if(CONFIG_ECMASCRIPT_SMJS OR CONFIG_QUICKJS)
	# fetch.js as a C array (what `xxd -i` gives), plus a terminating zero
	# byte not counted in fetch_js_len: JS_Eval() needs buf[len] == '\0'.
	set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS fetch.js)
	file(READ "${CMAKE_CURRENT_SOURCE_DIR}/fetch.js" _fetch_hex HEX)
	string(LENGTH "${_fetch_hex}" _fetch_len)
	math(EXPR _fetch_len "${_fetch_len} / 2")
	string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1, " _fetch_hex "${_fetch_hex}")
	file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/fetch.h" CONTENT
		"unsigned char fetch_js[] = {\n${_fetch_hex}0x00\n};\nunsigned int fetch_js_len = ${_fetch_len};\n")
	target_include_directories(elinks PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/..")
endif()

# localStorage: sqlite, or a plain file where there is no sqlite (Mac OS).
if(CONFIG_OS_MACOS)
	set(_ls_db localstorage-file.c)
else()
	set(_ls_db localstorage-db.c)
endif()

if(CONFIG_ECMASCRIPT_SMJS)
	target_sources(elinks PRIVATE ecmascript.cpp ecmascript-c.cpp ${_ls_db} spidermonkey.cpp timer.cpp)
	add_subdirectory(spidermonkey)
endif()

if(CONFIG_ECMASCRIPT_SMJS OR CONFIG_SCRIPTING_SPIDERMONKEY)
	target_sources(elinks PRIVATE spidermonkey-shared.cpp)
endif()

if(CONFIG_MUJS)
	target_sources(elinks PRIVATE ecmascript.c ecmascript-c.c ${_ls_db} mujs.c timer.cpp)
	add_subdirectory(mujs)
endif()

if(CONFIG_QUICKJS)
	target_sources(elinks PRIVATE ecmascript.c ecmascript-c.c ${_ls_db} quickjs.c timer.cpp)
	add_subdirectory(quickjs)
endif()

if(CONFIG_LIBDOM)
	add_subdirectory(libdom)
endif()

if(ELINKS_TEST AND CONFIG_ECMASCRIPT)
	add_subdirectory(test)
endif()
