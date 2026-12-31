# Type tau is ONE Boolean algebra, under the semantic operations. A value `{ S }:tau` is the set of programs that realize S,
# over a fixed universe of all input and output streams (infinitely many of
# each). Its zero is "unrealizable", and between tau values `|` is the union
# (`|||`), `&` the intersection (`&&&`) and `'` the complement (`-`, NOT
# `{ !S }`). `x = 1` holds when every program realizes x (S is valid), and
# `x = y` when the same programs realize both. The formula connectives `&&`,
# `||`, `!` and the temporal operators stay inside specifications and inside
# braces: `{ A }:tau | { B }:tau` is `{ A ||| B }:tau`, not `{ A || B }:tau`.
# `{{ ... }}` and `{ { S }:tau }` are a syntax error whose message names
# `{ A }:tau`. `realizable` with a tau value asks for `!= 0`. In a run an update
# whose value is a union or a complement is compiled with a hidden selector
# stream (never printed), and values are kept as written: never replaced by
# T or F because a test said they are equal.
#
# The expectations are derived from the semantics above. FAIL_REGEX catches the
# answer of the old reading (tau values combined with the formula operations,
# `= 1` and `= y` decided by realizability of the formula complement or xor)
# where there is one.
#
# A and B: no program keeps an input at 0, and no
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
# An uninterpreted constant is one value for the whole set, and the system
# chooses it. A union has a program when one of its sets has one, for some value;
# an intersection asks both sets at the same value, unless each reads a
# constant of its own.
set(_toa_copy_c0 "{ always o1[t]:sbf = i1[t]:sbf && <:c>:sbf = 0 }:tau")
tau_one_case(union_with_a_constant_has_the_program_of_one_set
	"realizable ${_toa_copy_c0} | { always i1[t]:sbf = <:c>:sbf }:tau != 0" T)
tau_one_case(union_with_a_constant_of_two_empty_sets
	"realizable { always i1[t]:sbf = <:c>:sbf }:tau | { always i1[t]:sbf & <:c>:sbf != 0 }:tau != 0" F)
tau_one_case(intersection_reads_one_value_of_a_constant
	"realizable ${_toa_copy_c0} & { always o2[t]:sbf = i1[t]:sbf && <:c>:sbf != 0 }:tau != 0" F)
tau_one_case(intersection_reads_two_constants
	"realizable ${_toa_copy_c0} & { always o2[t]:sbf = i1[t]:sbf && <:d>:sbf != 0 }:tau != 0" T)
# More intersections with two complements, which are decided over the input
# Tau adds itself (the laws as equations: test_repl-tau_boolean_laws).
tau_one_case(nothing_in_the_copier_and_outside_two_values_that_hold_it
	"realizable ${_toa_copy} & { always (o1[t]:bv[1] = i1[t]:bv[1] || o2[t]:bv[1] = 0) }:tau' & { always (o1[t]:bv[1] = i1[t]:bv[1] || o2[t]:bv[1] = 1) }:tau' != 0" F)
tau_one_case(nothing_breaks_two_valid_specifications
	"realizable -(always (i1[t]:bv[1] = 0 || i1[t]:bv[1] = 1)) &&& -(always (i1[t]:bv[1] = 1 || i1[t]:bv[1] = 0))" F)
tau_one_case(nothing_keeps_o1_at_0_and_breaks_it_at_step_0
	"realizable (o1[0]:bv[1] = 0) &&& -(o1[0]:bv[1] = 0) &&& -(o2[0]:bv[1] = 0)" F)
# Two parts of the copier that keep different outputs do not fill it: the
# copier that keeps neither at 0 is outside both.
tau_one_case(two_parts_do_not_fill_the_copier
	"realizable ${_toa_copy} & { always (o1[t]:bv[1] = i1[t]:bv[1] && o2[t]:bv[1] = 0) }:tau' & { always (o1[t]:bv[1] = i1[t]:bv[1] && o3[t]:bv[1] = 0) }:tau' != 0" T)
