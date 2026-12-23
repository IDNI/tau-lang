#
# A typed line that names its stream and step, as a run prints them
# (`i2[0] := 1`), is the value of that read alone: a script gives each step its
# values without knowing which of them the step reads.
#

include(add_repl_test)

# Step 0 does not read i2. The first line is left unused, where a bare line for
# it was read as i2[1] and every later value came a step early.
add_multiline_repl_test(named_input_lines-a_step_that_reads_fewer
	"o2\\[1\\] := 3\r?\n.*o2\\[2\\] := 4\r?\n"
	STDIN "run 3 steps G(o1[t]:bv[3] = 0 && ([t > 0] -> o2[t]:bv[3] = i2[t]:bv[3])).\\ni2[0] := 5\\ni2[1] := 3\\ni2[2] := 4\\nq\\nq\\n"
	FAIL_REGEX "Error|o2\\[[0-9]\\] := 5|Assertion|Aborted" REQUIRES bv)
# CONTROL: bare lines answer what is asked for, one after the other.
add_multiline_repl_test(named_input_lines-bare_lines_as_before
	"o2\\[1\\] := 5\r?\n.*o2\\[2\\] := 3\r?\n"
	STDIN "run 3 steps G(o1[t]:bv[3] = 0 && ([t > 0] -> o2[t]:bv[3] = i2[t]:bv[3])).\\n5\\n3\\nq\\nq\\n"
	FAIL_REGEX "Error|Assertion|Aborted" REQUIRES bv)
# In any order, ahead of their steps, with the type or without.
add_multiline_repl_test(named_input_lines-in_any_order
	"o1\\[0\\] := 0\r?\n.*o2\\[0\\] := 1\r?\n.*o1\\[1\\] := 1\r?\n.*o2\\[1\\] := 0\r?\n"
	STDIN "run 2 steps G(o1[t]:sbf = i1[t]:sbf && o2[t]:sbf = i2[t]:sbf).\\ni2[1] := 0\\ni1[1] : sbf := 1\\ni2[0] := 1\\ni1[0] := 0\\nq\\nq\\n"
	FAIL_REGEX "Error|Assertion|Aborted" REQUIRES sbf)
# A run without a number of steps pauses where nothing is read: a named line
# there goes on, and its value is kept.
add_multiline_repl_test(named_input_lines-at_the_pause
	"i2\\[1\\] : sbf := 1\r?\n.*o2\\[1\\] := 1\r?\n"
	STDIN "run G(o1[t]:sbf = 0 && ([t > 0] -> o2[t]:sbf = i2[t]:sbf)).\\ni2[1] := 1\\nq\\nq\\nq\\n"
	FAIL_REGEX "Error|Assertion|Aborted" REQUIRES sbf)
# A value given by name that the stream does not take is asked for again.
add_multiline_repl_test(named_input_lines-a_wrong_value_is_asked_again
	"o1\\[0\\] := 2\r?\n.*o1\\[1\\] := 3\r?\n"
	STDIN "run 2 steps G(o1[t]:bv[3] = i1[t]:bv[3]).\\ni1[1] := nonsense\\ni1[0] := {2}:bv[3]\\n3\\nq\\nq\\n"
	FAIL_REGEX "Assertion|Aborted" REQUIRES bv)
# An update given by name, over several lines.
add_multiline_repl_test(named_input_lines-an_update_over_two_lines
	"u\\[0\\] *:= always.*o1\\[1\\] := 1"
	STDIN "run 2 steps G(u[t] = i1[t]) && G(o2[t]:sbf = i2[t]:sbf).\\ni2[0] := 0\\ni1[0] := always (\\no1[t]:sbf = 1).\\ni2[1] := 0\\ni1[1] := F.\\nq\\nq\\n"
	FAIL_REGEX "Error|Assertion|Aborted" REQUIRES sbf)
