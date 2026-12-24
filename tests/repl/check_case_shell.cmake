# cmake -DSHELL=<case shell> -DABORTS=<launcher> -DENDS=<launcher>
#     -DEXITS=<launcher> -DTRAPS=<launcher> -DREADY=<file> -DTMP=<dir>
#     -DBLASTING=<compare_blasting.sh> -DMISSING=<launcher>
#     -DOPEN=<tau_repl_open.cmake>
#     -P check_case_shell.cmake
#
# Self-test of the shell of a REPL case and of the launcher's recorder
# (tau_repl_shell.cpp, tau_repl_pack.cmake). The launchers run stand-ins for
# tau: ABORTS prints `%1: T` and ends by SIGABRT, ENDS prints `%1: T` and exits
# 0, EXITS prints `%1: T` and exits 134, TRAPS creates READY and answers a
# SIGTERM with `got-term` and exit 7. Prints one line per check and ends
# with a FATAL_ERROR at the first that fails.

cmake_minimum_required(VERSION 3.22.1)

function(expect what result output want_signal want_marker)
	if(want_signal)
		if("${result}" MATCHES "^[0-9]+$")
			message(FATAL_ERROR "${what}: ended with exit status ${result}, "
				"not by a signal\n${output}")
		endif()
	elseif(NOT "${result}" MATCHES "^[0-9]+$")
		message(FATAL_ERROR "${what}: ended by a signal (${result})\n${output}")
	endif()
	string(FIND "${output}" "tau-repl-test: the program ended abnormally" _at)
	if(want_marker AND _at EQUAL -1)
		message(FATAL_ERROR "${what}: no abnormal-end line\n${output}")
	elseif(NOT want_marker AND NOT _at EQUAL -1)
		message(FATAL_ERROR "${what}: an abnormal-end line\n${output}")
	endif()
	message("OK   ${what} (${result})")
endfunction()

function(case what line want_signal want_marker)
	execute_process(COMMAND "${SHELL}" -c "${line}"
		OUTPUT_VARIABLE out ERROR_VARIABLE out RESULT_VARIABLE r)
	expect("${what}" "${r}" "${out}" ${want_signal} ${want_marker})
	set(case_result "${r}" PARENT_SCOPE)
endfunction()

case("a tau that aborts after its answer ends the case by a signal"
	"\"${ABORTS}\" -e x" TRUE TRUE)
case("so it does when the case filters the output of tau"
	"\"${ABORTS}\" -e x 2>&1 | grep '^%'" TRUE TRUE)
case("and when the case keeps the status in a variable"
	"\"${ABORTS}\" -e x; r=$?; exit 0" TRUE TRUE)
case("a tau that ends normally ends the case normally"
	"\"${ENDS}\" -e x" FALSE FALSE)
case("an exit status above 128 is an exit, not a signal"
	"\"${EXITS}\" -e x" FALSE FALSE)
if(NOT case_result EQUAL 134)
	message(FATAL_ERROR "the exit status 134 became ${case_result}")
endif()

# A launcher that ctest or a checker starts without the shell ends by the
# signal of tau, so ctest and execute_process still see it.
execute_process(COMMAND "${ABORTS}" -e x
	OUTPUT_VARIABLE out ERROR_VARIABLE out RESULT_VARIABLE r)
expect("a launcher started without the shell ends by the signal of tau"
	"${r}" "${out}" TRUE TRUE)

# The helpers whose case is a script or a cmake -P checker run it in the shell
# too: a checker reads only the status of tau, and one that expects tau to
# fail (EXPECT_FAIL of the compile cases) takes any nonzero status, so in the
# system shell either ends normally after a crash.
execute_process(COMMAND "${SHELL}" "${BLASTING}" "${ABORTS}" x 1 "x:bv[1] = 0"
	OUTPUT_VARIABLE out ERROR_VARIABLE out RESULT_VARIABLE r)
