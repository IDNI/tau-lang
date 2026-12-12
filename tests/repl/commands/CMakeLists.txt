cmake_minimum_required(VERSION 3.22.1 FATAL_ERROR)

# basic commands

include(test_repl-quit_cmd.cmake)
include(test_repl-version_cmd.cmake)
include(test_repl-clear_cmd.cmake)
include(test_repl-help_cmd.cmake)
include(test_repl-help_extended_cmd.cmake)

# options commands

include(test_repl-get_cmd.cmake)
include(test_repl-get_set_extended_cmd.cmake)
include(test_repl-set_cmd.cmake)
include(test_repl-ba_options.cmake)
include(test_repl-fragment_cmd.cmake)
include(test_repl-overflow_cmd.cmake)
include(test_repl-bv_widening.cmake)
include(test_repl-ctl_star_cmd.cmake)
include(test_repl-ltl_decisions_cmd.cmake)
include(test_repl-ltl_execution_cmd.cmake)
include(test_repl-ltl_env.cmake)
include(test_repl-limit_env.cmake)
include(test_repl-global_limits.cmake)
include(test_repl-realizable_bv1.cmake)
include(test_repl-sat_fixed_future_input.cmake)
include(test_repl-ltl_temporal_semantics.cmake)
include(test_repl-ltl_finite_fixed_step_guard.cmake)
include(test_repl-ltl_routing_verdicts.cmake)
include(test_repl-ltl_once_rewrite_clause_start.cmake)
include(test_repl-sometimes_engines_agree.cmake)
include(test_repl-sat_lookback_inputs.cmake)
include(test_repl-ltl_features.cmake)
include(test_repl-ltl_strategy_size.cmake)
include(test_repl-ltl_finite.cmake)
include(test_repl-self_check_bound.cmake)
include(test_repl-gr1.cmake)
include(test_repl-ltl_finite_fixed_read.cmake)
include(test_repl-ltl_finite_strong_reads.cmake)
include(test_repl-temporal_commands.cmake)
include(test_repl-ba_operator_matrix.cmake)
include(test_repl-constant_errors.cmake)
include(test_repl-qlt_union_after_top.cmake)
include(test_repl-qlt_named_points.cmake)
include(test_repl-ltl_operator_interplay.cmake)
include(test_repl-ltl_sweep.cmake)
include(test_repl-early_time.cmake)
include(test_repl-entry_parity.cmake)
include(test_repl-ltl_compositional.cmake)
include(test_repl-ltl_operator_matrix.cmake)
include(test_repl-ltl_trivial_formulas.cmake)
include(test_repl-ltl_refinement.cmake)
include(test_repl-ltl_finite_past_over_future.cmake)
include(test_repl-ltl_data_game.cmake)
include(test_repl-self_check_files.cmake)
include(test_repl-program_set.cmake)
include(test_repl-program_set_note_table.cmake)
include(test_repl-ltl_normalization.cmake)
include(test_repl-negated_temporal_disjunction.cmake)
include(test_repl-solver_paths.cmake)
include(test_repl-interpreter_paths.cmake)
include(test_repl-pwr_operator_matrix.cmake)
include(test_repl-revision_reads_history.cmake)
include(test_repl-evaluator_paths.cmake)
include(test_repl-ba_paths.cmake)
include(test_repl-print_constant_types.cmake)
include(test_repl-tlsf_import.cmake)
include(test_repl-implicit_always_warning.cmake)
include(test_repl-misc_cmd.cmake)
include(test_repl-error_quits.cmake)
include(test_repl-hsb_literals.cmake)
if(TAU_BUILD_CODEGEN_TESTS)
	include(test_repl-codegen_cli.cmake)
endif()
# after codegen_cli: its undecided cases reuse the slow_game stub built there
include(test_repl-ltl_command_matrix.cmake)
include(test_repl-ba_constants_cmd.cmake)
include(test_repl-print_cast_complement.cmake)
# enable_disable_cmd.cmake supersedes main's separate enable_cmd/disable_cmd
# files: it covers every option they did (and more) under the same test names,
# so including all three would collide on duplicate ctest names.
include(test_repl-enable_disable_cmd.cmake)
include(test_repl-toggle_cmd.cmake)
include(test_repl-option_aliases.cmake)
include(test_repl-overflow_warnings.cmake)

# commands for specs, formulas and terms

