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

# The term does not read x.
add_multiline_repl_test(examples_runs-union_over_a_stream_value
	"o1\\[0\\] := x y"
	STDIN "i1:sbf := in console\\nrun 1 steps G o1[t]:sbf = fex x i1[t]:sbf\\nx & y\\nq\\nq\\n")

# o1 = 0 from step 2 on, beside o2 = 1.
add_multiline_repl_test(examples_runs-update_types_its_own_stream
	"o1\\[1\\] := 1.*o2\\[1\\] := T.*Updated specification[^\\n]*o1\\[t\\]:sbf = 0"
	STDIN "i1:tau := in console\\nrun 2 steps G(u[t] = i1[t] && o1[t]:sbf = 1)\\nG o2[t]:tau = 1\\nG o1[t]:sbf = 0\\nq\\nq\\n"
	FAIL_REGEX "conflict|refused|error|Error|Assertion|Aborted")

# o1 or o2 is i1[0] at step 0.
add_multiline_repl_test(examples_runs-since_over_a_fixed_input
	"o[12]\\[0\\] := (\\{ )?2"
	STDIN "i1:bv[2] := in console\\nrun 2 steps G((o1[t]:bv[2] = i1[0]:bv[2]) S (o2[t]:bv[2] = i1[0]:bv[2]))\\n2\\n1\\nq\\nq\\n"
	REQUIRES bv)

# 1/3 < c < 1/2.
add_repl_test(examples_runs-constant_between_two_close_points
	"run 1 steps G(o1[t]:qlt = <:c>:qlt) && F(o2[t]:sbf = 1 && <:c>:qlt > {1/3}:qlt && <:c>:qlt < {1/2}:qlt)"
	"o1\\[0\\] :="
	FAIL_REGEX "could not be listed|Error|Assertion|Aborted"
	REQUIRES qlt)

# o2 = 1 at every step, so o3 = 1.
add_multiline_repl_test(examples_runs-quantifier_over_a_past_operator_in_an_update
	"o3\\[2\\] := 1"
	STDIN "i1:tau := in console\\nrun 3 steps G(u[t] = i1[t]) && G(o2[t]:sbf = 1)\\nT\\nG(o3[t]:sbf = 1 <-> O(ex x:sbf (x = 1 && O(o2[t]:sbf = x))))\\nT\\nq\\nq\\n")

# o1 = o2 = 1 is asked from step 2 on, the rule of o3 from step 4 on.
add_multiline_repl_test(examples_runs-update_rule_that_does_not_look_back
	"o1\\[2\\] := 1.*o2\\[2\\] := 1.*o1\\[3\\] := 1.*o2\\[3\\] := 1.*o1\\[4\\] := 1"
	STDIN "i1:tau := in console\\nrun 5 steps G(u[t] = i1[t]) && G(o1[t]:sbf = 0) && G(o2[t]:sbf = 0)\\nT\\nG(o1[t]:sbf = 1 && o2[t]:sbf = 1 && ([t > 1] -> o3[t]:sbf = o3[t-2]:sbf))\\nT\\nT\\nT\\nq\\nq\\n")

# o1 keeps 0.
add_repl_test(examples_runs-constant_register
	"run 2 steps G([t > 0] -> o1[t]:sbf = o1[t-1]:sbf) && o1[0]:sbf = 0"
	"o1\\[1\\] := 0")

# The rule speaks of no step below 101.
add_repl_test(examples_runs-rule_that_starts_far_off
	"run 2 steps G([t > 100] -> o1[t]:bv[1] = 1)"
	"o1\\[1\\] := "
	REQUIRES bv)

# The update changes the rule of o1; the inputs of steps 1 and 2 are read.
add_multiline_repl_test(examples_runs-update_stream_beside_another_rule
	"i1\\[1\\].*i1\\[2\\]"
	STDIN "i1:tau := in console\\nrun 3 steps always (u[t] = i1[t] && ([t > 0] -> o1[t]:bv[1] = o1[t-1]:bv[1])) && o1[0]:bv[1] = 0\\nalways o1[t]:bv[1] = 1\\nF\\nF\\nq\\nq\\n"
	REQUIRES bv)

