#
# ltl-semantics finite: the decisions over the finite traces of LTLf, whose
# end the system chooses, against the same specifications over infinite
# traces.
#

include(add_repl_test)
include(tau_repl_pack)

# finite_verdict(<name> <cmd> <regex>): the verdict over finite traces, by the
# direct fixpoint route and by the LTL pipeline.
function(finite_verdict name cmd regex)
	add_repl_test(ltl_finite-${name}-finite "${cmd}" "${regex}"
		${ARGN} ENV TAU_LTL_SEMANTICS=finite REQUIRES bv)
	add_repl_test(ltl_finite-${name}-finite-ltlsynt "${cmd}" "${regex}"
		${ARGN} ENV TAU_LTL_SEMANTICS=finite TAU_LTL_FIXPOINT_ROUTE=off
		REQUIRES ltlsynt bv)
endfunction()

# ltl_semantics_pair(<name> <cmd> <infinite> <finite>): the verdict of cmd
# under each semantics, with its line end, since a warning may say `: Tau`.
function(ltl_semantics_pair name cmd infinite finite)
	add_repl_test(ltl_finite-${name}-infinite "${cmd}"
		": ${infinite}(\r|\n|$)" REQUIRES ltlsynt bv)
	finite_verdict(${name} "${cmd}" ": ${finite}(\r|\n|$)")
endfunction()

set(_o "o1[t]:bv[1]")
set(_i "i1[t]:bv[1]")

# both values recur only on an infinite trace: on a finite one both would
# hold at the last step
ltl_semantics_pair(sat_both_values_recur
	"sat (G(F(${_o} = 0))) && (G(F(${_o} = 1)))" T F)
ltl_semantics_pair(unsat_both_values_recur
	"unsat (G(F(${_o} = 0))) && (G(F(${_o} = 1)))" F T)
# at the last step of a finite trace G F and F G both read that step
ltl_semantics_pair(valid_recurrence_gives_persistence
	"valid (G(F(${_o} = 1))) -> (F(G(${_o} = 1)))" F T)
# a read past the end of the trace is false: the last step reads i1 at a
# step that does not exist, so ending the trace does not avoid predicting
# it (a starred read, true there, does: test_repl-ltl_finite_strong_reads)
ltl_semantics_pair(realizable_prediction
	"realizable G(${_o} = i1[t+1]:bv[1])" F F)
ltl_semantics_pair(unrealizable_prediction
	"unrealizable G(${_o} = i1[t+1]:bv[1])" T T)
# A relative index needs an explicit temporal operator in either semantics.
foreach(_trace infinite finite)
	add_repl_test(ltl_finite-refuse_bare_prediction-${_trace}
		"realizable ${_o} = i1[t+1]:bv[1]"
		"Time t occurs outside a temporal operator"
		FAIL_REGEX "%[0-9]+: (T|F)|no future temporal operator"
		NO_TRACE ENV TAU_LTL_SEMANTICS=${_trace} REQUIRES bv)
endforeach()
ltl_semantics_pair(realizable_always_prediction
	"realizable always (${_o} = i1[t+1]:bv[1])" F F)
# the system ends the trace before it must predict an input it reads weakly
ltl_semantics_pair(realizable_weak_prediction
	"realizable G(${_o} = i1[t+1*]:bv[1])" F T)
# what the environment controls stays out of reach on a finite trace
ltl_semantics_pair(realizable_input_safety
	"realizable G(${_i} = 0)" F F)
ltl_semantics_pair(realizable_input_liveness
	"realizable G(F(${_i} = 1))" F F)
ltl_semantics_pair(realizable_response
	"realizable G(${_i} = 1 -> F(${_o} = 1))" T T)
ltl_semantics_pair(realizable_since_of_input
	"realizable G((${_o} = 1) S (${_i} = 1))" F F)
ltl_semantics_pair(sat_always_against_sometimes
	"sat (G(${_o} = 1)) && (F(${_o} = 0))" F F)
