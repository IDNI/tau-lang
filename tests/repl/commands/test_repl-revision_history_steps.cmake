#
# A run keeps the last steps it played, as many as the option
# revision-history-steps says (32 by default, 0 for every step). An update
# reads a played step through a negative position, `o1[-k]` the value of o1
# k steps before the step the update takes effect at. When that step is
# older than the steps the run keeps, the update reads a value the run does
# not have, and no update is performed. The run carries the past operators of
# its running specification forward step by step, so a revision reads them
# whatever steps the run dropped. A past operator of the update begins at the
# step the update takes effect at, so it asks for no step of the run; only a
# lookback or a negative position inside it does.
#

include(add_repl_test)

# The option: its default, the command line and the set command.
add_repl_test(revision_history_steps-default
	"get revision-history-steps" "revision-history-steps: *32")
add_repl_test(revision_history_steps-flag
	"get revision-history-steps" "revision-history-steps: *5" NO_TRACE
	FLAGS --revision-history-steps 5)
add_repl_test(revision_history_steps-set
	"set revision-history-steps 7. get revision-history-steps"
	"revision-history-steps: *7")

# The warning for the skipped update names the stream the update reads, the
# step and the option, so that the skip is not silent.
#
# o1 counts the steps, o1 = 4 at step 4. Step 0 reads no input, as both
# statements are guarded from step 1 on (o1 looks back one step), so
# <at> - 1 inputs come before the update, which is written at step <at> and
# takes effect at the next step: its `o1[-k]` reads step <at> + 1 - k.
set(_spec "(G ([t > 0] -> u[t] = i1[t])) && (G ([t > 0] -> o1[t]:bv[8] = o1[t-1]:bv[8] + { 1 }:bv[8]))")

# revision_history_steps(<name> <prefix> <at> <k> <pass> <fail> [FLAGS ...]):
# after the REPL lines <prefix>, a run that writes the update
# `G(o2 = o1[-k])` at step <at>.
function(revision_history_steps name prefix at k pass fail)
	math(EXPR _steps "${at} + 2")
	set(_inputs "")
	foreach(_i RANGE 2 ${at})
		string(APPEND _inputs "F.\\n")
	endforeach()
	add_multiline_repl_test(revision_history_steps-${name} "${pass}"
		STDIN "${prefix}run ${_steps} steps ${_spec}.\\n${_inputs}G(o2[t]:bv[8] = o1[-${k}]:bv[8]).\\nF.\\nq\\nq\\n"
		FAIL_REGEX "${fail}|Error" REQUIRES bv ${ARGN})
endfunction()

set(_kept "Updated specification[^\n]*o2\\[t\\]:bv\\[8\\] = \\{ ")

# With 3 steps kept, the update written at step 6 takes effect at step 7 and
# reads steps 4 to 6: o1[-3] is 4, o1[-4] reads step 3, which the run no
# longer keeps, so no update is performed.
revision_history_steps(set_within "set revision-history-steps 3\\n" 6 3
	"${_kept}4 \\}" "no update was performed")
revision_history_steps(set_beyond "set revision-history-steps 3\\n" 6 4
	"the update reads step 3, before step 4, the oldest the run keeps \\(stream o1, revision-history-steps 3\\)[^\n]*no update was performed"
	"Updated specification")
revision_history_steps(flag_beyond "" 6 4
	"the update reads step 3, before step 4, the oldest the run keeps \\(stream o1, revision-history-steps 3\\)[^\n]*no update was performed"
	"Updated specification" FLAGS --revision-history-steps 3)
# 0 keeps every step.
revision_history_steps(unlimited "set revision-history-steps 0\\n" 6 4
	"${_kept}3 \\}" "no update was performed")

# By default the run keeps 32 steps. Written at step 34, the update takes
# effect at step 35: o1[-32] reads step 3, and o1[-33] step 2, which the run
# no longer keeps.
revision_history_steps(default_within "" 34 32
	"${_kept}3 \\}" "no update was performed")
