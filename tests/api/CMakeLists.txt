cmake_minimum_required(VERSION 3.22.1 FATAL_ERROR)

set(TESTS
	tref_api
	htref_api
	string_api
	limits
	limit_entries
	memory_budget
	reset
	ltl_execution
	normal_forms_xor
	normal_forms_temporal
	undecided_verdicts
	pending_report
	implicit_always_warning
	overflow_warnings
	program_set
)

foreach(TEST IN LISTS TESTS)
	add("test_api-${TEST}")
endforeach()

include(tau-cross-test-environment)
tau_set_cross_test_environment()
