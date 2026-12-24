#
# Where the LTL pipeline places a formula in time: fixed-position atoms under
# the step counter, time constraints, top-level clauses and past operators.
# Each case has one right verdict over bv[1]; the conjuncts carry outer
# parentheses for the reader.
#

# a refusal of a read before step 0, never a verdict
set(_ltl_zero_verdict ": [TF](\r|\n|$)|Assertion|Segmentation fault|terminate called")

# A bare atom or conjunct, one that reads t outside every temporal operator,
# is refused as too open: it is not read as an implicit always, and no
# verdict is given. `always A && B` is `(always A) && B`, so B is bare too.
set(_bare_open "too open[.] Time t occurs outside a temporal operator[.] Write G [(][.][.][.][)] around the formula or use an absolute step")
set(_bare_verdict "%[0-9]+: [TF]")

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
# A hoisted conjunct is asked from the step its clause starts at, as the
# rest of the clause is, so a time constraint in it has no effect before
# that step. Each always clause below reads t-1 and starts at step 1, where
# [t = 0] never holds and [t >= 1] always does.
add_repl_test(ltl_temporal-hoisted_time_constraint_before_clause_start
	"realizable (G(([t = 0] -> i1[0] = 0) && o2[t] = o2[t-1])) && (F(o3[t] = 1))"
	"o2\\[t-1\\][^ ]* at step 0 is a read before step 0" FAIL_REGEX "${_ltl_zero_verdict}" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-hoisted_time_constraint_beside_eventually_lookback
	"realizable G(([t >= 1] || i1[0] = 0) && F(o1[t-1] = 1))"
	"reads? before step 0" FAIL_REGEX "%1: [TF]|Assertion|Segmentation fault" REQUIRES ltlsynt)
# the case above is refused today; F is right: the open question
# `constraint_at_step_0_beside_a_goal_back` of ../regressions/time.txt
# the instance of the step the clause starts at is asked (every statement
# starts at step 0, so the clause is written with the forward read, whose
# shift must not move the time constraint off step 0)
add_repl_test(ltl_temporal-hoisted_time_constraint_at_clause_start_unrealizable
	"realizable (G(([t = 0] -> i1[0] = 0) && o2[t+1] = o2[t])) && (F(o3[t] = 1))"
	": F" FAIL_REGEX ": T" REQUIRES ltlsynt)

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
	"realizable G((o1[t+1]:bv[2] = 1) S (i1[t]:bv[2] = 1))"
	": F" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-since_lookback_witness_bv1_unrealizable
	"realizable G((o1[t+1]:bv[1] = 1) S (i1[t]:bv[1] = 1))"
	": F" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-since_lookback_output_witness_realizable
	"realizable G((o1[t+1]:bv[1] = 1) S (o2[t]:bv[1] = 1))"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-trigger_lookback_witness_realizable
	"realizable G((i1[t]:bv[1] = 1) T (o1[t+1]:bv[1] = 1))"
	": T" REQUIRES ltlsynt)

# A top-level past operator whose ψ reads a lookback holds at the first step
# its clause enforces, not at an absolute step 0 that would name o2[-1].
add_repl_test(ltl_temporal-run_top_level_since_lookback_in_psi
	"run 4 steps (o1[t]:bv[1] = 1) S (o2[t-1]:bv[1] = 1)"
	"reads? before step 0" FAIL_REGEX "Execution step|:= |Assertion|Segmentation fault")
add_repl_test(ltl_temporal-run_top_level_trigger_lookback_in_psi
	"run 4 steps (o2[t]:bv[1] = 1) T (o1[t-1]:bv[1] = 1)"
	"reads? before step 0" FAIL_REGEX "Execution step|:= |Assertion|Segmentation fault")
add_repl_test(ltl_temporal-run_since_beside_always_lookback_in_psi
	"run 4 steps (always (o3[t]:bv[1] = 1)) && ((o1[t]:bv[1] = 1) S (o2[t-1]:bv[1] = 1))"
	"reads? before step 0" FAIL_REGEX "Execution step|:= |Assertion|Segmentation fault")

# No implicit always: a top-level conjunct without a future operator is read
# at step 0 only, beside temporal conjuncts as alone. For a past formula
# `realizable` and `sat` therefore agree: `(o2 = 1) T (o1 = 1 && o1[t-1] =
# 0)`, its reads one step ahead, asks `o1[1] = 1 && o1[0] = 0` once, which a
# trace gives (read at every step, as `always`, no trace gives it). The run
# plays it, or refuses the top-level trigger whose right side reads back
# once the forward reads are moved (as the run of such a since above).
add_repl_test(ltl_temporal-top_level_trigger_step_0_realizable
	"realizable (o2[t+1]:bv[1] = 1) T (o1[t+1]:bv[1] = 1 && o1[t]:bv[1] = 0)"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-top_level_trigger_step_0_sat
	"sat (o2[t+1]:bv[1] = 1) T (o1[t+1]:bv[1] = 1 && o1[t]:bv[1] = 0)"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-top_level_trigger_step_0_run
	"run 3 steps (o2[t+1]:bv[1] = 1) T (o1[t+1]:bv[1] = 1 && o1[t]:bv[1] = 0)"
	"not supported yet|o1\\[1\\] := 1"
	FAIL_REGEX "unsat|unrealizable|Assertion|Segmentation fault" REQUIRES ltlsynt)
# under always it is the invariant no trace gives
add_repl_test(ltl_temporal-always_trigger_invariant_sat
	"sat G((o2[t+1]:bv[1] = 1) T (o1[t+1]:bv[1] = 1 && o1[t]:bv[1] = 0))"
	": F" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-top_level_since_step_0_realizable
	"realizable (o1[t+1]:bv[1] = 1) S (o2[t]:bv[1] = 1)"
	": T" REQUIRES ltlsynt)
# A bare atom beside a weak until is refused, not read as an always.
add_repl_test(ltl_temporal-bare_atom_beside_weak_until
	"realizable (o2[t]:bv[1] = 1) && (G((o2[t]:bv[1] = 1) W (o1[t]:bv[1] = 1)))"
	"${_bare_open}" FAIL_REGEX "${_bare_verdict}" NO_TRACE REQUIRES ltlsynt)
add_repl_test(ltl_temporal-bare_fixed_position_atom_beside_eventually
	"realizable (o1[1]:bv[1] = 1) && (F(o2[t]:bv[1] = 1))"
	": T" REQUIRES ltlsynt)
# Beside an eventually, a bare atom is refused, never read as an always that
# contradicts it, for an output atom and for an input atom.
add_repl_test(ltl_temporal-bare_atom_beside_eventually_refused
	"realizable (o2[t]:bv[1] = 0) && (F(o2[t]:bv[1] = 1))"
	"${_bare_open}" FAIL_REGEX "${_bare_verdict}" NO_TRACE REQUIRES ltlsynt)
