# BearSSL static library (see ELINKS-VENDOR.txt for the upstream commit).

file(GLOB_RECURSE BEARSSL_SOURCES CONFIGURE_DEPENDS
	"${CMAKE_CURRENT_SOURCE_DIR}/src/*.c")

add_library(bearssl STATIC ${BEARSSL_SOURCES})
target_include_directories(bearssl
	PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/inc"
	PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
set_target_properties(bearssl PROPERTIES
	C_STANDARD 99
	C_EXTENSIONS ON
	POSITION_INDEPENDENT_CODE ON)
