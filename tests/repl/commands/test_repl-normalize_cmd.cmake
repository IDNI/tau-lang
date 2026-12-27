#
# normalize command
#

include(add_repl_test)

# term
add_repl_test(normalize_cmd_bf "n X & 1" ": X")
add_repl_test(normalize_cmd_nso "f(x) := x & x'. n f(X) = 0" ": T")

# formula
add_repl_test(normalize_cmd_wff "n X & X' = 0" ": T")
add_repl_test(normalize_cmd_memory "X & X' = 0. n %" ": T")

# function applications
add_repl_test(normalize_cmd_func_app_1 "f(x) := x'. n f(t)" "t'")

# predicate applications
add_repl_test(normalize_cmd_pred_app_1 "p(x) := x' = 0. n p(t)" "t' = 0")

# 'normalize' command for terms with history reference
add_repl_test(normalize_cmd_bf_nonmem "normalize 1" ": 1")
add_repl_test(normalize_cmd_bf_mem_rel "1. normalize %-0" "%1[^:]*: 1.*%[0-9]+[^:]*: 1")
add_repl_test(normalize_cmd_bf_mem_abs "1. normalize %1" "%1[^:]*: 1.*%[0-9]+[^:]*: 1")

# 'normalize' command for normalization for formulas with history reference
add_repl_test(normalize_cmd_wff_nonmem "normalize T" ": T")
add_repl_test(normalize_cmd_wff_mem_rel "T. normalize %-0" "%1[^:]*: T.*%[0-9]+[^:]*: T")
add_repl_test(normalize_cmd_wff_mem_abs "T. normalize %1" "%1[^:]*: T.*%[0-9]+[^:]*: T")

# bv[1] has two values, so pinning a variable to both is a tautology
add_repl_test(normalize_cmd-bv1_excluded_middle "normalize x:bv[1] = 1 || x:bv[1] = 0" ": T")
add_repl_test(normalize_cmd-bv1_excluded_middle_stream "normalize o1[t]:bv[1] = 0 || o1[t]:bv[1] = 1" ": T")
add_repl_test(normalize_cmd-bv1_excluded_middle_dual "normalize x:bv[1] != 1 && x:bv[1] != 0" ": F")

# at width 1 `x >> y` is `x & y'`, so the quantifier over x is eliminated
add_repl_test(normalize_cmd-bv1_shift_quantifier_eliminated
	"normalize ex x:bv[1] (x >> y:bv[1] = z:bv[1] && x & w:bv[1] = v:bv[1])"
	": v(:bv\\[1\\])? ?&?\\(w'\\|y\\^z'\\)\\|v'\\(wz\\|w'yz\\) = 0")

# AP-N3 regression: get_type_and_arg() used to deref a null child. A call
# with several indexes follows its first, the others at 0: g[i, 0](Y) is
# Y = 0 at every i. It was refused as not supported.
add_repl_test(normalize_cmd-multiindex_fixed_point_call
	"g[0, 0](Y) := Y = 0. g[n, 0](Y) := g[n - 1, 0](Y). normalize g(Y)"
	"%1: Y = 0[\r\n]" FAIL_REGEX "not supported|Error")
# g[i, 0] reads g[i-1, 1], which reads g[i-2, 0]: F, T, T, ...
add_repl_test(normalize_cmd-multiindex_fixed_point_second_index
	"g[0,0](x) := F. g[0,1](x) := T. g[n,0](x) := g[n-1,1](x) || g[n-1,0](x). g[n,1](x) := g[n-1,0](x). normalize g(x)"
	"%1: T[\r\n]" FAIL_REGEX "not supported|Error")
# g[i, 0] alternates F, T, F, ...: a loop, so the fallback
add_repl_test(normalize_cmd-multiindex_fixed_point_loop
	"g[0,0](x) := F. g[0,1](x) := T. g[n,0](x) := g[n-1,1](x). g[n,1](x) := g[n-1,0](x). normalize g(x) fallback x = 1"
	"%1: (x' = 0|x = 1)[\r\n]" FAIL_REGEX "not supported|Error")
# The second index steps down with the first: from g[1,0] the rule would
# reach g[0,-1], an index no rule covers. The error says so.
add_repl_test(normalize_cmd-multiindex_fixed_point_index_below_zero
	"g[0,0](Y) := Y = 0. g[n,m](Y) := g[n-1,m-1](Y). normalize g(Y)"
	"no recurrence rule applies to the call[^\r\n]*an index no rule covers" NO_FAIL_REGEX)
# A rule that steps down in its second index only (g[n,m] from g[n,m-1]) is no
# cycle: the call enumerates g[i,0], which the rule g[n,0] answers. It used to
# be refused as cyclic because only the first offset was compared. Nor is a
# rule that calls its own head at the same indexes, as long as no step needs it:
# the call follows g[i,0], where the rule before it applies. Where the steps read
# g[i,1], they need the call that comes back to itself.
set(_multiindex_rows "g[0,0](Y) := Y = 0. g[n,0](Y) := g[n - 1,0](Y)")
add_repl_test(normalize_cmd-multiindex_fixed_point_second_index_steps_down
	"${_multiindex_rows}. g[n,m](Y) := g[n,m - 1](Y) && Y != 1. normalize g(Y)"
	"%1: Y = 0[\r\n]" FAIL_REGEX "cyclic|not supported|Error")
add_repl_test(normalize_cmd-multiindex_fixed_point_beside_a_circle
	"${_multiindex_rows}. g[n,m](Y) := g[n,m](Y) && Y != 1. normalize g(Y)"
	"%1: Y = 0[\r\n]" FAIL_REGEX "cyclic|not supported|Error")
add_repl_test(normalize_cmd-multiindex_fixed_point_second_index_same_is_cyclic
	"g[0,0](Y) := Y = 0. g[n,0](Y) := g[n - 1,1](Y). g[n,m](Y) := g[n,m](Y) && Y != 1. normalize g(Y)"
	"the recurrence relation is cyclic" FAIL_REGEX "%[0-9]+: ")
# A rule may call a later index: the call has the value of that rule, and stays
# where there is none.
add_repl_test(normalize_cmd-multiindex_later_second_index
	"g[0,0](x) := g[0,1](x). g[0,1](x) := T. normalize g[0,0](x)"
	"%1: T[\r\n]" FAIL_REGEX "future state|Error")
add_repl_test(normalize_cmd-multiindex_later_second_index_without_a_rule
	"g[0,0](x) := g[0,1](x). normalize g[0,0](x)"
	"%1: g\\[0, 1\\]\\(x\\)" FAIL_REGEX "future state|Error")
add_repl_test(normalize_cmd-multiindex_later_second_index_beside_other_commands
	"g[0,0](x) := g[0,1](x). n x = 0. normalize g[0,0](x)"
	"%1: x = 0.*%2: g\\[0, 1\\]\\(x\\)" FAIL_REGEX "future state|Error")
# A shift in a later head index is refused like one in the first. Only the
# commands that call it are refused: one that calls no relation is answered
# beside it (every later command was refused with its error).
add_repl_test(normalize_cmd-refused_definition_refuses_only_its_calls
	"g[0,n-1](x) := T. n x = 0. normalize g[0,1](x)"
	"%1: x = 0.*a recurrence relation head contains an offset shift"
	FAIL_REGEX "%2: ")
# A definition of another number of arguments is another definition: a call of
# the good one is not refused for it, in a specification that states both.
add_repl_test(normalize_cmd-later_index_definition_of_other_arity
	"n f[0,0](x) := f[0,1](x). f(x,y) := x & y. f(1,1) = 1."
	"%1: T" FAIL_REGEX "future state|Error")
# f(1) asks for a fixed point, and f has a rule at one index only.
add_repl_test(normalize_cmd-later_index_definition_of_other_arity_called
	"n f[0,0](x) := f[0,1](x). f(x,y) := x & y. f(1) = 1 && f(1,1) = 1."
	"write the index of the call" FAIL_REGEX "%[0-9]+: ")
add_repl_test(normalize_cmd-later_index_definition_of_other_arity_sat
	"sat f[0,0](x) := f[0,1](x). f(x,y) := x & y. always f(o1[t],1) = 1."
	"%1: T" FAIL_REGEX "future state|Error")
add_repl_test(normalize_cmd-refused_definition_of_other_arity
	"n f[0,n-1](x) := x. f(x,y) := x & y. f(1,1) = 1."
	"%1: T" FAIL_REGEX "offset shift|Error")
add_repl_test(normalize_cmd-refused_definition_of_other_arity_called
	"n f[0,n-1](x) := x. f(x,y) := x & y. f(1) = 1 && f(1,1) = 1."
	"a recurrence relation head contains an offset shift" FAIL_REGEX "%[0-9]+: ")
add_repl_test(normalize_cmd-refused_definition_of_other_arity_sat
	"sat f[0,n-1](x) := x. f(x,y) := x & y. always f(o1[t],1) = 1."
	"%1: T" FAIL_REGEX "offset shift|Error")
add_repl_test(normalize_cmd-multiindex_shift_in_second_head_index
	"g[0,n-1](x) := T. normalize g[0,1](x)"
	"a recurrence relation head contains an offset shift" FAIL_REGEX "%[0-9]+: ")
add_repl_test(normalize_cmd-multiindex_earlier_first_index_reads_later_second
	"g[0,1](x) := T. g[1,0](x) := g[0,1](x). normalize g[1,0](x)"
	"%1: T[\r\n]" FAIL_REGEX "future state|Error")
add_repl_test(normalize_cmd-multiindex_earlier_second_index
	"g[0,0](x) := T. g[0,1](x) := g[0,0](x). normalize g[0,1](x)"
	"%1: T[\r\n]" FAIL_REGEX "future state|Error")
# A call a rule makes may have an index other than its first that moves with
# the step; these were refused as not supported. g[i,0] reads g[0,i-1], and
# g[0,m] is Y = 0 at every m.
add_repl_test(normalize_cmd-multiindex_second_index_moves
	"g[0,m](Y) := Y = 0. g[n,m](Y) := g[m,n-1](Y). normalize g(Y)"
	"%1: Y = 0[\r\n]" FAIL_REGEX "not supported|Error")
# Both indexes move, at different lags: g[i,i] reads !g[i,i-1], which reads
# !g[i-1,i-1], so f is Y = 0 at every index.
add_repl_test(normalize_cmd-multiindex_indexes_move_apart
	"g[0,m](Y) := Y = 0. g[n,m](Y) := !g[m,n-1](Y). f[n](Y) := g[n,n](Y). normalize f(Y)"
	"%1: Y = 0[\r\n]" FAIL_REGEX "not supported|Error")
# g[i,i] reads !g[i-1,i-1]: Y = 0, Y != 0, Y = 0, ...: a loop, so F.
add_repl_test(normalize_cmd-multiindex_indexes_move_together_loops
	"g[0,m](Y) := Y = 0. g[n,m](Y) := !g[n-1,m-1](Y). f[n](Y) := g[n,n](Y). normalize f(Y)"
	"%1: F[\r\n]" FAIL_REGEX "not supported|Error|%1: Y")
# g[0,i-1] has a value at i = 1 only (from g[n,m] it would read index -1):
# f[i] reads it from i = 2 on, a value the definitions leave open. An error
# that names the call, not the value of f at 0 and 1.
add_repl_test(normalize_cmd-multiindex_second_index_moves_to_an_open_call
	"g[0,0](a) := a. g[n,m](a) := g[m,n-1](a). f[n](x) := g[n,0](x) = 1. normalize f(x)"
	"no rule of the recurrence applies to a call it makes[^\r\n]*g\\[0" NO_FAIL_REGEX
	TIMEOUT 120)

# Whether the expansion of a call ends is asked at symbolic indexes too, when
# a call is stored or stands in the body of a definition. From g[n,n] the rule
# lowers the first index and never the second: no call of that walk is another
# one lowered as a whole, but no rule here tells them apart, and the walk ends
# at the second. It went on for thousands of steps, and the definition of h
# did not come back.
add_repl_test(normalize_cmd-symbolic_call_that_lowers_one_index
	"g[0,m](x:sbf) := x = 0. g[n,m](x:sbf) := !g[n-1,m](x). h[n](x:sbf) := g[n,n](x). n h[3](x:sbf)"
	"%1: (x:sbf|x) != 0" TIMEOUT 120)
add_repl_test(normalize_cmd-symbolic_call_that_lowers_the_other_index
	"g[n,0](x:sbf) := x = 0. g[n,m](x:sbf) := g[n,m-1](x). h[n](x:sbf) := g[n,n](x). n h[3](x:sbf)"
	"%1: x:sbf = 0" TIMEOUT 120)
# A head that repeats an index tells the calls apart by their differences.
add_repl_test(normalize_cmd-head_that_repeats_an_index
	"g[n,n](x:sbf) := x = 0. g[n,m](x:sbf) := g[n,m-1](x). n g[2,5](x:sbf)"
	"%1: x:sbf = 0")

# A recurrence whose body is only a call of another one is a function when its
# fixed point is called from a term. The call has no index and the head has
# one, so the head was taken for a predicate and the call refused.
add_repl_test(normalize_cmd-fixed_point_of_a_renamed_function
	"g[0](x:sbf) := x. g[n](x:sbf) := g[n-1](x). h[n](x:sbf) := g[n](x). n h(v:sbf):sbf = w"
	": (v:sbf = w|w:sbf = v)[\r\n]")
add_repl_test(normalize_cmd-fixed_point_of_a_function_renamed_twice
	"g[0](x:sbf) := x. g[n](x:sbf) := g[n-1](x). h[n](x:sbf) := g[n](x). k[n](x:sbf) := h[n](x). n k(v:sbf):sbf = w"
	": (v:sbf = w|w:sbf = v)[\r\n]")
# When every rule just passes on m, the diagonal has the same value as g[n,2].
add_repl_test(normalize_cmd-fixed_point_of_a_renamed_function_of_two_indexes
	"g[0, m](x:sbf) := x. g[n, m](x:sbf) := g[n-1,m](x). h[n](x:sbf) := g[n,2](x). n h(v:sbf):sbf = w"
	": (v:sbf = w|w:sbf = v)[\r\n]")
add_repl_test(normalize_cmd-fixed_point_along_the_diagonal
	"g[0, m](x:sbf) := x. g[n, m](x:sbf) := g[n-1,m](x). h[n](x:sbf) := g[n,n](x). n h(v:sbf):sbf = w"
	": (v:sbf = w|w:sbf = v)[\r\n]")
