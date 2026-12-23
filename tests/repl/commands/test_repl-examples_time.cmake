# What a formula says of the steps: the answers are derived by hand, the
# reason stands above each.

include(add_repl_test)

# o1[1] = i1[2] is asked at step 1, before i1[2] is known.
add_repl_test(examples_time-since_witness_at_step_0_only
	"realizable G ((o1[t]:bv[2] = i1[2]:bv[2]) S (o2[t]:bv[1] = 1 && [t = 0]))"
	": F"
	REQUIRES bv)

# o2 = 1 at every step meets it.
add_repl_test(examples_time-since_witness_at_every_step
	"realizable G ((o1[t]:bv[2] = i1[2]:bv[2]) S (o2[t]:bv[1] = 1))"
	": T"
	REQUIRES bv)

# The witness is at step 2, where i1[2] is known: o1 = i1[2] from then on.
add_repl_test(examples_time-since_witness_when_the_input_is_known
	"realizable G ([t >= 2] -> ((o1[t]:bv[2] = i1[2]:bv[2]) S (o2[t]:bv[1] = 1 && [t = 2])))"
	": T"
	REQUIRES bv)

# o1 = i1[2] is asked from step 0 until the release, before i1[2] is known.
add_repl_test(examples_time-trigger_released_at_step_3_only
	"realizable G ((o2[t]:bv[1] = 1 && [t = 3]) T (o1[t]:bv[2] = i1[2]:bv[2]))"
	": F"
	REQUIRES bv)

# o1 = 0 meets it.
add_repl_test(examples_time-eventually_under_a_quantified_product
	"realizable F (all x:bv[8] (o1[t]:bv[8] * x = 0))"
	": T"
	REQUIRES bv)

# A constant stream meets it.
add_repl_test(examples_time-lookback_of_2000_steps
	"sat always ([t >= 2000] -> o1[t]:bv[1] = o1[t-2000]:bv[1])"
	": T"
	REQUIRES bv)

# F [t = 0] holds at step 0 only, so H is false at every step and i1 = 1 is
# asked.
add_repl_test(examples_time-historically_of_a_time_constraint
	"realizable G ([t > 0] -> ((i1[t-1]:bv[1] = 1) || H (!(F [t = 0]))))"
	": F"
	REQUIRES bv)

# As above, asked at the same step.
add_repl_test(examples_time-historically_of_a_time_constraint_at_step_t
	"realizable G ((i1[t]:bv[1] = 1) || H (!(F [t = 0])))"
	": F"
	REQUIRES bv)

# The program sets o1 = 1.
add_repl_test(examples_time-historically_of_a_time_constraint_with_an_output
	"realizable G ([t > 0] -> ((o1[t-1]:bv[1] = 1) || H (!(F [t = 0]))))"
	": T"
	REQUIRES bv)

# From step 1 on o1 = 0; o1[0] = 1 comes before.
add_repl_test(examples_time-always_inside_eventually
	"realizable F (G (o1[t]:sbf = 0)) && o1[0]:sbf = 1"
	": T")

# The same through a definition.
add_repl_test(examples_time-always_inside_eventually_by_a_definition
	"p(x:sbf) := x = 0. realizable (F (G p(o1[t]))) && o1[0]:sbf = 1"
	": T")

# The two ask nothing of each other.
add_repl_test(examples_time-eventually_beside_a_step_far_off
	"realizable G(F(o2[t]:bv[1] = 1)) && o1[2000]:bv[1] = 1"
	": T"
	REQUIRES bv)

# The two ask nothing of each other.
add_repl_test(examples_time-eventually_beside_a_step_farther_off
	"realizable G(F(o2[t]:bv[1] = 1)) && o1[1000000]:bv[1] = 1"
	": T"
	REQUIRES bv)

# The program takes i1[5] for 0 at step 0 and for 1 at step 1, and is right
# once.
add_repl_test(examples_time-input_of_step_5_guessed_twice
	"sat sometimes (o1[t]:bv[1] = (i1[5]:bv[1] + i1[t]:bv[1]) && [t < 4])"
	": T"
	REQUIRES bv)

# At step 0 alone one guess is wrong for one input.
add_repl_test(examples_time-input_of_step_5_guessed_once
	"sat sometimes (o1[t]:bv[1] = (i1[5]:bv[1] + i1[t]:bv[1]) && [t < 1])"
	": F"
	REQUIRES bv)

# H reads step 0 alone, and <:x> = 0 meets it.
add_repl_test(examples_time-historically_at_step_0_only
	"sat H([t = 0] && <:x>:sbf = 0)"
	": T")

