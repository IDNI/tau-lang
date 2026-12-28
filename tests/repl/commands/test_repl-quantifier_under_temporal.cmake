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
# pin of a qlt order) declines such a witness. Where the inner `G` asks the
# value of a stream (`G(o2[t] = x)`), that stream keeps it: the formula is
# `G(o1[t] = o2[t] && G(o2[t+1] = o2[t]))`, for every type. A quantifier binds
# one value for its whole scope, so any other over a bitvector
# is the conjunction (`all`) or disjunction (`ex`) of its instances, one
# per value, where each read stays at its step; one over another type stays.
#

include(add_repl_test)
include(tau_repl_pack)

# Under the inner `always` o2 keeps its own value, and o1[t] is not read there.
add_repl_test(quantifier_under_temporal-bv_witness_stays_off_inner_always
	"normalize G(ex x:bv[2] (o1[t]:bv[2] = x && G(o2[t]:bv[2] = x)))"
	"%1: always \\([^\r\n]*o2\\[t\\]:bv\\[2\\] = o2\\[t-1\\]:bv\\[2\\]"
	NO_TRACE FAIL_REGEX "always o[12]\\[t\\]:bv\\[2\\] = o[12]\\[t\\]|ex b1" "Error")
# The same with the definitional elimination and the case split off.
add_repl_test(quantifier_under_temporal-bv_witness_without_definitional_elimination
	"normalize G(ex x:bv[2] (o1[t]:bv[2] = x && G(o2[t]:bv[2] = x)))"
	"%1: always \\([^\r\n]*o2\\[t\\]:bv\\[2\\] = o2\\[t-1\\]:bv\\[2\\]"
	FLAGS --bv-definitional-elimination false --bv-case-split false
	NO_TRACE FAIL_REGEX "always o[12]\\[t\\]:bv\\[2\\] = o[12]\\[t\\]|ex b1" "Error")
add_repl_test(quantifier_under_temporal-sbf_witness_stays_off_inner_always
	"normalize G(ex x:sbf (o1[t]:sbf = x && G(o2[t]:sbf = x)))"
	"%1: always \\([^\r\n]*o2\\[t\\]:sbf = o2\\[t-1\\]:sbf"
	NO_TRACE FAIL_REGEX "always o[12]\\[t\\]:sbf = o[12]\\[t\\]|ex b1" "Error")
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
	"%1: always \\([^\r\n]*o2\\[t\\]:sbf = o2\\[t-1\\]:sbf"
	NO_TRACE FAIL_REGEX "always o[12]\\[t\\]:sbf = o[12]\\[t\\]|ex b1" "Error")
# `o1[t] <= x <= o1[t]` pins the qlt point x to o1[t].
add_repl_test(quantifier_under_temporal-qlt_pin_stays_off_inner_always
	"normalize G(ex x:qlt (o1[t]:qlt <= x && x <= o1[t]:qlt && G(o2[t]:qlt = x)))"
	"%1: always \\([^\r\n]*o2\\[t\\]:qlt = o2\\[t-1\\]:qlt"
	NO_TRACE FAIL_REGEX "always o[12]\\[t\\]:qlt = o[12]\\[t\\]|ex b1" "Error")
add_repl_test(quantifier_under_temporal-qlt_witness_stays_off_inner_always
	"normalize G(ex x:qlt (o1[t]:qlt = x && G(o2[t]:qlt = x)))"
	"%1: always \\([^\r\n]*o2\\[t\\]:qlt = o2\\[t-1\\]:qlt"
	NO_TRACE FAIL_REGEX "always o[12]\\[t\\]:qlt = o[12]\\[t\\]|ex b1" "Error")

# o2 keeps the value o1 has at each step from that step on, so o1 is
# constant and cannot be both 0 and 1.
add_repl_test(quantifier_under_temporal-bv_constant_stream_sat_not_true
	"sat G(ex x:bv[2] (o1[t]:bv[2] = x && G(o2[t]:bv[2] = x))) && F(o1[t]:bv[2] = {0}:bv[2]) && F(o1[t]:bv[2] = {1}:bv[2])"
	"%[0-9]+: F[\r\n]"
	NO_TRACE FAIL_REGEX "%[0-9]+: T[\r\n]|could not be decided|not decided yet|no rule decides|UNKNOWN" "Error" TIMEOUT 120 REQUIRES ltlsynt)
# o2 settles on the value o1 has at each step: o1 is constant again.
add_repl_test(quantifier_under_temporal-bv_settling_stream_sat_not_true
	"sat G(ex x:bv[1] (o1[t]:bv[1] = x && F(G(o2[t]:bv[1] = x)))) && F(o1[t]:bv[1] = 0) && F(o1[t]:bv[1] = 1)"
	"%[0-9]+: F[\r\n]"
	NO_TRACE FAIL_REGEX "%[0-9]+: T[\r\n]|could not be decided|not decided yet|no rule decides|UNKNOWN" "Error" TIMEOUT 120 REQUIRES ltlsynt)
# o1 = 0, 1, 0, ... and o2 = 1 - o1: o2 takes o1's value of each step at the
# next one, and never equals o1 at the same step.
add_repl_test(quantifier_under_temporal-bv_later_value_sat_not_false
	"sat G(ex x:bv[1] (o1[t]:bv[1] = x && F(o2[t]:bv[1] = x))) && G(o2[t]:bv[1] != o1[t]:bv[1])"
	"%[0-9]+: T[\r\n]"
	NO_TRACE FAIL_REGEX "%[0-9]+: F[\r\n]|could not be decided|not decided yet|no rule decides|UNKNOWN" "Error" TIMEOUT 120 REQUIRES ltlsynt)
# o1 keeps its value from each step on, so it is constant.
add_repl_test(quantifier_under_temporal-sbf_constant_stream_sat_not_true
	"sat G(ex x:sbf (o1[t]:sbf = x && G(o1[t]:sbf = x))) && F(o1[t]:sbf = 0) && F(o1[t]:sbf != 0)"
	"%[0-9]+: F[\r\n]"
	NO_TRACE FAIL_REGEX "%[0-9]+: T[\r\n]|could not be decided|not decided yet|no rule decides|UNKNOWN" "Error" TIMEOUT 120)
# With o3 never 0, x is o1[t] and o2 keeps it from each step on: o1 is
# constant.
add_repl_test(quantifier_under_temporal-unique_zero_sat_not_true
	"sat G(ex x:sbf ((x ^ o1[t]:sbf = 0 || o3[t]:sbf = 0) && G(o2[t]:sbf = x))) && G(o3[t]:sbf != 0) && F(o1[t]:sbf = 0) && F(o1[t]:sbf != 0)"
	"%[0-9]+: F[\r\n]"
	NO_TRACE FAIL_REGEX "%[0-9]+: T[\r\n]|could not be decided|not decided yet|no rule decides|UNKNOWN" "Error" TIMEOUT 120)

# Controls. Without a temporal operator in the scope the witness is still
# substituted.
add_repl_test(quantifier_under_temporal-control_bv_same_step
	"normalize G(ex x:bv[8] (o1[t]:bv[8] = x && o2[t]:bv[8] = x))"
	"%1: always (o2\\[t\\]:bv\\[8\\] = o1\\[t\\]:bv\\[8\\]|o1\\[t\\]:bv\\[8\\] = o2\\[t\\]:bv\\[8\\])[\r\n]"
	NO_TRACE)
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
	"%1: always o2\\[t\\]:bv\\[8\\] = { 3 }:bv\\[8\\]" NO_TRACE)
add_repl_test(quantifier_under_temporal-control_fixed_step_witness
	"normalize G(ex x:bv[8] (x = o1[0]:bv[8] && G(o2[t]:bv[8] = x)))"
	"%1: always (o2\\[t\\]:bv\\[8\\] = o1\\[0\\]:bv\\[8\\]|o1\\[0\\]:bv\\[8\\] = o2\\[t\\]:bv\\[8\\])[\r\n]"
	NO_TRACE)
# The same under `all`, and beside a part that does not name the value: one
# instance, not one for each of the 256 values.
add_repl_test(quantifier_under_temporal-control_fixed_step_witness_all
	"normalize G(all x:bv[8] (x != o1[0]:bv[8] || G(o2[t]:bv[8] = x)))"
	"%1: always (o2\\[t\\]:bv\\[8\\] = o1\\[0\\]:bv\\[8\\]|o1\\[0\\]:bv\\[8\\] = o2\\[t\\]:bv\\[8\\])[\r\n]"
	NO_TRACE)

