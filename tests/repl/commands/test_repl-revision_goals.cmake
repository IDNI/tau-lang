# A pointwise revision keeps the sometimes statements still pending. A goal
# the run has met is no obligation of the revised spec; tested together
# with the pending ones, it took them with it, and a goal the update rules
# out took the others with it too. Each goal is now kept on its own.
include(add_repl_test)

# o2[1] = 1 meets F(o2 = 1); the update keeps o2 at 0 and o3 equal to o1,
# which the goal still pending allows only by o3[2] = 1. Its time
# constraint counts from the step its update takes effect at (README,
# "Pointwise revision details"): [t <= 1] written at step 0 is step 2 of
# the run, [t <= 2] in the revised specification. Before, the met goal
# clashed with the update, both goals were dropped and o3[2] := 0 was
# played.
add_multiline_repl_test(revision_goals-met_goal_keeps_pending
	"Updated specification[^\n]*\n.*Updated specification[^\n]*\n.*o3\\[2\\] *:= 1\n"
	STDIN "run 4 steps G(u[t]=i1[t]).\\no2[0]:sbf=1 && F(o2[t]:sbf=1) && F([t<=1] && o2[t]:sbf=0 && o3[t]:sbf=1).\\nG(o2[t]:sbf=0 && o3[t]:sbf=o1[t]:sbf).\\nF.\\nF.\\nq\\nq\\n"
	ENV TAU_OUTPUT_PREFER=o3=0
	FAIL_REGEX "o3\\[2\\] *:= 0|Error|Assertion|Aborted|no update was performed" REQUIRES ltlsynt)

# The same with [t <= 2] written at step 0: the deadline is step 3 of the
# run, which the revised specifications state as [t <= 3], and the goal
# kept pending is met by then.
add_multiline_repl_test(revision_goals-kept_goal_deadline_counts_from_its_update
	"Updated specification[^\n]*\\[t <= 3\\][^\n]*\n.*Updated specification[^\n]*\\[t <= 3\\][^\n]*\n.*o3\\[[23]\\] *:= 1\n"
	STDIN "run 4 steps G(u[t]=i1[t]).\\no2[0]:sbf=1 && F(o2[t]:sbf=1) && F([t<=2] && o2[t]:sbf=0 && o3[t]:sbf=1).\\nG(o2[t]:sbf=0 && o3[t]:sbf=o1[t]:sbf).\\nF.\\nF.\\nq\\nq\\n"
	ENV TAU_OUTPUT_PREFER=o3=0
	FAIL_REGEX "Error|Assertion|Aborted|no update was performed" REQUIRES ltlsynt)

# Two goals pending over the same outputs, the update rules out the first:
# the second is kept, and met by its deadline. Written at step 0, the
# window [2, 3] counts from step 1, where the update takes effect: steps 3
# and 4 of the run. The game of the revision keeping both goals is lost,
# and each goal is then added back while its game is won. Before, both
# were dropped, and o3 was no longer played 1.
add_multiline_repl_test(revision_goals-ruled_out_goal_keeps_other
	"Updated specification[^\n]*\n.*Updated specification[^\n]*\n.*o3\\[[34]\\] *:= 1\n"
	STDIN "run 5 steps G(u[t]=i1[t]).\\nF([t>=2] && [t<=3] && o2[t]:sbf=1 && o3[t]:sbf=1) && F([t>=2] && [t<=3] && o2[t]:sbf=0 && o3[t]:sbf=1).\\nG(o2[t]:sbf=0).\\nF.\\nF.\\nF.\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o2=0,o3=0"
	FAIL_REGEX "Error|Assertion|Aborted|no update was performed" REQUIRES ltlsynt)

# The same without deadlines: the update G(o2 = 0) rules out the first goal,
# and the second, still pending, is kept and met. Before, it was dropped
# with the first and never met.
add_multiline_repl_test(revision_goals-ruled_out_goal_keeps_other_no_deadline
	"Updated specification[^\n]*\n.*Updated specification[^\n]*\n.*o3\\[[234]\\] *:= 1\n"
	STDIN "run 5 steps G(u[t]=i1[t]).\\nF([t>=2] && o2[t]:sbf=1 && o3[t]:sbf=1) && F([t>=2] && o2[t]:sbf=0 && o3[t]:sbf=1).\\nG(o2[t]:sbf=0).\\nF.\\nF.\\nF.\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o2=0,o3=0"
	FAIL_REGEX "Error|Assertion|Aborted|no update was performed" REQUIRES ltlsynt)

# A goal the values already played rule out: o2[1] = 0 is played, and the
# update of step 1 keeps o2 at its last value from step 2 on, so only
# F(o2 = 0 && o3 = 1) can still be met (from step 3, its window counting
# from step 1; the window keeps it from being met at step 1, where o2 is
# 0 too, before the revision). From the revision step alone, each goal is won (o2 may
# start at 1 there), while both together are not. Each goal is now added
# back when the revision keeping it is won from the values played too, so
# F(o2 = 1 && o3 = 1) gives way and the other is kept and met. Before, the
# first goal was kept from the revision step alone, the revision keeping
# it was then lost from o2[1] = 0, and the run fell back to no running
# goal: o3 was no longer played 1. Both orders of the goals are tested.
add_multiline_repl_test(revision_goals-goal_ruled_out_by_played_values
	"Updated specification[^\n]*\n.*Updated specification[^\n]*\n.*o3\\[[34]\\] *:= 1\n"
	STDIN "run 5 steps G(u[t]=i1[t]).\\no2[0]:sbf=0 && F(o2[t]:sbf=1 && o3[t]:sbf=1) && F([t>=2] && o2[t]:sbf=0 && o3[t]:sbf=1).\\nG(o2[t]:sbf=o2[t-1]:sbf).\\nF.\\nF.\\nF.\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o2=0,o3=0"
	FAIL_REGEX "o2\\[[234]\\] *:= 1|Error|Assertion|Aborted|no update was performed" REQUIRES ltlsynt)

add_multiline_repl_test(revision_goals-goal_ruled_out_by_played_values_swapped
	"Updated specification[^\n]*\n.*Updated specification[^\n]*\n.*o3\\[[34]\\] *:= 1\n"
	STDIN "run 5 steps G(u[t]=i1[t]).\\no2[0]:sbf=0 && F([t>=2] && o2[t]:sbf=0 && o3[t]:sbf=1) && F(o2[t]:sbf=1 && o3[t]:sbf=1).\\nG(o2[t]:sbf=o2[t-1]:sbf).\\nF.\\nF.\\nF.\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o2=0,o3=0"
	FAIL_REGEX "o2\\[[234]\\] *:= 1|Error|Assertion|Aborted|no update was performed" REQUIRES ltlsynt)

# The same without a bound on the second goal, which step 1 can meet already and which is
# not asked for again then, and with the first one about o2 alone.
add_multiline_repl_test(revision_goals-goal_ruled_out_by_played_values_without_a_bound
	"Updated specification[^\n]*\n.*o3\\[[1234]\\] *:= 1\n"
	STDIN "run 5 steps G(u[t]=i1[t]).\\no2[0]:sbf=0 && F(o2[t]:sbf=1 && o3[t]:sbf=1) && F(o2[t]:sbf=0 && o3[t]:sbf=1).\\nG(o2[t]:sbf=o2[t-1]:sbf).\\nF.\\nF.\\nF.\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o2=0,o3=0"
	FAIL_REGEX "o2\\[[234]\\] *:= 1|Error|Assertion|Aborted|no update was performed")
add_multiline_repl_test(revision_goals-goal_ruled_out_by_played_values_of_one_output
	"Updated specification[^\n]*\n.*Updated specification[^\n]*\n.*o3\\[[34]\\] *:= 1\n"
	STDIN "run 5 steps G(u[t]=i1[t]).\\no2[0]:bv[1]=0 && F(o2[t]:bv[1]=1) && F([t>=2] && o2[t]:bv[1]=0 && o3[t]:bv[1]=1).\\nG(o2[t]:bv[1]=o2[t-1]:bv[1]).\\nF.\\nF.\\nF.\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o2=0,o3=0"
	FAIL_REGEX "o2\\[[234]\\] *:= 1|Error|Assertion|Aborted|no update was performed" REQUIRES bv)

# A goal met at step 1 (o2 = o3 = 1) is no obligation of the revision made
# then: the revised spec drops it, and step 2 plays the preferred 0s.
# Before, the goal was kept and played again, o1[2], o2[2] and o3[2] all 1.
add_multiline_repl_test(revision_goals-met_goal_is_dropped
	"Updated specification[^\n]*\n.*Updated specification \\([0-9]+ chars\\): (always|G) ?\\([^F\n]*\\)\n.*Execution step: 2\n.*o1\\[2\\] *:= 0\n.*o2\\[2\\] *:= 0\n"
	STDIN "run 4 steps G(u[t]=i1[t]).\\nF(o2[t]:sbf=1 && o3[t]:sbf=1).\\nG(o1[t]:sbf=o2[t]:sbf).\\nF.\\nF.\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o1=0,o2=0,o3=0"
	FAIL_REGEX "o[123]\\[2\\] *:= 1|Error|Assertion|Aborted|no update was performed")

# A goal of an update reads the steps played before it, as the other statements of the
# update do. The goal F([t <= 3] && o2[t-1] = 1), added at step 0, starts at step 1 and is
# met there by o2[0] = 1. The revision of step 1 does not ask for it again, so o2 plays the
# preferred 0.
add_multiline_repl_test(revision_goals-witness_reads_the_step_before_its_start
	"Updated specification[^\n]*\n.*Updated specification[^:]*: (always|G) ?\\([^F\n]*\\)\n.*Execution step: 2\n.*o1\\[2\\] *:= 0\n.*o2\\[2\\] *:= 0\n"
	STDIN "run 4 steps G(u[t]=i1[t]) && o2[0]:sbf=1.\\no2[0]:sbf=0 && F([t<=3] && o2[t-1]:sbf=1).\\nG(o2[t]:sbf=o1[t]:sbf).\\nF.\\nF.\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o2=0,o3=0"
	FAIL_REGEX "o2\\[2\\] *:= 1|Error|Assertion|Aborted|no update was performed")

