include(add_repl_test)

#
# The diagnostics of a step of `run` print in their place when stdout and
# stderr go to one pipe. Stdout is block-buffered there and stderr is not, so
# the warning of step 0 (its update is dropped) used to print out of line
# against the outputs and the "Execution step" header of the steps around it.
# The output of the step is now flushed before its diagnostics are written.
# The warning comes after the output of step 0 and before the header of step 1.
# Under `always` the update stays in u[t] and the warning may print at later
# steps too, so the order is pinned per step and not the count; the run is
# two steps, so no header of a third step may print. The value of the update
# stream u at step 0 prints with the outputs of the step, so it may stand
# between o1[0] and the warning.
#

set(_step_order_run
	"${TAU_RUN} --benchmarks false -e 'run 2 steps always (u[t] = { always o2[t]:bv[1] = o1[-5]:bv[1] }:tau && o1[t]:bv[1] = 1).' 2>&1 | cat")

add_raw_repl_test(run_step_diagnostic_order
	"${_step_order_run}"
	"o1\\[0\\] := [^\n]*\n(u\\[0\\] +:= [^\n]*\n)?[^\n]*no update was performed[^\n]*\n\nExecution step: 1"
	FAIL_REGEX "Execution step: 2"
	REQUIRES bv ltlsynt)