add_repl_test(ltl_temporal-bare_input_atom_beside_eventually
	"realizable (i1[t]:bv[1] = 0) && (F(o2[t]:bv[1] = 1))"
	"${_bare_open}" FAIL_REGEX "${_bare_verdict}" NO_TRACE REQUIRES ltlsynt)
# A bare atom beside a top-level until is refused too: it was an always
# statement that joined the always part and waited with it for its deepest
# lookback, and is no longer read so.
add_repl_test(ltl_temporal-bare_atom_beside_top_level_until
	"sat ((o1[t]:bv[1] = 0) U (o1[t]:bv[1] = 1)) && (o1[t]:bv[1] = 0)"
	"${_bare_open}" FAIL_REGEX "${_bare_verdict}" NO_TRACE REQUIRES ltlsynt)
add_repl_test(ltl_temporal-bare_atom_beside_until_refused
	"sat (o1[t]:bv[1] = 1) && ((o3[t]:bv[1] = 0) U (o1[t]:bv[1] = 0))"
	"${_bare_open}" FAIL_REGEX "${_bare_verdict}" NO_TRACE REQUIRES ltlsynt)
add_repl_test(ltl_temporal-bare_atom_beside_always_lookback_and_until_refused
	"sat (o1[t]:bv[1] = 1) && (G(o2[t-1]:bv[1] = 1)) && ((o3[t]:bv[1] = 0) U (o1[t]:bv[1] = 0))"
	"${_bare_open}" FAIL_REGEX "${_bare_verdict}" NO_TRACE REQUIRES ltlsynt)

# A constant left operand leaves ψ read at the first step only: `T R ψ`,
# `F U ψ`, `F W ψ` and `F S ψ` are ψ at step 0, weaker than an always, so
# the growth that no bv[2] stream keeps up forever is satisfiable once.
add_repl_test(ltl_temporal-true_release_reads_first_step
	"sat T R (o3[t+1]:bv[2] > o3[t]:bv[2])" ": T" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-false_until_reads_first_step
	"sat F U (o3[t+1]:bv[2] > o3[t]:bv[2])" ": T" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-false_weak_until_reads_first_step
	"sat F W (o3[t+1]:bv[2] > o3[t]:bv[2])" ": T" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-false_since_reads_first_step
	"sat F S (o3[t+1]:bv[2] > o3[t]:bv[2])" ": T" REQUIRES ltlsynt)
# `F S ψ` (false since ψ) and `T T ψ` (true trigger ψ) equal ψ at every
# step, but at the top level the fold would leave ψ reading t outside every
# temporal operator, which is refused: the operator is kept there, and the
# formula is the statement of step 0 the user wrote (o1 at step 0).
add_repl_test(ltl_temporal-false_since_at_top_level_is_o1_at_step_0
	"valid (F S (o1[t]:bv[1] = 1)) <-> o1[0]:bv[1] = 1" ": T"
	FAIL_REGEX "too open|must be scoped|: F[\r\n]" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-false_since_at_top_level_holds_at_step_0_only
	"sat (F S (o1[t]:bv[1] = 1)) && G ([t > 0] -> o1[t]:bv[1] = 0)" ": T"
	FAIL_REGEX "too open|must be scoped|: F[\r\n]" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-false_since_at_top_level_contradicts_o1_0_at_step_0
	"sat (F S (o1[t]:bv[1] = 1)) && o1[0]:bv[1] = 0" ": F"
	FAIL_REGEX "too open|must be scoped|: T[\r\n]" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-true_trigger_at_top_level_is_o1_at_step_0
	"valid ((T) T (o1[t]:bv[1] = 1)) <-> o1[0]:bv[1] = 1" ": T"
	FAIL_REGEX "too open|must be scoped|: F[\r\n]" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-true_release_beside_eventually
	"sat (T R (o1[t]:bv[1] = 0)) && (F (o1[t]:bv[1] != 0))" ": T" REQUIRES ltlsynt)
add_repl_test(ltl_temporal-false_until_does_not_imply_always
	"valid (F U (o1[t]:bv[1] = 0)) -> (G (o1[t]:bv[1] = 0))" ": F" REQUIRES ltlsynt)



# A past operator inside a clause that reads t-1: the clause starts at step 1,
# so these agree with the same clause without `historically`.
# Every statement starts at step 0, where no constraint covers the read back.
# The first is F whatever o1[t-1] reads at step 0, and it is refused.
add_repl_test(ltl_temporal-historically_in_lookback_clause_two_goals
	"realizable (always (historically (o1[t]:bv[1] = o1[t-1]:bv[1]))) && (sometimes o1[t]:bv[1] = 1) && (sometimes o1[t]:bv[1] = 0)"
	"reads? before step 0" FAIL_REGEX ": [TF]|Assertion|Segmentation fault|terminate called" REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-historically_in_lookback_clause_warm_up_goal
	"realizable (always (historically (o1[t]:bv[1] = i1[t-1]:bv[1]))) && (sometimes o1[t]:bv[1] = 1)"
	"reads? before step 0" FAIL_REGEX "${_ltl_zero_verdict}" REQUIRES ltlsynt bv)
# `once` of an input inside a clause reading t-1 sees the warm-up step: i1[0]
# is 1, so o1 is 1 from step 1 on
add_multiline_repl_test(ltl_temporal-once_in_lookback_clause_run
	"reads? before step 0"
	STDIN "run 4 steps always (o2[t]:bv[1] = o2[t-1]:bv[1] && ((once (i1[t]:bv[1] = 1)) -> o1[t]:bv[1] = 1) && ((!(once (i1[t]:bv[1] = 1))) -> o1[t]:bv[1] = 0)).\\n1\\n0\\n0\\nq\\nq\\n"
	FAIL_REGEX "Execution step|:= |Assertion|Segmentation fault" REQUIRES ltlsynt bv)
# `once` holds through the warm-up step o3[0] = 1 that the lookback leaves
# free: realizable says so, and the run plays it.
add_multiline_repl_test(ltl_temporal-once_through_warm_up_step_runs
	"reads? before step 0|unsat"
	STDIN "run 3 steps always (o2[t]:bv[1] = o2[t-1]:bv[1] && o3[t]:bv[1] = 0 && (once (o3[t]:bv[1] = 1))).\\nq\\nq\\n"
	FAIL_REGEX "o3\\[0\\] :=|Assertion|Segmentation fault" REQUIRES ltlsynt bv)

