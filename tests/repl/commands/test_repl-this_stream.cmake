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

# The update of step 0 adds o1[1] = 1, which step 1 plays. Steps 2 and 3 take
# no update, and this holds no constraint on o1 there.
this_stream(played_step_of_update_left_out
	"run 4 steps G(u[t] = i1[t]) && G(o3[t] = this[t]).\\no1[0]:bv[1] = 1.\\nF.\\nF.\\nF.\\nq\\nq\\n"
	"o3\\[2\\] := always \\(u\\[t\\]:tau = i1\\[t\\]:tau && o3\\[t\\]:tau = this\\[t\\]:tau\\)\n.*o3\\[3\\] := always \\(u\\[t\\]:tau = i1\\[t\\]:tau && o3\\[t\\]:tau = this\\[t\\]:tau\\)\n"
	"o3\\[[23]\\] := [^\n]*o1\\[")
