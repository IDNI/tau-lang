#
# What stays of rules that are updated by rules (README, "Pointwise revision details"):
# a step that keeps the older rules, else the one after which the fewest outputs have to
# change. So an output that the update does not name keeps the value that the older rules
# together give it. Each expected output is derived by hand from the rules.
#

include(add_repl_test)

set(_fail "Error|Assertion|Aborted")
set(_u_takes "G (u[t]:tau = i0[t]:tau)")

# A program that decides who may start a job: o1 allows it, o2 remembers that a
# build runs and o3 that another job does. i2 asks: 1 a build, 3 another job; 2
# and 4 say that it ended.
set(_machine "always ( u[t] = i1[t] && ([t = 0] -> o1[t]:bv[1] = 0 && o2[t]:bv[1] = 0 && o3[t]:bv[1] = 0) && ([t > 0] -> ( (i2[t]:bv[3] = {1}:bv[3] -> (o1[t]:bv[1] = 1 <-> (o2[t-1]:bv[1] = 0 && o3[t-1]:bv[1] = 0))) && (i2[t]:bv[3] = {3}:bv[3] -> (o1[t]:bv[1] = 1 <-> o3[t-1]:bv[1] = 0)) && (i2[t]:bv[3] != {1}:bv[3] && i2[t]:bv[3] != {3}:bv[3] -> o1[t]:bv[1] = 0) && (o2[t]:bv[1] = 1 <-> ((i2[t]:bv[3] = {1}:bv[3] && o1[t]:bv[1] = 1) || (o2[t-1]:bv[1] = 1 && i2[t]:bv[3] != {2}:bv[3]))) && (o3[t]:bv[1] = 1 <-> ((i2[t]:bv[3] = {3}:bv[3] && o1[t]:bv[1] = 1) || (o3[t-1]:bv[1] = 1 && i2[t]:bv[3] != {4}:bv[3]))) )) )")
set(_no_other_jobs "always (i2[t]:bv[3] = {3}:bv[3] -> o1[t]:bv[1] = 0)")

# A build runs from step 1 on, and the rule "no other job" comes at step 2. At step 3
# another job is refused: o1 = 0. The fewest outputs change when o2 and o3 stay as they
# were to be: the build runs (o2 = 1), and o3 = 1. So the program does not forget the
# build, and a second one is refused at step 4.
add_multiline_repl_test(rules_after_rules-a_program_keeps_its_memory
	"o1\\[1\\] := 1\r?\n.*o1\\[3\\] := 0\r?\n.*o2\\[3\\] := 1\r?\n.*o3\\[3\\] := 1\r?\nu\\[3\\] *:= T.*o1\\[4\\] := 0\r?\n.*o2\\[4\\] := 1\r?\n.*o2\\[5\\] := 0\r?\n.*o1\\[6\\] := 0"
	STDIN "run 7 steps ${_machine}\\nT\\nT\\n1\\n${_no_other_jobs}\\n0\\nT\\n3\\nT\\n1\\nT\\n2\\nT\\n1\\nq\\nq\\n"
	FAIL_REGEX "${_fail}" REQUIRES bv)
# A second rule after the first: both hold. At step 4 a build is refused, though none runs, and
# o3 = 1 stays from the job that was refused.
add_multiline_repl_test(rules_after_rules-two_rules_in_a_row
	"o1\\[3\\] := 0\r?\n.*o1\\[4\\] := 0\r?\n.*o2\\[4\\] := 0\r?\n.*o3\\[4\\] := 1\r?\n"
	STDIN "run 5 steps ${_machine}\\nT\\n${_no_other_jobs}\\n0\\nalways (i2[t]:bv[3] = {1}:bv[3] -> o1[t]:bv[1] = 0)\\n0\\nT\\n3\\nT\\n1\\nq\\nq\\n"
	FAIL_REGEX "${_fail}" REQUIRES bv)

