#
# ltl-semantics finite: a comparison is decided at a step that does not exist by
# its own reads, also where it is rewritten or kept before it is decided: an
# order of floating-point values, a history entry, the body and the arguments of a
# definition, a formula `explicit` prints. `solve` asks for values and decides
# no step.
#

include(add_repl_test)
include(tau_repl_pack)

# kept_read_test(<name> <cmd> <verdict>) asks both routes for the same verdict.
function(kept_read_test name cmd verdict)
	add_repl_test(ltl_finite_kept_reads-${name} "${cmd}"
		": ${verdict}[\r\n]" ENV TAU_LTL_SEMANTICS=finite REQUIRES bv)
	add_repl_test(ltl_finite_kept_reads-${name}-ltlsynt "${cmd}"
		": ${verdict}[\r\n]" ENV TAU_LTL_SEMANTICS=finite
		TAU_LTL_FIXPOINT_ROUTE=off REQUIRES ltlsynt bv)
endfunction()

# kept_read_infinite(<name> <cmd> <verdict>): the same with a session that
# starts over infinite traces.
function(kept_read_infinite name cmd verdict)
	add_repl_test(ltl_finite_kept_reads-${name} "${cmd}"
		": ${verdict}[\r\n]" REQUIRES ltlsynt bv)
endfunction()

# kept_read_refused(<name> <cmd> <message> [<var>=<value> ...]): the message and
# no verdict.
function(kept_read_refused name cmd message)
	if(ARGN)
		set(_env ENV ${ARGN})
	endif()
	add_repl_test(ltl_finite_kept_reads-${name} "${cmd}" "${message}" ${_env}
		FAIL_REGEX ": [TF][\r\n]" REQUIRES bv)
endfunction()
set(_before_zero "o1\\[t-1\\](:(sbf|f16))? at step 0 is a read before step 0")
set(_float_order "over finite traces an order between floating-point values")

# --- orders of floating-point values ---
#
# `<` and `>` are atomic, `<=` and `>=` their negations, as over `bv[n]` and
# `int[n]`: at step 0, and at the last step for a read ahead, `<` is false and
# `>=` is true. A starred read makes it the other way round.
foreach(_at "t-1" "t+1")
	string(REPLACE "t-1" "back" _n "${_at}")
	string(REPLACE "t+1" "ahead" _n "${_n}")
	set(_x "o1[${_at}]:f16")
	set(_s "o1[${_at}*]:f16")
	kept_read_test(float_less_${_n} "sat G (${_x} < {1.0}:f16)" F)
	kept_read_test(float_greater_${_n} "sat G (${_x} > {-1.0}:f16)" F)
	kept_read_test(float_at_most_${_n} "sat G (${_x} <= {1.0}:f16)" T)
	kept_read_test(float_at_least_${_n} "sat G (${_x} >= {0.0}:f16)" T)
	kept_read_test(float_not_less_${_n} "sat G !(${_x} < {0.0}:f16)" T)
	kept_read_test(float_interval_${_n}
		"sat G ({0.0}:f16 <= ${_x} <= {1.0}:f16)" T)
	kept_read_test(float_equal_${_n} "sat G (${_x} = {1.0}:f16)" F)
	kept_read_test(float_unequal_${_n} "sat G (${_x} != {1.0}:f16)" T)
	kept_read_test(float_starred_less_${_n} "sat G (${_s} < {1.0}:f16)" T)
	kept_read_test(float_starred_at_least_${_n}
		"sat G (${_s} >= {0.0}:f16)" F)
	# a test is an atomic relation like `<`
	kept_read_test(float_flt_${_n} "sat G flt(${_x}, {1.0}:f16)" F)
	kept_read_test(float_not_flt_${_n} "sat G !flt(${_x}, {1.0}:f16)" T)
	kept_read_test(float_signbit_${_n} "sat G signbit(${_x})" F)
endforeach()
kept_read_test(float_covered
	"sat G ([t = 0] || o1[t-1]:f16 < {1.0}:f16)" T)
kept_read_test(float_implied
	"sat G ([t > 0] -> o1[t-1]:f16 < {1.0}:f16)" T)
kept_read_test(float_two_reads
	"sat G (o1[t-1]:f16 < o2[t]:f16)" F)
kept_read_test(float_two_reads_at_most
	"sat G (o1[t-1]:f16 <= o2[t]:f16)" T)
kept_read_test(float_fixed_step "sat (G [t = 0]) && (o1[2]:f16 < {1.0}:f16)" F)
kept_read_test(float_fixed_step_at_least
	"sat (G [t = 0]) && (o1[2]:f16 >= {0.0}:f16)" T)
kept_read_test(float_in_since
	"sat G ((o1[t-1]:f16 >= {0.0}:f16) S (o2[t]:sbf = 0)) && o2[0]:sbf = 0" T)
kept_read_test(float_in_once "sat G (O (o1[t-1]:f16 < {1.0}:f16))" F)
kept_read_test(float_fixed_step_in_historically
	"sat (G [t = 0]) && (G (H signbit(o1[2]:f16)))" F)
kept_read_test(float_fixed_step_in_since
	"sat (G [t = 0]) && (G (flt(o1[2]:f16, {1.0}:f16) S (o2[t]:sbf = 0)) || o2[0]:sbf = 1)" T)
