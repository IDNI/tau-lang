#
# Program-level combination of specifications. A value `{ S }:tau` is the set
# of programs that realize S, over the fixed universe of all input and output
# streams (infinitely many of each), and type tau is the one Boolean algebra
# of these sets: `|` is the union (`|||`), `&` the intersection (`&&&`), `'`
# the complement (`-`, not `{ !S }`), `^` the symmetric difference. `= 0` is
# "no program", `= 1` "every program" (S valid), `x = y` "the same programs".
# A comparison such as E != 0 asks whether a program belongs to E.
# The cases over an input were written when they needed ltlsynt on PATH; the
# direct fixpoint route decides them now (the cases "without Spot" at the end).
#
# Values of type tau form one Boolean algebra: the program-set
# braces `{ { S }:tau }` and `{{ S }}` are gone (a syntax error now, see
# test_repl-tau_one_algebra.cmake) and every set below is the plain value
# `{ S }:tau`. Because the universe of programs is fixed, a program may read
# an input that no operand names, so a union or a complement of operands
# that read no input is no longer the disjunction or the negation of their
# formulas: the cases that said so are flipped below, each with a comment.
#

include(add_repl_test)
include(add_compile_test)

set(_copy "{ always o1[t]:sbf = i1[t]:sbf }:tau")
set(_zero "{ always o1[t]:sbf = 0 }:tau")
set(_one "{ always o1[t]:sbf = 1 }:tau")
# Formerly "the formula spelling", a second reading of the same text. There is
# one reading now; the names are kept for the cases written with them.
set(_copy_tau "${_copy}")
set(_zero_tau "${_zero}")
set(_one_tau "${_one}")
# No formula below should receive the diagnostic for a bare value.
set(_no_spec "This command needs a formula")

# program_set_verdict(<name> <command> <verdict>)
function(program_set_verdict name cmd verdict)
	if(verdict STREQUAL "T")
		set(_other "F")
	else()
		set(_other "T")
	endif()
	add_repl_test(program_set-${name} "${cmd}" ": ${verdict}\n" NO_TRACE
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|: ${_other}\n|no specification"
		REQUIRES ltlsynt sbf)
endfunction()

# Is there a program in the set?
program_set_verdict(complement_of_copier_nonempty
	"realizable ${_copy}' != 0" T)
program_set_verdict(set_and_its_complement_disjoint
	"realizable ${_copy} & ${_copy}' != 0" F)
program_set_verdict(copier_outside_eventually_one
	"realizable ${_copy} & { sometimes o1[t]:sbf = 1 }:tau' != 0" T)
program_set_verdict(copying_entails_implication
	"realizable ${_copy} & { always (i1[t]:sbf = 1 -> o1[t]:sbf = 1) }:tau' != 0" F)
program_set_verdict(union_cannot_fit_both_inputs
	"realizable (${_one} | ${_zero}) & { always ((i1[t]:sbf = 1) <-> (o1[t]:sbf = 1)) }:tau != 0" F)
program_set_verdict(double_complement_is_the_set
	"realizable ${_copy}'' & ${_copy}' != 0" F)
# A comparison as the main formula of a specification.
add_repl_test(program_set-spec_root_main_term_is_decided
	"realizable ${_copy} & ${_zero}' != 0." ": T\n" NO_TRACE
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|nvalid arg"
	REQUIRES ltlsynt sbf)
# control: the same spec root over an empty set keeps its verdict
add_repl_test(program_set-spec_root_main_term_empty_set
	"realizable ${_copy} & ${_copy}' != 0." ": F\n" NO_TRACE
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|nvalid arg"
	REQUIRES ltlsynt sbf)

# The lag of a complement's hidden prediction stream starts no clause later,
# so [t = 0] holds where the clause applies: no warning that it never does
add_repl_test(program_set-complement_time_constraint_not_dead
	"realizable { always !([t = 0] && i1[t]:sbf = 1) }:tau' != 0" ": T\n" NO_TRACE
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|never holds"
	REQUIRES ltlsynt sbf)

# The complement of a literal with no lookback is broken from step 0
# whatever the other literals read
program_set_verdict(lookback_beside_complement_broken_at_step_0
	"realizable { always o1[t]:sbf = o1[t-1]:sbf }:tau & { always (i1[t]:sbf = 1 || [t > 0]) }:tau' != 0" T)
program_set_verdict(lookback_of_two_beside_complement_broken_by_step_1
	"realizable { always o1[t]:sbf = o1[t-2]:sbf }:tau & { always (i1[t]:sbf = 1 || [t > 1]) }:tau' != 0" T)
# A positive literal keeps its own start as well, where one specification
# with the same statements has one warm-up
program_set_verdict(lookback_beside_positive_literal_asked_at_step_0
	"realizable { always o1[t]:sbf = o1[t-1]:sbf }:tau & { always (i1[t]:sbf = 1 || [t > 0]) }:tau != 0" F)
# Both commands ask the same question. No program can force i1[0] = 1.
add_repl_test(program_set-one_literal_realizable_is_its_zero_test
	"realizable { (always o1[t]:sbf = o1[t-1]:sbf) && (always (i1[t]:sbf = 1 || [t > 0])) }:tau != 0. sat { (always o1[t]:sbf = o1[t-1]:sbf) && (always (i1[t]:sbf = 1 || [t > 0])) }:tau != 0"
	"%[0-9]+: F[\r\n].*%[0-9]+: F[\r\n]" NO_TRACE
	FAIL_REGEX "${_no_spec}|contradicts itself|ssert|Segmentation|Aborted"
	REQUIRES ltlsynt sbf)
# Written as a formula with the read guarded, it is decided from step 0:
# `always (i1[t] = 1 || [t > 0])` asks i1[0] = 1, which no program forces.
add_repl_test(program_set-one_formula_asked_at_step_0
	"realizable (always ([t > 0] -> o1[t]:sbf = o1[t-1]:sbf)) && (always (i1[t]:sbf = 1 || [t > 0]))"
	": F\n" NO_TRACE
	FAIL_REGEX ": T\n|not supported|contradicts itself|ssert|Segmentation|Aborted"
	REQUIRES ltlsynt sbf)
# The program chooses its past in a constant of type tau.
add_repl_test(program_set-read_ahead_realizable
	"realizable { o2[0] = 0 && always o2[t+1] = 1 }:tau != 0"
	": T\n" NO_TRACE
	FAIL_REGEX "${_no_spec}|: F\n|contradicts itself|ssert|Segmentation|Aborted")
# The formula requires 1 from step 1 on.
add_repl_test(program_set-run_of_read_ahead
	"run 2 steps always o1[t+1]:sbf = 1"
	"o1\\[1\\] := 1" NO_TRACE
	FAIL_REGEX "${_no_spec}|o1\\[1\\] := 0|contradicts itself|ssert|Segmentation|Aborted"
	REQUIRES sbf)
add_repl_test(program_set-read_back_realizable_over_finite_traces
	"set ltl-semantics finite. realizable { always ([t > 0] -> o1[t]:sbf = o1[t-1]:sbf) }:tau != 0"
	": T\n" NO_TRACE ENV TAU_LTL_SEMANTICS=finite
	FAIL_REGEX "${_no_spec}|: F\n|contradicts itself|ssert|Segmentation|Aborted"
	REQUIRES sbf)
# without the time constraint no trace has the step before step 0
add_repl_test(program_set-read_back_at_step_0_over_finite_traces
	"set ltl-semantics finite. realizable { always o1[t]:sbf = o1[t-1]:sbf }:tau != 0"
	": F\n" NO_TRACE ENV TAU_LTL_SEMANTICS=finite
	FAIL_REGEX "${_no_spec}|: T\n|contradicts itself|ssert|Segmentation|Aborted"
	REQUIRES sbf)
# The program chooses i1[-1] (and o2[-1]) before step 0.
add_repl_test(program_set-read_before_start_realizable
	"realizable { always o2[t] = 1 && i1[-1] = 1 }:tau != 0"
	": T\n" NO_TRACE
	FAIL_REGEX "${_no_spec}|: F\n|contradicts itself|ssert|Segmentation|Aborted")
add_repl_test(program_set-output_read_before_start_realizable
	"realizable { always o2[t] = o2[-1] }:tau != 0"
	": T\n" NO_TRACE
	FAIL_REGEX "${_no_spec}|: F\n|contradicts itself|ssert|Segmentation|Aborted")
# ... and no run plays that step
add_multiline_repl_test(program_set-run_of_read_before_start
	"i1\\[-1\\]:sbf is before step 0, which no run plays"
	STDIN "run 2 steps always o2[t]:sbf = 1 && i1[-1]:sbf = 1.\\n1\\n0\\nq\\n"
	FAIL_REGEX "o2\\[0\\] :=|${_no_spec}|contradicts itself|ssert|Segmentation|Aborted"
	REQUIRES sbf)
add_repl_test(program_set-read_before_start_realizable_over_finite_traces
	"set ltl-semantics finite. realizable { always o2[t]:sbf = 1 && i1[-1]:sbf = 1 }:tau != 0"
	": T\n" NO_TRACE ENV TAU_LTL_SEMANTICS=finite
	FAIL_REGEX "${_no_spec}|: F\n|contradicts itself|ssert|Segmentation|Aborted"
	REQUIRES sbf)
# A constant compared inside a formula keeps its own reading: its zero test
# reads o2[-1] as a value the system chooses, so it is not 0, and the
# formula asks only that o3 stays 1.
add_repl_test(program_set-zero_test_inside_reads_before_start
	"realizable always (o3[t]:bv[1] = 1 && {o2[-1]:bv[1] = 1}:tau != 0)"
	": T\n" NO_TRACE
	FAIL_REGEX "not decided|: F\n|contradicts itself|ssert|Segmentation|Aborted"
	REQUIRES ltlsynt bv)
# The equalities read the intersection of two plain constants over an input
# as `realizable` does, not as their one conjunction
program_set_verdict(lookback_beside_positive_literal_is_zero
	"sat { always o1[t]:sbf = o1[t-1]:sbf }:tau & { always (i1[t]:sbf = 1 || [t > 0]) }:tau = 0" T)
program_set_verdict(lookback_beside_positive_literal_not_nonzero
	"sat { always o1[t]:sbf = o1[t-1]:sbf }:tau & { always (i1[t]:sbf = 1 || [t > 0]) }:tau != 0" F)

# Without an input each operand of an intersection is asked from step 0 on too.
# A decision starts the one conjunction of the mains at its deepest lookback, step
# 1 with `always o2[t-1] = 0`. If `always o1[t] = 0` started there as well, o1[0]
# would be free: `o1[0] = 1` would have a program in the intersection, and the
# intersection would not be below its first operand.
set(_o1_zero "{ always o1[t]:sbf = 0 }:tau")
set(_o2_zero_late "{ always o2[t-1]:sbf = 0 }:tau")
set(_o2_zero "{ always o2[t]:sbf = 0 }:tau")
set(_start_fail "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|ssert|Abort|Segmentation")
add_repl_test(program_set-input_free_meet_keeps_shallower_start
	"sat (${_o1_zero} & ${_o2_zero_late} & { always o1[0]:sbf = 1 }:tau) != 0"
	": F\n" NO_TRACE FAIL_REGEX "${_start_fail}|: T[\r\n]"
	REQUIRES ltlsynt sbf)
add_repl_test(program_set-input_free_meet_below_its_operand
	"sat ((${_o1_zero} & ${_o2_zero_late}) & ${_o1_zero}') != 0"
	": F\n" NO_TRACE FAIL_REGEX "${_start_fail}|: T[\r\n]"
	REQUIRES ltlsynt sbf)
# controls: with equal starts the intersection was already below its
# operand, and whatever o2[-1] holds, the deeper operand still requires
# o2[0] = 0 at step 1: o2[0] = 1 leaves no program
add_repl_test(program_set-input_free_meet_equal_starts_below_its_operand
	"sat ((${_o1_zero} & ${_o2_zero}) & ${_o1_zero}') != 0"
	": F\n" NO_TRACE FAIL_REGEX "${_start_fail}|: T[\r\n]"
	REQUIRES ltlsynt sbf)
add_repl_test(program_set-input_free_meet_keeps_deeper_start
	"sat (${_o1_zero} & ${_o2_zero_late} & { always o2[0]:sbf = 1 }:tau) != 0"
	": F\n" NO_TRACE FAIL_REGEX "${_start_fail}|: T[\r\n]"
	REQUIRES ltlsynt sbf)
# Over finite traces every statement starts at step 0, and a trace may end
# there: o1[0] = 0 is asked of it all the same. A time constraint takes step
# 0 out of the second operand, without which it would hold no program.
set(_o2_zero_late "{ always ([t > 0] -> o2[t-1]:sbf = 0) }:tau")
add_repl_test(program_set-input_free_meet_below_its_operand_finite
	"set ltl-semantics finite . sat ((${_o1_zero} & ${_o2_zero_late}) & ${_o1_zero}') != 0"
	": F\n" NO_TRACE FAIL_REGEX "${_start_fail}|: T[\r\n]"
	REQUIRES ltlsynt sbf)
add_repl_test(program_set-input_free_meet_keeps_shallower_start_finite
	"set ltl-semantics finite . sat (${_o1_zero} & ${_o2_zero_late} & { always o1[0]:sbf = 1 }:tau) != 0"
	": F\n" NO_TRACE FAIL_REGEX "${_start_fail}|: T[\r\n]"
	REQUIRES ltlsynt sbf)
