#
# Signed integers and floating-point numbers where they meet other types and
# commands: shift amounts of another width, the ends of the order in
# solve --min and solve --max, bits(x) under frombits and under a cast. The
# expected answers were computed by trying every value of the small types.
#

include(add_repl_test)

# An amount wider than the value shifted counts as the number it is: read in
# the type of the value, {16}:bv[8] beside int[4] would shift by 0.
add_repl_test(numeric_types-shift_by_a_wider_amount
	"sat {-5}:int[4] >> {16}:bv[8] = {-1}:int[4]. sat {-5}:int[4] >> {16}:bv[8] = {-5}:int[4]. sat {5}:int[4] >> {16}:bv[8] = {0}:int[4]. sat {5}:int[4] << {17}:bv[8] = {0}:int[4]. sat {5}:int[4] << {17}:bv[8] = {-6}:int[4]"
	"%[0-9]+: T[\r\n][^%]*%[0-9]+: F[\r\n][^%]*%[0-9]+: T[\r\n][^%]*%[0-9]+: T[\r\n][^%]*%[0-9]+: F[\r\n]"
	FAIL_REGEX "Syntax Error|Assertion|Segmentation|terminate called|Aborted|UNKNOWN|of type bv[^[]|not those of" REQUIRES bv)
add_repl_test(numeric_types-shift_by_a_wider_variable
	"valid all x:int[4] all y:bv[6] (y >= {4}:bv[6] -> x << y = 0). sat ex y:bv[6] ({3}:int[4] << y = {6}:int[4] && y > {15}:bv[6]). sat ex y:bv[6] ({3}:int[4] << y = {6}:int[4] && y < {15}:bv[6]). valid all x:int[4] all y:bv[6] (y >= {3}:bv[6] && x < {0}:int[4] -> x >> y = {-1}:int[4])"
	"%[0-9]+: T[\r\n][^%]*%[0-9]+: F[\r\n][^%]*%[0-9]+: T[\r\n][^%]*%[0-9]+: T[\r\n]"
	FAIL_REGEX "Syntax Error|Assertion|Segmentation|terminate called|Aborted|UNKNOWN|of type bv[^[]|not those of" REQUIRES bv)
add_repl_test(numeric_types-shift_by_a_narrower_amount
	"sat {-5}:int[4] >> {3}:bv[2] = {-1}:int[4]. sat {-5}:int[4] >> {1}:bv[8] = {-3}:int[4]"
	"%[0-9]+: T[\r\n][^%]*%[0-9]+: T[\r\n]"
	FAIL_REGEX "Syntax Error|Assertion|Segmentation|terminate called|Aborted|UNKNOWN|of type bv[^[]|not those of" REQUIRES bv)

# The value shifted has the type of its atom, wherever that is written: at the
# other side, in another atom, or in the head of a definition. The amount was
# taken for a part of the atom there, and the formula refused.
add_repl_test(numeric_types-shift_typed_by_the_other_side
	"valid all z:int[8] (z = {5} >> {1}:bv[8] <-> z = {2}:int[8]). sat ex z:int[8] ex y:bv[4] (z = {-7} >> y && y > {9} && z = {-1}). sat ex z:int[8] ex y:bv[4] (z = {-7} >> y && y > {9} && z = 0). sat ex x:int[8] ex z:int[8] (z = z & ({-3} >> {1}:bv[8]) && z = {2} && x = x)"
	"%[0-9]+: T[\r\n][^%]*%[0-9]+: T[\r\n][^%]*%[0-9]+: F[\r\n][^%]*%[0-9]+: T[\r\n]"
	FAIL_REGEX "Syntax Error|Assertion|Segmentation|terminate called|Aborted|UNKNOWN|Incompatible" REQUIRES bv)
