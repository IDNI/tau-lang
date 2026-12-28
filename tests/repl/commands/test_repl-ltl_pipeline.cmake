# Decisions, execution, traces and export through the LTL pipeline.

include(add_repl_test)
include(tau_repl_pack)

# Every statement starts at step 0, so the reads are written forward, by the
# deepest lookback each formula had: the delay reads them back as before.
add_repl_test(ltl_pipeline-sbf_usu_2
	"realizable (((o1[t+3]:sbf = i2[t+1]:sbf) until (o2[t+3]:sbf = {X | (Y & Z)}:sbf)) since (i1[t]:sbf = {Z}:sbf)) until (o1[t+3]:sbf = 1)"
	": T" NO_TRACE REQUIRES ltlsynt TIMEOUT 20)
add_repl_test(ltl_pipeline-sbf_uos_2
	"realizable (i2[t+1]:sbf = o1[t]:sbf) until (((o2[t+3]:sbf = {X & Z}:sbf) since (i1[t+2]:sbf = {Y}:sbf)) until (o1[t+3]:sbf = 0))"
	": T" NO_TRACE REQUIRES ltlsynt TIMEOUT 20)

# Copying the input and setting o2 to one works with the usual settings.
add_repl_test(ltl_pipeline-copy_and_reach_one
	"realizable (G(i1[t]:bv[1] = 1 -> o1[t]:bv[1] = 1)) && F(o2[t]:bv[1] = 1)"
	"%1: T" FAIL_REGEX "UNKNOWN|contradicts|%1: F" REQUIRES ltlsynt)

# Exercise the LTL pipeline directly below.
tau_repl_file_env(TAU_LTL_FIXPOINT_ROUTE=off)

# A node table of one node (TAU_TEST_DATA_GAME_MAX_NODES, a hook of the
# tests) leaves the data game over codes undecided. o1 would have to repeat
# every six steps and flip every two. Formula regions decide the game.
set(_chain "(always ([t > 1] -> (o2[t]:bv[1] = o1[t-2]:bv[1] && o3[t]:bv[1] = o2[t-2]:bv[1] && !(o1[t]:bv[1] = o3[t]:bv[1]) && o3[t-2]:bv[1] = o1[t]:bv[1]))) && (sometimes ([t > 0] && o1[t-1]:bv[1] = 1))")
# ltl-refinement-rounds and ltl-window-max-paths are retired: with 1 each the
# answer is the same verdict with no bound named.
add_repl_test(ltl_pipeline-round_option_has_no_effect
	"set ltl-refinement-rounds 1. realizable ${_chain}"
	"\\[ltl_aba\\] UNREALIZABLE \\(data game\\)\n.*%[0-9]+: F[\r\n]"
	FAIL_REGEX "UNKNOWN|%[0-9]+: T"
	REQUIRES ltlsynt
	ENV TAU_TEST_DATA_GAME_MAX_NODES=1)
add_repl_test(ltl_pipeline-window_path_option_has_no_effect
	"set ltl-window-max-paths 1. realizable ${_chain}"
	"\\[ltl_aba\\] UNREALIZABLE \\(data game\\)\n.*%[0-9]+: F[\r\n]"
	FAIL_REGEX "UNKNOWN|%[0-9]+: T"
	REQUIRES ltlsynt
	ENV TAU_TEST_DATA_GAME_MAX_NODES=1)
# When the products outgrow the node table, formula regions still give a win.
add_repl_test(ltl_pipeline-data_game_verdict_prints_no_unknown_of_the_attempt
	"realizable (G ([t > 1] -> (({1}:bv[8] <= (o86[t-2]:bv[8] * o86[t-1]:bv[8])) && (({3}:bv[8] + o87[t-1]:bv[8]) != ({0}:bv[8] * i86[t-2]:bv[8]))))) && (F ([t > 1] && (((o86[t-2]:bv[8] - i86[t-2]:bv[8]) = i86[t]:bv[8]) || ((o87[t-1]:bv[8] - o87[t]:bv[8]) <= i86[t]:bv[8]))))"
	"\\[ltl_aba\\] REALIZABLE \\(data game\\).*%[0-9]+: T"
	NO_TRACE FAIL_REGEX "UNKNOWN|could not be decided|Error"
	REQUIRES ltlsynt
	ENV TAU_TEST_DATA_GAME_MAX_NODES=2048)
