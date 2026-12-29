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
3. In a direct decision on infinite traces a plain read before step 0
   is a **missing sample**. Each comparison that reads one gets,
   at that step, a truth value of its own. The specification is accepted only when no
   choice of these values changes its truth on any trace. Every command that decides
   or runs a specification checks this.

## Starting a specification

All parts of a specification share step 0. A lookback in one requirement
does not move the start of another. Tau supplies no implicit `always`.
A statement about one step is asked at step 0. A free `t` outside a
temporal operator is refused.

**A missing sample.** On infinite traces a dependence on a missing
sample is an error. The message names the read and step. For
`always sometimes B` and `sometimes always B` with no temporal operator in B,
lookbacks are allowed (a past operator in B could remember the first steps).
A starred read leaves nothing open. For example, `o1[t-1*] = 1`
is true at step 0, and its negation `o1[t-1*] != 1` false, as over finite traces.
That is decided on the comparisons as typed (`guard_reads_outside_trace`), so with a
starred read they wait for it in type inference, as over finite traces (below): over
the bits `signbit(x)` is `x >= m`, a negated comparison.

**Write the start into the formula once.** With K the deepest lookback,
the start pass writes the required early instances of `always B` at steps
0 through K−1. It can guard the remaining body with `[t >= K]`. It also
expands the first steps of an `until` or nested operator. The clause verdict
is asked from step 0. `at_first_steps` skips stretches settled by time
constraints and polls command limits for each step written. `valid`
answers T if no trace meets the negation. The pass first tries starting
that negation and negating the result back. If that fails, it starts the
formula as written. The same applies to a history reference and to
`api::valid`. `zero_starts` follows changes of trace semantics in command
order. A mark may survive only if every use of its formula bounds it.

**Check the truth on each trace before giving a verdict.** Each written occurrence
of an open comparison gets one mark per step. Copies of that occurrence share its mark.

For a positive occurrence the weak reading W takes T and the strong reading S takes F. A
negative occurrence reverses the choices. A mark of mixed polarity, as under `<->` and in
the condition of `? :`, has an independent truth value in each reading. Where such an
operand is a statement of its own, W and S take the greatest and the least value over the
choices of its marks (`open_read_bounds::ends`). No mark is left in the question, and a
chain of `<->` shares its parts. One free truth value for each mark or for each side was
the alternative; it costs an elimination at every step of the lookback. The check asks
whether `S || !W` is valid, whether the specification is realizable or not.

A verdict is then asked with one of the two values for each mark of mixed polarity, which
is the shorter text. An unrealizable core is searched in W, where such a mark keeps a free
truth value (`open_read_bounds::greatest`). With one value alone `o2[0] = 1` and
`always ((o1[t-1] = 0) <-> (o2[t] = 0))` would be a core, though they conflict only where
the missing comparison holds.

A comparison is what the user typed. A test like `feq(x, y)` is several comparisons over
the bits, and a cast that may not hold the number has a condition beside its comparison
under `overflow off`. So a formula
with such a comparison that reads back is started as it was typed, and written over the
bits after that (`one_comparison_in_parts_reads_back`).

Before marking, `zero_nnf` keeps each operand of `<->` and `^^` in one place if
either reads back. It does the same for a condition that reads back. A negated
weak until must also wait if its end reads back, since the dual uses that end
twice. `zero_start_statements` starts each operand once in written order.
`zero_unroll` shares a mark between visits to the same occurrence at the same
step. Once the marks are in place, `negations_moved_in` can copy the operands.

Moving a quantifier can copy comparisons or merge two. Delaying a rule
can split it or substitute a local value. If a comparison stays open, both
passes work on the started formula. Otherwise they can use the typed text.
Splitting on a part that holds an open comparison puts it into two places, which
`open_read_bounds` takes apart. So the split also says what both cases say.
For a quantified value, `value_reads` distinguishes a fixed step that can
be missing from a relative read that changes with the step. The latest
relative read determines where a comparison with the next value needs a star.

Only a plain read can leave a comparison open. The trial start before a quantifier moves
(`open_at_start`) looks past any stars for such a read. The guards for stars come after
the move because keeping a value can itself introduce a starred read (`value_reads::neighbour`).

`open_read_bounds::bind` checks agreement before returning either
reading to a verdict or a run. With no open read this costs no solver
question. Otherwise there is one validity question, including when
the game is lost. If it fails and there are several distinct reads,
`check` also varies each in turn, sharing the other choices on both
sides, to name only the reads that matter. A refusal needs no game
verdict. On agreement either bound gives the same answer.

