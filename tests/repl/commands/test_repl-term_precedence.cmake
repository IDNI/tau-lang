#
# The operators of a term bind as "Precedence of term operations" of the README
# lists them, whatever operators stand beside them: here two of one level come
# before two of a tighter one. The value tells which way a chain was read.
# test_tau_tree_from_parser compares the chains of all levels with their
# parenthesised forms.
#

include(add_repl_test)

string(CONCAT _at "a:bv[8] = {1} && b:bv[8] = {1} && c:bv[8] = {3}"
	" && d:bv[8] = {2} && e:bv[8] = {2} && h:bv[8] = {8}")

# 1 + 1 + (3 * 2 * 2) is 14 and (1 + 1 + 3 * 2) * 2 is 16
add_repl_test(term_precedence-sum_then_two_products
	"valid ${_at} -> a + b + c * d * e = {14}" "%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "%[0-9]+: F")
# 8 - 1 - (3 / 2 * 2) is 5 and (8 - 1 - 3 / 2) * 2 is 12
add_repl_test(term_precedence-difference_then_quotient_and_product
	"valid ${_at} -> h - a - c / d * e = {5}" "%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "%[0-9]+: F")
# 1 << 1 << (1 + 1 + 1) is 16 and (1 << 1 << 1 + 1) + 1 is 9
add_repl_test(term_precedence-shift_then_two_sums
	"valid ${_at} -> a << b << a + b + a = {16}" "%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "%[0-9]+: F")
# 3 * 2 * (3 !& 2 !& 2) is 250 and (3 * 2 * (3 !& 2)) !& 2 is 253
add_repl_test(term_precedence-product_then_two_nands
	"valid ${_at} -> c * d * c !& d !& e = {250}" "%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "%[0-9]+: F")
