# A pointwise revision keeps the sometimes statements still pending. A goal
# the run has met is no obligation of the revised spec; tested together
# with the pending ones, it took them with it, and a goal the update rules
# out took the others with it too. Each goal is now kept on its own.
include(add_repl_test)

# o2[1] = 1 meets F(o2 = 1); the update keeps o2 at 0 and o3 equal to o1,
# which the goal still pending allows only by o3[2] = 1. Before, the met
# goal clashed with the update, both goals were dropped and o3[2] := 0
# was played.
add_multiline_repl_test(revision_goals-met_goal_keeps_pending
	"Updated specification[^\n]*\n.*Updated specification[^\n]*\n.*o3\\[2\\] *:= 1\n"
	STDIN "run 4 steps G(u[t]=i1[t]).\\no2[0]:sbf=1 && F(o2[t]:sbf=1) && F([t<=2] && o2[t]:sbf=0 && o3[t]:sbf=1).\\nG(o2[t]:sbf=0 && o3[t]:sbf=o1[t]:sbf).\\nF.\\nF.\\nq\\nq\\n"
	ENV TAU_OUTPUT_PREFER=o3=0
	FAIL_REGEX "o3\\[2\\] *:= 0|Error|Assertion|Aborted|no update was performed")

# Two goals pending over the same outputs, the update rules out the first:
# the second is kept, and met by its deadline. Before, both were dropped,
# and o3 was no longer played 1.
add_multiline_repl_test(revision_goals-ruled_out_goal_keeps_other
	"Updated specification[^\n]*\n.*Updated specification[^\n]*\n.*o3\\[[23]\\] *:= 1\n"
	STDIN "run 5 steps G(u[t]=i1[t]).\\nF([t>=2] && [t<=3] && o2[t]:sbf=1 && o3[t]:sbf=1) && F([t>=2] && [t<=3] && o2[t]:sbf=0 && o3[t]:sbf=1).\\nG(o2[t]:sbf=0).\\nF.\\nF.\\nF.\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o2=0,o3=0"
	FAIL_REGEX "Error|Assertion|Aborted|no update was performed")

# The same without deadlines: the update G(o2 = 0) rules out the first goal,
# and the second, still pending, is kept and met. Before, it was dropped
# with the first and never met.
add_multiline_repl_test(revision_goals-ruled_out_goal_keeps_other_no_deadline
	"Updated specification[^\n]*\n.*Updated specification[^\n]*\n.*o3\\[[234]\\] *:= 1\n"
	STDIN "run 5 steps G(u[t]=i1[t]).\\nF([t>=2] && o2[t]:sbf=1 && o3[t]:sbf=1) && F([t>=2] && o2[t]:sbf=0 && o3[t]:sbf=1).\\nG(o2[t]:sbf=0).\\nF.\\nF.\\nF.\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o2=0,o3=0"
	FAIL_REGEX "Error|Assertion|Aborted|no update was performed")

# A goal met at step 1 (o2 = o3 = 1) is no obligation of the revision made
# then: the revised spec drops it, and step 2 plays the preferred 0s.
# Before, the goal was kept and played again, o1[2], o2[2] and o3[2] all 1.
add_multiline_repl_test(revision_goals-met_goal_is_dropped
	"Updated specification[^\n]*\n.*Updated specification \\([0-9]+ chars\\): (always|G) ?\\([^F\n]*\\)\n.*Execution step: 2\n.*o1\\[2\\] *:= 0\n.*o2\\[2\\] *:= 0\n"
	STDIN "run 4 steps G(u[t]=i1[t]).\\nF(o2[t]:sbf=1 && o3[t]:sbf=1).\\nG(o1[t]:sbf=o2[t]:sbf).\\nF.\\nF.\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o1=0,o2=0,o3=0"
	FAIL_REGEX "o[123]\\[2\\] *:= 1|Error|Assertion|Aborted|no update was performed")

# A goal counts from the step its revision starts at: a witness reads no
# step before it. The goal F([t <= 3] && o2[t-1] = 1), added at step 0,
# starts at step 1, where o2[0] = 1 was played before it (the revision
# itself asks o2 = 0 at its first step, o2[1]). Its first possible witness
# is step 2, which reads o2[1] = 0, so it is pending at the revision
# G(o2 = o1) of step 1, and o2[2] must be 1 for step 3 to meet it by the
# deadline. Before, it was credited at step 1 with o2[0], dropped, and
# o2[2] played 0.
add_multiline_repl_test(revision_goals-witness_reads_no_step_before_its_start
	"Updated specification[^\n]*\n.*Updated specification[^\n]*o2\\[t-1\\][^\n]*\n.*Execution step: 2\n.*o1\\[2\\] *:= 1\n.*o2\\[2\\] *:= 1\n"
	STDIN "run 4 steps G(u[t]=i1[t]) && o2[0]:sbf=1.\\no2[0]:sbf=0 && F([t<=3] && o2[t-1]:sbf=1).\\nG(o2[t]:sbf=o1[t]:sbf).\\nF.\\nF.\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o2=0,o3=0"
	FAIL_REGEX "o2\\[2\\] *:= 0|Error|Assertion|Aborted|no update was performed")

# A goal whose witness reads a later fixed step is decided when that step
# is played: F(o2[3] = o3) (written o2[2], the revision of step 0 moves it
# to its start) is met at step 1, o3[1] = 1, once step 3 plays o2[3] = 1.
# The revision of step 3 then drops it, and step 4 plays the preferred 0s.
# Before, the record looked at the current step only, kept the goal, and
# o3[4] played 1.
add_multiline_repl_test(revision_goals-witness_decided_by_a_later_step
	"Execution step: 3\n.*o2\\[3\\] *:= 1\n.*Updated specification \\([0-9]+ chars\\): (always|G) ?\\([^F\n]*\\)\n.*Execution step: 4\n.*o3\\[4\\] *:= 0\n"
	STDIN "run 5 steps G(u[t]=i1[t]).\\no2[2]:sbf=1 && o3[0]:sbf=1 && o3[1]:sbf=0 && o3[2]:sbf=0 && F(o2[2]:sbf=o3[t]:sbf).\\nF.\\nF.\\nG(o3[t]:sbf=o4[t]:sbf).\\nF.\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o2=0,o3=0"
	FAIL_REGEX "o3\\[4\\] *:= 1|Error|Assertion|Aborted|no update was performed")
