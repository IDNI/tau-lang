cmake_minimum_required(VERSION 3.22.1 FATAL_ERROR)

# basic commands

include(test_repl-quit_cmd.cmake)
include(test_repl-atomless.cmake)
include(test_repl-tau_one_algebra.cmake)
include(test_repl-tau_boolean_laws.cmake)
include(test_repl-reserved_engine_streams.cmake)
include(test_repl-aux_stream_parsimony.cmake)
include(test_repl-version_cmd.cmake)
include(test_repl-clear_cmd.cmake)
include(test_repl-help_cmd.cmake)
include(test_repl-help_extended_cmd.cmake)
include(test_repl-help_examples.cmake)
include(test_repl-first_program.cmake)

# options commands

include(test_repl-get_cmd.cmake)
include(test_repl-get_set_extended_cmd.cmake)
include(test_repl-set_cmd.cmake)
include(test_repl-ba_options.cmake)
include(test_repl-ltl_cmd.cmake)
include(test_repl-overflow_cmd.cmake)
include(test_repl-overflow_typing_cost.cmake)
include(test_repl-type_inference_paths.cmake)
include(test_repl-modes_and_text.cmake)
include(test_repl-bv_widening.cmake)
include(test_repl-api_path_cmd.cmake)
include(test_repl-ltl_decisions_cmd.cmake)
include(test_repl-ltl_fixed_step_past_cost.cmake)
include(test_repl-decision_cost.cmake)
include(test_repl-equation_parts.cmake)
include(test_repl-run_keeps_its_start.cmake)
include(test_repl-safety_fixpoints_fall_through.cmake)
include(test_repl-ltl_execution_cmd.cmake)
include(test_repl-step_value.cmake)
include(test_repl-ltl_env.cmake)
include(test_repl-limit_env.cmake)
include(test_repl-global_limits.cmake)
include(test_repl-bv_growing_bits.cmake)
include(test_repl-bv_zero_extension.cmake)
include(test_repl-bv_defelim_sum.cmake)
include(test_repl-realizable_bv1.cmake)
include(test_repl-fixpoint_route.cmake)
include(test_repl-sat_fixed_future_input.cmake)
include(test_repl-ltl_temporal_semantics.cmake)
include(test_repl-ltl_finite_fixed_step_guard.cmake)
include(test_repl-far_fixed_step.cmake)
include(test_repl-ltl_routing_verdicts.cmake)
include(test_repl-ltl_once_rewrite_clause_start.cmake)
include(test_repl-sometimes_engines_agree.cmake)
include(test_repl-sat_lookback_inputs.cmake)
include(test_repl-ltl_features.cmake)
include(test_repl-aiger_export.cmake)
include(test_repl-ltl_strategy_size.cmake)
include(test_repl-ltl_finite.cmake)
include(test_repl-ltl_finite_fixed_read.cmake)
include(test_repl-tau_constant_reads_before_start.cmake)
include(test_repl-tau_constant_read_ahead_start.cmake)
include(test_repl-tau_value_laws_at_the_start.cmake)
include(test_repl-valid_read_ahead.cmake)
include(test_repl-negated_read_ahead.cmake)
include(test_repl-ltl_finite_strong_reads.cmake)
include(test_repl-temporal_commands.cmake)
include(test_repl-ba_operator_matrix.cmake)
include(test_repl-constant_errors.cmake)
include(test_repl-bare_one.cmake)
include(test_repl-stream_type_note.cmake)
include(test_repl-qlt_union_after_top.cmake)
include(test_repl-qlt_named_points.cmake)
include(test_repl-qlt_named_point_inputs.cmake)
include(test_repl-qlt_elimination.cmake)
include(test_repl-str.cmake)
include(test_repl-ask_check_again.cmake)
# the independent string suite (tests/string_oracle)
include(test_repl-string_independent_laws.cmake)
include(test_repl-string_independent_random.cmake)
include(test_repl-string_independent_programs.cmake)
include(test_repl-string_independent_runs.cmake)
include(test_repl-string_independent_choices.cmake)
include(test_repl-ltl_operator_interplay.cmake)
include(test_repl-ltl_sweep.cmake)
include(test_repl-readme_examples.cmake)
include(test_repl-early_time.cmake)
include(test_repl-start_at_zero.cmake)
include(test_repl-evaluator_coverage.cmake)
include(test_repl-entry_parity.cmake)
include(test_repl-ltl_compositional.cmake)
include(test_repl-ltl_operator_matrix.cmake)
include(test_repl-ltl_trivial_formulas.cmake)
include(test_repl-ltl_pipeline.cmake)
include(test_repl-ltl_finite_past_over_future.cmake)
include(test_repl-ltl_finite_kept_reads.cmake)
include(test_repl-ltl_data_game.cmake)
include(test_repl-data_game_turns.cmake)
include(test_repl-ltl_data_fixpoint.cmake)
include(test_repl-this_stream_data_game.cmake)
include(test_repl-self_check_files.cmake)
include(test_repl-program_set.cmake)
include(test_repl-program_set_note_table.cmake)
include(test_repl-semantic_operators.cmake)
include(test_repl-two_type_split.cmake)
include(test_repl-ltl_normalization.cmake)
include(test_repl-aiger_trace.cmake)
include(test_repl-negated_temporal_disjunction.cmake)
include(test_repl-solver_paths.cmake)
include(test_repl-interpreter_paths.cmake)
include(test_repl-pwr_operator_matrix.cmake)
include(test_repl-revision_reads_history.cmake)
include(test_repl-revision_history_steps.cmake)
include(test_repl-revision_goals.cmake)
include(test_repl-guarded_rule_update.cmake)
include(test_repl-revision_alternatives.cmake)
include(test_repl-revision_pointwise.cmake)
include(test_repl-update_cost.cmake)
include(test_repl-revision_by_rule.cmake)
include(test_repl-rules_after_rules.cmake)
include(test_repl-features_side_by_side.cmake)
include(test_repl-this_stream.cmake)
include(test_repl-refused_inputs.cmake)
include(test_repl-evaluator_paths.cmake)
include(test_repl-ba_paths.cmake)
include(test_repl-print_constant_types.cmake)
include(test_repl-tlsf_import.cmake)
include(test_repl-tlsf_import_comments.cmake)
include(test_repl-tlsf_import_diagnostics.cmake)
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
include(test_repl-messages_ltl_help_options.cmake)
include(test_repl-refusal_advice.cmake)
include(test_repl-overflow_warnings.cmake)