# A request that reads the step before its witness, issued again while the
# first one is still pending: F(o2 = 17 && o2[t-1] = 0) written at step 0
# takes effect at step 1, and its first possible witness is step 2, which
# reads o2[1]; written again at step 1, it takes effect at step 2, and its
# first possible witness is step 3. Both requests are the same formula, so
# the revision of step 1 leaves the part as it was; the part is rebuilt
# from step 2 all the same, and a witness from step 3 on answers both.
# Before, the run kept the plan that meets the first request at step 2
# (o2[1] = 0, o2[2] = 17), which is no witness of the second, and o2 stayed
# 0 from step 3 on. The run has o2 from step 0, so o2[t-1] exists where the
# first update starts.
add_multiline_repl_test(revision_goals-pending_request_reading_an_earlier_step_is_answered
	"(o2\\[2\\] *:= 0\n.*o2\\[3\\] *:= 17|o2\\[3\\] *:= 0\n.*o2\\[4\\] *:= 17|o2\\[4\\] *:= 0\n.*o2\\[5\\] *:= 17)\n"
	STDIN "run 6 steps (G((i1[t]:bv[1] = 1 -> u[t] = { F(o2[t]:qlt = i2[-1]:qlt && o2[t-1]:qlt = {0}:qlt) }:tau) && (i1[t]:bv[1] = 0 -> u[t] = 0)) && G(o3[t]:qlt = i2[t]:qlt) && o2[0]:qlt = {0}:qlt).\\n1\\n17\\n1\\n17\\n0\\n42\\n0\\n42\\n0\\n42\\n0\\n42\\nq\\n"
	FAIL_REGEX "o2\\[3\\] *:= 0\n.*o2\\[4\\] *:= 0\n.*o2\\[5\\] *:= 0|Error|Assertion|Aborted|no update was performed")

