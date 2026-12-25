# Revising a running specification

Code: `interpreter::update`, `plan_update`, `plan_data_game_update`, `pointwise_revision`
in `src/interpreter.tmpl.h`; `src/revision_rule.h` and `src/revision_rule_text.h` for a rule
updated by a rule; `src/pointwise_revision.h` for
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

What stays of rules is told in the next section. For what is no rule about a step and the
values before it there is the *pointwise revision operator*: with `phi` the running step
formula, `psi` the update and `o` the outputs of the step, the revised step formula is

    psi && ((ex o phi && psi) -> phi)

"Always the update, and the old specification at every step where the two have a
common answer."

## When rules are updated by a rule

`src/revision_rule.h` says what gives way, in words at its head and in code below them.
It takes the running rules and the update as sets of steps, a step being the values now
and before, and gives the steps that stay. `src/revision_rule_text.h` asks it on the
bodies of `always` statements, and `plan_data_game_update` plays what comes out.

- **The groups are those of the meaning:** a rule falls into groups of outputs where it says
  the same after every past as a conjunction of one rule for each. `o8 = i2 && o1 = i2` is two rules in every
  spelling, so an update of `o1` leaves `o8` alone. A step after which the rule cannot be
  kept is left out first: "o1 was 0 a step ago, and o1 or o2 is 1" is `o1 = 0` and `o2 = 1`.
  What is left counts after all values before, also after those that no program comes to:
  with `o1 = 1` and `o2[t] = o1[t-1]`, o2 is 1 in every run, and it follows o1 when an update
  makes that 0. Another way would be to take what the programs play alone. Then a display
  that was only ever seen beside its counter would lose it at the first update of the counter.
- **Within a group** a step that keeps the older rule comes first, then the one after
  which the fewest outputs have to change in all, then the one that changes the fewest
  now, then at the next step, and so on. What is alike in all of this stays, all of it. The
  numbers are found only as far as they tell steps apart: where the update leaves one
  answer, as in a counter that runs down, none is asked for.
- **First steps of their own.** `[t > 0] -> A` and `o1[5] = 1` ask something else at some
  first steps. A rule is then a list of what it asks, each for a number of steps in a row and
  the last one for ever, and all of the above goes from the last one back to the first. Of
  the numbers only what one is above another counts. So steps in a row that ask the same are
  worked out until the numbers of an earlier one come again, and the steps before go round in
  the same way. An update from step 1000000 on is no dearer than one from step 2 on unless the
  numbers grow at different speeds after different values.
  What can be kept of a stage may differ from step to step: `o1[t] != o1[t-1]` over two values,
  up to a step at which o1 is 1, leaves one value at each. The run plays that, and the
  specification says the stage as it was given.
- **Which outputs change is read off the steps:** where a step is no longer one of the
  older rule, an output changes when no older step after the same past and inputs has its value.
  Outputs that the older rule ties there change together: after `o1 < o2` the update `o1 = 1` changes
  both. It leaves o2 above some o1, so o2 is bound still. After `o1 != 1 && (o1 & o2) = 0` it
  leaves o2 without a rule, and the lines under the update say so.
- **What a past operator remembers is one more output** (`src/revision_memory.h`). `a S b`
  holds at a step where b does, or where a does and it held at the step before, so it is a
  bit told by a step and the values before it. Both rules ask for the bit, so an update
  never changes what it remembers, and it does not count as an output that changes. A rule
  that gave way for one step is back at the next one with all that happened in between. An
  operand is read from the update's step on, as the rule around it is: `a S ([t > 0] && b)`,
  in which a specification that looks back is run, is `a S b` there. The text left has no
  bits in it: the operator stands there again. Each group of outputs is
  said by the statements given about it, but for the steps at which they give way, since a
  group of its own would repeat what the others ask of the bits.
  When every valuation of a step preserves the truth already reached,
  `fold_run_history` keeps that truth directly. For instance a trigger whose
  right operand holds for every input stays true.
- **The text says what was there, but for what changed** (`src/revision_rule_codes.h`): where
  the update is met by a few inputs and values played, the older text holds except there, and
  what holds there is said beside it. The specification then grows by what an update says.
  Of the formulas given, that one is kept which says something else at the fewest inputs and
  values played, and it loses what counted only there: after ten conditions, however often each
  of them comes again, the text has ten.
  What is asked there is put together from the comparisons of the two rules. The bits of the
  values are the last resort: the text of `o1 = o2 + 1 && (o1 = i2 || o2 = i2)` in bits fills
  pages.
