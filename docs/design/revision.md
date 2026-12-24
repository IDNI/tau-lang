# Revising a running specification

Code: `interpreter::update`, `plan_update`, `pointwise_revision`,
`plan_data_game_update` in `src/interpreter.tmpl.h`; `src/output_rules.h` for updates
made of rules, `src/output_choices.h` for those that leave a choice; `src/pointwise_revision.h` for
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

## When rules are updated by a rule

`src/revision_rule.h` says what gives way, in words at its head and in code below them.
It takes the running rules and the update as sets of steps, a step being the values now
and before, and gives the steps that stay. `src/revision_rule_text.h` asks it on the
bodies of `always` statements, and `plan_data_game_update` plays what comes out.

- **The groups are those of the meaning.** `o8 = i2 && o1 = i2` is two rules in every
  spelling, so an update of `o1` leaves `o8` alone. What a program can promise is what
  counts: "o1 was 0 a step ago, and o1 or o2 is 1" is `o1 = 0` and `o2 = 1`.
- **Within a group** a step that keeps the older rule comes first, then the one after
  which the fewest outputs have to change in all, then the one that changes the fewest
  now. What is alike stays, all of it.
- **The result is a rule again.** It depends on the values played and not on when a rule
  was broken, so there is no list of older updates and no order of their age.
- **Goals beside the rules** come after them: the rules are revised as if there were no
  goal, then a goal stays where a program can promise it beside the result. Else the same
  update would leave other rules behind for a goal on an output of its own.

An update with a goal, a rule that a step and the values before it do not tell (a time
constraint, a fixed step, `(G a) || (G b)`), and formulas whose quantifiers do not go
away are revised as the rest of this page says.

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
first steps written out (`delay_alone_for_updates` in [time.md](time.md)). Where they are
not, such a choice may still be refused.

**A part is a list of alternatives, strongest first**, and each step plays the first
one that has an answer. The operator is this list: "phi and psi", then "psi where phi
alone had an answer", then "psi". The formula with the guard is never built. Written
out, the operator holds `phi` twice, so k updates in a row would hold the first
specification 2^k times inside one formula, and every step would solve it. Repeated and
unreachable entries of the list are dropped (`prune_revision`). An entry that can
hold at single steps but at no run of them is no unreachable one: without it the entry
after it, "psi where phi alone had an answer", plays there too, and what an earlier update
asked is lost at a step where all three fit. When all entries read
only their own step, one that the next entry contains and does not go beyond is dropped
too, so a rule that is replaced leaves. Without it a rule replaced sixteen times made a
text of two million characters. With lookbacks an entry is played by its continuation and
can add something the next one does not; there the list can still grow.

**Where a rule reads an earlier output, a step goes by the age of the texts** (`newest_first_`).
Every entry holds the newest update, but the order of the entries says nothing about the
updates before it. Take the rule `o5[t] = i2[t]`, then the update `o7[t] = o5[t-1] && (o7[t] =
0 || i2[t] = 0)`, then the update `o7[t] = 0`. An early entry is "the new update, and the
rest where it fits". It can hold o5 = i2 = 1 at this step, and at the next one the older
update has no answer, for good and for the sake of a rule that is older still. So the list
says what a step can play, and the texts as they were written (`written_rules_`) say what it
should keep:
1. The step goes through the texts from the newest to the oldest, and keeps each rule that has
   an answer beside what it kept before, in some entry. After the rules of a text come the
   questions about its later steps (below), those that the text asks by itself: here the first
   update asks for o5 = 0, as o5 = 1 leaves it no answer at the next step where i2 is 1. Every
   text asks, whatever the older ones say: `o5[t] = 1` in place of `o5[t] = i2[t]` would take the
   step as well, though it says nothing of a later one. So does the first specification, whose
   rules can leave a value open that ends them one step later. Without its question 4 of 1,000
   random steps left `R`. A question is asked only where the step can still play so that the text's
   rules hold later beside the newer ones, and beside what the step has kept. Where a newer update
   breaks the text at the next step in any case, an older rule would give way without any use. This
   is a condition and no part of the question: what only the newer text needs is not asked here.
2. Then come the questions that several texts ask only together. What an update needs beside newer
   ones is of this kind too, where that is more than what it needs by itself.
3. The first entry that holds all of this plays. So of the answers that keep as much of the
   newer texts, the one that changes the fewest outputs is played, as before.

