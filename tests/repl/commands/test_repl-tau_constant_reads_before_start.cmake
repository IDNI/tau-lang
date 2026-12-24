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
# The zero test of a Tau constant is unrealizability with the inputs universal
# and the past chosen by the system: an input read at a fixed step before step
# 0 is a value the system chooses as well, on the safety pipeline and in the
# game alike.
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

# before_start_verdict_test(<name> <cmd> <verdict> <wrong>): as
# before_start_test, failing on the verdict <wrong> too
function(before_start_verdict_test name cmd verdict wrong)
	add_repl_test(tau_constant_reads_before_start-${name} "${cmd}"
		"%1: ${verdict}[\r\n]" NO_TRACE
		FAIL_REGEX "${_before_start_fail}|%1: ${wrong}[\r\n]"
		REQUIRES ltlsynt bv)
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
# The held copy of a fixed step before step 0 does not parse, and the answer
# was UNKNOWN. Here the system keeps o2 at the input read, so the constant is
# not 0.
before_start_test(input_or_input_before_start_copy
	"valid {always (i1[t]:bv[1] = 0) || always (o2[t]:bv[1] = i1[-1]:bv[1])}:tau = 0"
	F)
# The system has no say in i2, which the environment can set apart from any
# value of the input read before step 0: the constant is 0.
before_start_test(input_or_input_vs_input_before_start
	"valid {always (i1[t]:bv[1] = 0) || always (i2[t]:bv[1] = i1[-1]:bv[1])}:tau = 0"
	T)
# The system chooses the input read before step 0, as the past of the
# constant: it takes 0 and wins the first disjunct, whatever i2 does, so the
# constant is not 0. The game read the input as the environment's and gave 0.
before_start_verdict_test(input_before_start_or_input
	"valid {always (i1[-1]:bv[1] = 0) || always (i2[t]:bv[1] = 0)}:tau = 0"
	F T)
# The same choice on the safety pipeline, which read the input universally.
before_start_verdict_test(input_before_start_alone
	"valid {always (i1[-1]:bv[1] = 0)}:tau = 0"
	F T)
# An update text that reads the input of the step before its own: it is not
# 0, so an update with that text is not dropped as empty.
before_start_verdict_test(input_before_start_beside_output
	"valid {always (o2[t]:bv[1] = 1 && i1[-1]:bv[1] = 1)}:tau = 0"
	F T)
# Control on the safety pipeline: the system chooses the value before step 0
# but not i2, which the environment sets apart from it, so the constant is 0.
before_start_verdict_test(input_vs_input_before_start
	"valid {always (i2[t]:bv[1] = i1[-1]:bv[1])}:tau = 0"
	T F)
# The zero test of such a constant inside a decided formula keeps that
# reading: the constant is not 0, so the formula asks only that o3 stays 1,
# and it is realizable. The same constant given to realizable is decided as
# `!= 0` (it was refused as no specification): T, the same reading.
add_repl_test(tau_constant_reads_before_start-zero_test_inside_decided_term
	"realizable always (o3[t]:bv[1] = 1 && {always (o2[t]:bv[1] = 1 && i1[-1]:bv[1] = 1)}:tau != 0)"
	": T\n" NO_TRACE
	FAIL_REGEX "${_before_start_fail}|: F\n|not decided"
	REQUIRES ltlsynt bv)
add_repl_test(tau_constant_reads_before_start-same_constant_decided
	"realizable { always (o2[t]:bv[1] = 1 && i1[-1]:bv[1] = 1) }:tau"
	": T\n" NO_TRACE
	FAIL_REGEX ": F\n|no specification|programs play from step 0|ssertion|terminate called|Segmentation|Aborted"
	REQUIRES ltlsynt bv)
# An input and an output both read before step 0, in a disjunction that goes
# to the game. The game refused such a formula as unsupported, and the
# comparison with 0 stayed undecided. Both values are the system's: it takes
# 0 for the input (or for the output) and wins a disjunct, so the constant
# is not 0. `this` is an input as well.
before_start_verdict_test(input_before_start_or_output_before_start
	"valid {always (i1[-1]:bv[1] = 0) || always (o2[-2]:bv[1] = 0)}:tau = 0"
	F T)
before_start_verdict_test(this_before_start_or_output_before_start
	"valid {always (this[-1]:tau = 0) || always (o2[-2]:tau = 0)}:tau = 0"
	F T)
# The constant a self-revising run compares when its update template is
# `{ o2[0]:tau = o2[-2]:tau & this[-1]:tau }:tau`: the template holds with
# the past the system chooses, and o1 is the system's, so the constant is
# not 0. Each of its two paths reads `this`, so no path is decided alone:
# the realizability of the whole constant decides it.
before_start_verdict_test(update_template_reading_this_and_output
	"valid { always this[-1]:tau&o2[-2]:tau = o2[0]:tau && F o1[0]:bv[1] != 0 || always o1[0]:bv[1] = 0 && F this[-1]:tau&o2[-2]:tau != o2[0]:tau }:tau = 0"
	F T)
# Control: whatever values the system chooses before step 0, the environment
# sets i2 to 0 and then to 1, which keeps it equal to neither of them: the
# constant is 0.
before_start_verdict_test(input_vs_input_or_output_before_start
	"valid {always (i2[t]:bv[1] = i1[-1]:bv[1]) || always (i2[t]:bv[1] = o2[-1]:bv[1])}:tau = 0"
	T F)
# The disjunction over the input i2, one disjunct of which the system wins
# alone (o2 kept at 0), sends the formula to the game, which the invariant
# alone would not do. o1 cannot both equal the input read and change at every
# step, so the invariant fails at some step and the constant is 0. Read at
# step 0 only, it would hold and the answer would be wrong (not 0).
before_start_test(invariant_input_before_start
	"valid {(always (o1[t]:bv[1] = i1[-1]:bv[1] && o1[t]:bv[1] != o1[t-1]:bv[1])) && (always (i2[t]:bv[1] = 0) || always (o2[t]:bv[1] = 0))}:tau = 0"
	T)
# The same invariant without the change of o1 is kept by copying the input
# read, and the second disjunct is won by the system: the constant is not 0.
before_start_test(invariant_input_before_start_copy
	"valid {(always o1[t]:bv[1] = i1[-1]:bv[1]) && (always (i2[t]:bv[1] = 0) || always (o2[t]:bv[1] = 0))}:tau = 0"
	F)
# One value for o2[-1], read alone and against step t.
before_start_test(input_or_pinned_copy
	"valid {always (i1[t]:bv[1] = 0) || always (o2[-1]:bv[1] = 1 && o2[t]:bv[1] = o2[-1]:bv[1])}:tau = 0"
	F)
before_start_test(input_or_pinned_copy_contradiction
	"valid {always (i1[t]:bv[1] = 0) || always (o2[-1]:bv[1] = 1 && o2[t]:bv[1] = o2[-1]:bv[1] && o2[t]:bv[1] = 0)}:tau = 0"
	T)

# With an uninterpreted constant beside the read before step 0, the
# constant is decided value by value of <:c>, each as the literal of a set of
# programs. That literal was refused as one a program plays from step 0, and
# the check of each realizable value built the program of a game for a
# held copy of o2[-1], whose step constraint `[t = -1]` does not parse: Tau
# contradicted itself. At each value of <:c> the system chooses o2[-1] apart
# from it and keeps o2 there, so the constant is not 0.
add_repl_test(tau_constant_reads_before_start-input_or_copy_apart_from_constant
	"valid {always (i1[t]:bv[1] = 0) || always (o2[t]:bv[1] = o2[-1]:bv[1] && <:c>:bv[1] != o2[-1]:bv[1])}:tau = 0"
	"%1: F[\r\n]" NO_TRACE
	FAIL_REGEX "${_before_start_fail}|%1: T[\r\n]|contradicts itself|which no run plays"
	REQUIRES ltlsynt bv)
# Control: the environment sets i2 apart from any value chosen before step
# 0, whatever <:c> is, so the constant is 0.
before_start_verdict_test(input_or_input_apart_from_constant
	"valid {always (i1[t]:bv[1] = 0) || always (i2[t]:bv[1] = o2[-1]:bv[1] && <:c>:bv[1] != o2[-1]:bv[1])}:tau = 0"
	T F)
# The same formula was refused as the literal of a set of programs, which a
# program played from step 0. There is one value now, and in it a read before
# step 0 is a value the system chooses: as input_or_copy_apart_from_constant,
# it chooses o2[-1] apart from <:c>, so no value of <:c> makes it 0: F.
add_repl_test(tau_constant_reads_before_start-set_spelling_apart_from_constant
	"sat { always (i1[t]:bv[1] = 0) || always (o2[t]:bv[1] = o2[-1]:bv[1] && <:c>:bv[1] != o2[-1]:bv[1]) }:tau = 0"
	"%1: F[\r\n]" NO_TRACE
	FAIL_REGEX "%1: T|which no run plays|ssert|Segmentation|Aborted|contradicts itself"
	REQUIRES ltlsynt bv)

# A constant of type sbf has infinitely many values, so no value decides
# alone: the data game of the block, which holds <:c> rigid, gives the values
# of <:c> it has a program for. The game built a held copy of o2[-1], whose
# step constraint `[t = -1]` does not parse, and gave no condition. It reads
# o2[-1] as a value the system chooses before the play, as the realizability
# of the block does: the environment sets i1 apart from it unless <:c> is 0,
# so the block is empty at c = 1 and not at c = 0.
add_repl_test(tau_constant_reads_before_start-data_game_condition_infinite_constant
	"sat {always (i1[t]:sbf & <:c>:sbf = o2[-1]:sbf)}:tau != 0 && <:c>:sbf = 1"
	"%1: F[\r\n]" NO_TRACE
	FAIL_REGEX "${_before_start_fail}|%1: T[\r\n]|contradicts itself|which no run plays|Syntax Error"
	REQUIRES ltlsynt sbf)
add_repl_test(tau_constant_reads_before_start-data_game_condition_infinite_constant_met
	"sat {always (i1[t]:sbf & <:c>:sbf = o2[-1]:sbf)}:tau != 0 && <:c>:sbf = 0"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "${_before_start_fail}|%1: F[\r\n]|contradicts itself|which no run plays|Syntax Error"
	REQUIRES ltlsynt sbf)
# Control: the same block reading o2 one step back, which at step 0 is the
# value before step 0 the system chooses, keeps its answer.
add_repl_test(tau_constant_reads_before_start-data_game_condition_infinite_constant_relative
	"sat {always (i1[t]:sbf & <:c>:sbf = o2[t-1]:sbf)}:tau != 0 && <:c>:sbf = 1"
	"%1: F[\r\n]" NO_TRACE
	FAIL_REGEX "${_before_start_fail}|%1: T[\r\n]|contradicts itself"
	REQUIRES ltlsynt sbf)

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
	FAIL_REGEX "${_before_start_fail}|the update is not accepted"
	REQUIRES ltlsynt bv)
add_repl_test(tau_constant_reads_before_start-driver_replaced_pinned
	"run 5 steps ${_before_start_running} && ${_before_start_driver} && o7[4]:bv[1] = 0"
	"o3\\[4\\] := 3" NO_TRACE
	FAIL_REGEX "${_before_start_fail}|the update is not accepted"
	REQUIRES ltlsynt bv)

# A term of type tau is decided as `E != 0` by realizable, and run plays its
# set (both refused it before as no specification). The zero test of the
# constant reads a fixed step before step 0 as a value of the past the
# system chooses, so each is T, over
# infinite and finite traces alike, and with E in the formula. FLIPPED from
# the refusal; the literal "of a set of programs", anchored at step 0 and
# refused for its read before step 0, is the same value now.
# (the self-check says that no run plays such a read, beside the verdict)
set(_term_before_start_fail "no specification|programs play from step 0|: F\n|ssert|Segmentation|Aborted")
add_repl_test(tau_constant_reads_before_start-decided_term
	"realizable { always o2[t]:sbf = 1 && i1[-1]:sbf = 1 }:tau"
	": T\n" NO_TRACE
	FAIL_REGEX "${_term_before_start_fail}" REQUIRES sbf)
add_repl_test(tau_constant_reads_before_start-decided_term_over_finite_traces
	"realizable { always o2[t]:sbf = 1 && i1[-1]:sbf = 1 }:tau"
	": T\n" NO_TRACE ENV TAU_LTL_SEMANTICS=finite
	FAIL_REGEX "${_term_before_start_fail}" REQUIRES sbf)
add_repl_test(tau_constant_reads_before_start-decided_term_output
	"realizable { always o2[t]:sbf = o2[-1]:sbf }:tau"
	": T\n" NO_TRACE
	FAIL_REGEX "${_term_before_start_fail}" REQUIRES sbf)
# A program is asked for all pasts, a run begins at step 0: nobody plays the step before it.
add_multiline_repl_test(tau_constant_reads_before_start-run_of_term
	"i1\\[-1\\]:sbf is before step 0, which no run plays"
	STDIN "run 2 steps { always o2[t]:sbf = 1 && i1[-1]:sbf = 1 }:tau.\\n0\\n0\\nq\\n"
	FAIL_REGEX "o2\\[0\\] :=|ssert|Segmentation|Aborted" REQUIRES sbf)
