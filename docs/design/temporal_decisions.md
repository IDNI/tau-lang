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
| 2. Tau fixpoints | where route 1 does not answer: `always` and `sometimes` that are not nested (`sat`), plain `always` (`realizable`) | `satisfiability.tmpl.h` |
| 3. `ltlsynt`, then the data game | everything else | `ltl_aba*`, `backends/spot` |

Routes 1 and 3 build the temporal game in two different ways and play it with the
same **data game** (`ltl_aba_data_game.tmpl.h`). `api::sat` and `api::realizable` ask
route 1 with the formula as written, before they normalize it for the others.
Both ask it again with the normal form where that is another formula: it can have
lost a part that the route does not read, as `(A && B) || B` is B.
`is_tau_formula_sat` asks all three in this order and serves `sat`, revision and the
values of type `tau`; `api::realizable` goes from route 1 to the pipeline of route 3
(`decide_realizability`), which takes route 2 for plain `always` formulas.

A validity check, an implication or the simplification of a constant of type
`tau` can ask about one normalized clause directly. On infinite traces
`clause_verdict_without_continuation` asks route 1 before unrolling it.
For example, a 16-bit stream cannot increase strictly for ever. Route 2
can take 65536 steps to prove this, normalizing a formula and proving an
implication each time. The data game can take the same steps on a decision
diagram. It chooses between diagrams and formulas itself, including for
products, quotients and remainders (below).

