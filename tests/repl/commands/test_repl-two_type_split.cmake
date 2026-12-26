#
# One Boolean algebra for type tau. This file tested
# the split into two types, formulas of type tau and sets of programs
# (`progs`, made by braces around a closed term of type tau). There is one
# type now: a value `{ S }:tau` IS the set of programs that realize S, over
# the fixed universe of all input and output streams, and its `'`, `&`, `|`,
# `^` are the complement, intersection, union and symmetric difference of
# these sets. `= 0` is "no program", `= 1` "every program" (S valid), and
# `x = y` "the same programs". The formula connectives `!`, `&&`, `||` and
# the temporal operators stay, inside the braces. Braces around a term of
# type tau are a syntax error, and `progs` is an unknown type; both name
# `{ A }:tau` in their message.
#
# Each case below was kept, rewritten or flipped from the two-type file;
# a comment says FLIPPED where the expected answer changed, and why.
#

include(add_repl_test)

set(_tts_copy "{ always o1[t]:sbf = i1[t]:sbf }")
set(_tts_mismatch "{ sometimes o1[t]:sbf != i1[t]:sbf }")
set(_tts_set_full "{ T }:tau")
# the message of braces around a term of type tau, and of the type progs
set(_tts_braces_words "was removed: a value .[{] A [}]:tau. is already the set of programs")

# two_type_verdict(<name> <commands> <result number> <verdict>): the
# numbered result of the last command, and nothing else, is the verdict
function(two_type_verdict name cmd n verdict)
	add_repl_test(two_type_split-${name} "${cmd}" "%${n}: ${verdict}\n"
		NO_TRACE FAIL_REGEX "%${n}: [^${verdict}]|Error|UNKNOWN|Assertion|Segmentation|no specification"
		REQUIRES ltlsynt sbf)
endfunction()

# two_type_refused(<name> <command> <words of the error>)
# (a refusal prints no empty note: a line ":      0")
function(two_type_refused name cmd words)
	add_repl_test(two_type_split-${name} "${cmd}" "${words}"
		NO_TRACE FAIL_REGEX "%1: [TF]|Assertion|Segmentation|\n:[ ]+0\r?\n" REQUIRES sbf)
endfunction()

# The copier is not 0, and neither is its complement: the program that
# outputs 0 breaks it on the input 1.
two_type_verdict(copier_is_nonempty
	"sat ${_tts_copy} != 0" 1 T)
two_type_verdict(complement_of_the_copier_is_nonempty
	"sat ${_tts_copy}' != 0" 1 T)
two_type_verdict(a_value_and_its_complement_are_disjoint
	"sat ${_tts_copy} & ${_tts_copy}' = 0" 1 T)
two_type_verdict(full_set_is_one "sat ${_tts_set_full} = 1" 1 T)
two_type_verdict(empty_set_is_zero "sat { F }:tau = 0" 1 T)
two_type_verdict(full_set_is_nonempty "sat ${_tts_set_full} != 0" 1 T)
# FLIPPED from T: with no input named, a program may still set o1[0] from
# an input (the universe of programs is fixed), and is then in neither set.
two_type_verdict(union_without_inputs_is_not_every_program
	"sat { o1[0]:sbf = 0 }:tau | { o1[0]:sbf != 0 }:tau = 1" 1 F)
# the formula disjunction in one constant is valid: every program
two_type_verdict(disjunction_without_inputs_is_every_program
	"sat { o1[0]:sbf = 0 || o1[0]:sbf != 0 }:tau = 1" 1 T)

# The complement of the copier against eventual mismatch: the program that
# outputs 0 is in the complement of the copier (the input 1 breaks it) and
# not among the programs that mismatch on every input (the input 0 never
# does), so the two values differ. (negation_of_a_formula_is_syntactic said
# T for the first, reading `'` as the negation: FLIPPED.)
two_type_verdict(complement_of_copier_is_not_eventual_mismatch
	"sat ${_tts_copy}' = ${_tts_mismatch}" 1 F)
two_type_verdict(complement_of_copier_differs_from_eventual_mismatch
	"sat ${_tts_copy}' ^ ${_tts_mismatch} != 0" 1 T)
# The negation inside the braces is a formula, and its value is eventual
# mismatch: the same program tells it apart from the complement.
two_type_verdict(negation_inside_braces_is_not_the_complement
	"sat { !(always o1[t]:sbf = i1[t]:sbf) }:tau = ${_tts_copy}'" 1 F)
