# Type tau is ONE Boolean algebra, under the semantic operations. A value `{ S }:tau` is the set of programs that realize S,
# over a fixed universe of all input and output streams (infinitely many of
# each). Its zero is "unrealizable", and between tau values `|` is the union
# (`|||`), `&` the intersection (`&&&`) and `'` the complement (`-`, NOT
# `{ !S }`). `x = 1` holds when every program realizes x (S is valid), and
# `x = y` when the same programs realize both. The formula connectives `&&`,
# `||`, `!` and the temporal operators stay inside specifications and inside
# braces: `{ A }:tau | { B }:tau` is `{ A ||| B }:tau`, not `{ A || B }:tau`.
# `{{ ... }}` and `{ { S }:tau }` are a syntax error whose message names
# `{ A }:tau`. `realizable` of a tau term asks `!= 0`. In a run an update
# whose value is a union or a complement is compiled with a hidden selector
# stream (never printed), and values are kept as written: never replaced by
# T or F because a test said they are equal.
#
# Every case below fails on the batch 25 build (the old reading: tau values
# combined with the formula operations, `= 1` and `= y` decided by
# realizability of the formula complement or xor, program sets in `{{ }}`).
# Expectations were derived from the semantics above when the change was
# written (21 Dec 2026) and had not been run yet. FAIL_REGEX catches the old
# answer where there is one.
#
# A and B are the audit's pair: no program keeps an input at 0, and no
# program makes it nonzero at some step whatever the environment does, so
# each is 0, while every trace satisfies their formula disjunction.

include(add_repl_test)

set(_toa_A "{ always i1[t]:bv[1] = 0 }:tau")
set(_toa_B "{ sometimes i1[t]:bv[1] != 0 }:tau")
# the copier of i1 to o1 and the program that keeps o1 at 0
set(_toa_copy "{ always o1[t]:bv[1] = i1[t]:bv[1] }:tau")
set(_toa_zero "{ always o1[t]:bv[1] = 0 }:tau")
set(_toa_fail "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|ssert|Segmentation|Aborted|time limit")
# the message of braces around a term of type tau (tau_brace_body.h)
set(_toa_braces_words "was removed: a value .[{] A [}]:tau. is already the set of programs")

# tau_one_case(<name> <command> T|F): the command answers %1: <verdict>,
# never the other verdict
function(tau_one_case name cmd verdict)
	if(verdict STREQUAL "T")
		set(_other "F")
	else()
		set(_other "T")
	endif()
	add_repl_test(tau_one_algebra-${name} "${cmd}" "%1: ${verdict}[\r\n]"
		FAIL_REGEX "${_toa_fail}|%1: ${_other}|no specification"
		NO_TRACE REQUIRES ltlsynt bv)
endfunction()

# --- 1. the audit's contradictions are gone --------------------------------
# b25: A = 0 and B = 0 were T, and (A | B) = 0 was F (the formula join).
tau_one_case(A_is_zero "normalize ${_toa_A} = 0" T)
tau_one_case(B_is_zero "normalize ${_toa_B} = 0" T)
tau_one_case(join_of_two_zeros_is_zero "normalize (${_toa_A} | ${_toa_B}) = 0" T)
# b25: B was both 0 and 1 (its formula complement is unrealizable too)
tau_one_case(B_is_not_both_zero_and_one "normalize ${_toa_B} = 0 && ${_toa_B} = 1" F)
# b25: A and B were both 0 and yet different (their xor is realizable)
tau_one_case(two_zeros_are_equal "normalize ${_toa_A} = 0 && ${_toa_B} = 0 && ${_toa_A} != ${_toa_B}" F)
tau_one_case(two_zeros_are_one_element "normalize ${_toa_A} = ${_toa_B}" T)
# no element is its own complement (the plan's list has T here, a slip: x = B
# = 0 makes x' = 1)
tau_one_case(no_element_equals_its_complement "normalize ex x:tau (x = ${_toa_B} && x' = ${_toa_B})" F)
tau_one_case(join_of_zeros_law "normalize all x:tau all y:tau ((x = 0 && y = 0) -> (x | y) = 0)" T)
# the formula disjunction in one constant holds on every trace: 1
tau_one_case(formula_disjunction_is_one
	"normalize { (always i1[t]:bv[1] = 0) || (sometimes i1[t]:bv[1] != 0) }:tau = 1" T)

