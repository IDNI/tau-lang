# How a temporal specification is decided

Code: `src/satisfiability.*`, `src/fixpoint_*`, `src/ltl_aba*`,
`src/backends/spot/`. What the user sees is in the README, [Full LTL
operators](../../README.md#full-ltl-operators) and the sections after it.

## The question

A specification is *realizable* when some program meets it whatever the inputs
do. `sat` and `realizable` ask this one question. At each step the environment
gives the inputs, then the program gives the outputs, and it knows the past and
the inputs of this step but no later one:

```
realizable G (o1[t]:bv[1] = i1[t])      T
realizable G (o1[t]:bv[1] = i1[t+1])    F    (o1 would have to know the next input)
```

So a decision is a game between the inputs and the outputs, and a program is a
winning strategy of the outputs.

The game has two sides that no single tool covers. The *temporal* side (until,
again and again, at step 7) is finite and well known. The *data* side is
infinite: a stream holds an `sbf`, a rational or a specification. Every route
below splits them in the same place. A **letter** is a formula about the values of
one step and the few steps before it, such as `o1[t] < o1[t-1]`. The temporal side
sees letters as yes or no. The data side answers whether values exist that make
them so, now and for ever.

## The routes, in the order they are asked

| route | takes | code |
|---|---|---|
| 1. direct fixpoint route | every temporal operator, nested in any way; on by default | [fixpoint_route.md](fixpoint_route.md) |
| 2. path by path | where route 1 does not answer: `always` and `sometimes` that are not nested; each path of the normalized formula is asked of route 1 | `satisfiability.tmpl.h` |
| 3. `ltlsynt`, then the data game | everything else | `ltl_aba*`, `backends/spot` |

Routes 1 and 3 build the temporal game in two different ways and play it with the
same **data game** (`ltl_aba_data_game.tmpl.h`). `api::sat` and `api::realizable` ask
route 1 with the formula as written, before they normalize it for the others.
Both ask it again with the normal form where that is another formula: it can have
lost a part that the route does not read, as `(A && B) || B` is B.
`is_tau_formula_sat` asks all three in this order and serves `sat`, revision and the
values of type `tau`; `api::realizable` goes from route 1 to the pipeline of route 3
(`decide_realizability`), which takes route 2 for plain `always` formulas.

On infinite traces a large game stays on route 1 until it answers or
leaves the question open. Only a finite verdict can use route 3 while
route 1 is still working. The [direct route](fixpoint_route.md#why-it-is-done-this-way)
says why, and what short finite traces are for.

`is_tau_impl` and `are_tau_equivalent` ask for a verdict when normalizing
both operands and the negated check. The normalization in
`is_tau_formula_sat` asks for a verdict only with output off. All other
callers default to the form. A verdict must give the same answer and
the same lines leaving the decider as the form would, including any
formula printed in a diagnostic. The [rules for shared rows](same_answer.md)
apply to the report as well as the value.

A validity check, an implication or the simplification of a constant of type
`tau` asks about one normalized clause directly
(`clause_verdict_without_continuation`). A path of a formula already offered to
route 1 is asked again, since a clause can have a game where the whole formula had
none, also with `ltl-fixpoint-route off`. A clause that route 1 leaves has no
verdict on route 2; `realizable` then asks route 3.

On infinite traces, when no `ltlsynt` output is requested, a conjunction of `sometimes`
statements that has a comparison which reads a fixed step beside a moving one, or fixed
steps at least 32 apart (`comparison_spans_steps`), is asked by `events_at_one_step`
before the game. It answers F where an input that stays constant prevents an event, and T
where the outputs meet all events at one step. What they ask at a step changes only where
a time constraint does, or where a relative read comes to a fixed step, and right after
it, so one step of each such stretch is asked. An alternative that it cannot decide is
left out. When none was, a program of these events is that of the same step
(`program_question`), since the game of the events themselves would carry the values of
all steps up to a far one. Otherwise the game decides. When a trace is checked,
`trace_check_sat` reads the inputs as outputs, so the game chooses every stream and can
meet different events at different steps.

Route 2 asks every clause in one way: the inputs of a step before its outputs, one step
after the other. A clause that reads fixed steps only, as the disjunct `i1[0] = 1` of a
formula, says the same at every step, so it is asked as `always i1[0] = 1`
(`scope_bare_conjuncts_of_clause`). There is no second question for it that would ask
for some value of each stream and so choose the inputs as well.

For plain `always` statements too, `run` asks for a strategy. It keeps the
history in the region from which every later step has an answer.

### The rows of a temporal conjunction

`walk_temporal_products` uses `for_each_product` when each operand reads
each reduction key once and reduction leaves the units as written. A key
shared across operands must have opposite signs and a conjunctive side.
The members of every row follow first appearances in the full expansion,
including discarded rows. For `(A || B) && (C || D)` this gives A, C, D, B.

A row is final when the units are flat, no key repeats and no product
can have two `always` statements. The walk remembers the rule and goal
pairs it tests and skips choices irrelevant to a clash. Other rows still
go through merging and reduction. The command's limits apply throughout.

A verdict can read final rows as they are simplified. The first path with
a run decides. A path without a verdict contributes a warning on success
and an error on exhaustion. The reader keeps the first join to recognize
duplicates. A join that becomes T gives the complete answer back to the
ordinary path reader. A partial form never enters a table.

The whole form is still required when the number of paths can select the
game, on finite traces, for program-set streams or quoted specifications,
and for output that uses the form. A trace check also needs it when a
stream name starts with `o_in_`. These checks cover the expanded layer
before the first row is read. Trace checks count one decision and the
nodes they renamed.

## The data game

A vertex of the temporal game says what is still owed. The data game adds the
values: the *region* of a vertex is the set of histories (the last few values of
every stream) from which the program wins there. Regions are computed backwards
with Zielonka's algorithm for parity games. One step back is

    for every input there is an output such that the next position is in the region

The game can eliminate these two quantifiers or keep them in the formula.
In the latter case the algebra of the type decides the closed questions.
For a fresh game, if the history of zeros loses, the algebra supplies a model for the
earlier outputs and the strategy checks it against the initial region.

For `after` and an update, the next move is step 0 of the candidate. A read
`i1[t-2]` sees the last two played inputs in turn. The game asks whether the
given history belongs to the initial region after the opening layers have been
solved. This applies when a partial solution settles the start, when choosing
constants and when recording moves. `data_game_start::of` uses the same
reader as `start_from`. Formula regions substitute the values and codes
intersect with the equalities to those values before projecting the history
away. Each later move still has to answer every input.

The window, the supplied history and the strategy number streams by
first occurrence. `window_builder` collects the comparisons and quantifiers
before choosing codes. One comparison that needs the bits of a word can
change the representation of every stream of that type. Conditions on
constants are ordered by formula content before the diagram gets its
variables, since that order affects the printed answer.

A region can use a decision diagram when every stream has a code. The
first window admits small types, bitvectors up to 16 bits, dense orders,
values read through equality alone and sets represented by Venn cells.
Formula regions can take a game the codes leave open.

The 16 bits keep products and long counters out of the first try. Where the values are
only compared for equality with each other and for their order with constants, neither can
occur, so a bitvector of up to 64 bits has its code at once (`width_does_not_matter`): the
diagram of `x > c` has a few nodes for each bit, and the constants cut the type into a few
ranges, whatever its width. As formulas such games grow with the product of the ranges.
Whether one specification follows from another with ten thresholds on a `bv[24]` had no end
that way.

Codes for values read only through equalities need a type with enough values for all
streams of a window to differ. That is a count, not a question for the solver: an
atomless algebra has any number of values, as has `str`. A finite Boolean algebra with `m` atoms has
`2^m`. As a formula it compares every pair of streams, and with a hundred outputs the
comparisons took more time and memory than the game.

A code may forget whatever no comparison reads, and nothing else.
`code_window::stream` records how to read a code. When the stream has a
table, the rows give individual values or classes with the same answers to
comparisons. Spare bit patterns repeat the rows from the beginning.
For a class defined by `C(u, p)` with uninterpreted constants p, the condition
`ex u C(u, p)` determines whether that class is available throughout the play.

For equality of whole sets, `number_values` can give each distinct
constant a code. The first unnamed value follows the named ones,
including 0 and 1. Complement pairs use a separate encoding. Pair zero
holds 0 and 1, and the high bit selects a member of each pair. With
complements and constants other than 0 and 1, the game tries a fuller
representation. When a move leaves a choice of named sets, the Mealy
machine asks `nearest_step_outputs` which set a run takes.

The diagram of a label is built once for each part the labels share, and a comparison
is read once for a whole game. Reading a comparison may ask one normalization for each
value, and a game with one grant a step has hundreds of labels over the same few
comparisons: reading each label by itself took longer than building the temporal game.

In the diagram the steps of one stream stand side by side, bit by bit. The usual rule of a
program relates a stream to itself: a register keeps its value, a counter goes up by
one, a light changes. Such relations of `n` streams then add up. With all streams of
one step before those of the next they multiply: "each of 20 outputs keeps its value" has
60 nodes in the first order and more than a million in the second. Conditions on one
step alone (exactly one output is 1, and so it was a step ago) are a little larger side by
side, by a factor and not by a power.

A comparison ties the streams it reads, and streams that a chain of comparisons ties
form a *group*. Most programs have many small groups: sixteen registers that each go
up while their switch is on are sixteen groups. The variables go group by group, and values
of two groups are never compared. In a group the same bit of every value is in one layer.
"Every output keeps its value" for n outputs has about 3n nodes so, and 2^n with one step
laid out after the other. "Each of n streams changes" adds up over the groups, where one
layout for all of them would remember in every layer which already did. With the bits of all streams
in common layers, "each of `n` streams changes" has to remember in every layer which of them
did already: 3834 nodes for six 8-bit streams, against 144 group by group.

A rule can also move bits to other places, as `o1 = (i1 << 16) | (i1 >> 16)` does. With the same
bit of every value in one layer the diagram reads 16 bits of `o1` and 16 of `i1` before
any that goes with them, and has 2^32 cases to remember. So where the comparisons
of a group do no more than move bits by a shift and join those at one place, a layer
has the bits that meet: bit 0 of `o1` stands beside bit 16 of `i1`, and the rule has a few
nodes for each bit. Which bits meet is read from the terms before the variables are
numbered. The bits of one stream can meet too, as in a word that turns at each
step. They stand one after the other then. A layer takes one bit of a stream and those that a
comparison joins with it, not the first bits of each stream that are left: where a rule reads
only the high half of an input, that half stands beside the bits it goes to. What an inner
operation joins comes first: in `o1 = (o1[t-1] << 1) | ((o1[t-1] >> 24) & i1)` bit 24 of the last
word stands beside bit 0 of i1, and so near the bit 0 that it goes to. Layers whose bits meet
follow one another where they can: the next one leaves the fewest behind it that still have a
partner to come. In `o1 = (o1[t-1] << 1) | ((i1 & o1[t-1]) << 24)` bit 24 of o1 needs the bits 0
of i1 and of the last word, and in the order of the bits 24 of them had to be remembered. Now
bit 24 follows bit 0 and the diagram has a fixed number of nodes for each bit. Where a constant
decides a place, as `& {1}` does above bit 0, nothing below it meets there. A sum hands a
carry from each bit to the next, which is cheap only in the order of the bits, so a group with
a sum, a product of two words, a quantifier or a floating-point operation keeps that order, and
a swap beside a sum of the same word costs what it did.

A letter can hold a quantifier over the values of a bitvector that no elimination takes
away, as in "o has a product with some x that is 3". The bits of x are variables of the
diagram like those of `o`, in the same layers, and the quantifier takes them out as a step
back takes out the values of a step. So the letter is one more function of the codes, and
the game has a verdict, a run and a finite machine as any other. Where formulas can follow, the
diagram of such a letter gets room for 260 thousand nodes: some letters multiply several
bound values, and a solver can see through those at once. Two letters that share the name
of a bound variable have bits of their own, each beside the streams of its own group.

A dense order has no codes for its values. A position says how each two of the last
values and constants of a group compare, and only those comparisons are variables of the
diagram. The number of ways to order `n` points grows like a factorial (13, 75, 541, 4683
for 3 to 6 points), so no step may ask for the order of all points together (the counts of
nodes below are those of a small model of the game with this order of variables):

- A quantifier over the values of a step takes out one value at a time. "There is a value
  `x`" asks for each two points `a`, `b` that `x` is compared with: if `a < x` and `x < b`
  then `a < b`, and likewise with equality. A dense order without ends needs no more, since
  between any two points, below all and above all there is always a value. The value
  related to the fewest points goes first, as each one taken out relates its neighbours to
  each other. Four registers of two steps took more than 150 thousand nodes with all orders
  at once, and take 63 this way. The pairs are asked for only below the branches of the
  diagram that read them. With all laws between `x` and its neighbours in one
  condition, one output above eight inputs passes 150 thousand nodes too, against 1940.
- A move goes the same way back. It takes the outputs out, the last stream first, and keeps
  each region an output was taken out of. Then it places them in the order of the streams,
  each at the first place where its region holds: above an earlier value rather than at it,
  and at it rather than below. To take the least assignment of the diagram and add the
  laws it breaks until it breaks none finds a move too, but a chain of eight outputs, each
  below the next, fills the table.
- The machine of a run keeps in its states only the comparisons a later step needs: those
  a rule or a move reads, now or after some steps, and those between two points that a new
  value is placed against, since the step must know the gaps between them. With all
  comparisons in the state, a few look-backs beside a goal passed the 4096 states a run
  allows, and the time to find them was lost.

The order in which a step places its values and the comparisons a state keeps belong
together: a value is placed among points whose order the state knows. Whoever changes one
of them has to change the other.

Two costs are left. One is a stream compared with many constants: when comparisons tie the
streams of a group, a region may read every constant for every stream, and its diagram can
grow exponentially in the number of constants. The other is two streams that no comparison
reads together but many conditions do. "Bit `k` of `o` is set exactly when bit `k` of `i`
is", written as one condition for each bit, puts `o` and `i` into two groups, and the diagram
remembers all of `o` before it reads `i`: 765 nodes for 8 bits and 12285 for 12, against 24
and 36 with the two side by side. `o = i` ties them and has no such cost. Streams that a
condition reads together are not put into one group for it: a switch that sixteen registers
read would make them one group again.

Not every rule belongs in the diagram. A product, a quotient or a remainder of two
streams grows about threefold with every bit, in any order of the variables: a quotient
has 55 thousand nodes at 8 bits and 3.6 million at 12. Above 8 bits such a term
gets room for 65 thousand nodes and no more when formulas are asked next, where
cvc5 answers about two 16-bit values at once. Where it does not, it gets a hint: it cannot
solve a product for one factor, and does not try by itself what the question names.
Whether `o1[t] * o1[t-1] = 6` can always go on is settled by the value before the last,
which the question holds already. So every value one quantifier names is offered to the
others (`bv_share_named_values`). A game that must give a machine asks no
formulas and keeps the larger room. When the formulas leave the game open, the
diagram is built again with no such bound. A question on which cvc5 does not end keeps the
game from getting there.

## Why it is done this way

**Sets are played through the cells of their Venn diagram.** `o1[t] = o1[t-1] | i1[t]`
over `sbf` compares terms, not values, so equality patterns do not describe it. But
every such comparison says that some cells of the Venn diagram of the values are empty
or not. In an atomless algebra a new value can split each nonempty cell into any
nonempty parts, so one bit for each cell tells exactly which moves there are, and no
quantifier over the algebra has to be eliminated (`src/set_cells.h`). The cells double
with each value a step reads together, so this holds for at most 8 values at first and
16 when the codes are built again. Beyond that the regions are formulas as before.
A run plays the same cells. Where every output of a group is open, the move is
projected onto the input cells in one pass. Where an output stays, its value and
the known sets already partition the input cells. The other outputs split those
parts. The run computes the input cells once per group the move reads to
write it as a formula of the output. Two cases stay on
formulas: a program that is generated, which needs a finite machine, and values of type
`tau`, which are played as the specification names them and not as another value with
the same cells.

**A quantity that can only fall.** With `ltl-falling-quantity` on (off by
default), one round can add a whole set of winning positions. The player
must be able to enter the region won so far or stay in the set with a
strictly smaller value of one bounded stream. The same test applies to a
quantity that can only grow.

**One formula, one game: a formula is not taken apart into clauses.** Realizability does
not distribute over `||`.

```
realizable G (i1[t]:bv[1] = 0)                                              F
realizable F (i1[t]:bv[1] = 1 && o1[t]:bv[1] = 1)                           F
realizable (G (i1[t]:bv[1] = 0)) || (F (i1[t]:bv[1] = 1 && o1[t]:bv[1] = 1))    T
```

Bringing the temporal formula to a disjunction of clauses first and asking each needs
special cases to find the formulas for which that is wrong. Route 2 still works so and
has them (`disjunction_needs_game`). On routes 1 and 3 the formula goes whole to the game. Independent conjuncts that share no output
can have separate games.

**Letters are whole subformulas, not comparisons.** In `G F (o1[t] = 1 || i1[t] =
0)` the body is one letter. The temporal side then has fewer letters, and what the
comparisons mean together is left to the side that knows data. Over `bv[1]`,
`o1 = 0` and `o1 = 1` exclude each other; as two letters the temporal side would not
know. On route 3, where a letter hides a comparison that another part of the
formula also reads, it is split (`ltl-propositions hybrid`).

**Choosing the game.** On route 3, `data_game_attempts` in
`ltl_aba_builders.tmpl.h` chooses the game for a verdict and for a run.
When each letter tests a separate stream and can take either truth value
independently, the abstraction is exact. Solving it first saves minutes
on a conjunction of seven requests and answers. A revision still asks the
data game first because the plan it prints and revises depends on that game.

For one arena, `data_game_search` tries codes, then formula regions,
then codes rebuilt without the initial table bounds. A caller with another
route to try can defer the rebuild. Compiling a program requires codes and
can go straight to the wider window. A run can also try the edges of a
machine from `ltlsynt`. A win supplies moves. A loss disqualifies only that
machine.

An equality on outputs still open can be read as one test or bit by bit.
`on_codes` starts with the bits for a Mealy view and with one test otherwise.
If a bound stops that reading and both are available, it tries the other.

A verdict with uninterpreted constants starts at the formula pass, which
also admits class codes with conditions. A run needs one winning assignment
to the constants of its specification.

If a past tester would have to predict inputs, Tau tries it as the system's
output first. A win suffices for a verdict or a run. Otherwise Tau hides
the tester from the system and requires its definition of the environment.

**Codes and formulas take turns.** An order with many comparisons can
fill a table, while an arbiter can make formula regions grow rapidly.
Where work is visible, the game alternates a small table with a small
formula budget, multiplying each by four up to the full table. Table
sizes and formula sizes determine the turns, not seconds, so every machine
takes the same way. No answer depends on them: both forms are exact.
Each table starts fresh.
Formula regions resume with the eliminations already done. When the
cost lies inside an arithmetic solver, quick closed questions get one
turn after the second table. Repeating them would ask the same questions.

A verdict pass keeps only the initial region. A win can still need
another pass to record moves. Running out of room for moves preserves
the verdict. A closed question that gives no model can settle a loss
for a caller who needs a program. A win conditional on constants needs
their values before the game can give the moves.

**A strategy asks only of the values it reads.** The codes of a value of type `tau` are 0, 1
and "another one", and which it is, or whether two are equal, is a question about all runs of a
specification. The window of a run that takes updates holds the updates themselves (`u[t-1]`,
`u[t-2]`) as soon as anything looks back, although the game compares none of them. Two updates of
eight inputs with look-backs took more than a minute and two gigabytes to compare, and what they
are was never used. So a value of type `tau` that no function of the vertex reads is not coded
(`values_read`). The strategy records the slots read at each vertex once, both
to ask for inputs and to decide which values need codes. The regions are exact
for every assignment of codes, so a region that ignores a slot holds whatever
value stands there.

**A round counts only new positions.** The solver reads priorities, moves
and opening layers from the arena. Only the system needs a table of moves,
and only when recording a strategy. An attractor can settle the start early.
For a strategy the moves from the goals and through the opening must then
agree with those of the full game.

Each recursive search keeps its own regions and recorded moves alive
across BDD collections. If a step fills the table, it restores the old
moves before collecting. A retry needs more than twice the space the
step started with and at most three quarters of the table still live.

A region grows only by a nonempty difference. The window has finitely many
distinguishable sets of positions. Bitvectors have finite domains, a dense
order has finitely many order types among the constants, and Boolean
elimination uses coefficients from the finite algebra the constants generate.
So the rounds end. An external oracle such as `nlang` need not have this property.

**A program must come nearer to its goal, not only stay winning.** From a position where
`F (o1[t] = 1)` can still be met, "stay where the goal can be met" is satisfied by never
meeting it. So a strategy records the round in which a position was won, and moves
towards the goal decrease that distance. A verdict needs no distance, a program does.
Whoever changes the solver should run `tests/unit/test_fixpoint_route.cpp` for goals
that conflict at every step.

**A preference is asked among the winning moves.** `output-prefer` cannot be asked after
the strategy has chosen, since by then every output has one value. So the step of a strategy
takes the preferred values one after the other and keeps each with which a winning move is
left (`data_game_strategy::step`). The moves are those that come nearer to the goal, so no
preference puts a goal off for ever. The interpreter plays these moves even when the
strategy has a Mealy view. The view gives one move per case for display, export and
compilation. A compiled program plays its own table.

**A step asks only for the inputs it reads.** `direct_reads` looks at
the current vertices and follows reachable vertices as far ahead as
the window can remember. A future read requires the input now. For a
read at the current step alone, the values already played may make the
input irrelevant. After a goal is met the strategy can stop asking for
its inputs. In arena order, `take_edge` takes the first matching input
label and then, once the outputs have values, the first matching
winning move.

For a set the dependence test gives the cells where changing that input
changes a label or move. The vertex keeps this condition. At a read the
cells of the steps already played are put in, leaving the inputs of this
step free. A later read of the value still takes precedence.

**`ltlsynt` runs as a separate program and is never linked.** Spot has the GPL
licence, which Tau does not. The wrapper in `backends/spot` therefore exchanges
text. This also contains its failures: a crash or a time limit ends one call.

**Spot is patched, and its answers are not taken on trust.** Tests against other
constructions found wrong verdicts in Spot 2.16.3. The store package is built with
the patches of `scripts/dep/common/spot/patches`, each with the smallest formula
that shows its fault. A user may have an unpatched Spot. So configure takes a Spot
from the `PATH` only when it passes probes for patches `0001` to `0004`, and the
wrapper passes `--global-equivalence=no` and retries a failed synthesis exit
without decomposition. A verdict or game requested with `sd` uses `acd` because
`sd` can lose a realizable game. After a REALIZABLE verdict, `sd` can still
supply a strategy that Tau checks.

When Spot runs out of acceptance sets, `ask_constructions` tries `acd`,
`ps` and `ds` in order, skipping the construction already asked. A verdict
can try the same sequence again with decomposition enabled, starting with
the original construction. The data game needs one arena for the whole
formula. The probes, retries and strategy checks share the time limit of
the request. Each tool gets what the preceding tools left.

**The self-check is off by default.** After a realizable verdict on infinite traces,
`ltl-self-check-steps` asks for a program as `run` does and checks the specification
on the trace it plays. See [REPL options](../../README.md#repl-options) for the
warnings and errors it can report. The program is made after the verdict, and the
decision does not know of the check: a verdict that hung on it would be another one for
the user than in the tests.

## What must stay true

- An error is never read as "unrealizable". A route that gives no verdict says so
  and the next one is asked; `append_rejected_candidate` keeps its report.
- A verdict is memoized under every option that can change it
  (`ltl_verdict_budget_fingerprint`). A new option of this kind has to be added
  there, or one question answers another. Whether traces are finite is one of them and
  changes inside a command (`ltl_finite_routing`). `verdict_rows` compares the
  budget before lookup and again before storing an answer.
- Clause, formula and existential feasibility questions each have their own
  rows. Clause and formula keys include the start step and decision reading.
  Each of these tables follows `cache-bound`. Feasibility uses the data
  formula alone. A request for output still runs the formula decision.
- A hit repeats warnings and errors in their scopes. Counts and timings
  belong to the call that did the work. A spent time budget, a departure
  from the requested form or a feasibility assumption reported directly
  to the log prevents storing the enclosing verdict.
- The order of quantifiers in a step back is `all` inputs, then `ex` outputs. With
  uninterpreted constants, one value of the constant serves the whole play.
  `close_over_constants` binds names at the depth of the game. A stored
  value has its own signature. Its [algebra](tau_algebra.md) decides
  emptiness with the choices of the programs that realize it.
- A strategy played by `run` must meet the specification. A verdict
  alone need not supply an executable strategy.
- For temporal validity Tau asks whether any trace satisfies the negation.
  For this question it treats inputs as outputs. A satisfying trace gives
  F for `valid`. If there is none, `valid` gives T. The negation is the one a
  user would type, `!p || !q` for `!(p && q)`, each part asked from step 0
  ([time.md](time.md)).

- **Recurring goals at the start.** On a fixed infinite trace, for each
  valuation, the steps witnessing `F A` can only disappear as the start
  advances. Both value quantifiers preserve this implication. Thus for
  any prefix Q of value quantifiers, if `Q F A` holds at every step from
  K on, it also holds at every earlier step. Dually, a witness for
  `Q G A` before K is still a witness at K. Negation reverses the
  implication. This proves that `G Q F A` and `F Q G A` can skip a finite
  prefix without moving any binder or identifying any two choices.
  - `recurring_body` checks this at both uses of the start rule.
    `zero_start_leaf` can keep the recurring statement as written beside
    a rule that looks back. In particular `G (all x F A)` remains visible
    to the decision without time, even when it came from `all x G F A`.
    `zero_unroll` can start the same statement at K inside other binders.
    Writing `A[0] || F ([t > 0] && A)` for the first goal would leave an
    extra comparison outside time. A first move could then appear to be
    read only because of the expansion.
  - The start and `ltl_output_groups` take the same written conjuncts,
    through parentheses. Independent outputs can play separately with
    the same inputs. A common output or rigid name joins the parts.
    Finite traces keep a single choice of the end for the whole formula.

- **A value compared with zero.** For a fixed past, a member of
  `{ S }:tau` is exactly a program for S. Thus the set is zero for
  every past precisely when no choice of past and program works.
  `!= 0` asks for one such choice. A specification on its own starts
  at step 0. A constant can also read a shared past, including inputs
  before step 0, as in [Lookback initialization](../../README.md#lookback-initialization).
  - `tau_ba::decide` applies definitions and settles divisions first.
    When a value quantifier stays over time, `constant_at_step_zero`
    starts the written statements before temporal normalization.
    Even if a set operation has combined two always statements,
    `zero_start_leaf` can start the conjuncts of their body at the same
    lookback. Otherwise writing the first steps of their conjunction
    can hide a recurring goal beside an unrelated change of output.
    `sat_prepared` now has the same question as for the text, with the
    past chosen by the system. The ordinary decision tries the direct
    route and uses the written or normalized formula as above.
  - `= 1` asks for validity. One violating trace of any conjunct suffices,
    even if another conjunct has no decision. Complement exchanges the
    two questions. Equality of two sets still asks both inclusions,
    with one past for both operands and the usual [set operations](tau_algebra.md).
  - An undecided comparison can disappear, for example in a disjunction
    with T. The comparison hook therefore leaves the atom in place.
    `normalize_tau` preserves a literal with a retained choice. Testing
    validity of the whole literal as an optional simplification would
    start a new search on its negation, with inputs turned into outputs.
    That search cannot explain why the zero test failed. If the atom is
    still needed, `merge_constant_failure` passes on the temporal decision's
    report. A closed zero test has no further moves for a game to choose.
    Only successful verdicts are memoized.

- **A data quantifier around time.** `temporal_binders` reads the whole formula.
  Its `scoped` form exchanges matching quantifiers and operators, removes
  unused choices, separates independent parts at their own step and uses
  known values. Normalization expands remaining finite choices in carrier order.
  A verdict alone may first ask `question_without_time` without any expansion.
  A game, a clause and a program use `prepare` on the started formula.
  It also uses a value fixed by a clock or one that dominates every other
  value, then lists finite choices still needed. It reports the binder left
  over time. A refusal names the binder and operator and carries a reason
  that survives when another attempt turns the error into a warning.

  At the root of an infinite trace, `ex x G ([t > 0] -> o1[t] = x)` uses
  `o1[1]` throughout its scope. The guard and the tests at later steps stay.
  The dual uses a required disequality in `all x F`. A data guard, a missing
  read or a binder inside another temporal operator gives no such step.
  Each trace can supply its own value. A verdict that supplies no program
  remains a verdict alone.

- **A part left undecided.** A comparison can read a quantified value
  across a temporal operator, as in `all x F (o1[t] = x)`. If the routes
  leave the question open at step 0, `with_undecided_parts_as` can try
  the formula with the comparison set to true and to false. A loss with
  it true gives F. A win with it false gives T. The restrictions on
  playing that program are below.
  - *What is replaced is as small as it can be.* What does not read x leaves the
    quantifier first, finitely many values are written out, and only a comparison that
    reads x across a temporal operator is put to a value. The quantifier around it is
    then one over a single step.
  - *It is a property of the form.* A limit of time or memory that was met makes no
    part undecided, or the answer would depend on the machine. A refusal for another
    reason stays the answer.
  - *A part and its negation.* Without inputs the solver can share a
    value between them. With inputs it treats them separately.
  - *Scope.* The replacement can occur below future and past operators.
    Negation uses the duals of `until`, `release` and `weak_until` on
    finite traces too, with each comparison negated as a whole.
  - *The start of a statement stays.* A comparison put to true or false leaves
    `x = x`, or its negation, on its deepest read, so the statement is asked from the
    step it was asked from.
  - *What is left after replacement.* Try the same question once per
    direction, before normalizing it. A constant needs no game. Otherwise
    the ordinary direct decision applies, with the command's limits.
    Removing a comparison can separate outputs even inside a part of
    the original conjunction, so this question gets its own grouping.
    If a group has no direct game, the whole formula may still have one.
    The questions without first moves also go to the pipeline if needed.
    A trial of an executable program in `interpreter::play` is separate.
  - *The value as a first move.* The solver can test a quantified value
    as a move at step 0. For `ex x S(x)` a win with a step-0 output in
    place of x gives T. For `all x S(x)` a loss with a step-0 input in
    place of x gives F. Without inputs the test for an existential outside
    every temporal operator is exact. Under an operator, a single choice
    for all steps gives a stronger test for `ex` and a weaker one for `all`.
    For a universal choice `with_undecided_parts_as` can try one more
    input than there are comparisons with the variable. If no comparison
    still reads the first input after substitution, it makes no further
    copies. It keeps that first copy if it is T or F or if the outermost
    choice on a single trace exposes another quantifier as a first move.
  - *Clocks that end the operators.* `all z F ([t < 2] && o1[t] = z)` is
    `all z (o1[0] = z || o1[1] = z)`, a quantifier over fixed steps. Where all of these
    questions leave a formula open, its steps are written out up to the last of its
    clocks. The answer is exact then, both ways. The number of steps is the user's, so
    it comes last, and the limits of the command are the ones that hold.
  - *Two texts of one part are one letter*: `ex x (always o1[t] != x)` is the negation
    of `all x F (x = o1[t])`. The quantifier is read with its negations at the
    comparisons, `a != b` as `!(a = b)`, and the sides of an equation in one order.
  - *Outside every temporal operator* the quantifier is asked at step 0, as every
    statement is. The check of the text (`missing_temp_quants`) reads its scope as a
    formula there and refuses only a read of `t` that no operator stands around. The
    start at step 0 of a formula with a read back writes such a part too. The decision
    sends a surviving choice to the game. A clause (`is_clause_sat`) can use
    the direct verdict, including its equivalent game, and the same final
    expansion of clocked steps before reporting a remaining choice.
  - *An update* revises what was written, so a specification with `u`, or one that
    reads itself, is not played by a formula that implies it. Through the API any run
    can be updated: one that plays such a formula refuses, since the revision works on
    the clauses of the played formula, which no longer hold what the written one asks
    beside them.

## What is missing

- Route 3 always plays from step 0. A decision on the original clock from a
  later step with a time constraint or a fixed step still ahead needs route 1
  or 2. A candidate on the clock of the update has its own step 0 as above.
- A region over formulas can grow with every round of a fixpoint, and an input that
  counts down makes a stream of n bits take up to 2^n rounds.
- Clause-by-clause revision asks `pwr_memo_sat` from the step of the update.
  The interpreter reads the update with `read_history` and substitutes the
  values already played in the running rules (`played`). Route 1 declines
  a fixed read still before its start or a past operator that needs earlier
  history. A run gets its strategy from the game.

## Where it is checked

- `tests/temporal_oracle/`: an explicit-state solver written in Python that shares
  nothing with Tau or Spot. It decides each specification in two ways and
  generates the `test_repl-temporal_independent_*` cases.
- `ltl-fixpoint-route off` selects the pipeline first, which still uses the direct
  game for a clause of un-nested `always` and `sometimes` statements;
  `ltl-safety-route game` beside it gives these to ltlsynt too, so that the two
  methods can be compared.
- `tests/integration/test_integration-far_fixed_steps.cpp` compares the two
  routes on a grid of near steps and checks far steps against recurrences.
- `tests/sweep/`, `tests/unit/test_ltl_*`, `test_data_game_*`.
