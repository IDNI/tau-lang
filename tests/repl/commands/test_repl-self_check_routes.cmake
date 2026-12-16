#
# Every answer T to realizability is checked on the program `run` makes of
# the specification (--ltl-self-check-steps), whatever procedure gave it.
# Before, only the LTL route of `realizable` was checked: `sat` (the
# satisfiability of a specification is its realizability), CTL*, the folding
# of a semantic negation `-ψ` and the sat fallback of an input-free
# specification answered without a run. A verdict decided part by part was
# checked on a run of the parts, while `run` played the whole.
#
# Each case asks the verdict and then runs the specification, and accepts
# the two consistent outcomes: the internal error of the check, Tau
# contradicting itself, naming the step (or the program that cannot be
# built), then a run that stops (or is refused); or the verdict, then a run
# that takes every step. The specifications have goals that read
# an output two steps back; on devel their run stops on the Mealy route
# (a node table of 16 nodes, TAU_TEST_DATA_GAME_MAX_NODES, a hook of the
# tests, caps the data game, which plays them otherwise), so they take the
# first outcome. The start-at-zero cutover
# fixes that runner fault, and there they take the second. The fail pattern
# rejects the inconsistent pairs: a verdict beside a run that stops (the old
# answer), and the internal error beside a run that takes every step.
#

include(add_repl_test)

set(_self_check_routes_goals "G F(o1[t]:sbf = {a}:sbf) && G F(o1[t-2]:sbf = {b}:sbf)")
set(_self_check_routes_fail "%1: T\n.*found no solution|could not run step [0-9]+: .*o1\\[5\\] := |%1: F|ssert|Segmentation|Aborted")

# `sat` decides a temporal specification through the realizability
# pipeline, and its T is checked as `realizable`'s is. Before: %1: T, then
# the run stops at step 1.
add_repl_test(self_check_routes-sat
	"sat ${_self_check_routes_goals}. run 6 steps ${_self_check_routes_goals}."
	"Tau contradicts itself: [^\n]*could not run step 1: [^\n]+\n.*found no solution|%1: T\n.*o1\\[5\\] := "
	ENV TAU_TEST_DATA_GAME_MAX_NODES=16
	FAIL_REGEX "${_self_check_routes_fail}"
	REQUIRES ltlsynt)

# `unsat` negates the verdict of `sat`; the internal error stays one.
# Before: %1: F, then the run stops at step 1.
add_repl_test(self_check_routes-unsat
	"unsat ${_self_check_routes_goals}. run 6 steps ${_self_check_routes_goals}."
	"Tau contradicts itself: [^\n]*could not run step 1: [^\n]+\n.*found no solution|%1: F\n.*o1\\[5\\] := "
	ENV TAU_TEST_DATA_GAME_MAX_NODES=16
	FAIL_REGEX "%1: F\n.*found no solution|could not run step [0-9]+: .*o1\\[5\\] := |%1: T|ssert|Segmentation|Aborted"
	REQUIRES ltlsynt)

# CTL*: `A χ` is decided by its reduction to LTL, and the T is checked on the
# program `run` makes of `A χ`. Before: %1: T, then the run stops at step 1.
add_repl_test(self_check_routes-ctl_star
	"fragment ctl_star. realizable A(${_self_check_routes_goals}). run 6 steps A(${_self_check_routes_goals})."
	"Tau contradicts itself: [^\n]*could not run step 1: [^\n]+\n.*found no solution|%1: T\n.*o1\\[5\\] := "
	ENV TAU_TEST_DATA_GAME_MAX_NODES=16
	FAIL_REGEX "${_self_check_routes_fail}"
	REQUIRES ltlsynt)

# `-ψ` folds to F when ψ is realizable; that T of ψ is checked on ψ's
# program, and a check that stops makes `-ψ` the internal error. The run is ψ's.
# Before: %1: F, then the run of ψ stops at step 1.
add_repl_test(self_check_routes-semantic_negation
	"fragment ctl_star. realizable -(${_self_check_routes_goals}). run 6 steps ${_self_check_routes_goals}."
	"Tau contradicts itself: [^\n]*could not run step 1: [^\n]+\n.*found no solution|%1: F\n.*o1\\[5\\] := "
	ENV TAU_TEST_DATA_GAME_MAX_NODES=16
	FAIL_REGEX "%1: F\n.*found no solution|could not run step [0-9]+: .*o1\\[5\\] := |%1: T|ssert|Segmentation|Aborted"
	REQUIRES ltlsynt)

# An input-free specification: its T is checked on the program `run` makes,
# and the pair is consistent. The bitvector quantifier under F is one
# proposition of the skeleton, so the LTL pipeline decides it (o1 = 0
# meets it); before it had none, satisfiability gave T, and the run was
# refused.
add_repl_test(self_check_routes-sat_fallback
	"realizable F(all x:bv[8] (o1[t]:bv[8] * x = {0}:bv[8])). run 3 steps F(all x:bv[8] (o1[t]:bv[8] * x = {0}:bv[8]))."
	"Tau contradicts itself: [^\n]*could not be built: [^\n]+\n.*Tau specification is not executable|%1: T\n.*o1\\[2\\] := "
	FAIL_REGEX "%1: T\n.*not executable|could not be built: .*o1\\[2\\] := |%1: F|ssert|Segmentation|Aborted"
	REQUIRES bv)