# --- 2. union is not disjunction -------------------------------------------
# A program in the union fixes its side for every input; the copier is in
# neither side (b25: T, the formula join of the two is valid).
tau_one_case(union_of_copier_and_anticopier_is_not_one
	"normalize ({ always o1[t]:bv[1] = i1[t]:bv[1] }:tau | { always o1[t]:bv[1] != i1[t]:bv[1] }:tau) = 1" F)
tau_one_case(disjunction_of_copier_and_anticopier_is_one
	"normalize { always (o1[t]:bv[1] = i1[t]:bv[1] || o1[t]:bv[1] != i1[t]:bv[1]) }:tau = 1" T)
tau_one_case(union_with_the_copier_meets_nothing
	"normalize (({ o1[0]:bv[1] = 1 }:tau | { o1[0]:bv[1] = 0 }:tau) & { o1[0]:bv[1] = i1[0]:bv[1] }:tau) = 0" T)
# `{ A }:tau | { B }:tau` is `{ A ||| B }:tau`, and `realizable A ||| B`
# agrees with `!= 0` of the union
tau_one_case(union_is_the_semantic_or_in_braces
	"normalize ({ always o1[t]:bv[1] = 0 }:tau | { always o1[t]:bv[1] = 1 }:tau) = { (always o1[t]:bv[1] = 0) ||| (always o1[t]:bv[1] = 1) }:tau" T)
tau_one_case(semantic_or_of_A_and_B_is_unrealizable
	"realizable (always i1[t]:bv[1] = 0) ||| (sometimes i1[t]:bv[1] != 0)" F)
tau_one_case(union_of_A_and_B_is_not_nonzero
	"normalize (${_toa_A} | ${_toa_B}) != 0" F)
# the formula disjunction as a specification is realizable (every trace)
tau_one_case(formula_or_of_A_and_B_is_realizable
	"realizable (always i1[t]:bv[1] = 0) || (sometimes i1[t]:bv[1] != 0)" T)

# --- 3. complement is not negation -----------------------------------------
# C' holds the program that keeps o1 at 0, which never mismatches on the
# input that stays 0, so it is not in `{ sometimes o1 != i1 }`. b25 read
# `'` as the negation and said T.
tau_one_case(complement_is_not_the_negation
	"normalize ${_toa_copy}' = { sometimes o1[t]:bv[1] != i1[t]:bv[1] }:tau" F)
tau_one_case(value_meets_its_complement_nowhere "normalize (${_toa_copy} & ${_toa_copy}') = 0" T)
tau_one_case(value_and_its_complement_cover_everything "normalize (${_toa_copy} | ${_toa_copy}') = 1" T)
# the complement of a zero is 1 (b25: A' = 0 was T)
tau_one_case(complement_of_A_is_one "normalize ${_toa_A}' = 1" T)
# `{ -S }:tau` is `{ S }:tau'`
tau_one_case(semantic_minus_in_braces_is_the_complement
	"normalize { -(always o1[t]:bv[1] = i1[t]:bv[1]) }:tau = ${_toa_copy}'" T)

# --- 4. = 1 is validity -----------------------------------------------------
# the program that keeps o1 at 0 breaks it when the input is 1 (README of
# b25 said T)
tau_one_case(one_is_validity
	"normalize { always (i1[t]:bv[1] = 0 || o1[t]:bv[1] = 1) }:tau = 1" F)
tau_one_case(valid_agrees
	"valid always (i1[t]:bv[1] = 0 || o1[t]:bv[1] = 1)" F)
tau_one_case(valid_value_is_one
	"normalize { always (o1[t]:bv[1] = 0 || o1[t]:bv[1] = 1) }:tau = 1" T)

