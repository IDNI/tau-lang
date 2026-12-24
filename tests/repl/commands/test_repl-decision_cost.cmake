#
# Questions whose answer is short to see and whose decision must not follow
# the values of the streams, the steps of the run or the pairs of the values
# compared. While a decision did so, some of them ran past 20 seconds, out of
# memory or without an end; the others guard the answer. TIMEOUT guards the time
# of an optimized build.
#

include(add_repl_test)

set(_cost_fail "UNKNOWN|rror|limit reached")

# A stream of n bits cannot grow for ever: it passes its 2^n values at most
# once. Decided step by step, that is one normalization and one implication for
# each of the 65536 values.
set(_grows "o1[t]:bv[16] > o1[t-1]:bv[16]")
set(_stops "o1[t]:bv[16] <= o1[t-1]:bv[16]")
add_repl_test(decision_cost-valid_no_endless_growth
	"valid F ([t > 0] && ${_stops})" ": T"
	FAIL_REGEX "${_cost_fail}" TIMEOUT 20)
# a stream that stays where it is never falls
add_repl_test(decision_cost-valid_not_every_stream_falls
	"valid F ([t > 0] && o1[t]:bv[16] < o1[t-1]:bv[16])" ": F"
	FAIL_REGEX "${_cost_fail}" TIMEOUT 20)
# The same as a constant of type tau. No program keeps o1 growing, so the
# constant is 0 and nothing is below it; every program stops growing, so the
# other one is 1 and nothing is above it.
add_repl_test(decision_cost-solve_below_endless_growth
	"solve x:tau != 0 && x < {G ([t > 0] -> ${_grows})}:tau" "no solution"
	FAIL_REGEX "${_cost_fail}" TIMEOUT 20)
add_repl_test(decision_cost-solve_above_its_complement
	"solve x:tau != 1 && x > {F ([t > 0] && ${_stops})}:tau" "no solution"
	FAIL_REGEX "${_cost_fail}" TIMEOUT 20)
# a stream may stay where it is, and one that always does is a smaller set
add_repl_test(decision_cost-solve_below_a_stream_that_never_falls
	"solve x:tau != 0 && x < {G ([t > 0] -> o1[t]:bv[16] >= o1[t-1]:bv[16])}:tau"
	"x := " FAIL_REGEX "${_cost_fail}|no solution" TIMEOUT 20)
# a far fixed step beside growth: the steps before it do not help
add_repl_test(decision_cost-valid_no_growth_past_a_far_step
	"valid F (([t > 0] && ${_stops}) || o2[300]:sbf = 0)" ": T"
	FAIL_REGEX "${_cost_fail}" TIMEOUT 20)

# A rule that starts at a far step and reads back. Its negation is one event, a
# change at step 400 or later, which many streams have; followed step by step, it
# carried a flag through each of the 400 steps.
add_repl_test(decision_cost-valid_not_constant_from_a_far_step
	"valid G ([t >= 400] -> o1[t]:sbf = o1[t-1]:sbf)" ": F"
	FAIL_REGEX "${_cost_fail}" TIMEOUT 20)
add_repl_test(decision_cost-solve_below_constant_from_a_far_step
	"solve x:tau != 0 && x < {G ([t >= 400] -> o1[t]:sbf = o1[t-1]:sbf)}:tau"
	"x := " FAIL_REGEX "${_cost_fail}|no solution" TIMEOUT 20)

# Every step takes a nonzero part of the value before, which a set of programs
# always has (the algebra is atomless). The value of step n is an intersection
# of about n sets that share no output, all but one known from the step before.
add_repl_test(decision_cost-run_shrinking_tau_value
	"run 48 steps G (o1[t]:tau != 0 && ([t > 0] -> o1[t]:tau < o1[t-1]:tau))"
	"o1\\[47\\] := " FAIL_REGEX "${_cost_fail}|not executable"
	TIMEOUT 60 ENV TAU_LTL_SELF_CHECK_STEPS=0)

# Each value takes a nonzero part of the next and leaves one, which an atomless
# algebra always allows. The values tried are intersections with more and more
# complements that share an output. The names decide which variable is solved
# for first, and with it how many complements meet.
foreach(_name abcdef fedcba xyzuvw)
	string(REGEX MATCHALL "[a-z]" _chain "${_name}")
	set(_system "")
	set(_below "")
	foreach(_v ${_chain})
		string(APPEND _system "${_v}:tau != 0 && ")
		if(_below)
			string(APPEND _system "${_below} < ${_v} && ")
		endif()
		set(_below "${_v}")
	endforeach()
	add_repl_test(decision_cost-solve_chain_${_name}
		"solve ${_system}${_below} < {G o1[t]:sbf = 0}:tau" "${_below} := "
		FAIL_REGEX "${_cost_fail}|no solution" TIMEOUT 20)
