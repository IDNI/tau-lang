#
# Numbers in a term that stands alone
#

include(add_repl_test)

# A cast or a bits that names no width has that of its operand, in a term alone as in
# an equation.
foreach(_case "bits|n bits({1.0}:f16)|{ 15360 }:bv.16."
	"bits_no_n|bits({1.0}:f16)|{ 15360 }:bv.16."
	"bits_brackets|n (bits({1.0}:f16))|{ 15360 }:bv.16."
	"bits_wide|n bits({1.0}:f32)|{ 1065353216 }:bv.32."
	"bits_plus|n bits({1.0}:f16) + {1}|{ 15361 }:bv.16."
	"bits_zero|n bits({1.0}:f16) + 0|{ 15360 }:bv.16."
	"bits_width_beside|n bits({1.0}:f16) + {1}:bv[16]|{ 15361 }:bv.16."
	"int|n (int) {3}:bv[4]|{ 3 }:int.4."
	"int_negative|n (int) {9}:bv[4]|{ -7 }:int.4."
	"bv|n (bv) {-7}:int[4]|{ 9 }:bv.4."
	"equation|n x = bits({1.0}:f16)|x = { 15360 }:bv.16.")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _input)
	list(GET _case 2 _value)
	add_repl_test(numeric_terms-width_of_the_operand_${_name} "${_input}"
		"%1: ${_value}" FAIL_REGEX "rror|not those of|no explicit bitwidth" NO_TRACE)
endforeach()
# bits do not say their format
add_repl_test(numeric_terms-frombits_alone_needs_a_format
	"n frombits({15360}:bv[16])"
	"frombits needs the format of its value" FAIL_REGEX "%1:|has 0 bits" NO_TRACE)
add_repl_test(numeric_terms-frombits_alone_with_a_format
	"n frombits({15360}:bv[16]):f16"
	"%1: { 1.0 }:f16" FAIL_REGEX "rror" NO_TRACE)
