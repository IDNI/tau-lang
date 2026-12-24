#
# lgrs command
#

include(add_repl_test)

# issue-60: `lgrs` shared solve_cmd's defect -- lgrs_cmd also passed the
# grammar nonterminal from get_type_and_arg to print_solver_cmd_solution as if
# it were a BA type id, so any lgrs whose answer is the constant 0 or 1 threw
# `ba_types::type_tree: invalid ba_type_id`.
#
# It was additionally unreachable in Debug: api<node>::lgrs indexed the wff
# (`tau::get(eq)[0]` / `[1]`) instead of the bf_eq when screening the equation
# for non-Boolean operations. A wff wrapping a bf_eq has a single child, so
# `[1]` tripped the `c != nullptr` assert in tree<node>::child_tree. Release
# only survived it because the assert compiles out.

add_repl_test(lgrs_cmd-sbf_zero "lgrs x:sbf = 0" "x := \\{ 0 \\}:sbf")

# two variables: both are reported, and the second side of the equation is
# what the fixed non-Boolean screen actually looks at
add_repl_test(lgrs_cmd-sbf_two_vars "lgrs x:sbf | y:sbf = 0"
	"x := \\{ 0 \\}:sbf")

# untyped falls back to node::ba::default_type(), which is `tau`
add_repl_test(lgrs_cmd-untyped_zero "lgrs x = 0" "x := \\{ F \\}:tau")

# the non-Boolean screen is what was indexing the wrong node, so pin the
# rejection it guards. This case needs NO_FAIL_REGEX, because the expected
# output itself contains "Error".
add_repl_test(lgrs_cmd-non_boolean
	"lgrs x:bv[16] + y:bv[16] = { 0 }:bv[16]"
	"Found non-Boolean operation in equation" NO_FAIL_REGEX)

# lgrs takes an equation: a term argument is rejected instead of the whole
# line being stored as a term (`lgrs x` used to print `%1: lgrsx`)
add_repl_test(lgrs_cmd-term_rejected "lgrs x"
	"lgrs needs a formula, such as an equation, and `x` is a term; for example: lgrs x = 0"
	NO_FAIL_REGEX)

# x | {a} = 0 has no solution in sbf, since {a} is not 0
add_repl_test(lgrs_cmd-no_solution "lgrs x:sbf | {a}:sbf = 0" "no solution" NO_FAIL_REGEX)

# a conjunction of equations and a disequation are no single equation: the
# refusal names what lgrs takes
set(_lgrs_shape_fail "Invalid argument|solution|Assert|assert|Segmentation|terminate called|core dumped")
add_repl_test(lgrs_cmd-conjunction_refused "lgrs x:sbf = 0 && y:sbf = 0"
	"lgrs takes one equation between Boolean terms" NO_TRACE
	FAIL_REGEX "${_lgrs_shape_fail}")
add_repl_test(lgrs_cmd-disequation_refused "lgrs x:sbf != 0"
	"lgrs takes one equation between Boolean terms" NO_TRACE
	FAIL_REGEX "${_lgrs_shape_fail}")

# Here c=0 solves the equation. The right side changes with c, so a
# reproductive solution for a polynomial with fixed coefficients is unsafe.
add_repl_test(lgrs_cmd-refuses_dependent_coefficient
	"lgrs <:c>:tau = { G (o1[t]:bv[1] = 0 && <:c>:tau != 0) }:tau"
	"lgrs needs fixed coefficients" FAIL_REGEX ":=|no solution"
	FLAGS --benchmarks=false NO_TRACE REQUIRES bv)