# an equation of the bits is one comparison
kept_read_test(float_bits "sat G (bits(o1[t-1]:f16) = {0}:bv[16])" F)
kept_read_test(float_bits_starred "sat G (bits(o1[t-1*]:f16) = {0}:bv[16])" T)
# over infinite traces a statement that reads before step 0 is refused
kept_read_refused(float_less_back_infinite
	"sat G (o1[t-1]:f16 < {1.0}:f16)" "${_before_zero}")
kept_read_infinite(float_less_ahead_infinite
	"sat G (o1[t+1]:f16 < {1.0}:f16)" T)

# --- orders of signed integers ---
#
# At an end of the type an order is T or F for every value, not for a value that
# is not there.
kept_read_test(int_at_most_the_largest "sat G (o1[t-1]:int[4] <= {7}:int[4])" T)
kept_read_test(int_starred_at_most_the_largest
	"sat G (o1[t-1*]:int[4] <= {7}:int[4])" F)
kept_read_test(int_starred_at_least_the_least
	"sat G (o1[t+1*]:int[4] >= {-8}:int[4])" F)
kept_read_test(int_starred_below_the_least
	"sat F (o1[t-1*]:int[4] < {-8}:int[4])" T)
kept_read_test(int_below_the_least "sat F (o1[t-1]:int[4] < {-8}:int[4])" F)
kept_read_test(int_not_below_the_least
	"sat G !(o1[t+1]:int[4] < {-8}:int[4])" T)
# and so is a term that does not depend on it
foreach(_op "min|{-8}" "max|{7}")
	string(REPLACE "|" ";" _op "${_op}")
	list(GET _op 0 _f)
	list(GET _op 1 _end)
	kept_read_test(int_${_f}_of_an_end_ahead
		"sat G (${_f}(o1[t+1]:int[4], ${_end}:int[4]) = ${_end}:int[4])" F)
	kept_read_test(int_${_f}_of_an_end_ahead_unequal
		"sat G (${_f}(o1[t+1]:int[4], ${_end}:int[4]) != ${_end}:int[4])" T)
	kept_read_test(int_${_f}_of_an_end_back
		"sat G (${_f}(o1[t-1]:int[4], ${_end}:int[4]) = ${_end}:int[4])" F)
	kept_read_test(int_${_f}_of_an_end_starred
		"sat G (${_f}(o1[t-1*]:int[4], ${_end}:int[4]) = ${_end}:int[4])" T)
	kept_read_test(int_${_f}_of_an_end_now
		"sat G (${_f}(o1[t]:int[4], ${_end}:int[4]) = ${_end}:int[4])" T)
endforeach()
kept_read_test(int_min_in_a_float
	"sat G ((f16) min(o1[t+1]:int[8], {-128}:int[8]) = {-128.0}:f16)" F)
add_repl_test(ltl_finite_kept_reads-int_term_alone
	"n min(x:int[4], {-8}:int[4])" "%1: { -8 }:int\\[4\\]"
	ENV TAU_LTL_SEMANTICS=finite REQUIRES bv)
# a directive for a part of the line holds for the terms of that part
kept_read_test(float_sum_in_its_rounding_mode
	"rounding up. sat G (o1[t]:f16 = {1.0}:f16 + {0.0001}:f16 && o1[t] > {1.0}:f16)" T)
kept_read_test(float_sum_in_the_other_rounding_mode
	"rounding down. sat G (o1[t]:f16 = {1.0}:f16 + {0.0001}:f16 && o1[t] > {1.0}:f16)" F)

# --- a history entry stored under the other trace semantics ---
set(_fin "set ltl-semantics finite")
set(_inf "set ltl-semantics infinite")
kept_read_infinite(entry_starred_ahead
	"G (o1[t+1*]:sbf = 1). ${_fin}. sat %1" T)
kept_read_infinite(entry_starred_ahead_of_other
	"G (o1[t+1*]:sbf = o2[t]:sbf). ${_fin}. sat %1" T)
kept_read_infinite(entry_starred_back
	"G (o1[t-1*]:sbf = 1 || o2[t-1]:sbf = 1). ${_fin}. sat %1" T)
kept_read_infinite(entry_ahead "G (o1[t+1]:sbf = 1). ${_fin}. sat %1" F)
kept_read_infinite(entry_ahead_with_input
	"G (i1[t]:sbf = 0 || o1[t+1]:sbf = 1). ${_fin}. realizable %1" F)
kept_read_infinite(entry_in_a_formula
	"G (o1[t+1*]:sbf = 1). ${_fin}. sat (%1) && o2[0]:sbf = 0" T)
kept_read_infinite(entry_ahead_and_forth
	"${_fin}. G (o1[t+1]:sbf = 1). ${_inf}. sat %1" T)
kept_read_infinite(entry_float_ahead_and_forth
	"${_fin}. G (o1[t+1]:f16 < {1.0}:f16). ${_inf}. sat %1" T)
kept_read_refused(entry_back_and_forth
	"${_fin}. G (o1[t-1]:sbf = 1). ${_inf}. sat %1" "${_before_zero}")
kept_read_refused(entry_float_back_and_forth
	"${_fin}. G (o1[t-1]:f16 < {1.0}:f16). ${_inf}. sat %1" "${_before_zero}")
kept_read_infinite(entry_float_bits
	"G (bits(o1[t+1]:f16) = {0}:bv[16]). ${_fin}. sat %1" F)
kept_read_infinite(entry_without_other_steps
	"G (o1[t]:sbf = 1). n %1. ${_fin}. sat %2" T)
