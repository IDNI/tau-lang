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

**A part is a list of alternatives, strongest first**, and each step plays the first
one that has an answer. The operator is this list: "phi and psi", then "psi where phi
alone had an answer", then "psi". The formula with the guard is never built. Written
out, the operator holds `phi` twice, so k updates in a row would hold the first
specification 2^k times inside one formula, and every step would solve it. Repeated and
unreachable entries of the list are dropped (`prune_revision`). When all entries read
only their own step the list then grows by one entry an update; with lookbacks it can
still grow faster.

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
  update that reads further back is refused and says so. Past operators of the
  running specification are carried along as values and need no old steps, except
  those over a future operator.

## Other choices

**Expressions as updates.** `u` may hold a union or a complement of specifications.
Such a value has no formula of its own, so it is compiled as in
[tau_algebra.md](tau_algebra.md). The hidden choice is made once, by the revision, and
kept as a constant, so that a later step cannot change its mind. `this` and the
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
- `ubt_ctn` (what is played) and `original_spec` (what was written) stay parallel, part
  by part and alternative by alternative.
- An undecided check is not a refusal. When one candidate is undecided, no weaker one is
  played in its place, and the run says that it could not decide.
- An implication that keeps a part as it was must hold on every trace. Inputs are read
  as outputs there; under "for all inputs" an update that matters for some inputs
  only would count as implied.
- That implication is asked of one step: where an alternative holds at a step, and one at
  each step before it that the clause reads, back to where the update takes effect, the
  clause holds there, whatever was played before (`pwr_each_step_meets`). An implication
  between the two formulas is not enough. `G (i = 0 && o = 0)` and `G (i != 0 && o = 1)`
  each imply `G (i[t] = 0 || o[t] = o[t-1])`, but a run that plays now the one and now the
  other breaks it. `G o = 0`, new at this step, implies `G (o[t-2] = 0 || p[t] = 1)`, but
  `o` may have been 1 two steps ago. `G ([t > 1] -> o[t] = 1 && p[t] = o[t-2])` implies
  `G o = 1` only from step 2 on, while an update at step 0 asks `o = 1` at step 1. And the
  formulas speak of endless runs: `G ([t > 0] -> p[t] = o[t-1] && p[t] = 1)` implies
  `G o = 1`, but a run of it can play `o = 0` and find no next step.
- New data of a run goes into one of the groups of `interpreter.h`. A copy of a run,
  and the way back from a failed step, would miss it otherwise.

## What is missing

- A body is kept or dropped whole. With `o1 = 1 && o2 = o1` running, the update
  `o1 = 0` also frees `o2`, although `o2 = o1` would still fit.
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
