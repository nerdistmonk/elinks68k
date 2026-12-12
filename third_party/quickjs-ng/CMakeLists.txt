# QuickJS-ng, the JavaScript engine (library only, without quickjs-libc or
# the qjs/qjsc programs). Definitions and the char signedness follow
# upstream's CMakeLists.txt; NDEBUG as in upstream's release builds (no
# debug dump code).

add_library(qjs STATIC dtoa.c libregexp.c libunicode.c quickjs.c)
target_include_directories(qjs PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_definitions(qjs PRIVATE _GNU_SOURCE NDEBUG)
target_compile_options(qjs PRIVATE -funsigned-char)
set_target_properties(qjs PROPERTIES C_STANDARD 11 C_EXTENSIONS ON)
if(CONFIG_OS_MACOS)
	# Mac OS has no threads, clock_gettime or libatomic. QuickJS-ng's
	# DJGPP configuration is exactly that (no pthreads, gettimeofday,
	# no Atomics); __DJGPP selects nothing else in these sources.
	target_compile_definitions(qjs PRIVATE __DJGPP DIRECT_DISPATCH=0)
else()
	target_link_libraries(qjs PUBLIC m)
endif()
