#
# long names: the parse of a long run of letters
#
# A run of n letters starts a possible reference name and a possible indexed
# stream name at each letter, and with multi-letter variables an operand of a
# product without a separator. Without a `(`, a `[` or (multi-letter
# variables) the punctuation such a product needs, none of them can complete
# or win, and the parser leaves them out (parse_tau_text). Before, the chart
# grew quadratically in n and the work cubically: 1000 letters took about
# 10 s with single-letter variables and 45 s with multi-letter ones, in the
# parser alone, and 2000 letters eight times that.
#
# The timed cases have a TIMEOUT far above the time of the parse: it is
# enforced only in an optimized build, and it fails the case when the run
# makes the parse take the time it took. The runs stay well below the
# nesting depth the parser front end reads (parse_tree_max_depth).
#

include(add_repl_test)

string(REPEAT "a" 2000 _tau_long_word)

# charvar: the run is a product of the variable a with itself. Deciding it
# recurses deeper than the fixed 16 MiB stack a wasm module links.
if(NOT EMSCRIPTEN)
	add_repl_test(parse_long_names-charvar_run_of_2000_letters
		"sat ex a ${_tau_long_word} = 0" "%1: T[\r\n]" NO_TRACE
		FAIL_REGEX "%[0-9]+: F|Error|limit reached" TIMEOUT 40)
endif()
# var: the run is one variable
add_repl_test(parse_long_names-var_name_of_2000_letters
	"sat <:${_tau_long_word}> = 0 && <:${_tau_long_word}> != 0" "%1: F[\r\n]"
	FLAGS --charvar=false NO_TRACE
	FAIL_REGEX "%[0-9]+: T|Error|limit reached" TIMEOUT 40)
add_repl_test(parse_long_names-var_name_of_2000_letters_normalizes
	"n ${_tau_long_word} = 0 || ${_tau_long_word} != 0" "%1: T[\r\n]"
	FLAGS --charvar=false NO_TRACE
	FAIL_REGEX "%[0-9]+: F|Error|limit reached" TIMEOUT 40)

# Controls: with a `(`, a `[` or a `:` in the input the alternatives it needs
# stay, and the long name is a predicate name, a stream name or an operand of
# a product.
string(REPEAT "b" 70 _tau_name70)
add_repl_test(parse_long_names-long_predicate_name
	"${_tau_name70}(x) := x = 0. sat ex y (${_tau_name70}(y) && y != 0)"
	"%[0-9]+: F[\r\n]" FLAGS --charvar=false NO_TRACE
	FAIL_REGEX "%[0-9]+: T|Error")
add_repl_test(parse_long_names-long_stream_name
	"sat always o${_tau_name70}[t]:sbf != o${_tau_name70}[t]:sbf"
	"%1: F[\r\n]" FLAGS --charvar=false NO_TRACE
	FAIL_REGEX "%[0-9]+: T|Error")
add_repl_test(parse_long_names-long_name_in_a_product
	"sat ex ${_tau_name70}, c (${_tau_name70}:sbf c:sbf = 1 && c:sbf = 0)" "%1: F[\r\n]"
	FLAGS --charvar=false NO_TRACE FAIL_REGEX "%[0-9]+: T|Error")
# A long input that does not parse reports the full error.
add_repl_test(parse_long_names-error_of_a_long_input
	"sat ${_tau_name70} = = 0" "Syntax Error" NO_FAIL_REGEX
	FLAGS --charvar=false NO_TRACE)
