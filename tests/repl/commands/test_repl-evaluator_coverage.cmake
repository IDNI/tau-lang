#
# Paths of the REPL evaluator that the command suites leave out: the help
# pages of the overflow directive and of explicit_valid, history references
# that name no entry or an entry the session's mode cannot use, a line that
# starts with a command word and reads as a term, substitutions refused or
# warned about, the explanation of a program-set term that reads no input,
# solve without a solution and with a type option, a run and an ltl given by
# a history reference, the refusals of unrealizable_core, and a tau input
# value typed over two lines.
#

include(add_repl_test)

# explicit_valid shows the page of explicit
add_repl_test(evaluator_coverage-help_overflow "help overflow"
	"the overflow directive selects the bitvector arithmetic.*in a session and in a specification file"
	NO_TRACE)
add_repl_test(evaluator_coverage-help_explicit_valid "help explicit_valid"
	"the explicit command prints a specification.*explicit_valid reads it as valid does"
	NO_TRACE)

# the history counts from 1, and back from the last entry
add_repl_test(evaluator_coverage-history_zero_names_no_entry
	"x = 0. normalize %0" "history location %0 does not exist" FAIL_REGEX "%2:")
add_repl_test(evaluator_coverage-history_past_the_last_names_no_entry
	"x = 0. normalize %5" "history location %5 does not exist" FAIL_REGEX "%2:")
add_repl_test(evaluator_coverage-history_before_the_first_names_no_entry
	"x = 0. normalize %-5" "history location %-5 does not exist" FAIL_REGEX "%2:")
add_repl_test(evaluator_coverage-run_names_no_entry
	"run 1 steps %3" "history is empty" FAIL_REGEX "Execution step")

# Under `overflow off` an entry whose arithmetic was typed under `overflow
# on` is refused, by the command that reads it whole as by the one that
# substitutes into it
add_repl_test(evaluator_coverage-normalize_refuses_an_entry_typed_under_overflow_on
	"x:bv[8] + y:bv[8] = 0. overflow off. normalize %1"
	"the history entry %1 holds arithmetic typed under `overflow on`" FAIL_REGEX "%2:")
add_repl_test(evaluator_coverage-subst_refuses_an_entry_typed_under_overflow_on
	"x:bv[8] + y:bv[8] = 0. overflow off. s %1 [x / z]"
	"the history entry %1 holds arithmetic typed under `overflow on`[^\n]*\nInvalid argument"
	FAIL_REGEX "%2:")

# A word that starts with a command word and goes on with no letter is a
# term, stored without the warning about a command's argument
add_repl_test(evaluator_coverage-command_word_and_complement_is_a_term
	"help'" "%1: help'" FAIL_REGEX "read as a term|Error")

# Under `overflow off` a replacement that divides is refused: the formula it
# goes into has no condition on the divisor
add_repl_test(evaluator_coverage-subst_refuses_a_dividing_replacement_under_overflow_off
	"overflow off. s x:bv[8] = 0 [x:bv[8] = 0 / y:bv[8] % z:bv[8] = 1]"
	"Substitution rejected: under overflow off a replacement may not divide" FAIL_REGEX "%1:")
# A pattern that occurs nowhere warns and leaves the input as it is; the
# constant of the input is compared with the pattern too
add_repl_test(evaluator_coverage-subst_pattern_absent_beside_a_constant
	"s x & {a}:sbf = 0 [y / z]"
	"Substitution pattern did not match anything in the input \\(value=y\\).*%1: x[{] a [}]:sbf = 0")

# ltl on a set of programs explains its compiled specification first; with
# no input read, the set is a Boolean combination of its specifications
add_repl_test(evaluator_coverage-ltl_program_set_term_without_inputs
	"ltl {{ always o1[t] = 0 }}"
	"no literal reads an input: the expression is the Boolean combination of its specifications\ncompiled specification: always o1\\[t\\]:tau = 0.*\nREALIZABLE")

# a type name the grammar knows but no algebra of the build owns
add_repl_test(evaluator_coverage-solve_names_a_type_the_build_lacks
	"solve --bool (x = 0)"
	"solve names a type this build does not have \\(value=bool\\)" FAIL_REGEX "solution")

# a history reference as the specification of run and of ltl
add_repl_test(evaluator_coverage-run_of_a_history_entry
	"disable benchmarks. G o1[t]:sbf = 0. run 1 steps %1"
	"%1: always o1\\[t\\]:sbf = 0.*Execution step: 0\no1\\[0\\] := 0")
add_repl_test(evaluator_coverage-ltl_of_a_history_entry
	"disable benchmarks. G o1[t]:sbf = 0. ltl %1"
	"%1: always o1\\[t\\]:sbf = 0.*\nREALIZABLE")

# solve: a formula without a solution, `--` read as two semantic negations,
# and a type option on a history entry, which it types or contradicts
add_repl_test(evaluator_coverage-solve_without_a_solution
	"solve x = 0 && x != 0" "\nno solution[\r\n]" FAIL_REGEX "solution: [{]")
add_repl_test(evaluator_coverage-solve_double_semantic_negation
	"solve --(x = 0)" "solve read `--` as two semantic negations of its formula"
	FAIL_REGEX "solution")
# The hint is solve's: a `--` under another command on the line, beside a
# solve, is refused as any nested semantic operator is.
add_repl_test(evaluator_coverage-double_semantic_negation_beside_a_solve_is_not_solves
	"normalize --(x = 0). solve x = 0"
	"allowed only at the top level of a specification"
	FAIL_REGEX "solve read `--`")
# The browser REPL page shows a tab as spaces.
add_repl_test(evaluator_coverage-solve_type_option_on_a_history_entry
	"x:sbf = {a}:sbf. solve --sbf %1" "solution: [{]\n[\t ]+x := [{] a [}]:sbf\n[}]")
add_repl_test(evaluator_coverage-solve_type_option_contradicted_by_a_history_entry
	"x = 0. solve --sbf %1" "solve --sbf contradicts the type tau the formula has; remove the option to keep that type"
	FAIL_REGEX "solution")

# unrealizable_core refuses what realizable refuses
add_repl_test(evaluator_coverage-core_refuses_a_position_before_step_0
	"unrealizable_core G o1[-1] = 0"
	"the stream position o1\\[-1\\]:tau is before step 0, which no run plays"
	FAIL_REGEX "realizable[\r\n]")
add_repl_test(evaluator_coverage-core_refuses_ctl_star_in_the_ltl_fragment
	"unrealizable_core A (G o1[t] = 0)"
	"CTL[*] operators [(]A/E[)] require the ctl_star fragment"
	FAIL_REGEX "realizable[\r\n]")

# a tau value typed at the console may span lines: a line that does not end
# the value waits for the next
add_multiline_repl_test(evaluator_coverage-tau_input_value_over_two_lines
	"i1\\[0\\] : tau := o2\\[t\\] = 0 &&.*o1\\[0\\] := always [(](o3\\[t\\]:tau = 0 && o2\\[t\\]:tau = 0|o2\\[t\\]:tau = 0 && o3\\[t\\]:tau = 0)[)]"
	"disable benchmarks" "i1 : tau := in console" "run 1 steps G o1[t]:tau = i1[t]"
	"o2[t] = 0 &&" "o3[t] = 0.")
