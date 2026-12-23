#
# Quantifier elimination over qlt, the dense order of the rationals, when
# the bounds of the variable are other variables: the contradictions the
# bounds show between themselves, a variable pinned between two equal
# bounds, and the bounds beside an excluded point.
#

include(add_repl_test)

# x would lie at or above a and strictly on one side of it.
add_repl_test(qlt_elimination-weak_and_strict_bound_at_one_variable
	"qelim ex x:qlt (a:qlt <= x && x < a)" "%[0-9]+: F[\r\n]" NO_TRACE)
add_repl_test(qlt_elimination-equal_and_above
	"qelim ex x:qlt (x = a:qlt && x > a)" "%[0-9]+: F[\r\n]" NO_TRACE)
add_repl_test(qlt_elimination-equal_and_below
	"qelim ex x:qlt (x = a:qlt && x < a)" "%[0-9]+: F[\r\n]" NO_TRACE)
add_repl_test(qlt_elimination-pinned_and_excluded
	"qelim ex x:qlt (a:qlt <= x && x <= a && x != a)" "%[0-9]+: F[\r\n]" NO_TRACE)
# A negated equation excludes one point, and a lower bound alone leaves
# infinitely many.
add_repl_test(qlt_elimination-negated_equation_beside_a_lower_bound
	"qelim ex x:qlt (!(x = a:qlt) && x > b:qlt)" "%[0-9]+: T[\r\n]" NO_TRACE)

# a <= x <= a pins x to a, whatever else bounds x.
add_repl_test(qlt_elimination-pinned_beside_another_upper_bound
	"valid all a, b ((ex x:qlt (a:qlt <= x && x <= a && x <= b:qlt)) <-> a <= b)"
	"%[0-9]+: T[\r\n]" NO_TRACE)
add_repl_test(qlt_elimination-pinned_beside_a_constant_bound
	"valid all a ((ex x:qlt (a:qlt <= x && x <= a && x < {5}:qlt)) <-> a < {5}:qlt)"
	"%[0-9]+: T[\r\n]" NO_TRACE)

# One closed lower bound a, two upper bounds and an excluded point: the
# interval is not empty when a is below both (strictly below the strict
# one), and it holds more than a when a is strictly below both; with a
# alone left, a must not be the excluded point.
add_repl_test(qlt_elimination-single_closed_lower_bound_with_an_exclusion
	"valid all a, b, c, f ((ex x:qlt (a:qlt <= x && x <= b:qlt && x < f:qlt && x != c:qlt)) <-> (a <= b && a < f && ((a < b && a < f) || a != c)))"
	"%[0-9]+: T[\r\n]" NO_TRACE)
# The fail pattern reads the line of the answer only: the browser REPL suite
# matches the whole terminal, where the command, with its `ex `, is echoed.
add_repl_test(qlt_elimination-single_closed_lower_bound_residual_has_no_binder
	"qelim ex x:qlt (a:qlt <= x && x <= b:qlt && x < f:qlt && x != c:qlt)"
	"%[0-9]+: " NO_TRACE FAIL_REGEX "%[0-9]+: [^\r\n]*ex |Error")
# The mirror: one closed upper bound b beside a strict and a weak lower one.
add_repl_test(qlt_elimination-single_closed_upper_bound_beside_a_strict_lower_bound
	"valid all a, b, c, e ((ex x:qlt (a:qlt < x && e:qlt <= x && x <= b:qlt && x != c:qlt)) <-> (a < b && e <= b && ((a < b && e < b) || b != c)))"
	"%[0-9]+: T[\r\n]" NO_TRACE)
# Every lower bound strict: the interval is open below, so it is empty or
# infinite, and the excluded point does not matter.
add_repl_test(qlt_elimination-open_below_with_two_upper_bounds
	"valid all a, b, c, d ((ex x:qlt (a:qlt < x && x < b:qlt && x < c:qlt && x != d:qlt)) <-> (a < b && a < c))"
	"%[0-9]+: T[\r\n]" NO_TRACE)

# Several closed bounds on both sides beside an excluded point, which neither
# Fourier-Motzkin nor the cells read, are eliminated by test points: the
# interval holds infinitely many points when every lower bound lies strictly
# below every upper one, and otherwise only the greatest lower bound, which
# then must lie below every upper bound and not be the excluded 1.
add_repl_test(qlt_elimination-closed_bounds_on_both_sides_with_an_exclusion
	"valid all a, b, c, d ((ex x:qlt (a:qlt <= x && b:qlt <= x && x <= c:qlt && x <= d:qlt && x != {1}:qlt)) <-> ((a < c && a < d && b < c && b < d) || (b <= a && a <= c && a <= d && a != {1}:qlt) || (a <= b && b <= c && b <= d && b != {1}:qlt)))"
	"%[0-9]+: T[\r\n]" NO_TRACE)
