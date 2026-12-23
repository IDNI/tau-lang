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

**A rule about two steps** is asked at the later one: `i[t] = 1 <-> (a[t] = c[t] && b[t+1]
= c[t])` when b[t+1] is played. By then a[t] is played too, and where its value breaks the
rule, the rule can only give way, although no update spoke of it. A run without an update
does not get there: its executable form leaves an answer to every later step. After an
update that is no longer so. A rule the update can overrule is written as free where it has
no answer (below), and any a[t] satisfies that; where the update alone plays, because the
rule was broken a step before, nothing speaks of the rule at all.
So a run keeps its rules as they were written, the newest update first and the first
specification last (`written_rules_`). Before a step plays the alternative it chose, it
asks for each of them that there are later values with which it holds at the next steps
(`pwr_rules_asked_later`, `with_rules_asked_later_`): here `i[t] = 1 -> a[t] = c[t]`. A
rule that has no answer beside the alternative and the rules asked before it gives way,
and the others are kept. Five things follow from this form.
- It only chooses among the values the alternative allows. It refuses no update and takes
  no rule away that the alternative keeps. Written into the rules at the start instead,
  it would share their outputs, be one part with them, and take the rule about the step
  before with it where an update overrules it.
- What is asked for an older rule does not cost a newer update a later step, as the newer
  one is asked first. The order of a normal form would not do: it follows the names of the
  streams. What single rules ask is not enough either. With `o6[t] = o5[t-1]` and `o7[t] =
  o6[t-1]` in an update, o5 = 1 has an o6 at the next step, and only two steps later o7 has
  no answer where it must be 0. So before the rules of an older text a step asks that each
  newer update goes on: that its own executable form can hold at the next step whatever
  the inputs are (`whole_by_step_`, `pwr_go_on_after`), here o5 = 0 and o6 = 0. The form
  itself would not do, as it speaks of the steps before as well: once a still newer update
  has set o5 = 1 it is false at the next step whatever is played, and the older rule would
  get its o5 = 1 there, and so on for ever. For the same reason a step where an update
  cannot go on from the next step on asks that it does from the one after, until nothing
  is left to ask. And it is asked only where the update can hold beside the newer ones by
  then (`pwr_go_on_beside`): `o7[t] = o5[t-1]` with `o7 = 1 || i4 = 1` goes on alone where
  o5 = 1, but under a newer `o7 = 0` it is broken at every step all the same, and a rule
  about o5 would be lost for nothing. A newer update counts there only if it holds for
  certain. It does where none after it speaks of its outputs. Otherwise it has to hold
  beside those, whatever is played and whatever the inputs are (`pwr_part_holds`), and
  they have to be certain themselves: one that gives way leaves the steps to those before
  it, and `o7 = 1` gives way to a newer `i3 = 1 -> o7 = 0` where i3 is 1. A nested
  statement, and a rule that reads a fixed step beside the current one, are not looked at,
  so nothing they speak against is certain. A goal and a statement about named steps alone,
  `o7[0] = 1`, do not count: they are done after a step, and what they overruled there
  holds again for the rest of the run. With a time constraint it depends on the step:
  `o7 = 1` is certain beside a newer `[t < 100] -> o7 = 0` once that is over, and not
  before. So the answer is a formula over t. Rules of an update without a common output
  are asked for apart. A form with streams of its own is not asked.
- What an update with a time constraint needs to go on depends on the step too. From the
  last change of its constraints on, its rules say the same at every step and have one
  executable form. For the steps before, the form is found from the end back
  (`whole_by_step_`): the rules as the constraints leave them there, and what the step
  after them needs. With `o6 = o5'`, `o7 = o6'` and `[t < 6] -> o7 = 0` a step is asked
  for o6 = 0 up to step 4 and for o5 = 0 up to step 3, and an older rule that wants o5 = 1
  has it from step 4 on. The form of the rules as if the constraint never ended would ask
  for more than that near its end, and the rule would give way for nothing. The walk stops
  where two steps need the same, which then holds for the rest of the stretch. So `[t <
  1000] -> o7 = 0` costs no more than `[t < 6] -> o7 = 0`. A rule that needs something
  else at every step costs one form for each, and with a counter that must stay below a
  bound until then each is longer than the one after it: `o3 + 1 <= 200`, then also `o3 +
  2 <= 200`. So this is done only for the rules of an update that share a part of the run
  with something an older text asks. No older rule can take a step from the others.
- A rule comes back after a step at which it was overruled, as it is asked whichever
  alternative plays.
- Rules that speak of the same later values are asked together: beside `o3[t] = 1`, the
  rule `o3[t+1] = 1 -> a[t] = c[t]` asks for a[t] = c[t], alone it asks nothing.

A rule leaves the list when an update replaces its part as a whole, or repeats it: it is
then a rule of that update.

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
- `always [t = 0] -> o1[t] = o2[t-1]` asks o1 at step s+1. As a specification it is
  met by every program, since a clause starts at its deepest lookback, so the value
  of `u` would be T. A value that flows into the update stream and is T only for
  that reason is kept as its normal form (`asks_before_its_lookback`).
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
- New data of a run goes into one of the groups of `interpreter.h`. A copy of a run,
  and the way back from a failed step, would miss it otherwise.

## What is missing

- An update that names no step and refutes a rule with memory for good ends the rule.
  With `o1[t] = o1[t-1] + 1` over two bits running, `always o1[t] != 0` leaves only itself,
  although the two agree at three steps of four.
- Whether the rule stays whole is asked once for all steps an update names. Where one of
  them cannot be kept, the run does not prepare for the others.
- A body is kept or dropped whole. With `o1 = i2 && o2 = o1` running, the update
  `o1 = 0` also frees `o2` at the steps with `i2 = 1`, although `o2 = o1` would still fit.
- A lookback in an update that reaches a step the run no longer keeps, or an input the
  run did not read, is not refused: the update is applied, and its clause is not kept at
  the steps that read such a value.
- In a past operator of an update, a comparison that reads a value the run does not have
  is taken as false, and a negated one as true, so equivalent spellings can differ. It
  should be refused when the update depends on it, as everywhere else.
- A run played by the game does not go through the list of alternatives, so there a rule
  about two steps may still give way at the step after an update. One update that adds
  outputs only and names a time constraint, or reads an input of the run back, is enough
  to bring a run there. A part with the state of a strategy is asked nothing either: the
  step solves all parts of that kind together.
- What a rule of the first specification asks before its last step is asked for the later
  steps the rule reads itself. A chain of rules that hands a value on from step to step is
  followed only within one update, not from one update to the next.
- Whether an update can hold beside newer ones is looked at for the steps up to the one it
  is to hold from, and beside those only that hold for certain. Where they clash at every
  step only after that, or because of a newer one that holds at most steps and not at all,
  an older rule still gives way for it. And where a goal or a statement about one step
  overrules a newer one there, the update can lose that step to an older rule.
- What a step asks for later ones only chooses among the values of the alternative it
  plays. An older rule that stands in that alternative, such as `o5 = i2`, can still cost
  a newer update a later step.
- A rule over a window, such as "1 exactly when the last 60 steps were 0", makes its
  question long. It is asked at every step after an update that touches its part.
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