# --- 5. = y is "the same programs" ------------------------------------------
# the copier realizes the first only (README of b25 said T)
tau_one_case(copier_differs_from_constant_zero
	"normalize ${_toa_copy} = ${_toa_zero}" F)
# Same programs, different traces: a program that realizes the disjunction
# keeps o1 at 0, since the environment can make i1 nonzero after any step.
tau_one_case(same_programs_different_traces
	"normalize ${_toa_zero} = { always o1[t]:bv[1] = 0 || always i1[t]:bv[1] = 0 }:tau" T)
tau_one_case(copier_outside_constant_zero
	"normalize (${_toa_copy} & ${_toa_zero}') != 0" T)

# --- 6. the fixed universe of programs ---------------------------------------
# A program may set o1[0] from an input no operand names, so it breaks each
# of the two specifications on some input: both complements meet (b25: F
# with no input declared).
tau_one_case(fixed_universe_semantic
	"realizable -(o1[0]:bv[1] = 1) &&& -(o1[0]:bv[1] != 1)" T)
tau_one_case(fixed_universe_values
	"normalize ({ o1[0]:bv[1] = 1 }:tau' & { o1[0]:bv[1] != 1 }:tau') != 0" T)
tau_one_case(fixed_universe_union_is_not_one
	"normalize ({ o1[0]:bv[1] = 1 }:tau | { o1[0]:bv[1] != 1 }:tau) = 1" F)
# an intersection does not grow an empty set: the same with one more
# operand that reads an input stays T, and with an empty operand is F
tau_one_case(fixed_universe_with_a_named_input
	"realizable -(o1[0]:bv[1] = 1) &&& -(o1[0]:bv[1] != 1) &&& (o2[0]:bv[1] = i9[0]:bv[1])" T)
tau_one_case(fixed_universe_with_an_empty_operand
	"realizable -(o1[0]:bv[1] = 1) &&& -(o1[0]:bv[1] != 1) &&& (o1[0]:bv[1] = 1 && o1[0]:bv[1] = 0)" F)

# --- 7. {{ }} is a syntax error ----------------------------------------------
function(tau_one_braces name cmd)
	add_repl_test(tau_one_algebra-${name} "${cmd}" "${_toa_braces_words}"
		FAIL_REGEX "%[0-9]+: [TF]|ssert|Segmentation|Aborted" NO_TRACE REQUIRES bv)
endfunction()
tau_one_braces(double_braces_are_a_syntax_error
	"normalize {{ always o1[t]:bv[1] = 0 }} != 0")
tau_one_braces(braces_around_a_typed_constant_are_a_syntax_error
	"normalize { { always o1[t]:bv[1] = 0 }:tau } != 0")
tau_one_braces(braces_around_a_union_are_a_syntax_error
	"normalize { { always o1[t]:bv[1] = 0 }:tau | { always o1[t]:bv[1] = 1 }:tau } != 0")
tau_one_braces(braces_given_to_realizable_are_a_syntax_error
	"realizable {{ always o1[t]:bv[1] = 0 }}")
# UNVERIFIED (hand derivation, not run; 21 Dec 2026). The same braces with
# the term ended by a period, or after a definition, are read as a
# specification whose main is the term: still braces around a term of type
# tau, the same syntax error. Before, such a body passed the check of the
# text (a period or a definition ends it) and its term was the value.
tau_one_braces(braces_around_a_constant_with_a_period_are_a_syntax_error
	"normalize { { always o1[t]:bv[1] = 0 }:tau. }:tau != 0")
tau_one_braces(braces_around_a_union_with_a_period_are_a_syntax_error
	"normalize { { always o1[t]:bv[1] = 0 }:tau | { always o1[t]:bv[1] = 1 }:tau. }:tau != 0")
tau_one_braces(braces_around_a_term_after_a_definition_are_a_syntax_error
	"normalize { g(x:bv[1]) := x = 0. { always o1[t]:bv[1] = 0 }:tau. }:tau != 0")
# A body with a definition and a formula, or with a semantic operator at
# its top, is a value as before: o1 = 0 at every step realizes both.
tau_one_case(braces_around_a_definition_and_a_formula_are_a_value
	"normalize { g(x:bv[1]) := x = 0. always g(o1[t]:bv[1]) }:tau != 0" T)