# The same request without the earlier step: F(o2 = 17) is the same
# obligation issued at step 0 or at step 1, so the part the revision of
# step 1 leaves as it was keeps playing, and o2[2] = 17 (o2 is 0 up to step
# 1) answers both.
add_multiline_repl_test(revision_goals-pending_request_reading_its_step_keeps_the_part
	"o2\\[1\\] *:= 0\n.*Updated specification[^\n]*\n.*o2\\[2\\] *:= 17\n"
	STDIN "run 6 steps (G((i1[t]:bv[1] = 1 -> u[t] = { F(o2[t]:qlt = i2[-1]:qlt) }:tau) && (i1[t]:bv[1] = 0 -> u[t] = 0)) && G(o3[t]:qlt = i2[t]:qlt) && G([t <= 1] -> o2[t]:qlt = {0}:qlt)).\\n1\\n17\\n1\\n17\\n0\\n42\\n0\\n42\\n0\\n42\\n0\\n42\\nq\\n"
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

# A pending goal that reads a played step keeps its witnesses from the
# revision step on: a run of the data game is revised from the values
# already played. F([t <= 3] && o2 = 1 && o3[t-2] = 1) is pending at step 1,
# where G(o2 = o1) is written; it takes effect at step 2, and o2 = o1 = 1 at
# step 2 or 3 meets the goal, o3[0] and o3[1] being 1. Before, the game
# with the warm-up of the lookbacks, which asks no clause at steps 2 and 3,
# was lost, the goal was given up, and o2 stayed 0.
add_multiline_repl_test(revision_goals-pending_goal_reads_played_steps
	"Updated specification[^\n]*o3\\[t-2\\][^\n]*\n.*o2\\[[23]\\] *:= 1\n"
	STDIN "run 6 steps G(u[t]=i1[t]) && G(o3[t]:sbf = 1) && F([t > 1] && [t <= 3] && o2[t]:sbf = 1 && o3[t-2]:sbf = 1) .\\nF\\nG(o2[t]:sbf = o1[t]:sbf)\\nF\\nF\\nF\\nF\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o1=0,o2=0,o3=0"
	FAIL_REGEX "unrealizable from the revision step|Error|Assertion|Aborted|no update was performed"
	REQUIRES ltlsynt)

# A game from the values already played counts a witness that reads a step before the
# goal's start. F([t >= 1] && [t <= 2] && o2 = 1 && o3[t-2] = 1), written at step 0, starts
# at step 1 (without [t >= 1] it would read o3[-1] there and be refused);
# G([t >= 1] -> o2 = 0), written at step 1, takes effect at step 2 and asks o2 = 0 from
# step 3 on. The only witness left is step 2, which reads o3[0] = 1, so o2[2] is 1.
add_multiline_repl_test(revision_goals-played_values_give_a_witness_before_its_start
	"Execution step: 2\n[^\n]*\n.*o2\\[2\\] *:= 1\n.*o2\\[3\\] *:= 0\n"
	STDIN "run 5 steps G(u[t]=i1[t]) && G(o3[t]:sbf = 1) && F([t > 1] && [t <= 3] && o4[t]:sbf = 1 && o3[t-2]:sbf = 1) .\\nF([t >= 1] && [t <= 2] && o2[t]:sbf = 1 && o3[t-2]:sbf = 1)\\nG([t >= 1] -> o2[t]:sbf = 0)\\nF\\nF\\nF\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o1=0,o2=0,o3=0,o4=0"
	FAIL_REGEX "o2\\[2\\] *:= 0|Error|Assertion|Aborted|no update was performed"
	REQUIRES ltlsynt)

# A choice between goals, `(F o2 = 1) || (F o3 = 1)`, is one statement of the
# running specification: an update of o4 changes the rule of o4, and the rules
# of o1 and u and the choice stay. Before, the running specification was
# revised path by path of the choice, no path held with the update, and the
# update took the place of every rule: o1 was no longer played 1, and u took
# no update any more.
add_multiline_repl_test(revision_goals-a_choice_of_goals_keeps_the_other_rules
	"o4\\[1\\] *:= 1\n.*o1\\[2\\] *:= 1\n.*o4\\[2\\] *:= 0\n.*o1\\[3\\] *:= 1\n"
	STDIN "run 4 steps G(u[t] = i1[t] && o1[t]:bv[1] = 1 && o4[t]:bv[1] = 0) && ((F o2[t]:bv[1] = 1) || (F o3[t]:bv[1] = 1))\\nG(o4[t]:bv[1] = 1)\\nG(o4[t]:bv[1] = 0)\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "o1\\[[0-9]\\] *:= 0|Error|Assertion|Aborted|no update was performed" REQUIRES bv)

# The same with a choice that shares an output with the update: the update keeps
# o2 at 1 and gives o5 another value, so the rules of o2 and o5 give way to it,
# and the choice, still unmet, is met by o3.
add_multiline_repl_test(revision_goals-a_choice_of_goals_is_kept_with_the_update
	"o3\\[[123]\\] *:= 1\n"
	STDIN "run 4 steps G(u[t] = i1[t] && o1[t]:bv[1] = 1 && o2[t]:bv[1] = o5[t]:bv[1] && o5[t]:bv[1] = 1 && o3[0]:bv[1] = 0) && ((F ([t > 0] && o2[t]:bv[1] = 0)) || (F ([t > 0] && o3[t]:bv[1] = 1)))\\nG(o2[t]:bv[1] = 1 && o5[t]:bv[1] = 0)\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "o1\\[[0-9]\\] *:= 0|Error|Assertion|Aborted|no update was performed" REQUIRES bv)

# After an update the run can play one of two alternatives at each step: here the
# rule o1 = i1 together with the update, or the update alone where the input is 1
# at the step it names. The next update, of another output, is decided by the data
# game: the alternatives are no choice of the game, which would play the second from
# then on, and o1 would be 0 at every step. o9 has i2 asked for at every step.
foreach(_case "bv|:bv[1]" "sbf|:sbf")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _t)
	add_multiline_repl_test(revision_goals-alternatives_are_no_choice_${_name}
		"o1\\[1\\] *:= [0F]\n.*o1\\[2\\] *:= [1T]\n.*o1\\[3\\] *:= [1T]\n.*o1\\[4\\] *:= [1T]\n"
		STDIN "run 5 steps G(u[t] = i1[t]) && G(o1[t]${_t} = i2[t]${_t}) && G(o9[t]${_t} = i2[t]${_t})\\nG([t = 0] -> o1[t]${_t} = 0)\\n1\\nG([t = 0] -> o2[t]${_t} = 1)\\n1\\nF\\n1\\nF\\n1\\nF\\n1\\nq\\nq\\n"
		FAIL_REGEX "Error|Assertion|Aborted|no update was performed" REQUIRES bv)
endforeach()
add_multiline_repl_test(revision_goals-alternatives_are_no_choice_a_step_later
	"o1\\[1\\] *:= 0\n.*o1\\[2\\] *:= 1\n.*o1\\[3\\] *:= 1\n.*o1\\[4\\] *:= 1\n"
	STDIN "run 5 steps G(u[t] = i1[t]) && G(o1[t]:bv[1] = i2[t]:bv[1]) && G(o9[t]:bv[1] = i2[t]:bv[1])\\nG([t = 0] -> o1[t]:bv[1] = 0)\\n1\\nF\\n1\\nG([t = 0] -> o2[t]:bv[1] = 1)\\n1\\nF\\n1\\nF\\n1\\nq\\nq\\n"
	FAIL_REGEX "Error|Assertion|Aborted|no update was performed" REQUIRES bv)
# The sides of a union have no order, so a test with one is a pair: as it is written,
# and with the sides of each union in its text exchanged.
function(_union_in_both_orders name expected)
	cmake_parse_arguments(PARSE_ARGV 2 _pair ""
		"STDIN;FAIL_REGEX;TIMEOUT;REQUIRES" "")
	set(_timeout "")
	if(_pair_TIMEOUT)
		set(_timeout TIMEOUT ${_pair_TIMEOUT})
	endif()
	string(REGEX REPLACE "({[^{}|]*}:tau) [|] ({[^{}|]*}:tau)" "\\2 | \\1"
		_exchanged "${_pair_STDIN}")
	add_multiline_repl_test(${name} "${expected}" STDIN "${_pair_STDIN}"
		FAIL_REGEX "${_pair_FAIL_REGEX}" ${_timeout}
		REQUIRES ${_pair_REQUIRES})
	if(NOT _exchanged STREQUAL _pair_STDIN)
		add_multiline_repl_test(${name}_sides_exchanged "${expected}"
			STDIN "${_exchanged}"
			FAIL_REGEX "${_pair_FAIL_REGEX}" ${_timeout}
			REQUIRES ${_pair_REQUIRES})
	endif()
endfunction()
# A union leaves a disjunction too, by the user's own will. An update that
# contradicts one operand revises it alone: o2 = 1 and u = i1 stay, so the update
# after it is read.
_union_in_both_orders(revision_goals-an_update_after_a_union_is_read
	"o3\\[2\\] *:= 0\n.*o3\\[3\\] *:= 0\n.*o5\\[3\\] *:= 1\n"
	STDIN "run 4 steps G(u[t] = i1[t]) && G(o2[t]:bv[1] = 1)\\n{ always o3[t]:bv[1] = 1 }:tau | { always o4[t]:bv[1] = 1 }:tau\\nalways o3[t]:bv[1] = 0\\nalways o5[t]:bv[1] = 1\\nF\\nq\\nq\\n"
	FAIL_REGEX "o2\\[[123]\\] *:= 0|w_ps[^\\n]*:=|Error|Assertion|Aborted|no update was performed" REQUIRES bv)
# The first update names no step, so the alternatives stay whatever else is
# written: o1 gives way to it where i2 is 1 only.
add_multiline_repl_test(revision_goals-alternatives_of_an_input_are_no_choice
	"o1\\[1\\] *:= 0\n.*o1\\[2\\] *:= 1\n.*o1\\[3\\] *:= 1\n.*o1\\[4\\] *:= 1\n"
	STDIN "run 5 steps G(u[t] = i1[t]) && G(o1[t]:bv[1] = 1) && G(o3[t]:bv[1] = i2[t]:bv[1])\\nG(i2[t]:bv[1] = 1 -> o1[t]:bv[1] = 0)\\n0\\nG([t = 0] -> o2[t]:bv[1] = 1)\\n1\\nF\\n0\\nF\\n0\\nF\\n0\\nq\\nq\\n"
	FAIL_REGEX "Error|Assertion|Aborted|no update was performed" REQUIRES bv)

# The first update looks back, so the rule of o2 keeps its alternatives. The second,
# a complement about o2, never speaks of o1 and u: their rules stay.
add_multiline_repl_test(revision_goals-an_update_after_alternatives_that_look_back
	"o1\\[2\\] *:= 1\n.*o1\\[3\\] *:= 1\n.*o5\\[3\\] *:= 1\n"
	STDIN "run 4 steps G(u[t] = i1[t]) && G(o1[t]:bv[1] = i2[t]:bv[1]) && G(o2[t]:bv[1] = i2[t]:bv[1])\\nG([t > 0] -> o2[t]:bv[1] = o2[t-1]:bv[1])\\n1\\n{ G(o2[t]:bv[1] = i2[t]:bv[1]') }:tau'\\n1\\nG(o5[t]:bv[1] = 1)\\n1\\nF\\n1\\nq\\nq\\n"
	FAIL_REGEX "o1\\[[0-9]\\] *:= 0|Error|Assertion|Aborted|no update was performed" REQUIRES bv)
# The same first update, then a plain one of another output.
add_multiline_repl_test(revision_goals-a_plain_update_after_alternatives_that_look_back
	"o3\\[2\\] *:= 1\n.*o1\\[3\\] *:= 1\n.*o2\\[3\\] *:= 1\n.*o3\\[3\\] *:= 1\n"
	STDIN "run 4 steps G(u[t] = i1[t]) && G(o1[t]:bv[1] = i2[t]:bv[1]) && G(o2[t]:bv[1] = i2[t]:bv[1])\\nG([t > 0] -> (i2[t]:bv[1] = 1 || o2[t]:bv[1] = o2[t-1]:bv[1]))\\n1\\nG(o3[t]:bv[1] = 1)\\n1\\nF\\n1\\nF\\n1\\nq\\nq\\n"
	FAIL_REGEX "o[12]\\[[0-9]\\] *:= 0|Error|Assertion|Aborted|no update was performed" REQUIRES bv)

# A program that keeps o2 at 1 is outside {G o2 = i2'}: it breaks it where i2 is 1. So
# the update by the complement holds together with the rule of o2, which stays, though
# not with each half of the complement alone.
add_multiline_repl_test(revision_goals-a_complement_that_fits_the_rule_keeps_it
	"o2\\[1\\] *:= 1\n.*o2\\[2\\] *:= 1\n"
	STDIN "run 3 steps G(u[t] = i1[t]) && G(o1[t]:bv[1] = i2[t]:bv[1]) && G([t > 0] -> o2[t]:bv[1] = o2[t-1]:bv[1]) && o2[0]:bv[1] = 1\\n{ G(o2[t]:bv[1] = i2[t]:bv[1]') }:tau'\\n1\\nF\\n1\\nF\\n1\\nq\\nq\\n"
	FAIL_REGEX "o[12]\\[[0-9]\\] *:= 0|Error|Assertion|Aborted|no update was performed" REQUIRES bv)

# One side of the union is the rule that runs, so nothing gives way, in either order
# of the sides; the other side would make it give way at the step it names.
foreach(_type bv[1] sbf)
	string(REPLACE "[1]" "" _name "${_type}")
	set(_same "{ G(o2[t]:${_type} = 0) }:tau")
	set(_other "{ G([t = 1] -> o2[t]:${_type} = 1) }:tau")
	foreach(_order same_first other_first)
		if(_order STREQUAL "same_first")
			set(_union "${_same} | ${_other}")
		else()
			set(_union "${_other} | ${_same}")
		endif()
		add_multiline_repl_test(revision_goals-a_union_with_the_running_rule_${_name}_${_order}
			"o2\\[1\\] *:= [0F]\n.*o2\\[2\\] *:= [0F]\n.*o2\\[3\\] *:= [0F]\n"
			STDIN "run 4 steps G(u[t] = i1[t]) && G(o2[t]:${_type} = 0)\\n${_union}\\nF\\nF\\nF\\nq\\nq\\n"
			FAIL_REGEX "o2\\[[0-9]\\] *:= [1T]|Error|Assertion|Aborted|no update was performed" REQUIRES bv)
	endforeach()
endforeach()

# A complement update first, `{ G o1 = i2' }'`, met at step 1, where o1 = i2 = 1. The
# second update names one step, and the rule o1[t] = i2[t-1] reads a step already
# played there: it is read at its value. Every input is 1, so o1 is 1 from step 1 on.
function(_a_named_step_after name rule first second expected)
	_union_in_both_orders(revision_goals-a_named_step_after_${name}
		"${expected}"
		STDIN "run 4 steps G(u[t] = i1[t]) && ${rule}\\n${first}\\n1\\n${second}\\n1\\nF\\n1\\nF\\n1\\nq\\nq\\n"
		FAIL_REGEX "o1\\[[123]\\] *:= 0|could not be decided|Error|Assertion|Aborted|no update was performed" REQUIRES bv)
endfunction()
set(_copy_before "G([t > 0] -> o1[t]:bv[1] = i2[t-1]:bv[1])")
set(_not_the_input "{ G(o1[t]:bv[1] = i2[t]:bv[1]') }:tau'")
set(_o1_stays_1 "o1\\[1\\] *:= 1\n.*o1\\[2\\] *:= 1\n.*o1\\[3\\] *:= 1\n")
_a_named_step_after(a_complement "${_copy_before}" "${_not_the_input}"
	"o1[0]:bv[1] = 1" "${_o1_stays_1}")
_a_named_step_after(a_complement_by_a_constraint "${_copy_before}"
	"${_not_the_input}" "G([t = 0] -> o1[t]:bv[1] = 1)" "${_o1_stays_1}")
_a_named_step_after(a_complement_of_another_output "${_copy_before}"
	"${_not_the_input}" "o2[0]:bv[1] = 1"
	"o1\\[2\\] *:= 1\n.*o2\\[2\\] *:= 1\n.*o1\\[3\\] *:= 1\n")
_a_named_step_after(a_complement_without_a_look_back
	"G(o1[t]:bv[1] = i2[t]:bv[1]) && G(o9[t]:bv[1] = i2[t]:bv[1])"
	"${_not_the_input}" "o1[0]:bv[1] = 1"
	"${_o1_stays_1}")
# A union in its place, of two sides about another output.
_a_named_step_after(a_union "${_copy_before}"
	"{ G(o3[t]:bv[1] = 1) }:tau | { G(o3[t]:bv[1] = 0) }:tau"
	"o1[0]:bv[1] = 1" "${_o1_stays_1}")
# Without the look back the step the update names needs no input, so i2 is not read
# there, and a later update must not ask for it. Every line is 1, the value of i2 and
# the update that changes nothing, whichever input a step asks for.
add_multiline_repl_test(revision_goals-an_update_after_a_named_step
	"o1\\[3\\] *:= 1\n.*o1\\[4\\] *:= 1\n.*o1\\[5\\] *:= 1\n"
	STDIN "run 6 steps G(u[t] = i1[t]) && G(o1[t]:bv[1] = i2[t]:bv[1])\\n${_not_the_input}\\n1\\no1[0]:bv[1] = 1\\n1\\n1\\n1\\n1\\n1\\n1\\n1\\n1\\n1\\nq\\nq\\n"
	FAIL_REGEX "o1\\[[1-5]\\] *:= 0|could not be decided|Error|Assertion|Aborted|no update was performed" REQUIRES bv)

# A rule that looks back keeps its alternatives through an update of another output
# with a clock: o1 is the input of the step before, and i2 is 1 at every step. The
# first update speaks of steps with i2 = 0 only. o9 reads i2 at every step. Every line
# after the updates is 1, the value of i2 and the update that changes nothing.
set(_ones "1\\n1\\n1\\n1\\n1\\n1\\n1\\n1\\n1\\n1\\n1\\n1\\nq\\nq\\n")
function(_alternatives_that_look_back name steps rule first second expected fail)
	set(i2_type "bv[1]")
	if(rule MATCHES "sbf")
		set(i2_type sbf)
	endif()
	add_multiline_repl_test(revision_goals-alternatives_that_look_back_${name}
		"${expected}"
		STDIN "run ${steps} steps G(u[t] = i1[t]) && ${rule} && G(o9[t]:${i2_type} = i2[t]:${i2_type})\\n${first}\\n1\\n${second}\\n1\\n${_ones}"
		FAIL_REGEX "${fail}|could not be decided|Error|Assertion|Aborted|no update was performed" REQUIRES bv)
endfunction()
foreach(_type bv[1] sbf)
	string(REPLACE "[1]" "" _name "${_type}")
	foreach(_clock "0|[t = 0]" "2|[t = 2]" "after_1|[t > 1]")
		string(REPLACE "|" ";" _clock "${_clock}")
		list(GET _clock 0 _at)
		list(GET _clock 1 _when)
		_alternatives_that_look_back(clock_${_at}_${_name} 5
			"G([t > 0] -> o1[t]:${_type} = i2[t-1]:${_type})"
			"G(i2[t]:${_type} = 0 -> o1[t]:${_type} = 0)"
			"G(${_when} -> o3[t]:${_type} = 1)"
			"o1\\[2\\] *:= [1T]\n.*o1\\[3\\] *:= [1T]\n.*o1\\[4\\] *:= [1T]\n"
			"o1\\[[1-4]\\] *:= [0F]\n")
	endforeach()
endforeach()
# One step of the rule set by the first update, then a clock from a step on.
_alternatives_that_look_back(one_step 6
	"G([t > 0] -> o1[t]:bv[1] = i2[t-1]:bv[1])" "o1[1]:bv[1] = 1"
	"G([t > 1] -> o2[t]:bv[1] = 1)"
	"o1\\[3\\] *:= 1\n.*o1\\[4\\] *:= 1\n.*o1\\[5\\] *:= 1\n"
	"o1\\[[1-5]\\] *:= 0\n")
# The same output revised twice: at step 2 the second update asks nothing, and o2 =
# i2 of the first one still holds.
_alternatives_that_look_back(revised_twice 4
	"G([t > 0] -> o2[t]:bv[1] = o2[t-1]:bv[1]') && o2[0]:bv[1] = 0"
	"G(o2[t]:bv[1] = i2[t]:bv[1])" "G([t > 0] -> o2[t]:bv[1] = i2[t]:bv[1])"
	"o2\\[1\\] *:= 1\n.*o2\\[2\\] *:= 1\n.*o2\\[3\\] *:= 1\n"
	"o2\\[[1-3]\\] *:= 0\n")
# The same with a second update about one step, and with the value 1 in it.
_alternatives_that_look_back(revised_twice_at_a_step 5
	"G([t > 0] -> o2[t]:bv[1] = o2[t-1]:bv[1]') && o2[0]:bv[1] = 0"
	"G(o2[t]:bv[1] = i2[t]:bv[1])" "G([t = 1] -> o2[t]:bv[1] = i2[t]:bv[1])"
	"o2\\[1\\] *:= 1\n.*o2\\[2\\] *:= 1\n.*o2\\[3\\] *:= 1\n.*o2\\[4\\] *:= 1\n"
	"o2\\[[1-4]\\] *:= 0\n")
_alternatives_that_look_back(revised_twice_by_a_value 5
	"G([t > 0] -> o2[t]:bv[1] = o2[t-1]:bv[1]') && o2[0]:bv[1] = 0"
	"G(o2[t]:bv[1] = i2[t]:bv[1])" "G([t > 0] -> o2[t]:bv[1] = 1)"
	"o2\\[1\\] *:= 1\n.*o2\\[2\\] *:= 1\n.*o2\\[3\\] *:= 1\n.*o2\\[4\\] *:= 1\n"
	"o2\\[[1-4]\\] *:= 0\n")
# An output that alternates, then a complement about another output.
_alternatives_that_look_back(then_a_complement 5
	"G([t > 0] -> o1[t]:bv[1] = o1[t-1]:bv[1]') && o1[0]:bv[1] = 0"
	"G(i2[t]:bv[1] = 0 -> o1[t]:bv[1] = 1)" "{ G(o3[t]:bv[1] = 1) }:tau'"
	"o1\\[1\\] *:= 1\n.*o1\\[2\\] *:= 0\n.*o1\\[3\\] *:= 1\n.*o1\\[4\\] *:= 0\n"
	"o1\\[[13]\\] *:= 0\n")
# A counter over three bits: 0, 1, 2, ..., and the first update speaks of steps with
# i2 = 0 only.
_alternatives_that_look_back(a_counter 6
	"G([t > 0] -> o1[t]:bv[3] = o1[t-1]:bv[3] + {1}:bv[3]) && o1[0]:bv[3] = 0"
	"G(i2[t]:bv[1] = 0 -> o1[t]:bv[3] = 0)" "G([t = 0] -> o3[t]:bv[1] = 1)"
	"o1\\[2\\] *:= 2\n.*o1\\[3\\] *:= 3\n.*o1\\[4\\] *:= 4\n.*o1\\[5\\] *:= 5\n"
	"o1\\[[1-5]\\] *:= 0\n")

# The first update names step 2 for o2, and the second overrules it there, as i3 is 0.
# From step 3 on neither asks anything, so the rule holds again. o8 and o9 read both
# inputs at every step.
foreach(_case "beside_a_rule|G(i2[t]:bv[1] != 0 -> o1[t]:bv[1] = 0) && G(o2[t]:bv[1] = o1[t]:bv[1]')"
	"alone|G(o2[t]:bv[1] = 1)")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _rule)
	foreach(_first "step|o2[1]:bv[1] = 0" "clock|G([t = 1] -> o2[t]:bv[1] = 0)")
		string(REPLACE "|" ";" _first "${_first}")
		list(GET _first 0 _form)
		list(GET _first 1 _update)
		add_multiline_repl_test(revision_goals-an_overruled_${_form}_is_over_${_name}
			"o2\\[2\\] *:= 1\n.*o2\\[3\\] *:= 1\n.*o2\\[4\\] *:= 1\n"
			STDIN "run 5 steps G(u[t] = i1[t]) && ${_rule} && G(o9[t]:bv[1] = i2[t]:bv[1]) && G(o8[t]:bv[1] = i3[t]:bv[1])\\n${_update}\\n1\\n1\\nG(i3[t]:bv[1] = 0 -> o2[t]:bv[1] = i3[t]:bv[1]')\\n1\\n1\\nF\\n1\\n0\\nF\\n1\\n1\\nF\\n1\\n1\\nq\\nq\\n"
			FAIL_REGEX "o2\\[[1-4]\\] *:= 0|could not be decided|Error|Assertion|Aborted|no update was performed" REQUIRES bv)
	endforeach()
endforeach()

# After a complement or a union, which the data game plays, an update names step 2,
# where the value played before makes the rule ask the same: the rule stays, also at
# step 3. o9 reads i2 at every step, and i2 is 1.
foreach(_case "a_complement|{ G(o1[t]:bv[1] = i2[t]:bv[1]') }:tau'"
	"a_union|{ G(o3[t]:bv[1] = 1) }:tau @OR@ { G(o3[t]:bv[1] = 0) }:tau")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _first)
	string(REPLACE "@OR@" "|" _first "${_first}")
	_union_in_both_orders(revision_goals-the_rule_outlives_a_named_step_after_${_name}
		"o1\\[2\\] *:= 1\n.*o1\\[3\\] *:= 1\n.*o1\\[4\\] *:= 1\n"
		STDIN "run 5 steps G(u[t] = i1[t]) && ${_copy_before} && G(o9[t]:bv[1] = i2[t]:bv[1])\\n${_first}\\n1\\no1[0]:bv[1] = 1\\n1\\nF\\n1\\nF\\n1\\nF\\n1\\nq\\nq\\n"
		FAIL_REGEX "o1\\[[1-4]\\] *:= 0|could not be decided|Error|Assertion|Aborted|no update was performed" REQUIRES bv)