# an order over the bits no longer says what was asked: the entry is read as typed
kept_read_infinite(entry_float "G (o1[t-1]:f16 < {1.0}:f16). ${_fin}. sat %1" F)
kept_read_infinite(entry_float_at_least
	"G (o1[t-1]:f16 >= {0.0}:f16). ${_fin}. sat %1" T)
kept_read_infinite(entry_float_ahead
	"G (o1[t+1]:f16 < {1.0}:f16). ${_fin}. sat %1" F)
kept_read_infinite(entry_float_in_a_formula
	"G (o1[t-1]:f16 < {1.0}:f16). ${_fin}. sat (%1) && o2[0]:sbf = 0" F)
kept_read_infinite(entry_float_order_of_bits
	"G (bits(o1[t+1]:f16) <= {3}:bv[16]). ${_fin}. sat %1" T)
kept_read_infinite(entry_int_above_the_largest
	"G (o1[t+1*]:int[4] > {7}:int[4]). ${_fin}. sat %1" T)
kept_read_infinite(entry_int_at_most_itself
	"G (o1[t+1*]:int[4] <= o1[t+1*]:int[4]). ${_fin}. sat %1" F)
kept_read_infinite(entry_int_min
	"G (min(o1[t+1]:int[4], {-8}:int[4]) = {-8}:int[4]). ${_fin}. sat %1" F)
kept_read_infinite(entry_int_among_several_commands
	"rounding up. G (o1[t+1*]:int[4] > {7}:int[4]). ${_fin}. sat %1" T)
kept_read_infinite(entry_int_with_its_time_open
	"o1[t+1*]:int[4] > {7}:int[4]. ${_fin}. sat G %1" T)
kept_read_infinite(entry_float_with_its_time_open
	"o1[t-1]:f16 < {1.0}:f16. ${_fin}. sat G %1" F)
kept_read_infinite(entry_int_infinite
	"G (o1[t]:int[4] <= {7}:int[4]). sat %1" T)
kept_read_infinite(int_read_before_the_setting_on_its_line
	"${_fin}. sat G (o1[t-1*]:int[4] > {7}:int[4])" T)
# a result that says which steps exist is read again as it stands
kept_read_test(entry_of_the_last_step
	"n G (o1[t+1]:sbf != o1[t+1]:sbf). sat %1" T)
kept_read_test(entry_of_the_last_step_in_a_formula
	"n G (o1[t+1]:sbf != o1[t+1]:sbf). sat (%1) && o2[0]:sbf = 0" T)
kept_read_test(entry_of_a_last_step
	"n F ((o1[t+1]:sbf != o1[t+1]:sbf) && o2[t]:sbf = 0). sat %1" T)
# and when another mode asks for its text
kept_read_test(entry_of_the_last_step_under_overflow_off
	"n G (o1[t+1]:sbf != o1[t+1]:sbf). overflow off. sat %1" T)
kept_read_test(entry_of_the_last_step_in_a_constant
	"n G (o1[t+1]:sbf != o1[t+1]:sbf). sat { %1 }:tau != 0" T)
# The result of a command stands for its text, as a line does. A read back stays one,
# and is false at step 0. The normal form of a read ahead says over infinite traces that
# o1 is below 1 from step 1 on, which finite traces can meet.
kept_read_infinite(entry_derived
	"G (o1[t-1]:sbf = 1). n %1. ${_fin}. sat %" F)
kept_read_infinite(entry_derived_float
	"G (o1[t+1]:f16 < {1.0}:f16). n %1. ${_fin}. sat %" T)
kept_read_infinite(entry_ahead_in_a_constant
	"G (o1[t+1]:sbf = 1). ${_fin}. sat { %1 }:tau != 0" F)

# --- the body of a definition, read under the semantics of its call ---
kept_read_infinite(body_read_finite_called_infinite
	"${_fin}. c(x) := o1[t+1]:sbf = x. ${_inf}. sat G c(1)" T)
kept_read_infinite(body_read_infinite_called_finite
	"c(x) := o1[t-1]:sbf = x. ${_fin}. sat G c(1)" F)
kept_read_infinite(body_starred_read_infinite_called_finite
	"c(x) := o1[t+1*]:sbf = x. ${_fin}. sat G c(1)" T)
kept_read_infinite(body_folded_infinite_called_finite
	"c(x:sbf) := x = x. ${_fin}. sat G c(o1[t-1]:sbf)" F)
kept_read_infinite(float_body_read_finite_called_infinite
	"${_fin}. c(x:sbf) := o1[t+1]:f16 < {1.0}:f16 && x = 0. ${_inf}. sat G c(0)" T)
kept_read_test(body_with_covered_read
	"c(x) := [t > 0] -> o1[t-1]:sbf = x. sat G c(1)" T)
kept_read_test(float_body
	"c(x:sbf) := o1[t-1]:f16 < {1.0}:f16 && x = 0. sat G c(0)" F)
kept_read_test(float_body_at_least
	"c(x:sbf) := o1[t-1]:f16 >= {0.0}:f16 && x = 0. sat G c(0)" T)
kept_read_infinite(float_body_read_infinite_called_finite
	"c(x:sbf) := o1[t-1]:f16 < {1.0}:f16 && x = 0. ${_fin}. sat G c(0)" F)
