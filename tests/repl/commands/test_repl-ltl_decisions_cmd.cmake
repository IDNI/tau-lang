#
# Temporal formulas reaching the decision and normal-form commands: an
# undecidable shape is UNKNOWN, never a verdict, and no temporal operator is
# dropped or re-bracketed.
#

include(add_repl_test)

# a data quantifier under a temporal operator has no proposition in the
# skeleton (it used to become the constant 1: REALIZABLE)
add_repl_test(ltl_decisions-quantifier_under_temporal_undecided
	"realizable G (all x (F (o1[t] = x)))"
	"no rule decides this quantifier around a temporal operator" NO_FAIL_REGEX)
# of an input it is F: the inputs keep to a value that is not x
add_repl_test(ltl_decisions-quantifier_under_temporal_of_an_input
	"realizable G (all x (F (i1[t] = x)))" "%1: F[\r\n]"
	NO_TRACE FAIL_REGEX "%1: T|not decided yet|no rule decides|Error")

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
set(_no_prop "no rule decides this quantifier around a temporal operator")
foreach(_cmd realizable sat ltl)
	add_repl_test(ltl_decisions-quantifier_under_temporal_${_cmd}_passes_its_error_on
		"${_cmd} (G (all x:sbf (F (o1[t]:sbf = x)))) && (G (o2[t]:sbf = i1[t]:sbf))" "${_no_prop}"
		NO_TRACE FAIL_REGEX "UNKNOWN|%[0-9]+: [TF]|\nREALIZABLE|UNREALIZABLE|Aborted|core dumped")
endforeach()
add_repl_test(ltl_decisions-quantifier_under_temporal_without_input_passes_its_error_on
	"realizable G (all x:sbf F (o1[t]:sbf = x))" "${_no_prop}"
	NO_TRACE FAIL_REGEX "UNKNOWN|%[0-9]+: [TF]|Aborted|core dumped")
# A part of the scope that does not read the variable is true or false for all
# its values, under every connective.
set(_no_verdict "UNKNOWN|not decided yet|no rule decides|could not be decided|Aborted|core dumped")
add_repl_test(ltl_decisions-quantifier_beside_a_part_without_its_variable
	"sat always (ex x:sbf ((o1[t]:sbf = x) <-> (sometimes o3[t]:sbf = 0)))"
	"%1: T[\r\n]" NO_TRACE FAIL_REGEX "${_no_verdict}" REQUIRES ltlsynt)
add_repl_test(ltl_decisions-universal_quantifier_beside_a_part_without_its_variable
	"sat always (all x:sbf ((o1[t]:sbf = x) <-> (sometimes o3[t]:sbf = 0)))"
	"%1: F[\r\n]" NO_TRACE FAIL_REGEX "${_no_verdict}" REQUIRES ltlsynt)
add_repl_test(ltl_decisions-quantifier_beside_a_part_that_holds
	"sat (always (ex x:sbf ((o1[t]:sbf = x && x != 0) <-> (sometimes o3[t]:sbf = 0)))) && (always (o1[t]:sbf = 0 && o3[t]:sbf = 0))"
	"%1: F[\r\n]" NO_TRACE FAIL_REGEX "${_no_verdict}" REQUIRES ltlsynt)
add_repl_test(ltl_decisions-quantifier_beside_a_part_that_fails
	"sat (always (ex x:sbf ((o1[t]:sbf = x && x != 0) <-> (sometimes o3[t]:sbf = 0)))) && (always (o1[t]:sbf = 0 && o3[t]:sbf = 1))"
	"%1: T[\r\n]" NO_TRACE FAIL_REGEX "${_no_verdict}" REQUIRES ltlsynt)
add_repl_test(ltl_decisions-quantifier_beside_a_part_in_one_operand
	"sat always (all x:sbf ((i1[t]:sbf = x || o1[t]:sbf = x) -> (x = 1 && (always o3[t]:sbf = 0))))"
	"%1: F[\r\n]" NO_TRACE FAIL_REGEX "${_no_verdict}" REQUIRES ltlsynt)
# A quantifier over a bitvector, of finitely many values, is decided: `all x
# G` moves under the G, and one output cannot equal every value.
add_repl_test(ltl_decisions-quantifier_over_time_of_finitely_many_values_decided
	"realizable F (all x G (o1[t]:bv[8] = x:bv[8]))" "%1: F[\r\n]"
	NO_TRACE FAIL_REGEX "UNKNOWN|could not be decided|not decided yet|no rule decides|%[0-9]+: T|Error|Aborted|core dumped"
	REQUIRES bv ltlsynt)