# These formulas held the old semantic negation `-` (a negated
# realizability verdict) under ex, all and G, and over the variables those
# bind. `-` is now the complement of a set of programs, allowed only at the
# top level of a specification (see
# test_repl-semantic_operators), so each formula is refused.
add_repl_test(quantifier_under_temporal-witness_stays_off_semantic_negation_refused
	"qelim G(ex x:sbf (x = o1[0]:sbf && -(o1[0]:sbf != x)))"
	"allowed only at the top level of a specification" NO_TRACE NO_FAIL_REGEX)
add_repl_test(quantifier_under_temporal-semantic_negation_sat_not_true_refused
	"sat G(ex x:sbf (x = o1[0]:sbf && -(o1[0]:sbf != x)))"
	"allowed only at the top level of a specification" NO_TRACE NO_FAIL_REGEX)
add_repl_test(quantifier_under_temporal-constant_witness_stays_off_semantic_negation_refused
	"sat G(ex x:sbf (x = 0 && -(x != 0)))"
	"allowed only at the top level of a specification" NO_TRACE NO_FAIL_REGEX)
add_repl_test(quantifier_under_temporal-case_split_stays_off_semantic_negation_refused
	"sat G(ex x:bv[2] (-(x = {1}:bv[2])))"
	"allowed only at the top level of a specification" NO_TRACE NO_FAIL_REGEX)
add_repl_test(quantifier_under_temporal-free_variable_under_semantic_negation_refused
	"sat G(x:sbf = 0 && -(x:sbf != 0))"
	"allowed only at the top level of a specification" NO_TRACE NO_FAIL_REGEX)
add_repl_test(quantifier_under_temporal-semantic_negation_over_bound_variable_true_refused
	"realizable G(all x:bv[4] (-(G(i2[t]:bv[4] = x)) || o1[t-1]:bv[4] = i1[t]:bv[4]))"
	"allowed only at the top level of a specification" NO_TRACE NO_FAIL_REGEX)
add_repl_test(quantifier_under_temporal-semantic_negation_over_bound_variable_false_refused
	"realizable G(all x:bv[4] (-(G(o2[t]:bv[4] = x)) || o1[t-1]:bv[4] = i1[t]:bv[4]))"
	"allowed only at the top level of a specification" NO_TRACE NO_FAIL_REGEX)
add_repl_test(quantifier_under_temporal-semantic_negation_over_bound_variable_some_values_refused
	"realizable G(all x:bv[4] (-(G(o2[t]:bv[4] & x = i2[t]:bv[4])) || o1[t]:bv[4] = x))"
	"allowed only at the top level of a specification" NO_TRACE NO_FAIL_REGEX)
add_repl_test(quantifier_under_temporal-semantic_negation_over_bound_variable_some_values_lost_refused
	"realizable G(all x:bv[4] (-(G(o2[t]:bv[4] & x = i2[t]:bv[4])) || o1[t-1]:bv[4] = i1[t]:bv[4]))"
	"allowed only at the top level of a specification" NO_TRACE NO_FAIL_REGEX)
add_repl_test(quantifier_under_temporal-semantic_negation_over_bound_variable_some_values_ex_refused
	"realizable G(ex x:bv[4] (-(G(o2[t]:bv[4] & x = i2[t]:bv[4])) && o1[t]:bv[4] = x))"
	"allowed only at the top level of a specification" NO_TRACE NO_FAIL_REGEX)
add_repl_test(quantifier_under_temporal-semantic_negation_over_bound_sbf_some_values_control_refused
	"realizable G(all x:sbf (-(G(o2[t]:sbf & x = i2[t]:sbf)) || o1[t]:sbf = x))"
	"allowed only at the top level of a specification" NO_TRACE NO_FAIL_REGEX)
add_repl_test(quantifier_under_temporal-semantic_negation_over_constant_control_refused
	"realizable G(-(G(i2[t]:bv[4] = {3}:bv[4])) || o1[t-1]:bv[4] = i1[t]:bv[4])"
	"allowed only at the top level of a specification" NO_TRACE NO_FAIL_REGEX)


# A reference is no stable term: its definition may come later as a read at
# the current step (`k() := o1[t]`), so the witness k() is not carried under
# the inner F.
add_repl_test(quantifier_under_temporal-reference_witness_stays_off_inner_always
	"normalize G(ex x:bv[1] (k():bv[1] = x && F(o2[t]:bv[1] = x)))"
	"%1: always [^\r\n]*F o2\\[t\\]:bv\\[1\\]'? = [^\r\n]*F o2\\[t\\]:bv\\[1\\]'? = "
	NO_TRACE FAIL_REGEX "F o2\\[t\\]:bv\\[1\\]'? = k\\(\\)|F k|ex b1" "Error")

# A variable inside a predicate call is under the body of that predicate,
# which a later definition may give a temporal operator: with
# `k(y) := G(o1[t] = y)`, `k(x)` reads x at every step from the current one
# on. So a witness that reads a stream at a relative time does not go into
# the call. It did, and the normal form was `always k(o1[t]:sbf)`, which with
# that definition admits o1 = 0, 1, 1, ... while the formula keeps o1
# constant. With no definition of k the quantifier cannot be eliminated, and
# the text is refused.
add_repl_test(quantifier_under_temporal-witness_stays_out_of_predicate_call
	"normalize G(ex x:sbf (x = o1[t]:sbf && k(x)))"
	"no definition applies to it \\(value=k\\(b1\\)\\)"
	NO_TRACE FAIL_REGEX "k\\(o1\\[t\\]|%1:" "Error")
add_repl_test(quantifier_under_temporal-lookback_witness_stays_out_of_predicate_call
	"normalize G(ex x:bv[8] (o1[t-1]:bv[8] = x && k(x)))"
	"no definition applies to it \\(value=k\\(b1\\)\\)"
	NO_TRACE FAIL_REGEX "k\\(o1\\[t-1\\]|%1:" "Error")
# With the definition o1 is constant, so it is not 0 and then 1. Typed before
# the definition, the text leaves no entry in the history that a later line can
# use. `\0451` is the history reference `%1` (the payload goes through printf).
add_multiline_repl_test(quantifier_under_temporal-call_defined_first_sat_not_true
	"%1: F[\r\n]"
	"k(y:sbf) := G(o1[t]:sbf = y)"
	"sat G(ex x:sbf (x = o1[t]:sbf && k(x))) && o1[0]:sbf = 0 && o1[1]:sbf = 1"
	FAIL_REGEX "%1: T|could not be decided|UNKNOWN" "Error" TIMEOUT 120)
add_multiline_repl_test(quantifier_under_temporal-call_defined_later_sat_not_true
	"no definition applies to it \\(value=k\\(b1\\)\\).*History location does not exist"
	"normalize G(ex x:sbf (x = o1[t]:sbf && k(x)))"
	"k(y:sbf) := G(o1[t]:sbf = y)"
	"sat \\0451 && o1[0]:sbf = 0 && o1[1]:sbf = 1"
	FAIL_REGEX "%[12]: |could not be decided|UNKNOWN" "Error" TIMEOUT 120)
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
	NO_TRACE FAIL_REGEX "%1: T|could not be decided|not decided yet|no rule decides|must be scoped|UNKNOWN|Error"
	REQUIRES ltlsynt)
# ex x F p: any output.
add_repl_test(quantifier_under_temporal-ex_over_sometimes_realizable
	"realizable ex x:bv[1] (F(o1[t]:bv[1] = x))" "%1: T[\r\n]"
	NO_TRACE FAIL_REGEX "%1: F|could not be decided|not decided yet|no rule decides|must be scoped|UNKNOWN|Error"
	REQUIRES ltlsynt)
# all x F p: F p(0) && F p(1), the output takes each value once.
add_repl_test(quantifier_under_temporal-all_over_sometimes_realizable
	"realizable all x:bv[1] (F(o1[t]:bv[1] = x))" "%1: T[\r\n]"
	NO_TRACE FAIL_REGEX "%1: F|could not be decided|not decided yet|no rule decides|must be scoped|UNKNOWN|Error"
	REQUIRES ltlsynt)
# ex x G p: G p(0) || G p(1), a constant output.
add_repl_test(quantifier_under_temporal-ex_over_always_realizable
	"realizable ex x:bv[1] (G(o1[t]:bv[1] = x))" "%1: T[\r\n]"
	NO_TRACE FAIL_REGEX "%1: F|could not be decided|not decided yet|no rule decides|must be scoped|UNKNOWN|Error"
	REQUIRES ltlsynt)
