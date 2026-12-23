cmake_minimum_required(VERSION 3.22.1 FATAL_ERROR)

set(TESTS
	tref_api
	htref_api
	string_api
	limits
	limit_entries
	options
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
	registered_definitions
	update_result
	cancel
	statements
	input_literals
	hidden_names
	clone
	ways
	failed_step
	own_types
)

foreach(TEST IN LISTS TESTS)
	add("test_api-${TEST}")
endforeach()

# Printing a report with an open scope aborts a DBG build, and an abort
# inside doctest's report of a failed check hangs the process: a regression
# fails on this limit instead of the default one.
set_tests_properties(test_api-registered_definitions PROPERTIES TIMEOUT 120)

include(tau-cross-test-environment)
tau_set_cross_test_environment()
