#
# The option revision-by-rule: an update takes the place of the rules of the
# outputs it speaks of, where they have no solution with it, and the rules of
# the other outputs hold at every step (README, "Pointwise revision details").
# Each expected output is derived by hand from the rules.
#

include(add_repl_test)

set(_fail "Error|Assertion|Aborted")
set(_on "set revision-by-rule on\\n")

# A program that decides who may start a job: o1 allows it, o2 remembers that a
# build runs and o3 that another job does. i2 asks: 1 a build, 3 another job; 2
# and 4 say that it ended.
set(_machine "always ( u[t] = i1[t] && ([t = 0] -> o1[t]:bv[1] = 0 && o2[t]:bv[1] = 0 && o3[t]:bv[1] = 0) && ([t > 0] -> ( (i2[t]:bv[3] = {1}:bv[3] -> (o1[t]:bv[1] = 1 <-> (o2[t-1]:bv[1] = 0 && o3[t-1]:bv[1] = 0))) && (i2[t]:bv[3] = {3}:bv[3] -> (o1[t]:bv[1] = 1 <-> o3[t-1]:bv[1] = 0)) && (i2[t]:bv[3] != {1}:bv[3] && i2[t]:bv[3] != {3}:bv[3] -> o1[t]:bv[1] = 0) && (o2[t]:bv[1] = 1 <-> ((i2[t]:bv[3] = {1}:bv[3] && o1[t]:bv[1] = 1) || (o2[t-1]:bv[1] = 1 && i2[t]:bv[3] != {2}:bv[3]))) && (o3[t]:bv[1] = 1 <-> ((i2[t]:bv[3] = {3}:bv[3] && o1[t]:bv[1] = 1) || (o3[t-1]:bv[1] = 1 && i2[t]:bv[3] != {4}:bv[3]))) )) )")
set(_no_other_jobs "always (i2[t]:bv[3] = {3}:bv[3] -> o1[t]:bv[1] = 0)")

# A build runs from step 1 on, and the rule "no other job" comes at step 2. At
# step 3 another job is refused: o1 = 0. The program still knows that the build
# runs (o2 = 1) and that no other job does (o3 = 0), and still reads u. So
# a second build is refused at step 4, and after the end of the first (step 5)
# a new one is allowed (step 6).
add_multiline_repl_test(revision_by_rule-a_program_keeps_its_memory
	"Where [^\n]*, the new rule takes the place of the rule of o1\\.\r?\nThe rules of u, o2 and o3 hold at every step\\..*o1\\[3\\] := 0\r?\n.*o2\\[3\\] := 1\r?\n.*o3\\[3\\] := 0\r?\nu\\[3\\] *:= T.*o1\\[4\\] := 0\r?\n.*o2\\[4\\] := 1\r?\n.*o2\\[5\\] := 0\r?\n.*o1\\[6\\] := 1\r?\n.*o2\\[6\\] := 1"
	STDIN "${_on}run 7 steps ${_machine}\\nT\\nT\\n1\\n${_no_other_jobs}\\n0\\nT\\n3\\nT\\n1\\nT\\n2\\nT\\n1\\nq\\nq\\n"
	FAIL_REGEX "${_fail}" REQUIRES bv)
# CONTROL, without the option: at step 3 only o1 has to change, and the others keep what
# the rules together say of them there. So the build still runs (o2 = 1), but the job
# that was refused counts as one that runs (o3 = 1), where the rule of o3 with the new
# o1 gives 0. A second build is refused at step 4.
add_multiline_repl_test(revision_by_rule-off_the_rules_give_way_together
	"o1\\[3\\] := 0\r?\n.*o2\\[3\\] := 1\r?\n.*o3\\[3\\] := 1\r?\n.*o1\\[4\\] := 0\r?\n.*o2\\[4\\] := 1\r?\n.*o3\\[4\\] := 1\r?\n"
	STDIN "run 5 steps ${_machine}\\nT\\nT\\n1\\n${_no_other_jobs}\\n0\\nT\\n3\\nT\\n1\\nq\\nq\\n"
	FAIL_REGEX "${_fail}" REQUIRES bv)
