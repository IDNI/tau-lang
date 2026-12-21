#
# Verdicts and runs of the shapes of the direct fixpoint route (src/fixpoint_route.h):
# conjunctions of always, sometimes and always-sometimes statements, and one
# implication between such conjunctions (GR(1)). Over bv[1] each verdict has
# one right answer, the same as ltlsynt's on the propositional formula (noted
# beside each case). The cases that reach the LTL pipeline today need
# ltlsynt until the route decides them.
#

# the arbiter of the README: the assumption makes it realizable
add_repl_test(fixpoint_route-arbiter
	"realizable (((G !(i1[t]:bv[1] = 1 && i2[t]:bv[1] = 1))) -> ((G (i1[t] = 1 -> o1[t]:bv[1] = 1)) && (G (i2[t] = 1 -> o1[t] = 0))))"
	": T" REQUIRES ltlsynt)

# (GF i1) -> GF(o1 & i1): realizable; GF(o1 & i1) alone is not
add_repl_test(fixpoint_route-gf_assumption
	"realizable (always sometimes i1[t]:bv[1] = 1) -> (always sometimes (o1[t]:bv[1] = 1 && i1[t] = 1))"
	": T" REQUIRES ltlsynt)
add_repl_test(fixpoint_route-gf_without_assumption
	"realizable always sometimes (o1[t]:bv[1] = 1 && i1[t]:bv[1] = 1)"
	": F" REQUIRES ltlsynt)

# GF !o1 & GF o1: two goals that no single step meets together
add_repl_test(fixpoint_route-two_recurring_goals
	"realizable (always sometimes o1[t]:bv[1] = 0) && (always sometimes o1[t] = 1)"
	": T" REQUIRES ltlsynt)

# G(o1 <-> X o1) & GF o1, and the same with !o1 at the start
add_repl_test(fixpoint_route-recurring_goal_kept_by_safety
	"realizable (always ([t > 0] -> o1[t]:bv[1] = o1[t-1])) && (always sometimes o1[t] = 1)"
	": T" REQUIRES ltlsynt)
add_repl_test(fixpoint_route-recurring_goal_blocked_at_start
	"realizable (always ([t > 0] -> o1[t]:bv[1] = o1[t-1])) && (always sometimes o1[t] = 1) && o1[0] = 0"
	": F" REQUIRES ltlsynt)

# (G !o1) -> (G o2 & !o2): the system breaks the assumption at step 0, and
# the implication holds on every trace where it does, whichever side broke
# first
add_repl_test(fixpoint_route-implication_not_strict
	"realizable (always ([t > 0] -> o1[t-1]:bv[1] = 0)) -> ((always o2[t]:bv[1] = 1) && o2[0] = 0)"
	": T" REQUIRES ltlsynt)

# (F i1) -> F(o1 & i1)
add_repl_test(fixpoint_route-sometimes_assumption
	"realizable (sometimes i1[t]:bv[1] = 1) -> (sometimes (o1[t]:bv[1] = 1 && i1[t] = 1))"
	": T" REQUIRES ltlsynt)

# (GF i1) -> GF(i1 & X o1): a goal that reads one step back
add_repl_test(fixpoint_route-recurring_goal_reads_back
	"realizable (always sometimes i1[t]:bv[1] = 1) -> (always sometimes (i1[t-1] = 1 && o1[t]:bv[1] = 1))"
	": T" REQUIRES ltlsynt)

# G(o1 -> i1) & F o1 is unrealizable; with the assumption GF i1 the system
# waits for the input
add_repl_test(fixpoint_route-waits_for_assumption
	"realizable (always sometimes i1[t]:bv[1] = 1) -> ((always (o1[t]:bv[1] = 1 -> i1[t] = 1)) && (always sometimes o1[t] = 1))"
	": T" REQUIRES ltlsynt)
add_repl_test(fixpoint_route-cannot_wait_without_assumption
	"realizable (always (o1[t]:bv[1] = 1 -> i1[t]:bv[1] = 1)) && (sometimes o1[t] = 1)"
	": F")

