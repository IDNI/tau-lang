# Overflow warnings (README, "Overflow warnings"): after a realizability
# check, one warning per operation without an exact value that a run of the
# specification reaches.

# An unguarded division: the inputs can make the divisor 0.
add_repl_test(overflow_warnings-division_by_zero_forced
	"realizable always o1[t]:bv[8] = i1[t]:bv[8] / i2[t]:bv[8]"
	"overflow: the divisor is 0, where the quotient is the maximum of its type, and a run of the specification reaches it[^\n]*the inputs can force it"
	REQUIRES bv)
# The checks are the decision's own questions: the trace printed is the one
# of the specification, without the hidden streams of a check
add_repl_test(overflow_warnings-checks_print_no_trace
	"realizable always o1[t]:bv[8] = i1[t]:bv[8] / i2[t]:bv[8]"
	"overflow: the divisor is 0"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|o_in_i|_e0\\[" REQUIRES bv)
add_repl_test(overflow_warnings-remainder_by_zero
	"realizable always o1[t]:bv[8] = i1[t]:bv[8] % i2[t]:bv[8]"
	"overflow: the divisor is 0, where the remainder is the dividend" REQUIRES bv)
# The divisor is an output the controller chooses.
add_repl_test(overflow_warnings-division_by_zero_avoidable
	"realizable always o1[t]:bv[8] = i1[t]:bv[8] / o2[t]:bv[8]"
	"overflow: the divisor is 0[^\n]*a controller can avoid it" REQUIRES bv)
# A guarded division is silent, and so is the verdict's answer unchanged.
add_repl_test(overflow_warnings-guarded_division_is_silent
	"realizable always ((i2[t]:bv[8] != {0}:bv[8] && o1[t]:bv[8] = i1[t]:bv[8] / i2[t]:bv[8]) || (i2[t]:bv[8] = {0}:bv[8] && o1[t]:bv[8] = {0}:bv[8]))"
	": T" FAIL_REGEX "overflow:|Error" REQUIRES bv)
# A divisor a quantifier binds is guarded inside its binder; read outside
# it, the variable would be free.
add_repl_test(overflow_warnings-bound_divisor_is_silent
	"realizable always (ex x x:bv[8] != {0}:bv[8] && o1[t]:bv[8] = i1[t]:bv[8] / x)"
	": T" FAIL_REGEX "overflow:|Error" REQUIRES bv)
# The literal 0 as divisor is the case of every step that reads the atom; a
# divisor that is another literal is never 0.
# a comparison chain reaches its operations as its two comparisons do
add_repl_test(overflow_warnings-division_in_a_comparison_chain
	"realizable always (o1[t]:bv[2] <= i1[t]:bv[2] / i2[t]:bv[2] <= o2[t]:bv[2])"
	"overflow: the divisor is 0, where the quotient is the maximum of its type, and a run of the specification reaches it"
	REQUIRES bv)
add_repl_test(overflow_warnings-division_by_literal_zero
	"realizable always o1[t]:bv[8] = i1[t]:bv[8] / {0}:bv[8]"
	"overflow: the divisor is 0, where the quotient is the maximum of its type, and a run of the specification reaches it"
	REQUIRES bv)
add_repl_test(overflow_warnings-division_by_other_literal_is_silent
	"realizable always o1[t]:bv[8] = i1[t]:bv[8] / {2}:bv[8]"
	": T" FAIL_REGEX "overflow:|Error" REQUIRES bv)
# Below 0 a subtraction has no exact value under bv-widening; modular
# arithmetic wraps it by definition and gives no warning.
add_repl_test(overflow_warnings-subtraction_below_zero_widened
	"realizable always o1[t]:bv[8] = i1[t]:bv[8] - i2[t]:bv[8]"
	"overflow: the subtraction goes below 0" FLAGS --bv-widening REQUIRES bv)
add_repl_test(overflow_warnings-subtraction_modular_is_silent
	"realizable always o1[t]:bv[8] = i1[t]:bv[8] - i2[t]:bv[8]"
	": T" FAIL_REGEX "overflow:|Error" REQUIRES bv)
add_repl_test(overflow_warnings-guarded_subtraction_is_silent
	"realizable always ((i1[t]:bv[8] >= i2[t]:bv[8] && o1[t]:bv[8] = i1[t]:bv[8] - i2[t]:bv[8]) || (i1[t]:bv[8] < i2[t]:bv[8] && o1[t]:bv[8] = {0}:bv[8]))"
	": T" FAIL_REGEX "overflow:|Error" FLAGS --bv-widening REQUIRES bv)
add_repl_test(overflow_warnings-variable_shift_widened
	"realizable always o1[t]:bv[8] = i1[t]:bv[8] << i2[t]:bv[8]"
	"overflow: the shift by a variable amount pushes bits out" FLAGS --bv-widening REQUIRES bv)
# unrealizable decides the same and warns the same.
add_repl_test(overflow_warnings-unrealizable_warns_too
	"unrealizable always o1[t]:bv[8] = i1[t]:bv[8] / i2[t]:bv[8]"
	"overflow: the divisor is 0[^~]*: F" REQUIRES bv)
add_repl_test(overflow_warnings-option_off
	"set overflow-warnings off. realizable always o1[t]:bv[8] = i1[t]:bv[8] / i2[t]:bv[8]"
	": T" FAIL_REGEX "overflow:|Error" REQUIRES bv)
# Under bv-widening the atom is computed at 4 bits, where the complement of 7
# is 8: the divisor is never 0 on the run, though `o3' = 0` holds at the 3
# bits it is written in.
add_repl_test(overflow_warnings-widened_divisor_is_not_zero
	"realizable ((always o1[t]:bv[3] = (o2[t]:bv[3] / o3[t]:bv[3]') + {2}:bv[3]) && always (o2[t]:bv[3] = {3}:bv[3] && o3[t]:bv[3] = {7}:bv[3]))"
	": T" FAIL_REGEX "overflow:|Error" FLAGS --bv-widening REQUIRES bv)
# The control: the divisor is 0 on the run, at its written and its widened
# width, and the warning stays.
add_repl_test(overflow_warnings-widened_divisor_zero_on_the_run
	"realizable ((always o1[t]:bv[3] = (o2[t]:bv[3] / o3[t]:bv[3]) + {2}:bv[3]) && always (o2[t]:bv[3] = {3}:bv[3] && o3[t]:bv[3] = {0}:bv[3]))"
	"overflow: the divisor is 0, where the quotient is the maximum of its type, and a run of the specification reaches it" FLAGS --bv-widening REQUIRES bv)
# The example is a step of a run of the specification: o2 is 3 there, as the
# other conjunct says, not a value the case alone leaves free.
add_repl_test(overflow_warnings-example_is_a_step_of_the_spec
	"realizable always (o1[t]:bv[3] = o2[t]:bv[3] % o3[t]:bv[3] && o2[t]:bv[3] = {3}:bv[3])"
	"for example[^\n]*o2\\[t\\][^,)]*= \\{ 3 \\}"
	FAIL_REGEX "o2\\[t\\][^,)]*= \\{ [0-24-7] \\}|Error" REQUIRES bv)
# An example writes the top and the bottom of a type as a solve solution
# does: a bare `1` of a bitvector is all ones, and `i2[t]:bv[8] = 1` reads as
# the number one, whose complement is not 0. The divisor i2' is 0 only where
# i2 is 255, and the quotient is then 255.
add_repl_test(overflow_warnings-example_writes_all_ones_as_a_constant
	"realizable always o1[t]:bv[8] = i1[t]:bv[8] / i2[t]:bv[8]'"
	"for example[^\n]*i2\\[t\\]:bv\\[8\\] = \\{ 255 \\}:bv\\[8\\]"
	FAIL_REGEX "i2\\[t\\]:bv\\[8\\] = 1[,)]|o1\\[t\\]:bv\\[8\\] = 1[,)]|Error"
	REQUIRES bv)
add_repl_test(overflow_warnings-example_quotient_is_the_maximum
	"realizable always o1[t]:bv[8] = i1[t]:bv[8] / i2[t]:bv[8]'"
	"for example[^\n]*o1\\[t\\]:bv\\[8\\] = \\{ 255 \\}:bv\\[8\\]"
	FAIL_REGEX "for example[^\n]*= [01][,)]|Error" REQUIRES bv)
# The divisor i3 * i4 + i1 is 0 at all ones, 255 * 255 + 255 modulo 256: no
# value of the example is a bare 0 or 1, which hid that.
add_repl_test(overflow_warnings-example_of_a_compound_divisor
	"realizable always (o1[t]:bv[8] = (i1[t]:bv[8] * i2[t]:bv[8]) / (i3[t]:bv[8] * i4[t]:bv[8] + i1[t]:bv[8]))"
	"overflow: the divisor is 0[^\n]*for example[^\n]*i3\\[t\\]:bv\\[8\\] = \\{ [0-9]+ \\}:bv\\[8\\]"
	FAIL_REGEX "for example[^\n]*= [01][,)]|Error" REQUIRES bv)
# The other cases write their examples the same way: 1 - 255 goes below 0.
add_repl_test(overflow_warnings-subtraction_example_writes_constants
	"realizable always o1[t]:bv[8] = i1[t]:bv[8] - i2[t]:bv[8]"
	"overflow: the subtraction goes below 0[^\n]*for example[^\n]*i2\\[t\\]:bv\\[8\\] = \\{ [0-9]+ \\}:bv\\[8\\]"
	FAIL_REGEX "for example[^\n]*= [01][,)]|Error" FLAGS --bv-widening REQUIRES bv)
# The control: the number one keeps its braces.
add_repl_test(overflow_warnings-example_number_one_stays_braced
	"realizable always (o1[t]:bv[8] = o2[t]:bv[8] % o3[t]:bv[8] && o2[t]:bv[8] = {1}:bv[8])"
	"for example[^\n]*o2\\[t\\]:bv\\[8\\] = \\{ 1 \\}:bv\\[8\\]"
	FAIL_REGEX "o2\\[t\\]:bv\\[8\\] = 1[,)]|Error" REQUIRES bv)
# A check that passes bv-solve-timeout leaves the verdict as it is, and its
# warning names the limit that stopped it. The limit comes as the error of
# the check's question, which the warning prefixes with "the check failed: ".
# The divisor is 0 where o2 and o3 are the factors of the prime 2^127 - 1 below
# 2^64, a question no solver decides in a reasonable time.
add_repl_test(overflow_warnings-undecided_names_the_limit
	"realizable G (T || (o1[t]:bv[128] = o2[t]:bv[128] / (((o2[t]:bv[128] * o3[t]:bv[128]) ^ {170141183460469231731687303715884105727}:bv[128]) | (o2[t]:bv[128] >> {64}:bv[128]) | (o3[t]:bv[128] >> {64}:bv[128]))))"
	"reaches it could not be decided: (the check failed: )?bitvector time limit reached [(]bv-solve-timeout, 1 s[)][^~]*: T"
	FLAGS --bv-solve-timeout 1 TIMEOUT 120 REQUIRES bv)
