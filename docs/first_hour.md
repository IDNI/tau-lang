# Your first hour

Four small programs, each with the questions that show whether it says what was
meant. Each is a file in [`examples/first_hour`](../examples/first_hour), played with

    tau -b false < examples/first_hour/door.repl

(`-b false` leaves out the timings.) The [README](../README.md) is the reference: this
page only shows the order in which things are needed.

## A rule, and what follows from it

[`door.repl`](../examples/first_hour/door.repl): who may open a door, and when.

```
role : bv[2] := in console
hour : bv[5] := in console
wants : bv[1] := in console
open : bv[1] := out console
```

A program reads its inputs at each step and writes its outputs. `bv[1]` holds a yes or a
no, `bv[5]` a number from 0 to 31. There is no program to write, only rules, and each can
have a name:

```
polite() := always (open[t] = 1 -> wants[t] = 1)
visitors() := always (role[t] = 0 -> open[t] = 0)
staff() := always (role[t] = { 1 } -> (open[t] = 1 <-> wants[t] = 1 && hour[t] >= { 8 } && hour[t] < { 18 }))
guards() := always (role[t] = { 2 } && wants[t] = 1 -> open[t] = 1)
rules() := polite() && visitors() && staff() && guards()
```

Then ask before you run:

- `realizable rules()` asks whether some program keeps the rules whatever the inputs
  do. It answers `T`.
- `valid rules() -> (always ...)` asks whether something follows from the rules, whoever
  runs them. "Whoever gets in at 3 at night is a guard" does not: the answer is `F`. Two
  bits hold a fourth role, 3, and no rule speaks of it. With 3 added to the rule for
  visitors the answer is `T`.

The second kind of question is where the faults are found. Write down what must also be
true, although it should follow from the rules, and ask.

`run rules()` lets the program decide. The inputs of a step are asked in the
alphabetical order of their names, and only where a rule reads them; `q` ends the run.

## Obligations, and the step before

[`purchase.repl`](../examples/first_hour/purchase.repl): the boss says yes, and we pay,
once for a yes, and in the end.

```
unpaid() := yes[t] = 1 || ([t > 0] && owed[t-1] = 1)
book() := always (owed[t] = 1 <-> unpaid() && pay[t] = 0)
honest() := always (pay[t] = 1 -> unpaid())
prompt() := always (owed[t] = 1 -> sometimes pay[t] = 1)
```

`owed[t-1]` is the value of the step before. There is none at step 0, so `[t > 0]` stands
beside it. `owed` is an output that nobody outside needs: a program that has to remember
something keeps a book. `sometimes` says that a thing happens now or later, `once` that it
happened now or before:

- `valid rules() -> (always (pay[t] = 1 -> once yes[t] = 1))`: `T`, nobody is paid without a
  yes.
- `valid rules() -> (always (yes[t] = 1 -> sometimes pay[t] = 1))`: `T`, every yes is paid.
- `valid rules() -> (sometimes pay[t] = 1)`: `F`, for the boss may never say yes.

## Numbers

[`budget.repl`](../examples/first_hour/budget.repl): two departments share 100.

```
books() := always ([t > 0] -> left[t] + giveA[t] + giveB[t] = left[t-1])
```

This looks right, and `valid rules() -> (always giveA[t] <= { 100 })` is `F`: a number of 8
bits wraps around at 256, as in C, so one department can get 200 when the other gets 156.
After `overflow off` a sum takes the bits it needs, and both sides of a comparison say
their width. The rule becomes `... = (bv[10]) left[t-1]`, and the answer `T`. Begin with
`overflow off` whenever you count something.

## Rules that change the rules

[`club.repl`](../examples/first_hour/club.repl): the members of a club vote on its rules. A
proposal is a program, a value of type `tau`, and the output stream `u` changes the rules
that run:

```
fair() := yes[t] > no[t] && proposal[t] <= { always fee[t]:bv[8] <= { 50 }:bv[8] }:tau
votes() := always (fair() ? u[t] = proposal[t] : u[t] = 0)
```

`A <= B` between values of type `tau` says that every program that keeps `A` keeps `B`. So
a proposal to set the fee to 40 passes with 5 votes to 1, and one to set it to 90 fails even
with 9 to 1, before anybody has paid it. A proposal can speak about `u` as well and change
how the club votes, so this limit holds only as long as the club does not vote about that.

## If you come from another language

| you write | Tau writes |
| --- | --- |
| `x == 1`, `x = 5` | `x = 1`, `x = { 5 }` |
| `and`, `or`, `not`, `=>` | `&&`, `\|\|`, `!`, `->` |
| `if (a = 1) then b = 1` | `a = 1 -> b = 1` |
| `n = (a = 1 ? 5 : 6)` | `(a = 1 ? n = { 5 } : n = { 6 })` |
| `pay[t] -> ok[t]` | `pay[t] = 1 -> ok[t] = 1`: a stream has a value, a rule compares it |
| `eventually`, `exists` | `sometimes`, `ex` |
| `x : bool` | `x : bv[1]` |

Four things are accepted and mean something else than they seem to:

- `x = 1` for an `x` of more than one bit says that all bits are 1. The number is `{ 1 }`.
- `sat rules` asks for a program that keeps the rules whatever the inputs do, not for one
  lucky course of events.
- `sat rules() && a -> b` asks about `(rules() && a) -> b`, which a program can keep by
  breaking the rules. Write `rules() && (a -> b)`.
- A word is read letter by letter: `{ trade }:sbf` is `t & r & a & d & e`, the same set as
  `{ rated }:sbf`; Tau warns. After `set charvar off` a word is a name.
