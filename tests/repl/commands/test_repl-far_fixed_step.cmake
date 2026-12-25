#
# A fixed step far from step 0: a numeral such as [t > 100000] or a fixed
# position such as o2[100000]. The check of the always part runs the
# continuation from the first step up to one past the last fixed step, and
# the time constraint gets one initial condition for each step up to its
# numeral. Such a command takes long, but it gives the right answer or stops
# at the user's limit; it never crashes and never answers wrongly. The gap
# up to the far step is not shortened: a parity over the steps in between
# decides the answer (the odd and even controls below).
#

include(add_repl_test)

# Crashes, assertions and UNKNOWN fail a case besides the given words.
set(_far_crash "ssertion|terminate called|Segmentation|Aborted|dumped|UNKNOWN")

# The commands of the report crashed or ran for minutes without a limit.
# With a short time limit they stop at it (or answer, on a machine fast
# enough), and the run plays no wrong step.
add_repl_test(far_fixed_step-time_constraint_run
	"run 2 steps G([t > 100000] -> o1[t]:bv[1] = 1) && o2[100000]:bv[1] = 1."
	"time limit reached|o2\\[1\\] :="
	NO_TRACE FLAGS --time-limit 2
	FAIL_REGEX "no solution|unsat|${_far_crash}"
	TIMEOUT 120 REQUIRES bv)
add_repl_test(far_fixed_step-this_stream_run
	"run 2 steps o2[100000]:bv[1] = 1 && G(o4[t]:bv[1] = 1 <-> this[t] = 0)."
	"time limit reached|o4\\[1\\] :="
	NO_TRACE FLAGS --time-limit 2
	FAIL_REGEX "no solution|unsat|${_far_crash}"
	TIMEOUT 120 REQUIRES bv)

# A body that reads its own step alone starts at once, however far its time
# constraint: the steps next to the numeral decide whether it can be kept. A
# time limit of a run that writes out every step up to the numeral is reached.
function(far_run _name _spec _regex)
	add_repl_test(far_fixed_step-run_${_name} "run ${_spec}" "${_regex}"
		NO_TRACE FLAGS --time-limit 20
		FAIL_REGEX "time limit|${_far_crash}" TIMEOUT 120 ${ARGN})
endfunction()
far_run(own_step "2 steps G([t > 100000] -> o1[t]:bv[1] = 1)"
	"o1\\[1\\] := 0" REQUIRES bv)
far_run(own_step_input
	"2 steps G(([t > 100000] -> o1[t]:sbf = i1[t]:sbf) && ([t <= 100000] -> o1[t]:sbf = 1))"
	"o1\\[1\\] := 1")
far_run(own_step_two_guards
	"6 steps G(([t > 2] -> o1[t]:bv[1] = 1) && ([t <= 2] -> o1[t]:bv[1] = 0))"
	"o1\\[2\\] := 0.*o1\\[3\\] := (1|{ 1 }).*o1\\[5\\] := (1|{ 1 })" REQUIRES bv)
# Refuted at the numeral, at the step after it, and only there.
far_run(own_step_refuted_at
	"2 steps G(([t >= 100000] -> o1[t]:bv[1] = 1) && ([t = 100000] -> o1[t]:bv[1] = 0))"
	"unsat" REQUIRES bv)
far_run(own_step_refuted_after
	"2 steps G(([t > 100000] -> o1[t]:bv[1] = 1) && ([t = 100001] -> o1[t]:bv[1] = 0))"
	"unsat" REQUIRES bv)
far_run(own_step_kept_before
	"2 steps G(([t > 100000] -> o1[t]:bv[1] = 1) && ([t = 100000] -> o1[t]:bv[1] = 0))"
	"o1\\[1\\] := 0" REQUIRES bv)
# The input at step 100000 can be 0.
far_run(own_step_input_refuted "2 steps G([t = 100000] -> i1[t]:bv[1] = 1)"
	"unsat|unrealizable" REQUIRES bv)
# A constant that only the far step fixes.
far_run(own_step_constant
	"2 steps G(([t < 2] -> o1[t]:bv[2] = <:c>) && ([t = 100000] -> <:c>:bv[2] = {2}:bv[2]))"
	"<:c>:bv\\[2\\] := { 2 }:bv\\[2\\].*o1\\[1\\] := 2" REQUIRES bv)
# A fixed position binds its own step only: 0 at step 0 is kept, and at a
# step after the numeral it is not.
far_run(own_step_fixed
	"2 steps G(o1[0]:bv[1] = 0 && ([t > 100000] -> o1[t]:bv[1] = 1))"
	"o1\\[1\\] := 0" REQUIRES bv)
far_run(own_step_fixed_refuted
	"2 steps G(o1[100005]:bv[1] = 0 && ([t > 100000] -> o1[t]:bv[1] = 1))"
	"unsat" REQUIRES bv)

# So does one that reads the step before, with an input too: its steps are
# walked backward from the numeral, and a stretch that repeats is jumped.
far_run(read_back "2 steps G([t > 100000] -> o1[t]:bv[1] = o1[t-1]:bv[1])"
	"o1\\[1\\] := " REQUIRES bv)
far_run(read_back_input
	"2 steps G([t > 100000] -> o1[t]:bv[1] = i1[t-1]:bv[1])"
	"o1\\[1\\] := " REQUIRES bv)
far_run(read_back_state_and_input
	"2 steps G([t > 100000] -> o1[t]:bv[1] = (o1[t-1]:bv[1] | i1[t]:bv[1]))"
	"o1\\[1\\] := " REQUIRES bv)

