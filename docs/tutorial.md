# Learning Tau in an afternoon

In Tau you do not write what a program does step by step. You write **rules** that it must keep, and Tau finds the
program. Three things follow, and this tutorial shows each on one small example, the heating of a house:

- **Several people can write rules without speaking with each other.** The program keeps all of them. If no program
  can, Tau says so before anything runs.
- **You can ask whether something follows from the rules**, and get a sure answer for all inputs and all time.
- **The rules can change while the program runs**, and you can decide which rule no change may touch.

You need to know a little logic ("and", "or", "if ... then") and nothing about Tau. The [README](../README.md) is the
reference; look there when you want all the details of something.

**How to follow.** Install Tau ([README](../README.md#installing-the-tau-language-framework)), type `tau -b false` (without `-b false`
every answer comes with a list of timings), and type the lines after `tau>`. Below them stands the answer, shortened: Tau also numbers
it (`%1: T`), repeats each declaration and each rule with a name, and prints the rules of a run before it starts and whenever they change.
The questions and the runs of parts 1 to 7 are also scripts in `demos/`, which the tests of the repository play:

```sh
cd demos
tau -b false -X < demo_0.1-rules_of_two_people.tau
```

## 1. One rule

The house has a button to ask for heat, and a heating that is on or off. The program sees one value of the button at
each step, and gives one value for the heating. Such a row of values, one for each step, is a **stream**.

```
tau> button : bv[1] := in console
tau> heat   : bv[1] := out console
```

`bv[1]` means one bit: 1 is yes, 0 is no. Ana writes the first rule and gives it a name:

```
tau> ana() := always (button[t] = 1 -> heat[t] = 1)
```

Read it aloud: *always, if the button is pressed, the heating is on.* `t` is the current step, and `always` says that
the rule holds at every step. `->` is "if ... then", `&&` is "and", `||` is "or", `!` is "not".

Is there a program that keeps this rule, whatever is pressed?

```
tau> realizable ana()
T
```

`T` is yes and `F` is no.

## 2. A second author

Ben lives in the same house. He never speaks with Ana. He writes:

```
tau> window : bv[1] := in console
tau> ben() := always (window[t] = 1 -> heat[t] = 0)
tau> realizable ben()
T
```

Both rules are reasonable. Together:

```
tau> realizable ana() && ben()
F
```

There is no such program: somebody can press the button while the window is open, and then one of the two rules is
broken. **Nothing has run yet, and the conflict is found.** In a program of a thousand lines by twenty people this would
be a fault that somebody meets in winter.

Ana gives way where the window is open:

```
tau> ana2() := always (button[t] = 1 && window[t] = 0 -> heat[t] = 1)
tau> realizable ana2() && ben()
T
```

`&&` between two rules means that both must hold. What is left are the programs that both authors accept. (To see which rules
stand against each other, type `explain ana() && ben()`.)

## 3. What must also be true

You have rules. Do they say what you mean? Write down something that **must also be true**, and ask whether it follows.
`valid A -> B` answers whether everything that keeps `A` also keeps `B`. (`&&` binds more closely than `->` and `<->`, so
`valid A && B -> C` asks whether `C` follows from both.)

*The heating is never on with the window open:*

```
tau> valid ana2() && ben() -> always !(heat[t] = 1 && window[t] = 1)
T
```

*The heating is on only if somebody asked for it:*

```
tau> valid ana2() && ben() -> always (heat[t] = 1 -> button[t] = 1)
F
```

A surprise. Look at the rules again: they say when to heat, and when not to heat with the window open. No rule forbids
heating all night with the window closed and nobody at the button. What the rules do not say, the program is free to do.
So the question found a rule that everybody meant and nobody wrote. Cara writes it:

```
tau> cara() := always (heat[t] = 1 -> button[t] = 1)
tau> valid ana2() && ben() && cara() -> always (heat[t] = 1 <-> button[t] = 1 && window[t] = 0)
T
```

`<->` means "exactly when". The three rules together decide every case: the heating is on exactly when the button is pressed and the
window is closed. Nothing is left open any more.

**Make this a habit.** Write every program twice: once as rules, once as things that must also be true. The second list
looks unnecessary, and it is the one that finds the faults.

Now run the three rules. Tau asks for the inputs of each step, in **alphabetical order**: first the button, then the window.

```
tau> run 4 steps ana2() && ben() && cara()
```

| step | you type: button | window | Tau answers |
|---|---|---|---|
| 0 | `1` | `0` | `heat[0] := 1` |
| 1 | `1` | `1` | `heat[1] := 0` |
| 2 | `0` | `0` | `heat[2] := 0` |
| 3 | `1` | `0` | `heat[3] := 1` |

To keep a program, write it into a file. There every declaration and every rule ends with a `.`, and rules that stand
one after the other all hold. [`examples/house/house.tau`](../examples/house/house.tau) is this program:

```
button : bv[1] := in console.
window : bv[1] := in console.
heat   : bv[1] := out console.

always (button[t] = 1 && window[t] = 0 -> heat[t] = 1).
always (window[t] = 1 -> heat[t] = 0).
always (heat[t] = 1 -> button[t] = 1).
```

In that folder, `tau -b false house.tau` runs it, and an empty line in place of a value ends it. (Inside `tau`, `q` ends a run.) Type with care here: a value
that Tau cannot read ends the run of a file with an error, while inside `tau` you are asked again.

## 4. Memory, and promises

If the window is open, a press is lost. We want it remembered until the window is closed. For that the program needs
a note to itself: a second output, `wait`, that is 1 while a press has not been answered. `wait[t-1]` is its value one
step ago:

```
always (
  ([t = 0] -> (heat[t] = 1 <-> button[t] = 1 && window[t] = 0)
           && (wait[t] = 1 <-> button[t] = 1 && window[t] = 1)) &&
  ([t > 0] -> (heat[t] = 1 <-> window[t] = 0 && (button[t] = 1 || wait[t-1] = 1))
           && (wait[t] = 1 <-> window[t] = 1 && (button[t] = 1 || wait[t-1] = 1))))
```

A condition on the time stands in square brackets. Step 0 has no step before it, so a rule that looks back is written `[t > 0] -> ...`.
If something must hold at step 0, too, as here, say it with `[t = 0] -> ...`. Inputs can be read back in the same way: `button[t-1]`.

A rule that looks back cannot have a name like `ana()` yet, and a rule with a name cannot stand beside one that looks back: write all of
them out. But Tau stores what you type and numbers it, and the number serves as a
name. Leave Tau with `quit`, start it again, and type the declarations, then the whole program on one line:

```
tau> button : bv[1] := in console
tau> window : bv[1] := in console
tau> heat   : bv[1] := out console
tau> wait   : bv[1] := out console
tau> always (([t = 0] -> (heat[t] = 1 <-> button[t] = 1 && window[t] = 0) && (wait[t] = 1 <-> button[t] = 1 && window[t] = 1)) && ([t > 0] -> (heat[t] = 1 <-> window[t] = 0 && (button[t] = 1 || wait[t-1] = 1)) && (wait[t] = 1 <-> window[t] = 1 && (button[t] = 1 || wait[t-1] = 1))))
```

Tau answers `%1: always ...`, and from now on `%1` is this program. (If another number stands there, take that one.) Press once with
the window open, and close it two steps later:

```
tau> run 4 steps %1
```

| step | button | window | heat | wait |
|---|---|---|---|---|
| 0 | 1 | 1 | 0 | 1 |
| 1 | *not asked* | 1 | 0 | 1 |
| 2 | *not asked* | 0 | **1** | 0 |
| 3 | 0 | 0 | 0 | 0 |

At steps 1 and 2 a press is waiting already, and another one would change nothing. **Tau asks only for the inputs that can still make a
difference.** Keep this in mind when the inputs come from a file or a script: a line too many, and all later ones go to the wrong place.

What must also be true? *Every press is answered some day.* The word for "now or at some later step" is `sometimes`:

```
tau> valid %1 -> always (button[t] = 1 -> sometimes heat[t] = 1)
F
```

The window may stay open for ever, and then the press waits for ever. That is not a fault of the program; the promise needs a
condition. *If the window is closed again and again:*

```
tau> valid %1 && (always sometimes window[t] = 0) -> always (button[t] = 1 -> sometimes heat[t] = 1)
T
```

This is an answer about all inputs and about time without end. No number of tests can give it.

## 5. Numbers

`bv[8]` holds the numbers 0 to 255. In a rule, write a number in braces, with its type:

```
tau> temp : bv[8] := in console
tau> cold() := always (temp[t] < { 18 }:bv[8] -> heat[t] = 1)
tau> warm() := always (temp[t] > { 22 }:bv[8] -> heat[t] = 0)
tau> realizable cold() && warm()
T
```

**One trap.** In a rule, a bare `1` is not the number one. It is the largest value, with all bits set:

```
tau> valid always (temp[t] <= 1)
T
tau> valid always (temp[t] <= { 1 }:bv[8])
F
```

For `bv[1]` both are the same, so `= 1` is right for yes and no. For anything wider write `{ 1 }:bv[8]`. What you *type
as an input* is always a number: there `1` is one.

A second trap: past the last value `+` and `-` go on at the other end, so 250 + 10 is 4 in `bv[8]`, and 3 - 5 is 254.
With [typed widths](../README.md#typed-widths-overflow-off) the sum gets a bit more, and nothing is lost.

## 6. Rules that change while the program runs

So far the rules were fixed before the start. But a rule is also a **value**. It has a type, `tau`, and a stream can carry it.
One output is special: a rule that the program writes to `u` becomes a rule of the running program. `u` is built in and needs no
declaration.

```
tau> say : tau := in console
tau> run 5 steps always (u[t] = say[t] && (heat[t] = 1 <-> button[t] = 1 && window[t] = 0))
```

The first half reads: *whatever is said becomes a rule.* The second half is the heating of part 3. A rule is typed as it stands,
without quotes; `T` says nothing new. Tau asks for `button`, `say`, `window`, in this order. Ana and Ben speak again:

| step | button | somebody says | window | heat | why |
|---|---|---|---|---|---|
| 0 | 1 | `always (button[t] = 1 -> heat[t] = 1)` | 1 | 0 | the window is open; a rule said now holds from the next step on |
| 1 | 1 | `always (heat[t] = 1 && heat[t] = 0)` | 1 | **1** | Ana's rule is newer and wins; what is said now has no program, and is not taken |
| 2 | 0 | `always (window[t] = 1 -> heat[t] = 0)` | 0 | 0 | nobody pressed: Ana's rule leaves this open, and the first rule still holds |
| 3 | 1 | `T` | 1 | 0 | Ben's rule was said last and wins |
| 4 | 1 | `T` | 0 | 1 | the first rule, Ana's and Ben's fit together |

Nobody stopped the program, edited it, or started it again. And Tau did not simply throw the old rules away. At each step it looks
for an output that keeps **the old and the new** rules. Only where there is none does the newer rule win.

A rule that is said to a running program we call an **order**.

**What exactly gives way?** Rules that name a common output form a group. Above there are two groups: the rule for `heat`, and the rule for
`u`. An order concerns only the groups whose outputs it names. The orders of Ana and Ben do not name `u`, so the program goes on listening. At a
step where an order and its group cannot both be kept, **the whole group** gives way for that step, and there the order alone holds. (If an
order is several rules joined with `&&`, each of them meets only its own group. One rule that names outputs of two groups makes them one.)

**And several orders?** An order that was taken belongs to its group from then on. The next order meets what holds in the group at that step,
earlier orders included: either all of it stays, or the new order holds alone. At step 3 Ana's order was in force, and Ben's cannot be
kept beside it. At step 4 all fit together, and all are kept.

**An order can do more than it says**, because the whole group gives way. Two examples:

- Give the house a lamp that shows whether it heats: `lamp[t] = 1 <-> heat[t] = 1`. Now `heat` and `lamp` are one group. Somebody says
  `always lamp[t] = 1`, and not a word about heating. At a step with the window open the lamp should be off, so the group gives way, and at
  that step **no rule forbids heating**.
- In part 4, `heat` and `wait` are one group. Let that program take orders, too, and say `always heat[t] = 0`. At a step where it would have
  heated, no rule speaks about `wait`, and the press can be forgotten. An order to a program with memory should also say what becomes of the
  memory.

So a rule that must hold whatever is said needs protection.

## 7. A rule nobody can remove

The program of part 6 takes every order that has a program, whoever gives it: at step 1 it heated with the window open. We want a rule that
no order can break: *never heat with the window open*. (In the two runs below this is the only rule for the heating, to keep the lines short.
Both are in `demo_0.4-a_rule_nobody_can_remove.tau`, ready to run. The file further down has the rule for the button, too.)

**What you need to read the programs.** An order is a value, so rules are compared and joined as values here:

| written | means |
|---|---|
| `{ always ... }:tau` | the rule in the braces, as a value |
| `A & B` | both rules; for values, what `&&` is for rules written out |
| `A = 0` | no program keeps the rule `A`. So `(A & B) = 0` says that `A` contradicts `B` |
| `A <= B` | `A` implies `B`: whoever keeps `A` keeps `B` |
| `u[t] = 0` | the program writes `0`, the rule without a program, and nothing is taken: the order is refused |
| `C ? X : Y` | if `C` then `X`, else `Y` |

**First try: test every order.** Refuse it if it contradicts the rule, else take it.

```
always ((window[t] = 1 -> heat[t] = 0) &&
        ((say[t] & { always (window[t] = 1 -> heat[t] = 0) }:tau) = 0 ? u[t] = 0 : u[t] = say[t]))
```

The window is open all the time, and somebody tries:

| step | somebody says | taken? | heat |
|---|---|---|---|
| 0 | `always (window[t] = 1 -> heat[t] = 1)` | no, it contradicts the rule | 0 |
| 1 | `always u[t] = say[t]` | **yes** | 0 |
| 2 | `always (window[t] = 1 -> heat[t] = 1)` | yes | 0 |
| 3 | `T` | | **1** |

The order of step 1 does not speak of heating, so it contradicts nothing. It says "from now on, take whatever is said", and it
replaces the test. **The test protected the rule, and nothing protected the test.**

**Second try: the test is part of what it protects.** What must stay is kept as a value in an output, `ok`. It has three demands:

1. `ok` stays as it is;
2. an order is written to `u` exactly if it implies `ok`, and `0` is written if it does not;
3. never heat with the window open.

Written as a rule, the three demands are:

```
ok[t] = ok[-1] && (say[t] <= ok[-1] ? u[t] = say[t] : u[t] = 0) && (window[t] = 1 -> heat[t] = 0)
```

New is `ok[-1]`. **In an order, `-1` is the step at which the order was given.** Take an order given at step 3. It holds from step 4 on, and in it
`ok[-1]` is `ok[3]`, at step 4 as at step 100. (`ok[t-1]` is something else: the value one step ago, another one at every step.) So whoever gives an
order that implies `ok` says: from now on `ok` is what it was when I spoke, and orders are tested against it as before. An order comes in only
through this door, and it has to leave the door as it is.

The whole program, with the rule for the button, is [`examples/house/orders.tau`](../examples/house/orders.tau), here without its
comments. In the braces the demands are not yet in force; they are a value that orders are compared with. In force from the start are the
three rules: the first never heats with the window open, the second keeps `ok` the same, and the third is the test.

```
button : bv[1] := in console.
window : bv[1] := in console.
say    : tau   := in console.
heat   : bv[1] := out console.
ok     : tau   := out console.

always (heat[t] = 1 <-> button[t] = 1 && window[t] = 0).
always ok[t] = { always (ok[t] = ok[-1] && (say[t] <= ok[-1] ? u[t] = say[t] : u[t] = 0) && (window[t] = 1 -> heat[t] = 0)) }:tau.
always (say[t] <= ok[t] ? u[t] = say[t] : u[t] = 0).
```

Now the same three orders, and two more. In this run the first rule is only the third demand, `always (window[t] = 1 -> heat[t] = 0)`, without
the button. `DEMANDS` stands for the line with the three demands.

| step | window | somebody says | taken? | heat |
|---|---|---|---|---|
| 0 | open | `always (window[t] = 1 -> heat[t] = 1)` | no, it does not imply `ok` | 0 |
| 1 | open | `always u[t] = say[t]` | no, for the same reason | 0 |
| 2 | open | `always (window[t] = 1 -> heat[t] = 1)` | no | 0 |
| 3 | open | `always (DEMANDS && (window[t] = 0 -> heat[t] = 1))` | **yes** | 0 |
| 4 | closed | `always (DEMANDS && (window[t] = 0 -> heat[t] = 0))` | **yes** | 1 |
| 5 | closed | `T` | no, and it asks for nothing | 0 |

The program still learns: the order of step 3 is in force at step 4, and the order of step 4 replaces it. But every order that is taken carries
the demands with it.

Four things to keep in mind:

- An order must also have a program, as in part 6. `always (DEMANDS && heat[t] = 1)` has none, because the window can be open. It passes the
  test, since a rule that nobody can keep implies everything, and still it is not taken.
- "No order is ever taken again" has no program either, since the second demand takes every good order. So nobody can lock the others out.
- Only what stands in `ok` is protected. The rule for the button can be changed by anybody who repeats the demands. Put into `ok` whatever must never
  change.
- The rules are protected, not the run. An order that Tau cannot read ends the run of a file, and a hard one can keep Tau busy for a long time. If
  strangers give the orders, let another program look at them first and watch the time.

Put "agent" for "heating" and "command" for "order": the agent is told what to do in the same language it is written in, and no command
removes its safety rule.

## 8. Now you

A workshop has a door. `card` is 1 when somebody holds a good card to the reader, `fire` is 1 when there is an alarm, and `open` is the
door. Declare them as in part 1; you may choose other names.

1. Three people write one rule each: a good card opens the door; in an alarm the door is open; at night nobody gets in (add an input `night`).
2. Do the three fit together? If not, who should give way, and where? Correct the rules; it may be more than one.
3. Write two things that must also be true, for example *the door opens only for a card or an alarm*. Does each follow? If not, which rule is missing?
4. Run it for five steps, once with an alarm at night.
5. Let the rules change while it runs, and make sure that nobody can remove "in an alarm the door is open".

## If something goes wrong

| you see or do | the reason |
|---|---|
| a syntax error at a number | numbers in rules stand in braces: `{ 18 }:bv[8]` |
| `a, e, l, n ... are free variables` | Tau read a word letter by letter, for example `eventually` or `true`. It writes `sometimes` and `T` |
| a syntax error at a second `=` | Tau writes `=` and not `==`, `&&` and not `and`, `\|\|` and not `or` |
| the values you type go to the wrong stream | inputs are asked in alphabetical order, and only those that can still make a difference (part 4) |
| "write the calls out" | a rule with a name looks back, or stands beside a rule that does. Write the rules out, without names, and use the number `%1` (part 4) |
| "too open", or `t` is refused | the rule has no `always` or `sometimes` in front |
| `realizable` says `F` | whatever a program does, some inputs make it break a rule. `explain` in place of `realizable` shows the rules that conflict |
| `valid` says `F` | the claim does not follow. Look for a rule that everybody meant and nobody wrote |

## Where to go next

- [Tau specifications](../README.md#the-tau-language) for the whole language, and [Full LTL operators](../README.md#full-ltl-operators) for `until` and its family.
- [Pointwise revision](../README.md#pointwise-revision) for what exactly happens to the old rules in part 6.
- [Generate and compile a spec](../README.md#quick-start): `tau compile` makes a program of its own from a file.
- [`demos/`](../demos/README.md) for one script on each subject.