endforeach()

# Two updates in a row, each about its own first step and another output. The first is
# over at step 2, and the rule, which looks back, goes on from there.
foreach(_type bv[1] sbf)
	string(REPLACE "[1]" "" _name "${_type}")
	add_multiline_repl_test(revision_goals-a_rule_outlives_the_step_of_the_update_before_${_name}
		"o1\\[1\\] *:= [0F]\n.*o1\\[2\\] *:= [1T]\n.*o1\\[3\\] *:= [1T]\n.*o1\\[4\\] *:= [1T]\n"
		STDIN "run 5 steps G(u[t] = i1[t]) && G([t > 0] -> o1[t]:${_type} = i2[t-1]:${_type}) && G(o9[t]:${_type} = i2[t]:${_type})\\nG([t = 0] -> o1[t]:${_type} = 0)\\n1\\nG([t = 0] -> o2[t]:${_type} = 1)\\n1\\nF\\n1\\nF\\n1\\nF\\n1\\nq\\nq\\n"
		FAIL_REGEX "could not be decided|Error|Assertion|Aborted|no update was performed" REQUIRES bv)
endforeach()

# o1 is the input of the step before, then i2, then an update that a data game plays.
# An earlier update speaks of o2 at step 3, so a plan of the whole is made there.
# Nothing depended on i1[2], so the run has no value of it, and step 3 is asked all the
# same: o1 = i2. i2 is 0 at step 2 and 1 from there on, and i1 is 1.
foreach(_type "bv[1]" "sbf")
	string(REPLACE "[1]" "" _name "${_type}")
	foreach(_case "a_union|{ G(o1[t]:${_type} = i2[t]:${_type}) }:tau @OR@ { G([t = 0] -> o1[t]:${_type} = 1) }:tau"
		"a_constant|{ G(o1[t]:${_type} = i2[t]:${_type}) }:tau"
		"a_union_about_o3|{ G(o3[t]:${_type} = 1) }:tau @OR@ { G(o3[t]:${_type} = 0) }:tau")
		string(REPLACE "|" ";" _case "${_case}")
		list(GET _case 0 _form)
		list(GET _case 1 _update)
		string(REPLACE "@OR@" "|" _update "${_update}")
		_union_in_both_orders(revision_goals-an_input_nothing_read_before_${_form}_${_name}
			"o1\\[3\\] *:= [1T]\n.*o1\\[4\\] *:= [1T]\n.*o1\\[5\\] *:= [1T]\n"
			STDIN "run 6 steps G(u[t] = i0[t]) && G([t > 0] -> o1[t]:${_type} = i1[t-1]:${_type})\\nG([t = 2] -> o2[t]:${_type} != i2[t]:${_type})\\n1\\nG(o1[t]:${_type} = i2[t]:${_type})\\n1\\n${_update}\\n0\\n1\\n1\\n1\\n1\\n1\\n1\\n1\\n1\\nq\\nq\\n"
			FAIL_REGEX "o1\\[[3-5]\\] *:= [0F]|could not be decided|Error|Assertion|Aborted|no update was performed" REQUIRES bv)
	endforeach()
endforeach()

# The update by a union ends: a plan that is refused is asked once more at the values
# played, and not again and again. o1 alternates from 1 and i2 is 1 1 0 1 0. With the
# side o1 = i2 it plays 1 0 1 0 from step 1 on, with the other one 0 1 1 0.
foreach(_type "bv[1]" "sbf")
	string(REPLACE "[1]" "" _name "${_type}")
	set(_input "{ G(o1[t]:${_type} = i2[t]:${_type}) }:tau")
	set(_step "{ G([t = 2] -> o1[t]:${_type} = 1) }:tau")
	foreach(_order "the_input_first" "the_step_first")
		set(_union "${_input} | ${_step}")
		if(_order STREQUAL "the_step_first")
			set(_union "${_step} | ${_input}")
		endif()
		add_multiline_repl_test(revision_goals-a_refused_union_ends_${_order}_${_name}
			"o1\\[1\\] *:= [1T]\n.*o1\\[2\\] *:= [0F]\n.*o1\\[3\\] *:= [1T]\n.*o1\\[4\\] *:= [0F]\n|o1\\[1\\] *:= [0F]\n.*o1\\[2\\] *:= [1T]\n.*o1\\[3\\] *:= [1T]\n.*o1\\[4\\] *:= [0F]\n"
			STDIN "run 5 steps G(u[t] = i1[t]) && G([t > 0] -> o1[t]:${_type} = o1[t-1]:${_type}') && o1[0]:${_type} = 1 && G(o9[t]:${_type} = i2[t]:${_type})\\n${_union}\\n1\\nF\\n1\\nF\\n0\\nF\\n1\\nF\\n0\\nq\\nq\\n"
			FAIL_REGEX "could not be decided|Error|Assertion|Aborted|no update was performed"
			TIMEOUT 60 REQUIRES bv)
	endforeach()
