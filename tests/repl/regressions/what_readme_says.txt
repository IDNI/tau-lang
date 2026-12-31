# Known faults: what README says and Tau does not do yet. Each question holds the
# right answer. When Tau gives it the case fails, and the word `open` goes out.

# A formula that reads t outside every temporal operator is too open and is refused.
# normalize adds an always to it. The same formulas with the operator written are asked
# where they belong.
normalize_refuses_an_open_time_join_beside_an_equation
	open
	right refused
	> normalize (fex t (o1[t] & t)) = 0 && o2[t] = 0

normalize_refuses_an_open_time_order_on_rationals
	open
	right refused
	> n o1[t]:qlt < {1/2}

normalize_refuses_an_open_time_excluded_middle
	open
	right refused
	> normalize o1[t]:bv[1] = 0 || o1[t]:bv[1] = 1

normalize_refuses_an_open_time_two_half_spaces
	open
	right refused
	> n o1[t]:hsb = {x[0] < 1.0000001}:hsb && o2[t]:hsb = {x[0] < 1.0000002}:hsb

normalize_refuses_an_open_time_half_space_below_a_number
	open
	right refused
	> normalize o1[t]:hsb = {x[0] < 1}:hsb

normalize_refuses_an_open_time_half_space_below_a_variable
	open
	right refused
	> normalize o1[t]:hsb = {x[0] < x[1]}:hsb

normalize_refuses_an_open_time_half_space_with_a_coefficient
	open
	right refused
	> normalize o1[t]:hsb = {2*x[0] < x[1] - 1}:hsb

normalize_refuses_an_open_time_half_space_with_a_variable_on_both_sides
	open
	right refused
	> normalize o1[t]:hsb = {x[0] + x[1] < x[1] + 3}:hsb

normalize_refuses_an_open_time_closed_half_space
	open
	right refused
	> normalize o1[t]:hsb = {1 <= x[0]}:hsb

normalize_refuses_an_open_time_closed_half_space_of_two_variables
	open
	right refused
	> normalize o1[t]:hsb = {x[1] <= x[0]}:hsb

normalize_refuses_an_open_time_closed_half_space_with_a_coefficient
	open
	right refused
	> normalize o1[t]:hsb = {-x[0]*2 <= x[1]}:hsb

normalize_refuses_an_open_time_half_space_below_a_third
	open
	right refused
	> normalize o1[t]:hsb = {x[0] < 1/3}:hsb

normalize_refuses_an_open_time_half_space_below_a_sum
	open
	right refused
	> normalize o1[t]:hsb = {x[0] < 0.1 + 0.2}:hsb

# The option gives its type to whatever the formula leaves untyped, a constant too.
solve_with_a_type_gives_it_to_a_constant
	open
	right text x :=
	> solve --bv[8] (x > {3})

solve_with_a_type_gives_it_to_a_sum
	open
	right text x :=
	> solve --bv[8] x + {1} = {3}

# Comparing updates: "A comparison of `u` is the comparison of an output of type `tau`,
# in a run as in `sat` and `valid`." A past can end with 1 on o2, so the value is not 0.
u_is_compared_in_a_run_as_an_output_is
	open
	right o3 0 0 0
	> run 3 steps G (o2[t]:bv[1] = 0 && u[t] = { o2[-1]:bv[1] = 1 }:tau && (o3[t]:bv[1] = 1 <-> u[t] = 0))

an_output_in_the_place_of_u_gives_the_same
	right o3 0 0 0
	> run 3 steps G (o2[t]:bv[1] = 0 && o4[t]:tau = { o2[-1]:bv[1] = 1 }:tau && (o3[t]:bv[1] = 1 <-> o4[t] = 0))

# A past can end with 0 on o2 as well, so the value is not 1.
u_differs_in_a_run_from_a_value_that_is_one_after_some_pasts_only
	open
	right o3 0 0 0
	> run 3 steps G (o2[t]:bv[1] = 1 && u[t] = { o2[-1]:bv[1] = 1 }:tau && (o3[t]:bv[1] = 1 <-> u[t] = 1))

# After no step at all the once has nothing before it. A program that begins with 0 on o2 is no
# member, so the value is not 1.
once_in_a_value_for_u_starts_at_step_zero
	open
	right o3 0
	> run 1 steps G (o2[t]:bv[1] = 1 && u[t] = { G (O (o2[t]:bv[1] = 1)) }:tau && (o3[t]:bv[1] = 1 <-> u[t] = 1))

# After a past with o2 at 1 the guard asks for o1 at 0, which this offer does not. So it is not
# below the guard, whatever the run has played.
an_offer_is_compared_for_every_past_also_by_inclusion
	open
	right o3 0
	> i1:tau := in console
	> run 1 steps G (o2[t]:bv[1] = 1 && ((i1[t] <= { G (O (o2[t]:bv[1] = 1) -> o1[t]:bv[1] = 0) }:tau) ? (u[t] = i1[t] && o3[t]:bv[1] = 1) : (u[t] = 0 && o3[t]:bv[1] = 0)))
	> G (o2[t]:bv[1] = 0)