expect("the blasting checker over a tau that aborts" "${r}" "${out}" TRUE TRUE)
file(MAKE_DIRECTORY "${TMP}")
file(WRITE "${TMP}/expect_fail.cmake" "
execute_process(COMMAND \"${ABORTS}\" -e x RESULT_VARIABLE r)
if(r STREQUAL \"0\")
	message(FATAL_ERROR \"expected to fail\")
endif()
")
execute_process(COMMAND "${SHELL}" --exec "${CMAKE_COMMAND}"
		-P "${TMP}/expect_fail.cmake"
	OUTPUT_VARIABLE out ERROR_VARIABLE out RESULT_VARIABLE r)
expect("a checker that expects tau to fail, over a tau that aborts" "${r}"
	"${out}" TRUE TRUE)

# A case in which no tau started fails whatever it printed: a launcher path
# the shell could not run (an unquoted path with a space, after which the
# case still echoes a matching answer), and a launcher whose program is
# missing (MISSING). A case that skips, with exit
# 77, before it starts tau, still skips.
case("a launcher the shell cannot run"
	"\"${TMP}/no such dir/tau-run\" -e x; r=$?; echo '%1: T'; echo exit=$r"
	TRUE TRUE)
case("a launcher whose program is missing" "\"${MISSING}\" -e x; echo '%1: T'"
	TRUE TRUE)
case("a case that skips before it starts tau" "exit 77" FALSE FALSE)
if(NOT case_result EQUAL 77)
	message(FATAL_ERROR "the skip status 77 became ${case_result}")
endif()

# A signal sent to the process id of the launcher reaches tau, as if the
# launcher had exec'd tau.
file(REMOVE "${READY}")
execute_process(COMMAND "${SHELL}" -c "\"${TRAPS}\" -e x & p=$!; while [ ! -e \"${READY}\" ]; do sleep 0.1; done; kill -TERM $p; wait $p; echo status=$?"
	OUTPUT_VARIABLE out ERROR_VARIABLE out RESULT_VARIABLE r)
file(REMOVE "${READY}")
expect("a SIGTERM to the launcher reaches tau" "${r}" "${out}" FALSE FALSE)
if(NOT out MATCHES "got-term" OR NOT out MATCHES "status=7")
	message(FATAL_ERROR "the SIGTERM did not reach tau\n${out}")
endif()

# ctest itself: a case that a crash ended fails although its pass pattern
# matches, and also under WILL_FAIL, which would invert an ordinary failure.
# A case marked by tau_repl_open passes while tau ends with exit status 0 and
# does not give the wanted answer; the right answer, a crash, another exit status
# and a case that does not end fail it.
file(REMOVE_RECURSE "${TMP}")
file(MAKE_DIRECTORY "${TMP}/src")
file(WRITE "${TMP}/src/CMakeLists.txt" "
cmake_minimum_required(VERSION 3.22.1)
project(case_shell NONE)
enable_testing()
add_test(NAME crash COMMAND \"${SHELL}\" -c [[\"${ABORTS}\" -e x]])
set_tests_properties(crash PROPERTIES PASS_REGULAR_EXPRESSION \": T\")
add_test(NAME crash_will_fail COMMAND \"${SHELL}\" -c [[\"${ABORTS}\" -e x]])
set_tests_properties(crash_will_fail PROPERTIES
	PASS_REGULAR_EXPRESSION \": T\" WILL_FAIL TRUE)
add_test(NAME normal COMMAND \"${SHELL}\" -c [[\"${ENDS}\" -e x]])
set_tests_properties(normal PROPERTIES PASS_REGULAR_EXPRESSION \": T\")
set(TAU_REPL_ABNORMAL_END \"tau-repl-test: the program ended abnormally\")
include([[${OPEN}]])
function(open_case name launcher wanted)
	add_test(NAME test_repl-\${name} COMMAND \"${SHELL}\" -c \"\\\"\${launcher}\\\" -e x\")
	set_tests_properties(test_repl-\${name} PROPERTIES
		PASS_REGULAR_EXPRESSION \"\${wanted}\" FAIL_REGULAR_EXPRESSION \"Error\"
		TIMEOUT 2)
	tau_repl_open(\${name})
endfunction()
open_case(open_wrong_answer [[${ENDS}]] \": F\")
open_case(open_right_answer [[${ENDS}]] \": T\")
open_case(open_crash [[${ABORTS}]] \": F\")
open_case(open_exit_status [[${EXITS}]] \": F\")
open_case(open_no_end [[${TRAPS}]] \": F\")
")
execute_process(COMMAND "${CMAKE_COMMAND}" -S "${TMP}/src" -B "${TMP}/build"
	OUTPUT_QUIET RESULT_VARIABLE r)
if(NOT r EQUAL 0)
	message(FATAL_ERROR "configuring the inner project failed: ${r}")
endif()
foreach(t crash crash_will_fail normal test_repl-open_wrong_answer
		test_repl-open_right_answer test_repl-open_crash
		test_repl-open_exit_status test_repl-open_no_end)
	execute_process(COMMAND "${CMAKE_CTEST_COMMAND}" --test-dir "${TMP}/build"
		-R "^${t}$" OUTPUT_VARIABLE out ERROR_VARIABLE out RESULT_VARIABLE r)
	if(t MATCHES "^(normal|test_repl-open_wrong_answer)$")
		set(_want 0)
	else()
		set(_want 1)
	endif()
	if((_want AND r EQUAL 0) OR (NOT _want AND NOT r EQUAL 0))
		message(FATAL_ERROR "ctest case ${t}: ctest exit ${r}\n${out}")
	endif()
	message("OK   ctest case ${t}: ctest exit ${r}")
endforeach()
file(REMOVE_RECURSE "${TMP}")
