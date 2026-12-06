#
# The self-check of a realizable verdict (--ltl-self-check-steps) runs the
# synthesized program on generated inputs. A run that stops before the
# horizon is no pass: the program the verdict promises could not be played
# on, so the verdict is UNKNOWN, naming the step and the reason. Before, the
# check read the clauses over the steps taken, found none violated, and the
# verdict stayed T while `run` of the same specification stopped.
#
# Each stop case asks the verdict and then runs the specification, and
# accepts the two consistent outcomes: UNKNOWN naming the step, then a run
# that stops ("Step provider found no solution"), or T and a run that takes
# every step. The specifications have goals that read an output two or three steps
# back; on devel their run stops on the Mealy route (`--ltl-data-game-max-nodes
# 16` caps the data game, which plays the small ones otherwise), so they take
# the first outcome. The start-at-zero cutover fixes that runner fault
# (claude-saz-run-lookback-goals), and there they take the second. The fail
# pattern rejects the inconsistent pairs: T beside a run that stops (the old
# answer), and UNKNOWN beside a run that takes every step.
#

include(add_repl_test)

set(_self_check_stop_fail "%1: T\n.*found no solution|could not continue at step [0-9]+: .*o1\\[5\\] := |%1: F|ssert|Segmentation|Aborted")

# Four goals, one reading two steps back; the data game does not decide it,
# so no cap is needed. Before: %1: T, then the run stops at step 1.
add_repl_test(self_check_stop-four_goals_two_back
	"realizable G F(o1[t]:sbf = {a}:sbf && o1[t-2]:sbf = {b}:sbf) && G F(o1[t]:sbf = {c}:sbf) && G F(o1[t]:sbf = {d}:sbf) && G F(o1[t]:sbf = {e}:sbf). run 6 steps G F(o1[t]:sbf = {a}:sbf && o1[t-2]:sbf = {b}:sbf) && G F(o1[t]:sbf = {c}:sbf) && G F(o1[t]:sbf = {d}:sbf) && G F(o1[t]:sbf = {e}:sbf)."
	"UNKNOWN: the synthesized program could not continue at step 1: [^\n]+\n.*found no solution|%1: T\n.*o1\\[5\\] := "
	FAIL_REGEX "${_self_check_stop_fail}"
	REQUIRES ltlsynt)

# The smallest form. Before: %1: T, then the run stops at step 1.
add_repl_test(self_check_stop-two_back
	"realizable G F(o1[t]:sbf = {a}:sbf) && G F(o1[t-2]:sbf = {b}:sbf). run 6 steps G F(o1[t]:sbf = {a}:sbf) && G F(o1[t-2]:sbf = {b}:sbf)."
	"UNKNOWN: the synthesized program could not continue at step 1: [^\n]+\n.*found no solution|%1: T\n.*o1\\[5\\] := "
	FLAGS --ltl-data-game-max-nodes 16
	FAIL_REGEX "${_self_check_stop_fail}"
	REQUIRES ltlsynt)

# Three steps back: the run stops one step later. Before: %1: T, then the
# run stops at step 2.
add_repl_test(self_check_stop-three_back
	"realizable G F(o1[t]:sbf = {a}:sbf) && G F(o1[t-3]:sbf = {b}:sbf). run 6 steps G F(o1[t]:sbf = {a}:sbf) && G F(o1[t-3]:sbf = {b}:sbf)."
	"UNKNOWN: the synthesized program could not continue at step 2: [^\n]+\n.*found no solution|%1: T\n.*o1\\[5\\] := "
	FLAGS --ltl-data-game-max-nodes 16
	FAIL_REGEX "${_self_check_stop_fail}"
	REQUIRES ltlsynt)

# The same on bv. Before: %1: T, then the run stops at step 1.
add_repl_test(self_check_stop-two_back_bv
	"realizable G F(o1[t]:bv[2] = {3}:bv[2]) && G F(o1[t-2]:bv[2] = {1}:bv[2]). run 6 steps G F(o1[t]:bv[2] = {3}:bv[2]) && G F(o1[t-2]:bv[2] = {1}:bv[2])."
	"UNKNOWN: the synthesized program could not continue at step 1: [^\n]+\n.*found no solution|%1: T\n.*o1\\[5\\] := "
	FLAGS --ltl-data-game-max-nodes 16
	FAIL_REGEX "${_self_check_stop_fail}"
	REQUIRES ltlsynt)

# `unrealizable` negates the verdict of `realizable`; an unknown one stays
# unknown. Before: %1: F, then the run stops at step 1.
add_repl_test(self_check_stop-unrealizable_cmd
	"unrealizable G F(o1[t]:sbf = {a}:sbf) && G F(o1[t-2]:sbf = {b}:sbf). run 6 steps G F(o1[t]:sbf = {a}:sbf) && G F(o1[t-2]:sbf = {b}:sbf)."
	"UNKNOWN: the synthesized program could not continue at step 1: [^\n]+\n.*found no solution|%1: F\n.*o1\\[5\\] := "
	FLAGS --ltl-data-game-max-nodes 16
	FAIL_REGEX "%1: F\n.*found no solution|could not continue at step [0-9]+: .*o1\\[5\\] := |%1: T|ssert|Segmentation|Aborted"
	REQUIRES ltlsynt)

# A program-set term is decided by `realizable` of its compiled formula, so
# it takes the same check. Before: %1: T, then the run stops at step 1.
add_repl_test(self_check_stop-program_set
	"realizable { G F(o1[t]:sbf = {a}:sbf) && G F(o1[t-2]:sbf = {b}:sbf) }:tau. run 6 steps { G F(o1[t]:sbf = {a}:sbf) && G F(o1[t-2]:sbf = {b}:sbf) }:tau."
	"UNKNOWN: the synthesized program could not continue at step 1: [^\n]+\n.*found no solution|%1: T\n.*o1\\[5\\] := "
	FLAGS --ltl-data-game-max-nodes 16
	FAIL_REGEX "${_self_check_stop_fail}"
	REQUIRES ltlsynt)

