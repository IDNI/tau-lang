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

The route takes all temporal operators, future and past, nested in any way,
over infinite and over finite traces. It can decide and play a game without
`ltlsynt`. Only a verdict over finite traces can call the LTL pipeline
while the direct game is still in progress.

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

**Build the game directly.** Many specifications have a small game
that can be written down from the formula: invariants, goals, goals again and again,
assumptions (GR(1)). `ltlsynt` translates the formula to an automaton first, runs as
a process, is not there on every platform (WebAssembly has none), and was found to
give wrong verdicts on some formulas. The first version took only such shapes. It
turned out that the same construction, with flags, covers every formula, so there is
no list of shapes any more, and none that a user would have to know.

**One game at a time over infinite traces.** The first allowance of work
determines when the reduction tries a smaller game. If the game still needs
more work, the reduction increases the allowance fourfold and continues.
Even for independent propositions it makes no request to Spot for a second
verdict. If the route gives no answer, the caller can still ask the
[LTL pipeline](temporal_decisions.md), which checks independence itself.
`ltl-fixpoint-route off` selects that pipeline first.

Counting operators did not predict which method would finish first. Running
both duplicates work and makes the choice depend on machine load. Two runs
that differed only in whether `ltlsynt` could start beside the reduction
showed no consistent advantage to doing so. Each entry gives the total time
and number of questions left open under the per-question limit.

| Questions | Limit | Direct route | Direct route with concurrent `ltlsynt` |
|---|---:|---:|---:|
| 350 | 10 s | 171 s, 14 open | 163 s, 13 open |
| 28 of growing size | 40 s | 365 s, 3 open | 383 s, 4 open |

Every question decided both ways had the same verdict. A program or a
strategy shown with the verdict comes from the game that supplies its moves.

**Verdict and program come from the same game.** Before, an `always`/`sometimes`
clause was decided by one search for the invariant and another for a *deadline*, a
number of steps by which every goal is met, and `run` followed that deadline. A
deadline cannot serve a goal that comes again and again. With regions and distances
one computation gives both.

**The formula is read as written.** Normalization reorders and merges, which is
right for a formula and wasteful for a game: it can multiply the clauses, and each
merge has to be proved to keep the start of a clause. The reduction reads every
connective, so nothing has to be brought to a normal form first.

**Each step is an equality on every trace**, not only "realizable when the other
is". So the steps can be checked one by one on random words, without solving a game,
and can be used in any order.

**The reduction knows no Tau type.** It compiles and is tested alone, in seconds and
with letters over 0 and 1. The price is an interface of functions on letters, listed
at the top of the file.

**Where a part has no rule, two descriptions are built and the smaller one is used.**
The rules of step 1 with only that part followed, and following the whole formula, can
each be far larger than the other, and no simple test says which. Both are built with a small allowance of flags, then with twice as
much, until one is done.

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

**The order of the variables is the order of the formula.** The data game's diagrams
can be small in one order and huge in another. What one rule of a specification reads
stands together in its text, so the streams are ordered as the formula reads them,
and a bit `o__bit<n>` comes as soon as the streams that set it are there. In a gate of
nine rules under one `allow[t] <-> (rule 1 && ... && rule 9)` this took a sixth of
the memory of an order with `allow` and all the rules' outputs first.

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

**A stream that one value decides is played at that value.** In `G (i1[t] = 1 ->
F (o1[t] = 1))` the environment loses nothing by playing `i1[t] = 1` at every step,
so the same player wins `G F (o1[t] = 1)`, which has no state for a pending
request; with n requests that is a state for each set of them. The rule asks for an
input (for a verdict also an output) with one value that is the worst (the best) in
*all* the comparisons that read it, each of them of this stream alone. `ltlsynt`
does the same with propositions; here two comparisons of one stream depend on each
other, so a solver is asked whether the value exists. The comparisons are decided
when the formula is lowered, not in its text. A program found so
answers requests that were not made, so its own game is tried first here too.

**Work is counted, never timed.** The choice between descriptions, neighbours and
orders depends on the formula alone, so the same specification gives the same
program on every machine, in every session. Only a limit the user sets
(`memory-limit`, `bv-solve-timeout`) can change which program is found.