**The two clocks on an update.** A guard for a starred read of a step
already played counts from the beginning of the run. On `u` this is
`[run < 1]` for a read one step back. When that value is read as an
update, `on_run_clock` changes the name `run` to `t` without moving
its threshold. It adds the step the update takes effect at to other
thresholds and to fixed stream positions.

**Constants of type `tau` keep floating.** A read before the start of a
constant is a value of the past, which a program of the constant chooses.
Every clause starts at step 0, including in `{ A && B }`, which is
`{ A } & { B }`. At step u < k the start pass (`constant_at_step_zero`)
turns `x[t-k]` into a read of the fixed step u−k. The pass runs when a
constant is decided or compiled. Its value and printed form stay as
written.

Every read of the same stream at the same past step has one value.
In an update a read of a step the run has played uses that history.
See [tau_algebra.md](tau_algebra.md) and [revision.md](revision.md).

**Calls before the start check.** `typed_with_definitions` types a
formula and the definitions it calls together. `write_calls_out` substitutes
a body when the start pass needs to see which steps it reads, including
when an argument reads back. With `p(x, y) := y = 0`, the call
`p(o1[t-1], 0)` reads nothing of `o1`. The checks for names and constants
also cover unused arguments (`names_lost_with_calls`). Plain definitions
with no relevant reads can keep their calls.

`top_formulas` selects the main part by its position, even in
`p() := ... . p()`. An unindexed recurrence call is replaced by its computed
fixed point (`calls_and_fixed_points_written_out`). The start check sees
that value as if typed there. See [definitions.md](definitions.md).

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
the same order on both sides, selected by a fresh bit at step 0. Each
occurrence has a bit of its own. No bit reaches the decision or a run.

Over infinite traces such a comparison is open where the plain step is
missing, and true where only the starred one is. An update checks its own
played history.

The guard applies inside negation. Two other ways do not keep that:

- *Starting a clause at its lookback*: on a trace that ends before the start,
  `always (o1[t-1] = 1 && p)` and its negation both hold nothing, a rule beside a read back
  loses its first steps, and `{ A } & { B }` is not `{ A && B }`.
- *Taking every such comparison as false*, `!=` too: at step 0 both `o1[t-1] = 1` and
  `o1[t-1] != 1` would be false, and `!(o1[t-1] = 1)` true. So `!=`, and `<=` and `>=` of a
  totally ordered type, are negations (`is_negated_comparison`).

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
  comparisons of its body are constrained before it is calculated.
  Over infinite traces a comparison gets a truth value of its own there for the steps
  whose samples it lacks (`with_missing_samples`): `o1[t-1] != o1[t-1] + {1}` is true of
  every sample, and open at step 0. Each comparison written in the rules has its own, also
  where two rules hold the same one and meet in a round. A call is short for its text: a
  rule at a written index that calls nothing is expanded where it is called, so two calls
  of it are two comparisons. The recursion repeats what a rule writes: the comparison of
  `r[n]() := r[n-1]() && A` is one in all rounds.
- A round holds these truth values as reads of streams of its own, and the search asks what
  they decide (`agreement`). The rounds of a period are one for every choice, and the
  relation has their value; or for none, and it has the fallback; or for some choices only.
  `one_at_steps` asks this for each step, for all streams and all arguments: a comparison
  has its truth before anything is put into it. No two comparisons are matched with one
  another: `A && B` and `A && B` written in two rounds are four comparisons, and what makes
  the rounds one is the same question for them as for `A && B` and `A || B`.
- Where the rounds are one for some choices only, the call is `one ? value : fallback`, and
  the whole text says whether that matters, on each trace, as for a comparison outside a
  recurrence. Each written call has marks of its own (`with_marks_of_each_call`), one for
  each comparison that the value or the condition holds, and all copies of the comparison
  read it at their step. The condition is written once the text is started at step 0
  (`open_read_bounds::with_rounds`). At a step where the text asks for one of the
  comparisons both read the same mark. The text does not see the others, so one mark says
  for all alike steps together whether the rounds are one there. A verdict that is the same
  for all choices is not enough. Over rounds that a choice makes one, `G (r() || o2[t] = 1)`
  can be met for each choice, but not by the same traces, so it is refused, as
  `G (o1[t-1] = 1 || o2[t] = 1)` is. Over rounds that are F after step 0,
  `G ([t > 0] -> r())` is F on each trace.
  A single free truth value for the condition was the alternative. It refuses
  `r[0]() := [t = 0] && A`, `r[1]() := [t = 1] && B`, `r[n]() := r[n-2]()`, where the rounds
  are one only if A and B are F, so that r is F for each choice.
  The value is refused at once where an argument of the call reads an earlier step and the
  rounds hang on a choice inside another recurrence, or where only bounds are known (below).
  A clock in a rule is part of the round. One around the call is read only once the fixed point is
  found, so the rounds are compared at each step, also at those that it leaves out.