# A formula without a future operator speaks of step 0 only (no implicit
# always), and `valid` reads it so under its negation: at step 0 `H` and `O`
# read step 0 alone, so the first, second and fourth are T. The third reads
# o1[1] beside o1[0], which a trace can break. Under `always` the first is
# F: a trace that breaks it at a later step refutes it.
# (The warning about such a part has `: Tau reads it` in it: a T is matched
# with its line end.)
add_repl_test(ltl_temporal-valid_past_step_0_output
	"valid (H(o1[t]:bv[1] = 0)) || (H(o1[t]:bv[1] = 1))" "%1: T[\r\n]"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-valid_past_step_0_input
	"valid (H(i1[t]:bv[1] = 0)) || (H(i1[t]:bv[1] = 1))" "%1: T[\r\n]"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-valid_past_step_0_lookback
	"valid (O(o1[t]:bv[1] = 0)) || (O(o1[t+1]:bv[1] = o1[t]:bv[1]))" ": F"
	REQUIRES ltlsynt bv)
# The same formula with one `once`, and its negation as `sat` reads it. The
# last three hold at step 0 and break at step 1, so an `always` around a part
# without a future operator would turn each of them into F: o1 = 1, 0; the
# same beside a fixed step; and o2 = 1, 0 with o1[1] = 0.
add_repl_test(ltl_temporal-valid_past_step_0_lookback_one_once
	"valid O(o1[t]:bv[1] = 0 || o1[t+1]:bv[1] = o1[t]:bv[1])" ": F"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-sat_past_step_0_lookback
	"sat (H(o1[t]:bv[1] = 1)) && (H(o1[t+1]:bv[1] != o1[t]:bv[1]))" "%1: T[\r\n]"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-sat_past_step_0_fixed_step
	"sat (H(o1[t]:bv[1] = 1)) && o1[1]:bv[1] = 0" "%1: T[\r\n]"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-sat_past_step_0_since
	"sat ((o1[t]:bv[1] = 1) S (o2[t]:bv[1] = 1)) && o1[1]:bv[1] = 0 && o2[1]:bv[1] = 0" "%1: T[\r\n]"
	REQUIRES ltlsynt bv)
# A part that shares no output with the others is decided on its own; the
# answer is the same with one and without one.
add_repl_test(ltl_temporal-sat_past_step_0_split_conjunction
	"sat H(o1[t]:bv[1] = 1) && H(o2[t]:bv[1] = 1) && o1[1]:bv[1] = 0" "%1: T[\r\n]"
	REQUIRES ltlsynt bv)
# i1[0] is known when o1[0] is chosen, and o1[1] = 0 asks nothing of i1[1].
# Under `always` the input i1[1] = 0 asks o1[1] = 1.
add_repl_test(ltl_temporal-realizable_past_step_0_fixed_step
	"realizable (H(i1[t]:bv[1] = 1 || o1[t]:bv[1] = 1)) && o1[1]:bv[1] = 0" "%1: T[\r\n]"
	REQUIRES ltlsynt bv)
# A since or a trigger that reads only ahead has its times under itself: it is
# not too open. At step 0 each of `O (o1[t+1] = 1)` and `H (o1[t+1] = 1)` says
# o1[1] = 1, and nothing of o1[0] and o1[2].
add_repl_test(ltl_temporal-past_only_ahead_once
	"sat O (o1[t+1]:bv[1] = 1)" "%1: T[\r\n]"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_only_ahead_once_valid
	"valid O (o1[t+1]:bv[1] = 1)" "%1: F[\r\n]"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_only_ahead_once_step_1
	"sat (O (o1[t+1]:bv[1] = 1)) && o1[1]:bv[1] = 0" "%1: F[\r\n]"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_only_ahead_once_other_steps
	"sat (O (o1[t+1]:bv[1] = 1)) && o1[0]:bv[1] = 0 && o1[2]:bv[1] = 0" "%1: T[\r\n]"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_only_ahead_once_says_step_1
	"valid (O (o1[t+1]:bv[1] = 1)) || o1[1]:bv[1] = 0" "%1: T[\r\n]"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_only_ahead_once_input
	"realizable O (i1[t+1]:bv[1] = 1)" "%1: F[\r\n]"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_only_ahead_once_follows_input
	"realizable O (o1[t+1]:bv[1] = i1[t+1]:bv[1])" "%1: T[\r\n]"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_only_ahead_historically_step_1
	"sat (H (o1[t+1]:bv[1] = 1)) && o1[1]:bv[1] = 0" "%1: F[\r\n]"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_only_ahead_historically_other_steps
	"sat (H (o1[t+1]:bv[1] = 1)) && o1[0]:bv[1] = 0 && o1[2]:bv[1] = 0" "%1: T[\r\n]"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_only_ahead_negated
	"sat !(O (o1[t+1]:bv[1] = 1)) && o1[1]:bv[1] = 1" "%1: F[\r\n]"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_only_ahead_nested
	"sat (O (O (o1[t+2]:bv[1] = 1))) && o1[2]:bv[1] = 0" "%1: F[\r\n]"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_only_ahead_since
	"sat ((o2[t+1]:bv[1] = 1) S (o1[t+1]:bv[1] = 1)) && o1[1]:bv[1] = 0" "%1: F[\r\n]"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_only_ahead_beside_always
	"sat (O (o1[t+1]:bv[1] = 1)) && (G (o2[t]:bv[1] = 1)) && o1[1]:bv[1] = 0" "%1: F[\r\n]"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_only_ahead_beside_always_other_steps
	"sat (O (o1[t+1]:bv[1] = 1)) && (G (o2[t]:bv[1] = 1)) && o1[0]:bv[1] = 0" "%1: T[\r\n]"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_only_ahead_under_or
	"sat ((O (o1[t+1]:bv[1] = 1)) || (G (o1[t]:bv[1] = 0))) && o1[1]:bv[1] = 0 && o1[2]:bv[1] = 1" "%1: F[\r\n]"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_only_ahead_run
	"run 3 steps (O (o1[t+1]:bv[1] = 1)) && o1[0]:bv[1] = 0" "o1\\[0\\] := 0.*o1\\[1\\] := 1"
	REQUIRES ltlsynt bv)