# all x F p beside G (o1 = 0): only one value is ever taken.
add_repl_test(quantifier_under_temporal-all_over_sometimes_beside_constant_unrealizable
	"realizable (all x:bv[1] (F(o1[t]:bv[1] = x))) && G(o1[t]:bv[1] = 0)" "%1: F[\r\n]"
	NO_TRACE FAIL_REGEX "%1: T|could not be decided|not decided yet|no rule decides|must be scoped|UNKNOWN|Error"
	REQUIRES ltlsynt)
# For every x, at every step, o1 = x implies i1 = x: the output echoes the
# input. A universal over the whole G, and the G over the universal.
add_repl_test(quantifier_under_temporal-all_over_always_echo_realizable
	"realizable all x:bv[1] (G(x != o1[t]:bv[1] || x = i1[t]:bv[1]))" "%1: T[\r\n]"
	NO_TRACE FAIL_REGEX "%1: F|could not be decided|not decided yet|no rule decides|must be scoped|UNKNOWN|Error"
	REQUIRES ltlsynt)
# The request i1[t] is read at the step that chooses y, and a later output
# answers it: echoing the input wins. Read again under F it would ask
# o1 = i1 at the reply step.
add_repl_test(quantifier_under_temporal-guard_keeps_its_step_realizable
	"realizable G(ex y:bv[1] (y = i1[t]:bv[1] && F(o1[t]:bv[1] = y)))" "%1: T[\r\n]"
	NO_TRACE FAIL_REGEX "%1: F|could not be decided|not decided yet|no rule decides|UNKNOWN|Error"
	REQUIRES ltlsynt)
# o1 alternates and o2 is its complement: o2 takes o1's value of each step at
# the next one, while never equal to o1. With o1[t] read under F the two
# would contradict.
add_repl_test(quantifier_under_temporal-witness_answered_later_realizable
	"realizable G(ex x:bv[1] (x = o1[t]:bv[1] && F(o2[t]:bv[1] = x))) && G(o2[t]:bv[1] != o1[t]:bv[1])"
	"%1: T[\r\n]"
	NO_TRACE FAIL_REGEX "%1: F|could not be decided|not decided yet|no rule decides|UNKNOWN|Error"
	REQUIRES ltlsynt)
# o2 keeps o1's value of each step from that step on: o1 is constant, and
# cannot be both 0 and 1.
add_repl_test(quantifier_under_temporal-kept_witness_unrealizable
	"realizable G(ex x:bv[1] (o1[t]:bv[1] = x && G(o2[t]:bv[1] = x))) && F(o1[t]:bv[1] = 0) && F(o1[t]:bv[1] = 1)"
	"%1: F[\r\n]"
	NO_TRACE FAIL_REGEX "%1: T|could not be decided|not decided yet|no rule decides|UNKNOWN|Error"
	REQUIRES ltlsynt)
# Quantifiers on both sides of G and F: for every x the output shows x
# again and again.
add_repl_test(quantifier_under_temporal-alternation_realizable
	"realizable all x:bv[1] (G(ex y:bv[1] (F(all z:bv[1] ((z = x -> o1[t]:bv[1] = z) && y = x)))))"
	"%1: T[\r\n]"
	NO_TRACE FAIL_REGEX "%1: F|could not be decided|not decided yet|no rule decides|must be scoped|UNKNOWN|Error"
	REQUIRES ltlsynt)
add_repl_test(quantifier_under_temporal-all_under_always_over_sometimes_realizable
	"realizable G(all x:bv[1] (F(o1[t]:bv[1] = x)))" "%1: T[\r\n]"
	NO_TRACE FAIL_REGEX "%1: F|could not be decided|not decided yet|no rule decides|UNKNOWN|Error"
	REQUIRES ltlsynt)
# sat reads the same formula: each of four values eventually.
add_repl_test(quantifier_under_temporal-all_over_sometimes_sat
	"sat all x:bv[2] (F(o1[t]:bv[2] = x))" "%1: T[\r\n]"
	NO_TRACE FAIL_REGEX "%1: F|could not be decided|not decided yet|no rule decides|must be scoped|UNKNOWN|Error"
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
	NO_TRACE FAIL_REGEX "not executable|could not be decided|not decided yet|no rule decides|must be scoped|UNKNOWN|Error"
	REQUIRES ltlsynt)

# The exchanges hold for every type: over sbf and qlt the quantifier moves
# under the operator, where quantifier elimination decides it.
add_repl_test(quantifier_under_temporal-sbf_all_over_always_unrealizable
	"realizable all x:sbf (G(o1[t]:sbf = x))" "%1: F[\r\n]"
	NO_TRACE FAIL_REGEX "%1: T|could not be decided|not decided yet|no rule decides|must be scoped|UNKNOWN|Error"
	REQUIRES ltlsynt)
add_repl_test(quantifier_under_temporal-qlt_ex_over_sometimes_sat
	"sat G(ex x:qlt (F(o1[t]:qlt = x)))" "%1: T[\r\n]"
	NO_TRACE FAIL_REGEX "%1: F|could not be decided|not decided yet|no rule decides|UNKNOWN|Error"
	REQUIRES qlt ltlsynt)
# A quantifier over sbf that no exchange moves gets no verdict, where an `always`
# binds the output to its last value.
add_repl_test(quantifier_under_temporal-sbf_all_over_sometimes_no_verdict
	"realizable (G(all x:sbf (F(o1[t]:sbf = x)))) && (G([t > 0] -> o1[t]:sbf != o1[t-1]:sbf))" "no rule decides this quantifier around a temporal operator"
	NO_TRACE FAIL_REGEX "%[0-9]+: [TF]|Aborted|core dumped")

# Every value comes at a step of its own: T, and no value is written out for it. The
# program that the self-check plays writes out 2^32 values, and stops at a limit the
# user set with that limit's answer: the time limit, or the memory limit on a fast
# machine.
add_repl_test(quantifier_under_temporal-wide_quantifier_is_decided_at_once
	"realizable all x:bv[32] (F(o1[t]:bv[32] = x))" "%1: T[\r\n]"
	FLAGS --time-limit 2 --memory-limit 300 ENV TAU_LTL_SELF_CHECK_STEPS=0
	NO_TRACE FAIL_REGEX "limit reached|%1: F|UNKNOWN|Aborted|core dumped" TIMEOUT 120)
add_repl_test(quantifier_under_temporal-wide_expansion_reaches_a_user_limit
	"realizable all x:bv[32] (F(o1[t]:bv[32] = x))" "(time|memory) limit"
	FLAGS --time-limit 2 --memory-limit 300 ENV TAU_LTL_SELF_CHECK_STEPS=64
	NO_TRACE FAIL_REGEX "%[0-9]+: [TF]|could not be decided|not decided yet|no rule decides|must be scoped|UNKNOWN|Aborted|core dumped"
	TIMEOUT 120)

#
# A value that the formula names, for types with infinitely many values. The
# answers are worked out from the meaning: one value for the whole scope.
#
function(value_test name command answer)
	string(REPLACE "T" "F" _other "${answer}")
	if (_other STREQUAL answer)
		set(_other T)
	endif()
	add_repl_test(quantifier_under_temporal-value_${name} "${command}"
		"%[0-9]+: ${answer}[\r\n]" NO_TRACE FAIL_REGEX
		"%[0-9]+: ${_other}[\r\n]|could not be decided|must be scoped|UNKNOWN|Error"
		TIMEOUT 60 ${ARGN})
endfunction()

# o1 keeps its value from each step on: it is constant.
set(_kept "always (ex x:sbf x = o1[t]:sbf && G(o1[t]:sbf = x))")
value_test(kept_not_two_values
	"sat ${_kept} && o1[0]:sbf = 0 && o1[1]:sbf = 1" F)
value_test(kept_one_value "sat ${_kept} && o1[0]:sbf = 0 && o1[1]:sbf = 0" T)
# The value of the whole formula, chosen once: a constant stream. A program
# makes its output one, and no program makes the input one.
value_test(constant_output "realizable ex x:sbf G(o1[t]:sbf = x)" T)
value_test(constant_output_not_two_values
	"sat (ex x:sbf G(o1[t]:sbf = x)) && o1[0]:sbf = 0 && o1[1]:sbf = 1" F)
