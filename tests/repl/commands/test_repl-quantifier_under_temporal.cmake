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
# pin of a qlt order) declines such a witness; the quantifier then stays.
# A quantifier binds one value for its whole scope, so one over a bitvector
# is then the conjunction (`all`) or disjunction (`ex`) of its instances, one
# per value, where each read stays at its step; one over another type stays,
# and a verdict is the right one or UNKNOWN.
#

include(add_repl_test)
include(tau_repl_pack)

# The inner `always` keeps reading the bound variable, never o1[t]: the
# quantifier is the disjunction of its instances, each with a value in place
# of x.
add_repl_test(quantifier_under_temporal-bv_witness_stays_off_inner_always
	"normalize G(ex x:bv[2] (o1[t]:bv[2] = x && G(o2[t]:bv[2] = x)))"
	"%1: always [^\r\n]*always o2\\[t\\]:bv\\[2\\] = [^\r\n]*always o2\\[t\\]:bv\\[2\\] = [^\r\n]*always o2\\[t\\]:bv\\[2\\] = [^\r\n]*always o2\\[t\\]:bv\\[2\\] = "
	NO_TRACE FAIL_REGEX "always o[12]\\[t\\]:bv\\[2\\] = o[12]\\[t\\]|ex b1" "Error")
# The same with the definitional elimination and the case split off: the
# substitution of a witness in anti-prenexing declines it too.
add_repl_test(quantifier_under_temporal-bv_witness_without_definitional_elimination
	"normalize G(ex x:bv[2] (o1[t]:bv[2] = x && G(o2[t]:bv[2] = x)))"
	"%1: always [^\r\n]*always o2\\[t\\]:bv\\[2\\] = [^\r\n]*always o2\\[t\\]:bv\\[2\\] = [^\r\n]*always o2\\[t\\]:bv\\[2\\] = [^\r\n]*always o2\\[t\\]:bv\\[2\\] = "
	FLAGS --bv-definitional-elimination false --bv-case-split false
	NO_TRACE FAIL_REGEX "always o[12]\\[t\\]:bv\\[2\\] = o[12]\\[t\\]|ex b1" "Error")
add_repl_test(quantifier_under_temporal-sbf_witness_stays_off_inner_always
	"normalize G(ex x:sbf (o1[t]:sbf = x && G(o2[t]:sbf = x)))"
	"%1: always \\(ex b1 o1\\[t\\]:sbf = b1 && always o2\\[t\\]:sbf = b1\\)"
	NO_TRACE FAIL_REGEX "always o[12]\\[t\\]:sbf = o[12]\\[t\\]" "Error")
# A lookback is a read at a relative time as well.
add_repl_test(quantifier_under_temporal-lookback_witness_stays_off_inner_sometimes
	"normalize G(ex x:bv[2] (o1[t]:bv[2] = x && o2[t-1]:bv[2] = x && F(o3[t]:bv[2] = x)))"
	"%1: always [^\r\n]*F o3\\[t\\]:bv\\[2\\] = [^\r\n]*F o3\\[t\\]:bv\\[2\\] = "
	NO_TRACE FAIL_REGEX "F o[123]\\[t(-1)?\\]:bv\\[2\\] = o[123]\\[t|ex b1" "Error")
# A lookback alone, with no read of the current step beside it.
add_repl_test(quantifier_under_temporal-sole_lookback_witness_stays_off_inner_sometimes
	"normalize G(ex x:bv[2] (o2[t-1]:bv[2] = x && F(o3[t]:bv[2] = x)))"
	"%1: always [^\r\n]*F o3\\[t\\]:bv\\[2\\] = [^\r\n]*F o3\\[t\\]:bv\\[2\\] = "
	NO_TRACE FAIL_REGEX "F o[23]\\[t(-1)?\\]:bv\\[2\\] = o[23]\\[t|ex b1" "Error")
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
	"sat G(ex x:bv[2] (o1[t]:bv[2] = x && G(o2[t]:bv[2] = x))) && F(o1[t]:bv[2] = {0}:bv[2]) && F(o1[t]:bv[2] = {1}:bv[2])"
	"%[0-9]+: F[\r\n]"
	NO_TRACE FAIL_REGEX "%[0-9]+: T[\r\n]|could not be decided|UNKNOWN" "Error" TIMEOUT 120 REQUIRES ltlsynt)
