#
# Temporal formulas reaching the decision and normal-form commands: an
# undecidable shape is UNKNOWN, never a verdict, and no temporal operator is
# dropped or re-bracketed.
#

include(add_repl_test)

# a data quantifier under a temporal operator has no proposition in the
# skeleton (it used to become the constant 1: REALIZABLE)
add_repl_test(ltl_decisions-quantifier_under_temporal_undecided
	"realizable G (all x (F (i1[t] = x)))" "could not be decided" NO_FAIL_REGEX)

# A comparison of constants alone, over a named endpoint such as `b`, is
# true or false depending on where `b` lies, so normalization leaves it
# standing. Every value of `ltl-propositions` reads it with the comparisons
# beside it. Here an output other than 0 falsifies the premise wherever the
# names lie.
foreach(mode IN ITEMS atoms subformulas hybrid)
	add_repl_test(ltl_decisions-named_endpoint_premise-${mode}
		"realizable (G (o1[t]:qlt = {0} && o1[t] = {b})) -> (G (i1[t] = 1))"
		"%1: T[\r\n]" NO_TRACE FLAGS --ltl-propositions ${mode}
		REQUIRES qlt ltlsynt)
	add_repl_test(ltl_decisions-named_endpoint_premise_two_outputs-${mode}
		"realizable (G (o1[t]:qlt = {0} && o2[t]:qlt = {0} && o1[t] = {b})) -> (G (i1[t] = 1))"
		"%1: T[\r\n]" NO_TRACE FLAGS --ltl-propositions ${mode}
		REQUIRES qlt ltlsynt)
	add_repl_test(ltl_decisions-named_endpoint_premise_two_names-${mode}
		"realizable (G (o1[t]:qlt = {0} && o1[t] = {b} && o1[t] = {c})) -> (G (i1[t] = 1))"
		"%1: T[\r\n]" NO_TRACE FLAGS --ltl-propositions ${mode}
		REQUIRES qlt ltlsynt)
	add_repl_test(ltl_decisions-named_endpoint_premise_other_type-${mode}
		"realizable (G (o1[t]:qlt = {0} && o1[t] = {b} && o2[t]:bv[2] = 1)) -> (G (i1[t] = 1))"
		"%1: T[\r\n]" NO_TRACE FLAGS --ltl-propositions ${mode}
		REQUIRES qlt ltlsynt)
	add_repl_test(ltl_decisions-named_endpoint_premise_sat-${mode}
		"sat (G (o1[t]:qlt = {0} && o1[t] = {b})) -> (G (i1[t] = 1))"
		"%1: T[\r\n]" NO_TRACE FLAGS --ltl-propositions ${mode}
		REQUIRES qlt ltlsynt)
endforeach()
# The refusal is the error, which every command passes on with no UNKNOWN
# line of its own: no limit of the user stopped it. Without an input,
# realizable asks sat as well, which refuses the shape too.
set(_no_prop "the LTL skeleton has no proposition for a wff_all over streams under a temporal operator; realizability could not be decided")
foreach(_cmd realizable sat ltl)
	add_repl_test(ltl_decisions-quantifier_under_temporal_${_cmd}_passes_its_error_on
		"${_cmd} G (all x (F (i1[t] = x)))" "${_no_prop}"
		NO_TRACE FAIL_REGEX "UNKNOWN|%[0-9]+: [TF]|\nREALIZABLE|UNREALIZABLE|Aborted|core dumped")
endforeach()
add_repl_test(ltl_decisions-quantifier_under_temporal_without_input_passes_its_error_on
	"realizable F (all x G (o1[t]:bv[8] = x:bv[8]))" "${_no_prop}"
	NO_TRACE FAIL_REGEX "UNKNOWN|%[0-9]+: [TF]|Aborted|core dumped" REQUIRES bv)
