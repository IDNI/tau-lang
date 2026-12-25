#
# Paths of the execution engine that the other run suites leave out: the
# routes make_interpreter takes for a fixed step or a disjunction the safety
# pipeline cannot play, the
# atomless decode of a warm-up step before outputs that must differ, streams a
# run cannot open or write, a compositional part without a data-game
# strategy, an update that joins two parts of the running specification,
# revisions after a garbage collection of the run, revisions of a data-game
# or compositional run (a new stream, a nested
# temporal clause, a second revision reading values of the first or an
# input the run never read, a fixed input step, a stream that cannot be
# opened), the largest value of the update stream, the this stream after a
# conditional update, a run with a step budget that receives a value it
# cannot parse, the run loop of a specification file with its idle prompt
# and a tuple console input,
# updates whose values are temporal formulas, the clock of the time
# constraints of an update and of the running parts in each way a revision is
# executed, and expected failures for an uninterpreted constant, a realizable
# disjunctive update value, and the first steps of revisions that look back.
#

include(add_repl_test)
include(tau_repl_pack)

# --- routes of make_interpreter ----------------------------------------------
# A fixed step the input decides: the environment can make i1[2] = 0, so the
# step-counter game finds no strategy and the run refuses the specification.
add_multiline_repl_test(interpreter_paths-fixed_step_read_by_input_unsat
	"Tau specification is unsat"
	STDIN "run 3 steps (always o1[t]:bv[1] = i1[t]:bv[1]) && (o1[2]:bv[1] = 1).\\n1\\n1\\n1\\nq\\nq\\n"
	FAIL_REGEX ":= " REQUIRES ltlsynt)

# -S is the set { S }:tau' over finite traces too: no program makes the
# environment raise i1, so the complement holds every program
add_multiline_repl_test(interpreter_paths-semantic_complement_finite
	"%1: T"
	STDIN "set ltl-semantics finite\\nrealizable -(F i1[t] = 1)\\nq\\n")
add_multiline_repl_test(interpreter_paths-set_complement_finite
	"%1: T"
	STDIN "set ltl-semantics finite\\nrealizable { F i1[t] = 1 }:tau'\\nq\\n")