# A term that writes one literal many times is that literal, 0 or 1, and is
# decided as such: c c' c' | (c' | c) c is c.
set(_toa_c_long "(${_toa_copy} & ${_toa_copy}' & ${_toa_copy}' | (${_toa_copy}' | ${_toa_copy}) & ${_toa_copy})")
tau_one_case(a_literal_written_many_times
	"normalize (${_toa_c_long} & (${_toa_c_long} & ${_toa_zero})') = (${_toa_copy} & ${_toa_zero}')" T)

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
# The same braces with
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
# The complement of a
# value the run carries (one with a past operator, read by its
# normalization alone) is the complement of its set of programs too, not
# the negation of its specification. i3 = {A}:tau with A = always
# (H(i1 = 0) -> o2 = 1), and u = i3'. The negation of A, sometimes
# (H(i1 = 0) && o2 = 0), is unrealizable: the environment plays i1 = 1 and
# H(i1 = 0) never holds again. A' is realizable: a program that keeps o2 at
# 0 breaks A on the input path that keeps i1 at 0. So the update is
# applied, and o1 = 1 is kept (the update shares no output with it). At
# step 1 i1 and i3 are read, 0 each, in either order; u[1] is read only
# at step 2, after the run. The guard `[t < 0]` changes nothing: `H` begins with
# the update. Before, `'` built the negation as a literal
# (no term), the run revised by it, and the update was dropped.
add_multiline_repl_test(tau_one_algebra-carried_complement_update_is_the_complement
	"Updated specification.*o1\\[1\\] := 1[\r\n]"
	STDIN "run 2 steps G(u[t] = i3[t]') && G(o1[t]:bv[1] = 1).\\n{ always (H([t < 0] || i1[t]:bv[1] = 0) -> o2[t]:bv[1] = 1) }:tau\\n0\\n0\\nq\\nq\\nq\\n"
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
# Nonemptiness of the copier outside zero and of a union of empty sets.
tau_one_case(realizable_of_a_term_is_nonzero
	"realizable ${_toa_copy} & ${_toa_zero}' != 0" T)
tau_one_case(realizable_of_a_zero_term
	"realizable ${_toa_A} | ${_toa_B} != 0" F)

# --- 14. one typing per command of the streams of constants ----------------
# Before any constant is
# read, a command is typed once together with the bodies of all its
# constants, at any depth (command_stream_types): one namespace of streams,
# one type per stream. A type the session gives a stream binds, as in any
# command; the text types the streams the session leaves untyped, and one
# nothing types is tau.
# o1 is bv[1] by the annotation of one constant, so both constants are the
# programs that keep the bv[1] o1 at 0: T both ways, whatever the order in
# which they are read.
tau_one_case(line_types_a_stream_once_annotated_first
	"normalize { always o1[t]:bv[1] = 0 }:tau = { always o1[t] = 0 }:tau" T)
tau_one_case(line_types_a_stream_once_annotated_last
	"normalize { always o1[t] = 0 }:tau = { always o1[t]:bv[1] = 0 }:tau" T)
# The README example: the constant's o1 is the formula's sbf o1, which it
# sets to 1 in the programs of u, while the formula keeps o1 at 0: T. Before,
# the constant's o1 was typed tau by default and the line was refused as
# giving o1 two types.
tau_one_case(readme_constant_takes_the_formula_type
	"sat always (o1[t]:sbf = 0 && u[t] = { always o1[t] = 1 }:tau)" T)
# Nested constants: the inner constant of each side has the declared sbf o1
# (the declaration binds; the other side annotates it as well): T.
add_multiline_repl_test(tau_one_algebra-nested_constants_share_the_stream_types
	"%[0-9]+: T[\r\n]"
	STDIN "o1 : sbf := out console.\\nnormalize { always u[t] = { always o1[t] = 1 }:tau }:tau = { always u[t] = { always o1[t]:sbf = 1 }:tau }:tau\\nq\\n"
	FAIL_REGEX "%[0-9]+: F[\r\n]|${_toa_fail}" REQUIRES ltlsynt sbf)
# The same with no annotation on the line: the inner o1 has the declared
# type alone, which the value prints.
add_multiline_repl_test(tau_one_algebra-nested_constant_takes_the_session_type
	"%1: \\{ always u\\[t\\]:tau = \\{ always o1\\[t\\]:sbf(' = 0| = 1) \\}:tau \\}:tau[\r\n]"
	STDIN "o1 : sbf := out console.\\nnormalize { always u[t] = { always o1[t] = 1 }:tau }:tau\\nq\\n"
	FAIL_REGEX "o1\\[t\\]:tau|${_toa_fail}" REQUIRES ltlsynt sbf)
# Two session types the text makes one are a type error: with o1 declared
# bv[1] and o2 declared sbf, `o1 = o2` with both named without a type
# cannot type, and the command is refused once, with the error naming both
# types.
set(_toa_bv_sbf "Incompatible type information[^\n]*(:bv\\[1\\][^\n]*:sbf|:sbf[^\n]*:bv\\[1\\])")
add_multiline_repl_test(tau_one_algebra-constant_not_typing_with_the_session_types
	"${_toa_bv_sbf}"
	STDIN "o1 : bv[1] := out console.\\no2 : sbf := out console.\\nnormalize { always o1[t] = o2[t] }:tau = 0\\nq\\n"
	FAIL_REGEX "%1: [TF][\r\n]|UNKNOWN|ssert|Segmentation|Aborted|time limit" REQUIRES ltlsynt sbf bv)
add_multiline_repl_test(tau_one_algebra-constant_type_error_once
	"${_toa_bv_sbf}"
	STDIN "o1 : bv[1] := out console.\\no2 : sbf := out console.\\nnormalize { always (o1[t] = 0 && u[t] = { always o1[t] = o2[t] }:tau) }:tau = 0\\nq\\n"
	FAIL_REGEX "Incompatible type information[^~]*Incompatible type information|%1: [TF][\r\n]|ssert|Segmentation|Aborted|time limit" REQUIRES ltlsynt sbf bv)
# A stream the text of one command gives two types, in the formula and in a
# constant, tau counting as any other type, also through a constant's own
# inference (o1 = o3:sbf), is a type error.
set(_toa_sbf_tau "Incompatible type information[^\n]*(:sbf[^\n]*:tau|:tau[^\n]*:sbf)")
set(_toa_refused_fail "%1: [TF][\r\n]|UNKNOWN|ssert|Segmentation|Aborted|time limit")
add_repl_test(tau_one_algebra-stream_typed_twice_on_a_line
	"sat always (o1[t]:sbf = 0 && u[t] = { always o1[t]:tau = 1 }:tau)"
	"${_toa_sbf_tau}" FAIL_REGEX "${_toa_refused_fail}" NO_TRACE REQUIRES ltlsynt sbf)
add_repl_test(tau_one_algebra-stream_typed_tau_and_sbf_on_a_line
	"sat always (o1[t]:tau = 0 && u[t] = { always o1[t]:sbf = 1 }:tau)"
	"${_toa_sbf_tau}" FAIL_REGEX "${_toa_refused_fail}" NO_TRACE REQUIRES ltlsynt sbf)
add_repl_test(tau_one_algebra-stream_typed_by_a_constant_inference_and_tau
	"sat always (o1[t]:tau = 0 && u[t] = { always o1[t] = o3[t]:sbf }:tau)"
	"${_toa_sbf_tau}" FAIL_REGEX "${_toa_refused_fail}" NO_TRACE REQUIRES ltlsynt sbf)
# A type the session gives a stream, here by a declaration, binds in every
# command, with a constant of type tau or without: the constant's text makes
# o1 tau (o1 is a tau constant), which is another type than the declared
# bv[1], the type error. (Before, the command's text won, and the value was
# read.)
set(_toa_bv_tau "Incompatible type information[^\n]*(:bv\\[1\\][^\n]*:tau|:tau[^\n]*:bv\\[1\\])")
add_multiline_repl_test(tau_one_algebra-session_type_binds_a_constant_stream
	"${_toa_bv_tau}"
	STDIN "o1 : bv[1] := out console.\\nnormalize { always o1[t] = { always o2[t] = 0 }:tau }:tau\\nq\\n"
	FAIL_REGEX "%1: |ssert|Segmentation|Aborted|time limit" REQUIRES ltlsynt bv)
# Also through the formula: with o3 declared sbf, the constant's
# o3:bv[1] is the type error, as `sat always o3[t]:bv[1] = 0` is there.
# (Before, o3 and o1 became bv[1] and the command was answered.)
add_multiline_repl_test(tau_one_algebra-session_type_binds_through_the_formula
	"${_toa_bv_sbf}"
	STDIN "o3 : sbf := out console.\\nsat always (o1[t] = o3[t] && u[t] = { always o3[t]:bv[1] = 0 }:tau)\\nq\\n"
	FAIL_REGEX "%1: |ssert|Segmentation|Aborted|time limit" REQUIRES ltlsynt sbf bv)
# An unrelated conjunct does not change the outcome: with o1 declared
# sbf, o1:bv[1] is the type error with a constant of type tau beside it as
# without one. (Before, the conjunct u[t] = { always o9[t] = 0 }:tau made
# the command accepted.)
foreach(_case
	"plain|sat always o1[t]:bv[1] = 0"
	"beside_a_constant|sat always (o1[t]:bv[1] = 0 && u[t] = { always o9[t] = 0 }:tau)")
	string(FIND "${_case}" "|" _bar)
	string(SUBSTRING "${_case}" 0 ${_bar} _name)
	math(EXPR _bar "${_bar} + 1")
	string(SUBSTRING "${_case}" ${_bar} -1 _second)
	add_multiline_repl_test(tau_one_algebra-session_type_binds_${_name}
		"${_toa_bv_sbf}"
		STDIN "o1 : sbf := out console.\\n${_second}\\nq\\n"
		FAIL_REGEX "%1: |ssert|Segmentation|Aborted|time limit" REQUIRES ltlsynt sbf bv)
endforeach()
# The types a question finds last as long as its line: an earlier question
# does not change the meaning of a later one, so o1 is sbf on the first line
# and bv[1] on the second.
add_multiline_repl_test(tau_one_algebra-a_question_leaves_no_type_behind
	": T[\r\n].*: T[\r\n]"
	STDIN "sat always o1[t]:sbf = 0.\\nsat always o1[t]:bv[1] = 0\\nq\\n"
	FAIL_REGEX "Incompatible type|: F[\r\n]|${_toa_fail}" REQUIRES ltlsynt sbf bv)
# A declared stream binds too, through the formula: o3 = i1 with i1
# declared sbf and o3 bv[1] in the session is the type error, not a
# silent retyping of o3.
add_multiline_repl_test(tau_one_algebra-declared_and_session_types_meet
	"${_toa_bv_sbf}"
	STDIN "i1 : sbf := in console.\\no3 : bv[1] := out console.\\nsat always (o3[t] = i1[t] && u[t] = { always o9[t] = 0 }:tau)\\nq\\n"
	FAIL_REGEX "%1: |ssert|Segmentation|Aborted|time limit" REQUIRES ltlsynt sbf bv)
# A declaration earlier on the same line binds as one on a line before
# (its type is that of the commands after it, though it is declared only
# when it runs): i1:bv[1] after `i1 : sbf := in console` is the type error
# on one line, with the constant or without it, and on two lines, where the
# declared sbf stays: i1:bv[1] is refused again on the line after.
foreach(_case
	"with_a_constant|sat always (i1[t]:bv[1] = 0 && u[t] = { always o9[t] = 0 }:tau)"
	"plain|sat always i1[t]:bv[1] = 0")
	string(FIND "${_case}" "|" _bar)
	string(SUBSTRING "${_case}" 0 ${_bar} _name)
	math(EXPR _bar "${_bar} + 1")
	string(SUBSTRING "${_case}" ${_bar} -1 _second)
	add_repl_test(tau_one_algebra-declaration_on_the_line_binds_${_name}
		"i1 : sbf := in console. ${_second}"
		"${_toa_bv_sbf}"
		FAIL_REGEX "%1: |ssert|Segmentation|Aborted|time limit" NO_TRACE REQUIRES ltlsynt sbf bv)
endforeach()
add_multiline_repl_test(tau_one_algebra-declaration_before_binds_and_stays
	"${_toa_bv_sbf}.*${_toa_bv_sbf}"
	STDIN "i1 : sbf := in console.\\nsat always (i1[t]:bv[1] = 0 && u[t] = { always o9[t] = 0 }:tau)\\nsat always i1[t]:bv[1] = 0\\nq\\n"
	FAIL_REGEX "%1: |ssert|Segmentation|Aborted|time limit" REQUIRES ltlsynt sbf bv)
# A constant of no type counts by what it names at any depth: the body of
# { -(always o2[t] = 1) } names o2 only in the constant of its leaf, and
# that o2 is the other constant's bv[1] o2, so u = o7 and u != o7 is F,
# whichever constant comes first. (Before, such a body was left out, its
# constant was read by itself, and the answer depended on the order.)
tau_one_case(untyped_constant_counts_at_any_depth
	"sat always (u[t]:tau = { -(always o2[t] = 1) } && o7[t]:tau = { -(always o2[t]:bv[1] = 1) } && u[t] != o7[t])" F)
tau_one_case(untyped_constant_counts_at_any_depth_annotated_first
	"sat always (o7[t]:tau = { -(always o2[t]:bv[1] = 1) } && u[t]:tau = { -(always o2[t] = 1) } && u[t] != o7[t])" F)
# A definition of a
# constant's body is its own: renamed apart for the typing of its command
# when another body, the command or the session defines its name too, and
# named as written in what that typing says. Here the session defines f,
# so the body's f is renamed, and the type error of its definition (a
# function under overflow off cannot take a remainder) names f(x), not f#1(x).
add_multiline_repl_test(tau_one_algebra-body_definition_keeps_its_name
	"in the definition of `f\\(x\\)`"
	STDIN "f(x) := x.\\noverflow off. normalize { f(x) := x % 1. always o1[t]:bv[8] = f(o2[t]) }:tau\\nq\\n"
	FAIL_REGEX "f#[0-9]|#[0-9]+#f|ssert|Segmentation|Aborted|time limit" REQUIRES ltlsynt bv)
# Two constants that write the same definition each type their own, as
# each does alone: f of the first is a bv[8] function, f of the second a
# bv[16] one, and the two sets of programs differ (they keep other
# streams): F. A parameter without a type is tau, so each names its own.
tau_one_case(body_definitions_of_one_name_apart
	"normalize { f(x:bv[8]) := x + 1. always o1[t]:bv[8] = f(o2[t]) }:tau = { f(x:bv[16]) := x + 1. always o3[t]:bv[16] = f(o4[t]) }:tau" F)
# A type reaches every constant through the joint typing: o1 = o2 in the
# first constant, o1:bv[1] in the second, so the third's o2 is bv[1], and
# o1 = o2, o1 = 0, o2 = 1 leave no program: the value is 0.
tau_one_case(line_types_reach_through_a_reading
	"normalize ({ always o1[t] = o2[t] }:tau & { always o1[t]:bv[1] = 0 }:tau & { always o2[t] = 1 }:tau) = 0" T)
# The commands of a line are typed one by one, each against the session as
# the ones before it left it, whatever they hold: the command after
# `sat always o1[t]:sbf = 0` has o1 sbf, with or without an uninterpreted
# constant: both equations are T (one entry of the history, %1).
add_multiline_repl_test(tau_one_algebra-commands_of_a_line_are_the_session
	"%1: T[\r\n].*%1: T[\r\n]"
	STDIN "sat always o1[t]:sbf = 0. sat { always o1[t] = 1 }:tau = { always o1[t]:sbf = 1 }:tau\\nq\\n"
	FAIL_REGEX ": F[\r\n]|${_toa_fail}" REQUIRES ltlsynt sbf)
add_multiline_repl_test(tau_one_algebra-commands_with_a_constant_are_the_session
	"%1: T[\r\n].*%1: T[\r\n]"
	STDIN "sat always o1[t]:sbf = 0 && <:c>:sbf = 0. sat { always o1[t] = 1 }:tau = { always o1[t]:sbf = 1 }:tau && <:c>:sbf = 0\\nq\\n"
	FAIL_REGEX ": F[\r\n]|${_toa_fail}" REQUIRES ltlsynt sbf)
# And a command does not take a type from a later one, with a constant on
# the line or not: o1 of the first command has no type of its own, so it is
# a tau stream, and a value other than 0 and 1 exists: T. (Before, the line
# without a constant was typed as a whole, the first command's o1 was bv[1],
# and it answered F.) It stays that tau stream to the end of the line, so the
# second command, which writes it bv[1], is the type error.
foreach(_case
	"plain|sat always o1[t]:bv[1] = 0"
	"with_a_constant|sat always (o1[t]:bv[1] = 0 && u[t] = { always o2[t] = 0 }:tau)")
	string(FIND "${_case}" "|" _bar)
	string(SUBSTRING "${_case}" 0 ${_bar} _name)
	math(EXPR _bar "${_bar} + 1")
	string(SUBSTRING "${_case}" ${_bar} -1 _second)
	add_repl_test(tau_one_algebra-command_types_apart_from_a_later_one_${_name}
		"sat always (o1[t] != 0 && o1[t] != 1). ${_second}"
		"%1: T[\r\n].*${_toa_bv_tau}"
		FAIL_REGEX "%1: F|%2: |%1: T[^~]*%1: T|UNKNOWN|ssert|Segmentation|Aborted|time limit"
		REQUIRES ltlsynt bv)
endforeach()
# A refused command leaves the session's types as they were, and so does
# its line: the command that types o6 twice is refused, and the o5:bv[1] of the
# one before it is not kept, so o5 is sbf in the next line, T.
add_multiline_repl_test(tau_one_algebra-refused_line_keeps_no_type
	"Incompatible type information[^~]*%2: T[\r\n]"
	STDIN "normalize { always o5[t]:bv[1] = 0 }:tau. sat always o6[t]:sbf = o6[t]:bv[1]\\nsat always o5[t]:sbf = 0\\nq\\n"
	FAIL_REGEX "%2: F|Incompatible type information[^\n]*o5|ssert|Segmentation|Aborted|time limit" REQUIRES ltlsynt sbf bv)

# A constant that begins with a directive gives the streams of the command the
# types it writes on them, as every constant does, in either order. Its formula is
# typed on its own, in the mode the directive sets.
foreach(_case "overflow_off|overflow off." "overflow_on|overflow on." "rounding|rounding up."
	"two|overflow off. rounding down." "definition|overflow off. p() := T."
	"comment|# a mode\\n overflow off.")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _directive)
	set(_a "{ ${_directive} G(o1[t]:bv[8] = 0) }:tau")
	set(_b "{ G(o1[t] = 0) }:tau")
	set(_t "tau_one_algebra-constant_with_a_directive_${_name}")
	if(_name STREQUAL "comment")
		add_multiline_repl_test(${_t}_met "%1: T[\r\n]"
			STDIN "sat ({ overflow off. # a mode\\n G(o1[t]:bv[8] = 0) }:tau & ${_b}) != 0\\nq\\n"
			FAIL_REGEX "%1: F|Incompatible|failed")
		continue()
	endif()
	add_repl_test(${_t}_met "sat (${_a} & ${_b}) != 0"
		"%1: T[\r\n]" FAIL_REGEX "%1: F|Incompatible|failed" NO_TRACE)
	add_repl_test(${_t}_met_other_order "sat (${_b} & ${_a}) != 0"
		"%1: T[\r\n]" FAIL_REGEX "%1: F|Incompatible|failed" NO_TRACE)
	add_repl_test(${_t}_joined "sat (${_a} | ${_b}) != 0"
		"%1: T[\r\n]" FAIL_REGEX "%1: F|Incompatible|failed" NO_TRACE)
	add_repl_test(${_t}_equal "valid ${_a} = ${_b}"
		"%1: T[\r\n]" FAIL_REGEX "%1: F|Incompatible|failed" NO_TRACE)
	add_repl_test(${_t}_untyped_itself
		"sat ({ ${_directive} G(o1[t] = 0) }:tau & { G(o1[t]:bv[8] = 0) }:tau) != 0"
		"%1: T[\r\n]" FAIL_REGEX "%1: F|Incompatible|failed" NO_TRACE)
	add_repl_test(${_t}_no_program_of_both
		"sat (${_a} & { F(o1[t] = {1}) }:tau) != 0"
		"%1: F[\r\n]" FAIL_REGEX "%1: T|Incompatible|failed" NO_TRACE)
	add_repl_test(${_t}_two_types_written
		"sat (${_a} & { G(o1[t]:sbf = 0) }:tau) != 0"
		"Incompatible|failed" FAIL_REGEX "%1: [TF]" NO_TRACE)
