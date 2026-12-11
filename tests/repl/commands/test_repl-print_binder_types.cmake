#
# A binder prints the type of its variable when it is not tau: without it
# the printed text quantifies over tau.
#

include(add_repl_test)

add_repl_test(print_binder_types-all "all x:bv[1] (x = 0 || x = 1)"
	"%1: all b1:bv\\[1\\] b1 = 0 [|][|] b1 = 1")
add_repl_test(print_binder_types-two_binders "all x:bv[2] ex y:bv[2] x + y = 0"
	"%1: all b2:bv\\[2\\] ex b1:bv\\[2\\] b2[+]b1 = 0")
add_repl_test(print_binder_types-sbf "ex x:sbf x y = 0"
	"%1: ex b1:sbf b1 ?y = 0")
# the body gives the type back: a constant beside the bound variable
add_repl_test(print_binder_types-typed_by_a_constant "ex x:sbf x = { a }:sbf"
	"%1: ex b1 b1 = { a }:sbf")
add_repl_test(print_binder_types-tau_needs_none "ex x x = 0" "%1: ex b1 b1 = 0")
add_repl_test(print_binder_types-history_reads_it
	"all x:bv[1] (x = 0 || x = 1). valid (%1)" "%2: T")
# the operand of a cast is typed before the atom around it: an occurrence
# of the bound variable there needs the binder's annotation, although a
# stream gives it the type elsewhere
# (the cast operand keeps its type with claude-print-cast-operand-type)
add_repl_test(print_binder_types-occurrence_under_a_cast
	"all x:bv[1] ((bv[2])x=0 && x=i[0]:bv[1])"
	"%1: all b1:bv\\[1\\] [(]bv\\[2\\][)] b1(:bv\\[1\\])? = 0 ")
# control: a cast beside the variable gives it its target type
add_repl_test(print_binder_types-typed_by_a_cast
	"ex x:bv[2] x=(bv[2])i[0]:bv[1]"
	"%1: ex b1 b1 = [(]bv\\[2\\][)] i\\[0\\]:bv\\[1\\]")
# the transform hunt: dnf of a qlt binder printed it untyped, and the text
# read back over tau is satisfiable where the formula is not. A qlt value
# is one rational and has no complement (#323), so the formula compares two
# points, which a total order makes comparable and a Boolean algebra need
# not (`sat ex x ex y !(x <= y) && !(y <= x)` over tau is T)
add_repl_test(print_binder_types-dnf_qlt_binder
	"dnf ex x:qlt ex y:qlt !(x <= y) && !(y <= x)"
	"%1: ex b[0-9]+:qlt, b[0-9]+:qlt " REQUIRES qlt)
add_repl_test(print_binder_types-dnf_qlt_binder_reads_back
	"dnf ex x:qlt ex y:qlt !(x <= y) && !(y <= x). sat (%1)" "%2: F[\r\n]"
	REQUIRES qlt)
