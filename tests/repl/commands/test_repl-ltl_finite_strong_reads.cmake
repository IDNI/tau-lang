#
# ltl-semantics finite: a comparison that reads past the end of the trace
# (`x[t+k]` at one of the last k steps, `x[k]` on a trace that ends before
# step k) makes an atomic relation false there (`=`, and `<`, `>` on a total
# order), and a comparison that abbreviates its negation true (`!=` is
# `!(=)`, as under the start-at-zero rule before step 0). A starred read,
# `x[t+k*]` or `x[k*]`, is weak: its comparison is true there. This follows the strong and weak next of LTL
# on finite traces (Ohad's suggestion of 4 December). Before, a value past
# the end was true under an obligation and false under a witness (the
# "polarity rule"), so `realizable G(o1[t] = i1[t+1])` was T: the last step
# asked nothing. On infinite traces no read falls past the end, and a
# starred read means the same as a plain one.
#

include(add_repl_test)
include(tau_repl_pack)

# Crashes, assertions and UNKNOWN fail a case besides the default words.
set(_strong_fail
	"${TAU_REPL_DEFAULT_FAIL_REGEX}|ssertion|terminate called|Segmentation|Aborted|UNKNOWN")

# strong_read_test(<name> <cmd> <verdict> [infinite]): the verdict of the
# one command, over finite traces unless the last argument is "infinite".
function(strong_read_test name cmd verdict)
	set(_env ENV TAU_LTL_SEMANTICS=finite)
	if(ARGN STREQUAL "infinite")
		set(_env ENV TAU_LTL_SEMANTICS=infinite)
	endif()
	set(_answer "%1: ${verdict}[\r\n]")
	if(verdict STREQUAL "divisor")
		set(_answer "the divisor can be 0")
		set(_strong_fail "%[0-9]+: [TF]|Assertion|Segmentation fault")
	elseif(verdict STREQUAL "ambiguous")
		set(_answer "two orders give T and F")
		set(_strong_fail "%[0-9]+: [TF]|Assertion|Segmentation fault")
	endif()
	# by the direct fixpoint route and by the LTL pipeline
	add_repl_test(ltl_finite_strong_reads-${name} "${cmd}"
		"${_answer}" NO_TRACE ${_env}
		FAIL_REGEX "${_strong_fail}" REQUIRES bv)
	add_repl_test(ltl_finite_strong_reads-${name}-ltlsynt "${cmd}"
		"${_answer}" NO_TRACE ${_env} TAU_LTL_FIXPOINT_ROUTE=off
		FAIL_REGEX "${_strong_fail}" REQUIRES ltlsynt bv)
endfunction()

# Wrong before: the last step read past the end and asked nothing.
strong_read_test(next_input_obligation
	"realizable G(o1[t]:bv[1] = i1[t+1]:bv[1])" F)
strong_read_test(next_output_obligation
	"sat G(o1[t]:bv[1] = o1[t+1]:bv[1])" F)
strong_read_test(next_output_negated
	"sat G([t = 0]) && !G(o1[t]:bv[1] = o1[t+1]:bv[1])" T)
strong_read_test(fixed_step_one_step_trace
	"sat G([t = 0]) && G(o1[t]:bv[1] = o2[1]:bv[1])" F)
strong_read_test(next_tautology
	"sat G([t = 0]) && G(o1[t+1]:bv[1] = o1[t+1]:bv[1])" F)
strong_read_test(fixed_tautology
	"sat G([t = 0]) && G(o8[3]:bv[1] = o8[3]:bv[1])" F)

# At the end of a one-step trace an atomic comparison is false and `!=`,
# which abbreviates `!(=)`, is true, as are the negations; starred, the
# atomic comparison is true and `!=` false. On a total order (bv) the
# atomic relations are `=`, `<` and its converse `>`; `>=`, `<=`, `!<` and
# `!>` are negations (true at the end), `!<=` and `!>=` the strong `>` and
# `<`. In a Boolean algebra (sbf) `<=` is an equation, strong like `=`.
set(_one "G([t = 0])")
set(_a "o1[t+1]:bv[1]")
set(_b "o2[t+1]:bv[1]")
strong_read_test(end_equal
	"sat ${_one} && G(${_a} = ${_b})" F)
strong_read_test(end_unequal
	"sat ${_one} && G(${_a} != ${_b})" T)
strong_read_test(end_not_equal
	"sat ${_one} && G(!(${_a} = ${_b}))" T)
strong_read_test(end_not_unequal
	"sat ${_one} && G(!(${_a} != ${_b}))" F)
strong_read_test(end_equal_witness
	"sat ${_one} && F(${_a} = ${_b})" F)
strong_read_test(end_not_equal_witness
	"sat ${_one} && F(!(${_a} = ${_b}))" T)
set(_aw "o1[t+1*]:bv[1]")
set(_bw "o2[t+1*]:bv[1]")
strong_read_test(end_equal_starred
	"sat ${_one} && G(${_aw} = ${_bw})" T)
strong_read_test(end_unequal_starred
	"sat ${_one} && G(${_aw} != ${_bw})" F)
strong_read_test(end_not_equal_starred
	"sat ${_one} && G(!(${_aw} = ${_bw}))" F)
strong_read_test(end_equal_starred_witness
	"sat ${_one} && F(${_aw} = ${_bw})" T)
set(_x "o1[t+1]:bv[2]")
set(_y "o2[t+1]:bv[2]")
strong_read_test(end_greater_equal
	"sat ${_one} && G(${_x} >= ${_y})" T)
strong_read_test(end_less_equal
	"sat ${_one} && G(${_x} <= ${_y})" T)
strong_read_test(end_greater
	"sat ${_one} && G(${_x} > ${_y})" F)
strong_read_test(end_negated_less_equal
	"sat ${_one} && G(${_x} !<= ${_y})" F)
strong_read_test(end_less_equal_sbf
	"sat ${_one} && G(o1[t+1]:sbf <= o2[t+1]:sbf)" F)
strong_read_test(end_not_less_equal_sbf
	"sat ${_one} && G(!(o1[t+1]:sbf <= o2[t+1]:sbf))" T)
strong_read_test(end_not_less
	"sat ${_one} && G(!(${_x} < ${_y}))" T)
strong_read_test(end_negated_less
	"sat ${_one} && G(${_x} !< ${_y})" T)
strong_read_test(end_less_or_greater_equal
	"sat ${_one} && G(${_x} < ${_y} || ${_x} >= ${_y})" T)
strong_read_test(end_less_or_greater
	"sat ${_one} && G(${_x} < ${_y} || ${_x} > ${_y} || ${_x} = ${_y})" F)
strong_read_test(end_fixed_unequal
	"sat ${_one} && G(o1[1]:bv[1] != 1)" T)
strong_read_test(end_fixed_equal
	"sat ${_one} && G(o1[1]:bv[1] = 1)" F)
strong_read_test(end_fixed_input_unequal
	"realizable G(i1[3]:bv[1] != 1)" T)

# With both missing the orders disagree. With only the star missing both give T.
strong_read_test(mixed_plain_missing
	"sat ${_one} && G(o1[t+1]:bv[1] = o2[t+2*]:bv[1])" ambiguous)
strong_read_test(mixed_starred_missing
	"sat G([t <= 1]) && F([t = 1]) && G([t = 1] || o1[t+1]:bv[1] = o2[t+2*]:bv[1])" T)

