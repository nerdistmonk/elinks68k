# zlib static library (see ELINKS-VENDOR.txt for the upstream release).

add_library(zlib STATIC
	adler32.c compress.c crc32.c deflate.c gzclose.c gzlib.c gzread.c
	gzwrite.c infback.c inffast.c inflate.c inftrees.c trees.c uncompr.c
	zutil.c)
target_include_directories(zlib PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
# What upstream's configure detects; public, since zconf.h uses them to
# choose z_off_t for every user of zlib.h.
target_compile_definitions(zlib PUBLIC HAVE_UNISTD_H=1 HAVE_STDARG_H=1)