# At step 1 [t = 0] is false, and H reads step 1.
add_repl_test(examples_time-historically_at_every_step
	"sat G H([t = 0] && <:x>:sbf = 0)"
	": F")

# p(x) is true of every x, so the call asks nothing, and o1[0] = 0 stays.
add_repl_test(examples_time-argument_dropped_by_the_body
	"p(x:sbf) := x = x. sat (G ([t > 0] -> p(o2[t-1]:sbf))) && (G o1[t]:sbf = 0) && o1[0]:sbf = 1"
	": F")

# `G(` is the operator, also before a call.
add_repl_test(examples_time-always_without_a_blank
	"p(x) := x = 0. sat G(p(o1[t]))"
	": T")

# o2 = i1[0] at every step meets it.
add_repl_test(examples_time-since_over_a_fixed_input
	"sat G((o1[t]:bv[2] = i1[0]:bv[2]) S (o2[t]:bv[2] = i1[0]:bv[2]))"
	": T"
	REQUIRES bv)

# The same in exact arithmetic.
add_repl_test(examples_time-since_over_a_fixed_input_widened
	"realizable G((o1[t]:bv[2] = i1[0]:bv[2]) S (o2[t]:bv[2] = i1[0]:bv[2]))"
	": T"
	FLAGS --bv-widening true
	REQUIRES bv)

# o2 = i1[0] at every step meets it.
add_repl_test(examples_time-trigger_over_a_fixed_input_widened
	"realizable G((o1[t]:bv[2] = i1[0]:bv[2]) T (o2[t]:bv[2] = i1[0]:bv[2]))"
	": T"
	FLAGS --bv-widening true
	REQUIRES bv)

# o1 = 1 at every step meets it.
add_repl_test(examples_time-again_and_again_320_steps_back
	"realizable G F ([t >= 320] && o1[t-320]:bv[1] = 1)"
	": T"
	REQUIRES bv)

# Finitely many steps change nothing.
add_repl_test(examples_time-again_and_again_320_steps_back_without_a_guard
	"realizable G F (o1[t-320]:bv[1] = 1)"
	": T"
	REQUIRES bv)

# The order of qlt is dense, and a point above every input exists.
add_repl_test(examples_time-point_between_two_inputs
	"realizable G(i1[t]:qlt < i2[t]:qlt -> (i1[t]:qlt < o1[t]:qlt && o1[t]:qlt < i2[t]:qlt)) && G F (o2[t]:qlt > i1[t]:qlt)"
	": T"
	REQUIRES qlt)

# o1 = o2 = 0 at every step.
add_repl_test(examples_time-value_chosen_once_under_always
	"sat always (ex x:bv[2] (o1[t]:bv[2] = x && always (o2[t]:bv[2] = x)))"
	": T"
	REQUIRES bv)

# o2 = 0 at some step breaks the assumption.
add_repl_test(examples_time-assumption_the_program_breaks
	"realizable (G (i1[t]:bv[1] = 1 && o2[t]:bv[1] = 1)) -> ((G o2[t]:bv[1] = 1) && (F o1[t]:bv[1] = 0) && (G i1[t]:bv[1] = 1))"
	": T"
	REQUIRES bv)

# o1[0] is the complement of i1[0], and o1 = 1 at step 1.
add_repl_test(examples_time-exclusive_or_at_step_0
	"realizable (F o1[t]:bv[1] = 1) && (i1[0]:bv[1] = 1 || o1[0]:bv[1] = 1) && (i1[0]:bv[1] != 1 || o1[0]:bv[1] != 1)"
	": T"
	REQUIRES bv)

# One value of o1 is not four.
add_repl_test(examples_time-one_step_for_every_value
	"realizable F (all x:bv[2] o1[t]:bv[2] = x)"
	": F"
	REQUIRES bv)

# o1 is one value at each step.
add_repl_test(examples_time-from_some_step_on_every_value
	"realizable F (all x:bv[2] G (o1[t]:bv[2] = x))"
	": F"
	REQUIRES bv)

# A counter meets it.
add_repl_test(examples_time-every_value_again_and_again
	"realizable G (all x:bv[2] F (o1[t]:bv[2] = x))"
	": T"
	REQUIRES bv)

# A constant stream meets it.
add_repl_test(examples_time-one_value_from_each_step_on
	"realizable G (ex x:bv[2] G (o1[t]:bv[2] = x))"
	": T"
	REQUIRES bv)

# o1 = i1 meets it.
add_repl_test(examples_time-product_with_every_value
	"realizable F (all x:bv[2] (o1[t]:bv[2] * x = i1[t]:bv[2] * x))"
	": T"
	REQUIRES bv)