include(test_repl-valid_cmd.cmake)
include(test_repl-sat_cmd.cmake)
include(test_repl-print_operator_letters.cmake)
include(test_repl-always_split_pairs.cmake)
include(test_repl-temporal_word_synonyms.cmake)
include(test_repl-temporal_operators.cmake)
include(test_repl-path_simplification_under_temporal.cmake)
include(test_repl-unsat_cmd.cmake)
include(test_repl-print_binder_names.cmake)
include(test_repl-realizable_cmd.cmake)
include(test_repl-constant_solve.cmake)
include(test_repl-unrealizable_cmd.cmake)
include(test_repl-self_check_stop.cmake)
include(test_repl-self_check_routes.cmake)
include(test_repl-refuses_like_run.cmake)
include(test_repl-spec_free_variable.cmake)
# AP-35: solver_cmd.cmake (not solve_cmd.cmake -- no such file ever existed,
# which is why the commented-out include below never worked) already
# covers the `solve` command's happy path with a bitvector/cvc5 equation.
# issue-60: plain, non-bv equations (`solve x:sbf = 1`, `solve x = 0`, ...)
# used to abort the REPL with std::logic_error "ba_types::type_tree: invalid
# ba_type_id" inside print_solver_cmd_solution; solve_cmd was passing it a
# grammar nonterminal instead of a BA type id. Fixed, and covered here.
include(test_repl-solver_cmd.cmake)
include(test_repl-sbf_splitter_names.cmake)
# issue-60: `lgrs` used to abort on every equation tried (bf, bv, with/without
# cvc5) -- an assertion failure in tree<node>::child_tree, hit inside
# api<node>::lgrs(tref), which indexed the wff rather than the bf_eq when
# screening for non-Boolean operations. On top of that it shared solve_cmd's
# BA-type-id defect. Both fixed; see also the "lgrs" test in
# tests/api/test_api-tref_api.cpp for the API-level view.
include(test_repl-lgrs_cmd.cmake)
include(test_repl-lgrs_trivial_equation.cmake)
include(test_repl-lgrs_bound_variables.cmake)
include(test_repl-normalize_cmd.cmake)
include(test_repl-quantifier_under_temporal.cmake)
include(test_repl-qelim_cmd.cmake)
# subformula selection commands
include(test_repl-subformulas_cmd.cmake)
include(test_repl-print_cast_operand.cmake)
include(test_repl-select_cmd.cmake)
include(test_repl-select_history.cmake)
include(test_repl-count_range.cmake)
include(test_repl-functional_quantifiers.cmake)
include(test_repl-print_binder_types.cmake)
include(test_repl-run_cmd.cmake)
include(test_repl-run_cmd-crash_regression.cmake)
include(test_repl-run_cmd-tau_values.cmake)
include(test_repl-load_growth.cmake)
include(test_repl-output_prefer.cmake)

# substitution and instantiation commands
include(test_repl-instantiation_cmd.cmake)
include(test_repl-substitution_cmd.cmake)
include(test_repl-subst_capture.cmake)

# normal form commands
include(test_repl-cnf_cmd.cmake)
include(test_repl-print_products.cmake)
include(test_repl-dnf_cmd.cmake)
include(test_repl-nnf_cmd.cmake)
include(test_repl-print_grouping.cmake)
include(test_repl-mnf_cmd.cmake)
include(test_repl-onf_cmd-crash_regression.cmake)

# what the commands print reads back as what they printed
include(test_repl-print_roundtrip.cmake)

# history and definitions commands
include(test_repl-history_cmd.cmake)
include(test_repl-sbf_canonical_print.cmake)
include(test_repl-definition_cmd.cmake)
include(test_repl-definition_symbolic_call.cmake)
include(test_repl-uconst_binding.cmake)
include(test_repl-io_definition_cmd.cmake)
# ADT (algebraic data type) definitions (def_type_cmd) and their effect on
# normalize/sat/unsat/solve/run once a `type` statement has been accepted.
include(test_repl-adt.cmake)
# the variables that fex and fall bind, typed apart from the others
include(test_repl-functional_binder_types.cmake)


# session management and type inspection
include(test_repl-reset_cmd.cmake)
include(test_repl-whatis_cmd.cmake)
include(test_repl-print_fallback.cmake)

# blasting on/off equivalence
include(test_repl-blasting_equiv.cmake)

# LTL strategy execution
include(test_repl-strategy_exec.cmake)
include(test_repl-ltl_run_past_over_future.cmake)

# CLI entry points of the tau executable itself (not REPL commands):
# --version, the interactive REPL loop, and the specification-file path.
include(test_repl-cli.cmake)

# Limit options that change algorithm behavior (give-up branches).
include(test_repl-limit_effects.cmake)
include(test_repl-demos.cmake)
include(test_repl-bdd_capacity.cmake)

if(TAU_BUILD_CODEGEN_TESTS)
	# `tau compile` verb
	include(test_repl-compile_verb.cmake)

	# `tau gen` verb
	include(test_repl-gen_verb.cmake)
endif()

