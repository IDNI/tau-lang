#
# A run keeps the last steps it played, as many as the option
# revision-history-steps says (32 by default, 0 for every step). An update
# reads a played step through a negative position, `o1[-k]` the value of o1
# k steps before the step the update takes effect at. When that step is
# older than the steps the run keeps, the update reads a value the run does
# not have, and no update is performed. The run carries the past operators of
# its running specification forward step by step, so a revision reads them
# whatever steps the run dropped. A past operator of the update reads a step
# the run dropped as unknown: when its value depends on that step, no update
# is performed, and the revision says so.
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
	"the update reads step 2, before step 4, the oldest the run keeps \\(stream o1, revision-history-steps 3\\)[^\n]*as in \\[t > 1\\] -> [^\n]*no update was performed.*Execution step: 10"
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

# The data game reads the steps before an update into its past operators:
# `O (i2 = 1)` written at step 3 reads i2 at steps 0 to 3. With 4 steps kept
# it reads them, i2 was 1 at step 0, and o2 is 1 from step 4 on. With 2 steps
# kept, step 0 is gone and steps 2 and 3 leave the value open: the revision
# says so, and no update is performed.
set(_u "(G (u[t] = i1[t]))")
set(_o1 "(G (o1[t]:bv[1] = i2[t]:bv[1]))")
set(_once_i2 "G((o2[t]:bv[1] = 1) <-> O(i2[t]:bv[1] = 1))")
set(_once_inputs "F.\\n1\\nF.\\n0\\nF.\\n0\\n${_once_i2}.\\n0\\nF.\\n0\\nF.\\n0\\n")
add_multiline_repl_test(revision_history_steps-once_within
	"o2\\[4\\] := 1\n.*o2\\[5\\] := 1"
	STDIN "set revision-history-steps 4\\nrun 6 steps ${_u} && ${_o1}.\\n${_once_inputs}q\\nq\\n"
	FAIL_REGEX "o2\\[[0-9]+\\] := 0|no update was performed|Error"
	REQUIRES ltlsynt bv)
add_multiline_repl_test(revision_history_steps-once_beyond
	"the revision reads step 0, before step 2, the oldest the run keeps \\(stream i2, revision-history-steps 2\\)[^\n]*\n.*no update was performed"
	STDIN "set revision-history-steps 2\\nrun 6 steps ${_u} && ${_o1}.\\n${_once_inputs}q\\nq\\n"
	FAIL_REGEX "Updated specification|Error"
	REQUIRES ltlsynt bv)

# With 2 steps kept, i2 = 1 at step 2, which the run keeps, settles `O (i2 =
# 1)` whatever i2 was at steps 0 and 1: the update is performed.
add_multiline_repl_test(revision_history_steps-once_settled
	"o2\\[4\\] := 1\n.*o2\\[5\\] := 1"
	STDIN "set revision-history-steps 2\\nrun 6 steps ${_u} && ${_o1}.\\nF.\\n0\\nF.\\n0\\nF.\\n1\\n${_once_i2}.\\n0\\nF.\\n0\\nF.\\n0\\nq\\nq\\n"
	FAIL_REGEX "o2\\[[4-5]\\] := 0|no update was performed|revision reads step|Error"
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
