#
# The Boolean table of the design note on sets of programs (T1-T17, H1, G1,
# P1), one input i1 and one visible output o1 over sbf. A bare data formula
# of the note is a test at step 0, written here with the fixed positions
# i1[0] and o1[0]. A verdict T means the expression denotes a nonempty set
# of programs, F an empty one. A set is the value `{ S }:tau` (one Boolean
# algebra for type tau, 21 Dec 2026: the program-set braces `{ { S }:tau }`
# are a syntax error now), with the operators of sets between values.
#
# The note's interface has one input. The universe of programs is fixed
# now: every program may read any input stream, declared, named or not.
# Where the note's answer relies on the one input, the answer changes, and
# the row says FLIPPED: T9 with no input declared (a program may set o1[0]
# from another input, so both complements meet) and T10 (the two failures
# need i1 to stay 0, but o1[0] may follow another input). A row with no
# input is still written a second time beside `_reads_i1`, a set over i1
# and a second output o2 that every program with o2 = 0 is in.
#
# Every case passes on devel a67e8080a: they are conformance controls of the
# note's table, not regressions of a fix. Each verdict is matched as the
# numbered answer of the one command, %1, at the end of its line, except
# T14, which keeps the lines of f2155a283 on review/ohad-prs (the same
# change made there) so that the two merge cleanly.
#

include(add_repl_test)

set(_x "i1[t]:sbf")
set(_y "o1[t]:sbf")
set(_x0 "i1[0]:sbf")
set(_y0 "o1[0]:sbf")
set(_reads_i1 "{ always (i1[t]:sbf = 0 -> o2[t]:sbf = 0) }:tau")

# note_verdict(<name> <expression> <T|F>)
function(note_verdict name expr verdict)
	if(verdict STREQUAL "T")
		set(_other "F")
	else()
		set(_other "T")
	endif()
	add_repl_test(program_set_note-${name} "realizable ${expr}"
		"%1: ${verdict}\n" NO_TRACE
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%1: ${_other}"
		REQUIRES ltlsynt sbf)
endfunction()

note_verdict(T1_complement_of_copier
	"{ G(${_y} = ${_x}) }:tau'" T)
note_verdict(T2_set_and_its_complement
	"{ G(${_y} = ${_x}) }:tau & { G(${_y} = ${_x}) }:tau'" F)
note_verdict(T3_copier_outside_eventually_one
	"{ G(${_y} = ${_x}) }:tau & { F(${_y} = 1) }:tau'" T)
note_verdict(T4_copier_entails_the_implication
	"{ G(${_y} = ${_x}) }:tau & { G(${_x} = 1 -> ${_y} = 1) }:tau'" F)
note_verdict(T5_union_cannot_fit_both_inputs
	"({ ${_y0} = 1 }:tau | { ${_y0} = 0 }:tau) & { ${_x0} = 1 <-> ${_y0} = 1 }:tau" F)
note_verdict(T6_complement_of_an_input_test
	"{ ${_x0} = 1 }:tau'" T)
note_verdict(T7_complement_of_a_tautology
	"{ ${_y0} = ${_y0} }:tau'" F)
note_verdict(T7_complement_of_a_tautology_reading_i1
	"{ ${_y0} = ${_y0} }:tau' & ${_reads_i1}" F)
note_verdict(T8_distinct_values_of_one_type
	"{ (${_x0} != 0 && ${_x0} != 1) -> ${_y0} != ${_x0} }:tau' & { (${_x0} != 0 && ${_x0} != 1) -> ${_y0} != ${_x0}' }:tau'" T)
# T9: the note's T holds over programs that read i1
note_verdict(T9_first_output_varies_with_first_input_reading_i1
	"{ ${_y0} = 1 }:tau' & { ${_y0} != 1 }:tau' & ${_reads_i1}" T)
# The universe of programs is fixed: with or without i1 declared, T9 as
# written is T, as in the note. FLIPPED from F with no input declared (that
# answer gave each program that reads no declared input one trace). The
# same with the semantic operators (the coordinator's example).
add_repl_test(program_set_note-T9_with_i1_declared
	"i1 : sbf := in console. realizable { ${_y0} = 1 }:tau' & { ${_y0} != 1 }:tau'"
	"%[0-9]+: T\n" NO_TRACE REQUIRES ltlsynt sbf)