**What only several texts need together comes last**, because `R` is about one step. Take `o5[t] =
i2[t]`, then `o6[t] = o5[t-1]`, then `o6[t] = 0`. Each update goes on by itself whatever o5 is.
With o5 = 1 the two have no answer together at the next step, and there the older one gives way.
All three have an answer at this step, so `R` holds `o5 = i2`, and an o5 = 0 that keeps the first
update going would lie outside. The same holds for a preference for the entry that keeps the most
of the newest texts for good: it would take the step from the older rule in the same way. Among
the answers that all of the rules leave, the questions still choose. A model of this order, by
enumeration over three bits and without the condition of step 1, never left `R` in 50,000 steps of
random runs. With the joint questions beside their texts it left `R` in 2 of 1,000 steps, and with
the entry kept for good first in 4 of 1,000.

An order of the entries cannot do this. Which of two texts an entry gives up is different from
step to step, and the entries of a list revised again are made from entries, not from texts. A
text the update repeats, or that the rules implied when it came, is the newest one as well: a
rule can say more than it does and give way as a whole later.

Three kinds of parts play the first entry that has an answer: one whose rules read no earlier
output, where no choice at a step costs a later one; one with a goal, as how much of the old is
kept beside a goal is not a question of age alone; and one with a nested statement, which has no
rule to ask for.

**The update alone stays where a later one can need it.** `o1 = 0` with the update
`o1[t] = o1[t-1]` never leaves `o1 = 0`, so the entry "the update alone" is reached by no
step of this run. A later update that sets `o1` to 1 once makes it the entry in force. It
is dropped only when the entries before it have a solution whatever the steps before were.

**A rule for a step that is over leaves.** `[t = 3] -> o1 = 1` says nothing from step 4
on, but its text kept the entries apart, and a rule for one step sent again and again more
than doubled the specification each time. Before a revision each comparison of the clock
with an earlier step is replaced by its value (`pwr_without_past_constraints`), and
entries that then read the same are one. The rules of the part as they were written are
changed with it. A run that starts again (`reset`) plays both from step 0 on: with `[t > 1]`
left in one of them, a step would ask for a chain of rules that the other breaks at step 1.

**Rules that give outputs their values are kept as rules** (`plan_by_rules_`,
`output_rules.h`). Let the body `B` of a part have an answer after every past and for every
input, and let the update `U` say, where a condition `c` on the inputs and the past holds,
which value each output of the part has. Then the operator is

    c ? U : B

Where `c` holds, `U` leaves one answer: `B` agrees with it, or gives way. Where it does
not hold `U` asks nothing and `B` has an answer. The result has an answer after every past
again, so the next update meets the same case, and nothing has to be eliminated or looked
ahead for. Written out for a list of updates it is the newest rule whose condition holds,
else the next older one, and each rule is in the formula once: a thousand updates are a
formula of a thousand rules. The way of the alternatives writes for the same updates which
of them hold together, which doubles with each.

A run keeps the list beside the formula (`rule_parts_`), and a step looks the rule up
instead of solving the formula. The formula stays where every other part has its own, in
`original_spec` and `ubt_ctn`: the printed specification, `this`, a later update of
another form and the game read it there and know nothing of the list. The list is found by
the formula, so a part that is rebuilt in another way has none.

The rules are read from the meaning of the clauses and not from their text: a disjunction
is read as conditions and what is asked under them, and a clause about two outputs as a
rule for each. So each output is a part of its own, and an update takes away nothing it does
not speak of. The alternatives lose the rule of `o7` in `c -> (o5 = 1 && o7 = 1)` to an update
of `o5`, and keep it when the clause is written as two.

A clause that reads an output of the step beside the one it is about is read with the value
that output has by the other clauses in its place: `o3[t] = 3 -> o5[t] = 0` beside
`o3[t] = o3[t-1] + 1` is the rule `o3[t-1] + 1 = 3 -> o5[t] = 0`. The two texts have the same programs,
so an update must do the same to both. A later update of `o3` therefore leaves the rule of
`o5` as it is, with the counter it was written about. Where `o3` has several rules, `o5` gets
one for each, so this is done twice in a row at most: a chain of 20 outputs with two cases each
would have a million rules. What is longer stays with the revision operator.

Outputs of two values that several statements bind together, such as "not both, and one of
them when somebody asks", are read by meaning (`two_valued_group`): an output is 1 where
some values of the others go with 1 and none with 0. That is kept when it says all the
statements say, which one question decides; otherwise they stay a choice.

