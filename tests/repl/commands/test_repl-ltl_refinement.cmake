#
# The routes the LTL pipeline takes when the data game over codes does not
# decide a specification: the refinement loop that checks the abstraction's
# strategy against the data, the abstraction solved again with
# observations, the `ltl` trace of an ABA-infeasible edge, the time
# constraints of the skeleton, the CTL* reduction of A and E under each
# connective and the tableau of an E asked at several steps, the answers
# of an ltlfilt that prints what Spot never does, the conjunctions
# ltl-compositional leaves undecided, and the strategy exports and the
# Algorithm D fallback when ltlsynt or autfilt answer what Spot never does.
#

include(add_repl_test)
include(tau_repl_pack)

# A node table of one node (TAU_TEST_DATA_GAME_MAX_NODES, a hook of the
# tests) leaves the data game over codes undecided, so
# the abstraction's strategy is refined. o1 would have to repeat every six
# steps and flip every two; the data game over formulas decides what the
# refinement leaves open.
set(_chain "(always o2[t]:bv[1] = o1[t-2]:bv[1] && o3[t]:bv[1] = o2[t-2]:bv[1] && !(o1[t]:bv[1] = o3[t]:bv[1]) && o3[t-2]:bv[1] = o1[t]:bv[1]) && (sometimes o1[t-1]:bv[1] = 1)")
# ltl-refinement-rounds and ltl-window-max-paths are retired: with 1 each, which
# used to answer "UNKNOWN (ABA refinement bound reached ...)" and "UNKNOWN
# (window oracle path cap)" before the data game decided, the refinement runs
# on, and the answer is the same verdict with no bound named.
add_repl_test(ltl_refinement-round_option_has_no_effect
	"set ltl-refinement-rounds 1. realizable ${_chain}"
	"\\[ltl_aba\\] UNREALIZABLE \\(data game\\)\n.*%[0-9]+: F[\r\n]"
	FAIL_REGEX "UNKNOWN|%[0-9]+: T"
	REQUIRES ltlsynt
	ENV TAU_TEST_DATA_GAME_MAX_NODES=1)
add_repl_test(ltl_refinement-window_path_option_has_no_effect
	"set ltl-window-max-paths 1. realizable ${_chain}"
	"\\[ltl_aba\\] UNREALIZABLE \\(data game\\)\n.*%[0-9]+: F[\r\n]"
	FAIL_REGEX "UNKNOWN|%[0-9]+: T"
	REQUIRES ltlsynt
	ENV TAU_TEST_DATA_GAME_MAX_NODES=1)
# The products game of "smaller tables never change the verdict"
# (tests/unit/test_ltl_aba.cpp) in a table of 2^11 nodes: the abstraction's
# strategy cannot be checked against the data, and the data game over
# formulas decides the game realizable. The UNKNOWN line that closed the
# abstraction's attempt is no answer beside that verdict, so it is not
# printed with it.
add_repl_test(ltl_refinement-data_game_verdict_prints_no_unknown_of_the_attempt
	"realizable (G (({1}:bv[8] <= (o86[t-2]:bv[8] * o86[t-1]:bv[8])) && (({3}:bv[8] + o87[t-1]:bv[8]) != ({0}:bv[8] * i86[t-2]:bv[8])))) && (F (((o86[t-2]:bv[8] - i86[t-2]:bv[8]) = i86[t]:bv[8]) || ((o87[t-1]:bv[8] - o87[t]:bv[8]) <= i86[t]:bv[8])))"
	"\\[ltl_aba\\] REALIZABLE \\(data game\\).*%[0-9]+: T"
	NO_TRACE FAIL_REGEX "UNKNOWN:|could not be decided|Error"
	REQUIRES ltlsynt
	ENV TAU_TEST_DATA_GAME_MAX_NODES=2048)
# The data fixpoints have no round cap: the strategy is checked against the
# data and the data game over formulas decides the chain, with no UNKNOWN
# on the way.
add_repl_test(ltl_refinement-data_fixpoints_decide_the_chain
	"realizable ${_chain}"
	"\\[ltl_aba\\] UNREALIZABLE \\(data game\\)\n.*%1: F[\r\n]"
	FAIL_REGEX "UNKNOWN|%1: T|${TAU_REPL_DEFAULT_FAIL_REGEX}"
	REQUIRES ltlsynt
	ENV TAU_TEST_DATA_GAME_MAX_NODES=1)
