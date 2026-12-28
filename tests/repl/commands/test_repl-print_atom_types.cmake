#
# An atom whose parts print no type (free variables, 0, 1) prints the type of
# its first free variable when that is not tau: without it the text reads
# back over tau, where two distinct elements need not be ordered.
#

include(add_repl_test)

# A term typed alone is kept as the builtin it names, not as a call of a
# function min that nothing defines: it has a type, and a value.
add_repl_test(print_atom_types-min_typed_alone
	"min(x:bv[3], y)"
	"%1: min\\(x:bv\\[3\\], y\\)[\r\n]" REQUIRES bv)
add_repl_test(print_atom_types-min_typed_alone_has_a_value
	"min({1}:bv[3], {2}:bv[3]). n %1"
	"%[0-9]+: \\{ 1 \\}:bv\\[3\\][\r\n]" REQUIRES bv)
# A test of floating-point values that is the whole argument of a command.
add_repl_test(print_atom_types-float_test_alone
	"nnf signbit(x:float[3,3])"
	"%1: signbit\\(x:float\\[3,3\\]\\)[\r\n]" REQUIRES bv)

# printed without a type, `x != y && y !< x && x !< y` is satisfiable over
# tau, where the bv[17] formula is not
add_repl_test(print_atom_types-order_of_two_variables
	"n x:bv[17] != y:bv[17] && x !< y && y !< x"
	"%1: y:bv\\[17\\] !< x && y:bv\\[17\\] != x && x:bv\\[17\\] !< y(\r|\n|$)"
	REQUIRES bv)
# the printed text, read alone in a fresh tau, answers as the formula
add_raw_repl_test(print_atom_types-order_reads_back
	"c=$(${TAU_RUN} -e 'n x:bv[17] != y:bv[17] && x !< y && y !< x' 2>&1 | grep '^%1: ' | sed 's/^%1: //'); echo \"text=$c\"; ${TAU_RUN} -e \"sat ex x, y ($c)\" 2>&1 | grep '^%'"
	"text=[^\n]*:bv\\[17\\][^~]*%1: F(\r|\n|$)"
	FAIL_REGEX "%1: T|Error|Assertion|terminate called" TIMEOUT 120
	REQUIRES bv)
# one free variable and the constants 0 and 1
add_repl_test(print_atom_types-variable_beside_0_and_1
	"x:bv[1] != 1 && x:bv[1] != 0"
	"%1: x:bv\\[1\\] != 1 && x:bv\\[1\\] != 0(\r|\n|$)" REQUIRES bv)
# a bound variable is typed by its binder or its body: the free variable
# beside it needs none
add_repl_test(print_atom_types-bound_variable_types_the_atom
	"ex z:bv[17] (z != x && z !< x)"
	"%1: ex b1:bv\\[17\\] b1 != x && b1 !< x(\r|\n|$)" REQUIRES bv)
# controls: a constant, a stream or a cast in the atom carries the type, and
# tau needs none
add_repl_test(print_atom_types-constant_types_the_atom
	"n x:bv[8] = {1}:bv[8]"
	"%1: (x = \\{ 1 \\}:bv\\[8\\]|\\{ 1 \\}:bv\\[8\\] = x)(\r|\n|$)"
	REQUIRES bv)
add_repl_test(print_atom_types-stream_types_the_atom
	"n x:bv[8] != i1[0]:bv[8]"
	"%1: (always )?(x != i1\\[0\\]:bv\\[8\\]|i1\\[0\\]:bv\\[8\\] != x)(\r|\n|$)"
	REQUIRES bv)
add_repl_test(print_atom_types-cast_types_the_atom
	"n ((bv[18]) x:bv[17]) != y"
	"%1: y != [(]bv\\[18\\][)] x:bv\\[17\\](\r|\n|$)" REQUIRES bv)
add_repl_test(print_atom_types-tau_needs_none
	"n x != y && y !< x && x !< y" "%1: [^:\r\n]+(\r|\n|$)")
# a free variable named like the variable a fex or fall binds is free: the
# binder's type does not reach it (functional_binder_types), so its atom
# prints its own type. Printed `x != 0 && x != 1 && fex b1:sbf b1 != 0`, the
# text would read back over tau, where it is satisfiable.
add_repl_test(print_atom_types-free_variable_named_like_fex_binder
	"x:bv[1] != 0 && x != 1 && (fex x:sbf x) != 0"
	"%1: x:bv\\[1\\] != 0 && x:bv\\[1\\] != 1 && fex b1:sbf b1 != 0(\r|\n|$)"
	FAIL_REGEX "Error|%1: x != " REQUIRES bv)