endforeach()
# The same where the run has no value of i1[2], and the rule is a side of the union:
# every input is 0, and so is o1.
_union_in_both_orders(revision_goals-a_refused_union_ends_after_an_input_nothing_read
	"o1\\[3\\] *:= 0\n.*o1\\[4\\] *:= 0\n.*o1\\[5\\] *:= 0\n"
	STDIN "run 6 steps G(u[t] = i0[t]) && G([t > 0] -> o1[t]:bv[1] = i1[t-1]:bv[1])\\nG([t = 2] -> o2[t]:bv[1] = 1)\\n0\\nG(o1[t]:bv[1] = i2[t]:bv[1])\\n0\\n{ G(o1[t]:bv[1] = i2[t]:bv[1]) }:tau | { G([t = 0] -> o1[t]:bv[1] = 1) }:tau\\n0\\n0\\n0\\n0\\n0\\n0\\n0\\n0\\n0\\nq\\nq\\n"
	FAIL_REGEX "o1\\[[0-5]\\] *:= 1|could not be decided|Error|Assertion|Aborted|no update was performed"
	TIMEOUT 60 REQUIRES bv)
# The same without a union: two updates with a condition on the input of the step
# before. i1 is 1 and i2 is 0, so o1 is 1 up to step 1 and 0 from step 2 on.
add_multiline_repl_test(revision_goals-refused_conditions_on_the_step_before_end
	"o1\\[1\\] *:= 1\n.*o1\\[2\\] *:= 0\n.*o1\\[3\\] *:= 0\n"
	STDIN "run 4 steps G(u[t] = i0[t]) && G(o1[t]:bv[1] = i1[t]:bv[1]) && G(o2[t]:bv[1] = 1) && G(o9[t]:bv[1] = i2[t]:bv[1])\\nG(i1[t-1]:bv[1] = 1 -> o3[t]:bv[1] = i2[t]:bv[1])\\n1\\n0\\nG(i2[t-1]:bv[1] != 1 -> o1[t]:bv[1] = 0)\\n1\\n0\\nF\\n1\\n0\\nF\\n1\\n0\\nq\\nq\\n"
	FAIL_REGEX "o2\\[[0-3]\\] *:= 0|could not be decided|Error|Assertion|Aborted|no update was performed"
	TIMEOUT 60 REQUIRES bv)

# Two rules read inputs of the step before, and the run has no value of i2 there: no
# o1 fits both for each value. The update comes first, and the rule of o2 is asked in
# any case. Every input is 0.
add_multiline_repl_test(revision_goals-an_input_nothing_read_leaves_the_other_rules
	"o1\\[2\\] *:= 1\n.*o1\\[3\\] *:= 1\n.*o1\\[4\\] *:= 1\n"
	STDIN "run 5 steps G(u[t] = i0[t]) && G([t > 0] -> o1[t]:bv[1] = i1[t-1]:bv[1]) && G(o2[t]:bv[1] = 1)\\nG(i1[t-1]:bv[1] = 1 -> o3[t]:bv[1] = i2[t]:bv[1])\\n0\\nG(i2[t-1]:bv[1] = 0 -> o1[t]:bv[1] = 1)\\n0\\n0\\n0\\n0\\n0\\n0\\n0\\n0\\n0\\n0\\n0\\nq\\nq\\n"
	FAIL_REGEX "o2\\[[0-4]\\] *:= 0|could not be decided|Error|Assertion|Aborted|no update was performed"
	REQUIRES bv)

# A rule that looks back plays on after a step at which the update overruled it. i2 is
# 1 0 1 1 1: the update sets o2 to 1 at step 2, and o2 keeps its last value.
foreach(_type "bv[1]" "sbf")
	string(REPLACE "[1]" "" _name "${_type}")
	add_multiline_repl_test(revision_goals-the_last_value_is_kept_after_a_condition_${_name}
		"o2\\[1\\] *:= [0F]\n.*o2\\[2\\] *:= [1T]\n.*o2\\[3\\] *:= [1T]\n.*o2\\[4\\] *:= [1T]\n"
		STDIN "run 5 steps G(u[t] = i1[t]) && G([t > 0] -> o2[t]:${_type} = o2[t-1]:${_type}) && o2[0]:${_type} = 0 && G(o1[t]:${_type} = i2[t]:${_type})\\nG(i2[t-1]:${_type} = 0 -> o2[t]:${_type} = 1)\\n1\\nF\\n0\\nF\\n1\\nF\\n1\\nF\\n1\\nq\\nq\\n"
		FAIL_REGEX "could not be decided|Error|Assertion|Aborted|no update was performed" REQUIRES bv)
endforeach()
# A counter that the update sets back to 0 after each 0 of i2: 1 0 1 1 1 0 1.
add_multiline_repl_test(revision_goals-a_counter_goes_on_after_a_condition
	"o2\\[1\\] *:= [{]? ?1 ?[}]?\n.*o2\\[2\\] *:= [{]? ?0 ?[}]?\n.*o2\\[3\\] *:= [{]? ?1 ?[}]?\n.*o2\\[4\\] *:= [{]? ?2 ?[}]?\n.*o2\\[5\\] *:= [{]? ?3 ?[}]?\n.*o2\\[6\\] *:= [{]? ?0 ?[}]?\n"
	STDIN "run 7 steps G(u[t] = i1[t]) && G([t > 0] -> o2[t]:bv[3] = o2[t-1]:bv[3] + {1}:bv[3]) && o2[0]:bv[3] = 0 && G(o1[t]:bv[1] = i2[t]:bv[1])\\nG(i2[t-1]:bv[1] = 0 -> o2[t]:bv[3] = 0)\\n1\\nF\\n0\\nF\\n1\\nF\\n1\\nF\\n1\\nF\\n0\\nF\\n1\\nq\\nq\\n"
	FAIL_REGEX "could not be decided|Error|Assertion|Aborted|no update was performed" REQUIRES bv)

# An update after a union that has the running rule as a side: o1 alternates all the
# way. The second update speaks of o2: a choice between two statements that look back,
# one between two that do not, or one statement.
foreach(_type "bv[1]" "sbf")
	string(REPLACE "[1]" "" _name "${_type}")
	foreach(_case
		"a_choice_that_looks_back;{ G([t > 0] -> o2[t]:${_type} != o2[t-1]:${_type}) }:tau | { G([t = 1] -> ([t > 0] -> o2[t]:${_type} = o2[t-1]:${_type})) }:tau"
		"a_choice;{ G(o2[t]:${_type} = 1) }:tau | { G(o2[t]:${_type} = 0) }:tau"
		"a_constant;{ G(o2[t]:${_type} = 1) }:tau")
		list(GET _case 0 _form)
		list(GET _case 1 _update)
		_union_in_both_orders(revision_goals-a_side_of_a_union_stays_through_${_form}_${_name}
			"o1\\[2\\] *:= [0F]\n.*o1\\[3\\] *:= [1T]\n.*o1\\[4\\] *:= [0F]\n.*o1\\[5\\] *:= [1T]\n"
			STDIN "run 6 steps G(u[t] = i1[t]) && G([t > 0] -> o1[t]:${_type} = o1[t-1]:${_type}') && o1[0]:${_type} = 0\\nF\\n{ G([t = 0] -> (i2[t]:${_type} = 1 -> o1[t]:${_type} = 0)) }:tau | { G([t > 0] -> o1[t]:${_type} = o1[t-1]:${_type}') }:tau\\n${_update}\\n0\\n0\\n0\\n0\\n0\\n0\\n0\\n0\\nq\\nq\\n"
			FAIL_REGEX "could not be decided|Error|Assertion|Aborted"
			TIMEOUT 60 REQUIRES bv)
	endforeach()
endforeach()

# Two rules stand together up to the step the last update names: there o2 = 1, as o3
# was 0, and the rule o2 = 0 gives way. o3 = 0 is in force before that step and after it.
foreach(_type "bv[1]" "sbf")
	string(REPLACE "[1]" "" _name "${_type}")
	# the name, the step k of [t = k], the step it is, the one before and the one after;
	# `later` has no update at step 0
	foreach(_case "1;1;4;3;5" "2;2;5;4;6" "3;3;6;5;7" "later;2;6;5;7")
		list(GET _case 0 _form)
		list(GET _case 1 _k)
		list(GET _case 2 _named)
		list(GET _case 3 _before)
		list(GET _case 4 _after)
		set(_first "")
		if(_form STREQUAL "later")
			set(_first "F\\n")
		endif()
		add_multiline_repl_test(revision_goals-two_rules_hold_up_to_a_named_step_${_form}_${_name}
			"o3\\[${_before}\\] *:= [0F]\n.*o2\\[${_named}\\] *:= [1T]\n.*o3\\[${_after}\\] *:= [0F]\n"
			STDIN "run 8 steps G(u[t] = i1[t]) && G(o2[t]:${_type} = 0)\\n${_first}G([t > 0] -> o3[t]:${_type} = o2[t-1]:${_type})\\nG(o3[t]:${_type} = 0)\\nG([t = ${_k}] -> o2[t]:${_type} = o3[t-1]:${_type}')\\nF\\nF\\nF\\nF\\nF\\nq\\nq\\n"
			FAIL_REGEX "o2\\[[0-${_before}]\\] *:= [1T]|o3\\[[3-${_before}]\\] *:= [1T]|could not be decided|Error|Assertion|Aborted" REQUIRES bv)
	endforeach()
endforeach()

# A condition on a constant beside the statement of an update that goes against the
# running rule o2 = 0. The constant has the value the update gives it, not the one that
# would keep the rule.
foreach(_type "bv[1]" "sbf")
	string(REPLACE "[1]" "" _name "${_type}")
	set(_all "o2\\[1\\] *:= [1T]\n.*o2\\[2\\] *:= [1T]\n.*o2\\[3\\] *:= [1T]\n")
	set(_beside "G(o2[t]:${_type} = <:c>:${_type}) && <:c>:${_type} = 1")
	foreach(_form equal not_equal of_type_tau at_a_step with_a_goal)
		set(_expected "${_all}")
		if(_form STREQUAL "equal")
			set(_update "${_beside}")
		elseif(_form STREQUAL "not_equal")
			set(_update "G(o2[t]:${_type} != <:c>:${_type}) && <:c>:${_type} = 0")
			if(_type STREQUAL "sbf")
				set(_update "G(o2[t]:${_type} = <:c>:${_type}') && <:c>:${_type} = 0")
			endif()
		elseif(_form STREQUAL "of_type_tau")
			set(_update "{ ${_beside} }:tau")
		elseif(_form STREQUAL "at_a_step")
			set(_update "G([t = 1] -> o2[t]:${_type} = <:c>:${_type}') && <:c>:${_type} = 0")
			set(_expected "o2\\[1\\] *:= [0F]\n.*o2\\[2\\] *:= [1T]\n.*o2\\[3\\] *:= [0F]\n")
		else()
			set(_update "(F o2[t]:${_type} = <:c>:${_type}) && <:c>:${_type} = 1")
			set(_expected "o2\\[[1-3]\\] *:= [1T]\n")
		endif()
		add_multiline_repl_test(revision_goals-a_condition_on_a_constant_${_form}_${_name}
			"${_expected}"
			STDIN "run 4 steps G(u[t] = i1[t]) && G(o2[t]:${_type} = 0)\\n${_update}\\nF\\nF\\nF\\nq\\nq\\n"
			FAIL_REGEX "could not be decided|Error|Assertion|Aborted" REQUIRES bv)
	endforeach()