**Two rounds of a recurrence are one when no trace tells them apart at any step.** The
search for the fixed point of a recurrence (`calculate_fixed_point`) has to know whether a
new round is an earlier one. Its text does not say: `r || p` and `r || p || p` are one
round, and `p`, `once p` and `q until p` are three. So the question is
`sometimes !(f <-> g)`, with each free variable as a constant of its own
(`are_equal_at_every_step`), and a loss of its game says that the two are one, however they
are written. No normal form is needed: the pair is decided, not each formula.

Five cheaper answers come first, each only where it is exact (`are_rounds_equal`):
- the same tree;
- "different" by a trace whose steps repeat, one by one or two by two
  (`repeated_steps_tell_apart`). At a late step of such a trace `always p` is p at the two
  steps, `p until q` is q, or p now and q at the other one, and so on, which leaves a
  formula over the values of the streams at two steps, and the normalizer compares it.
  Over finite traces the late step is the last one or the one before it, so that what is
  said of the end counts. A past operator sees the first steps too: rounds where one
  reads back or holds a time constraint are left to the game, and where one stands below
  another only steps that repeat one by one are tried. `once historically p` and
  `historically once p` are both p at step 0, and would differ where p comes and goes.
  In 5,600 random pairs, 3,000 of them with many past operators, checked against all
  short traces, no answer was wrong;
- "different" for two `always` statements over infinite traces where one can go on alone
  (`goes_on_alone`): it holds at a step where the other does not, and wherever it holds
  the next step can be such that it holds again. No trace that repeats after two steps
  has `o1[t+1] = o1[t] + {1}`. In 12,000 random pairs no answer was wrong;
- "equal" for two `always` statements with no other time in them that the normalizer finds
  equal, which reads `o1[t]` and `o1[t+1]` as variables;
- "equal" for the same comparison with a name for each outermost temporal part.

The two that say "different" also keep long loops cheap: a loop of sixteen rounds has 120
pairs, each of them different, and would take as many games.

A round is compared for every argument it can be called with. Where some call of the
recurrence hands in a term that reads the step it stands at, an argument is a stream:
`F (o1[0] = y)` is `o1[0] = y` for a constant y, and not for `o2[t]`. Where none does, it is
one value, and more rounds are one.

The question has no bound of its own, and neither has the search. Where the rounds of a
recurrence never repeat, as those of
`r[n](x) := F (o1[t] = 0 && F (o1[t] = x && r[n-1](x)))`, each game is larger than the last
one, and the search runs until a limit of the command is reached.

Some operations make a game of two rounds take minutes or fill the memory
(`long_operations`): a product, a quotient, a remainder or a shift by what is no constant
(`o1[t-1] * o1[t]`, once 5 and once 6, over 12 bits and more), what floating point needs, a
quotient of what reads two variables (`(o1[t] + o1[t+1]) / {7}`, 27 s over 24 bits), and the
quotients of one comparison that are joined there to more and read two variables together
(`o1[t] / {7} + o1[t+1] / {7}`, out of memory over 32). In comparisons of their own the same
quotients are quick, and so is one of them against another.

`goes_on_alone` asks no quantifier over such an operation. It tries two next values: 0, as
in `o1[t] * o3[t] <= 5` where o1 counts; and the one before it where the stream is read at
one step only, as in `i1[t] * o2[t] = 10` beside a counter, else the one two steps before
it. Of 25 loops of rounds with such an operation, found by a random search, the two values
tell nine apart. In most of the others all rounds are false, or the next value has to make
up for the counter, as in `(o1[t] + o2[t]) / {7} = {3}`. There the game decides whether two
rounds are one: for ten of the 16 within a minute, eight of them within four seconds.

A few questions are asked with a bound on their work (`fixpoint_route_verdict_within`):
there another way answers past it. What is counted are the steps of the reduction, the
entries of the table of the codes and the sizes of the formulas in the formula regions, but
not the time of one question to the algebra. So a game with one of these operations is
played there on the codes alone, whose table is counted whole, and above 16 bits, where a
value has no code, there is none. For the other games of arithmetic the formula regions
stay: of 70 with sums and orders over 8 and 16 bits a third were decided there only, and
with the bound none took more than four seconds.