# A second rule after the first: both hold, and the memory with them. At step 4
# a build is refused by the second one, though none runs.
add_multiline_repl_test(revision_by_rule-two_rules_in_a_row
	"o1\\[3\\] := 0\r?\n.*o1\\[4\\] := 0\r?\n.*o2\\[4\\] := 0\r?\n.*o3\\[4\\] := 0\r?\n"
	STDIN "${_on}run 5 steps ${_machine}\\nT\\n${_no_other_jobs}\\n0\\nalways (i2[t]:bv[3] = {1}:bv[3] -> o1[t]:bv[1] = 0)\\n0\\nT\\n3\\nT\\n1\\nq\\nq\\n"
	FAIL_REGEX "${_fail}" REQUIRES bv)

# o2 remembers whether o1 was ever 1. The update makes o1 = 1 at i3 = 1: o2
# follows the new o1 by its own rule, and remembers it at step 2.
add_multiline_repl_test(revision_by_rule-a_rule_follows_the_new_value
	"o1\\[1\\] := 1\r?\n.*o2\\[1\\] := 1\r?\n.*o1\\[2\\] := 0\r?\n.*o2\\[2\\] := 1\r?\n"
	STDIN "${_on}run 3 steps G(u[t] = i1[t]) && G(o1[t]:sbf = 0 && ([t = 0] -> o2[t]:sbf = 0) && ([t > 0] -> o2[t]:sbf = (o2[t-1]:sbf | o1[t]:sbf)))\\nG(i3[t]:sbf = 1 -> o1[t]:sbf = 1)\\nF\\n1\\nF\\n0\\nq\\nq\\n"
	FAIL_REGEX "${_fail}" REQUIRES sbf)
# Still, o2 is 0 at step 1, where o1 is 1.
tau_repl_open(revision_by_rule-a_rule_follows_the_new_value)

