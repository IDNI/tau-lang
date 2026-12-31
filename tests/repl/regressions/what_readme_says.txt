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

# The once starts with the value. A program that begins with 0 on o2 is no member, so the value is not 1.
once_in_a_value_for_u_starts_at_step_zero
	open
	right o3 0
	> run 1 steps G (o2[t]:bv[1] = 1 && u[t] = { G (O (o2[t]:bv[1] = 1)) }:tau && (o3[t]:bv[1] = 1 <-> u[t] = 1))

# A program that keeps o2 at 0 meets the guard, whatever the run has played.
an_offer_is_compared_from_its_own_first_step_also_by_inclusion
	open
	right o3 1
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

# o9[-1] can be 0 and o9[0] 1.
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

# H starts with the update, so i2 at step 0, which the run did not read, is not asked. i2 is 1 at steps 1
# and 2: the first rule sets o2 at step 1 and the second one o1 at step 2.
history_in_an_update_does_not_ask_an_input_that_was_skipped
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

# The same with a guard on the first two steps of the update. The run did not read i2 at steps 0 and 1, which
# H does not ask. i2 is 1 at steps 2 and 3, so o2 follows i1 there.
history_in_an_update_does_not_ask_two_inputs_that_were_skipped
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

# i2 can be 1 for ever from the update on. Then the first rule asks o2 to be the complement of i1, and the
# second asks it to stay as it is. No program does both for every i1. The steps before the update that
# did not read i2 are not asked.
an_update_is_refused_where_two_rules_differ_on_an_input_that_was_skipped
	right o1 1 0 0 1 0 0 1
	right o2 1 0 0 1 0 0 1
	right text no update was performed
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

# README, Pointwise revision details: what updates have to remember is recorded on a stream. Here O (i1 = 1).
a_recorded_once_goes_on_through_two_updates
	input i1 0 1 0 0 0 0
	right o9 0 1 1 1 1 1
	right o1 x x x 1 1 1
	right o2 x x x x 1 1
	> i1:bv[1] := in file("i1")
	> i3:tau := in console
	> run 6 steps (o9[0]:bv[1] = 1 <-> i1[0]:bv[1] = 1) && G ([t > 0] -> (o9[t]:bv[1] = 1 <-> (i1[t]:bv[1] = 1 || o9[t-1]:bv[1] = 1))) && G (u[t] = i3[t])
	> F
	> F
	> G (o1[t]:bv[1] = o9[t]:bv[1])
	> G (o2[t]:bv[1] = 1)
	> F
	> F

# The same for H (i1 = 1).
a_recorded_historically_goes_on_through_two_updates
	input i1 1 1 1 0 1 1
	right o9 1 1 1 0 0 0
	right o1 x 1 1 0 0 0
	right o2 x x 1 1 1 1
	> i1:bv[1] := in file("i1")
	> i3:tau := in console
	> run 6 steps (o9[0]:bv[1] = 1 <-> i1[0]:bv[1] = 1) && G ([t > 0] -> (o9[t]:bv[1] = 1 <-> (i1[t]:bv[1] = 1 && o9[t-1]:bv[1] = 1))) && G (u[t] = i3[t])
	> G (o1[t]:bv[1] = o9[t]:bv[1])
	> G (o2[t]:bv[1] = 1)
	> F
	> F
	> F
	> F

# The same for (i1 = 1) S (i2 = 1).
a_recorded_since_goes_on_through_two_updates
	input i1 1 0 1 1 0 1
	input i2 0 1 0 0 0 0
	right o9 0 1 1 1 0 0
	right o1 x x x 1 0 0
	right o2 x x x x 1 1
	> i1:bv[1] := in file("i1")
	> i2:bv[1] := in file("i2")
	> i3:tau := in console
	> run 6 steps (o9[0]:bv[1] = 1 <-> i2[0]:bv[1] = 1) && G ([t > 0] -> (o9[t]:bv[1] = 1 <-> (i2[t]:bv[1] = 1 || (i1[t]:bv[1] = 1 && o9[t-1]:bv[1] = 1)))) && G (u[t] = i3[t])
	> F
	> F
	> G (o1[t]:bv[1] = o9[t]:bv[1])
	> G (o2[t]:bv[1] = 1)
	> F
	> F

# The same for (i1 = 1) T (i2 = 1).
a_recorded_trigger_goes_on_through_two_updates
	input i1 0 0 0 0 0 0 1
	input i2 1 1 1 1 0 1 1
	right o9 1 1 1 1 0 0 1
	right o1 x x x 1 0 0 1
	right o2 x x x x 1 1 1
	> i1:bv[1] := in file("i1")
	> i2:bv[1] := in file("i2")
	> i3:tau := in console
	> run 7 steps (o9[0]:bv[1] = 1 <-> i2[0]:bv[1] = 1) && G ([t > 0] -> (o9[t]:bv[1] = 1 <-> (i2[t]:bv[1] = 1 && (i1[t]:bv[1] = 1 || o9[t-1]:bv[1] = 1)))) && G (u[t] = i3[t])
	> F
	> F
	> G (o1[t]:bv[1] = o9[t]:bv[1])
	> G (o2[t]:bv[1] = 1)
	> F
	> F
	> F

