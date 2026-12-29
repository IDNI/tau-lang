# One loop for formulas without time

Code: [`src/decision_loop.h`](../../src/decision_loop.h). Nothing calls it yet.

## What a caller gets

`decision_loop::normalize<node>(fm)` takes the quantifiers out of a formula without time.

```
ex x:bv[2] x + {3} = 0                                      T
ex x:bv[1] ((x & a) != 0 && (x' & a) != 0)                  F
ex x:sbf ((x & a) != 0 && (x' & b) != 0)                    a != 0 && b != 0
```

* The result means the same as `fm`, for every value of its free variables.
* A quantifier stays only where its variable stands in a term that no part of the engine
  reads. The term is then to be found in the result.
* A formula with a temporal operator, or with a call whose definition is not written out,
  comes back as it is.
* The end does not come from a bound. There is no largest number of rounds, of cases, of
  inequations or of nodes. Only the limits that the user sets cut the work short, and the
  report then carries the warning that every cut elimination carries.

No rule is written in the loop. It says in which order the rules that exist are asked, and
what is done where none of them fits.

## The order of the work

The walk is the one of the [anti-prenexing pass](../../anti_prenex.md): inside first, one
run of equal quantifiers at a time, `all` as the negation of `ex` of the negation. Before
it, terms are spelled in one way, the quantifiers over functions leave, a variable that an
equation fixes is replaced, and each call around a bound variable is written over the
values of its function at 0 and 1. So no bound variable stands inside a call later.

For `ex X b`, the first of these that applies:

1. **Take apart.** `b` is a disjunction: `ex` goes into each member. `b` is a conjunction
   of parts that share no variable of `X`: into each part. The smallest is asked first,
   because one part can decide them all.
2. **Moves that copy nothing.** A variable that occurs with one sign takes 0 or 1. A
   variable that an equation fixes is replaced by its value.
3. **A certificate**, where no disjunction is left except the ones that the method for a
   clause takes whole. In the order of their price: Horn, dual Horn, two literals
   ([element systems](element_systems.md)), the methods for a finite clause, a count of
   the atoms that inequations compete for. Then the method of the algebra, for one that is
   atomless or an order.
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

## What is remembered

| table | key | lives | not kept |
|---|---|---|---|
| runs | the quantifier with its body | as long as the question | what a limit cut short |
| blocks | the body with its block, and whether a count was allowed | as long as the question | the same |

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