# The same with a statement in its operand, or beside it under a connective.
# `H (G (o1[t+1] = 1))` says that o1 is 1 from step 1 on.
add_repl_test(ltl_temporal-past_only_ahead_historically_always
	"sat (H (G (o1[t+1]:bv[1] = 1))) && o1[1]:bv[1] = 0" "%1: F[\r\n]"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_only_ahead_historically_always_later
	"sat (H (G (o1[t+1]:bv[1] = 1))) && o1[2]:bv[1] = 0" "%1: F[\r\n]"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_only_ahead_historically_always_step_0
	"sat (H (G (o1[t+1]:bv[1] = 1))) && o1[0]:bv[1] = 0" "%1: T[\r\n]"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_only_ahead_historically_always_valid
	"valid (H (G (o1[t+1]:bv[1] = 1))) -> !(o1[1]:bv[1] = 0)" "%1: T[\r\n]"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_only_ahead_implied
	"sat ((i1[1]:bv[1] = 1) || (G (o1[t]:bv[1] = 1))) -> (O (o1[t+1]:bv[1] = 1))" "%1: T[\r\n]"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_only_ahead_implied_by_always
	"sat ((G (o2[t]:bv[1] = 1)) -> (O (o1[t+1]:bv[1] = 1))) && (G (o2[t]:bv[1] = 1)) && o1[1]:bv[1] = 0" "%1: F[\r\n]"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_only_ahead_historically_always_run
	"run 3 steps H (G (o1[t+1]:bv[1] = 1))" "o1\\[1\\] := 1.*o1\\[2\\] := 1"
	REQUIRES ltlsynt bv)
# One that reads fixed steps or the clock only, beside a read ahead.
add_repl_test(ltl_temporal-past_fixed_step_beside_read_ahead
	"sat ((O (o1[0]:bv[1] = 1)) -> (G (o2[t+1]:bv[1] = 1))) && o1[0]:bv[1] = 1 && o2[1]:bv[1] = 0" "%1: F[\r\n]"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_fixed_step_negated_beside_read_ahead
	"sat (!(O (o1[0]:bv[1] = 1)) -> (G (o2[t+1]:bv[1] = 1))) && o1[0]:bv[1] = 1 && o2[1]:bv[1] = 0" "%1: T[\r\n]"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_fixed_step_historically_beside_read_ahead
	"sat ((H (o1[0]:bv[1] = 1)) || (G (o2[t+1]:bv[1] = 1))) && o1[0]:bv[1] = 0 && o2[1]:bv[1] = 0" "%1: F[\r\n]"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_clock_beside_read_ahead
	"sat ((O [t = 0]) -> (G (o2[t+1]:bv[1] = 1))) && o2[1]:bv[1] = 0" "%1: F[\r\n]"
	REQUIRES ltlsynt bv)
# A read at t that simplifies away does not take the start with it.
add_repl_test(ltl_temporal-past_read_now_simplifies_away
	"sat (H ((o2[t]:bv[1] = 1 && !(o2[t]:bv[1] = 1)) || o1[t+1]:bv[1] = 1)) && o1[1]:bv[1] = 0" "%1: F[\r\n]"
	REQUIRES ltlsynt bv)
# A since or a trigger that reads ahead beside an always statement: both start
# at step 0, whatever each of them reads. The since below asks o3[0] = 1, and
# the always statement o3[0] = 0.
foreach(_case
	"since|sat (G (o3[t]:bv[1] = 0)) && ((o2[t+1]:bv[1] = 1) S (o3[t]:bv[1] = 1))|F"
	"since_other_stream|sat (G (o1[t]:bv[1] = 0)) && ((o2[t+1]:bv[1] = 1) S (o3[t]:bv[1] = 1)) && o1[0]:bv[1] = 1|F"
	"since_met|sat (G (o1[t]:bv[1] = 0)) && ((o2[t+1]:bv[1] = 1) S (o3[t]:bv[1] = 1)) && o1[0]:bv[1] = 0|T"
	"trigger|sat (G (o3[t]:bv[1] = 1)) && ((o2[t+1]:bv[1] = 1) T (o3[t]:bv[1] = 0))|F"
	"trigger_met|sat (G (o3[t]:bv[1] = 0)) && ((o2[t+1]:bv[1] = 1) T (o3[t]:bv[1] = 0))|T"
	"once|sat (G (o3[t]:bv[1] = 0)) && (O (o3[t]:bv[1] = 1 && o2[t+1]:bv[1] = 1))|F"
	"sometimes|sat (F (o1[t]:bv[1] = 1)) && (G (o1[t]:bv[1] = 0)) && (O (o3[t]:bv[1] = 1 && o3[t+1]:bv[1] = 0))|F"
	"further_ahead|sat (G (o1[t+2]:bv[1] = o1[t])) && (O (o3[t+1]:bv[1] = 1)) && o3[1]:bv[1] = 0|F"
	"no_always|sat (O (o3[t+1]:bv[1] = 1)) && ((o2[t+2]:bv[1] = 1) S (o2[t]:bv[1] = 1)) && o3[1]:bv[1] = 0|F"
	"negated|sat (G (o3[t]:bv[1] = 0)) && !((o2[t+1]:bv[1] = 1) T (o3[t]:bv[1] = 0))|F"
	"realizable|realizable (G (o1[t]:bv[1] = 0)) && ((o2[t+1]:bv[1] = 1) S (o3[t]:bv[1] = 1)) && o1[0]:bv[1] = 1|F"
)
	string(REPLACE "|" ";" _parts "${_case}")
	list(GET _parts 0 _name)
	list(GET _parts 1 _command)
	list(GET _parts 2 _verdict)
	add_repl_test(ltl_temporal-past_ahead_beside_always_${_name}
		"${_command}" "%1: ${_verdict}[\r\n]" REQUIRES bv)
endforeach()
add_repl_test(ltl_temporal-past_ahead_beside_always_run
	"run 2 steps (G (o1[t]:bv[1] = 0)) && ((o2[t+1]:bv[1] = 1) S (o3[t]:bv[1] = 1)) && o1[0]:bv[1] = 1"
	"not executable: it is unrealizable" FAIL_REGEX "o1\\[0\\] := " REQUIRES bv)
# A time beside it, under no temporal operator, is still refused.
add_repl_test(ltl_temporal-past_only_ahead_beside_open_time
	"sat (O (o1[t+1]:bv[1] = 1)) || o2[t+1]:bv[1] = 1" "Specification is too open"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-sat_past_always_fixed_step
	"sat (G H(o1[t]:bv[1] = 1)) && o1[1]:bv[1] = 0" ": F"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-valid_past_step_0_implication
	"valid (O(i1[t]:bv[1] = 1)) -> (H(i1[t]:bv[1] = 1))" "%1: T[\r\n]"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-valid_past_step_0_holds
	"valid H((o1[t]:bv[1] = 1) || (o1[t]:bv[1] = 0))" "%1: T[\r\n]"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-valid_past_invariant_output
	"valid G((H(o1[t]:bv[1] = 0)) || (H(o1[t]:bv[1] = 1)))" ": F"
	REQUIRES ltlsynt bv)