kept_read_infinite(float_body_read_infinite_with_an_argument
	"c(x:f16) := x < {1.0}:f16. ${_fin}. sat G c(o1[t-1]:f16)" F)
kept_read_infinite(int_body_read_infinite_called_finite
	"c(x:int[4]) := x > {7}:int[4]. ${_fin}. sat G c(o1[t-1*]:int[4])" T)
kept_read_infinite(int_min_body_read_infinite_called_finite
	"c(x:int[4]) := min(x, {-8}:int[4]) = {-8}:int[4]. ${_fin}. sat G c(o1[t-1]:int[4])" F)
kept_read_infinite(int_body_read_finite_called_infinite
	"${_fin}. c(x:int[4]) := min(x, {-8}:int[4]) = {-8}:int[4]. ${_inf}. sat G c(o1[t]:int[4])" T)
kept_read_test(bits_order_in_a_body
	"p(x:f16) := bits(x) < {3}:bv[16]. sat G p(o1[t-1]:f16)" F)
kept_read_test(bits_order_in_a_body_at_most
	"p(x:f16) := bits(x) <= {3}:bv[16]. sat G p(o1[t-1]:f16)" T)
kept_read_infinite(bits_order_in_a_body_read_infinite
	"p(x:f16) := bits(x) < {3}:bv[16]. ${_fin}. sat G p(o1[t-1]:f16)" F)
kept_read_infinite(float_body_read_infinite_now
	"c(x:f16) := x < {1.0}:f16. ${_fin}. sat G c(o1[t]:f16)" T)

# --- a read in the argument of a call, which the body can fold away ---
kept_read_test(equal_arguments_back
	"p(x:sbf, y:sbf) := x = y. sat G p(o1[t-1]:sbf, o1[t-1]:sbf)" F)
kept_read_test(equal_arguments_ahead
	"p(x:sbf, y:sbf) := x = y. sat G p(o1[t+1]:sbf, o1[t+1]:sbf)" F)
kept_read_test(unequal_arguments_back
	"p(x:sbf, y:sbf) := x != y. sat G p(o1[t-1]:sbf, o1[t-1]:sbf)" T)
kept_read_test(equal_arguments_now
	"p(x:sbf, y:sbf) := x = y. sat G p(o1[t]:sbf, o1[t]:sbf)" T)
kept_read_test(starred_arguments
	"p(x:sbf, y:sbf) := x = y. sat G p(o1[t-1*]:sbf, o1[t-1*]:sbf)" T)
kept_read_test(argument_through_another_call
	"p(x:sbf, y:sbf) := x = y. q(z:sbf) := p(z, z). sat G q(o1[t-1]:sbf)" F)
kept_read_test(argument_of_a_repeated_parameter
	"h(x:sbf, x:sbf) := x = 0. sat G h(o1[t-1]:sbf, o1[t-1]:sbf)" F)
kept_read_test(argument_split_by_the_body
	"z(x:bv[1]) := x = 0 || x = 1. sat G z(o1[t-1]:bv[1])" F)
kept_read_test(argument_in_a_constant
	"z(x:bv[1]) := x = 0 || x = 1. sat { G z(o1[t+1]:bv[1]) }:tau != 0" F)
kept_read_test(argument_in_a_constant_now
	"z(x:bv[1]) := x = 0 || x = 1. sat { G z(o1[t]:bv[1]) }:tau != 0" T)
# The two reads only meet in the expanded comparison. Both lack step -1.
kept_read_refused(argument_beside_a_starred_read
	"c(x:sbf) := o1[t-1*]:sbf = x. sat G c(o2[t-1]:sbf)"
	"two orders give T and F" TAU_LTL_SEMANTICS=finite)
kept_read_test(argument_now_beside_a_starred_read
	"c(x:sbf) := o1[t-1*]:sbf = x. sat G c(o2[t]:sbf)" T)
# bodies that are T or F for every value of the argument
kept_read_test(argument_equal_to_itself
	"e(x:sbf) := x = x. sat G e(o1[t-1]:sbf)" F)
kept_read_test(argument_unequal_to_itself
	"e(x:sbf) := x != x. sat G e(o1[t-1]:sbf)" T)
kept_read_test(argument_in_a_zero_term
	"e(x:sbf) := (x & 0) = 0. sat G e(o1[t-1]:sbf)" F)
kept_read_test(argument_beside_another_definition
	"h(x:sbf, x:sbf) := x = 0. e(x:sbf) := x = x. sat G e(o1[t-1]:sbf)" F)
kept_read_test(function_body_with_a_read
	"g(x:sbf) := o1[t-1]:sbf & x. sat G (g(0) = 0)" F)
kept_read_test(function_argument
	"g(x:sbf) := x & x'. sat G (g(o1[t+1]:sbf) = 0)" F)
kept_read_test(float_argument
	"p(x:f16) := x < {1.0}:f16. sat G p(o1[t-1]:f16)" F)
kept_read_test(float_argument_at_most
	"p(x:f16) := x <= {1.0}:f16. sat G p(o1[t-1]:f16)" T)
kept_read_test(int_argument
	"p(x:int[4]) := x <= {7}:int[4]. sat G p(o1[t-1*]:int[4])" F)
kept_read_test(float_argument_now
	"p(x:f16) := x < {1.0}:f16. sat G p(o1[t]:f16)" T)
# in a formula given back already an order is written over the bits
kept_read_refused(float_substituted
	"subst (G (x:f16 < {1.0}:f16)) [x:f16 / o1[t+1]:f16]"
	"${_float_order}" TAU_LTL_SEMANTICS=finite)