# o1 alternates from o1[0] = 0, so it is 1 at every odd step: the spec is
# unsat for an odd fixed step and sat for an even one. A shortened gap would
# lose the parity. The far cases below are decided by the backward walk of
# the verdict (satisfiability.tmpl.h): they get no time limit, and reaching
# one fails them.
add_repl_test(far_fixed_step-parity_odd
	"sat o1[0]:sbf = 0 && G(([t > 0] -> o1[t]:sbf = o1[t-1]:sbf') && ([t = 11] -> o1[t]:sbf = 0))"
	"%1: F[\r\n]" NO_TRACE FAIL_REGEX "%1: T|${_far_crash}")
add_repl_test(far_fixed_step-parity_even
	"sat o1[0]:sbf = 0 && G(([t > 0] -> o1[t]:sbf = o1[t-1]:sbf') && ([t = 10] -> o1[t]:sbf = 0))"
	"%1: T[\r\n]" NO_TRACE FAIL_REGEX "%1: F|${_far_crash}")

# The output copies the previous input, and at step 41 (not a power of two) it
# must be 0. That is unsatisfiable because the input at step 40 is universally
# quantified and can be 1, so the answer is F. This checks the input
# quantification at a step that is not a power of two.
add_repl_test(far_fixed_step-parity_odd_past_the_last_check
	"sat G(([t > 0] -> o1[t]:sbf = i1[t-1]:sbf) && ([t = 41] -> o1[t]:sbf = 0))"
	"%1: F[\r\n]" NO_TRACE FAIL_REGEX "%1: T|${_far_crash}"
	TIMEOUT 600)
add_repl_test(far_fixed_step-parity_even_past_the_last_check
	"sat o1[0]:sbf = 0 && G(([t > 0] -> o1[t]:sbf = o1[t-1]:sbf') && ([t = 40] -> o1[t]:sbf = 0))"
	"%1: T[\r\n]" NO_TRACE FAIL_REGEX "%1: F|${_far_crash}"
	FLAGS --ltl-self-check-steps 0 TIMEOUT 120)

# ---------------------------------------------------------------------------
# The verdict of a far fixed step (the backward walk of continuation_use::
# verdict). Each row answers within its TIMEOUT, with no time limit; the
# answers are worked out by hand from the semantics of a clause asked from
# its deepest lookback (README "Lookback initialization"). A T is checked by
# running the program `run` builds, which is built step by step as before and
# is as slow as before for a far step, so every row that expects T turns that
# check off; an F is not checked.
set(_far_fail "limit reached|${_far_crash}")
set(_far_t "--ltl-self-check-steps" "0")

function(far_sat name cmd verdict)
	if(verdict STREQUAL "T")
		set(_other "F")
		set(_flags FLAGS ${_far_t})
	else()
		set(_other "T")
		set(_flags "")
	endif()
	add_repl_test(far_fixed_step-${name} "${cmd}" "%1: ${verdict}[\r\n]"
		NO_TRACE ${_flags} FAIL_REGEX "%1: ${_other}|${_far_fail}"
		TIMEOUT 120 ${ARGN})
endfunction()

# An eventuality with no history changes its one-step game only at
# clock boundaries. A single equality can be its only winning step.
far_sat(clock_only_after "sat F [t > 1000000]" T ENV TAU_TIME_LIMIT=5)
far_sat(clock_only_before "sat F [t <= 1000000]" T ENV TAU_TIME_LIMIT=5)
far_sat(clock_only_no_step "sat F ([t < 1000000] && [t >= 1000000])" F ENV TAU_TIME_LIMIT=5)
far_sat(clock_only_single_step
	"sat F ([1000000 <= t] && [t < 1000001] && o1[t]:sbf = i1[t]:sbf)" T ENV TAU_TIME_LIMIT=5)
far_sat(clock_only_input_can_refuse
	"sat F (([t < 1000000] && i1[t]:sbf = 0) || ([t >= 1000000] && i1[t]:sbf = 1))" F ENV TAU_TIME_LIMIT=5)
far_sat(clock_only_input_at_boundary
	"sat F (([t < 1000000] && i1[t]:sbf = 0) || ([t >= 999999] && i1[t]:sbf != 0))" T ENV TAU_TIME_LIMIT=5)
# A singleton time guard is a fixed copy. Keep the normal self-check
# active: compiling the guard as 20000 nested X operators crashed the
# strategy builder even after the decision itself succeeded.
# The selected step can be absent from the text, and no particular
# clock can be assumed to be the tightest one. Check the actual strategy.
function(far_copy name formula)
	add_repl_test(far_fixed_step-clock_copy_${name}
		"sat ${formula}" "%1: T[\r\n]"
		NO_TRACE FLAGS --time-limit 15 --ltl-self-check-steps 64
		FAIL_REGEX "${_far_fail}|Tau contradicts|not checked|no strategy"
		REQUIRES sbf ltlsynt TIMEOUT 60)
endfunction()
far_copy(self_check "F ([t = 20000] && o1[t]:sbf = i1[t]:sbf)")
far_copy(reversed_bounds "F ([20000 <= t] && i1[t]:sbf = o1[t]:sbf && [20000 >= t])")
far_copy(strict "F ([t > 19999] && [t < 20001] && o1[t]:sbf = i1[t]:sbf)")
far_copy(redundant "F ([t = 20000] && [t < 20010] && o1[t]:sbf = i1[t]:sbf)")
far_copy(mixed "F ([20001 > t] && [20000 <= t] && i1[t]:sbf = o1[t]:sbf)")
far_copy(large "F ([t = 1073741823] && o1[t]:sbf = i1[t]:sbf)")
far_copy(absolute "G (o1[1073741823]:sbf = i1[1073741823]:sbf)")
# An output at k must not be allowed to copy a later input.
far_sat(absolute_input_later
	"sat G (o1[1000000000]:sbf = i1[1000000001]:sbf)" F ENV TAU_TIME_LIMIT=15)
