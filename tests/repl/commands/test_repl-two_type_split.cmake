#
# The type of the sets of programs (src/program_set_type.h). Braces around a
# closed term of type tau, `{ {A} }`, make the set of programs that satisfy
# A on every input, whose `'`, `&`, `|`, `^` are the complement,
# intersection, union and symmetric difference of sets. Its name, `progs`,
# is provisional.
#

include(add_repl_test)

set(_tts_copy "{ always o1[t]:sbf = i1[t]:sbf }")
set(_tts_mismatch "{ sometimes o1[t]:sbf != i1[t]:sbf }")
set(_tts_set_full "{{T}}")

# two_type_verdict(<name> <commands> <result number> <verdict>): the
# numbered result of the last command, and nothing else, is the verdict
function(two_type_verdict name cmd n verdict)
	add_repl_test(two_type_split-${name} "${cmd}" "%${n}: ${verdict}\n"
		NO_TRACE FAIL_REGEX "%${n}: [^${verdict}]|Error|UNKNOWN|Assertion|Segmentation"
		REQUIRES ltlsynt sbf)
endfunction()

# two_type_refused(<name> <command> <words of the error>)
# (a refusal prints no empty note: a line ":      0")
function(two_type_refused name cmd words)
	add_repl_test(two_type_split-${name} "${cmd}" "${words}"
		NO_TRACE FAIL_REGEX "%1: [TF]|Assertion|Segmentation|\n:[ ]+0\r?\n" REQUIRES sbf)
endfunction()

# The set of programs of the copier is not empty, and neither is its
# complement: the program that outputs 0 breaks it on the input 1.
two_type_verdict(lift_of_the_copier_is_nonempty
	"i1:sbf := in console. sat {${_tts_copy}} != 0" 1 T)
two_type_verdict(complement_of_the_copier_is_nonempty
	"i1:sbf := in console. sat {${_tts_copy}}' != 0" 1 T)
two_type_verdict(a_set_and_its_complement_are_disjoint
	"i1:sbf := in console. sat {${_tts_copy}} & {${_tts_copy}}' = 0" 1 T)
two_type_verdict(full_set_is_one "sat ${_tts_set_full} = 1" 1 T)
two_type_verdict(empty_set_is_zero "sat {{F}} = 0" 1 T)
two_type_verdict(full_set_is_nonempty "sat ${_tts_set_full} != 0" 1 T)
two_type_verdict(union_without_inputs_is_every_program
	"sat {{ o1[0]:sbf = 0 }} | {{ o1[0]:sbf != 0 }} = 1" 1 T)

# The complement of the copier against eventual mismatch: the program that
# outputs 0 is in the complement of the copier (the input 1 breaks it) and
# not among the programs that mismatch on every input (the input 0 never
# does), so the two sets differ.
two_type_verdict(complement_of_copier_is_not_eventual_mismatch
	"i1:sbf := in console. sat {${_tts_copy}}' = {${_tts_mismatch}}" 1 F)
two_type_verdict(complement_of_copier_differs_from_eventual_mismatch
	"i1:sbf := in console. sat {${_tts_copy}}' ^ {${_tts_mismatch}} != 0" 1 T)
# The braces around a negated formula lift the negation, which is not the
# complement of the set: the same program tells them apart.
two_type_verdict(lift_of_a_negation_is_not_the_complement
	"i1:sbf := in console. sat { ${_tts_copy}' } = {${_tts_copy}}'" 1 F)
two_type_verdict(lift_of_a_negation_is_eventual_mismatch
	"i1:sbf := in console. sat { ${_tts_copy}' } = {${_tts_mismatch}}" 1 T)

