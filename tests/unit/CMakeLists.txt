cmake_minimum_required(VERSION 3.22.1 FATAL_ERROR)

set(TESTS
	apply_rule
	antiprenexing
	antiprenexing_tau
	anti_prenex_dag
	anti_prenex_terms
	anti_prenex_subst
	anti_prenex_prims
	anti_prenex_ctx
	anti_prenex_layer0
	anti_prenex_joins
	anti_prenex_nnf
	anti_prenex_simplify
	anti_prenex_corners
	anti_prenex_layer1
	anti_prenex_witness
	anti_prenex_layer2
	anti_prenex_regression
	anti_prenex_parts
	anti_prenex_cofactors
	anti_prenex_conditions
	anti_prenex_eliminate
	anti_prenex_layer3
	anti_prenex_push
	anti_prenex_driver
	anti_prenex_layer4
	anti_prenex_fast_paths
	anti_prenex_junctions
	anti_prenex_layer5
	anti_prenex_expand
	anti_prenex_decompose
	anti_prenex_layer6
	anti_prenex_blast
	anti_prenex_common_choice
	anti_prenex_competing
	anti_prenex_foreign
	anti_prenex_pure_finite
	anti_prenex_finite
	anti_prenex_layer7
	anti_prenex_routing
	anti_prenex_linear_arithmetic
	anti_prenex_bool
	second_order
	second_order_horn
	operators
	adt_flatten
	adt_parsing
	adt_types
	adt_wire_parsing
	declared_names
	early_time
	base_ba_dispatcher
	bv_ba_hooks
	ba_constants
	ba_conformance
	ba_descriptor_pack
	ba_descriptor_pack_full
	ba_pack_traits
	literal_incomplete
	ltl_aba_limits
	ba_types
	ba_types_inference
	bounded_cache
	tables_store
	repl_history_file
	bounded_call
	spawn_capture
	data_bdd
	boolean_expr
	set_cells
	revision_rule
	canonicalize_tref
	hash_order
	temporal_connectives
	fixpoint_reduction
	machine_circuit
	fixpoint_route
	eliminability
	execution
	gc
	hooks
	interpreter
	interpreter_api_extensions
	table_step_provider
	io_context
	pointwise_revision
	pointwise_revision_matrix
	program_set
	ltl_aba
	parse_hoa
	hoa_label
	hoa_grammar
	ltl_strategy_minimize
	ltl_benchmarks
	ltl_multi_type_oracle
	ltl_correctness
	ltl_fuzz
	ltl_negative
	ltl_soundness_regression
	ltl_perf
	ltl_many_sorted
	ltl_strategy_exec

	ltl_synth_game
	ltl_aba_open_points
	qlt_route_differential
	ltl_aba_limit_polls
	data_game_closed_regions
	data_game_codes_rebuilt
	data_game_early_stop
	data_game_labels
	data_game_groups
	cli_options
	typed_line_note
	cvc5_version
	platform_macros
	codegen_parity
	cpp_codegen
	cpp_codegen_pwr
	cpp_codegen_roundtrip
	cpp_codegen_bench
	cpp_codegen_data_atoms
	cpp_codegen_program_desc
	leaf_clause
	normal_forms
	nso_ba
	nso_rr
	rr
	self_check_routes
	refuses_like_run
	product_ba
	tau_bdd
	independent_parts
	tau_diagnostics
	tau_tree
	tau_tree_from_parser
	tau_tree_printers
	traversal
	union_find
	union_find_with_sets
	modular_word
	normalize_arith
	normalize_arith_battery
	var_dict
	variant_ba
)

# calls CaDiCaL in the shared cvc5 library, which shows it on Linux
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
	list(APPEND TESTS so_cegar)
endif()

foreach(X IN LISTS TESTS)
	add("test_${X}")
endforeach()

# The data game over formula regions is played with a table of one node for
# the game over codes, so that the formulas decide. The test hook that sets
# it is TAU_LTL_DATA_GAME_MAX_NODES while ltl-data-game-max-nodes is an
# option and TAU_TEST_DATA_GAME_MAX_NODES once it is not; each build reads
# its own and passes over the other. The test checks that the codes alone
# leave its games undecided.
if(TEST test_data_game_closed_regions)
	set_property(TEST test_data_game_closed_regions APPEND PROPERTY
		ENVIRONMENT TAU_LTL_DATA_GAME_MAX_NODES=1
			TAU_TEST_DATA_GAME_MAX_NODES=1)
endif()

# codegen_parity's compile+run comparison needs the tau CLI, which unit-only
# presets don't build; bake its path in when the target exists (TAU_CODEGEN_TAU_EXE
# overrides at runtime for a binary built elsewhere), else the test skips.
if(TARGET test_codegen_parity AND TARGET ${TAU_EXECUTABLE_NAME})
	target_compile_definitions(test_codegen_parity PRIVATE
		TAU_CLI_EXE_PATH="$<TARGET_FILE:${TAU_EXECUTABLE_NAME}>")
	add_dependencies(test_codegen_parity ${TAU_EXECUTABLE_NAME})
endif()

# add() for each named suite of a subdirectory. add() takes the includes of
# tests/unit/; the test helpers (test_init.h, …) live one level higher in
# tests/, so add that too.
function(add_nested_tests)
	foreach(X IN LISTS ARGN)
		add("test_${X}")
		if(TARGET "test_${X}")
			target_include_directories("test_${X}" PUBLIC
				${CMAKE_CURRENT_SOURCE_DIR}/../..)
		endif()
	endforeach()
	tau_set_cross_test_environment()
endfunction()

# add unit tests for the parser
add_subdirectory(boolean_algebras)
add_subdirectory(parser)

include(tau-cross-test-environment)
tau_set_cross_test_environment()