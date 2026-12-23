#
# A right operand of !&, !| or !^ that is the same operator keeps its
# parentheses (the grammar chains them to the left; nand and nor are not
# associative, and xnor, which is, keeps the tree as written), and so does a
# conditional that is the condition of a conditional. A then-branch of a
# conditional that ends in a type annotation is parenthesised too, as the
# separator `:` after it would read as part of the type.
#

include(add_repl_test)

add_repl_test(print_grouping-nand_right "i1[0]:bv[2] !& (i2[0]:bv[2] !& i3[0]:bv[2])"
	"%1: i1\\[0\\]:bv\\[2\\]!&[(]i2\\[0\\]:bv\\[2\\]!&i3\\[0\\]:bv\\[2\\][)]")
add_repl_test(print_grouping-nor_right "i1[0]:bv[2] !| (i2[0]:bv[2] !| i3[0]:bv[2])"
	"%1: i1\\[0\\]:bv\\[2\\]!\\|[(]i2\\[0\\]:bv\\[2\\]!\\|i3\\[0\\]:bv\\[2\\][)]")
add_repl_test(print_grouping-xnor_right "i1[0]:bv[2] !^ (i2[0]:bv[2] !^ i3[0]:bv[2])"
	"%1: i1\\[0\\]:bv\\[2\\]!\\^[(]i2\\[0\\]:bv\\[2\\]!\\^i3\\[0\\]:bv\\[2\\][)]")
add_repl_test(print_grouping-nand_left_keeps_none "(i1[0]:bv[2] !& i2[0]:bv[2]) !& i3[0]:bv[2]"
	"%1: i1\\[0\\]:bv\\[2\\]!&i2\\[0\\]:bv\\[2\\]!&i3\\[0\\]:bv\\[2\\]")
add_repl_test(print_grouping-conditional_as_condition
	"(a = 0 ? b = 0 : c = 0) ? d = 0 : e = 0"
	"%1: [(]a = 0 [?] b = 0 : c = 0[)] [?] d = 0 : e = 0")
# the echo of the input with the parentheses must keep them (the input without
# them reads the other way, so the round trip corpus cannot tell)
add_repl_test(print_grouping-conditional_then_ends_in_sbf_constant
	"z = 0 ? (x = { a }:sbf) : y = 0"
	"%1: z = 0 [?] \\(x = \\{ a \\}:sbf\\) : y = 0")
add_repl_test(print_grouping-conditional_then_ends_in_bv_constant
	"z = 0 ? (x = { 1 }:bv[8]) : y = 0"
	"%1: z = 0 [?] \\(x = \\{ 1 \\}:bv\\[8\\]\\) : y = 0")
add_repl_test(print_grouping-conditional_as_else_keeps_none
	"a = 0 ? b = 0 : (c = 0 ? d = 0 : e = 0)"
	"%1: a = 0 [?] b = 0 : c = 0 [?] d = 0 : e = 0")
add_repl_test(print_grouping-history_reads_the_conditional
	"(x = 0 ? T : F) ? F : T. valid all x ((%1) <-> ((x = 0 ? T : F) ? F : T))" "%2: T")
# the parser groups `<->` to the right: a left-nested one keeps its
# parentheses, a right-nested one is written without them
add_repl_test(print_grouping-equivalence_left_nested
	"(a = 0 <-> b = 0) <-> c = 0" "%1: [(]a = 0 <-> b = 0[)] <-> c = 0")
add_repl_test(print_grouping-equivalence_right_nested_keeps_none
	"a = 0 <-> (b = 0 <-> c = 0)" "%1: a = 0 <-> b = 0 <-> c = 0")
