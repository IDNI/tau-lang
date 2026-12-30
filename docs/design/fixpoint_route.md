# The direct fixpoint route

Code: `src/fixpoint_reduction.h`, `src/fixpoint_reading.h`,
`src/fixpoint_route.*`. Read [temporal_decisions.md](temporal_decisions.md) first:
it says what a letter, the data game and the other routes are. The user's view is
in the README, [Direct fixpoint route](../../README.md#direct-fixpoint-route).

## What it does

It builds the temporal game of a specification from the formula itself, without a
synthesis tool, and hands it to the data game:

```
realizable (G F (i1[t]:bv[1] = 1)) -> (G F (o1[t]:bv[1] = 1 && i1[t]:bv[1] = 1))    T
```

The route handles future and past operators on finite and infinite
traces. It can decide a formula without `ltlsynt`. For a verdict the
pipeline can run alongside the game. For a program the two attempts
have a [fixed order](#why-it-is-done-this-way).

## How it works

**1. A formula becomes a Boolean combination of statements.** Its leaves say
one of three things about a *past* formula p, whose truth is known at its step.

| literal | meaning |
|---|---|
| event p | p holds at some step |
| recurrence p | p holds at infinitely many steps |
| start p | p holds at the first step |

```
always B                          not event (not B)
always sometimes B                recurrence B
sometimes always B                not recurrence (not B)
p until q                         event (q, and p at every step before)
always (r -> sometimes g)         recurrence (no request r is waiting for a g)
```

The reduction numbers these formulas separately. A connective keeps its sorted
operands together so deciding a literal at a vertex takes one pass over them.
Only the temporal reduction needs the implication checks between operands.
A letter keeps its shortest spelling as a tree of numbered connectives.
The same evaluator reads that spelling as a formula or as a letter with
the clock set.

**2. What a past formula remembers is one flag for each `since`.** `once` and
`historically` are kinds of `since`. The flag is the usual one,
`f = q || (p && f one step before)`.

**3. Where no rule of step 1 applies**, as for untils nested on both sides or a past
operator over a future one, the formula is *followed*: after each step what it still
asks is a conjunction of disjunctions of its untils, and one flag says which
disjunction is open. Splitting into cases by what recurs first brings every formula
to a shape where these flags decide it. `tracked` splits the cases and
`open_waits` sets the flags. A start asks once, an event asks for a goal
from the start, and a recurrence asks for it again after each success.
At a finite end only disjunctions containing a weak until may remain open.

The flags and their guards use the same disjunctions as keys. The reduction
removes redundant alternatives in reverse order, both for these guarded
clauses and for the conjunctions in the rules. Equal alternatives keep
their first occurrence.

Before following past operators, `made_of` collects the letter invariants
required by the outer conjunction. A clause can use one only if both start
at the same step. A disjunct supplies no premise to its neighbour. The
premises remain in the formula. Thus under `G !p`, even inside a since,
`F p` and `G F p` are false throughout the clause. On a two-valued stream
the equations to zero and one are opposite letters. On an atomless algebra
they can both be false.

A guard can delay the invariant. For `G ([t < 1] || !p)`, the only possible
witness for `F p` is at step zero. At every step `F p` therefore has the
value of `p` at that step, and `G F p` is false. With a longer prefix,
`under_invariants` leaves the single goal in place if a witness after the
first step is possible. It checks the counterexample at the clock boundaries
and in the steady tail. A fixed read coinciding with a moving read at one
step gives no evidence about the rest of the stretch.

**4. The game.** Each event and each recurrence first gets a small game of its own.
The game of the expression walks them side by side. Both constructions
keep one system vertex per state and one environment vertex per pair of
a system vertex and an incoming priority. When one side has won a literal
it is replaced by its value, and the expression shrinks. The recurrences of what is
left are played on its Zielonka tree, where an event that is still open counts as
not happened. The tree gives the smallest memory a parity game for them can use; for
GR(1) it says which goal is served next and which assumption is awaited.

**5. Vertices that play alike are merged**, and the data game solves the result.
The reduction visits strongly connected components in closing order. It
collects both possible winners in one pass, sending vertices with one
possible winner to that winner's sink. Priority reduction and merging
share the decomposition of each unchanged arena.

`letters::changes` marks each named step and its successor and returns the
start of the steady tail. The questions without time use `constraint_steps`
to sample step zero and both sides of each time constraint, including the
numeral itself.

Between the marked boundaries `count_first_steps` keeps a stretch of more than 64 steps that
read alike as one repeating step. `in_layers` records how many times it plays.
The data game solves the tail first. Then `play_layers` works backwards,
choosing outputs inside the choice of inputs at each step. Once the whole
vector of winning regions repeats, the same moves through the layer give
the same cycle again. Only the remainder of the distance modulo the period
is left to play. An alternating output thus keeps its parity at step 100001.

Each numbered past formula records whether it reads fixed positions alone
and whether it uses a flag. `fixed_row` puts a comparison of fixed positions
at the last position it needs, both for `placed_fixed` and for a flag
remembering the comparison. On an infinite trace the comparison has one truth value under
`sometimes`, under `always` and beside them. A validity check can leave it
where it stands when it asks for a trace that refutes the formula.
`placed_beside_fixed` separates fixed alternatives from moving ones.
`placed_moving` reads the latter at the stretches where they apply.
Thus a `sometimes` that mentions only the current inputs and outputs
and time guards needs no separate search through the numerals.

A statement that starts before such a position asks for the comparison at each of its
steps. Where a time constraint stands in front of it, as in `[t >= 2] && i1[2] = 1`, no
step before position 2 depends on it (`early`), so one flag remembers it from there on
(`recalled`). Else the statement is told by cases, once with the comparison true and once
with it false, and each such comparison doubles the game.

The files: `fixpoint_reduction.h` does steps 1 to 5 and knows no Tau type; its
letters are numbers. `fixpoint_reading.h` prepares finite traces.
`fixpoint_route.tmpl.h` reads a Tau formula into them, gives the
letters their meaning and calls the data game.

**6. A set of programs is one game over several formulas.** The game of a formula reads
each letter in one way, so it is a deterministic automaton too. With
`program-set-route runs`, and with `streams` where the compiled set reads steps before
step 0 and would go to `ltlsynt`, the automata of the literals of an expression over type `tau`
(the clauses of the positive ones joined, a complemented one with its winner turned round),
all over the same letters, are put into one arena, where a run that breaks a complement
is searched for by the system alone (`src/run_product.h`, and
[tau_algebra.md](tau_algebra.md) for why that decides the set). This needs the exact
game of each formula: a neighbour with the same winner accepts other runs. A formula
with a step far away gets a vertex for each step up to it.

## Why it is done this way

**Build the game directly.** The reduction reads every temporal operator,
nested in any way, a past operator over a future one included: there is
no list of shapes. The alternative `ltlsynt` translates the formula
to an automaton first. It runs in a separate process and is unavailable
on WebAssembly.

**Two ways to a verdict over infinite traces.** The first allowance of work
determines when the reduction tries a smaller game. If the game still needs
more work, the reduction increases the allowance fourfold and continues.
If the route gives no answer, the caller can still ask the
[LTL pipeline](temporal_decisions.md), which checks independence itself.
`ltl-fixpoint-route off` selects that pipeline first.

**Neither way is the faster one on every formula.** A choice between untils nested
to the left is decided by the direct game at a depth where `ltlsynt` has no answer.
Under the assumption that an input recurs it is the other way round at a smaller
depth. Counting the operators of a formula does not tell which of the two ends first.

**A verdict on infinite traces.** After `ltl_game_alone_checks` checks
of the limits, `by_game_or_pipeline` can ask for the verdict both ways.
The game starts again while a child tries the pipeline as with
`ltl-fixpoint-route off`. For a quantifier over data, including the
places of a table, `formula_for_pipeline` supplies the normal form.
The first definite answer counts. The child prints nothing. If it
gives no answer or the joint memory use reaches the limit, the game
continues alone. The memory of a tool the child runs counts too.

**A program.** `ltl_to_safety_formula_full` tries the routes in a fixed
order. It gives the direct reduction `program_work` and a first round
of games with their own bounds. If unfinished, it tries the pipeline
with a limit on the size of the question to `ltlsynt` and on the work
of the data game. These are counts, so the call to `ltlsynt` can still
take a long time. A program or a verdict of unrealizability ends the
search. Otherwise the direct game starts again without the first bound.
If the tool is missing, fails to start or is stopped from outside, Tau
warns that the program can differ. A memory limit reached by the tool
ends the command.

For both choices `pipeline_may_be_asked` excludes bounded questions,
planned revisions, play from a later step or a given start, an algebra
that asks an oracle and `bv-solve-timeout`. The concurrent verdict
also needs a child process, unavailable on Windows and WebAssembly.

**Verdict and program.** Where the direct game supplies a strategy,
its regions and distances determine both the verdict and the moves,
including for recurring goals. A verdict alone need not yield an
executable strategy.

**Written updates.** A rule can hand `u` a value that reads the run.
At step `s` its first step is `s+1`, so its `o2[-1]` reads `o2[s]`.
This relation matters even before a program has a move to play.
For instance, let C test that
`o1[-1] = 0`. Requiring `u = C` and `(u = 1) <-> o1 = 1` on a bit
has no solution. Giving the player an arbitrary C in advance would
allow a spurious choice of `o1`.

`interpreter::play` and `verdict_of_tree` both use
`written_values_at_step` on the marked rule. A lone copy independent
of its destination can pass its text to revision. Even one equation
can inspect its destination. For example, `u = u' & C` requires C to
be empty, and in `u[0] = { u[-1] = 0 }:tau` the proposed u is full
if it is empty and empty otherwise. No proposal works. For these
comparisons, `unplayed_steps` exposes the
samples before the rule is split into games, before a step can
eliminate `u`, and before `valid` renames inputs. For example, the
equality with C becomes `o1[t] = 0 ? u[t] = 1 : u[t] = 0`. Repeated
uses of the same sample read the same stream and step. A test solely
of samples splits on its truth, regardless of the size of their type.
What is left of the values after a test is asked for only once, so a
conjunction of tests costs its length and there is no count of them.

**The origin of a value.** `written_target` uses the destination of
a copy as the writing step. In `u[1] = o4[0] & C`, o4 supplies its old
value, and every literal in C reads `[-1]` at step 1. A test without
a destination uses the common date of the streams carrying the set.
All the operands of a term retain that origin, even those omitted
from its simplified trace formula. In particular a complement changes
membership and leaves the date alone.

At local step j, the run clock reads s+1+j. `written_at_starts`
uses the changes of the run-clock constraints to find when the
remaining question stops changing. Each possible start up to that
point uses the same sample substitution and `unplayed_steps` puts
the clock on local time. Where the run clock alone distinguishes
steps, repeating an identical step has no effect, so one start per
stretch suffices. For example, `G [run >= 2]` fails at local zero
when s is zero and holds forever for every later start. In
`G ([t = 1] -> [run >= 4])` the comparison is at s+2, and the set
becomes full on move 2. A fixed write has just one start.

A zero or one test of a quoted program asks the same question about
the rule inside the quotation before the algebra simplifies it.
Its u is an output of that program. Each such decision binds its own
samples. A test of two different sets would need to preserve their
individual members, so a change that preserves only the verdict of
the inner question cannot be used there.

**Comparing sets at a move.** When a test also reads a step of the
new program, `written_sets` takes the comparisons of the same output
together. For example, suppose the rule requires `u = A` at every
step and tests `u = B`, where A requires `G o2[t] = o1[-1]` and B
requires `G o2[t] = 0`. Use a parameter p for this move's o1. The
set of programs in exactly one of A and B is nonempty for precisely
`p != 0`. The update can keep o2 at p forever, and when p is zero
the requirements coincide. Negating the condition and putting the
sample back gives `o1[t] = 0` in the outer game. The run still writes
A, so revision sees the text that refers to the actual move.

In general, equality asks whether the symmetric difference is empty.
Inclusion asks whether the left side intersected with the complement
of the right is empty. Disequality negates the answer to equality.
`written_set_region` asks the game on runs of the literals for its
winning condition on the parameters (`condition_of`). It can also
ask `ltl_constants_condition` on the compiled set. Both let different
input paths witness different complements of a single program. All
paths and all operands share the parameters. A witness chooses any
other constants of the quotations before the result is negated.
Only the samples become reads of the outer game. Their widths and
the number of possible sample values do not enter the construction.

An unconditional data equation can already supply a sample, including
one in a comparison with an offer. The equation stays in the game.
Every emptiness question binds its parameters at the date of the
comparison it answers. For instance, in the test of a moving copy
against a fixed value at `u[1]`, the copy's `[-1]` is move 1 and
the other value's `[-2]` is move 0. Changing the order of the
conjuncts cannot change these dates. The cache uses both the date
and the set term. The two directions of a symmetric difference
use the same entry.

An unconditional copy between outputs at each step gives two
names to one choice. The comparison uses that choice throughout a
chain of copies and keeps the equations relating the outputs.
An unconditional copy of a value fixes u. Evaluate the other tests
at that value and retain the actual copy. This lets `valid` negate
the equality and an exported strategy write the required set.

Where the rule leaves a choice, each direct equality gives a possible
value. For the other choices write the tests as `P(u) = 0` or their
negations. Each collection of positive tests permits the interval
from the union of their P(0) to the intersection of their P(1)'.
Take the lower endpoint on one side of a fresh split and the upper
on the other. The split uses an output absent from the literals, so
it cuts every nonempty cell they define. A zero test holds on this
choice exactly when it holds at both endpoints. Thus every negative
test achievable anywhere in the interval holds on that same choice.
Even for inconsistent bounds the constructed set has its actual
tests checked. For a decision alone private outputs select a choice
per step, shared by every occurrence. A read of `u[0]` and a read of
`u[t]` at zero therefore see the same choice and samples. The number
of intervals can grow exponentially with the number of distinct
bounds. A compulsory copy needs no intervals.

**Several sets on one move.** When a separate set output or an
offer occurs in the tests, `written_sets::joint` partitions the
universe by membership in the literal sets. For example, A and B
give the four intersections of A or its complement with B or its
complement. The inner games tell on which samples each intersection
is empty. An equality or inclusion needs to hold on every nonempty
intersection. Negate the whole equality for disequality.

Within one such intersection the literals are 0 or 1. Each stream
has one restriction there, shared by all comparisons. Any nonempty
piece can be split again, using an output absent from the literals.
Thus each restriction can range over an atomless algebra of its own,
as in `set_codes`. The inputs choose their restrictions first. This
needs the partition to be known to them. Even a cell which is always
nonempty could change its members with a current output. An equation
copying a current input to that output supplies its value in time.
The number of intersections depends on the literals, never the number
of words of a sampled type.

**What a run writes.** Interval selectors and the split are internal
to a verdict. A run with positive bounds writes the intersection of
the active upper bounds, including each required copy. The union of
the lower bounds must be contained in that intersection. A requirement
of nonemptiness can also be checked at this greatest value. A step
with only a lower bound can take 1. A step with no active rule takes
0. Where each rule copies a value under a different equality on the
same input, only one can apply. The data algebra identifies the keys
and the copies stay as written, with no games between their values.
For other alternatives the live player keeps the marked step relation
and its ordinary preference among solutions. The proof of existence
does not put a selector stream or a split into a running rule.

A comparison can be the only constraint on an output of the current
move. Two sets testing `o2[-1] = 1` and `o4[-1] = 1` on bits can both
equal `u` by choosing equal bits, starting with the first move. This
introduces no input and supplies no missing history. Even when the
condition holds for every value, the run needs to play the output
for revision. A self-equality keeps its name in the rule that
`collect_streams` reads before simplification.

An input can stand in the values alone. A fixed negative read makes
it an input of the move even when the value reaches u through another
output. In a verdict this includes `this`, which the environment
chooses. In a run the interpreter supplies the running specification
itself. A moving read such as `i2[t-1]` inside the value alone
leaves the unobserved prefix free across its literals. Other samples
in the same value still bind to their own moves.
A copy that still reads the run keeps its mark `run_update`
and each step supplies the sample. A clocked test of an offer arriving
from outside stays with that step's reader, which sees both the offer
and the rule against which it is compared.

**Where a decision stays open.** The joint comparison needs one
writing date for all the restrictions, an exact condition on the
samples and, for an offer, a partition known before the outputs.
In `sat u[0] = { o2[0]:tau = u[-1] }:tau` the proposed u changes
the set used to choose u itself. This is a mixed test of u and a
new program. A test solely of u, as in `{ u[-1] = 0 }:tau`, can
still split on its truth. In
`sat G (u[t] = i0[t] && i0[t] <= { o3[0]:bv[1] = o2[-1]:bv[1] }:tau)`
the offer arrives before o2 is chosen. Neither unresolved joint
question can be decided by comparing the sets over every past.
The decision reports the obstacle and the comparison. A strategy
request that would require exporting the private choices also stays
open. Constants outside update carriers keep their ordinary comparison.

The past-operator case `written_once_that_the_move_meets_is_1` in
[written_values_at_a_step.txt](../../tests/repl/regressions/written_values_at_a_step.txt)
now calls for a refusal until the decision can read the prefix.
The live interpreter still handles earlier history, including
`value_that_reads_two_steps_back_can_run`, whose first applicable
step has a predecessor. That run and
`two_values_that_the_moves_empty_beside_a_past_can_run` remain open.

**Text shown by the interpreter.** A greatest write can strengthen
`u <= A` to `u = A`. For example, take
`run 1 steps G (o1[t]:bv[8] = i1[t]:bv[8] && u[t] <= { o3[0]:bv[8] = o1[-1]:bv[8] }:tau && o5[t]:tau = this[t])`
with input 7. The write must impose 7 on the next o3. The copy of
`this` should still show the bound. The game no longer supplies a
private selector or a split to print, but the interpreter can still
show the strengthened equality. To preserve the spelling, retain
the marked rule before `interpreter::play` calls `written_values_at_step`
in `src/interpreter.tmpl.h` (2021). Use that rule in the assignment
to `quoted_spec_` (2162) when the rewrite changed it. Carry surviving
rules through `quoted_after` (10376) even when no constants were
chosen, and use that text in the update report (10760).

Before any code window, `solve_data_game` finds remaining values marked
`run_update`. A class for one stream already commits to all its tests.
When the comparison can affect a move, a private input per distinct
text supplies candidate moves. The interpreter checks their agreement
with the supplied values. A loss or a condition on only some rigid
constants in that game cannot settle the original game.

For copies, `step_names_its_sets` checks the edge labels. After fixing
the known predicates, each usable output edge must require the same
positive equalities of whole values. Copying their names preserves
a win when names coincide. With at most one required equality with a
current output on each path, a loss counts as well.
The ordered diagram places the equality variables together, so a path
requiring two visits two consecutive equality nodes. Only then is a
loss on names left open. This lets a rule pass on a large update without
deciding its contents or adding an input to the table.

**The formula is read as written.** The reduction reads every connective
without first converting the formula to normal form. Each rewrite preserves
the value on every trace. The rewrites can be checked separately on random
words. The reduction uses the interface of operations on letters listed
at the top of the file and can be tested with letters over 0 and 1.

**Comparing descriptions.** The rules first get a turn on their own.
If that turn is inconclusive, `shorter` can follow the whole or follow
individual parts within the rules. It doubles the flag allowance until a
description succeeds. The existing game search can also resume with more
work. An interrupted attempt supplies no verdict or refusal.

After a success, `beside` allows the competitor up to eight times the steps
that success took. Eight is a tuning choice. A step is a counted iteration
or a request to construct or reduce a formula. This includes pairs inside
products and absorption of guards. The same bound applies at a finite end
when trying the opposite polarity. A competitor starts no comparisons of
its own. Comparison steps earn no further allowance, and the sum of all
comparisons is also bounded by eight times the other steps in the reduction.
The enclosing game still accounts for every step and the growth of its
letter table.

The completed description with fewer flags wins. If the second attempt
runs out of steps the first stands. Unwinding a trial restores the enclosing
bounds and skips unfinished memo entries. A completed start, event or
recurrence can be reused by its formula number, including when a rule asks
for one way of a disjunction. Failure to follow the whole at a given number
of flags is recorded separately from failure of the rules. Placement also
keys on the starting step, and a finite end keeps its own conditions.

**A verdict during revision.** A running rule can be asked on the run
clock before the revision supplies the played window. An incoming update,
including a value written back from `this[t]`, has its local clock shifted
first. For a verdict without a supplied window, `game_of` starts the game
up to one lookback earlier and starts its clauses at the requested step.
This keeps a single value for each earlier output. The installed game
uses the supplied history. For example, if only step 2 can meet a goal
and it requires `o2[t-2] = 1`, starts 1 and 2 admit the play with
`o2[0] = 1`. From step 3 the opportunity has passed.

**When a game is large, a neighbour may answer.** If a *stronger* formula is won, so
is the formula, by the same program; if a *weaker* one is lost, so is the formula.
`G q` for `p R q` is stronger, `F q` for `p U q` is weaker, and such a formula often
has a tiny game. Two neighbours are asked first, also when the formula's own game is
made but has more than 64 vertices and theirs is at most half as large: every goal met
at once (`q` for `p U q`), and every wait allowed to last for ever (`p W q`). Neither
has a state for what is still waited for.

Then it is settled which goals recur. The game of n goals that each wait for an input to
recur, `(G F i_k) -> (G F o_k)`, follows in which order they were met last, and there are
n! orders. But the system may serve every goal, whether it is asked or not: "every
`o_k` recurs, and the formula holds then" is stronger and has n turns to take. In the
same way "some `i_k` does not recur, or the formula holds when all do" is weaker, and
shows that the environment wins by asking for everything. Both are also tried with "ends"
in place of "recurs" (`settle`). For 8 such goals this leaves 26 vertices of some hundred
thousand, for 32 goals 98.

A goal asked once, `F o_k`, holds when `G F o_k` does, so the same is asked of such goals:
"each of them recurs" is stronger and has n turns, where there are 2^n sets of goals
already met. In the same way "one of them does not recur" is weaker than "one of them
never holds". Goals that cannot be met again, as each step of a climb, are lost in the
stronger formula, and the other ways decide them.

Then the caller can try its other game.
Only if the original game is still missing does the search change one operator
at a time. It spends a fixed share of the work on neighbours and the
rest on the formula itself, so it costs at most a constant factor and every answer
is exact. A program found this way may do more than was asked. For a program the
formula's own game therefore gets 64 times more work before a neighbour is tried
than for a verdict, and is played whatever its size once it is made.

**What is still asked can be bits instead of vertices.** A game with a vertex for
each set of open requests has 2^n of them for n requests, and most of those vertices
have the same moves. The flags of step 2 can also be hidden outputs `o__bit<n>`, each
fixed by its own equation and read one step back. The game then has only the vertices
of the goals, and the data game holds the sets of requests in its decision diagrams,
where the sets that behave alike share nodes. A formula whose explicit game has at
most 64 vertices keeps it, since a small game is faster without the extra variables.
Above that the game with bits is tried within a fixed amount of work, before the
neighbours. The nodes of its labels count as work while they are made: all it asks is in
one label, and for a program that keeps one of five promises, more than 100 bits, that
label alone would fill the memory, where a neighbour has four vertices. A run plays it too; its strategy keeps the bits to itself, so they are in
no output and no memory of the run. A machine (`gen`, `compile`, an exported circuit)
is built from the explicit game, since it would have a state for each value of the
bits, and so is the plan of an update.

**Variable order affects diagram size.** The data game orders streams
as the formula reads them. A bit `o__bit<n>` comes as soon as the
streams that set it are present.

**Points of an order are related only where something compares them.** A value of
type `qlt` is known by how it stands to the other values and constants of the window.
That all these relations together are an order is a condition on every three points,
and over ten points it no longer fits in memory. Forgetting a value only needs the
points it is compared with, which are then related to each other. A program takes the
values of its move out in the same way and places them again in turn (`settle`);
[`temporal_decisions.md`](temporal_decisions.md) says why no other relation is needed.

**A step tests the goals it meets one after the other.** Of n goals a step can meet
any set, and an edge for each set would be 2^n of them. What the game needs is only
which goal the play waits for next (the leaf of the Zielonka tree), so each vertex
asks for the goals in the order its leaf does and has one edge for each outcome.

**A stream that one value decides is played at that value.** The same
player wins `G (i1[t] = 1 -> F (o1[t] = 1))` and `G F (o1[t] = 1)`.
For an input read only in comparisons of that stream alone, a solver
checks for a single worst value in all those comparisons. For a verdict
it can also check for a single best output value, and the comparisons are
decided before the game is made. For a program the game with the worst
inputs is a neighbour: the formula's own game is tried first, since a
program found so may answer requests that were never made.

**Work is counted.** The reduction counts work when choosing descriptions,
neighbours and orders. See [same_answer.md](same_answer.md) for what
can vary.

Some operations are expensive to quantify over (`long_operations`).
Examples include floating-point operations, products of variables,
shifts by a variable and quotients involving several variables.

A few questions are asked with a bound on their work (`fixpoint_route_verdict_within`):
there another way answers past it. What is counted are the steps of the reduction, the
entries of the table of the codes and the sizes of the formulas in the formula regions, but
not the time of one question to the algebra. So a game with one of these operations is
played there on the codes alone, whose table is counted whole, and above 16 bits, where a
value has no code, there is none. For other arithmetic games the formula
regions remain available.

**A fixed step read at every step is held.** For a moving read beside a fixed
one, as in `always o1[t] = o2[100000]`, the first reduction can decline the
comparison. It declines a letter when more than 8 steps wait for the same fixed
step (`most_waiting`), as in `always ([t < 16] -> (i1[t] = 0 -> o1[t] = o2[16]))`:
what they ask would be one label at that step, which can double with each of them. The 8 is
a choice: this one is quick with 12 steps, and with 16 it is not.
Then `game_of` tries again with `hold_fixed_steps_beside_relative`.
A hidden stream copies the value at the fixed step k and keeps it. Over infinite traces,
where the formula reads no input, the system chooses that value at step 0: the stream
keeps one value from step 0 on, every step reads it, and nothing is written for the steps
before k.

Otherwise the comparison reads the copy from step k on, and what an `always` says of the
steps before k are bounds of the value: `always (o1[t] = o2[k] || i1[t] = 0)` asks, at each
step before k where i1 is not 0, that o2[k] is at least o1 and at most o1. Two hidden streams
hold the join of the lower bounds and the join of the complements of the upper ones, and at
step k the value has to lie between them (`demands_as_bounds`). These are three
statements, however far k is, and a program still chooses each earlier output before it sees
later inputs. For `str` and `qlt` the equation compares a single fixed read with a term
without fixed reads. One hidden stream records whether an earlier step asked for a
value, and another holds that value. All requests must agree (`demands_as_one_value`).

`demands_before_a_fixed_step` handles a disjunction without forward reads in which
one equation contains all the fixed reads. In a Boolean algebra these reads can stand
under meets, joins and complements. For m distinct fixed reads (at most
30 in a Boolean algebra, one for `str` and `qlt`) the reduction uses 2^m
streams. It applies only if more than 2^m steps before k remain after
the time constraints have been evaluated.

Other parts and `sometimes` statements name the earlier steps separately, as in
`o1[0] = o2[k]`, `o1[1] = o2[k]` and so on, each read when
both its values are known. In a statement with another temporal operator inside, and over
finite traces, the comparison itself has a case for each step before k, which reads ahead.
Over infinite traces such a statement is asked k steps late at every step, and its game
keeps k values of each stream; over finite traces no statement is delayed. These two ways
write something for each step before k.
The repetition of layers saves work **after** this construction. This is
why the [clause checks](temporal_decisions.md) still try a witness or a
constant input when such a comparison occurs in an event.

**A statement over far fixed steps is read comparison by comparison.** `o1[1000] = 0 &&
o1[2001] = 1` says the same at every step, under `always` as beside it. A letter reads
all its steps at the last one, so the two in one letter would have a window of 1001 steps, and
whether they shared one would depend on the brackets. So each comparison is a letter of its
own, and those of a conjunction or disjunction with the same last step are one. The
distance between separate
comparisons can be skipped. A single comparison such as `o1[0] = o1[100000]`
still reads both positions in one window.
A statement whose steps lie at most eight apart, or no further than the formula looks
back anyway, stays one letter. Beside a rule that looks back,
`[t = 0] -> (o1[t] = 1 <-> i1[t] = 0)` is one about step 0: comparison by comparison,
each rule of that kind would give the reduction twice as many cases to go through. A
window of a few steps costs less in most cases; the eight is a choice.

**Finite traces are infinite traces with an end.** A hidden output `alive` holds up
to the last step. Reading this into the formula once was simpler than a second game,
and the system chooses the end, as LTLf wants. Every clause is asked at step 0: a
comparison that reads k steps back stands beside `[t >= k]` or `[t < k]`
([time.md](time.md#finite-traces)), so a part of a clause that holds no temporal
operator is one letter, never split into the constraint and the read it covers.

A read d steps ahead delays its clause by d steps. Where a past operator occurs,
the reading writes the delay into the formula that the environment also receives.
Before step d a moving literal must either hold or fail. One bit records which.
Negation flips it and a temporal operand sets it according to whether it must hold
throughout or supply a witness. Without a past operator the clause starts at d.

The game with the end in it also gives the values of the constants it is won for, as over infinite traces
(`fixpoint_route_constants`).
What a formula asks of its end is asked
of one step, so all of it is one event there: `F p`, `G q` and their Boolean
combinations do not wait for the end each on its own. In the same way all that a
formula says of one fixed step is one event, over infinite traces too: with one for each
comparison the game would have a vertex for each set of those that came. The only game
beside the formula's own is the one with bits. A stronger or weaker neighbour is not asked, since
it could ask something after the end.

**A set of programs is a formula like any other.** Its compiled form
([tau_algebra.md](tau_algebra.md)) has hidden outputs, some with a value chosen before
step 0. The game picks the values before step 0 like the outputs of a step, so nothing
more is needed.

**The strategy of the environment is a program of another formula.** The data game
builds the strategy of the system only. Where the system loses, the environment
wins, and what it plays is a program for the negated formula with inputs and outputs
swapped (`environment_specification`). The environment picks the inputs of a step
before it sees the outputs of that step, while a program reads the inputs first. So
in the swapped formula each output comes one step later, all it says of step t is
asked at step t + 1, and a time constraint starts each clause one step later than
in the original: asked at step 0 it would read the output of a step that
never was. One solver and one kind of machine then serve both players, and a game
that neither player wins would show at once as an internal error. Over finite traces
the formula is first read over infinite ones, and `alive` is an input for the
environment.

**Parts that share no output can be played separately.** A verdict can
split a conjunction at any size. A run tries the parts first above
eight stream positions (`o1[t]` and `o1[t-1]` count as two), with
`ltl-compositional`, or for points of an order. Otherwise it can try
the parts if the whole game yields no strategy. Playing separate games
can change the values printed by a run.

The system wins a conjunction of independent parts exactly when it
wins each part. Reordering the rules or grouping them under one
`always` does not change the partition. Shared choices join parts as
outputs do. These include
a constant, an operator, a hidden stream, and an input when the question
asks for one sequence of inputs, as in the negation used by `valid`.
A losing part gives F even if another part remains undecided.
`conjuncts_under_time` distributes the same start condition to each
conjunct. For example, `[t > 0] -> (A && B)` becomes
`([t > 0] -> A) && ([t > 0] -> B)`.

In a run, plain `always` parts can share a game. Parts that read
points of a dense order (`qlt`) are played separately.

The route plays the parts only when it has a game for each of them. Otherwise the
pipeline decides a formula with a game operator part by part, and asks the route again
for each.

**A number that one value stands for is no number to remember** (`dominated_number`).
`ex n S(n)` picks n once, for every step, so in general it stays in front of the game, one
copy of S for each value. But where some value m does at each step all that any other
does, whatever the streams are, `ex n S(n)` is `S(m)`, and each part of it is asked with
an `ex n` of its own at its step: `ex n always (o1[t] <= n && o1[t] >= i1[t])` is `always
ex n (o1[t] <= n && o1[t] >= i1[t])`. Whether there is such an m is one question without
time. It is asked for every type and width, with inputs too, and what it gives is the
formula of a program as well. Over finite traces the guards of the reads stand in the text
(`guard_reads_outside_trace`), and the question asks for every value of them.
This check has no independent wall-clock cutoff. It respects the configured
solver budget and skips some expensive products (`can_take_long`).

The one-step game and the question about a quantified number collect plain
`always` bodies together (`always_together`). The one-step strategy keeps
the last rule first. Both a window of outputs and an input followed by an
output use `close_step` to bind the reads of the step.

**Independent steps** (`closed_question`). For a verdict from step 0
on infinite traces, `question_without_time` excludes free names and
named endpoints. `plain_reads` excludes inputs, calls, uninterpreted
constants, values of type `tau`, past operators, starred reads, reads
ahead and fixed reads before step 0. Each invariant must constrain
one relative step at a time. Statements over fixed steps are checked
together. The check keeps quantifiers around the parts they govern,
without enumerating the values of the type.

`event_window` accepts a goal with no fixed read whose clock tests
are weakest late (`weakest_late`). For existence of a trace, such a
goal can recur arbitrarily often. `somewhere` also accepts `always`
around these goals, with conjunctions, disjunctions and quantifiers
between the operators or around both. `sometimes always A` with a
stream in A requires a lasting rule and falls outside this check.

In the fragment where the system can place a witness arbitrarily late,
the check can ask for `sometimes A` in place of
`sometimes (sometimes A && [t >= 4])`. The two can disagree on a given
trace. Where a rule says less at an early step, a positive answer stands
but a negative one leaves the question to the game. The parts are asked
one by one. One F suffices for F, and T requires every part to give T.
For expensive products the question can run in a child process alongside
the game (`run_bounded`, `question_answered`).

**Fixed steps with inputs.** `closed_question` refuses inputs. A formula
whose reads are all of fixed steps from 0 on has a question of its own
with them (`fixed_steps_in_turn`). The steps are bound one inside the
other, the inputs of each outside its outputs, and a conjunct stands
where the last step that it reads is bound (`bound_by_steps`). No other
step is asked for anything, so both answers are verdicts. An `always`
around such a formula says the same. The game of such a formula would
carry every value from its step to the last one that reads it.

**One value for all steps.** On infinite traces, for a body reading only
the current step, `one_value_for_all_steps` tests `ex x all i ex o A(x)`
for `ex x always A(x)`. Here i and o are the inputs and outputs of A.
The choice of x may include a tuple or a function represented by its
coefficients. The check tests eligible disjuncts separately and gives
a verdict only. It does not cover finite traces, reads of other steps
or a prefix such as `all y ex x always A`. For example,
`ex x:qlt always i1[t] < x` is won on finite traces and lost on infinite ones.

These questions are asked in one place (`question_without_time`), of a formula
without free variables or rigid names at its depth. A stored value can have
names of its own. This route gives a verdict alone (`verdict_without_game`).
A strategy that is asked for beside it comes from a game.

**A finite trace is ended where that wins.** The system can end the
trace at step 0, even for some formulas that mention later steps.
For example, the following has a win at step 0.

`sat G (o1[t] != i2[3] || i2[0] = i1[1] || i1[0] = i1[t] || i1[t] = o2[t])`

Its full game still keeps a copy of the input read at step 3, with a region for every way
the values can lie. So for a finite verdict alone, `play_game` tries the following.

1. If the arena is ready, try the whole game with 8192 units of work.
   Either verdict settles it and saves the extra questions.
2. If building the arena exceeds its first allowance or the short play
   gives no verdict, `ended_at_once` adds `G [t <= k]` for k = 0, 1, 2 in
   turn. Each gets 32768 units for construction after the first allowance
   and a bounded play. A win proves the formula. A loss leaves open every
   longer trace.
3. Then `by_pipeline` asks the LTL pipeline about the original finite
   formula. Its automaton can expose a loss with far fewer positions.
   The direct route continues building or playing while each tool runs
   (`work_beside_tools_scope`). When the tool writes or closes its pipe,
   the reduction yields or `question_answered_scope` interrupts play so
   Tau can read the reply. Finishing the arena can end a tool before
   the winner is known, so the pipeline can be asked again during play.
   A pipeline failure leaves the direct game available.

The two ways to the full verdict can duplicate work here too. The pipeline
bounds its data game and the size of the question to `ltlsynt`, but even a
small formula can take a long time. The translation by `ltlfilt` comes
before that size check. Waiting for the tools to finish could spend the
whole command limit before the game resumes. Waiting for the full game
first could likewise prevent the smaller automaton from deciding in time.

**Steps that never meet in a comparison are games of their own** (`ltl_copies_over_time`). The
game of `G ([t > 47] -> o1[t] = o1[t-48] && (o1[t-24] & o1[t]) = 0)` has a position for each
value of a window of 48 bits. Step t is compared with the steps
t-24 and t-48 alone. The distances between the steps that one conjunct reads have a
greatest common divisor, 24 here, and steps with another remainder never meet: the formula
is 24 formulas, one for each remainder, that share no value of a stream. Each is the same
one with a window of 2 bits. The conjuncts of a body are taken one by one, so that one
`always` or several give the same copies, and where a conjunct alone would start earlier
the start of its body is kept as a time constraint. Copies that a time constraint or a
fixed step tells apart are different games; equal ones are played once. With inputs it
holds as well, since each copy reads inputs of its own steps only.
Only a verdict is found so. A program has to play the copies in turn, which no part of the
interpreter does, so `run` still needs the whole game.

## What must stay true

- The two sinks: vertex 0 is won by the system, vertex 1 by the environment.
  Priorities are max parity, odd for the system.
- What a decision asks from a later step (a revision) may read an earlier step only
  when the run gives its value. Otherwise the route answers "not taken"
  and never guesses.
- A letter that reads a fixed step ahead of its time has to be read at the step where
  the value is known (`instance`, `last_fixed`).
- `gen` needs a finite machine. A stretch that repeats has none, so the finished game
  gets a vertex for each of its steps there (`step_by_step`).
- Over finite traces a literal gets a value of its own only at the steps before the
  trace, which the lateness of its clause adds, and never for its look back. Step 0 is a
  step of the trace, and what a read before it means is written in the formula: beside
  a comparison, and inside a quantifier. A literal `ex x (o1[t-1] * x = 3)` made true at
  step 0, because it looks back one step, overrules the constraint in its scope.
- Every loop that can be long calls `tick` to check the user's limits and count
  work. The reduction also polls its caller every 64 ticks when a bounded
  question or a finite decision supplies a stop condition.
- What is asked beside the route has to decide the same question. An answer that is
  only a bound (a loss on an abstraction that is not exact) is none.
- The comparison of two rounds never guesses. A wrong "equal" ends the search a round
  early, and a wrong "different" makes a loop, and so the fallback, where there is a fixed
  point.

## What is missing

What the route leaves to the pipeline of [temporal_decisions.md](temporal_decisions.md):

- a temporal operator under a quantifier over infinitely many values, unless the
  formula names the value at the step that chooses it, as `ex x G(o1[t] = x)` does
  (then `x` is `o1[t]` there, and `o1` keeps it), or it is one value for all steps
  that are played alone (above). The search combines Boolean equations
  of one step and checks a table entry by entry. A guard over data can
  leave the choice open. `commute_quantifiers_over_time` moves negations
  inward and separates the cases of `<->`, `^^` and `? :`. In general
  `x` may be chosen after
  seeing the whole trace, and whether a formula of this kind is realizable is
  undecidable;
- a decision that reads a step before its start whose value is not known, and a
  finite trace asked from a later step;
- over finite traces, a comparison of `tau` constants under no temporal operator;
- calls that cannot be written out (a recursion that does not end).

A conjunction is not always divided as far as it could be, which costs time or leaves
an answer to another way: one where a rule beside a look back speaks of the time alone,
asks a fixed step at early steps only, or joins fixed steps by `||` under a time
constraint, is one game. Where one part has no game of the route, none is played, and
the pipeline divides the conjunction only when it has a game operator.
`fixpoint_route_constants` stops at the first part it leaves undecided, though a later
one may be F.

Deep nestings of `until` over independent propositions can miss a tight
limit on the direct route. With eleven or more temporal operators, mostly
untils in untils, `ltlsynt` can make a small automaton by reducing as it
goes. The direct reduction follows the formula and merges at the end.
Many fairness pairs with one grant at a time can also be costly when
settling the recurrences fails to avoid tracking the order of the grants.

## Where it is checked

- `tests/unit/test_fixpoint_reduction.cpp`: the game read as an automaton, on random
  formulas and words, against the meaning of the operators. This test needs no
  solver and finds an error in a rule within seconds. Run it first after a change.
- `tests/unit/test_fixpoint_route.cpp`, `tests/integration/test_integration-fixpoint_route.cpp`,
  `test_repl-fixpoint_route.cmake`: verdicts, programs, constants, far steps.
- `test_repl-ltl_finite_kept_reads.cmake` (`round_*`, `recurrence_*`) and
  `test_integration-satisfiability6.cpp`: rounds of recurrences, one meaning in many
  writings among them.
- `tests/temporal_oracle/`: verdicts from a solver that shares no code with it.
- `tests/unit/test_ltl_aba_open_points.cpp` gives the first reduction one
  unit of work and checks that even the probe of a stub `ltlsynt` stays
  out of an infinite decision that ends within its first allowance. Without an
  allowance it checks that both ways give the same verdict, and that the game
  decides when the tool fails or never ends.
- Against `ltlsynt`, on random formulas decided both ways. A wrong verdict of `ltlsynt`
  that this showed is patch `0005` of `scripts/dep/common/spot/patches`.

## References

The game of the recurrences: W. Zielonka, *Infinite games on finitely coloured
graphs* (1998), and S. Dziembowski, M. Jurdziński, I. Walukiewicz, *How much memory
is needed to win infinite games?* (1997). The cases of step 3: S. Sickert, J.
Esparza, *An Efficient Normalisation Procedure for Linear Temporal Logic* (2020).
Fewest priorities: O. Carton, R. Maceiras, *Computing the Rabin index of a parity
automaton* (1999). Merging across components: C. Löding, *Efficient minimization of
deterministic weak omega-automata* (2001). GR(1): N. Piterman, A. Pnueli, Y. Sa'ar,
*Synthesis of Reactive(1) Designs* (2006).