# a positional atom under F reads one value of the trace: a latch bit takes
# it at its step and keeps it
add_repl_test(ltl_decisions-positional_under_F_latched
	"realizable F (o1[0] = 1)" ": T" REQUIRES ltlsynt)
add_repl_test(ltl_decisions-positional_under_F_with_input_latched
	"realizable F (o1[0] = i1[0])" ": T" REQUIRES ltlsynt)
# ltl prints the latch in the skeleton, and the verdict
add_repl_test(ltl_decisions-ltl_positional_under_F_latched
	"ltl F (o1[0] = 1)"
	"LTL skeleton: \\(F\\(o__ltl_ctr_latch0__\\)\\).*\nREALIZABLE"
	REQUIRES ltlsynt)

# input facts the environment cannot violate are assumed: tautologies over
# three input atoms, and a valid single input atom
add_repl_test(ltl_decisions-input_tautology_bv_three_atoms
	"realizable F ((i1[t]:bv[2] = {0}) || (i1[t]:bv[2] = {1}) || (i1[t]:bv[2] > {1}))" ": T" REQUIRES ltlsynt)
add_repl_test(ltl_decisions-input_tautology_tau_three_atoms
	"realizable F ((i1[t] = i2[t]) || (i2[t] != i3[t]) || (i1[t] != i3[t]))" ": T" REQUIRES ltlsynt)
add_repl_test(ltl_decisions-input_valid_single_atom
	"realizable F (i1[t]:bv[2] + {1} != i1[t]:bv[2])" ": T" REQUIRES ltlsynt)

# ltl takes its verdict from the realizability procedure
add_repl_test(ltl_decisions-ltl_agrees_with_realizable
	"ltl G ((o1[1] = 1) && (o1[t] = o1[t-1]) && F (o1[t]=0))" "\nUNREALIZABLE" NO_FAIL_REGEX REQUIRES ltlsynt)
# ltl merges the always statements into one always part, whose warm-up is
# the deepest lookback among them, as realizable, sat and run do: o1 is
# free at step 0, so the eventuality holds there
add_repl_test(ltl_decisions-ltl_merged_always_warm_up
	"ltl (G (o2[t-1] = 1)) && (G (o1[t] = 1)) && (T U (o1[t] = 0))"
	"\nREALIZABLE" NO_FAIL_REGEX REQUIRES ltlsynt)
add_repl_test(ltl_decisions-realizable_merged_always_warm_up
	"realizable (G (o2[t-1] = 1)) && (G (o1[t] = 1)) && (T U (o1[t] = 0))"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_decisions-ltl_merged_always_warm_up_input
	"ltl (G (o2[t-1] = 1)) && (G (i1[t-2] = o1[t])) && (T U (o2[t-1] = 0))"
	"\nREALIZABLE" NO_FAIL_REGEX REQUIRES ltlsynt)
add_repl_test(ltl_decisions-ltl_merged_always_warm_up_bv
	"ltl (G (o2[t-1]:bv[1] = 1)) && (G (o1[t]:bv[1] = o3[t-2]:bv[1])) && (G (o1[t]:bv[1] = 1)) && (T U (o1[t]:bv[1] = 0))"
	"\nREALIZABLE" NO_FAIL_REGEX REQUIRES ltlsynt)
# the explanation shows the one always part: a single G over both bodies
add_repl_test(ltl_decisions-ltl_merged_always_one_clause
	"ltl (G (o2[t-1] = 1)) && (G (o1[t] = 1)) && (T U (o1[t] = 0))"
	"X\\(G\\(\\((\\(__step_ge1 -> p[0-9]\\) & p[0-9]|p[0-9] & \\(__step_ge1 -> p[0-9]\\)|\\(__step_ge1 & p[0-9]\\) \\| \\(!__step_ge1 & p[0-9]\\))\\)\\)\\)" NO_FAIL_REGEX REQUIRES ltlsynt)