# The input-free spelling: the system chooses o2[-1] = 1, so it is not 0
# (FLIPPED from the refusal).
add_repl_test(tau_constant_reads_before_start-input_free_value_floats
	"sat { always o2[-1]:sbf = 1 }:tau = 0"
	": F\n" NO_TRACE
	FAIL_REGEX "no specification|which no run plays|: T\n|ssert|Segmentation|Aborted" REQUIRES sbf)
# A specification stays anchored at step 0: the same read in a semantic
# operand is refused as before.
add_repl_test(tau_constant_reads_before_start-semantic_operand_stays_anchored
	"realizable -(always o2[t]:sbf = 1 && i1[-1]:sbf = 1)"
	"before step 0" NO_TRACE
	FAIL_REGEX ": [TF]\n|ssert|Segmentation|Aborted" REQUIRES sbf)

# A self-revising run whose update template reads `this` and o2 before its
# step 0. Before step 0 the run decides the comparisons of its constants; the
# game refused the template as unsupported, they stayed undecided, and the
# run stopped there as not executable. Input 2 at steps 1 and 3 issues the
# template, which sets o2[2] to the specification played at step 1; input 0
# at step 2 issues `o1[0] = 0`; inputs 1 and 3 are the all-ones value, which
# writes o2 to u.
# The values of the three runs below quote the running specification, which
# holds the values before it, and a check of a verdict on such a value plays
# them all again: the runs take seconds, the checks minutes, so they are off.
set(_before_start_word "G((i1[t]:bv[2] = 0 -> u[t] = { o1[0]:bv[1] = 0 }:tau) && (i1[t]:bv[2] = {1}:bv[2] -> u[t] = { o1[0]:bv[1] = 1 }:tau) && (i1[t]:bv[2] = {2}:bv[2] -> u[t] = { o2[0]:tau = o2[-2]:tau & this[-1]:tau }:tau) && (i1[t]:bv[2] = 1 -> u[t] = o2[t]:tau)) && o2[0]:tau = 1 && G(o3[t]:tau = this[t]:tau)")
add_multiline_repl_test(tau_constant_reads_before_start-word_replay
	"o2\\[0\\] := T[\r\n].*u\\[1\\] +:= always .*o2\\[2\\] := always .*u\\[4\\] +:= \\(\\{ always"
	STDIN "run 5 steps ${_before_start_word} .\\n1\\n2\\n0\\n2\\n3\\nq\\n"
	FAIL_REGEX "${_before_start_fail}|not executable|no update was performed"
	TIMEOUT 240 ENV TAU_LTL_SELF_CHECK_STEPS=0
	REQUIRES ltlsynt bv)

# The same template in a run whose other inputs set u to 0: the all-ones
# input 7 at step 0 (a bare 1 typed for an input is the number one) and input 4
# at step 4, after the template was issued at step 3.
set(_before_start_idle "G((i1[t]:bv[3] = 0 -> u[t] = { o1[0]:bv[1] = 0 }:tau) && (i1[t]:bv[3] = {1}:bv[3] -> u[t] = { o1[0]:bv[1] = 1 }:tau) && (i1[t]:bv[3] = {2}:bv[3] -> u[t] = { o2[0]:tau = o2[-2]:tau & this[-1]:tau }:tau) && (i1[t]:bv[3] = {3}:bv[3] -> u[t] = o2[t]:tau) && (i1[t]:bv[3] >= {4}:bv[3] -> u[t] = 0)) && o2[0]:tau = 1 && G(o3[t]:tau = this[t]:tau)")
add_multiline_repl_test(tau_constant_reads_before_start-word_replay_idle
	"u\\[0\\] +:= F[\r\n].*u\\[1\\] +:= always .*o2\\[2\\] := always .*u\\[3\\] +:= always .*u\\[4\\] +:= F[\r\n]"
	STDIN "run 5 steps ${_before_start_idle} .\\n7\\n2\\n0\\n2\\n4\\nq\\n"
	FAIL_REGEX "${_before_start_fail}|not executable|no update was performed"
	TIMEOUT 240 ENV TAU_LTL_SELF_CHECK_STEPS=0
	REQUIRES ltlsynt bv)

# The word run one step further, input 1 at step 5. Input 3 at step 4 sets u
# to o2[4], the `&` of the specification played at step 2 and the one played
# at step 3, which share every clause, and the revision conjoins that update
# with the clauses the running specification keeps. The value is written as the
# intersection it is, `({ ... }:tau & { ... }:tau)`. Each shared clause is
# kept once: held three times, the zero test of the `this` constant at
# step 5 expanded its paths over three times the clauses and took minutes.
# The five steps of tau_constant_reads_before_start-word_replay keep their
# answer.
add_multiline_repl_test(tau_constant_reads_before_start-word_replay_step5
	"u\\[4\\] +:= \\(\\{ always .*o3\\[5\\] := always"
	STDIN "run 6 steps ${_before_start_word} .\\n1\\n2\\n0\\n2\\n3\\n1\\nq\\n"
	FAIL_REGEX "${_before_start_fail}|not executable|no update was performed"
	TIMEOUT 120 ENV TAU_LTL_SELF_CHECK_STEPS=0
	REQUIRES ltlsynt bv)

# A read before step 0 that makes no difference to its statement: whatever
# `o1[-1]` is, `(o1[0] = 1 && o1[-1] = 1) || o1[0] = 1` asks o1[0] = 1. The
# constant is its normal form, and an equality of the two agrees with `<=`
# taken both ways.
foreach(_type "sbf" "bv[1]")
	string(REGEX REPLACE "[^a-z]" "" _name "${_type}")
	set(_plain "{always o1[t]:${_type} = 1}:tau")
	set(_absorbed "{always ((o1[t]:${_type} = 1 && o1[t-1]:${_type} = 1) || o1[t]:${_type} = 1)}:tau")
	before_start_verdict_test(absorbed_read_equal_${_name}
		"valid ${_absorbed} = ${_plain}" T F)
	before_start_verdict_test(absorbed_read_below_${_name}
		"valid ${_absorbed} <= ${_plain}" T F)
	before_start_verdict_test(absorbed_read_above_${_name}
		"valid ${_plain} <= ${_absorbed}" T F)
endforeach()
set(_plain "{always o1[t]:sbf = 1}:tau")
set(_absorbed "{always ((o1[t]:sbf = 1 && o1[t-1]:sbf = 1) || o1[t]:sbf = 1)}:tau")
before_start_verdict_test(absorbed_read_difference
	"realizable ${_absorbed} & ${_plain}'" F T)
before_start_verdict_test(absorbed_read_first_step
	"realizable ${_absorbed} & {o1[0]:sbf = 0}:tau" F T)
before_start_verdict_test(absorbed_read_union
	"valid ${_absorbed} | {F}:tau = ${_plain}" T F)
before_start_verdict_test(absorbed_read_two_back
	"valid {always ((o1[t]:sbf = 1 && o1[t-2]:sbf = 1) || o1[t]:sbf = 1)}:tau = ${_absorbed}"
	T F)
before_start_verdict_test(absorbed_read_sometimes
	"valid {sometimes ((o1[t]:sbf = 1 || o1[t-1]:sbf = 1) && o1[t]:sbf = 1)}:tau = {sometimes o1[t]:sbf = 1}:tau"
	T F)
before_start_verdict_test(distributed_read
	"valid {always ((o1[t]:sbf = 1 && o1[t-1]:sbf = 1) || o2[t]:sbf = 1)}:tau = {always ((o1[t]:sbf = 1 || o2[t]:sbf = 1) && (o1[t-1]:sbf = 1 || o2[t]:sbf = 1))}:tau"
	T F)
# The self-check, which the tests switch on, plays a verdict and corrects this
# one: without it, as a user has it, the equality was F.
add_repl_test(tau_constant_reads_before_start-absorbed_read_sometimes_unchecked
	"valid {sometimes ((o1[t]:sbf = 1 || o1[t-1]:sbf = 1) && o1[t]:sbf = 1)}:tau = {sometimes o1[t]:sbf = 1}:tau"
	"%1: T[\r\n]" NO_TRACE ENV TAU_LTL_SELF_CHECK_STEPS=0
	FAIL_REGEX "${_before_start_fail}|%1: F[\r\n]" REQUIRES ltlsynt)
# `=` is decided as the two `<=`, side by side, and so is an empty union. A meet of
# two complements is not taken apart: a program can leave the two sets on two
# different inputs.
before_start_verdict_test(union_in_the_other_order
	"valid ({always o1[t]:sbf = 1}:tau | {always o2[t]:sbf = 1}:tau) = ({always o2[t]:sbf = 1}:tau | {always o1[t]:sbf = 1}:tau)"
	T F)
before_start_verdict_test(union_and_one_side_differ
	"valid ({always o1[t]:sbf = 1}:tau | {always o2[t]:sbf = 1}:tau) = {always o1[t]:sbf = 1}:tau"
	F T)
before_start_verdict_test(two_complements_are_not_empty
	"valid ({o1[0]:sbf = 1}:tau' & {o1[0]:sbf != 1}:tau') = 0" F T)
# it does not start a step later
before_start_verdict_test(absorbed_read_no_later_start
	"valid ${_absorbed} = {always ([t < 1] || o1[t]:sbf = 1)}:tau" F T)
# controls: a read that makes a difference, and one a constraint covers
before_start_verdict_test(absorbed_read_control_differs
	"valid {always (o1[t]:sbf = 1 || o1[t-1]:sbf = 1)}:tau = ${_plain}" F T)
before_start_verdict_test(absorbed_read_control_covered
	"valid {always ([t < 1] || o1[t-1]:sbf = 1)}:tau = ${_plain}" T F)

# The update stream holds the normal form of the update, and the check of the
# step compares it with the input as written. Calling the two different, the
# run ended at step 0 with "No solution found".
add_multiline_repl_test(tau_constant_reads_before_start-absorbed_read_update
	"o2\\[0\\] := 1.*o2\\[1\\] := 1.*o2\\[2\\] := 1"
	STDIN "run 3 steps (always u[t] = i1[t]) && (always (i2[t]:sbf = 0 -> o1[t]:sbf = 1)) && (always o2[t]:sbf = i2[t]:sbf)\\nalways (o2[t]:sbf = 1 || (o2[t]:sbf = 1 && o2[t-1]:sbf = 0))\\n1\\nF\\n1\\nF\\n1\\nq\\n"
	FAIL_REGEX "${_before_start_fail}|No solution|not executable|no update was performed"
	TIMEOUT 60 REQUIRES bv)

# Two literals that say the same at every step, whatever was before step 0, are
# one literal of a term, however each is written: `=` and `<=` hold both ways for a
# constant and itself written otherwise. Without the self-check, as a user has it.
# same_statement_test(<name> <cmd> <verdict> <wrong>)
function(same_statement_test name cmd verdict wrong)
	add_repl_test(tau_constant_reads_before_start-same_statement_${name} "${cmd}"
		"%1: ${verdict}[\r\n]" NO_TRACE ENV TAU_LTL_SELF_CHECK_STEPS=0
		FAIL_REGEX "${_before_start_fail}|%1: ${wrong}[\r\n]"
		REQUIRES ltlsynt bv)
endfunction()
set(_d "((o1[t]:sbf = 1 && o1[t-1]:sbf = 1) || o2[t]:sbf = 1)")
set(_c "((o1[t]:sbf = 1 || o2[t]:sbf = 1) && (o1[t-1]:sbf = 1 || o2[t]:sbf = 1))")
set(_D "{always ${_d}}:tau")
set(_C "{always ${_c}}:tau")
same_statement_test(equal "valid ${_D} = ${_C}" T F)
same_statement_test(difference_of_a_complement "valid (${_D}' ^ ${_C}) = 1" T F)
same_statement_test(complement_of_a_meet
	"valid ((${_D} & ${_C}')' & (${_D}' & ${_C})')' = 0" T F)
same_statement_test(both_or_neither
	"valid ((${_D} & ${_C}) | (${_D}' & ${_C}')) = 1" T F)
# with an uninterpreted constant, for all its values or for none
foreach(_u "c" "d")
	set(_D_${_u} "{always (${_d} && o3[t]:sbf = <:${_u}>:sbf)}:tau")
	set(_C_${_u} "{always (${_c} && o3[t]:sbf = <:${_u}>:sbf)}:tau")
endforeach()
same_statement_test(constant_equal "valid ${_D_c} = ${_C_c}" T F)
same_statement_test(constant_below "valid ${_D_c} <= ${_C_c}" T F)
same_statement_test(constant_above "valid ${_C_c} <= ${_D_c}" T F)
same_statement_test(constant_difference_of_a_complement
	"valid (${_D_c}' ^ ${_C_c}) = 1" T F)