revision_history_steps(default_beyond "" 34 33
	"the update reads step 2, before step 3, the oldest the run keeps \\(stream o1, revision-history-steps 32\\)[^\n]*no update was performed"
	"Updated specification")
revision_history_steps(default_unlimited "set revision-history-steps 0\\n" 34 33
	"${_kept}2 \\}" "no update was performed")

# A relative read further back than the steps kept, `o1[t-5]` with 3 kept, in
# an update written at step 6: at steps 7 and 8 it reads steps 2 and 3, which
# are gone, so the update is refused as one with a fixed step is, and the
# warning says from which step on the read can be asked. It was accepted, with
# a value nothing gave at step 8. Guarded so, it reads o1[4] = 4 at step 9.
# With 3 back, or with every step kept, nothing is missing; nor is it when the
# running specification itself looks as far back.
function(revision_history_relative name prefix also update pass fail)
	add_multiline_repl_test(revision_history_steps-relative_${name} "${pass}"
		STDIN "${prefix}run 11 steps ${_spec}${also}.\\nF.\\nF.\\nF.\\nF.\\nF.\\n${update}.\\nF.\\nF.\\nF.\\nF.\\nq\\nq\\n"
		FAIL_REGEX "${fail}|Error" REQUIRES bv)
endfunction()
set(_keep_3 "set revision-history-steps 3\\n")
set(_five_back "G(o2[t]:bv[8] = o1[t-5]:bv[8])")
revision_history_relative(beyond "${_keep_3}" "" "${_five_back}"
	"the update reads step [23], before step 4, the oldest the run keeps \\(stream o1, revision-history-steps 3\\)[^\n]*as in \\[t > 1\\] -> [^\n]*no update was performed.*Execution step: 10"
	"Updated specification|o2\\[[0-9]+\\] :=")
revision_history_relative(guarded "${_keep_3}" ""
	"G([t > 1] -> o2[t]:bv[8] = o1[t-5]:bv[8])"
	"o2\\[9\\] := 4\n.*o2\\[10\\] := 5" "no update was performed")
revision_history_relative(within "${_keep_3}" ""
	"G(o2[t]:bv[8] = o1[t-3]:bv[8])"
	"o2\\[7\\] := 4\n.*o2\\[8\\] := 5" "no update was performed")
revision_history_relative(unlimited "set revision-history-steps 0\\n" ""
	"${_five_back}" "o2\\[7\\] := 2\n.*o2\\[8\\] := 3"
	"no update was performed")
revision_history_relative(kept_for_the_running_spec "${_keep_3}"
	" && (G ([t > 4] -> o3[t]:bv[8] = o1[t-5]:bv[8]))" "${_five_back}"
	"o2\\[7\\] := 2\n.*o2\\[8\\] := 3" "no update was performed")

# The same read inside a past operator: the guard stands inside it and names the
# step 2 of the update, where the read falls on step 4. With it O (o1 = 4) holds
# from step 9 on.
set(_once_five_back "G((o2[t]:bv[8] = { 1 }:bv[8]) <-> O(o1[t-5]:bv[8] = { 4 }:bv[8]))")
revision_history_relative(once_beyond "${_keep_3}" "" "${_once_five_back}"
	"guard the read inside the past operator, as in O\\(\\[t >= 2\\] && [^\n]*\n.*no update was performed.*Execution step: 10"
	"Updated specification|o2\\[[0-9]+\\] :=")
# At a fixed step no guard helps: the update is refused by the number of the step.
revision_history_relative(once_fixed "${_keep_3}" ""
	"G((o2[t]:bv[8] = { 1 }:bv[8]) <-> O(o1[-5]:bv[8] = { 4 }:bv[8]))"
	"the update reads step 2, before step 4, the oldest the run keeps \\(stream o1, revision-history-steps 3\\); no update was performed"
	"guard the read|Updated specification|o2\\[[0-9]+\\] :=")
