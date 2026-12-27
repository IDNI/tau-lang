# The same answer in every run

Code: everywhere; the parts that serve it are the order of nodes (`src/tau_tree.h`),
`fresh_name_scope` (`src/tau_tree_builders.h`), `own_question_scope`
(`src/boolean_algebras/tau/tau_ba.tmpl.h`), `tau_string_hash` (`src/tau_string_hash.h`)
and the check `scripts/check-walk-order.py`.

## What it means

The same program on the same inputs gives the same outputs, on every machine and in every
session.

```
run o1[t]:sbf != 0 && o1[t]:sbf != 1.
```

Every value strictly between 0 and 1 is right here, and Tau may take any of them. It has to
take the same one tomorrow, on another computer, and after a thousand other commands. Two
nodes that run one specification and exchange nothing but the inputs agree only then.

So a choice may be arbitrary, and need not be the least or the shortest. It has to follow
from the program, the inputs and the options, and from nothing else: not from what the
process did before, not from an address, the time, the load, the order of threads, or from
which answers happen to be in a memo.

**A value that means the same is not enough.** Two formulas that are equivalent and spelled
differently lead the solver to different solutions. So what has to be the same is the tree
itself, at every step on the way to an answer.

## How the code keeps it

**Order comes from the content.** `node::operator<=>` and `subtree_less` compare the hash
first, then the value, then the children, and the hash is made of names, texts and values,
never of an id or an address. A set of nodes that is walked is a `subtree_set` or a
`subtree_map`, or a vector in the order of the formula. A `std::set<tref>` is in the order of
the addresses, and so is a vector of nodes sorted without `subtree_less`; an unordered container
is in the order of the standard library. These are for asking whether something is in them. An
algebra gives its constants a `hash_constant` over their content (`ba_descriptor.h`); without it
`std::hash` of the algebra decides, which is right only when that is the same everywhere.

**A hash that can give an order is `tau_string_hash`**, since `std::hash<std::string>`
differs between standard libraries. `tests/unit/test_hash_order.cpp` pins the values.

**Names are counted from the formula.** A pass that needs new variables opens a
`fresh_name_scope` over the formulas it works on and takes `_X<n>` from it, n counting from
the first number none of them uses. The bits of the blasting are numbered by their place in
the question in the same way. A
counter of the process would do for being fresh, and it did not do for the rest: the name
enters the hash and the hash the order, so the same question took its variables in another
order the second time it was asked.

**A memo holds a function of its key.** The tree store may drop any row at any time, by how
many nodes the process holds, so whether a row is found is history already. It must make no
difference. The following rules keep a hit interchangeable with the computation.

- What the value depends on is in the key, or the rows are dropped when it changes
  (`verdict_budget_fingerprint`, `drop_rows_of_other_budgets`). That includes what a scope around
  the question has set: the carrier of the hidden streams (`bool_carrier_type`) and the
  readings of a decision or a revision (`decision_reading`).
- A row says what was computed. A pass that gave g for f does not know that it would give g
  for g, so it stores no row g → g. A pass may change its own result once more, and then what
  it gives for g would depend on whether f was asked before.
- A result found under a limit of the user, or after a failed step, is not stored.
- A computation that goes on from any row it happens to find has to end at the same tree from
  each of them. `bdd_and_many` puts a stored product of some of its operands in their place, so
  a product of leaves is made of the set of its members alone: `a`, `b` and `(a b)'` give 0
  whether or not `a b` was a product on the way (`bdd_and_leaves`).

**A question inside a question is asked as if alone.** Whether a constant of type `tau` is 0
is a decision of its own, asked in the middle of another one, and its answer is kept.
`own_question_scope`, which every operation of the algebra holds, sets aside what the
decision around it switched on: bounds on the work of a quick attempt, readings of the first
steps, widths. Without it the first one to ask would decide what the memo says to all others.

**A bound of the engine counts the work of the cold question.** A memo
can save the work of a step. When that step spends part of an enclosing
budget, the hit must spend the same part.

For example, one finite expansion pays for every live case under it. A
saved push or elimination inside it carries the number of cases below
that edge, including those paid on hits. If they fit, debit them all.
Otherwise walk the cases to the point where the cold expansion stops.
The stop itself may decide a closed formula. A block outside an expansion
can start several independent budgets, so its row is good only outside
an expansion at the same setting.

A finite sweep pays for each distinct diagram node it builds beyond
the shared leaf. A miss starts a fresh diagram, including its operation
tables, products and supports. Solver turns on a closed question can
interrupt that sweep. No later sweep can continue it.

An open sweep builds one diagram with the free bits left in it. The
result and its node count belong to the pair of closings. For example,
the universal closing of both `x = y` and `all y (x = y)` binds both
variables. In a type with two values the former can be true or false,
the latter is always false. The existential closing tells the two cuts
apart. A saved projection answers if its nodes fit. A proof of one
closing on its own says nothing about that cost.

The plain and linear decisions on a closed formula have separate
entries. One can give up where the other decides. A refusal belongs
to the procedure that declined the question. A cut-off or a failure
with a report supplies no solver entry.

