#
# The early-time rule (src/early_time.h): the warning about a stream read
# asked before the step it exists, behind its temporary switch, and the
# `explicit` command, which writes today's start of each statement into a
# specification.
#

include(add_repl_test)

set(_early ENV TAU_EARLY_TIME_WARNINGS_TEMPORARY=1)
# A refusal must stand alone: a rewrite printed after it (a line ending in
# `.` right after the refusal, such as `T.`) fails the case (fifth review),
# and so does a crash
set(_after_refusal "not rewritten[^\r\n]*[\r\n]+[^\r\n]*\\.(\r|\n|$)|Assertion|Segmentation fault|terminate called|core dumped")
set(_warn "o1\\[t-1\\] is read at step 0, where it does not exist; the atom is false there")
# the refusal of a formula with a definition call (ninth review), around
# the call it names
set(_calls "not rewritten: explicit does not rewrite a formula with definition calls \\(")
set(_calls_end "\\): expand them by hand, or write the formula without them")

# the always part shifted forward
add_repl_test(early_time-explicit_shifts
	"explicit G o1[t-1] = 0"
	"always o1\\[t\\] = 0" NO_TRACE)

# its statements start together, at the deepest lookback
add_repl_test(early_time-explicit_always_part_together
	"explicit (G o1[t] = 1) && (G o2[t] = o2[t-2])"
	"always o1\\[t\\+2\\] = 1 && always o2\\[t\\+2\\] = o2\\[t\\]" NO_TRACE)

# a time constraint in one of them: every one guarded
add_repl_test(early_time-explicit_guards_together
	"explicit (G ([t != 5] -> o1[t] = 1)) && (G o2[t] = o2[t-1])"
	"always \\(\\[t > 0\\] && \\[t != 5\\] -> o1\\[t\\] = 1\\) && always \\(\\[t > 0\\] -> o2\\[t\\] = o2\\[t-1\\]\\)"
	NO_TRACE)

# a sometimes statement at its own lookback
add_repl_test(early_time-explicit_sometimes
	"explicit (G o1[t] = o1[t-1]) && (F o2[t-2] = 1)"
	"always o1\\[t\\+1\\] = o1\\[t\\] && F o2\\[t\\] = 1" NO_TRACE)

# the printed rewrite of explicit_guards_together read back: no warning
add_repl_test(early_time-explicit_round_trip
	"sat always ([t > 0] && [t != 5] -> o1[t] = 1) && always ([t > 0] -> o2[t] = o2[t-1])"
	": T" FAIL_REGEX "does not exist|Error" NO_TRACE ${_early})

# the warning, with both forms, while switched on (normalize: every
# statement of sat starts at step 0, which refuses this read before any
# warning)
add_repl_test(early_time-warning_when_switched_on
	"normalize G o1[t-1] = 0"
	"${_warn}\\.\n  If you mean it from step 1 on, write: always \\(\\[t > 0\\] -> o1\\[t-1\\] = 0\\)\n  or shifted forward: always o1\\[t\\] = 0"
	NO_TRACE ${_early})

# the warning changes no verdict (a read back under G F, which no start
# changes, is warned about and decided)
add_repl_test(early_time-same_verdict_switched_on
	"sat (G F o1[t-1] = 0) && (F o2[t] = 1)" ": T" NO_TRACE ${_early} REQUIRES ltlsynt)
add_repl_test(early_time-same_unsat_verdict_switched_on
	"sat (G F o1[t-1] = 0) && (G o1[t] = 1)" ": F" NO_TRACE ${_early} REQUIRES ltlsynt)

# off by default
add_repl_test(early_time-no_warning_by_default
	"sat G F o1[t-1] = 0" ": T" FAIL_REGEX "does not exist|Error" NO_TRACE REQUIRES ltlsynt)

# a value of the switch other than 1 or 0 is reported, not silently off
# (review c14-03, c16-08)
add_repl_test(early_time-switch_bad_value_reported
	"sat G F o1[t-1] = 0"
	"TAU_EARLY_TIME_WARNINGS_TEMPORARY=true is neither 1 nor 0" NO_TRACE
	ENV TAU_EARLY_TIME_WARNINGS_TEMPORARY=true)
add_repl_test(early_time-switch_zero_is_off
	"sat G F o1[t-1] = 0" ": T"
	FAIL_REGEX "does not exist|neither 1 nor 0|Error" NO_TRACE
	ENV TAU_EARLY_TIME_WARNINGS_TEMPORARY=0 REQUIRES ltlsynt)

# covered reads: no warning
add_repl_test(early_time-guarded_read_no_warning
	"sat G ([t > 0] -> o1[t-1] = 0)" ": T"
	FAIL_REGEX "does not exist|Error" NO_TRACE ${_early})
add_repl_test(early_time-forward_read_no_warning
	"sat G o1[t+1] = o1[t]" ": T"
	FAIL_REGEX "does not exist|Error" NO_TRACE ${_early})

# a past operator does not keep the bound (normalize: sat refuses the read
# before step 0 before any warning)
add_repl_test(early_time-past_operator_needs_its_own_guard
	"normalize G ([t > 0] -> H (o1[t-1] = 0))"
	"o1\\[t-1\\] is read at step 0" NO_TRACE ${_early})

# the left operand of S is never asked at step 0, so one step back is
# covered there: no warning (review c14-02)
# an S asked only at step 0 asks only its right operand (second review)
# Every statement starts at step 0, and an S beside a read back is refused
# for now (README, Lookback initialization, rule 8): the refusal or T, never
# the warning and never F
add_repl_test(early_time-since_asked_at_step_0_no_warning
	"sat G ([t = 0] -> ((o1[t-2] = 0) S (o2[t] = 1)))" "not supported yet|: T"
	FAIL_REGEX "does not exist|: F|Error|Assertion|Segmentation fault" NO_TRACE ${_early} REQUIRES ltlsynt)
add_repl_test(early_time-left_of_since_no_warning
	"sat G ([t > 0] -> (o1[t-1] = 0 S o1[t] = 1))" "not supported yet|: T"
	FAIL_REGEX "does not exist|: F|Error|Assertion|Segmentation fault" NO_TRACE ${_early} REQUIRES ltlsynt)

# a definition body, and the other commands that take a specification
add_multiline_repl_test(early_time-definition_warns
	"o1\\[t-1\\] is read at step 0"
	"p(x) := o1[t-1] = x" ${_early})
add_repl_test(early_time-normalize_warns
	"normalize G o1[t-1] = 0" "${_warn}" NO_TRACE ${_early})
# (under G F, which no start changes: run refuses G o1[t-1] = 0 before any
# warning)
add_repl_test(early_time-run_warns
	"run 1 steps G F o1[t-1] = 0" "${_warn}" NO_TRACE ${_early})

# A call of a definition is refused (ninth review), whether the definition
# is stored in the session or written in the command, whatever it reads.
# These cases were rewritten, or refused for another reason, by earlier
# rounds: a call of a stored definition (review c16-16), a local g/2 beside
# a stored g/1 (second review), a stored g[0](y) (third review), a
# term-valued body (fifth review)
add_multiline_repl_test(early_time-explicit_reads_session_definitions
	"${_calls}g\\(o1\\[t-1\\]\\)${_calls_end}"
	"g(y) := y = 0" "explicit G g(o1[t-1])"
	FAIL_REGEX "${_after_refusal}")
add_multiline_repl_test(early_time-explicit_resolves_session_definition_by_arity
	"${_calls}g\\(0\\)${_calls_end}"
	"g(y) := o1[t-1] = y" "explicit g(x, z) := x = z. G g(0)"
	FAIL_REGEX "always g\\(0\\)\\.|${_after_refusal}")
add_multiline_repl_test(early_time-explicit_sees_indexed_session_head
	"${_calls}g\\[0\\]\\(0\\)${_calls_end}"
	"g[0](y) := o1[t-1] = y" "explicit g(y) := y = 0. G g[0](0)"
	FAIL_REGEX "always g\\[0\\]\\(0\\)\\.|${_after_refusal}")
