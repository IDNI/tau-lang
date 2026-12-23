#
# A sometimes clause whose body reads a stream at a fixed step after a step
# the body is asked at. `sat F([t > 1] && o1[t-2]:bv[1] = i1[5]:bv[1] && [t < 4])`
# is T: with o1[0] = 0 and o1[1] = 1 one of the instances at t = 2 and t = 3
# holds whatever i1[5] is. The flag that replaces the sometimes had to drop at
# the step of its witness, before step 5, so it had to predict i1[5], and sat
# answered F while realizable answered T. Every statement starts at step 0,
# so a read two steps back is covered by [t > 1], which asks the body at the
# steps the old start at the deepest lookback asked it at.
#

# Crashes, assertions and UNKNOWN fail a case besides the default words.
set(_sat_fixed_future_fail
	"${TAU_REPL_DEFAULT_FAIL_REGEX}|ssertion|terminate called|Segmentation|Aborted|UNKNOWN")

function(add_sat_fixed_future_test name cmd verdict)
	add_repl_test(sat_fixed_future_input-${name} "${cmd}" "%1: ${verdict}[\r\n]"
		NO_TRACE FAIL_REGEX "${_sat_fixed_future_fail}" ${ARGN})
endfunction()

# Devel answered F to each of these.
add_sat_fixed_future_test(lookback_two_input_five
	"sat F([t > 1] && o1[t-2]:bv[1] = i1[5]:bv[1] && [t < 4])" T)
# A negated always that reads two steps back, F(o1[t-2] = i1[5] && [t < 4])
# in negation normal form, is refused, never decided: on a trace where o1[0]
# and o1[1] both differ from i1[5], the value chosen for o1[t-2] = i1[5] at
# step 0 or 1 decides whether the formula holds there. sat names the reads.
add_repl_test(sat_fixed_future_input-not_G_lookback_two_input_five
	"sat !G(o1[t-2]:bv[1] != i1[5]:bv[1] || [t >= 4])"
	"o1\\[t-2\\][^ ]* at step 0.*reads? before step 0"
	NO_TRACE FAIL_REGEX "%1: (T|F)|ssertion|terminate called|Segmentation|Aborted|UNKNOWN")
add_sat_fixed_future_test(sometimes_lookback_two_input_five
	"sat sometimes ([t > 1] && o1[t-2]:bv[1] = i1[5]:bv[1] && [t < 4])" T)
add_sat_fixed_future_test(two_steps_input_five
	"sat F(o1[t]:bv[1] = i1[5]:bv[1] && [t < 2])" T)
add_sat_fixed_future_test(bv2_four_steps_input_five
	"sat F(o1[t]:bv[2] = i1[5]:bv[2] && [t < 4])" T)
# two fixed inputs, four steps for their four pairs of values
add_sat_fixed_future_test(two_inputs_four_steps
	"sat F(o1[t]:bv[1] = i1[4]:bv[1] && o2[t]:bv[1] = i1[6]:bv[1] && [t < 4])"
	T)
# a fixed output that the always part ties to the input of its step
add_sat_fixed_future_test(output_tied_to_input_five
	"sat G(o2[t]:bv[1] = i1[t]:bv[1]) && F(o1[t]:bv[1] = o2[5]:bv[1] && [t < 2])"
	T)
# the always part leaves only the first two steps as witnesses
add_sat_fixed_future_test(always_leaves_two_steps
	"sat G(o1[t]:bv[1] = 0 || [t < 2]) && F(o1[t]:bv[1] = i1[5]:bv[1])" T)
add_sat_fixed_future_test(two_sometimes_inputs_five_and_three
	"sat (F(o1[t]:bv[1] = i1[5]:bv[1] && [t < 2])) && (F(o2[t]:bv[1] = i1[3]:bv[1] && [t < 2]))"
	T)
# an output that answers the input of its own step beside the fixed step
add_sat_fixed_future_test(output_answers_own_input
	"sat F(o1[t]:bv[1] = i1[5]:bv[1] && o2[t]:bv[1] != i1[t]:bv[1] && [t < 4])"
	T)
add_sat_fixed_future_test(always_leaves_three_steps_output_answers_input
	"sat G(o1[t]:bv[1] = 0 || [t < 3]) && F(o1[t]:bv[1] = i1[5]:bv[1] && o2[t]:bv[1] != i1[t]:bv[1])"
	T)