add_repl_test(program_set_note-T9_with_no_input_declared
	"realizable { ${_y0} = 1 }:tau' & { ${_y0} != 1 }:tau'"
	"%1: T\n" NO_TRACE FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%1: F" REQUIRES ltlsynt sbf)
add_repl_test(program_set_note-T9_semantic_with_i1_declared
	"i1 : sbf := in console. realizable -(${_y0} = 1) &&& -(${_y0} != 1)"
	"%[0-9]+: T\n" NO_TRACE REQUIRES ltlsynt sbf)
add_repl_test(program_set_note-T9_semantic_with_no_input_declared
	"realizable -(${_y0} = 1) &&& -(${_y0} != 1)"
	"%1: T\n" NO_TRACE FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%1: F" REQUIRES ltlsynt sbf)
# A fixed step beside a temporal operator is written under one.
# FLIPPED from F (the note's one-input interface): with i1 kept at 0, a
# program may still output o1[0] = 1 or not by another input it reads, and
# so break each implication on some input sequence.
note_verdict(T10_zero_input_can_have_two_outputs_by_another_input
	"{ (G(${_x} = 0)) -> (always ${_y0} != 1) }:tau' & { (G(${_x} = 0)) -> (always ${_y0} = 1) }:tau'" T)
note_verdict(T10_first_failure_alone
	"{ (G(${_x} = 0)) -> (always ${_y0} != 1) }:tau'" T)
note_verdict(T10_second_failure_alone
	"{ (G(${_x} = 0)) -> (always ${_y0} = 1) }:tau'" T)
note_verdict(T11_eventually_but_not_recurring
	"{ F(${_y} = 1) }:tau & { G F(${_y} = 1) }:tau'" T)
note_verdict(T12_respond_to_nonzero_inputs
	"{ G(${_x} != 0 -> F(${_y} = 1)) }:tau & { F(${_y} = 1) }:tau'" T)
note_verdict(T13_recurring_entails_eventually
	"{ G F(${_y} = 1) }:tau & { F(${_y} = 1) }:tau'" F)
# T14: a parameter is never quantified, and c = 0 is one of its values
add_repl_test(program_set_note-T14_some_parameter
	"realizable { G(${_x} & <:c> = 0) }:tau" ": T\n" NO_TRACE
	REQUIRES ltlsynt sbf)
note_verdict(T15_complement_of_everything
	"({ ${_y0} = 1 }:tau | { ${_y0} = 1 }:tau')'" F)
note_verdict(T15_complement_of_everything_reading_i1
	"({ ${_y0} = 1 }:tau | { ${_y0} = 1 }:tau')' & ${_reads_i1}" F)
note_verdict(T16_constant_one_is_no_copier
	"{ G(${_x} = 1 -> ${_y} = 1) }:tau & { G(${_y} = ${_x}) }:tau'" T)
note_verdict(T17_first_input_need_not_be_one
	"{ ${_x0} = 1 <-> ${_y0} = 1 }:tau & { ${_y0} = 1 }:tau'" T)
# H1: the unselected complement of a tautology asks for no violating path
note_verdict(H1_union_with_unselected_empty_set
	"{ ${_y0} = 1 }:tau | { ${_y0} = ${_y0} }:tau'" T)
note_verdict(H1_union_with_unselected_empty_set_reading_i1
	"({ ${_y0} = 1 }:tau | { ${_y0} = ${_y0} }:tau') & ${_reads_i1}" T)
# G1: two distinct atoms that a language-changing simplification could merge
note_verdict(G1_distinct_atoms_stay_distinct
	"{ G((${_y} = ${_x}) <-> (${_y} = ${_x}')) && G F(${_y} = ${_x}) }:tau" F)
# P1: the program outputs 1 again and again, not only stays winning
note_verdict(P1_recurrence_realizable
	"{ G F(${_y} = 1) }:tau" T)
# Six steps of a run show no recurrence: a strategy may write its first 1
# after step 5. The run is asked to play the six steps, and no seventh.
add_multiline_repl_test(program_set_note-P1_run_plays_six_steps
	"o1\\[0\\] := .*o1\\[1\\] := .*o1\\[2\\] := .*o1\\[3\\] := .*o1\\[4\\] := .*o1\\[5\\] := "
	STDIN "run 6 steps { G F(o1[t]:sbf = 1) }:tau.\\nq\\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|unrealizable|not executable|o1\\[6\\]" REQUIRES ltlsynt sbf)

# The table again in the semantic operators, the note's own spelling: -S is
# the complement of S, S1 &&& S2 the intersection, S1 ||| S2 the union
# (README "Program-level combination of specifications"). Each row has the
# verdict of its brace spelling above; G1 and P1 hold no operator.
set(_reads_i1_sem "(always (i1[t]:sbf = 0 -> o2[t]:sbf = 0))")

# sem_verdict(<name> <expression> <T|F>)
function(sem_verdict name expr verdict)
	add_repl_test(program_set_note-${name} "realizable ${expr}"
		"%1: ${verdict}\n" NO_TRACE REQUIRES ltlsynt sbf)
endfunction()

sem_verdict(T1_complement_of_copier_semantic
	"-(G(${_y} = ${_x}))" T)
sem_verdict(T2_set_and_its_complement_semantic
	"(G(${_y} = ${_x})) &&& -(G(${_y} = ${_x}))" F)
sem_verdict(T3_copier_outside_eventually_one_semantic
	"(G(${_y} = ${_x})) &&& -(F(${_y} = 1))" T)
sem_verdict(T4_copier_entails_the_implication_semantic
	"(G(${_y} = ${_x})) &&& -(G(${_x} = 1 -> ${_y} = 1))" F)
sem_verdict(T5_union_cannot_fit_both_inputs_semantic
	"((${_y0} = 1) ||| (${_y0} = 0)) &&& (${_x0} = 1 <-> ${_y0} = 1)" F)
sem_verdict(T6_complement_of_an_input_test_semantic
	"-(${_x0} = 1)" T)
sem_verdict(T7_complement_of_a_tautology_semantic
	"-(${_y0} = ${_y0})" F)
sem_verdict(T7_complement_of_a_tautology_reading_i1_semantic
	"-(${_y0} = ${_y0}) &&& ${_reads_i1_sem}" F)
sem_verdict(T8_distinct_values_of_one_type_semantic
	"-((${_x0} != 0 && ${_x0} != 1) -> ${_y0} != ${_x0}) &&& -((${_x0} != 0 && ${_x0} != 1) -> ${_y0} != ${_x0}')" T)
sem_verdict(T9_first_output_varies_with_first_input_reading_i1_semantic
	"-(${_y0} = 1) &&& -(${_y0} != 1) &&& ${_reads_i1_sem}" T)
# FLIPPED from F, as T10 above
sem_verdict(T10_zero_input_can_have_two_outputs_by_another_input_semantic
	"-((G(${_x} = 0)) -> (always ${_y0} != 1)) &&& -((G(${_x} = 0)) -> (always ${_y0} = 1))" T)
sem_verdict(T10_first_failure_alone_semantic
	"-((G(${_x} = 0)) -> (always ${_y0} != 1))" T)
sem_verdict(T10_second_failure_alone_semantic
	"-((G(${_x} = 0)) -> (always ${_y0} = 1))" T)
sem_verdict(T11_eventually_but_not_recurring_semantic
	"(F(${_y} = 1)) &&& -(G F(${_y} = 1))" T)
sem_verdict(T12_respond_to_nonzero_inputs_semantic
	"(G(${_x} != 0 -> F(${_y} = 1))) &&& -(F(${_y} = 1))" T)
sem_verdict(T13_recurring_entails_eventually_semantic
	"(G F(${_y} = 1)) &&& -(F(${_y} = 1))" F)
sem_verdict(T15_complement_of_everything_semantic
	"-((${_y0} = 1) ||| -(${_y0} = 1))" F)
sem_verdict(T15_complement_of_everything_reading_i1_semantic
	"-((${_y0} = 1) ||| -(${_y0} = 1)) &&& ${_reads_i1_sem}" F)
sem_verdict(T16_constant_one_is_no_copier_semantic
	"(G(${_x} = 1 -> ${_y} = 1)) &&& -(G(${_y} = ${_x}))" T)
sem_verdict(T17_first_input_need_not_be_one_semantic
	"(${_x0} = 1 <-> ${_y0} = 1) &&& -(${_y0} = 1)" T)
sem_verdict(H1_union_with_unselected_empty_set_semantic
	"(${_y0} = 1) ||| -(${_y0} = ${_y0})" T)
sem_verdict(H1_union_with_unselected_empty_set_reading_i1_semantic
	"((${_y0} = 1) ||| -(${_y0} = ${_y0})) &&& ${_reads_i1_sem}" T)
