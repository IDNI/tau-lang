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
