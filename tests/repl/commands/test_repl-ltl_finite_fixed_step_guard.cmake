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
	# by the direct fixpoint route and by the LTL pipeline
	add_repl_test(ltl_finite_fixed_step_guard-${name} "${cmd}"
		"%1: ${verdict}[\r\n]" NO_TRACE ${_env}
		FAIL_REGEX "${_finite_guard_fail}" REQUIRES bv)
	add_repl_test(ltl_finite_fixed_step_guard-${name}-ltlsynt "${cmd}"
		"%1: ${verdict}[\r\n]" NO_TRACE ${_env} TAU_LTL_FIXPOINT_ROUTE=off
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
# A fixed step past the end of a finite trace is a missing value: the
# comparison is false there, so the system cannot end the trace before step
# 3 (and G(i1[t+3]:bv[1] = 1) is F too).
finite_guard_test(fixed_input_step_three
	"realizable G(i1[3]:bv[1] = 1)" F)
# Controls over infinite traces, unchanged.
finite_guard_test(input_infinite
	"realizable G([t = 0] || i1[0]:bv[1] = 1)" F infinite)
finite_guard_test(output_infinite
	"sat G([t = 0] || o1[0]:bv[1] = 1) && G(o1[t]:bv[1] = 0)" F infinite)

# The instances of a conjunct are built as text, one for each step up to its
# largest numeral, and nothing of that work creates a tree node, so the
# limits were never polled: a numeral of a billion ran until memory was
# gone, whatever --time-limit said. It stops at the limit now, and gives no
# verdict. The control, with a numeral the loop finishes, keeps its answer.
# The fixed step is 1, not 0: every statement starts at step 0, where the
# guard is false, so a read of i1[0] makes the formula F at step 0 before
# any instance is built, and the limit is never met. Over infinite traces no
# instance is built at all: the environment sets i1[1] to 0, F at once.
add_repl_test(ltl_finite_fixed_step_guard-huge_numeral_stops_at_the_time_limit_finite
	"realizable G([t > 1000000000] || i1[1]:bv[1] = 1)"
	"time limit reached" NO_TRACE ENV TAU_LTL_SEMANTICS=finite
		TAU_LTL_FIXPOINT_ROUTE=off
	FLAGS --time-limit 1
	FAIL_REGEX "%1: [TF]|ssertion|terminate called|Segmentation|Aborted|UNKNOWN"
	TIMEOUT 60 REQUIRES ltlsynt bv)
add_repl_test(ltl_finite_fixed_step_guard-huge_numeral_infinite
	"realizable G([t > 1000000000] || i1[1]:bv[1] = 1)"
	"%1: F[\r\n]" NO_TRACE ENV TAU_LTL_SEMANTICS=infinite
		TAU_LTL_FIXPOINT_ROUTE=off
	FLAGS --time-limit 1
	FAIL_REGEX "%1: T|limit|ssertion|terminate called|Segmentation|Aborted|UNKNOWN"
	TIMEOUT 60 REQUIRES ltlsynt bv)
foreach(_sem infinite finite)
	# the direct fixpoint route builds no instance: a stretch of steps read
	# alike is one step that repeats. The comparison is asked at step 0, and
	# the environment sets i1[1] to 0
	add_repl_test(ltl_finite_fixed_step_guard-huge_numeral_direct_${_sem}
		"realizable G([t > 1000000000] || i1[1]:bv[1] = 1)"
		"%1: F[\r\n]" NO_TRACE ENV TAU_LTL_SEMANTICS=${_sem}
		FAIL_REGEX "${_finite_guard_fail}" TIMEOUT 60 REQUIRES bv)
endforeach()
add_repl_test(ltl_finite_fixed_step_guard-large_numeral_within_the_time_limit
	"realizable G([t > 30] || i1[1]:bv[1] = 1)"
	"%1: F[\r\n]" NO_TRACE ENV TAU_LTL_SEMANTICS=infinite
		TAU_LTL_FIXPOINT_ROUTE=off
	FLAGS --time-limit 60
	FAIL_REGEX "time limit reached|${_finite_guard_fail}"
	TIMEOUT 120 REQUIRES ltlsynt bv)