# A union of sets is not the set of a disjunction: a program in the union
# fixes its side for every input. Copying the first input is possible in
# the set of the disjunction and in neither set of the union.
set(_tts_one "{ o1[0]:sbf = 1 }")
set(_tts_other "{ o1[0]:sbf != 1 }")
set(_tts_copy_first "{{ o1[0]:sbf = i1[0]:sbf }}")
two_type_verdict(union_of_sets_cannot_copy_the_first_input
	"i1:sbf := in console. sat ({${_tts_one}} | {${_tts_other}}) & ${_tts_copy_first} != 0" 1 F)
two_type_verdict(set_of_a_disjunction_can_copy_the_first_input
	"i1:sbf := in console. sat { ${_tts_one} | ${_tts_other} } & ${_tts_copy_first} != 0" 1 T)

# Formulas are untouched: a formula in braces, and a formula that compares
# nested constants, stay formulas.
two_type_verdict(formula_constant_is_a_formula "sat {T} = 1" 1 T)
two_type_verdict(nested_comparison_is_a_formula "sat {{T} = 1}:tau = 1" 1 T)
two_type_verdict(sbf_constant_is_untouched "sat {x}:sbf != 0" 1 T)
# a typed 1 of type tau is a closed term, so its braces make the full set
two_type_verdict(braces_around_typed_one_make_the_full_set
	"sat {1:tau} = 1" 1 T)

# What is printed reads back as the same set, and the answer does not print
# the provisional name of the type (a build with assertions prints the tree of
# each command before it, where the name stands: only the answer line is read).
# (the text union_prints_as_sets expects, given back to sat)
two_type_verdict(printed_union_reads_back
	"i1:sbf := in console. sat ({ { always o1[t]:sbf = 1 }:tau } | { { always o1[t]:sbf = i1[t]:sbf }:tau }') = {{ always o1[t]:sbf = 1 }} | {${_tts_copy}}'"
	1 T)
# The normal form may write the two sets in either order.
set(_tts_one "\\{ \\{ always o1\\[t\\]:sbf = 1 \\}:tau \\}")
set(_tts_copy_set "\\{ \\{ always o1\\[t\\]:sbf = i1\\[t\\]:sbf \\}:tau \\}'")
add_repl_test(two_type_split-union_prints_as_sets
	"i1:sbf := in console. normalize {{ always o1[t]:sbf = 1 }} | {${_tts_copy}}'"
	"%1: \\(?(${_tts_one} \\| ${_tts_copy_set}|${_tts_copy_set} \\| ${_tts_one})\\)?\n"
	NO_TRACE FAIL_REGEX "%1:[^\n]*progs|Error|UNKNOWN|Assertion|Segmentation"
	REQUIRES ltlsynt sbf)

# Refused: braces around a term that is not closed.
two_type_refused(lift_of_a_stream_is_refused
	"sat { o2[t]:tau & {T} } != 0"
	"Braces make a set of programs only around a closed term of type tau")
two_type_refused(lift_of_a_variable_is_refused
	"sat { x:tau | {T} } != 0"
	"Braces make a set of programs only around a closed term of type tau")

# Mixing a formula and a set of programs in one term is a type error whose
# message says to add braces; no variable or stream holds a set.
two_type_refused(formula_and_set_do_not_combine
	"sat {T} & ${_tts_set_full} = 0"
	"put braces around the formula, as in [{][{]A[}][}], to make it a set of programs")
two_type_refused(formula_compared_with_a_set
	"i1:sbf := in console. sat ${_tts_copy} = {${_tts_copy}}"
	"put braces around the formula, as in [{][{]A[}][}], to make it a set of programs")
two_type_refused(variable_of_sets_is_refused
	"sat ex x:progs x = ${_tts_set_full}"
	"No variable or stream holds a set of programs")
# A stream declared with the type of the sets is refused at its declaration
# (the command after it still runs: refused_set_stream_is_not_kept).
two_type_refused(stream_declared_as_a_set_is_refused
	"o9:progs := out console."
	"No variable or stream holds a set of programs")
