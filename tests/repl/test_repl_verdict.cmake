# Checks tau_repl_whole_verdicts, on the patterns and on what they match.
# Run as: cmake -P test_repl_verdict.cmake
cmake_minimum_required(VERSION 3.22.1)
include(${CMAKE_CURRENT_LIST_DIR}/tau_repl_verdict.cmake)

function(expect regex text want)
	tau_repl_whole_verdicts(_whole "${regex}")
	if("${text}" MATCHES "${_whole}")
		set(_got TRUE)
	else()
		set(_got FALSE)
	endif()
	if(NOT _got STREQUAL want)
		message(SEND_ERROR "\"${regex}\" on \"${text}\": ${_got}, want ${want}")
	endif()
endfunction()

set(_warning "a part with no future temporal operator: Tau reads it at step 0 only")

# A verdict that ends a pattern, an alternative or a group is a whole one.
foreach(_regex ": T" "%1: T" "%[0-9]+: T" "%1[^%]*: T" "UNKNOWN|: T" ": T|: F x"
		"(: T|UNKNOWN)" "(%1: T)")
	expect("${_regex}" "%1: T\n" TRUE)
	expect("${_regex}" "%1: T\r\n" TRUE)
	expect("${_regex}" "${_warning}\n%1: T\n" TRUE)
	expect("${_regex}" "${_warning}\n%1: F\n" FALSE)
	expect("${_regex}" "%1: T until (o1[t] = 0)\n" FALSE)
endforeach()
expect("%1: F" "%1: F (o1[t] = 0)\n" FALSE)
expect("%1: F" "%1: F\n" TRUE)
expect("%1: T.*%2: F" "%1: T\n[ %1 ] tau> sat F\n%2: F\n" TRUE)
expect("%1: F.*%2: F" "%1: F (o1[t] = 0)\n%2: F\n" FALSE)

# A pattern that goes on after the verdict, or ends its line itself, is kept.
foreach(_regex ": F [(]o1" "%1: T\n" ": T[\r\n]" ": T(\r|\n|$)" "o1\\[1\\] := F"
		": T\\|" "%1: True" "[^:]*: T[^%]*%2")
	tau_repl_whole_verdicts(_whole "${_regex}")
	if(NOT "${_whole}" STREQUAL "${_regex}")
		message(SEND_ERROR "\"${_regex}\" became \"${_whole}\"")
	endif()
endforeach()
