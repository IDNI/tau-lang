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
set(_after_refusal "not rewritten[^\r\n]*[\r\n]+[^\r\n]*\\.([\r\n]|$)|Assertion|Segmentation fault|terminate called|core dumped")
set(_warn "o1\\[t-1\\] is read at step 0, where it does not exist; the atom is false there")
# the line before a rewrite whose calls were expanded (eighth review)
set(_expanded "every call expanded by its definition, the definitions left out:[\r\n]+")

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

# the warning, with both forms, while switched on
add_repl_test(early_time-warning_when_switched_on
	"sat G o1[t-1] = 0"
	"${_warn}\\.\n  If you mean it from step 1 on, write: always \\(\\[t > 0\\] -> o1\\[t-1\\] = 0\\)\n  or shifted forward: always o1\\[t\\] = 0"
	NO_TRACE ${_early})

# the warning changes no verdict
add_repl_test(early_time-same_verdict_switched_on
	"sat (G o1[t-1] = 0) && (F o2[t] = 1)" ": T" NO_TRACE ${_early})
add_repl_test(early_time-same_unsat_verdict_switched_on
	"sat (G o1[t-1] = 0) && (G o1[t] = 1)" ": F" NO_TRACE ${_early})

# off by default
add_repl_test(early_time-no_warning_by_default
	"sat G o1[t-1] = 0" ": T" FAIL_REGEX "does not exist|Error" NO_TRACE)

# a value of the switch other than 1 or 0 is reported, not silently off
# (review c14-03, c16-08)
add_repl_test(early_time-switch_bad_value_reported
	"sat G o1[t-1] = 0"
	"TAU_EARLY_TIME_WARNINGS_TEMPORARY=true is neither 1 nor 0" NO_TRACE
	ENV TAU_EARLY_TIME_WARNINGS_TEMPORARY=true)
add_repl_test(early_time-switch_zero_is_off
	"sat G o1[t-1] = 0" ": T"
	FAIL_REGEX "does not exist|neither 1 nor 0|Error" NO_TRACE
	ENV TAU_EARLY_TIME_WARNINGS_TEMPORARY=0)

# covered reads: no warning
add_repl_test(early_time-guarded_read_no_warning
	"sat G ([t > 0] -> o1[t-1] = 0)" ": T"
	FAIL_REGEX "does not exist|Error" NO_TRACE ${_early})
add_repl_test(early_time-forward_read_no_warning
	"sat G o1[t+1] = o1[t]" ": T"
	FAIL_REGEX "does not exist|Error" NO_TRACE ${_early})

# a past operator does not keep the bound
add_repl_test(early_time-past_operator_needs_its_own_guard
	"sat G ([t > 0] -> H (o1[t-1] = 0))"
	"o1\\[t-1\\] is read at step 0" NO_TRACE ${_early})

# the left operand of S is never asked at step 0, so one step back is
# covered there: no warning (review c14-02)
# an S asked only at step 0 asks only its right operand (second review)
add_repl_test(early_time-since_asked_at_step_0_no_warning
	"sat G ([t = 0] -> ((o1[t-2] = 0) S (o2[t] = 1)))" ": T"
	FAIL_REGEX "does not exist|Error" NO_TRACE ${_early})
add_repl_test(early_time-left_of_since_no_warning
	"sat G ([t > 0] -> (o1[t-1] = 0 S o1[t] = 1))" ": T"
	FAIL_REGEX "does not exist|Error" NO_TRACE ${_early})

# a definition body, and the other commands that take a specification
add_multiline_repl_test(early_time-definition_warns
	"o1\\[t-1\\] is read at step 0"
	"p(x) := o1[t-1] = x" ${_early})
add_repl_test(early_time-normalize_warns
	"normalize G o1[t-1] = 0" "${_warn}" NO_TRACE ${_early})
add_repl_test(early_time-run_warns
	"run 1 steps G o1[t-1] = 0" "${_warn}" NO_TRACE ${_early})