# the binary and past operators decide the same on both semantics
ltl_semantics_pair(realizable_until_of_input
	"realizable (${_o} = 1) U (${_i} = 1)" F F)
ltl_semantics_pair(realizable_until_of_output
	"realizable (${_i} = 1) U (${_o} = 1)" T T)
ltl_semantics_pair(realizable_release_of_input
	"realizable (${_o} = 1) R (${_i} = 1)" F F)
ltl_semantics_pair(realizable_release_of_output
	"realizable (${_i} = 1) R (${_o} = 1)" T T)
ltl_semantics_pair(realizable_weak_until_of_input
	"realizable (${_o} = 1) W (${_i} = 1)" T T)
ltl_semantics_pair(realizable_trigger_of_output
	"realizable G((${_i} = 1) T (${_o} = 1))" T T)
ltl_semantics_pair(realizable_trigger_of_input
	"realizable G((${_o} = 1) T (${_i} = 1))" F F)
ltl_semantics_pair(realizable_once_of_input
	"realizable G(${_o} = 1 <-> once ${_i} = 1)" T T)
ltl_semantics_pair(realizable_historically_of_input
	"realizable F(historically ${_i} = 1)" F F)
# without an operator that reads the steps ahead it speaks of step 0 only: o1 is
# 1 and then 0, in a trace of two steps or more
ltl_semantics_pair(sat_historically_alone_beside_fixed_step
	"sat (historically ${_o} = 1) && o1[1]:bv[1] = 0" T T)
ltl_semantics_pair(sat_always_historically_beside_fixed_step
	"sat G(historically ${_o} = 1) && o1[1]:bv[1] = 0" F F)
ltl_semantics_pair(sat_once_stays
	"sat (F(G(${_o} = 1))) && (G(F(once ${_o} = 0)))" T T)

# the REPL sets it as the CLI and the environment do
add_repl_test(ltl_finite-set_get
	"set ltl-semantics finite. get ltl-semantics"
	"ltl-semantics: *finite" NO_FAIL_REGEX NO_TRACE)
add_repl_test(ltl_finite-set_then_sat
	"set ltl-semantics finite. sat (G(F(${_o} = 0))) && (G(F(${_o} = 1)))"
	": F" REQUIRES ltlsynt bv)
add_env_error_test(ltl_finite-garbage_is_an_error
	TAU_LTL_SEMANTICS=eventually)

# a run follows a strategy over infinite traces
add_repl_test(ltl_finite-run_is_refused
	"run G(${_o} = 1)."
	"over finite traces only" NO_FAIL_REGEX NO_TRACE
	ENV TAU_LTL_SEMANTICS=finite REQUIRES bv)
# a program and a circuit follow a strategy over infinite traces too
add_raw_repl_test(ltl_finite-gen_is_refused
	"d=$(mktemp -d) && printf 'G(o1[t]:bv[1] = 1)\\n' > \"$d/s.tau\" && TAU_LTL_SEMANTICS=finite ${TAU_RUN} gen \"$d/s.tau\" -o \"$d/out\"; r=$?; rm -rf \"$d\"; exit $r"
	"over finite traces only" NO_FAIL_REGEX REQUIRES hostfs bv)
add_raw_repl_test(ltl_finite-aiger_is_refused
	"d=$(mktemp -d) && printf 'G(o1[t]:bv[1] = 1)\\n' > \"$d/s.tau\" && TAU_LTL_SEMANTICS=finite ${TAU_RUN} gen --aiger \"$d/s.tau\"; r=$?; rm -rf \"$d\"; exit $r"
	"needs ltl-semantics infinite" NO_FAIL_REGEX REQUIRES hostfs bv)