value_test(constant_input "realizable ex x:sbf G(i1[t]:sbf = x)" F)
value_test(output_never_constant "realizable all x:sbf F(o1[t]:sbf != x)" T)
# One value for all steps against inputs that take every value one after the other.
value_test(never_the_input "realizable ex x:sbf G(i1[t]:sbf != x)" F)
value_test(never_the_input_finite_type "realizable ex x:bv[2] G(i1[t]:bv[2] != x)" F
	REQUIRES bv)
value_test(above_every_input "realizable ex x:qlt G(i1[t]:qlt < x)" F REQUIRES qlt)
value_test(disjoint_from_the_input "realizable ex x:sbf G(i1[t]:sbf & x = 0)" T)
value_test(disjoint_from_the_input_not_0 "realizable ex x:sbf G(i1[t]:sbf & x = 0 && x != 0)" F)
# The second input is free where the first is 0.
value_test(one_answer_to_a_request
	"realizable ex x:sbf G(i1[t]:sbf = 0 -> i2[t]:sbf = x)" F)
value_test(either_the_input_or_the_output
	"realizable ex x:sbf G(i1[t]:sbf = x || o1[t]:sbf = 0 && i1[t] != 0)" T)
value_test(two_values_against_an_input
	"realizable ex x:sbf ex y:sbf G(i1[t]:sbf = x || i1[t] = y)" F)
value_test(either_of_two_values_with_an_output
	"realizable (ex x:sbf G(i1[t]:sbf != x)) || (ex y:sbf G(o1[t]:sbf & y = i1[t] & y && y != 0))" T)
# An output of the step before protects x, so no question of one step decides.
value_test(protected_by_the_step_before
	"realizable ex x:sbf G([t > 0] -> (o1[t-1]:sbf = 1 || i1[t]:sbf != x))" T)
# One output cannot be every value, though each value has an output of its own.
value_test(one_output_for_all_values
	"realizable all y:sbf ex x:sbf G(o1[t]:sbf = y && x = y)" F)
# The system ends a finite trace after its first step.
value_test(never_the_input_finite_trace "realizable ex x:sbf G(i1[t]:sbf != x)" T
	FLAGS --ltl-semantics finite)
value_test(above_every_input_finite_trace "realizable ex x:qlt G(i1[t]:qlt < x)" T
	FLAGS --ltl-semantics finite REQUIRES qlt)
value_test(no_value_at_one_step_finite_trace
	"realizable ex x:sbf G(i1[t]:sbf = 0 && x != 0)" F
	FLAGS --ltl-semantics finite)
# A constant input can be copied from each step on.
value_test(input_kept "realizable G(ex x:sbf (x = i1[t]:sbf && G(o1[t]:sbf = x)))" F)
value_test(constant_input_kept
	"realizable (G(i1[t+1]:sbf = i1[t]:sbf)) -> (G(ex x:sbf (x = i1[t]:sbf && G(o1[t]:sbf = x))))" T)
# The dual: whatever o1 is, it is something else later.
value_test(always_changes "realizable G(all x:sbf (x != o1[t]:sbf || F(o1[t]:sbf != x)))" T)
value_test(always_changes_not_settled
	"sat (G(all x:sbf (x != o1[t]:sbf || F(o1[t]:sbf != x)))) && F(G(o1[t+1]:sbf = o1[t]:sbf))" F)
# Two streams that keep one value are equal, and two different values make
# two different streams.
value_test(shared "sat (ex x:sbf (G(o1[t]:sbf = x) && G(o2[t]:sbf = x))) && F(o1[t]:sbf != o2[t]:sbf)" F)
value_test(two_values
	"sat G(ex x:sbf ex y:sbf (x != y && G(o1[t]:sbf = x) && G(o2[t]:sbf = y)))" T)
value_test(two_values_not_equal
	"sat (G(ex x:sbf ex y:sbf (x != y && G(o1[t]:sbf = x) && G(o2[t]:sbf = y)))) && G(o1[t]:sbf = o2[t]:sbf)" F)
# The complement names the value too: o2 is always o1', never o1.
value_test(complement
	"sat (G(ex x:sbf (x' = o1[t]:sbf && G(o2[t]:sbf = x)))) && F(o1[t]:sbf = o2[t]:sbf)" F)
# The rest of the G reads the value where the stream has it.
value_test(rest_reads_the_value
	"sat (ex x:sbf G(o1[t]:sbf = x && o2[t]:sbf = x')) && F(o2[t]:sbf = 0) && F(o1[t]:sbf = 0)" F)
# A term that does not change goes under every operator.
value_test(first_step_under_sometimes
	"sat (G(ex x:sbf (x = o1[0]:sbf && F(o2[t]:sbf = x)))) && G(o2[t]:sbf = 0) && o1[0]:sbf = 1" F)
# The value ends no stretch, so the quantifier goes under the until.
value_test(all_left_of_until "realizable all x:sbf ((o1[t]:sbf = x) U (o2[t]:sbf = 0))" T)
value_test(all_left_of_until_never_over
	"realizable (all x:sbf ((o1[t]:sbf = x) U (o2[t]:sbf = 0))) && o2[0]:sbf = 1" F)
value_test(ex_right_of_until
	"realizable (ex x:sbf ((o1[t]:sbf = 0) U (o2[t]:sbf = x && o3[t]:sbf = x))) && G(o2[t]:sbf != o3[t]:sbf)" F)
# 2^64 values are not listed when the formula names the one.
value_test(wide "sat (G(ex x:bv[64] (x = o1[t]:bv[64] && G(o1[t]:bv[64] = x)))) && F(o1[t]:bv[64] = {0}:bv[64]) && F(o1[t]:bv[64] = {1}:bv[64])" F
	REQUIRES bv)
# Over finite traces nothing is asked after the last step.
value_test(finite_constant
	"sat ${_kept} && F(o1[t]:sbf = 0)" T FLAGS --ltl-semantics finite)
value_test(finite_not_two_values
	"sat ${_kept} && (F(o1[t]:sbf = 0)) && F(o1[t]:sbf != 0)" F
	FLAGS --ltl-semantics finite)
# A trace on which every o3[t+1] is neither 0 nor 1 has one step.
value_test(finite_one_step_is_constant
	"sat (all x:sbf F(o1[t]:sbf != x)) && G(o3[t+1]:bv[1] != 0) && G(o3[t+1]:bv[1] != 1)" F
	FLAGS --ltl-semantics finite REQUIRES bv)
# run plays the kept value.
add_repl_test(quantifier_under_temporal-value_runs
	"run 3 steps (ex x:sbf G(o1[t]:sbf = x)) && o1[0]:sbf = 1"
	"o1\\[2\\] := 1" NO_TRACE
	FAIL_REGEX "o1\\[[012]\\] := 0|could not be decided|must be scoped|Error" TIMEOUT 60)

#
# The value also stands beside the operator that keeps it, outside every temporal
# operator: a statement is read at step 0, so it is the value there. The read is
# none the user wrote, and is not refused as one without a step.
#
value_test(beside "realizable ex x:sbf (x != 0 && G(o1[t]:sbf = x))" T)
value_test(beside_never_the_other
	"realizable ex x:sbf (x != 0 && G(o1[t]:sbf = x) && F(o1[t]:sbf = 0))" F)
value_test(beside_input "realizable ex x:sbf (x != 0 && G(i1[t]:sbf = x))" F)
value_test(beside_all "realizable all x:sbf (x = 0 || F(o1[t]:sbf != x))" T)
value_test(beside_all_constant
	"sat (all x:sbf (x = 0 || F(o1[t]:sbf != x))) && G(o1[t]:sbf = 1)" F)
value_test(beside_term
	"realizable ex x:bv[1] (x + {1}:bv[1] = {1}:bv[1] && G(o1[t]:bv[1] = x))" T
	REQUIRES bv)
# 2^64 values are not listed here either.
value_test(beside_wide
	"sat ex x:bv[64] (x != {1}:bv[64] && G(o1[t]:bv[64] = x))" T REQUIRES bv)
value_test(beside_a_read_back
	"realizable (ex x:bv[1] (x != 0 && G(o1[t]:bv[1] = x))) && G([t > 0] -> o2[t]:bv[1] = o2[t-1]:bv[1])" T
	REQUIRES bv)
# A bare read that is written stays refused.
add_repl_test(quantifier_under_temporal-bare_read_beside_a_kept_value
	"realizable ex x:bv[1] (x != 0 && o2[t]:bv[1] = 0 && G(o1[t]:bv[1] = x))"
	"Time t occurs outside a temporal operator|must be scoped"
	NO_TRACE FAIL_REGEX "%[0-9]+: [TF][\r\n]" REQUIRES bv)