# a definition stored in the session is part of the specification, as for
# sat (review c16-16: explicit refused "a call of g, whose definition is not
# in the specification"); one that reads back is still refused. The call is
# expanded, and the expansion rewritten (eighth review)
add_multiline_repl_test(early_time-explicit_reads_session_definitions
	"${_expanded}always o1\\[t\\] = 0\\.[\r\n]"
	"g(y) := y = 0" "explicit G g(o1[t-1])"
	FAIL_REGEX "not rewritten|Assertion|core dumped")
# a local g/2 does not hide the stored g/1 that reads back (second review)
add_multiline_repl_test(early_time-explicit_resolves_session_definition_by_arity
	"not rewritten: a definition that reads back, g"
	"g(y) := o1[t-1] = y" "explicit g(x, z) := x = z. G g(0)"
	FAIL_REGEX "always g\\(0\\)\\.|${_after_refusal}")
# nor do g(y) and h(1) hide a stored g[0](y) or h(0) (third review: the
# formula was printed unchanged, T today and F from step 0)
add_multiline_repl_test(early_time-explicit_sees_indexed_session_head
	"not rewritten: a definition that reads back, g"
	"g[0](y) := o1[t-1] = y" "explicit g(y) := y = 0. G g[0](0)"
	FAIL_REGEX "always g\\[0\\]\\(0\\)\\.|${_after_refusal}")
add_multiline_repl_test(early_time-explicit_sees_pattern_session_head
	"not rewritten: a definition that reads back, h"
	"h(0) := o1[t-1] = 0" "explicit h(1) := T. G h(0)"
	FAIL_REGEX "always h\\(0\\)\\.|${_after_refusal}")
add_multiline_repl_test(early_time-explicit_refuses_session_definition_that_reads_back
	"not rewritten: a definition that reads back, h"
	"h(y) := o1[t-1] = y" "explicit G h(0)"
	FAIL_REGEX "always h\\(0\\)\\.|${_after_refusal}")

# a head is no call: g(x, z) beside the stored g(y) that reads back calls
# nothing, so the specification is kept (fourth review: refused)
add_multiline_repl_test(early_time-explicit_head_is_no_call
	"${_expanded}T\\.[\r\n]"
	"g(y) := o1[t-1] = y" "explicit g(x, z) := x = z. T"
	FAIL_REGEX "not rewritten")
# Each of the two corrections of the fourth review alone (fifth review):
# a head of the same name and number of arguments as the stored g(y) is
# still no call (refused when heads are read as calls) ...
add_multiline_repl_test(early_time-explicit_head_of_same_arity_is_no_call
	"${_expanded}T\\.[\r\n]"
	"g(y) := o1[t-1] = y" "explicit g(x) := x = 0. T"
	FAIL_REGEX "not rewritten|Assertion|core dumped")
# ... and a call g(0, 1) is a call of the local g/2, not of the stored g/1
# (refused when a call is matched by its name alone)
add_multiline_repl_test(early_time-explicit_call_by_arity_kept
	"${_expanded}always 0 = 1\\.[\r\n]"
	"g(y) := o1[t-1] = y" "explicit g(x, z) := x = z. G g(0, 1)"
	FAIL_REGEX "not rewritten|Assertion|core dumped")
# a definition whose body is a term calls what its body calls (fifth
# review: the stored h was not collected, and the refusal named a call
# "whose definition is not in the specification")
add_multiline_repl_test(early_time-explicit_term_body_call_reads_back
	"not rewritten: a definition that reads back, h"
	"h(y) := o1[t-1] & y" "explicit f(x) := h(x). G f(1) = 0"
	FAIL_REGEX "${_after_refusal}|whose definition is not")
add_multiline_repl_test(early_time-explicit_term_body_call_kept
	"${_expanded}always o1\\[t\\]1 = 0\\.[\r\n]"
	"h(y) := o1[t] & y" "explicit f(x) := h(x). G f(1) = 0"
	FAIL_REGEX "not rewritten|Assertion|core dumped")

