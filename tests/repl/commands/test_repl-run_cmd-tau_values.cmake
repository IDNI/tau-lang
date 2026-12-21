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
