#
# The this stream: the running specification at every step, with the values
# the run has played at its fixed steps put in, whether or not an update
# took effect since they were played.
#

include(add_repl_test)

# this_stream(<name> <payload> <pass> <fail> [REQUIRES ...]): the REPL reads
# <payload>, prints <pass>, and never anything that matches <fail>, an error
# or a crash.
function(this_stream name payload pass fail)
	add_multiline_repl_test(this_stream-${name} "${pass}"
		STDIN "${payload}"
		FAIL_REGEX "${fail}|${TAU_REPL_DEFAULT_FAIL_REGEX}|not executable|Assertion|Segmentation fault|terminate called"
		${ARGN})
endfunction()

# o1[0] is played as 1 at step 0: from step 1 on, this holds no constraint
# on it.
this_stream(played_initial_step_left_out
	"run 3 steps o1[0]:bv[1] = 1 && G(o3[t] = this[t]).\\nq\\n"
	"o3\\[1\\] := always o3\\[t\\]:tau = this\\[t\\]:tau\n.*o3\\[2\\] := always o3\\[t\\]:tau = this\\[t\\]:tau\n"
	"o3\\[[12]\\] := [^\n]*o1\\[")

# The update of step 0 adds o1[1] = 1. this[1] holds that rule with both its
# guards: without [t < 1] its text would ask o1[0] = 1 too. From step 2 on no
# constraint on o1 remains.
this_stream(played_step_of_update_left_out
	"run 4 steps G(u[t] = i1[t]) && G(o3[t] = this[t]).\\no1[0]:bv[1] = 1.\\nF.\\nF.\\nF.\\nq\\nq\\n"
	"o3\\[1\\] := [^\n]*\\(o1\\[t\\]:bv\\[1\\] = 1 \\|\\| \\[t > 1\\] \\|\\| \\[t < 1\\]\\)[^\n]*\n.*o3\\[2\\] := always \\(u\\[t\\]:tau = i1\\[t\\]:tau && o3\\[t\\]:tau = this\\[t\\]:tau\\)\n.*o3\\[3\\] := always \\(u\\[t\\]:tau = i1\\[t\\]:tau && o3\\[t\\]:tau = this\\[t\\]:tau\\)\n"
	"o3\\[[23]\\] := [^\n]*o1\\[")

# A part with several alternatives after a revision, beside the this stream.
# The step probes its alternatives once for what this carries and picks one
# to follow; a part that does not read this keeps the first probe's pick, one
# that reads it is probed again, with this in memory. Either way the run
# behaves as without the stream: the update is written at step 1, takes
# effect at step 2, and from step 6 on only it holds ([t > 3]), so o1 is 1
# at step 6 and, with [t >= 7] freeing o1 from i2, at steps 7 and 8. The TIMEOUT
# only guards against a hang: the cost of a probe is no measure a test can
# bound.
add_multiline_repl_test(this_stream-revised_alternatives_beside_this
	"Updated specification.*o1\\[5\\] := 0.*o1\\[6\\] := 1.*o1\\[7\\] := 1.*o1\\[8\\] := 1"
	STDIN "run 9 steps always (u[t] = i1[t] && ([t < 7] -> o1[t]:sbf = i2[t]:sbf)) && always (o3[t]:tau = this[t]:tau).\\nF.\\n1\\nalways ([t > 3] -> o1[t]:sbf = 1).\\n1\\nF.\\n1\\nF.\\n1\\nF.\\n1\\nF.\\n0\\nF.\\n0\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|non-equation term|Execution step: 7.*No solution found|not executable|Assertion|Segmentation fault|terminate called"
	TIMEOUT 300)
