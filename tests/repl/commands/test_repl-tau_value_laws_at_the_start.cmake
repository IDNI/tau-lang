#
# The laws of the algebra of tau values at their first steps. `x[t-k]` in a
# constant reads, at a step u < k, the step u-k before step 0: a value of the
# past, one for all the constants of a question, as `x[-1]` written out reads
# it. So a constant asks at step 0 what it asks at every later step, equal
# constants can stand for each other wherever a program begins, and no way to
# write a constant changes its value.
#
# The answers follow from that definition by hand; each is an inclusion that
# holds program by program for every past, or fails for a program and a past
# named beside it.
#

include(add_repl_test)
include(tau_repl_pack)

set(_law_fail
	"${TAU_REPL_DEFAULT_FAIL_REGEX}|ssertion|terminate called|Segmentation|Aborted|UNKNOWN")

# law_test(<name> <cmd> <verdict> <wrong>): the verdict of the one command,
# failing on the verdict <wrong>
function(law_test name cmd verdict wrong)
	add_repl_test(tau_value_laws_at_the_start-${name} "${cmd}"
		"%1: ${verdict}[\r\n]" NO_TRACE
		FAIL_REGEX "${_law_fail}|%1: ${wrong}[\r\n]"
		REQUIRES ltlsynt bv sbf)
endfunction()

set(_keeps "{always o1[t]:bv[1] = o1[t-1]:bv[1]}:tau")
set(_keeps_later "{always ([t > 0] -> o1[t]:bv[1] = o1[t-1]:bv[1])}:tau")
set(_follows "{always o3[t]:bv[1] = o1[t-1]:bv[1]}:tau")

# What holds at every step holds at step 0 and at step 1.
law_test(instance "valid ${_keeps} <= {o1[0]:bv[1] = o1[-1]:bv[1]}:tau" T F)
law_test(instance_two_back
	"valid {always o1[t]:bv[1] = o1[t-2]:bv[1]}:tau <= {o1[1]:bv[1] = o1[-1]:bv[1]}:tau"
	T F)
# and what holds at step 0 holds at some step
law_test(instance_of_sometimes
	"valid {o1[0]:bv[1] != o1[-1]:bv[1]}:tau <= {sometimes o1[t]:bv[1] != o1[t-1]:bv[1]}:tau"
	T F)
# The guard leaves step 0 free, so it makes another value: a program that
# writes 1 after a past of 0 is in the guarded one only.
law_test(guard_is_another_value "valid ${_keeps} = ${_keeps_later}" F T)
law_test(guard_is_weaker "valid ${_keeps} <= ${_keeps_later}" T F)
# The same past of 0 separates `o1 is 1` from `o1 keeps its value`.
law_test(constant_output_changes_the_past
	"valid {always o1[t]:bv[1] = 1}:tau <= ${_keeps}" F T)
law_test(constant_output_keeps_a_past_of_its_own
	"valid {always o1[t]:bv[1] = 1}:tau & {o1[-1]:bv[1] = 1}:tau <= ${_keeps}"
	T F)

# One past for all the constants of a question.
law_test(from_a_known_past
	"valid ${_keeps} & {o1[-1]:bv[1] = 1}:tau <= {o1[0]:bv[1] = 1}:tau" T F)
law_test(from_a_known_past_sbf
	"valid {always o1[t]:sbf = o1[t-1]:sbf}:tau & {o1[-1]:sbf = 1}:tau <= {o1[0]:sbf = 1}:tau"
	T F)
law_test(two_reads_of_one_past
	"valid ${_keeps} & ${_follows} <= {o1[0]:bv[1] = o3[0]:bv[1]}:tau" T F)
law_test(meet_is_the_conjunction
	"valid {(always o1[t]:bv[1] = o1[t-1]:bv[1]) && (always o3[t]:bv[1] = o1[t-1]:bv[1])}:tau = ${_keeps} & ${_follows}"
	T F)
# An input has one past too: it cannot have been 1 and 0. The two constants
# share no output, and no program writes the input, yet they are not decided
# apart.
law_test(inputs_share_the_past
	"valid {always ([t > 0] || i1[t-1]:bv[1] = 1)}:tau & {always ([t > 0] || i1[t-1]:bv[1] = 0)}:tau = 0"
	T F)
