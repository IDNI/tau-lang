#
# Exact (widened) bitvector arithmetic, `--bv-widening`: an atom is decided
# as written. A simplification made while the formula is built, at the
# declared width, waits until the widening pass has fixed the width the atom
# is computed at (bv_widening_holds_folds in
# src/boolean_algebras/bv/heuristics/bv_widening.h), so a complement and the
# top element are those of that width, and a variable fixed to a constant
# gives the verdict of the constant. Each widened case has its modular twin
# where the two answers differ.
#

include(add_repl_test)

# X | X' and X ^ X' are the top of the width X is computed at: (x + x) needs
# 9 bits, and the top of 9 bits is above 255.
add_repl_test(bv_widening-or_with_complement_is_the_top_of_w
	"sat ex x (((x:bv[8] + x) | (x + x)') > {255}:bv[8])" ": T"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-xor_with_complement_is_the_top_of_w
	"sat ex x (((x:bv[8] + x) ^ (x + x)') > {255}:bv[8])" ": T"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-or_with_complement_modular
	"sat ex x (((x:bv[8] + x) | (x + x)') > {255}:bv[8])" ": F" REQUIRES bv)

# A comparison with the top of the declared type compares the exact value:
# x + y reaches 510.
add_repl_test(bv_widening-sum_above_the_declared_top
	"sat ex x ex y ((x:bv[8] + y:bv[8]) > {255}:bv[8])" ": T"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-sum_at_least_the_declared_top
	"sat ex x ex y ((x:bv[8] + y:bv[8]) >= {255}:bv[8])" ": T"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-sum_not_bounded_by_the_declared_top
	"valid all x all y ((x:bv[8] + y:bv[8]) <= {255}:bv[8])" ": F"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-fixed_sum_above_the_declared_top
	"sat <:x>:bv[8] = {255}:bv[8] && <:y>:bv[8] = {1}:bv[8] && (<:x> + <:y>) > {255}:bv[8]"
	": T" FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-sum_above_the_declared_top_modular
	"sat ex x ex y ((x:bv[8] + y:bv[8]) > {255}:bv[8])" ": F" REQUIRES bv)

# A complement is taken at W whether or not its operand folds to a constant
# first: (x + y) - (x + y) is 0 at 3 bits, its complement 7, as for the
# variable s equal to x; x * 0 is 0 at 4 bits, its complement 15.
add_repl_test(bv_widening-complement_of_a_zero_difference
	"sat ex x ex y (((x:bv[2] + y:bv[2]) - (x + y))' > { 3 }:bv[2])" ": T"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-complement_of_a_zero_difference_hidden
	"sat ex x ex y ex s (s = x && ((x:bv[2] + y:bv[2]) - (s:bv[2] + y))' > { 3 }:bv[2])"
	": T" FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-complement_of_a_zero_product
	"sat ex x ((x:bv[2] * { 0 }:bv[2])' <= { 3 }:bv[2])" ": F"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-complement_of_a_zero_product_hidden
	"sat ex x ex z (z = {0}:bv[2] && (x:bv[2] * z:bv[2])' <= { 3 }:bv[2])"
	": F" FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-complement_of_a_constant_sum
	"sat ({1}:bv[2] + {1}:bv[2])' = {1}:bv[2]" ": F"
	FLAGS --bv-widening REQUIRES bv)

# A subtraction below 0 wraps at W, which the sum gives 9 bits whether its
# addend is the constant 0 or a variable equal to it.
add_repl_test(bv_widening-ground_subtraction_wraps_at_w
	"sat ({200}:bv[8] + {0}:bv[8]) - {201}:bv[8] = {255}:bv[8]" ": F"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-fixed_subtraction_wraps_at_w
	"sat ex x:bv[8] (x = {0}:bv[8] && ({200}:bv[8] + x) - {201}:bv[8] = {255}:bv[8])"
	": F" FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-ground_subtraction_above_the_declared_top
	"sat ({200}:bv[8] + {0}:bv[8]) - {201}:bv[8] > {255}:bv[8]" ": T"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-ground_subtraction_modular
	"sat ({200}:bv[8] + {0}:bv[8]) - {201}:bv[8] = {255}:bv[8]" ": T"
	REQUIRES bv)

