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
# The input ends and a line with a name still waits for step 7: the run goes on
# until its read, over steps that ask for nothing, as it does for a bare line.
# c counts 0 1 2 3 and opens i2 at steps 3 and 7.
set(_opened_at_3 "c[0]:bv[2] = 0 && G([t > 0] -> c[t]:bv[2] = c[t-1] + {1}) && G([t > 0] -> ((c[t-1] = {2} -> o2[t]:sbf = i2[t]:sbf) && (c[t-1] != {2} -> o2[t]:sbf = 0)))")
add_multiline_repl_test(named_input_lines-after_the_input_ended
	"o2\\[3\\] := 1\r?\n.*i2\\[7\\] : sbf := 1\r?\n.*o2\\[7\\] := 1\r?\n"
	STDIN "c:bv[2] := out console.\\nrun ${_opened_at_3}.\\ni2[3] := 1\\ni2[7] := 1\\n"
	FAIL_REGEX "Error|o2\\[11\\]|Assertion|Aborted" REQUIRES sbf bv)
add_raw_repl_test(named_input_lines-after_the_input_of_a_file_run_ended
	"printf 'c : bv[2] := out console.\\n${_opened_at_3}.\\n' > named_2.tau; printf 'i2[3] := 1\\ni2[7] := 1\\n' | ${TAU_RUN} named_2.tau; r=$?; rm -f named_2.tau; echo rc=$r"
	"o2\\[3\\] := 1\r?\n.*i2\\[7\\] := 1\r?\n.*o2\\[7\\] := 1\r?\n.*rc=0"
	FAIL_REGEX "o2\\[11\\]|Assertion|Aborted" REQUIRES hostfs sbf bv)
# Nothing can read it: the file of i1 has no row for step 2. The run says so once, however
# many lines come, tries the step no more, and says at its end what was not read.
add_raw_repl_test(named_input_lines-beside_a_file_without_a_row
	"printf '1\\n2\\n' > named_3.in; printf 'i1:bv[8] := in file(\"named_3.in\")\\nrun G(o1[t]:bv[8] = i1[t] && o2[t]:bv[8] = i2[t])\\n5\\n6\\n7\\n8\\n' | ${TAU_RUN} --color false 2>&1; rm -f named_3.in"
	"o2\\[1\\] := 6\r?\n.*has no row for step 2.*no step has read what was typed[^\n]*7, 8"
	FAIL_REGEX "cannot go on.*cannot go on|i2\\[2\\]|Assertion|Aborted" REQUIRES hostfs bv)
# o1 is 0 from step 1 on and i1 is read no more, whatever comes: the value 3 waits for
# nothing, and the run ends with its input. It played a hundred steps more.
add_raw_repl_test(named_input_lines-a_value_no_step_will_read
	"printf 'G ([t > 0] -> o1[t]:bv[2] = (o1[t-1]:bv[2] & i1[t]:bv[2])).\\n' > named_8.tau; printf '1\\n2\\n3\\n' | ${TAU_RUN} named_8.tau 2>&1; r=$?; rm -f named_8.tau; echo rc=$r"
	"no step has read what was typed[^\n]*3.*rc=0"
	FAIL_REGEX "o1\\[9\\]|Assertion|Aborted" REQUIRES hostfs bv)
add_multiline_repl_test(named_input_lines-a_value_no_step_will_read_at_the_prompt
	"no step has read what was typed[^\n]*3"
	STDIN "run G ([t > 0] -> o1[t]:bv[2] = (o1[t-1]:bv[2] & i1[t]:bv[2])).\\n1\\n2\\n3\\n"
	FAIL_REGEX "o1\\[9\\]|Assertion|Aborted" REQUIRES bv)
# The run waits for i1[1] when its input ends, and i1[3] was given: it says so.
add_multiline_repl_test(named_input_lines-left_when_the_run_waits_for_another
	"o1\\[0\\] := 5\r?\n.*no step has read what was typed[^\n]*i1\\[3\\] := 7"
	STDIN "run G(o1[t]:bv[8] = i1[t]:bv[8]).\\n5\\ni1[3] := 7\\n"
	FAIL_REGEX "Error|Assertion|Aborted" REQUIRES bv)
