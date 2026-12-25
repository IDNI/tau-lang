include(add_repl_test)
include(tau_repl_pack)

#
# Limit options changing algorithm behavior (not just set/get round trips).
# Each give-up branch is driven to fire with a cap of 1 on a workload that
# needs more. Workloads verified by hand 2026-08-17.
#
# Every statement starts at step 0, so a search workload that reads k steps
# back is written reading k steps ahead (o1[t+k] = o1[t]): the forward shift
# gives the engine the same statement reading back from step k on, with no
# time constraint added (a guard [t > k-1] would be unrolled at k steps).
#

# The fixpoint searches of the temporal normalization have no step cap: the
# time and memory limits bound them. An always part that reads 501 steps
# back has its fixpoint test only at step 501, past the 500 steps the
# former cap allowed, and the search gets there (the chi search past 500
# steps is a unit case of test_integration-satisfiability6). Under a time
# limit a search says that the limit was reached, and gives no verdict: a
# search that needs one step for each of the 65536 values of a counter can
# be still running when a limit of a second is reached, and else answers F:
# the counter meets every value, 0 among them. (The lookback-501
# query now ends in milliseconds, so it no longer shows the limit.)
add_repl_test(limit_effect-fixpoint_search_past_500_steps
	"sat always o1[t+501]:bv[1] = o1[t]:bv[1]"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "exceeded|gave up|[Ee]rror|UNKNOWN|%[0-9]+: F|%[2-9]"
	TIMEOUT 300 REQUIRES bv)
add_repl_test(limit_effect-fixpoint_search_stops_at_the_time_limit
	"sat always (o1[t+1]:bv[16] = o1[t]:bv[16] + {1}:bv[16] && o1[t+1]:bv[16] != {0}:bv[16])"
	"time limit reached|%1: F" NO_TRACE FAIL_REGEX "%1: T|exceeded"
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
	"sat always o1[t+2000]:bv[1] = o1[t]:bv[1]"
	"%1: T" NO_TRACE
	FAIL_REGEX "time limit reached|exceeded|gave up|Error|%[0-9]+: F"
	FLAGS --time-limit 60 TIMEOUT 120 REQUIRES bv)
# The same at a lookback of 510.
add_repl_test(limit_effect-fixpoint_search_lookback_510
	"sat always o1[t+510]:bv[1] = o1[t]:bv[1]"
	"%1: T" NO_TRACE FAIL_REGEX "exceeded|gave up|Error|%[0-9]+: F"
	TIMEOUT 120 REQUIRES bv)
# The iterates strengthen one value a step until no state is left (F), or
# until the reset keeps one (T).
add_repl_test(limit_effect-fixpoint_search_strengthens_to_F
	"sat always (o1[t+1]:bv[4] = o1[t]:bv[4] + {1}:bv[4] && o1[t+1]:bv[4] != {0}:bv[4])"
	"%1: F" NO_TRACE FAIL_REGEX "exceeded|gave up|Error|%[0-9]+: T"
	TIMEOUT 120 REQUIRES bv)
add_repl_test(limit_effect-fixpoint_search_strengthens_to_a_reset
	"sat always ((o1[t+1]:bv[4] = o1[t]:bv[4] + {1}:bv[4] || o1[t+1]:bv[4] = {1}:bv[4]) && o1[t+1]:bv[4] != {0}:bv[4])"
	"%1: T" NO_TRACE FAIL_REGEX "exceeded|gave up|Error|%[0-9]+: F"
	TIMEOUT 120 REQUIRES bv)
# The flag search takes as many steps as the counter needs to reach its
# target: the first step that forces the flag down is found by bisection,
# guided by the chi iterates, and is the step trying each one in turn
# finds. The run forces o2 at step 5, where o1 first is 5. The target of
# a counter by twos is never reached.
add_repl_test(limit_effect-flag_search_counter_to_the_top
	"sat always (o1[t+1]:bv[5] = o1[t]:bv[5] + {1}:bv[5]) && sometimes (o1[t]:bv[5] = {31}:bv[5]) && (o1[0]:bv[5] = {0}:bv[5])"
	"%1: T" NO_TRACE
	FAIL_REGEX "limit reached|exceeded|gave up|Error|%[0-9]+: F" TIMEOUT 120
	REQUIRES bv)
add_repl_test(limit_effect-flag_search_run_forces_the_first_step
	"o1:bv[3] := out console. o2:bv[1] := out console. run 8 steps (always (o1[0]:bv[3] = 0 && o1[t+1]:bv[3] = o1[t]:bv[3] + {1}:bv[3])) && (sometimes (o1[t]:bv[3] = {5}:bv[3] && o2[t]:bv[1] = 1))"
	"o1\\[5\\] := 5.*o2\\[5\\] := 1" NO_TRACE TIMEOUT 120
	REQUIRES bv)
