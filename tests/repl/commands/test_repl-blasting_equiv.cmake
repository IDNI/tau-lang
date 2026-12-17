# Predicate blasting through the REPL. Each case leaves one variable free,
# so normalize hands its quantifier block to the blaster: a closed scope
# would go to the solver first. compare_blasting.sh compares the blasted
# residual with the formula, decided with blasting off, at every value of
# that variable.

include(add_blasting_test)

# one operation and a constant; an equation that holds x once as a summand
# defines it (x + 3 = y is x = y - 3), so the definitional elimination is
# off for these, or it would eliminate x before the blaster sees the block
add_blasting_equiv_test(blasting_equiv-add y 3
	"ex x:bv[3] (x + { 3 }:bv[3] = y:bv[3] && x < { 4 }:bv[3])"
	NO_DEFINITIONAL_ELIMINATION)
add_blasting_equiv_test(blasting_equiv-sub y 3
	"ex x:bv[3] (x - { 3 }:bv[3] = y:bv[3] && x < { 4 }:bv[3])"
	NO_DEFINITIONAL_ELIMINATION)
add_blasting_equiv_test(blasting_equiv-sub_from_constant y 3
	"ex x:bv[3] ({ 2 }:bv[3] - x = y:bv[3] && x < { 3 }:bv[3])"
	NO_DEFINITIONAL_ELIMINATION)
add_blasting_equiv_test(blasting_equiv-mul y 3
	"ex x:bv[3] (x * { 2 }:bv[3] = y:bv[3])")
add_blasting_equiv_test(blasting_equiv-div y 3
	"ex x:bv[3] (x / { 3 }:bv[3] = y:bv[3])")
add_blasting_equiv_test(blasting_equiv-mod y 3
	"ex x:bv[3] (x % { 3 }:bv[3] = y:bv[3])")
add_blasting_equiv_test(blasting_equiv-shl y 3
	"ex x:bv[3] (x << { 1 }:bv[3] = y:bv[3])")
add_blasting_equiv_test(blasting_equiv-shr y 3
	"ex x:bv[3] (x >> { 1 }:bv[3] = y:bv[3])")
add_blasting_equiv_test(blasting_equiv-min y 3
	"ex x:bv[3] (min(x, { 5 }:bv[3]) = y:bv[3])")
add_blasting_equiv_test(blasting_equiv-max y 3
	"ex x:bv[3] (max(x, { 5 }:bv[3]) = y:bv[3])")

# the all-ones constant, which the hooks spell 1
add_blasting_equiv_test(blasting_equiv-mul_all_ones y 3
	"ex x:bv[3] (x * { 7 }:bv[3] = y:bv[3] && x < { 2 }:bv[3])")
add_blasting_equiv_test(blasting_equiv-div_all_ones y 3
	"ex x:bv[3] (x / { 7 }:bv[3] = y:bv[3])")
add_blasting_equiv_test(blasting_equiv-mod_all_ones y 3
	"ex x:bv[3] (x % { 7 }:bv[3] = y:bv[3])")

# a shift by the width shifts every bit out
add_blasting_equiv_test(blasting_equiv-shl_past_width y 3
	"ex x:bv[3] (x << { 3 }:bv[3] = y:bv[3] && x > { 0 }:bv[3])")

# casts both ways, and arithmetic under a cast
add_blasting_equiv_test(blasting_equiv-narrowing_cast y 2
	"ex x:bv[3] ((bv[2]) x = y:bv[2] && x > { 5 }:bv[3])")
add_blasting_equiv_test(blasting_equiv-widening_cast y 4
	"ex x:bv[2] ((bv[4]) x = y:bv[4])")
add_blasting_equiv_test(blasting_equiv-cast_over_add y 2
	"ex x:bv[3] ((bv[2]) (x + { 1 }:bv[3]) = y:bv[2] && x < { 2 }:bv[3])")

# orderings against the free variable
add_blasting_equiv_test(blasting_equiv-lt y 3
	"ex x:bv[3] (x < y:bv[3] && x > { 2 }:bv[3])")
