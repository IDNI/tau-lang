# cmake -DSTUB=<program> -DTMP=<dir> -P check_direct_crash.cmake
#
# Self-test of a REPL case that ctest starts without a shell, as add_repl_test
# does on a Windows host: STUB prints `%1: T` and crashes. ctest must fail the
# case although its pass pattern matches, and also under WILL_FAIL; a case
# that ends normally is the control.

cmake_minimum_required(VERSION 3.22.1)

file(REMOVE_RECURSE "${TMP}")
file(MAKE_DIRECTORY "${TMP}/src")
file(WRITE "${TMP}/src/CMakeLists.txt" "
cmake_minimum_required(VERSION 3.22.1)
project(direct_crash NONE)
enable_testing()
add_test(NAME crash COMMAND [[${STUB}]])
set_tests_properties(crash PROPERTIES PASS_REGULAR_EXPRESSION \": T\")
add_test(NAME crash_will_fail COMMAND [[${STUB}]])
set_tests_properties(crash_will_fail PROPERTIES
	PASS_REGULAR_EXPRESSION \": T\" WILL_FAIL TRUE)
add_test(NAME normal COMMAND [[${CMAKE_COMMAND}]] -E echo \"%1: T\")
set_tests_properties(normal PROPERTIES PASS_REGULAR_EXPRESSION \": T\")
")
execute_process(COMMAND "${CMAKE_COMMAND}" -S "${TMP}/src" -B "${TMP}/build"
	OUTPUT_QUIET RESULT_VARIABLE r)
if(NOT r EQUAL 0)
	message(FATAL_ERROR "configuring the inner project failed: ${r}")
endif()
foreach(t crash crash_will_fail normal)
	execute_process(COMMAND "${CMAKE_CTEST_COMMAND}" --test-dir "${TMP}/build"
		-C Release -R "^${t}$"
		OUTPUT_VARIABLE out ERROR_VARIABLE out RESULT_VARIABLE r)
	if((t STREQUAL "normal" AND NOT r EQUAL 0)
		OR (NOT t STREQUAL "normal" AND r EQUAL 0))
		message(FATAL_ERROR "ctest case ${t}: ctest exit ${r}\n${out}")
	endif()
	message("OK   ctest case ${t}: ctest exit ${r}")
endforeach()
file(REMOVE_RECURSE "${TMP}")