same_statement_test(other_constant_differs "valid ${_D_c} = ${_C_d}" F T)
# unions and a complement, each side written otherwise
set(_a "({always (o1[t-2]:bv[1] = 1)}:tau | {always ((o1[t]:bv[1] = 0) && ((o2[t]:bv[1] = 1) || (o1[t-1]:bv[1] = 0)))}:tau)")
set(_b "({always ((((o1[t]:bv[1] = 0) && ((o2[t]:bv[1] = 1) || (o1[t-1]:bv[1] = 0))) || (o1[t]:bv[1] = o2[t-1]:bv[1])) && (((o1[t]:bv[1] = 0) && ((o2[t]:bv[1] = 1) || (o1[t-1]:bv[1] = 0))) || (!(o1[t]:bv[1] = o2[t-1]:bv[1]))))}:tau | {always ((o1[t-2]:bv[1] = 1) && ((o1[t-2]:bv[1] = 1) || ((o1[t-1]:bv[1] = 0) || (o1[t-1]:bv[1] = o2[t-1]:bv[1]))))}:tau)")
same_statement_test(union_always_below "valid ${_a} <= ${_b}" T F)
same_statement_test(union_always_above "valid ${_b} <= ${_a}" T F)
same_statement_test(union_always_equal "valid ${_a} = ${_b}" T F)
set(_a "({sometimes ((o1[t]:bv[1] = o1[t-1]:bv[1]) || (o1[t]:bv[1] = o1[t-1]:bv[1]))}:tau | {sometimes (((o1[t-1]:bv[1] = 0) || (o1[t-1]:bv[1] = 1)) && ((o1[t]:bv[1] = 0) && (o1[t]:bv[1] = 0)))}:tau)")
set(_b "({sometimes (((((o1[t-1]:bv[1] = 0) || (o1[t-1]:bv[1] = 1)) && ((o1[t]:bv[1] = 0) && (o1[t]:bv[1] = 0))) && ((o2[t-1]:bv[1] = o3[t]:bv[1]) && (o2[t-1]:bv[1] = o3[t-1]:bv[1]))) || ((((o1[t-1]:bv[1] = 0) || (o1[t-1]:bv[1] = 1)) && ((o1[t]:bv[1] = 0) && (o1[t]:bv[1] = 0))) && (!((o2[t-1]:bv[1] = o3[t]:bv[1]) && (o3[t]:bv[1] = o3[t-1]:bv[1])))))}:tau | {sometimes (((o1[t]:bv[1] = o1[t-1]:bv[1]) || (o1[t]:bv[1] = o1[t-1]:bv[1])) || (((o1[t]:bv[1] = o1[t-1]:bv[1]) || (o1[t]:bv[1] = o1[t-1]:bv[1])) && ((o1[t-1]:bv[1] = 0) || (o1[t]:bv[1] = o3[t-1]:bv[1]))))}:tau)")
same_statement_test(union_sometimes_below "valid ${_a} <= ${_b}" T F)
same_statement_test(union_sometimes_above "valid ${_b} <= ${_a}" T F)
same_statement_test(union_sometimes_equal "valid ${_a} = ${_b}" T F)
set(_a "({sometimes (o2[t]:bv[1] = 1)}:tau)'")
set(_b "({sometimes (((o2[t]:bv[1] = 1) && (o1[t-2]:bv[1] = 0)) || ((o2[t]:bv[1] = 1) && (!(o1[t-2]:bv[1] = 0))))}:tau)'")
same_statement_test(complement_sometimes_below "valid ${_a} <= ${_b}" T F)
same_statement_test(complement_sometimes_above "valid ${_b} <= ${_a}" T F)
same_statement_test(complement_sometimes_equal "valid ${_a} = ${_b}" T F)
# A meet is below another one written otherwise when it is below each side, and
# there the one statement only implies the other.
set(_a "({always (o1[t-1]:sbf = 1)}:tau & {always ((o2[t]:sbf = o1[t-2]:sbf) && ((o2[t]:sbf = o2[t-2]:sbf) || (o1[t]:sbf = o3[t-1]:sbf)))}:tau)")
set(_b "({always ((((o2[t]:sbf = o2[t-2]:sbf) || (o1[t]:sbf = o3[t-1]:sbf)) && (((o2[t]:sbf = o2[t-2]:sbf) || (o1[t]:sbf = o3[t-1]:sbf)) || ((o2[t-1]:sbf = o2[t-1]:sbf) && (o1[t]:sbf = o3[t-1]:sbf)))) && ((o2[t]:sbf = o1[t-2]:sbf) || ((o2[t]:sbf = o1[t-2]:sbf) && (o1[t-1]:sbf = 1))))}:tau & {always (((o1[t-1]:sbf = 1) || (o2[t]:sbf = 0)) && ((o1[t-1]:sbf = 1) || (!(o2[t]:sbf = 0))))}:tau)")
same_statement_test(meet_below "valid ${_a} <= ${_b}" T F)
same_statement_test(meet_above "valid ${_b} <= ${_a}" T F)
same_statement_test(meet_equal "valid ${_a} = ${_b}" T F)
set(_a "({always (o2[t-1]:sbf = o2[t-2]:sbf)}:tau & {always ((o2[t-1]:sbf = 0) || ((o1[t]:sbf = 1) || (o1[t-1]:sbf = 0)))}:tau)")
set(_b "({always (((o2[t-1]:sbf = 0) && ((o2[t-1]:sbf = 0) || (o2[t]:sbf = o2[t-1]:sbf))) || ((((o1[t]:sbf = 1) || (o1[t-1]:sbf = 0)) && ((o1[t-1]:sbf = o2[t-1]:sbf) && (o1[t-1]:sbf = o1[t-2]:sbf))) || (((o1[t]:sbf = 1) || (o1[t-1]:sbf = 0)) && (!((o1[t-1]:sbf = o2[t-1]:sbf) && (o2[t-1]:sbf = o1[t-2]:sbf))))))}:tau & {always ((o2[t-1]:sbf = o2[t-2]:sbf) || ((o2[t-1]:sbf = o2[t-2]:sbf) && (o2[t-2]:sbf = o3[t-2]:sbf)))}:tau)")
same_statement_test(meet_guarded_below "valid ${_a} <= ${_b}" T F)
same_statement_test(meet_guarded_above "valid ${_b} <= ${_a}" T F)
same_statement_test(meet_guarded_equal "valid ${_a} = ${_b}" T F)
set(_follows "{always (o1[t]:sbf = o1[t-1]:sbf && (o2[t]:sbf = 1 || o1[t]:sbf = o1[t-1]:sbf'))}:tau")
set(_keeps "{always (o1[t]:sbf = o1[t-1]:sbf || o3[t]:sbf = 1)}:tau")
same_statement_test(implied "valid ${_follows} <= ${_keeps}" T F)
same_statement_test(implied_not_back "valid ${_keeps} <= ${_follows}" F T)
same_statement_test(implied_sometimes
	"valid ${_follows} <= {sometimes (o1[t]:sbf = o1[t-1]:sbf || o3[t]:sbf = 1)}:tau" T F)
# A constant that joins a `sometimes` and an `always` is compared statement by
# statement.
set(_a "({sometimes (((o2[t-1]:bv[1] = 0) || (o2[t]:bv[1] = 1)) && ((o2[t]:bv[1] = 0) || (o1[t-1]:bv[1] = o1[t-2]:bv[1])))}:tau & {always (((o1[t-1]:bv[1] = o1[t-2]:bv[1]) || (o1[t]:bv[1] = 0)) && ((o1[t-1]:bv[1] = o1[t]:bv[1]) && (o1[t]:bv[1] = o3[t]:bv[1])))}:tau)")
set(_b "({sometimes (((o2[t-1]:bv[1] = 0) || (o2[t]:bv[1] = 1)) && ((o1[t-1]:bv[1] = o1[t-2]:bv[1]) || (o2[t]:bv[1] = 0)))}:tau & {always (((((o1[t-1]:bv[1] = o1[t-2]:bv[1]) || (o1[t]:bv[1] = 0)) && ((o1[t-1]:bv[1] = o1[t]:bv[1]) && (o1[t]:bv[1] = o3[t]:bv[1]))) && (o2[t-1]:bv[1] = 0)) || ((((o1[t-1]:bv[1] = o1[t-2]:bv[1]) || (o1[t]:bv[1] = 0)) && ((o1[t-1]:bv[1] = o1[t]:bv[1]) && (o1[t]:bv[1] = o3[t]:bv[1]))) && (!(o2[t-1]:bv[1] = 0))))}:tau)")
same_statement_test(joined_1_below "valid ${_a} <= ${_b}" T F)
same_statement_test(joined_1_above "valid ${_b} <= ${_a}" T F)
same_statement_test(joined_1_equal "valid ${_a} = ${_b}" T F)
set(_a "({sometimes (((o1[t-2]:bv[1] = 0) && (o2[t]:bv[1] = 0)) || (o1[t-2]:bv[1] = o3[t-1]:bv[1]))}:tau & {always ((o1[t-1]:bv[1] = 1) || ((o2[t-2]:bv[1] = 1) && (o1[t-1]:bv[1] = o3[t-1]:bv[1])))}:tau)")
set(_b "({sometimes ((((o1[t-2]:bv[1] = 0) && (o2[t]:bv[1] = 0)) || (o1[t-2]:bv[1] = o3[t-1]:bv[1])) && ((((o1[t-2]:bv[1] = 0) && (o2[t]:bv[1] = 0)) || (o1[t-2]:bv[1] = o3[t-1]:bv[1])) || ((o2[t]:bv[1] = 0) || (o1[t]:bv[1] = o2[t-1]:bv[1]))))}:tau & {always (((o1[t-1]:bv[1] = 1) || (o2[t-2]:bv[1] = 1)) && ((o1[t-1]:bv[1] = 1) || (o1[t-1]:bv[1] = o3[t-1]:bv[1])))}:tau)")
same_statement_test(joined_2_below "valid ${_a} <= ${_b}" T F)
same_statement_test(joined_2_above "valid ${_b} <= ${_a}" T F)
same_statement_test(joined_2_equal "valid ${_a} = ${_b}" T F)
set(_a "({sometimes (((o1[t]:sbf = 1) || (o2[t]:sbf = 1)) && ((o1[t-1]:sbf = o2[t-2]:sbf) || (o1[t]:sbf = 1)))}:tau & {always ((o1[t-2]:sbf = 1) && ((o2[t]:sbf = 0) && (o1[t-1]:sbf = 1)))}:tau)")
set(_b "({sometimes (((((o1[t]:sbf = 1) || (o2[t]:sbf = 1)) && ((o1[t-1]:sbf = o2[t-2]:sbf) || (o1[t]:sbf = 1))) && ((o2[t-1]:sbf = o2[t]:sbf) && (o2[t-1]:sbf = 1))) || ((((o1[t]:sbf = 1) || (o2[t]:sbf = 1)) && ((o1[t-1]:sbf = o2[t-2]:sbf) || (o1[t]:sbf = 1))) && (!((o2[t-1]:sbf = o2[t]:sbf) && (o2[t]:sbf = 1)))))}:tau & {always (((((o2[t]:sbf = 0) && (o1[t-1]:sbf = 1)) || (o1[t]:sbf = 0)) && (((o2[t]:sbf = 0) && (o1[t-1]:sbf = 1)) || (!(o1[t]:sbf = 0)))) && ((o1[t-2]:sbf = 1) && ((o1[t-2]:sbf = 1) || ((o2[t]:sbf = 1) && (o1[t-2]:sbf = o1[t-1]:sbf)))))}:tau)")
same_statement_test(joined_3_below "valid ${_a} <= ${_b}" T F)
same_statement_test(joined_3_above "valid ${_b} <= ${_a}" T F)
same_statement_test(joined_3_equal "valid ${_a} = ${_b}" T F)
same_statement_test(joined_other_sometimes
	"valid {(sometimes o1[t]:sbf = o1[t-1]:sbf) && (always o2[t]:sbf = o2[t-1]:sbf)}:tau = {(sometimes o1[t]:sbf = o3[t-1]:sbf) && (always o2[t]:sbf = o2[t-1]:sbf)}:tau" F T)
# A conjunct with a time constraint or a past operator is not compared, and
# stands beside those that are.
set(_v "(o1[t]:bv[1] = 0 && (o2[t]:bv[1] = 1 || o1[t-1]:bv[1] = 0))")
set(_u "((${_v} || o1[t]:bv[1] = o2[t-1]:bv[1]) && (${_v} || !(o1[t]:bv[1] = o2[t-1]:bv[1])))")
set(_guard "([t > 0] -> o3[t]:bv[1] = o3[t-1]:bv[1])")
set(_past "(o3[t]:bv[1] = 1 || (o3[t]:bv[1] = 0) S (o4[t]:bv[1] = 1))")
same_statement_test(beside_a_guard
	"valid ({always ${_u}}:tau & {always ${_guard}}:tau) = ({always ${_v}}:tau & {always ${_guard}}:tau)" T F)
same_statement_test(with_a_guard
	"valid {always (${_u} && ${_guard})}:tau = {always (${_v} && ${_guard})}:tau" T F)
same_statement_test(beside_a_past_operator
	"valid ({always ${_u}}:tau & {always ${_past}}:tau) = ({always ${_v}}:tau & {always ${_past}}:tau)" T F)
same_statement_test(beside_another_guard
	"valid ({always ${_u}}:tau & {always ${_guard}}:tau) = ({always ${_v}}:tau & {always ([t > 0] -> o3[t]:bv[1] = o4[t-1]:bv[1])}:tau)" F T)
