# To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#
# A bitvector existential that a sum determines (`t1 + x + t2 = s` holds x once
# with coefficient 1 or -1, so x = s - t1 - t2 in Z/2^w) is eliminated before
# the case split, as one set equal to a value is. Without it the binders of
# `all x1 ex x2 ... ex xn (x1 + ... + xn = 0)` reach the solver, and its time
# grows with n (about a second at n = 48 on an optimized build); with it the
# block is one round of the elimination. The verdicts are the ones the solver
# gave.
#

include(add_repl_test)

set(_defelim_sum_fail "ssertion|terminate called|Segmentation|Aborted|dumped|UNKNOWN|limit reached")

# Sets <out> to `all x1:bv[8] ex x2:bv[8] ... ex x<n>:bv[8] (x1 + ... + x<n> = {0}:bv[8])`.
function(defelim_sum_chain out n)
	set(_binders "all x1:bv[8]")
	set(_sum "x1")
	foreach(_i RANGE 2 ${n})
		string(APPEND _binders " ex x${_i}:bv[8]")
		string(APPEND _sum " + x${_i}")
	endforeach()
	set(${out} "${_binders} (${_sum} = {0}:bv[8])" PARENT_SCOPE)
endfunction()

# The last existential of the sum is 0 minus the others: T at every length.
# 96 words took seconds before the sum defined its variables.
defelim_sum_chain(_chain96 96)
add_repl_test(bv_defelim_sum-chain_96 "valid ${_chain96}"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "%1: F|${_defelim_sum_fail}"
	TIMEOUT 60 REQUIRES bv)

# control: a short sum keeps its answer
defelim_sum_chain(_chain3 3)
add_repl_test(bv_defelim_sum-chain_3 "valid ${_chain3}"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "%1: F|${_defelim_sum_fail}"
	TIMEOUT 60 REQUIRES bv)

# control: b has coefficient 2, no unit, so a + 2b = 0 fails for a = 1 and
# the quantifier must stay
add_repl_test(bv_defelim_sum-even_coefficient_control
	"valid all a:bv[8] ex b:bv[8] (a + b + b = {0}:bv[8])"
	"%1: F[\r\n]" NO_TRACE
	FAIL_REGEX "%1: T|${_defelim_sum_fail}"
	TIMEOUT 60 REQUIRES bv)

# control: b + b = 2 has the solution b = 1, which the sum does not define
add_repl_test(bv_defelim_sum-even_coefficient_solvable
	"valid ex b:bv[8] (b + b = {2}:bv[8])"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "%1: F|${_defelim_sum_fail}"
	TIMEOUT 60 REQUIRES bv)
