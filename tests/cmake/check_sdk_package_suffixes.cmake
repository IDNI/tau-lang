# The table of the packages that carry each platform's SDK box
# (tau_sdk_package_suffix_of), which tau, the SDK's tau-compile.cmake and
# scripts/compile.sh read: one entry per platform, each naming the package of
# its compiler family and store target.
# Usage: cmake -DROOT=<source dir> -P check_sdk_package_suffixes.cmake
# The policies of 3.22, for IN_LIST in a script under an older CMake.
cmake_minimum_required(VERSION 3.22.1)
set(PROJECT_SOURCE_DIR "${ROOT}")
include("${ROOT}/cmake/tau-platform-map.cmake")
tau_collect_platform_map()

list(LENGTH TAU_PLATFORM_NAMES _platforms)
list(LENGTH TAU_SDK_PACKAGE_SUFFIXES _entries)
if(NOT _platforms EQUAL _entries)
	message(FATAL_ERROR "${_entries} package entries for ${_platforms} "
		"platforms: ${TAU_SDK_PACKAGE_SUFFIXES}")
endif()

set(_failed "")
foreach(_case "release:" "release-gcc:-gcc" "debug-gcc:-gcc"
		"release-w64:-windows-x86_64-mingw" "release-arm64:-linux-arm64"
		"release-msvc:" "release-msvc-arm64:"
		"release-wasm:-wasm32-emscripten"
		"release-wasm-nothreads:-wasm32-emscripten")
	string(REGEX MATCH "^[^:]+" _platform "${_case}")
	if(NOT _platform IN_LIST TAU_PLATFORM_NAMES)
		continue()
	endif()
	if(NOT _case IN_LIST TAU_SDK_PACKAGE_SUFFIXES)
		list(APPEND _failed "${_case}")
	endif()
	# the script scripts/compile.sh asks
	string(REGEX REPLACE "^[^:]+:" "" _want "${_case}")
	execute_process(COMMAND "${CMAKE_COMMAND}" "-DPLATFORM=${_platform}"
			-P "${ROOT}/cmake/tau-print-sdk-package-suffix.cmake"
		OUTPUT_VARIABLE _printed OUTPUT_STRIP_TRAILING_WHITESPACE)
	if(NOT _printed STREQUAL _want)
		list(APPEND _failed "${_platform} printed '${_printed}'")
	endif()
endforeach()
if(_failed)
	message(FATAL_ERROR "wrong SDK packages: ${_failed}\n"
		"table: ${TAU_SDK_PACKAGE_SUFFIXES}")
endif()
message("SDK package table: ${_entries} platforms")
