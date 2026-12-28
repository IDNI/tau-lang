#
# A sometimes clause whose body reads an input at its own step and k >= 2
# steps back. Its flag must drop at the step the body is asked at: a drop
# k-1 steps earlier is an output chosen before that step's input, so
# `sat sometimes i1[t] <= i1[t-2]` answered F although every input sequence
# of bv[1] reaches a step where it holds (i1[0] < i1[2] < i1[4] is
# impossible), and `realizable`, which takes an unsat as unrealizable,
# answered F for `!G(i1[t] > i1[t-2])` too.
#
# Every statement starts at step 0 (test_repl-start_at_zero), so each case
# is written reading ahead: x[t+k] ... x[t] for x[t] ... x[t-k]. The forward
# shift delays the statement by k, so the engine decides the same statement
# reading k steps back from step k on, as these cases first asked. A body
# that reads one stream k steps back only keeps that lookback with the
# literal o1[t+k] = o1[t+k], which the shift turns into o1[t] = o1[t].
#

# Crashes, assertions and UNKNOWN fail a case besides the default words.
set(_sat_lookback_fail
	"${TAU_REPL_DEFAULT_FAIL_REGEX}|ssertion|terminate called|Segmentation|Aborted|UNKNOWN")

function(add_sat_lookback_test name cmd verdict)
	add_repl_test(sat_lookback_inputs-${name} "${cmd}" "%1: ${verdict}[\r\n]"
		NO_TRACE FAIL_REGEX "${_sat_lookback_fail}" ${ARGN})
endfunction()

# Devel answered F to each of these.
add_sat_lookback_test(F_bv1_le_two "sat F(i1[t+2]:bv[1] <= i1[t])" T)
add_sat_lookback_test(sometimes_bv1_le_two
	"sat sometimes i1[t+2]:bv[1] <= i1[t]" T)
add_sat_lookback_test(not_G_bv1_gt_two "sat !G(i1[t+2]:bv[1] > i1[t])" T)
add_sat_lookback_test(not_G_bv1_gt_two_realizable
	"realizable !G(i1[t+2]:bv[1] > i1[t])" T REQUIRES ltlsynt)
add_sat_lookback_test(F_bv1_eq_or_lt_two
	"sat F((i1[t+2]:bv[1] = i1[t]) || (i1[t+2]:bv[1] < i1[t]))" T)
add_sat_lookback_test(F_bv4_le_two "sat F(i1[t+2]:bv[4] <= i1[t])" T)
add_sat_lookback_test(sometimes_bv1_le_three
	"sat sometimes i1[t+3]:bv[1] <= i1[t]" T)
add_sat_lookback_test(sometimes_bv1_le_three_with_sometimes
	"sat (sometimes i1[t+3]:bv[1] <= i1[t]) && (sometimes o1[t]:bv[1] = 1)" T)
# beside an always part with a lookback of its own, guarded at step 0 so
# that the answer is the same whether a clause starts at step 0 or at its
# lookback
add_sat_lookback_test(sometimes_bv1_le_two_with_always
	"sat (always ([t = 0] || o1[t]:bv[1] = o1[t-1]:bv[1])) && (sometimes i1[t+2]:bv[1] <= i1[t])"
	T)
# beside a second sometimes clause of another lookback
add_sat_lookback_test(sometimes_bv1_le_two_with_sometimes
	"sat (sometimes i1[t+2]:bv[1] <= i1[t]) && (sometimes o1[t]:bv[1] = 1)" T)
# The review command of finding c07-02: lookback 2 comes from an output
# only, while the input is read at the step itself and one step back.
add_sat_lookback_test(review_c07_02_output_pinned
	"sat sometimes ((i1[t+1] != 0 || i1[t+2] = 0) && o1[t] = 0)" T)
add_sat_lookback_test(review_c07_02_output_tautology
	"sat sometimes ((i1[t+1] != 0 || i1[t+2] = 0) && o1[t] = o1[t])" T)

# Controls, right on devel already.
add_sat_lookback_test(control_review_c07_02_base
	"sat sometimes (i1[t] != 0 || i1[t+1] = 0)" T)
add_sat_lookback_test(control_F_bv1_le_one "sat F(i1[t+1]:bv[1] <= i1[t])" T)
add_sat_lookback_test(control_F_output_le_two
	"sat F(o1[t+2]:bv[1] <= o1[t])" T)
add_sat_lookback_test(control_G_bv1_gt_two "sat G(i1[t+2]:bv[1] > i1[t])" F)
# a constant input never grows
add_sat_lookback_test(control_sometimes_bv1_gt_two
	"sat sometimes i1[t+2]:bv[1] > i1[t]" F)
add_sat_lookback_test(control_sometimes_bv1_rise_two
	"sat sometimes (i1[t+2]:bv[1] = 1 && i1[t]:bv[1] = 0)" F)
# the output two steps back cannot predict the input: the later drop of the
# flag gives no output a look at a later input
add_sat_lookback_test(control_output_predicts_input
	"sat sometimes o1[t]:bv[1] = i1[t+2]:bv[1]" F)
add_sat_lookback_test(control_output_copies_old_input
	"sat sometimes o1[t+2]:bv[1] = i1[t]:bv[1]" T)
# Lookback 3: the flag search asks each flag at the step that decides its
# drop; asked one step too early, these gave up (no verdict) instead of F.
add_sat_lookback_test(control_sometimes_bv1_gt_three
	"sat sometimes i1[t+3]:bv[1] > i1[t]" F)
