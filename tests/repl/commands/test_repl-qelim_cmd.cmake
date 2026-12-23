#
# qelim command
#

include(add_repl_test)

add_repl_test(qelim_cmd-form "qelim T" ": T")
add_repl_test(qelim_cmd-abs_mem "T. qelim %1" "%1[^:]*: T.*%[0-9]+[^:]*: T")
add_repl_test(qelim_cmd-rel_mem "T. qelim %-0" "%1[^:]*: T.*%[0-9]+[^:]*: T")

add_repl_test(qelim_cmd-form_1 "qelim all x ex y x=y" ": T")

# qelim takes a formula: a term argument is rejected instead of the whole line
# being stored as a term (`qelim x` used to print `%1: qelimx`)
add_repl_test(qelim_cmd-term_rejected "qelim x" "Invalid formula" NO_FAIL_REGEX)

# GitHub #149: a fall binder does not capture the free y beside it.
add_repl_test(qelim_cmd-fall_binder_not_captured
	"qelim ((fall y (x | y)) & y) = 0" ": (xy|yx) = 0")

# a variable after a nested conjunction ending in a typed constant keeps its
# separator, so the printed formula parses back
add_repl_test(printer-variable_after_typed_constant
	"qelim x:sbf > (x' & {a}:sbf)" "\\}:sbf x' = 0" NO_TRACE)

# block-max-rounds has no effect: the elimination has no rounds to count.
add_repl_test(qelim_cmd-block_max_rounds_no_effect
	"set block-max-rounds 1. qelim ex x:sbf (x a:sbf = 0 && x b:sbf != 0)"
	"%1: a:sbf' b != 0[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|no convergence|limit of")
# two blocks, which took two rounds: x = 0 is a witness
add_repl_test(qelim_cmd-block_max_rounds_no_effect_on_nested_blocks
	"set block-max-rounds 1. qelim ex x:sbf (x a:sbf = 0 && all y:sbf (x y = 0 || y != 0))"
	"%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|no convergence|limit of")
# a closed quantifier over a fex or fall of arithmetic is decided whole
add_repl_test(qelim_cmd-closed_fall_over_a_sum
	"qelim ex b (fall x (x + b:bv[8])) != 0" "%1: F[\r\n]" NO_TRACE)
# ... beside a part that keeps its free variable
add_repl_test(qelim_cmd-closed_fex_beside_an_open_part
	"n (ex b (fex x (x + b:bv[4])) != 0) && y:bv[4] = {3}:bv[4]"
	"%1: y = \\{ 3 \\}:bv\\[4\\][\r\n]" NO_TRACE)

# Step 2b squeezes at most block-squeeze-cap (64) disjuncts: 18 conjuncts of
# two disjuncts would squeeze into 2^18 eliminations, while the general
# elimination answers at once (x = 0 is a witness).
add_repl_test(qelim_cmd-squeeze_cap_bounds_step_2b
	"qelim ex x:sbf ((x a1:sbf = 0 || x' b1:sbf = 0) && (x a2:sbf = 0 || x' b2:sbf = 0) && (x a3:sbf = 0 || x' b3:sbf = 0) && (x a4:sbf = 0 || x' b4:sbf = 0) && (x a5:sbf = 0 || x' b5:sbf = 0) && (x a6:sbf = 0 || x' b6:sbf = 0) && (x a7:sbf = 0 || x' b7:sbf = 0) && (x a8:sbf = 0 || x' b8:sbf = 0) && (x a9:sbf = 0 || x' b9:sbf = 0) && (x a10:sbf = 0 || x' b10:sbf = 0) && (x a11:sbf = 0 || x' b11:sbf = 0) && (x a12:sbf = 0 || x' b12:sbf = 0) && (x a13:sbf = 0 || x' b13:sbf = 0) && (x a14:sbf = 0 || x' b14:sbf = 0) && (x a15:sbf = 0 || x' b15:sbf = 0) && (x a16:sbf = 0 || x' b16:sbf = 0) && (x a17:sbf = 0 || x' b17:sbf = 0) && (x a18:sbf = 0 || x' b18:sbf = 0))"
	"%1: T[\r\n]" TIMEOUT 60)