# The scope of a formula is decided on the formula as written: one with a
# future operator holds at step 0, also when the past-over-future rewrite
# removes that operator. `O (G p)` is `G p`, so the equivalence holds at every
# step and the rewrite leaves `H([t = 0])`, which keeps the step-0 scope of
# the formula it came from and holds there.
add_repl_test(ltl_temporal-past_over_future_realizable_at_step_zero
	"realizable H([t = 0] && (O(G (o1[t]:bv[1] = 1)) <-> G (o1[t]:bv[1] = 1)))"
	"%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|%1: F"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_over_future_sat_at_step_zero
	"sat H([t = 0] && (O(G (o1[t]:bv[1] = 1)) <-> G (o1[t]:bv[1] = 1)))"
	"%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|%1: F"
	REQUIRES ltlsynt bv)
# Control: without a future operator the formula speaks of step 0 only (no
# implicit always), where [t = 0] holds; under always it fails at step 1.
add_repl_test(ltl_temporal-past_only_sat_at_step_zero
	"sat H([t = 0])" "%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|%1: F"
	REQUIRES ltlsynt)
add_repl_test(ltl_temporal-past_only_sat_under_always
	"sat G(H([t = 0]))" "%1: F[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|%1: T"
	REQUIRES ltlsynt)
# The program of that verdict keeps the scope too: it is built from the
# formula after the rewrite, and the remainder `H([t = 0])` held at every step
# would be unrealizable, so the self-check, which builds and runs the program,
# reported the verdict as an internal contradiction.
add_repl_test(ltl_temporal-past_over_future_program_at_step_zero
	"realizable H([t = 0] && (O(G (o1[t]:bv[1] = 1)) <-> G (o1[t]:bv[1] = 1)))"
	"%1: T[\r\n]"
	FLAGS --ltl-self-check-steps 64
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|contradicts itself|not executable|UNKNOWN|%1: F"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_over_future_program_sat_at_step_zero
	"sat H([t = 0] && (O(G (o1[t]:bv[1] = 1)) <-> G (o1[t]:bv[1] = 1)))"
	"%1: T[\r\n]"
	FLAGS --ltl-self-check-steps 64
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|contradicts itself|not executable|UNKNOWN|%1: F"
	REQUIRES ltlsynt bv)
# Control: a past-only formula with no future operator to remove is read at
# step 0 by the program path too (no implicit always): o1[0] = 1 meets it,
# and the self-check reads the program's trace at step 0.
add_repl_test(ltl_temporal-past_only_program_at_step_zero
	"realizable H([t = 0] && o1[t]:bv[1] = 1)" "%1: T[\r\n]"
	FLAGS --ltl-self-check-steps 64
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|contradicts itself|UNKNOWN|%1: F"
	REQUIRES ltlsynt bv)

# A bare conjunct beside a past clause is refused too, as is a bare
# disjunct: a past operator does not bind its sibling.
add_repl_test(ltl_temporal-bare_conjunct_beside_once
	"sat (o1[t]:bv[1] = 1) && (O (o2[t]:bv[1] = 1))"
	"${_bare_open}" FAIL_REGEX "${_bare_verdict}" NO_TRACE REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-bare_conjunct_beside_since
	"sat (o1[t]:bv[1] = 1) && ((o2[t]:bv[1] = 1) S (o1[t]:bv[1] = 1))"
	"${_bare_open}" FAIL_REGEX "${_bare_verdict}" NO_TRACE REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-bare_conjunct_beside_once_realizable
	"realizable (o1[t]:bv[1] = 1) && (O (o2[t]:bv[1] = 1))"
	"${_bare_open}" FAIL_REGEX "${_bare_verdict}" NO_TRACE REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-bare_conjunct_beside_once_contradicting_refused
	"sat (o1[t]:bv[1] = 1) && (O (o1[t]:bv[1] = 0))"
	"${_bare_open}" FAIL_REGEX "${_bare_verdict}" NO_TRACE REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-bare_disjunct_beside_once_refused
	"sat (o1[t]:bv[1] = 1) || (O (o2[t]:bv[1] = 1))"
	"${_bare_open}" FAIL_REGEX "${_bare_verdict}" NO_TRACE REQUIRES ltlsynt bv)
# The reason is a message, not a metric: no value column before its value.
add_repl_test(ltl_temporal-unscoped_atom_reason_is_a_message
	"sat (o1[t]:bv[1] = 1) || (F (o2[t]:bv[1] = 1))"
	"${_bare_open} [(]value=o1\\[t\\]"
	FAIL_REGEX "quantifier: +0|transformed formula|${_bare_verdict}" NO_TRACE REQUIRES bv)
# A definition call is scoped by its definition: beside an inline temporal
# clause, under any connective, a call whose body is under a temporal
# quantifier needs no scope of its own, and one whose body is not stays
# refused. The check reads the call written out (expand_calls_for_check),
# so the refusal names the comparison of the body.
add_repl_test(ltl_temporal-scoped_call_implies_inline_always
	"scoped_r() := always (o1[t]:bv[1] = {1}:bv[1]). valid scoped_r() -> (always (o1[t]:bv[1] != {0}:bv[1]))"
	": T" REQUIRES bv)
add_repl_test(ltl_temporal-inline_always_implies_scoped_call
	"scoped_g() := always (o1[t]:bv[1] != {0}:bv[1]). valid (always (o1[t]:bv[1] = {1}:bv[1])) -> scoped_g()"
	": T" REQUIRES bv)
add_repl_test(ltl_temporal-scoped_call_or_inline_always_realizable
	"scoped_r() := always (o1[t]:bv[1] = {1}:bv[1]). realizable scoped_r() || (always (o1[t]:bv[1] = {0}:bv[1]))"
	": T" REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-scoped_past_call_implies_inline_always
	"since_rule() := always (o_pay[t]:bv[1] = {1}:bv[1] -> ((i_rej[t]:bv[1] != {1}:bv[1]) since (i_appr[t]:bv[1] = {1}:bv[1]))). valid since_rule() -> (always ((historically i_appr[t]:bv[1] != {1}:bv[1]) -> o_pay[t]:bv[1] != {1}:bv[1]))"
	": T" REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-unscoped_call_beside_inline_always_refused
	"bare_b() := o1[t]:bv[1] = {1}:bv[1]. valid bare_b() -> (always (o1[t]:bv[1] != {0}:bv[1]))"
	"(must be scoped by a temporal quantifier|${_bare_open}) [(]value=o1\\[t\\]"
	NO_FAIL_REGEX REQUIRES bv)