endforeach()

# A complement that no program keeps with the running rule of o8: that rule gives way
# to it, the run goes on, and o5 keeps its last value.
foreach(_case "a_step;{ o8[0]:bv[1] = 1 }:tau'" "all_steps;{ G(o8[t]:bv[1] = 1) }:tau'")
	list(GET _case 0 _form)
	list(GET _case 1 _update)
	add_multiline_repl_test(revision_goals-a_complement_the_rule_never_fits_${_form}
		"o8\\[2\\] *:= 1\n.*o5\\[3\\] *:= (\\{ )?2.*o5\\[4\\] *:= (\\{ )?2"
		STDIN "run 5 steps G(u[t] = i0[t]) && G([t > 0] -> o5[t]:bv[2] = o5[t-1]:bv[2]) && o5[0]:bv[2] = { 2 }:bv[2]\\nG(o8[t]:bv[1] = 1)\\nF\\n${_update}\\nF\\nF\\nq\\nq\\n"
		FAIL_REGEX "o5\\[[0-4]\\] *:= (\\{ )?[013]|Error|Assertion|Aborted" REQUIRES bv)
endforeach()

# Both sides of the union speak of single steps, which are over when the last update
# comes. o1 is i2, 0 1 0 0 0 1 1 1, but for step 2, where the first update asks 1.
foreach(_type "bv[1]" "sbf")
	string(REPLACE "[1]" "" _name "${_type}")
	_union_in_both_orders(revision_goals-sides_of_a_union_that_are_over_${_name}
		"o1\\[3\\] *:= [0F]\n.*o1\\[4\\] *:= [0F]\n.*o1\\[5\\] *:= [1T]\n.*o1\\[6\\] *:= [1T]\n.*o1\\[7\\] *:= [1T]\n"
		STDIN "run 8 steps G(u[t] = i1[t]) && G(o9[t]:${_type} = i2[t]:${_type}) && G(o1[t]:${_type} = i2[t]:${_type} && o2[t]:${_type} = i2[t]:${_type}')\\nG([t = 1] -> (i2[t]:${_type} = 0 -> o1[t]:${_type} = 1))\\n0\\n{ G([t = 0] -> o3[t]:${_type} = i2[t]:${_type}') }:tau | { G([t = 1] -> ([t > 0] -> o3[t]:${_type} = o3[t-1]:${_type}')) }:tau\\n1\\nG([t > 0] -> o2[t]:${_type} = o2[t-1]:${_type}')\\n0\\nG([t = 0] -> o1[t]:${_type} = 0)\\n0\\nF\\n0\\nF\\n1\\nF\\n1\\nF\\n1\\nq\\nq\\n"
		FAIL_REGEX "could not be decided|Error|Assertion|Aborted" REQUIRES bv)
endforeach()

# A union, and then one that goes against the rule it left for some inputs only. i2 is
# 1 1 0 0 0 0. With the first side, o3 != i2 of the step before, o3 is 0 at step 1, or 1
# there with the second one, which asks no more. The later union asks nothing where i2
# is 0, so that rule holds on.
foreach(_type "bv[1]" "sbf")
	string(REPLACE "[1]" "" _name "${_type}")
	_union_in_both_orders(revision_goals-the_side_of_a_union_outlives_a_union_${_name}
		"o3\\[1\\] *:= [0F]\n.*o3\\[2\\] *:= [0F]\n.*o3\\[3\\] *:= [1T]\n.*o3\\[4\\] *:= [1T]\n.*o3\\[5\\] *:= [1T]\n|o3\\[1\\] *:= [1T]\n.*o3\\[5\\]"
		STDIN "run 6 steps G(u[t] = i1[t]) && G(o9[t]:${_type} = i2[t]:${_type})\\n{ G([t > 0] -> o3[t]:${_type} = i2[t-1]:${_type}') }:tau | { G([t = 0] -> o3[t]:${_type} = 1) }:tau\\n1\\nF\\n1\\n{ G(i2[t]:${_type} = 1 -> o3[t]:${_type} = 0) }:tau | { G([t = 0] -> (i2[t]:${_type} = 1 -> o3[t]:${_type} = 0)) }:tau\\n0\\nF\\n0\\nF\\n0\\nF\\n0\\nq\\nq\\n"
		FAIL_REGEX "could not be decided|Error|Assertion|Aborted" REQUIRES bv)
endforeach()

# An update that reads a fixed step ahead of step t, in a run with a goal: o3 has at
# every step from 1 on the value it has at step 2, which is 1 with o3 = 1 at step 1.
foreach(_type "bv[1]" "sbf")
	string(REPLACE "[1]" "" _name "${_type}")
	foreach(_form "and_a_fixed_step" "alone")
		set(_ones "o3\\[1\\] *:= [1T]\n.*o3\\[2\\] *:= [1T]\n.*o3\\[3\\] *:= [1T]\n")
		set(_update "(always o3[1]:${_type} = o3[t]:${_type}) && o3[0]:${_type} = 1")
		set(_expected "${_ones}")
		if(_form STREQUAL "alone")
			set(_update "always o3[1]:${_type} = o3[t]:${_type}")
			set(_expected "${_ones}|o3\\[1\\] *:= [0F]\n.*o3\\[2\\] *:= [0F]\n.*o3\\[3\\] *:= [0F]\n")
		endif()
		add_multiline_repl_test(revision_goals-a_fixed_step_ahead_beside_a_goal_${_form}_${_name}
			"${_expected}"
			STDIN "run 4 steps (always u[t] = i1[t]) && (sometimes o1[t]:${_type} = 1) && o3[0]:${_type} = 0\\n${_update}\\nT\\nT\\nT\\nq\\nq\\n"
			FAIL_REGEX "no update was performed|could not be decided|Error|Assertion|Aborted" REQUIRES bv)
	endforeach()
endforeach()

# A complement that the running rule is outside of already: the rule, o5 = i9 of the
# step before, breaks the statement when i9 changes. So it stays. i9 is 1 0 1 1.
foreach(_type "bv[1]" "sbf")
	string(REPLACE "[1]" "" _name "${_type}")
	add_multiline_repl_test(revision_goals-a_rule_outside_the_set_already_stays_${_name}
		"o5\\[1\\] *:= [1T]\n.*o5\\[2\\] *:= [0F]\n.*o5\\[3\\] *:= [1T]\n"
		STDIN "run 4 steps G(u[t] = i0[t]) && G([t > 0] -> o5[t]:${_type} = i9[t-1]:${_type}) && G(o8[t]:${_type} = i9[t]:${_type})\\n{ G([t < 1] -> o5[t]:${_type} = i9[t]:${_type}) }:tau'\\n1\\nF\\n0\\nF\\n1\\nF\\n1\\nq\\nq\\n"
		FAIL_REGEX "could not be decided|Error|Assertion|Aborted" REQUIRES bv)
endforeach()

# A union stays on one side while a later update speaks of a later step only. o7 is i1,
# 0, then free, then all 1 or all 0. The last update names step 4: there o7 = i1 = 0.
foreach(_type "bv[1]" "sbf")
	string(REPLACE "[1]" "" _name "${_type}")
	_union_in_both_orders(revision_goals-a_union_stays_until_a_named_step_${_name}
		"o7\\[2\\] *:= [1T]\n.*o7\\[3\\] *:= [1T]\n.*o7\\[4\\] *:= [0F]\n|o7\\[2\\] *:= [0F]\n.*o7\\[3\\] *:= [0F]\n.*o7\\[4\\] *:= [0F]\n"
		STDIN "run 5 steps G(u[t] = i0[t]) && G(o7[t]:${_type} = i1[t]:${_type}) && G(o9[t]:${_type} = i1[t]:${_type})\\n{ G(o7[t]:${_type} = i1[t]:${_type}) }:tau'\\n0\\n{ G(o7[t]:${_type} = 1) }:tau | { G(o7[t]:${_type} = 0) }:tau\\n0\\nG([t = 1] -> o7[t]:${_type} = i1[t]:${_type})\\n0\\nF\\n0\\nF\\n0\\nq\\nq\\n"
		FAIL_REGEX "could not be decided|Error|Assertion|Aborted" REQUIRES bv)
endforeach()

# At its first step an update of the form `[t > 0] -> ...` asks nothing, and the update
# before it still holds there, not the rule that one overruled. Every input is 0, so o2
# is 1 from step 2 on; in the last case o2 is o1 of the step before, 0 from step 1 on.
# o8 and o9 read both inputs at every step.
foreach(_type "bv[1]" "sbf")
	string(REPLACE "[1]" "" _name "${_type}")
	set(_first "G([t > 0] -> o2[t]:${_type} = i2[t-1]:${_type}')")
	foreach(_form "the_same_again" "another_input" "a_rule_in_force")
		set(_rule "G(o2[t]:${_type} = 0)")
		set(_update "${_first}")
		set(_second "${_first}")
		set(_expected "o2\\[2\\] *:= [1T]\n.*o2\\[3\\] *:= [1T]\n")
		if(_form STREQUAL "another_input")
			set(_second "G([t > 0] -> o2[t]:${_type} = i1[t-1]:${_type}')")
		elseif(_form STREQUAL "a_rule_in_force")
			set(_rule "G(o1[t]:${_type} = i1[t]:${_type}) && G(o2[t]:${_type} = 1)")
			set(_update "G(o2[t]:${_type} = o1[t-1]:${_type})")
			set(_second "G(o1[t]:${_type} = i1[t]:${_type})")
			set(_expected "o2\\[1\\] *:= [0F]\n.*o2\\[2\\] *:= [0F]\n.*o2\\[3\\] *:= [0F]\n.*o2\\[4\\] *:= [0F]\n")
		endif()
		add_multiline_repl_test(revision_goals-the_update_before_holds_at_the_first_step_${_form}_${_name}
			"${_expected}"
			STDIN "run 5 steps G(u[t] = i0[t]) && ${_rule} && G(o8[t]:${_type} = i1[t]:${_type}) && G(o9[t]:${_type} = i2[t]:${_type})\\n${_update}\\n0\\n0\\n${_second}\\n0\\n0\\nF\\n0\\n0\\nF\\n0\\n0\\nF\\n0\\n0\\nq\\nq\\n"
			FAIL_REGEX "could not be decided|Error|Assertion|Aborted" REQUIRES bv)
	endforeach()
	# Two updates that hand values to each other, then the first once more, which asks
	# nothing before step 5. i1 is 1. o3[2] is free: 0 travels between the two, or 1.
	add_multiline_repl_test(revision_goals-the_update_before_holds_at_the_first_step_two_outputs_${_name}
		"o3\\[2\\] *:= [0F]\n.*o2\\[3\\] *:= [0F]\n.*o3\\[3\\] *:= [1T]\n.*o2\\[4\\] *:= [1T]\n.*o3\\[4\\] *:= [0F]\n.*o2\\[5\\] *:= [0F]\n.*o3\\[5\\] *:= [1T]\n|o3\\[2\\] *:= [1T]\n.*o2\\[3\\] *:= [1T]\n.*o2\\[4\\] *:= [1T]\n.*o2\\[5\\] *:= [1T]\n"
		STDIN "run 6 steps G(u[t] = i0[t]) && G([t > 0] -> o2[t]:${_type} = i1[t-1]:${_type})\\nG([t > 1] -> o2[t]:${_type} = o3[t-1]:${_type})\\n1\\nG([t > 0] -> o3[t]:${_type} = o2[t-1]:${_type})\\n1\\nG([t > 1] -> o2[t]:${_type} = o3[t-1]:${_type})\\n1\\n1\\n1\\n1\\n1\\n1\\n1\\n1\\n1\\nq\\nq\\n"
		FAIL_REGEX "could not be decided|Error|Assertion|Aborted" REQUIRES bv)