# an early instance: o1[0] = 0, o1[1] = 1, and at step 2 one of them equals i1[2]
add_repl_test(fixpoint_route-sometimes_reads_later_fixed_step
	"sat sometimes (o1[t]:bv[1] = i1[2]:bv[1] && [t < 2])" ": T")

# a fixed position read at every step: i1[0] is the same input at each of
# them, so an output equal to it is constant
add_repl_test(fixpoint_route-fixed_position_every_step
	"realizable always o1[t]:bv[1] = i1[0]:bv[1]" ": T" REQUIRES ltlsynt)
add_repl_test(fixpoint_route-fixed_position_every_step_constant
	"realizable (always o1[t]:bv[1] = i1[0]:bv[1]) && (always ([t > 0] -> o1[t] = o1[t-1]))"
	": T" REQUIRES ltlsynt)
add_repl_test(fixpoint_route-fixed_position_every_step_by_cases
	"realizable always ((i1[0]:bv[1] = 0 && o1[t]:bv[1] = 0) || (i1[0] = 1 && o1[t] = 1))"
	": T" REQUIRES ltlsynt)
add_repl_test(fixpoint_route-fixed_position_against_read_back
	"realizable always (o1[t-1]:bv[1] = 0 && o1[0] = 1)" ": F"
	REQUIRES ltlsynt)

# fixed positions alone
add_repl_test(fixpoint_route-fixed_output_follows_input
	"realizable (i1[0]:bv[1] = 0 && o1[0]:bv[1] = 0) || (i1[0] = 1 && o1[0] = 1)"
	": T")
add_repl_test(fixpoint_route-fixed_input "realizable i1[0]:bv[1] = 0" ": F")

# the merge of the always statements holds the recurring goals too
add_repl_test(fixpoint_route-always_beside_recurring_goals
	"realizable (always o1[t]:bv[1] = i1[t]:bv[1]) && (always sometimes o2[t]:bv[1] = 0) && (always sometimes o2[t] = 1)"
	": T" REQUIRES ltlsynt)

# an assumption at a fixed position, spelled with !=
add_repl_test(fixpoint_route-fixed_assumption
	"realizable i1[0]:bv[1] != 0 -> (i1[0] = 1 && (always sometimes o1[t]:bv[1] = 1))"
	": T" REQUIRES ltlsynt)

# a run plays the strategy of the route: each recurring goal in turn
add_repl_test(fixpoint_route-run_two_recurring_goals
	"run 6 steps (always sometimes o1[t]:bv[1] = 0) && (always sometimes o1[t] = 1)."
	"o1\\[[0-5]\\] := 0.*o1\\[[0-5]\\] := 1.*o1\\[[0-5]\\] := 0"
	FAIL_REGEX "unsat|Error")
add_repl_test(fixpoint_route-run_two_sometimes_goals
	"run 6 steps (sometimes o1[t]:bv[1] = 0) && (sometimes o1[t] = 1)."
	"o1\\[[0-5]\\] := (0.*o1\\[[0-5]\\] := 1|1.*o1\\[[0-5]\\] := 0)"
	FAIL_REGEX "unsat|Error")
add_repl_test(fixpoint_route-run_alternation
	"run 4 steps (always ([t > 0] -> o1[t]:bv[1] != o1[t-1])) && (always sometimes o1[t] = 1)."
	"o1\\[0\\] := (0.*:= 1.*:= 0.*:= 1|1.*:= 0.*:= 1.*:= 0)"
	FAIL_REGEX "unsat|Error")
# the guarantees hold while the inputs keep the assumption
add_multiline_repl_test(fixpoint_route-run_arbiter
	"o1\\[0\\] := 1.*o1\\[1\\] := 0"
	STDIN "run ((G !(i1[t]:bv[1] = 1 && i2[t]:bv[1] = 1))) -> ((G (i1[t] = 1 -> o1[t]:bv[1] = 1)) && (G (i2[t] = 1 -> o1[t] = 0))).\\n1\\n0\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "unsat|Error")
