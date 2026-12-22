#
# The data fixpoints have no cap on their rounds (Ohad suggested dropping
# the option ltl-data-fixpoint-rounds): each fixpoint of a data game over
# formulas, and the check of a strategy against the data, ends on its own
# (see the top of src/ltl_aba_data_game.tmpl.h), and only the time and
# memory limits of the command end one early. No surface sets a cap: not
# the REPL, not the command line, not the variable the option read.
#

include(add_repl_test)

# These cases are about the LTL pipeline.
tau_repl_file_env(TAU_LTL_FIXPOINT_ROUTE=off)

# The REPL knows no such option.
add_repl_test(ltl_data_fixpoint-set_is_unknown
	"set ltl-data-fixpoint-rounds 1"
	"Unknown option \\(name=ltl-data-fixpoint-rounds\\)"
	NO_TRACE FAIL_REGEX "ltl-data-fixpoint-rounds: |%[0-9]+: ")
add_repl_test(ltl_data_fixpoint-get_is_unknown
	"get ltl-data-fixpoint-rounds"
	"Unknown option \\(name=ltl-data-fixpoint-rounds\\)"
	NO_TRACE FAIL_REGEX "ltl-data-fixpoint-rounds: |%[0-9]+: ")

# The command line refuses the flag (run without a shell, so that it runs on
# Windows as well), and --help does not list it.
add_test(NAME "test_repl-ltl_data_fixpoint-flag_is_unknown"
	COMMAND "${CMAKE_COMMAND}" "-DTAU=${TAU_LAUNCHER}"
	"-DOPTION=--ltl-data-fixpoint-rounds"
	-P "${CMAKE_CURRENT_LIST_DIR}/../check_temporal_cap_cli.cmake")
tau_repl_measure_case("test_repl-ltl_data_fixpoint-flag_is_unknown")
add_raw_repl_test(ltl_data_fixpoint-help_does_not_list_it
	"${TAU_RUN} --help"
	"time-limit" FAIL_REGEX "ltl-data-fixpoint-rounds")

# The variable TAU_LTL_DATA_FIXPOINT_ROUNDS is read by nothing. Set to 1, it
# used to stop each data fixpoint after one round; the three cases below
# then answered UNKNOWN, or no verdict at all.

# Comparisons between two sbf streams take no code, so the game is played
# on formulas, whose regions grow in two rounds. Over atoms the abstraction
# does not decide it first (see ltl_data_game-formula_regions_decide). The
# self-check plays the strategy the game builds.
set(DF_FORMULA_SPEC "(always ([t > 0] -> (o2[t]:sbf < i1[t-1]:sbf || i1[t-1]:sbf = 0))) && (sometimes (o1[t]:sbf < i1[t]:sbf && o1[t]:sbf != 0 || i1[t]:sbf = 0))")
add_repl_test(ltl_data_fixpoint-formula_game_runs_to_its_fixpoint
	"realizable ${DF_FORMULA_SPEC}."
	"\\[ltl_aba\\] REALIZABLE \\(data game\\)\n.*%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "UNKNOWN|UNREALIZABLE|contradicts itself|%1: F|${TAU_REPL_DEFAULT_FAIL_REGEX}"
	REQUIRES ltlsynt
	ENV "TAU_LTL_PROPOSITIONS=atoms" "TAU_LTL_DATA_FIXPOINT_ROUNDS=1")

# A comparison of an input with an uninterpreted constant: the abstraction
# lets the environment set it step by step, so only the data game decides;
# c = 0 wins.
add_repl_test(ltl_data_fixpoint-constant_game_runs_to_its_fixpoint
	"set ltl-self-check-steps 0. realizable G F(i1[t]:bv[1] <:c>:bv[1] = 0)"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "UNKNOWN|%1: F|${TAU_REPL_DEFAULT_FAIL_REGEX}"
	REQUIRES ltlsynt
	ENV "TAU_LTL_DATA_FIXPOINT_ROUNDS=1")

