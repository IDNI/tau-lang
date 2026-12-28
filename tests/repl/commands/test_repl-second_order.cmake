#
# ex and all over Boolean functions: the types bf, bf[n->1], bf<B>, sbf[n], the
# application f(x, y) of a function, and solve for a function
#

include(add_repl_test)

add_repl_test(second_order-function_type_order
	"sat ex f:bf[2]<sbf> f(0,1) = 1"
	"write a function type as bf<B>\\[n->1\\]" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]|Syntax Error")
add_repl_test(second_order-function_type_short
	"sat ex f:bf[2] f(0,1):sbf = 1"
	"bf<sbf>\\[2->1\\] or bf\\[2->1\\]" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]|Syntax Error")
add_repl_test(second_order-function_type_nested_once
	"sat ex f:bf[1]<bf[1]<sbf>> f = 0"
	"write a function type as" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]|Syntax Error|write a function type as.*write a function type as")
add_repl_test(second_order-function_alias_number
	"type A = bf[2]"
	"write a function type as" NO_TRACE FAIL_REGEX "Syntax Error")
add_repl_test(second_order-function_two_results
	"sat ex f:bf<sbf>[2->2] f(0,1) = 1" ": T" NO_TRACE)
add_repl_test(second_order-function_no_result
	"sat ex f:bf[1->0] f(0):sbf = 1"
	"the number k of values is at least 1" NO_TRACE FAIL_REGEX "%[0-9]+: [TF]|Syntax Error")
add_repl_test(second_order-function_nested_results
	"sat ex f:bf<bf<sbf>[1->2]>[1->1] f = 0"
	"elements of a Boolean algebra, not tuples" NO_TRACE FAIL_REGEX "%[0-9]+: [TF]|Syntax Error")

# a Boolean function is fixed by its values at 0 and 1, so f(a) = 0 beside
# f(1) = 1 says that a is 0
add_repl_test(second_order-values_agree
	"valid all a ((ex f (f(a:sbf) = 0 && f(1) = 1)) <-> a:sbf = 0)" ": T" NO_TRACE)
add_repl_test(second_order-first_order_left
	"n ex f (f(a:sbf) = 0 && f(1) = 1)" "a(:sbf)? = 0" NO_TRACE)
# one subformula in two scopes has a witness in each: f(x) = x is not 0 at a and
# not at a', and only 0 lies below both
add_repl_test(second_order-two_scopes
	"sat ex f:bf<sbf>[1->1] (f(0) = 0 && (ex z:sbf (z & {a}:sbf' = 0 && ex y:sbf (y & z' = 0 && ex x:sbf (x & y' = 0 && f(x) != 0)))) && (ex z:sbf (z & {a}:sbf = 0 && ex y:sbf (y & z' = 0 && ex x:sbf (x & y' = 0 && f(x) != 0)))))"
	": T" NO_TRACE)
add_repl_test(second_order-two_scopes_valid
	"valid all f:bf<sbf>[1->1] !(f(0) = 0 && (ex z:sbf (z & {a}:sbf' = 0 && ex y:sbf (y & z' = 0 && ex x:sbf (x & y' = 0 && f(x) != 0)))) && (ex z:sbf (z & {a}:sbf = 0 && ex y:sbf (y & z' = 0 && ex x:sbf (x & y' = 0 && f(x) != 0)))))"
	": F" NO_TRACE)
add_repl_test(second_order-two_scopes_other_names
	"sat ex f:bf<sbf>[1->1] (f(0) = 0 && (ex z:sbf (z & {a}:sbf' = 0 && ex y:sbf (y & z' = 0 && ex x:sbf (x & y' = 0 && f(x) != 0)))) && (ex u:sbf (u & {a}:sbf = 0 && ex v:sbf (v & u' = 0 && ex w:sbf (w & v' = 0 && f(w) != 0)))))"
	": T" NO_TRACE)
add_repl_test(second_order-two_scopes_bv
	"sat ex f:bf<bv[2]>[1->1] (f(0) = 0 && (ex z:bv[2] (z & {#b10}:bv[2] = 0 && ex y:bv[2] (y & z' = 0 && ex x:bv[2] (x & y' = 0 && f(x) != 0)))) && (ex z:bv[2] (z & {#b01}:bv[2] = 0 && ex y:bv[2] (y & z' = 0 && ex x:bv[2] (x & y' = 0 && f(x) != 0)))))"
	": T" NO_TRACE)
# it is no table of arbitrary entries: over bv[2] the second bit of f(1) and
# f(0) is asked at the same point and has two values
add_repl_test(second_order-no_lookup
	"sat ex f:bf<bv[2]>[1->1] (f({1}:bv[2]) = {2}:bv[2] && f(0) = 0)" ": F"
	NO_TRACE)
add_repl_test(second_order-no_lookup_control
	"sat ex f:bf<bv[2]>[1->1] (f({1}:bv[2]) = {2}:bv[2] && f(0) = {2}:bv[2])"
	": T" NO_TRACE)

# the order of functions, over all arguments and between the functions
add_repl_test(second_order-above_at_every_point
	"valid all f:bf<sbf>[2->1] ex g all x, y f(x,y) <= g(x,y)" ": T" NO_TRACE)
add_repl_test(second_order-above
	"valid all f:bf<sbf>[2->1] ex g f <= g" ": T" NO_TRACE)
add_repl_test(second_order-strictly_above
	"valid all f:bf<sbf>[1->1] ex g f < g" ": F" NO_TRACE)

# over bitvectors `<=` compares numbers, at every argument: 1 <= 2, although
# 1 & 2' is not 0; the order of the algebra is written f & g' = 0
add_repl_test(second_order-numbers_ordered
	"sat ex f:bf<bv[2]>[1->1] ex g:bf<bv[2]>[1->1] (f = {1}:bv[2] && g = {2}:bv[2] && f <= g)"
	": T" NO_TRACE)
add_repl_test(second_order-numbers_not_in_the_algebra
	"sat ex f:bf<bv[2]>[1->1] ex g:bf<bv[2]>[1->1] (f = {1}:bv[2] && g = {2}:bv[2] && f & g' = 0)"
	": F" NO_TRACE)
add_repl_test(second_order-numbers_strictly
	"sat ex f:bf<bv[2]>[1->1] ex g:bf<bv[2]>[1->1] (f = {1}:bv[2] && g = {2}:bv[2] && f < g && !(g <= f))"
	": T" NO_TRACE)
add_repl_test(second_order-numbers_at_every_argument
	"valid all f:bf<bv[2]>[1->1] all g:bf<bv[2]>[1->1] (f <= g <-> (all x f(x) <= g(x)))"
	": T" NO_TRACE)
# the arguments 0 and 1 are not enough: with f(0) = g(0) = 0 and the values 1
# and 2 at the argument 1 = 11, f is 1 and g is 0 at the argument 01. In the
# algebra they are enough
add_repl_test(second_order-numbers_at_0_and_1
	"valid all f:bf<bv[2]>[1->1] all g:bf<bv[2]>[1->1] ((f(0) <= g(0) && f(1) <= g(1)) -> f <= g)"
	": F" NO_TRACE)
add_repl_test(second_order-algebra_at_0_and_1
	"valid all f:bf<sbf>[1->1] all g:bf<sbf>[1->1] ((f(0) <= g(0) && f(1) <= g(1)) -> f <= g)"
	": T" NO_TRACE)
# numbers are ordered totally, functions of them are not
add_repl_test(second_order-numbers_not_total
	"valid all f:bf<bv[2]>[1->1] all g:bf<bv[2]>[1->1] (f <= g || g <= f)"
	": F" NO_TRACE)
# `<` is meant at every argument as well: for f(x) = 0 and g(x) = x, f <= g holds
# and f < g fails at x = 0. Above, 1 < 2 holds in the other reading too
add_repl_test(second_order-numbers_below_somewhere_equal
	"sat ex f:bf<bv[2]>[1->1] ex g:bf<bv[2]>[1->1] (f = 0 && g(0) = 0 && g(1) = 1 && f <= g)"
	": T" NO_TRACE)
add_repl_test(second_order-numbers_not_less_somewhere_equal
	"sat ex f:bf<bv[2]>[1->1] ex g:bf<bv[2]>[1->1] (f = 0 && g(0) = 0 && g(1) = 1 && f < g)"
	": F" NO_TRACE)
