#
# A printed binder name never takes the name of a free variable or of
# another binder, and always reads back as one name. A name that is already
# safe keeps devel's spelling b<id + n>.
#

include(add_repl_test)

# the sum saturates at the int_t maximum, the name of the free variable
add_repl_test(print_binder_names-past_a_free_name_at_the_int_bound
	"ex x x != b2147483647"
	"%1: ex b2147483648 b2147483648 != b2147483647")
# both sums saturate: the second binder moves on
add_repl_test(print_binder_names-two_binders_past_the_int_bound
	"all x ex y (b2147483646 = 0 || x != y)"
	"%1: all b2147483647 ex b2147483648 b2147483646 = 0 [|][|] b2147483647 != b2147483648")
add_repl_test(print_binder_names-history_reads_it
	"ex x x != b2147483647. n (%1) <-> (ex x x != b2147483647)" "%2: T")
add_repl_test(print_binder_names-qelim_past_a_free_name
	"ex x:bv[1] x<b2147483647. qelim ex x:bv[1] x<b2147483647"
	"%1: ex b2147483648(:bv\\[1\\])? b2147483648 < b2147483647.*%2: [^\r\n]*b2147483647"
	FAIL_REGEX "kept a quantifier|%2: [^\r\n]*ex b|Error")
# a binder normalization keeps has a name that reads back as one variable
add_repl_test(print_binder_names-generated_binder_reads_as_one_name
	"n (fall y:bv[2] (y+{1}:bv[2])) = y:bv[2]"
	"%1: y = fall b1(:bv\\[2\\])? b1[+]")
# controls: a safe name keeps its spelling
add_repl_test(print_binder_names-long_free_name_keeps_the_spelling
	"ex x x != b99999999999"
	"%1: ex b2147483647 b2147483647 != b99999999999")
add_repl_test(print_binder_names-small_ids_keep_the_spelling
	"all x b3x = 0" "%1: all b4 b3 b4 = 0")
# the binder that mnf keeps apart is one name: `fq1` reads as f and q1
add_repl_test(print_binder_names-mnf_kept_binder_is_one_name
	"mnf all y:bv[4] (y != 0 -> y <= (fall y:bv[4] (x:bv[4] + y)))"
	"fall b[0-9]+(:bv\\[4\\])? " FAIL_REGEX "fall [a-z][a-z]" REQUIRES bv)
