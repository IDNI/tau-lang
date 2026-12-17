#
# `run` plays the formula that `realizable` decides. A past operator over a
# future operand that an identity removes (README, "Known LTL limitations",
# Past over future) is rewritten away before the decision. Compiled as it is
# written, it is a tester the system owns, and that tester would have to
# predict the inputs. Each case checks the verdict, and then a run that
# takes every step with outputs that keep the specification.
#

include(add_repl_test)

# past_over_future_run(<name> <spec> <inputs> <outputs>): `realizable` of
# <spec> is T, and `run 3 steps` of it, with the input lines <inputs>,
# writes <outputs>.
function(past_over_future_run name spec inputs outputs)
	add_repl_test(ltl_run_past_over_future-${name}-realizable
		"realizable ${spec}" ": T" NO_TRACE REQUIRES ltlsynt bv)
	add_multiline_repl_test(ltl_run_past_over_future-${name}-runs
		"${outputs}"
		STDIN "run 3 steps ${spec}.\\n${inputs}q\\n"
		FAIL_REGEX "not executable|unrealizable|Error" REQUIRES ltlsynt bv)
endfunction()

# `O (G χ)` is `G χ`: o1 stays 1, since G (i1 = 1) can fail at any step
past_over_future_run(weak_until_once_always
	"(o1[t]:bv[1] = 1) W (O (G (i1[t]:bv[1] = 1)))" "1\\n0\\n1\\n"
	"o1\\[0\\] := 1\n.*o1\\[1\\] := 1\n.*o1\\[2\\] := 1")
past_over_future_run(always_or_once_always
	"(G (o1[t]:bv[1] = 1)) || (O (G (i1[t]:bv[1] = 1)))" "1\\n0\\n1\\n"
	"o1\\[0\\] := 1\n.*o1\\[1\\] := 1\n.*o1\\[2\\] := 1")
# `G (α -> O ψ)` is `(!α) W ψ`: o1 stays 0 while i1 has not been 1
past_over_future_run(always_implies_once_eventually
	"G ((o1[t]:bv[1] = 1) -> O (F (i1[t]:bv[1] = 1)))" "0\\n0\\n0\\n"
	"o1\\[0\\] := 0\n.*o1\\[1\\] := 0\n.*o1\\[2\\] := 0")
# `H (F χ)` is `F χ`: o1 stays 1 while i1 has not been 1
past_over_future_run(always_or_historically_eventually
	"G ((o1[t]:bv[1] = 1) || H (F (i1[t]:bv[1] = 1)))" "0\\n0\\n0\\n"
	"o1\\[0\\] := 1\n.*o1\\[1\\] := 1\n.*o1\\[2\\] := 1")
# `F χ || F (G !χ)` holds on every input, so the run reads no input and has
# no output
past_over_future_run(historically_eventually_or_persistence
	"H (F (i1[t]:bv[1] = 1)) || F (G (i1[t]:bv[1] = 0))" ""
	"Execution step: 0\n.*Execution step: 1\n.*Execution step: 2")

# A lookback moves the start of a clause (README "Lookback
# initialization"). An identity that holds at every step, `O (G χ)` =
# `G χ`, holds wherever the clause starts, so a lookback beside it does not
# keep it from the run: the weak until below starts at step 1 and o1 stays
# 1, as without the `O`.
past_over_future_run(weak_until_once_always_lookback
	"(o1[t-1]:bv[1] = 1) W (O (G (i1[t]:bv[1] = 1)))" "1\\n0\\n1\\n"
	"o1\\[0\\] := 1\n.*o1\\[1\\] := 1\n.*o1\\[2\\] := 1")
# The identities that hold at step 0 alone need the always part to start
# there. A top-level sometimes is a clause of its own, and its lookback
# leaves the always part at step 0, where `G (β || O ψ)` is `β W ψ`: o1
# stays 1 while i1 has not been 1.
past_over_future_run(always_or_once_eventually_lookback_in_sometimes
	"G ((o1[t]:bv[1] = 1) || O (F (i1[t]:bv[1] = 1))) && F (o2[t-1]:bv[1] = 1)"
	"0\\n0\\n0\\n"
	"o1\\[0\\] := 1\n.*o1\\[1\\] := 1\n.*o1\\[2\\] := 1")

# Program sets: the identity applies inside a set and inside a complement.
# The run of a complement plays a program outside the set. The hidden
# streams of a set are never printed. Each run reads i1 = 1, 0, 1, so
# `G (i1 = 1)` fails at steps 0 and 1 on it.
set(_until_once_always "{ { (o1[t]:sbf = 1) W (O (G (i1[t]:sbf = 1))) }:tau }")
function(past_over_future_set_run name term outputs)
	add_multiline_repl_test(ltl_run_past_over_future-${name}-runs
		"${outputs}"
		STDIN "run 3 steps ${term}.\\n1\\n0\\n1\\nq\\n"
		FAIL_REGEX "w_ps[^\n]*:=|not executable|unrealizable|Error"
		REQUIRES ltlsynt sbf)