add_repl_test(second_order-numbers_strict_everywhere
	"sat ex f:bf<bv[2]>[1->1] ex g:bf<bv[2]>[1->1] ((all x (f(x) = 0 && g(x) = x)) && f < g)"
	": F" NO_TRACE)
add_repl_test(second_order-less_is_not_below_and_different
	"valid all f:bf<bv[2]>[1->1] all g:bf<bv[2]>[1->1] (f <= g && f != g -> f < g)"
	": F" NO_TRACE)
add_repl_test(second_order-less_at_every_argument
	"valid all f:bf<sbf>[1->1] all g:bf<sbf>[1->1] (f < g <-> (all x f(x) < g(x)))"
	": T" NO_TRACE)
add_repl_test(second_order-not_less_at_one_argument
	"valid all f:bf<bv[2]>[1->1] all g:bf<bv[2]>[1->1] (!(f < g) <-> (ex x f(x) >= g(x)))"
	": T" NO_TRACE)
# a comparison that holds no function, beside one that does
add_repl_test(second_order-numbers_monotone
	"sat ex f:bf<bv[2]>[1->1] ((all x, y (x <= y -> f(x) <= f(y))) && f(0) = 0 && f(1) = 1)"
	": T" NO_TRACE)
add_repl_test(second_order-numbers_antitone
	"sat ex f:bf<bv[2]>[1->1] ((all x, y (x <= y -> f(y) <= f(x))) && f(0) = 0 && f(1) = 1)"
	": F" NO_TRACE)
# arithmetic in the comparison: read by its coefficients
add_repl_test(second_order-numbers_arithmetic
	"sat ex f:bf<bv[2]>[1->1] (f(0) + {1}:bv[2] <= f(0))" ": T" NO_TRACE)

# one function under a universal quantifier
add_repl_test(second_order-complement
	"sat ex f all x f(x):sbf = x'" ": T" NO_TRACE)
add_repl_test(second_order-type_on_a_call
	"valid all f ex x f(x):sbf >= f(0)" ": T" NO_TRACE)
add_repl_test(second_order-no_fixed_point
	"sat ex f:bf<sbf>[1->1] all x f(x) != x" ": T" NO_TRACE)
add_repl_test(second_order-fixed_point_not_always
	"valid all f:bf<sbf>[1->1] ex x f(x) = x" ": F" NO_TRACE)
add_repl_test(second_order-least_value
	"valid all f:bf<sbf>[1->1] f(0) & f(1) <= f(<:x>)" ": T" NO_TRACE)
add_repl_test(second_order-constant
	"valid all f:bf<sbf>[1->1] (f(0) = f(1) -> (all x f(x) = f(0)))" ": T"
	NO_TRACE)
# two applications whose arguments a universal quantifier can make equal
add_repl_test(second_order-injective
	"sat ex f:bf<sbf>[1->1] all x, y (f(x) = f(y) -> x = y)" ": T" NO_TRACE)
add_repl_test(second_order-injective_and_constant
	"sat ex f:bf<sbf>[1->1] (f(0) = f(1) && (all x, y (f(x) = f(y) -> x = y)))"
	": F" NO_TRACE)

# a disjunction under all: over one bit x != y leaves f(0,1) and f(1,0), which
# may differ; over two bits x and y can differ in one bit and agree in the
# other, where f(a,a) would be its own complement
add_repl_test(second_order-disjunction_one_bit
	"sat ex f:bf<bv[1]>[2->1] all x, y (f(x,y) = f(y,x)' || x = y)" ": T" NO_TRACE)
add_repl_test(second_order-disjunction_two_bits
	"sat ex f:bf<bv[2]>[2->1] all x, y (f(x,y) = f(y,x)' || x = y)" ": F" NO_TRACE)

# data at a point p strictly between 0 and 1: f(0) and f(p) meet where p is 0
add_repl_test(second_order-point_between
	"sat ex f:bf<sbf>[1->1] (f(0) = 0 && f({p}:sbf) = 1)" ": F" NO_TRACE)
add_repl_test(second_order-point_between_identity
	"sat ex f:bf<sbf>[1->1] (f(0) = 0 && f({p}:sbf) = {p}:sbf)" ": T" NO_TRACE)
# an existential point beside a universal one
add_repl_test(second_order-point_and_bound
	"sat ex f:bf<sbf>[1->1] ex x all z (f(x) = 1 && f(z) <= z)" ": T" NO_TRACE)
add_repl_test(second_order-point_and_two_bounds
	"sat ex f:bf<sbf>[1->1] ex x all z (f(x) = 1 && f(z) <= z && f(z) <= z')"
	": F" NO_TRACE)
# 0 at 0 and 1 at every other element: only where 0 and 1 are all there is
add_repl_test(second_order-step_atomless
	"sat ex f:bf<sbf>[1->1] (f(0) = 0 && (all x (x != 0 -> f(x) = 1)))" ": F"
	NO_TRACE)
add_repl_test(second_order-step_one_bit
	"sat ex f:bf<bv[1]>[1->1] (f(0) = 0 && (all x (x != 0 -> f(x) = 1)))" ": T"
	NO_TRACE)
# a value that is never 0 and never 1 needs an element between them
add_repl_test(second_order-between_atomless
	"sat ex f:bf<sbf>[1->1] all x (f(x) != 0 && f(x) != 1)" ": T" NO_TRACE)
add_repl_test(second_order-between_one_bit
	"sat ex f:bf<bv[1]>[1->1] all x (f(x) != 0 && f(x) != 1)" ": F" NO_TRACE)
# the order of the function quantifiers
add_repl_test(second_order-equal_function
	"sat all g:bf<sbf>[1->1] ex h all x g(x) = h(x)" ": T" NO_TRACE)
add_repl_test(second_order-equal_function_first
	"sat ex h:bf<sbf>[1->1] all g:bf<sbf>[1->1] all x g(x) = h(x)" ": F" NO_TRACE)
add_repl_test(second_order-chain_of_functions
	"sat ex a:bf<sbf>[1->1] all b:bf<sbf>[2->1] ex c:bf<sbf>[2->1] all p, s (a(p) = p && c(p,s) = a(p) & b(p,s)')"
	": T" NO_TRACE)
add_repl_test(second_order-chain_of_functions_early
	"sat ex a:bf<sbf>[1->1] ex c:bf<sbf>[2->1] all b:bf<sbf>[2->1] all p, s (a(p) = p && c(p,s) = a(p) & b(p,s)')"
	": F" NO_TRACE)
# the function lies between p & r and r
add_repl_test(second_order-interval_of_functions
	"sat ex f:bf<sbf>[2->1] all a, b, r, p ((a & r & p & f(r,p)') = 0 && (b & r' & f(r,p)) = 0)"
	": T" NO_TRACE)

# f(1,0) is asked to be 0 and to be 1, through two orders of the arguments
add_repl_test(second_order-two_orders_of_arguments
	"sat ex f:bf<sbf>[2->1] all v, a ((v' & a & f(a,v)) | (v & a' & f(v,a)')) = 0"
	": F" NO_TRACE)
add_repl_test(second_order-two_orders_of_arguments_agree
	"sat ex f:bf<sbf>[2->1] all v, a ((v' & a & f(a,v)) | (v & a' & f(v,a))) = 0"
	": T" NO_TRACE)

# the coefficients of an sbf[n] are 0 or 1, those of a bf<sbf> any sbf
add_repl_test(second_order-sbf_coefficients
	"sat ex f:sbf[1] (f(0) != 0 && f(0) != 1)" ": F" NO_TRACE)
add_repl_test(second_order-bf_coefficients
	"sat ex f:bf<sbf>[1->1] (f(0) != 0 && f(0) != 1)" ": T" NO_TRACE)
# an sbf without a number of arguments has letters of its own: applied to k
# arguments, its letters x1 .. xk are replaced and the others stay
add_repl_test(second_order-sbf_applied
	"sat ex f:sbf (f(0) = 1 && f(1) = 0)" ": T" NO_TRACE)
add_repl_test(second_order-sbf_keeps_other_letters
	"sat ex f:sbf (f(0) | f(1)) = {x2}:sbf" ": T" NO_TRACE)