A statement about fixed steps is asked at the last of them (`fixed_steps_as_lookback`):
`o1[4] = i1[2]` is `[t = 4] -> o1[t] = i1[t-2]`. Steps that are played are read from the run. So an
exception for one step is one more rule, and an initial value is over once it is played.

An update that gives an output a value at every step leaves nothing of what ran for it. A
part that went the way of the alternatives is dropped then, when the update does so for
every output the part names, and the outputs are kept as rules from there on.

A statement that asks nothing any more, as one about steps that are over, is left out when
the rules are read, and conditions are compared at the steps that are still to come. The
running rules are read the same way when an update speaks of their output
(`pwr_asked_from`): one that spoke at step 3 only is gone from the list after it, and one
that speaks from step 3 on ends the rules before it.

The rules of one update can give a value at every step together and none of them alone, as
`i2 = 1 -> o1 = 1` with `i2 != 1 -> o1 = 0`. Then too nothing older can speak again, and the
list starts anew with them.

A rule that leaves the list this way still counts in one question: whether a program keeps
the update and every rule for good (below). `o1[t] != o3[t-1]` under the update
`o1[t] = i1[t-1]` is kept by the program that plays the right `o3`, so what the rules that
leave read of earlier outputs is remembered until that question is asked (`gone_reads`), and so is
what the rules that take their place read: `o1[t] != 0` under `o1[t] = o2[t-1]` is kept by the
program that plays no 0 in `o2`.

A rule the running ones ask already is left out (`rules_ask_already_`), so an update that
says nothing new leaves the revision number alone and the list as long as it was. If a rule of
the list says the same, it counts as said now: its age decides once a later update ties
its output to others. The
question about the whole list grows faster than the list (40 ms with 160 undecided
conditions, 200 ms with 320), so the newest rule that says another thing is asked about
first: mostly the update differs there, and nothing more is asked. A rule
that reads a step before step 0 asks nothing there, as when a run is reset: a rule before
it that is still in the list gives the value, and else the output is free.

**Updates that leave a choice are revised at the step** (`output_choices.h`,
`choices_at_step_`). `o1[t] != 0` gives no value, so there is no rule to look up. But each update has
an answer after every past, so no choice at a step leaves a later one without an answer, and
the operator can be applied when the inputs and the past are known.

The definition, for the outputs that the statements tie together: `R(0)` is what the first
specification allows at the step, and `R(k)` is what the update `U(k)` has in common with `R(k-1)`
where that has an answer, else `U(k)` alone. A group of outputs keeps its updates with their age
(`output_rule::said_at`, `output_choices::said_at`), and a step goes through them from the newest to
the oldest: with `G` what is left so far and `U` the next older one, the answers are those of
both where there are any, and else

    the answers of G that differ from some answer of U in as few outputs as possible

where few is meant by inclusion (`keep_older_`). What comes out always lies in `R`. Where `R`
leaves a choice, the older updates decide: an output stays as it was where it can. With `o2 = i1`
and `o3 = o2` running and `i1 = 0`, the update `o2 = 1` leaves `o2 = 1, o3 = 0`, and `o3 = o2`
after it plays `1, 1`. By the fewest changes alone `0, 0` would do as well, and the update `o2 = 1`
would be lost.

The age counts where a later update ties outputs that were apart: after `o1 = 1`, `o2 = 1` and
`o2 = 0`, one for each output, `o1 = o2` plays `0, 0`, since `o2 = 0` is newer than `o1 = 1`. The clauses of
one update are one, however they are worded. An update that says the same as an older one takes
its place at the top: the older one could only be kept where the newer is, so it leaves, and
updates that take turns do not make a list longer.

What an update says again in the same words is as new as the update (`renew_ages_`), also where the
update goes the way of the alternatives and the operator leaves the part as it was. If it is one
clause of an older update, that clause stands in an entry of its own as well
(`output_choices::again`): the rest of the older update is as old as before. A part that is played by
its text has no list yet. Its age is kept beside it (`part_age`), with what was said again since, and
is read when an update revises the part.

Two ages are not known, and then what comes out can lie outside `R` where a later update ties outputs
that were apart. What an update says again in other words does not renew the rule that says it:
adding it would make the list longer with every such update. And a part that the revision operator
made counts as said by the update that made it, with the older rules it holds.

