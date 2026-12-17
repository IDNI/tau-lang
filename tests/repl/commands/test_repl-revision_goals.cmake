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
