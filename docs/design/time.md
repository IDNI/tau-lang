# Time: every statement starts at step 0

Code: the start pass in `src/tau_tree_extractors.tmpl.h`
(`start_reads_at_zero`, `zero_nnf`, `zero_unroll`), called when a formula that a
command decides or runs is parsed; the scope checks beside it
(`check_spec_time`, `missing_temp_quants`); `src/early_time.*` for the command
`explicit`. Which entry of the library starts what it is given:
[run-entry-points.md](run-entry-points.md). The rules as the user meets them are in the README, [Lookback
initialization](../../README.md#lookback-initialization).

## What it does

```
sat always o1[t]:bv[1] = o1[t-1]                refused: at step 0 it reads step -1
sat always ([t > 0] -> o1[t]:bv[1] = o1[t-1])   T
sat always o1[t+1]:bv[1] = o1[t]                T
sat o1[t]:bv[1] = 1                             refused: t is under no temporal operator
sat o1[t]:bv[1] = 1 S o2[t]:bv[1] = 1           T, with a warning: said of step 0 only
```

Over finite traces the first one is `F`: see [below](#finite-traces).

Three rules:

1. Steps are absolute and start at 0. `[t = 3]`, `o1[3]` and an `always` beside them
   speak of the same clock.
2. No `always` is read into a formula. A part without a future operator speaks of
   step 0, and a `t` under no temporal operator is refused.
3. A read before step 0 is a **missing sample**. Each comparison that reads one gets,
   at that step, a truth value of its own. The specification is accepted only when no
   choice of these values changes its truth. (`sat`, `unsat`, `valid`, `realizable`
   and `unrealizable` ask just that. The check of the others is stricter: the
   comparison has to drop out by the time constraints around it.)

## Why it is done this way

**A specification is written by several people who do not coordinate.** Each adds a
requirement, and the conjunction has to be the set of programs that meet them all.
So all parts must share the same steps. Before, each clause started at its own
deepest lookback: beside `always o1[t] = o1[t-1]`, which could only start at step 1,
the clause `always o2[t] = 0` started at step 1 too, and `o2[0] = 1` was allowed. One
person's lookback had moved the start of another person's requirement.

**No implicit `always`.** Tau used to read `o1[t] = 1` as `always o1[t] = 1`. That is
convenient alone and ambiguous in every combination: what is `(o1[t] = 1) S (o2[t]
= 1)`, or a conjunct beside a `sometimes`? LTL and TLSF read a formula at step 0.
Tau now does the same where that has a meaning, warns, and refuses a bare `t`, which
has none.

**A missing sample is neither false nor chosen.** The candidates were:

- *the comparison is false.* Then `o1[t-1] = 1` and `o1[t-1] != 1` disagree with
  `!(o1[t-1] = 1)`, and rewriting a formula to an equivalent one changes its meaning
  at the first steps. Normalization rewrites all the time.
- *the value is chosen*, by the program or the environment. That invents a past, and
  hides a specification that forgot to say how it begins.
- *skip the step*, which is the old start, with the problem above.

So the specification must not depend on it, and one that does gets a message that
names the read and the step. `always sometimes B` never depends on finitely many
steps and is accepted with any read. A starred read leaves nothing open: `o1[t-1*] = 1`
is true at step 0, and its negation `o1[t-1*] != 1` false, as over finite traces.
That is decided on the comparisons as typed (`guard_reads_outside_trace`), so with a
starred read they wait for it in type inference, as over finite traces (below): over
the bits `signbit(x)` is `x >= m`, a negated comparison.

**The rule is written into the formula once, before anything else sees it.** The
engine below asks every clause from step 0 on and refuses no read. The start pass
rewrites the formula into one that reads no missing sample, and that, with K its
deepest lookback, means the same under every start from 0 to K (the continuation of
an always part is computed from step K on, `is_clause_sat`):
`always B` becomes the instances of B at the steps 0 to K-1, and
`always ([t > K-1] -> B)`. An `until`, or an operator inside another, is written out
over the first K steps in the same way, and each operator goes on from step K. The
alternative was to teach the start to every engine: two fixpoint searches, the
temporal pipeline, the data game, the interpreter and code generation. One pass is
one place to be right. The cost is a longer formula when K is large. A stretch of steps
at which the time constraints alone make the statement true, as those before a far
guard, is passed at once (`at_first_steps`), and the limits of the command are read at
each step that is written. `valid` decides the negation of its formula, so the pass starts
that one, with the negation moved into its statements, and negates the result back.

**A verdict needs at most two questions, a run needs the formula itself.** Every open
comparison is read with a known polarity, so there is a weakest formula W and a
strongest one S, and every choice lies between them. `F` for W is the answer of `sat`
and `realizable` for every choice, and `T` for S that of `valid`. Else the choices agree
exactly when `W && !S` holds on no trace. That is the question `valid (B || !B)` for the
formula B as typed: the pass that starts it gives the comparisons of B and of its
negation marks of their own, and with all marks at their strongest it is `S || !W`. Then
the first verdict is the answer. (`sat` cannot ask it: its F may be the doing of an
input.) A formula without such a read is asked the first question alone. That the
verdicts for W and for S are equal is not enough: two traces can make up for each other,
and the rule speaks of the truth on each trace. `run` and the other commands take a
formula and no verdict, so they keep refusing.

**The two clocks on an update.** A guard for a starred read of a step
already played counts from the beginning of the run. On `u` this is
`[run < 1]` for a read one step back. When that value is read as an
update, `on_run_clock` leaves the number on `run` alone and
adds the step of the update to the numbers on every other clock.

**Constants of type `tau` keep floating.** `{ ... }:tau` may be used at any step, as an
update for example, so a read before its start is not a missing sample: it is a
value of the past, which the program chooses when the constant is asked "is it 0?".
Its other statements are asked from its first step on all the same. `{ A && B }` has
to be `{ A } & { B }`, and one person's lookback inside a quotation moves nobody
else's start either. So the decisions of a constant run the start pass too
(`constant_at_step_zero`), with one difference: `x[t-k]` at a step u < k becomes the
read `x[u-k]` of a fixed step before step 0, where a specification is refused.
The pass runs when a constant is decided or compiled. The value itself, and what is
printed, stay as they were written.

What else that read could be was looked at with the laws of the algebra in hand:

- *the comparison, or the conjunct that holds it, says nothing at that step.* Then the
  value depends on how the constant is written, since `a || (b && c)` and
  `(a || b) && (a || c)` have different conjuncts, and `{ always B }` is not below `{ B
  at step 0 }`. The normal form rewrites too: beside `always o1[t] = o1[t-1]` it writes
  `o1[t] = 0 || [t > 0]` with `o1[t-1]`, and the demand on step 0 is gone.
- *the comparison is open, with a truth value of its own.* `x || !x` stays, but two
  comparisons of one value are no longer related: `o1[t-1] = 1` and `o1[t-1] != 0` over
  one bit.
- *the statement starts later.* That is the guarded constant, `always ([t > 0] -> B)`,
  and an update shows them apart: after `o1 = 1`, `o1[t] = o1[t-1]` plays 1 and the
  guarded one is free.
- *the value of the past*, the same one for every read of it. A constant may already
  name that step (`o1[-1]`), so this adds no new idea, and equal constants without a past
  operator can stand for each other as updates too: see [tau_algebra.md](tau_algebra.md).
See [tau_algebra.md](tau_algebra.md) and [revision.md](revision.md).

**A call is replaced by its body only where the start has to move it.** The steps
written out name their own step, and a call has no place for one: `later()` for
`later() := [t > 0] -> !on()` is read at the step of the call. Such formulas were
refused at first, so that rules lost their names as soon as one of them looked back.
A call is short for its body, so the pass puts the body there
(`write_calls_out`) and starts the formula as if it had been typed so. The formula and
the definitions it calls are typed as one text before (`typed_with_definitions`), with
the inference and the checks of the evaluation: a stream without a type in a body can
have one in the formula, and a call at other types is the same type error. An argument
that no body reads is gone from the text the evaluation gets, so its constants are read
and its names looked for before (`names_lost_with_calls`). A definition
that says the same at every step keeps its calls, and so does everything that reads
no step back: a long specification of plain definitions is not written out at the
parse. What the text of a
call is, and which calls have none, is in [definitions.md](definitions.md). Which formula
is started is told by its place, the main part, and never by comparing it with the
definitions: in `p() := ... . p()` the main part is the same tree as the head of p, and
equal trees are one node (`top_formulas`). A recurrence called without its index has no
text of its own. Its fixed point is calculated first, as the evaluation does, and the
value stands in the text (`calls_and_fixed_points_written_out`).

Which formula of a specification is started is told by its place, the main part, and
never by comparing it with the definitions: in `p() := ... . p()` the main part is the
same tree as the head of p, and equal trees are one node (`top_formulas`).

### Finite traces

Under `ltl-semantics finite` a single read says itself whether its step exists.

```
o1[t-1] = 1     there is a step t-1, and o1 is 1 there       [t >= 1] && o1[t-1] = 1
o1[t-1] != 1    the negation                                 [t < 1] || o1[t-1] != 1
o1[t-1*] = 1    if there is a step t-1, o1 is 1 there        [t < 1] || o1[t-1] = 1
```

So a shifted read is a bounded quantifier over the steps that exist, `ex s (s = t-1 &&
...)`, or `all s (s = t-1 -> ...)` with a star, around the comparison and inside every
negation. A read past the end has the same rule, so the two ends of a trace are alike.
Every statement is asked from step 0 on, and of a formula and its negation exactly one
holds on each trace.

In one comparison a plain read and a starred read quantify in different
ways. Let E and W say that the plain and the starred steps exist. The two
orders `E && (W -> A)` and `W -> (E && A)` differ exactly where both
steps are missing. `guard_reads_outside_trace` asks whether the two whole
formulas are equivalent on every trace. The other mixed comparisons keep
the same order on both sides, selected by a fresh bit at step 0. No bit
reaches the decision or a run. Two back references on infinite traces can
also disagree at the beginning. An update checks its own played history.

- *Start a clause at its lookback* does not keep that: on a trace that ends before the
  start, `always (o1[t-1] = 1 && p)` and its negation both hold nothing, a rule beside a
  read back loses its first steps, and `{ A } & { B }` is not `{ A && B }`.
- *The comparison is false*, the first candidate above, fails for infinite traces
  because `!=` was a comparison too. Here `!=`, and `<=` and `>=` of an ordered type, are
  written as negations first.

`guard_reads_outside_trace` writes the time constraints into the formula when it is
parsed, before anything folds or merges comparisons, or, where it calls a definition,
when the call has been expanded. An interval `a <= b <= c` is two comparisons first:
each is asked by its own reads. The value a read has before step 0 then decides
nothing, and the engines below start every clause at step 0 (`body_max_lookback` is 0).

The constraint has to stand around the comparison *as it was asked*, and several steps
lose what was asked. So there is one order for all of them: the types are found, the
calls of definitions expanded, the constraints written, the orders of `int[n]` and
`float[e,p]` written over the bits, and only then the hooks fold.

- An argument is a read of the comparison it stands in: `p(x) := x = x` in `p(o1[t-1])`
  asks `o1[t-1] = o1[t-1]`, false at step 0. So a definition, and a formula that calls
  one, stay as they were typed (`waits_for_expansion`), and where a read of another step
  is about, the calls are expanded with the hooks off (`expand_and_delay`). Names of
  their own for the reads in the arguments would not do: the body folds to `T` when it
  is stored.
- When an operator value stands for a read in an argument, follow its name
  to each comparison that uses it. An unused argument contributes no read.
  The definition of the value holds where the samples exist. At a missing
  step only the comparisons that use it get the effect of the star or its
  absence. The same rule applies to a starred lookback at the start of an
  infinite trace, where the predicate must be expanded before deciding the star.
- An order of `float[e,p]` over the bits is several comparisons, some of them negated,
  and `x >= {0.0}` and `x > {-0.0}` give the same bits. An order of `int[n]` with the
  least or the largest value folds, and so does `min(x, y)` with the least one for y:
  the term no longer says that it reads x. So the comparisons are constrained first
  (`comparisons_over_finite`), and type inference leaves them and the operators of
  `int[n]` as typed for that (`type_inference_options::comparisons_wait`). The operators
  of `float[e,p]` in a term it writes at once, in the rounding mode in force where they
  stand; they fold over constants alone.
- The fixed point of a recurrence is found by folding round after round. So the
  comparisons of its body are constrained before it is calculated (`rules_over_finite`).
  A definition without an index that a body calls with a value of another step is
  expanded in the body first (`with_definitions_in_bodies_expanded`). A recurrence
  called with one, or with a function that reads one, is refused: the comparisons its
  argument stands in are seen only once the rounds are done. To calculate it, a round
  would carry for each argument whether the step it reads exists.
- `<=` is a negation on `bv` and none on `sbf`. A formula read without its types waits
  for them (`reads_as_written`), and `explicit`, which prints the formula as written,
  takes the types from the inferred one.

`overflow off` writes `x / y = z` as `x / y = z && y != 0`, a comparison and the
condition under which it has a value. The steps they read decide the two as one: with
`o1[t-1*]` for `y` the comparison is true at step 0, where `o1[t-1*] != 0` alone is
false. So inference marks the condition (`condition_of_comparison`), and it is asked
where the steps exist that its comparison reads. The mark is on the tree as typed. The
formula that is decided, printed or searched by `subst` has none (`conditions_unmarked`):
there `y != 0` is the formula the user writes.

A constraint is not written where the formula around the comparison says already that
the step exists (`steps_known`), so a formula read twice has each of them once.

A formula that is kept and read later may be read under the other semantics. So the
history and the list of definitions keep each formula as typed beside the one that was
shifted, and read it again when the semantics changed (`history_read_now`,
`session_def`). As typed means before anything is written over the bits, over infinite
traces too (`type_inference_options::as_typed`): `x > {127}:int[8]` is `F` over the bits,
and with a starred read true at step 0. A formula a command gave back, and a definition
the library read over infinite traces, have their orders over the bits already: such an
order of floating-point values of another step is refused (`refuse_orders_over_bits`),
also when a substitution makes it one. `solve` and
`lgrs` ask no step: they take each formula as typed, and one that has its constraints
already where every step it reads exists (`where_all_reads_exist`). A time constraint of
the user is refused there, as no value is asked of it.

A formula of the history is put into the line, as it was typed, when the line is read
(`history_lookup`). So `sat %1`, `sat (%1)` and the formula written there are one
question. `explicit`, `solve`, `lgrs`, `subst` and `inst` take the entry itself, where it
stands alone (`reads_history_as_typed`): what they show, solve or replace is a part of it.

A quotation of type `tau` keeps the trace semantics of its line. After a change,
`check_trace` asks for the line again when a command takes the entry or calls
the definition. The lookup follows the [definitions in scope](definitions.md#which-rule-takes-a-call).

Keeping a quantified value in a stream can introduce a read of another step.
When these are the only such reads, `derived_relative` keeps the quantified
input of `normalize` for a later decision if it has no calls or quotations.
The entry still prints the normal form and structural commands take that form.

A fixed step before step 0 inside a constant (`i1[-1]`) is still a value the program
chooses, over finite traces as over infinite ones.

## What must stay true

- The result of the pass has the same meaning from every start 0 to K. A new form of
  statement must keep that, or be refused.
- A comparison is counted *as written*. The same comparison visited twice at one step
  has one value, and two that look alike are two. So the pass has to run before
  anything merges or copies comparisons.
- `G F B` and `F G B` stay as they are.
- Reads ahead are moved back by delaying the statement that holds them, by its own k,
  and the statement carries its start in its text, as a time constraint
  (`shift_forward_references`): `always o1[t+1] = i1[t]` is
  `always ([t < 1] || o1[t] = i1[t-1])`. The start must not be a matter of how far the
  text reads back: such a read can fold away, and then the statement starts too early.
- A specification has each rule delayed alone, whether it takes updates or not
  (`delay_alone`), before the start at step 0 is written over it. With one delay for
  all, a rule beside one that reads k steps ahead has to remember k steps of its own
  streams, and the cost grows with k. It is also wrong under updates, though it has the
  same runs: `always o1[t] = i1[t]` beside `always o2[t+1] = i1[t]` became
  `always o1[t-1] = i1[t-1]`, a rule about a step already played, and an update at that
  step took the rule of `o1` away without speaking of it. Clauses of other kinds may
  stand beside such rules: the start at step 0 keeps theirs. One that nests operators or
  stands under a connective and reads ahead itself has each of its outermost statements
  delayed where it stands (`delay_statements_alone`): `G (p[t] -> F q[t+1])` is
  `G ([t < 1] || (p[t-1] -> F q[t]))`, and in `a U b` the guard leaves `a` out of the
  steps the delay adds and `b` no witness there.
- The engine starts all `always` statements of a formula together, at the deepest look
  back among them, so those that cannot be delayed alone are delayed by one amount, the
  furthest read ahead among them. That is left for a specification with a call that has
  no text or with a capture, one with a quantifier over a temporal operator, and
  one where a since or a trigger that reads ahead stands in another statement or under a
  connective: it would range over the steps the delay adds.
- A since or a trigger outside every statement is asked at step 0 only. One that reads
  ahead becomes `([t != 0] || ...) W F` and is delayed alone: `W F` is `always` as a
  clause that starts by itself. Written as an `always` it would join the others, and its
  read of `t`, `t-1` once delayed, would take step 0 from each of them.
- A call hides the rule or the read ahead that decide this, so a command asks once the
  calls are expanded (`nso_rr_apply_to_run`): a rule keeps its step whether it has a
  name or not, beside a call of a recurrence, and when a stored formula is taken. The
  start writes out a call whose body it has to move, and that text is delayed at the
  parse, so there the question is asked of the text with these calls written out. The
  one formula whose calls are written out only for this question is one given to the API
  that calls a registered definition (`calls_written_for_delay`), as it is delayed before
  they are expanded.
- The rules inside one `always` are split first, `always (a && b)` into two statements,
  and also below a condition, a choice, a negation or an `all` (`parts_by_reads_ahead`):
  `c -> (a && b)` is `(c -> a) && (c -> b)`. What a conjunction asks of the step alone,
  its time constraints, is a part of its own, and the parts that read back assume it
  (`reads_back_covered`): `[t > 0] && B` is `[t > 0]` and `[t > 0] -> B`, since B alone
  would read before step 0. A part must not assume what another part asks: in `(p && [t
  > 0] || q && [t > 0]) && (r && [t > 0] || s && [t > 0])` the two sides would excuse
  each other at step 0. What is asked is read through every connective, a choice, a
  quantifier, `T` and `F` (`asked_of_the_step`), as the start at step 0 folds them: a
  constraint that only the start sees would be lost by the split. The start at step 0 puts such a condition, `[t > K-1]`, over a
  whole statement, and people write one over several rules. A local value is written
  where it is used first (`local_values_written`): `ex x (x = i[t] && a[t] = x && b[t+1]
  = x)` is two rules, however the equations are ordered. The input gives the value: with
  `x = a[t]` the rule of b would be `b[t+1] = a[t]` and follow an a that an update
  overrules. Which stream is an input is asked of its declaration, then of its name,
  since a specification is split while it is read, before its streams carry their
  directions. A rule beside an operator in one `always` is a statement of its own
  (`rules_beside_operators`). What cannot be split, such as `i[t] = 1 <-> (a[t] = 0 &&
  b[t+1] = 0)`, one term over both outputs, or a disjunction whose two sides both read
  ahead, stays one rule with its delay. It speaks of a step already played when it is
  asked, so it can give way there after an update that said nothing of that step.
- The start can be written over a formula that was started already, when a call or a
  stored formula is asked only later. So what the first start writes must cover its own
  reads before step 0. A trigger whose left side looks back carries `[t > K-1]` there,
  although its value does not depend on it.
- The body of a definition is
  delayed when its call is expanded, so a constant's calls are expanded with the
  same rule in force (`apply_defs_to_constant`), and so are those of an update
  (`input_with_definitions`): its statements hold from the step it is given at.
- A command warns once. The checks that ask about parts of a specification that was
  warned about run under `quiet_implicit_always`.

## What is missing

- Refused as not supported yet: a fixpoint call of a recurrence whose body reads back; and
  beside a read back, such a call where the body reads a stream at a relative step or
  holds a time constraint or a temporal operator, a quantifier around a temporal
  operator whose value no step names, and a capture. A constant is refused for the last
  two alike: with an older start it would be another value than its equals.
- The pass writes K steps out. The [direct route](fixpoint_route.md) could be asked at
  step 0 itself and decide an early literal there, with nothing written out.

`explicit` prints a formula with its old start written into it. It is a tool for
carrying older specifications over, not part of a decision.

## Where it is checked

`tests/repl/commands/test_repl-start_at_zero.cmake`, `test_repl-early_time.cmake`,
`test_repl-implicit_always_warning.cmake`, `test_repl-tau_value_laws_at_the_start.cmake`
(constants), `tests/unit/test_early_time.cpp`, and
`test_repl-temporal_independent_step0.cmake` and `..._lookback.cmake`, whose answers
come from the solver in `tests/temporal_oracle/`. `finite_traces.py` there answers a
question over finite traces by trying every trace or every strategy up to a length,
and compares the finite REPL tests of a build with its own answers.
