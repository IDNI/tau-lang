#
# A data quantifier whose scope holds a temporal operator of its own. Under
# that operator the time is bound anew, so a stream read at the current step
# (`o1[t]`, `o1[t-1]`) names another step there. Eliminating the quantifier by
# a witness `x = o1[t]` would move the read under the inner operator and
# change the formula: `G(ex x (o1[t] = x && G(o2[t] = x)))` says that o2 holds
# o1's value of each step from that step on, which keeps o1 constant, and is
# not `G(G(o2[t] = o1[t]))`. Every pass that substitutes a witness (the
# bitvector definitional elimination, the substitution of a witness in
# anti-prenexing and in its clauses, the unique zero of a Boole split, the
# pin of a qlt order) declines such a witness; the quantifier then stays,
# and a verdict is the right one or UNKNOWN.
#

include(add_repl_test)
include(tau_repl_pack)

# The inner `always` keeps reading the bound variable, never o1[t].
add_repl_test(quantifier_under_temporal-bv_witness_stays_off_inner_always
	"normalize G(ex x:bv[8] (o1[t]:bv[8] = x && G(o2[t]:bv[8] = x)))"
	"%1: always \\(ex b1 o1\\[t\\]:bv\\[8\\] = b1 && always o2\\[t\\]:bv\\[8\\] = b1\\)"
	NO_TRACE FAIL_REGEX "always o[12]\\[t\\]:bv\\[8\\] = o[12]\\[t\\]" "Error")
# The same with the definitional elimination and the case split off: the
# substitution of a witness in anti-prenexing declines it too.
add_repl_test(quantifier_under_temporal-bv_witness_without_definitional_elimination
	"normalize G(ex x:bv[8] (o1[t]:bv[8] = x && G(o2[t]:bv[8] = x)))"
	"%1: always \\(ex b1 o1\\[t\\]:bv\\[8\\] = b1 && always o2\\[t\\]:bv\\[8\\] = b1\\)"
	FLAGS --bv-definitional-elimination false --bv-case-split false
	NO_TRACE FAIL_REGEX "always o[12]\\[t\\]:bv\\[8\\] = o[12]\\[t\\]" "Error")
add_repl_test(quantifier_under_temporal-sbf_witness_stays_off_inner_always
	"normalize G(ex x:sbf (o1[t]:sbf = x && G(o2[t]:sbf = x)))"
	"%1: always \\(ex b1 o1\\[t\\]:sbf = b1 && always o2\\[t\\]:sbf = b1\\)"
	NO_TRACE FAIL_REGEX "always o[12]\\[t\\]:sbf = o[12]\\[t\\]" "Error")
# A lookback is a read at a relative time as well.
add_repl_test(quantifier_under_temporal-lookback_witness_stays_off_inner_sometimes
	"normalize G(ex x:bv[8] (o1[t]:bv[8] = x && o2[t-1]:bv[8] = x && F(o3[t]:bv[8] = x)))"
	"%1: always \\(ex b1 "
	NO_TRACE FAIL_REGEX "F o[123]\\[t(-1)?\\]:bv\\[8\\] = o[123]\\[t" "Error")
# A lookback alone, with no read of the current step beside it.
add_repl_test(quantifier_under_temporal-sole_lookback_witness_stays_off_inner_sometimes
	"normalize G(ex x:bv[8] (o2[t-1]:bv[8] = x && F(o3[t]:bv[8] = x)))"
	"%1: always \\(ex b1 "
	NO_TRACE FAIL_REGEX "F o[23]\\[t(-1)?\\]:bv\\[8\\] = o[23]\\[t" "Error")
# The unique zero of `x ^ o1[t] = 0` is o1[t]: the Boole split keeps the atom.
add_repl_test(quantifier_under_temporal-unique_zero_stays_off_inner_always
	"normalize G(ex x:sbf ((x ^ o1[t]:sbf = 0 || o3[t]:sbf = 0) && G(o2[t]:sbf = x)))"
	"%1: always \\("
	NO_TRACE FAIL_REGEX "always o[12]\\[t\\]:sbf = o[12]\\[t\\]" "Error")
# `o1[t] <= x <= o1[t]` pins the qlt point x to o1[t].
add_repl_test(quantifier_under_temporal-qlt_pin_stays_off_inner_always
	"normalize G(ex x:qlt (o1[t]:qlt <= x && x <= o1[t]:qlt && G(o2[t]:qlt = x)))"
	"%1: always \\(ex b1 "
	NO_TRACE FAIL_REGEX "always o[12]\\[t\\]:qlt = o[12]\\[t\\]" "Error")
