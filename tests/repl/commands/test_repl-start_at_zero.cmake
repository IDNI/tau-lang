#
# Every statement starts at step 0. A read x[t-k] at a step below k reads
# a missing sample; the interpreter decides the shapes whose truth no choice
# of such a sample changes, and refuses the others as not supported yet,
# never with a verdict the rule does not give. Every case that reads a
# relative step puts it under a temporal operator.
#

include(add_repl_test)

# a refusal, never a verdict
set(_zero_verdict ": [TF](\r|\n|$)|Assertion|Segmentation fault|terminate called")

# ── a forward read beside since: the always statements start together ──────

# G(o1[t] = 0) asks o1[0] = 0, also beside a since that reads ahead
add_repl_test(start_at_zero-forward_since_keeps_step_0
	"sat (G o1[t] = 0) && o1[0] = 1 && (G ((o2[t+1] = 1) S (o3[t] = 1)))"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|not supported|rror" REQUIRES ltlsynt)
add_repl_test(start_at_zero-forward_since_keeps_step_0_realizable
	"realizable (G o1[t] = 0) && o1[0] = 1 && (G ((o2[t+1] = 1) S (o3[t] = 1)))"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|not supported|rror" REQUIRES ltlsynt)
# the same with a plain invariant that reads ahead
add_repl_test(start_at_zero-forward_invariant_keeps_step_0
	"sat (G o1[t] = 0) && o1[0] = 1 && (G F o2[t+1] = 1)"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|not supported|rror" REQUIRES ltlsynt)
# controls: without the contradiction each is satisfiable
add_repl_test(start_at_zero-forward_since_control
	"sat (G o1[t] = 0) && o1[0] = 0 && (G ((o2[t+1] = 1) S (o3[t] = 1)))"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|not supported|rror" REQUIRES ltlsynt)
# the constant outputs 1, 1, 0, 1 witness all three statements
add_repl_test(start_at_zero-forward_since_with_eventuality
	"sat (G ((o1[t+1] = 1) S (o2[t+1] = 1))) && (G o3[t] = 0) && (G F o4[t] = 1)"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|not supported|rror" REQUIRES ltlsynt)

# ltl prints the verdict realizable gives, so it starts every statement at
# step 0 as realizable does
add_repl_test(start_at_zero-forward_since_keeps_step_0_ltl
	"ltl (G o1[t] = 0) && o1[0] = 1 && (G ((o2[t+1] = 1) S (o3[t] = 1)))"
	"\nUNREALIZABLE" FAIL_REGEX "\nREALIZABLE|UNKNOWN|not supported"
	REQUIRES ltlsynt)

# A since or a trigger that no `always` holds is asked at step 0 only. Read
# ahead by k it is delayed alone, and the statements beside it keep their
# first steps, whatever they are: an invariant, another such operator that
# reads ahead by another number of steps, a disjunct.
set(_ahead_1 "(o2[t+1]:bv[1] = 1)")
set(_ahead_2 "(o2[t+2]:bv[1] = 1)")
set(_seen "(o3[t]:bv[1] = 1)")
foreach(_case
	"since|sat|(always o1[t]:bv[1] = 0) && (${_ahead_1} S ${_seen})|(o1[0]:bv[1] = 1)"
	"since_realizable|realizable|(always o1[t]:bv[1] = 0) && (${_ahead_1} S ${_seen})|(o1[0]:bv[1] = 1)"
	"since_input|realizable|(always o1[t]:bv[1] = i1[t]:bv[1]) && (${_ahead_1} S ${_seen})|(o1[0]:bv[1] = 1)"
	"since_two_ahead|sat|(always o1[t]:bv[1] = 0) && (${_ahead_2} S ${_seen})|(o1[1]:bv[1] = 1)"
	"since_right_operand|sat|(always o1[t]:bv[1] = 0) && ((o3[t]:bv[1] = 0) S ((o3[t]:bv[1] = 1) && ${_ahead_1}))|(o1[0]:bv[1] = 1)"
	"trigger|sat|(always o1[t]:bv[1] = 0) && (${_ahead_1} T ${_seen})|(o1[0]:bv[1] = 1)"
	"once|sat|(always o1[t]:bv[1] = 0) && (O (${_seen} && ${_ahead_1}))|(o1[0]:bv[1] = 1)"
	"historically|sat|(always o1[t]:bv[1] = 0) && (H (${_seen} -> ${_ahead_1}))|(o1[0]:bv[1] = 1)"
	"negated_sometimes|sat|(!(sometimes o1[t]:bv[1] = 1)) && (${_ahead_1} S ${_seen})|(o1[0]:bv[1] = 1)"
	"disjunct|sat|(always o1[t]:bv[1] = 0) && ((${_ahead_1} S ${_seen}) || (o4[0]:bv[1] = 1)) && (o4[0]:bv[1] = 0)|(o1[0]:bv[1] = 1)"
	"other_since|sat|(${_ahead_1} S ${_seen}) && ((o5[t+2]:bv[1] = 1) S (o4[t]:bv[1] = 1))|(o3[0]:bv[1] = 0)"
	"invariant_ahead|sat|(always o1[t+2]:bv[1] = 0) && ((o4[t]:bv[1] = 1) T (o4[t+1]:bv[1] = 1))|(o4[1]:bv[1] = 0)")
	string(REPLACE "||" "@OR@" _case "${_case}")
	string(REPLACE "|" ";" _parts "${_case}")
	list(GET _parts 0 _name)
	list(GET _parts 1 _command)
	list(GET _parts 2 _formula)
	list(GET _parts 3 _clash)
	string(REPLACE "@OR@" "||" _formula "${_formula}")
	add_repl_test(start_at_zero-ahead_${_name}_keeps_the_first_steps
		"${_command} ${_formula} && ${_clash}"
		"%1: F[\r\n]" FAIL_REGEX "%1: T|not supported|rror"
		REQUIRES ltlsynt bv)
	if(NOT _name STREQUAL "since_input")
		add_repl_test(start_at_zero-ahead_${_name}_control
			"${_command} ${_formula}"
			"%1: T[\r\n]" FAIL_REGEX "%1: F|not supported|rror"
			REQUIRES ltlsynt bv)
	endif()
endforeach()
# the run copies the input from step 0 on
add_multiline_repl_test(start_at_zero-ahead_since_run_keeps_the_first_step
	"o1\\[0\\] := (\\{ )?1.*o1\\[1\\] := 0.*o1\\[2\\] := (\\{ )?1"
	STDIN "run 3 steps (always o1[t]:bv[1] = i1[t]:bv[1]) && (${_ahead_1} S ${_seen})\\n1\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "o1\\[0\\] := 0|not supported|rror" REQUIRES ltlsynt bv)
# and a value that a run reads is the same set of programs: empty here
add_multiline_repl_test(start_at_zero-ahead_since_in_a_value_keeps_the_first_step
	"o5\\[0\\] := (\\{ )?1"
	STDIN "run 1 steps G (i1[t]:tau = 0 <-> o5[t]:bv[1] = 1)\\n(always o1[t]:bv[1] = 0) && (${_ahead_1} S ${_seen}) && (o1[0]:bv[1] = 1)\\nq\\nq\\n"
	FAIL_REGEX "o5\\[0\\] := 0|not supported|rror" REQUIRES ltlsynt bv)

# ── a read before step 0 ────────────────────────────────────────────────────

# The first rule supplies the consequent on every trace satisfying it.
# No rule supplies the corresponding value of o2 at step 0.
set(_fixed "(G (o1[t]:bv[1] = 1)) && (G (o1[t-1]:bv[1] = 1 -> o1[t]:bv[1] = 1))")
set(_open "(G (o2[t-1]:bv[1] = 1 -> o2[t]:bv[1] = 1))")
add_repl_test(start_at_zero-run_consequent_already_required
	"run 2 steps ${_fixed}"
	"o1\\[0\\] := (\\{ )?1.*o1\\[1\\] := (\\{ )?1"
	FAIL_REGEX "before step 0|rror" REQUIRES bv)
foreach(_verb "run 2 steps" sat realizable)
	string(REPLACE " " "_" _name "${_verb}")
	add_repl_test(start_at_zero-only_dependent_read_${_name}
		"${_verb} ${_fixed} && ${_open}"
		"the read o2\\[t-1\\](:bv\\[1\\])? at step 0 is a read before step 0"
		FAIL_REGEX "o1\\[t-1\\](:bv\\[1\\])? at step|Execution step|${_zero_verdict}"
		REQUIRES bv)
endforeach()

# at step 0 the truth of G depends on the value chosen for o5[t-1]
add_repl_test(start_at_zero-uncovered_read_refused
	"sat G o5[t-1] = 0"
	"o5\\[t-1\\] at step 0 is a read before step 0" FAIL_REGEX "${_zero_verdict}")
add_repl_test(start_at_zero-uncovered_read_refused_realizable
	"realizable G o5[t] = o5[t-1]"
	"o5\\[t-1\\] at step 0 is a read before step 0" FAIL_REGEX "${_zero_verdict}")
add_repl_test(start_at_zero-uncovered_read_refused_ltl
	"ltl G o5[t-1] = 0"
	"o5\\[t-1\\] at step 0 is a read before step 0"
	FAIL_REGEX "REALIZABLE|UNKNOWN|${_zero_verdict}")
add_repl_test(start_at_zero-uncovered_sometimes_refused
	"sat F o5[t-1] = 1"
	"o5\\[t-1\\] at step 0 is a read before step 0" FAIL_REGEX "${_zero_verdict}")
# a time constraint covers the read: accepted
add_repl_test(start_at_zero-covered_read
	"sat G ([t > 0] -> o5[t] = o5[t-1])"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|not supported|rror")
# and the statements beside it start at step 0 too
add_repl_test(start_at_zero-covered_read_keeps_step_0
	"sat (G ([t > 0] -> o5[t] = o5[t-1])) && (G o6[t] = 0) && o6[0] = 1"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|not supported|rror")
add_repl_test(start_at_zero-covered_read_keeps_step_0_realizable
	"realizable (G ([t > 0] -> o5[t] = i5[t-1])) && (G o6[t] = 0) && o6[0] = 1"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|not supported|rror")
add_repl_test(start_at_zero-covered_read_control
	"sat (G ([t > 0] -> o5[t] = o5[t-1])) && (G o6[t] = 0) && o5[0] = 1"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|not supported|rror")
# a covered read in a sometimes statement
add_repl_test(start_at_zero-covered_sometimes
	"sat (G o5[t] = 0) && (F ([t > 0] && o5[t-1] = 1))"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|not supported|rror")
add_repl_test(start_at_zero-covered_sometimes_control
	"sat (G ([t > 0] -> o5[t] = 0)) && (F ([t > 0] && o5[t-1] = 1))"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|not supported|rror")

# ── fixed-step instances beside the statements ─────────────────────────────

# The instances the start at step 0 gives at the steps before the deepest
# lookback (o1[0] = 1, a mark, the instances of a sometimes statement) are
# scoped by always, as a fixed-step conjunct written beside a statement is:
# never refused as unscoped. G o1[t] = 1 asks o1[0] = 1 and o1[1] = 1; the
# comparison o2[t] = o2[t-2] gets a value of its own at steps 0 and 1, and
# the formula is satisfiable only when both are true: refused, naming them.
add_repl_test(start_at_zero-instances_scoped_beside_read_back
	"sat (G o1[t] = 1) && (G o2[t] = o2[t-2])"
	"o2\\[t-2\\] at step [01] and o2\\[t-2\\] at step [01] are reads before step 0"
	FAIL_REGEX "${_zero_verdict}|semantic error|scoped by a temporal")
# For every value of o1[t-1] = 0 at step 0, G o1[t] = 1 asks o1[0] = 1,
# which G o1[t-1] = 0 contradicts at step 1: F, as the old start gives.
add_repl_test(start_at_zero-instances_scoped_contradiction
	"sat (G o1[t-1] = 0) && (G o1[t] = 1)"
	"%1: F[\r\n]"
	FAIL_REGEX "%1: T|not supported|not decided|semantic error|scoped by a temporal")
# alone, the mark of the read is scoped too, and the command refuses the
# read by name
add_repl_test(start_at_zero-mark_scoped_alone
	"sat G o1[t-1] = 0"
	"the read o1\\[t-1\\] at step 0 is a read before step 0"
	FAIL_REGEX "${_zero_verdict}|semantic error|scoped by a temporal")

# ── a forward read and a read back in always sometimes ──────────────────────

# at step 1 the first statement asks o1[2] = 1
add_repl_test(start_at_zero-nested_lookback_beside_forward
	"sat (G o1[t+1] = 1) && (G F o2[t-2] = 0) && o1[2] = 0"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|not supported|rror")
add_repl_test(start_at_zero-nested_lookback_beside_forward_realizable
	"realizable (G o1[t+1] = 1) && (G F o2[t-2] = 0) && o1[2] = 0"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|not supported|rror")
# o1[0] is asked by nothing
add_repl_test(start_at_zero-nested_lookback_beside_forward_control
	"sat (G o1[t+1] = 1) && (G F o2[t-2] = 0) && o1[0] = 0"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|not supported|rror" REQUIRES ltlsynt)

# ── a missing sample under since ────────────────────────────────────────────

# Every choice for o2[t-1] at step 0 gives F, since G(o3[t] = 0) asks
# o3[0] = 0, split or joined.
add_repl_test(start_at_zero-since_missing_sample_split
	"sat (G ((o1[t] = 1) S (o2[t-1] = 1))) && (G o3[t] = 0) && o3[0] = 1 && (G F o4[t] = 1)"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|not supported|Assertion|Segmentation fault" REQUIRES ltlsynt)
add_repl_test(start_at_zero-since_missing_sample_joined
	"sat (G (((o1[t] = 1) S (o2[t-1] = 1)) && o3[t] = 0 && F o4[t] = 1)) && o3[0] = 1"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|not supported|Assertion|Segmentation fault" REQUIRES ltlsynt)

# ── nested temporal operators beside a read back ───────────────────────────

# The steps before the lookback are written out, and each operator goes on
# from there: every statement still starts at step 0.
function(_zero_nested name formula verdict other)
	add_repl_test(start_at_zero-nested_${name} "${formula}" "%1: ${verdict}[\r\n]"
		FAIL_REGEX ": ${other}[\r\n]|not supported|rror|Assertion|Segmentation fault"
		REQUIRES bv)
endfunction()
set(_zero_back "(G ([t > 0] -> o9[t]:bv[1] = o8[t-1]:bv[1]))")

# a request is answered at some step, beside a stream that remembers
_zero_nested(response
	"realizable (G (i1[t]:bv[1] = 1 -> F (o1[t]:bv[1] = 1))) && (G ([t > 0] -> o2[t]:bv[1] = o1[t-1]))" T F)
# the request of step 0 counts: o1 answers at no step
_zero_nested(response_to_step_0
	"sat (G (o3[t]:bv[1] = 1 -> F (o1[t]:bv[1] = 1))) && o3[0] = 1 && o1[0] = 0 && (G ([t > 0] -> o1[t] = 0)) && ${_zero_back}" F T)
_zero_nested(response_at_step_0
	"sat (G (o3[t]:bv[1] = 1 -> F (o1[t]:bv[1] = 1))) && o3[0] = 1 && o1[0] = 1 && (G ([t > 0] -> o1[t] = 0)) && ${_zero_back}" T F)
# a covered read inside the until: o2 is 0 at steps 0 and 1, so at step 1
# the until asks o1[0] = 1
_zero_nested(until_reads_back
	"sat (([t > 0] -> o1[t-1]:bv[1] = 1) U (o2[t]:bv[1] = 1)) && o2[0] = 0 && o2[1] = 0 && o1[0] = 0" F T)
_zero_nested(until_reads_back_met
	"sat (([t > 0] -> o1[t-1]:bv[1] = 1) U (o2[t]:bv[1] = 1)) && o2[0] = 0 && o2[1] = 1 && o1[0] = 0" T F)
# an until under a disjunction starts at step 0 too
_zero_nested(until_under_or
	"sat (((o1[t]:bv[1] = 1) U (o2[t]:bv[1] = 1)) || (G (o3[t]:bv[1] = 1))) && o1[0] = 0 && o2[0] = 0 && o3[0] = 0 && ${_zero_back}" F T)
_zero_nested(until_under_or_met
	"sat (((o1[t]:bv[1] = 1) U (o2[t]:bv[1] = 1)) || (G (o3[t]:bv[1] = 1))) && o1[0] = 0 && o2[0] = 0 && o3[0] = 1 && ${_zero_back}" T F)
# release and weak until ask their right and left side at step 0
_zero_nested(release
	"sat (((o1[t]:bv[1] = 1) R (o2[t]:bv[1] = 1)) || (G (o3[t]:bv[1] = 1))) && o2[0] = 0 && o3[0] = 0 && ${_zero_back}" F T)
_zero_nested(weak_until
	"sat !(((o1[t]:bv[1] = 1) W (o2[t]:bv[1] = 1))) && (G (o1[t] = 1)) && ${_zero_back}" F T)
# a past operator remembers what it reads one step back
_zero_nested(once_reads_back
	"realizable G (o1[t]:bv[1] = 1 <-> O ([t > 0] && i1[t-1]:bv[1] = 1))" T F)
_zero_nested(once_reads_the_step_itself
	"realizable G (o1[t]:bv[1] = 1 <-> O ([t > 0] && i1[t-1]:bv[1] = 1)) && (G ([t > 0] -> o1[t] = i1[t]))" F T)
# and the steps before the lookback of another statement
_zero_nested(once_keeps_step_0
	"sat (G (O (o1[t]:bv[1] = 1))) && o1[0] = 0 && ${_zero_back}" F T)
_zero_nested(since_across_the_lookback
	"sat (G ([t > 1] -> ((o1[t]:bv[1] = 1) S (o2[t]:bv[1] = 1)))) && (G ([t > 0] -> o2[t] = 0)) && o1[1] = 0 && ${_zero_back}" F T)
_zero_nested(since_across_the_lookback_met
	"sat (G ([t > 1] -> ((o1[t]:bv[1] = 1) S (o2[t]:bv[1] = 1)))) && (G ([t > 0] -> o2[t] = 0)) && o1[1] = 1 && ${_zero_back}" T F)
_zero_nested(historically
	"sat (F ([t > 2] && H (o1[t]:bv[1] = 1))) && o1[0] = 0 && ${_zero_back}" F T)
# three operators deep, with a deeper lookback
_zero_nested(three_deep
	"sat (G (F ((o1[t]:bv[1] = 1) && (G (F ([t > 2] && o1[t-3] = 0)))))) && o1[0] = 0" T F)
_zero_nested(three_deep_unmet
	"sat (F (o1[t]:bv[1] = 1 && (G (F ([t > 2] && o1[t-3] = 0))))) && (G ([t > 1] -> o1[t] = 1))" F T)
# an equivalence of two of them
_zero_nested(equivalence
	"valid (G (([t > 0] && o1[t-1]:bv[1] = 1) -> F (o2[t]:bv[1] = 1))) <-> !(F (([t > 0] && o1[t-1]:bv[1] = 1) && G (o2[t]:bv[1] = 0)))" T F)
# a statement that reads ahead only keeps its start under an equivalence and a
# choice: o1 is 0 at step 0 and 1 from step 1 on, so neither side holds
set(_zero_once_0 "o1[0]:bv[1] = 0 && (always ([t > 0] -> o1[t]:bv[1] = 1))")
_zero_nested(equivalence_reads_ahead
	"sat ((always o1[t]:bv[1] = 1) <-> (sometimes o1[t+1]:bv[1] = 0)) && ${_zero_once_0}" T F)
_zero_nested(choice_reads_ahead
	"sat ((always o1[t]:bv[1] = 1) ? (sometimes o1[t+1]:bv[1] = 0) : (sometimes o1[t+1]:bv[1] = 0)) && ${_zero_once_0}" F T)
_zero_nested(choice_reads_ahead_negated
	"sat ((always o1[t]:bv[1] = 1) ? (sometimes o1[t+1]:bv[1] = 0) : !(sometimes o1[t+1]:bv[1] = 0)) && ${_zero_once_0}" T F)
# sat and valid give the verdict every value of the missing sample gives
_zero_nested(valid_for_every_value
	"valid (G (o1[t]:bv[1] = 1 && F (o2[t-1]:bv[1] = 1))) -> (G (o1[t]:bv[1] = 1))" T F)
# at step 0 the until depends on the value chosen for o1[t-1]
add_repl_test(start_at_zero-nested_uncovered_read_refused
	"realizable (o1[t-1]:bv[1] = 1) U (o2[t]:bv[1] = 1)"
	"o1\\[t-1\\](:bv\\[1\\])? at step 0 is a read before step 0"
	FAIL_REGEX "${_zero_verdict}" REQUIRES bv)
# A quantifier over a temporal operator binds one value for all steps, those
# before the lookback among them.
_zero_nested(quantifier
	"realizable (ex x:bv[1] G (o1[t]:bv[1] = x)) && ${_zero_back}" T F)
_zero_nested(quantifier_keeps_step_0
	"sat (all x:bv[1] F (o1[t]:bv[1] = x)) && (G ([t > 0] -> o1[t]:bv[1] = o1[t-1]))" F T)
_zero_nested(quantifier_of_step_0
	"sat (all x:bv[1] F (o1[t]:bv[1] = x)) && (G ([t > 1] -> o1[t]:bv[1] = o1[t-1]))" T F)
_zero_nested(quantifier_in_scope_of_the_read
	"sat (G (ex x:bv[2] (x = o1[t]:bv[2] && F ([t > 1] && o1[t-2]:bv[2] = x)))) && o1[0]:bv[2] = {3} && G ([t > 0] -> o1[t]:bv[2] != {3})" T F)
_zero_nested(quantifier_of_infinitely_many_values
	"sat (G (ex x:sbf (x = o1[t]:sbf && G (o1[t]:sbf = x)))) && (F ([t > 0] && o1[t]:sbf != o1[t-1]))" F T)

# the run answers: o1 is 1 from the step after the first i1 = 1 on
add_multiline_repl_test(start_at_zero-nested_once_reads_back_run
	"o1\\[0\\] := 0.*o1\\[1\\] := 0.*o1\\[2\\] := 1.*o1\\[3\\] := 1"
	STDIN "run 4 steps G (o1[t]:bv[1] = 1 <-> O ([t > 0] && i1[t-1]:bv[1] = 1)).\\n0\\n1\\n0\\n0\\nq\\n"
	FAIL_REGEX "not supported|unrealizable|Assertion|Segmentation fault" REQUIRES bv)
# each request of i1 is answered by o1, and o2 repeats o1 a step later
add_multiline_repl_test(start_at_zero-nested_response_run
	"o1\\[[0-9]+\\] := 1"
	STDIN "run 4 steps (G (i1[t]:bv[1] = 1 -> F (o1[t]:bv[1] = 1))) && (G ([t > 0] -> o2[t]:bv[1] = o1[t-1])).\\n1\\n1\\n1\\n1\\nq\\n"
	FAIL_REGEX "not supported|unrealizable|Assertion|Segmentation fault" REQUIRES bv)

# ── no read ahead or back: verdicts as before ────────────────────────────────

add_repl_test(start_at_zero-plain_invariant_contradicts_step_0
	"sat (G o1[t] = 0) && o1[0] = 1"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|not supported|rror")
add_repl_test(start_at_zero-plain_invariant_and_eventuality
	"sat (G o1[t] = 0) && (F o1[t] = 1)"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|not supported|rror")
add_repl_test(start_at_zero-plain_since_beside_invariant
	"sat (G ((o2[t] = 1) S (o3[t] = 1))) && (G o1[t] = 0)"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|not supported|rror" REQUIRES ltlsynt)
add_repl_test(start_at_zero-plain_echo_realizable
	"realizable G (o1[t] = i1[t])"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|not supported|rror")

# ── an always member that reads no relative stream ──────────────────────────

# G([t < 0] -> ...) asks nothing at any step, also once the always group is
# delayed for o2[t+1]: its time constraint moves with the group, so it is
# anchored on the read of another member
add_repl_test(start_at_zero-fixed_step_member_beside_forward_read
	"sat (G ([t < 0] -> F o1[0] = 1)) && o1[0] = 0 && (G o2[t+1] = 1)"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|not supported|rror" REQUIRES ltlsynt)
# The same when no always member reads a relative stream and the delay
# comes from always statements under `||`: the anchor sits on their read,
# so [t < 0], delayed to [t < 1], still asks nothing at step 0.
add_repl_test(start_at_zero-fixed_step_member_beside_forward_read_under_or
	"sat (G ([t < 0] -> o1[0] = 1)) && ((G F o2[t+1] = 1) || (G F o3[t+1] = 1)) && o1[0] = 0"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|not supported|rror" REQUIRES ltlsynt)
add_repl_test(start_at_zero-fixed_step_member_beside_forward_read_under_or_control
	"sat (G ([t < 1] -> o1[0] = 1)) && ((G F o2[t+1] = 1) || (G F o3[t+1] = 1)) && o1[0] = 0"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|not supported|rror" REQUIRES ltlsynt)

# ── a formula no decision takes: each statement starts by itself ──────────

# An always statement with a temporal body, and one under `||`, that reads ahead starts
# later by a guard of its own; the clauses beside it stay as they were written.
add_repl_test(start_at_zero-stored_always_with_temporal_body_starts_by_its_guard
	"(always o2[t] = 0) && (always F o1[t+1] = 1) && o2[0] = 1"
	"%1: always o2\\[t\\] = 0 && always \\(\\[t < 1\\] \\|\\| F o1\\[t\\] = 1\\)" FAIL_REGEX "%1: [^\r\n]*o2\\[t-1\\]|rror")
add_repl_test(start_at_zero-stored_always_under_or_starts_by_its_guard
	"(G o1[t] = 0) && ((G o2[t+1] = 1) || (G o3[t+1] = 1)) && o1[0] = 1"
	"%1: always o1\\[t\\] = 0 && \\(always \\(\\[t < 1\\] \\|\\| o2\\[t\\] = 1\\) \\|\\| always \\(\\[t < 1\\] \\|\\| o3\\[t\\] = 1\\)\\)" FAIL_REGEX "%1: [^\r\n]*o1\\[t-1\\]|rror")

# ── finite traces ─────────────────────────────────────────────────

# Over finite traces a comparison says itself that the step it reads exists,
# so no read before step 0 is refused. The trace of length 1 satisfies this one.
add_repl_test(start_at_zero-finite_read_back_as_before
	"sat (G [t <= 0]) && (G ([t > 1] -> o2[t] = o2[t-2]))"
	"%1: T[\r\n]" NO_TRACE
	ENV TAU_LTL_SEMANTICS=finite FAIL_REGEX "%1: F|not supported|rror" REQUIRES ltlsynt)
add_repl_test(start_at_zero-finite_uncovered_read_is_false_at_step_0
	"sat G o5[t] = o5[t-1]"
	"%1: F[\r\n]" NO_TRACE
	ENV TAU_LTL_SEMANTICS=finite FAIL_REGEX "%1: T|not supported|rror" REQUIRES ltlsynt)
add_repl_test(start_at_zero-finite_uncovered_disequality_is_true_at_step_0
	"sat G o5[t] != o5[t-1]"
	"%1: T[\r\n]" NO_TRACE
	ENV TAU_LTL_SEMANTICS=finite FAIL_REGEX "%1: F|not supported|rror" REQUIRES ltlsynt)
# A `set ltl-semantics finite` on the same line runs after the line is
# parsed: the decision still reads the formula as written, not rewritten
# for the start at step 0 of infinite traces.
add_repl_test(start_at_zero-finite_set_on_the_same_line
	"set ltl-semantics finite. sat (G [t <= 0]) && (G ([t > 1] -> o2[t] = o2[t-2]))"
	"%[0-9]+: T[\r\n]" NO_TRACE
	ENV TAU_LTL_SEMANTICS=infinite FAIL_REGEX "%[0-9]+: F|not supported|rror" REQUIRES ltlsynt)
# the same over infinite traces: covered, decided from step 0
add_repl_test(start_at_zero-infinite_read_back_covered
	"sat (G [t <= 0]) && (G ([t > 1] -> o2[t] = o2[t-2]))"
	"%1: F[\r\n]" NO_TRACE
	ENV TAU_LTL_SEMANTICS=infinite FAIL_REGEX "%1: T|not supported|rror")

# ── no temporal operator: too open, refused before the start at step 0 ────

# A formula given to a decision with t outside every temporal operator is
# refused as too open (check_spec_time), before the start at step 0 reads
# it: never read from step 1 (T), and never refused as a read before step 0.
set(_zero_open "too open[.] Time t occurs outside a temporal operator[.] Write G [(][.][.][.][)] around the formula or use an absolute step")
set(_zero_open_fail "${_zero_verdict}|not supported|read before step 0")
add_repl_test(start_at_zero-bare_formula_uncovered_read_too_open
	"sat o1[t] = 0 && (o1[t-1] = 0 || o2[t] = 0) && o1[0] = 1"
	"${_zero_open}" FAIL_REGEX "${_zero_open_fail}" NO_TRACE)
# a covered read does not bind t either
add_repl_test(start_at_zero-bare_formula_covered_read_too_open
	"sat o1[t] = 0 && ([t > 0] -> o2[t] = o2[t-1]) && o1[0] = 1"
	"${_zero_open}" FAIL_REGEX "${_zero_open_fail}" NO_TRACE)
add_repl_test(start_at_zero-bare_formula_covered_read_too_open_control
	"sat o1[t] = 0 && ([t > 0] -> o2[t] = o2[t-1]) && o2[0] = 1"
	"${_zero_open}" FAIL_REGEX "${_zero_open_fail}" NO_TRACE)

# ── calls ───────────────────────────────────────────────────────────────────
#
# Only the definitions the formula calls are read. A call of a body that reads
# a stream at a relative step or holds a time constraint is written out where
# the formula or the body reads back, so the formula starts at step 0 as the
# same formula typed without calls does.

# sz_q reads back, but the formula calls only sz_p, which reads no step back
add_repl_test(start_at_zero-uncalled_definition_not_read
	"sz_p(x) := o2[t] = x. sz_q(x) := o3[t-1] = x. sat (G sz_p(1)) && (G o1[t] = 0)"
	"%1: T[\r\n]" FAIL_REGEX "not supported|%1: F|rror")
# A time constraint in a called body says something at one step only:
# p(0) holds at step 0, where G asks o3[0] = 1 against o3[0] = 0, so the
# rule gives F. Such a call beside a read back is replaced by its body, never
# read from step 1 (T).
add_repl_test(start_at_zero-called_time_constraint
	"p(x) := [t = 0]. sat (G (p(0) -> o3[t] = 1)) && (G ([t > 0] -> o2[t] = o2[t-1])) && o3[0] = 0"
	"%[0-9]+: F[\r\n]"
	FAIL_REGEX "%[0-9]+: T|not supported|rror")
# The body reads back: p(0) asks o1[0] = 0 at step 1.
add_repl_test(start_at_zero-called_body_reads_back
	"p(x) := o1[t-1] = x. sat (G ([t > 0] -> p(0))) && o1[0] = 1"
	"%[0-9]+: F[\r\n]" FAIL_REGEX "%[0-9]+: T|not supported|rror")
add_repl_test(start_at_zero-called_body_reads_back_met
	"p(x) := o1[t-1] = x. sat (G ([t > 0] -> p(0))) && o1[0] = 0"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|not supported|rror")
# The constraint that covers the read may stand in the body or at the call;
# one the text leaves uncovered is refused by its name in the body.
add_repl_test(start_at_zero-called_body_covers_its_read
	"p(x) := [t > 0] -> o1[t-1] = x. realizable (G p(0)) && o1[0] = 1"
	"%[0-9]+: F[\r\n]" FAIL_REGEX "%[0-9]+: T|not supported|rror")
add_repl_test(start_at_zero-called_body_uncovered_read
	"p(x) := o1[t-1] = x. realizable G p(0)"
	"o1\\[t-1\\]:tau at step 0 is a read before step 0"
	FAIL_REGEX "${_zero_verdict}")
# A function whose body reads back, through another definition.
add_repl_test(start_at_zero-called_function_reads_back
	"f(x) := o1[t-1] & x. p(x) := f(x) = 0. sat (G ([t > 0] -> p(1))) && o1[0] = 1"
	"%[0-9]+: F[\r\n]" FAIL_REGEX "%[0-9]+: T|not supported|rror")
add_repl_test(start_at_zero-called_function_reads_back_met
	"f(x) := o1[t-1] & x. sat (G ([t > 0] -> f(1) = 0)) && o1[0] = 0"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|not supported|rror")
# A recursion over an index ends: c[2](0) is o1[t] = 0 && o2[t-1] = 0.
add_repl_test(start_at_zero-called_recursion_reads_back
	"c[0](x) := o1[t] = x. c[n](x) := c[n-1](x) && o2[t-1] = x. sat (G ([t > 0] -> c[2](0))) && o2[0] = 1"
	"%[0-9]+: F[\r\n]" FAIL_REGEX "%[0-9]+: T|not supported|rror")
# A call without its index is the fixpoint of the recursion. Every g[n](0) is
# o1[t-1] = 0, so the guard keeps the read before step 0 out of the answer, and
# writing 0 at every step meets the rest.
add_repl_test(start_at_zero-called_fixpoint_reads_back
	"g[0](x) := o1[t-1] = x. g[n](x) := g[n-1](x). sat G ([t > 0] -> g(0))"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|not supported|rror")
# The body holds a request answered later, beside a stream that remembers the
# step before.
add_repl_test(start_at_zero-called_response_beside_read_back
	"resp(x) := G (i1[t]:bv[1] = 1 -> F (x = {1}:bv[1])). realizable resp(o1[t]:bv[1]) && (G ([t > 0] -> o2[t]:bv[1] = o1[t-1]:bv[1]))"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|not supported|rror")
# The definition in force when the command runs is the one written out: with
# the first p the formula would be F.
add_repl_test(start_at_zero-called_definition_replaced
	"p(x) := o1[t-1] = x. p(x) := o2[t-1] = x. sat (G ([t > 0] -> p(0))) && o1[0] = 1 && o2[0] = 0"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|not supported|rror")
# A specification read whole whose definition q reads ahead: the main
# formula, which calls p, is delayed once its calls are expanded, and starts
# at step 0 first. G o1[t] = 0 asks o1[0] = 0 against o1[0] = 1.
add_raw_repl_test(start_at_zero-spec_file_call_beside_forward_definition
	"d=$(mktemp -d) && printf 'q() := o5[t+1] = 1.\\np() := o4[0] = 1.\\n(G o1[t] = 0) && (G ([t > 0] -> o2[t] = o2[t-1])) && o1[0] = 1 && p().\\n' > $d/s.tau && ${TAU_RUN} --quit $d/s.tau < /dev/null; rm -rf $d"
	"Tau specification is unsat"
	FAIL_REGEX "o1\\[0\\] :=|not supported|Assertion|Segmentation fault"
	REQUIRES hostfs)

# ── a history entry or a call taken alone ──────────────────────────────────

# A decision of a history entry takes the formula the entry stands for, as
# if it were written in its place: G o1[t] = 0 asks o1[0] = 0 against
# o1[0] = 1, also when the formula comes from the history.
add_repl_test(start_at_zero-history_argument_keeps_step_0
	"(G o1[t] = 0) && (G ([t > 0] -> o2[t] = o2[t-1])) && o1[0] = 1. sat %1"
	"%2: F[\r\n]" FAIL_REGEX "%2: T|not supported|rror")
add_repl_test(start_at_zero-history_argument_uncovered_read_refused
	"G o5[t-1] = 0. sat %1"
	"o5\\[t-1\\] at step 0 is a read before step 0" FAIL_REGEX "${_zero_verdict}")
add_repl_test(start_at_zero-history_argument_uncovered_read_refused_realizable
	"G o5[t-1] = 0. realizable %1"
	"o5\\[t-1\\] at step 0 is a read before step 0" FAIL_REGEX "${_zero_verdict}")
add_repl_test(start_at_zero-history_argument_uncovered_read_refused_ltl
	"G o5[t-1] = 0. ltl %1"
	"o5\\[t-1\\] at step 0 is a read before step 0"
	FAIL_REGEX "REALIZABLE|UNKNOWN|${_zero_verdict}")
add_repl_test(start_at_zero-history_argument_uncovered_read_refused_run
	"G o5[t-1] = 0. run 2 steps %1"
	"o5\\[t-1\\] at step 0 is a read before step 0"
	FAIL_REGEX "Execution step|${_zero_verdict}")
# The entry has its read ahead moved back when it is stored; read again,
# its always statements start together, as when the formula is written in
# place of the reference (forward_invariant_keeps_step_0).
add_repl_test(start_at_zero-history_argument_forward_read
	"(G o1[t] = 0) && o1[0] = 1 && (G F o2[t+1] = 1). sat %1"
	"%2: F[\r\n]" FAIL_REGEX "%2: T|not supported|rror" REQUIRES ltlsynt)
add_repl_test(start_at_zero-history_argument_forward_read_control
	"(G o1[t] = 0) && o1[0] = 0 && (G F o2[t+1] = 1). sat %1"
	"%2: T[\r\n]" FAIL_REGEX "%2: F|not supported|rror" REQUIRES ltlsynt)
# A reference inside a larger formula stands for the entry as it was typed:
# the entry itself has its read ahead moved back, which the start at step 0
# would read again as a read at step 0 (o1[0] = 1) or before it. Always
# o1[t+1] = 1 leaves o1[0] free.
add_repl_test(start_at_zero-history_inside_formula_forward_read
	"always o1[t+1] = 1. sat (%1) && o1[0] = 0"
	"%2: T[\r\n]" FAIL_REGEX "%2: F|not supported|rror")
add_repl_test(start_at_zero-history_inside_formula_forward_read_control
	"always o1[t+1] = 1. sat (%1) && o1[1] = 0"
	"%2: F[\r\n]" FAIL_REGEX "%2: T|not supported|rror")
# the same with a lookback beside the read ahead, named relatively
add_repl_test(start_at_zero-history_inside_formula_lookback
	"(G o1[t+1] = 1) && (G ([t > 0] -> o2[t] = o2[t-1])). sat (%) && o1[0] = 0 && o2[0] = 1"
	"%2: T[\r\n]" FAIL_REGEX "%2: F|not supported|rror")
add_repl_test(start_at_zero-history_inside_formula_lookback_control
	"(G o1[t+1] = 1) && (G ([t > 0] -> o2[t] = o2[t-1])). T. sat (%-1) && o2[0] = 1 && o2[3] = 0"
	"%3: F[\r\n]" FAIL_REGEX "%3: T|not supported|rror")
# an entry stored from a formula that names another, decided later
add_repl_test(start_at_zero-history_inside_stored_formula
	"always o1[t+1] = 1. (%1) && o1[0] = 0. sat %2"
	"%3: T[\r\n]" FAIL_REGEX "%3: F|not supported|rror")
# under `overflow off` the reference is spliced as a tree
add_repl_test(start_at_zero-history_inside_formula_overflow_off
	"overflow off. always o1[t+1] = 1. sat (%1) && o1[0] = 0"
	"%2: T[\r\n]" FAIL_REGEX "%2: F|not supported|rror")
# realizable reads the entry the same way
add_repl_test(start_at_zero-history_inside_formula_realizable
	"always o1[t+1] = 1. realizable (%1) && o1[0] = 0"
	"%2: T[\r\n]" FAIL_REGEX "%2: F|not supported|rror")
# Two formulas typed one after the other that shift to the same tree are
# two entries: always (o1[t+1] = 1 && o2[t] = 0) leaves o1[0] free, always
# (o1[t] = 1 && o2[t-1] = 0) asks o1[0] = 1. Each reference reads the
# entry it names as typed, in both orders, inside a formula and alone.
add_repl_test(start_at_zero-history_same_shift_lookback_last
	"always (o1[t+1] = 1 && o2[t] = 0). always (o1[t] = 1 && o2[t-1] = 0). sat (%) && o1[0] = 0"
	"%3: F[\r\n]" FAIL_REGEX "%3: T|not supported|rror")
add_repl_test(start_at_zero-history_same_shift_forward_last
	"always (o1[t] = 1 && o2[t-1] = 0). always (o1[t+1] = 1 && o2[t] = 0). sat (%) && o1[0] = 0"
	"%3: T[\r\n]" FAIL_REGEX "%3: F|not supported|rror")
add_repl_test(start_at_zero-history_same_shift_lookback_last_alone
	"always (o1[t+1] = 1 && o2[t] = 0). always (o1[t] = 1 && o2[t-1] = 0). sat %"
	"o2\\[t-1\\] at step 0 is a read before step 0" FAIL_REGEX "${_zero_verdict}")
add_repl_test(start_at_zero-history_same_shift_forward_last_alone
	"always (o1[t] = 1 && o2[t-1] = 0). always (o1[t+1] = 1 && o2[t] = 0). sat %"
	"%3: T[\r\n]" FAIL_REGEX "%3: F|not supported|rror")
# A delay of one leaves exactly step 0 free. A guarded copy instead
# equates every pair of consecutive values, starting at steps 0 and 1.
foreach(_form n nnf cnf dnf mnf pnf qelim)
	add_repl_test(start_at_zero-${_form}_free_first_step
		"${_form} G (o1[t+1]:bv[1] = 0). sat (% && o1[0]:bv[1] = 1)"
		"%2: T[\r\n]" REQUIRES bv)
	add_repl_test(start_at_zero-${_form}_first_constrained_step
		"${_form} G (o1[t+1]:bv[1] = 0). q() := %1. sat (q() && o1[1]:bv[1] = 1)"
		"%2: F[\r\n]" REQUIRES bv)
	add_repl_test(start_at_zero-${_form}_guarded_copy
		"${_form} G ([t > 0] -> o1[t]:bv[1] = o1[t-1]). sat (% && o1[0]:bv[1] != o1[1])"
		"%2: F[\r\n]" REQUIRES bv)
endforeach()

# The delayed statement carries its start. It asks for o1 = 1 from
# step 1 on and leaves o1[0] free, also after expanding p(t).
add_repl_test(start_at_zero-history_normalized_inside_formula
	"n always o1[t+1] = 1. sat (%1) && o1[0] = 0"
	"%2: T[\r\n]" FAIL_REGEX "%2: F|not supported|rror")
add_repl_test(start_at_zero-history_normalized_alone
	"n always o1[t+1] = 1. sat %1"
	"%2: T[\r\n]" FAIL_REGEX "%2: F|not supported|rror")
add_repl_test(start_at_zero-history_normalized_entry
	"always o1[t+1] = 1. n %1. sat (%) && o1[0] = 0"
	"%[23]: T[\r\n]" FAIL_REGEX ": F|not supported|rror")
add_repl_test(start_at_zero-history_normalized_with_call
	"p(t) := o2[t] = 0. always (o1[t+1] = 1 && p(t)). n %1. sat (%2) && o1[0] = 0"
	"%3: T[\r\n]" FAIL_REGEX "%3: F|not supported|rror")
add_repl_test(start_at_zero-history_typed_with_call_decided
	"p(t) := o2[t] = 0. always (o1[t+1] = 1 && p(t)). sat (%1) && o1[0] = 0"
	"%2: T[\r\n]" FAIL_REGEX "%2: F|not supported|rror")
add_repl_test(start_at_zero-history_typed_naming_normal_form
	"n always o1[t+1] = 1. (%1) && o1[0] = 0. sat %2"
	"%3: T[\r\n]" FAIL_REGEX "%3: F|not supported|rror")
# Selecting the whole formula keeps the time constraint too. An uncovered
# read still fails for the same reason it does when typed.
add_repl_test(start_at_zero-history_selected_read_ahead
	"always o1[t+1] = 1. select 1 %1. sat (%2) && o1[0] = 0"
	"%3: T[\r\n]" FAIL_REGEX "%3: F|not supported|rror")
add_repl_test(start_at_zero-history_selected_read_ahead_alone
	"always o1[t+1] = 1. select 1 %1. sat %2"
	"%3: T[\r\n]" FAIL_REGEX "%3: F|not supported|rror")
add_repl_test(start_at_zero-history_selected_read_back_refused
	"always o1[t] = o1[t-1]. select 1 %1. sat %2"
	"o1\\[t-1\\](:tau)? at step 0 is a read before step 0" FAIL_REGEX "${_zero_verdict}")
add_repl_test(start_at_zero-history_selected_reads_at_t_decided
	"always o1[t] = 1. select 1 %1. sat (%2) && o1[0] = 0"
	"%3: F[\r\n]" FAIL_REGEX "%3: T|not supported|rror")
add_repl_test(start_at_zero-history_selected_reads_at_t_decided_alone
	"always o1[t] = 1. select 1 %1. sat %2"
	"%3: T[\r\n]" FAIL_REGEX "%3: F|not supported|rror")
# Over finite traces nothing is refused: the result is decided as the formula
# is.
add_repl_test(start_at_zero-history_derived_finite_decided
	"n G o5[t] = o5[t-1]. sat %1"
	"%2: F[\r\n]" NO_TRACE
	ENV TAU_LTL_SEMANTICS=finite FAIL_REGEX "%2: T|not supported|rror" REQUIRES ltlsynt)
add_repl_test(start_at_zero-history_derived_finite_covered_decided
	"n G ([t > 0] -> o5[t] = o5[t-1]). sat %1"
	"%2: T[\r\n]" NO_TRACE
	ENV TAU_LTL_SEMANTICS=finite FAIL_REGEX "%2: F|not supported|rror" REQUIRES ltlsynt)
add_repl_test(start_at_zero-history_derived_infinite_refused
	"n G o5[t] = o5[t-1]. sat %1"
	"o5\\[t-1\\](:tau)? at step 0 is a read before step 0" NO_TRACE
	ENV TAU_LTL_SEMANTICS=infinite FAIL_REGEX "${_zero_verdict}")
# The question is about the result F. F alone has no model, while
# F || (always o2[t] = 0) holds on the all-zero trace.
add_repl_test(start_at_zero-history_folded_to_f
	"n (always o1[t-1] = 0) && (sometimes o1[t-1] = 1). sat %1"
	"%1: F[\r\n].*%[12]: F[\r\n]" FAIL_REGEX ": T|not supported|rror")
add_repl_test(start_at_zero-history_folded_to_f_inside_formula
	"n (always o1[t-1] = 0) && (sometimes o1[t-1] = 1). sat (%1) || (always o2[t] = 0)"
	"%1: F[\r\n].*%2: T[\r\n]" FAIL_REGEX "%2: F|not supported|rror")
add_repl_test(start_at_zero-history_decided_verdict_decided
	"sat (always o1[t+1] = 1) && o1[0] = 0. unsat %1"
	"%2: F[\r\n]" FAIL_REGEX "%2: T|derived from|not supported|rror")
# Defining q asks for no step. The second definition says T && F.
add_repl_test(start_at_zero-history_derived_in_definition
	"n G o1[t] = o1[t-1]. q() := %1"
	"\\[1\\] q\\(\\) :=" FAIL_REGEX "not supported|rror")
add_repl_test(start_at_zero-history_folded_in_definition_beside_t
	"n (always o1[t-1] = 0) && (sometimes o1[t-1] = 1). q() := T && %1. sat q()"
	"%1: F[\r\n].*%[12]: F[\r\n]" FAIL_REGEX ": T|not supported|rror")
# A call taken alone is the body it calls: G o1[t] = 0 asks o1[0] = 0 against
# o1[0] = 1, and the read o5[t-1] is refused as in the body typed in place.
add_repl_test(start_at_zero-call_argument_reads_back
	"p() := (G o1[t] = 0) && (G ([t > 0] -> o2[t] = o2[t-1])) && o1[0] = 1. sat p()"
	"%[0-9]+: F[\r\n]" FAIL_REGEX "%[0-9]+: T|not supported|rror")
# the body reads a sample that does not exist, and is refused as it is when
# it is typed in place of the call
add_repl_test(start_at_zero-call_argument_uncovered_read
	"p() := G o5[t-1] = 0. sat p()"
	"the read o5\\[t-1\\]:tau at step 0 is a read before step 0"
	FAIL_REGEX "${_zero_verdict}")
# a body that reads t outside every temporal operator is too open where it is
# called so, also beside a read back: it is not read at step 0 only
add_repl_test(start_at_zero-call_too_open_beside_read_back
	"q(x:sbf) := o1[t]:sbf = x. sat q(1:sbf) && (G ([t > 0] -> o2[t]:sbf = o2[t-1]:sbf))"
	"Specification is too open" FAIL_REGEX "%[0-9]+: [TF][\r\n]|Assertion|Segmentation fault")
add_repl_test(start_at_zero-call_argument_no_read_back
	"p() := (G o1[t] = 0) && o1[0] = 1. sat p()"
	"%[0-9]+: F[\r\n]" FAIL_REGEX "%[0-9]+: T|not supported|rror")

# ── finite traces: the processing of before the start at step 0 ────────────

# A formula a command on the same line takes over finite traces is read as
# before, not started at step 0 by the pass, also when the line is read
# under infinite traces: its forward reads are not rewritten, so each is
# asked at every step and is false past the end of the trace. An entry of
# the history is answered as if it were typed there, with the same note,
# though it is printed with its forward reads shifted back. No finite trace
# meets this one: a trace of one step has no o3[1], and on a longer one
# G o2 = 0 and G F o2 = 1 meet at the last step (the T once expected came
# from a trace of one step on which every statement was skipped, o3[1] = 1
# too).
add_repl_test(start_at_zero-finite_set_on_the_same_line_keeps_grouping
	"set ltl-semantics finite. sat (G o1[t+1] = 0) && (G o2[t] = 0) && (G F o2[t] = 1) && o3[1] = 1"
	"o1\\[t\\+1\\] is asked at every step here.*%[0-9]+: F[\r\n]" NO_TRACE
	ENV TAU_LTL_SEMANTICS=infinite FAIL_REGEX "%[0-9]+: T|not supported|rror" REQUIRES ltlsynt)
add_repl_test(start_at_zero-finite_history_keeps_grouping
	"(G o1[t+1] = 0) && (G o2[t] = 0) && (G F o2[t] = 1) && o3[1] = 1. set ltl-semantics finite. sat %1"
	"o1\\[t\\+1\\] is asked at every step here.*%2: F[\r\n]" NO_TRACE
	ENV TAU_LTL_SEMANTICS=infinite FAIL_REGEX "%2: T|not supported|rror" REQUIRES ltlsynt)
# On a trace of one step there is no next value, so F o1[t+1] = 0 fails there,
# from the history as when it is typed.
add_repl_test(start_at_zero-finite_history_reads_ahead_as_typed
	"F o1[t+1] = 0. set ltl-semantics finite. sat %1 && G([t = 0])"
	"%2: F[\r\n]" NO_TRACE
	ENV TAU_LTL_SEMANTICS=infinite FAIL_REGEX "%2: T|not supported|rror" REQUIRES ltlsynt)
# A run under finite traces is left as it is too: the pass does not refuse
# its read before step 0, and the run itself is refused, since a run
# follows infinite traces only.
add_repl_test(start_at_zero-finite_run_left_as_is
	"set ltl-semantics finite. run 2 steps G o5[t-1] = 0"
	"over finite traces only" NO_TRACE
	ENV TAU_LTL_SEMANTICS=infinite
	FAIL_REGEX "read before step 0|Execution step|${_zero_verdict}")

# ── semantic operators: each operand a specification of its own ───────────

# `-` stands only at the top level (test_repl-semantic_operators): beside
# `&&` it is no formula at all. With &&& each operand is a set of its own,
# started at step 0: a constant o5 is in the first, and every program is in
# the complement of F i1 = 1, which no program forces.
add_repl_test(start_at_zero-semantic_complement_beside_and_is_no_formula
	"sat (G ([t > 0] -> o5[t] = o5[t-1])) && -(F i1[t] = 1)"
	"Syntax Error" NO_FAIL_REGEX)
add_repl_test(start_at_zero-semantic_complement_covered_read_back
	"sat (G ([t > 0] -> o5[t] = o5[t-1])) &&& -(F i1[t] = 1)"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|not supported|rror" REQUIRES ltlsynt)

# ── negation, implication and equivalence around temporal statements ───────

# The Boolean structure above the temporal statements is put in negation
# normal form first, so that each statement is started at step 0 where it
# occurs positively. A comparison that still reads before step 0 then stands
# for a truth value of its own; valid, sat and unsat accept only the verdict
# that holds for every choice of these values.

# NNF: F !(o2[t] = 1 && o1[t-2] = o1[t-2]) || G o2[t] = 1. The comparison
# o1[t-2] = o1[t-2] gets one free value c0 at step 0 and one c1 at step 1.
# When o2 is 1 at every step, the consequent holds; otherwise the antecedent
# fails. So the formula holds on every trace for every choice: T.
add_repl_test(start_at_zero-valid_implication_free_sample
	"valid (G (o2[t] = 1 && o1[t-2] = o1[t-2])) -> (G o2[t] = 1)"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|not supported|not decided|rror")
# The example of the README, spelled as there: T, not the refusal of a
# read the command could not find a mark for.
add_repl_test(start_at_zero-readme_missing_sample_example
	"valid (always (o2[t] = 1 && o1[t-2] = o1[t-2])) -> (always o2[t] = 1)"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|not supported|not decided|rror")
# NNF: F o1[t] != o1[t-1]. On a constant trace it holds exactly when the
# free value of o1[0] = o1[t-1] at step 0 is F, so the choice changes the
# truth there: refused, naming the read.
add_repl_test(start_at_zero-sat_negated_always_refused
	"sat !(G o1[t] = o1[t-1])"
	"o1\\[t-1\\] at step 0 is a read before step 0" FAIL_REGEX "${_zero_verdict}")
# NNF: F o1[t-1] != 0 || o2[0] = 1. On the trace with o1 = 0 at every step
# and o2[0] = 0 the formula is the negation of the free value of
# o1[t-1] = 0 at step 0: the antecedent's truth decides it. Refused, naming
# the read, never F or T.
add_repl_test(start_at_zero-valid_implication_antecedent_open
	"valid (G o1[t-1] = 0) -> o2[0] = 1"
	"o1\\[t-1\\] at step 0 is a read before step 0" FAIL_REGEX "${_zero_verdict}")
# A comparison at a fixed step has the same value at every step, so it needs
# no temporal operator beside a statement under !, -> or ||, as it needs none
# as a conjunct. NNF: F o1[t] != 0 || o2[0] = 1, which the trace with o1 = 0
# at every step and o2[0] = 0 falsifies: F.
add_repl_test(start_at_zero-valid_implication_fixed_consequent
	"valid (G o1[t]:bv[1] = 0) -> o2[0]:bv[1] = 1"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|not supported|not decided|rror|scoped by a temporal")
# G o1[t] = 0 asks o1[0] = 0, so o1[0] = 1 never holds beside it: T
add_repl_test(start_at_zero-valid_implication_fixed_negated_consequent
	"valid (G o1[t]:bv[1] = 0) -> !(o1[0]:bv[1] = 1)"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|not supported|not decided|rror|scoped by a temporal")
# sat of the negation agrees with unsat of the conjunction (below)
add_repl_test(start_at_zero-sat_negated_conjunction_fixed
	"sat !((G o1[t]:bv[1] = 0) && o2[0]:bv[1] = 1)"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|not supported|not decided|rror|scoped by a temporal")
# The alternative o1[0] = 0 is read at step 0: G o1[t] = 1 rules it out, and
# the sometimes beside it too, so the conjunction is unsat: T.
add_repl_test(start_at_zero-unsat_fixed_alternative_contradicted
	"unsat (G o1[t]:bv[1] = 1) && ((F o1[t]:bv[1] = 0) || o1[0]:bv[1] = 0)"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|not supported|not decided|rror|scoped by a temporal")
# Control: the conjunction itself keeps its answer
add_repl_test(start_at_zero-unsat_conjunction_fixed_control
	"unsat (G o1[t]:bv[1] = 0) && o2[0]:bv[1] = 1"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|not supported|not decided|rror|scoped by a temporal")
# Control: an alternative that reads step t outside every temporal operator
# is still refused
add_repl_test(start_at_zero-relative_alternative_still_refused
	"sat (F o1[t]:bv[1] = 0) || o2[t]:bv[1] = 1"
	"too open|must be scoped by a temporal quantifier" FAIL_REGEX "${_zero_verdict}")
# Every choice for o1[t-1] = 1 at step 0 leaves o1[0] = 0 against
# o1[0] = 1, which the second statement asks at step 1: unsat for every
# choice, T.
add_repl_test(start_at_zero-unsat_every_choice
	"unsat (G o1[t] = 0) && (G o1[t-1] = 1)"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|not supported|not decided|rror")
# An equivalence of a covered always and the negation of a covered
# sometimes: (a && b) || (!a && !b) in negation normal form, with a and b
# the same statement read two ways. No read before step 0 is left: T.
add_repl_test(start_at_zero-valid_equivalence_covered
	"valid (G ([t > 0] -> o1[t] = o1[t-1])) <-> (!(F ([t > 0] && o1[t] != o1[t-1])))"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|not supported|not decided|rror")
# On the trace with o1 = 0 and o2 = 0 at every step the equivalence is the
# free value of o1[t-1] = 0 at step 0: refused, naming the read.
add_repl_test(start_at_zero-sat_equivalence_open
	"sat (G o1[t-1] = 0) <-> (G o2[t] = 0)"
	"o1\\[t-1\\] at step 0 is a read before step 0" FAIL_REGEX "${_zero_verdict}")
# Whether o1[t-1] = 1 holds at step 0 decides these on the trace with o3 = 0 and
# o1 = 1 at every step and o2 = 1 at step 0 alone. No later step meets the
# sometimes beside the first alternative: refused, naming the read.
set(_first_alternative "o1[t-1] = 1 && !(o2[t] = o1[t-1])")
foreach(_other fixed always)
	set(_or_fixed "o3[0] = 1")
	set(_or_always "(always o3[t] = 1)")
	add_repl_test(start_at_zero-sometimes_of_step_0_beside_${_other}
		"sat ((always (${_first_alternative})) || ${_or_${_other}}) && (sometimes o2[t] = 1)"
		"the read o1\\[t-1\\] at step 0 is a read before step 0"
		FAIL_REGEX "${_zero_verdict}")
endforeach()
add_repl_test(start_at_zero-sometimes_of_step_0_valid
	"valid ((always (${_first_alternative})) || o3[0] = 1) -> !(sometimes o2[t] = 1)"
	"the read o1\\[t-1\\] at step 0 is a read before step 0"
	FAIL_REGEX "${_zero_verdict}")
# With the read guarded, that trace has o2[0] = 1; and without it there is none.
set(_guarded_alternative
	"((always ([t > 0] -> ${_first_alternative})) || o3[0] = 1) && !(o3[0] = 1)")
add_repl_test(start_at_zero-sometimes_of_step_0_guarded
	"sat ${_guarded_alternative} && (sometimes o2[t] = 1)"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|before step 0|not decided|rror")
add_repl_test(start_at_zero-sometimes_of_step_0_guarded_control
	"sat ${_guarded_alternative} && (sometimes o2[t] = 1) && !(o2[0] = 1)"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|before step 0|not decided|rror")
# An open read that no trace asks for changes nothing: o3 is 1 wherever it stands.
add_repl_test(start_at_zero-sometimes_of_step_0_read_drops_out
	"sat ((always (o3[t] = 1 && (o1[t-1] = 1 || o3[t] = 1))) || o3[0] = 1) && (sometimes o2[t] = 1)"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|before step 0|not decided|rror")
# On every trace, whatever o1[t-2] = o1[t-2] says at steps 0 and 1, o2 is 1 at every
# step or the left side fails (README "Lookback initialization").
add_repl_test(start_at_zero-realizable_implication
	"realizable (G (o2[t] = 1 && o1[t-2] = o1[t-2])) -> (G o2[t] = 1)"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|before step 0|Assertion|Segmentation fault")
# a negated U beside a read back is asked at step 0: o2[0] = o3[0] = 0 meets
# it
add_repl_test(start_at_zero-negated_until_beside_read_back
	"sat (G ([t > 0] -> o1[t] = o1[t-1])) && !((o2[t] = 1) U (o3[t] = 1))"
	": T(\r|\n|$)" FAIL_REGEX ": F(\r|\n|$)|Assertion|Segmentation fault|terminate called")

# ── a deep lookback ─────────────────────────────────────────────────────────

# How far back a read goes is limited by the time and memory of the command alone.
# The steps before a far guard are passed at once, and those where a sample is
# missing are read one by one, under the time limit.
add_repl_test(start_at_zero-deep_lookback_under_a_guard
	"sat always ([t > 16999] -> o1[t]:bv[1] = o1[t-17000]:bv[1])"
	"%1: T[\r\n]" FAIL_REGEX "not supported|%1: F" TIMEOUT 60 REQUIRES bv)
add_repl_test(start_at_zero-deep_lookback_of_a_sometimes
	"sat sometimes ([t > 19999] && o1[t]:bv[1] = o1[t-20000]:bv[1])"
	"%1: T[\r\n]" FAIL_REGEX "not supported|%1: F" TIMEOUT 60 REQUIRES bv)
add_repl_test(start_at_zero-deep_lookback_that_cannot_be_met
	"sat always ([t > 16999] -> o1[t]:bv[1] = o1[t-17000]:bv[1] && o1[t]:bv[1] != o1[t-17000]:bv[1])"
	"%1: F[\r\n]" FAIL_REGEX "not supported|%1: T" TIMEOUT 60 REQUIRES bv)
add_repl_test(start_at_zero-deep_lookback_without_a_sample_is_refused
	"run 1 steps always o1[t]:bv[1] = o1[t-17000]:bv[1]"
	"the reads o1\\[t-17000\\][^ ]* at steps 0 to 16999 are reads before step 0"
	TIMEOUT 60 REQUIRES bv)
add_repl_test(start_at_zero-deep_lookback_ends_at_the_time_limit
	"sat always o1[t+1073741823]:bv[1] = o1[t-1073741823]:bv[1]"
	"time limit reached" FAIL_REGEX "${_zero_verdict}" TIMEOUT 60 REQUIRES bv
	FLAGS --time-limit 5)
# A thousand steps back are written out as one statement, in time: valid
# fixes each comparison read at a step before its lookback to F, and the
# formula, F for that choice, is refused naming the reads.
add_repl_test(start_at_zero-lookback_1000_in_time
	"valid always o1[t+1000]:bv[1] = o1[t-1000]:bv[1]"
	"the reads o1\\[t-1000\\][^ ]* at steps 0 to 999 are reads before step 0"
	FAIL_REGEX "${_zero_verdict}" TIMEOUT 120 REQUIRES bv)

# ── a stream the user names like a mark ─────────────────────────────────────

# The unsat command makes the mark o__zero_0 for o1[t-1] at step 0. A stream
# the user writes with that name is reserved, after it on the line or in a
# formula that has a mark of its own: refused as before, never a verdict
# reached by fixing it to the mark's bound.
add_repl_test(start_at_zero-user_mark_name_refused_after_mark
	"unsat (G o1[t] = 0) && (G o1[t-1] = 1). sat o__zero_0[0] != 1"
	"reserved internal prefix \\(name=o__zero_0\\)"
	FAIL_REGEX ": F|%2: T|Assertion|Segmentation fault|terminate called")
add_repl_test(start_at_zero-user_mark_name_refused_beside_mark
	"sat (G o1[t-1] = 1) && o__zero_0[0] != 1"
	"reserved internal prefix \\(name=o__zero_0\\)" FAIL_REGEX "${_zero_verdict}")
add_repl_test(start_at_zero-user_mark_name_refused_alone
	"sat o__zero_0[0] != 1"
	"reserved internal prefix \\(name=o__zero_0\\)" FAIL_REGEX "${_zero_verdict}")

# ── an update revising a part that reads back ───────────────────────────────

# The update G(o1[t]:bv[2] > 0), written at step 2, takes effect at step 3,
# its own step 0. The revised specification keeps it in that frame, beside
# the running part that reads o2 one step back: it is printed reading o1 at
# t (as o1[t] > 0 or the same o1[t] != 0), never at t-1. o1 is the least number
# above 0 once the revision holds, and o2 takes the one that leaves o1 = o2[t-1]
# an answer at the next step.
add_multiline_repl_test(start_at_zero-revision_keeps_the_update_frame
	"Updated specification \\([0-9]+ chars\\): [^\n]*o1\\[t\\]:bv\\[2\\] (!=|>) 0[^\n]*\n.*o1\\[3\\] := \\{ 1 \\}\no2\\[3\\] := \\{ 1 \\}\n.*o1\\[4\\] := \\{ 1 \\}\n"
	STDIN "run 5 steps G([t > 0] -> (u[t] = i1[t] && o1[t]:bv[2] = o2[t-1]:bv[2])) .\\nF.\\nG(o1[t]:bv[2] > 0).\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|o1\\[t-1\\]:bv\\[2\\] (!=|>) 0|o1\\[4\\] := 0|no update was performed")

# ── always statements in two clauses of a disjunction ───────────────────────

# Each always statement starts at step 0 in its own clause. The first clause
# asks o1 = 0 at every step and o1 != 0 at some step; the second asks
# o2 = 0 from step 0 on (its step 0 reads o2 before step 0) and o2 != 0 at
# some step. Both contradict themselves whatever value the read before
# step 0 takes: F.
set(_two_clauses "((G o1[t]:sbf = 0) && (F (o1[t]:sbf != 0 && o3[t]:sbf = 0))) || ((G o2[t-1]:sbf = 0) && (F o2[t]:sbf != 0))")
add_repl_test(start_at_zero-always_statements_in_two_clauses
	"sat ${_two_clauses}"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|not supported|rror")
# Changing to conjunctive normal form leaves both contradictions.
add_repl_test(start_at_zero-always_statements_in_two_clauses_cnf
	"cnf ${_two_clauses} . sat %"
	"%[12]: F[\r\n]" FAIL_REGEX ": T|not supported|rror")

# ── a negated conjunction of always statements beside the same statements ───

# Under the negation each always statement starts at step 0 as well, so the
# formula reads (F o1 != 0 || F o2[t-1] != 0) && G o1 = 0 && G o2[t-1] = 0.
# The two occurrences of o2[t-1] at step 0 stand for values of their own:
# both true leave the formula satisfiable, so the choice decides it, and it
# is refused naming the read, as the same formula typed in negation normal
# form is.
add_repl_test(start_at_zero-negated_conjunction_of_always_statements_refused
	"sat !((G o1[t]:sbf = 0) && (G o2[t-1]:sbf = 0)) && (G o1[t]:sbf = 0) && (G o2[t-1]:sbf = 0)"
	"o2\\[t-1\\][^\n]*reads? before step 0" FAIL_REGEX "${_zero_verdict}")
add_repl_test(start_at_zero-negated_conjunction_of_always_statements_nnf_refused
	"sat ((F o1[t]:sbf != 0) || (F o2[t-1]:sbf != 0)) && (G o1[t]:sbf = 0) && (G o2[t-1]:sbf = 0)"
	"o2\\[t-1\\][^\n]*reads? before step 0" FAIL_REGEX "${_zero_verdict}")

# ── always statements that read ahead, in a conjunction under a connective ───

# Each always statement of the conjunction starts at step 0, whichever comes
# first and whatever the others read: o1 = 1 at step 0 (or 1), and 0 from the
# step read ahead on, is a program, and o1 = 1 at a step it is asked 0 at is
# none. The left side says nothing: the system does not set i1.
set(_left "(always i1[0]:bv[1] = 1)")
set(_n 0)
foreach(_case IN ITEMS
	"T|(always o1[0]:bv[1] = 1) && (always o1[t+1]:bv[1] = 0)"
	"T|(always o1[t+1]:bv[1] = 0) && (always o1[0]:bv[1] = 1)"
	"T|(always o1[1]:bv[1] = 1) && (always o1[t+2]:bv[1] = 0)"
	"F|(always o1[1]:bv[1] = 1) && (always o1[t+1]:bv[1] = 0)"
	"T|(always o1[0]:sbf = 1) && (always o1[t+1]:sbf = 0)"
	"F|(always o1[2]:sbf = 1) && (always o1[t+1]:sbf = 0)"
	"T|(o1[0]:bv[1] = 1) && (always o1[t+1]:bv[1] = 0)"
	"T|always (o1[0]:bv[1] = 1 && o1[t+1]:bv[1] = 0)"
	"T|(always o1[0]:bv[1] = 1) && (always ([t > 0] -> o1[t]:bv[1] = 0))"
	"T|(always o1[0]:bv[1] = 1) && (always (o1[t]:bv[1] = 1 -> o1[t+1]:bv[1] = 0))"
	"T|(always o1[t+1]:bv[1] = 0) && (always o1[0]:bv[1] = 1) && (always o2[t+1]:bv[1] = o2[t]:bv[1])"
	"T|(always o1[t+1]:bv[1] = 0) && (always o2[t+1]:bv[1] = 0) && (always (o1[0]:bv[1] = 1 && o2[0]:bv[1] = 1))"
	"F|(always o1[t+1]:bv[1] = 0) && (always o2[t+1]:bv[1] = 0) && (always (o1[0]:bv[1] = 1 && o2[1]:bv[1] = 1))"
	"T|(always o1[0]:bv[1] = 1) && (always o1[t+1]:bv[1] = 0) && (always sometimes o2[t]:bv[1] = 1)")
	string(SUBSTRING "${_case}" 0 1 _right)
	string(SUBSTRING "${_case}" 2 -1 _both)
	math(EXPR _n "${_n} + 1")
	add_repl_test(start_at_zero-always_statements_under_a_connective_${_n}
		"realizable ${_left} -> (${_both})" "%1: ${_right}" REQUIRES bv)
	add_repl_test(start_at_zero-always_statements_under_a_connective_${_n}_sat
		"sat i1[0]:bv[1] = 1 && i1[0]:bv[1] = 0 || (${_both})" "%1: ${_right}"
		REQUIRES bv)
endforeach()
add_repl_test(start_at_zero-always_statements_beside_an_until
	"realizable (i1[t]:bv[1] = 1 until i2[t]:bv[1] = 1) || ((always o1[0]:bv[1] = 1) && (always o1[t+1]:bv[1] = 0))"
	"%1: T" REQUIRES bv)

# ── a rule under a quantifier that reads ahead ─────────────────────────────

# The normalizer takes the always statement out of the quantifier, so it is
# one of the always statements and they are delayed together: `always o3[t] =
# 0` keeps its first steps.
foreach(_cmd realizable sat)
	add_repl_test(start_at_zero-${_cmd}_ahead_under_ex_keeps_step_0
		"${_cmd} (ex x always o1[t+1]:bv[1] = x) && (always o3[t]:bv[1] = 0) && o3[0]:bv[1] = 1"
		"%1: F[\r\n]" FAIL_REGEX "%1: T|not supported|rror" REQUIRES bv)
endforeach()
add_repl_test(start_at_zero-two_ahead_under_ex_keeps_step_1
	"realizable (ex x always o1[t+2]:bv[1] = x) && (always o3[t]:bv[1] = 0) && o3[1]:bv[1] = 1"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|not supported|rror" REQUIRES bv)
# the statement under the quantifier says nothing about o1[0]
add_repl_test(start_at_zero-ahead_under_ex_leaves_step_0_free
	"realizable (ex x always o1[t+1]:bv[1] = x) && (always o3[t]:bv[1] = 0) && o1[0]:bv[1] = 1 && o1[1]:bv[1] = 0"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|not supported|rror" REQUIRES bv)
# `all x always (x = 1 || b)` is `always b`
add_repl_test(start_at_zero-all_beside_a_rule_that_reads_ahead
	"realizable (all x always (x:bv[1] = 1 || o2[t]:bv[1] = 1)) && o2[0]:bv[1] = 0 && (always o1[t+1]:bv[1] = o1[t]:bv[1])"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|not supported|rror" REQUIRES bv)

# Beside a rule that reads further ahead both are delayed by more than the statement under the
# quantifier reads: o1[0] stays free. The start is a time constraint there.
foreach(_case IN ITEMS
	"one|(ex x:bv[1] always o1[t+1]:bv[1] = x) && (always o3[t+2]:bv[1] = 0) && o1[0]:bv[1] = 0 && o1[1]:bv[1] = 1|T"
	"goal|(ex x:bv[1] always o1[t+1]:bv[1] = x) && (always sometimes o3[t+2]:bv[1] = 0) && o1[0]:bv[1] = 0 && o1[1]:bv[1] = 1|T"
	"two|(ex x:bv[1] always o1[t+1]:bv[1] = x) && (ex y:bv[1] always o2[t+2]:bv[1] = y) && o1[0]:bv[1] = 0 && o1[1]:bv[1] = 1|T"
	"unequal|(ex x:bv[1] always o1[t+1]:bv[1] != x) && o1[0]:bv[1] = 1 && o1[1]:bv[1] = 0|T"
	"negated|!(all x:bv[1] sometimes o1[t+1]:bv[1] != x) && (always o3[t+2]:bv[1] = 0) && o1[0]:bv[1] = 1 && o1[1]:bv[1] = 0|T"
	"goal_inside|(ex x:bv[1] ((always o1[t+1]:bv[1] = x) && sometimes o2[t]:bv[1] = x)) && (always o3[t+2]:bv[1] = 0) && o1[0]:bv[1] = 1 && o1[1]:bv[1] = 0|T"
	"kept|(ex x always o1[t+1]:bv[1] = x) && (always o3[t+2]:bv[1] = 0) && o1[1]:bv[1] = 0 && o1[2]:bv[1] = 1|F"
	"left_of_implies|(all x ((always o1[t+1]:bv[1] = x) -> o2[0]:bv[1] = x)) && (always o1[t+1]:bv[1] = 1) && o2[0]:bv[1] = 0|F")
	string(REGEX MATCH "^[a-z_]+" _name "${_case}")
	string(REGEX MATCH "[TF]$" _is "${_case}")
	string(REGEX REPLACE "^[a-z_]+[|](.*)[|][TF]$" "\\1" _question "${_case}")
	add_repl_test(start_at_zero-ahead_under_a_quantifier_${_name} "sat ${_question}"
		"%1: ${_is}[\r\n]" FAIL_REGEX "not supported|rror" REQUIRES bv)
endforeach()

# ── a TLSF import has no free time ──────────────────────────────────────────

# TLSF has no time variable: a guarantee outside every temporal operator is
# read at step 0, so the import writes it at the fixed step 0, never at a
# relative step that would be too open, and the fixed step is decided as
# written (g declared, as the import's streams are named by TLSF).
add_raw_repl_test(start_at_zero-tlsf_guarantee_at_a_fixed_step
	"d=$(mktemp -d) && printf 'INFO { SEMANTICS: Mealy TARGET: Mealy }\\nMAIN { INPUTS { r; } OUTPUTS { g; } GUARANTEE { g; } }\\n' > $d/s.tlsf && ${TAU_RUN} import-tlsf $d/s.tlsf; r=$?; rm -rf $d; exit $r"
	"\\(always \\(g\\[0\\]:bv\\[1\\] = 1\\)\\)"
	FAIL_REGEX "g\\[t\\]|too open|rror" REQUIRES hostfs bv)
add_repl_test(start_at_zero-tlsf_guarantee_at_a_fixed_step_decided
	"g:bv[1] := out console. sat always (g[0]:bv[1] = 1)"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|too open|not supported|undefined|rror" REQUIRES bv)