add_repl_test(normalize_cmd-step_of_a_renamed_function_of_two_indexes
	"g[0, m](x:sbf) := x. g[n, m](x:sbf) := g[n-1,m](x). h[n](x:sbf) := g[n,n](x). n h[3](v:sbf):sbf = w"
	": (v:sbf = w|w:sbf = v)[\r\n]")
# control: renamed predicates stay predicates
add_repl_test(normalize_cmd-fixed_point_of_a_renamed_predicate
	"g[0](x:sbf) := x = 0. g[n](x:sbf) := g[n-1](x). h[n](x:sbf) := g[n](x). n h(v:sbf)"
	": v:sbf = 0[\r\n]")

# by_grammar parse-only cases (SHAPE-I/K/O): assert parse success only.
add_repl_test(normalize_cmd-by_grammar-shape_i_01_f_f_f_fall_x_o1_and_x_eq_0 "normalize F (F (F ((fall x (o1[t]:bv[8] & x:bv[8])) = {0}:bv[8])))." ": T")
add_repl_test(normalize_cmd-by_grammar-shape_i_02_g_fall_x_o1_and_x_eq_0 "normalize G ((fall x (o1[t]:bv[8] & x:bv[8])) = {0}:bv[8])." ": T")
add_repl_test(normalize_cmd-by_grammar-shape_i_03_f_f_f_fex_x_o1_and_x_eq_o1 "normalize F (F (F ((fex x (o1[t]:bv[8] & x:bv[8])) = o1[t]:bv[8])))." ": T")
add_repl_test(normalize_cmd-by_grammar-shape_i_04_g_fex_x_o1_and_x_eq_o1 "normalize G ((fex x (o1[t]:bv[8] & x:bv[8])) = o1[t]:bv[8])." ": T")
add_repl_test(normalize_cmd-by_grammar-shape_i_05_fall_x_eq_0_until_fex_y_eq_o2 "normalize ((fall x (o1[t]:bv[8] & x:bv[8])) = {0}:bv[8]) until ((fex y (o2[t]:bv[8] & y:bv[8])) = o2[t]:bv[8])." ": T")
add_repl_test(normalize_cmd-by_grammar-shape_i_06_g_f_fall_x_o1_and_x_eq_0 "normalize G (F ((fall x (o1[t]:bv[8] & x:bv[8])) = {0}:bv[8]))." ": T")
add_repl_test(normalize_cmd-by_grammar-shape_k_08_f_f_f "normalize F (F (F))." ": F")
add_repl_test(normalize_cmd-by_grammar-shape_o_01_f_f_f_i1_qlt_gt_0 "normalize F (F (F (i1[t]:qlt > {0}:qlt)))." ": F F F")
add_repl_test(normalize_cmd-by_grammar-shape_o_02_g_f_f_i1_qlt_gt_0 "normalize G (F (F (i1[t]:qlt > {0}:qlt)))." ": always F F")
add_repl_test(normalize_cmd-by_grammar-shape_o_03_f_f_g_i1_qlt_gt_0 "normalize F (F (G (i1[t]:qlt > {0}:qlt)))." ": F F always")
add_repl_test(normalize_cmd-by_grammar-shape_o_04_f_i1_gt_0_until_f_i2_gt_0 "normalize F ((i1[t]:qlt > {0}:qlt) until (F (i2[t]:qlt > {0}:qlt)))." ": F \\(")
add_repl_test(normalize_cmd-by_grammar-shape_o_05_g_f_f_i1_bv_eq_b10110101 "normalize G (F (F (i1[t]:bv[8] = {#b10110101}:bv[8])))." ": always F F i1")
add_repl_test(normalize_cmd-by_grammar-shape_o_06_i1_gt_0_until_f_f_i2_gt_0 "normalize (i1[t]:qlt > {0}:qlt) until (F (F (i2[t]:qlt > {0}:qlt)))." " U F F ")

# hooks: wff_imply / wff_rimply / wff_equiv / wff_lt / wff_lteq (tests/unit/test_hooks.cpp)
add_repl_test(normalize_cmd-hooks_wff_imply-01_f_imply_x_eq_t    "normalize F -> x = 0"           ": T")
add_repl_test(normalize_cmd-hooks_wff_imply-04_x_imply_t_eq_t    "normalize (x = 0) -> T"         ": T")
add_repl_test(normalize_cmd-hooks_wff_imply-05_x_imply_x_eq_t    "normalize (x = 0) -> (x = 0)"   ": T")
add_repl_test(normalize_cmd-hooks_wff_rimply-04_t_rimply_x_eq_t  "normalize T <- (x = 0)"         ": T")
add_repl_test(normalize_cmd-hooks_wff_rimply-05_x_rimply_f_eq_t  "normalize (x = 0) <- F"         ": T")
add_repl_test(normalize_cmd-hooks_wff_equiv-05_x_equiv_x_eq_t    "normalize (x = 0) <-> (x = 0)"  ": T")
add_repl_test(normalize_cmd-hooks_wff_equiv-06_x_equiv_negx_eq_f "normalize (x = 0) <-> !(x = 0)" ": F")
add_repl_test(normalize_cmd-hooks_wff_equiv-07_negx_equiv_x_eq_f "normalize !(x = 0) <-> (x = 0)" ": F")
add_repl_test(normalize_cmd-hooks_wff_lt_lteq-03_lt_self_eq_f    "normalize x < x"                ": F")
add_repl_test(normalize_cmd-hooks_wff_lt_lteq-04_lteq_self_eq_t  "normalize x <= x"               ": T")
# A flat chain of `<->` or `^^` is one exclusive or of its operands: each
# operand that occurs twice cancels, and the 13 (15) `<->` of the chains
# below leave T. The expansion of `a <-> b` reads both operands twice, so
# without the flattening the chain grew to about 2^n leaves. The
# parenthesized chain is the control: each pair folds to T where it is built.
add_repl_test(normalize_cmd-equiv_chain_flat_14
	"normalize x1 = 0 <-> x2 = 0 <-> x3 = 0 <-> x4 = 0 <-> x5 = 0 <-> x6 = 0 <-> x7 = 0 <-> x1 = 0 <-> x2 = 0 <-> x3 = 0 <-> x4 = 0 <-> x5 = 0 <-> x6 = 0 <-> x7 = 0"
	": T" TIMEOUT 20)
add_repl_test(normalize_cmd-equiv_chain_flat_16
	"normalize x1 = 0 <-> x2 = 0 <-> x3 = 0 <-> x4 = 0 <-> x5 = 0 <-> x6 = 0 <-> x7 = 0 <-> x8 = 0 <-> x1 = 0 <-> x2 = 0 <-> x3 = 0 <-> x4 = 0 <-> x5 = 0 <-> x6 = 0 <-> x7 = 0 <-> x8 = 0"
	": T" TIMEOUT 20)
add_repl_test(normalize_cmd-equiv_chain_parenthesized_14
	"normalize (x1 = 0 <-> x1 = 0) <-> (x2 = 0 <-> x2 = 0) <-> (x3 = 0 <-> x3 = 0) <-> (x4 = 0 <-> x4 = 0) <-> (x5 = 0 <-> x5 = 0) <-> (x6 = 0 <-> x6 = 0) <-> (x7 = 0 <-> x7 = 0)"
	": T" TIMEOUT 20)
add_repl_test(normalize_cmd-xor_chain_flat_14
	"normalize x1 = 0 ^^ x2 = 0 ^^ x3 = 0 ^^ x4 = 0 ^^ x5 = 0 ^^ x6 = 0 ^^ x7 = 0 ^^ x1 = 0 ^^ x2 = 0 ^^ x3 = 0 ^^ x4 = 0 ^^ x5 = 0 ^^ x6 = 0 ^^ x7 = 0"
	": F" TIMEOUT 20)
# A negated operand flips the parity: !a <-> b <-> a <-> b is F in any grouping.
add_repl_test(normalize_cmd-equiv_chain_negated_operand
	"normalize !(x1 = 0) <-> x2 = 0 <-> x1 = 0 <-> x2 = 0"
	": F" TIMEOUT 20)
# Of a <-> b <-> c <-> a <-> b only c is left.
add_repl_test(normalize_cmd-equiv_chain_one_left_holds
	"sat ex x1, x2, x3 ((x1 = 0 <-> x2 = 0 <-> x3 = 0 <-> x1 = 0 <-> x2 = 0) && x3 = 0)"
	": T" TIMEOUT 20)
add_repl_test(normalize_cmd-equiv_chain_one_left_fails
	"sat ex x1, x2, x3 ((x1 = 0 <-> x2 = 0 <-> x3 = 0 <-> x1 = 0 <-> x2 = 0) && x3 != 0)"
	": F" TIMEOUT 20)
# Four distinct operands are rebuilt as a balanced chain: with all four
# true the three `<->` hold; with one false they fail.
add_repl_test(normalize_cmd-equiv_chain_four_distinct_holds
	"sat ex x1, x2, x3, x4 ((x1 = 0 <-> x2 = 0 <-> x3 = 0 <-> x4 = 0) && x1 = 0 && x2 = 0 && x3 = 0 && x4 = 0)"
	": T" TIMEOUT 20)
add_repl_test(normalize_cmd-equiv_chain_four_distinct_fails
	"sat ex x1, x2, x3, x4 ((x1 = 0 <-> x2 = 0 <-> x3 = 0 <-> x4 = 0) && x1 = 0 && x2 = 0 && x3 = 0 && x4 != 0)"
	": F" TIMEOUT 20)
add_repl_test(normalize_cmd-xor_chain_four_distinct_holds
	"sat ex x1, x2, x3, x4 ((x1 = 0 ^^ x2 = 0 ^^ x3 = 0 ^^ x4 = 0) && x1 = 0 && x2 = 0 && x3 = 0 && x4 != 0)"
	": T" TIMEOUT 20)
add_repl_test(normalize_cmd-xor_chain_four_distinct_fails
	"sat ex x1, x2, x3, x4 ((x1 = 0 ^^ x2 = 0 ^^ x3 = 0 ^^ x4 = 0) && x1 = 0 && x2 = 0 && x3 = 0 && x4 = 0)"
	": F" TIMEOUT 20)

# quantifiers -- normalized verdict (assertion 2; raw form is in history_cmd)
add_repl_test(normalize_cmd-quantifiers-ex_01_ex_x_x_eq_0        "normalize ex x x=0."             ": T")
add_repl_test(normalize_cmd-quantifiers-ex_02_ex_x_y_xy_eq_0     "normalize ex x,y xy=0."          ": T")
add_repl_test(normalize_cmd-quantifiers-ex_03_ex_x_ex_y_xy_eq_0  "normalize ex x ex y xy=0."       ": T")
# "all" TEST_CASE, all_cases (test_integration-quantifiers.cpp:18-22, 67)
add_repl_test(normalize_cmd-quantifiers-all_01_all_x_x_ne_0        "normalize all x x!=0."           ": F")
add_repl_test(normalize_cmd-quantifiers-all_02_all_x_y_xy_ne_0     "normalize all x,y xy!=0."        ": F")
add_repl_test(normalize_cmd-quantifiers-all_03_all_x_all_y_xy_ne_0 "normalize all x all y xy!=0."    ": F")
# "ex all" TEST_CASE, ex_all_cases (test_integration-quantifiers.cpp:24-28, 68)
add_repl_test(normalize_cmd-quantifiers-ex_all_01_ex_x_all_y_x_eq_y "normalize ex x all y x=y."                ": F")
add_repl_test(normalize_cmd-quantifiers-ex_all_02_ex_xy_all_wz_x_eq_w_and_y_eq_z "normalize ex x,y all w,z x=w&&y=z." ": F")
# "all ex" TEST_CASE, all_ex_cases (test_integration-quantifiers.cpp:30-34, 69)
add_repl_test(normalize_cmd-quantifiers-all_ex_01_all_x_ex_y_x_eq_y "normalize all x ex y x=y."                ": T")
add_repl_test(normalize_cmd-quantifiers-all_ex_02_all_xy_ex_wz_x_eq_w_and_y_eq_z "normalize all x,y ex w,z x=w && y=z." ": T")

# Regression tests for issue 36 (REPL hangs when normalizing undefined terms).

# A definition set that does not terminate for the given argument used to run
# forever with no output, no error and no interruption point. Here the
# unfolding oscillates: each pass adds a negation that the simplifier folds
# straight back, so no state is ever a fixpoint and none is ever new either.
add_repl_test(normalize_cmd-oscillating_definition
	"f(x) := f(x)'. normalize f(1)"
	"comes back to itself with the same arguments" NO_FAIL_REGEX)

# Issue 28's own script, and the wff spelling @pt7k gave in its thread. Both
# are the same oscillation: `'` only works on sbf, hence the `!` variant.
add_repl_test(normalize_cmd-self_negating_recurrence_bf
	"g[0](y) := 0. g[n](y) := g[n](y)'. normalize g[5](1)"
	"comes back to itself with the same arguments" NO_FAIL_REGEX)
add_repl_test(normalize_cmd-self_negating_recurrence_wff
	"g[0](y) := F. g[n](y) := !g[n](y). normalize g[5](1)"
	"comes back to itself with the same arguments" NO_FAIL_REGEX)
# The same oscillation reached through the fixed point of a recurrence: each
# enumeration step applies the rules until they settle, and an oscillating
# definition never does.
add_repl_test(normalize_cmd-oscillating_definition_in_a_fixed_point
	"f(x) := f(x)'. g[0](x) := f(x). g[n](x) := g[n-1](x). normalize g(y)"
	"comes back to itself with the same arguments" NO_FAIL_REGEX)

# A definition that comes back to a form it reached before does not terminate
# for that argument: the expansion is deterministic. The error says so without
# hedging and names the definition and the form, and is no UNKNOWN. The
# control, a definition that terminates, keeps its verdict.
add_repl_test(normalize_cmd-oscillating_definition_names_the_definition
	"f(x:sbf) := f(x)'. normalize f(a) = 0"
	"a call of a definition comes back to itself with the same arguments, so it has no value.*name=f[ )]"
	FAIL_REGEX "most likely|UNKNOWN|%[0-9]+: ")
add_repl_test(normalize_cmd-terminating_definition_control
	"f(x:sbf) := x'. valid f(0:sbf) = 1" "%1: T")

