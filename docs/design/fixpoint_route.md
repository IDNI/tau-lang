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

`tau` needs no `ltlsynt` for the formulas it takes. For a verdict whose game is large
it may start one beside the route (below), and goes on without it where there is none.
It takes all temporal operators, future and past, nested in any way, over infinite
and over finite traces.

## How it works

**1. A formula becomes a Boolean expression over events and recurrences.** Both are
about a *past* formula p, one whose truth at a step is known at that step:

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

**2. What a past formula remembers is one flag for each `since`.** `once` and
`historically` are kinds of `since`. The flag is the usual one,
`f = q || (p && f one step before)`.

**3. Where no rule of step 1 applies**, as for untils nested on both sides or a past
operator over a future one, the formula is *followed*: after each step what it still
asks is a conjunction of disjunctions of its untils, and one flag says which
disjunction is open. Splitting into cases by what recurs first brings every formula
to a shape where these flags decide it.

**4. The game.** Each event and each recurrence first gets a small game of its own.
The game of the expression walks them side by side. When one side has won a literal
it is replaced by its value, and the expression shrinks. The recurrences of what is
left are played on its Zielonka tree, where an event that is still open counts as
not happened. The tree gives the smallest memory a parity game for them can use; for
GR(1) it says which goal is served next and which assumption is awaited.

**5. Vertices that play alike are merged**, and the data game solves the result.

Steps that the formula names (`[t = 1000000]`, `o1[7]`) are played one by one near
their place. A stretch of more than 64 steps between them, all read alike, is one
step that repeats: a step back over it is the same map each time, and there are
finitely many regions, so the solver finds the period and jumps.

The files: `fixpoint_reduction.h` does steps 1 to 5 and knows no Tau type; its
letters are numbers. `fixpoint_reading.h` prepares finite traces and clauses that
start later. `fixpoint_route.tmpl.h` reads a Tau formula into them, gives the
letters their meaning and calls the data game.

**6. A set of programs is one game over several formulas.** The game of a formula reads
each letter in one way, so it is a deterministic automaton too. With
`program-set-route runs` the automata of the literals of an expression over type `tau`
(the clauses of the positive ones joined, a complemented one with its winner turned round),
all over the same letters, are put into one arena, where a run that breaks a complement
is searched for by the system alone (`src/run_product.h`, and
[tau_algebra.md](tau_algebra.md) for why that decides the set). This needs the exact
game of each formula: a neighbour with the same winner accepts other runs. A formula
with a step far away gets a vertex for each step up to it.

## Why it is done this way

**Build the game directly, beside `ltlsynt`.** Many specifications have a small game
that can be written down from the formula: invariants, goals, goals again and again,
assumptions (GR(1)). `ltlsynt` translates the formula to an automaton first, runs as
a process, is not there on every platform (WebAssembly has none), and was found to
give wrong verdicts on some formulas. The first version took only such shapes. It
turned out that the same construction, with flags, covers every formula, so there is
no list of shapes any more, and none that a user would have to know.

**A second way to a verdict, beside the first.** Neither way is always the faster one.
For n fairness pairs `(G F i_k) -> (G F o_k)`, one output at a time, the game grows fast
and `ltlsynt` answers at once; for n requests of which none may be granted without
need, `ltlsynt` is the slow one. Over 235 formulas (17 families of growing size and 150
random ones, 3 s each) the reduction alone took 73 s and left 19 open, `ltlsynt` alone
89 s and 7. No count of operators tells the two kinds apart: the best one took 43 s. So
the route starts alone, and most formulas are done within its first work. After that
`ltlsynt` runs beside it, and the first answer counts: 32 s and 3 left open, where
knowing the faster one beforehand would take 29 s. (The times of the two were
measured, the time of the pair computed from them.)

No thread is needed. The engine keeps its tables without locks, but `ltlsynt` is a
process, and Tau would only wait for it: the route uses that time
(`spawn_options::meanwhile`), and asks now and then whether the answer is there.

`ltlsynt` is asked only where its word is the verdict: over independent propositions
(`abstraction_is_exact`). Everywhere else a data game would follow, which is what the
route plays already, without the detour. It is not asked for a program: that comes from
the route, so that it is the same one on every machine. Both ways are exact, so which
one is first changes the time only.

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
has a tiny game. The search spends a fixed share of the work on neighbours and the
rest on the formula itself, so it costs at most a constant factor and every answer
is exact. A program found this way may do more than was asked. For a program the
formula's own game therefore gets 64 times more work before a neighbour is tried
than for a verdict.

**Work is counted, never timed.** The choice between descriptions, neighbours and
orders depends on the formula alone, so the same specification gives the same
program on every machine, in every session. Only a limit the user sets
(`memory-limit`, `bv-solve-timeout`) can change which program is found.

**A fixed step read at every step is held.** `always o1[t] = o1[0]` would need
every step since 0 in the memory. A hidden output is kept equal to `o1[0]` instead,
made only when a letter needs it.

**Finite traces are infinite traces with an end.** A hidden output `alive` holds up
to the last step. Reading this into the formula once was simpler than a second game,
and the system chooses the end, as LTLf wants.

**Parts that share no output are games of their own.** One game over all parts is their
product. A verdict was split only above 8 stream positions (`o1[t]` and `o1[t-1]` are
two) once. That saved no time on small formulas, and a formula at the bound was slower
than a larger one: `(G F i_k) <-> (G F o_k)` for k = 1..4 took more than 3 s, for
k = 1..5 it took 0.2 s. A run still splits only above the bound or with
`ltl-compositional`, since the program of the parts may print other values than the
program of the whole. The route plays the parts only when it has a game for each of
them. Otherwise the pipeline decides part by part, and asks the
route again for each.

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
- Every loop that can be long calls `tick`, for the limits of the user, for the
  count of work and for the question whether `ltlsynt` has answered. Work that is not
  counted breaks the shares above.
- What is asked beside the route has to decide the same question. An answer that is
  only a bound (a loss on an abstraction that is not exact) is none.

## What is missing

What the route leaves to the pipeline of [temporal_decisions.md](temporal_decisions.md):

- a temporal operator under a quantifier over infinitely many values. `ex x G(o1[t] =
  x)` may choose `x` after seeing the whole trace, and a constant is chosen before it,
  so no game of this kind is known for it;
- a decision that reads a step before its start whose value is not known, and a
  finite trace asked from a later step;
- over finite traces, a comparison of `tau` constants under no temporal operator;
- free variables, calls that are not expanded, the hidden streams of compiled sets
  of programs;
- the outputs that only `ltlsynt` gives (`ltl-witness`, `explain`, the exported
  strategy).

For very deep nestings (eleven temporal operators and more, most of them untils in
untils) `ltlsynt` can still be faster, and is not asked where the comparisons depend on
each other: it makes one small automaton of the whole
formula and reduces it as it goes, while the reduction follows the formula and
merges at the end. Merging earlier was measured and saves about a fifth of the time
there, which was not enough to pay for it.

## Where it is checked

- `tests/unit/test_fixpoint_reduction.cpp`: the game read as an automaton, on random
  formulas and words, against the meaning of the operators. This test needs no
  solver and finds an error in a rule within seconds. Run it first after a change.
- `tests/unit/test_fixpoint_route.cpp`, `tests/integration/test_integration-fixpoint_route.cpp`,
  `test_repl-fixpoint_route.cmake`: verdicts, programs, constants, far steps.
- `tests/temporal_oracle/`: verdicts from a solver that shares no code with it.
- `ltl_route_verdict_work = 1` starts `ltlsynt` at once in a test, so that both ways
  meet small formulas too.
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