# x below b stays so beside any c: the meet of x and c is one constant of two
# statements, and x was not seen in it.
set(_s "(o1[t-1]:bv[1] = 1 || o2[t]:bv[1] = 1)")
set(_x "{sometimes ${_s}}:tau")
set(_w "{sometimes ((${_s} && o2[t-1]:bv[1] = 0) || (${_s} && o2[t-1]:bv[1] != 0))}:tau")
same_statement_test(alone "valid ${_x} <= ${_w}" T F)
same_statement_test(beside_a_constant_output
	"valid (${_x} & {always o3[t]:bv[1] = 1}:tau) <= ${_w}" T F)
same_statement_test(beside_a_look_back
	"valid (${_x} & {always o1[t]:bv[1] = o1[t-1]:bv[1]}:tau) <= ${_w}" T F)
same_statement_test(beside_not_the_same
	"valid (${_x} & {always o3[t]:bv[1] = 1}:tau) <= {sometimes (${_s} && o2[t-1]:bv[1] = 0)}:tau" F T)
# A union of statements inside a constant is compared side by side, in any
# order and as the normal form distributes it.
set(_f "o1[t]:bv[1] = o1[t-1]:bv[1]")
set(_f2 "((${_f} || o1[t]:bv[1] = o2[t-1]:bv[1]) && (${_f} || !(o1[t]:bv[1] = o2[t-1]:bv[1])))")
set(_g "(o1[t-1]:bv[1] = 1 || o2[t]:bv[1] = 1)")
set(_g2 "((${_g} || o1[t]:bv[1] = o2[t-1]:bv[1]) && (${_g} || !(o1[t]:bv[1] = o2[t-1]:bv[1])))")
set(_a "{((always ${_g}) || (sometimes ${_f})) && (always ${_v})}:tau")
set(_b "{((sometimes ${_f2}) || (always ${_g2})) && (always ${_u})}:tau")
set(_c "{((always ${_g}) && (always ${_u})) || ((sometimes ${_f2}) && (always ${_v}))}:tau")
same_statement_test(union_rewritten "valid ${_a} = ${_b}" T F)
same_statement_test(union_rewritten_below "valid ${_a} <= ${_b}" T F)
same_statement_test(union_rewritten_above "valid ${_b} <= ${_a}" T F)
same_statement_test(union_distributed_below "valid ${_a} <= ${_c}" T F)
same_statement_test(union_distributed_above "valid ${_c} <= ${_a}" T F)
# Three unions against the eight intersections they distribute to: a side that
# fits as it is comes first, as distributing the other way takes steps without end.
set(_three "{((always ((o1[t-1]:bv[1] = 1) || (o2[t]:bv[1] = 1))) || (sometimes (o1[t]:bv[1] = o1[t-1]:bv[1]))) && ((always ((o3[t-1]:bv[1] = 1) || (o4[t]:bv[1] = 1))) || (sometimes (o3[t]:bv[1] = o3[t-1]:bv[1]))) && ((always ((o5[t-1]:bv[1] = 1) || (o6[t]:bv[1] = 1))) || (sometimes (o5[t]:bv[1] = o5[t-1]:bv[1])))}:tau")
set(_eight "{((always ((((o1[t-1]:bv[1] = 1) || (o2[t]:bv[1] = 1)) || (o1[t]:bv[1] = o2[t-1]:bv[1])) && (((o1[t-1]:bv[1] = 1) || (o2[t]:bv[1] = 1)) || !(o1[t]:bv[1] = o2[t-1]:bv[1])))) && (always ((((o3[t-1]:bv[1] = 1) || (o4[t]:bv[1] = 1)) || (o1[t]:bv[1] = o2[t-1]:bv[1])) && (((o3[t-1]:bv[1] = 1) || (o4[t]:bv[1] = 1)) || !(o1[t]:bv[1] = o2[t-1]:bv[1])))) && (always ((((o5[t-1]:bv[1] = 1) || (o6[t]:bv[1] = 1)) || (o1[t]:bv[1] = o2[t-1]:bv[1])) && (((o5[t-1]:bv[1] = 1) || (o6[t]:bv[1] = 1)) || !(o1[t]:bv[1] = o2[t-1]:bv[1]))))) || ((always ((((o1[t-1]:bv[1] = 1) || (o2[t]:bv[1] = 1)) || (o1[t]:bv[1] = o2[t-1]:bv[1])) && (((o1[t-1]:bv[1] = 1) || (o2[t]:bv[1] = 1)) || !(o1[t]:bv[1] = o2[t-1]:bv[1])))) && (always ((((o3[t-1]:bv[1] = 1) || (o4[t]:bv[1] = 1)) || (o1[t]:bv[1] = o2[t-1]:bv[1])) && (((o3[t-1]:bv[1] = 1) || (o4[t]:bv[1] = 1)) || !(o1[t]:bv[1] = o2[t-1]:bv[1])))) && (sometimes (((o5[t]:bv[1] = o5[t-1]:bv[1]) || (o1[t]:bv[1] = o2[t-1]:bv[1])) && ((o5[t]:bv[1] = o5[t-1]:bv[1]) || !(o1[t]:bv[1] = o2[t-1]:bv[1]))))) || ((always ((((o1[t-1]:bv[1] = 1) || (o2[t]:bv[1] = 1)) || (o1[t]:bv[1] = o2[t-1]:bv[1])) && (((o1[t-1]:bv[1] = 1) || (o2[t]:bv[1] = 1)) || !(o1[t]:bv[1] = o2[t-1]:bv[1])))) && (sometimes (((o3[t]:bv[1] = o3[t-1]:bv[1]) || (o1[t]:bv[1] = o2[t-1]:bv[1])) && ((o3[t]:bv[1] = o3[t-1]:bv[1]) || !(o1[t]:bv[1] = o2[t-1]:bv[1])))) && (always ((((o5[t-1]:bv[1] = 1) || (o6[t]:bv[1] = 1)) || (o1[t]:bv[1] = o2[t-1]:bv[1])) && (((o5[t-1]:bv[1] = 1) || (o6[t]:bv[1] = 1)) || !(o1[t]:bv[1] = o2[t-1]:bv[1]))))) || ((always ((((o1[t-1]:bv[1] = 1) || (o2[t]:bv[1] = 1)) || (o1[t]:bv[1] = o2[t-1]:bv[1])) && (((o1[t-1]:bv[1] = 1) || (o2[t]:bv[1] = 1)) || !(o1[t]:bv[1] = o2[t-1]:bv[1])))) && (sometimes (((o3[t]:bv[1] = o3[t-1]:bv[1]) || (o1[t]:bv[1] = o2[t-1]:bv[1])) && ((o3[t]:bv[1] = o3[t-1]:bv[1]) || !(o1[t]:bv[1] = o2[t-1]:bv[1])))) && (sometimes (((o5[t]:bv[1] = o5[t-1]:bv[1]) || (o1[t]:bv[1] = o2[t-1]:bv[1])) && ((o5[t]:bv[1] = o5[t-1]:bv[1]) || !(o1[t]:bv[1] = o2[t-1]:bv[1]))))) || ((sometimes (((o1[t]:bv[1] = o1[t-1]:bv[1]) || (o1[t]:bv[1] = o2[t-1]:bv[1])) && ((o1[t]:bv[1] = o1[t-1]:bv[1]) || !(o1[t]:bv[1] = o2[t-1]:bv[1])))) && (always ((((o3[t-1]:bv[1] = 1) || (o4[t]:bv[1] = 1)) || (o1[t]:bv[1] = o2[t-1]:bv[1])) && (((o3[t-1]:bv[1] = 1) || (o4[t]:bv[1] = 1)) || !(o1[t]:bv[1] = o2[t-1]:bv[1])))) && (always ((((o5[t-1]:bv[1] = 1) || (o6[t]:bv[1] = 1)) || (o1[t]:bv[1] = o2[t-1]:bv[1])) && (((o5[t-1]:bv[1] = 1) || (o6[t]:bv[1] = 1)) || !(o1[t]:bv[1] = o2[t-1]:bv[1]))))) || ((sometimes (((o1[t]:bv[1] = o1[t-1]:bv[1]) || (o1[t]:bv[1] = o2[t-1]:bv[1])) && ((o1[t]:bv[1] = o1[t-1]:bv[1]) || !(o1[t]:bv[1] = o2[t-1]:bv[1])))) && (always ((((o3[t-1]:bv[1] = 1) || (o4[t]:bv[1] = 1)) || (o1[t]:bv[1] = o2[t-1]:bv[1])) && (((o3[t-1]:bv[1] = 1) || (o4[t]:bv[1] = 1)) || !(o1[t]:bv[1] = o2[t-1]:bv[1])))) && (sometimes (((o5[t]:bv[1] = o5[t-1]:bv[1]) || (o1[t]:bv[1] = o2[t-1]:bv[1])) && ((o5[t]:bv[1] = o5[t-1]:bv[1]) || !(o1[t]:bv[1] = o2[t-1]:bv[1]))))) || ((sometimes (((o1[t]:bv[1] = o1[t-1]:bv[1]) || (o1[t]:bv[1] = o2[t-1]:bv[1])) && ((o1[t]:bv[1] = o1[t-1]:bv[1]) || !(o1[t]:bv[1] = o2[t-1]:bv[1])))) && (sometimes (((o3[t]:bv[1] = o3[t-1]:bv[1]) || (o1[t]:bv[1] = o2[t-1]:bv[1])) && ((o3[t]:bv[1] = o3[t-1]:bv[1]) || !(o1[t]:bv[1] = o2[t-1]:bv[1])))) && (always ((((o5[t-1]:bv[1] = 1) || (o6[t]:bv[1] = 1)) || (o1[t]:bv[1] = o2[t-1]:bv[1])) && (((o5[t-1]:bv[1] = 1) || (o6[t]:bv[1] = 1)) || !(o1[t]:bv[1] = o2[t-1]:bv[1]))))) || ((sometimes (((o1[t]:bv[1] = o1[t-1]:bv[1]) || (o1[t]:bv[1] = o2[t-1]:bv[1])) && ((o1[t]:bv[1] = o1[t-1]:bv[1]) || !(o1[t]:bv[1] = o2[t-1]:bv[1])))) && (sometimes (((o3[t]:bv[1] = o3[t-1]:bv[1]) || (o1[t]:bv[1] = o2[t-1]:bv[1])) && ((o3[t]:bv[1] = o3[t-1]:bv[1]) || !(o1[t]:bv[1] = o2[t-1]:bv[1])))) && (sometimes (((o5[t]:bv[1] = o5[t-1]:bv[1]) || (o1[t]:bv[1] = o2[t-1]:bv[1])) && ((o5[t]:bv[1] = o5[t-1]:bv[1]) || !(o1[t]:bv[1] = o2[t-1]:bv[1])))))}:tau")
foreach(_q "${_three} <= ${_eight}" "${_eight} <= ${_three}")
	string(MD5 _n "${_q}")
	string(SUBSTRING "${_n}" 0 6 _n)
	add_repl_test(tau_constant_reads_before_start-same_statement_three_unions_${_n}
		"valid ${_q}" "%1: T[\r\n]" NO_TRACE
		ENV TAU_LTL_SELF_CHECK_STEPS=0 TIMEOUT 15
		FAIL_REGEX "${_before_start_fail}|%1: F[\r\n]" REQUIRES ltlsynt bv)