# From review: a plain read missing beside a starred one further ahead; two
# comparisons over one value, which the normalizer folds together; the
# order relations of bv folded by the hooks.
strong_read_test(mixed_fixed_plain_missing
	"sat ${_one} && G(o1[1]:bv[1] = o2[2*]:bv[1])" ambiguous)
strong_read_test(mixed_forward_plain_fixed_starred
	"sat ${_one} && G(o1[t+1]:bv[1] = o2[2*]:bv[1])" ambiguous)
strong_read_test(mixed_fixed_unequal
	"sat ${_one} && G(o1[1]:bv[1] != o2[2*]:bv[1])" ambiguous)
strong_read_test(one_value_two_comparisons
	"sat G(o1[t+1]:bv[1] = 0 || o1[t+1]:bv[1] = 1)" F)
strong_read_test(one_fixed_value_two_comparisons
	"sat ${_one} && G(o1[1]:bv[1] = 1 || o1[1]:bv[1] = 0)" F)
strong_read_test(one_value_two_negations
	"sat F(o1[t+1]:bv[1] != 0 && o1[t+1]:bv[1] != 1)" T)
strong_read_test(one_value_two_starred
	"sat G(o1[t+1*]:bv[1] = 0 && o1[t+1*]:bv[1] = 1)" T)
strong_read_test(bv_less_equal_top
	"sat G(o1[t+1]:bv[2] <= {3}:bv[2])" T)
strong_read_test(bv_greater_equal_zero
	"valid G(o1[t+1]:bv[2] >= 0)" T)
strong_read_test(bv_interval
	"sat ${_one} && G({1}:bv[2] <= o1[t+1]:bv[2] <= {2}:bv[2])" T)

# Starred twins that keep the old answers.
strong_read_test(next_input_obligation_starred
	"realizable G(o1[t]:bv[1] = i1[t+1*]:bv[1])" T)
strong_read_test(next_output_obligation_starred
	"sat G(o1[t]:bv[1] = o1[t+1*]:bv[1])" T)
strong_read_test(fixed_input_step_three_starred
	"realizable G(i1[3*]:bv[1] = 1)" T)
strong_read_test(fixed_input_step_one_guarded_starred
	"realizable G([t >= 2] || i1[1*]:bv[1] = 1)" T)
strong_read_test(latched_starred
	"sat G([t = 0]) && G(o1[1*]:bv[1] = 1 || F([t = 1]))" T)
set(_c "o1[t]:bv[1] = o2[1*]:bv[1]")
strong_read_test(past_operand_beside_occurrence_starred
	"sat G([t = 0]) && G(${_c}) && G((${_c}) S (o4[t]:bv[1] = 1))" T)
strong_read_test(past_operand_other_occurrence_starred
	"sat G([t = 0]) && G(${_c}) && G((o3[t]:bv[1] = 0) S (o4[t]:bv[1] = 1))" T)

# Already strong before, kept: a since, a fixed step under always, a latched
# positional atom. The since keeps bv[2]: over bv[1] the base answered T,
# so it was not strong there. Its left operand reads o1, not a third
# stream: its data game took 11 s and takes 1.5 s in an optimized build.
set(_p "o1[t]:bv[2] = o2[1]:bv[2]")
# With its guard the comparison inside the since is a game ltlsynt takes minutes
# for over bv[2], so the pipeline is asked over bv[1].
add_repl_test(ltl_finite_strong_reads-kept_in_since
	"sat G([t = 0]) && G((${_p}) && ((o1[t]:bv[2] = {1}:bv[2]) S (${_p})))"
	"%1: F[\r\n]" NO_TRACE ENV TAU_LTL_SEMANTICS=finite
	FAIL_REGEX "${_strong_fail}" REQUIRES bv)
set(_p1 "o1[t]:bv[1] = o2[1]:bv[1]")
strong_read_test(kept_in_since_one_bit
	"sat G([t = 0]) && G((${_p1}) && ((o1[t]:bv[1] = 1) S (${_p1})))" F)
strong_read_test(kept_fixed_input_step_three
	"realizable G(i1[3]:bv[1] = 1)" F)
strong_read_test(kept_fixed_input_step_one_guarded
	"realizable G([t >= 2] || i1[1]:bv[1] = 1)" F)
strong_read_test(kept_latched
	"sat G([t = 0]) && G(o1[1]:bv[1] = 1 || F([t = 1]))" F)

# Controls: a witness inside the trace, a longer trace.
strong_read_test(next_witness
	"sat F(o1[t]:bv[1] = o1[t+1]:bv[1])" T)
strong_read_test(next_obligation_until_last
	"sat G([t <= 2]) && F([t = 2]) && G([t = 2] || o1[t]:bv[1] = o1[t+1]:bv[1])" T)

# Infinite traces: a starred read means the same as a plain one.
strong_read_test(next_input_infinite
	"realizable G(o1[t]:bv[1] = i1[t+1]:bv[1])" F infinite)
strong_read_test(next_input_starred_infinite
	"realizable G(o1[t]:bv[1] = i1[t+1*]:bv[1])" F infinite)
strong_read_test(next_output_starred_infinite
	"sat G(o1[t]:bv[1] = o1[t+1*]:bv[1])" T infinite)
strong_read_test(fixed_starred_infinite
	"sat G(o1[3*]:bv[1] = 1) && F(o1[3]:bv[1] = 0)" F infinite)

# A starred read before the current step makes its comparison true at the steps
# t < k, where the step it reads does not exist: `a` with the read x[t-k*] is
# `[t >= k] -> a`. Over infinite traces every statement starts at step 0, so
# `o1[t] = o1[t-1*]` asks nothing at step 0 and o1 is constant from there on.
strong_read_test(starred_lookback_first_step_free
	"sat G(o1[t]:bv[1] = o1[t-1*]:bv[1]) && o1[0]:bv[1] = 1" T infinite)
strong_read_test(starred_lookback_holds_after
	"sat G(o1[t]:bv[1] = o1[t-1*]:bv[1]) && o1[0]:bv[1] = 1 && o1[1]:bv[1] = 0" F infinite)
# the other conjuncts of its statement hold at step 0 all the same
strong_read_test(starred_lookback_keeps_the_start
	"sat G(o2[t]:bv[1] = 1 && o1[t]:bv[1] = o1[t-1*]:bv[1]) && o2[0]:bv[1] = 0" F infinite)
strong_read_test(starred_lookback_input
	"realizable G(o1[t]:bv[1] = i1[t-1*]:bv[1])" T infinite)
strong_read_test(starred_lookback_two_steps
	"sat G(o1[t]:bv[1] = o1[t-2*]:bv[1]) && o1[0]:bv[1] = 0 && o1[1]:bv[1] = 1" T infinite)
# a witness: at step 0 the comparison is true whatever o1 is. Its negation is
# false there and at every later step where o1 stays.
strong_read_test(starred_lookback_witness
	"valid F(o1[t-1*]:bv[1] = 1)" T infinite)
strong_read_test(starred_lookback_negated
	"sat !(G(o1[t]:bv[1] = o1[t-1*]:bv[1])) && G(o1[t]:bv[1] = 0)" F infinite)
