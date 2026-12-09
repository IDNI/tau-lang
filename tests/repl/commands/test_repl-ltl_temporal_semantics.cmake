#
# Where the LTL pipeline places a formula in time: fixed-position atoms under
# the step counter, time constraints, top-level clauses and past operators.
# Each case has one right verdict over bv[1]; the conjuncts carry outer
# parentheses for the reader.
#

# A fixed-position atom read by two hoisted conjuncts of different depths
# stands for a different step's data in each: `i1[1]` is `i1[t]` at step 1
# and `i1[t-2]` at step 3. The extra conjunct is satisfiable with
# `o2[1] = 0`, so it changes no verdict, in either position.
add_repl_test(ltl_temporal-shared_positional_atom_first_unrealizable
	"realizable (G(i1[1]:bv[1] = 0 || o2[1]:bv[1] = 0)) && (G(i1[1]:bv[1] = 0 || i1[3]:bv[1] != 0)) && (F(o3[t]:bv[1] = 1))"
	": F" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-shared_positional_atom_second_unrealizable
	"realizable (G(i1[1]:bv[1] = 0 || i1[3]:bv[1] != 0)) && (G(i1[1]:bv[1] = 0 || o2[1]:bv[1] = 0)) && (F(o3[t]:bv[1] = 1))"
	": F" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-shared_positional_atom_first_realizable
	"realizable (G(i1[1]:bv[1] = 0 || o2[1]:bv[1] = 0)) && (G(i1[1]:bv[1] = 0 || o3[2]:bv[1] = 0)) && (G(o3[2]:bv[1] != 0 || i1[1]:bv[1] != 0)) && (F(o4[t]:bv[1] = 1))"
	": T" REQUIRES ltlsynt)

# A time constraint in a hoisted conjunct varies with the step while its
# fixed-position atoms do not: `G([t = 0] || i1[1] = 0)` asks `i1[1] = 0`
# at every step but the first, and the environment can refuse it.
add_repl_test(ltl_temporal-hoisted_time_constraint_input_unrealizable
	"realizable (G([t = 0] || i1[1]:bv[1] = 0)) && (F(o3[t]:bv[1] = 1))"
	": F" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-hoisted_time_constraint_output_realizable
	"realizable (G([t = 0] || o2[1]:bv[1] = 0)) && (F(o3[t]:bv[1] = 1))"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-hoisted_time_constraint_later_step_unrealizable
	"realizable (G([t > 5] || i1[1]:bv[1] = 0)) && (F(o3[t]:bv[1] = 1))"
	": F" REQUIRES ltlsynt)

# Time constraints under full-LTL operators read the absolute step, through
# the same step guards as the lookback warm-ups.
add_repl_test(ltl_temporal-time_constraint_beside_eventually_always
	"sat (G([t = 0] -> o1[t]:bv[1] = 0)) && (F(G(o1[t]:bv[1] = 1)))"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-time_constraint_until_exact_step
	"realizable ((o1[t]:bv[1] = 0) U (o1[t]:bv[1] = 1 && [t = 3])) && (G([t != 3] -> o1[t]:bv[1] = 0))"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-time_constraint_until_too_early
	"sat ((o1[t]:bv[1] = 0) U (o1[t]:bv[1] = 1 && [t < 2])) && (G([t < 2] -> o1[t]:bv[1] = 0))"
	": F" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-time_constraint_numeral_left_until_too_early
	"sat ((o1[t]:bv[1] = 0) U (o1[t]:bv[1] = 1 && [2 > t])) && (G([t < 2] -> o1[t]:bv[1] = 0))"
	": F" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-time_constraint_until_run
	"run 5 steps ((o1[t]:bv[1] = 0) U (o1[t]:bv[1] = 1 && [t = 3])) && (G([t != 3] -> o1[t]:bv[1] = 0))"
	"o1\\[3\\] := 1" REQUIRES ltlsynt)

