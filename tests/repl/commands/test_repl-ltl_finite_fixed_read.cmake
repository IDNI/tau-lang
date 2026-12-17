#
# ltl-semantics finite: a comparison of step t with a fixed step k, read at
# a step j before k, is read through the value of the stream k-j steps
# later (hold_fixed_steps_beside_relative). That forward read delayed its
# whole clause by k-j steps, so on a finite trace the clause needed steps
# the trace or a sibling conjunct did not allow:
# `sat F([t=1] && o1[t] = o2[1]) && G([t<=1])` answered F, although two
# equal steps witness it, and with a frozen constant the delayed
# invariants could wait past step 3 and answer T. Over finite traces only
# the comparison waits now, for its last operand; its clause is asked at
# its own steps.
#

include(add_repl_test)
include(tau_repl_pack)

# Crashes, assertions and UNKNOWN fail a case besides the default words.
set(_finite_read_fail
	"${TAU_REPL_DEFAULT_FAIL_REGEX}|ssertion|terminate called|Segmentation|Aborted|UNKNOWN")

# finite_read_test(<name> <cmd> <verdict> [infinite]): the verdict of the
# one command, over finite traces unless the last argument is "infinite".
function(finite_read_test name cmd verdict)
	set(_env ENV TAU_LTL_SEMANTICS=finite)
	if(ARGN STREQUAL "infinite")
		set(_env ENV TAU_LTL_SEMANTICS=infinite)
	endif()
	add_repl_test(ltl_finite_fixed_read-${name} "${cmd}"
		"%1: ${verdict}[\r\n]" NO_TRACE ${_env}
		FAIL_REGEX "${_finite_read_fail}" REQUIRES ltlsynt bv)
endfunction()

# Wrong before the fix.
finite_read_test(at_last_step
	"sat F([t=1] && o1[t]:bv[1] = o2[1]:bv[1]) && G([t<=1])" T)
finite_read_test(at_last_step_two
	"sat F([t=2] && o1[t]:bv[1] = o2[2]:bv[1]) && G([t<=2])" T)
finite_read_test(at_last_step_bv4
	"sat F([t=1] && o1[t]:bv[4] = o2[1]:bv[4]) && G([t<=1])" T)
finite_read_test(at_last_step_sbf
	"sat F([t=1] && o1[t]:sbf = o2[1]:sbf) && G([t<=1])" T)
finite_read_test(input_copied_at_its_step
	"realizable F([t=1] && o1[t]:bv[1] = i1[1]:bv[1]) && G([t<=1])" T)
finite_read_test(sibling_witness_at_zero
	"sat G([t<=1]) && F([t=1] && o1[t]:bv[1] = o2[1]:bv[1]) && F([t=0] && o3[t]:bv[1] = 1)" T)
finite_read_test(other_disjunct_witness_at_zero
	"sat G([t=0]) && F([t=0] && (o1[t]:bv[1] = o2[1]:bv[1] || o3[t]:bv[1] = 0))" T)
finite_read_test(contradicts_frozen_constant
	"sat G(o1[t]:sbf = <:x>:sbf) && G(o1[3]:sbf != <:x>:sbf) && F([t = 3])" F)

# Controls, right before the fix too.
finite_read_test(unequal_at_last_step
	"sat F([t=1] && o1[t]:bv[1] = o2[1]:bv[1]) && G([t<=1] && o1[t]:bv[1] != o2[t]:bv[1])" F)
finite_read_test(agrees_with_frozen_constant
	"sat G(o1[t]:sbf = <:x>:sbf) && G(o1[3]:sbf = <:x>:sbf) && F([t = 3])" T)
# the trace ends at step 0, before the value read exists
finite_read_test(missing_witness
	"sat G([t=0]) && F([t=0] && o1[t]:bv[1] = o2[1]:bv[1])" F)
# a witness at step 0 would have to predict the input of step 1
finite_read_test(input_predicted
	"realizable F([t=0] && o1[t]:bv[1] = i1[1]:bv[1]) && G([t<=1])" F)
finite_read_test(input_predicted_always
	"realizable G(o1[t]:bv[1] = i1[1]:bv[1]) && F([t=1])" F)
finite_read_test(before_capture_unequal
	"sat F([t=0] && o1[t]:bv[1] = o2[1]:bv[1]) && F([t=1]) && o1[0]:bv[1] = 0 && o2[1]:bv[1] = 1" F)

# A comparison under a since or trigger is split into the values of its
# fixed step; the same comparison outside it reads its held copy. On the
# one-step trace the value of step 1 does not exist, and both read it alike,
# whatever the left operand of the since: the split was applied to every
# occurrence and gave F with the comparison on the left, T without. A value
# past the end of the trace makes the comparison false (README "Finite
# traces (LTLf)"), so both are F; their starred twins, true there, are in
# test_repl-ltl_finite_strong_reads. The cases of this section read bv[1]:
# over bv[2] their data games took 5 to 26 s in an optimized build, too
# long for a slow runner. The split
# of every occurrence gave F here only over bv[2]; a strong read gives F
# too, so the pair shows the reading, not that split.
set(_c "o1[t]:bv[1] = o2[1]:bv[1]")
finite_read_test(past_operand_beside_occurrence
	"sat G([t=0]) && G(${_c}) && G((${_c}) S (o4[t]:bv[1] = 1))" F)