# the strategy of the default abstraction loses against the data and no path
# can be blocked; the abstraction with observations has one that wins
add_repl_test(ltl_refinement-observed_abstraction_after_a_lost_strategy
	"realizable (always o2[0]:bv[1] = 1 && o2[t]:bv[1] = o1[t-1]:bv[1]) && (sometimes i1[t-1]:bv[1] = o1[t-1]:bv[1])"
	"the strategy loses against the data and no blocking clause was found; solving again with observations.*\\[ltl_aba\\] REALIZABLE.*: T"
	FAIL_REGEX "UNKNOWN"
	REQUIRES ltlsynt
	ENV TAU_TEST_DATA_GAME_MAX_NODES=1)
# o1 never changes: once it is chosen, the environment keeps i1 at one
# nonzero value that o1 does not split, so the sometimes never holds. The
# abstraction's strategy loses against the data and its refinement gives no
# verdict; the data game on formulas then shows that the environment wins.
# `run` answers as `realizable` does: the failed refinement is no answer
# beside that.
set(_unsplit "G(o1[t]:sbf = o1[t-1]:sbf) && G F(i1[t]:sbf != i1[t-1] || i1[t] = 0 || ((i1[t] & o1[t]) != 0 && (i1[t] & o1[t]') != 0))")
add_repl_test(ltl_refinement-run_lost_strategy_unrealizable_by_data_game
	"realizable ${_unsplit}"
	"\\[ltl_aba\\] UNREALIZABLE \\(data game\\).*%1: F"
	REQUIRES ltlsynt)
add_repl_test(ltl_refinement-run_lost_strategy_is_unrealizable
	"run ${_unsplit}"
	"Tau specification is not executable: it is unrealizable"
	FAIL_REGEX "UNKNOWN|no strategy was synthesised"
	REQUIRES ltlsynt)

# The k-ary consistency walk is not capped (max-consistency-subsets, set to 1
# here, is retired): the skeleton forbids o1 != o2, o2 != o3 and o1 != o3 at
# once, so ltlsynt finds no strategy in its first round, where the capped walk
# let it take an edge the oracle refused.
add_repl_test(ltl_refinement-ltl_forbids_the_triple_in_the_first_round
	"set max-consistency-subsets 1. ltl (G(F(o1[t]:bv[1] != o2[t]:bv[1]))) && (G(o1[t]:bv[1] = o2[t]:bv[1] || (o2[t]:bv[1] != o3[t]:bv[1] && o1[t]:bv[1] != o3[t]:bv[1])))"
	"First round: ltlsynt found no strategy.*UNREALIZABLE"
	FAIL_REGEX "INFEASIBLE|UNKNOWN" REQUIRES ltlsynt
	ENV TAU_TEST_DATA_GAME_MAX_NODES=1)
# without the data game `ltl` shows the safety formula `run` executes, in
# either spelling of o1 = 1
add_repl_test(ltl_refinement-ltl_prints_the_safety_formula
	"ltl F(o1[t]:bv[1] = 1)"
	"Safety formula: always (o1\\[t\\]:bv\\[1\\]' = 0|o1\\[t\\]:bv\\[1\\] = 1)[\r\n].*REALIZABLE"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNREALIZABLE|UNKNOWN"
	REQUIRES ltlsynt
	ENV TAU_TEST_DATA_GAME_MAX_NODES=1)

# A time constraint reads the step: `[t = 2]` is the step 2 alone, and a
# number on the left reads the comparison the other way round.
add_repl_test(ltl_refinement-time_constraint_equal_step_sat
	"realizable (G(o1[t]:bv[1] = 0 || [t = 2])) && (F(o1[t]:bv[1] = 1))"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_refinement-time_constraint_other_step_unsat
	"realizable (G(o1[t]:bv[1] = 0 || [t = 2])) && (F(o1[t]:bv[1] = 1 && [t != 2]))"
	": F" REQUIRES ltlsynt)
add_repl_test(ltl_refinement-time_constraint_number_left_before_sat
	"realizable (G(o1[t]:bv[1] = 0 || [3 > t])) && (F(o1[t]:bv[1] = 1 && [2 <= t]))"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_refinement-time_constraint_number_left_after_unsat
	"realizable (G(o1[t]:bv[1] = 0 || [3 < t])) && (F(o1[t]:bv[1] = 1 && [2 >= t]))"
	": F" REQUIRES ltlsynt)

