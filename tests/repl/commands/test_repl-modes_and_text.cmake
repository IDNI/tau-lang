include(add_repl_test)

#
# What the text of a formula does not say: the modes `overflow` and
# `rounding` it is read in, the type a stream takes from arithmetic, and the
# types and calls of a formula that the engine writes as text and reads again.
#

# Under `overflow off` an operator is typed in an early round of the
# inference, and the last round does not enter it. A run knows the type of a
# stream that stands below arithmetic only: it asks for the input, and prints
# the output once. The answers are i1 + 1 with nine bits, and the one o1 with
# o1 + 1 = 5.
add_multiline_repl_test(modes_and_text-run_input_below_arithmetic_only
	"o2\\[0\\] := 4[\r\n].*o2\\[1\\] := 256[\r\n]"
	"overflow off"
	"run 2 steps G(o2[t]:bv[9] = i1[t]:bv[8] + {1}:bv[8])" "3" "255"
	FAIL_REGEX "unsolved|rror" TIMEOUT 60 REQUIRES bv)
add_multiline_repl_test(modes_and_text-run_output_below_arithmetic_only
	"o1\\[0\\] := 4[\r\n]"
	"overflow off"
	"run 1 steps G(o1[t]:bv[8] + {1}:bv[8] = {5}:bv[9])"
	FAIL_REGEX "o1\\[0\\] := 0|unsolved|rror" TIMEOUT 60 REQUIRES bv)
# a stream that a quantifier binds is not the stream of that name
add_multiline_repl_test(modes_and_text-bound_stream_types_no_stream
	"%[0-9]+: T[\r\n]"
	"overflow off"
	"p(x:bv[9]) := ex o7[t]:bv[8] x = o7[t]:bv[8] + {1}:bv[8]"
	"sat o7[0]:sbf = 0"
	FAIL_REGEX "Incompatible|%[0-9]+: F" TIMEOUT 60 REQUIRES bv)

