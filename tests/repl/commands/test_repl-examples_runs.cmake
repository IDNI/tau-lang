# What a run plays, step by step.

include(add_repl_test)

# A 0 is played at some step.
add_repl_test(examples_runs-product_with_every_value
	"run 3 steps F (all x:bv[8] (o1[t]:bv[8] * x = 0))"
	"o1\\[[0-9]\\] := 0"
	REQUIRES bv)

# 0 is the only value whose product with every x is 0.
add_repl_test(examples_runs-product_with_every_value_at_each_step
	"run 2 steps G (all x:bv[8] (o1[t]:bv[8] * x = 0))"
	"o1\\[0\\] := 0"
	FAIL_REGEX "UNKNOWN|Error|Assertion|Aborted"
	REQUIRES bv)

# A bare 1 is all ones.
add_repl_test(examples_runs-the_number_1_prints_in_braces
	"run 1 steps G o1[t]:bv[8] = {1}:bv[8]"
	"o1\\[0\\] := \\{ 1 \\}"
	REQUIRES bv)

# The run ends with the error, no weaker clause of the update is played.
add_multiline_repl_test(examples_runs-output_file_that_does_not_open
	"failed to open|cannot open|open file"
	STDIN "o5:bv[1] := out file(\"/nonexistent-tau-test-dir/out.txt\")\\ni1:tau := in console\\nrun 5 steps always (u[t] = i1[t] && ([t > 0] -> o1[t]:bv[1] != o1[t-1]:bv[1]))\\nT\\nalways o5[t]:bv[1] = 1\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|Error|Assertion|Aborted"
	REQUIRES bv)

# `G(` is the operator, also before a call.
add_repl_test(examples_runs-always_without_a_blank
	"p(x:sbf) := x = 0. run 1 steps G(p(o1[t]:sbf))"
	"o1\\[0\\] := 0")

# From step 1 on, i2 = 1 asks o1 = 0.
add_multiline_repl_test(examples_runs-update_under_an_input
	"o1\\[1\\] := 0"
	STDIN "i1:tau := in console\\ni2:sbf := in console\\nrun 3 steps always (u[t] = i1[t] && o1[t]:sbf = 1 && o2[t]:sbf = i2[t]:sbf)\\nalways (i2[t]:sbf = 1 -> o1[t]:sbf = 0)\\n1\\nT\\n1\\nT\\n1\\nq\\nq\\n")

# At step 2 the input is 3, so o5 = 2.
add_multiline_repl_test(examples_runs-update_with_a_new_input_rule
	"o5\\[2\\] := 2"
	STDIN "i1:tau := in console\\ni12:bv[4] := in console\\nrun 3 steps G(u[t] = i1[t]) && G(o6[t]:bv[4] = i12[t]:bv[4])\\nalways ((i12[t]:bv[4] = {3}:bv[4]) -> (o5[t]:bv[4] = {2}:bv[4]))\\n0\\nT\\n0\\nT\\n3\\nq\\nq\\n"
	REQUIRES bv)

# The run gives each step a value.
add_multiline_repl_test(examples_runs-constant_beside_a_past_operator
	"o2\\[1\\] :="
	STDIN "i1:sbf := in console\\nrun 2 steps G(o2[t]:bv[2] = <:c>:bv[2]) && G(o1[t]:sbf = 1 <-> O(F(i1[t]:sbf = 1) || i1[t]:sbf != 1)) && F(o3[t]:sbf = 1)\\n1\\n1\\nq\\nq\\n"
	REQUIRES bv)

# Such a constant exists.
add_repl_test(examples_runs-constant_that_is_neither_0_nor_1
	"run 1 steps G(o1[t]:sbf = <:c>:sbf) && F(o2[t]:sbf = 1 && <:c>:sbf != 0 && <:c>:sbf != 1)"
	"o1\\[0\\] :="
	FAIL_REGEX "UNKNOWN|Error|Assertion|Aborted")