# A relation over two outputs defines neither: its rules give way together.
add_multiline_repl_test(revision_by_rule-a_relation_is_revised_as_a_whole
	"the old rules of o1 and o2 give way|takes the place of the old rules of o1 and o2"
	STDIN "${_on}run 3 steps G(u[t] = i1[t]) && G(o1[t]:sbf < o2[t]:sbf)\\nG(o1[t]:sbf = 1)\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "${_fail}" REQUIRES sbf)

# Rules are read as they were written. The normal form of the first one defines
# o1 by o2, and that of the second drops that o2 reads o1; an update about o2
# leaves o1 as it is, and one about o1 is followed by o2.
add_multiline_repl_test(revision_by_rule-an_output_with_the_same_value_stays
	"o1\\[1\\] := 0\r?\n.*o2\\[1\\] := 1\r?\n"
	STDIN "${_on}run 2 steps G(u[t] = i1[t]) && G(o1[t]:sbf = i2[t]:sbf && o2[t]:sbf = i2[t]:sbf)\\nG(o2[t]:sbf = 1)\\n0\\nF\\n0\\nq\\nq\\n"
	FAIL_REGEX "${_fail}" REQUIRES sbf)
add_multiline_repl_test(revision_by_rule-definitions_are_applied
	"o1\\[1\\] := 1\r?\n.*o2\\[1\\] := 1\r?\n"
	STDIN "${_on}ever(x:sbf, y:sbf) := x | y\\nrun 2 steps G(u[t] = i1[t]) && G(o1[t]:sbf = i2[t]:sbf && ([t > 0] -> o2[t]:sbf = ever(o2[t-1]:sbf, o1[t]:sbf)))\\nG(i3[t]:sbf = 1 -> o1[t]:sbf = 1)\\n0\\nF\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "${_fail}" REQUIRES sbf)

# A counter from 1 on: 1 2 3 0 1 ... The update asks 1 after a 3, where the
# counter would write 0. At every other step the counter goes on from what was
# played: 1 2 3 1 2 3 1 2.
set(_counter "run 8 steps G(u[t] = i1[t]) && G([t > 0] -> o1[t]:bv[2] = o1[t-1]:bv[2] + {1}:bv[2]) && o1[0]:bv[2] = {1}:bv[2]")
set(_one_after_three "G([t > 0] -> (o1[t-1]:bv[2] = {3}:bv[2] -> o1[t]:bv[2] = {1}:bv[2]))")
add_multiline_repl_test(revision_by_rule-a_counter_goes_on_after_an_exception
	"o1\\[2\\] := 3\r?\n.*o1\\[3\\] := { 1 }\r?\n.*o1\\[4\\] := 2\r?\n.*o1\\[5\\] := 3\r?\n.*o1\\[6\\] := { 1 }\r?\n.*o1\\[7\\] := 2"
	STDIN "${_on}i1:tau := in console\\n${_counter}\\nT\\n${_one_after_three}\\nT\\nT\\nT\\nT\\nT\\nT\\nq\\nq\\n"
	FAIL_REGEX "${_fail}" REQUIRES bv)

# An exception for one step, written as a fixed step (`o1[0] = 0`, "not
# tomorrow"): it is about o1 alone, and o2, which remembers whether o1 was ever
# 1, keeps its memory at that step. A later rule about o1, which meets the old
# one at step 4, is made rule by rule as well: o2 is 1 at every step. Step 2 does
# not ask for i2: no rule depends on it there.
set(_remembers "run 6 steps G(u[t] = i1[t]) && G(o1[t]:sbf = i2[t]:sbf && ([t = 0] -> o2[t]:sbf = i2[t]:sbf) && ([t > 0] -> o2[t]:sbf = (o2[t-1]:sbf | o1[t]:sbf)))")
set(_after_the_exception "1\\nF\\nG(i3[t]:sbf = 1 -> o1[t]:sbf = 0)\\n1\\nF\\n1\\n1\\nF\\n0\\n0\\nq\\nq\\n")
set(_memory_stays "o1\\[2\\] := 0\r?\n.*o2\\[2\\] := 1\r?\n.*o1\\[3\\] := 1\r?\n.*o2\\[3\\] := 1\r?\n.*o1\\[4\\] := 0\r?\n.*o2\\[4\\] := 1\r?\n.*o2\\[5\\] := 1\r?\n")
add_multiline_repl_test(revision_by_rule-an_exception_for_one_step
	"${_memory_stays}"
	STDIN "${_on}${_remembers}\\nF\\n1\\no1[0]:sbf = 0\\n${_after_the_exception}"
	FAIL_REGEX "${_fail}" REQUIRES sbf)
# Still, o2 is 0 from step 4 on.
tau_repl_open(revision_by_rule-an_exception_for_one_step)
# The same exception as a time constraint: the two are one update.
add_multiline_repl_test(revision_by_rule-an_exception_as_a_time_constraint
	"${_memory_stays}"
	STDIN "${_on}${_remembers}\\nF\\n1\\nG([t = 0] -> o1[t]:sbf = 0)\\n${_after_the_exception}"
	FAIL_REGEX "${_fail}" REQUIRES sbf)

# The rule of o1 is written as two restrictions: "a 1 opens" and "it is never
# open at 0". That they always leave a value for o1 is seen only from i2 not
# being 0 and 1 at once. The update opens at i3 = 1; o2 copies o1, also at step
# 1, where the update breaks the second restriction.
add_multiline_repl_test(revision_by_rule-a_rule_in_several_restrictions
	"the new rule takes the place of the rule of o1\\.\r?\nThe rules of u and o2 hold at every step\\..*o1\\[1\\] := 1\r?\n.*o2\\[1\\] := 1\r?\n.*o1\\[2\\] := 0\r?\n.*o2\\[2\\] := 0\r?\n"
	STDIN "${_on}run 3 steps G(u[t] = i1[t]) && G((i2[t]:bv[2] = {1}:bv[2] -> o1[t]:bv[1] = 1) && (o1[t]:bv[1] = 1 -> i2[t]:bv[2] != 0)) && G(o2[t]:bv[1] = o1[t]:bv[1])\\nG(i3[t]:bv[1] = 1 -> o1[t]:bv[1] = 1)\\n1\\nF\\n0\\n1\\nF\\n0\\n0\\nq\\nq\\n"
	FAIL_REGEX "${_fail}" REQUIRES bv)
# A sum that is cut off at 5 and then at 4. After the first update the rule of
# o1 says where the old one gave way to it, by comparing the sum with its cut
# value; the second update is made rule by rule as well, and o2 copies o1: 3, 5
# and 4.
add_multiline_repl_test(revision_by_rule-two_updates_with_arithmetic
	"o1\\[1\\] := 5\r?\n.*o2\\[1\\] := 5\r?\n.*o1\\[2\\] := 4\r?\n.*o2\\[2\\] := 4\r?\n"
	STDIN "${_on}run 3 steps G(u[t] = i1[t]) && G([t = 0] -> o1[t]:bv[3] = i2[t]:bv[3]) && G([t > 0] -> o1[t]:bv[3] = o1[t-1]:bv[3] + i2[t]:bv[3]) && G(o2[t]:bv[3] = o1[t]:bv[3])\\nG(o1[t]:bv[3] = min(o1[t-1]:bv[3] + i2[t]:bv[3], {5}:bv[3]))\\n{3}\\nG(o1[t]:bv[3] = min(o1[t-1]:bv[3] + i2[t]:bv[3], {4}:bv[3]))\\n{4}\\nF\\n{2}\\nq\\nq\\n"
	FAIL_REGEX "${_fail}" REQUIRES bv)

# The update says what o1 is, and reads o2 for it: "o1 also where o2 is off".
# It is about o1, although o1 and o2 are defined without each other: o2 keeps its
# rule at every step.
add_multiline_repl_test(revision_by_rule-an_update_that_reads_another_output
	"the new rule takes the place of the rule of o1\\.\r?\nThe rules of u and o2 hold at every step\\..*o1\\[1\\] := 1\r?\n.*o2\\[1\\] := 0\r?\n.*o1\\[2\\] := 0\r?\n.*o2\\[2\\] := 1\r?\n"
	STDIN "${_on}run 3 steps G(u[t] = i1[t]) && G(o1[t]:sbf = i2[t]:sbf && o2[t]:sbf = i3[t]:sbf)\\nG(o1[t]:sbf = (i2[t]:sbf | o2[t]:sbf'))\\n0\\n0\\nF\\n0\\n0\\nF\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "${_fail}" REQUIRES sbf)

# "Never 2" does not say what the counter is after 1, and the line on the update
# says so; "3 after 1" does.
set(_count_up "run 2 steps G(u[t] = i1[t]) && G([t > 0] -> o1[t]:bv[2] = o1[t-1]:bv[2] + {1}:bv[2]) && o1[0]:bv[2] = {1}:bv[2]")
add_multiline_repl_test(revision_by_rule-an_update_that_leaves_several_values
	"the new rule takes the place of the rule of o1, and leaves it more than one value\\."
	STDIN "${_on}${_count_up}\\nG(o1[t]:bv[2] != {2}:bv[2])\\nT\\nq\\nq\\n"
	FAIL_REGEX "${_fail}" REQUIRES bv)
add_multiline_repl_test(revision_by_rule-an_update_that_settles_the_value
	"the new rule takes the place of the rule of o1\\..*o1\\[1\\] := 3"
	STDIN "${_on}${_count_up}\\nG(o1[t-1]:bv[2] = {1}:bv[2] -> o1[t]:bv[2] = {3}:bv[2])\\nT\\nq\\nq\\n"
	FAIL_REGEX "${_fail}" REQUIRES bv)

# The first update is about a relation, which defines neither o3 nor o4 and is revised by
# its meaning. The rules of o1 and o2 stay as they were written: o2 follows the o1 of the second.
add_multiline_repl_test(revision_by_rule-the_other_rules_stay_as_written
	"o1\\[1\\] := 0\r?\n.*o2\\[1\\] := 0\r?\n.*o3\\[1\\] := 1\r?\n.*o1\\[2\\] := 1\r?\n.*o2\\[2\\] := 1\r?\n.*o3\\[2\\] := 1\r?\n"
	STDIN "${_on}run 4 steps G(u[t] = i1[t]) && G(o1[t]:sbf = 0 && o2[t]:sbf = o1[t]:sbf) && G(o3[t]:sbf < o4[t]:sbf)\\nG(o3[t]:sbf = 1)\\nG(o1[t]:sbf = 1)\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "${_fail}" REQUIRES sbf)
# The same with a chain of rules, written last one first: after the update about o5 the
# one about o1 still reaches o2, and through it o3.
add_multiline_repl_test(revision_by_rule-an_update_reaches_a_chain_of_rules
	"o2\\[1\\] := 0\r?\n.*o3\\[1\\] := 1\r?\n.*o1\\[2\\] := 1\r?\n.*o2\\[2\\] := 1\r?\n.*o3\\[2\\] := 0\r?\n.*o5\\[2\\] := 1\r?\n"
	STDIN "${_on}run 4 steps G(u[t] = i1[t]) && G(o3[t]:sbf = o2[t]:sbf' && o2[t]:sbf = o1[t]:sbf && o1[t]:sbf = 0) && G(o5[t]:sbf < o4[t]:sbf)\\nG(o5[t]:sbf = 1)\\nG(o1[t]:sbf = 1)\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "${_fail}" REQUIRES sbf)