# So does the complement: the negation of the sometimes statement of the
# second literal is an always statement, asked at step 0 too.
set(_o1_zero_at_0 "sometimes (o1[t]:sbf = 0 && [t = 0])")
add_repl_test(program_set-input_free_meet_with_complement_keeps_its_start_finite
	"set ltl-semantics finite . sat ({ ${_o1_zero_at_0} && always ([t > 0] -> o2[t-1]:sbf = 1) }:tau & { ${_o1_zero_at_0} }:tau') != 0"
	": F\n" NO_TRACE FAIL_REGEX "${_start_fail}|: T[\r\n]"
	REQUIRES ltlsynt sbf)
# control: the read back asks nothing of o2[0] on a trace that ends there
add_repl_test(program_set-input_free_meet_keeps_deeper_start_finite
	"set ltl-semantics finite . sat (${_o1_zero} & ${_o2_zero_late} & { always o2[0]:sbf = 1 }:tau) != 0"
	": T\n" NO_TRACE FAIL_REGEX "${_start_fail}|: F[\r\n]"
	REQUIRES ltlsynt sbf)
# The same with an input: a set and its complement share no program on a
# trace that ends at step 0 either.
set(_i1_one_late "{ always ([t > 0] -> i1[t-1]:sbf = 1) }:tau")
set(_o2_zero_set "{ always o2[t]:sbf = 0 }:tau")
add_repl_test(program_set-meet_with_complement_over_input_finite
	"set ltl-semantics finite . sat (${_o2_zero_set} & ${_o2_zero_set}' & ${_i1_one_late}) != 0"
	": F\n" NO_TRACE FAIL_REGEX "${_start_fail}|: T[\r\n]"
	REQUIRES ltlsynt sbf)
# control: without the complement the meet has a program
add_repl_test(program_set-meet_over_input_finite
	"set ltl-semantics finite . sat (${_o2_zero_set} & ${_i1_one_late}) != 0"
	": T\n" NO_TRACE FAIL_REGEX "${_start_fail}|: F[\r\n]"
	REQUIRES ltlsynt sbf)
# A union beside them: its selector is constant from step 0 on.
add_repl_test(program_set-union_meets_its_complement_over_input_finite
	"set ltl-semantics finite . sat (({ always o1[t]:sbf = 1 }:tau | { always o1[t]:sbf = 0 }:tau) & ({ always o1[t]:sbf = 1 }:tau | { always o1[t]:sbf = 0 }:tau)' & ${_i1_one_late}) != 0"
	": F\n" NO_TRACE FAIL_REGEX "${_start_fail}|: T[\r\n]"
	REQUIRES ltlsynt sbf)
# Over infinite traces the negation of a sometimes statement keeps its start
# too, beside a literal that reads back (compiler::own_complements): it
# started at step 1 with the always part of the third literal, and a
# program with o2[0] = 0 only was in the set and in its complement.
add_repl_test(program_set-complemented_sometimes_keeps_its_start
	"sat ({ sometimes o2[t]:sbf = 0 }:tau' & { sometimes o2[t]:sbf = 0 }:tau & { always o1[t]:sbf = o1[t-1]:sbf }:tau) != 0"
	": F\n" NO_TRACE FAIL_REGEX "${_start_fail}|: T[\r\n]"
	REQUIRES ltlsynt sbf)

# The Tau BA equalities: a constant over inputs is its set of programs
program_set_verdict(copier_not_equal_to_zero
	"sat ${_copy} = ${_zero}" F)
program_set_verdict(copier_not_included_in_zero
	"sat ${_copy} & ${_zero}' = 0" F)
program_set_verdict(zero_not_included_in_copier
	"sat ${_zero} & ${_copy}' = 0" F)
program_set_verdict(copier_included_in_itself
	"sat ${_copy} & ${_copy}' = 0" T)
program_set_verdict(copier_equal_to_itself
	"sat ${_copy} = ${_copy}" T)
program_set_verdict(copier_implies_the_implication
	"sat ${_copy} & { always (i1[t]:sbf = 1 -> o1[t]:sbf = 1) }:tau' = 0" T)
program_set_verdict(complement_of_copier_is_not_everything
	"sat ${_copy}' = 1" F)

# A past operator over a future operand is rewritten away before the set is
# decided (rewrite_past_over_future): `O (G χ)` is `G χ`, so the first set is
# `(o1 = 1) W (G (i1 = 1))`. A program outside it breaks it on some input:
# o1 = 0 at step 0 does, with i1 = 0 at step 0. Its intersection with
# `always o2 = 0` holds the program with o1 = 1 and o2 = 0 forever. The last
# is a union with a nonempty set.
program_set_verdict(past_over_future_complement_nonempty
	"realizable { (o1[t]:sbf = 1) W (O (G (i1[t]:sbf = 1))) }:tau' != 0" T)
program_set_verdict(past_over_future_intersection_nonempty
	"realizable { (o1[t]:sbf = 1) W (O (G (i1[t]:sbf = 1))) }:tau & { always o2[t]:sbf = 0 }:tau != 0" T)
program_set_verdict(past_over_future_union_with_nonempty
	"realizable { (G (o1[t]:sbf = 1)) || (O (G (i1[t]:sbf = 1))) }:tau' | { always o1[t]:sbf = 0 }:tau != 0" T)

# Input-free constants: an intersection with at most one complement is
# decided as one formula (a constant program suffices), as before
add_repl_test(program_set-input_free_one_not_included_in_zero
	"sat ${_one} & ${_zero}' = 0" ": F\n" NO_TRACE REQUIRES sbf)
add_repl_test(program_set-input_free_complement_of_everything
	"sat { T. }:tau' = 0" ": T\n" NO_TRACE)
add_repl_test(program_set-input_free_complement_of_nothing
	"sat { F. }:tau' = 0" ": F\n" NO_TRACE)

# Two complements in one intersection ask for two paths, which an input
# gives and one trace has not. A complemented literal whose streams are only
# inside a session definition counts as well: the input another constant of
# the expression reads makes the intersection nonempty, as when the literals
# hold their streams. Without that input they still meet: the universe of
# programs is fixed, and a program may set o1[0] from an input no literal
# names (FLIPPED from F: that answer gave each input-free program one trace).
set(_defs_first_output
	"q1() := always (o1[t]:sbf = 1 || [t > 0]). q2() := always (o1[t]:sbf != 1 || [t > 0]).")
add_repl_test(program_set-two_complements_through_definitions_meet_an_input
	"${_defs_first_output} sat { q1() }:tau' & { q2() }:tau' & { always o2[t]:sbf = i1[t]:sbf }:tau != 0"
	": T\n" NO_TRACE
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|: F"
	REQUIRES ltlsynt sbf)
add_repl_test(program_set-two_complements_through_definitions_without_input
	"${_defs_first_output} sat { q1() }:tau' & { q2() }:tau' != 0"
	": T\n" NO_TRACE
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|: F"
	REQUIRES ltlsynt sbf)

# The operations of a tau constant follow its type: no option reads them as
# the negation and the disjunction of the specifications. Such an option
# changed only the equalities, never `realizable` or `ltl` of a term, which
# compile the term as written. It is an unknown option, in the REPL as on
# the command line, and the equality after it keeps the reading of sets of
# programs, where it answered T with the option.
add_repl_test(program_set-trace_reading_is_not_an_option
	"set ba-complement trace. sat ${_copy} = ${_zero}"
	"Unknown option \\(name=ba-complement\\).*: F\n" NO_TRACE
	FAIL_REGEX "ba-complement: |: T\n|ssert|Segmentation|Aborted"
	REQUIRES ltlsynt sbf)
add_raw_repl_test(program_set-trace_reading_flag_is_unknown
	"out=$(${TAU_RUN} --ba-complement trace -e 'get color' 2>&1); echo \"exit=$? $out\""
	"exit=[1-9][0-9]* .*Unknown option \\(name=--ba-complement\\)" NO_FAIL_REGEX)
# control: realizable of the same intersection keeps its verdict
program_set_verdict(copier_outside_zero_realizable
	"realizable ${_copy} & ${_zero}' != 0" T)

set(_copy_spec "(always o1[t]:sbf = i1[t]:sbf)")
set(_zero_spec "(always o1[t]:sbf = 0)")
# ltl reads the compiled expression; the core names the values themselves
add_repl_test(program_set-ltl_of_a_term
	"ltl ${_copy_spec} &&& -${_zero_spec}" "w_ps0_d_i1" NO_TRACE REQUIRES ltlsynt sbf)
add_repl_test(program_set-unrealizable_core_of_a_term
	"unrealizable_core ${_copy_spec} &&& -${_copy_spec}"
	"\\{ always o1\\[t\\]:sbf = i1\\[t\\]:sbf \\}:tau\n\\{ always o1\\[t\\]:sbf = i1\\[t\\]:sbf \\}:tau'" NO_TRACE
	FAIL_REGEX "^realizable|w_ps" REQUIRES ltlsynt sbf)

# A semantic operator runs the compiled expression. Hidden streams are
# solved and never printed.
add_multiline_repl_test(program_set-run_copier_outside_zero
	"o1\\[0\\] := 0\n.*o1\\[1\\] := 1\n.*o1\\[2\\] := 1\n.*o1\\[3\\] := 0"
	STDIN "run 4 steps ${_copy_spec} &&& -${_zero_spec}.\\n0\\n1\\n1\\n0\\nq\\n"
	FAIL_REGEX "w_ps[^\n]*:=|unrealizable|not executable" REQUIRES ltlsynt sbf)
add_multiline_repl_test(program_set-run_input_free_union
	"o1\\[0\\] := 1\n.*o1\\[1\\] := 1\n.*o1\\[2\\] := 1"
	STDIN "run 3 steps (always o1[t]:sbf = 1) ||| -(always o1[t]:sbf = o1[t]:sbf).\\nq\\n"
	FAIL_REGEX "w_ps[^\n]*:=|unrealizable|not executable" REQUIRES ltlsynt sbf)
add_repl_test(program_set-run_of_an_empty_set_is_refused
	"run 2 steps ${_copy_spec} &&& -${_copy_spec}" "unrealizable|not executable|unsat|empty"
	NO_TRACE NO_FAIL_REGEX REQUIRES ltlsynt sbf)
add_repl_test(program_set-ltl_names_the_hidden_streams
	"ltl ${_copy_spec} &&& -${_zero_spec}" "w_ps0_d_i1: the prediction of i1" NO_TRACE
	REQUIRES ltlsynt sbf)

# A constant reads the definitions of the specification around it, after
# its own, also in the body of another definition there. The constants are
# formulas: `!= 0` asks whether their conjunction is realizable.
add_repl_test(program_set-literal_calls_a_definition_of_its_specification
	"sat g(x:sbf) := x = 0. { always g(o1[t]:sbf) }:tau & ${_one_tau} != 0."
	"%1: F[\r\n]" REQUIRES sbf)
add_repl_test(program_set-literal_calls_a_definition_of_its_specification_nonempty
	"sat g(x:sbf) := x = 1. { always g(o1[t]:sbf) }:tau & ${_one_tau} != 0."
	"%1: T[\r\n]" REQUIRES sbf)
add_repl_test(program_set-enclosing_and_local_rules
	"sat g(x:sbf) := x = 0. { always g(o1[t]:sbf) }:tau & { g(x:sbf) := x = 1. always g(o1[t]:sbf) }:tau != 0."
	"%1: F[\r\n]" REQUIRES sbf)
add_repl_test(program_set-literal_in_a_rule_body
	"sat g(x:sbf) := x = 0. h() := { always g(o1[t]:sbf) }:tau = 0. h()."
	"%1: F[\r\n]" REQUIRES sbf)
# A definition beside a bare value still leaves no formula to play.
add_multiline_repl_test(program_set-spec_file_main_term_refused
	"without the braces"
	STDIN "p(x:sbf) := x = i1[t]:sbf.\\n{ always p(o1[t]:sbf) }:tau.\\n"
	NO_X FLAGS "-" "-q" FAIL_REGEX "Execution step|i1\\[0\\] :=|ssert|Segmentation|Aborted"
	REQUIRES sbf)

# A generated program solves the hidden streams of a set of programs and shows
# them no more than run does: main.cpp names them, and no line the program
# prints does. The echo of i1 is one of the programs that do not keep o1 at 0.
add_raw_repl_test(program_set-gen_names_the_hidden_streams
	"d=$(mktemp -d) && printf '${_copy_spec} &&& -${_zero_spec}.\\n' > \"$d/s.tau\" && ${TAU_RUN} gen \"$d/s.tau\" -o \"$d/g\" && grep w_ps \"$d/g/main.cpp\"; r=$?; rm -rf \"$d\"; exit $r"
	"[{] \"w_ps0_d_i1\", [0-9]+, nullptr [}]"
	REQUIRES hostfs ltlsynt sbf)
add_compile_same_test(program_set-program_keeps_the_hidden_streams_silent
	"${_copy_spec} &&& -${_zero_spec}."
	INPUT "0~1~X" EXPECT "o1[0] := 0~o1[1] := 1~o1[2] := X"
	KIND TABLE REQUIRES ltlsynt)

# A constant with no temporal operator is its always: the bare spelling
# combines with a complement or a union as the always spelling does.
add_repl_test(program_set-bare_literal_equality
	"sat { always o1[t]:sbf = i1[t]:sbf }:tau = { always o1[t]:sbf = 0 }:tau" ": F"
	REQUIRES ltlsynt sbf)

