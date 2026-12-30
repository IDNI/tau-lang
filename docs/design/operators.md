# Operators between Boolean algebras

Code: [`src/second_order/`](../../src/second_order), the files with `operator` in their
name, `so_types`, `so_link_terms` and `so_written`. What the user writes is in the README,
[Operators between Boolean algebras](../../README.md#operators-between-boolean-algebras).

## What it does

`ex` and `all` range over maps between Boolean algebras that keep some of the
operations, and a constant can be such a map:

```
sat ex h:hom<sbf,sbf> ex x h(x) = x'                                          T
sat <:a>:sbf <= <:r>:hemi<sbf,sbf>(<:b>:sbf) && <:a> & <:r>(<:b>) = 0 && <:a> != 0      F
```

| kind | keeps |
|---|---|
| `hemi` | 0 and the union |
| `hom` | all operations, 0 and 1 |
| `xhemi` | 0 and the ring sum |
| `gh` | on functions: all operations and the constants, which makes it a substitution `f(g1, .., gk)` |
| `lh` | on functions: 0, the union and constant factors, which makes it a relation of arguments |

An operator is always eliminated. What is left is a formula about elements and
functions, and the rest of Tau goes on with it. So whether a specification with
operators can be realized is exactly as decidable as it is for one without them.

A function of [function_quantifiers.md](function_quantifiers.md) is no operator and an
operator no function: `f(x) = f(1) & x | f(0) & x'` holds for functions and is false for
operators. The two must not meet in one rule.

## How it is put together

| file | job |
|---|---|
| `so_link_operators` | reads types, applications, constants and written operators of a parsed text |
| `so_link_terms` | the terms over functions that this leaves to `so_link` |
| `so_written` | written operators in the bodies of definitions |
| `so_tau_operators` | the operators and algebras of a formula, for the translation of `so_tau` into `so_ir` and back |
| `so_operators` | the rules that remove the operators of a block of quantifiers, in a table for the loop of `so_rules` |
| `so_types` | decides closed sentences over atomless algebras |

The way of a formula: `constant_operators` and `link_operators` when the text is read,
before `link_functions` and type inference; `eliminate_operators` when the definitions have
been applied (`nso_rr_apply`), and again as the first step of `anti_prenex`. A formula without
definitions passes `nso_rr_apply` for its operators alone, also when a program gives it to the
library (`prepare_decision`): what comes after takes a call for one that no definition
applies to.

**An application becomes an atom.** `h(t)` in an atom is replaced by a name `@vN`, and
`@hemi(@in(h@d, t), @out(h@r, @vN))` says what it names. The name is bound by `ex` right
around the smallest formula that uses it. There is exactly one such value, so `ex` is
right under a negation, too.

What t reads was read by the comparison `h(t)` stood in, and a comparison is decided by its
reads where a step does not exist: over finite traces, and where a starred read falls before
step 0. So the conjunction that says what `@vN` names carries the mark of a condition
(`condition_of_comparison`), and whoever decides comparisons by their reads counts those behind
a name with the ones beside it (`comparison_reads`). The constraints are written before
`eliminate_operators` runs: after it no comparison says what it was asked about.

A single comparison can stand for the whole chain of names only when it uses
every value, directly or through another value. A predicate can drop an argument,
or use it in several comparisons. Each comparison then gets its own constraint.
The definition of the value is required only where its reads exist. Otherwise a
second pass would take a comparison in that definition for one the user wrote.

A name has the value of one step. A call stands for its definition with the argument in place of
the parameter, so where the definition has a temporal operator the argument is read at other
steps: `p(h(o1[t]))` with `p(x) := G (x = 0)` is `G (h(o1[t]) = 0)`. No name outside the call can say
that. There a written operator stays a term, the call `@step`, as in the definition of a term, and
is named at each comparison once the calls are written out. A bound operator needs a
choice for the whole trace. The fixed point of a recurrence folds
its comparisons before anybody sees which of them read the argument, so over finite traces it
is refused for a name that stands for another step, as for a stream there.

An indexed term recurrence can carry the same `@step` until its arguments
are known. With constant blocks, values and argument, `step_definer` tests
each block's intersection with the argument and joins the corresponding
values. An undecided intersection stays with its step for the enclosing
comparison. Expanding a symbolic step by Boole's rule could lose the
distinction between a proper part of a block and its complement.

The type of `@vN` can be told by the formula around its quantifier, so the type inference
opens no scope for it, and no two quantifiers may bind one such name. In one text they do not.
But the inference also reads several texts as one tree: `%1` and the formula it stands in, a
command and the braces of its constants, definitions over finite traces. `value_names_apart`
gives each quantifier there a name of its own. Without it `sat %1 && (all y ..)` gave y the
type `bv[1]` of a value in `%1`, and T where F is right.

`@in(h@d, t)` and `@out(h@r, @vN)` have one type each, which is how an argument without a type
gets that of the domain. `overflow off` gives each argument of a call a type of its own, and has
to leave out the reserved calls: `ex h:hemi<bv[1],sbf> ex x ..` over an x of type tau, which has
more elements than 0 and 1, was T where F is right.

In the definition of a term a written operator is the call `@step(p, a, .., t)`. Calls of that
name share nothing, so no type is recorded for the name: with `ff(x:bv[1]) := hemi(..)(x)` it
would give its type to the operator in every other definition of the command.

**Applying an element constant.** A constant of type `sbf` has one value
at its depth. Like a variable it uses `@letters`. A call with k arguments
substitutes them simultaneously for `x1` through `xk`. Shorter calls leave
the remaining letters in place, and the bare name denotes the whole value.
The parts of this element at the first k letters are independent of those
letters. This is the restriction that distinguishes it from a function of
type `bf<sbf>[k->1]`. Inference or the caller of a stored rule can supply
the type of a call kept as `@adjacent`. For an algebra without letters,
`element_at` keeps the argument reads and returns the element itself.

The parser marks a parenthesis touching another as a possible application.
`linker::applied_element` recognizes both `(a:sbf)(x)` and
`(<:c>:sbf)(x)` by the type on the name. The usual application rule
puts a trailing complement on the result. A space or an explicit `&`
keeps the product.

At each quotation depth the declaration check includes explicit element
uses and the head of a linked letter substitution. A linked table stores
its head as a variable of the result algebra. Counting that variable
again as a scalar would give the table two types. `constant_uses` reads
the head once and descends into the actual arguments. An untyped adjacent
call can still take its kind from a caller or another reached rule.

**A constant operator is removed from the text.** Each `<:r>(t)` becomes a constant `<:r(t)>`,
and one sentence is added: `ex r (r(t1) = <:r(t1)> && r(t2) = <:r(t2)> && ..)`. It is a
conjunct of the formula of `sat`, `run` and the like, and the premise of that of `valid`.
Beside semantic operators it is joined by `&&&`, or its complement by `|||`. Over a domain
`bv[n]` the constants are the n values at the elements with one bit.

A rule can apply a constant to its parameter. Keep its kind and name on
the call, as in `@hemi<:h>(x,0:sbf)`. The zero carries the algebra through
inference. After substitution, `name_operator_images` gives each image an
element name containing the kind and the complete escaped argument. A
round, a quotation and a definition can all supply pairs to one graph.
The tree cache holds the arguments while available. The name also carries
the text needed to recover an argument after collection or a read back.

Each block of a step operator contributes its image `y` when it meets
the argument and zero otherwise. `operator_linker::chosen` binds the
contribution `z` in the range of the step. A substituted image carries
a type ID on its term. A newly built extremum still has the written
range on its zero or one. Inference can then read `z = 0` before `z = y`
without defaulting `z` to `tau`. The usual printer for constants writes
the image with its element type, as in `<:c(@hemi:#b01)>:bv[2]`. The
bits in the name identify the argument. The type belongs to the result.

When a finite word domain and an element range differ, the linker can
form these pairs before substitution. Each block carries the word type
and each image carries the range type. The number of digits after
`#b` recovers the domain even after a quotation has been lifted into
a run. A hemi or xhemi permits arbitrary columns. A hom requires a
partition of one, including when just a subset of its images remains
after simplification.

An open formula in `normalize` or `qelim` has no polarity for an extra
premise. After expansion, `open_hom_columns` sees the columns of the
caller and every reached rule together. For each hom on a finite word
domain, start with all of one remaining. In increasing order of the
observed atoms, intersect each parameter with the remainder and remove
that image. If every atom occurs, give the last one the whole remainder.
Otherwise a missing atom can take the rest. The images are disjoint,
extend to a cover of one, and are unchanged on every legal assignment.
The partition is formed once on the expanded expression. Decisions and
revisions still have their graph at the depth where the choice is made.

Fix a depth and an assignment to all element names at that depth. For each
operator collect every pair of argument and image, following arguments
that themselves use images. Write D for the conjunction of the conditions
that each graph extends to one operator of its declared kind. A choice of
operators yields such an assignment. Conversely, choose an extension of
each graph. Induction from the innermost application out gives exactly the
assigned values, even if different argument expressions turn out equal.
Thus witnesses satisfy `D && P` and counterexamples satisfy `D && !P`.
Putting D inside a negation would let an impossible assignment witness it.

`operator_domain` builds D with the same existential graph and elimination
as a direct command. For a program set, intersect the whole expression with
D after preparing the literals. A complement applies only to its operand.
Two different image names alone do not justify splitting an intersection.
The zero test of a literal seeks a realizing program and its one test seeks
a violating trace. These choices depend only on the local question. An
outer `valid` says nothing about which question a quotation asks.

The name of a constant is local to the depth of its use, including a use
through a definition. The linker collects the kind and both algebras
with the function declarations of that depth before it resolves an
application in any block. Each block keeps its own applications until
the question about the sets determines which images share a graph.
A nested specification is a separate value. Lifting
an update into a run brings its applications to the running depth. Include
the pairs already chosen there before substituting the stored values.
This tests extension even if the old and new arguments are different.

**Moving arguments after substitution.** A constant is chosen before
the first input. A finite domain supplies columns. Over an infinite
domain, a guard on a total argument at the same step can restrict it
to finitely many fixed terms. Both reductions work inside an operand
because they keep the images available for the rest of the question.
Direct applications in runs and quotations wait for the same guard
analysis as applications supplied by definitions. For example, a guard
can fix the image of one to zero. A later update must respect that
image even if the zero map alone would have witnessed the first rule.

An application of a constant reads exactly the arguments supplied to it,
even while its type is pending. The temporal checks follow those arguments
through `@adjacent` and its complemented form. Thus `h(<:c>(0))` has a
fixed argument and `h(<:c>(i1[t]))` still reads the current input. A
definition within an argument can hide further reads, so it still blocks
the same reductions.

For a complete decision `nso_rr_apply_to_run` passes the place of the
operator laws through expansion to `name_operator_images`. A conjunct
asks for a witness and a premise asks whether every choice works.
`rigid_map::reduce` sees the same formula as for a direct application,
including negations around calls and fixed observations in the caller.
When the formula grows with a hemi, its greatest map (one on every
nonzero argument) witnesses it whenever any map can. The zero map is
the test for every choice. For a decreasing formula exchange the maps.
With prescribed images the greatest extension can still settle an
increasing witness or a decreasing universal test. The step operator
used for an extremum keeps the reads of its argument.

A round or quotation can still be negated or combined with another
operand. An earlier named image of the same operator is invisible to
the direction test. In either case keep the graph. An equality guard
can fix a read inside an argument. For example, under `o1[t] = 1` the
argument `o1[t] | p` is one. The guard must cover every alternative
on which the comparison matters, at the same step. A moving read left
over after the guard and column reductions still needs a whole question.
The same refusal applies when the full
question has no applicable bound, including general moving applications
of a hom or xhemi. A Boolean function instead has its fixed corner
table even over an infinite element algebra.

In a run, read the guards on the whole expanded rule first. If they
cover every call of a name, keep its named images. Under `o1[t] = p`,
`r(o1[t]) = 0` commits just the image that `r(p) = 0` commits. Both
allow a later revision asking for `r(p') = 1`, witnessed by the block
`p' -> 1`. In `this[t]` the images remain symbolic. Two operators can
share a guard even if revision later separates the clauses. A rule
that gives way on part of the inputs uses the same symbols in its
condition and in the part that stays.

If calls remain unbounded, a whole-map witness for play still cannot
be used as the operator of every member of a quotation. A run that
reads `this` itself or hands such a reader to `u` is refused before
play in this case. A later request to introduce such a reader is
declined at revision. The diagnostic names the operator that still
needs a guard. A value kept at its own depth has its own choices.

The run keeps the zero and greatest hemis as one block each, respectively
`1 -> 0` and `1 -> 1`. A lifted update reads a new argument at that block
in `operator_domain`. For a greatest extension the run keeps the prescribed
graph. New images must be jointly attainable by an extension and bound
the corresponding images of every extension from above. To see why a
greatest extension exists, partition the domain by the finitely many
prescribed arguments. Give each nonempty cell the meet of the prescribed
images of arguments containing it, with empty meet one. Send any argument
to the join of the weights of the cells it meets. This bounds every
extension by monotonicity and agrees on the prescribed arguments whenever
an extension exists. Neither test enumerates the domain.

An update enters the run's depth when applied. This holds for a call
of a registered definition and for an update delivered by a previous
update. A nested quotation still has its own choices. Even a run writing
`u[t] = 0` can receive a revision through the library.

To print a hemi, partition its arguments into disjoint cells. On a cell
inside at least one argument use the meet of the images of all arguments
containing it. This includes the actual image of the cell by monotonicity.
For each supplied argument the union of the new images therefore includes
its prescribed image and lies inside that image. The outside cell can map
to zero. A single argument needs just one pair.

**The elimination** goes from the innermost quantifier to the outermost. `all h phi` is
`!ex h !phi`. For the block `ex h ..` it narrows the scope first (over `||`, and over `&&`
where the members share no operator), then takes the first of these that applies:

1. *One direction.* Every application of a `hemi` only helps when it shrinks: h is 0. Or
   only when it grows: h is 1 at every argument but 0. The direction is read with each
   application that is in no argument of another one as an element of its own. In
   `h(1)' & g(h(1))` the first h(1) wants to be small and the one inside wants to be large,
   and g can move its value anywhere, so replacing both at once would show neither.
2. *Values.* No variable bound by an inner quantifier sits in an argument. The values
   h(t1), .., h(tn) get names y1, .., yn, and h is replaced by the condition that some
   operator has these values.
3. *Types.* The same for a closed sentence over atomless algebras, without writing the
   condition.
4. *Columns.* The domain is finite: h is given by its values at the atoms, whatever the
   quantifiers. This comes first when the condition of 2 would be long.

What is left is refused.

## The condition on the values

Some operator has h(t1) = y1, .., h(tn) = yn iff *what the arguments satisfy in the
operations of the kind, the values satisfy*:

| kind | for all | condition |
|---|---|---|
| `hemi` | j and sets I | `t_j <= U_I t_i  ->  y_j <= U_I y_i` (for the empty I: `t_j = 0 -> y_j = 0`) |
| `hom` | sign patterns a | `t^a = 0  ->  y^a = 0`, where `t^a` is the meet of the t_i or t_i' |
| `xhemi` | sets I | `S_I t_i = 0  ->  S_I y_i = 0`, S the ring sum |

This is necessary, and it is enough in *every* pair of Boolean algebras, finite, atomless or
other, which is why one piece of code serves all of them.

The condition has up to n 2^(n-1), 2^n and 2^n clauses. Those that others imply are left out, and
arguments that are 0, 1, equal, disjoint or below one another are used. Past
`operator_options::written` clauses the index set I is a quantified variable instead: for
each i a selector `s_i`, which is 0 or 1. The size then grows with n and not with 2^n. This
switch chooses a form and never refuses.

## The sets of types

For a closed sentence `ex h.. ex x.. phi` over atomless algebras the condition need not be
written. A *type* says for each variable and each value h(t) of one algebra whether a point
lies in it. Tau asks phi about sets of types and not about elements. It starts from all types
and removes those that an equation or an operator rules out, until nothing changes. What is
left decides the sentence. With a for the bits of the arguments t1 .. tn in a type of the
domain, an operator allows these bits v of the values:

- a `hemi` the union of the a below v,
- a `hom` one of the a,
- an `xhemi` a sum modulo 2 of some a.

The sets are decision diagrams, so the number of applications does not enter as 2^n. For `hemi`
this is the usual decision of the description logic ALC with a set of axioms, whose problem is
complete for exponential time: no method is fast on everything.

A finite algebra has a fixed number of points, so the method is not used when one takes part.
`ex h:hemi<sbf,bv[1]> ex a (h(a) != 0 && h(a)' != 0)` is false, and the sets would say true.

A `hom` from an atomless algebra into a finite one leaves whatever quantifiers stand under it.
It reads its argument at as many points as the range has atoms. A formula cannot name a point,
only a nonzero element around it on which the names met so far are 0 or 1. Such a part stands for
the point, and a quantifier over a name takes a smaller one. Where no quantifier of the other
kind follows, no part is needed: what is not 0 is not 0 beside the points as well, so an equation
has to hold at the points too, and nothing else is asked. The homs of a block share their points,
since two of them can be equal.

## Why it is done this way

**What is refused cannot be decided.** With two operators of one kind from an atomless algebra
to itself, a block in which a variable of `all` reaches an argument is undecidable. This holds
for each kind. A `hom` into a finite algebra is not concerned.

**The refusal looks at the shape of a block, never at its size or its surroundings.** What
Tau accepts has to be closed under negation, `&&` and `||`, or values of type `tau` would
not form a Boolean algebra. A block `ex h ..` is an argument of these connectives as a
whole, and `all h` is judged as `!ex h !`, so a block that is accepted alone is accepted
everywhere.

**A bound argument of a constant.** Its block is the whole specification, which grows when
two of them are combined. `ex x (x != 0 && <:r>(x) = x')` alone could be decided. Its
negation says something about all x, and with it one is in the refused shape. The fixed
image reduction over an infinite domain excludes a bound variable even under `ex`.
For a stream argument the reductions above can sometimes establish one choice for
all steps.

**One operator per trace.** The quantifiers in `all h G` and `ex h F` commute.
For `ex h G` or `all h F`, split the clock at each change of a constraint.
When the operand of G is forced true except at most one step, the map
chosen at that step works for the trace. The dual for F uses false.
Otherwise a decision may use sufficient and necessary bounds. A winning
fixed map suffices, and losing even with local choices rules out a win.

There is a further sufficient condition for `ex h G P` with current reads.
Give the program another input k. Whenever k is nonzero it must satisfy P
with a local hom that sends k to one and gives each observed argument
either zero or one. Start k at one. After the step intersect k with each
argument sent to one and the complement of each sent to zero. This finite
meet still maps to one. The next k can therefore be chosen from the past,
and the descending sequence generates a proper filter. An ultrafilter
extending it gives precisely the observed answers on the whole trace.
Its characteristic function into the two endpoints of the range is a
hom, hence also a hemi and an xhemi. Losing this stronger game proves
nothing. `trace_bounds::descending` requires the operator binder at the
root of the whole question after removing outer negations. It accepts
`ex h G P` and the dual `!(all h F P)` with the corresponding polarity.
It supplies no bound for a conjunct on its own.

**Attained joins and meets.** A monotone map carries an attained maximum
to a maximum and an attained minimum to a minimum. An element ranges from
zero to one. So does a function evaluated at a fixed tuple, since the
two constant functions attain the endpoints simultaneously at every
tuple. A complement exchanges the bounds. For a meet or join of two
expressions the chosen endpoints must agree. At that common choice a
single zero factor makes a meet zero and a single top summand makes a
join top. The dual claims need both operands. For an xhemi only an
attained zero is enough by itself. Parity on two bits sends both atoms
to one and their join to zero. The linker keeps the term binder at the
argument until type inference has checked the original application.
An address at another step is still read by the comparison. A typed
constant table carries the same address reads through `element_at`.

**A pass of its own, before the functions.** The alternative was to add operators as rules
to `so_eliminate`. Every rule there may use `f(t) = f(1) & t | f(0) & t'`, so each would need
a test that it has no operator before it, and one forgotten test is a wrong answer. Now no
rule for functions ever sees an operator. An application of a function is to this pass a
term that it does not read, so `h(f(x))` needs nothing special.

**The atom and not a term node.** Type inference merges everything in an atom into one type,
and an operator has two. The arguments of a predicate are typed each on its own, so
`@in(h@d, t)` and `@out(h@r, y)` get the types of the domain and the range without a change in
the inference, but for the names of the values, which live in the scope around their
quantifier.

Check the declaration before opening any table. Bind its parts after reading
the body, since an annotation on a call can supply a missing result base.
For a substitution or a kernel, either side can supply the common base.
For a table of functions the
points at which the argument is evaluated have the type of the domain's base,
even when the only test at a point is equality to zero. A written kernel takes
its coefficient type from the declared algebras. When testing membership in
`sbf[n]`, the same argument positions count as when evaluating the kernel.

**`gh`, `lh` and operators on functions are no new kinds for the engine.** A `gh` is a tuple of
functions, an `lh` one function of k + m arguments, its relation. A function of k arguments over
B is a table of 2^k elements of B and every operation goes point by point, so a `hemi` between
functions is a union of `hemi`s between the bases, one for each pair of points; a `hom` is
one in which the parts at different points of the domain are disjoint and make 1 together. The other
way, the conditions above on the function algebra itself, is right as well and shorter to
state. It would need zero tests of functions in this pass.

**Two axioms.** `all x g(x) <= h(x)` and `all x x <= h(x)` have a variable of `all` in an argument
and are accepted for the hemis of one block. They rewrite away: the hemis above g are exactly
the unions `g(x) | b(x)`, those above the identity the unions `x | b(x)`. The block is split on the
truth of each such sentence, and one that fails is about some x. This doubles the block for each of
them. They are looked for before anything else, on the text as written, because the shape is
what is recognized. The types are known later, and a sentence that is gone says nothing of
them: `all x:bv[2] x <= h(x)` was accepted for an h on `sbf`. So the block as it was written
stands beside its cases, `(block || T) && ..`, until its types are inferred (`without_typing`).

**Written operators are defined where they stand.** `hemi(p -> a, ..)(t)` is the union of the a
whose block meets t: for each pair a name z with `p & t != 0 && z = a || p & t = 0 && z = 0`.
There is no written `xhemi`: with `p` cut into two parts, the ring sum of the values at the
parts is 0 and the value at p is a, so it is additive only on blocks that are atoms.

## What must stay true

- No operator reaches a rule for functions. One that is left after this pass is an
  error with its name, not a formula.
- Each step is an equivalence in every pair of Boolean algebras. `so_types` is the one
  exception, and it tests that its algebras are atomless.
- Union, inclusion and ring sum are written with `&`, `|`, `^` and `= 0`. `<=` on `bv[n]`, `n > 1`,
  is the order of numbers, and an atom with it is not read as one of the algebra.
- An accepted block stays accepted when its formula is negated, joined with others or grows.
  A new rule that accepts more has to be checked for this.
- A direct command reads the constant before splitting either side of
  `&&&` or `|||`. An application still waiting for its arguments names a
  value when they arrive. Only the complete question restricts the choices.
- What is known of a constant is a conjunct of a formula that is decided or run and a premise of
  one that is asked to be valid. A command says which by its name. A specification file and a text
  given to the library say it by `get_options::operator_facts`; without it a constant operator is
  refused, since the caller could still do either.
- `valid φ` with the values of a constant operator is decided as "no model of ¬φ"
  (`holds_operator_value` in `api::decide_valid`). What is known of the values is a premise of φ:
  up to 2^n - 1 implications for n arguments of an `xhemi`. They are conjuncts of ¬φ, and the
  normal form of φ would write their negation out: with five arguments 37 s against 0.3 s.
- What is known of a constant stands beside the `always` of a specification. An application reads
  no step of its own, so that conjunct needs no temporal operator (`timeless_calls`).
- Values that occur twice get one name. Two names would allow two values.
- Equal formulas are one node, so one binder can stand in two scopes: `ex x q(x, y)` below two
  quantifiers of `y`. Before a quantifier leaves its place each scope gets a variable of its own,
  in the tree from the outside in and in the engine by `binders_apart`.
- The name of a value is bound as far out as the variables in its definition allow. Below a
  quantifier over an operator it would be a bound variable in the arguments of that operator, and
  a formula that is accepted would be refused.
- A value containing `/`, `%` or a cast is named at its comparison in either mode.
  Under `overflow off`, a cast that has no value makes the atom false. A quotient
  or remainder at zero is an unknown number. In particular a block disjoint from
  the argument contributes zero for every possible image. Below `all h` a name
  introduced here is a bound variable in the arguments of `h`.
- A name that this pass makes holds a character that no text can hold, and it carries its type.
  The operator in the fact about a constant is the exception: a side of `&&&` and `|||` is printed
  and read again, so that operator is called `h1`, or the first `h2`, `h3`, ... that the command
  does not hold as a variable or a definition.
- A refusal calls an operator and a variable by the names that were written. The tree has numbers
  in their place, so the names of the text read last are kept beside it and found by the order of
  the quantifiers (`names_as_written`). A formula that has changed since is described with the
  numbers, `b4`, as it prints, and so is a variable whose number is also that of another one in
  the formula. Nothing else may read these names. A command reads a second text, its
  specification put together from trees, which has no formula and leaves the names alone.
- The two switches of size (`written`, `before_columns`) choose between forms that say the same.

## What is missing

- A general decision when the two trace bounds disagree.
- Transitive and symmetric hemis.
- The two axioms for constants, and constants from or to functions.
- Printing solutions for operators other than element-valued constant hemis.
- Unindexed recurrences that feed new arguments to a constant operator.
  At fixed arguments there are only finitely many image names. One
  occurrence in every row can use the same name. On an infinite algebra
  even an increasing sequence of arguments can grow forever. For example,
  partition one into arbitrarily many nonempty cells starting with a
  proper part q. A hemi sends each cell to its successor and the last to
  zero, taking the union of the successors of cells met by its argument.
  Starting with q and adjoining the image at each step takes as many
  cells as the partition supplies. This rules out a uniform round bound.
  It does not prove that existence of a stabilizing map is undecidable.
- Mixed directions under `fall` or `fex`. In particular `h(x) & x'` is 0 at both endpoints, and `fex x (h(x) & x')` is
  0 only when h(x) <= x for all x. It would be a condition on all x, as in a formula.
- A constant applied to a call whose definition reads a stream, or a variable that is no
  parameter. The argument is read before calls are expanded.
- A constant from an infinite algebra applied to an argument with `/`, `%` or a cast. The constant
  that names the value does not say when the argument has none.
- The converse and the adjoint of a relation.
- An operator between two algebras in the definition of a term. A definition has one type, that
  of its parameters and of its value, and `@step` stands in it as a call. The definition of a
  formula can hold one. A body that is one call, `K(z) := J(hemi(..)(z))`, holds `@step` too:
  the types say later whether J is a term or a formula. In parentheses it is a formula.
- An operator as the argument of a call that is matched by text, `J(x, x) := T` beside
  `J(x, y) := F`: the text of `@step(p, a, t)` does not show its value.
- A term that stands alone, as in `n hemi(..)(x)`. A value is bound in a formula.
- `h:hemi` without its algebras after `overflow off`. The mode is known during
  inference. At the close of each operator binder its declaration must supply
  the algebra even when a comparison already determined it. A formula typed
  in an earlier command carries its algebras with it.
- The two thresholds are estimates, not measurements.

## Where it is checked

- `tests/unit/test_operators.cpp`: each rule and each form of the condition alone, against
  enumeration of all operators between algebras of one to a few points
  (`tests/unit/operators_oracle.h`).
- `tests/operators_oracle/`: a second oracle, in Python, that shares nothing with the code. It
  reads the text of a command, enumerates over finite algebras and looks at sets of types over
  atomless ones. `gen_suite.py` writes `test_repl-operators_independent.cmake` with it, random
  sentences included.
- A command with a written `gh` is not carried to `tau` as below: x1 and x2 are arguments in it.
- The group `tau` of that suite carries commands over `sbf` to `tau`. Both are countable and
  atomless, so they are isomorphic and the answer is the same. Letters become specifications that
  programs meet in every combination, as `{ o1[0]:sbf = 0 }:tau` and `{ o2[0]:sbf = 0 }:tau`. The
  other cases there are those where a set of programs is not what its formula suggests: `'` beside
  `!`, `|` beside `||`, and the same operator constant on both sides of `|||`.

A mistake that needs two operators, or two different algebras, does not show in
examples made by hand. Add a rule together with a random family for the oracle.
