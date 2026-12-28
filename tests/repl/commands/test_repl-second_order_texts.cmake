#
# What is left of a formula when its quantifiers over functions and operators are
# gone, character by character. The names that the variables get on the way and the
# order in which terms are read decide on which side of `&` and `|` a term is printed,
# so a change of either shows here where the verdicts stay the same.
#

include(add_repl_test)

# second_order_text(<name> <command> <text>): the answer is <text> and nothing else.
function(second_order_text name cmd text)
	string(REGEX REPLACE "[][(){}|^$.*+?]" "\\\\\\0" text "${text}")
	add_repl_test(second_order_texts-${name} "${cmd}" "%1: ${text}[\r\n]" NO_TRACE)
endfunction()

# --- functions

second_order_text(two_points
	"n ex f:bf<sbf>[1->1] (f(a:sbf) = b && f(c) = d)"
	"a:sbf (bcd'|b'cd)|a'(bc'd'|b'c'd) = 0")
second_order_text(a_point_under_all
	"n ex f:bf<sbf>[1->1] all x:sbf (f(x) & a = x & b && f(c) = d)"
	"a:sbf (b&(c^d)|b'd)|a'bc = 0 && a:sbf' b = 0")
second_order_text(over_tau
	"n ex f:bf<tau>[1->1] (f(a:tau) = b && f(c) = 0)"
	"abc|a'bc' = 0")
# a variable bound in a term is read at 0 and at 1
second_order_text(bound_in_a_term
	"n ex f:bf<sbf>[1->1] ((fall z:sbf (f(z) | a)) = b && (fex y:sbf (f(y) & c)) = a)"
	"a:sbf^bc = 0")
second_order_text(named_constants
	"n ex f:bf<sbf>[1->1] (f(<:c>:sbf) = a && f(<:d>) = b)"
	"<:c>:sbf <:d>:sbf (a^b)|<:c>:sbf' <:d>:sbf' (a^b) = 0")
# an element of sbf applied to a value is read at the letter x1, and so are the
# others beside it
second_order_text(parts_of_an_element
	"n ex f:sbf (f(1) = a:sbf && (f & b) = 0)"
	"a:sbf(0) = a(1) && a(1)&b:sbf(1) = 0")
second_order_text(parts_of_two_elements
	"n ex f:sbf ex g:sbf (f(g(1)) = a:sbf && f & b = g)"
	"(a:sbf(1)'|a(0)'|b:sbf(1)')&(b(1)|a(1)|a(0))&(a(1)|a(0))&(b(1)|a(1)'|a(0)')&(a(1)'|a(0)') = 0")
# f(x) is 0, 1, x or x' and nothing else
second_order_text(coefficients_0_and_1
	"n ex f:sbf[1] ex x:sbf (f(x) = a && f(0) = b & x)"
	"a:sbf = 0 || a:sbf'|b' = 0 || a:sbf b = 0")
# The order of numbers is read bit by bit where a function stands in it, and stays
# a comparison beside one.
second_order_text(order_of_numbers
	"n ex f:bf<bv[2]>[1->1] (f(a:bv[2]) = b && f(c) < d)"
	"a&(b&(c&(d'|{ 1 }:bv[2])|c'd'{ 1 }:bv[2])|b'd'{ 1 }:bv[2])|a'(b&(cd'{ 1 }:bv[2]|c'(d'|{ 1 }:bv[2]))|b'd'{ 1 }:bv[2]) = 0 || a&(b&(c{ 2 }:bv[2]|c'd'{ 2 }:bv[2])|b'd'{ 2 }:bv[2])|a'(b&(cd'{ 2 }:bv[2]|c'{ 2 }:bv[2])|b'd'{ 2 }:bv[2]) = 0")
second_order_text(order_beside_a_function
	"n ex f:bf<bv[2]>[1->1] (f(a:bv[2]) = b && c:bv[2] < d && f(c) = 0)"
	"c:bv[2] < d && a:bv[2] c b|c'ba' = 0")
second_order_text(order_of_one_bit
	"n ex f:bf<bv[1]>[1->1] (f(a:bv[1]) < b && f(c) >= a)"
	"b:bv[1]'|ca = 0")
second_order_text(a_sum_is_not_read
	"n ex f:bf<bv[4]>[1->1] (f(a:bv[4]) + b = c && f(0) = a)"
	"a:bv[4]' (c-b) = 0")

# --- operators

