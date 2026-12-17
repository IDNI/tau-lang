#
# A past operator over a future operand under a root `always`: the
# identities G(b || O p) = b W p and G(b || H p) = G(!p -> G b) hold when
# the `always` is asked from step 0. A formula that reads a lookback starts
# its always statements at the deepest one (README "Lookback
# initialization"), while `O p` there still sees the steps before it, so
# `realizable G(([t >= 1] && i1[t-1] = 1) || O(F [t = 0]))` answered F: the
# `W` asked at step 1 lost the witness of step 0. The answers below are the
# same whether a clause starts at step 0 or at its lookback: each read
# before step 0 is guarded or cannot matter.
# Every statement starts at step 0 now, and a past operator over a future
# operand beside a read back is refused for now (README, Lookback
# initialization, rule 8, and Known LTL limitations): the cases with a
# lookback accept that refusal or the verdict, never the other verdict.
#

include(add_repl_test)
include(tau_repl_pack)

# Crashes, assertions and UNKNOWN fail a case besides the default words.
set(_once_start_fail
	"${TAU_REPL_DEFAULT_FAIL_REGEX}|ssertion|terminate called|Segmentation|Aborted|UNKNOWN")

function(once_start_test name cmd verdict)
	add_repl_test(ltl_once_rewrite_clause_start-${name} "${cmd}"
		"%1: ${verdict}[\r\n]" NO_TRACE
		FAIL_REGEX "${_once_start_fail}" REQUIRES ltlsynt bv)
endfunction()
function(once_start_refused_test name cmd verdict other)
	add_repl_test(ltl_once_rewrite_clause_start-${name} "${cmd}"
		"beside a read before the current step is not supported yet|%1: ${verdict}" NO_TRACE
		FAIL_REGEX "${_once_start_fail}|%1: ${other}" REQUIRES ltlsynt bv)
endfunction()

# Wrong before the fix.
once_start_refused_test(covered_input_realizable
	"realizable G(([t >= 1] && i1[t-1]:bv[1] = 1) || O(F [t = 0]))" T F)
once_start_refused_test(input_realizable
	"realizable G((i1[t-1]:bv[1] = 1) || O(F [t = 0]))" T F)
once_start_refused_test(covered_input_sat
	"sat G(([t >= 1] && i1[t-1]:bv[1] = 1) || O(F [t = 0]))" T F)
once_start_refused_test(covered_output_sat
	"sat G(([t >= 1] && o1[t-1]:bv[1] = 1) || O(F [t = 0])) && G(o1[t]:bv[1] = 0)" T F)
once_start_refused_test(covered_historically_sat
	"sat G(([t >= 1] && o1[t-1]:bv[1] = 1) || H(G [t >= 1])) && G(o1[t]:bv[1] = 0)" F T)

# the lookback that moves the start sits in another always statement
once_start_refused_test(lookback_in_another_always
	"realizable G(([t >= 1] && i1[t-1]:bv[1] = 1) || O(F [t = 0])) && G(o1[t]:bv[1] = i1[t]:bv[1])" T F)

# Controls: read from step 0, the identities still apply.
# A sometimes clause is a clause of its own, so its lookback leaves the
# always part at step 0: the identity still applies (without it the past
# testers bound the verdict from two sides and answer UNKNOWN here). From
# step 0 the lookback is beside the past operator, refused for now.
once_start_refused_test(lookback_only_in_sometimes
	"realizable G((o1[t]:bv[1] = 1) || O(F(i1[t]:bv[1] = 1))) && F(o2[t-1]:bv[1] = 1)" T F)
once_start_test(at_zero_input_realizable
	"realizable G((i1[t]:bv[1] = 1) || O(F [t = 0]))" T)
once_start_test(at_zero_input_unrealizable
	"realizable G((i1[t]:bv[1] = 1) || O([t = 1] && F(i1[t]:bv[1] = 0)))" F)
once_start_test(at_zero_output_sat
	"sat G((o1[t]:bv[1] = 1) || O(F [t = 0])) && G(o1[t]:bv[1] = 0)" T)
once_start_test(at_zero_historically_unsat
	"sat G((o1[t]:bv[1] = 1) || H(G [t >= 1])) && G(o1[t]:bv[1] = 0)" F)
once_start_test(at_zero_historically_sat
	"sat G((o1[t]:bv[1] = 1) || H(F [t = 0]))" T)