# [t > 100000] fixes o1 from 100001 on, o2[100000] one step: nothing clashes.
far_sat(time_constraint_sat
	"sat G([t > 100000] -> o1[t]:bv[1] = 1) && o2[100000]:bv[1] = 1" T REQUIRES bv)
# o4 follows the input this[t]; o2[100000] is free to be 1.
far_sat(this_stream_sat
	"sat o2[100000]:bv[1] = 1 && G(o4[t]:bv[1] = 1 <-> this[t] = 0)" T REQUIRES bv)
# o1 is 0 at every step, 100000 among them.
far_sat(contradiction_far
	"sat always (o1[t]:bv[1] = 0 && o1[100000]:bv[1] = 1)" F REQUIRES bv)
far_sat(parity_far_odd
	"sat o1[0]:sbf = 0 && G(([t > 0] -> o1[t]:sbf = o1[t-1]:sbf') && ([t = 100001] -> o1[t]:sbf = 0))" F)
far_sat(parity_far_even
	"sat o1[0]:sbf = 0 && G(([t > 0] -> o1[t]:sbf = o1[t-1]:sbf') && ([t = 100000] -> o1[t]:sbf = 0))" T)
# (o1, o2, o3) rotates from (0, 1, 1): o1 is 0 exactly at the multiples of 3.
set(_period3 "o1[0]:sbf = 0 && o2[0]:sbf = 1 && o3[0]:sbf = 1 && G(([t > 0] -> (o1[t]:sbf = o2[t-1]:sbf && o2[t]:sbf = o3[t-1]:sbf && o3[t]:sbf = o1[t-1]:sbf)) && ([t = NUM] -> o1[t]:sbf = 0))")
foreach(_c_v "99999;0;T" "100000;1;F" "100001;2;F")
	list(GET _c_v 0 _c)
	list(GET _c_v 1 _r)
	list(GET _c_v 2 _v)
	string(REPLACE "NUM" "${_c}" _spec "${_period3}")
	far_sat(period3_${_r} "sat ${_spec}" ${_v})
endforeach()
# The guard starts the read at 3: o1[3k] is o1[0] complemented k times, o1[1]
# and o1[2] are free. 100002 = 3 * 33334, 100005 = 3 * 33335, 100003 = 3k + 1.
set(_lookback3 "o1[0]:sbf = 0 && G(([t > 2] -> o1[t]:sbf = o1[t-3]:sbf') && ([t = NUM] -> o1[t]:sbf = 0))")
foreach(_c_v "100002;even;T" "100005;odd;F" "100003;free;T")
	list(GET _c_v 0 _c)
	list(GET _c_v 1 _r)
	list(GET _c_v 2 _v)
	string(REPLACE "NUM" "${_c}" _spec "${_lookback3}")
	far_sat(lookback3_${_r} "sat ${_spec}" ${_v})
endforeach()
# A window of 41 steps: o1[40k] is o1[0] complemented k times.
far_sat(wide_window_even
	"sat o1[0]:sbf = 0 && G(([t > 39] -> o1[t]:sbf = o1[t-40]:sbf') && ([t = 4000] -> o1[t]:sbf = 0))" T)
far_sat(wide_window_odd
	"sat o1[0]:sbf = 0 && G(([t > 39] -> o1[t]:sbf = o1[t-40]:sbf') && ([t = 4040] -> o1[t]:sbf = 0))" F)
# o1 is t mod 2.
far_sat(two_far_fixed_ok
	"sat o1[0]:sbf = 0 && G([t > 0] -> o1[t]:sbf = o1[t-1]:sbf') && o1[100000]:sbf = 0 && o1[200001]:sbf = 1" T)
far_sat(two_far_fixed_bad
	"sat o1[0]:sbf = 0 && G([t > 0] -> o1[t]:sbf = o1[t-1]:sbf') && o1[100000]:sbf = 0 && o1[200001]:sbf = 0" F)
# o2 copies o1 after 150000, and o1 is t mod 2.
far_sat(fixed_and_constraint_even
	"sat o1[0]:sbf = 0 && G(([t > 0] -> o1[t]:sbf = o1[t-1]:sbf') && ([t > 150000] -> o2[t]:sbf = o1[t]:sbf)) && o2[150002]:sbf = 1" F)
far_sat(fixed_and_constraint_odd
	"sat o1[0]:sbf = 0 && G(([t > 0] -> o1[t]:sbf = o1[t-1]:sbf') && ([t > 150000] -> o2[t]:sbf = o1[t]:sbf)) && o2[150001]:sbf = 1" T)
# Inputs are universal at their own step: i1[100000] can be 1, and o1[100000]
# cannot know i1[100001] (a forward image would answer T here).
far_sat(input_past
	"sat G(([t > 0] -> o1[t]:sbf = i1[t-1]:sbf) && ([t = 100001] -> o1[t]:sbf = 0))" F)
far_sat(input_anticipate
	"sat G([t = 100001] -> o1[t-1]:sbf = i1[t]:sbf)" F)
far_sat(input_irrelevant
	"sat o1[0]:sbf = 0 && G([t > 0] -> (o2[t]:sbf = i1[t]:sbf && o1[t]:sbf = o1[t-1]:sbf')) && o1[100000]:sbf = 0" T)
far_sat(fixed_input_far
	"sat G([t > 0] -> o1[t]:sbf = o1[t-1]:sbf) && i1[100000]:sbf = 0" F)