A loop has a value only where that is sure:
the fallback where two of its rounds surely differ, `first` and `last` where no pair of
rounds was left undecided.

**A fixed step read at every step is held.** For a moving read beside a fixed
one, as in `always o1[t] = o2[100000]`, the first reduction can decline the
comparison. Then `game_of` tries again with `hold_fixed_steps_beside_relative`.
A hidden stream copies the value at the fixed step and keeps it. The comparison
is read when both values are known, so a program still has to choose each
earlier output before it sees later inputs.
For a fixed step k this second pass writes a case for each step before k.
The repetition of layers saves work **after** this construction. This is
why the [clause checks](temporal_decisions.md) still try a witness or a
constant input when such a comparison occurs in an event.

**A statement over far fixed steps is read comparison by comparison.** `o1[1000] = 0 &&
o1[2001] = 1` says the same at every step, under `always` as beside it. A letter reads
all its steps at the last one, so the two in one letter had a window of 1001 steps, and
whether they shared one depended on the brackets. Now each comparison is a letter of its
own, and those of a conjunction or disjunction with the same last step are one: their
windows are no longer than they were. The distance between separate
comparisons can be skipped. A single comparison such as `o1[0] = o1[100000]`
still reads both positions in one window.
A statement whose steps lie at most eight apart, or no further than the formula looks
back anyway, stays one letter. Beside a rule that looks back,
`[t = 0] -> (o1[t] = 1 <-> i1[t] = 0)` is one about step 0: comparison by comparison,
each rule of that kind would give the reduction twice as many cases to go through. A
window of a few steps costs less in nearly all that was measured; the eight is no law.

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

**Parts that share no output are games of their own.** One game over all parts is their
product. A verdict splits whatever the size of the formula: with a bound of 8 stream
positions (`o1[t]` and `o1[t-1]` are two) no time was saved on small formulas, and a
formula at the bound was slower than a larger one: `(G F i_k) <-> (G F o_k)` for
k = 1..4 took more than 3 s, for k = 1..5 it took 0.2 s. A run splits only above that
bound or with `ltl-compositional`, since the program of the parts may print other values
than the program of the whole.

The parts are a normal form: the system wins `A && B`, which share no output, exactly
when it wins both, since each sees the same inputs, and there is one finest way to
divide the conjuncts so. How the rules are ordered, or whether they stand under one
`always` or several, does not count. What is chosen once for all joins parts as an output
does: a constant, an operator, a hidden stream, and an input where one sequence of
inputs is asked for (the negation `valid` decides), which is an output there. T takes all
parts, and one lost part is F, also beside one that is played and left undecided. One
`always` that looks back is started as a whole,
`[t > 0] -> (A && B)`, and is read as `([t > 0] -> A) && ([t > 0] -> B)`
(`conjuncts_under_time`). As one game, ten requests of three outputs, which is what a
program of definitions looks like, took 1.4 s in one order of writing, 7 s in another,
and in a third had no answer in 9 s and 700 MB. Inside one part the order still counts.

In a run plain `always` parts need no strategy and are one game together, unless a part
reads points of a dense order (`qlt`): the data game tells apart every order its points
can stand in, and points of two parts, which are never compared, would stand in all of
them. Such parts are always games of their own, in a run too: five outputs that each copy
an input took a gigabyte as one game.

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
(`guard_reads_outside_trace`), and the question asks for every value of them. It has no
limit of time, since the formula that is played hangs on the answer and has to be the same on
every machine. One with a product of two terms that vary, of more than four bits, can take the
algebra longer than the game takes (`can_take_long`), so it is not asked, and the values are
written out.

The one-step game and the question about a quantified number collect plain
`always` bodies together (`always_together`). The one-step strategy keeps
the last rule first. Both a window of outputs and an input followed by an
output use `close_step` to bind the reads of the step.

