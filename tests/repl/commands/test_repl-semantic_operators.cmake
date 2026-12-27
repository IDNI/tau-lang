#
# The semantic operators -, &&& and ||| over specifications: the complement,
# the intersection and the union of the sets of programs the specifications
# denote. They are the operations of type tau (one Boolean algebra, 21 Dec
# 2026): -S is { S }:tau', S1 &&& S2 is { S1 }:tau & { S2 }:tau and S1 ||| S2
# is { S1 }:tau | { S2 }:tau (test_repl-program_set_note_table.cmake writes
# the same rows in that form, and every row here must give its verdict
# there). Programs range over the fixed universe of all input and output
# streams.
#
# They are allowed only at the top level of a specification (the body of a
# constant's braces included: `{ A ||| B }:tau`), above every
# syntactic operator, and bind more loosely than all of them: - binds
# tightest of the three, then &&&, then |||, and the binary ones group to
# the right. `-a && b` is `-(a && b)` and `a &&& b && c` is `a &&& (b && c)`.
#
# sat asks whether the set is nonempty, as realizable does, unsat whether it
# is empty, and valid whether every program is in it.
#
# One input i1 and one visible output o1 over sbf, typed where they are
# first written: a type written in one leaf types the stream in every leaf.
#

include(add_repl_test)

# sem_verdict(<name> <expression> <T|F>): realizable of the expression
function(sem_verdict name expr verdict)
	if(verdict STREQUAL "T")
		set(_other "F")
	else()
		set(_other "T")
	endif()
	add_repl_test(semantic_operators-${name} "realizable ${expr}"
		"%1: ${verdict}\n" NO_TRACE
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%1: ${_other}"
		REQUIRES ltlsynt sbf)
endfunction()

# sem_refused(<name> <command>): refused as a semantic operator under a
# syntactic one
function(sem_refused name cmd)
	add_repl_test(semantic_operators-${name} "${cmd}"
		"allowed only at the top level of a specification" NO_FAIL_REGEX
		REQUIRES sbf)
endfunction()

# The design note's table (T1-T17, H1, G1, P1)
sem_verdict(T1_complement_of_copier
	"-(G(o1[t]:sbf = i1[t]:sbf))" T)
sem_verdict(T2_set_and_its_complement
	"G(o1[t]:sbf = i1[t]:sbf) &&& -(G(o1[t] = i1[t]))" F)
sem_verdict(T3_copier_outside_eventually_one
	"G(o1[t]:sbf = i1[t]:sbf) &&& -(F(o1[t] = 1))" T)
sem_verdict(T4_copier_entails_the_implication
	"G(o1[t]:sbf = i1[t]:sbf) &&& -(G(i1[t] = 1 -> o1[t] = 1))" F)
sem_verdict(T5_union_cannot_fit_both_inputs
	"(o1[0]:sbf = 1 ||| o1[0] = 0) &&& (i1[0]:sbf = 1 <-> o1[0] = 1)" F)
sem_verdict(T6_complement_of_an_input_test
	"-(i1[0]:sbf = 1)" T)
sem_verdict(T7_complement_of_a_tautology
	"-(o1[0]:sbf = o1[0])" F)
sem_verdict(T8_distinct_values_of_one_type
	"-((i1[0]:sbf != 0 && i1[0] != 1) -> o1[0]:sbf != i1[0]) &&& -((i1[0] != 0 && i1[0] != 1) -> o1[0] != i1[0]')" T)
# FLIPPED from F (the note's one-input interface): the universe of programs
# is fixed, and with i1 kept at 0 a program may still set o1[0] by another
# input it reads, breaking each implication on some input sequence.
sem_verdict(T10_zero_input_can_have_two_outputs_by_another_input
	"-((G(i1[t]:sbf = 0)) -> (always o1[0]:sbf != 1)) &&& -((G(i1[t] = 0)) -> (always o1[0] = 1))" T)
sem_verdict(T10_first_failure_alone
	"-((G(i1[t]:sbf = 0)) -> (always o1[0]:sbf != 1))" T)
sem_verdict(T11_eventually_but_not_recurring
	"F(o1[t]:sbf = 1) &&& -(G F(o1[t] = 1))" T)
sem_verdict(T12_respond_to_nonzero_inputs
	"G(i1[t]:sbf != 0 -> F(o1[t]:sbf = 1)) &&& -(F(o1[t] = 1))" T)
sem_verdict(T13_recurring_entails_eventually
	"G F(o1[t]:sbf = 1) &&& -(F(o1[t] = 1))" F)
sem_verdict(T15_complement_of_everything
	"-(o1[0]:sbf = 1 ||| -(o1[0] = 1))" F)