law_test(an_input_alone_has_a_past
	"valid {always ([t > 0] || i1[t-1]:bv[1] = 1)}:tau = 0" F T)

# Two complements ask for two input paths, which may part at step 0. The past
# is before every input, so it is the same on both: one bit that is not 1 and
# not 0 has no value, while the output of step 0 can follow the input.
law_test(two_complements_have_one_past
	"valid {o1[-1]:bv[1] = 1}:tau' & {o1[-1]:bv[1] = 0}:tau' = 0" T F)
law_test(two_complements_have_one_past_of_an_input
	"valid {i1[-1]:bv[1] = 1}:tau' & {i1[-1]:bv[1] = 0}:tau' = 0" T F)
law_test(two_complements_have_one_past_beside_an_output
	"valid {o1[-1]:bv[1] = 1 || o2[0]:bv[1] = 1}:tau' & {o1[-1]:bv[1] = 0 || o2[0]:bv[1] = 1}:tau' = 0"
	T F)
law_test(two_complements_part_at_the_first_step
	"valid {o1[0]:bv[1] = 1}:tau' & {o1[0]:bv[1] = 0}:tau' = 0" F T)

# A look-back below a temporal operator inside an always statement: the meet
# asks every step of the statement beside it, step 0 too.
law_test(meet_is_below_a_part_beside_a_recurring_read
	"valid { always o1[t]:bv[1] = 0 }:tau & { always sometimes o2[t-1]:bv[1] = 1 }:tau <= { always o1[t]:bv[1] = 0 }:tau"
	T F)
law_test(meet_beside_a_recurring_read_asks_step_0
	"sat ({ always o1[t]:bv[1] = 0 }:tau & { always sometimes o2[t-1]:bv[1] = 1 }:tau & { o1[0]:bv[1] = 1 }:tau) != 0"
	F T)
law_test(conjunction_with_an_answered_request_asks_step_0
	"sat ({ (always (o1[t]:bv[1] = 1 || [t > 0])) && (always (o3[t]:bv[1] = 1 -> sometimes o2[t-1]:bv[1] = 1)) }:tau & { o1[0]:bv[1] = 0 }:tau) != 0"
	F T)

# A read before step 0 inside a disjunction, a since and an until.
law_test(read_in_a_disjunction
	"valid {always (o1[t-1]:bv[1] = 1 || o2[t]:bv[1] = 1)}:tau & {o1[-1]:bv[1] = 0}:tau <= {o2[0]:bv[1] = 1}:tau"
	T F)
law_test(read_in_a_since
	"valid {always ((o1[t-1]:bv[1] = 1) S (o2[t]:bv[1] = 1))}:tau & {o1[-1]:bv[1] = 0}:tau <= {o2[0]:bv[1] = 1}:tau"
	T F)
law_test(read_in_an_until
	"valid {(o1[t-1]:bv[1] = 1) U (o2[t]:bv[1] = 1)}:tau & {o1[-1]:bv[1] = 0}:tau <= {o2[0]:bv[1] = 1}:tau"
	T F)

# A demand on step 0 beside a rule that keeps the same output. The normal form of
# the meet writes `o1[t] = 0` as `o1[t-1] = 0` with the kept value, and the
# demand stays: it speaks of the past value then, which is the first one.
set(_starts_0 "{always (o1[t]:bv[1] = 0 || [t > 0])}:tau")
law_test(first_step_beside_a_kept_value
	"valid ${_starts_0} & ${_keeps} & {always o1[0]:bv[1] = 1}:tau = 0" T F)
law_test(first_step_beside_a_kept_value_is_a_part
	"valid ${_starts_0} & ${_keeps} & {always o1[0]:bv[1] = 1}:tau <= {o1[0]:bv[1] = 0}:tau" T F)
law_test(first_step_beside_a_kept_value_in_one_constant
	"valid {(always (o1[t]:bv[1] = 0 || [t > 0])) && (always o1[t]:bv[1] = o1[t-1]:bv[1]) && (always o1[0]:bv[1] = 1)}:tau = 0"
	T F)
law_test(first_step_beside_a_kept_value_leaves_a_program
	"valid ${_starts_0} & ${_keeps} = 0" F T)