# The corrected form from the same thread, referring to the previous step,
# normalizes to 1. It used to print "Failed to translate the formula to cvc5: 1"
# first: a formula with no bitvector content at all passed
# is_bv_solvable_formula vacuously and was handed to a solver that cannot
# translate it, making a working normalization look like it had failed.
# The case fails on that message.
add_repl_test(normalize_cmd-prior_step_recurrence_no_cvc5_error
	"g[0](y) := 0. g[n](y) := g[n-1](y)'. normalize g[5](1)"
	"%1: 1[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|Failed to translate the formula to cvc5")

# g(y) & y reduces back to itself after one more pass, so the expansion
# revisits a state and says so instead of running until a limit.
add_repl_test(normalize_cmd-self_conjunction_definition_oscillates
	"g(x) := g(x) & x. n g(y)"
	"comes back to itself" FAIL_REGEX "%1: " FLAGS --time-limit 30 TIMEOUT 60)

# A definition whose head and body are both untyped is classified as a
# predicate relation, so its head used to be recorded as a wff reference. Every
# call from an argument position is a bf reference, so the rule never matched
# there and the call was silently left unexpanded.
add_repl_test(normalize_cmd-pred_shaped_def_used_as_argument
	"foo(a) := bar(a). baz(x) := x. normalize baz(foo(1))"
	"bar")
# The same call under `!`: `!bar(a)` is a formula whatever bar is, and baz gives its
# argument as a value, so the call is refused, as `sat` refuses it.
add_repl_test(normalize_cmd-negated_pred_def_used_as_argument
	"foo(a) := !bar(a). baz(x) := x. normalize baz(foo(1))"
	"its definition is a formula, true or false, and the call stands where a value is expected"
	NO_TRACE FAIL_REGEX "%[0-9]+: ")

# A head whose arguments hold calls (`succ(int[0](1)) := int[1](1)`) is no
# head of variables, and refused where it is defined. With both refused,
# add(x, y) := add(pred(x), succ(y)) unfolds without end, one pred and one
# succ more each round, and the normalize gives no result: it runs until
# the time limit.
add_repl_test(normalize_cmd-calls_in_definition_heads_refused
	"succ(int[0](1)) := int[1](1). pred(int[t](1)) := int[t-1](1). add(x, y) := add(pred(x), succ(y)). normalize add(int[3](1), int[10](1))"
	"only[\r\n ]+variables[\r\n ]+as[\r\n ]+its[\r\n ]+arguments"
	FLAGS --time-limit 2 FAIL_REGEX "%[0-9]+: ")

# A relative rule runs from the lowest index its steps back reach and no
# initial condition takes. A read of its own call at that index never ends. A
# read past it has the value of the rule there.
add_repl_test(normalize_cmd-relative_rule_reads_own_lowest_index
	"f[n](x) := f[0](x). normalize f[0](x)"
	"comes back to itself with the same arguments" FAIL_REGEX "%[0-9]+: ")
add_repl_test(normalize_cmd-relative_rule_reads_later_index_of_other_relation
	"g[1](x) := T. f[n](x) := g[1](x). normalize f[0](x)"
	"%1: T[\r\n]" FAIL_REGEX "future state|Error")
add_repl_test(normalize_cmd-relative_rule_reads_past_initial_gap
	"f[0](x) := F. f[2](x) := T. f[n](x) := f[2](x). normalize f[1](x)"
	"%1: T[\r\n]" FAIL_REGEX "future state|Error")
# An index the initial conditions take below the lowest one, the lowest index of
# another relation, and the lowest index of its own relation with a later index
# stepping down.
add_repl_test(normalize_cmd-relative_rule_reads_initial_condition
	"f[0](x) := T. f[1](x) := F. f[n](x) := f[1](x) || f[n-1](x). normalize f[3](x)"
	": F")
add_repl_test(normalize_cmd-relative_rule_reads_other_relation_at_lowest_index
	"g[0](x) := T. f[n](x) := g[0](x). normalize f[0](x)"
	": T")
add_repl_test(normalize_cmd-relative_rule_reads_own_lowest_index_stepping_down
	"g[n,0](x) := T. g[n,m](x) := g[0,m-1](x). normalize g[0,2](x)"
	": T")

# Fixpoint calls to FUNCTION recurrences. An offset-free call (`g(y)`) parses
# as a wff reference, and is_functional_ref only matched exact signatures, so
# the call was never reclassified into the rules' own bf world: no rule ever
# applied to the enumerated steps and calculate_fixed_point enumerated bare
# g[i](y) refs forever -- a silent REPL hang with no cap set. Indexed calls
# (`n g[5](y)`, above) always worked, since their signature matches exactly.
# A recurrence step whose index would go negative is not taken: the call
# stays as it is.
add_repl_test(normalize_cmd-negative_index_step_not_taken
	"g[n](y) := g[n-1](y)'. normalize g[0](1)"
	"%1[^%]*: g[[]0[]][(]1[)]")

add_repl_test(normalize_cmd-fp_call_function_loop_default_fallback
	"g[0](x) := 0. g[n](x) := g[n-1](x)'. normalize g(y)"
	": 0")
add_repl_test(normalize_cmd-fp_call_function_loop_fallback_last
	"g[0](x) := 0. g[n](x) := g[n-1](x)'. normalize g(y) fallback last"
	": 1")

# With no base rule the steps keep the call g[0](x): g[0](x), !g[0](x),
# g[0](x), ... is a loop, not a fixed point. Two steps were compared by
# the calls each reaches through single-child nodes, so !g[0](x) was
# taken for g[0](x) and the search stopped at step 0.
add_repl_test(normalize_cmd-fp_negated_reference_loop_default_fallback
	"g[n](x) := !g[n-1](x). normalize g(x)"
	": F")
add_repl_test(normalize_cmd-fp_negated_reference_loop_fallback_last
	"g[n](x) := !g[n-1](x). normalize g(x) fallback last"
	": !g[[]0[]][(]x[)]")
add_repl_test(normalize_cmd-fp_negated_reference_loop_fallback_first
	"g[n](x) := !g[n-1](x). normalize g(x) fallback first"
	": g[[]0[]][(]x[)]")
add_repl_test(normalize_cmd-fp_call_function_converging
	"g[0](x):sbf := 0. g[n](x):sbf := g[n-1](x) | x. normalize g(y:sbf)"
	": y")

# A fixed point, or a loop, needs the whole state of the recurrence to
# repeat, not one value: the next step reads every step the rules look back
# to, and the values of the other calls the rules make. Each call below
# repeated a value while that state still differed, and was answered from
# the repeat.
#
# f is T, F, F, T, T, ...: two equal steps before it settles at T.
add_repl_test(normalize_cmd-fp_equal_steps_before_convergence
	"f[0](x) := T. f[1](x) := F. f[n](x) := f[n-1](x) || !f[n-2](x). normalize f(x)"
	"%1: T[\r\n]")
# f is F, F, T, F, T, T, ...: T at 4 repeats T at 2, then f settles at T.
add_repl_test(normalize_cmd-fp_repeated_value_before_convergence
	"f[0](x) := F. f[1](x) := F. f[2](x) := T. f[n](x) := f[n-2](x) || (f[n-1](x) && f[n-3](x)). normalize f(x)"
	"%1: T[\r\n]")
# g is 0, 1, 1, 0, 0, 1, ...: a loop of four steps, so the fallback. It
# begins at step 0, whose value is 0; the step before 0 comes back is step 3.
set(_fp_two_back "g[0](x):sbf := 0. g[1](x):sbf := 1. g[n](x):sbf := g[n-2](x)'")
add_repl_test(normalize_cmd-fp_two_step_cycle
	"${_fp_two_back}. normalize g(y:sbf) fallback y:sbf"
	"%1: y:sbf[\r\n]")
add_repl_test(normalize_cmd-fp_two_step_cycle_first
	"${_fp_two_back}. normalize g(y:sbf) fallback first"
	"%1: 0:sbf[\r\n]")
add_repl_test(normalize_cmd-fp_two_step_cycle_last
	"${_fp_two_back}. normalize g(y:sbf) fallback last"
	"%1: 0:sbf[\r\n]")
# With no base rule g[0](y) and g[1](y) stay calls: g is g[0](y), g[1](y),
# g[0](y)', g[1](y)', g[0](y), ...: a loop. A call left at index 1 does not
# show a mismatch with the rules when the rule reaches back two steps.
add_repl_test(normalize_cmd-fp_two_step_cycle_without_base_rules
	"g[n](x):sbf := g[n-2](x)'. normalize g(y:sbf) fallback y:sbf"
	"%1: y:sbf[\r\n]")
# g[1](y) = g[0](y)y | g[0](y)y' is g[0](y), which the normalizer writes
# as the Boolean function of y it is, g[0](0)y' | g[0](1)y (the factors of
# a product in either order; the first constant carries the type). Comparing the
# two values reads calls of one function on different arguments: read as
# values of their own they differ, as the normalizer reads them they are
# the same, which is the fixed point.
add_repl_test(normalize_cmd-fp_call_and_its_boole_expansion
	"g[n](x):sbf := (g[n-1](x) & x) | (g[n-1](x) & x'). normalize g(y:sbf) fallback y:sbf"
	"%1: g\\[0\\]\\(0:sbf\\) ?y(:sbf)?'\\|(g\\[0\\]\\(1(:sbf)?\\) ?y|y(:sbf)? ?g\\[0\\]\\(1(:sbf)?\\))[\r\n]"
	FAIL_REGEX "could not be decided|Error")
# f is 0, then g[0](0)g[0](1)' at every step after: not a fixed point at
# step 0, since g may be the complement, where the value is 1. With g called
# on two arguments, no meaning of g tried (each call a value of its own, a
# constant, a projection) told the two apart, and the search stopped with
# "the equality could not be decided". A call of a function is read by the
# values at the corners of its arguments, which decides.
add_repl_test(normalize_cmd-fp_calls_at_two_corners_differ
	"g[n](x):sbf := g[n-1](x). f[0](x):sbf := 0. f[n](x):sbf := g[n](0) & g[n](1)'. normalize f(y:sbf)"
	"%1: (g\\[0\\]\\(0:sbf\\) ?g\\[0\\]\\(1(:sbf)?\\)'|g\\[0\\]\\(1:sbf\\)' ?g\\[0\\]\\(0(:sbf)?\\))[\r\n]"
	FAIL_REGEX "could not be decided|Error")
# rotate(0,0,1) is 1, 0, 0, 1, ...: its next value is the one of (0,1,0),
# not one of its own, so two equal values are not a fixed point.
add_repl_test(normalize_cmd-fp_rotating_arguments_loop
	"rotate[0](x,y,z):sbf := x & y | z. rotate[n](x,y,z):sbf := rotate[n-1](y,z,x). normalize rotate(0:sbf,0:sbf,1:sbf) fallback y:sbf"
	"%1: y:sbf[\r\n]")
# g(1,1,0) is 1, 1, 1, 1, 0, 0, 1, ...: four equal values, then a loop.
add_repl_test(normalize_cmd-fp_rotating_arguments_two_steps_back
	"g[0](x,y,z):sbf := x. g[1](x,y,z):sbf := x. g[n](x,y,z):sbf := g[n-2](y,z,x). normalize g(1:sbf,1:sbf,0:sbf) fallback w:sbf"
	"%1: w:sbf[\r\n]")
# f reads h two steps back, and h turns T at 2: f is F, F, F, F, T, T, ...
add_repl_test(normalize_cmd-fp_delayed_helper
	"h[0](x) := F. h[1](x) := F. h[n](x) := T. f[0](x) := F. f[1](x) := F. f[n](x) := h[n-2](x). normalize f(x)"
	"%1: T[\r\n]")
