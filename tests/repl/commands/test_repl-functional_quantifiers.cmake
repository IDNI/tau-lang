#
# fex / fall: functional quantifiers
#
# GitHub #149: a fex/fall is evaluated before any substitution can cross its
# binder, so neither a Boole decomposition nor a quantifier elimination
# substitutes into its body through a binder of the same name.
#

include(add_repl_test)

# explicit witnesses: fall b (a | b) is a
add_repl_test(functional_quantifiers-solve_fall_witness
	"solve b = 1 && (fall b (a | b)) != 1" "a := \\{ F \\}:tau")
add_repl_test(functional_quantifiers-sat_fall_same_name
	"sat ex a, b (b = 1 && (fall b (a | b)) != 1)" ": T")

# the free y outside fall y is not substituted into its body
add_repl_test(functional_quantifiers-valid_fall_same_name
	"valid all x, y (((fall y (x | y)) & y) = x & y)" ": T")

# cofactor identities: fex x f = f[x:=0] | f[x:=1], fall x f = f[x:=0] & f[x:=1]
add_repl_test(functional_quantifiers-cofactor_fex
	"valid all y ((fex x (x & y)) = y)" ": T")
add_repl_test(functional_quantifiers-cofactor_fall
	"valid all y ((fall x (x | y)) = y)" ": T")
add_repl_test(functional_quantifiers-cofactor_fex_ite
	"valid all a, b ((fex x (x & a | x' & b)) = a | b)" ": T")
add_repl_test(functional_quantifiers-cofactor_fall_ite
	"valid all a, b ((fall x (x & a | x' & b)) = a & b)" ": T")

# nested shadowing: the inner binder hides the outer one
add_repl_test(functional_quantifiers-nested_fex_fex
	"valid all y ((fex x (fex x (x & y))) = y)" ": T")
add_repl_test(functional_quantifiers-nested_fex_fall
	"valid all y ((fex x (fall x (x | y))) = y)" ": T")
add_repl_test(functional_quantifiers-nested_fex_fall_distinct
	"valid (fex x (fall y (x | y'))) = 1" ": T")

# renamed binders denote the same function
add_repl_test(functional_quantifiers-renamed_fex
	"valid all y ((fex p (p & y)) = (fex q (q & y)))" ": T")
add_repl_test(functional_quantifiers-renamed_fall
	"valid all y ((fall p (p | y)) = (fall q (q | y)))" ": T")

# logical binders around functional binders of the same name
add_repl_test(functional_quantifiers-mixed_all_fex
	"valid all x (all y ((fex y (x & y)) & y) = x & y)" ": T")
add_repl_test(functional_quantifiers-mixed_normalize_ex_fex
	"normalize ex x ((fex x (x' & a)) & x) != 0" ": a != 0")
add_repl_test(functional_quantifiers-mixed_qelim_ex_fex
	"qelim ex a (b = 0 && (fex b (a & b)) != 0)" ": b = 0")
add_repl_test(functional_quantifiers-mixed_qelim_ex_fall
	"qelim ex y ((fall y (x | y)) & y) = 0" ": T")

# Bitvector arithmetic under fex: x = 3 is a witness, since adding x to every
# 2-bit y gives every 2-bit value, whose join is 3. Predicate blasting
# (preprocessing) answered F: it took x + y out of the binder, where y is
# free. Neither setting may answer F. Until fex over arithmetic is decided,
# both answer UNKNOWN.
foreach(_pre false true)
	add_repl_test(functional_quantifiers-bv_sum_under_fex-preprocessing_${_pre}
		"valid ex x:bv[2] ((fex y:bv[2] (x + y)) = x)" "UNKNOWN|%[0-9]+: T"
		FLAGS -c false --preprocessing ${_pre} --bv-widening false NO_TRACE
		FAIL_REGEX "%[0-9]+: F" REQUIRES bv)
