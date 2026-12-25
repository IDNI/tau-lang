# Every example `help examples` prints runs as it is printed: its indented
# lines, comments too, are given one per line to a REPL session, and none of
# them may fail or be read as something else. Each definition among them must
# be listed by `definitions` afterwards, and each other command must store a
# result. A CMake script, so the case needs no shell.
# Usage: cmake -DTAU=<tau> -DTMP=<scratch> -P this.
if(NOT TAU OR NOT TMP)
	message(FATAL_ERROR "usage: -DTAU=<tau> -DTMP=<scratch>")
endif()

file(REMOVE_RECURSE "${TMP}")
file(MAKE_DIRECTORY "${TMP}")

execute_process(COMMAND "${TAU}" --benchmarks false --severity error
		-e "help examples"
	WORKING_DIRECTORY "${TMP}"
	RESULT_VARIABLE _rc OUTPUT_FILE "${TMP}/help.txt" ERROR_VARIABLE _err
	TIMEOUT 120)
if(NOT _rc STREQUAL "0")
	message(FATAL_ERROR "tau -e \"help examples\" ended with ${_rc}: ${_err}")
endif()

# The examples are the lines indented by two spaces; a blank line is none.
file(STRINGS "${TMP}/help.txt" _lines)
set(_examples "")
set(_names "")
set(_commands 0)
foreach(_line IN LISTS _lines)
	string(REPLACE "\r" "" _line "${_line}")
	if(NOT _line MATCHES "^  +([^ ].*)$")
		continue()
	endif()
	set(_example "${CMAKE_MATCH_1}")
	list(APPEND _examples "${_example}")
	if(_example MATCHES "^#")
		continue()
	elseif(_example MATCHES "^([A-Za-z_][A-Za-z0-9_]*)[ (:][^=]*:=")
		list(APPEND _names "${CMAKE_MATCH_1}")
	elseif(NOT _example MATCHES "^(definitions|defs)$")
		math(EXPR _commands "${_commands} + 1")
	endif()
endforeach()
list(LENGTH _names _n_names)
if(_n_names LESS 1 OR _commands LESS 1)
	file(READ "${TMP}/help.txt" _help)
	message(FATAL_ERROR "help examples shows no definition or no command "
		"to run:\n${_help}")
endif()

# The examples one per line, as they are pasted, then the listing.
string(JOIN "\n" _input ${_examples})
file(WRITE "${TMP}/input.txt" "${_input}\ndefinitions\nq\n")
execute_process(COMMAND "${TAU}" --benchmarks false --severity error
		--legacy-repl --status false
	WORKING_DIRECTORY "${TMP}"
	INPUT_FILE "${TMP}/input.txt"
	RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _err
	TIMEOUT 120)
set(_all "${_out}${_err}")
message("${_all}")
if(NOT _rc STREQUAL "0")
	message(FATAL_ERROR "the session of the examples ended with ${_rc}")
endif()
foreach(_bad "Error" "error" "Unexpected" "Invalid" "not a command"
		"read as a term" "...>")
	string(FIND "${_all}" "${_bad}" _at)
	if(NOT _at EQUAL -1)
		message(FATAL_ERROR "an example failed or was read otherwise "
			"(\"${_bad}\")")
	endif()
endforeach()

# Each definition is listed, after the line `Definitions:` or `Streams:`.
string(FIND "${_all}" "Definitions:" _list_at REVERSE)
if(_list_at EQUAL -1)
	message(FATAL_ERROR "definitions printed no listing")
endif()
string(SUBSTRING "${_all}" ${_list_at} -1 _listing)
foreach(_name IN LISTS _names)
	if(NOT _listing MATCHES "\\] ${_name}[ (:]")
		message(FATAL_ERROR "the definition of ${_name} is not listed")
	endif()
endforeach()

# Each other command prints its result; an equal one has the number it had.
string(REGEX MATCHALL "%[0-9]+: " _results "${_all}")
list(LENGTH _results _n_results)
if(_n_results LESS _commands)
	message(FATAL_ERROR "the ${_commands} commands of the examples printed "
		"${_n_results} results")
endif()

file(REMOVE_RECURSE "${TMP}")
message("all ${_n_names} definitions and ${_commands} commands of help examples ran")