# The data fixpoints have no round cap: the data game over formulas decides
# the chain, with no UNKNOWN on the way.
add_repl_test(ltl_pipeline-data_fixpoints_decide_the_chain
	"realizable ${_chain}"
	"\\[ltl_aba\\] UNREALIZABLE \\(data game\\)\n.*%1: F[\r\n]"
	FAIL_REGEX "UNKNOWN|%1: T|${TAU_REPL_DEFAULT_FAIL_REGEX}"
	REQUIRES ltlsynt
	ENV TAU_TEST_DATA_GAME_MAX_NODES=1)
# Copy i1 into o1 and copy the previous o1 into o2 after its first step.
add_repl_test(ltl_pipeline-delay_a_copy_of_the_input
	"realizable (always (o2[0]:bv[1] = 1 && ([t > 0] -> o2[t]:bv[1] = o1[t-1]:bv[1]))) && (sometimes ([t > 0] && i1[t-1]:bv[1] = o1[t-1]:bv[1]))"
	"%1: T"
	FAIL_REGEX "UNKNOWN|contradicts"
	REQUIRES ltlsynt)
# o1 never changes: once it is chosen, the environment keeps i1 at one
# nonzero value that o1 does not split, so the sometimes never holds. The
# data game shows that the environment wins, and `run` answers as
# `realizable` does.
set(_unsplit "G([t > 0] -> o1[t]:sbf = o1[t-1]:sbf) && G F(i1[t]:sbf != i1[t-1] || i1[t] = 0 || ((i1[t] & o1[t]) != 0 && (i1[t] & o1[t]') != 0))")
add_repl_test(ltl_pipeline-run_lost_strategy_unrealizable_by_data_game
	"realizable ${_unsplit}"
	"\\[ltl_aba\\] UNREALIZABLE \\(data game\\).*%1: F"
	REQUIRES ltlsynt)
add_repl_test(ltl_pipeline-run_lost_strategy_is_unrealizable
	"run ${_unsplit}"
	"Tau specification is not executable: it is unrealizable"
	FAIL_REGEX "UNKNOWN|no strategy was synthesised"
	REQUIRES ltlsynt)

# The skeleton treats the three comparisons separately. Only the data
# game decides that two streams fixed at zero can never differ.
add_repl_test(ltl_pipeline-two_zero_streams_cannot_differ
	"set max-consistency-subsets 1. set ltl-propositions atoms. ltl (G(F(o1[t]:sbf != o2[t]:sbf))) && (G(o1[t]:sbf = 0 && o2[t]:sbf = 0))"
	"Output propositions: p0, p1, p2\n\nLTL skeleton: [^\n]+\n.*\nUNREALIZABLE\n"
	FAIL_REGEX "\nREALIZABLE|UNKNOWN|contradicts" REQUIRES ltlsynt
	ENV TAU_TEST_DATA_GAME_MAX_NODES=1)
# The trace names the strategy used for execution.
add_repl_test(ltl_pipeline-ltl_says_what_a_run_plays
	"ltl F(o1[t]:bv[1] = 1)"
	"Execution plays the strategy of the data game[\r\n]+REALIZABLE"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNREALIZABLE|UNKNOWN|not executable"
	REQUIRES ltlsynt
	ENV TAU_TEST_DATA_GAME_MAX_NODES=1 TAU_TEST_DATA_GAME_NO_FORMULAS=1)

# A time constraint reads the step: `[t = 2]` is the step 2 alone, and a
# number on the left reads the comparison the other way round.
add_repl_test(ltl_pipeline-time_constraint_equal_step_sat
	"realizable (G(o1[t]:bv[1] = 0 || [t = 2])) && (F(o1[t]:bv[1] = 1))"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_pipeline-time_constraint_other_step_unsat
	"realizable (G(o1[t]:bv[1] = 0 || [t = 2])) && (F(o1[t]:bv[1] = 1 && [t != 2]))"
	": F" REQUIRES ltlsynt)
add_repl_test(ltl_pipeline-time_constraint_number_left_before_sat
	"realizable (G(o1[t]:bv[1] = 0 || [3 > t])) && (F(o1[t]:bv[1] = 1 && [2 <= t]))"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_pipeline-time_constraint_number_left_after_unsat
	"realizable (G(o1[t]:bv[1] = 0 || [3 < t])) && (F(o1[t]:bv[1] = 1 && [2 >= t]))"
	": F" REQUIRES ltlsynt)