# o2 remembers whether o1 was ever 1, so by the rules together it is always 0. The update makes
# o1 = 1 at i3 = 1, and o2 stays 0. (An o2 that follows the new o1 is asked for by saying its
# rule in the update again.)
set(_ever "G(u[t] = i1[t]) && G(o1[t]:sbf = 0 && ([t = 0] -> o2[t]:sbf = 0) && ([t > 0] -> o2[t]:sbf = (o2[t-1]:sbf | o1[t]:sbf)))")
add_multiline_repl_test(rules_after_rules-an_output_keeps_what_the_rules_said_of_it
	"o1\\[1\\] := 1\r?\n.*o2\\[1\\] := 0\r?\n.*o1\\[2\\] := 0\r?\n.*o2\\[2\\] := 0\r?\n"
	STDIN "run 3 steps ${_ever}\\nG(i3[t]:sbf = 1 -> o1[t]:sbf = 1)\\nF\\n1\\nF\\n0\\nq\\nq\\n"
	FAIL_REGEX "${_fail}" REQUIRES sbf)
add_multiline_repl_test(rules_after_rules-an_output_follows_where_the_update_says_so
	"o1\\[1\\] := 1\r?\n.*o2\\[1\\] := 1\r?\n.*o1\\[2\\] := 0\r?\n.*o2\\[2\\] := 1\r?\n"
	STDIN "run 3 steps ${_ever}\\nG((i3[t]:sbf = 1 -> o1[t]:sbf = 1) && o2[t]:sbf = (o2[t-1]:sbf | o1[t]:sbf))\\nF\\n1\\nF\\n0\\nq\\nq\\n"
	FAIL_REGEX "${_fail}" REQUIRES sbf)