# The records of README beside the operators themselves.
the_record_of_once_is_once
	right T
	> unsat (o9[0]:bv[1] = 1 <-> o2[0]:bv[1] = 1) && G ([t > 0] -> (o9[t]:bv[1] = 1 <-> (o2[t]:bv[1] = 1 || o9[t-1]:bv[1] = 1))) && F (!(o9[t]:bv[1] = 1 <-> (O (o2[t]:bv[1] = 1))))

the_record_of_historically_is_historically
	right T
	> unsat (o9[0]:bv[1] = 1 <-> o1[0]:bv[1] = 1) && G ([t > 0] -> (o9[t]:bv[1] = 1 <-> (o1[t]:bv[1] = 1 && o9[t-1]:bv[1] = 1))) && F (!(o9[t]:bv[1] = 1 <-> (H (o1[t]:bv[1] = 1))))

the_record_of_since_is_since
	right T
	> unsat (o9[0]:bv[1] = 1 <-> o2[0]:bv[1] = 1) && G ([t > 0] -> (o9[t]:bv[1] = 1 <-> (o2[t]:bv[1] = 1 || (o1[t]:bv[1] = 1 && o9[t-1]:bv[1] = 1)))) && F (!(o9[t]:bv[1] = 1 <-> ((o1[t]:bv[1] = 1) S (o2[t]:bv[1] = 1))))

the_record_of_trigger_is_trigger
	right T
	> unsat (o9[0]:bv[1] = 1 <-> o2[0]:bv[1] = 1) && G ([t > 0] -> (o9[t]:bv[1] = 1 <-> (o2[t]:bv[1] = 1 && (o1[t]:bv[1] = 1 || o9[t-1]:bv[1] = 1)))) && F (!(o9[t]:bv[1] = 1 <-> ((o1[t]:bv[1] = 1) T (o2[t]:bv[1] = 1))))

# The once begins with the update: the i1 = 1 of step 0 does not count.
once_in_an_update_waits_for_an_event_of_its_own
	input i1 1 0 0 1 0
	open
	right o1 x 0 0 1 1
	> i1:bv[1] := in file("i1")
	> i3:tau := in console
	> run 5 steps G (o4[t]:bv[1] = i1[t]:bv[1]) && G (u[t] = i3[t])
	> G (o1[t]:bv[1] = 1 <-> O (i1[t]:bv[1] = 1))
	> F
	> F
	> F
	> F

# The update reads the record at its first step.
an_update_that_reads_the_record_acts_from_its_first_step
	input i1 1 0 0 0
	right o9 1 1 1 1
	right o1 x 0 0 0
	> i1:bv[1] := in file("i1")
	> i3:tau := in console
	> run 4 steps (o9[0]:bv[1] = 1 <-> i1[0]:bv[1] = 1) && G ([t > 0] -> (o9[t]:bv[1] = 1 <-> (i1[t]:bv[1] = 1 || o9[t-1]:bv[1] = 1))) && G (u[t] = i3[t])
	> G (o9[t]:bv[1] = 1 -> o1[t]:bv[1] = 0) && G (o9[t]:bv[1] = 0 -> o1[t]:bv[1] = 1)
	> F
	> F
	> F

# The number of steps that the run has played, kept in the same way.
a_recorded_number_of_steps_goes_on_through_an_update
	right o8 0 1 2 3 4
	right o1 x x 2 3 4
	> i3:tau := in console
	> run 5 steps o8[0]:bv[8] = 0 && G ([t > 0] -> o8[t]:bv[8] = o8[t-1]:bv[8] + {1}:bv[8]) && G (u[t] = i3[t])
	> F
	> G (o1[t]:bv[8] = o8[t]:bv[8])
	> F
	> F
	> F

# README, Pointwise revision details: a running rule that an update leaves alone goes on with what its once remembers.
a_running_rule_keeps_what_its_once_remembers_through_an_update
	right o3 1 0 0 0
	right o9 1 1 1 1
	right o1 x 1 1 1
	> i3:tau := in console
	> run 4 steps G (o9[t]:bv[1] = 1 <-> O (o3[t]:bv[1] = 1)) && G (o3[t]:bv[1] = 1 <-> [t = 0]) && G (u[t] = i3[t])
	> G (o1[t]:bv[1] = 1)
	> F
	> F
	> F

# The same with an input, over two updates.
a_running_rule_keeps_what_its_once_remembers_of_an_input_through_two_updates
	input i1 0 1 0 0 0
	right o9 0 1 1 1 1
	right o1 x x 1 1 1
	right o2 x x x 1 1
	> i1:bv[1] := in file("i1")
	> i3:tau := in console
	> run 5 steps G (o9[t]:bv[1] = 1 <-> O (i1[t]:bv[1] = 1)) && G (u[t] = i3[t])
	> F
	> G (o1[t]:bv[1] = 1)
	> G (o2[t]:bv[1] = 1)
	> F
	> F

# The same for S.
a_running_rule_keeps_what_its_since_remembers_through_an_update
	input i1 0 1 1 0 1
	input i2 1 0 0 0 0
	right o9 1 1 1 0 0
	right o1 x 1 1 1 1
	> i1:bv[1] := in file("i1")
	> i2:bv[1] := in file("i2")
	> i3:tau := in console
	> run 5 steps G (o9[t]:bv[1] = 1 <-> ((i1[t]:bv[1] = 1) S (i2[t]:bv[1] = 1))) && G (u[t] = i3[t])
	> G (o1[t]:bv[1] = 1)
	> F
	> F
	> F
	> F