add_raw_repl_test(print_atom_types-free_variable_named_like_fex_binder_reads_back
	"c=$(${TAU_RUN} -e 'x:bv[1] != 0 && x != 1 && (fex x:sbf x) != 0' 2>&1 | grep '^%1: ' | sed 's/^%1: //'); echo \"text=$c\"; ${TAU_RUN} -e \"sat ex x ($c)\" 2>&1 | grep '^%'"
	"text=x:bv\\[1\\][^~]*%1: F(\r|\n|$)"
	FAIL_REGEX "%1: T|Error|Assertion|terminate called" TIMEOUT 120
	REQUIRES bv)
add_repl_test(print_atom_types-free_variable_named_like_fall_binder
	"x:bv[1] != 0 && x != 1 && (fall x:sbf x) = 0"
	"%1: x:bv\\[1\\] != 0 && x:bv\\[1\\] != 1 && fall b1:sbf b1 = 0(\r|\n|$)"
	FAIL_REGEX "Error|%1: x != " REQUIRES bv)
# control: inside the fex its x is bound, typed by the binder, and prints no
# second type
add_repl_test(print_atom_types-fex_bound_variable_typed_once
	"(fex x:sbf x) != 0" "%1: fex b1:sbf b1 != 0(\r|\n|$)"
	FAIL_REGEX "Error|b1:sbf b1:sbf")
# a term that is one variable is a text of its own as well: `x` alone is tau
add_repl_test(print_atom_types-variable_alone
	"n x:sbf | x. nnf y:bv[3] & y. o1[t]:qint | 0. n z | z"
	"%1: x:sbf[\r\n].*%2: y:bv\\[3\\][\r\n].*%3: o1\\[t\\]:qint[^\r\n]*[\r\n].*%4: z[\r\n]"
	REQUIRES bv)
# A call that no definition applies to: only its text gives the types back.
# `p(x, y)` and `h(x) = 0` were printed, which are calls over tau. An argument
# of a predicate has a type of its own; those of a function have the type of the
# atom, so one of them is enough.
add_repl_test(print_atom_types-arguments_of_a_predicate
	"n p(x:int[4], y:bv[4]). n p(x:bv[4] + y). n p(z, y:sbf)"
	"%1: p[(]x:int[[]4[]], y:bv[[]4[]][)][\r\n].*%2: p[(]x:bv[[]4[]][+]y[)][\r\n].*%3: p[(]z, y:sbf[)][\r\n]"
	FAIL_REGEX "Error|Assertion|terminate called" REQUIRES bv)
add_repl_test(print_atom_types-constant_argument_of_a_predicate
	"n p(1:bv[2]). n p(0:sbf, x)"
	"%1: p[(]1:bv[[]2[]][)][\r\n].*%2: p[(]0:sbf, x[)][\r\n]"
	FAIL_REGEX "Error|Assertion|terminate called" REQUIRES bv)
add_repl_test(print_atom_types-arguments_of_a_function
	"n h(x:bv[4]) = 0. n h(x:bv[4], y) != y. h(x:bv[4])"
	"%1: h[(]x:bv[[]4[]][)] = 0[\r\n].*%2: h[(]x:bv[[]4[]], y[)] != y[\r\n].*%3: h[(]x:bv[[]4[]][)][\r\n]"
	FAIL_REGEX "Error|Assertion|terminate called" REQUIRES bv)
# what a binder or the head of a definition types prints no second type, and a
# call over tau prints none
add_repl_test(print_atom_types-bound_argument_typed_once
	"n ex y:bv[4] p(y, x:bv[4])"
	"no definition applies to it [(]value=p[(]b1, x[)][)]"
	FAIL_REGEX "Error|b1:bv.4. [^p]*b1:bv|%1:" REQUIRES bv)
add_repl_test(print_atom_types-bound_argument_typed_once_in_a_definition
	"s(x:bv[4]) := ex y:bv[4] p(y, x)"
	"s[(]x:bv[[]4[]][)] := [(]?ex b1:bv[[]4[]] p[(]b1, x[)]"
	FAIL_REGEX "Error|b1:bv.4. [^p]*b1:bv" REQUIRES bv)
add_repl_test(print_atom_types-control-call_in_a_definition
	"r(a:bv[2]) := q(a) && a = {1}. n q(x) && h(y) = 0"
	"r[(]a:bv[[]2[]][)] := [(]?q[(]a[)] && a = [^\r\n]*[\r\n].*%1: q[(]x[)] && h[(]y[)] = 0[\r\n]"
	FAIL_REGEX "Error|:tau" REQUIRES bv)
# the name of a solution has its type at the value
add_repl_test(print_atom_types-solution_name
	"solve x:sbf = {a}:sbf" "x := \\{ a \\}:sbf" FAIL_REGEX "x:sbf :=|Error")