add_repl_test(quantifier_under_temporal-qlt_witness_stays_off_inner_always
	"normalize G(ex x:qlt (o1[t]:qlt = x && G(o2[t]:qlt = x)))"
	"%1: always \\(ex b1 "
	NO_TRACE FAIL_REGEX "always o[12]\\[t\\]:qlt = o[12]\\[t\\]" "Error")

# o2 keeps the value o1 has at each step from that step on, so o1 is
# constant and cannot be both 0 and 1.
add_repl_test(quantifier_under_temporal-bv_constant_stream_sat_not_true
	"sat G(ex x:bv[8] (o1[t]:bv[8] = x && G(o2[t]:bv[8] = x))) && F(o1[t]:bv[8] = {0}:bv[8]) && F(o1[t]:bv[8] = {1}:bv[8])"
	"could not be decided|no sound reduction to LTL|UNKNOWN|%[0-9]+: F[\r\n]"
	NO_TRACE FAIL_REGEX "%[0-9]+: T[\r\n]" "Error" TIMEOUT 120 REQUIRES ltlsynt)
# o2 settles on the value o1 has at each step: o1 is constant again.
add_repl_test(quantifier_under_temporal-bv_settling_stream_sat_not_true
	"sat G(ex x:bv[8] (o1[t]:bv[8] = x && F(G(o2[t]:bv[8] = x)))) && F(o1[t]:bv[8] = {0}:bv[8]) && F(o1[t]:bv[8] = {1}:bv[8])"
	"could not be decided|no sound reduction to LTL|UNKNOWN|%[0-9]+: F[\r\n]"
	NO_TRACE FAIL_REGEX "%[0-9]+: T[\r\n]" "Error" TIMEOUT 120 REQUIRES ltlsynt)
# o1 = 0, 1, 0, ... and o2 = 1 - o1: o2 takes o1's value of each step at the
# next one, and never equals o1 at the same step.
add_repl_test(quantifier_under_temporal-bv_later_value_sat_not_false
	"sat G(ex x:bv[8] (o1[t]:bv[8] = x && F(o2[t]:bv[8] = x))) && G(o2[t]:bv[8] != o1[t]:bv[8])"
	"could not be decided|no sound reduction to LTL|UNKNOWN|%[0-9]+: T[\r\n]"
	NO_TRACE FAIL_REGEX "%[0-9]+: F[\r\n]" "Error" TIMEOUT 120 REQUIRES ltlsynt)
# o1 keeps its value from each step on, so it is constant.
add_repl_test(quantifier_under_temporal-sbf_constant_stream_sat_not_true
	"sat G(ex x:sbf (o1[t]:sbf = x && G(o1[t]:sbf = x))) && F(o1[t]:sbf = 0) && F(o1[t]:sbf != 0)"
	"could not be decided|no sound reduction to LTL|UNKNOWN|%[0-9]+: F[\r\n]"
	NO_TRACE FAIL_REGEX "%[0-9]+: T[\r\n]" "Error" TIMEOUT 120 REQUIRES ltlsynt)
# With o3 never 0, x is o1[t] and o2 keeps it from each step on: o1 is
# constant.
add_repl_test(quantifier_under_temporal-unique_zero_sat_not_true
	"sat G(ex x:sbf ((x ^ o1[t]:sbf = 0 || o3[t]:sbf = 0) && G(o2[t]:sbf = x))) && G(o3[t]:sbf != 0) && F(o1[t]:sbf = 0) && F(o1[t]:sbf != 0)"
	"could not be decided|no sound reduction to LTL|UNKNOWN|%[0-9]+: F[\r\n]"
	NO_TRACE FAIL_REGEX "%[0-9]+: T[\r\n]" "Error" TIMEOUT 120 REQUIRES ltlsynt)

# Controls. Without a temporal operator in the scope the witness is still
# substituted.
add_repl_test(quantifier_under_temporal-control_bv_same_step
	"normalize G(ex x:bv[8] (o1[t]:bv[8] = x && o2[t]:bv[8] = x))"
	"%1: always o2\\[t\\]:bv\\[8\\] = o1\\[t\\]:bv\\[8\\][\r\n]" NO_TRACE)
add_repl_test(quantifier_under_temporal-control_sbf_same_step
	"normalize G(ex x:sbf (o1[t]:sbf = x && o2[t]:sbf = x))"
	"%1: always o1\\[t\\]:sbf = o2\\[t\\]:sbf[\r\n]" NO_TRACE)
