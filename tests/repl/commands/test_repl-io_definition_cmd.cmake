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
# The grammar reads the escape, and no character has this code point.
add_multiline_repl_test(io_definition_cmd-in_file_escaped_surrogate
	"value is not a valid Unicode scalar"
	STDIN "i1:sbf := in file(\"a\\x5cud800\")\\nq\\n" NO_FAIL_REGEX)

# IN-R6: `w_` is the reserved internal witness prefix -- a user stream definition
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
# The refused command must not have given Tau's own one-bit stream a
# two-bit type, nor refuse the command after it. The query is read over finite
# traces: over infinite traces an until beside a read back is refused as not
# supported yet.
set(_later_query "sat (o1[t]:bv[2] = {1}:bv[2]) U ((o2[t]:bv[2] = {1}:bv[2]) && o3[t-1]:bv[2] = o3[t-1]:bv[2])")
add_multiline_repl_test(io_def_reserved_prefix-after_run
	"reserved internal prefix.*%1: T[\r\n]"
	"run 1 steps G(o__ltl_s1[t]:bv[2] = {1}:bv[2])"
	"set ltl-semantics finite" "${_later_query}"
	FAIL_REGEX "Incompatible type information|Type inference failed|%1: F" REQUIRES bv)
add_multiline_repl_test(io_def_reserved_prefix-after_def
	"reserved internal prefix.*%1: T[\r\n]"
	"o__ltl_s1:bv[2] := out console"
	"set ltl-semantics finite" "${_later_query}"
	FAIL_REGEX "Incompatible type information|Type inference failed|%1: F" REQUIRES bv)
# A refused input must not change its direction, even at the same width.
add_multiline_repl_test(io_def_reserved_prefix-after_query
	"%1: T.*reserved internal prefix.*%1: T[\r\n]"
	"set ltl-semantics finite" "${_later_query}" "o__ltl_s1:bv[1] := in console" "${_later_query}"
	FAIL_REGEX "Incompatible type information|Type inference failed|%[12]: F" REQUIRES bv)
add_multiline_repl_test(io_def_reserved_prefix-other_stream
	"%1: T.*reserved internal prefix.*%1: T[\r\n]"
	"set ltl-semantics finite" "${_later_query}" "set ltl-semantics infinite"
	"run 1 steps G(o__ltl_s1[t]:bv[1] = o9[t]:bv[1])"
	"realizable o9[0]:sbf=0"
	FAIL_REGEX "Incompatible type information|Type inference failed|%[12]: F" REQUIRES bv)
# Only the reserved stream is put back: a stream declared beside it on the
# same line keeps its type, and the next commands still use both.
add_multiline_repl_test(io_def_reserved_prefix-beside_a_declaration
	"reserved internal prefix.*%[0-9]+: T.*%[0-9]+: T[\r\n]"
	"i5:bv[2] := in console. o__ltl_s1:bv[2] := out console."
	"set ltl-semantics finite" "${_later_query}" "set ltl-semantics infinite"
	"sat G(o4[t] = i5[t])"
	FAIL_REGEX "Incompatible type information|Type inference failed|%[0-9]+: F" REQUIRES bv)
unset(_later_query)

add_repl_test(io_def_reserved_prefix-state_bit "o__ltl_ms0__ := out console."
	"reserved internal prefix" NO_FAIL_REGEX NO_TRACE)