add_repl_test(qlt_elimination-closed_bounds_on_both_sides_residual_has_no_binder
	"qelim ex x:qlt (a:qlt <= x && b:qlt <= x && x <= c:qlt && x <= d:qlt && x != {1}:qlt)"
	"%[0-9]+: " NO_TRACE FAIL_REGEX "%[0-9]+: [^\r\n]*ex |Error")
# Control: without the excluded point Fourier-Motzkin answers.
add_repl_test(qlt_elimination-closed_bounds_on_both_sides_without_an_exclusion
	"valid all a, b, c, d ((ex x:qlt (a:qlt <= x && b:qlt <= x && x <= c:qlt && x <= d:qlt)) <-> (a <= c && a <= d && b <= c && b <= d))"
	"%[0-9]+: T[\r\n]" NO_TRACE)

# One other free variable y, on which the truth of the body depends: the
# residual is the set of points y may take, as runs of cells, here two runs
# with closed ends and a single point beside a run.
add_repl_test(qlt_elimination-runs_with_closed_ends
	"valid all y ((ex x:qlt ((x = y:qlt || x > {3}:qlt) && (y <= {1}:qlt || y >= {2}:qlt))) <-> (y <= {1}:qlt || y >= {2}:qlt))"
	"%[0-9]+: T[\r\n]" NO_TRACE)
add_repl_test(qlt_elimination-run_of_a_single_point
	"qelim ex x:qlt ((x = y:qlt || x > {3}:qlt) && (y = {1}:qlt || y > {2}:qlt))"
	"%[0-9]+: (y = \\{ 1 \\}:qlt \\|\\| \\{ 2 \\}:qlt < y|\\{ 2 \\}:qlt < y \\|\\| y = \\{ 1 \\}:qlt)[\r\n]"
	NO_TRACE)

# A body whose atoms all bound x on one side is monotone in x: `ex` holds
# below (or above) every bound, `all` fails above (or below) them. Decided
# without ordering the bounds; eleven pairs took minutes when every point
# order of the 22 bounds was enumerated.
add_repl_test(qlt_elimination-one_sided_upper_bounds_eleven_pairs
	"normalize ex x:qlt (x<a1:qlt || x<b1:qlt) && (x<a2:qlt || x<b2:qlt) && (x<a3:qlt || x<b3:qlt) && (x<a4:qlt || x<b4:qlt) && (x<a5:qlt || x<b5:qlt) && (x<a6:qlt || x<b6:qlt) && (x<a7:qlt || x<b7:qlt) && (x<a8:qlt || x<b8:qlt) && (x<a9:qlt || x<b9:qlt) && (x<a10:qlt || x<b10:qlt) && (x<a11:qlt || x<b11:qlt)"
	"%1: T[\r\n]" TIMEOUT 30)
add_repl_test(qlt_elimination-one_sided_upper_bounds_universal
	"normalize all x:qlt (x<a1:qlt || x<b1:qlt) && (x<a2:qlt || x<b2:qlt)"
	"%1: F[\r\n]")
add_repl_test(qlt_elimination-one_sided_lower_bounds
	"normalize ex x:qlt (x>a1:qlt || x>=b1:qlt) && (a2:qlt < x)"
	"%1: T[\r\n]")
# control: bounds on both sides still depend on the bounds
add_repl_test(qlt_elimination-two_sided_bounds_not_one_sided
	"normalize all x:qlt (x<a1:qlt || x>b1:qlt)"
	"%1: b1:qlt < a1[\r\n]")

# A disjunction of equations: `w = x` alone satisfies it. Reading `w = x` as
# `w + x = 0`, which only a Boolean algebra has, answered `z = 3` and F.
add_repl_test(qlt_elimination-disjunction_of_equations
	"qelim ex w:qlt (w = x || (w != 0 && z = {3}:qlt))" "%[0-9]+: T[\r\n]" NO_TRACE)
add_repl_test(qlt_elimination-disjunction_of_an_equation_and_a_bound
	"qelim ex w:qlt (w = x || (w < x && z = {3}:qlt))" "%[0-9]+: T[\r\n]" NO_TRACE)
add_repl_test(qlt_elimination-disjunction_of_equations_two_variables
	"qelim ex x:qlt ex w:qlt ex y:qlt (x = w || x = y || (y = w && y = {1/2}:qlt))"
	"%[0-9]+: T[\r\n]" NO_TRACE)
# The same under `all`: no x differs from every y.
add_repl_test(qlt_elimination-conjunction_of_negated_equations_under_all
	"qelim ex x:qlt all y:qlt ex z:qlt (x != y && y != z)" "%[0-9]+: F[\r\n]" NO_TRACE)
# Beside a bitvector variable in the same block.
add_repl_test(qlt_elimination-disjunction_of_equations_beside_a_bitvector
	"qelim all w:qlt ex x:qlt ex b:bv[1] ((w = x && b = 0) || (w = x && b = {1}:bv[1]))"
	"%[0-9]+: T[\r\n]" NO_TRACE)