# Calls of definitions with a parameter, a function and a predicate.
set(_call_error
	"%[0-9]+: F|too open|must be scoped|could not be decided|UNKNOWN|Error")
add_multiline_repl_test(quantifier_under_temporal-beside_a_function_call
	"%[0-9]+: T[\r\n]"
	"f(x:bv[1]):bv[1] := x + {1}:bv[1]"
	"realizable ex v:bv[1] (f(v) = {1}:bv[1] && (G o1[t]:bv[1] = v))"
	FAIL_REGEX "${_call_error}" TIMEOUT 60 REQUIRES bv)
add_multiline_repl_test(quantifier_under_temporal-beside_a_function_call_run
	"o1\\[1\\] := 0"
	"f(x:bv[1]):bv[1] := x + {1}:bv[1]"
	"run 2 steps ex v:bv[1] (f(v) = {1}:bv[1] && (G o1[t]:bv[1] = v))"
	FAIL_REGEX "o1\\[[01]\\] := \\{? ?1|too open|must be scoped|Error"
	TIMEOUT 60 REQUIRES bv)
add_multiline_repl_test(quantifier_under_temporal-kept_by_a_predicate_call
	"%[0-9]+: T[\r\n]"
	"p(x:bv[1]) := G o1[t]:bv[1] = x"
	"realizable ex v:bv[1] (v != 0 && p(v))"
	FAIL_REGEX "${_call_error}" TIMEOUT 60 REQUIRES bv)
add_multiline_repl_test(quantifier_under_temporal-beside_in_a_definition
	"%[0-9]+: T[\r\n]"
	"p() := ex v:bv[1] (v != 0 && (G o1[t]:bv[1] = v))"
	"realizable p()"
	FAIL_REGEX "${_call_error}" TIMEOUT 60 REQUIRES bv)
# A value read at the current step is not put into a predicate call: the definition
# may read it at other steps. `r(x)` asks the value of o3 at every later step, and
# the `G` of the definition names x there, so an input that changes breaks it.
set(_r "r(x:sbf) := G(o3[t]:sbf = x)")
set(_from_input "ex x:sbf (x = i1[t]:sbf && r(x) && G(o2[t]:sbf = 0))")
add_multiline_repl_test(quantifier_under_temporal-value_into_a_predicate_call
	"%[0-9]+: F[\r\n]" "${_r}" "realizable G(${_from_input})"
	FAIL_REGEX "%[0-9]+: T|Error" TIMEOUT 60)
add_multiline_repl_test(quantifier_under_temporal-value_into_a_predicate_call_all
	"%[0-9]+: F[\r\n]" "${_r}"
	"realizable G(all x:sbf (x != i1[t]:sbf || r(x) || F(i2[t]:sbf != 0)))"
	FAIL_REGEX "%[0-9]+: T|Error" TIMEOUT 60)
add_multiline_repl_test(quantifier_under_temporal-value_into_a_predicate_call_kept
	"%[0-9]+: T[\r\n]" "${_r}"
	"realizable G(ex x:sbf (x = o1[t]:sbf && r(x) && G(o2[t]:sbf = 0)))"
	FAIL_REGEX "%[0-9]+: F|Error" TIMEOUT 60)
# Where the call is not defined yet the quantifier over its argument cannot be
# eliminated, and nothing is stored.
add_multiline_repl_test(quantifier_under_temporal-value_into_a_later_predicate_call
	"no definition applies to it \\(value=r\\(b1\\)\\).*History location does not exist"
	"normalize G(${_from_input})" "${_r}" "realizable %1"
	FAIL_REGEX "%[0-9]+: [TF][\r\n]|Error" TIMEOUT 60)
# A definition that reads the current step only keeps its answers.
add_multiline_repl_test(quantifier_under_temporal-value_into_a_call_of_this_step
	"%[0-9]+: T[\r\n]" "none(x:sbf) := x = 0"
	"realizable G(ex x:sbf (x = o1[t]:sbf && none(x) && G(o2[t]:sbf = 0)))"
	FAIL_REGEX "%[0-9]+: F|Error" TIMEOUT 60)
# The `G` beside a call keeps the value in o1, also outside of every temporal
# operator, where it is the value at step 0.
add_multiline_repl_test(quantifier_under_temporal-value_beside_a_predicate_call
	"%[0-9]+: T[\r\n]" "some(x:sbf) := x != 0"
	"realizable ex v:sbf (some(v) && G(o1[t]:sbf = v))"
	FAIL_REGEX "%[0-9]+: F|not decided|Error" TIMEOUT 60)
add_multiline_repl_test(quantifier_under_temporal-value_beside_a_predicate_call_all
	"%[0-9]+: F[\r\n]" "some(x:sbf) := x != 0"
	"valid all v:sbf (some(v) || F(i1[t]:sbf = v))"
	FAIL_REGEX "%[0-9]+: T|not decided|Error" TIMEOUT 60)
foreach(_scope IN ITEMS "" "G")
	add_raw_repl_test(quantifier_under_temporal-value_beside_a_call_in_a_file${_scope}
		"d=$(mktemp -d) && printf 'some(x:sbf) := x != 0.\\no1 : sbf := out console.\\n${_scope}(ex v:sbf (some(v) && G(o1[t] = v))).\\n' > $d/s.tau && ${TAU_RUN} --quit $d/s.tau < /dev/null; rm -rf $d"
		"o1\\[1\\] := " FAIL_REGEX "not decided|unresolved|Error" REQUIRES hostfs)
endforeach()
# A normal form can come to stand under a G, so no step is written into it, also
# where a command on the same line decides the same formula.
set(_beside "ex x:bv[1] (x != 0 && G(o1[t]:bv[1] = x))")
add_repl_test(quantifier_under_temporal-beside_normal_form
	"normalize ${_beside}"
	"%1: always o1\\[t\\]:bv\\[1\\] = 1[\r\n]"
	NO_TRACE FAIL_REGEX "o1\\[0\\]|must be scoped|Error" REQUIRES bv)
add_repl_test(quantifier_under_temporal-beside_normal_form_after_a_verdict
	"realizable ${_beside}. normalize ${_beside}"
	"%2: always o1\\[t\\]:bv\\[1\\] = 1[\r\n]"
	NO_TRACE FAIL_REGEX "o1\\[0\\]|must be scoped|Error" REQUIRES bv)
# A value that a stream keeps from its next step on is read off that stream, also over a wide type:
# `ex x G (o1[t+1] = x)` is `G (o1[t+2] = o1[t+1])`. Written out over the values of x it takes too long.
foreach(_case IN ITEMS
	"alone|sat ex x:bv[8] always o1[t+1]:bv[8] = x|T"
	"beside_a_rule|sat (ex x:bv[8] always o1[t+1]:bv[8] = x) && (always o3[t]:bv[1] = 0)|T"
	"beside_a_rule_further_ahead|sat (ex x:bv[8] always o1[t+1]:bv[8] = x) && (always o3[t+2]:bv[1] = 0)|T"
	"kept|sat (ex x:bv[8] always o1[t+1]:bv[8] = x) && o1[1]:bv[8] = {3} && o1[2]:bv[8] = {4}|F"
	"first_step_free|sat (ex x:bv[8] always o1[t+1]:bv[8] = x) && o1[0]:bv[8] = {3} && o1[1]:bv[8] = {4}|T"
	"two_streams|sat (ex x:bv[8] always (o1[t+1]:bv[8] = x && o2[t]:bv[8] = x)) && o2[0]:bv[8] = {3} && o1[1]:bv[8] = {4}|F"
	"all_sometimes|sat (all x:bv[2] sometimes o1[t+1]:bv[2] != x) && o1[1]:bv[2] = {3} && o1[2]:bv[2] = {2}|T"
	"all_sometimes_constant|valid all x:bv[8] sometimes o1[t+1]:bv[8] != x|F"
	"sum|sat (ex x:bv[8] always o1[t+1]:bv[8] + o1[t]:bv[8] = x) && o1[0]:bv[8] = {1} && o1[1]:bv[8] = {2} && o1[2]:bv[8] = {1}|T"
	"sum_that_changes|sat (ex x:bv[8] always o1[t+1]:bv[8] + o1[t]:bv[8] = x) && o1[0]:bv[8] = {1} && o1[1]:bv[8] = {2} && o1[2]:bv[8] = {2}|F")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _question)
	list(GET _case 2 _is)
	add_repl_test(quantifier_under_temporal-kept_from_the_next_step_${_name}
		"${_question}" "%1: ${_is}[\r\n]" REQUIRES bv)