# ltl keeps the warm-up a clause is written with, also where its literal
# with that lookback is a tautology
add_repl_test(ltl_decisions-ltl_written_warm_up_tautology
	"ltl (G (o2[t] = 1 && o1[t-2] = o1[t-2])) && (T U (o2[t-1] = 0))"
	"\nREALIZABLE" NO_FAIL_REGEX REQUIRES ltlsynt)
add_repl_test(ltl_decisions-ltl_written_warm_up_tautology_own_always
	"ltl (G (o2[t] = 1)) && (G (o1[t-2] = o1[t-2])) && (T U (o2[t-1] = 0))"
	"\nREALIZABLE" NO_FAIL_REGEX REQUIRES ltlsynt)
# a lookback-free always statement beside a sometimes with a lookback
# still starts at step 0
add_repl_test(ltl_decisions-ltl_always_beside_sometimes_lookback
	"ltl (G (o1[t] = 1)) && (T U (o1[t-2] = 0))" "\nUNREALIZABLE" NO_FAIL_REGEX REQUIRES ltlsynt)

# validity of full LTL: F when the negation is satisfiable, never T for both
add_repl_test(ltl_decisions-valid_until_F
	"valid (o1[t] = 1) until (o2[t] = 1)" ": F" REQUIRES ltlsynt)
add_repl_test(ltl_decisions-valid_negated_until_F
	"valid !((o1[t] = 1) until (o2[t] = 1))" ": F" REQUIRES ltlsynt)
add_repl_test(ltl_decisions-valid_G_F_no_abort "valid G (F o1[t] = 1)" ": F" REQUIRES ltlsynt)

# valid is trace validity: F when some input sequence and some outputs
# violate the formula, so valid never holds where sat answers F
add_repl_test(ltl_decisions-valid_G_F_input_F
	"valid G (F (i1[t] = 1))" ": F" REQUIRES ltlsynt)
add_repl_test(ltl_decisions-valid_until_input_F
	"valid (o1[t] = 1) until (i1[t] = 1)" ": F" REQUIRES ltlsynt)
add_repl_test(ltl_decisions-valid_nested_implication_input_T
	"valid (G (F (i1[t] = 1))) -> (F (i1[t] = 1))" ": T" REQUIRES ltlsynt)
add_repl_test(ltl_decisions-valid_until_implies_F_T
	"valid ((o1[t] = 1) until (o2[t] = 1)) -> (F (o2[t] = 1))" ": T" REQUIRES ltlsynt)
# the same holds for always / sometimes
add_repl_test(ltl_decisions-valid_sometimes_input_F
	"valid sometimes (i1[t]:bv[2] = {1}:bv[2])" ": F" REQUIRES ltlsynt)
add_repl_test(ltl_decisions-valid_F_input_F
	"valid F (i1[t] = 1)" ": F" REQUIRES ltlsynt)
add_repl_test(ltl_decisions-valid_sometimes_input_tautology_T
	"valid sometimes (i1[t] = i1[t])" ": T" REQUIRES ltlsynt)

# normal forms keep U / R / W / S / T and CTL* scopes as opaque literals
add_repl_test(ltl_decisions-dnf_keeps_until
	"dnf (o1[t] = 1 || o2[t] = 1) until (o3[t] = 1)"
	"\\(o1\\[t\\]:tau = 1 \\|\\| o2\\[t\\]:tau = 1\\) U o3")
add_repl_test(ltl_decisions-dnf_keeps_semantic_negation
	"fragment ctl_star. dnf (-(G o1[t] = 1)) && (G o2[t] = 1)"
	"-\\(always o1" NO_FAIL_REGEX NO_TRACE)

# U binds tighter than || in the grammar: the printer keeps the operand
add_repl_test(ltl_decisions-print_until_operand
	"nnf (o1[t] = 1 || o3[t] = 1) until (o2[t] = 1)"
	"\\(o1\\[t\\]:tau = 1 \\|\\| o3\\[t\\]:tau = 1\\) U o2")

