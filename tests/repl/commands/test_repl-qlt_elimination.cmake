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
	"valid (ex x:qlt (a:qlt <= x && x <= a && x <= b:qlt)) <-> a <= b"
	"%[0-9]+: T[\r\n]" NO_TRACE)
add_repl_test(qlt_elimination-pinned_beside_a_constant_bound
	"valid (ex x:qlt (a:qlt <= x && x <= a && x < {5}:qlt)) <-> a < {5}:qlt"
	"%[0-9]+: T[\r\n]" NO_TRACE)

# One closed lower bound a, two upper bounds and an excluded point: the
# interval is not empty when a is below both (strictly below the strict
# one), and it holds more than a when a is strictly below both; with a
# alone left, a must not be the excluded point.
add_repl_test(qlt_elimination-single_closed_lower_bound_with_an_exclusion
	"valid (ex x:qlt (a:qlt <= x && x <= b:qlt && x < f:qlt && x != c:qlt)) <-> (a <= b && a < f && ((a < b && a < f) || a != c))"
	"%[0-9]+: T[\r\n]" NO_TRACE)
# The fail pattern reads the line of the answer only: the browser REPL suite
# matches the whole terminal, where the command, with its `ex `, is echoed.
add_repl_test(qlt_elimination-single_closed_lower_bound_residual_has_no_binder
	"qelim ex x:qlt (a:qlt <= x && x <= b:qlt && x < f:qlt && x != c:qlt)"
	"%[0-9]+: " NO_TRACE FAIL_REGEX "%[0-9]+: [^\r\n]*ex |Error")
# The mirror: one closed upper bound b beside a strict and a weak lower one.
add_repl_test(qlt_elimination-single_closed_upper_bound_beside_a_strict_lower_bound
	"valid (ex x:qlt (a:qlt < x && e:qlt <= x && x <= b:qlt && x != c:qlt)) <-> (a < b && e <= b && ((a < b && e < b) || b != c))"
	"%[0-9]+: T[\r\n]" NO_TRACE)
# Every lower bound strict: the interval is open below, so it is empty or
# infinite, and the excluded point does not matter.
add_repl_test(qlt_elimination-open_below_with_two_upper_bounds
	"valid (ex x:qlt (a:qlt < x && x < b:qlt && x < c:qlt && x != d:qlt)) <-> (a < b && a < c)"
	"%[0-9]+: T[\r\n]" NO_TRACE)

# Several closed bounds on both sides beside an excluded point, which neither
# Fourier-Motzkin nor the cells read, are eliminated by test points: the
# interval holds infinitely many points when every lower bound lies strictly
# below every upper one, and otherwise only the greatest lower bound, which
# then must lie below every upper bound and not be the excluded 1.
add_repl_test(qlt_elimination-closed_bounds_on_both_sides_with_an_exclusion
	"valid (ex x:qlt (a:qlt <= x && b:qlt <= x && x <= c:qlt && x <= d:qlt && x != {1}:qlt)) <-> ((a < c && a < d && b < c && b < d) || (b <= a && a <= c && a <= d && a != {1}:qlt) || (a <= b && b <= c && b <= d && b != {1}:qlt))"
	"%[0-9]+: T[\r\n]" NO_TRACE)
add_repl_test(qlt_elimination-closed_bounds_on_both_sides_residual_has_no_binder
	"qelim ex x:qlt (a:qlt <= x && b:qlt <= x && x <= c:qlt && x <= d:qlt && x != {1}:qlt)"
	"%[0-9]+: " NO_TRACE FAIL_REGEX "%[0-9]+: [^\r\n]*ex |Error")
# Control: without the excluded point Fourier-Motzkin answers.
add_repl_test(qlt_elimination-closed_bounds_on_both_sides_without_an_exclusion
	"valid (ex x:qlt (a:qlt <= x && b:qlt <= x && x <= c:qlt && x <= d:qlt)) <-> (a <= c && a <= d && b <= c && b <= d)"
	"%[0-9]+: T[\r\n]" NO_TRACE)

# One other free variable y, on which the truth of the body depends: the
# residual is the set of points y may take, as runs of cells, here two runs
# with closed ends and a single point beside a run.
add_repl_test(qlt_elimination-runs_with_closed_ends
	"valid (ex x:qlt ((x = y:qlt || x > {3}:qlt) && (y <= {1}:qlt || y >= {2}:qlt))) <-> (y <= {1}:qlt || y >= {2}:qlt)"
	"%[0-9]+: T[\r\n]" NO_TRACE)
add_repl_test(qlt_elimination-run_of_a_single_point
	"qelim ex x:qlt ((x = y:qlt || x > {3}:qlt) && (y = {1}:qlt || y > {2}:qlt))"
	"%[0-9]+: (y = \\{ 1 \\}:qlt \\|\\| \\{ 2 \\}:qlt < y|\\{ 2 \\}:qlt < y \\|\\| y = \\{ 1 \\}:qlt)[\r\n]"
	NO_TRACE)
