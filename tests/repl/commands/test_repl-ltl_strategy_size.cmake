#
# The size of a strategy: ltl-minimize-strategy and ltl-strategy-max-states.
#

include(add_repl_test)

set(_o "o1[t]:bv[1]")

# A strategy of two states alternates o1 and o2 independently: the
# minimisation keeps the verdict, the bound at its size keeps it, and so
# does a bound below it, after the SAT minimisation of ltlsynt.
set(_alternation "G(${_o} = 1 -> F(${_o} = 0)) && G(${_o} = 0 -> F(${_o} = 1)) && G(o2[t]:bv[1] = 1 -> F(o2[t]:bv[1] = 0)) && G(o2[t]:bv[1] = 0 -> F(o2[t]:bv[1] = 1))")
add_repl_test(ltl_size-minimize_keeps_verdict
	"realizable ${_alternation}" ": T"
	ENV TAU_LTL_MINIMIZE_STRATEGY=true TAU_LTL_SIMPLIFICATION=no
	REQUIRES ltlsynt bv)
add_repl_test(ltl_size-bound_at_size_keeps_verdict
	"realizable ${_alternation}" ": T"
	ENV TAU_LTL_STRATEGY_MAX_STATES=2 REQUIRES ltlsynt bv)
# a bound below the size of every strategy keeps the verdict, with a warning
add_repl_test(ltl_size-bound_below_size_keeps_the_verdict
	"realizable ${_alternation}"
	"the strategy has 2 states, above ltl-strategy-max-states \\(1\\).*: T"
	FAIL_REGEX "UNKNOWN" ENV TAU_LTL_STRATEGY_MAX_STATES=1 REQUIRES ltlsynt bv)
add_repl_test(ltl_size-bound_set_get
	"set ltl-strategy-max-states 5. get ltl-strategy-max-states"
	"ltl-strategy-max-states: *5" NO_FAIL_REGEX NO_TRACE)
# ltl-verify-strategy is off unless it is switched on
add_repl_test(ltl_size-verify_default
	"get ltl-verify-strategy"
	"ltl-verify-strategy: *false" NO_FAIL_REGEX NO_TRACE)
add_repl_test(ltl_size-verify_set_get
	"set ltl-verify-strategy true. get ltl-verify-strategy"
	"ltl-verify-strategy: *true" NO_FAIL_REGEX NO_TRACE)

# With the check on, a strategy that does not satisfy its formula is not used
# (tests/repl/stubs/odd_ltlsynt): another construction is asked, and when
# none gives one that does, it is an internal error.
if(NOT WIN32)
	set(_odd_ltlsynt "TAU_SPOT_BIN=${CMAKE_CURRENT_SOURCE_DIR}/../stubs/odd_ltlsynt PATH=${TAU_STORE_SPOT_PATH}$PATH")
	set(_recur "realizable G(F(o1[t]:bv[1] = 1))")
	add_raw_repl_test(ltl_size-wrong_default_strategy_takes_another
		"TAU_STUB_LTLSYNT=wrong_strategy_default ${_odd_ltlsynt} ${TAU_RUN} -e \"set ltl-verify-strategy true. ${_recur}\""
		"ltlsynt_rejected_strategies.*%1: T"
		FAIL_REGEX "UNKNOWN|Aborted|core dumped" REQUIRES ltlsynt bv)
	add_raw_repl_test(ltl_size-wrong_strategy_everywhere_is_an_internal_error
		"TAU_STUB_LTLSYNT=wrong_strategy_always ${_odd_ltlsynt} ${TAU_RUN} -e \"set ltl-verify-strategy true. ${_recur}\""
		"no construction of it gave a strategy that satisfies the formula.*internal error: a step of the decision failed"
		FAIL_REGEX "%[0-9]+: T|Aborted|core dumped" REQUIRES ltlsynt bv)
	# A machine is run as its graph, whatever acceptance condition it
	# states: one whose only violating run the condition `Inf(0)` rejects
	# keeps the output false for ever when run, and is not used.
	add_raw_repl_test(ltl_size-strategy_checked_without_its_acceptance
		"TAU_STUB_LTLSYNT=buchi_strategy_default ${_odd_ltlsynt} ${TAU_RUN} -e \"set ltl-verify-strategy true. ${_recur}\""
		"ltlsynt_rejected_strategies.*%1: T"
		FAIL_REGEX "UNKNOWN|Aborted|core dumped" REQUIRES ltlsynt bv)
	add_raw_repl_test(ltl_size-wrong_strategy_unchecked_by_default
		"TAU_STUB_LTLSYNT=wrong_strategy_always ${_odd_ltlsynt} ${TAU_RUN} -e \"${_recur}\""
		"%1: T"
		FAIL_REGEX "UNKNOWN|ltlsynt_rejected_strategies|Aborted|core dumped" REQUIRES ltlsynt bv)
endif()

add_repl_test(ltl_size-minimize_set_get
	"set ltl-minimize-strategy true. get ltl-minimize-strategy"
	"ltl-minimize-strategy: *true" NO_FAIL_REGEX NO_TRACE)

# a minimised strategy still runs: o1 takes both values within 4 steps
add_repl_test(ltl_size-minimized_strategy_runs
	"set ltl-minimize-strategy true. run 4 steps (G(F(${_o} = 0))) && (G(F(${_o} = 1)))."
	"o1\\[[0-3]\\] := 0.*o1\\[[0-3]\\] := 1|o1\\[[0-3]\\] := 1.*o1\\[[0-3]\\] := 0"
	FAIL_REGEX "unsat|not executable"
	ENV TAU_LTL_SIMPLIFICATION=no REQUIRES ltlsynt bv)
