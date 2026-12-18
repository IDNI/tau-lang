cmake_minimum_required(VERSION 3.22.1 FATAL_ERROR)

set(TESTS
	adt
	antiprenexing
	bf_fixed_point
	bf_hooks
	bf_normalization
	eliminability
	interpreter
	interpreter_ltl_multiio
	pointwise_revision
	ltl_aba_execution
	ltl_past_over_future
	nso_rr_execution
	nso_rr_fixed_point
	nso_rr_partial_eval
	placement_matrix
	quantifiers
	satisfiability6
	far_fixed_steps
	far_run
	normalizer_helpers
	splitter
	splitter2
	tau_ba1
	tau_ba3
	tau_constant_trace_checks
	wff_hooks
	wff_normalization
	ba_types_inference
	semantic
	type_scoped_resolver
	heuristics-simplify_using_equality
	heuristics-syntactic_path_simplification
	heuristics-ex_subs_based_elimination
	heuristics-trivial_skolem
	ctl_star
	program_set
	program_set_execution
	program_set_crosscheck
	bv_stress_check
	ba_component_factoring
	simp_tau_unsat_valid_unitwise
	order_atoms_reduce
	bv_quantifier_free_decision
	bv_case_split
	bv_definitional_elimination
)

foreach(X IN LISTS TESTS)
	add("test_integration-${X}")
	if(NOT TARGET "test_integration-${X}")
		continue()
	endif()
	target_include_directories("test_integration-${X}" PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
endforeach()

foreach(X IN ITEMS ctl_star satisfiability6 ba_component_factoring
		simp_tau_unsat_valid_unitwise)
	if(NOT TARGET "test_integration-${X}")
		continue()
	endif()
	target_include_directories("test_integration-${X}" PUBLIC
		${CMAKE_CURRENT_SOURCE_DIR}/satisfiability)
endforeach()

add_subdirectory(satisfiability)
add_subdirectory(solver)

# Bounds the whole binary, not just one TEST_CASE: nso_rr_fixed_point's
# "cross-family type-blocked mutual recursion" case exercises definitions that
# call each other with the types of the other's arguments. A regression to an
# unbounded saturation of such a pair would hang this binary instead of
# failing the assertion, mirroring how the REPL tests bound their own
# pre-fix-hang reproducers with a ctest TIMEOUT (see
# tests/repl/commands/test_repl-definition_cmd.cmake).
set_tests_properties(test_integration-nso_rr_fixed_point PROPERTIES TIMEOUT 60)

# The verdicts of far fixed steps (the backward walk of the always part). The
# suite runs as seven tests (TAU_TEST_SHARDS_test_integration-far_fixed_steps
# in tests/CMakeLists.txt), each of which a release build runs within the
# TIMEOUT: it turns a walk that regresses to the step-by-step run of a far
# step into a failure, not a hang. An unoptimized build runs a case several
# times slower and keeps the default timeout, as a REPL case does.
foreach(_far_fixed_test test_integration-far_fixed_steps
		test_integration-far_fixed_steps-1 test_integration-far_fixed_steps-2
		test_integration-far_fixed_steps-3 test_integration-far_fixed_steps-4
		test_integration-far_fixed_steps-5 test_integration-far_fixed_steps-6
		test_integration-far_fixed_steps-7)
	if(NOT TEST ${_far_fixed_test})
		continue()
	endif()
	set_property(TEST ${_far_fixed_test} APPEND PROPERTY LABELS far_fixed)
	if(NOT CMAKE_BUILD_TYPE MATCHES "^(Debug|Devel|Coverage)$"
			AND NOT TAU_ADDRESS_SANITIZER)
		set_tests_properties(${_far_fixed_test} PROPERTIES TIMEOUT 180)
	endif()
endforeach()

# The run side of far fixed steps, near sizes compared with the step-by-step
# computation: about 17 runs of 3 to 8 steps, and a step-by-step build for
# each injected give-up. The bound is a ceiling with room, not a measured
# time; a case can be run alone (--test-case).
if(TEST test_integration-far_run)
	set_property(TEST test_integration-far_run APPEND PROPERTY
		LABELS far_run)
	set_tests_properties(test_integration-far_run PROPERTIES TIMEOUT 900)
endif()

include(tau-cross-test-environment)
tau_set_cross_test_environment()
