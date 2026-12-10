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

# run_cmd-value_past_constant_size_budget (test_repl-run_cmd.cmake) passed
# the default budget at step 6 only because the values the old splitter
# built grew fast. The values of a stream splitter stay under it for ten
# steps, so the case runs with a budget of 256 (the environment form of
# max-constant-size), which the run passes at step 2, and asks for the
# budget message at whichever step it comes.
if(TEST test_repl-run_cmd-value_past_constant_size_budget)
	set_tests_properties(test_repl-run_cmd-value_past_constant_size_budget
		PROPERTIES ENVIRONMENT "TAU_MAX_CONSTANT_SIZE=256"
		PASS_REGULAR_EXPRESSION "passed the constant size budget")
endif()