two_type_verdict(negation_inside_braces_is_eventual_mismatch
	"sat { !(always o1[t]:sbf = i1[t]:sbf) }:tau = ${_tts_mismatch}" 1 T)

# A union of values is not the value of a disjunction: a program in the
# union fixes its side for every input. Copying the first input is possible
# in the value of the disjunction and in neither value of the union.
# (disjunction_of_formulas_can_copy_the_first_input said T for the union:
# FLIPPED.)
set(_tts_copy_first "{ o1[0]:sbf = i1[0]:sbf }:tau")
two_type_verdict(union_cannot_copy_the_first_input
	"sat ({ o1[0]:sbf = 1 } | { o1[0]:sbf != 1 }) & ${_tts_copy_first} != 0" 1 F)
two_type_verdict(disjunction_can_copy_the_first_input
	"sat { o1[0]:sbf = 1 || o1[0]:sbf != 1 }:tau & ${_tts_copy_first} != 0" 1 T)

# Formulas inside braces are untouched: a formula in braces, and a formula
# that compares nested constants, are values.
two_type_verdict(formula_constant_is_a_value "sat {T} = 1" 1 T)
two_type_verdict(nested_comparison_is_a_formula "sat {{T} = 1}:tau = 1" 1 T)
two_type_verdict(sbf_constant_is_untouched "sat {x}:sbf != 0" 1 T)
# A typed 1 of type tau is a closed term of type tau: braces around it are
# a syntax error (they made the full set).
two_type_refused(braces_around_typed_one_are_a_syntax_error
	"sat {1:tau} = 1" "${_tts_braces_words}")

# What is printed reads back as the same value, and no answer prints `{ {`
# or the removed type name (a build with assertions prints the tree of each
# command before it: only the answer line is read).
two_type_verdict(printed_union_reads_back
	"sat ({ always o1[t]:sbf = 1 }:tau | { always o1[t]:sbf = i1[t]:sbf }:tau') = { always o1[t]:sbf = 1 }:tau | ${_tts_copy}'"
	1 T)
# The normal form may write the two values in either order.
set(_tts_one "\\{ always o1\\[t\\]:sbf = 1 \\}:tau")
set(_tts_copy_value "\\{ always o1\\[t\\]:sbf = i1\\[t\\]:sbf \\}:tau'")
add_repl_test(two_type_split-union_prints_as_values
	"normalize { always o1[t]:sbf = 1 }:tau | ${_tts_copy}'"
	"%1: \\(?(${_tts_one} \\| ${_tts_copy_value}|${_tts_copy_value} \\| ${_tts_one})\\)?\n"
	NO_TRACE FAIL_REGEX "%1:[^\n]*progs|%1:[^\n]*[{] [{]|Error|UNKNOWN|Assertion|Segmentation"
	REQUIRES ltlsynt sbf)

# Braces around a term of type tau, closed or not, are a syntax error.
two_type_refused(braces_around_a_stream_term_are_a_syntax_error
	"sat { o2[t]:tau & {T} } != 0" "${_tts_braces_words}")
two_type_refused(braces_around_a_variable_term_are_a_syntax_error
	"sat { x:tau | {T} } != 0" "${_tts_braces_words}")
two_type_refused(braces_around_a_closed_term_are_a_syntax_error
	"sat { {T} | {F}' }:tau = 1" "${_tts_braces_words}")
two_type_refused(braces_around_a_copier_are_a_syntax_error
	"sat {${_tts_copy}} != 0" "${_tts_braces_words}")

# A formula constant and the former "set" are one value now: they combine
# and compare (both were type errors whose message said to add braces).
two_type_verdict(untyped_and_typed_constants_combine
	"sat {T} & ${_tts_set_full} = 0" 1 F)
two_type_verdict(untyped_and_typed_spellings_are_one_value
	"sat ${_tts_copy} = { always o1[t]:sbf = i1[t]:sbf }:tau" 1 T)
# `progs` is no type: an unknown type, whose message names `{ A }:tau`.
two_type_refused(progs_is_an_unknown_type
	"sat ex x:progs x = ${_tts_set_full}"
	"progs is not one of.*${_tts_braces_words}")
two_type_refused(stream_declared_as_progs_is_refused
	"o9:progs := out console."
	"[Uu]nknown type|progs is not one of")