# Counterexamples found while designing this walk. Every statement starts at
# step 0, so the guards [t > k-1] write the start each clause had at its
# deepest lookback. CX1: the clause starts at
# 100, so o1[99] is free and o2[100] = o1[99] can be 1; o1 is 0 from 100 on.
set(_cx1 "G([t > 99] -> (o1[t]:bv[1] = 0 && o2[t]:bv[1] = o1[t-1]:bv[1])) && o2[100]:bv[1] = 1 && G([t > 99] -> o3[t]:bv[1] = o3[t-100]:bv[1])")
far_sat(cx1_near_sat "sat ${_cx1}" T REQUIRES bv)
far_sat(cx1_far_unsat "sat ${_cx1} && o2[100000]:bv[1] = 1" F REQUIRES bv)
far_sat(cx1_sat_far
	"sat G([t > 99] -> (o1[t]:bv[1] = 0 && o2[t]:bv[1] = o1[t-1]:bv[1] && o3[t]:bv[1] = o3[t-100]:bv[1])) && o2[100]:bv[1] = 1 && o4[100000]:bv[1] = 1" T REQUIRES bv)
# CX2: the clause starts at 5, where o2[5] = o1[4] = 1; o1[99999] is free.
set(_cx2 "G([t > 4] -> o2[t]:bv[1] = o1[t-1]:bv[1]) && o1[4]:bv[1] = 1 && o2[100000]:bv[1] = 1 && G([t > 4] -> o3[t]:bv[1] = o3[t-5]:bv[1])")
far_sat(cx2_sat "sat ${_cx2}" T REQUIRES bv)
far_sat(cx2_unsat "sat ${_cx2} && o2[5]:bv[1] = 0" F REQUIRES bv)
# CX3: the clause starts at 3, its guard is dead there; o2[100001] is o2[3]
# complemented 99998 times, so o2[3] = 0 and o2[2] = 1.
far_sat(cx3_sat
	"sat o2[0]:sbf = 0 && G([t > 2] -> (([t < 2] -> o2[t]:sbf = o2[t-3]:sbf) && o2[t]:sbf = o2[t-1]:sbf')) && o2[100001]:sbf = 0" T)
# The guard is live on [2, 39]: o2[k] = k mod 2.
far_sat(cx3_live_dead_ok
	"sat o2[0]:sbf = 0 && G([t > 1] -> (([t < 40] -> o2[t]:sbf = o2[t-2]:sbf) && o2[t]:sbf = o2[t-1]:sbf')) && o2[100002]:sbf = 0" T)
far_sat(cx3_live_dead_bad
	"sat o2[0]:sbf = 0 && G([t > 1] -> (([t < 40] -> o2[t]:sbf = o2[t-2]:sbf) && o2[t]:sbf = o2[t-1]:sbf')) && o2[100001]:sbf = 0" F)
# CX4: a fixed conjunct reaching over more than one window takes the step by
# step check; near, it is fast. o1 constant: o1[50] = o1[100]. o1 alternating:
# 49 steps apart differ, 50 apart agree.
far_sat(cx4_near_const "sat G([t > 0] -> o1[t]:sbf = o1[t-1]:sbf) && o1[50]:sbf = o1[100]:sbf'" F)
far_sat(cx4_near_odd "sat G([t > 0] -> o1[t]:sbf = o1[t-1]:sbf') && o1[51]:sbf = o1[100]:sbf'" T)
far_sat(cx4_near_even "sat G([t > 0] -> o1[t]:sbf = o1[t-1]:sbf') && o1[50]:sbf = o1[100]:sbf'" F)
# Within one window it is walked backward.
far_sat(cx4_in_window_const
	"sat G([t > 0] -> o1[t]:sbf = o1[t-1]:sbf) && o1[99999]:sbf = o1[100000]:sbf'" F)
far_sat(cx4_in_window_alt
	"sat G([t > 0] -> o1[t]:sbf = o1[t-1]:sbf') && o1[99999]:sbf = o1[100000]:sbf'" T)
# Far shapes the walk does not read take the step by step check: they stop at
# the time limit or give its answer, never the other one.
add_repl_test(far_fixed_step-cx4_far
	"sat G([t > 0] -> o1[t]:sbf = o1[t-1]:sbf) && o1[50000]:sbf = o1[100000]:sbf'"
	"time limit reached|%1: F[\r\n]" NO_TRACE FLAGS --time-limit 2
	FAIL_REGEX "%1: T|${_far_crash}" TIMEOUT 120)
# o1[100000] = o1[0] xor (20000 times o1[100000]) = o1[0]: satisfiable.
add_repl_test(far_fixed_step-forward_ref
	"sat always ([t > 4] -> o1[t]:bv[1] = (o1[t-5]:bv[1] ^ o1[100000]:bv[1]))"
	"time limit reached|%1: T[\r\n]" NO_TRACE FLAGS --time-limit 2
	FAIL_REGEX "%1: F|${_far_crash}" TIMEOUT 120 REQUIRES bv)

# realizable and valid reach the same decision.
function(far_verdict name cmd verdict)
	if(verdict STREQUAL "T")
		set(_other "F")
	else()
		set(_other "T")
	endif()
	add_repl_test(far_fixed_step-${name} "${cmd}" ": ${verdict}[\r\n]"
		NO_TRACE FLAGS ${_far_t} FAIL_REGEX ": ${_other}[\r\n]|${_far_fail}"
		TIMEOUT 120 ${ARGN})
endfunction()
far_verdict(realizable_time_constraint
	"realizable G([t > 100000] -> o1[t]:bv[1] = 1) && o2[100000]:bv[1] = 1" T REQUIRES bv)
