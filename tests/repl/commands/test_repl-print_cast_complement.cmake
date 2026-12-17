#
# The complement of a cast keeps its parentheses: `((bv[4]) x)'` is not the
# cast of the complement, `(bv[4]) x'`.
#

include(add_repl_test)

add_repl_test(print_cast_complement-echo "((bv[4]) i[0]:bv[2])'"
	"%1: [(][(]bv\\[4\\][)] i\\[0\\]:bv\\[2\\][)]'")
add_repl_test(print_cast_complement-cast_of_complement "(bv[4]) i[0]:bv[2]'"
	"%1: [(]bv\\[4\\][)] i\\[0\\]:bv\\[2\\]'")
add_repl_test(print_cast_complement-twice "((bv[4]) i[0]:bv[2])''"
	"%1: [(][(]bv\\[4\\][)] i\\[0\\]:bv\\[2\\][)]''")
add_repl_test(print_cast_complement-in_a_product
	"x:bv[4] & ((bv[4]) i[0]:bv[2])' = 0"
	"%1: x&[(][(]bv\\[4\\][)] i\\[0\\]:bv\\[2\\][)]' = 0")
add_repl_test(print_cast_complement-history_reads_it
	"((bv[8]) o1[t]:bv[4])' = { 3 }:bv[8]. sat G (%1)" "%2: F")
# a program written through the printer (a tau value written to a file, a
# history reference) computes what the authored one computes: at input 0
# the authored program writes 255, the misprinted one 3
add_repl_test(print_cast_complement-program_reads_back
	"o2[t]:bv[8] = ((bv[8]) i2[t]:bv[2])'. valid G ((%1) <-> (o2[t]:bv[8] = ((bv[8]) i2[t]:bv[2])'))"
	"%2: T")
# after a name, a parenthesis read as a call whatever complements follow
add_repl_test(print_cast_complement-twice_in_a_product
	"x:bv[4] & ((bv[4]) i[0]:bv[2])'' = 0"
	"%1: x&[(][(]bv\\[4\\][)] i\\[0\\]:bv\\[2\\][)]'' = 0")
# control: after a complement a parenthesis needs no sign
add_repl_test(print_cast_complement-complement_and_parenthesis_keep_the_spelling
	"a' & (x|y)'' = 0" "%1: a'[(]x[|]y[)]'' = 0")