add_multiline_repl_test(early_time-explicit_refuses_session_definition_that_reads_back
	"${_calls}h\\(0\\)${_calls_end}"
	"h(y) := o1[t-1] = y" "explicit G h(0)"
	FAIL_REGEX "always h\\(0\\)\\.|${_after_refusal}")

# a head is no call: g(x, z) beside the stored g(y) that reads back calls
# nothing, so the specification is kept (fourth review: refused)
add_multiline_repl_test(early_time-explicit_head_is_no_call
	"g\\(x, z\\) := \\(x = z\\)\\. T\\.[\r\n]"
	"g(y) := o1[t-1] = y" "explicit g(x, z) := x = z. T"
	FAIL_REGEX "not rewritten")
# a head of the same name and number of arguments as the stored g(y) is
# still no call (fifth review)
add_multiline_repl_test(early_time-explicit_head_of_same_arity_is_no_call
	"g\\(x\\) := \\(x = 0\\)\\. T\\.[\r\n]"
	"g(y) := o1[t-1] = y" "explicit g(x) := x = 0. T"
	FAIL_REGEX "not rewritten|Assertion|core dumped")
# a call of the local g/2 is a call too (rewritten up to 953b123fa)
add_multiline_repl_test(early_time-explicit_call_by_arity_kept
	"${_calls}g\\(0, 1\\)${_calls_end}"
	"g(y) := o1[t-1] = y" "explicit g(x, z) := x = z. G g(0, 1)"
	FAIL_REGEX "${_after_refusal}")
# a call of a definition whose body is a term
add_multiline_repl_test(early_time-explicit_term_body_call_reads_back
	"${_calls}f\\(1\\)${_calls_end}"
	"h(y) := o1[t-1] & y" "explicit f(x) := h(x). G f(1) = 0"
	FAIL_REGEX "${_after_refusal}")
add_multiline_repl_test(early_time-explicit_term_body_call_kept
	"${_calls}f\\(1\\)${_calls_end}"
	"h(y) := o1[t] & y" "explicit f(x) := h(x). G f(1) = 0"
	FAIL_REGEX "${_after_refusal}")

# an update the data game plays (it holds a U) keeps its warning (review
# c13b-05: plan_update returned the game's result without its own report)
add_multiline_repl_test(early_time-update_with_until_warns
	"the update: o1\\[t-1\\] is read at step 0"
	STDIN "run 3 steps always (u[t] = i1[t]).\\n(o1[t-1]:sbf = 0) U (o1[t]:sbf = 1).\\nF.\\nF.\\nq\\nq\\n"
	${_early} REQUIRES ltlsynt)

add_repl_test(early_time-help
	"help explicit" "the explicit command prints a specification" NO_TRACE)
# the overview lists both commands (review c16-20)
add_repl_test(early_time-help_overview_lists_explicit_valid
	"help" "explicit_valid +the same, reading the specification as valid does"
	NO_TRACE)

# a missing history entry is reported once, by the command, and not again
# by the early-time warning
add_repl_test(early_time-missing_history_not_reported_again
	"sat %3" "History location does not exist"
	FAIL_REGEX "History location does not exist.*History location does not exist"
	NO_TRACE ${_early})

# valid reads a formula by the clauses of its negation: explicit_valid
# swaps the polarities, so the G on the left starts with the always part
# and the one on the right at its own lookback (0)
add_repl_test(early_time-explicit_valid_swaps
	"explicit_valid ((G(o1[t] = 0)) && (G(o2[t-1] = 1))) -> (G(o1[t] = 0))"
	"always \\(\\[t > 0\\] -> o1\\[t\\] = 0\\) && always \\(\\[t > 0\\] -> o2\\[t-1\\] = 1\\) -> always o1\\[t\\] = 0"
	NO_TRACE)
# and the rewrite keeps the verdict valid gives today (F: o1[0] is free on
# the left, not on the right)
add_repl_test(early_time-explicit_valid_same_verdict
	"valid always ([t > 0] -> o1[t] = 0) && always ([t > 0] -> o2[t-1] = 1) -> always o1[t] = 0"
	": F" NO_TRACE)
# Every statement starts at step 0: the formula is A && B -> A, valid
# whatever o2[t-1] reads at step 0 (it was F, o1[0] free on the left).
# Refused for now beside the read back, never F.
add_repl_test(early_time-valid_verdict_today
	"valid ((G(o1[t] = 0)) && (G(o2[t-1] = 1))) -> (G(o1[t] = 0))"
	"not supported|%1: T[\r\n]" FAIL_REGEX "%1: F|Assertion|Segmentation fault" NO_TRACE)

# a read under a past operator: its own guard, read as if the system chose
# the value before step 0
add_repl_test(early_time-explicit_past_operator
	"explicit G (o1[t] = 1 -> O (o2[t-1] = 1))"
	"T S \\(\\[t > 0\\] && o2\\[t-1\\] = 1\\)" NO_TRACE)

# shapes whose verdicts the rewrite cannot keep are refused
# a definition that no call reaches reads nothing: it is kept as written,
# whatever it reads (it was refused as a definition that reads back)
add_repl_test(early_time-explicit_keeps_an_uncalled_definition_that_reads_back
	"explicit p(x) := (o1[t-1] = x && o1[t-1] != x). T"
	"p\\(x\\) := [^\r\n]*o1\\[t-1\\] != x[^\r\n]*\\. T\\.[\r\n]"
	FAIL_REGEX "not rewritten|Assertion|core dumped" NO_TRACE)
add_repl_test(early_time-explicit_keeps_an_uncalled_typed_definition
	"explicit g(x) := o1[t-1]:sbf = x. G o1[t]:sbf = 0"
	"g\\(x\\) := [^\r\n]*o1\\[t-1\\][^\r\n]*\\. always o1\\[t\\](:sbf)? = 0\\.[\r\n]"
	FAIL_REGEX "not rewritten|Assertion|core dumped" NO_TRACE)
# its reads stay as written beside a statement that is rewritten, and so
# do those of a definition that only an uncalled definition calls
add_repl_test(early_time-explicit_keeps_uncalled_definition_beside_a_rewrite
	"explicit p(x) := o1[t-1] = x. G o2[t-1] = 0"
	"p\\(x\\) := \\(?o1\\[t-1\\] = x\\)?\\. always o2\\[t\\] = 0\\.[\r\n]"
	FAIL_REGEX "not rewritten|Assertion|core dumped" NO_TRACE)
add_repl_test(early_time-explicit_keeps_definitions_only_uncalled_ones_call
	"explicit p(x) := o1[t-1] = x. q(x) := p(x). G o2[t-1] = 0"
	"p\\(x\\) := \\(?o1\\[t-1\\] = x\\)?\\. q\\(x\\) := [^\r\n]*p\\(x\\)[^\r\n]*\\. always o2\\[t\\] = 0\\.[\r\n]"
	FAIL_REGEX "not rewritten|Assertion|core dumped" NO_TRACE)
add_repl_test(early_time-explicit_refuses_a_call_under_a_past_operator
	"explicit p(x) := (o1[t-1] = x && o1[t-1] != x). G O p(0)"
	"${_calls}p\\(0\\)${_calls_end}" FAIL_REGEX "${_after_refusal}" NO_TRACE)
add_repl_test(early_time-explicit_refuses_a_statement_under_equiv
	"explicit (G [t>0]) <-> (G ([t=0] && o2[t-1]=0))"
	"not rewritten: a statement under <->" FAIL_REGEX "${_after_refusal}" NO_TRACE)