# TODO (HIGH) add tests for help definition,...
# TODO (VERY_HIGH) add tests for normalize command
# TODO (VERY_HIGH) add tests  definition command
# TODO (VERY_HIGH) add tests for configuration commands
# TODO (VERY_HIGH) add tests for examples command
# TODO (VERY_HIGH) add tests for outputs command

# The cases that exercise the ltlsynt route itself (its tools, caps,
# exports and failures) keep it: a GR(1) spec would otherwise take the
# GR(1) engine under the default gr1-route auto.
set(TAU_REPL_LTLSYNT_ROUTE_TESTS
	test_repl-ltl_cmd-realizable
	test_repl-ltl_cmd-backend_failure_is_unknown
	test_repl-ltl_cmd-no_spot_is_unknown
	test_repl-sat-garbled_hoa_is_unknown
	test_repl-ltl_cmd-garbage_output_is_unknown
	test_repl-realizable-alg_d_no_verdict_is_unknown
	test_repl-ltl_decisions-ltl_agrees_with_realizable
	test_repl-ltl_execution-qlt_algorithm_b_trace_names_atoms
	test_repl-ltl_execution-qlt_algorithm_a_trace_skeleton
	test_repl-ltl_env-export_hoa
	test_repl-ltl_env-export_dot
	test_repl-ltl_env-witness
	test_repl-ltl_env-witness_old_ltlsynt_says_why
	test_repl-ltl_env-explain_old_ltlsynt_says_why
	test_repl-ltl_env-witness_unreal_dual_says_why
	test_repl-ltl_env-witness_slow_dual_says_why
	test_repl-ltl_env-game_cache_follows_hoa_state_cap
	test_repl-ltl_env-synth_algo_set_sd_realizable
	test_repl-ltl_env-synth_algo_set_ds_realizable
	test_repl-ltl_env-synth_algo_set_ps_realizable
	test_repl-ltl_env-synth_algo_set_lar_realizable
	test_repl-ltl_env-synth_algo_set_acd_realizable
	test_repl-ltl_env-synth_algo_set_lar_old_realizable
	test_repl-ltl_routing-ltl_trace_implication_realizable
	test_repl-ltl_routing-witness_names_atoms
	test_repl-ltl_routing-ltl_atoms_as_written
	test_repl-ltl_routing-witness_atoms_as_written
	test_repl-ltl_features-explain
	test_repl-ltl_features-cap_does_not_reach_next_decision
	test_repl-ltl_features-assume_guarantee_arbiter_of_five_clients_zero_spelling
	test_repl-ltl_features-one_proposition_per_class_of_atoms
	test_repl-ltl_size-bound_below_size_is_unknown
	test_repl-ltl_size-wrong_default_strategy_takes_another
	test_repl-ltl_size-wrong_strategy_everywhere_is_unknown
	test_repl-ltl_operators-witness_keeps_input_up
	test_repl-ltl_operators-timeout_realizable_unknown
	test_repl-ltl_operators-timeout_unrealizable_unknown
	test_repl-ltl_refinement-round_cap_is_unknown_then_data_game
	test_repl-ltl_refinement-window_path_cap_is_unknown_then_data_game
	test_repl-ltl_refinement-data_fixpoint_cap_is_unknown
	test_repl-ltl_refinement-undecided_error_says_unknown
	test_repl-ltl_refinement-observed_abstraction_after_a_lost_strategy
	test_repl-ltl_refinement-ltl_traces_an_infeasible_edge
	test_repl-ltl_refinement-ltl_prints_the_safety_formula
	test_repl-ltl_refinement-ltl_ctl_star_explains_the_tableau_reduction
	test_repl-ltl_refinement-ltlfilt_without_ltlf_translation_is_unknown
	test_repl-ltl_refinement-ltlfilt_without_tautology_leaves_algorithm_b
	test_repl-ltl_refinement-ltlfilt_line_count_mismatch_is_an_error
	test_repl-ltl_refinement-ltl_invariant_past_its_budget_is_unknown
	test_repl-ltl_refinement-algorithm_d_strategy_refused_falls_to_algorithm_a
	test_repl-ltl_refinement-export_strategy_dot_without_autfilt
	test_repl-ltl_refinement-export_strategy_file_flush_failure
	test_repl-ltl_refinement-export_strategy_file_unwritable
	test_repl-ltl_refinement-ltl_traces_an_edgeless_strategy_state
	test_repl-ltl_refinement-self_check_catches_a_lying_game
	test_repl-ltl_refinement-self_check_draws_unread_inputs
	test_repl-ltl_data_game-widened_values_cache_and_reset
	test_repl-ltl_data_game-combination_cap_leaves_the_codes
	test_repl-ltl_data_game-node_cap_leaves_the_code_game
	test_repl-ltl_data_game-formula_regions_decide
	test_repl-ltl_data_game-fixpoint_round_cap_leaves_the_formula_game
	test_repl-ltl_data_game-distinct_atoms_stay_distinct_letters
	test_repl-ltl_data_game-complementary_atoms_meet_the_goal
	test_repl-ltl_data_game-unreadable_game_streett
	test_repl-ltl_data_game-unreadable_game_multi
	test_repl-ltl_data_game-unreadable_game_env_start
	test_repl-ltl_data_game-unreadable_game_foreign
	test_repl-ltl_data_game-unreadable_game_ap_index
	test_repl-ltl_data_game-unreadable_game_bad_label
	test_repl-ltl_normalization-k_ary_walk_forbids_a_triple
	test_repl-ltl_normalization-k_ary_walk_subset_cap
	test_repl-ltl_normalization-k_ary_forbidden_pairs_spend_no_check
	test_repl-ltl_normalization-globally_false_atom_skips_other_types
	test_repl-realizable_cmd-data_game_bv_closed_regions_off
	test_repl-realizable_cmd-bv_budget_products_of_steps
	test_repl-realizable_cmd-data_game_many_props
	test_repl-limit_effect-qlt_t3_cap_falls_back
	test_repl-strategy_exec-sq1_01_f_g_o1_eq0_exports_hoa
	test_repl-realizable-no_spot_passes_its_error_on
	test_repl-ltl_size-strategy_checked_without_its_acceptance
	test_repl-ltl_size-check_against_formula_reaches_the_time_limit
	test_repl-ltl_size-check_against_formula_within_the_time_limit
	test_repl-ltl_size-check_against_inputs_reaches_the_time_limit
	test_repl-ltl_refinement-data_game_verdict_prints_no_unknown_of_the_attempt
	test_repl-ltl_data_game-widened_variable_shift_keeps_its_width
	test_repl-ltl_data_game-node_bound_falls_back_to_formulas
	test_repl-ltl_data_game-unreadable_game_no_parity
	test_repl-ltl_data_game-failed_construction_asks_the_next
	test_repl-ltl_data_game-failed_construction_streett_game_decides
	test_repl-ltl_data_game-every_failed_construction_is_told
	test_repl-ltl_data_game-bv_quotient_remainder_circuits
	test_repl-ltl_data_game-bv_remainder_chain_unrealizable
	test_repl-ltl_data_game-bv_quotient_chain_unrealizable
	test_repl-realizable_cmd-independent_props-eight_responses_sat
	test_repl-realizable_cmd-independent_props-seven_requests
	test_repl-realizable_cmd-independent_props-related_streams_unchanged
	test_repl-ltl_features-assume_guarantee_arbiter_of_five_clients
)
foreach(_tau_repl_test ${TAU_REPL_LTLSYNT_ROUTE_TESTS})
	if(TEST "${_tau_repl_test}")
		set_property(TEST "${_tau_repl_test}" APPEND PROPERTY
			ENVIRONMENT "TAU_GR1_ROUTE=off")
	endif()
