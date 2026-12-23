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
		ENV TAU_LTL_SEMANTICS=finite REQUIRES bv)
	add_repl_test(ltl_finite-${name}-finite-ltlsynt "${cmd}" "${regex}"
		ENV TAU_LTL_SEMANTICS=finite TAU_LTL_FIXPOINT_ROUTE=off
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

# A clause with a lookback starts after step 0 over finite traces, and the
# trace may end before it: a witness stays inside the trace, an `always` asks
# nothing past the end. Over infinite traces every statement starts at step
# 0, where the read before step 0 decides most of these formulas on some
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
# system sets o1[0] = 1 and the clause starts at step 1
ltl_semantics_refused_pair(lookback_eventuality_system_witness
	"realizable F(o1[t-1]:bv[1] = 1)" "o1\\[t-1\\]${_before_0}" T)
# the values chosen for i1[t-1] and o1[t-1] at step 0 decide it when the
# environment keeps i1 at 0
ltl_semantics_refused_pair(lookback_disjunction_with_always
	"realizable (F(i1[t-1]:bv[1] = 1)) || (G(o1[t-1]:bv[1] = 1))"
	"i1\\[t-1\\]${_before_0}" T)

# Over finite traces a clause whose body is a constant still starts at its
# written lookback, and the system may end the trace before it: an always
# asks nothing there, a sometimes has no witness there (README "Finite
# traces"). Over infinite traces it starts at step 0, where the value of the
# read before step 0 does not change these verdicts.
ltl_semantics_pair(sat_contradiction_after_warm_up
	"sat G(o1[t-1]:bv[1] != o1[t-1]:bv[1])" F T)
ltl_semantics_pair(valid_tautology_after_warm_up
	"valid F(o1[t-1]:bv[1] = o1[t-1]:bv[1])" T F)
ltl_semantics_pair(sat_contradiction_beside_always
	"sat (G(o1[t-1]:bv[1] != o1[t-1]:bv[1])) && (G(o2[t]:bv[1] = 1))" F T)
# its negation needs a trace that reaches step 1, which the system can choose.
# Over infinite traces every statement starts at step 0, where the read
# before step 0 stays open in sat: the rule gives T (from step 1 on the
# comparison holds), and sat accepts only an F that holds for every value
# of the read, so it names the read for now; never F.
set(_negated_contradiction "sat !(G(o1[t-1]:bv[1] != o1[t-1]:bv[1]))")
add_repl_test(ltl_finite-sat_negated_contradiction_after_warm_up-infinite
	"${_negated_contradiction}" "is a read before step 0|: T(\r|\n|$)"
	FAIL_REGEX ": F(\r|\n|$)|Assertion|Segmentation fault" REQUIRES ltlsynt bv)
finite_verdict(sat_negated_contradiction_after_warm_up
	"${_negated_contradiction}" ": T")
# without a lookback the clause starts at step 0, which every trace has
ltl_semantics_pair(sat_contradiction_from_start
	"sat G(o1[t]:bv[1] != o1[t]:bv[1])" F F)
ltl_semantics_pair(valid_tautology_from_start
	"valid F(o1[t]:bv[1] = o1[t]:bv[1])" T T)

# A command reads finite traces, and the zero test of a constant inside one of
# its decisions infinite ones: over them the specification of the constant has a
# program, over finite ones it has none, since the last step cannot hold both.
# The third stream makes the first question ask one over infinite traces on its
# way. Neither question answers for the other, whichever comes first.
set(_ends "{ G F o1[t]:sbf = 0 && G F o1[t] != 0 && G (o3[t]:tau = { o4[t]:sbf = 0 }:tau && o3[t] != 0) }:tau")
set(_empty "sat ${_ends} = 0")
set(_value "realizable G (o2[t]:tau = ${_ends} && o2[t] != 0)")
add_repl_test(ltl_finite-constant_asked_first_over_finite_traces
	"${_empty}. sat F. ${_value}" "%1: T.*%2: F.*%3: T"
	ENV TAU_LTL_SEMANTICS=finite)
add_repl_test(ltl_finite-constant_asked_first_over_infinite_traces
	"${_value}. sat F. ${_empty}" "%1: T.*%2: F.*%3: T"
	ENV TAU_LTL_SEMANTICS=finite)
