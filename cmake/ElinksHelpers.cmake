# Helper functions shared by the ELinks CMake build.

include(CheckIncludeFile)
include(CheckSymbolExists)
include(CheckCSourceCompiles)
include(CheckTypeSize)

find_package(PkgConfig REQUIRED)

# Link libraries collected for the elinks binary.
set(ELINKS_DEPS "")

# _elinks_static_libs(<out> <ldflags...>)
# Resolve -l<name> flags to static archives where one exists.
function(_elinks_static_libs out)
	set(result "")
	set(dirs "")
	foreach(flag IN LISTS ARGN)
		if(flag MATCHES "^-L(.+)$")
			list(APPEND dirs "${CMAKE_MATCH_1}")
		elseif(flag MATCHES "^-l(.+)$")
			set(name "${CMAKE_MATCH_1}")
			unset(_elinks_static_lib CACHE)
			find_library(_elinks_static_lib NAMES "lib${name}.a" HINTS ${dirs})
			if(_elinks_static_lib)
				list(APPEND result "${_elinks_static_lib}")
			else()
				list(APPEND result "${flag}")
			endif()
			unset(_elinks_static_lib CACHE)
		else()
			list(APPEND result "${flag}")
		endif()
	endforeach()
	set(${out} "${result}" PARENT_SCOPE)
endfunction()

# elinks_pkg(<var> <module-spec> [REQUIRED] [STATIC])
#
# Look up a pkg-config module. On success an imported INTERFACE target
# elinks_dep_<var> is created, and <var>_FOUND, <var>_VERSION and
# <var>_TARGET are set in the caller's scope. STATIC forces static linking
# of this dependency even when ELINKS_STATIC is off.
function(elinks_pkg var spec)
	cmake_parse_arguments(A "REQUIRED;STATIC" "" "" ${ARGN})
	set(static ${ELINKS_STATIC})
	if(A_STATIC)
		set(static ON)
	endif()

	pkg_check_modules(PC_${var} QUIET "${spec}")
	if(NOT PC_${var}_FOUND)
		if(A_REQUIRED)
			message(FATAL_ERROR "Dependency '${spec}' not found (pkg-config)")
		endif()
		set(${var}_FOUND FALSE PARENT_SCOPE)
		return()
	endif()

	set(tgt elinks_dep_${var})
	if(NOT TARGET ${tgt})
		add_library(${tgt} INTERFACE IMPORTED GLOBAL)
		if(static)
			_elinks_static_libs(libs ${PC_${var}_STATIC_LDFLAGS})
			target_include_directories(${tgt} INTERFACE ${PC_${var}_STATIC_INCLUDE_DIRS})
			target_compile_options(${tgt} INTERFACE ${PC_${var}_STATIC_CFLAGS_OTHER})
			target_link_libraries(${tgt} INTERFACE ${libs})
		else()
			target_include_directories(${tgt} INTERFACE ${PC_${var}_INCLUDE_DIRS})
			target_compile_options(${tgt} INTERFACE ${PC_${var}_CFLAGS_OTHER})
			target_link_libraries(${tgt} INTERFACE ${PC_${var}_LINK_LIBRARIES} ${PC_${var}_LDFLAGS_OTHER})
		endif()
	endif()

	message(STATUS "Dependency ${spec}: found ${PC_${var}_VERSION}")
	set(${var}_FOUND TRUE PARENT_SCOPE)
	set(${var}_VERSION "${PC_${var}_VERSION}" PARENT_SCOPE)
	set(${var}_TARGET ${tgt} PARENT_SCOPE)
endfunction()

# elinks_lib(<var> <library-name> [REQUIRED] [PATHS dir...])
#
# Plain library lookup, used where pkg-config metadata is not available.
function(elinks_lib var name)
	cmake_parse_arguments(A "REQUIRED" "" "PATHS" ${ARGN})
	set(names ${name})
	if(ELINKS_STATIC)
		set(names lib${name}.a ${name})
	endif()
	find_library(ELINKS_LIB_${var} NAMES ${names} HINTS ${A_PATHS})
	if(NOT ELINKS_LIB_${var})
		if(A_REQUIRED)
			message(FATAL_ERROR "Library '${name}' not found")
		endif()
		set(${var}_FOUND FALSE PARENT_SCOPE)
		return()
	endif()
	set(tgt elinks_dep_${var})
	if(NOT TARGET ${tgt})
		add_library(${tgt} INTERFACE IMPORTED GLOBAL)
		target_link_libraries(${tgt} INTERFACE "${ELINKS_LIB_${var}}")
	endif()
	message(STATUS "Library ${name}: ${ELINKS_LIB_${var}}")
	set(${var}_FOUND TRUE PARENT_SCOPE)
	set(${var}_VERSION "" PARENT_SCOPE)
	set(${var}_TARGET ${tgt} PARENT_SCOPE)
endfunction()