# The same with this read by the part that has the alternatives: the part is
# probed again after this is written, and must still be followed as before.
add_multiline_repl_test(this_stream-revised_alternatives_read_this
	"Updated specification.*o1\\[5\\] := 0.*o1\\[6\\] := 1.*o1\\[7\\] := 1.*o1\\[8\\] := 1"
	STDIN "run 9 steps always (u[t] = i1[t] && o3[t]:tau = this[t]:tau && ([t < 7] -> o1[t]:sbf = i2[t]:sbf)).\\nF.\\n1\\nalways ([t > 3] -> o1[t]:sbf = 1).\\n1\\nF.\\n1\\nF.\\n1\\nF.\\n1\\nF.\\n0\\nF.\\n0\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|non-equation term|Execution step: 7.*No solution found|not executable|Assertion|Segmentation fault|terminate called"
	TIMEOUT 300)

# A decision reads this as an input stream of type tau and u as an output one,
# like any other stream; it does not play the revisions of a run (README,
# Known LTL limitations). No output makes every input 0, so the constant is 0.
add_repl_test(this_stream-read_as_an_input_by_the_zero_test
	"valid {always (this[t]:tau = 0)}:tau = 0"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|%1: F[\r\n]"
	REQUIRES ltlsynt)
# Control: 0 can be written to u, so the constant is not 0.
add_repl_test(this_stream-u_read_as_an_output_by_the_zero_test
	"valid {always (u[t]:tau = 0)}:tau = 0"
	"%1: F[\r\n]" NO_TRACE
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|%1: T[\r\n]"
	REQUIRES ltlsynt)

# this is the specification as it was written: the constant stands in it by its
# name, though the run has chosen <:c> := 0 before its first step.
this_stream(chosen_constant_by_its_name
	"run 2 steps G(o1[t]:sbf = <:c>) && G(o3[t] = this[t]).\\nq\\n"
	"o3\\[0\\] := [^\n]*o1\\[t\\]:sbf = <:c>[^\n]*\n.*o3\\[1\\] := [^\n]*o1\\[t\\]:sbf = <:c>[^\n]*\n"
	"o3\\[[01]\\] := [^\n]*o1\\[t\\]:sbf = 0")
# Control: the run plays the constant at the same value as before.
this_stream(chosen_constant_played
	"run 2 steps G(o1[t]:sbf = <:c>) && G(o3[t] = this[t]).\\nq\\n"
	"o1\\[0\\] := 0\n.*o1\\[1\\] := 0\n"
	"o1\\[[01]\\] := 1")

# u[t] = this[t] writes the running spec back as its update, its time
# constraints moved onto the run's clock: [t <= 0] of the counter is
# [t <= 2] in the update written at step 1. The always part of the spec
# implies it, so the spec stays as it is and the counter goes on (README,
# Pointwise revision details), on bv as on any other type. The spec must not
# take a shifted copy of the counter at each step, nor restart it.
this_stream(rewritten_spec_leaves_bv_counter
	"run 6 steps G(u[t] = this[t]) && G([t > 0] -> o1[t]:bv[2] = o1[t-1]:bv[2] + {1}).\\nq\\n"
	"o1\\[2\\] := 2\n.*o1\\[3\\] := 3\n"
	"o1\\[2\\] := [^2\n]|o1\\[3\\] := [^3\n]|Updated specification[^\n]*\\[t <= 2\\]"
	TIMEOUT 120 REQUIRES bv)
# Control: an update the spec does not imply still revises it. The spec
# leaves o1 free up to step 3, the update of step 0 asks the counter from
# step 2 on ([t < 2] on the run's clock).
this_stream(unimplied_update_revises_bv_counter
	"run 3 steps G(u[t] = i1[t]) && G([t > 3] -> o1[t]:bv[2] = o1[t-1]:bv[2] + {1}).\\nG([t > 0] -> o1[t]:bv[2] = o1[t-1]:bv[2] + {1}).\\nF.\\nF.\\nq\\nq\\n"
	"Updated specification[^\n]*\\[t (<= 1|< 2)\\][^\n]*\n.*o1\\[1\\] := 0\n.*o1\\[2\\] := \\{ 1 \\}\n"
	"No solution found"
	TIMEOUT 120 REQUIRES bv)