# A disjunction of models over an input is played as a game: one disjunct is
# kept for the whole run, so one output mirrors every input.
add_multiline_repl_test(interpreter_paths-disjunction_played_as_game
	"o1\\[0\\] := 1.*o1\\[1\\] := 0.*o1\\[2\\] := 1|o2\\[0\\] := 1.*o2\\[1\\] := 0.*o2\\[2\\] := 1"
	STDIN "run 3 steps (always o1[t]:bv[1] = i1[t]:bv[1]) || (always o2[t]:bv[1] = i1[t]:bv[1]).\\n1\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "unsat|Error" REQUIRES ltlsynt)
# The same over always parts of different types: they are normalized one by
# one, and the disjunction over the input i1[0] must still be played as a
# game. The disjunct is decided by the input 1, so o1 stays 1; deciding the
# first disjunct alone refused the run as unsat. Each disjunct is scoped by
# G: a bare i1[0] beside a temporal part is refused before the run starts.
add_multiline_repl_test(interpreter_paths-disjunction_played_as_game_mixed_types
	"o1\\[0\\] := (1|T).*o1\\[1\\] := (1|T).*o1\\[2\\] := (1|T)"
	STDIN "run 3 steps G(o2[t]:bv[8] = 0) && G(o3[t]:sbf = 0) && (G(i1[0]:sbf = 0 && o1[t]:sbf = 0) || G(i1[0]:sbf != 0 && o1[t]:sbf = 1)).\\n1\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "unsat|Error" REQUIRES ltlsynt)
# CONTROL: the same specification without the part of the other type is
# played as a game by the same route and keeps its answer.
add_multiline_repl_test(interpreter_paths-disjunction_played_as_game_same_type_control
	"o1\\[0\\] := (1|T).*o1\\[1\\] := (1|T).*o1\\[2\\] := (1|T)"
	STDIN "run 3 steps G(o3[t]:sbf = 0) && (G(i1[0]:sbf = 0 && o1[t]:sbf = 0) || G(i1[0]:sbf != 0 && o1[t]:sbf = 1)).\\n1\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "unsat|Error" REQUIRES ltlsynt)

# --- a disjunction beside a rule that starts later ----------------------------
# `G (o1[t+1] = 1)` asks nothing of step 0, so o1[0] is the choice's alone: 0 when
# i1[0] is 0. From step 1 on o1 is 1. The rules of a specification start together,
# also where the run normalizes the parts that share no output on their own.
foreach(_type_name "bv[1];bv" "sbf;sbf")
	list(GET _type_name 0 _type)
	list(GET _type_name 1 _name)
	set(_either "(o1[0]:${_type} = 0 || i1[0]:${_type} = 1)")
	add_multiline_repl_test(interpreter_paths-choice_beside_a_later_rule_${_name}
		"o1\\[0\\] := (0|F).*o1\\[1\\] := (1|T).*o1\\[2\\] := (1|T)"
		STDIN "run 3 steps ${_either} && G (o1[t+1]:${_type} = 1)\\n0\\n0\\n0\\nq\\nq\\n"
		FAIL_REGEX "unsat|rror|UNKNOWN" REQUIRES ${_name})
	# o3 copies the input at every step
	add_multiline_repl_test(interpreter_paths-choice_beside_a_later_rule_and_a_copy_${_name}
		"o1\\[0\\] := (0|F).*o3\\[0\\] := (0|F).*o1\\[1\\] := (1|T).*o3\\[1\\] := (1|T).*o1\\[2\\] := (1|T).*o3\\[2\\] := (0|F)"
		STDIN "run 3 steps ${_either} && G (o1[t+1]:${_type} = 1 && o3[t]:${_type} = i1[t]:${_type})\\n0\\n1\\n0\\nq\\nq\\n"
		FAIL_REGEX "unsat|rror|UNKNOWN" REQUIRES ${_name})
	# two such choices, each a part of its own
	add_multiline_repl_test(interpreter_paths-two_choices_beside_later_rules_${_name}
		"o1\\[0\\] := (0|F).*o4\\[0\\] := (0|F).*o1\\[1\\] := (1|T).*o4\\[1\\] := (1|T)"
		STDIN "run 2 steps ${_either} && G (o1[t+1]:${_type} = 1) && (o4[0]:${_type} = 0 || i1[0]:${_type} = 1) && G (o4[t+1]:${_type} = 1)\\n0\\n0\\nq\\nq\\n"
		FAIL_REGEX "unsat|rror|UNKNOWN" REQUIRES ${_name})
	# The start is the rule's. A statement under a disjunction of the text keeps
	# its own: o3 is 1 from step 0 on.
	add_multiline_repl_test(interpreter_paths-written_disjunction_beside_a_later_rule_${_name}
		"o1\\[0\\] := (0|F).*o3\\[0\\] := (1|T).*o1\\[1\\] := (1|T).*o3\\[1\\] := (1|T)"
		STDIN "run 2 steps ${_either} && G (o1[t+1]:${_type} = 1) && ((G (o3[t]:${_type} = 1 && i1[0]:${_type} = 0)) || (G (o4[t]:${_type} = 1 && i1[0]:${_type} != 0)))\\n0\\n0\\nq\\nq\\n"
		FAIL_REGEX "unsat|rror|UNKNOWN" REQUIRES ${_name})
endforeach()
# two steps ahead: o1[1] is the choice's, o1[2] is 1
add_multiline_repl_test(interpreter_paths-choice_beside_a_rule_two_steps_later
	"o1\\[1\\] := 0.*o1\\[2\\] := 1"
	STDIN "run 3 steps (o1[1]:bv[1] = 0 || i1[0]:bv[1] = 1) && G (o1[t+2]:bv[1] = 1)\\n0\\n0\\n0\\nq\\nq\\n"
	FAIL_REGEX "unsat|rror|UNKNOWN" REQUIRES bv)
# In a run that takes updates each rule has its first steps written out. The update
# is about o1 alone, so the choice of o4 stays: o4[3] is i1[3].
add_multiline_repl_test(interpreter_paths-update_of_one_of_two_choices
	"i1\\[3\\].*o1\\[3\\] := 0.*o4\\[3\\] := 1"
	STDIN "run 4 steps G(u[t]:tau = i2[t]:tau) && (o1[3]:bv[1] = 0 || i1[3]:bv[1] = 1) && (o1[3]:bv[1] = 1 || i1[3]:bv[1] = 0) && G (o1[t+4]:bv[1] = 1) && (o4[3]:bv[1] = 0 || i1[3]:bv[1] = 1) && (o4[3]:bv[1] = 1 || i1[3]:bv[1] = 0) && G (o4[t+4]:bv[1] = 1) && G (o2[t+1]:bv[1] = o2[t]:bv[1])\\nT\\nalways o1[t]:bv[1] = i3[t]:bv[1]\\nT\\n1\\n1\\nT\\n0\\nq\\nq\\n"
	FAIL_REGEX "unsat|rror|UNKNOWN" REQUIRES bv tau)
# CONTROL: from step 0 on the rule leaves no such choice
add_multiline_repl_test(interpreter_paths-choice_beside_a_rule_from_step_0
	"Tau specification is unsat"
	STDIN "run 2 steps (o1[0]:bv[1] = 0 || i1[0]:bv[1] = 1) && G (o1[t]:bv[1] = 1)\\n0\\n0\\nq\\nq\\n"
	FAIL_REGEX "o1\\[0\\] :=|UNKNOWN" REQUIRES bv)

# --- an input the values played leave unread ----------------------------------
# o2 is 1 at step 0, so the clause holds at step 1 whatever i1[1] is: no step
# asks for i1. The step 1 of a clause under a time constraint was asked for it,
# and the values of a file at i1 were then read one step off.
foreach(_type_value "sbf;1" "bv[2];{2}:bv[2]")
	list(GET _type_value 0 _type)
	list(GET _type_value 1 _value)
	string(MAKE_C_IDENTIFIER "${_type}" _name)
	set(_requires "")
	if(_type MATCHES "bv")
		set(_requires REQUIRES bv)
	endif()
	add_repl_test(interpreter_paths-settled_input_under_a_time_constraint_${_name}
		"run 4 steps G ([t >= 1] -> (i1[t]:${_type} = o1[t-1]:${_type} || o2[t-1]:${_type} = ${_value}))"
		"o2\\[3\\] := " NO_TRACE
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|waits for the value|i1\\[[0-9]\\] :="
		${_requires})
endforeach()

# --- atomless decode of a warm-up step ----------------------------------------
# Every statement starts at step 0; the time constraint [t > 0] covers the
# read back, so step 0, which the atomless decode completes, may take any
# values, and from step 1 on every disequality holds.
set(TAU_DISTINCT_CHECKER "${CMAKE_SOURCE_DIR}/tests/repl/check_distinct_outputs.sh")
add_raw_repl_test(interpreter_paths-atomless_decode_mutual_tau
	"printf 'run 4 steps always ([t > 0] -> (o1[t]:tau != o2[t]:tau && o1[t]:tau != o1[t-1]:tau)).\\nq\\nq\\n' | ${TAU_RUN} -X | bash ${TAU_DISTINCT_CHECKER} 1 o1:o2 o1:o1-1"
	"o1\\[0\\] := .*o2\\[0\\] := .*distinct outputs at 3 steps"
	FAIL_REGEX "Error|unsat|EQUAL OUTPUTS")
add_raw_repl_test(interpreter_paths-atomless_decode_mutual_sbf
	"printf 'run 4 steps always ([t > 0] -> (o1[t]:sbf != o2[t]:sbf && o1[t]:sbf != o1[t-1]:sbf)).\\nq\\nq\\n' | ${TAU_RUN} -X | bash ${TAU_DISTINCT_CHECKER} 1 o1:o2 o1:o1-1"
	"o1\\[0\\] := .*o2\\[0\\] := .*distinct outputs at 3 steps"
	FAIL_REGEX "Error|unsat|EQUAL OUTPUTS")
# three outputs pairwise distinct
add_raw_repl_test(interpreter_paths-atomless_decode_three_distinct_sbf
	"printf 'run 4 steps always ([t > 0] -> (o1[t]:sbf != o2[t]:sbf && o2[t]:sbf != o3[t]:sbf && o1[t]:sbf != o3[t]:sbf && o1[t]:sbf != o1[t-1]:sbf)).\\nq\\nq\\n' | ${TAU_RUN} -X | bash ${TAU_DISTINCT_CHECKER} 1 o1:o2 o2:o3 o1:o3 o1:o1-1"
	"o3\\[0\\] := .*distinct outputs at 3 steps"
	FAIL_REGEX "Error|unsat|EQUAL OUTPUTS")

# --- updates -----------------------------------------------------------------
# The minimal example of the README's pointwise revision: an unsatisfiable
# update is not applied, and a conflicting one replaces the o1 part while the
# part u[t] = i1[t], which shares no output with it, is kept. A build with
# DEBUG prints the normalization of the update between its value and the
# revision. The update o1[t] = 1 may print as o1[t]:tau' = 0, the same
# formula.
add_multiline_repl_test(interpreter_paths-readme_pwr_minimal_example
	"Updated specification[^\n]*always \\(u\\[t\\]:tau = i1\\[t\\]:tau && (o1\\[t\\]:tau' = 0|o1\\[t\\]:tau = 1)\\).*u\\[1\\] *:= F.*u\\[2\\] *:= always o1\\[t\\]:tau = 0\n(\nTemporal normalization[^\n]*\n[^\n]*\n\n)?Updated specification[^\n]*always \\(u\\[t\\]:tau = i1\\[t\\]:tau && o1\\[t\\]:tau = 0\\).*o1\\[3\\] := F.*o1\\[4\\] := F"
	STDIN "run 5 steps G(u[t] = i1[t]).\\nalways o1[t] = 1.\\nalways (o2[t] = 0 && o2[t] = 1).\\nalways o1[t] = 0.\\nF.\\nF.\\nq\\nq\\n")
# An update relating o1 and o2 joins their two parts into one: the revised
# specification keeps the update, and from the next step o1 equals o2.
add_multiline_repl_test(interpreter_paths-update_merges_spec_parts
	"Updated specification[^\n]*(o1\\[t\\]:tau = o2\\[t\\]:tau|o2\\[t\\]:tau = o1\\[t\\]:tau).*(o1\\[2\\] := T.*o2\\[2\\] := T|o1\\[2\\] := F.*o2\\[2\\] := F)"
	STDIN "run 4 steps G(u[t] = i1[t] && o1[t] = 0 && o2[t] = 1).\\nF.\\nalways o1[t] = o2[t].\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "Error|no update was performed")
# The revision of step 3 comes after a garbage collection of the run and
# normalizes the temporal units of the specification again. The memo of
# their keys (temporal_unit_key) built the key of a sometimes unit, a node
# only the memo held, and the collector freed it while the entry stayed: the
# revision hashed the freed node and crashed in about three runs of ten.
# Thirty runs, each to step 7 with the revision of step 3; a build with the
# bug passes all thirty with a probability below 1e-4. (o3 reads i2 at every
# step, also where the rule of o1 in force does not.)
set(_tau_revision_after_gc "run 8 steps G(u[t] = i1[t] && o1[t] = i2[t]) && G(o3[t] = i2[t]).\\nF.\\nF.\\nalways o1[t] = 1.\\nF.\\nF.\\nT.\\nalways o1[t] = i2[t]\\x27.\\nF.\\nF.\\nF.\\nalways o1[t] = 1.\\nT.\\nF.\\nF.\\nF.\\nF.\\nq\\nq\\n")
add_raw_repl_test(interpreter_paths-revisions_after_gc_thirty_runs
	"n=0; for k in $(seq 30); do out=$(printf '${_tau_revision_after_gc}' | ${TAU_RUN} -X 2>&1); rc=$?; if [ $rc -eq 0 ] && grep -qF \"o1[t]:tau = i2[t]:tau'\" <<< \"$out\" && grep -qF 'o1[7] := T' <<< \"$out\"; then n=$((n+1)); else echo \"run $k: exit $rc\"; fi; done; echo \"runs to step 7: $n of 30\""
	"runs to step 7: 30 of 30")

# The streams of an update are the run's streams (one namespace, one type
# per stream). UNVERIFIED (re-derived 21 Dec 2026, not run): on a run that
# types o1 as sbf, the update o1[t] = 1 names o1 without a type, so it is
# the run's sbf stream, and the update is applied from step 1: o1[1] = 1
# and o1[2] = 1. Before, the update was typed by itself, o1 was tau there,
# and the input was refused with the type error.
set(_ip_o1_input_refused "annotate the stream with the run's type \\(value=o1:tau in the input, o1:sbf in the run\\)")
add_multiline_repl_test(interpreter_paths-update_untyped_stream_takes_the_run_type
	"Updated specification.*o1\\[2\\] := 1"
	STDIN "run 3 steps always (u[t] = i1[t] && o1[t]:sbf = 0).\\nalways o1[t] = 1.\\nF.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "another type than the run|other than the running one|o1\\[[12]\\] := 0|Assertion|Aborted" TIMEOUT 120)
# annotated with another type: the annotation stands, and the input is
# refused with the type error that names o1 and both types
add_multiline_repl_test(interpreter_paths-update_annotated_stream_of_other_type_refused
	"${_ip_o1_input_refused}.*o1\\[2\\] := 0"
	STDIN "run 3 steps always (u[t] = i1[t] && o1[t]:sbf = 0).\\nalways o1[t]:tau = 1.\\nF.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "Updated specification|o1\\[[0-2]\\] := 1|Incompatible type information|Assertion|Aborted" TIMEOUT 120)
# annotated with the run's type, the update is applied
add_multiline_repl_test(interpreter_paths-update_annotated_stream_of_run_type_applied
	"Updated specification.*o1\\[2\\] := 1"
	STDIN "run 3 steps always (u[t] = i1[t] && o1[t]:sbf = 0).\\nalways o1[t]:sbf = 1.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "another type than the run|Failed to read step input|Assertion|Aborted" TIMEOUT 120)
# A constant is one symbol of one type for the whole run. An update that
# names a constant of the run with another type, tau when it gives none, is
# a type error naming the constant and both types, as for a stream: the input
# is refused, the step asks for it again, and the run goes on.
add_multiline_repl_test(interpreter_paths-update_constant_of_other_type_refused
	"<:c>:tau in the input, <:c>:sbf in the run.*<:c>:tau in the input, <:c>:sbf in the run.*o1\\[1\\] := "
	STDIN "run 2 steps always (u[t] = i1[t] && o1[t]:sbf = <:c>).\\nalways o2[t] = <:c>.\\nalways o2[t]:tau = <:c>:tau.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "Updated specification|o2\\[[0-1]\\] :=|Assertion|Aborted" TIMEOUT 120)
# UNVERIFIED (re-derived 21 Dec 2026, not run). A constant in a fresh
# session, on the line that types o1 as sbf: its o1, named without a type,
# is the stream o1 of the formula around it (one namespace of streams), of
# the type sbf the command's text gives it: the command is typed together
# with the constant's body before the constant is read, once, with that
# type (command_stream_types). At step 0 the run
# writes o1[0] := 0 and u[0] := { always o1[t] = 1 }, whose o1 is the run's
# sbf stream: the update is applied after step 0, o1 = 1 wins over the
# clause o1 = 0 it contradicts, and o1 is 1 from step 1 on. Before, the
# constant's o1 was tau, and the update was declined at each step with the
# type error (o1:tau in the update, o1:sbf in the run). Without an input:
add_multiline_repl_test(interpreter_paths-spec_update_of_line_type_applied_without_input
	"o1\\[0\\] := 0.*Updated specification.*o1\\[2\\] := 1"
	STDIN "disable benchmarks\\nrun 3 steps always (o1[t]:sbf = 0 && u[t] = { always o1[t] = 1 }:tau).\\nq\\nq\\n"
	FAIL_REGEX "o1:tau in the update|another type than the run|other than the running one|o1\\[2\\] := 0|Assertion|Aborted" TIMEOUT 120)
# with an input: i2 = 0 gives o1[0] := 0, then the update is applied, and
# o1[1] is 1 (the update's 1, which is also the input's 1 there)
add_multiline_repl_test(interpreter_paths-spec_update_of_line_type_applied_run_with_input
	"o1\\[0\\] := 0.*Updated specification.*o1\\[1\\] := 1"
	STDIN "disable benchmarks\\nrun 3 steps always (o1[t]:sbf = i2[t]:sbf && u[t] = { always o1[t] = 1 }:tau).\\n0\\n1\\n0\\nq\\nq\\n"
	FAIL_REGEX "o1:tau in the update|another type than the run|other than the running one|Assertion|Aborted" TIMEOUT 120)
# and before the pause of a run without a step budget
add_multiline_repl_test(interpreter_paths-spec_update_of_line_type_applied_before_pause
	"o1\\[0\\] := 0[^~]*Updated specification[^~]*continue\\?"
	STDIN "disable benchmarks\\nrun always (o1[t]:sbf = 0 && u[t] = { always o1[t] = 1 }:tau).\\nq\\nq\\n"
	FAIL_REGEX "o1:tau in the update|another type than the run|other than the running one|Assertion|Aborted" TIMEOUT 120)
# The type the command gives o1 may come from its inference, not from an
# annotation of o1: o1 = o2 with o2 annotated sbf makes o1 sbf, and the
# constant's o1 is that sbf stream, so the update is applied.
add_multiline_repl_test(interpreter_paths-spec_update_of_inferred_line_type_applied
	"Updated specification"
	STDIN "disable benchmarks\\nrun 2 steps always (o1[t] = o2[t]:sbf && o2[t] = 0 && u[t] = { always o1[t] = 1 }:tau).\\nq\\nq\\n"
	FAIL_REGEX "o1:tau in the update|another type than the run|other than the running one|Assertion|Aborted" TIMEOUT 120)
# UNVERIFIED (derived by hand 21 Dec 2026, not run). The same constant in a
# leaf of |||, which is read as a constant of its own: the inner constant is
# read inside the leaf's reading, and its o1 is still the command's sbf
# stream (the leaf annotates it; the typing holds at any depth). Before,
# the inner constant saw neither the line's nor the session's type, its o1
# was tau, and an update it wrote was declined with that type error. Only
# the decline is excluded here: which program of the union the run plays
# is not asserted.
add_multiline_repl_test(interpreter_paths-spec_update_in_a_union_leaf_takes_the_line_type
	"o1\\[0\\] := "
	STDIN "disable benchmarks\\nrun 2 steps (always (o1[t]:sbf = 0 && u[t] = { always o1[t] = 1 }:tau)) ||| (always o1[t] = 1).\\nq\\nq\\n"
	FAIL_REGEX "o1:tau in the update|another type than the run|other than the running one|Assertion|Aborted" TIMEOUT 120)
# UNVERIFIED (derived by hand 21 Dec 2026, not run). A value whose streams,
# named without a type, the run types so that the value does not type
# (o1 bv[1], o2 sbf, and the value says o1 = o2) is a type error: the input
# is refused with it, and the step asks for the input again (F. twice
# then). Before, the reading with the run's types failed silently, the
# reading of its own types (tau) stood, the input was accepted, and the
# update it carried was declined with advice that could not work.
add_multiline_repl_test(interpreter_paths-input_not_typing_with_the_run_types_refused
	"Incompatible type information[^\n]*(:bv\\[1\\][^\n]*:sbf|:sbf[^\n]*:bv\\[1\\])"
	STDIN "disable benchmarks\\nrun 2 steps always (u[t] = i1[t] && o1[t]:bv[1] = 0 && o2[t]:sbf = 0).\\nalways o1[t] = o2[t].\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "Updated specification|in the update|Assertion|Aborted" TIMEOUT 120)
# UNVERIFIED (re-derived 21 Dec 2026, not run). A stream a constant names
# without a type is the session's stream of that name, of the session's
# type: after a line that typed o1 as sbf, and beside a declaration of o1,
# the constant's o1 is that sbf stream, and the update is applied
# (cli-spec_file_tau_constant_takes_the_session_type_*). Before, the
# constant was typed by itself, its o1 was tau, and the update was
# declined. On the line that first types o1, see the tests above.
add_multiline_repl_test(interpreter_paths-spec_update_takes_the_type_a_line_gave_its_stream
	"Updated specification"
	STDIN "disable benchmarks\\nsat always o1[t]:sbf = 0.\\nrun 2 steps always (o1[t]:sbf = 0 && u[t] = { always o1[t] = 1 }:tau).\\nq\\nq\\n"
	FAIL_REGEX "another type than the run|Incompatible type information|Assertion|Aborted" TIMEOUT 120)
add_multiline_repl_test(interpreter_paths-spec_update_takes_the_declared_type
	"Updated specification"
	STDIN "disable benchmarks\\no1 : sbf := out console.\\nrun 2 steps always (o1[t] = 0 && u[t] = { always o1[t] = 1 }:tau).\\nq\\nq\\n"
	FAIL_REGEX "another type than the run|Incompatible type information|Assertion|Aborted" TIMEOUT 120)
# with the run's type in the constant, the update is applied
add_multiline_repl_test(interpreter_paths-spec_update_of_run_type_applied
	"Updated specification"
	STDIN "disable benchmarks\\nrun 2 steps always (o1[t]:sbf = 0 && u[t] = { always o1[t]:sbf = 1 }:tau).\\nq\\nq\\n"
	FAIL_REGEX "another type than the run|Incompatible type information|Assertion|Aborted" TIMEOUT 120)

# A stream the run never had takes 0 at the steps before the revision. The
# update of step 0 asks o2 = 0 at step 1 and o2 = 1 by step 2; the
# update G(o2 = o1) of step 1 names o1, new to the run, from step 2 on. No
# step chooses a value of o1 at step 0 or 1, which were played before it.
add_multiline_repl_test(interpreter_paths-revision_new_stream_zero_before
	"Updated specification[^\n]*\n.*Updated specification[^\n]*\n.*o2\\[2\\] *:= 1"
	STDIN "run 4 steps G(u[t]=i1[t]) && o2[0]:sbf=1.\\no2[0]:sbf=0 && F([t<=1] && o2[t]:sbf=1).\\nG(o2[t]:sbf=o1[t]:sbf).\\nF.\\nF.\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o2=0,o3=0"
	FAIL_REGEX "Error|o1\\[[01]\\] :=|Assertion|Aborted|no update was performed")

# A revision of a data-game run that adds a qlt stream holds from the step
# after the update, its lookback reading the values already played: o1 keeps
# alternating and o3 is 5 at every step.
add_multiline_repl_test(interpreter_paths-data_game_revision_new_qlt_stream
	"o1\\[3\\] := 1.*o1\\[4\\] := 0.*o3\\[4\\] := 5\n.*o1\\[5\\] := 1.*o3\\[5\\] := 5"
	STDIN "run 6 steps (always ([t > 0] -> (u[t] = i1[t] && o1[t]:bv[1] != o1[t-1]:bv[1]))) && (sometimes o2[t]:bv[1] = 1).\\nF.\\nF.\\nalways o3[t]:qlt = {5}:qlt.\\nF.\\nF.\\nq\\nq\\n"
	NO_FAIL_REGEX REQUIRES ltlsynt)

# u[t] = i1[t] holds for every value of i1, a temporal formula included: the
# step outputs it and the run goes on. The update sometimes (always o2 = 1)
# contradicts o2[t] = 0 and replaces it, as a pointwise revision does; only
# the data game plays it, from step 2 on.
add_multiline_repl_test(interpreter_paths-temporal_update_value_keeps_run
	"u\\[1\\] *:= F always o2.*Updated specification[^\n]*F always o2\\[t\\]:tau(' = 0| = 1).*o2\\[2\\] := T.*o2\\[3\\] := T"
	STDIN "run 4 steps G(u[t] = i1[t] && o2[t] = 0).\\nF.\\nsometimes (always o2[t]:tau = 1).\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "%[0-9]+: " REQUIRES ltlsynt)
# an until on the update stream is refused the same way, and the run goes on
add_multiline_repl_test(interpreter_paths-until_update_value_keeps_run
	"u\\[1\\] *:= .* U .*o2\\[3\\] := F"
	STDIN "run 4 steps G(u[t] = i1[t] && o2[t] = 0).\\nF.\\n(o1[t] = 1) until (o2[t] = 1).\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "%[0-9]+: " REQUIRES ltlsynt)
# an update `sometimes (always ...)` of a run the data game plays is applied,
# and o1 keeps alternating across it
add_multiline_repl_test(interpreter_paths-data_game_update_sometimes_always
	"Updated specification.*F always o2\\[t\\]:bv\\[1\\] = 0.*o1\\[3\\] := 1.*o1\\[4\\] := 0"
	STDIN "run 5 steps (always ([t > 0] -> (u[t] = i1[t] && o1[t]:bv[1] != o1[t-1]:bv[1]))) && (sometimes o2[t]:bv[1] = 1).\\nF.\\nsometimes (always o2[t]:bv[1] = 0).\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "Assertion|Aborted|nested in an always" REQUIRES ltlsynt)

# An update written at step 2 of a safety run adds o2, which reads i2 one
# step back (lookback) or holds under a time constraint that is always true
# (clock). From step 3 on, the kept o1 = i2 and the new o2 both hold: i2 is
# 0, 0, 1, 1, 0, so o1 is 1 and 0 at steps 3 and 4, and o2 is 1 at both.
set(_revision_bits "${CMAKE_CURRENT_BINARY_DIR}/revision_bits.in")
file(WRITE "${_revision_bits}" "0\n0\n1\n1\n0\n")
foreach(_kind lookback clock)
	if(_kind STREQUAL "lookback")
		set(_update "G((o2[t]:bv[1] = 1) <-> (i2[t-1]:bv[1] = 1))")
	else()
		set(_update "G(([t > 0] || [t = 0]) && (o2[t]:bv[1] = 1))")
	endif()
	add_multiline_repl_test(interpreter_paths-revision_first_step_${_kind}
		"Updated specification.*o1\\[3\\] := 1\n.*o2\\[3\\] := 1\n.*o1\\[4\\] := 0\n.*o2\\[4\\] := 1"
		"i2:bv[1] := in file(\"${_revision_bits}\")."
		"run 5 steps (G (u[t] = i1[t])) && (G (o1[t]:bv[1] = i2[t]:bv[1]))."
		"F." "F." "${_update}." "F." "F."
		REQUIRES bv ltlsynt hostfs)
endforeach()
# The same kind of update beside a running time constraint: [t > 3] counts
# the steps of the run, so o1 is 1 at steps 4 and 5 after the revision too.
# The game asks i1 and i2 at every step from the revision on.
add_multiline_repl_test(interpreter_paths-revision_keeps_running_clock
	"Updated specification.*o1\\[4\\] := 1\n.*o1\\[5\\] := 1"
	STDIN "run 6 steps always (u[t] = i1[t] && ([t > 3] -> o1[t]:sbf = 1) && o3[t]:sbf = i2[t]:sbf).\\nF.\\n0\\nF.\\n1\\nalways (o2[t]:sbf = i2[t-1]:sbf).\\n0\\nF.\\n1\\nF.\\n1\\nF.\\n1\\nq\\nq\\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|o1\\[[45]\\] := 0|no update was performed"
	REQUIRES ltlsynt)

# --- the clock of an update ----------------------------------------------------
# A specification counts its time constraints from step 0, and an update from
# the step it takes effect at, the step after the one that writes it to u.
# The parts already running keep their clock, whichever way the run executes
# the revised specification; it states every constraint on the run's clock.
#
# An until the data game plays beside a running [t > 3]: the update is
# written to u at step 1 and the game plays from step 2, but the kept clause
# still asks o1 = 1 at steps 4 and 5, as the printed specification says.
add_multiline_repl_test(interpreter_paths-clock_game_keeps_running_part
	"Updated specification[^\n]*\\[t <= 3\\][^\n]* U .*o1\\[4\\] := 1\n.*o1\\[5\\] := 1\n"
	STDIN "run 6 steps always (u[t] = i1[t] && ([t > 3] -> o1[t]:sbf = 1)).\\nF.\\n(o2[t]:sbf = 1) U (o3[t]:sbf = 1).\\nF.\\nF.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|o1\\[[45]\\] := 0|no update was performed"
	REQUIRES ltlsynt)
# An update that revises a running output stays on the safety plan. Written
# at step 0, it takes effect at step 1, and its [t > 2] holds from step 4 on:
# o1 is 0 up to step 3 and 1 from step 4, where the old rule gives way. The
# revised specification states it as [t <= 3] || o1 = 1.
add_multiline_repl_test(interpreter_paths-clock_safety_update
	"Updated specification[^\n]*\\[t < 4\\]\\) \\|\\| o1\\[t\\]:sbf = 0\\) && \\(\\[t <= 3\\] \\|\\| o1\\[t\\]:sbf = 1\\)\\).*Where \\[t >= 4\\], the old rule of o1 gives way to the new one\\..*o1\\[3\\] := 0\n.*o1\\[4\\] := 1\n.*o1\\[6\\] := 1\n"
	STDIN "run 7 steps always (u[t] = i1[t] && o1[t]:sbf = 0).\\nalways (([t > 2] -> o1[t]:sbf = 1) && ([t < 3] -> o1[t]:sbf = 0)).\\nF.\\nF.\\nF.\\nF.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|o1\\[[23]\\] := 1|o1\\[[4-6]\\] := 0|no update was performed")
# An update holds from the step it takes effect at, also beside a time
# constraint that reads no step before t: written at step 0, the update
# asks o1 = 1 from step 1 on, and its [t > 0], which the revised
# specification states as [t > 1], asks o2 = 1 from step 2 on.
add_multiline_repl_test(interpreter_paths-clock_safety_update_first_step
	"o1\\[0\\] := 0.*o1\\[1\\] := 1.*o1\\[2\\] := 1.*o2\\[2\\] := 1"
	"run 3 steps always (u[t] = i1[t] && o1[t]:sbf = 0)."
	"always (o1[t]:sbf = 1 && ([t > 0] -> o2[t]:sbf = 1))."
	"F." "F.")
# A running part keeps its clock at the step a revision takes effect at:
# the update, written at step 6, takes effect at step 7, where the running
# [t > 0] still asks o1 = 1 and the update asks o2 = 1.
add_multiline_repl_test(interpreter_paths-clock_safety_update_after_guard_settles
	"o1\\[6\\] := 1.*o2\\[6\\] := 0.*Updated specification.*o1\\[7\\] := 1.*o2\\[7\\] := 1.*o1\\[8\\] := 1.*o2\\[8\\] := 1"
	"run 9 steps G (([t > 0] -> o1[t]:sbf = 1) && u[t] = i1[t] && u[0] = i1[0] && o2[t]:sbf = 0)."
	"F." "F." "F." "F." "F." "F." "always o2[t]:sbf = 1."
	"F." "F.")
# A running part keeps its clock beside an update that looks back, too: the
# update, written at step 9, takes effect at step 10, where the running
# [t = 10] asks o3[10] = 1, and reads o5[9] = 0.
add_multiline_repl_test(interpreter_paths-clock_running_part_beside_a_lookback_update
	"Updated specification.*o3\\[10\\] := 1\n.*o5\\[10\\] := 1\n"
	STDIN "run 12 steps always (u[t] = i1[t] && o5[t]:bv[1] = 0 && ([t = 10] -> o3[t]:bv[1] = 1)).\\nF.\\nF.\\nF.\\nF.\\nF.\\nF.\\nF.\\nF.\\nF.\\nalways o5[t]:bv[1] != o5[t-1]:bv[1].\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|o3\\[10\\] := 0|no update was performed")
# The same for an alternative a revision keeps as its always body, with its
# time constraints as written (always_split_pairs-revised_alternative_time_
# constraints): the first update, written at step 1, takes effect at step 2,
# and the part runs as (([t < 7] -> o1 = i2) && ([t > 5] -> o1 = 1)), else
# ([t > 5] -> o1 = 1). The second update, written at step 5, takes effect at
# step 6, reads one step back and leaves the part as it is: step 6 asks the
# stronger alternative, whose [t < 7] still holds, so i2[6] = 1 is read and
# o1[6] = 1, which both alternatives ask.
add_multiline_repl_test(interpreter_paths-clock_kept_alternative_beside_a_lookback_update
	"o1\\[5\\] := 0\n.*Updated specification.*o1\\[6\\] := 1\n.*o1\\[7\\] := 1\n.*o1\\[8\\] := 1\n"
	STDIN "run 9 steps always (u[t] = i1[t] && o5[t]:sbf = 0 && ([t < 7] -> o1[t]:sbf = i2[t]:sbf)).\\nF.\\n1\\nalways ([t > 3] -> o1[t]:sbf = 1).\\n1\\nF.\\n1\\nF.\\n1\\nF.\\n1\\nalways o5[t]:sbf = o5[t-1]:sbf'.\\n0\\nF.\\n1\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|o1\\[6\\] := 0|no update was performed|No solution found|non-equation term")
# A part a revision keeps reads the inputs of the steps before its own at
# the first steps of the revision as at any other. The first update, written
# at step 1, takes effect at step 2; the part runs as (([t < 8] -> o4 ^ o1 =
# i2[t-1]) && o1[t-1] = i3[t-1] && ([t > 7] -> o1 = 1)), else ([t > 7] -> o1
# = 1). The extra output lets the first clause read i2 without requiring the
# independent inputs i2 and i3 to agree. The second update, written at step
# 5, takes effect at step 6, reads two steps back from its third step on, o5
# being new to the run, and leaves the part as it is. So i2[6] is read at step 6 for step 7, and the run finds a value of o1
# at every step, 1 at step 8, which both alternatives ask. i2 and i3 come
# from a file; i1 is read at every step.
set(_kept_alt_ones "${CMAKE_CURRENT_BINARY_DIR}/kept_alternative_not_kept_value.in")
file(WRITE "${_kept_alt_ones}" "1\n1\n1\n1\n1\n1\n1\n1\n1\n1\n1\n1\n")
add_multiline_repl_test(interpreter_paths-clock_kept_alternative_reads_the_step_before
	"Updated specification.*Execution step: 5.*Updated specification.*Execution step: 7.*o1\\[7\\] := .*Execution step: 8.*o1\\[8\\] := 1\n"
	"i2:sbf := in file(\"${_kept_alt_ones}\")."
	"i3:sbf := in file(\"${_kept_alt_ones}\")."
	"run 9 steps (always u[t] = i1[t]) && (always ([t > 0] -> (([t < 8] -> (o4[t]:sbf ^ o1[t]:sbf) = i2[t-1]:sbf) && o1[t-1]:sbf = i3[t-1]:sbf)))."
	"F." "always ([t > 5] -> o1[t]:sbf = 1)." "F." "F." "F."
	"always ([t > 1] -> o5[t]:sbf = o5[t-2]:sbf)." "F." "F." "F."
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|no update was performed|no solvable alternative"
	REQUIRES hostfs)

# The scenario above before its extra output o4: o1[t] = i2[t-1] and
# o1[t-1] = i3[t-1] ask i2[t-2] = i3[t-1] of two independent inputs, so no
# strategy exists and the run refuses the specification before any step.
add_multiline_repl_test(interpreter_paths-clock_kept_alternative_inputs_must_agree_unsat
	"Tau specification is unsat"
	"run 9 steps always ([t > 0] -> (u[t] = i1[t] && ([t < 8] -> o1[t]:sbf = i2[t-1]:sbf) && o1[t-1]:sbf = i3[t-1]:sbf))."
	FAIL_REGEX ":= ")

# An update with a smaller lookback than the part it revises. Over o1[t] =
# o2[t-1], the update o1 = i1 && o2 = 1, written at step 2, takes effect at
# step 3, and every alternative asks o1 = i1 = 1 and o2 = 1 from step 3 on.
# Step 0 reads no input, as the running statement is guarded there.
set(_revised_lookback_ones "${CMAKE_CURRENT_BINARY_DIR}/revised_lookback_ones.in")
file(WRITE "${_revised_lookback_ones}" "1\n1\n1\n1\n1\n1\n1\n1\n")
add_multiline_repl_test(interpreter_paths-revision_with_smaller_lookback_holds_at_its_step
	"Updated specification.*o1\\[3\\] := 1\n.*o2\\[3\\] := 1\n.*o1\\[4\\] := 1\n.*o2\\[4\\] := 1\n.*o1\\[5\\] := 1\n.*o2\\[5\\] := 1\n"
	STDIN "i1:bv[1] := in file(\"${_revised_lookback_ones}\").\\nrun 6 steps G([t > 0] -> (u[t] = i3[t] && o1[t]:bv[1] = o2[t-1]:bv[1])).\\nF.\\nalways (o1[t]:bv[1] = i1[t]:bv[1] && o2[t]:bv[1] = 1).\\nF.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|o[12]\\[[345]\\] := 0|no update was performed"
	REQUIRES hostfs)
# The same part revised by an update of the same lookback: from step 3 on o1
# = o2[t-1] and o2 = o2[t-1]' hold, o2[2] being 0.
add_multiline_repl_test(interpreter_paths-revision_with_equal_lookback_holds_at_its_step
	"o2\\[2\\] := 0\n.*Updated specification.*o1\\[3\\] := 0\n.*o2\\[3\\] := 1\n.*o1\\[4\\] := 1\n.*o2\\[4\\] := 0\n.*o1\\[5\\] := 0\n.*o2\\[5\\] := 1\n"
	STDIN "run 6 steps G([t > 0] -> (u[t] = i3[t] && o1[t]:bv[1] = o2[t-1]:bv[1])).\\nF.\\nalways o2[t]:bv[1] = o2[t-1]:bv[1]'.\\nF.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|no update was performed")
# Control without a lookback: the update holds from step 3.
add_multiline_repl_test(interpreter_paths-revision_without_lookback_holds_at_its_step
	"Updated specification.*o1\\[3\\] := 1\n.*o2\\[3\\] := 1\n.*o1\\[4\\] := 1\n.*o2\\[4\\] := 1\n"
	STDIN "i1:bv[1] := in file(\"${_revised_lookback_ones}\").\\nrun 5 steps G(u[t] = i3[t] && o1[t]:bv[1] = o2[t]:bv[1]).\\nF.\\nF.\\nalways (o1[t]:bv[1] = i1[t]:bv[1] && o2[t]:bv[1] = 1).\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|o[12]\\[[34]\\] := 0|no update was performed"
	REQUIRES hostfs)
# Three clocks in one data-game run: the run's, an update's that takes
# effect at step 3, and the next update's, at step 5. The first update asks
# o3 = 0 at its steps 0 and 1 and 1 after, so at steps 3 and 4 and from step
# 5 on; the second, which adds o4, keeps that.
add_multiline_repl_test(interpreter_paths-clock_game_second_revision
	"Updated specification.*o3\\[3\\] := 0\n.*o3\\[4\\] := 0\n.*Updated specification.*o3\\[5\\] := 1\n.*o3\\[6\\] := 1\n.*o3\\[7\\] := 1\n"
	STDIN "run 8 steps (always ([t > 0] -> (u[t] = i1[t] && o1[t]:bv[1] != o1[t-1]:bv[1]))) && (sometimes o2[t]:bv[1] = 1).\\nF.\\nalways (([t > 1] -> o3[t]:bv[1] = 1) && ([t < 2] -> o3[t]:bv[1] = 0)).\\nF.\\nalways o4[t]:bv[1] = 1.\\nF.\\nF.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|o3\\[[34]\\] := 1|o3\\[[5-7]\\] := 0|no update was performed"
	REQUIRES ltlsynt)
# A compositional run revises only the part the update touches, from the
# step the update takes effect at, 2: the touched part keeps the run's
# clock, so o5 (and o6, which follows it) is 0 up to step 3 and 1 from
# step 4.
add_multiline_repl_test(interpreter_paths-clock_compositional_part
	"Updated specification.*o5\\[3\\] := 0\n.*o5\\[4\\] := 1\n.*o6\\[4\\] := 1\n.*o5\\[5\\] := 1\n"
	STDIN "run 8 steps (always ([t > 0] -> u[t] = i1[t])) && (G (F (o2[t]:bv[1] = 1))) && (G (F (o3[t]:bv[1] = 1 && o3[t-1]:bv[1] = 0))) && (always (([t > 3] -> o5[t]:bv[1] = 1) && ([t < 4] -> o5[t]:bv[1] = 0))).\\nalways o6[t]:bv[1] = o5[t]:bv[1].\\nF.\\nF.\\nF.\\nF.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|o5\\[[23]\\] := 1|o5\\[[4-7]\\] := 0|no update was performed|not accepted"
	ENV TAU_LTL_COMPOSITIONAL=on REQUIRES ltlsynt)

# --- step inputs ---------------------------------------------------------------
# A value that does not parse is reported and the same step is asked again,
# with a step budget as without one.
add_multiline_repl_test(interpreter_paths-step_budget_rejected_value_reasks
	"failed to parse the input value for the stream.*o\\[1\\] := F"
	STDIN "run 3 steps always (o[t] = i[t]).\\nT.\\nzzz.\\nF.\\nT.\\nq\\nq\\n"
	NO_FAIL_REGEX)

# --- specification files ---------------------------------------------------------
# With no input to read, the run of a specification file asks to continue
# after each step; q ends it.
add_raw_repl_test(interpreter_paths-spec_file_idle_quit
	"d=$(mktemp -d) && printf 'always o1[t] = 1.\\n' > \"$d/s.tau\" && printf '\\n\\nq\\n' | ${TAU_RUN} \"$d/s.tau\"; r=$?; rm -rf \"$d\"; exit $r"
	"o1\\[2\\] := T"
	FAIL_REGEX "Execution step: 3|Error" REQUIRES hostfs)

# A tuple-typed console input of a specification file is read as one wire
# literal from stdin and echoed back through the tuple output.
add_raw_repl_test(interpreter_paths-spec_file_tuple_console_input
	"d=$(mktemp -d) && printf 'type Point = {a: sbf, b: sbf}.\\ni:Point := in console.\\no:Point := out console.\\nalways o[t] = i[t].\\n' > \"$d/p.tau\" && printf '{ a: \"1\", b: \"0\" }\\n' | ${TAU_RUN} \"$d/p.tau\" -q; r=$?; rm -rf \"$d\"; exit $r"
	"o\\[0\\] := \\{ a: \"1\", b: \"0\" \\}"
	REQUIRES hostfs)

# --- compositional parts ---------------------------------------------------------
# A part whose since clause runs as a safety formula has no data-game
# strategy, so the specification runs as a whole: o2 follows the since.
# Every statement starts at step 0: the clause reads one step ahead instead,
# o2[t+1] from o2[t], and its since asks i2 from step 1, so the inputs 1 and 0
# are those of steps 1 and 2.
add_multiline_repl_test(interpreter_paths-compositional_part_without_data_game
	"o2\\[1\\] := 1\n.*o2\\[2\\] := 0\n"
	STDIN "run 3 steps (G (F (o1[t]:bv[1] = 1))) && (G((o2[t+1]:bv[1] = 1) <-> ((o2[t]:bv[1] = 0) since (i2[t+1]:bv[1] = 1)))).\\n1\\n\\n0\\nq\\n"
	FAIL_REGEX "Error|unsat|not executable"
	ENV TAU_LTL_COMPOSITIONAL=on REQUIRES ltlsynt)

# --- revisions of a data-game run --------------------------------------------------
# Every statement starts at step 0: the running specifications below cover
# their read back with [t > 0] (or [t > 1]), so the run, as before, reads no
# input at step 0 and its updates arrive at the steps the cases name.
# The weak until the update touches is revised as a whole formula: o3 is 1
# from step 3, which discharges the weak until at once.
add_multiline_repl_test(interpreter_paths-data_game_revision_nested_alternative
	"Updated specification[^\n]* W \\(o2\\[t\\]:bv\\[1\\] = 1 && o3\\[t\\]:bv\\[1\\] = 1\\).*o2\\[3\\] := 1\n.*o3\\[3\\] := 1\n.*o3\\[4\\] := 1\n"
	STDIN "run 5 steps (always ([t > 0] -> (u[t] = i1[t] && o1[t]:bv[1] != o1[t-1]:bv[1]))) && (sometimes o2[t]:bv[1] = 1) && ((o3[t]:bv[1] = 0) weak_until (o2[t]:bv[1] = 1 && o3[t]:bv[1] = 1)).\\nF.\\nalways o3[t]:bv[1] = 1.\\nF.\\nF.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "Error|no update was performed" REQUIRES ltlsynt)

# A second revision one step after the first reads, two steps back, a value
# the first revised strategy chose before it started: o3 follows each update.
add_multiline_repl_test(interpreter_paths-data_game_second_revision_reads_first
	"Updated specification.*o3\\[5\\] := 1\n.*Updated specification.*o3\\[6\\] := 0\n"
	STDIN "run 7 steps (always ([t > 1] -> (u[t] = i1[t] && o1[t]:bv[2] != o1[t-2]:bv[2]))) && (sometimes o2[t]:bv[2] = {1}:bv[2]).\\nF.\\nF.\\nalways o3[t]:bv[1] = 1.\\nalways o3[t]:bv[1] = 0.\\nF.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "Error|no update was performed" REQUIRES ltlsynt)

# A fixed step of the update counts from the revision step, and its input is
# read there, and only there: o3[5] takes the value of i3[5].
add_multiline_repl_test(interpreter_paths-data_game_update_fixed_input_step
	"Updated specification[^\n]*o3\\[[5t]\\]:bv\\[1\\] = i3\\[[5t]\\]:bv\\[1\\].*o3\\[5\\] := 1\n"
	STDIN "run 6 steps (always ([t > 0] -> (u[t] = i1[t] && o1[t]:bv[1] != o1[t-1]:bv[1]))) && (sometimes o2[t]:bv[1] = 1).\\nF.\\nF.\\no3[1]:bv[1] = i3[1]:bv[1].\\nF.\\nF.\\n1\\nq\\nq\\n"
	FAIL_REGEX "Error|no update was performed" REQUIRES ltlsynt)

# A new output stream of the update whose file cannot be opened fails the
# update with that I/O error, not as an undecided one: no weaker candidate
# plays in its place, and the run does not go on under the old specification.
add_multiline_repl_test(interpreter_paths-data_game_update_output_file_cannot_open
	"failed to open file.*the streams of the updated specification could not be opened; the update cannot be performed"
	STDIN "o5:bv[1] := out file(\"/nonexistent-tau-test-dir/out.txt\").\\nrun 5 steps (always ([t > 0] -> (u[t] = i1[t] && o1[t]:bv[1] != o1[t-1]:bv[1]))) && (sometimes o2[t]:bv[1] = 1).\\nF.\\nalways o5[t]:bv[1] = 1.\\nF.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "could not be decided|no update was performed|o1\\[3\\] :="
	REQUIRES ltlsynt hostfs)
# The same when the game leaves the candidate undecided under a node cap,
# on codes alone (TAU_TEST_DATA_GAME_NO_FORMULAS, a hook of the tests), and
# the candidate runs as a safety formula instead.
add_multiline_repl_test(interpreter_paths-safety_formula_update_output_file_cannot_open
	"failed to open file.*the streams of the updated specification could not be opened; the update cannot be performed"
	STDIN "o5:bv[1] := out file(\"/nonexistent-tau-test-dir/out.txt\").\\nrun 4 steps (always (u[t] = i1[t] && o1[t]:bv[1] = 1)) && (sometimes o2[t]:bv[1] = 1).\\nF.\\nalways ((o4[t]:bv[4] << {1}:bv[4]) = {8}:bv[4] && max(o6[t]:bv[4], i2[t]:bv[4]) = {15}:bv[4] && o5[t]:bv[1] = 1).\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "could not be decided|no update was performed|o1\\[2\\] :="
	REQUIRES ltlsynt hostfs
	ENV TAU_LTL_FIXPOINT_ROUTE=off TAU_TEST_DATA_GAME_MAX_NODES=128 TAU_TEST_DATA_GAME_NO_FORMULAS=1)

# At step 2 the rule o1 = i3 has no answer beside the update: i3 = 5 cannot give
# o1 << 1 = 8. It gives way there, and the update is not lost with it: o1 is 4,
# the first of 4 and 12, and o6 is 15 beside i2 = 0.
add_multiline_repl_test(interpreter_paths-undecided_revision_is_not_skipped_for_the_update_alone
	"Updated specification[^\n]*\n.*At a step where they contradict the new rule, the old rule of o1 gives way to the new one\\..*\no1\\[2\\] := 4\n.*o6\\[2\\] := 15\n"
	STDIN "run 4 steps (always (u[t] = i1[t] && o1[t]:bv[4] = i3[t]:bv[4])) && (sometimes o2[t]:bv[1] = 1).\\nF.\\n{5}:bv[4]\\nalways ((o1[t]:bv[4] << {1}:bv[4]) = {8}:bv[4] && max(o6[t]:bv[4], i2[t]:bv[4]) = {15}:bv[4]).\\n{5}:bv[4]\\nF.\\n{0}:bv[4]\\n{5}:bv[4]\\nq\\nq\\n"
	FAIL_REGEX "could not be decided|no update was performed"
	REQUIRES ltlsynt bv
	ENV TAU_TEST_DATA_GAME_MAX_NODES=128)

# The game hits the node cap, on codes alone. The strategy of the
# candidate has more than one state: the machine starts in its initial
# state at the revision step, and the run plays the candidate as a safety
# formula from there. Step 0 initializes the lookback, so the two inputs
# before the update are read at steps 1 and 2; o4 and o5 follow the update
# by step 4.
add_multiline_repl_test(interpreter_paths-data_game_revision_undecided_under_node_cap
	"o1\\[2\\] :=.*Updated specification.*o4\\[4\\] := (4|12)\n.*o5\\[4\\] := 15\n"
	STDIN "run 5 steps (always ([t > 0] -> (u[t] = i1[t] && o1[t]:bv[1] != o1[t-1]:bv[1]))) && (sometimes o2[t]:bv[1] = 1).\\nF.\\nalways ((o4[t]:bv[4] << {1}:bv[4]) = {8}:bv[4] && max(o5[t]:bv[4], i2[t]:bv[4]) = {15}:bv[4]).\\nF.\\n{0}:bv[4]\\nF.\\n{0}:bv[4]\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|could not be decided|updated specification is unsat|start at step 0"
	REQUIRES ltlsynt
	ENV TAU_LTL_FIXPOINT_ROUTE=off TAU_TEST_DATA_GAME_MAX_NODES=128 TAU_TEST_DATA_GAME_NO_FORMULAS=1)

# --- revisions of a compositional run ------------------------------------------------
# The second revision reads o2 two steps back, before the first revised
# part started: o2 differs from o2[t-2] after it.
add_multiline_repl_test(interpreter_paths-compositional_second_revision_reads_part
	"Updated specification.*Updated specification[^\n]*o2\\[t-2\\].*o2\\[5\\] := 0\n.*o2\\[6\\] := 1\n"
	STDIN "run 7 steps (always ([t > 0] -> u[t] = i1[t])) && (G (F (o2[t]:bv[1] = 1))) && (G (F (o3[t]:bv[1] = 1 && o3[t-1]:bv[1] = 0))).\\nF.\\nF.\\nalways (o2[t]:bv[1] = 0 || o2[t-1]:bv[1] = 0).\\nalways o2[t]:bv[1] != o2[t-2]:bv[1].\\nF.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "Error|no update was performed|not accepted"
	ENV TAU_LTL_COMPOSITIONAL=on REQUIRES ltlsynt)
# a new output no part plays starts at the revision: o5 is 1, then 0
add_multiline_repl_test(interpreter_paths-compositional_revision_new_lookback_output
	"Updated specification.*o5\\[4\\] := 1\n.*o5\\[5\\] := 0\n"
	STDIN "run 6 steps (always ([t > 0] -> u[t] = i1[t])) && (G (F (o2[t]:bv[1] = 1))) && (G (F (o3[t]:bv[1] = 1 && o3[t-1]:bv[1] = 0))).\\nF.\\nF.\\nalways (([t > 0] -> o5[t]:bv[1] != o5[t-1]:bv[1]) && o5[0]:bv[1] = 1).\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "Error|no update was performed|not accepted"
	ENV TAU_LTL_COMPOSITIONAL=on REQUIRES ltlsynt)

# The second revision reads i2 two steps back, before the first revised
# part started, and is guarded for the step before the run read i2: o4
# follows i2 two steps later.
add_multiline_repl_test(interpreter_paths-compositional_second_revision_reads_input
	"Updated specification[^\n]*i2\\[t-2\\].*o4\\[6\\] := 1\n"
	STDIN "run 7 steps (always ([t > 0] -> u[t] = i1[t])) && (G (F (o2[t]:bv[1] = 1))) && (G (F (o3[t]:bv[1] = 1 && o3[t-1]:bv[1] = 0))).\\nF.\\nF.\\nalways ([t > 0] -> o4[t]:bv[1] = i2[t-1]:bv[1]).\\nalways ([t > 0] -> o4[t]:bv[1] = i2[t-2]:bv[1]).\\n1\\nF.\\n1\\nF.\\n0\\nF.\\n1\\nq\\nq\\n"
	FAIL_REGEX "Error|reads values the run does not keep"
	ENV TAU_LTL_COMPOSITIONAL=on REQUIRES ltlsynt)

# --- revisions that open streams ---------------------------------------------------------
# Once the safety plan wins, failure to open a stream stops the run.
# An existing regular file cannot serve as the directory of either stream.
add_multiline_repl_test(interpreter_paths-update_input_file_cannot_open
	"failed to open file.*the streams of the updated specification could not be opened; the update cannot be performed"
	STDIN "i2:tau := in file(\"${_revision_bits}/in.txt\").\\nrun 4 steps G(u[t] = i1[t] && o1[t] = 0).\\nF.\\nalways o2[t] = i2[t].\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|o1\\[2\\] :=" REQUIRES hostfs)
add_multiline_repl_test(interpreter_paths-update_output_file_cannot_open
	"failed to open file.*the streams of the updated specification could not be opened; the update cannot be performed"
	STDIN "o5:tau := out file(\"${_revision_bits}/out.txt\").\\nrun 4 steps G(u[t] = i1[t] && o1[t] = 0).\\nF.\\nalways o5[t] = 1.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|o1\\[2\\] :=" REQUIRES hostfs)
# A spec file run tells that an update was refused, as the REPL does, and
# without the benchmarks too. The spec names its input file as a native tau
# reads a path: on Windows, the MSYS path of mktemp in the form cygpath -m gives.
add_raw_repl_test(interpreter_paths-file_run_reports_a_refused_update
	"d=$(mktemp -d) && n=$(cygpath -m \"$d\" 2>/dev/null || echo \"$d\") && printf 'F.\\no1[-1] = 1.\\nF.\\nF.\\n' > \"$d/in.txt\" && printf 'i1 : tau := in file(\"%s\").\\nG(u[t] = i1[t] && o1[t] = 0).\\n' \"$n/in.txt\" > \"$d/s.tau\" && ${TAU_RUN} --benchmarks false -q \"$d/s.tau\" 2>&1; r=$?; rm -rf \"$d\"; exit $r"
	"the update is not accepted; no update was performed"
	NO_FAIL_REGEX REQUIRES hostfs)

# The file driver reads "-" from stdin. Neither a failed setup nor a
# failed step should print its timing tree with benchmarks off.
add_multiline_repl_test(interpreter_paths-file_setup_without_benchmarks
	"Tau specification is unsat"
	STDIN "F.\\n" NO_X FLAGS --benchmarks false -q -
	FAIL_REGEX "µs|calculate_fixed_points|transform_to_execution")
add_multiline_repl_test(interpreter_paths-file_input_without_benchmarks
	"failed to open file"
	STDIN "i1 : tau := in file(\"/nonexistent-tau-test-dir/in.txt\").\\nalways (u[t] = i1[t] && o1[t] = 0).\\n"
	NO_X FLAGS --benchmarks false -q -
	FAIL_REGEX "µs|calculate_fixed_points|transform_to_execution" REQUIRES hostfs)
add_multiline_repl_test(interpreter_paths-file_setup_with_benchmarks
	"Tau specification is unsat.*reading input.*calculate_fixed_points"
	STDIN "F.\\n" NO_X FLAGS --benchmarks true -q -
	FAIL_REGEX "calculate_fixed_points.*calculate_fixed_points")

# --- streams of a run ----------------------------------------------------------------------
# A data-game run whose input or output file cannot be opened is refused
# before its first step.
add_multiline_repl_test(interpreter_paths-data_game_input_file_cannot_open
	"failed to open file \\(name=/nonexistent-tau-test-dir/in.txt\\)"
	STDIN "i2:bv[1] := in file(\"/nonexistent-tau-test-dir/in.txt\").\\nrun 3 steps (always ([t > 0] -> o1[t]:bv[1] != o1[t-1]:bv[1])) && (sometimes o2[t]:bv[1] = i2[t]:bv[1]).\\nq\\nq\\n"
	FAIL_REGEX "o1\\[0\\] :=" REQUIRES ltlsynt hostfs)
add_multiline_repl_test(interpreter_paths-data_game_output_file_cannot_open
	"failed to open file \\(name=/nonexistent-tau-test-dir/out.txt\\)"
	STDIN "o2:bv[1] := out file(\"/nonexistent-tau-test-dir/out.txt\").\\nrun 3 steps (always ([t > 0] -> o1[t]:bv[1] != o1[t-1]:bv[1])) && (sometimes o2[t]:bv[1] = 1).\\nq\\nq\\n"
	FAIL_REGEX "o1\\[0\\] :=" REQUIRES ltlsynt hostfs)

# A run of a specification file stops when an output cannot be written. The
# node mount of a wasm build does not pass the refusal of /dev/full on.
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux" AND NOT EMSCRIPTEN)
	add_raw_repl_test(interpreter_paths-spec_file_output_write_fails
		"d=$(mktemp -d) && printf 'o1:tau := out file(\"/dev/full\").\\nalways o1[t] = 1.\\n' > \"$d/s.tau\" && printf '\\n\\nq\\n' | ${TAU_RUN} --benchmarks false \"$d/s.tau\"; r=$?; rm -rf \"$d\"; echo status=$r"
		"failed to write to the output stream \\(name=o1\\).*Execution stopped on a failed step.*status=1"
		FAIL_REGEX "µs|read_step_inputs|produce_step_solution" REQUIRES hostfs)
endif()

# The update stream takes the largest value the step allows: u & o2 = 0
# with o2 = 0 gives u = T.
add_multiline_repl_test(interpreter_paths-update_stream_takes_max_value
	"o2\\[0\\] := F\n.*u\\[0\\] +:= T\n.*u\\[1\\] +:= T\n"
	STDIN "run 2 steps always (u[t] & o2[t] = 0 && o1[t] = 0).\\n\\n\\nq\\nq\\n")

# The this stream after an update that the old rules contradict where i2 != 0. Where
# i2 = 0 they hold beside it, so o3 = o2 = 0 there. Elsewhere o2 has to change and o3
# need not: o3 >= i2, which the old rules ask of it, stays, and at step 3, where i2 = 1,
# o3 is 1. o1 = this says the same.
add_multiline_repl_test(interpreter_paths-this_stream_after_conditional_update
	"Updated specification[^\n]*: always \\(u\\[t\\]:tau = i1\\[t\\]:tau && this\\[t\\]:tau = o1\\[t\\]:tau && o2\\[t\\]:tau = 0 && \\(i2\\[t\\]:tau = 0 \\|\\| i2\\[t\\]:tau o3\\[t\\]:tau' = 0\\) && \\(o3\\[t\\]:tau = 0 \\|\\| i2\\[t\\]:tau != 0\\)\\)\n.*Where i2\\[t\\] != 0, the old rules of o2 and o3 give way to the new one\\..*o1\\[2\\] := [^\n]*o2\\[t\\]:tau = 0 [^\n]*\n.*o2\\[2\\] := F\n.*o3\\[2\\] := F\n.*o2\\[3\\] := F\n.*o3\\[3\\] := T\n"
	STDIN "run 4 steps G(u[t] = i1[t] && this[t] = o1[t] && (i2[t] & o2[t]) = i2[t] && o3[t] = (o2[t] | i2[t])).\\nF.\\nF.\\nalways o2[t] = 0.\\nT.\\nF.\\nF.\\nF.\\nT.\\nq\\nq\\n")

# The second update, o2[t-1] = 0, asks o2 = 0 of every step, by what it asks of the
# next one. Where i2 != 0 the first one, o2 >= i2, contradicts that and gives way: a
# step that played o2 = 1 for it would leave the next step without an answer. i2 and
# i3 are 0 up to step 4, where the second update takes effect. No rule reads them after it.
set(_middle_alt_ones "${CMAKE_CURRENT_BINARY_DIR}/middle_alternative_ones.in")
file(WRITE "${_middle_alt_ones}" "F.\nF.\nF.\nF.\nF.\nT.\nT.\nT.\nT.\nT.\nT.\nT.\n")
add_multiline_repl_test(interpreter_paths-middle_alternative_keeps_last_playable
	"Updated specification[^\n]*: always \\(u\\[t\\]:tau = i1\\[t\\]:tau && o2\\[t-1\\]:tau = 0 && o2\\[t\\]:tau = 0\\)\n.*Where o2\\[t-1\\] = 0 && i2\\[t\\] != 0, the old rule of o2 gives way to the new one\\..*o2\\[8\\] := F\n.*o2\\[9\\] := F\n"
	STDIN "i2:tau := in file(\"${_middle_alt_ones}\").\\ni3:tau := in file(\"${_middle_alt_ones}\").\\nrun 10 steps G([t > 0] -> (u[t] = i1[t] && (o2[t] & i3[t]) = 0 && (o2[t-1] & o2[t]) = o2[t-1])).\\nalways ((i2[t] & o2[t]) = i2[t] && (o2[t-1] & o2[t]) = o2[t-1]).\\nF.\\nalways o2[t-1] = 0.\\nF.\\nF.\\nF.\\nF.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "o2\\[[4-9]\\] := T|no solvable alternative|No solution found|no update was performed" REQUIRES hostfs)

# Control: where the old rule and the update have a common answer the step plays
# it: at step 3 (i3 = 1, i2 = 0) o2 = i3 gives o2[3] = 1, where the update alone
# would leave o2 at 0.
add_multiline_repl_test(interpreter_paths-conditional_alternative_still_followed
	"Updated specification[^\n]*\n.*Where i2\\[t\\] i3\\[t\\] != i2\\[t\\], the old rule of o2 gives way to the new one\\..*o2\\[3\\] := T\n.*o2\\[4\\] := F\n"
	STDIN "run 5 steps G(u[t] = i1[t] && o2[t] = i3[t]).\\nF.\\nF.\\nalways (o2[t] i2[t] = i2[t] && o3[t] = 0).\\nF.\\nF.\\nF.\\nF.\\nF.\\nF.\\nT.\\nF.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "o2\\[3\\] := F|no solvable alternative")

# --- uninterpreted constants and revisions ------------------------------------------------
# The constraint on an uninterpreted constant is solved with the part that
# outputs it: o1 is nonzero, as <:a> is. Under the least-model rule a
# constant of type tau that must not be 0 and is otherwise free takes the
# least value other than 0 over the tau constants of its condition, none
# here, so 1 (devel ran it with a value the solver picked; a later round
# refused the run, UNKNOWN).
add_multiline_repl_test(interpreter_paths-uconst_constraint_holds_in_outputs
	"<:a>(:[a-z]+(\\[[0-9]+\\])?)? := [^\r\n]+[\r\n].*o1\\[0\\] := [^\r\n]+[\r\n].*o1\\[1\\] := [^\r\n]+[\r\n]"
	STDIN "run 2 steps always o1[t] = <:a> && <:a> != 0.\\nq\\nq\\n"
	FAIL_REGEX "UNKNOWN|o1\\[[0-9]\\] := (0|F)[\r\n]|<:a>(:[a-z]+(\\[[0-9]+\\])?)? := (0|F)[\r\n]|<:a>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:a>(:[a-z]+(\\[[0-9]+\\])?)? := |Assertion|Segmentation fault|terminate called")

# Keeping the running goal o2 = 1 beside the update o2 = 3 loses from the
# values already played, so the goal gives way and o2 is 3 from step 4.
add_multiline_repl_test(interpreter_paths-data_game_revision_drops_conflicting_goal
	"Updated specification.*o2\\[4\\] := 3\n.*o2\\[5\\] := 3\n"
	STDIN "run 6 steps (always ([t > 0] -> (u[t] = i1[t] && o1[t]:bv[2] != o1[t-1]:bv[2]))) && (sometimes o2[t]:bv[2] = {1}:bv[2]).\\nF.\\nF.\\nalways o2[t]:bv[2] = {3}:bv[2].\\nF.\\nF.\\nF.\\nq\\nq\\n"
	REQUIRES ltlsynt)

# An update over a new input reads it from the revision step: o2[4] is the
# input 2.
add_multiline_repl_test(interpreter_paths-data_game_revision_reads_new_input
	"o2\\[4\\] := 2\n"
	STDIN "run 6 steps (always ([t > 0] -> (u[t] = i1[t] && o1[t]:bv[2] != o1[t-1]:bv[2]))) && (sometimes o2[t]:bv[2] = {1}:bv[2]).\\nF.\\nF.\\nalways o2[t]:bv[2] = i2[t]:bv[2].\\nF.\\n{2}:bv[2]\\nF.\\n{2}:bv[2]\\nq\\nq\\n"
	REQUIRES ltlsynt)

# A governor that amends itself on two approvals: after step 0 its revision has
# an alternative that holds only for some inputs, which the run keeps and
# plays when the inputs allow it. Keeping it is no failure, so no line says
# the part reduces to false; step 2 still warns that the update was not
# applied.
add_raw_repl_test(interpreter_paths-kept_conditional_alternative_is_not_reported
	"printf '2\\n1\\n0\\n' > cond_alt_cnt.in && printf 'always ((i_c[t]:bv[8] >= {1}:bv[8]) ? (u[t]:tau = i_p[t]:tau) : (u[t]:tau = 0)).\\nalways o1[t]:bv[1] = {1}:bv[1].\\nalways o1[t]:bv[1] = {0}:bv[1].\\n' > cond_alt_prop.in && ${TAU_RUN} -e 'i_c:bv[8] := in file(\"cond_alt_cnt.in\"). i_p:tau := in file(\"cond_alt_prop.in\"). run 3 steps always ((i_c[t]:bv[8] >= {2}:bv[8]) ? (u[t] = i_p[t]) : (u[t] = 0))' < /dev/null; r=$?; rm -f cond_alt_cnt.in cond_alt_prop.in; echo rc=$r"
	"o1\\[2\\] := 1[^~]*update stream u solved to 0[^~]*rc=0"
	FAIL_REGEX "reduces to false|${TAU_REPL_DEFAULT_FAIL_REGEX}" REQUIRES hostfs bv)

# Under a node cap, on codes alone, the strategy runs as a two-state Mealy
# safety encoding. The update, written at step 1, takes effect at step 2. Its
# part o4 = 1 holds from step 2 on, while the encoding is asked from the end
# of its lookback on: o1[2] is free, and o1 alternates from step 3.
add_multiline_repl_test(interpreter_paths-mealy_revision_restarts_its_lookback
	"Updated specification[^\n]*\n.*o4\\[2\\] := 1\n.*o1\\[3\\] := 1\n.*o4\\[3\\] := 1\n.*o1\\[4\\] := 0\n.*o4\\[4\\] := 1\n.*o1\\[5\\] := 1\n.*o4\\[5\\] := 1\n|Updated specification[^\n]*\n.*o4\\[2\\] := 1\n.*o1\\[3\\] := 0\n.*o4\\[3\\] := 1\n.*o1\\[4\\] := 1\n.*o4\\[4\\] := 1\n.*o1\\[5\\] := 0\n.*o4\\[5\\] := 1\n"
	STDIN "run 6 steps (always ([t > 0] -> (u[t] = i1[t] && o1[t]:bv[1] != o1[t-1]:bv[1]))) && (sometimes o2[t]:bv[1] = 1).\\nF.\\nalways o4[t]:bv[1] = 1.\\nF.\\nF.\\nF.\\nF.\\nq\\nq\\n"
	REQUIRES ltlsynt
	ENV TAU_LTL_FIXPOINT_ROUTE=off TAU_TEST_DATA_GAME_MAX_NODES=16 TAU_TEST_DATA_GAME_NO_FORMULAS=1)
# In a safety run the part an update leaves as it is plays on: o1 differs
# from the step before at step 3 as well, the step the update o4 = 1 takes
# effect at.
add_multiline_repl_test(interpreter_paths-safety_revision_keeps_a_lookback_running
	"Updated specification.*o1\\[3\\] := 1\n.*o4\\[3\\] := 1\n.*o1\\[4\\] := 0\n.*o4\\[4\\] := 1\n.*o1\\[5\\] := 1\n.*o4\\[5\\] := 1\n"
	STDIN "run 6 steps always ([t > 0] -> (u[t] = i1[t] && o1[t]:bv[1] != o1[t-1]:bv[1])) && (o1[0]:bv[1] = 0) .\\nF .\\nalways o4[t]:bv[1] = 1 .\\nF .\\nF .\\nF .\\nq\\nq\\n")
# The same for a kept clause that looks back two steps under a time
# constraint, whose flag goes on through the update o4 = 1 written at step 4:
# o1 is 0, 0, 1, 1, 0 up to step 4 and goes on as 0, 1, 1, 0; o4 = 1 holds
# from step 5.
add_multiline_repl_test(interpreter_paths-safety_revision_keeps_a_lookback_of_two_running
	"Updated specification[^\n]*\n.*o1\\[5\\] := 0\n.*o4\\[5\\] := 1\n.*o1\\[6\\] := 1\n.*o4\\[6\\] := 1\n.*o1\\[7\\] := 1\n.*o4\\[7\\] := 1\n.*o1\\[8\\] := 0\n.*o4\\[8\\] := 1\n"
	STDIN "run 9 steps always ([t > 1] -> (u[t] = i1[t] && o1[t]:bv[1] != o1[t-2]:bv[1])) && (o1[0]:bv[1] = 0) && (o1[1]:bv[1] = 0) .\\nF .\\nF .\\nalways o4[t]:bv[1] = 1 .\\nF .\\nF .\\nF .\\nF .\\nq\\nq\\n")
# An update the running specification already implies revises nothing
# (README, pointwise revision details). Written at step 2, the clause o1[t]
# != o1[t-1] under [t > 0] reads [t > 3] on the run's clock, which the running
# clause implies: the specification stays as it is and o1 alternates on.
add_multiline_repl_test(interpreter_paths-implied_update_keeps_the_lookback_running
	"says this already.*o1\\[3\\] := 1\n.*o1\\[4\\] := 0\n.*o1\\[5\\] := 1\n"
	STDIN "run 6 steps always (u[t] = i1[t]) && always ([t > 0] -> o1[t]:bv[1] != o1[t-1]:bv[1]) .\\nF .\\nF .\\nalways ([t > 0] -> o1[t]:bv[1] != o1[t-1]:bv[1]) .\\nF .\\nF .\\nF .\\nq\\nq\\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|Updated specification[^\n]*\\[t <= 3\\]|o1\\[3\\] := 0")
# The clauses of an update all hold from the step it takes effect at:
# written at step 0, o2 = 1, of a part the run did not have, holds from step
# 1, and so does o5 = o5[t-1]', which revises o5 = 0: o5 is 0, 1, 0, 1.
add_multiline_repl_test(interpreter_paths-new_parts_of_an_update_start_together
	"Updated specification[^\n]*\n.*o2\\[1\\] := 1\n.*o5\\[1\\] := 1\n.*o2\\[2\\] := 1\n.*o5\\[2\\] := 0\n.*o2\\[3\\] := 1\n.*o5\\[3\\] := 1\n"
	STDIN "run 4 steps always (u[t] = i1[t] && o1[t]:bv[1] = 0 && o5[t]:bv[1] = 0) .\\nalways (o2[t]:bv[1] = 1 && o5[t]:bv[1] = o5[t-1]:bv[1]') .\\nF .\\nF .\\nF .\\nq\\nq\\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|o2\\[[1-3]\\] := 0|no update was performed")
# The update reads the values played before it (README, pointwise revision
# details): u[t] = i[t] | i[t-1], written at step 3, reads i[3], the update
# itself, at step 4: u[4] is the update again, which the specification implies
# by then and which revises nothing. i is F, F, T, F from step 4 on, so u[5] =
# F and u[6] = u[7] = T. The Python update tests pin the same values through
# the bindings.
add_multiline_repl_test(interpreter_paths-revision_lookback_reads_the_revision_step
	"Updated specification[^\n]*\n.*u\\[4\\] *:= always [^\n]*i\\[t-1\\][^\n]*\n.*u\\[5\\] *:= F\n.*u\\[6\\] *:= T\n.*u\\[7\\] *:= T\n"
	STDIN "run 8 steps always u[t] = i[t].\\nT.\\nF.\\nT.\\nalways u[t] = i[t] | i[t-1].\\nF.\\nF.\\nT.\\nF.\\nq\\nq\\n")
# The disequalities an update adds at step 1 hold at every step from 2 on,
# o2[2] != o2[1] = 0 included (README, pointwise revision details).
add_raw_repl_test(interpreter_paths-revised_disequalities_hold_from_the_first_step
	"printf 'run 6 steps always (u[t] = i1[t] && o2[t]:sbf = 0 && o3[t]:sbf = 0).\\nF.\\nalways (o2[t]:sbf != o3[t]:sbf && o2[t]:sbf != o2[t-1]:sbf).\\nF.\\nF.\\nF.\\nF.\\nq\\nq\\n' | ${TAU_RUN} -X | bash ${TAU_DISTINCT_CHECKER} 2 o2:o3 o2:o2-1"
	"Updated specification.*o2\\[2\\] := .*o3\\[2\\] := .*distinct outputs at 4 steps"
	FAIL_REGEX "Error|unsat|EQUAL OUTPUTS|o2\\[2\\] := (0|F)[\r\n]")
# A time constraint of an update is asked at each step from the one the
# update takes effect at, its step 0: conjoined, [t >= 2] is false there, so
# the update is 0 and changes nothing, also where it revises a running part;
# as a guard it makes the clause hold from two steps later on. Written at step
# 0, `guarded` asks o3[t-2] = 1 from step 3 on, so o3 = 1 from step 1.
foreach(_case new_output running_output)
	if(_case STREQUAL "new_output")
		set(_running "always u[t] = i1[t]")
	else()
		set(_running "always (u[t] = i1[t] && o3[t]:bv[1] = 0)")
	endif()
	add_multiline_repl_test(interpreter_paths-update_false_at_its_first_step_is_refused_${_case}
		"(no update was performed|the rule was not applied).*Execution step: 2"
		STDIN "run 3 steps ${_running}.\\nalways ([t>=2] && o3[t-2]:bv[1] = 1).\\nF.\\nF.\\nq\\nq\\n"
		FAIL_REGEX "Updated specification|Assertion|Aborted")
endforeach()
add_multiline_repl_test(interpreter_paths-update_guarded_by_a_time_constraint
	"Updated specification[^\n]*\n.*o3\\[1\\] := 1\n.*o3\\[2\\] := 1\n.*o3\\[3\\] := 1\n.*o3\\[4\\] := 1\n"
	STDIN "run 5 steps always u[t] = i1[t].\\nalways ([t>=2] -> o3[t-2]:bv[1] = 1).\\nF.\\nF.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|no update was performed|reduces to false")
# A fixed step of an update is counted from the step the update takes effect
# at, and its always clauses hold there too: written at step 0, o3[0] = 1 asks
# o3[1] = 1, which o3[t] = 0 contradicts, so the update is refused, beside a
# clause that looks back or not, and the run goes on by its old rule.
foreach(_case new_output running_output)
	if(_case STREQUAL "new_output")
		set(_running "always u[t] = i1[t]")
		set(_goes_on "Execution step: 1.*Execution step: 2")
	else()
		set(_running "always (u[t] = i1[t] && o3[t]:bv[1] = 0)")
		set(_goes_on "o3\\[1\\] := 0\n.*o3\\[2\\] := 0\n")
	endif()
	add_multiline_repl_test(interpreter_paths-update_against_its_own_fixed_step_is_refused_${_case}
		"(no update was performed|the rule was not applied).*${_goes_on}"
		STDIN "run 3 steps ${_running}.\\nalways (o3[0]:bv[1] = 1 && o3[t]:bv[1] = 0 && ([t > 0] -> o4[t-1]:bv[1] = 0)).\\nF.\\nF.\\nq\\nq\\n"
		FAIL_REGEX "Updated specification|o3\\[[12]\\] := 1|Assertion|Aborted")
endforeach()
# Under a time constraint that leaves its first step out, the same clauses
# hold together: o3[1] = 1, and o3 = 0 from step 2.
add_multiline_repl_test(interpreter_paths-update_fixed_step_beside_a_guarded_clause
	"Updated specification[^\n]*\n.*o3\\[1\\] := 1\n.*o4\\[1\\] := 0\n.*o3\\[2\\] := 0\n.*o4\\[2\\] := 0\n.*o3\\[3\\] := 0\n"
	STDIN "run 4 steps always (u[t] = i1[t] && o3[t]:bv[1] = 0).\\nalways (o3[0]:bv[1] = 1 && ([t > 0] -> (o3[t]:bv[1] = 0 && o4[t-1]:bv[1] = 0))).\\nF.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|no update was performed|reduces to false")
# The running clause gives way at the step the update fixes and holds again
# after it: o3[1] = 0 by the update, written at step 0, and o3 = 1 from step 2.
add_multiline_repl_test(interpreter_paths-revised_part_keeps_its_rule_after_a_fixed_step
	"o3\\[0\\] := 1\n.*Updated specification[^\n]*\n.*o3\\[1\\] := 0\n.*o4\\[1\\] := 0\n.*o3\\[2\\] := 1\n.*o4\\[2\\] := 0\n.*o3\\[3\\] := 1\n.*o4\\[3\\] := 0\n.*o3\\[4\\] := 1\n"
	STDIN "run 5 steps always (u[t] = i1[t] && o3[t]:bv[1] = 1).\\nalways (o3[0]:bv[1] = 0 && ([t > 0] -> o4[t-1]:bv[1] = 0)).\\nF.\\nF.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|no update was performed|reduces to false")

# A realizable update whose goal is a disjunction keeps its value: the tau
# constant is not 0, although neither disjunct is realizable alone.
add_multiline_repl_test(interpreter_paths-update_disjunctive_goal_keeps_its_value
	"u\\[1\\] *:= always o2\\[t\\]:bv\\[1\\] = i2\\[t\\]:bv\\[1\\] && F o2"
	STDIN "run 4 steps G(u[t] = i1[t] && o1[t] = 0).\\nF.\\n(always o2[t]:bv[1] = i2[t]:bv[1]) && ((sometimes o2[t]:bv[1] = 1) || (always o2[t]:bv[1] = 0)).\\nF.\\n0\\nF.\\n0\\nq\\nq\\n"
	FAIL_REGEX "solved to 0|u\\[1\\] *:= F\n" REQUIRES ltlsynt)
# Such an update needs a game to run: the safety run hands the revised
# specification to the data game, whose strategy copies i2 into o2.
add_multiline_repl_test(interpreter_paths-update_realizable_disjunctive_goal
	"Updated specification.*o2\\[2\\] := 0\n.*o2\\[3\\] := 1\n"
	STDIN "run 4 steps G(u[t] = i1[t] && o1[t] = 0).\\nF.\\n(always o2[t]:bv[1] = i2[t]:bv[1]) && ((sometimes o2[t]:bv[1] = 1) || (always o2[t]:bv[1] = 0)).\\nF.\\n0\\nF.\\n1\\nq\\nq\\n"
	FAIL_REGEX "no update was performed" REQUIRES ltlsynt)
# Each clause loses on its own, but the winning disjunction needs o2.
add_multiline_repl_test(interpreter_paths-disjunctive_update_output_file_cannot_open
	"failed to open file[^\n]*revision_bits\\.in/out\\.txt.*the streams of the updated specification could not be opened"
	STDIN "o2:bv[1] := out file(\"${_revision_bits}/out.txt\").\\nrun 4 steps G(u[t] = i1[t] && o1[t] = 0).\\nF.\\n(always o2[t]:bv[1] = i2[t]:bv[1]) && ((sometimes o2[t]:bv[1] = 1) || (always o2[t]:bv[1] = 0)).\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|o1\\[2\\] :=" REQUIRES ltlsynt hostfs)

# --- values that grow with every step ---------------------------------------------
# No size of the values of o1 makes the solver give up on them: only the time
# and memory limits bound a step, so every step finds its value, and none
# fails as a step whose specification has no solution (unsat).
add_multiline_repl_test(interpreter_paths-growing_values_have_no_size_cap
	"o1\\[3\\] := "
	STDIN "run 4 steps always ([t > 0] -> (o1[t]:sbf != o1[t-1]:sbf && o1[t]:sbf != 0 && o1[t]:sbf != 1 && o1[t]:sbf != {a}:sbf)).\\nq\\n"
	FAIL_REGEX "found no solution for the current step|has no solvable alternative|No valid witness|Assertion|Segmentation fault|terminate called"
	REQUIRES sbf)
# An update of a fixed step beside a goal plays both: written at step 0, it asks
# o2 = 0 at step 1 and o2 = 1 at some step from there on. The fixed step was
# dropped from the executed formula, and step 1 played 1.
add_multiline_repl_test(interpreter_paths-update_of_a_fixed_step_beside_a_goal
	"o2\\[1\\] := 0\n.*o2\\[[234]\\] := 1\n"
	STDIN "run 5 steps G(u[t] = i1[t])\\no2[0]:sbf = 0 && F(o2[t]:sbf = 1)\\nF\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "o2\\[1\\] := 1|no update was performed|Error|Assertion|Aborted"
	REQUIRES sbf)

# The type of a stream can also come from a constant it is compared with: the
# update reads i1 as bv[16], the run as bv[8], and i1 is not annotated, so the
# input is taken and the update is refused at the end of the step. Before that,
# the step compares u[0] with i0[0], which are one set written in two ways,
# while o1[0] is still open: that decision takes i1 at the type the update gives
# it (literal_stream_types_scope). The run then plays the next steps.
add_multiline_repl_test(interpreter_paths-update_of_other_inferred_type_compared_then_refused
	"i1:bv\\[16\\] in the update, i1:bv\\[8\\] in the run.*u\\[1\\] +:= F"
	STDIN "run 2 steps always (u[t] = i0[t] && (i1[t]:bv[8] = { 1 }:bv[8] -> o1[t]:bv[8] = { 1 }:bv[8]))\\nalways (i1[t] = ({ 5 }:bv[16]) -> o2[t]:bv[8] = { 1 }:bv[8])\\n0\\nF\\n0\\nq\\nq\\n"
	FAIL_REGEX "Incompatible type information|could not be decided|Updated specification|Assertion|Aborted"
	REQUIRES bv)
# as above with an update that reads an uninterpreted constant
add_multiline_repl_test(interpreter_paths-update_with_constant_of_other_inferred_type_compared
	"i1:bv\\[16\\] in the update, i1:bv\\[8\\] in the run.*u\\[1\\] +:= F"
	STDIN "run 2 steps always (u[t] = i0[t] && (i1[t]:bv[8] = { 1 }:bv[8] -> o1[t]:bv[8] = { 1 }:bv[8]))\\nalways (i1[t] = ({ 5 }:bv[16]) -> o2[t]:bv[8] = <:c>:bv[8])\\n0\\nF\\n0\\nq\\nq\\n"
	FAIL_REGEX "Incompatible type information|could not be decided|Updated specification|Assertion|Aborted"
	REQUIRES bv)
