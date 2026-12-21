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

# `-ψ` is the complement of the programs of ψ: a program that never outputs
# {a} is outside ψ, so the set is nonempty (the old reading, a negated
# realizability verdict, gave F). The run is ψ's, as above.
add_repl_test(self_check_routes-semantic_complement
	"realizable -(${_self_check_routes_goals}). run 6 steps ${_self_check_routes_goals}."
	"%1: T\n.*(Tau contradicts itself: [^\n]*could not run step 1: [^\n]+\n.*found no solution|o1\\[5\\] := )"
	ENV TAU_TEST_DATA_GAME_MAX_NODES=16
	FAIL_REGEX "%1: F|ssert|Segmentation|Aborted"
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

# An input-free specification the LTL pipeline gives no verdict for: a
# quantifier over a constant under F has no proposition of the skeleton (it
# reads an uninterpreted constant) and normalizes to neither T nor F (it is
# `<:c> = 0`). It went to satisfiability, whose T rests on no strategy, and
# `run` had no program for it, so the T stood with a warning that the
# self-check did not run (ebf48f83b). The data game, which decides first,
# now decides it: it chooses the constant (<:c> = 0) and builds its own
# strategy, the self-check runs on that program, and the T is checked, with
# no warning and no contradiction. The warning of a T that rests on no
# strategy is tested where ltlsynt gives no game (ltl_routing-qlt_* and
# realizable-data_game_no_game_stays_in_the_report, on stubs).
set(_self_check_routes_not_run "the self-check did not run")
add_repl_test(self_check_routes-over_a_constant_data_game_decides
	"realizable F(o1[t]:bv[1] = 1 && all x:bv[8] (x * <:c>:bv[8] = {0}:bv[8]))"
	"\\[ltl_aba\\] REALIZABLE \\(data game\\)\n.*%1: T\n"
	NO_TRACE
	FAIL_REGEX "${_self_check_routes_not_run}|contradicts itself|%1: F|ssert|Segmentation|Aborted"
	REQUIRES ltlsynt bv)

# `sat` of the same specification gives the same T, and its self-check
# runs as well.
add_repl_test(self_check_routes-over_a_constant_data_game_decides_sat
	"sat F(o1[t]:bv[1] = 1 && all x:bv[8] (x * <:c>:bv[8] = {0}:bv[8]))"
	"%1: T\n"
	NO_TRACE
	FAIL_REGEX "${_self_check_routes_not_run}|contradicts itself|%1: F|ssert|Segmentation|Aborted"
	REQUIRES ltlsynt bv)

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

# Over independent propositions the abstraction is exact: the run, and so
# the self-check of a T, plays its strategy without the data game first.
# Five `a_k && G b_k` under G were decided at once but took minutes to run
# (the data game's regions grow with every atom).
add_repl_test(self_check_routes-exact_abstraction_runs_without_the_game
	"sat always ((o1[t]:bv[1] = 1 && always (o2[t]:bv[1] = 1)) || (o3[t]:bv[1] = 1 && always (o4[t]:bv[1] = 1)) || (o5[t]:bv[1] = 1 && always (o6[t]:bv[1] = 1)) || (o7[t]:bv[1] = 1 && always (o8[t]:bv[1] = 1)) || (o9[t]:bv[1] = 1 && always (o10[t]:bv[1] = 1)))"
	"%1: T[\r\n]" TIMEOUT 60)
add_repl_test(self_check_routes-exact_abstraction_run_steps
	"run 3 steps always ((o1[t]:bv[1] = 1 && always (o2[t]:bv[1] = 1)) || (o3[t]:bv[1] = 1 && always (o4[t]:bv[1] = 1)) || (o5[t]:bv[1] = 1 && always (o6[t]:bv[1] = 1)) || (o7[t]:bv[1] = 1 && always (o8[t]:bv[1] = 1)) || (o9[t]:bv[1] = 1 && always (o10[t]:bv[1] = 1)))"
	"o1\\[2\\] +:= " TIMEOUT 60)