# The refused declaration leaves no stream behind: the next line runs.
add_multiline_repl_test(two_type_split-refused_progs_stream_is_not_kept
	"([Uu]nknown type|progs is not one of).*%1: T\n"
	"o9:progs := out console"
	"sat ${_tts_set_full} = 1"
	FAIL_REGEX "%1: F|Assertion|Segmentation" REQUIRES ltlsynt sbf)
two_type_refused(tuple_member_of_type_progs_is_refused
	"type P = {a:progs}. i9:P := in console"
	"[Uu]nknown type|progs is not one of")
# so is an alias of an unknown type, and a member of a member
two_type_refused(alias_of_an_unknown_type_is_refused_for_a_stream
	"type A = progs. i9:A := in console"
	"[Uu]nknown type")
two_type_refused(nested_member_of_an_unknown_type_is_refused
	"type Q = {b:progs}. type P = {a:Q}. i9:P := in console"
	"[Uu]nknown type")
# A stream of type tau holds any value of type tau, a union or a complement
# included (no variable or stream "holds a set" refusal any more). An input
# value in braces around a term is the syntax error, and the step asks
# again: the next line is i1[0].
add_multiline_repl_test(two_type_split-braces_around_a_term_as_a_tau_input_value_are_refused
	"${_tts_braces_words}.*o1[[]0[]] := T"
	NO_FAIL_REGEX STDIN "run always (o1[t]:tau = i1[t]:tau).\\n{ {T}:tau }\\nT\\n")
add_multiline_repl_test(two_type_split-tau_input_value_holds_a_union
	"o1[[]0[]] := [^\n]*always o2[[]t[]]:sbf = 0[^\n]*[|]"
	FAIL_REGEX "No variable or stream holds a set|o1[[]0[]] := T[\r\n]|rror|Assertion|Segmentation"
	STDIN "run always (o1[t]:tau = i1[t]:tau).\\n{ always o2[t]:sbf = 0 }:tau | { always o2[t]:sbf = 1 }:tau\\nq\\nq\\n"
	REQUIRES sbf)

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

# A cast of a value of type tau to tau keeps it.
two_type_verdict(cast_of_a_union_to_tau
	"sat (tau) (${_tts_set_full} | { F }:tau) != 0" 1 T)

# A term of type tau is decided as `E != 0` by realizable (and run plays it).
two_type_verdict(realizable_of_a_term
	"realizable ${_tts_copy} & { always o1[t]:sbf = 0 }:tau'" 1 T)

# The intersection of two literals with one start is their conjunction.
two_type_verdict(intersection_of_literals_is_the_conjunction
	"sat ${_tts_copy} & { always o1[t]:sbf = 0 } = { (always o1[t]:sbf = i1[t]:sbf) && (always o1[t]:sbf = 0) }" 1 T)
# FLIPPED from T (disjunction_of_formulas_is_syntactic): see
# union_without_inputs_is_not_every_program.
two_type_verdict(union_of_literals_is_no_disjunction
	"sat { o1[0]:sbf = 1 } | { o1[0]:sbf != 1 } = 1" 1 F)

# The zero is unrealizability, and with the operations of sets it is the
# zero of a Boolean algebra. The environment keeps i1 at 0 in no program,
# so `{always i1 = 0}` is 0; its complement is then 1, not 0.
# FLIPPED from T, each: the old formula reading made a value and its
# negation both 0, a value both 0 and 1, and two zeros join to 1.
two_type_verdict(formula_over_an_input_no_program_satisfies_is_zero
	"sat {sometimes i1[t]:sbf = 1} != 0" 1 F)
# the copier and the zero output are different programs (FLIPPED from T)
two_type_verdict(copier_differs_from_zero_output
	"sat ${_tts_copy} = { always o1[t]:sbf = 0 }" 1 F)
two_type_verdict(input_value_and_its_complement_are_not_both_zero
	"sat ({always i1[t]:sbf = 0} = 0) && ({always i1[t]:sbf = 0}' = 0)" 1 F)
two_type_verdict(input_value_is_not_both_zero_and_one
	"sat ({always i1[t]:sbf = 0} = 0) && ({always i1[t]:sbf = 0} = 1)" 1 F)
two_type_verdict(complement_of_a_zero_is_one
	"sat ({always i1[t]:sbf = 0} = 0) && ({always i1[t]:sbf = 0}' = 1)" 1 T)
two_type_verdict(two_zeros_join_to_zero
	"sat ({always i1[t]:sbf = 0} = 0) && ({sometimes i1[t]:sbf != 0} = 0) && (({always i1[t]:sbf = 0} | {sometimes i1[t]:sbf != 0}) = 0)" 1 T)