A path of a formula already offered to route 1 usually goes straight to
route 2. A distant step is the exception, even with `ltl-fixpoint-route off`.
Unrolling would write an initial condition for each step up to a time guard.
When the clause names a position at least 32 steps from the start, or a guard
can change that far away, the pipeline asks the game about the clause first.
The game can skip whole periods between changes
([how it works](fixpoint_route.md#how-it-works)). If it gives no verdict,
route 2 still has the full clause.

For `sometimes ([t = 100001] && o1[t] = i1[t])` the game tries the
response where the guard holds. For `sometimes (o1[100000] = 0 || i1[t] = 1)`
the first alternative has the same value throughout the trace. Choosing
zero there suffices even if the input stays zero. When checking a trace, `trace_check_sat`
first makes inputs into outputs. The game can then choose all the streams
and meet different events at different steps.

There is a cost before the game for a **single comparison** of a moving
read and a later fixed read. `hold_fixed_steps_beside_relative` writes
one case for each earlier step. Two fixed reads in one comparison also
need a window as wide as their distance. So for a mixed comparison or
one spanning at least 32 fixed steps, a clause can still take a short proof
first. `fixed_output_witnesses_event` can satisfy a fixed alternative by
outputs alone. On a trace, `simultaneous_trace_witness` can meet all events
at the first step with enough history. Both use `output_witness` on plain
bodies. A failed witness leaves the clause intact. Conversely,
`constant_input_prevents_event` rules out an event requiring
`i1[t] != i1[100000]` because the environment can keep that input constant.
These checks apply at the start of an infinite trace.

Route 2 asks every clause in one way: the inputs of a step before its outputs, one step
after the other. A clause that reads fixed steps only, as the disjunct `i1[0] = 1` of a
formula, says the same at every step, so it is asked as `always i1[0] = 1`
(`scope_bare_conjuncts_of_clause`). There is no second question for it that would ask
for some value of each stream and so choose the inputs as well.

The fixed point of route 2 says from which histories the rules can be kept for ever, "for
all inputs of the next step there are outputs" again and again. A fixed step is a constant
in it. Where a rule reads an input at a fixed step still ahead, as `i1[t] = i1[5]`, the input
of step 5 would stand in it twice, once as that constant and once as the next input, and the
fixed point would ask for an answer to both. So it is asked from step 5 on, and the steps
before by the rules themselves (`last_fixed_input`). The continuation guards
the fixed point with `[t < 5] ||` to say when it applies. The guard preserves the
lookback, since a deeper lookback would delay the other parts of the clause too. An output at a
fixed step needs none of this, as the program can take one value for both.

`run` plays the strategy of the game that decided the specification, also one of plain
`always` statements: there is no goal that could be put off, and the region it stays in is
the histories after which every later step has an answer.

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

A region is held in one of two forms: a decision diagram over codes when each stream
has a code (a small type, a bitvector up to 16 bits, a dense order, values read only
through equalities, sets read through the cells of their Venn diagram), else a formula. When the formulas leave a game open, codes are
tried once more with wider bounds.

The 16 bits keep products and long counters out of the first try. Where the values are
only compared for equality with each other and for their order with constants, neither can
occur, so a bitvector of up to 64 bits has its code at once (`width_does_not_matter`): the
diagram of `x > c` has a few nodes for each bit, and the constants cut the type into a few
ranges, whatever its width. As formulas such games grow with the product of the ranges.
Whether one specification follows from another with ten thresholds on a `bv[24]` had no end
that way.

Codes for values read only through equalities need a type with enough values for all
streams of a window to differ. That is a count, not a question for the solver: an
atomless algebra has any number of values, as has `str`, an algebra of `m` atoms has
`2^m`. As a formula it compares every pair of streams, and with a hundred outputs the
comparisons took more time and memory than the game.

When the comparisons ask only whether whole sets are equal, the game and the
revision give each distinct constant a code (`number_values`). Only a comparison
that looks inside a set needs the cells cut out by the constants. A complement
also needs the relation between a value and its complement.
When a move leaves a choice of named sets, the Mealy machine asks
`nearest_step_outputs` which set a run takes. The first code for an
unnamed set follows all the named sets, including 0 and 1.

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
of two groups are never compared. No answer changes by it: every letter is made of
comparisons, a step back moves each value by one step, and a quantifier over a value of one
group leaves the conditions on the others as they are, so no comparison between two groups
is ever needed. It also adds what would multiply. With the bits of all streams
in common layers, "each of `n` streams changes" has to remember in every layer which of them
did already: 3834 nodes for six 8-bit streams, against 144 group by group.

A letter can hold a quantifier over the values of a bitvector that no elimination takes
away, as in "o has a product with some x that is 3". The bits of x are variables of the
diagram like those of `o`, in the same layers, and the quantifier takes them out as a step
back takes out the values of a step. So the letter is one more function of the codes, and
the game has a verdict, a run and a finite machine as any other. Letters used to have codes only where the
values of their streams could be listed (4 bits). From 5 bits on such a game went to
formulas that keep their quantifiers, which give no machine. Where formulas can follow, the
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

**A quantity that can only fall is won at once** (option `ltl-falling-quantity`, off by
default until its answers have been compared with those of the rounds on many counters). With `o1[t] < o1[t-1]` over 32 bits an
attractor grows by one value at each round, 2^32 rounds in all. So it also asks for a
set of positions where the player can make every step either enter the region won so
far or stay in the set with a smaller value of one stream (or always with a larger
one). No play stays there for ever, so the whole set is won in one step.

**One formula, one game: a formula is not taken apart into clauses.** Realizability
does not distribute over `||`:

```
realizable G (i1[t]:bv[1] = 0)                                              F
realizable F (i1[t]:bv[1] = 1 && o1[t]:bv[1] = 1)                           F
realizable (G (i1[t]:bv[1] = 0)) || (F (i1[t]:bv[1] = 1 && o1[t]:bv[1] = 1))    T
```

No program can keep `i1` at 0 and none can make it 1, but one program meets the
disjunction: it answers the first 1. The older way brought the temporal formula to
a disjunction of clauses first and asked each. It needed special cases to find the
formulas for which that is wrong; route 2 still works so, and still has them
(`disjunction_needs_game`). On routes 1 and 3 the formula goes whole to the game, and
only a conjunction may be split, into parts that share no output.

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

Otherwise Tau tries codes, then formula regions. If neither gives the
answer the caller needs, Tau checks the abstract strategy against the data
and refines it. Rebuilding the codes beyond the first table's bounds comes
last. A run can need another attempt for moves even after a win.

A verdict with uninterpreted constants and the question of which assignments
win start the data game at the formula pass, which also admits class codes
with conditions. The latter question needs the regions themselves, so
`play_data_game` bypasses saved moves. A run can choose constants from the
condition of one checked strategy. An exact set of assignments needs all
winning choices, including those that need different strategies.

If a past tester would have to predict inputs, Tau tries it as the system's
output first. A win suffices for a verdict or a run. Otherwise Tau hides
the tester from the system and requires its definition of the environment.
The exact set of assignments needs this second game even after a win.

**Codes and formulas take turns.** A game that both forms of a region can hold is
tried in turns: codes in a small table, formulas with a small budget of work, then
both with four times as much, up to the table of full size. Each form is minutes
slower than the other on some games (an order in which a step compares many values
with each other fills any table, arbiters make formulas explode), and the formula does
not tell beforehand which it is. The
budgets count table nodes and formula sizes, not seconds, so that every machine
takes the same way, and no answer depends on them: both forms are exact. Games with
bitvector arithmetic have one such turn: there the work of a formula is done inside a
solver, which is asked a few questions of little work each once a table of the second
size is full, and the table of full size comes next. The price is paid by a game that needs a large
table: the smaller tables before it are begun anew each time, and with the formulas'
turns between them cost about as much again (a delay of ten steps that the
environment wins: 8 s in place of 4 s).

With a command limit, the first attempts leave half the remaining time and
memory for the abstraction. If that share stops the game and the abstraction
leaves it open, the game tries formulas and then rebuilt codes with the rest.
A caller that needs moves can retry a known win for its strategy alone. The
verdict stands even if the moves do not fit.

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

**Every fixpoint ends, so there is no limit on rounds.** Over the streams of a
formula and its constants there are only finitely many sets that formulas can
define: a bitvector is finite; `sbf`, `tau`, `qint` and `hsb` are atomless Boolean
algebras, where such a set is a combination of equations with coefficients from the
constants; `qlt` is a dense order, where it is a union of orderings of the values.
A chain of growing sets is therefore finite. This is why a growing region is
compared by its values and never by its text. `nlang` has no such bound, since a
language model need not answer as one algebra.

**A program must come nearer to its goal, not only stay winning.** From a position
where `F (o1[t] = 1)` can still be met, "stay where the goal can be met" is
satisfied by never meeting it. So a strategy keeps the distance to the goal
(the round in which a position was won) and each move lowers it. A verdict needs
no distance, a program does. Whoever changes the solver should run
`tests/unit/test_fixpoint_route.cpp` for goals that conflict at every step.

**A preference is asked among the winning moves.** `output-prefer` cannot be asked after
the strategy has chosen, since by then every output has one value. So the step of a strategy
takes the preferred values one after the other and keeps each with which a winning move is
left (`data_game_strategy::step`). The moves are those that come nearer to the goal, so no
preference puts a goal off for ever. The interpreter plays these moves even when the
strategy has a Mealy view. The view gives one move per case for display, export and
compilation. A compiled program plays its own table.

**A step asks only for the inputs that something reads.** An input is asked for at a step
where a label or a move depends on it, or where a vertex that the play can come to reads it
later, as far back as the window goes (`data_game_strategy::direct_reads`). It is looked up on
the vertices, not on the atoms of the formula: once a goal is met, the input it compares with
is no longer asked for.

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
formula. The single verdict requested alongside the direct game never retries.

**The self-check is off by default.** `ltl-self-check-steps` runs the program of a
realizable verdict for a few steps and reads the specification on the trace. It
guards against faults of Tau and costs a run for each verdict, so the tests turn it
on and the user may.

## What must stay true

- An error is never read as "unrealizable". A route that gives no verdict says so
  and the next one is asked; `append_rejected_candidate` keeps its report.
- A verdict is memoized under every option that can change it
  (`ltl_verdict_budget_fingerprint`). A new option of this kind has to be added
  there, or one question answers another. Whether traces are finite is one of them and
  changes inside a command (`ltl_finite_routing`), so the memos of whole verdicts are
  compared with it before a lookup and again before a store.
- The order of quantifiers in a step back is `all` inputs, then `ex` outputs. With
  uninterpreted constants, one value of the constant serves the whole play.
  The condition for winning a game can itself contain a stored value. Before
  binding a name, `close_over_constants` uses the same case split as the
  non-temporal decision. If part of the name is still hidden in a value,
  this closure gives no verdict.
- `realizable` and `run` must agree: what is realizable has a program to run. The
  exceptions are named in the README.
- `valid` of a formula with a temporal operator is `sat` of its negation, on that one
  road. A second one, by the normal form of the formula itself, wrote thousands of
  clauses for an equivalence of a few statements and did not end. The negation has to be the one a
  user would type: `!p || !q` for `!(p && q)`, each part asked from step 0 on. A clause
  that begins with `!` is one clause, and a
  statement in it that a forward reference delays loses the literal that says from which
  step it is asked. So the start pass moves the negation in before it starts anything
  ([time.md](time.md)). Split after that, `!(p && q)` is too late: p is delayed and its
  literal already stands under the negation.

- **A part no route decides.** `all x F (o1[t] = x)` asks one value of the whole
  trace, and with infinitely many values no proposition stands for it. Around it the
  answer is given where it does not hang on it (`with_undecided_parts_as`). With the
  negations moved to the comparisons a formula is monotone in each comparison, at every
  step and for every value of the variables around it. So the comparison `o1[t] = x`
  is put to true, and what has no program then has none; and to false, and a program
  found then is one of the formula, which `run` plays. Between the two the question is
  refused, as before.
  - *What is replaced is as small as it can be.* What does not read x leaves the
    quantifier first, finitely many values are written out, and only a comparison that
    reads x across a temporal operator is put to a value. The quantifier around it is
    then one over a single step.
  - *It is a property of the form.* A limit of time or memory that was met makes no
    part undecided, or the answer would depend on the machine. A refusal for another
    reason stays the answer.
  - *A part and its negation* are two comparisons here, so `P && !P` would be refused.
    Without inputs the question is whether one trace meets the formula, and there the
    truth of a quantifier is an output of its own beside its comparisons. With an
    input it must not be: P can depend on inputs still to come. As an output the
    program would have to foretell it, and `P <-> D`, with a D about the inputs that
    means the same, would come out F; as an input the program would know it too early,
    and an F could come out T.
  - *Every operator is monotone in its operands*, the past ones too, so a part is
    replaced below any of them. The duals that move a negation through `until`,
    `release` and `weak_until` hold on a finite trace as well, where a comparison is
    negated as a whole.
  - *The start of a statement stays.* A comparison put to true or false leaves
    `x = x`, or its negation, on its deepest read, so the statement is asked from the
    step it was asked from.
  - *The two questions have a bounded work*, as without them the refusal is given at
    once. It is counted and never timed, so the answer does not depend on the machine:
    the data game counts its own (`data_game_work_scope`), and `ltlsynt`, which counts
    none and can take exponential time over its first automaton, is not asked a formula
    of more than 32 propositions or 256 different parts (`ltlsynt_question_scope`). The
    parts are counted (`ltl_formula_size`) and not the characters: a rule written twice
    makes the text half as long again and adds no part, or one or two. Another normal
    form can still have a few parts more, so near the bound one writing can be refused
    where another is answered; none is answered otherwise.
  - *The value is a first move.* Where that leaves the answer open, the quantifier is
    read as a move at step 0. `ex x S(x)` holds where S(o) does for an output o of step
    0, so a program for S(o) is one for the formula. Where `all x S(x)` holds, S(i) does
    for an input i of step 0, so what has no program with S(i) has none. Without inputs a
    program plays one trace, whose x it knows, so an `ex` outside every temporal operator
    is decided whole by S(o). With inputs x may hang on what is still to come:
    `ex x (F ([t > 0] && i1[t] = x) && ...)` stays open where no program can name the x at
    step 0. A quantifier under an operator takes one value for all steps so, which is
    a stronger formula for `ex` and a weaker one for `all`, and never the formula itself.
  - *Two texts of one part are one letter*: `ex x (always o1[t] != x)` is the negation
    of `all x F (x = o1[t])`. The quantifier is read with its negations at the
    comparisons, `a != b` as `!(a = b)`, and the sides of an equation in one order.
  - *Outside every temporal operator* the quantifier is asked at step 0, as every
    statement is. The check of the text (`missing_temp_quants`) reads its scope as a
    formula there and refuses only a read of `t` that no operator stands around. The
    start at step 0 of a formula with a read back writes such a part too. The decision
    sends it to the game (`is_quantifier_kept_over_time`), which answers as above or
    refuses it. The road over paths (`transform_to_execution`) has no reading of
    a quantifier around a temporal operator and refuses it, whoever asks.
  - *An update* revises what was written, so a specification with `u`, or one that
    reads itself, is not played by a formula that implies it. Through the API any run
    can be updated: one that plays such a formula refuses, since the revision works on
    the clauses of the played formula, which no longer hold what the written one asks
    beside them.

## What is missing

- Route 3 always plays from step 0. A decision on the original clock from a
  later step with a time constraint or a fixed step still ahead needs route 1
  or 2. A candidate on the clock of the update has its own step 0 as above.
- The negation of a formula is not started where a part of it is false at step 0
  already and reads before step 0 at a later one, as that of
  `sometimes ([t < 1] || o9[t-2] = 1)`. A formula out of the history, or one given
  to `api::valid`, is then started as written, and `valid` decides `!(p && q)` as one
  clause: it can say T where another part fails at step 0 alone. Typed in the
  command, the formula is decided part by part.
- A line of a finite session is started before its commands run: in
  `set ltl-semantics infinite. valid f`, f is started as written, with the same
  risk.
- A region over formulas can grow with every round of a fixpoint, and an input that
  counts down makes a stream of n bits take up to 2^n rounds.
- Clause-by-clause revision asks `pwr_memo_sat` from the step of the update.
  The interpreter reads the update with `read_history` and substitutes the
  values already played in the running rules (`played`). Route 1 declines
  a fixed read still before its start or a past operator that needs earlier
  history. Route 2 keeps its invariant and goal searches for clauses it can
  read when the game declines. A run gets its strategy from the game.

## Where it is checked

- `tests/temporal_oracle/`: an explicit-state solver written in Python that shares
  nothing with Tau or Spot. It decides each specification in two ways and
  generates the `test_repl-temporal_independent_*` cases.
- `ltl-fixpoint-route off` selects the pipeline first. Near steps compare the
  two methods independently. The pipeline can still use the direct game for
  distant steps, and a run uses it for plain `always` statements.
- `tests/integration/test_integration-far_fixed_steps.cpp` compares the two
  routes on a grid of near steps and checks far steps against recurrences.
- `tests/sweep/`, `tests/unit/test_ltl_*`, `test_data_game_*`.
