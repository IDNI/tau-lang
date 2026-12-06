# Checks that the amalgamated tau.h is generated into the build folder, beside
# tau_pack.h, and that no copy is in the source tree, where an
# #include "tau.h" of a file in src/ would find it before the build's own.
#
# Run as: cmake -DROOT=<source dir> -DHEADER=<generated tau.h> -P check_generated_headers.cmake

# Script mode reads no project minimum.
cmake_minimum_required(VERSION 3.22.1)

if(NOT ROOT OR NOT HEADER)
	message(FATAL_ERROR "usage: cmake -DROOT=<source dir> -DHEADER=<generated tau.h> "
		"-P ${CMAKE_CURRENT_LIST_FILE}")
endif()

set(_failures "")
if(EXISTS "${ROOT}/src/tau.h")
	list(APPEND _failures "the source tree holds a tau.h: ${ROOT}/src/tau.h")
endif()
if(NOT EXISTS "${HEADER}")
	list(APPEND _failures "the build has not generated ${HEADER}")
endif()
if(_failures)
	list(JOIN _failures "\n" _failures)
	message(FATAL_ERROR "the generated headers are not where they belong:\n${_failures}")
endif()
message(STATUS "tau.h is generated into the build folder only")
