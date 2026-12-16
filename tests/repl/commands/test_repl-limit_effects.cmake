include(add_repl_test)
include(tau_repl_pack)

#
# Limit options changing algorithm behavior (not just set/get round trips).
# Each give-up branch is driven to fire with a cap of 1 on a workload that
# needs more. Workloads verified by hand 2026-08-17.
#

# The fixpoint searches of the temporal normalization have no step cap: the
# time and memory limits bound them. An always part that reads 501 steps
# back has its fixpoint test only at step 501, past the 500 steps the
# former cap allowed, and the search gets there (the chi search past 500
# steps is a unit case of test_integration-satisfiability6). Under a time
# limit a search says that the limit was reached, and gives no verdict: a
# search that needs one step for each of the 65536 values of a counter is
# still running when a limit of a second is reached. (The lookback-501
# query now ends in milliseconds, so it no longer shows the limit.)
add_repl_test(limit_effect-fixpoint_search_past_500_steps
	"sat always o1[t]:bv[1] = o1[t-501]:bv[1]"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "exceeded|gave up|[Ee]rror|UNKNOWN|%[0-9]+: F|%[2-9]"
	TIMEOUT 300 REQUIRES bv)
add_repl_test(limit_effect-fixpoint_search_stops_at_the_time_limit
	"sat always (o1[t]:bv[16] = o1[t-1]:bv[16] + {1}:bv[16] && o1[t]:bv[16] != {0}:bv[16])"
	"time limit reached" NO_TRACE FAIL_REGEX "%1: [TF]|exceeded"
	FLAGS --time-limit 1 TIMEOUT 120 REQUIRES bv)

# A time point is a 32-bit integer, and step k of the search stands at the
# time point after the fixed steps of the spec plus k. Past 2147483647 the
# sum wrapped around to negative time points, and the search never ended;
# it says now that it needs a time point Tau does not represent.
add_repl_test(limit_effect-fixpoint_search_past_the_last_time_point
	"sat always o1[t]:bv[1] = (o1[t-5]:bv[1] ^ o1[2147483640]:bv[1])"
	"needs time point 2147483648, past 2147483647|numeric literal is out of range" NO_TRACE
	FAIL_REGEX "%1: [TF]" TIMEOUT 60 REQUIRES bv)

# Each step of the searches decides a formula over the state of one window
# of the always part, so a step costs what the state costs, not what the
# steps before it cost. An always part that reads 2000 steps back is then
# decided well within a minute; before, its implication test between
# unrolled iterates took minutes.
add_repl_test(limit_effect-fixpoint_search_long_lookback_within_limit
	"sat always o1[t]:bv[1] = o1[t-2000]:bv[1]"
	"%1: T" NO_TRACE
	FAIL_REGEX "time limit reached|exceeded|gave up|Error|%[0-9]+: F"
	FLAGS --time-limit 60 TIMEOUT 120 REQUIRES bv)
# The same at a lookback of 510.
add_repl_test(limit_effect-fixpoint_search_lookback_510
	"sat always o1[t]:bv[1] = o1[t-510]:bv[1]"
	"%1: T" NO_TRACE FAIL_REGEX "exceeded|gave up|Error|%[0-9]+: F"
	TIMEOUT 120 REQUIRES bv)
# The iterates strengthen one value a step until no state is left (F), or
# until the reset keeps one (T).
add_repl_test(limit_effect-fixpoint_search_strengthens_to_F
	"sat always (o1[t]:bv[4] = o1[t-1]:bv[4] + {1}:bv[4] && o1[t]:bv[4] != {0}:bv[4])"
	"%1: F" NO_TRACE FAIL_REGEX "exceeded|gave up|Error|%[0-9]+: T"
	TIMEOUT 120 REQUIRES bv)
