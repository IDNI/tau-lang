#
# `n` of a call written where a formula stands, whose definition is a
# function: the call is the term it applies to and is normalized as that
# term, with no `always` around it.
#

include(add_repl_test)

set(_pattern_fail "${TAU_REPL_DEFAULT_FAIL_REGEX}|always")

add_repl_test(function_call_as_formula-normalize_stream_term
	"f(z) := z. n f(i1[t])"
	"%1: i1\\[t\\]:tau[\r\n]" FAIL_REGEX "${_pattern_fail}")
add_repl_test(function_call_as_formula-normalize_typed_stream_term
	"f(z:sbf):sbf := z. n f(i1[t])"
	"%1: i1\\[t\\]:sbf[\r\n]" FAIL_REGEX "${_pattern_fail}")
# Controls, unchanged: the stream term itself, a call without a stream, a
# predicate call and a call in a term position.
add_repl_test(function_call_as_formula-control_stream_term
	"n i1[t]"
	"%1: i1\\[t\\]:tau[\r\n]" FAIL_REGEX "${_pattern_fail}")
add_repl_test(function_call_as_formula-control_term_without_stream
	"f(z) := z'. n f(x)"
	"%1: x'[\r\n]")
add_repl_test(function_call_as_formula-control_predicate_call
	"p(z) := z = 0. n p(x)"
	"%1: x = 0[\r\n]")
add_repl_test(function_call_as_formula-control_term_position
	"f(z) := z. n f(x) | y"
	"%1: x[|]y[\r\n]")