# The refused declaration leaves no stream behind: the next line runs.
add_multiline_repl_test(two_type_split-refused_set_stream_is_not_kept
	"No variable or stream holds a set of programs.*%1: T\n"
	"o9:progs := out console"
	"sat ${_tts_set_full} = 1"
	FAIL_REGEX "%1: F|Assertion|Segmentation" REQUIRES ltlsynt sbf)
# The value of a stream of type tau is a formula: a set given as an input
# value is refused, and the step asks again (the next line is i1[0]).
add_multiline_repl_test(two_type_split-set_as_a_tau_input_value_is_refused
	"No variable or stream holds a set of programs: the value of a stream of type tau.*o1[[]0[]] := T"
	NO_FAIL_REGEX STDIN "run always (o1[t]:tau = i1[t]:tau).\\n{ {T}:tau }.\\nT.\\n")

# A formula constant that calls a definition of the session reads the
# definitions in force when its command runs, as the main formula of a
# command does: the call alone is decided on the formula it stands for, and
# an answer kept for the constant does not outlive a new definition. The
# definitions read no input.
add_multiline_repl_test(two_type_split-definition_call_alone_in_a_formula_constant
	"%1: T\n"
	"p() := always o1[t]:sbf = 0"
	"sat {p()}:tau != 0"
	FAIL_REGEX "%1: F|rror|UNKNOWN|Assertion|Segmentation|dumped" REQUIRES sbf)
add_multiline_repl_test(two_type_split-definition_call_in_a_formula_constant_after_a_new_definition
	"%2: T\n"
	"p() := always o1[t]:sbf = 0"
	"sat {p()}:tau & {always o1[t]:sbf = 1} != 0"
	"p() := always o1[t]:sbf = 1"
	"sat {p()}:tau & {always o1[t]:sbf = 1} != 0"
	FAIL_REGEX "%1: T|%2: F|rror|UNKNOWN|Assertion|Segmentation|dumped" REQUIRES sbf ltlsynt)
# The same inside a formula constant that holds the calling one: the outer
# constant's answer is not kept either.
add_multiline_repl_test(two_type_split-definition_call_nested_in_a_formula_constant_after_a_new_definition
	"%2: T\n"
	"p() := always o1[t]:sbf = 0"
	"sat { {p()}:tau & {always o1[t]:sbf = 1} != 0 } != 0"
	"p() := always o1[t]:sbf = 1"
	"sat { {p()}:tau & {always o1[t]:sbf = 1} != 0 } != 0"
	FAIL_REGEX "%1: T|%2: F|rror|UNKNOWN|Assertion|Segmentation|dumped" REQUIRES sbf ltlsynt)

# A formula and a set of programs never meet through a substitution, a
# tuple member or a term built by hand (the last in
# test_integration-program_set.cpp).
set(_tts_subst_words "Substitution rejected: a formula of type tau and a set of programs do not combine")
add_repl_test(two_type_split-set_substituted_beside_an_absorbing_zero
	"i x:tau & y:tau [x:tau / ${_tts_set_full}, y:tau / 0:tau]"
	"${_tts_subst_words}"
	NO_TRACE FAIL_REGEX "%1: |Assertion|Segmentation" REQUIRES sbf)
add_repl_test(two_type_split-set_substituted_by_s_beside_an_absorbing_zero
	"s x:tau & y:tau [x:tau / ${_tts_set_full}, y:tau / 0:tau]"
	"${_tts_subst_words}"
	NO_TRACE FAIL_REGEX "%1: |Assertion|Segmentation" REQUIRES sbf)
add_repl_test(two_type_split-set_substituted_for_a_formula_variable
	"i x:tau [x:tau / ${_tts_set_full}]"
	"${_tts_subst_words}"
	NO_TRACE FAIL_REGEX "%1: |Assertion|Segmentation" REQUIRES sbf)
add_repl_test(two_type_split-tuple_member_of_the_set_type_is_refused
	"type P = {a:progs}. i9:P := in console"
	"nor a member of a tuple type.*name=P.*value=a"
	NO_TRACE FAIL_REGEX "\\[1\\] i9:P|Assertion|Segmentation" REQUIRES sbf)