# elinks_use(<var>) - add a found dependency to the elinks link line.
macro(elinks_use var)
	if(${var}_FOUND)
		list(APPEND ELINKS_DEPS ${${var}_TARGET})
	endif()
endmacro()

# elinks_header(<header> <var>) - define <var> to 1 when <header> exists.
macro(elinks_header header var)
	check_include_file("${header}" ${var})
endmacro()

# elinks_function(<var> <symbol> <headers> [DEFS d...] [LIBS l...])
#
# Define <var> to 1 when <symbol> is declared in <headers> and links.
function(elinks_function var func headers)
	cmake_parse_arguments(A "" "" "DEFS;LIBS" ${ARGN})
	set(CMAKE_REQUIRED_DEFINITIONS ${CMAKE_REQUIRED_DEFINITIONS} ${A_DEFS})
	set(CMAKE_REQUIRED_LIBRARIES ${A_LIBS})
	set(key "ELINKS_HAVE_${func}")
	if(A_LIBS)
		string(MAKE_C_IDENTIFIER "${key}_${A_LIBS}" key)
	endif()
	check_symbol_exists(${func} "${headers}" ${key})
	if(${key})
		set(${var} 1 PARENT_SCOPE)
	else()
		set(${var} "" PARENT_SCOPE)
	endif()
endfunction()

# elinks_compiles(<var> <code>) - define <var> to 1 when <code> compiles.
function(elinks_compiles var code)
	set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
	check_c_source_compiles("${code}" ELINKS_COMPILES_${var})
	if(ELINKS_COMPILES_${var})
		set(${var} 1 PARENT_SCOPE)
	else()
		set(${var} "" PARENT_SCOPE)
	endif()
endfunction()

# elinks_links(<var> <code> [LIBS l...]) - define <var> to 1 when <code> links.
function(elinks_links var code)
	cmake_parse_arguments(A "" "" "LIBS" ${ARGN})
	set(CMAKE_REQUIRED_LIBRARIES ${A_LIBS})
	set(key "ELINKS_LINKS_${var}")
	if(A_LIBS)
		string(MAKE_C_IDENTIFIER "${key}_${A_LIBS}" key)
	endif()
	check_c_source_compiles("${code}" ${key})
	if(${key})
		set(${var} 1 PARENT_SCOPE)
	else()
		set(${var} "" PARENT_SCOPE)
	endif()
endfunction()

# elinks_test_program(<name> SOURCES s... [NO_TESTDEPS] [DEFS d...]
#                     [INCLUDES dir...] [LIBS l...])
#
# Build a unit-test helper program from extra sources plus ELINKS_TESTDEPS.
# INCLUDES are relative to the current directory and, as with Meson's
# include_directories(), are added for both the source and the build tree.
function(elinks_test_program name)
	cmake_parse_arguments(A "NO_TESTDEPS" "" "SOURCES;DEFS;INCLUDES;LIBS" ${ARGN})
	set(srcs ${A_SOURCES})
	if(NOT A_NO_TESTDEPS)
		list(APPEND srcs ${ELINKS_TESTDEPS})
	endif()
	add_executable(${name} ${srcs})
	target_compile_definitions(${name} PRIVATE ${A_DEFS})
	target_compile_options(${name} PRIVATE ${ELINKS_EXTRA_FLAGS})
	set(incs ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_CURRENT_SOURCE_DIR})
	foreach(dir IN LISTS A_INCLUDES)
		cmake_path(ABSOLUTE_PATH dir BASE_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} NORMALIZE OUTPUT_VARIABLE src_dir)
		cmake_path(ABSOLUTE_PATH dir BASE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR} NORMALIZE OUTPUT_VARIABLE bin_dir)
		list(APPEND incs ${bin_dir} ${src_dir})
	endforeach()
	target_include_directories(${name} PRIVATE ${incs})
	# Headers of the dependencies (vendored ones are not in a system
	# include directory); the programs do not link them.
	foreach(dep IN LISTS ELINKS_DEPS)
		if(TARGET ${dep})
			target_include_directories(${name} PRIVATE
				$<TARGET_PROPERTY:${dep},INTERFACE_INCLUDE_DIRECTORIES>)
		endif()
	endforeach()
	target_link_libraries(${name} PRIVATE ${A_LIBS})
endfunction()

# elinks_script_test(<name> <script> [SERIAL])
#
# Register a shell-script test that runs in the current build directory
# with TEST_LIB pointing at test/libtest.sh.
function(elinks_script_test name script)
	cmake_parse_arguments(A "SERIAL" "" "" ${ARGN})
	add_test(NAME ${name}
		COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/${script}
		WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
	set_tests_properties(${name} PROPERTIES
		ENVIRONMENT "TEST_LIB=${PROJECT_SOURCE_DIR}/test/libtest.sh"
		TIMEOUT 30)
	if(A_SERIAL)
		set_tests_properties(${name} PROPERTIES RUN_SERIAL TRUE)
	endif()
endfunction()