# Every statement starts at step 0, where a read x[t-1] has no value. Over
# finite traces it says that there is a step t-1: an atomic comparison is false
# there. Over infinite traces the value chosen for the read decides most of
# these formulas on some
# trace: refused, never decided. Where the verdict is the same for every
# value chosen for the read, the rule decides it, and the interpreter may
# still refuse.
# ltl_semantics_refused_pair(<name> <cmd> <refusal> <finite> [<infinite>]):
# the refusal over infinite traces, or the verdict <infinite> the rule gives
# there when it is given, and the verdict over finite ones.
function(ltl_semantics_refused_pair name cmd refusal finite)
	if(ARGC GREATER 4)
		if(ARGV4 STREQUAL "T")
			set(_wrong "F")
		else()
			set(_wrong "T")
		endif()
		add_repl_test(ltl_finite-${name}-infinite "${cmd}"
			"${refusal}|%[0-9]+: ${ARGV4}(\r|\n|$)"
			FAIL_REGEX "%[0-9]+: ${_wrong}|Assertion|Segmentation fault"
			REQUIRES ltlsynt bv)
	else()
		add_repl_test(ltl_finite-${name}-infinite "${cmd}" "${refusal}"
			FAIL_REGEX "%[0-9]+: (T|F)|Assertion|Segmentation fault"
			REQUIRES ltlsynt bv)
	endif()
	finite_verdict(${name} "${cmd}" ": ${finite}")
endfunction()
set(_before_0 "[^\n]* at step 0 is a read before step 0")
ltl_semantics_refused_pair(lookback_eventuality_needs_witness
	"realizable F(i1[t-1]:bv[1] = 1)" "i1\\[t-1\\]${_before_0}" F)
ltl_semantics_refused_pair(lookback_eventuality_of_constant_output
	"realizable (G(${_o} = 1)) && (F(o1[t-1]:bv[1] = 0))"
	"o1\\[t-1\\]${_before_0}" F)
# over infinite traces the value chosen for o1[t-1] at step 0 decides it on
# the trace where o1 stays 0, so it is refused; over finite traces the
# system sets o1[0] = 1 and reads it at step 1
ltl_semantics_refused_pair(lookback_eventuality_system_witness
	"realizable F(o1[t-1]:bv[1] = 1)" "o1\\[t-1\\]${_before_0}" T)
# the values chosen for i1[t-1] and o1[t-1] at step 0 decide it when the
# environment keeps i1 at 0, so the message names both; over finite traces neither
# read has a value there
ltl_semantics_refused_pair(lookback_disjunction_with_always
	"realizable (F(i1[t-1]:bv[1] = 1)) || (G(o1[t-1]:bv[1] = 1))"
	"the reads i1\\[t-1\\][^\n]* at step 0 and o1\\[t-1\\][^\n]* at step 0 are reads before step 0" F)
ltl_semantics_refused_pair(lookback_disjunction_with_starred_always
	"realizable (F(i1[t-1]:bv[1] = 1)) || (G(o1[t-1*]:bv[1] = 1))"
	"i1\\[t-1\\]${_before_0}" T)

# Over finite traces `x[t-1] = x[t-1]` says that there is a step t-1: false at
# step 0, and its negation is true there, on a trace of one step at every step
# (README "Finite traces"). Over infinite traces the value of the read before
# step 0 does not change these verdicts.
ltl_semantics_pair(sat_contradiction_after_warm_up
	"sat G(o1[t-1]:bv[1] != o1[t-1]:bv[1])" F T)
ltl_semantics_pair(valid_tautology_after_warm_up
	"valid F(o1[t-1]:bv[1] = o1[t-1]:bv[1])" T F)
ltl_semantics_pair(sat_contradiction_beside_always
	"sat (G(o1[t-1]:bv[1] != o1[t-1]:bv[1])) && (G(o2[t]:bv[1] = 1))" F T)
# its negation needs a trace that reaches step 1, which the system can choose.
# Over infinite traces every statement starts at step 0. At step 1 the
# comparison fails, so its negation holds whatever the read before step 0 is.
set(_negated_contradiction "sat !(G(o1[t-1]:bv[1] != o1[t-1]:bv[1]))")
add_repl_test(ltl_finite-sat_negated_contradiction_after_warm_up-infinite
	"${_negated_contradiction}" "%1: T[\r\n]"
	FAIL_REGEX "%1: F|read before step 0|UNKNOWN|not supported|Assertion|Segmentation fault" REQUIRES ltlsynt bv)