# a fixed-step atom under an eventually reads one value of the trace
add_repl_test(ltl_refinement-positional_atom_under_eventually
	"realizable (G(o1[0]:bv[1] = 1 || (F(o1[1]:bv[1] = 1)))) && (F(o2[t]:bv[1] = 1))"
	": T" REQUIRES ltlsynt)

# E under each connective of the reduction. Without inputs the tree is one
# path, so E reads as the formula itself.
add_repl_test(ltl_refinement-ctl_star_e_under_or_sat
	"fragment ctl_star. realizable (E (F o1[t]:bv[1] = 1)) || (G o2[t]:bv[1] = 1)"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_refinement-ctl_star_e_under_or_unsat
	"fragment ctl_star. realizable (G(o1[t]:bv[1] = 0)) && ((E (F o1[t]:bv[1] = 1)) || (G o2[t]:bv[1] = 1)) && (F o2[t]:bv[1] = 0)"
	": F" REQUIRES ltlsynt)
add_repl_test(ltl_refinement-ctl_star_e_under_eventually_sat
	"fragment ctl_star. realizable F(E (G o1[t]:bv[1] = 1))"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_refinement-ctl_star_e_left_of_until_sat
	"fragment ctl_star. realizable (E (F o1[t]:bv[1] = 1)) U (o2[t]:bv[1] = 1)"
	": T" REQUIRES ltlsynt)
# the environment keeps i1 at 0
add_repl_test(ltl_refinement-ctl_star_e_left_of_until_input_unsat
	"fragment ctl_star. realizable (E (F o1[t]:bv[1] = 1)) U (i1[t]:bv[1] = 1)"
	": F" REQUIRES ltlsynt)
add_repl_test(ltl_refinement-ctl_star_e_right_of_release_sat
	"fragment ctl_star. realizable (o2[t]:bv[1] = 1) R (E (F o1[t]:bv[1] = 1))"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_refinement-ctl_star_e_left_of_weak_until_sat
	"fragment ctl_star. realizable (E (F o1[t]:bv[1] = 1)) W (o2[t]:bv[1] = 1)"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_refinement-ctl_star_e_left_of_since_sat
	"fragment ctl_star. realizable G((E (F o1[t]:bv[1] = 1)) S (o2[t]:bv[1] = 1))"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_refinement-ctl_star_e_left_of_trigger_sat
	"fragment ctl_star. realizable G((E (F o1[t]:bv[1] = 1)) T (o2[t]:bv[1] = 1))"
	": T" REQUIRES ltlsynt)

# With an input the witness path of E is pinned by directions one step
# later; the input of the step E is asked at is already the environment's.
add_repl_test(ltl_refinement-ctl_star_e_until_input_sat
	"fragment ctl_star. realizable E((o1[t]:bv[1] = 1) U (i1[t]:bv[1] = 1))"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_refinement-ctl_star_e_until_input_unsat
	"fragment ctl_star. realizable (G(o1[t]:bv[1] = 0)) && (E((o1[t]:bv[1] = 1) U (i1[t]:bv[1] = 1)))"
	": F" REQUIRES ltlsynt)
add_repl_test(ltl_refinement-ctl_star_e_release_input_sat
	"fragment ctl_star. realizable E((i1[t]:bv[1] = 1) R (o1[t]:bv[1] = 1))"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_refinement-ctl_star_e_release_input_unsat
	"fragment ctl_star. realizable (G(o1[t]:bv[1] = 0)) && (E((i1[t]:bv[1] = 1) R (o1[t]:bv[1] = 1)))"
	": F" REQUIRES ltlsynt)

# An E asked at every step whose shared directions lose is decided again
# through the tableau of its path formula: two eventualities take turns, and
# a release unfolds into both of its sides.
add_repl_test(ltl_refinement-ctl_star_tableau_two_eventualities_unsat
	"fragment ctl_star. realizable (G(E((F(i1[t]:bv[1] = 1)) && (F(o1[t]:bv[1] = 1))))) && (G(o1[t]:bv[1] = 0))"
	": F" REQUIRES ltlsynt)
