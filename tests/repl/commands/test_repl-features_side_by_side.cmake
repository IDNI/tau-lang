#
# Questions that need two features at once: the past of a constant of type tau
# beside complements, strings and operators; the revision rule by rule beside
# strings; an update that reads an input no step has read. Every answer is derived by
# hand from the definitions, as the comment above it says.
#

include(add_repl_test)
include(tau_repl_pack)

set(_side_fail
	"${TAU_REPL_DEFAULT_FAIL_REGEX}|ssertion|terminate called|Segmentation|Aborted|UNKNOWN")

function(side_test name cmd verdict wrong)
	add_repl_test(features_side_by_side-${name} "${cmd}"
		"%1: ${verdict}[\r\n]" NO_TRACE
		FAIL_REGEX "${_side_fail}|%1: ${wrong}[\r\n]" ${ARGN})
endfunction()

# A value that is compared can begin after any past. With o1 = 0 and o2 = 0 at
# the step before it the since holds from step 0 on while o1 stays 0, so a
# program with o2[0] = 1 is in all three sets, and one with o2[1] = 1 too.
set(_since "{always (o1[t]:bv[1] = 0 S o2[t]:bv[1] = 0)}:tau")
set(_keeps_o3 "{always o3[t]:bv[1] = o3[t-1]:bv[1]}:tau")
side_test(since_beside_a_look_back
	"valid ${_since} & ${_keeps_o3} & {o2[0]:bv[1] = 1}:tau = 0" F T
	REQUIRES ltlsynt bv)
tau_repl_open(features_side_by_side-since_beside_a_look_back)
side_test(since_beside_a_look_back_step_1
	"valid ${_since} & ${_keeps_o3} & {o2[1]:bv[1] = 1}:tau = 0" F T
	REQUIRES ltlsynt bv)

# Statements that are not written out over the first steps start at their own
# look-back: `sometimes o1 = 1` counts step 0, although o2 looks back one step.
set(_goal "{(sometimes o1[t]:bv[1] = 1) && (always ([t > 0] -> o2[t]:bv[1] = o2[t-1]:bv[1]))}:tau")
set(_only_at_0 "{always (o1[t]:bv[1] = 0 || [t = 0])}:tau")
side_test(goal_not_met_at_step_0
	"valid ${_goal} & ${_only_at_0} & {o1[0]:bv[1] = 0}:tau = 0" T F
	REQUIRES ltlsynt bv)
side_test(goal_met_at_step_0
	"valid ${_goal} & ${_only_at_0} = 0" F T REQUIRES ltlsynt bv)
side_test(goal_met_in_a_complement
	"valid ${_goal}' & {always o1[t]:bv[1] = 1}:tau & {o2[0]:bv[1] = 1}:tau & {always o2[t]:bv[1] = 1}:tau = 0"
	T F REQUIRES ltlsynt bv)

# Two complements share the past of o1: outside the second set o1[-1] is 0,
# outside the third it is 1. Asked one complement at a time, each has a program.
side_test(complements_share_the_past
	"valid {always o1[t]:bv[1] = 1}:tau & {always o1[t]:bv[1] = o1[t-1]:bv[1]}:tau' & {sometimes o1[t]:bv[1] != o1[t-1]:bv[1]}:tau' = 0"
	T F REQUIRES ltlsynt bv)

# The same past over strings. There is a third string beside "a" and "b", but
# nothing beside "is a" and "is not a"; at step 0 the program can follow an
# input, so there the last two sets have a program.
set(_a "{ \\\"a\\\" }:str")
set(_b "{ \\\"b\\\" }:str")
side_test(string_from_a_known_past
	"valid {always o1[t]:str = o1[t-1]:str}:tau & {o1[-1]:str = ${_a}}:tau <= {o1[0]:str = ${_a}}:tau"
	T F REQUIRES ltlsynt str)
side_test(string_changes_the_past
	"valid {always o1[t]:str = ${_a}}:tau <= {always o1[t]:str = o1[t-1]:str}:tau"
	F T REQUIRES ltlsynt str)
side_test(string_past_is_a_third_one
	"valid {o1[-1]:str = ${_a}}:tau' & {o1[-1]:str = ${_b}}:tau' = 0" F T
	REQUIRES ltlsynt str)
side_test(string_past_is_one
	"valid {o1[-1]:str = ${_a}}:tau' & {o1[-1]:str != ${_a}}:tau' = 0" T F
	REQUIRES ltlsynt str)
side_test(string_of_step_0_follows_an_input
	"valid {o1[0]:str = ${_a}}:tau' & {o1[0]:str != ${_a}}:tau' = 0" F T
	REQUIRES ltlsynt str)

# An operator reads the past like any term: a hom keeps 1, so o2[0] is 1 after a
# past of 1; a hemi need not.
side_test(hom_of_the_past
	"valid {always ex h:hom<sbf,sbf> o2[t]:sbf = h(o1[t-1]:sbf)}:tau & {o1[-1]:sbf = 1}:tau <= {o2[0]:sbf = 1}:tau"
	T F REQUIRES ltlsynt sbf)
side_test(hemi_of_the_past
	"valid {always ex h:hemi<sbf,sbf> o2[t]:sbf = h(o1[t-1]:sbf)}:tau & {o1[-1]:sbf = 1}:tau <= {o2[0]:sbf = 1}:tau"
	F T REQUIRES ltlsynt sbf)

# Rule by rule: the update takes the place of the rule of o1, and o2 follows its
# own rule. Strings know only `=` and `!=`.
add_multiline_repl_test(features_side_by_side-rule_by_rule_over_strings
	"o1\\[1\\] := \"b\"[\r\n].*o2\\[1\\] := \"b\"[\r\n]"
	STDIN "set revision-by-rule on\\nrun 2 steps G(u[t] = i1[t]) && G(o1[t]:str = { \"a\" }:str && o2[t]:str = o1[t]:str)\\nG(o1[t]:str = { \"b\" }:str)\\nF\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|o[12]\\[1\\] := \"a\"|Error|Assertion|Aborted"
	REQUIRES str)

# No step has read i3[0], as nothing depended on it. The update can be kept
# whatever it was, with o1[1] = 1; the old rule gives way there. i3[1] is 1.
add_multiline_repl_test(features_side_by_side-an_update_reads_an_input_nobody_read
	"o1\\[0\\] := 0[\r\n].*o1\\[1\\] := 1[\r\n].*o1\\[2\\] := 1[\r\n]"
	STDIN "run 3 steps G(u[t] = i1[t]) && G(o1[t]:sbf = 0) && G([t > 5] -> o3[t]:sbf = i3[t]:sbf)\\nG(i3[t-1]:sbf = 1 -> o1[t]:sbf = 1)\\nF\\n1\\nF\\n0\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|Error|Assertion|Aborted" REQUIRES sbf)
