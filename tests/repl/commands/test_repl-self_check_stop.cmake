#
# The self-check of a realizable verdict (--ltl-self-check-steps) runs the
# synthesized program on generated inputs. A run that stops before the
# horizon is no pass: the program the verdict promises could not be played
# on, so the verdict is UNKNOWN, naming the step and the reason. Before, the
# check read the clauses over the steps taken, found none violated, and the
# verdict stayed T.
#
# The specifications whose goals read an output two or three steps back stop
# on the Mealy route (`--ltl-data-game-max-nodes 16` caps the data game,
# which plays the small ones otherwise): the warm-up of the machine and its
# body are quantified apart, and `run` stops with "No solution found". The
# start-at-zero cutover fixes that runner fault (claude-saz-run-lookback-goals),
# and these specifications answer T there again.
#

include(add_repl_test)

set(_self_check_stop_fail "%[0-9]+: [TF]|ssert|Segmentation|Aborted")

# Four goals, one reading two steps back; the data game does not decide it,
# so no cap is needed. Before: %1: T.
add_repl_test(self_check_stop-four_goals_two_back_is_unknown
	"realizable G F(o1[t]:sbf = {a}:sbf && o1[t-2]:sbf = {b}:sbf) && G F(o1[t]:sbf = {c}:sbf) && G F(o1[t]:sbf = {d}:sbf) && G F(o1[t]:sbf = {e}:sbf)"
	"UNKNOWN: the synthesized program could not continue at step 1: [^\n]+"
	FAIL_REGEX "${_self_check_stop_fail}"
	REQUIRES ltlsynt)

# The smallest form. Before: %1: T.
add_repl_test(self_check_stop-two_back_is_unknown
	"realizable G F(o1[t]:sbf = {a}:sbf) && G F(o1[t-2]:sbf = {b}:sbf)"
	"UNKNOWN: the synthesized program could not continue at step 1: [^\n]+"
	FLAGS --ltl-data-game-max-nodes 16
	FAIL_REGEX "${_self_check_stop_fail}"
	REQUIRES ltlsynt)

# Three steps back: the run stops one step later. Before: %1: T.
add_repl_test(self_check_stop-three_back_is_unknown
	"realizable G F(o1[t]:sbf = {a}:sbf) && G F(o1[t-3]:sbf = {b}:sbf)"
	"UNKNOWN: the synthesized program could not continue at step 2: [^\n]+"
	FLAGS --ltl-data-game-max-nodes 16
	FAIL_REGEX "${_self_check_stop_fail}"
	REQUIRES ltlsynt)

# The same on bv. Before: %1: T.
add_repl_test(self_check_stop-two_back_bv_is_unknown
	"realizable G F(o1[t]:bv[2] = {3}:bv[2]) && G F(o1[t-2]:bv[2] = {1}:bv[2])"
	"UNKNOWN: the synthesized program could not continue at step 1: [^\n]+"
	FLAGS --ltl-data-game-max-nodes 16
	FAIL_REGEX "${_self_check_stop_fail}"
	REQUIRES ltlsynt)

# `unrealizable` negates the verdict of `realizable`; an unknown one stays
# unknown. Before: %1: F.
add_repl_test(self_check_stop-unrealizable_cmd_is_unknown
	"unrealizable G F(o1[t]:sbf = {a}:sbf) && G F(o1[t-2]:sbf = {b}:sbf)"
	"UNKNOWN: the synthesized program could not continue at step 1: [^\n]+"
	FLAGS --ltl-data-game-max-nodes 16
	FAIL_REGEX "${_self_check_stop_fail}"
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

# With the check off, the verdict is the pipeline's own. Before and after:
# %1: T.
add_repl_test(self_check_stop-check_off_keeps_the_verdict
	"set ltl-self-check-steps 0. realizable G F(o1[t]:sbf = {a}:sbf) && G F(o1[t-2]:sbf = {b}:sbf)"
	"%1: T\n"
	FLAGS --ltl-data-game-max-nodes 16
	FAIL_REGEX "UNKNOWN|%1: F|ssert|Segmentation|Aborted"
	REQUIRES ltlsynt)