tau_one_case(braces_around_a_semantic_union_are_a_value
	"normalize { always o1[t]:bv[1] = 0 ||| always o1[t]:bv[1] = 1 }:tau != 0" T)
# the former type name of those sets is unknown, with the same hint
add_repl_test(tau_one_algebra-progs_is_an_unknown_type
	"normalize ex x:progs x = 0" "progs is not one of.*${_toa_braces_words}"
	FAIL_REGEX "%[0-9]+: [TF]|ssert|Segmentation|Aborted" NO_TRACE)
# A comparison inside a constant still begins with a brace and is no term:
# it stays a formula (the nested example of the README).
add_repl_test(tau_one_algebra-comparison_inside_braces_is_a_formula
	"normalize { { ex x ex y ex z (x & y | z) = 0 }:tau = 0 }:tau"
	"%1: (0|F|\\{ F \\}:tau)[\r\n]"
	FAIL_REGEX "${_toa_fail}|${_toa_braces_words}" NO_TRACE)

# --- 8. a recurrence over tau reaches the same fixpoint ----------------------
# g[n] = A | B | ... | B, the union of zeros: 0 at every index, so the
# fixpoint g and g[3] agree (b25: g(x) = 0 T and g[3](x) = 0 F, because the
# formula join of A and B is not 0).
set(_toa_rec "g[0](y:tau):tau := ${_toa_A}. g[n](y:tau):tau := g[n-1](y) | ${_toa_B}.")
add_repl_test(tau_one_algebra-recurrence_fixpoint_agrees_with_an_index
	"${_toa_rec} normalize g(x:tau) = 0. normalize g[3](x:tau) = 0"
	"%[0-9]+: T[\r\n].*%[0-9]+: T[\r\n]"
	FAIL_REGEX "${_toa_fail}|%[0-9]+: F" NO_TRACE REQUIRES ltlsynt bv)
add_repl_test(tau_one_algebra-recurrence_fixpoint_equals_an_index
	"${_toa_rec} normalize g(x:tau) = g[3](x:tau)"
	"%1: T[\r\n]" FAIL_REGEX "${_toa_fail}|%1: F" NO_TRACE REQUIRES ltlsynt bv)

# --- 9. data-game runs keep each stream's own value --------------------------
# o3 copies i1 and o1 copies i2. At step 0 the two inputs are different
# sets; at step 1 they are the same set (both 0) written differently. o3
# prints i1's value as written at both steps, never i2's (b25: o3 printed
# i2's value at both steps, REPORT-1221 3.3). Inputs are asked i1 first.
add_multiline_repl_test(tau_one_algebra-data_game_output_keeps_its_partner
	"o3\\[0\\] := [^\n]*o5\\[t\\][^\n]*[\r\n].*o3\\[1\\] := [^\n]*i8\\[t\\]:sbf = 0"
	STDIN "run G(o1[t]:tau = i2[t]:tau) && G(o3[t]:tau = i1[t]:tau) && F(o2[t]:sbf = 1)\\n{ always o5[t]:sbf = 0 }:tau\\n{ always o6[t]:sbf = 1 }:tau\\n{ always i8[t]:sbf = 0 }:tau\\n{ sometimes i8[t]:sbf != 0 }:tau\\nq\\nq\\nq\\n"
	FAIL_REGEX "o3\\[0\\] := [^\n]*o6|o3\\[1\\] := [^\n]*!= 0|o3\\[[01]\\] := (T|F)[\r\n]|no edge for the inputs|not executable|${_toa_fail}"
	REQUIRES ltlsynt sbf)
# An input that is 0 (no program makes the environment raise i9) takes its
# step: b25 stopped with "the data game strategy has no edge for the
# inputs" (REPORT-1221 3.4).
add_multiline_repl_test(tau_one_algebra-data_game_takes_a_zero_input
	"o3\\[0\\] := [^\n]*i9\\[t\\]"
	STDIN "run G(o3[t]:tau = i1[t]:tau) && F(o2[t]:sbf = 1)\\nF(i9[t]:sbf = 1)\\nq\\nq\\nq\\n"
	FAIL_REGEX "no edge for the inputs|not executable|o3\\[0\\] := (T|F)[\r\n]|${_toa_fail}"
	REQUIRES ltlsynt sbf)