far_verdict(realizable_input_anticipate
	"realizable G([t = 100001] -> o1[t-1]:sbf = i1[t]:sbf)" F)
far_verdict(realizable_fixed_input_far
	"realizable G([t > 0] -> o1[t]:sbf = o1[t-1]:sbf) && i1[100000]:sbf = 0" F)
# valid refutes the negation: contradiction_far is F, so its negation is
# valid; parity_far_even is T, so its negation is not.
far_verdict(valid_contradiction_far
	"valid !(always (o1[t]:bv[1] = 0 && o1[100000]:bv[1] = 1))" T REQUIRES bv)
far_verdict(valid_parity_far_even
	"valid !(o1[0]:sbf = 0 && G(([t > 0] -> o1[t]:sbf = o1[t-1]:sbf') && ([t = 100000] -> o1[t]:sbf = 0)))" F)

# The same fixed initial value under F. The parity is reversed.
far_verdict(valid_parity_far_odd
	"valid !(o1[0]:sbf = 0 && G(([t > 0] -> o1[t]:sbf = o1[t-1]:sbf') && ([t = 100001] -> o1[t]:sbf = 0)))" T)
# An actual eventuality is not a fixed conjunct. The alternating output
# witnesses it even though the event does not hold at every step.
far_verdict(valid_parity_relative_event
	"valid !(F(o1[t]:sbf = 0) && G([t > 0] -> o1[t]:sbf = o1[t-1]:sbf'))" F)

# The self-check of a T stays on here. It plays the program `run` builds,
# step by step up to the fixed one whichever route gave the verdict, and each
# step costs more than the one before: 4, 17 and 47 s of processor time for the
# parity at 10, 16 and 22. The direct route (ltl-fixpoint-route) answers these
# formulas however far the step is, so near steps check as much as far ones.
# The check must find nothing wrong with the verdict.
set(_mid_fail "internal|contradict|could not run|: F[\r\n]|${_far_fail}")
set(_parity "o1[0]:sbf = 0 && G(([t > 0] -> o1[t]:sbf = o1[t-1]:sbf') && ([t = NUM] -> o1[t]:sbf = 0))")
foreach(_cmd sat realizable)
	string(REPLACE "NUM" "6" _spec "${_parity}")
	add_repl_test(far_fixed_step-self_check_on_near_parity_${_cmd}
		"${_cmd} ${_spec}" ": T[\r\n]" NO_TRACE FAIL_REGEX "${_mid_fail}"
		TIMEOUT 120)
	string(REPLACE "NUM" "6" _spec "${_period3}")
	add_repl_test(far_fixed_step-self_check_on_near_period3_${_cmd}
		"${_cmd} ${_spec}" ": T[\r\n]" NO_TRACE FAIL_REGEX "${_mid_fail}"
		TIMEOUT 120)
endforeach()

# The backward walk answers only where the direct route does not, so it is
# turned off here, and only for a run of more than
# continuation_schedule_min_run = 32 steps: just past that number, at an even
# and an odd step, at a multiple of 3 and beside one.
foreach(_c_v "42;parity;T" "41;parity;F" "36;period3;T" "37;period3;F")
	list(GET _c_v 0 _c)
	list(GET _c_v 1 _s)
	list(GET _c_v 2 _v)
	string(REPLACE "NUM" "${_c}" _spec "${_${_s}}")
	if(_v STREQUAL "T")
		set(_other "F")
	else()
		set(_other "T")
	endif()
	foreach(_cmd sat realizable)
		add_repl_test(far_fixed_step-walk_${_s}_${_c}_${_cmd}
			"${_cmd} ${_spec}" "%1: ${_v}[\r\n]" NO_TRACE
			FLAGS --ltl-fixpoint-route off ${_far_t}
			FAIL_REGEX "%1: ${_other}|${_far_fail}" TIMEOUT 120)
	endforeach()
endforeach()
# One verdict of the walk with its self-check, at a step little past 32: the
# check costs more with every step.
string(REPLACE "NUM" "34" _spec "${_parity}")
add_repl_test(far_fixed_step-self_check_on_walk_parity_sat "sat ${_spec}"
	": T[\r\n]" NO_TRACE FLAGS --ltl-fixpoint-route off
	FAIL_REGEX "${_mid_fail}" TIMEOUT 600)

# The run is built as before, whatever a verdict asked first: in one session
# the verdict and the run of the same spec, in both orders. o1 alternates and
# is 0 at 201, so it starts 1, 0, 1. No hidden stream is printed.
set(_run_small "G(([t > 0] -> o1[t]:bv[1] = o1[t-1]:bv[1]') && ([t = 201] -> o1[t]:bv[1] = 0))")
set(_run_small_trace "o1\\[0\\] *:= 1.*o1\\[1\\] *:= 0.*o1\\[2\\] *:= 1")
add_repl_test(far_fixed_step-cache_sat_then_run
	"sat ${_run_small}. run 3 steps ${_run_small}."
	"%1: T[\r\n].*${_run_small_trace}" NO_TRACE
	FAIL_REGEX "_f[0-9]+\\[[0-9]+\\] *:=|: F[\r\n]|no solution|${_far_fail}" TIMEOUT 300 REQUIRES bv)
add_repl_test(far_fixed_step-cache_run_then_sat
	"run 3 steps ${_run_small}. sat ${_run_small}"
	"${_run_small_trace}.*: T[\r\n]" NO_TRACE
	FAIL_REGEX "_f[0-9]+\\[[0-9]+\\] *:=|: F[\r\n]|no solution|${_far_fail}" TIMEOUT 300 REQUIRES bv)