# a decided operand folds: φ U F = F
add_repl_test(ltl_decisions-normalize_until_false_target
	"normalize (o1[t] = 1) until (o2[t] = 1 && o2[t] = 0)" ": F")

# the G body is enforced from its deepest lookback, for its lookback-free
# conjunct too: o1[0] is free, so the F can witness at step 0, and sat and
# realizable agree
add_repl_test(ltl_decisions-per_literal_guard_sat
	"sat (F (o1[t] = 0)) && (G (o2[t] = o2[t-1] && o1[t] = 1))" ": T")
add_repl_test(ltl_decisions-per_literal_guard_realizable
	"realizable (F (o1[t] = 0)) && (G (o2[t] = o2[t-1] && o1[t] = 1))" ": T" REQUIRES ltlsynt)

# a consistency cap that gives up leaves the abstraction open; the input
# tautology is decided on the data
add_repl_test(ltl_decisions-consistency_cap_is_unknown
	"set max-consistency-subsets 1. realizable F ((i1[t] = i2[t]) || (i2[t] != i3[t]) || (i1[t] != i3[t]))"
	": T" REQUIRES ltlsynt)

# a binary temporal or negated operand of U is wrapped, so the print
# re-parses as the same tree
add_repl_test(ltl_decisions-print_wraps_negated_until_operand
	"qelim (!((o1[t] = 1) && (o3[t] = 1))) until (o2[t] = 1)"
	"\\(!\\(o1\\[t\\]:tau = 1 && o3\\[t\\]:tau = 1\\)\\) U o2")
add_repl_test(ltl_decisions-print_wraps_nested_until
	"qelim ((o1[t] = 1) until (o2[t] = 1)) until (o3[t] = 1)"
	"\\(o1\\[t\\]:tau = 1 U o2\\[t\\]:tau = 1\\) U o3")

# a negation over a disjunction with a full-LTL disjunct is kept as is:
# the temporal path split used to turn !(X || Y) into !X || !Y
add_repl_test(ltl_decisions-normalize_keeps_negated_disjunction
	"normalize !(((o1[t] = 1) until (o2[t] = 1)) || (G (o3[t] = 1)))"
	"!\\(o1\\[t\\]:tau = 1 U o2\\[t\\]:tau = 1 \\|\\| always o3\\[t\\]:tau = 1\\)")
add_repl_test(ltl_decisions-sat_negated_disjunction_F
	"sat !((!((o1[t] = 1) until (o2[t] = 1))) || (F (o2[t] = 1)))" ": F" REQUIRES ltlsynt)

# issue #131: `ltl` takes a formula; a term is rejected instead of aborting
# on a cvc5 exception (bv) or answering UNREALIZABLE (sbf)
add_repl_test(ltl_decisions-issue131_bv_term "ltl x:bv[1]" "Invalid formula" NO_FAIL_REGEX)
add_repl_test(ltl_decisions-issue131_bv_constant "ltl 0:bv[1]" "Invalid formula" NO_FAIL_REGEX)
add_repl_test(ltl_decisions-issue131_bv_term_under_G "ltl G x:bv[1]" "Invalid formula" NO_FAIL_REGEX)
add_repl_test(ltl_decisions-issue131_sbf_term "ltl x:sbf" "Invalid formula" NO_FAIL_REGEX)
add_repl_test(ltl_decisions-issue131_bv_formula_control "ltl <:x>:bv[1] = <:x>:bv[1]" "[^N]REALIZABLE" REQUIRES ltlsynt)

# An atom normalization cannot decide leaves the verdict UNKNOWN, and the
# UNKNOWN names the undecided check, not a consistency cap. The atom places a
# rational between two named endpoints, whose order normalization leaves
# undecided.
add_repl_test(ltl_decisions_cmd-undecided_atom_names_the_feasibility_check
	"realizable F(o1[t]:qlt > {c}:qlt && o1[t]:qlt < {d}:qlt)"
	"UNKNOWN: unrealizable only because a feasibility check gave no answer; realizability could not be decided"
	FLAGS -c false NO_TRACE FAIL_REGEX "consistency cap" REQUIRES ltlsynt qlt)