# The same join in a run: `{sometimes i2[t] != 0}` joined to `{always i2[t]
# = 0}` is the union of two empty sets, 0, and not T (the formula
# disjunction, which the run printed before: FLIPPED). The value is kept as
# written, a union of the two literals, and never replaced by T, F, 0 or 1.
add_multiline_repl_test(two_type_split-run_joins_an_input_to_a_zero_constant
	"o1\\[0\\] := [^\n]*[|]"
	FAIL_REGEX "o1\\[0\\] := (T|F|0|1)[\r\n]|rror|UNKNOWN|Assertion|Segmentation"
	STDIN "run 1 steps G (o1[t]:tau = (i1[t]:tau | {always i2[t]:sbf = 0}))\\n{sometimes i2[t]:sbf != 0}\\nq\\nq\\n"
	REQUIRES ltlsynt sbf)
add_multiline_repl_test(two_type_split-run_joins_an_input_to_a_zero_constant_of_two_disjuncts
	"o1\\[0\\] := [^\n]*[|]"
	FAIL_REGEX "o1\\[0\\] := (T|F|0|1)[\r\n]|rror|UNKNOWN|Assertion|Segmentation"
	STDIN "run 1 steps G (o1[t]:tau = (i1[t]:tau | {(always i2[t]:sbf = 0) || (always i2[t]:sbf = 1)}))\\n{sometimes i2[t]:sbf != 0}\\nq\\nq\\n"
	REQUIRES ltlsynt sbf)
# The zero test where the clauses share no stream and the constant is
# decided one component at a time (ba-component-factoring): a component
# over an input that no program meets makes the constant zero, although a
# trace meets each clause; two components over outputs alone do not.
two_type_verdict(component_over_an_input_no_program_meets_is_zero
	"sat {(always o1[t]:sbf = 0) && (always i1[t]:sbf = 0)} = 0" 1 T)
two_type_verdict(components_over_outputs_are_nonzero
	"sat {(always o1[t]:sbf = 0) && (always o2[t]:sbf = 1)} != 0" 1 T)

# The copier is outside the zero-output value (FLIPPED from F: the formula
# reading asked for a trace of copying that never outputs 0 again).
two_type_verdict(copier_outside_zero_output
	"sat ${_tts_copy} & { always o1[t]:sbf = 0 }' != 0" 1 T)
# The complement of an unrealizable value is every program (FLIPPED from F:
# the negation `sometimes i1 != 0` is unrealizable too).
two_type_verdict(complement_of_an_input_value_is_not_zero
	"sat { always i1[t]:sbf = 0 }' != 0" 1 T)
# A conjunct with no temporal operator is its `always`: the program that
# copies at step 0 and then outputs 0 is outside the copier and reaches
# o1 = i1 on every input.
set(_tts_complement_bare
	"{ o1[t]:sbf = i1[t]:sbf }' & { sometimes o1[t]:sbf = i1[t]:sbf }")
two_type_verdict(complemented_bare_value_meets_sometimes
	"sat ${_tts_complement_bare} != 0" 1 T)

# A term of type tau is decided by every command that decides a
# specification, as `E != 0` (realizable, sat), `E = 0` (unrealizable,
# unsat) or `E = 1` (valid); each refused it before. The value below keeps
# o1 at 0: some program does, and not every one.
set(_tts_bare "{ always o1[t]:sbf = 0 }:tau")
set(_tts_bare_fail "no specification|nvalid formula|UNKNOWN|Assertion|Segmentation")
foreach(_tts_cmd_verdict realizable:T unrealizable:F sat:T unsat:F valid:F)
	string(REPLACE ":" ";" _tts_cv "${_tts_cmd_verdict}")
	list(GET _tts_cv 0 _tts_cmd)
	list(GET _tts_cv 1 _tts_v)
	add_repl_test(two_type_split-bare_term_decided_by_${_tts_cmd}
		"${_tts_cmd} ${_tts_bare}" "%1: ${_tts_v}\n"
		NO_TRACE FAIL_REGEX "${_tts_bare_fail}|%1: [^${_tts_v}]" REQUIRES sbf)
endforeach()
add_repl_test(two_type_split-bare_term_decided_by_ltl
	"ltl ${_tts_bare}" "REALIZABLE"
	NO_TRACE FAIL_REGEX "${_tts_bare_fail}|UNREALIZABLE" REQUIRES ltlsynt sbf)
