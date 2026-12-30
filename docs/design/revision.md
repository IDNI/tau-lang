# Revising a running specification

Code: `interpreter::update`, `plan_update`, `plan_data_game_update`, `pointwise_revision`
in `src/interpreter.tmpl.h`; `src/revision_rule.h` and `src/revision_rule_text.h` for a rule
updated by a rule; `src/pointwise_revision.h` for
nested temporal operators; the data of a run in `src/interpreter.h`
(`run_revision`). The user's view, with every case, is in the README, [Pointwise
revision](../../README.md#pointwise-revision).

**With goals** (`sometimes`, `until`) the code keeps what "Goals beside the rules" and
[Revision with goals](#revision-with-goals) say; that part may change. Read them before you
build on it.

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

`step_choices::answered` gives the values played after which a region has a step
for every input: some outputs for each input. `leads_to` asks the same of the next
step and reads it as a condition on this one; survival and cost both use it. At a stage
boundary `rule_cursor` advances the written rules and their regions alike.

- **The groups are those of the meaning:** a rule falls into groups of outputs where it says
  the same after every past as a conjunction of one rule for each. `o8 = i2 && o1 = i2` is two rules in every
  spelling, so an update of `o1` leaves `o8` alone. A step after which the rule cannot be
  kept is left out first: "o1 was 0 a step ago, and o1 or o2 is 1" is `o1 = 0` and `o2 = 1`.
  What is left counts after all values before, also after those that no program comes to:
  with `o1 = 1` and `o2[t] = o1[t-1]`, o2 is 1 in every run, and it follows o1 when an update
  makes that 0. Another way would be to take what the programs play alone. Then a display
  that was only ever seen beside its counter would lose it at the first update of the counter.
  With no outputs there is one projection, onto the empty set. It can still restrict
  the inputs or their past. For `[t = 0] -> i1[t-1] = 1` the last played input
  decides the first step. For `[t = 0] -> i1[t] = 1` the environment can break
  the rule immediately. Only a projection that asks nothing drops out.
- **Within a group** `revision_rule::update` first asks whether both rules can
  last for every input from this past. If so, it keeps their joint lasting steps.
  Otherwise, for the input at hand, it prefers a step after which each rule can
  be kept on its own. It minimizes total changes for the worst inputs, then
  changes now, then at the next step, and so on. What is alike in all of this stays, all of it. The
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
  specification says the stage as it was given, also where the older rule holds again after it
  and beside what the update says of other outputs.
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
  If the value h just before the update still depends on future steps,
  the rule keeps h where it is used. At every later step h refers to the same
  start. For example, an eventuality from that start is now `O b || F b`.
  With the past counted afresh from the update, `a S b` becomes
  `(a S b) || (h && H a)` and `a T b` becomes `(a T b) && (h || O a)`.
  Nested values share their formulas. No list of joint choices is needed.
- **A choice that the inputs of the first step settle is one rule.** What an input was at one
  step is true or false for good, and it is known before any output of that step is chosen. So
  the update `i1[0] = 1 || G b` says `G (i1[0] = 1 || b)`, and a bit of the kind above remembers
  the comparison (`past_as_outputs::choices_as_rules`). In general the sides are A1 && G c1,
  A2 && G c2, ..., where each A speaks of inputs at the first step of the update alone. They are
  the one rule `G (A1 && c1 || A2 && c2 || ...)` where of any two sides one asks all that the other
  does, or their two conditions exclude each other. Such sides are not tried one by one: no
  program can promise what an input will be, so `G b` was taken for good also where i1 was 1.
  Of every other choice between rules the sides are tried in turn, and so are those of an update
  that has a goal beside the choice, or a clock that decides whether a step before is read.
- **Every way to keep one side of each choice is tried**, with n choices of two sides up to 2^n:
  in the order written, first each with its goals, then each without them, and last the rules
  without the choices. The next one is built when those before it have lost, so many choices cost
  nothing where the first way has a program. No way can be left out because some of its sides had
  no program with the update: the operator gives way where all sides kept have no answer
  together, so with more of them it can ask for less. Where one of them cannot be built, what
  keeps less is not tried, and the update is undecided unless another way has a program.
- **The text says what was there, but for what changed** (`src/revision_rule_codes.h`): where
  the update is met by a few inputs and values played, the older text holds except there, and
  what holds there is said beside it. The specification then grows by what an update says.
  Of the formulas given, that one is kept which says something else at the fewest inputs and
  values played, and it loses what counted only there: after ten conditions, however often each
  of them comes again, the text has ten.
  What is asked there is put together from the comparisons of the two rules. The bits of the
  values are the last resort: the text of `o1 = o2 + 1 && (o1 = i2 || o2 = i2)` in bits fills
  pages.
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
  same questions. The counter `o1[t]:bv[32] = o1[t-1]:bv[32] + {1}:bv[32]`, updated by
  `o1[t] != 5`, comes to the 5 after up to 2^32 steps. Where no input is read, many steps
  are one relation between the values before and after them, and two of these put together
  make twice as many steps (`src/revision_rule_bits.h`), so 32 rounds follow the counter to
  its end. The same holds where inputs are read and leave the rule one step each. Before
  either, some steps are taken one at a time.
  How long a change can be put
  off tells the values apart first. Where the outputs can choose as well, the worst input
  depends on what is played, and each round looks one step further. The result is said
  in the comparisons of the two rules where they are enough, else in bits, and is read back
  before it is used. A failed diagram leaves its warnings. `on_regions` can retry
  numbered values as sets, then use formulas. A completed search that finds no
  suitable step ends the search. Whether a region is an equality of two values is told by
  the diagram of that equality only where their bits stand together: at two steps of one stream,
  or where comparisons tie the two streams. Else the region itself is asked (`says_equal`): the diagram of the equality has
  about 3 * 2^n nodes at n bits then, where that of `i1[t] = 0 ? o4[t] = 0 : o4[t] = 1` has
  about 2 * n.
- **Sets.** `src/set_cells.h` represents a region by the empty and nonempty
  cells of the Venn diagram, with one variable per cell. Eliminating an
  output projects the region onto the remaining values. The rules are
  checked once for cells the constants leave empty. The text of a region
  is put together from the equations that hold in all of it, and a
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
- **A union of rules** (`src/revision_union.h`). Revision chooses a side that
  preserves the most. A hidden
  output records the choice for the rest of the run under this revision.
- **Equally good sides are kept.** The specification shows their union.
  Each step marks the ways it breaks (`rule_ways::broken`). A later update
  reconsiders broken ways only if no unbroken way can continue. A common
  continuation from some step on for even one input sequence keeps a way
  in play. An undecided check does too. After `{ G (o1 = 0) } | { G (o2 = 0) }`
  played o1 = 0, the update o1 = 1 can continue with o2 = 0.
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
- A specification that reads a step the run has no value for is 0 where no program can keep it and
  1 where every program does, whichever truth its comparisons have there
  (`same_for_every_choice`). A side that is 0 goes. Any other one leaves the update refused.
- **A simple goal of the update** must be met. A goal is no step, so the rules do not
  speak of it: one that the rules left meet by themselves stays unsaid (`pwr_rules_keep`).
  Where they do not, the goal is asked beside the result (see "Goals beside the rules"),
  and only where that has no program is the update revised again with `sometimes A`:
  `rule_meeting_goal` adds A to it at the first step at which a program can meet it for
  every input. This turns the update into a rule with first steps of its own. Waiting longer could spare a change
  where an input comes that meets the goal by itself, but no program could tell how
  long to wait.

A goal of the update with another temporal operator in it, a rule that a step and the values before it do
not tell (a fixed step that is read again and again, `(G a) || (G b)` where neither asks all that
the other does), and formulas whose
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

**From the update to the next step.** In `interpreter.tmpl.h`, `plan_update`
checks names, types and reads. In `plan_data_game_update`, `revision_input`
selects players by output, types the update against the whole run and reads
each selected player's history from its own start. Only then can it split
the selected rules into clauses. A player can hold several independent rules.
Unaffected players keep their clocks and goals. The pointwise operator groups
the clauses of both sides by output so a conflict on one output leaves the
rules for the others in force.

**An input the run skipped.** The rules that ran allowed any value there,
so `sample_at`, `played` and `prior_of` can use 0 for them. The update may
depend on the input. `revision_steps` finds which samples its own text reads
on the game clock (`reads_before`). The memory equations that both sides share
do not count by themselves. `account_for_unread` for rules and `first_steps_written_out`
for whole candidates require an answer for every possible value. A running
rule can give way at that step. If no output meets the update for all
values, the run refuses it. An update that depends on a step the run
dropped is also refused.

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

A specification that takes updates has its rules delayed one by one, each with its
first steps written out (`delay_alone` in [time.md](time.md)).

**A rule for a step that is over leaves.** `[t = 3] -> o1 = 1` says nothing from step 4
on, and a rule for one step that is sent again and again would make the text longer each
time. Before a revision, `pwr_asked_from` decides comparisons of the clock that have
stopped changing. Where this would expose a read of a previous step, the boundary
that opens the read stays in the statement, along with what the rule asks before it.
For example, a copy can give the first value that the next stage reads back.

**The first steps of a revised rule.** Both operands of a revision use
the run's clock. The strategy enters the stage containing the next step.
Goals, memory and unions use the same boundary (`rule_cursor`). At the
end of a finite stage the next one starts with its full duration. The
last stage repeats.
The text on `this` keeps the guards of the rule. Where neither statement
asked for an output at a step already played, the revision leaves it open.
For example, an update taking effect at step 1 can set a counter to 0
there and have it count from step 2 on. Quoting that rule leaves step 0 open.
For display, `written_step_guards` joins the two bounds of a one-step
stage in a single equality, as in `[t = 1] -> o3[t] = 0`.

Resetting the interpreter starts the revised specification at step 0.
An update written to `u` at step 2 starts at step 3. Its step 4 remains
step 7 of the run after reset. Reset checks missing reads as `run` does
(`start_at_step_zero`) before replacing the strategies or clearing
the history. A star on a relative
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

`update_candidates` keeps the first occurrence of each candidate in order.
Only a refutation permits dropping a goal. A failure opening streams ends
the search even when weaker candidates remain. `update`, `can_extend` and
`preview` take one way, `check_update_`, with the same session and rollback.
Only `update` installs the winning plan, and only `preview` also asks which
statements give way. `can_extend`, and the weaker reading of a division that
only explains a refusal, ask for the verdict alone: the winner's game is
decided, but no program, provider or written text is built for it.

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
later than it is written, and shows with the time constraint that says so: `sometimes o1[t+1] = 1` as `F (o1[t] = 1 && [t >= 1])`. A warning at every update was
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
- `always ([t = 0] -> o1[t] = o2[t-1])` as an update asks for the
  previous output at step s+1. As a constant of type tau it asks the same of the value
  before step 0. That value belongs to the past, for each of which the constant is a set
  of its own ([tau_algebra.md](tau_algebra.md)), so the constant is neither 0 nor 1.
  A fixed or moving lookback reads the same free past in a comparison of constants.
  Every assignment to those steps extends to a nonempty history, and every history
  supplies one such assignment. On the way to `u`, the run marks fixed and
  moving lookbacks, past operators and the clock of the run, including reads
  in definitions (`reads_steps_before`).
- **The move and its update.** This implementation takes the inputs as
  they arrived and chooses the outputs and the value of `u` together
  whenever a move agrees with the comparisons it brings about.
  At step s, step -1 of the update reads that very move. Thus `u[s] = 0`
  means that no program starting at s+1 meets the update with that move
  and the earlier steps fixed. A preference orders only moves that meet
  the rule with their own update. The same convention applies to 1,
  equality and inclusion, and to each part of an expression that flows
  to `u`. An input skipped at a step has one unknown value there, shared
  by every read of it. One program must work for every such value.
  All inputs and outputs already played keep their values.
- **When no move agrees**, this implementation leaves only the current
  outputs open in each comparison because an outside offer must never
  stop a run that could go on. Thus `u[s] = 0` holds if no choice of
  those outputs admits a program, and after the move revision checks
  the offer against the values actually played.
- `choose_update_move_` gives each output read at step -1 a parameter.
  For a comparison of such outputs alone, its truth divides the moves
  into two parts. A test involving future play asks for the condition
  under which the game has a program. A stronger question can establish
  a win on some outputs and a weaker one a loss on others. Keep the
  conditions on the outputs even when the answer at the first sample
  is inconclusive (see [the tau algebra](tau_algebra.md)).
  For instance, an adversary can keep all the bits of a word set.
  Then `(o1[-1] + 3) & i5[t] = 0` is guaranteed precisely at five
  on three bits. A loss at one leaves five available.
- A condition used on **both** sides of a comparison must describe
  every winning assignment. Giving a past tester to the player can
  force it to predict future inputs. A win then suffices to exhibit
  a program. Only a condition covering every assignment settles the
  entire comparison this way. Otherwise the game hides those testers.
- If the outputs at one step never constrain another step, ask whether
  every input window has a reply. All reads of earlier inputs are
  available to that reply. The clocks divide the steps into stretches
  with identical requirements. For example, on a word of width n,
  `o4[t] * o1[-1] = i5[t-1]` can answer every future input exactly
  when the multiplier is odd. Every odd word has an inverse modulo
  2^n and an even multiplier cannot give one. The input already read
  still applies to the update's first step.
- **When a part can go.** Ask the player with the answers of that part.
  If its first move misses the part, intersect the part with the whole
  relation of winning moves at the current vertex. Only an empty
  intersection rules out the part. For example, an offer `o1[-1] != 0`
  separates zero from all nonzero words. If playing one or three would
  prevent a future two, the nonzero part of a two-bit word can still
  contain two. Preferring one and getting zero back says nothing about
  whether two is possible.
- A guessed answer has no such authority. Where the decision procedure
  leaves a question open, separate the player's comparisons on those
  outputs, the wishes and the zero tests of expressions in the offer
  that depend only on the proposed outputs. For example, adding five
  to a three-bit word makes zero at three. That can settle a masked
  comparison for every future trace. Check a proposed move against the actual
  offer. If its answer differs, the same outputs may win on another
  edge. Ask the player again with the proposal and with the original
  sample, each with its own answers. A later undecided search for a
  better move leaves a confirmed move and its position available.
  This includes a solver timeout during that search. The command's own
  limits still apply. A step without any output to try keeps its report.
  The remaining limitation for questions with no symbolic condition
  is described in [the tau algebra](tau_algebra.md).
- `moves_at` follows the inputs from a copy of the player's position,
  including its history, layer and outstanding goals. The relation keeps
  simultaneous outputs together. Independent players contribute one
  relation each on the run's clock, with separate private bits. The
  solver supplies a witness of the intersection. Fix its outputs named
  in the part and let the player complete the move and follow the edge.
  If another comparison comes to light, refine the part before using it.
  Only the chosen move advances the player.
- A preference counts as kept when the comparison succeeds on the
  actual move. An undecided wish counts as unkept. Save the best move
  and its place in the strategy. A further part needs a move that
  improves the first wish where its answers differ. Starting with F
  after the last wish, work backwards. A wish already kept must hold
  together with an improvement later. A missed wish may hold itself
  or leave an improvement later. Intersect the remaining parts with
  this condition before asking the player again. For `o1=0,o1=1`,
  once zero wins, the condition requires both equalities and no further
  part needs a play. An uncertain bound leaves the search open.
- The interpreter uses
  `update_literal_at_step` both while choosing the move and when reading
  the committed update. The reader lives only for that question. A window
  in the strategy can omit a step that a proposed value reads, so it
  cannot serve as a key for remembering the move.
- A goal may read an earlier step. After o1 = 1,
  `(F (o1[t] != o1[t-1])) && G (o1[t] = 0)` is met at the first step of
  the update. A goal once met stays met.
- The reader of a step precedes every lookup of a decision about a
  free past. An ordinary lookback with a single witnessing path and
  no past operator or run clock can use the free samples of a constant
  when the run supplies no values for it. A history still unspecified
  that needs a common prefix uses `after_any_run` on the set and its
  complement respectively. Its trace holds the last steps of a run, as many as are read back
  and one at least, and then the update, so the fixed steps and the clock of the update
  are those of the trace, moved. An input that is read back is an output there, since
  any value can have been played. What a past operator said at the last step of the run
  is a bit played before the update, and the clock `run` is a counter that stays at its
  largest value. A run that ends so is played beside the update. Two complements in
  one intersection are broken on two inputs after one run. A run that suits the signs of
  the past operators best is tried first, with its bits written as T and F and with each
  complement asked on its own. Where it gives no program, what was played is the value of
  hidden constants. A past operator that compares a step of the run with a
  later step of the update has its bit at that later step. A program can choose the run
  by it, so such a value can be 0 and count as not 0. Before all this the
  update is asked after the shortest run, of as many steps as are read back and one at
  least, whose past operators are read on the trace; what has a program there is not 0.
  Where lookbacks alone read the run, a run that played 0 everywhere is asked first
  (`has_program_after_zeros`). Its values are written into the text, so the update keeps
  its own steps. A set of four rules without three others took 0.1 s so, and more than 8 s
  one step later on a trace. Without a program there the shortest run is asked.
  The membership diagram of the translated set gives one intersection at a time
  (`emptiness_by_choices`). After a longer run the statements of one intersection
  that read the clock are one game, whatever streams they have. The walk asks
  first about the signs forced on every path. For example, `a & b & (c | d)`
  is 0 where `a & b` is. When going through alternatives, ask the
  shared requirements before the first full choice.
  Several complements are one game on the
  trace, with the states of them all, so they are left to the longer runs where no past
  operator holds more goals than there are complements.
- One bit tells what a past operator said only where it holds no statement about the
  future, as `O (a && F b)` does. So for a longer run an update is written without that
  first (`past_apart_from_future`): `O a && F O (b && O a)` says the same, and n goals
  take n + 1 bits. `(G a) S b` is `b || G a && (a S b)`, and what comes again and again,
  as in `O (a && G F b)`, says the same at every step and stands beside the operator.
  `G` over what stays true once it is true, and `F` over what stays false once it is
  false, are left out, so `G F G F b` is `G F b`; with a bit for each of its goals, n
  nested goals have 2, 3, 5, 8, … cases.
  `O (a U b)` is `O b || a U b`: an until that began in the run is met there, or it is
  still owed, and then it holds now. `H (a1 U (a2 U … b))` for n untils one inside
  another asks for one of them alone, the innermost that is owed: after a step with b it
  is the first, and after another one the next whose `a` held there. So n + 1 bits say
  which. At the first step of the update a past operator is not kept either. `a S b` is
  `b || a && c` there, with c for what it said before.
  The shortest run needs no bits, and the update stays as typed there. Over an until
  beside another condition, with a disjunction over the future on the left of a since that
  has a goal on its right, and where two disjunctions with several goals are joined, the
  operator stays, as the other forms can be larger. Then it has a bit for each way in
  which its goals can hold later, each with a copy of all n goals. Those are 2^n ways
  where no goal says anything of another, and n + 1 for untils one inside another, as each
  holds that is around one that does. So the one way that suits the value best is asked
  first. That takes one copy, and where it gives a program the ways are not asked. A value
  of n separate goals in such an operator that is 0 needs them all. What is asked at the
  end of the run becomes a disjunctive form on the way to a game. So a disjunction for each
  goal, as in `F b || O (b && O a)`, would be 2^n of them again.
- A value that only looks back is asked from step 0 first, which is the smaller
  question: where one trace decides it (`step_zero_tells`), it has a program after some
  run if it has one there. Two complements in one intersection are broken on two traces,
  which can begin with different steps from step 0 and have one run before them in an
  update. It does not hold for the clock `run`, nor for every past operator: at step 0 no
  step was played, and before an update one was at least. `{ sometimes [run < 1] }` has a
  program from step 0 and none as an update. It holds for a past operator where the value
  reads no input and no clock, and each stream at its own step alone: such a value says
  the same when the first step is played twice (`first_step_can_come_twice`).
- The candidate game and the choice of constants use the history kept by
  the run. The same ordered players supply statements, start steps and
  prior values. The first player of the right type supplies values from
  before its start, then the run looks in memory and retained history.
  An input skipped by the run has separate handling
  (`first_steps_written_out`). An update is refused when it depends on a step that
  does not exist ([time.md](time.md)).
- Whether an update hangs on a step that nobody played is asked before
  discarding an empty update or committing a revision (`unplayed_steps.h`).
  Each comparison that reads such a step, as it
  was written, is true or false there on its own. The update is refused exactly where two
  choices differ on some trace, as a specification is at its start ([time.md](time.md)). The
  text is written twice, with the choices that make it true most often and with those that
  make it true least often. An operand that counts in both ways, as a side of `<->` does, has
  a free truth of its own in each, one at every step, or one at step 0 where no temporal
  operator stands around it. The two texts agree on every trace exactly where no
  choice matters, and that is one question of validity. It is asked of the text as it was
  typed (`as_typed_`), because the reading of a text folds what says the same of every value,
  such as `o9[t-1] = o9[t-1]`, and a normal form can lose a comparison as well. That text gets
  the types of the run and is told which of its streams are inputs: all traces means all
  values of the inputs too.
- In these two texts the values that the run played stand in their places: after a run of one
  step with `o1 = 0` the update `G (o1[t-1] = 0 || o1[t-2] = o1[t-2])` holds. A comparison
  that misses one of its reads gets no value for the others, which could fold the missing one
  away: `(o1[-1] & o9[t-1]) = (o1[-1] & o9[t-1])` is open for each `o1[-1]`. A past operator
  starts with what it said at the last step of the run. Where it reads a step that nobody
  played, this is read twice too, with each open comparison as false and as true, a `!` before
  it included. A condition has its two sides beside it, `(c ? a : b) || (a && b)`, as it is true
  whatever c is where both are. Below a quantifier a side of `<->` gets a free truth here as
  well. The text that is true most often asks for some of these truths, the other for each: `ex
  x (a <-> x = 0)` is true whatever a is. No list of the choices is written for that, and a
  chain of `<->` has one such truth, however many open comparisons stand in it. Both can speak
  of the first step of the update: `ex x ((x = 0 && o1[0] = 1) || (x = 1 && (a <-> x = 1)))` is
  true with some a, and with each a where `o1[0] = 1`. It is one truth for all x, also in
  `o9[t] = x`: what is written once is one comparison, as at the start of a specification. A
  dropped value of o1, on the other hand, makes `o1[t] = x` true exactly for the x equal
  to that value. Over a future operator it is a formula of the steps to come: with
  `i2 = 1` at the first step of a run where i3 is 0, `O ((i2[t] = 1 || o9[t] = 1) && G (i3[t] =
  0))` says `G (i3[t] = 0)` both times, and nothing hangs on o9. The clock says at which steps
  a comparison misses its read, so the steps before `[t < 1000000000]` ends are one clause.
- **An update that its clocks refuse is not planned.** `G [run >= 2]` has no program at step 1.
  Beside a since of recurring goals the revision would play a game to find that out.
- **A dropped sample has one unknown value.** This is a choice of this
  implementation. A fixed date, a lookback and a past operator all read
  the same value of the same stream at the same run step. Different dates
  or streams can have different values. At run step 2, for example,
  `i2[t-2] = 0 || i2[-2] = 1` holds at the start of the update for either
  value of the old bit. Refuse on account of a dropped sample exactly
  when changing its value changes the truth of the whole text on some
  trace. First vary the comparisons at steps nobody played with all
  samples fixed. Then compare two independent assignments to the
  dropped samples on the same continuation (`unplayed_steps::hangs_on`).
  Agreement in both questions permits any representative in the plan.
- On infinite traces `F G p` and `G F p` have the same truth on every
  suffix. If p reads only moving samples and has no past operator, take
  a suffix beyond the longest lookback. Both the revision and the
  initial position of its game can then ignore the old samples for
  this goal. A fixed read such as `o5[-3]` can still decide the goal
  on every suffix. A separate rule that reads the same stream keeps
  its own history requirements.
- An input also has one value at each step from step 0 on that did not
  read it, including an input the update brings. The update is asked
  for every such value, with one program for all of them
  (`for_every_unread_set`), and refused where no program fits. A statement over one step
  gets a quantifier over the value. Comparing
  two values asks whether the comparison holds at **every** reading.
  One reading and a program in `A & B'` disprove `A <= B`. For equality
  the program can be in either difference, and for `u = 0` it is one
  in `u`. So an update can be refused where `u = 0` is false: each
  reading has a program, and none fits all. Both operands use the same
  assignment to unread inputs and discarded samples. These are choices
  of this implementation. Fixed and moving reads are
  put on the update's clock before gathering the skipped inputs.
  For example, at the first step `i2[-1]` and `i2[t-1]` name the same
  value. Copying that unknown bit asks for two different first outputs,
  so the update is refused. A comparison that stands with one sign, and whose inputs
  nothing else speaks of, has its worse truth for some value, and only that one is asked: what
  holds then holds with the other truth too. A past operator keeps the comparison: after a step
  that did
  not read i2, `O (i2[t] = 1)` is `i2[0] = 1 || O (i2[t] = 1)` from there on. Such a comparison
  is T or F for all the steps to come, so the statement is asked with both. A lookback beside it
  reads the same value: from step 1 on `i2[t-1] = 1` is written as `i2[0] = 1` at step 1 and as
  the lookback after it, so both are asked together. So it is where a fixed step names the value.
  Two comparisons
  of one read get only the pairs that some value gives them: `O (i2[t] = 1) || O (i2[t] = 0)` holds.
  Compute the whole set at each assignment and intersect the results.
  For an unread bit, the union of the two tests that it was zero and
  that it was one contains every program at both assignments. The
  complement of its zero test is empty at zero, so no program survives
  that intersection. A union may take a different side at each assignment.
  The outputs of the program on any given input history must stay the same.
  For instance, suppose each side asks its own output to copy the
  previous input bit. Write zero on the first output and one on the
  second, then copy the previous input on both. That one program works
  for either first bit. If the solver can only show that one side works
  for every reading, that proves that there is a program. The side is
  installed where the running rules lose no more to it than to the whole
  union (docs/design/tau_algebra.md). Without either proof the union is
  undecided.
  The reader keeps these dated inputs even when a past operator also
  reads an absent output or has a goal that continues past the update.
  A comparison of `u` leaves the reads of an absent output open at their
  dates, also in a past operator, and takes the clock of the run and every
  value played into the same text. So `i1 <= { G (([run >= 2] -> a) || O b) }`
  is true for `G ([run >= 2] -> a)` whatever b was before. For the past of
  any run the two clocks would start at different steps.
  Before a refusal names the input, the update is asked once with such a value left to the
  outputs. Without a program there it has none for any value: a guard on the read would
  not help, and the refusal does not name it.
- A rule can settle the question whatever the step is, as in
  `G a && G ([t >= 1000] || a || o9[t-1000] = 1)`. So it is asked first with texts that tell no
  step from another: a time constraint, and a comparison that looks back, get a truth of their
  own at every step, and a comparison that is open at some step is open at each. A clock that
  tells step 0 from the others stays, as `[t > 0]` does: it costs one step, and what a past
  operator said before the update counts at that step alone. These two texts are further apart
  than the others, so where they agree the others do. Only where they do not are the steps
  counted. A comparison that speaks of a bound variable has no one truth at a step. In
  `ex x (x = o1[t-1] <-> x != o2[t])` one truth would fit some x whatever o2 is, but no x fits
  where both outputs are the same. So this question is left out where such a comparison stands
  in a side of `<->` or in a condition.
- Before both questions the clocks are asked alone (`refused_by_clocks`). Where a step that
  nobody played makes the text false with some choice, as in
  `G (o1[t-1000000000] = 1 && o1[t] = 1)`, the update is refused at once and no step is counted.
  Whether it is refused for the read or as F is asked of that step alone: with
  `G (o9[t-1] = 1 && o2[t] != o2[0])` no output fits there, whatever o9 was.
  At the first step of an update starting at run step k, t is 0 and run is k.
  With h the previous truth, `a S b` says `b || (a && h)` and `a T b` says
  `b && (a || h)`. A true b settles S and a false b settles T at that
  step, whatever a and h say. This also holds at any later step.
  After folding h into the right operand, that operand alone gives the
  first answer (`at_first_step`). So `H b` with a step in the run at which nobody played what b reads is
  refused there, and the untils in b are asked of no trace. Of several open reads the refusal
  names one that the clocks tell, if there is one.
- Nothing is asked of all traces where no comparison misses a read, or where a clock or a
  played value covers each one that does (`first_open_read_`). After the question any choice is
  right. The plan reads such a step as 0 (`with_zero_for_missing`), so the copies that a normal
  form makes of one comparison agree. To take `=` as false and `!=` as true is not enough: for
  one bit a normal form writes `o9 != 1` as `o9 = 0`, and then both signs are false. Where the
  comparison reads a value that was played as well, that one stays: `o9[t-1] = o1[t-1]` is
  `0 = o1[t-1]` there. A normal form takes a bound variable out as for a
  value of the read, and for one bit `ex x ((o9[t-1] = x) <-> x = 0)` becomes `o9[t-1] = 0`,
  another comparison. Keep the missing comparison's truth fixed while
  deciding the written quantifier, including in a verdict after a given
  history (`fold_run_history::between`). For example, after a step without
  o9, `ex x:bv[1] ((o9[t] = x) <-> x = 0)` has a witness for either
  truth. Only after checking independence does `with_some_values` put a
  representative in the typed text. Past operators that have already
  read the prefix start afresh at the update (`keep_past_ranges`).
  The same truth applies if the quantifier surrounds the past operator.
  In `ex x:bv[1] (O ([run = 0] && o9[t] = x) <-> x = 1)` after a
  step without o9, choose one if the comparison held and zero otherwise.
- Two other ways were not taken. A statement of its own, `[t = 0] -> o9[t-1] = 0`, beside the
  folded text can speak only for what the text states outright: in a goal, on the left of a
  since or below a negation it refuses updates that hold, or says nothing. To keep the
  comparisons themselves from being folded would make each later pass know them.
- The text belongs to `u` where the value of `u` is one rule that was offered. Where the
  running rule states outright that `u` is a meet, the texts of all rules that it takes at this
  step count, including a rule folded to T or F. In `u = i1 && o1 = i1 | i2` it takes i1
  alone, whatever o1 makes of the two (`reads_met_in_update`). An output beside them that is 1
  at the step takes nothing from the meet. The running rule is read with the values of the step,
  so in `i3 = 0 ? u = i1 : u = i2` the update is the one that i3 picked. A past operator there,
  as in `O (i3 = 1) ? u = i1 : u = i2`, has the truth that the steps played give it.
- Only a complete source can replace the update. A rule and the meet
  of that rule with a union can both fold to F. Reading the rule on
  the run clock can restore a nonempty rule while the meet remains
  empty. If a factor lacks a single text, keep the set operations and
  read the quotations in place. A restored meet that goes straight
  to the planner still needs the ordinary shift of forward references.
- A literal that can read a step nobody played keeps its typed text
  (`before_folding`), including a constant in the rule that writes `u`.
  The normal form alone could have turned `o9[t-1] = o9[t-1]` into T
  or `o9[-2] != o9[-2]` into F. When the latter reaches `u` at step 0,
  it reads run step -1. Refuse it and name the read. An empty update
  independent of every missing comparison still passes silently.
  In a union, meet or complement, vary each missing comparison at the
  place it was written. Ask whether the same program can belong to
  the set for one choice and lie outside it for another. Use independent
  choices for those two questions. Within either question the same
  occurrence at the same step has one truth for every value of a bound
  variable and for both uses made by expanding `<->`. A complement exchanges
  the two bounds and complements each. The union of a variable side
  with a side containing all its possibilities is thus unchanged.
  This is a question about programs. A program outside one side can
  break it on just one input path.
  Read the source of a past operator at the actual start before taking
  the complement. A rule that folds to F at a different start can hold
  here. If the history reader cannot compute a past truth, F and T
  bound it. Use the upper bound in a positive position and the lower
  bound in a negative one to bound the whole text from above. In a
  position with both signs keep a shared truth. F even in the upper
  reading rules out every completion. A surviving possibility can
  still require a decision.
- The run keeps 32 past steps by default (`revision-history-steps`). The
  boundary comes from `oldest_kept_step` at the step the update takes effect.
  A lookback of the running specification can keep a sample available
  beyond that window. The same lookup supplies it to a literal in a set
  and to the running rule. Once it is gone, an update that depends on its
  value is refused. Past operators of the running specification are
  carried along as values and need no old steps, except those over a
  future operator. So are those of the statements that it quotes, from step 0
  on: `i1 <= { G (O (o2[t] = 1) -> o1[t] = 0) }` asks an offer about `o2 = 1`
  at any step, whichever rules run by then (`quoted_past_operators`).
  This includes calls in quotations and clocks such as `[run = 0]`
  with a fixed origin. A local clock or a fixed subscript in the
  quotation moves with the start of the offer. For those operators,
  and for a quotation that arrives later, fold the available history.
  A discarded sample that still matters rules out installation, while
  a comparison must hold for every possible value of that sample.
  The complement of a set that says nothing after some step is a condition on
  the steps up to it (`facts_of_single_steps`): the inputs that leave the set are
  chosen for these steps alone, and no rule for every later step comes from it.

## Other choices

**Expressions as updates.** `u` may hold a union or a complement of
specifications. Each operand reads the steps the run played before the update
and applies from the first step of the update. The compilation follows
[tau_algebra.md](tau_algebra.md). Revision fixes the hidden choice among the
winning values for that history. Each way to choose has a game of its own
(`values_won`): one game over all ways would follow what each of them asks.
The constants the user wrote are chosen before the sides, each the least value
that some way allows, so the side written first has no say in them. Among the
ways that are left the first one that is won is played. A way whose game is
not decided is named in a warning. The compiled update is normalized, so it
says a choice as two ways and a complement as one goal, that the predicted
inputs are left or a rule of the set is broken. As implications or as two
goals they would double its normal form each time. Revision takes an operand
that holds together with the running specification where there is one. The
order of the operands of a union of rules is immaterial. Beside a complement,
where the sides are no rules, two orders can play two programs of the same
set. The clauses of an `||` are tried in written order. A later update can
revise one part of the resulting disjunction and leave the others alone.
`this` and the printed specification show the expression or report why they
cannot.

**`this[t]` holds the running specification with the stream values already
played put in.** Otherwise a specification that writes itself back
(`u[t] = this[t]`) would ask for step 0 again. Its constant symbols remain
in the text. When `u[t]` and `this[t]` are compared as values, the `<:c>`
in each is the same symbol at depth one. An occurrence in `o1[t] = <:c>`
in the running formula is at depth zero.

If a rule gives way only under a condition, its text in `this` keeps
the old symbols where it survives. For example, when a new rule sets
o1 to zero where i1 is one, the old rule `o1 = <:c>` survives as
`i1 = 1 && <:c> != 0 || o1 = <:c>`. The new rule also holds. The condition
has the symbol, too, since `this` speaks of each value of c. Before using these
words, `quoted_after` checks that substituting the chosen constants
gives the rule installed by revision.

Applying `u[t]` makes its specification part of the run. Its outermost
`<:c>` then refers to the running program's constant and takes the value
the program has already chosen for it, if any. A value nested inside the
update keeps its own symbols.

**The answer is one of four words** (`none`, `applied`, `unchanged`, `refused`) with a
reason, so a program knows whether its update is in force. An update that the running specification implies
leaves the revision number alone.

**A step that carries an update is taken whole or not at all**; see
[library.md](library.md).

## What must stay true

- `phi * psi` implies `psi` at every step, the first ones included.
- A part the update does not touch is not rebuilt: rebuilding restarts goals.
- Every normal form a run or an update is read from keeps the parts of its text. A new
  call of `normalizer` on that way joins them again.
- No rule of the run pauses because the update looks back. The game has the
  values already played. A placeholder for an earlier step is allowed only
  where no statement depends on its value.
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
  between the two formulas is not enough: `G (i = 0 && o = 0)` and `G (i != 0 && o = 1)`
  each imply `G (i[t] = 0 || o[t] = o[t-1])`, but a run that plays now the one and now the
  other breaks it. A past operator reads
  every step before, which one step does not show: with one on either side, and one
  alternative, the two texts are compared after every past instead.
- New data of a run goes into one of the groups of `interpreter.h`. A copy of a run,
  and the way back from a failed step, would miss it otherwise.

## What is missing

- Whether the rule stays whole is asked once for all steps an update names. Where one of
  them cannot be kept, the run does not prepare for the others.
- A goal of an update beside a rule with a past operator does not go by the meaning of a step
  yet.
- A run of a disjunction of `always` statements plays the first one it can keep up and
  forgets the others, so an update cannot fall back to them. The same becomes of a list of
  alternatives with goals, or with an uninterpreted constant, that is handed to the game:
  no one statement is written for it.
- Clause-by-clause revision can still ask a decision from a later step on the
  original clock. The game of a candidate instead counts from the update and
  receives the history of the run. See [temporal_decisions.md](temporal_decisions.md).

## Nested temporal statements

In `pointwise_revision.h`, `decompose_roles` and `rebuild_from_roles` give
both distribution and revision the invariant and commitment of a binary
operator. For a mixed pair, `G` aligns with the invariant of `R` or trigger,
and `F` with the commitment of `U` or weak until. The other operand stays
if the update supplied it. If the running rule supplied it, the candidate
must hold together with the full update. Each revision shares one memo
for these checks.

## Revision with goals

The operator for step formulas alone does not specify how long a goal
can wait. Tau applies it to the `always` part. Goals of the update must
be met. Goals of the old specification are kept when possible, one at a
time in the order written. A goal `sometimes A` of an update waits only
where the older rules meet it by themselves (see “When rules are updated
by a rule”). Which old goals survive may change.

## Where it is checked

`tests/repl/commands/test_repl-revision_*.cmake`, each with the expected outputs
derived from the operator in a comment;
`tests/unit/test_revision_rule.cpp`, `tests/unit/test_set_cells.cpp`,
`tests/unit/test_pointwise_revision.cpp`, `..._matrix.cpp`;
`tests/integration/test_integration-pointwise_revision.cpp`.