# The near run of CX3 (bv[1], fixed step 61 = 3 + 58): the clause starts at 3,
# o2[61] = o2[3] = 0, so o2[2] is 1 and o2[3] is 0.
add_repl_test(far_fixed_step-cx3_run_near
	"run 5 steps o2[0]:bv[1] = 0 && G([t > 2] -> (([t < 2] -> o2[t]:bv[1] = o2[t-3]:bv[1]) && o2[t]:bv[1] = o2[t-1]:bv[1]')) && o2[61]:bv[1] = 0."
	"o2\\[2\\] *:= 1.*o2\\[3\\] *:= 0" NO_TRACE
	FAIL_REGEX "no solution|${_far_fail}" TIMEOUT 300 REQUIRES bv)

# ---------------------------------------------------------------------------
# The run of a far fixed step. A part over output streams alone is built with
# the walk of its own conjuncts, and each step before its last fixed position
# solves a formula of the size of its window, with the same solutions as the
# step-by-step program under the values played. Each far row takes seconds:
# its time limit is far above that, and reaching it fails the row. A part that
# reads an input or plays its time constraints on the run's clock (the first
# row of this file) is built step by step as before. Every statement starts
# at step 0: a read back is written as a forward read (x[t+1] = x[t] for the
# former x[t] = x[t-1]), which the shift moves back to the always part the
# run side read before, with the start its lookback gave it, or behind a
# guard [t > k-1] (the guarded rows below). The update row guards the part
# of u and o1 alone, as the other update rows do.
set(_run_fail "limit reached|no solution|No valid witness|${_far_crash}")

# The reported command: o2 is a part of its own, o4 follows this.
add_repl_test(far_fixed_step-run_fast_this_stream
	"run 2 steps o2[100000]:bv[1] = 1 && G(o4[t]:bv[1] = 1 <-> this[t] = 0)."
	"o4\\[1\\] *:=" NO_TRACE FLAGS --time-limit 60
	FAIL_REGEX "${_run_fail}" TIMEOUT 120 REQUIRES bv)
# A bitvector time budget changes nothing when no question reaches it.
add_repl_test(far_fixed_step-run_fast_bv_timeout
	"run 2 steps o2[100000]:bv[1] = 1 && G(o4[t]:bv[1] = 1 <-> this[t] = 0)."
	"o4\\[1\\] *:=" NO_TRACE FLAGS --time-limit 60 --bv-solve-timeout 1
	FAIL_REGEX "bitvector time limit|${_run_fail}" TIMEOUT 120 REQUIRES bv)
# o1 is constant and 1 at 100000: the first step already plays 1.
add_repl_test(far_fixed_step-run_fast_lookahead
	"run 1 steps G(o1[t+1]:bv[1] = o1[t]:bv[1]) && o1[100000]:bv[1] = 1."
	"o1\\[0\\] *:= 1" NO_TRACE FLAGS --time-limit 60
	FAIL_REGEX "o1\\[0\\] *:= 0|${_run_fail}" TIMEOUT 120 REQUIRES bv)
# o1 alternates, 0 at 50000 and 1 at 100001: 0 at every even step. The
# stretches between the fixed steps keep their parity.
add_repl_test(far_fixed_step-run_fast_parity
	"run 3 steps G(o1[t+1]:bv[1] = o1[t]:bv[1]') && o1[50000]:bv[1] = 0 && o1[100001]:bv[1] = 1."
	"o1\\[0\\] *:= 0.*o1\\[1\\] *:= 1.*o1\\[2\\] *:= 0" NO_TRACE
	FLAGS --time-limit 60
	FAIL_REGEX "o1\\[0\\] *:= 1|${_run_fail}" TIMEOUT 120 REQUIRES bv)
# The run of the shape above that starts at 5, where o2[5] = o1[4] = 1; the steps
# before it read the fixed conjunct o1[4] = 1 below the walk's first step.
add_repl_test(far_fixed_step-run_fast_below_first_step
	"run 6 steps G(o2[t+5]:bv[1] = o1[t+4]:bv[1] && o3[t+5]:bv[1] = o3[t]:bv[1]) && o1[4]:bv[1] = 1 && o2[100000]:bv[1] = 1."
	"o1\\[4\\] *:= 1.*o2\\[5\\] *:= 1" NO_TRACE FLAGS --time-limit 60
	FAIL_REGEX "o2\\[5\\] *:= 0|${_run_fail}" TIMEOUT 120 REQUIRES bv)
# Near controls: more than 32 steps to the last fixed step, so the run is
# built the same way; they play what the step-by-step program plays.
add_repl_test(far_fixed_step-run_fast_near_lookahead
	"run 3 steps G(o1[t+1]:bv[1] = o1[t]:bv[1]) && o1[40]:bv[1] = 1."
	"o1\\[0\\] *:= 1.*o1\\[1\\] *:= 1.*o1\\[2\\] *:= 1" NO_TRACE
	FAIL_REGEX "o1\\[0\\] *:= 0|o1\\[1\\] *:= 0|o1\\[2\\] *:= 0|${_run_fail}"
	TIMEOUT 300 REQUIRES bv)
add_repl_test(far_fixed_step-run_fast_near_parity
	"run 4 steps G(o1[t+1]:bv[1] = o1[t]:bv[1]') && o1[41]:bv[1] = 1."
	"o1\\[0\\] *:= 0.*o1\\[1\\] *:= 1.*o1\\[2\\] *:= 0.*o1\\[3\\] *:= 1" NO_TRACE
	FAIL_REGEX "o1\\[0\\] *:= 1|o1\\[1\\] *:= 0|${_run_fail}"
	TIMEOUT 300 REQUIRES bv)