revision_history_relative(once_guarded "${_keep_3}" ""
	"G((o2[t]:bv[8] = { 1 }:bv[8]) <-> O([t >= 2] && o1[t-5]:bv[8] = { 4 }:bv[8]))"
	"o2\\[9\\] := (1|{ 1 })\n.*o2\\[10\\] := (1|{ 1 })"
	"o2\\[[78]\\] := (1|{ 1 })[\r\n]|no update was performed")

# A value the run does not have, whatever the steps it keeps, is named: the
# stream and the step, not a generic memory access. o9 is no stream of the
# run, so the update written at step 2, effective at step 3, reads o9 at step
# 2 from neither the history nor memory. The control reads o1, a stream the
# run has, at the same step: its value, 2, is read and the update is
# performed.
revision_history_steps(unknown_stream_control "" 2 1
	"${_kept}2 \\}" "no update was performed|a value the run does not have")
add_multiline_repl_test(revision_history_steps-unknown_stream_named
	"the update reads o9 at step 2, a value the run does not have[^\n]*no update was performed"
	STDIN "run 4 steps ${_spec}.\\nF.\\nG(o2[t]:bv[8] = o9[-1]:bv[8]).\\nF.\\nq\\nq\\n"
	FAIL_REGEX "invalid memory access|Updated specification|Error"
	REQUIRES bv)

# A past operator of an update reads no step before it, whether the run keeps
# those steps or not: `O (i2 = 1)`, written at step 3, begins at step 4. i2 was 1
# at step 0 and is 0 from step 4 on, so o2 is 0, with 4 steps kept and with 2.
set(_u "(G (u[t] = i1[t]))")
set(_o1 "(G (o1[t]:bv[1] = i2[t]:bv[1]))")
set(_once_i2 "G((o2[t]:bv[1] = 1) <-> O(i2[t]:bv[1] = 1))")
set(_once_inputs "F.\\n1\\nF.\\n0\\nF.\\n0\\n${_once_i2}.\\n0\\nF.\\n0\\nF.\\n0\\n")
add_multiline_repl_test(revision_history_steps-once_asks_for_no_kept_step
	"o2\\[4\\] := 0\n.*o2\\[5\\] := 0"
	STDIN "set revision-history-steps 4\\nrun 6 steps ${_u} && ${_o1}.\\n${_once_inputs}q\\nq\\n"
	FAIL_REGEX "o2\\[[0-9]+\\] := 1|no update was performed|Error"
	REQUIRES ltlsynt bv)
add_multiline_repl_test(revision_history_steps-once_asks_for_no_dropped_step
	"o2\\[4\\] := 0\n.*o2\\[5\\] := 0"
	STDIN "set revision-history-steps 2\\nrun 6 steps ${_u} && ${_o1}.\\n${_once_inputs}q\\nq\\n"
	FAIL_REGEX "o2\\[[0-9]+\\] := 1|no update was performed|Error"
	REQUIRES ltlsynt bv)

# With 2 steps kept and i2 = 1 at step 2, which the run keeps, it is the same.
add_multiline_repl_test(revision_history_steps-once_does_not_see_a_kept_step
	"o2\\[4\\] := 0\n.*o2\\[5\\] := 0"
	STDIN "set revision-history-steps 2\\nrun 6 steps ${_u} && ${_o1}.\\nF.\\n0\\nF.\\n0\\nF.\\n1\\n${_once_i2}.\\n0\\nF.\\n0\\nF.\\n0\\nq\\nq\\n"
	FAIL_REGEX "o2\\[[4-5]\\] := 1|no update was performed|revision reads step|Error"
	REQUIRES ltlsynt bv)

# A past operator of the running specification is carried forward with the
# run. `O (o3 = 1)` holds from step 0 on, where i2 = 1, so the spec asks for
# o2 = 1. With 2 steps kept, an update written at step 4 that adds o5 reads
# the spec's past operator at step 4 although step 0 is gone: the revision
# keeps o2 = 1 and adds o5 = 0, as it does when every step is kept.
set(_o3 "(G (o3[t]:bv[1] = i2[t]:bv[1]))")
set(_o2_once "G((o2[t]:bv[1] = 1) || !O(o3[t]:bv[1] = 1))")
set(_running_once
	"run 6 steps ${_u} && ${_o3} && ${_o2_once}.\\nF.\\n1\\nF.\\n0\\nF.\\n0\\nF.\\n0\\nG(o5[t]:bv[1] = 0).\\n0\\nF.\\n0\\nq\\nq\\n")