add_repl_test(limit_effect-fixpoint_search_strengthens_to_a_reset
	"sat always ((o1[t]:bv[4] = o1[t-1]:bv[4] + {1}:bv[4] || o1[t]:bv[4] = {1}:bv[4]) && o1[t]:bv[4] != {0}:bv[4])"
	"%1: T" NO_TRACE FAIL_REGEX "exceeded|gave up|Error|%[0-9]+: F"
	TIMEOUT 120 REQUIRES bv)
# The flag search takes as many steps as the counter needs to reach its
# target: the first step that forces the flag down is found by bisection,
# guided by the chi iterates, and is the step trying each one in turn
# finds. The run forces o2 at step 5, where o1 first is 5. The target of
# a counter by twos is never reached.
add_repl_test(limit_effect-flag_search_counter_to_the_top
	"sat always (o1[t]:bv[5] = o1[t-1]:bv[5] + {1}:bv[5]) && sometimes (o1[t]:bv[5] = {31}:bv[5]) && (o1[0]:bv[5] = {0}:bv[5])"
	"%1: T" NO_TRACE
	FAIL_REGEX "limit reached|exceeded|gave up|Error|%[0-9]+: F" TIMEOUT 120
	REQUIRES bv)
add_repl_test(limit_effect-flag_search_run_forces_the_first_step
	"o1:bv[3] := out console. o2:bv[1] := out console. run 8 steps (always (o1[0]:bv[3] = 0 && o1[t]:bv[3] = o1[t-1]:bv[3] + {1}:bv[3])) && (sometimes (o1[t]:bv[3] = {5}:bv[3] && o2[t]:bv[1] = 1))"
	"o1\\[5\\] := 5.*o2\\[5\\] := 1" NO_TRACE TIMEOUT 120
	REQUIRES bv)
add_repl_test(limit_effect-flag_search_unreachable_target
	"sat always (o1[t]:bv[4] = o1[t-1]:bv[4] + {2}:bv[4]) && sometimes (o1[t]:bv[4] = {5}:bv[4]) && (o1[0]:bv[4] = {0}:bv[4])"
	"%1: F" NO_TRACE FAIL_REGEX "exceeded|gave up|Error|%[0-9]+: T"
	TIMEOUT 120 REQUIRES bv)

# The searches start from sums of time points as well: the step after the
# last fixed step of the spec, and the lookback past it. With a fixed step
# at 2147483647 these sums wrapped around before any search began, and
# `always (o1[t] = 0 && o1[2147483647] = 1)`, which asks o1 to be both 0
# and 1 at that step, was answered T. Each such sum is checked where it is
# made, and the command names the time point it needs (or answers F, once
# Tau represents that time point). With the fixed step at 10, the same
# spec is the control: it is unsat.
add_repl_test(limit_effect-fixed_step_at_the_last_time_point
	"sat always (o1[t]:bv[1] = 0 && o1[2147483647]:bv[1] = 1)"
	"needs time point 2147483648, past 2147483647|%1: F[\r\n]|numeric literal is out of range" NO_TRACE
	FAIL_REGEX "%[0-9]+: T" TIMEOUT 60 REQUIRES bv)
add_repl_test(limit_effect-fixed_step_at_10
	"sat always (o1[t]:bv[1] = 0 && o1[10]:bv[1] = 1)"
	"%1: F[\r\n]" NO_TRACE FAIL_REGEX "%[0-9]+: T|[Ee]rror"
	TIMEOUT 60 REQUIRES bv)
# A lookback of 5 past a fixed step at 2147483642 starts the phi search
# at 2147483648.
add_repl_test(limit_effect-lookback_past_a_fixed_step_near_the_last
	"sat always o1[t]:bv[1] = (o1[t-5]:bv[1] ^ o1[2147483642]:bv[1])"
	"needs time point 2147483648, past 2147483647|numeric literal is out of range" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]" TIMEOUT 60 REQUIRES bv)