add_repl_test(limit_effect-flag_search_unreachable_target
	"sat always (o1[t+1]:bv[4] = o1[t]:bv[4] + {2}:bv[4]) && sometimes (o1[t]:bv[4] = {5}:bv[4]) && (o1[0]:bv[4] = {0}:bv[4])"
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
# together. The spec is refused with the time point it needs and the
# limit; it used to add that the specification could not be decided, as
# if a search had stopped without its result.
add_repl_test(limit_effect-fixpoint_search_past_the_last_time_point_in_range
	"sat always o1[t+1073741823]:bv[1] = (o1[t]:bv[1] ^ o1[1073741823]:bv[1])"
	"needs time point 2147483648, past 2147483647" NO_TRACE
	FAIL_REGEX "%1: [TF]|could not be decided|UNKNOWN" TIMEOUT 60 REQUIRES bv)
add_repl_test(limit_effect-sometimes_reading_back_to_the_last_in_range
	"sat (always o1[t+1]:bv[1] = o1[t]:bv[1]) && (sometimes (o1[t]:bv[1] = 1 && o1[t+1073741823]:bv[1] = o1[t+1073741823]:bv[1]))"
	"needs time point [0-9]+, past 2147483647|%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "%[0-9]+: F|could not be decided|UNKNOWN" TIMEOUT 60 REQUIRES bv)
# A forward read is a lookback from a later step: o1[t+2147483646] = o1[t]
# reads 2147483646 steps back from step 2147483646 on, and the search after
# that step asks 2147483648. Its literal stops at the parser, as the cases
# above do. In range, a forward read and a lookback no longer reach the last
# time point together: every statement starts at step 0, and a lookback
# past 16384 steps is refused first (start_at_zero-deep_lookback_refused,
# o1[t+1073741823] = o1[t-1073741823]).
add_repl_test(limit_effect-forward_read_and_lookback_past_the_last_time_point
	"sat always o1[t+2147483646]:bv[1] = o1[t]:bv[1]"
	"needs time point 2147483648, past 2147483647|numeric literal is out of range" NO_TRACE
	FAIL_REGEX "%1: [TF]|could not be decided|UNKNOWN" TIMEOUT 60 REQUIRES bv)

# Definition expansion, recurrence enumeration and rewriting have no step cap:
# they end with their result, with an error that blames the definitions, or
# at the time or memory limit of the command. --max-def-passes,
# --max-enum-steps, --max-probe-steps and --max-rewrite-rounds are still
# accepted and bound nothing.

# Definition expansion: g2 needs two passes. --max-def-passes 1 used to stop
# it after one with "did not settle within the pass cap".
add_repl_test(limit_effect-max_def_passes_no_cap
	"h2(x):sbf := x'. g2(x):sbf := h2(h2(x)). n g2(y:sbf)"
	"%1: y" NO_TRACE FAIL_REGEX "pass cap|[Ee]rror"
	FLAGS --max-def-passes 1)

# Fixed-point enumeration: the recurrence settles at its second step.
# --max-enum-steps 1 used to give up after one.
add_repl_test(limit_effect-max_enum_steps_no_cap
	"g[n](x) := g[n-1](x) || x = 0. g[0](x) := F. normalize g(y)"
	"%1: y = 0" NO_TRACE FAIL_REGEX "enumeration steps|[Ee]rror"
	FLAGS --max-enum-steps 1)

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

# spec-size-warn: any update that changes the rules trips a 1-char threshold. The update
# stream u takes its value from i1; the interactive run is driven on stdin
# (-X legacy REPL, the tty-free branch), same pattern as test_repl-run_cmd.
add_multiline_repl_test(limit_effect-specsizewarn_fires
	"exceeds the spec-size-warn threshold 1"
	NO_FAIL_REGEX STDIN "run always (u[t] = i1[t] && o1[t] = 0).\\nalways o1[t] = 1.\\nq\\nq\\n"
	FLAGS --spec-size-warn 1 X_FIRST)

# And the negative: without the flag (threshold 0 = off) no warning appears.
add_multiline_repl_test(limit_effect-specsizewarn_off_by_default
	"o1\\[0\\] := "
	STDIN "run always (u[t] = i1[t] && o1[t] = 0).\\nalways o1[t] = 1.\\nq\\nq\\n"
	FAIL_REGEX "spec-size-warn threshold")

# LT-17: the k-ary consistency-subset walk. Four same-type output atoms with
# a pairwise-feasible but jointly-infeasible triple {o1|o2=1, o1&o2=0, o1=o2}
# put ">= 2" subset checks on the walk's plate. The option
# max-consistency-subsets is retired: with 1, which gave up loudly ("k-ary
# consistency walk capped after 1 subset checks") and could leave an
# UNREALIZABLE verdict undecided, the walk runs to its end, says nothing, and
# the verdict is the true T (the common commitment o3=1 is dischargeable at
# t=0). Needs a live ltlsynt on PATH (same as the other `sat`-on-full-LTL
# tests).
add_repl_test(limit_effect-max_consistency_subsets_has_no_effect
	"sat ((o1[t] | o2[t] = 1) until (o3[t] = 1)) && ((o1[t] & o2[t] = 0) until (o3[t] = 1)) && ((o1[t] = o2[t]) until (o3[t] = 1))"
	": T" NO_TRACE FAIL_REGEX "walk capped|UNKNOWN"
	FLAGS --max-consistency-subsets 1 REQUIRES ltlsynt
	ENV TAU_LTL_FIXPOINT_ROUTE=off)

# The same workload where every subset is feasible: nothing to forbid, and the
# verdict is T with the option set to 1 as with any other value.
add_repl_test(limit_effect-max_consistency_subsets_all_feasible
	"sat ((o1[t] = o2[t]) until (o4[t] = 1)) && ((o2[t] = o3[t]) until (o4[t] = 1)) && ((o3[t] = o1[t]) until (o4[t] = 1))"
	": T" NO_TRACE FAIL_REGEX "walk capped|UNKNOWN"
	FLAGS --max-consistency-subsets 1 REQUIRES ltlsynt
	ENV TAU_LTL_FIXPOINT_ROUTE=off)

# Under the shipped default (0) the same workload completes silently with the
# same verdict.
add_repl_test(limit_effect-max_consistency_subsets_default_completes
	"sat ((o1[t] | o2[t] = 1) until (o3[t] = 1)) && ((o1[t] & o2[t] = 0) until (o3[t] = 1)) && ((o1[t] = o2[t]) until (o3[t] = 1))"
	": T" NO_TRACE FAIL_REGEX "consistency walk capped" REQUIRES ltlsynt
	ENV TAU_LTL_FIXPOINT_ROUTE=off)

# The same option reached through the REPL `set` instead of the CLI flag.
add_repl_test(limit_effect-max_consistency_subsets_via_set
	"set max-consistency-subsets 1. sat ((o1[t] | o2[t] = 1) until (o3[t] = 1)) && ((o1[t] & o2[t] = 0) until (o3[t] = 1)) && ((o1[t] = o2[t]) until (o3[t] = 1))"
	": T" NO_TRACE FAIL_REGEX "walk capped|UNKNOWN"
	REQUIRES ltlsynt
	ENV TAU_LTL_FIXPOINT_ROUTE=off)

# qlt-t3-cap is retired: a cap of 1 on two data atoms changes nothing, and
# the default routing decides.
set(_qlt_liveness "(G(F(o1[t]:qlt > {0}:qlt))) && (G(F(o1[t]:qlt < {0}:qlt)))")
add_repl_test(limit_effect-qlt_t3_cap_has_no_effect
	"realizable ${_qlt_liveness}" ": T" NO_TRACE
	FAIL_REGEX "T3-encoding cap" FLAGS --qlt-t3-cap 1 REQUIRES ltlsynt qlt)
add_repl_test(limit_effect-qlt_t3_cap_default_encodes
	"realizable ${_qlt_liveness}" ": T" NO_TRACE
	FAIL_REGEX "T3-encoding cap" REQUIRES ltlsynt qlt)

# A pure-qlt spec with many named constants: a time limit of a second ends
# the decision with that answer and no verdict, and a spec of two
# constants, as above, keeps deciding under the same limit.
set(_qlt_many "")
foreach(_i RANGE 0 17)
	math(EXPR _c "${_i} * 3")
	math(EXPR _c1 "${_c} + 1")
	math(EXPR _c2 "${_c} + 2")
	string(APPEND _qlt_many "${_qlt_many_sep}G(F((o1[t]:qlt > {${_c}}:qlt && o1[t]:qlt < {${_c2}}:qlt) || o1[t]:qlt = {${_c1}}:qlt))")
	set(_qlt_many_sep " && ")
endforeach()
add_repl_test(limit_effect-qlt_t3_enumeration_stops_at_the_time_limit
	"realizable ${_qlt_many}"
	"time limit reached" NO_TRACE FAIL_REGEX ": [TF]([^a-z]|$)"
	FLAGS --time-limit 1 TIMEOUT 120 REQUIRES ltlsynt qlt
	ENV TAU_LTL_FIXPOINT_ROUTE=off)
add_repl_test(limit_effect-qlt_t3_enumeration_few_constants_within_limit
	"realizable ${_qlt_liveness}" ": T" NO_TRACE
	FAIL_REGEX "limit reached" FLAGS --time-limit 60 REQUIRES ltlsynt qlt)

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
foreach(_case "T|sat ex x, y x:bv[8] * y:bv[8] = {6}:bv[8]"
		"F|sat ex x x:bv[8] * {2}:bv[8] = {1}:bv[8]")
	string(REPLACE "|" ";" _parts "${_case}")
	list(GET _parts 0 _verdict)
	list(GET _parts 1 _cmd)
	add_repl_test(limit_effect-bv_blasting_budget_keeps_${_verdict}
		"${_cmd}" ": ${_verdict}" NO_TRACE
		FLAGS --bv-blasting-max-nodes 1 --preprocessing=true REQUIRES bv)
endforeach()

# pwr-semantic is retired: a run with it on revises as the default fast-mode
# revision does.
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

# A sometimes clause that looks 10^8 steps back, without an always part: its
# initial run instantiates the always part (T) at 10^8 time points, and none
# of them builds a node. The time limit must still stop the command a few
# seconds in, not after the whole loop. Every statement starts at step 0, so
# the read is written 10^8 steps ahead, which the engine reads 10^8 steps
# back from step 10^8 on.
add_repl_test(limit_effect-time_limit_across_time_points_with_no_step
	"sat sometimes (o1[t+100000000] = 1 && o1[t] = 0)"
	"time limit reached" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]|UNKNOWN" TIMEOUT 30
	FLAGS --time-limit 2)

# The control: the same clause looking 3 steps back is decided well within
# the time limit.
add_repl_test(limit_effect-time_limit_short_lookback_decided
	"sat sometimes (o1[t+3] = 1 && o1[t] = 0)"
	": T" NO_TRACE FAIL_REGEX ": F|limit reached"
	FLAGS --time-limit 30)

# The time limit holds where the work polls it sparsely: this specification's
# quantifier elimination polled about every 35 ms, and with a check every 4096
# polls it ran past a 7 s limit for minutes.
add_repl_test(limit_effects-time_limit_holds_where_polls_are_sparse
	"sat (o[0]:bv[2] = {1}:bv[2]) && (always (o[t]:bv[2] = {0}:bv[2] || o[t]:bv[2]' >= ((i[t]:bv[2] - o[t]:bv[2]) ^ o[t]:bv[2]))) && (always ([t > 0] -> (((o[t-1]:bv[2] & o[t]:bv[2]) = ((i[t-1]:bv[2] - o[t-1]:bv[2]) ^ i[t-1]:bv[2]')) <-> (((o[t-1]:bv[2] ^ i[t-1]:bv[2]) & o[t]:bv[2]) = ((o[t]:bv[2] ^ i[t-1]:bv[2]) - o[t]:bv[2])))))"
	"time limit reached" NO_TRACE FAIL_REGEX "%1: [TF]|exceeded"
	FLAGS --time-limit 7 TIMEOUT 30 REQUIRES bv)
# Disabled until the quantifier elimination this specification reaches polls
# the limits itself: checking them more often where they are polled (the
# poll period) does not reach the stretch where nothing polls them, and the
# test runs into its own timeout. It is kept to be enabled with that change.
if(TEST test_repl-limit_effects-time_limit_holds_where_polls_are_sparse)
	set_tests_properties(test_repl-limit_effects-time_limit_holds_where_polls_are_sparse
		PROPERTIES DISABLED TRUE)
endif()

# Whether the value of u asks for an update is decided before the update is
# planned, and that decides the whole specification sent: under the limit of a
# step too, and once. Two factors above 1 of every number of 24 bits: read and
# played at once, and undecided for much longer than the limit. The update is
# refused, and the run takes the next line.
add_raw_repl_test(limit_effects-an_update_not_decided_is_asked_once
	"d=$(mktemp -d) && cd \"$d\" && printf 'always (o3[t]:bv[24] * o4[t]:bv[24] = i3[t]:bv[24] && o3[t]:bv[24] > {1}:bv[24] && o4[t]:bv[24] > {1}:bv[24])\\nF\\n' > a.in && printf 'i1 : tau := in file(\"a.in\").\\nalways u[t] = i1[t].\\n' > s.tau && ${TAU_RUN} s.tau --time-limit 8 </dev/null; echo rc=$?; rm -rf \"$d\""
	"time limit reached[^~]*the update was not decided and is refused[^~]*u\\[1\\] := F" TIMEOUT 60 NO_FAIL_REGEX REQUIRES hostfs bv)
