include(add_repl_test)

#
# A named point `{c}:qlt` is the constant `<:c>:qlt`: a constant symbol whose
# value belongs to the model, one constant however it is written. solve gives
# it a value with the variables, and sat and valid decide a formula over it as
# over `<:c>:qlt` (sat: some value of c serves; valid: every value does).
# The cases of --min and --max are with the other qlt extremes in
# test_repl-ba_constants_cmd.cmake.
#
# On the tip before, solve answered "UNKNOWN: solve does not solve for named
# points yet", and sat and valid answered "UNKNOWN: normalization could not
# decide" a comparison that holds for some values of c only. Each case of
# this first group but the last fails there.
#

set(_named_fail "UNKNOWN|Error|Assertion|Segmentation")

# solve: a solution for every value of c, and the model gives c one.
add_repl_test(qlt_named-solve_above_a_name
	"solve x:qlt > {c}:qlt"
	"solution: \\{[\r\n]+[ \t]*(x := \\{ 1 \\}:qlt[\r\n]+[ \t]*<:c>:qlt := \\{ 0 \\}:qlt|<:c>:qlt := \\{ 0 \\}:qlt[\r\n]+[ \t]*x := \\{ 1 \\}:qlt)[\r\n]+\\}"
	NO_TRACE FAIL_REGEX "${_named_fail}|no solution" REQUIRES qlt)
# c below 0, and x = c above 1: no value of c serves.
add_repl_test(qlt_named-solve_no_value
	"solve x:qlt = {c}:qlt && {c}:qlt < {0}:qlt && x > {1}:qlt"
	"no solution[\r\n]"
	NO_TRACE FAIL_REGEX "${_named_fail}|:=" REQUIRES qlt)
# One constant however it is written.
add_repl_test(qlt_named-solve_one_constant_two_spellings
	"solve x:qlt = {c}:qlt && <:c>:qlt = {2}:qlt"
	"solution: \\{[\r\n]+[ \t]*(x := \\{ 2 \\}:qlt[\r\n]+[ \t]*<:c>:qlt := \\{ 2 \\}:qlt|<:c>:qlt := \\{ 2 \\}:qlt[\r\n]+[ \t]*x := \\{ 2 \\}:qlt)[\r\n]+\\}"
	NO_TRACE FAIL_REGEX "${_named_fail}|no solution" REQUIRES qlt)
add_repl_test(qlt_named-solve_one_constant_no_other_value
	"solve x:qlt = {c}:qlt && x != <:c>:qlt"
	"no solution[\r\n]"
	NO_TRACE FAIL_REGEX "${_named_fail}|:=" REQUIRES qlt)

# sat and valid: sat asks for some value of c, valid for every value.
add_repl_test(qlt_named-sat_some_value
	"sat {c}:qlt < {0}:qlt" "%1[^%]*: T[\r\n]"
	NO_TRACE FAIL_REGEX "${_named_fail}" REQUIRES qlt)
add_repl_test(qlt_named-valid_not_every_value
	"valid {c}:qlt < {0}:qlt" "%1[^%]*: F[\r\n]"
	NO_TRACE FAIL_REGEX "${_named_fail}" REQUIRES qlt)
add_repl_test(qlt_named-sat_two_names_in_order
	"sat {c}:qlt < {d}:qlt" "%1[^%]*: T[\r\n]"
	NO_TRACE FAIL_REGEX "${_named_fail}" REQUIRES qlt)
add_repl_test(qlt_named-valid_two_names_in_order
	"valid {c}:qlt < {d}:qlt" "%1[^%]*: F[\r\n]"
	NO_TRACE FAIL_REGEX "${_named_fail}" REQUIRES qlt)
add_repl_test(qlt_named-sat_one_constant_two_spellings
	"sat {c}:qlt < {0}:qlt && <:c>:qlt > {0}:qlt" "%1[^%]*: F[\r\n]"
	NO_TRACE FAIL_REGEX "${_named_fail}" REQUIRES qlt)

# A name the syntax of `<...>` does not take (`_x`) prints as the named
# point, so a history entry over it reads back as the same constant
# (`<:_x>:qlt` would not read back). The tip before passes it too: there
# `{_x}:qlt` printed as itself.
add_repl_test(qlt_named-history_round_trip_underscore
	"n {_x}:qlt = y:qlt. n %1 && y != {_x}:qlt" "%2: F"
	NO_TRACE REQUIRES qlt)

# A constant symbol is one value in the whole question, never quantified:
# realizable and sat choose it once, valid asks for every value. The two
# spellings are one constant and never differ; b = 0 serves the first two
# temporal cases, no value serves the third, and the fourth holds whatever b
# is. On the tip before, `sat {c}:qlt != <:c>:qlt` answered T (two
# constants), each temporal case answered UNKNOWN or gave its verdict after
# lines that said UNKNOWN, and the order cycle passed.
add_repl_test(qlt_named-two_spellings_never_differ
	"sat {c}:qlt != <:c>:qlt" "%1[^%]*: F[\r\n]"
	NO_TRACE FAIL_REGEX "${_named_fail}" REQUIRES qlt)
add_repl_test(qlt_named-order_cycle
	"sat {c}:qlt < {d}:qlt && {d}:qlt < {c}:qlt" "%1[^%]*: F[\r\n]"
	NO_TRACE FAIL_REGEX "${_named_fail}" REQUIRES qlt)
add_repl_test(qlt_named-realizable_some_value
	"realizable G (o1[t]:qlt = {0} && o1[t] = {b})" "%1[^%]*: T[\r\n]"
	NO_TRACE FAIL_REGEX "${_named_fail}" REQUIRES qlt ltlsynt)