endforeach()

# Where no `always` carries a value from one step to the next, the verdict is one
# question without time: a value above which nothing comes is one above which one
# value lies. The writings of a sentence are the same question. Made as games they
# differed: of the first ten, five had no answer in ten seconds, and none of the
# products had one. The verdicts are asked without a program to check them by,
# which is still the game.
foreach(_case IN ITEMS
	"limit_1|sat ex n:bv[4] always (o1[t]:bv[4] <= n && o1[t]:bv[4] >= {3}:bv[4])|T"
	"limit_2|sat ex n:bv[4] ((always o1[t]:bv[4] <= n) && (always o1[t]:bv[4] >= {3}:bv[4]))|T"
	"limit_3|sat ex n:bv[4] always (o1[t]:bv[4] >= {3}:bv[4] && o1[t]:bv[4] <= n)|T"
	"limit_4|sat ex n:bv[4] always (n >= o1[t]:bv[4] && {3}:bv[4] <= o1[t]:bv[4])|T"
	"limit_5|sat ex n:bv[4] always (!(o1[t]:bv[4] > n) && !(o1[t]:bv[4] < {3}:bv[4]))|T"
	"limit_6|sat ex n:bv[4] always !(o1[t]:bv[4] > n OR o1[t]:bv[4] < {3}:bv[4])|T"
	"limit_7|sat ex n:bv[4] !(sometimes (o1[t]:bv[4] > n OR o1[t]:bv[4] < {3}:bv[4]))|T"
	"limit_8|sat !(all n:bv[4] sometimes (o1[t]:bv[4] > n OR o1[t]:bv[4] < {3}:bv[4]))|T"
	"limit_9|sat (always o1[t]:bv[4] >= {3}:bv[4]) && (ex n:bv[4] always o1[t]:bv[4] <= n)|T"
	"limit_10|sat ex n:bv[4] ((always o1[t]:bv[4] >= {3}:bv[4]) && !(sometimes o1[t]:bv[4] > n))|T"
	"limit_not_reached_1|sat ex n:bv[4] always (o1[t]:bv[4] < n && o1[t]:bv[4] >= {15}:bv[4])|F"
	"limit_not_reached_2|sat ex n:bv[4] ((always o1[t]:bv[4] < n) && (always o1[t]:bv[4] >= {15}:bv[4]))|F"
	"limit_not_reached_3|sat ex n:bv[4] always !(o1[t]:bv[4] >= n OR o1[t]:bv[4] < {15}:bv[4])|F"
	"limit_not_reached_4|sat !(all n:bv[4] sometimes (o1[t]:bv[4] >= n OR o1[t]:bv[4] < {15}:bv[4]))|F"
	"limit_not_reached_5|sat (always o1[t]:bv[4] >= {15}:bv[4]) && (ex n:bv[4] always o1[t]:bv[4] < n)|F"
	"product_1|sat F (o1[t]:bv[8] * o1[t+1]:bv[8] * o1[t+2]:bv[8] * o1[t+3]:bv[8] * o1[t+4]:bv[8] = {77}:bv[8])|T"
	"product_2|sat F ({77}:bv[8] = o1[t]:bv[8] * o1[t+1]:bv[8] * o1[t+2]:bv[8] * o1[t+3]:bv[8] * o1[t+4]:bv[8])|T"
	"product_3|sat F (o1[t+4]:bv[8] * o1[t+3]:bv[8] * o1[t+2]:bv[8] * o1[t+1]:bv[8] * o1[t]:bv[8] = {77}:bv[8])|T"
	"product_4|sat F ((o1[t]:bv[8] * o1[t+1]:bv[8]) * (o1[t+2]:bv[8] * o1[t+3]:bv[8] * o1[t+4]:bv[8]) = {77}:bv[8])|T"
	"product_5|sat F (o1[t+2]:bv[8] * o1[t+3]:bv[8] * o1[t+4]:bv[8] * o1[t]:bv[8] * o1[t+1]:bv[8] = {77}:bv[8])|T"
	"product_6|sat !(G o1[t]:bv[8] * o1[t+1]:bv[8] * o1[t+2]:bv[8] * o1[t+3]:bv[8] * o1[t+4]:bv[8] != {77}:bv[8])|T"
	"product_7|sat !(G !(o1[t]:bv[8] * o1[t+1]:bv[8] * o1[t+2]:bv[8] * o1[t+3]:bv[8] * o1[t+4]:bv[8] = {77}:bv[8]))|T"
	"product_8|sat F F (o1[t]:bv[8] * o1[t+1]:bv[8] * o1[t+2]:bv[8] * o1[t+3]:bv[8] * o1[t+4]:bv[8] = {77}:bv[8])|T"
	"product_9|sat F ([t > 3] && o1[t]:bv[8] * o1[t-1]:bv[8] * o1[t-2]:bv[8] * o1[t-3]:bv[8] * o1[t-4]:bv[8] = {77}:bv[8])|T"
	"product_10|sat F (o1[t]:bv[8] * o1[t+1]:bv[8] * o1[t+2]:bv[8] * o1[t+3]:bv[8] * o1[t+4]:bv[8] <= {77}:bv[8] && o1[t]:bv[8] * o1[t+1]:bv[8] * o1[t+2]:bv[8] * o1[t+3]:bv[8] * o1[t+4]:bv[8] >= {77}:bv[8])|T"
	"limit_wide_1|sat ex n:bv[8] always (o1[t]:bv[8] <= n && o1[t]:bv[8] >= {200}:bv[8])|T"
	"limit_wide_2|sat ex n:bv[8] ((always o1[t]:bv[8] <= n) && (always o1[t]:bv[8] >= {200}:bv[8]))|T"
	"limit_wide_3|sat ex n:bv[8] always (o1[t]:bv[8] >= {200}:bv[8] && o1[t]:bv[8] <= n)|T"
	"limit_wide_4|sat ex n:bv[8] always (n >= o1[t]:bv[8] && {200}:bv[8] <= o1[t]:bv[8])|T"
	"limit_not_reached_wide_1|sat ex n:bv[8] always (o1[t]:bv[8] < n && o1[t]:bv[8] >= {255}:bv[8])|F"
	"limit_not_reached_wide_2|sat ex n:bv[8] ((always o1[t]:bv[8] < n) && (always o1[t]:bv[8] >= {255}:bv[8]))|F"
	"product_of_ten_1|sat F (o1[t]:bv[8] * o1[t+1]:bv[8] * o1[t+2]:bv[8] * o1[t+3]:bv[8] * o1[t+4]:bv[8] * o1[t+5]:bv[8] * o1[t+6]:bv[8] * o1[t+7]:bv[8] * o1[t+8]:bv[8] * o1[t+9]:bv[8] = {77}:bv[8])|T"
	"product_of_ten_2|sat F ({77}:bv[8] = o1[t]:bv[8] * o1[t+1]:bv[8] * o1[t+2]:bv[8] * o1[t+3]:bv[8] * o1[t+4]:bv[8] * o1[t+5]:bv[8] * o1[t+6]:bv[8] * o1[t+7]:bv[8] * o1[t+8]:bv[8] * o1[t+9]:bv[8])|T"
	"product_of_ten_3|sat F (o1[t+9]:bv[8] * o1[t+8]:bv[8] * o1[t+7]:bv[8] * o1[t+6]:bv[8] * o1[t+5]:bv[8] * o1[t+4]:bv[8] * o1[t+3]:bv[8] * o1[t+2]:bv[8] * o1[t+1]:bv[8] * o1[t]:bv[8] = {77}:bv[8])|T"
	"product_of_ten_4|sat F ((o1[t]:bv[8] * o1[t+1]:bv[8] * o1[t+2]:bv[8] * o1[t+3]:bv[8] * o1[t+4]:bv[8]) * (o1[t+5]:bv[8] * o1[t+6]:bv[8] * o1[t+7]:bv[8] * o1[t+8]:bv[8] * o1[t+9]:bv[8]) = {77}:bv[8])|T"
	"product_wide_1|sat F (o1[t]:bv[16] * o1[t+1]:bv[16] * o1[t+2]:bv[16] * o1[t+3]:bv[16] * o1[t+4]:bv[16] = {77}:bv[16])|T"
	"product_wide_2|sat F ({77}:bv[16] = o1[t]:bv[16] * o1[t+1]:bv[16] * o1[t+2]:bv[16] * o1[t+3]:bv[16] * o1[t+4]:bv[16])|T"
	"even_product_1|sat (F (o1[t]:bv[8] * o1[t+1]:bv[8] * o1[t+2]:bv[8] * o1[t+3]:bv[8] * o1[t+4]:bv[8] = {3}:bv[8])) && (always (o1[t]:bv[8] & {1}:bv[8]) = 0)|F"
	"even_product_2|sat !((G o1[t]:bv[8] * o1[t+1]:bv[8] * o1[t+2]:bv[8] * o1[t+3]:bv[8] * o1[t+4]:bv[8] != {3}:bv[8]) OR (sometimes (o1[t]:bv[8] & {1}:bv[8]) != 0))|F"
	"one_of_two_products_1|sat (F (o1[t]:bv[8] * o1[t+1]:bv[8] * o1[t+2]:bv[8] * o1[t+3]:bv[8] * o1[t+4]:bv[8] = {3}:bv[8] OR o1[t]:bv[8] * o1[t+1]:bv[8] * o1[t+2]:bv[8] * o1[t+3]:bv[8] * o1[t+4]:bv[8] = {32}:bv[8])) && (always (o1[t]:bv[8] & {1}:bv[8]) = 0)|T"
	"one_of_two_products_2|sat ((F o1[t]:bv[8] * o1[t+1]:bv[8] * o1[t+2]:bv[8] * o1[t+3]:bv[8] * o1[t+4]:bv[8] = {3}:bv[8]) OR (F o1[t]:bv[8] * o1[t+1]:bv[8] * o1[t+2]:bv[8] * o1[t+3]:bv[8] * o1[t+4]:bv[8] = {32}:bv[8])) && (always (o1[t]:bv[8] & {1}:bv[8]) = 0)|T"
	"five_streams|sat F (o1[t]:bv[8] * o2[t+1]:bv[8] * o3[t+2]:bv[8] * o4[t+3]:bv[8] * o5[t+4]:bv[8] = {77}:bv[8])|T"
	"a_value_never_comes|sat (ex x:bv[4] always o1[t]:bv[4] != x)|T"
	"a_value_never_comes_changing|sat (ex x:bv[4] always o1[t]:bv[4] != x) && o1[1]:bv[4] != o1[2]:bv[4]|T"
	"every_value_comes|valid (ex x:bv[4] always o1[t]:bv[4] != x)|F"
	"two_streams|sat (ex x:bv[4] ((always o1[t]:bv[4] = x) && (sometimes o2[t]:bv[4] = x)))|T"
	"two_streams_changing|sat (ex x:bv[4] ((always o1[t]:bv[4] = x) && (sometimes o2[t]:bv[4] = x))) && o1[1]:bv[4] != o1[2]:bv[4]|F"
	"after_the_first_step|sat (ex x:bv[4] always ([t > 0] -> o1[t]:bv[4] = x))|T"
	"after_the_first_step_changing|sat (ex x:bv[4] always ([t > 0] -> o1[t]:bv[4] = x)) && o1[1]:bv[4] != o1[2]:bv[4]|F"
	"after_the_first_step_from_another|sat (ex x:bv[4] always ([t > 0] -> o1[t]:bv[4] = x)) && o1[0]:bv[4] != o1[2]:bv[4]|T"
	"one_more|sat (ex x:bv[8] always o1[t+1]:bv[8] = x + {1}:bv[8])|T"
	"distance|sat (ex x:bv[8] always o1[t]:bv[8] + x = o2[t]:bv[8])|T"
	"two_values|sat ex a:bv[8] ex b:bv[8] (a < b && (always (o1[t]:bv[8] >= a && o1[t]:bv[8] <= b)) && (F o1[t]:bv[8] = a) && (F o1[t]:bv[8] = b))|T"
	"two_values_crossed|sat ex a:bv[8] ex b:bv[8] (a < b && (always o1[t]:bv[8] >= b) && (F o1[t]:bv[8] = a))|F"
	"before_the_rule|sat (F o1[t]:bv[2] = {1}:bv[2]) && (G ([t > 3] -> o1[t]:bv[2] != {1}:bv[2]))|T"
	"never_before_the_rule|sat (F ([t > 3] && o1[t]:bv[2] = {1}:bv[2])) && (G ([t > 3] -> o1[t]:bv[2] != {1}:bv[2]))|F"
	"the_rule_limits_the_event|sat (always o1[t]:bv[2] >= {1}:bv[2]) && (sometimes o1[t]:bv[2] = 0)|F"
	"numbers_beside_each_other_1|sat (ex n:bv[2] always (o1[t]:bv[2] <= n && o1[t]:bv[2] >= n)) && (all m:bv[2] sometimes o1[t]:bv[2] = m)|F"
	"numbers_beside_each_other_2|sat (ex n:bv[2] always (o1[t]:bv[2] <= n && n >= {1}:bv[2])) && (all m:bv[2] sometimes o1[t]:bv[2] = m)|T"
	"numbers_beside_each_other_3|sat (ex n:bv[2] always o1[t]:bv[2] <= n) && (ex m:bv[2] always o1[t]:bv[2] >= m) && (all m:bv[2] sometimes o1[t]:bv[2] = m)|T"
	"an_event_beside_the_rules_1|sat (F o1[t]:bv[1] = 1) && (always o1[t]:bv[1] = 0)|F"
	"an_event_beside_the_rules_2|sat (always o1[t]:bv[1] = 0) && (F o1[t]:bv[1] = 1)|F"
	"an_event_beside_the_rules_3|sat (always o1[t]:bv[1] = 0) && !(always o1[t]:bv[1] != 1)|F"
	"an_event_beside_the_rules_4|sat !((G o1[t]:bv[1] != 1) OR (F o1[t]:bv[1] != 0))|F"
	"an_event_beside_the_rules_5|valid (G o1[t]:bv[1] != 1) OR (F o1[t]:bv[1] != 0)|T"
	"an_event_beside_the_rules_6|sat (F o1[t] = 1) && (always o1[t] = 0)|F"
	"an_event_beside_the_rules_7|sat (F o1[t]:bv[1] = 1) && (always o1[t]:bv[1] <= o2[t]:bv[1]) && (always o2[t]:bv[1] = 0)|F"
	"an_event_beside_the_rules_8|sat (F (o1[t]:bv[1] = 1 && o1[t+1]:bv[1] = 1)) && (always o1[t]:bv[1] = 0)|F"
	"an_event_beside_the_rules_9|sat ex n:bv[2] ((F o1[t]:bv[2] > n) && (always o1[t]:bv[2] <= n))|F"
	"an_event_beside_the_rules_10|sat (all x:bv[2] F o1[t]:bv[2] = x) && (always o1[t]:bv[2] != {3}:bv[2])|F"
	"an_event_beside_the_rules_11|realizable (F o1[t]:bv[1] = 1) && (always o1[t]:bv[1] = 0) && (always o2[t]:bv[1] = i2[t]:bv[1])|F"
	"an_event_beside_the_rules_wide_1|sat (F o1[t]:bv[32] = {1}:bv[32]) && (always (o1[t]:bv[32] & {1}:bv[32]) = 0)|F"
	"an_event_beside_the_rules_wide_2|sat (F o1[t]:bv[32] + o1[t+1]:bv[32] = {5}:bv[32]) && (always (o1[t]:bv[32] & {1}:bv[32]) = 0)|F"
	"an_event_beside_the_rules_allowed_1|sat (F o1[t]:bv[1] = 1) && (always (o1[t]:bv[1] = 1 OR o2[t]:bv[1] = 1))|T"
	"an_event_beside_the_rules_allowed_2|sat (F o1[t]:bv[2] = {3}:bv[2]) && (always o1[t]:bv[2] >= {2}:bv[2])|T"
	"an_event_beside_the_rules_allowed_3|sat (F (o1[t]:bv[2] = {3}:bv[2] && o1[t+1]:bv[2] = {2}:bv[2])) && (always o1[t]:bv[2] >= {2}:bv[2])|T"
	"an_event_beside_the_rules_allowed_wide|sat (F o1[t]:bv[32] + o1[t+1]:bv[32] = {6}:bv[32]) && (always (o1[t]:bv[32] & {1}:bv[32]) = 0)|T"
	"an_event_beside_the_rules_12|sat (sometimes ([t > 1] && o1[t]:sbf = 0)) && (always ([t <= 1] OR o1[t]:sbf = 1))|F"
	"an_event_beside_the_rules_13|sat (sometimes ([t > 1] && o1[t]:bv[2] = 0)) && (always ([t > 1] -> o1[t]:bv[2] = {1}:bv[2]))|F"
	"an_event_beside_the_rules_allowed_4|sat (sometimes ([t <= 1] && o1[t]:sbf = 0)) && (always ([t <= 1] OR o1[t]:sbf = 1))|T"
	"one_rule_in_two_writings_1|sat { G ((o2[t]:sbf = 0 OR [t >= 1]) && (o1[t-1]:sbf = 1 OR [t < 1])) }:tau = { (G ([t < 1] OR o1[t-1]:sbf = 1)) && o2[0]:sbf = 0 }:tau|T"
	"one_rule_in_two_writings_2|sat { G ((o2[t]:sbf = 0 OR [t >= 1]) && ([t < 1] OR o1[t-1]:sbf = 1)) }:tau = { (G ([t < 1] OR o1[t-1]:sbf = 1)) && o2[0]:sbf = 0 }:tau|T"
	"one_rule_in_two_writings_3|sat (G ((o2[t]:sbf = 0 OR [t >= 1]) && (o1[t-1]:sbf = 1 OR [t < 1]))) && !((G ([t < 1] OR o1[t-1]:sbf = 1)) && o2[0]:sbf = 0)|F"
	"one_rule_in_two_writings_4|sat (G (o1[t-1]:sbf = 1 OR [t < 1])) && !(G ([t < 1] OR o1[t-1]:sbf = 1))|F"
	"one_rule_in_two_writings_5|sat (G (o1[t-1]:sbf = 1 OR [t < 1])) && (F ([t >= 1] && o1[t-1]:sbf != 1))|F"
	"one_rule_in_two_writings_6|sat (G (o1[t]:sbf = 1)) && (F ([t >= 1] && o1[t-1]:sbf != 1))|F"
	"one_rule_in_two_writings_7|valid (G (o1[t-1]:sbf = 1 OR [t < 1])) -> (G ([t < 1] OR o1[t-1]:sbf = 1))|T"
	"one_rule_in_two_writings_8|sat (!(G ((o2[t]:sbf = 0 OR [t >= 1]) && (o1[t-1]:sbf = 1 OR [t < 1])))) && (G ([t < 1] OR o1[t-1]:sbf = 1)) && o2[0]:sbf = 0|F"
	"a_fixed_step_inside|sat (G (o1[t]:bv[4] >= {3}:bv[4] && o1[5]:bv[4] = {2}:bv[4]))|F"
	"a_fixed_step_beside|sat (G o1[t]:bv[4] >= {3}:bv[4]) && o1[5]:bv[4] = {2}:bv[4]|F"
	"a_shared_constant|sat (always o1[t]:bv[2] = <:c>:bv[2]) && (sometimes o2[t]:bv[2] != <:c>:bv[2]) && (always o2[t]:bv[2] = o1[t]:bv[2])|F"
	"one_part_is_enough|sat (always o1[t]:bv[2] = 0) && (sometimes o1[t]:bv[2] = {1}:bv[2])|F")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _question)
	list(GET _case 2 _is)
	string(REPLACE " OR " " || " _question "${_question}")
	value_test(without_time_${_name} "${_question}" ${_is}
		FLAGS --ltl-self-check-steps 0 REQUIRES bv)