add_repl_test(numeric_types-shift_typed_by_another_atom
	"sat ex w:int[8] ex z (z = w && z >> {3}:bv[8] = z && z != 0). sat ex w:int[8] ex z (z = w && z >> {3}:bv[8] = z && z != 0 && z != {-1})"
	"%[0-9]+: T[\r\n][^%]*%[0-9]+: F[\r\n]"
	FAIL_REGEX "Syntax Error|Assertion|Segmentation|terminate called|Aborted|UNKNOWN|Incompatible" REQUIRES bv)
add_repl_test(numeric_types-shift_typed_by_the_head
	"g(z:int[8]) := z = {5} >> {1}:bv[8]. sat g({2}:int[8]). sat g({3}:int[8])"
	"%[0-9]+: T[\r\n][^%]*%[0-9]+: F[\r\n]"
	FAIL_REGEX "Syntax Error|Assertion|Segmentation|terminate called|Aborted|UNKNOWN|Incompatible" REQUIRES bv)
# One name bound twice, with two types: the first binding typed the second, so
# that the conjunction was refused in one order and T in the other.
add_repl_test(numeric_types-shift_of_a_name_bound_twice
	"sat (ex x:bv[8] x = {1}:bv[8]) && (ex x:int[8] x >> {1}:bv[8] = {-2}:int[8]). sat (ex x:int[8] x >> {1}:bv[8] = {-2}:int[8]) && (ex x:bv[8] x = {1}:bv[8]). sat ex x:bv[8] (x = {1} && (ex x:int[8] x >> {1}:bv[8] = {-2}:int[8]))"
	"%[0-9]+: T[\r\n][^%]*%[0-9]+: T[\r\n][^%]*%[0-9]+: T[\r\n]"
	FAIL_REGEX "Syntax Error|Assertion|Segmentation|terminate called|Aborted|UNKNOWN|Incompatible" REQUIRES bv)
# Controls: an amount that is signed, and one of another width beside a bv, are
# refused as before.
add_repl_test(numeric_types-control-signed_amount_refused
	"sat ex z:int[8] z = {5} >> z"
	"a shift count is a written number or an unsigned value"
	NO_TRACE FAIL_REGEX "%[0-9]+:|Assertion" REQUIRES bv)
add_repl_test(numeric_types-control-amount_of_a_bv_has_its_width
	"sat ex z:bv[8] z = {5} >> {1}:bv[4]" "Incompatible type information"
	NO_TRACE FAIL_REGEX "%[0-9]+:|Assertion" REQUIRES bv)

# A variable no part of the formula bounds takes the end of the order, not
# the bottom or the top of the bits (0 and -1, or a NaN).
add_repl_test(numeric_types-minimum_of_an_unbounded_variable
	"solve --min (x:int[8] = {3}:int[8] && y:int[8] = y)"
	"y := [{] -128 [}]:int\\[8\\]"
	FAIL_REGEX "Syntax Error|Assertion|Segmentation|terminate called|Aborted|UNKNOWN|of type bv[^[]|not those of" REQUIRES bv)
add_repl_test(numeric_types-maximum_of_an_unbounded_variable
	"solve --max (x:int[8] = {3}:int[8] && y:int[8] = y)"
	"y := [{] 127 [}]:int\\[8\\]"
	FAIL_REGEX "Syntax Error|Assertion|Segmentation|terminate called|Aborted|UNKNOWN|of type bv[^[]|not those of" REQUIRES bv)
add_repl_test(numeric_types-minimum_beside_a_boolean_algebra
	"solve --min (x:sbf = 1 && y:int[4] = y)"
	"y := [{] -8 [}]:int\\[4\\]"
	FAIL_REGEX "Syntax Error|Assertion|Segmentation|terminate called|Aborted|UNKNOWN|of type bv[^[]|not those of" REQUIRES bv)
add_repl_test(numeric_types-unsigned_ends_unchanged
	"solve --min (x:bv[8] = {3}:bv[8] && y:bv[8] = y)"
	"y := [{] 0 [}]:bv\\[8\\]"
	FAIL_REGEX "Syntax Error|Assertion|Segmentation|terminate called|Aborted|UNKNOWN|of type bv[^[]|not those of" REQUIRES bv)