# `!=` is the negation of `=`: with the star it is false at step 0, and so are
# `<=` and `>=` on ordered values, as negations of `>` and `<`
foreach(_traces infinite "")
	set(_on ${_traces})
	if(NOT _traces)
		set(_on_name finite)
	else()
		set(_on_name infinite)
	endif()
	strong_read_test(starred_lookback_disequality_${_on_name}
		"sat G(o1[t]:bv[1] != o1[t-1*]:bv[1])" F ${_on})
	strong_read_test(starred_lookback_disequality_from_step_1_${_on_name}
		"sat G([t < 1] || o1[t]:bv[1] != o1[t-1*]:bv[1])" T ${_on})
	strong_read_test(starred_lookback_disequality_later_${_on_name}
		"sat G([t < 1] || o1[t]:bv[1] != o1[t-1*]:bv[1]) && o1[0]:bv[1] = 1 && o1[1]:bv[1] = 1" F ${_on})
	strong_read_test(starred_lookback_disequality_negated_${_on_name}
		"sat G(!(o1[t]:bv[1] != o1[t-1*]:bv[1])) && o1[0]:bv[1] = 1" T ${_on})
	strong_read_test(starred_lookback_disequality_input_${_on_name}
		"realizable F(o1[t]:bv[1] != i1[t-1*]:bv[1])" T ${_on})
	strong_read_test(starred_lookback_less_${_on_name}
		"sat G(o1[t-1*]:bv[2] < {2}:bv[2])" T ${_on})
	strong_read_test(starred_lookback_greater_or_equal_${_on_name}
		"sat G(o1[t-1*]:bv[2] >= {2}:bv[2])" F ${_on})
	strong_read_test(starred_lookback_less_or_equal_${_on_name}
		"sat G(o1[t-2*]:bv[2] <= {2}:bv[2])" F ${_on})
	strong_read_test(starred_lookback_interval_${_on_name}
		"sat G({1}:bv[2] <= o1[t-1*]:bv[2] <= {2}:bv[2])" F ${_on})
	strong_read_test(starred_lookback_interval_from_step_1_${_on_name}
		"sat G([t < 1] || {1}:bv[2] <= o1[t-1*]:bv[2] <= {2}:bv[2])" T ${_on})
	# an interval is its two comparisons: the star decides the second alone
	strong_read_test(starred_lookback_interval_other_half_${_on_name}
		"sat (G({1}:sbf <= o1[t]:sbf <= o2[t-1*]:sbf)) && o1[0]:sbf = 0" F ${_on})
	strong_read_test(starred_lookback_interval_both_halves_${_on_name}
		"sat (G({1}:sbf <= o1[t]:sbf <= o2[t-1*]:sbf)) && o1[0]:sbf = 1" T ${_on})
	strong_read_test(starred_lookback_interval_negated_${_on_name}
		"sat (G(!({1}:sbf <= o1[t]:sbf <= o2[t-1*]:sbf))) && o1[0]:sbf = 0" T ${_on})
	strong_read_test(starred_lookback_interval_quantified_${_on_name}
		"sat (G(ex x:sbf ({1}:sbf <= o1[t]:sbf <= (x & o2[t-1*]:sbf)))) && o1[0]:sbf = 0" F ${_on})
	strong_read_test(lookback_interval_other_half_${_on_name}
		"sat (G({1}:sbf <= o1[t]:sbf <= o2[t-1]:sbf)) && o1[0]:sbf = 0" F ${_on})
	strong_read_test(lookback_interval_constant_${_on_name}
		"sat {G({1}:sbf <= o1[t]:sbf <= o2[t-1]:sbf)}:tau != {G({1}:sbf <= o1[t]:sbf && o1[t]:sbf <= o2[t-1]:sbf)}:tau" F ${_on})
	# an order of floating-point values is one comparison and a test of them is
	# atomic, whatever they are over the bits: `signbit(x)` is `x >= m` there
	strong_read_test(starred_lookback_float_less_${_on_name}
		"sat G(o1[t-1*]:f16 < {1.0}:f16)" T ${_on})
	strong_read_test(starred_lookback_float_greater_or_equal_${_on_name}
		"sat G(o1[t-1*]:f16 >= {1.0}:f16)" F ${_on})
	strong_read_test(starred_lookback_float_greater_or_equal_from_step_1_${_on_name}
		"sat G([t < 1] || o1[t-1*]:f16 >= {1.0}:f16)" T ${_on})
	strong_read_test(starred_lookback_float_test_${_on_name}
		"sat G(signbit(o1[t-1*]:f16))" T ${_on})
	strong_read_test(starred_lookback_float_test_negated_${_on_name}
		"sat G(!signbit(o1[t-1*]:f16))" F ${_on})
	strong_read_test(starred_lookback_float_comparison_${_on_name}
		"sat G(flt(o1[t-1*]:f16, {1.0}:f16))" T ${_on})
	strong_read_test(starred_lookback_float_comparison_negated_${_on_name}
		"sat G(!flt(o1[t-1*]:f16, {1.0}:f16))" F ${_on})
	# and an order of signed integers, also against an end of the type
	strong_read_test(starred_lookback_int_less_${_on_name}
		"sat F(o1[t-1*]:int[4] < {-8}:int[4])" T ${_on})
	strong_read_test(starred_lookback_int_less_itself_${_on_name}
		"sat F(o1[t-1*]:int[4] < o1[t-1*]:int[4])" T ${_on})
	strong_read_test(starred_lookback_int_less_or_equal_${_on_name}
		"sat G(o1[t-1*]:int[4] <= {7}:int[4])" F ${_on})
	strong_read_test(starred_lookback_int_least_${_on_name}
		"sat G(o1[t-1*]:int[4] <= {-8}:int[4])" F ${_on})
	# A missing starred sample decides the whole comparison.
	set(_div "o1[t-1*]:bv[4] / o2[t]:bv[4]")
	strong_read_test(starred_divisor_${_on_name}
		"overflow off. sat G(o2[t]:bv[4] / o1[t-1*]:bv[4] = {1}:bv[4])" T ${_on})
	strong_read_test(starred_divisor_negated_${_on_name}
		"overflow off. sat G(!(o2[t]:bv[4] / o1[t-1*]:bv[4] = {1}:bv[4]))" F ${_on})
	strong_read_test(starred_divisor_disequality_${_on_name}
		"overflow off. sat G(o2[t]:bv[4] / o1[t-1*]:bv[4] != {1}:bv[4])" F ${_on})
	strong_read_test(starred_divisor_condition_written_${_on_name}
		"overflow off. sat G(o2[t]:bv[4] / o1[t-1*]:bv[4] = {1}:bv[4] && o1[t-1*]:bv[4] != {0}:bv[4])" F ${_on})
	strong_read_test(starred_dividend_by_zero_${_on_name}
		"overflow off. sat (G(${_div} = {1}:bv[4])) && o2[0]:bv[4] = {0}:bv[4]" T ${_on})
	strong_read_test(starred_dividend_by_zero_later_${_on_name}
		"overflow off. sat (G(${_div} = {1}:bv[4])) && o2[1]:bv[4] = {0}:bv[4]" divisor ${_on})
	strong_read_test(starred_dividend_by_zero_interval_${_on_name}
		"overflow off. sat (G([t < 1] || {1}:bv[4] <= ${_div} <= {2}:bv[4])) && o2[0]:bv[4] = {0}:bv[4]" T ${_on})
	strong_read_test(starred_interval_overflow_off_${_on_name}
		"overflow off. sat G({1}:bv[2] <= o1[t-1*]:bv[2] <= o2[t]:bv[2])" F ${_on})
	strong_read_test(starred_interval_overflow_off_later_${_on_name}
		"overflow off. sat G([t < 1] || {1}:bv[2] <= o1[t-1*]:bv[2] <= o2[t]:bv[2])" T ${_on})
	# under bv-widening the three sides have one width, 2 <= 5 <= 6 here
	strong_read_test(widened_interval_${_on_name}
		"set bv-widening on. sat (G([t < 1] || ({2}:bv[2] <= {0}:bv[2] - o1[t-1]:bv[2] <= {3}:bv[2] + {3}:bv[2]))) && (G(o1[t]:bv[2] = {3}:bv[2]))" T ${_on})
	strong_read_test(widened_interval_starred_${_on_name}
		"set bv-widening on. sat (G([t < 1] || ({2}:bv[2] <= {0}:bv[2] - o1[t-1*]:bv[2] <= {3}:bv[2] + {3}:bv[2]))) && (G(o1[t]:bv[2] = {3}:bv[2]))" T ${_on})