finite_verdict(sat_negated_contradiction_after_warm_up
	"${_negated_contradiction}" ": T")
# without a lookback the comparison reads a step of every trace
ltl_semantics_pair(sat_contradiction_from_start
	"sat G(o1[t]:bv[1] != o1[t]:bv[1])" F F)
ltl_semantics_pair(valid_tautology_from_start
	"valid F(o1[t]:bv[1] = o1[t]:bv[1])" T T)

# A constant of type tau is one value, read over finite traces wherever it
# stands. The specification of _ends has a program over infinite traces and none
# over finite ones, since the last step cannot hold both values, so it is 0
# under `finite` and no stream is equal to it and not 0. Read over infinite
# traces inside a decision, the first question said T: o2 is _ends, o2 is not
# 0, and _ends is 0.
set(_ends "{ G F o1[t]:sbf = 0 && G F o1[t]:sbf != 0 }:tau")
set(_as_value "G (o2[t]:tau = ${_ends} && o2[t] != 0)")
ltl_semantics_pair(constant_and_stream_agree
	"realizable G (o2[t]:tau = ${_ends} && o2[t] != 0 && ${_ends} = 0)" F F)
ltl_semantics_pair(constant_without_program_is_zero "sat ${_ends} = 0" F T)
ltl_semantics_pair(sat_stream_equal_to_constant "sat ${_as_value}" T F)
ltl_semantics_pair(realizable_stream_equal_to_constant
	"realizable ${_as_value}" T F)
ltl_semantics_pair(valid_stream_equal_to_constant_is_zero
	"valid G (o2[t]:tau = ${_ends} -> o2[t] = 0)" F T)

# The last step of a finite trace holds o1 = c and o1 != 0, so the constant has
# a program exactly where c is not 0; over infinite traces at every c. A bv[1]
# constant is read at each value, an sbf one by the game that holds it.
set(_ends_at_c "{ G F o1[t]:TYPE = <:c>:TYPE && G F o1[t]:TYPE != 0 }:tau")
string(REPLACE "TYPE" "bv[1]" _ends_at_bit "${_ends_at_c}")
string(REPLACE "TYPE" "sbf" _ends_at_sbf "${_ends_at_c}")
ltl_semantics_pair(stream_equal_to_constant_at_zero
	"realizable G (o2[t]:tau = ${_ends_at_bit} && o2[t] != 0 && <:c>:bv[1] = 0)" T F)
ltl_semantics_pair(stream_equal_to_constant_at_one
	"realizable G (o2[t]:tau = ${_ends_at_bit} && o2[t] != 0 && <:c>:bv[1] != 0)" T T)
# finite_condition(<name> <question> <infinite T|F> <finite T|F>): over finite
# traces the direct route alone gives the values of an sbf constant.
function(finite_condition name cmd infinite finite)
	foreach(_semantics infinite finite)
		add_repl_test(ltl_finite-${name}-${_semantics} "${cmd}"
			": ${${_semantics}}(\r|\n|$)"
			ENV TAU_LTL_SEMANTICS=${_semantics}
			FAIL_REGEX "UNKNOWN|not supported yet|Error|Assert|Abort"
			REQUIRES sbf ltlsynt)
	endforeach()
endfunction()
finite_condition(condition_constant_is_zero
	"sat ${_ends_at_sbf} = 0 && o2[0]:sbf = 0" F T)
finite_condition(condition_stream_at_zero
	"realizable G (o2[t]:tau = ${_ends_at_sbf} && o2[t] != 0 && <:c>:sbf = 0)" T F)
finite_condition(condition_stream_at_nonzero
	"realizable G (o2[t]:tau = ${_ends_at_sbf} && o2[t] != 0 && <:c>:sbf != 0)" T T)
