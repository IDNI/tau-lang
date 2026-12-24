# A bare `1` at bv[n], n > 1, is the top element, all bits set, and not the
# number one. Written where a number is meant it is accepted with a warning,
# one line for a type and a command. (`int[n]` and the floating-point types,
# whose top is -1 and no number, refuse it.)
#

include(add_repl_test)

set(_one_note "1 is the top element of bv\\[3\\], all bits set [(]7[)]; the number one is [{]1[}]:bv\\[3\\]")

# in an equation with a variable, an order, an operator, a shift, a call
foreach(_case "equation|n x:bv[3] = 1" "disequation|n 1 != x:bv[3]"
		"order|n x:bv[3] < 1" "sum|n x:bv[3] + 1 = 0"
		"shift|n x:bv[3] >> 1 = 0" "low_bit|n x:bv[3] & 1 = 0"
		"argument|h(w:bv[3]) := w. n h(1) = x:bv[3]"
		"stream|sat G (o1[t]:bv[3] = 1)")
	string(FIND "${_case}" "|" _bar)
	string(SUBSTRING "${_case}" 0 ${_bar} _name)
	math(EXPR _bar "${_bar} + 1")
	string(SUBSTRING "${_case}" ${_bar} -1 _cmd)
	add_repl_test(bare_one-${_name} "${_cmd}" "${_one_note}"
		FAIL_REGEX "Error|top element.*top element"
		REQUIRES bv)
endforeach()
# the verdict is the one of the top: 4 shifted by 7
add_repl_test(bare_one-shift_by_all_bits_set
	"sat {4}:bv[3] >> 1 = 0. sat {4}:bv[3] >> {1}:bv[3] = {2}:bv[3]"
	"${_one_note}.*: T[\r\n].*: T" REQUIRES bv)
add_repl_test(bare_one-wide
	"n x:bv[100] = 1" "all bits set [(]2\\^100 - 1[)]" REQUIRES bv)

# the top is meant: a Boolean combination, all bits set by 0' or with the type
foreach(_case "excluded_middle|valid all x:bv[3] x | x' = 1"
		"complement|n x:bv[3]' = 1" "union|n x:bv[3] | y = 1"
		"complement_of_0|n x:bv[3] = 0'" "typed|n x:bv[3] = 1:bv[3]"
		"zero|n x:bv[3] = 0" "one_bit|n x:bv[1] = 1" "sbf|n x:sbf = 1"
		"number_one|n x:bv[3] = {1}:bv[3]")
	string(FIND "${_case}" "|" _bar)
	string(SUBSTRING "${_case}" 0 ${_bar} _name)
	math(EXPR _bar "${_bar} + 1")
	string(SUBSTRING "${_case}" ${_bar} -1 _cmd)
	add_repl_test(bare_one-silent_${_name} "${_cmd}" "%1: "
		FAIL_REGEX "Error|top element" REQUIRES bv)
endforeach()

# Said where the text is typed, and not again with the commands after it, which
# read the definition and the history entry again.
add_repl_test(bare_one-said_once_for_a_definition
	"h(w:bv[3]) := w + 1. sat ex y y = 0. sat h({1}:bv[3]) = {2}:bv[3]. n %1"
	"${_one_note}.*: T[\r\n].*: T[\r\n].*: T" REQUIRES bv
	FAIL_REGEX "Error|top element.*top element")
add_repl_test(bare_one-said_once_for_two_ones
	"n x:bv[3] = 1 && y:bv[3] + 1 = 0" "${_one_note}" REQUIRES bv
	FAIL_REGEX "Error|top element.*top element")

# Every other number means itself, beside a bare 1 too. A negative one is refused,
# and the error says what to write.
add_repl_test(bare_one-number_at_bv "n x:bv[3] = 3"
	"%1: x = [{] 3 [}]:bv\\[3\\]" FAIL_REGEX "top element|rror" REQUIRES bv)
add_repl_test(bare_one-number_beside_one "n x:bv[3] = 1 + 2" "${_one_note}" FAIL_REGEX "rror" REQUIRES bv)
add_repl_test(bare_one-number_at_int "n x:int[4] = 3"
	"%1: x = [{] 3 [}]:int\\[4\\]" FAIL_REGEX "top element|rror" REQUIRES bv)
add_repl_test(bare_one-negative_number_at_int "n x:int[4] < -3"
	"a negative number is written in braces: [{] -3 [}]:int\\[4\\]" NO_FAIL_REGEX REQUIRES bv)
add_repl_test(bare_one-number_at_a_float "n x:f16 = 3"
	"%1: x = [{] 3[.]0 [}]:f16" FAIL_REGEX "top element|rror" REQUIRES bv)
add_repl_test(bare_one-negative_number_at_a_float "n x:f16 = -3"
	"a negative number is written in braces: [{] -3[.]0 [}]:f16" NO_FAIL_REGEX REQUIRES bv)