# A set of programs is cast to no other type.
set(_tts_cast_words "A set of programs is cast to no other type")
two_type_refused(cast_of_a_set_to_tau_is_refused "n (tau) ${_tts_set_full}"
	"${_tts_cast_words}")
two_type_refused(cast_of_a_set_inside_a_comparison_is_refused
	"sat (tau) (${_tts_set_full} | {{F}}) != 0" "${_tts_cast_words}")

# A set of programs is a specification to realizable and run: its compiled
# specification is decided or played (program_set_is_a_specification).
two_type_verdict(realizable_of_a_set
	"i1:sbf := in console. realizable {${_tts_copy}} & {{ always o1[t]:sbf = 0 }}'" 1 T)

# The operators of :tau are those of formulas, never the complement or union
# of sets: braces around a term of type tau make a set, and take no :tau.
two_type_refused(typed_braces_around_a_term_are_refused
	"sat { {T} | {F}' }:tau = 1"
	"Braces around a term of type tau make a set of programs, not a tau")
two_type_verdict(negation_of_a_formula_is_syntactic
	"sat ${_tts_copy}' = ${_tts_mismatch}" 1 T)
two_type_verdict(conjunction_of_formulas_is_syntactic
	"sat ${_tts_copy} & { always o1[t]:sbf = 0 } = { (always o1[t]:sbf = i1[t]:sbf) && (always o1[t]:sbf = 0) }" 1 T)
two_type_verdict(disjunction_of_formulas_is_syntactic
	"sat { o1[0]:sbf = 1 } | { o1[0]:sbf != 1 } = 1" 1 T)

# The zero of the formula algebra is an unrealizable formula: no program
# satisfies it on every input; a formula is one when its negation is zero,
# which over an input is not validity (validity is the one of a set of
# programs). The environment keeps i1 at 0, so the first formula is zero.
# On the input that stays 0 every program satisfies both the copier and the
# zero output or neither, so their exclusive or is zero and the two are
# equal. A formula over an input and its negation are both zero, so the
# formula is both 0 and 1, and their disjunction is 1: under this zero test
# type tau is no Boolean algebra. A zero test that asks for no trace instead
# would give each zero verdict the other way.
two_type_verdict(formula_over_an_input_no_program_satisfies_is_zero
	"sat {sometimes i1[t]:sbf = 1} != 0" 1 F)
two_type_verdict(copier_formula_equals_zero_output_formula
	"sat ${_tts_copy} = { always o1[t]:sbf = 0 }" 1 T)
two_type_verdict(input_formula_and_its_negation_are_each_zero
	"sat ({always i1[t]:sbf = 0} = 0) && ({always i1[t]:sbf = 0}' = 0)" 1 T)
two_type_verdict(input_formula_is_both_zero_and_one
	"sat ({always i1[t]:sbf = 0} = 0) && ({always i1[t]:sbf = 0} = 1)" 1 T)
two_type_verdict(two_zeros_join_to_one
	"sat ({always i1[t]:sbf = 0} = 0) && ({always i1[t]:sbf = 0}' = 0) && (({always i1[t]:sbf = 0} | {always i1[t]:sbf = 0}') = 1)" 1 T)
# The same join in a run: the constant is no 0 the join may drop, so the
# value `{sometimes i2[t] != 0}` joined to `{always i2[t] = 0}` is T, not
# the input alone (o1[0] := F). The control joins a zero constant of two
# disjuncts, which kept its answer.
add_multiline_repl_test(two_type_split-run_joins_an_input_to_a_zero_constant
	"o1\\[0\\] := T[\r\n]"
	FAIL_REGEX "o1\\[0\\] := F|rror|UNKNOWN|Assertion|Segmentation"
	STDIN "run 1 steps G (o1[t]:tau = (i1[t]:tau | {always i2[t]:sbf = 0}))\\n{sometimes i2[t]:sbf != 0}\\nq\\nq\\n"
	REQUIRES ltlsynt sbf)
