#
# The printed name of a bound variable, b<n>, is shifted past every free
# variable named b<m>, in decimal digits of any length: no printed binder
# takes the name of a free variable or of another binder.
#

include(add_repl_test)

add_repl_test(print_binder_names-past_a_free_name_at_the_int_bound
	"ex x x != b2147483647"
	"%1: ex b2147483648 b2147483648 != b2147483647")
add_repl_test(print_binder_names-two_binders_past_the_int_bound
	"all x ex y (b2147483646 = 0 || x != y)"
	"%1: all b2147483648 ex b2147483647 b2147483646 = 0 [|][|] b2147483648 != b2147483647")
add_repl_test(print_binder_names-past_a_long_free_name
	"ex x x != b99999999999"
	"%1: ex b100000000000 b100000000000 != b99999999999")
add_repl_test(print_binder_names-history_reads_it
	"ex x x != b2147483647. valid (%1) <-> (ex x x != b2147483647)" "%2: T")
add_repl_test(print_binder_names-qelim_past_a_free_name
	"qelim ex x:bv[1] x<b2147483647"
	"%1: ex b2147483648(:bv\\[1\\])? b2147483648 < b2147483647")
