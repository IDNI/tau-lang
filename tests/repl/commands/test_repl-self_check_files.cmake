# The self-check of a realizable verdict runs the specification on streams of
# its own, in memory. It must not open a file the session declared: an output
# file is emptied when it is opened, and a run of the user wrote it.

# The run writes 1 to the file; the realizable verdict's self-check must leave
# it, so the second run reads the 1 back.
add_multiline_repl_test(self_check_files-realizable_keeps_an_output_file
	"%1: T[\r\n][^~]*Execution step: 0[\r\n]+o8\\[0\\] := 1[\r\n]"
	STDIN "o7:sbf := out file(\"self_check_keeps_out.txt\").\\nrun 1 step G(o7[t]:sbf = 1)\\nrealizable G(o7[t]:sbf = 1) && F(o2[t]:sbf = 1)\\ni8:sbf := in file(\"self_check_keeps_out.txt\").\\nrun 1 step G(o8[t]:sbf = i8[t]:sbf)\\nq\\n"
	REQUIRES ltlsynt hostfs)

# The same for an output of a tuple type, which is written through its root.
add_multiline_repl_test(self_check_files-realizable_keeps_a_tuple_output_file
	"%1: T[\r\n][^~]*Execution step: 0[\r\n]+o8\\[0\\] := 1[\r\n]"
	STDIN "type Pair = {a:sbf, b:sbf}.\\no7:Pair := out file(\"self_check_keeps_tuple.txt\").\\nrun 1 step G(o7[t].a = 1 && o7[t].b = 0)\\nrealizable G(o7[t].a = 1) && F(o2[t]:sbf = 1)\\ni8:Pair := in file(\"self_check_keeps_tuple.txt\").\\nrun 1 step G(o8[t]:sbf = i8[t].a)\\nq\\n"
	REQUIRES ltlsynt hostfs)
