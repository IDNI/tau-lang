#
# A type or a direction that inference finds for a stream lasts for its
# command line only: an earlier question, run or value of a run must not
# change the meaning of a question on a later line. The later commands of
# the same line know it (line_commands_apart-stream_type_known_later). What
# lasts: declarations, the definitions in force with the types of the
# streams they use, and the types written in a history entry.
#
# Q is `sat G (o[t] != 0 && o[t] != 1)`: T for o of the default type, F for
# o of type bv[1]. Each case pins the session's answer lines in order (`=X`
# is a whole answer line `%N: X`); one answer more, an error or a crash
# fails it. Cases marked control give the same answers before the fix.
#
include(add_repl_test)

function(session_stream_types_case name)
	cmake_parse_arguments(PARSE_ARGV 1 _c "NO_ERROR_CHECK" "" "EXPECT;LINES;REQUIRES;FAIL")
	set(_pass "")
	set(_more "")
	foreach(_e ${_c_EXPECT})
		if(_e MATCHES "^=")
			string(SUBSTRING "${_e}" 1 -1 _a)
			string(APPEND _pass "(.*\n)?%[0-9]+: ${_a}\r?\n")
			string(APPEND _more ".*\n%[0-9]+: ")
		else()
			string(APPEND _pass ".*${_e}")
		endif()
	endforeach()
	set(_fail "Assert|Segmentation|terminate called|Abort|${_more}.*\n%[0-9]+: ")
	if(_c_FAIL)
		string(APPEND _fail "|${_c_FAIL}")
	endif()
	if(NOT _c_NO_ERROR_CHECK)
		string(APPEND _fail "|${TAU_REPL_DEFAULT_FAIL_REGEX}")
	endif()
	add_multiline_repl_test(${name} "${_pass}" ${_c_LINES}
		FAIL_REGEX "${_fail}" REQUIRES ${_c_REQUIRES})
endfunction()

set(_sst_q "sat G (o[t] != 0 && o[t] != 1)")
# control: Q fresh
session_stream_types_case(session_stream_types-sat_fresh
	EXPECT =T LINES "${_sst_q}")
# After a question that typed o as bv[1] (before: the second answer F).
session_stream_types_case(session_stream_types-sat_after_typed_question
	EXPECT =T =T LINES "sat G o[t]:bv[1] = 0" "${_sst_q}" REQUIRES bv)
session_stream_types_case(session_stream_types-realizable_after_typed_question
	EXPECT =T =T
	LINES "sat G o[t]:bv[1] = 0" "realizable G (o[t] != 0 && o[t] != 1)"
	REQUIRES bv)
# control: valid fresh
session_stream_types_case(session_stream_types-valid_fresh
	EXPECT =F LINES "valid G (o[t] = 0 || o[t] = 1)")
session_stream_types_case(session_stream_types-valid_after_typed_question
	EXPECT =T =F
	LINES "sat G o[t]:bv[1] = 0" "valid G (o[t] = 0 || o[t] = 1)"
	REQUIRES bv)
# A run types its streams for the run only (before: F).
session_stream_types_case(session_stream_types-after_typed_run
	EXPECT =T LINES "run 1 steps G o[t]:bv[1] = 0" "${_sst_q}" REQUIRES bv)
# A value that a suspended run reads, and the end of the run, leave no type
# behind either (before: F).
session_stream_types_case(session_stream_types-after_value_of_suspended_run
	EXPECT =T
	LINES "type P={a:tau}" "i:P:=in console" "o3:P:=out console"
	"run G o3[t]=i[t]" "{a:\"always o[t]:bv[1]=0.\"}" "q" "${_sst_q}"
	REQUIRES bv)
# A declaration without a type gives the stream none: a type a later
# question infers for it lasts for that question only (before: F).
session_stream_types_case(session_stream_types-bare_declaration_keeps_no_inferred_type
	EXPECT =T =T LINES "o := out console" "sat G o[t]:bv[1] = 0" "${_sst_q}"
	REQUIRES bv)
# control: the bare declaration alone
session_stream_types_case(session_stream_types-bare_declaration
	EXPECT =T LINES "o := out console" "${_sst_q}")
# A type found on a line lasts for the later commands of that line, which
# the line runs one by one, and ends with the line (before: T, T, T, as each
# command dropped what it found).
session_stream_types_case(session_stream_types-type_lasts_for_its_line
	EXPECT =T =F =T LINES "sat G o[t]:bv[1] = 0. ${_sst_q}" "${_sst_q}"
	REQUIRES bv)
# control: a declared type lasts
session_stream_types_case(session_stream_types-declared_type_lasts
	EXPECT =F LINES "o:bv[1] := out console" "${_sst_q}" REQUIRES bv)
# control: a declared type lasts past a question that names the stream
session_stream_types_case(session_stream_types-declared_type_lasts_past_question
	EXPECT =T =F
	LINES "o:bv[1] := out console" "sat G o[t] = 0" "${_sst_q}" REQUIRES bv)

# The internal streams that decide a value of type tau are named after its
# streams (`w_ps0_d_i1` for the input i1): their types end with the line too,
# or a value over an i1 of another type is refused on a later line, naming a
# stream the user never wrote.
session_stream_types_case(session_stream_types-internal_streams_of_a_value
	EXPECT =F =F
	LINES "sat {o1[0]:bv[1] = i1[0]:bv[1]}:tau' & {o2[0]:bv[1] = 0}:tau' = 0"
		"sat {o1[0]:bv[2] = i1[0]:bv[2]}:tau' & {o2[0]:bv[2] = 0}:tau' = 0"
	FAIL "w_ps" REQUIRES bv)
# control: the second question in a session of its own
session_stream_types_case(session_stream_types-internal_streams_of_a_value_fresh
	EXPECT =F
	LINES "sat {o1[0]:bv[2] = i1[0]:bv[2]}:tau' & {o2[0]:bv[2] = 0}:tau' = 0"
	FAIL "w_ps" REQUIRES bv)

# A type declaration refused for a duplicate member registers no type name:
# `(P)` is still a variable on the next line (before: a syntax error at `=`,
# as P had become a type name). The first answer is the control.
session_stream_types_case(stream_direction-refused_type_registers_no_name
	EXPECT =T "duplicate member in type \\(name=P value=a\\)" =T
	LINES "sat ex P (P)=0" "type P={a:sbf,a:sbf}" "sat ex P (P)=0"
	FAIL "Unexpected" NO_ERROR_CHECK REQUIRES sbf)
