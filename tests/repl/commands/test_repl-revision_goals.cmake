#
# The goals of a revision. A `sometimes` statement is an obligation from the
# step its specification or update starts at: a specification's from step 0,
# an update's from the step it takes effect at. A goal the run has met is no
# obligation of a later revision, and a goal an update issues is a new
# obligation even when the running specification holds the same statement
# and the run met it before.
#
# Each case pins the outputs of the steps it is about.
#
include(add_repl_test)

# A request issued again after the first one was answered: the update
# F(o2 = 17) written at step 0 takes effect at step 1, and o2[1] = 17 meets
# it; the same update written at step 1 takes effect at step 2 and asks a
# new o2 = 17 from step 2 on. The revised part is the same formula as the
# running one, and the run kept the plan that had met the first request, so
# o2 stayed 0 from step 2 on with no update after step 1.
add_multiline_repl_test(revision_goals-repeated_request_is_answered
	"o2\\[1\\] := 17\n.*o2\\[[2-5]\\] := 17\n"
	STDIN "run 6 steps (G((i1[t]:bv[1] = 1 -> u[t] = { F(o2[t]:qlt = i2[-1]:qlt) }:tau) && (i1[t]:bv[1] = 0 -> u[t] = 0)) && G(o3[t]:qlt = i2[t]:qlt)).\\n1\\n17\\n1\\n17\\n0\\n42\\n0\\n42\\n0\\n42\\n0\\n42\\nq\\n"
	FAIL_REGEX "Error|Assertion|Aborted|no update was performed")

# The same with a step between the two requests: the first, written at
# step 0, is met at step 1; the second, written at step 2, asks o2 = 17 from
# step 3 on.
add_multiline_repl_test(revision_goals-request_after_a_gap_is_answered
	"o2\\[1\\] := 17\n.*o2\\[[3-6]\\] := 17\n"
	STDIN "run 7 steps (G((i1[t]:bv[1] = 1 -> u[t] = { F(o2[t]:qlt = i2[-1]:qlt) }:tau) && (i1[t]:bv[1] = 0 -> u[t] = 0)) && G(o3[t]:qlt = i2[t]:qlt)).\\n1\\n17\\n0\\n42\\n1\\n17\\n0\\n42\\n0\\n42\\n0\\n42\\n0\\n42\\nq\\n"
	FAIL_REGEX "Error|Assertion|Aborted|no update was performed")

# A request that reads the step before its witness, issued again while the
# first one is still pending: F(o2 = 17 && o2[t-1] = 0) written at step 0
# takes effect at step 1, and its first possible witness is step 2, which
# reads o2[1]; written again at step 1, it takes effect at step 2, and its
# first possible witness is step 3. Both requests are the same formula, so
# the revised part was the running one, and the run kept the plan that meets
# the first request at step 2 (o2[1] = 0, o2[2] = 17), which is no witness
# of the second: o2 stayed 0 from step 3 on.
add_multiline_repl_test(revision_goals-pending_request_reading_an_earlier_step_is_answered
	"(o2\\[2\\] := 0\n.*o2\\[3\\] := 17|o2\\[3\\] := 0\n.*o2\\[4\\] := 17|o2\\[4\\] := 0\n.*o2\\[5\\] := 17)\n"
	STDIN "run 6 steps (G((i1[t]:bv[1] = 1 -> u[t] = { F(o2[t]:qlt = i2[-1]:qlt && o2[t-1]:qlt = {0}:qlt) }:tau) && (i1[t]:bv[1] = 0 -> u[t] = 0)) && G(o3[t]:qlt = i2[t]:qlt)).\\n1\\n17\\n1\\n17\\n0\\n42\\n0\\n42\\n0\\n42\\n0\\n42\\nq\\n"
	FAIL_REGEX "Error|Assertion|Aborted|no update was performed")

# A goal met at step 1 (o2 = o3 = 1) is no obligation of the revision made
# then: the revised specification drops it, and step 2 plays the preferred
# 0s. The run kept the goal and met it again, o1[2], o2[2] and o3[2] all 1.
add_multiline_repl_test(revision_goals-met_goal_is_dropped
	"o1\\[2\\] := 0\no2\\[2\\] := 0\n"
	STDIN "run 4 steps G(u[t]=i1[t]).\\nF(o2[t]:sbf=1 && o3[t]:sbf=1).\\nG(o1[t]:sbf=o2[t]:sbf).\\nF.\\nF.\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o1=0,o2=0,o3=0"
	FAIL_REGEX "o[123]\\[2\\] := 1|Error|Assertion|Aborted|no update was performed")