add_sat_lookback_test(control_output_three_back_predicts_input
	"sat sometimes o1[t]:bv[1] = i1[t+3]:bv[1]" F)
add_sat_lookback_test(control_sbf_le_three
	"sat sometimes i1[t+3]:sbf <= i1[t]" F)
add_sat_lookback_test(control_two_sometimes_three_and_one
	"sat (sometimes i1[t+3]:bv[1] <= i1[t]) && (sometimes i1[t+1]:bv[1] > i1[t])"
	F)
add_sat_lookback_test(control_input_one_never_forced
	"sat sometimes i1[t]:bv[1] = 1" F)

# A sometimes body that reads 800 steps back. Its flag was held up by an atom
# for each of the 800 steps before its first possible drop, and every step
# of the run the decision walks carried all of them: in a Devel build the
# answer took 4 to 8 minutes in CI and over 15 minutes on a desktop (devel:
# 2 to 4 s). In a Release build on a four-core laptop the case below took
# 66 s before the fix and 0.05 s after it. `realizable` of the same formula
# is decided by the data game, which only the time limit of the command
# bounds. The program the self-check of the T would build solves that data
# game. The check does not run, since the formula looks back further than
# the 64 steps of the check, and a warning says so, which the case pins. So
# the answer is quick in a Devel build too, and the TIMEOUT holds there.
add_repl_test(sat_lookback_inputs-output_800_back_is_quick
	"sat F(o1[t]:bv[1] = 1 && o1[t+800]:bv[1] = o1[t+800]:bv[1])"
	"the self-check did not run, so the verdict is not checked: the formula looks 800 steps back, and the check runs 64 steps; set ltl-self-check-steps above 800 to check it\n.*%1: T[\r\n]"
	NO_TRACE ENV TAU_LTL_SELF_CHECK_STEPS=64
	FAIL_REGEX "${_sat_lookback_fail}" TIMEOUT 15)
# A pack without bv skips the case.
if(CMAKE_BUILD_TYPE MATCHES "^(Debug|Devel|Coverage)$"
		AND TEST test_repl-sat_lookback_inputs-output_800_back_is_quick)
	set_tests_properties(test_repl-sat_lookback_inputs-output_800_back_is_quick
		PROPERTIES TIMEOUT 60)
endif()
set(_sat_lookback_quick_fail
	"${TAU_REPL_DEFAULT_FAIL_REGEX}|ssertion|terminate called|Segmentation|Aborted|%1: F")
# Controls: the same at a small lookback (the realizable one is decided by
# the data game, the sat one through the flag), and an output 20 steps back
# that cannot predict the input, which the one atom holding the flag up must
# still refute (held up at no step, or at its first step only, the flag
# drops before the body is asked and the answer is T).
add_repl_test(sat_lookback_inputs-control_realizable_output_3_back
	"realizable F(o1[t]:bv[1] = 1 && o1[t+3]:bv[1] = o1[t+3]:bv[1])" "%1: T[\r\n]"
	NO_TRACE TIMEOUT 30 FAIL_REGEX "${_sat_lookback_quick_fail}"
	REQUIRES ltlsynt bv)
add_sat_lookback_test(control_output_3_back "sat F(o1[t]:bv[1] = 1 && o1[t+3]:bv[1] = o1[t+3]:bv[1])" T)
add_sat_lookback_test(control_output_twenty_back_predicts_input
	"sat sometimes o1[t]:bv[1] = i1[t+20]:bv[1]" F)

# The step guard of a lookback k is driven by one linear nesting of k X's.
# It used to be one X^i chain for each i < k, quadratic in k and read by the
# skeleton and the data game alike. The text itself is pinned by the unit
# test "the step guard of a lookback is driven by one nesting"; the case
# below only keeps a long lookback quick end to end (the time was not
# measured against the parent). The answer is the same at every k (the
# output can hold 1 forever). The controls keep a small lookback, and an
# input that the system cannot make 1.
add_repl_test(sat_lookback_inputs-realizable_output_640_back_is_quick
	"realizable G F (o1[t-640]:bv[1] = 1)" "%1: T[\r\n]"
	NO_TRACE TIMEOUT 45 FAIL_REGEX "${_sat_lookback_quick_fail}"
	REQUIRES ltlsynt bv)
add_repl_test(sat_lookback_inputs-control_realizable_output_3_back_always_eventually
	"realizable G F (o1[t-3]:bv[1] = 1)" "%1: T[\r\n]"
	NO_TRACE TIMEOUT 30 FAIL_REGEX "${_sat_lookback_quick_fail}"
	REQUIRES ltlsynt bv)
add_repl_test(sat_lookback_inputs-control_realizable_input_3_back_not_forced
	"realizable G F (i1[t-3]:bv[1] = 1)" "%1: F[\r\n]"
	NO_TRACE TIMEOUT 30 FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|ssertion|terminate called|Segmentation|Aborted|UNKNOWN|%1: T"
	REQUIRES ltlsynt bv)
# A Devel build is slower, as for the 800-step case above.
if(CMAKE_BUILD_TYPE MATCHES "^(Debug|Devel|Coverage)$"
		AND TEST test_repl-sat_lookback_inputs-realizable_output_640_back_is_quick)
	set_tests_properties(
		test_repl-sat_lookback_inputs-realizable_output_640_back_is_quick
		PROPERTIES TIMEOUT 120)
endif()
