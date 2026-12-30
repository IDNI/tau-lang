# Quantifiers over Boolean functions

Code: [`src/second_order/`](../../src/second_order). What the user writes is in
the README, [Quantifiers over Boolean functions](../../README.md#quantifiers-over-boolean-functions).

## What it does

`ex` and `all` range over functions, not only over elements:

```
sat ex f all x f(x):sbf = x'        T    (f is the complement)
n   ex f:bf<sbf>[1->1] (f(a) = 0 && f(b) = 1)      a:sbf^b' = 0, that is b = a'
```

The elimination of a function quantifier gives a formula about
elements. A Boolean function of k arguments over B has 2^k
**coefficients**, its values at the tuples of zeros and ones. For one
argument `f(x) = f(1) & x | f(0) & x'`. A quantifier over functions
can range over the coefficients together. Many calls need only a
few of them.

## How it is put together

| file | job |
|---|---|
| `so_link` | brings a parsed formula into the form below, before types are inferred |
| `so_link_operators`, `so_written` | resolve dependencies, bind named images and distinguish a map fixed for the trace from a local choice |
| `so_operators`, `so_types` | reduce operator blocks by direction, finite columns or values, and decide eligible atomless observations |
| `so_points` | expansion at the corners reached by the arguments |
| `so_coefficients` | one set of coefficients for all occurrences of a function in a Tau tree |
| `so_tau` | translates a Tau tree into the small representation of `so_ir` and back; the values of `solve` |
| `so_ir`, `so_ops` | terms and formulas over one algebra, the one walk that rewrites them (`once`, `ir::over`) and the one that reads them (`ir::visit`), substitution, the test "is this term 0", and what is asked of a block of functions and of operators alike: which members share a variable, how far a quantifier goes in |
| `so_rules` | the loop over a table of rules, one for functions and for operators |
| `so_eliminate` | the rules that remove a block of functions, and their table |
| `so_closure` | diagrams for implications between values, elimination for sums of values |
| `so_own` | functions applied to variables of their own: few arguments are enough |
| `so_inner` | remove or shorten the tuple common to whole functions |
| `so_prefix` | the rule for one equation under any order of `ex` and `all` |
| `so_horn_clauses` | the least solution of Horn clauses at a corner and its neighbours |
| `so_horn` | removes element variables where one step is exact in every algebra |
| `so_letters` | an `sbf` variable that is applied (`f:sbf`, no number of arguments) |
| `so_pointwise` | a formula without free functions over an atomless algebra, and some over a finite one, as sentences over {0, 1} |
| `so_cegar` | what is left of a closed sentence over {0, 1} or the bits of a finite algebra, by a SAT solver |

The way of a formula: `link_functions` when the text is read, type inference,
then `eliminate_functions` inside `anti_prenex` after the operators are
normalized and before any quantifier is pushed.

The rules stand in one table (`eliminator::rules`), in the order in which they are
tried: each with a name, its switch, and when it may be tried. A rule sees the block
and says what follows: the next rule, the table from its first row, the end with a
result, or the end without one. The loop (`by_rules`) knows none of them, so a new rule
is a function and a row, and its place in the table is the only decision about order.
The clause rule reads the equation before a decision diagram changes its form.
The next rows narrow the scope of `ex f` so it goes over `||`, leaves out the
conjuncts without `f`, and splits conjuncts that share no function. The others follow,
cheapest first. The file header lists them. The central one is **bounds**: an
equation with one `f(t)` in it gives that value a lower and an upper bound, and a
function between all of them exists when no lower bound is above an upper one where
two arguments agree. `all x (a & x <= f(x) && f(x) <= b)` leaves
`all x a & x <= b`, which is `a <= b`. Where nothing bound stands in `t` the value
becomes a new element `y`, which is its own lower and upper bound. That needs one
element for each application that occurs, not 2^k.

Where the bounds stand at the bound tuple itself and the rest of the formula stays
true when the function shrinks, the function is its lower bound; where the rest stays
true when it grows, it is its upper one. That the lower bound is nowhere above the
upper one stays to be asked. This holds in every algebra and under any quantifiers. The
bound is written out where the function stood, and the quantifiers there stay, so this
comes after the closure rule below, which leaves none. It takes what that rule
cannot read, such as a free function applied to bound variables.

When no rule applies, **opening** a bound variable splits an application
into two cofactors, `f(t(v)) = v & f(t(1)) | v' & f(t(0))`. Open a variable
which doubles the fewest applications. In a decision, break a tie in
favour of a variable masking a term with a call. One cofactor loses that
term. Then try the rules again.

No round count makes the rules give way to the coefficients: every rule makes
the block smaller, so the loop ends. An opening that would leave more than 256
applications (`max_apps`) is not made, and the block goes to the solver or to
its coefficients.

The constant rule for functions and the one-direction rule for operators use
the same two cofactors as bounds. For each occurrence, `ops::polarity` says
whether the smallest value, the largest value, both or neither can replace
it. Each rule keeps the choices that work at every occurrence. They differ
on nested applications. A function inside an argument loses both choices,
while a monotone operator passes its direction on to its argument.

## Where the rules meet

**Resolve calls before moving a binder.** Settle what a call is, its number
of arguments and whether its coefficients are 0 or 1, before a quantifier is
moved: type inference may learn the number from a use and the 0/1 restriction
only later from a definition head. Keep what was settled only for the pass
and the scope that settled it. The dependency walk uses
the visible definition, its arity and fixed index coordinates. A temporal
read in another overload cannot move the argument of this call. A binder
hides the definition of the same name in applications with arguments,
also inside another argument. An empty list always calls a definition.
An indexed definition survives renaming of a local map.

The same walk records partial operations in the bodies a call can reach.
In `hemi(p -> y)(a)` the comparison needs a value for all three terms,
even when `p & a` is zero. Bind a possibly missing y before choosing the
image, inside the comparison that asks for it. Otherwise a missed block
can hide the missing value, or a negation can leave its domain condition
outside. A widening word cast and a division by a known nonzero word
introduce no condition of their own.

**Keep the inclusion and its observations together.** For a shared
universal conjunction, `axioms::narrow` exposes the inclusions it can
represent and leaves the other clauses under their binder. For example,
`all x (x <= g(x) <= h(x))` forces g(1) = 1 and h(1) = 1. The block is split
into the cases of which of these inclusions hold, and in each case the unions
of maps still use a common argument. Impossible cases are dropped; the
original block stays for type inference, and its temporal binder for a later
decision of the whole command. A binder made
by splitting a case cannot be replaced in the user's command.

**One map through time.** A bound operator in `ex h G P(h)` must
serve the whole trace. Choosing a map separately at each step gives
only a necessary condition. See [operators](operators.md) for the
exact cases and the bounds used for a verdict.

A finite equality guard stays in force inside an element quantifier at
the same step. Record its binder depth so an inner use of a shadowed name
cannot borrow the equality. Read an interval with that guard on both
comparisons. A fixed call inside another map's graph needs its image
before the graph leaves the formula. Its other uses, including guarded
ones, must agree with that observation.

For a finite domain and a function result, evaluation at each output
point gives a map into the base algebra. At a varying argument use one
set of columns per output point. For a hom the images of the input atoms
partition one separately at each point. At fixed arguments alone the
graph suffices. A function constant keeps its angle brackets while the
linker treats it as a name, so it and its entries at fixed addresses
still count as fixed arguments.

**Use the operator block that remains.** When removing element definitions,
`endpoints` tests an upper bound at one and a lower bound at zero, including
existential violations. The other factor must be independent of that
argument. The rule covers unions of hemis and the identity at that same
argument. Numeric comparisons stay opaque. After narrowing, splitting and
the unread check, try direction only when a hemi is present. Lift eligible
arguments before choosing columns or named images. A bound argument that
cannot be lifted needs a finite column representation. Otherwise estimate
the direct clauses and selector cost before building columns. For ground
XOR observations, reduce inputs and their proposed images together. A
dependent row with nonzero image is inconsistent.

**Spend work once per function block.** Horn grouping and letter projection
both connect variables that share a literal. For independent atomless
components use their own letter widths. Keep the common width for a
solution, a finite product or a closed block with unread terms. Fixed
different corners need no agreement edge. Symbolic arguments that can
coincide still do. Cache a prefix's shape by polarity, then give repeated
binders fresh names while constructing the plan. The solver is asked
between the short prefix rule and the full one when the block has few free
elements; if it declines, opening a variable is still tried. A changed block starts a new round and can use the
solver and coefficient Horn step again.

## Why it is done this way

**Boolean functions.** Over `bv[8]`, the conditions `f(0) = 0` and
`f({5}) = {7}` are incompatible. Quantifying arbitrary functions on an
infinite algebra is undecidable in general. Quantification over Boolean
functions reduces to quantification over elements.

**Representing functions.** In the tree `f` has the base type B.
An `application` node below a `bf_ref` holds `f` as its first argument.
Renaming, substitution and free-variable collection treat it as a variable.
Only type inference converts applications to definition calls and back
(`infer_ba_types`). The printer recovers the function type from applications.

The node stands where a call stands, so a pass that keeps calls keeps
applications too. It is no `ref`, and a pass that looks for calls leaves out
`second_order::is_application`.

Nested functions are flattened. `F(g)(z)` becomes a function of the
arguments of both. A Boolean algebra `bf` of its own in the pack does not
fit: whether an algebra is atomless is a constant of its C++ type, while
`bf<B>[2->1]` is atomless exactly when B is, and each depth of nesting would
need a type of its own.

**Functions of functions are read back as such over an atomless algebra** (`so_inner`).
Flattened, `all g F(g) <= F(g')` with `g:bf<sbf>[3->1]` gives F four arguments and g eight
coefficients. When every function has the same variables z at its last places, bound right in
front of the equation, the formula speaks of elements and functions of the algebra
`bf<sbf>[3->1]`, and there F has one argument and g is an element. That algebra has no
atoms, as sbf has none, and the question is asked over sbf itself. Over a finite
algebra, or for coefficients 0 and 1, `inner_functions::fewer` keeps the
arguments that are named and one more for each remaining row chosen on its own. An element of sbf that is bound around the equation stops the rule, since it
stands for the constant functions only. What is free and holds z comes back into the answer,
which may have no quantifier over it then; if one is left the formula goes the usual way.

**It runs before the push of anti-prenexing, not as a row of its table of
types.** Anti-prenexing hands a method one clause, after it has split the formula.
A function block split into clauses has its applications multiplied, and the rules
that see one equation under its whole prefix would never see it. So the method
gets the matrix whole, with its inner quantifiers.

**The coefficients are written out last, not first.** 2^k new variables for one
function is the general method and also the worst case. Most formulas that people
write need none: in `ex f all x, y f(x,y) = x & y'` the function leaves without a
single coefficient.

**Rules that look right and are not.** Whoever adds a rule should know these.

- "`ex f all x` is `all x ex y`" holds for one equation, and for a general formula
  it is false. Over `bv[2]`, `all x ex y ((x = 0 || (y & x' = 0 && y != 0)) &&
  (x != 1 || y != 1))` is true, and with `f(x)` for `y` and `ex f` in front it is
  false: the choices of `y` for the four `x` do not form a Boolean function. With
  equations and inequations mixed, the rule `inequations` states what is exact.
- Naming a value *inside* a prefix is exact for a formula with one atom. With more
  atoms only values named in front of the whole prefix are right.
- Building a function out of values is wrong for `sbf[k]`, whose coefficients are 0
  or 1 only. Those functions go to their coefficients right after the first two
  rules.
- "This term is not identically 0" is not "this term is not 0". The zero test
  answers yes, no or *open*, and no rule relies on an open answer.

**One step works in every algebra when at most one inequation meets the variable.**
`ex x (f = 0 && g != 0)` is `f(0) & f(1) = 0` and `f'(0) & g(0) | f'(1) & g(1) !=
0`. Over an atomless algebra the same holds for any number of inequations, taken
one by one. Over a finite one it does not: `x != 0 && x' != 0` has no solution
over one bit, while each half has one. Formulas of the first kind are the *Horn*
ones, and they are common, so `so_horn` looks for them at every step, also behind
a spelling that hides them (one inequation that follows from another is dropped).
A finite algebra then needs no solver for them.

Elements that stand in arguments leave too when equations define each by the
others and one of them lies on every cycle: all are functions of that one,
`x = t(x)` is left, and it has a solution iff `t(0) <= t(1)`. Where functions are
looked for, the step is not taken if it would bring a variable bound further out
into their arguments: the loop over the rules counts these.

Eliminating the outer functions can leave new element quantifiers.
On a closed question, `eliminate_all` applies the Horn step to the
result in either algebra. For example, a single trip around the cycle
can leave `all a,b (a & b' = 0)`. Taking `a = 1` and `b = 0` refutes
it in any nontrivial Boolean algebra. Open formulas over an atomless
algebra still pass their residual element quantifiers to anti-prenexing.

**Horn clauses inside an equation.** In `ex G all x (H = 1)`, each
function must admit coefficients from the whole algebra, and each call
holds universal names. The tuples can overlap in any way. A function can
be called at several tuples, as `f(x, y)` and `f(y, z)`, when all repeat a
name at the same places: the calls then share the value at the tuple of
ones and those at the tuples with a single zero.
If each clause has at most one positive literal among the bound variables
and applications, ask the clauses together at the all-ones tuple and at
each tuple with one zero. The same function at the same argument must
have the same value across these questions. An existential element
between universals has precisely the preceding universals as arguments.

Forward chaining gives the least values at these points. A parameter
term guards a rule on the part of the algebra where the term holds.
The condition returned says that the join of all conflicts is 0. With corner value
`a` and neighbours `b_i`, `solve` gives the function
`a & (x1 | b_1) & ... & (xk | b_k)`. The least sampled values can give
a function larger than the least witness. With at most one negative literal
per clause, start at zero and join the values instead. The reference is
at `eliminator::horn_clauses`. The rule for one inequation above still
applies to arbitrary Boolean terms, and bounds allow any argument tuples
of the same function.

**Private argument tuples.** A function applied only to a tuple of variables
of its own needs one argument, since only the set of its values counts.
`so_own` reduces the arity of functions fixed before the tuples are quantified, as in
`all x1, x2 ex y1, y2 (f(x1,x2) ^ f(y1,y2)) = 1`. The variables of
each tuple must occur only together at the selected argument positions.
Other arguments contribute one cofactor function per bit pattern. Count
the functions together and reserve space for joint values and explicitly
named rows such as `f(0,1)`. The block count must fit in a machine word.
Replace unused arguments by zero. Apply this rule before removing an
outer `ex`.

The same holds for private places beneath another application. A variable
that stands only in the same private places of each function is set to 0.
For an existential variable this needs coefficients that range over the
whole algebra: with coefficients 0 and 1 only, the identity at a chosen
element can be neither 0 nor 1, while its value at 0 is 0 or 1.

**Sums of turned calls** (`turned`, `so_closure`). One equation has the form
`all X P(T) f(X) = u(X)`. The head has unrestricted coefficients, X lists
its input variables once each and T acts by one permutation of those
places, possibly complementing some of them. P is a sum of powers over
the two-element field. The right side can be any Boolean polynomial in
the variables, constants and free elements. Read the calls relative to
one of them and check that all the resulting moves are powers of a
single generator. Two independent flips are
read by the rows for sums of moved calls.

The test visits the corners fixed by the powers of the permutation
whose exponents are its order divided by successive powers of two.
Only an invertible sum P supplies a unique definition for use in
other equations. With a singular sum the other constraints stay
together. For an open projection, ordinary closure gets the first
choice of result. A printed witness can come from the interval,
diagrams or the coefficients.

**Sums of calls moved by offsets** (`odd_sum`, `even_sums`). Each call of the sum has the bound
variables in the same places, each with an offset. An odd number of calls defines the function,
whatever the offsets are: the function is the same sum of the moved right side. The row "odd
sum" writes it into the other conjuncts. An even number of calls, moved by complements, says
less. If a complement c keeps the set of calls, the right side must not change under c, and one
place of the function that c complements is written out. What remains is a sum of half as many
calls. Several sums are taken one after the other, so a function given by its differences needs
one test for each two of them. The row "offsets" comes after "turned", which also reads
permutations but only one sum, over a cyclic group.

For a symmetric Boolean operation on two calls, changing a common bit
from zero to one can simply exchange the two arguments of the operation.
`complementary_arguments` then writes the two calls at zero and one.
Only a term at the root of the tree gets this step when application
nodes are restored. Term normalization can finish without visiting
formula elimination. A rule parameter can still become a missing stream
read, whose star matters at the enclosing comparison. After expansion, `resolve_values`
uses the identity for free coordinates. It leaves quantified coordinates
intact so that `even_sums` sees the original translates, including when
`solve` is asked for the function. The last use, in `with_type_from_calls`,
is a retry for an unresolved free function. There the normalizer has
already tried elimination and can remove a remaining bound argument.

**Values at points under clauses** (`carried`). A clause `f(s) <= f(t)` in which each place of t
depends on one place of s leads from one tuple to another by a signed permutation, and some
places may grow or fall. If one permutation generates all of them, a point leads to another
exactly when one of its powers does so place by place, where a place may grow or fall if one on
its cycle may in some clause. The function exists exactly when no value at a point is above one
that the point leads to. Each comparison stays an equation of its own, since joined they can
have a large diagram. At z the least function is the join of the values at points that lead to z.

**Equations between values of functions** (`so_closure`). In
`ex f (f(s) = 1 && f(e) = 0 && all x f(x) <= f(step(x)))` every value meets another one
through the step, so each variable that is opened doubles the applications, and 12
arguments are 4096 coefficients. For implications a single decision diagram
represents all functions over their arguments. An equation is taken apart into
the part that grows with every value and,
for each value, the part that falls with it and grows with the others. Such a part says
from which others the value follows. All of them together have least functions, taken from 0 on
until nothing is new, and there are functions exactly when these break no part. What
stands under more quantifiers, `all x ex y all z`, is taken in the same way where it has
one value with which it falls, at arguments of x: these are the places from which a
game is won. Some functions may be read as their complements.

Where an equation says only which two values do not go together, it is a set of
implications between values, and the question is whether some value implies its opposite
and is implied by it. The implications are squared, which doubles the length of the chains
in each round: adding one goes round through all tuples, and the least functions would need
a round for each. So a few rounds of least functions are tried first, then the
implications, then the least functions to their end.

When two addresses are related by an involution, try the four output
pairs together before general reachability. At a fixed address the two
outputs must coincide. For one prefixed nonzero requirement, check that
there is no conflict with its mask off anywhere and that some nonempty
region allows it on. Several such requirements over a finite base can
share a bit. Keep all their masks in the same decision. Over an atomless
base the separate inequation rule can split a nonempty region.

If closure declines and the functions inside arguments have few coefficients,
`open_inner` names the coefficients they reach, bound outside the
quantifiers over elements, and tries closure again on the outer functions. Setting every inner row to zero
can prove unconditional success. Any other result leaves all rows free
for the general trial. This trial precedes opening a scalar variable.

For `solve`, try a full-tuple interval first. Use an attainable choice for
an additional inequation. Otherwise request a term from the diagram.
Substitute scalar choices into the term and the remaining conditions.
A candidate for a crisp function must use only bit coefficients. An
unsplit symbolic answer is printed with the original formal positions,
including unused arguments. Expansion at the corners remains available.

The last method is Gaussian elimination for sums in the Boolean ring. For
`f(x ^ y) ^ f(x) ^ f(y) = 0` each corner of x and y gives a linear equation
in the coefficients. Calls at the same arguments use the same column, so two
copies cancel. Each pivot expresses one column in terms of lower columns on
the part where its factor holds. Reduce an incoming row from the highest
column down. Earlier rows can stay as they are.

In `f(x,0,0,p) ^ f(x,0,1,p) ^ f(x,1,0,p) = x`, each setting of x selects
disjoint sets of coefficients, and p is fixed throughout. One row with three
columns suffices for all x and p. A universal variable can stay symbolic
when each function in its equation sees it at a fixed place across all
calls. The method enumerates it if it also occurs in an argument that
varies between calls or in a compound argument. It joins the conflicts
over the symbolic universal variables, leaving a condition on p.

The limit of 2^20 counts the corners actually scheduled for enumeration.
At each corner an argument still depending on parameters can split the
row into parts. A common argument unchanged by grounding needs no split.

Closure reads the prefix and checks the applications before making a
diagram. A constant is a variable here. The test can succeed by different
methods on different cells of the constants. A trial whose diagrams pass 100000
nodes (`closure_nodes`) declines, and the other rules go on.

For a closed request with no unread terms or atoms, try closure and
`open_inner` again after each opening. Decide this at entry,
before any splitting or lifting. A formula with free names keeps the
order that produces its printed projection. A request for a function
goes through `solve_for` separately. During one elimination each trial
remembers its result, including failure, by formula node and set of
typed heads. A different node after an opening gets a new trial.

The result may constrain a free element, including over `sbf`.

Over one bit, a closed prefix can use this rule without any applications.
The operator pass in `expand_calls` leaves it intact. The bit pass in
`run_phases` reads it before negations and quantifiers move inwards.
`qelim` reaches this pass through `anti_prenex`. For `sat` and `valid`,
the bitvector solver can answer the whole question first. On the
normalization route, `normalize_parts` sends time-free parts, including
those under temporal operators, to `normalize_non_temp`. Temporal
`valid` checks for the absence of a trace satisfying the negation.
Any part left by the quick decision goes to `anti_prenex` as for `qelim`. On both routes,
`in_independent_parts` can split an equation under the prefix and
rebuilds the same binders around the result. The bit pass looks under
connectives for the head of each such prefix.

A quantified call on a stream of functions, `all a, b (o[t](a, b) = ...)`, is such a prefix. Written
out, its term selects a different variable at each corner. With k places there are
r = 2^k such variables. On bits, after reading them and before reading the
address, the diagram of the lookup has 2^r possible residual functions.
`in_independent_parts` can read the entire condition at each corner first.
The variables selected can be bound outside this block, as when a question
over fixed steps binds the inputs and outputs in turn. Those choices stay
in the same order around the result.

For a Boolean polynomial, a universal equation and an existential
inequation can be checked at the corners. For other formulas the address
type must have just two elements or the formula must exclude all other
arguments. For example, the identity on `sbf` takes only 0 and 1 at the
corners, yet it can return a proper part of 1.

**Pointwise decisions.** `so_pointwise` reduces eligible formulas to
questions over {0, 1}. The result can express a condition on free
elements, as in `ex x (a & x' = 0 && x & b = 0)` giving `a & b = 0`.
The pass allows up to 256 clauses and up to 256 combinations of free
element and constant values for each pointwise test. A free function
at this stage prevents the test.

For an existential block over a finite algebra, the dependent existence
conditions must fit the available atoms and all but at most one must
be uniform across atoms. Other eligible closed bitvector sentences with
all terms and constants read use a joint game over the bits.

The solver uses CaDiCaL from cvc5 (MIT licence). It proposes functions,
looks for a counterexample and refines the next choice.

**Solver budget.** The SAT solver and `so_pointwise` are compiled only on
Linux with cvc5 in the pack (`TAU_SECOND_ORDER_HAS_SOLVER`). Elsewhere the
rules and the expansion of the coefficients decide alone. The budget
(`decision_budget`) counts work, not time, so the same formula takes the same
way in every such build. When it is spent, the rules and the expansion go on:
a budget chooses a method and never refuses a formula.

**The number of arguments is independent of the method.** The linker
records the arity. A rule that uses only the calls need never enumerate the
coefficients. In an expansion, `at_corners` follows just one branch at an
argument that is already 0 or 1. Repeated occurrences of the same argument
in a call share one choice of bit. The key is a vector of bits, one per
argument. The calls of one function share a coefficient at each point.
In the translation for the SAT solver a coefficient belongs to the
quantifier of its function, wherever it is first reached. Keep a contiguous prefix
by ordinal and use sparse keys for gaps and tuples too wide for a word.
A full expansion can still cost 2^k elements.

**The position of the quantifier determines when the choice is made.**
`functions_over_time_as_elements` writes a function bound across time over
its coefficients at the same quantifier. The temporal passes then see
elements held across steps. It runs after type inference, and again at the
start of `commute_quantifiers_over_time`, since the body of a definition can
bring the operator under the quantifier later. Every pass that lists the values
of such a quantifier begins there: `f` has the type of its algebra in the
tree, and its values listed as elements would be the constant functions only. For `sbf[n]` each coefficient is 0
or 1. This condition restricts the witnesses of `ex` and the instances of
`all`. An applied `sbf` already denotes a single element.

Functions require Boolean algebras. A stream of functions is played as one stream
for each value at zeros and ones (`o1.b0`, `o1.b1`). A declaration registers
those entries in the stream layout. Both the declaration and each application
read the same list of argument bits, first argument changing fastest.
In `o1.b01` the first argument is 0 and the second is 1. A member of a
tuple that is a function has its entries below its own name, `o1.price.b1`,
and the stream layout keeps the member whole for the reads. `adt_stream_rows`
in `adt_flatten.tmpl.h` is the one place that lists the entries for a
declaration. Listing all 2^n is the way for small n only. A fixed
application needs only the reachable entries. A declared output still writes
the function whole, so `add_other_entries` in `io_context.tmpl.h` makes the
other entries outputs of the run, which plays 0 for them. An equality of whole
functions includes all entries, even against 0 or 1. It must be expanded
before a split into independent parts can separate those entries.

**A relation at one step.** The linker keeps the arguments for typing. The
temporal reduction can still treat a whole quantified comparison as one
proposition. Once the reads of the step are known, `step_relations` in
`ltl_aba_data_game.tmpl.h` asks `parts_reader::at_step` for the same corner
conditions used by elimination. It accepts a split with a private variable
per row and the same free reads, delays included. A universal block becomes
their conjunction, an existential one their disjunction. This changes
the data on an edge, leaving its destination, player and clock intact.

There is an earlier use of the same split. After typing and opening
function applications, `separate_table_rows` can expose the comparisons
of a relation between functions before normalization. For example, each
corner of `all x (a[t](x) & b[t](x)) = 0` reads a different pair of
entries. Neither side alone selects one entry. At this point
`independent_step_rows` requires ordinary reads of the current step,
since a missing read can give a whole comparison a truth of its own. For
the same reason nothing below a past operator is split here: in an update
it can speak of a step already played.
The early split of a comparison requires disjoint rows with at least
two stream reads each. The game can also split rows with shared guards
and delayed reads once their start is known.

For one-bit streams the window orders the bits used in several rows of a
relation before its private bits. Each row keeps the bits it compares
together, including copies from different steps. For instance, after fixing
the key, payload and enable, a store compares just the old and new bits of
each untouched row. The key can depend on both players. The order of bits
in the diagram is independent of which player moves first.

The same game may read two quantified stores and a separate comparison
per pair of entries. `step_relations::order_by_links` starts with the
order of the stores, counts each guarded row as one test and adds the
links from the other comparisons. For a union tested against zero it
can count each member separately, dually for an intersection and one.
The existing test for changing order applies to the combined links.
The new order must at least halve the peak count of earlier bits with
a link to a later bit.

**A value kept over time.** On an infinite trace starting at zero, if
`ex f G ([t >= k] -> o[t] = f)` holds, then every coefficient of f is
the corresponding read of o at k. In `temporal_binders::prepare` the
search for a forced value at a clock change combines the Boolean
equations of the step. Two inclusions can fix the same value as
one equation. This applies to individual entries of a function too.
It substitutes into the entire scope, so a change at k+1
can still falsify the requirement. An input guard left at k supplies no
such equation. A different trace can supply a different witness, whereas
a function constant still has one value across traces.

For finite coefficients there is also a reduction before the delay
of forward reads. Let D hold on a suffix, possibly empty. Then

```
ex c G (D -> R(c))  =  G (D -> ex c G R(c))
all c F (D && R(c)) =  F (D && all c F R(c))
```

If the rows have distinct coefficients
and each names its coefficient by an equation, the first choice
distributes over the conjunction of rows. The dual distributes over
a disjunction of disequations. Each inner choice now falls under
`kept_value`, which compares neighbouring values, including its usual
boundary treatment. No step before D has to agree with the first one.
A gap can invalidate this exchange. A coefficient used in several rows
cannot be chosen separately in them.

The function rule selector can call `separate_table_rows` after opening
the coefficients in `as_applications`, before `keep_quantified_values`.
The fixed-step rule above remains available for other scopes and types.

**A function read by an update.** A run can write a quotation at one step
and zero at every other step. The quotation can read a whole function
from the played prefix when revision takes it. A positive assignment
to a single output need only copy the text. In `run_program::normalize`,
`disjoint_update_copies` uses the clock sets of `early_time` to check
that each sample has at most one such assignment. A fixed date always
names the same sample. Two overlapping assignments can force the quoted
set to equal zero or one and thereby constrain a bit of the played
function. They keep the ordinary comparison of values at the move.

A function constant has one constant per corner. The name
includes the argument bits. An application uses `table_at`, so no other
corner is needed for an argument already equal to zero or one. Calls of a
definition and later steps use the same names. The existing depth of an
element constant separates the choices in a quotation from the ones outside.
When solving, a corner from a stored definition is an application of the
function requested by the caller at those bits.

The linker reads the name and the depth of the call before it interprets
the bits. Otherwise `@bf0` and `@sbf0` would let two incompatible
declarations of the same symbol choose independent rows. The expansion
checks the signatures of the reached rules together with the caller,
including the signatures recovered from stored corners.

The command reads the source of each quotation in `tau_constant_bodies`.
Before joint stream typing, `constant_operator_pass::read_kinds` collects
function and operator declarations at each depth from those sources and
the definitions they call. This uses the text before linking because a
parenthesis might already have become a product, or an argument list
with several entries might still lack its declaration. The second read
and the typing of each value use the collected types for that depth.
Only types pass between blocks. Separate nonemptiness questions may
choose different functions.

A rule written before the type is known holds `<:c>(x)` as `@adjacent`, with the prime
recorded separately. The type determines how to apply the constant. A written `&` always means a product. A comma in the
argument list permits a direct call of a function of several arguments,
which uses the same coefficients in the same argument order as a parameter.

**The argument of a call says what kind of function it is.** A parameter is a
function when its head writes a type of functions. Its variable has the type of the
algebra, as everywhere, and the node `ref_arg` around it holds the number of
arguments and whether the coefficients are 0 and 1 (`function_kind`), in the head and
in every call. The expansion compares these nodes, so a call with another kind of
argument matches no definition: it is refused and never read some other way. The
linker finds most of these calls first and says what to write. A name that is bound
without a type gets the kind and the algebra from the head. A step can
inherit a parameter's kind and algebra from a preceding compatible start
of the same recurrence. Otherwise a parameter without a type is an
element, also when the body applies it, since `a(0)` has a meaning for an
`sbf` element (below). The alternative was to let the calls decide, and then one
call could change what a definition says for another.

A term, as in `d(f | g)`, is refused: only a name can stand where the body applies its
parameter, and `ex h (h = f | g && d(h))` says the same. A function with several
values needs nothing of its own, since `src/adt` makes it several parameters.

Until the call is written out nobody knows how the function is used. So
`expand_functions` leaves its quantifier, `anti_prenex` leaves the whole formula, the
readings of a call at 0 and 1 leave it alone (`given_function`), and around a temporal
operator its values are not listed (`enumerable_binder`).

**A function with several values is several functions.** `f:bf<B>[n->k]` is a tuple
of k functions `f.r1`, ..., `f.rk`. `src/adt` takes it apart with all other tuples,
before anything here reads the formula, so none of this knows of k.

**A free function follows the same rule as a free element.** Decisions and runs
require a closed formula. `spec_free_variables` collects the free names together
before simplification, including those in definitions the formula calls. `solve`
gives values to the free names. `n` and `qelim` leave them free. In
`ex b:sbf g:bf<sbf>[1->1](b) = 0` the element goes and the condition on g is
`g(0) & g(1) = 0`. The same elimination handles applied elements of type sbf
(`CALLS_AT_CORNERS` in [anti_prenex.md](../../anti_prenex.md)).

**A name with neither a definition nor a type.** At first each call is
read as one unknown element, a letter. Assuming a Boolean function immediately can equate two
rounds of a recurrence that a later definition distinguishes.
`with_types_from_calls` retries for one name at a time if a quantifier
remains over an argument, including in a temporal scope. If the
quantified argument still crosses time, `normalize` reports the
problem and `qelim` can leave a partial result with a warning.
It checks all calls of that name together. When an answer in history
uses a free function that now has a definition, `functions_as_defined`
checks that definition against the Boolean function type.

`calls_at_corners` records the argument positions reached by bound
elements. Equal terms and complements share a choice. When fewer
bound elements than distinct terms occur and only Boolean operations
act on those elements, it can split on the elements instead. A call
without bound elements need not expose more coefficients than its companions.

**A call can be a coefficient.** In a Boolean term over words,
`is_pure_term` reads a call as one coefficient when the whole call is
free of the block being eliminated. The same applies inside a fixed
sum such as `f(0) + a`. Only a Boolean function can be expanded at
its corners. With `a = f(0,c)` and `b = f(1,c)`, the formula

```
ex y:bv[64] (f(y,c:bv[64]) = 0 && y != 0)
```

holds exactly when `a & b = 0 && b' != 0`. The largest possible `y`
is `b'`. This works at every width, and negating the condition gives
the answer for `all y:bv[64] (f(y,c:bv[64]) != 0 || y = 0)`.

The diagram keeps the calls themselves. For instance, `f(0,c)` and
`f(0,d)` must agree on every bit where `c` and `d` agree. Projection holds
for each fixed interpretation of `f`, including when an argument calls
`f` again. The bit sweep cannot read these leaves, so `query_or_rewrap`
keeps the problem symbolic. When inequations compete for bits, `qelim`
counts their possible witnesses with the same coefficients.

**A name with a definition is called, never solved for.** This holds for any number of
arguments, so that `f(x)` has one meaning in a session. A call with the wrong number
stays the error it is in every other command, and does not turn into an unknown.

**A function variable has no default algebra.** `solve f(0) = 1` is
refused. The retry in `with_types_from_calls` happens later in
normalization, after an element can already have the default type
`tau`. In `n all x ex y f(x,y) = 0` those arguments supply the algebra.

**`f < g` means less at every argument.** `f <= g` is `all x f(x) <= g(x)`, and
`<` is read the same way, so it says more than `f <= g && f != g`. Functions with
bitvector values are compared as unsigned numbers, as single values are.

**`f:sbf` without a number is an element that can be applied.** Its letters `x1`,
`x2`, ... are the arguments and other letters stay, as when applying an element whose
value is `{x1 y}:sbf`. So `f(0)` never holds the letter `x1`, and
`ex f:sbf f(0) = a` says of `a` that it does not hold it, which is `a(0) = a(1)`.
The first application in the answer carries the type, `a:sbf(0) = a(1)`. A stream has
its step before its type, so every application of it carries the type. The grammar
reads `x:bv[8](y)` as an application. It gives the word x. With
`x:bv[8] (y)` or `(x:bv[8])(y)` it reads a product. In `(a:sbf)(y)`
the element takes the argument. A term touching `(0)` is always
applied (`bf_at_zero`). The linker refuses a term that cannot be
applied and suggests `& 0` for the product. `takes_arguments` checks
the name for `a(0)`, `a:sbf(0)`, `(a:sbf)(0)` and `a:sbf(0, 1)` alike.
For an element parameter, applying it can determine its algebra when the head leaves it out. The first argument of
`@letters` is the parameter itself, or the stream. Expansion substitutes the caller's
term there, and `resolve_values` reads that term at the given arguments. A name with
a definition still names a call.

For `fex` and `fall`, the join or meet is pointwise. The variable is an element or, bound
with a type of functions, a function: at a point of the algebra both give a bit for each
tuple of arguments. `quantify_letters`
takes the two cofactors at each distinct call, processing outer calls
first. Equal argument tuples must receive equal values. A conflicting
choice contributes 0 to a join or 1 to a meet. Shorter calls retain
the remaining letters, and a bare element retains them all.

The constant zero and one functions attain their endpoints at every
address, even in `f(f(0))`. Moving a join or meet through an operator
still needs preservation of the corresponding endpoint and a total
address. Keep the function binder on the call for type and arity checks.

An element or stream read from outside the block has fixed values at
these points. A bound element has a variable at each point. Only a
shared bound value carries the split from one atom to another. A term
outside the block can itself be read at the points. Inside a term the
translation leaves intact, the tree expansion reads each coefficient
with the argument letters set to zero.

When the projected element is a free function entry, the printer gives
it one local name in the Boolean formula at that step. For example,
`ex b1:sbf (b1 = g:bf<sbf>[1->1](0) && b1(0) = b1(1))` tests whether
the entry at zero is independent of the first letter. The equality
fixes b1 uniquely and g stays free. A second argument list on `g(0)`
would ask for another function application.

In an atom where every application uses the same coefficients in every part,
only letters in the constants can distinguish two parts. This includes
functions with bit coefficients and bound projections of the full split
width. Keep one assignment per restriction to those letters,
filling unused positions with zero. This removes repeated conjuncts of a zero test and repeated disjuncts
of a nonzero test. The cache includes the positions, since two atoms
can share a subterm and use different letters. An ordinary element, a
shorter projection with separate coefficients, an outside parameter
or an opaque term still gets the full split.

A call on a stream of functions names an entry only when the arguments can select it.
`stream_at` uses the same corner expansion as a function constant. Each
fixed bit selects one branch and every occurrence of an equal argument
selects the same branch. The row name still spells all address bits.
The fixed factors of one stay until inference checks their written
types. This applies to both ordinary rows and rows restricted to bits.
The outer join of a lookup with open arguments carries the mark
`stream_choice`. When reading an offer, a missing entry outside all
such joins is needed for every value of the bound variables. In
`x' & f(0) | x & f(1)` both written calls read their entries. In
`f(x)` the address decides which entries are needed. When the run
supplies part of a comparison and another required entry is missing,
the comparison's missing truth is shared across the binder.

**Functions that stand in each other's bounds leave together.** In
`all x f(x) ^ g(x) = x` both bounds of f hold `g(x)`. Taken one after the other, each
function writes the rest of the equation twice, so the work doubles with each of them.
Their values at x get names in one step instead. Where only one bound holds another
function nothing is written twice, and they leave one by one.

## What must stay true

- A constant function still takes arguments. Keep even an application of
  `0` or `1` until `resolve_values`, so that type inference sees the arguments
  and a comparison keeps the stream reads in them.
- Equal formulas are one node, so one binder can stand in two scopes: `ex x q(x, y)` below two
  quantifiers of `y`. A step that takes a quantifier out of its place once for each node would give
  both scopes one witness. `binders_apart` gives each its own variable first; `lifted` runs after it.
- Every rule is an equivalence, in every algebra unless the header of
  `so_eliminate.h` says otherwise. Each rule listed there has a flag in
  `elimination_options`, so that a test can run it alone against the oracle,
  except `flatten`; `bounds` has a flag for each of its arguments (`naming`,
  `tuple`, `pairs`, `pinned`, `inequations`), `turned` shares the flag of
  `closure`, and `inner calls` that of `open`.
- No binder of the representation stands in the scope of another one of the same variable.
  Substitution never captures because of this, and only this. Two binders beside each other can
  share a variable: `all z` goes to both sides of `&&`, and `so_inner` binds one tuple again at
  every atom. A step that takes binders out of their places gives each its own variable first
  (`binders_apart`), except a function and one that a term not read holds, which cannot be written
  with another name. So `lifted` leaves its quantifier in place while another place binds the
  name: free and bound at once, it would send the whole block to its coefficients.
- A text has no such rule. When `so_link` applies a term, `(fex x f)(t)`, the argument moves
  below the binders in the term, and one whose name t uses gets another name before
  (`binder_apart`).
- A function variable is never read as an element. It may hide in a term or an atom
  the translation does not read (arithmetic, a cast, a call); such a block is left
  to `expand_functions`, which writes the coefficients into the tree and is exact
  in any context.
- A function variable inside an application, or given to a call, is no element: a
  pass that puts 0 and 1 for the free variables of a term has to leave it out
  (`is_function_in`).
- A pass that builds the argument of a call anew keeps the data of its `ref_arg`.
- Functions are recognized after declared types are resolved and before types are
  inferred. A quantifier settles the meaning of an application with
  arguments. A call such as `c()` still goes to the definition of `c`.
- A function type written on a free name or inferred by comparison holds for the
  expression. The linker reads its applications as it does under a quantifier.
  The printer puts a non-default type on the first free application.
  For `tau` the result annotation can follow the argument list.
  Only `solve` marks a function to give it a value even
  when simplification drops the last application.
- After expansion at the corners the applications can be leaves of a term
  BDD. Both `discharge` and the count of competing inequations require
  that no variable of the block be hidden in a leaf.
- A plain call in a history entry or definition can still get a definition later.
  For `solve`, `read_free_functions` applies the definitions and links the remaining
  calls before anything gets a default type. A call
  already typed by its context gives its algebra to the new function variable.
  An enclosing operation can already be typed and need no further inference.
- `f = h()` for a definition `h` is read at the arguments only when `h` is expanded
  (`resolve_values`), so that it means what `f = {...}` means with the value written.
- `solve` puts the functions it found back into the formula as written, reports an
  internal error when that is false, and warns when it could not check it. Keep the check: it covers the
  translation, which the tests of the engine never see.

## What is missing

- A function constant can fail to take a pair as two arguments.
  A function in a tuple stream can fail to take two arguments
  without its type at the call. The questions marked `open` in
  [functions_by_reading.txt](../../tests/repl/regressions/functions_by_reading.txt) show both.
- A call of `sbf[k]` with k varying arguments can still reach all 2^k
  coefficients.
- The solver is asked first when a plan would name more than
  16 values. That number is an estimate, not a measurement.
- `so_pointwise` refuses a formula that would become more than 256 parts or need more
  than 256 questions for one part, and one that binds an `sbf[k]` or an applied `sbf`. It is not asked about
  a formula with more than four free elements or over an algebra whose questions leave
  the process. A question that meets a term that is not read, or a constant of which it
  is not known here whether it is 0 (in `tau`, every one but 0 and 1), has no answer.
  These go the general way.
- Even sums with offsets that are not known, and clauses under a condition, go to the closure.
- Parity constraints with an inner quantifier, `all x ex y f(x) ^ f(y) = u`, are not
  recognized as sums. Outside the cyclic rule, Gaussian elimination writes out
  the bound elements that do not keep one place in every call, for at most
  2^20 values. The others go the general way.
- The solver needs cvc5 and runs in builds for Linux. Other builds write the
  coefficients out.

## Where it is checked

- `tests/second_order_oracle/turned.py` solves equations on singleton inputs
  for rotations and on all corners for random small examples. The prompts
  are in `tests/repl/regressions/turned.txt`.
- `tests/unit/test_second_order.cpp`, `test_second_order_horn.cpp`,
  `test_so_cegar.cpp`: each rule and the solver against a brute-force oracle over
  algebras with one to a few atoms, and over one without atoms, where it tries every
  way in which a value cuts the parts made so far (`tests/unit/second_order_oracle.h`).
- `tests/second_order_oracle/`: a second oracle, written apart from the code in
  Python, that generates the `test_repl-second_order_independent_*` cases.
- `test_repl-second_order.cmake`, `tests/repl/regressions/functions.txt` and
  `tests/repl/regressions/function_values.txt` ask the commands as a user types them.

A rule that is wrong only over two atoms, or only with two functions, passes
hand-made examples. Add a rule together with a random family for the oracle.