add_repl_test(ltl_refinement-ctl_star_tableau_release_unsat
	"fragment ctl_star. realizable (G(E((i1[t]:bv[1] = 1) R (o1[t]:bv[1] = 1)))) && (G(o1[t]:bv[1] = 0))"
	": F" REQUIRES ltlsynt)
# past the state cap the directions stay shared, and their loss is no proof
add_repl_test(ltl_refinement-ctl_star_tableau_state_cap_is_unknown
	"fragment ctl_star. set ltl-ctl-star-tableau-max-states 1. realizable (G(E((F(i1[t]:bv[1] = 1)) && (F(o1[t]:bv[1] = 1))))) && (G(o1[t]:bv[1] = 0))"
	"no tableau within --ltl-ctl-star-tableau-max-states.*UNKNOWN: the CTL\\* reduction is unrealizable, but an E witness is encoded more strictly than E"
	FAIL_REGEX "%[0-9]+: [TF]" REQUIRES ltlsynt)
add_repl_test(ltl_refinement-ltl_ctl_star_tableau_state_cap_is_unknown
	"fragment ctl_star. set ltl-ctl-star-tableau-max-states 3. ltl (G(E((F(i1[t]:bv[1] = 1)) && (F(o1[t]:bv[1] = 1))))) && (G(o1[t]:bv[1] = 0))"
	"CTL\\* reduced to LTL: .*UNKNOWN: the CTL\\* reduction is unrealizable, but an E witness"
	NO_FAIL_REGEX REQUIRES ltlsynt)
# `ltl` explains the reduction it decides: the tableau one, once the shared
# directions of an E asked at every step lose
add_repl_test(ltl_refinement-ltl_ctl_star_explains_the_tableau_reduction
	"fragment ctl_star. ltl (always oc[t]:bv[2] = oc[t-1]:bv[2] + {1}:bv[2]) && (always E ((oc[t]:bv[2] = {0}:bv[2] -> always (oc[t]:bv[2] = {2}:bv[2] -> i1[t]:bv[1] = 1)) && (oc[t]:bv[2] = {1}:bv[2] -> always (oc[t]:bv[2] = {2}:bv[2] -> i1[t]:bv[1] = 0))))"
	"CTL\\* reduced to LTL: [^\n]*w_0_r0"
	FAIL_REGEX "CTL\\* reduced to LTL: [^\n]*w_0_d_i1|Error" REQUIRES ltlsynt)
# `ltl` refuses an A under an eventually, as `realizable` does
add_repl_test(ltl_refinement-ltl_a_under_eventually_is_unknown
	"fragment ctl_star. ltl F(A(G(o1[t]:bv[1] = 1)))"
	"A under an existential or eventual context.*no sound reduction to LTL"
	NO_FAIL_REGEX REQUIRES ltlsynt)

# An ltlfilt that prints no LTLf translation, and answers each tautology
# question `0 ` with a trailing blank (tests/repl/stubs/odd_ltlfilt).
if(NOT WIN32)
	set(_odd_ltlfilt "TAU_SPOT_BIN=${CMAKE_CURRENT_SOURCE_DIR}/../stubs/odd_ltlfilt PATH=${TAU_STORE_SPOT_PATH}$PATH")
	add_raw_repl_test(ltl_refinement-ltlfilt_without_ltlf_translation_is_unknown
		"${_odd_ltlfilt} ${TAU_RUN} -e \"set ltl-semantics finite. realizable F(o1[t]:bv[1] = 1)\""
		"ltlfilt printed no formula for an LTLf formula"
		FAIL_REGEX "%[0-9]+: [TF]|synthesis backend failed|Aborted|core dumped" REQUIRES ltlsynt)
	# no constant output is proven, so Algorithm B decides
	add_raw_repl_test(ltl_refinement-ltlfilt_without_tautology_leaves_algorithm_b
		"${_odd_ltlfilt} ${TAU_RUN} -e \"realizable F(o1[t]:qlt > {0}:qlt || i1[t]:qlt > {1}:qlt)\" -S trace"
		"REALIZABLE \\(propositional\\).*: T"
		FAIL_REGEX "Error|Aborted|core dumped" REQUIRES ltlsynt)
	# an ltlfilt answering one line for several formulas is an error, not a
	# verdict (tests/repl/stubs/short_ltlfilt)
	add_raw_repl_test(ltl_refinement-ltlfilt_line_count_mismatch_is_an_error
		"TAU_SPOT_BIN=${CMAKE_CURRENT_SOURCE_DIR}/../stubs/short_ltlfilt PATH=${TAU_STORE_SPOT_PATH}$PATH ${TAU_RUN} -e \"realizable F(o1[t]:qlt > {0}:qlt || i1[t]:qlt > {1}:qlt)\""
		"ltlfilt printed a line count other than the number of formulas"
		FAIL_REGEX "Aborted|core dumped|Assertion" REQUIRES ltlsynt)
