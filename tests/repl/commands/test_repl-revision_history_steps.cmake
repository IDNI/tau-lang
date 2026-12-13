#
# A run keeps the last steps it played, as many as the option
# revision-history-steps says (32 by default, 0 for every step). An update
# reads a played step through a negative position, `o1[-k]` the value of o1
# k steps before the step the update takes effect at. When that step is
# older than the steps the run keeps, the update reads a value the run does
# not have, and no update is performed. A revision whose past operators read
# a step the run no longer keeps is not performed either, and says so.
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

# o1 counts the steps, o1 = 4 at step 4. Step 0 reads no input, as o1 looks
# back one step, so <at> - 1 inputs come before the update, which is written
# at step <at> and takes effect at the next step: its `o1[-k]` reads step
# <at> + 1 - k.
set(_spec "(G (u[t] = i1[t])) && (G (o1[t]:bv[8] = o1[t-1]:bv[8] + { 1 }:bv[8]))")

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
	"the update reads step 3, before step 4, the oldest the run keeps[^\n]*no update was performed"
	"Updated specification")
revision_history_steps(flag_beyond "" 6 4
	"the update reads step 3, before step 4, the oldest the run keeps[^\n]*no update was performed"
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
	"the update reads step 2, before step 3, the oldest the run keeps[^\n]*no update was performed"
	"Updated specification")
revision_history_steps(default_unlimited "set revision-history-steps 0\\n" 34 33
	"${_kept}2 \\}" "no update was performed")

# The data game reads the steps before an update into its past operators:
# `O (i2 = 1)` written at step 3 reads i2 at steps 0 to 3. With 4 steps kept
# it reads them, i2 was 1 at step 0, and o2 is 1 from step 4 on. With 2 steps
# kept, step 0 is gone: the revision says so, and no update is performed.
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
	"the revision reads step 0, before step 2, the oldest the run keeps[^\n]*\n.*no update was performed"
	STDIN "set revision-history-steps 2\\nrun 6 steps ${_u} && ${_o1}.\\n${_once_inputs}q\\nq\\n"
	FAIL_REGEX "Updated specification|Error"
	REQUIRES ltlsynt bv)
