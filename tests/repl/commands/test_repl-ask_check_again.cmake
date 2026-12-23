#
# examples/ask_check_again: a program over strings that decides what to prompt,
# with a stand-in for the model. It is played by the interpreter and as a
# compiled program, and what must be true of it is asked of tau.
#

include(add_repl_test)
include(add_compile_test)

set(_example "${CMAKE_SOURCE_DIR}/examples/ask_check_again")
find_program(TAU_EXAMPLE_PYTHON NAMES python3 python)
if(TAU_EXAMPLE_PYTHON)
	# the answers written there, confirmed without tau
	add_test(NAME test_string_oracle_example COMMAND "${TAU_EXAMPLE_PYTHON}"
		"${CMAKE_SOURCE_DIR}/tests/string_oracle/play_example.py")
	foreach(_how IN ITEMS run compiled)
		if(_how STREQUAL "compiled")
			set(_compiled ON)
		else()
			set(_compiled OFF)
		endif()
		add_compile_test(ask_check_again-${_how} "${_example}/agent.tau"
			CHECKER "${CMAKE_SOURCE_DIR}/tests/repl/check_ask_check_again.cmake"
			ARGS "-DPYTHON=${TAU_EXAMPLE_PYTHON}" "-DCOMPILED=${_compiled}"
			PASS_REGEX "AS EXPECTED" REQUIRES str bv)
	endforeach()
	# One case a statement, so that they are asked side by side: `real` is
	# whether the program can be run at all, the others are the names of
	# properties.txt.
	file(STRINGS "${_example}/properties.txt" _properties REGEX "^[a-z]+ +[TF] ")
	list(TRANSFORM _properties REPLACE " .*" "")
	foreach(_name IN LISTS _properties ITEMS real)
		add_raw_repl_test(ask_check_again-${_name}
			"\"${TAU_EXAMPLE_PYTHON}\" \"${_example}/check.py\" \"${TAU_LAUNCHER}\" ${_name}"
			"${_name} +[TF][\r\n]" FAIL_REGEX "but it is|no answer|Traceback"
			SPEC "${_example}/agent.tau" REQUIRES str bv)
	endforeach()
endif()