# beside U, R, W or a past operator the engine does not start a negated
# sometimes with the always part: `G o3` starts at step 0 and the verdict is
# F today. A rewrite that guarded `G o3` from step 2 made it T, so the shape
# is refused (review c14-04)
# Every statement starts at step 0: G o3 asks o3[0] = 0 against o3[0] = 1,
# F whatever o1[t-2] reads before step 0. An until beside a read back is
# refused for now (README, rule 8), never T.
add_repl_test(early_time-negated_sometimes_beside_until_verdict_today
	"sat !(F ((o1[t-2] = 0) U (o2[t] = 1))) && (G o3[t] = 0) && (F ([t = 0] && o3[t] = 1))"
	"not supported|%1: F" FAIL_REGEX ": T|Assertion|Segmentation fault" NO_TRACE REQUIRES ltlsynt)
add_repl_test(early_time-explicit_refuses_negated_sometimes_beside_until
	"explicit !(F ((o1[t-2] = 0) U (o2[t] = 1))) && (G o3[t] = 0) && (F ([t = 0] && o3[t] = 1))"
	"not rewritten: a negated sometimes beside an until" FAIL_REGEX "${_after_refusal}" NO_TRACE)
# without such an operator the negated sometimes is an always statement:
# rewritten, and the rewrite keeps the verdict T of today
# Every statement starts at step 0: G o3 asks o3[0] = 0 against o3[0] = 1,
# F whatever o1[t-2] reads before step 0 (it was T). Refused for now, never T.
add_repl_test(early_time-negated_sometimes_alone_verdict_today
	"sat !(F o1[t-2] = 0) && (G o3[t] = 0) && (F ([t = 0] && o3[t] = 1))"
	"not supported|%1: F[\r\n]" FAIL_REGEX ": T|Assertion|Segmentation fault" NO_TRACE)
add_repl_test(early_time-explicit_negated_sometimes_alone
	"explicit !(F o1[t-2] = 0) && (G o3[t] = 0) && (F ([t = 0] && o3[t] = 1))"
	"!F \\(\\[t > 1\\] && o1\\[t-2\\] = 0\\) && always \\(\\[t > 1\\] -> o3\\[t\\] = 0\\)" NO_TRACE)
add_repl_test(early_time-negated_sometimes_alone_rewrite_verdict
	"sat !F ([t > 1] && o1[t-2] = 0) && always ([t > 1] -> o3[t] = 0) && F ([t = 0] && o3[t] = 1)"
	": T" NO_TRACE)

# a negated until asked at its own lookback is written `!always ([t = 2] ->
# ...)`, a sometimes again, so a second rewrite keeps it and the verdict F of
# today (review c14-05: `!F ([t = 2] && ...)` was taken into the always part
# by the second rewrite, which guarded `G o3` and gave T)
# Every statement starts at step 0, so both are F whatever o1[t-2] reads
# before step 0; an until beside a read back is refused for now (README,
# rule 8), never T.
add_repl_test(early_time-negated_until_verdict_today
	"sat !((o1[t-2] = 0) U (o2[t] = 1)) && (G o3[t] = 0) && (F ([t = 0] && o3[t] = 1))"
	"not supported|%1: F" FAIL_REGEX ": T|Assertion|Segmentation fault" NO_TRACE REQUIRES ltlsynt)
add_multiline_repl_test(early_time-explicit_negated_until_twice
	"!always \\(\\[t = 2\\] -> o1\\[t-2\\] = 0 U o2\\[t\\] = 1\\) && always o3\\[t\\] = 0 && F \\(\\[t = 0\\] && o3\\[t\\] = 1\\)\\..*!always \\(\\[t = 2\\] -> o1\\[t-2\\] = 0 U o2\\[t\\] = 1\\) && always o3\\[t\\] = 0 && F \\(\\[t = 0\\] && o3\\[t\\] = 1\\)\\."
	"explicit !((o1[t-2] = 0) U (o2[t] = 1)) && (G o3[t] = 0) && (F ([t = 0] && o3[t] = 1))"
	"explicit !always ([t = 2] -> o1[t-2] = 0 U o2[t] = 1) && always o3[t] = 0 && F ([t = 0] && o3[t] = 1)")
add_repl_test(early_time-negated_until_rewrite_verdict
	"sat !always ([t = 2] -> o1[t-2] = 0 U o2[t] = 1) && always o3[t] = 0 && F ([t = 0] && o3[t] = 1)"
	"not supported|%1: F" FAIL_REGEX ": T|Assertion|Segmentation fault" NO_TRACE REQUIRES ltlsynt)
# a fixed initializer split off is kept by a second rewrite, not guarded
add_repl_test(early_time-explicit_split_initializer_kept
	"explicit always o2[0] = 0 && always ([t > 0] -> o2[t] = o2[t-1])"
	"always o2\\[0\\] = 0 && always \\(\\[t > 0\\] -> o2\\[t\\] = o2\\[t-1\\]\\)\\." NO_TRACE)

# a clause takes one alternative of the disjunction and the top-level
# statements, and today its always statements start together: `G o3` starts
# at step 2 and the verdict is T. The rewrite started the alternative at 0
# and gave F, so the shape is refused
# Every statement starts at step 0, the alternatives too: o3[0] = 1 and
# o2[0] = 1 refute both, F whatever o1[t-2] reads before step 0 (it was T).
# Refused for now, never T.
add_repl_test(early_time-alternative_beside_always_part_verdict_today
	"sat ((G o3[t] = 0) || (G o2[t] = 0)) && (G o1[t-2] = 0) && (F ([t = 0] && o3[t] = 1)) && (F ([t = 0] && o2[t] = 1))"
	"not supported|%1: F[\r\n]" FAIL_REGEX ": T|Assertion|Segmentation fault" NO_TRACE)
# realizable starts the clauses as sat does, and the self-check reads the
# program of its T from the same steps: `G o3` or `G o2` from step 2, the
# witnesses at step 0
# (from step 0 both are F, as sat is; realizable takes no truth value of its
# own for a missing sample, so the read at step 0 is refused, never T)
add_repl_test(early_time-alternative_beside_always_part_realizable
	"realizable ((G o3[t] = 0) || (G o2[t] = 0)) && (G o1[t-2] = 0) && (F ([t = 0] && o3[t] = 1)) && (F ([t = 0] && o2[t] = 1))"
	"not supported|o1\\[t-2\\][^ ]* at step 0 is a read before step 0|%1: F[\r\n]" FAIL_REGEX "%1: T|contradicts itself|Assertion|Segmentation fault" NO_TRACE REQUIRES ltlsynt)
add_repl_test(early_time-alternative_beside_always_part_realizable_bv
	"realizable ((G o3[t]:bv[1] = 0) || (G o2[t]:bv[1] = 0)) && (G o1[t]:bv[1] = i1[t-2]:bv[1]) && (F ([t = 0] && o3[t]:bv[1] = 1)) && (F ([t = 0] && o2[t]:bv[1] = 1))"
	"not supported|i1\\[t-2\\][^ ]* at step 0 is a read before step 0|%1: F[\r\n]" FAIL_REGEX "%1: T|contradicts itself|Assertion|Segmentation fault" NO_TRACE REQUIRES ltlsynt bv)
add_repl_test(early_time-explicit_refuses_alternative_beside_always_part
	"explicit ((G o3[t] = 0) || (G o2[t] = 0)) && (G o1[t-2] = 0) && (F ([t = 0] && o3[t] = 1)) && (F ([t = 0] && o2[t] = 1))"
	"not rewritten: always statements that share a clause across a disjunction" FAIL_REGEX "${_after_refusal}" NO_TRACE)

# second review: a negated sometimes nested in a G statement beside an until
# (F today; the rewrite that guarded the G statements gave T)
# From step 0 it is F whatever o1[t-1] reads before step 0; refused for now
# (README, rule 8), never T.
add_repl_test(early_time-nested_negated_sometimes_verdict_today
	"sat (G !F ((o1[t-1]=0) U (o2[t]=1))) && (G o3[t]=0) && F ([t=0] && o3[t]=1)"
	"not supported|%1: F" FAIL_REGEX ": T|Assertion|Segmentation fault" NO_TRACE REQUIRES ltlsynt)