# A bitvector quantifier with no temporal operator in its scope is one
# proposition of the skeleton, the quantifier kept inside, which the data
# game decides closed. For all x, o1 * x = i1 * x exactly when o1 = i1
# (x = 1), which the system meets at once. Before: the refusal above.
add_repl_test(ltl_decisions-bv_quantifier_under_temporal_realizable
	"realizable F(all x:bv[8] (o1[t]:bv[8] * x = i1[t]:bv[8] * x))"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "UNKNOWN|could not be decided|not decided yet|no rule decides|contradicts itself|%1: F|Aborted|core dumped"
	REQUIRES ltlsynt bv)
# The same quantifier asks o1[t-1] = i1[t] from step 1 on: the system would
# have to predict the input, which the environment then sets apart.
# Before: the refusal above.
add_repl_test(ltl_decisions-bv_quantifier_under_temporal_unrealizable
	"realizable G([t > 0] -> all x:bv[8] (o1[t-1]:bv[8] * x = i1[t]:bv[8] * x))"
	"%1: F[\r\n]" NO_TRACE
	FAIL_REGEX "UNKNOWN|could not be decided|not decided yet|no rule decides|contradicts itself|%1: T|Aborted|core dumped"
	REQUIRES ltlsynt bv)
# Control, F before and after: the same specification without the
# quantifier.
add_repl_test(ltl_decisions-bv_quantifier_under_temporal_control
	"realizable G([t > 0] -> o1[t-1]:bv[8] = i1[t]:bv[8])"
	"%1: F[\r\n]" NO_TRACE
	FAIL_REGEX "UNKNOWN|could not be decided|not decided yet|no rule decides|%1: T|Aborted|core dumped"
	REQUIRES ltlsynt bv)
# The quantifier asks o1[0] = i1[0] whenever i1[0] != 0, which the system
# sets at step 0, and the other part, sharing no output, is won: T. The
# parts are decided each for itself, the quantifier by the Tau fixpoints,
# while `run` plays the first part inside the game of the second, whose
# skeleton has no proposition for the quantifier: the self-check runs the
# program of each part instead. Before: T, then "Tau contradicts itself"
# as the program of the whole could not be built. (The direct fixpoint route
# decides the whole at once.)
add_repl_test(ltl_decisions-fixed_step_quantifier_beside_game_part
	"realizable G(i1[0]:bv[8] = 0 || all x:bv[8] (o1[0]:bv[8] * x = i1[0]:bv[8] * x)) && G(F(o2[t]:bv[1] = 1))"
	"its 2 parts, which share no output, were each checked on a run of their own program\n.*%1: T[\r\n]"
	NO_TRACE FAIL_REGEX "contradicts itself|%1: F|Aborted|core dumped"
	ENV TAU_LTL_FIXPOINT_ROUTE=off REQUIRES ltlsynt bv)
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
	ENV TAU_LTL_FIXPOINT_ROUTE=off REQUIRES ltlsynt)