endforeach()

# For every REPL case defined above: no LLM key, so no case sends anything
# to a provider (a case's own setting comes later and wins), and the Spot
# store package's bin dir. CTest has no per-directory environment, and these
# cases are registered directly through add_test(), so each test's existing
# ENVIRONMENT is extended rather than replaced.
get_property(_tau_repl_tests DIRECTORY PROPERTY TESTS)
foreach(_tau_repl_test ${_tau_repl_tests})
	get_test_property("${_tau_repl_test}" ENVIRONMENT _tau_repl_env)
	if(_tau_repl_env STREQUAL "NOTFOUND")
		set(_tau_repl_env "")
	endif()
	list(PREPEND _tau_repl_env "OPENAI_API_KEY=" "ANTHROPIC_API_KEY=")
	# a case that sets TAU_SPOT_BIN (a stub folder) keeps its own
	if(TAU_SPOT_BIN AND NOT _tau_repl_env MATCHES "TAU_SPOT_BIN=")
		list(APPEND _tau_repl_env "TAU_SPOT_BIN=${TAU_SPOT_BIN}")
	endif()
	set_tests_properties("${_tau_repl_test}" PROPERTIES
		ENVIRONMENT "${_tau_repl_env}")
	# unset, not emptied (an empty one is an option value), unless the
	# case sets it
	if(NOT _tau_repl_env MATCHES "TAU_NLANG_API_KEY=")
		set_tests_properties("${_tau_repl_test}" PROPERTIES
			ENVIRONMENT_MODIFICATION "TAU_NLANG_API_KEY=unset:")
	endif()
endforeach()

include(tau-cross-test-environment)
tau_set_cross_test_environment()

# sample for comparing output with a file
#add_test(NAME test_name COMMAND bash -c "$<TARGET_FILE:${TAU_EXECUTABLE_NAME}> | diff - test_name.dump")