# A quotient by 0 is the largest value of the dividend's width, for a zero
# variable as for the literal 0, so the sum above it never wraps.
add_repl_test(bv_widening-quotient_by_a_zero_variable_plus_one
	"valid all x all y ((x:bv[3] / y:bv[3]) + {1}:bv[3] >= {1}:bv[3])" ": T"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-quotient_by_zero_plus_one
	"valid all x ((x:bv[3] / {0}:bv[3]) + {1}:bv[3] >= {1}:bv[3])" ": T"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-quotient_masked_by_the_top_plus_one
	"valid all x all y (((x:bv[3] / y:bv[3]) & 1:bv[3]) + {1}:bv[3] >= {1}:bv[3])"
	": T" FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-quotient_by_a_zero_variable_is_never_zero_plus_one
	"sat ex x ex y (y:bv[2] = { 0 }:bv[2] && x:bv[2] / y + { 1 }:bv[2] = { 0 }:bv[2])"
	": F" FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-quotient_by_a_zero_variable_reaches_four
	"sat ex x ex y (y = { 0 }:bv[2] && x:bv[2] / y:bv[2] + { 1 }:bv[2] > { 3 }:bv[2])"
	": T" FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-quotient_by_a_zero_variable_modular
	"valid all x all y ((x:bv[3] / y:bv[3]) + {1}:bv[3] >= {1}:bv[3])" ": F"
	REQUIRES bv)

# Only a quotient by 0 is that value. A complement, a difference below 0 and a
# shift by a variable take their value at the width of the atom, and a quotient
# of one is exact.
add_repl_test(bv_widening-quotient_of_a_complement_by_one
	"valid all x:bv[8] (x' / {1}:bv[8] = x' + {0}:bv[8])" ": T"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-quotient_of_a_difference_by_one
	"valid all x:bv[3] all y:bv[3] ((x - y) / {1}:bv[3] = (x - y) + {0}:bv[3])" ": T"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-quotient_of_a_shift_by_one
	"valid all x:bv[3] all y:bv[3] ((x << y) / {1}:bv[3] = (x << y) + {0}:bv[3])" ": T"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-quotient_of_a_complement_by_a_variable
	"valid all x:bv[3] all y:bv[3] (y != {1}:bv[3] || x' / y = x' + {0}:bv[3])" ": T"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-quotient_of_a_complement_by_zero
	"valid all x:bv[3] all y:bv[3] (y != 0 || x' / y + {0}:bv[3] = {7}:bv[3] + {0}:bv[3])" ": T"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-quotient_of_a_quotient_by_zero
	"valid all x:bv[3] all y:bv[3] ((x / y) / {0}:bv[3] = {7}:bv[3] + {0}:bv[3])" ": T"
	FLAGS --bv-widening REQUIRES bv)

# A side that is a variable by the laws of the algebra is stored to as that
# variable is, and cuts the other side: 2 * 2 is 0 in y. A sum with 0 is
# compared exactly: 4 is not 0.
foreach(_same "y" "y | y" "y''" "y & 1" "min(y, y)" "y << 0")
	string(MAKE_C_IDENTIFIER "${_same}" _id)
	add_repl_test(bv_widening-side_that_is_a_variable-${_id}
		"sat ex x:bv[2] ex y:bv[2] (x = {2}:bv[2] && y = 0 && x * {2}:bv[2] = (${_same}))"
		": T" FLAGS --bv-widening REQUIRES bv)
endforeach()
add_repl_test(bv_widening-side_that_is_a_sum_with_0
	"sat ex x:bv[2] ex y:bv[2] (x = {2}:bv[2] && y = 0 && x * {2}:bv[2] = y + {0}:bv[2])"
	": F" FLAGS --bv-widening REQUIRES bv)

# A shift amount of constants is read as its value: 1 << (1 + 1) is 4, and
# x << (1 + 2) is 0 only for x = 0.
add_repl_test(bv_widening-shift_by_a_constant_sum
	"sat 1:bv[1] << (1:bv[1] + 1:bv[1]) = 0" ": F"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-shift_by_a_constant_sum_is_exact
	"sat ex x (x:bv[8] << ({ 1 }:bv[8] + { 2 }:bv[8]) = {0}:bv[8] && x != {0}:bv[8])"
	": F" FLAGS --bv-widening REQUIRES bv)