add_repl_test(second_order-sbf_loses_its_argument
	"sat ex f:sbf f(0) = {x1}:sbf" ": F" NO_TRACE)
add_repl_test(second_order-bf_may_hold_any_letter
	"sat ex f:bf<sbf>[1->1] f(0) = {x1}:sbf" ": T" NO_TRACE)
add_repl_test(second_order-sbf_with_n_holds_no_letter
	"sat ex f:sbf[1] (f(0) | f(1)) = {x2}:sbf" ": F" NO_TRACE)
add_repl_test(second_order-sbf_applied_and_element
	"valid all f:sbf (f = {x1 x2}:sbf -> (f(1) = {x2}:sbf && f(0) = 0))" ": T"
	NO_TRACE)
add_repl_test(second_order-sbf_below_an_element
	"sat all x:sbf ex f:sbf f(0) = x" ": F" NO_TRACE)
add_repl_test(second_order-sbf_two_arities
	"sat ex f:sbf (f(0) = 0 && f(0,1) = 0)"
	"f is applied to 1 and to 2 arguments|f is applied to 2 and to 1 arguments"
	NO_FAIL_REGEX NO_TRACE)
add_repl_test(second_order-sbf_free_variable
	"n ex f:sbf f(0) = a" "%1: a:sbf\\(0\\) = a\\(1\\)" NO_TRACE)
# f(0) is any value that does not read the first letter: 0, 1, and {x2} too
add_repl_test(second_order-sbf_free_variable_same
	"valid all a:sbf ((ex f:sbf f(0) = a) <-> a(0) = a(1))" "%1: T" NO_TRACE)
add_repl_test(second_order-sbf_free_variable_more_than_two_values
	"sat ex a:sbf (a(0) = a(1) && a != 0 && a != 1)" "%1: T" NO_TRACE)
# the letters x1, x2 of a written value are its arguments
add_repl_test(second_order-letters
	"valid all f:sbf[2] (f = {x1 x2'}:sbf -> (all x, y f(x,y) = x & y'))"
	": T" NO_TRACE)

# functions of functions
add_repl_test(second_order-nested
	"sat ex h:bf<bf<sbf>[1->1]>[1->1] all g:bf<sbf>[1->1] h(g) = g" ": T" NO_TRACE)
add_repl_test(second_order-nested_constant
	"sat ex h:bf<bf<sbf>[1->1]>[1->1] all g:bf<sbf>[1->1] h(g) != h(g)" ": F" NO_TRACE)

# a function chosen at each step
add_repl_test(second_order-each_step
	"sat always ex f:bf<sbf>[1->1] (f(o1[t]) = 1 && f(0) = 0)" ": T" NO_TRACE)

# a quantifier whose variable does not occur says nothing: f(0) never has the
# letter x1, wherever the quantifier stands
add_repl_test(second_order-letters_below_an_unused_ex
	"sat ex f:sbf ex z:sbf f(0) = {x1}:sbf" ": F" NO_TRACE)
add_repl_test(second_order-letters_below_an_unused_all
	"sat ex f:sbf all z:sbf f(0) = {x1}:sbf" ": F" NO_TRACE)
add_repl_test(second_order-letters_above_an_unused_ex
	"sat ex z:sbf ex f:sbf f(0) = {x1}:sbf" ": F" NO_TRACE)
add_repl_test(second_order-letters_below_an_unused_number
	"sat ex f:sbf ex z:bv[2] f(0) = {x1}:sbf" ": F" NO_TRACE)
add_repl_test(second_order-letters_beside_an_unused_ex
	"sat ex f:sbf (f(1) = 0 && (ex z:sbf f(0) = {x1}:sbf))" ": F" NO_TRACE)
add_repl_test(second_order-letters_below_an_unused_ex_control
	"sat ex f:sbf ex z:sbf f(0) = {x2}:sbf" ": T" NO_TRACE)
add_repl_test(second_order-letters_solve_below_an_unused_all
	"solve f:sbf = f && (all z:sbf f(0) = {x1}:sbf)" "no solution" NO_TRACE)

# a term that is a function is applied to the parenthesis right after it
add_repl_test(second_order-apply_in_parentheses
	"valid all f:bf<sbf>[1->1] (f)(0) = f(0)" ": T" NO_TRACE)
add_repl_test(second_order-apply_in_parentheses_sat
	"sat ex f:bf<sbf>[1->1] (f(0) = 1 && (f)(0) = 1)" ": T" NO_TRACE)
add_repl_test(second_order-apply_a_join
	"valid all f:bf<sbf>[1->1] all g:bf<sbf>[1->1] all x (f | g)(x) = f(x) | g(x)"
	": T" NO_TRACE)
add_repl_test(second_order-apply_a_complement
	"valid all f:bf<sbf>[1->1] all x f'(x) = (f(x))'" ": T" NO_TRACE)
# the complement after the parenthesis is one of the value, that in it is not
add_repl_test(second_order-apply_and_complement
	"valid all f:bf<sbf>[1->1] all x ((f)(x)' = (f(x))' && (f)(x')' = (f(x'))' && (f)(0)'' = f(0))"
	": T" NO_TRACE)
add_repl_test(second_order-adjacent_product_and_complement
	"valid all f:bf<sbf>[1->1] all g:bf<sbf>[1->1] ((f)(g)' = 1 -> f(0) = 1 && g(0) = 0)"
	": T" NO_TRACE)
add_repl_test(second_order-apply_a_value
	"valid all f:bf<bf<sbf>[1->1]>[1->1] all g:bf<sbf>[1->1] (f(0) = g -> f(0)(1) = g(1))"
	": T" NO_TRACE)
# functions of one type have a product, and elements have nothing else
add_repl_test(second_order-adjacent_product_of_functions
	"valid all f:bf<sbf>[1->1] all g:bf<sbf>[1->1] ((f)(g) = 1 -> f(0) = 1 && g(0) = 1)"
	": T" NO_TRACE)
add_repl_test(second_order-adjacent_product_of_elements
	"valid all f:bf<sbf>[1->1] all x (x)(f(0)) = x & f(0)" ": T" NO_TRACE)
add_repl_test(second_order-apply_with_a_space
	"sat ex f:bf<sbf>[1->1] (f(0) = 1 && f (0) = 1)"
	"applied without a space before the parenthesis" NO_FAIL_REGEX NO_TRACE)
add_repl_test(second_order-apply_with_a_space_control
	"sat ex f:bf<sbf>[1->1] (f(0) = 1 && f & (0) = 0)" ": T" NO_TRACE)
add_repl_test(second_order-apply_two_arguments_in_parentheses
	"sat ex f:bf<sbf>[2->1] (f)(0) = 1" "f takes 2 arguments, but is applied to 1"
	NO_FAIL_REGEX NO_TRACE)
# an sbf is an element as well, so both readings make sense
add_repl_test(second_order-apply_an_sbf_in_parentheses
	"sat ex f:sbf (f(0) = 1 && (f)(0) = 1)"
	"f is an element that is also applied" NO_FAIL_REGEX NO_TRACE)

# solve gives a value for each function that is free in the formula
# Copy the text into a new session. History would supply the missing type.
add_raw_repl_test(second_order-solve_printed_elimination
	"s=$(${TAU_RUN} -e 'qelim ex x:tau f:bf<tau>[1->1](x) = 0' 2>&1 | sed -n 's/^%1: //p'); ${TAU_RUN} -e \"solve $s\" 2>&1"
	"f\\(x1\\) :=" FAIL_REGEX "no solution|rror|not known")
add_repl_test(second_order-solve_complement
	"solve f:bf<sbf>[1->1](0) = 1 && f(1) = 0" "f\\(x1\\) := x1'" NO_TRACE)
add_repl_test(second_order-solve_everywhere
	"solve all x, y f(x,y):sbf = x & y'"
	"f\\(x1, ?x2\\) := (x1[ &]*x2'|x2'[ &]*x1)" NO_TRACE)
add_repl_test(second_order-solve_written_value
	"solve f:bf<sbf>[1->1] = {x1'}:sbf" "f\\(x1\\) := x1'" NO_TRACE)