add_repl_test(quantifier_under_temporal-control_bv_same_step_sat
	"sat G(ex x:bv[8] (o1[t]:bv[8] = x && o2[t]:bv[8] = x)) && F(o1[t]:bv[8] = {0}:bv[8]) && F(o1[t]:bv[8] = {1}:bv[8])"
	": T" NO_TRACE TIMEOUT 120 REQUIRES ltlsynt)
# A witness that reads no stream at a relative time means the same value at
# every step, so it is substituted under the inner operator as well.
add_repl_test(quantifier_under_temporal-control_constant_witness
	"normalize G(ex x:bv[8] (x = {3}:bv[8] && G(o2[t]:bv[8] = x)))"
	"%1: always always o2\\[t\\]:bv\\[8\\] = { 3 }:bv\\[8\\]" NO_TRACE)
add_repl_test(quantifier_under_temporal-control_fixed_step_witness
	"normalize G(ex x:bv[8] (x = o1[0]:bv[8] && G(o2[t]:bv[8] = x)))"
	"%1: always always o2\\[t\\]:bv\\[8\\] = o1\\[0\\]:bv\\[8\\]" NO_TRACE)

#
# A path quantifier (`A`, `E`) and a semantic negation (`-`). A witness that
# reads streams at fixed steps only (`i1[1]`) has one value at every step of
# a path, so it goes under `G` and `F` (the control above). `A` and `E` read
# their operand on the other paths from the current state, where the stream
# has other values at every step the state has not reached, and the operand
# of `-` is its own game. So a witness that reads any stream stays out of
# `A` and `E`, and no witness goes under `-`. The cases enter the CTL*
# fragment first.
#

# At step 0 the input of step 1 is open: no x chosen there equals it on
# every path. The witness i1[1] under A made the body `A(i1[1] = i1[1])`,
# and the answer was T. With the quantifier kept, `A` sits under it and
# has no reduction to LTL: the answer is that refusal, or F.
add_repl_test(quantifier_under_temporal-bv_fixed_step_witness_stays_off_all_paths
	"fragment ctl_star. normalize G(ex x:bv[1] (x = i1[1]:bv[1] && A(i1[1]:bv[1] = x)))"
	"%1: always \\(ex b1 "
	NO_TRACE FAIL_REGEX "%1: T[\r\n]" "Error")
add_repl_test(quantifier_under_temporal-bv_fixed_step_under_all_paths_not_realizable
	"fragment ctl_star. realizable G(ex x:bv[1] (x = i1[1]:bv[1] && A(i1[1]:bv[1] = x)))"
	"no sound reduction to LTL|UNKNOWN|%[0-9]+: F[\r\n]"
	NO_TRACE FAIL_REGEX "%[0-9]+: T[\r\n]" "Error" TIMEOUT 120 REQUIRES ltlsynt)
# The same over sbf, where the substitution of a witness in anti-prenexing
# takes it.
add_repl_test(quantifier_under_temporal-sbf_fixed_step_witness_stays_off_all_paths
	"fragment ctl_star. normalize G(ex x:sbf (x = i1[1]:sbf && A(i1[1]:sbf = x)))"
	"%1: always \\(ex b1 "
	NO_TRACE FAIL_REGEX "%1: T[\r\n]" "Error")
add_repl_test(quantifier_under_temporal-sbf_fixed_step_under_all_paths_not_realizable
	"fragment ctl_star. realizable G(ex x:sbf (x = i1[1]:sbf && A(i1[1]:sbf = x)))"
	"no sound reduction to LTL|UNKNOWN|%[0-9]+: F[\r\n]"
	NO_TRACE FAIL_REGEX "%[0-9]+: T[\r\n]" "Error" TIMEOUT 120 REQUIRES ltlsynt)
# The unique zero of `x ^ i1[1] = 0` and the pin of a qlt order.
add_repl_test(quantifier_under_temporal-unique_zero_stays_off_all_paths
	"fragment ctl_star. normalize G(ex x:sbf ((x ^ i1[1]:sbf = 0 || o3[t]:sbf = 0) && A(i2[t]:sbf = x)))"
	"%1: always \\("
	NO_TRACE FAIL_REGEX "A i2\\[t\\]:sbf = i1\\[1\\]:sbf" "Error")
