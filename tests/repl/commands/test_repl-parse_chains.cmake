#
# A chain of one binary operator without parentheses, `a && b && c`, was
# ambiguous for the parser: every bracketing of it was a reading, so the work
# of the parse grew faster than the square of the length of the chain (400
# conjuncts took about 30 s, where parenthesised they took 3 s). The parser
# picks the one bracketing that groups to the right, so the grammar now
# states that one: the left operand of a connective is not a chain of the same
# operator, and the operands of a term operator are terms of the levels of
# precedence that can stand there.
#
# The timed cases have a TIMEOUT far above the time of the parse: it is
# enforced only in an optimized build, and it fails the case when the
# length of the chain makes the parse take the time it took.
#

include(add_repl_test)

# chain(<out> <count> <separator> <term>): <count> copies of <term> joined by
# <separator>.
function(chain out count separator term)
	set(_terms)
	foreach(_i RANGE 1 ${count})
		list(APPEND _terms "${term}")
	endforeach()
	list(JOIN _terms "${separator}" _chain)
	set(${out} "${_chain}" PARENT_SCOPE)
endfunction()

chain(_and 800 " && " "<:x>:sbf = 0")
add_repl_test(parse_chains-and_chain "sat ${_and}" "%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "%[0-9]+: F|limit reached" TIMEOUT 120)
chain(_or 800 " || " "<:x>:sbf = 0")
add_repl_test(parse_chains-or_chain "sat ${_or}" "%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "%[0-9]+: F|limit reached" TIMEOUT 120)
# A term of 800 operands takes about 3 s.
chain(_bf_or 800 " | " "x:sbf")
add_repl_test(parse_chains-bf_or_chain "sat ex x ${_bf_or} = 0" "%1: T[\r\n]"
	NO_TRACE FAIL_REGEX "%[0-9]+: F|limit reached" TIMEOUT 60)
chain(_bf_xor 800 " ^ " "x:sbf")
add_repl_test(parse_chains-bf_xor_chain "valid all x ${_bf_xor} = 0" "%1: T[\r\n]"
	NO_TRACE FAIL_REGEX "%[0-9]+: F|limit reached" TIMEOUT 60)
chain(_bf_and 800 " & " "x:sbf")
add_repl_test(parse_chains-bf_and_chain "valid all x ${_bf_and} = x" "%1: T[\r\n]"
	NO_TRACE FAIL_REGEX "%[0-9]+: F|limit reached" TIMEOUT 60)

# The bracketing of a chain is the same as before. An implication is not
# associative: F -> F -> F is F -> (F -> F), which holds, where
# (F -> F) -> F does not. F <- T <- F is F <- (T <- F), which fails.
add_repl_test(parse_chains-imply_groups_right "sat F -> F -> F" "%1: T[\r\n]"
	NO_TRACE FAIL_REGEX "%[0-9]+: F")
add_repl_test(parse_chains-rimply_groups_right "sat F <- T <- F" "%1: F[\r\n]"
	NO_TRACE FAIL_REGEX "%[0-9]+: T")
# A chain beside another connective keeps its precedence and its answer.
add_repl_test(parse_chains-mixed_connectives
	"sat ex x (x:sbf = 0 && x = 0 || x != 0 && x != 0 -> x = 0 && x = 0 && x = 0)"
	"%1: T[\r\n]" NO_TRACE FAIL_REGEX "%[0-9]+: F")
add_repl_test(parse_chains-short_chain_control
	"sat ex x (x:sbf = 0 && x:sbf != 0 && x:sbf = 0)" "%1: F[\r\n]" NO_TRACE
	FAIL_REGEX "%[0-9]+: T")

# With long names yUT is a name. No name begins with a digit, so in 0UT the U
# is the temporal operator. Even a late operand can change the reading.
chain(_before_until 34 " && " "a = b")
add_repl_test(parse_chains-until_inside_a_name
	"${_before_until} && x=yUT" "x = yUT"
	FLAGS --charvar=false NO_TRACE FAIL_REGEX "x = y U T|Error")
add_repl_test(parse_chains-until_after_a_digit
	"${_before_until} && x=0UT" "x = 0 U T"
	FLAGS --charvar=false NO_TRACE FAIL_REGEX "Error")

# The operators of a term bind as the README lists them, two of one level
# before two tighter ones too: the value tells which way a chain is read.
# 1 + 1 + (3 ^ (2 & 2)) is 3 and (1 + 1 + 3) ^ (2 & 2) is 7.
string(CONCAT _at "a:bv[8] = {1} && b:bv[8] = {1} && c:bv[8] = {3}"
	" && d:bv[8] = {2} && e:bv[8] = {2}")
add_repl_test(parse_chains-sum_then_xor_and_and
	"valid all a, b, c, d, e (${_at} -> a + b + c ^ d & e = {3})" "%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "%[0-9]+: F")
# 1 + 1 + (3 * 2 * 2) is 14 and (1 + 1 + 3 * 2) * 2 is 16
add_repl_test(parse_chains-sum_then_two_products
	"valid all a, b, c, d, e (${_at} -> a + b + c * d * e = {14})" "%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "%[0-9]+: F")
# 3 - 1 - (3 ^ (2 & 2)) is 1 and (3 - 1 - 3) ^ (2 & 2) is 253
add_repl_test(parse_chains-difference_then_xor_and_and
	"valid all a, b, c, d, e (${_at} -> c - a - c ^ d & e = {1})" "%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "%[0-9]+: F")
# 3 * 3 * (3 ^ (2 & 2)) is 9 and (3 * 3 * 3) ^ (2 & 2) is 25
add_repl_test(parse_chains-product_then_xor_and_and
	"valid all a, b, c, d, e (${_at} -> c * c * c ^ d & e = {9})" "%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "%[0-9]+: F")

# A formula nested deeper than the stack shapes is refused before the
# parser's shaping of the parse tree (a stack frame per level) overflows the
# stack. The limit follows the stack of the reading thread, and the CLI
# reads on a stack of 1 GiB (main.cpp), so a formula in 5000 nested `!(`
# (20000 levels of the tree, `!(...)` is four) is read and answered: it was
# refused by a fixed limit of 10000 levels, sized for 8 MiB. The refusal on a
# small stack is tested in test_tau_tree_from_parser. Windows and wasm keep
# the fixed 16 MiB stack they link, and the line is too long for a Windows
# command line.
if(NOT WIN32 AND NOT EMSCRIPTEN)
	string(REPEAT "!(" 5000 _deep_negs_open)
	string(REPEAT ")" 5000 _deep_negs_close)
	add_repl_test(parse_chains-nesting_5000_deep_read
		"n ${_deep_negs_open}x = 0${_deep_negs_close}"
		"%1: x = 0[\r\n]" NO_TRACE
		FAIL_REGEX "too deep to be read|core dumped|Segmentation fault"
		TIMEOUT 300)
endif()
# control: 1000 levels are read and answered
string(REPEAT "!(" 1000 _negs_open)
string(REPEAT ")" 1000 _negs_close)
add_repl_test(parse_chains-nesting_1000_deep_answered
	"n ${_negs_open}x = 0${_negs_close}"
	"%1: x = 0[\r\n]" NO_TRACE
	FAIL_REGEX "too deep to be read|core dumped|Segmentation fault" TIMEOUT 120)
