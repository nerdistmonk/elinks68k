if(CONFIG_ECMASCRIPT_SMJS OR CONFIG_QUICKJS)
	find_program(XXD_EXECUTABLE xxd REQUIRED)
	execute_process(COMMAND ${XXD_EXECUTABLE} -i fetch.js fetch.h
		WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
		COMMAND_ERROR_IS_FATAL ANY)
endif()

if(CONFIG_ECMASCRIPT_SMJS)
	target_sources(elinks PRIVATE ecmascript.cpp ecmascript-c.cpp localstorage-db.c spidermonkey.cpp timer.cpp)
	add_subdirectory(spidermonkey)
endif()

if(CONFIG_ECMASCRIPT_SMJS OR CONFIG_SCRIPTING_SPIDERMONKEY)
	target_sources(elinks PRIVATE spidermonkey-shared.cpp)
endif()

if(CONFIG_MUJS)
	target_sources(elinks PRIVATE ecmascript.c ecmascript-c.c localstorage-db.c mujs.c timer.cpp)
	add_subdirectory(mujs)
endif()

if(CONFIG_QUICKJS)
	target_sources(elinks PRIVATE ecmascript.c ecmascript-c.c localstorage-db.c quickjs.c timer.cpp)
	add_subdirectory(quickjs)
endif()

if(CONFIG_LIBDOM)
	add_subdirectory(libdom)
endif()
