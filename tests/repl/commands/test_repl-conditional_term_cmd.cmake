#
# Conditional terms `(c ? t : e)` and function bodies by cases, in both modes
# (src/ba_types_inference_elim.tmpl.h). The atom that holds a conditional
# term, or a call of a function defined by cases, is split into the cases of
# its conditions, inside any negation around it. The branches have one type;
# the condition is any formula.
#

include(add_repl_test)

set(_err FAIL_REGEX "%[0-9]+:")

# Conditional terms (c ? t : e), in both modes: the atom that holds one is
# split, (c && A[t]) || (!c && A[e]), inside any negation around it
add_repl_test(conditional_term-sbf_atom_then
	"sat (c:sbf = 0 ? x:sbf : y:sbf) = z && c = 0 && x != z"
	"%1: F" REQUIRES bv)
add_repl_test(conditional_term-sbf_atom_else
	"sat (c:sbf = 0 ? x:sbf : y:sbf) = z && c = 0 && y != z"
	"%1: T" REQUIRES bv)
add_repl_test(conditional_term-sbf_truth_table
	"valid all c:sbf all x:sbf all y:sbf ((c = 0 ? x : y) = x || c != 0)"
	"%1: T" REQUIRES bv)
add_repl_test(conditional_term-bv2_value
	"valid all c:bv[2] ((c = {0}:bv[2] ? {1}:bv[2] : c) != {0}:bv[2])"
	"%1: T" REQUIRES bv)
add_repl_test(conditional_term-bv2_negated_atom
	"valid all c:bv[2] !((c = {0}:bv[2] ? {1}:bv[2] : c) = {0}:bv[2])"
	"%1: T" REQUIRES bv)
# the same verdict as the hand-written case split below
add_repl_test(conditional_term-bv2_nested
	"valid all c:bv[2] ((c = {0}:bv[2] ? {3}:bv[2] : (c = {1}:bv[2] ? {2}:bv[2] : c)) >= {2}:bv[2] || c = {2}:bv[2] || c = {3}:bv[2])"
	"%1: T" REQUIRES bv)
add_repl_test(conditional_term-bv2_nested_hand
	"valid all c:bv[2] (((c = {0}:bv[2] && {3}:bv[2] >= {2}:bv[2]) || (c != {0}:bv[2] && ((c = {1}:bv[2] && {2}:bv[2] >= {2}:bv[2]) || (c != {1}:bv[2] && c >= {2}:bv[2])))) || c = {2}:bv[2] || c = {3}:bv[2])"
	"%1: T" REQUIRES bv)
add_repl_test(conditional_term-nested_condition_is_conditional
	"valid all c:bv[2] (((c = {0}:bv[2] ? {1}:bv[2] : c) = {1}:bv[2] ? {2}:bv[2] : {3}:bv[2]) != {0}:bv[2])"
	"%1: T" REQUIRES bv)
add_repl_test(conditional_term-two_conditionals_one_atom
	"overflow off. valid all a:bv[2] all b:bv[2] ((a = 0 ? b : a) + (b = 0 ? a : b) >= (bv[3]) a)"
	"%1: T" REQUIRES bv)
add_repl_test(conditional_term-call_argument
	"overflow off. f(x:bv[2]) := x + {1}:bv[2]. sat f((a:bv[2] = {3}:bv[2] ? a : {0}:bv[2])) = {4}:bv[3] && a = {3}:bv[2]"
	"%1: T" REQUIRES bv)
add_repl_test(conditional_term-function_by_cases
	"f(x:bv[2]) := (x = {0}:bv[2] ? {1}:bv[2] : x). valid all c:bv[2] f(c) != {0}:bv[2]"
	"%1: T" REQUIRES bv)
add_repl_test(conditional_term-function_by_cases_off
	"overflow off. f(x:bv[2]) := (x = {0}:bv[2] ? {1}:bv[2] : x). valid all c:bv[2] f(c) != {0}:bv[2]"
	"%1: T" REQUIRES bv)