- **A goal of the update** is no step, so the rule does not speak of it. One that the rules
  left meet by themselves stays unsaid. Where they never meet it, the update is taken with the goal at one step, the first at which a
  program can meet it (`src/revision_goal.h`), and what gives way is told as before.
- **What the update says after every value stays,** also after one from which it cannot be
  kept: a later update can lead there.
  So an update says nothing new only where the rules stay as they are after every value. With
  `o5[t-1] = 0 && o5[t] = 0`, "o5 stays as it was" is new: it goes on after an `o5 = 1`.
- **The result is a rule again.** It depends on the values played and not on when a rule
  was broken. There is no list of older updates and no order of their age.
- **The run plays the result as it stands.** Each group of outputs gets a player of its own
  (`strategy_of_rule`): at a step it takes values that the body allows, one output after the
  other. No game is solved: the body holds only steps after which it can be kept, and
  the values played are asked once, whether it can begin there. The next update reads the
  same bodies, so nothing is written down and read back in between. They are formulas: a
  constant that an update brings changes nothing in what is kept.
- **Numbers are looked at as their bits** (`src/revision_rule_codes.h`), values of an algebra
  without atoms as sets, other values as formulas. The rule is the same and asks all three the
  same questions. Bits are there for
  long ways: `o1[t] = o1[t-1] + 1` over 32 bits, updated by `o1 != 5`, comes to the 5 after up
  to 2^32 steps, and which value after 4 puts off the next change the longest is
  known only at the end of each way. Where no input is read, many steps are one relation
  between the values before and after them, and two of them put together are twice as many
  (`src/revision_rule_bits.h`), so 32 rounds are enough. The same holds where inputs are
  read and leave the rule one step each, as in a counter that goes on only where an input is
  1: the inputs alone choose the way until something has to change. How long that can be put
  off tells the values apart first. Where the outputs can choose as well, the worst input
  depends on what is played, and each round looks one step further. The result is said
  in the comparisons of the two rules where they are enough, else in bits, and is read back
  before it is used. Formulas take over where the diagram of the bits gets too large, as
  with products of wide numbers.
- **Sets are looked at by what they have in common.** All that comparisons can say of values
  of `sbf` or `tau` is which cells of their Venn diagram are empty (`src/set_cells.h`): with
  a constant a, `o4[t] & i4[t] = a & i4[t]` empties the cells inside i4 in which o4 and a
  differ. As each part of a set that is not empty can be cut in two, "for some value of o4" is
  said by the cells of the other values. So a region is a diagram with one variable for each
  cell. Two constants can leave a cell empty for good, which is asked once when the rules are
  read. The text of a region is put together from the equations that hold in all of it, and a
  constant in it can be one put together from those of the rules: after a hundred updates of the
  form `o4[t] & i4[t] = a & i4[t]`, each with another a, it speaks of the last a and of all of
  them together. The constants count by the atoms they make, k values telling 2^k of them apart.
  n values have 2^n cells, so where a comparison ties more than eight, one spare among them,
  formulas take over.
- **Values that are only compared as a whole have a number each**: where all that is said of
  them is `o4[t] = a`, `o4[t] = i4[t]` or that these are not equal, nothing cuts a value in two.
  0, 1 and each constant have a number, and there are as many more as values can stand beside
  them. So a hundred updates of the form `G (i1[t] = k -> o4[t] = a)`, each with another a, need
  seven bits for a. An order of choice, which a union asks for, looks into the values, and reads
  them as sets.
- When choosing constants, `values_nearest_to_0` keeps the condition with
  each accepted value in place for the next choice. In an atomless algebra,
  when the equations leave the full range and the inequalities rule out 0,
  a unary conjunction has no least value. A successful trial of 1 then
  settles the choice before the rows of the generators are formed.
- **An update costs what it touches.** `G (i1[t] = 3 -> o1[t] = 5)` asks nothing where i1 is not
  3. Where neither rule reads a step before, every step is by itself, so nothing changes there.
  A long older rule is then revised only for the inputs for which the update asks something, and
  simplified as it is for them (`rule_revised_where_asked`): after a hundred such updates it says
  `o1[t] = i2[t]` there, as at the start.