# As above, with two statements.
add_multiline_repl_test(examples_runs-update_stream_beside_another_statement
	"i1\\[1\\].*i1\\[2\\]"
	STDIN "i1:tau := in console\\nrun 3 steps always (u[t] = i1[t]) && always ([t > 0] -> o1[t]:bv[1] = o1[t-1]:bv[1]) && o1[0]:bv[1] = 0\\nalways o1[t]:bv[1] = 1\\nF\\nF\\nq\\nq\\n"
	REQUIRES bv)

# A nonzero part of the first value exists.
add_repl_test(examples_runs-value_strictly_below
	"run 2 steps o1[0]:tau = { always o2[t]:bv[1] = 0 }:tau' && o1[1]:tau != 0 && o1[1]:tau < o1[0]:tau"
	"o1\\[1\\] :="
	FAIL_REGEX "Error|Assertion|Aborted"
	REQUIRES bv ltlsynt)

# i2 was 1 at step 0 only. The update holds from step 1 on, and its "once" with it.
add_multiline_repl_test(examples_runs-past_operator_in_an_update
	"o2\\[2\\] := 0.*o2\\[3\\] := 0"
	STDIN "i1:tau := in console\\ni2:bv[1] := in console\\nrun 4 steps G(u[t] = i1[t]) && G(o1[t]:bv[1] = i2[t]:bv[1])\\nG([t > 0] -> (o2[t]:bv[1] = 1 <-> O(i2[t]:bv[1] = 1)))\\n1\\nF\\n0\\nF\\n0\\nF\\n0\\nq\\nq\\n"
	REQUIRES bv)