# The calls a step makes are templates of the state also in an argument of
# another call, with a second index, or of a relation that selects its rule
# by its arguments at arguments that change. g(1,1,1,x) is 1, 1, 1, x, 1,
# ...: three equal values, then a loop, so F, the fallback (devel answered
# T, comparing the last values of the call alone).
set(_fp_rot4 "g[0](a,b,c,d) := a. g[n](a,b,c,d) := g[n-1](b,c,d,a)")
add_repl_test(normalize_cmd-fp_call_in_an_argument_loops
	"${_fp_rot4}. p(y) := y = 1. f[n](x) := p(g[n](1,1,1,x)). normalize f(x)"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|too early")
add_repl_test(normalize_cmd-fp_call_in_an_argument_fixed_point
	"${_fp_rot4}. p(y) := y = 1. f[n](x) := p(g[n](1,1,1,1)). normalize f(x)"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|too early")
add_repl_test(normalize_cmd-fp_call_with_a_second_index_loops
	"g[0,0](a,b,c,d) := a. g[n,0](a,b,c,d) := g[n-1,0](b,c,d,a). f[n](x) := g[n,0](1,1,1,x) = 1. normalize f(x)"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|too early")
# A rule with a reference in the argument of another, the call reached
# through it at the same index: R(0,0,1) holds at 3, and from then on.
add_repl_test(normalize_cmd-fp_rotating_disjunction
	"R[0](x,y,z) := F. R[n](x,y,z) := x = 1 || R[n-1](y,z,x). normalize R(0,0,1)"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|too early")
# A call whose argument reads a stream reads it at the step of the formula
# it is in. Each step of p(o1[t]) was normalized as a specification of its
# own, under an implicit always, so the call became `sometimes always
# o1[t] = 0` (from some step on), not `sometimes o1[t] = 0`.
add_repl_test(normalize_cmd-fp_call_keeps_caller_temporal_scope
	"p[n](x) := x = 0. n sometimes p(o1[t])"
	"%1: (sometimes|F) o1\\[t\\][^\r\n]* = 0[\r\n]")
# An output that is 0 at some step and not 0 infinitely often (alternating
# 0 and 1) meets it; under the stray always it was unrealizable.
add_repl_test(normalize_cmd-fp_call_keeps_caller_temporal_scope_realizable
	"p[n](x) := x = 0. realizable (sometimes p(o1[t])) && (always sometimes o1[t] != 0)"
	": T[\r\n]" NO_TRACE REQUIRES ltlsynt)
# A recurrence whose rule calls an arithmetic recurrence by its fixed point:
# the step q(x) was Boole-expanded over x as x q(1) | x' q(0), which holds
# for a Boolean body only, and f(x) came out as {1} & x', not x + {1}.
set(_fp_arith_callee "q[n](x):bv[2] := x + {1}. f[n](x):bv[2] := q(x)")
add_repl_test(normalize_cmd-fp_call_of_arithmetic_recurrence
	"${_fp_arith_callee}. n f(x:bv[2])"
	"%1: [^\r\n&']*\\+[^\r\n&']*[\r\n]")
add_repl_test(normalize_cmd-fp_call_of_arithmetic_recurrence_valid
	"${_fp_arith_callee}. valid all x f(x:bv[2]) = x + {1}"
	"%1[^%]*: T[\r\n]")
# h has a value at index 0 only: f reads h[n-1] at every n, which the
# definitions leave open. An error that names the call, not a search that
# never ends.
add_repl_test(normalize_cmd-fp_call_no_rule_gives_a_value
	"h[0](x) := x. f[n](x) := h[n-1](x) = 1. normalize f(x)"
	"no rule of the recurrence applies to a call it makes[^\r\n]*h\\[" NO_FAIL_REGEX
	TIMEOUT 120)
# u has no rule at all, so its value at each index is open, but every f[i]
# is T whatever it is: the fixed point is T, not an error.
add_repl_test(normalize_cmd-fp_call_no_rule_absorbed
	"f[0](x) := T. f[n](x) := f[n-1](x) || u[n](x). normalize f(x)"
	"%1: T[\r\n]" FAIL_REGEX "rror|no rule")
# u has a value at index 0 only: f[1] reads it there, T, and f[2] reads
# u[1], which the definitions leave open. An error that names the call, not
# T, which states compared from index 0 gave (f[0] and f[1] are both T).
add_repl_test(normalize_cmd-fp_call_open_past_its_fixed_index_rule
	"f[0](x) := T. f[n](x) := f[n-1](x) && u[n-1](x). u[0](x) := T. normalize f(x)"
	"no rule of the recurrence applies to a call it makes[^\r\n]*u\\[" NO_FAIL_REGEX
	TIMEOUT 120)
# A call whose body cannot be built is no match at that call only. With
# f[n](x) := f[n-2](x) and only f[0] defined, f[1](y) has no value (f[-1]),
# and it used to stop the rule for the whole formula in every round: f[4](y)
# was left unexpanded beside it. f[4](y) is y, so f[4](y) = y is T, in either
# order of the two calls.
add_repl_test(normalize_cmd-failed_body_is_no_match_only_there
	"f[0](x) := x. f[n](x) := f[n-2](x). normalize f[1](y) = 0 || f[4](y) = y"
	"%1[^:\r\n]*: T[\r\n]" TIMEOUT 60)
add_repl_test(normalize_cmd-failed_body_is_no_match_only_there_after
	"f[0](x) := x. f[n](x) := f[n-2](x). normalize f[4](y) = y || f[1](y) = 0"
	"%1[^:\r\n]*: T[\r\n]" TIMEOUT 60)
# The same with a predicate: p[4](y) is y = 0, and p[1](y) is left as it is.
add_repl_test(normalize_cmd-failed_body_is_no_match_only_there_predicate
	"p[0](x) := x = 0. p[n](x) := p[n-2](x). normalize p[1](y) || !p[4](y) || y = 0"
	"%1[^:\r\n]*: T[\r\n]" TIMEOUT 60)
add_repl_test(normalize_cmd-failed_body_is_no_match_only_there_predicate_after
	"p[0](x) := x = 0. p[n](x) := p[n-2](x). normalize !p[4](y) || y = 0 || p[1](y)"
	"%1[^:\r\n]*: T[\r\n]" TIMEOUT 60)
add_repl_test(normalize_cmd-failed_body_expands_the_other_call
	"p[0](x) := x = 0. p[n](x) := p[n-2](x). normalize p[1](y) || p[4](y)"
	"%1[^:\r\n]*: [^\r\n]*p\\[1\\]\\(y\\)"
	FAIL_REGEX "%[0-9]+[^:\r\n]*: [^\r\n]*p\\[4\\]|${TAU_REPL_DEFAULT_FAIL_REGEX}"
	TIMEOUT 60)
add_repl_test(normalize_cmd-failed_body_expands_the_other_call_after
	"p[0](x) := x = 0. p[n](x) := p[n-2](x). normalize p[4](y) || p[1](y)"
	"%1[^:\r\n]*: [^\r\n]*p\\[1\\]\\(y\\)"
	FAIL_REGEX "%[0-9]+[^:\r\n]*: [^\r\n]*p\\[4\\]|${TAU_REPL_DEFAULT_FAIL_REGEX}"
	TIMEOUT 60)

# The rules sorted most specific first are u[4], w[n], f[0], f[n], u[n]. The
# round that rewrites w[5](0) brings in u[4](0) after the turn of u[4] and
# before that of u[n]; u[n] leaves it to u[4], which rewrites it to T in the
# next round, as the unfolding does. f[n] is u[n-1] || u[n-2]: F up to 4, T
# at 5 and 6, F from 7 on, so the value is F. (Applied alone, u[n] took
# u[4](0) and gave f[5] and f[6] as F; the value was F all the same.)
add_repl_test(normalize_cmd-fp_value_respects_rule_order
	"u[n](x) := F. w[n](x) := u[n-1](x). f[0](x) := F. f[n](x) := w[n](x) || u[n-2](x). u[4](x) := T. normalize f(0)"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|rror" TIMEOUT 120)
# The same rules, with f keeping each value of w: f[n] is f[n-1] || u[n-1],
# F up to 4 and T from 5 on, so the value is T. With u[n] applied alone to the
# u[4](0) that w[5] brings in, every step of f was F and so was the value.
add_repl_test(normalize_cmd-fp_value_respects_rule_order_kept
	"u[n](x) := F. w[n](x) := u[n-1](x). f[0](x) := F. f[n](x) := f[n-1](x) || w[n](x). u[4](x) := T. normalize f(0)"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|rror" TIMEOUT 120)
# A relation whose initial condition is a condition on its argument, called
# with constants that run through 32 values: a loop of period 32, so the
# fallback T.
set(_fp_cycle5 "r[0](x:bv[5]) := x = {0}:bv[5]. r[n](x:bv[5]) := r[n-1](x + {1}:bv[5])")
add_repl_test(normalize_cmd-fp_patterned_long_period
	"${_fp_cycle5}. normalize r({0}:bv[5]) fallback T"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|rror")
# Each of the 32 calls the state holds takes, at each index, one round of the
# rules from the values at the index before: about p^2 rewrites of the
# recursive rule for a period p (1552 here), not an unfolding down to index 0
# at each index, about p^3 (16928 here; at bv[8] that took minutes).
add_repl_test(normalize_cmd-fp_patterned_long_period_rule_rounds
	"${_fp_cycle5}. normalize r({0}:bv[5]) fallback T"
	"r\\[n\\]\\(x\\) := r\\[n-1\\]\\(x\\+{ 1 }:bv\\[5\\]\\)\\. hits: +[0-9]?[0-9]?[0-9]?[0-9][\r\n]"
	FAIL_REGEX "%1: F|rror" FLAGS --benchmarks true)
# The fixed point call itself takes one round of the rules at each index, from
# the value it had at the index before, like every other call the state holds:
# h[n]() := h[n-1]() + 1 at width 8 runs through 256 values, and unfolding the
# call at index i down to index 0 took i rounds (n(n+1)/2 hits of the recursive
# rule, 32896 here; the search took seconds). About 256 now, a hit count of
# at most 4 digits.
set(_fp_counter8 "h[0]():bv[8] := {0}:bv[8]. h[n]():bv[8] := h[n-1]() + {1}:bv[8]")
add_repl_test(normalize_cmd-fp_main_call_one_round_per_index
	"${_fp_counter8}. normalize (h() fallback {0}:bv[8]) = {0}:bv[8]"
	"h\\[n\\][^\r\n]*hits: +[0-9]?[0-9]?[0-9]?[0-9][\r\n]"
	FAIL_REGEX "%1: F|rror" FLAGS --benchmarks true TIMEOUT 120)
# The answer of the same call is unchanged: the loop of 256 values gives the
# fallback.
add_repl_test(normalize_cmd-fp_main_call_long_period_fallback
	"${_fp_counter8}. normalize (h() fallback {0}:bv[8]) = {0}:bv[8]"
	"%1[^%]*: T" FAIL_REGEX "%1[^%]*: F|rror" TIMEOUT 120)
# Control: a call that settles prints its value, in the form the unfolding of
# the call gives (the value is unfolded in full once, for the result).
add_repl_test(normalize_cmd-fp_main_call_settles_keeps_value
	"h[0]():bv[8] := {7}:bv[8]. h[n]():bv[8] := h[n-1](). normalize h() fallback {0}:bv[8]"
	"%1: [^\r\n]*\\{ 7 \\}:bv\\[8\\]" FAIL_REGEX "%1: [^\r\n]*\\{ 0 \\}|rror" TIMEOUT 120)
# The calls the state holds have no count cap: max-enum-steps is retired and
# bounds nothing, so the loop of 32 values is found with it set to 10.
add_repl_test(normalize_cmd-fp_state_not_bounded_by_max_enum_steps
	"${_fp_cycle5}. normalize r({0}:bv[5]) fallback T"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|rror|holds more than"
	FLAGS --max-enum-steps 10)

# The same hang, one step removed: a FUNCTIONAL definition's argument types
# used to leak into the surrounding scope (open_same_type assigned in the
# current scope instead of opening one), so after defining g over :sbf y, an
# unrelated later call `k(y)` had its y typed :sbf while k's stored rule
# captures were :tau -- the rules silently never matched and the (predicate)
# fixpoint enumeration ran forever.
add_repl_test(normalize_cmd-fp_call_after_unrelated_function_def
	"g[0](y):sbf := 0. g[n](y):sbf := g[n-1](y)'. k[0](x) := x = 0. k[n](x) := k[n-1](x) && x != 1. normalize k(y)"
	": y = 0")

# A cast of a non-bitvector operand, or a cast result meeting a
# non-bitvector sibling, is rejected by type inference. Both used to reach
# the solver's cast translation and abort the process (Debug: "bv type must
# have explicit bitwidth"; Release: a core dump). The error IS the expected
# output, so NO_FAIL_REGEX.
add_repl_test(normalize_cmd-cast_of_sbf_operand_rejected
	"n (bv[8]) x:sbf = y:bv[8]" "Incompatible type information" NO_FAIL_REGEX)
add_repl_test(normalize_cmd-cast_of_tau_stream_rejected
	"n (bv[8]) i1[t]:tau = o1[t]:bv[8]" "Incompatible type information" NO_FAIL_REGEX)
add_repl_test(normalize_cmd-cast_result_meets_sbf_rejected
	"n ((bv[8]) x:bv[4]) & y:sbf = 0" "Incompatible type information" NO_FAIL_REGEX)

# A type conflict names the element that conflicts and the element that gave
# the type it conflicts with, in either order of writing, and never an element
# with no type of its own (x in the last case).
add_repl_test(normalize_cmd-type_conflict_names_both_elements
	"n x:sbf = y:bv[8]"
	"Incompatible type information in y, expected :sbf, found :bv\\[8\\] \\(x has :sbf\\)"
	NO_FAIL_REGEX)
add_repl_test(normalize_cmd-type_conflict_names_both_elements_reversed
	"n y:bv[8] = x:sbf"
	"Incompatible type information in y, expected :sbf, found :bv\\[8\\] \\(x has :sbf\\)"
	NO_FAIL_REGEX)
add_repl_test(normalize_cmd-type_conflict_names_the_element_that_gave_the_type
	"n x = y:sbf & z:bv[8]"
	"Incompatible type information in z, expected :sbf, found :bv\\[8\\] \\(y has :sbf\\)"
	NO_FAIL_REGEX)

# A constant that does not parse under its type: inference names the
# constant and the type, and the BA parser says why -- inside a cast's
# operand too, where the failure used to read as an untyped operand.
add_repl_test(normalize_cmd-unparsable_constant_named
	"n o1[t]:sbf = {x = 0}:sbf" "Unable to parse [{] x = 0 [}]" NO_FAIL_REGEX)
add_repl_test(normalize_cmd-unparsable_constant_gives_reason
	"n o1[t]:sbf = {x = 0}:sbf" "Unexpected '=' at 1:3" NO_FAIL_REGEX)
add_repl_test(normalize_cmd-unparsable_cast_operand_gives_reason
	"n (bv[16]) {300}:bv[8] = y:bv[16]"
	"the value does not fit in the width" NO_FAIL_REGEX)

# An arithmetic operator over a type without arithmetic operations is
# rejected by type inference, and the rejection names the type.
add_repl_test(normalize_cmd-arith_on_type_without_arith_ops_rejected
	"n x:sbf + y:sbf = 0" "The type :sbf has no arithmetic operations" NO_FAIL_REGEX)
# The result type of a cast types an untyped sibling: y is bv[8].
add_repl_test(normalize_cmd-cast_result_types_untyped_sibling
	"enable print-types. n (bv[8]) x:bv[4] = y" "%1: [^\r\n]*y:bv\\[8\\]")

# A cast to the type its operand already has is the operand. x = 0 and
# x != 0 contradict each other, so the sat answers are F; 5/2 lies between
# 2 and 3. Each atom types x itself: an occurrence inside a cast does not
# type the occurrences outside it. The browser REPL page echoes the command,
# so a cast is looked for in the answer only.
add_repl_test(normalize_cmd-identity_cast_qlt
	"n x:qlt < (qlt) y:qlt" "%1[^%]*: x:qlt < y" NO_TRACE FAIL_REGEX "Error|%1[^\n]*[(]qlt[)]")
add_repl_test(normalize_cmd-identity_cast_sbf_sat
	"sat ex x ((sbf) x:sbf = 0 && x:sbf != 0)" "%1[^%]*: F" NO_TRACE FAIL_REGEX "Error|UNKNOWN")
add_repl_test(normalize_cmd-identity_cast_qint_sat
	"sat ex x ((qint) x:qint = 0 && x:qint != 0)" "%1[^%]*: F" NO_TRACE FAIL_REGEX "Error|UNKNOWN")
add_repl_test(normalize_cmd-identity_cast_qlt_solve
	"solve (qlt) x:qlt < {3}:qlt && x > {2}:qlt" "x := \\{ 5/2 \\}:qlt" NO_TRACE
	FAIL_REGEX "Error|UNKNOWN")
# bitvectors folded their own identity casts already: the control
add_repl_test(normalize_cmd-identity_cast_bv
	"n (bv[8]) x:bv[8] = {0}:bv[8]" "%1[^%]*: x:bv\\[8\\] = 0" NO_TRACE FAIL_REGEX "Error|[(]bv")

# GitHub #120: a chain of bitvector definitions read by two guards folds to
# constants in either conjunct order (the equality propagation orders the
# assignments by dependency).
add_repl_test(normalize_cmd_definition_chain_forward  "n (s:bv[8] = { 215 }:bv[8] ^ { 24 }:bv[8] ^ { 53 }:bv[8] ^ { 55 }:bv[8]) && (l:bv[8] = { 0 }:bv[8] + s:bv[8]) && (n:bv[8] = (l:bv[8] ^ (l:bv[8] << { 3 }:bv[8])) ^ ((l:bv[8] ^ (l:bv[8] << { 3 }:bv[8])) >> { 5 }:bv[8])) && (d:bv[8] = (n:bv[8] % { 6 }:bv[8]) + { 1 }:bv[8]) && (({ 53 }:bv[8] + d:bv[8] > { 42 }:bv[8]) || (w:bv[8] = { 42 }:bv[8])) && (({ 53 }:bv[8] + d:bv[8] !> { 42 }:bv[8]) || (w:bv[8] = { 53 }:bv[8] + d:bv[8]))" "w = { 58 }:bv")
add_repl_test(normalize_cmd_definition_chain_reversed "n (d:bv[8] = (n:bv[8] % { 6 }:bv[8]) + { 1 }:bv[8]) && (n:bv[8] = (l:bv[8] ^ (l:bv[8] << { 3 }:bv[8])) ^ ((l:bv[8] ^ (l:bv[8] << { 3 }:bv[8])) >> { 5 }:bv[8])) && (l:bv[8] = { 0 }:bv[8] + s:bv[8]) && (s:bv[8] = { 215 }:bv[8] ^ { 24 }:bv[8] ^ { 53 }:bv[8] ^ { 55 }:bv[8]) && (({ 53 }:bv[8] + d:bv[8] > { 42 }:bv[8]) || (w:bv[8] = { 42 }:bv[8])) && (({ 53 }:bv[8] + d:bv[8] !> { 42 }:bv[8]) || (w:bv[8] = { 53 }:bv[8] + d:bv[8]))" "w = { 58 }:bv")

# GitHub #188: the order of qlt has no ends, so no point is above or below
# every other one. (A bare 0 or 1 in a qlt term is refused, see ba_constants.)
add_repl_test(normalize_cmd-qlt_no_greatest_point
	"normalize ex x:qlt all y:qlt (y <= x)" ": F")
add_repl_test(normalize_cmd-qlt_no_least_point
	"normalize ex x:qlt all y:qlt (x <= y)" ": F")
add_repl_test(normalize_cmd-qlt_always_a_greater_point
	"normalize all x:qlt ex y:qlt (x < y)" ": T")

# GitHub #189: a closed conjunct that does not mention the variable under
# elimination (here the inner scope, folded to `ex z F`) is not dropped by the
# interval collector; the outer closed scope declines instead of reading T.
add_repl_test(normalize_cmd-qlt_closed_conjunct_not_dropped
	"normalize ex x:qlt ex z:qlt all w:qlt ((x != w && (x > w || z > x) && z >= x) || (x = w && z < x))" ": F")
add_repl_test(normalize_cmd-qlt_nested_equiv_valid
	"normalize all x:qlt all z:qlt ex w:qlt (((x != w) && ((x > w) || (z > x))) <-> (z < x))" ": T")
add_repl_test(normalize_cmd-qlt_nested_xor_unsat
	"normalize ex x:qlt ex z:qlt all w:qlt (((x != w) && ((x > w) || (z > x))) ^^ (z < x))" ": F")

# GitHub #187: a compound term over a qlt variable is a type error now: qlt
# is no Boolean algebra.
add_repl_test(normalize_cmd-qlt_compound_term_is_refused
	"normalize ex x:qlt ((x & {3}:qlt) < {1}:qlt && x > {5}:qlt)"
	"The type :qlt is not a Boolean algebra" FAIL_REGEX "%[0-9]+:" NO_TRACE)

# GitHub #183: Boole's elimination law does not hold for arithmetic, so a
# bitvector variable under `-` keeps its binder for the solver paths
add_repl_test(normalize_cmd-issue183_sub_true
	"normalize all x:bv[3] ((x:bv[3] != {6}:bv[3]) || (ex y:bv[3] ((x:bv[3] & {1}:bv[3]) = (y:bv[3] - {2}:bv[3]))))." "%1[^%]*: T")
add_repl_test(normalize_cmd-issue183_sub_false
	"normalize all x:bv[2] ((x:bv[2] = {0}:bv[2]) -> (ex y:bv[2] ((x:bv[2] | (y:bv[2] & {2}:bv[2])) = (y:bv[2] - {3}:bv[2]))))." "%1[^%]*: F")
set(_issue183_cmd "normalize all x:bv[3] ((x:bv[3] != {6}:bv[3]) || (ex y:bv[3] ((x:bv[3] & {1}:bv[3]) = (y:bv[3] - {2}:bv[3]))))")
foreach(_s 0 2)
	add_repl_test(normalize_cmd-issue183_sub_true_splits${_s} "${_issue183_cmd}"
		"%1[^%]*: T" NO_TRACE TIMEOUT 60
		FLAGS --preprocessing=false --bv-widening=false
			--bv-quantifier-free-decision=false --block-max-splits=${_s})
endforeach()

# GitHub #185: min/max are built-ins under a cast, a complement and a
# juxtaposed conjunction, and their printed form reads back the same
add_repl_test(normalize_cmd-issue185_cast_max_sat
	"sat ((bv[4]) max(<:y>:bv[3], {1}:bv[3])) = {2}:bv[4]." "%1[^%]*: T")
add_repl_test(normalize_cmd-issue185_cast_max_valid
	"valid ((bv[4]) max(<:y>:bv[3], {1}:bv[3])) != {2}:bv[4]." "%1[^%]*: F")
add_repl_test(normalize_cmd-issue185_cast_max_solve
	"solve ((bv[4]) max(y:bv[3], {1}:bv[3])) = {2}:bv[4]." "y := \\{ 2 \\}:bv\\[3\\]")
add_repl_test(normalize_cmd-issue185_complement_min_sat
	"sat min(<:x>:bv[2], {2}:bv[2])' = {2}:bv[2]." "%1[^%]*: T")
add_repl_test(normalize_cmd-issue185_printed_complement_min_sat
	"sat min(<:x>, { 2 }:bv[2])' = { 2 }:bv[2]." "%1[^%]*: T")
add_repl_test(normalize_cmd-issue185_juxtaposed_min_printed
	"normalize x:bv[2] min(x:bv[2], {2}:bv[2]) = {2}:bv[2]." "x min\\(x")
add_repl_test(normalize_cmd-issue185_juxtaposed_min_sat
	"sat <:x>:bv[2] min(<:x>:bv[2], {2}:bv[2]) = {2}:bv[2]." "%1[^%]*: T")

# With widening, normalize prints the cast that keeps a side at the width
# its atom was given when the side wraps there: a shift by a variable
# amount, and a subtraction under an operator that grows. The cast changes
# no value. The printed formula, parsed afresh with the types of its
# variables written in (the print leaves them out), normalizes to itself.
# A shift by a literal, which prints as a product, and a subtraction with
# nothing growing around it get no cast.
add_multiline_repl_test(normalize_cmd-bv_widened_variable_shift_is_pinned
	"%1: z !< \\(bv\\[8\\]\\) \\(x:bv\\[8\\]<<y:bv\\[8\\]\\)\n.*%1: z !< \\(bv\\[8\\]\\) \\(x:bv\\[8\\]<<y:bv\\[8\\]\\)\n"
	"n x:bv[8] << y <= z"
	"n z:bv[8] !< (bv[8]) (x:bv[8] << y:bv[8])"
	FLAGS --bv-widening REQUIRES bv)
add_multiline_repl_test(normalize_cmd-bv_widened_variable_shift_under_sum_is_pinned
	"%1: \\(bv\\[9\\]\\) k:bv\\[8\\] !< \\(bv\\[9\\]\\) \\(\\(bv\\[9\\]\\) z:bv\\[8\\]\\+\\(\\(bv\\[9\\]\\) x:bv\\[8\\]<<\\(bv\\[9\\]\\) y:bv\\[8\\]\\)\\)\n.*%1: \\(bv\\[9\\]\\) k:bv\\[8\\] !< \\(bv\\[9\\]\\) \\(\\(bv\\[9\\]\\) z:bv\\[8\\]\\+\\(\\(bv\\[9\\]\\) x:bv\\[8\\]<<\\(bv\\[9\\]\\) y:bv\\[8\\]\\)\\)\n"
	"n (x:bv[8] << y) + z <= k"
	"n (bv[9]) k:bv[8] !< (bv[9]) ((bv[9]) z:bv[8] + ((bv[9]) x:bv[8] << (bv[9]) y:bv[8]))"
	FLAGS --bv-widening REQUIRES bv)
add_multiline_repl_test(normalize_cmd-bv_widened_subtraction_under_sum_is_pinned
	"%1: \\(bv\\[9\\]\\) k:bv\\[8\\] !< \\(bv\\[9\\]\\) \\(\\(bv\\[9\\]\\) z:bv\\[8\\]\\+\\(bv\\[9\\]\\) x:bv\\[8\\]-\\(bv\\[9\\]\\) y:bv\\[8\\]\\)\n.*%1: \\(bv\\[9\\]\\) k:bv\\[8\\] !< \\(bv\\[9\\]\\) \\(\\(bv\\[9\\]\\) z:bv\\[8\\]\\+\\(bv\\[9\\]\\) x:bv\\[8\\]-\\(bv\\[9\\]\\) y:bv\\[8\\]\\)\n"
	"n (x:bv[8] - y) + z <= k"
	"n (bv[9]) k:bv[8] !< (bv[9]) ((bv[9]) z:bv[8] + (bv[9]) x:bv[8] - (bv[9]) y:bv[8])"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(normalize_cmd-bv_widened_literal_shift_is_not_pinned
	"n x:bv[8] << {3}:bv[8] <= z"
	"%1: \\(bv\\[11\\]\\) z:bv\\[8\\] !< \\{ 8 \\}:bv\\[11\\]\\*\\(bv\\[11\\]\\) x:bv\\[8\\]\n"
	FLAGS --bv-widening REQUIRES bv)
# a written amount past size_t is a literal too, which the digit argument
# moves down: 65 bits of x and z, one summand a side and 2 more keep the
# comparison at 68, and 2^68 is 295147905179352825856
add_repl_test(normalize_cmd-bv_widened_huge_literal_shift_moves_down
	"n x:bv[65] << {18446744073709551616}:bv[65] <= z"
	"%1: .*\\{ 295147905179352825856 \\}:bv\\[133\\]\\*\\(bv\\[133\\]\\) x:bv\\[65\\]"
	FAIL_REGEX "required width exceeds"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(normalize_cmd-bv_widened_plain_subtraction_is_not_pinned
	"n x:bv[8] - y <= z" "%1: z:bv\\[8\\] !< x-y\n"
	FLAGS --bv-widening REQUIRES bv)
# widening off: no cast anywhere
add_repl_test(normalize_cmd-bv_modular_variable_shift
	"n (x:bv[8] << y) + z <= k" "%1: k:bv\\[8\\] !< \\(x<<y\\)\\+z\n"
	FLAGS --bv-widening=false REQUIRES bv)
# With widening, both comparisons of an interval are printed at the one
# width the interval needs, three bits for the sum here. The lower
# comparison used to stay at two bits.
add_repl_test(normalize_cmd-bv_widened_interval_has_one_width
	"n {2}:bv[2] <= (x:bv[2] - {3}:bv[2]) <= ({3}:bv[2] + y:bv[2])"
	"%1: .*\\{ 2 \\}:bv\\[3\\]"
	FAIL_REGEX "\\{ 2 \\}:bv\\[2\\]|exceeds"
	FLAGS --bv-widening REQUIRES bv)
# the same with a definition call as the lower endpoint: the interval is
# widened once the call is expanded, as one atom
add_multiline_repl_test(normalize_cmd-bv_widened_interval_with_a_call_has_one_width
	"%[0-9]+: .*\\{ 2 \\}:bv\\[3\\]"
	"g(x:bv[2]) := x:bv[2]."
	"n g({2}:bv[2]) <= (x:bv[2] - {3}:bv[2]) <= ({3}:bv[2] + y:bv[2])"
	FAIL_REGEX "\\{ 2 \\}:bv\\[2\\]|exceeds"
	FLAGS --bv-widening REQUIRES bv)
# widening off: every comparison at the two bits of the sides
add_repl_test(normalize_cmd-bv_modular_interval
	"n {2}:bv[2] <= (x:bv[2] - {3}:bv[2]) <= ({3}:bv[2] + y:bv[2])"
	"%1: .*\\{ 2 \\}:bv\\[2\\]"
	FAIL_REGEX "bv\\[3\\]"
	FLAGS --bv-widening=false REQUIRES bv)
# A cast the user writes is not a width the pass chose. The sum of two
# three-bit casts needs four bits, at which the shift by a variable amount
# runs: for x = 2, y = 0 it is 0 = 8. Under a cast the user wrote around it,
# the shift runs at three bits, 0 = 0. No three-bit y but 1 squares to 1
# exactly, though 3 * 3 wraps to 1 at three bits.
add_repl_test(normalize_cmd-bv_widened_user_casts_are_not_the_chosen_width
	"n ex x:bv[2] ex y:bv[1] (x = {2}:bv[2] && y = 0 && ((bv[3]) y:bv[1] + (bv[3]) y:bv[1]) = (((bv[3]) x:bv[2]) << (bv[3]) x:bv[2]))"
	"%1: F\n" FLAGS --bv-widening REQUIRES bv)
add_repl_test(normalize_cmd-bv_widened_user_pinned_shift_keeps_its_width
	"n ex x:bv[2] ex y:bv[1] (x = {2}:bv[2] && y = 0 && ((bv[3]) y:bv[1] + (bv[3]) y:bv[1]) = (bv[3]) (((bv[3]) x:bv[2]) << (bv[3]) x:bv[2]))"
	"%1: T\n" FLAGS --bv-widening REQUIRES bv)
add_repl_test(normalize_cmd-bv_widened_user_cast_product_is_exact
	"n ex y:bv[2] (y != {1}:bv[2] && (bv[3]) y:bv[2] * (bv[3]) y:bv[2] = {1}:bv[3])"
	"%1: F\n" FLAGS --bv-widening REQUIRES bv)

# GitHub #148: a disequality next to a qlt variable pinned to one value is kept,
# not dropped as harmless over a dense order.
add_repl_test(normalize_cmd-qlt_pinned_neq_sat
	"sat ex a (a:qlt = {1}:qlt && (ex x ({1}:qlt <= x:qlt && x:qlt <= {1}:qlt && x:qlt != a:qlt)))" ": F")
add_repl_test(normalize_cmd-qlt_pinned_neq_valid
	"valid ex x (<:a>:qlt <= x:qlt && x:qlt <= <:a>:qlt && x:qlt != <:b>:qlt)" ": F")
add_repl_test(normalize_cmd-qlt_pinned_neq_solve
	"solve a:qlt = {1}:qlt && (ex x ({1}:qlt <= x:qlt && x:qlt <= {1}:qlt && x:qlt != a:qlt))" "no solution" NO_FAIL_REGEX)
add_repl_test(normalize_cmd-qlt_pinned_neq_closed
	"normalize ex a:qlt ex b:qlt ex c:qlt ((((a <= c) && (c <= a) && (b <= c)) || ((a <= c) && (c <= a) && (b < c))) && (c != a))" ": F")
add_repl_test(normalize_cmd-qlt_pinned_neq_residual
	"normalize ex x:qlt (a:qlt <= x && x <= a && x != b:qlt)" ": a:qlt != b")

# GitHub #149: fex / fall are evaluated before any substitution can cross their
# binder, on every command, so a binder never captures a variable of the same
# name outside it.
add_repl_test(normalize_cmd-fall_binder_not_captured
	"normalize ((fall y (x | y)) & y) = 0" ": (xy|yx) = 0")
add_repl_test(normalize_cmd-fex_binder_solve
	"solve b = 0 && (fex b (a & b)) != 0" "a := \\{ T \\}")
add_repl_test(normalize_cmd-fex_equals_body
	"normalize (fex y (x & y)) = x" ": T")

# GitHub #148 follow-up: disequalities beside one lower and one upper bound are
# eliminated by density, ex x (L <= x <= U && x != c) being
# L < U || (L = U && L != c), and L < U when a bound is strict.
add_repl_test(normalize_cmd-qlt_density_residual
	"normalize ex x:qlt (a:qlt <= x && x <= b:qlt && x != c:qlt)" ": a:qlt < b \\|\\| a:qlt = b && [ab]:qlt != c")
add_repl_test(normalize_cmd-qlt_density_strict
	"normalize ex x:qlt (a:qlt < x && x <= b:qlt && x != c:qlt && x != d:qlt)" ": a:qlt < b\n")
add_repl_test(normalize_cmd-qlt_density_closed_some
	"normalize ex a:qlt ex b:qlt ex x:qlt (a <= x && x <= b && x != a && x != b)" ": T")
add_repl_test(normalize_cmd-qlt_density_closed_all
	"normalize all a:qlt all b:qlt ex x:qlt (a <= x && x <= b && x != a && x != b)" ": F")
add_repl_test(normalize_cmd-qlt_density_point_excluded
	"sat ex a, b, c (a:qlt = b:qlt && c:qlt = a:qlt && (ex x:qlt (a <= x && x <= b && x != c)))" ": F")
add_repl_test(normalize_cmd-qlt_density_point_kept
	"sat ex a, b, c (a:qlt = b:qlt && (ex x:qlt (a <= x && x <= b && x != c:qlt)))" ": T")
add_repl_test(normalize_cmd-qlt_density_equivalence
	"valid all a:qlt all b:qlt all c:qlt ((ex x:qlt (a <= x && x <= b && x != c)) <-> (a < b || (a = b && a != c)))" ": T")
# GitHub #185: a bare min/max is the built-in, not a function call, as the
# whole right-hand side of a definition and as a fixed-point fallback
add_repl_test(normalize_cmd-issue185_definition_max
	"g(x:bv[2]) := max(x:bv[2], {2}:bv[2]). normalize g({0}:bv[2]) = {2}:bv[2]." "%1[^%]*: T")
add_repl_test(normalize_cmd-issue185_definition_min
	"g(x:bv[2]) := min(x:bv[2], {2}:bv[2]). normalize g({3}:bv[2]) = {2}:bv[2]." "%1[^%]*: T")
add_repl_test(normalize_cmd-issue185_definition_ref_kept
	"f(x, y) := x | y. g(x) := f(x, x). normalize g(a) = 0." "%1[^%]*: a = 0")
add_repl_test(normalize_cmd-issue185_fallback_max
	"g[0](x:bv[2]) := {0}:bv[2]. g[n](x:bv[2]) := g[n-1](x:bv[2])'. normalize (g({1}:bv[2]) fallback max({0}:bv[2], {2}:bv[2])) = {2}:bv[2]." "%1[^%]*: T")

# The zero test and the test for one of a constant whose formula refers to
# absolute time are decided on the formula as a whole, every statement of it
# from step 0 on: `always o2[t] = 1` asks o2[0] = 1 beside a read of o1[t-2],
# and `[t < 2] -> i1[t] = 0` asks an input to be 0. The test for one is
# validity (every program realizes it; one Boolean algebra, 21 Dec 2026).
add_repl_test(normalize_cmd-tau_absolute_time_zero "set charvar off. normalize { (always o2[t] = 1) && (always o1[t-2] = 0) && (sometimes ([t > 0] && o2[t-1] = 0)) }:tau = 0" ": T")
# without the constraint a past with o2[-1] = 0 meets the sometimes at step 0
add_repl_test(normalize_cmd-tau_absolute_time_past_nonzero "set charvar off. normalize { (always o2[t] = 1) && (always o1[t-2] = 0) && (sometimes o2[t-1] = 0) }:tau = 0" ": F")
add_repl_test(normalize_cmd-tau_absolute_time_one "set charvar off. normalize { sometimes ((o1[t-2] != 0 && [t < 2]) || (o3[t] = o3[1] && i1[t] = o3[t-1]) || (o4[1] = 0 && [t >= 3])) }:tau = 1" ": F" REQUIRES ltlsynt)
add_repl_test(normalize_cmd-tau_absolute_time_fixed_point_zero "set charvar off. normalize { (always (o2[0] = 0 && o2[t] = 1)) && (always o1[t-2] = 0) }:tau = 0" ": T")
add_repl_test(normalize_cmd-tau_absolute_time_constraint_zero "set charvar off. normalize { (always ([t < 2] -> i1[t] = 0)) && (always ((o4[t-2] = 1 && o1[t] = o4[t-2]) -> o1[t] = 1)) }:tau = 0" ": T")

# GitHub #197: a qlt variable y is a point; the meets of the earlier set
# language read as comparisons: `({3} & y) != 0` is `y = {3}`, `({3} & y')
# != 0` is `y != {3}`, and `({[0,1]} & y') != 0` holds for every y.
add_repl_test(normalize_cmd-qlt_point_meet_ex
	"normalize ex y:qlt (y = {3}:qlt && y != {3}:qlt)" ": F")
add_repl_test(normalize_cmd-qlt_point_meet_valid
	"valid all y:qlt (y != {3}:qlt || y = {3}:qlt)" ": T")
add_repl_test(normalize_cmd-qlt_point_meet_sat
	"sat ex y:qlt (y = {3}:qlt && y != {3}:qlt)" ": F")
add_repl_test(normalize_cmd-qlt_point_meet_one_side
	"normalize ex y:qlt (y = {3}:qlt && y = {3}:qlt)" ": T")
add_repl_test(normalize_cmd-qlt_point_meet_all_either
	"normalize all y:qlt (y = {3}:qlt || y != {3}:qlt)" ": T")
add_repl_test(normalize_cmd-qlt_point_meet_subst_same
	"normalize {3}:qlt = {3}:qlt && {3}:qlt != {3}:qlt" ": F")
add_repl_test(normalize_cmd-qlt_point_meet_subst_other
	"normalize {3}:qlt = {5}:qlt && {3}:qlt != {5}:qlt" ": F")
# A point witness decides an existential, a point counterexample a universal.
add_repl_test(normalize_cmd-qlt_interval_meet_ex
	"normalize ex y:qlt ({0}:qlt <= y && y <= {1}:qlt && ex z:qlt ({0}:qlt <= z && z <= {1}:qlt && z != y))" ": T")
add_repl_test(normalize_cmd-qlt_interval_meet_all
	"normalize all y:qlt (y < {0}:qlt || y > {1}:qlt)" ": F")
add_repl_test(normalize_cmd-qlt_two_points_meet_ex
	"normalize ex y:qlt (y = {3}:qlt && y != {5}:qlt)" ": T")
add_repl_test(normalize_cmd-qlt_two_points_meet_all
	"normalize all y:qlt (y != {3}:qlt || y = {5}:qlt)" ": F")
add_repl_test(normalize_cmd-qlt_point_interval_meet_ex
	"normalize ex y:qlt (y = {3}:qlt && ex z:qlt ({0}:qlt <= z && z <= {1}:qlt && z != y))" ": T")
add_repl_test(normalize_cmd-qlt_point_interval_meet_all
	"normalize all y:qlt (y != {3}:qlt)" ": F")
# A point is not both 3 and 5, whatever x is, and a point above 5 is not 3.
add_repl_test(normalize_cmd-qlt_two_points_meet_both
	"normalize ex y:qlt (y = {3}:qlt && y = {5}:qlt)" ": F")
add_repl_test(normalize_cmd-qlt_point_meet_open
	"normalize ex y:qlt (y = {3}:qlt && y != {3}:qlt && x:qlt = y)" ": F")
add_repl_test(normalize_cmd-qlt_point_meet_order
	"normalize ex y:qlt (y > {5}:qlt && y != {3}:qlt)" ": T")
add_repl_test(normalize_cmd-qlt_point_meet_order_empty
	"normalize ex y:qlt (y < {1}:qlt && y > {5}:qlt && y = {3}:qlt)" ": F")
# Excluding finitely many values leaves one, and the necessary condition's F
# stands.
add_repl_test(normalize_cmd-qlt_excluded_values_ex
	"normalize ex o:qlt (o != {0}:qlt && o != i:qlt)" ": T")
add_repl_test(normalize_cmd-qlt_excluded_vars_ex
	"normalize ex x:qlt (x != a:qlt && x != b:qlt)" ": T")
add_repl_test(normalize_cmd-qlt_pinned_and_excluded_ex
	"normalize ex b:qlt (b != {0}:qlt && b = {0}:qlt)" ": F")

# qlt variables and constants are points. A quantifier is decided by one point
# per cell of the constants' endpoints.
add_repl_test(normalize_cmd-qlt_points_equals_two_points
	"normalize ex x:qlt (x = {0}:qlt && x = {1}:qlt)" ": F")
add_repl_test(normalize_cmd-qlt_points_equals_point
	"normalize ex x:qlt (x = {1/2}:qlt)" ": T")
add_repl_test(normalize_cmd-qlt_points_equal_and_not
	"normalize ex x:qlt ex y:qlt (x = y && x != y)" ": F")
add_repl_test(normalize_cmd-qlt_points_equality_residual
	"normalize ex x:qlt (x = y:qlt && x = z:qlt && y != z)" ": F")
add_repl_test(normalize_cmd-qlt_points_interval_cell_ex
	"normalize ex x:qlt ({0}:qlt <= x && x <= {1}:qlt && x > {1/2}:qlt)" ": T")
add_repl_test(normalize_cmd-qlt_points_interval_cell_all
	"normalize all x:qlt (({0}:qlt < x && x < {1}:qlt) -> x < {1}:qlt)" ": T")
add_repl_test(normalize_cmd-qlt_points_interval_cell_all_f
	"normalize all x:qlt (({0}:qlt <= x && x <= {1}:qlt) -> x < {1}:qlt)" ": F")
# x = 3 lies in [2, 4], which holds other points too.
add_repl_test(normalize_cmd-qlt_points_membership_f
	"normalize ex x:qlt (x = {3}:qlt && all z:qlt (({2}:qlt <= z && z <= {4}:qlt) -> z = x))" ": F")
add_repl_test(normalize_cmd-qlt_points_membership_t
	"normalize ex x:qlt (x = {3}:qlt && ex z:qlt ({2}:qlt <= z && z <= {4}:qlt && z != x))" ": T")
add_repl_test(normalize_cmd-qlt_points_two_vars_order
	"normalize ex x:qlt ex y:qlt (x < y && {0}:qlt <= x && x <= {1}:qlt && {2}:qlt <= y && y <= {3}:qlt)" ": T")
add_repl_test(normalize_cmd-qlt_points_two_vars_order_f
	"normalize ex x:qlt ex y:qlt (x > y && {0}:qlt <= x && x <= {1}:qlt && {2}:qlt <= y && y <= {3}:qlt)" ": F")
add_repl_test(normalize_cmd-qlt_points_all_ex
	"normalize all x:qlt ex y:qlt (x < y && {0}:qlt <= y && y <= {1}:qlt)" ": F")
# With one other free variable the answer is a formula over it: comparisons
# of its point with the ends of the cells that work.
add_repl_test(normalize_cmd-qlt_points_residual_membership
	"normalize ex x:qlt (x > y:qlt && (x = {0}:qlt || x = {1}:qlt))" "%[0-9]+: [^\\n]*y < \\{ 1 \\}:qlt" FAIL_REGEX "inf|Error")
add_repl_test(normalize_cmd-qlt_points_residual_point
	"normalize ex x:qlt (x = y:qlt && (y = {3}:qlt || y = {5}:qlt) && x != {5}:qlt)" "y = \\{ 3 \\}:qlt|\\{ 3 \\}:qlt = y" FAIL_REGEX "inf|Error")
add_repl_test(normalize_cmd-qlt_points_qelim
	"qelim ex x:qlt (x = {0}:qlt && x = {1}:qlt)" ": F")
add_repl_test(normalize_cmd-qlt_points_sat
	"sat ex x:qlt (x = {0}:qlt && x = {1}:qlt)" ": F")

# The order of the earlier set language (every point of one side against every
# point of the other) is written with quantified points.
add_repl_test(normalize_cmd-qlt_order_sets_lt_open
	"normalize all a:qlt all b:qlt (({0}:qlt <= a && a <= {1}:qlt && {1}:qlt < b && b < {2}:qlt) -> a < b)" ": T")
add_repl_test(normalize_cmd-qlt_order_sets_lt_closed
	"normalize all a:qlt all b:qlt (({0}:qlt <= a && a <= {1}:qlt && {1}:qlt <= b && b < {2}:qlt) -> a < b)" ": F")
add_repl_test(normalize_cmd-qlt_order_sets_lteq
	"normalize all a:qlt all b:qlt (({0}:qlt <= a && a <= {1}:qlt && {1}:qlt <= b && b < {2}:qlt) -> a <= b)" ": T")
add_repl_test(normalize_cmd-qlt_order_sets_lteq_self
	"normalize all a:qlt all b:qlt (({0}:qlt <= a && a <= {1}:qlt && {0}:qlt <= b && b <= {1}:qlt) -> a <= b)" ": F")
add_repl_test(normalize_cmd-qlt_order_constants_point_self
	"normalize {1}:qlt <= {1}:qlt" ": T")
add_repl_test(normalize_cmd-qlt_order_sets_gt_union
	"normalize all a:qlt all b:qlt (((({0}:qlt <= a && a <= {1}:qlt) || ({5}:qlt <= a && a <= {6}:qlt)) && {-1}:qlt < b && b < {0}:qlt) -> a > b)" ": T")
add_repl_test(normalize_cmd-qlt_order_sets_gteq_union
	"normalize all a:qlt all b:qlt (((({0}:qlt <= a && a <= {1}:qlt) || ({5}:qlt <= a && a <= {6}:qlt)) && {2}:qlt <= b && b <= {3}:qlt) -> a >= b)" ": F")
add_repl_test(normalize_cmd-qlt_order_lt_open
	"normalize ex x:qlt (x <= {0}:qlt && x >= {0}:qlt)" ": T")
add_repl_test(normalize_cmd-qlt_order_lt_closed
	"normalize ex x:qlt (x < {0}:qlt && x >= {0}:qlt)" ": F")
add_repl_test(normalize_cmd-qlt_order_lteq_open
	"normalize ex x:qlt ({0}:qlt < x && x <= {0}:qlt)" ": F")
add_repl_test(normalize_cmd-qlt_order_lteq_below
	"normalize ex x:qlt ({-1}:qlt < x && x <= {0}:qlt)" ": T")
add_repl_test(normalize_cmd-qlt_order_gt_closed
	"normalize ex x:qlt (x > {3}:qlt && x <= {3}:qlt)" ": F")
add_repl_test(normalize_cmd-qlt_order_gteq_closed
	"normalize ex x:qlt (x >= {3}:qlt && x <= {3}:qlt)" ": T")
add_repl_test(normalize_cmd-qlt_order_is_total
	"normalize all x:qlt (x > {1}:qlt || x <= {1}:qlt)" ": T")
add_repl_test(normalize_cmd-qlt_order_residual
	"normalize ex x:qlt (x > y:qlt && x <= {0}:qlt)" ": y < \\{ 0 \\}:qlt" FAIL_REGEX "inf|Error")

# A named point is the constant of its name (`<:c>:qlt`), whose value belongs
# to the model: normalization decides a comparison that has the same truth for
# every value of c, and keeps the others.
add_repl_test(normalize_cmd-qlt_named_neq_kept
	"normalize {c}:qlt != {0}:qlt" "%1[^%]*: <:c>:qlt != \\{ 0 \\}:qlt[\r\n]")
add_repl_test(normalize_cmd-qlt_named_eq_kept
	"normalize {c}:qlt = {0}:qlt" "%1[^%]*: <:c>:qlt = \\{ 0 \\}:qlt[\r\n]")
add_repl_test(normalize_cmd-qlt_named_self
	"normalize {c}:qlt = {c}:qlt" "%1[^%]*: T")
add_repl_test(normalize_cmd-qlt_named_order_self
	"normalize {c}:qlt < {c}:qlt" "%1[^%]*: F")
add_repl_test(normalize_cmd-qlt_named_ex_point
	"normalize ex x:qlt (x = {c}:qlt)" "%1[^%]*: T")
add_repl_test(normalize_cmd-qlt_named_ex_either
	"normalize ex x:qlt (x > {c}:qlt || x <= {c}:qlt)" "%1[^%]*: T")
# with a finite endpoint as well the cells place c against it
add_repl_test(normalize_cmd-qlt_named_and_finite_uniform
	"normalize ex x:qlt (x > {c}:qlt && x > {0}:qlt)" "%1[^%]*: T")
add_repl_test(normalize_cmd-qlt_named_and_finite_kept
	"normalize ex x:qlt (x < {c}:qlt && x > {0}:qlt)" "%1[^%]*: \\{ 0 \\}:qlt < <:c>:qlt[\r\n]")
add_repl_test(normalize_cmd-qlt_named_residual
	"normalize ex x:qlt (x > y:qlt && x < {c}:qlt)" "%1[^%]*: y < <:c>:qlt" FAIL_REGEX "inf|Error")
# A formula of such comparisons alone that holds for every value of the names
# is T.
add_repl_test(normalize_cmd-qlt_named_ground_either
	"normalize {c}:qlt < {d}:qlt || {d}:qlt <= {c}:qlt" "%1[^%]*: T")
# An order cycle holds for no value of the names: F, as sat answers it
# (test_repl-qlt_named_points.cmake, qlt_named-order_cycle).
add_repl_test(normalize_cmd-qlt_named_ground_both
	"normalize {c}:qlt < {d}:qlt && {d}:qlt < {c}:qlt" "%1[^%]*: F[\r\n]")
add_repl_test(normalize_cmd-qlt_named_ground_kept
	"normalize {c}:qlt < {d}:qlt" "%1[^%]*: <:c>:qlt < <:d>:qlt[\r\n]")
# A point between two names exists when they are in order: a formula over the
# names, kept.
add_repl_test(normalize_cmd-qlt_named_between_kept
	"normalize !(ex x:qlt ({c}:qlt < x && x < {d}:qlt))" "%1[^%]*: <:c>:qlt !< <:d>:qlt[\r\n]")
add_repl_test(normalize_cmd-qlt_named_between_closed_kept
	"normalize ex x:qlt ({c}:qlt <= x && x <= {d}:qlt)" "%1[^%]*: <:d>:qlt !< <:c>:qlt[\r\n]")
# a named point always exists: the old `{[c, c]}:qlt = 0` is F
add_repl_test(normalize_cmd-qlt_named_point_exists
	"normalize !(ex x:qlt (x = {c}:qlt))" "%1[^%]*: F")
add_repl_test(normalize_cmd-qlt_named_between_or_ordered
	"normalize !(ex x:qlt ({c}:qlt < x && x < {d}:qlt)) || {c}:qlt < {d}:qlt" "%1[^%]*: T")
add_repl_test(normalize_cmd-qlt_named_between_and_unordered
	"normalize !(ex x:qlt ({c}:qlt < x && x < {d}:qlt)) && {c}:qlt < {d}:qlt" "%1[^%]*: F")
# [0,10] reaches past 5 whatever the named interval (a,1) is; the cells decide
# it with any number of names (with four it used to answer UNKNOWN, past the
# cap of qlt-cells-max-params).
add_repl_test(normalize_cmd-qlt_named_inner_pieces_lt
	"normalize all x:qlt ((({0}:qlt <= x && x <= {10}:qlt) || ({a}:qlt < x && x < {1}:qlt)) -> x < {5}:qlt)"
	"%1[^%]*: F")
add_repl_test(normalize_cmd-qlt_named_inner_pieces_lt_placed
	"normalize all x:qlt ((({0}:qlt <= x && x <= {10}:qlt) || ({a}:qlt < x && x < {1}:qlt) || ({b}:qlt < x && x < {2}:qlt) || ({c}:qlt < x && x < {3}:qlt)) -> x < {5}:qlt)"
	"%[0-9]+[^%]*: F")

# The cells take any number of names (three used to answer UNKNOWN), and
# qlt-cells-max-params and qlt-cells-budget, retired, change nothing: not a
# small value, not zero.
add_repl_test(normalize_cmd-qlt_cells_three_names_are_decided
	"normalize ex x:qlt (x > {a}:qlt && x < {b}:qlt && x != {c}:qlt) || {b}:qlt <= {a}:qlt" "%[0-9]+[^%]*: T" NO_TRACE FAIL_REGEX "UNKNOWN|Error")
add_repl_test(normalize_cmd-qlt_cells_max_params_has_no_effect
	"set qlt-cells-max-params 1. normalize ex x:qlt (x > {a}:qlt && x < {b}:qlt && x != {c}:qlt) || {b}:qlt <= {a}:qlt" "%[0-9]+[^%]*: T" NO_TRACE FAIL_REGEX "UNKNOWN|Error")
add_repl_test(normalize_cmd-qlt_cells_budget_has_no_effect
	"set qlt-cells-budget 1. normalize ex x:qlt (x > {a}:qlt && x < {b}:qlt && x != {c}:qlt) || {b}:qlt <= {a}:qlt" "%[0-9]+[^%]*: T" NO_TRACE FAIL_REGEX "UNKNOWN|Error")


# GitHub #148: an existential pinned to one point by non-strict bounds becomes
# the disequality it must satisfy there
add_repl_test(normalize_cmd-qlt_neq-constant_singleton
	"normalize ex x ({1}:qlt <= x:qlt && x:qlt <= {1}:qlt && x:qlt != a:qlt)"
	": (a != \\{ 1 \\}:qlt|\\{ 1 \\}:qlt != a)")
add_repl_test(normalize_cmd-qlt_neq-symbolic_singleton
	"normalize ex x (a:qlt <= x:qlt && x:qlt <= a:qlt && x:qlt != b:qlt)"
	": (a:qlt != b|b:qlt != a)")

# A bound variable left untyped when its scope closes is tau, and so is the
# free variable it equals: `y:sbf` outside the quantifier is a mismatch
# (README, type inference, example 4).
# The mismatch is the one message: no second, internal one follows it.
add_repl_test(normalize_cmd-quantifier_scope_type_mismatch
	"n (all x x = y) && x = y:sbf"
	"Incompatible type information in y, expected :tau, found :sbf"
	FAIL_REGEX "produced no tree")
add_repl_test(normalize_cmd-quantifier_scope_type_mismatch_not_answered
	"sat (all x x = y) && x = y:sbf"
	"Incompatible type information in y, expected :tau, found :sbf"
	FAIL_REGEX "%1|produced no tree")
add_repl_test(normalize_cmd-quantifier_scope_typed_inside
	"n (all x x = y:sbf) && x = y"
	": F")
add_repl_test(normalize_cmd-quantifier_scope_shadowing
	"n all x (all x x = 1:sbf)"
	": F")
# An unannotated inner binder is a variable of its own, typed tau: the
# outer binder of the same name does not give it its type when its scope
# closes. Renaming the inner binder keeps the answer.
foreach(v x z)
	add_repl_test(normalize_cmd-inner_binder_keeps_its_own_type-sat-${v}
		"sat ex ${v}:bv[1] (${v} = 1 && !(all x (x = 0 || x = 1)))" ": T")
	add_repl_test(normalize_cmd-inner_binder_keeps_its_own_type-arith-${v}
		"n ex ${v}:bv[8] (${v} = 1 && ex x (x + x = x))"
		"The type :tau has no arithmetic operations" NO_FAIL_REGEX)
endforeach()
# What is known of a variable is known under its own binder: here x, a
# variable of arithmetic, is not Boole-decomposed as if it were y, whose atom
# is pure bitwise, and its binder is not dropped (b1 left free).
set(_c0602 "ex x:bv[8] ((ex y:bv[8] (y & c:bv[8] = {1}:bv[8])) && (x / {3}:bv[8] = {2}:bv[8] || w:sbf = 0))")
add_repl_test(normalize_cmd-verdict_follows_its_binder-valid
	"valid all c, w ((c:bv[8] & {1}:bv[8] = {1}:bv[8]) -> ${_c0602})" ": T")
add_repl_test(normalize_cmd-verdict_follows_its_binder-unsat
	"unsat ex c, w !((c:bv[8] & {1}:bv[8] = {1}:bv[8]) -> ${_c0602})" ": T")
add_repl_test(normalize_cmd-verdict_follows_its_binder-normalize
	"n ${_c0602}" "%1: " FAIL_REGEX "Error|\\(b1/")

# One subtree in two scopes is typed in each scope apart. Below, the outer
# x = 0 and the inner x = 0 are the same subtree, but the outer x is tau or
# bv[1] and the inner x is sbf. Each case runs with the outer binder named x
# and named y. Renaming a bound variable keeps the answer, so both must give
# the answer of the y spelling.
foreach(v x y)
	# The inner universal fails for every outer witness: the sbf 1 is not 0.
	add_repl_test(normalize_cmd-one_subtree_two_scopes-normalize-${v}
		"n ex ${v}:tau (${v} = 0 && (all x:sbf (x = 0)))"
		"%1: F[\r\n]"
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
	# Each variable can be the zero of its own type.
	add_repl_test(normalize_cmd-one_subtree_two_scopes-sat_ex-${v}
		"sat ex ${v}:bv[1] (${v} = 0 && (ex x:sbf (x = 0)))"
		"%1: T[\r\n]"
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
	add_repl_test(normalize_cmd-one_subtree_two_scopes-valid_ex-${v}
		"valid ex ${v}:bv[1] (${v} = 0 && (ex x:sbf (x = 0)))"
		"%1: T[\r\n]"
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
	# The one-bit 1 is not 0, so the outer universal fails.
	add_repl_test(normalize_cmd-one_subtree_two_scopes-sat_all-${v}
		"sat all ${v}:bv[1] (${v} = 0 && (all x:sbf (x = 0 || x = 1)))"
		"%1: F[\r\n]"
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
endforeach()

# Typed definitions end like untyped ones: a head is one rule whatever its type
# annotations, and no half-expanded term comes back as an answer.
add_repl_test(normalize_cmd-typed_self_negation_0
	"f3(x):sbf := f3(x)'. n f3(0:sbf)"
	"comes back to itself with the same arguments" NO_FAIL_REGEX TIMEOUT 30)
add_repl_test(normalize_cmd-typed_self_negation_var
	"f3(x):sbf := f3(x)'. n f3(y:sbf)"
	"comes back to itself with the same arguments" NO_FAIL_REGEX TIMEOUT 30)
add_repl_test(normalize_cmd-typed_mutual_definitions
	"g2(x):sbf := h2(g2(x)). h2(x):sbf := x'. n g2(0:sbf)"
	"comes back to itself with the same arguments" NO_FAIL_REGEX TIMEOUT 30)
add_repl_test(normalize_cmd-typed_mutual_definitions_reordered
	"h2(x):sbf := x'. g2(x):sbf := h2(g2(x)). n g2(y:sbf) = 0"
	"comes back to itself with the same arguments" NO_FAIL_REGEX TIMEOUT 30)
# max-def-passes no longer bounds the expansion: it ends as without it.
add_repl_test(normalize_cmd-typed_mutual_definitions_capped
	"set max-def-passes 1. g2(x):sbf := h2(g2(x)). h2(x):sbf := x'. n g2(y:sbf)"
	"comes back to itself with the same arguments" NO_FAIL_REGEX TIMEOUT 30)
add_repl_test(normalize_cmd-typed_definition_terminates
	"h2(x):sbf := x'. g2(x):sbf := h2(h2(x)). n g2(y:sbf)" ": y" TIMEOUT 30)
add_repl_test(normalize_cmd-typed_definition_redefined
	"f(x):sbf := x'. n f(y:sbf). f(x):sbf := x. n f(y:sbf)" ": y" TIMEOUT 30)

# A cycle that closes within one round leaves the formula as it was.
add_repl_test(normalize_cmd-cycle_within_a_round_term
	"f(x) := g(x)'. g(x) := f(x)'. n f(y)"
	"comes back to itself with the same arguments" NO_FAIL_REGEX TIMEOUT 30)
add_repl_test(normalize_cmd-cycle_within_a_round_wff
	"f(x) := g(x)'. g(x) := f(x)'. n f(y) = 0"
	"comes back to itself with the same arguments" NO_FAIL_REGEX TIMEOUT 30)

# A reference no definition rewrites is a settled answer.
add_repl_test(normalize_cmd-undefined_reference_settles "n u(y)" ": u\\(y\\)" TIMEOUT 30)

# A capture is an unknown as a variable is: a free one stays in the normal
# form, and a quantifier binds one as it binds a variable.
add_repl_test(normalize_cmd-free_captures "n \\$c = 0 && \\$d != 0"
	"%[0-9]+: (\\$d != 0 && \\$c = 0|\\$c = 0 && \\$d != 0)")
add_repl_test(normalize_cmd-bound_capture "n ex \\$c (\\$c = 0)" "%[0-9]+: T")

# A block over variable-disjoint parts is eliminated part by part: the parts'
# results are the result, one small disjunct per part, at once (before: a
# Shannon expansion over every part, 48 s for six parts).
add_repl_test(normalize_cmd-block_over_disjoint_parts
	"n all x1,x2,x3,x4,x5,x6 (((x1:sbf a1:sbf != 0 && c1:sbf = 0) || (x1' b1:sbf != 0 && d1:sbf = 0)) || ((x2:sbf a2:sbf != 0 && c2:sbf = 0) || (x2' b2:sbf != 0 && d2:sbf = 0)) || ((x3:sbf a3:sbf != 0 && c3:sbf = 0) || (x3' b3:sbf != 0 && d3:sbf = 0)) || ((x4:sbf a4:sbf != 0 && c4:sbf = 0) || (x4' b4:sbf != 0 && d4:sbf = 0)) || ((x5:sbf a5:sbf != 0 && c5:sbf = 0) || (x5' b5:sbf != 0 && d5:sbf = 0)) || ((x6:sbf a6:sbf != 0 && c6:sbf = 0) || (x6' b6:sbf != 0 && d6:sbf = 0)))"
	"%1: [^\r\n]*(a6(:sbf)? b6|b6(:sbf)? a6) != 0" TIMEOUT 60)

# A fallback belongs to a fixed-point call, written without an index: an
# indexed call with a fallback is refused, not read as the fixed-point call.
add_repl_test(normalize_cmd-indexed_call_with_fallback_refused
	"f[0](x) := x = 0. f[n](x) := f[n-1](x'). normalize f[1](y) fallback T"
	"A fallback applies only to a fixed-point call" NO_FAIL_REGEX)

# The quick dependence check of the syntactic variable simplification reads a
# constant as one more Boolean atom, independent of the others. Two constants
# related in their algebra ({ 3 } & { 4 } is 0 in bv[8]; the two quoted
# formulas below exclude each other) are then not seen as related there: the
# atom is left as it is, and the later normalization still decides it.
add_repl_test(normalize_cmd-related_bv_constants_still_decided
	"n x:bv[8] & { 3 }:bv[8] & y:bv[8] & { 4 }:bv[8] = { 0 }:bv[8]"
	"%1: T[\r\n]" NO_TRACE REQUIRES bv TIMEOUT 60)
add_repl_test(normalize_cmd-related_tau_constants_still_decided
	"n x & { <:a> = 0 }:tau & z & { <:a> != 0 }:tau != 0"
	"%1: F[\r\n]" NO_TRACE TIMEOUT 60)

# A cyclic system of recurrences is refused, also when it is one of two
# separate cycles or reached only through a well-founded definition.
add_repl_test(normalize_cmd-fp_call_two_separate_cycles
	"a[n]() := b[n](). b[n]() := a[n](). c[n]() := d[n](). d[n]() := c[n](). n c()"
	"the recurrence relation is cyclic" FAIL_REGEX "%1" TIMEOUT 60)
add_repl_test(normalize_cmd-fp_call_cycle_behind_well_founded
	"w[0]() := T. w[n]() := w[n-1]() && a[n](). a[n]() := b[n](). b[n]() := a[n](). n w()"
	"the recurrence relation is cyclic" FAIL_REGEX "%1" TIMEOUT 60)
# Many families reached only as targets (y1, y2, ...) beside the cycle c, d
# that the same call reaches: the walk of the dependency graph used to insert
# them into the hash map it was iterating, and the cycle could escape the
# check. Each y has a rule: a call without one is an error of its own.
foreach(_n 10 20 25 30)
	set(_defs "w[0]() := T. w[n]() := w[n-1]() && c[n]()")
	set(_rules "")
	foreach(_k RANGE 1 ${_n})
		string(APPEND _defs " && x${_k}[n]()")
		string(APPEND _rules " x${_k}[n]() := y${_k}[n](). y${_k}[n]() := T.")
	endforeach()
	add_repl_test(normalize_cmd-fp_call_cycle_beside_many_targets_${_n}
		"${_defs}.${_rules} c[n]() := d[n](). d[n]() := c[n](). set max-enum-steps 3. n w()"
		"the recurrence relation is cyclic" FAIL_REGEX "%1" TIMEOUT 120)
endforeach()
# p[0] calls q[0] and q[1] calls p[1]: different indices, no cycle; p() is T
# (it was refused as cyclic).
add_repl_test(normalize_cmd-dependencies_at_different_indices
	"p[0]() := q[0](). q[1]() := p[1](). q[n]() := T. p[n]() := T. n p()"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|%2|cyclic|Error|Assertion|Segmentation|Aborted" TIMEOUT 60)
# At index 1, p[n] calls q[1], whose own rule calls p[1]: a real cycle.
add_repl_test(normalize_cmd-cycle_through_a_fixed_rule
	"p[n]() := q[n](). q[1]() := p[1](). q[n]() := T. n p()"
	"the recurrence relation is cyclic" FAIL_REGEX "%1" TIMEOUT 60)

# A disjunction of 512 operands without parentheses is read in about a second.
# Both operands of `||` were whole formulas, so the parser recognized every
# subchain at every split: its time grew with the cube of the number of
# operands, and this line took about a minute. Only the last disjunct is true.
string(REPEAT "F||" 511 _flat_or)
add_repl_test(normalize_cmd-long_disjunction
	"n ${_flat_or}T" ": T" NO_TRACE FAIL_REGEX "%1: F|Error" TIMEOUT 25)

# A formula in 10000 nested negations is read and normalized. The parser
# takes a native stack frame per level of nesting, and the 8 MiB stack of the
# main thread ended this line with SIGSEGV and no answer; tau now runs on a
# thread with a stack of its own (main.cpp). Windows and wasm keep the fixed
# 16 MiB stack they link. The negations are even in number, so the formula
# is the one inside, true. The control has three negations: false.
if(NOT WIN32 AND NOT EMSCRIPTEN)
	string(REPEAT "!(" 10000 _deep_not_open)
	string(REPEAT ")" 10000 _deep_not_close)
	add_repl_test(normalize_cmd-deep_negations
		"n ${_deep_not_open}X & X' = 0${_deep_not_close}" "%1: T[\r\n]"
		NO_TRACE FAIL_REGEX "%1: F|Error|Segmentation|core dumped" TIMEOUT 300)
endif()
add_repl_test(normalize_cmd-shallow_negations
	"n !(!(!(X & X' = 0)))" "%1: F[\r\n]" NO_TRACE FAIL_REGEX "%1: T|Error")

# Controls: a disjunction read as a list keeps the grouping of the binary
# rule. A bare quantifier takes the rest of the disjunction in its body; with
# a negation before the quantifier the final disjunct stands outside the
# negation.
add_repl_test(normalize_cmd-disjunction_quantifier_scope
	"valid all y ((F || all x x=0 || x!=0) && (F || !all y y=0 || y!=0))" ": T"
	NO_TRACE FAIL_REGEX ": F|Error")

# A bare reference takes F || T as its fallback. With a prefix before the
# reference, the final || T is part of the enclosing disjunction.
add_repl_test(normalize_cmd-disjunction_fallback_scope
	"p[0]() := F. p[n]() := F. n F || p() fallback F || T. n F || !!p() fallback F || T"
	"%1: F[\r\n].*%2: T[\r\n]" NO_TRACE FAIL_REGEX "%1: T|%2: F|Error")

# A history reference in any operand of a long disjunction is replaced by its
# formula.
add_repl_test(normalize_cmd-disjunction_history
	"F. n %1||%1||!%1||%1" "%2: T[\r\n]" NO_TRACE FAIL_REGEX "%2: F|Error")

# A bad character after the last operand is reported where it stands.
add_repl_test(normalize_cmd-disjunction_syntax_error
	"n F||T@bad" "Unexpected '@' at 1:7" NO_TRACE NO_FAIL_REGEX)

# The first eventuality holds at step 0, whatever the second one says.
# The normal form is satisfiable, also after normalizing it again.
add_repl_test(normalize_cmd-merged_eventualities_sat
	"n !(!(F [t = 0]) && !(F([t < 1] && o1[t-1] = o1[t-1]))). sat %"
	"%1: .+[\r\n].*%[12]: T[\r\n]" FAIL_REGEX ": F[\r\n]|not supported|rror" TIMEOUT 60)
add_repl_test(normalize_cmd-merged_eventualities_fixed_point
	"n !(!(F [t = 0]) && !(F([t < 1] && o1[t-1] = o1[t-1]))). n %. sat %"
	"%1: .+[\r\n].*%[123]: T[\r\n]" FAIL_REGEX ": F[\r\n]|not supported|rror" TIMEOUT 60)
# Without a lookback to keep the normal form is unchanged.
add_repl_test(normalize_cmd-no_warm_up_unchanged
	"n G([t >= 1] && o1[t] = 0)"
	"%1: always \\(\\[t >= 1\\] && o1\\[t\\]:tau = 0\\)" TIMEOUT 60)
# Two equations that could each name i2 by the other: only the second is
# rewritten, so the first still says what o2 is.
set(_two_rules "o2[t]:bv[1] = i3[t]:bv[1] & i2[t]:bv[1] && o3[t]:bv[1] = i2[t]:bv[1] ^ o2[t]:bv[1]")
add_repl_test(normalize_cmd-equations_rewritten_one_way
	"n always (${_two_rules})"
	"%1: always .*o2\\[t\\]:bv\\[1\\] = i[23]\\[t\\]:bv\\[1\\] i[23]\\[t\\]:bv\\[1\\] ?[&)]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|\\^o2|o2\\[t\\]:bv\\[1\\]\\^" REQUIRES bv)

add_repl_test(normalize_cmd-comparison_of_another_type_decided_with_its_quantifier
	"n ex z:sbf ex u:bv[3] all a:bv[3] (u < { 5 }:bv[3] && ((a * a) < u || z = 0 && a !< u))"
	"%1: T[\r\n]" NO_TRACE REQUIRES bv)
add_repl_test(normalize_cmd-eliminated_disequation_of_a_constant_is_its_condition
	"n ex y:tau ({always <:c>:sbf = 0}:tau = y && y != 0)"
	"%1: <:c>:sbf = 0[\r\n]" NO_TRACE)
add_repl_test(normalize_cmd-condition_of_a_constant_meets_the_other_conjuncts
	"n ex z:sbf (z = <:c>:sbf && {always <:c>:sbf = 0}:tau != 0 && z != 0)"
	"%1: F[\r\n]" NO_TRACE)

# With no rule for g[0] the steps are g[0](x), !g[0](x) && x = 0, g[0](x) && x = 0,
# ...: at x = 0 they go round whatever g[0] is, so the call is its fallback.
set(_open_loop "g[n](x:sbf) := !g[n-1](x) && x = 0")
add_repl_test(normalize_cmd-fp_loop_at_one_value_without_a_base_rule
	"${_open_loop}. normalize g(x:sbf) fallback T"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|rror")
# so at the steps where o1 is 1
add_repl_test(normalize_cmd-fp_loop_at_some_steps_without_a_base_rule
	"r[n](x:sbf) := !r[n-1](x) && o1[t]:sbf = x. sat G r(1) fallback T"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|rror|unresolved")
# Which step is the last of the loop hangs on g[0]: with `g[0](x) := x = 0` the
# loop begins at step 0 and ends with F, with `g[0](x) := T` it ends with x = 0.
add_repl_test(normalize_cmd-fp_loop_whose_last_step_is_open
	"${_open_loop}. normalize g(x:sbf) fallback last"
	"%1: g\\(x:sbf\\) fallback last[\r\n]")
# These steps are one where g[0] does not tell its arguments apart, and a loop
# where it does. An answer is there only where the fallback is one of the steps.
add_repl_test(normalize_cmd-fp_loop_by_the_missing_base_rule
	"g[n](x:sbf, y:sbf):sbf := g[n-1](y, x). valid all x:sbf, y:sbf g(x, y) = 0"
	"unresolved function or predicate symbol" FAIL_REGEX "%1:")
add_repl_test(normalize_cmd-fp_loop_by_the_missing_base_rule_with_a_fallback
	"r[n](x:sbf, y:sbf) := r[n-1](y, x). sat G r(1, 0) fallback T"
	"unresolved function or predicate symbol" FAIL_REGEX "%1:")
add_repl_test(normalize_cmd-fp_loop_by_one_of_two_base_rules_at_its_fallback
	"r[1](x:sbf) := x = 1. r[n](x:sbf) := r[n-2](x). sat G r(1) fallback T"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|rror")