add_repl_test(two_type_split-bare_term_decided_by_explain
	"explain ${_tts_bare}" "realizable"
	NO_TRACE FAIL_REGEX "${_tts_bare_fail}|unrealizable" REQUIRES sbf)
add_repl_test(two_type_split-bare_term_decided_by_unrealizable_core
	"unrealizable_core ${_tts_bare}" "realizable"
	NO_TRACE FAIL_REGEX "${_tts_bare_fail}" REQUIRES sbf)
add_repl_test(two_type_split-bare_term_runs
	"run 2 steps ${_tts_bare}" "o1[[]1[]] := 0"
	NO_TRACE FAIL_REGEX "${_tts_bare_fail}|Error" REQUIRES sbf)
# as the main part of a specification, with a definition beside it, and as
# a Boolean combination of constants written without their type
two_type_verdict(bare_term_spec_root_is_decided
	"realizable g(x:sbf) := x = 0. { always g(o1[t]:sbf) }:tau." 1 T)
# the program that always outputs 1 is outside the copier and reaches 1
two_type_verdict(combination_of_constants_is_decided
	"realizable ${_tts_copy}' & { sometimes o1[t]:sbf = 1 }" 1 T)
add_raw_repl_test(two_type_split-bare_term_generated_by_gen
	"d=$(mktemp -d) && printf '{ always o1[t]:sbf = 0 }:tau.\\n' > \"$d/s.tau\" && ${TAU_RUN} gen \"$d/s.tau\" -o \"$d/g\" 2>&1; ls \"$d/g\" 2>&1; rm -rf \"$d\""
	"main[.]cpp"
	FAIL_REGEX "no specification|nvalid formula|Assertion|Segmentation" REQUIRES hostfs sbf)
two_type_verdict(bare_term_realizability_is_nonzero
	"sat ${_tts_bare} != 0" 1 T)
two_type_verdict(bare_term_realizability_is_not_zero
	"sat ${_tts_bare} = 0" 1 F)
# A run plays a block that reads an uninterpreted constant: the value of
# the constant is chosen from those the game is won for, every value here,
# so c takes its default 0, and the block is played with it.
set(_tts_block_value "always (o2[t]:tau = { G(i1[t]:sbf = <:c>:sbf) }:tau)")
set(_tts_block_value_fail "block of the specification|rror|UNKNOWN|unsat|Assertion|Segmentation")
add_repl_test(two_type_split-run_of_a_formula_plays_a_block_value
	"i1:sbf := in console. run 1 steps ${_tts_block_value}"
	"<:c>(:[a-z]+)? := 0[\r\n].*o2\\[0\\] *:= "
	NO_TRACE FAIL_REGEX "${_tts_block_value_fail}" REQUIRES ltlsynt sbf)
# the same block in a term of type tau, which runs as its set: c is one value
# for the whole run there too
add_repl_test(two_type_split-run_of_a_tau_term_plays_it
	"i1:sbf := in console. run 1 steps { ${_tts_block_value} }:tau"
	"<:c>(:[a-z]+)? := 0[\r\n].*o2\\[0\\] *:= "
	NO_TRACE FAIL_REGEX "${_tts_block_value_fail}|no specification|o2\\[0\\][^\r\n]*<:c>" REQUIRES ltlsynt sbf)
# the block of the set needs c = 0: the constant is chosen for it (left free, it
# lost the game, and the set was refused as not executable)
add_repl_test(two_type_split-run_of_a_tau_term_chooses_the_constant_its_block_needs
	"run 2 steps { always (o1[t]:tau & { always (i1[t]:sbf & <:c>:sbf = 0) }:tau != 0) }:tau"
	"<:c>(:[a-z]+)? := 0[\r\n].*o1\\[1\\] *:= "
	NO_TRACE FAIL_REGEX "${_tts_block_value_fail}|not executable" REQUIRES ltlsynt sbf)
two_type_verdict(complement_of_an_input_value_is_every_program
	"i1:sbf := in console. sat { always i1[t]:sbf = 0 }:tau' != 0" 1 T)
# FLIPPED from F: the complement is no negation, and no program keeps the
# input at c, so the complement is every program.
two_type_verdict(complemented_block_condition_is_not_empty
	"sat <:c>:sbf = 0 && { G(i1[t]:sbf = <:c>:sbf) }' != 0" 1 T)
