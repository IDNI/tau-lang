#
# input/output stream definition command
#

include(add_repl_test)

add_repl_test(io_definition_cmd-sbf_in_console "i1:sbf := in console. defs" "i1:sbf := in console")
add_repl_test(io_definition_cmd-tau_in_console "i1:tau := in console. defs" "i1:tau := in console")
add_repl_test(io_definition_cmd-in_console "i1 := in console. defs" "i1:untyped := in console")
add_repl_test(io_definition_cmd-sbf_out_console "o1:sbf := out console. defs" "o1:sbf := out console")
add_repl_test(io_definition_cmd-tau_out_console "o1:tau := out console. defs" "o1:tau := out console")
add_repl_test(io_definition_cmd-out_console "o1 := out console. defs" "o1:untyped := out console")
add_repl_test(io_definition_cmd-sbf_in_file "i1:sbf := in file(\\\"data\\\"). defs" "i1:sbf := in file\\(\"data\\\"\\)" REQUIRES hostfs)
add_repl_test(io_definition_cmd-tau_in_file "i1:tau := in file(\\\"data\\\"). defs" "i1:tau := in file\\(\"data\\\"\\)" REQUIRES hostfs)
add_repl_test(io_definition_cmd-in_file "i1 := in file(\\\"data\\\"). defs" "i1:untyped := in file\\(\"data\"\\)" REQUIRES hostfs)
add_repl_test(io_definition_cmd-sbf_out_file "o1:sbf := out file(\\\"data\\\"). defs" "o1:sbf := out file\\(\"data\"\\)" REQUIRES hostfs)
add_repl_test(io_definition_cmd-tau_out_file "o1:tau := out file(\\\"data\\\"). defs" "o1:tau := out file\\(\"data\"\\)" REQUIRES hostfs)
add_repl_test(io_definition_cmd-out_file "o1 := out file(\\\"data\\\"). defs" "o1:untyped := out file\\(\"data\"\\)" REQUIRES hostfs)
# \x6f is the letter o: the stream opens the decoded name
add_repl_test(io_definition_cmd-in_file_escaped_name
	"i1:sbf := in file(\\\"${CMAKE_SOURCE_DIR}/tests/integration/test_files/sbf-\\x6fnes-length_10.in\\\"). o1:sbf := out console. run 1 steps G (o1[t]:sbf = i1[t]:sbf)."
	"o1\\[0\\] := 1" REQUIRES hostfs)

# IN-R6: `w_` is the reserved CTL* witness prefix -- a user stream definition
# with that name would collide with the internal witness outputs an executed
# E reduction registers.
add_repl_test(io_definition_cmd-w_prefix_out_rejected
	"w_0 := out console." "reserved internal prefix" NO_FAIL_REGEX)
add_repl_test(io_definition_cmd-w_prefix_in_rejected
	"w_1:sbf := in console." "reserved internal prefix" NO_FAIL_REGEX)

# A spec naming a stream that is neither an input nor an output is rejected,
# and the specs after it in the same session are not rejected for it.
add_multiline_repl_test(io_definition_cmd-undefined_stream_leaves_no_trace
	"o1\\[0\\] := F"
	"run 1 steps G (o1[t] = i1[t] | k[t])."
	"run 1 steps G (o1[t] = 0)."
	FAIL_REGEX "name=k.*name=k")

# a reserved output name is refused on every path, or it would be solved and
# never written
# The second command uses Tau's own one-bit warm-up marker. The
# refused command must not have given that marker a two-bit type. The query
# is read over finite traces, where its clause keeps the start of before, at
# its lookback: over infinite traces every statement starts at step 0, and
# an until beside a read back is refused there as not supported yet.
set(_warmup_query "sat (o1[t]:bv[2] = {1}:bv[2]) U ((o2[t]:bv[2] = {1}:bv[2]) && o3[t-1]:bv[2] = o3[t-1]:bv[2])")
add_multiline_repl_test(io_def_reserved_prefix-warmup_after_run
	"reserved internal prefix.*%1: T[\r\n]"
	"run 1 steps G(o__warmup[t]:bv[2] = {1}:bv[2])"
	"set ltl-semantics finite" "${_warmup_query}"
	FAIL_REGEX "Incompatible type information|Type inference failed|%1: F" REQUIRES bv)
add_multiline_repl_test(io_def_reserved_prefix-warmup_after_def
	"reserved internal prefix.*%1: T[\r\n]"
	"o__warmup:bv[2] := out console"
	"set ltl-semantics finite" "${_warmup_query}"
	FAIL_REGEX "Incompatible type information|Type inference failed|%1: F" REQUIRES bv)
# A successful query may already have registered the internal output.
# A refused input must not change its direction, even at the same width.
add_multiline_repl_test(io_def_reserved_prefix-warmup_after_query
	"%1: T.*reserved internal prefix.*%1: T[\r\n]"
	"set ltl-semantics finite" "${_warmup_query}" "o__warmup:bv[1] := in console" "${_warmup_query}"
	FAIL_REGEX "Incompatible type information|Type inference failed|%[12]: F" REQUIRES bv)
