#
# ltl-semantics finite: a top-level conjunct that reads only fixed steps
# and time constraints is asked by the step counter at its largest fixed
# step, one instance for each step up to one past its largest numeral. The
# system chooses where a finite trace ends, so an instance binds only a
# trace that has its step. `G([t = 0] || i1[0] = 1)` asked its step-1
# instance (`i1[0] = 1`) of every trace, also of one the system ends at
# step 0, and answered F.
#

include(add_repl_test)
include(tau_repl_pack)

# Crashes, assertions and UNKNOWN fail a case besides the default words.
set(_finite_guard_fail
	"${TAU_REPL_DEFAULT_FAIL_REGEX}|ssertion|terminate called|Segmentation|Aborted|UNKNOWN")

# finite_guard_test(<name> <cmd> <verdict> [infinite]): the verdict of the
# one command, over finite traces unless the last argument is "infinite".
function(finite_guard_test name cmd verdict)
	set(_env ENV TAU_LTL_SEMANTICS=finite)
	if(ARGN STREQUAL "infinite")
		set(_env ENV TAU_LTL_SEMANTICS=infinite)
	endif()
	add_repl_test(ltl_finite_fixed_step_guard-${name} "${cmd}"
		"%1: ${verdict}[\r\n]" NO_TRACE ${_env}
		FAIL_REGEX "${_finite_guard_fail}" REQUIRES ltlsynt bv)
endfunction()

# F before the fix: the step-1 instance bound a trace ended at step 0.
finite_guard_test(input_trace_ends_at_zero
	"realizable G([t = 0] || i1[0]:bv[1] = 1)" T)
finite_guard_test(input_trace_ends_at_zero_sat
	"sat G([t = 0] || i1[0]:bv[1] = 1)" T)
finite_guard_test(input_trace_ends_at_one
	"realizable G([t <= 1] || i1[0]:bv[1] = 1) && F([t = 1])" T)
finite_guard_test(output_trace_ends_at_zero
	"sat G([t = 0] || o1[0]:bv[1] = 1) && G(o1[t]:bv[1] = 0)" T)
# the guard asked at step 1, its fixed step, on a trace that reaches it
finite_guard_test(output_fixed_step_one
	"sat G([t <= 1] || o1[1]:bv[1] = 1) && G(o1[t]:bv[1] = 0) && F([t = 1])" T)

# Controls: a trace that must reach the step still has the instance.
finite_guard_test(input_trace_reaches_one
	"realizable G([t = 0] || i1[0]:bv[1] = 1) && F([t = 1])" F)
finite_guard_test(input_trace_reaches_two
	"realizable G([t <= 1] || i1[0]:bv[1] = 1) && F([t = 2])" F)
finite_guard_test(output_trace_reaches_one
	"sat G([t = 0] || o1[0]:bv[1] = 1) && G(o1[t]:bv[1] = 0) && F([t = 1])" F)
finite_guard_test(output_fixed_step_one_reaches_two
	"sat G([t <= 1] || o1[1]:bv[1] = 1) && G(o1[t]:bv[1] = 0) && F([t = 2])" F)
finite_guard_test(input_fixed_step_three_reached
	"realizable G([t != 0] || i1[3]:bv[1] = 1) && F([t = 3])" F)
finite_guard_test(input_fixed_step_three_always_reached
	"realizable G(i1[3]:bv[1] = 1) && F([t = 3])" F)
# a larger numeral: one instance per distinct value, not one per step
finite_guard_test(larger_numeral_ends_at_zero
	"sat G([t = 0] || [t > 30] || o1[0]:bv[1] = 1) && G(o1[t]:bv[1] = 0)" T)
finite_guard_test(larger_numeral_reaches_its_end
	"sat G([t = 0] || [t > 30] || o1[0]:bv[1] = 1) && G(o1[t]:bv[1] = 0) && F([t = 31])" F)
finite_guard_test(larger_numeral_input
	"realizable G([t > 30] || i1[0]:bv[1] = 1)" F)
# an instance that always holds binds nothing, so a large numeral does not
# ask whether the trace reaches its step
finite_guard_test(large_numeral_ends_at_zero
	"sat G([t = 0] || [t > 1000] || o1[0]:bv[1] = 1) && G(o1[t]:bv[1] = 0)" T)
# Controls from review: an instance of a step before the fixed step still
# binds every trace that has its step, and the input of step 0 exists on
# every trace (wrong T on the first two commits of this branch).
finite_guard_test(instance_before_fixed_step_one
	"realizable G([t >= 1] || (i1[0]:bv[1] = 1 && o1[1]:bv[1] = 1))" F)
finite_guard_test(instance_before_fixed_step_three
	"realizable G([t = 2] || (i1[0]:bv[1] = 1 && o1[3]:bv[1] = 1))" F)
finite_guard_test(instance_before_fixed_step_two_copy
	"realizable G([t = 1] || i1[0]:bv[1] = 1 && o1[2]:bv[1] = 1) && G(o1[t]:bv[1] = i1[t]:bv[1])" F)
# Records today's behaviour, not the rule: under the polarity rule a read past
# the end of a finite trace holds under an obligation, so the system could end
# the trace at step 0 and this would be T (compare G(i1[t+3]:bv[1] = 1), T).
# Today a fixed step past the end is read as on every trace, giving F. Left
# open in the PR text; see also G([t >= 2] || i1[1]:bv[1] = 1).
finite_guard_test(fixed_input_step_three
	"realizable G(i1[3]:bv[1] = 1)" F)
# Controls over infinite traces, unchanged.
finite_guard_test(input_infinite
	"realizable G([t = 0] || i1[0]:bv[1] = 1)" F infinite)
finite_guard_test(output_infinite
	"sat G([t = 0] || o1[0]:bv[1] = 1) && G(o1[t]:bv[1] = 0)" F infinite)