# An amount near 2^64 would need a width past every cap, but no side here
# depends on the width it runs at: the amount moves down to the gap that
# keeps the comparison (the digit argument), and x 2^k is 0 exactly when x
# is.
add_repl_test(bv_widening-shift_amount_past_size_t_is_decided
	"sat <:x>:bv[64] << {18446744073709551615}:bv[64] != 0"
	": T" FAIL_REGEX ": F|required width exceeds"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-shift_amount_below_2_64_is_decided
	"valid <:x>:bv[64] << {18446744073709551614}:bv[64] = 0 <-> <:x> = 0"
	": T" FAIL_REGEX ": F|required width exceeds"
	FLAGS --bv-widening REQUIRES bv)
# Two amounts past size_t are compared as the numbers they are:
# x 2^k = y 2^(k+1) says x = 2 y ...
add_repl_test(bv_widening-shift_amounts_past_size_t_compared
	"sat <:x>:bv[65] << {18446744073709551616}:bv[65] = <:y>:bv[65] << {18446744073709551617}:bv[65] && <:y> = {1}:bv[65] && <:x> = {2}:bv[65]"
	": T" FAIL_REGEX ": F|required width exceeds"
	FLAGS --bv-widening REQUIRES bv)
# ... so x = y = 1 does not satisfy it
add_repl_test(bv_widening-shift_amounts_past_size_t_differ
	"sat <:x>:bv[65] << {18446744073709551616}:bv[65] = <:y>:bv[65] << {18446744073709551617}:bv[65] && <:y> = {1}:bv[65] && <:x> = {1}:bv[65]"
	": F" FAIL_REGEX ": T|required width exceeds"
	FLAGS --bv-widening REQUIRES bv)
# A huge shift under a product: x 2^k y is 0 exactly when x or y is.
add_repl_test(bv_widening-huge_shift_under_a_product
	"sat (<:x>:bv[64] << {18446744073709551615}:bv[64]) * <:y>:bv[64] = 0 && <:x> != 0 && <:y> != 0"
	": F" FAIL_REGEX ": T|required width exceeds"
	FLAGS --bv-widening REQUIRES bv)
# A difference wraps at the width it runs at, which the amount sets: the
# amount does not move, and the width is past the cap.
add_repl_test(bv_widening-huge_shift_beside_a_difference_is_the_cap_error
	"sat (<:x>:bv[64] << {18446744073709551615}:bv[64]) - <:y>:bv[64] != 0"
	"required width exceeds the widest bitvector type" FAIL_REGEX "%[0-9]+: [TF]"
	FLAGS --bv-widening REQUIRES bv)
# The cap is the widest bitvector type, whatever bv-max-width (retired) says.
add_repl_test(bv_widening-cap_is_the_widest_type
	"set bv-max-width 200000. sat <:x>:bv[40000] * <:y>:bv[40000] = {3}:bv[40000]"
	"required width exceeds the widest bitvector type"
	FAIL_REGEX "out of range|%[0-9]+: [TF]" FLAGS --bv-widening REQUIRES bv)

# qelim decides the quantifiers of the widened atoms, as sat does.
add_repl_test(bv_widening-qelim_successor_of_a_value
	"qelim ex x:bv[8] (x + {1}:bv[8] = {0}:bv[8])" ": F"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-qelim_keeps_the_truncation
	"qelim ex x:bv[8] (x = <:y>:bv[8] + <:z>:bv[8] && x > {5}:bv[8]). sat (%1) && <:y> = {128}:bv[8] && <:z> = {128}:bv[8]"
	"%2: F" FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-qelim_successor_of_a_value_modular
	"qelim ex x:bv[8] (x + {1}:bv[8] = {0}:bv[8])" ": T" REQUIRES bv)

