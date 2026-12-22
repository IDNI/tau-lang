include(add_repl_test)

#
# A named point is the uninterpreted constant of its name (`c` or `{c}:qlt`
# on a qlt stream is `<:c>:qlt`), one value in the whole run. So an input of
# a run that gives a point by name, and an `output-prefer` value that does,
# read the value the run has chosen for that constant; nothing is chosen
# for them. An input that names a point the run cannot read (a name it has
# with another type, or no constant of that name) is refused and asked for
# again. A preference that does is dropped with a warning, once, and never
# changes a verdict or whether a step runs.
#
# On the tip before, a named input point reached the qlt solver as a point
# without a value ("UNKNOWN: the qlt point solver could not decide the
# system: a constant is not one rational", then no solution), was copied
# to an output as the name itself (`o1[0] := c`), or was taken although the
# run had the name as an sbf constant. A preference that named a point was
# dropped without a word. Each case below fails there, except the ones
# marked as controls, which guard what a preference must not change.
#

set(_point_fail "UNKNOWN|Error|Assertion|Segmentation|terminate called")
set(_crash "Assertion|Segmentation|terminate called")

# The input reads the value the specification gave c (7), which is at
# least 5, so o1 is 2.
add_multiline_repl_test(qlt_named_input-reads_the_chosen_value
	"o1\\[0\\] := 2[\r\n]"
	STDIN "disable benchmarks\\nrun 1 steps G ((i1[t]:qlt < {5}:qlt -> o1[t]:qlt = {1}:qlt) && (i1[t]:qlt >= {5}:qlt -> o1[t]:qlt = {2}:qlt) && <:c>:qlt = {7}:qlt).\\n{c}:qlt\\nq\\n"
	FAIL_REGEX "${_point_fail}|no solution|o1\\[0\\] := c" REQUIRES qlt)

# The input is c, which the specification gives the value 7, so o1 is
# above 7.
add_multiline_repl_test(qlt_named_input-a_bound_reads_the_chosen_value
	"o1\\[0\\] := [0-9]"
	STDIN "disable benchmarks\\nrun 1 steps G (o1[t]:qlt > i1[t]:qlt && <:c>:qlt = {7}:qlt).\\n{c}:qlt\\nq\\n"
	FAIL_REGEX "${_point_fail}|no solution|o1\\[0\\] := c|o1\\[0\\] := -|o1\\[0\\] := [0-7][\r\n]"
	REQUIRES qlt)

# Both spellings of the point read the run's value at every step.
add_multiline_repl_test(qlt_named_input-copies_the_chosen_value
	"o1\\[0\\] := 3[\r\n].*o1\\[1\\] := 3[\r\n]"
	STDIN "disable benchmarks\\nrun 2 steps G (o1[t]:qlt = i1[t]:qlt && <:c>:qlt = {3}:qlt).\\n{c}:qlt\\nc\\nq\\n"
	FAIL_REGEX "${_point_fail}|o1\\[[01]\\] := c" REQUIRES qlt)

# A step that reads the input at a later step reads the run's value too.
# Every statement starts at step 0, so the read is written forward: the
# delay reads it back from step 1 on.
add_multiline_repl_test(qlt_named_input-a_lookback_reads_the_chosen_value
	"o1\\[1\\] := 3[\r\n]"
	STDIN "disable benchmarks\\nrun 2 steps G (o1[t+1]:qlt = i1[t]:qlt && <:c>:qlt = {3}:qlt).\\nc\\n{1/2}:qlt\\nq\\n"
	FAIL_REGEX "${_point_fail}|o1\\[1\\] := c" REQUIRES qlt)