add_multiline_repl_test(two_type_split-run_joins_an_input_to_a_zero_constant_of_two_disjuncts
	"o1\\[0\\] := T[\r\n]"
	FAIL_REGEX "o1\\[0\\] := F|rror|UNKNOWN|Assertion|Segmentation"
	STDIN "run 1 steps G (o1[t]:tau = (i1[t]:tau | {(always i2[t]:sbf = 0) || (always i2[t]:sbf = 1)}))\\n{sometimes i2[t]:sbf != 0}\\nq\\nq\\n"
	REQUIRES ltlsynt sbf)
# The same zero test where the clauses share no stream and the constant is
# decided one component at a time (ba-component-factoring): a component
# over an input that no program meets makes the constant zero, although a
# trace meets each clause; two components over outputs alone do not.
two_type_verdict(component_over_an_input_no_program_meets_is_zero
	"sat {(always o1[t]:sbf = 0) && (always i1[t]:sbf = 0)} = 0" 1 T)
two_type_verdict(components_over_outputs_are_nonzero
	"sat {(always o1[t]:sbf = 0) && (always o2[t]:sbf = 1)} != 0" 1 T)

# The same questions as formulas and as sets, side by side, where the two
# answers differ. (The set twins of the negation of the copier, the
# realizable intersection and the union over the first input are above.)
two_type_verdict(copier_set_differs_from_zero_output_set
	"i1:sbf := in console. sat {${_tts_copy}} = {{ always o1[t]:sbf = 0 }}" 1 F)
two_type_verdict(formula_copier_beside_eventual_nonzero_is_unrealizable
	"sat ${_tts_copy} & { always o1[t]:sbf = 0 }' != 0" 1 F)
two_type_verdict(negation_of_an_input_formula_is_zero
	"sat { always i1[t]:sbf = 0 }' != 0" 1 F)
# A conjunct with no temporal operator is its `always`, also where an
# entry point reads the term: its negation is `sometimes !ψ`.
set(_tts_negated_bare
	"{ o1[t]:sbf = i1[t]:sbf }' & { sometimes o1[t]:sbf = i1[t]:sbf }")
two_type_verdict(negated_bare_formula_is_nonzero
	"sat ${_tts_negated_bare} != 0" 1 T)

# A term of type tau is a formula of the tau algebra and no specification.
# Every command that decides, explains or runs a specification refuses it
# with one error, which says to ask `E != 0` or `E = 0`: realizable answered
# T for it, and sat and valid an unnamed "Invalid formula". A set of programs
# stays a specification of realizable and run.
set(_tts_bare "{ always o1[t]:sbf = 0 }:tau")
set(_tts_bare_refusal "term of type tau is a formula of the tau algebra, no specification to decide or run: ask whether it is realizable with sat E != 0, or unrealizable with sat E = 0")
set(_tts_bare_fail "%1: |nvalid formula|UNKNOWN|Execution step|Assertion|Segmentation")
foreach(_tts_cmd realizable unrealizable sat unsat valid unrealizable_core explain ltl)
	add_repl_test(two_type_split-bare_term_refused_by_${_tts_cmd}
		"${_tts_cmd} ${_tts_bare}" "${_tts_bare_refusal}"
		NO_TRACE FAIL_REGEX "${_tts_bare_fail}" REQUIRES sbf)
endforeach()
add_repl_test(two_type_split-bare_term_refused_by_run
	"run 2 steps ${_tts_bare}" "${_tts_bare_refusal}"
	NO_TRACE FAIL_REGEX "${_tts_bare_fail}|o1[[]0[]] :=" REQUIRES sbf)