It can lie outside `R` without a tie too, in a part that the operator made. Where an update contradicts
every entry of its list, the update alone is left, and the texts of the older rules about these
outputs go with the entries. A rule that the update never contradicted is lost then, for good.

Outputs that no clause ties together at the step are asked apart (`keep_older_`), so how many have to
change is a question about a few. The answers are the same as for all at once: a smallest set of
outputs to change is made of one for each of these sets.

What a program chooses at a step can still decide whether an older rule fits at a later
one, when that rule reads the output. The operator does not look for it: a rule is
played at each step where it fits, and given up where it does not. Only when a program
keeps the update and every rule for good is it that program that has to run, since then
nothing gives way at all. `plan_by_rules_` asks this once for an update
(`alternative_plays_`), and only when a rule that this update can make give way reads,
through however many others, an output of which a program that keeps everything has a
choice at some step (`two_values`). A counter beside a value it must not take is none: asked for good,
the question would count up to that value. With the answer yes the outputs that
were asked about become one part, `always` all of their rules, played by its continuation,
which looks ahead (`kept_parts_`). The part keeps the lists of the rules beside it. An
update that changes one of them asks again. Where no program keeps all of them any more, the
lists are parts of their own again, each with its newest rule that speaks. The formula alone does
not say which of two rules is the newer one, and revised as a formula it gives way as a
whole: a conflict about `o1` then takes the rules of `o2` too, at that step and with each
later update.

A rule can give way only where the update says another thing than the run would play there. What
gave way to an earlier update is no part of the question: the run has the newest rule that speaks
at every step, and an update that fits this takes nothing. Asked for it all the same, the
answer would be yes, and the outputs would become one part for nothing.

A step stops as soon as every output of the group has one answer left. Until then it asks one
small question for each older update that is not told by the values already given. The answers are
kept for one step (`choice_answers_`), so a step with the inputs of the step before asks nothing.

The part has one formula here too (`output_choices::written_out`), for `this`, the game and
an update of another form. It names what was allowed before twice for each update. As a tree
that is shared and has a bounded number of nodes for each update; as text it would double,
so the text is written as definitions that speak of each other
(`output_choices::definitions`), which read back. Beside a read of an earlier step a definition that
reads a stream by itself does not, so there each value read is an argument, in both kinds of
text. One that holds a time constraint is still refused as input there. The specification of a run is printed by
`text_with_choices_`. Any other text that contains the formula, such as a message or a
value of `this` (`tree::to_str`), writes the parts that occur more than once as definitions
as soon as the formula written out would have more than 200,000 nodes.

Alternatives considered: the formula of the group simplified after each update. It is as
short as the function in force, but finding it asks for every value of the inputs, which a
step does not need. And a whole group that gives way: cheaper by the search for the outputs
to change, but then `o4` is lost in the README's example.

An update with a goal is not of this form as a whole. Its `always` statements that share no part of
the run with a goal revise the choices by themselves (`plan_rules_beside_goals_`), and the rest of the
update goes the way of the alternatives; the two plans are about different parts and are put
together (`put_together_`). The formula of a choice could not take the place of its rules there: it
says which answers they leave. With `o1 = 2` and then `o1 = o2` the one answer is `2, 2`, so an
update of `o2` to 1 rules it out as a whole, and `o1` would be left without a rule. A choice that
a goal of the update speaks of is still revised by its formula.

What does not have this form goes the way of the alternatives, inside the same run. One
case only looks as if it had: a rule that reads the earlier values of an output that is
free at some step. What the program chooses there can decide whether a rule of the run
holds with the update later, and the operator asks for the choice that keeps it. Where
the rules that read outputs never disagree (`output_rules::agree`) nothing gives way, and
the rules stay rules. That is asked once for a whole list (`all_agree`): whether a step can
be played by the newest rule that speaks and still break one of the list. For each two rules
it would be 1,770 questions about 60 rules with ranges as conditions.

A run that hands a part to the game has to give one formula for its list. The list as
a disjunction would not do: "phi and psi" beside "psi" lets the game keep to the second,
and when psi was about a step that is played by now it is true, so is the disjunction,
and phi is gone. The values played are put in first, then the list is written as one
statement that says which alternative plays (`alternatives_as_one`). A step still to come
that an alternative names, as every alternative does right after an update about the next
step alone, is written as that step's own (`[t != 3] || o1[t] = 1` for `o1[3] = 1`), or
the list would stay a disjunction there and the rules in it be lost for good. Where the
statement cannot be written, the alternatives up to the first one that is met are tried in order. A part
that still asks something and does not reach the game makes the update refused.