# The read back guarded as start at zero has it written: the flag of the
# guard keeps its last initial value, which puts a variable at the last fixed
# position of the executable, so the part is built with its walk as the
# forward form is. Far steps 4000 and 100000; the step-by-step build takes
# minutes at 4000.
add_repl_test(far_fixed_step-run_fast_guarded_4000
	"run 3 steps G([t > 0] -> o1[t]:bv[1] = o1[t-1]:bv[1]) && o1[4000]:bv[1] = 1 ."
	"o1\\[0\\] *:= 1.*o1\\[1\\] *:= 1.*o1\\[2\\] *:= 1" NO_TRACE
	FLAGS --time-limit 60
	FAIL_REGEX "o1\\[0\\] *:= 0|o1\\[1\\] *:= 0|o1\\[2\\] *:= 0|${_run_fail}"
	TIMEOUT 120 REQUIRES bv)
add_repl_test(far_fixed_step-run_fast_guarded
	"run 1 steps G([t > 0] -> o1[t]:bv[1] = o1[t-1]:bv[1]) && o1[100000]:bv[1] = 1 ."
	"o1\\[0\\] *:= 1" NO_TRACE FLAGS --time-limit 60
	FAIL_REGEX "o1\\[0\\] *:= 0|${_run_fail}" TIMEOUT 120 REQUIRES bv)
# o1 alternates from step 1 on and is 1 at 100001: 0 at every even step.
add_repl_test(far_fixed_step-run_fast_guarded_parity
	"run 3 steps G([t > 0] -> o1[t]:bv[1] = o1[t-1]:bv[1]') && o1[100001]:bv[1] = 1 ."
	"o1\\[0\\] *:= 0.*o1\\[1\\] *:= 1.*o1\\[2\\] *:= 0" NO_TRACE
	FLAGS --time-limit 60
	FAIL_REGEX "o1\\[0\\] *:= 1|o1\\[1\\] *:= 0|${_run_fail}"
	TIMEOUT 120 REQUIRES bv)
# Where the guard matters: [t > 1] leaves out the instance at step 1, which
# o1[0] = 1 and o1[1] = 0 contradict, so o1 is 0 from step 1 on; with
# [t > 0] the instance is in and the spec is unsat.
add_repl_test(far_fixed_step-run_fast_guarded_from_2
	"run 3 steps G([t > 1] -> o1[t]:bv[1] = o1[t-1]:bv[1]) && o1[0]:bv[1] = 1 && o1[1]:bv[1] = 0 && o1[4000]:bv[1] = 0 ."
	"o1\\[0\\] *:= 1.*o1\\[1\\] *:= 0.*o1\\[2\\] *:= 0" NO_TRACE
	FLAGS --time-limit 60
	FAIL_REGEX "o1\\[1\\] *:= 1|o1\\[2\\] *:= 1|unsat|${_run_fail}"
	TIMEOUT 120 REQUIRES bv)
add_repl_test(far_fixed_step-run_fast_guarded_from_1_unsat
	"run 3 steps G([t > 0] -> o1[t]:bv[1] = o1[t-1]:bv[1]) && o1[0]:bv[1] = 1 && o1[1]:bv[1] = 0 && o1[4000]:bv[1] = 0 ."
	"unsat" NO_TRACE FLAGS --time-limit 60
	FAIL_REGEX "o1\\[0\\] *:=|${_run_fail}" TIMEOUT 120 REQUIRES bv)
# An update beside a far part keeps it as it was built: the run goes on past
# the step the update takes effect at (written to u at step 1, effective at
# step 2), and the far fixed step is still asked.
add_multiline_repl_test(far_fixed_step-run_fast_update_beside
	"Updated specification.*o5\\[4\\] *:= 0"
	STDIN "run 5 steps always ([t > 0] -> (u[t] = i1[t] && o1[t]:bv[1] = o1[t-1]:bv[1])) && o3[100000]:bv[1] = 1.\\nF.\\nalways o5[t]:bv[1] = 0.\\nF.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|no update was performed|${_run_fail}"
	FLAGS --time-limit 60 TIMEOUT 120 REQUIRES bv)

# ---------------------------------------------------------------------------
# A sometimes met at one step given by a time constraint, [t = k]. The flags
# of the constraint get an initial condition for each step up to k, which the
# search for the step that meets the sometimes asks once per run and not at
# each of its steps: asked at each step, the search took time quadratic in k
# (a minute at k = 60 in a Devel build, hours at k = 1000). The witness is
# o1[300] = 1, so the answer is T; its self-check runs every step up to 300
# and is turned off, as for the far rows above. The TIMEOUT applies to
# optimized builds only (add_repl_test.cmake).
add_repl_test(far_fixed_step-sometimes_at_time_constraint
	"sat F(o1[t]:bv[1] = 1 && [t = 300])"
	"%1: T[\r\n]" NO_TRACE FLAGS ${_far_t}
	FAIL_REGEX "%1: F|${_far_fail}" TIMEOUT 60 REQUIRES bv)
# Controls: a clause of the always part over a fixed step is asked once in
# the same search, and the answers stay. o2[3] is 1 at every step, so the
# sometimes at step 3 can ask o2[3] = 1 but not o2[3] = 0; o1 is 0 at every
# step, so a sometimes that asks o1[5] = 1 cannot be met.
add_repl_test(far_fixed_step-sometimes_at_time_constraint_fixed_ok
	"sat G(o1[t]:bv[1] = 0 && o2[3]:bv[1] = 1) && F(o2[t]:bv[1] = 1 && [t = 3])"
	"%1: T[\r\n]" NO_TRACE FAIL_REGEX "%1: F|${_far_fail}" TIMEOUT 120
	REQUIRES bv)