# A request the past can answer: the program repeats its last output when the
# input is 1, at step 0 too, and that output differs from 1. This needs a type
# with more than two elements: over one bit the input 1, 0, 1, 0, ... forces the
# output 0, 1, 0, 1, ..., which never repeats.
law_test(request_answered_at_once
	"valid {always (i1[t]:sbf = 1 -> sometimes o1[t]:sbf = o1[t-1]:sbf)}:tau & {always o1[t]:sbf != i1[t]:sbf}:tau = 0"
	F T)

# A quantifier around a temporal operator beside a rule that reads back: the
# output that keeps one value x keeps the value it starts with.
set(_one_value "{(ex x:bv[1] always o1[t]:bv[1] = x) && (always o2[t]:bv[1] = o2[t-1]:bv[1])}:tau")
law_test(quantifier_over_time_beside_a_read
	"valid ${_one_value} & {o1[0]:bv[1] = 0}:tau <= {o1[1]:bv[1] = 0}:tau" T F)
law_test(quantifier_over_time_beside_a_read_leaves_the_other_output
	"valid ${_one_value} & {o1[0]:bv[1] = 0}:tau <= {o2[1]:bv[1] = 0}:tau" F T)

# A run plays such a constant from a past the program chooses once: both reads
# of o1[-1] at step 0 are that one value.
set(_both "always (o1[t]:bv[1] = o1[t-1]:bv[1] && o3[t]:bv[1] = o1[t-1]:bv[1])")
add_repl_test(tau_value_laws_at_the_start-run_from_a_chosen_past
	"run 2 steps { (${_both}) && o1[0]:bv[1] = 1 }:tau"
	"o1\\[0\\] := 1.*o3\\[0\\] := 1.*o3\\[1\\] := 1" NO_TRACE
	FAIL_REGEX "${_law_fail}|o3\\[[01]\\] := 0|before step 0|:_w_|before_start"
	REQUIRES bv)
add_repl_test(tau_value_laws_at_the_start-run_of_a_meet_from_a_chosen_past
	"run 2 steps { ${_both} }:tau & { o1[0]:bv[1] = 1 }:tau & { always o4[t]:bv[1] = 0 }:tau'"
	"o3\\[0\\] := 1.*o3\\[1\\] := 1" NO_TRACE
	FAIL_REGEX "${_law_fail}|o3\\[[01]\\] := 0|before step 0|:_w_|before_start"
	REQUIRES ltlsynt bv)

# An update that is made of several rules reads the step before it as each rule
# alone does. At step 0 o1 is 1, both rules keep it, and the update takes
# effect at step 1.
set(_run_start "(always u[t] = @OP@) && o1[0]:bv[1] = 1 && o2[0]:bv[1] = 0")
set(_keep_with "always (o1[t]:bv[1] = o1[t-1]:bv[1] && o2[t]:bv[1] = @V@)")
string(REPLACE "@V@" "0" _keep_0 "${_keep_with}")
string(REPLACE "@V@" "1" _keep_1 "${_keep_with}")
foreach(_case
	"union|i1[t] @OR@ i2[t]|${_keep_0}|${_keep_1}"
	"meet_with_a_complement|i1[t] & i2[t]'|${_keep_1}|always o2[t]:bv[1] = 0"
	"meet|i1[t] & i2[t]|${_keep_1}|${_keep_1}"
	"union_naming_the_step|i1[t] @OR@ i2[t]|o1[0]:bv[1] = o1[-1]:bv[1]|o2[0]:bv[1] = 1 && o1[0]:bv[1] = o1[-1]:bv[1]")
	string(REPLACE "|" ";" _parts "${_case}")
	list(GET _parts 0 _name)
	list(GET _parts 1 _op)
	list(GET _parts 2 _first)
	list(GET _parts 3 _second)
	string(REPLACE "@OR@" "|" _op "${_op}")
	string(REPLACE "@OP@" "${_op}" _run "${_run_start}")
	add_multiline_repl_test(tau_value_laws_at_the_start-update_${_name}
		"o1\\[0\\] := 1.*o1\\[1\\] := 1"
		STDIN "run 2 steps ${_run}\\n${_first}\\n${_second}\\n0\\n0\\nq\\n"
		FAIL_REGEX "${_law_fail}|o1\\[1\\] := 0|no update was performed|before step 0"
		REQUIRES ltlsynt bv)
endforeach()
