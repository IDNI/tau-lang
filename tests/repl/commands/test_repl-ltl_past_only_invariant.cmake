#
# A formula without a future operator (only S, T, O, H) holds at every step. The decision reads it so, but the bit
# game of `tau gen --aiger` solved it at one step: the circuit of
# H(o1 = i1) copied the input at step 0 and wrote its complement from step 1
# on.
#

include(add_repl_test)

set(_past_only_fail
	"${TAU_REPL_DEFAULT_FAIL_REGEX}|Assertion|Segmentation|terminate called|Aborted|core dumped|wrong at step|error:")

# `tau gen --aiger` writes the circuit of `spec`; check_aiger_trace.sh plays
# it on the named input streams and checks that output `out` equals input
# `in` at every step from `from` on. It prints one line: `ok ...`, or
# `wrong at step ...` or `error: ...`, both fail patterns.
function(add_past_only_circuit_test name spec from rel streams)
	add_raw_repl_test(ltl_past_only_invariant-${name}
		"d=$(mktemp -d) && printf '${spec}\\n' > $d/s.tau && ${TAU_RUN} gen --aiger $d/s.tau && bash ${CMAKE_CURRENT_LIST_DIR}/../check_aiger_trace.sh $d/s.aag ${from} ${rel} ${streams}; r=$?; rm -rf $d; exit $r"
		"\nok ${rel} from step ${from} on 12 steps\n" FAIL_REGEX "${_past_only_fail}"
		REQUIRES hostfs bv ltlsynt)
endfunction()

# Control: the invariant written out. Its answer does not change.
add_past_only_circuit_test(always_copies_every_step
	"G(o1[t]:bv[1] = i1[t]:bv[1])"
	0 "o1=i1" "i1=100110100101")

# H(o1 = i1) at every step: o1 copies i1 at every step.
# Before: wrong at step 1 (the circuit wrote the complement from step 1 on).
add_past_only_circuit_test(historically_copies_every_step
	"H(o1[t]:bv[1] = i1[t]:bv[1])"
	0 "o1=i1" "i1=100110100101")

# (i2 = 1) T (o1 = i1) at every step asks o1 = i1 at every step, whatever
# i2 does; i2 differs from i1 at most steps, so a circuit that copies i2
# fails. Before: wrong at step 1.
add_past_only_circuit_test(trigger_copies_every_step
	"(i2[t]:bv[1] = 1) T (o1[t]:bv[1] = i1[t]:bv[1])"
	0 "o1=i1" "i1=100110100101 i2=011011001010")

# The checker itself: a circuit that copies i2 where o1 must copy i1 is
# reported wrong (at step 0, where i1 = 1 and i2 = 0).
add_raw_repl_test(ltl_past_only_invariant-checker_rejects_the_other_input
	"d=$(mktemp -d) && printf 'G(o1[t]:bv[1] = i2[t]:bv[1])\\n' > $d/s.tau && ${TAU_RUN} gen --aiger $d/s.tau && bash ${CMAKE_CURRENT_LIST_DIR}/../check_aiger_trace.sh $d/s.aag 0 o1=i1 i1=100110100101 i2=011011001010; r=$?; rm -rf $d; exit $r"
	"\nwrong at step 0: o1=0 i1=1 [(]outputs 011011001010[)]\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|Assertion|Segmentation|terminate called|Aborted|core dumped|\nok |error:"
	REQUIRES hostfs bv ltlsynt)