# An output coded by the class of its value takes a value of its type: any of
# 1..255, never the 9-bit complement of 1.
add_repl_test(bv_widening-class_coded_output_keeps_to_its_type
	"run 3 steps G F (o1[t]:bv[8] + {1}:bv[8] != {1}:bv[8])"
	"o1\\[0\\] := (25[0-5]|2[0-4][0-9]|1[0-9][0-9]|[2-9][0-9]?|1[0-9]|\\{ 1 \\})\r?\n"
	FAIL_REGEX "Error|terminate|:= 0\r?\n|:= 25[6-9]|:= 2[6-9][0-9]|:= [3-9][0-9][0-9]"
	FLAGS --bv-widening REQUIRES ltlsynt bv)
add_repl_test(bv_widening-class_coded_strategy_checks_without_abort
	"realizable G F (o1[t]:bv[8] + {1}:bv[8] != {1}:bv[8])" ": T"
	FAIL_REGEX "Error|terminate|UNKNOWN" FLAGS --bv-widening REQUIRES ltlsynt bv)

# The values of a recurrence compared for its fixed point need a width past
# the cap (the widest bitvector type, 65535 bits), so their equality is
# undecided: an error, not "a new value". Read as one, every value opened a
# class and the search never ended.
add_repl_test(bv_widening-recurrence_values_past_the_cap_are_an_error
	"g[0](x:bv[40000],y:bv[40000]) := x * y. g[n](x:bv[40000],y:bv[40000]) := g[n-1](x, y) * {1}:bv[40000] + x * y + y * x. normalize g(a:bv[40000], b:bv[40000]) fallback {7}:bv[40000]"
	"could not be normalized" FAIL_REGEX "%[0-9]+: " TIMEOUT 60
	FLAGS --bv-widening true REQUIRES bv)

# An equation with one bare stream side stores the exact sum cut to the width
# of the stream: 7 + 2 is 9, and o1 takes 1. The game of the direct fixpoint
# route put the values of o1 into the equation as written, which has no bare
# side then, and compared them with 9: F.
add_repl_test(bv_widening-stored_sum_sat
	"sat o1[0]:bv[3] = {7}:bv[3] + {2}:bv[3]" "%1: T[\r\n]"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-stored_sum_at_every_step
	"sat always (o1[t]:bv[3] = o2[t]:bv[3] + {2}:bv[3] && o2[t]:bv[3] = {7}:bv[3])"
	"%1: T[\r\n]" FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-stored_sum_of_an_input
	"realizable always o1[t]:bv[3] = i1[t]:bv[3] + {2}:bv[3]" "%1: T[\r\n]"
	FLAGS --bv-widening REQUIRES bv)
# control: a comparison is exact, and no value of 3 bits is above 9
add_repl_test(bv_widening-compared_sum_is_exact
	"sat always (o1[t]:bv[3] >= o2[t]:bv[3] + {2}:bv[3] && o2[t]:bv[3] = {7}:bv[3])"
	"%1: F[\r\n]" FLAGS --bv-widening REQUIRES bv)

# The complement of a constant is taken at the width of its atom, as that of a
# variable fixed to it: 255 + 253 needs 9 bits, and the complement of 3 there
# is 508. n took it at 8 bits, 252, and answered F where sat answered T.
add_repl_test(bv_widening-complement_of_a_constant_normalized
	"n {3}:bv[8]' = {255}:bv[8] + {253}:bv[8]" "%1: T[\r\n]"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-complement_of_a_fixed_variable_normalized
	"n ex z:bv[8] (z = {3}:bv[8] && z' = {255}:bv[8] + {253}:bv[8])"
	"%1: T[\r\n]" FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-complement_of_a_constant_modular
	"n {3}:bv[8]' = {255}:bv[8] + {253}:bv[8]" "%1: T[\r\n]" REQUIRES bv)

# ... and a sum with it wraps at the width of the atom however often the
# formula is normalized: over two bits 1' + 3 is 6 + 3 = 1 modulo 8.
add_repl_test(bv_widening-sum_with_the_complement_of_a_constant
	"n all y:bv[2] (({1}:bv[2])' + {3}:bv[2] <= y <-> y != 0). valid all y:bv[2] (({1}:bv[2])' + {3}:bv[2] <= y <-> y != 0)"
	"%1: T[\r\n].*%1: T[\r\n]" FAIL_REGEX "%[12]: F|Error"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-product_and_the_complement_of_a_constant
	"n all x:bv[2] (x * {2}:bv[2] + ({3}:bv[2])' > {0}:bv[2] <-> x != {2}:bv[2])"
	"%1: T[\r\n]" FLAGS --bv-widening REQUIRES bv)