# An atom without the block variable does not keep step 2a from
# distributing the block: one clause per conjunct, not their DNF.
add_repl_test(qelim_cmd-block_free_atom_keeps_step_2a
	"qelim ex x:sbf ((a1:sbf = 0 || x b1:sbf != c1:sbf) && (a2:sbf = 0 || x b2:sbf != c2:sbf) && (a3:sbf = 0 || x b3:sbf != c3:sbf))"
	"%1: [(][^()]+[)] && [(][^()]+[)] && [(][^()]+[)][\r\n]")

# A quantifier the elimination keeps stays in the result, and a warning names
# it with the reason, so the result is not read as quantifier-free. This bv
# scope is the one print_binder_names-qelim_past_a_free_name keeps.
add_repl_test(qelim_cmd-kept_quantifier_is_named
	"qelim ex x:bv[1] x<b2147483647"
	"kept a quantifier, as [^\r\n]*: ex b2147483648[^\r\n]*[\r\n].*%1: ex b2147483648"
	REQUIRES bv)
# control: a quantifier the elimination removes gives no such warning
add_repl_test(qelim_cmd-eliminated_quantifier_no_warning
	"qelim ex x:sbf (x a:sbf = 0 && x b:sbf != 0)" "%1: a:sbf' b != 0[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|kept a quantifier")

# Six variables over one bit: every condition is an equation, and joining the
# alternatives nested below the disjunctions built 47 million unions before one
# was dropped. At most three are not implied by another.
add_repl_test(qelim_cmd-one_bit_alternatives_nested
	"n ex x1:bv[1] ex x2:bv[1] ex x3:bv[1] ex x4:bv[1] ex x5:bv[1] ex x6:bv[1] (x1:bv[1]' = x2:bv[1] && ((x3:bv[1] = 0 || x1:bv[1] = 1 || (x4:bv[1] = 1 || x4:bv[1]' = x5:bv[1]' || x6:bv[1] = 1) && (x4:bv[1] = 0 || x4:bv[1]' = x5:bv[1]' || x6:bv[1] = 1) && (x4:bv[1] = 0 || x6:bv[1] = 0 || x4:bv[1]' = x5:bv[1]') && (x6:bv[1] = 0 || x4:bv[1] = 1 || x4:bv[1]' = x5:bv[1]')) && (x3:bv[1] = 1 || x1:bv[1] = 0 || (x4:bv[1] = 1 || x4:bv[1]' = x5:bv[1]' || x6:bv[1] = 1) && (x4:bv[1] = 0 || x4:bv[1]' = x5:bv[1]' || x6:bv[1] = 1) && (x4:bv[1] = 0 || x6:bv[1] = 0 || x4:bv[1]' = x5:bv[1]') && (x6:bv[1] = 0 || x4:bv[1] = 1 || x4:bv[1]' = x5:bv[1]')) && (x1:bv[1] = 0 || x3:bv[1] = 0 || (x4:bv[1] = 1 || x4:bv[1]' = x5:bv[1]' || x6:bv[1] = 1) && (x4:bv[1] = 0 || x4:bv[1]' = x5:bv[1]' || x6:bv[1] = 1) && (x4:bv[1] = 0 || x6:bv[1] = 0 || x4:bv[1]' = x5:bv[1]') && (x6:bv[1] = 0 || x4:bv[1] = 1 || x4:bv[1]' = x5:bv[1]')) && (x3:bv[1] = 1 || x1:bv[1] = 1 || (x4:bv[1] = 1 || x4:bv[1]' = x5:bv[1]' || x6:bv[1] = 1) && (x4:bv[1] = 0 || x4:bv[1]' = x5:bv[1]' || x6:bv[1] = 1) && (x4:bv[1] = 0 || x6:bv[1] = 0 || x4:bv[1]' = x5:bv[1]') && (x6:bv[1] = 0 || x4:bv[1] = 1 || x4:bv[1]' = x5:bv[1]')) || (x3:bv[1] = 1 || x1:bv[1] = 0) && (x1:bv[1] = 0 || x3:bv[1] = 0) && (x3:bv[1] = 0 || x1:bv[1] = 1) && (x3:bv[1] = 1 || x1:bv[1] = 1)))"
	"%1: T[\r\n]" NO_TRACE TIMEOUT 20)
