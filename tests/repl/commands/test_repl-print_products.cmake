#
# A conjunction printed without `&` reads back as the same two conjuncts:
# a name next to a stream, a call, `0` or `1` is separated by a space, a
# cast by `&`.
#

include(add_repl_test)

add_repl_test(print_products-name_and_0 "a & 0 = 0" "%1: a 0 = 0")
add_repl_test(print_products-name_and_1 "x & 1" "%1: x 1")
add_repl_test(print_products-name_and_stream "i & o1[0]:tau" "%1: i o1\\[0\\]:tau")
add_repl_test(print_products-name_and_stream_under_always
	"G (x & i[t]:sbf = 0)" "%1: always x i\\[t\\]:sbf = 0")
add_repl_test(print_products-complement_and_0 "x' & 0 = 0" "%1: x' 0 = 0")
add_repl_test(print_products-name_and_complemented_0 "x & 0' = 0" "%1: x 0' = 0")
add_repl_test(print_products-name_and_complemented_call
	"xmin(a:bv[2],b:bv[2]):bv[2] := 0:bv[2]. x:bv[2] & min(o2[t]:bv[2],o3[t]:bv[2])'"
	"%1: x min[(]o2\\[t\\]:bv\\[2\\], o3\\[t\\]:bv\\[2\\][)]'")
add_repl_test(print_products-name_and_cast "a & ((bv[2]) x:bv[4])"
	"%1: a&[(]bv\\[2\\][)] x")
# (the cast operand keeps its type once its printing is fixed)
add_repl_test(print_products-cast_and_name "((bv[8]) y:bv[4]) x = 0"
	"%1: [(]bv\\[8\\][)] y(:bv\\[4\\])?&x = 0[\r\n]")
# the history reference reads the printed text back
add_repl_test(print_products-history_reads_the_product
	"a & 0 = 0. valid all a ((%1) <-> ((a & 0) = 0))" "%2: T")
add_repl_test(print_products-history_reads_the_stream
	"G (o & i[t]:sbf = 0). n (%1) <-> (G (o & i[t]:sbf = 0))" "%2: T")
# a name and a parenthesis meet through any complements: a call of z
add_repl_test(print_products-name_and_twice_complemented_parenthesis
	"z(a):tau := 0. z & (x|y)'' = 0" "%1: z&[(]x[|]y[)]'' = 0")
# controls: spellings that already read back
add_repl_test(print_products-complement_and_complemented_0 "x' & 0' = 0"
	"%1: x'0' = 0")
add_repl_test(print_products-complement_and_twice_complemented_parenthesis
	"a' & (x|y)'' = 0" "%1: a'[(]x[|]y[)]'' = 0")
# a space after the letters e x or a l l reads as a quantifier: the stream
# would be bound
add_repl_test(print_products-binder_word_and_stream
	"e & x & i[0]:tau & y = 0" "%1: ex&i\\[0\\]:tau y = 0[\r\n]")
add_repl_test(print_products-binder_word_and_stream_reads_back
	"e & x & i[0]:tau & y = 0. valid all e, x, y ((%1) <-> (e & x & i[0]:tau & y = 0))"
	"%2: T[\r\n]")
add_repl_test(print_products-all_and_stream
	"a & l & l & i[0]:tau = 0" "%1: all&i\\[0\\]:tau = 0[\r\n]")
# a member of a tuple ends in a word, so the name after it is kept apart:
# `x.ax.b` is the member b of the member ax of x
add_repl_test(print_products-two_members
	"n x.a:tau & x.b = 1" "%1: x[.]a x[.]b = 1[\r\n]")
add_repl_test(print_products-member_and_name
	"n x.a:tau & y = 1" "%1: (x[.]a y|yx[.]a) = 1[\r\n]")
add_repl_test(print_products-member_and_parenthesis
	"n x.a:tau & (y | z) = 1"
	"%1: (x[.]a&[(](y[|]z|z[|]y)[)]|[(](y[|]z|z[|]y)[)]x[.]a) = 1[\r\n]")
add_repl_test(print_products-complemented_member_and_member
	"n x.a:tau' & x.b = 1" "%1: x[.]a'x[.]b = 1[\r\n]")