endforeach()
# x + 1 reads no bound variable, and blasting it answered F as well.
add_repl_test(functional_quantifiers-bv_sum_beside_bound_variable
	"valid all x:bv[2] ((fex y:bv[2] (y & (x + 1))) = x + 1)" "UNKNOWN|%[0-9]+: T"
	FLAGS -c false --preprocessing true --bv-widening false NO_TRACE
	FAIL_REGEX "%[0-9]+: F" REQUIRES bv)

# false validity controls
add_repl_test(functional_quantifiers-invalid_fex
	"valid all y ((fex x (x & y)) = 0)" ": F")
add_repl_test(functional_quantifiers-invalid_fall
	"valid all y ((fall x (x | y)) = 1)" ": F")

# closed constants
add_repl_test(functional_quantifiers-closed_fex
	"valid (fex p p) = 1" ": T")
add_repl_test(functional_quantifiers-closed_fall
	"valid (fall p p) = 0" ": T")
add_repl_test(functional_quantifiers-closed_fex_fall
	"valid (fex x fall y (x | y)) = 1" ": T")

# A fex or fall is a value of its body's type, so it can be an operand of
# arithmetic, on either side. Type inference used to leave it untyped and
# refused it as the left operand: "The type :untyped has no arithmetic
# operations".
add_repl_test(functional_quantifiers-fex_left_of_addition
	"valid all x:bv[2] ((fex y:bv[2] (y & x)) + 1 = x + 1)" ": T"
	FLAGS -c false NO_TRACE REQUIRES bv)
add_repl_test(functional_quantifiers-fall_left_of_subtraction
	"valid all x:bv[4] ((fall y:bv[4] (y | x)) - { 3 }:bv[4] = x - { 3 }:bv[4])" ": T"
	FLAGS -c false NO_TRACE REQUIRES bv)
add_repl_test(functional_quantifiers-fex_right_of_addition
	"valid all x:bv[2] (1 + (fex y:bv[2] (y & x)) = x + 1)" ": T"
	FLAGS -c false NO_TRACE REQUIRES bv)
add_repl_test(functional_quantifiers-fex_left_of_addition_false
	"valid all x:bv[2] ((fex y:bv[2] (y & x)) + 1 = x)" ": F"
	FLAGS -c false NO_TRACE REQUIRES bv)

# the t of a stream offset is not taken for a binder named t
add_repl_test(functional_quantifiers-offset_not_renamed
	"normalize (fex t (o1[t] & t)) = 0 && o2[t] = 0"
	"always \\(o1\\[t\\]:tau = 0 && o2\\[t\\]:tau = 0\\)")

# n and mnf expand fex and fall before their passes read one as an atom, which
# would replace it through the binder of another.
add_repl_test(functional_quantifiers-n_term_atom_under_binder
	"n (fex z:sbf (fex y:sbf z)) | (fex y:sbf z:sbf)" ": 1")
add_repl_test(functional_quantifiers-mnf_term_atom_under_binder
	"mnf (fex z:sbf (fex y:sbf z)) | (fex y:sbf z:sbf)" ": 1")
add_repl_test(functional_quantifiers-mnf_term_fall_atom_under_binder
	"mnf (fall z:sbf (fall y:sbf z)) & (fall y:sbf z:sbf)" ": 0")
add_repl_test(functional_quantifiers-mnf_assumption_under_binder
	"mnf all y:sbf (y != 0 -> y <= (fall y:sbf (x:sbf & y)))" ": all (b1:sbf b1|b2:sbf b2) = 0")
add_repl_test(functional_quantifiers-n_assumption_under_binder
	"n all y:sbf (y != 0 -> y <= (fall y:sbf (x:sbf & y)))" ": F")
add_repl_test(functional_quantifiers-n_fex_from_definition
	"f(z) := fex y:sbf (y & z). n f(x:sbf) & x'" ": 0")
# A body the expansion must keep gets a binder apart from the outer quantifier.
add_repl_test(functional_quantifiers-mnf_kept_binder_renamed
	"mnf all y:bv[4] (y != 0 -> y <= (fall y:bv[4] (x:bv[4] + y)))"
	"fall [a-z]+[0-9]+(:bv\\[4\\])? " NO_FAIL_REGEX REQUIRES bv)
