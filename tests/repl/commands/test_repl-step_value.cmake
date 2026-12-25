# The value of a step is one constant, whichever way it is found. An equation
# with one output on a side gives it the other side: `o2[0] = {x}'` was handed
# on as that term, and the run stopped with "No Boolean algebra element
# assigned to output". A goal, or an update, sends a run that way.
#

include(add_repl_test)

function(step_value name type rule input value)
	add_multiline_repl_test(step_value-${name}
		"o2\\[0\\] := ${value}[\r\n].*o2\\[1\\] := ${value}[\r\n]"
		STDIN "run 2 steps (G (o2[t]:${type} = ${rule})) && (G F (o1[t]:sbf = 0))\\n${input}\\n${input}\\nq\\nq\\n"
		REQUIRES ltlsynt ${ARGN})
endfunction()
step_value(sbf_complement sbf "i1[t]:sbf'" "x" "x'" sbf)
step_value(sbf_complement_of_a_term sbf "(i1[t]:sbf & {y}:sbf)'" "x"
	"x' [|] y'" sbf)
step_value(qint_complement qint "i1[t]:qint'" "[1/2, 1)"
	"\\[-inf, [^\r\n]*\\) [|] \\[1, [+]inf\\)" qint sbf)
step_value(bv_complement "bv[4]" "i1[t]:bv[4]'" "5" "10" bv sbf)
step_value(bv_complement_in_a_sum "bv[4]" "i1[t]:bv[4]' + {1}:bv[4]" "5" "11"
	bv sbf)
step_value(bv_complement_under_a_cast "bv[8]" "(bv[8]) i1[t]:bv[4]'" "5" "10"
	bv sbf)
step_value(int_complement "int[4]" "i1[t]:int[4]'" "5" "-6" bv sbf)
step_value(int_opposite "int[4]" "neg(i1[t]:int[4])" "5" "-5" bv sbf)
step_value(float_opposite f32 "neg(i1[t]:f32)" "3.0" "-3[.]0" bv sbf)
# a value of type tau is kept as the term it is written as
step_value(tau_complement tau "i1[t]:tau'" "G (o9[t]:sbf = 0)"
	"[^\r\n]*o9\\[t\\]:sbf[^\r\n]*" sbf)

add_multiline_repl_test(step_value-members_of_a_tuple
	"o2\\[0\\] := { a: \"x'\", b: \"10\" }[\r\n].*o2\\[1\\] := { a: \"x'\", b: \"10\" }"
	STDIN "type P = {a:sbf, b:bv[4]}\\no2:P := out console\\nrun 2 steps (G (o2[t].a = i1[t]:sbf')) && (G (o2[t].b = i2[t]:bv[4]')) && (G F (o1[t]:sbf = 0))\\nx\\n5\\nx\\n5\\nq\\nq\\n"
	REQUIRES ltlsynt sbf bv)
# the value is kept for the steps that read it
add_multiline_repl_test(step_value-read_one_step_later
	"o2\\[0\\] := x'[\r\n].*o3\\[1\\] := x'[\r\n].*o3\\[2\\] := y'[\r\n]"
	STDIN "run 3 steps (G (o2[t]:sbf = i1[t]:sbf')) && (G ([t > 0] -> o3[t]:sbf = o2[t-1]:sbf)) && (G F (o1[t]:sbf = 0))\\nx\\ny\\nx\\nq\\nq\\n"
	REQUIRES ltlsynt sbf)

# after an update: from its second step on, and one of two, where the side with the
# first answers is played: x' for x, and 0 for 1, where the other one stays 1
add_multiline_repl_test(step_value-of_an_update
	"o2\\[2\\] := x'[\r\n].*o2\\[3\\] := y'[\r\n]"
	STDIN "run 4 steps G (u[t]:tau = i0[t]:tau) && G (o1[t]:sbf = 1)\\nG ([t > 0] -> o2[t]:sbf = i1[t]:sbf')\\nF\\nF\\nx\\nF\\ny\\nq\\nq\\n"
	REQUIRES sbf)
add_multiline_repl_test(step_value-of_a_union_update
	"o2\\[1\\] := x'[\r\n].*o2\\[2\\] := x'[\r\n]"
	STDIN "run 3 steps G (u[t]:tau = i0[t]:tau) && G (o1[t]:sbf = i1[t]:sbf)\\n{ G (o2[t]:sbf = i1[t]:sbf') }:tau | { G (o2[t]:sbf = 1) }:tau\\nx\\nF\\nx\\nF\\nx\\nq\\nq\\n"
	REQUIRES sbf)
