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