# The same sums before the search for the step by which a sometimes part
# holds: a fixed step at 2147483647 in the always part (answered T) or in
# the sometimes part (no answer within a minute), and a sometimes part
# that reads 2147483647 steps back (a debug build stopped on an assertion).
add_repl_test(limit_effect-sometimes_beside_a_fixed_step_at_the_last
	"sat (always (o1[t]:bv[1] = 0 && o1[2147483647]:bv[1] = 1)) && (sometimes o1[t]:bv[1] = 0)"
	"needs time point [0-9]+, past 2147483647|%1: F[\r\n]|numeric literal is out of range" NO_TRACE
	FAIL_REGEX "%[0-9]+: T" TIMEOUT 60 REQUIRES bv)
add_repl_test(limit_effect-sometimes_with_a_fixed_step_at_the_last
	"sat (always o1[t]:bv[1] = o1[t-1]:bv[1]) && (sometimes (o1[t]:bv[1] = 1 && o1[2147483647]:bv[1] = 0))"
	"needs time point [0-9]+, past 2147483647|%1: F[\r\n]|numeric literal is out of range" NO_TRACE
	FAIL_REGEX "%[0-9]+: T" TIMEOUT 60 REQUIRES bv)
add_repl_test(limit_effect-sometimes_reading_back_to_the_last
	"sat (always o1[t]:bv[1] = o1[t-1]:bv[1]) && (sometimes o1[t-2147483647]:bv[1] = 1)"
	"needs time point [0-9]+, past 2147483647|%1: T[\r\n]|numeric literal is out of range" NO_TRACE
	FAIL_REGEX "%[0-9]+: F" TIMEOUT 60 REQUIRES bv)
# A literal is at most 1073741823, so the cases above stop at the parser.
# A fixed step and a lookback of that size still reach the last time point
# together.
add_repl_test(limit_effect-fixpoint_search_past_the_last_time_point_in_range
	"sat always o1[t]:bv[1] = (o1[t-1073741823]:bv[1] ^ o1[1073741823]:bv[1])"
	"needs time point 2147483648, past 2147483647" NO_TRACE
	FAIL_REGEX "%1: [TF]" TIMEOUT 60 REQUIRES bv)