# an input that can be 1 leaves only d = 0
set(_guards_d "{ G (i1[t]:sbf & <:d>:sbf = 0) }:tau")
finite_condition(condition_over_an_input_can_hold
	"realizable G (o2[t]:tau = ${_guards_d} && o2[t] != 0)" T T)
finite_condition(condition_over_an_input_can_fail "sat ${_guards_d} = 0" T T)

# finite_in_order(<name> <question> <T|F> <question> <F|T>): the two questions
# in both orders. No question changes the answer to the next one.
function(finite_in_order name first a second b)
	add_repl_test(ltl_finite-${name}-in_order "${first}. ${second}"
		"%1: ${a}.*%2: ${b}" ENV TAU_LTL_SEMANTICS=finite)
	add_repl_test(ltl_finite-${name}-in_reverse "${second}. ${first}"
		"%1: ${b}.*%2: ${a}" ENV TAU_LTL_SEMANTICS=finite)
endfunction()

finite_in_order(constant_then_stream
	"sat ${_ends} = 0" T "realizable ${_as_value}" F)
# a set of programs that reads an input is decided as a compiled expression
set(_difference "(${_ends} & { G (o3[t]:sbf = i1[t]:sbf) }:tau')")
finite_in_order(difference_then_stream "sat ${_difference} = 0" T
	"realizable G (o2[t]:tau = ${_difference} && o2[t] != 0)" F)
# a quantified value inside the constant is eliminated by the normalizer
set(_some "ex x:tau x = ${_ends} && x != 0")
finite_in_order(quantified_then_stream "unsat ${_some}" T
	"realizable G (o2[t]:tau = { ${_some} }:tau && o2[t] != 0)" F)
# the third stream makes the first question ask one about another constant
set(_nested "{ G F o1[t]:sbf = 0 && G F o1[t] != 0 && G (o3[t]:tau = { o4[t]:sbf = 0 }:tau && o3[t] != 0) }:tau")
finite_in_order(nested_constant_then_stream "sat ${_nested} = 0" T
	"realizable G (o2[t]:tau = ${_nested} && o2[t] != 0)" F)

# A read x[t-k] over finite traces says that there is a step t-k and compares
# its value: false at step 0, and so inside every operator. A formula and its
# negation are never both false on one trace: each question below fixes the
# trace, its length and its values, and asks for the formula and for its
# negation. `_p` and `_q` stand for a comparison, its read plain or starred.
# lookback_on_trace(<name> <trace> <formula> <T|F>)
function(lookback_on_trace name trace formula holds)
	if(holds STREQUAL "ambiguous")
		foreach(_neg "" "_negated")
			set(_sign "")
			if(_neg)
				set(_sign "!")
			endif()
			finite_verdict(${name}${_neg} "sat (${trace}) && ${_sign}(${formula})"
				"two orders give T and F" FAIL_REGEX "%[0-9]+: [TF]")
		endforeach()
		return()
	endif()
	if(holds STREQUAL "T")
		set(_not F)
	else()
		set(_not T)
	endif()
	finite_verdict(${name} "sat (${trace}) && (${formula})"
		": ${holds}(\r|\n|$)")
	finite_verdict(${name}_negated "sat (${trace}) && !(${formula})"
		": ${_not}(\r|\n|$)")