endif()

# A formula with no data atom drives the step guards of its time
# constraints, as the data path does.
add_repl_test(ltl_refinement-atomless_time_constraint_realizable
	"realizable F([t > 3])" ": T" REQUIRES ltlsynt)
add_repl_test(ltl_refinement-atomless_time_constraints_unrealizable
	"realizable (G(F([t > 3]))) && (F(G([t < 2])))" ": F" REQUIRES ltlsynt)
add_repl_test(ltl_refinement-atomless_time_constraints_sat
	"sat (F([t > 3])) && (G(F([t > 1])))" ": T" REQUIRES ltlsynt)

# A conjunct with a fixed-step atom and a temporal operator holding no atom:
# the atom is latched, the operator stays in the skeleton.
add_repl_test(ltl_refinement-positional_conjunct_with_atomless_eventually
	"realizable (G(o1[0]:bv[1] = 1 || (F([t > 3])))) && (G(o2[t]:bv[1] = 1))"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_refinement-positional_conjunct_with_eventually_needs_the_atom
	"realizable (G(o1[0]:bv[1] = 1 || (F([t > 3] && o2[t]:bv[1] = 0)))) && (G(o2[t]:bv[1] = 1)) && (G(o1[t]:bv[1] = 0))"
	": F" REQUIRES ltlsynt)

# ltl-compositional with an undecided part: with a realizable other part
# the conjunction is tried as one game, which leaves it undecided too; an
# unrealizable other part decides it.
add_repl_test(ltl_refinement-compositional_undecided_part_is_unknown
	"set ltl-compositional on. realizable (G(all x (F(o1[t]:bv[1] = x)))) && (G(F(o2[t]:bv[1] = 1)))"
	"ltl_compositional_parts:[^\n]*[^0-9]2[^0-9].*could not be decided|could not be decided.*ltl_compositional_parts:[^\n]*[^0-9]2[^0-9]"
	FAIL_REGEX "%[0-9]+: [TF]" REQUIRES ltlsynt)
add_repl_test(ltl_refinement-compositional_unrealizable_part_after_undecided_one
	"set ltl-compositional on. realizable (G(all x (F(o6[t]:bv[1] = x)))) && (o5[t]:bv[1] = 1 U i5[t]:bv[1] = 1)"
	"could not be decided.*: F|: F.*could not be decided"
	FAIL_REGEX "%[0-9]+: T|Error"
	REQUIRES ltlsynt)

# The skeleton forbids the triple whatever max-consistency-subsets holds (it
# is retired; with 1 the abstraction's strategy used to take an edge the
# oracle refuses): the spec is unrealizable and `run` refuses it.
add_multiline_repl_test(ltl_refinement-run_refuses_a_strategy_refined_away
	"not executable: it is unrealizable"
	"set max-consistency-subsets 1"
	"run 2 steps (G(F(o1[t]:bv[1] != o2[t]:bv[1]))) && (G(o1[t]:bv[1] = o2[t]:bv[1] || (o2[t]:bv[1] != o3[t]:bv[1] && o1[t]:bv[1] != o3[t]:bv[1])))."
	FAIL_REGEX "o1\\[0\\] :=" REQUIRES ltlsynt
	ENV TAU_TEST_DATA_GAME_MAX_NODES=1)

