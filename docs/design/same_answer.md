# The same answer in every run

Code: everywhere; the parts that serve it are the order of nodes (`src/tau_tree.h`),
`fresh_name_scope` (`src/tau_tree_builders.h`), `own_question_scope`
(`src/boolean_algebras/tau/tau_ba.tmpl.h`), `tau_string_hash` (`src/tau_string_hash.h`)
and the check `scripts/check-walk-order.py`.

## What it means

The aim is the same choices for a fixed specification, inputs, options,
build and external replies. The final section lists remaining sources
of variation.

```
run always (o1[t]:sbf != 0 && o1[t]:sbf != 1).
```

Any value strictly between 0 and 1 is allowed here. The choice should
be independent of earlier commands, addresses, timing, load, thread
order and memo contents. It may be arbitrary and need not be the least or the
shortest.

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

**Equivalent equations keep the first spelling.** Before forming clauses and again
after elimination, `one_order_of_sides` groups equations by their free names, including
stream offsets. Where there are none it uses the calls. This keeps a replacement
from moving a name out of its scope. A group of one needs no comparison.

Within a group the walk keeps encounter order. For one Boolean algebra it reads
`l = r` as the diagram of `(l ^ r)'`, which must be 1 for the equation to hold.
An inequation already carries its negation outside the equation. Each distinct
variable, closed constant or complete call gets one input in that table. The
same root proves agreement for every assignment, including those in which
some inputs depend on others. Stored diagrams contribute their decisions and
the terms in their leaves directly. Neither paths nor a DNF enter the answer.

The table gives only the first equation at each root. Its numbers never give a
printing order. For an unsupported operation or a full table, exchanged sides
still match by their trees in every type. With no matches the original tree
comes back unchanged. Cases N25 through N29 in `tests/unit/test_anti_prenex_nnf.cpp`
cover this choice.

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

**A known normal form can answer before the walks.** Each of `normalize` and
`normalize_non_temp` has its own tables. The first question names the incoming
subtree, whether construction hooks run, the rounding mode and each algebra's
widening settings in pack order. For bit vectors these are the effective width
cap, whether widening is on and whether folds must wait for the pass.
On a miss, fuse constants, widen, then ask by the widened subtree.

The incoming answer must give the same tree and messages as repeating both
walks and asking at the second table. A walk that operates on a specification,
can consult an oracle or record a solver failure, or leaves a pending message
is repeated. A failed walk supplies no answer. Neither table keeps an answer
affected by a limit. When the trees of a
key are freed, its row goes too; a clear empties the values and their
messages together.

All value and report maps register with `tree::create_cache`. Changes of
semantic options, definitions and stream declarations reach them through
`tree::clear_caches`. So do discarded probes, timeouts and exhaustion of a
BDD table. A command stopped by a limit clears immediately or before the next
command. Freeing the trees at a reset or between steps keeps the rows whose keys are
still in use.

With benchmarks on, `normalization walks` counts calls that started the walks
and `normalization hits` counts calls that returned before them. A hit after
widening counts as a walk. The outer call reports the work of its nested calls
once, after the tables have taken their reports.

**Who may read a row.** The default request in `asked_for` is for the
formula. A decider may explicitly ask for a verdict alone. A departure
is a rule learning that a verdict suffices (`verdict_alone()` returns
true), or a hit on a row reserved for verdicts. Both advance the same
counter, which stays advanced when a nested decision returns.

The incoming and widened tables of both normalizers and the two block
tables ask the shared rows first. A fill with no departure is shared.
After a departure only a verdict request may keep or read the result
and its report. The first such write creates the separate rows.
One-sided fills in `cached` and `memoised` drop a result after a departure.
Fills that must return a reference require the form throughout.

**A question inside a question is asked as if alone.** Whether a constant of type `tau` is 0
is a decision of its own, asked in the middle of another one, and its answer is kept.
The programs of that value choose their constants. A run that has already
chosen a value for the same name at another depth can use the same answer.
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

A search can also take a limit upon itself and go on with the question
undecided, as the search for the reason of a refused update does. The command
then ends without that error. So the tables of `normalize`, of the decisions
on constants of type tau, of the verdicts of `sat`, of whether the comparisons
of a game can hold together and of the expansion of calls take nothing that
the search reached after the limit.

**Reports of work.** Timings and work counts can vary with memoization.
The values, verdicts, requested formulas and errors are the answer.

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

`scripts/check-walk-order.py` (ctest `test_walk_order`) compares recognized
source patterns with the reviewed list in `tests/lint/walk_order.txt`.
These include walks in address or hash order, node sorts without a comparator,
process counters and clock reads. For a new match, take one of these steps.

1. Walk in the order of the content or of the formula, or take the number from the question.
2. Where the order cannot matter (a sum, a set that is filled, a flag for each), add the row
   with the reason. "It is only a message" is no reason: a message is output.

The check can miss indirect walks, such as an algorithm that takes the
container whole.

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

If the canonical sum of an `sbf` value is too large, Tau can try a dual cover
and otherwise prints a factored form by splitting on names in order.

## Remaining sources of variation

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