# The self-check of the verdict (on in tests) feeds values strictly between
# 0 and 1 to the tau inputs, and confirms the verdict of the same game.
add_repl_test(tau_one_algebra-self_check_of_the_copying_game
	"realizable G(o1[t]:tau = i2[t]:tau) && G(o3[t]:tau = i1[t]:tau) && F(o2[t]:sbf = 1)"
	"%1: T[\r\n]" FLAGS --ltl-self-check-steps 4
	FAIL_REGEX "contradicts itself|%1: F|${_toa_fail}" NO_TRACE REQUIRES ltlsynt sbf)

# --- 10. a run with set values ------------------------------------------------
# o1 is the union of the two inputs, printed as written (a union term of
# the two values), never folded into one formula or into T
add_multiline_repl_test(tau_one_algebra-run_output_is_the_union_as_written
	"o1\\[0\\] := [^\n]*(o5[^\n]*[|][^\n]*o6|o6[^\n]*[|][^\n]*o5)"
	STDIN "run 1 steps G(o1[t]:tau = (i1[t]:tau | i2[t]:tau))\\n{ always o5[t]:sbf = 0 }:tau\\n{ always o6[t]:sbf = 0 }:tau\\nq\\nq\\n"
	FAIL_REGEX "o1\\[0\\] := [^\n]*[|][|]|o1\\[0\\] := (T|F)[\r\n]|No variable or stream holds a set|${_toa_fail}"
	REQUIRES sbf)
add_multiline_repl_test(tau_one_algebra-run_output_is_the_complement_as_written
	"o1\\[0\\] := [^\n]*o5\\[t\\][^\n]*'"
	STDIN "run 1 steps G(o1[t]:tau = i1[t]:tau')\\n{ always o5[t]:sbf = 0 }:tau\\nq\\nq\\n"
	FAIL_REGEX "o1\\[0\\] := [^\n]*o5\\[t\\]:sbf != 0|o1\\[0\\] := (T|F)[\r\n]|${_toa_fail}"
	REQUIRES sbf)

# --- 11. an update whose value is a union ------------------------------------
# The update is the union of two specifications: no single formula. It is
# compiled with a hidden selector stream, chosen once and never printed, and
# revised with that: the old `always o1 = 1` fits the side that keeps o2 at
# 0, so it is kept, and from step 1 o1 is 1 and o2 is 0. Never refused.
add_multiline_repl_test(tau_one_algebra-union_update_with_a_hidden_selector
	"Updated specification.*o1\\[1\\] := 1[\r\n].*o2\\[1\\] := 0[\r\n]|Updated specification.*o2\\[1\\] := 0[\r\n].*o1\\[1\\] := 1[\r\n]"
	STDIN "run 2 steps G(u[t] = i1[t] && o1[t]:bv[1] = 1).\\n{ always o1[t]:bv[1] = 0 }:tau | { always o2[t]:bv[1] = 0 }:tau\\nF\\nq\\nq\\n"
	FAIL_REGEX "w_ps[^\n]*:=|union of specifications|an update is one specification|no update was performed|o1\\[1\\] := 0|${_toa_fail}"
	REQUIRES ltlsynt bv)
# a complement as the update value takes effect too, also with a hidden
# stream: the programs that do not keep o2 at 0 on some input; o1 stays 1
add_multiline_repl_test(tau_one_algebra-complement_update_is_not_refused
	"Updated specification.*o1\\[1\\] := 1[\r\n]"
	STDIN "run 2 steps G(u[t] = i1[t] && o1[t]:bv[1] = 1).\\n{ always o2[t]:bv[1] = 0 }:tau'\\nF\\nq\\nq\\n"
	FAIL_REGEX "w_ps[^\n]*:=|an update is one specification|no update was performed|${_toa_fail}"
	REQUIRES ltlsynt bv)