- **Goals beside the rules** come after them: the rules are revised as if there were no
  goal, then a goal stays where a program can promise it beside the result. Else the same
  update would leave other rules behind for a goal on an output of its own. `G F A`,
  `G (A -> F B)` and `A U B` are goals here as `F A` is: a statement that asks for something to
  come, kept as a whole or lost.
- **A union takes the side that leaves the most** (`src/revision_union.h`). `{ A } | { B }` is a
  program of A or one of B. Which one is an output more that never changes from the update
  on and that nothing running speaks of. Each side asks something only where it is the one,
  so the rule above tells the sides apart by itself: where o1 = 1 and o2 = 1 run,
  `{ G (o1 = 0 && o2 = 0) } | { G (o1 = 0) }` is the second side.
- **Sides that leave as much are all kept.** The specification then holds its rule in several
  ways, and shows as the union of them. The next update meets every way: which of them ran is
  a choice like the side of the update, and free too, since the specification never said which
  one it was. The steps just played ask that some way is chosen, and no more. But each step
  marks the ways that it breaks (`rule_ways::broken`), and an update meets these only where no
  other way can go on. After `{ G (o1 = 0) } | { G (o2 = 0) }` played o1 = 0, the update
  o1 = 1 goes on with o2 = 0, and no rule gives way. A way can go on when it and the update
  have a common play from some step on for some inputs. So one that gives way at a few steps
  can, and a way that a step has broken does not take its place for leaving more.
  The update and the rules of the memory bits hold from the first step of the
  continuation. Only the older rule can wait. In particular, `O ([t = 0])`
  starts true and stays true, even though its last equation alone would let
  it stay false.
  What a way remembers through a past operator is read from the step that the way came with
  (`rule_ways::from`), and carried along as for the rules that run when the run drops steps.
  The bits of all ways stand in each of them, since what was played tells them, whichever way it was.
  A way whose memory hangs on an input that no step has read is dropped. Reading that
  input for its sake would make a run ask for more than the way it plays needs.
  What a way asks after values from which it cannot go on is read off its own nearest values,
  never off another way, which can have nearer ones. An update that asks nothing new of any
  way leaves the one that runs.
- **What is played of several ways** follows the order of choice, as at any step that leaves a
  choice. Each way has its first answer to a step. Where these differ for the first time, for
  the least values before and inputs, the way with the first one is played. An answer that
  meets a wish of `output-prefer` comes before one that does not. So neither the
  order of writing nor an input that did not come decides. Playing whichever way has the
  first answer to the input at hand would be a program of neither side: with
  `{ G (o1 = i1) } | { G (o1 = i1') }` it would play 0 for ever.
- Another way would be to try the sides in the order written and take the first that has a
  program. A side that breaks a rule for good would then go before one that breaks none.
- Each side is prepared by itself. A normal form of the whole also has what two sides say
  together: 3^n statements for n unions, and none of them says which side it is of.
- **A goal of the update** has to be met. Where a program can promise it beside the result,
  nothing gives way for it. Else the older rules do, and only at one step: the update asks
  its goal at the first step at which it can be met for every input
  (`revision_rule::once`), and is a rule with first steps of its own then. That step is
  the next one in most cases. Waiting longer could spare a change where an input
  comes that meets the goal by itself, but no program could tell how long to wait.

A goal of the update with another temporal operator in it, a rule that a step and the values before it do
not tell (a fixed step that is read again and again, `(G a) || (G b)`), and formulas whose
quantifiers do not go away are revised as the rest of this page says. So is the way that runs of
rules that can be kept in several ways, where a goal speaks of their outputs.

## Why this operator

**The update holds without conditions.** Whoever sends it has to be able to rely on
it. The other direction, "the old specification unless", would let an old rule veto a
new one.

**The old specification gives way at a step, not for good.** The simplest revision
drops the old clause when it conflicts anywhere. In the example `o1 = i3` would be
gone because of one value of `i3`. Specifications here grow by many small updates of
people who do not know each other; each of them would delete the work of others.

**At a single step nothing keeps more.** Among all step formulas that
imply `psi` and have an answer wherever `psi` has one, none keeps `phi` on more inputs.