finite_read_test(past_operand_other_occurrence
	"sat G([t=0]) && G(${_c}) && G((o3[t]:bv[1] = 0) S (o4[t]:bv[1] = 1))" F)

# The same comparison beside a since that reads it, in one disjunction or
# conjunction (from review; the same under either reading of a value past
# the end of the trace). Without the walk that finds the occurrence outside
# the since, each answers UNKNOWN over bv[1] as over bv[2].
set(_s "(o3[t]:bv[1] = 1) S (${_c})")
finite_read_test(past_operand_and_occurrence_in_disjunction
	"sat G([t<=1]) && F([t=1]) && G((${_c}) || (${_s}))" T)
finite_read_test(past_operand_and_occurrence_in_disjunction_refuted
	"sat G([t<=1]) && F([t=1]) && G((${_c}) || (${_s})) && G(o1[t]:bv[1] != o2[t]:bv[1]) && G(o3[t]:bv[1] = 0)" F)
finite_read_test(past_operand_and_negated_occurrence
	"sat G([t<=1]) && F([t=1]) && G(!(${_c}) && !(${_s}))" T)
finite_read_test(past_operand_and_occurrence_contradict
	"sat G([t<=1]) && F([t=1]) && G((${_c}) && !(${_s}))" F)

# Controls over infinite traces, unchanged.
finite_read_test(at_last_step_infinite
	"sat F([t=1] && o1[t]:bv[1] = o2[1]:bv[1]) && G([t<=1])" F infinite)
finite_read_test(at_step_one_infinite
	"sat F([t=1] && o1[t]:bv[1] = o2[1]:bv[1])" T infinite)
finite_read_test(contradicts_frozen_constant_infinite
	"sat G(o1[t]:sbf = <:x>:sbf) && G(o1[3]:sbf != <:x>:sbf) && F([t = 3])" F infinite)
finite_read_test(input_predicted_infinite
	"realizable F([t=0] && o1[t]:bv[1] = i1[1]:bv[1])" F infinite)

# Inside since or trigger over finite traces, a comparison of step t with a
# later fixed step of a type that is not split into its values is refused,
# and the message names the comparison as written; for a bitvector too wide
# to split it names the option of the split. Over infinite traces the
# clause is delayed and decided.
add_repl_test(ltl_finite_fixed_read-since_with_later_fixed_step_refused
	"realizable G((o1[t]:sbf = i1[1]:sbf) S (o2[t]:sbf = 1))"
	"a comparison of step t with a later fixed step inside since or trigger is not supported over finite traces \\(value=o1\\[t\\]:sbf = i1\\[1\\]:sbf\\)"
	NO_TRACE ENV TAU_LTL_SEMANTICS=finite
	FAIL_REGEX "ltl-fixed-step-split-max-bits|forward reference|%[0-9]+: [TF]" REQUIRES ltlsynt)
add_repl_test(ltl_finite_fixed_read-since_with_wide_fixed_step_names_the_split
	"realizable G((o1[t]:bv[2] = i1[1]:bv[2]) S (o2[t]:bv[1] = 1))"
	"not supported over finite traces; a bitvector of at most ltl-fixed-step-split-max-bits bits is split into its values"
	NO_TRACE ENV TAU_LTL_SEMANTICS=finite TAU_LTL_FIXED_STEP_SPLIT_MAX_BITS=1
	FAIL_REGEX "forward reference|%[0-9]+: [TF]" REQUIRES ltlsynt bv)
# It names the width of the bitvector beside the value of the option, and
# for one wider than the option can be set it says so instead.
add_repl_test(ltl_finite_fixed_read-since_with_wide_fixed_step_names_its_width
	"realizable G((o1[t]:bv[2] = i1[1]:bv[2]) S (o2[t]:bv[1] = 1))"
	"split into its values, and this one has 2 bits while the option is 1"
	NO_TRACE ENV TAU_LTL_SEMANTICS=finite TAU_LTL_FIXED_STEP_SPLIT_MAX_BITS=1
	FAIL_REGEX "forward reference|%[0-9]+: [TF]" REQUIRES ltlsynt bv)
add_repl_test(ltl_finite_fixed_read-since_with_too_wide_fixed_step_names_the_cap
	"realizable G((o1[t]:bv[17] = i1[1]:bv[17]) S (o2[t]:bv[1] = 1))"
	"and this one has 17 bits, more than the option allows \\(16\\)"
	NO_TRACE ENV TAU_LTL_SEMANTICS=finite
	FAIL_REGEX "while the option is|forward reference|%[0-9]+: [TF]" REQUIRES ltlsynt bv)
finite_read_test(since_with_later_fixed_step_infinite
	"realizable G((o1[t]:sbf = i1[1]:sbf) S (o2[t]:sbf = 1))" T infinite)