# --- a recurrence, whose fixed point folds each round ---
set(_r "r[n](x:sbf) := r[n-1](x) && o1[t]:sbf = x. r[0](x:sbf) := T")
kept_read_test(recurrence_now "${_r}. sat G r(1)" T)
kept_read_test(recurrence_with_index "${_r}. sat G r[2](o2[t-1]:sbf)" F)
kept_read_test(recurrence_at_its_base "${_r}. sat G r[0](o2[t-1]:sbf)" T)
foreach(_at "back|t-1" "ahead|t+1")
	string(REPLACE "|" ";" _at "${_at}")
	list(GET _at 0 _n)
	list(GET _at 1 _t)
	kept_read_test(recurrence_reads_${_n}
		"r[n](x:sbf) := r[n-1](x) && o1[${_t}]:sbf = x. r[0](x:sbf) := T. sat G r(1)" F)
	kept_read_test(recurrence_starred_${_n}
		"r[n](x:sbf) := r[n-1](x) && o1[${_t}*]:sbf = x. r[0](x:sbf) := T. sat G r(1)" T)
	kept_read_refused(recurrence_argument_${_n} "${_r}. sat G r(o2[${_t}]:sbf)"
		"the fixed point of a recurrence is not computed yet"
		TAU_LTL_SEMANTICS=finite)
	# the value of a function that reads another step is one of another step
	kept_read_refused(recurrence_argument_of_a_function_${_n}
		"f(y:sbf) := o3[${_t}]:sbf & y. r[n](x:sbf) := r[n-1](x) && x = x. r[0](x:sbf) := T. sat G r(f(1))"
		"the fixed point of a recurrence is not computed yet"
		TAU_LTL_SEMANTICS=finite)
	# a definition in its body is expanded first
	kept_read_test(recurrence_calls_a_definition_${_n}
		"h(y:sbf) := y = 0. s[n](x:sbf) := s[n-1](x) && h(o3[${_t}]:sbf). s[0](x:sbf) := T. sat G s(1)" F)
	kept_read_test(recurrence_calls_a_definition_starred_${_n}
		"h(y:sbf) := y = 0. s[n](x:sbf) := s[n-1](x) && h(o3[${_t}*]:sbf). s[0](x:sbf) := T. sat G s(1)" T)
	kept_read_test(recurrence_calls_a_definition_unequal_${_n}
		"h(y:sbf) := y != y. s[n](x:sbf) := s[n-1](x) && h(o3[${_t}]:sbf). s[0](x:sbf) := T. sat F s(1)" T)
	# f is 1 whatever it reads, so with a read a step back a round is a time constraint
	# alone. Its value at step zero is false on every finite trace.
	kept_read_test(recurrence_calls_a_function_${_n}
		"f(y:sbf) := y | y'. s[n](x:sbf) := s[n-1](x) && f(o3[${_t}]:sbf) = x. s[0](x:sbf) := T. sat G s(1)" F)
	kept_read_refused(recurrence_calls_a_recurrence_${_n}
		"${_r}. s[n](x:sbf) := s[n-1](x) && r(o3[${_t}]:sbf). s[0](x:sbf) := T. sat G s(1)"
		"the fixed point of a recurrence is not computed yet"
		TAU_LTL_SEMANTICS=finite)
endforeach()

# --- two rounds of a recurrence are compared at every step of every trace ---
#
# round_test(<name> <definitions> <verdicts> <verdicts over finite traces> <question>...):
# a verdict, T or F, for each question. The verdicts are those of a search over all short
# traces.
function(round_test name definitions infinite finite)
	foreach(_sem infinite finite)
		set(_cmd "set ltl-semantics ${_sem}. ${definitions}")
		set(_expected "")
		set(_i 0)
		foreach(_question IN LISTS ARGN)
			string(SUBSTRING "${${_sem}}" ${_i} 1 _verdict)
			math(EXPR _i "${_i} + 1")
			string(APPEND _cmd ". ${_question}")
			# an answer that is in the history already has its old number
			string(APPEND _expected ".*%[0-9]+: ${_verdict}[\r\n]")
		endforeach()
		add_repl_test(ltl_finite_kept_reads-round_${name}_${_sem} "${_cmd}"
			"${_expected}" FAIL_REGEX "could not be decided" REQUIRES ltlsynt)
	endforeach()
endfunction()
set(_o1 "o1[t]:sbf = 0")
set(_o2 "o2[t]:sbf = 0")
set(_x "o1[t]:sbf = x")
set(_same "r[n](x:sbf) := r[n-1](x)")

# time constraints say when, and are related to each other as the steps are
round_test(constraint_beside_a_stream "${_same} && ([t < 1] || ${_x}). r[0](x:sbf) := T" TF TF
	"sat (G r(1)) && o1[0]:sbf = 0" "sat (G r(1)) && o1[1]:sbf = 0")
# the fixed point holds at the step it is asked at, not at each
round_test(constraint_alone "${_same} && ([t < 1] || x = 0). r[0](x:sbf) := T" TF TT
	"sat F r(1)" "sat G r(1)")
round_test(from_a_step_on "${_same} && [t >= 1]. r[0](x:sbf) := T" TF TF
	"sat F r(1)" "sat G r(1)")