# The operands of a past operator are scoped like those of until: the ψ of
# `φ S ψ` is a witness, which a lookback keeps from firing before the past it
# reads exists, so the environment can keep `i1` away from 1 forever.
add_repl_test(ltl_temporal-since_lookback_witness_unrealizable
	"realizable G((o1[t]:bv[2] = 1) S (i1[t-1]:bv[2] = 1))"
	": F" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-since_lookback_witness_bv1_unrealizable
	"realizable G((o1[t]:bv[1] = 1) S (i1[t-1]:bv[1] = 1))"
	": F" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-since_lookback_output_witness_realizable
	"realizable G((o1[t]:bv[1] = 1) S (o2[t-1]:bv[1] = 1))"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-trigger_lookback_witness_realizable
	"realizable G((i1[t-1]:bv[1] = 1) T (o1[t]:bv[1] = 1))"
	": T" REQUIRES ltlsynt)

# A top-level past operator whose ψ reads a lookback holds at the first step
# its clause enforces, not at an absolute step 0 that would name o2[-1].
add_repl_test(ltl_temporal-run_top_level_since_lookback_in_psi
	"run 4 steps (o1[t]:bv[1] = 1) S (o2[t-1]:bv[1] = 1)"
	"o2\\[0\\] := 1" FAIL_REGEX "unsat|smaller than 0")
add_repl_test(ltl_temporal-run_top_level_trigger_lookback_in_psi
	"run 4 steps (o2[t]:bv[1] = 1) T (o1[t-1]:bv[1] = 1)"
	"o1\\[0\\] := 1" FAIL_REGEX "unsat|smaller than 0")
add_repl_test(ltl_temporal-run_since_beside_always_lookback_in_psi
	"run 4 steps (always (o3[t]:bv[1] = 1)) && ((o1[t]:bv[1] = 1) S (o2[t-1]:bv[1] = 1))"
	"o3\\[3\\] := 1" FAIL_REGEX "unsat|smaller than 0")

# A top-level conjunct without a future operator holds at every step, beside
# temporal conjuncts as alone. For a past formula `realizable`, `sat` and
# `run` therefore agree: `(o2 = 1) T (o1 = 1 && o1[t-1] = 0)` asks
# `o1 = 1 && o1[t-1] = 0` at every step, which no trace gives.
add_repl_test(ltl_temporal-top_level_trigger_invariant_realizable
	"realizable (o2[t]:bv[1] = 1) T (o1[t]:bv[1] = 1 && o1[t-1]:bv[1] = 0)"
	": F" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-top_level_trigger_invariant_sat
	"sat (o2[t]:bv[1] = 1) T (o1[t]:bv[1] = 1 && o1[t-1]:bv[1] = 0)"
	": F" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-top_level_trigger_invariant_run
	"run 3 steps (o2[t]:bv[1] = 1) T (o1[t]:bv[1] = 1 && o1[t-1]:bv[1] = 0)"
	"unsat|unrealizable" NO_FAIL_REGEX REQUIRES ltlsynt)
add_repl_test(ltl_temporal-top_level_since_invariant_realizable
	"realizable (o1[t]:bv[1] = 1) S (o2[t-1]:bv[1] = 1)"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-bare_atom_beside_weak_until
	"realizable (o2[t]:bv[1] = 1) && (G((o2[t]:bv[1] = 1) W (o1[t]:bv[1] = 1)))"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-bare_fixed_position_atom_beside_eventually
	"realizable (o1[1]:bv[1] = 1) && (F(o2[t]:bv[1] = 1))"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-bare_atom_contradicts_eventually
	"realizable (o2[t]:bv[1] = 0) && (F(o2[t]:bv[1] = 1))"
	": F" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-bare_input_atom_beside_eventually
	"realizable (i1[t]:bv[1] = 0) && (F(o2[t]:bv[1] = 1))"
	": F" REQUIRES ltlsynt)
