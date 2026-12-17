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

# A fallback on the body of a definition is refused with the reason, not
# with the bare "the formula has a semantic error": it names the definition.
# The call in the body is a fixed-point call: an indexed call with a fallback
# is refused before, as a fallback applies only to a fixed-point call.
add_repl_test(print_fallback-body_fallback_reason_names_definition
	"r[0]() := T. r[n]() := r[n-1](). q() := r() fallback T. sat q()"
	"a fallback has no meaning in the body of a definition \\(value=q\\(\\)"
	NO_TRACE NO_FAIL_REGEX)
# control: the same definitions without a fallback in the body are accepted
# and the fallback on the call keeps working
add_repl_test(print_fallback-body_without_fallback_is_accepted
	"r[0]() := T. r[n]() := r[n-1](). r() fallback T"
	"%1: r[(][)] fallback T"
	FAIL_REGEX "no meaning in the body|semantic error")