# every round is [t < 1]
round_test(two_constraints "r[n](x:sbf) := [t < 1] && (!r[n-1](x) || [t < 2]). r[0](x:sbf) := T"
	TFT TTT "sat F r(1)" "sat G r(1)" "sat G (r(1) || [t >= 1])")
round_test(two_constraints_and_a_stream
	"r[n](x:sbf) := [t < 1] && (!r[n-1](x) || [t < 2]) && (${_o1} || o1[t]:sbf = 1). r[0](x:sbf) := T"
	TF TT "sat F r(1)" "sat G r(1)")
# o1[0] and o1[t] are one value at step 0
round_test(fixed_and_moving_read
	"r[n](x:sbf) := [t < 1] && ${_o1} && (!r[n-1](x) || o1[0]:sbf = 0). r[0](x:sbf) := T"
	T T "sat F r(1)")
round_test(stream_kept_from_a_step_on
	"${_same} && ([t < 1] || o1[t]:sbf = o1[0]:sbf). r[0](x:sbf) := T" TF TF
	"sat G r(1)" "sat (G r(1)) && o1[0]:sbf = 0 && o1[2]:sbf = 1")

set(_every_other "r[n](x:sbf) := r[n-2](x)")
# o1[t+1] at step 1 is o1[2]
round_test(next_step_beside_a_constraint
	"${_same} && ([t < 1] || o1[t+1]:sbf = x). r[0](x:sbf) := [t < 1] || ${_x}" FT FT
	"sat (F (r(1) && [t = 1])) && o1[2]:sbf = 0" "sat (F (r(1) && [t = 1])) && o1[2]:sbf = 1")
# every read of the two is ahead: they are equal
round_test(next_step_and_a_fixed_step
	"${_every_other}. r[0](x:sbf) := [t < 1] && o1[t+1]:sbf = x. r[1](x:sbf) := [t < 1] && o1[1]:sbf = x"
	T T "sat F r(1)")

# A variable bound outside the call stays free in the round.
# It can have any value of its type.
foreach(_type sbf "bv[8]" qlt str tau)
	string(REGEX REPLACE "[^a-z0-9]" "" _name "${_type}")
	round_test(free_argument_of_${_name}
		"r[n](x:${_type}) := r[n-1](x) && ([t < 1] || o1[t]:${_type} = x). r[0](x:${_type}) := T"
		TF TF "sat F ex y (o1[t]:${_type} != y && r(y))"
		"sat (G ex y (o1[t]:${_type} != y && r(y))) && F [t = 1]")
endforeach()
round_test(free_argument_beside_a_bound_variable
	"${_same} && ([t < 1] || ex z o1[t]:sbf = z & x). r[0](x:sbf) := T" TF TF
	"sat (G ex y (o1[t]:sbf != y && r(y))) && F [t = 1]"
	"sat (G ex y (o1[t]:sbf != 0 && y:sbf = 0 && r(y))) && F [t = 1]")

set(_first "${_same} && ([t >= 1] || ${_o2}). r[0](x:sbf) := [t < 1] || o1[t-1]:sbf = x")
set(_after "G ([t < 1] || o1[t-1]:sbf = 1)")
add_repl_test(ltl_finite_kept_reads-round_reads_back_and_differs_at_step_0
	"${_first}. sat { G r(1) }:tau = { ${_after} }:tau. sat { G r(1) }:tau = { (${_after}) && o2[0]:sbf = 0 }:tau"
	".*%[0-9]+: F[\r\n].*%[0-9]+: T[\r\n]" FAIL_REGEX "could not be decided")
# the comparison is no part of the run
add_repl_test(ltl_finite_kept_reads-round_in_a_run
	"${_same} && ([t < 1] || ${_x}). r[0](x:sbf) := T. run 3 steps G r(1)"
	"o1\\[1\\] := 1[\r\n].*o1\\[2\\] := 1[\r\n]" FAIL_REGEX "could not be decided")
# Repeating a time constraint changes nothing.
round_test(constraint_repeated "w[0]() := [t < 2]. w[n]() := w[n-1]() || [t < 2]" FT TT
	"sat G w()" "sat F w()")
round_test(constraint_of_a_later_step "r[0]() := [t < 1]. r[n]() := r[n-1]()" TF TT
	"sat F r()" "sat G r()")
# One meaning in many writings, each a recurrence of its own in one session: all are decided,
# with one answer. The steps are read once as they are and once doubled.
#
# round_writings(<name> <base> <verdict> <question> <round>...): R stands for the round before
# in a round, and for the call in the question
function(round_writings name base verdict question)
	set(_cmd "")
	set(_expected "")
	set(_i 0)
	foreach(_round IN LISTS ARGN)
		math(EXPR _i "${_i} + 1")
		string(REPLACE "R" "w${_i}[n-1]()" _step "${_round}")
		string(REPLACE "R" "w${_i}()" _ask "${question}")
		string(APPEND _cmd "w${_i}[0]() := ${base}. w${_i}[n]() := ${_step}. ${_ask}. ")
		string(APPEND _expected ".*%[0-9]+: ${verdict}[\r\n]")
	endforeach()
	add_repl_test(ltl_finite_kept_reads-round_writings_${name} "${_cmd}"
		"${_expected}" FAIL_REGEX "could not be decided" REQUIRES ltlsynt)