add_repl_test(quantifier_under_temporal-qlt_pin_stays_off_all_paths
	"fragment ctl_star. normalize G(ex x:qlt (i1[1]:qlt <= x && x <= i1[1]:qlt && A(i2[t]:qlt = x)))"
	"%1: always \\(ex b1 "
	NO_TRACE FAIL_REGEX "A i2\\[t\\]:qlt = i1\\[1\\]:qlt" "Error")
# At step 0 a path has a sibling with another i1[1], so the system wins at
# once. The witness under E made the body `E(i1[1] != i1[1])`, and the
# answer was F.
add_repl_test(quantifier_under_temporal-fixed_step_witness_stays_off_some_path
	"fragment ctl_star. normalize G(ex x:sbf (x = i1[1]:sbf && E(i1[1]:sbf != x)))"
	"%1: always \\(ex b1 "
	NO_TRACE FAIL_REGEX "%1: F[\r\n]" "Error")
add_repl_test(quantifier_under_temporal-fixed_step_under_some_path_not_unrealizable
	"fragment ctl_star. realizable F(ex x:sbf (x = i1[1]:sbf && E(i1[1]:sbf != x)))"
	"no sound reduction to LTL|UNKNOWN|%[0-9]+: T[\r\n]"
	NO_TRACE FAIL_REGEX "%[0-9]+: F[\r\n]" "Error" TIMEOUT 120 REQUIRES ltlsynt)

# `o1[0] != x` is realizable for every x, so `-(o1[0] != x)` holds for none.
# The witness o1[0] under `-` made its operand `o1[0] != o1[0]`, which is F,
# and the answer was T.
add_repl_test(quantifier_under_temporal-witness_stays_off_semantic_negation
	"fragment ctl_star. qelim G(ex x:sbf (x = o1[0]:sbf && -(o1[0]:sbf != x)))"
	"%1: always \\(ex b1 "
	NO_TRACE FAIL_REGEX "%1: T[\r\n]" "Error")
add_repl_test(quantifier_under_temporal-semantic_negation_sat_not_true
	"fragment ctl_star. sat G(ex x:sbf (x = o1[0]:sbf && -(o1[0]:sbf != x)))"
	"could not be decided|no sound reduction to LTL|UNKNOWN|%[0-9]+: F[\r\n]"
	NO_TRACE FAIL_REGEX "%[0-9]+: T[\r\n]" "Error" TIMEOUT 120 REQUIRES ltlsynt)
# A `-` over a quantified variable whose operand is realizable for some
# values of it only is not decided: the answer is UNKNOWN. A constant put in
# its place would decide it by reading the variable as a parameter of the
# game, and answered T here, where the same formula over a free x is F: the
# game chooses x itself, and `x != 0` is realizable.
add_repl_test(quantifier_under_temporal-constant_witness_stays_off_semantic_negation
	"fragment ctl_star. sat G(ex x:sbf (x = 0 && -(x != 0)))"
	"no sound reduction to LTL|UNKNOWN" NO_TRACE FAIL_REGEX "%[0-9]+: [TF][\r\n]" "Error")
# The case split of a bitvector variable puts constants in its place too.
add_repl_test(quantifier_under_temporal-case_split_stays_off_semantic_negation
	"fragment ctl_star. sat G(ex x:bv[2] (-(x = {1}:bv[2])))"
	"no sound reduction to LTL|UNKNOWN" NO_TRACE FAIL_REGEX "%[0-9]+: [TF][\r\n]" "Error")
add_repl_test(quantifier_under_temporal-free_variable_under_semantic_negation
	"fragment ctl_star. sat G(x:sbf = 0 && -(x:sbf != 0))"
	"%1: F[\r\n]" NO_TRACE FAIL_REGEX "%1: T" "Error" REQUIRES ltlsynt)
# A `-` over a quantified variable whose operand is realizable for no value
# of it, or for every value, is the same constant whichever way the variable
# is read. `G(i2[t] = x)` loses for every x, so its `-` is T and the
# specification holds. Before: refused, as `-` under a data quantifier was
# not folded.
add_repl_test(quantifier_under_temporal-semantic_negation_over_bound_variable_true
	"fragment ctl_star. realizable G(all x:bv[4] (-(G(i2[t]:bv[4] = x)) || o1[t-1]:bv[4] = i1[t]:bv[4]))"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "%1: F|UNKNOWN|not implemented|no sound reduction|contradicts itself|Aborted|core dumped"
	TIMEOUT 120 REQUIRES ltlsynt bv)