# i2 = 0 for ever.
add_repl_test(examples_time-until_an_input_that_never_comes
	"realizable (o1[t]:bv[2] = i1[t]:bv[2]) U (i2[t]:sbf = 1)"
	": F"
	REQUIRES bv)

# o2 = i2 at step 0.
add_repl_test(examples_time-until_the_program_ends_it
	"realizable (o1[t]:bv[2] = i1[t]:bv[2]) U (o2[t]:sbf = i2[t]:sbf)"
	": T"
	REQUIRES bv)

# The second conjunct is true: a stream is not 0 and 1 at step 2.
add_repl_test(examples_time-always_beside_a_contradiction
	"realizable (G o1[t]:bv[1] = 1) && !((G o1[t+1]:bv[1] = 1) && (o1[2]:bv[1] = 0 && o1[2]:bv[1] = 1))"
	": T"
	REQUIRES bv)

# A trace of one step has no step 1.
add_repl_test(examples_time-finite_trace_that_ends_before_the_read
	"sat G(o1[t-1]:sbf != o1[t-1]:sbf)"
	": T"
	FLAGS --ltl-semantics finite)

# A trace of one step has no step 1.
add_repl_test(examples_time-finite_trace_without_a_witness
	"valid F(o1[t-1]:sbf = o1[t-1]:sbf)"
	": F"
	FLAGS --ltl-semantics finite)

# o2 = 0 at every step, o1 = 1 at every step.
add_repl_test(examples_time-one_of_six_outputs_is_0
	"realizable G(o1[t]:bv[1] = 0 || o2[t]:bv[1] = 0 || o3[t]:bv[1] = 0 || o4[t]:bv[1] = 0 || o5[t]:bv[1] = 0 || o6[t]:bv[1] = 0) && G(F(o1[t]:bv[1] = 1))"
	": T"
	FLAGS --ltl-propositions hybrid
	REQUIRES bv)

# o1 = 1 at every step meets it.
add_repl_test(examples_time-again_and_again_80_steps_back
	"realizable G F (o1[t-80]:bv[1] = 1)"
	": T"
	REQUIRES bv)

# x = x holds whatever x is.
add_repl_test(examples_time-missing_sample_in_an_equation_with_itself
	"valid (always (o2[t]:sbf = 1 && o1[t-2]:sbf = o1[t-2]:sbf)) -> (always o2[t]:sbf = 1)"
	": T")

# Two streams.
add_repl_test(examples_time-fixed_step_beside_an_always
	"sat (G o1[t]:bv[1] = 0) && !(o2[0]:bv[1] = 1)"
	": T"
	REQUIRES bv)

# o1 = o2 = 1 at every step makes both sides true.
add_repl_test(examples_time-past_formula_and_its_always
	"sat (((o1[t]:bv[1] = 1) S (o2[t]:bv[1] = 1)) <-> always ((o1[t]:bv[1] = 1) S (o2[t]:bv[1] = 1))) && o2[0]:bv[1] = 1"
	": T"
	REQUIRES bv)

# The left side speaks of step 0 only.
add_repl_test(examples_time-past_formula_is_not_its_always
	"valid (((o1[t]:bv[1] = 1) S (o2[t]:bv[1] = 1)) <-> always ((o1[t]:bv[1] = 1) S (o2[t]:bv[1] = 1)))"
	": F"
	REQUIRES bv)

# o1 is not 1 at step 1, where o2 = 1.
add_repl_test(examples_time-three_types_in_one_game
	"sat G(o1[t]:qlt = {1}:qlt || o2[t]:bv[2] = {1}:bv[2]) && F(o1[t]:qlt != {1}:qlt && o3[t]:sbf = 0)"
	": T"
	REQUIRES bv qlt)

# A trace of one step is a trace.
add_repl_test(examples_time-finite_trace_of_one_step
	"sat G(o1[t]:bv[1] = 1 -> o1[t+1]:bv[1] = 0) && o1[0]:bv[1] = 0"
	": T"
	FLAGS --ltl-semantics finite
	REQUIRES bv)

# o1[0] = 1.
add_repl_test(examples_time-quantifier_over_a_value_of_step_0
	"sat (ex x:sbf (o1[0]:sbf = x && x != 0)) && G (o2[t]:sbf = 1)"
	": T")

# o2 = 0 at every step.
add_repl_test(examples_time-one_of_two_always_statements
	"sat (G (o1[t]:bv[8] > i1[t]:bv[8])) || (G (o2[t]:bv[8] = 0))"
	": T"
	REQUIRES bv)

# i1 = 0 for ever.
add_repl_test(examples_time-output_and_input_together
	"realizable G F (o1[t]:bv[1] = 1 && i1[t]:bv[1] = 1)"
	": F"
	REQUIRES bv)