endforeach()
# a plain read is false in `=` where its step does not exist, and true in `!=`,
# whatever the divisor is
strong_read_test(plain_dividend_by_zero
	"overflow off. sat (G(o1[t-1]:bv[4] / o2[t]:bv[4] != {1}:bv[4])) && o2[0]:bv[4] = {0}:bv[4]" T)
strong_read_test(plain_dividend_by_zero_equation
	"overflow off. sat F(o1[t-1]:bv[4] / o2[t]:bv[4] = {1}:bv[4]) && G [t = 0]" F)
strong_read_test(starred_divisor_past_the_end
	"overflow off. sat (G [t = 0]) && (G(o2[t]:bv[4] / o1[t+1*]:bv[4] = {1}:bv[4]))" T)
strong_read_test(starred_divisor_past_the_end_negated
	"overflow off. sat (G [t = 0]) && (G(!(o2[t]:bv[4] / o1[t+1*]:bv[4] = {1}:bv[4])))" F)
strong_read_test(starred_divisor_in_a_call
	"overflow off. c(x:bv[4]) := {8}:bv[4] / x = {1}:bv[4]. sat (G [t = 0]) && (G c(o1[t+1*]:bv[4]))" T)
# a definition without types has those of the constant that calls it: `<=` is the
# negation of `>` over bv[2] and an equation over sbf
set(_typeless "p() := G o1[t-1*] <= o2[t]. sat { p() &&")
strong_read_test(starred_typeless_order_of_numbers
	"${_typeless} o1[0]:bv[2] = {1}:bv[2] && o2[0]:bv[2] = {0}:bv[2] }:tau != 0" F)
strong_read_test(starred_typeless_order_of_sets
	"${_typeless} o1[0]:sbf = 1 && o2[0]:sbf = 0 }:tau != 0" T)
strong_read_test(starred_typeless_strict_order
	"p() := G o1[t-1*] > o2[t]. sat { p() && o1[0]:bv[2] = {1}:bv[2] && o2[0]:bv[2] = {0}:bv[2] }:tau != 0" T)
strong_read_test(starred_function
	"k():bv[2] := o2[t-1*]. sat { G o1[t]:bv[2] = k() }:tau != 0" T)
strong_read_test(starred_function_unequal
	"k():bv[2] := o2[t-1*]. sat { G o1[t]:bv[2] != k() }:tau != 0" F)
# over infinite traces such a definition may read ahead with a star
set(_typeless "p() := G o1[t+1*] <= o2[t]. sat { p() && o1[1]:bv[2] = {1}:bv[2] &&")
strong_read_test(starred_typeless_ahead_infinite
	"${_typeless} o2[0]:bv[2] = {0}:bv[2] }:tau != 0" F infinite)
strong_read_test(starred_typeless_ahead_met_infinite
	"${_typeless} o2[0]:bv[2] = {1}:bv[2] }:tau != 0" T infinite)
strong_read_test(starred_typeless_ahead_less_infinite
	"${_typeless} o2[0]:bv[2] = {2}:bv[2] }:tau != 0" T infinite)
# a directive types the parts of a constant one by one
strong_read_test(starred_float_test_after_a_directive
	"sat { rounding up. G(signbit(o1[t-1*]:f16)) }:tau != 0" T)
# the semantics a line sets hold for its later commands
strong_read_test(starred_float_test_infinite_on_the_line
	"set ltl-semantics infinite. sat G(signbit(o1[t-1*]:f16))" T)
strong_read_test(starred_float_test_infinite_on_the_line_negated
	"set ltl-semantics infinite. sat G(!signbit(o1[t-1*]:f16))" F)
strong_read_test(starred_lookback_float_test_later
	"sat G(signbit(o1[t-1*]:f16)) && !signbit(o1[0]:f16)" F infinite)
# a line whose parts are typed one by one, with the star in another part
add_repl_test(ltl_finite_strong_reads-starred_read_in_another_part
	"sat G(o1[t-1*]:sbf != 1). overflow off. sat (G(o2[t]:int[4] < {0}:int[4])) && o2[0]:int[4] = {-1}:int[4]"
	"%2: T[\r\n]" NO_TRACE ENV TAU_LTL_SEMANTICS=infinite
	FAIL_REGEX "${_strong_fail}|%2: F" REQUIRES bv)
# a stored line has no step 0 of its own: a starred lookback in it is refused,
# also where the order against the largest value folds
add_repl_test(ltl_finite_strong_reads-starred_lookback_stored
	"G(o1[t-1*]:int[4] > {7}:int[4])" "a weak read before the current step"
	NO_TRACE ENV TAU_LTL_SEMANTICS=infinite FAIL_REGEX "%1:|Assertion"
	REQUIRES bv)
# No hidden comparison is available to substitute.
add_repl_test(ltl_finite_strong_reads-condition_of_a_division_substituted
	"overflow off. x:bv[2] / y:bv[2] = {1}:bv[2]. subst %1 [y:bv[2] != 0 / T]"
	"Substitution pattern did not match.*%[0-9]+: x[^\n]*/y" NO_TRACE
	FAIL_REGEX "the divisor can be 0|&&" REQUIRES bv)
add_repl_test(ltl_finite_strong_reads-condition_of_a_division_replaced
	"overflow off. x:bv[2] / y:bv[2] = {1}:bv[2]. subst %1 [y:bv[2] != 0 / z:bv[2] = 0]"
	"Substitution pattern did not match.*%[0-9]+: x[^\n]*/y" NO_TRACE
	FAIL_REGEX "the divisor can be 0|&&" REQUIRES bv)
# an interval with a plain lookback: `1 <= o1[0]` is asked at step 0 by itself
strong_read_test(plain_lookback_interval
	"sat (G({1}:bv[2] <= o1[t]:bv[2] <= o2[t-1]:bv[2])) && o1[0]:bv[2] = {0}:bv[2]" F infinite)
# The same formulas with the plain read: whether they hold depends on a
# comparison that reads before step 0, and no command answers T.
set(_plain_open ENV TAU_LTL_SEMANTICS=infinite REQUIRES ltlsynt bv
	FAIL_REGEX "%1: T|Assertion|Segmentation fault")
add_repl_test(ltl_finite_strong_reads-plain_lookback_first_step
	"sat G(o1[t]:bv[1] = o1[t-1]:bv[1]) && o1[0]:bv[1] = 1"
	"before step 0" NO_TRACE ${_plain_open})
add_repl_test(ltl_finite_strong_reads-plain_lookback_input
	"realizable G(o1[t]:bv[1] = i1[t-1]:bv[1])"
	"before step 0" NO_TRACE ${_plain_open})