set(_running_once_pass
	"Updated specification[^\n]*o2\\[t\\]:bv\\[1\\] = 1 && o5\\[t\\]:bv\\[1\\] = 0[^\n]*\n.*o5\\[5\\] := 0")
add_multiline_repl_test(revision_history_steps-running_once_carried
	"${_running_once_pass}"
	STDIN "set revision-history-steps 2\\n${_running_once}"
	FAIL_REGEX "no update was performed|revision reads step|Error"
	REQUIRES ltlsynt bv)
add_multiline_repl_test(revision_history_steps-running_once_unlimited
	"${_running_once_pass}"
	STDIN "set revision-history-steps 0\\n${_running_once}"
	FAIL_REGEX "no update was performed|revision reads step|Error"
	REQUIRES ltlsynt bv)

# The same for a specification a revision installed, which the data game
# plays from the step it took effect at, step 2: i2 = 1 at step 3 makes
# `O (i2 = 1)` true from then on. With 2 steps kept, an update written at
# step 7 reads it at step 7 although step 3 is gone, and keeps o2 = 1.
add_multiline_repl_test(revision_history_steps-installed_once_carried
	"Updated specification[^\n]*o2\\[t\\]:bv\\[1\\] = 1 && o5\\[t\\]:bv\\[1\\] = 0[^\n]*\n.*o2\\[8\\] := 1\n.*o5\\[8\\] := 0"
	STDIN "set revision-history-steps 2\\nrun 10 steps ${_u} && ${_o1}.\\nF.\\n0\\n${_once_i2}.\\n0\\nF.\\n0\\nF.\\n1\\nF.\\n0\\nF.\\n0\\nF.\\n0\\nG(o5[t]:bv[1] = 0).\\n0\\nF.\\n0\\nF.\\n0\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|revision reads step|Error"
	REQUIRES ltlsynt bv)

# A lookback reads the steps the run keeps, and no others. With 3 steps kept, the
# update written at step 6 takes effect at step 7: `o1[t-3]` is o1[4] = 4 there.
# `o1[t-4]` is o1[3], which the run no longer has, so no update is performed, unless
# a time constraint leaves that step out.
function(revision_history_looks_back name prefix update pass fail)
	set(_inputs "")
	foreach(_i RANGE 2 6)
		string(APPEND _inputs "F.\\n")
	endforeach()
	add_multiline_repl_test(revision_history_steps-looks_back_${name} "${pass}"
		STDIN "${prefix}run 10 steps ${_spec}.\\n${_inputs}${update}.\\nF.\\nF.\\nF.\\nq\\nq\\n"
		FAIL_REGEX "${fail}|Error" REQUIRES bv)
endfunction()
set(_three "set revision-history-steps 3\\n")
revision_history_looks_back(within "${_three}"
	"G (o2[t]:bv[8] = o1[t-3]:bv[8])"
	"o2\\[7\\] := 4\n.*o2\\[8\\] := 5\n.*o2\\[9\\] := 6\n" "no update was performed")
revision_history_looks_back(beyond "${_three}"
	"G (o2[t]:bv[8] = o1[t-4]:bv[8])"
	"the update reads step 3, before step 4, the oldest the run keeps \\(stream o1, revision-history-steps 3\\)[^\n]*no update was performed.*o1\\[9\\] := 9"
	"Updated specification|o2\\[[0-9]")
revision_history_looks_back(beyond_guarded "${_three}"
	"G ([t >= 1] -> o2[t]:bv[8] = o1[t-4]:bv[8])"
	"o2\\[8\\] := 4\n.*o2\\[9\\] := 5\n" "no update was performed")