- Where other calls bring one comparison into a round more than
  once, one truth value for all is right only if the round grows with each of them or falls
  with each, and no argument tells them apart, as x does in `(x = 0 && A) || (x != 0 && A)`
  or by the rule that it chooses, `h[n](x, x)` or `h[n](x, y)` (`comparison_places`). Beside
  a clock that decides at every step without the sample, as in `[t < 1] || A`, the comparison
  has no say and is not counted. Else calls at written indexes are expanded
  (`with_calls_at_numbers_written_out`). Of what the recursion itself brings again and again
  only the least and the greatest truth is known (`with_round_bounds`), and the text is
  refused where these leave the answer open. The copies that one call brings say nothing
  of another call: where there are any, the calls of the formula get their values one by one,
  each with the rules that it reaches. In `r() && p()` a rule of r that calls p twice takes
  nothing from p.
- Written out, a call can hold millions of comparisons: `q[40]` under
  `q[n]() := q[n-1]() && q[n-2]()`. As a tree that shares its parts it is short. So a formula
  that joins nothing but such comparisons, all equally far back, has one truth value: each
  of them has its own place, and together they can make it true and make it false
  (`missing_parts`). Where one stands many times beside a clock, a present read or a
  comparison that reads less far back, the formula that holds them all has a least and a
  greatest truth at each step without a sample (`open_ends`), and one truth value between
  them. That one can change with the reads of the present step, so `one_at_steps` holds more
  possible there than single comparisons would, and never less. Where the rounds hang on it,
  they are calculated once more with what the formula can say exactly (`open_values`):
  `(A && P) || (B && Q)` is F, P, Q or `P || Q`, whatever A and B are, and free truth values
  choose among these. There can be exponentially many in the number of the present
  comparisons, so the two ends come first.
  The text of the chosen round is written by the rules as typed. `n r()` has no first step
  and gives the value where every sample exists, so it can find a fixed point where `sat`
  finds none.
  A definition without an index that a body calls with a value of another step is
  expanded in the body first (`with_definitions_in_bodies_expanded`), over infinite
  traces too. A call with an index that a rule gives such a value gets rules of
  its own, one set for each tuple of the deepest read of each argument, so each comparison
  that uses a parameter reads what the parameter was given.
- Over finite traces the rules are written once for each way in which the calls pass reads,
  told apart by the steps and the stars alone (`rules_over_finite`): a round shows the
  comparisons that use an argument only when it is calculated, and folds them at once. A
  comparison with the call of a function reads what the rule reads that takes the call. In
  a round that can be another rule than in the round before: of `f[0](x) := x` and
  `f[n](x) := f[n-1](x) & o2[t-1]` only the first has no read of its own. So relations beside
  the function, with its indexes, say at which steps its samples exist and which arguments
  it reads, and the guard asks them. A call at the index of the round can stand in the
  argument of the next one too. No other round can ask that call, so the present one asks it,
  and takes the rules for samples that exist or those for samples that do not. A head that
  repeats a parameter is matched by the value of an argument, which need not exist: such a
  call is refused, with the case split to write in its place.
- `<=` is a negation on `bv` and none on `sbf`. A formula read without its types waits
  for them (`reads_as_written`), and `explicit`, which prints the formula as written,
  takes the types from the inferred one.

Under `overflow off` a comparison with a cast that may not hold the number, as
`(bv[2]) x = z` over a floating-point `x`, is written with the condition under which the
cast has a value. The steps they read decide the two as one: at a step where the
comparison is true because its starred read is missing, the condition alone could be
false. So inference marks the condition (`condition_of_comparison`), and it is asked
where the steps exist that its comparison reads. The mark is on the tree as typed. The
formula that is decided, printed or searched by `subst` has none (`conditions_unmarked`).
A quotient or remainder at 0 has no condition, see [numbers.md](numbers.md).

A constraint is not written where the formula around the comparison says already that
the step exists (`steps_known`), so a formula read twice has each of them once.