endforeach()
# also beside a part that nobody decides: two factors below 2^64 of the prime 2^127 - 1
add_repl_test(quantifier_under_temporal-one_part_is_enough_beside_an_undecided_one
	"sat (o1[0]:bv[128] * o1[2]:bv[128] = {170141183460469231731687303715884105727}:bv[128] && (o1[0]:bv[128] >> {64}:bv[128]) = 0 && (o1[2]:bv[128] >> {64}:bv[128]) = 0) && (always o1[t]:bv[128] > {1}:bv[128]) && (sometimes o1[t]:bv[128] = {1}:bv[128])"
	": F" FLAGS --bv-solve-timeout 1 --ltl-self-check-steps 0
	TIMEOUT 120 REQUIRES bv)

# A number that one value stands for, the highest one here, is no number the game
# remembers, also with an input and for a program.
foreach(_case IN ITEMS
	"1|realizable ex n:bv[4] always (o1[t]:bv[4] <= n && o1[t]:bv[4] >= i1[t]:bv[4])|T"
	"2|realizable ex n:bv[4] ((always o1[t]:bv[4] >= i1[t]:bv[4]) && (always o1[t]:bv[4] <= n))|T"
	"3|realizable ex n:bv[4] always !(o1[t]:bv[4] > n OR i1[t]:bv[4] > o1[t]:bv[4])|T"
	"4|realizable !(all n:bv[4] sometimes (o1[t]:bv[4] > n OR o1[t]:bv[4] < i1[t]:bv[4]))|T"
	"5|realizable ex n:bv[4] always (n >= o1[t]:bv[4] && i1[t]:bv[4] <= o1[t]:bv[4])|T"
	"6|realizable ex n:bv[8] always (o1[t]:bv[8] <= n && o1[t]:bv[8] >= i1[t]:bv[8])|T"
	"7|realizable ex n:bv[4] always (o1[t]:bv[4] < n && o1[t]:bv[4] >= i1[t]:bv[4])|F"
	"8|realizable ex n:bv[8] always (o1[t]:bv[8] < n && o1[t]:bv[8] >= i1[t]:bv[8])|F"
	"9|realizable ex n:bv[4] (n <= {7}:bv[4] && always (o1[t]:bv[4] <= n && o1[t]:bv[4] >= i1[t]:bv[4]))|F"
	"10|realizable ex n:bv[4] (n <= {7}:bv[4] && always (o1[t]:bv[4] <= n && o1[t]:bv[4] >= (i1[t]:bv[4] & {7}:bv[4])))|T"
	"11|realizable ex n:bv[4] always (o1[t]:bv[4] >= n && o1[t]:bv[4] <= i1[t]:bv[4])|T"
	"12|realizable all n:bv[4] sometimes (o1[t]:bv[4] >= n && o1[t]:bv[4] >= i1[t]:bv[4])|T"
	"13|realizable ex n:bv[2] always (o1[t]:bv[2] <= n && n <= <:c>:bv[2] && o1[t]:bv[2] >= i1[t]:bv[2])|T"
	"14|realizable (ex n:bv[2] always (o1[t]:bv[2] <= n && n <= <:c>:bv[2] && o1[t]:bv[2] >= i1[t]:bv[2])) && <:c>:bv[2] != {3}:bv[2]|F"
	"15|realizable G(ex x:sbf (G(o1[t]:sbf & x = 0)))|T")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _question)
	list(GET _case 2 _is)
	string(REPLACE " OR " " || " _question "${_question}")
	value_test(one_stands_for_all_${_name} "${_question}" ${_is}
		FLAGS --ltl-self-check-steps 0 REQUIRES bv)