endfunction()
foreach(_k 2 4)
	math(EXPR _less "${_k} - 1")
	math(EXPR _more "${_k} + 1")
	set(_before "[t < ${_k}]")
	set(_writings "R || ${_before}" "${_before} || R" "!(!R && [t >= ${_k}])" "[t >= ${_k}] -> R"
		"R || ${_before} || [t < ${_less}]" "R || [t < ${_less}] || [t = ${_less}]"
		"R || (${_before} && [t < ${_more}])" "(R && ${_before}) || ${_before}" "R || [t <= ${_less}]"
		"!([t > ${_less}]) || R" "R || (${_before} && (${_o1} || o1[t]:sbf != 0))" "R || (R && ${_o1}) || ${_before}")
	round_writings(of_a_constraint_${_k} "${_before}" F "sat G R" ${_writings})
	round_writings(of_a_constraint_sometimes_${_k} "${_before}" T "sat F R" ${_writings})
endforeach()

kept_read_test(recurrence_argument_of_a_function_now
	"f(y:sbf) := o3[t]:sbf & y. r[n](x:sbf) := r[n-1](x) && x = x. r[0](x:sbf) := T. sat G r(f(1))" T)

# --- a definition without types, typed with the constant that calls it ---
#
# `<=` is the negation of `>` over `bv[2]`, true where a step is missing, and the
# equation `x & y' = 0` over sbf, false there.
foreach(_at "back|t-1" "ahead|t+1")
	string(REPLACE "|" ";" _at "${_at}")
	list(GET _at 0 _n)
	list(GET _at 1 _t)
	set(_p "p() := G o1[${_t}] <= o2[t]")
	set(_bv "o1[0]:bv[2] = {1}:bv[2] && o2[0]:bv[2] = {0}:bv[2]")
	kept_read_test(typeless_order_of_numbers_${_n}
		"${_p}. sat { p() && ${_bv} }:tau != 0" T)
	kept_read_test(typeless_order_of_numbers_in_a_meet_${_n}
		"${_p}. sat { p() && ${_bv} }:tau & { o3[0]:sbf = 1 }:tau != 0" T)
	kept_read_test(typeless_order_of_sets_${_n}
		"${_p}. sat { p() && o1[0]:sbf = 1 && o2[0]:sbf = 0 }:tau != 0" F)
	kept_read_test(typeless_strict_order_of_numbers_${_n}
		"p() := G o1[${_t}] > o2[t]. sat { p() && ${_bv} }:tau != 0" F)
	kept_read_test(function_${_n}
		"k():f16 := o2[${_t}]. sat { G o1[t]:f16 = k() }:tau != 0" F)
	kept_read_test(function_unequal_${_n}
		"k():f16 := o2[${_t}]. sat { G o1[t]:f16 != k() }:tau != 0" T)
	# in a recurrence the order would be constrained before it has a type
	set(_r "r[n]() := r[n-1](). r[0]() := o1[${_t}]")
	set(_ask "sat { (G r()) && o1[0]:bv[2] = {1}:bv[2] }:tau != 0")
	foreach(_op "less_or_equal|<=" "greater_or_equal|>=")
		string(REPLACE "|" ";" _op "${_op}")
		list(GET _op 0 _name)
		list(GET _op 1 _sym)
		kept_read_test(typeless_${_name}_in_a_recurrence_${_n}
			"${_r} ${_sym} o2[t]. ${_ask}" T)
		kept_read_test(typed_${_name}_in_a_recurrence_${_n}
			"${_r}:bv[2] ${_sym} o2[t]:bv[2]. ${_ask}" T)
	endforeach()
	kept_read_test(typeless_less_in_a_recurrence_${_n}
		"${_r} < o2[t]. ${_ask}" F)
	# a recurrence that is not called refuses nothing
	kept_read_test(typeless_order_in_another_recurrence_${_n}
		"${_r} <= o2[t]. s[n]() := s[n-1](). s[0]() := o1[t]:bv[2] = {1}:bv[2]. sat { G s() }:tau != 0" T)
endforeach()
# so where the body reads no other step
set(_bv "o1[0]:bv[2] = {1}:bv[2] && o2[0]:bv[2] = {2}:bv[2]")
kept_read_test(typeless_order_of_numbers_now
	"p() := G o1[t] <= o2[t]. sat { p() && ${_bv} }:tau != 0" T)
kept_read_test(typeless_order_of_numbers_now_broken
	"p() := G o1[t] > o2[t]. sat { p() && ${_bv} }:tau != 0" F)
kept_read_test(typeless_order_of_numbers_now_negated
	"p() := G !(o1[t] <= o2[t]). sat { p() && ${_bv} }:tau != 0" F)

# --- an entry inside a constant, and what is printed, as typed ---
kept_read_test(entry_float_in_a_constant
	"G (o1[t-1]:f16 < {1.0}:f16). sat { %1 }:tau != 0" F)
kept_read_test(entry_float_in_a_constant_at_least
	"G (o1[t-1]:f16 >= {0.0}:f16). sat { %1 }:tau != 0" T)
# No finite trace has a next step at its last step. Even equality
# with itself is false there. A starred read makes the equality true.
foreach(_case "plain|o1[t+1]:bv[1] = 0|T"
	"self|o1[t+1]:bv[1] = o1[t+1]|T" "star|o1[t+1*]:bv[1] = 0|F")
	string(REPLACE "|" ";" _parts "${_case}")
	list(GET _parts 0 _name)
	list(GET _parts 1 _read)
	list(GET _parts 2 _answer)
	add_repl_test(ltl_finite_kept_reads-quotation_${_name}
		"{ always ${_read} }:tau = 0. sat %1"
		"%1: .*o1\\[t\\+1.*%2: ${_answer}[\r\n]" NO_TRACE
		ENV TAU_LTL_SEMANTICS=finite FAIL_REGEX "o__ltl_alive|Error" REQUIRES bv ltlsynt)