sem_verdict(T16_constant_one_is_no_copier
	"G(i1[t]:sbf = 1 -> o1[t]:sbf = 1) &&& -(G(o1[t] = i1[t]))" T)
sem_verdict(T17_first_input_need_not_be_one
	"(i1[0]:sbf = 1 <-> o1[0]:sbf = 1) &&& -(o1[0] = 1)" T)
sem_verdict(H1_union_with_unselected_empty_set
	"o1[0]:sbf = 1 ||| -(o1[0] = o1[0])" T)
sem_verdict(G1_double_complement_keeps_distinct_atoms
	"-(-(G((o1[t]:sbf = i1[t]:sbf) <-> (o1[t] = i1[t]')) && G F(o1[t] = i1[t])))" F)
sem_verdict(P1_recurrence_realizable
	"-(-(G F(o1[t]:sbf = 1)))" T)

# The note's time-boundary and abstraction rows, spelled with the semantic
# operators: each answers as its spelling with braces does (B3, B4, S1, R1
# and R1' in test_integration-program_set.cpp). Each operand keeps its own
# warm-up, as a literal of a set does.
# At step 0 the last value is one of the past, as it is in braces: after a 0,
# constant one does not keep it.
sem_verdict(B3_constant_one_does_not_keep_a_past_zero
	"G(o1[t]:sbf = 1) &&& -(G(o1[t]:sbf = o1[t-1]:sbf))" T)
sem_verdict(B3_constant_one_keeps_the_last_value_from_step_1
	"G(o1[t]:sbf = 1) &&& -(G([t > 0] -> o1[t]:sbf = o1[t-1]:sbf))" F)
sem_verdict(B4_a_change_after_step_0_leaves_the_last_value
	"G(o1[t]:sbf = 1 || [t > 0]) &&& -(G(o1[t]:sbf = o1[t-1]:sbf))" T)
sem_verdict(S1_double_complement_of_an_empty_set
	"-(-(G(o1[t-1]:sbf = i1[t]:sbf)))" F)
sem_verdict(R1_three_operands_meet_nowhere
	"G(o1[t]:sbf = o1[t-1]:sbf) &&& G(i1[t]:sbf = 1 -> o1[t]:sbf = 1) &&& G(i1[t]:sbf = 0 -> o1[t]:sbf = 0)" F)
sem_verdict(R1p_two_operands_meet_at_constant_one
	"G(o1[t]:sbf = o1[t-1]:sbf) &&& G(i1[t]:sbf = 1 -> o1[t]:sbf = 1)" T)
# The complement of an operand of two always statements starts with their
# common part (K16 in test_integration-program_set.cpp).
sem_verdict(complement_of_two_always_statements_starts_with_their_part
	"-(o1[t]:sbf = 0 && o2[t]:sbf = o2[t-1]:sbf) &&& (o1[t]:sbf = 0 && o2[t]:sbf = o2[t-1]:sbf && o3[t]:sbf = 1)" F)

# Precedence: every syntactic operator binds more strongly
# -(a && b): the copier that is constantly 0 needs a zero input, so the
# conjunction is empty and its complement holds every program
sem_verdict(minus_takes_the_whole_conjunction
	"-(G(o1[t]:sbf = i1[t]:sbf)) && G(o1[t] = 0)" T)
# a &&& (b && c): the copier that is constantly 0 is no program
sem_verdict(and_and_and_takes_the_whole_conjunction
	"-(G(o1[t]:sbf = i1[t]:sbf)) &&& G(o1[t] = i1[t]) && G(o1[t] = 0)" F)
# - binds tighter than &&&: (-a) &&& b, not -(a &&& b)
sem_verdict(minus_binds_tighter_than_and_and_and
	"-(G(o1[t]:sbf = 0)) &&& G(o1[t] = 0)" F)
# &&& binds tighter than |||: a ||| (b &&& c)
sem_verdict(and_and_and_binds_tighter_than_or_or_or
	"G(o1[t]:sbf = 0) ||| G(o1[t] = 1) &&& -(G(o1[t] = 1))" T)
sem_verdict(and_and_and_binds_tighter_than_or_or_or_empty
	"G(o1[t]:sbf = 0) &&& -(G(o1[t] = 0)) ||| G(o1[t] = 1) &&& -(G(o1[t] = 1))" F)

# sat is realizable over sets; unsat its negation; valid: every program
add_repl_test(semantic_operators-sat_is_nonempty
	"sat -(G(o1[t]:sbf = i1[t]:sbf))" ": T" NO_TRACE REQUIRES ltlsynt sbf)