# o2 settles on the value o1 has at each step: o1 is constant again.
add_repl_test(quantifier_under_temporal-bv_settling_stream_sat_not_true
	"sat G(ex x:bv[1] (o1[t]:bv[1] = x && F(G(o2[t]:bv[1] = x)))) && F(o1[t]:bv[1] = 0) && F(o1[t]:bv[1] = 1)"
	"%[0-9]+: F[\r\n]"
	NO_TRACE FAIL_REGEX "%[0-9]+: T[\r\n]|could not be decided|UNKNOWN" "Error" TIMEOUT 120 REQUIRES ltlsynt)
# o1 = 0, 1, 0, ... and o2 = 1 - o1: o2 takes o1's value of each step at the
# next one, and never equals o1 at the same step.
add_repl_test(quantifier_under_temporal-bv_later_value_sat_not_false
	"sat G(ex x:bv[1] (o1[t]:bv[1] = x && F(o2[t]:bv[1] = x))) && G(o2[t]:bv[1] != o1[t]:bv[1])"
	"%[0-9]+: T[\r\n]"
	NO_TRACE FAIL_REGEX "%[0-9]+: F[\r\n]|could not be decided|UNKNOWN" "Error" TIMEOUT 120 REQUIRES ltlsynt)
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
# A `-` over a quantified variable of a type of infinitely many values whose
# operand is realizable for some values of it only is not decided: no
# expansion of the quantifier is the reference, and the answer is UNKNOWN.
# The witness 0 put in place of x answered T here.
add_repl_test(quantifier_under_temporal-constant_witness_stays_off_semantic_negation
	"fragment ctl_star. sat G(ex x:sbf (x = 0 && -(x != 0)))"
	"no sound reduction to LTL|UNKNOWN" NO_TRACE FAIL_REGEX "%[0-9]+: [TF][\r\n]" "Error")
# The case split of a bitvector variable stays out of `-`, and the `-` is
# decided per value, as the expansion of the quantifier reads it: `x = 1`
# is realizable only for x = 1, so `-(x = 1)` is `x != 1`, which some x
# meets. Before: UNKNOWN for every `-` over a variable some values win.
add_repl_test(quantifier_under_temporal-case_split_stays_off_semantic_negation
	"fragment ctl_star. sat G(ex x:bv[2] (-(x = {1}:bv[2])))"
	"%[0-9]+: T[\r\n]" NO_TRACE
	FAIL_REGEX "%[0-9]+: F[\r\n]" "UNKNOWN" "Error" "Aborted|core dumped"
	TIMEOUT 120 REQUIRES ltlsynt bv)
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
# `G(o2[t] & x = i2[t])` wins only for x = 15. A data quantifier over a type
# of finitely many values reads as its expansion, where each value of x is a
# parameter of the game of the operand: `-` holds exactly at the values the
# operand loses for, here `x != 15`. So the specification asks o1[t] = 15,
# which the system meets. Before: UNKNOWN, as `-` over x was decided only
# when its operand won for every value or none.
add_repl_test(quantifier_under_temporal-semantic_negation_over_bound_variable_some_values
	"fragment ctl_star. realizable G(all x:bv[4] (-(G(o2[t]:bv[4] & x = i2[t]:bv[4])) || o1[t]:bv[4] = x))"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "%1: F|UNKNOWN|not implemented|no sound reduction|contradicts itself|Aborted|core dumped"
	TIMEOUT 120 REQUIRES ltlsynt bv)
# The same `-`, at x = 15 only false: there the system must predict the
# input, so the specification is unrealizable. Reading `-` as T or F at
# every value would answer T here.
add_repl_test(quantifier_under_temporal-semantic_negation_over_bound_variable_some_values_lost
	"fragment ctl_star. realizable G(all x:bv[4] (-(G(o2[t]:bv[4] & x = i2[t]:bv[4])) || o1[t-1]:bv[4] = i1[t]:bv[4]))"
	"%1: F[\r\n]" NO_TRACE
	FAIL_REGEX "%1: T|UNKNOWN|not implemented|no sound reduction|contradicts itself|Aborted|core dumped"
	TIMEOUT 120 REQUIRES ltlsynt bv)