revision_history_looks_back(beyond_unlimited "set revision-history-steps 0\\n"
	"G (o2[t]:bv[8] = o1[t-4]:bv[8])"
	"o2\\[7\\] := 3\n.*o2\\[8\\] := 4\n.*o2\\[9\\] := 5\n" "no update was performed")

# The running specification looks back 3 steps itself, so the run has those values
# though it keeps 1 step: o4 = 1 0 1 1 0 0 0 0, and o5 is o4 of 3 steps before.
add_multiline_repl_test(revision_history_steps-looks_back_as_far_as_the_run
	"o5\\[5\\] := 1\n.*o5\\[6\\] := 1\n.*o5\\[7\\] := 0\n"
	STDIN "set revision-history-steps 1\\nrun 8 steps G (u[t]:tau = i1[t]:tau) && G (o4[t]:bv[1] = i2[t]:bv[1]) && G ([t > 2] -> o3[t]:bv[1] = o4[t-3]:bv[1])\\nF\\n1\\nF\\n0\\nF\\n1\\nF\\n1\\nG (o5[t]:bv[1] = o4[t-3]:bv[1])\\n0\\nF\\n0\\nF\\n0\\nF\\n0\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|Error" REQUIRES bv)

# A program that takes an order only if it is below o7, which holds itself, this test
# and "o5 is 0 where i2 is 1". The first order says all that and reads o5 three steps
# back, with 1 step kept. Taken, it left all of it out at the next step, and the second
# order, o5 = i2, got in: o5 was 1 at step 4 with i2 = 1.
set(_o7_keeps "o7[t]:tau = o7[-1]:tau && (i1[t]:tau <= o7[-1]:tau ? u[t]:tau = i1[t]:tau : u[t]:tau = 0) && (i2[t]:bv[1] = 1 -> o5[t]:bv[1] = 0)")
set(_first_order "always (o7[t]:tau = o7[-1]:tau && o5[t]:bv[1] = 0 && u[t]:tau <= i1[t]:tau && ((i1[t]:tau <= o7[-1]:tau && u[t]:tau = i1[t]:tau && o6[t]:bv[1] = o5[t-3]:bv[1]) || (!(i1[t]:tau <= o7[-1]:tau) && u[t]:tau = 0 && o6[t]:bv[1] != o5[t-3]:bv[1])))")
add_multiline_repl_test(revision_history_steps-kept_rule_holds_after_a_forgotten_step
	"no update was performed.*o5\\[4\\] := 0\n.*o5\\[5\\] := 0\n"
	STDIN "set revision-history-steps 1\\nrun 6 steps G (o7[t]:tau = { always (${_o7_keeps}) }:tau) && G (i1[t]:tau <= o7[t]:tau ? u[t]:tau = i1[t]:tau : u[t]:tau = 0) && G (i2[t]:bv[1] = 1 ? o5[t]:bv[1] = 0 : o5[t]:bv[1] = 1)\\nF\\n0\\nF\\n0\\n${_first_order}\\n0\\nalways (o5[t]:bv[1] = i2[t]:bv[1] && u[t]:tau = i1[t]:tau)\\n0\\nF\\n1\\nF\\n1\\nq\\nq\\n"
	FAIL_REGEX "o5\\[[45]\\] := 1|Error" REQUIRES bv)

# A lookback under a past operator that a kept step settles. o1 is 6 at step 6, which the
# first step of the update names, so the once below holds from step 7 on, whatever o1 was
# at step 3, which the run no longer has. With 60 in place of 6 it depends on that step,
# and no update is performed.
revision_history_looks_back(settled_by_a_kept_step "${_three}"
	"G (o2[t]:bv[8] = o1[t]:bv[8] && O (o1[t-1]:bv[8] = {6}:bv[8] || o1[t-4]:bv[8] = {1}:bv[8]))"
	"o2\\[7\\] := 7\n.*o2\\[8\\] := 8\n.*o2\\[9\\] := 9\n" "no update was performed")