add_repl_test(qlt_named-sat_temporal_some_value
	"sat G (o1[t]:qlt = {0} && o1[t] = {b})" "%1[^%]*: T[\r\n]"
	NO_TRACE FAIL_REGEX "${_named_fail}" REQUIRES qlt ltlsynt)
add_repl_test(qlt_named-realizable_no_value
	"realizable G (F (o1[t]:qlt = {0} && o1[t] = {b})) && G (o1[t]:qlt != {0})"
	"%1[^%]*: F[\r\n]"
	NO_TRACE FAIL_REGEX "${_named_fail}" REQUIRES qlt ltlsynt)
# Every statement starts at step 0: the time constraint keeps the read back
# off step 0, where it would read before step 0 (README, Lookback
# initialization, rule 1); the system still breaks the premise.
add_repl_test(qlt_named-realizable_lookback_premise
	"realizable (G ([t > 0] -> (o1[t-1]:qlt = {0} && o1[t-1] = {b}))) -> G (i1[t] = 1)"
	"%1[^%]*: T[\r\n]"
	NO_TRACE FAIL_REGEX "${_named_fail}" REQUIRES qlt ltlsynt)
# valid asks for every value of b: where b is 0 and i1 stays 0 the premise
# holds, and o1 need not be 1, so F. On review/ohad-prs alone (d03733d69),
# normalization could not decide `{ 0 }:qlt = { b }:qlt`: UNKNOWN.
add_repl_test(qlt_named-valid_premise_some_value
	"valid (G (i1[t]:qlt = {0} && i1[t] = {b})) -> G (o1[t]:qlt = {1})"
	"%1[^%]*: F[\r\n]"
	NO_TRACE FAIL_REGEX "${_named_fail}" REQUIRES qlt ltlsynt)

# Decisions whose propositions share the constant b, in every
# ltl-propositions mode. P1 = `o1 > {b} && o1 < {0}` needs b < 0 and
# P2 = `o2 < {b} && o2 > {1}` needs b > 1, so no b serves both: s1 and r1
# (P1 infinitely often, P2 always), t1 and t2 (each once) and m1 (s1 beside
# an sbf output) are F, and v1 (the negation of s1) is valid. In r2, m2 and
# h2 the environment must meet the same two conditions over i1 and i2, so
# the system wins whatever b is: T. h1 and h1s hold for every b < 0 (o1
# between b and 0 always, o2 above 1), so some b serves: T. On the tip
# before, a check over {b} alone was undecided: h1, h1s and m1 answered
# UNKNOWN, and the others but v1 gave their verdict after lines that said
# UNKNOWN. Here no check is left undecided.
set(_q ":qlt")
set(_named_p1 "o1[t]${_q} > {b}${_q} && o1[t]${_q} < {0}${_q}")
set(_named_p2 "o2[t]${_q} < {b}${_q} && o2[t]${_q} > {1}${_q}")
set(_named_assume "(always sometimes (i1[t]${_q} > {b}${_q} && i1[t]${_q} < {0}${_q}) && always (i2[t]${_q} < {b}${_q} && i2[t]${_q} > {1}${_q}))")
set(_named_never "always (o1[t]${_q} < {0}${_q} && o1[t]${_q} > {1}${_q})")
set(_named_h1_body "always (o1[t]${_q} > {b}${_q} || o2[t]${_q} < {b}${_q}) && always sometimes (o1[t]${_q} > {b}${_q}) && always (o1[t]${_q} < {0}${_q}) && always (o2[t]${_q} > {1}${_q})")
set(_named_s1 "sat always sometimes (${_named_p1}) && always (${_named_p2})")
set(_named_r1 "realizable always sometimes (${_named_p1}) && always (${_named_p2})")
set(_named_v1 "valid sometimes always (o1[t]${_q} <= {b}${_q} || o1[t]${_q} >= {0}${_q}) || sometimes (o2[t]${_q} >= {b}${_q} || o2[t]${_q} <= {1}${_q})")
set(_named_r2 "realizable ${_named_assume} -> ${_named_never}")
set(_named_h1 "realizable ${_named_h1_body}")
set(_named_h1s "sat ${_named_h1_body}")
set(_named_t1 "sat sometimes (${_named_p1}) && sometimes (${_named_p2})")
set(_named_t2 "realizable sometimes (${_named_p1}) && sometimes (${_named_p2})")
set(_named_m1 "${_named_s1} && always sometimes (o3[t]:sbf = 1)")
set(_named_m2 "${_named_r2} && always (o3[t]:sbf = i3[t]:sbf)")
set(_named_h2 "realizable (always (i1[t]${_q} > {b}${_q} || i3[t]${_q} > {5}${_q}) && always sometimes (i1[t]${_q} > {b}${_q}) && always (i1[t]${_q} < {0}${_q}) && always (i2[t]${_q} < {b}${_q}) && always (i2[t]${_q} > {1}${_q})) -> ${_named_never}")
foreach(_case s1:F r1:F v1:T r2:T h1:T h1s:T t1:F t2:F m1:F m2:T h2:T)
	string(REPLACE ":" ";" _case "${_case}")
	list(GET _case 0 _spec)
	list(GET _case 1 _verdict)
	if(_verdict STREQUAL "T")
		set(_wrong F)
	else()
		set(_wrong T)
	endif()
	foreach(_mode atoms subformulas hybrid)
		add_repl_test(qlt_named-ltl_${_spec}_${_mode}
			"${_named_${_spec}}" "%1: ${_verdict}[\r\n]"
			FLAGS --ltl-propositions ${_mode} NO_TRACE
			FAIL_REGEX "${_named_fail}|%1: ${_wrong}"
			REQUIRES qlt ltlsynt)
	endforeach()
endforeach()
