cmake_minimum_required(VERSION 3.22.1 FATAL_ERROR)

# onf x rewrites an equation f(x) = 0 to the two inclusions f(0) <= x and
# x <= f(1)' of the Boolean algebra, and a disequation to the negations of
# the two. It built them as `<=` atoms, and in a type with an order of its own
# `<=` is that order, not inclusion: bv compares unsigned numbers. So
#
#   onf x xy:bv[2]=0      printed  x <= y'
#
# and for x = y = {1}:bv[2] the input is false (1 & 1 = 1) while the result is
# true (1 <= 2). onf now writes an inclusion a <= b as the equation a & b' = 0,
# the form `<=` always had in the types where it is inclusion (sbf, tau).
#
# A case checks the meaning: `valid (input) <-> %1` over the stored result,
# which keeps its types.

include(add_repl_test)

# The default fail pattern (an error, or a report printed red), and the words
# of a crash, an assertion or an undecided answer.
set(_onf_fail "${TAU_REPL_DEFAULT_FAIL_REGEX}|[Aa]ssert|Aborted|Segmentation|core dumped|UNKNOWN")

# --- bv: the result has the meaning of the input (F before the fix).
add_repl_test(onf_inclusion-bv_equation
	"onf x xy:bv[2]=0. n (xy:bv[2]=0) <-> %1" "%2: T[\r\n]"
	FAIL_REGEX "${_onf_fail}")
add_repl_test(onf_inclusion-bv_disequation
	"onf x x:bv[2] & {1}:bv[2] != 0. n (x:bv[2] & {1}:bv[2] != 0) <-> %1"
	"%2: T[\r\n]" FAIL_REGEX "${_onf_fail}")
# both bounds, with a variable on either side.
add_repl_test(onf_inclusion-bv_both_bounds
	"onf x x:bv[4] | y = z. valid all x, y, z ((x:bv[4] | y = z) <-> ((y:bv[4] z' | y' z)x' = 0 && x:bv[4] z' = 0))"
	"%2: T[\r\n]" FAIL_REGEX "${_onf_fail}")
# x = y = {1}:bv[2]: 1 & 1 is not 0, and 1 <= 2 as numbers.
add_repl_test(onf_inclusion-bv_equation_false_instance
	"onf x x:bv[2] & y = 0. inst %1 [x / {1}:bv[2], y / {1}:bv[2]]"
	"%2: F[\r\n]" FAIL_REGEX "${_onf_fail}")

# x & {1} = 0 holds for 0 and 2 of bv[2], while the interval {0} <= x <= {2}
# of numbers holds for 1 as well; no `<=` is printed.
add_repl_test(onf_inclusion-bv_upper_bound_excludes
	"onf x x & {1}:bv[2] = 0. inst %1 [x / {1}:bv[2]]"
	"%2[^:]*: F" NO_TRACE REQUIRES bv
	FAIL_REGEX "%2[^:]*: T|Error|%1[^\r\n]*<=")
add_repl_test(onf_inclusion-bv_upper_bound_admits
	"onf x x & {1}:bv[2] = 0. inst %1 [x / {2}:bv[2]]"
	"%2[^:]*: T" NO_TRACE REQUIRES bv
	FAIL_REGEX "%2[^:]*: F|Error|%1[^\r\n]*<=")
add_repl_test(onf_inclusion-bv_disequation_instance
	"onf x x & {1}:bv[2] != 0. inst %1 [x / {1}:bv[2]]"
	"%2[^:]*: T" NO_TRACE REQUIRES bv
	FAIL_REGEX "%2[^:]*: F|Error|%1[^\r\n]*<=")

# --- controls: the same command where `<=` is inclusion or the two coincide.
# In bv[1] the order and inclusion are the same relation.
add_repl_test(onf_inclusion-control_bv1
	"onf x xy:bv[1]=0. n (xy:bv[1]=0) <-> %1" "%2: T[\r\n]"
	FAIL_REGEX "${_onf_fail}")
add_repl_test(onf_inclusion-control_sbf
	"onf x x:sbf | y = z. valid all x, y, z ((x:sbf | y = z) <-> ((y:sbf z' | y' z)x' = 0 && x:sbf z' = 0))"
	"%2: T[\r\n]" FAIL_REGEX "${_onf_fail}")
add_repl_test(onf_inclusion-control_sbf_disequation
	"onf x x:sbf != y. valid all x, y ((x:sbf != y) <-> (y:sbf x' != 0 || x:sbf y' != 0))"
	"%1: (y:sbf x' != 0 [|][|] x:sbf y' != 0|x:sbf y' != 0 [|][|] y:sbf x' != 0)[\r\n].*%2: T[\r\n]"
	FAIL_REGEX "${_onf_fail}")
