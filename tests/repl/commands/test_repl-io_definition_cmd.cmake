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
add_repl_test(io_def_reserved_prefix-warmup "o__warmup := out console."
	"reserved internal prefix" NO_FAIL_REGEX NO_TRACE)
add_repl_test(io_def_reserved_prefix-state_bit "o__ltl_ms0__ := out console."
	"reserved internal prefix" NO_FAIL_REGEX NO_TRACE)
add_repl_test(io_def_reserved_prefix-bare_in_run "run always o__warmup[t]:bv[8] = 1"
	"reserved internal prefix" NO_FAIL_REGEX NO_TRACE)
# A rejected update leaves the file of each of its new outputs as it was:
# o3's file cannot be opened, and o2's file, opened before it, was emptied.
add_raw_repl_test(io_definition_cmd-rejected_update_keeps_every_output_file
	"printf 'keep me\\n' > io_def_kept2.txt && rm -rf io_def_no_such_dir && printf 'o2 : bv[8] := out file(\"io_def_kept2.txt\").\\no3 : bv[8] := out file(\"io_def_no_such_dir/x.txt\").\\nrun 2 steps u[t] = i1[t]\\n(o2[t]:bv[8] = {3}:bv[8]) && (o3[t]:bv[8] = {4}:bv[8])\\nF\\nq\\n' | ${TAU_RUN} -X; echo kept=$(cat io_def_kept2.txt); rm -f io_def_kept2.txt"
	"no update was performed[^~]*kept=keep me"
	NO_FAIL_REGEX REQUIRES hostfs bv)

add_raw_repl_test(io_def_reserved_prefix-spec_file
	"d=$(mktemp -d) && printf 'w_1 : bv[8] := out console.\\nalways w_1[t] = {7}:bv[8].\\n' > \"$d/s.tau\" && ${TAU_RUN} \"$d/s.tau\" < /dev/null; r=$?; rm -rf \"$d\"; echo exit=$r"
	"reserved internal prefix.*exit=1" NO_FAIL_REGEX REQUIRES hostfs bv)

# An update whose new input cannot be opened is rejected and leaves the file
# of its new output as it was; the file was emptied.
add_raw_repl_test(io_definition_cmd-rejected_update_keeps_output_file
	"printf 'keep me\\n' > io_def_kept.txt && rm -f io_def_no_such_input.txt && printf 'o2 : bv[8] := out file(\"io_def_kept.txt\").\\ni2 : bv[8] := in file(\"io_def_no_such_input.txt\").\\nrun 2 steps u[t] = i1[t]\\no2[t]:bv[8] = i2[t]:bv[8]\\nF\\nq\\n' | ${TAU_RUN} -X; echo kept=$(cat io_def_kept.txt); rm -f io_def_kept.txt"
	"no update was performed[^~]*kept=keep me"
	NO_FAIL_REGEX REQUIRES hostfs bv)