# UNVERIFIED (hand derivation, not run; 21 Dec 2026). The complement of a
# value the run carries (one with a past operator, read by its
# normalization alone) is the complement of its set of programs too, not
# the negation of its specification. i3 = {A}:tau with A = always
# (H(i1 = 0) -> o2 = 1), and u = i3'. The negation of A, sometimes
# (H(i1 = 0) && o2 = 0), is unrealizable: the environment plays i1 = 1 and
# H(i1 = 0) never holds again. A' is realizable: a program that keeps o2 at
# 0 breaks A on the input path that keeps i1 at 0. So the update is
# applied, and o1 = 1 is kept (the update shares no output with it). At
# step 1 i1 and i3 are read, 0 each, in either order; u[1] is read only
# at step 2, after the run. Before, `'` built the negation as a literal
# (no term), the run revised by it, and the update was dropped.
add_multiline_repl_test(tau_one_algebra-carried_complement_update_is_the_complement
	"Updated specification.*o1\\[1\\] := 1[\r\n]"
	STDIN "run 2 steps G(u[t] = i3[t]') && G(o1[t]:bv[1] = 1).\\n{ always (H(i1[t]:bv[1] = 0) -> o2[t]:bv[1] = 1) }:tau\\n0\\n0\\nq\\nq\\nq\\n"
	FAIL_REGEX "w_ps[^\n]*:=|no update was performed|o1\\[1\\] := 0|${_toa_fail}"
	REQUIRES ltlsynt bv)

# --- 12. a run value is kept as written ---------------------------------------
# The update `G(i2 = 1 -> o2 = 0)` is not valid (so not 1), and it is never
# stored as T: b25 tested it `= 1` through its formula complement (the
# environment cannot force i2 = 1, so that complement is unrealizable) and
# replaced it by T, losing the update. From step 1, i2 = 1 makes o2 0.
add_multiline_repl_test(tau_one_algebra-run_value_kept_as_written
	"u\\[0\\] *:= [^\n]*i2\\[t\\].*Updated specification.*o2\\[1\\] := 0[\r\n]"
	STDIN "run 2 steps G(u[t] = i1[t] && o1[t]:sbf = 0).\\nG(i2[t]:sbf = 1 -> o2[t]:sbf = 0).\\nF.\\n1\\nq\\nq\\n"
	FAIL_REGEX "u\\[0\\] *:= (T|1)[\r\n]|no update was performed|${_toa_fail}"
	REQUIRES ltlsynt sbf)
tau_one_case(update_value_is_not_one
	"normalize { G(i2[t]:bv[1] = 1 -> o2[t]:bv[1] = 0) }:tau = 1" F)

# --- 13. atomless over sets, and the README's semantic-operator examples ------
# below the copier there is a smaller nonzero value (the splitter takes a
# part with a fresh output, never a formula-level part that is the same set)
tau_one_case(part_strictly_below_the_copier
	"normalize ex x:tau (x != 0 && x < ${_toa_copy} && x != ${_toa_copy})" T)
add_repl_test(tau_one_algebra-solve_a_part_of_the_copier
	"solve x:tau != 0 && (x & ${_toa_copy}') = 0 && x != ${_toa_copy}"
	"x := " FAIL_REGEX "no solution|${_toa_fail}" NO_TRACE REQUIRES ltlsynt bv)
# README: no single side of the union fits both inputs; the copier never
# outputs 1 on the input that stays 0
tau_one_case(readme_union_cannot_fit_both_inputs
	"realizable (o1[0]:bv[1] = 1 ||| o1[0]:bv[1] = 0) &&& (i1[0]:bv[1] = 1 <-> o1[0]:bv[1] = 1)" F)
tau_one_case(readme_copier_outside_eventually_one
	"realizable G(o1[t]:bv[1] = i1[t]:bv[1]) &&& -(F(o1[t]:bv[1] = 1))" T)
# `realizable` of a tau term is `!= 0` (no refusal)
tau_one_case(realizable_of_a_term_is_nonzero
	"realizable ${_toa_copy} & ${_toa_zero}'" T)