# A bare conjunct beside a top-level until is an always statement too
# (README, "Lookback initialization", rule 1), and it joins the always part:
# it waits with that part for its deepest lookback.
add_repl_test(ltl_temporal-bare_atom_beside_top_level_until
	"sat ((o1[t]:bv[1] = 0) U (o1[t]:bv[1] = 1)) && (o1[t]:bv[1] = 0)"
	": F" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-bare_atom_holds_from_step_0_beside_until
	"sat (o1[t]:bv[1] = 1) && ((o3[t]:bv[1] = 0) U (o1[t]:bv[1] = 0))"
	": F" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-bare_atom_waits_with_the_always_part
	"sat (o1[t]:bv[1] = 1) && (G(o2[t-1]:bv[1] = 1)) && ((o3[t]:bv[1] = 0) U (o1[t]:bv[1] = 0))"
	": T" REQUIRES ltlsynt)

# A constant left operand leaves ψ read at the first step only: `T R ψ`,
# `F U ψ` and `F W ψ` are weaker than the always that a bare ψ means, so the
# growth that no bv[2] stream keeps up forever is satisfiable once. A past
# operator folds: `F S ψ` holds at every step, as ψ does.
add_repl_test(ltl_temporal-true_release_reads_first_step
	"sat T R (o3[t]:bv[2] > o3[t-1]:bv[2])" ": T" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-false_until_reads_first_step
	"sat F U (o3[t]:bv[2] > o3[t-1]:bv[2])" ": T" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-false_weak_until_reads_first_step
	"sat F W (o3[t]:bv[2] > o3[t-1]:bv[2])" ": T" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-false_since_holds_every_step
	"sat F S (o3[t]:bv[2] > o3[t-1]:bv[2])" ": F")
add_repl_test(ltl_temporal-true_release_beside_eventually
	"sat (T R (o1[t]:bv[1] = 0)) && (F (o1[t]:bv[1] != 0))" ": T" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-false_until_does_not_imply_always
	"valid (F U (o1[t]:bv[1] = 0)) -> (G (o1[t]:bv[1] = 0))" ": F" REQUIRES ltlsynt)

# `E χ` is asked from the deepest lookback χ reads, like any clause, so its
# root witness and its constraint meet: with no input E is A, and `o1 = 0`
# cannot happen beside `always o1 = 1`, at any step.
add_repl_test(ltl_temporal-ctl_star_root_E_with_lookback_unrealizable
	"fragment ctl_star. realizable (always o1[t]:bv[1] = 1) && E (sometimes (o1[t]:bv[1] = 0 && o2[t-1]:bv[1] = 0))"
	": F" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-ctl_star_root_E_with_lookback_sat
	"fragment ctl_star. sat (always o1[t]:bv[1] = 1) && E (sometimes (o1[t]:bv[1] = 0 && o2[t-1]:bv[1] = 0))"
	": F" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-ctl_star_root_E_input_lookback_unrealizable
	"fragment ctl_star. realizable (always o1[t]:bv[1] = 1) && E (sometimes (o1[t]:bv[1] = 0 && i1[t-1]:bv[1] = 0))"
	": F" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-ctl_star_root_E_input_lookback_realizable
	"fragment ctl_star. realizable (always (o1[t]:bv[1] = 1 || i1[t]:bv[1] = 1)) && E (sometimes (o1[t]:bv[1] = 0 && i1[t-1]:bv[1] = 0))"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-ctl_star_E_lookback_witness_realizable
	"fragment ctl_star. realizable E (sometimes (o1[t]:bv[1] = 1 && o2[t-1]:bv[1] = 0))"
	": T" REQUIRES ltlsynt)

# An E asked at every step has a witness path from each step, and two of
# them may need different inputs where they meet: the paths from oc = 0 ask
# i1 = 1 at every oc = 2, those from oc = 1 ask i1 = 0. One set of directions
# per E loses there; the tableau keeps one set per obligation, so the spec
# is realizable, as its split into two E is.
add_repl_test(ltl_temporal-ctl_star_E_under_always_paths_diverge_realizable
	"fragment ctl_star. realizable (always oc[t]:bv[2] = oc[t-1]:bv[2] + {1}:bv[2]) && (always E ((oc[t]:bv[2] = {0}:bv[2] -> always (oc[t]:bv[2] = {2}:bv[2] -> i1[t]:bv[1] = 1)) && (oc[t]:bv[2] = {1}:bv[2] -> always (oc[t]:bv[2] = {2}:bv[2] -> i1[t]:bv[1] = 0))))"
	": T" REQUIRES ltlsynt)
