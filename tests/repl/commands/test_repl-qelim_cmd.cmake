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
# it with the reason, so the result is not read as quantifier-free. A bv quantifier whose variable the elimination removes does not stay in the result.
# A quantifier over sbf around time still has to be named.
add_repl_test(qelim_cmd-kept_quantifier_is_named
	"qelim ex x:sbf G (f(x) = o1[t]:sbf)"
	"kept a quantifier, as [^\r\n]*: ex b[0-9]+[^\r\n]*[\r\n].*%1: ex b[0-9]+"
	REQUIRES sbf)
# control: a quantifier the elimination removes gives no such warning
add_repl_test(qelim_cmd-eliminated_quantifier_no_warning
	"qelim ex x:sbf (x a:sbf = 0 && x b:sbf != 0)" "%1: a:sbf' b != 0[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|kept a quantifier")

# A quantified element in an argument of a free function: the call is read by its
# values at 0 and 1. The family of these questions is in
# test_repl-second_order_independent_calls.cmake; here is what stands around it.
# A definition given later says what the values are: g(0) = 0 and g(1) = {p}.
add_repl_test(qelim_cmd-call_defined_later
	"n ex b:sbf g(b):sbf = a. g(x:sbf):sbf := x & {p}:sbf. n (%1) <-> ((a & {p'}:sbf) = 0)"
	"%2: T[\r\n]" NO_TRACE)
# only the argument with the element is read; a stream stays in its own
add_repl_test(qelim_cmd-call_below_always
	"n always ex b:sbf g:bf<sbf>[2->1](b, o1[t]) = 0"
	"%1: always g:bf<sbf>\\[2->1\\]\\([01], o1\\[t\\]:sbf\\) g\\([01], o1\\[t\\]:sbf\\) = 0[\r\n]" NO_TRACE)
# an element that another one names goes into the call as it is written
add_repl_test(qelim_cmd-call_at_a_named_element
	"n ex x:sbf (x = c && h(x):sbf = 0)" "%1: h\\(c:sbf\\) = 0[\r\n]" NO_TRACE)
# a free variable of type sbf that is applied is a function like the others
add_repl_test(qelim_cmd-call_of_a_free_sbf
	"n (a:sbf = a) && (ex x:sbf a(x) = b)" "%1: [^\r\n]*a(:sbf)?\\(1\\)" NO_TRACE
	FAIL_REGEX "ex b|Error")
# a term that stands alone, and one that does not hold the bound variable
add_repl_test(qelim_cmd-call_in_a_term_fex
	"n fex b:sbf g:bf<sbf>[1->1](b)" "%1: g:bf<sbf>\\[1->1\\]\\([01]\\)\\|g\\([01]\\)[\r\n]" NO_TRACE FAIL_REGEX "fex b1")
add_repl_test(qelim_cmd-call_in_a_term_fall
	"n fall b:sbf g:bf<sbf>[1->1](b)" "%1: g:bf<sbf>\\[1->1\\]\\([01]\\) ?g\\([01]\\)[\r\n]" NO_TRACE FAIL_REGEX "fall b1")
add_repl_test(qelim_cmd-call_in_a_term_beside_the_variable
	"n fex b:sbf (g(0):sbf & b)" "%1: g\\(0(:sbf)?\\)[\r\n]" NO_TRACE FAIL_REGEX "fex b1")
# definitions first: this recurrence settles at 0, to 1, and at 1, to 0, and for
# a letter it does not and is 0, so that its values at 0 and 1 would give 1
add_repl_test(qelim_cmd-call_in_a_term_of_a_recurrence
	"g[0](x:sbf):sbf := 0. g[n](x:sbf):sbf := g[n-1](x)' | x'. n fex b:sbf g(b)" "%1: 0(:sbf)?[\r\n]" NO_TRACE)
add_repl_test(qelim_cmd-call_without_a_type
	"n ex b:sbf g(b):sbf = a" "%1: [^\r\n]*g\\([01]" FAIL_REGEX "%1: [^\r\n]*ex b|a quantifier stays|Error")
# What the values at 0 and 1 do not decide is refused, with what to write.
add_repl_test(qelim_cmd-call_of_a_predicate
	"n ex b:sbf p(b)" "no definition applies to it" FAIL_REGEX "%1:")
add_repl_test(qelim_cmd-call_with_a_fallback
	"n ex b:sbf (g(b):sbf fallback 0) = a" "no definition applies to it" FAIL_REGEX "%1:")