# o1 would have to repeat every six steps and flip every two. A node table
# of one node (TAU_TEST_DATA_GAME_MAX_NODES, a hook of the tests) leaves the
# codes undecided, so the abstraction's strategy is checked against the
# data and the game is played on formulas; both run to their fixpoints.
set(DF_CHAIN "(always ([t > 1] -> (o2[t]:bv[1] = o1[t-2]:bv[1] && o3[t]:bv[1] = o2[t-2]:bv[1] && !(o1[t]:bv[1] = o3[t]:bv[1]) && o3[t-2]:bv[1] = o1[t]:bv[1]))) && (sometimes ([t > 0] && o1[t-1]:bv[1] = 1))")
add_repl_test(ltl_data_fixpoint-strategy_check_runs_to_its_fixpoint
	"realizable ${DF_CHAIN}"
	"\\[ltl_aba\\] UNREALIZABLE \\(data game\\)\n.*%1: F[\r\n]" NO_TRACE
	FAIL_REGEX "UNKNOWN|%1: T|${TAU_REPL_DEFAULT_FAIL_REGEX}"
	REQUIRES ltlsynt
	ENV "TAU_TEST_DATA_GAME_MAX_NODES=1" "TAU_LTL_DATA_FIXPOINT_ROUNDS=1")

# CONTROL (the code before the change gives this answer too): with no
# round cap, the time limit of the command bounds a fixpoint. Over formulas
# (a node table of one node), the environment can lower i1 by one at each
# step for up to 100 steps, so the regions grow by one value per round for
# about a hundred rounds; each round eliminates quantifiers over bv[8]. The
# answer names the limit, or, on a machine fast enough, is the verdict T.
add_repl_test(ltl_data_fixpoint-control_long_chain_ends_at_the_time_limit
	"realizable (sometimes ([t > 0] && (i1[t]:bv[8] >= i1[t-1]:bv[8] || i1[t]:bv[8] > {100}:bv[8]))) && (always o1[t]:bv[8] = i1[t]:bv[8])."
	"time limit reached|%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "UNKNOWN|%1: F|${TAU_REPL_DEFAULT_FAIL_REGEX}" TIMEOUT 60
	FLAGS --time-limit 2 REQUIRES ltlsynt
	ENV "TAU_TEST_DATA_GAME_MAX_NODES=1")

# The README follows the removal: the sentence on the engine options gives no
# default for the option, and still names the options that do have one
# (CONTROL), and the demos README says what the missing-ltlsynt error holds.
add_test(NAME "test_repl-ltl_data_fixpoint-readme_does_not_name_it"
	COMMAND "${CMAKE_COMMAND}" "-DFILE=${CMAKE_SOURCE_DIR}/README.md"
	"-DMUST_NOT=ltl-data-fixpoint-rounds` as 4096"
	-P "${CMAKE_CURRENT_LIST_DIR}/../check_readme_text.cmake")
tau_repl_measure_case("test_repl-ltl_data_fixpoint-readme_does_not_name_it")
add_test(NAME "test_repl-ltl_data_fixpoint-readme_control_keeps_other_caps"
	COMMAND "${CMAKE_COMMAND}" "-DFILE=${CMAKE_SOURCE_DIR}/README.md"
	"-DMUST=check, and `--ltl-max-game-aps` as 30); and the two gc knobs keep their"
	-P "${CMAKE_CURRENT_LIST_DIR}/../check_readme_text.cmake")
tau_repl_measure_case("test_repl-ltl_data_fixpoint-readme_control_keeps_other_caps")
add_test(NAME "test_repl-ltl_data_fixpoint-demos_readme_names_ltlsynt_error"
	COMMAND "${CMAKE_COMMAND}" "-DFILE=${CMAKE_SOURCE_DIR}/demos/README.md"
	"-DMUST=ends with a configuration error that names `ltlsynt` and how to install it"
	-P "${CMAKE_CURRENT_LIST_DIR}/../check_readme_text.cmake")
tau_repl_measure_case("test_repl-ltl_data_fixpoint-demos_readme_names_ltlsynt_error")