# sat decides the tableau reduction as realizable does, by the game: under
# a second in release, where the safety pipeline took 145 s.
add_repl_test(ltl_temporal-ctl_star_E_under_always_paths_diverge_sat
	"fragment ctl_star. sat (always oc[t]:bv[2] = oc[t-1]:bv[2] + {1}:bv[2]) && (always E ((oc[t]:bv[2] = {0}:bv[2] -> always (oc[t]:bv[2] = {2}:bv[2] -> i1[t]:bv[1] = 1)) && (oc[t]:bv[2] = {1}:bv[2] -> always (oc[t]:bv[2] = {2}:bv[2] -> i1[t]:bv[1] = 0))))"
	": T" TIMEOUT 120 REQUIRES ltlsynt)
# Past the tableau cap the witness paths share one set of directions again,
# and the losing reduction leaves the answer unknown.
add_repl_test(ltl_temporal-ctl_star_E_tableau_cap_unknown
	"fragment ctl_star. set ltl-ctl-star-tableau-max-states 1. realizable (always oc[t]:bv[2] = oc[t-1]:bv[2] + {1}:bv[2]) && (always E ((oc[t]:bv[2] = {0}:bv[2] -> always (oc[t]:bv[2] = {2}:bv[2] -> i1[t]:bv[1] = 1)) && (oc[t]:bv[2] = {1}:bv[2] -> always (oc[t]:bv[2] = {2}:bv[2] -> i1[t]:bv[1] = 0))))"
	"UNKNOWN" NO_FAIL_REGEX REQUIRES ltlsynt)
# Decided exactly both ways through the tableau: a witness state has read
# its own input, and an eventuality postponed forever is no witness.
add_repl_test(ltl_temporal-ctl_star_E_always_input_unrealizable
	"fragment ctl_star. realizable always E (G i1[t]:bv[1] = 1)" ": F" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-ctl_star_E_eventually_input_realizable
	"fragment ctl_star. realizable always E (F i1[t]:bv[1] = 1)" ": T" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-ctl_star_E_eventuality_never_met_unrealizable
	"fragment ctl_star. realizable (always o1[t]:bv[1] = 0) && (always E ((F o1[t]:bv[1] = 1) || (G i1[t]:bv[1] = 0)))"
	": F" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-ctl_star_E_two_eventualities_realizable
	"fragment ctl_star. realizable (always o1[t]:bv[1] = 0) && (always E ((G F i1[t]:bv[1] = 1) && (G F i1[t]:bv[1] = 0)))"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-ctl_star_E_weak_until_input_unrealizable
	"fragment ctl_star. realizable (always o1[t]:bv[1] = 0) && (always E ((i1[t]:bv[1] = 0) W (o1[t]:bv[1] = 1)))"
	": F" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-ctl_star_two_E_under_always_realizable
	"fragment ctl_star. realizable (always oc[t]:bv[2] = oc[t-1]:bv[2] + {1}:bv[2]) && (always ((E (oc[t]:bv[2] = {0}:bv[2] -> always (oc[t]:bv[2] = {2}:bv[2] -> i1[t]:bv[1] = 1))) && (E (oc[t]:bv[2] = {1}:bv[2] -> always (oc[t]:bv[2] = {2}:bv[2] -> i1[t]:bv[1] = 0)))))"
	": T" REQUIRES ltlsynt)

# A past operator inside a clause that reads t-1: the clause starts at step 1,
# so these agree with the same clause without `historically`.
add_repl_test(ltl_temporal-historically_in_lookback_clause_two_goals
	"realizable (always (historically (o1[t]:bv[1] = o1[t-1]:bv[1]))) && (sometimes o1[t]:bv[1] = 1) && (sometimes o1[t]:bv[1] = 0)"
	": F" REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-historically_in_lookback_clause_warm_up_goal
	"realizable (always (historically (o1[t]:bv[1] = i1[t-1]:bv[1]))) && (sometimes o1[t]:bv[1] = 1)"
	": T" REQUIRES ltlsynt bv)
