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
# (psi2 lost where it still held) and i3 was no longer read.
add_multiline_repl_test(revision_pointwise-updates_in_a_row
	"o1\\[1\\] *:= (\\{ )?0( \\})?\n.*o1\\[2\\] *:= (\\{ )?[123]( \\})?\n.*o1\\[3\\] *:= (\\{ )?[13]( \\})?\n.*o1\\[4\\] *:= (\\{ )?1( \\})?\n.*o1\\[5\\] *:= (\\{ )?1( \\})?\n"
	STDIN "run 6 steps G(u[t] = i1[t]) && G(o1[t]:bv[2] = i3[t]:bv[2])\\nalways (o1[t]:bv[2] = 0 || o1[t]:bv[2] = { 2 }:bv[2])\\n0\\nalways o1[t]:bv[2] != 0\\n0\\nalways o1[t]:bv[2] != { 2 }:bv[2]\\n0\\nalways o1[t]:bv[2] != { 3 }:bv[2]\\n0\\nF\\n0\\nF\\n0\\nq\\nq\\nq\\n"
	FAIL_REGEX "o1\\[[45]\\] *:= (\\{ )?[023]|no solvable alternative|Error|Assertion|Aborted"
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

# rD2: an update that shares no output with the running part keeps that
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

# UNVERIFIED (as above). A rejected update, then an accepted one.
#   Step 0: u = {G o2 = 0}:tau | {G o3:bv[1] = 0}:tau'. Inside the first
#   constant o2 has no type, so it is tau (a constant is typed by itself),
#   while the run's o2 is bv[1]: the update is declined with the type error
#   ("annotate the stream with the run's type") and phi = G o2 = 1 runs on,
#   o2[1] = 1. (Should the input check already refuse the line, the next
#   line is read at step 0 instead; the outputs checked are the same.)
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
	STDIN "run 4 steps G(u[t] = i1[t]) && G(o2[t]:bv[1] = 1)\\n{ always o2[t] = 0 }:tau | { always o3[t]:bv[1] = 0 }:tau'\\n{ always o2[t]:bv[1] = 0 }:tau | { always o3[t]:bv[1] = 0 }:tau\\nF\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "o2\\[[123]\\] *:= (\\{ )?0|o3\\[[23]\\] *:= (\\{ )?1|w_ps[^\\n]*:=|Assertion|Aborted"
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

# UNVERIFIED (hand derivation, not run; semops/wip, 21 Dec 2026). A complement
# update is exactly the complement: the input path it breaks the literal on may
# start with any value.
#   phi = G(o2 = 0) (and u = i1, o3 = this). Step 0: u = {A}:tau', A =
#   `i1[0] = 0 || o2[0]:bv[1] = 0`, in effect from step 1, so A reads step 1:
#   a program breaks A on a path exactly when it plays o2[1] = 1 where
#   i1[1] != 0. A' is realizable (o2[1] = 1 always does it); phi && A' is not
#   (o2 = 0 at every step), so the revision plays the update with the parts it
#   does not touch.
#   Before: the guard read the prediction of i1[1] from the step before the
#   update, where the hidden stream had no value, as 0: the path had to start
#   with i1[1] = 0, where A holds, so no program broke it: every candidate was
#   refuted and no update was performed. Now the first value is a hidden
#   choice constant, chosen nonzero when the revision is planned.
#   `this` from step 1 is the kept clauses intersected with the complement as
#   written, its fixed steps moved to step 1 (A read at step 1, as the update
#   reads it): `{ i1[1] = 0 || o2[1]:bv[1] = 0 }:tau'`; before, the term was
#   shown unmoved (o2[0]). No hidden name and no hidden constant is shown.
add_multiline_repl_test(revision_pointwise-complement_update_breaks_on_any_first_input
	"Updated specification[^\n]*o2\\[1\\](:bv\\[1\\])? = 0[^\n]*\n.*o3\\[[12]\\] *:= [^\n]*o2\\[1\\](:bv\\[1\\])? = 0"
	STDIN "run 3 steps G(u[t] = i1[t] && o3[t]:tau = this[t]) && G(o2[t]:bv[1] = 0)\\n{ i1[0] = 0 || o2[0]:bv[1] = 0 }:tau'\\nF\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "no update was performed|Updated specification[^\n]*w_ps|:= [^\n]*w_ps|Assertion|Aborted"
	REQUIRES bv)

# UNVERIFIED (hand derivation, not run; semops/wip, 21 Dec 2026). `this` has
# no exact written form once a later revision fixed the first value of the path
# a complement predicts; it says so and names no hidden stream.
#   Step 0: u = {A}:tau' as above (accepted, in effect from step 1, its hidden
#   first value <:f> chosen nonzero). Step 1: u = {always o5[t]:bv[1] = 1}:tau,
#   a new output, in effect from step 2: nothing is revised, the running parts
#   are kept as they run, and they hold the complement's clauses with <:f> at
#   its chosen value v (a revision reads every constant the run chose at its
#   value). Those clauses admit the programs that break A on a path starting
#   with i1[1] = v: the complement of `(i1[1] = v) -> A`, not {A}' (written as
#   such only for one complemented literal with no universe input; not built),
#   so `this` at step 2 is an error naming the reason, never the superset {A}'.
#   (The revision reads the played steps into the kept clauses, i1[1] and
#   o2[1] among them; if that makes them differ from the running ones, the
#   reason given is the other one, "a revision combined ...": both start
#   "a revision".)
add_multiline_repl_test(revision_pointwise-this_after_a_fixed_complement_choice_is_an_error
	"no exact written form: a revision"
	STDIN "run 3 steps G(u[t] = i1[t] && o3[t]:tau = this[t]) && G(o2[t]:bv[1] = 0)\\n{ i1[0] = 0 || o2[0]:bv[1] = 0 }:tau'\\n{ always o5[t]:bv[1] = 1 }:tau\\nF\\nq\\nq\\nq\\n"
	FAIL_REGEX "Updated specification[^\n]*w_ps|:= [^\n]*w_ps|Assertion|Aborted"
	REQUIRES bv)
