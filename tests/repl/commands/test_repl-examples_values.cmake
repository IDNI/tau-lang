# Questions without time, over the values of the types.

include(add_repl_test)

# 3 * 5.
add_repl_test(examples_values-factors_of_15
	"sat ex x:bv[8] ex y:bv[8] (x * y = {15}:bv[8] && x > {1}:bv[8] && y > {1}:bv[8])"
	": T"
	REQUIRES bv)

# x = 0.
add_repl_test(examples_values-cast_of_0
	"overflow off. sat ex x:bv[8] (x:bv[8] + (bv[8]) 0 = {0}:bv[9])"
	": T"
	REQUIRES bv)

# x = y = 1.
add_repl_test(examples_values-product_of_two_unknown_widths
	"overflow off. sat ex x ex y (x * y = {1}:bv[2])"
	": T"
	REQUIRES bv)

# 1 + 1 = 2 over four bits.
add_repl_test(examples_values-twenty_casts
	"overflow off. sat ex x (((bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) x + {1}:bv[3] = {2}:bv[4]) && x = {1}:bv[3])"
	": T"
	REQUIRES bv)

# Between two points there is a third.
add_repl_test(examples_values-dense_order
	"valid all x:qlt all y:qlt ex z:qlt (x < y -> x < z && z < y)"
	": T"
	REQUIRES qlt)

# x = y.
add_repl_test(examples_values-no_point_between_a_point_and_itself
	"valid all x:qlt all y:qlt ex z:qlt (x < z && z < y)"
	": F"
	REQUIRES qlt)

# f(1) = 0.
add_repl_test(examples_values-predicate_over_a_function
	"f(x:sbf) := x'. p(x:sbf) := x = 0. valid p(f(1))"
	": T")

# f(x) = x + 1.
add_repl_test(examples_values-function_of_an_index_free_call
	"q[n](x):bv[2] := x + {1}. f[n](x):bv[2] := q(x). valid all x:bv[2] f(x) = x + {1}"
	": T"
	REQUIRES bv)

# x + 1 is not x.
add_repl_test(examples_values-function_of_an_index_free_call_has_no_fixed_point
	"q[n](x):bv[2] := x + {1}. f[n](x):bv[2] := q(x). sat ex x:bv[2] f(x) = x"
	": F"
	REQUIRES bv)

# The rule of quotient and remainder.
add_repl_test(examples_values-division_identity
	"valid all x:bv[8] all y:bv[8] (y != 0 -> x = (x / y) * y + x % y)"
	": T"
	REQUIRES bv)

# x = 3.
add_repl_test(examples_values-cast_to_a_named_type
	"type A = bv[8]. sat ex x:bv[4] (((A) x:bv[4]) = {3}:bv[8])"
	": T"
	REQUIRES bv)

# Four bits do not reach 16.
add_repl_test(examples_values-cast_to_a_named_type_out_of_reach
	"type A = bv[8]. sat ex x:bv[4] (((A) x:bv[4]) = {16}:bv[8])"
	": F"
	REQUIRES bv)

# y = 1.
add_repl_test(examples_values-cast_of_an_unannotated_variable
	"overflow off. sat ex x ex y:bv[8] ((bv[8]) x = y:bv[8] && x = {1}:bv[4])"
	": T"
	REQUIRES bv)

# z = 1 is not 0.
add_repl_test(examples_values-a_nonzero_value_exists
	"rd_f(x) := x = 0. valid all z:tau rd_f(z)"
	": F")

# z = 0.
add_repl_test(examples_values-a_zero_value_exists
	"rd_f(x) := x = 0. sat ex z:tau rd_f(z)"
	": T")

# It is a bijection.
add_repl_test(examples_values-gray_code
	"valid all y:bv[8] ex x:bv[8] ((x ^ (x >> {1}:bv[8])) = y)"
	": T"
	REQUIRES bv)

# It is not 0.
add_repl_test(examples_values-long_literal
	"sat {#xffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff}:bv[416] != 0"
	": T"
	REQUIRES bv)

# x = 0.
add_repl_test(examples_values-zero_cast_to_eight_bits
	"sat ex x:bv[4] ((bv[8]) 0 = (bv[8]) x:bv[4])"
	": T"
	REQUIRES bv)

# Eight bits do not reach 256.
add_repl_test(examples_values-sum_before_a_cast
	"sat ex x:bv[8] ((bv[17]) (x + {1}) = {256}:bv[17])"
	": F"
	REQUIRES bv)

# Half open at 1.
add_repl_test(examples_values-intervals_that_do_not_meet
	"valid {[0,1)}:qint & {[1,2)}:qint = {bot}:qint"
	": T"
	REQUIRES qint)

# Every value but 0 has a smaller one that is not 0.
add_repl_test(examples_values-no_atoms_sbf
	"sat all x:sbf (x != 0 -> ex y:sbf (y != 0 && y < x))"
	": T")

