#
# The size of a strategy: ltl-minimize-strategy and ltl-strategy-max-states.
#

include(add_repl_test)

# These cases are about the LTL pipeline.
tau_repl_file_env(TAU_LTL_FIXPOINT_ROUTE=off)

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
# (tests/repl/stubs/odd_ltlsynt): another construction is asked. When none
# gives one that does, a warning names every construction rejected, and the
# command, which decides and runs the formula from a strategy, refuses it,
# unless the data game, which builds a strategy of its own, decides it.
if(NOT WIN32)
	set(_odd_ltlsynt "TAU_SPOT_BIN=${CMAKE_CURRENT_SOURCE_DIR}/../stubs/odd_ltlsynt PATH=${TAU_STORE_SPOT_PATH}$PATH")
	set(_recur "realizable G(F(o1[t]:bv[1] = 1))")
	add_raw_repl_test(ltl_size-wrong_default_strategy_takes_another
		"TAU_STUB_LTLSYNT=wrong_strategy_default ${_odd_ltlsynt} ${TAU_RUN} -e \"set ltl-verify-strategy true. ${_recur}\""
		"ltlsynt_rejected_strategies.*%1: T"
		FAIL_REGEX "UNKNOWN|Aborted|core dumped" REQUIRES ltlsynt bv)
	# The warning and the verdict are each looked for on a line of their
	# own, whatever their order and the lines around them.
	set(_has "printf '%s\\n' \"$out\" | grep -qF")
	# realizable decides this formula on the data game: ltlsynt gives that
	# game its arena alone, unchecked strategies play no part in it, and its
	# own strategy is the one the self-check runs. So the verdict is T, the
	# warning names every construction rejected, and the refusal of the
	# exact abstraction, which the game supersedes, is not printed.
	add_raw_repl_test(ltl_size-wrong_strategy_everywhere_data_game_decides
		"out=$(TAU_STUB_LTLSYNT=wrong_strategy_always ${_odd_ltlsynt} ${TAU_RUN} -e \"set ltl-verify-strategy true. ${_recur}\" 2>&1); printf '%s\\n' \"$out\"; ${_has} 'rejected: the default construction, --algo=acd, --algo=ps, --algo=ds, --algo=sd, --algo=lar.old)' && ${_has} '[ltl_aba] REALIZABLE (data game)' && ${_has} '%1: T' && echo WARNED_AND_DECIDED"
		"WARNED_AND_DECIDED"
		FAIL_REGEX "the formula is refused|%[0-9]+: F|UNKNOWN|internal error|no verdict is given|Aborted|core dumped"
		TIMEOUT 120 REQUIRES ltlsynt bv)
	# The program of the formula comes from the data game too: compile
	# first generates it as gen does (gen_spec), asking `run` for it, and
	# `run` plays the data game before it asks ltlsynt for a strategy
	# (ltl_strategy_as_safety_formula), so it builds the program from the
	# game's own strategy and no strategy of ltlsynt is asked for. gen is
	# asked here: the build that compile adds needs an SDK, and plays no
	# part in this.
	add_raw_repl_test(ltl_size-wrong_strategy_everywhere_gen_plays_data_game
		"d=$(mktemp -d) && cd \"$d\" && printf 'G(F(o1[t]:bv[1] = 1)).\\n' | TAU_STUB_LTLSYNT=wrong_strategy_always ${_odd_ltlsynt} ${TAU_RUN} --ltl-verify-strategy true gen - 2>&1; echo \"exit=$?\"; ls; cd / && rm -rf \"$d\""
		"exit=0\na\\.build"
		FAIL_REGEX "the formula is refused|no verdict is given|not executable|UNKNOWN|internal error|configuration error|Aborted|core dumped"
		TIMEOUT 240 REQUIRES hostfs ltlsynt bv)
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
	# A strategy check that the time limit stops answers that limit, as any
	# other step does, and not that the check failed: the stub's autfilt
	# sleeps through the check against the formula (`--intersect=`) or
	# through the check against the inputs (`--is-complete`). The same
	# command without the sleep answers within the same limit, so the limit
	# is reached in the check. Both ask `ltl`, which asks ltlsynt for a
	# strategy and checks it: sat and realizable decide this formula on the
	# data game first, which checks no strategy of ltlsynt, so the sleep was
	# never reached there.
	set(_checked "G(F(o1[t]:bv[1] = 1 || i1[t]:bv[1] = 1))")
	foreach(_case "formula;ltl;(^|\n)REALIZABLE" "inputs;ltl;(^|\n)REALIZABLE")
		list(GET _case 0 _against)
		list(GET _case 1 _cmd)
		list(GET _case 2 _answer)
		set(_limited "${TAU_RUN} --time-limit 10 -e \"set ltl-verify-strategy true. ${_cmd} ${_checked}\"")
		add_raw_repl_test(ltl_size-check_against_${_against}_reaches_the_time_limit
			"TAU_STUB_LTLSYNT=check_${_against}_sleeps ${_odd_ltlsynt} ${_limited}"
			"time limit reached"
			FAIL_REGEX "UNKNOWN|internal error|could not be checked|REALIZABLE|%[0-9]+: [TF]|Aborted|core dumped"
			TIMEOUT 120 REQUIRES ltlsynt bv)
		add_raw_repl_test(ltl_size-check_against_${_against}_within_the_time_limit
			"${_odd_ltlsynt} ${_limited}"
			"${_answer}"
			FAIL_REGEX "UNKNOWN|internal error|limit reached|Aborted|core dumped"
			TIMEOUT 120 REQUIRES ltlsynt bv)
	endforeach()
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