# Controls: devel already answers these right.
add_sat_fixed_future_test(lookback_two_input_five_realizable
	"realizable F([t > 1] && o1[t-2]:bv[1] = i1[5]:bv[1] && [t < 4])" T
	REQUIRES ltlsynt)
# an output fixed after the input it copies
add_sat_fixed_future_test(output_six_copies_input_five
	"sat F(o1[6]:bv[1] = i1[5]:bv[1] && [t < 1])" T)
# one step cannot cover both values of the input
add_sat_fixed_future_test(one_step_input_five
	"sat F(o1[t]:bv[1] = i1[5]:bv[1] && [t < 1])" F)
add_sat_fixed_future_test(only_step_one_input_five
	"sat F(o1[t]:bv[1] = i1[5]:bv[1] && [t = 1])" F)
add_sat_fixed_future_test(bv2_three_steps_input_five
	"sat F(o1[t]:bv[2] = i1[5]:bv[2] && [t < 3])" F)
# an output fixed before the input it must copy
add_sat_fixed_future_test(output_two_copies_input_five
	"sat F(o1[2]:bv[1] = i1[5]:bv[1] && [t < 1])" F)
# no output makes the body hold for both values of the input
add_sat_fixed_future_test(body_needs_input_zero
	"sat F([t > 1] && o1[t-2]:bv[1] = i1[5]:bv[1] && o1[t-2]:bv[1] = 0 && [t < 4])" F)
add_sat_fixed_future_test(two_inputs_three_steps
	"sat F(o1[t]:bv[1] = i1[4]:bv[1] && o2[t]:bv[1] = i1[6]:bv[1] && [t < 3])"
	F)
add_sat_fixed_future_test(output_tied_to_input_five_one_step
	"sat G(o2[t]:bv[1] = i1[t]:bv[1]) && F(o1[t]:bv[1] = o2[5]:bv[1] && [t < 1])"
	F)
# an always part must hold at each step: o1[0] = i1[5] cannot be met
add_sat_fixed_future_test(always_input_five
	"sat G(o1[t]:bv[1] = i1[5]:bv[1] || [t > 1])" F)

# Time guards, also controls: a body that reads an input at its own step
# beside a later fixed step. Devel answers each in about 0.1 s in a Release
# build and 1 s in a Devel build. With the early instances written into the
# drop rule of the flag, inputs and all, a Devel build took 20 to 85 s for
# the first three and over two minutes for the six steps of the last. The
# TIMEOUT applies to optimized builds only (add_repl_test.cmake).
add_sat_fixed_future_test(time_output_differs_from_input
	"sat F(o1[t]:bv[1] = i1[5]:bv[1] && o1[t]:bv[1] != i1[t]:bv[1] && [t < 4])"
	F TIMEOUT 5)
add_sat_fixed_future_test(time_input_zero_input_nine
	"sat F(o1[t]:bv[1] = i1[9]:bv[1] && i1[t]:bv[1] = 0 && [t < 4])"
	F TIMEOUT 5)
add_sat_fixed_future_test(time_input_equals_output
	"sat F(o1[t]:bv[1] = i1[5]:bv[1] && i1[t]:bv[1] = o1[t]:bv[1] && [t < 4])"
	F TIMEOUT 5)
add_sat_fixed_future_test(time_six_steps_input_seven
	"sat F(o1[t]:bv[1] = i1[7]:bv[1] && o1[t]:bv[1] != i1[t]:bv[1] && [t < 6])"
	F TIMEOUT 5)

# One conjunct that mixes the fixed step with the input of its own step: the
# output at t answers i1[t] but cannot see i1[5], so o1[0] = i1[0] and
# o1[1] = i1[1] + 1 meet the body at t = 0 or t = 1 whatever i1[5] is. The
# early instances were closed over i1[t], which made each F, and sat
# answered F.
add_sat_fixed_future_test(mixed_conjunct_two_steps
	"sat F(o1[t]:bv[1] = (i1[5]:bv[1] + i1[t]:bv[1]) && [t < 2])" T)
add_sat_fixed_future_test(mixed_conjunct_four_steps
	"sat F(o1[t]:bv[1] = (i1[5]:bv[1] + i1[t]:bv[1]) && [t < 4])" T)