endforeach()
# Unions of two statements lie below their intersections, one statement of each. How
# that is written says nothing: in which order, in one constant or in one for each
# union, as `<=` or as an empty meet, with the intersections put together in part. A
# program in all the unions and outside the other side has a trace that is so too.
foreach(_n 3 6)
	set(_unions "")
	set(_swapped "")
	set(_others "")
	set(_meets "")
	foreach(_i RANGE 1 ${_n})
		math(EXPR _a "2 * ${_i} - 1")
		math(EXPR _b "2 * ${_i}")
		set(_g "(always (o${_a}[t-1]:bv[1] = 1 || o${_b}[t]:bv[1] = 1))")
		set(_s "(sometimes o${_a}[t]:bv[1] = o${_a}[t-1]:bv[1])")
		list(APPEND _unions "(${_g} || ${_s})")
		list(APPEND _swapped "((sometimes o${_a}[t-1]:bv[1] = o${_a}[t]:bv[1]) || (always (o${_b}[t]:bv[1] = 1 || o${_a}[t-1]:bv[1] = 1)))")
		if(_i EQUAL 1)
			set(_meets "${_g}" "${_s}")
			set(_g1 "${_g}")
			set(_s1 "${_s}")
		else()
			list(APPEND _others "(${_g} || ${_s})")
			set(_longer "")
			foreach(_m IN LISTS _meets)
				list(APPEND _longer "${_m} && ${_g}" "${_m} && ${_s}")
			endforeach()
			set(_meets "${_longer}")
		endif()
	endforeach()
	list(JOIN _unions " && " _all)
	list(JOIN _swapped " && " _all_swapped)
	list(JOIN _unions "}:tau & {" _each)
	list(JOIN _others " && " _rest)
	list(JOIN _meets ") || (" _below)
	set(_backwards "${_unions}")
	list(REVERSE _backwards)
	list(JOIN _backwards " && " _all_backwards)
	set(_backwards "${_meets}")
	list(REVERSE _backwards)
	list(JOIN _backwards ") || (" _below_backwards)
	set(_x "{${_all}}:tau")
	set(_y "{(${_below})}:tau")
	foreach(_q
		"as_written|${_x} <= ${_y}"
		"unions_backwards|{${_all_backwards}}:tau <= ${_y}"
		"intersections_backwards|${_x} <= {(${_below_backwards})}:tau"
		"sides_swapped|{${_all_swapped}}:tau <= ${_y}"
		"a_constant_each|{${_each}}:tau <= ${_y}"
		"one_union_left|${_x} <= {(${_g1} && ${_rest}) || (${_s1} && ${_rest})}:tau"
		"as_empty|${_x} & ${_y}' = 0"
		"as_empty_a_constant_each|{${_each}}:tau & ${_y}' = 0"
		"as_equal|${_x} | ${_y} = ${_y}"
		"as_complements|${_y}' <= ${_x}'"
		"the_other_way|${_y} <= ${_x}")
		string(FIND "${_q}" "|" _at)
		string(SUBSTRING "${_q}" 0 ${_at} _name)
		math(EXPR _at "${_at} + 1")
		string(SUBSTRING "${_q}" ${_at} -1 _q)
		add_repl_test(tau_constant_reads_before_start-${_n}_unions_${_name}
			"valid ${_q}" "%1: T[\r\n]" NO_TRACE
			ENV TAU_LTL_SELF_CHECK_STEPS=0 TIMEOUT 15
			FAIL_REGEX "${_before_start_fail}|%1: F[\r\n]"
			REQUIRES ltlsynt bv)
	endforeach()
endforeach()
# In a constant each the intersections are less: a program can have one trace in the
# first and one in the last. A statement alone beside them is not below the unions.
set(_either_1 "(always (o1[t-1]:bv[1] = 1 || o2[t]:bv[1] = 1))")
set(_either_2 "(always (o3[t-1]:bv[1] = 1 || o4[t]:bv[1] = 1))")
set(_same_1 "(sometimes o1[t]:bv[1] = o1[t-1]:bv[1])")
set(_same_2 "(sometimes o3[t]:bv[1] = o3[t-1]:bv[1])")
same_statement_test(intersections_and_a_statement_not_below_unions
	"valid {(${_either_1} && ${_either_2}) || (${_either_1} && ${_same_2}) || (${_same_1} && ${_either_2}) || (${_same_1} && ${_same_2}) || ${_same_2}}:tau <= {(${_either_1} || ${_same_1}) && (${_either_2} || ${_same_2})}:tau" F T)
same_statement_test(unions_not_below_a_constant_for_each_intersection
	"valid {(${_either_1} || ${_same_1}) && (${_either_2} || ${_same_2})}:tau <= {${_either_1} && ${_either_2}}:tau | {${_either_1} && ${_same_2}}:tau | {${_same_1} && ${_either_2}}:tau | {${_same_1} && ${_same_2}}:tau" F T)
same_statement_test(a_constant_each_not_below_fewer_intersections
	"valid {${_either_1} || ${_same_1}}:tau & {${_either_2} || ${_same_2}}:tau <= {(${_either_1} && ${_either_2}) || (${_either_1} && ${_same_2}) || (${_same_1} && ${_either_2})}:tau" F T)
# without a temporal operator `a || b` is asked at every step as one
same_statement_test(union_at_every_step
	"valid {o1[t]:bv[1] = o1[t-1]:bv[1] || o2[t]:bv[1] = 1}:tau <= {(always o1[t]:bv[1] = o1[t-1]:bv[1]) || (always o2[t]:bv[1] = 1)}:tau" F T)
same_statement_test(union_at_every_step_back
	"valid {(always o1[t]:bv[1] = o1[t-1]:bv[1]) || (always o2[t]:bv[1] = 1)}:tau <= {o1[t]:bv[1] = o1[t-1]:bv[1] || o2[t]:bv[1] = 1}:tau" T F)

# The complement of a constant of two statements is decided statement by
# statement, `a & {B && C}'` as `(a & {B}') | (a & {C}')`. As one question it
# did not end.
set(_a "({always ((o1[t-2]:bv[1] = o2[t-1]:bv[1]) && ((i1[t]:bv[1] = o1[t]:bv[1]) || (o1[t-1]:bv[1] = o2[t-1]:bv[1])))}:tau & {always ((o1[t-2]:bv[1] = 1) || (o1[t]:bv[1] = 0))}:tau)")
set(_b1 "always ((o2[t]:bv[1] = 0) && ((o1[t]:bv[1] = 0) || (o1[t-1]:bv[1] = o3[t]:bv[1])))")
set(_b2 "always (((o1[t]:bv[1] = o3[t-2]:bv[1]) && (o1[t-1]:bv[1] = 1)) || (o1[t]:bv[1] = 0))")
foreach(_q "${_a} = ({${_b1}}:tau & {${_b2}}:tau)" "${_a} <= {(${_b1}) && (${_b2})}:tau")
	string(MD5 _n "${_q}")
	string(SUBSTRING "${_n}" 0 6 _n)
	add_repl_test(tau_constant_reads_before_start-two_statements_${_n}
		"valid ${_q}" "%1: F[\r\n]" NO_TRACE
		ENV TAU_LTL_SELF_CHECK_STEPS=0 TIMEOUT 25
		FAIL_REGEX "${_before_start_fail}|%1: T[\r\n]" REQUIRES ltlsynt bv)
endforeach()
# The same loss with one statement in each value. The first steps of a value that
# looks back read steps before step 0. In one formula they went to ltlsynt, which did
# not end for a look-back of 2; the runs of the two values decide. The program that
# keeps o1 = o2 = 1 is in the first value and not in the second.
# look_back_test(<name> <first> <second>)
function(look_back_test name first second)
	foreach(_case "below|F|valid ${first} <= ${second}"
		"equal|F|valid ${first} = ${second}"
		"unequal|T|valid ${first} != ${second}"
		"outside|T|sat (${first} & ${second}') != 0")
		string(REGEX MATCH "^([a-z]+)[|]([TF])[|](.*)$" _ "${_case}")
		set(_verdict "${CMAKE_MATCH_2}")
		string(REPLACE "${_verdict}" "" _wrong "TF")
		add_repl_test(tau_constant_reads_before_start-look_back_${name}_${CMAKE_MATCH_1}
			"${CMAKE_MATCH_3}" "%1: ${_verdict}[\r\n]" NO_TRACE
			ENV TAU_LTL_SELF_CHECK_STEPS=0 TIMEOUT 25
			FAIL_REGEX "${_before_start_fail}|%1: ${_wrong}[\r\n]" REQUIRES bv)
	endforeach()
endfunction()
set(_copies_1 "(i1[t]:bv[1] = o1[t]:bv[1])")
set(_copies_2 "(i1[t]:bv[1] = o1[t]:bv[1]) || (i2[t]:bv[1] = o2[t]:bv[1])")
foreach(_back 1 2 3)
	foreach(_inputs 1 2)
		look_back_test(${_back}_inputs_${_inputs}
			"{always ((o1[t-${_back}]:bv[1] = o2[t-1]:bv[1]) && (${_copies_${_inputs}} || (o1[t-1]:bv[1] = o2[t-1]:bv[1])))}:tau"
			"{${_b1}}:tau")
	endforeach()
endforeach()
# with an uninterpreted constant of infinitely many values: some or all of them
look_back_test(2_constant
	"{always ((o1[t-2]:sbf = o2[t-1]:sbf) && ((i1[t]:sbf = o1[t]:sbf) || (o1[t-1]:sbf = o2[t-1]:sbf)))}:tau"
	"{always ((o2[t]:sbf = <:c>:sbf) && ((o1[t]:sbf = 0) || (o1[t-1]:sbf = o3[t]:sbf)))}:tau")
same_statement_test(two_statements_below
	"valid ({always i1[t]:sbf = o1[t]:sbf}:tau & {always o2[t]:sbf = 0}:tau) <= {(always o2[t]:sbf = 0) && (always o1[t]:sbf = i1[t]:sbf)}:tau" T F)
same_statement_test(two_statements_one_broken
	"valid {always o2[t]:sbf = 0}:tau <= {(always o2[t]:sbf = 0) && (always o1[t]:sbf = i1[t]:sbf)}:tau" F T)

# controls: statements that differ stay two literals
set(_holds "{always o1[t]:sbf = o1[t-1]:sbf}:tau")
set(_other "{always o1[t]:sbf = o2[t-1]:sbf}:tau")
same_statement_test(control_two_streams "valid ${_holds} = ${_other}" F T)
same_statement_test(control_complement "valid (${_holds}' ^ ${_other}) = 1" F T)
same_statement_test(control_always_sometimes
	"valid ${_holds} = {sometimes o1[t]:sbf = o1[t-1]:sbf}:tau" F T)

# One guard over two conjuncts is a guard on each: at step 1 the value o1[-1] is
# asked to be 1, and o3[1] = 1 beside it.
set(_ahead "{always (o1[t-1]:sbf = 1 && o3[t+1]:sbf = 1)}:tau")
set(_behind "{always ([t > 0] -> (o1[t-2]:sbf = 1 && o3[t]:sbf = 1))}:tau")
set(_behind_each "{always (([t > 0] -> o1[t-2]:sbf = 1) && ([t > 0] -> o3[t]:sbf = 1))}:tau")
same_statement_test(guard_over_two "valid ${_ahead} = ${_behind}" T F)
same_statement_test(guard_on_each "valid ${_behind_each} = ${_behind}" T F)
same_statement_test(guard_over_two_asks
	"valid (${_behind} & {o3[1]:sbf = 0}:tau) = 0" T F)
same_statement_test(guard_over_two_nested
	"valid ({always ([t > 0] -> ([t > 1] -> (o1[t-3]:sbf = 1 && o3[t]:sbf = 1)))}:tau & {o3[2]:sbf = 0}:tau) = 0" T F)
# the step before is not asked, and another output is free
same_statement_test(guard_over_two_before
	"valid (${_behind} & {o3[0]:sbf = 0}:tau) = 0" F T)
same_statement_test(guard_over_two_other
	"valid (${_behind} & {o5[1]:sbf = 0}:tau) = 0" F T)
# the same of a sometimes: a guard over two alternatives
same_statement_test(guard_over_two_sometimes
	"valid {sometimes (o1[t-1]:sbf = 1 || o3[t+1]:sbf = 1)}:tau = {sometimes ([t > 0] && (o1[t-2]:sbf = 1 || o3[t]:sbf = 1))}:tau" T F)

# A read ahead is moved back as the constant is read, and its start stands in
# the statement as a time constraint. In a comparison a time constraint is a truth
# value, one for each step it speaks of: with one in it no statement was compared.
set(_next "o2[t+1]:sbf = o2[t]:sbf")
set(_next_split "((${_next} || o3[t-1]:sbf = 1) && (${_next} || !(o3[t-1]:sbf = 1)))")
same_statement_test(ahead "valid {always ${_next}}:tau = {always ${_next_split}}:tau" T F)
same_statement_test(ahead_differs
	"valid {always ${_next}}:tau = {always (${_next_split} || o1[t]:sbf = 1)}:tau" F T)
set(_a "{(always ((o3[t]:bv[1] = o2[t-1]:bv[1]) && (o3[t+1]:bv[1] = 0))) && (always ((o2[t+1]:bv[1] = o2[t]:bv[1]) && (o1[t+1]:bv[1] = o1[t]:bv[1])))}:tau ")
set(_b "{(always ((o3[t]:bv[1] = o2[t-1]:bv[1]) && (o3[t+1]:bv[1] = 0))) && (always ((((o2[t+1]:bv[1] = o2[t]:bv[1]) && (o1[t+1]:bv[1] = o1[t]:bv[1])) || (o3[t-1]:bv[1] = 1)) && (((o2[t+1]:bv[1] = o2[t]:bv[1]) && (o1[t+1]:bv[1] = o1[t]:bv[1])) || !(o3[t-1]:bv[1] = 1))))}:tau")
same_statement_test(ahead_two_below "valid ${_a} <= ${_b}" T F)
same_statement_test(ahead_two_above "valid ${_b} <= ${_a}" T F)
same_statement_test(ahead_two_equal "valid ${_a} = ${_b}" T F)
set(_split "((o1[t]:sbf = o1[t-1]:sbf || o3[t-2]:sbf = 1) && (o1[t]:sbf = o1[t-1]:sbf || !(o3[t-2]:sbf = 1)))")
same_statement_test(guard_written_otherwise
	"valid {always ([t > 0] -> o1[t]:sbf = o1[t-1]:sbf)}:tau = {always ([t >= 1] -> ${_split})}:tau" T F)
same_statement_test(guard_one_step_later
	"valid {always ([t > 0] -> o1[t]:sbf = o1[t-1]:sbf)}:tau = {always ([t > 1] -> ${_split})}:tau" F T)