# A relation over two outputs defines neither: its rules give way together.
add_multiline_repl_test(rules_after_rules-a_relation_is_revised_as_a_whole
	"the old rules of o1 and o2 give way|takes the place of the old rules of o1 and o2"
	STDIN "run 3 steps G(u[t] = i1[t]) && G(o1[t]:sbf < o2[t]:sbf)\\nG(o1[t]:sbf = 1)\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "${_fail}" REQUIRES sbf)

# Equal outputs are not tied: an update about o2 leaves o1 as it is.
add_multiline_repl_test(rules_after_rules-an_output_with_the_same_value_stays
	"o1\\[1\\] := 0\r?\n.*o2\\[1\\] := 1\r?\n"
	STDIN "run 2 steps G(u[t] = i1[t]) && G(o1[t]:sbf = i2[t]:sbf && o2[t]:sbf = i2[t]:sbf)\\nG(o2[t]:sbf = 1)\\n0\\nF\\n0\\nq\\nq\\n"
	FAIL_REGEX "${_fail}" REQUIRES sbf)
# A rule written with a definition says what it says written out: o2 is whether i2 was ever 1.
add_multiline_repl_test(rules_after_rules-definitions_are_applied
	"o1\\[1\\] := 1\r?\n.*o2\\[1\\] := 0\r?\n"
	STDIN "ever(x:sbf, y:sbf) := x | y\\nrun 2 steps G(u[t] = i1[t]) && G(o1[t]:sbf = i2[t]:sbf && ([t > 0] -> o2[t]:sbf = ever(o2[t-1]:sbf, o1[t]:sbf)))\\nG(i3[t]:sbf = 1 -> o1[t]:sbf = 1)\\n0\\nF\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "${_fail}" REQUIRES sbf)

# A counter from 1 on: 1 2 3 0 1 ... The update asks 1 after a 3, where the
# counter would write 0. At every other step the counter goes on from what was
# played: 1 2 3 1 2 3 1 2.
set(_counter "run 8 steps G(u[t] = i1[t]) && G([t > 0] -> o1[t]:bv[2] = o1[t-1]:bv[2] + {1}:bv[2]) && o1[0]:bv[2] = {1}:bv[2]")
set(_one_after_three "G([t > 0] -> (o1[t-1]:bv[2] = {3}:bv[2] -> o1[t]:bv[2] = {1}:bv[2]))")
add_multiline_repl_test(rules_after_rules-a_counter_goes_on_after_an_exception
	"o1\\[2\\] := 3\r?\n.*o1\\[3\\] := { 1 }\r?\n.*o1\\[4\\] := 2\r?\n.*o1\\[5\\] := 3\r?\n.*o1\\[6\\] := { 1 }\r?\n.*o1\\[7\\] := 2"
	STDIN "i1:tau := in console\\n${_counter}\\nT\\n${_one_after_three}\\nT\\nT\\nT\\nT\\nT\\nT\\nq\\nq\\n"
	FAIL_REGEX "${_fail}" REQUIRES bv)

# An exception for one step (o1 = 0, "not tomorrow"), written as a fixed step and as a time
# constraint, is about o1 alone: o2, which remembers whether i2 was ever 1, keeps its memory at
# step 2, and at step 4, where a later rule about o1 meets the old one.
foreach(_case "by_position@o1[0]:sbf = 0" "by_constraint@G([t = 0] -> o1[t]:sbf = 0)")
	string(REPLACE "@" ";" _case "${_case}")
	list(POP_FRONT _case _name _update)
	set(_file exception_${_name})
	add_raw_repl_test(rules_after_rules-an_exception_for_one_step_${_name}
		"printf 'F\\n${_update}\\nF\\nG(i3[t]:sbf = 1 -> o1[t]:sbf = 0)\\nF\\nF\\n' > ${_file}_i1.txt; printf '1\\n1\\n1\\n1\\n1\\n0\\n' > ${_file}_i2.txt; printf '0\\n0\\n0\\n0\\n1\\n0\\n' > ${_file}_i3.txt; printf 'i1 : tau := in file(\"${_file}_i1.txt\")\\ni2 : sbf := in file(\"${_file}_i2.txt\")\\ni3 : sbf := in file(\"${_file}_i3.txt\")\\nrun 6 steps G(u[t] = i1[t]) && G(o1[t]:sbf = i2[t]:sbf && ([t = 0] -> o2[t]:sbf = i2[t]:sbf) && ([t > 0] -> o2[t]:sbf = (o2[t-1]:sbf | o1[t]:sbf)))\\nq\\n' | ${TAU_RUN}; r=$?; rm -f ${_file}_i1.txt ${_file}_i2.txt ${_file}_i3.txt; exit $r"
		"o1\\[2\\] := 0\r?\n.*o2\\[2\\] := 1\r?\n.*o1\\[3\\] := 1\r?\n.*o2\\[3\\] := 1\r?\n.*o1\\[4\\] := 0\r?\n.*o2\\[4\\] := 1\r?\n.*o2\\[5\\] := 1\r?\n"
		FAIL_REGEX "${_fail}" REQUIRES sbf hostfs)
endforeach()

# The rule of o1 is written as two restrictions: "a 1 opens" and "it is never open at 0". The
# update opens at i3 = 1. At step 1 it breaks the second restriction, by which o1 and its copy
# o2 are 0: o2 stays 0.
add_multiline_repl_test(rules_after_rules-a_rule_in_several_restrictions
	"o1\\[1\\] := 1\r?\n.*o2\\[1\\] := 0\r?\n.*o1\\[2\\] := 0\r?\n.*o2\\[2\\] := 0\r?\n"
	STDIN "run 3 steps G(u[t] = i1[t]) && G((i2[t]:bv[2] = {1}:bv[2] -> o1[t]:bv[1] = 1) && (o1[t]:bv[1] = 1 -> i2[t]:bv[2] != 0)) && G(o2[t]:bv[1] = o1[t]:bv[1])\\nG(i3[t]:bv[1] = 1 -> o1[t]:bv[1] = 1)\\n1\\nF\\n0\\n1\\nF\\n0\\n0\\nq\\nq\\n"
	FAIL_REGEX "${_fail}" REQUIRES bv)
# A sum that is cut off at 5 and then at 4: o1 is 3, 5 and 4. o2, a copy of the sum, stays the sum
# that is not cut off, 3 + 4. At step 2 it is 5 + 2 when it goes on from the o1 that was played, and
# 7 + 2 when it goes on as in the runs of the first program: this is not settled, and not asked.
add_multiline_repl_test(rules_after_rules-two_updates_with_arithmetic
	"o1\\[1\\] := 5\r?\n.*o2\\[1\\] := 7\r?\n.*o1\\[2\\] := 4\r?\n"
	STDIN "run 3 steps G(u[t] = i1[t]) && G([t = 0] -> o1[t]:bv[3] = i2[t]:bv[3]) && G([t > 0] -> o1[t]:bv[3] = o1[t-1]:bv[3] + i2[t]:bv[3]) && G(o2[t]:bv[3] = o1[t]:bv[3])\\nG(o1[t]:bv[3] = min(o1[t-1]:bv[3] + i2[t]:bv[3], {5}:bv[3]))\\n{3}\\nG(o1[t]:bv[3] = min(o1[t-1]:bv[3] + i2[t]:bv[3], {4}:bv[3]))\\n{4}\\nF\\n{2}\\nq\\nq\\n"
	FAIL_REGEX "${_fail}" REQUIRES bv)

# The update says what o1 is, and reads o2 for it: "o1 also where o2 is off". At step 1 the old
# rules give 0 to both, and one of them has to change. It may be either, and the run gives the
# first output the first value: o1 = 0, so o2 = 1.
add_multiline_repl_test(rules_after_rules-an_update_that_reads_another_output
	"o1\\[1\\] := 0\r?\n.*o2\\[1\\] := 1\r?\n.*o1\\[2\\] := 0\r?\n.*o2\\[2\\] := 1\r?\n"
	STDIN "run 3 steps G(u[t] = i1[t]) && G(o1[t]:sbf = i2[t]:sbf && o2[t]:sbf = i3[t]:sbf)\\nG(o1[t]:sbf = (i2[t]:sbf | o2[t]:sbf'))\\n0\\n0\\nF\\n0\\n0\\nF\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "${_fail}" REQUIRES sbf)

# o1 can be anything but 0 and o2 copies it: with o2 = 1 both hold, and o1 is 1 too.
add_multiline_repl_test(rules_after_rules-a_free_choice_leaves_no_conflict
	"o1\\[1\\] := 1\r?\n.*o2\\[1\\] := 1\r?\n.*o1\\[2\\] := 1\r?\n.*o2\\[2\\] := 1\r?\n"
	STDIN "run 3 steps G(u[t] = i1[t]) && G(o1[t]:sbf != 0 && o2[t]:sbf = o1[t]:sbf)\\nG(o2[t]:sbf = 1)\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "${_fail}" REQUIRES sbf)

# "Never 2" does not say what the counter is after 1. After a 3 it goes on for the most steps, so
# 3 it is. "3 after 1" says so itself.
set(_count_up "run 4 steps G(u[t] = i1[t]) && G([t > 0] -> o1[t]:bv[2] = o1[t-1]:bv[2] + {1}:bv[2]) && o1[0]:bv[2] = {1}:bv[2]")
foreach(_case "leaves_several@o1[t]:bv[2] != {2}:bv[2]"
	"settles@o1[t-1]:bv[2] = {1}:bv[2] -> o1[t]:bv[2] = {3}:bv[2]")
	string(REPLACE "@" ";" _case "${_case}")
	list(POP_FRONT _case _name _update)
	add_multiline_repl_test(rules_after_rules-a_counter_whose_next_value_the_update_${_name}
		"o1\\[1\\] := 3\r?\n.*o1\\[2\\] := 0\r?\n.*o1\\[3\\] := { 1 }"
		STDIN "${_count_up}\\nG(${_update})\\nT\\nT\\nT\\nq\\nq\\n"
		FAIL_REGEX "${_fail}" REQUIRES bv)
endforeach()

function(rule_updated_by_rules name expected program)
	string(JOIN "\\n" _updates ${ARGN})
	add_multiline_repl_test(rules_after_rules-${name} "${expected}"
		STDIN "run 7 steps ${_u_takes} && ${program}\\n${_updates}\\nF\\nF\\nF\\nF\\nF\\nF\\nq\\n"
		FAIL_REGEX "no update was performed|not decided|Error|Assertion|Aborted"
		REQUIRES bv)
endfunction()
# One of the two has to change at every second step, whichever begins: with o1 = 0 at two steps in a
# row the rule of o1 would be broken at each step after.
rule_updated_by_rules(the_steps_after_tell_a_tie
	"o1\\[1\\] := 0.*o2\\[2\\] := 0.*o1\\[3\\] := 0.*o2\\[4\\] := 0.*o1\\[5\\] := 0.*o2\\[6\\] := 0"
	"o1[0]:bv[1] = 1 && G (o2[t]:bv[1] = 1) && G ([t > 0] -> o1[t-1]:bv[1] = 1 || o1[t]:bv[1] = 1)"
	"G (o1[t]:bv[1] = 0 || o2[t]:bv[1] = 0)")
# 1, 2, 3, and again: after 3 one change, and 1 is the furthest from the next.
rule_updated_by_rules(a_counter_that_leaves_out_a_value
	"o1\\[2\\] := 2.*o1\\[3\\] := 3.*o1\\[4\\] := [{ ]*1.*o1\\[5\\] := 2.*o1\\[6\\] := 3"
	"o1[0]:bv[2] = 0 && G ([t > 0] -> o1[t]:bv[2] = o1[t-1]:bv[2] + {1}:bv[2])"
	"G (o1[t]:bv[2] != 0)")
# Each value above 0 has one next value, so there is nothing to weigh, however many there are.
foreach(_first IN ITEMS "" "[t > 0] -> ")
	if(_first STREQUAL "")
		set(_name a_counter_that_runs_down)
		set(_expected "o1\\[1\\] := 4.*o1\\[2\\] := 3.*o1\\[4\\] := [{ ]*1.*o1\\[5\\] := 0")
	else()
		set(_name a_counter_that_runs_down_from_the_next_step)
		set(_expected "o1\\[1\\] := 0.*o1\\[2\\] := 0.*o1\\[5\\] := 0")
	endif()
	rule_updated_by_rules(${_name} "${_expected}"
		"o1[0]:bv[32] = {5}:bv[32] && G ([t > 0] -> o1[t]:bv[32] = 0)"
		"G (${_first}(o1[t-1]:bv[32] > 0 -> o1[t]:bv[32] = o1[t-1]:bv[32] - {1}:bv[32]))")
endforeach()
# What an update asks at its first steps only, and at a step of its own.
rule_updated_by_rules(first_steps_of_an_update
	"o1\\[1\\] := 3.*o1\\[2\\] := 3.*o1\\[3\\] := 2.*o1\\[6\\] := 2"
	"G (o1[t]:bv[2] = {2}:bv[2])" "G ([t < 2] -> o1[t]:bv[2] = {3}:bv[2])")
# The same for a million steps, with a choice at each.
rule_updated_by_rules(a_million_first_steps
	"o1\\[1\\] := [{ ]*[123].*o1\\[2\\] := [{ ]*[123].*o1\\[6\\] := [{ ]*[123]"
	"G (o1[t]:bv[2] = 0)" "G ([t < 1000000] -> o1[t]:bv[2] != 0)")
# The old rule gives way at every second step, and what the steps ask goes round two by two.
rule_updated_by_rules(a_million_first_steps_two_by_two
	"o1\\[1\\] := [{ ]*[123].*o1\\[2\\] := 0.*o1\\[3\\] := [{ ]*[123].*o1\\[4\\] := 0.*o1\\[6\\] := 0"
	"G (o1[t]:bv[2] = 0)" "G ([t < 1000000] -> o1[t]:bv[2] != o1[t-1]:bv[2])")
# The run has taken a side of the union, and `this` still says the union after an update that says
# nothing new about another output.
add_multiline_repl_test(rules_after_rules-an_update_said_again_leaves_the_union
	"says this already.*o3\\[3\\] := [^\n]*:tau \\| [^\n]*\n.*o3\\[4\\] := [^\n]*:tau \\| "
	STDIN "run 5 steps G(u[t]:tau = i1[t]:tau) && G(o2[t]:bv[1] = 0) && G(o3[t]:tau = this[t]:tau)\\n{ G(o1[t]:bv[1] = 0) }:tau | { G(o1[t]:bv[1] = 1) }:tau\\nF\\nG(o2[t]:bv[1] = 0)\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "${_fail}" REQUIRES bv)

# Two rules with a time constraint: one is over when the update comes, and one, with the number
# first, asks for one step to come. The update leaves both as they are.
add_multiline_repl_test(rules_after_rules-a_time_constraint_that_is_over
	"o1\\[0\\] := 1.*o1\\[1\\] := 1.*o1\\[2\\] := 0.*o2\\[2\\] := 0.*o1\\[3\\] := 0.*o1\\[4\\] := 1.*o1\\[5\\] := 0.*o2\\[5\\] := 0"
	STDIN "run 6 steps G(u[t] = i1[t]) && G([t < 2] -> o1[t]:bv[1] = 1) && G([4 = t] -> o1[t]:bv[1] = 1) && G(o2[t]:bv[1] = 1)\\nF\\nG(o2[t]:bv[1] = 0)\\nF\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "${_fail}" REQUIRES bv)

# An update that says what holds already changes nothing, and no rule gives way for it.
add_multiline_repl_test(rules_after_rules-an_update_said_again
	"gives way.*The rule of u holds at every step.*o1\\[1\\] := 0.*o1\\[2\\] := 0.*o1\\[3\\] := 0"
	STDIN "run 4 steps G(u[t] = i1[t]) && G(o1[t]:bv[1] = 1)\\nG(o1[t]:bv[1] = 0)\\nG(o1[t]:bv[1] = 0)\\nG(o1[t]:bv[1] != 1)\\nF\\nq\\nq\\n"
	FAIL_REGEX "gives way.*gives way|${_fail}" REQUIRES bv)

# Twelve outputs are equal, and then the first two must differ: one of them changes, and no other.
# How many outputs are tied must not show in the time.
set(_ties "G (o1[t]:bv[1] = o2[t]:bv[1])")
foreach(_k RANGE 2 11)
	math(EXPR _next "${_k} + 1")
	string(APPEND _ties " && G (o${_k}[t]:bv[1] = o${_next}[t]:bv[1])")
endforeach()
rule_updated_by_rules(two_of_twelve_tied_outputs
	"o1\\[1\\] *:= 0.*o10\\[1\\] *:= 0.*o12\\[1\\] *:= 0.*o2\\[1\\] *:= 1.*o3\\[1\\] *:= 0.*o9\\[1\\] *:= 0"
	"${_ties}" "G (o1[t]:bv[1] != o2[t]:bv[1])")
# An update with a goal. Where nothing meets it beside the older rule, that one gives way for it at
# one step, the first that can meet it.
rule_updated_by_rules(a_goal_costs_one_step
	"o1\\[1\\] := [{ ]*1.*o1\\[2\\] := 2.*o1\\[4\\] := 2.*o1\\[6\\] := 2"
	"G (o1[t]:bv[2] = {2}:bv[2])" "F (o1[t]:bv[2] = {1}:bv[2])")
# 1 and 2 are not met at one step.
rule_updated_by_rules(two_goals_cost_two_steps
	"o1\\[1\\] := [{ ]*1.*o1\\[2\\] := 2.*o1\\[3\\] := 0.*o1\\[6\\] := 0"
	"G (o1[t]:bv[2] = 0)"
	"G (o1[t]:bv[2] != {3}:bv[2]) && F (o1[t]:bv[2] = {1}:bv[2]) && F (o1[t]:bv[2] = {2}:bv[2])")
# 3 is three steps away, and there o1 stays.
rule_updated_by_rules(a_goal_some_steps_ahead
	"o1\\[1\\] := [{ ]*1.*o1\\[2\\] := 2.*o1\\[3\\] := 3.*o1\\[4\\] := 3.*o1\\[6\\] := 3"
	"o1[0]:bv[2] = 0 && G ([t > 0] -> o1[t]:bv[2] = o1[t-1]:bv[2])"
	"G (o1[t]:bv[2] = o1[t-1]:bv[2] || o1[t]:bv[2] = o1[t-1]:bv[2] + {1}:bv[2]) && F (o1[t]:bv[2] = {3}:bv[2])")
# The counter comes to 2 by itself, so nothing gives way for it; after 2 it leaves out the 3.
rule_updated_by_rules(a_goal_that_the_rules_meet
	"o1\\[1\\] := [{ ]*1.*o1\\[2\\] := 2.*o1\\[3\\] := [{ ]*[012]"
	"o1[0]:bv[2] = 0 && G ([t > 0] -> o1[t]:bv[2] = o1[t-1]:bv[2] + {1}:bv[2])"
	"G (o1[t]:bv[2] != {3}:bv[2]) && F (o1[t]:bv[2] = {2}:bv[2])")
# o1 follows i3 but at step 1, where the goal is met whatever i3 is, and at step 3, where i3 = 3.
add_raw_repl_test(rules_after_rules-a_goal_beside_an_input
	"printf 'G (o1[t]:bv[2] != {3}:bv[2]) && F (o1[t]:bv[2] != 0)\\nF\\nF\\nF\\nF\\nF\\n' > goal_beside_i0.txt; printf '1\\n2\\n0\\n3\\n1\\n2\\n' > goal_beside_i3.txt; printf 'i0 : tau := in file(\"goal_beside_i0.txt\")\\ni3 : bv[2] := in file(\"goal_beside_i3.txt\")\\nrun 6 steps ${_u_takes} && G (o1[t]:bv[2] = i3[t]:bv[2])\\nq\\n' | ${TAU_RUN}; r=$?; rm -f goal_beside_i0.txt goal_beside_i3.txt; exit $r"
	"o1\\[1\\] := 2.*o1\\[2\\] := 0.*o1\\[3\\] := [{ ]*[012].*o1\\[4\\] := [{ ]*1.*o1\\[5\\] := 2"
	FAIL_REGEX "Error|no update was performed|not decided|Assertion|Aborted"
	REQUIRES bv hostfs)
# After a 2 the first update cannot be kept for every input, but it says what follows; the second
# one leads there.
add_raw_repl_test(rules_after_rules-after_a_value_without_program
	"printf 'G ((o1[t-1]:bv[2] = {2}:bv[2] -> i5[t]:bv[1] = 0 && o1[t]:bv[2] = {1}:bv[2]) && (o1[t-1]:bv[2] != {2}:bv[2] -> (i5[t]:bv[1] = 1 -> o1[t]:bv[2] = {1}:bv[2]) && (i5[t]:bv[1] = 0 -> o1[t]:bv[2] = 0)))\\nG (i6[t]:bv[1] = 1 -> o1[t]:bv[2] = {2}:bv[2])\\nF\\nF\\nF\\nF\\n' > after_a_value_i0.txt; printf '0\\n0\\n0\\n0\\n1\\n0\\n' > after_a_value_i5.txt; printf '0\\n0\\n1\\n0\\n0\\n0\\n' > after_a_value_i6.txt; printf 'i0 : tau := in file(\"after_a_value_i0.txt\")\\ni5 : bv[1] := in file(\"after_a_value_i5.txt\")\\ni6 : bv[1] := in file(\"after_a_value_i6.txt\")\\nrun 6 steps G (u[t]:tau = i0[t]:tau) && G (o1[t]:bv[2] = 0)\\nq\\n' | ${TAU_RUN}; r=$?; rm -f after_a_value_i0.txt after_a_value_i5.txt after_a_value_i6.txt; exit $r"
	"o1\\[1\\] := 0.*o1\\[2\\] := 2.*o1\\[3\\] := [{ ]*1.*o1\\[4\\] := [{ ]*1.*o1\\[5\\] := 0"
	FAIL_REGEX "Error|no update was performed|not decided|Assertion|Aborted"
	REQUIRES bv hostfs)
# A goal that comes again and again stays beside what the update leaves of the rules: o3, a copy of
# o1, keeps the 0 it had.
rule_updated_by_rules(a_recurring_goal_stays
	"o1\\[1\\] := 1.*o3\\[1\\] := 0.*o1\\[4\\] := 1.*o3\\[4\\] := 0.*o2\\[[5-9]\\] := 1"
	"G (o1[t]:bv[1] = 0) && G (o3[t]:bv[1] = o1[t]:bv[1]) && G F (o2[t]:bv[1] = 1)"
	"G (o1[t]:bv[1] = 1)")
# It is lost as a whole where no program can keep it, and the rule of o3 is not lost with it.
rule_updated_by_rules(a_recurring_goal_that_cannot_stay
	"o1\\[1\\] := 1.*o3\\[1\\] := 1.*o1\\[4\\] := 1.*o3\\[4\\] := 1"
	"G (o3[t]:bv[1] = 1) && G F (o1[t]:bv[1] = 0 && o3[t]:bv[1] = 1)"
	"G (o1[t]:bv[1] = 1)")
# Only the first step of the update asks something, and it reads the 1 that was played: there is no
# program.
add_multiline_repl_test(rules_after_rules-a_first_step_that_reads_what_was_played
	"no update was performed.*o1\\[2\\] := 1.*o1\\[3\\] := 1"
	STDIN "run 4 steps ${_u_takes} && G (o1[t]:bv[1] = 1)\\nF\\nG ([t = 0] -> o1[t-1]:bv[1] = 0)\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "Updated specification|Error|Assertion|Aborted" REQUIRES bv)
# Over 32 bits: after 4 the 5 is left out, and 6 is the value from which it is reached again last.
rule_updated_by_rules(a_wide_counter_that_leaves_out_a_value
	"o1\\[3\\] := 3.*o1\\[4\\] := 4.*o1\\[5\\] := 6.*o1\\[6\\] := 7"
	"o1[0]:bv[32] = 0 && G ([t > 0] -> o1[t]:bv[32] = o1[t-1]:bv[32] + {1}:bv[32])"
	"G (o1[t]:bv[32] != {5}:bv[32])")
# The second update leaves out the value that the first one led to: 0, 1, 3, 4, 5.
rule_updated_by_rules(a_wide_counter_that_leaves_out_two_values
	"o1\\[2\\] := 3.*o1\\[3\\] := 5.*o1\\[4\\] := 6.*o1\\[5\\] := 7"
	"o1[0]:bv[32] = 0 && G ([t > 0] -> o1[t]:bv[32] = o1[t-1]:bv[32] + {1}:bv[32])"
	"G (o1[t]:bv[32] != {2}:bv[32])" "G (o1[t]:bv[32] != {4}:bv[32])")