# n of its own result is that result, also where it moved a summand to the
# other side or wrote a shift as a product: no width is added again.
add_repl_test(bv_widening-moved_summand_keeps_its_width
	"n x:bv[8] + y:bv[8] != z:bv[8] + {255}:bv[8]. n %1"
	"%1: [^\r\n]*bv\\[9\\].*%1: [^\r\n]*bv\\[9\\]"
	FAIL_REGEX "bv\\[10\\]|%2:|Error" FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-shift_as_a_product_keeps_its_width
	"n (x:bv[8] << {2}:bv[8]) = y:bv[8] + z:bv[8]. n %1"
	"%1: [^\r\n]*bv\\[10\\].*%1: [^\r\n]*bv\\[10\\]"
	FAIL_REGEX "bv\\[(1[1-9]|2[0-9])\\]|%2:|Error" FLAGS --bv-widening REQUIRES bv)

# A reduced form puts 0 and 1 in the place of the variables: the complement
# of 0 is the 1 of the type then. Kept as 0' and 1' the two coefficients of x'
# reduced to 0, so mnf made x' into 0, `x' = 0` into T, and a run of
# `o1 !< i1'` read no input and gave 0.
add_repl_test(bv_widening-reduced_complement
	"mnf x:bv[2]'" "%1: x:bv\\[2\\]'[\r\n]" FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-reduced_complement_of_an_equation
	"mnf x:bv[2]' = 0" "%1: x:bv\\[2\\]('  *= 0| = 1)[\r\n]"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-bound_by_the_complement_of_an_input
	"realizable always o1[t]:bv[2] !< i1[t]:bv[2]'" "%1: T[\r\n]"
	FAIL_REGEX "contradicts itself|%1: F|Error" FLAGS --bv-widening REQUIRES bv)

# An atom that needs no more bits than its type has is computed modulo them,
# also after the elimination has written it anew: over two bits x - 3 is x + 1,
# and x - y = z - w is x + w = z + y. The solver that was asked about such an
# atom, and the next normalization, read the sums as exact. No value is below
# x - 3 at x = 3.
add_repl_test(bv_widening-subtraction_written_as_a_sum
	"n all x:bv[2] ex y:bv[2] min({1}:bv[2], y) < x - {3}:bv[2]" "%1: F[\r\n]"
	FLAGS --bv-widening REQUIRES bv)
# y = 1 solves it: 1 - 1 - 3 is 1 modulo 4
add_repl_test(bv_widening-subtractions_moved_across_an_equation
	"n ex y:bv[2] y = ({1}:bv[2] - y) - (y | {2}:bv[2])" "%1: T[\r\n]"
	FLAGS --bv-widening REQUIRES bv)
# its text keeps the width under a cast and reads back as the same atom
add_repl_test(bv_widening-subtraction_written_as_a_sum_keeps_its_width
	"n x:bv[2] - {3}:bv[2] > y:bv[2]. valid all x:bv[2] all y:bv[2] (x - {3}:bv[2] > y <-> y < (bv[2]) (x + {1}:bv[2]))"
	"%1: y(:bv\\[2\\])? < [(]bv\\[2\\][)] [(]x:bv\\[2\\][+][{] 1 [}]:bv\\[2\\][)][\r\n].*%2: T[\r\n]"
	FLAGS --bv-widening REQUIRES bv)
# o2 = 2 i1 meets the second part at every step; the run of the program read
# `2 i1 = o2` as exact and found no value
add_repl_test(bv_widening-run_of_a_moved_subtraction
	"realizable always (i1[t]:bv[2] <= (o1[t]:bv[2] & (i1[t]:bv[2] + o1[t]:bv[2])) || i1[t]:bv[2] = o2[t]:bv[2] - i1[t]:bv[2])"
	"%1: T[\r\n]" FAIL_REGEX "contradicts itself|%1: F|Error"
	FLAGS --bv-widening REQUIRES bv)
