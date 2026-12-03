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
	"%1: F[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-sbf_atom_else
	"sat (c:sbf = 0 ? x:sbf : y:sbf) = z && c = 0 && y != z"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-sbf_truth_table
	"valid all c:sbf all x:sbf all y:sbf ((c = 0 ? x : y) = x || c != 0)"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-bv2_value
	"valid all c:bv[2] ((c = {0}:bv[2] ? {1}:bv[2] : c) != {0}:bv[2])"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-bv2_negated_atom
	"valid all c:bv[2] !((c = {0}:bv[2] ? {1}:bv[2] : c) = {0}:bv[2])"
	"%1: T[\r\n]" REQUIRES bv)
# the same verdict as the hand-written case split below
add_repl_test(conditional_term-bv2_nested
	"valid all c:bv[2] ((c = {0}:bv[2] ? {3}:bv[2] : (c = {1}:bv[2] ? {2}:bv[2] : c)) >= {2}:bv[2] || c = {2}:bv[2] || c = {3}:bv[2])"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-bv2_nested_hand
	"valid all c:bv[2] (((c = {0}:bv[2] && {3}:bv[2] >= {2}:bv[2]) || (c != {0}:bv[2] && ((c = {1}:bv[2] && {2}:bv[2] >= {2}:bv[2]) || (c != {1}:bv[2] && c >= {2}:bv[2])))) || c = {2}:bv[2] || c = {3}:bv[2])"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-nested_condition_is_conditional
	"valid all c:bv[2] (((c = {0}:bv[2] ? {1}:bv[2] : c) = {1}:bv[2] ? {2}:bv[2] : {3}:bv[2]) != {0}:bv[2])"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-two_conditionals_one_atom
	"overflow off. valid all a:bv[2] all b:bv[2] ((a = 0 ? b : a) + (b = 0 ? a : b) >= (bv[3]) a)"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-call_argument
	"overflow off. f(x:bv[2]) := x + {1}:bv[2]. sat f((a:bv[2] = {3}:bv[2] ? a : {0}:bv[2])) = {4}:bv[3] && a = {3}:bv[2]"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-function_by_cases
	"f(x:bv[2]) := (x = {0}:bv[2] ? {1}:bv[2] : x). valid all c:bv[2] f(c) != {0}:bv[2]"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-function_by_cases_off
	"overflow off. f(x:bv[2]) := (x = {0}:bv[2] ? {1}:bv[2] : x). valid all c:bv[2] f(c) != {0}:bv[2]"
	"%1: T[\r\n]" REQUIRES bv)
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
	"%1: F[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-condition_of_another_type_t
	"sat (x:bv[8] > {5}:bv[8] ? y:sbf : y') = 0 && x = {7}:bv[8] && y = 0"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-mixed_parameter_types
	"f(x:bv[8], y:sbf) := (x > {5}:bv[8] ? y : y'). sat f({7}:bv[8], {a}:sbf) = {a}:sbf"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-mixed_parameter_types_listed
	"f(x:bv[8], y:sbf) := (x > {5}:bv[8] ? y : y'). defs"
	"Definitions:[\r\n]+ +\\[1\\] f[(]x:bv\\[8\\], y:sbf[)] := [^\r\n]*result type sbf" REQUIRES bv)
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
	"%1: T[\r\n]" REQUIRES bv)
# branches that read as formulas make the formula conditional
add_repl_test(conditional_term-formula_reading_wins
	"n (x:sbf = 0 ? p(x) : q(x))"
	"%1: [(]x != 0 [|][|] p[(]x[)][)] && [(]x = 0 [|][|] q[(]x[)][)][\r\n]" REQUIRES bv)
add_repl_test(conditional_term-shift_amount_by_cases
	"overflow off. sat (bv[4]) ({1}:bv[2] << (c:bv[1] = 0 ? {1} : {2})) = {4}:bv[4] && c = {1}:bv[1]"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-temporal_condition
	"sat G (o1[t]:bv[2] = (i1[t]:bv[2] = 0 ? {1}:bv[2] : i1[t]))"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-cast_operand
	"overflow off. sat (bv[2]) (a:bv[2] = 0 ? {3}:bv[3] : a + a) = {2}:bv[2] && a = {1}:bv[2]"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-in_tau_constant
	"sat { all x:sbf ((x = 0 ? x : 0) = 0) }:tau = 1"
	"%1: T[\r\n]" REQUIRES bv)