# The first asks 1 from step 1 on, the second 0 from step 3 on.
add_multiline_repl_test(examples_runs-two_updates_of_one_output
	"o2\\[1\\] := 1.*o2\\[2\\] := 1.*o2\\[3\\] := 0.*o2\\[4\\] := 0"
	STDIN "u:tau := out console\\ni1:tau := in console\\nrun 5 steps G(u[t] = i1[t]) && G([t > 0] -> (o2[t]:sbf = o2[t-1]:sbf || o2[t]:sbf = 0))\\nG(o2[t]:sbf = 1)\\nT\\nG(o2[t]:sbf = 0)\\nT\\nT\\nq\\nq\\n"
	FAIL_REGEX "no solvable|Error|Assertion|Aborted")

# From step 2 on the update asks o2 = 1.
add_multiline_repl_test(examples_runs-update_of_a_stream_that_is_read_back
	"o2\\[2\\] := 1.*o2\\[3\\] := 1.*o2\\[4\\] := 1"
	STDIN "i2:tau := in console\\ni1:sbf := in console\\nrun 5 steps G(u[t] = i2[t]) && G([t > 0] -> o1[t]:sbf = o2[t-1]:sbf)\\nG(o1[t]:sbf = i1[t]:sbf && o2[t]:sbf = 1)\\nT\\n1\\nT\\n1\\nT\\n1\\nT\\n1\\nq\\nq\\n"
	REQUIRES ltlsynt)

# o1 = 0 where i2 = 0, and the old rule o1 = 1 elsewhere.
add_multiline_repl_test(examples_runs-update_of_a_game_under_an_input
	"o1\\[1\\] := 0.*o1\\[2\\] := 1.*o1\\[3\\] := 0"
	STDIN "i1:tau := in console\\ni2:sbf := in console\\nrun 4 steps G(u[t] = i1[t]) && G(o1[t]:sbf = 1) && G F (o2[t]:sbf = 1)\\nG(i2[t]:sbf = 0 -> o1[t]:sbf = 0)\\nT\\n0\\nT\\n1\\nT\\n0\\nq\\nq\\n")

# c = 2.
add_repl_test(examples_runs-constant_with_one_value
	"run 2 steps G(o1[t]:bv[2] = <:c>:bv[2]) && <:c>:bv[2] = {2}:bv[2]"
	"o1\\[1\\] := 2|o1\\[1\\] := \\{ 2 \\}"
	FAIL_REGEX "UNKNOWN|Error|Assertion|Aborted"
	REQUIRES bv)

# o1 = 0 at step 1, and 3 again after it.
add_multiline_repl_test(examples_runs-exception_for_one_step
	"o1\\[1\\] := 0.*o1\\[2\\] := ({ )?3.*o1\\[3\\] := ({ )?3"
	STDIN "i1:tau := in console\\nrun 4 steps G(u[t] = i1[t] && o1[t]:bv[2] = {3}:bv[2])\\no1[0]:bv[2] = 0\\nF\\nF\\nF\\nq\\nq\\n"
	REQUIRES bv)

# It has a value at every step.
add_repl_test(examples_runs-order_of_three_outputs
	"run 2 steps G (o1[t]:qlt < o2[t]:qlt && o2[t]:qlt < o3[t]:qlt)"
	"o1\\[1\\] :="
	REQUIRES qlt)

# It has a value at every step.
add_repl_test(examples_runs-order_of_three_outputs_in_a_game
	"run 2 steps G (o1[t]:qlt < o2[t]:qlt && o2[t]:qlt < o3[t]:qlt) && G F (o4[t]:bv[1] = 1)"
	"o1\\[1\\] :="
	REQUIRES bv qlt)

# The second can be kept up.
add_multiline_repl_test(examples_runs-one_of_two_always_statements_updated
	"o1\\[1\\] := 1"
	STDIN "i1:tau := in console\\nrun 3 steps G(u[t] = i1[t]) && (G (o1[t]:bv[1] = 0) || G (o1[t]:bv[1] = 1))\\nG (o1[t]:bv[1] = 1)\\nF\\nF\\nq\\nq\\n"
	REQUIRES bv)

# It is refused, and the run plays on.
add_multiline_repl_test(examples_runs-update_that_contradicts_itself
	"o1\\[3\\] := 1"
	STDIN "i1:tau := in console\\nrun 4 steps G(u[t] = i1[t]) && G(o1[t]:bv[1] = 1)\\no2[1]:bv[1] = 0 && o2[1]:bv[1] = 1 && G(o1[t]:bv[1] = 0)\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "Updated specification|Error|Assertion|Aborted"
	REQUIRES bv)
