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
	"UNKNOWN|%[0-9]+: F[\r\n]"
	NO_TRACE FAIL_REGEX "%[0-9]+: T[\r\n]" "Error" TIMEOUT 120 REQUIRES ltlsynt)
# o2 settles on the value o1 has at each step: o1 is constant again.
add_repl_test(quantifier_under_temporal-bv_settling_stream_sat_not_true
	"sat G(ex x:bv[8] (o1[t]:bv[8] = x && F(G(o2[t]:bv[8] = x)))) && F(o1[t]:bv[8] = {0}:bv[8]) && F(o1[t]:bv[8] = {1}:bv[8])"
	"UNKNOWN|%[0-9]+: F[\r\n]"
	NO_TRACE FAIL_REGEX "%[0-9]+: T[\r\n]" "Error" TIMEOUT 120 REQUIRES ltlsynt)
# o1 = 0, 1, 0, ... and o2 = 1 - o1: o2 takes o1's value of each step at the
# next one, and never equals o1 at the same step.
add_repl_test(quantifier_under_temporal-bv_later_value_sat_not_false
	"sat G(ex x:bv[8] (o1[t]:bv[8] = x && F(o2[t]:bv[8] = x))) && G(o2[t]:bv[8] != o1[t]:bv[8])"
	"UNKNOWN|%[0-9]+: T[\r\n]"
	NO_TRACE FAIL_REGEX "%[0-9]+: F[\r\n]" "Error" TIMEOUT 120 REQUIRES ltlsynt)
# o1 keeps its value from each step on, so it is constant.
add_repl_test(quantifier_under_temporal-sbf_constant_stream_sat_not_true
	"sat G(ex x:sbf (o1[t]:sbf = x && G(o1[t]:sbf = x))) && F(o1[t]:sbf = 0) && F(o1[t]:sbf != 0)"
	"UNKNOWN|%[0-9]+: F[\r\n]"
	NO_TRACE FAIL_REGEX "%[0-9]+: T[\r\n]" "Error" TIMEOUT 120 REQUIRES ltlsynt)
# With o3 never 0, x is o1[t] and o2 keeps it from each step on: o1 is
# constant.
add_repl_test(quantifier_under_temporal-unique_zero_sat_not_true
	"sat G(ex x:sbf ((x ^ o1[t]:sbf = 0 || o3[t]:sbf = 0) && G(o2[t]:sbf = x))) && G(o3[t]:sbf != 0) && F(o1[t]:sbf = 0) && F(o1[t]:sbf != 0)"
	"UNKNOWN|%[0-9]+: F[\r\n]"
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