# A normal form replaces equals by equals. Beside o1[t] = o1[t-1] it writes
# o1[t-1] for o1[t] into the other statements, in one constant and in a meet.
# What they ask at step 0 stays: they speak of o1[-1] then, and o1[0] = o1[-1].
set(_holds "always o1[t]:sbf = o1[t-1]:sbf")
set(_one_at_0 "always (o1[t]:sbf = 1 || [t > 0])")
set(_zero_at_0 "always (o1[t]:sbf = 0 || [t > 0])")
same_statement_test(first_step_of_a_meet
	"valid ({${_holds}}:tau & {${_one_at_0}}:tau & {${_zero_at_0}}:tau) = 0" T F)
same_statement_test(first_step_of_one_constant
	"valid {(${_holds}) && (${_one_at_0}) && (${_zero_at_0})}:tau = 0" T F)
same_statement_test(first_step_of_a_meet_realizable
	"realizable {${_holds}}:tau & {${_one_at_0}}:tau & {${_zero_at_0}}:tau" F T)
set(_same "{always (o1[t]:sbf = o1[t-1]:sbf && o3[t]:sbf = o1[t]:sbf)}:tau")
same_statement_test(first_step_below "valid ${_same} <= {o3[0]:sbf = o1[0]:sbf}:tau" T F)
same_statement_test(first_step_differs
	"realizable ${_same} & {o3[0]:sbf = 1 && o1[0]:sbf = 0}:tau" F T)
# controls: a start that is allowed stays allowed
same_statement_test(first_step_allowed
	"valid ({${_holds}}:tau & {${_one_at_0}}:tau) = 0" F T)
same_statement_test(first_step_allowed_zero
	"valid (${_same} & {o3[0]:sbf = 0 && o1[0]:sbf = 0}:tau) = 0" F T)
same_statement_test(first_step_later_output
	"valid (${_same} & {o3[0]:sbf = o1[0]:sbf && o5[0]:sbf = 1}:tau) = 0" F T)

# over bv[1], and a look-back rule beside a rule for step 0 in either order
foreach(_ty "sbf" "bv[1]")
	string(REGEX REPLACE "[^a-z]" "" _n "${_ty}")
	foreach(_k "_holds" "_one_at_0" "_zero_at_0")
		string(REPLACE ":sbf" ":${_ty}" ${_k}_ "${${_k}}")
	endforeach()
	if(_n STREQUAL "bv")
		same_statement_test(first_step_of_a_meet_bv
			"valid ({${_holds_}}:tau & {${_one_at_0_}}:tau & {${_zero_at_0_}}:tau) = 0" T F)
		same_statement_test(first_step_of_one_constant_bv
			"valid {(${_holds_}) && (${_one_at_0_}) && (${_zero_at_0_})}:tau = 0" T F)
	endif()
	set(_starts_0 "{o1[0]:${_ty} = 0}:tau")
	same_statement_test(first_step_order_${_n}
		"valid ({${_holds_}}:tau & {${_one_at_0_}}:tau & ${_starts_0}) = 0" T F)
	same_statement_test(first_step_other_order_${_n}
		"valid ({${_one_at_0_}}:tau & {${_holds_}}:tau & ${_starts_0}) = 0" T F)
endforeach()

# As an update given in two parts: from step 1 on o3 keeps the value it starts
# with, 1. The meet was refused once as each part was started by itself.
add_multiline_repl_test(tau_constant_reads_before_start-first_step_update_of_two_parts
	"Updated specification.*o3\\[1\\] := 1.*o3\\[2\\] := 1.*o3\\[3\\] := 1"
	STDIN "run 4 steps G(u[t] = i1[t] & i2[t]) && G(o1[t]:bv[1] = 1)\\nalways ([t > 0] -> o3[t]:bv[1] = o3[t-1]:bv[1])\\nalways (o3[t]:bv[1] = 1 || [t > 0])\\nF\\nF\\nF\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "o3\\[[1-3]\\] := 0|no update was performed|No solution|Assertion|Aborted"
	TIMEOUT 60 REQUIRES bv)

# A rule that follows an input of the step before and one that follows it at once:
# o2[0] = o1[0] is asked at step 0, whatever i1[-1] was.
set(_follow "always (o1[t]:sbf = i1[t-1]:sbf && o2[t]:sbf = o1[t]:sbf)")
set(_starts_apart "o2[0]:sbf = 0 && o1[0]:sbf = 1")
same_statement_test(first_step_behind_an_input
	"sat {${_follow} && ${_starts_apart}}:tau != 0" F T)
same_statement_test(first_step_behind_an_input_meet
	"sat ({${_follow}}:tau & {${_starts_apart}}:tau) != 0" F T)
same_statement_test(first_step_behind_an_input_three
	"sat ({${_follow}}:tau & {o2[0]:sbf = 0}:tau & {o1[0]:sbf = 1}:tau) != 0" F T)
same_statement_test(first_step_behind_an_input_allowed
	"sat {${_follow} && o2[0]:sbf = 1 && o1[0]:sbf = 1}:tau != 0" T F)

# The same rules, each in a statement of its own
same_statement_test(first_step_behind_an_input_statements
	"sat {(always o1[t]:sbf = i1[t-1]:sbf) && (always o2[t]:sbf = o1[t]:sbf) && ${_starts_apart}}:tau != 0" F T)

# A look-back of two steps: steps 0 and 1 are both asked as written
set(_two_back "(always o1[t]:sbf = o1[t-2]:sbf)")
same_statement_test(first_step_two_back
	"sat {${_two_back} && (always (o1[t]:sbf = 1 || [t > 1])) && (always (o1[t]:sbf = 0 || [t > 1]))}:tau != 0" F T)
same_statement_test(first_step_two_back_at_1
	"sat {${_two_back} && (always (o1[t]:sbf = 1 || [t != 1])) && (always (o1[t]:sbf = 0 || [t != 1]))}:tau != 0" F T)
same_statement_test(first_step_two_back_allowed
	"sat {${_two_back} && (always (o1[t]:sbf = 1 || [t != 1])) && (always (o1[t]:sbf = 0 || [t != 0]))}:tau != 0" T F)

# A read before step 0 below a temporal operator inside an always statement is a
# read of the past too, and step 0 of the statements beside it is asked: a meet
# is below each of its parts.
set(_zero "{ always o1[t]:bv[1] = 0 }:tau")
set(_again "{ always sometimes o2[t-1]:bv[1] = 1 }:tau")
same_statement_test(meet_beside_a_recurring_read_is_below_its_part
	"valid ${_zero} & ${_again} <= ${_zero}" T F)
same_statement_test(meet_beside_a_recurring_read_asks_step_0
	"sat (${_zero} & ${_again} & { o1[0]:bv[1] = 1 }:tau) != 0" F T)
same_statement_test(conjunction_with_an_answered_request_asks_step_0
	"sat ({ (always (o1[t]:bv[1] = 1 || [t > 0])) && (always (o3[t]:bv[1] = 1 -> sometimes o2[t-1]:bv[1] = 1)) }:tau & { o1[0]:bv[1] = 0 }:tau) != 0"
	F T)
same_statement_test(meet_with_an_answered_request_asks_step_0
	"sat ({ always (o1[t]:bv[1] = 1 || [t > 0]) }:tau & { always (o3[t]:bv[1] = 1 -> sometimes o2[t-1]:bv[1] = 1) }:tau & { o1[0]:bv[1] = 0 }:tau) != 0"
	F T)
# The meet of two constants, one of them a rule that keeps a value, asks step 0
# beside a third one too, though its normal form reads the step before.
set(_kept "{ always o1[t]:bv[1] = o1[t-1]:bv[1] }:tau")
set(_starts_one "{ always (o1[t]:bv[1] = 1 || [t > 0]) }:tau")
same_statement_test(meet_with_a_kept_value_is_below_its_part
	"valid ${_starts_one} & ${_kept} <= { o1[0]:bv[1] = 1 }:tau" T F)
same_statement_test(meet_with_a_kept_value_in_a_group
	"sat ({ o1[0]:bv[1] = 0 }:tau & (${_kept} & ${_starts_one})) != 0" F T)
same_statement_test(meet_with_a_kept_value_is_not_empty
	"sat ({ o1[0]:bv[1] = 1 }:tau & (${_kept} & ${_starts_one})) != 0" T F)
# control: the meet has a program
same_statement_test(meet_beside_a_recurring_read_is_not_empty
	"sat (${_zero} & ${_again}) != 0" T F)
# control: a rule whose request can be met at once is not asked for more at
# step 0. The program repeats its last output when the input is 1. Over one bit
# there is no such program: the input decides the output.
same_statement_test(answered_request_beside_an_inequality
	"sat ({ always (i1[t]:sbf = 1 -> sometimes o1[t]:sbf = o1[t-1]:sbf) }:tau & { always o1[t]:sbf != i1[t]:sbf }:tau) != 0"
	T F)

# One rule, `c -> (a && b)` where b reads ahead and a looks back, and its parts
# `c -> a` and `c -> b`. A constant writes what reads ahead one step later, so
# the parts are asked at another step than the whole.
set(_c "o1[t]:sbf = 1")
set(_a "o2[t-1]:sbf = 1")
set(_b "o3[t+1]:sbf = 1")
set(_d "o4[t+1]:sbf = 1")
set(_whole "(always (!(${_c}) || ((${_a}) && (${_b}))))")
same_statement_test(ahead_in_parts
	"valid {${_whole}}:tau = {always ((!(${_c}) || ${_a}) && (!(${_c}) || ${_b}))}:tau" T F)
same_statement_test(ahead_in_two_statements
	"valid {${_whole}}:tau = {(always (!(${_c}) || ${_a})) && (always (!(${_c}) || ${_b}))}:tau" T F)
same_statement_test(ahead_one_step_later
	"valid {${_whole}}:tau = {always ([t > 0] -> (!(o1[t-1]:sbf = 1) || (o2[t-2]:sbf = 1 && o3[t]:sbf = 1)))}:tau" T F)
# a choice whose two sides both read ahead
set(_choice "(always (((${_a}) && (${_b})) || ((${_c}) && (${_d}))))")
set(_choice_parts "(always (((${_a}) || (${_c})) && ((${_a}) || (${_d})) && ((${_b}) || (${_c})) && ((${_b}) || (${_d}))))")
same_statement_test(ahead_in_a_choice
	"valid {${_choice}}:tau = {${_choice_parts}}:tau" T F)
same_statement_test(ahead_in_a_choice_beside_another
	"valid {${_choice} && (always o5[t]:sbf = o1[t]:sbf)}:tau = {(always o1[t]:sbf = o5[t]:sbf) && ${_choice_parts}}:tau" T F)
# controls: one part alone asks less, and the same step is another one
same_statement_test(ahead_a_part_is_less
	"valid {always (!(${_c}) || ${_a})}:tau <= {${_whole}}:tau" F T)
same_statement_test(ahead_not_at_once
	"valid {${_whole}}:tau <= {always (!(${_c}) || o3[t]:sbf = 1)}:tau" F T)

# A constant of three rules and a value of type tau at a fixed step, where that
# value holds an order comparison or looks back. Whether it is below another was
# undecided: the rules left once the fixed step is taken out were not found.
set(_three "(i1[t]:sbf = 1 -> o1[t]:sbf = 1) && (i1[t]:sbf = 0 -> o1[t]:sbf = 0) && o3[t]:sbf = 0")
set(_k 0)
foreach(_held "o7[t]:bv[3] >= {4}:bv[3]" "[t > 0] -> o7[t]:sbf = o7[t-1]:sbf")
	math(EXPR _k "${_k} + 1")
	set(_holds_value "{ always (${_three} && o8[2]:tau = { always (${_held}) }:tau) }:tau")
	same_statement_test(three_rules_and_a_value_${_k}
		"valid ${_holds_value} <= { always o3[t]:sbf = 0 }:tau" T F)
	same_statement_test(three_rules_and_a_value_not_${_k}
		"valid ${_holds_value} <= { always o1[t]:sbf = 1 }:tau" F T)
endforeach()

# A program with a command that saves the program itself: at the step after,
# with no command and u free, it stopped.
add_multiline_repl_test(tau_constant_reads_before_start-saves_itself
	"Execution step: 7.*o3\\[7\\] := always"
	STDIN "run 8 steps G(i1[t]:bv[3] = {2}:bv[3] -> u[t] = { o2[0]:tau = this[-1]:tau }:tau) && G(i1[t]:bv[3] = {3}:bv[3] -> u[t] = o2[t]:tau) && G(i1[t]:bv[3] >= {4}:bv[3] -> u[t] = 0) && G(o3[t]:tau = this[t]:tau)\\n7\\n2\\n0\\n0\\n3\\n7\\n0\\n0\\nq\\n"
	FAIL_REGEX "UNKNOWN|could not be decided|no update was performed|Assertion|Aborted"
	TIMEOUT 60 ENV TAU_LTL_SELF_CHECK_STEPS=0 REQUIRES ltlsynt bv)

