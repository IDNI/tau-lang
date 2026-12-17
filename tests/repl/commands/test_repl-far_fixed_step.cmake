#
# A fixed step far from step 0: a numeral such as [t > 100000] or a fixed
# position such as o2[100000]. The check of the always part runs the
# continuation from the first step up to one past the last fixed step, and
# the time constraint gets one initial condition for each step up to its
# numeral. Such a command takes long, but it gives the right answer or stops
# at the user's limit; it never crashes and never answers wrongly. The gap
# up to the far step is not shortened: a parity over the steps in between
# decides the answer (the odd and even controls below).
#

include(add_repl_test)

# Crashes, assertions and UNKNOWN fail a case besides the given words.
set(_far_crash "ssertion|terminate called|Segmentation|Aborted|dumped|UNKNOWN")

# The commands of the report crashed or ran for minutes without a limit.
# With a short time limit they stop at it (or answer, on a machine fast
# enough), and the run plays no wrong step.
add_repl_test(far_fixed_step-time_constraint_run
	"run 2 steps G([t > 100000] -> o1[t]:bv[1] = 1) && o2[100000]:bv[1] = 1."
	"time limit reached|o2\\[1\\] :="
	NO_TRACE FLAGS --time-limit 2
	FAIL_REGEX "no solution|unsat|${_far_crash}"
	TIMEOUT 120 REQUIRES bv)
add_repl_test(far_fixed_step-this_stream_run
	"run 2 steps o2[100000]:bv[1] = 1 && G(o4[t]:bv[1] = 1 <-> this[t] = 0)."
	"time limit reached|o4\\[1\\] :="
	NO_TRACE FLAGS --time-limit 2
	FAIL_REGEX "no solution|unsat|${_far_crash}"
	TIMEOUT 120 REQUIRES bv)

# o1 alternates from o1[0] = 0, so it is 1 at every odd step: the spec is
# unsat for an odd fixed step and sat for an even one. A shortened gap would
# lose the parity. The far case stops at the limit or answers F, never T.
add_repl_test(far_fixed_step-parity_far_odd
	"sat o1[0]:sbf = 0 && G(o1[t]:sbf = o1[t-1]:sbf' && ([t = 100001] -> o1[t]:sbf = 0))"
	"time limit reached|%1: F[\r\n]"
	NO_TRACE FLAGS --time-limit 2
	FAIL_REGEX "%1: T|${_far_crash}"
	TIMEOUT 120)
add_repl_test(far_fixed_step-parity_odd
	"sat o1[0]:sbf = 0 && G(o1[t]:sbf = o1[t-1]:sbf' && ([t = 11] -> o1[t]:sbf = 0))"
	"%1: F[\r\n]" NO_TRACE FAIL_REGEX "%1: T|${_far_crash}")
add_repl_test(far_fixed_step-parity_even
	"sat o1[0]:sbf = 0 && G(o1[t]:sbf = o1[t-1]:sbf' && ([t = 10] -> o1[t]:sbf = 0))"
	"%1: T[\r\n]" NO_TRACE FAIL_REGEX "%1: F|${_far_crash}")

# The output copies the previous input, and at step 41 (not a power of two) it
# must be 0. That is unsatisfiable because the input at step 40 is universally
# quantified and can be 1, so the answer is F. This checks the input
# quantification at a step that is not a power of two.
add_repl_test(far_fixed_step-parity_odd_past_the_last_check
	"sat G(o1[t]:sbf = i1[t-1]:sbf && ([t = 41] -> o1[t]:sbf = 0))"
	"%1: F[\r\n]" NO_TRACE FAIL_REGEX "%1: T|${_far_crash}"
	TIMEOUT 600)
add_repl_test(far_fixed_step-parity_even_past_the_last_check
	"sat o1[0]:sbf = 0 && G(o1[t]:sbf = o1[t-1]:sbf' && ([t = 40] -> o1[t]:sbf = 0))"
	"%1: T[\r\n]" NO_TRACE FAIL_REGEX "%1: F|${_far_crash}"
	TIMEOUT 600)
