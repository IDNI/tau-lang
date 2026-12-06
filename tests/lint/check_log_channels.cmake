# Every logging channel that a file of src/, tests/ or bindings/ names with
# `#define LOG_CHANNEL_NAME "<name>"` is in the LOG_ENABLED_CHANNELS list of
# src/logging.h, commented out or not, so its debug and trace lines can be
# switched on by its name. "global", the channel of a file that names none,
# passes without an entry.
#
# Run as: cmake -DROOT=<source dir> -P check_log_channels.cmake

# Script mode reads no project minimum.
cmake_minimum_required(VERSION 3.22.1)

if(NOT ROOT)
	message(FATAL_ERROR
		"usage: cmake -DROOT=<source dir> -P ${CMAKE_CURRENT_LIST_FILE}")
endif()

# The names of the list of the DEBUG branch, from its opening brace to its
# closing one; the other branch holds the empty name on one line.
file(READ "${ROOT}/src/logging.h" _logging)
string(REGEX MATCH "LOG_ENABLED_CHANNELS\\[\\] = {\n[^}]*}" _list "${_logging}")
string(REGEX MATCHALL "\"[A-Za-z0-9_]+\"" _listed "${_list}")
string(REPLACE "\"" "" _listed "${_listed}")
if(NOT "testing" IN_LIST _listed)
	message(FATAL_ERROR "the list LOG_ENABLED_CHANNELS of src/logging.h was not "
		"found, or it no longer holds the channel testing")
endif()

file(GLOB_RECURSE _files LIST_DIRECTORIES false
	"${ROOT}/src/*.h" "${ROOT}/src/*.cpp"
	"${ROOT}/tests/*.h" "${ROOT}/tests/*.cpp"
	"${ROOT}/bindings/*.h" "${ROOT}/bindings/*.cpp")
set(_defined "")
set(_missing "")
foreach(_file IN LISTS _files)
	file(STRINGS "${_file}" _lines ENCODING UTF-8
		REGEX "^[ \t]*#[ \t]*define[ \t]+LOG_CHANNEL_NAME[ \t]+\"")
	foreach(_line IN LISTS _lines)
		string(REGEX REPLACE ".*LOG_CHANNEL_NAME[ \t]+\"([^\"]*)\".*" "\\1"
			_name "${_line}")
		list(APPEND _defined "${_name}")
		if(NOT _name STREQUAL "global" AND NOT _name IN_LIST _listed)
			file(RELATIVE_PATH _rel "${ROOT}" "${_file}")
			list(APPEND _missing "${_name} (${_rel})")
		endif()
	endforeach()
endforeach()
if(NOT "global" IN_LIST _defined)
	message(FATAL_ERROR "no `#define LOG_CHANNEL_NAME` was found, not even the "
		"\"global\" of src/logging.h")
endif()
if(_missing)
	list(LENGTH _missing _n)
	list(JOIN _missing "\n" _missing)
	message(FATAL_ERROR "${_n} definitions name a channel that the list "
		"LOG_ENABLED_CHANNELS of src/logging.h lacks:\n${_missing}")
endif()
list(REMOVE_DUPLICATES _defined)
list(LENGTH _defined _n)
message(STATUS "each of the ${_n} logging channels is in LOG_ENABLED_CHANNELS")
