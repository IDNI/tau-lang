#
# REPL testing
#
set_property(CACHE TAU_BUILD_REPL_TESTS PROPERTY STRINGS "OFF" "ON")
list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR})
include(tau_repl_pack)

if (TAU_BUILD_REPL_TESTS)
	enable_testing()
	add_subdirectory(commands)
	if(TARGET tau AND TAU_FUNCTIONAL_STEPS AND bv IN_LIST TAU_PACK_BA_IDS
			AND NOT CMAKE_CROSSCOMPILING)
		find_package(Python3 QUIET COMPONENTS Interpreter)
		if(Python3_Interpreter_FOUND)
			add_test(NAME test_repl-functional_steps
				COMMAND "${Python3_EXECUTABLE}"
					"${CMAKE_CURRENT_SOURCE_DIR}/test_functional_steps.py"
					"$<TARGET_FILE:tau>")
		endif()
	endif()
	add_test(NAME test_repl-pack_gate
		COMMAND ${CMAKE_COMMAND} -P
			${CMAKE_CURRENT_SOURCE_DIR}/test_repl_pack_gate.cmake)
	tau_repl_report_skips()
endif ()
