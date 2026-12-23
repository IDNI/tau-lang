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
# A bare 0 under a cast takes the cast's width (README: 0 is a cast operand):
# x extended to 8 bits is 0 only for x = 0, so the formula is satisfiable.
add_repl_test(bv_zero_extension-cast_of_a_bare_zero
	"sat (bv[8]) 0 = (bv[8]) <:x>:bv[4]"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "%1: F|Incompatible|found :untyped"
	REQUIRES bv)
# A bare 1 is the top of its width, which a cast does not give it:
# `(bv[8]) 1` must say the width of its 1.
add_repl_test(bv_zero_extension-cast_of_a_bare_one_needs_a_width
	"sat (bv[8]) 1 = (bv[8]) x:bv[4]"
	"Incompatible type information in 1" NO_TRACE
	FAIL_REGEX "%1: [TF]"
	REQUIRES bv)
# A constant with no annotation in a cast operand takes the type of the
# operand's other leaves (README: an operand is typed on its own), as a bare
# 0 or 1 there does: x + 1 = 0 at 8 bits for x = 255.
add_repl_test(bv_zero_extension-cast_operand_types_its_constant
	"sat ex x:bv[8] ((bv[17]) (x + {1}) = {0}:bv[17])"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "%1: F|Incompatible|found :untyped|${_zext_fail}"
	REQUIRES bv)
# the Gray-code question with the shift count unannotated in the operand
add_repl_test(bv_zero_extension-gray_code_cast_of_an_unannotated_shift
	"normalize all y:bv[8] ex x:bv[8] ((bv[17]) (x ^ (x >> {1})) = (bv[17]) y)"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "%1: F|Incompatible|found :untyped|${_zext_fail}"
	TIMEOUT 30 REQUIRES bv)
# the constant is read at the operand's width, not the cast's: 300 does not
# fit 4 bits
add_repl_test(bv_zero_extension-cast_operand_constant_outside_its_width
	"sat ex x:bv[4] ((bv[16]) (x + {300}) = {0}:bv[16])"
	"Unable to parse [{] 300 [}] as a constant of type bv\\[4\\]" NO_TRACE
	FAIL_REGEX "%1: [TF]|${_zext_fail}"
	REQUIRES bv)
