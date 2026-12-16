#
# A Tau constant can read a stream at a fixed step before step 0, as the
# text of an update does (`o2[-1]`): the update reads the step before the one
# it takes effect at. Deciding whether such a constant is 0 reads an output
# there as a value the system chooses once, before step 0, as the safety
# pipeline does for `{ always o2[t] = o2[-1] }`. The game, which decides a
# disjunction over inputs, built a held copy of the fixed step from the
# time constraint `[t = -1]`, which does not parse, and answered UNKNOWN; a
# revision that compared two values of `u` reading the run before their step
# 0 stopped there and performed no update.
#

include(add_repl_test)
include(tau_repl_pack)

set(_before_start_fail
	"${TAU_REPL_DEFAULT_FAIL_REGEX}|ssertion|terminate called|Segmentation|Aborted|UNKNOWN")

# before_start_test(<name> <cmd> <verdict>): the verdict of the one command
function(before_start_test name cmd verdict)
	add_repl_test(tau_constant_reads_before_start-${name} "${cmd}"
		"%1: ${verdict}[\r\n]" NO_TRACE
		FAIL_REGEX "${_before_start_fail}" REQUIRES ltlsynt bv)
endfunction()

# The second disjunct holds when the system keeps o2 at the value it chose
# before step 0, so the constant is not 0.
before_start_test(input_or_copy
	"valid {always (i1[t]:bv[1] = 0) || always (o2[t]:bv[1] = o2[-1]:bv[1])}:tau = 0"
	F)
before_start_test(this_or_copy
	"valid {always (this[t]:tau = 0) || always (o2[t]:bv[1] = o2[-1]:bv[1])}:tau = 0"
	F)
before_start_test(input_or_copy_two_back
	"valid {always (i1[t]:bv[1] = 0) || always (o2[t]:bv[1] = o2[-2]:bv[1])}:tau = 0"
	F)
before_start_test(input_or_copy_tau
	"valid {always (i1[t]:bv[1] = 0) || always (o2[t]:tau = o3[-2]:tau)}:tau = 0"
	F)
before_start_test(input_or_guarded_copy
	"valid {always (i1[t]:bv[1] = 0) || always (i2[t]:bv[1] = 0 || o2[t]:bv[1] != o2[-1]:bv[1])}:tau = 0"
	F)
# The value is chosen before the inputs of step 0: no choice of it follows
# i2, so the constant is 0.
before_start_test(input_or_input_copy
	"valid {always (i1[t]:bv[1] = 0) || always (i2[t]:bv[1] = o2[-1]:bv[1])}:tau = 0"
	T)
# An input read before step 0 is the environment's, played like any other
# step, so the system sees it from step 0 on. The held copy of a fixed step
# before step 0 does not parse, and the answer was UNKNOWN. Here the system
# keeps o2 at the input read, whatever it is, so the constant is not 0.
before_start_test(input_or_input_before_start_copy
	"valid {always (i1[t]:bv[1] = 0) || always (o2[t]:bv[1] = i1[-1]:bv[1])}:tau = 0"
	F)
# The system has no say in i2, which the environment can set apart from the
# input read before step 0: the constant is 0.
before_start_test(input_or_input_vs_input_before_start
	"valid {always (i1[t]:bv[1] = 0) || always (i2[t]:bv[1] = i1[-1]:bv[1])}:tau = 0"
	T)
# A formula with no future operator holds at every step: its bare conjuncts
# are invariants, which the hidden stream of the input read must not turn
# into a formula read at step 0 only. The disjunction over the input i2, one
# disjunct of which the system wins alone (o2 kept at 0), sends the formula to
# the game, which the bare conjuncts alone would not do. o1 cannot both equal
# the input read and change at every step while the environment keeps it, so
# the invariant fails at some step and the constant is 0. Read at step 0 only,
# the bare conjuncts would hold and the answer would be wrong (not 0).
before_start_test(bare_invariant_input_before_start
	"valid {o1[t]:bv[1] = i1[-1]:bv[1] && o1[t]:bv[1] != o1[t-1]:bv[1] && (always (i2[t]:bv[1] = 0) || always (o2[t]:bv[1] = 0))}:tau = 0"
	T)
# The same invariant without the change of o1 is kept by copying the input
# read, and the second disjunct is won by the system: the constant is not 0.
before_start_test(bare_invariant_input_before_start_copy
	"valid {o1[t]:bv[1] = i1[-1]:bv[1] && (always (i2[t]:bv[1] = 0) || always (o2[t]:bv[1] = 0))}:tau = 0"
	F)
# One value for o2[-1], read alone and against step t.
before_start_test(input_or_pinned_copy
	"valid {always (i1[t]:bv[1] = 0) || always (o2[-1]:bv[1] = 1 && o2[t]:bv[1] = o2[-1]:bv[1])}:tau = 0"
	F)
before_start_test(input_or_pinned_copy_contradiction
	"valid {always (i1[t]:bv[1] = 0) || always (o2[-1]:bv[1] = 1 && o2[t]:bv[1] = o2[-1]:bv[1] && o2[t]:bv[1] = 0)}:tau = 0"
	T)

# A run whose output is such a constant, which is not 0.
add_repl_test(tau_constant_reads_before_start-run_value
	"run 2 steps G(o1[t]:tau = { always (i1[t]:bv[1] = 0) || always (o2[t]:bv[1] = o2[-1]:bv[1]) }:tau && o1[t]:tau != 0)"
	"o1\\[1\\] := " NO_TRACE
	FAIL_REGEX "${_before_start_fail}" REQUIRES ltlsynt bv)

# A self-revising run whose third update replaces the driver u by its
# previous value, `u[t] = o5[-1]`. The revision compares the two values of
# u, each reading the run before its step 0 (`o3[-1]`, `o5[-1]`, `o6[-1]`)
# beside the input `this`; that comparison goes to the game. The update
# issued at step 3 takes effect: o3 counts 0, 0, 1, 2, 3. The pin
# `o7[4] = 0` reads a fixed step after the revision, as the full example
# does.
set(_before_start_driver "G(u[t] = { u[t] = { (o3[-1]:bv[2] = 0 -> o3[t]:bv[2] = {1}:bv[2]) && (o3[-1]:bv[2] = {1}:bv[2] -> o3[t]:bv[2] = {2}:bv[2] && o5[t]:tau = o6[-1]:tau) && (o3[-1]:bv[2] = {2}:bv[2] -> o3[t]:bv[2] = {3}:bv[2] && u[t] = o5[-1]:tau) }:tau }:tau)")
set(_before_start_running "G(o3[t]:bv[2] = 0 && o5[t]:tau = 1 && o6[t]:tau = this[t]:tau)")
add_repl_test(tau_constant_reads_before_start-driver_replaced
	"run 5 steps ${_before_start_running} && ${_before_start_driver}"
	"o3\\[4\\] := 3" NO_TRACE
	FAIL_REGEX "${_before_start_fail}|no update candidate was accepted"
	REQUIRES ltlsynt bv)
add_repl_test(tau_constant_reads_before_start-driver_replaced_pinned
	"run 5 steps ${_before_start_running} && ${_before_start_driver} && o7[4]:bv[1] = 0"
	"o3\\[4\\] := 3" NO_TRACE
	FAIL_REGEX "${_before_start_fail}|no update candidate was accepted"
	REQUIRES ltlsynt bv)