endfunction()
set(_one_step "G([t = 0] && o1[t]:bv[1] = 1 && o2[t]:bv[1] = 1)")
set(_p "o1[t-1]:bv[1] = 1")
set(_ps "o1[t-1*]:bv[1] = 1")
set(_q "o2[t]:bv[1] = 1")
set(_qb "o2[t-1]:bv[1] = 1")
set(_qs "o2[t-1*]:bv[1] = 1")
lookback_on_trace(before_step_0_always "${_one_step}" "G(${_p})" F)
lookback_on_trace(before_step_0_always_starred "${_one_step}" "G(${_ps})" T)
lookback_on_trace(before_step_0_always_unequal "${_one_step}" "G(o1[t-1]:bv[1] != 1)" T)
lookback_on_trace(before_step_0_sometimes "${_one_step}" "F(${_p})" F)
lookback_on_trace(before_step_0_sometimes_starred "${_one_step}" "F(${_ps})" T)
lookback_on_trace(before_step_0_until "${_one_step}" "(${_q}) U (${_p})" F)
lookback_on_trace(before_step_0_until_starred "${_one_step}" "(${_q}) U (${_ps})" T)
lookback_on_trace(before_step_0_weak_until "${_one_step}" "(${_p}) W (${_qb})" F)
lookback_on_trace(before_step_0_weak_until_starred "${_one_step}" "(${_ps}) W (${_qb})" T)
lookback_on_trace(before_step_0_release "${_one_step}" "(${_q}) R (${_p})" F)
lookback_on_trace(before_step_0_release_starred "${_one_step}" "(${_qb}) R (${_ps})" T)
lookback_on_trace(before_step_0_since "${_one_step}" "G((${_q}) S (${_p}))" F)
lookback_on_trace(before_step_0_since_starred "${_one_step}" "G((${_p}) S (${_qs}))" T)
lookback_on_trace(before_step_0_trigger "${_one_step}" "G((${_q}) T (${_p}))" F)
lookback_on_trace(before_step_0_trigger_starred "${_one_step}" "G((${_qb}) T (${_ps}))" T)
lookback_on_trace(before_step_0_once "${_one_step}" "F(once ${_p})" F)
lookback_on_trace(before_step_0_once_starred "${_one_step}" "F(once ${_ps})" T)
lookback_on_trace(before_step_0_historically "${_one_step}" "F(historically ${_p})" F)
lookback_on_trace(before_step_0_historically_starred "${_one_step}" "F(historically ${_ps})" T)
# on a trace of two steps the read has a value at step 1
set(_two_steps "G([t <= 1] && o1[t]:bv[1] = 1) && F([t = 1])")
lookback_on_trace(before_step_0_always_two_steps "${_two_steps}" "G(${_p})" F)
lookback_on_trace(before_step_0_sometimes_two_steps "${_two_steps}" "F(${_p})" T)
lookback_on_trace(before_step_0_historically_two_steps "${_two_steps}" "F(historically ${_p})" F)
lookback_on_trace(before_step_0_two_back "${_two_steps}" "F(o1[t-2]:bv[1] = 1)" F)
lookback_on_trace(before_step_0_two_back_starred "${_two_steps}" "G(o1[t-2*]:bv[1] = 1)" T)
# At step 0 neither read exists. At step 1 the plain read exists.
lookback_on_trace(before_step_0_plain_and_starred "${_two_steps}"
	"F([t = 0] && o1[t-1]:bv[1] = o1[t-2*]:bv[1])" ambiguous)
lookback_on_trace(before_step_0_starred_deeper "${_two_steps}"
	"F([t = 1] && o1[t-1]:bv[1] = o1[t-2*]:bv[1])" T)
lookback_on_trace(before_step_0_and_past_the_end "${_one_step}"
	"F(o1[t-1*]:bv[1] = o1[t+1]:bv[1])" ambiguous)
lookback_on_trace(before_step_0_and_past_the_end_starred "${_one_step}"
	"F(o1[t-1*]:bv[1] = o1[t+1*]:bv[1])" T)
# a value of the data under a quantifier, and an argument of a definition
lookback_on_trace(before_step_0_quantified "${_one_step}"
	"F(ex x (o1[t-1]:bv[1] = x))" F)
lookback_on_trace(before_step_0_quantified_starred "${_one_step}"
	"G(all x (o1[t-1*]:bv[1] = x))" T)
finite_verdict(before_step_0_argument
	"p(x:bv[1]) := x = 1. sat ${_one_step} && F(p(o1[t-1]))" ": F(\r|\n|$)")
finite_verdict(before_step_0_argument_negated
	"p(x:bv[1]) := x = 1. sat ${_one_step} && G(!p(o1[t-1]))" ": T(\r|\n|$)")