add_repl_test(far_fixed_step-sometimes_at_time_constraint_fixed_clash
	"sat G(o1[t]:bv[1] = 0 && o2[3]:bv[1] = 1) && F(o2[t]:bv[1] = 0 && [t = 3])"
	"%1: F[\r\n]" NO_TRACE FAIL_REGEX "%1: T|${_far_fail}" TIMEOUT 120
	REQUIRES bv)
add_repl_test(far_fixed_step-sometimes_at_time_constraint_always_clash
	"sat G(o1[t]:bv[1] = 0) && F(o1[t]:bv[1] = 1 && [t = 5])"
	"%1: F[\r\n]" NO_TRACE FAIL_REGEX "%1: T|${_far_fail}" TIMEOUT 120
	REQUIRES bv)

# ---------------------------------------------------------------------------
# A guarded look back, as people write it: `[t > k-1] -> o3[t] = o9[t-k]`
# beside `o9[t] = i2[t]`. Every step has a solution whatever was played, so each
# is asked by itself. The guard was a flag with a value for each step up to its
# numeral, and the run up to there one formula every step read: 20 steps back
# took more than half a minute to start, and as an update a quarter of one
# where the same update without the guard took half a second.
# The input is 0 1 0 0 1 0 0 1 0 1 ..., i2[j] = (j*j + j/3) mod 2.
set(_look_back_input "")
foreach(_j RANGE 60)
	math(EXPR _v "(${_j} * ${_j} + ${_j} / 3) % 2")
	list(APPEND _look_back_input ${_v})
endforeach()
# _look_back_pass(<var> <first step> <k>): o3 at four steps from <first step>
# on, each the input k steps before it
function(_look_back_pass var first k)
	set(re "")
	foreach(_n RANGE 3)
		math(EXPR _s "${first} + ${_n}")
		math(EXPR _i "${_s} - ${k}")
		list(GET _look_back_input ${_i} _v)
		if(re)
			string(APPEND re "\n.*")
		endif()
		string(APPEND re "o3\\[${_s}\\] *:= ${_v}")
	endforeach()
	set(${var} "${re}" PARENT_SCOPE)
endfunction()
# guarded_look_back(<name> <type> <k> <clause on o3>): the clause in the
# specification
function(guarded_look_back name type k clause)
	math(EXPR _last "${k} + 3")
	math(EXPR _steps "${k} + 4")
	set(_in "")
	foreach(_j RANGE ${_last})
		list(GET _look_back_input ${_j} _v)
		string(APPEND _in "${_v}\\n")
	endforeach()
	_look_back_pass(_pass ${k} ${k})
	add_multiline_repl_test(far_fixed_step-look_back_${name} "${_pass}"
		STDIN "run ${_steps} steps (always o9[t]:${type} = i2[t]:${type}) && (always ${clause}).\\n${_in}q\\nq\\n"
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|${_run_fail}"
		FLAGS --time-limit 20 TIMEOUT 120 REQUIRES bv)
endfunction()
guarded_look_back(20_guarded "bv[1]" 20
	"([t > 19] -> o3[t]:bv[1] = o9[t-20]:bv[1])")
guarded_look_back(20_starred "bv[1]" 20 "(o3[t]:bv[1] = o9[t-20*]:bv[1])")
guarded_look_back(20_guarded_sbf "sbf" 20
	"([t > 19] -> o3[t]:sbf = o9[t-20]:sbf)")
guarded_look_back(1_guarded_at_28 "bv[1]" 1
	"([t > 28] -> o5[t]:bv[1] = o9[t-1]:bv[1]) && (always ([t > 0] -> o3[t]:bv[1] = o9[t-1]:bv[1]))")
# the same clause as an update, written at step 22 and guarded from step 23 on
set(_in "")
foreach(_j RANGE 46)
	list(GET _look_back_input ${_j} _v)
	if(_j EQUAL 22)
		string(APPEND _in "always ([t > 19] -> o3[t]:bv[1] = o9[t-20]:bv[1]).\\n")
	else()
		string(APPEND _in "F.\\n")
	endif()
	string(APPEND _in "${_v}\\n")
endforeach()
_look_back_pass(_pass 43 20)
add_multiline_repl_test(far_fixed_step-look_back_20_guarded_update "${_pass}"
	STDIN "run 47 steps (always u[t] = i1[t]) && (always o9[t]:bv[1] = i2[t]:bv[1]).\\n${_in}q\\nq\\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|no update was performed|${_run_fail}"
	FLAGS --time-limit 20 TIMEOUT 120 REQUIRES bv)
# A specification that reads ahead is started that many steps later, which its
# text does not say: o1 is 1 from step 4 on, and free before. An update that
# comes before step 4 keeps that start. o1 is 0 where it can be.
add_multiline_repl_test(far_fixed_step-look_ahead_updated_before_it_starts
	"Updated specification.*o1\\[2\\] := 0\n.*o1\\[3\\] := 0\n.*o1\\[4\\] := 1\n.*o1\\[6\\] := 1"
	STDIN "run 7 steps G(u[t] = i1[t]) && G(o1[t+4]:bv[1] = 1)\\nF\\nG ([t > 0] -> o5[t]:bv[1] = o5[t-1]:bv[1])\\nF\\nF\\nF\\nF\\nF\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o1=0"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|no update was performed|limit reached|No valid witness|${_far_crash}"
	REQUIRES ltlsynt bv)
