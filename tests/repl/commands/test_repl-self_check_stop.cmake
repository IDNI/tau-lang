#
# The self-check of a realizable verdict (--ltl-self-check-steps) runs the
# synthesized program on generated inputs. A run that stops before the
# horizon is no pass: the program the verdict promises could not be played
# on. Tau then contradicts itself, so the answer is an internal error that
# names the step and the reason and asks for a bug report. There is no
# UNKNOWN: the only limits are the time and memory the user sets. Before,
# the check read the clauses over the steps taken, found none violated, and
# the verdict stayed T while `run` of the same specification stopped.
#
# Each stop case asks the verdict and then runs the specification, and
# accepts the two consistent outcomes: the internal error naming the step,
# then a run that stops ("Step provider found no solution"), or T and a run
# that takes every step. The specifications have goals that read an output two or three steps
# back; on devel their run stops on the Mealy route (a node table of 16
# nodes, TAU_TEST_DATA_GAME_MAX_NODES, a hook of the tests, caps the data
# game, which plays the small ones otherwise), so they take
# the first outcome. A later change that starts every clause at step 0
# fixes that runner fault, and there they take the second. The fail
# pattern rejects the inconsistent pairs: T beside a run that stops (the old
# answer), and the internal error beside a run that takes every step.
#

include(add_repl_test)

set(_self_check_stop_fail "%1: T\n.*found no solution|could not run step [0-9]+: .*o1\\[5\\] := |%1: F|ssert|Segmentation|Aborted")

# Four goals, one reading two steps back; the data game does not decide it,
# so no cap is needed. Before: %1: T, then the run stops at step 1.
add_repl_test(self_check_stop-four_goals_two_back
	"realizable G F(o1[t]:sbf = {a}:sbf && o1[t-2]:sbf = {b}:sbf) && G F(o1[t]:sbf = {c}:sbf) && G F(o1[t]:sbf = {d}:sbf) && G F(o1[t]:sbf = {e}:sbf). run 6 steps G F(o1[t]:sbf = {a}:sbf && o1[t-2]:sbf = {b}:sbf) && G F(o1[t]:sbf = {c}:sbf) && G F(o1[t]:sbf = {d}:sbf) && G F(o1[t]:sbf = {e}:sbf)."
	"Tau contradicts itself: [^\n]*could not run step 1: [^\n]+\n.*found no solution|%1: T\n.*o1\\[5\\] := "
	FAIL_REGEX "${_self_check_stop_fail}"
	REQUIRES ltlsynt)

# The smallest form. Before: %1: T, then the run stops at step 1.
add_repl_test(self_check_stop-two_back
	"realizable G F(o1[t]:sbf = {a}:sbf) && G F(o1[t-2]:sbf = {b}:sbf). run 6 steps G F(o1[t]:sbf = {a}:sbf) && G F(o1[t-2]:sbf = {b}:sbf)."
	"Tau contradicts itself: [^\n]*could not run step 1: [^\n]+\n.*found no solution|%1: T\n.*o1\\[5\\] := "
	ENV TAU_TEST_DATA_GAME_MAX_NODES=16
	FAIL_REGEX "${_self_check_stop_fail}"
	REQUIRES ltlsynt)

# Three steps back: the run stops one step later. Before: %1: T, then the
# run stops at step 2.
add_repl_test(self_check_stop-three_back
	"realizable G F(o1[t]:sbf = {a}:sbf) && G F(o1[t-3]:sbf = {b}:sbf). run 6 steps G F(o1[t]:sbf = {a}:sbf) && G F(o1[t-3]:sbf = {b}:sbf)."
	"Tau contradicts itself: [^\n]*could not run step 2: [^\n]+\n.*found no solution|%1: T\n.*o1\\[5\\] := "
	ENV TAU_TEST_DATA_GAME_MAX_NODES=16
	FAIL_REGEX "${_self_check_stop_fail}"
	REQUIRES ltlsynt)

# The same on bv. Before: %1: T, then the run stops at step 1.
add_repl_test(self_check_stop-two_back_bv
	"realizable G F(o1[t]:bv[2] = {3}:bv[2]) && G F(o1[t-2]:bv[2] = {1}:bv[2]). run 6 steps G F(o1[t]:bv[2] = {3}:bv[2]) && G F(o1[t-2]:bv[2] = {1}:bv[2])."
	"Tau contradicts itself: [^\n]*could not run step 1: [^\n]+\n.*found no solution|%1: T\n.*o1\\[5\\] := "
	ENV TAU_TEST_DATA_GAME_MAX_NODES=16
	FAIL_REGEX "${_self_check_stop_fail}"
	REQUIRES ltlsynt)