# Under `ex`: some x the operand loses for (any but 15) is the value of
# o1[t]. The game choosing x itself would make `-` F and answer F.
add_repl_test(quantifier_under_temporal-semantic_negation_over_bound_variable_some_values_ex
	"fragment ctl_star. realizable G(ex x:bv[4] (-(G(o2[t]:bv[4] & x = i2[t]:bv[4])) && o1[t]:bv[4] = x))"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "%1: F|UNKNOWN|not implemented|no sound reduction|contradicts itself|Aborted|core dumped"
	TIMEOUT 120 REQUIRES ltlsynt bv)
# Control, no verdict before and after: over sbf, of infinitely many values,
# the operand winning for x = 1 only leaves the `-` undecided.
add_repl_test(quantifier_under_temporal-semantic_negation_over_bound_sbf_some_values_control
	"fragment ctl_star. realizable G(all x:sbf (-(G(o2[t]:sbf & x = i2[t]:sbf)) || o1[t]:sbf = x))"
	"UNKNOWN|could not be decided|no sound reduction to LTL|not implemented" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF][\r\n]" "Aborted|core dumped"
	TIMEOUT 120 REQUIRES ltlsynt)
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
	"%1: always [^\r\n]*always o2\\[t\\]:bv\\[1\\] = [^\r\n]*always o2\\[t\\]:bv\\[1\\] = [^\r\n]* && F o1\\[t\\]:bv\\[1\\] = 0 && F o1\\[t\\]:bv\\[1\\] != 0[\r\n]"
	NO_TRACE FAIL_REGEX "always always o2\\[t\\]:bv\\[1\\] = k\\(\\)|ex b1" "Error")

# A variable inside a predicate call is under the body of that predicate,
# which a later definition may give a temporal operator: with
# `k(y) := G(o1[t] = y)`, `k(x)` reads x at every step from the current one
# on. So a witness that reads a stream at a relative time does not go into
# the call. It did, and the normal form was `always k(o1[t]:sbf)`, which with
# that definition admits o1 = 0, 1, 1, ... while the formula keeps o1
# constant.
add_repl_test(quantifier_under_temporal-witness_stays_out_of_predicate_call
	"normalize G(ex x:sbf (x = o1[t]:sbf && k(x)))"
	"%1: always \\(ex b1 [^\r\n]*k\\(b1\\)"
	NO_TRACE FAIL_REGEX "k\\(o1\\[t\\]" "Error")
add_repl_test(quantifier_under_temporal-lookback_witness_stays_out_of_predicate_call
	"normalize G(ex x:bv[8] (o1[t-1]:bv[8] = x && k(x)))"
	"%1: always \\(ex b1 [^\r\n]*k\\(b1\\)"
	NO_TRACE FAIL_REGEX "k\\(o1\\[t-1\\]" "Error")
# The normal form stored before the definition, used after it: o1 is
# constant, so it is not 0 and then 1. `\0451` is the history reference
# `%1` (the payload goes through printf). The call written out puts the
# variable of `ex` over sbf under always, which the LTL skeleton has no
# proposition for: the answer is F, or no verdict, never T.
add_multiline_repl_test(quantifier_under_temporal-call_defined_later_sat_not_true
	"(%2: F[\r\n]|UNKNOWN: |data quantifier `ex` over streams under a temporal operator. realizability could not be decided)"
	"normalize G(ex x:sbf (x = o1[t]:sbf && k(x)))"
	"k(y:sbf) := G(o1[t]:sbf = y)"
	"sat \\0451 && o1[0]:sbf = 0 && o1[1]:sbf = 1"
	FAIL_REGEX "%2: T" "Error" TIMEOUT 120 REQUIRES ltlsynt)
# Control: a function body is a term, read at the step of the call, so the
# witness goes into a function call.
add_repl_test(quantifier_under_temporal-control_witness_into_function_call
	"normalize G(ex x:sbf (x = o1[t]:sbf && h(x) = 0))"
	"%1: always h\\(o1\\[t\\]:sbf\\) = 0[\r\n]" NO_TRACE)