# a fixed-step atom under an eventually reads one value of the trace
add_repl_test(ltl_pipeline-positional_atom_under_eventually
	"realizable (G(o1[0]:bv[1] = 1 || (F(o1[1]:bv[1] = 1)))) && (F(o2[t]:bv[1] = 1))"
	": T" REQUIRES ltlsynt)




# An ltlfilt that prints no LTLf translation (tests/repl/stubs/odd_ltlfilt).
if(NOT WIN32)
	set(_odd_ltlfilt "TAU_SPOT_BIN=${CMAKE_CURRENT_SOURCE_DIR}/../stubs/odd_ltlfilt PATH=${TAU_STORE_SPOT_PATH}$PATH")
	add_raw_repl_test(ltl_pipeline-ltlfilt_without_ltlf_translation_is_unknown
		"${_odd_ltlfilt} ${TAU_RUN} -e \"set ltl-semantics finite. realizable F(o1[t]:bv[1] = 1)\""
		"ltlfilt printed no formula for an LTLf formula"
		FAIL_REGEX "%[0-9]+: [TF]|synthesis backend failed|Aborted|core dumped" REQUIRES ltlsynt)
endif()

# A formula with no data atom drives the step guards of its time
# constraints, as the data path does.
add_repl_test(ltl_pipeline-atomless_time_constraint_realizable
	"realizable F([t > 3])" ": T" REQUIRES ltlsynt)
add_repl_test(ltl_pipeline-atomless_time_constraints_unrealizable
	"realizable (G(F([t > 3]))) && (F(G([t < 2])))" ": F" REQUIRES ltlsynt)
add_repl_test(ltl_pipeline-atomless_time_constraints_sat
	"sat (F([t > 3])) && (G(F([t > 1])))" ": T" REQUIRES ltlsynt)

# A conjunct with a fixed-step atom and a temporal operator holding no atom:
# the atom is latched, the operator stays in the skeleton.
add_repl_test(ltl_pipeline-positional_conjunct_with_atomless_eventually
	"realizable (G(o1[0]:bv[1] = 1 || (F([t > 3])))) && (G(o2[t]:bv[1] = 1))"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_pipeline-positional_conjunct_with_eventually_needs_the_atom
	"realizable (G(o1[0]:bv[1] = 1 || (F([t > 3] && o2[t]:bv[1] = 0)))) && (G(o2[t]:bv[1] = 1)) && (G(o1[t]:bv[1] = 0))"
	": F" REQUIRES ltlsynt)

# ltl-compositional with an undecided part: with a realizable other part
# the conjunction is tried as one game, which leaves it undecided too; an
# unrealizable other part decides it. The undecided part quantifies over sbf,
# whose values are not listed, under F, and o1 is bound to its last value (o6
# to an input).
add_repl_test(ltl_pipeline-compositional_undecided_part_is_unknown
	"set ltl-compositional on. realizable (G(all x:sbf (F(o1[t]:sbf = x)))) && (G([t > 0] -> o1[t]:sbf != o1[t-1]:sbf)) && (G(F(o2[t]:bv[1] = 1)))"
	"ltl_compositional_parts:[^\n]*[^0-9]2[^0-9].*(not decided yet|no rule decides)|(not decided yet|no rule decides).*ltl_compositional_parts:[^\n]*[^0-9]2[^0-9]"
	FAIL_REGEX "%[0-9]+: [TF]" REQUIRES ltlsynt)
add_repl_test(ltl_pipeline-compositional_unrealizable_part_after_undecided_one
	"set ltl-compositional on. realizable (G(all x:sbf (F(o6[t]:sbf = x)))) && (G(o7[t]:sbf = (o6[t]:sbf & i6[t]:sbf))) && (o5[t]:bv[1] = 1 U i5[t]:bv[1] = 1)"
	": F[\r\n]"
	FAIL_REGEX "%[0-9]+: T|Error"
	REQUIRES ltlsynt)
# Over a bitvector the same part is decided: it is the conjunction of its two
# instances, each value eventually.
add_repl_test(ltl_pipeline-compositional_part_over_a_bitvector_decided
	"set ltl-compositional on. realizable (G(all x (F(o1[t]:bv[1] = x)))) && (G(F(o2[t]:bv[1] = 1)))"
	"%1: T[\r\n]" FAIL_REGEX "could not be decided|UNKNOWN|%[0-9]+: F|Error"
	REQUIRES ltlsynt)

