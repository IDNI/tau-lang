#
# REPL testing
#
set_property(CACHE TAU_BUILD_REPL_TESTS PROPERTY STRINGS "OFF" "ON")
list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR})
include(tau_repl_pack)

if (TAU_BUILD_REPL_TESTS)
	enable_testing()
	add_subdirectory(commands)
	add_test(NAME test_repl-pack_gate
		COMMAND ${CMAKE_COMMAND} -P
			${CMAKE_CURRENT_SOURCE_DIR}/test_repl_pack_gate.cmake)
	add_test(NAME test_repl-verdict_patterns
		COMMAND ${CMAKE_COMMAND} -P
			${CMAKE_CURRENT_SOURCE_DIR}/test_repl_verdict.cmake)
	tau_repl_report_skips()
endif ()
# the tests run with the self-check on, as in every test directory
include(tau-cross-test-environment)
tau_set_test_self_check()