# Each output is 1.
add_repl_test(examples_runs-three_hundred_outputs
	"run 1 steps G (o1[t]:bv[1] = 1 && o2[t]:bv[1] = 1 && o3[t]:bv[1] = 1 && o4[t]:bv[1] = 1 && o5[t]:bv[1] = 1 && o6[t]:bv[1] = 1 && o7[t]:bv[1] = 1 && o8[t]:bv[1] = 1 && o9[t]:bv[1] = 1 && o10[t]:bv[1] = 1 && o11[t]:bv[1] = 1 && o12[t]:bv[1] = 1 && o13[t]:bv[1] = 1 && o14[t]:bv[1] = 1 && o15[t]:bv[1] = 1 && o16[t]:bv[1] = 1 && o17[t]:bv[1] = 1 && o18[t]:bv[1] = 1 && o19[t]:bv[1] = 1 && o20[t]:bv[1] = 1 && o21[t]:bv[1] = 1 && o22[t]:bv[1] = 1 && o23[t]:bv[1] = 1 && o24[t]:bv[1] = 1 && o25[t]:bv[1] = 1 && o26[t]:bv[1] = 1 && o27[t]:bv[1] = 1 && o28[t]:bv[1] = 1 && o29[t]:bv[1] = 1 && o30[t]:bv[1] = 1 && o31[t]:bv[1] = 1 && o32[t]:bv[1] = 1 && o33[t]:bv[1] = 1 && o34[t]:bv[1] = 1 && o35[t]:bv[1] = 1 && o36[t]:bv[1] = 1 && o37[t]:bv[1] = 1 && o38[t]:bv[1] = 1 && o39[t]:bv[1] = 1 && o40[t]:bv[1] = 1 && o41[t]:bv[1] = 1 && o42[t]:bv[1] = 1 && o43[t]:bv[1] = 1 && o44[t]:bv[1] = 1 && o45[t]:bv[1] = 1 && o46[t]:bv[1] = 1 && o47[t]:bv[1] = 1 && o48[t]:bv[1] = 1 && o49[t]:bv[1] = 1 && o50[t]:bv[1] = 1 && o51[t]:bv[1] = 1 && o52[t]:bv[1] = 1 && o53[t]:bv[1] = 1 && o54[t]:bv[1] = 1 && o55[t]:bv[1] = 1 && o56[t]:bv[1] = 1 && o57[t]:bv[1] = 1 && o58[t]:bv[1] = 1 && o59[t]:bv[1] = 1 && o60[t]:bv[1] = 1 && o61[t]:bv[1] = 1 && o62[t]:bv[1] = 1 && o63[t]:bv[1] = 1 && o64[t]:bv[1] = 1 && o65[t]:bv[1] = 1 && o66[t]:bv[1] = 1 && o67[t]:bv[1] = 1 && o68[t]:bv[1] = 1 && o69[t]:bv[1] = 1 && o70[t]:bv[1] = 1 && o71[t]:bv[1] = 1 && o72[t]:bv[1] = 1 && o73[t]:bv[1] = 1 && o74[t]:bv[1] = 1 && o75[t]:bv[1] = 1 && o76[t]:bv[1] = 1 && o77[t]:bv[1] = 1 && o78[t]:bv[1] = 1 && o79[t]:bv[1] = 1 && o80[t]:bv[1] = 1 && o81[t]:bv[1] = 1 && o82[t]:bv[1] = 1 && o83[t]:bv[1] = 1 && o84[t]:bv[1] = 1 && o85[t]:bv[1] = 1 && o86[t]:bv[1] = 1 && o87[t]:bv[1] = 1 && o88[t]:bv[1] = 1 && o89[t]:bv[1] = 1 && o90[t]:bv[1] = 1 && o91[t]:bv[1] = 1 && o92[t]:bv[1] = 1 && o93[t]:bv[1] = 1 && o94[t]:bv[1] = 1 && o95[t]:bv[1] = 1 && o96[t]:bv[1] = 1 && o97[t]:bv[1] = 1 && o98[t]:bv[1] = 1 && o99[t]:bv[1] = 1 && o100[t]:bv[1] = 1 && o101[t]:bv[1] = 1 && o102[t]:bv[1] = 1 && o103[t]:bv[1] = 1 && o104[t]:bv[1] = 1 && o105[t]:bv[1] = 1 && o106[t]:bv[1] = 1 && o107[t]:bv[1] = 1 && o108[t]:bv[1] = 1 && o109[t]:bv[1] = 1 && o110[t]:bv[1] = 1 && o111[t]:bv[1] = 1 && o112[t]:bv[1] = 1 && o113[t]:bv[1] = 1 && o114[t]:bv[1] = 1 && o115[t]:bv[1] = 1 && o116[t]:bv[1] = 1 && o117[t]:bv[1] = 1 && o118[t]:bv[1] = 1 && o119[t]:bv[1] = 1 && o120[t]:bv[1] = 1 && o121[t]:bv[1] = 1 && o122[t]:bv[1] = 1 && o123[t]:bv[1] = 1 && o124[t]:bv[1] = 1 && o125[t]:bv[1] = 1 && o126[t]:bv[1] = 1 && o127[t]:bv[1] = 1 && o128[t]:bv[1] = 1 && o129[t]:bv[1] = 1 && o130[t]:bv[1] = 1 && o131[t]:bv[1] = 1 && o132[t]:bv[1] = 1 && o133[t]:bv[1] = 1 && o134[t]:bv[1] = 1 && o135[t]:bv[1] = 1 && o136[t]:bv[1] = 1 && o137[t]:bv[1] = 1 && o138[t]:bv[1] = 1 && o139[t]:bv[1] = 1 && o140[t]:bv[1] = 1 && o141[t]:bv[1] = 1 && o142[t]:bv[1] = 1 && o143[t]:bv[1] = 1 && o144[t]:bv[1] = 1 && o145[t]:bv[1] = 1 && o146[t]:bv[1] = 1 && o147[t]:bv[1] = 1 && o148[t]:bv[1] = 1 && o149[t]:bv[1] = 1 && o150[t]:bv[1] = 1 && o151[t]:bv[1] = 1 && o152[t]:bv[1] = 1 && o153[t]:bv[1] = 1 && o154[t]:bv[1] = 1 && o155[t]:bv[1] = 1 && o156[t]:bv[1] = 1 && o157[t]:bv[1] = 1 && o158[t]:bv[1] = 1 && o159[t]:bv[1] = 1 && o160[t]:bv[1] = 1 && o161[t]:bv[1] = 1 && o162[t]:bv[1] = 1 && o163[t]:bv[1] = 1 && o164[t]:bv[1] = 1 && o165[t]:bv[1] = 1 && o166[t]:bv[1] = 1 && o167[t]:bv[1] = 1 && o168[t]:bv[1] = 1 && o169[t]:bv[1] = 1 && o170[t]:bv[1] = 1 && o171[t]:bv[1] = 1 && o172[t]:bv[1] = 1 && o173[t]:bv[1] = 1 && o174[t]:bv[1] = 1 && o175[t]:bv[1] = 1 && o176[t]:bv[1] = 1 && o177[t]:bv[1] = 1 && o178[t]:bv[1] = 1 && o179[t]:bv[1] = 1 && o180[t]:bv[1] = 1 && o181[t]:bv[1] = 1 && o182[t]:bv[1] = 1 && o183[t]:bv[1] = 1 && o184[t]:bv[1] = 1 && o185[t]:bv[1] = 1 && o186[t]:bv[1] = 1 && o187[t]:bv[1] = 1 && o188[t]:bv[1] = 1 && o189[t]:bv[1] = 1 && o190[t]:bv[1] = 1 && o191[t]:bv[1] = 1 && o192[t]:bv[1] = 1 && o193[t]:bv[1] = 1 && o194[t]:bv[1] = 1 && o195[t]:bv[1] = 1 && o196[t]:bv[1] = 1 && o197[t]:bv[1] = 1 && o198[t]:bv[1] = 1 && o199[t]:bv[1] = 1 && o200[t]:bv[1] = 1 && o201[t]:bv[1] = 1 && o202[t]:bv[1] = 1 && o203[t]:bv[1] = 1 && o204[t]:bv[1] = 1 && o205[t]:bv[1] = 1 && o206[t]:bv[1] = 1 && o207[t]:bv[1] = 1 && o208[t]:bv[1] = 1 && o209[t]:bv[1] = 1 && o210[t]:bv[1] = 1 && o211[t]:bv[1] = 1 && o212[t]:bv[1] = 1 && o213[t]:bv[1] = 1 && o214[t]:bv[1] = 1 && o215[t]:bv[1] = 1 && o216[t]:bv[1] = 1 && o217[t]:bv[1] = 1 && o218[t]:bv[1] = 1 && o219[t]:bv[1] = 1 && o220[t]:bv[1] = 1 && o221[t]:bv[1] = 1 && o222[t]:bv[1] = 1 && o223[t]:bv[1] = 1 && o224[t]:bv[1] = 1 && o225[t]:bv[1] = 1 && o226[t]:bv[1] = 1 && o227[t]:bv[1] = 1 && o228[t]:bv[1] = 1 && o229[t]:bv[1] = 1 && o230[t]:bv[1] = 1 && o231[t]:bv[1] = 1 && o232[t]:bv[1] = 1 && o233[t]:bv[1] = 1 && o234[t]:bv[1] = 1 && o235[t]:bv[1] = 1 && o236[t]:bv[1] = 1 && o237[t]:bv[1] = 1 && o238[t]:bv[1] = 1 && o239[t]:bv[1] = 1 && o240[t]:bv[1] = 1 && o241[t]:bv[1] = 1 && o242[t]:bv[1] = 1 && o243[t]:bv[1] = 1 && o244[t]:bv[1] = 1 && o245[t]:bv[1] = 1 && o246[t]:bv[1] = 1 && o247[t]:bv[1] = 1 && o248[t]:bv[1] = 1 && o249[t]:bv[1] = 1 && o250[t]:bv[1] = 1 && o251[t]:bv[1] = 1 && o252[t]:bv[1] = 1 && o253[t]:bv[1] = 1 && o254[t]:bv[1] = 1 && o255[t]:bv[1] = 1 && o256[t]:bv[1] = 1 && o257[t]:bv[1] = 1 && o258[t]:bv[1] = 1 && o259[t]:bv[1] = 1 && o260[t]:bv[1] = 1 && o261[t]:bv[1] = 1 && o262[t]:bv[1] = 1 && o263[t]:bv[1] = 1 && o264[t]:bv[1] = 1 && o265[t]:bv[1] = 1 && o266[t]:bv[1] = 1 && o267[t]:bv[1] = 1 && o268[t]:bv[1] = 1 && o269[t]:bv[1] = 1 && o270[t]:bv[1] = 1 && o271[t]:bv[1] = 1 && o272[t]:bv[1] = 1 && o273[t]:bv[1] = 1 && o274[t]:bv[1] = 1 && o275[t]:bv[1] = 1 && o276[t]:bv[1] = 1 && o277[t]:bv[1] = 1 && o278[t]:bv[1] = 1 && o279[t]:bv[1] = 1 && o280[t]:bv[1] = 1 && o281[t]:bv[1] = 1 && o282[t]:bv[1] = 1 && o283[t]:bv[1] = 1 && o284[t]:bv[1] = 1 && o285[t]:bv[1] = 1 && o286[t]:bv[1] = 1 && o287[t]:bv[1] = 1 && o288[t]:bv[1] = 1 && o289[t]:bv[1] = 1 && o290[t]:bv[1] = 1 && o291[t]:bv[1] = 1 && o292[t]:bv[1] = 1 && o293[t]:bv[1] = 1 && o294[t]:bv[1] = 1 && o295[t]:bv[1] = 1 && o296[t]:bv[1] = 1 && o297[t]:bv[1] = 1 && o298[t]:bv[1] = 1 && o299[t]:bv[1] = 1 && o300[t]:bv[1] = 1)"
	"o1\\[0\\] *:= 1"
	REQUIRES bv)