# commands for specs, formulas and terms

include(test_repl-valid_cmd.cmake)
include(test_repl-sat_cmd.cmake)
include(test_repl-second_order.cmake)
include(test_repl-second_order_texts.cmake)
# independent suite: expected answers from tests/second_order_oracle (not from tau)
include(test_repl-second_order_independent_ladder.cmake)
include(test_repl-second_order_independent_prefix.cmake)
include(test_repl-second_order_independent_examples.cmake)
include(test_repl-second_order_independent_counterexamples.cmake)
include(test_repl-second_order_independent_types.cmake)
include(test_repl-second_order_independent_functional.cmake)
include(test_repl-second_order_independent_theorems.cmake)
include(test_repl-second_order_independent_cegar.cmake)
include(test_repl-second_order_independent_solve.cmake)
include(test_repl-second_order_independent_refuse.cmake)
include(test_repl-second_order_independent_scaling.cmake)
include(test_repl-second_order_independent_rulings.cmake)
include(test_repl-second_order_independent_calls.cmake)
include(test_repl-second_order_independent_transformations.cmake)
include(test_repl-second_order_independent_closure.cmake)
# independent suite: expected answers from tests/operators_oracle (not from tau)
include(test_repl-operators_independent.cmake)
include(test_repl-print_operator_letters.cmake)
include(test_repl-always_split_pairs.cmake)
include(test_repl-temporal_word_synonyms.cmake)
include(test_repl-temporal_operators.cmake)
# the independent temporal suite (tests/temporal_oracle)
include(test_repl-temporal_independent_gr1.cmake)
include(test_repl-temporal_independent_gfconj.cmake)
include(test_repl-temporal_independent_past.cmake)
include(test_repl-temporal_independent_lookback.cmake)
include(test_repl-temporal_independent_step0.cmake)
include(test_repl-temporal_independent_laws.cmake)
include(test_repl-temporal_independent_shapes.cmake)
include(test_repl-temporal_independent_random.cmake)
include(test_repl-temporal_independent_refusal.cmake)
include(test_repl-temporal_independent_run.cmake)
include(test_repl-path_simplification_under_temporal.cmake)
include(test_repl-unsat_cmd.cmake)
include(test_repl-print_binder_names.cmake)
include(test_repl-realizable_after.cmake)
include(test_repl-realizable_cmd.cmake)
include(test_repl-constant_solve.cmake)
include(test_repl-unrealizable_cmd.cmake)
include(test_repl-self_check_stop.cmake)
include(test_repl-self_check_routes.cmake)
include(test_repl-refuses_like_run.cmake)
include(test_repl-spec_free_variable.cmake)
include(test_repl-session_stream_types.cmake)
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
include(test_repl-undecided_part.cmake)
include(test_repl-qelim_cmd.cmake)
# subformula selection commands
include(test_repl-subformulas_cmd.cmake)
include(test_repl-print_cast_operand.cmake)
include(test_repl-select_cmd.cmake)
include(test_repl-select_history.cmake)
include(test_repl-count_range.cmake)
include(test_repl-parse_chains.cmake)
include(test_repl-parse_long_names.cmake)
include(test_repl-functional_quantifiers.cmake)
include(test_repl-print_binder_types.cmake)
include(test_repl-print_atom_types.cmake)
include(test_repl-run_cmd.cmake)
include(test_repl-run_cmd-crash_regression.cmake)
include(test_repl-run_step_diagnostic_order.cmake)
include(test_repl-run_cmd-tau_values.cmake)
include(test_repl-run_cmd-quoted_specs.cmake)
include(test_repl-load_growth.cmake)
include(test_repl-output_prefer.cmake)
include(test_repl-run_written_output.cmake)
include(test_repl-run_asked_inputs.cmake)
include(test_repl-bv_cast_operand.cmake)

