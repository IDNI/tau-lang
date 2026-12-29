# One loop for formulas without time

Code: [`src/decision_loop.h`](../../src/decision_loop.h).
[Beside the other way](#beside-the-other-way) says who asks it.

## What a caller gets

`decision_loop::normalize<node>(fm)` takes the quantifiers out of a formula without time.

```
ex x:bv[2] x + {3} = 0                                      T
ex x:bv[1] ((x & a) != 0 && (x' & a) != 0)                  F
ex x:sbf ((x & a) != 0 && (x' & b) != 0)                    a != 0 && b != 0
ex f:bf<bv[2]>[1->1] all x:bv[2] f(x + {1}) = x + {1}       T
```

* The result means the same as `fm`, for every value of its free variables.
* A quantifier stays only where its variable stands in a term that no part of the engine
  reads. The term is then to be found in the result.
* A formula with a temporal operator, or with a call whose definition is not written out,
  comes back as it is.
* A question about an operator that no rule for [operators](operators.md) takes is the same
  error here as everywhere.
* The end does not come from a bound. There is no largest number of rounds, of cases or of
  inequations. Only the limits that the user sets cut the work short, and a warning in the
  report says so. Some rules have a size of their own past which they do not fit; the step
  after them always does. It can be long: `ex x:bv[32] x * y = {6}` with an open `y` has a
  case for each of 2³² values.

No rule is written in the loop. It says in which order the rules that exist are asked, and
what is done where none of them fits.

## The order of the work

The walk is the one of the [anti-prenexing pass](../../anti_prenex.md): inside first, one
run of equal quantifiers at a time, `all` as the negation of `ex` of the negation. Before
it, operators leave and then the quantifiers over functions, terms are spelled in one way, a
variable that an equation fixes is replaced, and each call of a function that is given is
written over the values of its function at 0 and 1. So no bound variable stands inside a
call later.

For `ex X b`, the first of these that applies:

1. **Take apart.** `b` is a disjunction: `ex` goes into each member. `b` is a conjunction
   of parts that share no variable of `X`: into each part. The smallest is asked first,
   because one part can decide them all.
2. **Moves that copy nothing.** A variable that occurs with one sign takes 0 or 1. A
   variable that an equation fixes is replaced by its value.
3. **A certificate**, where no disjunction is left except the ones that the method for a
   clause takes whole. In the order of their price: Horn, dual Horn, two literals
   ([element systems](element_systems.md)), and for a finite type inequations that compete
   for no atom, one by one, the methods for a finite clause, a count of the atoms that they
   compete for. Then the method of the algebra, for one that is atomless or an order. In an
   atomless algebra nothing competes, and to find that out can ask whether a constant is 0,
   which is a game for one of type `tau`. So the loop does not ask it there. The method of an
   order, or of strings, reads the disjunctions around its comparisons as well, with at most two
   copies of `b` for each comparison and one more. Where a single variable has more cases than
   that, this method takes it out of all disjunctions at once.
4. **One variable alone**, over the members that hold it, if that needs neither a count nor
   a case for each value. The variable that leaves the fewest cases goes first.
5. **The general step.** The cases of the least disjunction, or one case for each value of
   a variable of a finite type, whichever are fewer.

A shortcut that does not fit costs time and never an answer: the general step needs none
of them. That is why a certificate may refuse what it cannot read, and why each of them can
be tested against the loop with no certificate at all.

A count writes arithmetic (`u & (u - 1) != 0`: `u` has two atoms), and after it the next
variable stands inside a subtraction, which only a case for each value reads. So step 4
does not take a count, and a count is made for a whole block or not at all.

### Functions

`function_loop` takes `ex F` away with the table of rules of
[quantifiers over functions](function_quantifiers.md). It asks the same rows in the same
order. The table goes on by itself in three rows, and there the loop goes on instead:

* the parts of a conjunction or a disjunction that share no function,
* an `ex` that stands before the functions,
* an `ex` that no `all` encloses, which is first brought before them.

A fourth row, the inequations over an atomless algebra, asks the table itself for each of them
beside the equations. That is a smaller question too, and the same rows answer it. Every other
step on the way is a step of this loop.

The last row writes a function over its values at 0 and 1 and always fits. A function that
stands in a term that is not read keeps its quantifier in the table, and is written over its
values in the text. Arithmetic in an argument needs nothing of its own: `f(t)` is
`t & f(1) | t' & f(0)` whatever `t` is.

In a sentence, which has no free variable, the table asks for more: diagrams after an opening
too, and an equation of turned calls beside other members. The loop tells the table when it has
one. Without that the rule for turned calls is not asked for `ex f` over a sum of three rotations
of 20 arguments and `f(1, ..., 1) = 0`, and the last row writes out the 2²⁰ values of `f`.

Three things stay with the passes that have them. Elements that are applied at their letters
are left to the pass for functions. A block whose functions are all taken as elements of a
larger algebra is not looked for. The solver, which the pass for functions asks beside its
rules, is not asked: it is a way of its own.

## Why it ends

Each step hands on questions that are smaller in this order, the first number that changes
deciding:

1. the variables that are bound one inside another,
2. the disjunctions around a variable of the block, counted as often as they are written,
3. the size of the formula.

A move or a value removes a variable. A case replaces a disjunction by one of its members,
and what is inside the member was counted before. A part of a conjunction is smaller than
the whole. A build with asserts checks the order at every question.

The second number counts a shared part once for each place where it stands. Without that, a
case could make as many disjunctions as it removes.

For functions the table is begun again after a step, and each such step makes this smaller,
again in this order:

1. the functions that are left,
2. for each call, the quantifiers around it whose variable stands in an argument of a function,
   then the other ones, then the calls inside the call. The call with the largest numbers
   decides,
3. the quantifiers around each part of an atom.

The parts of an atom are what its term joins by `|`, and a call counts in each part where it
stands. A row can write `s | t = 0` as `s = 0 && t = 0` and the other way round, and that must
not change the numbers.

An opening writes `v & h(1) | v' & h(0)` for `h(v)`: two calls for one, and `v` stands in no
argument then. It is the largest call that counts, so this is smaller. The same holds where a
variable leaves and its atom is written back with more parts: each of them has one quantifier
less around it. A part of a conjunction or of a disjunction is smaller, since it has fewer
atoms.

The rows between two such steps move quantifiers inward and join atoms, and none of them makes
the measure larger. A quantifier over a conjunction can be written once for each member then.
That is why a call counts with the quantifiers around its atom, and not for the formula: an atom
does not get more quantifiers by it.

A build with asserts compares the two sides of every row and of every part.

## Beside the other way

`normalize_non_temp` ([anti-prenexing](../../anti_prenex.md)) answers the same questions and
is what every command asks. `verdict<node>(fm)` puts the loop beside it for a question whose
whole answer is T or F. It asks that pass first, to its end, and `decide_rest` asks the loop
for what the pass left with a quantifier, over the same carriers of `int[n]` and `float[e,p]`.
So

* a T or F stays, with the warnings beside it, which only that pass knows,
* an error stays an error, and so does the refusal of a constant of type `tau` whose choice
  before step 0 changes the truth: the loop is not asked after either,
* a formula stays the same text: a formula of the loop is handed out only in a build with
  `TAU_LOOP_ELIMINATES` (below). What the loop
  says of a question that it leaves open too is kept in the report and not printed. That
  includes what it leaves for the end of the command (`pending_report`), where the refusal of
  a constant that only the loop built would take the place of the message of today,
* past a time that the user set the loop is not asked. `normalize-timeout` holds for each of
  the two on its own, `time-limit` for the command. Where it ends the loop without an answer,
  `decide_rest` gives the error that names it. It is the error of this one question: another
  path of `sat`, or another way of the game, can still answer, and then the limit is not
  printed. So it is not noted as a time of the command, after which nothing more is asked.

A build with the CMake option `TAU_LOOP_ELIMINATES` (off by default) lets
`project_elements<node>(phi, kf)` take the quantifiers out inside that pass too, in the place
of `process_all_blocks`, and out of the small units of a finite question that stays open
(`fold_small_units`). Everything before it and after it stays, functions included. The
formulas mean the same and can be other texts. Each question that comes this far counts
`loop_asked` in its report.

Two callers ask `decide_rest`, each after all else it has, since the loop can take long where
another way answers at once:

* a path without time under `sat`, `unsat` and `valid`. All paths are asked without the loop
  first, and one with a run answers. Where none has one, the paths that are still open go on
  (`path_answers` in `satisfiability.tmpl.h`). Without the loop the command ends there with
  UNKNOWN,
* a closed question of a game that neither the pass nor the owner of its type decides
  (`region_truth` in `ltl_aba_data_game.tmpl.h`). The game first builds its codes again without
  the bounds of the first table, then its regions go on with the loop
  (`data_game_search::to_the_end`). Without the loop the game gives up.

The first one also answers for two texts: whether a constant of type `tau` is valid, which is
then printed as `T`, and whether one clause of a splitter implies another one. A verdict is
remembered, so without the loop these texts would hang on what was asked before them.

The other deciders are asked on the way to a text or a program, for instance whether a clause
can hold at all. There the pass may leave the question open and the text comes all the same. An
answer of the loop makes that text shorter, and a loop that is long keeps it waiting. So they
keep the pass, and so does the condition of a class of values (`class_condition`), which costs
one variable where it stays open. The scope `decision_loop` in the report marks each question
that went on to the loop, so a run over recorded questions lists them.

`in_turns(first, second)` runs two ways side by side without threads. A way that is stopped
begins again, in a turn four times as long as its last one, and the answer costs less than
five times the work of the shorter way. Where that way is shorter than the first turn, it can
cost that turn more. A way that runs two ways in turns itself is stopped with its turn, and
the factors multiply: five in five are twenty-five. So on the way to one answer only one place
may ask two ways. What a stop cut short is kept in no table: the pass marks it (`taint_count`),
and `normalize_entry` looks for the mark.

`verdict` does not use the turns. The warnings beside an answer come from the pass, so it has
to end anyway. A question whose first way never ends is therefore still open.

## What is remembered

| table | key | lives | not kept |
|---|---|---|---|
| runs | the quantifier with its body | as long as the question | what a limit cut short |
| blocks | the body with its block, and whether a count was allowed | as long as the question | the same |
| verdicts | what the pass left | as the table of `normalize_non_temp` | the same, a stop, and what was not asked: past a time limit, or beside a refusal |

Nothing is kept about functions but the rewritten nodes of the one formula in work.

A refusal of a certificate is part of the entry of its block, so it is not asked again. No
answer depends on what is in a table or on the order in which it came there: every entry is
what the same work would give again.

## What else was possible

* **Rules as rows of one table with a condition each**, as the functions have it. The
  conditions here are the readings that the certificates do anyway, so a table would ask
  everything twice.
* **Splitting all disjunctions first**, and then one method for the clauses. The number of
  clauses is the product of the sizes, even where a variable meets two of them only.
* **All values first for a finite type.** Right for `bv[4]` and twelve disjunctions, and
  hopeless for `bv[32]` and one. The loop compares the two numbers.

## What is tested, and how

[`test_integration-decision_loop.cpp`](../../tests/integration/test_integration-decision_loop.cpp)
has an oracle that shares no code with the engine. A Boolean equation holds when it holds at
every point, so an element of `bv[n]` is a choice for each of n points, and an element of an
atomless algebra a choice for each region, which it can also cut in two. With that, random
sentences over one, two and three atoms and over an atomless algebra have an answer worked
out from their meaning. Each certificate is held to the same table as the general step.

A function of k places is 2ᵏ elements there, its values at 0 and 1, and a call asks for the
one that its arguments say at the point. Each rule for functions is switched on alone, beside
the rows that have no switch, and has to give the answer of the oracle. The two rules that
stand in the row of the bounds are switched on together with it. The table is also asked on
its own, with the generator and the enumeration of the
[rules for functions](function_quantifiers.md), because the pass around it would write over
its values a function that the table refuses.

A verdict is held to the oracle, and to `normalize_non_temp` wherever that has one. So are two
tables of sentences that stand near the condition of a step: how many atoms there are, which
quantifier is outside, whether an argument is Boolean, whether a coefficient has to be 0 or 1.
The turns are tested with ways that count their own work.