# Two bits both different from the third must agree.
add_multiline_repl_test(ltl_pipeline-run_refuses_incompatible_bit_values
	"not executable: it is unrealizable"
	"set max-consistency-subsets 1"
	"run 2 steps (G(F(o1[t]:bv[1] != o2[t]:bv[1]))) && (G(o1[t]:bv[1] = o2[t]:bv[1] || (o2[t]:bv[1] != o3[t]:bv[1] && o1[t]:bv[1] != o3[t]:bv[1])))."
	FAIL_REGEX "o1\\[0\\] :=" REQUIRES ltlsynt
	ENV TAU_TEST_DATA_GAME_MAX_NODES=1)

# `ltl` of an invariant whose bitvector question passes its time budget
# gives no verdict, and says that the budget is why, with no UNKNOWN.
add_repl_test(ltl_pipeline-ltl_invariant_reports_bv_time_limit
	"ltl always ((o2[t+1]:bv[16] * o2[t+1]:bv[16]) <= i1[t]:bv[16] && (i1[t+1]:bv[16] * o2[t+1]:bv[16]) < (i1[t]:bv[16] + o2[t]:bv[16]))"
	"After normalization this is a safety question.*bitvector time limit reached|bitvector time limit reached.*After normalization this is a safety question"
	FLAGS --bv-solve-timeout 3 FAIL_REGEX "\nREALIZABLE|\nUNREALIZABLE|%[0-9]+: [TF]|synthesis backend failed|UNKNOWN" TIMEOUT 120)

# A join of qlt streams is a type error: qlt is no Boolean algebra. The old
# reading (a join below or above a point is the conjunction of the
# comparisons with its parts) is written as that conjunction.
add_repl_test(ltl_pipeline-qlt_join_side_is_refused
	"realizable F(o1[t]:qlt < (o2[t]:qlt | o3[t]:qlt))"
	"The type :qlt is not a Boolean algebra" FAIL_REGEX "%[0-9]+:" NO_TRACE REQUIRES qlt)
add_repl_test(ltl_pipeline-qlt_two_bounds_is_realizable
	"realizable F(o1[t]:qlt < o2[t]:qlt && o1[t]:qlt < o3[t]:qlt)"
	": T" FAIL_REGEX "UNKNOWN" REQUIRES ltlsynt qlt)
add_repl_test(ltl_pipeline-qlt_two_lower_bounds_lteq_is_realizable
	"realizable F(o1[t]:qlt <= o2[t]:qlt && o1[t]:qlt <= o3[t]:qlt)"
	": T" FAIL_REGEX "UNKNOWN" REQUIRES ltlsynt qlt)
add_repl_test(ltl_pipeline-qlt_below_itself_is_unrealizable
	"realizable F(o1[t]:qlt < o3[t]:qlt && o2[t]:qlt < o3[t]:qlt && o3[t]:qlt < o1[t]:qlt)"
	": F" FAIL_REGEX "UNKNOWN" REQUIRES ltlsynt qlt)
add_repl_test(ltl_pipeline-qlt_two_bounds_sat
	"sat ex x ex y ex z (x:qlt < y:qlt && x < z:qlt)"
	": T" FAIL_REGEX "UNKNOWN" REQUIRES qlt)

# `ltl-export-strategy dot` draws the machine of the direct fixpoint route,
# which is on here, with no Spot to be found, and
# its legend names what each proposition compares; a strategy file that cannot
# be written, or not flushed, is a warning that keeps the verdict.
if(NOT WIN32)
	add_raw_repl_test(ltl_pipeline-export_strategy_dot_without_spot
		"TAU_LTL_FIXPOINT_ROUTE=on TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=/nonexistent-dir-without-spot ${TAU_RUN} -e \"set ltl-export-strategy dot. realizable G(F(o1[t]:bv[1] = i1[t]:bv[1]))\" 2>&1"
		"=== STRATEGY DOT ===\ndigraph mealy [{]\n.* 0=p0: [io]1\\[t\\]"
		FAIL_REGEX "STRATEGY HOA|Error|Aborted|core dumped")
	add_repl_test(ltl_pipeline-export_strategy_file_flush_failure
		"set ltl-export-strategy-file \\\"/dev/full\\\". realizable G(F(o1[t]:bv[1] = i1[t]:bv[1]))"
		"failed to write the strategy export file \\(path=/dev/full\\).*: T|: T.*failed to write the strategy export file \\(path=/dev/full\\)"
		NO_TRACE REQUIRES ltlsynt)
