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
