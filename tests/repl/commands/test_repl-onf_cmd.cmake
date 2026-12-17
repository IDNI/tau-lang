
#
# onf command: the result holds for the values the formula holds for
#

# The bounds of the order normal form are inclusions of the Boolean algebra.
# bv reads `<=` as the order of numbers, so there the inclusion is written
# `a & b' = 0`: `x & {1} = 0` holds for 0 and 2 of bv[2], while the interval
# `{0} <= x <= {2}` of numbers holds for 1 as well.
add_repl_test(onf_cmd-bv_upper_bound_excludes
	"onf x x & {1}:bv[2] = 0. inst %1 [x / {1}:bv[2]]"
	"%2[^:]*: F" NO_TRACE REQUIRES bv
	FAIL_REGEX "%2[^:]*: T|Error|%1[^\r\n]*<=")
add_repl_test(onf_cmd-bv_upper_bound_admits
	"onf x x & {1}:bv[2] = 0. inst %1 [x / {2}:bv[2]]"
	"%2[^:]*: T" NO_TRACE REQUIRES bv
	FAIL_REGEX "%2[^:]*: F|Error|%1[^\r\n]*<=")
# the disequation is the negation of the inclusions
add_repl_test(onf_cmd-bv_disequation
	"onf x x & {1}:bv[2] != 0. inst %1 [x / {1}:bv[2]]"
	"%2[^:]*: T" NO_TRACE REQUIRES bv
	FAIL_REGEX "%2[^:]*: F|Error|%1[^\r\n]*<=")
# a symbolic bound
add_repl_test(onf_cmd-bv_symbolic_bound
	"onf x x:bv[2] & y = 0. inst %1 [x / {1}:bv[2], y / {1}:bv[2]]"
	"%2[^:]*: F" NO_TRACE REQUIRES bv
	FAIL_REGEX "%2[^:]*: T|Error|%1[^\r\n]*<=")
