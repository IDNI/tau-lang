# Revision by an update psi of the running specification phi is the
# pointwise revision operator (TABA, "Pointwise Revision"), at every step:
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
# (psi2 lost where it still held) and i3 was no longer read. Of the values chi
# leaves, the run plays one that keeps the newest of the older statements it can
# keep: at step 2 psi1 leaves 2 of {1,2,3}. Only then the preferred value counts
# (output-prefer): 1 of {1,3} at step 3.
add_multiline_repl_test(revision_pointwise-updates_in_a_row
	"o1\\[1\\] *:= [{]? ?0 ?[}]?\n.*o1\\[2\\] *:= [{]? ?2 ?[}]?\n.*o1\\[3\\] *:= [{]? ?1 ?[}]?\n.*o1\\[4\\] *:= [{]? ?1 ?[}]?\n.*o1\\[5\\] *:= [{]? ?1 ?[}]?\n"
	STDIN "run 6 steps G(u[t] = i1[t]) && G(o1[t]:bv[2] = i3[t]:bv[2])\\nalways (o1[t]:bv[2] = 0 || o1[t]:bv[2] = { 2 }:bv[2])\\n0\\nalways o1[t]:bv[2] != 0\\n0\\nalways o1[t]:bv[2] != { 2 }:bv[2]\\n0\\nalways o1[t]:bv[2] != { 3 }:bv[2]\\n0\\nF\\n0\\nF\\n0\\nq\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o1=1"
	FAIL_REGEX "o1\\[2\\] *:= (\\{ )?[013]|o1\\[[345]\\] *:= (\\{ )?[023]|no solvable alternative|Error|Assertion|Aborted"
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

# One guard within the other: the clauses behind the inner one are rules of their own too.
# The run reads o7 a step back, so the start writes a guard around the whole body, and
# the one in the text is the inner one.
add_multiline_repl_test(revision_pointwise-outputs_behind_a_guard_within_a_guard_stay_apart
	"o7\\[2\\] *:= 1\n.*o7\\[3\\] *:= 1\n.*o7\\[4\\] *:= 1\n.*o7\\[5\\] *:= 1\n"
	STDIN "run 6 steps (always u[t] = i1[t]) && (always (o9[t]:bv[1] = i2[t]:bv[1] && ([t > 0] -> ((i2[t]:bv[1] = 1 -> o7[t-1]:bv[1] = 1) && o10[t]:bv[1] = o9[t]:bv[1])))).\\nF.\\n1\\nalways o9[t]:bv[1] = 0.\\n1\\nF.\\n1\\nF.\\n1\\nF.\\n1\\nF.\\n1\\nq\\nq\\n"
	FAIL_REGEX "o7\\[[0-5]\\] *:= 0|o9\\[[2-5]\\] *:= 1|no update was performed|Error|Assertion|Aborted"
	REQUIRES bv)
# Both guards in the text, and no rule that reads a step back.
add_multiline_repl_test(revision_pointwise-outputs_behind_two_guards_of_the_text_stay_apart
	"o7\\[2\\] *:= 1\n.*o7\\[3\\] *:= 1\n.*o7\\[4\\] *:= 1\n.*o7\\[5\\] *:= 1\n"
	STDIN "run 6 steps (always u[t] = i1[t]) && (always o4[t]:bv[1] = i2[t]:bv[1]) && (always ([t > 0] -> (o9[t]:bv[1] = i2[t]:bv[1] && ([t > 1] -> ((i2[t]:bv[1] = 1 -> o7[t]:bv[1] = 1) && o10[t]:bv[1] = o9[t]:bv[1]))))).\\nF.\\n1\\nalways o9[t]:bv[1] = 0.\\n1\\nF.\\n1\\nF.\\n1\\nF.\\n1\\nF.\\n1\\nq\\nq\\n"
	FAIL_REGEX "o7\\[[2-5]\\] *:= 0|o9\\[[2-5]\\] *:= 1|no update was performed|Error|Assertion|Aborted"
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

# UNVERIFIED (hand derivation, not run; 22 Dec 2026). A part an earlier
# revision rebuilt reads the steps before it started, also when a later
# revision keeps it. The run prefers o1 = 1 (output-prefer).
#   phi = o1 != 2 (bv[2]): o1[0] = o1[1] = 1. Step 1: psi1 = o1[t] !=
#   o1[t-2], in effect from step 2: o1[2] != o1[0] = 1, so o1[2] in {0,3}.
#   Step 2: always o4 = 1, in effect from step 3, shares no output with the
#   part, which plays on: o1[3] != o1[1] = 1, so o1[3] in {0,3}, and o1[4]
#   != o1[2] is met by the preferred 1.
add_multiline_repl_test(revision_pointwise-kept_part_reads_the_steps_before_its_start
	"o1\\[2\\] *:= (\\{ )?[03]( \\})?\n.*o1\\[3\\] *:= (\\{ )?[03]( \\})?\n.*o1\\[4\\] *:= (\\{ )?1( \\})?\n"
	STDIN "run 5 steps G(u[t] = i1[t]) && G(o1[t]:bv[2] != { 2 }:bv[2])\\nF\\nalways o1[t]:bv[2] != o1[t-2]:bv[2]\\nalways o4[t]:bv[1] = 1\\nF\\nF\\nq\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o1=1"
	FAIL_REGEX "o1\\[[23]\\] *:= (\\{ )?[12]|Error|Assertion|Aborted"
	REQUIRES bv)

# UNVERIFIED (hand derivation, not run; 22 Dec 2026). An alternative that
# holds for some inputs only plays at the first steps of a revision wherever
# it has a solution there, reading the values the run played. The run prefers
# o1 = 0 (output-prefer).
#   phi = o1 = i3 (bv[2]), i3 = 1, 1, 2, 3, 1. Step 1: psi = o1[t] !=
#   o1[t-2], in effect from step 2. chi plays phi && psi where i3 !=
#   o1[t-2], else psi: o1[2] = 2 (o1[0] = 1), o1[3] = 3 (o1[1] = 1) and
#   o1[4] = 1 (o1[2] = 2).
add_multiline_repl_test(revision_pointwise-conditional_alternative_plays_at_the_first_steps
	"o1\\[2\\] *:= (\\{ )?2( \\})?\n.*o1\\[3\\] *:= (\\{ )?3( \\})?\n.*o1\\[4\\] *:= (\\{ )?1( \\})?\n"
	STDIN "run 5 steps G(u[t] = i1[t]) && G(o1[t]:bv[2] = i3[t]:bv[2])\\nF\\n1\\nalways o1[t]:bv[2] != o1[t-2]:bv[2]\\n1\\nF\\n2\\nF\\n3\\nF\\n1\\nq\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o1=0"
	FAIL_REGEX "o1\\[[23]\\] *:= (\\{ )?0|Error|Assertion|Aborted"
	REQUIRES bv)

# UNVERIFIED (hand derivation, not run; 22 Dec 2026). The same for an
# alternative that reads its own step only, beside a kept part that looks
# back. The run prefers o1 = 1 (output-prefer).
#   phi = o1 = i3 (bv[2]), i3 = 1, 1, 2, 3, 0; beside it the part of o2
#   looks back one step. Step 1: psi = o1 != 0, in effect from step 2. The
#   part plays phi && psi where that has a solution (i3 != 0), else psi:
#   o1[2] = 2, o1[3] = 3, and at step 4 (i3 = 0) psi plays: o1[4] = 1.
add_multiline_repl_test(revision_pointwise-conditional_own_step_alternative_plays_at_the_first_steps
	"o1\\[2\\] *:= (\\{ )?2( \\})?\n.*o1\\[3\\] *:= (\\{ )?3( \\})?\n.*o1\\[4\\] *:= (\\{ )?1( \\})?\n"
	STDIN "run 5 steps G(u[t] = i1[t]) && G(o1[t]:bv[2] = i3[t]:bv[2]) && G([t > 0] -> o2[t]:bv[1] != o2[t-1]:bv[1])\\nF\\n1\\nalways o1[t]:bv[2] != 0\\n1\\nF\\n2\\nF\\n3\\nF\\n0\\nq\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o1=1"
	FAIL_REGEX "o1\\[2\\] *:= (\\{ )?[013]|Error|Assertion|Aborted"
	REQUIRES bv)

# UNVERIFIED (hand derivation, not run; 22 Dec 2026). A clause that looks
# back of an alternative that holds for some inputs only is asked at each
# step the alternative plays, the first ones included. The run prefers o1 = 1
# (output-prefer).
#   phi = ([t > 0] -> o1 != o1[t-1]) && o1 != i3 && o1 != 3 (bv[2]), i3 = 2,
#   2, 1, 2, 2: o1[0] = 1, o1[1] = 0. Step 1: psi = o1 != o1[t-2] && o1 !=
#   0, in effect from step 2. phi && psi leaves one value at steps 2 and 3:
#   o1[2] = 2 (not 0 = o1[1], 1 = i3 = o1[0], 3) and o1[3] = 1 (not 2 =
#   o1[2] = i3, 3, 0). At step 4 it has no solution (not 1, 2, 3, 0) while
#   phi has one (o1 = 0), so psi alone plays: o1[4] in {1,3}.
add_multiline_repl_test(revision_pointwise-lookback_clause_holds_at_the_first_steps_of_a_conditional_alternative
	"o1\\[2\\] *:= (\\{ )?2( \\})?\n.*o1\\[3\\] *:= (\\{ )?1( \\})?\n.*o1\\[4\\] *:= (\\{ )?[13]( \\})?\n"
	STDIN "run 5 steps G(u[t] = i1[t]) && G(([t > 0] -> o1[t]:bv[2] != o1[t-1]:bv[2]) && o1[t]:bv[2] != i3[t]:bv[2] && o1[t]:bv[2] != { 3 }:bv[2])\\nF\\n2\\nalways (o1[t]:bv[2] != o1[t-2]:bv[2] && o1[t]:bv[2] != 0)\\n2\\nF\\n1\\nF\\n2\\nF\\n2\\nq\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o1=1"
	FAIL_REGEX "o1\\[2\\] *:= (\\{ )?[013]|o1\\[3\\] *:= (\\{ )?[023]|Error|Assertion|Aborted"
	REQUIRES bv)

# UNVERIFIED (hand derivation, not run; 22 Dec 2026). An update holds from
# the step it takes effect at, and so does the running clause it goes with.
#   phi = [t > 0] -> o1[t] != o1[t-1] (bv[2]); at step 1 the update
#   psi = always (o1 != 0 && o1 != 3), in effect from step 2. phi && psi has
#   a solution at every step (one of 1 and 2 is not o1[t-1]), so o1 is 1 or 2
#   from step 2 on and changes at each step.
add_multiline_repl_test(revision_pointwise-update_holds_with_a_running_lookback_from_its_first_step
	"(o1\\[2\\] *:= [{]? ?1 ?[}]?\n.*o1\\[3\\] *:= [{]? ?2 ?[}]?\n.*o1\\[4\\] *:= [{]? ?1 ?[}]?\n|o1\\[2\\] *:= [{]? ?2 ?[}]?\n.*o1\\[3\\] *:= [{]? ?1 ?[}]?\n.*o1\\[4\\] *:= [{]? ?2 ?[}]?\n)"
	STDIN "run 5 steps always (u[t] = i1[t] && ([t > 0] -> o1[t]:bv[2] != o1[t-1]:bv[2]))\\nF\\nalways (o1[t]:bv[2] != 0 && o1[t]:bv[2] != { 3 }:bv[2])\\nF\\nF\\nF\\nq\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o1=3"
	FAIL_REGEX "o1\\[[234]\\] *:= (\\{ )?[03]|Error|Assertion|Aborted"
	REQUIRES bv)

# UNVERIFIED (hand derivation, not run; 22 Dec 2026). An earlier update is
# part of the running specification, and holds with the later one from its
# first step.
#   phi = [t > 0] -> o1[t] != o1[t-1] (bv[2]). Step 1: psi1 = o1 != 1, in
#   effect from step 2. Step 2: psi2 = o1 != 0, in effect from step 3: phi &&
#   psi1 && psi2 has a solution at every step, so o1 is 2 or 3 from step 3 on
#   and changes at each step.
add_multiline_repl_test(revision_pointwise-earlier_update_holds_at_the_first_steps
	"(o1\\[3\\] *:= [{]? ?2 ?[}]?\n.*o1\\[4\\] *:= [{]? ?3 ?[}]?\n.*o1\\[5\\] *:= [{]? ?2 ?[}]?\n|o1\\[3\\] *:= [{]? ?3 ?[}]?\n.*o1\\[4\\] *:= [{]? ?2 ?[}]?\n.*o1\\[5\\] *:= [{]? ?3 ?[}]?\n)"
	STDIN "run 6 steps always (u[t] = i1[t] && ([t > 0] -> o1[t]:bv[2] != o1[t-1]:bv[2]))\\nF\\nalways o1[t]:bv[2] != { 1 }:bv[2]\\nalways o1[t]:bv[2] != 0\\nF\\nF\\nF\\nq\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o1=1"
	FAIL_REGEX "o1\\[[345]\\] *:= (\\{ )?[01]|Error|Assertion|Aborted"
	REQUIRES bv)

# UNVERIFIED (hand derivation, not run; 22 Dec 2026). The same for a clause
# of the specification the run started with: phi = ([t > 0] -> o1[t] !=
# o1[t-1]) && o1 != 1 (bv[2]); at step 1 psi = o1 != 0, in effect from step
# 2: o1 is 2 or 3 from step 2 on and changes at each step.
add_multiline_repl_test(revision_pointwise-running_clause_holds_at_the_first_steps
	"(o1\\[2\\] *:= [{]? ?2 ?[}]?\n.*o1\\[3\\] *:= [{]? ?3 ?[}]?\n.*o1\\[4\\] *:= [{]? ?2 ?[}]?\n|o1\\[2\\] *:= [{]? ?3 ?[}]?\n.*o1\\[3\\] *:= [{]? ?2 ?[}]?\n.*o1\\[4\\] *:= [{]? ?3 ?[}]?\n)"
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
	"(o2\\[1\\] *:= [{]? ?0 ?[}]?\n.*o2\\[2\\] *:= [{]? ?0 ?[}]?\n.*o2\\[3\\] *:= [{]? ?0 ?[}]?\n|o3\\[1\\] *:= [{]? ?0 ?[}]?\n.*o3\\[2\\] *:= [{]? ?0 ?[}]?\n.*o3\\[3\\] *:= [{]? ?0 ?[}]?\n)"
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

# Both alternatives speak of o2, and one of them holds together with phi: it
# is the one taken, whichever comes first in the normal form of the union.
#   phi = G o2 = v; at step 0 u = {G (o2 = 1 && o3 = 1)}:tau |
#   {G (o2 = 0 && o3 = 1)}:tau. phi && psi has a program, so it is the
#   revision: o2 = v and o3 = 1 at steps 1, 2 and 3.
foreach(v IN ITEMS 0 1)
	math(EXPR w "1 - ${v}")
	add_multiline_repl_test(revision_pointwise-union_update_that_fits_${v}
		"o2\\[3\\] *:= (\\{ )?${v}( \\})?\n.*o3\\[3\\] *:= (\\{ )?1( \\})?\n"
		STDIN "run 4 steps G(u[t] = i1[t]) && G(o2[t]:bv[1] = ${v})\\n{ always (o2[t]:bv[1] = 1 && o3[t]:bv[1] = 1) }:tau | { always (o2[t]:bv[1] = 0 && o3[t]:bv[1] = 1) }:tau\\nF\\nF\\nF\\nq\\nq\\nq\\n"
		FAIL_REGEX "o2\\[[123]\\] *:= (\\{ )?${w}|o3\\[[123]\\] *:= (\\{ )?0|w_ps[^\\n]*:=|no update|Error|Assertion|Aborted"
		REQUIRES bv)
endforeach()
# Neither side of the union holds together with phi from the values played, and
# the side chosen first may lose for good where the other one asks phi to give
# way at one step only: the other side is then asked before anything weaker.
#   phi = G([t > 0] -> o1 = i2[t-1]), i2 = 0 0 1 0 0; at step 0 u = {G o1 = 1} |
#   {G([t = 0] -> o1 = 1)}. The right side: o1[1] = 1, then the copy again,
#   o1 = 0 1 0 1 0. The left side would leave o1 = 1 at every step.
set(_union_always "{ G(o1[t]:bv[1] = 1) }:tau")
set(_union_once "{ G([t = 0] -> o1[t]:bv[1] = 1) }:tau")
foreach(_case IN ITEMS "left|${_union_always} | ${_union_once}"
	"right|${_union_once} | ${_union_always}")
	string(FIND "${_case}" "|" _at)
	string(SUBSTRING "${_case}" 0 ${_at} _name)
	math(EXPR _at "${_at} + 1")
	string(SUBSTRING "${_case}" ${_at} -1 _union)
	add_multiline_repl_test(revision_pointwise-union_update_asks_the_other_side_${_name}
		"o1\\[1\\] *:= 1\n.*o1\\[2\\] *:= 0\n.*o1\\[3\\] *:= 1\n.*o1\\[4\\] *:= 0\n"
		STDIN "run 5 steps G(u[t] = i1[t]) && G([t > 0] -> o1[t]:bv[1] = i2[t-1]:bv[1])\\n${_union}\\n0\\nF\\n0\\nF\\n1\\nF\\n0\\nF\\n0\\nq\\n"
		FAIL_REGEX "could not be decided|w_ps[^\\n]*:=|Error|Assertion|Aborted"
		REQUIRES bv)
endforeach()
# Neither side fits phi here, and a run by either is one of the union.
#   phi = o1 changes at every step from 1 on, i2 = 1 1 0 1 0; at step 0
#   u = {G o1 = i2} | {G([t = 2] -> o1 = 1)}: o1 = 1 1 0 1 0 by the left side,
#   and by the right one 1 0 1 1 0, as phi gives way at step 3 only. No rule
#   reads i2 before the union, so step 0 does not ask for it.
set(_union_copy "{ G(o1[t]:bv[1] = i2[t]:bv[1]) }:tau")
set(_union_step "{ G([t = 2] -> o1[t]:bv[1] = 1) }:tau")
foreach(_case IN ITEMS "left|${_union_copy} | ${_union_step}"
	"right|${_union_step} | ${_union_copy}")
	string(FIND "${_case}" "|" _at)
	string(SUBSTRING "${_case}" 0 ${_at} _name)
	math(EXPR _at "${_at} + 1")
	string(SUBSTRING "${_case}" ${_at} -1 _union)
	add_multiline_repl_test(revision_pointwise-union_update_beside_a_rule_with_memory_${_name}
		"o1\\[1\\] *:= (1\n.*o1\\[2\\] *:= 0|0\n.*o1\\[2\\] *:= 1)\n.*o1\\[3\\] *:= 1\n.*o1\\[4\\] *:= 0\n"
		STDIN "run 5 steps G(u[t] = i1[t]) && G([t > 0] -> o1[t]:bv[1] = o1[t-1]:bv[1]') && o1[0]:bv[1] = 1\\n${_union}\\nF\\n1\\nF\\n0\\nF\\n1\\nF\\n0\\nq\\nq\\n"
		FAIL_REGEX "could not be decided|w_ps[^\\n]*:=|Error|Assertion|Aborted"
		REQUIRES bv)
endforeach()
# The specification a union left is a disjunction. An update that contradicts
# it revises that part alone: u = i1 is kept, so the next update is read.
#   Step 0: {G o3 = 1} | {G (o3 = 1 && o4 = 1)}; step 1: G o3 = 0, in effect
#   from step 2; step 2: G o5 = 1, in effect from step 3, beside o3 = 0.
add_multiline_repl_test(revision_pointwise-update_after_a_union_keeps_the_update_stream
	"o3\\[3\\] *:= (\\{ )?0( \\})?\n.*o5\\[3\\] *:= (\\{ )?1( \\})?\n"
	STDIN "run 4 steps G(u[t] = i1[t]) && G(o2[t]:bv[1] = 1)\\n{ always o3[t]:bv[1] = 1 }:tau | { always (o3[t]:bv[1] = 1 && o4[t]:bv[1] = 1) }:tau\\n{ always o3[t]:bv[1] = 0 }:tau\\n{ always o5[t]:bv[1] = 1 }:tau\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "o2\\[[123]\\] *:= (\\{ )?0|w_ps[^\\n]*:=|no update|Error|Assertion|Aborted"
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

# An update by a complement, `{ always o2 = 0 }'`, compiles to a choice between
# two goals. The next update changes the rule of o4: the rules of u and o1
# stay. Before, the second update took the place of every rule.
add_multiline_repl_test(revision_pointwise-an_update_after_a_complement_keeps_the_other_rules
	"o4\\[1\\] *:= 0\n.*o1\\[2\\] *:= 1\n.*o4\\[2\\] *:= 1\n.*u\\[2\\] *:= always o5.*o1\\[3\\] *:= 1\n.*o5\\[3\\] *:= 1\n"
	STDIN "run 4 steps G(u[t] = i1[t] && o1[t]:bv[1] = 1 && o4[t]:bv[1] = 0)\\n{ always o2[t]:bv[1] = 0 }:tau'\\nalways o4[t]:bv[1] = 1\\nalways o5[t]:bv[1] = 1\\nF\\nq\\nq\\n"
	FAIL_REGEX "o1\\[[0-9]\\] *:= 0|Error|Assertion|Aborted|no update was performed" REQUIRES bv)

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

# A complement the run has met is gone at the next update, and `this` is exact:
# at step 1 the input is {G o4 = 1} or {G o5 = 1}, which is not the value the
# complement predicts there (the run takes 0), so the program is outside
# {G o2 = 0} whatever o2 is. The prediction of a later step reads the step
# before it, which is no reason to ask for the goal a step later.
foreach(_case "beside_a_revised_rule|{ always o2[t]:bv[1] = 0 }:tau' & { always o4[t]:bv[1] = 0 }:tau|4"
	"beside_a_new_rule|{ always o2[t]:bv[1] = 0 }:tau'|5")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _value)
	list(GET _case 2 _o)
	add_multiline_repl_test(revision_pointwise-a_complement_the_input_met_is_gone_${_name}
		"o3\\[2\\] *:= [^\n]*o${_o}\\[t\\](:bv\\[1\\])?(' = 0| = 1)[^\n]*\n.*o${_o}\\[3\\] *:= 1"
		STDIN "run 4 steps G(u[t] = i1[t] && o1[t]:bv[1] = 1 && o3[t]:tau = this[t])\\n${_value}\\n{ always o${_o}[t]:bv[1] = 1 }:tau\\nF\\nF\\nq\\nq\\n"
		FAIL_REGEX "o3\\[2\\] *:= [^\n]*o2\\[t\\]|no exact written form|w_ps|Assertion|Aborted"
		REQUIRES bv)
endforeach()

# A union or complement value beside another statement is shown as written, in
# either order of the two: the check that each clause of the value is still one
# of the specification took the clause that stands first for another one.
foreach(_case "first:{ always o2[t]:bv[1] = 0 }:tau' & { always o4[t]:bv[1] = 0 }:tau"
	"last:{ always o4[t]:bv[1] = 0 }:tau & { always o2[t]:bv[1] = 0 }:tau'")
	string(FIND "${_case}" ":" _at)
	string(SUBSTRING "${_case}" 0 ${_at} _name)
	math(EXPR _at "${_at} + 1")
	string(SUBSTRING "${_case}" ${_at} -1 _value)
	add_multiline_repl_test(revision_pointwise-a_complement_standing_${_name}_is_shown_as_written
		"Updated specification[^\n]*o2\\[t\\](:bv\\[1\\])? = 0 }:tau'[^\n]*\n.*o3\\[1\\] *:= [^\n]*o4\\[t\\](:bv\\[1\\])? = 0[^\n]*\n.*o3\\[2\\] *:= [^\n]*o4\\[t\\](:bv\\[1\\])? = 0"
		STDIN "run 3 steps G(u[t] = i1[t] && o3[t]:tau = this[t])\\n${_value}\\nF\\nF\\nq\\nq\\n"
		FAIL_REGEX "no exact written form|w_ps|Assertion|Aborted"
		REQUIRES bv)
endforeach()

# --- the first steps of an update read the values the run played -------------
# UNVERIFIED (hand derivations, not run; 22 Dec 2026). An update written at
# step s holds at every step from s+1 on; its clauses that look back read the
# values of the steps before s+1 the run played.

# phi = [t < 2] -> o1 = 2; the update o1[t] = o1[t-1], written at step 1,
# holds from step 2: o1[2] = o1[1] = 2 and o1[3] = 2.
add_multiline_repl_test(revision_pointwise-lookback_update_reads_the_played_step
	"o1\\[2\\] *:= (\\{ )?2( \\})?\n.*o1\\[3\\] *:= (\\{ )?2( \\})?\n"
	STDIN "run 4 steps G(u[t] = i1[t]) && G([t < 2] -> o1[t]:bv[2] = { 2 }:bv[2])\\nF\\nalways o1[t]:bv[2] = o1[t-1]:bv[2]\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "no update|Error|Assertion|Aborted"
	REQUIRES bv)

# phi = o1 = i2, i2 = 1, 2, 3, 0; the update o1[t] = i2[t-1], written at step
# 1, contradicts phi at steps 2 and 3 (i2 changes), so it plays alone there:
# o1[2] = i2[1] = 2, o1[3] = i2[2] = 3.
add_multiline_repl_test(revision_pointwise-lookback_update_reads_the_input_of_its_step
	"o1\\[2\\] *:= (\\{ )?2( \\})?\n.*o1\\[3\\] *:= (\\{ )?3( \\})?\n"
	STDIN "run 4 steps G(u[t] = i1[t]) && G(o1[t]:bv[2] = i2[t]:bv[2])\\nF\\n1\\nalways o1[t]:bv[2] = i2[t-1]:bv[2]\\n2\\nF\\n3\\nF\\n0\\nq\\nq\\nq\\n"
	FAIL_REGEX "no update|Error|Assertion|Aborted"
	REQUIRES bv)

# The same with a goal in the update: o1[t] = i2[t-1] holds from step 1, i2
# = 1, 0, 1: o1[1] = 1 and o1[2] = 0. The goal o3 = 1 changes nothing of it.
add_multiline_repl_test(revision_pointwise-lookback_update_with_a_goal
	"o1\\[1\\] *:= 1\n.*o1\\[2\\] *:= 0\n"
	STDIN "run 3 steps G(u[t] = i1[t]) && G(o1[t]:sbf = i2[t]:sbf)\\n(always o1[t]:sbf = i2[t-1]:sbf) && (sometimes o3[t]:sbf = 1)\\n1\\nF\\n0\\nF\\n1\\nq\\nq\\nq\\n"
	FAIL_REGEX "no update|Error|Assertion|Aborted")

# A counter goes on when an update revises the part it is in: o1 counts from
# 0, and the update o3 = o1, written at step 2, joins its part: o1 = o3 = 3
# at step 3 and 4 at step 4.
add_multiline_repl_test(revision_pointwise-counter_goes_on_in_a_revised_part
	"o1\\[3\\] *:= (\\{ )?3( \\})?\n.*o3\\[3\\] *:= (\\{ )?3( \\})?\n.*o1\\[4\\] *:= (\\{ )?4( \\})?\n.*o3\\[4\\] *:= (\\{ )?4( \\})?\n"
	STDIN "run 5 steps G(u[t] = i1[t]) && (o1[0]:bv[4] = 0) && G([t > 0] -> o1[t]:bv[4] = o1[t-1]:bv[4] + { 1 }:bv[4])\\nF\\nF\\nalways o3[t]:bv[4] = o1[t]:bv[4]\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "no update|Error|Assertion|Aborted"
	REQUIRES bv)

# ... and when an update leaves its part as it is, beside a clause that looks
# back five steps: o1 counts from 0, o3[t] = o1[t-5], and the update o4 =
# o1[-1], written at step 8, reads o1[8] = 8: at step 9 o1 = 9, o3 = 4 and
# o4 = 8.
add_multiline_repl_test(revision_pointwise-counter_goes_on_in_a_kept_part
	"o1\\[9\\] *:= (\\{ )?9( \\})?\n.*o3\\[9\\] *:= (\\{ )?4( \\})?\n.*o4\\[9\\] *:= (\\{ )?8( \\})?\n"
	STDIN "run 10 steps G(u[t] = i1[t]) && (o1[0]:bv[8] = 0) && G([t > 0] -> o1[t]:bv[8] = o1[t-1]:bv[8] + { 1 }:bv[8]) && G([t > 4] -> o3[t]:bv[8] = o1[t-5]:bv[8])\\nF\\nF\\nF\\nF\\nF\\nF\\nF\\nF\\nalways o4[t]:bv[8] = o1[-1]:bv[8]\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "no update|Error|Assertion|Aborted"
	REQUIRES bv)

# The running specification gives way only where it has no solution with the
# update: phi = ([t > 0] -> o1[t] = o1[t-1]) && o2 = o1, both 0 up to step
# 1; the update o1 = 1, written at step 1, has none with phi at step 2
# (o1[1] = 0), where it plays alone (o2 takes the preferred 0), and has one
# from step 3 on: o1 = o2 = 1.
add_multiline_repl_test(revision_pointwise-running_clause_gives_way_at_one_step
	"o1\\[2\\] *:= (\\{ )?1( \\})?\n.*o2\\[2\\] *:= (\\{ )?0( \\})?\n.*o1\\[3\\] *:= (\\{ )?1( \\})?\n.*o2\\[3\\] *:= (\\{ )?1( \\})?\n"
	STDIN "run 4 steps G(u[t] = i1[t]) && (o1[0]:bv[1] = 0) && G(([t > 0] -> o1[t]:bv[1] = o1[t-1]:bv[1]) && o2[t]:bv[1] = o1[t]:bv[1])\\nF\\nalways o1[t]:bv[1] = 1\\nF\\nF\\nq\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o2=0"
	FAIL_REGEX "no update|Error|Assertion|Aborted"
	REQUIRES bv)

# The first steps leave the later ones a solution: phi asks o3[8] = 0 and
# o3[10] = 1, and the update, written at step 8, that o3 is not 1 twice in a
# row. The run prefers o3 = 1, which o3[9] cannot take: o3[10] = 1 follows.
add_multiline_repl_test(revision_pointwise-first_steps_leave_the_next_a_solution
	"o3\\[9\\] *:= (\\{ )?0( \\})?\n.*o3\\[10\\] *:= (\\{ )?1( \\})?\n.*o3\\[11\\] *:= (\\{ )?0( \\})?\n"
	STDIN "run 12 steps G(u[t] = i1[t] && ([t = 8] -> o3[t]:bv[1] = 0) && ([t = 10] -> o3[t]:bv[1] = 1))\\nF\\nF\\nF\\nF\\nF\\nF\\nF\\nF\\nalways (o3[t]:bv[1] = 0 || o3[t-1]:bv[1] = 0)\\nF\\nF\\nF\\nq\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o3=1"
	FAIL_REGEX "no update|Error|Assertion|Aborted"
	REQUIRES bv)

# An update with no program from the values the run played is refused, and
# the run goes on without it: with o1 = 0 at every step, `held` asks o1[1] =
# o1[0] = 0 and o1[1] = 1, and `played` asks o1[0] = 1 at step 1.
foreach(_case held played)
	if(_case STREQUAL "held")
		set(_update "always (o1[t]:bv[1] = o1[t-1]:bv[1] && o1[t]:bv[1] = 1)")
	else()
		set(_update "always o1[t-1]:bv[1] = 1")
	endif()
	add_multiline_repl_test(revision_pointwise-update_refused_by_the_played_values_${_case}
		"no update was performed.*o1\\[1\\] *:= (\\{ )?0( \\})?\n.*o1\\[2\\] *:= (\\{ )?0( \\})?\n"
		STDIN "run 3 steps G(u[t] = i1[t] && o1[t]:bv[1] = 0)\\n${_update}\\nF\\nF\\nq\\nq\\nq\\n"
		FAIL_REGEX "Updated specification|Assertion|Aborted"
		REQUIRES bv)
endforeach()

# An update that starts a sequence of its own guards its recurrence, as a
# specification does: written at step 0, it counts from o1[1] = 5. Without
# the guard it asks o1[1] = o1[0] + 1 = 1 too, and is refused.
add_multiline_repl_test(revision_pointwise-update_starts_a_sequence
	"o1\\[1\\] *:= (\\{ )?5( \\})?\n.*o1\\[2\\] *:= (\\{ )?6( \\})?\n"
	STDIN "run 3 steps G(u[t] = i1[t] && o1[t]:bv[4] = 0)\\nalways (([t > 0] -> o1[t]:bv[4] = o1[t-1]:bv[4] + { 1 }:bv[4]) && o1[0]:bv[4] = { 5 }:bv[4])\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "no update|Error|Assertion|Aborted"
	REQUIRES bv)
add_multiline_repl_test(revision_pointwise-update_starts_a_sequence_without_a_guard
	"no update was performed.*o1\\[1\\] *:= (\\{ )?0( \\})?\n"
	STDIN "run 3 steps G(u[t] = i1[t] && o1[t]:bv[4] = 0)\\nalways (o1[t]:bv[4] = o1[t-1]:bv[4] + { 1 }:bv[4] && o1[0]:bv[4] = { 5 }:bv[4])\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "Updated specification|Assertion|Aborted"
	REQUIRES bv)

# An update is refused also when it has a program for some inputs only: with o1[0] = 0 the update
# i2[t] & o1[t-1]' = 0 asks i2[1] = 0 of the input. A run started with it has
# a program (o1 = 1).
add_multiline_repl_test(revision_pointwise-update_refused_by_the_played_values_for_some_inputs
	"no update was performed.*o1\\[1\\] *:= 0\n.*o1\\[2\\] *:= 0\n"
	STDIN "run 3 steps G(u[t] = i1[t] && o1[t]:sbf = 0)\\nalways (i2[t]:sbf & o1[t-1]:sbf') = 0\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "Updated specification|Assertion|Aborted")

# An update that depends on a step before step 0 is refused, as a
# specification is: written at step 0, o1[t] = o2[t-2] reads o2[-1] at step
# 1; under
# [t > 0], which is false at its first step, it is accepted, and o1[2] =
# o2[0] = 1.
add_multiline_repl_test(revision_pointwise-read_before_step_0_is_refused
	"reads a step that does not exist.*no update was performed"
	STDIN "run 3 steps G(u[t] = i1[t] && o2[t]:bv[1] = 1)\\nalways o1[t]:bv[1] = o2[t-2]:bv[1]\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "Updated specification|Assertion|Aborted"
	REQUIRES bv)
add_multiline_repl_test(revision_pointwise-read_before_step_0_under_a_time_constraint
	"Updated specification.*o1\\[2\\] *:= (\\{ )?1( \\})?\n"
	STDIN "run 3 steps G(u[t] = i1[t] && o2[t]:bv[1] = 1)\\nalways ([t > 0] -> o1[t]:bv[1] = o2[t-2]:bv[1])\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "no update|Error|Assertion|Aborted"
	REQUIRES bv)

# A stream the run did not have has no step before the update (README, "What
# a step before the update reads"): written at step 0, o5[t] = i5[t-1] reads
# i5[0] at step 1, depends on it, and the update is refused, as is the same
# read of a new output, also as an equation, negated, in a disjunction or
# under a goal. Under a time constraint that leaves step 1 out it holds from
# step 2 on: i5[1] = 1 gives o5[2] = 1.
add_multiline_repl_test(revision_pointwise-new_input_has_no_step_before_the_update
	"reads a step that does not exist.*no update was performed.*Execution step: 2"
	STDIN "run 3 steps G(u[t] = i1[t] && o1[t]:bv[1] = 0)\\nalways o5[t]:bv[1] = i5[t-1]:bv[1]\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "Updated specification|Assertion|Aborted"
	REQUIRES bv)
add_multiline_repl_test(revision_pointwise-new_output_has_no_step_before_the_update
	"reads a step that does not exist.*no update was performed.*Execution step: 2"
	STDIN "run 3 steps G(u[t] = i1[t] && o1[t]:bv[1] = 0)\\nalways o5[t]:bv[1] != o5[t-1]:bv[1]\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "Updated specification|Assertion|Aborted"
	REQUIRES bv)
add_multiline_repl_test(revision_pointwise-new_stream_under_a_time_constraint
	"Updated specification.*o5\\[2\\] *:= (\\{ )?1( \\})?\n"
	STDIN "run 3 steps G(u[t] = i1[t] && o1[t]:bv[1] = 0)\\nalways ([t > 0] -> o5[t]:bv[1] = i5[t-1]:bv[1])\\nF\\n1\\nF\\n0\\nq\\nq\\nq\\n"
	FAIL_REGEX "no update|Error|Assertion|Aborted"
	REQUIRES bv)
# The starred read makes the comparison true there: the update is accepted, o5[1] is free, and i5[1] = 1 gives o5[2] = 1.
# A clause beside it holds from the first step on.
add_multiline_repl_test(revision_pointwise-weak_read_of_a_new_stream
	"Updated specification.*o6\\[1\\] *:= (\\{ )?1( \\})?\n.*o5\\[2\\] *:= (\\{ )?1( \\})?\n"
	STDIN "run 3 steps G(u[t] = i1[t] && o1[t]:bv[1] = 0)\\nalways (o6[t]:bv[1] = 1 && o5[t]:bv[1] = i5[t-1*]:bv[1])\\nF\\n1\\nF\\n0\\nq\\nq\\nq\\n"
	FAIL_REGEX "no update|Error|Assertion|Aborted"
	REQUIRES bv)
# A stream the run has: the starred read is the plain one, o2[0] = 1 at the
# update's first step.
add_multiline_repl_test(revision_pointwise-weak_read_of_a_played_step
	"Updated specification.*o1\\[1\\] *:= (\\{ )?1( \\})?\n"
	STDIN "run 3 steps G(u[t] = i1[t] && o2[t]:bv[1] = 1)\\nalways o1[t]:bv[1] = o2[t-1*]:bv[1]\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "no update|Error|Assertion|Aborted"
	REQUIRES bv)
# The same beside a rule of the run that looks back, for which the run writes its first
# steps out: o5 is free at step 1 and i5 of the step before after it, and o4 of the step
# before from step 1 on.
set(_looks_back "run 4 steps G(u[t]:tau = i1[t]:tau) && G (o4[t]:bv[1] = i2[t]:bv[1]) && G ([t > 0] -> o3[t]:bv[1] = o4[t-1]:bv[1])")
add_multiline_repl_test(revision_pointwise-weak_read_of_a_new_stream_beside_a_look_back
	"Updated specification.*o5\\[2\\] := 1\n.*o5\\[3\\] := 0\n"
	STDIN "${_looks_back}\\nalways o5[t]:bv[1] = i5[t-1*]:bv[1]\\n0\\nF\\n0\\n1\\nF\\n0\\n0\\nF\\n0\\n1\\nq\\nq\\nq\\n"
	FAIL_REGEX "no update|weak read|Error|Assertion|Aborted"
	REQUIRES bv)
add_multiline_repl_test(revision_pointwise-weak_read_of_a_played_step_beside_a_look_back
	"Updated specification.*o5\\[1\\] := 1\n.*o5\\[2\\] := 0\n.*o5\\[3\\] := 1\n"
	STDIN "${_looks_back}\\nalways o5[t]:bv[1] = o4[t-1*]:bv[1]\\n1\\nF\\n0\\nF\\n1\\nF\\n0\\nq\\nq\\nq\\n"
	FAIL_REGEX "no update|weak read|Error|Assertion|Aborted"
	REQUIRES bv)
# Written at step 0, the read of o2[-1] at step 1 is no reason to refuse:
# o1[2] = o2[0] = 1.
add_multiline_repl_test(revision_pointwise-weak_read_before_step_0
	"Updated specification.*o1\\[2\\] *:= (\\{ )?1( \\})?\n"
	STDIN "run 4 steps G(u[t] = i1[t] && o2[t]:bv[1] = 1)\\nalways o1[t]:bv[1] = o2[t-2*]:bv[1]\\nF\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "no update|Error|Assertion|Aborted"
	REQUIRES bv)
# A fixed step before the update: o2[-1] is o2[0] = 1 at the first update, and
# o2[-5] does not exist, which leaves o3 to the clause beside it.
add_multiline_repl_test(revision_pointwise-weak_read_of_a_fixed_step
	"Updated specification.*o1\\[1\\] *:= (\\{ )?1( \\})?\n"
	STDIN "run 3 steps G(u[t] = i1[t] && o2[t]:bv[1] = 1)\\nalways o1[t]:bv[1] = o2[-1*]:bv[1]\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "no update|Error|Assertion|Aborted"
	REQUIRES bv)
add_multiline_repl_test(revision_pointwise-weak_read_of_a_missing_fixed_step
	"Updated specification.*o3\\[1\\] *:= (\\{ )?1( \\})?\n"
	STDIN "run 3 steps G(u[t] = i1[t] && o2[t]:bv[1] = 0)\\nalways (o3[t]:bv[1] = o2[-5*]:bv[1] && o3[t]:bv[1] = 1)\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "no update|Error|Assertion|Aborted"
	REQUIRES bv)
# `!=` is the negation of `=`, so it is false where o2[-5] does not exist: the
# value of u is the empty set, as that of `always F`, and no update.
add_multiline_repl_test(revision_pointwise-weak_read_of_a_missing_fixed_step_disequality
	"u\\[0\\] *:= (\\{ )?(always )?F( \\})?"
	STDIN "run 3 steps G(u[t] = i1[t] && o2[t]:bv[1] = 0)\\nalways (o3[t]:bv[1] != o2[-5*]:bv[1] && o3[t]:bv[1] = 1)\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "Updated specification|Assertion|Aborted"
	REQUIRES bv)
# A star beside a call of a definition without types: o2[-5] does not exist, so
# `>` is true and the update holds, and `<=`, its negation, is false.
set(_run "p() := always o2[t] <= o3[t].\\nrun 3 steps G(u[t] = i1[t] && o2[t]:bv[2] = {1}:bv[2] && o3[t]:bv[2] != 0)")
add_multiline_repl_test(revision_pointwise-weak_read_beside_a_definition_without_types
	"Updated specification.*o3\\[1\\] *:= (\\{ )?2( \\})?\n"
	STDIN "${_run}\\nalways (p() && o3[t]:bv[2] = {2}:bv[2] && o3[t]:bv[2] > o2[-5*]:bv[2])\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "no update|Error|Assertion|Aborted"
	REQUIRES bv)
add_multiline_repl_test(revision_pointwise-weak_read_negated_beside_a_definition_without_types
	"u\\[0\\] *:= (\\{ )?(always )?F( \\})?"
	STDIN "${_run}\\nalways (p() && o3[t]:bv[2] = {2}:bv[2] && o3[t]:bv[2] <= o2[-5*]:bv[2])\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "Updated specification|Assertion|Aborted"
	REQUIRES bv)
# a test of floating-point values is one comparison there too
add_multiline_repl_test(revision_pointwise-weak_read_of_a_missing_fixed_step_float
	"Updated specification.*o3\\[1\\] *:= (\\{ )?1( \\})?\n"
	STDIN "run 3 steps G(u[t] = i1[t] && o2[t]:f16 = {1.0}:f16)\\nalways (signbit(o2[-5*]:f16) && o3[t]:bv[1] = 1)\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "no update|Error|Assertion|Aborted"
	REQUIRES bv)
# A negated comparison is false where the starred one is true: G !(o5 = i5[t-1])
# has no program at its first step, so the value of u is the empty set.
add_multiline_repl_test(revision_pointwise-weak_read_negated
	"no update|[Uu]nrealizable|[Rr]efused|not performed|the rule was not applied"
	STDIN "run 3 steps G(u[t] = i1[t] && o1[t]:bv[1] = 0)\\nalways !(o5[t]:bv[1] = i5[t-1*]:bv[1])\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "Updated specification|Assertion|Aborted"
	REQUIRES bv)
# u takes the value one step after it is read: which steps exist for the
# update is not known when the value is read, so the starred read is refused.
add_multiline_repl_test(revision_pointwise-weak_read_in_a_delayed_update
	"weak read before the current step"
	STDIN "run 3 steps G(([t > 0] -> u[t] = i1[t-1]) && ([t = 0] -> u[t] = 0))\\nalways o5[t]:bv[1] = i5[t-1*]:bv[1]\\nF\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "Updated specification|Assertion|Aborted"
	REQUIRES bv)
foreach(_case
	"in_a_disjunction|always (o5[t]:bv[1] = 1 || o5[t-1]:bv[1] = 0)"
	"negated|always (o6[t]:bv[1] = 1 && !(o5[t-1]:bv[1] = 0))"
	"as_a_goal|sometimes (o5[t]:bv[1] = 1 && o5[t-1]:bv[1] = 0)")
	string(FIND "${_case}" "|" _bar)
	string(SUBSTRING "${_case}" 0 ${_bar} _name)
	math(EXPR _bar "${_bar} + 1")
	string(SUBSTRING "${_case}" ${_bar} -1 _update)
	add_multiline_repl_test(revision_pointwise-new_stream_${_name}
		"reads a step that does not exist.*no update was performed.*Execution step: 2"
		STDIN "run 3 steps G(u[t] = i1[t] && o1[t]:bv[1] = 0)\\n${_update}\\nF\\nF\\nq\\nq\\nq\\n"
		FAIL_REGEX "Updated specification|Assertion|Aborted"
		REQUIRES bv)
endforeach()
# What does not depend on the missing step is accepted: at step 1 the
# alternative [t = 0] holds whatever o5[t-1] is, and at step 2 o5[2] = 1 or
# o5[1] = 0. A goal met again and again does not depend on its first step.
add_multiline_repl_test(revision_pointwise-new_stream_beside_a_time_constraint
	"Updated specification.*o6\\[1\\] *:= (\\{ )?1( \\})?\n"
	STDIN "run 3 steps G(u[t] = i1[t] && o1[t]:bv[1] = 0)\\nalways (o6[t]:bv[1] = 1 && ([t = 0] || o5[t]:bv[1] = 1 || o5[t-1]:bv[1] = 0))\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "no update|Error|Assertion|Aborted"
	REQUIRES bv)
add_multiline_repl_test(revision_pointwise-new_stream_under_a_repeated_goal
	"Updated specification.*Execution step: 2"
	STDIN "run 3 steps G(u[t] = i1[t] && o1[t]:bv[1] = 0)\\nalways sometimes (o5[t]:bv[1] = 1 && o5[t-1]:bv[1] = 0)\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "no update|Error|Assertion|Aborted"
	REQUIRES bv)

# A read ahead relates two steps of the update, none before it: o5[t+1] =
# i5[t], written at step 0, leaves o5[1] free, and i5[1] = 1 gives o5[2] = 1.
# With o1[0] = 0 played, o1[t+1] = o1[t] from o1[1] = 1 keeps 1; so does the
# same update as a constant of the running specification.
add_multiline_repl_test(revision_pointwise-read_ahead_of_a_new_stream
	"Updated specification.*o5\\[2\\] *:= (\\{ )?1( \\})?\n"
	STDIN "run 3 steps G(u[t] = i1[t] && o1[t]:bv[1] = 0)\\nalways o5[t+1]:bv[1] = i5[t]:bv[1]\\nF\\n1\\nF\\n0\\nq\\nq\\nq\\n"
	FAIL_REGEX "no update|Error|Assertion|Aborted"
	REQUIRES bv)
add_multiline_repl_test(revision_pointwise-read_ahead_starts_with_the_update
	"o1\\[0\\] *:= (\\{ )?0( \\})?\n.*Updated specification.*o1\\[1\\] *:= (\\{ )?1( \\})?\n.*o1\\[2\\] *:= (\\{ )?1( \\})?\n"
	STDIN "run 3 steps G(u[t] = i1[t]) && (o1[0]:bv[1] = 0)\\nalways (o1[t+1]:bv[1] = o1[t]:bv[1] && o1[0]:bv[1] = 1)\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "no update|Error|Assertion|Aborted"
	REQUIRES bv)
add_multiline_repl_test(revision_pointwise-read_ahead_in_a_constant_starts_with_the_update
	"o1\\[0\\] *:= (\\{ )?0( \\})?\n.*o1\\[1\\] *:= (\\{ )?1( \\})?\n.*o1\\[2\\] *:= (\\{ )?1( \\})?\n"
	STDIN "run 3 steps G(([t = 0] -> u[t] = { always (o1[t+1]:bv[1] = o1[t]:bv[1] && o1[0]:bv[1] = 1) }:tau) && ([t > 0] -> u[t] = 0)) && (o1[0]:bv[1] = 0)\\nq\\nq\\nq\\n"
	FAIL_REGEX "no update|Error|Assertion|Aborted"
	REQUIRES bv)

# The same for an until, a weak until, a release and a past operator that read
# ahead. The run plays o2[0] = 1, the update is written at step 0 and holds from
# step 1, with o2 = 0 at the steps its always statement names: the o2[0] = 1
# before the update ends nothing, so o1[t+1] = 1 is asked from step 1 on, and
# o1[2] and o1[3] are 1 although 0 is preferred.
set(_read_ahead_run "G(u[t] = i1[t]) && (o2[0]:bv[1] = 1)")
foreach(_case
	"until|((o1[t+1]:bv[1] = 1) U (o2[t]:bv[1] = 1)) && (always ([t < 2] -> o2[t]:bv[1] = 0))"
	"weak_until|((o1[t+1]:bv[1] = 1) W (o2[t]:bv[1] = 1)) && (always o2[t]:bv[1] = 0)"
	"release|((o2[t]:bv[1] = 1) R (o1[t+1]:bv[1] = 1)) && (always o2[t]:bv[1] = 0)")
	string(FIND "${_case}" "|" _bar)
	string(SUBSTRING "${_case}" 0 ${_bar} _name)
	math(EXPR _bar "${_bar} + 1")
	string(SUBSTRING "${_case}" ${_bar} -1 _update)
	add_multiline_repl_test(revision_pointwise-read_ahead_${_name}
		"Updated specification.*o1\\[2\\] *:= (\\{ )?1( \\})?\n.*o1\\[3\\] *:= (\\{ )?1( \\})?\n"
		STDIN "run 4 steps ${_read_ahead_run}\\n${_update}\\nF\\nF\\nF\\nq\\nq\\nq\\n"
		ENV "TAU_OUTPUT_PREFER=o1=0"
		FAIL_REGEX "no update|Error|Assertion|Aborted"
		REQUIRES ltlsynt bv)
endforeach()
# No step from 1 on has o2 = 1, so the until has no witness: the update is the
# empty set, u is 0 and nothing is updated.
add_multiline_repl_test(revision_pointwise-read_ahead_until_takes_no_witness_before_the_update
	"no update was performed|the rule was not applied"
	STDIN "run 3 steps ${_read_ahead_run}\\n((o1[t+1]:bv[1] = 1) U (o2[t]:bv[1] = 1)) && (always o2[t]:bv[1] = 0)\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "Updated specification|Assertion|Aborted"
	REQUIRES ltlsynt bv)
# !(T U o2 = 1) is o2 = 0 from step 1 on, and does not ask o2[0] = 0.
add_multiline_repl_test(revision_pointwise-read_ahead_until_refuted
	"Updated specification.*o2\\[1\\] *:= (\\{ )?0( \\})?\n.*o2\\[2\\] *:= (\\{ )?0( \\})?\n"
	STDIN "run 3 steps ${_read_ahead_run}\\n!((o1[t+1]:bv[1] = 1) U (o2[t]:bv[1] = 1)) && (always o1[t]:bv[1] = 1)\\nF\\nF\\nq\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o2=1"
	FAIL_REGEX "no update|Error|Assertion|Aborted"
	REQUIRES ltlsynt bv)
# A since is asked at the first step, 1. With o1 = 0 from there on its witness
# is step 1 itself: o2[2] = 1.
add_multiline_repl_test(revision_pointwise-read_ahead_since
	"Updated specification.*o2\\[2\\] *:= (\\{ )?1( \\})?\n"
	STDIN "run 4 steps ${_read_ahead_run}\\n((o1[t]:bv[1] = 1) S (o2[t+1]:bv[1] = 1)) && (always o1[t]:bv[1] = 0)\\nF\\nF\\nF\\nq\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o2=0"
	FAIL_REGEX "no update|Error|Assertion|Aborted"
	REQUIRES ltlsynt bv)

# Beside a since that reads ahead the other statements of the update hold from
# its first step on.
add_multiline_repl_test(revision_pointwise-read_ahead_since_beside_an_invariant
	"Updated specification.*o1\\[1\\] *:= 0\n.*o1\\[2\\] *:= 0\n.*o1\\[3\\] *:= 0\n"
	STDIN "run 4 steps G(u[t] = i1[t]) && G(o1[t]:bv[1] = 1)\\n(always o1[t]:bv[1] = 0) && ((o2[t+1]:bv[1] = 1) S (o3[t]:bv[1] = 1))\\nF\\nF\\nF\\nq\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o1=1"
	FAIL_REGEX "no update|No solution|Error|Assertion|Aborted"
	REQUIRES ltlsynt bv)

# A read of a missing step under a time constraint does not matter, also when a
# temporal operator stands between the two, as the shift of o6[t+1] writes it.
# Without the constraint the update depends on o5[0], which does not exist.
foreach(_case
	"read_ahead|always ((o5[t]:bv[1] = 1) -> (sometimes o6[t+1]:bv[1] = 1))"
	"guarded|always ([t > 0] -> ((o5[t-1]:bv[1] = 1) -> (sometimes o6[t]:bv[1] = 1)))"
	"guarded_under_until|always ([t < 1] || ((o5[t-1]:bv[1] = 1) U (o6[t]:bv[1] = 1)))")
	string(FIND "${_case}" "|" _bar)
	string(SUBSTRING "${_case}" 0 ${_bar} _name)
	math(EXPR _bar "${_bar} + 1")
	string(SUBSTRING "${_case}" ${_bar} -1 _update)
	add_multiline_repl_test(revision_pointwise-new_stream_beside_a_goal_${_name}
		"Updated specification.*Execution step: 2"
		STDIN "run 3 steps G(u[t] = i1[t] && o1[t]:bv[1] = 0)\\n${_update}\\nF\\nF\\nq\\nq\\nq\\n"
		FAIL_REGEX "no update|Error|Assertion|Aborted"
		REQUIRES ltlsynt bv)
endforeach()
add_multiline_repl_test(revision_pointwise-new_stream_beside_a_goal_unguarded
	"reads a step that does not exist.*no update was performed.*Execution step: 2"
	STDIN "run 3 steps G(u[t] = i1[t] && o1[t]:bv[1] = 0)\\nalways ((o5[t-1]:bv[1] = 1) -> (sometimes o6[t]:bv[1] = 1))\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "Updated specification|Assertion|Aborted"
	REQUIRES ltlsynt bv)

# An update the running specification implies leaves it as it is. Implied
# means: at the steps to come, after the steps the run played, and for a run
# that plays another alternative at each step. The four updates below are each
# implied by the formulas of the specification and not by the run, and were
# dropped over sbf. Over bv[1], whose formulas are compared step by step
# only, they were kept.
foreach(_type sbf "bv[1]")
	string(REGEX REPLACE "[^a-z0-9]" "" _name "${_type}")
	# The part has the alternatives (i2 != 0 && o1 = 1) and (i2 = 0 && o1 = 0)
	# from step 2 on. In each of them alone o1 never changes, so each alone
	# implies the third update, "o1 keeps its value while i2 is on". The run
	# goes from the one to the other: i2 is 0, 1, 1 at the steps 3, 4 and 5.
	#   phi && psi at step 4: o1 = 1 and o1 = o1[3] = 0, none; psi alone: 0.
	#   Step 5 is the same.
	# The rule of o4 keeps i2 read at every step, whatever the updates leave.
	add_multiline_repl_test(revision_pointwise-implied_by_each_alternative_only_${_name}
		"o1\\[3\\] *:= 0\n.*o1\\[4\\] *:= 0\n.*o1\\[5\\] *:= 0\n"
		STDIN "run 6 steps (always u[t] = i1[t]) && (always o4[t]:${_type} = i2[t]:${_type}) && (always ((i2[t]:${_type} = 0 && o1[t]:${_type} = 1) || (i2[t]:${_type} != 0 && o1[t]:${_type} = 0))).\\nalways o1[t]:${_type} = 0.\\n0\\nalways ((i2[t]:${_type} = 0 && o1[t]:${_type} = 0) || (i2[t]:${_type} != 0 && o1[t]:${_type} = 1)).\\n0\\nalways (i2[t]:${_type} = 0 || o1[t]:${_type} = o1[t-1]:${_type}).\\n0\\nF.\\n0\\nF.\\n1\\nF.\\n1\\nq\\nq\\n"
		FAIL_REGEX "o1\\[[345]\\] *:= 1|no update was performed|no solvable alternative|Error|Assertion|Aborted")
	# o1 = 0 holds from step 1 on and implies "o1 was 0 two steps ago" from
	# step 3 on only. At step 2 that was o1[0] = 1, so o2 = 1 is due.
	add_multiline_repl_test(revision_pointwise-implied_but_for_the_steps_before_${_name}
		"o2\\[2\\] *:= 1\n"
		STDIN "run 4 steps (always u[t] = i1[t]) && (always o1[t]:${_type} = 1).\\nalways o1[t]:${_type} = 0.\\nalways (o1[t-2]:${_type} = 0 || o2[t]:${_type} = 1).\\nF.\\nF.\\nq\\nq\\n"
		FAIL_REGEX "o2\\[2\\] *:= 0|no update was performed|no solvable alternative|Error|Assertion|Aborted")
	# The steps 0 and 1 met the goal before it was asked. Asked at step 2, it
	# is due from step 3 on, so the specification has to hold it. When it is met
	# is open: a goal has no last step.
	add_multiline_repl_test(revision_pointwise-goal_met_before_it_is_asked_${_name}
		"Updated specification[^\n]* F [^\n]*\n.*Execution step: 6"
		STDIN "run 7 steps (always u[t] = i1[t]) && (always ([t <= 1] -> o1[t]:${_type} = 1)).\\nF.\\nF.\\nsometimes o1[t]:${_type} = 1.\\nF.\\nF.\\nF.\\nF.\\nq\\nq\\n"
		FAIL_REGEX "no update was performed|no solvable alternative|Error|Assertion|Aborted")
	# The rules ask o1 = 1 from step 2 on, where their lookback ends, and the
	# update from step 1 on. In it t = 0 is step 1, so its rule for o3 starts at
	# step 2 as well.
	add_multiline_repl_test(revision_pointwise-implied_from_the_end_of_its_lookback_${_name}
		"o1\\[1\\] *:= 1\n.*o1\\[2\\] *:= 1\n"
		STDIN "run 4 steps (always u[t] = i1[t]) && (always ([t > 1] -> o1[t]:${_type} = 1 && o3[t]:${_type} = o1[t-2]:${_type})).\\nalways (o1[t]:${_type} = 1 && ([t > 0] -> o3[t]:${_type} = o1[t-2]:${_type})).\\nF.\\nF.\\nF.\\nq\\nq\\n"
		FAIL_REGEX "o1\\[[12]\\] *:= 0|no update was performed|no solvable alternative|Error|Assertion|Aborted")
endforeach()
# Controls: what is implied at every step stays unsaid. Both alternatives of
# the first run above keep "o1 = 1 while i2 is on", and o1 = 1 at every step
# meets the goal o1 = 1 from any step on.
add_multiline_repl_test(revision_pointwise-implied_by_every_step_of_the_alternatives
	"Execution step: 2.*Updated specification[^\n]*o1\\[t\\]:sbf[^\n]*\n.*o1\\[3\\] *:= 1\n"
	STDIN "run 4 steps (always u[t] = i1[t]) && (always o4[t]:sbf = i2[t]:sbf) && (always ((i2[t]:sbf = 0 && o1[t]:sbf = 1) || (i2[t]:sbf != 0 && o1[t]:sbf = 0))).\\nalways o1[t]:sbf = 0.\\n0\\nalways ((i2[t]:sbf = 0 && o1[t]:sbf = 0) || (i2[t]:sbf != 0 && o1[t]:sbf = 1)).\\n0\\nalways (i2[t]:sbf = 0 || o1[t]:sbf = 1).\\n0\\nF.\\n1\\nq\\nq\\n"
	FAIL_REGEX "Updated specification[^\n]*(i2\\[t\\]:sbf = 0 \\|\\| o1\\[t\\]:sbf = 1|o1\\[t\\]:sbf = 1 \\|\\| i2\\[t\\]:sbf = 0)|no update was performed|Error|Assertion|Aborted")
add_multiline_repl_test(revision_pointwise-implied_goal_stays_unsaid
	"Updated specification[^\n]*o1\\[t\\]:sbf = 1\\)\n.*o1\\[2\\] *:= 1\n"
	STDIN "run 3 steps (always u[t] = i1[t]) && (always o1[t]:sbf = 1).\\nF.\\nsometimes o1[t]:sbf = 1.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "Updated specification[^\n]* F |no update was performed|Error|Assertion|Aborted")
# Each update speaks of the step after the next one alone, "o1 keeps its value
# there". That is a new rule: two programs are the same only when they agree after every
# past, and after o1 = 1 this one says 1. It leaves the specification with its step, so
# that does not grow by a rule at each step.
add_multiline_repl_test(revision_pointwise-implied_by_the_steps_after_the_update
	"o1\\[4\\] *:= 0\n"
	STDIN "run 5 steps (always u[t] = i1[t]) && (always o1[t]:sbf = 0).\\nalways ([t = 1] -> o1[t]:sbf = o1[t-1]:sbf).\\nalways ([t = 1] -> o1[t]:sbf = o1[t-1]:sbf).\\nalways ([t = 1] -> o1[t]:sbf = o1[t-1]:sbf).\\nalways ([t = 1] -> o1[t]:sbf = o1[t-1]:sbf).\\nF.\\nq\\nq\\n"
	FAIL_REGEX "Updated specification \\(([3-9][0-9][0-9]|[0-9][0-9][0-9][0-9]+) chars|no update was performed|Error|Assertion|Aborted")
# The third update asks o3 = 1 one step before each step, and with it over all
# endless runs. So the fourth, "o3 = 1 at every step", is implied by the
# formulas, but a run that plays o3 = 0 has no next step and is not endless.
add_multiline_repl_test(revision_pointwise-implied_only_while_the_run_goes_on
	"o3\\[4\\] *:= 1\n.*o3\\[5\\] *:= 1\n.*o3\\[6\\] *:= 1\n.*o3\\[7\\] *:= 1\n"
	STDIN "run 8 steps (always u[t] = i1[t]) && (always o4[t]:sbf = i2[t]:sbf) && (always ((i2[t]:sbf = 0 && o1[t]:sbf = 1) || (i2[t]:sbf != 0 && o1[t]:sbf = 0))).\\nalways o1[t]:sbf = 0.\\n0\\nalways ((i2[t]:sbf = 0 && o1[t]:sbf = 0) || (i2[t]:sbf != 0 && o1[t]:sbf = 1 && o3[t]:sbf = 1)).\\n0\\nalways ([t > 0] -> (o5[t]:sbf = o3[t-1]:sbf && o5[t]:sbf = 1)).\\n1\\nalways o3[t]:sbf = 1.\\n1\\nF.\\n1\\nF.\\n0\\nF.\\n0\\nF.\\n1\\nq\\nq\\n"
	FAIL_REGEX "No solution|o3\\[[4-7]\\] *:= 0|no update was performed|Error|Assertion|Aborted")
# Implied by two rules together, and by no rule alone.
add_multiline_repl_test(revision_pointwise-implied_by_two_rules
	"o1\\[2\\] *:= 0\n"
	STDIN "run 3 steps (always u[t] = i1[t]) && (always ((o1[t]:sbf = 0 || o2[t]:sbf = 0) && (o1[t]:sbf = 0 || o2[t]:sbf = 1))).\\nF.\\nalways (o1[t]:sbf = 0 || o3[t]:sbf = 1).\\nF.\\nq\\nq\\n"
	FAIL_REGEX "Updated specification[^\n]*o3|no update was performed|Error|Assertion|Aborted")

# Whether x[t-k] in an update reads the steps the run played before it
# (interpreter::update_lookback_reads_run), written at step 0 of a run with
# o2 = 1. ON: at step 1 it reads o2[0]. OFF: it reads no step before the
# update, as for a new stream, and only the fixed step o2[-1] does. The two
# readings agree under a time constraint and on a fixed step.
set(_update_lookback_reads_run ON)
if(_update_lookback_reads_run)
	set(_plain "Updated specification.*o1\\[1\\] *:= (\\{ )?1( \\})?\n")
	set(_plain_fail "no update")
	set(_star "Updated specification.*o1\\[1\\] *:= (\\{ )?1( \\})?\n")
	set(_star_fail "o1\\[1\\] *:= (\\{ )?0")
else()
	set(_plain "reads a step that does not exist.*no update was performed")
	set(_plain_fail "Updated specification")
	set(_star "Updated specification.*o1\\[1\\] *:= (\\{ )?0( \\})?\n.*o1\\[2\\] *:= (\\{ )?1( \\})?\n")
	set(_star_fail "o1\\[1\\] *:= (\\{ )?1")
endif()
function(update_lookback_test name update expected fail)
	add_multiline_repl_test(revision_pointwise-update_lookback_${name}
		"${expected}"
		STDIN "run 3 steps G(u[t] = i1[t] && o2[t]:bv[1] = 1)\\n${update}\\nF\\nF\\nq\\nq\\nq\\n"
		ENV "TAU_OUTPUT_PREFER=o1=0"
		FAIL_REGEX "${fail}|Error|Assertion|Aborted"
		REQUIRES bv)
endfunction()
update_lookback_test(plain "always o1[t]:bv[1] = o2[t-1]:bv[1]"
	"${_plain}" "${_plain_fail}")
update_lookback_test(starred "always o1[t]:bv[1] = o2[t-1*]:bv[1]"
	"${_star}" "${_star_fail}")
update_lookback_test(guarded
	"always ([t > 0] -> o1[t]:bv[1] = o2[t-1]:bv[1])"
	"Updated specification.*o1\\[2\\] *:= (\\{ )?1( \\})?\n" "no update")
update_lookback_test(fixed_step "always ([t = 0] -> o1[t]:bv[1] = o2[-1]:bv[1])"
	"Updated specification.*o1\\[1\\] *:= (\\{ )?1( \\})?\n" "no update")

# --- rules that follow one another, and an update about another output ---------
# o2 is what i1 was a step ago; from step 1 on it is i1; at one step it is 1. The rule
# after it is about o5 alone, so o2 is i1 again from the step after the exception on:
# i1 = 1 1 1 1 1 0 1 1 0. With the rules handed to the data game as "one of these for
# ever", the last one won, which asks nothing after the exception, and o2 was 0. o3 has
# i1 asked at every step. A 0 and a 1 of sbf are printed as F and T in a game.
# rules_go_on(<name> <type> <one> <zero> <update> <update> <update> <values of o5>)
function(rules_go_on name type one zero first second third o5)
	set(_inputs "")
	foreach(_line "${first}" "${one}" "${second}" "${one}" "${third}" "${one}"
		F "${one}" F "${one}" F "${zero}" F "${one}" F "${one}" F "${zero}")
		string(APPEND _inputs "${_line}\\n")
	endforeach()
	set(_is_1 "[${one}T]")
	set(_is_0 "[${zero}F]")
	add_multiline_repl_test(revision_pointwise-rules_go_on_${name}
		"o2\\[4\\] := ${_is_1}\n.*o2\\[5\\] := ${_is_0}\n.*o2\\[6\\] := ${_is_1}\n.*o2\\[7\\] := ${_is_1}\n.*o2\\[8\\] := ${_is_0}\n.*${o5}"
		STDIN "run 9 steps G (u[t]:tau = i0[t]:tau) && G ([t > 0] -> o2[t]:${type} = i1[t-1]:${type}) && G (o3[t]:${type} = i1[t]:${type})\\n${_inputs}q\\nq\\n"
		FAIL_REGEX "o2\\[[467]\\] := ${_is_0}|no update was performed|Error|Assertion|Aborted" ${ARGN})
endfunction()
foreach(_type "tau|T|F" "sbf|1|0" "bv[1]|1|0")
	string(REPLACE "|" ";" _parts "${_type}")
	list(GET _parts 0 _ty)
	list(GET _parts 1 _one)
	list(GET _parts 2 _zero)
	string(REGEX REPLACE "[^a-z0-9]" "" _short "${_ty}")
	set(_newer "G (o2[t]:${_ty} = i1[t]:${_ty})")
	set(_once_1 "o2[1]:${_ty} = 1")
	rules_go_on(time_constraint_${_short} "${_ty}" ${_one} ${_zero} "${_newer}" "${_once_1}"
		"G ([t > 0] -> o5[t]:bv[1] = 1)" "o5\\[8\\] := 1" REQUIRES bv)
	rules_go_on(look_back_${_short} "${_ty}" ${_one} ${_zero} "${_newer}" "${_once_1}"
		"G (o5[t]:${_ty} = i1[t-1]:${_ty})" "o5\\[8\\] := [${_one}T]" REQUIRES bv)
	rules_go_on(past_operator_${_short} "${_ty}" ${_one} ${_zero} "${_newer}" "${_once_1}"
		"G ((o5[t]:bv[1] = 1) <-> O (i1[t]:${_ty} = 0))" "o5\\[8\\] := 1" REQUIRES bv ltlsynt)
	rules_go_on(goal_${_short} "${_ty}" ${_one} ${_zero} "${_newer}" "${_once_1}"
		"G F (o5[t]:bv[1] = 1)" "o5\\[8\\] := [01]" REQUIRES bv ltlsynt)
	# the rule of o5 before the two about o2
	rules_go_on(time_constraint_first_${_short} "${_ty}" ${_one} ${_zero}
		"G ([t > 0] -> o5[t]:bv[1] = 1)" "${_newer}" "${_once_1}" "o5\\[8\\] := 1" REQUIRES bv)
endforeach()

# --- an update that names steps ----------------------------------------------
# The running body holds with the update at every step but the one it names,
# where it gives way: written at step 0, o1[0] = 0 is step 1, a time
# constraint counts from there too, and the body holds again after it. A pin
# the input decides takes the body away only where they conflict: i2 is 0 at
# step 1. An update that holds from a step on leaves the body before it.
foreach(_case "fixed_step|o1[0]:bv[1] = 0" "constraint|G ([t = 0] -> o1[t]:bv[1] = 0)")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _update)
	add_multiline_repl_test(revision_pointwise-body_holds_again_after_a_${_name}
		"o1\\[0\\] := 1\n.*o1\\[1\\] := 0\n.*o1\\[2\\] := 1\n.*o1\\[3\\] := 1\n"
		STDIN "run 4 steps G(u[t] = i1[t]) && G(o1[t]:bv[1] = 1)\\n${_update}\\nF\\nF\\nF\\nq\\nq\\n"
		FAIL_REGEX "no update was performed|Error|Assertion|Aborted" REQUIRES bv)
endforeach()
add_multiline_repl_test(revision_pointwise-body_holds_before_the_step_an_update_starts_at
	"o1\\[0\\] := 1\n.*o1\\[1\\] := 1\n.*o1\\[2\\] := 1\n.*o1\\[3\\] := 0\n.*o1\\[4\\] := 0\n"
	STDIN "run 5 steps G(u[t] = i1[t]) && G(o1[t]:bv[1] = 1)\\nG ([t > 1] -> o1[t]:bv[1] = 0)\\nF\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|Error|Assertion|Aborted" REQUIRES bv)
# A body with memory and an update that refutes it at one step: they have no
# common run, and the body holds at every other step. The counter plays 1, 2
# at steps 0, 1, then 3, 0; the update sets step 4 to 3, and the counter goes on
# from there: 0, 1. The body gives way at the step an update holds from as well:
# from step 3 on 0 is out, so the counter goes on from another value. The number
# 1 is written `{ 1 }`, as `1` is the greatest value of bv[2].
set(_counter "G(u[t] = i1[t]) && G([t > 0] -> o1[t]:bv[2] = o1[t-1]:bv[2] + {1}:bv[2]) && o1[0]:bv[2] = {1}:bv[2]")
foreach(_case "fixed_step|o1[2]:bv[2] = {3}:bv[2]" "constraint|G ([t = 2] -> o1[t]:bv[2] = {3}:bv[2])")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _update)
	add_multiline_repl_test(revision_pointwise-body_with_memory_holds_again_after_a_${_name}
		"o1\\[0\\] := \\{ 1 \\}\n.*o1\\[1\\] := 2\n.*o1\\[2\\] := 3\n.*o1\\[3\\] := 0\n.*o1\\[4\\] := 3\n.*o1\\[5\\] := 0\n.*o1\\[6\\] := \\{ 1 \\}\n"
		STDIN "run 7 steps ${_counter}\\nT\\n${_update}\\nT\\nT\\nT\\nT\\nT\\nq\\nq\\n"
		FAIL_REGEX "no update was performed|Error|Assertion|Aborted" REQUIRES bv)
endforeach()
add_multiline_repl_test(revision_pointwise-body_with_memory_beside_an_update_from_a_step_on
	"o1\\[1\\] := 2\n.*o1\\[2\\] := 3\n.*(o1\\[3\\] := 1\n.*o1\\[4\\] := 2\n|o1\\[3\\] := 2\n.*o1\\[4\\] := 3\n|o1\\[3\\] := 3\n.*o1\\[4\\] := [123]\n)"
	STDIN "run 5 steps ${_counter}\\nG ([t > 1] -> o1[t]:bv[2] != 0)\\nT\\nT\\nT\\nT\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|Error|Assertion|Aborted" REQUIRES bv)
# An output that alternates: the update repeats its value at step 3.
add_multiline_repl_test(revision_pointwise-body_that_alternates_beside_a_constraint
	"o1\\[0\\] := 1\n.*o1\\[1\\] := 0\n.*o1\\[2\\] := 1\n.*o1\\[3\\] := 1\n.*o1\\[4\\] := 0\n.*o1\\[5\\] := 1\n"
	STDIN "run 6 steps G(u[t] = i1[t]) && G([t > 0] -> o1[t]:bv[1] != o1[t-1]:bv[1]) && o1[0]:bv[1] = 1\\nT\\nG ([t = 1] -> o1[t]:bv[1] = 1)\\nT\\nT\\nT\\nT\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|Error|Assertion|Aborted" REQUIRES bv)
# A run can keep the body through the named step when it plays for it a step
# ahead: o2 = 1 at step 4 is the value of o1 at step 3.
foreach(_case "fixed_step|o2[2]:bv[2] = {1}:bv[2]" "constraint|G ([t = 2] -> o2[t]:bv[2] = {1}:bv[2])")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _update)
	add_multiline_repl_test(revision_pointwise-body_kept_through_a_${_name}_by_the_step_before
		"o1\\[3\\] := \\{ 1 \\}\n.*o2\\[4\\] := \\{ 1 \\}\n"
		STDIN "run 5 steps G(u[t] = i1[t]) && G([t > 0] -> o2[t]:bv[2] = o1[t-1]:bv[2])\\nT\\n${_update}\\nT\\nT\\nT\\nq\\nq\\n"
		FAIL_REGEX "no update was performed|Error|Assertion|Aborted" REQUIRES bv)
endforeach()
foreach(_case "0|[01]" "1|1")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _i)
	list(GET _case 1 _o3)
	add_multiline_repl_test(revision_pointwise-body_beside_a_fixed_step_the_input_decides_${_i}
		"o1\\[1\\] := ${_i}\n.*o3\\[1\\] := ${_o3}\n.*o1\\[2\\] := 1\n.*o3\\[2\\] := 1\n"
		STDIN "run 3 steps G(u[t] = i1[t]) && G(o1[t]:bv[1] = 1 && o3[t]:bv[1] = o1[t]:bv[1])\\no1[0]:bv[1] = i2[0]:bv[1]\\nF\\n${_i}\\nF\\nq\\nq\\n"
		FAIL_REGEX "no update was performed|Error|Assertion|Aborted" REQUIRES bv)
endforeach()

# An update that looks back leaves every other rule of the run in force from the
# next step on, and every input is read (README, pointwise revision details:
# "each clause of it is asked at every step from s+1 on"). The data game
# decides an update that adds outputs under a time constraint, and it keeps
# all streams for as many steps as the update looks back; where the run had no
# value for one of those steps the revised game started without any, and its
# first steps asked no rule and read no input. o5 = 1 is the rule the update
# does not touch; every step up to the last one asks for i1 and plays o5 = 1.
function(update_looks_back name program steps inputs expected)
	add_multiline_repl_test(revision_pointwise-update_looks_back_${name}
		"${expected}"
		STDIN "run ${steps} steps G(u[t] = i1[t]) && ${program}\\n${inputs}q\\nq\\n"
		FAIL_REGEX "o5\\[[0-9]+\\] := 0|no update was performed|No solution found|UNKNOWN|Error|Assertion|Aborted"
		REQUIRES bv ${ARGN})
endfunction()
set(_rule "G(o5[t]:bv[1] = 1)")
set(_back2 "G([t > 1] -> o4[t]:bv[1] = o4[t-2]:bv[1]')")
set(_back4 "G([t > 3] -> o6[t]:bv[1] = o6[t-4]:bv[1]')")
# Written at step 0 it reads o4[-1] at step 1, a step no statement asks for.
# o4 is free at steps 1 and 2 and the complement of them at 3 and 4.
update_looks_back(past_step_0 "${_rule}" 5 "${_back2}\\nF\\nF\\nF\\nF\\n"
	"i1\\[1\\][^~]*(o4\\[1\\] := 0[^~]*i1\\[2\\][^~]*i1\\[3\\][^~]*o4\\[3\\] := 1|o4\\[1\\] := 1[^~]*i1\\[2\\][^~]*i1\\[3\\][^~]*o4\\[3\\] := 0)[^~]*i1\\[4\\][^~]*o5\\[4\\] := 1")
# Written at step 1 it reads no step before step 0.
update_looks_back(within_the_run "${_rule}" 5 "F\\n${_back2}\\nF\\nF\\nF\\n"
	"i1\\[2\\][^~]*i1\\[3\\][^~]*i1\\[4\\][^~]*o5\\[4\\] := 1")
# An update given while the first one still waits for its steps is heard.
update_looks_back(the_next_update_is_heard "${_rule}" 5
	"${_back2}\\nG(o8[t]:bv[1] = 1)\\nF\\nF\\nF\\n"
	"o8\\[2\\] := 1[^~]*o8\\[3\\] := 1[^~]*o8\\[4\\] := 1")
# A run of the data game from the start.
update_looks_back(beside_a_goal "${_rule} && G F (o7[t]:bv[1] = 1)" 5
	"${_back2}\\nF\\nF\\nF\\nF\\n"
	"i1\\[1\\][^~]*i1\\[2\\][^~]*i1\\[3\\][^~]*i1\\[4\\][^~]*o5\\[4\\] := 1")
# The second update looks back past the first one, to steps the run played.
update_looks_back(past_the_update_before "${_rule}" 9
	"F\\nF\\nF\\nF\\nG([t > 0] -> o8[t]:bv[1] = 1)\\n${_back4}\\nF\\nF\\nF\\n"
	"o8\\[6\\] := 1[^~]*i1\\[7\\][^~]*o8\\[7\\] := 1[^~]*i1\\[8\\][^~]*o8\\[8\\] := 1")
update_looks_back(past_the_update_before_beside_a_goal
	"${_rule} && G F (o7[t]:bv[1] = 1)" 9
	"F\\nF\\nF\\nF\\nG(o8[t]:bv[1] = 1)\\n${_back4}\\nF\\nF\\nF\\n"
	"o8\\[5\\] := 1[^~]*o8\\[6\\] := 1[^~]*i1\\[7\\][^~]*o8\\[7\\] := 1[^~]*i1\\[8\\][^~]*o8\\[8\\] := 1")
# The first update adds o8 at step 1 and the second one, at step 2, looks back two
# steps: o8 has no value at step 0, and nothing reads it there.
update_looks_back(past_the_start_of_a_stream "${_rule}" 5
	"G(o8[t]:bv[1] = 1)\\n${_back2}\\nF\\nF\\nF\\n"
	"o8\\[2\\] := 1[^~]*i1\\[3\\][^~]*o8\\[3\\] := 1[^~]*i1\\[4\\][^~]*o8\\[4\\] := 1")
# Rules of the run that start at different steps: o5 = 1 from step 1 on, o4
# from step 3 on, the update from step 2 on.
add_multiline_repl_test(revision_pointwise-update_beside_rules_that_start_later
	"o5\\[1\\] := 1[^~]*o5\\[2\\] := 1\n.*o6\\[2\\] := 1[^~]*o5\\[3\\] := 1\n.*o6\\[3\\] := 1[^~]*o5\\[4\\] := 1\n.*o6\\[4\\] := 1"
	STDIN "run 5 steps G(u[t] = i1[t]) && G([t > 0] -> o5[t]:bv[1] = 1) && G([t > 2] -> o4[t]:bv[1] = o4[t-3]:bv[1]')\\nG([t > 0] -> o6[t]:bv[1] = 1)\\nF\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "o[56]\\[[234]\\] := 0|no update was performed|Error|Assertion|Aborted"
	REQUIRES bv)
# A rule that reads ahead runs as one that looks back and starts later. An
# update written before that start leaves both the rule and its start as they
# are: o4[t+2] = o4[t]' gives o4[2] and o4[4] from o4[0], and o4[0], o4[1]
# are free.
add_multiline_repl_test(revision_pointwise-update_before_a_read_ahead_starts
	"(o4\\[0\\] := 0[^~]*o4\\[2\\] := 1\n.*o6\\[2\\] := 1[^~]*o4\\[4\\] := 0|o4\\[0\\] := 1[^~]*o4\\[2\\] := 0\n.*o6\\[2\\] := 1[^~]*o4\\[4\\] := 1)"
	STDIN "run 5 steps G(u[t] = i1[t]) && G(o4[t+2]:bv[1] = o4[t]:bv[1]')\\nG([t > 0] -> o6[t]:bv[1] = 1)\\nF\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "o6\\[[234]\\] := 0|no update was performed|Error|Assertion|Aborted"
	REQUIRES bv)
# o4[t+3] = 1 asks o4 = 1 from step 3 on, also after an update at step 1.
add_multiline_repl_test(revision_pointwise-update_before_a_rule_ahead_starts
	"o4\\[3\\] := 1\n.*o6\\[3\\] := 1[^~]*o4\\[4\\] := 1\n.*o6\\[4\\] := 1[^~]*o4\\[5\\] := 1\n.*o6\\[5\\] := 1"
	STDIN "run 6 steps G(u[t] = i1[t]) && G(o4[t+3]:bv[1] = 1)\\nF\\nG([t > 0] -> o6[t]:bv[1] = 1)\\nF\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "o4\\[[345]\\] := 0|o6\\[[345]\\] := 0|no update was performed|Error|Assertion|Aborted"
	REQUIRES bv)

# A rule belongs to the outputs its text names. Two outputs that follow one
# input are two rules, although their normal form can name one output in the
# rule of the other (o1 = o8 && o8 = i2).
function(update_keeps_rule NAME SPEC STEPS INPUTS SHOWN FAILS)
	add_multiline_repl_test(revision_pointwise-update_keeps_rule-${NAME}
		"${SHOWN}"
		STDIN "run ${STEPS} steps ${SPEC}\\n${INPUTS}q\\nq\\n"
		FAIL_REGEX "${FAILS}|no update was performed|Error|Assertion|Aborted"
		REQUIRES bv)
endfunction()
set(_kept "o1\\[2\\] := 0[^~]*o8\\[2\\] := 1[^~]*o1\\[3\\] := 0[^~]*o8\\[3\\] := 1")
set(_lost "o1\\[[01]\\] := 0|o1\\[[23]\\] := 1|o8\\[[0-3]\\] := 0")
set(_zero "F\\n1\\nG (o1[t]:bv[1] = 0)\\n1\\nF\\n1\\nF\\n1\\n")
update_keeps_rule(of_the_same_input
	"G(u[t] = i1[t]) && G(o8[t]:bv[1] = i2[t]:bv[1]) && G(o1[t]:bv[1] = i2[t]:bv[1])"
	4 "${_zero}" "${_kept}" "${_lost}")
update_keeps_rule(of_the_same_input_in_one_statement
	"always (u[t] = i1[t] && o8[t]:bv[1] = i2[t]:bv[1] && o1[t]:bv[1] = i2[t]:bv[1])"
	4 "${_zero}" "${_kept}" "${_lost}")
update_keeps_rule(of_the_same_input_beside_a_goal
	"G(u[t] = i1[t]) && G(o8[t]:bv[1] = i2[t]:bv[1]) && G(o1[t]:bv[1] = i2[t]:bv[1]) && G F (o7[t]:bv[1] = 1)"
	4 "${_zero}" "${_kept}" "${_lost}")
update_keeps_rule(of_the_same_simple_input
	"G(u[t] = i1[t]) && G(o8[t]:sbf = i2[t]:sbf) && G(o1[t]:sbf = i2[t]:sbf)"
	4 "F\\n1\\nG (o1[t]:sbf = 0)\\n1\\nF\\n1\\nF\\n1\\n" "${_kept}" "${_lost}")
# A rule with the input as its condition: the normal form can write
# o8 = i2 && (o8 = 0 || o1 = 1). No atom names both outputs there, a clause does.
update_keeps_rule(of_the_input_of_a_condition
	"G(u[t] = i1[t]) && G(o8[t]:bv[1] = i2[t]:bv[1]) && G(i2[t]:bv[1] != 0 -> o1[t]:bv[1] = 1)"
	4 "${_zero}" "${_kept}" "${_lost}")
update_keeps_rule(of_the_simple_input_of_a_condition
	"G(u[t] = i1[t]) && G(o8[t]:sbf = i2[t]:sbf) && G(i2[t]:sbf != 0 -> o1[t]:sbf = 1)"
	4 "F\\n1\\nG (o1[t]:sbf = 0)\\n1\\nF\\n1\\nF\\n1\\n" "${_kept}" "${_lost}")
update_keeps_rule(of_the_input_of_a_choice_by_cases
	"G(u[t] = i1[t]) && G(o8[t]:bv[1] = i2[t]:bv[1]) && G((i2[t]:bv[1] = 0 && o1[t]:bv[1] = 0) || (i2[t]:bv[1] != 0 && o1[t]:bv[1] = 1))"
	4 "${_zero}" "${_kept}" "${_lost}")
# With the rule of o4 inside the part of o1, no alternative of that part knew
# how the run goes on: it played o3[4] = 0, and step 5 had no solution. The
# last update asks o3 = 1 one step before each step, so from step 3 on.
update_keeps_rule(and_the_run_goes_on
	"G(u[t] = i1[t]) && G(o4[t]:sbf = i2[t]:sbf) && G((i2[t]:sbf = 0 && o1[t]:sbf = 1) || (i2[t]:sbf != 0 && o1[t]:sbf = 0))"
	7 "G (o1[t]:sbf = 0)\\n0\\nG ((i2[t]:sbf = 0 && o1[t]:sbf = 0) || (i2[t]:sbf != 0 && o1[t]:sbf = 1 && o3[t]:sbf = 1))\\n0\\nG ([t > 0] -> (o5[t]:sbf = o3[t-1]:sbf && o5[t]:sbf = 1))\\n1\\nF\\n1\\nF\\n0\\nF\\n0\\nF\\n1\\n"
	"o3\\[3\\] := 1[^~]*o3\\[4\\] := 1[^~]*o3\\[5\\] := 1[^~]*o4\\[6\\] := 1"
	"No solution|o3\\[[3-6]\\] := 0|o5\\[[456]\\] := 0")
# The update has two rules for one input: only that of o1 contradicts the run,
# and the rule that o9 is 1 where o8 is not 0 stays.
update_keeps_rule(beside_two_rules_of_the_same_input
	"G(u[t] = i1[t]) && G(o1[t]:bv[2] = {2}:bv[2]) && G(o8[t]:bv[2] = 0 || o9[t]:bv[2] = {1}:bv[2])"
	4 "F\\nG (o1[t]:bv[2] = i2[t]:bv[2]) && G (o8[t]:bv[2] = i2[t]:bv[2])\\nF\\n1\\nF\\n1\\n"
	"o1\\[2\\] := { 1 }[^~]*o8\\[2\\] := { 1 }[^~]*o9\\[2\\] := { 1 }[^~]*o1\\[3\\] := { 1 }[^~]*o8\\[3\\] := { 1 }[^~]*o9\\[3\\] := { 1 }"
	"o[189]\\[[23]\\] := [023]")
# The same over bv[1], and where the two rules read two inputs.
foreach(_case "one_input:i2[t]" "two_inputs:i3[t]")
	string(REPLACE ":" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _in)
	string(REPLACE "i2[t]" "" _more "${_in}")
	string(REPLACE "i3[t]" "1\\n" _more "${_more}")
	update_keeps_rule(beside_two_rules_of_${_name}_over_one_bit
		"G(u[t] = i1[t]) && G(o1[t]:bv[1] = 0) && G(o8[t]:bv[1] = 0 || o9[t]:bv[1] = 1)"
		4 "F\\nG (o1[t]:bv[1] = i2[t]:bv[1]) && G (o8[t]:bv[1] = ${_in}:bv[1])\\nF\\n1\\n${_more}F\\n1\\n${_more}"
		"o1\\[2\\] := 1[^~]*o8\\[2\\] := 1[^~]*o9\\[2\\] := 1[^~]*o1\\[3\\] := 1[^~]*o8\\[3\\] := 1[^~]*o9\\[3\\] := 1"
		"o[189]\\[[23]\\] := 0")
endforeach()
# Two alternatives, one for i2 = 0 and one for i2 != 0, and an update that asks at step
# t what o3 was at step t-1. Neither of them answers every input with it, so the
# update alone follows them, and each step they play leaves it a solution: o3 stays 1.
add_multiline_repl_test(revision_pointwise-no_alternative_answers_every_input
	"o3\\[3\\] := 1\n.*o3\\[4\\] := 1\n.*o3\\[5\\] := 1\n.*o3\\[6\\] := 1"
	STDIN "run 7 steps (always u[t] = i1[t]) && (always o4[t]:sbf = i2[t]:sbf) && (always ((i2[t]:sbf = 0 && o1[t]:sbf = 1) || (i2[t]:sbf != 0 && o1[t]:sbf = 0)))\\nalways o1[t]:sbf = 0\\n0\\nalways ((i2[t]:sbf = 0 && o1[t]:sbf = 0) || (i2[t]:sbf != 0 && o1[t]:sbf = 1 && o3[t]:sbf = 1))\\n0\\nalways ([t > 0] -> (o5[t]:sbf = o3[t-1]:sbf && o5[t]:sbf = 1))\\n1\\nF\\n1\\nF\\n0\\nF\\n0\\nF\\n1\\nq\\nq\\n"
	FAIL_REGEX "No solution found|Assertion|Aborted|Syntax Error"
	REQUIRES bv)
# A condition on the step before, "after a 1, o1 = i2", beside the rule o1 = i2'. Rule
# and update together ask `o1[t-1] = 0`, which is where the update asks nothing, and
# no reason to answer 0: the rule holds after every 0. By hand, i2 = 1 1 0 0 0 0 0:
# 0 0 1 0 1 0 1. The other way round, "after o1 = 0, o2 = 1" with o1 = 1 asked at the
# steps 0 and 1 and the update o2 = 0: only o1 = 1 at every step meets both at the next.
foreach(_type "bv[1]" "sbf")
	string(REGEX REPLACE "[^a-z0-9]" "" _name "${_type}")
	add_multiline_repl_test(revision_pointwise-condition_on_the_step_before_keeps_the_rule_${_name}
		"o1\\[1\\] := 0\n.*o1\\[2\\] := 1\n.*o1\\[3\\] := 0\n.*o1\\[4\\] := 1\n.*o1\\[5\\] := 0\n.*o1\\[6\\] := 1"
		STDIN "run 7 steps always (u[t] = i1[t] && o1[t]:${_type} = i2[t]:${_type}')\\nF\\n1\\nalways (o1[t-1]:${_type} = 1 -> o1[t]:${_type} = i2[t]:${_type})\\n1\\nF\\n0\\nF\\n0\\nF\\n0\\nF\\n0\\nF\\n0\\nq\\nq\\n"
		FAIL_REGEX "Assertion|Aborted|Syntax Error"
		REQUIRES bv)
	add_multiline_repl_test(revision_pointwise-demand_on_the_step_before_is_met_in_time_${_name}
		"o1\\[2\\] := 1\n.*o1\\[6\\] := 1"
		STDIN "run 7 steps always (u[t] = i1[t] && ([t > 0] -> (o1[t-1]:${_type} = 0 -> o2[t]:${_type} = 1)) && ([t < 2] -> o1[t]:${_type} = 1))\\nF\\nalways o2[t]:${_type} = 0\\nF\\nF\\nF\\nF\\nF\\nq\\nq\\n"
		FAIL_REGEX "o1\\[[0-6]\\] := 0|Assertion|Aborted|Syntax Error"
		REQUIRES bv)
endforeach()
# The rule of o1 holds at every step and that of o2 from step 2 on: the guard
# of the second stands around both, and an update of o2 leaves the first.
update_keeps_rule(under_the_guard_of_a_read_back
	"always (u[t] = i1[t] && o1[t]:bv[1] = 1 && ([t > 1] -> o2[t]:bv[1] = o2[t-2]:bv[1]))"
	5 "F\\nalways o2[t]:bv[1] = 1\\nF\\nF\\nF\\n"
	"i1\\[2\\][^~]*o1\\[2\\] := 1[^~]*o2\\[2\\] := 1[^~]*i1\\[3\\][^~]*o1\\[3\\] := 1[^~]*o2\\[3\\] := 1[^~]*i1\\[4\\][^~]*o1\\[4\\] := 1[^~]*o2\\[4\\] := 1"
	"o1\\[[0-4]\\] := 0|o2\\[[234]\\] := 0")
# The rule of u itself: the run still asks for updates after one that takes
# the place of the counter.
update_keeps_rule(of_the_updates_beside_a_counter
	"always (u[t] = i1[t] && ([t > 0] -> o1[t]:bv[2] = o1[t-1]:bv[2] + {1}:bv[2])) && o1[0]:bv[2] = 0"
	5 "F\\nalways o1[t]:bv[2] = 0\\nF\\nF\\nF\\n"
	"o1\\[1\\] := { 1 }[^~]*i1\\[2\\][^~]*o1\\[2\\] := 0[^~]*i1\\[3\\][^~]*o1\\[3\\] := 0[^~]*i1\\[4\\][^~]*o1\\[4\\] := 0"
	"o1\\[[234]\\] := [{123]")

# --- an update made of several specifications --------------------------------
# `{A} & {B}` is the update `A && B`, and so is what two people say in a block
# with `u[t] = i1[t] & i2[t]`. A starts at the first step of the update, though B
# looks back: it was delayed with B, read o1 at a step before the run had it,
# and the update was refused. The updated specification shows A as written.
set(_meet_a "always o1[t]:bv[2] = {2}:bv[2]")
set(_meet_b "always ([t > 0] -> o3[t]:bv[1] = o3[t-1]:bv[1])")
set(_meet_c "always ([t > 1] -> o4[t]:bv[2] = o1[t-2]:bv[2])")
set(_meet_all "T\\nT\\nT\\nT\\nT\\nT\\nT\\nT\\n")
# update_of_several(<name> <value of u> <inputs> <pass> [<fail>])
function(update_of_several name u inputs pass)
	add_multiline_repl_test(revision_pointwise-update_of_several_${name}
		"${pass}"
		STDIN "run 5 steps G(u[t] = ${u}) && G(o3[t]:bv[1] = 1)\\n${inputs}q\\nq\\nq\\n"
		FAIL_REGEX "Error|w_ps|Assertion|Aborted|${ARGN}" REQUIRES ltlsynt bv)
endfunction()
set(_meet_o1 "Updated specification[^\n]*o1\\[t\\]:bv\\[2\\] = { 2 }:bv\\[2\\][^\n]*\n.*o1\\[1\\] := 2\n.*o1\\[2\\] := 2\n.*o1\\[3\\] := 2\n")
set(_meet_no "no update was performed|Updated specification[^\n]*o1\\[t-1\\]")
update_of_several(literals "i1[t]"
	"{ ${_meet_a} }:tau & { ${_meet_b} }:tau\\nF\\nF\\nF\\nF\\n"
	"${_meet_o1}.*o3\\[4\\] := 1" "${_meet_no}|o3\\[[0-9]\\] := 0")
update_of_several(a_block "i1[t] & i2[t]"
	"${_meet_a}\\n${_meet_b}\\n${_meet_all}"
	"${_meet_o1}.*o3\\[4\\] := 1" "${_meet_no}|o3\\[[0-9]\\] := 0")
# three, one of them a meet itself; o4 is o1 two steps before
update_of_several(three "i1[t] & i2[t]"
	"{ ${_meet_a} }:tau & { ${_meet_c} }:tau\\n${_meet_b}\\n${_meet_all}"
	"${_meet_o1}.*o4\\[3\\] := 2\n.*o4\\[4\\] := 2" "${_meet_no}")
# One says how o3 changes: the rule of o3 gives way at every step.
update_of_several(one_changes_a_rule "i1[t] & i2[t]"
	"always o3[t]:bv[1] = 0\\n${_meet_b}\\n${_meet_all}"
	"o3\\[0\\] := 1\n.*Updated specification.*o3\\[1\\] := 0\n.*o3\\[2\\] := 0\n.*o3\\[3\\] := 0\n"
	"no update was performed")
# Two that contradict each other are no update, and the run goes on.
update_of_several(contradiction "i1[t]"
	"{ ${_meet_a} }:tau & { always ([t > 0] -> o1[t]:bv[2] = 0) }:tau\\nF\\nF\\nF\\nF\\n"
	"o3\\[4\\] := 1" "Updated specification|o1\\[[0-9]\\] :=")

# --- a rule beside one that reads ahead --------------------------------------
# `o7[t+1] = i2[t]` says nothing about o5, so the rule `o5 = i2` stands at every
# step the update leaves open. It was moved one step back with its neighbour, and
# an update found it broken at a step that was played already.
# rule_beside_one_ahead(<name> <type> <rules> <lines> <pass> <fail>)
function(rule_beside_one_ahead name type rules lines pass fail)
	add_multiline_repl_test(revision_pointwise-rule_beside_one_ahead_${name}
		"${pass}"
		STDIN "run 5 steps G (u[t]:tau = i0[t]:tau) && ${rules}\\n${lines}q\\nq\\n"
		FAIL_REGEX "Error|Assertion|Aborted|no update was performed|${fail}"
		REQUIRES ${type})
endfunction()
foreach(_type bv sbf)
	if(_type STREQUAL "bv")
		set(_ty "bv[1]")
	else()
		set(_ty "sbf")
	endif()
	# The update keeps o5 from its second step on; at its first, step 1, the
	# rule gives o5[1] = i2[1] = 1. i2 is 1 1 0 0 0.
	set(_keep "G ([t > 0] -> o5[t]:${_ty} = o5[t-1]:${_ty})")
	set(_kept "${_keep}\\n1\\nF\\n1\\nF\\n0\\nF\\n0\\nF\\n0\\n")
	set(_kept_pass "o5\\[0\\] := 1\n.*o5\\[1\\] := 1\n.*o7\\[1\\] := 1\n.*o5\\[2\\] := 1\n.*o7\\[2\\] := 1\n.*o5\\[3\\] := 1\n.*o7\\[3\\] := 0\n.*o5\\[4\\] := 1\n.*o7\\[4\\] := 0\n")
	rule_beside_one_ahead(update_that_keeps_${_type} ${_type}
		"G (o5[t]:${_ty} = i2[t]:${_ty}) && G (o7[t+1]:${_ty} = i2[t]:${_ty})"
		"${_kept}" "${_kept_pass}" "o5\\[[0-4]\\] := 0")
	rule_beside_one_ahead(in_one_statement_${_type} ${_type}
		"G (o5[t]:${_ty} = i2[t]:${_ty} && o7[t+1]:${_ty} = i2[t]:${_ty})"
		"${_kept}" "${_kept_pass}" "o5\\[[0-4]\\] := 0")
	# The update speaks of its first step only: o5 is i1, which is 1, there and
	# at every other step.
	rule_beside_one_ahead(update_of_one_step_${_type} ${_type}
		"G (o5[t]:${_ty} = i1[t]:${_ty}) && G (o1[t+1]:${_ty} = i2[t]:${_ty})"
		"o5[0]:${_ty} = 1\\n1\\n0\\nF\\n1\\n0\\nF\\n1\\n0\\nF\\n1\\n0\\nF\\n1\\n0\\n"
		"o5\\[0\\] := 1\n.*o5\\[1\\] := 1\n.*o5\\[2\\] := 1\n.*o5\\[3\\] := 1\n.*o5\\[4\\] := 1\n"
		"o5\\[[0-4]\\] := 0")
	# The two rules come in an update themselves, in force from step 1; the
	# second update, in force from step 2, says nothing about o5 there, and
	# i2 is 1 1 0 0 from step 1 on.
	rule_beside_one_ahead(in_an_update_${_type} ${_type}
		"G (o3[t]:${_ty} = 0)"
		"G (o5[t]:${_ty} = i2[t]:${_ty}) && G (o7[t+1]:${_ty} = i2[t]:${_ty})\\n${_keep}\\n1\\nF\\n1\\nF\\n0\\nF\\n0\\n"
		"o5\\[1\\] := 1\n.*o5\\[2\\] := 1\n.*o7\\[2\\] := 1\n.*o5\\[3\\] := 1\n.*o7\\[3\\] := 1\n.*o5\\[4\\] := 1\n.*o7\\[4\\] := 0\n"
		"o5\\[[1-4]\\] := 0")
endforeach()
# A read two steps ahead: o7 is i2 two steps before, and free at steps 0 and 1.
rule_beside_one_ahead(two_steps bv
	"G (o5[t]:bv[1] = i2[t]:bv[1]) && G (o7[t+2]:bv[1] = i2[t]:bv[1])"
	"G ([t > 0] -> o5[t]:bv[1] = o5[t-1]:bv[1])\\n1\\nF\\n1\\nF\\n0\\nF\\n0\\nF\\n0\\n"
	"o5\\[1\\] := 1\n.*o5\\[2\\] := 1\n.*o7\\[2\\] := 1\n.*o5\\[3\\] := 1\n.*o7\\[3\\] := 1\n.*o5\\[4\\] := 1\n.*o7\\[4\\] := 0\n"
	"o5\\[[0-4]\\] := 0")

# --- a complement beside a rule over a dense order ---------------------------
# A complement adds a stream that predicts i5, of the type of i5. It has no value
# before the update; the game was given the typed 0 there, which is no point of
# the order, could not place it, and the run ended after step 0.
foreach(_case "always|G (o5[t]:bv[1] = 1)" "one_step|o5[0]:bv[1] = 1"
	"over_the_order|G (o5[t]:qlt = {1}:qlt)")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _update)
	add_multiline_repl_test(revision_pointwise-complement_beside_an_order_${_name}
		"o1\\[0\\] := 5\n.*o1\\[1\\] := 7\n.*o1\\[2\\] := 3\n"
		STDIN "run 3 steps G (([t = 0] -> u[t] = { ${_update} }:tau') && ([t > 0] -> u[t] = 0)) && G (o1[t]:qlt = i5[t]:qlt)\\n{5}\\n{7}\\n{3}\\nq\\nq\\n"
		FAIL_REGEX "Error|cannot decide|no update was performed|Assertion|Aborted"
		REQUIRES qlt)
endforeach()

# --- a rule beside a statement about fixed steps -----------------------------
# `o8[3] = 0`, kept from the first update, is a matter of step 3 only. A run that
# broke it was let off the rule `o8 = i5` at the steps before as well: o8[2] was 0.
# At step 3 the first side of the union asks x and the second 0.
add_multiline_repl_test(revision_pointwise-fixed_step_of_a_union_beside_a_rule
	"o8\\[1\\] := x\n.*o8\\[2\\] := x\n.*o8\\[3\\] := (x|0)\n.*o8\\[4\\] := 0\n"
	STDIN "run 5 steps G (([t = 0] -> u[t] = ({ G (o8[t]:sbf = {x}:sbf) }:tau | { o8[2]:sbf = 0 }:tau)) && ([t = 1] -> u[t] = { G ([t >= 2] -> o8[t]:sbf = 0) }:tau) && ([t > 1] -> u[t] = 0)) && G (o8[t]:sbf = i5[t]:sbf) && G (o9[t]:sbf = i5[t]:sbf)\\nx\\nx\\nx\\nx\\nx\\nq\\nq\\n"
	FAIL_REGEX "o8\\[2\\] := 0|Error|no update was performed|Assertion|Aborted"
	REQUIRES sbf)
# The same with updates that are typed. The run asks the kept statement up to its
# step only, `o8[3] = 0 || [t > 3]`, and that was taken for a statement about every
# step.
foreach(_case "sbf|{x}:sbf|x|x" "bv[1]|1|1|1")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _type)
	list(GET _case 1 _one)
	list(GET _case 2 _in)
	list(GET _case 3 _out)
	string(REGEX REPLACE "\\[.*" "" _ba "${_type}")
	foreach(_order first second)
		set(_union "{ G (o8[t]:${_type} = ${_one}) }:tau | { o8[2]:${_type} = 0 }:tau")
		if(_order STREQUAL "second")
			set(_union "{ o8[2]:${_type} = 0 }:tau | { G (o8[t]:${_type} = ${_one}) }:tau")
		endif()
		add_multiline_repl_test(revision_pointwise-fixed_step_of_a_typed_union_${_order}_${_ba}
			"o8\\[1\\] := ${_out}\n.*o8\\[2\\] := ${_out}\n.*o8\\[4\\] := 0\n"
			STDIN "run 5 steps G (u[t]:tau = i0[t]:tau) && G (o8[t]:${_type} = i5[t]:${_type})\\n${_union}\\n${_in}\\nG ([t >= 2] -> o8[t]:${_type} = 0)\\n${_in}\\nF\\n${_in}\\nF\\n${_in}\\nF\\n${_in}\\nq\\nq\\n"
			FAIL_REGEX "o8\\[2\\] := 0|Error|no update was performed|Assertion|Aborted"
			REQUIRES ${_ba})
	endforeach()
endforeach()
# A rule that gave way at one step stays when an update of another output is planned
# by the game. The rule has two alternatives then, with the step and without the
# rule, and the second is met once the step is played: o7 is 0 at steps 0 and 1 and
# i2 a step later from there on, i2 = 1 1 0 1 1.
set(_rule "G ([t > 0] -> o7[t]:bv[1] = i2[t-1]:bv[1])")
set(_other_time "G ([t > 0] -> o8[t]:bv[1] = 1)")
set(_other_back "G (o8[t]:bv[1] = i2[t-1]:bv[1])")
set(_other_union "{ G (o8[t]:bv[1] = 1) }:tau | { G (o8[t]:bv[1] = 0) }:tau")
set(_other_complement "{ G (o8[t]:bv[1] = 1) }:tau'")
foreach(_other time back union complement)
	add_multiline_repl_test(revision_pointwise-rule_beside_alternatives_${_other}
		"o7\\[1\\] := 0\n.*o7\\[2\\] := 1\n.*o7\\[3\\] := 0\n.*o7\\[4\\] := 1\n"
		STDIN "run 5 steps G (u[t]:tau = i0[t]:tau) && ${_rule}\\no7[0]:bv[1] = 0\\n1\\n${_other_${_other}}\\n1\\nF\\n0\\nF\\n1\\nF\\n1\\nq\\nq\\n"
		FAIL_REGEX "o7\\[2\\] := 0|Error|no update was performed|Assertion|Aborted"
		REQUIRES bv)
endforeach()
# two such rules
add_multiline_repl_test(revision_pointwise-rule_beside_alternatives_two
	"o6\\[2\\] := 1\no7\\[2\\] := 1\n.*o6\\[3\\] := 0\no7\\[3\\] := 0\n.*o6\\[4\\] := 1\no7\\[4\\] := 1\n"
	STDIN "run 5 steps G (u[t]:tau = i0[t]:tau) && ${_rule} && G ([t > 0] -> o6[t]:bv[1] = i2[t-1]:bv[1])\\no7[0]:bv[1] = 0 && o6[0]:bv[1] = 0\\n1\\n${_other_time}\\n1\\nF\\n0\\nF\\n1\\nF\\n1\\nq\\nq\\n"
	FAIL_REGEX "o[67]\\[2\\] := 0|Error|no update was performed|Assertion|Aborted"
	REQUIRES bv)
# a rule that names a step still to come: o7[4] = i2[3] says what the rule says
add_multiline_repl_test(revision_pointwise-rule_beside_alternatives_step_to_come
	"o7\\[1\\] := 0\n.*o7\\[2\\] := 1\n.*o7\\[3\\] := 0\n.*o7\\[4\\] := 1\n"
	STDIN "run 5 steps G (u[t]:tau = i0[t]:tau) && ${_rule} && o7[4]:bv[1] = i2[3]:bv[1]\\no7[0]:bv[1] = 0\\n1\\n${_other_time}\\n1\\nF\\n0\\nF\\n1\\nF\\n1\\nq\\nq\\n"
	FAIL_REGEX "o7\\[2\\] := 0|Error|no update was performed|Assertion|Aborted"
	REQUIRES bv)
# a rule with a constant the run chooses, which has to be 1
add_multiline_repl_test(revision_pointwise-rule_beside_alternatives_constant
	"o7\\[1\\] := 0\n.*o7\\[2\\] := 1\n.*o7\\[3\\] := 0\n.*o7\\[4\\] := 1\n"
	STDIN "run 5 steps G (u[t]:tau = i0[t]:tau) && G ([t > 0] -> o7[t]:bv[1] = i2[t-1]:bv[1] && <:c>:bv[1] = 1)\\no7[0]:bv[1] = 0\\n1\\n${_other_time}\\n1\\nF\\n0\\nF\\n1\\nF\\n1\\nq\\nq\\n"
	FAIL_REGEX "o7\\[2\\] := 0|Error|no update was performed|Assertion|Aborted"
	REQUIRES bv)
add_multiline_repl_test(revision_pointwise-rule_beside_alternatives_sbf
	"o7\\[1\\] := 0\n.*o7\\[2\\] := x\n.*o7\\[3\\] := 0\n.*o7\\[4\\] := y\n"
	STDIN "run 5 steps G (u[t]:tau = i0[t]:tau) && G ([t > 0] -> o7[t]:sbf = i2[t-1]:sbf)\\no7[0]:sbf = 0\\nx\\nG ([t > 0] -> o8[t]:sbf = 1)\\nx\\nF\\n0\\nF\\ny\\nF\\ny\\nq\\nq\\n"
	FAIL_REGEX "o7\\[2\\] := 0|Error|no update was performed|Assertion|Aborted"
	REQUIRES sbf)

# A revision that reads an input no step read. After the union takes the side that
# reads ahead, o1[3] = 1 is asked and i2[2] matters to nothing, so the run does not
# read it; the last update asks for o1 = 1 from step 3 on, whatever i2[2] was. All
# inputs are 1.
foreach(_type "bv[1]" sbf)
	string(REGEX REPLACE "\\[.*" "" _ba "${_type}")
	set(_first "{ G (o1[t]:${_type} = i2[t]:${_type}') }:tau | { G (o1[t+1]:${_type} = i2[t]:${_type}) }:tau")
	add_multiline_repl_test(revision_pointwise-input_no_step_read_${_ba}
		"o1\\[3\\] := 1\n.*o1\\[4\\] := 1\n.*o1\\[5\\] := 1\n"
		STDIN "run 6 steps G (([t = 0] -> u[t]:tau = (${_first})) && ([t = 1] -> u[t]:tau = {o1[1]:${_type} = 1}:tau) && ([t = 2] -> u[t]:tau = {G (o1[t]:${_type} = 1)}:tau) && ([t > 2] -> u[t]:tau = 0)) && G (i9[t]:${_type} != 1 -> o1[t]:${_type} = i2[t]:${_type})\\n1\\n1\\n1\\n1\\n1\\n1\\n1\\n1\\n1\\n1\\n1\\n1\\nq\\nq\\n"
		FAIL_REGEX "could not be decided|Error|no update was performed|Assertion|Aborted"
		REQUIRES ${_ba})
endforeach()

# An update of two outputs that conflicts with the rule of one leaves the rule of
# the other, whether the run is played by the game or not. The first update makes
# it one that is; i1 is 1 1 1 2 1 and o2 follows it from step 2 on, o7 stays 3.
foreach(_first "F" "G ([t > 0] -> o5[t]:bv[2] = 0)")
	set(_road game)
	if(_first STREQUAL "F")
		set(_road no_game)
	endif()
	foreach(_order o8_first o2_first)
		set(_two "G (o8[t]:bv[2] = {2}:bv[2]) && G (o2[t]:bv[2] = i1[t]:bv[2])")
		if(_order STREQUAL "o2_first")
			set(_two "G (o2[t]:bv[2] = i1[t]:bv[2] && o8[t]:bv[2] = {2}:bv[2])")
		endif()
		add_multiline_repl_test(revision_pointwise-rule_beside_another_that_conflicts_${_road}_${_order}
			"o2\\[2\\] := { 1 }\n(o5[^\n]*\n)?o7\\[2\\] := 3\n.*o2\\[3\\] := 2\n(o5[^\n]*\n)?o7\\[3\\] := 3\n.*o2\\[4\\] := { 1 }\n(o5[^\n]*\n)?o7\\[4\\] := 3\n"
			STDIN "run 5 steps G (u[t]:tau = i0[t]:tau) && G (o9[t]:bv[2] = i1[t]:bv[2]) && G ([t > 0] -> o7[t]:bv[2] = o7[t-1]:bv[2]) && o7[0]:bv[2] = {3}:bv[2] && G (o8[t]:bv[2] = 0 -> o7[t]:bv[2] = {3}:bv[2]) && G ([t > 0] -> o2[t]:bv[2] = o2[t-1]:bv[2]) && o2[0]:bv[2] = 0\\n${_first}\\n{1}\\n${_two}\\n{1}\\nF\\n{1}\\nF\\n{2}\\nF\\n{1}\\nq\\nq\\n"
			FAIL_REGEX "o7\\[[2-4]\\] := 0|Error|no update was performed|Assertion|Aborted"
			REQUIRES bv)
	endforeach()
endforeach()

# Two updates that ask 0 and 1 of the same later step, over a rule that reads an
# input the run did not read, as nothing depended on it: the later one is played,
# and the run still reads the update of that step. o2 is i9 of the step before but
# 1 at step 3 and 2 at step 4; i9 is 1 1 1 3 2 3.
foreach(_first "G ([t = 1] -> o2[t]:bv[2] = 0)" "F")
	set(_case later_update_of_one_step)
	if(_first STREQUAL "F")
		set(_case update_of_one_step)
	endif()
	add_raw_repl_test(revision_pointwise-${_case}_beside_an_unread_input
		"printf 'G ([t > 0] -> o1[t]:bv[1] = 0)\\n${_first}\\n(G ([t > 0] -> o2[t]:bv[2] = i9[t-1]:bv[2])) && (o2[0]:bv[2] = {1}:bv[2])\\no2[0]:bv[2] = {2}:bv[2]\\nF\\nF\\nF\\nF\\n' > ${_case}_i0.txt; printf '1\\n1\\n1\\n3\\n2\\n3\\n1\\n2\\n' > ${_case}_i9.txt; printf 'i0 : tau := in file(\"${_case}_i0.txt\").\\ni9 : bv[2] := in file(\"${_case}_i9.txt\").\\nrun 7 steps G (u[t]:tau = i0[t]:tau) && G ([t > 0] -> o2[t]:bv[2] = i9[t-1]:bv[2])\\nq\\n' | ${TAU_RUN}; rm -f ${_case}_i0.txt ${_case}_i9.txt"
		"o2\\[3\\] := { 1 }\n.*u\\[3\\] *:= [^\n]*o2\\[0\\].*o2\\[4\\] := 2\n.*o2\\[5\\] := 2\n.*o2\\[6\\] := 3\n"
		FAIL_REGEX "Error|no update was performed|Assertion|Aborted"
		REQUIRES bv hostfs)
endforeach()

# An update that asks something of its first steps only, and looks back, reads the
# steps of the run: o1 is o2 of the step before at the step it takes effect at, 0,
# and 1 at the others. As a specification from step 0 it would ask nothing.
foreach(_type "bv[1]" "sbf")
	string(REGEX REPLACE "[^a-z]" "" _name "${_type}")
	add_multiline_repl_test(revision_pointwise-update_of_its_first_step_that_looks_back_${_name}
		"o1\\[1\\] := 1\n.*Updated specification.*o1\\[2\\] := 0\n.*o1\\[3\\] := 1\n.*o1\\[4\\] := 1\n"
		STDIN "run 5 steps G (u[t]:tau = i0[t]:tau) && G (o2[t]:${_type} = 0) && G (o1[t]:${_type} = 1)\\nF\\nG ([t = 0] -> o1[t]:${_type} = o2[t-1]:${_type})\\nF\\nF\\nF\\nq\\nq\\n"
		FAIL_REGEX "Error|no update was performed|Assertion|Aborted"
		REQUIRES bv)
	add_multiline_repl_test(revision_pointwise-update_of_its_first_two_steps_that_looks_back_${_name}
		"o1\\[1\\] := 1\n.*Updated specification.*o1\\[2\\] := 0\n.*o1\\[3\\] := 0\n.*o1\\[4\\] := 1\n"
		STDIN "run 5 steps G (u[t]:tau = i0[t]:tau) && G (o2[t]:${_type} = 0) && G (o1[t]:${_type} = 1)\\nF\\nG ([t < 2] -> o1[t]:${_type} = o2[t-1]:${_type})\\nF\\nF\\nF\\nq\\nq\\n"
		FAIL_REGEX "Error|no update was performed|Assertion|Aborted"
		REQUIRES bv)
endforeach()
# The same behind a name: a definition of the session, and one of the update itself.
set(_short_body "G ([t = 0] -> o1[t]:bv[1] = o2[t-1]:bv[1])")
set(_short_run "run 5 steps G (u[t]:tau = i0[t]:tau) && G (o2[t]:bv[1] = 0) && G (o1[t]:bv[1] = 1)")
set(_short_values "o1\\[1\\] := 1\n.*Updated specification.*o1\\[2\\] := 0\n.*o1\\[3\\] := 1\n.*o1\\[4\\] := 1\n")
add_multiline_repl_test(revision_pointwise-update_of_its_first_step_that_looks_back_called
	"${_short_values}"
	STDIN "p() := ${_short_body}.\\n${_short_run}\\nF\\np()\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "Error|no update was performed|Assertion|Aborted" REQUIRES bv)
add_multiline_repl_test(revision_pointwise-update_of_its_first_step_that_looks_back_defined_in_it
	"${_short_values}"
	STDIN "${_short_run}\\nF\\np() := ${_short_body}. p()\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "Error|no update was performed|Assertion|Aborted" REQUIRES bv)
# in both operands of a union
add_multiline_repl_test(revision_pointwise-update_of_its_first_step_that_looks_back_in_a_union
	"${_short_values}"
	STDIN "${_short_run}\\nF\\n{ ${_short_body} }:tau | { ${_short_body} && G (o7[t]:bv[1] = 1) }:tau\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "Error|no update was performed|Assertion|Aborted" REQUIRES bv)
# `once` in the body of a definition that an operand of a union calls: i2 was 1 at
# step 0 only, which the update, from step 1 on, reads in the run.
add_multiline_repl_test(revision_pointwise-update_whose_operand_calls_once
	"Updated specification.*o5\\[1\\] := 1\n.*o5\\[2\\] := 1\n.*o5\\[3\\] := 1\n"
	STDIN "p() := G (once (i2[t]:bv[1] = 1) && o5[t]:bv[1] = 1).\\nrun 4 steps G (u[t]:tau = i0[t]:tau) && G (o5[t]:bv[1] = i2[t]:bv[1])\\n{ p() }:tau | { p() && G (o7[t]:bv[1] = 1) }:tau\\n1\\nF\\n0\\nF\\n0\\nF\\n0\\nq\\nq\\n"
	FAIL_REGEX "Error|solved to 0|no update was performed|Assertion|Aborted" REQUIRES bv)
# Two complements in one update: o1 is 1 for ever for some inputs, and 0 for ever for
# others, which o1 = i2 does. No one trace is both, so "both at once" says nothing about
# the update being empty: o7, which asks that, is 0. Read with the run, for a `once` or
# for an ask of its first step only, it was taken for empty.
foreach(_beside
	"once|G (o3[t]:bv[1] = 1 || once (i2[t]:bv[1] = 1))"
	"its_first_step|G ([t = 0] -> o3[t]:bv[1] = o6[t-1]:bv[1])")
	string(FIND "${_beside}" "|" _at)
	string(SUBSTRING "${_beside}" 0 ${_at} _name)
	math(EXPR _at "${_at} + 1")
	string(SUBSTRING "${_beside}" ${_at} -1 _literal)
	add_multiline_repl_test(revision_pointwise-update_with_two_complements_beside_${_name}
		"o7\\[0\\] := 0\n.*o7\\[1\\] := 1\n"
		STDIN "run 2 steps G (u[t]:tau = i0[t]:tau) && G (o7[t]:bv[1] = 1 <-> i0[t]:tau = 0) && G (o6[t]:bv[1] = i2[t]:bv[1])\\n{ F (o1[t]:bv[1] = 0) }:tau' & { F (o1[t]:bv[1] = 1) }:tau' & { ${_literal} }:tau\\n1\\nF\\n0\\nq\\nq\\n"
		FAIL_REGEX "Error|Assertion|Aborted" REQUIRES bv)
endforeach()
# Complements where one of them alone, or none, leaves no program: o7 asks whether an
# update is the same as one written in another way, or is nothing at all, and is 1.
set(_once "once (i2[t]:bv[1] = 1)")
foreach(_none
	"written_in_two_ways|i3[t]:tau|{ G (o1[t]:bv[1] = 1 && ${_once}) }:tau & { G (o3[t]:bv[1] = 0) }:tau'|{ G (o1[t]:bv[1] = 1) && G (${_once}) }:tau & { G (o3[t]:bv[1] != 1) }:tau'"
	"one_alone|0|{ G (o1[t]:bv[1] = 1 && ${_once}) }:tau & { G (o1[t]:bv[1] = 1) && G (${_once}) }:tau'|"
	"within_a_complement|0|{ G (o1[t]:bv[1] = 1 && ${_once}) }:tau & { G (o1[t]:bv[1] = 1) && G (${_once}) }:tau' & { F (o3[t]:bv[1] = 0) }:tau'|"
	"rules_that_exclude|0|{ G (o1[t]:bv[1] = 0) }:tau & { G (o1[t]:bv[1] = 1) }:tau & { F (o3[t]:bv[1] = 0) }:tau' & { F (o3[t]:bv[1] = 1) }:tau' & { G (o3[t]:bv[1] = 1 || ${_once}) }:tau|"
	"in_every_part|0|{ G (o1[t]:bv[1] = 1 && ${_once}) }:tau & ({ G (o1[t]:bv[1] = 1) && G (${_once}) }:tau' | { G (o1[t]:bv[1] = 0) }:tau) & { F (o3[t]:bv[1] = 0) }:tau' & { F (o3[t]:bv[1] = 1) }:tau'|")
	string(REGEX REPLACE "^([^|]*)\\|.*" "\\1" _name "${_none}")
	string(REGEX REPLACE "^[^|]*\\|([^|]*)\\|.*" "\\1" _with "${_none}")
	string(REGEX REPLACE "^[^|]*\\|[^|]*\\|(.*)\\|([^|]*)$" "\\1" _x "${_none}")
	string(REGEX REPLACE "^.*\\|([^|]*)$" "\\1" _y "${_none}")
	set(_second "")
	if (_y)
		set(_second "${_y}\\n")
	endif()
	add_multiline_repl_test(revision_pointwise-two_complements_${_name}
		"o7\\[0\\] := 1\n"
		STDIN "run 1 steps G (u[t]:tau = i0[t]:tau) && G (o7[t]:bv[1] = 1 <-> i0[t]:tau = ${_with}) && G (o6[t]:bv[1] = i2[t]:bv[1])\\n${_x}\\n1\\n${_second}q\\nq\\n"
		FAIL_REGEX "Error|Assertion|Aborted" REQUIRES bv)
endforeach()

# Two updates that name the same later step: the later one is played there, and the
# rule is back at the step after it. o2 is 3, but 1 at the named step, where the first
# update asked 0.
set(_other "G ([t > 0] -> o5[t]:bv[2] = 0)")
foreach(_first "by_position@o2[2]:bv[2] = {0}:bv[2]"
	"by_constraint@G ([t = 2] -> o2[t]:bv[2] = {0}:bv[2])")
	string(REGEX REPLACE "@.*" "" _name "${_first}")
	string(REGEX REPLACE "^[^@]*@" "" _first "${_first}")
	add_multiline_repl_test(revision_pointwise-a_later_step_named_twice_${_name}
		"o2\\[1\\] := 3\n.*o2\\[2\\] := 3\n.*o2\\[3\\] := { 1 }\n.*o2\\[4\\] := 3\n.*o2\\[5\\] := 3\n"
		STDIN "run 6 steps G (u[t]:tau = i0[t]:tau) && G (o2[t]:bv[2] = {3}:bv[2])\\n${_first}\\nF\\no2[0]:bv[2] = {1}:bv[2]\\nF\\nF\\nF\\nq\\nq\\n"
		FAIL_REGEX "Error|no update was performed|Assertion|Aborted"
		REQUIRES bv)
	add_multiline_repl_test(revision_pointwise-a_later_step_named_twice_${_name}_game
		"o2\\[2\\] := 3\n.*o2\\[3\\] := 3\n.*o2\\[4\\] := { 1 }\n.*o2\\[5\\] := 3\n.*o2\\[6\\] := 3\n"
		STDIN "run 7 steps G (u[t]:tau = i0[t]:tau) && G (o2[t]:bv[2] = {3}:bv[2])\\n${_other}\\n${_first}\\nF\\no2[0]:bv[2] = {1}:bv[2]\\nF\\nF\\nF\\nq\\nq\\n"
		FAIL_REGEX "Error|no update was performed|Assertion|Aborted"
		REQUIRES bv)
endforeach()
# The second update agrees with the rule, which is then kept at every step. The rule
# copies an input, all 1.
add_multiline_repl_test(revision_pointwise-a_later_step_given_back_to_the_rule
	"o2\\[1\\] := 1\n.*o2\\[2\\] := 1\n.*o2\\[3\\] := 1\n.*o2\\[4\\] := 1\n.*o2\\[5\\] := 1\n"
	STDIN "run 6 steps G (u[t]:tau = i0[t]:tau) && G (o2[t]:bv[1] = 1)\\no2[2]:bv[1] = 0\\nF\\no2[0]:bv[1] = 1\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "Error|no update was performed|Assertion|Aborted"
	REQUIRES bv)
# The update holds for two steps, and the rule after them.
add_multiline_repl_test(revision_pointwise-a_later_step_named_inside_two_steps
	"o2\\[3\\] := { 1 }\n.*o2\\[4\\] := { 1 }\n.*o2\\[5\\] := 3\n"
	STDIN "run 6 steps G (u[t]:tau = i0[t]:tau) && G (o2[t]:bv[2] = {3}:bv[2])\\no2[2]:bv[2] = {0}:bv[2]\\nF\\nG ([t < 2] -> o2[t]:bv[2] = {1}:bv[2])\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "Error|no update was performed|Assertion|Aborted"
	REQUIRES bv)

# A later step an earlier update asked for is kept where it holds with the next
# update, though the rules beside it hold with that update at no other step: o8
# copies i5 and o5 is its complement, but 1 at step 2, where i5 is 1.
foreach(_first "by_position@o5[1]:bv[2] = {1}:bv[2]"
	"by_constraint@G ([t = 1] -> o5[t]:bv[2] = {1}:bv[2])")
	string(REGEX REPLACE "@.*" "" _name "${_first}")
	string(REGEX REPLACE "^[^@]*@" "" _first "${_first}")
	add_raw_repl_test(revision_pointwise-a_step_of_the_run_holds_with_the_update_${_name}
		"printf '${_first}\\nG (o5[t]:bv[2] = o8[t]:bv[2])\\nF\\n' > a_step_${_name}_i0.txt; printf '0\\n0\\n{1}\\n' > a_step_${_name}_i5.txt; printf 'i0 : tau := in file(\"a_step_${_name}_i0.txt\")\\ni5 : bv[2] := in file(\"a_step_${_name}_i5.txt\")\\nrun 3 steps G (u[t]:tau = i0[t]:tau) && G (o8[t]:bv[2] = i5[t]:bv[2]) && G (o5[t]:bv[2] = i5[t]:bv[2]'\\'')\\nq\\n' | ${TAU_RUN}; r=$?; rm -f a_step_${_name}_i0.txt a_step_${_name}_i5.txt; exit $r"
		"o5\\[2\\] := { 1 }\n.*o8\\[2\\] := { 1 }\n"
		FAIL_REGEX "Error|no update was performed|Assertion|Aborted"
		REQUIRES bv hostfs)
endforeach()
# The same in a run the game plays: o7 keeps its value, 0, but is 1 at step 3 and
# from then on. The last update asks nothing while i9 is 0.
foreach(_first "by_position@o7[1]:bv[1] = 1"
	"by_constraint@G ([t = 1] -> o7[t]:bv[1] = 1)")
	string(REGEX REPLACE "@.*" "" _name "${_first}")
	string(REGEX REPLACE "^[^@]*@" "" _first "${_first}")
	add_raw_repl_test(revision_pointwise-a_step_of_the_run_holds_with_the_update_${_name}_game
		"printf 'G ([t > 0] -> o7[t]:bv[1] = o7[t-1]:bv[1])\\n${_first}\\nG (i9[t]:bv[1] != 0 -> o7[t]:bv[1] = 0)\\nF\\nF\\n' > a_step_${_name}_game_i0.txt; printf '0\\n0\\n0\\n0\\n0\\n' > a_step_${_name}_game_i9.txt; printf 'i0 : tau := in file(\"a_step_${_name}_game_i0.txt\")\\ni9 : bv[1] := in file(\"a_step_${_name}_game_i9.txt\")\\nrun 5 steps G (u[t]:tau = i0[t]:tau) && G (o6[t]:bv[1] = i9[t]:bv[1])\\nq\\n' | ${TAU_RUN}; r=$?; rm -f a_step_${_name}_game_i0.txt a_step_${_name}_game_i9.txt; exit $r"
		"o7\\[2\\] := 0\n.*o7\\[3\\] := 1\n.*o7\\[4\\] := 1\n"
		FAIL_REGEX "Error|no update was performed|Assertion|Aborted"
		REQUIRES bv hostfs)
endforeach()

# An update of its first step wins there over a rule that looks back, also when the
# rule could be kept for other values: whether it can is decided by an input played
# before the update. o2 is i2 of the step before, which is 1 2 1 2 1, but 3 at the
# step the last update takes effect at; where i2 was 3 before it, nothing changes.
foreach(_case "first@{1} 2 {1} 2 {1}@o2\\[1\\] *:= { 1 }\n.*o2\\[2\\] *:= 3\n.*o2\\[3\\] *:= { 1 }\n.*o2\\[4\\] *:= 2\n"
	"kept@{1} 3 {1} 2 {1}@o2\\[1\\] *:= { 1 }\n.*o2\\[2\\] *:= 3\n.*o2\\[3\\] *:= { 1 }\n.*o2\\[4\\] *:= 2\n")
	string(REPLACE "@" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _inputs)
	list(GET _case 2 _expected)
	string(REPLACE " " "\\n" _inputs "${_inputs}")
	string(REPLACE "{\\n" "{ " _inputs "${_inputs}")
	add_raw_repl_test(revision_pointwise-update_of_its_first_step_over_a_rule_that_looks_back_${_name}
		"printf 'G (o2[t]:bv[2] = i2[t-1]:bv[2])\\nG ([t = 0] -> o2[t]:bv[2] = {3}:bv[2])\\nF\\nF\\nF\\n' > over_a_rule_${_name}_i0.txt; printf '${_inputs}\\n' > over_a_rule_${_name}_i2.txt; printf 'i0 : tau := in file(\"over_a_rule_${_name}_i0.txt\")\\ni2 : bv[2] := in file(\"over_a_rule_${_name}_i2.txt\")\\nrun 5 steps G (u[t]:tau = i0[t]:tau) && G (o4[t]:bv[2] = i2[t]:bv[2]) && G ([t > 0] -> o2[t]:bv[2] = i2[t-1]:bv[2])\\nq\\n' | ${TAU_RUN}; r=$?; rm -f over_a_rule_${_name}_i0.txt over_a_rule_${_name}_i2.txt; exit $r"
		"${_expected}"
		FAIL_REGEX "Error|no update was performed|Assertion|Aborted"
		REQUIRES bv hostfs)
endforeach()

# The rule, the first update and the second one fit together only at single steps, as
# the rule with the first asks i1 = 1 at the step before and the second i1 = 0 now. At
# such a step the first update still holds: i1 is 0 0 1 0 1 0, and o7 is 0 only where
# i1 is 1, at step 4.
foreach(_first "waits@G ([t > 0] -> o7[t]:bv[1] = 1)" "at_once@G (o7[t]:bv[1] = 1)")
	string(REGEX REPLACE "@.*" "" _name "${_first}")
	string(REGEX REPLACE "^[^@]*@" "" _first "${_first}")
	add_raw_repl_test(revision_pointwise-two_updates_and_a_rule_fit_at_single_steps_${_name}
		"printf '${_first}\\nF\\nG (i1[t]:bv[1] != 0 -> o7[t]:bv[1] = 0)\\nF\\nF\\nF\\n' > single_steps_${_name}_i0.txt; printf '0\\n0\\n1\\n0\\n1\\n0\\n' > single_steps_${_name}_i1.txt; printf 'i0 : tau := in file(\"single_steps_${_name}_i0.txt\")\\ni1 : bv[1] := in file(\"single_steps_${_name}_i1.txt\")\\nrun 6 steps G (u[t]:tau = i0[t]:tau) && G ([t > 0] -> o7[t]:bv[1] = i1[t-1]:bv[1])\\nq\\n' | ${TAU_RUN}; r=$?; rm -f single_steps_${_name}_i0.txt single_steps_${_name}_i1.txt; exit $r"
		"o7\\[2\\] := 1\n.*o7\\[3\\] := 1\n.*o7\\[4\\] := 0\n.*o7\\[5\\] := 1\n"
		FAIL_REGEX "Error|no update was performed|Assertion|Aborted"
		REQUIRES bv hostfs)
endforeach()

# An update that joins two parts: o8 = o5 beside "o8 turns over at each step" fits the
# rules o5 = 1 and o7[t] = o5[t-1] and the update o7 = 1 at step 2 and not at step 3. At
# step 2 all of them hold: o5, o7 and o8 are 1.
add_raw_repl_test(revision_pointwise-two_parts_joined_by_an_update_fit_at_one_step
	"printf 'run 3 steps G (u[t]:tau = i0[t]:tau) && G (o5[t]:bv[1] = 1) && G ([t > 0] -> o7[t]:bv[1] = o5[t-1]:bv[1]) && G ([t > 0] -> o8[t]:bv[1] = o8[t-1]:bv[1]\\047) && o8[0]:bv[1] = 1\\nG (o7[t]:bv[1] = 1)\\nG (o8[t]:bv[1] = o5[t]:bv[1])\\nF\\nq\\nq\\n' | ${TAU_RUN}"
	"o7\\[1\\] := 1\n.*o5\\[2\\] := 1\n.*o7\\[2\\] := 1\n.*o8\\[2\\] := 1\n"
	FAIL_REGEX "Error|no update was performed|Assertion|Aborted"
	REQUIRES bv)

# An update of o7 that only reads o5: from step 5 on o7 = 1 takes the place of the rule
# o7 = 0, and "o5 stays as it was" is no part of that. The game plays this run, which
# revises all rules at once.
add_raw_repl_test(revision_pointwise-update_that_reads_an_output_leaves_its_rule
	"printf 'run 7 steps G (u[t]:tau = i0[t]:tau) && G ([t > 0] -> o7[t]:bv[1] = 1)\\nG (o7[t]:bv[1] = 0)\\nG ([t > 0] -> o5[t]:bv[1] = o5[t-1]:bv[1]) && o5[0]:bv[1] = 1\\nF\\nG ([t > 0] -> o7[t]:bv[1] = 1) && G ([t > 0] -> o8[t]:bv[1] = o5[t-1]:bv[1])\\nF\\nF\\nF\\nq\\nq\\n' | ${TAU_RUN}"
	"o7\\[4\\] := 0\n.*o5\\[5\\] := 1\n.*o7\\[5\\] := 1\n.*o8\\[5\\] := 1\n.*o5\\[6\\] := 1\n.*o7\\[6\\] := 1\n.*o8\\[6\\] := 1\n"
	FAIL_REGEX "Error|no update was performed|Assertion|Aborted"
	REQUIRES bv)

# An update that says what the rules already do is an update all the same: o5 = 0 with
# "o5 stays as it was", then "o5 stays as it was" again. A later update sets o5 to 1 for
# one step. The rules then fit no more, the last update does, and o5 stays 1.
add_raw_repl_test(revision_pointwise-implied_update_outlasts_the_rules
	"printf 'run 6 steps G (u[t]:tau = i0[t]:tau) && G (o5[t]:bv[1] = 0)\\nG (o5[t]:bv[1] = o5[t-1]:bv[1]) && G (o5[t]:bv[1] = 0)\\nG (o5[t]:bv[1] = o5[t-1]:bv[1])\\no5[0]:bv[1] = 1\\nF\\nF\\nF\\nq\\nq\\n' | ${TAU_RUN}"
	"o5\\[2\\] := 0\n.*o5\\[3\\] := 1\n.*o5\\[4\\] := 1\n.*o5\\[5\\] := 1\n"
	FAIL_REGEX "Error|no update was performed|Assertion|Aborted"
	REQUIRES bv)
# The same without the repetition, the later update naming its step by the clock: where
# the rule o5 = 0 fits, o5 was 0 a step before, and that is no demand on o5 now.
add_raw_repl_test(revision_pointwise-update_outlasts_the_rule_after_one_step
	"printf 'run 6 steps G (u[t]:tau = i0[t]:tau) && G (o5[t]:bv[1] = 0)\\nG (o5[t]:bv[1] = o5[t-1]:bv[1])\\nF\\nG ([t = 0] -> o5[t]:bv[1] = 1)\\nF\\nF\\nF\\nq\\nq\\n' | ${TAU_RUN}"
	"o5\\[2\\] := 0\n.*o5\\[3\\] := 1\n.*o5\\[4\\] := 1\n.*o5\\[5\\] := 1\n"
	FAIL_REGEX "Error|no update was performed|Assertion|Aborted"
	REQUIRES bv)

# o1 and o8 share a rule, o8 follows an input from step 3 on, and "o1 stays as it was"
# comes last but for the update that sets o1 to 1 at step 5. The condition of the first
# rules, that o1 was the input a step before, is no demand on o1 at step 6: o1 stays 1.
add_raw_repl_test(revision_pointwise-an_output_stays_where_the_rule_that_ties_it_ends
	"printf '0\\n3\\n1\\n0\\n3\\n2\\n0\\n' > tied_output_i5.txt; printf 'G (o8[t]:bv[2] = o1[t]:bv[2])\\nF\\nG (o8[t]:bv[2] = i5[t-1]:bv[2])\\nG (o1[t]:bv[2] = o1[t-1]:bv[2])\\no1[0]:bv[2] = {1}:bv[2]\\nF\\nF\\n' > tied_output_i0.txt; printf 'i0 : tau := in file(\"tied_output_i0.txt\")\\ni5 : bv[2] := in file(\"tied_output_i5.txt\")\\nrun 7 steps G (u[t]:tau = i0[t]:tau) && G (o9[t]:bv[2] = i5[t]:bv[2]) && G (o1[t]:bv[2] = {3}:bv[2]) && G (o8[t]:bv[2] = {1}:bv[2])\\nq\\n' | ${TAU_RUN}; r=$?; rm -f tied_output_i0.txt tied_output_i5.txt; exit $r"
	"o1\\[4\\] := [{] 1 [}]\n.*o1\\[5\\] := [{] 1 [}]\n.*o1\\[6\\] := [{] 1 [}]\n"
	FAIL_REGEX "Error|no update was performed|Assertion|Aborted"
	REQUIRES bv hostfs)

# The rule o1 = 1 cannot hold at every step beside "never 1 twice in a row". It comes
# back at every step where it can: 0 after a 1, and 1 after a 0.
add_raw_repl_test(revision_pointwise-rule_comes_back_beside_never_twice_in_a_row
	"printf 'run 7 steps G (u[t]:tau = i0[t]:tau) && G (o1[t]:bv[1] = 1)\\nF\\nG (o1[t-1]:bv[1] = 1 -> o1[t]:bv[1] = 0)\\nF\\nF\\nF\\nF\\nF\\nq\\nq\\n' | ${TAU_RUN}"
	"o1\\[1\\] := 1\n.*o1\\[2\\] := 0\n.*o1\\[3\\] := 1\n.*o1\\[4\\] := 0\n.*o1\\[5\\] := 1\n.*o1\\[6\\] := 0\n"
	FAIL_REGEX "Error|no update was performed|Assertion|Aborted"
	REQUIRES bv)

# Rules that name many steps, as the updates before leave them, and an update that
# names none: where the form cut at those steps cannot be decided, the update is
# performed without the cuts. It holds from step 4 on, o8 stays 0, and i2 is 0 at
# step 3.
add_raw_repl_test(revision_pointwise-a_step_of_the_run_that_is_not_decided_is_not_cut
	"printf 'F\\n(G ([t > 0] -> o8[t]:bv[2] = i2[t]:bv[2])) && (G (i5[t]:sbf = 0 -> o5[t]:bv[2] = {2}:bv[2]))\\n(G (o5[t]:bv[2] = i2[t-1]:bv[2])) && (G ([t = 2] -> o8[t]:bv[2] = {2}:bv[2]))\\nG (o8[t]:bv[2] = o8[t-1]:bv[2])\\nF\\nF\\n' > a_step_undecided_i0.txt; printf '{2}\\n{2}\\n{1}\\n0\\n{1}\\n{3}\\n' > a_step_undecided_i2.txt; printf 'x\\nx\\nx\\nx\\n0\\n0\\n' > a_step_undecided_i5.txt; printf 'i0 : tau := in file(\"a_step_undecided_i0.txt\")\\ni2 : bv[2] := in file(\"a_step_undecided_i2.txt\")\\ni5 : sbf := in file(\"a_step_undecided_i5.txt\")\\nrun 6 steps G (u[t]:tau = i0[t]:tau) && G ([t > 0] -> o5[t]:bv[2] = (o5[t-1]:bv[2] + {1}:bv[2])) && G (o8[t]:bv[2] = o5[t]:bv[2]) && G (o92[t]:bv[2] = i2[t]:bv[2])\\nq\\n' | ${TAU_RUN}; r=$?; rm -f a_step_undecided_i0.txt a_step_undecided_i2.txt a_step_undecided_i5.txt; exit $r"
	"o8\\[3\\] +:= 0\n.*o5\\[4\\] +:= 0\n.*o8\\[4\\] +:= 0\n.*o8\\[5\\] +:= 0\n"
	FAIL_REGEX "Error|no update was performed|could not be decided \\(|Assertion|Aborted"
	REQUIRES bv hostfs)

# An update that relates two fixed steps asks nothing at the first of them: the
# later output is still to be chosen. Where the rule `o5 = i9` agrees with it, the
# rule is kept at every step; elsewhere it gives way at the later step only.
# The update is part of the specification and o9 repeats i9, so that i9 is the one
# input and is asked for at every step, also where the rule gives way.
# steps_related(<name> <type> <update> <i9> <o5>), values of steps 0 to 4
function(steps_related name type update i9 o5)
	set(_ba ${type})
	if(type STREQUAL "bv[1]")
		set(_ba bv)
	endif()
	string(REPLACE "@" ":${type}" update "${update}")
	set(_in "")
	set(_out "")
	foreach(_k RANGE 4)
		list(GET i9 ${_k} _i)
		list(GET o5 ${_k} _o)
		string(APPEND _in "${_i}\\n")
		string(APPEND _out "o5\\[${_k}\\] := ${_o}\n.*")
	endforeach()
	add_multiline_repl_test(revision_pointwise-steps_related_${name}_${_ba}
		"${_out}"
		STDIN "run 5 steps G (([t = 0] -> u[t] = { ${update} }:tau) && ([t > 0] -> u[t] = 0)) && G (o5[t]:${type} = i9[t]:${type}) && G (o9[t]:${type} = i9[t]:${type})\\n${_in}q\\nq\\n"
		FAIL_REGEX "Error|no update was performed|Assertion|Aborted"
		REQUIRES ${_ba})
endfunction()
foreach(_type "bv[1]" sbf)
	steps_related(next_agrees "${_type}" "o5[1]@ = o5[0]@" "1;1;1;1;0" "1;1;1;1;0")
	steps_related(next_differs "${_type}" "o5[1]@ = o5[0]@" "0;1;0;1;0" "0;1;1;1;0")
	steps_related(two_apart_agrees "${_type}" "o5[2]@ = o5[0]@" "1;1;1;1;0" "1;1;1;1;0")
	steps_related(two_apart_differs "${_type}" "o5[2]@ = o5[0]@" "0;1;0;0;1" "0;1;0;1;1")
	steps_related(chain_agrees "${_type}" "o5[1]@ = o5[0]@ && o5[2]@ = o5[1]@"
		"1;1;1;1;0" "1;1;1;1;0")
	steps_related(chain_differs "${_type}" "o5[1]@ = o5[0]@ && o5[2]@ = o5[1]@"
		"0;1;0;0;1" "0;1;1;1;1")
endforeach()

# --- a program that writes itself back -------------------------------------------
# Each step sends the running specification as the update. It is written with the start of
# the update, `[t <= 2] || ...`, and says nothing new: the text stays as long as it is.
add_multiline_repl_test(revision_pointwise-the_specification_sent_to_itself
	"o1\\[11\\] := 1\n"
	STDIN "run 12 steps (always ([t > 0] -> u[t] = this[t])) && (always ([t > 0] -> o1[t]:bv[1] = o1[t-1]:bv[1])) && (always o1[t]:bv[1] = 1)\\nq\\nq\\n"
	FAIL_REGEX "\\|\\| always|o1\\[[0-9]+\\] := 0|no update was performed|Error|Assertion|Aborted"
	REQUIRES bv)

# --- a fixed step beside a goal ------------------------------------------------
# `o2[0] = 1 && F (o2[t] = 0)` asks for o2 = 1 at the step the update takes effect at, step 3.
# The goal is met anyway. The fixed step was lost beside it without a word, and so was one
# still to come of the running specification, o2[5] = 1, with the next update of o2.
# fixed_step_beside_a_goal(<name> <specification> <update of step 2> <the values of o2>)
function(fixed_step_beside_a_goal NAME RULES UPDATE)
	set(_expect "")
	set(_step 0)
	foreach(_value ${ARGN})
		string(APPEND _expect "o2\\[${_step}\\] := ${_value}\n.*")
		math(EXPR _step "${_step} + 1")
	endforeach()
	add_multiline_repl_test(revision_pointwise-fixed_step_beside_a_goal_${NAME} "${_expect}"
		STDIN "run 7 steps G (u[t]:tau = i1[t]:tau) && ${RULES} && G (o3[t]:bv[1] = i3[t]:bv[1])\\nF\\n1\\nF\\n1\\n${UPDATE}\\n1\\nF\\n1\\nF\\n1\\nF\\n1\\nF\\n1\\nq\\nq\\n"
		FAIL_REGEX "no update was performed|it replaces the specification|Error|Assertion|Aborted"
		REQUIRES bv)
endfunction()
set(_o2_is_0 "G (o2[t]:bv[1] = 0)")
set(_o2_is_1_at_5 "G ([t != 5] -> o2[t]:bv[1] = 0) && o2[5]:bv[1] = 1")
set(_a_game "((o6[t]:bv[1] = 0) U (o6[t]:bv[1] = 1))")
fixed_step_beside_a_goal(first_step "${_o2_is_0}"
	"o2[0]:bv[1] = 1 && F (o2[t]:bv[1] = 0)" 0 0 0 1 0 0 0)
fixed_step_beside_a_goal(second_step "${_o2_is_0}"
	"o2[1]:bv[1] = 1 && F (o2[t]:bv[1] = 0)" 0 0 0 0 1 0 0)
fixed_step_beside_a_goal(that_it_meets "${_o2_is_0}"
	"o2[1]:bv[1] = 1 && F (o2[t]:bv[1] = 1)" 0 0 0 0 1 0 0)
fixed_step_beside_a_goal(as_an_input_has_it "${_o2_is_0}"
	"o2[0]:bv[1] = i3[0]:bv[1] && F (o2[t]:bv[1] = 0)" 0 0 0 1 0 0 0)
fixed_step_beside_a_goal(by_a_constant "${_o2_is_0}"
	"<:c>:bv[1] = 1 && o2[0]:bv[1] = <:c>:bv[1] && F (o2[t]:bv[1] = 0)" 0 0 0 1 0 0 0)
fixed_step_beside_a_goal(in_the_program "o2[5]:bv[1] = 1 && F (o2[t]:bv[1] = 0)"
	"F (o2[t]:bv[1] = 0)" 0 0 0 0 0 1 0)
fixed_step_beside_a_goal(in_the_program_and_another "o2[5]:bv[1] = 1 && F (o2[t]:bv[1] = 0)"
	"o2[1]:bv[1] = 1" 0 0 0 0 1 1 0)
fixed_step_beside_a_goal(in_a_game "${_o2_is_0} && ${_a_game}"
	"o2[0]:bv[1] = 1 && F (o2[t]:bv[1] = 0)" 0 0 0 1 0 0 0)
fixed_step_beside_a_goal(in_the_program_of_a_game "${_o2_is_1_at_5} && ${_a_game}"
	"F (o2[t]:bv[1] = 0)" 0 0 0 0 0 1 0)
fixed_step_beside_a_goal(in_the_program_of_a_game_and_another "${_o2_is_1_at_5} && ${_a_game}"
	"o2[0]:bv[1] = 1" 0 0 0 1 0 1 0)
# With a rule that is not what a free output plays: it holds again after the step
set(_o2_is_1 "G (o2[t]:bv[1] = 1)")
fixed_step_beside_a_goal(and_the_rule_after_it "${_o2_is_1}"
	"o2[0]:bv[1] = 0 && F (o2[t]:bv[1] = 1)" 1 1 1 0 1 1 1)
fixed_step_beside_a_goal(and_the_rule_around_it "${_o2_is_1}"
	"o2[1]:bv[1] = 0 && F (o2[t]:bv[1] = 1)" 1 1 1 1 0 1 1)
fixed_step_beside_a_goal(and_the_rule_and_a_step_to_come
	"G ([t != 5] -> o2[t]:bv[1] = 1) && o2[5]:bv[1] = 0 && F (o2[t]:bv[1] = 1)"
	"o2[0]:bv[1] = 0 && F (o2[t]:bv[1] = 1)" 1 1 1 0 1 0 1)
# A condition stays whole: the rule gives way where i3 = 1 asks for it, and for one with two
# sides the same.
fixed_step_beside_a_goal(on_a_condition "${_o2_is_1}"
	"(i3[1]:bv[1] = 1 -> o2[1]:bv[1] = 0) && F (o2[t]:bv[1] = 1)" 1 1 1 1 0 1 1)
fixed_step_beside_a_goal(on_a_condition_that_is_not_met "${_o2_is_1}"
	"(i3[1]:bv[1] = 0 -> o2[1]:bv[1] = 0) && F (o2[t]:bv[1] = 1)" 1 1 1 1 1 1 1)
fixed_step_beside_a_goal(on_a_condition_and_a_rule "${_o2_is_1} && G (o4[t]:bv[1] = 0)"
	"(i3[1]:bv[1] = 0 -> o2[1]:bv[1] = 0) && G (o2[t]:bv[1] = 1 || o4[t]:bv[1] = 1)"
	1 1 1 1 1 1 1)
fixed_step_beside_a_goal(on_a_condition_that_is_met_and_a_rule "${_o2_is_1} && G (o4[t]:bv[1] = 0)"
	"(i3[1]:bv[1] = 1 -> o2[1]:bv[1] = 0) && G (o2[t]:bv[1] = 1 || o4[t]:bv[1] = 1)"
	1 1 1 1 "0\n.*o4\\[4\\] := 1" 1 1)
fixed_step_beside_a_goal(on_two_conditions "${_o2_is_1}"
	"(i3[1]:bv[1] = 1 -> o2[1]:bv[1] = 0) && (i3[1]:bv[1] = 0 -> o2[1]:bv[1] = 1) && F (o2[t]:bv[1] = 1)"
	1 1 1 1 0 1 1)
# An update that leaves o2 open at a step, whatever it is written as, takes no rule there
fixed_step_beside_a_goal(on_either_value "${_o2_is_1}"
	"(o2[1]:bv[1] = 0 && F (o2[t]:bv[1] = 1)) || (o2[1]:bv[1] = 1 && F (o2[t]:bv[1] = 1))"
	1 1 1 1 1 1 1)
# o4 can do what is asked, and then no rule gives way
fixed_step_beside_a_goal(of_a_choice "${_o2_is_0} && G (o4[t]:bv[1] = o2[t]:bv[1] || o4[t]:bv[1] = i3[t]:bv[1])"
	"(o2[1]:bv[1] = 1 || o4[1]:bv[1] = 1) && F (o2[t]:bv[1] = 0)" 0 0 0 0 "0\n.*o4\\[4\\] := 1" 0 0)
# The rule cannot stay beside this goal, and the run says so
add_multiline_repl_test(revision_pointwise-fixed_step_beside_a_goal_that_ends_the_rule
	"single steps and goals only: it replaces the specification"
	STDIN "run 5 steps G (u[t]:tau = i1[t]:tau) && ${_o2_is_1}\\nF\\no2[0]:bv[1] = 1 && F (o2[t]:bv[1] = 0)\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "Error|Assertion|Aborted" REQUIRES bv)
# CONTROLS: with an `always` around it, and with no goal, it was kept
fixed_step_beside_a_goal(always_written "${_o2_is_0}"
	"G (o2[0]:bv[1] = 1) && F (o2[t]:bv[1] = 0)" 0 0 0 1 0 0 0)
fixed_step_beside_a_goal(always_written_in_the_program_of_a_game
	"G ([t != 5] -> o2[t]:bv[1] = 0) && G (o2[5]:bv[1] = 1) && ${_a_game}"
	"G (o2[0]:bv[1] = 1)" 0 0 0 1 0 1 0)
fixed_step_beside_a_goal(without_a_goal "${_o2_is_1_at_5}" "o2[0]:bv[1] = 1" 0 0 0 1 0 1 0)

# --- a union whose operands read back differently ----------------------------
# No program keeps the operand that reads back, so the other one is played from
# the first step of the update. It asks nothing of the step before, where o1 has
# no value ("the update reads a step that does not exist") or was 0 by the rule
# ("the updated specification is unsat").
# reads_back_differently(<name> <rule about o1> <update>)
set(_never "G (o3[t]:bv[1] = i1[t-1]:bv[1] && o3[t]:bv[1] = i1[t]:bv[1])")
function(reads_back_differently name rule update)
	add_multiline_repl_test(revision_pointwise-reads_back_differently_${name}
		"o1\\[1\\] := 1\n.*o1\\[2\\] := 1\n.*o1\\[3\\] := 1\n"
		STDIN "run 4 steps G (([t = 0] -> u[t] = (${update})) && ([t > 0] -> u[t] = 0)) && G (o3[t]:bv[1] = i1[t]:bv[1])${rule}\\n1\\n1\\n0\\n1\\nq\\nq\\n"
		FAIL_REGEX "Error|no update was performed|Assertion|Aborted"
		REQUIRES bv)
endfunction()
foreach(_o1 new played)
	set(_rule "")
	if(_o1 STREQUAL "played")
		set(_rule " && G (o1[t]:bv[1] = 0)")
	endif()
	reads_back_differently(${_o1} "${_rule}"
		"{ G (o1[t]:bv[1] = 1) }:tau | { ${_never} }:tau")
	reads_back_differently(${_o1}_turned "${_rule}"
		"{ ${_never} }:tau | { G (o1[t]:bv[1] = 1) }:tau")
	reads_back_differently(${_o1}_xor "${_rule}"
		"{ G (o1[t]:bv[1] = 1) }:tau ^ { ${_never} }:tau")
endforeach()

# --- a rule beside one that reads ahead, and a third clause ------------------
# The update asks o1 = 0 from its second step on, so o1 is 1 1 0 0. While a third
# clause made all rules move by the step o2 reads ahead, the rule of o1 was lost at
# step 1. The clause itself keeps its start: o4 is asked from step 0.
# beside_a_clause(<name> <clause> <what the clause forbids> [<rule that reads ahead>])
function(beside_a_clause name clause o4)
	set(_ahead "G (o2[t+1]:bv[2] = {2}:bv[2])")
	if(ARGC GREATER 3)
		set(_ahead "${ARGV3}")
	endif()
	set(_out "o1\\[0\\] := 1\n")
	set(_o1 "1;1;0;0")
	foreach(_k RANGE 1 3)
		list(GET _o1 ${_k} _v)
		string(APPEND _out ".*o1\\[${_k}\\] := ${_v}\n")
	endforeach()
	set(_wrong "o1\\[1\\] := 0")
	if(NOT o4 STREQUAL "")
		set(_wrong "${_wrong}|${o4}")
	endif()
	add_multiline_repl_test(revision_pointwise-beside_a_clause_${name} "${_out}"
		STDIN "run 4 steps G (([t = 0] -> u[t] = { G ([t > 0] -> o1[t]:bv[1] = 0) }:tau) && ([t > 0] -> u[t] = 0)) && G (o1[t]:bv[1] = 1) && ${_ahead} && ${clause}\\nq\\nq\\n"
		FAIL_REGEX "Error|no update was performed|Assertion|Aborted|${_wrong}"
		REQUIRES bv)
endfunction()
beside_a_clause(fixed_step "o4[0]:bv[1] = 1" "o4\\[0\\] := 0")
beside_a_clause(fixed_steps_either "(o4[0]:bv[1] = 1 || o4[0]:bv[1] = 1 && o4[1]:bv[1] = 1)" "o4\\[0\\] := 0")
beside_a_clause(constant "<:c>:bv[1] = 1" "")
beside_a_clause(alternatives "(G (o4[t]:bv[1] = 1) || G (o4[t]:bv[1] = 1 && o5[t]:bv[1] = 1))" "o4\\[[0-3]\\] := 0")
beside_a_clause(rule_that_starts "(o4[0]:bv[1] = 1 -> G (o4[t]:bv[1] = 1)) && o4[0]:bv[1] = 1" "o4\\[[0-3]\\] := 0")
beside_a_clause(response "G (o1[t]:bv[1] = 1 -> F o4[t]:bv[1] = 1)" "")
beside_a_clause(goal_ahead "F (o4[t+1]:bv[1] = 1)" "")
beside_a_clause(recurring_ahead "G F (o4[t+1]:bv[1] = 1)" "")
beside_a_clause(recurring_ahead_alone "G (o4[t]:bv[1] = 1)" "o4\\[[0-3]\\] := 0" "G F (o2[t+1]:bv[2] = {2}:bv[2])")
# the clause nests operators or stands under a connective, and reads ahead itself:
# each of these but the first keeps o4 at 1 from step 1 on
set(_o4_after_0 "o4\\[[1-3]\\] := 0")
beside_a_clause(response_ahead "G (o1[t]:bv[1] = 1 -> F o4[t+1]:bv[1] = 1)" "")
beside_a_clause(until_ahead "G (o4[t+1]:bv[1] = 1 U (o4[t+1]:bv[1] = 1 && o5[t]:bv[1] = 1))" "${_o4_after_0}")
beside_a_clause(either_ahead "(G (o4[t+1]:bv[1] = 1) || G (o4[t+1]:bv[1] = 1 && o5[t+2]:bv[1] = 1))" "${_o4_after_0}")
beside_a_clause(implied_ahead "(F (o4[t+1]:bv[1] = 1) -> G (o4[t+1]:bv[1] = 1)) && o4[1]:bv[1] = 1" "${_o4_after_0}")
beside_a_clause(released_ahead "((o4[t+1]:bv[1] = 0 R o4[t+1]:bv[1] = 1) || G (o4[t+1]:bv[1] = 1))" "${_o4_after_0}")
beside_a_clause(weakly_ahead "((o4[t+1]:bv[1] = 1 W (o4[t+1]:bv[1] = 1 && o4[t+1]:bv[1] = 0)) || G (o4[t+1]:bv[1] = 1))" "${_o4_after_0}")

# The small form of a union whose operand that holds at every step was asked for
# the step before the update: the second operand keeps o3 as it is.
add_multiline_repl_test(revision_pointwise-reads_back_differently_same_output
	"o3\\[1\\] := ([01])\n.*o3\\[2\\] := [01]\n.*o3\\[3\\] := [01]\n"
	STDIN "run 4 steps G (([t = 0] -> u[t] = ({ G (o3[t]:bv[1] = 1) }:tau | { G ([t > 0] -> o3[t]:bv[1] = o3[t-1]:bv[1]) }:tau)) && ([t > 0] -> u[t] = 0)) && G (o9[t]:bv[1] = i2[t]:bv[1])\\n1\\n1\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "o3\\[1\\] := 1\n.*o3\\[[23]\\] := 0|o3\\[1\\] := 0\n.*o3\\[[23]\\] := 1|Error|no update was performed|Assertion|Aborted"
	REQUIRES bv)

# The operands of a union read the steps the run played, as an update that is one
# literal does. The update holds from step 2 on, where o8 follows i2 no more and keeps
# the 1 it had at step 1. o9 tells the operands apart.
set(_o8_follows "run 4 steps G (u[t]:tau = i1[t]:tau) && G (o8[t]:bv[1] = i2[t]:bv[1])")
set(_keeps_with "G (o8[t]:bv[1] = o8[t-1]:bv[1] && o9[t]:bv[1] =")
set(_since_then "F\\n1\\n@U@\\n1\\nF\\n0\\nF\\n0\\nq\\nq\\n")
set(_no "o8\\[[23]\\] := 0|no update was performed|not supported|before step 0|Error|Assertion|Aborted")
foreach(_case
	"one_or_the_other|{ ${_keeps_with} 0) }:tau | { ${_keeps_with} 1) }:tau"
	"exactly_one|{ ${_keeps_with} 0) }:tau ^ { ${_keeps_with} 1) }:tau"
	"fixed_step_before|{ G (o8[t]:bv[1] = o8[-1]:bv[1] && o9[t]:bv[1] = 0) }:tau | { G (o8[t]:bv[1] = o8[-1]:bv[1] && o9[t]:bv[1] = 1) }:tau")
	string(FIND "${_case}" "|" _at)
	string(SUBSTRING "${_case}" 0 ${_at} _name)
	math(EXPR _at "${_at} + 1")
	string(SUBSTRING "${_case}" ${_at} -1 _update)
	string(REPLACE "@U@" "${_update}" _lines "${_since_then}")
	add_multiline_repl_test(revision_pointwise-union_reads_the_run_${_name}
		"o8\\[2\\] := 1\n.*o8\\[3\\] := 1\n"
		STDIN "${_o8_follows}\\n${_lines}"
		FAIL_REGEX "${_no}" REQUIRES bv)
endforeach()
# the running rule o9 = 1 fits the second operand
string(REPLACE "@U@" "{ ${_keeps_with} 0) }:tau | { ${_keeps_with} 1) }:tau" _lines "${_since_then}")
add_multiline_repl_test(revision_pointwise-union_reads_the_run_beside_a_rule
	"o8\\[2\\] := 1\no9\\[2\\] := 1\n.*o8\\[3\\] := 1\no9\\[3\\] := 1\n"
	STDIN "${_o8_follows} && G (o9[t]:bv[1] = 1)\\n${_lines}"
	FAIL_REGEX "${_no}" REQUIRES bv)
# a union met with a rule that is kept against every update
add_multiline_repl_test(revision_pointwise-union_reads_the_run_with_a_kept_rule
	"o8\\[1\\] := 1\n.*o8\\[2\\] := 1\n"
	STDIN "run 3 steps o8[0]:bv[1] = 1 && G (u[t]:tau = i1[t]:tau & { G (o8[t]:bv[1] = o8[t-1]:bv[1] && o4[t]:bv[1] = 0) }:tau)\\n{ G (o9[t]:bv[1] = 0) }:tau | { G (o9[t]:bv[1] = 1) }:tau\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "o8\\[[12]\\] := 0|no update was performed|not supported|Error|Assertion|Aborted" REQUIRES bv)
# a complement: o9 is not 1 for ever for some values of the inputs, and o8 keeps its 1
string(REPLACE "@U@" "{ G (o8[t]:bv[1] = o8[t-1]:bv[1]) }:tau & { G (o9[t]:bv[1] = 1) }:tau'" _lines "${_since_then}")
add_multiline_repl_test(revision_pointwise-union_reads_the_run_beside_a_complement
	"o8\\[2\\] := 1\n.*o8\\[3\\] := 1\n"
	STDIN "${_o8_follows}\\n${_lines}"
	FAIL_REGEX "${_no}" REQUIRES bv)
# an operand that depends on a step before step 0: refused, as a single update is,
# and o8 goes on following i2
string(REPLACE "@U@" "{ G (o8[t]:bv[1] = 1 && o9[t]:bv[1] = o8[t-3]:bv[1]) }:tau | { G (o8[t]:bv[1] = 1 && o9[t]:bv[1] = 1) }:tau" _lines "${_since_then}")
add_multiline_repl_test(revision_pointwise-union_reads_the_run_before_its_start
	"no update was performed.*o8\\[2\\] := 0\n.*o8\\[3\\] := 0\n"
	STDIN "${_o8_follows}\\n${_lines}"
	FAIL_REGEX "Updated specification|Error|Assertion|Aborted" REQUIRES bv)

# --- an update that asks for a change ------------------------------------------
# o2 is 1, and an update asks that it changes once and is 0 from now on: its first step
# does that, so o2 = 1 1 0 0 0. From step 0, with no step before, no program does it, and
# the update was dropped as 0. After an o2 that is 0 there is no change to make, and it
# is refused.
# asks_for_a_change(<name> <update> <update after o2 = 0> [REQUIRES ...])
function(asks_for_a_change name update)
	foreach(_was 1 0)
		if (_was)
			set(_o2 "o2\\[2\\] := 0\n.*o2\\[3\\] := 0\n.*o2\\[4\\] := 0\n")
			set(_fail "o2\\[[234]\\] := 1|no update was performed|not applied|Error|Assertion|Aborted")
		else()
			set(_o2 "no update was performed.*o2\\[4\\] := 0\n")
			set(_fail "o2\\[[234]\\] := 1|not applied|Updated specification|Error|Assertion|Aborted")
		endif()
		add_multiline_repl_test(revision_pointwise-asks_for_a_change_${name}_after_${_was} "${_o2}"
			STDIN "run 5 steps G (u[t]:tau = i1[t]:tau) && G (o2[t]:bv[1] = ${_was}) && G (o3[t]:bv[1] = i3[t]:bv[1])\\nF\\n1\\n${update}\\n1\\nF\\n1\\nF\\n1\\nF\\n1\\nq\\nq\\n"
			FAIL_REGEX "${_fail}" ${ARGN})
	endforeach()
endfunction()
set(_changes "o2[t]:bv[1] != o2[t-1]:bv[1]")
set(_o2_0 "G (o2[t]:bv[1] = 0)")
asks_for_a_change(once "(F (${_changes})) && ${_o2_0}" REQUIRES bv)
asks_for_a_change(not_the_same_for_ever "(!(G (o2[t]:bv[1] = o2[t-1]:bv[1]))) && ${_o2_0}" REQUIRES bv)
asks_for_a_change(until "((o2[t]:bv[1] = 0) U (${_changes})) && ${_o2_0}" REQUIRES bv ltlsynt)
asks_for_a_change(beside_the_past "(F (${_changes})) && ${_o2_0} && G (O (i3[t]:bv[1] = 1))" REQUIRES bv ltlsynt)
asks_for_a_change(in_a_union
	"{ (F (${_changes})) && ${_o2_0} }:tau | { (F (${_changes})) && ${_o2_0} && G (o6[t]:bv[1] = 1) }:tau" REQUIRES bv ltlsynt)
# beside a rule for an input, so that the complement predicts that input
asks_for_a_change(by_a_complement_beside_an_input
	"{ G (o2[t]:bv[1] = o2[t-1]:bv[1]) }:tau' & { ${_o2_0} && G (o6[t]:bv[1] = i3[t]:bv[1]) }:tau" REQUIRES bv ltlsynt)
asks_for_a_change(by_a_complement "{ G (o2[t]:bv[1] = o2[t-1]:bv[1]) }:tau' & { ${_o2_0} }:tau" REQUIRES bv ltlsynt)
# CONTROL: with a rule that asks nothing at step 0 the update has a program from there,
# too, and is played as above.
asks_for_a_change(with_a_program_from_step_0
	"(F (${_changes})) && G (o2[t]:bv[1] = 0 || i3[t-1]:bv[1] = 0)" REQUIRES bv)
asks_for_a_change(until_with_a_program_from_step_0
	"((o2[t]:bv[1] = 0) U (${_changes})) && G (o2[t]:bv[1] = 0 || i3[t-1]:bv[1] = 0)" REQUIRES bv ltlsynt)

# Such an update is still 0 when no run gives it a program, as nobody makes the input i2
# 1, and 1 when every program meets it. o7 and o9 ask that of it.
# No run gives a program to one that wants a change again and again, or a change after
# its first step, where o1 is to be 0, nor to one that wants a change and none.
set(_o1_differs "o1[t]:bv[1] != o1[t-1]:bv[1]")
foreach(_value "0|7|(F (${_o1_differs})) && G (i2[t]:bv[1] = 1)"
	"1|9|(F (${_o1_differs})) <or> G (o1[t]:bv[1] = o1[t-1]:bv[1])"
	"0_for_ever|7|(G (F (${_o1_differs}))) && G (o1[t]:bv[1] = 0)"
	"0_after_its_first_step|7|(F ([t > 0] && ${_o1_differs})) && G (o1[t]:bv[1] = 0)"
	"0_and_for_none|7|(F (${_o1_differs})) && G (o1[t]:bv[1] = o1[t-1]:bv[1])")
	string(REGEX REPLACE "^([01a-z_]+)\\|([79])\\|(.*)$" "\\1" _is "${_value}")
	string(REGEX REPLACE "^([01a-z_]+)\\|([79])\\|(.*)$" "\\2" _out "${_value}")
	string(REGEX REPLACE "^([01a-z_]+)\\|([79])\\|(.*)$" "\\3" _update "${_value}")
	string(REPLACE "<or>" "||" _update "${_update}")
	add_multiline_repl_test(revision_pointwise-asks_for_a_change_and_is_${_is}
		"o${_out}\\[0\\] := 1\n"
		STDIN "run 1 steps G (u[t]:tau = i0[t]:tau) && G (o7[t]:bv[1] = 1 <-> i0[t]:tau = 0) && G (o9[t]:bv[1] = 1 <-> i0[t]:tau = 1) && G (o6[t]:bv[1] = i2[t]:bv[1])\\n${_update}\\n1\\nq\\nq\\n"
		FAIL_REGEX "Error|Assertion|Aborted" REQUIRES bv)
endforeach()

# A choice between that change and a side which has a program from step 0 but none after
# o4 = 0: o4 is to be 1 and as before. Only the change is left, so o2 = 1 1 0 0 0. The
# side with the change was dropped, as it has no program from step 0, and nothing changed.
set(_o4_stays "G (o4[t]:bv[1] = 1 && o4[t]:bv[1] = o4[t-1]:bv[1])")
foreach(_choice "formula|((F (${_changes})) && ${_o2_0}) <or> ${_o4_stays}"
	"union|{ (F (${_changes})) && ${_o2_0} }:tau <one> { ${_o4_stays} }:tau")
	string(REGEX REPLACE "^([a-z]+)\\|(.*)$" "\\1" _form "${_choice}")
	string(REGEX REPLACE "^([a-z]+)\\|(.*)$" "\\2" _update "${_choice}")
	string(REPLACE "<or>" "||" _update "${_update}")
	string(REPLACE "<one>" "|" _update "${_update}")
	add_multiline_repl_test(revision_pointwise-asks_for_a_change_or_what_cannot_start_${_form}
		"o2\\[1\\] := 1\n.*o2\\[2\\] := 0\n.*o2\\[3\\] := 0\n.*o2\\[4\\] := 0\n"
		STDIN "run 5 steps G (u[t]:tau = i1[t]:tau) && G (o2[t]:bv[1] = 1) && G (o4[t]:bv[1] = 0) && G (o3[t]:bv[1] = i3[t]:bv[1])\\nF\\n1\\n${_update}\\n1\\nF\\n1\\nF\\n1\\nF\\n1\\nq\\nq\\n"
		FAIL_REGEX "o4\\[[0-4]\\] := 1|no update was performed|not applied|Error|Assertion|Aborted" REQUIRES bv ltlsynt)
endforeach()

# The change is made at step 2 and asked for no more: an update of another output at step
# 3 is performed, o5 = 1 from step 4 on, and o2 stays 0. The goal had read the step before
# its update there, was not counted as met and stayed open for ever, and the later update
# was refused as unsat. The second one has a program from step 0, too.
foreach(_first "alone|(F (${_changes})) && ${_o2_0}"
	"with_a_program_from_step_0|(F (${_changes})) && G (o2[t]:bv[1] = 0 <or> ([t = 0] && i3[t-1]:bv[1] = 0))")
	string(REGEX REPLACE "^([a-z_0]+)\\|(.*)$" "\\1" _form "${_first}")
	string(REGEX REPLACE "^([a-z_0]+)\\|(.*)$" "\\2" _update "${_first}")
	string(REPLACE "<or>" "||" _update "${_update}")
	add_multiline_repl_test(revision_pointwise-asks_for_a_change_before_another_update_${_form}
		"o2\\[2\\] := 0\n.*o2\\[3\\] := 0\n.*o2\\[4\\] := 0\n.*o5\\[4\\] := 1\n.*o2\\[5\\] := 0\n.*o5\\[5\\] := 1\n"
		STDIN "run 6 steps G (u[t]:tau = i1[t]:tau) && G (o2[t]:bv[1] = 1) && G (o3[t]:bv[1] = i3[t]:bv[1])\\nF\\n1\\n${_update}\\n1\\nF\\n1\\nG (o5[t]:bv[1] = 1)\\n1\\nF\\n1\\nF\\n1\\nq\\nq\\n"
		FAIL_REGEX "no update was performed|not applied|Error|Assertion|Aborted" REQUIRES bv)
endforeach()

# --- a rule with a name beside one that reads ahead --------------------------
# o5 follows i2, which is 1 at the steps 0 and 1, and the update, accepted at step
# 0, keeps it from its second step on: o5 is 1 at every step. The rules hide behind
# a name, a call or a stored entry here, and the question whether each keeps its
# step is asked once they are written in place. Asked before, o5 was moved one step
# back, and was 0 from step 1 on, against the rule and the update.
# behind_a_name(<name> <definitions> <specification> [<the lines of the run>])
set(_o5_follows "G (o5[t]:bv[1] = i2[t]:bv[1])")
set(_o7_ahead "G (o7[t+1]:bv[1] = i2[t]:bv[1])")
set(_o9_keeps "G ([t > 0] -> o9[t]:bv[1] = o9[t-1]:bv[1])")
set(_u_takes "G (u[t]:tau = i0[t]:tau)")
set(_o5_kept "G ([t > 0] -> o5[t]:bv[1] = o5[t-1]:bv[1])\\n1\\nF\\n1\\nF\\n0\\nF\\n0\\nF\\n0\\nq\\nq\\n")
set(_o5_is_1 "o5\\[0\\] := 1\n.*o5\\[1\\] := 1\n.*o5\\[2\\] := 1\n.*o5\\[3\\] := 1\n.*o5\\[4\\] := 1\n")
function(behind_a_name name definitions specification)
	set(_lines "${_o5_kept}")
	if(ARGC GREATER 3)
		set(_lines "${ARGV3}")
	endif()
	add_multiline_repl_test(revision_pointwise-behind_a_name_${name}
		"${_o5_is_1}"
		STDIN "${definitions}\\nrun 5 steps ${specification}\\n${_lines}"
		FAIL_REGEX "o5\\[[0-4]\\] := 0|o3\\[0\\] := 0|no update was performed|not supported|Error|Assertion|Aborted"
		REQUIRES bv)
endfunction()
# CONTROL: the rule typed in place
behind_a_name(in_place "nothing() := T"
	"${_u_takes} && ${_o5_follows} && ${_o7_ahead}")
behind_a_name(a_rule "r() := ${_o5_follows}"
	"${_u_takes} && r() && ${_o7_ahead}")
behind_a_name(all_rules
	"rules() := ${_u_takes} && ${_o5_follows} && ${_o7_ahead}" "rules()")
behind_a_name(names_in_a_name
	"r() := ${_o5_follows}\\nahead() := ${_o7_ahead}\\nrules() := r() && ahead() && ${_u_takes}"
	"rules()")
behind_a_name(a_helper
	"same(x:bv[1], y:bv[1]) := x = y"
	"${_u_takes} && G same(o5[t]:bv[1], i2[t]:bv[1]) && ${_o7_ahead}")
# a rule named before its streams had a type
behind_a_name(an_untyped_rule "r() := G (o5[t] = i2[t])"
	"${_u_takes} && r() && ${_o7_ahead}")
behind_a_name(an_untyped_rule_in_a_name
	"r() := G (o5[t] = i2[t])\\nrules() := ${_u_takes} && ${_o7_ahead} && r()"
	"rules()")
# a condition on the first step beside the rules, in place and with a name: o3 is 1
# at step 0
behind_a_name(a_rule_and_a_start_condition "r() := ${_o5_follows}"
	"${_u_takes} && r() && ${_o7_ahead} && o3[0]:bv[1] = 1")
behind_a_name(a_named_start_condition "s() := o3[0]:bv[1] = 1"
	"${_u_takes} && ${_o5_follows} && ${_o7_ahead} && s()")
# a call that has nothing to do with the rule of o5: one of a recurrence, also with
# a third rule that looks back, and one whose head repeats a parameter
set(_o6_is_0 "w[n](x:bv[1]) := w[n-1](x)\\nw[0](x:bv[1]) := x = 0")
behind_a_name(a_recurrence "${_o6_is_0}"
	"${_u_takes} && ${_o5_follows} && G w[2](o6[t]:bv[1]) && ${_o7_ahead}")
behind_a_name(a_recurrence_and_a_look_back "${_o6_is_0}"
	"${_u_takes} && ${_o5_follows} && ${_o9_keeps} && G w[2](o6[t]:bv[1]) && ${_o7_ahead}")
behind_a_name(a_repeated_parameter
	"h(x:bv[1], x:bv[1]) := T\\nh(x:bv[1], y:bv[1]) := x = y"
	"${_u_takes} && ${_o5_follows} && G h(o6[t]:bv[1] & o6[t]:bv[1], o6[t]:bv[1]) && ${_o7_ahead}")
# the recurrence itself is kept: o6 is 0
add_multiline_repl_test(revision_pointwise-behind_a_name_a_recurrence_is_kept
	"o6\\[0\\] := 0\n.*o6\\[1\\] := 0\n"
	STDIN "${_o6_is_0}\\nrun 2 steps ${_u_takes} && G w[2](o6[t]:bv[1]) && ${_o7_ahead}\\nF\\n1\\nF\\n1\\nq\\nq\\n"
	FAIL_REGEX "o6\\[[0-1]\\] := 1|not supported|Error|Assertion|Aborted" REQUIRES bv)
# no name at all: the rules are typed first and run as the entry they were stored in
behind_a_name(a_stored_entry
	"${_u_takes} && ${_o5_follows} && ${_o7_ahead}" "%1")
# and in a file: say follows ask
add_raw_repl_test(revision_pointwise-behind_a_name_in_a_file
	"d=$(mktemp -d) && printf 'change : tau := in console.\\nask : bv[1] := in console.\\nsay : bv[1] := out console.\\nlate : bv[1] := out console.\\nr() := G (say[t] = ask[t]).\\nG (u[t]:tau = change[t]) && r() && G (late[t+1] = ask[t]).\\n' > $d/s.tau && printf '1\\nG ([t > 0] -> say[t]:bv[1] = say[t-1]:bv[1])\\n1\\nF\\n0\\nF\\n' | ${TAU_RUN} --quit $d/s.tau; rm -rf $d"
	"say\\[0\\] *:= 1.*say\\[1\\] *:= 1.*say\\[2\\] *:= 1"
	FAIL_REGEX "say\\[[0-2]\\] *:= 0|no update was performed|not supported|rror|Assertion" REQUIRES hostfs bv)
# Two rules in one statement, one of them beside a third rule that looks back: the
# start at step 0 puts a condition over both. Stored, with a call of a recurrence
# between them, and all rules under one operator with a helper that has a name.
set(_o5_o7 "o5[t]:bv[1] = i2[t]:bv[1] && o7[t+1]:bv[1] = i2[t]:bv[1]")
behind_a_name(a_stored_pair_and_a_look_back
	"${_u_takes} && G (${_o5_o7}) && ${_o9_keeps}" "%1")
behind_a_name(a_recurrence_in_the_statement "${_o6_is_0}"
	"${_u_takes} && G (${_o5_o7} && w[2](o6[t]:bv[1])) && ${_o9_keeps}")
behind_a_name(a_helper_in_one_statement
	"same(x:bv[1], y:bv[1]) := x = y"
	"G (u[t]:tau = i0[t]:tau && same(o5[t]:bv[1], i2[t]:bv[1]) && o7[t+1]:bv[1] = i2[t]:bv[1] && ([t > 0] -> o9[t]:bv[1] = o9[t-1]:bv[1]))")
# A condition over two rules is the condition over each: typed in place, without a
# name, the rule of o5 keeps its step under a time condition, a condition on an
# input (i9 is 1 at every step), a choice, a negation and a quantifier.
set(_none "nothing() := T")
set(_o5_kept_i9 "G ([t > 0] -> o5[t]:bv[1] = o5[t-1]:bv[1])\\n1\\n1\\nF\\n1\\n1\\nF\\n0\\n1\\nF\\n0\\n1\\nF\\n0\\n1\\nq\\nq\\n")
behind_a_name(a_time_condition "${_none}"
	"${_u_takes} && G ([t > 0] -> (${_o5_o7})) && o5[0]:bv[1] = i2[0]:bv[1]")
behind_a_name(a_condition "${_none}"
	"${_u_takes} && G (i9[t]:bv[1] = 1 -> (${_o5_o7}))" "${_o5_kept_i9}")
behind_a_name(a_choice "${_none}"
	"${_u_takes} && G (i9[t]:bv[1] = 1 ? (${_o5_o7}) : o5[t]:bv[1] = 0)" "${_o5_kept_i9}")
behind_a_name(a_negation "${_none}"
	"${_u_takes} && G !(i9[t]:bv[1] = 1 && !(${_o5_o7}))" "${_o5_kept_i9}")
behind_a_name(a_quantifier "${_none}"
	"${_u_takes} && G (all x (x:bv[1] = i2[t]:bv[1] -> (o5[t]:bv[1] = x && o7[t+1]:bv[1] = x)))")
# CONTROL: the condition typed over each rule
behind_a_name(a_condition_over_each "${_none}"
	"${_u_takes} && G (i9[t]:bv[1] = 1 -> o5[t]:bv[1] = i2[t]:bv[1]) && G (i9[t]:bv[1] = 1 -> o7[t+1]:bv[1] = i2[t]:bv[1])" "${_o5_kept_i9}")
# and in an update: it brings both rules under a condition, in force from step 1 on,
# and the next update keeps o5 from step 2 on. CONTROL: without the condition.
foreach(_case "a_condition_in_an_update|[t >= 0] -> (${_o5_o7})"
	"no_condition_in_an_update|${_o5_o7}")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _rules)
	add_multiline_repl_test(revision_pointwise-behind_a_name_${_name}
		"o5\\[1\\] := 1\n.*o5\\[2\\] := 1\n.*o5\\[3\\] := 1\n.*o5\\[4\\] := 1\n"
		STDIN "run 5 steps ${_u_takes} && G (o8[t]:bv[1] = i2[t]:bv[1])\\nG (${_rules})\\n1\\n${_o5_kept}"
		FAIL_REGEX "o5\\[[1-4]\\] := 0|no update was performed|not supported|Error|Assertion|Aborted"
		REQUIRES bv)
endforeach()

# A rule beside a response in one statement is a statement of its own, in the
# specification and in an update, which is in force from step 1 on: the rule of o5
# is kept as when it is typed alone, with a response at the step and one ahead.
set(_o8_is_1 "G (o8[t]:bv[1] = 1)")
foreach(_case
	"in_one_statement|${_o8_is_1} && G (${_o5_o7} && (o8[t]:bv[1] = 1 -> F o4[t]:bv[1] = 1))|${_o5_kept}"
	"in_an_update|${_o8_is_1} && G (o3[t]:bv[1] = i2[t]:bv[1])|G (o5[t]:bv[1] = i2[t]:bv[1] && (o8[t]:bv[1] = 1 -> F o4[t+1]:bv[1] = 1))\\n1\\n${_o5_kept}")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _rules)
	list(GET _case 2 _inputs)
	add_multiline_repl_test(revision_pointwise-split_rule_beside_a_response_${_name}
		"o5\\[1\\] := 1\n.*o5\\[2\\] := 1\n.*o5\\[3\\] := 1\n.*o5\\[4\\] := 1\n"
		STDIN "run 5 steps ${_u_takes} && ${_rules}\\n${_inputs}"
		FAIL_REGEX "o5\\[[1-4]\\] := 0|no update was performed|not supported|Error|Assertion|Aborted"
		REQUIRES bv)
endforeach()
# CONTROL: a rule about two steps that is not split asks o7 at the step after one at
# which the update left it its o5. i2 is 0 0 1 1 1, o7[1] and o7[2] are its opposite
# a step later.
set(_o5_stays "G ([t > 0] -> o5[t]:bv[1] = o5[t-1]:bv[1])")
add_multiline_repl_test(revision_pointwise-rule_about_the_step_before_is_asked
	"o7\\[1\\] := 1\n.*o7\\[2\\] := 1\n"
	STDIN "run 5 steps ${_u_takes} && G (i9[t]:bv[1] = 1 <-> (o5[t]:bv[1] = i2[t]:bv[1] && o7[t+1]:bv[1] != i2[t]:bv[1]))\\n${_o5_stays}\\n0\\n1\\nF\\n0\\n1\\nF\\n1\\n1\\nF\\n1\\n1\\nF\\n1\\n1\\nq\\nq\\n"
	FAIL_REGEX "o7\\[[12]\\] := 0|o5\\[[0-4]\\] := 1|no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# A rule about two steps that cannot be split into one of each is asked at the
# later one. What it needs from this step is asked at this step, so the rule of o5
# inside it is kept as when it is typed alone. i9 and i2 are inputs, i9 is 1 (0 in
# the exclusive or).
function(rule_about_two_steps name rules)
	set(_inputs "${_o5_kept}")
	if (ARGC GREATER 2)
		set(_inputs "${ARGV2}")
	endif()
	add_multiline_repl_test(revision_pointwise-two_steps_${name}
		"o5\\[1\\] := 1\n.*o5\\[2\\] := 1\n.*o5\\[3\\] := 1\n.*o5\\[4\\] := 1\n"
		STDIN "run 5 steps ${_u_takes} && ${rules}\\n${_inputs}"
		FAIL_REGEX "o5\\[[1-4]\\] := 0|no update was performed|not supported|Error|Assertion|Aborted"
		REQUIRES bv)
endfunction()
set(_o5_i9_0 "G ([t > 0] -> o5[t]:bv[1] = o5[t-1]:bv[1])\\n1\\n0\\nF\\n1\\n0\\nF\\n0\\n0\\nF\\n0\\n0\\nF\\n0\\n0\\nq\\nq\\n")
set(_both_0 "o5[t]:bv[1] = 0 && o7[t+1]:bv[1] = 0")
set(_o8_is_1 "G (o8[t]:bv[1] = 1)")
rule_about_two_steps(a_local_value
	"G (ex x (((x:bv[1] ^ i2[t]:bv[1]) | (o5[t]:bv[1] ^ x) | (o7[t+1]:bv[1] ^ x)) = { 0 }:bv[1]))")
rule_about_two_steps(if_and_only_if
	"G (i9[t]:bv[1] = 1 <-> (${_o5_o7}))" "${_o5_kept_i9}")
rule_about_two_steps(an_exclusive_or
	"G (i9[t]:bv[1] = 1 ^^ (${_o5_o7}))" "${_o5_i9_0}")
rule_about_two_steps(two_alternatives
	"G ((i9[t]:bv[1] = 1 && ${_o5_o7}) || (i9[t]:bv[1] = 0 && ${_both_0}))" "${_o5_kept_i9}")
rule_about_two_steps(one_term
	"G (((o5[t]:bv[1] ^ i2[t]:bv[1]) | (o7[t+1]:bv[1] ^ i2[t]:bv[1])) = { 0 }:bv[1])")
# the last value two steps later, and the rule of o5 a step before it
rule_about_two_steps(two_ahead
	"G (((o5[t]:bv[1] ^ i2[t]:bv[1]) | (o7[t+2]:bv[1] ^ i2[t]:bv[1])) = { 0 }:bv[1])")
rule_about_two_steps(one_and_two_ahead
	"G (((o5[t+1]:bv[1] ^ i2[t]:bv[1]) | (o7[t+2]:bv[1] ^ i2[t]:bv[1])) = { 0 }:bv[1])")
# written about the step before
rule_about_two_steps(back_and_ahead
	"G ([t > 0] -> (((o5[t-1]:bv[1] ^ i2[t-1]:bv[1]) | (o7[t+1]:bv[1] ^ i2[t-1]:bv[1])) = { 0 }:bv[1]))")
# the condition speaks of the next step, where another rule decides it: at every
# step, by a third output, or from step 1 on by what o8 was
rule_about_two_steps(a_condition_ahead
	"${_o8_is_1} && G (o8[t+1]:bv[1] = 1 -> (${_o5_o7}))")
rule_about_two_steps(a_condition_ahead_by_another_output
	"G (o8[t]:bv[1] = o6[t]:bv[1]) && G (o6[t]:bv[1] = 1) && G (o8[t+1]:bv[1] = 1 -> (${_o5_o7}))")
rule_about_two_steps(a_condition_ahead_that_is_kept
	"G ([t > 0] -> o8[t]:bv[1] = o8[t-1]:bv[1]) && o8[0]:bv[1] = 1 && G (o8[t+1]:bv[1] = 1 -> (${_o5_o7}))")
# a statement under a condition or in an alternative of the whole specification
rule_about_two_steps(an_always_in_a_condition
	"(o6[0]:bv[1] = 1 -> G (${_o5_o7})) && o6[0]:bv[1] = 1")
rule_about_two_steps(an_always_in_an_alternative
	"o6[0]:bv[1] = 1 && ((o6[0]:bv[1] = 1 && G (${_o5_o7})) || (o6[0]:bv[1] = 0 && G (${_both_0})))")
# In an update, in force from step 1 on.
add_multiline_repl_test(revision_pointwise-two_steps_in_an_update
	"o5\\[1\\] := 1\n.*o5\\[2\\] := 1\n.*o5\\[3\\] := 1\n.*o5\\[4\\] := 1\n"
	STDIN "run 5 steps ${_u_takes} && G (o8[t]:bv[1] = i2[t]:bv[1]) && G (o7[t]:bv[1] = 0)\\nG ([t >= 0] <-> (${_o5_o7}))\\n1\\n${_o5_kept}"
	FAIL_REGEX "o5\\[[1-4]\\] := 0|no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# What the rule asks of o5 gives way where the update overrules it, and nothing
# else: at step 2 the rule about step 1 still asks o7, as o5[1] is i2[1]. With i2 =
# 1 1 0 0 0 o7[1] and o7[2] are 1.
add_multiline_repl_test(revision_pointwise-two_steps_the_step_before_is_asked
	"o7\\[1\\] := 1\n.*o7\\[2\\] := 1\n"
	STDIN "run 5 steps ${_u_takes} && G (i9[t]:bv[1] = 1 <-> (${_o5_o7}))\\n${_o5_kept_i9}"
	FAIL_REGEX "o7\\[[12]\\] := 0|o5\\[[0-4]\\] := 0|no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# The rule is asked for again from the step after one at which the update overrules
# it, though its reading of that step is broken and the update alone plays there. i2
# is 0 0 0 1 1 1 1, and the update asks o5 = 1 at step 2 only.
add_multiline_repl_test(revision_pointwise-two_steps_come_back_after_an_overruled_step
	"o5\\[1\\] := 0\n.*o5\\[2\\] := 1\n.*o5\\[3\\] := 1\n.*o5\\[4\\] := 1\n.*o5\\[5\\] := 1\n.*o5\\[6\\] := 1\n"
	STDIN "run 7 steps ${_u_takes} && G (o3[t]:bv[1] = i3[t]:bv[1]) && G (i9[t]:bv[1] = 1 <-> (o5[t]:bv[1] = i2[t]:bv[1] && o7[t+1]:bv[1] = i2[t]:bv[1]))\\nG (i3[t]:bv[1] = 1 -> o5[t]:bv[1] = 1)\\n0\\n0\\n1\\nF\\n0\\n0\\n1\\nF\\n0\\n1\\n1\\nF\\n1\\n0\\n1\\nF\\n1\\n0\\n1\\nF\\n1\\n0\\n1\\nF\\n1\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "o5\\[[2-6]\\] := 0|no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# Beside an update that never speaks the rule is kept at every step.
add_multiline_repl_test(revision_pointwise-two_steps_beside_a_silent_update
	"o5\\[1\\] := 1\n.*o5\\[2\\] := 1\n.*o5\\[3\\] := 1\n.*o5\\[4\\] := 1\n"
	STDIN "run 5 steps ${_u_takes} && G (o3[t]:bv[1] = i3[t]:bv[1]) && G (i9[t]:bv[1] = 1 <-> (o5[t]:bv[1] = i2[t]:bv[1] && o7[t+1]:bv[1] = i2[t]:bv[1]))\\nG (i3[t]:bv[1] = 1 -> o5[t]:bv[1] = 1)\\n1\\n0\\n1\\nF\\n1\\n0\\n1\\nF\\n1\\n0\\n1\\nF\\n1\\n0\\n1\\nF\\n1\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "o5\\[[1-4]\\] := 0|no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# And after a second update that says nothing of the rule: o3 is 1 from step 2 on, which
# a list of rules plays, and the rule about o5 and o7 is asked as before.
add_multiline_repl_test(revision_pointwise-two_steps_after_an_update_of_another_output
	"o5\\[1\\] := 1\n.*o3\\[2\\] := 1\n.*o5\\[2\\] := 1\n.*o5\\[3\\] := 1\n.*o5\\[4\\] := 1\n"
	STDIN "run 5 steps ${_u_takes} && G (o3[t]:bv[1] = i3[t]:bv[1]) && G (i9[t]:bv[1] = 1 <-> (o5[t]:bv[1] = i2[t]:bv[1] && o7[t+1]:bv[1] = i2[t]:bv[1]))\\nG (i3[t]:bv[1] = 1 -> o5[t]:bv[1] = 1)\\n1\\n0\\n1\\nG (o3[t]:bv[1] = 1)\\n1\\n0\\n1\\nF\\n1\\n0\\n1\\nF\\n1\\n0\\n1\\nF\\n1\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "o5\\[[1-4]\\] := 0|no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# Two rules about two steps ask different values of o5 at step 2, and the newer one
# wins, whatever its inputs are called: the update asks o5 = 0 there, and o7 = 1 at
# step 3, the rule of the specification o5 = 1. The second update speaks at no step.
add_multiline_repl_test(revision_pointwise-two_steps_of_the_newer_update_win_where_it_reads_i2
	"o5\\[2\\] := 0\n.*o7\\[3\\] := 1\n"
	STDIN "run 5 steps ${_u_takes} && G (o4[t]:bv[1] = i4[t]:bv[1]) && G (o3[t]:bv[1] = i2[t]:bv[1]) && G (i9[t]:bv[1] = 1 <-> (o5[t]:bv[1] = i3[t]:bv[1] && o6[t+1]:bv[1] = i3[t]:bv[1]))\\nG (i9[t-1]:bv[1] = 1 <-> (o5[t-1]:bv[1] = i2[t-1]:bv[1] && o7[t]:bv[1] != i2[t-1]:bv[1]))\\n0\\n0\\n0\\n1\\nG (i4[t]:bv[1] = 1 -> o5[t]:bv[1] = 1)\\n0\\n0\\n0\\n1\\nF\\n0\\n1\\n0\\n1\\nF\\n0\\n1\\n0\\n1\\nF\\n0\\n1\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "o5\\[2\\] := 1|o7\\[3\\] := 0|no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
add_multiline_repl_test(revision_pointwise-two_steps_of_the_newer_update_win_where_it_reads_i3
	"o5\\[2\\] := 0\n.*o7\\[3\\] := 1\n"
	STDIN "run 5 steps ${_u_takes} && G (o4[t]:bv[1] = i4[t]:bv[1]) && G (o3[t]:bv[1] = i3[t]:bv[1]) && G (i9[t]:bv[1] = 1 <-> (o5[t]:bv[1] = i2[t]:bv[1] && o6[t+1]:bv[1] = i2[t]:bv[1]))\\nG (i9[t-1]:bv[1] = 1 <-> (o5[t-1]:bv[1] = i3[t-1]:bv[1] && o7[t]:bv[1] != i3[t-1]:bv[1]))\\n0\\n0\\n0\\n1\\nG (i4[t]:bv[1] = 1 -> o5[t]:bv[1] = 1)\\n0\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "o5\\[2\\] := 1|o7\\[3\\] := 0|no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# An update that brings a constant is asked with the value the run chose for it.
add_multiline_repl_test(revision_pointwise-two_steps_with_a_constant_of_the_update
	"o5\\[1\\] := 1\n.*o5\\[2\\] := 1\n.*o7\\[2\\] := 1\n.*o5\\[3\\] := 0\n.*o7\\[3\\] := 1\n"
	STDIN "run 4 steps ${_u_takes} && G (o5[t]:bv[1] = i2[t]:bv[1])\\nG (i2[t]:bv[1] = 1 <-> (o5[t]:bv[1] = <:c>:bv[1] && o7[t+1]:bv[1] = 1))\\n1\\nF\\n1\\nF\\n1\\nF\\n0\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# A newer rule wins over an older one through a chain of rules, too: the first update
# hands o5 on to o6 and that to o7, which has to be 0 as i4 is. So o5 = 1 at step 2,
# as the rule of the specification asks, would leave step 4 without an answer for it.
# The second update never speaks.
add_multiline_repl_test(revision_pointwise-two_steps_of_the_newer_update_win_through_a_chain
	"o5\\[2\\] := 0\n.*o6\\[3\\] := 0\n.*o5\\[4\\] := 0\n.*o6\\[5\\] := 0\n"
	STDIN "run 6 steps ${_u_takes} && G (o1[t]:bv[1] = i2[t]:bv[1]) && G (o2[t]:bv[1] = i3[t]:bv[1]) && G (o3[t]:bv[1] = i4[t]:bv[1]) && G (o4[t]:bv[1] = i9[t]:bv[1]) && G (o6[t]:bv[1] = 0 || i3[t]:bv[1] = 1) && G (o7[t]:bv[1] = 0 || i4[t]:bv[1] = 1) && G (i9[t]:bv[1] = 1 <-> (o5[t]:bv[1] = i2[t]:bv[1] && o8[t+1]:bv[1] = i2[t]:bv[1]))\\nG (o6[t]:bv[1] = o5[t-1]:bv[1]) && G (o7[t]:bv[1] = o6[t-1]:bv[1]) && G (o7[t]:bv[1] = 0 || i4[t]:bv[1] = 1)\\n0\\n0\\n0\\n1\\nG (i3[t]:bv[1] = 1 -> o5[t]:bv[1] = 1)\\n0\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "o[567]\\[[1-5]\\] := 1|no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# The same where the second update does speak, at step 2 only, and wins with o5 = 1.
# Then o6 = 1 at step 3, and at step 4 the first update has no answer for o7. What is
# played from there on is not settled, so only step 2 is asked for.
add_multiline_repl_test(revision_pointwise-two_steps_of_the_newer_update_come_back
	"o5\\[2\\] := 1\n"
	STDIN "run 9 steps ${_u_takes} && G (o1[t]:bv[1] = i2[t]:bv[1]) && G (o2[t]:bv[1] = i3[t]:bv[1]) && G (o3[t]:bv[1] = i4[t]:bv[1]) && G (o4[t]:bv[1] = i9[t]:bv[1]) && G (o6[t]:bv[1] = 0 || i3[t]:bv[1] = 1) && G (o7[t]:bv[1] = 0 || i4[t]:bv[1] = 1) && G (i9[t]:bv[1] = 1 <-> (o5[t]:bv[1] = i2[t]:bv[1] && o8[t+1]:bv[1] = i2[t]:bv[1]))\\nG (o6[t]:bv[1] = o5[t-1]:bv[1]) && G (o7[t]:bv[1] = o6[t-1]:bv[1]) && G (o7[t]:bv[1] = 0 || i4[t]:bv[1] = 1)\\n0\\n0\\n0\\n1\\nG (i3[t]:bv[1] = 1 -> o5[t]:bv[1] = 1)\\n0\\n0\\n0\\n1\\nF\\n1\\n1\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# And where a rule of the update reads two steps back: o5 = 1 at step 3 breaks it at step
# 5 whatever step 4 plays, and o5 = 1 at step 4 would break it at step 6.
add_multiline_repl_test(revision_pointwise-two_steps_of_the_newer_update_come_back_later
	"o5\\[3\\] := 1\n.*o5\\[4\\] := 0\n.*o5\\[5\\] := 0\n.*o5\\[6\\] := 0\n.*o5\\[7\\] := 0\n"
	STDIN "run 10 steps ${_u_takes} && G (o1[t]:bv[1] = i2[t]:bv[1]) && G (o2[t]:bv[1] = i3[t]:bv[1]) && G (o3[t]:bv[1] = i4[t]:bv[1]) && G (o4[t]:bv[1] = i9[t]:bv[1]) && G (o7[t]:bv[1] = 0 || i4[t]:bv[1] = 1) && G (i9[t]:bv[1] = 1 <-> (o5[t]:bv[1] = i2[t]:bv[1] && o8[t+1]:bv[1] = i2[t]:bv[1]))\\nF\\n0\\n0\\n0\\n1\\nG (o7[t]:bv[1] = o5[t-2]:bv[1]) && G (o7[t]:bv[1] = 0 || i4[t]:bv[1] = 1)\\n0\\n0\\n0\\n1\\nG (i3[t]:bv[1] = 1 -> o5[t]:bv[1] = 1)\\n0\\n0\\n0\\n1\\nF\\n1\\n1\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "o5\\[[4-7]\\] := 1|o7\\[[6-9]\\] := 1|no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# An update of two chains, of which the next update breaks the one of o9 and o0 at
# every step from 5 on. The other is kept as before.
add_multiline_repl_test(revision_pointwise-two_steps_of_the_newer_update_are_kept_apart
	"o5\\[3\\] := 0\n.*o9\\[3\\] := 1\n.*o5\\[4\\] := 0\n.*o5\\[5\\] := 0\n.*o6\\[6\\] := 0\n.*o5\\[7\\] := 0\n.*o6\\[8\\] := 0\n"
	STDIN "run 9 steps ${_u_takes} && G (o1[t]:bv[1] = i2[t]:bv[1]) && G (o2[t]:bv[1] = i3[t]:bv[1]) && G (o3[t]:bv[1] = i4[t]:bv[1]) && G (o4[t]:bv[1] = i9[t]:bv[1]) && G (o6[t]:bv[1] = 0 || i3[t]:bv[1] = 1) && G (o7[t]:bv[1] = 0 || i4[t]:bv[1] = 1) && G (o9[t]:bv[1] = 0) && G (o0[t]:bv[1] = 0) && G (i9[t]:bv[1] = 1 <-> (o5[t]:bv[1] = i2[t]:bv[1] && o8[t+1]:bv[1] = i2[t]:bv[1]))\\nF\\n0\\n0\\n0\\n1\\nG (o6[t]:bv[1] = o5[t-1]:bv[1]) && G (o7[t]:bv[1] = o6[t-1]:bv[1]) && G (o7[t]:bv[1] = 0 || i4[t]:bv[1] = 1) && G (o0[t]:bv[1] = o9[t-2]:bv[1]) && G (o0[t]:bv[1] = 0)\\n0\\n0\\n0\\n1\\nG (o9[t]:bv[1] = 1) && G (i3[t]:bv[1] = 1 -> o5[t]:bv[1] = 1)\\n0\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "o[567]\\[[1-8]\\] := 1|o9\\[[3-8]\\] := 0|no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# An update that is broken at every step whatever o5 is takes no older rule away. With
# i4 = 0 the first update asks for o7 = 1 and the second for 0. Alone the first one
# would need o5 = 1, and the rule of the specification asks for o5 = i2.
add_multiline_repl_test(revision_pointwise-two_steps_of_an_overruled_update_are_not_asked
	"o5\\[1\\] := 1\n.*o5\\[2\\] := 0\n.*o5\\[3\\] := 0\n.*o5\\[4\\] := 0\n.*o5\\[5\\] := 0\n"
	STDIN "run 7 steps ${_u_takes} && G (o1[t]:bv[1] = i2[t]:bv[1]) && G (o3[t]:bv[1] = i4[t]:bv[1]) && G (o4[t]:bv[1] = i9[t]:bv[1]) && G (i9[t]:bv[1] = 1 <-> (o5[t]:bv[1] = i2[t]:bv[1] && o8[t+1]:bv[1] = i2[t]:bv[1]))\\nG (o7[t]:bv[1] = o5[t-1]:bv[1]) && G (o7[t]:bv[1] = 1 || i4[t]:bv[1] = 1)\\n1\\n0\\n1\\nG (o7[t]:bv[1] = 0)\\n1\\n0\\n1\\nF\\n0\\n0\\n1\\nF\\n0\\n0\\n1\\nF\\n0\\n0\\n1\\nF\\n0\\n0\\n1\\nF\\n0\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "o5\\[[2-6]\\] := 1|o7\\[[2-6]\\] := 1|no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# A newer update that gives way itself does not take the steps of the one before it. The
# second update needs o9 = 0 and the third plays 1 at step 4, where i3 is 1. The first
# one, a chain that ends in o7 = 0, holds all the same with o5 = 0.
add_multiline_repl_test(revision_pointwise-two_steps_of_an_update_beside_one_that_gives_way
	"o9\\[4\\] := 1\n.*o5\\[5\\] := 0\n.*o5\\[6\\] := 0\n.*o5\\[7\\] := 0\n.*o5\\[8\\] := 0\n"
	STDIN "run 9 steps ${_u_takes} && G (o1[t]:bv[1] = i2[t]:bv[1]) && G (o2[t]:bv[1] = i3[t]:bv[1]) && G (o3[t]:bv[1] = (i4[t]:bv[1] | i5[t]:bv[1])) && G (o4[t]:bv[1] = (i6[t]:bv[1] | i9[t]:bv[1])) && G (o6[t]:bv[1] = 0 || i3[t]:bv[1] = 1) && G (o7[t]:bv[1] = 0 || i4[t]:bv[1] = 1) && G (o9[t]:bv[1] = 0) && G (o0[t]:bv[1] = 0) && G (i9[t]:bv[1] = 1 <-> (o5[t]:bv[1] = i2[t]:bv[1] && o8[t+1]:bv[1] = i2[t]:bv[1]))\\nG (o6[t]:bv[1] = o5[t-1]:bv[1]) && G (o7[t]:bv[1] = o6[t-1]:bv[1]) && G (o7[t]:bv[1] = 0 || i4[t]:bv[1] = 1)\\n0\\n0\\n0\\n0\\n0\\n1\\nG (o0[t]:bv[1] = o9[t-1]:bv[1]) && G (o0[t]:bv[1] = 0) && G (i6[t]:bv[1] = 1 -> o9[t]:bv[1] = 1 || o5[t]:bv[1] = 0)\\n0\\n0\\n0\\n0\\n0\\n1\\nG (i3[t]:bv[1] = 1 -> o9[t]:bv[1] = 1) && G (i5[t]:bv[1] = 1 -> o5[t]:bv[1] = 1)\\n0\\n0\\n0\\n0\\n0\\n1\\nF\\n0\\n0\\n0\\n0\\n0\\n1\\nF\\n1\\n1\\n0\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n0\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "o[567]\\[[1-8]\\] := 1|no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# The same where an input decides it: from step 3 on i3 = 1, so the third update
# overrules `o7 = 1` at every step, and the first holds with o5 = 0.
add_multiline_repl_test(revision_pointwise-two_steps_of_an_update_beside_one_an_input_ends
	"o7\\[2\\] := 1\n.*o5\\[3\\] := 0\n.*o5\\[4\\] := 0\n.*o7\\[5\\] := 0\n.*o5\\[6\\] := 0\n.*o7\\[7\\] := 0\n.*o5\\[8\\] := 0\n"
	STDIN "run 9 steps ${_u_takes} && G (o1[t]:bv[1] = i2[t]:bv[1]) && G (o2[t]:bv[1] = i3[t]:bv[1]) && G (o3[t]:bv[1] = i4[t]:bv[1]) && G (o4[t]:bv[1] = i9[t]:bv[1]) && G (i9[t]:bv[1] = 1 <-> (o5[t]:bv[1] = i2[t]:bv[1] && o8[t+1]:bv[1] = i2[t]:bv[1]))\\nG (o7[t]:bv[1] = o5[t-1]:bv[1]) && G (o7[t]:bv[1] = 0 || i4[t]:bv[1] = 1)\\n0\\n0\\n0\\n1\\nG (o7[t]:bv[1] = 1)\\n0\\n0\\n0\\n1\\nG (i3[t]:bv[1] = 1 -> o7[t]:bv[1] = 0)\\n0\\n0\\n0\\n1\\nF\\n1\\n1\\n0\\n1\\nF\\n1\\n1\\n0\\n1\\nF\\n1\\n1\\n0\\n1\\nF\\n1\\n1\\n0\\n1\\nF\\n1\\n1\\n0\\n1\\nF\\n1\\n1\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "o[57]\\[[3-8]\\] := 1|no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# The same with a third update that reads a fixed step.
add_multiline_repl_test(revision_pointwise-two_steps_of_an_update_beside_one_a_fixed_step_ends
	"o7\\[2\\] := 1\n.*o5\\[3\\] := 0\n.*o5\\[4\\] := 0\n.*o7\\[5\\] := 0\n.*o5\\[6\\] := 0\n.*o7\\[7\\] := 0\n.*o5\\[8\\] := 0\n"
	STDIN "run 9 steps ${_u_takes} && G (o1[t]:bv[1] = i2[t]:bv[1]) && G (o2[t]:bv[1] = i3[t]:bv[1]) && G (o3[t]:bv[1] = i4[t]:bv[1]) && G (o4[t]:bv[1] = i9[t]:bv[1]) && G (i9[t]:bv[1] = 1 <-> (o5[t]:bv[1] = i2[t]:bv[1] && o8[t+1]:bv[1] = i2[t]:bv[1]))\\nG (o7[t]:bv[1] = o5[t-1]:bv[1]) && G (o7[t]:bv[1] = 0 || i4[t]:bv[1] = 1)\\n0\\n0\\n0\\n1\\nG (o7[t]:bv[1] = 1)\\n0\\n0\\n0\\n1\\nG (i3[t]:bv[1] = 1 -> o7[t]:bv[1] = i4[0]:bv[1])\\n0\\n0\\n0\\n1\\nF\\n1\\n1\\n0\\n1\\nF\\n1\\n1\\n0\\n1\\nF\\n1\\n1\\n0\\n1\\nF\\n1\\n1\\n0\\n1\\nF\\n1\\n1\\n0\\n1\\nF\\n1\\n1\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "o[57]\\[[3-8]\\] := 1|no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# An update that is overruled at every step takes no older rule away, also after a
# third update about another output, from which on i3 is not asked for. The first asks
# for o7 = 1, the second for 0.
add_multiline_repl_test(revision_pointwise-two_steps_of_an_overruled_update_beside_another
	"o5\\[1\\] := 1\n.*o5\\[2\\] := 0\n.*o5\\[3\\] := 0\n.*o5\\[4\\] := 0\n.*o5\\[5\\] := 0\n.*o5\\[6\\] := 0\n.*o5\\[7\\] := 0\n"
	STDIN "run 8 steps ${_u_takes} && G (o1[t]:bv[1] = i2[t]:bv[1]) && G (o2[t]:bv[1] = i3[t]:bv[1]) && G (o3[t]:bv[1] = (i4[t]:bv[1] | i5[t]:bv[1])) && G (o4[t]:bv[1] = i9[t]:bv[1]) && G (o9[t]:bv[1] = 0) && G (i9[t]:bv[1] = 1 <-> (o5[t]:bv[1] = i2[t]:bv[1] && o8[t+1]:bv[1] = i2[t]:bv[1]))\\nG (o7[t]:bv[1] = o5[t-1]:bv[1]) && G (o7[t]:bv[1] = 1 || i4[t]:bv[1] = 1)\\n1\\n0\\n0\\n0\\n1\\nG (o7[t]:bv[1] = o9[t-1]:bv[1]) && G (o7[t]:bv[1] = 0 || i5[t]:bv[1] = 1)\\n1\\n0\\n0\\n0\\n1\\nG (o2[t]:bv[1] = 1)\\n0\\n0\\n0\\n0\\n1\\nF\\n0\\n0\\n0\\n1\\nF\\n0\\n0\\n0\\n1\\nF\\n0\\n0\\n0\\n1\\nF\\n0\\n0\\n0\\n1\\nF\\n0\\n0\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "o5\\[[2-7]\\] := 1|o7\\[[2-7]\\] := 1|o2\\[[3-7]\\] := 0|no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# The same with a third update for a single step: o7 = 1 there, and 0 again after it.
add_multiline_repl_test(revision_pointwise-two_steps_of_an_overruled_update_after_one_for_a_step
	"o7\\[2\\] := 0\n.*o5\\[3\\] := 0\n.*o7\\[3\\] := 1\n.*o5\\[4\\] := 0\n.*o7\\[4\\] := 0\n.*o5\\[5\\] := 0\n.*o5\\[6\\] := 0\n.*o5\\[7\\] := 0\n"
	STDIN "run 8 steps ${_u_takes} && G (o1[t]:bv[1] = i2[t]:bv[1]) && G (o3[t]:bv[1] = i4[t]:bv[1]) && G (o4[t]:bv[1] = i9[t]:bv[1]) && G (i9[t]:bv[1] = 1 <-> (o5[t]:bv[1] = i2[t]:bv[1] && o8[t+1]:bv[1] = i2[t]:bv[1]))\\nG (o7[t]:bv[1] = o5[t-1]:bv[1]) && G (o7[t]:bv[1] = 1 || i4[t]:bv[1] = 1)\\n1\\n0\\n1\\nG (o7[t]:bv[1] = 0)\\n1\\n0\\n1\\no7[0]:bv[1] = 1\\n0\\n0\\n1\\nF\\n0\\n0\\n1\\nF\\n0\\n0\\n1\\nF\\n0\\n0\\n1\\nF\\n0\\n0\\n1\\nF\\n0\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "o5\\[[2-7]\\] := 1|o7\\[[24-7]\\] := 1|no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# The same step written as a time constraint.
add_multiline_repl_test(revision_pointwise-two_steps_of_an_overruled_update_after_one_with_a_constraint
	"o7\\[2\\] := 0\n.*o5\\[3\\] := 0\n.*o7\\[3\\] := 1\n.*o5\\[4\\] := 0\n.*o7\\[4\\] := 0\n.*o5\\[5\\] := 0\n.*o5\\[6\\] := 0\n.*o5\\[7\\] := 0\n"
	STDIN "run 8 steps ${_u_takes} && G (o1[t]:bv[1] = i2[t]:bv[1]) && G (o3[t]:bv[1] = i4[t]:bv[1]) && G (o4[t]:bv[1] = i9[t]:bv[1]) && G (i9[t]:bv[1] = 1 <-> (o5[t]:bv[1] = i2[t]:bv[1] && o8[t+1]:bv[1] = i2[t]:bv[1]))\\nG (o7[t]:bv[1] = o5[t-1]:bv[1]) && G (o7[t]:bv[1] = 1 || i4[t]:bv[1] = 1)\\n1\\n0\\n1\\nG (o7[t]:bv[1] = 0)\\n1\\n0\\n1\\nG ([t = 0] -> o7[t]:bv[1] = 1)\\n0\\n0\\n1\\nF\\n0\\n0\\n1\\nF\\n0\\n0\\n1\\nF\\n0\\n0\\n1\\nF\\n0\\n0\\n1\\nF\\n0\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "o5\\[[2-7]\\] := 1|o7\\[[24-7]\\] := 1|no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# A third update that overrules the second for the first hundred steps: until then the
# first one holds, a chain that wants o5 = 0, and the older rule gives way.
add_multiline_repl_test(revision_pointwise-two_steps_of_a_chain_beside_an_update_for_some_steps
	"o7\\[2\\] := 1\n.*o5\\[3\\] := 0\n.*o7\\[3\\] := 0\n.*o5\\[4\\] := 0\n.*o5\\[5\\] := 0\n.*o7\\[5\\] := 0\n.*o5\\[6\\] := 0\n.*o5\\[7\\] := 0\n.*o5\\[8\\] := 0\n"
	STDIN "run 9 steps ${_u_takes} && G (o1[t]:bv[1] = i2[t]:bv[1]) && G (o2[t]:bv[1] = i3[t]:bv[1]) && G (o3[t]:bv[1] = i4[t]:bv[1]) && G (o4[t]:bv[1] = i9[t]:bv[1]) && G (o6[t]:bv[1] = 0 || i3[t]:bv[1] = 1) && G (o7[t]:bv[1] = 0 || i4[t]:bv[1] = 1) && G (i9[t]:bv[1] = 1 <-> (o5[t]:bv[1] = i2[t]:bv[1] && o8[t+1]:bv[1] = i2[t]:bv[1]))\\nG (o6[t]:bv[1] = o5[t-1]:bv[1]) && G (o7[t]:bv[1] = o6[t-1]:bv[1]) && G (o7[t]:bv[1] = 0 || i4[t]:bv[1] = 1)\\n0\\n0\\n0\\n1\\nG (o7[t]:bv[1] = 1)\\n0\\n0\\n0\\n1\\nG ([t < 100] -> o7[t]:bv[1] = 0)\\n0\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "o[56]\\[[3-8]\\] := 1|o7\\[[3-8]\\] := 1|no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# One that overrules the second only after a hundred steps: until then the first is
# broken at every step in any case, and takes nothing from the older rule.
add_multiline_repl_test(revision_pointwise-two_steps_of_an_overruled_update_before_one_for_later_steps
	"o5\\[1\\] := 1\n.*o5\\[2\\] := 0\n.*o7\\[2\\] := 0\n.*o5\\[3\\] := 0\n.*o5\\[4\\] := 0\n.*o7\\[4\\] := 0\n.*o5\\[5\\] := 0\n.*o5\\[6\\] := 0\n.*o5\\[7\\] := 0\n"
	STDIN "run 8 steps ${_u_takes} && G (o1[t]:bv[1] = i2[t]:bv[1]) && G (o3[t]:bv[1] = i4[t]:bv[1]) && G (o4[t]:bv[1] = i9[t]:bv[1]) && G (i9[t]:bv[1] = 1 <-> (o5[t]:bv[1] = i2[t]:bv[1] && o8[t+1]:bv[1] = i2[t]:bv[1]))\\nG (o7[t]:bv[1] = o5[t-1]:bv[1]) && G (o7[t]:bv[1] = 1 || i4[t]:bv[1] = 1)\\n1\\n0\\n1\\nG (o7[t]:bv[1] = 0)\\n1\\n0\\n1\\nG ([t > 100] -> o7[t]:bv[1] = 1)\\n0\\n0\\n1\\nF\\n0\\n0\\n1\\nF\\n0\\n0\\n1\\nF\\n0\\n0\\n1\\nF\\n0\\n0\\n1\\nF\\n0\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "o5\\[[2-7]\\] := 1|o7\\[[2-7]\\] := 1|no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# A chain whose end is asked only up to step 6: o5 = 1 at step 4 or before would break
# it, and the older rule that wants it gives way there.
add_multiline_repl_test(revision_pointwise-two_steps_of_a_chain_with_a_time_constraint
	"o5\\[2\\] := 0\n.*o5\\[3\\] := 0\n.*o7\\[3\\] := 0\n.*o5\\[4\\] := 0\n.*o7\\[4\\] := 0\n.*o7\\[5\\] := 0\n.*o7\\[6\\] := 0\n"
	STDIN "run 8 steps ${_u_takes} && G (o1[t]:bv[1] = i2[t]:bv[1]) && G (o2[t]:bv[1] = i3[t]:bv[1]) && G (o3[t]:bv[1] = i4[t]:bv[1]) && G (o4[t]:bv[1] = i9[t]:bv[1]) && G (o6[t]:bv[1] = 0 || i3[t]:bv[1] = 1) && G (o7[t]:bv[1] = 0 || i4[t]:bv[1] = 1) && G (i9[t]:bv[1] = 1 <-> (o5[t]:bv[1] = i2[t]:bv[1] && o8[t+1]:bv[1] = i2[t]:bv[1]))\\nG (o6[t]:bv[1] = o5[t-1]:bv[1]) && G (o7[t]:bv[1] = o6[t-1]:bv[1]) && G ([t < 6] -> o7[t]:bv[1] = 0 || i4[t]:bv[1] = 1)\\n0\\n0\\n0\\n1\\nG (i3[t]:bv[1] = 1 -> o5[t]:bv[1] = 1)\\n0\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "o5\\[[2-4]\\] := 1|o7\\[[1-6]\\] := 1|no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# From step 5 on the end of the chain is no longer asked, and the older rule holds.
add_multiline_repl_test(revision_pointwise-two_steps_after_the_last_step_a_chain_needs
	"o5\\[4\\] := 0\n.*o5\\[5\\] := 1\n.*o7\\[6\\] := 0\n.*o5\\[7\\] := 1\n"
	STDIN "run 8 steps ${_u_takes} && G (o1[t]:bv[1] = i2[t]:bv[1]) && G (o2[t]:bv[1] = i3[t]:bv[1]) && G (o3[t]:bv[1] = i4[t]:bv[1]) && G (o4[t]:bv[1] = i9[t]:bv[1]) && G (o6[t]:bv[1] = 0 || i3[t]:bv[1] = 1) && G (o7[t]:bv[1] = 0 || i4[t]:bv[1] = 1) && G (i9[t]:bv[1] = 1 <-> (o5[t]:bv[1] = i2[t]:bv[1] && o8[t+1]:bv[1] = i2[t]:bv[1]))\\nG (o6[t]:bv[1] = o5[t-1]:bv[1]) && G (o7[t]:bv[1] = o6[t-1]:bv[1]) && G ([t < 6] -> o7[t]:bv[1] = 0 || i4[t]:bv[1] = 1)\\n0\\n0\\n0\\n1\\nG (i3[t]:bv[1] = 1 -> o5[t]:bv[1] = 1)\\n0\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nF\\n1\\n0\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "o5\\[[2-4]\\] := 1|o5\\[[5-7]\\] := 0|o7\\[[1-6]\\] := 1|no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# A rule that can be split keeps its other half too, where the update overrules the
# rule of o5: o7 follows i2 = 0 0 1 1 a step later, o5 stays 0. Under a condition
# (i9 is 1), and with a local value, in whatever order its equations stand.
set(_x_is "x:bv[1] = i2[t]:bv[1]")
set(_i2_only "0\\nF\\n0\\nF\\n1\\nF\\n1\\nF\\n1")
foreach(_case
	"under_a_condition|G (i9[t]:bv[1] = 1 -> (${_o5_o7}))|0\\n1\\nF\\n0\\n1\\nF\\n1\\n1\\nF\\n1\\n1\\nF\\n1\\n1"
	"with_a_local_value|G (ex x (${_x_is} && o5[t]:bv[1] = x && o7[t+1]:bv[1] = x))|${_i2_only}"
	"with_a_local_value_the_later_use_first|G (ex x (${_x_is} && o7[t+1]:bv[1] = x && o5[t]:bv[1] = x))|${_i2_only}"
	"with_a_local_value_after_its_use|G (ex x (o5[t]:bv[1] = x && ${_x_is} && o7[t+1]:bv[1] = x))|${_i2_only}"
	"with_a_local_value_after_its_later_use|G (ex x (o7[t+1]:bv[1] = x && ${_x_is} && o5[t]:bv[1] = x))|${_i2_only}"
	"with_a_local_value_last|G (ex x (o7[t+1]:bv[1] = x && o5[t]:bv[1] = x && ${_x_is}))|${_i2_only}"
	"with_a_local_value_last_the_later_use_second|G (ex x (o5[t]:bv[1] = x && o7[t+1]:bv[1] = x && ${_x_is}))|${_i2_only}"
	"with_a_local_value_given_the_other_way_round|G (ex x (x = o5[t]:bv[1] && x = o7[t+1]:bv[1] && i2[t]:bv[1] = x))|${_i2_only}"
	"with_two_local_values|G (ex x ex y (${_x_is} && y:bv[1] = i2[t]:bv[1] && o5[t]:bv[1] = x && o7[t+1]:bv[1] = y))|${_i2_only}"
	"with_a_local_value_of_one_rule|G (ex x (o5[t]:bv[1] = i2[t]:bv[1] && x:bv[1] != i2[t]:bv[1] && o7[t+1]:bv[1] != x))|${_i2_only}")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _rules)
	list(GET _case 2 _inputs)
	add_multiline_repl_test(revision_pointwise-split_rule_${_name}
		"o5\\[2\\] := 0\n.*o7\\[3\\] := 1\n.*o7\\[4\\] := 1\n"
		STDIN "run 5 steps ${_u_takes} && ${_rules}\\n${_o5_stays}\\n${_inputs}\\nq\\nq\\n"
		FAIL_REGEX "o7\\[[34]\\] := 0|o5\\[[0-4]\\] := 1|no update was performed|not supported|Error|Assertion|Aborted"
		REQUIRES bv)
endforeach()
# The same where the declaration says which stream is the input and the name says the
# opposite: the input is `open`, the outputs are `idle` and `late`.
add_multiline_repl_test(revision_pointwise-split_rule_with_a_local_value_of_declared_streams
	"idle\\[2\\] := 0\n.*late\\[3\\] := 1\n.*late\\[4\\] := 1\n"
	STDIN "open : bv[1] := in console\\nidle : bv[1] := out console\\nlate : bv[1] := out console\\nrun 5 steps ${_u_takes} && G (ex x (idle[t] = x && x = open[t] && late[t+1] = x))\\nG ([t > 0] -> idle[t] = idle[t-1])\\n${_i2_only}\\nq\\nq\\n"
	FAIL_REGEX "late\\[[34]\\] := 0|idle\\[[0-4]\\] := 1|no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# A constant reads the condition over two rules as the condition over each: the read
# of o1 before step 0 says nothing, and the rule of o2 beside it is asked.
set(_o3_then "o3[t]:bv[1] = 1 ->")
add_repl_test(revision_pointwise-split_rule_in_a_constant
	"valid { G (${_o3_then} (o1[t]:bv[1] = o1[t-1]:bv[1] && o2[t+1]:bv[1] = 1)) }:tau = { G (${_o3_then} o1[t]:bv[1] = o1[t-1]:bv[1]) && G (${_o3_then} o2[t+1]:bv[1] = 1) }:tau"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|not supported|rror" REQUIRES bv)
# A trigger that reads ahead beside a rule that reads further ahead runs.
set(_o9_t_o8 "G ((o9[t]:bv[1] = 1) T (o8[t+1]:bv[1] = 1))")
add_multiline_repl_test(revision_pointwise-trigger_ahead_beside_a_rule
	"o8\\[1\\] := 1\n.*o8\\[2\\] := 1\n"
	STDIN "run 3 steps ${_u_takes} && G (o7[t+2]:bv[1] = i2[t]:bv[1]) && ${_o9_t_o8}\\nF\\n1\\nF\\n1\\nF\\n0\\nq\\nq\\n"
	FAIL_REGEX "before step 0|not supported|Error|Assertion|Aborted" REQUIRES bv)

# Whether a rule says already what an update asks is a question about the steps from
# the update on. A rule kept with a clock, `o8[t] = 0 && ([t >= 3] || [t = 2])` after an
# update of step 2, holds on no trace from step 0, and seemed to say everything.
set(_o8_is_1 "G (o8[t]:sbf = 1)")
set(_o8_is_0 "G (o8[t]:sbf = 0)")
set(_o8_once_0 "o8[1]:sbf = 0")
foreach(_case
	"back_to_the_first_rule|6|${_o8_once_0}\\n${_o8_is_0}\\n${_o8_is_1}|o8|2:0 3:1 4:1 5:1"
	"back_after_a_clock_in_the_update|6|F\\nG ([t >= 1] && o8[t]:sbf = 0 $ [t < 1] && o8[t]:sbf = 0)\\n${_o8_is_1}|o8|2:0 3:1 4:1 5:1"
	"another_output_after_a_clock|6|${_o8_once_0}\\n${_o8_is_0}\\nG (o9[t]:sbf != o8[t]:sbf)|o9|3:1 4:1 5:1"
	# a step played before the update says nothing of the steps after it
	"a_step_already_played|7|${_o8_once_0}\\nF\\nF\\n${_o8_is_0}|o8|2:0 3:1 4:0 5:0 6:0"
	"a_step_already_played_and_back|8|${_o8_once_0}\\nF\\nF\\n${_o8_is_0}\\nF\\n${_o8_is_1}|o8|3:1 4:0 5:0 6:1 7:1")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _steps)
	list(GET _case 2 _updates)
	list(GET _case 3 _out)
	list(GET _case 4 _values)
	string(REPLACE "$" "||" _updates "${_updates}")
	string(REGEX REPLACE "([0-9]):([01]) ?" "${_out}\\\\[\\1\\\\] := \\2\n.*" _regex "${_values}")
	add_multiline_repl_test(revision_pointwise-asked_from_its_step_${_name}
		"${_regex}"
		STDIN "run ${_steps} steps ${_u_takes} && ${_o8_is_1}\\n${_updates}\\nF\\nF\\nF\\nF\\nq\\nq\\n"
		FAIL_REGEX "no update was performed|not supported|Error|Assertion|Aborted")
endforeach()

# An alternative whose time constraint is over does not play. o1 changes at each step,
# is held from step 1 on, changes again from step 3 on, and is 0 from the second step
# of the last update on. The first alternative, o1 held at step 0 only, was played.
set(_o1_changes "G ([t > 0] -> o1[t]:bv[1] != o1[t-1]:bv[1])")
set(_o1_held "G (o1[t]:bv[1] = o1[t-1]:bv[1])")
set(_o1_then_0 "G ([t > 0] -> o1[t]:bv[1] = 0)")
foreach(_case "at_once|${_o1_then_0}\\nF" "a_step_later|F\\n${_o1_then_0}")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _updates)
	add_multiline_repl_test(revision_pointwise-alternative_over_with_its_clock_${_name}
		"o1\\[2\\] := 0\n.*o1\\[3\\] := 1\n.*o1\\[4\\] := 0\n.*o1\\[5\\] := 0\n.*o1\\[6\\] := 0\n"
		STDIN "run 7 steps ${_u_takes} && ${_o1_changes}\\n${_o1_held}\\n${_o1_changes}\\n${_updates}\\nF\\nF\\nF\\nq\\nq\\n"
		FAIL_REGEX "no update was performed|not supported|Error|Assertion|Aborted"
		REQUIRES bv)
endforeach()

# The same for an alternative that is over at one step. After two updates in a row for one
# step each, the first alternative is the oldest rule at every step but the first of the two:
# there it does not play. In o2 the next rule holds from the step after the exception on.
# i1 is 1 and i2 is x' at each step.
foreach(_type "sbf" "bv[1]")
	string(REGEX REPLACE "[^a-z0-9]" "" _name "${_type}")
	add_multiline_repl_test(revision_pointwise-two_exceptions_in_a_row_${_name}
		"o1\\[2\\] := 1\n.*o1\\[3\\] := 1\n.*o1\\[4\\] := 1\n"
		STDIN "run 5 steps ${_u_takes} && G (o1[t]:${_type} = 0)\\nG ([t > 0] -> o1[t]:${_type} = i1[t-1]:${_type})\\nF\\n1\\no1[1]:${_type} = 1\\n1\\no1[1]:${_type} = 1\\n1\\nF\\n1\\nq\\nq\\n"
		FAIL_REGEX "o1\\[[2-4]\\] := 0|no update was performed|not supported|Error|Assertion|Aborted"
		REQUIRES bv)
endforeach()
add_multiline_repl_test(revision_pointwise-exception_before_a_rule_that_keeps
	"o2\\[3\\] := x'\n.*o2\\[4\\] := x'\n.*o2\\[5\\] := 1\n"
	STDIN "run 6 steps ${_u_takes} && G (o2[t]:sbf = 0)\\nG ([t > 0] -> o2[t]:sbf = i2[t-1]:sbf)\\nF\\nx'\\nF\\nx'\\no2[1]:sbf = 1\\nx'\\nG ([t > 0] -> o2[t]:sbf = o2[t-1]:sbf)\\nx'\\nF\\nx'\\nq\\nq\\n"
	FAIL_REGEX "o2\\[5\\] := 0|no update was performed|not supported|Error|Assertion|Aborted")

# An update about one step leaves the others as they were: o1 follows i1 of the step before
# from step 3 on, newer than the 1 asked of step 3, and i1[2] is 0. The last update speaks of
# step 4 only. In the second case a step fixed long ago was not kept: the rule after it
# still holds at the steps the next exception does not name.
foreach(_type "sbf" "bv[1]")
	string(REGEX REPLACE "[^a-z0-9]" "" _name "${_type}")
	set(_o1_follows "G ([t > 0] -> o1[t]:${_type} = i1[t-1]:${_type})")
	add_multiline_repl_test(revision_pointwise-rule_after_an_exception_and_the_next_${_name}
		"o1\\[3\\] := 0\n.*o1\\[4\\] := 0\n.*o1\\[5\\] := 1\n"
		STDIN "run 6 steps ${_u_takes} && ${_o1_follows} && G ([t = 0] -> o1[t]:${_type} = 0)\\no1[2]:${_type} = 1\\n0\\n${_o1_follows}\\n0\\no1[1]:${_type} = 0\\n0\\nF\\n1\\nF\\n1\\nF\\n0\\nq\\nq\\n"
		FAIL_REGEX "o1\\[3\\] := 1|no update was performed|not supported|Error|Assertion|Aborted"
		REQUIRES bv)
	add_multiline_repl_test(revision_pointwise-rule_after_an_exception_given_up_${_name}
		"o1\\[4\\] := 0\n.*o1\\[5\\] := 0\n.*o1\\[6\\] := 1\n.*o1\\[7\\] := 1\n"
		STDIN "run 8 steps ${_u_takes} && G (o1[t]:${_type} = 1)\\nF\\n${_o1_follows}\\no1[2]:${_type} = 1\\n1\\n${_o1_follows}\\n0\\no1[2]:${_type} = 1\\n0\\nF\\n1\\nF\\n0\\nF\\n0\\nq\\nq\\n"
		FAIL_REGEX "o1\\[5\\] := 1|o1\\[6\\] := 0|no update was performed|not supported|Error|Assertion|Aborted"
		REQUIRES bv)
endforeach()

# A rule says already what an update asks only if it does after every past. o8 = 1
# and "o8 keeps its value" agree as long as o8 is 1. The second is the newer rule,
# so 0 for one step stays, for every type of values. In the last case the update asks
# less than the rule after every past, and 1 is back after the step.
set(_bad "no update was performed|not supported|Error|Assertion|Aborted|No solution")
# 1 and 0 of qint are printed as top and bot.
foreach(_values "sbf 1 0" "qint top bot" "bv[1] 1 0")
	string(REPLACE " " ";" _values "${_values}")
	list(GET _values 0 _type)
	list(GET _values 1 _one)
	list(GET _values 2 _zero)
	string(REGEX REPLACE "[^a-z0-9]" "" _name "${_type}")
	string(REGEX REPLACE "[^a-z].*" "" _pack "${_type}")
	set(_o8_one "run 6 steps ${_u_takes} && G (o8[t]:${_type} = 1)")
	set(_o8_keeps "o8[t]:${_type} = o8[t-1]:${_type}")
	set(_o8_zero "F\\no8[0]:${_type} = 0\\nF\\nF\\nF\\nq\\nq\\n")
	add_multiline_repl_test(revision_pointwise-new_after_some_past_${_name}
		"o8\\[2\\] := ${_one}\n.*o8\\[3\\] := ${_zero}\n.*o8\\[4\\] := ${_zero}\n.*o8\\[5\\] := ${_zero}\n"
		STDIN "${_o8_one}\\nG ([t > 0] -> ${_o8_keeps})\\n${_o8_zero}"
		FAIL_REGEX "${_bad}" REQUIRES ${_pack})
	add_multiline_repl_test(revision_pointwise-new_after_some_past_no_clock_${_name}
		"o8\\[2\\] := ${_one}\n.*o8\\[3\\] := ${_zero}\n.*o8\\[4\\] := ${_zero}\n.*o8\\[5\\] := ${_zero}\n"
		STDIN "${_o8_one}\\nG (${_o8_keeps})\\n${_o8_zero}"
		FAIL_REGEX "${_bad}" REQUIRES ${_pack})
	add_multiline_repl_test(revision_pointwise-nothing_new_after_every_past_${_name}
		"o8\\[2\\] := ${_one}\n.*o8\\[3\\] := ${_zero}\n.*o8\\[4\\] := ${_one}\n.*o8\\[5\\] := ${_one}\n"
		STDIN "${_o8_one}\\nG ([t > 0] -> (o8[t]:${_type} = 1 || ${_o8_keeps}))\\n${_o8_zero}"
		FAIL_REGEX "${_bad}" REQUIRES ${_pack})
endforeach()

# The same question where the run is younger than the steps the rule looks back to. The
# update repeats the rule and asks for 1 at its first step, typed as a step or as a
# time constraint: it says something new, and 1 comes back every second step.
set(_o1_second "G ([t > 1] -> o1[t]:sbf = o1[t-2]:sbf)")
foreach(_first "step|o1[0]:sbf = 1" "clock|G ([t = 0] -> o1[t]:sbf = 1)")
	string(REPLACE "|" ";" _first "${_first}")
	list(GET _first 0 _name)
	list(GET _first 1 _asks)
	add_multiline_repl_test(revision_pointwise-new_at_its_first_step_in_a_young_run_${_name}
		"o1\\[0\\] := 0\n.*o1\\[1\\] := 1\n.*o1\\[2\\] := 0\n.*o1\\[3\\] := 1\n.*o1\\[4\\] := 0\n.*o1\\[5\\] := 1\n"
		STDIN "run 6 steps ${_u_takes} && ${_o1_second}\\n(${_asks}) && (${_o1_second})\\nF\\nF\\nF\\nF\\nF\\nq\\nq\\n"
		FAIL_REGEX "${_bad}")
endforeach()

# A trigger whose left side looks back, beside a rule that reads two steps ahead:
# o9 is asked from step 1 on only, so nothing is read before step 0, also when the
# formula was stored and started at step 0 before its rules are delayed.
set(_o9_or_o8 "G (([t > 0] -> o9[t-1]:bv[1] = 1) T (o8[t]:bv[1] = 1))")
add_multiline_repl_test(revision_pointwise-trigger_looks_back_in_a_stored_run
	"o8\\[0\\] := 1\n.*o8\\[1\\] := 1\n"
	STDIN "${_u_takes} && G (o7[t+2]:bv[1] = i2[t]:bv[1]) && ${_o9_or_o8}\\nrun 2 steps %1\\nF\\n1\\nF\\n1\\nq\\nq\\n"
	FAIL_REGEX "before step 0|not supported|Error|Assertion|Aborted" REQUIRES bv)
foreach(_case "sat|T|F" "realizable|T|F" "valid|F|T")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _cmd)
	list(GET _case 1 _right)
	list(GET _case 2 _not)
	add_repl_test(revision_pointwise-trigger_looks_back_${_cmd}
		"${_cmd} ${_u_takes} && G (o7[t+2]:bv[1] = i2[t]:bv[1]) && ${_o9_or_o8}"
		"%[0-9]+: ${_right}[\r\n]"
		FAIL_REGEX "%[0-9]+: ${_not}|before step 0|not supported|rror" REQUIRES bv)
endforeach()

# Updates made of rules that give outputs their values, in a row. The newest rule
# that speaks at a step gives the output its value, and where none speaks an older one
# does; what no update speaks of stays. A run plays the same whichever way its rules
# are written.
set(_by_rules_run "G (u[t]:tau = i1[t]:tau)")
set(_by_rules_bad "no update was performed|not supported|rror|Assertion|Aborted")
# o5 is 0; 1 where i2 is 1, then 2 where i2 is 2, then 3 where i2 is 1.
set(_o5_chain "o5\\[0\\] *:= (\\{ )?0.*o5\\[1\\] *:= (\\{ )?1.*o5\\[2\\] *:= (\\{ )?2.*o5\\[3\\] *:= (\\{ )?3.*o5\\[4\\] *:= (\\{ )?2.*o5\\[5\\] *:= (\\{ )?0")
set(_i2_is_1 "i2[t]:bv[2] = {1}:bv[2]")
set(_i2_is_2 "i2[t]:bv[2] = {2}:bv[2]")
set(_o5_is "o5[t]:bv[2] =")
foreach(_case
	"as_conditions/G (${_i2_is_1} -> ${_o5_is} {1}:bv[2])/G (${_i2_is_2} -> ${_o5_is} {2}:bv[2])/G (${_i2_is_1} -> ${_o5_is} {3}:bv[2])"
	"as_cases/G (i2[t]:bv[2] != {1}:bv[2] || ${_o5_is} {1}:bv[2])/G ((${_i2_is_2} && ${_o5_is} {2}:bv[2]) || i2[t]:bv[2] != {2}:bv[2])/G (!(${_i2_is_1} && o5[t]:bv[2] != {3}:bv[2]))")
	string(REPLACE "/" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _first)
	list(GET _case 2 _second)
	list(GET _case 3 _third)
	add_multiline_repl_test(revision_pointwise-rules_in_a_row_${_name}
		"${_o5_chain}"
		STDIN "run 6 steps ${_by_rules_run} && G (${_o5_is} 0)\\n${_first}\\n${_second}\\n1\\n${_third}\\n2\\nF\\n1\\nF\\n2\\nF\\n0\\nq\\nq\\n"
		FAIL_REGEX "${_by_rules_bad}" REQUIRES bv)
endforeach()
# A rule for two outputs, as one clause and as two: an update of o5 leaves the rule of o7.
set(_i2_on "i2[t]:bv[1] = 1")
foreach(_case
	"one_clause/G (${_i2_on} -> (o5[t]:bv[1] = 1 && o7[t]:bv[1] = 1))"
	"two_clauses/G (${_i2_on} -> o5[t]:bv[1] = 1) && G (${_i2_on} -> o7[t]:bv[1] = 1)")
	string(REPLACE "/" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _rules)
	add_multiline_repl_test(revision_pointwise-rule_of_two_outputs_as_${_name}
		"o5\\[0\\] *:= 1.*o7\\[0\\] *:= 1.*o5\\[1\\] *:= 0.*o7\\[1\\] *:= 1.*o5\\[2\\] *:= 0.*o7\\[2\\] *:= 1"
		STDIN "run 3 steps ${_by_rules_run} && ${_rules}\\nG (o5[t]:bv[1] = 0)\\n1\\nF\\n1\\nF\\n1\\nq\\nq\\n"
		FAIL_REGEX "o7\\[[0-2]\\] *:= 0|${_by_rules_bad}" REQUIRES bv)
endforeach()
# A rule that keeps the value of the step before, over o5 = i3: i2 = 1 0 1 from step 1 on,
# i3 = 2 3 3 0, so o5 = 2 2 3 3.
add_multiline_repl_test(revision_pointwise-rule_that_looks_back
	"o5\\[0\\] *:= (\\{ )?2.*o5\\[1\\] *:= (\\{ )?2.*o5\\[2\\] *:= (\\{ )?3.*o5\\[3\\] *:= (\\{ )?3"
	STDIN "run 4 steps ${_by_rules_run} && G (${_o5_is} i3[t]:bv[2])\\nG (${_i2_on} -> ${_o5_is} o5[t-1]:bv[2])\\n2\\nF\\n1\\n3\\nF\\n0\\n3\\nF\\n1\\n0\\nq\\nq\\n"
	FAIL_REGEX "${_by_rules_bad}" REQUIRES bv)
# o7 is o5 of the step before. An update of o5 changes the values o7 follows and not its
# rule: i2 = 1 0 0 and i3 = 2 3 3 1 give o5 = 2 0 3 1 and o7 = 2 0 3 from step 1 on.
add_multiline_repl_test(revision_pointwise-rule_that_reads_an_updated_output
	"o5\\[0\\] *:= (\\{ )?2.*o5\\[1\\] *:= (\\{ )?0.*o7\\[1\\] *:= (\\{ )?2.*o5\\[2\\] *:= (\\{ )?3.*o7\\[2\\] *:= (\\{ )?0.*o5\\[3\\] *:= (\\{ )?1.*o7\\[3\\] *:= (\\{ )?3"
	STDIN "run 4 steps ${_by_rules_run} && G (${_o5_is} i3[t]:bv[2]) && G ([t > 0] -> o7[t]:bv[2] = o5[t-1]:bv[2])\\nG (${_i2_on} -> ${_o5_is} 0)\\n2\\nF\\n1\\n3\\nF\\n0\\n3\\nF\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "${_by_rules_bad}" REQUIRES bv)
# 40 updates about one output, each for another value of i2: the specification grows by one
# rule an update. At step 40 i2 is 3, for which the third update asks 13.
set(_updates "run 41 steps ${_by_rules_run} && G (o5[t]:bv[8] = 0)\\nG (i2[t]:bv[8] = {1}:bv[8] -> o5[t]:bv[8] = {11}:bv[8])\\n")
foreach(_n RANGE 2 40)
	math(EXPR _value "${_n} + 10")
	string(APPEND _updates "G (i2[t]:bv[8] = {${_n}}:bv[8] -> o5[t]:bv[8] = {${_value}}:bv[8])\\n1\\n")
endforeach()
add_multiline_repl_test(revision_pointwise-forty_rules_in_a_row
	"o5\\[39\\] *:= (\\{ )?11.*o5\\[40\\] *:= (\\{ )?13"
	STDIN "${_updates}F\\n3\\nq\\nq\\n"
	FAIL_REGEX "\\([0-9][0-9][0-9][0-9][0-9]+ chars\\)|${_by_rules_bad}" REQUIRES bv)
# The same rule given at each step, asked from the second or the third step of the
# update on: from its second time on it says nothing new, and the specification stays as
# short as it was. 12 steps; a rule more for each update would be over 400 characters.
foreach(_from "0" "1")
	math(EXPR _still_0 "${_from} + 1")
	math(EXPR _then_1 "${_from} + 2")
	set(_given_again "")
	foreach(_n RANGE 1 11)
		string(APPEND _given_again "G ([t > ${_from}] -> o5[t]:bv[1] = 1)\\n")
	endforeach()
	add_multiline_repl_test(revision_pointwise-rule_given_at_each_step_after_${_from}
		"o5\\[${_still_0}\\] *:= 0.*o5\\[${_then_1}\\] *:= 1.*o5\\[11\\] *:= 1"
		STDIN "run 12 steps ${_by_rules_run} && G (o5[t]:bv[1] = 0)\\n${_given_again}F\\nq\\nq\\n"
		FAIL_REGEX "\\([3-9][0-9][0-9]+ chars\\)|${_by_rules_bad}" REQUIRES bv)
endforeach()

# An exception for one step, a rule that agrees with it, and the next rule: what the
# exception leaves in the specification is a statement about steps that are over, and the
# last rule holds from its first step on.
add_multiline_repl_test(revision_pointwise-rule_after_an_exception_of_one_step
	"o8\\[2\\] *:= 0.*o8\\[3\\] *:= 1.*o8\\[4\\] *:= 1.*o8\\[5\\] *:= 1"
	STDIN "run 6 steps G (u[t]:tau = i0[t]:tau) && G (o8[t]:sbf = 1)\\no8[1]:sbf = 0\\nG (o8[t]:sbf = 0)\\nG (o8[t]:sbf = 1)\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "Error")

# The last rule asks nothing of its first step, 3: the rule before it still gives the
# opposite of the 0 of step 2 there.
add_multiline_repl_test(revision_pointwise-rule_before_plays_the_step_left_out
	"o1\\[2\\] *:= 0.*o1\\[3\\] *:= 1.*o1\\[4\\] *:= 0.*o1\\[5\\] *:= 0.*o1\\[6\\] *:= 0"
	STDIN "run 7 steps G (u[t]:tau = i0[t]:tau) && G ([t > 0] -> o1[t]:bv[1] = o1[t-1]:bv[1]')\\nG (o1[t]:bv[1] = o1[t-1]:bv[1])\\nG ([t > 0] -> o1[t]:bv[1] = o1[t-1]:bv[1]')\\nG ([t > 0] -> o1[t]:bv[1] = 0)\\nF\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "Error" REQUIRES bv)

# Three steps later, once: the update counts in an output of its own and names that count
# in its other rule. The values of the counter are not looked at one by one.
foreach(_bits 4 32)
	add_multiline_repl_test(revision_pointwise-update_that_counts_in_${_bits}_bits
		"o5\\[1\\] *:= 1.*o5\\[2\\] *:= 1.*o5\\[3\\] *:= 1.*o5\\[4\\] *:= 0.*o5\\[5\\] *:= 1"
		STDIN "run 6 steps G (u[t]:tau = i0[t]:tau) && G (o5[t]:bv[1] = 1)\\nG ([t = 0] -> o3[t]:bv[${_bits}] = { 0 }) && G ([t > 0] -> o3[t]:bv[${_bits}] = o3[t-1]:bv[${_bits}] + { 1 }) && G (o3[t]:bv[${_bits}] = { 3 } -> o5[t]:bv[1] = 0)\\nF\\nF\\nF\\nF\\nF\\nq\\nq\\n"
		FAIL_REGEX "Error|out of memory" REQUIRES bv)
endforeach()

# Updates that leave the output a choice. The running rule o1 = i2 stays wherever it is
# allowed. i2 = 1 0 2 3 0: at step 1 the rule asks 0 and gives way to o1 != 0, at step 4 the
# second update forbids 1 as well.
add_multiline_repl_test(revision_pointwise-choice_keeps_the_rule_where_it_can
	"o1\\[0\\] *:= (\\{ )?1.*o1\\[1\\] *:= (\\{ )?[1-3].*o1\\[2\\] *:= (\\{ )?2.*o1\\[3\\] *:= (\\{ )?3.*o1\\[4\\] *:= (\\{ )?[23]"
	STDIN "run 5 steps ${_by_rules_run} && G (o1[t]:bv[2] = i2[t]:bv[2])\\nG (o1[t]:bv[2] != 0)\\n1\\nG (i2[t]:bv[2] = 0 -> o1[t]:bv[2] != {1}:bv[2])\\n0\\nF\\n2\\nF\\n3\\nF\\n0\\nq\\nq\\n"
	FAIL_REGEX "${_by_rules_bad}" REQUIRES bv)

# The revised specification of such an update is printed as definitions that speak of each
# other, and reads back: the same program plays the same.
add_multiline_repl_test(revision_pointwise-choice_is_printed_as_definitions
	"r1\\(o1:bv\\[2\\]\\) := .*r2\\(o1:bv\\[2\\]\\) := r1\\(o1\\) && .*i2\\[t\\].* \\|\\| !\\(ex y1:bv\\[2\\] \\(r1\\(y1\\).*always r2\\(o1\\[t\\]"
	STDIN "run 2 steps ${_by_rules_run} && G (o1[t]:bv[2] = i2[t]:bv[2])\\nG (o1[t]:bv[2] != 0)\\n1\\n1\\n0\\nq\\nq\\n"
	FAIL_REGEX "${_by_rules_bad}" REQUIRES bv)
add_multiline_repl_test(revision_pointwise-definitions_of_a_choice_read_back
	"o1\\[0\\] *:= (\\{ )?1.*o1\\[1\\] *:= (\\{ )?[1-3].*o1\\[2\\] *:= (\\{ )?2"
	STDIN "run 3 steps r1(o1:bv[2]) := (o1:bv[2] != 0). r2(o1:bv[2]) := r1(o1) && ((o1:bv[2] = i2[t]:bv[2]) || !(ex y1:bv[2] (r1(y1) && (y1:bv[2] = i2[t]:bv[2])))). always r2(o1[t]:bv[2])\\n1\\n0\\n2\\nq\\nq\\n"
	FAIL_REGEX "${_by_rules_bad}" REQUIRES bv)

# As few outputs as possible change. After the first two updates only o1 = 0, o4 = 1 is left;
# o1 = 1 contradicts it, and o4, of which it does not speak, keeps its 1.
add_multiline_repl_test(revision_pointwise-choice_of_two_outputs_changes_one
	"o1\\[2\\] *:= 0.*o4\\[2\\] *:= 1.*o1\\[3\\] *:= 1.*o4\\[3\\] *:= 1"
	STDIN "run 4 steps ${_by_rules_run} && G (o1[t]:bv[1] & o4[t]:bv[1] = 0)\\nF\\nG (o4[t]:bv[1] = 1)\\nG (o1[t]:bv[1] = 1)\\nF\\nq\\nq\\n"
	FAIL_REGEX "${_by_rules_bad}" REQUIRES bv)

# An update that gives both outputs a value ends the choice, and one that contradicts
# only one of them later leaves the other.
add_multiline_repl_test(revision_pointwise-choice_that_is_settled
	"o1\\[1\\] *:= 1.*o4\\[1\\] *:= 1.*o1\\[2\\] *:= 0.*o4\\[2\\] *:= 1"
	STDIN "run 3 steps ${_by_rules_run} && G (o1[t]:bv[1] & o4[t]:bv[1] = 0)\\nG (o1[t]:bv[1] = 1 && o4[t]:bv[1] = 1)\\nG (o1[t]:bv[1] = 0)\\nF\\nq\\nq\\n"
	FAIL_REGEX "${_by_rules_bad}" REQUIRES bv)

# A choice that reads the last input asks nothing at the first step.
add_multiline_repl_test(revision_pointwise-choice_that_looks_back
	"o1\\[2\\] *:= (\\{ )?[1-3].*o1\\[3\\] *:= (\\{ )?0.*o1\\[4\\] *:= (\\{ )?[1-3]"
	STDIN "run 5 steps ${_by_rules_run} && G (o1[t]:bv[2] = 0) && G (o6[t]:bv[1] = i2[t]:bv[1])\\nG ([t > 0] -> (i2[t-1]:bv[1] = 1 -> o1[t]:bv[2] != 0))\\n1\\nF\\n1\\nF\\n0\\nF\\n1\\nF\\n0\\nq\\nq\\n"
	FAIL_REGEX "${_by_rules_bad}" REQUIRES bv)

# 40 updates about one output that each leave it two values: the specification grows by
# two lines an update. At step 40 i2 is 3, for which the third update asks 13 or 14.
set(_updates "run 41 steps ${_by_rules_run} && G (o5[t]:bv[8] = 0)\\nG (i2[t]:bv[8] = {1}:bv[8] -> (o5[t]:bv[8] = {11}:bv[8] || o5[t]:bv[8] = {12}:bv[8]))\\n")
foreach(_n RANGE 2 40)
	math(EXPR _value "${_n} + 10")
	math(EXPR _next "${_n} + 11")
	string(APPEND _updates "G (i2[t]:bv[8] = {${_n}}:bv[8] -> (o5[t]:bv[8] = {${_value}}:bv[8] || o5[t]:bv[8] = {${_next}}:bv[8]))\\n1\\n")
endforeach()
add_multiline_repl_test(revision_pointwise-forty_choices_in_a_row
	"o5\\[39\\] *:= (\\{ )?1[12].*o5\\[40\\] *:= (\\{ )?1[34]"
	STDIN "${_updates}F\\n3\\nq\\nq\\n"
	FAIL_REGEX "\\([0-9][0-9][0-9][0-9][0-9]+ chars\\)|${_by_rules_bad}" REQUIRES bv)

# An exception for one step of a counter that starts at a fixed value: the counter goes on
# from it. The exception that reads takes the input of the step before.
add_multiline_repl_test(revision_pointwise-exception_of_a_counter
	"o1\\[1\\] *:= (\\{ )?1.*o1\\[2\\] *:= (\\{ )?2.*o1\\[3\\] *:= (\\{ )?7.*o1\\[4\\] *:= (\\{ )?8.*o1\\[5\\] *:= (\\{ )?9"
	STDIN "run 6 steps ${_by_rules_run} && G ([t > 0] -> o1[t]:bv[4] = o1[t-1]:bv[4] + {1}:bv[4]) && o1[0]:bv[4] = {0}:bv[4]\\no1[2]:bv[4] = {7}:bv[4]\\nF\\nF\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "${_by_rules_bad}" REQUIRES bv)
add_multiline_repl_test(revision_pointwise-exception_that_reads
	"o1\\[2\\] *:= (\\{ )?7.*o1\\[3\\] *:= (\\{ )?7.*o1\\[4\\] *:= (\\{ )?9"
	STDIN "run 5 steps ${_by_rules_run} && G (o1[t]:bv[4] = i2[t]:bv[4])\\no1[2]:bv[4] = i2[1]:bv[4]\\n5\\nF\\n6\\nF\\n7\\nF\\n8\\nF\\n9\\nq\\nq\\n"
	FAIL_REGEX "${_by_rules_bad}" REQUIRES bv)

# 20 exceptions of one counter, one at every other step: step 2n+1 has the value 100+n, and the
# step after it one more.
set(_exceptions "run 41 steps ${_by_rules_run} && G ([t > 0] -> o1[t]:bv[8] = o1[t-1]:bv[8] + {1}:bv[8]) && o1[0]:bv[8] = {0}:bv[8]\\n")
foreach(_n RANGE 0 19)
	math(EXPR _value "${_n} + 100")
	string(APPEND _exceptions "o1[0]:bv[8] = {${_value}}:bv[8]\\nF\\n")
endforeach()
add_multiline_repl_test(revision_pointwise-twenty_exceptions_in_a_row
	"o1\\[1\\] *:= (\\{ )?100.*o1\\[2\\] *:= (\\{ )?101.*o1\\[39\\] *:= (\\{ )?119.*o1\\[40\\] *:= (\\{ )?120"
	STDIN "${_exceptions}F\\nq\\nq\\n"
	FAIL_REGEX "${_by_rules_bad}" REQUIRES bv)

# Whether the update can hold with o1 = 0 is settled two steps before, by the free o2: o2 = 0
# keeps both.
add_multiline_repl_test(revision_pointwise-choice_after_a_choice_keeps_the_rule
	"o1\\[2\\] *:= (\\{ )?0.*o1\\[3\\] *:= (\\{ )?0.*o1\\[4\\] *:= (\\{ )?0.*o1\\[5\\] *:= (\\{ )?0"
	STDIN "run 6 steps ${_by_rules_run}\\nG (i2[t]:bv[1] = 1 -> o2[t]:bv[1] = 1) && G ([t > 0] -> o3[t]:bv[1] = o2[t-1]:bv[1]) && G (o1[t]:bv[2] = 0)\\nG ([t > 0] -> (o3[t-1]:bv[1] = 1 -> o1[t]:bv[2] != 0))\\n0\\nF\\n0\\nF\\n0\\nF\\n0\\nF\\n0\\nq\\nq\\n"
	FAIL_REGEX "${_by_rules_bad}" REQUIRES bv)

# The same choice given again at every step, each time from the step after on, says nothing
# new: two definitions stay two.
add_multiline_repl_test(revision_pointwise-choice_given_at_each_step
	"o1\\[1\\] *:= (\\{ )?0.*o1\\[2\\] *:= (\\{ )?[1-3].*o1\\[4\\] *:= (\\{ )?[1-3]"
	STDIN "run 5 steps ${_by_rules_run} && G (o1[t]:bv[2] = 0)\\nG ([t > 0] -> o1[t]:bv[2] != 0)\\nG ([t > 0] -> o1[t]:bv[2] != 0)\\nG ([t > 0] -> o1[t]:bv[2] != 0)\\nG ([t > 0] -> o1[t]:bv[2] != 0)\\nF\\nq\\nq\\n"
	FAIL_REGEX "r3\\(" REQUIRES bv)

# Two outputs that are never 1 together: o1 where i2 asks, else o2 where i3 asks. In two
# wordings. An update that gives o2 the steps where both ask leaves o1, of which it does not
# speak, as it was, and o2 has its rule at the other steps.
set(_never_both_1 "G (!(o1[t]:bv[1] = 1 && o2[t]:bv[1] = 1)) && G (i2[t]:bv[1] = 0 -> o1[t]:bv[1] = 0) && G (i3[t]:bv[1] = 0 -> o2[t]:bv[1] = 0) && G ((i2[t]:bv[1] = 1 || i3[t]:bv[1] = 1) -> (o1[t]:bv[1] = 1 || o2[t]:bv[1] = 1)) && G ((i2[t]:bv[1] = 1 && i3[t]:bv[1] = 1) -> o1[t]:bv[1] = 1)")
set(_never_both_2 "G (o1[t]:bv[1] = 1 && o2[t]:bv[1] = 0 && i2[t]:bv[1] = 1 || o1[t]:bv[1] = 0 && o2[t]:bv[1] = 1 && i2[t]:bv[1] = 0 && i3[t]:bv[1] = 1 || o1[t]:bv[1] = 0 && o2[t]:bv[1] = 0 && i2[t]:bv[1] = 0 && i3[t]:bv[1] = 0)")
foreach(_way 1 2)
	add_multiline_repl_test(revision_pointwise-update_of_one_of_two_bound_outputs_${_way}
		"o1\\[1\\] *:= (\\{ )?1.*o2\\[1\\] *:= (\\{ )?1.*o1\\[2\\] *:= (\\{ )?0.*o2\\[2\\] *:= (\\{ )?1.*o1\\[3\\] *:= (\\{ )?1.*o2\\[3\\] *:= (\\{ )?0"
		STDIN "run 4 steps ${_by_rules_run} && ${_never_both_${_way}}\\nG ((i2[t]:bv[1] = 1 && i3[t]:bv[1] = 1) -> o2[t]:bv[1] = 1)\\n1\\n1\\nF\\n1\\n1\\nF\\n0\\n1\\nF\\n1\\n0\\nq\\nq\\n"
		FAIL_REGEX "${_by_rules_bad}" REQUIRES bv)
endforeach()

# Two bound outputs, and some of the statements read two steps back, from the step on where
# there are two: at step 1 the others still ask o2 = 1 where i3 asks and i2 does not.
add_multiline_repl_test(revision_pointwise-bound_outputs_before_the_lookback
	"o1\\[1\\] *:= (\\{ )?0.*o2\\[1\\] *:= (\\{ )?1.*o1\\[2\\] *:= (\\{ )?0.*o2\\[2\\] *:= (\\{ )?0.*o1\\[3\\] *:= (\\{ )?1.*o2\\[3\\] *:= (\\{ )?0"
	STDIN "run 4 steps ${_by_rules_run} && G (o7[t]:bv[1] = i4[t]:bv[1])\\nG (!(o1[t]:bv[1] = 1 && o2[t]:bv[1] = 1)) && G (i2[t]:bv[1] = 0 -> o1[t]:bv[1] = 0) && G ((i2[t]:bv[1] = 1 || i3[t]:bv[1] = 1) -> (o1[t]:bv[1] = 1 || o2[t]:bv[1] = 1)) && G ((i2[t]:bv[1] = 1 && i3[t]:bv[1] = 1) -> o1[t]:bv[1] = 1) && G ([t > 0] -> (i3[t]:bv[1] = 0 && i4[t-2]:bv[1] = 0) -> o2[t]:bv[1] = 0) && G ([t > 0] -> i4[t-2]:bv[1] = 1 -> (o1[t]:bv[1] = 1 || o2[t]:bv[1] = 1)) && G ([t > 0] -> (i2[t]:bv[1] = 1 && i4[t-2]:bv[1] = 1) -> o1[t]:bv[1] = 1)\\n0\\nF\\n0\\n1\\n0\\nF\\n0\\n0\\n0\\nF\\n1\\n0\\n0\\nq\\nq\\n"
	FAIL_REGEX "${_by_rules_bad}" REQUIRES bv)

# A rule is played at each step where it fits the update, also when it cannot for ever: the
# count goes on to 4, and only the 5 the update forbids is another value.
foreach(_width 3 32)
	add_multiline_repl_test(revision_pointwise-count_beside_a_value_left_out_${_width}
		"o1\\[2\\] *:= 2.*o1\\[3\\] *:= 3.*o1\\[4\\] *:= 4.*o1\\[5\\] *:= [{0-9]"
		STDIN "i0:tau := in console\\nrun 6 steps G (u[t]:tau = i0[t]:tau) && o1[0]:bv[${_width}] = 0 && G ([t > 0] -> o1[t]:bv[${_width}] = o1[t-1]:bv[${_width}] + {1}:bv[${_width}])\\nF\\nG (o1[t]:bv[${_width}] != {5}:bv[${_width}])\\nF\\nF\\nF\\nF\\nq\\nq\\n"
		FAIL_REGEX "${_by_rules_bad}|o1\\[5\\] *:= (\\{ )?5( |\n)" REQUIRES bv)
endforeach()

# A value of an earlier step is an argument of the definitions printed, which read back.
add_multiline_repl_test(revision_pointwise-definitions_that_look_back
	"r1\\(o1:bv\\[2\\], p1:bv\\[2\\]\\) := .*always r2\\(o1\\[t\\]:bv\\[2\\], i2\\[t-1\\]:bv\\[2\\]\\)"
	STDIN "i0:tau := in console\\nrun 3 steps G (u[t]:tau = i0[t]:tau) && G ([t > 0] -> o1[t]:bv[2] = i2[t-1]:bv[2])\\nF\\n1\\nG (o1[t]:bv[2] != 0)\\n1\\nF\\n1\\nq\\nq\\n"
	FAIL_REGEX "${_by_rules_bad}" REQUIRES bv)
add_multiline_repl_test(revision_pointwise-definitions_beside_a_counter
	"r1\\(o1:bv\\[2\\], p1:bv\\[2\\]\\) := .*always r2\\(o1\\[t\\]:bv\\[2\\], i2\\[t\\]:bv\\[2\\]\\)"
	STDIN "i0:tau := in console\\nrun 2 steps G (u[t]:tau = i0[t]:tau) && G (o1[t]:bv[2] = i2[t]:bv[2]) && G ([t > 0] -> o3[t]:bv[2] = o3[t-1]:bv[2] + {1}:bv[2])\\nG (o1[t]:bv[2] != 0)\\n1\\nF\\n1\\nq\\nq\\n"
	FAIL_REGEX "${_by_rules_bad}" REQUIRES bv)
add_multiline_repl_test(revision_pointwise-definitions_with_arguments_read_back
	"o1\\[1\\] *:= (\\{ )?1.*o1\\[2\\] *:= (\\{ )?[1-3].*o1\\[3\\] *:= 2"
	STDIN "run 4 steps r1(o1:bv[2], p1:bv[2]) := (o1:bv[2] = p1:bv[2]). r2(o1:bv[2], p1:bv[2]) := (o1:bv[2] != 0) && (r1(o1, p1) || !(ex y1:bv[2] (r1(y1, p1) && (y1:bv[2] != 0)))). always ([t > 0] -> r2(o1[t]:bv[2], i2[t-1]:bv[2]))\\n{1}\\n0\\n2\\n{1}\\nq\\nq\\n"
	FAIL_REGEX "${_by_rules_bad}" REQUIRES bv)

# A program can keep the rule and the update for good: it plays 3 at each step. A 1 would make
# the rule ask for the 2 the update forbids.
add_multiline_repl_test(revision_pointwise-choice_that_can_keep_its_rule
	"o1\\[1\\] *:= 3.*o1\\[2\\] *:= 3.*o1\\[3\\] *:= 3"
	STDIN "i0:tau := in console\\nrun 4 steps G (u[t]:tau = i0[t]:tau) && G ([t > 0] -> (o1[t-1]:bv[2] = {1}:bv[2] -> o1[t]:bv[2] = {2}:bv[2]))\\nG (o1[t]:bv[2] != 0 && o1[t]:bv[2] != {2}:bv[2])\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "${_by_rules_bad}" REQUIRES bv)

# What an update does not speak of stays as it is, whatever reads it or is read by it.
# only_the_reader: o1 follows o2 and is then 0; o2 stays 1.
# equal_to_its_opposite: o3 is the opposite of o2, which alternates. The update asks o2 = 0. At
#   steps 2 and 3 the rules say o2 = 1, o3 = 0, and one output changes: o3 stays 0.
# one_of_two_gives_way: at step 4 the three rules cannot all hold, and o2 or o3 changes. At
#   step 5 they ask o2 = 1.
# rule_before_a_new_output: o2 keeps its 1 after an update of o1 only.
set(_stays_u "i0:tau := in console\\nrun")
set(_stays_g "G (u[t]:tau = i0[t]:tau) &&")
add_multiline_repl_test(revision_pointwise-stays_only_the_reader
	"o2\\[0\\] := 1.*o2\\[1\\] := 1.*o2\\[2\\] := 1.*o2\\[3\\] := 1.*o2\\[4\\] := 1"
	STDIN "${_stays_u} 5 steps ${_stays_g} G (o2[t]:bv[1] = 1)\\nG ([t > 0] -> o1[t]:bv[1] = o2[t-1]:bv[1])\\nG (o1[t]:bv[1] = 0)\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "${_by_rules_bad}" REQUIRES bv)
add_multiline_repl_test(revision_pointwise-stays_equal_to_its_opposite
	"o3\\[0\\] := 0.*o3\\[1\\] := 1.*o3\\[2\\] := 0.*o3\\[3\\] := 0"
	STDIN "${_stays_u} 4 steps ${_stays_g} o2[0]:bv[1] = 1 && G ([t > 0] -> o2[t]:bv[1] = o2[t-1]:bv[1]') && G (o3[t]:bv[1] = o2[t]:bv[1]')\\nG (o2[t]:bv[1] = 0)\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "${_by_rules_bad}" REQUIRES bv)
add_multiline_repl_test(revision_pointwise-stays_one_of_two_gives_way
	"o2\\[1\\] := 0.*o2\\[2\\] := 1.*o2\\[3\\] := 1.*o2\\[5\\] := 1"
	STDIN "${_stays_u} 7 steps ${_stays_g} G (o3[t]:bv[1] = i1[t]:bv[1]) && G (o2[t]:bv[1] = 0)\\nF\\n0\\nG (o2[t]:bv[1] = 1 || i1[t-1]:bv[1] = 0)\\n1\\nG (o3[t]:bv[1] = 0 || o2[t]:bv[1] = 1)\\n1\\nF\\n0\\nF\\n1\\nF\\n0\\nF\\n0\\nq\\nq\\n"
	FAIL_REGEX "${_by_rules_bad}" REQUIRES bv)
add_multiline_repl_test(revision_pointwise-stays_after_an_exception
	"o2\\[1\\] := 1.*o2\\[2\\] := 1.*o2\\[3\\] := 1.*o2\\[4\\] := 1.*o2\\[5\\] := 1"
	STDIN "${_stays_u} 6 steps ${_stays_g} G ([t > 0] -> o2[t]:sbf = i1[t-1]:sbf)\\nG (o2[t]:sbf = i1[t]:sbf)\\n1\\no2[1]:sbf = 1\\n1\\nG ([t > 0] -> o5[t]:sbf = 1)\\n1\\nF\\n1\\nF\\n1\\nF\\n1\\nq\\nq\\n"
	FAIL_REGEX "${_by_rules_bad}" REQUIRES bv)
add_multiline_repl_test(revision_pointwise-stays_rule_before_a_new_output
	"o2\\[1\\] := 1.*o2\\[2\\] := 1.*o2\\[3\\] := 1.*o2\\[4\\] := 1.*o2\\[5\\] := 1"
	STDIN "${_stays_u} 6 steps ${_stays_g} o2[0]:bv[1] = 1 && G ([t > 0] -> o8[t]:bv[1] = i1[t]:bv[1]) && G (o2[t]:bv[1] = o8[t]:bv[1])\\nG (o2[t]:bv[1] = o2[t-1]:bv[1])\\no2[1]:bv[1] = 1\\n1\\nG ([t > 0] -> o1[t]:bv[1] = 1)\\n1\\nF\\n1\\nF\\n1\\nF\\n1\\nq\\nq\\n"
	FAIL_REGEX "${_by_rules_bad}" REQUIRES bv)

# `preview` at a prompt tells what an update would break. The step it is asked at reads i2
# too, which is asked for first and once. The run then goes on as if nothing was asked.
add_multiline_repl_test(revision_pointwise-preview_at_a_prompt
	"The update would be taken.*No longer holds as a whole:.*o1\\[t\\]:bv\\[1\\] = 0.*where i1\\[t\\]:bv\\[1\\].*Every other statement stays.*o1\\[0\\] := 0.*o2\\[0\\] := 1.*says this already.*o2\\[1\\] := 0.*would be refused: unsat.*o1\\[2\\] := 0.*o2\\[2\\] := 1"
	STDIN "${_stays_u} 3 steps ${_stays_g} G (o1[t]:bv[1] = 0) && G (o2[t]:bv[1] = i2[t]:bv[1])\\npreview G (i1[t]:bv[1] = 1 -> o1[t]:bv[1] = 1)\\n1\\nF\\npreview G (o2[t]:bv[1] = i2[t]:bv[1])\\n0\\nF\\npreview G (o1[t]:bv[1] = 0 && o1[t]:bv[1] = 1)\\n1\\nF\\nq\\nq\\n"
	FAIL_REGEX "Updated specification" REQUIRES bv)

# The other prompts come first by name here, and i0 has its value when the preview at i1 is asked.
# A value that cannot be read ends the question, and the step asks for it again.
add_multiline_repl_test(revision_pointwise-preview_after_another_prompt
	"The update would be taken.*o2\\[0\\] := 1.*rror.*i2\\[1\\] : bv\\[1\\] := .*o3\\[1\\] := 0"
	STDIN "i1:tau := in console\\nrun 2 steps G (u[t]:tau = i1[t]:tau) && G (o1[t]:bv[1] = 0) && G (o2[t]:bv[1] = i0[t]:bv[1] && o3[t]:bv[1] = i2[t]:bv[1])\\n1\\npreview G (o1[t]:bv[1] = 1)\\n0\\nF\\n1\\npreview G (o1[t]:bv[1] = 1)\\nabc\\nF\\n0\\nq\\nq\\n"
	FAIL_REGEX "Updated specification" REQUIRES bv)

# Two updates that take turns: one said again takes the place of the older one, so the
# specification printed stays as long as after the first two.
set(_not_1 "G (o1[t]:bv[2] != {1}:bv[2])")
set(_not_2 "G (o1[t]:bv[2] != {2}:bv[2])")
add_multiline_repl_test(revision_pointwise-choices_that_take_turns
	"r3\\(.*o1\\[8\\] *:= 0"
	STDIN "i0:tau := in console\\nrun 9 steps G (u[t]:tau = i0[t]:tau) && G (o1[t]:bv[2] = i2[t]:bv[2])\\n${_not_1}\\n0\\n${_not_2}\\n0\\n${_not_1}\\n0\\n${_not_2}\\n0\\n${_not_1}\\n0\\n${_not_2}\\n0\\n${_not_1}\\n0\\n${_not_2}\\n0\\nF\\n0\\nq\\nq\\n"
	FAIL_REGEX "${_by_rules_bad}|r4\\(" REQUIRES bv)

# What gives way is asked about first: a program can keep "o1 is not 0" beside an update that
# makes o1 the o2 of the step before, by playing no 0 there, and one can keep "o1 is not the o3
# of the step before" beside o1 = i2 of the step before, as it knows i2 when it plays o3.
add_multiline_repl_test(revision_pointwise-choice_kept_by_what_an_equation_reads
	"o1\\[1\\] *:= (\\{ )?1.*o1\\[2\\] *:= (\\{ )?[1-3].*o1\\[3\\] *:= (\\{ )?[1-3]"
	STDIN "run 4 steps ${_by_rules_run} && G (o1[t]:bv[2] != 0) && G (i2[t]:bv[1] = 1 -> o2[t]:bv[2] = {1}:bv[2])\\nG (o1[t]:bv[2] = o2[t-1]:bv[2])\\n1\\nF\\n0\\nF\\n0\\nF\\n0\\nq\\nq\\n"
	FAIL_REGEX "o1\\[[0-9]\\] *:= (\\{ )?0|${_by_rules_bad}" REQUIRES bv)
add_multiline_repl_test(revision_pointwise-choice_kept_by_what_the_update_reads
	"o1\\[2\\] *:= (\\{ )?[1-3].*o1\\[3\\] *:= (\\{ )?1"
	STDIN "run 4 steps ${_by_rules_run} && G (o1[t]:bv[2] != 0) && G (i2[t]:bv[1] = 1 -> o2[t]:bv[2] = {1}:bv[2])\\nG ((i3[t]:bv[1] = 1 -> o1[t]:bv[2] = o2[t-1]:bv[2]) && (i3[t]:bv[1] != 1 -> o1[t]:bv[2] = {1}:bv[2]))\\n1\\nF\\n0\\n0\\nF\\n0\\n1\\nF\\n0\\n0\\nq\\nq\\n"
	FAIL_REGEX "o1\\[[0-9]\\] *:= (\\{ )?0|${_by_rules_bad}" REQUIRES bv)
add_multiline_repl_test(revision_pointwise-choice_kept_by_what_it_reads
	"o1\\[1\\] *:= (\\{ )?1.*o3\\[1\\] *:= (\\{ )?[1-3].*o1\\[2\\] *:= (\\{ )?0"
	STDIN "run 4 steps ${_by_rules_run} && G ([t > 0] -> o1[t]:bv[2] != o3[t-1]:bv[2]) && G (o4[t]:bv[2] = i2[t]:bv[2])\\nG (o1[t]:bv[2] = i2[t-1]:bv[2])\\n1\\nF\\n0\\nF\\n0\\nF\\n0\\nq\\nq\\n"
	FAIL_REGEX "${_by_rules_bad}" REQUIRES bv)

# A chain of outputs, each with two cases by the one before it at the same step: the update of
# the first does not write out every way through the chain.
set(_chain "o0[t]:bv[1] = i2[t]:bv[1]")
foreach(_k RANGE 0 18)
	math(EXPR _next "${_k} + 1")
	string(APPEND _chain " && (o${_k}[t]:bv[1] = 1 -> o${_next}[t]:bv[1] = i2[t]:bv[1]')"
		" && (o${_k}[t]:bv[1] = 0 -> o${_next}[t]:bv[1] = i2[t]:bv[1])")
endforeach()
add_multiline_repl_test(revision_pointwise-chain_of_outputs
	"o0\\[0\\] *:= 0.*o0\\[1\\] *:= 1.*o0\\[2\\] *:= 1"
	STDIN "run 3 steps ${_by_rules_run} && G (${_chain})\\nG (o0[t]:bv[1] = 1)\\n0\\nF\\n0\\nF\\n0\\nq\\nq\\n"
	FAIL_REGEX "${_by_rules_bad}" TIMEOUT 20 REQUIRES bv)

# 60 rules whose conditions are ranges, which exclude each other by what they mean and not as
# they are written: one question tells it, not one for each two of them.
set(_ranges "o1[t]:bv[16] = o1[t]:bv[16]")
foreach(_k RANGE 0 59)
	math(EXPR _low "10 * ${_k}")
	math(EXPR _high "${_low} + 10")
	string(APPEND _ranges " && (i2[t]:bv[16] >= {${_low}}:bv[16] && i2[t]:bv[16] < {${_high}}:bv[16]"
		" -> o1[t]:bv[16] = i3[t]:bv[16] + {${_k}}:bv[16])")
endforeach()
add_multiline_repl_test(revision_pointwise-ranges_as_conditions
	"o1\\[0\\] *:= 8.*o1\\[1\\] *:= 99.*o1\\[2\\] *:= 9"
	STDIN "run 3 steps ${_by_rules_run} && G (${_ranges})\\nG (i2[t]:bv[16] = {15}:bv[16] -> o1[t]:bv[16] = {99}:bv[16])\\n15\\n7\\nF\\n15\\n7\\nF\\n25\\n7\\nq\\nq\\n"
	FAIL_REGEX "${_by_rules_bad}" TIMEOUT 20 REQUIRES bv)

# The second update takes nothing from any rule, so whether a program keeps them all
# for good is no question, although an older rule of o1 has given way before. The third
# gives way about o1 alone: o2 keeps its rules, also where o1 = 0 does not fit.
add_multiline_repl_test(revision_pointwise-update_that_takes_nothing
	"o1\\[3\\] *:= 1.*o2\\[3\\] *:= 1.*o1\\[4\\] *:= 0.*o2\\[4\\] *:= 1.*o1\\[5\\] *:= 1.*o2\\[5\\] *:= 1"
	STDIN "run 6 steps ${_by_rules_run} && G (i2[t]:bv[1] = 1 -> o1[t]:bv[1] = 1) && G (i3[t]:bv[1] = 1 -> o2[t]:bv[1] = 1) && G (o3[t]:bv[1] = i2[t]:bv[1]) && G (o4[t]:bv[1] = i3[t]:bv[1])\\nG (o2[t-1]:bv[1] = 1 -> o1[t]:bv[1] = 0)\\n0\\n0\\nG ((i3[t]:bv[1] = 0 && i2[t]:bv[1] = 1) -> o2[t]:bv[1] = 1)\\n0\\n1\\nG (i3[t]:bv[1] = 1 -> o1[t]:bv[1] = 1)\\n0\\n1\\nF\\n0\\n1\\nF\\n1\\n0\\nF\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "${_by_rules_bad}" REQUIRES bv)

# A program that lets o2 be 1 at every step keeps both the new rule of o1 and the old one
# for good, so it runs. The next update ends that. Then each output has its newest rule
# that speaks: o2 is 1 again at step 6, though the old rule of o1 does not fit there.
# Until then no input can change anything, so none is asked for.
add_multiline_repl_test(revision_pointwise-kept_for_good_until_an_update_ends_it
	"o1\\[1\\] *:= 1.*o1\\[2\\] *:= 1.*o2\\[3\\] *:= 0.*o1\\[4\\] *:= 1.*o2\\[4\\] *:= 0.*o1\\[5\\] *:= 0.*o1\\[6\\] *:= 1.*o2\\[6\\] *:= 1"
	STDIN "run 7 steps ${_by_rules_run} && G ([t > 0] -> o1[t]:bv[1] = o2[t-1]:bv[1]) && G ((i2[t]:bv[1] = 1 && i3[t]:bv[1] = 0) -> o2[t]:bv[1] = 1)\\nG (i2[t]:bv[1] = 1 -> o1[t]:bv[1] = 1)\\n1\\n0\\nF\\nG (i3[t]:bv[1] = 1 -> o2[t]:bv[1] = 0)\\nF\\n0\\n1\\nF\\n1\\n1\\nF\\n0\\n1\\nF\\n1\\n0\\nq\\nq\\n"
	FAIL_REGEX "\\|\\| always|${_by_rules_bad}" REQUIRES bv)
# Two updates in a row that a program keeps for good, with one about another output
# between them: o2 is still 1 at every step, whatever i2 and i3 are. i2 can change nothing
# after the first update and is not asked for.
add_multiline_repl_test(revision_pointwise-kept_for_good_by_two_updates
	"o1\\[4\\] *:= 1.*o2\\[4\\] *:= 1.*o3\\[4\\] *:= 0.*o1\\[5\\] *:= 1.*o2\\[5\\] *:= 1.*o3\\[5\\] *:= 1"
	STDIN "run 6 steps ${_by_rules_run} && G ([t > 0] -> o1[t]:bv[1] = o2[t-1]:bv[1]) && G ((i2[t]:bv[1] = 1 && i3[t]:bv[1] = 0) -> o2[t]:bv[1] = 1) && G (o3[t]:bv[1] = 0)\\nG (i2[t]:bv[1] = 1 -> o1[t]:bv[1] = 1)\\n1\\n0\\nG (i3[t]:bv[1] = 1 -> o3[t]:bv[1] = 1)\\nG (i3[t]:bv[1] = 1 -> o1[t]:bv[1] = 1)\\n0\\nF\\n1\\nF\\n0\\nF\\n1\\nq\\nq\\n"
	FAIL_REGEX "o1\\[[1-5]\\] *:= 0|o2\\[[1-4]\\] *:= 0|\\|\\| always|${_by_rules_bad}" REQUIRES bv)

# To keep the value is not to be 3: the two agree after a 3 only. The update of step 0 is the
# newest rule after the exception, and keeps its 0.
foreach(_type "bv[2]" "sbf")
	set(_top "3")
	if(_type STREQUAL "sbf")
		set(_top "1")
	endif()
	string(REGEX REPLACE "[^a-z0-9]" "" _name "${_type}")
	add_multiline_repl_test(revision_pointwise-value_kept_after_an_exception_${_name}
		"o5\\[1\\] *:= ${_top}.*o5\\[2\\] *:= 0.*o5\\[3\\] *:= 0.*o5\\[4\\] *:= 0"
		STDIN "i0:tau := in console\\nrun 5 steps G (u[t]:tau = i0[t]:tau) && G (o5[t]:${_type} = 1)\\nG ([t > 0] -> o5[t]:${_type} = o5[t-1]:${_type})\\no5[0]:${_type} = 0\\nF\\nF\\nF\\nq\\nq\\n"
		FAIL_REGEX "${_by_rules_bad}" REQUIRES bv)
endforeach()

# With i1 = 0 the first update leaves o2 = 1 and o3 = 0. The next one says a rule of the
# program once more. One change is enough for it either way, but 0, 0 would give up the
# first update, which is newer than `o2 = i1` and can hold. In the last case the second
# update can be had by changing o1 alone, which would give up `o1 = o3`.
add_multiline_repl_test(revision_pointwise-older_update_stays_beside_a_rule_said_again
	"o2\\[2\\] := 1\n.*o2\\[3\\] := 1\n.*o3\\[3\\] := 1\n.*o2\\[4\\] := 1\n.*o3\\[4\\] := 1\n.*o2\\[5\\] := 1\n.*o3\\[5\\] := 1\n"
	STDIN "run 6 steps ${_u_takes} && G (o2[t]:bv[1] = i1[t]:bv[1]) && G (o3[t]:bv[1] = o2[t]:bv[1])\\nG (o2[t]:bv[1] = 1)\\n1\\nG (o3[t]:bv[1] = o2[t]:bv[1])\\n0\\nF\\n1\\nF\\n0\\nF\\n0\\nF\\n0\\nq\\nq\\n"
	FAIL_REGEX "o2\\[[1-5]\\] := 0|o3\\[[2-5]\\] := 0|no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
add_multiline_repl_test(revision_pointwise-older_update_stays_beside_a_smaller_change
	"o1\\[3\\] := (\\{ )?1.*o3\\[3\\] := (\\{ )?1"
	STDIN "run 4 steps ${_u_takes} && G (o3[t]:bv[2] = 0) && G (o2[t]:bv[2] = {1}:bv[2]) && G (o1[t]:bv[2] = o2[t]:bv[2]')\\nG (o1[t]:bv[2] = o3[t]:bv[2])\\nF\\nG (o1[t]:bv[2] = {1}:bv[2])\\nF\\nq\\nq\\n"
	FAIL_REGEX "o3\\[3\\] := (\\{ )?[023]|no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# The newest statement wins also where an update ties outputs that were apart until then:
# o2 = 0 is newer than o1 = 1. Said once more before the tie, o1 = 1 is the newer one.
add_multiline_repl_test(revision_pointwise-newer_wins_where_a_later_update_ties_outputs
	"o1\\[3\\] := 1\n.*o2\\[3\\] := 0\n.*o1\\[4\\] := 0\n.*o2\\[4\\] := 0\n.*o1\\[5\\] := 0\n.*o2\\[5\\] := 0\n"
	STDIN "run 6 steps ${_u_takes} && G (o1[t]:bv[1] = 0) && G (o2[t]:bv[1] = 0)\\nG (o1[t]:bv[1] = 1)\\nG (o2[t]:bv[1] = 1)\\nG (o2[t]:bv[1] = 0)\\nG (o1[t]:bv[1] = o2[t]:bv[1])\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
add_multiline_repl_test(revision_pointwise-said_again_is_newer_where_a_later_update_ties_outputs
	"o1\\[4\\] := 1\n.*o2\\[4\\] := 0\n.*o1\\[5\\] := 1\n.*o2\\[5\\] := 1\n"
	STDIN "run 6 steps ${_u_takes} && G (o1[t]:bv[1] = 0) && G (o2[t]:bv[1] = 0)\\nG (o1[t]:bv[1] = 1)\\nG (o2[t]:bv[1] = 1)\\nG (o2[t]:bv[1] = 0)\\nG (o1[t]:bv[1] = 1)\\nG (o1[t]:bv[1] = o2[t]:bv[1])\\nF\\nq\\nq\\n"
	FAIL_REGEX "not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# So it is where the statement that is said once more is one of the program, which no update
# has touched before, and where it comes with something that only the revision operator can
# take. Right is o1 = 1, the statement said last, with o3 = 0: so o2 gives way.
set(_with_alone "")
set(_with_a_goal " && F (o5[t]:bv[1] = 1)")
set(_with_an_unknown_step " && G ([t > 0] -> o7[t]:bv[1] = o8[t-1]:bv[1])")
foreach(_with IN ITEMS alone a_goal an_unknown_step)
	add_multiline_repl_test(revision_pointwise-first_rule_said_again_with_${_with}_is_newer
		"o1\\[4\\] := 1\n.*o2\\[4\\] := 1\n.*o1\\[5\\] := 1\n.*o2\\[5\\] := 1\n.*o1\\[6\\] := 1\n.*o2\\[6\\] := 1\n"
		STDIN "run 7 steps ${_u_takes} && G (o1[t]:bv[1] = 1) && G (o3[t]:bv[1] = 1)\\nG (o2[t]:bv[1] = 0)\\nG (o3[t]:bv[1] = 0)\\nG (o1[t]:bv[1] = 1)${_with_${_with}}\\nG (o1[t]:bv[1] = (o2[t]:bv[1] | o3[t]:bv[1]))\\nF\\nF\\nF\\nq\\nq\\n"
		FAIL_REGEX "o3\\[[2-6]\\] := 1|not supported|Error|Assertion|Aborted"
		REQUIRES bv)
endforeach()
# The same for a statement that leaves a choice: said again beside a change of o4, and as one
# clause of an older update. o3 = 0 is older than it both times, and gives way. It has taken
# the place of o3 = 1 for good, so any other value o1 can have is right.
add_multiline_repl_test(revision_pointwise-first_choice_said_again_is_newer
	"o1\\[3\\] := (\\{ )?[123].*o3\\[3\\] := (\\{ )?[123].*o1\\[4\\] := (\\{ )?[123].*o3\\[4\\] := (\\{ )?[123]"
	STDIN "run 5 steps ${_u_takes} && G (o1[t]:bv[2] != 0) && G (o3[t]:bv[2] = {1}:bv[2]) && G (o4[t]:bv[2] = 0)\\nG (o3[t]:bv[2] = 0)\\nG (o1[t]:bv[2] != 0) && G (o4[t]:bv[2] = {1}:bv[2])\\nG (o1[t]:bv[2] = o3[t]:bv[2])\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "o[13]\\[[34]\\] := 0|no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
add_multiline_repl_test(revision_pointwise-one_clause_said_again_is_newer
	"o1\\[4\\] := (\\{ )?[123].*o3\\[4\\] := (\\{ )?[123].*o1\\[5\\] := (\\{ )?[123].*o3\\[5\\] := (\\{ )?[123]"
	STDIN "run 6 steps ${_u_takes} && G (o3[t]:bv[2] = {1}:bv[2])\\nG (o1[t]:bv[2] != 0) && G (o1[t]:bv[2] != {2}:bv[2])\\nG (o3[t]:bv[2] = 0)\\nG (o1[t]:bv[2] != 0)\\nG (o1[t]:bv[2] = o3[t]:bv[2])\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "o[13]\\[[45]\\] := (0|(\\{ )?2)|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# The first update reads a step the run does not have, so the revision operator makes the part
# of o1. It stays as old as that update: o3 = 0 is newer than it.
add_multiline_repl_test(revision_pointwise-part_of_the_operator_is_as_old_as_its_update
	"o1\\[5\\] := 0\n.*o3\\[5\\] := 0\n.*o1\\[6\\] := 0\n.*o3\\[6\\] := 0\n"
	STDIN "run 7 steps ${_u_takes} && G (o3[t]:bv[1] = 1)\\nG ([t > 0] -> o1[t]:bv[1] = o2[t-1]:bv[1]')\\nG (o3[t]:bv[1] = 0)\\nG (o5[t]:bv[1] = 0)\\nG (o2[t]:bv[1] = 0)\\nG (o1[t]:bv[1] = o3[t]:bv[1])\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# What a run prints for two outputs and three statements, as a program: 1, 1 at every step.
add_multiline_repl_test(revision_pointwise-definitions_of_three_updates_read_back
	"o2\\[0\\] := 1\n.*o3\\[0\\] := 1\n.*o2\\[1\\] := 1\n.*o3\\[1\\] := 1\n"
	STDIN "run 2 steps r1(o2:bv[1], o3:bv[1]) := (o3:bv[1] = o2:bv[1]). r2(o2:bv[1], o3:bv[1]) := r1(o2, o3) && ((o2:bv[1] = 1) || !(ex y1:bv[1], y2:bv[1] (r1(y1, y2) && (y1:bv[1] = 1)))). u3(o2:bv[1], o3:bv[1]) := (o2:bv[1] = i1[t]:bv[1] && o3:bv[1] = i1[t]:bv[1]). r3(o2:bv[1], o3:bv[1]) := r2(o2, o3) && (ex x1:bv[1], x2:bv[1] (u3(x1, x2) && !(ex y1:bv[1], y2:bv[1], z1:bv[1], z2:bv[1] (r2(y1, y2) && u3(z1, z2) && (z1 = y1 || o2 != x1) && (z2 = y2 || o3 != x2) && (z1 = y1 && o2 != x1 || z2 = y2 && o3 != x2))))). always r3(o2[t]:bv[1], o3[t]:bv[1])\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "o[23]\\[[01]\\] := 0|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# The newest statement holds, and each older one as far as it can beside it: here an update,
# then one that ties its output to another, over rules that were said before both.
# a rule about the step before, and a tie said again after it
add_multiline_repl_test(revision_pointwise-older_statement_kept_beside_value_that_turns_every_step
	"o1\\[0\\] := [{]? ?0.*o2\\[0\\] := [{]? ?0.*o1\\[1\\] := [{]? ?0.*o2\\[1\\] := [{]? ?0.*o1\\[2\\] := [{]? ?1.*o2\\[2\\] := [{]? ?1.*o1\\[3\\] := [{]? ?0.*o2\\[3\\] := [{]? ?0.*o1\\[4\\] := [{]? ?1.*o2\\[4\\] := [{]? ?1.*o1\\[5\\] := [{]? ?0.*o2\\[5\\] := [{]? ?0"
	STDIN "run 6 steps ${_u_takes} && G (o2[t]:bv[1] = 0) && G (o1[t]:bv[1] = o2[t]:bv[1])\\nG ([t > 0] -> o1[t]:bv[1] = o1[t-1]:bv[1]')\\nG (o1[t]:bv[1] = o2[t]:bv[1])\\nF\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# the first rule reads the other output of the step before
add_multiline_repl_test(revision_pointwise-older_statement_kept_beside_value_of_an_input
	"o1\\[3\\] := (\\{ )?0.*o2\\[3\\] := (\\{ )?0.*o1\\[4\\] := (\\{ )?0.*o2\\[4\\] := (\\{ )?0"
	STDIN "run 5 steps ${_u_takes} && G ([t > 0] -> o1[t]:bv[1] = o2[t-1]:bv[1]') && G (o2[t]:bv[1] = o1[t]:bv[1])\\nF\\nG (o2[t]:bv[1] = i2[t]:bv[1]')\\nG (o2[t]:bv[1] = o1[t]:bv[1])\\n1\\nF\\n1\\nF\\n1\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# an update for one step, which the tie of the first update has to follow: 1 is all ones, 3
add_multiline_repl_test(revision_pointwise-older_statement_kept_beside_one_step_after_a_tie
	"o1\\[3\\] := (\\{ )?3.*o3\\[3\\] := (\\{ )?3"
	STDIN "run 6 steps ${_u_takes} && G ([t > 0] -> o3[t]:bv[2] = 0) && G (o2[t]:bv[2] = i2[t]:bv[2]') && G (o1[t]:bv[2] = o2[t]:bv[2]')\\nG (o1[t]:bv[2] = o3[t]:bv[2])\\n2\\nG ([t = 1] -> o1[t]:bv[2] = 1)\\n2\\nF\\n2\\nF\\n2\\nF\\n2\\nF\\n2\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# the tie of the program said again after its other rule was replaced
add_multiline_repl_test(revision_pointwise-older_statement_kept_beside_value_of_another_input
	"o2\\[0\\] := [{]? ?0.*o3\\[0\\] := [{]? ?0.*o2\\[1\\] := [{]? ?3.*o3\\[1\\] := [{]? ?3.*o2\\[2\\] := [{]? ?0.*o3\\[2\\] := [{]? ?0.*o2\\[3\\] := [{]? ?1.*o3\\[3\\] := [{]? ?1.*o2\\[4\\] := [{]? ?3.*o3\\[4\\] := [{]? ?3"
	STDIN "run 5 steps ${_u_takes} && G (o2[t]:bv[2] = i2[t]:bv[2]) && G (o3[t]:bv[2] = o2[t]:bv[2])\\nG (o2[t]:bv[2] = i1[t]:bv[2])\\n0\\nG (o3[t]:bv[2] = o2[t]:bv[2])\\n3\\n3\\nF\\n0\\n1\\nF\\n1\\n2\\nF\\n3\\n1\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# A newer update is not broken for the sake of an older rule: a step does not play what the older
# rule wants where the newer one then has no answer at the next step.
# the updates need o5 = 0 at every step: o5 = 1 would break the older one at the next step
add_multiline_repl_test(revision_pointwise-newer_not_broken_for_what_two_updates_need
	"o5\\[3\\] := 0.*o5\\[4\\] := 0.*o5\\[5\\] := 0.*o5\\[6\\] := 0.*o5\\[7\\] := 0"
	STDIN "run 8 steps ${_u_takes} && G (o5[t]:bv[1] = i2[t]:bv[1])\\nG (o7[t]:bv[1] = o5[t-1]:bv[1]) && G (o7[t]:bv[1] = 0 || i2[t]:bv[1] = 0)\\n0\\nG (o7[t]:bv[1] = 0)\\n0\\nF\\n0\\nF\\n1\\nF\\n1\\nF\\n1\\nF\\n1\\nF\\n1\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# the same with a third clause, which o6 has to meet as well
add_multiline_repl_test(revision_pointwise-newer_not_broken_for_what_two_updates_need_and_its_other_half
	"o5\\[3\\] := 0.*o6\\[3\\] := 1.*o5\\[4\\] := 0.*o6\\[4\\] := 1.*o5\\[5\\] := 0.*o6\\[5\\] := 1.*o5\\[6\\] := 0.*o6\\[6\\] := 1.*o5\\[7\\] := 0.*o6\\[7\\] := 1"
	STDIN "run 8 steps ${_u_takes} && G (o5[t]:bv[1] = i2[t]:bv[1])\\nG (o7[t]:bv[1] = o5[t-1]:bv[1]) && G (o7[t]:bv[1] = 0 || i2[t]:bv[1] = 0) && G (o7[t]:bv[1] = 1 || o6[t]:bv[1] = 1)\\n0\\nG (o7[t]:bv[1] = 0)\\n0\\nF\\n0\\nF\\n1\\nF\\n1\\nF\\n1\\nF\\n1\\nF\\n1\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# i8 = 1 breaks the older update; where it is 0 that update still needs o5 = 0
add_multiline_repl_test(revision_pointwise-newer_not_broken_for_what_an_update_needs_where_the_newer_one_does_not_speak
	"o5\\[3\\] := 0.*o5\\[4\\] := 0.*o5\\[5\\] := 0.*o5\\[6\\] := 0.*o5\\[7\\] := 0"
	STDIN "run 8 steps ${_u_takes} && G (o5[t]:bv[1] = i2[t]:bv[1]) && G (o8[t]:bv[1] = i8[t]:bv[1])\\nG (o7[t]:bv[1] = o5[t-1]:bv[1]) && G (o7[t]:bv[1] = 0 || i2[t]:bv[1] = 0)\\n0\\n0\\nG (i8[t]:bv[1] = 1 -> o7[t]:bv[1] = 1)\\n0\\n0\\nF\\n0\\n1\\nF\\n1\\n0\\nF\\n1\\n0\\nF\\n1\\n0\\nF\\n1\\n0\\nF\\n1\\n0\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# Neither update alone asks for o5 = 0, both together do. Beside each of them o5 = i2 has an
# answer at every step, so it stays, and where the two updates meet the older one gives way.
add_multiline_repl_test(revision_pointwise-older_kept_where_two_updates_meet_only_at_the_next_step
	"o5\\[3\\] := 1.*o5\\[4\\] := 1.*o5\\[5\\] := 1.*o5\\[6\\] := 1.*o5\\[7\\] := 1"
	STDIN "run 8 steps ${_u_takes} && G (o6[t]:bv[1] = i5[t]:bv[1]) && G (o5[t]:bv[1] = i2[t]:bv[1]) && G (o7[t]:bv[1] = i4[t]:bv[1])\\nG (o7[t]:bv[1] = (o5[t-1]:bv[1] & i2[t]:bv[1]) && (o6[t-1]:bv[1] = 0 || i2[t]:bv[1] = 0))\\n0\\n0\\n0\\nG (o7[t]:bv[1] = 0)\\n0\\n0\\n0\\nF\\n0\\n0\\n0\\nF\\n1\\n0\\n0\\nF\\n1\\n0\\n0\\nF\\n1\\n0\\n0\\nF\\n1\\n0\\n0\\nF\\n1\\n0\\n0\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# the same with a rule of the program that is asked at the step after the one it speaks of
add_multiline_repl_test(revision_pointwise-older_kept_where_two_updates_meet_beside_a_rule_about_two_steps
	"o5\\[3\\] := 1.*o5\\[4\\] := 1.*o5\\[5\\] := 1.*o5\\[6\\] := 1.*o5\\[7\\] := 1"
	STDIN "run 8 steps ${_u_takes} && G (i9[t]:bv[1] = 1 <-> (o5[t]:bv[1] = i2[t]:bv[1] && o7[t]:bv[1] = i4[t]:bv[1] && o8[t+1]:bv[1] = i2[t]:bv[1]))\\nG (o7[t]:bv[1] = (o5[t-1]:bv[1] & i2[t]:bv[1]))\\n0\\n0\\n1\\nG (o7[t]:bv[1] = 0)\\n0\\n0\\n1\\nF\\n0\\n0\\n1\\nF\\n1\\n0\\n1\\nF\\n1\\n0\\n1\\nF\\n1\\n0\\n1\\nF\\n1\\n0\\n1\\nF\\n1\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# the newest update has a goal, about an output of its own
add_multiline_repl_test(revision_pointwise-newer_not_broken_for_what_an_update_needs_beside_a_goal_of_another_output
	"o5\\[5\\] := 0"
	STDIN "run 9 steps ${_u_takes} && G (o5[t]:bv[1] = i2[t]:bv[1]) && G ([t = 2] -> o6[t]:bv[1] = 1)\\nG (o7[t]:bv[1] = o5[t-1]:bv[1]) && G (o7[t]:bv[1] = 0 || i2[t]:bv[1] = 0)\\n0\\nF\\n0\\nG (o6[t-1]:bv[1] = 1 -> o5[t]:bv[1] = 1) && F (o9[t]:bv[1] = 1)\\n0\\nF\\n1\\nF\\n0\\nF\\n1\\nF\\n1\\nF\\n1\\nF\\n1\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# o2 = 1 at step 5 would have o1 = 1 at step 6, which the first update forbids at step 7
add_multiline_repl_test(revision_pointwise-newer_not_broken_for_the_rule_the_program_began_with
	"o1\\[3\\] := 0.*o1\\[4\\] := 0.*o1\\[5\\] := 0.*o1\\[6\\] := 0.*o1\\[7\\] := 0.*o1\\[8\\] := 0"
	STDIN "run 9 steps ${_u_takes} && G ([t > 0] -> o2[t-1]:bv[1] = o1[t]:bv[1])\\nF\\nF\\nG ([t > 0] -> o1[t-1]:bv[1] = 0)\\nF\\nG ([t = 0] -> o2[t]:bv[1] = 1)\\nF\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# the rule says what the first update says and more, and gives way as a whole at step 3
add_multiline_repl_test(revision_pointwise-newer_not_broken_for_a_rule_that_says_more_than_the_update
	"o2\\[0\\] := 1.*o2\\[1\\] := 1.*o2\\[2\\] := 1.*o2\\[3\\] := 1.*o2\\[4\\] := 1.*o2\\[5\\] := 1"
	STDIN "run 6 steps ${_u_takes} && G ([t > 0] -> o2[t-1]:bv[1] = 1 && o2[t]:bv[1] = o3[t-1]:bv[1])\\nG (o2[t-1]:bv[1] = 1)\\nG ([t = 0] -> o3[t]:bv[1] = 0)\\nF\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)

# The program with o1 = 3 keeps the first two updates and the rule of o4 for good. The third
# update ends that, and takes nothing from `o1 != 0`: 1 is what is left for o1.
add_multiline_repl_test(revision_pointwise-kept_for_good_until_the_choice_is_taken
	"o1\\[2\\] := (\\{ )?3.*o1\\[3\\] := (\\{ )?1.*o4\\[3\\] := (\\{ )?3.*o1\\[4\\] := (\\{ )?1.*o4\\[4\\] := (\\{ )?1.*o1\\[5\\] := (\\{ )?1.*o4\\[5\\] := (\\{ )?1"
	STDIN "run 6 steps ${_u_takes} && G (o4[t]:bv[2] = {3}:bv[2])\\nG (o1[t]:bv[2] != 0)\\nG ([t > 0] -> o4[t]:bv[2] = o1[t-1]:bv[2])\\nG (o1[t]:bv[2] != {3}:bv[2] && o1[t]:bv[2] != {2}:bv[2])\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# A program that never plays 1 in o3 keeps both, though no rule but the old one of o1 names o3.
# An update of o3 ends that.
add_multiline_repl_test(revision_pointwise-kept_for_good_by_an_output_without_a_rule
	"o1\\[1\\] *:= 0.*o1\\[2\\] *:= 0.*o3\\[2\\] *:= 1.*o1\\[3\\] *:= 0.*o3\\[3\\] *:= 1"
	STDIN "run 4 steps ${_by_rules_run} && G ([t > 0] -> o1[t]:bv[1] = o3[t-1]:bv[1])\\nG (o1[t]:bv[1] = 0)\\nG (o3[t]:bv[1] = 1)\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "${_by_rules_bad}" REQUIRES bv)
# A rule update stays newer than an older update that brought a goal, when a later
# one with a goal ties their outputs.
add_multiline_repl_test(revision_pointwise-newer_not_broken_for_an_older_text_written_down_first
	"o1\\[3\\] := 1.*o3\\[3\\] := 1.*o1\\[4\\] := 1.*o3\\[4\\] := 1.*o1\\[5\\] := 1.*o3\\[5\\] := 1.*o1\\[6\\] := 1.*o3\\[6\\] := 1"
	STDIN "run 7 steps ${_u_takes} && G (o3[t]:bv[1] = 0)\\nG (o1[t]:bv[1] = 0) && F (o9[t]:bv[1] = 1)\\nG (o3[t]:bv[1] = 1)\\nG (o1[t]:bv[1] = o3[t]:bv[1]) && G ([t > 0] -> o4[t]:bv[1] = o1[t-1]:bv[1]) && F (o8[t]:bv[1] = 1)\\nF\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# the same with 0 and 1 changed for each other
add_multiline_repl_test(revision_pointwise-newer_not_broken_for_an_older_text_with_the_values_turned
	"o1\\[3\\] := 0.*o3\\[3\\] := 0.*o1\\[4\\] := 0.*o3\\[4\\] := 0.*o1\\[5\\] := 0.*o3\\[5\\] := 0.*o1\\[6\\] := 0.*o3\\[6\\] := 0"
	STDIN "run 7 steps ${_u_takes} && G (o3[t]:bv[1] = 1)\\nG (o1[t]:bv[1] = 1) && F (o9[t]:bv[1] = 1)\\nG (o3[t]:bv[1] = 0)\\nG (o1[t]:bv[1] = o3[t]:bv[1]) && G ([t > 0] -> o4[t]:bv[1] = o1[t-1]:bv[1]) && F (o8[t]:bv[1] = 1)\\nF\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# both outputs were set by updates, o3 last, and are tied at step 5
add_multiline_repl_test(revision_pointwise-newer_not_broken_for_the_other_of_two_rules
	"o1\\[5\\] := 0.*o3\\[5\\] := 0.*o1\\[6\\] := 0.*o3\\[6\\] := 0"
	STDIN "run 7 steps ${_u_takes} && G (o1[t]:bv[1] = 0) && G (o3[t]:bv[1] = 0)\\nG (o3[t]:bv[1] = 1)\\nG (o1[t]:bv[1] = 0) && G (o5[t]:bv[1] = 0)\\nG (o1[t]:bv[1] = 1)\\nG (o3[t]:bv[1] = 0)\\nG (o1[t]:bv[1] = o3[t]:bv[1]) && G ([t > 0] -> o4[t]:bv[1] = o1[t-1]:bv[1]) && F (o8[t]:bv[1] = 1)\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# the same with o1 last
add_multiline_repl_test(revision_pointwise-newer_not_broken_for_the_first_of_two_rules
	"o1\\[5\\] := 0.*o3\\[5\\] := 0.*o1\\[6\\] := 0.*o3\\[6\\] := 0"
	STDIN "run 7 steps ${_u_takes} && G (o1[t]:bv[1] = 0) && G (o3[t]:bv[1] = 0)\\nG (o1[t]:bv[1] = 1)\\nG (o5[t]:bv[1] = 0)\\nG (o3[t]:bv[1] = 1)\\nG (o1[t]:bv[1] = 0)\\nG (o1[t]:bv[1] = o3[t]:bv[1]) && G ([t > 0] -> o4[t]:bv[1] = o1[t-1]:bv[1]) && F (o8[t]:bv[1] = 1)\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# the third update says o1 = 0 again, so it is newer than o3 = 1
add_multiline_repl_test(revision_pointwise-newer_not_broken_for_a_text_older_than_what_was_said_again
	"o1\\[4\\] := 0.*o3\\[4\\] := 0.*o1\\[5\\] := 0.*o3\\[5\\] := 0.*o1\\[6\\] := 0.*o3\\[6\\] := 0"
	STDIN "run 7 steps ${_u_takes} && G (o3[t]:bv[1] = 0)\\nG (o1[t]:bv[1] = 0) && G (o2[t]:bv[1] = 0) && F (o9[t]:bv[1] = 1)\\nG (o3[t]:bv[1] = 1)\\nG (o1[t]:bv[1] = 0) && G (o5[t]:bv[1] = 1)\\nG (o1[t]:bv[1] = o3[t]:bv[1]) && G ([t > 0] -> o4[t]:bv[1] = o1[t-1]:bv[1]) && F (o8[t]:bv[1] = 1)\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# o5 = i2 and o6[t] = o5[t-1] have an answer at every step, and o7 = 0 is newer than o7[t] = o6[t-1]
add_multiline_repl_test(revision_pointwise-older_kept_where_three_updates_meet_only_at_later_steps
	"o5\\[4\\] := 1.*o6\\[4\\] := 0.*o7\\[4\\] := 0.*o5\\[5\\] := 1.*o6\\[5\\] := 1.*o7\\[5\\] := 0.*o5\\[6\\] := 1.*o6\\[6\\] := 1.*o7\\[6\\] := 0.*o5\\[7\\] := 1.*o6\\[7\\] := 1.*o7\\[7\\] := 0.*o5\\[8\\] := 1.*o6\\[8\\] := 1.*o7\\[8\\] := 0"
	STDIN "run 9 steps ${_u_takes} && G (o5[t]:bv[1] = i2[t]:bv[1])\\nG ([t > 0] -> o6[t]:bv[1] = o5[t-1]:bv[1]) && F (o9[t]:bv[1] = 1)\\n0\\nG ([t > 0] -> o7[t]:bv[1] = o6[t-1]:bv[1]) && F (o8[t]:bv[1] = 1)\\n0\\nG (o7[t]:bv[1] = 0)\\n0\\nF\\n0\\nF\\n1\\nF\\n1\\nF\\n1\\nF\\n1\\nF\\n1\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# Still, o5 = i2 gives way at step 6.
tau_repl_open(revision_pointwise-older_kept_where_three_updates_meet_only_at_later_steps)
# o6 = 0 is newer than o6[t] = o5[t-1], and says nothing of o5
add_multiline_repl_test(revision_pointwise-older_kept_where_the_newer_one_overrules_what_it_leads_to
	"o5\\[4\\] := 1.*o6\\[4\\] := 0.*o5\\[5\\] := 1.*o6\\[5\\] := 0.*o5\\[6\\] := 1.*o6\\[6\\] := 0.*o5\\[7\\] := 1.*o6\\[7\\] := 0.*o5\\[8\\] := 1.*o6\\[8\\] := 0"
	STDIN "run 9 steps ${_u_takes} && G (o5[t]:bv[1] = i2[t]:bv[1])\\nG ([t > 0] -> o6[t]:bv[1] = o5[t-1]:bv[1]) && F (o9[t]:bv[1] = 1)\\n0\\nG (o6[t]:bv[1] = 0)\\n0\\nF\\n0\\nF\\n0\\nF\\n1\\nF\\n1\\nF\\n1\\nF\\n1\\nF\\n1\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# The third update names one step only. The second has no answer beside it there where o2 = 1 at
# the step before, and gives way there. It takes nothing from the first one.
add_multiline_repl_test(revision_pointwise-older_kept_where_a_named_step_meets_an_update_later
	"o1\\[3\\] := 1.*o2\\[3\\] := 0.*o1\\[4\\] := 1.*o2\\[4\\] := 1.*o1\\[5\\] := 0.*o2\\[5\\] := 1.*o1\\[6\\] := 1.*o2\\[6\\] := 0.*o1\\[7\\] := 1.*o2\\[7\\] := 1"
	STDIN "run 8 steps ${_u_takes} && G (o2[t]:bv[1] = 0)\\nG ([t > 2] -> o2[t]:bv[1] = o1[t-1]:bv[1])\\nG ([t > 0] -> o1[t]:bv[1] = o2[t-1]:bv[1]')\\nF\\nG ([t = 2] -> o1[t]:bv[1] = 1)\\nF\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# What an update needs only because of a newer one is not its own need: with o1 = o2 one step
# later the first update would need o2 = 1 beside o3 = 0. The rule about o2 is older and stays.
add_multiline_repl_test(revision_pointwise-older_kept_where_an_update_needs_more_beside_a_newer_one
	"o1\\[2\\] := 1.*o2\\[2\\] := 0.*o3\\[2\\] := 0.*o1\\[3\\] := 0.*o2\\[3\\] := 0.*o3\\[3\\] := 0.*o1\\[4\\] := 0.*o2\\[4\\] := 0.*o3\\[4\\] := 0.*o1\\[5\\] := 0.*o2\\[5\\] := 0.*o3\\[5\\] := 0"
	STDIN "run 6 steps ${_u_takes} && G (o2[t]:bv[1] = i2[t]:bv[1]) && G (o3[t]:bv[1] = i3[t]:bv[1]) && G (o4[t]:bv[1] = i1[t]:bv[1])\\nG ([t > 0] -> o3[t-1]:bv[1] = 0 || i1[t]:bv[1] = 0) && G ([t > 0] -> o1[t]:bv[1] = o3[t-1]:bv[1]')\\n1\\n0\\n0\\nG ([t > 0] -> o1[t]:bv[1] = o2[t-1]:bv[1])\\n1\\n0\\n0\\nF\\n1\\n0\\n0\\nF\\n1\\n0\\n0\\nF\\n1\\n0\\n0\\nF\\n1\\n0\\n0\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# The second update asks for o1 = 1 at step 5, which breaks the first one at step 6. Step 4 can
# still go with both: o1 = 0 there is what the first one needs for step 5, and o1 = 1 is older.
add_multiline_repl_test(revision_pointwise-newer_not_broken_before_the_step_that_breaks_it
	"o1\\[0\\] := 1.*o1\\[1\\] := 0.*o1\\[2\\] := 0.*o1\\[3\\] := 0.*o1\\[4\\] := 0.*o1\\[5\\] := 1.*o1\\[6\\] := 0.*o1\\[7\\] := 0"
	STDIN "run 8 steps ${_u_takes} && G ([t > 0] -> o1[t-1]:bv[1] = 1) && G (o3[t]:bv[1] = i3[t]:bv[1]) && G (o4[t]:bv[1] = i1[t]:bv[1])\\nG ([t > 0] -> o1[t-1]:bv[1] = 0 || i1[t]:bv[1] = 0)\\n1\\n0\\nG ([t > 1] -> (o3[t-2]:bv[1] = 1 -> o1[t]:bv[1] = 1))\\n1\\n0\\nF\\n1\\n0\\nF\\n1\\n1\\nF\\n1\\n0\\nF\\n1\\n0\\nF\\n1\\n0\\nF\\n1\\n0\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# The same for the program itself: i2 can be 1 at the next step, so o3 = 0 is left where the
# update does not speak, and o1 = 1, although o3 = 1 is preferred.
add_multiline_repl_test(revision_pointwise-older_kept_with_what_the_program_needs_itself
	"o1\\[1\\] := 0.*o3\\[1\\] := 1.*o1\\[2\\] := 1.*o3\\[2\\] := 0.*o1\\[3\\] := 1.*o3\\[3\\] := 0.*o1\\[4\\] := 0.*o3\\[4\\] := 1.*o1\\[5\\] := 1.*o3\\[5\\] := 0"
	STDIN "run 6 steps ${_u_takes} && G (o1[t]:bv[1] = 1 || o3[t]:bv[1] = 1) && G ([t > 0] -> o3[t-1]:bv[1] = 0 || i2[t]:bv[1] = 0) && G (o2[t]:bv[1] = i2[t]:bv[1]) && G (o4[t]:bv[1] = i4[t]:bv[1])\\nG (i4[t]:bv[1] = 1 -> o1[t]:bv[1] = 0)\\n0\\n0\\nF\\n0\\n1\\nF\\n0\\n0\\nF\\n1\\n0\\nF\\n1\\n1\\nF\\n0\\n0\\nq\\nq\\n"
	ENV "TAU_OUTPUT_PREFER=o3=1"
	FAIL_REGEX "no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# What an update needs to go on by itself is a part of it: `o7 = 0 || i2 = 0` with o7 = o5 one
# step later asks for o5 = 0, since i2 can be 1. So o5 = 1 gives way, though it asks nothing of a
# later step itself, and whatever a newer update says of o7.
set(_newer_o7 "G (o7[t]:bv[1] = 0)")
set(_newer_no_o7 "G (i8[t]:bv[1] = 1 -> o7[t]:bv[1] = 1)")
foreach(_newer IN ITEMS o7 no_o7)
	add_multiline_repl_test(revision_pointwise-newer_not_broken_for_a_rule_about_one_step_beside_${_newer}
		"o5\\[2\\] := 0.*o7\\[2\\] := 0.*o5\\[3\\] := 0.*o7\\[3\\] := 0.*o5\\[4\\] := 0.*o7\\[4\\] := 0.*o5\\[5\\] := 0.*o7\\[5\\] := 0"
		STDIN "run 6 steps ${_u_takes} && G (o5[t]:bv[1] = 1) && G (o2[t]:bv[1] = i2[t]:bv[1]) && G (o8[t]:bv[1] = i8[t]:bv[1])\\nG ([t > 0] -> o7[t]:bv[1] = o5[t-1]:bv[1]) && G (o7[t]:bv[1] = 0 || i2[t]:bv[1] = 0)\\n1\\n0\\n${_newer_${_newer}}\\n1\\n0\\nF\\n1\\n0\\nF\\n1\\n0\\nF\\n1\\n0\\nF\\n1\\n0\\nq\\nq\\n"
		FAIL_REGEX "o5\\[[1-5]\\] := 1|no update was performed|not supported|Error|Assertion|Aborted"
		REQUIRES bv)
endforeach()

# The rule of o1 reads the 0 that o2 had before the update, so no program keeps both from there on.
# The update holds, and the run goes on.
add_multiline_repl_test(revision_pointwise-update_against_the_value_played_before
	"o1\\[1\\] *:= 0.*o1\\[2\\] *:= 1.*o1\\[3\\] *:= 1.*o1\\[4\\] *:= 1"
	STDIN "run 5 steps ${_by_rules_run} && G ([t > 0] -> o1[t]:bv[1] = o2[t-1]:bv[1])\\nF\\nG (o1[t]:bv[1] = 1)\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "${_by_rules_bad}" REQUIRES bv)

add_multiline_repl_test(revision_pointwise-update_against_the_value_played_two_steps_before
	"o1\\[2\\] *:= 0.*o1\\[3\\] *:= 1.*o1\\[4\\] *:= 1.*o1\\[5\\] *:= 1"
	STDIN "run 6 steps ${_by_rules_run} && G ([t > 1] -> o1[t]:bv[1] = o2[t-2]:bv[1])\\nF\\nF\\nG (o1[t]:bv[1] = 1)\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "${_by_rules_bad}" REQUIRES bv)

# The same with an update said twice, and with a rule that reads a step ahead.
add_multiline_repl_test(revision_pointwise-update_said_twice_against_the_value_played_before
	"o2\\[2\\] *:= 0.*o2\\[3\\] *:= 0.*o2\\[4\\] *:= 0"
	STDIN "run 5 steps ${_by_rules_run} && G ([t > 0] -> o2[t]:bv[1] = o1[t-1]:bv[1]')\\nF\\nG (o2[t]:bv[1] = 0)\\nG (o2[t]:bv[1] = 0)\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "${_by_rules_bad}" REQUIRES bv)

add_multiline_repl_test(revision_pointwise-update_against_the_value_a_rule_gave_ahead
	"o1\\[3\\] *:= 1.*o1\\[4\\] *:= 1.*o1\\[5\\] *:= 1"
	STDIN "run 6 steps ${_by_rules_run} && G (o1[t+1]:bv[1] = o2[t]:bv[1])\\nF\\nF\\nG (o1[t]:bv[1] = 1)\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "${_by_rules_bad}" REQUIRES bv)

# An update with a goal about an output of its own keeps of the older rules what it keeps without
# the goal: outputs that a choice joins go on by the rules, not by the answers these left. No value
# asked for is 0, which an output without a rule plays. `~` stands for the step and the type.
function(goal_beside_a_choice name expected program)
	string(JOIN "\\n" _updates ${ARGN})
	foreach(_goal IN ITEMS "" " && F (o4~ = {5}:bv[3])")
		set(_test "revision_pointwise-goal_beside_a_choice_${name}")
		if(_goal STREQUAL "")
			string(APPEND _test "_without_the_goal")
		endif()
		string(REPLACE "@" "${_goal}" _input "${_u_takes} && G (o4~ = {3}:bv[3]) && ${program}\\n${_updates}")
		string(REPLACE "~" "[t]:bv[3]" _input "${_input}")
		add_multiline_repl_test(${_test} "${expected}"
			STDIN "run 6 steps ${_input}\\nF\\nF\\nF\\nF\\nq\\nq\\n"
			FAIL_REGEX "no update was performed|not supported|Error|Assertion|Aborted"
			REQUIRES bv)
	endforeach()
endfunction()
set(_tie "G (o1~ = {2}:bv[3])" "G (o1~ = o2~)")
goal_beside_a_choice(that_ties_two
	"o1\\[4\\] := [{ ]*1.*o2\\[4\\] := [{ ]*1.*o1\\[5\\] := [{ ]*1.*o2\\[5\\] := [{ ]*1"
	"G (o2~ = {1}:bv[3])" ${_tie} "G (o2~ = {1}:bv[3])@")
goal_beside_a_choice(that_ties_two_to_a_new_value
	"o1\\[4\\] := 4.*o2\\[4\\] := 4.*o1\\[5\\] := 4.*o2\\[5\\] := 4"
	"G (o2~ = {1}:bv[3])" ${_tie} "G (o2~ = {4}:bv[3])@")
goal_beside_a_choice(that_ties_three
	"o1\\[4\\] := 5.*o2\\[4\\] := 5.*o3\\[4\\] := 5.*o1\\[5\\] := 5.*o2\\[5\\] := 5.*o3\\[5\\] := 5"
	"G (o3~ = {1}:bv[3])" "G (o1~ = {2}:bv[3])" "G (o1~ = o2~ && o2~ = o3~)" "G (o3~ = {5}:bv[3])@")
goal_beside_a_choice(of_one_or_the_other
	"o1\\[4\\] := [{ ]*[134567].*o2\\[4\\] := 4.*o1\\[5\\] := [{ ]*[134567].*o2\\[5\\] := 4"
	"G (o2~ = {3}:bv[3])" "G (o1~ = {2}:bv[3] || o2~ = {4}:bv[3])" "G (o1~ != {2}:bv[3])@")
# the update joins a third output, with a rule of its own, to the two
goal_beside_a_choice(that_the_update_widens
	"o1\\[4\\] := 2.*o2\\[4\\] := 2.*o3\\[4\\] := 2.*o1\\[5\\] := 2.*o2\\[5\\] := 2.*o3\\[5\\] := 2"
	"G (o2~ = {1}:bv[3]) && G (o3~ = {6}:bv[3])" ${_tie} "G (o1~ = o3~)@")
# and the update after it finds the rules as well
goal_beside_a_choice(and_the_next_update
	"o1\\[5\\] := 6.*o2\\[5\\] := 6"
	"G (o2~ = {1}:bv[3])" ${_tie} "G (o2~ = {4}:bv[3])@" "G (o2~ = {6}:bv[3])")
# The goal is met: the rules beside it take nothing from it.
string(REPLACE "~" "[t]:bv[3]" _updates "${_u_takes} && G (o4~ = {3}:bv[3]) && G (o2~ = {1}:bv[3])\\nG (o1~ = {2}:bv[3])\\nG (o1~ = o2~)\\nG (o2~ = {4}:bv[3]) && F (o4~ = {5}:bv[3])")
add_multiline_repl_test(revision_pointwise-goal_beside_a_choice_is_met
	"o4\\[[345]\\] := 5" STDIN "run 6 steps ${_updates}\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|not supported|Error|Assertion|Aborted"
	REQUIRES bv)
# A rule updated by rules: what is left depends on the steps to come and on nothing older.
function(rule_updated_by_rules name expected program)
	string(JOIN "\\n" _updates ${ARGN})
	add_multiline_repl_test(revision_pointwise-rule_updated_by_rules_${name} "${expected}"
		STDIN "run 7 steps ${_u_takes} && ${program}\\n${_updates}\\nF\\nF\\nF\\nF\\nF\\nF\\nq\\n"
		FAIL_REGEX "no update was performed|not decided|Error|Assertion|Aborted"
		REQUIRES bv)
endfunction()
# One of the two has to change at every second step, whichever begins: with o1 = 0 at two steps in a
# row the rule of o1 would be broken at each step after.
rule_updated_by_rules(the_steps_after_tell_a_tie
	"o1\\[1\\] := 0.*o2\\[2\\] := 0.*o1\\[3\\] := 0.*o2\\[4\\] := 0.*o1\\[5\\] := 0.*o2\\[6\\] := 0"
	"o1[0]:bv[1] = 1 && G (o2[t]:bv[1] = 1) && G ([t > 0] -> o1[t-1]:bv[1] = 1 || o1[t]:bv[1] = 1)"
	"G (o1[t]:bv[1] = 0 || o2[t]:bv[1] = 0)")
# 1, 2, 3, and again: after 3 one change, and 1 is the furthest from the next.
rule_updated_by_rules(a_counter_that_leaves_out_a_value
	"o1\\[2\\] := 2.*o1\\[3\\] := 3.*o1\\[4\\] := [{ ]*1.*o1\\[5\\] := 2.*o1\\[6\\] := 3"
	"o1[0]:bv[2] = 0 && G ([t > 0] -> o1[t]:bv[2] = o1[t-1]:bv[2] + {1}:bv[2])"
	"G (o1[t]:bv[2] != 0)")
# Each value above 0 has one next value, so there is nothing to weigh, however many there are.
foreach(_first IN ITEMS "" "[t > 0] -> ")
	if(_first STREQUAL "")
		set(_name a_counter_that_runs_down)
		set(_expected "o1\\[1\\] := 4.*o1\\[2\\] := 3.*o1\\[4\\] := [{ ]*1.*o1\\[5\\] := 0")
	else()
		set(_name a_counter_that_runs_down_from_the_next_step)
		set(_expected "o1\\[1\\] := 0.*o1\\[2\\] := 0.*o1\\[5\\] := 0")
	endif()
	rule_updated_by_rules(${_name} "${_expected}"
		"o1[0]:bv[32] = {5}:bv[32] && G ([t > 0] -> o1[t]:bv[32] = 0)"
		"G (${_first}(o1[t-1]:bv[32] > 0 -> o1[t]:bv[32] = o1[t-1]:bv[32] - {1}:bv[32]))")
endforeach()
# What an update asks at its first steps only, and at a step of its own.
rule_updated_by_rules(first_steps_of_an_update
	"o1\\[1\\] := 3.*o1\\[2\\] := 3.*o1\\[3\\] := 2.*o1\\[6\\] := 2"
	"G (o1[t]:bv[2] = {2}:bv[2])" "G ([t < 2] -> o1[t]:bv[2] = {3}:bv[2])")
# After a 2 the first update cannot be kept for every input, but it says what follows; the second
# one leads there.
add_raw_repl_test(revision_pointwise-rule_updated_by_rules_after_a_value_without_program
	"printf 'G ((o1[t-1]:bv[2] = {2}:bv[2] -> i5[t]:bv[1] = 0 && o1[t]:bv[2] = {1}:bv[2]) && (o1[t-1]:bv[2] != {2}:bv[2] -> (i5[t]:bv[1] = 1 -> o1[t]:bv[2] = {1}:bv[2]) && (i5[t]:bv[1] = 0 -> o1[t]:bv[2] = 0)))\\nG (i6[t]:bv[1] = 1 -> o1[t]:bv[2] = {2}:bv[2])\\nF\\nF\\nF\\nF\\n' > after_a_value_i0.txt; printf '0\\n0\\n0\\n0\\n1\\n0\\n' > after_a_value_i5.txt; printf '0\\n0\\n1\\n0\\n0\\n0\\n' > after_a_value_i6.txt; printf 'i0 : tau := in file(\"after_a_value_i0.txt\")\\ni5 : bv[1] := in file(\"after_a_value_i5.txt\")\\ni6 : bv[1] := in file(\"after_a_value_i6.txt\")\\nrun 6 steps G (u[t]:tau = i0[t]:tau) && G (o1[t]:bv[2] = 0)\\nq\\n' | ${TAU_RUN}; r=$?; rm -f after_a_value_i0.txt after_a_value_i5.txt after_a_value_i6.txt; exit $r"
	"o1\\[1\\] := 0.*o1\\[2\\] := 2.*o1\\[3\\] := [{ ]*1.*o1\\[4\\] := [{ ]*1.*o1\\[5\\] := 0"
	FAIL_REGEX "Error|no update was performed|not decided|Assertion|Aborted"
	REQUIRES bv hostfs)