# The number 3 is the top of two bits, and `X & 3` is X where X fits them. The
# complement of 0 does not in an atom of three bits: it is 7 there.
add_repl_test(bv_widening-mask_of_a_complement
	"sat ex x:bv[2] (x' & {3}:bv[2] < {1}:bv[2] + {3}:bv[2] && x = {0}:bv[2]). n all x:bv[2] (x' & {3}:bv[2] < {1}:bv[2] + {3}:bv[2])"
	"%1: T[\r\n].*%1: T[\r\n]" FAIL_REGEX "%[12]: F|Error"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-mask_of_a_subtraction
	"n all x:bv[2] (({0}:bv[2] - x) & {3}:bv[2] < {1}:bv[2] + {3}:bv[2])"
	"%1: T[\r\n]" FLAGS --bv-widening REQUIRES bv)

# A constant of type tau is a question of its own. No number of 2 bits plus 1 is
# 0 when the sum is exact, so the first set below is empty: nothing but 0 is
# below it. The elimination of `x` computes the formula at the width of the
# types, where 3 + 1 = 0. The set asked about in there was not empty, and stayed
# so for every later question.
add_multiline_repl_test(bv_widening-set_in_an_elimination
	"%1: F.*%2: T.*%3: F.*%4: T"
	"sat ex x:tau (x != 0 && x <= { always o1[t]:bv[2] + {1}:bv[2] = {0}:bv[2] }:tau && (x & { always o2[t]:sbf = i1[t]:sbf }:tau) = 0)"
	"valid { always o1[t]:bv[2] + {1}:bv[2] = {0}:bv[2] }:tau = 0"
	"sat { always o1[t]:bv[2] + {1}:bv[2] = {0}:bv[2] }:tau & { always o2[t]:sbf = i1[t]:sbf }:tau' != 0"
	"valid { always o1[t]:bv[2] + {1}:bv[2] = {0}:bv[2] }:tau' = 1"
	FLAGS --bv-widening
	FAIL_REGEX "%1: T|%2: F|%3: T|%4: F|UNKNOWN|rror"
	REQUIRES tau bv)

# The same set at the width of the type, 3 + 1 = 0: it holds the program that
# writes 3 for ever.
add_multiline_repl_test(bv_widening-set_in_an_elimination_modular
	"%1: T.*%2: F.*%3: T"
	"sat ex x:tau (x != 0 && x <= { always o1[t]:bv[2] + {1}:bv[2] = {0}:bv[2] }:tau && (x & { always o2[t]:sbf = i1[t]:sbf }:tau) = 0)"
	"valid { always o1[t]:bv[2] + {1}:bv[2] = {0}:bv[2] }:tau = 0"
	"sat { always o1[t]:bv[2] + {1}:bv[2] = {0}:bv[2] }:tau & { always o2[t]:sbf = i1[t]:sbf }:tau' != 0"
	FAIL_REGEX "%1: F|%2: T|%3: F|UNKNOWN|rror"
	REQUIRES tau bv)

# Without a variable left: (1' & 1 | 1 & 1')' is 1.
add_repl_test(bv_widening-reduced_complement_without_a_variable
	"mnf (1:bv[2]' & 1:bv[2] | 1:bv[2] & 1:bv[2]')'" "%1: 1(:bv\\[2\\])?[\r\n]"
	FLAGS --bv-widening REQUIRES bv)

# Equations between variables are solved by eliminating one variable after the
# other, which puts 0 and 1 in their places. The value of the last one was such
# a term: `y = z` had the solution y = 3, z = 0, and a run that wrote such a
# value ended at a later step.
add_repl_test(bv_widening-solve_equal_variables
	"solve y:bv[2] = z:bv[2] && y = 1" "[{] 3 [}].*[{] 3 [}]"
	FAIL_REGEX "[{] [012] [}]|Error" FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-solve_equal_variables_beside_arithmetic
	"solve x:bv[2] + {1}:bv[2] = {3}:bv[2] && y:bv[2] = z:bv[2] && y = 1"
	"[{] [23] [}].*[{] [23] [}].*[{] [23] [}]" FAIL_REGEX "[{] [01] [}]|Error"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-lgrs_of_equal_variables
	"lgrs y:bv[2] = z:bv[2]"
	":= (y[|]z|z[|]y)[^:]*:= (y[|]z|z[|]y)|:= (yz|zy)[^:]*:= (yz|zy)"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-run_of_equal_outputs
	"run 2 steps (always o1[t]:bv[1] = o2[t]:bv[1]) && o1[0] = 1 && o2[1] = 0"
	"o1.0. +:= 1.*o2.0. +:= 1.*o1.1. +:= 0.*o2.1. +:= 0"
	FAIL_REGEX "No solution|Error" FLAGS --bv-widening REQUIRES bv)