add_blasting_equiv_test(blasting_equiv-lteq y 3
	"ex x:bv[3] (x <= y:bv[3] && x > { 2 }:bv[3])"
	NO_QUANTIFIER)
add_blasting_equiv_test(blasting_equiv-gt y 3
	"ex x:bv[3] (x > y:bv[3] && x < { 3 }:bv[3])")
add_blasting_equiv_test(blasting_equiv-gteq y 3
	"ex x:bv[3] (x >= y:bv[3] && x < { 3 }:bv[3])"
	NO_QUANTIFIER)
add_blasting_equiv_test(blasting_equiv-nlt y 3
	"ex x:bv[3] (x !< y:bv[3] && x < { 3 }:bv[3])"
	NO_QUANTIFIER)
add_blasting_equiv_test(blasting_equiv-ngt y 3
	"ex x:bv[3] (x !> y:bv[3] && x > { 4 }:bv[3])"
	NO_QUANTIFIER)
add_blasting_equiv_test(blasting_equiv-nlteq y 3
	"ex x:bv[3] (x !<= y:bv[3] && x < { 3 }:bv[3])")
add_blasting_equiv_test(blasting_equiv-ngteq y 3
	"ex x:bv[3] (x !>= y:bv[3] && x > { 4 }:bv[3])")
add_blasting_equiv_test(blasting_equiv-interval y 3
	"ex x:bv[3] ({ 2 }:bv[3] <= x + { 1 }:bv[3] <= y:bv[3] && x < { 3 }:bv[3])")

# compositions
add_blasting_equiv_test(blasting_equiv-add_then_shr y 3
	"ex x:bv[3] ((x + { 3 }:bv[3]) >> { 1 }:bv[3] = y:bv[3] && x < { 3 }:bv[3])")
add_blasting_equiv_test(blasting_equiv-mul_then_mod y 3
	"ex x:bv[3] ((x * { 3 }:bv[3]) % { 3 }:bv[3] = y:bv[3] && x < { 3 }:bv[3])")
add_blasting_equiv_test(blasting_equiv-and_then_add y 3
	"ex x:bv[3] ((x & { 6 }:bv[3]) + { 1 }:bv[3] = y:bv[3])")
add_blasting_equiv_test(blasting_equiv-add_under_lt y 3
	"ex x:bv[3] (x + { 2 }:bv[3] < y:bv[3] && x > { 3 }:bv[3])")
add_blasting_equiv_test(blasting_equiv-mul_under_neq y 3
	"ex x:bv[3] (x * { 2 }:bv[3] != y:bv[3] && x < { 1 }:bv[3])")
add_blasting_equiv_test(blasting_equiv-min_max_nested y 4
	"ex x:bv[4] (max(min(x, { 9 }:bv[4]), { 3 }:bv[4]) = y:bv[4])")
add_blasting_equiv_test(blasting_equiv-shl_then_mod y 4
	"ex x:bv[4] ((x << { 2 }:bv[4]) % { 6 }:bv[4] = y:bv[4])")

# several bound variables and universal blocks
add_blasting_equiv_test(blasting_equiv-two_bound y 3
	"ex x:bv[3] ex z:bv[3] (x + z = y:bv[3] && x < z && z < { 3 }:bv[3])")
add_blasting_equiv_test(blasting_equiv-definition_chain y 4
	"ex a:bv[4] ex b:bv[4] (a > { 0 }:bv[4] && a < { 4 }:bv[4] && b = a * { 3 }:bv[4] && b + a = y:bv[4])")
add_blasting_equiv_test(blasting_equiv-universal y 3
	"all x:bv[3] (x * { 2 }:bv[3] != y:bv[3])")
add_blasting_equiv_test(blasting_equiv-universal_or y 3
	"all x:bv[3] (x < y:bv[3] || x * { 2 }:bv[3] != { 4 }:bv[3])"
	NO_QUANTIFIER)