# An undecided atom beside a capped consistency walk: the UNKNOWN names both
# causes, and the options of the cap.
add_repl_test(ltl_decisions_cmd-undecided_atom_and_cap_name_both
	"realizable ((o1[t] | o2[t] = 1) until (o3[t] = 1)) && ((o1[t] & o2[t] = 0) until (o3[t] = 1)) && ((o1[t] = o2[t]) until (o3[t] = 1)) && always (o3[t] = i1[t]) && F(o5[t]:qlt > {c}:qlt && o5[t]:qlt < {d}:qlt)"
	"UNKNOWN: unrealizable only because a feasibility check gave no answer and a consistency cap skipped checks \\(--max-consistency-subsets / --max-cover-products\\); realizability could not be decided"
	FLAGS -c false --max-consistency-subsets 1 NO_TRACE NO_FAIL_REGEX REQUIRES ltlsynt qlt)
# A functional quantifier over bitvector arithmetic is decided: the meet of
# o1 + x over x is 0, so the spec asks for i1 = 0 once, which the
# environment can refuse forever.
add_repl_test(ltl_decisions_cmd-fall_over_arithmetic_is_decided
	"realizable F((fall x (o1[t]:bv[8] + x:bv[8])) = i1[t]:bv[8])"
	"%1: F"
	FLAGS -c false NO_TRACE FAIL_REGEX "UNKNOWN|Error" REQUIRES ltlsynt bv)
# The checks that gave no answer explain that UNKNOWN: each is named ahead of
# the closing line.
add_repl_test(ltl_decisions_cmd-undecided_atom_lists_the_undecided_checks
	"realizable F(o1[t]:qlt > {c}:qlt && o1[t]:qlt < {d}:qlt)"
	"UNKNOWN: normalization could not decide .*UNKNOWN: unrealizable only because a feasibility check gave no answer"
	FLAGS -c false NO_TRACE NO_FAIL_REGEX REQUIRES ltlsynt qlt)
# A feasibility check that gives no answer is an attempt: when the decision
# reaches a verdict all the same, nothing of it prints, on stdout or stderr
# (ctest matches both). `{0} & {b}` over qlt is such a check.
add_repl_test(ltl_decisions_cmd-undecided_check_before_sat_verdict_is_silent
	"sat (G (i1[t]:qlt = {0} && i1[t] = {b})) -> G (o1[t]:qlt = {1})"
	": T" NO_TRACE FAIL_REGEX "UNKNOWN|%[0-9]+: F|${TAU_REPL_DEFAULT_FAIL_REGEX}"
	REQUIRES ltlsynt qlt)
add_repl_test(ltl_decisions_cmd-undecided_check_before_realizable_verdict_is_silent
	"realizable (G (i1[t]:qlt = {0} && i1[t] = {b})) -> G (o1[t]:qlt = {1})"
	": T" NO_TRACE FAIL_REGEX "UNKNOWN|%[0-9]+: F|${TAU_REPL_DEFAULT_FAIL_REGEX}"
	REQUIRES ltlsynt qlt)
# The data game decides an abstraction whose feasibility checks went undecided.
add_repl_test(ltl_decisions_cmd-undecided_check_before_data_game_verdict_is_silent
	"realizable G (F (o1[t]:qlt = {0} && o1[t] = {b})) && G (o1[t]:qlt != {0})"
	": F" NO_TRACE FAIL_REGEX "UNKNOWN|%[0-9]+: T|${TAU_REPL_DEFAULT_FAIL_REGEX}"
	REQUIRES ltlsynt qlt)