# substitution and instantiation commands
include(test_repl-instantiation_cmd.cmake)
include(test_repl-substitution_cmd.cmake)
include(test_repl-subst_capture.cmake)
include(test_repl-subst_stream_pattern.cmake)
include(test_repl-subst_quantified_value.cmake)

# normal form commands
include(test_repl-cnf_cmd.cmake)
include(test_repl-print_products.cmake)
include(test_repl-dnf_cmd.cmake)
include(test_repl-nnf_cmd.cmake)
include(test_repl-print_grouping.cmake)
include(test_repl-mnf_cmd.cmake)
include(test_repl-pnf_cmd.cmake)
include(test_repl-onf_cmd-crash_regression.cmake)
include(test_repl-onf_inclusion.cmake)

# what the commands print reads back as what they printed
include(test_repl-print_roundtrip.cmake)

# history and definitions commands
include(test_repl-history_cmd.cmake)
include(test_repl-print_history.cmake)
include(test_repl-listings.cmake)
include(test_repl-sbf_canonical_print.cmake)
include(test_repl-sbf_hash_by_names.cmake)
include(test_repl-definition_cmd.cmake)
include(test_repl-definition_rule_order.cmake)
include(test_repl-definition_symbolic_call.cmake)
include(test_repl-function_call_as_formula.cmake)
include(test_repl-uconst_binding.cmake)
include(test_repl-uconst_condition.cmake)
include(test_repl-uconst_one_type.cmake)
include(test_repl-io_definition_cmd.cmake)
include(test_repl-named_input_lines.cmake)
# ADT (algebraic data type) definitions (def_type_cmd) and their effect on
# normalize/sat/unsat/solve/run once a `type` statement has been accepted.
include(test_repl-adt.cmake)
include(test_repl-tuple_substitution.cmake)
include(test_repl-wire_key_order.cmake)
# the variables that fex and fall bind, typed apart from the others
include(test_repl-functional_binder_types.cmake)
# s and i beside the variables that fex and fall bind
include(test_repl-functional_binders.cmake)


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
# The shell of a case fails it when a tau it started ended abnormally.
include(test_repl-helper_abnormal_end.cmake)

# Limit options that change algorithm behavior (give-up branches).
include(test_repl-limit_effects.cmake)
include(test_repl-demos.cmake)
include(test_repl-tutorial.cmake)
include(test_repl-bdd_capacity.cmake)

# one case for each fault that was found (../regressions)
include(test_repl-regression.cmake)

if(TAU_BUILD_CODEGEN_TESTS)
	# `tau compile` verb
	include(test_repl-compile_verb.cmake)
	include(test_repl-compile_types.cmake)

	# `tau gen` verb
	include(test_repl-gen_verb.cmake)
endif()

# TODO (HIGH) add tests for help definition,...
# TODO (VERY_HIGH) add tests for normalize command
# TODO (VERY_HIGH) add tests  definition command
# TODO (VERY_HIGH) add tests for configuration commands
# TODO (VERY_HIGH) add tests for examples command
# TODO (VERY_HIGH) add tests for outputs command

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

include(test_repl-numeric_terms.cmake)
include(test_repl-plain_numbers.cmake)
include(test_repl-syntax_conditional_types.cmake)

# signed integers, generated by tests/numeric_oracle/gen_suite.py

include(test_repl-numeric_independent_int_constants.cmake)
include(test_repl-numeric_independent_int_errors.cmake)
include(test_repl-numeric_independent_int_widths.cmake)
include(test_repl-numeric_independent_int_on.cmake)
include(test_repl-numeric_independent_int_off.cmake)
include(test_repl-numeric_independent_int_definitions.cmake)
include(test_repl-numeric_independent_int_read_back.cmake)
include(test_repl-numeric_independent_int_solve.cmake)
include(test_repl-numeric_independent_int_time.cmake)
include(test_repl-numeric_independent_int_warnings.cmake)
include(test_repl-numeric_independent_int_examples.cmake)

# floating point, generated by the same generator
include(test_repl-numeric_independent_int_eventually.cmake)
include(test_repl-numeric_independent_float_constants.cmake)
include(test_repl-numeric_independent_float_errors.cmake)
include(test_repl-numeric_independent_float_order.cmake)
include(test_repl-numeric_independent_float_arith.cmake)
include(test_repl-numeric_independent_float_casts.cmake)
include(test_repl-numeric_independent_float_time.cmake)
include(test_repl-numeric_independent_float_eventually.cmake)
include(test_repl-numeric_independent_float_examples.cmake)
include(test_repl-numeric_types.cmake)

# answers derived by hand, with the reason of each
include(test_repl-examples_time.cmake)
include(test_repl-examples_programs.cmake)
include(test_repl-examples_values.cmake)
include(test_repl-examples_runs.cmake)
include(test_repl-examples_messages.cmake)

include(tau-cross-test-environment)
tau_set_cross_test_environment()

# sample for comparing output with a file
#add_test(NAME test_name COMMAND bash -c "$<TARGET_FILE:${TAU_EXECUTABLE_NAME}> | diff - test_name.dump")