# the output at t is chosen before i1[5]: one step cannot cover both values
add_sat_fixed_future_test(mixed_conjunct_one_step
	"sat F(o1[t]:bv[1] = (i1[5]:bv[1] + i1[t]:bv[1]) && [t < 1])" F)
# the output cannot see i1[5] there either: it may not copy the later input
add_sat_fixed_future_test(mixed_conjunct_one_step_output_copies_input
	"sat F(o1[t]:bv[1] = i1[5]:bv[1] && o1[t]:bv[1] = i1[t]:bv[1] && [t < 1])"
	F)

# A sometimes body that is a disjunction, one disjunct reading a fixed step
# and the others reading the streams of their own step. The early instances
# hold only the disjunct of the fixed step: the flag drops at the step where
# another disjunct holds. With every disjunct in each instance, the tau
# comparisons below made the normalization of the constant, which decides
# the nested specification as the self-check of `realizable` decides the
# value of `this`, take minutes for a fixed step at 8, against 4 s for one
# at 4, in a Devel build. The TIMEOUT applies to optimized builds only.
add_repl_test(sat_fixed_future_input-time_tau_disjunction_fixed_step_eight
	"n always (o9[t]:tau = { sometimes (o3[t]:bv[2] != { 1 }:bv[2] || u[t]:tau != { always ((o3[t]:bv[2] = { 1 }:bv[2] || o3[-1]:bv[2] != 0) && (o3[-1]:bv[2] != { 1 }:bv[2] || o3[-2]:bv[2]' = 0 || o6[-1]:tau = o5[t]:tau && o2[t]:bv[1]' = 0 && o3[t]:bv[2] = { 2 }:bv[2] && o1[t]:bv[1]' = 0) && (o3[-1]:bv[2] != { 2 }:bv[2] || o5[-1]:tau = u[t]:tau && o3[t]:bv[2]' = 0) && (o3[-1]:bv[2] != { 1 }:bv[2] || o3[-2]:bv[2]' != 0 || o2[-2]:bv[1] = o2[t]:bv[1] && o3[t]:bv[2]' = 0)) }:tau || o6[t]:tau != this[t]:tau || o1[t]:bv[1] != 0 || o7[8]:bv[1] != 0 || o2[t]:bv[1] != 0 || o5[t]:tau' != 0) })"
	"%1: .*o7\\[8\\]:bv\\[1\\]( != 0|' = 0)" FLAGS --charvar false NO_TRACE
	FAIL_REGEX "${_sat_fixed_future_fail}" TIMEOUT 60)
# Controls: a disjunct of the step itself meets the sometimes before the
# fixed step, and the answers stay as they were.
add_sat_fixed_future_test(own_step_disjunct_or_output_nine
	"sat F(o1[t]:bv[1] != i1[t]:bv[1] || o2[9]:bv[1] = 1)" T)
add_sat_fixed_future_test(own_step_disjunct_before_fixed_output_nine
	"sat G(o2[t]:bv[1] = 0) && F(o1[t]:bv[1] = i1[t]:bv[1] || o2[9]:bv[1] = 1)"
	T)
add_sat_fixed_future_test(own_step_disjunct_ruled_out_output_three
	"sat G(o1[t]:bv[1] = i1[t]:bv[1] && o2[t]:bv[1] = 0) && F(o1[t]:bv[1] != i1[t]:bv[1] || o2[3]:bv[1] = 1)"
	F)
add_sat_fixed_future_test(fixed_output_beside_tau_alternatives
	"sat F(o1[8]:bv[1] != 0 || (i1[t]:bv[2] = 0 && u[t]:tau != { always o1[0]:bv[1] = 0 }:tau) || (i1[t]:bv[2] = 1 && u[t]:tau != o2[t]:tau))" T TIMEOUT 30)
add_sat_fixed_future_test(fixed_input_is_not_a_witness
	"sat F(i1[3]:bv[1] != 0 || i2[t]:bv[1] != 0)" F TIMEOUT 30)
add_sat_fixed_future_test(fixed_output_must_agree_across_events
	"sat F(o1[3]:bv[1] != 0 || i2[t]:bv[1] != 0) && F(o1[3]:bv[1] = 0)" F TIMEOUT 30)
