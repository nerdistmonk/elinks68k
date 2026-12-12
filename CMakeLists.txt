cmake_minimum_required(VERSION 3.20)

project(elinks VERSION 0.20.1 LANGUAGES C CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
	set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)

# CMake cannot read the pointer size out of Retro68's linked test programs;
# GNUInstallDirs warns without it. 68k Mac OS pointers are 32-bit.
if(CMAKE_SYSTEM_NAME STREQUAL "Retro68" AND NOT CMAKE_SIZEOF_VOID_P)
	set(CMAKE_SIZEOF_VOID_P 4)
endif()

include(GNUInstallDirs)
list(APPEND CMAKE_MODULE_PATH ${PROJECT_SOURCE_DIR}/cmake)
include(ElinksOptions)
include(ElinksHelpers)

add_compile_definitions(_FILE_OFFSET_BITS=64)
add_compile_options(-Wall)
set(CMAKE_REQUIRED_DEFINITIONS -D_FILE_OFFSET_BITS=64)

# ---------------------------------------------------------------------------
# Build identification

set(ELINKS_BUILD_ID "")
find_package(Git QUIET)
if(GIT_FOUND AND EXISTS ${PROJECT_SOURCE_DIR}/.git)
	execute_process(COMMAND ${GIT_EXECUTABLE} --git-dir=${PROJECT_SOURCE_DIR}/.git rev-parse HEAD
		OUTPUT_VARIABLE ELINKS_BUILD_ID OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
	execute_process(COMMAND ${GIT_EXECUTABLE} diff-index --quiet HEAD
		WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
		RESULT_VARIABLE git_dirty OUTPUT_QUIET ERROR_QUIET)
	if(git_dirty EQUAL 1)
		string(APPEND ELINKS_BUILD_ID "-dirty")
	endif()
endif()

set(VERSION ${PROJECT_VERSION})
set(PACKAGE ${PROJECT_NAME})
string(TIMESTAMP DATE "%Y-%m-%d")

# ---------------------------------------------------------------------------
# Feature configuration (config.h)

set(CONFIG_LARGEFILE ${ELINKS_LARGEFILE})
set(CONFIG_BOOKMARKS ${ELINKS_BOOKMARKS})
set(CONFIG_XBEL_BOOKMARKS ${ELINKS_XBEL})
set(CONFIG_SCRIPTING_SPIDERMONKEY ${ELINKS_SM_SCRIPTING})
set(CONFIG_NLS ${ELINKS_NLS})
set(CONFIG_GETTEXT ${ELINKS_GETTEXT})

set(CONFIG_COOKIES ${ELINKS_COOKIES})
set(CONFIG_FORMHIST ${ELINKS_FORMHIST})
set(CONFIG_GLOBHIST ${ELINKS_GLOBHIST})
set(CONFIG_MAILCAP ${ELINKS_MAILCAP})
set(CONFIG_MIMETYPES ${ELINKS_MIMETYPES})
set(CONFIG_IPV6 ${ELINKS_IPV6})
set(CONFIG_BITTORRENT ${ELINKS_BITTORRENT})
set(CONFIG_DATA ${ELINKS_DATA})
set(CONFIG_GEMINI ${ELINKS_GEMINI})
set(CONFIG_SPARTAN ${ELINKS_SPARTAN})
set(CONFIG_KITTY ${ELINKS_KITTY})

set(CONFIG_URI_REWRITE ${ELINKS_URI_REWRITE})
set(CONFIG_CGI ${ELINKS_CGI})
set(CONFIG_DGI ${ELINKS_DGI})
set(CONFIG_FINGER ${ELINKS_FINGER})
set(CONFIG_FSP ${ELINKS_FSP})
set(CONFIG_FSP2 ${ELINKS_FSP2})
set(CONFIG_FTP ${ELINKS_FTP})
set(CONFIG_SFTP ${ELINKS_SFTP})
set(CONFIG_GOPHER ${ELINKS_GOPHER})
set(CONFIG_NNTP ${ELINKS_NNTP})
set(CONFIG_SMB ${ELINKS_SMB})
set(CONFIG_MOUSE ${ELINKS_MOUSE})
set(CONFIG_SYSMOUSE ${ELINKS_SYSMOUSE})
set(CONFIG_88_COLORS ${ELINKS_88_COLORS})

set(CONFIG_256_COLORS ${ELINKS_256_COLORS})
set(CONFIG_TRUE_COLOR ${ELINKS_TRUE_COLOR})
set(CONFIG_EXMODE ${ELINKS_EXMODE})
set(CONFIG_LEDS ${ELINKS_LEDS})
set(CONFIG_MARKS ${ELINKS_MARKS})
set(CONFIG_CSS ${ELINKS_CSS})
set(CONFIG_DOM ${ELINKS_HTML_HIGHLIGHT})

set(CONFIG_BACKTRACE ${ELINKS_BACKTRACE})
set(CONFIG_NO_ROOT_EXEC ${ELINKS_NO_ROOT})
set(CONFIG_DEBUG ${ELINKS_WITHDEBUG})
set(CONFIG_MEMCOUNT ${ELINKS_MEMCOUNT})
set(CONFIG_FASTMEM ${ELINKS_FASTMEM})
set(CONFIG_OWN_LIBC ${ELINKS_OWN_LIBC})
set(CONFIG_SMALL ${ELINKS_SMALL})
set(CONFIG_UTF8 ${ELINKS_UTF_8})

set(CONFIG_XTERM ${ELINKS_XTERM})
set(CONFIG_GPM ${ELINKS_GPM})
set(CONFIG_TERMINFO ${ELINKS_TERMINFO})
set(CONFIG_GZIP ${ELINKS_ZLIB})
set(CONFIG_BZIP2 ${ELINKS_BZLIB})
set(CONFIG_BROTLI ${ELINKS_BROTLI})

set(CONFIG_ZSTD ${ELINKS_ZSTD})
set(CONFIG_IDN2 ${ELINKS_IDN})
set(CONFIG_LZMA ${ELINKS_LZMA})
set(CONFIG_GSSAPI ${ELINKS_GSSAPI})
set(CONFIG_ECMASCRIPT_SMJS ${ELINKS_SPIDERMONKEY})
set(CONFIG_SCRIPTING_GUILE ${ELINKS_GUILE})
set(CONFIG_SCRIPTING_PERL ${ELINKS_PERL})
set(CONFIG_SCRIPTING_PYTHON ${ELINKS_PYTHON})
set(CONFIG_LIBRSVG ${ELINKS_LIBRSVG})
set(CONFIG_LIBSIXEL ${ELINKS_LIBSIXEL})
set(CONFIG_LIBWEBP ${ELINKS_LIBWEBP})
set(CONFIG_LIBAVIF ${ELINKS_LIBAVIF})
set(CONFIG_LIBJXL ${ELINKS_LIBJXL})

set(CONFIG_REPRODUCIBLE ${ELINKS_REPRODUCIBLE})
set(SOURCE_DATE_EPOCH "${ELINKS_SOURCE_DATE_EPOCH}")

if(NOT ELINKS_LUAPKG STREQUAL "")
	set(CONFIG_SCRIPTING_LUA ON)
else()
	set(CONFIG_SCRIPTING_LUA OFF)
endif()

set(CONFIG_TRE ${ELINKS_TRE})
set(CONFIG_SCRIPTING_RUBY ${ELINKS_RUBY})
set(CONFIG_BEARSSL ${ELINKS_BEARSSL})
set(CONFIG_GNUTLS ${ELINKS_GNUTLS})
set(CONFIG_OPENSSL ${ELINKS_OPENSSL})
set(CONFIG_LIBEV ${ELINKS_LIBEV})
set(CONFIG_LIBEVENT ${ELINKS_LIBEVENT})
set(CONFIG_X ${ELINKS_X})
set(CONFIG_QUICKJS ${ELINKS_QUICKJS})
set(CONFIG_MUJS ${ELINKS_MUJS})
set(CONFIG_CODEPOINT ${ELINKS_CODEPOINT})

if(CONFIG_SCRIPTING_SPIDERMONKEY OR CONFIG_ECMASCRIPT_SMJS OR CONFIG_QUICKJS OR CONFIG_MUJS)
	set(CONFIG_ECMASCRIPT ON)
else()
	set(CONFIG_ECMASCRIPT OFF)
endif()

if(CONFIG_GETTEXT AND NOT CONFIG_NLS)
	message(FATAL_ERROR "nls must be enabled too")
endif()
if(CONFIG_SCRIPTING_SPIDERMONKEY AND NOT CONFIG_ECMASCRIPT_SMJS)
	message(FATAL_ERROR "spidermonkey must be enabled too")
endif()
if(CONFIG_SCRIPTING_SPIDERMONKEY AND CONFIG_QUICKJS)
	message(FATAL_ERROR "quickjs and sm-scripting cannot be both enabled")
endif()
if(CONFIG_SCRIPTING_SPIDERMONKEY AND CONFIG_MUJS)
	message(FATAL_ERROR "mujs and sm-scripting cannot be both enabled")
endif()
if(CONFIG_ECMASCRIPT_SMJS AND CONFIG_QUICKJS)
	message(FATAL_ERROR "quickjs and spidermonkey cannot be both enabled")
endif()
if(CONFIG_ECMASCRIPT_SMJS AND CONFIG_MUJS)
	message(FATAL_ERROR "mujs and spidermonkey cannot be both enabled")
endif()
if(CONFIG_QUICKJS AND CONFIG_MUJS)
	message(FATAL_ERROR "mujs and quickjs cannot be both enabled")
endif()
if(CONFIG_LIBEV AND CONFIG_LIBEVENT)
	message(FATAL_ERROR "libev and libevent cannot be both enabled")
endif()
if(CONFIG_FSP AND CONFIG_FSP2)
	message(FATAL_ERROR "fsp and fsp2 cannot be both enabled")
endif()

set(CONFIG_ECMASCRIPT_SMJS_HEARTBEAT ON)
set(CONFIG_SCRIPTING ON)

set(CONFIG_OS_BEOS OFF)
set(CONFIG_OS_WIN32 OFF)
set(CONFIG_OS_DOS OFF)
set(CONFIG_OS_MACOS OFF)
set(CONFIG_OS_UNIX OFF)
set(CONFIG_OS_OS2 OFF)
set(CONFIG_OS_RISCOS OFF)
if(CMAKE_SYSTEM_NAME STREQUAL "Haiku")
	set(CONFIG_OS_BEOS ON)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Windows")
	set(CONFIG_OS_WIN32 ON)
elseif(CMAKE_SYSTEM_NAME STREQUAL "DOS")
	set(CONFIG_OS_DOS ON)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Retro68")
	# 68k Mac OS through the Retro68 toolchain. Baseline: Macintosh IIci.
	set(CONFIG_OS_MACOS ON)
	add_compile_options(-m68030 -m68881)
	add_link_options(-m68030 -m68881)
	# Only libraries built for the target: keep pkg-config off the host's.
	set(ENV{PKG_CONFIG_LIBDIR} "${RETRO68_ROOT}/m68k-apple-macos/lib/pkgconfig")
	unset(ENV{PKG_CONFIG_PATH})
	# POSIX headers newlib lacks (sockets, dirent), backed by src/osdep/macos.
	include_directories(BEFORE ${PROJECT_SOURCE_DIR}/src/osdep/macos/include)
	list(APPEND CMAKE_REQUIRED_INCLUDES ${PROJECT_SOURCE_DIR}/src/osdep/macos/include)
	if(ELINKS_TEST OR ELINKS_TEST_MAILCAP)
		message(FATAL_ERROR "The test programs cannot be built for Mac OS; use -DELINKS_TEST=OFF")
	endif()
else()
	set(CONFIG_OS_UNIX ON)
endif()

if(CONFIG_BEARSSL AND (CONFIG_GNUTLS OR CONFIG_OPENSSL))
	message(FATAL_ERROR "ELINKS_BEARSSL cannot be combined with ELINKS_OPENSSL or ELINKS_GNUTLS")
endif()
if(CONFIG_BEARSSL OR CONFIG_GNUTLS OR CONFIG_OPENSSL)
	set(CONFIG_SSL ON)
else()
	set(CONFIG_SSL OFF)
endif()

set(HAVE_DIRENT_H 1)
set(HAVE_SYS_TIME_H 1)

# The Tiny C Compiler needs its runtime library on the link line.
set(ELINKS_TCC_LIB "")
if(CMAKE_C_COMPILER MATCHES "(^|/)tcc$")
	execute_process(COMMAND ${CMAKE_C_COMPILER} -print-search-dirs
		OUTPUT_VARIABLE tcc_dirs OUTPUT_STRIP_TRAILING_WHITESPACE)
	string(REPLACE "\n" ";" tcc_dirs "${tcc_dirs}")
	set(next OFF)
	foreach(line IN LISTS tcc_dirs)
		if(line MATCHES "^libtcc1:")
			set(next ON)
		elseif(next)
			string(STRIP "${line}" line)
			set(ELINKS_TCC_LIB "${line}" -Wl,--no-eh-frame-hdr)
			break()
		endif()
	endforeach()
endif()

# Flags for everything built from the ELinks sources (elinks and test programs).
set(ELINKS_EXTRA_FLAGS -fno-strict-aliasing -Wno-address)
include(CheckCCompilerFlag)
check_c_compiler_flag(-Wbuiltin-declaration-mismatch ELINKS_HAVE_WBUILTIN_DECLARATION_MISMATCH)
if(ELINKS_HAVE_WBUILTIN_DECLARATION_MISMATCH)
	list(APPEND ELINKS_EXTRA_FLAGS -Wno-builtin-declaration-mismatch)
endif()
check_c_compiler_flag(-Warray-bounds ELINKS_HAVE_WARRAY_BOUNDS)
if(ELINKS_HAVE_WARRAY_BOUNDS)
	list(APPEND ELINKS_EXTRA_FLAGS -Wno-array-bounds)
endif()

set(ELINKS_EXTRA_CXX_FLAGS "")
if(CONFIG_ECMASCRIPT)
	list(APPEND ELINKS_EXTRA_CXX_FLAGS -fpermissive -Wno-sign-compare)
endif()

include(ElinksSystemChecks)
include(ElinksDependencies)
include(ElinksFunctionChecks)

if(CONFIG_OS_MACOS)
	# Implemented in src/osdep/macos, so the link checks cannot find them.
	set(HAVE_INET_PTON 1)
	set(HAVE_INET_NTOP 1)
	# Retro68's libc has these only as stubs that always fail.
	set(HAVE_FORK 0)
	set(HAVE_KILL 0)
endif()

if(CONFIG_ECMASCRIPT)
	set(NONSTATIC_INLINE "")
else()
	set(NONSTATIC_INLINE "inline")
endif()

if(CONFIG_OS_WIN32)
	set(CONFIG_WIN32_VT100_NATIVE ${ELINKS_WIN32_VT100_NATIVE})
endif()

set(HAVE_LONG_LONG 1)
set(HAVE_OFF_T 1)
set(HAVE_INT32_T 1)
set(HAVE_UINT32_T 1)
set(HAVE_UINT16_T 1)
set(HAVE_VARIADIC_MACROS 1)
set(HAVE_STRSTR 1)
set(HAVE_STRCHR 1)
set(HAVE_STRRCHR 1)
set(ICONV_CONST ON)
set(HAVE_SA_STORAGE ON)
set(HAVE_SA_IN6 ON)
set(CONFIG_PERL_POPPX_WITHOUT_N_A 1)
set(CONFIG_GNUTLS_OPENSSL_COMPAT OFF)

set(CONFDIR "${CMAKE_INSTALL_FULL_SYSCONFDIR}/elinks")
set(sysconfdir "${CONFDIR}")
set(SOMETHING "@SOMETHING@")
set(api_srcdir "${PROJECT_SOURCE_DIR}/src")
set(LIBDIR "${CMAKE_INSTALL_PREFIX}/lib")
set(LOCALEDIR "${CMAKE_INSTALL_FULL_LOCALEDIR}")

configure_file(config2.h.in config.h @ONLY)

# ---------------------------------------------------------------------------
# Sources shared by the unit-test programs

set(ELINKS_TESTDEPS
	${PROJECT_SOURCE_DIR}/src/intl/charsets.c
	${PROJECT_SOURCE_DIR}/src/osdep/stub.c
	${PROJECT_SOURCE_DIR}/src/util/conv.c
	${PROJECT_SOURCE_DIR}/src/util/error.c
	${PROJECT_SOURCE_DIR}/src/util/file.c
	${PROJECT_SOURCE_DIR}/src/util/hash.c
	${PROJECT_SOURCE_DIR}/src/util/memory.c
	${PROJECT_SOURCE_DIR}/src/util/string.c
	${PROJECT_SOURCE_DIR}/src/util/time.c)
if(CONFIG_DEBUG)
	list(APPEND ELINKS_TESTDEPS ${PROJECT_SOURCE_DIR}/src/util/memdebug.c)
endif()
if(CONFIG_UTF8)
	list(APPEND ELINKS_TESTDEPS ${PROJECT_SOURCE_DIR}/src/intl/width.c)
endif()
if(NOT CONFIG_SMALL)
	list(APPEND ELINKS_TESTDEPS ${PROJECT_SOURCE_DIR}/src/util/fastfind.c)
endif()

if(ELINKS_TEST OR ELINKS_TEST_MAILCAP)
	enable_testing()
endif()

if(CONFIG_NLS)
	add_compile_definitions($<$<COMPILE_LANGUAGE:C>:GETTEXT_PACKAGE="elinks">)
	add_subdirectory(po)
endif()
add_subdirectory(src)
add_subdirectory(contrib)

if(ELINKS_DOC)
	add_subdirectory(doc)
endif()

if(ELINKS_TEST AND ELINKS_TEST_JS)
	add_subdirectory(test/js/assert)
endif()