**Where no `always` carries a value on there is no game** (`closed_question`). Without an
input, and when each `always` reads one step, the steps fall into parts: every step owes
the rules, a `sometimes` holds somewhere exactly when the steps it reads can have values
that meet it and the rules, and the statements over fixed steps are one part. Each part is
a question without time, and the numbers quantified over time stay in front: `ex n always
(o1[t] <= n && o1[t] >= { 3 })` is `ex n ex v (v <= n && v >= { 3 })`. The game of it had
sixteen statements for a `bv[4]` and no answer in 45 seconds, and that of `sometimes
(o1[t] * o1[t+1] * o1[t+2] * o1[t+3] * o1[t+4] = { 77 })` a window of 32 bits. Nothing is
written out over the values of a type, and one `always` or several, in any order, give the
same question. A `sometimes` below another one that asks only for a later step is asked
by itself: `sometimes (sometimes A && [t >= 4])` holds where `sometimes A` does. Where a rule says less at an early step, a `sometimes` may hold there and
at no late step: a yes to the question is an answer then, a no is not, and the game
decides. The parts are asked one by one: F where one part is F, also beside one the
algebra leaves undecided, and T only where all are T. Where a part has a product of two
terms that vary, either way can be the long one: the algebra finds the values of `o1[t] *
o1[t+1] * ... = { 77 }` at once and can search for hours for the factors of a prime. So a
child process is asked the question while the game is played, and the first one through
ends the other (`run_bounded`, `question_answered`). Both have one answer, so no clock
chooses between them.

**One value for all steps is a question without time too** (`one_value_for_all_steps`), where
the steps leave each other nothing else: `ex x always A(x)`, with inputs and outputs read at
step t alone, is won exactly when `ex x all i ex o A(x)` holds, i the inputs of A and o its
outputs. One such x is a program's. Without one every x has an input that no output meets, and
the environment gives these inputs one after the other: a type has countably many values, so
each x fails at some step. A tuple of values is one value here, and so is a function, whose
values at 0 and 1 stand for it. Of `ex x always A || ex y always B` the environment refutes
both in turn, so one of the two has to be won alone. It does not hold
- over finite traces, where the system ends the trace after a step of its choice: over them
  `ex x:qlt always i1[t] < x` is won, and over infinite traces it is lost;
- where A reads another step: the outputs so far can keep a value from being refuted;
- for `all y ex x always A`, where the same outputs serve every y.

Both questions are asked in one place (`question_without_time`), of a formula without a
free variable and without a name inside a constant, and only for a verdict alone
(`verdict_without_game`): a strategy that is asked for beside it comes from a game.

**A finite trace is ended where that wins.** The system can end the trace
at step 0. The full game still tracks a copy of an input read at step 3,
over `sbf` with a region for every way the values can lie. For example,
`sat G (o1[t] != i2[3] || i2[0] = i1[1] || i1[0] = i1[t] || i1[t] = o2[t])`
took nine seconds despite a win at step 0.

For a finite verdict alone, `play_game` tries the following.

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
The measurements above concern infinite traces only.

**Steps that never meet in a comparison are games of their own** (`ltl_copies_over_time`). The
game of `G (o1[t] = o1[t-48] && (o1[t-24] & o1[t]) = 0)` has a position for each value of a
window of 48 bits, and had no answer in 90 seconds. But step t is compared with the steps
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
  that are played alone (above). The value is looked for with every
  negation moved inward and `<->`, `^^` and `? :` written as the cases they are
  (`commute_quantifiers_over_time`), so it does not hang on the writing: before,
  `all x (F(o1[t] != x) || G(o2[t] = x))` had an answer and the same with
  `G(o1[t] = x) -> G(o2[t] = x)` had none. In general `x` may be chosen after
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
  out of the infinite decision.
- Against `ltlsynt`: while it was built, more than 100,000 random formulas were
  decided both ways. The one difference was a wrong verdict of `ltlsynt`, which is
  now patch `0005` of `scripts/dep/common/spot/patches`.

## References

The game of the recurrences: W. Zielonka, *Infinite games on finitely coloured
graphs* (1998), and S. Dziembowski, M. Jurdziński, I. Walukiewicz, *How much memory
is needed to win infinite games?* (1997). The cases of step 3: S. Sickert, J.
Esparza, *An Efficient Normalisation Procedure for Linear Temporal Logic* (2020).
Fewest priorities: O. Carton, R. Maceiras, *Computing the Rabin index of a parity
automaton* (1999). Merging across components: C. Löding, *Efficient minimization of
deterministic weak omega-automata* (2001). GR(1): N. Piterman, A. Pnueli, Y. Sa'ar,
*Synthesis of Reactive(1) Designs* (2006).
