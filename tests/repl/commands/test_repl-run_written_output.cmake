# run: an output written in the specification gets a value
include(add_repl_test)

# A stream the user wrote is an output of the run, also when its constraint
# holds for every value and the normalization drops it: `o1[t] <= 1` of a
# bv[1] o1. It gets a value at every step by the rule of any output its
# clause leaves free: 0. Without it the run printed "currently no output is
# specified" at every step and no o1, while sat and realizable answer T.
add_repl_test(run_written_output-typed_tautology_keeps_the_output
	"run 2 steps G (o1[t]:bv[1] <= 1)."
	"o1\\[0\\] := 0.*o1\\[1\\] := 0"
	FAIL_REGEX "currently no output is specified|Error" REQUIRES bv)
# the same with the type given by a declaration of the stream
add_repl_test(run_written_output-declared_tautology_keeps_the_output
	"o1:bv[1] := out console. run 2 steps G (o1[t] <= 1)."
	"o1\\[0\\] := 0.*o1\\[1\\] := 0"
	FAIL_REGEX "currently no output is specified|Error" REQUIRES bv)
# beside a constrained output: o1 gets 0 ...
add_repl_test(run_written_output-tautology_beside_a_constraint
	"run 2 steps G (o1[t]:bv[1] <= 1 && o2[t]:bv[1] = 1)."
	"o1\\[0\\] := 0.*o1\\[1\\] := 0"
	REQUIRES bv)
# ... and the constrained o2 keeps its value 1
add_repl_test(run_written_output-constraint_beside_a_tautology
	"run 2 steps G (o1[t]:bv[1] <= 1 && o2[t]:bv[1] = 1)."
	"o2\\[0\\] := 1.*o2\\[1\\] := 1"
	REQUIRES bv)
# The labels of a step share one column, whichever output the normalization
# drops: the longer name stood at its own width, and the other one at its own.
add_repl_test(run_written_output-label_of_a_tautology_in_the_column
	"run 1 steps G (o1[t]:bv[1] <= 1 && o10[t]:bv[1] = 1)."
	"o1\\[0\\]  := 0[\r\n]+o10\\[0\\] := 1"
	FAIL_REGEX "Error" REQUIRES bv)
add_repl_test(run_written_output-label_beside_a_longer_tautology
	"run 1 steps G (o1[t]:bv[1] = 1 && o10[t]:bv[1] <= 1)."
	"o1\\[0\\]  := 1[\r\n]+o10\\[0\\] := 0"
	FAIL_REGEX "Error" REQUIRES bv)
# A signed bound is written over unsigned numbers when it is typed, and the
# output it names stays: 3 is the largest value of int[3], -4 the least.
add_repl_test(run_written_output-signed_upper_bound_keeps_the_output
	"run 2 steps G (o1[t]:int[3] <= {3}:int[3])."
	"o1\\[0\\] := 0.*o1\\[1\\] := 0"
	FAIL_REGEX "currently no output is specified|Error" REQUIRES bv)
add_repl_test(run_written_output-signed_interval_beside_a_constraint
	"run 2 steps G ({-4}:int[3] <= o1[t]:int[3] <= {3}:int[3] && o2[t]:bv[1] = 1)."
	"o1\\[0\\] := 0.*o1\\[1\\] := 0"
	FAIL_REGEX "Error" REQUIRES bv)
# ... and so does a variable of it, which a specification cannot have free,
# and a time outside every temporal operator
add_repl_test(run_written_output-signed_bound_of_a_free_variable
	"realizable x:int[3] <= {3}:int[3]."
	"x is a free variable" FAIL_REGEX ": T" REQUIRES bv)
add_repl_test(run_written_output-signed_bound_outside_a_temporal_operator
	"realizable o1[t]:int[3] <= {3}:int[3]."
	"Time t occurs outside a temporal operator" FAIL_REGEX ": T" REQUIRES bv)

# A stream is an output by its declaration, by its name only without one:
# `o5 := in console` makes o5 an input, so a written o5 whose constraint the
# normalization drops is no output the run prints. Read by its name, it was
# printed as `o5[k] := 0` at every step.
add_raw_repl_test(run_written_output-declared_input_with_an_output_name
	"d=$(mktemp -d) && printf 'o5 : sbf := in console.\\nalways (o1[t]:sbf = i1[t] && (o5[t]:sbf | 1) = 1).\\n' > \"$d/s.tau\" && printf '1\\n0\\n' | ${TAU_RUN} \"$d/s.tau\" -q; r=$?; rm -rf \"$d\"; exit $r"
	"o1\\[0\\] := 1.*o1\\[1\\] := 0"
	FAIL_REGEX "o5\\[[0-9]+\\] := 0|Error" REQUIRES hostfs)
