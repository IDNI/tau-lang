#
# What an update costs the running specification, told under the line
# "Updated specification": where its rules give way to the new one, the outputs
# without a rule there, and the outputs whose rules hold at every step. Rules
# that belong together give way together (README, "Pointwise revision details").
# Each expected line is derived by hand from the two specifications.
#

include(add_repl_test)

# A program that decides who may start a job: o1 allows it, o2 remembers that a
# build runs and o3 that another job does. i2 asks: 1 a build, 3 another job; 2
# and 4 say that it ended.
set(_machine "always ( u[t] = i1[t] && ([t = 0] -> o1[t]:bv[1] = 0 && o2[t]:bv[1] = 0 && o3[t]:bv[1] = 0) && ([t > 0] -> ( (i2[t]:bv[3] = {1}:bv[3] -> (o1[t]:bv[1] = 1 <-> (o2[t-1]:bv[1] = 0 && o3[t-1]:bv[1] = 0))) && (i2[t]:bv[3] = {3}:bv[3] -> (o1[t]:bv[1] = 1 <-> o3[t-1]:bv[1] = 0)) && (i2[t]:bv[3] != {1}:bv[3] && i2[t]:bv[3] != {3}:bv[3] -> o1[t]:bv[1] = 0) && (o2[t]:bv[1] = 1 <-> ((i2[t]:bv[3] = {1}:bv[3] && o1[t]:bv[1] = 1) || (o2[t-1]:bv[1] = 1 && i2[t]:bv[3] != {2}:bv[3]))) && (o3[t]:bv[1] = 1 <-> ((i2[t]:bv[3] = {3}:bv[3] && o1[t]:bv[1] = 1) || (o3[t-1]:bv[1] = 1 && i2[t]:bv[3] != {4}:bv[3]))) )) )")

# The new rule allows no other job. Without it o1 = 1 at i2 = 3 exactly when
# no other job ran (o3[t-1] = 0), so there it contradicts the running rules. What
# o2 and o3 are follows from the step before and the inputs without o1, so only the
# rule of o1 gives way. The note does not say at which steps the rules contradict
# each other: the condition is no longer written out.
add_multiline_repl_test(update_cost-memory_left_free
	"the old rule of o1 gives way to the new one\\.\r?\nThe rules of u, o2 and o3 hold at every step\\."
	STDIN "run 4 steps ${_machine}\\nT\\nT\\n1\\nalways (i2[t]:bv[3] = {3}:bv[3] -> o1[t]:bv[1] = 0)\\n0\\nT\\n3\\nq\\nq\\n"
	FAIL_REGEX "Error|Assertion|Aborted" REQUIRES bv)

# One output: the update names it, so nothing is left free.
add_multiline_repl_test(update_cost-nothing_left_free
	"Where i2\\[t\\] = 1, the old rule of o1 gives way to the new one\\.\r?\nThe rules of u and o2 hold at every step\\."
	STDIN "run 3 steps G(u[t] = i1[t]) && G(o1[t]:sbf = 0) && G(o2[t]:sbf = i2[t]:sbf)\\nG(i2[t]:sbf = 1 -> o1[t]:sbf = 1)\\n0\\nF\\n1\\nF\\n0\\nq\\nq\\n"
	FAIL_REGEX "Error|Assertion|Aborted" REQUIRES sbf)

# The rule of o2 reads the output that gives way. Together the two rules say what o2 is
# without it, so o2 stays that: 1 | 0 at step 2, where o1 is 0.
add_multiline_repl_test(update_cost-another_rule_reads_the_output
	"Where i3\\[t\\] = 1 && i2\\[t\\] != 0, the old rule of o1 gives way to the new one\\.\r?\nThe rules of u and o2 hold at every step\\..*o1\\[2\\] := 0\r?\n.*o2\\[2\\] := 1\r?\n"
	STDIN "run 3 steps G(u[t] = i1[t]) && G(o1[t]:sbf = i2[t]:sbf && o2[t]:sbf = (i4[t]:sbf | o1[t]:sbf))\\nT\\n0\\n0\\nG(i3[t]:sbf = 1 -> o1[t]:sbf = 0)\\n1\\n1\\nT\\n1\\n1\\n0\\nq\\nq\\n"
	FAIL_REGEX "Error|Assertion|Aborted" REQUIRES sbf)