add_repl_test(semantic_operators-sat_of_an_empty_set
	"sat G(o1[t]:sbf = i1[t]:sbf) &&& -(G(o1[t] = i1[t]))" ": F" NO_TRACE
	REQUIRES ltlsynt sbf)
add_repl_test(semantic_operators-unsat_of_an_empty_set
	"unsat G(o1[t]:sbf = i1[t]:sbf) &&& -(G(o1[t] = i1[t]))" ": T" NO_TRACE
	REQUIRES ltlsynt sbf)
add_repl_test(semantic_operators-valid_set_or_its_complement
	"valid G(o1[t]:sbf = i1[t]:sbf) ||| -(G(o1[t] = i1[t]))" ": T" NO_TRACE
	REQUIRES ltlsynt sbf)
add_repl_test(semantic_operators-valid_complement_of_a_nonempty_set
	"valid -(G(o1[t]:sbf = i1[t]:sbf))" ": F" NO_TRACE REQUIRES ltlsynt sbf)
# Equality of sets is up to the hidden streams of the compilation: --A and A
# hold the same programs, decided as the emptiness of their difference
add_repl_test(semantic_operators-double_complement_equals
	"valid (-(-(G(o1[t]:sbf = i1[t]:sbf))) &&& G(o1[t] = i1[t])) ||| (-(-(-(G(o1[t] = i1[t])))) &&& -(G(o1[t] = i1[t])))"
	": T" NO_TRACE REQUIRES ltlsynt sbf)
# De Morgan: -(a &&& b) and -a ||| -b hold the same programs
add_repl_test(semantic_operators-de_morgan
	"valid (-(G(o1[t]:sbf = i1[t]:sbf) &&& F(o1[t] = 1)) &&& (-(G(o1[t] = i1[t])) ||| -(F(o1[t] = 1)))) ||| (-(-(G(o1[t] = i1[t]) &&& F(o1[t] = 1))) &&& -(-(G(o1[t] = i1[t])) ||| -(F(o1[t] = 1))))"
	": T" NO_TRACE REQUIRES ltlsynt sbf)

# A stream has one type in the whole expression, the type it has when the
# expression is read as one formula (the conjunction of its leaves): a type
# inferred in one leaf, or declared in the session, types the stream in
# every leaf, though each leaf is a constant typed by itself. o3 is bv[8]
# in both leaves, so no program keeps it at 5 and at 0.
add_repl_test(semantic_operators-inferred_type_in_every_leaf
	"sat always o3[t] = {5}:bv[8] &&& always o3[t] = 0" ": F"
	FAIL_REGEX ": T|Incompatible type information|Error" NO_TRACE
	REQUIRES ltlsynt bv)
add_repl_test(semantic_operators-inferred_type_in_every_leaf_realizable
	"realizable always o3[t] = {5}:bv[8] &&& always o3[t] = 0" "%1: F\n"
	FAIL_REGEX ": T|Incompatible type information|Error" NO_TRACE
	REQUIRES ltlsynt bv)
# and a run plays one stream o3, of that type
add_repl_test(semantic_operators-inferred_type_runs_one_stream
	"run 1 step always o3[t] = {5}:bv[8] &&& always o3[t] != 0"
	"o3\\[0\\] := 5"
	FAIL_REGEX "o3\\[0\\] := [^5]|o3\\[0\\] := 5.*o3\\[0\\] := |Incompatible type information|Error"
	NO_TRACE REQUIRES ltlsynt bv)
add_multiline_repl_test(semantic_operators-declared_type_in_every_leaf
	"%[0-9]+: T"
	"o2 : bv[8] := out console"
	"realizable always o2[t] = {5}:bv[8] &&& always o2[t] != 0"
	FAIL_REGEX ": F|Incompatible type information|Error" NO_TRACE
	REQUIRES ltlsynt bv)
# Two types for one stream are the type error of the one formula
add_repl_test(semantic_operators-two_types_of_one_stream
	"realizable always o3[t] = {5}:bv[8] &&& always o3[t] = {1}:sbf"
	"Incompatible type information in o3"
	FAIL_REGEX "%[0-9]+: [TF]" REQUIRES bv sbf)

# A leaf calls the definitions of its specification, which it reads as its
# own, and those of the session
sem_verdict(leaf_calls_a_definition_of_its_specification
	"f(x:sbf) := x = 1. always f(o1[t]:sbf) &&& always o1[t] = 0" F)
sem_verdict(leaf_calls_a_definition_of_its_specification_nonempty
	"f(x:sbf) := x = 1. always f(o1[t]:sbf) &&& -(always o1[t] = 0)" T)