# o5 keeps the specification the update at step 0 replaced, o2 hands it on,
# and the update at step 2 puts it back: o1 = 0, 1, 1, 0.
add_multiline_repl_test(examples_runs-specification_kept_and_restored
	"o1\\[0\\] := 0.*o1\\[1\\] := 1.*o1\\[2\\] := 1.*o1\\[3\\] := 0"
	STDIN "i1:bv[2] := in console\\nrun 4 steps G((i1[t]:bv[2] = 0 -> u[t]:tau = { always (o1[t]:bv[1] = 1 && o5[t]:tau = o6[-1]:tau) }:tau) && (i1[t]:bv[2] = {1}:bv[2] -> u[t]:tau = { o2[0]:tau = o5[-1]:tau }:tau) && (i1[t]:bv[2] = {2}:bv[2] -> u[t]:tau = o2[t]:tau) && (i1[t]:bv[2] = {3}:bv[2] -> u[t]:tau = 0)) && G(o6[t]:tau = this[t]:tau) && G(o1[t]:bv[1] = 0 && o5[t]:tau = 1)\\n0\\n1\\n2\\n3\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|Error|Assertion|Aborted"
	REQUIRES bv ltlsynt)

# The rule asks 0 from step 4 on, and the update of step 5 speaks of later
# steps only.
add_multiline_repl_test(examples_runs-rule_from_a_late_step_beside_a_game
	"o1\\[4\\] := 0.*o1\\[5\\] := 0"
	STDIN "i1:tau := in console\\nrun 7 steps G(u[t] = i1[t]) && G([t >= 4] -> o1[t]:bv[1] = 0) && G F(o2[t]:bv[1] = 1)\\nT\\nT\\nT\\nT\\nT\\nsometimes o1[t]:bv[1] = 1\\nT\\nq\\nq\\n"
	FAIL_REGEX "Error|Assertion|Aborted"
	REQUIRES bv)