add_repl_test(numeric_types-minimum_of_an_unbounded_float
	"solve --min (x:float[3,3] = {1.0}:float[3,3] && y:float[3,3] = y)"
	"y := [{] #b111111 [}]:float"
	FAIL_REGEX "Syntax Error|Assertion|Segmentation|terminate called|Aborted|UNKNOWN|of type bv[^[]|not those of" REQUIRES bv)

# A comparison that every number of the type satisfies says nothing of x, and x
# is a variable of the formula still. It folded to T with x gone.
add_repl_test(numeric_types-maximum_under_the_greatest_number
	"solve --max (x:int[8] <= {127}:int[8])" "x := [{] 127 [}]:int\\[8\\]"
	FAIL_REGEX "Syntax Error|Assertion|Segmentation|terminate called|Aborted|UNKNOWN|of type bv[^[]|not those of" REQUIRES bv)
add_repl_test(numeric_types-minimum_over_the_least_number
	"solve --min (x:int[8] >= {-128}:int[8] && y:int[8] = {3})"
	"solution: [^}]*x := [{] -128 [}]:int\\[8\\]"
	FAIL_REGEX "Syntax Error|Assertion|Segmentation|terminate called|Aborted|UNKNOWN|of type bv[^[]|not those of" REQUIRES bv)
add_repl_test(numeric_types-free_variable_of_a_comparison_that_holds
	"sat x:int[8] <= {127}:int[8]" "x is a free variable"
	NO_TRACE FAIL_REGEX "%[0-9]+:|Assertion" REQUIRES bv)
add_repl_test(numeric_types-control-comparison_that_holds
	"valid all x:int[4] {-8}:int[4] <= x <= {7}. sat ex x:int[4] x > {7}. n x:int[4] <= {7}:int[4] && y:int[4] = 0"
	"%[0-9]+: T[\r\n][^%]*%[0-9]+: F[\r\n][^%]*%[0-9]+: y:int[[]4[]] = 0[\r\n]"
	FAIL_REGEX "Syntax Error|Assertion|Segmentation|terminate called|Aborted|UNKNOWN|of type bv[^[]|not those of" REQUIRES bv)

# A term that is one number for every value of w is a term of w still: 0 % w is 0,
# also for w = 0, and no number lies below the least one or above the greatest.
add_repl_test(numeric_types-minimum_below_a_remainder_of_zero
	"solve --min ({0}:int[2] % w:int[2] = 0)" "w := [{] -2 [}]:int\\[2\\]"
	FAIL_REGEX "Syntax Error|Assertion|Segmentation|terminate called|Aborted|UNKNOWN|of type bv[^[]|not those of" REQUIRES bv)
add_repl_test(numeric_types-minimum_below_the_least_number
	"solve --min (min(w:int[4], {-8}) = {-8} && max(v:int[4], {7}) = {7})"
	"solution: [^}]*v := [{] -8 [}]:int\\[4\\][\r\n\t ]+w := [{] -8 [}]:int\\[4\\]|solution: [^}]*w := [{] -8 [}]:int\\[4\\][\r\n\t ]+v := [{] -8 [}]:int\\[4\\]"
	FAIL_REGEX "Syntax Error|Assertion|Segmentation|terminate called|Aborted|UNKNOWN|of type bv[^[]|not those of" REQUIRES bv)
add_repl_test(numeric_types-free_variable_of_a_remainder_of_zero
	"sat {0}:int[4] % w:int[4] = 0" "w is a free variable"
	FAIL_REGEX "%[0-9]+:|Assertion" REQUIRES bv)
