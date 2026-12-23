#
# An atom whose parts print no type (free variables, 0, 1) prints the type of
# its first free variable when that is not tau: without it the text reads
# back over tau, where two distinct elements need not be ordered.
#

include(add_repl_test)

# printed without a type, `x != y && y !< x && x !< y` is satisfiable over
# tau, where the bv[17] formula is not
add_repl_test(print_atom_types-order_of_two_variables
	"n x:bv[17] != y:bv[17] && x !< y && y !< x"
	"%1: x:bv\\[17\\] != y && y:bv\\[17\\] !< x && x:bv\\[17\\] !< y(\r|\n|$)"
	REQUIRES bv)
# the printed text, read alone in a fresh tau, answers as the formula
add_raw_repl_test(print_atom_types-order_reads_back
	"c=$(${TAU_RUN} -e 'n x:bv[17] != y:bv[17] && x !< y && y !< x' 2>&1 | grep '^%1: ' | sed 's/^%1: //'); echo \"text=$c\"; ${TAU_RUN} -e \"sat $c\" 2>&1 | grep '^%'"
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
	"%1: [(]bv\\[18\\][)] x:bv\\[17\\] != y(\r|\n|$)" REQUIRES bv)
add_repl_test(print_atom_types-tau_needs_none
	"n x != y && y !< x && x !< y" "%1: [^:\r\n]+(\r|\n|$)")
# a free variable named like the variable a fex or fall binds is free: the
# binder's type does not reach it (functional_binder_types), so its atom
# prints its own type. Printed `x != 0 && x != 1 && fex x:sbf x != 0`, the
# text read back over tau, where it is satisfiable.
add_repl_test(print_atom_types-free_variable_named_like_fex_binder
	"x:bv[1] != 0 && x != 1 && (fex x:sbf x) != 0"
	"%1: x:bv\\[1\\] != 0 && x:bv\\[1\\] != 1 && fex x:sbf x != 0(\r|\n|$)"
	FAIL_REGEX "Error|%1: x != " REQUIRES bv)
add_raw_repl_test(print_atom_types-free_variable_named_like_fex_binder_reads_back
	"c=$(${TAU_RUN} -e 'x:bv[1] != 0 && x != 1 && (fex x:sbf x) != 0' 2>&1 | grep '^%1: ' | sed 's/^%1: //'); echo \"text=$c\"; ${TAU_RUN} -e \"sat $c\" 2>&1 | grep '^%'"
	"text=x:bv\\[1\\][^~]*%1: F(\r|\n|$)"
	FAIL_REGEX "%1: T|Error|Assertion|terminate called" TIMEOUT 120
	REQUIRES bv)
add_repl_test(print_atom_types-free_variable_named_like_fall_binder
	"x:bv[1] != 0 && x != 1 && (fall x:sbf x) = 0"
	"%1: x:bv\\[1\\] != 0 && x:bv\\[1\\] != 1 && fall x:sbf x = 0(\r|\n|$)"
	FAIL_REGEX "Error|%1: x != " REQUIRES bv)
# control: inside the fex its x is bound, typed by the binder, and prints no
# second type
add_repl_test(print_atom_types-fex_bound_variable_typed_once
	"(fex x:sbf x) != 0" "%1: fex x:sbf x != 0(\r|\n|$)"
	FAIL_REGEX "Error|x:sbf x:sbf")

# neg and abs of a signed or floating-point value print as calls, and no
# definition gives their operand its type: it types the atom as any other
# variable of it, or the text reads back over tau, which has no arithmetic.
add_repl_test(print_atom_types-operand_of_neg
	"nnf neg(x:int[3]) != 0"
	"%1: neg\\(x:int\\[3\\]\\) != 0[\r\n]" REQUIRES bv)
add_repl_test(print_atom_types-operand_of_neg_on_both_sides
	"nnf neg(x:int[3]) = neg(y)"
	"%1: neg\\(x:int\\[3\\]\\) = neg\\(y\\)[\r\n]" REQUIRES bv)
add_repl_test(print_atom_types-operand_of_abs_of_a_float
	"nnf abs(x:float[3,3]) = x"
	"%1: abs\\(x:float\\[3,3\\]\\) = x[\r\n]" REQUIRES bv)
add_repl_test(print_atom_types-operand_of_neg_typed_before
	"n x:int[4] = neg(y)"
	"%1: (x:int\\[4\\] = neg\\(y\\)|y:int\\[4\\] = neg\\(x\\)|neg\\((x|y):int\\[4\\]\\) = (x|y))[\r\n]" REQUIRES bv)
# control: the definition of p types its arguments, the call does not
add_repl_test(print_atom_types-argument_of_a_call
	"nnf p(x:bv[3])"
	"%1: p\\(x\\)[\r\n]" REQUIRES bv)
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
