# run: a step asks only for the inputs that can still matter
include(add_repl_test)

set(_bad "Error|Assertion|Segmentation fault|terminate called")

# o2[0] = 1 is played, so the clause at step 1 holds whatever i1[1] is. The
# steps after it did not ask; step 1 did, since the unrolling of the time
# constraint names it as the fixed position i1[1].
add_repl_test(run_asked_inputs-first_step_of_a_time_constraint
	"run 3 steps always ([t >= 1] -> (i1[t]:bv[1] = o1[t-1]:bv[1] || o2[t-1]:bv[1] = 1))"
	"o2\\[0\\] := 1.*o2\\[1\\] := 1.*o2\\[2\\] := 1"
	FAIL_REGEX "i1\\[[0-9]+\\]( : bv\\[1\\])? := |${_bad}" REQUIRES bv)
add_repl_test(run_asked_inputs-first_step_of_a_later_time_constraint
	"run 4 steps always ([t >= 2] -> (i1[t]:sbf = 0 || o2[t-1]:sbf = 1))"
	"o2\\[1\\] := 1.*o2\\[3\\] := 1"
	FAIL_REGEX "i1\\[[0-9]+\\]( : sbf)? := |${_bad}" REQUIRES sbf)
# CONTROL: a fixed position a later step reads is asked at its own step, where
# the step formula does not hold it: o1 is free until step 3.
add_raw_repl_test(run_asked_inputs-control_fixed_position_read_later
	"printf 'run 4 steps always ([t > 2] -> o1[t]:bv[2] = i1[1]:bv[2])\\n3\\n' | ${TAU_RUN}"
	"i1\\[1\\] : bv\\[2\\] := 3.*o1\\[3\\] := 3"
	FAIL_REGEX "${_bad}" REQUIRES bv)
# CONTROL: where the played values do not settle the clause, step 1 asks.
add_raw_repl_test(run_asked_inputs-control_first_step_that_reads
	"printf 'run 3 steps always ([t >= 1] -> o1[t]:bv[2] = i1[t]:bv[2])\\n3\\n2\\n' | ${TAU_RUN}"
	"o1\\[1\\] := 3.*o1\\[2\\] := 2"
	FAIL_REGEX "${_bad}" REQUIRES bv)
# A goal beside a set that changes: the run is a game over the cells of the
# sets. An input read under [t > 0] has no line for step 0 there either: the
# first two values are those of step 1.
add_raw_repl_test(run_asked_inputs-cells_of_sets_under_a_guard
	"printf 'run 3 steps o1[0]:sbf = 0 && (always ([t > 0] -> o1[t]:sbf = (o1[t-1]:sbf | i1[t]:sbf) & i2[t]:sbf%s)) && (always sometimes o4[t]:bv[1] = 1)\\na\\n0\\nb\\n0\\n' \"'\" | ${TAU_RUN}"
	"o1\\[1\\] := a[\r\n].*o1\\[2\\] := (a [|] b|b [|] a)[\r\n]"
	FAIL_REGEX "i[12]\\[0\\]|${_bad}" REQUIRES sbf bv)
# The input of another type beside the set is asked from step 1 on, too.
add_raw_repl_test(run_asked_inputs-value_beside_cells_of_sets
	"printf 'run 2 steps (always ([t > 0] -> o1[t]:bv[2] = i1[t]:bv[2] && (o5[t]:sbf & i6[t]:sbf) = o5[t-1]:sbf & i6[t]:sbf)) && (always sometimes o4[t]:bv[1] = 1)\\n2\\na\\n' | ${TAU_RUN}"
	"i6\\[1\\] : sbf := a.*o1\\[1\\] := 2"
	FAIL_REGEX "i[16]\\[0\\]|${_bad}" REQUIRES sbf bv)