# The counter would play 3 at step 1, which the update forbids from there on.
add_multiline_repl_test(examples_runs-update_against_the_next_value_of_a_counter
	"o1\\[4\\] :="
	STDIN "i1:tau := in console\\nrun 5 steps G(u[t] = i1[t]) && G([t > 0] -> o1[t]:bv[2] = o1[t-1]:bv[2] + {1}:bv[2]) && o1[0]:bv[2] = {2}:bv[2]\\nG(o1[t]:bv[2] != {3}:bv[2])\\nT\\nT\\nT\\nT\\nq\\nq\\n"
	FAIL_REGEX "o1\\[[1-4]\\] := (\\{ )?3|Error|Assertion|Aborted"
	REQUIRES bv)

# o4 = 1 at step 0 meets the goal, so nothing asks for 1 after the update, and
# an output nothing speaks of is 0.
add_multiline_repl_test(examples_runs-goal_met_before_an_update
	"o4\\[0\\] := 1.*o5\\[2\\] := 1.*o4\\[3\\] := 0"
	STDIN "i1:tau := in console\\nrun 4 steps G(u[t] = i1[t]) && F(o4[t]:bv[1] = 1)\\nF\\nG(o5[t]:bv[1] = 1)\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "Error|Assertion|Aborted"
	REQUIRES bv)