# the game of the direct fixpoint route reads the step itself
add_repl_test(ltl_decisions-ltl_positional_under_F_game
	"ltl F (o1[0] = 1)"
	"Data atoms \\(1\\):\n.*\nGame: .*\nStrategy: .*\nREALIZABLE"
	NO_TRACE FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNREALIZABLE|__ltl_")
# the environment never plays the request, and no part has a strategy then
add_repl_test(ltl_decisions-ltl_game_the_environment_wins
	"ltl G (F (o1[t]:bv[1] = 1 && i1[t]:bv[1] = 0))"
	"\nGame: .*: the environment has won\n.*\nThe environment wins\n.*\nUNREALIZABLE"
	NO_TRACE FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|Strategy:" REQUIRES bv)
# a game for each of the parts that share no output
add_repl_test(ltl_decisions-ltl_game_of_each_part
	"ltl (G (F (o1[t]:bv[1] = 1))) && (G ((i1[t]:bv[1] = 1) -> F (o2[t]:bv[1] = 1)))"
	"\nGame: .*\nStrategy: .*\nREALIZABLE"
	NO_TRACE FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNREALIZABLE" REQUIRES bv)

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
	"ltl G ((o1[1] = 1) && (o1[t+1] = o1[t]) && F (o1[t]=0))" "\nUNREALIZABLE" NO_FAIL_REGEX REQUIRES ltlsynt)
# Every statement starts at step 0. Here G (o1[t] = 1) holds from step 0
# and T U (o1[t] = 0) asks for o1 = 0, so whatever value a read before step
# 0 takes the formula is false: F for realizable. ltl refuses the read of
# o2[t-1] at step 0, naming it, or says UNREALIZABLE; never REALIZABLE.
# (Before, the always part started at its deepest lookback, step 1, and these
# were REALIZABLE.)
add_repl_test(ltl_decisions-ltl_merged_always_warm_up
	"ltl (G (o2[t-1] = 1)) && (G (o1[t] = 1)) && (T U (o1[t] = 0))"
	"o2\\[t-1\\] at step 0 is a read before step 0|\nUNREALIZABLE"
	FAIL_REGEX "\nREALIZABLE|UNKNOWN|: T(\r|\n|$)|Assertion|Segmentation fault" REQUIRES ltlsynt)
add_repl_test(ltl_decisions-realizable_merged_always_warm_up
	"realizable (G (o2[t-1] = 1)) && (G (o1[t] = 1)) && (T U (o1[t] = 0))"
	"%1: F[\r\n]"
	FAIL_REGEX "%1: T|read before step 0|UNKNOWN|not supported|Assertion|Segmentation fault" REQUIRES ltlsynt)
# with o2[t-1] = 0 read by the until, the value at step 0 decides it:
# refused under the rule as well
add_repl_test(ltl_decisions-ltl_merged_always_warm_up_input
	"ltl (G (o2[t-1] = 1)) && (G (i1[t-2] = o1[t])) && (T U (o2[t-1] = 0))"
	"o2\\[t-1\\] at step 0 is a read before step 0"
	FAIL_REGEX "REALIZABLE|UNKNOWN|: [TF](\r|\n|$)|Assertion|Segmentation fault" REQUIRES ltlsynt)
# o1 = 1 from step 0 against o1 = 0 again: UNREALIZABLE, or refused
add_repl_test(ltl_decisions-ltl_merged_always_warm_up_bv
	"ltl (G (o2[t-1]:bv[1] = 1)) && (G (o1[t]:bv[1] = o3[t-2]:bv[1])) && (G (o1[t]:bv[1] = 1)) && (T U (o1[t]:bv[1] = 0))"
	"o2\\[t-1\\](:bv\\[1\\])? at step 0 is a read before step 0|\nUNREALIZABLE"
	FAIL_REGEX "\nREALIZABLE|UNKNOWN|: T(\r|\n|$)|Assertion|Segmentation fault" REQUIRES ltlsynt)
# (was: the explanation shows the one always part, a single G over both
# bodies)
add_repl_test(ltl_decisions-ltl_merged_always_one_clause
	"ltl (G (o2[t-1] = 1)) && (G (o1[t] = 1)) && (T U (o1[t] = 0))"
	"o2\\[t-1\\] at step 0 is a read before step 0|\nUNREALIZABLE"
	FAIL_REGEX "\nREALIZABLE|UNKNOWN|: T(\r|\n|$)|Assertion|Segmentation fault" REQUIRES ltlsynt)
# A literal that reads back is not dropped as a tautology at step 0: the
# read is refused there. (These kept the warm-up a clause is written with.)
add_repl_test(ltl_decisions-ltl_written_warm_up_tautology
	"ltl (G (o2[t] = 1 && o1[t-2] = o1[t-2])) && (T U (o2[t-1] = 0))"
	"o1\\[t-2\\] at step 0 is a read before step 0"
	FAIL_REGEX "REALIZABLE|UNKNOWN|: [TF](\r|\n|$)|Assertion|Segmentation fault" REQUIRES ltlsynt)
add_repl_test(ltl_decisions-ltl_written_warm_up_tautology_own_always
	"ltl (G (o2[t] = 1)) && (G (o1[t-2] = o1[t-2])) && (T U (o2[t-1] = 0))"
	"o1\\[t-2\\] at step 0 is a read before step 0"
	FAIL_REGEX "REALIZABLE|UNKNOWN|: [TF](\r|\n|$)|Assertion|Segmentation fault" REQUIRES ltlsynt)
# a lookback-free always statement beside a sometimes with a lookback
# still starts at step 0
add_repl_test(ltl_decisions-ltl_always_beside_sometimes_lookback
	"ltl (G (o1[t] = 1)) && (F ([t > 1] && o1[t-2] = 0))" "\nUNREALIZABLE" NO_FAIL_REGEX REQUIRES ltlsynt)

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

# ltl explains the formula realizable decides: O (G (i1 = 1)) is G (i1 = 1)
# at every step, an identity realizable applies before any past tester
set(_ltl_w_o_g "ltl (o1[t]:bv[1] = 1) W (O (G (i1[t]:bv[1] = 1)))")
set(_ltl_w_o_g_props
	"  p0  :=  o1\\[t\\]:bv\\[1\\] = 1\n  p1  :=  i1\\[t\\]:bv\\[1\\] = 1\n\nInput propositions:  p1\n")
add_repl_test(ltl_decisions-ltl_past_over_future_rewritten
	"${_ltl_w_o_g}"
	"${_ltl_w_o_g_props}Output propositions: p0\n.*\nLTL skeleton: \\(\\(p0 W G\\(p1\\)\\)\\)\n.*\n\nREALIZABLE\n"
	FAIL_REGEX "__past|Error|UNREALIZABLE"
	ENV TAU_LTL_FIXPOINT_ROUTE=off REQUIRES ltlsynt bv)
# `φ S ψ ≡ ψ` for a persistent ψ drops φ: when φ reads further back than ψ,
# it keeps the operator. Every statement starts at step 0, where G([t > 0])
# fails, F (it started at step 1 before, T)
add_repl_test(ltl_decisions-since_identity_keeps_the_start
	"realizable (o2[t-1]:bv[1] = 1) S (G([t > 0]))" "%1: F[\r\n]"
	FAIL_REGEX "before step 0|not supported|%1: T|Assertion|Segmentation fault" REQUIRES ltlsynt bv)
add_repl_test(ltl_decisions-since_identity_keeps_the_start_sat
	"sat (o2[t-1]:bv[1] = 1) S (G([t > 0]))" "%1: F[\r\n]"
	FAIL_REGEX "before step 0|not supported|%1: T|Assertion|Segmentation fault" REQUIRES ltlsynt bv)
# over finite traces the trace reads the skeleton as the decision does, up
# to the end of the trace the system chooses (__alive)
add_repl_test(ltl_decisions-ltl_past_over_future_rewritten_finite
	"${_ltl_w_o_g}"
	"${_ltl_w_o_g_props}Output propositions: p0, __alive\n.*\nLTL skeleton: __alive & \\(\\(!__alive \\| p0\\) W G\\(!__alive \\| p1\\)\\) & F!__alive & \\(__alive W G!__alive\\)\n.*\n\nREALIZABLE\n"
	FAIL_REGEX "__past|Error|UNREALIZABLE"
	ENV TAU_LTL_SEMANTICS=finite TAU_LTL_FIXPOINT_ROUTE=off REQUIRES ltlsynt bv)
# ltl explains a formula over a constant as realizable decides it: the
# constant stays in its atoms, a free symbol, with no stream of its own
add_repl_test(ltl_decisions-ltl_constant_stays_free
	"ltl (G (o1[t]:sbf = <:c>)) && (F (o1[t]:sbf = 0))"
	"  p0  :=  o1\\[t\\]:sbf = <:c>:sbf\n  p1  :=  o1\\[t\\]:sbf = 0\n.*\nLTL skeleton: \\(G\\(p0\\)\\) & \\(F\\(p1\\)\\)\n.*\n\nREALIZABLE\n"
	FAIL_REGEX ":=  [^\n]*w_[a-z0-9_]+\\[|Error|UNREALIZABLE" REQUIRES ltlsynt
	ENV TAU_LTL_FIXPOINT_ROUTE=off)

# ltl explains a formula whose only temporal operators are past ones as
# realizable decides it, at step 0, where H and O of an input agree. Under G
# they are held equal at every step, no strategy does so and the first round
# finds none
add_repl_test(ltl_decisions-ltl_past_only_read_at_step_0
	"ltl (H (i1[t]:bv[1] = 1)) <-> (O (i1[t]:bv[1] = 1))"
	"LTL skeleton: [^\n]*__past_s0[^\n]*\n.*\n\nREALIZABLE\n"
	FAIL_REGEX "UNREALIZABLE|Error" REQUIRES ltlsynt bv
	ENV TAU_LTL_FIXPOINT_ROUTE=off)
add_repl_test(ltl_decisions-ltl_past_under_always_held_at_every_step
	"ltl G ((H (i1[t]:bv[1] = 1)) <-> (O (i1[t]:bv[1] = 1)))"
	"LTL skeleton: \\(G\\([^\n]*\n\nFirst round: ltlsynt found no strategy\n\nUNREALIZABLE\n"
	FAIL_REGEX "Strategy:|not the first round|Error" REQUIRES ltlsynt bv
	ENV TAU_LTL_FIXPOINT_ROUTE=off)

# normal forms keep U / R / W / S / T as opaque literals
add_repl_test(ltl_decisions-dnf_keeps_until
	"dnf (o1[t] = 1 || o2[t] = 1) until (o3[t] = 1)"
	"\\(o1\\[t\\]:tau = 1 \\|\\| o2\\[t\\]:tau = 1\\) U o3")
# a semantic operator is refused below && (test_repl-semantic_operators.cmake)
add_repl_test(ltl_decisions-dnf_refuses_a_nested_semantic_complement
	"dnf (-(G o1[t] = 1)) && (G o2[t] = 1)"
	"allowed only at the top level of a specification" NO_FAIL_REGEX NO_TRACE)

# U binds tighter than || in the grammar: the printer keeps the operand
add_repl_test(ltl_decisions-print_until_operand
	"nnf (o1[t] = 1 || o3[t] = 1) until (o2[t] = 1)"
	"\\(o1\\[t\\]:tau = 1 \\|\\| o3\\[t\\]:tau = 1\\) U o2")

# a decided operand folds: φ U F = F
add_repl_test(ltl_decisions-normalize_until_false_target
	"normalize (o1[t] = 1) until (o2[t] = 1 && o2[t] = 0)" ": F")

# the guard covers the whole G body, its lookback-free conjunct too: o1[0]
# is free, so the F can witness at step 0, and sat and realizable agree
add_repl_test(ltl_decisions-per_literal_guard_sat
	"sat (F (o1[t] = 0)) && (G ([t > 0] -> (o2[t] = o2[t-1] && o1[t] = 1)))" ": T")
add_repl_test(ltl_decisions-per_literal_guard_realizable
	"realizable (F (o1[t] = 0)) && (G ([t > 0] -> (o2[t] = o2[t-1] && o1[t] = 1)))" ": T" REQUIRES ltlsynt)

# max-consistency-subsets is retired and changes nothing: with 1, which
# skipped the checks of the consistency walk, the input tautology is decided
add_repl_test(ltl_decisions-consistency_option_has_no_effect
	"set max-consistency-subsets 1. realizable F ((i1[t] = i2[t]) || (i2[t] != i3[t]) || (i1[t] != i3[t]))"
	": T" REQUIRES ltlsynt
	ENV TAU_LTL_FIXPOINT_ROUTE=off)

# a binary temporal or negated operand of U is wrapped, so the print
# re-parses as the same tree; entered without a command, since a
# normalizing command pushes the negation inward
add_repl_test(ltl_decisions-print_wraps_negated_until_operand
	"(!((o1[t] = 1) && (o3[t] = 1))) until (o2[t] = 1)"
	"\\(!\\(o1\\[t\\] = 1 && o3\\[t\\] = 1\\)\\) U o2")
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

# A rational between two named points is decided: realizable reads some
# value of each point, and c < d leaves room for o1.
add_repl_test(ltl_decisions_cmd-atom_between_named_points_is_decided
	"realizable F(o1[t]:qlt > {c}:qlt && o1[t]:qlt < {d}:qlt)"
	"%1: T"
	FLAGS -c false NO_TRACE FAIL_REGEX "UNKNOWN|Error" REQUIRES ltlsynt qlt)
# Beside that atom, the untils of the earlier case are unrealizable: the
# environment can keep i1, and so o3, away from 1 forever.
add_repl_test(ltl_decisions_cmd-untils_beside_named_points_are_unrealizable
	"realizable ((o1[t] | o2[t] = 1) until (o3[t] = 1)) && ((o1[t] & o2[t] = 0) until (o3[t] = 1)) && ((o1[t] = o2[t]) until (o3[t] = 1)) && always (o3[t] = i1[t]) && F(o5[t]:qlt > {c}:qlt && o5[t]:qlt < {d}:qlt)"
	"%1: F"
	FLAGS -c false --max-consistency-subsets 1 NO_TRACE FAIL_REGEX "UNKNOWN|Error" REQUIRES ltlsynt qlt)
# A functional quantifier over bitvector arithmetic is decided: the meet of
# o1 + x over x is 0, so the spec asks for i1 = 0 once, which the
# environment can refuse forever.
add_repl_test(ltl_decisions_cmd-fall_over_arithmetic_is_decided
	"realizable F((fall x (o1[t]:bv[8] + x:bv[8])) = i1[t]:bv[8])"
	"%1: F"
	FLAGS -c false NO_TRACE FAIL_REGEX "UNKNOWN|Error" REQUIRES ltlsynt bv)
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
# over infinite traces a later fixed step compared with step t under since
# reads its held copy and, before its step, the value ahead, which delays
# the clause, whatever ltl-fixed-step-split-max-bits says: the option
# splits a fixed step into its values over finite traces only.
add_repl_test(ltl_decisions-fixed_step_beside_t_under_since_split
	"realizable G((o1[t]:bv[1] = i1[1]:bv[1]) S (o2[t]:bv[1] = 1))"
	": T" FAIL_REGEX "forward reference|UNKNOWN" REQUIRES ltlsynt)
# a 2-bit fixed step under since reads its held copy too: split into its
# values, an unoptimized build needed more than a minute for this game.
add_repl_test(ltl_decisions-fixed_step_beside_t_under_since_split_two_bits
	"realizable F(o2[t]:bv[2] = {1}) && G((o1[t]:bv[2] = i1[1]:bv[2]) S (o2[t]:bv[2] = {1}))"
	": T" FAIL_REGEX "forward reference|UNKNOWN" REQUIRES ltlsynt)
# The split of a fixed step into its values put each value, a bf, where
# the stream's variable was, leaving a bf inside a bf; the bitvector
# widening pass read a child of the value there and crashed. Over infinite
# traces these read the held copy now, and the finite case keeps the split.
add_repl_test(ltl_decisions-fixed_step_split_under_widening
	"sat G((o1[t]:bv[1] = i1[1]:bv[1]) S (o2[t]:bv[1] = 1))"
	": T" FLAGS --bv-widening true REQUIRES ltlsynt)
add_repl_test(ltl_decisions-fixed_step_split_two_bits_under_widening
	"realizable F(o2[t]:bv[2] = {1}) && G((o1[t]:bv[2] = i1[1]:bv[2]) S (o2[t]:bv[2] = {1}))"
	": T" FLAGS --bv-widening true TIMEOUT 30 REQUIRES ltlsynt)
add_repl_test(ltl_decisions-fixed_step_split_under_widening_finite
	"realizable G((o1[t]:bv[1] = i1[1]:bv[1]) S (o2[t]:bv[1] = 1))"
	": T" FLAGS --bv-widening true ENV TAU_LTL_SEMANTICS=finite
	REQUIRES ltlsynt)
# The same nested values left the data game an atom it could not decide:
# under a data game of one node, run found no solution at step 0. run reads
# infinite traces, so it reads the held copy now. The strategy of that copy
# reads i1 at every step, from step 0 on: each prompt gets a 1, and the
# prompt of step 3 may stand between its heading and its outputs.
add_multiline_repl_test(ltl_decisions-fixed_step_split_run
	"i1\\[1\\] : bv\\[1\\] := 1.*Execution step: 3\n+(i1\\[3\\] : bv\\[1\\] := 1\n+)?(o1\\[3\\] := 1|o1\\[3\\] := 0\n+o2\\[3\\] := 1)\n"
	FAIL_REGEX "No solution found|UNKNOWN|Error"
	STDIN "run 4 steps G((o1[t]:bv[1] = i1[1]:bv[1]) S (o2[t]:bv[1] = 1)).\\n1\\n1\\n1\\n1\\nq\\n"
	ENV TAU_LTL_FIXPOINT_ROUTE=off TAU_TEST_DATA_GAME_MAX_NODES=1 REQUIRES ltlsynt)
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
# and can, while it cannot read i1[2] then. Over infinite traces the option
# changes nothing: one bit at the default and at 0, and three bits, past
# the default, all read the held copy.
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
# Over finite traces a wider one reads its held copy too, and is never
# answered T: the environment sets i2[0] = 0, so the since holds at step 0
# on every trace, which a clause delayed past a trace that ends there would
# not ask. Over finite traces no clause is delayed; it was refused.
add_repl_test(ltl_decisions-fixed_step_beside_t_under_since_finite_three_bits
	"realizable G(!((o1[t]:bv[3] = i1[1]:bv[3]) S (i2[t]:bv[3] = {0}:bv[3])))"
	": F" FAIL_REGEX ": T|not supported|UNKNOWN"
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
# the run reads i1[1] once and repeats it, and never prints the held copy;
# the strategy meets the eventuality at step 2 or 3
add_multiline_repl_test(ltl_decisions-fixed_and_relative_comparison_run
	"i1\\[1\\] : bv\\[2\\] := \\{3\\}.*o3\\[[23]\\] := 3"
	FAIL_REGEX "o__ltl|UNKNOWN|Error"
	STDIN "run 4 steps G(F(o3[t]:bv[2] = i1[1]:bv[2])) && G(o2[t]:bv[2] = o3[t]:bv[2]).\\n{3}\\nq\\n"
	REQUIRES ltlsynt)

# Propositions over the named qlt endpoint {b}, a value the specification
# leaves open. m1 asks o1 between {b} and {0} infinitely often and o2 between
# {1} and {b} always, which needs b < 0 and b > 1, so no trace satisfies it
# (F). m1v is the negation of m1's formula, so it is valid (T). The
# propositions over o1 and over o2 share only {b}. Under subformulas and
# hybrid they interact through that name alone. The check of each comparison
# over {b} alone stays undecided, and each is a check of outputs, so it must
# not turn the verdict into UNKNOWN. With the sbf conjunct the data game gives
# no verdict, and the abstraction decides. Under atoms m1v is still UNKNOWN,
# so it runs under subformulas and hybrid only.
set(_named_m1 "sat always sometimes (o1[t]:qlt > {b}:qlt && o1[t]:qlt < {0}:qlt) && always (o2[t]:qlt < {b}:qlt && o2[t]:qlt > {1}:qlt) && always sometimes (o3[t]:sbf = 1)")
set(_named_m1v "valid sometimes always (o1[t]:qlt <= {b}:qlt || o1[t]:qlt >= {0}:qlt) || sometimes (o2[t]:qlt >= {b}:qlt || o2[t]:qlt <= {1}:qlt) || sometimes always (o3[t]:sbf = 0)")
# The closing line of an undecided decision. A decided run may still print
# the undecided checks as warnings, which end in "satisfiability could not be
# decided" and name no verdict.
set(_undecided_verdict "UNKNOWN:[^\n]*(realizability|validity)[^\n]*could not be decided|UNKNOWN: the synthesis backend failed")
foreach(_mode atoms subformulas hybrid)
	add_repl_test(ltl_decisions-qlt_named_endpoint_m1_${_mode}
		"${_named_m1}" "%1: F"
		FLAGS --ltl-propositions ${_mode}
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|${_undecided_verdict}|%1: T"
		REQUIRES ltlsynt qlt)
endforeach()
foreach(_mode subformulas hybrid)
	add_repl_test(ltl_decisions-qlt_named_endpoint_m1v_${_mode}
		"${_named_m1v}" "%1: T"
		FLAGS --ltl-propositions ${_mode}
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|${_undecided_verdict}|%1: F"
		REQUIRES ltlsynt qlt)
endforeach()

# An output atom whose check normalization cannot decide: whether some o4
# meets (fall x (o4 + x)) = 0. The other conjuncts ask o1 > o2 infinitely
# often and o2 > o1 always, which no trace meets, whatever that atom is. So
# sat and realizable answer F, and valid of the negation answers T. With the
# bv[4] conjunct the data game gives no verdict, and the abstraction decides.
# A check of an output read as feasible only leaves the system a move more,
# so it must not turn the abstraction's loss into UNKNOWN.
set(_undecided_output_order "always sometimes (o1[t]:bv[8] > o2[t]:bv[8]) && always (o2[t]:bv[8] > o1[t]:bv[8]) && always ((fall x (o4[t]:bv[8] + x:bv[8])) = {0})")
set(_undecided_output_sat "sat ${_undecided_output_order} && always sometimes (o3[t]:bv[4] = {1}:bv[4])")
set(_undecided_output_realizable "realizable ${_undecided_output_order} && always sometimes (o3[t]:bv[4] = i3[t]:bv[4])")
set(_undecided_output_valid "valid sometimes always (o1[t]:bv[8] <= o2[t]:bv[8]) || sometimes (o1[t]:bv[8] >= o2[t]:bv[8]) || sometimes ((fall x (o4[t]:bv[8] + x:bv[8])) != {0}) || sometimes always (o3[t]:bv[4] != {1}:bv[4])")
set(_undecided_output_sat_verdict F)
set(_undecided_output_realizable_verdict F)
set(_undecided_output_valid_verdict T)
foreach(_form sat realizable valid)
	if(_undecided_output_${_form}_verdict STREQUAL "F")
		set(_other T)
	else()
		set(_other F)
	endif()
	foreach(_mode atoms subformulas hybrid)
		add_repl_test(ltl_decisions-undecided_output_check_bv_${_form}_${_mode}
			"${_undecided_output_${_form}}" "%1: ${_undecided_output_${_form}_verdict}"
			FLAGS --ltl-propositions ${_mode}
			FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|${_undecided_verdict}|%1: ${_other}"
			REQUIRES ltlsynt bv)
	endforeach()
endforeach()

# A qlt constant holds one rational, so a negated order atom is always
# between two points and reads as the reversed strict one: `o !<= {0}` is
# 0 < o and `{2} !<= o` is o < 2. The two are strict edges of the order graph
# that leave room between 0 and 2, and the spec holds at o = 1. (A set such
# as {[0,2]} is no qlt constant; it is refused when parsed.)
add_repl_test(ltl_decisions-qlt_negated_order_both_sides
	"realizable G F (o1[t]:qlt !<= {0}:qlt && {2}:qlt !<= o1[t]:qlt)"
	": T" REQUIRES ltlsynt)
# between the same two points the reversals contradict each other
add_repl_test(ltl_decisions-qlt_negated_point_order_still_contradicts
	"realizable G F (o1[t]:qlt !<= {1}:qlt && {1}:qlt !<= o1[t]:qlt)"
	": F" REQUIRES ltlsynt)

# Three rules beside a comparison at a fixed step. The step counter takes that
# comparison out, and the rules left are the one proposition they were recorded
# as, however the formula nested them: `ltl` refused the formula.
set(_fixed_rules "(i1[t]:sbf = 1 -> o1[t]:sbf = 1) && (i1[t]:sbf = 0 -> o1[t]:sbf = 0)")
foreach(_rules "o3[t]:sbf = 0" "o3[t]:sbf = 0 && o4[t]:sbf = 0")
	string(LENGTH "${_rules}" _n)
	add_repl_test(ltl_decisions-fixed_step_beside_rules_${_n}
		"ltl (always (${_fixed_rules} && ${_rules} && o8[2]:sbf = 0)) && (sometimes o5[t]:sbf = 1)"
		"[^N]REALIZABLE" FAIL_REGEX "REFUSED|UNREALIZABLE|no proposition" REQUIRES ltlsynt)
	add_repl_test(ltl_decisions-fixed_step_against_rules_${_n}
		"ltl (always (${_fixed_rules} && ${_rules} && o3[2]:sbf = 1)) && (sometimes o5[t]:sbf = 1)"
		"UNREALIZABLE" FAIL_REGEX "REFUSED|no proposition" REQUIRES ltlsynt)
endforeach()

# Two values of type tau are compared while the comparisons of a formula are
# sorted, a decision of its own with comparisons of its own. It left them to the
# formula around it, which then stayed undecided when a value reads a stream the
# formula reads too (o1), and was decided when it reads another one (o17).
foreach(_o "o1" "o17")
	set(_value "{ (always (i1[t]:sbf = 1 -> ${_o}[t]:sbf = 1)) && (always sometimes ${_o}[t]:sbf = 1) && (always (all x:sbf (sometimes (i2[t]:sbf = x)))) }:tau")
	set(_set "{ (always ((i1[t]:sbf = 1 -> o1[t]:sbf = 1) && o4[t]:sbf = 0 && (o9[t]:tau = ${_value} || o3[t]:sbf = 0))) && (always sometimes o6[t]:sbf = 1) && (always sometimes (o9[t]:tau = { always o7[t]:sbf = 0 }:tau || o5[t]:sbf = 0)) && o8[2]:tau = 0 }:tau")
	add_repl_test(ltl_decisions-value_reads_${_o}
		"valid ${_set} <= { always sometimes o6[t]:sbf = 1 }:tau"
		"%1: T[\r\n]" NO_TRACE FAIL_REGEX "%1: F|UNKNOWN|could not" REQUIRES ltlsynt)
	add_repl_test(ltl_decisions-value_reads_${_o}_not_below
		"valid ${_set} <= { always o5[t]:sbf = 0 }:tau"
		"%1: F[\r\n]" NO_TRACE FAIL_REGEX "%1: T|UNKNOWN|could not" REQUIRES ltlsynt)
endforeach()

# Such a quantifier leaves where its scope reads the step alone, also beside a
# conjunct whose quantifier the simplification of comparisons has already taken
# away: `o1[t] = x` holds for some x at every step.
add_repl_test(ltl_decisions-quantifier_beside_one_that_folds_leaves
	"sat (G (all x:sbf (o1[t]:sbf != 0))) && (G (F (ex x:sbf (o1[t]:sbf = x))))"
	"%1: T[\r\n]" NO_TRACE FAIL_REGEX "%1: F|has no proposition|Error")

# Colours are for the reader: no text the engine reads again holds them. The
# second question holds the value of i1[0] in a stream of its own.
foreach(_question
	"(always o1[t]:bv[2] = 1) &&& (always o1[t] = 1)"
	"always o3[t]:bv[2] = i1[0]:bv[2]")
	string(MD5 _id "${_question}")
	string(SUBSTRING "${_id}" 0 4 _id)
	add_raw_repl_test(ltl_decisions-highlighting_changes_no_answer_${_id}
		"${TAU_RUN} --benchmarks false -e 'set color on. set highlighting on. realizable ${_question}' 2>&1 | sed \"s/$(printf '\\033')\\[[0-9;]*m//g\""
		"%1: T" FAIL_REGEX "rror|Unable" REQUIRES bv ltlsynt)
endforeach()
