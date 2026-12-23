#
# Runs whose outputs are tau values strictly between 0 and 1: the value tests
# a stream of its own (tau_bad_splitter), not a fresh uninterpreted constant.
# Kept apart from test_repl-run_cmd.cmake, which other branches extend.
#

include(add_repl_test)

# An output of type tau strictly between 0 and 1 tests a stream of its own,
# not a fresh uninterpreted constant (which would make it 0 or 1).
add_repl_test(run_cmd-tau_output_between_0_and_1_tests_a_stream
	"run 2 steps G(o1[t]:tau != 0 && o1[t]:tau != 1)"
	"o1\\[1\\] := [^<\r\n]*[\r\n]" FAIL_REGEX "<:split|rror")

# A realizability check plays the strategy it found to check it, and that
# play splits 1 as the run does. While a split named a fresh constant from a
# counter shared by the whole process, the run after the check printed
# `<:split2> != 0` where a fresh process printed `<:split1> != 0`. The split
# stream is chosen from the formula alone, so both print the same value,
# `always o__split1[t]:tau = 0`, or (one Boolean algebra for tau, 21 Dec
# 2026: the split of E is E & { always o__split<n>[t]:tau = 0 }:tau) the
# term `{ always o__split1[t]:tau = 0 }:tau`, possibly as `1 & ...`.
set(_tau_split_spec "F (o1[t]:tau != 0 && o1[t] != 1)")
add_multiline_repl_test(run_cmd-tau_value_between_0_and_1_fresh_process
	"o1\\[0\\] := [^\n]*always o__split1\\[t\\]:tau = 0( \\}:tau)?[\r\n]"
	STDIN "run 1 step ${_tau_split_spec}\\nq\\n"
	FAIL_REGEX "<:split|o__split[02-9]|rror" REQUIRES ltlsynt)
add_multiline_repl_test(run_cmd-tau_value_between_0_and_1_after_realizable
	"%1: T[\r\n].*o1\\[0\\] := [^\n]*always o__split1\\[t\\]:tau = 0( \\}:tau)?[\r\n]"
	STDIN "realizable ${_tau_split_spec}\\nrun 1 step ${_tau_split_spec}\\nq\\n"
	FAIL_REGEX "<:split|o__split[02-9]|rror" REQUIRES ltlsynt)

# A value that is a union or a complement of `{ }` constants is one value also
# where a constant in it reads `<:c>`: the run puts the value of <:c> in and
# plays on.
set(_tau_reads_c "{ o1[t]:bv[1] = <:c>:bv[1] }:tau")
set(_tau_no_value "No Boolean algebra element|program-set literal|rror")
add_repl_test(run_cmd-tau_union_with_a_chosen_constant
	"run 2 steps o5[0]:tau = (${_tau_reads_c} | { o1[t]:bv[1] = 0 }:tau) && <:c>:bv[1] = 1"
	"o5\\[0\\] := [^\r\n]+[\r\n].*o5\\[1\\] := "
	FAIL_REGEX "${_tau_no_value}" REQUIRES bv)
add_repl_test(run_cmd-tau_union_with_a_chosen_constant_at_every_step
	"run 2 steps (always o5[t]:tau = (${_tau_reads_c} | { o1[t]:bv[1] = 0 }:tau)) && <:c>:bv[1] = 1"
	"o5\\[0\\] := [^\r\n]+[\r\n].*o5\\[1\\] := "
	FAIL_REGEX "${_tau_no_value}" REQUIRES bv)
# As an update it is in force from step 1 on: o1 is 1 or 2 there, of the four
# values of its type.
add_repl_test(run_cmd-tau_union_with_a_chosen_constant_as_an_update
	"run 2 steps u[0] = ({ o1[t]:bv[2] = <:c>:bv[2] }:tau | { o1[t]:bv[2] = {2} }:tau) && <:c>:bv[2] = {1}"
	"o1\\[1\\] := [12][\r\n]"
	FAIL_REGEX "${_tau_no_value}" REQUIRES bv)
add_repl_test(run_cmd-tau_complement_with_a_chosen_constant_as_an_update
	"run 2 steps u[0] = ${_tau_reads_c}' && <:c>:bv[1] = 0"
	"o1\\[1\\] := [01][\r\n]"
	FAIL_REGEX "${_tau_no_value}" REQUIRES bv)
# A rule that keeps an output below a set reads the complement of that set: with
# <:d> chosen, with its value given, below a union, and below a set that the value
# leaves without a condition. The last case has no constant and is the control.
foreach(_case
	"chosen|{ G(o2[t]:sbf & <:d>:sbf != 0) }:tau|T"
	"given|{ G(o2[t]:sbf & <:d>:sbf != 0) }:tau|<:d>:sbf = 1"
	"union|({ G(o2[t]:sbf = <:d>:sbf) }:tau \\| { G o3[t]:sbf = 0 }:tau)|T"
	"everything|{ G(i1[t]:sbf & <:d>:sbf = 0) }:tau|<:d>:sbf = 0"
	"control|{ G(o2[t]:sbf != 0) }:tau|T")
	string(REPLACE "\\|" "OR" _case "${_case}")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _set)
	list(GET _case 2 _value)
	string(REPLACE "OR" "|" _set "${_set}")
	add_repl_test(run_cmd-tau_output_below_a_set_with_a_constant_${_name}
		"run 3 steps G(o1[t]:tau != 0 && o1[t]:tau <= ${_set}) && ${_value}"
		"o1\\[0\\] := [^F\r\n][^\r\n]*[\r\n].*o1\\[2\\] := [^F\r\n]"
		FAIL_REGEX "${_tau_no_value}|no value" REQUIRES sbf ltlsynt)
endforeach()