# A function body may be a Boolean combination of formulas in which a
# term stands where a formula is expected (a value, under conditions)
add_repl_test(conditional_term-guarded_body
	"f(x:bv[2]) := (x = {0}:bv[2] && {1}:bv[2]) || (x != {0}:bv[2] && x). valid all c:bv[2] f(c) != {0}:bv[2]"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-guarded_same_as_conditional
	"f(x:bv[2]) := (x = {0}:bv[2] && {1}:bv[2]) || (x != {0}:bv[2] && x). g(x:bv[2]) := (x = {0}:bv[2] ? {1}:bv[2] : x). valid all c:bv[2] f(c) = g(c)"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-gap_answers_false
	"f(x:bv[2]) := (x = {0}:bv[2] && {1}:bv[2]). sat f({1}:bv[2]) = {1}:bv[2]"
	"%1: F[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-gap_negation_true
	"f(x:bv[2]) := (x = {0}:bv[2] && {1}:bv[2]). valid !(f({1}:bv[2]) = {1}:bv[2])"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-gap_warning
	"f(x:bv[2]) := (x = {0}:bv[2] && {1}:bv[2])"
	"f has no value when !\\(x = [{] 0 [}]:bv\\[2\\]\\)" REQUIRES bv)
# Two values: the first written that has a value is taken (owner: deterministic)
add_repl_test(conditional_term-overlap_first_written
	"f(x:bv[2]) := (x = {0}:bv[2] && {1}:bv[2]) || (x < {2}:bv[2] && {2}:bv[2]) || (x >= {2}:bv[2] && x). sat f({0}:bv[2]) = {2}:bv[2]"
	"%1: F[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-overlap_first_written_t
	"f(x:bv[2]) := (x = {0}:bv[2] && {1}:bv[2]) || (x < {2}:bv[2] && {2}:bv[2]) || (x >= {2}:bv[2] && x). sat f({0}:bv[2]) = {1}:bv[2]"
	"%1: T[\r\n]" REQUIRES bv)
# the same body with the two cases swapped answers by the other value
add_repl_test(conditional_term-overlap_swapped
	"f(x:bv[2]) := (x < {2}:bv[2] && {2}:bv[2]) || (x = {0}:bv[2] && {1}:bv[2]) || (x >= {2}:bv[2] && x). sat f({0}:bv[2]) = {2}:bv[2]"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-overlap_warning
	"f(x:bv[2]) := (x = {0}:bv[2] && {1}:bv[2]) || (x < {2}:bv[2] && {2}:bv[2]) || (x >= {2}:bv[2] && x)"
	"f has two values [{] 1 [}]:bv\\[2\\] and [{] 2 [}]:bv\\[2\\] when .*the first written, [{] 1 [}]:bv\\[2\\], is used" REQUIRES bv)
add_repl_test(conditional_term-overlap_equal_terms_no_warning
	"f(x:bv[2]) := (x = {0}:bv[2] && {1}:bv[2]) || (x < {2}:bv[2] && {1}:bv[2]) || (x >= {2}:bv[2] && x)"
	"\\[1\\] f" FAIL_REGEX "has two values|has no value|may have|Error" REQUIRES bv)
add_repl_test(conditional_term-infeasible_overlap_no_warning
	"f(x:bv[2]) := (x = {0}:bv[2] && {1}:bv[2]) || (x = {1}:bv[2] && {2}:bv[2]) || (x != {0}:bv[2] && x != {1}:bv[2] && x)"
	"\\[1\\] f" FAIL_REGEX "has two values|has no value|may have|Error" REQUIRES bv)
add_repl_test(conditional_term-infeasible_paths_no_warning
	"f(x:bv[2]) := (x < {1}:bv[2] && {0}:bv[2]) || (!(x = {0}:bv[2]) && {1}:bv[2])"
	"\\[1\\] f" FAIL_REGEX "has two values|has no value|may have|Error" REQUIRES bv)
add_repl_test(conditional_term-mixed_type_conditions
	"f(x:bv[8], y:sbf) := (x > {5}:bv[8] && y) || (x <= {5}:bv[8] && y'). sat f({3}:bv[8], {a}:sbf) = {a}:sbf'"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-leaf_of_second_type
	"f(x:bv[8], y:sbf) := (x > {5}:bv[8] && x) || (x <= {5}:bv[8] && y)"
	"expected :bv\\[8\\], found :sbf" ${_err} REQUIRES bv)
add_repl_test(conditional_term-arith_leaf_off
	"overflow off. f(x:bv[2]) := (x = {0}:bv[2] && x + {1}:bv[2]) || (x != {0}:bv[2] && (bv[3]) (x * {1}:bv[2])). sat f({3}:bv[2]) = {3}:bv[3]"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-leaf_of_second_width_off
	"overflow off. f(x:bv[2]) := (x = {0}:bv[2] && x + {1}:bv[2]) || (x != {0}:bv[2] && x * {1}:bv[2])"
	"have widths 3 and 4" ${_err} REQUIRES bv)