# An operand of a past operator that holds a past operator reads lookback k as
# a whole: it cannot witness, or be asked, before step k.
add_repl_test(ltl_temporal-nested_past_witness_once_historically
	"realizable O(H(i1[t-1]:bv[2] != {0}:bv[2]))" "reads? before step 0" FAIL_REGEX "${_ltl_zero_verdict}"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-nested_past_witness_always
	"realizable G(O(H(i1[t-1]:bv[2] != {0}:bv[2]))) && G(o1[t]:bv[2] = i1[t]:bv[2])" "reads? before step 0" FAIL_REGEX "${_ltl_zero_verdict}"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-nested_past_witness_negated_once
	"realizable G(O(!(O(i1[t-1]:bv[2] = {0}:bv[2]))))" "reads? before step 0" FAIL_REGEX "${_ltl_zero_verdict}"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-nested_past_obligation_warm_up
	"realizable H(O(o1[t-1]:bv[1] = 1))" "reads? before step 0" FAIL_REGEX "${_ltl_zero_verdict}"
	REQUIRES ltlsynt bv)


# A past operator over a future operand reads inputs not given yet. Each case
# below pins the verdict line of its one command, and fails on the other
# verdict, on UNKNOWN, on an error and on a counter-strategy: every case runs
# with ltl-witness, so a realizable one must print none, and an
# unrealizable one none of the system's own testers (`__past_s`, `__past_t`),
# whose loss decides nothing. FINITE reads the formula over finite traces.
function(past_over_future_case name formula verdict)
	cmake_parse_arguments(PARSE_ARGV 3 _pof "FINITE" "" "")
	if(verdict STREQUAL "T")
		set(_wrong "%1: F|COUNTER-STRATEGY")
	else()
		set(_wrong "%1: T|__past_[st]")
	endif()
	set(_env "")
	if(_pof_FINITE)
		set(_env ENV TAU_LTL_SEMANTICS=finite)
	endif()
	add_repl_test(ltl_temporal-past_over_future_${name}
		"set ltl-witness on. realizable ${formula}" "%1: ${verdict}[\r\n]"
		NO_TRACE ${_env}
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|${_wrong}"
		REQUIRES ltlsynt bv)
endfunction()

set(_o1 "o1[t]:bv[1]")
set(_o2 "o2[t]:bv[1]")
set(_o3 "o3[t]:bv[1]")
set(_i1 "i1[t]:bv[1]")

# One an identity covers is rewritten away before the testers: `O (G χ)` is
# `G χ` at every step, so the first two are `(o1 = 1) W (G (i1 = 1))`, met
# by o1 = 1 forever, and `(G (o1 = 1)) || (G (i1 = 1))`, met by its first
# disjunct; the third is `G (i1 = 1)`, which the environment breaks.
past_over_future_case(persistent_under_weak_until
	"(${_o1} = 1) W (O (G (${_i1} = 1)))" T)
past_over_future_case(persistent_in_disjunction
	"(G (${_o1} = 1)) || (O (G (${_i1} = 1)))" T)
past_over_future_case(persistent_at_root "O (G (${_i1} = 1))" F)
# `O (F χ)` is `F χ` at step 0 and under a root-level always, where
# `G(α -> O ψ)` is `(!α) W ψ`: o1 = 0 forever meets it. At the root, `O ψ`
# is ψ also beside an input.
past_over_future_case(once_sometimes_at_root "O (F (${_i1} = 1))" F)
past_over_future_case(separated_under_always
	"G ((${_o1} = 1) -> O (F (${_i1} = 1)))" T)
past_over_future_case(once_at_root_beside_input
	"(O (G (${_o1} = 1))) && (G (${_o2} = ${_i1}))" T)
past_over_future_case(no_input "O (G (${_o1} = 1))" T)
# No identity covers `O (F χ)` under a weak until or an equivalence, nor
# `S` over `F χ` beside a disjunct. Their testers are inputs the program does
# not see, fixed by their definitions, so each verdict is exact. `O (F χ)`
# holds at a step exactly when χ holds at some step, so the first formula
# means what its pure-future twin, the second, means: o1 = 1 forever meets
# both, and the third. The fourth asks o1 = 1 at step 1 exactly when i1 = 1
# at some step, which the environment settles only later.
past_over_future_case(uncovered_weak_until
	"(${_o1} = 1) W (O (F (${_i1} = 1)))" T)
past_over_future_case(uncovered_weak_until_twin
	"(${_o1} = 1) W (F (${_i1} = 1))" T)
past_over_future_case(uncovered_since
	"G (((${_o2} = 1) S (F (${_i1} = 1))) || (${_o1} = 1))" T)
past_over_future_case(uncovered_prediction
	"G ([t > 0] -> ((${_o1} = 1) <-> O (F (${_i1} = 1))))" F)
# after i1 = 1 at the step before, O (F (i1 = 1)) holds, and o1 = 1 follows;
# a tester the definition did not fix could be false there
past_over_future_case(uncovered_definition_decides
	"G ((${_i1} = 1) -> ((o1[t+1]:bv[1] = 1) <-> O (F (${_i1} = 1))))" T)
# The system's own testers win when the future operand reads only outputs,
# and no identity covers it: the input of the other conjunct makes the
# formula read an input, so they are tried first, and their win stands.
past_over_future_case(system_testers_win
	"((${_o1} = 1) W (O (F (${_o2} = 1)))) && (G (${_o3} = ${_i1}))" T)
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
	past_over_future_case(${_name} "${_formula}" ${_verdict})
endforeach()

# Over finite traces the system ends the trace, and a future operator in a
# past operand reads only the steps of the trace. Where the system may end
# the trace when it likes, its own testers win: it ends at step 0, or keeps
# o1 = 1 to the end. A goal after step 1 makes them predict the inputs, and
# the hidden testers decide: o1 = 1 to the end meets the weak until, while
# o1 at step 1 cannot say whether i1 = 1 at a later step of the trace. In
# the last the system answers a 1 of i1 with o2 = 1, and after two steps of
# 0 sets o1 = 1 and ends the trace: no step of it has i1 = 1, and a 1 after
# the end must not make `O (F (i1 = 1))` true at step 1.
past_over_future_case(finite_weak_until
	"(${_o1} = 1) W (O (F (${_i1} = 1)))" T FINITE)
past_over_future_case(finite_prediction_ends_at_zero
	"G ([t > 0] -> ((${_o1} = 1) <-> O (F (${_i1} = 1))))" T FINITE)
past_over_future_case(finite_weak_until_past_one
	"((${_o1} = 1) W (O (F (${_i1} = 1)))) && (F ((${_o2} = 1) && [t > 1]))" T FINITE)
past_over_future_case(finite_prediction_past_one
	"(G ([t > 0] -> ((${_o1} = 1) <-> O (F (${_i1} = 1))))) && (F ((${_o2} = 1) && [t > 1]))" F FINITE)
past_over_future_case(finite_hidden_tester
	"F (((${_o1} = 1) && [t > 0] && !(O (F (${_i1} = 1)))) || ((${_i1} = 1) && (${_o2} = 1)))" T FINITE)