# No statement beside a read x[t-1] starts later for it: `always` holds at step
# 0 of the trace whatever stands beside it, also in an alternative.
finite_verdict(statement_beside_a_lookback_starts_at_0
	"sat G(${_o} = 0) && G(o2[t-1*]:bv[1] = 0) && o1[0]:bv[1] = 1"
	": F(\r|\n|$)")
finite_verdict(alternatives_beside_a_lookback_start_at_0
	"realizable ((G ${_o} = 0) || (G o2[t]:bv[1] = 0)) && (G o3[t-1*]:bv[1] = 0) && o1[0]:bv[1] = 1 && o2[0]:bv[1] = 1"
	": F(\r|\n|$)")
finite_verdict(negation_and_formula_on_a_short_trace
	"realizable o2[0]:bv[1] = 0 && !(F [t >= 1]) && !(G (o1[t-1]:bv[1] = 0 && o2[0]:bv[1] = 1))"
	": T(\r|\n|$)")
finite_verdict(formula_on_a_short_trace
	"realizable o2[0]:bv[1] = 0 && !(F [t >= 1]) && G (o1[t-1]:bv[1] = 0 && o2[0]:bv[1] = 1)"
	": F(\r|\n|$)")

# an interval is two comparisons: the one that reads a step of the trace is
# asked, whatever the other reads
finite_verdict(interval_keeps_its_first_half
	"sat (always ({2}:bv[2] <= o1[t]:bv[2] <= o3[t+1]:bv[2])) && o1[0]:bv[2] = {1}:bv[2]"
	": F(\r|\n|$)")
finite_verdict(interval_keeps_its_second_half
	"sat (always (o3[t-1]:bv[2] <= o1[t]:bv[2] <= {1}:bv[2])) && o1[0]:bv[2] = {2}:bv[2]"
	": F(\r|\n|$)")
# on ordered values `>=` is the negation of `<`
finite_verdict(before_step_0_greater_or_equal
	"sat always o1[t-1]:bv[1] >= {1}:bv[1]" ": T(\r|\n|$)")
finite_verdict(before_step_0_greater
	"sat always o1[t-1]:bv[1] > {0}:bv[1]" ": F(\r|\n|$)")
finite_verdict(before_step_0_greater_or_equal_negated
	"sat !(always o1[t-1]:bv[1] >= {1}:bv[1]) && G [t = 0]" ": F(\r|\n|$)")
finite_verdict(interval_past_the_end_is_true
	"sat (always ({2}:bv[2] <= o1[t]:bv[2] <= o3[t+1]:bv[2])) && G [t = 0]"
	": T(\r|\n|$)")

# A constant reads the steps before step 0 as a formula does. A program that
# puts 0 out at step 0 is in the first set below; the second holds none.
set(_starts_at_0 "{ o2[0]:sbf = 0 }:tau")
set(_no_step_before "{ G (o1[t-1]:sbf = 0 && o2[0]:sbf = 1) }:tau")
finite_condition(constants_meet_on_a_short_trace
	"sat (${_starts_at_0} & ${_no_step_before}) = 0" T T)
finite_condition(constant_reading_back_beside_a_complement
	"realizable G (o5[t]:tau = ({ o2[0]:sbf = 0 && G (o1[t-1]:sbf = 0 && o2[0]:sbf = 1) }:tau & { G o3[t]:sbf = i1[t]:sbf }:tau') && o5[t] != 0)" F F)
finite_condition(constant_not_reaching_step_1
	"sat ({ o2[0]:sbf = 0 && !(F [t >= 1]) }:tau & { o2[0]:sbf = i1[0]:sbf && G (o1[t-1]:sbf = 0) }:tau') = 0" T F)
add_repl_test(ltl_finite-constant_reading_back_is_zero_at_its_condition
	"realizable G (o1[t-1]:bv[1] = 0 && <:c>:bv[1] = 1) && <:c>:bv[1] = 0"
	": F(\r|\n|$)" ENV TAU_LTL_SEMANTICS=finite REQUIRES bv)