endforeach()

# o1 and o2 have one type by equality. Both can stay zero. Reversing
# the operands must still let the equality supply the missing type.
foreach(_prefix "overflow off." "rounding up." "p() := T. overflow off."
	"overflow off. p() := T.")
	string(MAKE_C_IDENTIFIER "${_prefix}" _name)
	set(_left "{ ${_prefix} G(o1[t] = o2[t]:bv[8]) }:tau")
	set(_right "{ G(o1[t] = 0) }:tau")
	add_repl_test(tau_one_algebra-inferred_after_${_name}
		"sat (${_left} & ${_right}) != 0" "%1: T[\r\n]" REQUIRES bv)
	add_repl_test(tau_one_algebra-inferred_before_${_name}
		"sat (${_right} & ${_left}) != 0" "%1: T[\r\n]" REQUIRES bv)
endforeach()

# The equality can stand in the definition itself. Its all-zero
# solution also satisfies the second specification.
add_repl_test(tau_one_algebra-type_in_local_definition
	"sat ({ overflow off. p() := G(o1[t] = o2[t]:bv[8]). p() }:tau & { G(o1[t] = 0) }:tau) != 0"
	"%1: T[\r\n]" REQUIRES bv)

# A directive before a definition does not change the types of its streams:
# they are those written in it, which hold in the main formula too.
foreach(_directive "overflow off." "rounding down.")
	string(MAKE_C_IDENTIFIER "${_directive}" _name)
	set(_t "tau_one_algebra-definition_after_${_name}")
	add_repl_test(${_t}_one_type_written
		"sat ({ ${_directive} p() := G(o1[t] = o2[t]:bv[8]). p() }:tau) != 0"
		"%1: T[\r\n]" REQUIRES bv)
	add_repl_test(${_t}_both_types_written
		"sat ({ ${_directive} p() := G(o1[t]:bv[8] = o2[t]:bv[8]). p() }:tau) != 0"
		"%1: T[\r\n]" REQUIRES bv)
	add_repl_test(${_t}_reads_the_streams_of_the_main
		"sat ({ ${_directive} p() := G(o1[t]:bv[8] = o2[t]:bv[8]). G(o1[t]:bv[8] = 2 && o2[t]:bv[8] = 3) && p() }:tau) != 0"
		"%1: F[\r\n]" REQUIRES bv)
	add_repl_test(${_t}_two_types
		"sat ({ ${_directive} p() := G(o1[t]:bv[8] = 0). G(o1[t]:sbf = 0) && p() }:tau) != 0"
		"Incompatible type information in o1" FAIL_REGEX "%1: [TF]" REQUIRES sbf bv)
endforeach()

# The width travels from o3 through o2 to o1. The two rules then
# require o1 to be zero and nonzero at the same step.
add_repl_test(tau_one_algebra-type_across_two_directives
	"sat ({ overflow off. G(o1[t] = o2[t]) }:tau & { rounding up. G(o2[t] = o3[t]:bv[8]) }:tau & { G(o1[t] = 0 && o3[t] != 0) }:tau) != 0"
	"%1: F[\r\n]" REQUIRES bv)
