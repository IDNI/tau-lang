#
# ltl-semantics finite: a past operator (S, T, O, H) whose operand holds a
# future operator. Under a decision over finite traces only the formula part
# of the skeleton is read through `ltlfilt --from-ltlf`; the transition of a
# past operator's tester is appended after it and holds on every step. A
# future operator in an operand therefore read the steps after the end of
# the trace, where nothing constrains the outputs, and
# `sat F(O(F(o2[t] = 1))) && G(o2[t] = 0)` was T. In an operand of S or T
# each future operator now reads only the steps of the trace. Found by
# differential testing.
#

include(add_repl_test)
include(tau_repl_pack)

# Crashes, assertions and UNKNOWN fail a case besides the default words.
set(_pof_fail
	"${TAU_REPL_DEFAULT_FAIL_REGEX}|ssertion|terminate called|Segmentation|Aborted|UNKNOWN")

# past_over_future_test(<name> <cmd> <verdict> [infinite]): the verdict of
# the one command, over finite traces unless the last argument is "infinite".
function(past_over_future_test name cmd verdict)
	set(_env ENV TAU_LTL_SEMANTICS=finite)
	if(ARGN STREQUAL "infinite")
		set(_env ENV TAU_LTL_SEMANTICS=infinite)
	endif()
	# by the direct fixpoint route and by the LTL pipeline
	add_repl_test(ltl_finite_past_over_future-${name} "${cmd}"
		"%1: ${verdict}[\r\n]" NO_TRACE ${_env}
		FAIL_REGEX "${_pof_fail}" REQUIRES bv)
	add_repl_test(ltl_finite_past_over_future-${name}-ltlsynt "${cmd}"
		"%1: ${verdict}[\r\n]" NO_TRACE ${_env} TAU_LTL_FIXPOINT_ROUTE=off
		FAIL_REGEX "${_pof_fail}" REQUIRES ltlsynt bv)
endfunction()

set(_o1 "o1[t]:bv[1]")
set(_o2 "o2[t]:bv[1]")

# Wrong before (T): G(o2 = 0) leaves no step of the trace for the witness
# of the future operator inside the past one, so no finite trace satisfies
# the formula. Each shape keeps its tester (no identity removes it).
past_over_future_test(once_over_sometimes
	"sat F(O(F(${_o2} = 1))) && G(${_o2} = 0)" F)
past_over_future_test(since_over_sometimes
	"sat F((${_o1} = 1) S (F(${_o2} = 1))) && G(${_o2} = 0)" F)
past_over_future_test(once_over_until
	"sat F(O((${_o1} = 0) U (${_o2} = 1))) && G(${_o2} = 0)" F)
past_over_future_test(once_over_negated_always
	"sat F(O(!G(${_o2} = 0))) && G(${_o2} = 0)" F)
# T U (o1 = 0) never holds under G(o1 != 0), so the inner until is
# [t >= 1] at its own step, and H of it is false from step 0 on
past_over_future_test(historically_over_until
	"sat F(H((T U (${_o1} = 0)) U [t >= 1])) && G(${_o1} != 0)" F)
past_over_future_test(since_over_negated_always
	"sat F((${_o1} = 1) S (!G(${_o2} = 1))) && G(${_o2} = 1)" F)
# !(a R b) is !a U !b, and !(a W b) is !b U (!a && !b): witnesses again
past_over_future_test(once_over_negated_release
	"sat F(O(!((${_o1} = 0) R (${_o2} = 0)))) && G(${_o2} = 0)" F)
past_over_future_test(once_over_negated_weak_until
	"sat F(O(!((${_o1} = 1) W (${_o2} = 1)))) && G(${_o1} = 1)" F)
# an always statement written as one beside it (a bare conjunct with t is
# refused as too open; always A && B is (always A) && B)
past_over_future_test(bare_conjunct_beside
	"sat always (${_o2} = 1) && F(O(F(${_o2} = 0)))" F)
# the other commands of the decision
past_over_future_test(valid_of_the_negation
	"valid !(F(O(F(${_o2} = 1))) && G(${_o2} = 0))" T)
past_over_future_test(realizable
	"realizable F(O(F(${_o2} = 1))) && G(${_o2} = 0)" F)

# Controls, right before and after. An identity removes the past operator
# (README, Known LTL limitations): H(F x) is F x, O(G x) under G.
past_over_future_test(control_historically_over_sometimes
	"sat F(H(F(${_o2} = 1))) && G(${_o2} = 0)" F)
past_over_future_test(control_always_once_sometimes
	"sat G(O(F(${_o2} = 1))) && G(${_o2} = 0)" F)
# a witness inside the trace is still found
past_over_future_test(control_witness_in_trace
	"sat F(O(F(${_o2} = 1)))" T)
past_over_future_test(control_witness_at_step_two
	"sat F((${_o1} = 1) S (F(${_o2} = 1))) && G(${_o2} = 0 || [t = 2])" T)
past_over_future_test(control_witness_on_a_two_step_trace
	"sat F(O(F(${_o2} = 1) && [t = 0])) && G(${_o2} = 0 || [t = 1]) && G([t <= 1])" T)
past_over_future_test(control_negated_weak_until_in_trace
	"sat F(O(!((${_o1} = 1) W (${_o2} = 1)))) && G(${_o1} = 1 || [t = 3])" T)
# an obligation inside a past operand ends with the trace, and still binds
# every step of it
past_over_future_test(control_always_binds_the_trace
	"sat F((${_o1} = 0) S (G(${_o2} = 1) && [t = 0])) && F(${_o2} = 0)" F)
past_over_future_test(control_always_to_the_end
	"sat F((${_o1} = 0) S (G(${_o2} = 1) && [t = 1])) && G(${_o2} = 1) && G(${_o1} = 0)" T)
past_over_future_test(control_release_to_the_end
	"sat F(O(((${_o1} = 1) R (${_o2} = 1)) && [t = 0])) && G(${_o2} = 1) && G(${_o1} = 0)" T)

# Infinite traces: the same shapes, right before and after.
past_over_future_test(infinite_once_over_sometimes
	"sat F(O(F(${_o2} = 1))) && G(${_o2} = 0)" F infinite)
past_over_future_test(infinite_since_over_sometimes
	"sat F((${_o1} = 1) S (F(${_o2} = 1))) && G(${_o2} = 0)" F infinite)
past_over_future_test(infinite_once_over_until
	"sat F(O((${_o1} = 0) U (${_o2} = 1))) && G(${_o2} = 0)" F infinite)
past_over_future_test(infinite_once_over_negated_always
	"sat F(O(!G(${_o2} = 0))) && G(${_o2} = 0)" F infinite)
past_over_future_test(infinite_historically_over_until
	"sat F(H((T U (${_o1} = 0)) U [t >= 1])) && G(${_o1} != 0)" F infinite)
past_over_future_test(infinite_witness_at_step_two
	"sat F((${_o1} = 1) S (F(${_o2} = 1))) && G(${_o2} = 0 || [t = 2])" T infinite)
