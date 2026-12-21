# Revision by an update psi of the running specification phi is the pointwise revision
# operator (TABA, "Pointwise Revision"), at every step:
#   chi = psi && ((ex o. phi && psi) -> phi),   o the outputs of the step.
# Where the inputs let phi and psi hold together, both hold; elsewhere psi
# alone does. Updates in a row apply the operator to the running
# specification each time. Each expected output below is derived from the
# operator by hand; the derivation is in the comment above the test.
include(add_repl_test)

# r6: updates in a row on one bv[2] output, i3 = 0 at every step.
#   phi0 = o1 = i3.                          at i3 = 0: {0}
#   psi1 = o1 in {0,2}. phi0 && psi1 = {0}:  chi1 = {0}       (step 1)
#   psi2 = o1 != 0.     chi1 && psi2 = {}:   chi2 = psi2 = {1,2,3} (step 2)
#   psi3 = o1 != 2.     chi2 && psi3 = {1,3}: chi3 = {1,3}    (step 3)
#   psi4 = o1 != 3.     chi3 && psi4 = {1}:  chi4 = {1}       (steps 4, 5)
# An update written at step s takes effect at s+1. Before, the alternatives
# of the part were conjoined with each update and the update alone was
# appended only when no conjunction held anywhere: step 4 played o1 = 0
# (psi2 lost where it still held) and i3 was no longer read. At step 2 the
# step offers every value of {1,2,3} (21 Dec 2026): the alternative "psi2
# where chi1 solves" was also played only with values of the alternative
# o1 = 2 after it, {2}. UNVERIFIED (not run; 21 Dec 2026): the run prefers
# o1 = 1 (output-prefer), which only
# the whole of chi2 offers at step 2: o1[2] = 1, where the code before
# played 2; chi3 = {1,3} plays the preferred 1 at step 3.
add_multiline_repl_test(revision_pointwise-updates_in_a_row
	"o1\\[1\\] *:= (\\{ )?0( \\})?\n.*o1\\[2\\] *:= (\\{ )?1( \\})?\n.*o1\\[3\\] *:= (\\{ )?1( \\})?\n.*o1\\[4\\] *:= (\\{ )?1( \\})?\n.*o1\\[5\\] *:= (\\{ )?1( \\})?\n"
	STDIN "run 6 steps G(u[t] = i1[t]) && G(o1[t]:bv[2] = i3[t]:bv[2])\\nalways (o1[t]:bv[2] = 0 || o1[t]:bv[2] = { 2 }:bv[2])\\n0\\nalways o1[t]:bv[2] != 0\\n0\\nalways o1[t]:bv[2] != { 2 }:bv[2]\\n0\\nalways o1[t]:bv[2] != { 3 }:bv[2]\\n0\\nF\\n0\\nF\\n0\\nq\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o1=1"
	FAIL_REGEX "o1\\[2\\] *:= (\\{ )?2|o1\\[[45]\\] *:= (\\{ )?[023]|no solvable alternative|Error|Assertion|Aborted"
	REQUIRES bv)

# r9: the same operator on a run of the data game. The first update reads a
# running input at the step before, so the run plays the data game from
# then on. The second update psi = (i3 = 1 -> o2 = 0) && o6 = 1 revises
# phi = o2 = 1:
#   ex o. phi && psi = (i3 != 1), so chi = psi && (i3 = 0 -> o2 = 1):
#   step 3, i3 = 0: o2 = 1; step 4, i3 = 1: o2 = 0.
# Before, the game refuted phi && psi as a whole (i3 = 1 breaks it), and
# played psi alone at every step: o2[3] = 0.
add_multiline_repl_test(revision_pointwise-data_game_keeps_phi_where_compatible
	"Execution step: 3\n.*o2\\[3\\] *:= (\\{ )?1( \\})?\n.*Execution step: 4\n.*o2\\[4\\] *:= (\\{ )?0( \\})?\n"
	STDIN "run 5 steps G(u[t] = i1[t]) && G(o2[t]:bv[1] = 1) && G(o4[t]:bv[1] = i3[t]:bv[1])\\nalways o5[t]:bv[1] = i3[t-1]:bv[1]\\n1\\nF\\n0\\nalways ((i3[t]:bv[1] = 1 -> o2[t]:bv[1] = 0) && o6[t]:bv[1] = 1)\\n0\\nF\\n0\\nF\\n1\\nq\\nq\\nq\\n"
	FAIL_REGEX "o2\\[3\\] *:= (\\{ )?0|Error|Assertion|Aborted"
	REQUIRES bv)