# `unrealizable` negates the verdict of `realizable`; the internal error
# stays one. Before: %1: F, then the run stops at step 1.
add_repl_test(self_check_stop-unrealizable_cmd
	"unrealizable G F(o1[t]:sbf = {a}:sbf) && G F(o1[t-2]:sbf = {b}:sbf). run 6 steps G F(o1[t]:sbf = {a}:sbf) && G F(o1[t-2]:sbf = {b}:sbf)."
	"Tau contradicts itself: [^\n]*could not run step 1: [^\n]+\n.*found no solution|%1: F\n.*o1\\[5\\] := "
	ENV TAU_TEST_DATA_GAME_MAX_NODES=16
	FAIL_REGEX "%1: F\n.*found no solution|could not run step [0-9]+: .*o1\\[5\\] := |%1: T|ssert|Segmentation|Aborted"
	REQUIRES ltlsynt)

# A program-set term is decided by `realizable` of its compiled formula, so
# it takes the same check. Before: %1: T, then the run stops at step 1.
add_repl_test(self_check_stop-program_set
	"realizable { G F(o1[t]:sbf = {a}:sbf) && G F(o1[t-2]:sbf = {b}:sbf) }:tau. run 6 steps { G F(o1[t]:sbf = {a}:sbf) && G F(o1[t-2]:sbf = {b}:sbf) }:tau."
	"Tau contradicts itself: [^\n]*could not run step 1: [^\n]+\n.*found no solution|%1: T\n.*o1\\[5\\] := "
	ENV TAU_TEST_DATA_GAME_MAX_NODES=16
	FAIL_REGEX "${_self_check_stop_fail}"
	REQUIRES ltlsynt)

# unrealizable_core asks `realizable` of the whole specification first; the
# internal error is no core and no "realizable". Before: "realizable", then
# the run stops at step 1.
add_repl_test(self_check_stop-unrealizable_core
	"unrealizable_core G F(o1[t]:sbf = {a}:sbf) && G F(o1[t-2]:sbf = {b}:sbf). run 6 steps G F(o1[t]:sbf = {a}:sbf) && G F(o1[t-2]:sbf = {b}:sbf)."
	"Tau contradicts itself: [^\n]*could not run step 1: [^\n]+\n.*found no solution|\nrealizable\n.*o1\\[5\\] := "
	ENV TAU_TEST_DATA_GAME_MAX_NODES=16
	FAIL_REGEX "\nrealizable\n.*found no solution|could not run step [0-9]+: .*o1\\[5\\] := |unrealizable core:|ssert|Segmentation|Aborted"
	REQUIRES ltlsynt)

# Controls, the same before and after. One step back: the run takes every
# step of the check, so the verdict stays T.
add_repl_test(self_check_stop-one_back_stays_realizable
	"realizable G F(o1[t]:sbf = {a}:sbf) && G F(o1[t-1]:sbf = {b}:sbf)"
	"%1: T\n"
	ENV TAU_TEST_DATA_GAME_MAX_NODES=16
	FAIL_REGEX "UNKNOWN|contradicts itself|%1: F|ssert|Segmentation|Aborted"
	REQUIRES ltlsynt)

# An unrealizable specification runs no self-check: F stays F.
add_repl_test(self_check_stop-unrealizable_spec_stays_unrealizable
	"realizable G(o1[t]:bv[1] = i1[t]:bv[1]) && G F(o1[t]:bv[1] != i1[t]:bv[1])"
	"%1: F\n"
	FAIL_REGEX "UNKNOWN|contradicts itself|%1: T|ssert|Segmentation|Aborted"
	REQUIRES ltlsynt)

# With the check off, the verdict is the pipeline's own, the same before and
# after: T.
add_repl_test(self_check_stop-check_off_keeps_the_verdict
	"set ltl-self-check-steps 0. realizable G F(o1[t]:sbf = {a}:sbf) && G F(o1[t-2]:sbf = {b}:sbf)"
	"%1: T\n"
	ENV TAU_TEST_DATA_GAME_MAX_NODES=16
	FAIL_REGEX "UNKNOWN|contradicts itself|%1: F|ssert|Segmentation|Aborted"
	REQUIRES ltlsynt)