# A run whose specification the data game decides (a liveness part on o2)
# compares the input with the run's value of c.
add_multiline_repl_test(qlt_named_input-the_data_game_reads_the_chosen_value
	"o1\\[0\\] := 1[\r\n].*o1\\[1\\] := 3[\r\n]"
	STDIN "disable benchmarks\\nrun 2 steps G (o1[t]:qlt >= i1[t]:qlt && o1[t]:qlt <= i1[t]:qlt) && G F (o2[t]:qlt > {5}:qlt) && <:c>:qlt = {3}:qlt.\\n{1}:qlt\\nc\\nq\\n"
	FAIL_REGEX "${_point_fail}|no solution|cannot compare|o1\\[1\\] := c" REQUIRES qlt ltlsynt)

# A tau input of the same step that names <:c>:qlt reads the same value as
# the qlt input c.
add_multiline_repl_test(qlt_named_input-a_tau_input_reads_the_same_value
	"o1\\[0\\] := (T|\\{ 1 \\}:qlt < \\{ 2 \\}:qlt)[\r\n].*o2\\[0\\] := 1[\r\n]"
	STDIN "disable benchmarks\\nrun 1 steps G (o1[t]:tau = i1[t]:tau && o2[t]:qlt = i2[t]:qlt && <:c>:qlt = {1}:qlt).\\n<:c>:qlt < {2}:qlt\\nc\\nq\\n"
	FAIL_REGEX "${_point_fail}|o[12]\\[0\\] := <:c>|o[12]\\[0\\] := c[\r\n]"
	REQUIRES qlt)

# A name the run has no constant of is refused and asked for again; the
# run chooses nothing for it.
add_multiline_repl_test(qlt_named_input-a_new_name_is_refused
	"no uninterpreted constant of the run.*o1\\[0\\] := 2[\r\n]"
	STDIN "disable benchmarks\\nrun 1 steps G (o1[t]:qlt = i1[t]:qlt).\\nc\\n2\\nq\\n"
	FAIL_REGEX "UNKNOWN|o1\\[0\\] := c|<:c>:qlt := |Syntax Error|${_crash}"
	REQUIRES qlt)

# The run has c as an sbf constant: the qlt input c is refused and asked
# for again, and the next value is read.
add_multiline_repl_test(qlt_named_input-another_type_is_refused
	"another type.*o1\\[0\\] := 2[\r\n]"
	STDIN "disable benchmarks\\nrun 1 steps G (o1[t]:qlt = i1[t]:qlt && <:c>:sbf = 1).\\nc\\n2\\nq\\n"
	FAIL_REGEX "UNKNOWN|o1\\[0\\] := c|Syntax Error|${_crash}"
	REQUIRES qlt sbf)

# output-prefer: a preferred name is the point the run has for it. Without
# the preference these runs give 9 at every step.
add_repl_test(qlt_named_prefer-the_chosen_value
	"disable benchmarks. run 2 steps G (o1[t]:qlt < {10}:qlt && <:c>:qlt = {7}:qlt)."
	"o1\\[0\\] := 7[\r\n].*o1\\[1\\] := 7[\r\n]"
	FLAGS --output-prefer o1=c
	FAIL_REGEX "${_point_fail}|o1\\[[01]\\] := 9" REQUIRES qlt)

# A preference reads only a value the run has. Where the run has none, it
# is dropped with a warning, once in the run, and the run goes on; the
# specification leaves o1 one value, 4. The warning and the outputs may
# print in either order.
set(_dropped "names a point the run cannot read; the preference is dropped")
set(_w "${_dropped}.*no uninterpreted constant of the run")
set(_x "o1\\[1\\] := 4[\r\n]")
add_repl_test(qlt_named_prefer-a_new_name_is_dropped
	"disable benchmarks. run 2 steps G (o1[t]:qlt >= {4}:qlt && o1[t]:qlt <= {4}:qlt)."
	"(${_w}.*${_x}|${_x}.*${_w})"
	FLAGS --output-prefer o1=c
	FAIL_REGEX "UNKNOWN|<:c>:qlt := |o1\\[[01]\\] := [^4]|${_dropped}.*${_dropped}|${_crash}"
	REQUIRES qlt)
