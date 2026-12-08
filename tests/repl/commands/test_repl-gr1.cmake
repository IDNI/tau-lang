include(add_repl_test)
include(tau_repl_pack)
include(gr1_specs)

add_repl_test(gr1-route_option "set gr1-route native. get gr1-route" "native")
add_repl_test(gr1-implication_option "set gr1-implication strict. get gr1-implication" "strict")
add_repl_test(gr1-route_option_refuses_a_word "set gr1-route maybe" "gr1-route" NO_FAIL_REGEX)

# the native route: a verdict line of its own, and no ltlsynt
gr1_arbiter(_arb3 3)
set(_no_spot "\\[ltl_aba\\]|ltlsynt_calls")
add_repl_test(gr1-recurrence_without_assumption
	"realizable (G (o1[t]:bv[1] = 1 -> i1[t-1]:bv[1] = 1)) && (G (F (o1[t]:bv[1] = 1)))"
	"\\[gr1\\] UNREALIZABLE.*%[0-9]+: F" FLAGS --gr1-route native FAIL_REGEX "${_no_spot}" REQUIRES bv)
add_repl_test(gr1-arbiter3 "realizable ${_arb3}"
	"\\[gr1\\] REALIZABLE.*%[0-9]+: T" FLAGS --gr1-route native FAIL_REGEX "${_no_spot}" REQUIRES bv)
# the monitor of F reads only the past: the system predicts no input
add_repl_test(gr1-lookback_two "realizable G (F (i1[t]:bv[1] <= i1[t-2]:bv[1]))"
	"\\[gr1\\] REALIZABLE.*%[0-9]+: T" FLAGS --gr1-route native FAIL_REGEX "${_no_spot}" REQUIRES bv)
add_repl_test(gr1-route_off_keeps_spot "realizable ${_arb3}"
	"\\[ltl_aba\\] REALIZABLE" FLAGS --gr1-route off FAIL_REGEX "\\[gr1\\]" REQUIRES ltlsynt bv)