add_repl_test(qelim_cmd-call_over_bitvectors
	"n ex b:bv[4] g(b):bv[4] = a" "%1: [^\r\n]*g:bf<bv\\[4\\]>\\[1->1\\]\\([01]"
	FAIL_REGEX "%1: [^\r\n]*(ex|all) b|a quantifier stays|Error"
	REQUIRES bv)
# No number of arguments is a bound: 2^7 values are read as two are.
add_repl_test(qelim_cmd-call_with_seven_elements
	"n ex b1:sbf ex b2:sbf ex b3:sbf ex b4:sbf ex b5:sbf ex b6:sbf ex b7:sbf g:bf<sbf>[7->1](b1, b2, b3, b4, b5, b6, b7) = a"
	"%1: [^\r\n]*g(:bf<sbf>\\[7->1\\])?\\([01]" FAIL_REGEX "%1: [^\r\n]*(ex|all) b|a quantifier stays|Error")

# Six variables over one bit: every condition is an equation, and joining the
# alternatives nested below the disjunctions built 47 million unions before one
# was dropped. At most three are not implied by another.
add_repl_test(qelim_cmd-one_bit_alternatives_nested
	"n ex x1:bv[1] ex x2:bv[1] ex x3:bv[1] ex x4:bv[1] ex x5:bv[1] ex x6:bv[1] (x1:bv[1]' = x2:bv[1] && ((x3:bv[1] = 0 || x1:bv[1] = 1 || (x4:bv[1] = 1 || x4:bv[1]' = x5:bv[1]' || x6:bv[1] = 1) && (x4:bv[1] = 0 || x4:bv[1]' = x5:bv[1]' || x6:bv[1] = 1) && (x4:bv[1] = 0 || x6:bv[1] = 0 || x4:bv[1]' = x5:bv[1]') && (x6:bv[1] = 0 || x4:bv[1] = 1 || x4:bv[1]' = x5:bv[1]')) && (x3:bv[1] = 1 || x1:bv[1] = 0 || (x4:bv[1] = 1 || x4:bv[1]' = x5:bv[1]' || x6:bv[1] = 1) && (x4:bv[1] = 0 || x4:bv[1]' = x5:bv[1]' || x6:bv[1] = 1) && (x4:bv[1] = 0 || x6:bv[1] = 0 || x4:bv[1]' = x5:bv[1]') && (x6:bv[1] = 0 || x4:bv[1] = 1 || x4:bv[1]' = x5:bv[1]')) && (x1:bv[1] = 0 || x3:bv[1] = 0 || (x4:bv[1] = 1 || x4:bv[1]' = x5:bv[1]' || x6:bv[1] = 1) && (x4:bv[1] = 0 || x4:bv[1]' = x5:bv[1]' || x6:bv[1] = 1) && (x4:bv[1] = 0 || x6:bv[1] = 0 || x4:bv[1]' = x5:bv[1]') && (x6:bv[1] = 0 || x4:bv[1] = 1 || x4:bv[1]' = x5:bv[1]')) && (x3:bv[1] = 1 || x1:bv[1] = 1 || (x4:bv[1] = 1 || x4:bv[1]' = x5:bv[1]' || x6:bv[1] = 1) && (x4:bv[1] = 0 || x4:bv[1]' = x5:bv[1]' || x6:bv[1] = 1) && (x4:bv[1] = 0 || x6:bv[1] = 0 || x4:bv[1]' = x5:bv[1]') && (x6:bv[1] = 0 || x4:bv[1] = 1 || x4:bv[1]' = x5:bv[1]')) || (x3:bv[1] = 1 || x1:bv[1] = 0) && (x1:bv[1] = 0 || x3:bv[1] = 0) && (x3:bv[1] = 0 || x1:bv[1] = 1) && (x3:bv[1] = 1 || x1:bv[1] = 1)))"
	"%1: T[\r\n]" NO_TRACE TIMEOUT 20)

# block-max-rounds has no effect: the elimination takes every block.
add_repl_test(qelim_cmd-block_max_rounds_one_block
	"set block-max-rounds 1. qelim ex x:sbf (x a:sbf = 0 && x b:sbf != 0)"
	"%1: a:sbf' b != 0[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|no convergence|limit of")
add_repl_test(qelim_cmd-block_max_rounds_nested_blocks
	"set block-max-rounds 1. qelim ex x:sbf (x a:sbf = 0 && all y:sbf (x y = 0 || y != 0))"
	"%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|no convergence|limit of")