# A statement that looks back beside others in one meet. The normal form puts
# the always statements into one, also with a nested operator in it, and each is
# asked at step 0. A rule about streams of its own changes nothing beside it.
set(_back "{ always o3[t]:bv[1] = o3[t-1]:bv[1] }:tau")
set(_one "{ o2[0]:bv[1] = 1 }:tau")
set(_zero_once "{ always (O (o2[t]:bv[1] = 0)) }:tau")
set(_zero_since "{ always ((o1[t]:bv[1] = 0) S (o2[t]:bv[1] = 0)) }:tau")
set(_n 0)
foreach(_past "${_zero_once}" "${_zero_since}")
	foreach(_meet "${_back} & ${_past} & ${_one}" "${_past} & ${_one} & ${_back}"
		"${_one} & ${_back} & ${_past}")
		math(EXPR _n "${_n} + 1")
		same_statement_test(own_start_past_${_n} "valid ${_meet} = 0" T F)
	endforeach()
endforeach()
same_statement_test(own_start_past_one_constant
	"valid { (always o3[t]:bv[1] = o3[t-1]:bv[1]) && (always (O (o2[t]:bv[1] = 0))) && o2[0]:bv[1] = 1 }:tau = 0" T F)
same_statement_test(own_start_past_allowed
	"valid ${_back} & ${_zero_once} & { o2[0]:bv[1] = 0 }:tau = 0" F T)
# `x & y` is below x and below y, also where y looks back under `sometimes`
set(_x "{ always o1[t]:bv[1] = 0 }:tau")
set(_y "{ always sometimes o2[t-1]:bv[1] = 1 }:tau")
same_statement_test(own_start_below_1 "valid ${_x} & ${_y} <= ${_x}" T F)
same_statement_test(own_start_below_2 "valid ${_y} & ${_x} <= ${_x}" T F)
same_statement_test(own_start_below_3 "valid ${_x} & ${_y} <= ${_y}" T F)
same_statement_test(own_start_below_not "valid ${_y} <= ${_x} & ${_y}" F T)
# beside statements that read before step 0 themselves
set(_k 0)
foreach(_own "always (o3[t-1]:bv[1] = 1 || (sometimes o4[t]:bv[1] = 0))"
	"always (O (o3[t-1]:bv[1] = 0))" "always ((o4[t]:bv[1] = 0) S (o3[t-1]:bv[1] = 0))"
	"always (o3[t]:bv[1] = o3[t-2]:bv[1] || (sometimes o4[t]:bv[1] = 1))"
	"(o3[t-1]:bv[1] = 0) until (o4[t]:bv[1] = 1)")
	math(EXPR _k "${_k} + 1")
	same_statement_test(own_start_alone_${_k}
		"valid ${_zero_once} & { ${_own} }:tau & ${_one} = 0" T F)
	same_statement_test(own_start_alone_allowed_${_k}
		"valid ${_zero_once} & { ${_own} }:tau = 0" F T)
endforeach()

# Twelve statements of which one looks back: the others need no guard from step 1
# on. Behind the guard each comparison was a proposition of its own, and the
# question did not end.
set(_rules "(always o1[t]:sbf = i1[t]:sbf) && (always ([t > 0] -> o2[t]:sbf = i2[t-1]:sbf)) && (always (i3[t]:sbf = 1 -> o3[t]:sbf = 1)) && (always (o4[t]:sbf = 1 || o4[t]:sbf = 0)) && (always o5[t]:sbf = i2[t]:sbf) && (always o6[t]:sbf = i3[t]:sbf) && (always (i1[t]:sbf = 1 -> o7[t]:sbf = 1)) && (always (o8[t]:sbf = 1 || o8[t]:sbf = 0)) && (always o9[t]:sbf = i3[t]:sbf) && (always o10[t]:sbf = i1[t]:sbf) && (always (i2[t]:sbf = 1 -> o11[t]:sbf = 1)) && (always (o12[t]:sbf = 1 || o12[t]:sbf = 0))")
same_statement_test(one_of_twelve_looks_back
	"valid {${_rules} && (always o99[t]:sbf = 0)}:tau <= {${_rules}}:tau" T F)
same_statement_test(one_of_twelve_looks_back_not
	"valid {${_rules}}:tau <= {${_rules} && (always o99[t]:sbf = 0)}:tau" F T)

# Values decided together have one start: a part under `||` or `<->`, or a past
# operator at the root, of one that does not look back is asked at step 0 beside
# one that does. A read of step -1 takes the decision to the route by the normal
# form, which gives the always parts of a clause one start.
set(_or "{(always (o1[t]:bv[1] = 0 || i1[t]:bv[1] = 1)) || (always o2[t]:bv[1] = 0)}:tau")
set(_or_back "{always ([t > 0] -> (o2[t]:bv[1] = o2[t-1]:bv[1] || i1[t]:bv[1] = 1))}:tau")
set(_or_first "{o1[0]:bv[1] = 1 && o2[0]:bv[1] = 1 && o2[-1]:bv[1] = 1}:tau")
set(_iff "{(always o1[t]:bv[1] = 0) <-> (always o2[t]:bv[1] = 0)}:tau")
set(_iff_back "{always ([t > 0] -> (o1[t]:bv[1] = 0 && o2[t]:bv[1] = 0 && o3[t]:bv[1] = i1[t-1]:bv[1]))}:tau")
set(_iff_first "{o1[0]:bv[1] = 1 && o2[0]:bv[1] = 0 && o3[-1]:bv[1] = 1}:tau")
same_statement_test(common_start_or_1 "valid ${_or} & ${_or_back} & ${_or_first} = 0" T F)
same_statement_test(common_start_or_2 "valid ${_or_first} & ${_or_back} & ${_or} = 0" T F)
same_statement_test(common_start_or_allowed
	"valid ${_or} & ${_or_back} & {o1[0]:bv[1] = 0 && o2[0]:bv[1] = 1 && o2[-1]:bv[1] = 1}:tau = 0" F T)
# the same with a rule that has a name: a call says what its body says
set(_named "named() := o1[t]:bv[1] = 0 || i1[t]:bv[1] = 1")
set(_or_named "{(always named()) || (always o2[t]:bv[1] = 0)}:tau")
same_statement_test(common_start_named_1 "valid ${_named}. ${_or_named} & ${_or_back} & ${_or_first} = 0" T F)
same_statement_test(common_start_named_2 "valid ${_named}. ${_or_first} & ${_or_back} & ${_or_named} = 0" T F)
same_statement_test(common_start_named_allowed
	"valid ${_named}. ${_or_named} & ${_or_back} & {o1[0]:bv[1] = 0 && o2[0]:bv[1] = 1 && o2[-1]:bv[1] = 1}:tau = 0" F T)
same_statement_test(common_start_iff_1 "valid ${_iff} & ${_iff_back} & ${_iff_first} = 0" T F)
same_statement_test(common_start_iff_2 "valid ${_iff_back} & ${_iff_first} & ${_iff} = 0" T F)
same_statement_test(common_start_iff_allowed
	"valid ${_iff} & ${_iff_back} & {o1[0]:bv[1] = 0 && o2[0]:bv[1] = 0 && o3[-1]:bv[1] = 1}:tau = 0" F T)
set(_once "{once ((o3[t]:sbf = 0) U (o2[t]:sbf = 0))}:tau")
set(_neither "{o2[0]:sbf = 0 || o3[0]:sbf = 0}:tau'")
set(_keeps "{sometimes ([t > 0] && o2[t]:sbf != o2[t-1]:sbf)}:tau'")
same_statement_test(common_start_once_1 "valid ${_once} & ${_neither} & ${_keeps} = 0" T F)
same_statement_test(common_start_once_2 "valid ${_keeps} & ${_neither} & ${_once} = 0" T F)
same_statement_test(common_start_once_allowed "valid ${_once} & ${_keeps} = 0" F T)
# three values of which only the middle one looks back, the two others with parts
# that would lose their first step
set(_either_12 "{(always o1[t]:bv[1] = 0) || (always o2[t]:bv[1] = 0)}:tau")
set(_either_45 "{(always o4[t]:bv[1] = 0) || (always o5[t]:bv[1] = 0)}:tau")
set(_middle "{always ([t > 0] -> o3[t]:bv[1] = (i1[t-1]:bv[1] & o1[t-1]:bv[1] & o4[t-1]:bv[1]))}:tau")
set(_past_is "o1[-1]:bv[1] = 1")
same_statement_test(common_start_middle_left
	"valid ${_either_12} & ${_middle} & ${_either_45} & {o1[0]:bv[1] = 1 && o2[0]:bv[1] = 1 && ${_past_is}}:tau = 0" T F)
same_statement_test(common_start_middle_right
	"valid ${_either_12} & ${_middle} & ${_either_45} & {o4[0]:bv[1] = 1 && o5[0]:bv[1] = 1 && ${_past_is}}:tau = 0" T F)
same_statement_test(common_start_middle_allowed
	"valid ${_either_12} & ${_middle} & ${_either_45} & {o1[0]:bv[1] = 1 && o4[0]:bv[1] = 1 && ${_past_is}}:tau = 0" F T)
# a value of one always statement, which keeps its first step beside a lookback
# that stands under `||` in another one, read ahead or back
set(_alone "{always o1[t]:bv[1] = 0}:tau")
set(_or_ahead "{(always o3[t+1]:bv[1] = (o1[t]:bv[1] & i1[t]:bv[1])) || (always o3[t]:bv[1] = 1)}:tau")
set(_or_two_back "{(always ([t > 1] -> o3[t]:bv[1] = (o1[t-2]:bv[1] & i1[t]:bv[1]))) || (always o3[t]:bv[1] = 1)}:tau")
foreach(_beside "ahead" "two_back")
	same_statement_test(common_start_alone_beside_${_beside}_1
		"valid ${_alone} & ${_or_${_beside}} & {o1[0]:bv[1] = 1 && o3[-1]:bv[1] = 1}:tau = 0" T F)
	same_statement_test(common_start_alone_beside_${_beside}_2
		"valid {o1[0]:bv[1] = 1 && o3[-1]:bv[1] = 1}:tau & ${_or_${_beside}} & ${_alone} = 0" T F)
	same_statement_test(common_start_alone_beside_${_beside}_allowed
		"valid ${_alone} & ${_or_${_beside}} & {o1[0]:bv[1] = 0 && o3[-1]:bv[1] = 1}:tau = 0" F T)
endforeach()
same_statement_test(common_start_alone_second_step
	"valid ${_alone} & ${_or_two_back} & {o1[1]:bv[1] = 1 && o3[-1]:bv[1] = 1}:tau = 0" T F)
# the deepest lookback in a value that keeps its own start, and the value with the
# `||` looks nowhere back or less far
set(_or_now "{(always o3[t]:bv[1] = (o1[t]:bv[1] & i1[t]:bv[1])) || (always o3[t]:bv[1] = 1)}:tau")
set(_not_kept "{sometimes ([t > 0] && o3[t]:bv[1] != o1[t-1]:bv[1])}:tau")
set(_not_kept_ever "{always ([t > 0] -> o3[t]:bv[1] = o1[t-1]:bv[1])}:tau'")
foreach(_beside "not_kept" "not_kept_ever")
	same_statement_test(common_start_alone_${_beside}
		"valid ${_alone} & ${_or_now} & ${_${_beside}} & {o1[0]:bv[1] = 1 && o3[-1]:bv[1] = 1}:tau = 0" T F)
	same_statement_test(common_start_alone_${_beside}_allowed
		"valid ${_alone} & ${_or_now} & ${_${_beside}} & {o1[0]:bv[1] = 0 && o3[-1]:bv[1] = 1}:tau = 0" F T)
endforeach()
same_statement_test(common_start_alone_three_depths
	"valid ${_alone} & ${_or_ahead} & {always ([t > 0] -> o4[t]:bv[1] = o1[t-1]:bv[1])}:tau & {sometimes ([t > 1] && o3[t]:bv[1] != o1[t-2]:bv[1])}:tau & {o1[0]:bv[1] = 1 && o3[-1]:bv[1] = 1}:tau = 0" T F)
# below `^` a value is asked as it is and as its complement
set(_o5_starts_1 "{o5[0]:bv[1] = 1}:tau")
same_statement_test(common_start_alone_beside_xor
	"valid ${_alone} & (${_or_ahead}' ^ ${_o5_starts_1}) & {o1[0]:bv[1] = 1 && o5[0]:bv[1] = 1 && o3[-1]:bv[1] = 1}:tau = 0" T F)
same_statement_test(common_start_alone_beside_xor_allowed
	"valid ${_alone} & (${_or_ahead}' ^ ${_o5_starts_1}) & {o1[0]:bv[1] = 0 && o5[0]:bv[1] = 1 && o3[-1]:bv[1] = 1}:tau = 0" F T)
same_statement_test(common_start_alone_in_xor
	"valid (${_alone} ^ ${_o5_starts_1}) & ${_or_ahead} & {o1[0]:bv[1] = 1 && o5[0]:bv[1] = 0 && o3[-1]:bv[1] = 1}:tau = 0" T F)
same_statement_test(common_start_alone_in_xor_allowed
	"valid (${_alone} ^ ${_o5_starts_1}) & ${_or_ahead} & {o1[0]:bv[1] = 1 && o5[0]:bv[1] = 1 && o3[-1]:bv[1] = 1}:tau = 0" F T)
