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

# finite_read_test(<name> <cmd> <verdict> [infinite|held]): the verdict of
# the one command, over finite traces unless the last argument is
# "infinite"; "held" reads every fixed step through its held copy, a
# bitvector inside since or trigger too (ltl-fixed-step-split-max-bits 0).
function(finite_read_test name cmd verdict)
	set(_env ENV TAU_LTL_SEMANTICS=finite)
	if(ARGN STREQUAL "infinite")
		set(_env ENV TAU_LTL_SEMANTICS=infinite)
	elseif(ARGN STREQUAL "held")
		set(_env ENV TAU_LTL_SEMANTICS=finite
			TAU_LTL_FIXED_STEP_SPLIT_MAX_BITS=0)
	endif()
	# by the direct fixpoint route and by the LTL pipeline
	add_repl_test(ltl_finite_fixed_read-${name} "${cmd}"
		"%1: ${verdict}[\r\n]" NO_TRACE ${_env}
		FAIL_REGEX "${_finite_read_fail}" REQUIRES bv)
	add_repl_test(ltl_finite_fixed_read-${name}-ltlsynt "${cmd}"
		"%1: ${verdict}[\r\n]" NO_TRACE ${_env} TAU_LTL_FIXPOINT_ROUTE=off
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
# later fixed step of a type that is not split into its values reads its
# held copy, and before the fixed step the value ahead. It was refused, and
# the bitvector named the option of the split.
finite_read_test(since_with_later_fixed_step
	"realizable G((o1[t]:sbf = i1[1]:sbf) S (o2[t]:sbf = 1))" T)
add_repl_test(ltl_finite_fixed_read-since_with_wide_fixed_step
	"realizable G((o1[t]:bv[2] = i1[1]:bv[2]) S (o2[t]:bv[1] = 1))"
	"%1: T[\r\n]"
	NO_TRACE ENV TAU_LTL_SEMANTICS=finite TAU_LTL_FIXED_STEP_SPLIT_MAX_BITS=1
	FAIL_REGEX "${_finite_read_fail}" REQUIRES ltlsynt bv)
finite_read_test(since_with_too_wide_fixed_step
	"realizable G((o1[t]:bv[17] = i1[1]:bv[17]) S (o2[t]:bv[1] = 1))" T)

# The value ahead past the end of the trace makes the comparison false, as
# outside since or trigger. At step 1 the since below needs its left
# operand, o1[1] = o2[2], which reads step 2: false on a trace that ends at
# step 1, true where step 2 exists. Each case is decided through the held
# copy and through the split into values, which agree; the sbf ones have
# only the held copy. The tester of the since reads the step ahead, so it
# reads where the trace ends itself.
set(_s1 "G([t=1] -> (o3[t]:bv[1] = 0 && ((o1[t]:bv[1] = o2[2]:bv[1]) S (o3[t]:bv[1] = 1))))")
foreach(_route split held)
	set(_how "")
	if(_route STREQUAL "held")
		set(_how held)
	endif()
	finite_read_test(since_reads_past_end_${_route}
		"sat G([t<=1]) && F([t=1]) && ${_s1}" F ${_how})
	finite_read_test(since_reads_inside_trace_${_route}
		"sat G([t<=2]) && F([t=2]) && ${_s1}" T ${_how})
endforeach()
set(_s1sbf "G([t=1] -> (o3[t]:sbf = 0 && ((o1[t]:sbf = o2[2]:sbf) S (o3[t]:sbf = 1))))")
finite_read_test(since_reads_past_end_sbf
	"sat G([t<=1]) && F([t=1]) && ${_s1sbf}" F)
finite_read_test(since_reads_inside_trace_sbf
	"sat G([t<=2]) && F([t=2]) && ${_s1sbf}" T)

# The same read through the tester of the since: at step 2 the left
# operand holds by its time constraint, so the since holds when it held at
# step 1, where its left operand reads o2[3]. That value is the tester's,
# which is not relativised to the trace: the trace that ends at step 2 has
# no step 3, so the since fails there.
set(_s2 "G([t=1] -> o3[t]:bv[1] = 0) && G([t=2] -> (o3[t]:bv[1] = 0 && ((o1[t]:bv[1] = o2[3]:bv[1] || [t = 2]) S (o3[t]:bv[1] = 1))))")
foreach(_route split held)
	set(_how "")
	if(_route STREQUAL "held")
		set(_how held)
	endif()
	finite_read_test(since_tester_reads_past_end_${_route}
		"sat G([t<=2]) && F([t=2]) && ${_s2}" F ${_how})
	finite_read_test(since_tester_reads_inside_trace_${_route}
		"sat G([t<=3]) && F([t=3]) && ${_s2}" T ${_how})
	finite_read_test(since_tester_reads_unequal_${_route}
		"sat G([t<=3]) && F([t=3]) && ${_s2} && G(o1[t]:bv[1] = 0 && o2[t]:bv[1] = 1)" F ${_how})
endforeach()
string(REPLACE "bv[1]" "sbf" _s2sbf "${_s2}")
finite_read_test(since_tester_reads_past_end_sbf
	"sat G([t<=2]) && F([t=2]) && ${_s2sbf}" F)
finite_read_test(since_tester_reads_inside_trace_sbf
	"sat G([t<=3]) && F([t=3]) && ${_s2sbf}" T)

# The same under trigger, which at step 1 needs its left operand where its
# right one fails at step 0; negated, a value past the end makes the
# trigger false and its negation true.
set(_t0 "G([t=0] -> o3[t]:bv[1] = 0)")
set(_t1 "(o1[t]:bv[1] = o2[2]:bv[1]) T (o3[t]:bv[1] = 1)")
foreach(_route split held)
	set(_how "")
	if(_route STREQUAL "held")
		set(_how held)
	endif()
	finite_read_test(trigger_reads_past_end_${_route}
		"sat G([t<=1]) && F([t=1]) && ${_t0} && G([t=1] -> (o3[t]:bv[1] = 1 && (${_t1})))" F ${_how})
	finite_read_test(trigger_reads_inside_trace_${_route}
		"sat G([t<=2]) && F([t=2]) && ${_t0} && G([t=1] -> (o3[t]:bv[1] = 1 && (${_t1})))" T ${_how})
	finite_read_test(negated_trigger_reads_past_end_${_route}
		"sat G([t<=1]) && F([t=1]) && ${_t0} && G([t=1] -> (o3[t]:bv[1] = 1 && !(${_t1})))" T ${_how})
	finite_read_test(negated_trigger_reads_inside_trace_${_route}
		"sat G([t<=2]) && F([t=2]) && ${_t0} && G(o1[t]:bv[1] = 0 && o2[t]:bv[1] = 0) && G([t=1] -> (o3[t]:bv[1] = 1 && !(${_t1})))" F ${_how})
endforeach()

# An input ahead: at step 1 the system would have to know i1[2], which the
# environment gives at step 2, so the first is unrealizable; the tester
# that reads it ahead is hidden from the system, so the loss is a proof.
# The second needs the input at its own step, through the held copy.
foreach(_route split held)
	set(_how "")
	if(_route STREQUAL "held")
		set(_how held)
	endif()
	finite_read_test(since_predicts_input_${_route}
		"realizable G([t<=2]) && F([t=2]) && G([t=1] -> (o3[t]:bv[1] = 0 && ((o1[t]:bv[1] = i1[2]:bv[1]) S (o3[t]:bv[1] = 1))))" F ${_how})
	finite_read_test(since_copies_input_${_route}
		"realizable G([t<=2]) && F([t=2]) && G([t=2] -> (o3[t]:bv[1] = 0 && ((o1[t]:bv[1] = i1[2]:bv[1]) S (o3[t]:bv[1] = 1))))" T ${_how})
	finite_read_test(since_negated_input_ahead_${_route}
		"realizable G([t<=2]) && F([t=2]) && G([t=1] -> (o3[t]:bv[1] = 0 && !((o1[t]:bv[1] = i1[2]:bv[1]) S (o3[t]:bv[1] = 1))))" T ${_how})
endforeach()
finite_read_test(since_predicts_input_sbf
	"realizable G([t<=2]) && F([t=2]) && G([t=1] -> (o3[t]:sbf = 0 && ((o1[t]:sbf = i1[2]:sbf) S (o3[t]:sbf = 1))))" F)
finite_read_test(since_with_later_fixed_step_infinite
	"realizable G((o1[t]:sbf = i1[1]:sbf) S (o2[t]:sbf = 1))" T infinite)

# A fixed read that can lie past the end, under no temporal operator, is
# guarded by a read of a hidden stream at the same step. When the scope
# check refuses the formula, it names the comparison as written and never
# the hidden stream, which the user cannot write. Either answer, the
# refusal naming the comparison or the verdict, is right here. A debug
# build prints the parse tree of the command, where the guard stands as
# `var_name { "o__ltl_alive" }`: the name followed by a quote is that dump,
# never a message.
set(_alive_name_fail
	"o__ltl_alive[^\"]|ssertion|terminate called|Segmentation|Aborted|UNKNOWN")
add_repl_test(ltl_finite_fixed_read-scope_refusal_names_fixed_read
	"sat (F o1[t]:bv[1] = 1) || o2[3]:bv[1] = 1"
	"value=o2\\[3\\]:bv\\[1\\] = 1\\)|%1: T"
	NO_TRACE ENV TAU_LTL_SEMANTICS=finite
	FAIL_REGEX "${_alive_name_fail}|%1: F" REQUIRES ltlsynt bv)
# A trace of fewer than four steps has no step 3, where the starred read is
# true, so o1 = 0 at every step goes with it.
add_repl_test(ltl_finite_fixed_read-starred_read_past_the_end
	"valid !((G o1[t]:bv[1] = 0) && (o1[3*]:bv[1] = 1))"
	"%1: F[\r\n]"
	NO_TRACE ENV TAU_LTL_SEMANTICS=finite
	FAIL_REGEX "${_alive_name_fail}|value=|%1: T" REQUIRES ltlsynt bv)
# control: a read at step 0 is in every trace and takes no guard; the
# refusal names it as before
add_repl_test(ltl_finite_fixed_read-scope_refusal_names_unguarded_read
	"sat (F o1[t]:bv[1] = 1) || o2[0]:bv[1] = 1"
	"value=o2\\[0\\]:bv\\[1\\] = 1\\)|%1: T"
	NO_TRACE ENV TAU_LTL_SEMANTICS=finite
	FAIL_REGEX "${_alive_name_fail}|%1: F" REQUIRES ltlsynt bv)