# The next input is not known.
add_repl_test(examples_time-output_above_the_next_input
	"realizable G (o1[t]:qlt > i1[t+1]:qlt)"
	": F"
	REQUIRES qlt)

# o2[0] is one value.
add_repl_test(examples_time-fixed_step_under_eventually
	"valid (o2[0]:sbf = 0) -> !(F(o2[0]:sbf = 1))"
	": T")

# o2[0] is one value.
add_repl_test(examples_time-fixed_step_against_an_eventually
	"sat (o2[0]:sbf = 0) && F(o2[0]:sbf = 1)"
	": F")

# o2[0] is one value.
add_repl_test(examples_time-fixed_step_against_an_eventually_beside_a_goal
	"sat (o2[0]:sbf = 0) && G F (o1[t]:sbf = 1) && F(o2[0]:sbf = 1)"
	": F")

# o1[150] is below step 201, so nothing else asks it.
add_repl_test(examples_time-fixed_step_beside_a_read_200_steps_back
	"realizable (G ([t > 200] -> o1[t]:bv[1] = i1[t-200]:bv[1])) && o1[150]:bv[1] = 1"
	": T"
	REQUIRES bv)

# o.a and o are two names, at a fixed step and at every step.
add_multiline_repl_test(examples_time-member_and_whole_are_two_streams
	": T.*: T"
	STDIN "sat (o[0].a:sbf = 1 && o[0]:sbf = 0)\\nsat always (o[t].a:sbf = 1 && o[t]:sbf = 0)\\nq\\nq\\n")

# The question about <:c> changes no type.
add_multiline_repl_test(examples_time-type_beside_an_unrelated_question
	": T.*: T.*: T"
	STDIN "sat G o1[t]:bv[1] = 1\\nsat <:c>:sbf = 0\\nsat { G o1[t] = 1 }:tau != 0\\nq\\nq\\n"
	REQUIRES bv)

# o1[0] is one value.
add_repl_test(examples_time-always_of_a_fixed_step
	"valid (o1[0]:sbf = 0) -> (always o1[0]:sbf = 0)"
	": T")

# The second line has a stream o of its own, whose type has more than two
# values.
add_multiline_repl_test(examples_time-type_of_a_line_ends_with_it
	": F.*: T"
	STDIN "sat (G o[t]:bv[1] = 0) && o[0]:bv[1] = 1\\nsat G (o[t] != 0 && o[t] != 1)\\nq\\nq\\n"
	REQUIRES bv)

# No step has a value that differs from itself.
add_repl_test(examples_time-no_value_differs_from_itself
	"realizable F (o1[t]:bv[8] != o1[t]:bv[8])"
	"%1: F"
	FAIL_REGEX "UNKNOWN|Error|Assertion|Aborted"
	REQUIRES bv)

# Every stream 0 makes each statement true, and a chain of five true
# statements is true.
add_repl_test(examples_time-chain_of_five_equivalences
	"sat (G o1[t]:sbf = 0) <-> (G o2[t]:sbf = 0) <-> (G o3[t]:sbf = 0) <-> (G o4[t]:sbf = 0) <-> (G o5[t]:sbf = 0)"
	"%1: T"
	FAIL_REGEX "Error|Assertion|Aborted")

# o1 = 0 at every step contradicts o1[0] = 1.
add_repl_test(examples_time-since_beside_a_contradiction
	"realizable (always o1[t]:bv[1] = 0) && ((o2[t+1]:bv[1] = 1) S (o3[t]:bv[1] = 1)) && (o1[0]:bv[1] = 1)"
	"%1: F"
	REQUIRES bv)

# Without `always` it is asked at step 0, where a since needs its witness, o3[0] = 1.
add_repl_test(examples_time-since_at_step_0_needs_its_witness
	"realizable ((o2[t+1]:bv[1] = 1) S (o3[t]:bv[1] = 1)) && (o3[0]:bv[1] = 0)"
	"%1: F"
	REQUIRES bv)

# o1 never changes, and o1[0] is played before i1[1] is known.
add_repl_test(examples_time-late_step_of_a_constant_stream
	"realizable G([t > 0] -> o1[t]:sbf = o1[t-1]:sbf) && o1[5000]:sbf = i1[1]:sbf"
	"%1: F")

# Some program plays o1[0] = 0, so the inner set is never empty.
add_repl_test(examples_time-false_comparison_over_finite_traces
	"sat G({ always o1[t]:sbf = 0 }:tau = 0 && ([t > 0] -> o3[t]:sbf = o3[t-1]:sbf))"
	"%1: F"
	FLAGS --ltl-semantics finite)