add_repl_test(io_def_reserved_prefix-bare_in_run "run always o__ltl_s1[t]:bv[8] = 1"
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

# A declared stream may have a name that starts like an operator, a letter or a
# word: the declared name wins where no space follows the operator. lamp, which
# starts like none, is the control.
foreach(_name lamp Hot Fan Gate Oven Sink Tank Unit Water Rail alwaysOn sometimesUp
	onceMore historically1 untilted since2 trigger1 release_it weak_untilX)
	add_multiline_repl_test(io_definition-declared_name_${_name}
		"%1: T[\r\n].*%2: F[\r\n].*${_name}\\[0\\] := 1[\r\n]"
		STDIN "${_name}:sbf := out console\\nsat (F ${_name}[t] = 1) && (G(${_name}[t] = 1))\\nsat (F ${_name}[t] = 0) && G${_name}[t] = 1\\nrun 1 step G ${_name}[t] = 1\\nq\\n"
		FAIL_REGEX "rror|undefined" REQUIRES ltlsynt)
	add_raw_repl_test(io_definition-declared_name_${_name}_in_a_file
		"d=$(mktemp -d) && printf '${_name}:sbf := out console.\\nvalve:sbf := out console.\\nG ${_name}[t] = 1 && F ${_name}[t] = valve[t].\\n' > $d/s.tau && ${TAU_RUN} --quit $d/s.tau < /dev/null; r=$?; rm -rf $d; exit $r"
		"${_name}\\[0\\] +:= 1[\r\n]" FAIL_REGEX "rror|undefined" REQUIRES hostfs ltlsynt)
endforeach()
# in a constant of type tau, a definition, an input and an update, printed and
# read back, and in an error, whose place and text are those typed
foreach(_out lamp Hot)
	if(_out STREQUAL "Hot")
		set(_in Oven)
	else()
		set(_in button)
	endif()
	string(LENGTH "sat G ${_out}[t] = =" _place)
	add_multiline_repl_test(io_definition-declared_name_in_a_constant_${_out}
		"%1: T[\r\n].*%2: F[\r\n]"
		STDIN "${_out}:sbf := out console\\nsat { G ${_out}[t] = 1 }:tau != 0\\nsat { G ${_out}[t] = 1 }:tau & { F ${_out}[t] = 0 }:tau != 0\\nq\\n"
		FAIL_REGEX "rror|undefined" REQUIRES ltlsynt)
	add_multiline_repl_test(io_definition-declared_name_in_a_definition_${_out}
		"${_out}\\[0\\] := 1[\r\n]"
		STDIN "${_out}:sbf := out console\\nhold(x:sbf) := G ${_out}[t] = x\\nrun 1 step hold(1)\\nq\\n"
		FAIL_REGEX "rror|undefined" REQUIRES ltlsynt)
	add_multiline_repl_test(io_definition-declared_name_of_an_input_${_out}
		"${_in}\\[0\\].*${_out}\\[0\\] +:= 1[\r\n]"
		STDIN "${_in}:sbf := in console\\n${_out}:sbf := out console\\nrun 1 step G ${_out}[t] = ${_in}[t]\\n1\\nq\\n"
		FAIL_REGEX "rror|undefined" REQUIRES ltlsynt)
	add_multiline_repl_test(io_definition-declared_name_in_an_update_${_out}
		"Updated specification.*${_out}\\[1\\] +:= 1[\r\n]"
		STDIN "${_out}:sbf := out console\\nrun 3 steps G(u[t] = i1[t]) && G(o1[t]:sbf = 0)\\nG ${_out}[t] = 1\\nF\\nq\\nq\\n"
		FAIL_REGEX "undefined|no update was performed" REQUIRES ltlsynt)
	add_multiline_repl_test(io_definition-declared_name_printed_is_read_back_${_out}
		"always [(]?${_out}\\[t\\].*%2: T[\r\n]"
		STDIN "${_out}:sbf := out console\\nn G ${_out}[t] = 1\\nvalid %1 <-> (G ${_out}[t] = 1)\\nq\\n"
		FAIL_REGEX "rror|undefined|%2: F" REQUIRES ltlsynt)
	add_multiline_repl_test(io_definition-operator_with_a_space_beside_${_out}
		"%1: T[\r\n]"
		STDIN "${_out}:sbf := out console\\not:sbf := out console\\nsat (G H ot[t] = 1) && (G ${_out}[t] = 0)\\nq\\n"
		FAIL_REGEX "rror|undefined|%1: F" REQUIRES ltlsynt)
	add_multiline_repl_test(io_definition-error_after_a_declared_name_${_out}
		"Unexpected '=' at 1:${_place} [(]${_place}[)]: sat G ${_out}\\[t\\] = ="
		STDIN "${_out}:sbf := out console\\nsat G ${_out}[t] = = 1\\nq\\n"
		FAIL_REGEX "%1:")
endforeach()
# behind a count of steps a decimal number and a bound name that starts like an
# operator leave the text one reading, as such a stream does
add_repl_test(io_definition-count_of_steps_before_a_decimal
	"run 1 step G o1[t]:qlt = 0.5" "o1\\[0\\] := 1/2[\r\n]"
	FAIL_REGEX "rror|too open")
add_repl_test(io_definition-count_of_steps_before_a_bound_name
	"run 1 step G ex G2 (G2 = o1[t]:sbf && G2 = 1)" "o1\\[0\\] := 1[\r\n]"
	FAIL_REGEX "rror|too open")
# where no such name is declared the operator needs no space
add_repl_test(io_definition-operator_without_a_space
	"sat Go1[t]:sbf = 1 && Fo1[t]:sbf = 0" "%1: F" FAIL_REGEX "rror|%1: T" NO_TRACE)
# a stream named by the operator letter alone, beside a time constraint
add_multiline_repl_test(io_definition-declared_name_is_an_operator_letter
	"%1: T[\r\n].*%2: F[\r\n]"
	STDIN "G:sbf := out console\\nsat (G G[t] = 1) && G([t > 0] -> G[0] = 1)\\nsat (G G[t] = 1) && G[1] = 0\\nq\\n"
	FAIL_REGEX "rror|undefined|%1: F" REQUIRES ltlsynt)

# A stream declared without a type that an update reads first has the update's
# type from there on: the input is asked for and the output is played once.
foreach(_type "" ":bv[1]")
	if(_type STREQUAL "")
		set(_n untyped)
	else()
		set(_n typed)
	endif()
	add_multiline_repl_test(io_definition-${_n}_input_of_an_update
		"sensor\\[1\\] : bv\\[1\\].*valve\\[1\\] +:= 1.*valve\\[2\\] +:= 0"
		STDIN "sensor${_type} := in console\\nvalve${_type} := out console\\nrun 3 steps G(u[t] = i1[t]) && G(o1[t]:bv[1] = 0)\\nG valve[t]:bv[1] = sensor[t]:bv[1]\\nF\\n1\\nF\\n0\\nq\\nq\\n"
		FAIL_REGEX "failed to find the type|untyped" REQUIRES ltlsynt bv)
	add_multiline_repl_test(io_definition-${_n}_output_of_an_update
		"valve\\[1\\] +:= 1[\r\n]"
		STDIN "valve${_type} := out console\\nrun 3 steps G(u[t] = i1[t]) && G(o1[t]:bv[1] = 0)\\nG valve[t]:bv[1] = 1\\nF\\nq\\nq\\n"
		FAIL_REGEX "failed to find the type|valve\\[1\\][^\n]*\n+valve\\[1\\]" REQUIRES ltlsynt bv)
endforeach()