revision_history_looks_back(not_settled_by_a_kept_step "${_three}"
	"G (o2[t]:bv[8] = o1[t]:bv[8] && O (o1[t-1]:bv[8] = {60}:bv[8] || o1[t-4]:bv[8] = {1}:bv[8]))"
	"no update was performed.*o1\\[9\\] := 9" "Updated specification|o2\\[[789]\\] :=")

# A stream has no value before the update that brought it. o9 is there from step 3 on,
# and the update that takes effect at step 4 reads it at step 1. Its whole clause was left
# out at the steps before step 6, o6 = 1 with it, without a message.
set(_o9_from_3 "run 7 steps G (u[t]:tau = i1[t]:tau) && G (o4[t]:bv[1] = i2[t]:bv[1])\\nF\\n1\\nF\\n1\\nG (o9[t]:bv[1] = 1)\\n1\\n")
set(_then_f "\\n1\\nF\\n1\\nF\\n1\\nF\\n1\\nq\\nq\\n")
set(_reads_o9 "(o6[t]:bv[1] = 1 && o3[t]:bv[1] = 1 && o9[t-3]:bv[1] = 1) || (o6[t]:bv[1] = 1 && o3[t]:bv[1] = 0 && o9[t-3]:bv[1] != 1)")
add_multiline_repl_test(revision_history_steps-before_the_run_had_the_stream
	"reads a step that does not exist[^\n]*no update was performed"
	STDIN "${_o9_from_3}G (${_reads_o9})${_then_f}"
	FAIL_REGEX "o6\\[[0-9]|Error" REQUIRES bv)
add_multiline_repl_test(revision_history_steps-from_the_step_the_run_had_the_stream
	"o6\\[6\\] := 1\n"
	STDIN "${_o9_from_3}G ([t >= 2] -> (${_reads_o9}))${_then_f}"
	FAIL_REGEX "no update was performed|o6\\[6\\] := 0|Error" REQUIRES bv)

# A stream that an update took out of the run and a later one brings back has the values
# the run played before. i2 is 1 at step 1, no rule reads it at the steps 2 and 3, and o3
# is i2 five steps ago from step 6 on, or it is not.
foreach(_reads "=|1" "!=|0")
	string(REPLACE "|" ";" _reads "${_reads}")
	list(GET _reads 0 _op)
	list(GET _reads 1 _o3)
	add_multiline_repl_test(revision_history_steps-stream_that_came_back_${_o3}
		"o3\\[6\\] := ${_o3}\n"
		STDIN "run 9 steps G (u[t]:tau = i1[t]:tau) && G (o8[t]:bv[1] = i2[t]:bv[1])\\nF\\n1\\n{ G (o8[t]:bv[1] = 0 && o9[t]:bv[1] = 0) }:tau | { G (o8[t]:bv[1] = 0 && o9[t]:bv[1] = 1) }:tau\\n1\\nF\\nG (o7[t]:bv[1] = i2[t]:bv[1])\\nF\\n0\\nG (([t = 0] || [t > 2]) -> o3[t]:bv[1] ${_op} i2[t-5]:bv[1])\\n0\\nF\\n0\\nF\\n0\\nF\\n0\\nq\\nq\\n"
		FAIL_REGEX "no update was performed|Error" REQUIRES bv ltlsynt)
endforeach()

# A past operator that the values played settle leaves an update that reads a step the
# run no longer keeps, as the same update without it does.
revision_history_looks_back(beside_a_settled_past_operator "${_three}"
	"G (o2[t]:bv[8] = o1[t-4]:bv[8] && O (o1[-1]:bv[8] = {6}:bv[8]))"
	"no update was performed.*o1\\[9\\] := 9" "Updated specification|o2\\[[789]\\] :=")

# Known fault: a past operator of an update that is taken sees the steps that the
# run played before the update. It begins at step 0 of the update.
tau_repl_open(
	revision_history_steps-once_asks_for_no_kept_step
	revision_history_steps-once_asks_for_no_dropped_step
	revision_history_steps-once_does_not_see_a_kept_step)