# A fixed step later than the step that reads it is read when the run
# reaches it: the latch holds it from that step on, so the program has to
# know i1[3] only from step 3.
add_repl_test(ltl_decisions-positional_later_step_read_when_reached
	"realizable G([t >= 3] -> (o3[t] = 1 <-> i1[3] = 1)) && F(o2[t] = 1)"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_decisions-positional_later_step_not_known_before
	"realizable G(o3[t] = 1 <-> i1[3] = 1) && F(o2[t] = 1)"
	": F" REQUIRES ltlsynt)
# beside a [t] atom in one conjunct
add_repl_test(ltl_decisions-positional_beside_relative_in_one_conjunct
	"realizable F(o2[t]:bv[2] = {2}) && G(o3[t]:bv[2] = {1} || i1[3]:bv[2] = {2})"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_decisions-positional_under_F_contradicted
	"realizable G(F(o1[0]:bv[2] = {1} && o2[t]:bv[2] = {2})) && G(o1[t]:bv[2] = {2})"
	": F" REQUIRES ltlsynt)
add_repl_test(ltl_decisions-positional_input_under_F
	"realizable F(i1[1]:bv[2] = {1} && o2[t]:bv[2] = {2})"
	": F" REQUIRES ltlsynt)
# a disjunction of temporal clauses over an input at a fixed step: the
# program reads i1[0] at step 0 and keeps to one clause
add_repl_test(ltl_decisions-positional_disjunction_of_clauses
	"realizable (G(i1[0] = 0 && o1[t] = 0)) || (G(i1[0] != 0 && o1[t] = 1))"
	": T" REQUIRES ltlsynt)
# under a past operator the atom is split into its two values at the
# operator, so no past operand reads the future
add_repl_test(ltl_decisions-positional_under_since
	"realizable (o1[t]:bv[1] = 1) S (i1[1]:bv[1] = 1)"
	": F" FAIL_REGEX "past over future|UNKNOWN" REQUIRES ltlsynt)
add_repl_test(ltl_decisions-positional_under_since_realizable
	"realizable G((o1[t]:bv[1] = 1) S (o2[t]:bv[1] = 1 || i1[1]:bv[1] = 1)) && G(F(o2[t]:bv[1] = 0))"
	": T" FAIL_REGEX "past over future|UNKNOWN" REQUIRES ltlsynt)
# a later fixed step compared with step t under since is split into its
# values up to ltl-fixed-step-split-max-bits bits; past it, or with the
# option at 0, it reads its held copy and, before its step, the value
# ahead, which delays the clause. Over infinite traces the verdict does not
# depend on the option.
add_repl_test(ltl_decisions-fixed_step_beside_t_under_since_split
	"realizable G((o1[t]:bv[1] = i1[1]:bv[1]) S (o2[t]:bv[1] = 1))"
	": T" FAIL_REGEX "forward reference|UNKNOWN" REQUIRES ltlsynt)
# the values of one fixed step are exclusive, so a 2-bit split adds 4 cases
# beside each past operator, not 2^4. An unoptimized build needs more than
# a minute for this game.
add_repl_test(ltl_decisions-fixed_step_beside_t_under_since_split_two_bits
	"realizable F(o2[t]:bv[2] = {1}) && G((o1[t]:bv[2] = i1[1]:bv[2]) S (o2[t]:bv[2] = {1}))"
	": T" FAIL_REGEX "forward reference|UNKNOWN" REQUIRES ltlsynt)
# The split of a fixed step into its values put each value, a bf, where
# the stream's variable was, leaving a bf inside a bf; the bitvector
# widening pass read a child of the value there and crashed.
add_repl_test(ltl_decisions-fixed_step_split_under_widening
	"sat G((o1[t]:bv[1] = i1[1]:bv[1]) S (o2[t]:bv[1] = 1))"
	": T" FLAGS --bv-widening true REQUIRES ltlsynt)
add_repl_test(ltl_decisions-fixed_step_split_two_bits_under_widening
	"realizable F(o2[t]:bv[2] = {1}) && G((o1[t]:bv[2] = i1[1]:bv[2]) S (o2[t]:bv[2] = {1}))"
	": T" FLAGS --bv-widening true REQUIRES ltlsynt)