endforeach()
# A program may write 0 for ever on one input path and not on another, so it is
# in neither set; a value before step 0 is chosen before any input is read.
add_repl_test(decision_cost-complements_on_two_paths
	"valid {G o1[t]:sbf = 0}:tau' & {F o1[t]:sbf != 0}:tau' = 0" ": F"
	FAIL_REGEX "${_cost_fail}" TIMEOUT 20)
add_repl_test(decision_cost-complements_before_the_start
	"valid {o1[-1]:sbf = 0}:tau' & {o1[-1]:sbf != 0}:tau' = 0" ": T"
	FAIL_REGEX "${_cost_fail}" TIMEOUT 20)
# `o1[t-1]` at step 0 is that value, so whatever it is, a program is in one of the
# two sets
add_repl_test(decision_cost-complements_that_read_one_past_value
	"valid {G ([t < 1] -> o1[t-1]:sbf = 0)}:tau' & {G ([t < 1] -> o1[t-1]:sbf != 0)}:tau' = 0"
	": T" FAIL_REGEX "${_cost_fail}" TIMEOUT 20)
# the values before step 0 of two streams are chosen apart
add_repl_test(decision_cost-complements_that_read_two_past_values
	"valid {G ([t < 1] -> o1[t-1]:sbf = 0)}:tau' & {G ([t < 1] -> o2[t-1]:sbf = 0)}:tau' = 0"
	": F" FAIL_REGEX "${_cost_fail}" TIMEOUT 20)
# a first output that repeats the value before step 0 cannot follow an input, so it
# is 0 on every input path or on none
add_repl_test(decision_cost-complements_beside_a_rule_that_reads_back
	"valid {G ([t < 1] -> o1[t]:sbf = o1[t-1]:sbf)}:tau & {o1[0]:sbf = 0}:tau' & {o1[0]:sbf != 0}:tau' = 0"
	": T" FAIL_REGEX "${_cost_fail}" TIMEOUT 20)
# so is a free constant, also one in braces: it is below 0 or it is not
add_repl_test(decision_cost-complements_of_a_free_constant
	"valid { {c}:qlt < {0}:qlt }:tau' & { {c}:qlt >= {0}:qlt }:tau' = 0" ": T"
	FAIL_REGEX "${_cost_fail}" TIMEOUT 20)

# Ten sets that no program has to be in. As one game the ten had no answer after
# 20 seconds and 584 MB.
add_repl_test(decision_cost-ten_complements
	"valid {always o2[t]:tau = 1}:tau' & {always o2[t]:tau = 0}:tau' & {sometimes o2[t]:tau = 0}:tau' & {sometimes o2[t]:tau = 1}:tau' & {always o1[t]:sbf = 1}:tau' & {sometimes o1[t]:sbf = 1}:tau' & {always (o1[t]:sbf = 0 && o2[t]:tau = 0)}:tau' & {always o3[t]:sbf = 1}:tau' & {sometimes o3[t]:sbf = 1}:tau' & {always (o1[t]:sbf = 0 && o3[t]:sbf = 0)}:tau' = 0"
	": F" FAIL_REGEX "${_cost_fail}|out of memory" TIMEOUT 20
	FLAGS --memory-limit 1000)

# Whatever o1 was before step 0, a stream of ones that ever differs from its
# value before does so at step 0 or nowhere. Where a read back at step 0 is a
# value of the past, no program is outside both sets, though each alone can be
# left: with a past of 0 the first, with one of 1 the second. Where such a read
# says nothing, the first alone cannot be left.
add_repl_test(decision_cost-complements_that_share_the_past
	"valid {always o1[t]:bv[1] = 1}:tau & {always o1[t]:bv[1] = o1[t-1]:bv[1]}:tau' & {sometimes o1[t]:bv[1] != o1[t-1]:bv[1]}:tau' = 0"
	": T" FAIL_REGEX "${_cost_fail}" TIMEOUT 20)

# A value compared with the one 80 steps before. The game holds 81 values, and
# whether a type has so many different ones is read off its size.
foreach(_type sbf bv[8])
	string(REGEX REPLACE "[^a-z0-9]" "" _name "${_type}")
	add_repl_test(decision_cost-lookback_80_${_name}
		"realizable G ([t >= 80] -> o1[t]:${_type} = o1[t-80]:${_type})"
		": T" FAIL_REGEX "${_cost_fail}" TIMEOUT 20
		ENV TAU_LTL_SELF_CHECK_STEPS=0)
endforeach()