endfunction()
# A program is outside `{ (o1 = 1) W (G (i1 = 1)) }:tau` when one input
# sequence makes it break the weak until. The case asks the run to show
# this on its own inputs: o1 = 0 at step 0 or 1 breaks the weak until
# there. Each step writes 0 or 1. The constant-one program, a member of the
# set, fails the case.
past_over_future_set_run(set_complement "${_until_once_always}'"
	"o1\\[0\\] := (0\n.*o1\\[1\\] := [01]|1\n.*o1\\[1\\] := 0)\n.*o1\\[2\\] := [01]\n")
past_over_future_set_run(set_intersection
	"${_until_once_always} & { { always o2[t]:sbf = 0 }:tau }"
	"o1\\[0\\] := 1\n.*o2\\[0\\] := 0\n.*o1\\[1\\] := 1\n.*o2\\[1\\] := 0\n.*o1\\[2\\] := 1\n.*o2\\[2\\] := 0")
# The union holds the programs outside `{ (G (o1 = 1)) || (G (i1 = 1)) }:tau`
# and the constant-zero program, which is one of them. The case asks the
# run to show this on its own inputs: o1 = 0 at any of its steps breaks
# both disjuncts there. Each step writes 0 or 1. The constant-one program,
# a member of the excluded set, fails the case.
past_over_future_set_run(set_complement_in_union
	"{ { (G (o1[t]:sbf = 1)) || (O (G (i1[t]:sbf = 1))) }:tau }' | { { always o1[t]:sbf = 0 }:tau }"
	"o1\\[0\\] := (0\n.*o1\\[1\\] := [01]\n.*o1\\[2\\] := [01]|1\n.*o1\\[1\\] := (0\n.*o1\\[2\\] := [01]|1\n.*o1\\[2\\] := 0))\n")

# A revision made after step 0 is decided at its step, where the identities
# that hold only at step 0 are not applied: the game of the revision gets
# only those that hold at every step. The update below arrives after
# i2 = 1 at step 0. Read with the steps before it, `O ψ` holds from then on
# as long as i3 stays 0, so the update asks o2 = 1 at every step. Read as
# if from step 0, as `G (ψ -> G (o2 = 1))`, it would let o2 be 0 while i2
# stays 0, and a game that applies that identity at the revision accepts
# the update and writes o2 = 0.
# The revision reads the steps before it, so it accepts the update and
# writes o2 = 1 at steps 2 to 4, while i3 stays 0.
add_multiline_repl_test(ltl_run_past_over_future-update_after_step_zero_reads_history
	"Updated specification.*o2\\[2\\] := 1\n.*o2\\[3\\] := 1\n.*o2\\[4\\] := 1"
	STDIN "run 5 steps (G (u[t] = i1[t])) && (G (o1[t]:bv[1] = i2[t]:bv[1])) && (G (o4[t]:bv[1] = i3[t]:bv[1])).\\nF.\\n1\\n0\\nG((o2[t]:bv[1] = 1) || !O((i2[t]:bv[1] = 1) && G(i3[t]:bv[1] = 0))).\\n0\\n0\\nF.\\n0\\n0\\nF.\\n0\\n0\\nF.\\n0\\n0\\nq\\nq\\n"
	FAIL_REGEX "o2\\[[0-9]+\\] := 0|no update was performed|not executable|Error" REQUIRES ltlsynt bv)

# An identity that holds at every step, `O (G χ)` = `G χ`, applies in a
# revision too. The update below asks o2 = 1 at each step unless i3 stays 0
# from that step on, which no step knows, so the run writes o2 = 1 at every
# step. A game that keeps `O (G χ)` as a tester the system owns has to
# predict i3, and refuses the update.
add_multiline_repl_test(ltl_run_past_over_future-update_once_always_after_step_zero
	"o2\\[2\\] := 1\n.*o2\\[3\\] := 1\n.*o2\\[4\\] := 1"
	STDIN "run 5 steps (G (u[t] = i1[t])) && (G (o1[t]:bv[1] = i2[t]:bv[1])) && (G (o4[t]:bv[1] = i3[t]:bv[1])).\\nF.\\n1\\n0\\nG((o2[t]:bv[1] = 1) || O(G(i3[t]:bv[1] = 0))).\\n0\\n0\\nF.\\n0\\n1\\nF.\\n0\\n0\\nF.\\n0\\n0\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|o2\\[[0-9]+\\] := 0|not executable|Error" REQUIRES ltlsynt bv)

