include(add_repl_test)
include(tau_repl_pack)

#
# Limit options changing algorithm behavior (not just set/get round trips).
# Each give-up branch is driven to fire with a cap of 1 on a workload that
# needs more. Workloads verified by hand 2026-08-17.
#
# NOT covered here, deliberately: to_unbounded_continuation's flag-search
# give-up (satisfiability.tmpl.h SO-1). It only fires on a satisfiable spec
# whose eventual flag stays unraisable past the boundary -- GitHub-#70-class
# mixed tau/bv specs measured at 12-271 s. Every small `sometimes` spec
# raises its flag immediately, and unsat specs are caught by the pre-loop
# is_run_satisfiable check before the capped loop begins.
#

# find_fixpoint_phi: a lookback-2 always-spec needs at least 2 phi steps, so
# a cap of 1 must give up (loudly) and still terminate. A give-up is no
# verdict: the query must end in an error, never print `%1: T` or `%1: F`
# (the partial phi used to be decided as if it were the continuation).
add_repl_test(limit_effect-max_fixpoint_steps_giveup
	"sat always o1[t] = o1[t-2]"
	"find_fixpoint_phi: exceeded 1 steps" NO_TRACE
	FLAGS --max-fixpoint-steps 1 FAIL_REGEX ": T|: F")
add_repl_test(limit_effect-max_fixpoint_steps_giveup_is_an_error
	"sat always o1[t] = o1[t-2]"
	"gave up before reaching a result" NO_FAIL_REGEX NO_TRACE
	FLAGS --max-fixpoint-steps 1)

# The verdict memo is keyed on the formula; a budget change between two
# queries must drop it. With the cap raised back to unlimited the same
# spec, asked again in the same session, must be decided (`: T`) instead
# of answered from the first query's give-up.
add_repl_test(limit_effect-max_fixpoint_steps_memo_dropped_on_change
	"set max-fixpoint-steps 1. sat always o1[t] = o1[t-2]. set max-fixpoint-steps 0. sat always o1[t] = o1[t-2]"
	": T" NO_FAIL_REGEX NO_TRACE)

# This workload needs a handful of steps, so it completes under the
# shipped cap of 500 without ever reaching it.
add_repl_test(limit_effect-max_fixpoint_steps_default_completes
	"sat always o1[t] = o1[t-2]"
	": T" NO_TRACE FAIL_REGEX "exceeded")
add_repl_test(limit_effect-max_fixpoint_steps_cli_zero_unlimited
	"get max-fixpoint-steps"
	"max-fixpoint-steps: *0" NO_FAIL_REGEX NO_TRACE
	FLAGS --max-fixpoint-steps 0)

# The same cap reached through the REPL `set` instead of the CLI flag.
add_repl_test(limit_effect-max_fixpoint_steps_via_set
	"set max-fixpoint-steps 1. sat always o1[t] = o1[t-2]"
	"find_fixpoint_phi: exceeded 1 steps" NO_FAIL_REGEX NO_TRACE)

# Definition expansion, recurrence enumeration and rewriting have no step cap:
# they end with their result, with an error that blames the definitions, or
# at the time or memory limit of the command. --max-def-passes,
# --max-enum-steps, --max-probe-steps and --max-rewrite-rounds are still
# accepted and bound nothing.

# Definition expansion: g2 needs two passes. --max-def-passes 1 used to stop
# it after one with "did not settle within the pass cap". The answer is y
# (y'' folds to y), the whole line.
add_repl_test(limit_effect-max_def_passes_no_cap
	"h2(x):sbf := x'. g2(x):sbf := h2(h2(x)). n g2(y:sbf)"
	"%1: y[\r\n]" NO_TRACE FAIL_REGEX "pass cap|[Ee]rror"
	FLAGS --max-def-passes 1)

# Rewriting to a fixpoint: the same expansion takes several rounds of the
# rules. --max-rewrite-rounds 1 used to stop it after one with "did not reach
# a fixpoint after 1 rounds".
add_repl_test(limit_effect-max_rewrite_rounds_no_cap
	"h2(x):sbf := x'. g2(x):sbf := h2(h2(x)). n g2(y:sbf)"
	"%1: y[\r\n]" NO_TRACE FAIL_REGEX "fixpoint after|[Ee]rror"
	FLAGS --max-rewrite-rounds 1)