endforeach()

# An update changes a rule, and the next one brings the rule back. o2 is i1 of the step
# before, 1 at step 1; from step 3 on it is to change at each step, which the second
# update leaves to step 3 alone. No step reads i1[2], so there the run has no value of
# it, and o2[3] = 1 is asked all the same. i1 is 1 0, then not read, then 0.
foreach(_type "bv[1]" "sbf")
	string(REPLACE "[1]" "" _name "${_type}")
	add_multiline_repl_test(revision_goals-an_update_brings_a_rule_back_${_name}
		"o2\\[1\\] *:= [1T]\n.*o2\\[2\\] *:= [0F]\n.*o2\\[3\\] *:= [1T]\n.*o2\\[4\\] *:= [0F]\n"
		STDIN "run 5 steps G(u[t] = i0[t]) && G([t > 0] -> o2[t]:${_type} = i1[t-1]:${_type})\\nF\\n1\\nG([t > 0] -> o2[t]:${_type} = o2[t-1]:${_type}')\\n0\\nG([t > 0] -> o2[t]:${_type} = i1[t-1]:${_type})\\n0\\n0\\n0\\n0\\n0\\n0\\nq\\nq\\n"
		FAIL_REGEX "could not be decided|Error|Assertion|Aborted" REQUIRES bv)
endforeach()

# A union of one step beside every step, after two updates that leave Tau an input it
# never read. o1 = 1 at step 3 breaks o1 = i2 when i2 is 0 there, so that side can not
# be kept with the rule. The other side is the rule itself: o1 is i2, 1 at step 3, and
# o2 is 1 there by the first update.
foreach(_type "bv[1]" "sbf")
	string(REPLACE "[1]" "" _name "${_type}")
	_union_in_both_orders(revision_goals-the_side_that_is_the_rule_is_kept_${_name}
		"o1\\[3\\] *:= [1T]\n.*o2\\[3\\] *:= [1T]\n"
		STDIN "run 4 steps G(u[t] = i0[t]) && G([t > 0] -> o1[t]:${_type} = i1[t-1]:${_type})\\nG([t = 2] -> o2[t]:${_type} = 1)\\n0\\nG(o1[t]:${_type} = i2[t]:${_type})\\n0\\n{ G(o1[t]:${_type} = i2[t]:${_type}) }:tau | { G([t = 0] -> o1[t]:${_type} = 1) }:tau\\n0\\nT\\n1\\n1\\nq\\nq\\n"
		FAIL_REGEX "o1\\[2\\] *:= [1T]|could not be decided|Error|Assertion|Aborted|no update was performed" REQUIRES bv)
endforeach()

# After a union, an update that goes against the rule of o1 alone. The rules of the
# other outputs stay. In the first case o3 keeps the side it is on: 1 from step 1 on,
# or 0 up to step 2; at step 3 the update asks 1. In the second o2 = 1 stays.
foreach(_type "bv[1]" "sbf")
	string(REPLACE "[1]" "" _name "${_type}")
	_union_in_both_orders(revision_goals-a_clash_about_o1_leaves_the_side_of_o3_${_name}
		"o3\\[1\\] *:= [1T]\n.*o3\\[2\\] *:= [1T]\n.*o3\\[3\\] *:= [1T]\n|o3\\[1\\] *:= [0F]\n.*o3\\[2\\] *:= [0F]\n.*o3\\[3\\] *:= [1T]\n"
		STDIN "run 4 steps G(u[t] = i0[t]) && G([t > 0] -> o3[t]:${_type} = 0) && G([t > 0] -> o1[t]:${_type} = i1[t]:${_type}') && G(o8[t]:${_type} = i1[t]:${_type}) && G(o9[t]:${_type} = i2[t]:${_type})\\n{ G([t > 0] -> o3[t]:${_type} = i2[t]:${_type}') }:tau | { G(o3[t]:${_type} = 1) }:tau\\n1\\n1\\n(o3[1]:${_type} = 1) && (G([t <= 2] -> o1[t]:${_type} = 1))\\n1\\n1\\nT\\n1\\n1\\nT\\n1\\n1\\nq\\nq\\n"
		FAIL_REGEX "could not be decided|Error|Assertion|Aborted|no update was performed" REQUIRES bv)
	_union_in_both_orders(revision_goals-a_clash_about_o1_leaves_the_rule_of_o2_${_name}
		"o2\\[1\\] *:= [1T]\n.*o2\\[2\\] *:= [1T]\n.*o2\\[3\\] *:= [1T]\n"
		STDIN "run 4 steps G(u[t] = i0[t]) && G(o2[t+1]:${_type} = 1) && G(o1[t+1]:${_type} = 1) && G(o3[t+1]:${_type} = 0) && G(o8[t]:${_type} = i1[t]:${_type}) && G(o9[t]:${_type} = i2[t]:${_type})\\n{ o3[0]:${_type} = 0 }:tau | { G([t > 0] -> o3[t]:${_type} = i1[t]:${_type}) }:tau\\n0\\n0\\n(G(o1[t]:${_type} = i2[t]:${_type}')) && (G([t > 1] -> (o2[t-1]:${_type} = 0 -> o3[t]:${_type} != i1[t-1]:${_type})))\\n0\\n0\\nF\\n0\\n0\\nF\\n0\\n1\\nq\\nq\\n"
		FAIL_REGEX "could not be decided|Error|Assertion|Aborted|no update was performed" REQUIRES bv)
endforeach()

# One namespace of streams, one type per stream: a stream that nothing types is of type
# tau, whether the program, a constant, a declaration or an update names it first, and
# a run plays it as if that type were written. i1 is T F T from the step the rule on it
# is in force.
set(_echo "{ G o1[t] = i1[t] }:tau")
set(_no_type "untyped|o1\\[[0-9]\\] *:= [01]|unsolved|could not be decided|Error|Assertion|Aborted")
foreach(_form "step_0" "under_a_condition" "every_step" "meet" "union" "with_a_type_for_u" "one_line")
	set(_run "u[0] = ${_echo}")
	set(_after "")
	if(_form STREQUAL "under_a_condition")
		set(_run "G ([t = 0] -> u[t] = ${_echo})")
	elseif(_form STREQUAL "every_step")
		set(_run "G (u[t] = ${_echo})")
	elseif(_form STREQUAL "meet")
		set(_run "u[0] = ${_echo} & { G o2[t] = 1 }:tau")
	elseif(_form STREQUAL "union")
		set(_run "u[0] = { G (o1[t] = i1[t] && o2[t] = 0) }:tau | { G (o1[t] = i1[t] && o2[t] = 1) }:tau")
	elseif(_form STREQUAL "with_a_type_for_u")
		set(_run "u[0]:tau = ${_echo}")
	elseif(_form STREQUAL "one_line")
		set(_after ". n o1[t] = i1[t]")
	endif()
	add_multiline_repl_test(revision_goals-streams_without_a_type_in_a_constant_${_form}
		"o1\\[1\\] *:= T\n.*o1\\[2\\] *:= F\n.*o1\\[3\\] *:= T\n"
		STDIN "run 4 steps ${_run}${_after}\\nT\\nF\\nT\\nq\\nq\\n" FAIL_REGEX "${_no_type}")
endforeach()
add_multiline_repl_test(revision_goals-streams_without_a_type_in_a_nested_constant
	"o1\\[2\\] *:= T\n.*o1\\[3\\] *:= F\n"
	STDIN "run 4 steps u[0] = { u[0] = ${_echo} }:tau\\nT\\nF\\nq\\nq\\n" FAIL_REGEX "${_no_type}")
add_multiline_repl_test(revision_goals-streams_without_a_type_in_a_constant_that_looks_back
	"o1\\[2\\] *:= T\n.*o1\\[3\\] *:= F\n"
	STDIN "run 4 steps u[0] = { G ([t > 0] -> o1[t] = i1[t-1]) }:tau\\nT\\nF\\nT\\nq\\nq\\n" FAIL_REGEX "${_no_type}")
add_multiline_repl_test(revision_goals-an_output_without_a_type_in_a_constant
	"o1\\[1\\] *:= T\n.*o1\\[2\\] *:= T\n"
	STDIN "run 3 steps u[0] = { G o1[t] = 1 }:tau\\nq\\nq\\n" FAIL_REGEX "${_no_type}")
# A rule that the game plays, which asked for i1 as an input of no type and took no value:
# from the first step where i1 is 1, o1 is 1. The guard leaves out step 0, at which no rule
# read i1.
add_multiline_repl_test(revision_goals-streams_without_a_type_in_a_constant_with_once
	"i1\\[1\\] : tau := .*i1\\[2\\] : tau := .*o1\\[2\\] *:= T\n.*o1\\[3\\] *:= T\n"
	STDIN "run 4 steps u[0]:tau = { G (O ([t >= 0] && i1[t] = 1) -> o1[t] = 1) }:tau && (G ([t > 0] -> u[t]:tau = 0))\\nF\\nT\\nq\\nq\\nq\\nq\\n" FAIL_REGEX "${_no_type}")
# a set of programs is played over the same streams
add_multiline_repl_test(revision_goals-streams_without_a_type_in_a_set_of_programs
	"o1\\[0\\] *:= T\n.*o1\\[1\\] *:= F\n"
	STDIN "run 2 steps { G (o1[t] = i1[t] && o2[t] = 0) }:tau | { G (o1[t] = i1[t] && o2[t] = 1) }:tau\\nT\\nF\\nq\\nq\\n" FAIL_REGEX "${_no_type}")