add_repl_test(limit_effect-sometimes_reading_back_to_the_last_in_range
	"sat (always o1[t]:bv[1] = o1[t-1]:bv[1]) && (sometimes o1[t-1073741823]:bv[1] = 1)"
	"needs time point [0-9]+, past 2147483647|%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "%[0-9]+: F" TIMEOUT 60 REQUIRES bv)

# Definition expansion: g needs one pass per nesting level forever.
add_repl_test(limit_effect-max_def_passes_giveup
	"g(x) := h(g(x)). h(x) := x'. normalize g(0)"
	"definition expansion did not settle within the pass cap.*limit=1" NO_FAIL_REGEX NO_TRACE
	FLAGS --max-def-passes 1)

# Fixed-point enumeration: the recurrence converges, but not within 1 step.
add_repl_test(limit_effect-max_enum_steps_giveup
	"g[n](x) := g[n-1](x) || x = 0. g[0](x) := F. normalize g(y)"
	"no fixed point and no loop after 1 enumeration steps" NO_FAIL_REGEX NO_TRACE
	FLAGS --max-enum-steps 1)

# The untyped saturation probe cap (--max-probe-steps) has no REPL-level
# effect test: the REPL's call-type validation rejects every type-blocked
# recurrence before calculate_fixed_point runs, so its exhausted-probe
# verdict is exercised from test_integration-nso_rr_fixed_point instead.

# spec-size-warn: any accepted update trips a 1-char threshold. The update
# stream u takes its value from i1; the interactive run is driven on stdin
# (-X legacy REPL, the tty-free branch), same pattern as test_repl-run_cmd.
add_multiline_repl_test(limit_effect-specsizewarn_fires
	"exceeds the spec-size-warn threshold 1"
	NO_FAIL_REGEX STDIN "run u[t] = i1[t] && o1[t] = 0.\\no1[t] = 0.\\nq\\nq\\n"
	FLAGS --spec-size-warn 1 X_FIRST)

# And the negative: without the flag (threshold 0 = off) no warning appears.
add_multiline_repl_test(limit_effect-specsizewarn_off_by_default
	"o1\\[0\\] := "
	STDIN "run u[t] = i1[t] && o1[t] = 0.\\no1[t] = 0.\\nq\\nq\\n"
	FAIL_REGEX "spec-size-warn threshold")

# LT-17: the k-ary consistency-subset walk. Four same-type output atoms with
# a pairwise-feasible but jointly-infeasible triple {o1|o2=1, o1&o2=0, o1=o2}
# put ">= 2" subset checks on the walk's plate; a cap of 1 must give up
# loudly and still return the correct verdict (T -- the common commitment
# o3=1 is dischargeable at t=0, and a fired cap skips and logs: at worst it
# leaves an UNREALIZABLE verdict undecided, never an error). Needs a live
# ltlsynt on PATH
# (same as the other `sat`-on-full-LTL tests).
add_repl_test(limit_effect-max_consistency_subsets_giveup
	"sat ((o1[t] | o2[t] = 1) until (o3[t] = 1)) && ((o1[t] & o2[t] = 0) until (o3[t] = 1)) && ((o1[t] = o2[t]) until (o3[t] = 1))"
	"k-ary consistency walk capped after 1 subset checks" NO_FAIL_REGEX NO_TRACE
	FLAGS --max-consistency-subsets 1 REQUIRES ltlsynt)

# The cap only skips eager forbids; the per-edge oracle still refines the
# chosen strategy afterward, so the verdict stays the true T even on the
# spec that used to hit the capped-walk worst case.
add_repl_test(limit_effect-max_consistency_subsets_capped_verdict_recovered
	"sat ((o1[t] | o2[t] = 1) until (o3[t] = 1)) && ((o1[t] & o2[t] = 0) until (o3[t] = 1)) && ((o1[t] = o2[t]) until (o3[t] = 1))"
	": T" NO_FAIL_REGEX NO_TRACE
	FLAGS --max-consistency-subsets 1 REQUIRES ltlsynt)

# Correctness pin: when the skipped subsets are all feasible there was no
# forbid to miss, so the capped verdict is provably unchanged -- the warning
# fires and the answer is still T. Two tests on the same command line: a
# single regex bridging both markers is the pinned ctest-backtracking trap.
add_repl_test(limit_effect-max_consistency_subsets_capped_verdict_correct
	"sat ((o1[t] = o2[t]) until (o4[t] = 1)) && ((o2[t] = o3[t]) until (o4[t] = 1)) && ((o3[t] = o1[t]) until (o4[t] = 1))"
	": T" NO_FAIL_REGEX NO_TRACE
	FLAGS --max-consistency-subsets 1 REQUIRES ltlsynt)
add_repl_test(limit_effect-max_consistency_subsets_capped_verdict_correct_warns
	"sat ((o1[t] = o2[t]) until (o4[t] = 1)) && ((o2[t] = o3[t]) until (o4[t] = 1)) && ((o3[t] = o1[t]) until (o4[t] = 1))"
	"k-ary consistency walk capped after 1 subset checks" NO_FAIL_REGEX NO_TRACE
	FLAGS --max-consistency-subsets 1 REQUIRES ltlsynt)

# Under the shipped default (4096) the same workload completes silently
# with the same verdict.
add_repl_test(limit_effect-max_consistency_subsets_default_completes
	"sat ((o1[t] | o2[t] = 1) until (o3[t] = 1)) && ((o1[t] & o2[t] = 0) until (o3[t] = 1)) && ((o1[t] = o2[t]) until (o3[t] = 1))"
	": T" NO_TRACE FAIL_REGEX "consistency walk capped" REQUIRES ltlsynt)

# The same cap reached through the REPL `set` instead of the CLI flag.
add_repl_test(limit_effect-max_consistency_subsets_via_set
	"set max-consistency-subsets 1. sat ((o1[t] | o2[t] = 1) until (o3[t] = 1)) && ((o1[t] & o2[t] = 0) until (o3[t] = 1)) && ((o1[t] = o2[t]) until (o3[t] = 1))"
	"k-ary consistency walk capped after 1 subset checks" NO_FAIL_REGEX NO_TRACE
	REQUIRES ltlsynt)

# qlt-t3-cap: a cap of 1 on two data atoms takes the ABA-oracle path, with the
# verdict of the encoded one.
set(_qlt_liveness "(G(F(o1[t]:qlt > {0}:qlt))) && (G(F(o1[t]:qlt < {0}:qlt)))")
add_repl_test(limit_effect-qlt_t3_cap_falls_back
	"realizable ${_qlt_liveness}"
	"exceed the T3-encoding cap \\(1, option qlt-t3-cap\\).*: T"
	NO_TRACE NO_FAIL_REGEX FLAGS --qlt-t3-cap 1 REQUIRES ltlsynt qlt)
add_repl_test(limit_effect-qlt_t3_cap_default_encodes
	"realizable ${_qlt_liveness}" ": T" NO_TRACE
	FAIL_REGEX "T3-encoding cap" REQUIRES ltlsynt qlt)

# lean-decide-crosscheck: the shortcut and the full normalization both decide.
foreach(_case "T|sat G (o1[t] = 0)" "F|sat G (o1[t] = 0 && o1[t] = 1)")
	string(REPLACE "|" ";" _parts "${_case}")
	list(GET _parts 0 _verdict)
	list(GET _parts 1 _cmd)
	add_repl_test(limit_effect-lean_crosscheck_${_verdict}
		"${_cmd}" ": ${_verdict}" NO_TRACE
		FAIL_REGEX "shortcut disagreed" FLAGS --lean-decide-crosscheck=true)
endforeach()

add_repl_test(limit_effect-experimental_banner
	"sat T" "Experimental features enabled.*: T" NO_TRACE NO_FAIL_REGEX
	FLAGS --experimental)
add_repl_test(limit_effect-no_experimental_banner
	"sat T" ": T" NO_TRACE FAIL_REGEX "Experimental features enabled")

# bv-blasting-max-nodes: a budget of 1 declines the blast, and the path a
# decline takes keeps the verdict.
foreach(_case "T|sat x:bv[8] * y:bv[8] = {6}:bv[8]"
		"F|sat x:bv[8] * {2}:bv[8] = {1}:bv[8]")
	string(REPLACE "|" ";" _parts "${_case}")
	list(GET _parts 0 _verdict)
	list(GET _parts 1 _cmd)
	add_repl_test(limit_effect-bv_blasting_budget_keeps_${_verdict}
		"${_cmd}" ": ${_verdict}" NO_TRACE
		FLAGS --bv-blasting-max-nodes 1 --preprocessing=true REQUIRES bv)
endforeach()

# pwr-semantic: a run revised with the semantic fallback on.
add_multiline_repl_test(limit_effect-pwr_semantic_run
	"Updated specification.*o1\\[1\\] := 1"
	STDIN "disable benchmarks\\nset pwr-semantic on\\nrun 2 steps (always u[t] = i1[t]) && (G (o1[t]:qlt > {0}:qlt)) && (F (o1[t]:qlt > {5}:qlt)).\\nG (o1[t]:qlt < {3}:qlt).\\nF.\\nq\\nq\\n"
	REQUIRES ltlsynt qlt)

# The step counter at a large time point is covered by the unit test
# "step counter sizing" (test_ltl_aba.cpp): deciding such a spec would step
# through 2^30 counter states. Time point 3 is the control.
add_repl_test(limit_effect-step_counter_at_time_point_3
	"realizable G(F(o2[t]:bv[1] = 1)) && G(o1[3]:bv[1] = 1)"
	": T" NO_TRACE FAIL_REGEX ": F|[Ee]rror|limit reached"
	TIMEOUT 120 REQUIRES bv)
