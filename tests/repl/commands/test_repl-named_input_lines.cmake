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
# there goes on, and its value is kept. The toggle o3 opens i2 at steps 2 and 4.
add_multiline_repl_test(named_input_lines-at_the_pause
	"o3\\[3\\] := 1\r?\n.*continue\\?.*i2\\[4\\] : sbf := 1\r?\n.*o2\\[4\\] := 1\r?\n"
	STDIN "run o3[0]:sbf = 0 && G([t > 0] -> o3[t]:sbf = o3[t-1]:sbf') && G([t > 0] -> ((o3[t-1]:sbf = 1 -> o2[t]:sbf = i2[t]:sbf) && (o3[t-1]:sbf = 0 -> o2[t]:sbf = 0))).\\n0\\ni2[4] := 1\\nq\\nq\\nq\\n"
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
# An update that misses a bracket takes no line after it: a line with a name
# begins a value of its own, and the unfinished one is refused and asked again.
# It took every line up to the end of the script, and the run stood still.
add_multiline_repl_test(named_input_lines-an_unfinished_update_takes_no_other_line
	"o2\\[0\\] := 1\r?\n.*o2\\[1\\] := 0\r?\n.*o1\\[2\\] := 1"
	STDIN "run 3 steps G(u[t] = i1[t]) && G(o2[t]:sbf = i2[t]:sbf).\\ni1[0] := always (o3[t]:sbf = 1\\ni2[0] := 1\\ni1[0] := F.\\ni2[1] := 0\\ni1[1] := always o1[t]:sbf = 1.\\ni2[2] := 0\\ni1[2] := F.\\nq\\nq\\n"
	FAIL_REGEX "o3\\[[0-9]|Assertion|Aborted" REQUIRES sbf)
# The line that ends it can go on over further lines itself.
add_multiline_repl_test(named_input_lines-after_an_unfinished_one_over_two_lines
	"o2\\[0\\] := 1\r?\n.*u\\[0\\] *:= always.*o1\\[1\\] := 1"
	STDIN "run 2 steps G(u[t] = i1[t]) && G(o2[t]:sbf = i2[t]:sbf).\\ni2[0] := 1\\ni1[0] := always (o3[t]:sbf = 1\\ni1[0] := always (\\no1[t]:sbf\\n = 1).\\ni2[1] := 0\\ni1[1] := F.\\nq\\nq\\n"
	FAIL_REGEX "o3\\[[0-9]|Assertion|Aborted" REQUIRES sbf)
# A run of a file reads its console the same way, and prints a value that was
# given ahead of its read once.
add_raw_repl_test(named_input_lines-in_a_run_of_a_file
	"printf 'always (o1[t]:bv[8] = i1[t]:bv[8] && o2[t]:bv[8] = i2[t]:bv[8]).\\n' > named_1.tau; printf 'i2[0] := 7\\n5\\n' | ${TAU_RUN} named_1.tau; r=$?; rm -f named_1.tau; echo rc=$r"
	"i2\\[0\\] := 7\r?\n[^~]*o1\\[0\\] := 5[^~]*o2\\[0\\] := 7[^~]*rc=0"
	FAIL_REGEX "i2\\[0\\] := 7\r?\n7|Assertion|Aborted" REQUIRES hostfs bv)