A formula that is kept and read later may be read under the other semantics. So the
history and the list of definitions keep each formula as typed beside the one that was
shifted, and read it again when the semantics changed (`read_entry_now`,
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
question. An entry typed in another `overflow`, `rounding` or `ltl-semantics` than the
one in force is read again from its text first, with the names it has
(`read_entry_now`). The text of a result is the one shown. The text of a line is the
line as typed (`history_entry::to_read`): each constant of type tau in it keeps its own
text beside its value, whose reads ahead are moved back already, and a line of `-`,
`&&&` or `|||` is kept as written, since its sides are constants after the typing. Over
finite traces such a side gets its text where it becomes a constant
(`constant_of_specification`), so that no guard of the engine is shown.
`explicit`, `explicit_valid`, `solve`, `lgrs`, `subst` and `inst` take the entry itself, where it stands
alone (`reads_history_as_typed`): what they show, solve or replace is a part of it.

In a definition a quotation of type `tau` keeps the trace semantics of its line. After a
change of `ltl-semantics`, a command that calls the definition is refused and asks for the line
to be typed again (`incompatible_trace`). The
lookup follows the [definitions in scope](definitions.md#which-rule-takes-a-call).

Keeping a quantified value in a stream can introduce a read of another step.
When these are the only such reads, `before_normal_form` keeps the quantified
input of `normalize` for a later decision if it has no calls or quotations.
The entry still prints the normal form and structural commands take that form.

A fixed step before step 0 inside a constant (`i1[-1]`) is still a value the program
chooses, over finite traces as over infinite ones.

## What must stay true

- The result of the pass has the same meaning from every start 0 to K, K its
  deepest lookback. A new form of statement must keep that, or be refused.
- A comparison is counted *as written*. The same comparison visited twice at one step
  has one value, and two that look alike are two. So the pass has to run before
  anything merges or copies comparisons.
- `G F B` and `F G B` with no temporal operator in B need no early instances.
- Reads ahead are moved back by delaying the statement that holds them, by its own k,
  and the statement carries its start in its text, as a time constraint
  (`shift_forward_references`): `always o1[t+1] = i1[t]` is
  `always ([t < 1] || o1[t] = i1[t-1])`. The start must not be a matter of how far the
  text reads back: such a read can fold away, and then the statement starts too early.
- Each rule is delayed alone (`delay_alone`), whether it takes updates or not. With one
  delay for all, `always o1[t] = i1[t]` beside `always o2[t+1] = i1[t]` becomes a rule
  about a step already played, which an update at that step drops without speaking of
  it. `delay_statements_alone` can move individual statements
  under connectives. In `a U b` the guard leaves a out of the steps added
  by the delay and excludes witnesses for b there.
- Statements that cannot be delayed separately share the maximum forward
  delay. These cases include an unresolved call or capture, a quantifier over
  a temporal operator, and some nested or combined uses of since or trigger
  that read ahead. Each statement keeps its original start.
- A top-level since or trigger is asked at step 0 only. A forward shift
  moves the question to the corresponding delayed step. The pass uses
  `W F` to keep the delayed question separate.
- A call can hide a rule or its read ahead. `calls_written_for_start` expands
  bodies that must move with the first steps. A command can delay the
  remaining calls after expansion (`nso_rr_apply_to_run`). When the API
  must delay a formula before expanding registered definitions, the same
  pass tries to expand them for the split. If that fails, the rules share
  a delay.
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
- The start can be written over a formula that was started already, when a comparison is
  open, or a call or a stored formula is asked only later. So what the first start writes
  must cover its own reads before step 0. A trigger whose left side looks back carries
  `[t > K-1]` there, although its value does not depend on it.
- The body of a definition is
  delayed when its call is expanded, so a constant's calls are expanded with the
  same rule in force (`apply_defs_to_constant`), and so are those of an update
  (`input_with_definitions`): its statements hold from the step it is given at.
- A command warns once. The checks that ask about parts of a specification that was
  warned about run under `quiet_implicit_always`.

## What is missing

- Beside a read back, a quantifier around a temporal operator whose
  value no step names or a capture can still prevent a start. These
  limitations also apply to constants. The separate restrictions on
  arguments over finite traces are listed above.
- `zero_write_out_calls` can expand predicate calls before the guards for
  starred reads are added. If the start pass still needs to expand a call
  in a term or the expansion still contains a star, `calls_written_for_start`
  asks the user to put the body in place of the call.
- The pass can write out as many as K steps.

For older specifications, [`explicit` and `explicit_valid`](../../README.md#reads-before-step-0-and-the-explicit-command)
write the old starts into the formula on infinite traces.

## Where it is checked

`tests/repl/commands/test_repl-start_at_zero.cmake`, `test_repl-early_time.cmake`,
`test_repl-implicit_always_warning.cmake`, `test_repl-tau_value_laws_at_the_start.cmake`
(constants), `tests/unit/test_early_time.cpp`, and
`test_repl-temporal_independent_step0.cmake` and `..._lookback.cmake`, whose answers
come from the solver in `tests/temporal_oracle/`. `finite_traces.py` there answers a
question over finite traces by trying every trace or every strategy up to a length,
and compares the finite REPL tests of a build with its own answers.