# `once` of an input inside a clause reading t-1 sees the warm-up step: i1[0]
# is 1, so o1 is 1 from step 1 on
add_multiline_repl_test(ltl_temporal-once_in_lookback_clause_run
	"i1\\[0\\][^\n]*1\n.*o1\\[1\\] := 1.*o1\\[2\\] := 1.*o1\\[3\\] := 1"
	STDIN "run 4 steps always (o2[t]:bv[1] = o2[t-1]:bv[1] && ((once (i1[t]:bv[1] = 1)) -> o1[t]:bv[1] = 1) && ((!(once (i1[t]:bv[1] = 1))) -> o1[t]:bv[1] = 0)).\\n1\\n0\\n0\\nq\\nq\\n"
	REQUIRES ltlsynt bv)
# `once` holds through the warm-up step o3[0] = 1 that the lookback leaves
# free: realizable says so, and the run plays it.
add_multiline_repl_test(ltl_temporal-once_through_warm_up_step_runs
	"o3\\[0\\] := 1.*o3\\[1\\] := 0.*o3\\[2\\] := 0"
	STDIN "run 3 steps always (o2[t]:bv[1] = o2[t-1]:bv[1] && o3[t]:bv[1] = 0 && (once (o3[t]:bv[1] = 1))).\\nq\\nq\\n"
	FAIL_REGEX "no solvable alternative|Error" REQUIRES ltlsynt bv)

# A formula without a future operator is an invariant, which `valid` reads
# under its negation: a trace that breaks it at any step refutes it.
add_repl_test(ltl_temporal-valid_past_invariant_output
	"valid (H(o1[t]:bv[1] = 0)) || (H(o1[t]:bv[1] = 1))" ": F"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-valid_past_invariant_input
	"valid (H(i1[t]:bv[1] = 0)) || (H(i1[t]:bv[1] = 1))" ": F"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-valid_past_invariant_lookback
	"valid (O(o1[t-1]:bv[1] = 0)) || (O(o1[t]:bv[1] = o1[t-1]:bv[1]))" ": F"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-valid_past_invariant_implication
	"valid (O(i1[t]:bv[1] = 1)) -> (H(i1[t]:bv[1] = 1))" ": F"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-valid_past_invariant_holds
	"valid H((o1[t]:bv[1] = 1) || (o1[t]:bv[1] = 0))" ": T"
	REQUIRES ltlsynt bv)

# A bare conjunct holds at every step beside a past clause too; any other
# connective keeps the scope check.
add_repl_test(ltl_temporal-bare_conjunct_beside_once
	"sat (o1[t]:bv[1] = 1) && (O (o2[t]:bv[1] = 1))" ": T"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-bare_conjunct_beside_since
	"sat (o1[t]:bv[1] = 1) && ((o2[t]:bv[1] = 1) S (o1[t]:bv[1] = 1))" ": T"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-bare_conjunct_beside_once_realizable
	"realizable (o1[t]:bv[1] = 1) && (O (o2[t]:bv[1] = 1))" ": T"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-bare_conjunct_holds_at_every_step
	"sat (o1[t]:bv[1] = 1) && (O (o1[t]:bv[1] = 0))" ": F"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-bare_disjunct_beside_once_refused
	"sat (o1[t]:bv[1] = 1) || (O (o2[t]:bv[1] = 1))" "must be scoped"
	REQUIRES ltlsynt bv NO_FAIL_REGEX)
# The reason is a message, not a metric: no value column before its value.
add_repl_test(ltl_temporal-unscoped_atom_reason_is_a_message
	"sat (o1[t]:bv[1] = 1) || (F (o2[t]:bv[1] = 1))"
	"must be scoped by a temporal quantifier \\(value=o1\\[t\\]"
	FAIL_REGEX "quantifier: +0|transformed formula" REQUIRES bv)