# the coefficients are put together into the function and not printed
add_repl_test(second_order-solve_no_coefficients
	"solve f:bf<sbf>[1->1](0) = 1 && f(1) = 0" "solution" FAIL_REGEX
	"Error|y@" NO_TRACE)
# a function under `all` beside the one asked for: the names made for the one
# must not be those of the coefficients of the other
add_repl_test(second_order-solve_function_of_functions
	"solve all g:bf<sbf>[1->1] f:bf<bf<sbf>[1->1]>[1->1](g) = g'" "f\\(x1, x2\\) := x1'"
	NO_TRACE)
add_repl_test(second_order-solve_beside_all_functions
	"solve all g:bf<sbf>[1->1] ex x, y (g(x) = g(0) && f:bf<sbf>[1->1](y) = y' && f(0) = 1)"
	"f\\(x1\\) := " NO_TRACE)
# the letter that the solver makes is no argument: typed back, the value is the
# same constant function
add_repl_test(second_order-solve_constant_function
	"solve all x (f:bf<sbf>[1->1](x) != 0 && f(x) != 1)" "f\\(x1\\) := { y1'? }"
	NO_TRACE)
add_repl_test(second_order-solve_constant_function_back
	"valid all f:bf<sbf>[1->1] (f = {y1'}:sbf -> (all x (f(x) != 0 && f(x) != 1)))"
	": T" NO_TRACE)
# a letter that the formula names stays
add_repl_test(second_order-solve_named_letter
	"solve all x f(x) = {p}:sbf" "f\\(x1\\) := { p }" NO_TRACE)
# an applied variable of type sbf is solved for as the element it is: the type
# is written where f stands without arguments
add_repl_test(second_order-solve_sbf
	"solve f:sbf = f && f(0) = 1 && f(1) = 0" "f := { x1' }" NO_TRACE)
add_repl_test(second_order-solve_sbf_two_arguments
	"solve f:sbf = f && (all x, y f(x,y) = x & y')" "f := { x1 x2' }" NO_TRACE)
add_repl_test(second_order-solve_sbf_named_letter
	"solve f:sbf = f && f(0) = {p}:sbf && f(1) = 0" "f := { (p x1'|x1' p) }" NO_TRACE)
# as an element f has the letter x1 here, as a function it is x1 & p
add_repl_test(second_order-solve_sbf_as_element
	"solve f:sbf = {x1 & p}:sbf && f(1) = {p}:sbf" "f := { (p x1|x1 p) }"
	NO_TRACE)
# f(0) has no letter x1, whatever f is
add_repl_test(second_order-solve_sbf_none
	"solve f:sbf = f && f(0) = {x1}:sbf" "no solution" NO_TRACE)
# h(0) never has the letter x1, so an a that has it is a solution
add_repl_test(second_order-solve_sbf_below_an_element
	"solve f:sbf = f && f(0) = 0 && f(1) = 1 && (all h:sbf h(0) != a)"
	"a := { x1'? }" NO_TRACE)
# f(1) has none either: this a cannot be f(1)
add_repl_test(second_order-solve_sbf_below_an_element_none
	"solve f:sbf = f && f(0) = 0 && f(1) = a && (all h:sbf h(0) != a)"
	"no solution" NO_TRACE)
add_repl_test(second_order-solve_sbf_no_parts
	"solve f:sbf = f && f(0) = a && a != 0 && a != 1" "a := " FAIL_REGEX
	"Error|y@" NO_TRACE)
add_repl_test(second_order-solve_none
	"solve f:bf<sbf>[1->1](0) = 1 && (all x f(x) = 0)" "no solution" NO_TRACE)

# in a value x1 is the argument and { x1 } the element x1: typed back as a
# definition it is the function that was asked for
add_repl_test(second_order-solve_value_with_the_letter_x1
	"solve f(0) = {x1}:sbf && f(1) = 0"
	"f\\(x1\\) := ({ x1 }:sbf x1'|x1' { x1 }:sbf)" NO_TRACE)
add_repl_test(second_order-solve_value_with_the_letter_x1_back
	"f(x1):sbf := {x1}:sbf x1'. valid f(0) = {x1}:sbf && f(1) = 0" ": T" NO_TRACE)

# a value is given also where every function will do
add_repl_test(second_order-solve_any
	"solve f:bf<sbf>[1->1](0) = f(0)" "f\\(x1\\) := " NO_TRACE)
# a free name of a formula of the history is asked for too, though the formula
# was read for no solve
add_repl_test(second_order-solve_history
	"nnf f(0:sbf) = 1 && f(1) = 0. solve %"
	"f\\(x1\\) := x1'" NO_TRACE)
# Still, the entry has no type for the 1 beside f, and solve refuses it.
tau_repl_open(second_order-solve_history)
add_repl_test(second_order-solve_history_everywhere
	"nnf all x:sbf f(x) = x'. solve % && y = f(0)"
	"y := { 1 }:sbf" FAIL_REGEX "Error|no solution|unresolved" NO_TRACE)
# and what a quantifier binds there is not
add_repl_test(second_order-solve_history_bound
	"nnf ex f:bf<sbf>[1->1] (f(0) = 1 && f(1) = 0). solve %"
	"solution: \\{[ \r\n]+\\}" NO_TRACE)
add_repl_test(second_order-solve_history_beside_b1
	"nnf ex f:bf<sbf>[1->1] ((all x f(x) = x') && b1:sbf = f(0)). solve %"
	"b1 := { 1 }:sbf" FAIL_REGEX "Error|no solution|\\(x1\\) :=" NO_TRACE)
# f(0) never has the letter x1, whatever g is: g(0) = 0 is a solution, and an a
# with the letter is none
add_repl_test(second_order-solve_beside_a_bound_sbf
	"solve all f:sbf (f(0) = 0 || g(0):sbf = 0)"
	"g\\(x1\\) := " NO_TRACE)
add_repl_test(second_order-solve_beside_a_bound_sbf_none
	"solve a = {x1}:sbf && (ex g:sbf g(0) = a)" "no solution" NO_TRACE)
add_repl_test(second_order-solve_beside_a_bound_sbf_control
	"solve a = {x2}:sbf && (ex g:sbf g(0) = a)" "a := { x2 }" NO_TRACE)

# an application is no call of a definition. For all f, f(a) = f(1) holds when a is
# 1 (take f(x) = x), so the formulas are about o1[t+1] = 1
add_repl_test(second_order-ahead_always
	"sat (always all f:bf<sbf>[1->1] f(o1[t+1]) = f(1)) && o1[0] = 0" ": T" NO_TRACE)
add_repl_test(second_order-ahead_always_realizable
	"realizable (always all f:bf<sbf>[1->1] f(o1[t+1]) = f(1)) && o1[0] = 0" ": T"
	NO_TRACE)
add_repl_test(second_order-ahead_always_valid
	"valid (always all f:bf<sbf>[1->1] f(o1[t+1]) = f(1)) -> o1[0] = 1" ": F"
	NO_TRACE)
add_repl_test(second_order-ahead_sometimes
	"sat (sometimes all f:bf<sbf>[1->1] f(o1[t+1]) = f(1)) && (always ([t >= 1] -> o1[t]:sbf = 0))"
	": F" NO_TRACE)
add_repl_test(second_order-in_a_constant
	"sat {ex f:bf<sbf>[1->1] f(0) = 1}:tau = 1" ": T" NO_TRACE)
add_repl_test(second_order-in_a_constant_false
	"sat {ex f:bf<sbf>[1->1] (f(0) = 1 && f(0) = 0)}:tau = 1" ": F" NO_TRACE)

# the normal forms keep the meaning, and what is printed says it: the result is
# read again from its tree, and from the text that is printed for it
add_repl_test(second_order-mnf
	"mnf ex f:bf<sbf>[1->1] (f(0) = 0 && f(1) = 1). sat %" ": T" NO_TRACE)
add_repl_test(second_order-mnf_false
	"mnf all f:bf<sbf>[1->1] f(0) = f(1). sat %" ": F" NO_TRACE)
add_repl_test(second_order-mnf_text
	"mnf ex f:bf<sbf>[1->1] (f(0) = 0 && f(1) = 1)"
	"ex b1:bf<sbf>.1->1. b1\\(0\\) = 0" NO_TRACE)
