#
# The circuit of `tau gen --aiger` and the machine of `--machine` read a
# specification as `realizable` and `run` read it
#

include(add_repl_test)
include(add_compile_test)

set(TAU_AIGER_TRACE_CHECKER "${CMAKE_CURRENT_LIST_DIR}/../check_aiger_trace.cmake")

# add_aiger_trace_test(<name> <spec> STEPS <n> [SEED <n>])
#
# `tau gen --aiger` of a bv[1] spec, played for STEPS steps on seeded random
# input bits: its trace satisfies the spec (check_aiger_trace.cmake).
function(add_aiger_trace_test test_name spec)
	cmake_parse_arguments(PARSE_ARGV 2 _tau "" "STEPS;SEED" "")
	set(_tau_REQUIRES hostfs ltlsynt bv)
	tau_repl_gate_case("test_repl-${test_name}" spec)
	set(_args "-DTAU=${TAU_LAUNCHER}" "-DSPEC=${spec}"
		"-DTMP=${CMAKE_BINARY_DIR}/test_repl-${test_name}.scratch"
		"-DSTEPS=${_tau_STEPS}")
	if(DEFINED _tau_SEED)
		list(APPEND _args "-DSEED=${_tau_SEED}")
	endif()
	add_test(NAME "test_repl-${test_name}"
		COMMAND ${CMAKE_COMMAND} ${_args} -P "${TAU_AIGER_TRACE_CHECKER}")
	set_tests_properties("test_repl-${test_name}" PROPERTIES
		PASS_REGULAR_EXPRESSION "CIRCUIT: "
		LABELS browser_skip
		TIMEOUT 300)
	tau_repl_disable_skipped("test_repl-${test_name}")
endfunction()

# A formula with past operators only holds at every step, as `realizable`
# and `run` read it (the always of each conjunct, which the warning about
# a conjunct without a future operator names). The circuit read it once,
# at its first step: o1 = 0, 1, 1, ... for a trigger,
add_aiger_trace_test(aiger_trace-trigger_past_only
	"(o1[t]:bv[1] = 0) T (o1[t]:bv[1] = 0)" STEPS 6)
# for a historically,
add_aiger_trace_test(aiger_trace-historically_past_only
	"H(o1[t]:bv[1] = 0)" STEPS 6)
# and for a historically beside a copy of an input.
add_aiger_trace_test(aiger_trace-historically_beside_an_input
	"H(o1[t]:bv[1] = 0) && H(o2[t]:bv[1] = i1[t]:bv[1])" STEPS 8 SEED 3)
# A historically of a copy of an input alone, and a trigger whose left side
# is an input: o1 copies i1 at every step, whatever i2 does. The circuit
# copied i1 at step 0 and wrote its complement from step 1 on.
add_aiger_trace_test(aiger_trace-historically_copy_of_an_input
	"H(o1[t]:bv[1] = i1[t]:bv[1])" STEPS 8 SEED 7)
add_aiger_trace_test(aiger_trace-trigger_copy_of_an_input
	"(i2[t]:bv[1] = 1) T (o1[t]:bv[1] = i1[t]:bv[1])" STEPS 8 SEED 11)
# Controls, right before too: the same under always, a lookback, and an
# input. Every statement starts at step 0, so the lookback is covered by a
# time constraint and the delay is written forward.
add_aiger_trace_test(aiger_trace-control_trigger_under_always
	"always ((o1[t]:bv[1] = 0) T (o1[t]:bv[1] = 0))" STEPS 6)
add_aiger_trace_test(aiger_trace-control_lookback_under_always
	"always ([t > 0] -> o1[t-1]:bv[1] = 0)" STEPS 6)
add_aiger_trace_test(aiger_trace-control_delay_of_an_input
	"always (o1[t+1]:bv[1] = i1[t]:bv[1])" STEPS 8 SEED 5)
add_aiger_trace_test(aiger_trace-control_copy_of_an_input
	"always (o1[t]:bv[1] = i1[t]:bv[1])" STEPS 8 SEED 9)

# Latches of the state: an answer some time after each request, never two at
# once, and never an answer in two steps in a row; a value kept until the next
# request; and an output that depends on what was read two steps before.
add_aiger_trace_test(aiger_trace-two_requests_answered_in_turn
	"always ((i1[t]:bv[1] = 1 -> F (o1[t]:bv[1] = 1)) && (i2[t]:bv[1] = 1 -> F (o2[t]:bv[1] = 1)) && !(o1[t]:bv[1] = 1 && o2[t]:bv[1] = 1) && (o1[t]:bv[1] = 1 -> o1[t+1]:bv[1] = 0))"
	STEPS 12 SEED 13)
add_aiger_trace_test(aiger_trace-value_kept_until_a_request
	"always (i1[t+1]:bv[1] = 0 -> o1[t+1]:bv[1] = o1[t]:bv[1]) && always (i1[t+1]:bv[1] = 1 -> o1[t+1]:bv[1] != o1[t]:bv[1])"
	STEPS 12 SEED 17)
add_aiger_trace_test(aiger_trace-exclusive_or_with_two_steps_before
	"always (o1[t+2]:bv[1] = i1[t+2]:bv[1] ^ i1[t]:bv[1])"
	STEPS 12 SEED 19)

# The machine of `tau compile --machine` comes from the same game.
add_compile_machine_test(compile_verb-machine_historically_beside_an_input
	"H(o1[t]:bv[1] = 0) && H(o2[t]:bv[1] = i1[t]:bv[1])"
	STEPS 8 SEED 3)