# an update the data game plays (it holds a U) keeps its warning (review
# c13b-05: plan_update returned the game's result without its own report)
add_multiline_repl_test(early_time-update_with_until_warns
	"the update: o1\\[t-1\\] is read at step 0"
	STDIN "run 3 steps u[t] = i1[t].\\n(o1[t-1]:sbf = 0) U (o1[t]:sbf = 1).\\nF.\\nF.\\nq\\nq\\n"
	${_early})

add_repl_test(early_time-help
	"help explicit" "the explicit command prints a specification" NO_TRACE)
# the overview lists both commands (review c16-20)
add_repl_test(early_time-help_overview_lists_explicit_valid
	"help" "explicit_valid +the same, reading the specification as valid does"
	NO_TRACE)

# a missing history entry is reported by the command, not again by the
# early-time warning (review c16-03: three reports with the switch on, two
# without)
add_repl_test(early_time-missing_history_not_reported_again
	"sat %3" "History location does not exist"
	FAIL_REGEX "History location does not exist.*History location does not exist.*History location does not exist"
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
add_repl_test(early_time-valid_verdict_today
	"valid ((G(o1[t] = 0)) && (G(o2[t-1] = 1))) -> (G(o1[t] = 0))"
	": F" NO_TRACE)

# a read under a past operator: its own guard, read as if the system chose
# the value before step 0
add_repl_test(early_time-explicit_past_operator
	"explicit G (o1[t] = 1 -> O (o2[t-1] = 1))"
	"T S \\(\\[t > 0\\] && o2\\[t-1\\] = 1\\)" NO_TRACE)

# shapes whose verdicts the rewrite cannot keep are refused
add_repl_test(early_time-explicit_refuses_a_definition_that_reads_back
	"explicit p(x) := (o1[t-1] = x && o1[t-1] != x). G O p(0)"
	"not rewritten: a definition that reads back" FAIL_REGEX "${_after_refusal}" NO_TRACE)
add_repl_test(early_time-explicit_refuses_a_statement_under_equiv
	"explicit (G [t>0]) <-> (G ([t=0] && o2[t-1]=0))"
	"not rewritten: a statement under <->" FAIL_REGEX "${_after_refusal}" NO_TRACE)

# beside U, R, W or a past operator the engine does not start a negated
# sometimes with the always part: `G o3` starts at step 0 and the verdict is
# F today. A rewrite that guarded `G o3` from step 2 made it T, so the shape
# is refused (review c14-04)
add_repl_test(early_time-negated_sometimes_beside_until_verdict_today
	"sat !(F ((o1[t-2] = 0) U (o2[t] = 1))) && (G o3[t] = 0) && (F ([t = 0] && o3[t] = 1))"
	": F" NO_TRACE)
add_repl_test(early_time-explicit_refuses_negated_sometimes_beside_until
	"explicit !(F ((o1[t-2] = 0) U (o2[t] = 1))) && (G o3[t] = 0) && (F ([t = 0] && o3[t] = 1))"
	"not rewritten: a negated sometimes beside an until" FAIL_REGEX "${_after_refusal}" NO_TRACE)
# without such an operator the negated sometimes is an always statement:
# rewritten, and the rewrite keeps the verdict T of today
add_repl_test(early_time-negated_sometimes_alone_verdict_today
	"sat !(F o1[t-2] = 0) && (G o3[t] = 0) && (F ([t = 0] && o3[t] = 1))"
	": T" NO_TRACE)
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
add_repl_test(early_time-negated_until_verdict_today
	"sat !((o1[t-2] = 0) U (o2[t] = 1)) && (G o3[t] = 0) && (F ([t = 0] && o3[t] = 1))"
	": F" NO_TRACE)
add_multiline_repl_test(early_time-explicit_negated_until_twice
	"!always \\(\\[t = 2\\] -> o1\\[t-2\\] = 0 U o2\\[t\\] = 1\\) && always o3\\[t\\] = 0 && F \\(\\[t = 0\\] && o3\\[t\\] = 1\\)\\..*!always \\(\\[t = 2\\] -> o1\\[t-2\\] = 0 U o2\\[t\\] = 1\\) && always o3\\[t\\] = 0 && F \\(\\[t = 0\\] && o3\\[t\\] = 1\\)\\."
	"explicit !((o1[t-2] = 0) U (o2[t] = 1)) && (G o3[t] = 0) && (F ([t = 0] && o3[t] = 1))"
	"explicit !always ([t = 2] -> o1[t-2] = 0 U o2[t] = 1) && always o3[t] = 0 && F ([t = 0] && o3[t] = 1)")
add_repl_test(early_time-negated_until_rewrite_verdict
	"sat !always ([t = 2] -> o1[t-2] = 0 U o2[t] = 1) && always o3[t] = 0 && F ([t = 0] && o3[t] = 1)"
	": F" NO_TRACE)
# a fixed initializer split off is kept by a second rewrite, not guarded
add_repl_test(early_time-explicit_split_initializer_kept
	"explicit always o2[0] = 0 && always ([t > 0] -> o2[t] = o2[t-1])"
	"always o2\\[0\\] = 0 && always \\(\\[t > 0\\] -> o2\\[t\\] = o2\\[t-1\\]\\)\\." NO_TRACE)

# a clause takes one alternative of the disjunction and the top-level
# statements, and today its always statements start together: `G o3` starts
# at step 2 and the verdict is T. The rewrite started the alternative at 0
# and gave F, so the shape is refused
add_repl_test(early_time-alternative_beside_always_part_verdict_today
	"sat ((G o3[t] = 0) || (G o2[t] = 0)) && (G o1[t-2] = 0) && (F ([t = 0] && o3[t] = 1)) && (F ([t = 0] && o2[t] = 1))"
	": T" NO_TRACE)
add_repl_test(early_time-explicit_refuses_alternative_beside_always_part
	"explicit ((G o3[t] = 0) || (G o2[t] = 0)) && (G o1[t-2] = 0) && (F ([t = 0] && o3[t] = 1)) && (F ([t = 0] && o2[t] = 1))"
	"not rewritten: always statements that share a clause across a disjunction" FAIL_REGEX "${_after_refusal}" NO_TRACE)

# second review: a negated sometimes nested in a G statement beside an until
# (F today; the rewrite that guarded the G statements gave T)
add_repl_test(early_time-nested_negated_sometimes_verdict_today
	"sat (G !F ((o1[t-1]=0) U (o2[t]=1))) && (G o3[t]=0) && F ([t=0] && o3[t]=1)"
	": F" NO_TRACE)
add_repl_test(early_time-explicit_refuses_nested_negated_sometimes
	"explicit (G !F ((o1[t-1]=0) U (o2[t]=1))) && (G o3[t]=0) && F ([t=0] && o3[t]=1)"
	"not rewritten: a negated sometimes beside an until" FAIL_REGEX "${_after_refusal}" NO_TRACE)
# second review: a forward read beside the alternatives of a disjunction
# moves today's start (T today; the formula kept as it is means F from step 0)
add_repl_test(early_time-forward_read_beside_alternatives_verdict_today
	"sat ((G o3[t]=0) || (G o2[t]=0)) && (G o1[t+2]=0) && F ([t=0] && o3[t]=1 && o2[t]=1)"
	": T" NO_TRACE)
add_repl_test(early_time-explicit_refuses_forward_read_beside_alternatives
	"explicit ((G o3[t]=0) || (G o2[t]=0)) && (G o1[t+2]=0) && F ([t=0] && o3[t]=1 && o2[t]=1)"
	"not rewritten: a forward read beside an always statement" FAIL_REGEX "${_after_refusal}" NO_TRACE)

# fourth review: a forward read beside a time constraint in a disjunction.
# F today; the formula kept as it is means T from step 0 (its first
# alternative holds at every step)
add_repl_test(early_time-forward_read_beside_time_constraint_verdict_today
	"sat (G [t>=0]) || (G ([t<5] && o1[t+1]=0))"
	"%1: F[\r\n]" NO_TRACE)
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

# fifth review: a forward read beside an alternative that holds a time
# constraint and reads no stream, with no always alternative. T today: the
# lowering delays the clause, the left alternative becomes `F [t < 1]` and
# starts at step 0. The formula kept as it is means F from step 0 (`[t < 0]`
# never holds), so the rewrite refuses it
add_repl_test(early_time-forward_read_beside_unread_constraint_verdict_today
	"sat (F [t<0]) || (F ([t<0] && o1[t+1]=0))"
	"%1: T[\r\n]" NO_TRACE)
add_repl_test(early_time-explicit_refuses_forward_read_beside_unread_constraint
	"explicit (F [t<0]) || (F ([t<0] && o1[t+1]=0))"
	"not rewritten: a forward read beside an alternative of a disjunction that holds a time constraint"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)

# sixth review: a call hides the clock of its definition. T today, F from
# step 0 (`h(0)` is `[t < 0]`); kept unchanged before
add_repl_test(early_time-forward_read_beside_call_verdict_today
	"sat h(x) := [t<0]. (F h(0)) || (F ([t<0] && o1[t+1]=0))"
	"%1: T[\r\n]" NO_TRACE)
add_repl_test(early_time-explicit_refuses_forward_read_beside_call
	"explicit h(x) := [t<0]. (F h(0)) || (F ([t<0] && o1[t+1]=0))"
	"not rewritten: a call whose expansion the engine does not decide today, h\\(0\\): it stands in a clause that reads forward"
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


# seventh review: a call reads a stream only through its body. `h(o2[t])`
# with `h(x) := [t < 0]` reads none (T today, F from step 0; kept
# unchanged before), and `h(0)` with `h(x) := x = 0` holds no clock (a
# safe rewrite, refused before)
add_repl_test(early_time-forward_read_beside_unused_argument_verdict_today
	"sat h(x) := [t<0]. (F h(o2[t])) || (F ([t<0] && o1[t+1]=0))"
	"%1: T[\r\n]" NO_TRACE)
add_repl_test(early_time-explicit_refuses_forward_read_beside_unused_argument
	"explicit h(x) := [t<0]. (F h(o2[t])) || (F ([t<0] && o1[t+1]=0))"
	"not rewritten: a call whose expansion the engine does not decide today, h\\(o2\\[t\\]\\): it stands in a clause that reads forward"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
add_repl_test(early_time-explicit_call_without_clock_kept
	"explicit h(x) := x = 0. (F h(0)) || (F o1[t+1]=0)"
	"${_expanded}F 0 = 0 \\|\\| F o1\\[t\\+1\\] = 0\\.[\r\n]"
	FAIL_REGEX "not rewritten|Assertion|core dumped" NO_TRACE)


# Eighth review: explicit read a call through its definitions and missed
# five clocks. Every call is now expanded first, and the analysis reads the
# expansion. In each formula below both alternatives need a negative time,
# so each means F from step 0, while today it is T: the parse lowers the
# forward read o1[t+1] and delays the clause before it expands the call,
# and so the body of the definition is not delayed with it. The expansion
# read again would be delayed, so each is refused. On 253a7b4e4 each was
# printed unchanged.
add_repl_test(early_time-explicit_refuses_call_with_clock_and_stream
	"explicit h(x):=[t<0] && o2[t]=x. (F h(0)) || (F ([t<0] && o1[t+1]=0))"
	"not rewritten: a call whose expansion the engine does not decide today, h\\(0\\): it stands in a clause that reads forward"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
add_repl_test(early_time-explicit_refuses_call_with_stream_head
	"explicit h(o2[t]):=[t<0] && o2[t]=0. (F h(o2[t])) || (F ([t<0] && o1[t+1]=0))"
	"not rewritten: a call whose expansion the engine does not decide today, h\\(o2\\[t\\]\\): it stands in a clause that reads forward"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
add_repl_test(early_time-explicit_refuses_forwarded_unused_argument
	"explicit g(y):=[t<0]. h(x):=g(x). (F h(o2[t])) || (F ([t<0] && o1[t+1]=0))"
	"not rewritten: a call whose expansion the engine does not decide today, h\\(o2\\[t\\]\\): it stands in a clause that reads forward"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
add_repl_test(early_time-explicit_refuses_shadowed_parameter
	"explicit h(x):=[t<0] && (ex x (x=0)). (F h(o2[t])) || (F ([t<0] && o1[t+1]=0))"
	"not rewritten: a call whose expansion the engine does not decide today, h\\(o2\\[t\\]\\): it stands in a clause that reads forward"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
add_repl_test(early_time-explicit_refuses_swapping_recurrence
	"explicit h[0](x,y):=[t<0] && x=0. h[n](x,y):=h[n-1](y,x). (F h[1](o2[t],0)) || (F ([t<0] && o1[t+1]=0))"
	"not rewritten: a call whose expansion the engine does not decide today, h\\[1\\]\\(o2\\[t\\], 0\\): it stands in a clause that reads forward"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
# the sixth formula of the review: T today (`h(o2[t-1])` is `[t = 0]`, its
# argument unused); 253a7b4e4 guarded it to `F ([t > 0] && h(o2[t-1]))`,
# which is F. The expansion `F [t = 0]` reads nothing back and is kept
add_repl_test(early_time-explicit_unused_lookback_argument_expanded
	"explicit h(x):=[t=0]. F h(o2[t-1])"
	"${_expanded}F \\[t = 0\\]\\.[\r\n]"
	FAIL_REGEX "not rewritten|\\[t > 0\\]|Assertion|core dumped" NO_TRACE)
# controls (pass on 253a7b4e4 too): the verdict today, and that of the
# printed expansion
add_repl_test(early_time-unused_lookback_argument_verdict_today
	"sat h(x):=[t=0]. F h(o2[t-1])" "%1: T[\r\n]" NO_TRACE)
add_repl_test(early_time-unused_lookback_argument_rewrite_verdict
	"sat F [t = 0]" "%1: T[\r\n]" NO_TRACE)
# a call that cannot be expanded to a closed formula is refused by name: a
# recurrence called without a fixed index (its fixed point)
add_repl_test(early_time-explicit_refuses_fixed_point_call
	"explicit g[0](x) := x = 0. g[n](x) := g[n-1](x). G g(o1[t])"
	"not rewritten: a call that cannot be expanded, g\\(o1\\[t\\]\\): a recurrence called without a fixed index"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
# the engine simplifies `h(x) := x = x` to `h(x) := T` before it expands
# the call, and the read back no longer delays its statement: F today,
# T for the expansion read again, so refused
add_repl_test(early_time-simplified_definition_verdict_today
	"sat h(x):=x=x. (G h(o2[t-1])) && F([t=0] && o2[t] = 1) && G o2[t] = 0"
	"%1: F[\r\n]" NO_TRACE)
add_repl_test(early_time-explicit_refuses_simplified_definition
	"explicit h(x):=x=x. (G h(o2[t-1])) && F([t=0] && o2[t] = 1) && G o2[t] = 0"
	"not rewritten: a call whose expansion the engine does not decide today, h\\(o2\\[t-1\\]\\): the engine simplifies the definition or the call"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
# a parameter with a type the call does not give: the definition does not
# match the call, and its body would come in with the parameter free (on
# 253a7b4e4 the call was printed as it is)
add_repl_test(early_time-explicit_refuses_typed_parameter
	"explicit p(x:sbf) := x = 0. G p(o1[t])"
	"not rewritten: a call that cannot be expanded, p\\(o1\\[t\\]\\): its expansion leaves the variable x of a definition free"
	FAIL_REGEX "${_after_refusal}" NO_TRACE)