# a term is split by its elements, f(x) = f(1) x | f(0) x', and never by f
add_repl_test(second_order-mnf_element
	"mnf all f:bf<sbf>[1->1] (f(<:x>:sbf) & f(0) = 0). sat %" ": F"
	NO_TRACE)
# f(0) = x and f(1) = 0 will do
add_repl_test(second_order-mnf_element_true
	"mnf ex f:bf<sbf>[1->1] (f(<:x>:sbf) & <:y>:sbf | f(0)' & <:x> = 0). valid %"
	": T" NO_TRACE)
add_repl_test(second_order-mnf_number
	"mnf ex f:sbf[1] (f(0) = 0 && f(1) = 1). valid %" ": T" NO_TRACE)
add_repl_test(second_order-mnf_letters
	"mnf ex f:sbf f(0) = {x1}:sbf. sat %" ": F" NO_TRACE)
add_repl_test(second_order-onf
	"onf x ex f:bf<sbf>[1->1] (f(x:sbf) = 0 && f(1) = 1). s % [x:sbf / <:x>:sbf]. sat %" ": T"
	NO_TRACE)
add_repl_test(second_order-onf_false
	"onf x all f:bf<sbf>[1->1] f(x:sbf) = 0. s % [x:sbf / <:x>:sbf]. sat %" ": F" NO_TRACE)
add_repl_test(second_order-onf_text
	"onf x ex f:bf<sbf>[1->1] (f(x:sbf) = 0 && f(1) = 1)"
	"ex b1:bf<sbf>.1->1. .*b1\\(0\\) ?x' = 0" NO_TRACE)
add_repl_test(second_order-printed_bf
	"nnf all x:sbf ex f:bf<sbf>[1->1] f(0) = x"
	"all b2:sbf ex b1:bf<sbf>.1->1. b1\\(0\\) = b2" NO_TRACE)
add_repl_test(second_order-printed_sbf_with_a_number
	"nnf ex f:sbf[1] (f(0) != 0 && f(0) != 1)" "ex b1:sbf.1. b1\\(0\\) != 0"
	NO_TRACE)
add_repl_test(second_order-printed_sbf
	"nnf ex f:sbf f(0) = {x1}:sbf" "ex b1:sbf b1\\(0\\) = { x1 }:sbf" NO_TRACE)
add_repl_test(second_order-printed_numbers
	"nnf ex f:bf<bv[2]>[2->1] f(0,1) = 1" "ex b1:bf<bv.2.>.2->1. b1\\(0, ?1\\) = 1"
	NO_TRACE)

# a declared type is its definition, and a name is what the quantifier binds: the
# definition of f below says that f(0) is 0
add_repl_test(second_order-alias
	"type A = sbf. f(x:sbf) := 0:sbf. sat ex f:A f(0) = 1" ": T" NO_TRACE)
add_repl_test(second_order-alias_all
	"type A = sbf. f(x:sbf) := 0:sbf. valid all f:A f(0) = 0" ": F" NO_TRACE)
add_repl_test(second_order-alias_as_element
	"type A = sbf. f(x:sbf) := 0:sbf. sat ex f:A (f = 1 && f(0) = 0)" ": F"
	NO_TRACE)
add_repl_test(second_order-alias_of_the_algebra
	"type A = sbf. sat ex f:bf<A>[1->1] (f(0) = 1 && f(1) = 0)" ": T" NO_TRACE)
add_repl_test(second_order-alias_of_functions
	"type F = bf<sbf>[1->1]. sat ex f:F (f(0) = 1 && f(1) = 0)" ": T" NO_TRACE)
add_repl_test(second_order-element_applied
	"f(x:bv[2]) := 0:bv[2]. sat ex f:bv[2] f(0) = 0"
	"f is an element here of type bv.2., but it is applied" NO_FAIL_REGEX NO_TRACE)
add_repl_test(second_order-tuple_applied
	"type Point = {a: sbf, b: sbf}. f(x:sbf) := 1:sbf. sat ex f:Point f(0) = 1"
	"a variable of a tuple type is applied" NO_FAIL_REGEX NO_TRACE)
add_repl_test(second_order-tuple_as_one_argument
	"type Point = {a: sbf, b: sbf}. sat ex f:bf<sbf>[1->1] (all p:Point f(p) = p.b)"
	"f takes 1 argument.s., but is applied to 2" NO_FAIL_REGEX NO_TRACE)
add_repl_test(second_order-tuple_as_two_arguments
	"type Point = {a: sbf, b: sbf}. sat ex f:bf<sbf>[2->1] (all p:Point f(p) = p.b)"
	": T" NO_TRACE)
add_repl_test(second_order-functions_of_tuples
	"type Point = {a: sbf, b: sbf}. sat ex f:bf<Point>[1->1] f(0) = f(1)"
	"elements of a Boolean algebra, not tuples" NO_FAIL_REGEX NO_TRACE)
add_repl_test(second_order-shadowed_in_a_term
	"sat ex f:bf<sbf>[1->1] (f(0) = 0 && (fall f f) = 0)" ": T" NO_TRACE)
add_repl_test(second_order-shadowed_in_a_term_dual
	"sat ex f:bf<sbf>[1->1] (f = 0 && (fex f f) = 1)" ": T" NO_TRACE)

# a definition that gives a constant is this constant
add_repl_test(second_order-value_of_a_definition
	"h() := {x1}:sbf. valid all f:sbf[1] (f = {x1}:sbf <-> f = h())" ": T"
	NO_TRACE)
add_repl_test(second_order-value_of_a_definition_in_a_term
	"h() := {x1}:sbf. valid all f:bf<sbf>[1->1] (f = {x1'}:sbf <-> f = h()')" ": T"
	NO_TRACE)
add_repl_test(second_order-value_of_a_definition_solve
	"h() := {x1}:sbf. solve f:bf<sbf>[1->1] = h()" "f\\(x1\\) := x1" NO_TRACE)
add_repl_test(second_order-value_of_a_definition_element
	"h(y:sbf) := y & {x1}:sbf. sat ex f:bf<sbf>[1->1] ex x:sbf f = h(x)"
	"a definition gives an element that is no constant where a function stands"
	NO_FAIL_REGEX NO_TRACE)

# a cast is typed on its own on both sides of an application: 0 stays 0
add_repl_test(second_order-cast_of_a_value
	"sat ex f:bf<bv[2]>[1->1] (f(0) = 0 && (bv[3]) f(0) != 0)" ": F" NO_TRACE)
add_repl_test(second_order-cast_of_a_value_control
	"sat ex f:bf<bv[2]>[1->1] (f(0) = 1 && (bv[3]) f(0) = {3}:bv[3])" ": T" NO_TRACE)
add_repl_test(second_order-cast_in_an_argument
	"sat ex f:bf<bv[3]>[1->1] (f((bv[3]) {3}:bv[2]) = 1 && f({3}:bv[3]) = 0)" ": F"
	NO_TRACE)
add_repl_test(second_order-cast_in_an_argument_control
	"sat ex f:bf<bv[3]>[1->1] (f((bv[3]) {3}:bv[2]) = 1 && f({4}:bv[3]) = 0)" ": T"
	NO_TRACE)

# a closed part is decided on its own, whatever stands beside it
add_repl_test(second_order-letters_beside_a_stream
	"sat always (ex g:bf<sbf>[1->1] (g(o1[t]) = 0 && g(0) = 1 && (ex f:sbf f(0) = {p}:sbf)))"
	": T" NO_TRACE)
add_repl_test(second_order-letters_beside_a_stream_false
	"sat always (ex g:bf<sbf>[1->1] (g(o1[t]) = 0 && g(0) = 1 && (ex f:sbf f(0) = {x1}:sbf)))"
	": F" NO_TRACE)

# functions over sbf[1], which has the four elements 0, 1, x1 and x1'
add_repl_test(second_order-over_sbf_with_a_number
	"sat ex f:bf<sbf[1]>[1->1] (f(0) != 0 && f(0) != 1)" ": T" NO_TRACE)
add_repl_test(second_order-over_sbf_with_a_number_all_four
	"sat ex f:bf<sbf[1]>[1->1] (f(0) != 0 && f(0) != 1 && f(0) != {x1}:sbf && f(0) != {x1'}:sbf)"
	": F" NO_TRACE)
