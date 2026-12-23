# Learning Tau in an afternoon

In Tau you do not write what a program does step by step. You write **rules** that it must keep, and Tau finds the
program. Three things follow, and this tutorial shows each on one small example, the heating of a house:

- **Several people can write rules without speaking with each other.** The program keeps all of them. If no program
  can, Tau says so before anything runs.
- **You can ask whether something follows from the rules**, and get a sure answer for all inputs and all time.
- **The rules can change while the program runs**, and you can decide which rule no change may touch.

You need to know a little logic ("and", "or", "if ... then") and nothing about Tau. The [README](../README.md) is the
reference; look there when you want all the details of something.

**How to follow.** Install Tau ([README](../README.md#installing-the-tau-language-framework)), type `tau`, and type the
lines after `tau>`. Below them stands the answer, shortened: Tau also prints a number in front of it (`%1: T`), and a
run prints its rules and some timings, which are left out here. Each part is also a script in `demos/`, tested with
every version:

```sh
cd demos
tau -X < demo_0.1-rules_of_two_people.tau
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

`&&` between two rules means: the programs that both authors agree on.

## 3. What must also be true

You have rules. Do they say what you mean? Write down something that **must also be true**, and ask whether it follows.
`valid A -> B` answers whether everything that keeps `A` also keeps `B`.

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
tau> valid ana2() && ben() && cara() -> always (heat[t] = 1 -> button[t] = 1)
T
```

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

`tau house.tau` runs it; `q` ends the run.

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

`<->` means "exactly when". The first two lines are for step 0, which has no step before it; a rule that looks back must
say what happens there. Press once with the window open, and close it two steps later:

| step | button | window | heat | wait |
|---|---|---|---|---|
| 0 | 1 | 1 | 0 | 1 |
| 1 | 0 | 1 | 0 | 1 |
| 2 | 0 | 0 | **1** | 0 |
| 3 | 0 | 0 | 0 | 0 |

What must also be true? *Every press is answered some day.* The word for "now or at some later step" is `sometimes`:

```
always (button[t] = 1 -> sometimes heat[t] = 1)
```

Does it follow from the program? `F`. The window may stay open for ever, and then the press waits for ever. That is not
a fault of the program; the promise needs a condition. *If the window is closed again and again*, written
`always sometimes window[t] = 0`, then every press is answered: `T`.

This is an answer about all inputs and about time without end. No number of tests can give it. The two questions, written out,
are in `demo_0.2-memory_and_promises.tau`.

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

A second trap: `+` and `-` start again at 0 after the largest value, so 250 + 10 is 4 in `bv[8]`.
[Typed widths](../README.md#typed-widths-overflow-off) makes Tau refuse such a sum instead.

## 6. Rules that change while the program runs

So far the rules were fixed before the start. But a rule is also a **value**. It has a type, `tau`, and a stream can carry it.
One output is special: a rule that the program writes to `u` becomes a rule of the running program.

```
tau> say : tau := in console
tau> run 4 steps always (u[t] = say[t] && (heat[t] = 1 <-> button[t] = 1 && window[t] = 0))
```

The first half reads: *whatever is said becomes a rule.* The second half is the heating of part 3. We press the button at each
step, with the window closed, and speak:

| step | somebody says | heat | why |
|---|---|---|---|
| 0 | `always heat[t] = 0` | 1 | a rule said now holds from the next step on |
| 1 | `always (heat[t] = 1 && heat[t] = 0)` | 0 | the heating is off; what is said now has no program, and is not taken |
| 2 | `always (button[t] = 1 && window[t] = 0 -> heat[t] = 1)` | 0 | still off |
| 3 | `T` (nothing new) | 1 | the last rule said is kept |

Nobody stopped the program, edited it, or started it again. And Tau did not simply throw the old rules away. At each step it looks
for an output that keeps **the old and the new** rules. Only where there is none does the new rule win.

## 7. A rule nobody can remove

A program that obeys everybody is dangerous. There should be a rule that no order can break: *never heat with the
window open*. The first idea is a test: do not take an order that contradicts the rule.

```
always ((window[t] = 1 -> heat[t] = 0) &&
        ((say[t] & { always (window[t] = 1 -> heat[t] = 0) }:tau) = 0 ? u[t] = 1 : u[t] = say[t]))
```

`{ ... }:tau` is a rule used as a value. `&` is what two rules agree on. `= 0` says that no program is left: the order contradicts the
rule. `A ? B : C` is "if A then B, else C", and `u[t] = 1` changes nothing. The window is open all the time, and somebody tries:

| step | somebody says | taken? | heat |
|---|---|---|---|
| 0 | `always heat[t] = 1` | no, it contradicts the rule | 0 |
| 1 | `always u[t] = say[t]` | **yes** | 0 |
| 2 | `always heat[t] = 1` | yes | 0 |
| 3 | | | **1** |

The order of step 1 says nothing about heating, so it contradicts nothing. It says "from now on, do whatever is said", and it
replaces the test. The test protected the rule, and nothing protected the test.

So the test must be part of what it protects. The program keeps what must stay as a value, in an output `ok`:

```
always (ok[t] = { always (ok[t] = ok[-1] && u[t] <= ok[-1] && (window[t] = 1 -> heat[t] = 0)) }:tau
        && (window[t] = 1 -> heat[t] = 0)
        && (say[t] <= ok[t] ? u[t] = say[t] : u[t] = 0))
```

`A <= B` between rules means that A implies B. In an order, `ok[-1]` is the value `ok` had at the step when the order was
given. So `ok` holds three demands: *ok stays as it is; every order that is taken implies ok; never heat with the window open.*
Whoever wants to change the program must repeat all three, and the second one asks the same of everybody after them.

The three orders above are now refused, and the heating stays off. An order that repeats the three demands and adds something new
is taken:

```
always (ok[t] = ok[-1] && u[t] <= ok[-1] && (window[t] = 1 -> heat[t] = 0) && (window[t] = 0 -> heat[t] = 1))
```

Both programs are in `demo_0.4-a_rule_nobody_can_remove.tau`. Put "agent" for "heating" and "command" for "order", and you have a
program that is told what to do in the same language it is written in, and cannot be talked out of its safety rule.

## 8. Now you

A workshop has a door. `card` is 1 when somebody holds a good card to the reader, `fire` is 1 when there is an alarm, and `open` is the
door. (`card` and `fire` are not special names; declare them as in part 1.)

1. Three people write one rule each: a good card opens the door; in an alarm the door is open; at night nobody gets in (add an input `night`).
2. Do the three fit together? If not, who should give way? Correct that rule.
3. Write two things that must also be true, for example *the door opens only for a card or an alarm*. Does each follow? If not, which rule is missing?
4. Run it for five steps, once with an alarm at night.
5. Let the rules change while it runs, and make sure that nobody can remove "in an alarm the door is open".

## If something goes wrong

| you see or do | the reason |
|---|---|
| a syntax error at a number | numbers in rules stand in braces: `{ 18 }:bv[8]` |
| `a, e, l, n ... are free variables` | Tau read a word letter by letter. It writes `sometimes`, `&&`, `=`, `T`, where you may have written `eventually`, `and`, `==`, `true` |
| the values you type go to the wrong stream | inputs are asked in alphabetical order, and only where a rule needs them |
| "too open", or `t` is refused | the rule has no `always` or `sometimes` in front |
| `realizable` says `F` | whatever a program does, some inputs make it break a rule. `explain` in place of `realizable` shows the rules that conflict |
| `valid` says `F` | the claim does not follow. Look for a rule that everybody meant and nobody wrote |

## Where to go next

- [Tau specifications](../README.md#the-tau-language) for the whole language, and [Full LTL operators](../README.md#full-ltl-operators) for `until` and its family.
- [Pointwise revision](../README.md#pointwise-revision) for what exactly happens to the old rules in part 6.
- [Generate and compile a spec](../README.md#quick-start): `tau compile` makes a program of its own from a file.
- [`demos/`](../demos/README.md) for one script on each subject.