# Fixed-point enumeration: the recurrence settles at its second step.
# --max-enum-steps 1 used to give up after one.
add_repl_test(limit_effect-max_enum_steps_no_cap
	"g[n](x) := g[n-1](x) || x = 0. g[0](x) := F. normalize g(y)"
	"%1: y = 0[\r\n]" NO_TRACE FAIL_REGEX "enumeration steps|[Ee]rror"
	FLAGS --max-enum-steps 1)

# The values of this recurrence come back after 16 steps. With fallback last
# the call answers the 16th value, y+15, which only the whole enumeration
# reaches; --max-enum-steps 2 used to give up after two steps.
add_repl_test(limit_effect-max_enum_steps_long_recurrence_last_value
	"f[n](x:bv[4]) := f[n-1](x) + 1. f[0](x:bv[4]) := x. n f(y:bv[4]) fallback last"
	"%1: y\\+1\\+1\\+1\\+1\\+1\\+1\\+1\\+1\\+1\\+1\\+1\\+1\\+1\\+1\\+1[\r\n]"
	NO_TRACE FAIL_REGEX "enumeration steps|[Ee]rror"
	FLAGS --max-enum-steps 2)

# A recurrence whose values come back after 16 steps is decided with no
# option set: the call loops, so it takes its fallback 0.
add_repl_test(limit_effect-long_recurrence_decided
	"f[n](x:bv[4]) := f[n-1](x) + 1. f[0](x:bv[4]) := x. n f(y:bv[4]) = 0"
	"%1: T" NO_TRACE)

# One whose values change at every step for 2^16 steps runs until the time
# limit of the command, and the answer names that limit.
add_repl_test(limit_effect-long_recurrence_time_limit
	"f[n](x:bv[16]) := f[n-1](x) + 1. f[0](x:bv[16]) := x. n f(y:bv[16]) = 0"
	"time limit reached" NO_TRACE FAIL_REGEX "%1: "
	FLAGS --time-limit 1)

# The same with --max-enum-steps 2, and a definition that keeps growing with
# --max-def-passes 1 and --max-rewrite-rounds 1: the options stop nothing, and
# the time limit of the command ends the work. They used to end it at once
# with the error of their cap.
add_repl_test(limit_effect-long_recurrence_time_limit_max_enum_steps
	"f[n](x:bv[16]) := f[n-1](x) + 1. f[0](x:bv[16]) := x. n f(y:bv[16]) = 0"
	"time limit reached" NO_TRACE FAIL_REGEX "%1: |enumeration steps"
	FLAGS --time-limit 1 --max-enum-steps 2)
add_repl_test(limit_effect-growing_definition_time_limit_caps_set
	"g(x) := g(x) & x. n g(y)"
	"time limit reached" NO_TRACE FAIL_REGEX "%1: |pass cap|fixpoint after"
	FLAGS --time-limit 1 --max-def-passes 1 --max-rewrite-rounds 1)

# The help of each of the four options says it has no effect.
foreach(_opt max-def-passes max-enum-steps max-probe-steps max-rewrite-rounds)
	add_repl_test(limit_effect-help_${_opt}_no_effect "help set"
		"${_opt}[^\n]*no effect [(]time-limit and memory-limit bound the work[)]"
		NO_TRACE)
endforeach()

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

# A fixpoint cap gives no verdict, and its message names the option as the
# REPL spells it.
add_repl_test(limit_effect-max_fixpoint_steps_message
	"set max-fixpoint-steps 1. sat always o1[t]:bv[2] > o1[t-1]:bv[2]"
	"exceeded 1 steps without reaching a fixpoint.*set max-fixpoint-steps"
	FAIL_REGEX "fixpointsteps|: [TF]\n" NO_TRACE REQUIRES bv)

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
foreach(_case "T|sat o1[t] = 0" "F|sat o1[t] = 0 && o1[t] = 1")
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