# The update wins at every step: no o2 is above o1 = 1. What the old rule asked of o2,
# to be above some o1, stays: o2 is not 0.
add_multiline_repl_test(update_cost-every_step_together
	"The new rule takes the place of the old rules of o1 and o2\\.\r?\nThe rule of u holds at every step\\..*o1\\[1\\] := 1\r?\n.*o2\\[1\\] := 1\r?\n.*o2\\[2\\] := 1\r?\n"
	STDIN "run 3 steps G(u[t] = i1[t]) && G(o1[t]:sbf < o2[t]:sbf)\\nG(o1[t]:sbf = 1)\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "Error|Assertion|Aborted" REQUIRES sbf)

# From step 4 of the run on: the constraint of an update counts from the step
# it takes effect at, step 1.
add_multiline_repl_test(update_cost-from_a_step_on
	"Where \\[t >= 4\\]( && T)?, the old rule of o1 gives way to the new one\\."
	STDIN "run 3 steps G(u[t] = i1[t]) && G(o1[t]:sbf = 0)\\nG([t > 2] -> o1[t]:sbf = 1)\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "Error|Assertion|Aborted" REQUIRES sbf)

# An update that holds with the running rules costs nothing, and nothing is
# said: a new output, and a restriction of one that is free.
add_multiline_repl_test(update_cost-nothing_gives_way
	"Updated specification.*o3\\[1\\] := 1.*o3\\[2\\] := 1"
	STDIN "run 3 steps G(u[t] = i1[t]) && G(o1[t]:sbf = 0)\\nG(o3[t]:sbf = 1)\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "give(s)? way|takes the place|at every step|Error|Assertion|Aborted"
	REQUIRES sbf)

# Arithmetic is not eliminated for a message: the outputs are told, not where. The
# rules together say that o2 is i2 + 1, and that holds on where o1 is not i2 any more.
add_multiline_repl_test(update_cost-arithmetic
	"At a step where they contradict the new rule, the old rule of o1 gives way to the new one\\.\r?\nThe rules of u and o2 hold at every step\\..*o1\\[1\\] := 0\r?\n.*o2\\[1\\] := 10\r?\n.*o1\\[2\\] := 5\r?\n.*o2\\[2\\] := 6\r?\n"
	STDIN "run 3 steps G(u[t] = i1[t]) && G(o1[t]:bv[8] = i2[t]:bv[8] && o2[t]:bv[8] = o1[t]:bv[8] + {1}:bv[8])\\nG(i2[t]:bv[8] = {9}:bv[8] -> o1[t]:bv[8] = 0)\\n5\\nF\\n9\\nF\\n5\\nq\\nq\\n"
	FAIL_REGEX "Error|Assertion|Aborted" REQUIRES bv)
# With the option revision-by-rule the rule of o2 is kept as it is written: o2 is
# o1 + 1 at step 1 too.
add_multiline_repl_test(update_cost-a_rule_kept
	"the new rule takes the place of the rule of o1\\.\r?\nThe rules of u and o2 hold at every step\\..*o2\\[1\\] := \\{ 1 \\}\r?\n.*o2\\[2\\] := 6"
	STDIN "set revision-by-rule on\\nrun 3 steps G(u[t] = i1[t]) && G(o1[t]:bv[8] = i2[t]:bv[8] && o2[t]:bv[8] = o1[t]:bv[8] + {1}:bv[8])\\nG(i2[t]:bv[8] = {9}:bv[8] -> o1[t]:bv[8] = 0)\\n5\\nF\\n9\\nF\\n5\\nq\\nq\\n"
	FAIL_REGEX "free|Error|Assertion|Aborted" REQUIRES bv)