# An input-free specification the LTL pipeline gives no verdict for is
# decided by its satisfiability, and that T rests on no strategy. A
# quantifier over a constant under F is one: no proposition of the skeleton
# stands for it (it reads an uninterpreted constant), and it normalizes to
# neither T nor F (it is `<:c> = 0`), so the LTL pipeline gives no verdict
# and satisfiability gives T. `run` cannot choose the constant before the
# first step, so the program of the verdict cannot be built. That is no
# contradiction of the verdict, which is right (the formula is satisfiable,
# with `<:c> = 0`): it stands, with a warning that the self-check did not
# run. Before: the internal error, Tau contradicts itself.
set(_self_check_routes_sat_unchecked "the self-check did not run, so the verdict is not checked: the verdict is the satisfiability of a specification that reads no input, and .run. has no program for it ")
add_repl_test(self_check_routes-sat_fallback_over_a_constant
	"realizable F(o1[t]:bv[1] = 1 && all x:bv[8] (x * <:c>:bv[8] = {0}:bv[8]))"
	"normalizes to neither T nor F [^\n]*; realizability could not be decided\n.*${_self_check_routes_sat_unchecked}.*%1: T\n"
	NO_TRACE
	FAIL_REGEX "contradicts itself|%1: F|ssert|Segmentation|Aborted"
	REQUIRES bv)

# `sat` of the same specification is decided by the same satisfiability, and
# gives the same T with the same warning.
add_repl_test(self_check_routes-sat_fallback_over_a_constant_sat
	"sat F(o1[t]:bv[1] = 1 && all x:bv[8] (x * <:c>:bv[8] = {0}:bv[8]))"
	"${_self_check_routes_sat_unchecked}.*%1: T\n"
	NO_TRACE
	FAIL_REGEX "contradicts itself|%1: F|ssert|Segmentation|Aborted"
	REQUIRES bv)

# A verdict decided part by part (more than 8 stream positions) is checked on
# the program `run` executes. Five parts, each with the goals above: under a
# cap of 64 nodes each part has its data-game strategy, and one game over the
# whole has none. Before, the check ran the parts and passed while `run`
# played the whole on the Mealy route: T, then the run stops at step 1. Now
# `run` plays the parts, as the verdict decided them, and the check runs that
# same program.
set(_self_check_routes_pairs "${_self_check_routes_goals} && G F(o2[t]:sbf = {a}:sbf) && G F(o2[t-2]:sbf = {b}:sbf) && G F(o3[t]:sbf = {a}:sbf) && G F(o3[t-2]:sbf = {b}:sbf) && G F(o4[t]:sbf = {a}:sbf) && G F(o4[t-2]:sbf = {b}:sbf) && G F(o5[t]:sbf = {a}:sbf) && G F(o5[t-2]:sbf = {b}:sbf)")
add_repl_test(self_check_routes-split_verdict
	"realizable ${_self_check_routes_pairs}. run 6 steps ${_self_check_routes_pairs}."
	"Tau contradicts itself: [^\n]*could not run step 1: [^\n]+\n.*found no solution|%1: T\n.*o1\\[5\\] := "
	ENV TAU_TEST_DATA_GAME_MAX_NODES=64
	FAIL_REGEX "${_self_check_routes_fail}"
	REQUIRES ltlsynt)

# A part with no data-game strategy (o1's, under a cap of 16 nodes) makes
# `run` play the whole, and the check runs the whole too: the internal
# error, then the run stops at step 1, before and after (before, the check
# of the parts stopped on o1's part).
set(_self_check_routes_parts "${_self_check_routes_goals} && G F(o2[t]:sbf = {a}:sbf) && G F(o3[t]:sbf = {a}:sbf) && G F(o4[t]:sbf = {a}:sbf) && G F(o5[t]:sbf = {a}:sbf) && G F(o6[t]:sbf = {a}:sbf) && G F(o7[t]:sbf = {a}:sbf) && G F(o8[t]:sbf = {a}:sbf)")
add_repl_test(self_check_routes-split_verdict_part_without_data_game
	"realizable ${_self_check_routes_parts}. run 6 steps ${_self_check_routes_parts}."
	"Tau contradicts itself: [^\n]*could not run step 1: [^\n]+\n.*found no solution|%1: T\n.*o1\\[5\\] := "
	ENV TAU_TEST_DATA_GAME_MAX_NODES=16
	FAIL_REGEX "${_self_check_routes_fail}"
	REQUIRES ltlsynt)

# Without the cap every part has a data-game strategy: `run` plays the parts,
# as the verdict decided them, and the check runs that program. T before and
# after.
add_repl_test(self_check_routes-split_verdict_runs_the_parts
	"realizable ${_self_check_routes_parts}. run 6 steps ${_self_check_routes_parts}."
	"%1: T\n.*o1\\[5\\] := "
	FAIL_REGEX "UNKNOWN|contradicts itself|%1: F|found no solution|ssert|Segmentation|Aborted"
	REQUIRES ltlsynt)

# Existing tests whose T is checked now and is not backed by the program
# `run` makes keep the check on and expect its internal error, each in its own
# file with the cause and what fixes it: two sat_cmd cases, a program_set
# case, a valid of a past formula (ltl_temporal_semantics), and three cases of
# the program-set integration suites.
#
# One test reads its verdict with the check off, because the check itself is
# at fault there: with bv-widening, the decision and the run read a shift
# that pushes bits out as its fallback value, while the check's evaluator of
# the clause does not, and finds the clause broken. The verdict and the run
# agree; the check's evaluator is the open bug.
self_check_stop_check_steps(
	test_repl-overflow_warnings-variable_shift_widened 0)