# unrealizable_core asks `realizable` of the whole specification first; an
# unknown verdict is no core and no "realizable". Before: "realizable", then
# the run stops at step 1.
add_repl_test(self_check_stop-unrealizable_core
	"unrealizable_core G F(o1[t]:sbf = {a}:sbf) && G F(o1[t-2]:sbf = {b}:sbf). run 6 steps G F(o1[t]:sbf = {a}:sbf) && G F(o1[t-2]:sbf = {b}:sbf)."
	"UNKNOWN: the synthesized program could not continue at step 1: [^\n]+\n.*found no solution|\nrealizable\n.*o1\\[5\\] := "
	FLAGS --ltl-data-game-max-nodes 16
	FAIL_REGEX "\nrealizable\n.*found no solution|could not continue at step [0-9]+: .*o1\\[5\\] := |unrealizable core:|ssert|Segmentation|Aborted"
	REQUIRES ltlsynt)

# Controls, the same before and after. One step back: the run takes every
# step of the check, so the verdict stays T.
add_repl_test(self_check_stop-one_back_stays_realizable
	"realizable G F(o1[t]:sbf = {a}:sbf) && G F(o1[t-1]:sbf = {b}:sbf)"
	"%1: T\n"
	FLAGS --ltl-data-game-max-nodes 16
	FAIL_REGEX "UNKNOWN|%1: F|ssert|Segmentation|Aborted"
	REQUIRES ltlsynt)

# An unrealizable specification runs no self-check: F stays F.
add_repl_test(self_check_stop-unrealizable_spec_stays_unrealizable
	"realizable G(o1[t]:bv[1] = i1[t]:bv[1]) && G F(o1[t]:bv[1] != i1[t]:bv[1])"
	"%1: F\n"
	FAIL_REGEX "UNKNOWN|%1: T|ssert|Segmentation|Aborted"
	REQUIRES ltlsynt)

# With the check off, the verdict is the pipeline's own, the same before and
# after: T.
add_repl_test(self_check_stop-check_off_keeps_the_verdict
	"set ltl-self-check-steps 0. realizable G F(o1[t]:sbf = {a}:sbf) && G F(o1[t-2]:sbf = {b}:sbf)"
	"%1: T\n"
	FLAGS --ltl-data-game-max-nodes 16
	FAIL_REGEX "UNKNOWN|%1: F|ssert|Segmentation|Aborted"
	REQUIRES ltlsynt)

# A qlt input holds points: the check feeds it the points 0 and 1, as `run`
# reads a typed 0 or 1, not the empty set and the whole line, which no step
# of the program reads (the first version of this change stopped at step 0
# on them and answered UNKNOWN). T before and after.
add_repl_test(self_check_stop-qlt_input_takes_points
	"realizable G F(o1[t]:qlt = i1[t]:qlt)"
	"%1: T\n"
	FAIL_REGEX "UNKNOWN|%1: F|ssert|Segmentation|Aborted"
	REQUIRES ltlsynt)

# A witness past the 64-bit rationals: the verdict is right, but the program
# cannot take its first step (`run` says the qlt point solver cannot decide
# it; the check, which plays the data game's strategy, finds no outputs in its
# move), so the answer is UNKNOWN. Before: %1: T.
add_repl_test(self_check_stop-witness_past_the_rationals
	"realizable F(o1[t]:qlt > {9223372036854775807}:qlt)"
	"UNKNOWN: the synthesized program could not continue at step 0: [^\n]+"
	FAIL_REGEX "%1: [TF]|ssert|Segmentation|Aborted"
	REQUIRES ltlsynt)

# Existing tests whose program cannot take every step of the check. Their
# subject is the verdict of a decision procedure, which stays T, so they read
# it with the check off (or shorter than the run's stop); with the default
# check, `realizable` answers UNKNOWN for them now. The settings are made here,
# by test property, so that the files the tests live in keep their text (the
# start-at-zero cutover rewrites two of them).
# - The witness of these qlt fast-path cases lies past the 64-bit rationals of
#   the qlt point solver: the run stops at step 0 (the case above).
foreach(_alg A D B)
	foreach(_case above_llong_max between_top_integers)
		if(TEST test_repl-realizable_cmd-qlt-fast_path-${_case}_alg_${_alg}_sat)
			set_tests_properties(
				test_repl-realizable_cmd-qlt-fast_path-${_case}_alg_${_alg}_sat
				PROPERTIES ENVIRONMENT_MODIFICATION
					"TAU_LTL_SELF_CHECK_STEPS=set:0")
		endif()
	endforeach()
endforeach()
# - o1 climbs past the 64-bit rationals at step 60; 50 steps stay below.
if(TEST test_repl-realizable_cmd-data_game_order_types_outputs_climb)
	set_tests_properties(test_repl-realizable_cmd-data_game_order_types_outputs_climb
		PROPERTIES ENVIRONMENT_MODIFICATION "TAU_LTL_SELF_CHECK_STEPS=set:50")
endif()
# - The run stops at step 1 with "No solution found", a fault of the runner
#   on this specification that is still open.
if(TEST test_repl-realizable_cmd-data_game_bv_closed_regions_product_of_steps)
	set_tests_properties(
		test_repl-realizable_cmd-data_game_bv_closed_regions_product_of_steps
		PROPERTIES ENVIRONMENT_MODIFICATION "TAU_LTL_SELF_CHECK_STEPS=set:0")
endif()