add_repl_test(second_order-over_sbf_with_a_number_functions
	"sat ex f:bf<sbf[1]>[1->1] all g:sbf[1] f(g) = g'" ": T" NO_TRACE)
add_repl_test(second_order-over_sbf_with_a_number_outside
	"sat ex f:bf<sbf[1]>[1->1] f({p}:sbf) = 0" "is not known to be of type sbf.1."
	NO_FAIL_REGEX NO_TRACE)

add_repl_test(second_order-quantified_term_in_an_order
	"sat ex h:bf<bv[2]>[1->1] ((fex w h(w)) <= {1}:bv[2])" ": T" NO_TRACE)
add_repl_test(second_order-quantified_term_in_an_order_false
	"sat ex h:bf<bv[2]>[1->1] ((fex w h(w)) <= {1}:bv[2] && h(1) = {2}:bv[2])" ": F"
	NO_TRACE)

# the width rule of overflow off types functions as well
add_repl_test(second_order-overflow_off_compared
	"overflow off. valid all f:bf<sbf>[2->1] ex g f <= g" ": T" NO_TRACE)
add_repl_test(second_order-overflow_off_constant
	"overflow off. sat ex h:bf<sbf>[1->1] h = h | {x1}:sbf" ": T" NO_TRACE)
add_repl_test(second_order-overflow_off_sum
	"overflow off. sat ex f:bf<bv[2]>[1->1] f(0) + f(1) = {6}:bv[3]" ": T" NO_TRACE)
add_repl_test(second_order-overflow_off_sum_too_large
	"overflow off. sat ex f:bf<bv[2]>[1->1] f(0) + f(1) = {7}:bv[3]" ": F" NO_TRACE)

# what is refused
# a type written on a use is the one the function is bound with
add_repl_test(second_order-use_with_another_algebra
	"sat ex f:bf<sbf>[1->1] f:bv[2] = 1"
	"f is bound with the type bf<sbf>.1->1., but is written with the type bv.2."
	NO_FAIL_REGEX NO_TRACE)
add_repl_test(second_order-use_with_another_number
	"sat ex f:bf<sbf>[1->1] (f:bf<sbf>[2->1] = 1 && f(0) = 1)"
	"f is bound with the type bf<sbf>.1->1., but is written with the type bf<sbf>.2->1."
	NO_FAIL_REGEX NO_TRACE)
add_repl_test(second_order-use_of_an_sbf_with_another_type
	"sat ex f:sbf (f:bv[2] = 1 && f(0) = 1)"
	"f is bound with the type sbf, but is written with the type bv.2."
	NO_FAIL_REGEX NO_TRACE)
add_repl_test(second_order-use_with_its_type
	"sat ex f:bf<sbf>[1->1] (f:bf<sbf>[1->1] = 1 && f(0) = 1)" ": T" NO_TRACE)
# it can say what the quantifier leaves out, and so can what it is compared with
add_repl_test(second_order-use_gives_the_type
	"sat ex f f:bf<sbf>[1->1] = 0" ": T" NO_TRACE)
add_repl_test(second_order-use_gives_the_algebra
	"sat ex f (f:bf<sbf>[1->1] = 1 && f(0) = 0)" ": F" NO_TRACE)
add_repl_test(second_order-comparison_gives_the_number
	"valid all f:bf<sbf>[1->1] ex g:bf f = g" ": T" NO_TRACE)
add_repl_test(second_order-no_arguments
	"sat ex f:sbf[0] f(1) = 1" "the type sbf.0. is a function of no arguments"
	NO_FAIL_REGEX NO_TRACE)
# whatever is asked, and whatever the formula simplifies to
add_repl_test(second_order-no_boolean_algebra
	"sat ex f:bf<qlt>[1->1] f(0) = f(0)"
	"over functions need a Boolean algebra: :qlt is none" NO_FAIL_REGEX NO_TRACE)
add_repl_test(second_order-no_boolean_algebra_solve
	"solve f:bf<qlt>[1->1](0) = 0"
	"over functions need a Boolean algebra: :qlt is none" NO_FAIL_REGEX NO_TRACE)
add_repl_test(second_order-two_arities
	"sat ex f (f(x) = 0 && f(x,y) = 0)" "f is applied to 1 and to 2 arguments|f is applied to 2 and to 1 arguments"
	NO_FAIL_REGEX NO_TRACE)
add_repl_test(second_order-arity_unknown
	"sat ex f:bf f = 0" "the number of arguments of f is not known"
	NO_FAIL_REGEX NO_TRACE)
# a function has no default algebra
add_repl_test(second_order-algebra_unknown
	"sat ex f:bf[1->1] f(0) = 1" "the algebra of the function f is not known"
	NO_FAIL_REGEX NO_TRACE)
add_repl_test(second_order-algebra_unknown_all
	"valid all f f(0) & f(1) <= f(1)" "the algebra of the function f is not known"
	NO_FAIL_REGEX NO_TRACE)
# nor does it get the one that a bound element gets when nothing types it
add_repl_test(second_order-algebra_unknown_below
	"sat ex f all x f(x) = x'" "the algebra of the function f is not known"
	NO_FAIL_REGEX NO_TRACE)
add_repl_test(second_order-algebra_known_first
	"sat ex f (f({p}:sbf) = 1 && (all x f(x) != x))" ": T" NO_TRACE)
add_repl_test(second_order-algebra_unknown_solve
	"solve f(0) = 1" "the algebra of the function f is not known"
	NO_FAIL_REGEX NO_TRACE)
# the outer f is an element, of type tau when nothing types it
add_repl_test(second_order-algebra_unknown_shadowed
	"sat ex f (f = 0 && (ex f:bf<sbf>[1->1] f(0) = 1))" ": T" NO_TRACE)
add_repl_test(second_order-algebra_from_an_argument
	"sat ex f f({p}:sbf) = 1" ": T" NO_TRACE)
add_repl_test(second_order-over_time
	"sat ex f:bf<sbf>[1->1] always f(o1[t]) = 0" "%1: T" NO_TRACE)
add_repl_test(second_order-stream
	"o1:bf<sbf> := out console. sat T"
	"the type bf<sbf> is for the functions of ex and all" NO_FAIL_REGEX NO_TRACE)
add_repl_test(second_order-passed_to_a_definition
	"p(g) := g(0) = 1. sat ex f:bf<sbf>[1->1] p(f)"
	"the function f stands where an element does" NO_FAIL_REGEX NO_TRACE)
add_repl_test(second_order-element_and_function
	"sat ex f:bf<sbf>[1->1] ex x:sbf f = x" "x.* is an element, compared with a function"
	NO_FAIL_REGEX NO_TRACE)
add_repl_test(second_order-capture_and_function
	"solve f:bf<sbf>[1->1] = \\$a" "is an element, compared with a function"
	NO_FAIL_REGEX NO_TRACE)

# In solve a name that is applied, that no quantifier binds and that has no
# definition is a function to solve for, as a variable is.
add_repl_test(second_order-free_everywhere
	"solve all x:sbf f(x) = x'" "f\\(x1\\) := x1'" NO_TRACE)
add_repl_test(second_order-free_everywhere_none
	"solve all x:sbf f(x) = f(x)'" "no solution" NO_TRACE)
add_repl_test(second_order-free_at_a_point
	"solve f(0) = 1:sbf" "f\\(x1\\) := " NO_TRACE)
# nothing gives the algebra: there is no default, and the message says what to
# write, for the number of arguments that f has
add_repl_test(second_order-free_without_an_algebra
	"solve all x f(x) = x'"
	"the algebra of the function f is not known: write it after an application, as in f\\(x1\\):sbf, or where ex or all binds f, as in ex f:bf<sbf>\\[1->1\\]"
	NO_FAIL_REGEX NO_TRACE)
add_repl_test(second_order-free_without_an_algebra_two_arguments
	"solve f(0, 1) = 1"
	"as in f\\(x1, x2\\):sbf, or where ex or all binds f, as in ex f:bf<sbf>\\[2->1\\]"
	NO_FAIL_REGEX NO_TRACE)
add_repl_test(second_order-free_over_no_algebra
	"solve x:qlt < f(y:qlt)" "need a Boolean algebra: :qlt is none"
	NO_FAIL_REGEX NO_TRACE)
