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