add_multiline_repl_test(io_def_reserved_prefix-warmup_other_stream
	"%1: T.*reserved internal prefix.*%1: T[\r\n]"
	"set ltl-semantics finite" "${_warmup_query}" "set ltl-semantics infinite"
	"run 1 steps G(o__warmup[t]:bv[1] = o9[t]:bv[1])"
	"realizable o9[0]:sbf=0"
	FAIL_REGEX "Incompatible type information|Type inference failed|%[12]: F" REQUIRES bv)
# Only the reserved stream is put back: a stream declared beside it on the
# same line keeps its type, and the next commands still use both.
add_multiline_repl_test(io_def_reserved_prefix-warmup_beside_a_declaration
	"reserved internal prefix.*%[0-9]+: T.*%[0-9]+: T[\r\n]"
	"i5:bv[2] := in console. o__warmup:bv[2] := out console."
	"set ltl-semantics finite" "${_warmup_query}" "set ltl-semantics infinite"
	"sat G(o4[t] = i5[t])"
	FAIL_REGEX "Incompatible type information|Type inference failed|%[0-9]+: F" REQUIRES bv)
unset(_warmup_query)

add_repl_test(io_def_reserved_prefix-warmup "o__warmup := out console."
	"reserved internal prefix" NO_FAIL_REGEX NO_TRACE)
add_repl_test(io_def_reserved_prefix-state_bit "o__ltl_ms0__ := out console."
	"reserved internal prefix" NO_FAIL_REGEX NO_TRACE)
add_repl_test(io_def_reserved_prefix-bare_in_run "run always o__warmup[t]:bv[8] = 1"
	"reserved internal prefix" NO_FAIL_REGEX NO_TRACE)
# Failure to open o3 must leave the previous contents of o2 intact.
add_raw_repl_test(io_definition_cmd-rejected_update_keeps_every_output_file
	"printf 'keep me\\n' > io_def_kept2.txt && rm -rf io_def_no_such_dir && printf 'o2 : bv[8] := out file(\"io_def_kept2.txt\").\\no3 : bv[8] := out file(\"io_def_no_such_dir/x.txt\").\\nrun 2 steps always u[t] = i1[t]\\nalways ((o2[t]:bv[8] = {3}:bv[8]) && (o3[t]:bv[8] = {4}:bv[8]))\\nF\\nq\\n' | ${TAU_RUN} -X; echo kept=$(cat io_def_kept2.txt); rm -f io_def_kept2.txt"
	"failed to open file[^~]*the update cannot be performed[^~]*kept=keep me"
	NO_FAIL_REGEX REQUIRES hostfs bv)

add_raw_repl_test(io_def_reserved_prefix-spec_file
	"d=$(mktemp -d) && printf 'w_1 : bv[8] := out console.\\nalways w_1[t] = {7}:bv[8].\\n' > \"$d/s.tau\" && ${TAU_RUN} \"$d/s.tau\" < /dev/null; r=$?; rm -rf \"$d\"; echo exit=$r"
	"reserved internal prefix.*exit=1" NO_FAIL_REGEX REQUIRES hostfs bv)

# Failure to open an input must leave the new output file intact.
add_raw_repl_test(io_definition_cmd-rejected_update_keeps_output_file
	"printf 'keep me\\n' > io_def_kept.txt && rm -f io_def_no_such_input.txt && printf 'o2 : bv[8] := out file(\"io_def_kept.txt\").\\ni2 : bv[8] := in file(\"io_def_no_such_input.txt\").\\nrun 2 steps always u[t] = i1[t]\\nalways o2[t]:bv[8] = i2[t]:bv[8]\\nF\\nq\\n' | ${TAU_RUN} -X; echo kept=$(cat io_def_kept.txt); rm -f io_def_kept.txt"
	"failed to open file[^~]*the update cannot be performed[^~]*kept=keep me"
	NO_FAIL_REGEX REQUIRES hostfs bv)

# The label column of the console output is that of the run's own streams: a
# later run of o1 alone prints `o1[0] := `, however long the output names of
# an earlier run in the session were.
add_repl_test(io_definition_cmd-label_width_is_per_run
	"o_a_very_long_stream_name:bv[1] := out console. run 1 steps G (o_a_very_long_stream_name[t]:bv[1] = 1). stop. o1:bv[1] := out console. run 1 steps G (o1[t]:bv[1] = 1)."
	"o_a_very_long_stream_name\\[0\\] := 1.*o1\\[0\\] := 1"
	FAIL_REGEX "Error|o1\\[0\\]  +:=" REQUIRES bv)

# A stream with no declared direction: the error names the stream the user
# wrote and the two declarations that give it one, and the line fails under
# error-quits. Declared as an output, the same formula is accepted.
add_repl_test(io_definition_cmd-undeclared_stream_named
	"sat always (s[t] = 0)"
	"undefined I/O stream s: declare its direction first \\(s := in console or s := out console\\)"
	NO_FAIL_REGEX)
add_raw_repl_test(io_definition_cmd-undeclared_stream_exit_status
	"out=$(${TAU_RUN} --error-quits -e \"sat always (s[t] = 0)\" 2>&1); echo \"exit=$? $out\""
	"^exit=1 .*undefined I/O stream s: declare its direction" NO_FAIL_REGEX)
add_repl_test(io_definition_cmd-declared_stream_accepted
	"s := out console. sat always (s[t] = 0)" "%[0-9]+: T")