# Behind its name a word is a value, also the one that ends a run where it stands alone.
add_multiline_repl_test(named_input_lines-a_name_before_q
	"i1\\[0\\] : bv\\[8\\] := .*failed to parse the input value.*o1\\[0\\] := 5\r?\n"
	STDIN "run 1 step G(o1[t]:bv[8] = i1[t]:bv[8]).\\ni1[0] := q\\n5\\nq\\n"
	FAIL_REGEX "Assertion|Aborted" REQUIRES bv)
# No input of the run is typed: a line is no value of a later read, and the run does not
# go on for it. It played a hundred steps more.
add_multiline_repl_test(named_input_lines-in_a_run_that_reads_none
	"nothing reads this line[^\n]*5"
	STDIN "run G(o1[t]:bv[8] = {1}:bv[8]).\\n5\\nq\\nq\\n"
	FAIL_REGEX "o1\\[3\\]|no step has read|Assertion|Aborted" REQUIRES bv)
add_raw_repl_test(named_input_lines-in_a_run_of_a_file_that_reads_none
	"printf 'o1 : bv[8] := out console.\\nalways o1[t] = 1.\\n' > named_4.tau; printf 'n x\\n' | ${TAU_RUN} named_4.tau 2>&1; r=$?; rm -f named_4.tau; echo rc=$r"
	"nothing reads this line[^\n]*n x.*rc=0"
	FAIL_REGEX "o1\\[3\\]|no step has read|Assertion|Aborted" REQUIRES hostfs bv)
# The input ends below a value that misses a bracket: it is read as it stands and refused.
add_raw_repl_test(named_input_lines-an_unfinished_value_at_the_end
	"printf 'run G(o1[t]:tau = i1[t]:tau)\\nalways (o5[t]:sbf = 0\\n' | ${TAU_RUN} --color false 2>&1; echo rc=$?"
	"failed to parse the input value.*rc=0" NO_FAIL_REGEX REQUIRES hostfs sbf)
# The run of a file: a period after q, and a refused value, which is said once.
add_raw_repl_test(named_input_lines-q_with_a_period_in_a_run_of_a_file
	"printf 'c : bv[2] := out console.\\n${_opened_at_3}.\\n' > named_5.tau; printf 'q.\\n' | ${TAU_RUN} named_5.tau 2>&1; r=$?; rm -f named_5.tau; echo rc=$r"
	"o2\\[2\\] := 0\r?\n.*rc=0"
	FAIL_REGEX "i2\\[3\\]|no step has read|Assertion|Aborted" REQUIRES hostfs sbf bv)
add_raw_repl_test(named_input_lines-a_wrong_value_in_a_run_of_a_file
	"printf 'always o1[t]:bv[8] = i1[t]:bv[8].\\n' > named_6.tau; printf 'zz\\n5\\n' | ${TAU_RUN} named_6.tau 2>&1; r=$?; rm -f named_6.tau; echo rc=$r"
	"failed to parse the input value.*o1\\[0\\] := 5.*rc=0"
	FAIL_REGEX "Failed to read step input|Assertion|Aborted" REQUIRES hostfs bv)
# -q ends the run at its first step that reads nothing, before the read at step 4.
add_raw_repl_test(named_input_lines-left_in_a_run_that_stops_when_idle
	"printf 'c : bv[2] := out console.\\nc[0] = 0 && o2[0]:sbf = i2[0]:sbf && G([t > 0] -> c[t] = c[t-1] + {1}) && G([t > 0] -> ((c[t-1] = {3} -> o2[t]:sbf = i2[t]:sbf) && (c[t-1] != {3} -> o2[t]:sbf = 0))).\\n' > named_7.tau; printf 'i2[4] := 1\\n1\\n' | ${TAU_RUN} -q named_7.tau 2>&1; r=$?; rm -f named_7.tau; echo rc=$r"
	"o2\\[0\\] := 1\r?\n.*no step has read what was typed[^\n]*i2\\[4\\] := 1.*rc=0"
	FAIL_REGEX "Assertion|Aborted" REQUIRES hostfs sbf bv)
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