# A qlt input holds points: the check feeds it the points 0 and 1, as `run`
# reads a typed 0 or 1, not the empty set and the whole line, which no step
# of the program reads (the first version of this change stopped at step 0
# on them and answered UNKNOWN). T before and after.
add_repl_test(self_check_stop-qlt_input_takes_points
	"realizable G F(o1[t]:qlt = i1[t]:qlt)"
	"%1: T\n"
	FAIL_REGEX "UNKNOWN|contradicts itself|%1: F|ssert|Segmentation|Aborted"
	REQUIRES ltlsynt)

# A witness past the 64-bit rationals: the verdict is right, but the program
# cannot take its first step (`run` says the qlt point solver cannot decide
# it; the check, which plays the data game's strategy, finds no outputs in its
# move), so the answer is the internal error. The case asks the verdict and
# then runs the specification, as the stop cases do: where qlt rationals are
# exact at any size, the run takes every step and the verdict is T.
# Before: %1: T, then the run stops at step 0.
add_repl_test(self_check_stop-witness_past_the_rationals
	"realizable F(o1[t]:qlt > {9223372036854775807}:qlt). run 3 steps F(o1[t]:qlt > {9223372036854775807}:qlt)."
	"Tau contradicts itself: [^\n]*could not run step 0: [^\n]+\n.*found no solution|%1: T\n.*o1\\[2\\] := "
	FAIL_REGEX "%1: T\n.*found no solution|could not run step [0-9]+: .*o1\\[2\\] := |%1: F|ssert|Segmentation|Aborted"
	REQUIRES ltlsynt)

# A program the check cannot build at all: the check cannot start, which
# proves nothing either. `O (G χ)` is `G χ` (the decision rewrites it), so
# o1 = 1 forever meets the formula and T is right; but `run` reads the past
# operator over the future one as written and finds the specification
# unrealizable. The case asks the verdict and then runs the specification,
# and accepts the internal error with a run that is refused, or T with a run
# that takes every step. Before: %1: T, then the run is refused.
add_repl_test(self_check_stop-program_not_made
	"realizable (o1[t]:bv[1] = 1) W (O (G (i1[t]:bv[1] = 1))). run 3 steps (o1[t]:bv[1] = 1) W (O (G (i1[t]:bv[1] = 1)))."
	"Tau contradicts itself: [^\n]*could not be built: [^\n]+\n.*Tau specification is not executable|%1: T\n.*o1\\[2\\] := "
	FAIL_REGEX "%1: T\n.*not executable|could not be built: .*o1\\[2\\] := |%1: F|ssert|Segmentation|Aborted"
	REQUIRES ltlsynt bv)

# A win of the hidden testers (README "Past over future in `run`"): the
# decision hides the tester of `O psi` from the system, and the formula holds
# on every run, so T is right. `run` plays the tester as a system output,
# which may stay at or above `O psi`, read negated here, but has to predict
# i3 at either value, and finds no strategy, so the program of the verdict
# cannot be built: with the default check, the answer is the internal error.
# The fix makes `run` play the hidden-tester strategy, and the answer is T
# again. (`(o1 = 1) W (O (F (i1 = 1)))`, which reads its operator as it is,
# is won by the system's tester, which may stay at or below it, and `run`
# plays it.)
add_repl_test(self_check_stop-hidden_tester_win
	"realizable G(!O((i2[t-1]:bv[1] = 1) && G(i3[t]:bv[1] = 0)) || G(i3[t]:bv[1] = 0))"
	"Tau contradicts itself: [^\n]*could not be built: Tau specification is not executable: no strategy was synthesised"
	NO_TRACE FAIL_REGEX "%1: [TF]|ssert|Segmentation|Aborted"
	REQUIRES ltlsynt bv)

# A program that needs what the user has not set up proves nothing against
# its verdict. The program of an nlang output asks the oracle at step 0, and
# with no API key the oracle gives no answer, for want of that setting. That
# is no contradiction: the verdict stands, and a warning says it is not
# checked and why. Before: the internal error, "could not run step 0".
set(_self_check_no_nlang_key TAU_NLANG_PROVIDER= TAU_NLANG_ENDPOINT=
	TAU_NLANG_MODEL= TAU_NLANG_API_KEY= OPENAI_API_KEY= ANTHROPIC_API_KEY=
	TAU_NLANG_EFFORT=)
