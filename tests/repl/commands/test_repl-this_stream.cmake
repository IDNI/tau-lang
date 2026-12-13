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

# this[t] states the running specification as an update written at step t
# states it: its step 0 is step t+1, so u[t] = this[t] keeps every fixed step
# and time constraint where it is.

# The equality controller: 1 issues o1[0] = 1, which takes effect at step 1;
# 2 reissues this; 3 issues o2[0] = 1, which takes effect at step 3. The
# reissue leaves the o1 constraint on step 1, so o1 and o2 meet nowhere and
# o3[3] is 0. Quoted on the run's clock, the reissue moved it to step 3.
this_stream(reissue_keeps_fixed_steps
	"run 4 steps G((i1[t]:bv[2] = {1}:bv[2] -> u[t] = { o1[0]:bv[1] = 1 }:tau) && (i1[t]:bv[2] = {2}:bv[2] -> u[t] = this[t]) && (i1[t]:bv[2] = 1 -> u[t] = { o2[0]:bv[1] = 1 }:tau) && (i1[t]:bv[2] = 0 -> u[t] = 0) && ((o3[t]:bv[1] = 1) <-> (this[t] & { G(o1[t]:bv[1] & o2[t]:bv[1] = 0) }:tau = 0))).\\n1\\n2\\n3\\n0\\nq\\nq\\n"
	"o3\\[3\\] := 0\n"
	"o3\\[3\\] := 1")

# Reissued at every step, o1[0] = 1 stays a constraint on step 0, which the
# run played: the revised specification holds no constraint on o1.
this_stream(reissue_every_step
	"run 3 steps o1[0]:bv[1] = 1 && G(u[t] = this[t]).\\nq\\n"
	"Updated specification[^\n]*: always u\\[t\\]:tau = this\\[t\\]:tau\n.*Updated specification[^\n]*: always u\\[t\\]:tau = this\\[t\\]:tau\n"
	"Updated specification[^\n]*o1\\[|o1\\[[1-9][0-9]*\\] := 1")