# The constant's update is played after step 1, and its o1 is of type tau before that: an
# update that gives o1 another type is refused, and the step asks for another.
add_multiline_repl_test(revision_goals-a_stream_of_a_constant_has_its_type_before_the_update
	"o1:sbf in the input, o1:tau in the run.*o1\\[1\\] *:= F\n.*o1\\[2\\] *:= T\n.*o1\\[3\\] *:= T\n"
	STDIN "run 4 steps u[0] = i2[0] && u[1] = { G o1[t] = 1 }:tau\\nG o1[t]:sbf = 1\\nG o1[t] = 0\\nq\\nq\\n"
	FAIL_REGEX "untyped|o1\\[[0-9]\\] *:= [01]|unsolved|could not be decided|Assertion|Aborted")
# A declaration that gives no type: the first update that names the stream does.
foreach(_type "none" "tau" "sbf")
	if(_type STREQUAL "none")
		set(_of "")
	else()
		set(_of ":${_type}")
	endif()
	set(_values "T;F")
	if(_type STREQUAL "sbf")
		set(_values "1;0")
	endif()
	list(GET _values 0 _one)
	list(GET _values 1 _zero)
	add_multiline_repl_test(revision_goals-an_input_declared_without_a_type_${_type}
		"o1\\[1\\] *:= ${_one}\n.*o1\\[2\\] *:= ${_zero}\n"
		STDIN "temp := in console\\nrun 3 steps G(u[t] = i0[t]) && G(o3[t] = 0)\\nG o1[t] = temp[t]${_of}\\nF\\n${_one}\\nF\\n${_zero}\\nq\\nq\\n"
		FAIL_REGEX ": untyped :=|unsolved|could not be decided|Error|Assertion|Aborted")
	add_multiline_repl_test(revision_goals-an_output_declared_without_a_type_${_type}
		"o1\\[1\\] *:= ${_one}\n.*o1\\[2\\] *:= ${_one}\n"
		STDIN "o1 := out console\\nrun 3 steps G(u[t] = i0[t]) && G(o3[t] = 0)\\nG o1[t]${_of} = 1\\nF\\nF\\nq\\nq\\n"
		FAIL_REGEX "o1\\[[0-9]\\] *:= ${_zero}|unsolved|could not be decided|Error|Assertion|Aborted")
endforeach()
add_multiline_repl_test(revision_goals-an_input_declared_without_a_type_under_once
	"temp\\[1\\] : tau := .*temp\\[2\\] : tau := .*o1\\[2\\] *:= T\n.*o1\\[3\\] *:= T\n"
	STDIN "temp := in console\\nrun 4 steps G(u[t] = i0[t]) && G(o3[t] = 0)\\nG (O ([t >= 0] && temp[t] = 1) -> o1[t] = 1)\\nF\\nF\\nF\\nT\\nF\\nq\\nq\\nq\\nq\\n"
	FAIL_REGEX ": untyped :=|unsolved|could not be decided|Error|Assertion|Aborted")
# From then on the stream has that type, and an update that gives it another is refused.
add_multiline_repl_test(revision_goals-an_output_declared_without_a_type_keeps_the_one_it_gets
	"o1\\[1\\] *:= 1\n.*(o1:tau in the input, o1:sbf in the run|in o1, expected :sbf, found :tau).*o1\\[2\\] *:= 1\n.*o1\\[3\\] *:= 0\n"
	STDIN "o1 := out console\\nrun 4 steps G(u[t] = i0[t]) && G(o3[t] = 0)\\nG o1[t]:sbf = 1\\nF\\nG o1[t]:tau = 0\\nG o1[t] = 0\\nF\\nq\\nq\\n"
	FAIL_REGEX "unsolved|could not be decided|Assertion|Aborted")

# An update played by a game starts from the values played before it: one that is
# read two steps back only is kept from the step before for the second step. i1
# is 1 at step 2, so o1 is 1 at step 4, the second step of the update.
add_multiline_repl_test(revision_goals-value_read_at_the_second_step
	"o1\\[3\\] := (F|0).*o1\\[4\\] := (T|1).*o1\\[5\\] := (F|0)"
	STDIN "i0:tau := in console\\nrun 6 steps G (u[t]:tau = i0[t]:tau) && G (o3[t]:tau = i1[t]:tau) && G (o1[t]:tau = 0)\\nF\\nF\\nF\\nF\\nG ((i1[t-2]:tau = 1 -> o1[t]:tau = 1) && (i1[t-2]:tau != 1 -> o1[t]:tau = 0)) && G F (o1[t]:tau = 0 || o4[t]:bv[1] = 1) && G (o4[t]:bv[1] = 1 -> o4[t-1*]:bv[1] = 0)\\nT\\nF\\nF\\nF\\nF\\nF\\nF\\nq\\nq\\n"
	REQUIRES bv)

# An update about one step, then a union. The rule gives way at step 3 alone, and is one
# rule again after it, so the side of a union that breaks it later is not taken: o2 is i1
# of the step before, 1 at step 4, where the first side wants i1[4] = 0. The other side,
# o5 = 0, breaks nothing.
foreach(_type "bv[1]" "sbf")
	string(REPLACE "[1]" "" _name "${_type}")
	_union_in_both_orders(revision_goals-the_side_that_breaks_nothing_after_an_update_about_one_step_${_name}
		"o2\\[3\\] *:= [1T]\n.*o5\\[3\\] *:= [0F]\n.*o2\\[4\\] *:= [1T]\n.*o5\\[4\\] *:= [0F]\n"
		STDIN "run 5 steps G(u[t] = i0[t]) && G(o2[t+1]:${_type} = i1[t]:${_type}) && G(o9[t]:${_type} = i1[t]:${_type})\\no2[2]:${_type} = 1\\n0\\nF\\n0\\n{ G([t = 1] -> o2[t]:${_type} = i1[t]:${_type}) }:tau | { G(o5[t]:${_type} = 0) }:tau\\n0\\nF\\n1\\nF\\n0\\nq\\nq\\n"
		FAIL_REGEX "could not be decided|Error|Assertion|Aborted|no update was performed" REQUIRES bv)
	# o8 alternates from step 1 on and is 0 at step 3, so it is 1 at step 2, whichever side
	# is taken there: o2 = 1, or o8 is i5 of the step before from step 3 on. i5 is 1.
	_union_in_both_orders(revision_goals-a_union_that_names_no_step_leaves_the_rule_there_${_name}
		"o8\\[2\\] *:= [1T]\n.*(o2\\[3\\] *:= [1T]\n.*o8\\[3\\] *:= [0F]\n|o2\\[3\\] *:= [0F]\n.*o8\\[3\\] *:= [1T]\n)"
		STDIN "run 4 steps G(u[t] = i0[t]) && G(o2[t]:${_type} = 0) && G(o8[t]:${_type} = 1) && G(o9[t]:${_type} = i5[t]:${_type})\\nG(o8[t]:${_type} = o8[t-1]:${_type}') && G([t = 2] -> o8[t]:${_type} = 0)\\n1\\n{ G(o2[t]:${_type} = 1) }:tau | { G(o8[t+1]:${_type} = i5[t]:${_type}) }:tau\\n1\\nF\\n1\\nF\\n1\\nq\\nq\\n"
		FAIL_REGEX "could not be decided|Error|Assertion|Aborted|no update was performed" REQUIRES bv)
endforeach()

# A union, then an update that goes against both of its sides at one step. A program of
# the union keeps to a side, and gives way there alone: i2 is 1, so both sides ask o3 = 1
# at every step from step 2 on, and the update asks o3 = 0 at step 4.
foreach(_type "bv[1]" "sbf")
	string(REPLACE "[1]" "" _name "${_type}")
	set(_union "{ G(i2[t]:${_type} = 1 -> o3[t]:${_type} = 1) }:tau | { G([t > 0] -> o3[t]:${_type} = i2[t-1]:${_type}) }:tau")
	_union_in_both_orders(revision_goals-an_update_against_both_sides_at_one_step_${_name}
		"o3\\[2\\] *:= [1T]\n.*o3\\[3\\] *:= [1T]\n.*o3\\[4\\] *:= [0F]\n.*o3\\[5\\] *:= [1T]\n"
		STDIN "run 6 steps G(u[t] = i1[t]) && G(o9[t]:${_type} = i2[t]:${_type})\\n${_union}\\n1\\nF\\n1\\nG([t = 1] -> o3[t]:${_type} = 0)\\n1\\nF\\n1\\nF\\n1\\nF\\n1\\nq\\nq\\n"
		FAIL_REGEX "could not be decided|Error|Assertion|Aborted|no update was performed" REQUIRES bv)
	# the update a union itself, whose other side is about o2, 1 so far and 1 with it
	_union_in_both_orders(revision_goals-a_union_after_a_union_leaves_it_after_one_step_${_name}
		"o3\\[3\\] *:= [1T]\n.*o2\\[4\\] *:= [1T]\n.*o2\\[5\\] *:= [1T]\n.*o3\\[5\\] *:= [1T]\n"
		STDIN "run 6 steps G(u[t] = i1[t]) && G(o2[t]:${_type} = 1) && G(o9[t]:${_type} = i2[t]:${_type})\\n${_union}\\n1\\nF\\n1\\n{ G([t = 1] -> o3[t]:${_type} = 0) }:tau | { G(o2[t]:${_type} = i2[t]:${_type}) }:tau\\n1\\nF\\n1\\nF\\n1\\nF\\n1\\nq\\nq\\n"
		FAIL_REGEX "could not be decided|Error|Assertion|Aborted|no update was performed" REQUIRES bv)
endforeach()

# An update that looks back and asks nothing at any step, as its time constraints leave
# none, not even the first step of the update. It changes nothing: o1 alternates on.
foreach(_form "no_step" "a_step_before_it" "every_step_left_out")
	set(_update "G([t = 0] -> ([t > 0] -> o1[t]:bv[1] = o1[t-1]:bv[1]))")
	if(_form STREQUAL "a_step_before_it")
		set(_update "G([t < 0] -> o1[t]:bv[1] = o1[t-1]:bv[1])")
	elseif(_form STREQUAL "every_step_left_out")
		set(_update "G([t > 0] || [t = 0] || o1[t]:bv[1] = o1[t-1]:bv[1])")
	endif()
	add_multiline_repl_test(revision_goals-an_update_that_asks_nothing_${_form}
		"o1\\[1\\] *:= 1\n.*o1\\[2\\] *:= 0\n.*o1\\[3\\] *:= 1\n"
		STDIN "run 4 steps G(u[t] = i1[t]) && G([t > 0] -> o1[t]:bv[1] != o1[t-1]:bv[1]) && o1[0]:bv[1] = 0\\nF\\n${_update}\\nF\\nF\\nq\\nq\\n"
		FAIL_REGEX "No solution found|could not be decided|Error|Assertion|Aborted" REQUIRES bv)
endforeach()