# `ltl` of an invariant whose bitvector question passes its time budget
# gives no verdict, and says that the budget is why, with no UNKNOWN.
add_repl_test(ltl_refinement-ltl_invariant_reports_bv_time_limit
	"ltl always ((o2[t]:bv[16] * o2[t]:bv[16]) <= i1[t-1]:bv[16] && (i1[t]:bv[16] * o2[t]:bv[16]) < (i1[t-1]:bv[16] + o2[t-1]:bv[16]))"
	"Formula has no LTL operators \\(treated as G\\(phi\\)\\).*bitvector time limit reached|bitvector time limit reached.*Formula has no LTL operators \\(treated as G\\(phi\\)\\)"
	FLAGS --bv-solve-timeout 3 FAIL_REGEX "\nREALIZABLE|\nUNREALIZABLE|%[0-9]+: [TF]|synthesis backend failed|UNKNOWN" TIMEOUT 120)

# ltlsynt refusing the strategy Algorithm D asks for, after its game was won,
# leaves the qlt spec to Algorithm A (tests/repl/stubs/odd_ltlsynt)
if(NOT WIN32)
	add_raw_repl_test(ltl_refinement-algorithm_d_strategy_refused_falls_to_algorithm_a
		"TAU_STUB_LTLSYNT=d_unrealizable TAU_SPOT_BIN=${CMAKE_CURRENT_SOURCE_DIR}/../stubs/odd_ltlsynt PATH=${TAU_STORE_SPOT_PATH}$PATH ${TAU_RUN} -e \"set ltl-alg D. realizable F(o1[t]:qlt > {0}:qlt)\""
		"\\[ltl_aba\\] REALIZABLE\n.*: T"
		FAIL_REGEX "Error|UNREALIZABLE|Aborted|core dumped" REQUIRES ltlsynt qlt)
endif()

# A join of qlt streams is a type error: qlt is no Boolean algebra. The old
# reading (a join below or above a point is the conjunction of the
# comparisons with its parts) is written as that conjunction.
add_repl_test(ltl_refinement-qlt_join_side_is_refused
	"realizable F(o1[t]:qlt < (o2[t]:qlt | o3[t]:qlt))"
	"The type :qlt is not a Boolean algebra" FAIL_REGEX "%[0-9]+:" NO_TRACE REQUIRES qlt)
add_repl_test(ltl_refinement-qlt_two_bounds_is_realizable
	"realizable F(o1[t]:qlt < o2[t]:qlt && o1[t]:qlt < o3[t]:qlt)"
	": T" FAIL_REGEX "UNKNOWN" REQUIRES ltlsynt qlt)
add_repl_test(ltl_refinement-qlt_two_lower_bounds_lteq_is_realizable
	"realizable F(o1[t]:qlt <= o2[t]:qlt && o1[t]:qlt <= o3[t]:qlt)"
	": T" FAIL_REGEX "UNKNOWN" REQUIRES ltlsynt qlt)
add_repl_test(ltl_refinement-qlt_below_itself_is_unrealizable
	"realizable F(o1[t]:qlt < o3[t]:qlt && o2[t]:qlt < o3[t]:qlt && o3[t]:qlt < o1[t]:qlt)"
	": F" FAIL_REGEX "UNKNOWN" REQUIRES ltlsynt qlt)
add_repl_test(ltl_refinement-qlt_two_bounds_sat
	"sat ex x ex y ex z (x:qlt < y:qlt && x < z:qlt)"
	": T" FAIL_REGEX "UNKNOWN" REQUIRES qlt)

# `ltl-export-strategy dot` with an autfilt that fails prints the HOA text
# instead (tests/repl/stubs/odd_ltlsynt), and a strategy file that cannot
# be written, or not flushed, is a warning that keeps the verdict.
if(NOT WIN32)
	add_raw_repl_test(ltl_refinement-export_strategy_dot_without_autfilt
		"TAU_STUB_LTLSYNT=autfilt_fails TAU_SPOT_BIN=${CMAKE_CURRENT_SOURCE_DIR}/../stubs/odd_ltlsynt PATH=${TAU_STORE_SPOT_PATH}$PATH ${TAU_RUN} -e \"set ltl-export-strategy dot. realizable G(F(o1[t]:bv[1] = i1[t]:bv[1]))\" 2>&1"
		"=== STRATEGY HOA \\(dot unavailable\\) ===\nHOA: v1.*: T|: T.*=== STRATEGY HOA \\(dot unavailable\\) ===\nHOA: v1"
		FAIL_REGEX "STRATEGY DOT|Error|Aborted|core dumped" REQUIRES ltlsynt)
	add_repl_test(ltl_refinement-export_strategy_file_flush_failure
		"set ltl-export-strategy-file \\\"/dev/full\\\". realizable G(F(o1[t]:bv[1] = i1[t]:bv[1]))"
		"failed to write the strategy export file \\(path=/dev/full\\).*: T|: T.*failed to write the strategy export file \\(path=/dev/full\\)"
		NO_TRACE REQUIRES ltlsynt)