# The same nested values left the data game an atom it could not decide:
# under a data game of one node, run found no solution at step 0.
add_multiline_repl_test(ltl_decisions-fixed_step_split_run
	"i1\\[1\\] : bv\\[1\\] := 1.*Execution step: 3\n(o1\\[3\\] := 1|o1\\[3\\] := 0\no2\\[3\\] := 1)\n"
	FAIL_REGEX "No solution found|UNKNOWN|Error"
	STDIN "run 4 steps G((o1[t]:bv[1] = i1[1]:bv[1]) S (o2[t]:bv[1] = 1)).\\n1\\nq\\n"
	ENV TAU_TEST_DATA_GAME_MAX_NODES=1 REQUIRES ltlsynt)
add_repl_test(ltl_decisions-fixed_step_beside_t_under_since_three_bits_default
	"realizable (o1[t]:bv[3] = i1[1]:bv[3]) S (o2[t]:bv[3] = {1})"
	": T" FAIL_REGEX "forward reference|UNKNOWN" REQUIRES ltlsynt)
add_repl_test(ltl_decisions-fixed_step_beside_t_under_since_no_split
	"set ltl-fixed-step-split-max-bits 0. realizable G((o1[t]:bv[1] = i1[1]:bv[1]) S (o2[t]:bv[1] = 1))"
	": T" FAIL_REGEX "forward reference|UNKNOWN" REQUIRES ltlsynt)
add_repl_test(ltl_decisions-fixed_step_beside_t_under_since_too_wide
	"realizable (o1[t]:bv[4] = i1[1]:bv[4]) S (o2[t]:bv[4] = {1})"
	": T" FAIL_REGEX "forward reference|UNKNOWN" REQUIRES ltlsynt)
# From step 1 on, o1 differs from i1[1]: the system reads i1[1] at step 1
# and can, while it cannot read i1[2] then. The same verdicts with the
# split (one bit, the default) and without it (one bit with the option at
# 0, and three bits, past the default).
add_repl_test(ltl_decisions-fixed_step_beside_t_under_since_read_when_given
	"realizable G((o1[t]:bv[1] != i1[1]:bv[1]) S ([t = 0]))"
	": T" FAIL_REGEX "forward reference|UNKNOWN" REQUIRES ltlsynt)
add_repl_test(ltl_decisions-fixed_step_beside_t_under_since_read_when_given_no_split
	"set ltl-fixed-step-split-max-bits 0. realizable G((o1[t]:bv[1] != i1[1]:bv[1]) S ([t = 0]))"
	": T" FAIL_REGEX "forward reference|UNKNOWN" REQUIRES ltlsynt)
add_repl_test(ltl_decisions-fixed_step_beside_t_under_since_read_when_given_three_bits
	"realizable G((o1[t]:bv[3] != i1[1]:bv[3]) S ([t = 0]))"
	": T" FAIL_REGEX "forward reference|UNKNOWN" REQUIRES ltlsynt)
add_repl_test(ltl_decisions-fixed_step_beside_t_under_since_read_too_early
	"realizable G((o1[t]:bv[1] != i1[2]:bv[1]) S ([t = 0]))"
	": F" FAIL_REGEX "forward reference|UNKNOWN" REQUIRES ltlsynt)
add_repl_test(ltl_decisions-fixed_step_beside_t_under_since_read_too_early_no_split
	"set ltl-fixed-step-split-max-bits 0. realizable G((o1[t]:bv[1] != i1[2]:bv[1]) S ([t = 0]))"
	": F" FAIL_REGEX "forward reference|UNKNOWN" REQUIRES ltlsynt)
add_repl_test(ltl_decisions-fixed_step_beside_t_under_since_read_too_early_three_bits
	"realizable G((o1[t]:bv[3] != i1[2]:bv[3]) S ([t = 0]))"
	": F" FAIL_REGEX "forward reference|UNKNOWN" REQUIRES ltlsynt)
