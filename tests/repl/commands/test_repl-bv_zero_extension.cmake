# To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#
# An equation whose sides are zero-extensions from one narrower width is
# decided at that width: zero-extension commutes with ^, & and | and with a
# logical right shift by a constant, and is injective. The cost of a
# quantified question grows steeply with the width, so redundant casts to
# 19 bits made a Gray-code question over 11-bit variables as slow as a
# native 19-bit one. The answers do not change: a constant that does not fit
# the narrow width keeps the equation at the wide one.
#

include(add_repl_test)

set(_zext_fail "ssertion|terminate called|Segmentation|Aborted|dumped|UNKNOWN|limit reached")

# Every value is the Gray code of some value: T, at the cost of 11 bits.
add_repl_test(bv_zero_extension-gray_code_through_casts
	"normalize all y:bv[11] ex x:bv[11] (((bv[19]) x ^ (((bv[19]) x) >> {1}:bv[19])) = (bv[19]) y)"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "%1: F|${_zext_fail}"
	TIMEOUT 30 REQUIRES bv)
# control: the same question without casts
add_repl_test(bv_zero_extension-gray_code_without_casts
	"normalize all y:bv[11] ex x:bv[11] ((x ^ (x >> {1}:bv[11])) = y)"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "%1: F|${_zext_fail}"
	TIMEOUT 30 REQUIRES bv)
# control: a constant above the narrow width is not a zero-extension, so no
# x gives y = x ^ 16: F
add_repl_test(bv_zero_extension-constant_above_the_narrow_width
	"normalize all y:bv[4] ex x:bv[4] (((bv[8]) x ^ {16}:bv[8]) = (bv[8]) y)"
	"%1: F[\r\n]" NO_TRACE
	FAIL_REGEX "%1: T|${_zext_fail}"
	REQUIRES bv)
# control: a constant that fits is read at the narrow width: x & 5 = y has a
# solution for y = 5 but not for y = 2
add_repl_test(bv_zero_extension-constant_within_the_narrow_width
	"normalize all y:bv[4] ex x:bv[4] (((bv[8]) x & {5}:bv[8]) = (bv[8]) y)"
	"%1: F[\r\n]" NO_TRACE
	FAIL_REGEX "%1: T|${_zext_fail}"
	REQUIRES bv)
add_repl_test(bv_zero_extension-constant_within_the_narrow_width_exists
	"normalize ex x:bv[4] ex y:bv[4] (((bv[8]) x & {5}:bv[8]) = (bv[8]) y && y = {5}:bv[4])"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "%1: F|${_zext_fail}"
	REQUIRES bv)
# control: a shift by more than the narrow width leaves 0, at either width:
# x >> 9 = y holds only for y = 0
add_repl_test(bv_zero_extension-shift_past_the_narrow_width
	"normalize all y:bv[4] ex x:bv[4] ((((bv[8]) x) >> {9}:bv[8]) = (bv[8]) y)"
	"%1: F[\r\n]" NO_TRACE
	FAIL_REGEX "%1: T|${_zext_fail}"
	REQUIRES bv)
add_repl_test(bv_zero_extension-shift_past_the_narrow_width_gives_zero
	"normalize ex x:bv[4] ((((bv[8]) x) >> {9}:bv[8]) = {0}:bv[8])"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "%1: F|${_zext_fail}"
	REQUIRES bv)
