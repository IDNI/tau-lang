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
i3 = 3   o1 = 0      0 by default, 1 and 2 also allowed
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
  A goal on outputs of its own has no say in this. The sides are weighed without it, and it
  is asked beside the one that is played. Where a goal speaks of an output of the choice, the
  run still keeps no other side open.
- **What is played of several ways** follows the order of choice, as at any step that leaves a
  choice. Each way has its first answer to a step. Where these differ for the first time, for
  the least values before and inputs, the way with the first one is played. An answer that
  meets a wish of `output-prefer` comes before one that does not. So neither the
  order of writing nor an input that did not come decides. Playing whichever way has the
  first answer to the input at hand would be a program of neither side: with
  `{ G (o1 = i1) } | { G (o1 = i1') }` it would play 0 for ever.
- Each side is prepared by itself. A normal form of the whole also has what two sides say
  together: 3^n statements for n unions, and none of them says which side it is of.
- A side that is 0 for every choice of a missing comparison can go.
  For the remaining expression see [Steps without a value](#steps-without-a-value).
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
- `O`, `H`, `S` and `T` in the update begin at its step 0. Of the steps before it the
  update sees only those that it reads by name, as `o1[-2]` or `o1[t-1]`. The past
  operators of the running specification go on with what they remember
  (`fold_run_history`). Before the revision they hold the steps played, and all
  operators of the revised specification begin together at the step of the update.
- `o1[t-1]` at step s+1 is the value played at step s. An update continues a run, so
  it can speak of what the run did: `always o1[t] != o1[t-1]` starts at once, and
  nothing waits until the update has a past of its own.
- `always ([t = 0] -> o1[t] = o2[t-1])` as an update asks for the
  previous output at step s+1. As a constant of type tau it asks the same of the value
  before step 0. That value belongs to the past, for each of which the constant is a set
  of its own ([tau_algebra.md](tau_algebra.md)), so the constant is neither 0 nor 1.
  A fixed or moving lookback reads the same free sample in a comparison of constants,
  and in one of `u`.
- **The move and its update.** A move is chosen as for any other output, and a
  comparison of `u` in it asks about the value alone ([the tau algebra](tau_algebra.md)).
  Then the update is planned from the steps played, this move the last of them. The value can
  pass through several streams. `update_carrying_reads`
  starts at `u[s]` and follows the comparisons back to the reads that
  supplied it. With `u[1] = o4[0]` the stored text comes from step 0
  and its `o2[-1]` comes from step 1. A fixed date, a shift or a clock
  can leave other samples of the same stream outside the update.
- The candidate game and the choice of constants use the history kept by
  the run. The same ordered players supply statements, start steps and
  prior values. The first player of the right type supplies values from
  before its start, then the run looks in memory and retained history.
  An input skipped by the run has separate handling
  (`first_steps_written_out`). An update is refused when it depends on a step that
  does not exist ([time.md](time.md)).

### Steps without a value

- **An input skipped at a step** has one unknown value there. This
  includes an input introduced by the update. `revision_steps` finds
  the reads on the game clock. At the first step of the update
  `i2[-1]` and `i2[t-1]` name the same value. A past operator can
  read it too. The old rules can use zero where they allowed any
  input. An update is closed over every reading before it is planned
  (`for_every_unread_set`), so one program has to do for all of them. A running
  rule can give way at that step. On refusal `refuse_unread_input_` asks whether some
  value could help. If so it closes the inputs one after the other and names the one with
  which the last program goes. `run_history::forgot` keeps the steps at which a stream
  had a value after the values are gone. So a step that skipped an input stays
  one, and so does a step that had no output of that name.
- **A discarded sample** has one unknown value per stream and run
  step as well. Revision refuses a dependence on its value.
  `unplayed_steps::with_samples` puts one constant for the sample into every
  text of the offer, and `hangs_on_a_sample` asks whether the set is the same for
  another value of it ([the tau algebra](tau_algebra.md)). A discarded bit makes
  `o1[-2] = x` true for just the x equal to the bit.
- **A step before the run or before an output existed** has one unknown value
  too, and is asked as a discarded sample is. `X || !X` over such a step is T,
  and `ex x (o9[-1] = x <-> x = 0)` is `o9[-1] = 0`, however it is written. A
  specification from step 0 has another rule, which looks at each comparison
  ([time.md](time.md)). An update cannot follow that one: equal programs change
  alike, and one set can be written with other comparisons.
  An entry of an output stream of functions is an output of its own.
  A star decides a comparison only where the arguments select a missing entry
  (`comparison_steps::selected`): after `o9[-1](0) = 0` alone,
  `o9[-1*](a) = 1` is `a != 0 || o9[-1](a) = 1`. `where_it_misses` writes that
  as a condition on the arguments. An entry is selected where
  the meet of all arguments, each as it is or complemented, is not 0.
  Apply a function with 1 for each missing entry and 0 for the others
  to those arguments and test whether the result differs from 0. At `(x, x')` the
  entries 00 and 11 stand under `x & x'` and are never selected. A `fex`
  or `fall` in a term selects an entry if some value of its variable
  does. A relation that `separate_table_rows` split into its rows before gives the
  same answer.
- **The whole offer counts.** `with_steps_before_` puts in what the steps before
  say, the constants that the run has chosen among them. It asks one question of a
  single specification and of a union, meet or complement: whether
  one program can belong to the set for one value of the unknown samples and lie outside
  it for another. A union may cover every value even if one side varies.
  The answer belongs to the whole offer. Checking its sides again
  after choosing one could reject an offer whose other side covers
  exactly the missing cases.
  See [the tau algebra](tau_algebra.md) for the separate questions
  of comparing the offer and taking it for all skipped inputs.
- **Past operators** of a running rule start with what the history supplies. A
  truth not determined there has lower and upper bounds. Negation exchanges
  the bounds and negates them. A condition or a side of `<->` can
  enter with both signs. Its copies keep one truth per occurrence
  and step, including under quantifiers. A goal inside a past
  operator may still depend on the continuation.
- For `F G p` and `G F p` on infinite traces, the start can pass the
  longest lookback when p reads only moving samples and has no past
  operator. A fixed date such as `o5[-3]` can still decide the goal.
  Other rules keep their own history requirements.

### Checking the start

- `refused_by_clocks` checks the clocks before planning an update.
  At the first step of an update t is 0, and nothing stands before it, so
  `at_first_step` reads `a S b` and `a T b` as `b`.
- Each comparison is asked only at the steps at which the clocks around it let it
  matter (`unplayed_steps::with_samples`).
- All unknown samples are asked at once. Where the set hangs on them, halving finds
  one to name in the refusal (`hangs_on_a_sample`). Where the clocks of a single
  specification make it F for one value of a sample and not for another, a small
  question asks whether the other text has a program (`clocks_change_with`), and
  the whole set is not asked about.
- A set that hangs on no sample is the same for each value, so it is taken with 0
  for each of them. The set that is compared is the set that is planned, and `this[t]`
  shows it.
- The steps of a stretch of more than 16 steps before the run have one value for each stream
  at first (`unplayed_steps::one_for_many`). A set that changes with it hangs on it, however far back
  an update looks. If it does not change, each step gets a value of its own (`each_step`). Shorter
  stretches and skipped inputs have one for each step at once.
- Keep the truth of a missing comparison fixed while deciding the
  written quantifier, after a history that is given to a running rule
  (`fold_run_history::between`). `keep_past_ranges` preserves the
  contribution of a prefix already read by a past operator.
- The run keeps 32 past steps by default (`revision-history-steps`). The
  boundary comes from `oldest_kept_step` at the step the update takes effect.
  A lookback of the running specification can keep a sample available
  beyond that window. The same lookup supplies it to a literal in a set
  and to the running rule. Once it is gone, an update that depends on its
  value is refused. Past operators of the running specification are
  carried along as values and need no old steps, except those over a
  future operator.
  A discarded sample that still matters rules out installation.
- `last_step_spoken_of` finds the step after which a set says nothing more.
  For the complement a rule asks whether by then the inputs have
  differed from the prediction or a rule of the set has been broken.
  A hidden output remembers this without a separate clause for each
  intervening step. A test that needs a later fixed input waits for
  that step. A complement with no end stays a goal beside it.
  At the first step of the update since and trigger need only their right
  operand. A test confined to the first
  step of the update leaves no later obligation. Asked at a later
  step, a past operator is a hidden output of the update, which
  remembers what it says (`past_as_outputs`): over the past alone, and with the steps
  it asks read, it names no step after those of the set. Otherwise the complement
  stays a goal. A read before the first step of the update counts as any other one where the
  run played that step. The complement of a set that its clocks make empty asks for
  nothing. The older rules can thus hold again at later steps.
- An update that asks an input which its step did not read holds for each value of
  it, and its sets are written once for each case. A set that its clocks make empty
  or full in one of them is `F` or `T` there (`decided_by_clocks`), so that an
  exclusive or has no side left to choose for it.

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
reason, so a program knows whether its update is in force. When revision establishes that the update leaves the rules unchanged,
it leaves the revision number alone.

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

- An input read only inside a quotation can be missed when the
  value reaches `u` through another output. See [the known faults](../../CHANGELOG.md#known-faults).
- A goal on separate outputs leaves the alternatives of a union open.
  When a goal shares an output with one side, a later update can lose
  that side. See [choices of an update](../../tests/repl/regressions/choices_of_an_update.txt).
- Tau can still miss a witness outside `O` when a comparison inside
  it needs a step never played.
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