#
# A quantifier binds one value for its whole scope, at every step the
# temporal operators there read. `all x G φ` is `G all x φ` and `ex x F φ` is
# `F ex x φ` for every type; `all x F φ` and `ex x G φ` are not exchanges.
# Over a bitvector the quantifier is the conjunction or disjunction of its
# instances. p(x) is o1[t] = x.
#

# all x G p: one output equal to both values at once.
add_repl_test(quantifier_under_temporal-all_over_always_unrealizable
	"realizable all x:bv[1] (G(o1[t]:bv[1] = x))" "%1: F[\r\n]"
	NO_TRACE FAIL_REGEX "%1: T|could not be decided|must be scoped|UNKNOWN|Error"
	REQUIRES ltlsynt)
# ex x F p: any output.
add_repl_test(quantifier_under_temporal-ex_over_sometimes_realizable
	"realizable ex x:bv[1] (F(o1[t]:bv[1] = x))" "%1: T[\r\n]"
	NO_TRACE FAIL_REGEX "%1: F|could not be decided|must be scoped|UNKNOWN|Error"
	REQUIRES ltlsynt)
# all x F p: F p(0) && F p(1), the output takes each value once.
add_repl_test(quantifier_under_temporal-all_over_sometimes_realizable
	"realizable all x:bv[1] (F(o1[t]:bv[1] = x))" "%1: T[\r\n]"
	NO_TRACE FAIL_REGEX "%1: F|could not be decided|must be scoped|UNKNOWN|Error"
	REQUIRES ltlsynt)
# ex x G p: G p(0) || G p(1), a constant output.
add_repl_test(quantifier_under_temporal-ex_over_always_realizable
	"realizable ex x:bv[1] (G(o1[t]:bv[1] = x))" "%1: T[\r\n]"
	NO_TRACE FAIL_REGEX "%1: F|could not be decided|must be scoped|UNKNOWN|Error"
	REQUIRES ltlsynt)
# all x F p beside G (o1 = 0): only one value is ever taken.
add_repl_test(quantifier_under_temporal-all_over_sometimes_beside_constant_unrealizable
	"realizable (all x:bv[1] (F(o1[t]:bv[1] = x))) && G(o1[t]:bv[1] = 0)" "%1: F[\r\n]"
	NO_TRACE FAIL_REGEX "%1: T|could not be decided|must be scoped|UNKNOWN|Error"
	REQUIRES ltlsynt)
# For every x, at every step, o1 = x implies i1 = x: the output echoes the
# input. A universal over the whole G, and the G over the universal.
add_repl_test(quantifier_under_temporal-all_over_always_echo_realizable
	"realizable all x:bv[1] (G(x != o1[t]:bv[1] || x = i1[t]:bv[1]))" "%1: T[\r\n]"
	NO_TRACE FAIL_REGEX "%1: F|could not be decided|must be scoped|UNKNOWN|Error"
	REQUIRES ltlsynt)
# The request i1[t] is read at the step that chooses y, and a later output
# answers it: echoing the input wins. Read again under F it would ask
# o1 = i1 at the reply step.
add_repl_test(quantifier_under_temporal-guard_keeps_its_step_realizable
	"realizable G(ex y:bv[1] (y = i1[t]:bv[1] && F(o1[t]:bv[1] = y)))" "%1: T[\r\n]"
	NO_TRACE FAIL_REGEX "%1: F|could not be decided|UNKNOWN|Error"
	REQUIRES ltlsynt)
# o1 alternates and o2 is its complement: o2 takes o1's value of each step at
# the next one, while never equal to o1. With o1[t] read under F the two
# would contradict.
add_repl_test(quantifier_under_temporal-witness_answered_later_realizable
	"realizable G(ex x:bv[1] (x = o1[t]:bv[1] && F(o2[t]:bv[1] = x))) && G(o2[t]:bv[1] != o1[t]:bv[1])"
	"%1: T[\r\n]"
	NO_TRACE FAIL_REGEX "%1: F|could not be decided|UNKNOWN|Error"
	REQUIRES ltlsynt)