## How it is put together

**The specification is a list of parts.** Clauses that share an output form a part.
An update touches only the parts it shares an output with; the others play on as
if there had been no update, goals and clocks included.
The revision operator makes the groups from the clauses of both sides (`pwr_revise_bodies`): an
update of two outputs that has no answer beside the rule of one would else let the
run off the rule of the other at that step as well.

**An input that no step read did not matter to the rules that ran**, so any one value says
the same for them. They have 0 there everywhere: where a past operator of theirs reads the
steps before (`sample_at`), where their text names a step already played (`played`), and among
the values a new game starts from (`prior_of`). Without a value the game would start afresh
and ask nothing for as many steps as it looks back. For the update such an input can matter,
so it is not 0 there but every value (`whatever_was_not_read`).
The same walk (`reads_before`) finds the samples the update asks for when
revising a rule and when starting its game. The equations of the memory bits
stand on both sides of a revision, even for a sample only the older rule reads.

A candidate whose first steps read an input that the update asks for and the run did not read
is decided by the forms with those steps written out. Its own game would start from values of its own
and ask nothing there, so it is not played once the form that leaves the unread
input out is refuted: it asks more.

**The normal form keeps the parts of the text**, for whoever reads it back: `o8 = i2` and
`o1 = i2` have the normal form `o1 = o8 && o8 = i2`, which is one part, and so can `o8 = i2`
beside `i2 = 0 || o1 = 1`, written as `o8 = i2 && (o8 = 0 || o1 = 1)`. Which rule gives way does
not depend on it where a rule is updated by a rule: the groups there are those of the meaning.
The revision operator goes by the clauses. So where a clause of the normal form names outputs of
two parts, each part is normalized on its own (`normalizer_keeping_parts`), in the
value of `u` too. Making the
normal form name the input instead was the other way. It is a rule about spelling that
every later rewrite would have to keep, and it does not help where the common term is
no input. A guard of time constraints around several rules (`[t <= 0] || (A && B)`, as
the start at step 0 writes it) is given to each of them (`clauses_behind_guard`), and so
is a guard within that guard: with one rule that reads a step back anywhere, the start
writes its own around a guard of the author.

Parts normalized on their own still start together. The `always` statements of a
specification start at the deepest step back that any of them reads, and one literal of
the text can hold that start for all. In `(o1[0] = 0 || i1[0] = 1) && G (o1[t+1] = 1)`
the rule is read as `o1[t] = 1` from step 1 on; the literal that says "from step 1 on"
names no output of the author and is a part of its own. `always` statements that stand
beside each other are joined again. But the part of `o1` has a disjunction as its normal
form, `(G (o1[0] = 0 && o1[t] = 1)) || (G (i1[0] = 1 && o1[t] = 1))`, whose disjuncts
start where they read: at step 0, where the first asks `o1[0]` to be 0 and 1. So such a
part gets the literal too. An update gets none: at its first step the past is there.
Neither does a specification that takes updates: with the literal in two choices, an
update of one can take the other away. Its rules are delayed one by one, each with its
first steps written out (`delay_alone` in [time.md](time.md)). Where they are
not, such a choice may still be refused.

**A rule for a step that is over leaves.** `[t = 3] -> o1 = 1` says nothing from step 4
on, and a rule for one step that is sent again and again would make the text longer each
time. Before a revision each comparison of the clock with an earlier step is replaced by
its value (`pwr_without_past_constraints`) in the continuation.

**The first steps of a revised rule.** The text on `this` and the strategy
of the continuing run start the revised stages at the step of the revision.
The first of the remaining stages says nothing about the steps before it.
For example, an update at step 1 can set a counter to 0 there and have it
count from step 2 on. Quoting that rule leaves step 0 open.
For display, `written_step_guards` joins the two bounds of a one-step
stage in a single equality, as in `[t = 1] -> o3[t] = 0`.

After `reset` every rule in force starts at step 0 with the clock it was
written with, including its fixed steps and deadlines. Where two rules
ask for different values, the newer rule decides.

`keep_initial_stages` keeps independent statements, including goals,
on their own clocks. A rule known to ask the same at every step needs
no scan for clocks at the next update. With just the update's clock,
the stages already computed for the run can be counted from zero when
they do not depend on inputs read before the update. For successive rules
opening at the same step, the first body and the repeating body stay
apart until reset. Where the clocks cross, the rules meet at step zero
while both bodies are available. A fixed read that the revised stages
cannot express makes reset fail before it changes the run.