set(_self_check_unchecked_nlang "the self-check did not run, so the verdict is not checked: the program of this verdict needs nlang-api-key, which is missing or not set up here; nlang is defunct: do not rely on it, its answers come from an LLM oracle and are not reproducible\n")
add_repl_test(self_check_stop-nlang_without_a_key_sat_stands
	"sat !(T S (o1[t]:nlang != {it rains}:nlang))"
	"${_self_check_unchecked_nlang}.*%1: T\n" NO_TRACE
	ENV ${_self_check_no_nlang_key}
	FAIL_REGEX "contradicts itself|%1: F|ssert|Segmentation|Aborted"
	REQUIRES ltlsynt)
add_repl_test(self_check_stop-nlang_without_a_key_realizable_stands
	"realizable G (F (o1[t]:nlang = {the sun is shining}:nlang))"
	"${_self_check_unchecked_nlang}.*%1: T\n" NO_TRACE
	ENV ${_self_check_no_nlang_key}
	FAIL_REGEX "contradicts itself|%1: F|ssert|Segmentation|Aborted"
	REQUIRES ltlsynt)

# A data game won only on the regions that keep their quantifiers has no
# strategy: such a region gives no moves to play. In a table of 2^11 nodes
# the codes of the products game of ltl_refinement run out, the normalized
# regions leave the game open, and the regions that keep their quantifiers
# decide it. `run` cannot play that verdict, so the check does not run: the
# verdict stands, and the warning says what stopped the strategy. Without
# the cap the game has a strategy, and the check plays it.
set(_self_check_products "realizable (G (({1}:bv[8] <= (o86[t-2]:bv[8] * o86[t-1]:bv[8])) && (({3}:bv[8] + o87[t-1]:bv[8]) != ({0}:bv[8] * i86[t-2]:bv[8])))) && (F (((o86[t-2]:bv[8] - i86[t-2]:bv[8]) = i86[t]:bv[8]) || ((o87[t-1]:bv[8] - o87[t]:bv[8]) <= i86[t]:bv[8])))")
add_repl_test(self_check_stop-won_on_closed_regions_is_not_checked
	"${_self_check_products}"
	"the self-check did not run: the strategy of the data game that decided the verdict could not be built \\(the node table of the codes is full; the game was won on regions that keep their quantifiers, which give no moves to play\\)\n.*%1: T\n"
	NO_TRACE ENV TAU_TEST_DATA_GAME_MAX_NODES=2048
	FAIL_REGEX "contradicts itself|UNKNOWN:|%1: F|ssert|Segmentation|Aborted"
	REQUIRES ltlsynt bv)
add_repl_test(self_check_stop-won_on_codes_is_checked
	"${_self_check_products}"
	"data_games_reused: +1\n.*%1: T\n" NO_TRACE
	FAIL_REGEX "self-check did not run|contradicts itself|UNKNOWN:|%1: F|ssert|Segmentation|Aborted"
	REQUIRES ltlsynt bv)

# A formula that looks back as many steps as the check runs, or more, is not
# checked: the clause that reads that far starts after the last step of the
# check. The program is not built either. The verdict stands, and a warning
# names the lookback, the steps of the check and the option. With steps past
# the lookback the check runs and reads the clause: the count of its reads
# shows it.
set(_self_check_lookback_70 "the self-check did not run, so the verdict is not checked: the formula looks 70 steps back, and the check runs 70 steps; set ltl-self-check-steps above 70 to check it\n")
add_repl_test(self_check_stop-lookback_at_the_steps_is_not_checked
	"sat F(o1[t-70]:bv[1] = 1)"
	"${_self_check_lookback_70}.*%1: T\n" NO_TRACE
	FLAGS --ltl-self-check-steps 70
	FAIL_REGEX "self_check_reads|contradicts itself|%1: F|ssert|Segmentation|Aborted")
add_repl_test(self_check_stop-lookback_at_the_steps_set_is_not_checked
	"set ltl-self-check-steps 70. sat F(o1[t-70]:bv[1] = 1)"
	"${_self_check_lookback_70}.*%1: T\n" NO_TRACE
	FAIL_REGEX "self_check_reads|contradicts itself|%1: F|ssert|Segmentation|Aborted")