# o2[1] = 1 meets F(o2 = 1); the update keeps o2 at 0 and o3 equal to o1,
# which the goal still pending, F(o2 = 0 && o3 = 1) by step 3 (its deadline
# [t <= 2] counts from step 1, where its update takes effect), allows only
# by o3 = 1 at step 2 or 3. Tested together with the met goal, which the
# update rules out, the pending goal was dropped with it, and o3 stayed 0.
add_multiline_repl_test(revision_goals-met_goal_keeps_pending
	"(o2\\[2\\] := 0\no3\\[2\\] := 1|o2\\[3\\] := 0\no3\\[3\\] := 1)\n"
	STDIN "run 4 steps G(u[t]=i1[t]).\\no2[0]:sbf=1 && F(o2[t]:sbf=1) && F([t<=2] && o2[t]:sbf=0 && o3[t]:sbf=1).\\nG(o2[t]:sbf=0 && o3[t]:sbf=o1[t]:sbf).\\nF.\\nF.\\nq\\nq\\n"
	ENV TAU_OUTPUT_PREFER=o3=0
	FAIL_REGEX "Error|Assertion|Aborted|no update was performed"
	REQUIRES ltlsynt)

# The same for a run of the data game: o2[0] = 2 meets the goal o2 > 1, so
# the game of the revision made at step 3 has no goal on o2, and o2 stays
# at its preferred 0. The game kept the goal and met it again, o2[4] = 2.
add_multiline_repl_test(revision_goals-met_goal_of_a_game_is_dropped
	"o2\\[0\\] := 2\n.*Updated specification[^\n]*\n.*o2\\[7\\] := 0\n"
	STDIN "set bv-widening on\\nrun 8 steps (always u[t] = i1[t] && o1[t]:bv[2] != o1[t-1]:bv[2]) && (sometimes o2[t]:bv[2] > {1}:bv[2]).\\nF.\\nF.\\nalways o1[t]:bv[2] > {0}:bv[2].\\nF.\\nF.\\nF.\\nF.\\nq\\n"
	ENV TAU_OUTPUT_PREFER=o2=0
	FAIL_REGEX "o2\\[[4-7]\\] := [1-3]|Error|Assertion|Aborted|no update was performed"
	REQUIRES ltlsynt)

# A goal counts from the step its revision starts at: a witness reads no
# step before it. The goal F([t <= 3] && o2[t-1] = 1), added at step 0,
# starts at step 1, where o2[0] = 1 was played before it (the revision
# itself asks o2 = 0 at its first step, o2[1]). Its first possible witness
# is step 2, which reads o2[1] = 0, so it is pending at the revision
# G(o2 = o1) of step 1, and o2[2] must be 1 for step 3 to meet it by the
# deadline.
add_multiline_repl_test(revision_goals-witness_reads_no_step_before_its_start
	"o2\\[2\\] := 1\n"
	STDIN "run 4 steps G(u[t]=i1[t]) && o2[0]:sbf=1.\\no2[0]:sbf=0 && F([t<=3] && o2[t-1]:sbf=1).\\nG(o2[t]:sbf=o1[t]:sbf).\\nF.\\nF.\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o2=0,o3=0"
	FAIL_REGEX "o2\\[2\\] := 0|Error|Assertion|Aborted|no update was performed")

# A goal whose witness reads a later fixed step is decided when that step
# is played: F(o2[3] = o3) (written o2[2], the revision of step 0 moves it to
# its start) is met at step 1, o3[1] = 1, once step 3 plays o2[3] = 1. The
# revision of step 3 then drops it, and step 4 plays the preferred 0s. Kept,
# the goal was met again, o3[4] = 1.
add_multiline_repl_test(revision_goals-witness_decided_by_a_later_step
	"o2\\[3\\] := 1\n.*o3\\[4\\] := 0\n"
	STDIN "run 5 steps G(u[t]=i1[t]).\\no2[2]:sbf=1 && o3[0]:sbf=1 && o3[1]:sbf=0 && o3[2]:sbf=0 && F(o2[2]:sbf=o3[t]:sbf).\\nF.\\nF.\\nG(o3[t]:sbf=o4[t]:sbf).\\nF.\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o2=0,o3=0"
	FAIL_REGEX "o3\\[4\\] := 1|Error|Assertion|Aborted|no update was performed")