# Only the hidden testers win `_hidden_win`, which holds on every run: the
# formula reads `O psi` negated, so the system's tester may stay at or above
# it, but at 1 the system needs i3 to stay 0, and at 0 it needs `O psi` to
# be false, and neither can it know. (`(o1 = 1) W (O (F (i1 = 1)))` reads its
# operator as it is, and the system's tester, which may stay at or below it,
# wins it: uncovered_weak_until.) Every statement starts at step 0, where
# i2[t-1] reads a missing sample under O: the rule gives T, as the formula
# holds on every run whatever the value of that sample, but no constraint
# covers the read. The cases of `_hidden_win` ask for that refusal, which is
# what comes today; T is right: the open questions
# `past_over_a_future_that_holds_on_every_run*` of ../regressions/time.txt.
set(_hidden_win "G(!O((i2[t-1]:bv[1] = 1) && G(i3[t]:bv[1] = 0)) || G(i3[t]:bv[1] = 0))")
# The system's testers are tried first, and a loss of theirs decides
# nothing: no counter-strategy of that game is shown, on stderr
# (ltl-witness) or to `explain`, and `run`, which tries them first too, does
# not call the formula unrealizable. The one shown is of the formula itself:
# `o1 <-> O F i1` asks at step 1 whether an i1 = 1 ever comes, and the
# environment gives one from step 2 on exactly when o1[1] was 0.
add_repl_test(ltl_temporal-past_over_future_witness_of_a_win
	"set ltl-witness on. realizable ${_hidden_win}"
	"reads? before step 0" NO_TRACE
	FAIL_REGEX "COUNTER-STRATEGY|UNKNOWN|%1: [TF]|Assertion|Segmentation fault"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_over_future_witness_of_the_exact_game
	"set ltl-witness on. realizable G ([t > 0] -> ((o1[t]:bv[1] = 1) <-> O (F (i1[t]:bv[1] = 1))))"
	"ENV COUNTER-STRATEGY[^\n]*\n  p[0-9]+ := .*HOA: v1\n.*--END--" NO_TRACE
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|none:|__past_s|UNKNOWN|%1: T"
	REQUIRES bv)
add_repl_test(ltl_temporal-past_over_future_explain_the_exact_game
	"explain G ([t > 0] -> ((o1[t]:bv[1] = 1) <-> O (F (i1[t]:bv[1] = 1))))"
	"\nenvironment counter-strategy:\n  p[0-9]+ := .*HOA: v1\n.*--END--" NO_TRACE
	FAIL_REGEX "no counter-strategy|__past_s|UNKNOWN|Error"
	REQUIRES bv)
# `run` plays the game of the verdict: when the system's testers give no
# strategy, the testers hidden from the system, whose strategy reads no
# tester. The formula has no output and holds on every run, so the run takes
# every step, whatever the inputs. It asks for i2 at step 0, where the
# lookback leaves i3 unread, and for i2 and i3 at each later step. Before:
# "not executable: no strategy was synthesised".
add_multiline_repl_test(ltl_temporal-past_over_future_run_hidden_testers
	"reads? before step 0|Execution step: 0\n.*Execution step: 1\n.*Execution step: 2"
	STDIN "run 3 steps ${_hidden_win}.\\n1\\n0\\n1\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "unrealizable|unsat|not executable|UNKNOWN|Assertion|Segmentation fault"
	REQUIRES ltlsynt bv)
# The same clause beside an output that must copy i2 from step 1 on, where
# the lookback starts the always part: the system's testers still lose, and
# the strategy of the hidden ones has to read the right stream. i2 and i3
# differ at steps 1 and 2, so o1 = 0 then 1 shows that it reads i2, and
# neither i3 nor the hidden tester in its place; a constant output fails
# too. Before: "not executable: no strategy was synthesised", and with the
# default self-check, `realizable` gave the internal error. Every statement
# starts at step 0, where i2[t-1] reads a missing sample under O: the rule
# gives T (the clause holds on every run), but no constraint covers the read,
# which is refused today, by realizable and run alike; the run takes no step.
set(_hidden_win_copy "G((!O((i2[t-1]:bv[1] = 1) && G(i3[t]:bv[1] = 0)) || G(i3[t]:bv[1] = 0)) && o1[t]:bv[1] = i2[t]:bv[1])")
add_repl_test(ltl_temporal-past_over_future_hidden_win_with_output
	"realizable ${_hidden_win_copy}"
	"reads? before step 0" NO_TRACE
	FAIL_REGEX "contradicts itself|UNKNOWN|%1: [TF]|Assertion|Segmentation fault"
	REQUIRES ltlsynt bv)
add_multiline_repl_test(ltl_temporal-past_over_future_run_hidden_testers_output
	"reads? before step 0"
	STDIN "run 3 steps ${_hidden_win_copy}.\\n1\\n0\\n1\\n1\\n0\\nq\\nq\\n"
	FAIL_REGEX "unrealizable|unsat|UNKNOWN|o1\\[[0-9]+\\] := |Assertion|Segmentation fault"
	REQUIRES ltlsynt bv)
# The same clause beside an output that copies an uninterpreted constant:
# the values of the constants come from the game the run plays, the one of
# the testers hidden from the system, which is won for every value, while
# the system's testers lose. o1 has the one value at steps 1 and 2. Before:
# "UNKNOWN: the values of the uninterpreted constants ... could not be
# computed". From step 0 it is refused, as the clause above.
set(_hidden_win_constant "G((!O((i2[t-1]:bv[1] = 1) && G(i3[t]:bv[1] = 0)) || G(i3[t]:bv[1] = 0)) && o1[t]:bv[1] = <:c>:bv[1])")
add_multiline_repl_test(ltl_temporal-past_over_future_run_hidden_testers_constant
	"reads? before step 0"
	STDIN "run 3 steps ${_hidden_win_constant}.\\n1\\n0\\n1\\n1\\n0\\nq\\nq\\n"
	FAIL_REGEX "unrealizable|unsat|UNKNOWN|o1\\[[0-9]+\\] := |Assertion|Segmentation fault"
	REQUIRES ltlsynt bv)
# Control: the exact game of a past tester over an input's future that is
# lost for every value of the constant still refutes the run.
add_multiline_repl_test(ltl_temporal-past_over_future_run_constant_exact_loss
	"unrealizable"
	STDIN "run 3 steps G ([t > 0] -> ((o1[t]:bv[1] = 1) <-> O (F (i1[t]:bv[1] = 1)))) && G(o2[t]:bv[1] = <:c>:bv[1]).\\nq\\nq\\n"
	FAIL_REGEX "UNKNOWN|Execution step: 1"
	REQUIRES ltlsynt bv)