# One type for both branches (owner: a function returns one type)
add_repl_test(conditional_term-branches_differ_in_width_off
	"overflow off. sat (a:bv[2] = 0 ? a : a + {1}:bv[2]) = w"
	"have widths 3 and 2" ${_err} REQUIRES bv)
add_repl_test(conditional_term-branches_differ_in_width_no_other_off
	"overflow off. sat (a:bv[2] = 0 ? a : a + {1}:bv[2]) = 0"
	"have widths 2 and 3" ${_err} REQUIRES bv)
add_repl_test(conditional_term-branches_of_two_types
	"sat (c:sbf = 0 ? x:bv[8] : y:sbf) = w"
	"expected :bv\\[8\\], found :sbf" ${_err} REQUIRES bv)
add_repl_test(conditional_term-branches_of_two_types_no_other
	"sat (c:sbf = 0 ? x:bv[8] : y:sbf) = 0"
	"expected :bv\\[8\\], found :sbf" ${_err} REQUIRES bv)
# The condition is a formula of any type
add_repl_test(conditional_term-condition_of_another_type
	"sat (x:bv[8] > {5}:bv[8] ? y:sbf : y') = 0 && x = {7}:bv[8] && y = 1"
	"%1: F" REQUIRES bv)
add_repl_test(conditional_term-condition_of_another_type_t
	"sat (x:bv[8] > {5}:bv[8] ? y:sbf : y') = 0 && x = {7}:bv[8] && y = 0"
	"%1: T" REQUIRES bv)
add_repl_test(conditional_term-mixed_parameter_types
	"f(x:bv[8], y:sbf) := (x > {5}:bv[8] ? y : y'). sat f({7}:bv[8], {a}:sbf) = {a}:sbf"
	"%1: T" REQUIRES bv)
add_repl_test(conditional_term-mixed_parameter_types_listed
	"f(x:bv[8], y:sbf) := (x > {5}:bv[8] ? y : y'). defs"
	"f[(]x:bv\\[8\\], y:sbf[)] := .*result type sbf" REQUIRES bv)
# Where it may stand
add_repl_test(conditional_term-under_term_quantifier
	"sat (fex x:sbf (x = 0 ? x : y:sbf)) = 0"
	"stands under fall or fex" ${_err} REQUIRES bv)
add_repl_test(conditional_term-term_command_refused
	"n (x:sbf = 0 ? y:sbf : z:sbf)"
	"has a value only inside a formula" ${_err} REQUIRES bv)
# a `:` without a space before it is a type annotation
add_repl_test(conditional_term-typed_branch_annotation
	"sat (c:sbf = 0 ? y:sbf : z) = w"
	"%1: T" REQUIRES bv)
# branches that read as formulas make the formula conditional
add_repl_test(conditional_term-formula_reading_wins
	"n (x:sbf = 0 ? p(x) : q(x))"
	"%1: [(]x != 0 [|][|] p[(]x[)][)] && [(]x = 0 [|][|] q[(]x[)][)]" REQUIRES bv)
add_repl_test(conditional_term-shift_amount_by_cases
	"overflow off. sat (bv[4]) ({1}:bv[2] << (c:bv[1] = 0 ? {1} : {2})) = {4}:bv[4] && c = {1}:bv[1]"
	"%1: T" REQUIRES bv)
add_repl_test(conditional_term-temporal_condition
	"sat G (o1[t]:bv[2] = (i1[t]:bv[2] = 0 ? {1}:bv[2] : i1[t]))"
	"%1: T" REQUIRES bv)
add_repl_test(conditional_term-cast_operand
	"overflow off. sat (bv[2]) (a:bv[2] = 0 ? {3}:bv[3] : a + a) = {2}:bv[2] && a = {1}:bv[2]"
	"%1: T" REQUIRES bv)
add_repl_test(conditional_term-in_tau_constant
	"sat { all x:sbf ((x = 0 ? x : 0) = 0) }:tau = 1"
	"%1: T" REQUIRES bv)