# An operand of a past operator that holds a past operator reads lookback k as
# a whole: it cannot witness, or be asked, before step k.
add_repl_test(ltl_temporal-nested_past_witness_once_historically
	"realizable O(H(i1[t-1]:bv[2] != {0}:bv[2]))" ": F"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-nested_past_witness_always
	"realizable G(O(H(i1[t-1]:bv[2] != {0}:bv[2]))) && G(o1[t]:bv[2] = i1[t]:bv[2])" ": F"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-nested_past_witness_negated_once
	"realizable G(O(!(O(i1[t-1]:bv[2] = {0}:bv[2]))))" ": F"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-nested_past_obligation_warm_up
	"realizable H(O(o1[t-1]:bv[1] = 1))" ": T"
	REQUIRES ltlsynt bv)

# A forward index is a delay, which would choose the path of an E after the
# input of the step it is delayed to. With no input there is one path.
add_repl_test(ltl_temporal-forward_index_under_e_over_input_refused
	"fragment ctl_star. realizable E(i1[t+1]:bv[2] = {2}:bv[2])"
	"forward reference" REQUIRES ltlsynt bv NO_FAIL_REGEX)
add_repl_test(ltl_temporal-forward_index_under_e_beside_input_refused
	"fragment ctl_star. realizable (G(o1[t]:bv[1] = i1[t]:bv[1])) && (E(o1[t+1]:bv[1] = 1))"
	"forward reference" REQUIRES ltlsynt bv NO_FAIL_REGEX)
add_repl_test(ltl_temporal-forward_index_under_e_without_input
	"fragment ctl_star. realizable E(o1[t+1]:bv[1] = 1)" ": T"
	REQUIRES ltlsynt bv)

# A past operator over a future operand reads inputs not given yet. One an
# identity covers is rewritten away before the testers: `O (G χ)` is `G χ` at
# every step, so the first two are `(o1 = 1) W (G (i1 = 1))`, met by o1 = 1
# forever, and `(G (o1 = 1)) || (G (i1 = 1))`, met by its first disjunct; the
# third is `G (i1 = 1)`, which the environment breaks.
add_repl_test(ltl_temporal-past_over_future_persistent_under_weak_until
	"realizable (o1[t]:bv[1] = 1) W (O (G (i1[t]:bv[1] = 1)))" ": T"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_over_future_persistent_in_disjunction
	"realizable (G (o1[t]:bv[1] = 1)) || (O (G (i1[t]:bv[1] = 1)))" ": T"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_over_future_persistent_at_root
	"realizable O (G (i1[t]:bv[1] = 1))" ": F"
	REQUIRES ltlsynt bv)
# `O (F χ)` is `F χ` at step 0 and under a root-level always, where
# `G(α -> O ψ)` is `(!α) W ψ`: o1 = 0 forever meets it.
add_repl_test(ltl_temporal-past_over_future_once_sometimes_at_root
	"realizable O (F (i1[t]:bv[1] = 1))" ": F"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_over_future_separated_under_always
	"realizable G ((o1[t]:bv[1] = 1) -> O (F (i1[t]:bv[1] = 1)))" ": T"
	REQUIRES ltlsynt bv)
# No identity covers `O (F χ)` under a weak until or an equivalence, nor
# `S` over `F χ` beside a disjunct. Their testers are inputs the program does
# not see, fixed by their definitions, so each verdict is exact. `O (F χ)`
# holds at a step exactly when χ holds at some step, so the first formula
# means what its pure-future twin, the second, means: o1 = 1 forever meets
# both, and the third. The last asks o1 = 1 at step 1 exactly when i1 = 1 at
# some step, which the environment settles only later.
add_repl_test(ltl_temporal-past_over_future_uncovered_weak_until
	"realizable (o1[t]:bv[1] = 1) W (O (F (i1[t]:bv[1] = 1)))" ": T"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_over_future_uncovered_weak_until_twin
	"realizable (o1[t]:bv[1] = 1) W (F (i1[t]:bv[1] = 1))" ": T"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_over_future_uncovered_since
	"realizable G (((o2[t]:bv[1] = 1) S (F (i1[t]:bv[1] = 1))) || (o1[t]:bv[1] = 1))" ": T"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_over_future_uncovered_prediction
	"realizable G ([t > 0] -> ((o1[t]:bv[1] = 1) <-> O (F (i1[t]:bv[1] = 1))))" ": F"
	REQUIRES ltlsynt bv)
