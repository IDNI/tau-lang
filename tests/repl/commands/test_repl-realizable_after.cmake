# realizable U after H: whether U has a program that starts at the step after those
# whose values H gives. Each answer is that of the long spelling, in which U is
# shifted by hand and the inputs of H stand before an arrow.

include(add_repl_test)

function(add_after_test name formula played answer)
	add_repl_test(realizable_after-${name}
		"realizable ${formula} after ${played}" "%1: ${answer}[\r\n]" REQUIRES bv)
	if(answer STREQUAL "T")
		set(_not F)
	else()
		set(_not T)
	endif()
	add_repl_test(realizable_after-${name}_negated
		"unrealizable ${formula} after ${played}" "%1: ${_not}[\r\n]"
		REQUIRES bv)
endfunction()

add_after_test(copies_the_last_value
	"G (o1[t]:bv[1] = o1[t-1]:bv[1])" "o1[0]:bv[1] = 1" T)
# the first step of the formula is the one after the last played
add_after_test(first_step_reads_1
	"G ([t = 0] -> o1[t-1]:bv[1] = 0)" "o1[0]:bv[1] = 1" F)
add_after_test(first_step_reads_0
	"G ([t = 0] -> o1[t-1]:bv[1] = 0)" "o1[0]:bv[1] = 0" T)
# a counter that must not take 5 in its first three steps
foreach(_from IN ITEMS "2 F" "3 F" "5 T")
	string(REPLACE " " ";" _from "${_from}")
	list(GET _from 0 _value)
	list(GET _from 1 _answer)
	add_after_test(counter_from_${_value}
		"G (o1[t]:bv[4] = o1[t-1]:bv[4] + {1}:bv[4]) && G ([t < 3] -> o1[t]:bv[4] != {5}:bv[4])"
		"o1[0]:bv[4] = {${_value}}:bv[4]" ${_answer})
endforeach()
# an input that was played binds the first step
add_after_test(input_binds_the_first_step
	"G (i1[t-1]:bv[1] = 1 -> o1[t]:bv[1] = 1) && G ([t = 0] -> o1[t]:bv[1] = 0)"
	"i1[0]:bv[1] = 1" F)
add_after_test(input_leaves_the_first_step
	"G (i1[t-1]:bv[1] = 1 -> o1[t]:bv[1] = 1) && G ([t = 0] -> o1[t]:bv[1] = 0)"
	"i1[0]:bv[1] = 0" T)
# two steps back, two steps given
add_after_test(two_steps_apart
	"G (o1[t]:bv[1] = o1[t-2]:bv[1]) && G ([t < 2] -> o1[t]:bv[1] != o1[t-1]:bv[1])"
	"o1[0]:bv[1] = 1 && o1[1]:bv[1] = 0" T)
add_after_test(two_steps_alike
	"G (o1[t]:bv[1] = o1[t-2]:bv[1]) && G ([t < 2] -> o1[t]:bv[1] != o1[t-1]:bv[1])"
	"o1[0]:bv[1] = 1 && o1[1]:bv[1] = 1" F)
# a goal that only the input played before makes sure
add_after_test(goal_met_at_once
	"F (o1[t]:bv[1] = 1) && G (o1[t]:bv[1] = 1 -> i1[t-1]:bv[1] = 1)"
	"i1[0]:bv[1] = 1 && o1[0]:bv[1] = 0" T)
add_after_test(goal_left_to_the_input
	"F (o1[t]:bv[1] = 1) && G (o1[t]:bv[1] = 1 -> i1[t-1]:bv[1] = 1)"
	"i1[0]:bv[1] = 0 && o1[0]:bv[1] = 0" F)
# either text can give the type
add_after_test(type_from_the_values
	"G (o1[t] = o1[t-1])" "o1[0]:bv[2] = 1" T)
add_after_test(type_from_the_formula
	"G (o1[t]:bv[2] = o1[t-1]:bv[2])" "o1[0] = 1" T)
# neither text gives a type: both have the default one
add_repl_test(realizable_after-no_type_at_all
	"realizable G (o1[t] = o1[t-1] && o1[t] = 0) after o1[0] = 1" "%1: F[\r\n]")
add_repl_test(realizable_after-no_type_at_all_and_met
	"realizable G (o1[t] = o1[t-1]) after o1[0] = 1" "%1: T[\r\n]")
# a past operator begins at the first step of the formula, as in an update: o1 is 0
# there, and that it was 1 at a given step does not help
add_after_test(once_before
	"G ([t = 0] -> O (o1[t]:bv[1] = 1)) && G ([t = 0] -> o1[t]:bv[1] = 0)"
	"o1[0]:bv[1] = 1 && o1[1]:bv[1] = 0 && o1[2]:bv[1] = 0" F)