# `!O (G χ) || G β` at the root: `O (G χ)` is `G χ` at every step, so the
# formula is `F !χ || G β`, which `G β` realizes. Run from step 0 with
# i3 = 0, the run writes o23 = 1 at every step, since no step knows whether
# i3 stays 0. Devel refuses the run as unrealizable.
add_repl_test(ltl_run_past_over_future-not_once_always_or_always-realizable
	"realizable !O(G(i3[t] = 0)) || G(o23[t] = 1)" ": T" NO_TRACE
	REQUIRES ltlsynt)
add_multiline_repl_test(ltl_run_past_over_future-not_once_always_or_always-runs
	"o23\\[0\\] := T\n.*o23\\[1\\] := T\n.*o23\\[2\\] := T"
	STDIN "run 3 steps !O(G(i3[t] = 0)) || G(o23[t] = 1).\\nF.\\nF.\\nF.\\nq\\n"
	FAIL_REGEX "o23\\[[0-9]+\\] := F|not executable|unrealizable|Error"
	REQUIRES ltlsynt)
# The same shape as an update after step 0: its game applies `O (G χ)` =
# `G χ`, which holds at every step, and writes o23 = 1 while i3 stays 0.
# Devel refuses the update.
add_multiline_repl_test(ltl_run_past_over_future-update_not_once_always_or_always
	"o23\\[2\\] := 1\n.*o23\\[3\\] := 1\n.*o23\\[4\\] := 1"
	STDIN "run 5 steps (G (u[t] = i1[t])) && (G (o4[t]:bv[1] = i3[t]:bv[1])).\\nF.\\n0\\n!O(G(i3[t]:bv[1] = 0)) || G(o23[t]:bv[1] = 1).\\n0\\nF.\\n0\\nF.\\n0\\nF.\\n0\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|o23\\[[0-9]+\\] := 0|not executable|Error"
	REQUIRES ltlsynt bv)

# `O ψ` is ψ at step 0 only where the always part starts at step 0. With
# `i1[t-1]` read the always part starts at step 1, and a top-level
# `O ((o3 = 1) U (o2 = 1))` is asked there, where o2[1] = 1 is free, although
# o2[0] and o3[0] are pinned to 0. Read as a clause of its own, at step 0,
# it answered F.
add_repl_test(ltl_run_past_over_future-once_until_starts_at_lookback
	"realizable always (o1[t]:bv[1] = i1[t-1]:bv[1]) && o2[0]:bv[1] = 0 && o3[0]:bv[1] = 0 && (T since ((o3[t]:bv[1] = 1) until (o2[t]:bv[1] = 1)))"
	": T" NO_TRACE FAIL_REGEX ": F|Error" REQUIRES ltlsynt bv)
# the same written with `once`, run: the program meets the `O` at step 1
add_multiline_repl_test(ltl_run_past_over_future-once_until_starts_at_lookback-runs
	"Execution step: 0\n.*Execution step: 1\n.*Execution step: 2"
	STDIN "run 3 steps (always (o1[t]:bv[1] = i1[t-1]:bv[1] && o2[0]:bv[1] = 0 && o3[0]:bv[1] = 0)) && (once ((o3[t]:bv[1] = 1) until (o2[t]:bv[1] = 1))).\\n1\\n0\\n1\\nq\\n"
	FAIL_REGEX "not executable|unrealizable|Error" REQUIRES ltlsynt bv)
# control: the always part reads no past, so it starts at step 0, where
# `O ψ` is ψ and the pinned o2[0] = o3[0] = 0 falsify it
add_repl_test(ltl_run_past_over_future-once_until_starts_at_zero
	"realizable always (o1[t]:bv[1] = i1[t]:bv[1]) && o2[0]:bv[1] = 0 && o3[0]:bv[1] = 0 && (T since ((o3[t]:bv[1] = 1) until (o2[t]:bv[1] = 1)))"
	": F" NO_TRACE FAIL_REGEX ": T|Error" REQUIRES ltlsynt bv)

# the identity is for a bare `O ψ` at the start step only: below `always` the
# `O` keeps its meaning even with no lookback. `G O (o3 U o2)` needs the until
# at some step up to each point (o2[0] = 1 gives it), while `G (o3 U o2)` would
# need o2 at every step, against o2[1] = 0.
add_repl_test(ltl_run_past_over_future-once_until_under_always_kept
	"realizable always ((o1[t]:bv[1] = i1[t]:bv[1]) && (T since ((o3[t]:bv[1] = 1) until (o2[t]:bv[1] = 1)))) && o2[0]:bv[1] = 1 && o2[1]:bv[1] = 0"
	": T" NO_TRACE FAIL_REGEX ": F|Error" REQUIRES ltlsynt bv)