# The same for a specification read from a file, which is built from its text
# whole: its streams are marked as inputs and outputs only here, and marking
# them folded the tautology away again. The file of a declared output is
# written as well.
add_raw_repl_test(run_written_output-tautology_in_a_file
	"d=$(mktemp -d) && printf 'G (o1[t]:bv[1] <= 1).\\n' > \"$d/s.tau\" && ${TAU_RUN} \"$d/s.tau\" -q; r=$?; rm -rf \"$d\"; exit $r"
	"o1\\[0\\] := 0"
	FAIL_REGEX "currently no output is specified|Error" REQUIRES bv hostfs)
add_raw_repl_test(run_written_output-file_of_an_output_in_a_file
	"d=$(mktemp -d) && printf 'o1 : bv[1] := out file(\"%s/o1.txt\").\\nG (o1[t] <= 1) && G (o2[t]:bv[1] = i1[t]:bv[1]).\\n' \"$d\" > \"$d/s.tau\" && printf '1\\n0\\n' | ${TAU_RUN} \"$d/s.tau\" -q; r=$?; echo \"rows: $(tr '\\n' ' ' < \"$d/o1.txt\")\"; rm -rf \"$d\"; exit $r"
	"o2\\[0\\] := 1.*o2\\[1\\] := 0.*rows: 0 0 "
	FAIL_REGEX "Error" REQUIRES bv hostfs)

# Beside an output the normalization keeps, and with an input.
add_raw_repl_test(run_written_output-tautology_beside_an_output_in_a_file
	"d=$(mktemp -d) && printf 'always (o1[t]:bv[1] <= 1 && o2[t]:bv[1] = i1[t]:bv[1]).\\n' > \"$d/s.tau\" && printf '1\\n0\\n' | ${TAU_RUN} \"$d/s.tau\" -q; r=$?; rm -rf \"$d\"; exit $r"
	"o1\\[0\\] := 0.*o1\\[1\\] := 0"
	FAIL_REGEX "Error" REQUIRES bv hostfs)
# An equation of o1 with itself folds in the same way: its file gets a value for
# each step.
add_raw_repl_test(run_written_output-tautology_in_a_file_to_a_file
	"d=$(mktemp -d) && printf 'o1 : bv[2] := out file(\"%s/o1.out\").\\nalways (o1[t] = o1[t] && o2[t]:bv[1] = i1[t]:bv[1]).\\n' \"$d\" > \"$d/s.tau\" && printf '1\\n0\\n' | ${TAU_RUN} \"$d/s.tau\" -q; echo \"written: $(tr '\\n' ' ' < \"$d/o1.out\")\"; rm -rf \"$d\""
	"written: 0 0 "
	FAIL_REGEX "Error|No such file" REQUIRES bv hostfs)

# A tuple is written when all its members have a value, a member whose
# constraint the normalization drops included: o.b is free and gets 0.
# Without it no line of the tuple was printed, o.a neither.
add_multiline_repl_test(run_written_output-tautology_of_a_tuple_member
	"o\\[0\\] := \\{ a: \"[^\"]*1[^\"]*\", b: \"0\" \\}.*o\\[1\\] := \\{ a: \"3\", b: \"0\" \\}"
	FAIL_REGEX "Error" REQUIRES bv
	STDIN "type P = {a: bv[2], b: bv[1]}.\\no : P := out console.\\nrun 2 steps G (([t = 0] -> o[t].a = {1}) && ([t = 1] -> o[t].a = {3}) && o[t].b <= 1)\\nq\\n")
# the same into a file: one line for each step
add_raw_repl_test(run_written_output-tautology_of_a_tuple_member_to_a_file
	"d=$(mktemp -d) && printf 'type P = {a: bv[2], b: bv[1]}.\\no : P := out file(\"%s/o.out\").\\nrun 2 steps G (o[t].a = {2} && o[t].b <= 1)\\nq\\n' \"$d\" | ${TAU_RUN} && cat \"$d/o.out\"; r=$?; rm -rf \"$d\"; exit $r"
	"\\{ a: \"2\", b: \"0\" \\}[^{]*\\{ a: \"2\", b: \"0\" \\}"
	FAIL_REGEX "Error" REQUIRES bv hostfs)