# after i1 = 1 at the step before, O (F (i1 = 1)) holds, and o1 = 1 follows;
# a tester the definition did not fix could be false there
add_repl_test(ltl_temporal-past_over_future_uncovered_definition_decides
	"realizable G ((i1[t-1]:bv[1] = 1) -> ((o1[t]:bv[1] = 1) <-> O (F (i1[t]:bv[1] = 1))))" ": T"
	REQUIRES ltlsynt bv)
# S over F and T over G of an input, beside an output the system sets at
# every step: o2 = 1 (or 3), or o1 = i1, meets each of the first four
# whatever the testers hold. The environment wins the next two: alone, the
# operator needs a 2 the environment never sends; as an equivalence, o2 must
# say at step 0 whether a 2 ever comes. The system's own testers decide the
# last, whose future operand reads o2.
foreach(_case
	"since_implies_output#G(((o1[t]:bv[2] = {1}:bv[2]) S F(i1[t]:bv[2] = {2}:bv[2])) -> o2[t]:bv[2] = {1}:bv[2])#T"
	"since_or_output#G(((o1[t]:bv[2] = {1}:bv[2]) S F(i1[t]:bv[2] = {2}:bv[2])) || o2[t]:bv[2] = {1}:bv[2])#T"
	"trigger_implies_output#G(((o1[t]:bv[2] = {1}:bv[2]) T G(i1[t]:bv[2] != {2}:bv[2])) -> o2[t]:bv[2] = {3}:bv[2])#T"
	"input_since_implies_copy#G(((i1[t]:bv[2] = {1}:bv[2]) S F(i1[t]:bv[2] = {2}:bv[2])) -> o1[t]:bv[2] = i1[t]:bv[2])#T"
	"since_alone#G((o1[t]:bv[2] = {1}:bv[2]) S F(i1[t]:bv[2] = {2}:bv[2]))#F"
	"since_equivalence#G(o2[t]:bv[2] = {1}:bv[2] <-> ((o1[t]:bv[2] = {1}:bv[2]) S F(i1[t]:bv[2] = {2}:bv[2])))#F"
	"since_over_output#G(((o1[t]:bv[2] = {1}:bv[2]) S F(o2[t]:bv[2] = i1[t]:bv[2])) -> o3[t]:bv[2] = {1}:bv[2])#T")
	string(REPLACE "#" ";" _parts "${_case}")
	list(GET _parts 0 _name)
	list(GET _parts 1 _formula)
	list(GET _parts 2 _verdict)
	add_repl_test(ltl_temporal-past_over_future_${_name}
		"realizable ${_formula}" ": ${_verdict}"
		REQUIRES ltlsynt bv)
endforeach()
add_repl_test(ltl_temporal-past_over_future_system_testers_win
	"realizable (O (G (o1[t]:bv[1] = 1))) && (G (o2[t]:bv[1] = i1[t]:bv[1]))" ": T"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_over_future_no_input
	"realizable O (G (o1[t]:bv[1] = 1))" ": T"
	REQUIRES ltlsynt bv)
# Over finite traces the system ends the trace, and a future operator in a
# past operand reads only the steps of the trace, also in a tester hidden
# from the system. The system answers a 1 of i1 with o2 = 1, and after two
# steps of 0 sets o1 = 1 and ends the trace: no step of it has i1 = 1. A 1
# after the end must not make `O (F (i1 = 1))` true at step 1.
add_repl_test(ltl_temporal-past_over_future_finite_hidden_tester
	"realizable F (((o1[t]:bv[1] = 1) && [t > 0] && !(O (F (i1[t]:bv[1] = 1)))) || ((i1[t]:bv[1] = 1) && (o2[t]:bv[1] = 1)))"
	"%1: T[\r\n]" NO_TRACE ENV TAU_LTL_SEMANTICS=finite
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%1: F|UNKNOWN"
	REQUIRES ltlsynt bv)