add_repl_test(early_time-explicit_refuses_nested_negated_sometimes
	"explicit (G !F ((o1[t-1]=0) U (o2[t]=1))) && (G o3[t]=0) && F ([t=0] && o3[t]=1)"
	"not rewritten: a negated sometimes beside an until" FAIL_REGEX "${_after_refusal}" NO_TRACE)
# second review: a forward read beside the alternatives of a disjunction
# moved the start (T before); every statement starts at step 0, so the
# alternatives are asked at step 0, against o3[0] = 1 and o2[0] = 1: F
add_repl_test(early_time-forward_read_beside_alternatives_verdict_today
	"sat ((G o3[t]=0) || (G o2[t]=0)) && (G o1[t+2]=0) && F ([t=0] && o3[t]=1 && o2[t]=1)"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|Assertion|Segmentation fault" NO_TRACE)
add_repl_test(early_time-explicit_refuses_forward_read_beside_alternatives
	"explicit ((G o3[t]=0) || (G o2[t]=0)) && (G o1[t+2]=0) && F ([t=0] && o3[t]=1 && o2[t]=1)"
	"not rewritten: a forward read beside an always statement" FAIL_REGEX "${_after_refusal}" NO_TRACE)

# fourth review: a forward read beside a time constraint in a disjunction.
# T: the first alternative holds at every step. The lowering delays the
# clause, and its first alternative, `G [t >= 1]`, starts at step 1 with
# the rest
add_repl_test(early_time-forward_read_beside_time_constraint_verdict_today
	"sat (G [t>=0]) || (G ([t<5] && o1[t+1]=0))"
	"%1: T[\r\n]" NO_TRACE)
# run plays it: the first alternative writes no output
add_multiline_repl_test(early_time-forward_read_beside_time_constraint_run
	"Execution step: 2[\r\n]+currently no output is specified"
	STDIN "run 3 steps (G [t>=0]) || (G ([t<5] && o1[t+1]=0)).\\nq\\nq\\n"
	FAIL_REGEX "unsat|not executable|Error")
add_repl_test(early_time-explicit_refuses_forward_read_beside_time_constraint
	"explicit (G [t>=0]) || (G ([t<5] && o1[t+1]=0))"
	"not rewritten: a forward read beside an always statement"
	FAIL_REGEX "always \\[t >= 0\\] \\|\\||${_after_refusal}" NO_TRACE)

# each alternative of a disjunction starts at its own lookback: the left
# one is not guarded (sat stays F)
add_repl_test(early_time-explicit_disjunction
	"explicit (G [t>0]) || (G ([t=0] && o2[t-1]=0))"
	"always \\[t > 0\\] \\|\\| always \\(\\[t > 0\\] -> " NO_TRACE)

# finite traces: guarded, not shifted
add_repl_test(early_time-explicit_finite_guards
	"explicit G i1[t-1]:bv[1]=0"
	"always \\(\\[t > 0\\] -> i1\\[t-1\\]" FLAGS --ltl-semantics finite NO_TRACE)

# The formula of a semantic negation is decided on its own, started at its
# own deepest read: today the reads in it do not start the always part
# around it, so the first formula is F (o2[0] is 0 and 1). explicit guarded
# the always part from step 1, which made it T; it now keeps the always
# part and writes the start of the formula of `-` into it as a guard.
add_repl_test(early_time-semantic_negation_verdict_today
	"fragment ctl_star. sat (G (o2[t] = 0 && -(G i1[t-1] = 0))) && (F ([t = 0] && o2[t] = 1))"
	"%1: F[\r\n]" NO_TRACE REQUIRES ltlsynt)
add_repl_test(early_time-explicit_semantic_negation_on_its_own
	"fragment ctl_star. explicit (G (o2[t] = 0 && -(G i1[t-1] = 0))) && (F ([t = 0] && o2[t] = 1))"
	"always \\(o2\\[t\\] = 0 && -\\(always \\(\\[t > 0\\] -> i1\\[t-1\\] = 0\\)\\)\\) && F"
	FAIL_REGEX "not rewritten" NO_TRACE)
# Today the formula of `-` starts at step 1, where its always part leaves
# o2[0] free, so it is realizable and the formula is F; from step 0 it
# would be unrealizable and the formula T. Its rewrite asks the always
# part from step 1 and is F as well.
add_repl_test(early_time-semantic_negation_reading_back_verdict_today
	"fragment ctl_star. sat G (o3[t] = 0 && -((G (o2[t] = 0 && o1[t-1] = 0)) && F ([t = 0] && o2[t] = 1)))"
	"%1: F[\r\n]" NO_TRACE REQUIRES ltlsynt)
add_repl_test(early_time-semantic_negation_rewrite_verdict
	"fragment ctl_star. sat always (o3[t] = 0 && -(always ([t > 0] -> o2[t] = 0 && o1[t-1] = 0) && F ([t = 0] && o2[t] = 1)))"
	"%1: F[\r\n]" NO_TRACE REQUIRES ltlsynt)

# The verdicts of explicit over a corpus (review c14-13): today's verdict of
# each formula, and either a refusal or a rewrite with the same verdict that
# a second rewrite keeps (tests/repl/check_explicit_verdicts.cmake)
add_test(NAME test_repl-early_time-explicit_corpus
	COMMAND ${CMAKE_COMMAND} "-DTAU=${TAU_LAUNCHER}"
		"-DCORPUS=${CMAKE_CURRENT_LIST_DIR}/../explicit_corpus.txt"
		-P "${CMAKE_CURRENT_LIST_DIR}/../check_explicit_verdicts.cmake")
set_tests_properties(test_repl-early_time-explicit_corpus PROPERTIES TIMEOUT 1800)
tau_test_mark_slow(test_repl-early_time-explicit_corpus)
tau_repl_disable_skipped(test_repl-early_time-explicit_corpus)
# the checker itself: a refusal on standard error beside a rewrite on
# standard output is no refusal (sixth review: it passed)
add_test(NAME test_repl-early_time-explicit_corpus_checker_self_test
	COMMAND ${CMAKE_COMMAND}
		"-DTAU_SCRIPT=${CMAKE_CURRENT_LIST_DIR}/../explicit_mock_tau.cmake"
		"-DCORPUS=${CMAKE_CURRENT_LIST_DIR}/../explicit_mock_corpus.txt"
		-P "${CMAKE_CURRENT_LIST_DIR}/../check_explicit_verdicts.cmake")
set_tests_properties(test_repl-early_time-explicit_corpus_checker_self_test
	PROPERTIES PASS_REGULAR_EXPRESSION "rewritten to REFUSED, then printed T\\., not refused")
# two numbered answers to one command are no verdict (seventh review: `%1:
# F` then `%2: T` passed where F was expected)
add_test(NAME test_repl-early_time-explicit_corpus_checker_two_verdicts
	COMMAND ${CMAKE_COMMAND}
		"-DTAU_SCRIPT=${CMAKE_CURRENT_LIST_DIR}/../explicit_mock_tau.cmake"
		"-DCORPUS=${CMAKE_CURRENT_LIST_DIR}/../explicit_mock_corpus_two.txt"
		-P "${CMAKE_CURRENT_LIST_DIR}/../check_explicit_verdicts.cmake")
set_tests_properties(test_repl-early_time-explicit_corpus_checker_two_verdicts
	PROPERTIES PASS_REGULAR_EXPRESSION "G o9\\[t\\] = 0: today several verdicts")
# nor is a verdict followed by any other numbered line (eighth review: `%1:
# F` then `%2: x = 0` passed where F was expected)
add_test(NAME test_repl-early_time-explicit_corpus_checker_second_numbered_line
	COMMAND ${CMAKE_COMMAND}
		"-DTAU_SCRIPT=${CMAKE_CURRENT_LIST_DIR}/../explicit_mock_tau.cmake"
		"-DCORPUS=${CMAKE_CURRENT_LIST_DIR}/../explicit_mock_corpus_three.txt"
		-P "${CMAKE_CURRENT_LIST_DIR}/../check_explicit_verdicts.cmake")
set_tests_properties(test_repl-early_time-explicit_corpus_checker_second_numbered_line
	PROPERTIES PASS_REGULAR_EXPRESSION "G o8\\[t\\] = 0: today several verdicts")

# A fixed initializer that compares with a { } constant keeps an always of
# its own, as `o2[0] = 0` does: on a trace that ends at step 0 the guard
# dropped it, and the rewrite was T under finite semantics, the formula F
add_repl_test(early_time-finite_constant_initializer_verdict_today
	"sat (G (o2[0] = {1}:sbf && o1[t] = o1[t-1])) && (F ([t = 0] && o2[t] = 0))"
	"%1: F[\r\n]" FLAGS --ltl-semantics finite NO_TRACE REQUIRES ltlsynt)
add_repl_test(early_time-explicit_finite_constant_initializer
	"explicit (G (o2[0] = {1}:sbf && o1[t] = o1[t-1])) && (F ([t = 0] && o2[t] = 0))"
	"always o2\\[0\\] = \\{ 1 \\}:sbf && always \\(\\[t > 0\\] -> o1\\[t\\] = o1\\[t-1\\]\\) && F"
	FLAGS --ltl-semantics finite FAIL_REGEX "not rewritten|Assertion|core dumped" NO_TRACE)
# So does a conjunct that holds a { } constant and no stream: guarded, the
# rewrite was T under finite semantics, the formula F
add_repl_test(early_time-finite_constant_only_conjunct_verdict_today
	"sat G ({ o1[t] = 0 }:tau = 0 && o3[t] = o3[t-1])"
	"%1: F[\r\n]" FLAGS --ltl-semantics finite NO_TRACE REQUIRES ltlsynt)
add_repl_test(early_time-explicit_finite_constant_only_conjunct
	"explicit G ({ o1[t] = 0 }:tau = 0 && o3[t] = o3[t-1])"
	"always \\{ o1\\[t\\] = 0 \\}:tau = 0 && always \\(\\[t > 0\\] -> o3\\[t\\] = o3\\[t-1\\]\\)"
	FLAGS --ltl-semantics finite FAIL_REGEX "not rewritten|Assertion|core dumped" NO_TRACE)

# fifth review: a forward read beside an alternative that holds a time
# constraint and reads no stream, with no always alternative. F: `[t < 0]`
# never holds. The lowering delays the clause, and its left alternative,
# `F [t < 1]`, starts at step 1 with the rest
add_repl_test(early_time-forward_read_beside_unread_constraint_verdict_today
	"sat (F [t<0]) || (F ([t<0] && o1[t+1]=0))"
	"%1: F[\r\n]" NO_TRACE)
add_repl_test(early_time-explicit_refuses_forward_read_beside_unread_constraint
	"explicit (F [t<0]) || (F ([t<0] && o1[t+1]=0))"
	"not rewritten: a forward read beside an alternative of a disjunction that holds a time constraint"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)

# sixth review: a call hides the clock of its definition. F from step 0
# (`h(0)` is `[t < 0]`); T before #359 and move/fwd-clause-start
add_repl_test(early_time-forward_read_beside_call_verdict_today
	"sat h(x) := [t<0]. (F h(0)) || (F ([t<0] && o1[t+1]=0))"
	"%1: F[\r\n]" NO_TRACE)
add_repl_test(early_time-explicit_refuses_forward_read_beside_call
	"explicit h(x) := [t<0]. (F h(0)) || (F ([t<0] && o1[t+1]=0))"
	"${_calls}h\\(0\\)${_calls_end}"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
# sixth review: a forward read in another top-level conjunct than the
# alternatives keeps its meaning, so the rewrite of
# `((F [t=0]) || (F [t=1])) && F(o1[t-1]=o1[t])` is kept by a second
# rewrite (it was refused)
add_multiline_repl_test(early_time-explicit_forward_read_in_another_conjunct_twice
	"\\(F \\[t = 0\\] \\|\\| F \\[t = 1\\]\\) && F o1\\[t\\] = o1\\[t\\+1\\]\\.[^%]*\\(F \\[t = 0\\] \\|\\| F \\[t = 1\\]\\) && F o1\\[t\\] = o1\\[t\\+1\\]\\."
	"explicit ((F [t=0]) || (F [t=1])) && F(o1[t-1]=o1[t])"
	"explicit (F [t = 0] || F [t = 1]) && F o1[t] = o1[t+1]"
	FAIL_REGEX "not rewritten|Assertion|core dumped")


# seventh review: `h(o2[t])` with `h(x) := [t < 0]` reads no stream (F from
# step 0; T before #359 and move/fwd-clause-start). A call is refused since the
# ninth review, also `h(0)` with `h(x) := x = 0` (rewritten up to 953b123fa)
add_repl_test(early_time-forward_read_beside_unused_argument_verdict_today
	"sat h(x) := [t<0]. (F h(o2[t])) || (F ([t<0] && o1[t+1]=0))"
	"%1: F[\r\n]" NO_TRACE)
add_repl_test(early_time-explicit_refuses_forward_read_beside_unused_argument
	"explicit h(x) := [t<0]. (F h(o2[t])) || (F ([t<0] && o1[t+1]=0))"
	"${_calls}h\\(o2\\[t\\]\\)${_calls_end}"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
add_repl_test(early_time-explicit_call_without_clock_kept
	"explicit h(x) := x = 0. (F h(0)) || (F o1[t+1]=0)"
	"${_calls}h\\(0\\)${_calls_end}"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)


# A statement with A or E in it is not shifted, and the guard explicit
# wrote into it put the path operator under `->`, where A has no sound
# reduction to LTL: sat refused the rewrite of a formula that is F. Such a
# statement is now refused when it starts after step 0.
add_repl_test(early_time-path_operator_verdict_today
	"fragment ctl_star. sat (A (o1[t-1] = 0)) && (F ([t = 0] && o1[t] = 1))"
	"%1: F[\r\n]" NO_TRACE)
add_repl_test(early_time-explicit_refuses_path_operator_started_later
	"fragment ctl_star. explicit (A (o1[t-1] = 0)) && (F ([t = 0] && o1[t] = 1))"
	"not rewritten: a path operator A or E in a statement that starts after step 0"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)

# The engine decides `-φ` before it reads A and E, so an A inside a semantic
# negation stays reduced under the guard: sat of the formula and of its
# rewrite are both T. So is an E read positively under the guard of an
# always statement.
add_repl_test(early_time-explicit_keeps_path_operator_in_semantic_negation
	"fragment ctl_star. explicit G (o2[t-1] = 0 && -(A (F i1[t] = 1)))"
	"always \\(\\[t > 0\\] -> o2\\[t-1\\] = 0 && -\\(A F i1\\[t\\] = 1\\)\\)\\."
	FAIL_REGEX "not rewritten" NO_TRACE)
add_repl_test(early_time-explicit_keeps_positive_e_under_guard
	"fragment ctl_star. explicit (G o3[t-1] = 0) && G (o2[t] = 0 && E (F o1[t] = 1))"
	"always \\(\\[t > 0\\] -> o3\\[t-1\\] = 0\\) && always \\(\\[t > 0\\] -> o2\\[t\\] = 0 && E F o1\\[t\\] = 1\\)\\."
	FAIL_REGEX "not rewritten" NO_TRACE)
add_repl_test(early_time-explicit_refuses_negated_e_under_guard
	"fragment ctl_star. explicit (G o3[t-1] = 0) && G (o2[t] = 0 && !(E (F o1[t] = 1)))"
	"not rewritten: a path operator A or E in a statement that starts after step 0"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)


# Seventh and eighth reviews: reading a call through its definitions
# missed the clock of each of the five calls below, and 253a7b4e4 printed
# each formula unchanged (T today, F from step 0); the sixth was guarded to
# F. 953b123fa expanded the calls and refused the five, but its expansion
# changed the verdict of the eight formulas of the eighth review that
# follow. Since the ninth review every formula with a definition call is
# refused, naming the first call; 953b123fa printed a rewrite of the sixth
# and of each of the eight, and refused the others with another message.
add_repl_test(early_time-explicit_refuses_call_with_clock_and_stream
	"explicit h(x):=[t<0] && o2[t]=x. (F h(0)) || (F ([t<0] && o1[t+1]=0))"
	"${_calls}h\\(0\\)${_calls_end}"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
add_repl_test(early_time-explicit_refuses_forwarded_unused_argument
	"explicit g(y):=[t<0]. h(x):=g(x). (F h(o2[t])) || (F ([t<0] && o1[t+1]=0))"
	"${_calls}h\\(o2\\[t\\]\\)${_calls_end}"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
add_repl_test(early_time-explicit_refuses_shadowed_parameter
	"explicit h(x):=[t<0] && (ex x (x=0)). (F h(o2[t])) || (F ([t<0] && o1[t+1]=0))"
	"${_calls}h\\(o2\\[t\\]\\)${_calls_end}"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
add_repl_test(early_time-explicit_refuses_swapping_recurrence
	"explicit h[0](x,y):=[t<0] && x=0. h[n](x,y):=h[n-1](y,x). (F h[1](o2[t],0)) || (F ([t<0] && o1[t+1]=0))"
	"${_calls}h\\[1\\]\\(o2\\[t\\], 0\\)${_calls_end}"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
# T today; 953b123fa printed `F [t = 0]`
add_repl_test(early_time-explicit_refuses_unused_lookback_argument
	"explicit h(x):=[t=0]. F h(o2[t-1])"
	"${_calls}h\\(o2\\[t-1\\]\\)${_calls_end}"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
# the control: the verdict today. Every statement starts at step 0, and a
# call whose body holds a time constraint beside a read before the current
# step is not decided yet: the calls are to be written out. Written out,
# the formula is F [t = 0] (the argument is unused), which holds (T on
# 953b123fa too).
add_repl_test(early_time-unused_lookback_argument_verdict_today
	"sat h(x):=[t=0]. F h(o2[t-1])"
	"not supported yet when the formula or the body reads before the current step[^\n]*write the calls out"
	NO_TRACE FAIL_REGEX "%[0-9]+: ")
add_repl_test(early_time-unused_lookback_argument_written_out_verdict_today
	"sat F [t=0]" "%1: T[\r\n]" NO_TRACE)
# eighth review, each with today's verdict and that of 953b123fa's print:
# the printer dropped the parentheses of the expanded body (F, `!F || T`
# is T)
add_repl_test(early_time-explicit_refuses_call_under_negation
	"explicit h(x):=F || T. !h(0)"
	"${_calls}h\\(0\\)${_calls_end}"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
# renaming before type inference cut the binder from its variable (F,
# `always all b1 y = y` is T)
add_repl_test(early_time-explicit_refuses_call_with_typed_binder
	"explicit h(x):=all y:tau y=x. G h(y)"
	"${_calls}h\\(y\\)${_calls_end}"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
# a free x hid the parameter left in (T, `x != 0 && x = 0` is F)
add_repl_test(early_time-explicit_refuses_call_beside_free_variable
	"explicit p(x:sbf):=x=0. x!=0 && p(0:sbf)"
	"${_calls}p\\(0(:sbf)?\\)${_calls_end}"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
# the discarded argument took the one-bit type of o1 with it (F, T after)
add_repl_test(early_time-explicit_refuses_call_that_types_a_stream
	"explicit keep(x:bv[1]):=T. keep(o1[t]:bv[1]) && o1[t]!=0 && o1[t]!=1"
	"${_calls}keep\\(o1\\[t\\](:bv\\[1\\])?\\)${_calls_end}"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
# the first of two definitions of h was taken, sat takes the second (T,
# `always F` is F)
add_repl_test(early_time-explicit_refuses_call_of_a_redefinition
	"explicit h(x):=F. h(x):=T. G h(0)"
	"${_calls}h\\(0\\)${_calls_end}"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
# the enclosing equality folds once the call is expanded (T, the guarded
# print is F)
add_repl_test(early_time-explicit_refuses_call_in_a_folding_equality
	"explicit h(x):=x. F([t=0] && h(o1[t-1])=o1[t-1])"
	"${_calls}h\\(o1\\[t-1\\]\\)${_calls_end}"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
# the recurrence lost the implicit always of its first constraint (F,
# `F [t < 1] && F [t < 1]` is T)
add_repl_test(early_time-explicit_refuses_recurrence_with_implicit_always
	"explicit h[0](x):=[t<1] && F [t<1]. h[n](x):=h[n-1](x). F h[1](0)"
	"${_calls}h\\[1\\]\\(0\\)${_calls_end}"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
# other calls 953b123fa refused with another message: a recurrence called
# without a fixed index, a definition the engine simplifies, a parameter
# with a type the call does not give
add_repl_test(early_time-explicit_refuses_fixed_point_call
	"explicit g[0](x) := x = 0. g[n](x) := g[n-1](x). G g(o1[t])"
	"${_calls}g\\(o1\\[t\\]\\)${_calls_end}"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
add_repl_test(early_time-simplified_definition_verdict_today
	"sat h(x):=x=x. (G h(o2[t-1])) && F([t=0] && o2[t] = 1) && G o2[t] = 0"
	"%1: F[\r\n]" NO_TRACE)
add_repl_test(early_time-explicit_refuses_simplified_definition
	"explicit h(x):=x=x. (G h(o2[t-1])) && F([t=0] && o2[t] = 1) && G o2[t] = 0"
	"${_calls}h\\(o2\\[t-1\\]\\)${_calls_end}"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
add_repl_test(early_time-explicit_refuses_typed_parameter
	"explicit p(x:sbf) := x = 0. G p(o1[t])"
	"${_calls}p\\(o1\\[t\\]\\)${_calls_end}"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
# tenth review: a call inside a tau constant, whose contents the parser
# keeps as text (877ce5bfa printed `always o1[t] = { {h(x):=x=0.
# h(0).}:tau != 0. }:tau.`)
add_repl_test(early_time-explicit_refuses_call_in_a_tau_constant
	"explicit G (o1[t-1] = {{h(x):=x=0. h(0).}:tau != 0.}:tau)"
	"${_calls}h\\(0\\)${_calls_end}"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
# the control: a nested tau constant without a call is rewritten as before
# (passes on 877ce5bfa too)
add_repl_test(early_time-explicit_tau_constant_without_call_kept
	"explicit G (o1[t-1] = {{o2[t] = 0.}:tau != 0.}:tau)"
	"always o1\\[t\\] = \\{ \\{o2\\[t\\] = 0\\.\\}:tau != 0\\. \\}:tau\\.[\r\n]"
	FAIL_REGEX "not rewritten|Assertion|core dumped" NO_TRACE)

# A { } constant is refused when the specification it holds reads a stream
# before the current step, read as a tree: in its main formula, in a
# definition that formula calls, or in a constant inside them. The text
# test before it refused the index of a recurrence, written or stored
# (2be6c5d80: "not rewritten: a { } constant that reads back"), a
# definition no formula calls and the text of another algebra, and it
# missed a read split by a comment.
set(_recurrence "\\{ ?f\\[0\\]\\(x\\) := \\(?x = 0\\)?\\. f\\[n\\]\\(x\\) := f\\[n-1\\]\\(x\\)\\. T ?\\}:tau != 0\\.[\r\n]")
add_repl_test(early_time-explicit_keeps_recurrence_in_a_tau_constant
	"explicit { f[0](x) := x = 0. f[n](x) := f[n-1](x). T }:tau != 0"
	"${_recurrence}"
	FAIL_REGEX "not rewritten|Assertion|core dumped" NO_TRACE)
# the rewrite of a stored formula is printed from its value, without a
# final period, on a line of its own: the input and the history entry
# (`%1: ...`) do not start a line with it
add_multiline_repl_test(early_time-explicit_keeps_recurrence_in_a_stored_tau_constant
	"[\r\n]\\{ f\\[0\\]\\(x\\) := \\(?x = 0\\)?\\. f\\[n\\]\\(x\\) := f\\[n-1\\]\\(x\\)\\. T \\}:tau != 0[\r\n]"
	"{ f[0](x) := x = 0. f[n](x) := f[n-1](x). T }:tau != 0." "explicit %1"
	FAIL_REGEX "not rewritten|Assertion|core dumped")
add_repl_test(early_time-explicit_keeps_tau_constant_with_uncalled_definition
	"explicit { p(x) := o1[t-1] = x. T }:tau != 0"
	"\\{ p\\(x\\) := o1\\[t-1\\] = x\\. T \\}:tau != 0\\.[\r\n]"
	FAIL_REGEX "not rewritten|Assertion|core dumped" NO_TRACE)
add_repl_test(early_time-explicit_keeps_constant_of_another_algebra
	"explicit G o1[t]:nlang = { o1[t-1] = 0 }:nlang"
	"always o1\\[t\\](:nlang)? = \\{ o1\\[t-1\\] = 0 \\}:nlang\\.[\r\n]"
	FAIL_REGEX "not rewritten|Assertion|core dumped" NO_TRACE REQUIRES nlang)
# nor does call-like text in it count as a definition call: it refused
# the rewrite, naming h(0); both statements shift together
add_repl_test(early_time-explicit_call_like_text_of_another_algebra
	"explicit (G o2[t-1] = 0) && (G o1[t]:nlang = { h(0) }:nlang)"
	"always o2\\[t\\] = 0 && always o1\\[t\\+1\\](:nlang)? = \\{ h\\(0\\) \\}:nlang\\.[\r\n]"
	FAIL_REGEX "not rewritten|Assertion|core dumped" NO_TRACE REQUIRES nlang)
# the same text written without the type of the constant: inference types
# it as nlang from the stream it is compared with, so it holds no call
# (it was read as tau and refused as a call of h); written with the type
# of tau it is a specification, and its call is refused
add_repl_test(early_time-explicit_call_like_text_typed_by_inference
	"explicit (G o2[t-1] = 0) && (G o1[t]:nlang = { h(0) })"
	"always o2\\[t\\] = 0 && always o1\\[t\\+1\\](:nlang)? = \\{ h\\(0\\) \\}(:nlang)?\\.[\r\n]"
	FAIL_REGEX "not rewritten|Assertion|core dumped" NO_TRACE REQUIRES nlang)
# (h is defined: a call of no definition leaves the constant open, and it is
# refused as a constant that is not closed before explicit reads it)
add_repl_test(early_time-explicit_refuses_call_in_a_tau_typed_constant
	"h(x:sbf) := x = 0. explicit (G o2[t-1] = 0) && (G o1[t]:tau = { h(0) })"
	"${_calls}h\\(0\\)${_calls_end}"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
# `sat` of it is T today; read back from step 0 it is F
add_multiline_repl_test(early_time-explicit_refuses_read_back_split_by_a_comment
	"not rewritten: a \\{ \\} constant that reads back"
	"explicit { o1[t # c" "- 1] = 0 }:tau != 0."
	FAIL_REGEX "${_after_refusal}")
# a stored constant whose formula calls a definition is read from its
# value: its call is refused as the call of the same constant written is
# (refused on 2be6c5d80 too, as a constant that reads back)
add_multiline_repl_test(early_time-explicit_refuses_stored_call_that_reads_back
	"${_calls}q\\(0\\)${_calls_end}"
	"{ q(x) := o1[t-1] = x. G q(0) }:tau != 0." "explicit %1"
	FAIL_REGEX "${_after_refusal}")
# a call that reads nothing too: the stored constant was rewritten, the
# same constant written was refused
add_multiline_repl_test(early_time-explicit_refuses_stored_call
	"${_calls}h\\(0\\)${_calls_end}"
	"{ h(x) := x = 0. h(0). }:tau != 0." "explicit %1"
	FAIL_REGEX "${_after_refusal}")

# A forward read moves forward with the always part, as a read back does
add_repl_test(early_time-explicit_shifts_a_forward_read
	"explicit G o1[t+1] = o2[t-1]"
	"always o1\\[t\\+2\\] = o2\\[t\\]\\.[\r\n]" FAIL_REGEX "${_after_refusal}" NO_TRACE)
# the operands of T: the left one is asked from step 1 on, so one step back
# is covered there; the right one is asked at every step and is guarded
add_repl_test(early_time-explicit_trigger_left_operand
	"explicit G ((o1[t-1] = 0) T (o2[t] = 1))"
	"always \\(\\[t > 0\\] -> o1\\[t-1\\] = 0 T o2\\[t\\] = 1\\)\\.[\r\n]"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
add_repl_test(early_time-explicit_trigger_right_operand
	"explicit G ((o1[t] = 0) T (o2[t-1] = 1))"
	"always \\(\\[t > 0\\] -> o1\\[t\\] = 0 T \\(\\[t > 0\\] -> o2\\[t-1\\] = 1\\)\\)\\.[\r\n]"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
# an S that no step asks keeps the guard of its operand
add_repl_test(early_time-explicit_since_asked_at_no_step
	"explicit G ([t < 0] -> (o1[t] = 0 S o2[t-1] = 1))"
	"always \\(\\[t < 0\\] -> o1\\[t\\] = 0 S \\(\\[t > 0\\] && o2\\[t-1\\] = 1\\)\\)\\.[\r\n]"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
# the fixed initializers stay together in an always of their own
add_repl_test(early_time-explicit_split_two_initializers
	"explicit always (o2[0] = 0 && o3[0] = 0 && o2[t] = o2[t-1])"
	"always \\(o2\\[0\\] = 0 && o3\\[0\\] = 0\\) && always \\(\\[t > 0\\] -> o2\\[t\\] = o2\\[t-1\\]\\)\\.[\r\n]"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
# an until that cannot shift (a time constraint in it) is asked at its own
# lookback
add_repl_test(early_time-explicit_until_with_a_time_constraint
	"explicit ((o1[t-1] = 0 && [t > 0]) U (o2[t] = 1))"
	"F \\(\\[t = 1\\] && \\(o1\\[t-1\\] = 0 && \\[t > 0\\]\\) U o2\\[t\\] = 1\\)\\.[\r\n]"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
add_repl_test(early_time-explicit_weak_until_shifts
	"explicit ((o1[t-1] = 0) W (o2[t] = 1))"
	"o1\\[t\\] = 0 W o2\\[t\\+1\\] = 1\\.[\r\n]" FAIL_REGEX "${_after_refusal}" NO_TRACE)
# beside an until that reads back, a bare conjunct under <->, ^^, ?: or <-
# keeps its place
foreach(_case
		"equiv|o3[t] = 0 <-> o4[t] = 0|o3\\[t\\] = 0 <-> o4\\[t\\] = 0"
		"xor|o3[t] = 0 ^^ o4[t] = 0|o3\\[t\\] = 0 \\^\\^ o4\\[t\\] = 0"
		"conditional|o3[t] = 0 ? o4[t] = 0 : o5[t] = 0|o3\\[t\\] = 0 [?] o4\\[t\\] = 0 : o5\\[t\\] = 0"
		"rimply|o3[t] = 0 <- o4[t] = 0|o3\\[t\\] = 0 <- o4\\[t\\] = 0")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _what)
	list(GET _case 1 _conjunct)
	list(GET _case 2 _printed)
	add_repl_test(early_time-explicit_until_beside_${_what}
		"explicit ((o1[t-1] = 0) U (o2[t] = 1)) && (${_conjunct})"
		"o1\\[t\\] = 0 U o2\\[t\\+1\\] = 1 && \\(${_printed}\\)\\.[\r\n]"
		FAIL_REGEX "${_after_refusal}" NO_TRACE)
endforeach()
# a conditional with a clock beside the always part is guarded with it
add_repl_test(early_time-explicit_conditional_beside_the_always_part
	"explicit (G o1[t-1] = 0) && ([t = 0] ? o2[t] = 0 : o2[t] = 1)"
	"always \\(\\[t > 0\\] -> o1\\[t-1\\] = 0\\) && always \\(\\[t > 0\\] -> \\(\\[t = 0\\] [?] o2\\[t\\] = 0 : o2\\[t\\] = 1\\)\\)\\.[\r\n]"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
# alternatives start at their own lookback; under <- the antecedent is read
# negated
add_repl_test(early_time-explicit_alternatives_at_their_own_lookbacks
	"explicit (G o1[t-2] = 0) || (G o2[t-1] = 0)"
	"always \\(\\[t > 1\\] -> o1\\[t-2\\] = 0\\) \\|\\| always \\(\\[t > 0\\] -> o2\\[t-1\\] = 0\\)\\.[\r\n]"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
add_repl_test(early_time-explicit_reverse_implication
	"explicit (G o1[t] = 0) <- (G o2[t-1] = 0)"
	"always o1\\[t\\] = 0 <- always \\(\\[t > 0\\] -> o2\\[t-1\\] = 0\\)\\.[\r\n]"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
add_repl_test(early_time-explicit_negated_conjunction
	"explicit !((G o1[t-1] = 0) && (F o2[t] = 1))"
	"!\\(always \\(\\[t > 0\\] -> o1\\[t-1\\] = 0\\) && F o2\\[t\\] = 1\\)\\.[\r\n]"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
# definitions that no formula calls and stream definitions are kept
add_repl_test(early_time-explicit_keeps_a_term_definition
	"explicit f(x) := x'. G o1[t-1] = 0"
	"f\\(x\\) := x'\\. always o1\\[t\\] = 0\\.[\r\n]" FAIL_REGEX "${_after_refusal}" NO_TRACE)
add_repl_test(early_time-explicit_keeps_an_uncalled_definition
	"explicit p(x) := x = 0. G o1[t-1] = 0"
	"p\\(x\\) := \\(x = 0\\)\\. always o1\\[t\\] = 0\\.[\r\n]" FAIL_REGEX "${_after_refusal}" NO_TRACE)
add_repl_test(early_time-explicit_keeps_a_stream_definition
	"explicit i1 : sbf := in console. G o1[t-1] = i1[t]"
	"i1:sbf := in console\\. always o1\\[t\\] = i1\\[t\\+1\\]\\.[\r\n]"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
# a definition with a past operator that no call reaches is kept too (it
# was refused)
add_repl_test(early_time-explicit_keeps_an_uncalled_definition_with_a_past_operator
	"explicit p(x) := O (o1[t] = x). T"
	"p\\(x\\) := [^\r\n]*o1\\[t\\] = x[^\r\n]*\\. T\\.[\r\n]"
	FAIL_REGEX "not rewritten|Assertion|core dumped" NO_TRACE)
# the refusals of the statements explicit does not start
add_repl_test(early_time-explicit_refuses_statements_under_xor
	"explicit (G o1[t] = 0) ^^ (G o2[t-1] = 0)"
	"not rewritten: a statement under <->, \\^\\^ or [?]:" FAIL_REGEX "${_after_refusal}" NO_TRACE)
add_repl_test(early_time-explicit_refuses_a_statement_under_a_path_operator
	"fragment ctl_star. explicit A (G o1[t-1] = 0)"
	"not rewritten: a statement under a quantifier or a path operator"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
add_repl_test(early_time-explicit_refuses_two_statements_in_an_alternative
	"explicit ((G o1[t] = 0) && (G o2[t-1] = 0)) || (G o3[t] = 0)"
	"not rewritten: two statements in one alternative of a disjunction"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
# read as valid, the conjuncts are the alternatives of the negation
add_repl_test(early_time-explicit_valid_refuses_forward_read_beside_unread_constraint
	"explicit_valid (G [t<0]) && (G ([t<0] && o1[t+1]=0))"
	"not rewritten: a forward read beside an alternative of a disjunction that holds a time constraint and reads no stream"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
# read as valid, a bare read back on the left of -> is a top-level conjunct
# of the negation, an always statement as in a sat formula: it is written
# with its start, not refused (the G beside it starts with it)
add_repl_test(early_time-explicit_valid_bare_read_back_conjunct
	"explicit_valid (o1[t-1] = 0 && (G o2[t] = 0)) -> (G o3[t] = 0)"
	"always \\(\\[t > 0\\] -> o1\\[t-1\\] = 0\\)"
	FAIL_REGEX "not rewritten|${_after_refusal}" NO_TRACE)
# control: the same shape read as sat is rewritten
add_repl_test(early_time-explicit_sat_bare_read_back_conjunct
	"explicit (o1[t-1] = 0 && (G o2[t] = 0))"
	"o1\\[t\\] = 0 && always o2\\[t\\+1\\] = 0"
	FAIL_REGEX "not rewritten|${_after_refusal}" NO_TRACE)
# the parse-time scoping check reads the argument of explicit_valid by the
# clauses of its negation too: a bare read back that is a conjunct of the
# negation passes it, also when the root is the negation, and is written
# with its start (shifted or guarded)
add_repl_test(early_time-explicit_valid_bare_read_back_under_negation
	"explicit_valid !(o1[t-1] = 0 && (G o2[t] = 0))"
	"o1\\[t\\] = 0|\\[t > 0\\] -> o1\\[t-1\\] = 0"
	FAIL_REGEX "not rewritten|must be scoped|semantic error|${_after_refusal}"
	NO_TRACE)
# control: valid itself still reads its formula as written, where the bare
# read back stands beside G unscoped (refused as too open by the time check,
# which runs first, or as unscoped by the scoping check)
add_repl_test(early_time-valid_bare_read_back_conjunct_still_refused
	"valid (o1[t-1] = 0 && (G o2[t] = 0)) -> (G o3[t] = 0)"
	"(must be scoped by a temporal quantifier|Specification is too open[^\r\n]*) \\(value=o1\\[t-1\\]"
	FAIL_REGEX "%1: [TF]" NO_TRACE)
# control: read as valid, a bare read back on the left of -> inside a
# disjunction is no conjunct of the negation, so no reading scopes it: the
# scoping check refuses it, as it does the same alternative read as sat
add_repl_test(early_time-explicit_valid_refuses_bare_read_back_in_alternative
	"explicit_valid ((o2[t-1] = 0) || (G o3[t] = 0)) -> (G o1[t] = 0)"
	"must be scoped by a temporal quantifier \\(value=o2\\[t-1\\]"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
# a path operator read with both polarities, under <->, ^^ or the condition
# of ?:, or read negated on the left of <-, is refused under a guard
foreach(_case
		"equiv|(E F o1[t] = 1) <-> o4[t] = 0"
		"xor|(A F o1[t] = 1) ^^ o4[t] = 0"
		"conditional|(E F o1[t] = 1) ? o4[t] = 0 : o5[t] = 0"
		"rimply|o4[t] = 0 <- (E F o1[t] = 1)")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _what)
	list(GET _case 1 _inner)
	add_repl_test(early_time-explicit_refuses_path_operator_under_${_what}
		"fragment ctl_star. explicit (G o3[t-1] = 0) && G (o2[t] = 0 && (${_inner}))"
		"not rewritten: a path operator A or E in a statement that starts after step 0"
		FAIL_REGEX "${_after_refusal}" NO_TRACE)
endforeach()