endforeach()
add_repl_test(quantifier_under_temporal-one_stands_for_all_runs
	"run 3 steps ex n:bv[4] always (o1[t]:bv[4] <= n && o1[t]:bv[4] >= {14}:bv[4])"
	"o1\\[2\\] := 1[45]" FAIL_REGEX "could not be decided|UNKNOWN|Error"
	TIMEOUT 60 REQUIRES bv)
# a program chooses what two parts share once as well: a constant, and what a past
# operator remembers
add_repl_test(quantifier_under_temporal-one_stands_for_all_runs_beside_a_shared_constant
	"run 3 steps (ex n:bv[2] always (o1[t]:bv[2] <= n && n <= <:c>:bv[2] && o1[t]:bv[2] >= {3}:bv[2])) && (always o2[t]:bv[2] = <:c>:bv[2])"
	"o2\\[2\\] := 3" FAIL_REGEX "could not be decided|UNKNOWN|Error"
	TIMEOUT 60 REQUIRES bv)
add_repl_test(quantifier_under_temporal-one_stands_for_all_runs_beside_a_past_operator
	"run 3 steps ex n:bv[2] always (o1[t]:bv[2] <= n && ((o1[t]:bv[2] >= {2}:bv[2]) S (o1[t]:bv[2] = {3}:bv[2])))"
	"o1\\[0\\] := 3" FAIL_REGEX "could not be decided|UNKNOWN|Error"
	TIMEOUT 60 REQUIRES bv)
