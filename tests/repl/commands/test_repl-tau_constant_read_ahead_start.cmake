#
# A Tau constant keeps its formula with its reads ahead moved back: a
# statement that reads only ahead, `always o2[t+1] = 1`, is delayed to
# `always o2[t] = 1`, and must then start one step later. The literal
# `o2[t-1] = o2[t-1]` that kept its start was folded away by the
# construction hooks, so the statement started at step 0 beside a fixed
# read: `{o2[0] = 0 && always o2[t+1] = 1}` asked o2[0] = 1 and was 0. A
# constant now keeps that start with a time constraint, `always ([t < 1]
# || o2[t] = 1)`, as the same formula at top level does with its warm-up;
# a start no constraint keeps (a delayed until) is refused.
#

include(add_repl_test)
include(tau_repl_pack)

set(_read_ahead_start_fail
	"${TAU_REPL_DEFAULT_FAIL_REGEX}|ssertion|terminate called|Segmentation|Aborted|UNKNOWN")

# read_ahead_start_test(<name> <cmd> <verdict> <wrong>): the verdict of the
# one command, failing on the verdict <wrong>
function(read_ahead_start_test name cmd verdict wrong)
	add_repl_test(tau_constant_read_ahead_start-${name} "${cmd}"
		"%1: ${verdict}\n" NO_TRACE
		FAIL_REGEX "${_read_ahead_start_fail}|%1: ${wrong}\n"
		REQUIRES ltlsynt)
endfunction()

# o2 is 0 at step 0 and 1 from step 1 (or 2) on.
read_ahead_start_test(fixed_read_beside_one_ahead
	"sat {o2[0] = 0 && always o2[t+1] = 1}:tau != 0" T F)
read_ahead_start_test(fixed_read_beside_two_ahead
	"sat {o2[0] = 0 && always o2[t+2] = 1}:tau != 0" T F)
# Controls: o2[1] is 1 by the statement; the statement alone holds.
read_ahead_start_test(fixed_read_inside_the_statement
	"sat {o2[1] = 0 && always o2[t+1] = 1}:tau != 0" F T)
read_ahead_start_test(statement_alone
	"sat {always o2[t+1] = 1}:tau != 0" T F)
# A sometimes that reads ahead takes no witness before its start: o2 is 1
# from step 1 on, so o2[t+1] is never 0.
read_ahead_start_test(sometimes_takes_no_witness_before_its_start
	"sat {o2[0] = 0 && always ([t > 0] -> o2[t] = 1) && sometimes o2[t+1] = 0}:tau != 0"
	F T)
# A formula without a temporal operator is one invariant from step 0.
read_ahead_start_test(invariant_beside_fixed_read
	"sat {o2[t+1] = 1 && o2[0] = 0}:tau != 0" T F)
# A delayed until cannot keep its start with a constraint: refused, where it
# answered F (at top level the formula is T).
add_repl_test(tau_constant_read_ahead_start-delayed_until_refused
	"sat {o2[0] = 0 && o3[0] = 1 && (o3[t+1] = 0 U o2[t+1] = 1)}:tau != 0"
	"not supported" NO_TRACE
	FAIL_REGEX "%1: T\n|%1: F\n|ssertion|terminate called|Segmentation|Aborted"
	REQUIRES ltlsynt)