# Over finite traces a wider one is refused, never answered T: the
# environment sets i2[0] = 0, so the since holds at step 0 on every trace,
# which a clause delayed past a trace that ends there would not ask.
add_repl_test(ltl_decisions-fixed_step_beside_t_under_since_finite_three_bits
	"realizable G(!((o1[t]:bv[3] = i1[1]:bv[3]) S (i2[t]:bv[3] = {0}:bv[3])))"
	"not supported|: F" FAIL_REGEX ": T"
	ENV TAU_LTL_SEMANTICS=finite REQUIRES ltlsynt)
# under trigger every step up to now must hold: at step 0 o1[0] must
# differ from i1[2], which the environment then sets equal
add_repl_test(ltl_decisions-fixed_step_beside_t_under_trigger_three_bits
	"realizable G((o2[t]:bv[3] = {1}:bv[3]) T (o1[t]:bv[3] != i1[2]:bv[3]))"
	": F" FAIL_REGEX "forward reference|UNKNOWN" REQUIRES ltlsynt)
# the steps before 2 are excused, and from step 2 on the system knows i1[2]
add_repl_test(ltl_decisions-fixed_step_beside_t_under_trigger_three_bits_excused
	"realizable G((o2[t]:bv[3] = {1}:bv[3]) T (o1[t]:bv[3] != i1[2]:bv[3] || [t < 2]))"
	": T" FAIL_REGEX "forward reference|UNKNOWN" REQUIRES ltlsynt)
# run plays it: from step 2 on o1 is i1[2], read when given
add_multiline_repl_test(ltl_decisions-fixed_step_beside_t_under_trigger_three_bits_run
	"o1\\[2\\] := 5.*o1\\[3\\] := 5"
	STDIN "i1:bv[3] := in console.\\no1:bv[3] := out console.\\no2:bv[3] := out console.\\nrun 4 steps G((o2[t]:bv[3] = {1}:bv[3]) T (o1[t]:bv[3] = i1[2]:bv[3] || [t < 2])).\\n5\\nq\\nq\\n"
	FAIL_REGEX "forward reference|not executable|Syntax Error|rror" REQUIRES ltlsynt)

# A comparison of a fixed step with step t reads a hidden held copy of the
# fixed step from its step on, and the value ahead before it.
add_repl_test(ltl_decisions-fixed_and_relative_comparison_under_F
	"realizable F(o2[t]:bv[2] = {1} && o3[t]:bv[2] = i1[0]:bv[2])"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_decisions-fixed_and_relative_comparison_environment_repeats
	"realizable G(o2[t]:bv[2] != i1[t]:bv[2]) && G(F(o2[t]:bv[2] = i1[0]:bv[2]))"
	": F" REQUIRES ltlsynt)
add_repl_test(ltl_decisions-fixed_and_relative_comparison_later_step
	"realizable F(o2[t]:bv[2] = {1} && o3[t]:bv[2] = i1[2]:bv[2])"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_decisions-fixed_and_relative_comparison_later_step_lost
	"realizable G(F(o3[t]:bv[2] = i1[2]:bv[2] && o2[t]:bv[2] = {1})) && G(o2[t]:bv[2] != o3[t]:bv[2])"
	": F" REQUIRES ltlsynt)
# the run reads i1[1] once and repeats it, and never prints the held copy
add_multiline_repl_test(ltl_decisions-fixed_and_relative_comparison_run
	"i1\\[1\\] : bv\\[2\\] := \\{3\\}.*o3\\[3\\] := 3"
	FAIL_REGEX "o__ltl|UNKNOWN|Error"
	STDIN "run 4 steps G(F(o3[t]:bv[2] = i1[1]:bv[2])) && G(o2[t]:bv[2] = o3[t]:bv[2]).\\n{3}\\nq\\n"
	REQUIRES ltlsynt)