add_repl_test(numeric_types-control-terms_of_one_value
	"valid all w:int[4] {0}:int[4] % w = 0 && min(w, {-8}) = {-8}. sat ex w:int[4] max(w, {7}) != {7}. n {0}:int[4] % w:int[4] = v. valid {-7}:int[4] % {3} = {-1}"
	"%[0-9]+: T[\r\n][^%]*%[0-9]+: F[\r\n][^%]*%[0-9]+: (v:int[[]4[]] = 0|0 = v:int[[]4[]])[\r\n][^%]*%[0-9]+: T[\r\n]"
	FAIL_REGEX "Syntax Error|Assertion|Segmentation|terminate called|Aborted|UNKNOWN|of type bv[^[]|not those of" REQUIRES bv)

# fex and fall over signed numbers: a result reads back, as text and as %1. The
# binder was signed there and the body unsigned. The values are counted over all
# 16 numbers: 6 & 7 = 6, and the sums x + y take every value, which join to -1.
add_repl_test(numeric_types-fall_reads_back
	"n (fall x:int[4] max(x, {6}:int[4])) = <:z>:int[4]. valid %1 <-> <:z>:int[4] = {6}"
	"%1: [^\r\n]*fall b1:int[[]4[]] max[(]b1[^\r\n]*[\r\n][^%]*%[0-9]+: T[\r\n]"
	FAIL_REGEX "Syntax Error|Assertion|Segmentation|terminate called|Aborted|UNKNOWN|Incompatible|[(]bv[[]4[]][)]" REQUIRES bv)
add_repl_test(numeric_types-fex_reads_back
	"n (fex x:int[4] (x + <:y>:int[4])) = <:z>:int[4]. valid %1 <-> <:z>:int[4] = {-1}. sat %1 && <:z>:int[4] = 0"
	"%1: [^\r\n]*fex b1:int[[]4[]] [^\r\n]*[\r\n][^%]*%[0-9]+: T[\r\n][^%]*%[0-9]+: F[\r\n]"
	FAIL_REGEX "Syntax Error|Assertion|Segmentation|terminate called|Aborted|UNKNOWN|Incompatible|[(]bv[[]4[]][)]" REQUIRES bv)
add_repl_test(numeric_types-fall_below_a_number_reads_back
	"n (fall x:int[4] max(x, <:y>:int[4])) < <:z>:int[4]. valid %1 <-> (fall x:int[4] max(x, <:y>:int[4])) < <:z>:int[4]"
	"%1: [^\r\n]*fall b1:int[[]4[]] max[(][^\r\n]* < [^\r\n]*[\r\n][^%]*%[0-9]+: T[\r\n]"
	FAIL_REGEX "Syntax Error|Assertion|Segmentation|terminate called|Aborted|UNKNOWN|Incompatible|[(]bv[[]4[]][)]" REQUIRES bv)

# bits(x) has the width of x where no other term gives it.
add_repl_test(numeric_types-bits_there_and_back
	"valid all x:float[3,3] (frombits(bits(x)):float[3,3] = x). valid all b:bv[6] (bits(frombits(b):float[3,3]) = b). sat frombits(bits({1.5}:f32)):f32 = {1.5}:f32. sat frombits(bits({1.5}:f32)):f32 = {2.5}:f32"
	"%[0-9]+: T[\r\n][^%]*%[0-9]+: T[\r\n][^%]*%[0-9]+: T[\r\n][^%]*%[0-9]+: F[\r\n]"
	FAIL_REGEX "Syntax Error|Assertion|Segmentation|terminate called|Aborted|UNKNOWN|of type bv[^[]|not those of" REQUIRES bv)
add_repl_test(numeric_types-sign_bit_by_hand
	"valid all x:float[3,3] (frombits(bits(x) & {#b011111}:bv[6]):float[3,3] = abs(x)). valid all x:float[3,3] (frombits(bits(x) ^ {#b100000}:bv[6]):float[3,3] = neg(x))"
	"%[0-9]+: T[\r\n][^%]*%[0-9]+: T[\r\n]"
	FAIL_REGEX "Syntax Error|Assertion|Segmentation|terminate called|Aborted|UNKNOWN|of type bv[^[]|not those of" REQUIRES bv)