endforeach()
add_repl_test(ltl_finite_kept_reads-definition_printed_as_typed
	"c(x:sbf) := o1[t+1]:f16 < {1.0}:f16 && x = 0"
	"\\[1\\] c[^\r\n]*:= [(]?o1\\[t\\+1\\]:f16 < " ENV TAU_LTL_SEMANTICS=finite
	FAIL_REGEX "o__ltl_alive|Error" REQUIRES bv)
add_repl_test(ltl_finite_kept_reads-explicit_entry_as_typed
	"G (o1[t+1]:f16 < {1.0}:f16). explicit %1"
	"%1: [^\r\n]*[\r\n]+always o1\\[t\\+1\\]:f16 < " ENV TAU_LTL_SEMANTICS=finite
	FAIL_REGEX "explicit %1.*o__ltl_alive|Error" REQUIRES bv)

# --- explicit reads the types it does not print ---
#
# Over `bv[2]` `<=` is the negation of `>`, true at step 0; over sbf it is the
# equation `x & y' = 0`, false there.
add_repl_test(ltl_finite_kept_reads-explicit_order_with_a_type_elsewhere
	"explicit F ([t = 0] && o2[t]:bv[2] = 1 && o1[t-1] <= o2[t])"
	"\\[t < 1\\] \\|\\| o1\\[t-1\\] <= o2\\[t\\]"
	ENV TAU_LTL_SEMANTICS=finite REQUIRES bv)
add_repl_test(ltl_finite_kept_reads-explicit_float_test
	"explicit G flt(o1[t-1]:f16, {1.0}:f16)"
	"\\[t >= 1\\] && flt\\(o1\\[t-1\\]:f16"
	ENV TAU_LTL_SEMANTICS=finite REQUIRES bv)
add_repl_test(ltl_finite_kept_reads-explicit_order_of_sbf
	"explicit F ([t = 0] && o2[t]:sbf = 1 && o1[t-1] <= o2[t])"
	"\\[t >= 1\\] && o1\\[t-1\\] <= o2\\[t\\]"
	ENV TAU_LTL_SEMANTICS=finite)

# --- solve and lgrs find values: each read is a variable ---

# solve_test(<name> <cmd> <answer> [<var>=<value> ...])
function(solve_test name cmd answer)
	if(ARGN)
		set(_env ENV ${ARGN})
	endif()
	add_repl_test(ltl_finite_kept_reads-solve_${name} "${cmd}" "${answer}"
		${_env} FAIL_REGEX "Error|o__ltl_alive|no solution|not reused"
		REQUIRES bv)
endfunction()
set(_f TAU_LTL_SEMANTICS=finite)
set(_o1 "o1\\[t-1\\]")
solve_test(back "solve o1[t-1]:sbf = 1" "${_o1}:sbf := { 1 }" ${_f})
solve_test(ahead "solve o1[t+1]:sbf = 1" "o1\\[t\\+1\\]:sbf := { 1 }" ${_f})
solve_test(hold "solve o1[t]:sbf = o1[t-1]:sbf" "${_o1}:sbf := " ${_f})
solve_test(counter "solve o1[t]:bv[4] = o1[t-1]:bv[4] + { 1 }:bv[4]"
	"${_o1}:bv\\[4\\] := " ${_f})
solve_test(call "c(x) := o1[t-1]:sbf = x. solve c(0)" "${_o1}:sbf := { 0 }" ${_f})
solve_test(entry "o1[t-1]:sbf = 1 && x:sbf = 0. solve %1" "${_o1}:sbf := { 1 }" ${_f})
solve_test(entry_ahead "o1[t+1]:sbf = 1 && x:sbf = 0. solve %1"
	"o1\\[t\\+1\\]:sbf := { 1 }" ${_f})
solve_test(entry_derived "o1[t-1]:sbf = 1 && x:sbf = 0. dnf %1. solve %"
	"${_o1}:sbf := { 1 }" ${_f})
solve_test(entry_derived_infinite
	"o1[t-1]:sbf = 1 && x:sbf = 0. dnf %1. ${_fin}. solve (%) && o2[t]:sbf = 1"
	"${_o1}:sbf := { 1 }")
solve_test(minimum "solve --min (o1[t-1]:bv[4] >= { 3 }:bv[4])"
	"${_o1}:bv\\[4\\] := { 3 }" ${_f})
solve_test(float "solve o1[t-1]:f16 < { 1.0 }:f16" "${_o1}:f16 := " ${_f})
solve_test(lgrs "lgrs o1[t-1]:sbf & x:sbf = 0" "${_o1}:sbf := " ${_f})
# a time constraint of the user has no value to find, over any traces
kept_read_refused(solve_time_constraint
	"solve [t >= 1] && o1[t-1]:sbf = 1" "non-equation term"
	TAU_LTL_SEMANTICS=finite)
kept_read_refused(lgrs_time_constraint
	"lgrs [t >= 1] && o1[t-1]:sbf = 1" "lgrs takes one equation"
	TAU_LTL_SEMANTICS=finite)