# the option of solve gives the type of what the formula leaves open
add_repl_test(second_order-free_algebra_from_the_option
	"solve --sbf (f(0) = 1 && f(1) = 0)" "f\\(x1\\) := x1'" NO_TRACE)
add_repl_test(second_order-free_no_algebra_from_the_option
	"solve --qlt (f(0) = 1)" "need a Boolean algebra: :qlt is none"
	NO_FAIL_REGEX NO_TRACE)
add_repl_test(second_order-free_minimum
	"solve --min (f(0):sbf = 1)"
	"solve takes --min and --max only without functions" NO_FAIL_REGEX NO_TRACE)
# a type written on two uses is one type
add_repl_test(second_order-free_two_types
	"solve f:bf<sbf>[1->1](0) = 1 && f:bf<sbf>[2->1] = 1"
	"f is written with the type bf<sbf>\\[2->1\\], but also with the type bf<sbf>\\[1->1\\]"
	NO_FAIL_REGEX NO_TRACE)

# functions and elements together
add_repl_test(second_order-free_function_beside_an_element
	"solve (all x:sbf f(x) = x') && y = f(0)" "y := { 1 }:sbf"
	FAIL_REGEX "Error|no solution" NO_TRACE)
add_repl_test(second_order-free_element_beside_a_function
	"solve (all x:sbf f(x) = x') && y = f(0)" "f\\(x1\\) := x1'" NO_TRACE)
add_repl_test(second_order-free_function_and_element_none
	"solve (all x:sbf f(x) = x') && y = f(0) && y = 0" "no solution" NO_TRACE)

# what ex or all binds is not solved for, function or element
add_repl_test(second_order-bound_function_is_not_printed
	"solve ex f:bf<sbf>[1->1] all x:sbf (f(x) = x' && y = f(0))" "y := { 1 }:sbf"
	FAIL_REGEX "Error|no solution|\\(x1\\) :=" NO_TRACE)
add_repl_test(second_order-bound_function_none
	"solve ex f:bf<sbf>[1->1] all x:sbf (f(x) = x' && y = f(0) && y = 0)"
	"no solution" NO_TRACE)
add_repl_test(second_order-bound_function_nothing_to_solve
	"solve ex f:bf<sbf>[1->1] f(0) = 1" "solution: \\{[ \r\n]+\\}"
	FAIL_REGEX "Error|:=" NO_TRACE)
add_repl_test(second_order-bound_element_nothing_to_solve
	"solve ex x x:sbf = 0" "solution: \\{[ \r\n]+\\}" FAIL_REGEX "Error|:="
	NO_TRACE)
add_repl_test(second_order-bound_function_none_at_all
	"solve ex f:bf<sbf>[1->1] (f(0) = 1 && f(0) = 0)" "no solution" NO_TRACE)
# the f of the quantifier is another one
add_repl_test(second_order-free_function_shadowed
	"solve f:bf<sbf>[1->1](0) = 1 && f(1) = 0 && (ex f:bf<sbf>[1->1] f(0) = 0)"
	"f\\(x1\\) := x1'" NO_TRACE)
add_repl_test(second_order-free_function_not_shadowed
	"solve f:bf<sbf>[1->1](0) = 1 && f(1) = 0 && (ex g:bf<sbf>[1->1] f(0) = 0)"
	"no solution" NO_TRACE)

# several arguments
add_repl_test(second_order-free_two_arguments
	"solve all x, y f(x,y):sbf = x' & y"
	"f\\(x1, ?x2\\) := (x1'[ &]*x2|x2[ &]*x1')" NO_TRACE)
add_repl_test(second_order-free_two_arguments_typed
	"solve f:bf<bv[2]>[2->1] = f && (all x, y f(x,y) = x & y')"
	"f\\(x1, ?x2\\) := (x1[ &]*x2'|x2'[ &]*x1)" NO_TRACE)
add_repl_test(second_order-free_two_arguments_none
	"solve all x, y (f(x,y):sbf = x & y' && f(y,x) = f(x,y))" "no solution"
	NO_TRACE)
add_repl_test(second_order-free_two_arities
	"solve f(0):sbf = 1 && f(1, 0) = 0"
	"f is applied to 1 and to 2 arguments|f is applied to 2 and to 1 arguments"
	NO_FAIL_REGEX NO_TRACE)

# two functions, each of which depends on the other
add_repl_test(second_order-free_two_functions
	"solve all x:sbf (f(x) = g(x)' && g(x) = f(x)' && g(x) = x)"
	"f\\(x1\\) := x1'" NO_TRACE)
add_repl_test(second_order-free_two_functions_second
	"solve all x:sbf (f(x) = g(x)' && g(x) = f(x)' && g(x) = x)"
	"g\\(x1\\) := x1" NO_TRACE)
add_repl_test(second_order-free_two_functions_none
	"solve all x:sbf (f(x) = g(x)' && g(x) = f(x))" "no solution" NO_TRACE)
# a name that is compared with a function is one
add_repl_test(second_order-free_function_compared
	"solve (all x:sbf f(x) = x') && g = f'" "g\\(x1\\) := x1" NO_TRACE)
add_repl_test(second_order-free_element_compared
	"solve (all x:sbf f(x) = x') && g:sbf = f'"
	"is an element, compared with a function" NO_FAIL_REGEX NO_TRACE)

# a name that has a definition is called and not solved for
add_repl_test(second_order-free_beside_a_definition
	"h(x:sbf) := x'. solve all x:sbf f(x) = h(x)" "f\\(x1\\) := x1'"
	FAIL_REGEX "Error|h\\(x1\\) :=" NO_TRACE)
add_repl_test(second_order-free_beside_a_definition_none
	"h(x:sbf) := x'. solve all x:sbf (f(x) = h(x) && f(x) = x)" "no solution"
	NO_TRACE)
add_repl_test(second_order-defined_is_called
	"h(x:sbf) := x'. solve h(0) = 0" "no solution" NO_TRACE)
add_repl_test(second_order-defined_with_a_type_of_functions
	"h(x:sbf) := x'. solve h:bf<sbf>[1->1](0) = 0"
	"h has a definition, so it is called" NO_FAIL_REGEX NO_TRACE)
add_repl_test(second_order-defined_with_another_arity
	"h(x:sbf) := x'. solve h(0, 1) = 1:sbf"
	"a definition of this name takes 1 argument" NO_FAIL_REGEX NO_TRACE)
# the commands of a line run in turn
add_repl_test(second_order-defined_later
	"solve all x:sbf f(x) = x'. f(x:sbf) := x" "f\\(x1\\) := x1'" NO_TRACE)
add_repl_test(second_order-defined_before_a_reset
	"f(x:sbf) := x. reset. solve all x:sbf f(x) = x'" "f\\(x1\\) := x1'"
	NO_TRACE)
add_repl_test(second_order-defined_and_not_reset
	"f(x:sbf) := x. solve all x:sbf f(x) = x'" "no solution" NO_TRACE)
# a free function in the body of a definition is one of the formula
add_repl_test(second_order-free_in_a_definition
	"q(x:sbf) := f(x) = x'. solve all x:sbf q(x)" "f\\(x1\\) := x1'" NO_TRACE)
add_repl_test(second_order-free_in_a_definition_and_beside
	"q(x:sbf) := f(x) = x'. solve (all x:sbf q(x)) && f(0) = 0" "no solution"
	NO_TRACE)
# Still, solve asks for the algebra of f, though the definition gives it.
tau_repl_open(second_order-free_in_a_definition_and_beside)
add_repl_test(second_order-free_in_a_definition_without_an_algebra
	"q() := f(0) = 1. solve q()" "the algebra of the function f is not known"
	NO_FAIL_REGEX NO_TRACE)
# the option of solve says it, as it does for a function of the argument
add_repl_test(second_order-free_in_a_definition_with_the_option
	"q() := f(0) = 1 && f(1) = 0. solve --sbf q()" "f\\(x1\\) := x1'" NO_TRACE)
# a capture has a default type, and a function beside it still has none
add_repl_test(second_order-free_function_beside_a_capture
	"solve f(0) = \\$a" "the algebra of the function f is not known"
	NO_FAIL_REGEX NO_TRACE)