add_repl_test(numeric_types-value_of_the_bits
	"valid all x:float[3,3] ((float[3,3]) (bits(x)) >= {0.0}:float[3,3]). sat (ex x:float[3,3] (frombits(bits(x)):float[3,3] = {1.5}:float[3,3])) && (ex x:float[3,2] (frombits(bits(x)):float[3,2] = {1.5}:float[3,2]))"
	"%[0-9]+: T[\r\n][^%]*%[0-9]+: T[\r\n]"
	FAIL_REGEX "Syntax Error|Assertion|Segmentation|terminate called|Aborted|UNKNOWN|of type bv[^[]|not those of" REQUIRES bv)
add_repl_test(numeric_types-bits_prints_and_reads_back
	"n frombits(bits(<:x>:f32) & {#x7fffffff}:bv[32]):f32 = {1.0}:f32. valid %1 <-> abs(<:x>:f32) = {1.0}:f32"
	"%2: T[\r\n]"
	FAIL_REGEX "Syntax Error|Assertion|Segmentation|terminate called|Aborted|UNKNOWN|of type bv[^[]|not those of" REQUIRES bv)

# A test of floating-point values that is the whole body of a definition, its
# fallback, or all a command is given: a formula there as in any other place.
add_repl_test(numeric_types-float_definition_that_is_a_test
	"a(w:float[3,2]) := isnan(w). valid all w:float[3,2] (a(w) <-> isnan(w)). sat a({1.0}:float[3,2])"
	"%[0-9]+: T[\r\n][^%]*%[0-9]+: F[\r\n]"
	FAIL_REGEX "unresolved|Error|Assertion|Segmentation|UNKNOWN" REQUIRES bv)
add_repl_test(numeric_types-float_definition_that_is_a_test_of_two
	"c(w:float[3,2], v:float[3,2]) := flt(w, v). sat c({1.0}:float[3,2], {2.0}:float[3,2]). sat c({2.0}:float[3,2], {1.0}:float[3,2])"
	"%[0-9]+: T[\r\n][^%]*%[0-9]+: F[\r\n]"
	FAIL_REGEX "unresolved|Error|Assertion|Segmentation|UNKNOWN" REQUIRES bv)
add_repl_test(numeric_types-float_definition_inside_a_command_that_is_a_test
	"sat a(w:float[3,2]) := isnan(w). a({nan}:float[3,2])"
	"%[0-9]+: T[\r\n]"
	FAIL_REGEX "unresolved|Error|Assertion|Segmentation|UNKNOWN" REQUIRES bv)
add_repl_test(numeric_types-float_recurrence_that_starts_with_a_test
	"p[0](w:float[3,2]) := isnan(w). p[n](w:float[3,2]) := !p[n-1](w). sat p[2]({nan}:float[3,2]). sat p[1]({nan}:float[3,2])"
	"%[0-9]+: T[\r\n][^%]*%[0-9]+: F[\r\n]"
	FAIL_REGEX "unresolved|Error|Assertion|Segmentation|UNKNOWN" REQUIRES bv)
# p has no fixed point at 1.0: its value there is the fallback.
add_repl_test(numeric_types-float_fallback_that_is_a_test
	"p[0](x:float[3,2]) := x = 0. p[n](x:float[3,2]) := !p[n-1](x). sat p({1.0}:float[3,2]) fallback isnan({nan}:float[3,2])"
	"%[0-9]+: T[\r\n]"
	FAIL_REGEX "unresolved|Error|Assertion|Segmentation|UNKNOWN" REQUIRES bv)
add_repl_test(numeric_types-float_stored_test_is_read_again
	"isnan({nan}:float[3,2]). n %1 && T. sat %1"
	"%1: (T|isnan[^\r\n]*)[\r\n][^%]*%[0-9]+: T[\r\n]"
	FAIL_REGEX "unresolved|Error|Assertion|Segmentation|UNKNOWN" REQUIRES bv)