**A rule about two steps** is asked at the later one: `i[t] = 1 <-> (a[t] = c[t] && b[t+1]
= c[t])` when b[t+1] is played. By then a[t] is played too, and where its value breaks the
rule, the rule can only give way, although no update spoke of it. A run without an update
does not get there: its executable form leaves an answer to every later step. After an
update that is no longer so. A rule the update can overrule is written as free where it has
no answer (below), and any a[t] satisfies that; where the update alone plays, because the
rule was broken a step before, nothing speaks of the rule at all.
So a run keeps its rules as they were written, those said last first and the first
specification last (`written_rules_`), without those of a part that is played as a list
of rules or choices (above), which looks at no later step. Once an update makes another
part of such a list, its statements go in too, one text for each update that said some of
them, at the place its number gives it (`pwr_put_by_age`): they can be newer than a text
that was written down before. A step asks for each of them that
there are later values with which it holds at the next steps (`pwr_rules_asked_later`,
`newest_first_`): here `i[t] = 1 -> a[t] = c[t]`. A question that has no answer beside what
is kept already is dropped, and the others are kept. Five things follow from this form.
- It only chooses among the values the entries of the list allow, so it refuses no update.
  Written into the rules at the start instead, it would share their outputs, be one part
  with them, and take the rule about the step before with it where an update overrules it.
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
| data game | `U R W S T`, nested operators, unions as updates, runs already on a game | the candidates are whole formulas, strongest first: both; the operator as one formula; the update alone |

The game decides a candidate as a whole, so "psi where phi had an answer" is no
candidate there: taken alone it would be the update, played at every step.

An update is applied only when it has a program *from the values the run played*, not
only from a start of its own.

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
answer does not depend on whether a part is kept as rules, as choices or as alternatives, and the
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
normal form writes first says nothing about them. The choice is made from the game of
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
- `ubt_ctn` (what is played) and `original_spec` (what was written) stay parallel, part
  by part and alternative by alternative.
- No clause of a choice reads an earlier step of an output that is free at some step, one
  of its own group least of all: the choice of a step would then decide whether a later
  step can keep a rule, and folding at the step would be wrong. The same for a rule that
  can give way.
- The list of rules of a part and its formula say the same. A step that plays the list and a
  reader of the formula would else follow two specifications.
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
- A clause of an alternative that reads only steps before the revision is a condition on
  that alternative: nobody asked it when those steps were played. `o1[t] = i1[t-1] &&
  (i1[t-1] = 1 || [t != 2])`, the rule beside an update of step 2 that asks o1 = 1, plays
  at step 2 only where i1 was 1 at step 1.
- An update the running rules meet at every step is kept as an alternative after them only
  where it can still be played when they cannot. That is asked of its first step with the values
  played, and of the later steps with any values. A specification that is sent to itself,
  `u[t] = this[t]`, comes back with a later start, `[t <= 2] || ...`, which asks nothing at its first
  step: with any values there the text grew by one alternative at each step.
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
  In a list of alternatives both the alternative and "psi where phi alone had an answer" are
  written so. With `o1[3] = 1` as given, the second asks for it instead of saying where phi has
  an answer: with `o1[3] = 1` and then the rule `o1[t] = i1[t-1]` in force, an update of step 4
  alone made step 3 play 1 against the rule. Written so in the second only, phi is over once
  step 3 has played another value, while the second still says that it has an answer.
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

- A choice on the step, `[t = 0] ? (A && B) : (C && D)`, is one clause, `[t = 0] && A && B || [t != 0] && C && D`,
  whose two operands both read streams, so `clauses_behind_guard` finds no guard in it. An update of
  the output of A and C revises B and D as well. With one `? :` for each output they are parts of
  their own.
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
- An update that looks back to an input the run did not read is applied. Its clause is asked
  for every value of it, and not kept at a step where no output fits them all. (A step the run
  no longer keeps is no such value: an update that can depend on one is refused. Its clause was
  left out there too, and with it all that stood beside the read, a rule that is to hold
  against every later update among it.)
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
  forgets the others, so an update cannot fall back to them. The same becomes of a list of
  alternatives with goals, or with an uninterpreted constant, that is handed to the game:
  no one statement is written for it.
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