# Where the system's testers win, `run` plays their strategy: o3 copies i1.
# The strategy of a win of the hidden testers reads no tester.
add_multiline_repl_test(ltl_temporal-past_over_future_run_system_testers
	"o3\\[0\\] := 1\n.*o3\\[1\\] := 0\n.*o3\\[2\\] := 1"
	STDIN "run ((${_o1} = 1) W (O (F (${_o2} = 1)))) && (G (${_o3} = ${_i1})).\\n1\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "unsat|not executable|UNKNOWN"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-past_over_future_strategy_of_a_hidden_win
	"set ltl-export-strategy hoa. realizable ${_hidden_win}"
	"reads? before step 0" NO_TRACE
	FAIL_REGEX "__hidden|__past|UNKNOWN|%1: [TF]|Assertion|Segmentation fault"
	REQUIRES ltlsynt bv)

# `G((o2 = 1) || !O psi)` with psi `(i2[t-1] = 1) && G (i3 = 0)` is met by
# o2 = 1 at every step, whatever `O psi` is. The lookback keeps the root
# identity away, so the past tester decides it. The formula reads `O psi`
# negated, so the system-owned tester may stay at or above it and never has
# to predict i3. The second formula is the same clause as a revision at
# step 1 decides it, after i2 = 1 and i3 = 0 at step 0: either i3 is 1 at
# some step, or it stays 0 and o2 is 1 at every step.
# Every statement starts at step 0 now, where no constraint covers i2[t-1]:
# o2 = 1 at every step meets it whatever i2[t-1] reads at step 0; each case is
# refused today, and the run is refused or plays o2 = 1.
set(_pof_psi "(i2[t-1]:bv[1] = 1) && G(i3[t]:bv[1] = 0)")
set(_pof_clause "G((o2[t]:bv[1] = 1) || !O(${_pof_psi}))")
set(_pof_lookback "realizable ${_pof_clause}")
set(_pof_revision "realizable (G (u[t]:tau = i1[t]:tau && o4[t]:bv[1] = i3[t]:bv[1] && o1[t]:bv[1] = i2[t]:bv[1])) && (((!(H(i3[t]:bv[1] = 0) && G(i3[t]:bv[1] = 0))) && ${_pof_clause}) || (H(i3[t]:bv[1] = 0) && G(i3[t]:bv[1] = 0) && G(o2[t]:bv[1] = 1)))")
# The clause alone: on a trace with i3 = 0 throughout, what i2[t-1] reads at
# step 0 changes its truth, so the refusal is right.
foreach(_mode atoms subformulas hybrid)
	add_repl_test(ltl_temporal-past_over_future_negated_lookback_${_mode}
		"${_pof_lookback}" "reads? before step 0"
		FLAGS --ltl-propositions ${_mode} NO_TRACE
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|%1: [TF]"
		REQUIRES ltlsynt bv)
endforeach()
# The clause as the revision decides it: its truth on a trace never hangs on
# that value, so T is right; refused today: the open question
# `clause_of_a_revision_that_no_value_before_step_0_changes` of
# ../regressions/time.txt
foreach(_mode atoms subformulas hybrid)
	add_repl_test(ltl_temporal-past_over_future_negated_revision_${_mode}
		"${_pof_revision}" "reads? before step 0"
		FLAGS --ltl-propositions ${_mode} NO_TRACE
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|%1: [TF]"
		REQUIRES ltlsynt bv)
endforeach()
# `run` plays the system-owned tester: i2 is 1 at step 0, so from step 1 on
# `O psi` holds while i3 stays 0, and o2 is 1.
foreach(_mode atoms subformulas hybrid)
	add_multiline_repl_test(ltl_temporal-past_over_future_negated_run_${_mode}
		"reads? before step 0|o2\\[1\\] := 1\n.*o2\\[2\\] := 1"
		STDIN "run 3 steps ${_pof_clause}.\\n1\\n0\\n0\\n0\\n0\\nq\\n"
		FLAGS --ltl-propositions ${_mode}
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|not executable|o2\\[[12]\\] := 0"
		REQUIRES ltlsynt bv)
endforeach()

# An eventuality with a lagged witness, triggered by an input. Whether the
# environment can block the witness `o1[t] = o1[t-1]` on the trigger step
# depends on the number of elements of the type. With two elements
# `o1[t] != i1[t]` dictates the output, so a `1` after a `0` both triggers and
# blocks, and the environment keeps blocking with `i1[t] = o1[t-1]` forever.
# With three or more the system never outputs 1, repeats its output whenever
# the input lets it and so meets every trigger on the spot; only the
# untriggered obligation loses, since the environment blocks from step 1 on.
# The triggered cases are written in forward form: with o1[t-1], the witness
# of a trigger at step 0 reads before step 0, which can decide the formula,
# and every statement starts at step 0, so it is refused. In forward form the
# triggers start at step 1, as they did before.
add_repl_test(ltl_temporal-triggered_lagged_witness_two_elements_unrealizable
	"realizable (G(i1[t+1]:bv[1] = 1 -> F(o1[t+1]:bv[1] = o1[t]:bv[1]))) && (G(o1[t]:bv[1] != i1[t]:bv[1]))"
	": F" REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-order_triggered_lagged_witness_two_elements_unrealizable
	"realizable (G(o1[t+1]:bv[1] & i1[t+1]:bv[1]' = 0 -> F(o1[t+1]:bv[1] = o1[t]:bv[1]))) && (G(o1[t]:bv[1] != i1[t]:bv[1]))"
	": F" REQUIRES ltlsynt bv)
add_repl_test(ltl_temporal-triggered_lagged_witness_sbf_realizable
	"realizable (always (i1[t+1]:sbf = 1 -> sometimes o1[t+1]:sbf = o1[t]:sbf)) && (always o1[t]:sbf != i1[t]:sbf)"
	": T" REQUIRES ltlsynt sbf)
add_repl_test(ltl_temporal-untriggered_lagged_witness_sbf_unrealizable
	"realizable (sometimes ([t > 0] && o1[t]:sbf = o1[t-1]:sbf)) && (always o1[t]:sbf != i1[t]:sbf)"
	": F" REQUIRES ltlsynt sbf)
add_repl_test(ltl_temporal-lagged_witness_alone_sbf_realizable
	"realizable sometimes ([t > 0] && o1[t]:sbf = o1[t-1]:sbf)"
	": T" REQUIRES ltlsynt sbf)
add_repl_test(ltl_temporal-order_triggered_lagged_witness_sbf_realizable
	"realizable (always (o1[t+1]:sbf & i1[t+1]:sbf' = 0 -> sometimes o1[t+1]:sbf = o1[t]:sbf)) && (always o1[t]:sbf != i1[t]:sbf)"
	": T" REQUIRES ltlsynt sbf)