add_repl_test(conditional_term-negated_leaf_refused
	"f(x:bv[2]) := (x = {0}:bv[2] && !x) || (x != {0}:bv[2] && x)"
	"a value under a negation" ${_err} REQUIRES bv)
add_repl_test(conditional_term-conjunction_of_leaves_refused
	"f(x:bv[2]) := (x = {0}:bv[2] && {1}:bv[2] && {1}:bv[2]) || (x != {0}:bv[2] && x)"
	"two values joined by &&" ${_err} REQUIRES bv)
add_repl_test(conditional_term-conditions_only_case_refused
	"f(x:bv[2]) := (x = {0}:bv[2] && {1}:bv[2]) || x != {0}:bv[2]"
	"a case made of conditions only" ${_err} REQUIRES bv)
add_repl_test(conditional_term-nested_conditional_combination
	"f(x:bv[2], y:bv[2]) := (x = {0}:bv[2] || y = {0}:bv[2]) ? {0}:bv[2] : x. valid all a:bv[2] all b:bv[2] (f(a, b) = {0}:bv[2] <-> (a = {0}:bv[2] || b = {0}:bv[2]))"
	"%1: T[\r\n]" REQUIRES bv)
# The choice is a function of the text: the same with renamed parameters
# and after unrelated definitions
add_repl_test(conditional_term-renamed_parameters
	"f(u:bv[2]) := (u = {0}:bv[2] && {1}:bv[2]) || (u < {2}:bv[2] && {2}:bv[2]) || (u >= {2}:bv[2] && u). n f({0}:bv[2]) = w"
	"%1: w = [{] 1 [}]:bv\\[2\\][\r\n]" REQUIRES bv)
add_repl_test(conditional_term-renamed_parameters_x
	"f(x:bv[2]) := (x = {0}:bv[2] && {1}:bv[2]) || (x < {2}:bv[2] && {2}:bv[2]) || (x >= {2}:bv[2] && x). n f({0}:bv[2]) = w"
	"%1: w = [{] 1 [}]:bv\\[2\\][\r\n]" REQUIRES bv)
add_repl_test(conditional_term-loaded_second
	"g(z:sbf) := z'. n g({a}:sbf) = 0. f(x:bv[2]) := (x = {0}:bv[2] && {1}:bv[2]) || (x < {2}:bv[2] && {2}:bv[2]) || (x >= {2}:bv[2] && x). n f({0}:bv[2]) = w"
	"%2: w = [{] 1 [}]:bv\\[2\\][\r\n]" REQUIRES bv)
# Rows of the acceptance table of runs/codex/design/cbf_design_2.md
add_repl_test(conditional_term-astra_82_first_written
	"f() := {3}:bv[2] || {1}:bv[2]. sat f() = {1}:bv[2]"
	"%1: F[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-astra_83
	"f() := {2}:bv[2] || {1}:bv[2]. sat f() != {2}:bv[2]"
	"%1: F[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-astra_85
	"f(x:bv[2]) := x || {0}:bv[2]. sat f({2}:bv[2]) = {0}:bv[2]"
	"%1: F[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-astra_86
	"f(x:bv[2]) := (x <= {1}:bv[2] && {3}:bv[2]) || (x >= {1}:bv[2] && {1}:bv[2]). sat f({1}:bv[2]) = {1}:bv[2]"
	"%1: F[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-astra_87
	"f(x:bv[2]) := (x = {0}:bv[2] && {0}:bv[2]) || (x != {0}:bv[2] && {2}:bv[2]) || {1}:bv[2]. sat f({2}:bv[2]) = {1}:bv[2]"
	"%1: F[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-astra_88_undefined_first_skipped
	"overflow off. f(d:bv[2]) := {2}:bv[2] / d || {0}:bv[2]. sat f({1}:bv[2]) = {0}:bv[2]"
	"%1: F[\r\n]" REQUIRES bv)