# `run` is 0 at one step alone, where o9 has one value. So no program meets both tests.
two_tests_at_the_first_step_of_the_run_contradict_in_an_offer
	open
	right o3 1
	> i1:tau := in console
	> run 1 steps G (u[t] = i1[t] && ((u[t] = 0) <-> o3[t]:bv[1] = 1))
	> O ([run = 0] && o9[t]:bv[1] = 0) && O ([run = 0] && o9[t]:bv[1] = 1)

# o9 is 0 in the past and 1 at step 0.
a_test_before_the_start_leaves_an_offer_a_program
	open
	right o3 0
	> i1:tau := in console
	> run 1 steps G (u[t] = i1[t] && ((u[t] = 0) <-> o3[t]:bv[1] = 1))
	> O ([run = 0] && o9[t]:bv[1] = 1) && o9[-1]:bv[1] != 1

# For either past bit the input can be the other bit.
no_program_meets_a_past_bit_with_every_later_input
	right o3 1
	> i1:tau := in console
	> run 1 steps G (u[t] = i1[t] && ((u[t] = 0) <-> o3[t]:bv[1] = 1))
	> o9[-1]:bv[1] = i2[0]:bv[1]

# The first offer is not 1, since a past can end with 1 on o1. The second one is.
an_offer_that_reads_an_output_of_its_step_is_compared_for_every_past
	right o1 0 1
	> i0:tau := in console
	> run 2 steps G (u[t] = i0[t] && (o1[t]:bv[1] = 1 <-> u[t] = 1))
	> o1[-1]:bv[1] = 0
	> T

# The first offer has a program after a past with 1 on i2. The second one has none.
an_offer_on_an_input_the_run_does_not_read
	right o3 0 1
	> i0:tau := in console
	> run 2 steps G (u[t] = i0[t] && o1[t]:bv[1] = 0 && (o3[t]:bv[1] = 1 <-> u[t] = 0))
	> i2[-1]:bv[1] = 1
	> F

# A choice of this version, no rule of the language: an input the run skipped has one
# unknown value, and an update has to fit every one. Before, a comparison with it was false.
an_input_that_was_skipped_can_have_been_1_so_the_update_asks_at_once
	right o1 1 1 0 1 0 0
	right o2 0 1 0 0 0 0
	input i1 1 1 1 1 0 0
	input i2 0 1 1 0 1 1
	> i0 : tau := in console
	> i1 : bv[1] := in file("i1")
	> i2 : bv[1] := in file("i2")
	> run 6 steps G (u[t]:tau = i0[t]:tau) && G (o1[t]:bv[1] = i1[t]:bv[1] && o2[t]:bv[1] = 0)
	> G (([run = 1] && (H (i2[t]:bv[1] = 1))) -> o2[t]:bv[1] = i1[t]:bv[1] & i2[t]:bv[1]) && G (([t >= 1] && (H (i2[t]:bv[1] = 1))) -> o1[t]:bv[1] = i1[t-1]:bv[1]')
	> F
	> F
	> F
	> F
	> F

an_input_that_was_skipped_twice_can_have_been_1_at_both_steps
	right o1 1 0 1 0 1 0
	right o2 0 1 1 0 0 1
	input i1 1 0 1 0 1 0
	input i2 1 0 1 1 0 1
	> i0 : tau := in console
	> i1 : bv[1] := in file("i1")
	> i2 : bv[1] := in file("i2")
	> run 6 steps G (u[t]:tau = i0[t]:tau) && G (o1[t]:bv[1] = i1[t]:bv[1] && o2[t]:bv[1] = i1[t]:bv[1]')
	> F
	> G (([t < 2] && (H (i2[t]:bv[1] = 1))) -> o2[t]:bv[1] = i1[t]:bv[1])
	> F
	> F
	> F
	> F

an_update_is_refused_where_two_rules_differ_on_an_input_that_was_skipped
	right o1 1 0 0 1 0 0 1
	right o2 1 0 0 1 0 0 1
	right text reads an input at a step at which the run did not read it
	input i1 1 0 0 1 0 0 1
	input i2 1 1 0 1 0 0 1
	> i0 : tau := in console
	> i1 : bv[1] := in file("i1")
	> i2 : bv[1] := in file("i2")
	> run 7 steps G (u[t]:tau = i0[t]:tau) && G (o1[t]:bv[1] = i1[t]:bv[1] && o2[t]:bv[1] = i1[t]:bv[1])
	> F
	> F
	> F
	> G (([t >= 2] && [t > 3] && (H (i2[t]:bv[1] = 1))) -> o2[t]:bv[1] = i1[t]:bv[1]') && G (([t >= 1] && i2[t]:bv[1] = 1) -> o2[t]:bv[1] = o2[t-1]:bv[1])
	> F
	> F
	> F