endif()
add_repl_test(ltl_refinement-export_strategy_file_unwritable
	"set ltl-export-strategy-file \\\"/nonexistent-dir/s.hoa\\\". realizable G(F(o1[t]:bv[1] = i1[t]:bv[1]))"
	"failed to write the strategy export file.*: T|: T.*failed to write the strategy export file"
	NO_TRACE REQUIRES ltlsynt)

# `ltl` traces a strategy state that has no edge, which only a tool other
# than Spot prints (tests/repl/stubs/odd_ltlsynt).
if(NOT WIN32)
	add_raw_repl_test(ltl_refinement-ltl_traces_an_edgeless_strategy_state
		"TAU_STUB_LTLSYNT=edgeless TAU_SPOT_BIN=${CMAKE_CURRENT_SOURCE_DIR}/../stubs/odd_ltlsynt PATH=${TAU_STORE_SPOT_PATH}$PATH TAU_TEST_DATA_GAME_MAX_NODES=1 ${TAU_RUN} -e \"ltl F(o1[t]:bv[1] = 1)\""
		"Strategy: 1 state\\(s\\), initial state 0\n[^\n]*\n  state 0:\n    \\(no outgoing edges\\)"
		FAIL_REGEX "Aborted|core dumped" REQUIRES ltlsynt)
	# a strategy the run shows to violate the spec makes the answer an
	# internal error, Tau contradicting itself (no UNKNOWN), and the report
	# closes its self-check scope before it leaves; an input
	# the strategy never reads is drawn, so a clause over it is checked too.
	# The violated clause is named as the decision decides it, normalized
	add_raw_repl_test(ltl_refinement-self_check_catches_a_lying_game
		"TAU_STUB_LTLSYNT=lying TAU_SPOT_BIN=${CMAKE_CURRENT_SOURCE_DIR}/../stubs/odd_ltlsynt PATH=${TAU_STORE_SPOT_PATH}$PATH ${TAU_RUN} -e \"realizable (G(o1[t]:bv[1] = 1)) && (F(o2[t]:bv[1] = 1))\""
		"Tau contradicts itself: [^\n]*violates the specification when run"
		FAIL_REGEX "Assertion|Aborted|core dumped|%[0-9]+[^\n]*: T" REQUIRES ltlsynt bv)
	add_raw_repl_test(ltl_refinement-self_check_draws_unread_inputs
		"TAU_STUB_LTLSYNT=lying_input TAU_SPOT_BIN=${CMAKE_CURRENT_SOURCE_DIR}/../stubs/odd_ltlsynt PATH=${TAU_STORE_SPOT_PATH}$PATH ${TAU_RUN} -e \"realizable (G(i1[t]:bv[1] = 1 -> o1[t]:bv[1] = 1)) && F(o2[t]:bv[1] = 1)\""
		"violates always \\(i1\\[t\\]:bv\\[1\\]' != 0 \\|\\| o1"
		FAIL_REGEX "Assertion|Aborted|core dumped|%[0-9]+[^\n]*: T" REQUIRES ltlsynt bv)
	# the self-check is part of the command: a run whose interpreter takes
	# long to build stops at the time limit of the command, which answers
	# that limit, not the verdict found before the check
	add_raw_repl_test(ltl_refinement-self_check_is_bounded_by_the_time_limit
		"${TAU_RUN} --time-limit 3 -e \"realizable (always (o4[t]:sbf = o4[t-1] && o4[t-1] = o4[t-2] && o4[t-2] = o4[t-3])) && o1[0]:sbf = 1 && o1[2]:sbf = 0 && (always (o4[t-1] o1[t]' = 0 && o4[t-1]' o1[t] = 0 && o2[t]:sbf = o2[t-2]:sbf)) && (sometimes o3[t]:sbf = 1)\""
		"time limit reached"
		FAIL_REGEX "Assertion|Aborted|core dumped|%[0-9]+: [TF]|UNKNOWN|nternal"
		TIMEOUT 60 REQUIRES ltlsynt)
endif()