# The update holds from step 1 on, so o1 is not 3 there.
add_multiline_repl_test(examples_runs-forbidden_value_beside_a_counter
	"o1\\[4\\] :="
	STDIN "i1:tau := in console\\nrun 5 steps G(u[t] = i1[t]) && G([t > 0] -> o1[t]:bv[2] = o1[t-1]:bv[2] + {1}:bv[2]) && o1[0]:bv[2] = {2}:bv[2]\\nG(o1[t]:bv[2] != {3}:bv[2])\\nT\\nT\\nT\\nT\\nq\\n"
	FAIL_REGEX "o1\\[[1-4]\\] *:= ({ )?3|no update was performed"
	REQUIRES bv)

# o1 is what i2 was a step before: 1 at step 3 only. The update speaks of o1 from
# its own step 2 on, which is step 5.
add_multiline_repl_test(examples_runs-rule_kept_beside_an_update_that_looks_back
	"o1\\[2\\] := 0.*o1\\[3\\] := 1.*o1\\[4\\] := 0"
	STDIN "i1:tau := in console\\ni2:sbf := in console\\nrun 5 steps G(u[t] = i1[t]) && G(o2[t]:sbf = i2[t]:sbf) && G([t > 0] -> o1[t]:sbf = o2[t-1]:sbf)\\nT\\n0\\nT\\n0\\nG([t > 1] -> o1[t]:sbf & o1[t-2]:sbf = 0)\\n1\\nT\\n0\\nT\\n0\\nq\\n"
	FAIL_REGEX "no update was performed")

# The update takes effect at step 2 and says nothing before its own step 3. The
# constraint [t = 3] of the program keeps the step it had.
add_multiline_repl_test(examples_runs-time_constraint_keeps_its_step_after_an_update
	"o1\\[3\\] := 1.*o1\\[5\\] := "
	STDIN "i1:tau := in console\\nrun 6 steps G(u[t] = i1[t]) && G([t = 3] -> o1[t]:sbf = 1)\\nT\\nG([t > 2] -> o2[t]:sbf = o2[t-3]:sbf)\\nT\\nT\\nT\\nT\\nq\\n"
	FAIL_REGEX "no update was performed")