add_repl_test(self_check_stop-lookback_below_the_steps_is_checked
	"sat F(o1[t-70]:bv[1] = 1)"
	"self_check_reads: +[1-9].*%1: T\n" NO_TRACE
	FLAGS --ltl-self-check-steps 80
	FAIL_REGEX "self-check did not run|contradicts itself|%1: F|ssert|Segmentation|Aborted")

# Existing tests whose program cannot take every step of the check, or
# cannot be made at all. Their subject is the verdict of a decision
# procedure, which stays T, so they read it with the check off (or shorter
# than the run's stop); with the default check, `realizable` answers the
# internal error for them now. Each is a follow-up for the runner. The settings are made
# here, by test property, so that the files the tests live in keep their
# text (the start-at-zero cutover rewrites two of them). They extend the
# test's ENVIRONMENT, which the end of this directory extends in turn, and
# not its ENVIRONMENT_MODIFICATION, which a setting there for every case (one
# that unsets the nlang key) would replace. A test a branch does not have is
# skipped.
function(self_check_stop_check_steps test steps)
	if(TEST ${test})
		set_property(TEST ${test} APPEND PROPERTY ENVIRONMENT
			"TAU_LTL_SELF_CHECK_STEPS=${steps}")
	endif()
endfunction()
# - The witness of these qlt fast-path cases lies past the 64-bit rationals of
#   the qlt point solver: the run stops at step 0 (the case above). Where qlt
#   rationals are exact at any size, these six cases and the next take every
#   step of the check.
foreach(_alg A D B)
	foreach(_case above_llong_max between_top_integers)
		self_check_stop_check_steps(
			test_repl-realizable_cmd-qlt-fast_path-${_case}_alg_${_alg}_sat 0)
	endforeach()
endforeach()
# - o1 climbs past the 64-bit rationals at step 60; 50 steps stay below.
self_check_stop_check_steps(
	test_repl-realizable_cmd-data_game_order_types_outputs_climb 50)
# - The run takes the Mealy route with a two-step warm-up and stops at step 1
#   with "No solution found" (the warm-up fault the start-at-zero cutover
#   fixes).
self_check_stop_check_steps(
	test_repl-realizable_cmd-data_game_bv_closed_regions_product_of_steps 0)
# - A past operator over a future operand: the decision rewrites it
#   (rewrite_past_over_future), `run` does not and finds the specification
#   unrealizable, so the program cannot be made (the case above).
foreach(_case persistent_under_weak_until persistent_in_disjunction
	separated_under_always)
	self_check_stop_check_steps(
		test_repl-ltl_temporal-past_over_future_${_case} 0)
endforeach()
foreach(_case complement_nonempty intersection_nonempty union_with_nonempty)
	self_check_stop_check_steps(
		test_repl-program_set-past_over_future_${_case} 0)
endforeach()
#   The same where an identity decides the formula (`O (G χ)` is `G χ`; a
#   disjunct `O (F χ)` under an always part that starts at step 0): the
#   decision rewrites it, `run` does not; it plays the tester as an output
#   and finds no strategy ("no strategy was synthesised").
self_check_stop_check_steps(
	test_repl-ltl_decisions-ltl_past_over_future_rewritten 0)
self_check_stop_check_steps(
	test_repl-ltl_once_rewrite_clause_start-lookback_only_in_sometimes 0)
# - A past operator over a future operand that no identity covers, won by
#   the hidden testers: `run` plays each tester as a system output, which
#   has to predict the inputs, and finds no strategy, so the program cannot
#   be made (the case hidden_tester_win above). The fix makes `run` play the
#   hidden-tester strategy.
foreach(_case uncovered_weak_until uncovered_since
	uncovered_definition_decides since_implies_output since_or_output
	trigger_implies_output input_since_implies_copy witness_of_a_win
	strategy_of_a_hidden_win)
	self_check_stop_check_steps(
		test_repl-ltl_temporal-past_over_future_${_case} 0)
endforeach()
# - Two constants that may differ: `run` chooses the values of the constants
#   again, from the condition of the game, and refuses to choose sbf
#   constants that must differ, whose values have no order to choose the
#   least by, so the program cannot be made. The fix checks the program
#   with the constant values the verdict chose (the follow-up of the T of
#   `sat` over a free variable, which stands unchecked).
self_check_stop_check_steps(test_repl-realizable_cmd-two_constants_may_differ 0)