# One command holds one text of a constant in two modes. With wrap-around
# 255 + 1 is 0, so the constant is 0; with nine bits no sum is 0 and it is 1.
set(_two_modes "{ all x:bv[8] x + {1}:bv[8] != 0 }:tau")
add_repl_test(modes_and_text-constant_in_two_modes
	"sat ${_two_modes} = 0 && { overflow off. ${_two_modes} = 1 }:tau = 1"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(modes_and_text-constant_in_two_modes_off_first
	"sat { overflow off. ${_two_modes} = 1 }:tau = 1 && ${_two_modes} = 0"
	"%1: T[\r\n]" REQUIRES bv)
# rounded up, 2^24 + 1 is 2^24 + 2; to even it is 2^24
set(_two_roundings "{ {16777216.0}:f32 + {1.0} = {16777218.0} }:tau")
add_repl_test(modes_and_text-constant_in_two_roundings
	"sat ${_two_roundings} = 0 && { rounding up. ${_two_roundings} = 1 }:tau = 1"
	"%1: T[\r\n]" REQUIRES bv)

# A side of `&&&`, `|||` and `-` is read again from its text, and S &&& G(T)
# is S. neg turns the sign bit and abs clears it: neg(0.0) is -0.0, which is
# another value than 0.0, and abs keeps the payload of a NaN. `0 - x` does
# neither.
add_repl_test(modes_and_text-side_with_neg
	"realizable G(o1[t]:f32 = neg({0.0}:f32) && o1[t] = {-0.0}:f32) &&& G(T)"
	"%1: T[\r\n]" REQUIRES bv ltlsynt)
add_repl_test(modes_and_text-side_with_neg_is_not_zero_minus
	"realizable G(o1[t]:f32 = neg({0.0}:f32) && o1[t] = {0.0}:f32) &&& G(T)"
	"%1: F[\r\n]" REQUIRES bv ltlsynt)
add_repl_test(modes_and_text-side_with_abs
	"realizable G(o1[t]:f32 = abs({#xffc00001}:f32) && o1[t] = {#x7fc00001}:f32) &&& G(T)"
	"%1: T[\r\n]" REQUIRES bv ltlsynt)
# an entry as one side, its streams typed, beside a side that writes the types
add_multiline_repl_test(modes_and_text-entry_beside_written_types
	"%2: T[\r\n]"
	"G(o1[t]:bv[8] = i1[t]:bv[8])"
	"realizable %1 &&& G(o1[t]:bv[8] = i1[t]:bv[8])"
	FAIL_REGEX "%2: F|is not one of" REQUIRES bv ltlsynt)
# An entry keeps a comparison of signed values over the bits, with sums that
# wrap around; without overflow they would be read again as sums that do not.
# The output is below 1 and equal to an input that can be 1.
add_multiline_repl_test(modes_and_text-signed_entry_without_overflow
	"%2: F[\r\n]"
	"overflow off"
	"G(o1[t]:int[2] < {1}:int[2])"
	"realizable %1 &&& G(o1[t] = i1[t])"
	FAIL_REGEX "%2: T" REQUIRES bv ltlsynt)
# -1 stays -1 in the wider type
add_multiline_repl_test(modes_and_text-signed_cast_in_an_entry
	"%2: T[\r\n].*%3: F[\r\n]"
	"overflow off"
	"G(o1[t]:int[4] = (int[4]) i1[t]:int[3])"
	"realizable %1 &&& G(i1[t] = {-1}:int[3] -> o1[t] = {-1}:int[4])"
	"realizable %1 &&& G(i1[t] = {-1}:int[3] -> o1[t] = {7}:int[4])"
	FAIL_REGEX "%2: F|%3: T" REQUIRES bv ltlsynt)
# a sum of an entry has its type, one bit more than its terms
add_multiline_repl_test(modes_and_text-sum_in_an_entry_without_overflow
	"%2: T[\r\n]"
	"overflow off"
	"G(o1[t]:bv[5] = i1[t]:bv[4] + {1}:bv[4])"
	"realizable %1 &&& G(T)"
	FAIL_REGEX "%2: F|widths" REQUIRES bv ltlsynt)

# a definition is shown with the operators it is written with
add_repl_test(modes_and_text-definition_shows_signed_order
	"p(x:int[4]) := x < {3}:int[4]. definitions"
	"\\[1\\] p[^\r\n]* := \\(x(:int.4.)? < { 3 }:int.4.\\).*\\[1\\] p[^\r\n]* := \\(x(:int.4.)? < { 3 }:int.4.\\)"
	REQUIRES bv)
add_repl_test(modes_and_text-definition_shows_neg
	"h(x:f32) := neg(x). definitions 1"
	"\\[1\\] h[^\r\n]* := neg\\(x(:f32)?\\).*h[^\r\n]* := neg\\(x(:f32)?\\)"
	REQUIRES bv)

# An entry stands for its text, read in the mode of the question: under
# `overflow on` 3 + 1 wraps to 0, so the output is 0 where the input is 3, also
# after a directive on the line of the question, and whatever types are printed.
add_multiline_repl_test(modes_and_text-exact_entry_under_overflow_on
	"%2: F[\r\n].*%3: T[\r\n].*%4: F[\r\n].*%5: T[\r\n]"
	"overflow off"
	"G(o1[t]:bv[3] = (bv[3]) (i1[t]:bv[2] + {1}:bv[2]))"
	"overflow on. realizable %1 &&& G(i1[t] = {3}:bv[2] -> o1[t] = {4}:bv[3])"
	"realizable %1 &&& G(i1[t] = {3}:bv[2] -> o1[t] = {0}:bv[3])"
	"set print-types on"
	"realizable G(i1[t] = {3}:bv[2] -> o1[t] = {4}:bv[3]) &&& %1"
	"overflow off. realizable G(o1[t]:bv[3] = (bv[3]) i1[t]:bv[2]) ||| %1"
	FAIL_REGEX "%2: T|%3: F|%4: T|rror" REQUIRES bv ltlsynt)

# the function of an application prints no type: its node has the type of the
# algebra, and its binder prints the type of the function
add_multiline_repl_test(modes_and_text-entry_with_a_function
	"%2: T[\r\n]"
	"overflow off"
	"G(ex f:bf<sbf>[1->1] (f(0) = o1[t]:sbf && f(1) = 0))"
	"realizable %1 &&& G(o1[t] = 0)"
	FAIL_REGEX "%2: F|is written with the type" REQUIRES ltlsynt)
add_repl_test(modes_and_text-definition_shows_a_function
	"set print-types on. p(x:sbf) := ex f:bf<sbf>[1->1] (f(0) = x && f(1) = 0)"
	"\\[1\\] p[^\r\n]* := \\(ex b1:bf<sbf>.1->1. b1\\(0\\) = x:sbf && b1\\(1\\) = 0\\)")
# (bv[16]) x is the number x, bits(x) its pattern of the same width
add_repl_test(modes_and_text-definition_shows_a_cast_of_the_number
	"set print-types on. q(x:float[5,11], y:bv[16]) := y = (bv[16]) x"
	"\\[1\\] q[^\r\n]* := \\(y:bv.16. = \\(bv.16.\\) x:f16\\)"
	REQUIRES bv)

# A constant without a type is read by the line that gives the type, in the
# modes of the line it was written in: 3 + 1 is 4 in the three bits it has under
# `overflow off`, and 0 in two bits; rounded up, 2^24 + 1 is 2^24 + 2.
set(_sum "{ (bv[3]) ({3}:bv[2] + {1}:bv[2]) = {4}:bv[3] }")
add_repl_test(modes_and_text-untyped_constant_of_overflow_off
	"overflow off. q(x) := x = ${_sum}. overflow on. sat q(1)"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|rror" REQUIRES bv)
add_repl_test(modes_and_text-untyped_constant_of_overflow_on
	"q(x) := x = ${_sum}. overflow off. sat q(1)"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|rror" REQUIRES bv)
# An entry is read in the mode of the question: 16777217 lies between two
# numbers of f32, and to the even one is down.
add_multiline_repl_test(modes_and_text-untyped_constant_of_an_entry
	"%2: F[\r\n]"
	"rounding up" "{ {16777216.0}:f32 + {1.0} = {16777218.0} } != 0"
	"rounding even" "sat %1"
	FAIL_REGEX "%2: T|rror" REQUIRES bv)
# control: in the mode it was typed in
add_multiline_repl_test(modes_and_text-untyped_constant_of_an_entry_in_its_mode
	"%2: T[\r\n]"
	"rounding up" "{ {16777216.0}:f32 + {1.0} = {16777218.0} } != 0"
	"sat %1"
	FAIL_REGEX "%2: F|rror" REQUIRES bv)
# its types follow the width rule of its line too
add_repl_test(modes_and_text-untyped_constant_typed_without_overflow
	"overflow off. w(x) := x = { ex a:bv[2] ex b:bv[2] a + b = {6}:bv[3] }. overflow on. sat w(1)"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|Unable|Incompatible" REQUIRES bv)