set(_w "${_dropped}.*another type")
set(_x "o1\\[0\\] := 4[\r\n]")
add_repl_test(qlt_named_prefer-another_type_is_dropped
	"disable benchmarks. run 1 steps G (o1[t]:qlt >= {4}:qlt && o1[t]:qlt <= {4}:qlt && <:c>:sbf = 1)."
	"(${_w}.*${_x}|${_x}.*${_w})"
	FLAGS --output-prefer o1=c
	FAIL_REGEX "UNKNOWN|o1\\[0\\] := [^4]|${_crash}" REQUIRES qlt sbf)

# The preference reads c once an update has given the run a value for it:
# at step 0 it is dropped, at step 1 o1 takes the value 5. The update is
# performed as without the preference.
add_multiline_repl_test(qlt_named_prefer-read_after_an_update_gives_it
	"<:c>:qlt := \\{ 5 \\}:qlt.*o1\\[1\\] := 5[\r\n].*o2\\[1\\] := 5[\r\n]"
	STDIN "disable benchmarks\\nrun 2 steps G(u[t] = i1[t] && o1[t]:qlt < {10}:qlt)\\nG(o2[t]:qlt = <:c>:qlt && <:c>:qlt = {5}:qlt).\\nF.\\nq\\n"
	FLAGS --output-prefer o1=c
	FAIL_REGEX "UNKNOWN|no update was performed|${_crash}" REQUIRES qlt)

# Controls (pass on the tip before too): a preference changes no verdict
# and no step that runs.
# The step cannot keep o1 = 7, so the preference is dropped.
add_repl_test(qlt_named_prefer-a_point_the_step_cannot_keep
	"disable benchmarks. run 1 steps G (o1[t]:qlt >= {11}:qlt && o1[t]:qlt <= {11}:qlt && <:c>:qlt = {7}:qlt)."
	"o1\\[0\\] := 11[\r\n]"
	FLAGS --output-prefer o1=c
	FAIL_REGEX "${_point_fail}|no solution" REQUIRES qlt)
# Normalization folds c out of the specification, so the run has no value
# for it: the step runs without the preference.
add_repl_test(qlt_named_prefer-a_folded_name_leaves_the_step
	"disable benchmarks. run 1 steps G (o1[t]:qlt >= {4}:qlt && o1[t]:qlt <= {4}:qlt && (<:c>:qlt = {1}:qlt || <:c>:qlt != {1}:qlt))."
	"o1\\[0\\] := 4[\r\n]"
	FLAGS --output-prefer o1=c
	FAIL_REGEX "UNKNOWN|${_crash}" REQUIRES qlt)
# realizable keeps its verdict whatever the preferred name: folded out of
# the specification, a constant of another type, or no constant at all.
# Its self-check runs the program with the preference and prints nothing
# of it.
set(_verdict_fail "UNKNOWN|contradicts itself|report this as a bug|<:c>:qlt := |dropped|${_crash}")
add_repl_test(qlt_named_prefer-realizable_with_a_folded_name
	"realizable G (o1[t]:qlt > i1[t]:qlt && (<:c>:qlt = {1}:qlt || <:c>:qlt != {1}:qlt))."
	"%1: T[\r\n]"
	FLAGS --output-prefer o1=c
	FAIL_REGEX "${_verdict_fail}" REQUIRES qlt)
add_repl_test(qlt_named_prefer-realizable_with_another_type
	"realizable G (o1[t]:qlt > i1[t]:qlt && <:c>:sbf = 1)."
	"%1: T[\r\n]"
	FLAGS --output-prefer o1=c
	FAIL_REGEX "${_verdict_fail}" REQUIRES qlt sbf)
add_repl_test(qlt_named_prefer-realizable_with_a_new_name
	"realizable G (o1[t]:qlt > i1[t]:qlt)."
	"%1: T[\r\n]"
	FLAGS --output-prefer o1=c
	FAIL_REGEX "${_verdict_fail}|chosen now" REQUIRES qlt)