# a first value without a value (a zero divisor) gives way to the next
add_repl_test(conditional_term-astra_88b_undefined_first_at_zero
	"overflow off. f(d:bv[2]) := {2}:bv[2] / d || {0}:bv[2]. sat f({0}:bv[2]) = {0}:bv[2]"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-astra_90
	"f() := {2}:bv[2] || {1}:bv[2]. valid !(f() = {1}:bv[2])"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-astra_91
	"f() := {2}:bv[2] || {1}:bv[2]. h(x:bv[2]) := x'. sat h(f()) = {2}:bv[2]"
	"%1: F[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-astra_92
	"g() := {2}:bv[2] || {1}:bv[2]. h() := (g() = {2}:bv[2] && {3}:bv[2]) || {0}:bv[2]. sat h() = {0}:bv[2]"
	"%1: F[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-astra_93_fex
	"f(x:bv[2]) := {2}:bv[2] || {1}:bv[2]. sat (fex x:bv[2] f(x)) != {2}:bv[2]"
	"%1: F[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-astra_nested_choice
	"overflow off. g() := {0}:bv[2] || {1}:bv[2]. h() := {2}:bv[2] / g() || {3}:bv[2]. sat h() = {3}:bv[2]"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-astra_101_case_split
	"r(x:bv[2]) := (x = {0}:bv[2] ? ({2}:bv[2] || {1}:bv[2]) : ({1}:bv[2] || {2}:bv[2])). valid all x:bv[2] ((x = {0}:bv[2] && r(x) = {2}:bv[2]) || (x != {0}:bv[2] && r(x) = {1}:bv[2]))"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-astra_99_rename
	"pick(a:bv[2], z:bv[2]) := z || a. sat pick({1}:bv[2], {2}:bv[2]) = {2}:bv[2]"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-astra_99_rename_b
	"pick(z:bv[2], a:bv[2]) := a || z. sat pick({1}:bv[2], {2}:bv[2]) = {2}:bv[2]"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-astra_98_order_a
	"f() := {2}:bv[2] || {1}:bv[2]. g() := {1}:bv[2] || {2}:bv[2]. sat f() = {2}:bv[2] && g() = {1}:bv[2]"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-astra_98_order_b
	"g() := {1}:bv[2] || {2}:bv[2]. f() := {2}:bv[2] || {1}:bv[2]. sat f() = {2}:bv[2] && g() = {1}:bv[2]"
	"%1: T[\r\n]" REQUIRES bv)
# reordering the conditions does not change the value
add_repl_test(conditional_term-astra_reorder_conditions
	"f(x:bv[2]) := (x != {0}:bv[2] && x) || (x = {0}:bv[2] && {1}:bv[2]). g(x:bv[2]) := (x = {0}:bv[2] && {1}:bv[2]) || (x != {0}:bv[2] && x). valid all c:bv[2] f(c) = g(c)"
	"%1: T[\r\n]" REQUIRES bv)
# a stored body by cases used by later commands (the specifications built
# from the session bring it back), with its normal form
add_repl_test(conditional_term-stored_body_by_cases_used_later
	"r(x:bv[2]) := x = {0}:bv[2] ? {2}:bv[2] || {1}:bv[2] : {1}:bv[2] || {2}:bv[2]. n r(a:bv[2]) = w. sat r({0}:bv[2]) = {2}:bv[2]"
	"%1: w = [{] 2 [}]:bv\\[2\\] && a = 0 [|][|] a != 0 && w = [{] 1 [}]:bv\\[2\\].*%2: T[\r\n]" REQUIRES bv)

# ---- review of e2f07c5b4 (runs/codex/review-functions-eliminated.md) ----
# a guard without a value is false: the function has no value there
add_repl_test(conditional_term-guard_without_a_value
	"overflow off. f() := (0:bv[1]/0 != 0 && 0:bv[1]). sat f() = 0"
	"%1: F[\r\n]" REQUIRES bv)
add_repl_test(conditional_term-guard_without_a_value_negated
	"overflow off. f() := (0:bv[1]/0 != 0 && 0:bv[1]). valid !(f() = 0)"
	"%1: T[\r\n]" REQUIRES bv)
# a replacement does not cross a term quantifier: the call under fex is
# its own occurrence (and a call by cases there is refused). The design's
# answer is F: f(1) has no value, so the join over x has none and the atom
# is false. The refusal stays until joins and meets over a call by cases
# are implemented (report, Q9).
add_repl_test(conditional_term-call_under_fex_is_its_own
	"overflow off. f(x:bv[1]) := x = 0 && 0:bv[1]. sat f(x)' != (fex x:bv[1] f(x))"
	"stands under fall or fex" ${_err} REQUIRES bv)
# a written `a = b || a != b` with no value is false
add_repl_test(conditional_term-written_tie_without_a_value
	"overflow off. sat (({1}:bv[2]/0 = {1}:bv[2] || {1}:bv[2]/0 != {1}:bv[2]) ? {1}:bv[2] : {2}:bv[2]) = {1}:bv[2]"
	"%1: F[\r\n]" REQUIRES bv)
# every pair of values is checked: x and 1 agree where x = 1, 2 does not
add_repl_test(conditional_term-overlap_with_a_third_value
	"f(x:bv[2]) := (x = {1}:bv[2] && x) || (x = {1}:bv[2] && {1}:bv[2]) || (x = {1}:bv[2] && {2}:bv[2])"
	"f has two values x and [{] 2 [}]:bv\\[2\\]" REQUIRES bv)