When a bitvector decision spends its own `bv-solve-timeout`, the command
remembers the question, the procedure and the number of seconds. Asking
again with the same or less time repeats the timeout. A larger allowance,
an unlimited attempt or a new command lets the solver try again. A short
turn in a shared search leaves the full attempt available.

An independent part can still decide a formula. For example, a false
conjunct suffices even if another conjunct timed out. Once a missing
decision reaches the command unhandled, a later game cannot supply the
command's answer. The boundary reports the limit once.

**What is printed about the work is no part of the answer.** The times, and under the option
`benchmarks` the reports and the lines "reached fixpoint after n steps", tell what the process did
for this command. A second equal command finds the result in a memo and prints fewer of them. The
values, the verdicts, the formulas asked for and the errors are the answer.

**Tools and threads.** Threads only stop subprocesses. Over infinite traces
the [direct game](fixpoint_route.md) runs without asking `ltlsynt` for the
same verdict. A finite game can continue while a tool runs, and a game
can run while a child answers a closed arithmetic question. Either can
supply the verdict. The program comes from the game alone. `ltlsynt` is
given the same text. Each cvc5 search that can supply a [bit-vector model](numbers.md)
copies the question into a fresh term manager, even after an abandoned
slice. The first bit table and the growing tables ahead of cvc5 get the
same sizes as in an unlimited question. The bits and cvc5 can choose
different models, so a share of the time or memory left cannot give one
of them priority.

## What else was considered

- **The least solution everywhere.** It would settle every choice, and it costs a search where
  taking the first one found costs nothing. It is taken where it is easy.
- **Renaming all variables to numbers by place, at the end of every pass.** It makes the names
  equal, but the pass has then already walked its nodes in the order of the old names.
- **A mode that starts every counter at a random place, for tests.** It is the right tool for a
  counter that has to stay. None that gives a name or an order did, and an assert in
  `fresh_name_scope` fails when a name is asked outside a scope. The addresses are at a random
  place already, by the operating system.
- **Comparing two runs.** Asking one question before and after others and comparing the answers
  finds what somebody thought of. Whether a memo row, an address or a counter can matter has to
  be read in the code, and the check below is for that.

## The check

`scripts/check-walk-order.py` (ctest `test_walk_order`) lists every place of `src` that walks a
container in the order of addresses or of a hash table, sorts a list of nodes without a
comparator, counts something for the life of the
process, or reads a clock, and compares the list with `tests/lint/walk_order.txt`, where each
place has the reason why it is harmless. When it fails on a new place:

1. Walk in the order of the content or of the formula, or take the number from the question.
2. Where the order cannot matter (a sum, a set that is filled, a flag for each), add the row
   with the reason. "It is only a message" is no reason: a message is output.

It reads text, so it can miss a walk, for instance by an algorithm that takes the container
whole. That it is silent proves nothing.

## What must stay true

- Nothing that is chosen, printed, hashed or handed to a solver follows from an address, an id
  of the process, a counter of the process, a clock, or what a memo holds.
- A new switch of a decision (a `thread_local`) is in the key (`decision_reading`) or the
  fingerprint of the memos below it, and is set aside by `own_question_scope`.
- A new memo stores nothing but the value of its key.
- A hit that skips counted work must account for it whenever the remaining
  work can affect the answer.

## Where the answer ends

A completed value, program, formula or requested explanation must agree
in a fresh process, after earlier questions and after eviction of any
memo row. Compare the tree before printing as well as the text. A history
reference, declaration or explicit session operation takes the referenced
state as input.

An exact truth bit may come from either of two procedures that agree.
Choosing a witness, an explanation, a program or work kept for its later
execution needs a fixed rule. A user limit can interrupt a question.
An interrupted question must remain distinguishable from a completed one.

## What still needs a boundary or a proof

- **An `sbf` value over more than 12 names with more than 256 clauses is printed in the order in
  which the session met the names.** Its hash, its place in an order and what is chosen from it
  go by the names and do not depend on it. Building the diagram again in the order of the names
  can make it exponentially larger, so that a value that prints today would not.
- **A constant of type `tau` that reads an uninterpreted constant** is read by its condition on
  that constant, but inside a step of a run as it stands (`run_values_depth`). The memos of the
  normal forms and of the verdicts do not tell the two apart. The hooks apply the reading when the atom is built,
  before a memo is asked, so the two meet in one row only where a pass builds such an atom
  itself.
- The data game still sizes tables from the memory left
  (`data_game_bdd_caps`). That can affect which pass supplies a strategy
  or whether a machine is available.
- Timed elimination can return partial work with a warning. A live run can
  continue after a timed-out update, and the reason given for refusing
  an update can depend on the work that fits. Replicas that continue
  must agree on an abandoned update as an input event. Progress, history
  and one-time notices also belong to a live transcript.
- The pack and the external tools, including patches and settings, belong
  to the build. Fresh solver state alone does not prove that independent
  builds of cvc5 or Spot make identical choices. A live `nlang` reply is
  an additional input. A reproducible run needs fixed replies and must
  fail on a missing one.