# o3 = 1 reads no step before, so it holds from the first step of the update on.
# The read of o4 two steps back does not delay it.
add_multiline_repl_test(examples_runs-update_holds_at_once_beside_a_read_back
	"o3\\[1\\] := 1.*o3\\[2\\] := 1.*o3\\[3\\] := 1"
	STDIN "i1:tau := in console\\nrun 4 steps G(u[t] = i1[t]) && G(o2[t]:sbf = 0)\\nG(o3[t]:sbf = 1) && G([t > 1] -> o4[t]:sbf = o4[t-2]:sbf)\\nT\\nT\\nT\\nq\\n"
	FAIL_REGEX "no update was performed")

# [t = 0] holds at step 0, where its clause is asked: o1 is 0 there and stays 0.
add_repl_test(examples_runs-start_value_under_a_time_constraint
	"run 3 steps always (([t = 0] -> o1[t]:bv[1] = 0) && ([t > 0] -> o1[t]:bv[1] = o1[t-1]:bv[1]))"
	"o1\\[0\\] := 0.*o1\\[1\\] := 0.*o1\\[2\\] := 0"
	FAIL_REGEX "never holds"
	REQUIRES bv)

# The update speaks of o1 alone. o8 follows the same input and goes on with it.
add_multiline_repl_test(examples_runs-rule_of_another_output_that_reads_the_same_input
	"o8\\[1\\] := 1.*o8\\[2\\] := 1"
	STDIN "i1:tau := in console\\ni2:bv[1] := in console\\nrun 3 steps G(u[t] = i1[t]) && G(o8[t]:bv[1] = i2[t]:bv[1]) && G(o1[t]:bv[1] = i2[t]:bv[1])\\nG(o1[t]:bv[1] = 0)\\n1\\nT\\n1\\nT\\n1\\nq\\n"
	FAIL_REGEX "o8\\[[0-9]\\] := 0|o1\\[[12]\\] := 1|no update was performed"
	REQUIRES bv)

# The meet of two sets is an update like the conjunction of what they hold.
add_multiline_repl_test(examples_runs-update_by_the_meet_of_two_sets
	"o3\\[2\\] := 1.*o3\\[3\\] := 1"
	STDIN "i1:tau := in console\\nrun 4 steps G(u[t] = i1[t]) && G(o1[t]:bv[1] = 1)\\nT\\n{ G([t > 0] -> o2[t]:bv[1] = o2[t-1]:bv[1]) }:tau & { G(o3[t]:bv[1] = 1) }:tau\\nT\\nT\\nq\\n"
	FAIL_REGEX "o1\\[[0-9]\\] := 0|no update was performed"
	REQUIRES bv)

# The update asks that o2 breaks `o2 = i2'` for some input. o2 at 1 throughout does
# so when i2 is 1, so the old rule stays.
add_multiline_repl_test(examples_runs-update_by_a_complement_that_the_old_rule_meets
	"o2\\[0\\] := 1.*o2\\[1\\] := 1.*o2\\[2\\] := 1.*o2\\[3\\] := 1"
	STDIN "i1:tau := in console\\ni2:bv[1] := in console\\nrun 4 steps G(u[t] = i1[t]) && G([t > 0] -> o2[t]:bv[1] = o2[t-1]:bv[1]) && o2[0]:bv[1] = 1\\n{ G(o2[t]:bv[1] = i2[t]:bv[1]') }:tau'\\n1\\nT\\n1\\nT\\n1\\nT\\n1\\nq\\n"
	FAIL_REGEX "o2\\[[0-9]\\] := 0|no update was performed"
	REQUIRES bv)

# Known fault: a past operator of an update that is taken sees the steps that the
# run played before the update. It begins at step 0 of the update.
tau_repl_open(
	examples_runs-past_operator_in_an_update)