add_repl_test(second_order-free_function_beside_a_capture_typed
	"solve f(0):sbf = \\$a && f(1) = 0" "f\\(x1\\) := " NO_TRACE)
add_repl_test(second_order-solve_history_beside_a_capture
	"f(y) = 1 && f(0):sbf = 0 && x:sbf = \\$a. solve %1"
	"f\\(x1\\) := x1" NO_TRACE)
# an operator is no function to solve for, and an element beside it keeps its
# default type
add_repl_test(second_order-free_function_below_an_operator
	"solve hemi({p}:sbf -> {q}:sbf)(f(0)) = {q}:sbf && f(1) = 0"
	"f\\(x1\\) := " NO_TRACE)
add_repl_test(second_order-free_function_below_an_operator_none
	"solve hemi({p}:sbf -> {q}:sbf)(f(0)) = {q}:sbf && f(0) = 0" "no solution"
	NO_TRACE)
add_repl_test(second_order-free_function_below_an_operator_defined
	"r(x:sbf) := hemi({p}:sbf -> {q}:sbf)(f(x)) = {q}:sbf. solve r(0)"
	"f\\(x1\\) := " NO_TRACE)
# The meet has already been typed by the time solve sees the function.
add_repl_test(second_order-free_function_below_a_meet_defined
	"r(x:sbf) := f(x) & {p}:sbf != 0. solve r(0)"
	"f\\(x1\\) := " NO_TRACE)
add_repl_test(second_order-free_function_below_a_meet_in_history
	"f(0) & {p}:sbf != 0. solve %1"
	"f\\(x1\\) := " NO_TRACE)
add_repl_test(second_order-operator_of_a_definition
	"h(x:sbf) := x'. solve hemi({p}:sbf -> {q}:sbf)(h(0)) = x && y = 0"
	"x := { q }:sbf" FAIL_REGEX "Error|no solution|\\(x1\\) :=" NO_TRACE)

# A decision needs a closed formula. A function can be defined or quantified,
# while a predicate needs a definition.
set(_no_free_function "no definition applies to it\\. Define f, or let a quantifier bind it as a function, with ex f or all f; only solve takes a free function")
foreach(_command sat valid unsat realizable)
	add_repl_test(second_order-free_function_${_command}
		"${_command} f(0) = 1:sbf" "${_no_free_function}" NO_FAIL_REGEX NO_TRACE)
endforeach()
# a name of several letters is bound under charvar off only
add_repl_test(second_order-sat_names_both_ways_out_of_a_long_name
	"sat foo(0) = 1:sbf"
	"Define foo, or let a quantifier bind it as a function, with ex foo or all foo under charvar off; only solve takes"
	NO_FAIL_REGEX NO_TRACE)
add_repl_test(second_order-sat_binds_a_long_name_under_charvar_off
	"set charvar off. sat ex foo foo(0) = 1:sbf" ": T" NO_TRACE)
add_repl_test(second_order-free_function_lgrs
	"lgrs f(0:sbf) = 1" "${_no_free_function}" NO_FAIL_REGEX NO_TRACE)
add_repl_test(second_order-free_function_sat_bound
	"sat ex f f(0) = 1:sbf" ": T" NO_TRACE)
add_repl_test(second_order-free_function_sat_defined
	"f(x:sbf) := x'. sat f(0) = 1" ": T" NO_TRACE)
add_repl_test(second_order-free_function_sat_typed
	"sat f:bf<sbf>[1->1](0) = 1" "in front; only solve takes a free function"
	NO_FAIL_REGEX NO_TRACE)
add_repl_test(second_order-free_function_sat_compared
	"sat all g:bf<sbf>[1->1] g = h"
	"h is compared with a function but is not bound by ex or all; only solve takes a free function"
	NO_FAIL_REGEX NO_TRACE)
add_repl_test(second_order-free_predicate
	"solve p(0:sbf)" "no definition applies to it \\(value=p\\(" NO_FAIL_REGEX
	NO_TRACE)

# A function type has two parts, the number of arguments and the base type.
# It is printed in the answers and messages that name it, as here for a
# variable that no quantifier binds.
add_repl_test(second_order-type_of_a_free_function_is_printed
	"sat f:bf<sbf>[1->1](0) = 0" "no ex or all binds it: write ex f:bf<sbf>.1->1. or all f:bf<sbf>.1->1. in front" NO_TRACE
	FAIL_REGEX "Segmentation fault")
add_repl_test(second_order-type_of_a_free_function_over_bv_is_printed
	"sat f:bf<bv[2]>[2->1] = 0" "no ex or all binds it: write ex f:bf<bv.2.>.2->1. or" NO_TRACE
	FAIL_REGEX "Segmentation fault")
# Two equations of a path that contradict each other leave it without a solution; the next
# equation of the path is not joined to them. The program ended there.
add_repl_test(second_order-solve_one_function_applied_to_the_other
	"solve (f:sbf[1] = f) && (g:sbf[1] = g) && f(g(0)) = 0 && f(g(1)) = 1"
	"f\\(x1\\) := x1'?[\r\n\t ]+g\\(x1\\) := x1'?" NO_TRACE
	FAIL_REGEX "Segmentation fault|dumped core|no solution|rror")
add_repl_test(second_order-solve_one_function_undoes_the_other
	"solve (f:sbf[1] = f) && (g:sbf[1] = g) && (all x:sbf f(g(x)) = x)"
	"f\\(x1\\) := x1'?[\r\n\t ]+g\\(x1\\) := x1'?" NO_TRACE
	FAIL_REGEX "Segmentation fault|dumped core|no solution|rror")

# Values that follow from each other, of functions with 2^8 and 2^12 coefficients. A
# step turns the places round: it comes from 1, 0, .., 0 to 0, .., 0, 1 and back, so
# f is one value there when f(x) <= f(step(x)).
foreach(_k 8 12)
	set(_x x1)
	set(_other "x1'")
	set(_step x${_k})
	set(_first 1)
	set(_last 0)
	set(_all 1)
	foreach(_i RANGE 2 ${_k})
		math(EXPR _before "${_i} - 1")
		string(APPEND _x ", x${_i}")
		string(APPEND _other ", x${_i}'")
		string(APPEND _step ", x${_before}")
		string(APPEND _first ", 0")
		string(APPEND _all ", 1")
		if(_i LESS _k)
			string(APPEND _last ", 0")
		else()
			string(APPEND _last ", 1")
		endif()
	endforeach()
	string(REPLACE 1 0 _none "${_all}")
	set(_apart "(all ${_x} f(${_x}) & f(${_other}) = 0)")
	foreach(_type sbf "bv[1]")
		set(_f "ex f:bf<${_type}>[${_k}->1]")
		string(REGEX REPLACE "[^a-z0-9_]" "" _name "${_k}_${_type}")
		set(_needs "")
		if(_type MATCHES bv)
			set(_needs REQUIRES bv)
		endif()
		add_repl_test(second_order-closed_under_a_step_${_name}
			"sat ${_f} (f(${_first}) = 1 && f(${_last}) = 0 && all ${_x} f(${_x}) <= f(${_step}))"
			": F" NO_TRACE ${_needs})
		add_repl_test(second_order-the_same_along_a_step_${_name}
			"sat ${_f} ((all ${_x} f(${_x}) = f(${_step})) && f(${_first}) = 1 && f(${_last}) = 0)"
			": F" NO_TRACE ${_needs})
		add_repl_test(second_order-never_at_x_and_its_complement_${_name}
			"sat ${_f} (f(${_none}) = 1 && ${_apart})" ": T" NO_TRACE ${_needs})
		# the condition on what is free, against the formula
		add_repl_test(second_order-closed_under_a_step_between_two_values_${_name}
			"valid all a:${_type} all b:${_type} ((${_f} (f(${_first}) = a && f(${_last}) = b && all ${_x} f(${_x}) <= f(${_step}))) <-> a = b)"
			": T" NO_TRACE ${_needs})
		add_repl_test(second_order-never_at_both_with_two_values_${_name}
			"valid all a:${_type} all b:${_type} ((${_f} (f(${_none}) = a && f(${_all}) = b && ${_apart})) <-> a & b = 0)"
			": T" NO_TRACE ${_needs})
	endforeach()
endforeach()