Reset plays the running specification from step 0. As in the README,
“The time of an update”, step 4 of an update received at step 2 remains
step 6 of the run. Reset checks missing reads as `run` does
(`start_at_step_zero`) before
replacing the strategies or clearing the history. A star on a relative
read keeps the guard for the beginning of the run even when the update
has the sample.

A step still to come that a rule names, as every rule does right after an update about the
next step alone, is written as that step's own (`[t != 3] || o1[t] = 1` for `o1[3] = 1`).
As `o1[3] = 1` it would be false for ever once a later update overrules it there, and the rules
beside it would be lost with it. A part that still asks something and does not reach the
game makes the update refused.

**Goals the values played rule out.** A part is revised from a start of its own, so a goal stays
there that no program can meet any more after the values played: with `o2[1] = 0`, the update
`o2[t] = o2[t-1]` leaves `F (o2 = 1 && o3 = 1)` no witness. When that is found, the update alone would
follow, without the other goals of the part, `F (o2 = 0 && o3 = 1)` say. So the game of the revised
specification is asked in its place. It starts from the values played and gives up only the goals
that cannot be met.

**An update that names a step** (`o1[2] = 3`, `[t = 2] -> o1[t] = 3`) can refute a rule with
memory for good, although it speaks of one step: `o1[t] = o1[t-1] + 1` and the update have
no common run, so "phi and psi" is no alternative, and the rule would be lost. The rule is
therefore asked at every step but the named ones where the two conflict
(`pwr_free_where_named`). That alone gives away too much. A run can prepare for a step it
knows of, and with `o2[t] = o1[t-1]` running it keeps the rule through `o2[2] = 1` by
playing `o1 = 1` before. So the game is asked for the whole rule first, and for the one that
gives way at the named steps only where that is lost. Always freeing it is
simpler and breaks rules without need; always asking it whole loses them.
The running rules can name a later step too, as an earlier update leaves it: with
`o5[2] = 1` and `o8 = i5` in force, `o5 = o8` holds with both at step 2 where i5 is 1, and
the old rule of o5 may hold with it nowhere else. Those steps are cut in the same way, or
the conflict at the others would take what was asked of step 2 along.

**Rule by rule, as they are written** (`src/revision_by_rule.h`, the option
`revision-by-rule`). `o1 = i2 && o2 = o1 + 1` says after every past that o2 is i2 + 1, so by the
meaning o2 stays that where an update changes o1. Who wants o2 to follow the new o1 asks for the rules
as they are written, and only the text has them. The run keeps that text from one update to the
next: the rules of outputs that nothing changed as they were typed, and in place of the
others what the update made of them. Where it made that by the meaning, no text is left of the rules
it changed, and they are revised by the meaning from then on. A specification that does not
define its outputs one after the other is revised by the meaning too.
A rule as written ties its outputs: `o1 = 0 && o2 = o1` runs as two parts, `o1 = 0` and `o2 = 0`,
and an update of o1 reaches both. The sides of a union tie theirs in the same way.

**The game plays every revision.** Its candidates are whole formulas, strongest first:
what the rule above leaves, or both; the operator as one formula; the update alone. A
candidate is decided as a whole, so "psi where phi had an answer" is no candidate: taken
alone it would be the update, played at every step.

An update is applied only when it has a program *from the values the run played*, not
only from a start of its own. When reading the steps played leaves `F`, the run
reports that refusal before deciding which rules the update touches. For example,
one earlier zero rules out `G H (o1[t] = 1)` whatever rule produced the zero.

**A question after given steps** (`realizable U after H`). The question is the one a run
asks of an update, so it is asked there: a run that asks nothing is given the values of `H` as
the steps it has played (`begin_after`), and `can_extend` answers. A second way was to write one
formula, `inputs of H -> (outputs of H && U shifted)`, for `realizable`. It has the same
answers and serves to check them, but it needs its own reading of time constraints, fixed steps
and values that are missing, and the two would come apart. The tests hold answers found that way.
What an update was refused for tells the verdict: no program is `F`, and a value that was not
given is an error, since the answer could be either.