# Always statements that read every stream at step t are decided per group
# of the output streams they write: an intersection of the symmetric
# difference is nonempty when one group differs and every other group has
# a program. The values below differ on the group of o2 only; the group of
# o1 holds the same statement in both and needs no decision.
add_repl_test(program_set-output_groups_differ_on_one
	"sat { always (o1[t]:sbf = i1[t]:sbf && o2[t]:sbf = 0) }:tau = { always o1[t]:sbf = i1[t]:sbf && always o2[t]:sbf = 1 }:tau"
	": F" REQUIRES ltlsynt sbf)
add_repl_test(program_set-output_groups_two_spellings
	"sat { always (o1[t]:sbf = i1[t]:sbf && o2[t]:sbf = 0) }:tau = { always o2[t]:sbf = 0 && always o1[t]:sbf = i1[t]:sbf }:tau"
	": T" REQUIRES ltlsynt sbf)
# An uninterpreted constant read on two groups keeps the intersection whole:
# the program writing 0 and 1 is outside the second value whatever c is.
program_set_verdict(output_groups_shared_constant_kept_whole
	"realizable { always (o1[t]:sbf = 0 && o2[t]:sbf = 1) }:tau & { always (o1[t]:sbf = <:c>:sbf && o2[t]:sbf = <:c>:sbf) }:tau' != 0" T)
add_repl_test(program_set-bare_literal_not_included
	"sat { always o1[t]:sbf = i1[t]:sbf }:tau & { always o1[t]:sbf = 0 }:tau' = 0" ": F"
	REQUIRES ltlsynt sbf)
add_repl_test(program_set-bare_literal_not_included_either_way
	"sat { always o1[t]:sbf = 0 }:tau & { always o1[t]:sbf = i1[t]:sbf }:tau' = 0" ": F"
	REQUIRES ltlsynt sbf)
add_repl_test(program_set-bare_literal_self_inclusion
	"sat { always o1[t]:sbf = i1[t]:sbf }:tau & { always o1[t]:sbf = i1[t]:sbf }:tau' = 0" ": T"
	REQUIRES ltlsynt sbf)
add_repl_test(program_set-bare_literal_union
	"realizable { always o1[t]:sbf = i1[t]:sbf }:tau | { always o1[t]:sbf = 0 }:tau != 0" ": T"
	REQUIRES ltlsynt sbf)
# FLIPPED from T: the complement is not the negation even with no input
# named. The program that outputs 1 forever when an input it reads (i9,
# say) is 0 at step 0, and 0 forever otherwise, is outside
# `{ always o1 = 1 }` but does not reach o1 != 1 on every input sequence.
add_repl_test(program_set-bare_input_free_complement_is_not_sometimes
	"sat { always o1[t]:sbf = 1 }:tau' = { sometimes o1[t]:sbf != 1 }:tau" ": F"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|: T"
	REQUIRES ltlsynt sbf)