second_order_text(hemi
	"n ex h:hemi<sbf,sbf> (h(a:sbf) = b && h(c) = d)"
	"(a:sbf' c != 0 || b:sbf' d = 0) && (c:sbf != 0 || d:sbf = 0) && (b:sbf = 0 || a:sbf != 0) && (a:sbf c' != 0 || b:sbf d' = 0)")
second_order_text(hom_with_a_choice
	"n ex h:hom<sbf,sbf> (a:sbf = 0 ? h(b) = c : h(c) = b)"
	"a:sbf = 0 && (c:sbf = 0 || b:sbf != 0) && (c:sbf' = 0 || b:sbf' != 0) || (b:sbf' = 0 || c:sbf' != 0) && (b:sbf = 0 || c:sbf != 0) && a:sbf != 0")
second_order_text(xhemi_in_an_order
	"n ex h:xhemi<sbf,sbf> (h(a:sbf) <= b && h(c) > d)"
	"(d:sbf' != 0 && a:sbf != c || b:sbf d' != 0 && b:sbf' d = 0 && a:sbf != 0) && c:sbf != 0")
second_order_text(from_tau
	"n ex h:hemi<tau,sbf> (h(a:tau) = b:sbf && h(c:tau) = 0)"
	"(b:sbf = 0 || ac' != 0) && (b:sbf = 0 || a != 0)")
second_order_text(two_algebras
	"n ex h:hemi<sbf,bv[2]> (h(a:sbf) = b && h(c:sbf) = d)"
	"(c:sbf != 0 || d:bv[2] = 0) && (a:sbf c' != 0 || b:bv[2] d' = 0) && (a:sbf' c != 0 || b:bv[2]' d = 0) && (b:bv[2] = 0 || a:sbf != 0)")
second_order_text(there_and_back
	"n ex h:hemi<sbf,bv[2]> ex k:hemi<bv[2],sbf> (k(h(a:sbf)) = b && h(c:sbf) = d)"
	"(c:sbf != 0 || d:bv[2] = 0) && (b:sbf = 0 && (a:sbf' c != 0 || d:bv[2] = 0) || (a:sbf c' != 0 || d:bv[2] != 0) && a:sbf != 0)")
second_order_text(operator_and_bound_in_a_term
	"n ex h:hemi<sbf,sbf> (h(fex z:sbf (z & a)) = b && (fall y:sbf (h(c) | y)) = a)"
	"(a:sbf' c != 0 || a:sbf b' = 0) && (b:sbf = 0 || a:sbf != 0) && (a:sbf c' != 0 || a:sbf' b = 0) && (a:sbf = 0 || c:sbf != 0)")
second_order_text(operator_of_named_constants
	"n ex h:hemi<sbf,sbf> (h(<:c>:sbf) = a && h(<:d>) = b)"
	"(<:c>:sbf' <:d>:sbf != 0 || a:sbf' b = 0) && (a:sbf = 0 || <:c>:sbf != 0) && (<:c>:sbf <:d>:sbf' != 0 || a:sbf b' = 0) && (b:sbf = 0 || <:d>:sbf != 0)")
second_order_text(operator_of_a_sum
	"n ex h:hemi<bv[4],sbf> (h(a:bv[4] + b) = c && h(b) = 0)"
	"(c:sbf = 0 || b:bv[4]' (a+b) != 0) && (a:bv[4]+b != 0 || c:sbf = 0)")

# --- one name for several variables

second_order_text(one_name_in_two_scopes
	"n ex h:hemi<sbf,sbf> (ex x:sbf (h(x) = a && x < b) && ex x:sbf (h(x) = c && x > b))"
	"a:sbf c' = 0 && b:sbf != 0 && b:sbf' != 0")
second_order_text(one_name_within_its_scope
	"n ex h:hemi<sbf,sbf> ex x:sbf (h(a:sbf) = x && ex x:sbf (h(b) = x && x != c))"
	"b:sbf != 0 || c:sbf != 0")
second_order_text(one_name_around_the_operator
	"n ex x:sbf (x != a && ex h:hemi<sbf,sbf> (h(x) = b && all x:sbf (x & h(a) = 0 || x > c)))"
	"(b:sbf = 0 || c:sbf = 0 && a:sbf != 0) && b:sbf c = 0 || a:sbf' != 0")
# a refusal calls the second x by the name in the text, which the first one has too
add_repl_test(second_order_texts-refusal_names_the_second_of_two
	"n all h:hemi<sbf,sbf> ((ex x:sbf x > a) && ex x:sbf h(x) = a)"
	"the operator h is applied to an argument with the variable x, which is bound by all within the scope of h"
	NO_TRACE FAIL_REGEX "%[0-9]+:|Syntax Error")