**What an update would break** (`preview`). A run keeps the statements it was given as they were
given, beside what it plays (`given_`). The question compares formulas: for each statement
about an output of a part the update changes, "the step formula of the revised parts, and not the
statement". Where that can hold, and "today's parts, and not the statement" cannot, the
statement loses the step, and the outputs are projected away to say where. Asked this way the
answer does not depend on how a part is kept, and the
steps and the updates pay nothing for it but the kept texts. To record at each update which rule
hides which would be cheaper to read, and would answer for rules only. A statement or a part with a
goal is compared along whole traces instead, and gets no condition. A goal that reads ahead starts
later than it is written; it shows with a time constraint in place of the hidden stream that marks
this (`without_warm_up_marker`): `sometimes o1[t+1] = 1` as `F (o1[t] = 1 && [t >= 1])`. A warning at every update was
left out: an update that replaces an older one is the normal case.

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
  that reason is kept as its normal form (`asks_before_its_lookback`), not one that asks
  nothing at the first steps of the update either. A definition it
  calls is read with its body: `p()` is the update its body is. A union, a complement or
  a symmetric difference is kept so when one of its operands is. Its normal form is about one
  trace. Where two complements meet, each may ask for inputs of its own, and that normal form
  says nothing. So each complement is also asked for alone, with the operands that are no
  complement: "none" is said when one of them has the normal form F (`none_by_one_trace`).
  A normal form joins the always statements, and beside `G (once a && b)` it does not see
  that `!(G b)` has no trace. So "none" is said also where the statements of the operands say
  what the complement denies, as their shape shows it (`is_statement_below`).
  So is a value that asks for something once where a step before can meet it
  (`goal_looks_back`): after o1 = 1, `(F (o1[t] != o1[t-1])) && G (o1[t] = 0)` is met by
  the first step of the update, and from step 0 no program meets it. One that is 0 or 1
  whatever the run played is not kept so: `(F (o1[t] != o1[t-1])) && G (i1[t] = 1)` is 0, since
  no program makes an input 1, and a program that asks whether an update is 0 is told so.
  Whether it is so is asked with as many free steps before the value as it looks back
  (`after_free_steps`): a program that has the update after some outputs can play these outputs
  first. An input played before is nobody's choice. Where one is read back, two bounds answer
  (`formula_after_any_run`): a goal that looks back is met at most always, and an always statement
  that looks back asks at least what it asks from step 0. They can leave it open, and then the
  value counts as neither.
  In a choice, `(A) || (B)` or `{ A }:tau | { B }:tau`, the side that has no program from step 0
  would be dropped, and the update would lose what only that side can do. So each side is asked.
  The game starts such an update from the values played, too, unless the running specification
  has obligations nested in other statements (`goal_reads_before_step_zero`).
  Once a step has met the goal it is met for good, also when that step read one before the update:
  otherwise it would stay open for ever, and every later update would be refused because of it.
  A union or a complement brings constants, and their values are chosen for the game from the
  step of the update, before the values played are looked at. So its goals that look back are
  written out there first: `o1[2] != 1 || F (o1[t] != o1[t-1])` (`first_steps_written_out`).
  Trying the values one by one would need the same games, once for each, and could not try all
  values of an input a complement predicts.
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
normal form writes first says nothing about them. Where every operand is a rule, the rule of
the revision makes it, as above. The choice is made from the game of
the revision, before the values already played are put in, so it can fall on an operand
that these rule out: the same candidate is then asked with the operands left, and only
when none is left is it refuted. (The clauses of an `||` are tried in
the order written.) After that the running specification is a disjunction, one part of
which a later update revises by itself, beside the parts it does not touch. `this` and the
printed specification show the expression as written, or say why they cannot.
Each operand reads the steps the run played before the update, as an update that is one
literal does: `{A} | {A}` is the update `A`. A set that is decided by itself has a step 0,
where a read of the step before says nothing (`constant_at_step_zero`). Compiled so for an
update, `o2[t] = o2[t-1]` in a union left o2 free at the first step (`prepare_literal`, `in_run`).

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
- An undecided check is not a refusal. When one candidate is undecided, no weaker one is
  played in its place, and the run says that it could not decide.
- An implication that keeps a part as it was must hold on every trace. Inputs are read
  as outputs there; under "for all inputs" an update that matters for some inputs
  only would count as implied.