add_multiline_repl_test(semantic_operators-leaf_calls_a_session_definition
	"%[0-9]+: F"
	"g(x:sbf) := x = 1"
	"realizable always g(o1[t]:sbf) &&& always o1[t] = 0"
	FAIL_REGEX ": T|must be closed|Error" NO_TRACE REQUIRES ltlsynt sbf)

# Nesting is refused: a semantic operator under a syntactic one
sem_refused(under_and "realizable (-(G(o1[t]:sbf = i1[t]:sbf))) && G(o1[t] = 0)")
sem_refused(under_or "realizable (-(G(o1[t]:sbf = 0))) || G(o1[t] = 1)")
sem_refused(under_negation "realizable !(-(G(o1[t]:sbf = 0)))")
sem_refused(under_always "realizable G(-(o1[t]:sbf = i1[t]:sbf))")
sem_refused(under_quantifier "realizable all x:sbf (-(G(o1[t]:sbf = x)))")
sem_refused(in_a_definition "f(x:sbf) := -(G(o1[t]:sbf = x)). realizable f(0)")
# At the top of a constant's body a semantic operator is allowed now (it
# was refused): `{ -S }:tau` is `{ S }:tau'`, here not 0. Under a syntactic
# operator inside the braces it is still refused.
add_repl_test(semantic_operators-at_the_top_of_a_constant
	"realizable { -(G(o1[t]:sbf = 0)) }:tau != 0"
	"%1: T\n" NO_TRACE FAIL_REGEX "allowed only at the top level|%1: F|Error"
	REQUIRES ltlsynt sbf)
sem_refused(under_and_inside_a_constant
	"realizable { (-(G(o1[t]:sbf = 0))) && G(o1[t] = 1) }:tau != 0")
sem_refused(in_a_normal_form "dnf -(G(o1[t]:sbf = 0))")

# A call's fallback is a formula: written without parentheses, the semantic
# operator after it is at the top (p forces o1[0] = 0, so the intersection
# with o1[0] = 1 is empty); written inside the fallback, it is under the
# call, and refused.
set(_sem_fp "p[0](x:sbf) := x = 0. p[n](x:sbf) := p[n-1](x).")
add_repl_test(semantic_operators-fallback_then_intersection
	"${_sem_fp} realizable p(o1[0]:sbf) fallback F &&& (o1[0]:sbf = 1)"
	"%1: F\n" NO_TRACE REQUIRES ltlsynt sbf)
add_repl_test(semantic_operators-fallback_then_union
	"${_sem_fp} realizable p(o1[0]:sbf) fallback F ||| (o1[0]:sbf = 1)"
	"%1: T\n" NO_TRACE REQUIRES ltlsynt sbf)
sem_refused(inside_a_fallback
	"${_sem_fp} realizable p(o1[0]:sbf) fallback (F &&& (o1[0]:sbf = 1))")

# A stream declared in the session and written without a type in an operand
# has its declared type, as in a plain formula
set(_sem_decl "i1 : sbf := in console. o1 : sbf := out console.")
add_repl_test(semantic_operators-declared_stream_in_a_complement
	"${_sem_decl} realizable -(o1[0] = 1)"
	"%1: T\n" FAIL_REGEX "Incompatible type|Type inference failed|%1: F"
	NO_TRACE REQUIRES ltlsynt sbf)
add_repl_test(semantic_operators-declared_streams_in_an_intersection
	"${_sem_decl} realizable (o1[0]:sbf = 0) &&& (i1[0] = 1)"
	"%1: F\n" FAIL_REGEX "Incompatible type|Type inference failed|%1: T"
	NO_TRACE REQUIRES ltlsynt sbf)
# one namespace of streams: the untyped o1 of a constant is the declared one,
# of type sbf
add_repl_test(semantic_operators-declared_stream_in_braces
	"${_sem_decl} realizable { o1[0] = 1 }:tau != 0"
	"%1: T\n" FAIL_REGEX "Incompatible type|Type inference failed|%1: F"
	REQUIRES sbf)
add_repl_test(semantic_operators-declared_stream_in_braces_of_another_type_refused
	"${_sem_decl} realizable { o1[0]:qint = 1 }:tau != 0"
	"Incompatible type information in o1" NO_FAIL_REGEX REQUIRES sbf qint)

# An operand that does not read says why once, and does not name the
# internal type of the sets of programs
add_repl_test(semantic_operators-open_operand_names_the_variable
	"realizable x:sbf = 1 &&& x = 1"
	"x is a free variable" FAIL_REGEX "progs" NO_TRACE REQUIRES sbf)
add_repl_test(semantic_operators-open_set_literal_names_the_variable
	"realizable { x:sbf = 1 }:tau != 0"
	"x is a free variable" FAIL_REGEX "progs" NO_TRACE REQUIRES sbf)