# a run: o1[0] is free, and o1 follows i1 one step later
add_multiline_repl_test(ltl_finite_strong_reads-starred_lookback_run
	"o1\\[1\\] *:= 1\n.*o1\\[2\\] *:= 0\n"
	STDIN "run 3 steps G(o1[t]:bv[1] = i1[t-1*]:bv[1])\\n1\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "${_strong_fail}|before step 0" REQUIRES bv)

# Over finite traces a comparison with a plain read says that the step it reads
# exists, so an always statement that asks one at every step has no trace; a
# time constraint takes step 0 out. A comparison with starred reads alone is
# true where there is no such step.
set(_starred_beside_plain "sat G(o2[t-1]:bv[1] = 1 && o1[t]:bv[1] = o1[t-1*]:bv[1])")
set(_starred_step_zero "sat G(o2[t-1]:bv[1] = 1 && o1[t]:bv[1] = o1[t-1*]:bv[1]) && F([t = 0] && o1[t]:bv[1] = 1) && F([t = 1] && o1[t]:bv[1] = 0)")
set(_starred_keeps_start "sat G(o2[t-1]:bv[1] = 1 && o1[t]:bv[1] = o1[t-1*]:bv[1]) && F([t = 0] && o1[t]:bv[1] = 1) && F([t = 2] && o1[t]:bv[1] = 1)")
set(_starred_in_comparison "sat F(o1[t-1*]:bv[1] != o2[t-1]:bv[1]) && G(o1[t]:bv[1] = o2[t]:bv[1])")
strong_read_test(starred_lookback_beside_plain_finite "${_starred_beside_plain}" F)
strong_read_test(starred_lookback_reads_step_zero_finite "${_starred_step_zero}" F)
strong_read_test(starred_lookback_keeps_start_finite "${_starred_keeps_start}" F)
foreach(_case beside_plain step_zero keeps_start)
	string(REPLACE "o2[t-1]:bv[1] = 1" "([t > 0] -> o2[t-1]:bv[1] = 1)"
		_starred_covered_${_case} "${_starred_${_case}}")
endforeach()
strong_read_test(starred_lookback_beside_covered_finite
	"${_starred_covered_beside_plain}" T)
strong_read_test(starred_lookback_reads_step_zero_covered_finite
	"${_starred_covered_step_zero}" F)
strong_read_test(starred_lookback_keeps_start_covered_finite
	"${_starred_covered_keeps_start}" T)
strong_read_test(starred_lookback_alone_finite
	"sat G(o2[t]:bv[1] = 1 && o1[t]:bv[1] = o1[t-1*]:bv[1])" T)
# From step 1 on the streams agree. Only one order allows the inequality at 0.
strong_read_test(starred_lookback_in_comparison_finite "${_starred_in_comparison}" ambiguous)
# Over infinite traces every statement starts at step 0, where the plain
# read o2[t-1] reads a missing sample: whether the always statement holds
# there, or the comparison with the star, depends on its value, which sat
# leaves open and names, never answering. With F at steps 0 and 1 the
# formula is false whatever that value is: F.
set(_starred_open ENV TAU_LTL_SEMANTICS=infinite REQUIRES ltlsynt bv
	FAIL_REGEX "%1: [TF]|Assertion|Segmentation fault")
add_repl_test(ltl_finite_strong_reads-starred_lookback_beside_plain_infinite
	"${_starred_beside_plain}" "before step 0" NO_TRACE ${_starred_open})
strong_read_test(starred_lookback_reads_step_zero_infinite
	"${_starred_step_zero}" F infinite)
add_repl_test(ltl_finite_strong_reads-starred_lookback_keeps_start_infinite
	"${_starred_keeps_start}" "before step 0" NO_TRACE ${_starred_open})
add_repl_test(ltl_finite_strong_reads-starred_lookback_in_comparison_infinite
	"${_starred_in_comparison}" "before step 0" NO_TRACE ${_starred_open})
# In a `{ }` constant over infinite traces a starred lookback is read only
# beside a plain one as deep.
add_repl_test(ltl_finite_strong_reads-starred_lookback_refused
	"sat { G(o2[t]:bv[1] = 1 && o1[t]:bv[1] = o1[t-1*]:bv[1]) }:tau != 0"
	"is supported only where its comparison" NO_FAIL_REGEX NO_TRACE
	ENV TAU_LTL_SEMANTICS=infinite REQUIRES bv)
strong_read_test(starred_lookback_in_constant_finite
	"sat { G(o2[t]:bv[1] = 1 && o1[t]:bv[1] = o1[t-1*]:bv[1]) }:tau != 0" T)
# Inside a past operator the starred comparison is true at step 0 as well, and
# holds o1 at one value from there on.
add_repl_test(ltl_finite_strong_reads-starred_lookback_in_past
	"sat G(([t > 0] -> o2[t-1]:bv[1] = 1) && H(o1[t]:bv[1] = o1[t-1*]:bv[1]))"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|rror" NO_TRACE REQUIRES bv)
add_repl_test(ltl_finite_strong_reads-starred_lookback_in_past_holds_the_value
	"sat G(([t > 0] -> o2[t-1]:bv[1] = 1) && H(o1[t]:bv[1] = o1[t-1*]:bv[1])) && o1[0]:bv[1] = 0 && o1[2]:bv[1] = 1"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|rror" NO_TRACE REQUIRES bv)
add_repl_test(ltl_finite_strong_reads-starred_negative_position_refused
	"sat G(o1[t]:bv[1] = o1[-1*]:bv[1])"
	"weak read of a negative position" NO_FAIL_REGEX NO_TRACE REQUIRES bv)

# A warning names a plain read that can fall past the end of the trace in a
# universal position, where the missing value decides the answer; none in
# an existential position, for a starred read, or on infinite traces. Each of
# those has a trace that fits: T.
set(_asked "is asked at every step here")
function(edge_warning_test name cmd semantics)
	add_repl_test(ltl_finite_strong_reads-${name} "${cmd}" "${_asked}"
		NO_FAIL_REGEX NO_TRACE ENV TAU_LTL_SEMANTICS=${semantics}
		REQUIRES ltlsynt bv)
endfunction()
function(edge_silent_test name cmd semantics)
	add_repl_test(ltl_finite_strong_reads-${name} "${cmd}" "%1: T[\r\n]"
		FAIL_REGEX "${_asked}|Error|%1: F" NO_TRACE ENV TAU_LTL_SEMANTICS=${semantics}
		REQUIRES ltlsynt bv)
endfunction()
edge_warning_test(warns_forward_under_always
	"sat G(o1[t]:bv[1] = o1[t+1]:bv[1])" finite)
edge_warning_test(warns_fixed_under_always
	"sat G(o1[3]:bv[1] = 1)" finite)
edge_warning_test(warns_forward_under_negated_sometimes
	"sat !F(!(o1[t+1]:bv[1] = 1))" finite)
# asked negatively, or as `!=`: true where the value is missing
edge_silent_test(silent_negated_under_always
	"sat !F(o1[t+1]:bv[1] = 1)" finite)
edge_warning_test(warns_always_invariant
	"realizable always (o1[t]:bv[1] = i1[t+1]:bv[1])" finite)
edge_silent_test(silent_starred_fixed
	"sat G([t < 2]) && G([t < 3] -> o1[3*]:bv[1] = 1)" finite)
edge_silent_test(silent_bv_less_equal
	"sat G([t = 0]) && G(o1[t+1]:bv[2] <= {1}:bv[2])" finite)
edge_silent_test(silent_unequal_under_always
	"sat G(o1[t]:bv[1] != o1[t+1]:bv[1])" finite)
edge_silent_test(silent_forward_under_sometimes
	"sat F(o1[t]:bv[1] = o1[t+1]:bv[1])" finite)
edge_silent_test(silent_starred
	"sat G(o1[t]:bv[1] = o1[t+1*]:bv[1])" finite)
edge_silent_test(silent_infinite
	"sat G(o1[t]:bv[1] = o1[t+1]:bv[1])" infinite)

# A read is named once per line, not once per session: one command warns
# once, and an equal command on a later line, also after a reset, warns again.
set(_twice "${_asked}.*${_asked}")
add_repl_test(ltl_finite_strong_reads-warns_once_per_command
	"sat G(o1[t]:bv[1] = o1[t+1]:bv[1])"
	"${_asked}" FAIL_REGEX "${_twice}" NO_TRACE ENV TAU_LTL_SEMANTICS=finite
	REQUIRES ltlsynt bv)
add_multiline_repl_test(ltl_finite_strong_reads-warns_again_equal_command
	"${_twice}"
	"sat G(o1[t]:bv[1] = o1[t+1]:bv[1])" "sat G(o1[t]:bv[1] = o1[t+1]:bv[1])"
	NO_FAIL_REGEX ENV TAU_LTL_SEMANTICS=finite REQUIRES ltlsynt bv)
add_multiline_repl_test(ltl_finite_strong_reads-warns_again_after_reset
	"${_twice}"
	"sat G(o1[t]:bv[1] = o1[t+1]:bv[1])" "reset" "sat G(o1[t]:bv[1] = o1[t+1]:bv[1])"
	NO_FAIL_REGEX ENV TAU_LTL_SEMANTICS=finite REQUIRES ltlsynt bv)

# From the third review: a comparison under a quantifier of data, whose
# elimination folds it; a fixed and a forward read of one stream, one value
# at step 0; a star at step 0, which marks nothing; a formula read under
# finite semantics and decided over infinite traces.
strong_read_test(quantified_forward_exists
	"sat G(ex x (o1[t+1]:bv[1] = x))" F)
strong_read_test(quantified_forward_input
	"realizable G(ex x (i1[t+1]:bv[1] = x))" F)
strong_read_test(quantified_forward_all_unequal
	"sat ${_one} && G(all x (o1[t+1]:bv[1] != x))" T)
strong_read_test(quantified_forward_all_starred
	"sat ${_one} && G(all x (o1[t+1*]:bv[1] = x))" T)
strong_read_test(fixed_and_forward_one_value
	"sat G(o1[1]:bv[1] = o1[t+1]:bv[1])" F)
strong_read_test(fixed_and_forward_unequal
	"sat ${_one} && G(o1[1]:bv[1] != o1[t+1]:bv[1])" T)
strong_read_test(fixed_and_forward_valid
	"valid ${_one} -> F(o1[1]:bv[1] = o1[t+1]:bv[1])" F)
strong_read_test(starred_step_zero_sometimes
	"sat F(o1[0*]:bv[1] = 1)" T)
strong_read_test(starred_step_zero_always
	"sat G(o1[0*]:bv[1] = 1)" T)
strong_read_test(read_finite_decided_infinite
	"set ltl-semantics infinite. sat G(o1[t+1]:bv[1] != 0 && o1[t+1]:bv[1] != 1)" F)

# From the fourth review: a fold that drops some of a comparison's reads
# (`o1[t+2] * 0 = o2[t+1]` to `o2[t+1] = 0`) keeps how far it reads; two
# comparisons over one value fold together only within one temporal
# operator; a run follows infinite traces also for a formula read
# under finite semantics.
strong_read_test(fold_drops_farther_read
	"sat G([t <= 1]) && F(o1[t+2]:bv[2] * 0 = o2[t+1]:bv[2])" F)
strong_read_test(fold_drops_farther_fixed_read
	"sat G([t <= 1]) && F([t = 1]) && G(o1[3]:bv[2] * 0 = o2[1]:bv[2])" F)
# The since operand reads the value of the clause beside it. The pipeline is asked
# over bv[1], as in kept_in_since.
add_repl_test(ltl_finite_strong_reads-one_value_beside_since_operand
	"sat G([t = 0]) && G((o1[t]:bv[2] = o2[1]:bv[2]) && ((o1[t]:bv[2] = {1}:bv[2]) S (o2[1]:bv[2] = o1[t]:bv[2])))"
	"%1: F[\r\n]" NO_TRACE ENV TAU_LTL_SEMANTICS=finite
	FAIL_REGEX "${_strong_fail}" REQUIRES bv)
strong_read_test(one_value_beside_since_operand_one_bit
	"sat G([t = 0]) && G((o1[t]:bv[1] = o2[1]:bv[1]) && ((o1[t]:bv[1] = 1) S (o2[1]:bv[1] = o1[t]:bv[1])))" F)
add_repl_test(ltl_finite_strong_reads-run_of_formula_read_finite
	"G(o1[t+1]:bv[1] != 0 && o1[t+1]:bv[1] != 1). set ltl-semantics infinite. run 3 steps %1"
	"is unsat" NO_FAIL_REGEX NO_TRACE ENV TAU_LTL_SEMANTICS=finite
	REQUIRES ltlsynt bv)

# From the fifth review: folds the normalizer makes after the hooks, and two
# comparisons over one value in two operators under one negation.
strong_read_test(fold_in_normalizer_sum
	"sat G([t <= 1]) && F(o2[t+1]:bv[2] + o1[t+2]:bv[2] - o1[t+2]:bv[2] = 0)" F)
strong_read_test(fold_in_normalizer_absorption
	"sat G([t <= 1]) && F(o2[t+1]:bv[2] | (o2[t+1]:bv[2] & o1[t+2]:bv[2]) = 0)" F)
strong_read_test(fold_in_normalizer_absorption_negated
	"sat G([t <= 1]) && F([t = 1]) && G(o2[t+1]:bv[2] | (o2[t+1]:bv[2] & o1[t+2]:bv[2]) != 0) && G(o2[t]:bv[2] = 0)" T)
strong_read_test(one_value_two_operators_valid
	"valid F(o1[t+1]:bv[1] = 0) || F(o1[t+1]:bv[1] = 1)" F)
strong_read_test(one_value_two_operators_sat
	"sat !F(o1[t+1]:bv[1] = 0) && !F(o1[t+1]:bv[1] = 1)" T)

# From the sixth review: a fold the normalizer makes inside S, T, O or H keeps
# the read as well, since the comparison has its guard there too. Over one bit a
# normal form writes `x != 1` as `x = 0`. The trace of one step has no step 1.
strong_read_test(fold_in_normalizer_inside_once
	"sat G([t = 0]) && G(O (o1[1]:bv[2] + {1}:bv[2] - {1}:bv[2] = o1[1]:bv[2]))" F)
strong_read_test(unequal_inside_once
	"sat G([t = 0]) && G(O (o1[1]:bv[1] != 1))" T)
add_repl_test(ltl_finite_strong_reads-unequal_inside_historically_normalized
	"n G([t = 0]) && G(H (o1[1]:bv[1] != 1 && o2[t]:bv[1] != o1[1]:bv[1])). sat %1"
	"%2: T[\r\n]" NO_TRACE ENV TAU_LTL_SEMANTICS=finite
	FAIL_REGEX "%2: F|UNKNOWN|not decided yet|no rule decides|ssertion|Aborted" REQUIRES bv)
strong_read_test(equal_inside_once
	"sat G([t = 0]) && G(O (o1[1]:bv[1] = 0))" F)
# A history reference stands for the text of its entry, also of a normal form given
# over finite traces. Over infinite ones it asks for o1 = 1 from step 1 on.
add_repl_test(ltl_finite_strong_reads-normalized_read_finite_used_infinite
	"n G(o1[t+1]:bv[1] != 0). set ltl-semantics infinite. sat %1 && G(o1[t]:bv[1] = 0)"
	"%2: F[\r\n]" NO_TRACE ENV TAU_LTL_SEMANTICS=finite
	FAIL_REGEX "%2: T|rror" REQUIRES ltlsynt bv)

# From the seventh review: the system may end the trace on an input it reads
# before a fixed step, so a fixed read's guard says nothing about the end
# before the trace gets there.
strong_read_test(fixed_read_end_chosen_on_input
	"realizable F([t = 1]) && G([t = 1] -> (i1[t]:bv[1] = 1 <-> F([t = 2]))) && G(o3[2]:bv[1] != 0)" T)
strong_read_test(fixed_read_missing_ends_on_input
	"realizable F([t = 1]) && G(([t = 1] && i1[t]:bv[1] = 0) -> F([t = 2])) && G(([t = 1] && i1[t]:bv[1] = 1) -> o1[2]:bv[1] != o1[2]:bv[1])" T)

# From the eighth review: a guard inside a past operator after step 0 (a
# fold of the hooks, a quantifier, a starred fixed read) and a fixed read
# under no temporal operator.
strong_read_test(guard_inside_once_after_step_zero
	"sat G([t <= 1]) && F([t = 1]) && F(O(o1[2]:bv[1] = o1[2]:bv[1]))" F)
strong_read_test(guard_inside_since_quantified
	"sat G([t <= 1]) && F([t = 1]) && G([t = 0] || (o3[t]:bv[1] = 1) S (ex x (o1[2]:bv[1] = x)))" F)
strong_read_test(guard_inside_historically_starred
	"sat G([t <= 1]) && F([t = 1]) && F([t = 1] && H(o1[2*]:bv[1] = 1))" T)
strong_read_test(fixed_read_bare
	"sat o1[1]:bv[1] = 0" T)

# A literal at fixed steps inside an always statement holds at the steps it
# names, and on a finite trace that ends before a step it names it is asked
# all the same, its atomic comparison false there and `!=` true. `_hold` holds
# o9 from step 1 on and asks nothing at step 0. Over infinite traces each case
# is F unless noted (the environment picks i1[1] after o9[0], which the hold
# fixes for step 1).
set(_hold "always ([t > 0] -> o9[t]:bv[1] = o9[t-1]:bv[1])")
# without the time constraint there is no such step at step 0
strong_read_test(hold_from_step_zero
	"sat always o9[t]:bv[1] = o9[t-1]:bv[1]" F)
strong_read_test(hold_from_step_zero_starred
	"sat always o9[t]:bv[1] = o9[t-1*]:bv[1]" T)

# A literal that names step 1 is asked at step 0 too: on a trace of one step
# i1[1] is missing, and a trace that reaches step 1 reads both o8[1] values.
strong_read_test(fixed_step_zero_in_warm_up
	"realizable ${_hold} && always i1[1]:bv[1] = o9[0]:bv[1]" F)
strong_read_test(fixed_step_zero_in_warm_up_other_stream
	"realizable always ([t > 0] -> o2[t]:bv[1] = o2[t-1]:bv[1]) && always i1[1]:bv[1] = o9[0]:bv[1]" F)
strong_read_test(fixed_step_zero_without_warm_up
	"realizable always i1[1]:bv[1] = o9[0]:bv[1]" F)
strong_read_test(fixed_step_in_warm_up_reached
	"sat always ([t > 1] -> o9[t]:bv[1] = o9[t-2]:bv[1]) && always o8[1]:bv[1] = 1 && sometimes ([t = 1] && o8[t]:bv[1] = 0)" F)
strong_read_test(fixed_step_in_warm_up_reached_unequal
	"sat always ([t > 1] -> o9[t]:bv[1] = o9[t-2]:bv[1]) && always o8[1]:bv[1] != 0 && sometimes ([t = 1] && o8[t]:bv[1] = 0)" F)
strong_read_test(fixed_step_zero_in_warm_up_infinite
	"realizable ${_hold} && always i1[1]:bv[1] = o9[0]:bv[1]" F infinite)
strong_read_test(fixed_step_zero_in_warm_up_other_stream_infinite
	"realizable always ([t > 0] -> o2[t]:bv[1] = o2[t-1]:bv[1]) && always i1[1]:bv[1] = o9[0]:bv[1]" F infinite)
strong_read_test(fixed_step_zero_without_warm_up_infinite
	"realizable always i1[1]:bv[1] = o9[0]:bv[1]" F infinite)
strong_read_test(fixed_step_in_warm_up_reached_infinite
	"sat always ([t > 1] -> o9[t]:bv[1] = o9[t-2]:bv[1]) && always o8[1]:bv[1] = 1 && sometimes ([t = 1] && o8[t]:bv[1] = 0)" F infinite)
strong_read_test(fixed_step_in_warm_up_reached_unequal_infinite
	"sat always ([t > 1] -> o9[t]:bv[1] = o9[t-2]:bv[1]) && always o8[1]:bv[1] != 0 && sometimes ([t = 1] && o8[t]:bv[1] = 0)" F infinite)

# A literal is asked on a trace that ends before the steps it names, and is
# false there: the system cannot end the trace early to escape it.
strong_read_test(fixed_step_one_past_warm_up
	"realizable ${_hold} && always i1[1]:bv[1] = o9[1]:bv[1]" F)
strong_read_test(fixed_step_two_past_warm_up
	"realizable ${_hold} && always i1[2]:bv[1] = o9[2]:bv[1]" F)
strong_read_test(fixed_output_past_warm_up
	"sat ${_hold} && always o8[1]:bv[1] = 1 && always o8[t]:bv[1] = 0" F)
strong_read_test(fixed_output_without_warm_up
	"sat always o8[1]:bv[1] = 1 && always o8[t]:bv[1] = 0" F)
strong_read_test(fixed_step_one_past_warm_up_infinite
	"realizable ${_hold} && always i1[1]:bv[1] = o9[1]:bv[1]" F infinite)
strong_read_test(fixed_step_two_past_warm_up_infinite
	"realizable ${_hold} && always i1[2]:bv[1] = o9[2]:bv[1]" F infinite)
strong_read_test(fixed_output_past_warm_up_infinite
	"sat ${_hold} && always o8[1]:bv[1] = 1 && always o8[t]:bv[1] = 0" F infinite)
strong_read_test(fixed_output_without_warm_up_infinite
	"sat always o8[1]:bv[1] = 1 && always o8[t]:bv[1] = 0" F infinite)

# Controls, T in both: the system reads i1[1] before it writes o9[1].
strong_read_test(fixed_step_one_free_output
	"realizable always i1[1]:bv[1] = o9[1]:bv[1]" T)
strong_read_test(fixed_step_one_beside_other_hold
	"realizable always ([t > 0] -> o2[t]:bv[1] = o2[t-1]:bv[1]) && always i1[1]:bv[1] = o9[1]:bv[1]" T)
strong_read_test(fixed_step_one_free_output_infinite
	"realizable always i1[1]:bv[1] = o9[1]:bv[1]" T infinite)
strong_read_test(fixed_step_one_beside_other_hold_infinite
	"realizable always ([t > 0] -> o2[t]:bv[1] = o2[t-1]:bv[1]) && always i1[1]:bv[1] = o9[1]:bv[1]" T infinite)

# `!=` is the negation of `=`: true where it reads past the end, so a trace
# of one step satisfies these, with or without the hold. Over infinite
# traces every value exists and each is F.
strong_read_test(fixed_unequal_past_end
	"sat always o8[1]:bv[1] != o8[1]:bv[1]" T)
strong_read_test(fixed_unequal_past_warm_up
	"sat ${_hold} && always o8[1]:bv[1] != o8[1]:bv[1]" T)
strong_read_test(fixed_unequal_step_zero_in_warm_up
	"realizable ${_hold} && always i1[1]:bv[1] != o9[0]:bv[1]" T)
strong_read_test(fixed_unequal_past_end_infinite
	"sat always o8[1]:bv[1] != o8[1]:bv[1]" F infinite)
strong_read_test(fixed_unequal_past_warm_up_infinite
	"sat ${_hold} && always o8[1]:bv[1] != o8[1]:bv[1]" F infinite)
strong_read_test(fixed_unequal_step_zero_in_warm_up_infinite
	"realizable ${_hold} && always i1[1]:bv[1] != o9[0]:bv[1]" F infinite)

# A clause reading ahead is read at its observation step (delay_part), and
# its delayed reads are the variables the formula's other atoms read. On a
# trace of one step o1[1] lies past the end, so its comparison is false; on
# a longer one the clause asks o1[1] = o2[0] at step 0, against
# o1[1] = o2[0] + 1. The control is met on a trace of two steps.
strong_read_test(delayed_read_against_fixed_step
	"sat (o1[1]:bv[8] = o2[0]:bv[8] + {1}:bv[8]) && G(o1[t+1*]:bv[8] = o2[t]:bv[8])" F)
strong_read_test(delayed_read_with_fixed_step
	"sat (o1[1]:bv[8] = o2[0]:bv[8]) && G(o1[t+1*]:bv[8] = o2[t]:bv[8])" T)
strong_read_test(delayed_read_against_fixed_step_infinite
	"sat (o1[1]:bv[8] = o2[0]:bv[8] + {1}:bv[8]) && G(o1[t+1*]:bv[8] = o2[t]:bv[8])" F infinite)

# A comparison that names the value of a quantifier says as well that the step it
# reads exists: at the last step no x is o1[t+1], and at the first none is o1[t-1].
# `all` is the dual, and a starred read asks for no step.
strong_read_test(named_value_ahead
	"sat always (ex x:sbf ((o1[t+1]:sbf = x) && (sometimes o3[t]:sbf = 0)))" F)
strong_read_test(named_value_ahead_bv
	"sat always (ex x:bv[1] ((o1[t+1]:bv[1] = x) && (sometimes o1[t]:bv[1] = 1)))" F)
strong_read_test(named_value_ahead_all
	"sat always (all x:sbf ((o1[t+1]:sbf = x) -> (sometimes o3[t+1]:sbf = 0)))" T)
strong_read_test(named_value_ahead_all_unequal
	"sat always (all x:sbf ((o1[t+1]:sbf != x) || (sometimes o3[t+1]:sbf = 0)))" T)
strong_read_test(named_value_before
	"sat always (ex x:sbf ((o1[t-1]:sbf = x) && (sometimes o3[t]:sbf = 0)))" F)
# by the direct route alone: the pipeline refuses a quantifier that stands beside every
# temporal operator
add_repl_test(ltl_finite_strong_reads-named_value_at_a_fixed_step
	"sat (ex x:sbf ((o1[1]:sbf = x) && (always o3[t]:sbf = 0))) && !(sometimes o3[t+1]:sbf = 0)"
	"%1: F[\r\n]" NO_TRACE ENV TAU_LTL_SEMANTICS=finite
	FAIL_REGEX "${_strong_fail}" REQUIRES bv)
strong_read_test(named_value_ahead_in_the_scope
	"sat always (ex x:sbf ((o1[t+1]:sbf = x) && (sometimes o2[t]:sbf = x)))" F)
strong_read_test(named_value_ahead_in_a_constant
	"sat { always (ex x:sbf (o1[t+1]:sbf = x && (sometimes o3[t]:sbf = 0))) }:tau != 0" F)
strong_read_test(named_value_by_a_call
	"p(x:sbf) := o1[t+1]:sbf = x. sat always (ex x:sbf (p(x) && (sometimes o3[t]:sbf = 0)))" F)
strong_read_test(named_value_starred
	"sat always (ex x:sbf ((o1[t+1*]:sbf = x) && (sometimes o3[t]:sbf = 0)))" T)
strong_read_test(named_value_now
	"sat always (ex x:sbf ((o1[t]:sbf = x) && (sometimes o3[t]:sbf = 0)))" T)
strong_read_test(named_value_under_a_guard
	"sat always (ex x:sbf ((o1[t+1]:sbf = x) && (sometimes o3[t]:sbf = 0)) || o4[t]:sbf = 1)" T)
strong_read_test(named_value_ahead_infinite
	"sat always (ex x:sbf ((o1[t+1]:sbf = x) && (sometimes o3[t]:sbf = 0)))" T infinite)
strong_read_test(named_value_ahead_in_the_scope_infinite
	"sat always (ex x:bv[1] ((o1[t+1]:bv[1] = x) && (sometimes o2[t]:bv[1] = x)))" T infinite)
# Over infinite traces the formula depends on a read before step 0, as with the read
# written in for x, and is refused; under a guard, or starred, nothing is missing.
add_repl_test(ltl_finite_strong_reads-named_value_before_infinite
	"sat always (ex x:sbf ((o1[t-1]:sbf = x) && (sometimes o3[t]:sbf = 0)))"
	"is a read before step 0" NO_TRACE ENV TAU_LTL_SEMANTICS=infinite
	FAIL_REGEX "%1: [TF]" REQUIRES bv)
strong_read_test(named_value_before_guarded_infinite
	"sat always ([t > 0] -> (ex x:sbf ((o1[t-1]:sbf = x) && (sometimes o3[t]:sbf = 0))))" T infinite)
strong_read_test(named_value_before_starred_infinite
	"sat always (ex x:sbf ((o1[t-1*]:sbf = x) && (sometimes o3[t]:sbf = 0)))" T infinite)
# Where a starred read is missing its comparison holds of every x, so the read is no
# value for what else is said of x: at the last step x is any value but 0.
strong_read_test(named_value_starred_in_the_scope
	"sat always (ex x:sbf ((o1[t+1*]:sbf = x) && x != 0 && (sometimes o3[t]:sbf = 0)))" T)
strong_read_test(named_value_starred_before_in_the_scope_infinite
	"sat always (ex x:sbf ((o1[t-1*]:sbf = x) && x != 0 && (sometimes o3[t]:sbf = 0)))" T infinite)
add_repl_test(ltl_finite_strong_reads-named_value_starred_kept_infinite
	"sat (ex x:sbf (always ((o1[t]:sbf & o1[t-1*]:sbf) = x && o2[t]:sbf = x))) && o2[0]:sbf = 0 && o2[1]:sbf = 1"
	"%1: F" NO_TRACE ENV TAU_LTL_SEMANTICS=infinite
	FAIL_REGEX "%1: T" REQUIRES bv)
# a kept value with a starred read two steps back: a trace of one step has it
strong_read_test(named_value_starred_two_steps_back
	"sat ex x:sbf (always (o1[t]:sbf & o1[t-2*]:sbf) = x)" T)