# The system's testers are tried first, and a loss of theirs decides
# nothing: no counter-strategy of that game is shown, on stderr
# (ltl-witness) or to `explain`, and `run`, which plays them, does not call
# the formula unrealizable. The one shown is the exact game's; with the
# tester hidden, its dual game, where the system sees the tester, has none.
add_repl_test(ltl_temporal-past_over_future_witness_of_a_win
	"set ltl-witness on. realizable (o1[t]:bv[1] = 1) W (O (F (i1[t]:bv[1] = 1)))"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|COUNTER-STRATEGY|UNKNOWN|%1: F"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_over_future_witness_of_the_exact_game
	"set ltl-witness on. realizable G ([t > 0] -> ((o1[t]:bv[1] = 1) <-> O (F (i1[t]:bv[1] = 1))))"
	"none: ltlsynt found the dual game unrealizable" NO_TRACE
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|__past_s|UNKNOWN|%1: T"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_over_future_explain_the_exact_game
	"explain G ([t > 0] -> ((o1[t]:bv[1] = 1) <-> O (F (i1[t]:bv[1] = 1))))"
	"no counter-strategy: ltlsynt found the dual game unrealizable" NO_TRACE
	FAIL_REGEX "__past_s|UNKNOWN|Error"
	REQUIRES ltlsynt bv)
add_multiline_repl_test(ltl_temporal-past_over_future_run_no_strategy
	"not executable: no strategy was synthesised"
	STDIN "run (o1[t]:bv[1] = 1) W (O (F (i1[t]:bv[1] = 1))).\\nq\\nq\\n"
	FAIL_REGEX "unrealizable|:= |UNKNOWN"
	REQUIRES ltlsynt bv)

# An eventuality with a lagged witness, triggered by an input. Whether the
# environment can block the witness `o1[t] = o1[t-1]` on the trigger step
# depends on the number of elements of the type. With two elements
# `o1[t] != i1[t]` dictates the output, so a `1` after a `0` both triggers and
# blocks, and the environment keeps blocking with `i1[t] = o1[t-1]` forever.
# With three or more the system never outputs 1, repeats its output whenever
# the input lets it and so meets every trigger on the spot; only the
# untriggered obligation loses, since the environment blocks from step 1 on.
add_repl_test(ltl_temporal-triggered_lagged_witness_two_elements_unrealizable
	"realizable (G(i1[t]:bv[1] = 1 -> F(o1[t]:bv[1] = o1[t-1]:bv[1]))) && (G(o1[t]:bv[1] != i1[t]:bv[1]))"
	": F" REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-order_triggered_lagged_witness_two_elements_unrealizable
	"realizable (G(o1[t]:bv[1] & i1[t]:bv[1]' = 0 -> F(o1[t]:bv[1] = o1[t-1]:bv[1]))) && (G(o1[t]:bv[1] != i1[t]:bv[1]))"
	": F" REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-triggered_lagged_witness_sbf_realizable
	"realizable (always (i1[t]:sbf = 1 -> sometimes o1[t]:sbf = o1[t-1]:sbf)) && (always o1[t]:sbf != i1[t]:sbf)"
	": T" REQUIRES ltlsynt sbf)
add_repl_test(ltl_temporal-untriggered_lagged_witness_sbf_unrealizable
	"realizable (sometimes o1[t]:sbf = o1[t-1]:sbf) && (always o1[t]:sbf != i1[t]:sbf)"
	": F" REQUIRES ltlsynt sbf)
add_repl_test(ltl_temporal-lagged_witness_alone_sbf_realizable
	"realizable sometimes o1[t]:sbf = o1[t-1]:sbf"
	": T" REQUIRES ltlsynt sbf)
add_repl_test(ltl_temporal-order_triggered_lagged_witness_sbf_realizable
	"realizable (always (o1[t]:sbf & i1[t]:sbf' = 0 -> sometimes o1[t]:sbf = o1[t-1]:sbf)) && (always o1[t]:sbf != i1[t]:sbf)"
	": T" REQUIRES ltlsynt sbf)
