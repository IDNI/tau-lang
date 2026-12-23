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
