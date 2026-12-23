include(add_repl_test)

#
# The examples of README.md, typed into the tau of this build, each compared
# with the answer the README gives: tests/readme/examples.txt holds them. Four
# parts, so that no single test holds the suite up. The entries marked slow
# are left out; type them by hand with --slow.
#

find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND AND TARGET ${TAU_EXECUTABLE_NAME}
		AND NOT EMSCRIPTEN AND NOT CMAKE_CROSSCOMPILING)
	set(_readme_options "")
	if(NOT TAU_REPL_LTLSYNT_USABLE)
		list(APPEND _readme_options --without ltlsynt)
	endif()
	foreach(_part RANGE 1 4)
		set(_name "test_repl-readme_examples_${_part}")
		add_test(NAME "${_name}"
			COMMAND "${Python3_EXECUTABLE}" -I
				"${CMAKE_SOURCE_DIR}/tests/readme/check_readme_examples.py"
				--tau "$<TARGET_FILE:${TAU_EXECUTABLE_NAME}>"
				--part "${_part}/4" --jobs 2 ${_readme_options})
		set_tests_properties("${_name}" PROPERTIES
			PROCESSORS 2 LABELS browser_skip)
		tau_repl_measure_case("${_name}")
		tau_test_mark_slow("${_name}")
	endforeach()
endif()
