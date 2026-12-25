#
# A call with a fallback that is a formula or a term keeps its parentheses
# when it is an operand: the fallback extends as far right as it can.
#

include(add_repl_test)

add_repl_test(print_fallback-formula_operand
	"r[0]() := T. r[n]() := T. (r() fallback T) && F"
	"%1: [(]r[(][)] fallback T[)] && F")
add_repl_test(print_fallback-term_operand
	"r[0]():tau := 1. r[n]():tau := 1. (r() fallback 0) & c"
	"%1: [(]r[(][)] fallback 0[)]c")
add_repl_test(print_fallback-alone_keeps_none
	"r[0]() := T. r[n]() := T. r() fallback T" "%1: r[(][)] fallback T")
add_repl_test(print_fallback-first_keeps_none
	"r[0]() := T. r[n]() := T. (r() fallback first) && F"
	"%1: r[(][)] fallback first && F")
add_repl_test(print_fallback-history_reads_it
	"r[0]() := T. r[n]() := T. (r() fallback T) && F. sat (%1)" "%2: F")
# first and last followed by a name without a sign: `r() fallback firstc`
add_repl_test(print_fallback-first_before_a_name
	"r[0]():tau := 1. r[n]():tau := 1. (r() fallback first) & c"
	"%1: [(]r[(][)] fallback first[)]c")
# control: a fallback at the end of the text takes in nothing
add_repl_test(print_fallback-final_operand_keeps_none
	"p[0]() := T. p[n]() := T. T && p() fallback F"
	"%1: T && p[(][)] fallback F")
# and before any term operator: `r() fallback first^1` reads the fallback
# as the product f i r s t xor 1
add_repl_test(print_fallback-first_before_a_term_operator
	"r[0]():tau := 1. r[n]():tau := 1. (r() fallback first)^1"
	"%1: [(]r[(][)] fallback first[)]\\^1[\r\n]")
add_repl_test(print_fallback-last_before_a_term_operator
	"r[0]():tau := 1. r[n]():tau := 1. (r() fallback last)|x"
	"%1: [(]r[(][)] fallback last[)][|]x[\r\n]")

# A call with a fallback can be the whole body of a definition. The steps of r
# are T, F, T, ..., a loop.
add_repl_test(print_fallback-whole_body_of_a_definition
	"r[0]() := T. r[n]() := !r[n-1](). q() := r() fallback T. sat q()"
	"%1: T[\r\n]" NO_TRACE FAIL_REGEX "%1: F|semantic error")
# control: the fallback on the call of the main formula
add_repl_test(print_fallback-body_without_fallback_is_accepted
	"r[0]() := T. r[n]() := r[n-1](). r() fallback T"
	"%1: r[(][)] fallback T"
	FAIL_REGEX "no meaning in the body|semantic error")