# UNVERIFIED (hand derivation, not run; 21 Dec 2026). The same run as r9, with
# an update of two clauses, the first one no program realizes:
#   psi = always (i3 = 0 && o6 = 1) || always ((i3 = 1 -> o2 = 0) && o7 = 1).
# The first clause asks i3 = 0 of the inputs: no program realizes it, and
# the revision is by the second one, psi2 (the revision skips the first, or
# the game refutes each of its candidates and revises by the next clause).
# The operator by psi2 is a candidate either way: chi = psi2 && (i3 = 0 ->
# o2 = 1), step 3, i3 = 0: o2 = 1; step 4, i3 = 1: o2 = 0.
# Before, a revision by a later clause gave the conjunction and the guard
# "psi2 where o2 = 1 solves" (psi2 alone as a whole) and no operator: the
# game played psi2 alone at every step, o2[3] = 0. When the game refuted the
# operator by the first clause, the run also warned that the revision was
# unrealizable while the operator by psi2 was still to be tried and won.
# Which clause the revision reads first is the order of the paths of the
# normalized update, which this test does not fix: with psi2 read first,
# the code before played its operator as well (it built one for the first
# clause), and the test passes there too. A test that fails before in
# either order needs both clauses to have every candidate refuted when read
# first; none is derived here.
add_multiline_repl_test(revision_pointwise-data_game_operator_by_a_later_clause
	"Execution step: 3\n.*o2\\[3\\] *:= (\\{ )?1( \\})?\n.*Execution step: 4\n.*o2\\[4\\] *:= (\\{ )?0( \\})?\n"
	STDIN "run 5 steps G(u[t] = i1[t]) && G(o2[t]:bv[1] = 1) && G(o4[t]:bv[1] = i3[t]:bv[1])\\nalways o5[t]:bv[1] = i3[t-1]:bv[1]\\n1\\nF\\n0\\nalways (i3[t]:bv[1] = 0 && o6[t]:bv[1] = 1) || always ((i3[t]:bv[1] = 1 -> o2[t]:bv[1] = 0) && o7[t]:bv[1] = 1)\\n0\\nF\\n0\\nF\\n1\\nq\\nq\\nq\\n"
	FAIL_REGEX "o2\\[3\\] *:= (\\{ )?0|a weaker candidate is tried|Error|Assertion|Aborted"
	REQUIRES bv)