# Every value but 0 has a smaller one that is not 0.
add_repl_test(examples_values-no_atoms_qint
	"valid all x:qint (x != 0 -> ex y:qint (y != 0 && y < x))"
	": T"
	REQUIRES qint)

# {1} has no smaller value but 0.
add_repl_test(examples_values-atoms_of_two_bits
	"valid all x:bv[2] (x != 0 -> ex y:bv[2] (y != 0 && (y & x) = y && y != x))"
	": F"
	REQUIRES bv)

# The union of x + y over all x is all ones.
add_repl_test(examples_values-union_of_all_sums
	"sat all y:bv[4] (fex x:bv[4] (x + y)) = 0"
	": F"
	REQUIRES bv)

# The union of x + b over all x is all ones.
add_repl_test(examples_values-union_of_all_sums_is_never_0
	"valid ex b:bv[4] (fex x:bv[4] (x + b)) = 0"
	": F"
	REQUIRES bv)

# It changes nothing.
add_repl_test(examples_values-variable_that_is_not_read
	"sat ex f:sbf ex z:sbf f(0) = {x1}:sbf"
	": T")

# w = x.
add_repl_test(examples_values-order_with_a_choice
	"valid all x:qlt all z:qlt ex w:qlt (w = x || (w != 0 && z = {3}:qlt))"
	": T"
	REQUIRES qlt)

# y = <:w>.
add_repl_test(examples_values-order_with_a_constant
	"valid ex y:qlt all z:qlt (z <= y || y = z || y = <:w>:qlt)"
	": T"
	REQUIRES qlt)

# 9 is 1 over three bits.
add_repl_test(examples_values-stored_sum_is_cut
	"sat o1[0]:bv[3] = {7}:bv[3] + {2}:bv[3]"
	": T"
	FLAGS --bv-widening true
	REQUIRES bv)

# Both sides are 508 over nine bits.
add_repl_test(examples_values-complement_in_exact_arithmetic
	"n {3}:bv[8]' = {255}:bv[8] + {253}:bv[8]"
	": T"
	FLAGS --bv-widening true
	REQUIRES bv)

# g(y) = y & 1.
add_repl_test(examples_values-argument_named_as_the_binder
	"g(z:sbf):sbf := fex y:sbf (y & z). valid all y:sbf g(y) = y"
	": T")

# f(x) = x, which is not 1 for x = 0.
add_repl_test(examples_values-definition_with_a_binder_of_the_name
	"f(z:sbf):sbf := fex x:sbf (x & z). valid all x:sbf f(x) = 1"
	": F")

# 0 is not nonzero, 1 is.
add_repl_test(examples_values-predicate_of_0_and_1
	"p(x:sbf) := x != 0. sat p(0:sbf). sat p(1:sbf)"
	": F.*: T")

# b() = c() = 0.
add_repl_test(examples_values-definition_that_is_a_call
	"b():sbf := c(). c():sbf := 0. sat b() = 0"
	": T")

# <:c> = 1.
add_repl_test(examples_values-constant_in_a_definition
	"p(x:sbf) := x = <:c>:sbf. sat p(1:sbf) && <:c>:sbf = <:c>:sbf"
	": T")

# p(1) asks <:c> = 1.
add_repl_test(examples_values-constant_in_a_definition_against_0
	"p(x:sbf) := x = <:c>:sbf. sat p(1:sbf) && <:c>:sbf = 0"
	": F")

# One value in two spellings.
add_repl_test(examples_values-order_of_the_factors
	"valid {(m | a) b c d e f g h i j k l}:sbf = {(a | m) l k j i h g f e d c b}:sbf"
	": T")

# x = y = (1, 0).
add_repl_test(examples_values-members_of_a_record
	"type Pair = {a: sbf, b: sbf}. sat ex x:Pair ex y:Pair (x = y && x.a = 1 && y.b = 0)"
	": T")

# f gives 1.
add_multiline_repl_test(examples_values-function_with_overflow_off
	": T"
	STDIN "overflow off\\nsat ex f:bf[1]<bv[2]> f(0) = {1}:bv[2]\\nq\\nq\\n"
	REQUIRES bv)

# f gives 1 everywhere.
add_repl_test(examples_values-function_of_ten_places
	"sat ex f:sbf[10] f(0,0,0,0,0,0,0,0,0,0) = 1"
	": T")

# f(0) = 1.
add_repl_test(examples_values-cast_of_an_application
	"sat ex f:bf[1]<bv[2]> (bv[4]) f(0) = {1}:bv[4]"
	": T"
	REQUIRES bv)

# f = 1 and o1[0] = 0.
add_repl_test(examples_values-function_beside_a_stream
	"sat (ex f:bf[1]<sbf> f(0) = 1) && o1[0]:sbf = 0"
	": T")

# A half space is not empty.
add_repl_test(examples_values-dimension_5000
	"sat {x[5000] < 0}:hsb != 0"
	": T"
	REQUIRES hsb)