add_after_test(once_before_in_reverse
	"G ([t = 0] -> O (o1[t]:bv[1] = 1)) && G ([t = 0] -> o1[t]:bv[1] = 0)"
	"o1[2]:bv[1] = 0 && o1[1]:bv[1] = 0 && o1[0]:bv[1] = 1" F)
add_after_test(never_before
	"G ([t = 0] -> O (o1[t]:bv[1] = 1)) && G ([t = 0] -> o1[t]:bv[1] = 0)"
	"o1[0]:bv[1] = 0 && o1[1]:bv[1] = 0 && o1[2]:bv[1] = 0" F)
add_after_test(always_before
	"G (H (o1[t]:bv[1] = 1))" "o1[0]:bv[1] = 0 && o1[1]:bv[1] = 0" T)
# the number of steps a run keeps is no matter of steps that are given
add_repl_test(realizable_after-all_given_steps_are_read
	"set revision-history-steps 1. realizable G ([t = 0] -> O (o1[t]:bv[1] = 1)) && G ([t = 0] -> o1[t]:bv[1] = 0) after o1[0]:bv[1] = 1 && o1[1]:bv[1] = 0 && o1[2]:bv[1] = 0"
	"%1: F[\r\n]" REQUIRES bv)
add_repl_test(realizable_after-all_given_steps_are_read_by_name
	"set revision-history-steps 1. realizable G ([t = 0] -> o1[t-3]:bv[1] = 1) after o1[0]:bv[1] = 1 && o1[1]:bv[1] = 0 && o1[2]:bv[1] = 0"
	"%1: T[\r\n]" REQUIRES bv)
# a union is one formula with a program of either side
add_repl_test(realizable_after-a_union
	"realizable (G (o1[t]:bv[1] = 0 && o1[t-1]:bv[1] = 0)) ||| (G (o1[t]:bv[1] = 1)) after o1[0]:bv[1] = 1"
	"%1: T[\r\n]" REQUIRES bv)

# a past operator needs no value of a step before the formula: i1 can be 0 at the first
add_after_test(a_past_value_is_missing
	"G (o1[t]:bv[1] = 1 -> O (i1[t]:bv[1] = 1)) && G ([t = 0] -> o1[t]:bv[1] = 1)"
	"o1[0]:bv[1] = 0" F)
# what the formula can depend on has to be given
add_repl_test(realizable_after-a_value_is_missing
	"realizable G (o1[t]:bv[1] = o1[t-1]:bv[1]) after i1[0]:bv[1] = 1"
	"whose value was not given" NO_FAIL_REGEX REQUIRES bv)
add_repl_test(realizable_after-a_guard_needs_no_value
	"realizable G ([t > 0] -> o1[t]:bv[1] = o1[t-1]:bv[1]) after i1[0]:bv[1] = 1"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(realizable_after-a_star_needs_no_value
	"realizable G (o1[t]:bv[1] = o1[t-1*]:bv[1]) after i1[0]:bv[1] = 1"
	"%1: T[\r\n]" REQUIRES bv)
add_after_test(a_star_reads_a_given_value
	"G (o1[t]:bv[1] = o1[t-1*]:bv[1]) && G ([t = 0] -> o1[t]:bv[1] = 0)"
	"o1[0]:bv[1] = 1" F)
add_repl_test(realizable_after-values_only
	"realizable G (o1[t]:bv[1] = 0) after o1[0]:bv[1] = 1 || i1[0]:bv[1] = 1"
	"values of streams at fixed steps" NO_FAIL_REGEX REQUIRES bv)
add_repl_test(realizable_after-no_open_step
	"realizable G (o1[t]:bv[1] = 0) after o1[t]:bv[1] = 1"
	"values of streams at fixed steps" NO_FAIL_REGEX REQUIRES bv)
add_repl_test(realizable_after-two_values_at_one_step
	"realizable G (o1[t]:bv[1] = 0) after o1[0]:bv[1] = 1 && o1[0]:bv[1] = 0"
	"(two values at one step|no values make it true)" NO_FAIL_REGEX REQUIRES bv)

# one command of a line, and a name that only holds the word
add_repl_test(realizable_after-one_of_two_commands
	"realizable G (o1[t]:bv[1] = o1[t-1]:bv[1] && o1[t]:bv[1] = 0) after o1[0]:bv[1] = 1. realizable G (o1[t]:bv[1] = 0)"
	"%1: F.*%2: T[\r\n]" REQUIRES bv)
add_repl_test(realizable_after-a_stream_named_after
	"realizable G (oafter[t]:bv[1] = 0)" "%1: T[\r\n]" REQUIRES bv)