endif()
add_repl_test(ltl_pipeline-export_strategy_file_unwritable
	"set ltl-export-strategy-file \\\"/nonexistent-dir/s.hoa\\\". realizable G(F(o1[t]:bv[1] = i1[t]:bv[1]))"
	"failed to write the strategy export file.*: T|: T.*failed to write the strategy export file"
	NO_TRACE REQUIRES ltlsynt)

# `ltl` traces a strategy state that has no edge, which only a tool other
# than Spot prints (tests/repl/stubs/odd_ltlsynt).
if(NOT WIN32)
	add_raw_repl_test(ltl_pipeline-ltl_traces_an_edgeless_strategy_state
		"TAU_STUB_LTLSYNT=edgeless TAU_SPOT_BIN=${CMAKE_CURRENT_SOURCE_DIR}/../stubs/odd_ltlsynt PATH=${TAU_STORE_SPOT_PATH}$PATH TAU_TEST_DATA_GAME_MAX_NODES=1 ${TAU_RUN} -e \"ltl F(o1[t]:bv[1] = 1)\""
		"Strategy: 1 state\\(s\\), initial state 0\n[^\n]*\n  state 0:\n    \\(no outgoing edges\\)"
		FAIL_REGEX "Aborted|core dumped" REQUIRES ltlsynt)
	# a strategy the run shows to violate the spec makes the answer an
	# internal error, Tau contradicting itself (no UNKNOWN), and the report
	# closes its self-check scope before it leaves; an input
	# the strategy never reads is drawn, so a clause over it is checked too.
	# The violated clause is named as the decision decides it, normalized.
	# Its two atoms share the stream o1, so the abstraction is not exact
	# and the run plays the (lying) data game, not an ltlsynt strategy.
	add_raw_repl_test(ltl_pipeline-self_check_catches_a_lying_game
		"TAU_STUB_LTLSYNT=lying TAU_SPOT_BIN=${CMAKE_CURRENT_SOURCE_DIR}/../stubs/odd_ltlsynt PATH=${TAU_STORE_SPOT_PATH}$PATH ${TAU_RUN} -e \"realizable (G((o1[t]:bv[2] & {1}:bv[2]) = {1}:bv[2])) && (F((o1[t]:bv[2] & {2}:bv[2]) = {2}:bv[2]))\""
		"Tau contradicts itself: [^\n]*violates the specification when run"
		ENV TAU_LTL_SELF_CHECK_STEPS=64
		FAIL_REGEX "Assertion|Aborted|core dumped|%[0-9]+[^\n]*: T" REQUIRES ltlsynt bv)
	add_raw_repl_test(ltl_pipeline-self_check_draws_unread_inputs
		"TAU_STUB_LTLSYNT=lying_input TAU_SPOT_BIN=${CMAKE_CURRENT_SOURCE_DIR}/../stubs/odd_ltlsynt PATH=${TAU_STORE_SPOT_PATH}$PATH ${TAU_RUN} -e \"set ltl-propositions atoms. realizable (G(i1[t]:bv[1] = 1 -> (o1[t]:bv[2] & {1}:bv[2]) = {1}:bv[2])) && F((o1[t]:bv[2] & {2}:bv[2]) = {2}:bv[2])\""
		"violates always \\(i1\\[t\\]:bv\\[1\\](' != 0| = 0) \\|\\| "
		ENV TAU_LTL_SELF_CHECK_STEPS=64
		FAIL_REGEX "Assertion|Aborted|core dumped|%[0-9]+[^\n]*: T" REQUIRES ltlsynt bv)
	# the self-check is part of the command: a run whose interpreter takes
	# long to build stops at the time limit of the command, which answers
	# that limit, not the verdict found before the check. A build fast
	# enough to finish the check within the limit (Release) answers the
	# verdict, which is T; F or UNKNOWN is wrong either way.
	add_raw_repl_test(ltl_pipeline-self_check_is_bounded_by_the_time_limit
		"${TAU_RUN} --time-limit 1 -e \"realizable (always (o4[t+3]:sbf = o4[t+2] && o4[t+2] = o4[t+1] && o4[t+1] = o4[t])) && o1[0]:sbf = 1 && o1[2]:sbf = 0 && (always (o4[t+2] o1[t+3]' = 0 && o4[t+2]' o1[t+3] = 0 && o2[t+3]:sbf = o2[t+1]:sbf)) && (sometimes o3[t]:sbf = 1)\""
		"time limit reached|%[0-9]+: T"
		FAIL_REGEX "Assertion|Aborted|core dumped|%[0-9]+: F|UNKNOWN|nternal"
		TIMEOUT 60 REQUIRES ltlsynt)
endif()