tau_one_case(realizable_of_a_zero_term
	"realizable ${_toa_A} | ${_toa_B}" F)

# --- 14. one typing per line of the streams of constants ---------------------
# UNVERIFIED (derived by hand 21 Dec 2026, not run). The streams of the
# constants of a line are one namespace, one type per stream, at any depth,
# whatever the order in which the constants are read (tau_constant_line_types).
# o1 is bv[1] on the line, by the annotation of one constant, so both
# constants are the programs that keep the bv[1] o1 at 0: T both ways. Before,
# a constant read earlier recorded its types in the session and a later one
# took them, so the order mattered: annotated last, the first constant's o1
# was tau, and the answer was F.
tau_one_case(line_types_a_stream_once_annotated_first
	"normalize { always o1[t]:bv[1] = 0 }:tau = { always o1[t] = 0 }:tau" T)
tau_one_case(line_types_a_stream_once_annotated_last
	"normalize { always o1[t] = 0 }:tau = { always o1[t]:bv[1] = 0 }:tau" T)
# Nested constants: the inner constant of each side is read inside its outer
# constant's reading, and its o1 is the line's and the session's sbf o1 (the
# declaration; the other side's annotation): T. Before, an inner reading took
# the outer reading's empty scope for the session, its o1 was tau, and the
# answer was F.
add_multiline_repl_test(tau_one_algebra-nested_constants_share_the_stream_types
	"%[0-9]+: T[\r\n]"
	STDIN "o1 : sbf := out console.\\nnormalize { always u[t] = { always o1[t] = 1 }:tau }:tau = { always u[t] = { always o1[t]:sbf = 1 }:tau }:tau\\nq\\n"
	FAIL_REGEX "%[0-9]+: F[\r\n]|${_toa_fail}" REQUIRES ltlsynt sbf)
# The same with no annotation on the line: the inner o1 takes the session's
# type from the declaration alone, so the value equals the one written with
# o1:sbf, read from the history: T.
add_multiline_repl_test(tau_one_algebra-nested_constant_takes_the_session_type
	"%[0-9]+: T[\r\n]"
	STDIN "o1 : sbf := out console.\\nnormalize { always u[t] = { always o1[t] = 1 }:tau }:tau\\nnormalize %-0 = { always u[t] = { always o1[t]:sbf = 1 }:tau }:tau\\nq\\n"
	FAIL_REGEX "%[0-9]+: F[\r\n]|${_toa_fail}" REQUIRES ltlsynt sbf)
# A constant that does not type with the types its streams have is a type
# error, never read with other types: after a line typing o1 as bv[1] and o2
# as sbf, `o1 = o2` with both named without a type cannot type. Before, the
# reading with the session's types failed silently, the constant was read
# over tau streams, and the answer was F.
add_multiline_repl_test(tau_one_algebra-constant_not_typing_with_the_session_types
	"%1: T[\r\n].*the constant does not type[^\n]*with o1:bv\\[1\\], o2:sbf"
	STDIN "sat always (o1[t]:bv[1] = 0 && o2[t]:sbf = 0).\\nnormalize { always o1[t] = o2[t] }:tau = 0\\nq\\n"
	FAIL_REGEX "%2: [TF][\r\n]|UNKNOWN|ssert|Segmentation|Aborted|time limit" REQUIRES ltlsynt sbf bv)
# A stream given two types on one line, by the formula and by a constant's
# annotation, is a type error of the line.
add_repl_test(tau_one_algebra-stream_typed_twice_on_a_line
	"sat always (o1[t]:sbf = 0 && u[t] = { always o1[t]:tau = 1 }:tau)"
	"is given two[^\n]*o1:tau and o1:sbf"
	FAIL_REGEX "%1: [TF][\r\n]|UNKNOWN|ssert|Segmentation|Aborted|time limit" NO_TRACE REQUIRES ltlsynt sbf)