- It must also hold after every past (`pwr_rules_keep`), and so must the one whether the
  revised part is the same as before (`compared_after_every_past`). Two rules are the same only when they ask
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
- A rule is asked at the step it speaks of. One that is written about a step before the
  one being played (a rule delayed with a neighbour that reads ahead, [time.md](time.md))
  has its values played already, and is lost to an update that says nothing of it.
- Beside a goal the normal form leaves a statement about fixed steps bare, `o1[3] = 1 && F (o1[t] = 0)`,
  with no `always` around it. It belongs to the always part of its clause (`pwr_always_part`):
  a revision rebuilds a clause from that part and the goals, and what is in neither is lost.
  In an update such a condition gets its `always` before the normal form
  (`conditions_as_statements`), and stays whole: `i3[1] = 1 -> o2[1] = 0` would be two clauses to try
  one by one, and no program can promise the first, i3[1] = 0. The normal form of a value of type tau
  has the two apart already, beside a goal and beside a rule, so clauses that differ in such a
  condition only are joined again (`with_conditions_whole`). That is done by what the clauses
  say and not by their order: two that together leave an output open take no rule from it. When the rules of a part are lost to an
  update of fixed steps and goals, the run says so in a warning, as such an update puts no other rule in
  their place.
- A statement about fixed steps (`o1[3] = 0`) is asked at the last step it names
  (`pwr_fixed_at_their_step`), and at an earlier named step the outputs of the later ones
  are still open (`pwr_free_where_named`). Read as given at a step before their own, they
  let the run off a rule by a value it has yet to choose.
- That implication is asked of one step: where an alternative holds at a step, and one at
  each step before it that the clause reads, back to where the update takes effect, the
  clause holds there, whatever was played before (`pwr_each_step_meets`). An implication
  between the two formulas is not enough. `G (i = 0 && o = 0)` and `G (i != 0 && o = 1)`
  each imply `G (i[t] = 0 || o[t] = o[t-1])`, but a run that plays now the one and now the
  other breaks it. `G o = 0`, new at this step, implies `G (o[t-2] = 0 || p[t] = 1)`, but
  `o` may have been 1 two steps ago. `G ([t > 1] -> o[t] = 1 && p[t] = o[t-2])` implies
  `G o = 1` only from step 2 on, while an update at step 0 asks `o = 1` at step 1. And the
  formulas speak of endless runs: `G ([t > 0] -> p[t] = o[t-1] && p[t] = 1)` implies
  `G o = 1`, but a run of it can play `o = 0` and find no next step. A past operator reads
  every step before, which one step does not show: with one on either side, and one
  alternative, the two texts are compared after every past instead.
- New data of a run goes into one of the groups of `interpreter.h`. A copy of a run,
  and the way back from a failed step, would miss it otherwise.

## What is missing

- Whether the rule stays whole is asked once for all steps an update names. Where one of
  them cannot be kept, the run does not prepare for the others.
- An update that looks back to an input the run did not read is applied. Its clause is asked
  for every value of it, and not kept at a step where no output fits them all. (A step the run
  no longer keeps is no such value: an update that can depend on one is refused. Its clause was
  left out there too, and with it all that stood beside the read, a rule that is to hold
  against every later update among it.)
- A goal of an update beside a rule with a past operator does not go by the meaning of a step
  yet.
- In a past operator of an update, a comparison that reads a value the run does not have
  is taken as false, and a negated one as true, so equivalent spellings can differ. It
  should be refused when the update depends on it, as everywhere else.
- A run of a disjunction of `always` statements plays the first one it can keep up and
  forgets the others, so an update cannot fall back to them. The same becomes of a list of
  alternatives with goals, or with an uninterpreted constant, that is handed to the game:
  no one statement is written for it.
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
the `always` part. A goal `sometimes A` of an update waits only where the older rules meet it
by themselves ("When rules are updated by a rule"). Expect this to change. Please do not
build anything that relies on which goals survive an update.

## Where it is checked

`tests/repl/commands/test_repl-revision_*.cmake`, each with the expected outputs
derived from the operator in a comment;
`tests/unit/test_pointwise_revision.cpp`, `..._matrix.cpp`;
`tests/integration/test_integration-pointwise_revision.cpp`.