# rD2:an update that shares no output with the running part keeps that
# part as it runs, and the operator keeps phi at every step (psi says
# nothing of o1): o1[t] != o1[t-1] holds at the first step after the
# revision as well, reading the value played at the revision step.
#   o1 alternates from step 1: o1[0] = 0, o1[1] = 1, o1[2] = 0, so
#   o1[3] = 1 and o1[4] = 0; o4 = 1 from step 3 (update written at 2).
# Before, the restart suspended the kept clause for a step: o1[3] = 0.
add_multiline_repl_test(revision_pointwise-kept_clause_holds_at_every_step
	"Execution step: 3\n.*o1\\[3\\] *:= (\\{ )?1( \\})?\n.*o4\\[3\\] *:= (\\{ )?1( \\})?\n.*Execution step: 4\n.*o1\\[4\\] *:= (\\{ )?0( \\})?\n"
	STDIN "run 5 steps always ([t > 0] -> (u[t] = i1[t] && o1[t]:bv[1] != o1[t-1]:bv[1]))\\nF\\nalways o4[t]:bv[1] = 1\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "o1\\[3\\] *:= (\\{ )?0|Error|Assertion|Aborted"
	REQUIRES bv)

# UNVERIFIED (hand derivation, not run; 21 Dec 2026). A part an earlier
# revision rebuilt, kept by a later one, holds a clause that reads a step
# before the part started only from the end of its own warm-up. The run
# prefers o1 = 1 (output-prefer).
#   phi = o1 != 2 (bv[2]): o1[0] = o1[1] = 1. Step 1: psi1 = o1[t] !=
#   o1[t-2], in effect from step 2: the part plays o1 != 2 && o1 !=
#   o1[t-2], o1 != 2 from step 2 and the clause that looks back two steps
#   from step 4 (its warm-up): o1[2] = 1. Step 2: always o4 = 1, in effect
#   from step 3, shares no output with the part, which is kept. At step 3
#   o1[3] != o1[1] reads step 1, before the part started, and waits:
#   o1[3] = 1. At step 4, o1[4] != o1[2] holds: o1[4] in {0,3}.
# Before, the kept part asked o1[3] != o1[1] at step 3: o1[3] in {0,3}.
add_multiline_repl_test(revision_pointwise-kept_part_reads_no_step_before_its_start
	"o1\\[3\\] *:= (\\{ )?1( \\})?\n.*o1\\[4\\] *:= (\\{ )?[03]( \\})?\n"
	STDIN "run 5 steps G(u[t] = i1[t]) && G(o1[t]:bv[2] != { 2 }:bv[2])\\nF\\nalways o1[t]:bv[2] != o1[t-2]:bv[2]\\nalways o4[t]:bv[1] = 1\\nF\\nF\\nq\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o1=1"
	FAIL_REGEX "o1\\[3\\] *:= (\\{ )?[023]|Error|Assertion|Aborted"
	REQUIRES bv)

# UNVERIFIED (hand derivation, not run; 21 Dec 2026). In the warm-up of a
# revision an alternative that holds for some inputs only is decided on the
# inputs read up to the step, and a step plays it by its body with each
# clause read at the last step it reads. The run prefers o1 = 0
# (output-prefer).
#   phi = o1 = i3 (bv[2]), i3 = 1, 1, 2, 3, 1. Step 1: psi = o1[t] !=
#   o1[t-2], in effect from step 2. The revision aligns phi to psi's
#   lookback: the part plays always (o1[t-2] = i3[t-2] && o1[t] !=
#   o1[t-2]) where that has a solution (i3 != o1[t-2]), else psi; it is
#   asked whole from step 4 (lookback 2). Played by its body, the clause
#   o1[t-2] = i3[t-2] is asked as o1[t] = i3[t] at every step; in the
#   warm-up (steps 2, 3) it reads its own step and holds there, while at
#   step 4 only o1[4] != o1[2], which reads no input after the step, is
#   asked. o1[2] = 2, o1[3] = 3, and at step 4 o1[4] = i3[4] = 1 !=
#   o1[2].
# Before, the warm-up asked the shifted body at step 4, which at step 3
# reads only o1[2]: o1[3] = 0, and after the warm-up the body asked
# o1[t-2] = i3[t-2] of values played, never o1[t] = i3[t]: o1[4] = 0.
# Then the warm-up asked only psi at step 4: o1[2] = o1[3] = 0.
add_multiline_repl_test(revision_pointwise-conditional_alternative_plays_in_the_warm_up
	"o1\\[2\\] *:= (\\{ )?2( \\})?\n.*o1\\[3\\] *:= (\\{ )?3( \\})?\n.*o1\\[4\\] *:= (\\{ )?1( \\})?\n"
	STDIN "run 5 steps G(u[t] = i1[t]) && G(o1[t]:bv[2] = i3[t]:bv[2])\\nF\\n1\\nalways o1[t]:bv[2] != o1[t-2]:bv[2]\\n1\\nF\\n2\\nF\\n3\\nF\\n1\\nq\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o1=0"
	FAIL_REGEX "o1\\[[23]\\] *:= (\\{ )?0|Error|Assertion|Aborted"
	REQUIRES bv)

# UNVERIFIED (hand derivation, not run; 21 Dec 2026). An alternative that
# holds for some inputs only and reads its own step only is decided on the
# inputs read in a warm-up as well, when another part looks back. The run
# prefers o1 = 1 (output-prefer).
#   phi = o1 = i3 (bv[2]), i3 = 1, 1, 2, 3, 0; beside it the part of o2
#   looks back one step. Step 1: psi = o1 != 0, in effect from step 2,
#   which is a warm-up step (lookback 1). The part plays phi && psi where
#   that has a solution (i3 != 0), else psi. At step 2 phi && psi is asked
#   at step 2, and at step 3 only o1[3] != 0, which reads no input after
#   step 2: o1[2] = i3[2] = 2. o1[3] = 3, and at step 4 (i3 = 0) psi plays:
#   o1[4] = 1.
# Before, the warm-up asked phi && psi at step 3 for every i3[3], which
# i3[3] = 0 breaks: psi played o1[2] = 1.
add_multiline_repl_test(revision_pointwise-conditional_own_step_alternative_plays_in_the_warm_up
	"o1\\[2\\] *:= (\\{ )?2( \\})?\n.*o1\\[3\\] *:= (\\{ )?3( \\})?\n.*o1\\[4\\] *:= (\\{ )?1( \\})?\n"
	STDIN "run 5 steps G(u[t] = i1[t]) && G(o1[t]:bv[2] = i3[t]:bv[2]) && G([t > 0] -> o2[t]:bv[1] != o2[t-1]:bv[1])\\nF\\n1\\nalways o1[t]:bv[2] != 0\\n1\\nF\\n2\\nF\\n3\\nF\\n0\\nq\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o1=1"
	FAIL_REGEX "o1\\[2\\] *:= (\\{ )?[013]|Error|Assertion|Aborted"
	REQUIRES bv)

# UNVERIFIED (hand derivation, not run; 21 Dec 2026). In the warm-up of a
# revision, a clause that looks back k steps of an alternative a step plays
# by its body holds from k steps after the revision, as in any alternative.
# The run prefers o1 = 1 (output-prefer).
#   phi = o1 != o1[t-1] && o1 != i3 (bv[2]), i3 = 2 at every step. Step 1:
#   psi = o1 != o1[t-2] && o1 != 0, in effect from step 2; the revision
#   aligns phi to psi's lookback, and phi && psi has no solution for some
#   inputs (o1[t-1], o1[t-2] and i3 the three values other than 0), so a
#   step plays it by its body, each clause read at its own step, where it
#   has a solution, else psi. Warm-up steps 2 and 3 (lookback 2): at step
#   2 o1 != i3 and o1 != 0 hold: o1[2] = 1; at step 3 phi's o1[3] !=
#   o1[2] holds as well: o1[3] = 3. At step 4 phi && psi has no solution
#   (o1[4] != 3, 2, 1, 0) and psi plays: o1[4] in {2, 3}.
# Before, nothing asked o1[3] != o1[2] at step 3: o1[3] = 1.
add_multiline_repl_test(revision_pointwise-lookback_clause_holds_in_the_warm_up_of_a_conditional_alternative
	"o1\\[2\\] *:= (\\{ )?1( \\})?\n.*o1\\[3\\] *:= (\\{ )?3( \\})?\n.*o1\\[4\\] *:= (\\{ )?[23]( \\})?\n"
	STDIN "run 5 steps G(u[t] = i1[t]) && G(o1[t]:bv[2] != o1[t-1]:bv[2] && o1[t]:bv[2] != i3[t]:bv[2])\\nF\\n2\\nalways (o1[t]:bv[2] != o1[t-2]:bv[2] && o1[t]:bv[2] != 0)\\n2\\nF\\n2\\nF\\n2\\nF\\n2\\nq\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o1=1"
	FAIL_REGEX "o1\\[3\\] *:= (\\{ )?[012]|Error|Assertion|Aborted"
	REQUIRES bv)

# UNVERIFIED (hand derivation, not run; 21 Dec 2026). An update holds from
# the step it takes effect at, also in the warm-up of a part it rebuilds.
#   phi = [t > 0] -> o1[t] != o1[t-1] (bv[2]); at step 1 the update
#   psi = always (o1 != 0 && o1 != 3), in effect from step 2. The part of o1
#   is rebuilt: its alternative phi && psi reads back, so the revised
#   specification is asked whole from step 3 (lookback 1), and phi's clause
#   o1[2] != o1[1] waits for it (the documented warm-up); psi's clauses read
#   their own step only and are asked from step 2: o1[2] in {1,2}. From step
#   3 both hold: o1[t] in {1,2} and o1[t] != o1[t-1], so o1[3], o1[4] in
#   {1,2} as well.
# Before, step 2 asked the alternative only at step 3 (o1[3] != o1[2] &&
# o1[3] in {1,2} for some o1[3]), which leaves o1[2] free: the update did
# not hold at its first step. A free output takes 0 (README, output-prefer);
# one the step constrains otherwise takes the preferred 3 when it can, so
# the code before gives o1[2] in {0,3} either way.
add_multiline_repl_test(revision_pointwise-update_holds_in_the_warm_up_of_a_rebuilt_part
	"o1\\[2\\] *:= (\\{ )?[12]( \\})?\n.*o1\\[3\\] *:= (\\{ )?[12]( \\})?\n.*o1\\[4\\] *:= (\\{ )?[12]( \\})?\n"
	STDIN "run 5 steps always (u[t] = i1[t] && ([t > 0] -> o1[t]:bv[2] != o1[t-1]:bv[2]))\\nF\\nalways (o1[t]:bv[2] != 0 && o1[t]:bv[2] != { 3 }:bv[2])\\nF\\nF\\nF\\nq\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o1=3"
	FAIL_REGEX "o1\\[[234]\\] *:= (\\{ )?[03]|Error|Assertion|Aborted"
	REQUIRES bv)

# UNVERIFIED (hand derivation, not run; 21 Dec 2026). In the warm-up of a
# rebuilt part every clause of the alternative that reads its own step only
# holds from the step the revision takes effect at, an earlier update's
# included; one that looks back k steps waits k steps (documented).
#   phi = [t > 0] -> o1[t] != o1[t-1] (bv[2]). Step 1: psi1 = o1 != 1, in
#   effect from step 2. Step 2: psi2 = o1 != 0, in effect from step 3; the
#   part plays phi && psi1 && psi2 (lookback 1). At step 3 chi keeps psi1:
#   ex o. (o1 != o1[2] && o1 != 1) && o1 != 0 holds, so o1[3] in {2,3}
#   (o1[3] != o1[2] waits); from step 4 o1 alternates in {2,3}.
# Before, step 3 asked the clauses of psi2 alone: o1[3] in {1,2,3}, and the
# preferred 1 there.
add_multiline_repl_test(revision_pointwise-earlier_update_holds_in_the_warm_up
	"o1\\[3\\] *:= (\\{ )?[23]( \\})?\n.*o1\\[4\\] *:= (\\{ )?[23]( \\})?\n.*o1\\[5\\] *:= (\\{ )?[23]( \\})?\n"
	STDIN "run 6 steps always (u[t] = i1[t] && ([t > 0] -> o1[t]:bv[2] != o1[t-1]:bv[2]))\\nF\\nalways o1[t]:bv[2] != { 1 }:bv[2]\\nalways o1[t]:bv[2] != 0\\nF\\nF\\nF\\nq\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o1=1"
	FAIL_REGEX "o1\\[[345]\\] *:= (\\{ )?[01]|Error|Assertion|Aborted"
	REQUIRES bv)

# UNVERIFIED (hand derivation, not run; 21 Dec 2026). The same for a clause
# of the running specification: phi = ([t > 0] -> o1[t] != o1[t-1]) &&
# o1 != 1 (bv[2]); at step 1 psi = o1 != 0, in effect from step 2. At step
# 2 chi keeps phi's o1 != 1 (phi && psi has a solution): o1[2] in {2,3};
# from step 3 o1 alternates in {2,3}.
# Before, step 2 asked psi's clause alone: o1[2] in {1,2,3}, and the
# preferred 1 there.
add_multiline_repl_test(revision_pointwise-running_clause_holds_in_the_warm_up
	"o1\\[2\\] *:= (\\{ )?[23]( \\})?\n.*o1\\[3\\] *:= (\\{ )?[23]( \\})?\n.*o1\\[4\\] *:= (\\{ )?[23]( \\})?\n"
	STDIN "run 5 steps always (u[t] = i1[t] && ([t > 0] -> o1[t]:bv[2] != o1[t-1]:bv[2]) && o1[t]:bv[2] != { 1 }:bv[2])\\nF\\nalways o1[t]:bv[2] != 0\\nF\\nF\\nF\\nq\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o1=1"
	FAIL_REGEX "o1\\[[234]\\] *:= (\\{ )?[01]|Error|Assertion|Aborted"
	REQUIRES bv)

# UNVERIFIED (hand derivation, not run; 21 Dec 2026). An update with a goal
# keeps the running specification where the two hold together.
#   phi = o1 = i3 (bv[2]); at step 1 psi = always o1 != 3 && sometimes
#   o1 != 0, in effect from step 2. Where i3 != 3, ex o. phi && psi holds,
#   so chi = phi && psi: o1 = i3. The revision lists phi && psi, which holds
#   only for the inputs i3 != 3, then psi alone. i3 = 1, 2, 1 at steps 2 to
#   4: o1[2] = 1 (the goal is met), o1[3] = 2, o1[4] = 1.
# Before, an alternative that holds for some inputs only was kept only when
# it had no sometimes statement: phi && psi was dropped, and psi alone,
# which does not read i3, played every step; with the goal met at step 3
# and step 4 alike, it played one value at both.
add_multiline_repl_test(revision_pointwise-update_with_a_goal_keeps_phi_where_compatible
	"o1\\[2\\] *:= (\\{ )?1( \\})?\n.*o1\\[3\\] *:= (\\{ )?2( \\})?\n.*o1\\[4\\] *:= (\\{ )?1( \\})?\n"
	STDIN "run 5 steps G(u[t] = i1[t]) && G(o1[t]:bv[2] = i3[t]:bv[2])\\nF\\n0\\n(always o1[t]:bv[2] != { 3 }:bv[2]) && (sometimes o1[t]:bv[2] != 0)\\n0\\nF\\n1\\nF\\n2\\nF\\n1\\nq\\nq\\nq\\n"
	FAIL_REGEX "no solvable alternative|Error|Assertion|Aborted"
	REQUIRES bv)

# A union-valued update: psi = {G o2 = 0} | {G o3 = 0}, the programs that
# realize one of them (a hidden selector chooses one, never printed).
# The running part of o1 shares no output with psi, so the operator keeps
# phi (o1 = 1) at every step; psi holds from the step after the one it is
# written at: o2 = 0 at every step from step 1, or o3 = 0 at every step
# from step 1 (one of them, the same for the rest of the run).
add_multiline_repl_test(revision_pointwise-union_update
	"o1\\[1\\] *:= (\\{ )?1( \\})?\n.*o1\\[2\\] *:= (\\{ )?1( \\})?\n.*o1\\[3\\] *:= (\\{ )?1( \\})?\n"
	STDIN "run 4 steps G(u[t] = i1[t]) && G(o1[t]:bv[1] = 1)\\n{ always o2[t]:bv[1] = 0 }:tau | { always o3[t]:bv[1] = 0 }:tau\\nF\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "w_ps[^\\n]*:=|o1\\[[123]\\] *:= (\\{ )?0|no update|Error|Assertion|Aborted"
	REQUIRES bv)
add_multiline_repl_test(revision_pointwise-union_update_chooses_once
	"(o2\\[1\\] *:= (\\{ )?0( \\})?\n.*o2\\[2\\] *:= (\\{ )?0( \\})?\n.*o2\\[3\\] *:= (\\{ )?0( \\})?\n|o3\\[1\\] *:= (\\{ )?0( \\})?\n.*o3\\[2\\] *:= (\\{ )?0( \\})?\n.*o3\\[3\\] *:= (\\{ )?0( \\})?\n)"
	STDIN "run 4 steps G(u[t] = i1[t]) && G(o1[t]:bv[1] = 1)\\n{ always o2[t]:bv[1] = 0 }:tau | { always o3[t]:bv[1] = 0 }:tau\\nF\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "w_ps[^\\n]*:=|no update|Error|Assertion|Aborted"
	REQUIRES bv)

# A complement-valued update: psi = {G o2 = 0}', the programs that do not
# realize G o2 = 0, compiled with hidden prediction streams (never
# printed). It shares no output with the running part of o1, so the
# operator keeps o1 = 1 at every step; the update is applied (no
# refusal, no dropped-update warning) and the run goes on.
add_multiline_repl_test(revision_pointwise-complement_update
	"o1\\[1\\] *:= (\\{ )?1( \\})?\n.*o1\\[2\\] *:= (\\{ )?1( \\})?\n.*Execution step: 3\n.*o1\\[3\\] *:= (\\{ )?1( \\})?\n"
	STDIN "run 4 steps G(u[t] = i1[t]) && G(o1[t]:bv[1] = 1)\\n{ always o2[t]:bv[1] = 0 }:tau'\\nF\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "w_ps[^\\n]*:=|o1\\[[123]\\] *:= (\\{ )?0|no update|solved to 0|Error|Assertion|Aborted"
	REQUIRES bv)

# UNVERIFIED (written 21 Dec 2026 with the union-update selector fix; not
# run yet). The choice of a union-valued update is the revision's, made once
# before the first step the update applies at, and it keeps phi where it can.
#   phi = G o2 = 1; at step 0 u = {G o2 = 0}:tau | {G o3 = 0}:tau, in effect
#   from step 1. A program of psi realizes G o2 = 0 or realizes G o3 = 0,
#   one of them whatever its inputs: psi = (s = 0 -> G o2 = 0) &&
#   (s != 0 -> G o3 = 0), s one hidden choice for the whole run.
#   chi = psi && ((ex o. phi && psi) -> phi): phi && psi holds at every step
#   exactly when s != 0 and o3 = 0 (with s = 0 it asks o2 = 1 and o2 = 0),
#   so the revision keeps phi: s != 0, o2 = 1 and o3 = 0 at steps 1, 2, 3.
# Before, the selector was a hidden stream the data game read as 0 before
# the revision step (a stream the run never had): the first operand always,
# o2 = 0 from step 1 and phi lost.
add_multiline_repl_test(revision_pointwise-union_update_keeps_phi
	"o2\\[3\\] *:= (\\{ )?1( \\})?\n.*o3\\[3\\] *:= (\\{ )?0( \\})?\n|o3\\[3\\] *:= (\\{ )?0( \\})?\n.*o2\\[3\\] *:= (\\{ )?1( \\})?\n"
	STDIN "run 4 steps G(u[t] = i1[t]) && G(o2[t]:bv[1] = 1)\\n{ always o2[t]:bv[1] = 0 }:tau | { always o3[t]:bv[1] = 0 }:tau\\nF\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "o2\\[[123]\\] *:= (\\{ )?0|o3\\[[123]\\] *:= (\\{ )?1|w_ps[^\\n]*:=|no update|Error|Assertion|Aborted"
	REQUIRES bv)

# UNVERIFIED (as above; the first update re-derived 21 Dec 2026). A
# rejected update, then an accepted one.
#   Step 0: u = {G o2:bv[2] = 0}:tau | {G o3:bv[1] = 0}:tau'. The first
#   constant annotates o2 as bv[2], while the run's o2 is bv[1]: the update
#   is declined with the type error ("annotate the stream with the run's
#   type") and phi = G o2 = 1 runs on, o2[1] = 1. (Should the input check
#   already refuse the line, the next line is read at step 0 instead; the
#   outputs checked are the same.) An o2 without a type would be the run's
#   bv[1] stream (one namespace of streams), and the update would apply:
#   untyped_stream_in_a_constant_is_the_run_stream below.
#   Step 1: u = {G o2:bv[1] = 0}:tau | {G o3:bv[1] = 0}:tau, in effect from
#   step 2: as in union_update_keeps_phi, chi keeps phi by the second
#   operand: o2 = 1 and o3 = 0 at steps 2 and 3.
# The declined update compiled a hidden choice and the hidden predictions of
# its complement (of every input, i1 among them); they are dropped with it
# and the accepted one gets names no earlier compilation had, so it does not
# meet a stale stream of another type. Before, both compilations named their
# streams w_psup1_... (the count of accepted revisions) and the first one's
# stayed registered; and the selector took the first operand (o2 = 0).
add_multiline_repl_test(revision_pointwise-rejected_then_accepted_union_update
	"annotate the stream with the run's type.*(o2\\[3\\] *:= (\\{ )?1( \\})?\n.*o3\\[3\\] *:= (\\{ )?0( \\})?\n|o3\\[3\\] *:= (\\{ )?0( \\})?\n.*o2\\[3\\] *:= (\\{ )?1( \\})?\n)"
	STDIN "run 4 steps G(u[t] = i1[t]) && G(o2[t]:bv[1] = 1)\\n{ always o2[t]:bv[2] = 0 }:tau | { always o3[t]:bv[1] = 0 }:tau'\\n{ always o2[t]:bv[1] = 0 }:tau | { always o3[t]:bv[1] = 0 }:tau\\nF\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "o2\\[[123]\\] *:= (\\{ )?0|o3\\[[23]\\] *:= (\\{ )?1|w_ps[^\\n]*:=|Assertion|Aborted"
	REQUIRES bv)

# UNVERIFIED (hand derivation, not run; 21 Dec 2026). The streams of a
# constant are the run's streams: o2 in { always o2[t] = 0 }:tau names no
# type, so it is the run's o2, of type bv[1] (the session holds that type
# from the run's line), not a tau stream of its own. The update psi = G o2
# = 0, read at step 0, takes effect at step 1. phi = G o2 = 1 and psi
# contradict, so the operator gives psi there: o2 = 0 at steps 1 and 2.
# Before, the constant was typed by itself, o2 was tau, and the update was
# declined ("a type other than the running one"): o2 stayed 1.
add_multiline_repl_test(revision_pointwise-untyped_stream_in_a_constant_is_the_run_stream
	"Updated specification.*o2\\[1\\] *:= (\\{ )?0( \\})?\n.*o2\\[2\\] *:= (\\{ )?0( \\})?\n"
	STDIN "run 3 steps G(o2[t]:bv[1] = 1) && G(u[t] = i3[t])\\n{ always o2[t] = 0 }:tau\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "other than the running one|another type than the run|o2\\[[12]\\] *:= (\\{ )?1|Error|Assertion|Aborted"
	REQUIRES bv)

# UNVERIFIED (as above). Hidden streams enter no value and are never shown.
# The complement update {G o2 = 0}:tau' compiles with hidden predictions
# (w_psup<n>_...), which the revised specification plays. `this` is that
# specification as a value of type tau: the clauses that read no hidden
# stream, as a constant, intersected with the update as written,
#   { always (u[t] = i1[t] && o1[t] = 1 && o3[t] = this[t]) }:tau
#     & { always o2[t]:bv[1] = 0 }:tau'
# (the kept part with the played values in it), so o3[2] prints the
# complement as written and no w_ps name; so does the "Updated
# specification" line. Before, `this` packed the compiled clauses, hidden
# predictions included, and o3 printed them.
add_multiline_repl_test(revision_pointwise-this_after_complement_update_names_no_hidden_stream
	"Updated specification[^\n]*o2\\[t\\](:bv\\[1\\])? = 0[^\n]*\n.*o3\\[2\\] *:= [^\n]*o2\\[t\\](:bv\\[1\\])? = 0"
	STDIN "run 3 steps G(u[t] = i1[t] && o1[t]:bv[1] = 1 && o3[t]:tau = this[t])\\n{ always o2[t]:bv[1] = 0 }:tau'\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "Updated specification[^\n]*w_ps|:= [^\n]*w_ps|no update|Assertion|Aborted"
	REQUIRES bv)

# UNVERIFIED (hand derivation, not run; 21 Dec 2026). A complement update is
# exactly the complement: the input path it breaks the literal on may start
# with any value.
#   phi = G(u = i1 && o3 = this) && G(o2 = 0). Step 0: u = {A}:tau', A =
#   `i1[0] = 0 || o2[0]:bv[1] = 0`, in effect from step 1, so A reads step 1:
#   a program breaks A on a path exactly when it plays o2[1] = 1 where
#   i1[1] != 0. The compiled update is one clause, `G(guard) -> !A`, the
#   guard reading i1 on the update's clock and a hidden prediction of it,
#   the first value <:f> a hidden choice constant chosen when the revision
#   is planned, nonzero (with 0 the guard asks i1[1] = 0 and !A asks
#   i1[1] != 0: the environment follows the path and the game is lost).
#   A' is realizable (o2[1] = 1 does it); phi && A' is not (o2 = 0 at every
#   step). The update is no conjunction of always and sometimes statements,
#   so no candidate of the revision operator is built; a candidate revised by
#   one disjunct of the clause, `!G(guard)` or `!A`, is lost (the
#   environment follows the predicted path, or plays i1[1] = 0), and so is
#   any with G(o2 = 0). The last candidate is played: the update whole with
#   the part it does not touch, G(u = i1 && o3 = this). Its clause is the
#   update's as prepared (update() finds it there), so the term stands for
#   it.
#   Before the update's clauses were read on its own clock, the guard read
#   the prediction of i1[1] from the step before the update as 0: no
#   program broke A, every candidate was refuted, and no update was
#   performed.
#   `this` from step 1, and the "Updated specification" line, which takes
#   the same path (spec_as_shown): the kept clauses that read nothing
#   hidden, intersected with the complement as written, its fixed steps
#   moved to step 1 (A read at step 1, as the update reads it):
#   `{ ... }:tau & { i1[1] = 0 || o2[1]:bv[1] = 0 }:tau'`. The values the
#   run plays at i1[1] and o2[1] go into the clause that reads the hidden
#   prediction, which still reads it, so the term is shown at steps 1 and
#   2 alike. No hidden name and no hidden constant is shown.
add_multiline_repl_test(revision_pointwise-complement_update_breaks_on_any_first_input
	"Updated specification[^\n]*o2\\[1\\](:bv\\[1\\])? = 0[^\n]*\n.*o3\\[[12]\\] *:= [^\n]*o2\\[1\\](:bv\\[1\\])? = 0"
	STDIN "run 3 steps G(u[t] = i1[t] && o3[t]:tau = this[t]) && G(o2[t]:bv[1] = 0)\\n{ i1[0] = 0 || o2[0]:bv[1] = 0 }:tau'\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|no exact written form|w_ps|Assertion|Aborted"
	REQUIRES bv)

# UNVERIFIED (hand derivation, not run; 21 Dec 2026). After a later revision,
# `this` never shows a complement update as written while the run plays it
# with its hidden choice fixed: either the clause is no longer there, or
# `this` is an error naming the reason. Whether a later revision may fix an
# earlier hidden choice is not settled; this is the current behaviour (a
# revision reads every constant the run chose at its value).
#   phi = G(u = i1 && o1 = 1 && o3 = this), no o2, no o5.
#   Step 0: u = {G o2 = 0}:tau', in effect from step 1. Compiled: one clause
#   C = `G(guard) -> F(o2 != 0)` (complemented(G o2 = 0)), the guard over i1
#   with its first value <:f>. phi shares no output with it, so the
#   revision plays phi && C, <:f> at a value v the game is won for (any:
#   o2 != 0 at some step does it). `this` at step 1 and the Updated line:
#   `{ phi }:tau & { always o2[t]:bv[1] = 0 }:tau'`, with <:f> as a constant
#   again (with_choices_written; with_played_values leaves it so).
#   Step 1: u = {G o5 = 1}:tau, in effect from step 2: a new output, nothing
#   to revise; the candidate is the running specification, as it runs, with
#   the update. The run's specification holds C with v in it. Then:
#   - C kept as it runs: it is a clause of the running specification only
#     with v in it, not as written (its <:f> as a constant): update() records
#     "a revision after the update fixed the first value ...", and `this` at
#     step 2 is that error (the clause admits the programs that break
#     G o2 = 0 on a path starting with i1[1] = v, not {G o2 = 0}'). Were the
#     clause rewritten as the revision reads the run before it, the reason
#     is the other one, "a revision combined ..."; both start "a revision".
#   - C dropped as a goal met (when the normalizer makes it one sometimes
#     statement, met at step 1 by i1[1] off the predicted path or by
#     o2[1] != 0): nothing hidden is left, and o3[2] is phi && G o5 = 1,
#     exact, with no o2 in it.
# Before, with_played_values put v back into the running specification as
# written, so the kept C counted as kept whole, and o3[2] showed
# `{ ... }:tau & { always o2[t]:bv[1] = 0 }:tau'`, a superset; with no
# error the step went on.
add_multiline_repl_test(revision_pointwise-this_after_a_fixed_complement_choice_is_an_error
	"o3\\[1\\] *:= [^\n]*o2\\[t\\](:bv\\[1\\])? = 0[^\n]*\n.*(no exact written form: a revision|o3\\[2\\] *:= [^\n]*o5\\[t\\](:bv\\[1\\])? = 1)"
	STDIN "run 4 steps G(u[t] = i1[t] && o1[t]:bv[1] = 1 && o3[t]:tau = this[t])\\n{ always o2[t]:bv[1] = 0 }:tau'\\n{ always o5[t]:bv[1] = 1 }:tau\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "o3\\[2\\] *:= [^\n]*o2\\[t\\]|w_ps|Assertion|Aborted"
	REQUIRES bv)

# UNVERIFIED (hand derivation, not run; 21 Dec 2026). A union update: `this`
# and the "Updated specification" line show the same value, the union as
# written, never only the operand the run chose.
#   phi = G(u = i1 && o1 = 1 && o3 = this). Step 0: u = {B}:tau | {A}:tau',
#   B = G o2 = 0, A = G o4 = 0, in effect from step 1. Compiled: the selector
#   is a hidden choice constant <:s>, B's clauses read `<:s> = 0`, the
#   clause of A' (with its first prediction <:f>) `<:s> != 0`. phi shares no
#   output with it: the revision plays phi with the update, <:s> and <:f> at
#   the values its game is won for (either operand wins).
#   The run's specification holds those values; `this` (from step 1) and
#   the Updated line both read it with the choices as constants again
#   (with_choices_written) and take the union over <:s> = 0 and 1: with 0,
#   `{ phi && B }:tau` (and the term as written, B being a subset of it, if
#   the clause of A' is still there); with 1, `{ phi }:tau & ({B}:tau |
#   {A}:tau')`. The union is phi & (B | A'), exact, and it holds both
#   operands as written, A' last: o2 then o4, and the complement mark.
# Before, with_played_values put the chosen value of <:s> back, so `this`
# showed only the operand the run chose (phi && B with <:s> = 0, no o4),
# while the Updated line showed the union: two answers for one
# specification.
add_multiline_repl_test(revision_pointwise-this_and_updated_line_show_a_union_update_as_written
	"Updated specification[^\n]*o2\\[t\\](:bv\\[1\\])? = 0[^\n]*o4\\[t\\](:bv\\[1\\])? = 0[^\n]*'[^\n]*\n.*o3\\[1\\] *:= [^\n]*o2\\[t\\](:bv\\[1\\])? = 0[^\n]*o4\\[t\\](:bv\\[1\\])? = 0[^\n]*'"
	STDIN "run 3 steps G(u[t] = i1[t] && o1[t]:bv[1] = 1 && o3[t]:tau = this[t])\\n{ always o2[t]:bv[1] = 0 }:tau | { always o4[t]:bv[1] = 0 }:tau'\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "no exact written form|no update|w_ps|Assertion|Aborted"
	REQUIRES bv)

# UNVERIFIED (hand derivation, not run; 21 Dec 2026). A term shown as written
# is shown only while the specification still holds every clause of it:
# never beside a clause a later revision put in place of one of its own.
#   phi = G(u = i1 && o1 = 1 && o3 = this). Step 0: u = {G o2 = 0}:tau' &
#   {G o4 = 0}:tau, in effect from step 1: the clause C of the complement
#   (reads its hidden streams) and `always o4 = 0` (reads nothing hidden).
#   phi shares no output with it: the revision plays phi with both. `this`
#   at step 1: `{ phi && G o4 = 0 }:tau & ({G o2 = 0}:tau' & {G o4 = 0}:tau)`.
#   Step 1: u = {G o4 = 1}:tau, in effect from step 2: `always o4 = 0` gives
#   way to `always o4 = 1` (the update holds unconditionally), C is kept as
#   it runs (or dropped as a goal met, as in the test above).
#   - C kept: its first prediction is fixed (the reason of the test above),
#     and `always o4 = 0`, a clause of the term, is no clause of the revised
#     specification (update(): "a revision changed a statement of a union
#     or complement value after it took effect ..."): `this` at step 2 is
#     an error that starts "a revision".
#   - C dropped: nothing hidden is left, and o3[2] is phi && G o4 = 1.
# Before, `this` at step 2 was `{ phi && G o4 = 1 }:tau & ({G o2 = 0}:tau' &
# {G o4 = 0}:tau)`: the term's old `o4 = 0` beside the new `o4 = 1`, 0 for a
# realizable specification.
add_multiline_repl_test(revision_pointwise-this_after_a_revised_clause_of_a_term_is_exact_or_an_error
	"o3\\[1\\] *:= [^\n]*o4\\[t\\](:bv\\[1\\])? = 0[^\n]*\n.*(no exact written form: a revision|o3\\[2\\] *:= [^\n]*o4\\[t\\](:bv\\[1\\])? = 1)"
	STDIN "run 4 steps G(u[t] = i1[t] && o1[t]:bv[1] = 1 && o3[t]:tau = this[t])\\n{ always o2[t]:bv[1] = 0 }:tau' & { always o4[t]:bv[1] = 0 }:tau\\n{ always o4[t]:bv[1] = 1 }:tau\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "o3\\[2\\] *:= [^\n]*o4\\[t\\](:bv\\[1\\])? = 0|w_ps|Assertion|Aborted"
	REQUIRES bv)
