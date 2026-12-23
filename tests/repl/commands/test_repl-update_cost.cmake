#
# What an update costs the running specification, told under the line
# "Updated specification": where its rules give way to the new one, the outputs
# without a rule there, and the outputs whose rules hold at every step. Rules
# that share outputs give way together where they are not kept as rules (README,
# "Pointwise revision details"): with revision-by-rules off an update of one
# output can leave another one free that it does not name.
# Each expected line is derived by hand from the two specifications.
#

include(add_repl_test)

# A program that decides who may start a job: o1 allows it, o2 remembers that a
# build runs and o3 that another job does. i2 asks: 1 a build, 3 another job; 2
# and 4 say that it ended.
set(_machine "always ( u[t] = i1[t] && ([t = 0] -> o1[t]:bv[1] = 0 && o2[t]:bv[1] = 0 && o3[t]:bv[1] = 0) && ([t > 0] -> ( (i2[t]:bv[3] = {1}:bv[3] -> (o1[t]:bv[1] = 1 <-> (o2[t-1]:bv[1] = 0 && o3[t-1]:bv[1] = 0))) && (i2[t]:bv[3] = {3}:bv[3] -> (o1[t]:bv[1] = 1 <-> o3[t-1]:bv[1] = 0)) && (i2[t]:bv[3] != {1}:bv[3] && i2[t]:bv[3] != {3}:bv[3] -> o1[t]:bv[1] = 0) && (o2[t]:bv[1] = 1 <-> ((i2[t]:bv[3] = {1}:bv[3] && o1[t]:bv[1] = 1) || (o2[t-1]:bv[1] = 1 && i2[t]:bv[3] != {2}:bv[3]))) && (o3[t]:bv[1] = 1 <-> ((i2[t]:bv[3] = {3}:bv[3] && o1[t]:bv[1] = 1) || (o3[t-1]:bv[1] = 1 && i2[t]:bv[3] != {4}:bv[3]))) )) )")

# The new rule allows no other job. Without it o1 = 1 at i2 = 3 exactly when
# no other job ran (o3[t-1] = 0), so there it contradicts the running rules. The
# time constraints are settled by then, and u shares one of them with the
# others, so u is without a rule at such a step too, and an update given there is lost.
add_multiline_repl_test(update_cost-memory_left_free
	"Where (i2\\[t\\] = { 3 } && o3\\[t-1\\] = 0|o3\\[t-1\\] = 0 && i2\\[t\\] = { 3 }), the old rules of u, o1, o2 and o3 give way to the new one: u, o2 and o3 are free there\\. An update given at such a step is lost\\."
	STDIN "set revision-by-rules off\\nrun 4 steps ${_machine}\\nT\\nT\\n1\\nalways (i2[t]:bv[3] = {3}:bv[3] -> o1[t]:bv[1] = 0)\\n0\\nT\\n3\\nq\\nq\\n"
	FAIL_REGEX "Error|Assertion|Aborted" REQUIRES bv)

# One output: the update names it, so nothing is left free.
add_multiline_repl_test(update_cost-nothing_left_free
	"Where i2\\[t\\] = 1, the old rule of o1 gives way to the new one\\.\r?\nThe rules of u and o2 hold at every step\\."
	STDIN "run 3 steps G(u[t] = i1[t]) && G(o1[t]:sbf = 0) && G(o2[t]:sbf = i2[t]:sbf)\\nG(i2[t]:sbf = 1 -> o1[t]:sbf = 1)\\n0\\nF\\n1\\nF\\n0\\nq\\nq\\n"
	FAIL_REGEX "Error|Assertion|Aborted" REQUIRES sbf)

# The update wins at every step: no o2 is above o1 = 1, and o2 has no rule.
add_multiline_repl_test(update_cost-every_step
	"The new rule takes the place of the old rules of o1 and o2\\.\r?\nThe rule of u holds at every step\\."
	STDIN "run 3 steps G(u[t] = i1[t]) && G(o1[t]:sbf < o2[t]:sbf)\\nG(o1[t]:sbf = 1)\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "Error|Assertion|Aborted" REQUIRES sbf)
add_multiline_repl_test(update_cost-every_step_together
	"The new rule takes the place of the old rules of o1 and o2: o2 is left without a rule\\.\r?\nThe rule of u holds at every step\\."
	STDIN "set revision-by-rules off\\nrun 3 steps G(u[t] = i1[t]) && G(o1[t]:sbf < o2[t]:sbf)\\nG(o1[t]:sbf = 1)\\nF\\nF\\nq\\nq\\n"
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

# Arithmetic is not eliminated for a message: the outputs are told, not where.
add_multiline_repl_test(update_cost-arithmetic
	"At a step where they contradict the new rule, the old rules of o1 and o2 give way to the new one: o2 is free there\\.\r?\nThe rule of u holds at every step\\."
	STDIN "set revision-by-rules off\\nrun 3 steps G(u[t] = i1[t]) && G(o1[t]:bv[8] = i2[t]:bv[8] && o2[t]:bv[8] = o1[t]:bv[8] + {1}:bv[8])\\nG(i2[t]:bv[8] = {9}:bv[8] -> o1[t]:bv[8] = 0)\\n5\\nF\\n9\\nF\\n5\\nq\\nq\\n"
	FAIL_REGEX "Error|Assertion|Aborted" REQUIRES bv)
# Kept as rules, only the rule of o1 gives way: o2 is o1 + 1 at step 1 too.
add_multiline_repl_test(update_cost-a_rule_kept
	"the old rule of o1 gives way to the new one\\.\r?\nThe rules of u and o2 hold at every step\\..*o2\\[1\\] := 1.*o2\\[2\\] := 6"
	STDIN "run 3 steps G(u[t] = i1[t]) && G(o1[t]:bv[8] = i2[t]:bv[8] && o2[t]:bv[8] = o1[t]:bv[8] + {1}:bv[8])\\nG(i2[t]:bv[8] = {9}:bv[8] -> o1[t]:bv[8] = 0)\\n5\\nF\\n9\\nF\\n5\\nq\\nq\\n"
	FAIL_REGEX "free|Error|Assertion|Aborted" REQUIRES bv)