# UNVERIFIED (derived by hand 21 Dec 2026, not run). A type tau counts on the
# line as any other: the formula's o1:tau and the constant's o1:sbf are two
# types (before, a tau of the formula was dropped and the line accepted),
# and so are the formula's o1:tau and the sbf the constant's own inference
# gives its o1 through o3.
add_repl_test(tau_one_algebra-stream_typed_tau_and_sbf_on_a_line
	"sat always (o1[t]:tau = 0 && u[t] = { always o1[t]:sbf = 1 }:tau)"
	"is given two[^\n]*o1:sbf and o1:tau"
	FAIL_REGEX "%1: [TF][\r\n]|UNKNOWN|ssert|Segmentation|Aborted|time limit" NO_TRACE REQUIRES ltlsynt sbf)
add_repl_test(tau_one_algebra-stream_typed_by_a_constant_inference_and_tau
	"sat always (o1[t]:tau = 0 && u[t] = { always o1[t] = o3[t]:sbf }:tau)"
	"is given two[^\n]*o1:sbf and o1:tau"
	FAIL_REGEX "%1: [TF][\r\n]|UNKNOWN|ssert|Segmentation|Aborted|time limit" NO_TRACE REQUIRES ltlsynt sbf)
# The line's type wins over the session's: the constant's text makes o1 tau
# (o1 is a tau constant), which the session's bv[1] does not change, so the
# value is read (before, it was read again with bv[1] and refused as not
# typing).
add_multiline_repl_test(tau_one_algebra-line_tau_wins_over_the_session_type
	"%1: T[\r\n].*%2: "
	STDIN "sat always o1[t]:bv[1] = 0.\\nnormalize { always o1[t] = { always o2[t] = 0 }:tau }:tau\\nq\\n"
	FAIL_REGEX "does not type|is given two|rror|ssert|Segmentation|Aborted|time limit" REQUIRES ltlsynt bv)
# What a constant's reading with the line's types gives a stream is the
# line's too: the first constant read with the second's o1:bv[1] makes its
# o2 bv[1], so the third constant's o2 is that bv[1] stream, and o1 = o2,
# o1 = 0, o2 = 1 leave no program: 0. Before, the third's o2 stayed tau.
tau_one_case(line_types_reach_through_a_reading
	"normalize { always o1[t] = o2[t] }:tau & { always o1[t]:bv[1] = 0 }:tau & { always o2[t] = 1 }:tau" F)
# The typing does not depend on how the line is split into commands: the
# command after `sat always o1[t]:sbf = 0` has it for its session, whether
# or not the commands name an uninterpreted constant (which types them
# apart): both equations are T. Before, with <:c> the second command did
# not see the first's sbf, and gave F.
add_multiline_repl_test(tau_one_algebra-commands_of_a_line_are_the_session
	"%1: T[\r\n].*%2: T[\r\n]"
	STDIN "sat always o1[t]:sbf = 0. sat { always o1[t] = 1 }:tau = { always o1[t]:sbf = 1 }:tau\\nq\\n"
	FAIL_REGEX "%2: F|${_toa_fail}" REQUIRES ltlsynt sbf)
add_multiline_repl_test(tau_one_algebra-commands_with_a_constant_are_the_session
	"%1: T[\r\n].*%2: T[\r\n]"
	STDIN "sat always o1[t]:sbf = 0 && <:c>:sbf = 0. sat { always o1[t] = 1 }:tau = { always o1[t]:sbf = 1 }:tau && <:c>:sbf = 0\\nq\\n"
	FAIL_REGEX "%2: F|${_toa_fail}" REQUIRES ltlsynt sbf)
# A constant read more than once in a pass (here inside the outer one's
# readings) reports its type error once.
add_multiline_repl_test(tau_one_algebra-constant_type_error_once
	"%1: T[\r\n].*the constant does not type"
	STDIN "sat always (o1[t]:bv[1] = 0 && o2[t]:sbf = 0).\\nnormalize { always (o1[t] = 0 && u[t] = { always o1[t] = o2[t] }:tau) }:tau = 0\\nq\\n"
	FAIL_REGEX "does not type[^~]*does not type|%2: [TF][\r\n]|ssert|Segmentation|Aborted|time limit" REQUIRES ltlsynt sbf bv)
