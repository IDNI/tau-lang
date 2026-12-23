# Revising a running specification

Code: `interpreter::update`, `plan_update`, `pointwise_revision`,
`plan_data_game_update` in `src/interpreter.tmpl.h`; `src/pointwise_revision.h` for
nested temporal operators; the data of a run in `src/interpreter.h`
(`run_revision`). The user's view, with every case, is in the README, [Pointwise
revision](../../README.md#pointwise-revision).

**Not settled:** what a revision should keep when goals (`sometimes`, `until`) are
involved. See the last section before you build on that part.

## What it does

A value written to the stream `u` is a new requirement. The run takes it over and
keeps as much of what it was doing as the requirement allows:

```
run G(u[t] = i1[t]) && G(o1[t]:bv[2] = i3[t]:bv[2])
update at step 0:   always o1[t]:bv[2] != {3}:bv[2]

i3 = 2   o1 = 2      both hold
i3 = 3   o1 = 2      they cannot both hold: only the update does
i3 = 0   o1 = 0      both hold again
```

With `phi` the running step formula, `psi` the update and `o` the outputs of the
step, the revised step formula is

    psi && ((ex o phi && psi) -> phi)

"Always the update, and the old specification at every step where the two have a
common answer." This is the *pointwise revision operator*.

## Why this operator

**The update holds without conditions.** Whoever sends it has to be able to rely on
it. The other direction, "the old specification unless", would let an old rule veto a
new one.

**The old specification gives way at a step, not for good.** The simplest revision
drops the old clause when it conflicts anywhere. In the example `o1 = i3` would be
gone because of one value of `i3`. Specifications here grow by many small updates of
people who do not know each other; each of them would delete the work of others.

**For plain `always` specifications nothing better exists.** Among all step formulas that
imply `psi` and have an answer wherever `psi` has one, none keeps `phi` on more inputs.

## How it is put together

**The specification is a list of parts.** Clauses that share an output form a part.
An update touches only the parts it shares an output with; the others play on as
if there had been no update, goals and clocks included.
A run that the game plays has one specification for all its parts, so its revision
makes the groups again, from the clauses of both sides (`pwr_revise_bodies`): an
update of two outputs that has no answer beside the rule of one would else let the
run off the rule of the other at that step as well.

A candidate whose first steps read an input the run did not read is decided by the
forms with those steps written out. Its own game would start from values of its own
and ask nothing there, so it is not played once the form that leaves the unread
input out is refuted: it asks more.

Within a group the running rules and the earlier updates are one body. Where it
conflicts with the update, only the update plays, not an earlier update with it:
with `o1 = 0` running, `o1 = 0 || o1 = 2` and then `o1 != 0` leave 1, 2 and 3
(README, "Pointwise revision details").

The parts are those of the text. Which rule belongs to which output is something the
author wrote, and a normal form does not decide it: `o8 = i2` and `o1 = i2` have the
normal form `o1 = o8 && o8 = i2`, which is one part, and an update of `o1` would then
take the rule of `o8` with it. So can `o8 = i2` beside `i2 = 0 || o1 = 1`, written as
`o8 = i2 && (o8 = 0 || o1 = 1)`, where no atom names both outputs but a clause does,
and parts are made of clauses. So where a clause of the normal form names outputs of
two parts, each part is normalized on its own (`normalizer_keeping_parts`), in the
value of `u` too. Making the
normal form name the input instead was the other way. It is a rule about spelling that
every later rewrite would have to keep, and it does not help where the common term is
no input. A guard of time constraints around several rules (`[t <= 0] || (A && B)`, as
the start at step 0 writes it) is given to each of them (`clauses_behind_guard`).

**A part is a list of alternatives, strongest first**, and each step plays the first
one that has an answer. The operator is this list: "phi and psi", then "psi where phi
alone had an answer", then "psi". The formula with the guard is never built. Written
out, the operator holds `phi` twice, so k updates in a row would hold the first
specification 2^k times inside one formula, and every step would solve it. Repeated and
unreachable entries of the list are dropped (`prune_revision`). An entry that can
hold at single steps but at no run of them is no unreachable one: without it the entry
after it, "psi where phi alone had an answer", plays there too, and what an earlier update
asked is lost at a step where all three fit. When all entries read
only their own step the list then grows by one entry an update; with lookbacks it can
still grow faster.

A run that hands a part to the game has to give one formula for its list. The list as
a disjunction would not do: "phi and psi" beside "psi" lets the game keep to the second,
and when psi was about a step that is played by now it is true, so is the disjunction,
and phi is gone. The values played are put in first, then the list is written as one
statement that says which alternative plays (`alternatives_as_one`); where that cannot
be written, the alternatives up to the first one that is met are tried in order. A part
that still asks something and does not reach the game makes the update refused.

**An update that names a step** (`o1[2] = 3`, `[t = 2] -> o1[t] = 3`) can refute a rule with
memory for good, although it speaks of one step: `o1[t] = o1[t-1] + 1` and the update have
no common run, so "phi and psi" is no alternative, and the rule would be lost. The rule is
therefore asked at every step but the named ones where the two conflict
(`pwr_free_where_named`). That alone gives away too much. A run can prepare for a step it
knows of, and with `o2[t] = o1[t-1]` running it keeps the rule through `o2[2] = 1` by
playing `o1 = 1` before. So the rule stays whole when it has a program with the update from
the values played (`alternative_plays_`), and gives way only else. Always freeing it is
simpler and breaks rules without need; always asking it whole loses them.
The running rules can name a later step too, as an earlier update leaves it: with
`o5[2] = 1` and `o8 = i5` in force, `o5 = o8` holds with both at step 2 where i5 is 1, and
the old rule of o5 may hold with it nowhere else. Those steps are cut in the same way, or
the conflict at the others would take what was asked of step 2 along.

**Two ways to play it.**

| | used for | how |
|---|---|---|
| clause by clause | `always` and un-nested `sometimes`, in a run that plays no game | each alternative has an *executable form*, from which every later step has an answer |
| data game | `U R W S T`, nested operators, unions as updates, new outputs that read the past, runs already on a game | the candidates are whole formulas, strongest first: both; the operator as one formula; the update alone |

The game decides a candidate as a whole, so "psi where phi had an answer" is no
candidate there: taken alone it would be the update, played at every step.

An update is applied only when it has a program *from the values the run played*, not
only from a start of its own.

## Time in an update

An update written at step s holds from step s+1, which is its own step 0.

- `[t = 0]` in it is step s+1, `[t > 3]` counts from there. Constraints of the
  running specification keep their steps.
- `o1[-1]` is the value at step s, `o1[-2]` the one before.
- `o1[t-1]` at step s+1 is the value played at step s. An update continues a run, so
  it can speak of what the run did: `always o1[t] != o1[t-1]` starts at once, and
  nothing waits until the update has a past of its own. The constant
  `update_lookback_reads_run` in `interpreter.h` says so; with it off, only `o1[-k]`
  would reach back. `test_repl-revision_pointwise.cmake` has expectations for both,
  chosen by a variable that has to be changed together with the constant.
- A read of a step that does not exist (before step 0, or of a stream the run did not
  have) follows the rule of [time.md](time.md): refused when the update depends on it.
- The run keeps 32 past steps (`revision-history-steps`), so memory stays bounded. An
  update that names an older step, `o1[-40]`, is refused and says so (what a lookback
  such as `o1[t-40]` does is under "What is missing"). Past operators of the
  running specification are carried along as values and need no old steps, except
  those over a future operator.

## Other choices

**Expressions as updates.** `u` may hold a union or a complement of specifications.
Such a value has no formula of its own, so it is compiled as in
[tau_algebra.md](tau_algebra.md). The hidden choice is made once, by the revision, and
kept as a constant, so that a later step cannot change its mind. Every operand holds
from the first step of the update, however far back it reads: the common start that a
decision gives the operands (`delay_always_part`) would ask one of them for the steps
before the update, where its output has no value, or one of another rule. The choice
falls on an operand that holds together with the running specification where there is one: which operand the
normal form writes first says nothing about them. The choice is made from the game of
the revision, before the values already played are put in, so it can fall on an operand
that these rule out: the same candidate is then asked with the operands left, and only
when none is left is it refuted. (The clauses of an `||` are tried in
the order written.) After that the running specification is a disjunction, one part of
which a later update revises by itself, beside the parts it does not touch. `this` and the
printed specification show the expression as written, or say why they cannot.

**`this[t]` holds the running specification with the values already played put in.**
Otherwise a specification that writes itself back (`u[t] = this[t]`) would ask for
step 0 again.

**The answer is one of four words** (`none`, `applied`, `unchanged`, `refused`) with a
reason. Before, a program had to guess from `u = F` or from text on the console
whether its update was in force. An update that the running specification implies
leaves the revision number alone.

**A step that carries an update is taken whole or not at all**; see
[library.md](library.md).

## What must stay true

- `phi * psi` implies `psi` at every step, the first ones included.
- A part the update does not touch is not rebuilt: rebuilding restarts goals.
- Every normal form a run or an update is read from keeps the parts of its text. A new
  call of `normalizer` on that way joins them again.
- No rule of the run pauses because the update looks back. A game keeps every stream for
  as many steps as the deepest read of any, so an update that looks back past step 0, or
  past the revision before it, makes the game name steps that no statement asks for. The
  first are 0 (nothing depends on them, [time.md](time.md)), the second are the values
  the run played. A stream an earlier update added has no value before that update: it is
  0 where the revised specification does not read the stream that far back. Starting the game without them instead means its first steps ask no
  statement at all: every rule is off and no input is read for as long as the update
  looks back. That is left for a step that is read and that the run no longer keeps.
- The start of a specification that reads ahead (`always o1[t+2] = 1` runs as
  `always o1[t] = 1` from step 2 on) stands beside its text. A revision planned before
  that step writes it into the text, since the game it plays starts at once.
- `ubt_ctn` (what is played) and `original_spec` (what was written) stay parallel, part
  by part and alternative by alternative.
- An undecided check is not a refusal. When one candidate is undecided, no weaker one is
  played in its place, and the run says that it could not decide.
- An implication that keeps a part as it was must hold on every trace. Inputs are read
  as outputs there; under "for all inputs" an update that matters for some inputs
  only would count as implied.
- It must also hold after every past, and so must the one whether the revised part is the
  same as before (`compared_after_every_past`). Two rules are the same only when they ask
  the same after each past, also one the run does not reach: a later update can make it
  reach one. `o1[t] = o1[t-1]` follows from `o1[t] = 1` along each trace, yet with it in
  force a later `o1 = 0` for one step stays, and without it o1 is 1 again. Both texts are
  therefore asked from a step on that an output of the question chooses; the steps before
  it are any past. That is one decision, for all types of values alike. Asking each step
  by itself with the steps before it open is cheaper, but it takes a rule that asks the
  same one step later (`o1[t-1] = 1`) for another one, and past operators read all steps.
- Both questions are about the steps from the update on. A part keeps the clocks of earlier
  revisions: `o8[t] = 0 && ([t >= 3] || [t = 2])` holds on no trace from step 0, so asked from
  there it implied every update, and the next one was lost. Both sides are moved to a
  clock that starts at the update. Written as a guard, `[t < 4000] ||`, the late start is the
  same question, but it takes a flag at each step up to it, too many at a late step. A
  fixed step the run has played becomes a free value: moved along, `o8[2] = 0` would speak
  of a step to come.
- An alternative plays no step at which its time constraints are false. A list can hold one
  that is over (`o1[t] = o1[t-1] && [t <= 0]`). What it asks is left out only where a
  value it reads is missing (an input never read, a step the run no longer keeps, one
  before step 0), not where it is false.
- A clause of an alternative that reads only steps before the revision is a condition on
  that alternative: nobody asked it when those steps were played. `o1[t] = i1[t-1] &&
  (i1[t-1] = 1 || [t != 2])`, the rule beside an update of step 2 that asks o1 = 1, plays
  at step 2 only where i1 was 1 at step 1.
- A rule is asked at the step it speaks of. One that is written about a step before the
  one being played (a rule delayed with a neighbour that reads ahead, [time.md](time.md))
  has its values played already, and is lost to an update that says nothing of it.
- A statement about fixed steps (`o1[3] = 0`) is asked at the last step it names
  (`pwr_fixed_at_their_step`), and at an earlier named step the outputs of the later ones
  are still open (`pwr_free_where_named`). Read as given at a step before their own, they
  let the run off a rule by a value it has yet to choose.
  In a list of alternatives both the alternative and "psi where phi alone had an answer" are
  written so. With `o1[3] = 1` as given, the second asks for it instead of saying where phi has
  an answer: with `o1[3] = 1` and then the rule `o1[t] = i1[t-1]` in force, an update of step 4
  alone made step 3 play 1 against the rule. Written so in the second only, phi is over once
  step 3 has played another value, while the second still says that it has an answer.
- New data of a run goes into one of the groups of `interpreter.h`. A copy of a run,
  and the way back from a failed step, would miss it otherwise.

## What is missing

- An update that names no step and refutes a rule with memory for good ends the rule.
  With `o1[t] = o1[t-1] + 1` over two bits running, `always o1[t] != 0` leaves only itself,
  although the two agree at three steps of four.
- Whether the rule stays whole is asked once for all steps an update names. Where one of
  them cannot be kept, the run does not prepare for the others.
- The steps the running rules name are cut as well, which gives a form with more cases. Where
  that form cannot be decided, the clause is planned again without those steps
  (`plan_update`), so a rule can give way at more steps than it has to.
- A body is kept or dropped whole. With `o1 = i2 && o2 = o1` running, the update
  `o1 = 0` also frees `o2` at the steps with `i2 = 1`, although `o2 = o1` would still fit.
- A lookback in an update that reaches a step the run no longer keeps, or an input the
  run did not read, is not refused: the update is applied, and its clause is not kept at
  the steps that read such a value.
- In a past operator of an update, a comparison that reads a value the run does not have
  is taken as false, and a negated one as true, so equivalent spellings can differ. It
  should be refused when the update depends on it, as everywhere else.
- A run of a disjunction of `always` statements plays the first one it can keep up and
  forgets the others, so an update cannot fall back to them.
- The two ways above do not always keep the same amount: the game compares whole
  candidates where the clauses are compared step by step.
- A decision that starts at a later step and goes to `ltlsynt` reads steps already
  played as open. It may then keep less of the old specification than it could, but
  never breaks the update: see [temporal_decisions.md](temporal_decisions.md).

## Open: revision with goals

The operator is defined for step formulas. With goals, "keep the most" can have no
answer, and measuring how much is kept does not help.

So for updates with goals something has to be added, such as how long a goal may wait
for the old rule. What is done today is one possible answer, chosen for being simple:
goals of the update must be met, goals of the old specification stay when they can
still be met, one at a time in the order they are written, and the operator acts on
the `always` part. Expect this to change. Please do not build anything that relies on
which goals survive an update.

## Where it is checked

`tests/repl/commands/test_repl-revision_*.cmake`, each with the expected outputs
derived from the operator in a comment;
`tests/unit/test_pointwise_revision.cpp`, `..._matrix.cpp`;
`tests/integration/test_integration-pointwise_revision.cpp`.
