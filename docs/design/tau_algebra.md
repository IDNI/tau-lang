# Type `tau`: one Boolean algebra, of sets of programs

Code: `src/boolean_algebras/tau/`, `src/program_set.*` (the compilation),
`src/engine_streams.h` (names of hidden streams), `src/tau_brace_body.h`. The user's
view is in the README, [Program-level combination of
specifications](../../README.md#program-level-combination-of-specifications).

## What it is

A value `{ S }:tau` is the set of all programs that realize `S`. The operations are
those of sets, written `|`, `&`, `'` between values and `|||`, `&&&`, `-` between
specifications. Zero is the empty set: `S` is unrealizable. One is every program: `S`
is valid. `x = y` when the same programs are in both. A specification that reads steps
before step 0 has one such set for each past (below).

The operations of formulas, `||`, `&&`, `!`, belong inside the braces, and they are
different ones. They act on one trace at a time:

```
A = { always i1[t]:bv[1] = 0 }:tau         no program can keep an input at 0:   A = 0
B = { sometimes i1[t]:bv[1] != 0 }:tau     nor make it 1:                       B = 0

(A | B) = 0                                                                    T
{ (always i1[t]:bv[1] = 0) || (sometimes i1[t]:bv[1] != 0) }:tau = 1           T
```

## Why it is done this way

**The operations on values are set operations.** Simplification,
quantifier elimination and solving use `|`, `&` and `'` on values.
Inside a quotation `||`, `&&` and `!` act on individual traces.
`{ S }:tau = 1` asks whether S is valid. Double braces `{{ }}` are
a syntax error.

**Compiling a complement or a union over inputs.** There is no formula
over the visible streams that says "this program breaks S on some input". For expressions
without `^`,
`with_joined_complements` combines the complemented literals in each union.
`-A ||| -B` becomes `-(A && B)` at the position of the first complement.
The compiler then adds hidden streams for the remaining operations.

- *A program outside S* breaks it on one sequence of inputs. The compiled
  specification lets the program announce that sequence one step ahead in hidden
  outputs, the first value before step 0, and says: when the inputs follow the
  announcement, `S` fails.
- *A program in S1 | S2* is in one of them for every input. A hidden bit chosen before
  step 0 names the side. In `S1 || S2` the side can depend on the input
  sequence, so the set can be larger.

**A symmetric difference has a construction of its own.** `a ^ b` written with union
and complement holds each side twice, and a chain of n doubles n times. Whether a
program is in a set is one bit for the whole program, so each set gets one hidden bit
and the expression is one constraint on the bits.

**The hidden streams belong to the compiled specification.** `ltl` names
them in its explanation. They appear neither in a value nor among the
outputs of a run. Their names are reserved. Two values are equal when the
same programs are in both, whatever streams their compilations added.

**The universe of programs is fixed.** Every program reads every input and writes
every output, also those that no specification names. Otherwise the answer would
depend on what happens to be declared: `-(o1[0] = 1) &&& -(o1[0] != 1)` asks for a
program that starts with 1 on some input and with something else on another, which
needs an input to tell them apart. When several complements meet, the compilation
adds as many hidden inputs as it takes to give each its own sequence.

**The hidden streams can be left out of a verdict.** With `program-set-route runs`
no stream is added. The *core* of `A` holds the runs some program of `A` makes.
`A & C1' & ... & Cn'` holds a program exactly when `A` is realizable and, for each
`j` alone, some run of the core breaks `Cj`. This rests on the fixed universe above.

This is one game (`src/run_product.h`). The [direct route](fixpoint_route.md) gives
a deterministic automaton of `A` and of each `Cj`; that of the runs that break `Cj` is
the automaton of `Cj` with its winners and its priorities turned round.
Each value starts at step 0. The system plays alone in the
product of the two, inputs and outputs, and has to be accepted by both; at each step
the environment may stop it and ask for the game of `A` from there, which holds the
search in the core. The environment first chooses which `j` to ask for, and before
that the system chooses which intersection of a union to show. The constants of the
expression are the same everywhere in that game, so the values it is won for are the
values for which the set is not empty. What a stream was before step 0 is such a
constant too (`past_as_constants`): one past for all the literals, chosen before the
environment names a complement. It is no constant of the expression, so an answer about
those asks for some past.

The alternative was to solve the game of `A` first and to search in the positions it
is won from. That is the same work, but it needs its own driver for every way the
data game reads values (codes, formulas, closed formulas, conditions on constants).
As one game, it is one more arena.

**Streams are one namespace.** The `o1` in `{ always o1[t] = 0 }:tau` is the `o1` of the
specification around it and of every other value. An update has to talk about the
streams of the run it revises, and `A & B` has to mean programs that meet both. So
the streams of a constant are never renamed or separated.

**A new stream only where there is no other way.** `tau` has no smallest nonzero
element: below every set of programs there is a smaller one. The splitter that finds
it first tries the outputs the value already reads. Only when none serves it uses a
fresh output `o__split<n>`, since a stream that `S` does not read is free in every
program of `S`. Such a stream becomes part of the value, is printed and can be read
back. `n` depends on the formulas alone, so a split is the same in every session.
The splitter tries points supplied by the stream type, then literals the
specification names. A string test needs a string literal even when the
implementation uses a bit to distinguish two strings.

**Each depth has its own signature.** The symbol `<:c>` is identified by its
name and its depth. The specification outside all blocks is at depth zero.
Each `{ S }:tau` adds one depth. At that depth all occurrences of `<:c>`,
even in separate blocks, have the same type and denote the same symbol.
An occurrence one level further in may have a different type.

A program chooses its constants before the first input. With
`A = { <:c>:sbf = 0 }:tau` and `B = { <:c>:sbf != 0 }:tau`, both
nonemptiness tests succeed, `A & B = 0` and `A | B = 1`. The outer
choice of `<:c>` does not affect these tests.

The walks in `value_parameters.h` stop at values. A library caller can fix
parameters with `program_set_realizable(term, values)`. This puts the same
assignment into every literal of the set. Values nested in those literals
keep their own symbols.

**Keeping the source of a value.** A verdict of equality with 0 or 1
does not by itself replace the text used for revision. A value can
read the history of the run when it reaches `u`.

In a run `with_updates_marked` marks constants on the way to `u`,
including those passed on by another update. The start belongs to the
step at which `u` takes the value. A copy made earlier keeps the text.
For a marked value (`run_update`),
`tau_ba::decide` reads each literal against the same past and candidate
move before deciding the set or its complement. For a comparison this is
a [known fault](../../CHANGELOG.md#known-faults): it should ask every value of
the samples that the value reads by name.
At the next step the update reads that move as step -1. While the outputs are open,
`move_tests` keeps a condition on them for each answer. A witness
against zero is a realizing program. Against one it is a program in
the complement, which for one quotation can be shown by a violating
trace. The same output parameter occurs in all the quotations of a
test. The run restricts its move to the conditions of the answers it
uses when it finds such a move. Otherwise the ordinary set
decision leaves the output parameters free in the entire comparison.
For `u <= A` it seeks a witness in `u & A'` at any choice of those
outputs. Two tests may have different witnesses, so an offer that is
empty at zero and universal at one passes neither `u = 0` nor `u = 1`.

A game can decide a test with its parameters fixed even when it
supplies no condition on them. First try the bounds of the temporal
verdict with the parameters free. One stronger question fixes the future outputs to
their defaults throughout. A win establishes nonemptiness on those
moves. A loss leaves the offer open. The game used for
each bound must itself give an exact region before its losing side
can be used. The direct fixpoint route already does so. With a past
operator over a future input test, a player forced to predict that
input can win on a strict subset. Unless this subset covers everyone,
`ltl_constants_condition` needs the game with hidden testers.
Choosing one winning assignment at the start of a run, a revision
or a compiled strategy must still allow the least winning values.
Keep a proper subset in reserve while asking the exact game. Only
if it supplies no region can a caller needing a single witness take
one from that subset. This also applies when eliminating a choice
of values before the start. Only an exact loss rules out every assignment.
A closed question substitutes the
proposed values in all the quotations at once. Its answer extends to
other moves only with a proof that they ask the same question.

A bit is determined by its zero test. For a
dense order, comparisons to the named points and to each other give
the positions that matter. In an atomless Boolean algebra the
corresponding information is which cells cut out by the values and
the constants are empty. For a group of comparisons that reads
only the current inputs and outputs of the future game, compare
the moves available in one round. Each input must have a matching
input with the same possible vectors of comparison truths as the
outputs vary, in both directions. For a group
that reads a single fixed date, compare the moves at that date once,
however many times a goal visits it. Quantification expresses
this test even for wide words. A shifted stream or a name bound across
time can tie rounds together. If the game, its bounds and the matching
test all fail to describe a region, the player can still try different
guards, zero tests of the offer's parameter expressions and preferences,
then verify actual proposals. With a free prefix, the literals themselves
give the parameter names. A game is unnecessary for that lookup. This last search
can miss a different witness inside a guard when no symbolic proof
distinguishes it. An undecided trial cannot certify a move.

**Comparing an offer.** Let v assign values to the samples the run
skipped or discarded. `comparison_reading` names each one by its
stream and date. Both sides of the comparison and all paths share
that assignment. Let `A(v)` be the set after reading the whole
expression at v.

- `A <= B` asks whether `A(v) & B(v)'` is empty for every v.
- `A = B` asks the same of the symmetric difference.
- `A != B` negates that entire equality. One assignment and one
  program in the difference suffice.

Many sets often test one such value, as `i2 = 1`, `i2 = 2`, ... Of these
one is true at most. So `cases_of_unknown_values` lists how the tests can
turn out together, and where that is no more than one way for each of them
and one more, `decide` asks every way with its truths put in. Elsewhere one
game has the value as a constant.

**An output before it existed.** `update_literal_at_step` checks whether
the run supplies any part of the past. `tau_ba::decide` uses one reading
for all operands, including the literals of a complement.

- If no value reads a stream of the run or its clock `run`, the past
  consists of values. Each output at each earlier step has one unknown
  value, even in a comparison with a later input. A local constraint on
  `t` supplies no part of the run. An input the run never read also has
  one value per step. A past operator over an input needs the length of
  the played prefix even when every sample was skipped.
- If any operand uses the run, the others use that same prefix.
  `truth_in_comparison` names a test on a missing output by the
  comparison with its reads dated. Two tests of the same bit at the
  same step, `o9 = 0` and `o9 = 1`, can both be true or both false.
  Repeating the test shares its truth, also across literals and under
  a past operator. A direct read and a lookback to the same date agree.
  A test involving a future step keeps its dated reads. Under a past
  operator a bound name can likewise require the dated comparison.

**Taking the offer.** For skipped inputs `for_every_unread_set`
asks for one program in the intersection of all `A(v)`. Even if
`A != 0`, this intersection can be empty. For a discarded sample or
a comparison that needs a step never played, revision first checks
[independence of the missing information](revision.md#steps-without-a-value).

Universal closure distributes over intersection. It also passes through
a union when the other side is independent of the assignment. In the
general case, split on a test of the dated inputs throughout the expression.
Keep only jointly possible answers to the tests. A bit can also be fixed
by its zero test when it occurs beside a future stream. For a single
positive specification the ordinary universal value quantifier suffices.
Predicate splits preserve the shape of the expression. Within such
a chain, intersect each list of remaining literals only once for
each remaining condition. Existentially eliminate the spent samples
from the condition, keeping any restrictions they impose on live
samples and on the move. A different set operation starts a new table.

For a complemented test at fixed dates, the solver can check whether
two assignments accepting a common path accept exactly the same paths.
In that case the complement game needs at most two paths of the same
program. It can use one path rejected at every assignment, or a path
accepted at one assignment and another rejected there. Equality to
an unread word has this property regardless of width.

An unread word compared with future streams can need more paths.
A union can also depend on the word on both sides. If the usual
reductions fail, try the programs that meet one side for every
reading. That can establish nonemptiness. Installing this narrower
offer requires a further check that the running rules give way no
more than necessary (`takes_no_more_`, tried at the least and greatest
word). Otherwise the update can remain undecided. A separate empty
factor can still settle an intersection.

Only a question with the values
substituted can be reused across steps. Where the history is still
unspecified, `run_normalizes_to` and `same_after_any_run` can establish
an answer across histories. These answers have their own tables for
zero and one, keyed by the set expression or literal and the trace
semantics. A definition that can change prevents reuse. The reader
supplies the move and past before this lookup. The conditions on
outputs live for only one step. A failed decision from step zero or
from an arbitrary history supplies neither a negative answer nor a
cache entry. A failure left after the available proofs is reported.

Equivalent Boolean bodies under the same temporal operator agree
with every prefix. A shared decision diagram gives matching
comparisons and temporal subformulas the same letter on both sides.
The same set operation preserves equality of its operands. This is
a comparison of values, separate from deciding which occurrences in
a written update could read a missing step. See
[revision](revision.md) for the conditions and the use of the actual past.

When comparing the two sides of `u[t] = i1[t]`, `same_as_written` can
recognize the value the step committed for `u` as the one typed for `i1`.
It compares normal forms for literals and trees and local rules for
expressions. A mismatch leaves equality open.

`before_folding` keeps each literal's typed text. Before choosing
a branch, compiling a complement or dropping a zero, revision checks
the [whole expression](revision.md#steps-without-a-value).
`unplayed_steps::bounds` visits each occurrence before expanding an
equivalence. In `ex x:bv[1] (x = 0 <-> o9[-2]:bv[1] = 0)` either
truth of the missing comparison allows a witness. Adding `x = 0`
inside the quantifier makes the choice matter.

**A `-` before a term is that of the term.** `-x = 0` is `(-x) = 0`, and `-(x = 0)` is
the complement of a specification. The grammar says so (`bf_minus` and `wff_semantic_neg`
in `parser/tau.tgf`): the `-` is that of a specification only where the text cannot be
read as a formula with the `-` on a term. No pass after the parse decides it by a type.

**Semantic operators only at the top.** `-S`, `&&&` and `|||` speak of programs, and a
program has no value at a step. Under `always` or a quantifier the question "which
program?" has no one answer, so it is refused with a message. The top of a constant's
body counts as a top: `{ A ||| B }:tau` is `{ A }:tau | { B }:tau`. A side stays a
formula until the command is typed as a whole, so a stream has one type on both sides,
and becomes its constant from its tree (`with_program_sets`). That tree is built as the
body of a constant is, with the construction hooks on, though the command around it is
typed with them off: the hooks type the arguments of a call, and without these types no
definition with a parameter matches a call in the side. A text read without types
(`get_formula(text, false)`) keeps the operators and their sides as written, and whether
each part has a temporal operator is asked of each side alone (`missing_temp_quants`).
A side becomes its constant from its tree, never from its printed text:
`1 <= x & S & y <= 1` with typed names prints as `1 <= x S y <= 1`, a since of two
comparisons.

**Limits of a decision.** A set operation has its usual meaning even
where the available reductions give no answer. A verdict obtained
from a bound on a whole question cannot replace that question in a
larger expression. A rule with a lookback beside a quantifier over
time can prevent expansion of the first steps in `{ A && B }`. Tau
can sometimes decide `{ A } & { B }` separately.

**The past is part of the value.** A constant can read steps before its first one:
`{ always o1[t] = o1[t-1] }` as an update after `o1 = 1` asks for 1, after `o1 = 0` for 0.
So a value is one set of programs *for each past*, a past being the values of the
samples, inputs too, that the text reads by name before step 0. These are finitely
many, fixed by the text. The past operators `O`, `H`, `S`, `T` begin at step 0 of the
value and see none of them. The operations work past by past, and all the
constants in a comparison share the past. For values on their own `=` and `<=`
compare the sets for every past. `!=` asks for a difference at some
past. On finite traces a fixed negative index still names a past
value. A relative read before the start follows the finite boundary
rule in [time.md](time.md).

When the interpreter runs a set of programs, the program chooses a past once, before the
first input. The compilation gives it as hidden uninterpreted constants
(`past_as_constants`). A decision keeps the reads as they are, and an update finds there
what the run has played.

For a value carried to `u`, `read_with_run` lets a comparison at the
move use the same history as revision. It should ask every past. In other
comparisons the clock `run` begins with the value. That clock goes out of the language. See the
[known faults](../../CHANGELOG.md#known-faults) and
[Comparing updates](../../README.md#comparing-updates).

A formula command refuses a bare value of type `tau`. For examples
see [program sets](../../README.md#program-level-combination-of-specifications).

## How a decision runs

`boolean_shortener` reads a shorter expression from the Boolean function of
membership in the literals. A term shares subterms and can supply the comparisons
of statements below. A program set numbers whole specifications in order of first
use. The API compiles them all before shortening, so even a literal that cancels
can be refused. Splitting the result needs no further cancellation.

The factored cover in `&`, `|` and `'` keeps the spelling of a computed value.
For a decision the diagram can give a chain directly. When a bit swaps the two
branches of a choice, it joins that choice by `^`. When both branches require
one bit, the requirement stays outside, as in `(A ^ B ^ C) & B' = B' & (A ^ C)`.
Building a chain from the last variable back shares its suffixes, and reading
it this way avoids the exponentially many clauses of a parity.

`tau_ba::decide` asks whether the set is empty for `is_zero` and whether its
complement is empty for `is_one`. Inclusion asks whether `a & b'` is empty,
and equality whether `a ^ b` is empty. Each literal of an expression is a bit,
1 for the programs in its set, and `'` flips it.
For a **literal** the zero and one questions are
unrealizability and validity. For an **expression**, the main formula suffices
when no literal reads an input and each intersection needs at most one path,
both for the set and for its complement. Two paths can need different inputs
even when the expression names none (see the fixed universe above). The main is only
the Boolean combination of the formulas of the literals and decides nothing else.

`fold_polarities` reads each occurrence once, left to right. A complement
swaps the two answers. A symmetric difference uses both answers of each
operand. The same walk counts paths for the decision, records the uses of
each literal for the compiler and builds the formula for a single trace.
It also counts intersections against `program-set-max-disjuncts` without
writing them out. An intersection multiplies counts and a union adds them.
A count past the limit for the set leaves the count for its complement as it is,
and the other way round.

The decision walks the diagram of the expression over these bits
(`term_function::empty`). Each path to 1 is an intersection of literals and
complements of literals, and a literal is left out of a path when the
diagram is 1 on every completion of the shorter path. Each proved
impossible part rules out every path that needs it. A failure to decide
a part is retained until some other choice gives a program or the question
has to be reported. If the diagram fills, the original question remains.
`compile_program_set` builds the specification for the remaining game.

Over infinite traces, operands of an intersection that share no output and no
choice before the first input can be asked separately. A common constant or a
common read of a past step keeps operands together. The zero test remembers
the verdicts. A run of
`o1[t] != 0 && ([t > 0] -> o1[t] < o1[t-1])` is the reason: its value at step `n` is an intersection
of about `n` sets, a new question each time, with one new part. For the parts to be the
same question at every step, a part is asked with the inputs of the fixed universe that
it needs itself, not with those of the whole, whose number grows with the complements.

For a verdict on `X & Y1' & Y2'`, `split_intersection` can ask separately whether
`X & Y1'` and `X & Y2'` are nonempty. Both must be. This split is unavailable over
finite traces, when a single strategy is requested, or when X reads a value chosen
before the first input or two complements share such a choice. For example,
`{o1[-1] = 0}:tau' & {o1[-1] != 0}:tau'` is empty.

A literal may call definitions of the session, and is kept with the calls. A call shows
no temporal operator, no lookback and no stream, and the operations read all three off
the formula: `sometimes p()` looked like a formula without time and lost its operator.
So an operation leaves such a formula as it is and keeps the expression, and a decision
first writes the calls out in each literal and joins the literals again
(`with_calls_expanded`). A redefinition then changes the answer, as it should.

A definition can leave types open until a call supplies them. The constant that calls it is
typed with it as one text before the call is written out (`apply_definitions_in_force`).
What `a <= b` says depends on the type: the order of numbers, or `a & b' = 0`, and the hooks
write the second when there is no type.

A definition brings its constants to the depth of the call, as a history
reference brings them to the depth where it is inserted. An input of type
`tau` keeps its own symbols. The definitions of the session it calls are
joined to it and typed and classified with it (`input_with_definitions`).
Only applying an [update](revision.md) brings its outermost constants to
the depth of the running specification.

## What must stay true

- `is_tau_formula_sat` answers realizability, despite its name.
- Hidden names (`w_ps...`, `o__code...`) are fresh against everything they meet, and
  depend on the run alone: two nodes that take the same steps must name them alike,
  since names enter hashes and hashes decide orders.
- A fixed negative index inside braces reads a value of the past.
  On infinite traces `o1[t-1]` at step 0 does so too. A split must
  keep the same past for all literals that read the same stream and
  date, inputs included (`split_program_set`).
- A diagram of the statements can rule out a choice of memberships cheaply: a
  program outside a set breaks its specification on some trace, which every
  set holding that program allows. Each excluded set
  gets its own test. Even a proof that two bodies agree at every step
  affects only this test, leaving the stored literals alone.
  Constants cannot hold and fail together where the meet of those that hold lies below
  one that fails. What else makes a set of programs empty, as `{always a} & {always !a}`,
  the game finds. Past `program-set-max-disjuncts` intersections it is asked one choice
  of these constants after the other, and a part of a choice that has no program ends
  every choice with it (`emptiness_by_choices`).
  Constants are read as Boolean functions of their statements for it, so it does not
  matter how the statements are put together, or in how many constants the side that
  holds is written: `{a || b} & {c || d}` lies below
  `{(a && c) || (a && d) || (b && c) || (b && d)}`, though neither union does, and so does
  `{(a || b) && (c || d)}`. It does not lie below the union of `{a && c}`, `{a && d}`,
  `{b && c}` and `{b && d}`: a program with a trace in the first and one in the last is
  in none of them. Comparing two constants at a time misses the first, and so does
  comparing their statements one by one.
- A constant is one value: it is read over the traces `ltl-semantics` names wherever it
  is asked. A decision reads infinite traces in the checks of its own strategies, so
  every operation of the algebra opens a `tau_constant_traces_scope`. Without it a
  constant was 0 at the command and not 0 inside a decision, and memos kept either.
  For the same reason it holds an `own_question_scope`, which sets aside the bounds and
  readings of the decision around it ([same_answer.md](same_answer.md)).
- A stream of a constant has the type the constant gives it, also where the session has
  another. During a step the session is the run, and the specification typed for an update
  may hold a stream of the run at another type; the update is compared before it is
  refused for that. So a decision of a set gives the session the types of the literals
  while it lasts (`literal_stream_types_scope`).
- Over finite traces a statement of a constant starts at step 0 as one of a formula
  does, and a comparison says itself whether the step it reads exists
  ([time.md](time.md#finite-traces)), so an operation combines the formulas as they are.
- Each value is started at step 0 by itself, and no clause starts later by what stands
  beside it. So values decided together are joined as they are.
- The hidden bit of a union or of `^` is one bit from before step 0 on
  (`always b[t] = b[t-1]`).
- `tests/repl/commands/test_repl-atomless.cmake` guards that no `tau`, `sbf`, `qint`
  or `hsb` value is reasoned about as 0 or 1.

## What is missing

- A run compares a value on the way to `u` with the steps it has played
  (`run_update`). It should ask every past. An update that is taken lets its past
  operators see the steps played, and should not. See the
  [examples in the release notes](../../CHANGELOG.md#known-faults).
- Splitting an intersection for a verdict gives no program of the whole.
  `run` plays the compiled specification with all its predictions.
- The [direct route](fixpoint_route.md) has no game for a compiled set that reads a step
  before step 0, as the first steps of a value that looks back do, written out in one
  formula. That one went to `ltlsynt`, which did not end for two values with a look-back
  of 2 and one input. The game on the runs has the values of the past as constants and is
  asked first there, also with `program-set-route streams`
  (`api_detail::decide_program_set`). It gives a verdict and no program: a run,
  `explain` and `tau gen` compile the set, and the check of a verdict on a run
  (`ltl-self-check-steps`) has nothing to run. It leaves finite traces, a fixed step beside
  a moving one, and a set of more than `program-set-max-disjuncts` intersections to
  the compiled specification, and so to `ltlsynt` where a value looks back.
- Revision can use trace implication to keep a specification.
  An update that adds nothing for programs can still be applied.
  Comparisons of values ask about the sets of programs and can
  remain undecided.

## Where it is checked

`tests/repl/regressions/constants.txt` (constant symbols by depth),
`test_repl-program_set.cmake`, `test_repl-program_set_note_table.cmake` and
`test_repl-tau_value_laws_at_the_start.cmake` (the algebra's laws), `test_repl-atomless.cmake`,
`tests/unit/test_program_set.cpp`,
`tests/integration/test_integration-program_set*.cpp`; `test_fixpoint_reduction.cpp`
compares the game on runs with a search on the two automata that shares no code with
it, and the runs found with the meaning of the formulas; the laws are asked both ways
(`test_repl-tau_boolean_laws.cmake`); `..._crosscheck.cpp` decides the
compiled specification a second time, over the possible patterns of nonzero parts of
the streams instead of Tau's own letters.