# as the main part of a specification, with a definition beside it, and as
# a Boolean combination of constants written without their type
add_repl_test(two_type_split-bare_term_spec_root_refused
	"realizable g(x:sbf) := x = 0. { always g(o1[t]:sbf) }:tau." "${_tts_bare_refusal}"
	NO_TRACE FAIL_REGEX "${_tts_bare_fail}" REQUIRES sbf)
add_repl_test(two_type_split-combination_of_formulas_refused
	"realizable ${_tts_copy}' & { sometimes o1[t]:sbf = 1 }" "${_tts_bare_refusal}"
	NO_TRACE FAIL_REGEX "${_tts_bare_fail}" REQUIRES sbf)
add_raw_repl_test(two_type_split-bare_term_refused_by_gen
	"d=$(mktemp -d) && printf '{ always o1[t]:sbf = 0 }:tau.\\n' > \"$d/s.tau\" && ${TAU_RUN} gen \"$d/s.tau\" -o \"$d/g\" 2>&1; ls \"$d/g\" 2>&1; rm -rf \"$d\""
	"${_tts_bare_refusal}"
	FAIL_REGEX "main[.]cpp|CMakeLists|nvalid formula|Assertion|Segmentation" REQUIRES hostfs sbf)
# controls: `!= 0` and `= 0` ask the question, and realizable and run take
# the set of programs of the same formula
two_type_verdict(bare_term_realizability_is_nonzero
	"sat ${_tts_bare} != 0" 1 T)
two_type_verdict(bare_term_realizability_is_not_zero
	"sat ${_tts_bare} = 0" 1 F)
two_type_verdict(set_of_the_bare_term_is_realizable
	"realizable { ${_tts_bare} }" 1 T)
add_repl_test(two_type_split-set_of_the_bare_term_runs
	"run 2 steps { ${_tts_bare} }" "o1[[]1[]] := 0"
	NO_TRACE FAIL_REGEX "Error|UNKNOWN|Assertion|Segmentation" REQUIRES sbf)
# A run plays a block that reads an uninterpreted constant: the value of
# the constant is chosen from those the game is won for, every value here,
# so c takes its default 0, and the block is played with it.
set(_tts_block_value "always (o2[t]:tau = { G(i1[t]:sbf = <:c>:sbf) }:tau)")
set(_tts_block_value_fail "block of the specification|rror|UNKNOWN|unsat|Assertion|Segmentation")
add_repl_test(two_type_split-run_of_a_formula_plays_a_block_value
	"i1:sbf := in console. run 1 steps ${_tts_block_value}"
	"<:c>(:[a-z]+)? := 0[\r\n].*o2\\[0\\] *:= "
	NO_TRACE FAIL_REGEX "${_tts_block_value_fail}" REQUIRES ltlsynt sbf)
# the same block in a term of type tau, which is no specification
add_repl_test(two_type_split-run_of_a_tau_term_is_refused
	"i1:sbf := in console. run 1 steps { ${_tts_block_value} }:tau"
	"${_tts_bare_refusal}"
	NO_TRACE FAIL_REGEX "${_tts_bare_fail}|o2[[]0[]] *:=" REQUIRES sbf)
two_type_verdict(complement_of_an_input_set_is_every_program
	"i1:sbf := in console. sat {{ always i1[t]:sbf = 0 }}' != 0" 1 T)
two_type_verdict(negated_block_condition_of_a_formula_is_zero
	"sat <:c>:sbf = 0 && { G(i1[t]:sbf = <:c>:sbf) }' != 0" 1 F)
two_type_verdict(complemented_block_condition_of_a_set_is_not_empty
	"i1:sbf := in console. sat <:c>:sbf = 0 && {{ G(i1[t]:sbf = <:c>:sbf) }}' != 0" 1 T)
two_type_verdict(disjunction_of_formulas_can_copy_the_first_input
	"sat ({ o1[0]:sbf = 1 } | { o1[0]:sbf != 1 }) & { o1[0]:sbf = i1[0]:sbf } != 0" 1 T)