# o2 keeps o1's value of each step from that step on: o1 is constant, and
# cannot be both 0 and 1.
add_repl_test(quantifier_under_temporal-kept_witness_unrealizable
	"realizable G(ex x:bv[1] (o1[t]:bv[1] = x && G(o2[t]:bv[1] = x))) && F(o1[t]:bv[1] = 0) && F(o1[t]:bv[1] = 1)"
	"%1: F[\r\n]"
	NO_TRACE FAIL_REGEX "%1: T|could not be decided|UNKNOWN|Error"
	REQUIRES ltlsynt)
# Quantifiers on both sides of G and F: for every x the output shows x
# again and again.
add_repl_test(quantifier_under_temporal-alternation_realizable
	"realizable all x:bv[1] (G(ex y:bv[1] (F(all z:bv[1] ((z = x -> o1[t]:bv[1] = z) && y = x)))))"
	"%1: T[\r\n]"
	NO_TRACE FAIL_REGEX "%1: F|could not be decided|must be scoped|UNKNOWN|Error"
	REQUIRES ltlsynt)
add_repl_test(quantifier_under_temporal-all_under_always_over_sometimes_realizable
	"realizable G(all x:bv[1] (F(o1[t]:bv[1] = x)))" "%1: T[\r\n]"
	NO_TRACE FAIL_REGEX "%1: F|could not be decided|UNKNOWN|Error"
	REQUIRES ltlsynt)
# sat reads the same formula: each of four values eventually.
add_repl_test(quantifier_under_temporal-all_over_sometimes_sat
	"sat all x:bv[2] (F(o1[t]:bv[2] = x))" "%1: T[\r\n]"
	NO_TRACE FAIL_REGEX "%1: F|could not be decided|must be scoped|UNKNOWN|Error"
	REQUIRES ltlsynt)
# normalize gives the instances.
add_repl_test(quantifier_under_temporal-all_over_sometimes_normalized
	"normalize all x:bv[1] (F(o1[t]:bv[1] = x))"
	"%1: [^\r\n]*F o1\\[t\\]:bv\\[1\\]'? = [^\r\n]*F o1\\[t\\]:bv\\[1\\]'? = [^\r\n]*[\r\n]"
	NO_TRACE FAIL_REGEX "all b1|all x|must be scoped|Error")
# run plays it: the program writes both values.
add_repl_test(quantifier_under_temporal-all_over_sometimes_runs
	"run 4 steps all x:bv[1] (F(o1[t]:bv[1] = x))"
	"o1\\[3\\] := "
	NO_TRACE FAIL_REGEX "not executable|could not be decided|must be scoped|UNKNOWN|Error"
	REQUIRES ltlsynt)

# The exchanges hold for every type: over sbf and qlt the quantifier moves
# under the operator, where quantifier elimination decides it.
add_repl_test(quantifier_under_temporal-sbf_all_over_always_unrealizable
	"realizable all x:sbf (G(o1[t]:sbf = x))" "%1: F[\r\n]"
	NO_TRACE FAIL_REGEX "%1: T|could not be decided|must be scoped|UNKNOWN|Error"
	REQUIRES ltlsynt)
add_repl_test(quantifier_under_temporal-qlt_ex_over_sometimes_sat
	"sat G(ex x:qlt (F(o1[t]:qlt = x)))" "%1: T[\r\n]"
	NO_TRACE FAIL_REGEX "%1: F|could not be decided|UNKNOWN|Error"
	REQUIRES qlt ltlsynt)
# A quantifier over sbf that no exchange moves gets no verdict.
add_repl_test(quantifier_under_temporal-sbf_all_over_sometimes_no_verdict
	"realizable G(all x:sbf (F(o1[t]:sbf = x)))" "could not be decided"
	NO_TRACE FAIL_REGEX "%[0-9]+: [TF]|Aborted|core dumped")

# The expansion over 2^32 values stops at a limit the user set, with that
# limit's answer: the time limit, or the memory limit on a fast machine.
add_repl_test(quantifier_under_temporal-wide_expansion_reaches_a_user_limit
	"realizable all x:bv[32] (F(o1[t]:bv[32] = x))" "(time|memory) limit"
	FLAGS --time-limit 2 --memory-limit 300
	NO_TRACE FAIL_REGEX "%[0-9]+: [TF]|could not be decided|must be scoped|UNKNOWN|Aborted|core dumped"
	TIMEOUT 120)
