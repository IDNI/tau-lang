#
# One case for each question of ../regressions/*.txt, a fault that was found
# once: test_repl-regression-<name>. ../check_regressions.cmake says how a
# question is written, and asks all of them of any program without a build:
#
#   cmake -DTAU=<tau> -P tests/repl/check_regressions.cmake
#
# The case of a question marked `open`, a fault known today, passes while the
# answer is wrong and fails when it is right.
#

include(add_repl_test)

set(_rg_checker "${CMAKE_CURRENT_LIST_DIR}/../check_regressions.cmake")

# registers the question <name> with the lines <block> of the corpus <file>
function(tau_repl_add_regression file name block)
	set(_test "test_repl-regression-${name}")
	set(_needs "")
	if(block MATCHES "\tinput ")
		list(APPEND _needs hostfs)
	endif()
	if(block MATCHES "\tneeds ltlsynt\n")
		list(APPEND _needs ltlsynt)
	endif()
	# the numbers with a sign or a point are bit vectors
	if(block MATCHES "[^A-Za-z0-9_](int|float)\\[|:f(16|32|64|128)")
		list(APPEND _needs bv)
	endif()
	tau_repl_skip_reason(_tau_reason "${block}" "${_needs}")
	if(_tau_reason AND NOT _tau_reason IN_LIST TAU_REPL_DISABLED_REASONS)
		tau_repl_record_skip("${_test}" ${_tau_reason})
		return()
	endif()
	set(_open FALSE)
	if(block MATCHES "(^|\n)\topen\n")
		set(_open TRUE)
	endif()
	# as with the TIMEOUT of add_repl_test: an optimized build answers within
	# the limit, the others take as long as they need. An open question may
	# never end: it has a short limit in every build.
	set(_seconds 60)
	if(block MATCHES "(^|\n)\tslow\n")
		set(_seconds 300)
	endif()
	set(_limited TRUE)
	if(CMAKE_BUILD_TYPE MATCHES "^(Debug|Devel|Coverage)$" OR TAU_ADDRESS_SANITIZER)
		set(_limited FALSE)
		set(_seconds 0)
	endif()
	if(_open)
		set(_seconds 20)
	endif()
	add_test(NAME "${_test}"
		COMMAND "${CMAKE_COMMAND}" "-DTAU=${TAU_LAUNCHER}" "-DCORPUS=${file}"
			"-DCASE=${name}" "-DSECONDS=${_seconds}" -P "${_rg_checker}")
	set_tests_properties("${_test}" PROPERTIES
		FAIL_REGULAR_EXPRESSION "CMake Error" LABELS "regression;browser_skip")
	if(_limited)
		math(EXPR _timeout "${_seconds} + 60")
		set_tests_properties("${_test}" PROPERTIES TIMEOUT ${_timeout})
	endif()
	if(_open)
		set_property(TEST "${_test}" APPEND PROPERTY LABELS open_fault)
	endif()
	tau_repl_measure_case("${_test}")
	if(block MATCHES "(^|\n)\tslow\n")
		tau_test_mark_slow("${_test}" regression_slow)
	endif()
	tau_repl_disable_skipped("${_test}")
endfunction()

file(GLOB _rg_files CONFIGURE_DEPENDS
	"${CMAKE_CURRENT_LIST_DIR}/../regressions/*.txt")
foreach(_rg_file ${_rg_files})
	# reconfigure when a question comes or goes
	set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_rg_file}")
	file(READ "${_rg_file}" _rg_text)
	string(REPLACE "\r" "" _rg_text "${_rg_text}")
	string(APPEND _rg_text "\n\n")
	set(_rg_name "")
	set(_rg_block "")
	# no list commands, which do not leave brackets alone
	while(NOT _rg_text STREQUAL "")
		string(FIND "${_rg_text}" "\n" _rg_eol)
		string(SUBSTRING "${_rg_text}" 0 ${_rg_eol} _rg_line)
		math(EXPR _rg_eol "${_rg_eol} + 1")
		string(SUBSTRING "${_rg_text}" ${_rg_eol} -1 _rg_text)
		if(_rg_line MATCHES "^\t")
			string(APPEND _rg_block "${_rg_line}\n")
		elseif(NOT _rg_line MATCHES "^#")
			if(NOT _rg_name STREQUAL "")
				tau_repl_add_regression("${_rg_file}" "${_rg_name}" "${_rg_block}")
			endif()
			if(NOT _rg_line MATCHES "^[a-z0-9_]*$")
				message(FATAL_ERROR "${_rg_file}: cannot read `${_rg_line}`")
			endif()
			set(_rg_name "${_rg_line}")
			set(_rg_block "")
		endif()
	endwhile()
endforeach()

# the checker reads its own outputs right; it needs no tau
add_test(NAME "test_repl-regression-the_checker_tells_right_from_wrong"
	COMMAND "${CMAKE_COMMAND}" -DSELFTEST=1 -P "${_rg_checker}")
set_tests_properties("test_repl-regression-the_checker_tells_right_from_wrong"
	PROPERTIES FAIL_REGULAR_EXPRESSION "CMake Error" LABELS regression)

find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND AND TARGET ${TAU_EXECUTABLE_NAME}
		AND NOT EMSCRIPTEN AND NOT CMAKE_CROSSCOMPILING
		AND bv IN_LIST TAU_PACK_BA_IDS)
	add_test(NAME test_repl-time_bounds_independent
		COMMAND "${Python3_EXECUTABLE}" -I
			"${CMAKE_CURRENT_LIST_DIR}/../regressions/time_bounds.py"
			"$<TARGET_FILE:${TAU_EXECUTABLE_NAME}>")
	set_tests_properties(test_repl-time_bounds_independent PROPERTIES
		LABELS "regression;browser_skip")
	tau_repl_measure_case(test_repl-time_bounds_independent)
endif()