# The same compiled as one specification, where a hidden choice says which side of
# the union holds. It is one choice from before step 0 on, also where the clause
# starts later: with one more at step 0 neither side was asked there. The two with
# `^` read no input, so nothing hidden is chosen: they hold the start of the values
# below `^` in one specification.
function(compiled_whole_test name cmd verdict wrong)
	add_repl_test(tau_constant_reads_before_start-compiled_whole_${name} "${cmd}"
		"%1: ${verdict}[\r\n]" NO_TRACE
		ENV TAU_LTL_SELF_CHECK_STEPS=0 TAU_PROGRAM_SET_MAX_DISJUNCTS=1
		FAIL_REGEX "${_before_start_fail}|%1: ${wrong}[\r\n]"
		REQUIRES ltlsynt bv)
endfunction()
set(_or_12 "{(always o1[t]:bv[1] = 0) || (always o2[t]:bv[1] = 0)}:tau")
set(_or_ahead_plain "{(always o3[t+1]:bv[1] = o1[t]:bv[1]) || (always o3[t]:bv[1] = 1)}:tau")
compiled_whole_test(union
	"realizable (${_alone} | {always o2[t]:bv[1] = 0}:tau) & ${_or_ahead} & {o1[0]:bv[1] = 1 && o2[0]:bv[1] = 1 && o3[-1]:bv[1] = 1}:tau" F T)
compiled_whole_test(union_allowed
	"realizable (${_alone} | {always o2[t]:bv[1] = 0}:tau) & ${_or_ahead} & {o1[0]:bv[1] = 0 && o2[0]:bv[1] = 1 && o3[-1]:bv[1] = 1}:tau" T F)
compiled_whole_test(or_in_a_union
	"realizable (${_or_12} | {o4[0]:bv[1] = 1}:tau) & ${_or_ahead} & {o1[0]:bv[1] = 1 && o2[0]:bv[1] = 1 && o4[0]:bv[1] = 0 && o3[-1]:bv[1] = 1}:tau" F T)
compiled_whole_test(or_in_a_union_allowed
	"realizable (${_or_12} | {o4[0]:bv[1] = 1}:tau) & ${_or_ahead} & {o1[0]:bv[1] = 1 && o2[0]:bv[1] = 1 && o4[0]:bv[1] = 1 && o3[-1]:bv[1] = 1}:tau" T F)
compiled_whole_test(xor
	"realizable (${_alone} ^ ${_o5_starts_1}) & ${_or_ahead_plain} & {o1[0]:bv[1] = 1 && o5[0]:bv[1] = 0 && o3[-1]:bv[1] = 1}:tau" F T)
compiled_whole_test(xor_allowed
	"realizable (${_alone} ^ ${_o5_starts_1}) & ${_or_ahead_plain} & {o1[0]:bv[1] = 1 && o5[0]:bv[1] = 1 && o3[-1]:bv[1] = 1}:tau" T F)
# The update of a run made of several values is asked at the step being played, each
# rule from there on. Read later, the rule about o1 would speak of a step played
# before, and the running o1 = 1 would be gone for good. It gives way at the steps
# with i5 = 1 alone, and so do o1 = 1 and o6 = 1 where the update leaves a choice.
set(_steps_after_the_update "\\n1\\nF\\nF\\nF\\n0\\nF\\nF\\nF\\n1\\nF\\nF\\nF\\n0\\nq\\nq\\n")
add_multiline_repl_test(tau_constant_reads_before_start-update_beside_a_choice_gives_way_step_by_step
	"o1\\[1\\] := 0.*o1\\[2\\] := 1.*o1\\[3\\] := 0.*o1\\[4\\] := 1"
	STDIN "run 5 steps always (u[t] = i1[t] & i2[t] & i3[t]') && (always o1[t]:bv[1] = 1) && (always o2[t]:bv[1] = i5[t]:bv[1])\\nalways (i5[t]:bv[1] = 1 -> o1[t]:bv[1] = 0)\\n(always ([t > 0] -> o3[t]:bv[1] = o1[t-1]:bv[1])) || (always o3[t]:bv[1] = 1)\\nalways o4[t]:bv[1] = 0\\n0\\nF\\nF\\nF${_steps_after_the_update}"
	FAIL_REGEX "o1\\[[24]\\] := 0|no update was performed|No solution|Assertion|Aborted"
	TIMEOUT 120 REQUIRES ltlsynt bv)
add_multiline_repl_test(tau_constant_reads_before_start-update_with_a_choice_gives_way_step_by_step
	"o1\\[2\\] := 1.*o1\\[4\\] := 1"
	STDIN "run 5 steps always (u[t] = i1[t] & i2[t] & i3[t]') && (always o1[t]:bv[1] = 1) && (always o2[t]:bv[1] = i5[t]:bv[1]) && (always o6[t]:bv[1] = 1)\\n(always (i5[t]:bv[1] = 1 -> o1[t]:bv[1] = 0)) || (always (i5[t]:bv[1] = 1 -> o6[t]:bv[1] = 0))\\nalways ([t > 0] -> o3[t]:bv[1] = o1[t-1]:bv[1])\\nalways o4[t]:bv[1] = 0\\n0\\nF\\nF\\nF${_steps_after_the_update}"
	FAIL_REGEX "o[16]\\[[24]\\] := 0|no update was performed|No solution|Assertion|Aborted"
	TIMEOUT 120 REQUIRES ltlsynt bv)
# The same for the rules of the value that is run: o1 = 1 beside a lookback under `||`
# in another value gives way at the steps with i5 = 1 alone.
add_multiline_repl_test(tau_constant_reads_before_start-run_of_values_gives_way_step_by_step
	"o1\\[0\\] := 1.*o1\\[1\\] := 0.*o1\\[2\\] := 1.*o1\\[3\\] := 0.*o1\\[4\\] := 1"
	STDIN "run 5 steps {(always u[t] = i1[t]) && (always o1[t]:bv[1] = 1) && (always o2[t]:bv[1] = i5[t]:bv[1])}:tau & {(always ([t > 0] -> o3[t]:bv[1] = i5[t-1]:bv[1])) || (always o3[t]:bv[1] = 1)}:tau\\nalways (i5[t]:bv[1] = 1 -> o1[t]:bv[1] = 0)\\n0\\nF\\n1\\nF\\n0\\nF\\n1\\nF\\n0\\nq\\nq\\n"
	FAIL_REGEX "o1\\[[24]\\] := 0|no update was performed|No solution|Assertion|Aborted"
	TIMEOUT 120 REQUIRES ltlsynt bv)
# and where o1 = 1 shares its always statement with a temporal operator
add_multiline_repl_test(tau_constant_reads_before_start-run_of_values_gives_way_beside_an_operator
	"o1\\[0\\] := 1.*o1\\[1\\] := 0.*o1\\[2\\] := 1.*o1\\[3\\] := 0.*o1\\[4\\] := 1"
	STDIN "run 5 steps {(always u[t] = i1[t]) && (always (o1[t]:bv[1] = 1 && (sometimes o4[t]:bv[1] = 1))) && (always o2[t]:bv[1] = i5[t]:bv[1])}:tau & {(always ([t > 0] -> o3[t]:bv[1] = i5[t-1]:bv[1])) || (always o3[t]:bv[1] = 1)}:tau\\nalways (i5[t]:bv[1] = 1 -> o1[t]:bv[1] = 0)\\n0\\nF\\n1\\nF\\n0\\nF\\n1\\nF\\n0\\nq\\nq\\n"
	FAIL_REGEX "o1\\[[24]\\] := 0|no update was performed|No solution|Assertion|Aborted"
	TIMEOUT 120 REQUIRES ltlsynt bv)
# three such values beside one that looks back three steps: the first steps of each
# written out took half a minute
set(_either_56 "{(always o5[t]:bv[1] = 0) || (always o6[t]:bv[1] = 0)}:tau")
set(_either_34 "{(always o3[t]:bv[1] = 0) || (always o4[t]:bv[1] = 0)}:tau")
set(_deep "{always ([t > 2] -> o7[t]:bv[1] = (i1[t-3]:bv[1] & o1[t-3]:bv[1] & o3[t-3]:bv[1] & o5[t-3]:bv[1]))}:tau")
function(common_start_three_deep name first verdict wrong)
	add_repl_test(tau_constant_reads_before_start-same_statement_common_start_three_deep_${name}
		"valid ${_either_12} & ${_either_34} & ${_either_56} & ${_deep} & {o5[0]:bv[1] = ${first} && o6[0]:bv[1] = 1 && i1[-1]:bv[1] = 1}:tau = 0"
		"%1: ${verdict}[\r\n]" NO_TRACE ENV TAU_LTL_SELF_CHECK_STEPS=0
		FAIL_REGEX "${_before_start_fail}|%1: ${wrong}[\r\n]"
		TIMEOUT 20 REQUIRES ltlsynt bv)
endfunction()
common_start_three_deep(refused 1 T F)
common_start_three_deep(allowed 0 F T)

# A meet of values that read no input is kept as one value of all their statements.
# It lies below each of them by that alone, whatever stands beside it: five such
# values and one that looks back were decided as a game, with no answer in 40 seconds.
set(_either_78 "{(always o7[t]:bv[1] = 0) || (always o8[t]:bv[1] = 0)}:tau")
set(_either_910 "{(always o9[t]:bv[1] = 0) || (always o10[t]:bv[1] = 0)}:tau")
set(_five "${_either_12} & ${_either_34} & ${_either_56} & ${_either_78} & ${_either_910} & {always ([t > 0] -> o11[t]:bv[1] = (i1[t-1]:bv[1] & o1[t-1]:bv[1] & o3[t-1]:bv[1] & o5[t-1]:bv[1] & o7[t-1]:bv[1] & o9[t-1]:bv[1]))}:tau")
function(below_by_its_statements name cmd)
	add_repl_test(tau_constant_reads_before_start-same_statement_${name} "${cmd}"
		"%1: T[\r\n]" NO_TRACE ENV TAU_LTL_SELF_CHECK_STEPS=0
		FAIL_REGEX "${_before_start_fail}|%1: F[\r\n]"
		TIMEOUT 20 REQUIRES ltlsynt bv)
endfunction()
below_by_its_statements(meet_of_five_below_the_first "valid ${_five} <= ${_either_12}")
below_by_its_statements(meet_of_five_below_the_last "valid ${_five} <= ${_either_910}")
set(_two_rules "{(always (o1[t]:bv[1] = 0 && o2[t]:bv[1] = 0)) && (always o3[t]:bv[1] = i1[t]:bv[1])}:tau")
same_statement_test(two_rules_below_a_conjunct "valid ${_two_rules} <= {always o2[t]:bv[1] = 0}:tau" T F)
same_statement_test(two_rules_not_below_another "valid ${_two_rules} <= {always o2[t]:bv[1] = 1}:tau" F T)
same_statement_test(conjunct_not_below_two_rules "valid {always o2[t]:bv[1] = 0}:tau <= ${_two_rules}" F T)
same_statement_test(two_rules_are_their_conjuncts
	"valid ${_two_rules} = ({always o1[t]:bv[1] = 0}:tau & {always o2[t]:bv[1] = 0}:tau & {always o3[t]:bv[1] = i1[t]:bv[1]}:tau)" T F)

# A value is 1 when each of its parts is: o1 can start with 1, also beside a part
# that always holds and looks back.
set(_starts_zero "((o1[t]:bv[1] = 0) until ([t > 0]))")
set(_always_holds "((always o3[t]:bv[1] = o3[t-1]:bv[1]) || (sometimes o3[t]:bv[1] != o3[t-1]:bv[1]))")
same_statement_test(one_by_parts_1 "valid { ${_starts_zero} && ${_always_holds} }:tau = 1" F T)
same_statement_test(one_by_parts_2 "valid { ${_always_holds} && ${_starts_zero} }:tau = 1" F T)
same_statement_test(one_by_parts_holds "valid { ${_always_holds} }:tau = 1" T F)

# Unions and intersections compared by which statement is below which, in either
# direction, also with a statement that stands on both sides.
set(_p1 "(always (o1[t-1]:bv[1] = 1 || o2[t]:bv[1] = 1))")
set(_q1 "(sometimes o1[t]:bv[1] = o1[t-1]:bv[1])")
set(_p2 "(always (o3[t-1]:bv[1] = 1 || o4[t]:bv[1] = 1))")
set(_q2 "(sometimes o3[t]:bv[1] = o3[t-1]:bv[1])")
set(_p1_less "(always (o1[t-1]:bv[1] = 1))")
same_statement_test(letters_shared
	"valid {(${_p1_less} || ${_q1}) && ${_p2}}:tau <= {(${_p2} && ${_p1}) || (${_q1} && ${_p2})}:tau" T F)
same_statement_test(letters_shared_not
	"valid {(${_p1} || ${_q1}) && ${_p2}}:tau <= {(${_p2} && ${_p1_less}) || (${_q1} && ${_p2})}:tau" F T)
same_statement_test(letters_a_case_missing
	"valid {(${_p1} || ${_q1}) && (${_p2} || ${_q2})}:tau <= {(${_p1} && ${_p2}) || (${_p1} && ${_q2}) || (${_q1} && ${_p2})}:tau" F T)