# sometimes has one reading, the goal reached whatever the inputs do; = 0 is
# unrealizability, and = 1 is validity: every program realizes it. The
# "formula twins" that were 1 because the formula negation is unrealizable
# are the same values now, and are not 1 (FLIPPED from T): no value is both
# 0 and 1.
add_repl_test(program_set-sometimes_over_input_is_zero
	"sat { sometimes i1[t]:sbf = 1 }:tau = 0" ": T"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|: F" REQUIRES sbf)
add_repl_test(program_set-sometimes_over_input_is_not_one
	"sat { sometimes i1[t]:sbf = 1 }:tau = 1" ": F"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|: T" REQUIRES sbf)
add_repl_test(program_set-sometimes_over_input_zero_and_one_exclude
	"sat { sometimes i1[t]:sbf = 1 }:tau = 0 && { sometimes i1[t]:sbf = 1 }:tau = 1" ": F"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|: T" REQUIRES sbf)
add_repl_test(program_set-complement_of_always_over_input_is_one
	"sat { always i1[t]:sbf = 0 }:tau' = 1" ": T"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|: F" REQUIRES sbf)
# The input alone decides whether it ever comes: no program makes sure of it.
# An output can always be made to come.
foreach(_case IN ITEMS
	"eventually_over_input_is_zero|{ F i1[t]:sbf = 1 }:tau = 0|T"
	"eventually_over_input_is_not_one|{ F i1[t]:sbf = 1 }:tau = 1|F"
	"complement_of_eventually_over_input_is_one|{ F i1[t]:sbf = 1 }:tau' = 1|T"
	"complement_of_sometimes_over_input_is_one|{ sometimes i1[t]:sbf = 1 }:tau' = 1|T"
	"eventually_over_output_is_not_zero|{ F o1[t]:sbf = 1 }:tau = 0|F")
	string(REPLACE "|" ";" _parts "${_case}")
	list(GET _parts 0 _name)
	list(GET _parts 1 _question)
	list(GET _parts 2 _verdict)
	add_repl_test(program_set-${_name} "n ${_question}" "%1: ${_verdict}\n"
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}" NO_TRACE REQUIRES sbf)
endforeach()
# the program that always outputs 0 breaks it when the input is 1
add_repl_test(program_set-one_is_validity
	"sat { always (i1[t]:sbf = 0 || o1[t]:sbf = 1) }:tau = 1" ": F"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|: T" REQUIRES sbf)
add_repl_test(program_set-one_agrees_with_valid
	"valid always (i1[t]:sbf = 0 || o1[t]:sbf = 1)" ": F"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|: T" REQUIRES sbf)
add_repl_test(program_set-unrealizable_recurrence_is_zero
	"sat { always (sometimes i1[t]:sbf = 1) }:tau = 0" ": T" REQUIRES ltlsynt sbf)

# An uninterpreted constant of a literal is a parameter of the expression: a
# constant symbol of the signature, read as in any specification and never
# quantified. The option ltl-parameters, which read it universally, is gone.
set(_masked "{ always (i1[t]:sbf & <:c> = 0) }:tau")
set(_equal_c "{ always o1[t]:sbf = <:c> }:tau")
# parameter_as_in_a_specification, parameter_read_by_the_program and
# run_with_a_parameter are controls: devel gives the same answers.
add_repl_test(program_set-parameter_as_in_a_specification
	"realizable ${_masked} != 0" "%1: T\n" NO_TRACE REQUIRES ltlsynt sbf)
add_repl_test(program_set-parameter_read_by_the_program
	"realizable ${_equal_c} != 0" "%1: T\n" NO_TRACE REQUIRES ltlsynt sbf)
program_set_verdict(parameter_shared_by_two_leaves
	"realizable ${_equal_c} & { always o1[t]:sbf != <:c> }:tau != 0" F)
# Inner c = 1 admits a program, so the set cannot be empty.
add_repl_test(program_set-parameter_constant_one_some_value
	"sat { always (o1[t]:sbf = <:c> && o1[t]:sbf = 1) }:tau = 0" "%1: F\n"
	NO_TRACE REQUIRES sbf)
add_repl_test(program_set-parameter_constant_one_fixed_value
	"sat { always (o1[t]:sbf = <:c> && o1[t]:sbf = 1) }:tau = 0 && <:c>:sbf = 1" "%1: F\n"
	NO_TRACE REQUIRES sbf)
# The description of the constant is the one line `ltl` gives it; the old
# description and the option's name fail the case.
add_repl_test(program_set-ltl_names_a_parameter
	"ltl (always (i1[t]:sbf & <:c> = 0)) &&& T" "\n *<:c>: an uninterpreted constant, kept in the literals\n"
	NO_TRACE REQUIRES ltlsynt sbf
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|one value the program chooses|ltl-parameters|<:c>: .*<:c>: ")
# The removed option is refused, and nothing is set, read or answered.
add_repl_test(program_set-parameter_option_is_unknown
	"set ltl-parameters universal" "Unknown option \\(name=ltl-parameters\\)"
	NO_TRACE FAIL_REGEX "ltl-parameters: |%[0-9]+: ")
add_repl_test(program_set-parameter_option_get_is_unknown
	"get ltl-parameters" "Unknown option \\(name=ltl-parameters\\)"
	NO_TRACE FAIL_REGEX "ltl-parameters: |%[0-9]+: ")
add_repl_test(program_set-parameter_option_flag_is_unknown
	"sat T" "Unknown option \\(name=--ltl-parameters\\)"
	FLAGS --ltl-parameters universal NO_TRACE FAIL_REGEX "%[0-9]+: ")
# A control (devel writes the same rows): a run of a literal with a
# parameter chooses its one value before step 0 and writes it at both steps,
# each once. Nothing constrains the value; the solver gives 0 today, and 1
# is accepted as well. The constant is printed with its type, <:c>:sbf, once
# the printer writes the type of a constant that is not tau, and without it
# before; both are accepted.
add_multiline_repl_test(program_set-run_with_a_parameter
	"<:c>(:sbf)? := 0\n.*Execution step: 0\n.*o1\\[0\\] := 0\n.*Execution step: 1\n.*o1\\[1\\] := 0\n|<:c>(:sbf)? := 1\n.*Execution step: 0\n.*o1\\[0\\] := 1\n.*Execution step: 1\n.*o1\\[1\\] := 1\n"
	STDIN "run 2 steps always o1[t]:sbf = <:c>.\\nq\\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|<:c>(:sbf)? := .*<:c>(:sbf)? := |w_ps[^\n]*:=|unrealizable|not executable|o1\\[[0-9]+\\] := .*o1\\[[0-9]+\\] := .*o1\\[[0-9]+\\] := |Execution step: 2"
	REQUIRES ltlsynt sbf)

# A literal reads the definitions of the session too, after its own: it is
# the formula with every call written out.
add_repl_test(program_set-literal_calls_a_session_definition
	"g(x:sbf) := x = 0. sat { always g(o1[t]:sbf) }:tau & ${_one_tau} != 0"
	"%1: F[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|plain specification|%1: T"
	REQUIRES sbf)
add_repl_test(program_set-literal_calls_a_session_definition_nonempty
	"g(x:sbf) := x = 1. sat { always g(o1[t]:sbf) }:tau & ${_one_tau} != 0"
	"%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|plain specification|%1: F"
	REQUIRES sbf)
add_repl_test(program_set-local_rule_calls_a_session_definition
	"g(x:sbf) := x = 0. sat { h(x:sbf) := g(x). always h(o1[t]:sbf) }:tau & ${_one_tau} != 0"
	"%1: F[\r\n]" REQUIRES sbf)
add_repl_test(program_set-run_calls_a_session_definition
	"g(x:sbf) := x'. run 1 steps always o1[t]:sbf = g(0:sbf)"
	"o1\\[0\\] := 1[\r\n]" REQUIRES sbf)
# The complement predicts the input that only the definition reads.
add_repl_test(program_set-complement_predicts_an_input_a_definition_reads
	"a:sbf := in console. p(x:sbf) := x = a[t]:sbf. ltl -(always p(o1[t]:sbf))"
	"w_ps0_d_a: the prediction of a" REQUIRES ltlsynt sbf)
# One conjunction is unrealizable under the first definition of p and holds
# the copier under the second: the answer follows the redefinition.
set(_copier_meets_p "sat ${_copy_tau} & { always p(o1[t]:sbf) }:tau = 0")
add_repl_test(program_set-intersection_after_a_redefinition
	"p(x:sbf) := x = 0. ${_copier_meets_p}. p(x:sbf) := x = i1[t]:sbf. ${_copier_meets_p}."
	"%1: T[\r\n].*%2: F[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN" REQUIRES ltlsynt sbf)
# The streams a definition names count as the literal's: an input only the
# definition reads keeps each literal's warm-up its own, as in
# lookback_beside_positive_literal_is_zero, and two complements over an
# output only the definitions name ask for two input sequences, as in
# sat_two_complements_grouped_first.
add_repl_test(program_set-input_only_a_definition_reads_keeps_the_warm_ups
	"p(x:sbf) := (i1[t]:sbf = x || [t > 0]). sat { always o1[t]:sbf = o1[t-1]:sbf }:tau & { always p(1:sbf) }:tau = 0"
	"%1: T[\r\n]" FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|ssert|Abort"
	REQUIRES ltlsynt sbf)
add_repl_test(program_set-declared_input_only_a_definition_reads
	"a:sbf := in console. p(x:sbf) := (a[t]:sbf = x || [t > 0]). sat { always o1[t]:sbf = o1[t-1]:sbf }:tau & { always p(1:sbf) }:tau = 0"
	"%1: T[\r\n]" FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|ssert|Abort"
	REQUIRES ltlsynt sbf)
add_repl_test(program_set-two_complements_over_definitions
	"p() := o3[0]:sbf != 0. q() := o3[0]:sbf != 1. sat ({ o3[0]:sbf = i1[0]:sbf }:tau & ({ p() }:tau' & { q() }:tau')) != 0"
	"%1: T[\r\n]" FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|ssert|Abort"
	REQUIRES ltlsynt sbf)
add_repl_test(program_set-copier_included_in_a_definition
	"p(x:sbf) := x = i1[t]:sbf. sat ${_copy} & { always p(o1[t]:sbf) }:tau' = 0"
	"%1: T[\r\n]" FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|ssert|Abort"
	REQUIRES ltlsynt sbf)
# A constant over no input is decided as one specification; the streams of
# the definitions it calls are classified there too. A local definition
# that reads an input keeps each literal's warm-up its own as a session
# one does.
add_repl_test(program_set-output_only_a_definition_names
	"p() := o1[t]:sbf = 1. sat { always p() }:tau & { always o1[t]:sbf = 0 }:tau = 0"
	"%1: T[\r\n]" FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|ssert|Abort"
	REQUIRES sbf)
add_repl_test(program_set-output_only_a_definition_names_nonempty
	"p() := o1[t]:sbf = 1. sat { always p() }:tau & { always o1[t]:sbf = 1 }:tau = 0"
	"%1: F[\r\n]" FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|ssert|Abort"
	REQUIRES sbf)
add_repl_test(program_set-complement_of_an_output_only_a_definition_names
	"p() := o1[t]:sbf = 1. sat { always p() }:tau' != 0"
	"%1: T[\r\n]" FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|ssert|Abort"
	REQUIRES sbf)
add_repl_test(program_set-input_only_a_local_definition_reads_keeps_the_warm_ups
	"sat { always o1[t]:sbf = o1[t-1]:sbf }:tau & { p(x:sbf) := (i1[t]:sbf = x || [t > 0]). always p(1:sbf) }:tau = 0"
	"%1: T[\r\n]" FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|ssert|Abort"
	REQUIRES ltlsynt sbf)
# The answer follows a redefinition too, and a definition of the session
# can call another one.
set(_p_meets_one "sat { always p(o1[t]:sbf) }:tau & ${_one_tau} != 0")
add_repl_test(program_set-realizable_after_a_redefinition
	"p(x:sbf) := x = 0. ${_p_meets_one}. p(x:sbf) := x = 1. ${_p_meets_one}."
	"%1: F[\r\n].*%2: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|plain specification"
	REQUIRES sbf)
add_repl_test(program_set-literal_calls_a_chain_of_session_definitions
	"p(x:sbf) := x = 0. q(x:sbf) := p(x). sat { always q(o1[t]:sbf) }:tau & ${_one_tau} != 0"
	"%1: F[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|plain specification"
	REQUIRES sbf)
# A stream a definition names is an input or an output by its declaration,
# whatever its name.
add_repl_test(program_set-declared_input_with_an_output_name
	"o9:sbf := in console. p(x:sbf) := x = o9[t]:sbf. sat { always o1[t]:sbf = o9[t]:sbf }:tau & { always p(o1[t]:sbf) }:tau' = 0"
	"%1: T[\r\n]" FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|ssert|Abort"
	REQUIRES ltlsynt sbf)
add_repl_test(program_set-declared_output_with_an_input_name
	"i9:sbf := out console. p(x:sbf) := i9[t]:sbf = x. sat { always p(i1[t]:sbf) }:tau != 0"
	"%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|ssert|Abort|plain specification"
	REQUIRES ltlsynt sbf)
# Control, right before this change as well: a literal over no input is
# decided as one specification, with the definition in force.
add_repl_test(program_set-input_free_literal_after_a_redefinition
	"p(x:sbf) := x = 0 && x = 1. sat { always p(o1[t]:sbf) }:tau = 0. p(x:sbf) := x = 0. sat { always p(o1[t]:sbf) }:tau = 0."
	"%1: T[\r\n].*%2: F[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN" REQUIRES sbf)

# a literal reads its definitions
program_set_verdict(literal_with_a_definition
	"realizable { g(x:sbf) := x = 0. always g(o1[t]:sbf) }:tau & ${_one} != 0" F)
# Braces around a term of type tau, typed or not, made a set of programs.
# They are a syntax error now, whose message names the value `{ A }:tau`
# (the value is that set already). The set of a negation they made is the
# complement term itself, decided as before (complement_of_copier_nonempty,
# set_and_its_complement_disjoint).
set(_brace_syntax_error "was removed: a value .[{] A [}]:tau. is already the set of programs")
set(_brace_fail "%[0-9]+: [TF]|: [TF]\n|Braces around a term of type tau make a set|ssert|Segmentation|Aborted")
add_repl_test(program_set-typed_braces_around_a_complement_are_a_syntax_error
	"realizable { ${_copy_tau}' }:tau"
	"${_brace_syntax_error}" NO_TRACE FAIL_REGEX "${_brace_fail}" REQUIRES sbf)
add_repl_test(program_set-typed_braces_around_a_union_are_a_syntax_error
	"normalize { ${_copy_tau} | ${_one_tau} }:tau"
	"${_brace_syntax_error}" NO_TRACE FAIL_REGEX "${_brace_fail}" REQUIRES sbf)
add_repl_test(program_set-untyped_braces_around_a_complement_are_a_syntax_error
	"realizable { ${_copy_tau}' }"
	"${_brace_syntax_error}" NO_TRACE FAIL_REGEX "${_brace_fail}" REQUIRES sbf)
add_repl_test(program_set-untyped_braces_around_an_intersection_are_a_syntax_error
	"sat { ${_copy_tau} & ${_copy_tau}' } != 0"
	"${_brace_syntax_error}" NO_TRACE FAIL_REGEX "${_brace_fail}" REQUIRES sbf)
# The complement of a value over no input is no negation (the universe of
# programs is fixed, and a program may read an input the value does not
# name), so it prints as the complement and reads back as it. FLIPPED: the
# same text printed the negation `{ F o1[t]:sbf != 0 }:tau` before.
add_repl_test(program_set-normalize_of_a_complement_over_no_input
	"normalize ${_zero_tau}'"
	": [{] always o1[[]t[]]:sbf = 0 [}]:tau'\n"
	NO_TRACE FAIL_REGEX "UNKNOWN|Error|o1\\[t\\]:sbf != 0|[{] [{]"
	REQUIRES ltlsynt sbf)
program_set_verdict(printed_complement_over_no_input_holds_the_copier
	"realizable ${_zero_tau}' & ${_copy_tau} != 0" T)
# The negation is still a formula: inside the braces it is another value,
# with fewer programs than the complement (the program above that reads i1
# is in the complement and not in the negation, which asks o1 != 0 to come
# on every input sequence).
program_set_verdict(negation_inside_the_braces_is_not_the_complement
	"sat ${_zero_tau}' = { sometimes o1[t]:sbf != 0 }:tau" F)
# control: the complement of a valid value is 0 (no program is outside it),
# and prints as 0
add_repl_test(program_set-normalize_of_an_empty_complement_over_no_input
	"normalize { always o1[t]:sbf = o1[t]:sbf }:tau'" ": (0|\\{ F \\}:tau)\n"
	NO_TRACE FAIL_REGEX "UNKNOWN|Error|: [^\n]*:tau'" REQUIRES ltlsynt sbf)
# A term with a variable is no closed value: `realizable` still refuses it
# (it names the variable), and gives no verdict.
add_repl_test(program_set-variable_is_refused
	"realizable x:tau | ${_copy_tau}'"
	"x is no tau constant: a set of programs is built of constants such as"
	NO_TRACE FAIL_REGEX "%[0-9]+: [TF]|: [TF]\n|ssert|Segmentation|Aborted" REQUIRES sbf)
# A literal that compares a stream with a constant of type tau, a
# quotation inside the quotation, reads the constant as a closed value, as
# a specification does: the set is decided, neither refused nor UNKNOWN.
# No program makes an input equal the constant, so the set of
# `always i1[t] = {...}` is empty and its complement holds every program;
# the set of `always o1[t] = {...}` has a program and misses another. The
# zero test, the `= 1` test and realizability give these verdicts, with or
# without a complement.
set(_nested_in "{ always i1[t] = { always o2[t] = 0 }:tau }:tau")
set(_nested_out "{ always o1[t] = { always o2[t] = 0 }:tau }:tau")
add_repl_test(program_set-literal_comparing_a_stream_with_a_tau_constant_is_decided
	"realizable ${_nested_out} != 0" ": T\n" NO_TRACE
	FAIL_REGEX "UNKNOWN|Error|holds a constant|: F\n")
add_repl_test(program_set-nested_tau_constant_realizable_over_an_input
	"realizable ${_nested_in} != 0" ": F\n" NO_TRACE
	FAIL_REGEX "UNKNOWN|Error|holds a constant|: T\n" REQUIRES ltlsynt)
add_repl_test(program_set-nested_tau_constant_in_a_comparison_is_decided
	"sat ${_nested_in}' != 0" ": T\n" NO_TRACE
	FAIL_REGEX "UNKNOWN|Error|holds a constant|: F\n" REQUIRES ltlsynt)
add_repl_test(program_set-nested_tau_constant_sat_of_a_complement
	"sat ${_nested_out}' != 0" ": T\n" NO_TRACE
	FAIL_REGEX "UNKNOWN|Error|holds a constant|: F\n")
add_repl_test(program_set-nested_tau_constant_sat
	"sat ${_nested_out} != 0" ": T\n" NO_TRACE
	FAIL_REGEX "UNKNOWN|Error|holds a constant|: F\n")
add_repl_test(program_set-nested_tau_constant_valid_over_an_input
	"valid ${_nested_in} != 0" ": F\n" NO_TRACE
	FAIL_REGEX "UNKNOWN|Error|holds a constant|: T\n" REQUIRES ltlsynt)
add_repl_test(program_set-nested_tau_constant_equal_to_one
	"sat ${_nested_in} = 1" ": F\n" NO_TRACE
	FAIL_REGEX "UNKNOWN|Error|holds a constant|: T\n" REQUIRES ltlsynt)
add_repl_test(program_set-nested_tau_constant_realizable_complement
	"realizable ${_nested_in}' != 0" ": T\n" NO_TRACE
	FAIL_REGEX "UNKNOWN|Error|holds a constant|: F\n" REQUIRES ltlsynt)
# control: a comparison of tau constants decided as the literal is read
# leaves no constant in it, and its set keeps its verdicts
set(_decided_literal "{ { always o1[t] = 0 }:tau = 0 }:tau")
add_repl_test(program_set-literal_comparison_of_tau_constants_sat_complement
	"sat ${_decided_literal}' != 0" ": T\n" NO_TRACE)
add_repl_test(program_set-literal_comparison_of_tau_constants_valid_complement
	"valid ${_decided_literal}' = 1" ": T\n" NO_TRACE)
add_repl_test(program_set-literal_comparison_of_tau_constants_sat
	"sat ${_decided_literal} != 0" ": F\n" NO_TRACE)
add_repl_test(program_set-literal_comparison_of_tau_constants_complemented
	"realizable { { always o1[t] = 0 }:tau = 0 }:tau' != 0" ": T\n" NO_TRACE)
add_repl_test(program_set-ltl_names_the_selector_of_a_union
	"ltl ${_copy_spec} ||| -${_zero_spec}"
	"w_ps0_b: the selector of a union, constant from before step 0" NO_TRACE
	REQUIRES ltlsynt sbf)

# The programs for which some input sequence reaches χ are the complement
# `{ always !χ }:tau'`: the table of `sometimes` over inputs, decided by sat
set(_copier "{ always o1[t]:sbf = i1[t]:sbf }:tau")
program_set_verdict(sat_no_program_keeps_an_input
	"sat { always i1[t]:sbf != 1 }:tau != 0" F)
program_set_verdict(sat_some_input_sequence_reaches_one
	"sat { always i1[t]:sbf != 1 }:tau' != 0" T)
program_set_verdict(sat_copier_reaches_input_one
	"sat (${_copier} & { always i1[t]:sbf != 1 }:tau') != 0" T)
program_set_verdict(sat_copier_reaches_output_one
	"sat (${_copier} & { always o1[t]:sbf != 1 }:tau') != 0" T)
program_set_verdict(sat_copier_reaches_both_one
	"sat (${_copier} & { always !(i1[t]:sbf = 1 && o1[t]:sbf = 1) }:tau') != 0" T)
program_set_verdict(sat_copier_and_its_complement
	"sat (${_copier} & ${_copier}') != 0" F)
program_set_verdict(sat_copier_meets_second_input
	"sat (${_copier} & { always i2[t]:sbf != o1[t]:sbf }:tau') != 0" T)

# Two complements ask for two input sequences, one each: the copier of the
# first input outputs 0 on one and 1 on another, however the term is
# grouped. Without an input named they still meet (FLIPPED from F): the
# universe of programs is fixed, and a program may set o3[0] from an input
# no constant names.
# The streams keep their default type, tau.
set(_first_copier "{ o3[0] = i1[0] }:tau")
set(_not_zero "{ o3[0] != 0 }:tau'")
set(_not_one "{ o3[0] != 1 }:tau'")
program_set_verdict(sat_two_complements_two_paths
	"sat (${_first_copier} & ${_not_zero} & ${_not_one}) != 0" T)
program_set_verdict(sat_two_complements_grouped_first
	"sat (${_first_copier} & (${_not_zero} & ${_not_one})) != 0" T)
program_set_verdict(sat_two_complements_grouped_last
	"sat ((${_not_zero} & ${_not_one}) & ${_first_copier}) != 0" T)
program_set_verdict(sat_two_complements_without_input
	"sat (${_not_zero} & ${_not_one}) != 0" T)
program_set_verdict(sat_two_complements_kept_first_input
	"sat ({ always (([t > 0] -> o3[t]:sbf = o3[t-1]:sbf) && o3[0]:sbf = i1[0]:sbf) }:tau & { always o3[t]:sbf != 0 }:tau' & { always o3[t]:sbf != 1 }:tau') != 0" T)
# Without the constraint o3[0] is also o3[-1], which is chosen before the
# first input: no program makes it equal to that input as well.
program_set_verdict(sat_two_complements_first_input_known_before_it
	"sat ({ always (o3[t]:sbf = o3[t-1]:sbf && o3[0]:sbf = i1[0]:sbf) }:tau & { always o3[t]:sbf != 0 }:tau' & { always o3[t]:sbf != 1 }:tau') != 0" F)

# Meet distributes over join, and join over meet, when one operand reads an
# input: (A | B) & C is (A & C) | (B & C). An audit once found the first law
# false for these three constants; the dual of the two-complements cases
# above was the only one pinned.
set(_dist_a "{ o1[0] = 0 }:tau")
set(_dist_b "{ o1[0] != 0 }:tau")
set(_dist_c "{ o1[0] = i1[0] }:tau")
set(_dist_fail "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|ssertion|Aborted|Segmentation|: F[\r\n]")
add_repl_test(program_set-meet_distributes_over_join
	"valid ((${_dist_a} | ${_dist_b}) & ${_dist_c}) = ((${_dist_a} & ${_dist_c}) | (${_dist_b} & ${_dist_c}))"
	": T[\r\n]" NO_TRACE FAIL_REGEX "${_dist_fail}" REQUIRES ltlsynt)
add_repl_test(program_set-join_distributes_over_meet
	"valid ((${_dist_a} & ${_dist_b}) | ${_dist_c}) = ((${_dist_a} | ${_dist_c}) & (${_dist_b} | ${_dist_c}))"
	": T[\r\n]" NO_TRACE FAIL_REGEX "${_dist_fail}" REQUIRES ltlsynt)

# The data game can choose c = 1 and d = 0 and keep o2 at 0.
# The second disjunct therefore gives this block a program.
add_repl_test(program_set-uconst_block_decided_by_data_game
	"valid {always (i1[t]:bv[1] = 0) || always (o2[t]:bv[1] = <:d>:bv[1] && <:c>:bv[1] != <:d>:bv[1])}:tau = 0"
	"%1: F[\r\n]" FLAGS -c false -B false NO_TRACE
	FAIL_REGEX "not supported yet|UNKNOWN|Error|Assertion|Segmentation|Aborted"
	REQUIRES ltlsynt bv)
# Control: the same block without the constants has a verdict.
add_repl_test(program_set-uconst_refusal_control_without_constant
	"valid {always (i1[t]:bv[1] = 0) || always (o2[t]:bv[1] = o2[-1]:bv[1])}:tau = 0"
	"%1: F[\r\n]" NO_TRACE
	FAIL_REGEX "not supported yet|UNKNOWN|Error|Assertion|Segmentation|Aborted"
	REQUIRES ltlsynt bv)

# An element that calls a session definition reading an input is decided with
# the definition as it is now: neither the emptiness of its term (is_zero ->
# term_is_zero) nor the validity of its units (is_one -> factored_tau_valid)
# is kept by the tree across a redefinition. The intersection of sets
# carries a term, so the query reaches term_is_zero. p is empty first (no
# program fixes an input), then not (o1 = x covers it, and o1 = 0 is in the
# other operand).
add_multiline_repl_test(program_set-emptiness_after_a_redefinition
	"%[0-9]+: T[\r\n].*%[0-9]+: F[\r\n]"
	STDIN "p(x:sbf) := G(i1[t]:sbf = x).\\nsat { p(0:sbf) }:tau & { always o1[t]:sbf = 0 }:tau = 0\\np(x:sbf) := G(i1[t]:sbf = x || o1[t]:sbf = x).\\nsat { p(0:sbf) }:tau & { always o1[t]:sbf = 0 }:tau = 0\\nq\\n"
	FAIL_REGEX "rror|Assert|Abort" REQUIRES ltlsynt sbf)
# control: the second definition alone, in a fresh session, gives that F
add_multiline_repl_test(program_set-emptiness_definition_fresh_session
	"%[0-9]+: F[\r\n]"
	STDIN "p(x:sbf) := G(i1[t]:sbf = x || o1[t]:sbf = x).\\nsat { p(0:sbf) }:tau & { always o1[t]:sbf = 0 }:tau = 0\\nq\\n"
	FAIL_REGEX "%[0-9]+: T|rror|Assert|Abort" REQUIRES ltlsynt sbf)
# Two always units over a definition: the element holds every program when
# each unit is valid, decided by factored_tau_valid unit by unit. g is not
# valid first (x = 0), then valid (x = x); the verdict of the unit `always
# g(o1[t])` is not kept across the redefinition: F, then T.
add_multiline_repl_test(program_set-unit_validity_after_a_redefinition
	"%[0-9]+: F[\r\n].*%[0-9]+: T[\r\n]"
	STDIN "g(x:sbf) := x = 0.\\nh(x:sbf) := x = x.\\nsat { always g(o1[t]:sbf) && always h(o2[t]:sbf) }:tau = 1\\ng(x:sbf) := x = x.\\nsat { always g(o1[t]:sbf) && always h(o2[t]:sbf) }:tau = 1\\nq\\n"
	FAIL_REGEX "rror|Assert|Abort" REQUIRES sbf)
# control: the second definition alone, in a fresh session, gives that T
add_multiline_repl_test(program_set-unit_validity_definition_fresh_session
	"%[0-9]+: T[\r\n]"
	STDIN "g(x:sbf) := x = x.\\nh(x:sbf) := x = x.\\nsat { always g(o1[t]:sbf) && always h(o2[t]:sbf) }:tau = 1\\nq\\n"
	FAIL_REGEX "%[0-9]+: F|rror|Assert|Abort" REQUIRES sbf)

# A chain of ^ is decided in the time of its distinct literals, not of its
# length: each operand is held once, and one membership bit is chosen for each
# distinct literal. The chain below has 14 terms over three sets; the copier
# and the zero program occur an odd number of times and the one program an even
# number, so the chain is the symmetric difference of the first two, which
# share no program: T. Held twice at each level, its 2^14 occurrences would
# not be compiled in the time of the case.
set(_chain "${_copy}")
foreach(_i RANGE 1 13)
	math(EXPR _k "${_i} % 3")
	if(_k EQUAL 0)
		set(_next "${_copy}")
	elseif(_k EQUAL 1)
		set(_next "${_zero}")
	else()
		set(_next "${_one}")
	endif()
	string(APPEND _chain " ^ ${_next}")
endforeach()
add_repl_test(program_set-symmetric_difference_chain_is_linear
	"realizable ${_chain} != 0" ": T\n" NO_TRACE
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|: F|limit" TIMEOUT 300
	REQUIRES ltlsynt sbf)
# Appending one copy and one zero leaves every multiplicity even. The
# full input signature still belongs to both the empty set and its complement.
set(_even_chain "(${_chain} ^ ${_copy} ^ ${_zero})")
program_set_verdict(symmetric_difference_chain_cancels
	"realizable ${_even_chain} != 0" F)
program_set_verdict(symmetric_difference_chain_complement
	"realizable ${_even_chain}' != 0" T)
# A copy outside the symmetric difference is a separate operand.
program_set_verdict(symmetric_difference_chain_in_intersection
	"realizable ${_even_chain} & ${_copy} != 0" F)
program_set_verdict(symmetric_difference_chain_in_union
	"realizable ${_even_chain} | ${_copy} != 0" T)
program_set_verdict(symmetric_difference_chain_keep_other_operand
	"realizable ${_zero} & (${_chain}) != 0" T)
# The chain is copy ^ zero. Substitution must keep its assumptions.
program_set_verdict(symmetric_difference_chain_negative_factor
	"realizable (${_chain} ^ ${_zero}) & ${_copy}' != 0" F)
program_set_verdict(symmetric_difference_chain_both_factors
	"realizable ${_copy} & (${_chain}) & ${_zero}' != 0" T)
program_set_verdict(symmetric_difference_chain_contradictory_factors
	"realizable ${_copy} & (${_chain}) & ${_copy}' != 0" F)
program_set_verdict(symmetric_difference_chain_union_no_facts
	"realizable (${_zero} | ${_copy}) & (${_chain}) != 0" T)
# controls: the symmetric difference of a set with itself is empty, and with
# a set that shares no program with it is not
program_set_verdict(symmetric_difference_of_a_set_with_itself
	"realizable ${_copy} ^ ${_copy} != 0" F)
program_set_verdict(symmetric_difference_of_disjoint_sets
	"realizable ${_copy} ^ ${_zero} != 0" T)
# A symmetric difference over inputs is decided as the intersections of
# `(a & b') | (a' & b)`, each alone, as a union is. `(copy | zero) ^ copy` is
# `zero & copy'`, and the program that always outputs 0 is in it: T.
# Compiled whole, the membership bits of both literals in both polarities
# made one game that gave no verdict in a minute.
add_repl_test(program_set-symmetric_difference_with_a_union_operand
	"sat (${_copy} | ${_zero}) ^ ${_copy} != 0" ": T\n" NO_TRACE
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|: F|limit" TIMEOUT 30
	REQUIRES ltlsynt sbf)
# control: the same set written as an intersection keeps its T
add_repl_test(program_set-intersection_equal_to_that_symmetric_difference
	"sat (${_copy} | ${_zero}) & ${_copy}' != 0" ": T\n" NO_TRACE
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|: F|limit" TIMEOUT 30
	REQUIRES ltlsynt sbf)

# A union is decided by the intersections of its normal form, each alone:
# T at the first nonempty one, F when each is empty. Two gates read the
# action i_a (1 approves, 2 disburses) and define the decision o_ok; the
# second reads two steps back. G forbids two allowed disbursements in a row.
# Each gate determines o_ok, so each set holds one program: the first's keeps
# G and the second's does not.
# The actions are the numbers {1}:bv[2] and {2}:bv[2] (a bare 1 is all ones
# and a bare 2 does not parse), and each statement starts at step 0, so the
# reads back are guarded by [t > k] and steps 0 and 1 are fixed apart.
set(_gate1 "{ (always ([t > 0] -> (o_ok[t]:bv[1] = 1 <-> (i_a[t]:bv[2] = {2}:bv[2] -> i_a[t-1]:bv[2] = {1}:bv[2])))) && (always (o_ok[0]:bv[1] = 1 <-> i_a[0]:bv[2] != {2}:bv[2])) }:tau")
set(_gate2 "{ (always ([t > 1] -> (o_ok[t]:bv[1] = 1 <-> (i_a[t]:bv[2] = {2}:bv[2] -> (i_a[t-1]:bv[2] = {1}:bv[2] || i_a[t-2]:bv[2] = {1}:bv[2]))))) && (always (o_ok[0]:bv[1] = 1 <-> i_a[0]:bv[2] != {2}:bv[2])) && (always (o_ok[1]:bv[1] = 1 <-> (i_a[1]:bv[2] = {2}:bv[2] -> i_a[0]:bv[2] = {1}:bv[2]))) }:tau")
set(_no_two_disbursements "{ always ([t > 0] -> !((o_ok[t]:bv[1] = 1 && i_a[t]:bv[2] = {2}:bv[2]) && (o_ok[t-1]:bv[1] = 1 && i_a[t-1]:bv[2] = {2}:bv[2]))) }:tau")
set(_gates_fail "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|%[0-9]+: ")
add_repl_test(program_set-union_of_two_gates_with_lookbacks_nonempty
	"realizable (${_gate1} | ${_gate2}) & ${_no_two_disbursements} != 0"
	"%[0-9]+: T\n" NO_TRACE FAIL_REGEX "${_gates_fail}F" TIMEOUT 60
	REQUIRES ltlsynt bv)
# every intersection empty: the second gate, and the gate that allows every
# disbursement, each break G on some input
add_repl_test(program_set-union_of_two_gates_every_intersection_empty
	"realizable (${_gate2} | { always o_ok[t]:bv[1] = 1 }:tau) & ${_no_two_disbursements} != 0"
	"%[0-9]+: F\n" NO_TRACE FAIL_REGEX "${_gates_fail}T" TIMEOUT 60
	REQUIRES ltlsynt bv)
# The complement of an intersection is the union of the complements: the
# first gate's program is outside the set of the second gate and G. Read as
# the intersection of the complements it would be empty.
add_repl_test(program_set-complement_of_intersection_is_a_union
	"realizable (${_gate2} & ${_no_two_disbursements})' & ${_gate1} != 0"
	"%[0-9]+: T\n" NO_TRACE FAIL_REGEX "${_gates_fail}F" TIMEOUT 60
	REQUIRES ltlsynt bv)
# Each intersection is decided over the inputs of the whole union: there the
# copier's input i1 lets o1[0] break one complement on each input path, so
# the first intersection is nonempty, while alone it reads no input and is
# empty (sat_two_complements_without_input).
add_repl_test(program_set-union_part_decided_over_inputs_of_the_whole
	"realizable ({ o1[0]:sbf = 0 }:tau' & { o1[0]:sbf = 1 }:tau') | (${_copy} & ${_copy}') != 0"
	"%[0-9]+: T\n" NO_TRACE FAIL_REGEX "${_gates_fail}F" TIMEOUT 60
	REQUIRES ltlsynt sbf)
# The operands in the other order give the same T, and a union both of
# whose intersections are empty, the second gate with G and the second
# gate's complement with the second gate, gives F
# (program-set-max-disjuncts bounds the intersections decided alone).
add_repl_test(program_set-union_of_gates_second_first
	"realizable (${_gate2} | ${_gate1}) & ${_no_two_disbursements} != 0"
	"%[0-9]+: T\n" NO_TRACE FAIL_REGEX "${_gates_fail}F" TIMEOUT 60
	REQUIRES ltlsynt bv)
add_repl_test(program_set-union_of_two_empty_intersections
	"realizable (${_gate2} | ${_gate2}') & ${_no_two_disbursements} & ${_gate2} != 0"
	"%[0-9]+: F\n" NO_TRACE FAIL_REGEX "${_gates_fail}T" TIMEOUT 60
	REQUIRES ltlsynt bv)
# control: one intersection keeps its route and its answer
add_repl_test(program_set-gate_with_no_two_disbursements_nonempty
	"realizable ${_gate1} & ${_no_two_disbursements} != 0"
	"%[0-9]+: T\n" NO_TRACE FAIL_REGEX "${_gates_fail}F" TIMEOUT 60
	REQUIRES ltlsynt bv)
# `{ A }:tau | { B }:tau` is the union of the sets (`{ A ||| B }`), not the
# formula `{ A || B }`: decided as union_cannot_fit_both_inputs (it was
# refused as a formula of the tau algebra). With `||` inside the braces the
# program may pick the side after reading the input: over bv[1] the
# disjunction at step 0 is valid and the copier of step 0 realizes it (T),
# while it is in neither set of the union (F).
add_repl_test(program_set-union_of_values_is_the_union_of_sets
	"realizable ({ always o1[t]:sbf = 1 }:tau | { always o1[t]:sbf = 0 }:tau) & { always o1[t]:sbf = i1[t]:sbf }:tau != 0"
	"%[0-9]+: F\n" NO_TRACE FAIL_REGEX "%[0-9]+: T|no specification|UNKNOWN" REQUIRES ltlsynt sbf)
add_repl_test(program_set-union_of_values_at_step_0_misses_the_copier
	"realizable ({ o1[0]:bv[1] = 1 }:tau | { o1[0]:bv[1] = 0 }:tau) & { o1[0]:bv[1] = i1[0]:bv[1] }:tau != 0"
	"%[0-9]+: F\n" NO_TRACE FAIL_REGEX "%[0-9]+: T|no specification|UNKNOWN" REQUIRES ltlsynt bv)
add_repl_test(program_set-disjunction_inside_the_braces_holds_the_copier
	"realizable { o1[0]:bv[1] = 1 || o1[0]:bv[1] = 0 }:tau & { o1[0]:bv[1] = i1[0]:bv[1] }:tau != 0"
	"%[0-9]+: T\n" NO_TRACE FAIL_REGEX "%[0-9]+: F|no specification|UNKNOWN" REQUIRES ltlsynt bv)

# The universe of programs is fixed: every program may read any input
# stream, named or declared or not. So whether a stream was named by an
# earlier command or declared (before, after, on the same line, after a
# reset, or by a refused declaration) no longer changes a set: a program can
# make o1[0] follow some input, and the two complements below always meet.
# FLIPPED from F in named_stream_is_not_declared,
# later_declaration_reaches_no_earlier_command and
# refused_declaration_declares_nothing (they gave a program that reads no
# declared input one trace).
set(_ps_meet "{ o1[0]:sbf = 1 }:tau' & { o1[0]:sbf != 1 }:tau'")
add_repl_test(program_set-named_stream_changes_nothing
	"realizable always o1[t]:sbf = i5[t]:sbf. realizable ${_ps_meet} != 0"
	"%[0-9]+: T\n.*%[0-9]+: T\n" FAIL_REGEX "%[0-9]+: F\n" NO_TRACE REQUIRES ltlsynt sbf)
add_repl_test(program_set-complements_meet_with_no_input_named
	"realizable ${_ps_meet} != 0"
	"%[0-9]+: T\n" FAIL_REGEX "%[0-9]+: F" NO_TRACE REQUIRES ltlsynt sbf)
add_repl_test(program_set-declared_input_lets_both_complements_meet
	"i9 : sbf := in console. realizable ${_ps_meet} != 0"
	"%[0-9]+: T\n" FAIL_REGEX "%[0-9]+: F" NO_TRACE REQUIRES ltlsynt sbf)
add_repl_test(program_set-later_declaration_changes_nothing
	"realizable ${_ps_meet} != 0. i9 : sbf := in console"
	"%[0-9]+: T\n" FAIL_REGEX "%[0-9]+: F" NO_TRACE REQUIRES ltlsynt sbf)
add_repl_test(program_set-declaration_after_a_reset_on_the_line_holds
	"reset. i9 : sbf := in console. realizable ${_ps_meet} != 0"
	"%[0-9]+: T\n" FAIL_REGEX "%[0-9]+: F" NO_TRACE REQUIRES ltlsynt sbf)
add_repl_test(program_set-refused_declaration_changes_nothing
	"w_9 : sbf := in console. realizable ${_ps_meet} != 0"
	"%[0-9]+: T\n" FAIL_REGEX "%[0-9]+: F" NO_TRACE REQUIRES ltlsynt sbf)
add_repl_test(program_set-declaration_inside_the_specification_of_its_command
	"realizable i9 : sbf := in console. ${_ps_meet} != 0"
	"%[0-9]+: T\n" FAIL_REGEX "%[0-9]+: F" NO_TRACE REQUIRES ltlsynt sbf)
# Nor does it cost anything: a question about a set is asked over the inputs
# its operands read. With twelve wide streams declared that nothing reads, a
# complement predicted each of them, and the first question took 28 seconds in
# place of 0.3. The second one asks the first: a solution is checked by the
# difference of two sets. `run` asks it of every update.
set(_ps_unread "")
foreach(_k RANGE 21 32)
	string(APPEND _ps_unread "i${_k} : bv[384] := in console. ")
endforeach()
set(_ps_wide_rule "{ always ((i12[t]:bv[384] = {5}:bv[384]) ? o5[t]:bv[24] = {7}:bv[24] : o5[t]:bv[24] = {0}:bv[24]) }:tau")
add_repl_test(program_set-unread_declared_inputs_cost_nothing
	"${_ps_unread}valid (${_ps_wide_rule} ^ { always o6[t]:bv[24] = {7}:bv[24] }:tau) = 0"
	"%[0-9]+: F\n" NO_TRACE FLAGS --time-limit 10
	FAIL_REGEX "%[0-9]+: T|limit reached|UNKNOWN" TIMEOUT 120 REQUIRES ltlsynt bv)
add_repl_test(program_set-solve_beside_unread_declared_inputs
	"${_ps_unread}solve x:tau = ${_ps_wide_rule}"
	"x := " NO_TRACE FLAGS --time-limit 10
	FAIL_REGEX "limit reached|UNKNOWN|no solution" TIMEOUT 120
	REQUIRES ltlsynt bv)
# Control: an input that an operand reads is predicted, whether declared or
# not. The copier of i21 is outside the programs that keep o6 at 0, and inside
# those that copy it.
add_repl_test(program_set-a_declared_input_an_operand_reads_counts
	"i21 : bv[8] := in console. valid ({ always o6[t]:bv[8] = i21[t]:bv[8] }:tau & { always o6[t]:bv[8] = {0}:bv[8] }:tau') = 0. valid ({ always o6[t]:bv[8] = i21[t]:bv[8] }:tau & { always o6[t]:bv[8] = i21[t]:bv[8] }:tau') = 0"
	"%[0-9]+: F\n.*%[0-9]+: T\n" NO_TRACE FAIL_REGEX "UNKNOWN|${TAU_REPL_DEFAULT_FAIL_REGEX}"
	REQUIRES ltlsynt bv)
# The right answers are derived by hand. Nor does a declared
# input change the start each operand of an intersection keeps. Over bv[1]
# A = { always o1 != 1 } and C = { always o1 = 0 } are one specification,
# and B = { always o2[t-1] = 0 } starts its always part at step 1. A' & B
# & C is empty (A' and C are disjoint), so `= 0` is T, with an input
# declared or not. Before, with i5 declared, the compilation that keeps
# each operand's start read the declared input, so it was not input-free
# and the value fell back to the conjunction with one start, step 1, for
# every operand: o1[0] was free there, a program with o1[0] = 1 broke A
# and kept o1 at 0 from step 1, and `= 0` was F.
set(_ps_starts "{ always o1[t]:bv[1] != 1 }:tau' & { always o2[t-1]:bv[1] = 0 }:tau & { always o1[t]:bv[1] = 0 }:tau = 0")
add_repl_test(program_set-own_starts_with_no_input_declared
	"normalize ${_ps_starts}"
	"%[0-9]+: T\n" FAIL_REGEX "%[0-9]+: F|UNKNOWN" NO_TRACE REQUIRES ltlsynt bv)
add_repl_test(program_set-own_starts_beside_a_declared_input
	"i5 : bv[1] := in console. normalize ${_ps_starts}"
	"%[0-9]+: T\n" FAIL_REGEX "%[0-9]+: F|UNKNOWN" NO_TRACE REQUIRES ltlsynt bv)
# Over finite traces always statements in a disjunction start at step 0 beside
# a literal that reads back.
set(_one_of_two "{ always o1[t]:sbf = 0 || always o1[t]:sbf = 1 }:tau & { always ([t > 0] -> o2[t]:sbf = o2[t-1]:sbf) }:tau")
add_repl_test(program_set-finite_disjunction_of_always_beside_a_read_back
	"set ltl-semantics finite . realizable ${_one_of_two} != 0"
	": T\n" NO_TRACE FAIL_REGEX "${_start_fail}|: F[\r\n]"
	REQUIRES ltlsynt sbf)
add_repl_test(program_set-finite_disjunction_of_always_starts_at_step_0
	"set ltl-semantics finite . realizable ${_one_of_two} & { o1[0]:sbf = 0 && (sometimes o1[t]:sbf = 1) }:tau != 0"
	": F\n" NO_TRACE FAIL_REGEX "${_start_fail}|: T[\r\n]"
	REQUIRES ltlsynt sbf)

# An equation or a comparison of sets is decided over the fixed universe of
# programs too: a program may set o1[0] from an input (i9[0], declared or
# not), so it is in neither set of the union, the union is not 1, and the
# intersection of the complements is not empty. FLIPPED from T in
# union_is_not_everything_with_no_input_declared (formerly
# union_is_everything_with_no_input_declared) and in the first verdict of
# declaration_between_two_equal_equations.
set(_ps_union "({ o1[0]:sbf = 0 }:tau | { o1[0]:sbf != 0 }:tau)")
add_repl_test(program_set-union_is_not_everything_with_no_input_declared
	"sat ${_ps_union} = 1"
	"%[0-9]+: F\n" FAIL_REGEX "%[0-9]+: T" NO_TRACE REQUIRES ltlsynt sbf)
add_repl_test(program_set-declared_input_keeps_a_program_outside_the_union
	"i9 : sbf := in console. sat ${_ps_union} = 1"
	"%[0-9]+: F\n" FAIL_REGEX "%[0-9]+: T" NO_TRACE REQUIRES ltlsynt sbf)
add_repl_test(program_set-declared_input_lets_complements_meet_in_an_equation
	"i9 : sbf := in console. sat ${_ps_meet} != 0"
	"%[0-9]+: T\n" FAIL_REGEX "%[0-9]+: F" NO_TRACE REQUIRES ltlsynt sbf)
add_repl_test(program_set-declaration_between_two_equal_equations
	"sat ${_ps_union} = 1. i9 : sbf := in console. sat ${_ps_union} = 1"
	"%[0-9]+: F\n.*%[0-9]+: F\n" FAIL_REGEX "%[0-9]+: T" NO_TRACE REQUIRES ltlsynt sbf)
# The formula disjunction inside one constant is valid, so that value is 1.
add_repl_test(program_set-disjunction_inside_one_constant_is_everything
	"sat { o1[0]:sbf = 0 || o1[0]:sbf != 0 }:tau = 1"
	"%[0-9]+: T\n" FAIL_REGEX "%[0-9]+: F" NO_TRACE REQUIRES sbf)

# A stream of a record type is flattened inside a constant as in a plain
# formula: the constant is read with no type declaration of its own, and
# the stream's layout from its declaration gives its members. A semantic
# operator is desugared into such constants.
set(_ps_point "type Point = {a: sbf, b: sbf}. o:Point := out console.")
add_repl_test(program_set-record_stream_in_a_constant
	"${_ps_point} realizable { o[0].a = 1 }:tau' != 0"
	"%1: T\n" FAIL_REGEX "Incompatible type|Type inference failed" NO_TRACE
	REQUIRES ltlsynt sbf)
add_repl_test(program_set-record_stream_in_two_constants
	"${_ps_point} realizable { o[0].a = 1 }:tau & { o[0].b = 1 }:tau != 0"
	"%1: T\n" FAIL_REGEX "Incompatible type|Type inference failed" NO_TRACE
	REQUIRES ltlsynt sbf)
# with no input declared a program may still set o.a from an input no
# constant names, so the two complements meet (FLIPPED from F, which gave
# each such program one trace)
add_repl_test(program_set-record_stream_complements_meet
	"${_ps_point} realizable { o[0].a = 1 }:tau' & { o[0].a != 1 }:tau' != 0"
	"%1: T\n" FAIL_REGEX "Incompatible type|Type inference failed|%1: F"
	NO_TRACE REQUIRES ltlsynt sbf)
add_repl_test(program_set-record_stream_under_a_semantic_operator
	"${_ps_point} realizable -(o[0].a = 1)"
	"%1: T\n" FAIL_REGEX "Incompatible type|Type inference failed" NO_TRACE
	REQUIRES ltlsynt sbf)

# Each operand of an intersection keeps its own start, also one whose
# lookback stands in a definition it holds: the first operand asks o1 = 0 at
# step 0, the third one 1 there. Without the third a program meets both.
set(_ps_lookback_in_a_rule "{ G o1[t]:sbf = 0 }:tau & { q(x) := o2[t-1]:sbf = x. G q(0) }:tau")
add_repl_test(program_set-lookback_in_a_definition_keeps_the_other_start
	"sat (${_ps_lookback_in_a_rule} & { o1[0]:sbf = 1 }:tau) != 0"
	"%1: F\n" FAIL_REGEX "%1: T|${TAU_REPL_DEFAULT_FAIL_REGEX}" NO_TRACE
	REQUIRES ltlsynt sbf)
add_repl_test(program_set-lookback_in_a_definition_meets_the_other
	"sat (${_ps_lookback_in_a_rule}) != 0"
	"%1: T\n" FAIL_REGEX "%1: F|${TAU_REPL_DEFAULT_FAIL_REGEX}" NO_TRACE
	REQUIRES ltlsynt sbf)

# An until, a since or a release beside an always statement is asked at one
# step only, also when an operand reads back and the complement of the other
# one writes its always part out: a set is equal to itself, spelled with the
# read one step earlier, and solve gives it back. Each pair below is one set, but
# for the since: a value that is compared can begin after any past, and with
# o2[0] = 1 and o3[0] = 1 the since holds from the step before on, also where
# o2[1] is 0.
set(_ps_beside_always "(always o1[t]:bv[1] = 0)")
set(_verdict_since F)
set(_verdict_until T)
set(_verdict_release T)
foreach(_case
	"until|(o3[t+1]:bv[1] = 1) U (o2[t]:bv[1] = 1)|((o3[t]:bv[1] = 1) || [t < 1]) U ((o2[t-1]:bv[1] = 1) && [t >= 1])"
	"since|(o3[t]:bv[1] = 1) S (o2[t+1]:bv[1] = 1)|o2[1]:bv[1] = 1"
	"release|(o3[t]:bv[1] = 1) R (o2[t+1]:bv[1] = 1)|((o3[t-1]:bv[1] = 1) && [t >= 1]) R ((o2[t]:bv[1] = 1) || [t < 1])")
	string(REGEX REPLACE "^([a-z]+)\\|.*" "\\1" _name "${_case}")
	string(REGEX REPLACE "^[a-z]+\\|" "" _case "${_case}")
	string(REPLACE "||" "@OR@" _case "${_case}")
	string(REPLACE "|" ";" _pair "${_case}")
	string(REPLACE "@OR@" "||" _pair "${_pair}")
	list(GET _pair 0 _a)
	list(GET _pair 1 _b)
	add_repl_test(program_set-${_name}_beside_always_is_asked_once
		"n { (${_a}) && ${_ps_beside_always} }:tau = { (${_b}) && ${_ps_beside_always} }:tau"
		"%1: ${_verdict_${_name}}\n" FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}" NO_TRACE
		REQUIRES ltlsynt bv)
	add_repl_test(program_set-solve_${_name}_beside_always
		"solve x:tau = { (${_a}) && ${_ps_beside_always} }:tau"
		"solution: {[^x]*x := {"
		FAIL_REGEX "does not satisfy|${TAU_REPL_DEFAULT_FAIL_REGEX}" NO_TRACE
		REQUIRES ltlsynt bv)
endforeach()

tau_repl_open(program_set-since_beside_always_is_asked_once)

# A since outside every other operator is asked at step 0 only, also in a
# complement beside a constant that reads back: with o2 = 1 and o4 = 1 at step 0
# it holds, so no program is outside of it, and with o4 = 0 there one is, where
# o5 stays 0. Before, such a complement was refused, or asked at every step.
set(_ps_since "((o2[t]:bv[1] = 1) S (o4[t]:bv[1] = 1))")
set(_ps_some_o5 "(sometimes o5[t]:bv[1] = 1)")
set(_ps_reads_back "{ always ([t > 0] -> o6[t-1]:bv[1] = 0) }:tau")
foreach(_case
	"alone|{ ${_ps_since} }:tau' & { o4[0]:bv[1] = 1 }:tau & ${_ps_reads_back} = 0"
	"beside_a_goal|{ ${_ps_since} && ${_ps_some_o5} }:tau' & { o4[0]:bv[1] = 1 && ${_ps_some_o5} }:tau & ${_ps_reads_back} = 0"
	"or_a_goal|{ (${_ps_some_o5} @OR@ ${_ps_since}) && (o2[0]:bv[1] = 1) }:tau' & { o2[0]:bv[1] = 1 && o4[0]:bv[1] = 1 }:tau & ${_ps_reads_back} = 0"
	"or_a_goal_broken|{ (${_ps_some_o5} @OR@ ${_ps_since}) && (o2[0]:bv[1] = 1) }:tau' & { o2[0]:bv[1] = 1 && o4[0]:bv[1] = 0 }:tau & ${_ps_reads_back} != 0")
	string(REPLACE "|" ";" _parts "${_case}")
	list(GET _parts 0 _name)
	list(GET _parts 1 _question)
	string(REPLACE "@OR@" "||" _question "${_question}")
	add_repl_test(program_set-complement_of_a_since_${_name}
		"sat ${_question}" "%1: T\n"
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|refused" NO_TRACE
		REQUIRES ltlsynt bv)
endforeach()

# Every statement of a constant is asked from step 0 on, whatever the one
# beside it reads: `{ A && B }` is `{ A } & { B }`. A keeps o1 as it was at the
# step before, B asks o3 = 1 at every step. A since sees the steps before the
# value too: with o3 = 1 and o4 = 1 at one of them it holds at step 0 although
# o4[0] is 0.
set(_ps_keep "(always ([t > 0] -> o1[t]:bv[1] = o1[t-1]:bv[1]))")
set(_ps_keep_bare "(always o1[t]:bv[1] = o1[t-1]:bv[1])")
set(_ps_one "(always o3[t]:bv[1] = 1)")
# o1 is 0 at step 0 only, so neither `always o1 = 1` nor a later 0 holds
set(_ps_once_0 "o1[0]:bv[1] = 0 && (always ([t > 0] -> o1[t]:bv[1] = 1))")
set(_ps_later_0 "(sometimes o1[t+1]:bv[1] = 0)")
# an always over a past operator that reads no earlier step, met with a set that does
set(_ps_always_since "(always ((o3[t]:bv[1] = 1) S (o4[t]:bv[1] = 1)))")
set(_ps_back "(always ([t < 1] @OR@ o2[t-1]:bv[1] = 1))")
foreach(_case
	"below_its_conjunct|{ ${_ps_keep} && ${_ps_one} }:tau <= { ${_ps_one} }:tau|T"
	"misses_step_0|{ ${_ps_keep} && ${_ps_one} }:tau & { o3[0]:bv[1] = 0 }:tau != 0|F"
	"misses_step_0_written_in_it|{ ${_ps_keep} && ${_ps_one} && (o3[0]:bv[1] = 0) }:tau != 0|F"
	"misses_step_1|{ ${_ps_keep} && ${_ps_one} }:tau & { o3[1]:bv[1] = 0 }:tau != 0|F"
	"is_the_meet|{ ${_ps_keep} && ${_ps_one} }:tau = { ${_ps_one} }:tau & { ${_ps_keep} }:tau|T"
	"is_not_its_conjunct|{ ${_ps_one} }:tau <= { ${_ps_keep} && ${_ps_one} }:tau|F"
	"meets_no_complement|{ ${_ps_keep} && ${_ps_one} }:tau & { ${_ps_one} }:tau' = 0|T"
	"in_one_always|{ always (([t > 0] -> o1[t]:bv[1] = o1[t-1]:bv[1]) && o3[t]:bv[1] = 1) }:tau <= { ${_ps_one} }:tau|T"
	"uncovered_read|{ ${_ps_keep_bare} && ${_ps_one} }:tau <= { ${_ps_one} }:tau|T"
	"uncovered_read_is_the_meet|{ ${_ps_keep_bare} && ${_ps_one} }:tau = { ${_ps_one} }:tau & { ${_ps_keep_bare} }:tau|T"
	"on_an_input|{ ${_ps_keep} && (always o3[t]:bv[1] = i1[t]:bv[1]) }:tau <= { always o3[t]:bv[1] = i1[t]:bv[1] }:tau|T"
	"sometimes|{ sometimes (([t > 0] && o1[t]:bv[1] != o1[t-1]:bv[1]) @OR@ o3[t]:bv[1] = 1) }:tau >= { o3[0]:bv[1] = 1 }:tau|T"
	"sometimes_beside_a_past_read_ahead|{ (H (o4[t+2]:bv[1] = 1)) && (sometimes (o3[t]:bv[1] = 0 && ([t < 1] @OR@ o4[t-1]:bv[1] = 0))) && (always o4[t]:bv[1] = 1) }:tau != 0|T"
	"equivalence_reads_ahead|{ ((always o1[t]:bv[1] = 1) <-> ${_ps_later_0}) && ${_ps_once_0} }:tau != 0|T"
	"exclusive_or_reads_ahead|{ ((always o1[t]:bv[1] = 1) ^^ ${_ps_later_0}) && ${_ps_once_0} }:tau != 0|F"
	"choice_reads_ahead|{ ((always o1[t]:bv[1] = 1) ? ${_ps_later_0} : ${_ps_later_0}) && ${_ps_once_0} }:tau != 0|F"
	"choice_reads_ahead_negated|{ ((always o1[t]:bv[1] = 1) ? ${_ps_later_0} : !${_ps_later_0}) && ${_ps_once_0} }:tau != 0|T"
	"always_a_since|{ ${_ps_keep} && (always ((o3[t]:bv[1] = 1) S (o4[t]:bv[1] = 1))) && (o4[0]:bv[1] = 0) }:tau != 0|T"
	"always_a_since_control|{ ${_ps_keep} && (always ((o3[t]:bv[1] = 1) S (o4[t]:bv[1] = 1))) && (o4[1]:bv[1] = 0) }:tau != 0|T"
	"meet_of_a_since|{ ${_ps_always_since} }:tau & { ${_ps_back} }:tau != 0|T"
	"meet_of_a_since_is_the_conjunction|{ ${_ps_always_since} }:tau & { ${_ps_back} }:tau = { ${_ps_always_since} && ${_ps_back} }:tau|T"
	"meet_of_a_since_keeps_step_0|{ ${_ps_always_since} }:tau & { ${_ps_back} }:tau & { o4[0]:bv[1] = 0 }:tau = 0|F"
	"meet_of_a_once|{ always O (o4[t]:bv[1] = 1) }:tau & { ${_ps_back} }:tau != 0|T"
	"meet_of_a_historically|{ always H (o4[t]:bv[1] = 1) }:tau & { ${_ps_back} }:tau & { o4[1]:bv[1] = 0 }:tau = 0|T"
	"meet_of_a_trigger|{ always ((o3[t]:bv[1] = 1) T (o4[t]:bv[1] = 1)) }:tau & { ${_ps_back} }:tau != 0|T"
	"until|{ ${_ps_keep} && ((o3[t]:bv[1] = 1) U (o4[t]:bv[1] = 1)) && (o3[0]:bv[1] = 0) && (o4[0]:bv[1] = 0) }:tau = 0|T")
	string(REPLACE "|" ";" _parts "${_case}")
	list(GET _parts 0 _name)
	list(GET _parts 1 _question)
	list(GET _parts 2 _verdict)
	string(REPLACE "@OR@" "||" _question "${_question}")
	add_repl_test(program_set-statement_beside_a_read_back_${_name}
		"sat ${_question}" "%1: ${_verdict}\n"
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}" NO_TRACE
		REQUIRES ltlsynt bv)
endforeach()
tau_repl_open(program_set-statement_beside_a_read_back_always_a_since)
tau_repl_open(program_set-statement_beside_a_read_back_meet_of_a_since_keeps_step_0)

# A call shows neither the operators nor the streams of its definition, and an
# operation on `{ p() }:tau` is the one on the body written out. The outputs
# 1, 0, 0, ... and 0, 1, 1, ... tell the sets apart.
foreach(_case IN ITEMS
	"always_eventually|valid { G F p() }:tau <= { always p() }:tau|F"
	"eventually_always|valid { F G p() }:tau <= { always p() }:tau|F"
	"always_eventually_meets|valid { G F p() }:tau & { o1[0]:sbf = 1 }:tau = 0|F"
	"sometimes|valid { sometimes p() }:tau <= { always p() }:tau|F"
	"sometimes_meets|valid { sometimes p() }:tau & { o1[0]:sbf = 1 }:tau = 0|F"
	"complement_meets|valid { always p() }:tau' & { o1[0]:sbf = 0 }:tau = 0|F"
	"union|valid { sometimes p() }:tau @OR@ { always p() }:tau = { sometimes p() }:tau|T"
	"symmetric_difference|valid { sometimes p() }:tau ^ { sometimes o1[t]:sbf = 0 }:tau = 0|T")
	string(REPLACE "|" ";" _parts "${_case}")
	list(GET _parts 0 _name)
	list(GET _parts 1 _question)
	list(GET _parts 2 _verdict)
	string(REPLACE "@OR@" "|" _question "${_question}")
	program_set_verdict(definition_${_name}
		"p() := o1[t]:sbf = 0. ${_question}" ${_verdict})
endforeach()

# No temporal operator is supplied: the t of the definition is free in the
# braces, as in the body written out.
foreach(_case IN ITEMS
	"no_operator_is_always|valid { p() }:tau = { always p() }:tau"
	"no_operator_meets|valid { p() }:tau & { sometimes o1[t]:sbf = 1 }:tau = 0")
	string(REPLACE "|" ";" _parts "${_case}")
	list(GET _parts 0 _name)
	list(GET _parts 1 _question)
	add_repl_test(program_set-definition_${_name}
		"p() := o1[t]:sbf = 0. ${_question}"
		"Time t occurs outside a temporal operator"
		FAIL_REGEX ": [TF]\n" NO_TRACE)
endforeach()

# ── literals that share no output ────────────────────────────────────────────
# A value whose `{ }` constants speak of different outputs is 0 exactly when it
# is as a propositional formula over them, each being neither 0 nor 1. The
# inputs are shared. The cases named `shared_*` share an
# output or a constant, where this is not so:
#   shared_complements  {o1[0] = 1}' & {o1[0] = 0}': not 0; as formulas it
#                       would be 0.
#   shared_output       {o1 = i1}' & {o1 = i1 && o2 = 0}: 0, the second lies in
#                       {o1 = i1}; as formulas of their own it would not be.
# and literals_that_share_a_constant: {o1 = <:c>} & {<:c> = 0} & {o1 = 0}' has no
# program for any value of <:c>.
set(_ps_a "{ G(o1[t]:bv[1] = i1[t]:bv[1]) }:tau")
set(_ps_b "{ G(o2[t]:bv[1] = i1[t]:bv[1]) }:tau")
set(_ps_c "{ F(o3[t]:bv[1] = 1) }:tau")
set(_ps_many "${_ps_a}")
foreach(_k RANGE 2 13)
	string(APPEND _ps_many " & { G(o${_k}[t]:bv[1] = i1[t]:bv[1]) }:tau'")
endforeach()
# The complement of a union a run came to at its fifth step (l_k is
# {o_k is always 0}): (l8 l9 (l13 y | l7' y) | l14' l10)' with y = l2 l3 (l11 |
# l1') | l5' | l6' | l12' l4. With neither l8 nor l10 it holds: not 0. Compiled,
# its normal form did not end in minutes.
foreach(_k RANGE 1 14)
	set(_l${_k} "{ G(o${_k}[t]:bv[1] = 0) }:tau")
endforeach()
set(_ps_y "(${_l2} & ${_l3} & (${_l11} | ${_l1}') | ${_l5}' | ${_l6}' | ${_l12}' & ${_l4})")
set(_ps_run "(${_l8} & ${_l9} & (${_l13} & ${_ps_y} | ${_l7}' & ${_ps_y}) | ${_l14}' & ${_l10})'")
foreach(_case "two_complements|F|${_ps_a}' & ${_ps_b}'"
	"complement_of_a_union|F|${_ps_run}"
	"complement_of_a_union_cancelled|T|${_ps_run} & ${_l14}' & ${_l10}"
	"three_literals|F|${_ps_a} & ${_ps_b}' & ${_ps_c}'"
	"cancelled|T|(${_ps_a} | ${_ps_b}) & ${_ps_a}' & ${_ps_b}'"
	"cancelled_difference|T|(${_ps_a} ^ ${_ps_b}) & ${_ps_a} & ${_ps_b}"
	"difference|F|(${_ps_a} ^ ${_ps_b}) & ${_ps_c}'"
	"an_empty_literal|T|${_ps_a}' & { G(i1[t]:bv[1] = 0) }:tau"
	"a_full_literal|T|${_ps_a} & { G(o2[t]:bv[1] = 0) || F(o2[t]:bv[1] != 0) }:tau'"
	"twelve_complements|F|${_ps_many}"
	"shared_complements|F|{ o1[0]:bv[1] = 1 }:tau' & { o1[0]:bv[1] = 0 }:tau'"
	"shared_output|T|${_ps_a}' & { G(o1[t]:bv[1] = i1[t]:bv[1] && o2[t]:bv[1] = 0) }:tau"
	"shared_input_before|F|{ G([t > 0] -> o1[t]:bv[1] = i1[t-1]:bv[1]) }:tau & { G([t > 0] -> o2[t]:bv[1] = i1[t-1]:bv[1]) }:tau'")
	string(REGEX MATCH "^([a-z_]+)[|]([TF])[|](.*)$" _ "${_case}")
	set(_name "${CMAKE_MATCH_1}")
	set(_answer "${CMAKE_MATCH_2}")
	set(_set "${CMAKE_MATCH_3}")
	add_repl_test(program_set-literals_of_their_own_${_name}
		"n ${_set} = 0" "%1: ${_answer}"
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN" NO_TRACE
		TIMEOUT 60 REQUIRES ltlsynt bv)
endforeach()
add_repl_test(program_set-literals_that_share_a_constant
	"sat { G(o1[t]:bv[1] = <:c>:bv[1]) }:tau & { <:c>:bv[1] = 0 }:tau & { G(o1[t]:bv[1] = 0) }:tau' != 0"
	"%1: F" FAIL_REGEX "%1: T|UNKNOWN" NO_TRACE REQUIRES ltlsynt bv)

# ── without Spot ─────────────────────────────────────────────────────────────
# A complement over an input predicts the input path its program fails on, in
# hidden streams. The direct fixpoint route plays them as outputs, with the
# value before step 0 the system's choice, so no ltlsynt is needed. Each
# answer by hand, for `A & B' = 0`, which is "every program of A is in B":
#   self        A = B: T.
#   narrower    A asks more than B: T.
#   other       B asks for o2 = 0, of which A says nothing: F.
#   first_step  A copies i1 from step 2 on, B from step 1 on: F, a program of A
#               may fail at step 1 on the inputs it predicts for step 0.
#   first_step_inside  the other way round: T.
#   goal        A copies i1 at some step, B at every step: F.
#   goal_inside the other way round: T.
#   this        A = {o1 is `this`}, B = {o1 is 0}: F, a program of A gives a
#               value of `this` other than 0 back. Were the inputs the system's
#               opponent on every path, `this` = 0 would make it T.
#   choice      A = {copy, or always 0}, B = the union {copy} | {always 0}: F.
#               At i1 = 0 a program of A plays 0 and waits; it copies or stays
#               at 0 by the step at which i1 is 1 first, so it is in neither.
#   looks_back  A = {copy i1 or keep o1}, B = {keep o1}: F, a program of A copies
#               an input that changes.
#   looks_back_inside  the other way round: T.
if(CMAKE_HOST_UNIX AND NOT CMAKE_CROSSCOMPILING)
	set(_set_copy "{ G(o1[t]:bv[1] = i1[t]:bv[1]) }:tau")
	set(_set_zero "{ G(o1[t]:bv[1] = 0) }:tau")
	set(_set_from_1 "{ G([t > 0] -> o1[t]:bv[1] = i1[t]:bv[1]) }:tau")
	set(_set_from_2 "{ G([t > 1] -> o1[t]:bv[1] = i1[t]:bv[1]) }:tau")
	foreach(_case "self|T|${_set_copy} & ${_set_copy}'"
		"narrower|T|{ G(o1[t]:bv[1] = i1[t]:bv[1] && o2[t]:bv[1] = 0) }:tau & ${_set_copy}'"
		"other|F|${_set_copy} & { G(o2[t]:bv[1] = 0) }:tau'"
		"first_step|F|${_set_from_2} & ${_set_from_1}'"
		"first_step_inside|T|${_set_from_1} & ${_set_from_2}'"
		"goal|F|{ F(o1[t]:bv[1] = i1[t]:bv[1]) }:tau & ${_set_copy}'"
		"goal_inside|T|${_set_copy} & { F(o1[t]:bv[1] = i1[t]:bv[1]) }:tau'"
		"this|F|{ G(o1[t]:tau = this[t]:tau) }:tau & { G(o1[t]:tau = 0) }:tau'"
		"choice|F|{ G(o1[t]:bv[1] = i1[t]:bv[1]) || G(o1[t]:bv[1] = 0) }:tau & (${_set_copy} | ${_set_zero})'"
		"looks_back|F|{ G(o1[t]:bv[1] = i1[t]:bv[1] || o1[t]:bv[1] = o1[t-1]:bv[1]) }:tau & { G(o1[t]:bv[1] = o1[t-1]:bv[1]) }:tau'"
		"looks_back_inside|T|{ G(o1[t]:bv[1] = o1[t-1]:bv[1]) }:tau & { G(o1[t]:bv[1] = i1[t]:bv[1] || o1[t]:bv[1] = o1[t-1]:bv[1]) }:tau'")
		string(REGEX MATCH "^([a-z_0-9]+)[|]([TF])[|](.*)$" _ "${_case}")
		set(_name "${CMAKE_MATCH_1}")
		set(_answer "${CMAKE_MATCH_2}")
		set(_set "${CMAKE_MATCH_3}")
		add_raw_repl_test(program_set-without_spot_${_name}
			"TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=/nonexistent-dir-without-spot ${TAU_RUN} -e \"n ${_set} = 0\""
			"%1: ${_answer}"
			FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|ltlsynt|UNKNOWN|Aborted"
			TIMEOUT 120 REQUIRES bv)
	endforeach()
endif()

# A fixed step beside a past operator. The program can copy its own c
# at the specified time and meet the past obligation at step 0.
foreach(_case "once|T|sat|(o1[0]:sbf = <:c>:sbf) && (O o2[t]:sbf = 1)|!="
	"once_untyped|T|sat|(o1[0] = <:c>) && (O o2[t] = 1)|!="
	"historically|T|sat|(o1[0]:sbf = <:c>:sbf) && (H o2[t]:sbf = 1)|!="
	"since|T|sat|(o1[0]:sbf = <:c>:sbf) && (o2[t]:sbf = 1 S o3[t]:sbf = 1)|!="
	"disjunction|T|sat|(o1[0]:sbf = <:c>:sbf) \\| (O o2[t]:sbf = 1)|!="
	"step_1|T|sat|(o1[1]:sbf = <:c>:sbf) && (H o2[t]:sbf = 1)|!="
	"in_both_parts|T|sat|(o1[0]:sbf = <:c>:sbf) && (O o2[t]:sbf = <:c>:sbf)|!="
	"two_constants|T|sat|(o1[0]:sbf = <:c>:sbf) && (o3[0]:sbf = <:d>:sbf) && (O o2[t]:sbf = 1)|!="
	"bitvector|T|sat|(o1[0]:bv[4] = <:c>:bv[4]) && (O o2[t]:sbf = 1)|!="
	"valid|T|valid|(o1[0]:sbf = <:c>:sbf) && (O o2[t]:sbf = 1)|!="
	"valid_empty|F|valid|(o1[0]:sbf = <:c>:sbf) && (O o2[t]:sbf = 1)|="
	"contradiction|F|sat|(o1[0]:sbf = <:c>:sbf) && (o1[0]:sbf = <:c>:sbf') && (O o2[t]:sbf = 1)|!="
	"an_input_decides|F|sat|(o1[0]:sbf = <:c>:sbf) && (o1[0]:sbf = i1[0]:sbf) && (O o2[t]:sbf = 1)|!=")
	string(REPLACE "\\|" "||" _case "${_case}")
	string(REGEX MATCH "^([a-z_0-9]+)[|]([TF])[|]([a-z]+)[|](.*)[|](!?=)$" _parts "${_case}")
	set(_name "${CMAKE_MATCH_1}")
	set(_answer "${CMAKE_MATCH_2}")
	add_repl_test(program_set-constant_beside_a_past_operator_${_name}
		"${CMAKE_MATCH_3} { ${CMAKE_MATCH_4} }:tau ${CMAKE_MATCH_5} 0"
		"%1: ${_answer}[\r\n]"
		FAIL_REGEX "rror|must be scoped|UNKNOWN" NO_TRACE REQUIRES ltlsynt)
endforeach()

# The inner values differ at c = 0, d = 1 even when outer c and d agree.
foreach(_route runs streams both)
	add_repl_test(program_set-nested_parameters_${_route}
		"set program-set-route ${_route}. valid ({o1[0]:tau = {o2[0]:bv[1] = <:c>:bv[1]}:tau}:tau & {o1[0]:tau = {o2[0]:bv[1] = <:d>:bv[1]}:tau}:tau' = 0) <-> <:c>:bv[1] = <:d>:bv[1]"
		"%1: F[\r\n]" FLAGS --benchmarks=false NO_TRACE REQUIRES bv)
endforeach()

# A value involving c differs from the value for a fixed 1, even through a call.
add_repl_test(program_set-nested_parameter_in_local_definition
	"solve {o1[0]:tau = {p() := o2[0]:bv[1] = <:c>:bv[1]. p()}:tau}:tau & {o1[0]:tau = {o2[0]:bv[1] = 1}:tau}:tau != 0"
	"no solution" FAIL_REGEX ":= |UNKNOWN"
	FLAGS --benchmarks=false NO_TRACE REQUIRES bv)

# The same distinction holds between the symbol and a fixed rational.
add_repl_test(program_set-nested_order_endpoint
	"solve {o1[0]:tau = {o2[0]:qlt = <:c>:qlt}:tau}:tau & {o1[0]:tau = {o2[0]:qlt = {7}:qlt}:tau}:tau != 0"
	"no solution" FAIL_REGEX ":= |UNKNOWN" FLAGS --benchmarks=false NO_TRACE REQUIRES qlt)

# o1 can always write the whole inner value. Outer c cannot specialize it.
add_repl_test(program_set-nested_parameter_repeated_output
	"sat { G o1[t]:tau = { G o2[t]:tau = <:c>:tau }:tau }:tau != 0"
	"%1: T[\r\n]" FLAGS --benchmarks=false NO_TRACE)
add_repl_test(program_set-nested_parameter_fixed_outside
	"sat {o1[0]:tau = {o2[0]:sbf = <:c>:sbf}:tau}:tau & {o1[0]:tau = {o2[0]:sbf = 0}:tau}:tau' != 0 && <:c>:sbf = 0"
	"%1: T[\r\n]" FLAGS --benchmarks=false NO_TRACE REQUIRES sbf)