# o1[2] is o8[1], which step 1 has to write as 1
add_repl_test(bv_widening-run_of_a_value_needed_a_step_later
	"run 3 steps o1[0]:bv[1] = 0 && (always ([t > 0] -> o1[t] = o8[t-1]:bv[1])) && o1[2] = 1"
	"o8.1. +:= 1.*o1.2. +:= 1" FAIL_REGEX "No solution|Error"
	FLAGS --bv-widening REQUIRES bv)

# An operator over constants alone is computed at the width the widening gave
# it, also where the elimination of x made it: x + x is 2 under x = 1 and 18
# under x = 9, and the complement of x * x is taken at 4 bits.
add_repl_test(bv_widening-constant_sum_made_by_the_elimination
	"n ex x:bv[4] (x = {1}:bv[4] && x + x < {6}:bv[4])" "%1: T[\r\n]"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-constant_sum_past_the_declared_width
	"n ex x:bv[4] (x = {9}:bv[4] && x + x < {6}:bv[4])" "%1: F[\r\n]"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-complement_of_a_constant_product
	"n ex x:bv[4] (x = {1}:bv[4] && (x * x)' = z:bv[4])"
	"%1: z(:bv\\[4\\])? = \\{ 14 \\}:bv\\[4\\][\r\n]"
	FLAGS --bv-widening REQUIRES bv)
# A difference below 0 has no value in its type and stays written; the closed
# comparison around it is decided.
add_repl_test(bv_widening-constant_difference_below_zero
	"qelim ex x:bv[4] (x = {9}:bv[4] && x - {10}:bv[4] < {3}:bv[4])"
	"%1: F[\r\n]" FLAGS --bv-widening REQUIRES bv)
# The complement of a constant is taken at the width the widening gives its
# comparison: beside a sum of 4 bits 4' is 11, not the 3 of 3 bits. A bare term
# has the width of its type.
add_repl_test(bv_widening-complement_of_a_constant_in_a_sum
	"n ({3}:bv[3] + ({4}:bv[3])') <= {6}:bv[3]" "%1: F[\r\n]"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-complement_of_a_constant_beside_a_variable
	"n ({3}:bv[3] + ({4}:bv[3])') <= u:bv[3]"
	"%1: \\(bv\\[4\\]\\) u(:bv\\[3\\])? !< \\{ 14 \\}:bv\\[4\\][\r\n]"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-complement_of_a_bare_constant
	"n ({5}:bv[3])'" "%1: \\{ 2 \\}:bv\\[3\\][\r\n]"
	FLAGS --bv-widening REQUIRES bv)
# The argument of a call gets its width from the comparisons of the definition:
# 4' + 1 is 12 there, so p(4') is false, and a call without a definition keeps
# the complement as written.
add_repl_test(bv_widening-complement_in_the_argument_of_a_call
	"p(x:bv[3]) := x + {1}:bv[3] <= {4}:bv[3]. n p({4}:bv[3]') && y:bv[3] = 1"
	"%1: F[\r\n]" FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-complement_in_the_argument_of_an_eliminated_call
	"p(x:bv[3]) := x + {1}:bv[3] <= {4}:bv[3]. qelim ex x:bv[3] p(x') && x = {4}"
	"%1: F[\r\n]" FLAGS --bv-widening REQUIRES bv)
add_repl_test(bv_widening-calls_apart_by_the_width_of_a_complement
	"p(x:bv[3]) := x + {1}:bv[3] <= {4}:bv[3]. qelim ex x:bv[3] (x * x < {2}:bv[3] && p({3}:bv[3]) && !p({4}:bv[3]'))"
	"%1: T[\r\n]" FLAGS --bv-widening REQUIRES bv)