# `G(o2[t] = x)` wins for every x, so its `-` is F, and what is left asks
# o1[t-1] = i1[t]: the system would have to predict the input. Before:
# refused.
add_repl_test(quantifier_under_temporal-semantic_negation_over_bound_variable_false
	"fragment ctl_star. realizable G(all x:bv[4] (-(G(o2[t]:bv[4] = x)) || o1[t-1]:bv[4] = i1[t]:bv[4]))"
	"%1: F[\r\n]" NO_TRACE
	FAIL_REGEX "%1: T|UNKNOWN|not implemented|no sound reduction|contradicts itself|Aborted|core dumped"
	TIMEOUT 120 REQUIRES ltlsynt bv)
# `G(o2[t] & x = i2[t])` wins only for x = 15, so the reading of x decides
# the `-`: no verdict.
add_repl_test(quantifier_under_temporal-semantic_negation_over_bound_variable_some_values
	"fragment ctl_star. realizable G(all x:bv[4] (-(G(o2[t]:bv[4] & x = i2[t]:bv[4])) || o1[t]:bv[4] = x))"
	"UNKNOWN|no sound reduction to LTL|not implemented" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF][\r\n]" "Aborted|core dumped"
	TIMEOUT 120 REQUIRES ltlsynt bv)
# Control, T before and after: the same `-` over a constant in place of x.
add_repl_test(quantifier_under_temporal-semantic_negation_over_constant_control
	"fragment ctl_star. realizable G(-(G(i2[t]:bv[4] = {3}:bv[4])) || o1[t-1]:bv[4] = i1[t]:bv[4])"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "%1: F|UNKNOWN|contradicts itself|Aborted|core dumped"
	TIMEOUT 120 REQUIRES ltlsynt bv)

# Controls. A witness that reads no stream has one value on every path, so
# it is substituted under a path quantifier.
add_repl_test(quantifier_under_temporal-control_constant_witness_under_all_paths
	"fragment ctl_star. normalize G(ex x:bv[1] (x = {0}:bv[1] && A(i1[1]:bv[1] = x)))"
	"%1: always A i1\\[1\\]:bv\\[1\\] = 0[\r\n]" NO_TRACE)
add_repl_test(quantifier_under_temporal-control_variable_witness_under_all_paths
	"fragment ctl_star. normalize G(ex x:sbf (x = y:sbf && A(o1[t]:sbf = x)))"
	"%1: always A o1\\[t\\]:sbf = y[\r\n]" NO_TRACE)
add_repl_test(quantifier_under_temporal-control_variable_witness_under_some_path
	"fragment ctl_star. normalize G(ex x:sbf (x = y:sbf && E(o1[t]:sbf = x)))"
	"%1: always E o1\\[t\\]:sbf = y[\r\n]" NO_TRACE)
add_repl_test(quantifier_under_temporal-control_case_split_under_all_paths
	"fragment ctl_star. normalize G(ex x:bv[2] (A(x = {1}:bv[2] && i1[1]:bv[2] = {0}:bv[2])))"
	"%1: always A i1\\[1\\]:bv\\[2\\] = 0[\r\n]" NO_TRACE)
# Where the variable does not occur under the operator, any witness is
# substituted.
add_repl_test(quantifier_under_temporal-control_variable_beside_all_paths
	"fragment ctl_star. normalize G(ex x:sbf (x = i1[1]:sbf && o1[t]:sbf = x && A(o2[t]:sbf = 0)))"
	"%1: always \\(o1\\[t\\]:sbf = i1\\[1\\]:sbf && A o2\\[t\\]:sbf = 0\\)[\r\n]" NO_TRACE)

# A reference is no stable term: its definition may come later as a read at
# the current step (`k() := o1[t]`), so the witness k() is not carried under
# the inner G. It was, and the normal form was
# `always always o2[t]:bv[1] = k() && ...`, which with that definition is
# satisfiable while the formula is not (review of #272).
add_repl_test(quantifier_under_temporal-reference_witness_stays_off_inner_always
	"normalize G(ex x:bv[1] (k():bv[1] = x && G(o2[t]:bv[1] = x))) && F(o1[t]:bv[1] = 0) && F(o1[t]:bv[1] != 0)"
	"%1: always \\(ex b1 k\\(\\) = b1 && always o2\\[t\\]:bv\\[1\\] = b1\\) && F o1\\[t\\]:bv\\[1\\] = 0 && F o1\\[t\\]:bv\\[1\\] != 0[\r\n]"
	NO_TRACE FAIL_REGEX "always always o2\\[t\\]:bv\\[1\\] = k\\(\\)" "Error")
