# Quantifiers over Boolean functions

Code: [`src/second_order/`](../../src/second_order). What the user writes is in
the README, [Quantifiers over Boolean functions](../../README.md#quantifiers-over-boolean-functions).

## What it does

`ex` and `all` range over functions, not only over elements:

```
sat ex f all x f(x):sbf = x'        T    (f is the complement)
n   ex f:bf<sbf>[1->1] (f(a) = 0 && f(b) = 1)      a^b' = 0, that is b = a'
```

A quantifier over functions is always eliminated: what is left is a formula
about elements, and the rest of Tau goes on with it. Nothing is approximated.

A *Boolean function* of k arguments over an algebra B is fixed by its 2^k values
at the arguments 0 and 1, its **coefficients**:
`f(x) = f(1) & x | f(0) & x'`. That one equation carries the whole method. It
says that `ex f` is `ex` over 2^k elements, so it can always be eliminated, and
the work is to do better than writing out 2^k elements.

## How it is put together

| file | job |
|---|---|
| `so_link` | brings a parsed formula into the form below, before types are inferred |
| `so_points` | points of a table and the expansion at the corners reached by the arguments |
| `so_coefficients` | one table for all occurrences of a function in a Tau tree |
| `so_tau` | translates a Tau tree into the small representation of `so_ir` and back; the values of `solve` |
| `so_ir`, `so_ops` | terms and formulas over one algebra, the one walk that rewrites them (`once`, `ir::over`) and the one that reads them (`ir::visit`), substitution, the test "is this term 0", and what is asked of a block of functions and of operators alike: which members share a variable, how far a quantifier goes in |
| `so_rules` | the loop over a table of rules, one for functions and for operators |
| `so_eliminate` | the rules that remove a block of functions, and their table |
| `so_closure` | diagrams for implications between values, elimination for sums of values |
| `so_own` | functions applied to variables of their own: few arguments are enough |
| `so_inner` | functions of functions over an atomless algebra: the arguments that all have alike are left out |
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

When no rule applies, one bound
variable is **opened** out of the arguments, `f(t(v)) = v & f(t(1)) | v' & f(t(0))`,
and the rules are tried again. There are finitely many bound variables, and once none
sits in an argument every value has a name, so the loop ends.

The constant rule for functions and the one-direction rule for operators use
the same two cofactors as bounds. For each occurrence, `ops::polarity` says
whether the smallest value, the largest value, both or neither can replace
it. Each rule keeps the choices that work at every occurrence. They differ
on nested applications. A function inside an argument loses both choices,
while a monotone operator passes its direction on to its argument.

## Why it is done this way

**Functions are Boolean functions, not arbitrary tables.** Over `bv[8]`,
`f(0) = 0` makes `f({5}) = {7}` impossible, which surprises a reader who thinks of
a lookup table. With arbitrary functions there would be no elimination: a formula
that says "some function on an infinite algebra" is undecidable in general. With
Boolean functions every formula is equivalent to one about elements.

**The type of `f` in the tree is its base algebra B, and an application is a node
of its own, `application`, below a `bf_ref`.** `f` is its first argument, so
renaming, substitution and free variables treat it as any variable. The node stands
where a call of a definition stands, so a pass that keeps calls as they are keeps
applications too, but it is no `ref`. It was one at first, a call of a reserved name,
and every pass that asked "is a definition still to be expanded?" was wrong about it:
a read ahead beside a function quantifier gave wrong verdicts. Only type inference
wants a call, and `infer_ba_types` turns applications into calls and back. The printer
writes the type of `f` from its applications, since the tree has only B.

The other alternative was a Boolean algebra `bf` of
its own in the pack. It does not fit: whether an algebra is atomless is a constant
of its C++ type here, and `bf<B>[2->1]` is atomless exactly when B is; and
`bf<bf<B>[1->1]>[1->1]` would need a C++ type for each depth of nesting. A nested
function is flattened instead: `F(g)(z)` is a function of the arguments of both.

**Functions of functions are read back as such over an atomless algebra** (`so_inner`).
Flattened, `all g F(g) <= F(g')` with `g:bf<sbf>[3->1]` gives F four arguments and g eight
coefficients. When every function has the same variables z at its last places, bound right in
front of the equation, the formula speaks of elements and functions of the algebra
`bf<sbf>[3->1]`, and there F has one argument and g is an element. That algebra has no
atoms, as sbf has none, and the question is asked over sbf itself. Over a finite algebra it
would need another one with more atoms: the two do not agree there, and the other rules are
fast enough. An element of sbf that is bound around the equation stops the rule, since it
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

**Horn clauses inside an equation.** In `ex G all x (H = 1)`, each
function must admit coefficients from the whole algebra and have one
fixed tuple of universal arguments. The tuples can overlap in any way.
If each clause has at most one positive literal among the bound variables
and applications, ask the clauses together at the all-ones tuple and at
each tuple with one zero. The same function at the same argument must
have the same value across these questions. An existential element
between universals has precisely the preceding universals as arguments.

Forward chaining gives the least values at these points. A parameter
term guards a rule on the part of the algebra where the term holds.
The answer is that the join of all conflicts is zero. With corner value
`a` and neighbours `b_i`, `solve` gives the function
`a & (x1 | b_1) & ... & (xk | b_k)`. The least sampled values can give
a function larger than the least witness. For example, `x <= g(x,y)`
and `y <= g(x,y)` force all three samples to 1, so this construction
gives 1 even though `x | y` suffices. With at most one negative literal
per clause, start at zero and join the values instead. The reference is
at `eliminator::horn_clauses`. The rule for one inequation above still
applies to arbitrary Boolean terms, and bounds still allow several
argument tuples of the same function.

**A function applied to variables of its own needs one argument.** In
`all x1, x2 ex y1, y2 (f(x1,x2) ^ f(y1,y2)) = 1` nothing but the set of all values of f
counts, and that lies between the meet and the join of its coefficients. A function of
one argument has every such pair. The functions must be fixed before the tuples
are quantified. The variables of a tuple occur only together at the chosen places.
With r more arguments, f counts as 2^r functions, one for each combination of 0
and 1 there. For n functions counted this way, reserve one block of 2^n rows for
their joint values and enough further blocks for the named rows such as `f(0,1)`.
`so_own` adds the bits for the block number to the n bits within a block. It
never needs to represent 2^n in a machine word. Unneeded
arguments become 0. The rule comes before an `ex` in front is
taken away, since that `ex` can be the quantifier of such variables.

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

The last method is Gaussian elimination for sums in the Boolean ring. For
`f(x ^ y) ^ f(x) ^ f(y) = 0` each corner of x and y gives a linear equation
in table entries. Calls at the same arguments use the same column, so two
copies cancel. Each pivot expresses one column in terms of lower columns on
the part where its factor holds. Reduce an incoming row from the highest
column down. Earlier rows can stay as they are.

In `f(x,0,0,p) ^ f(x,0,1,p) ^ f(x,1,0,p) = x`, each setting of x selects
disjoint table entries, and p is fixed throughout. One row with three
columns suffices for all x and p. A universal variable can stay symbolic
when each function in its equation sees it at a fixed place across all
calls. The method enumerates it if it also occurs in an argument that
varies between calls or in a compound argument. It joins the conflicts
over the symbolic universal variables, leaving a condition on p.

The limit of 2^20 counts the corners actually scheduled for enumeration.
At each corner an argument still depending on parameters can split the
row into parts. A common argument unchanged by grounding needs no split.

This is right in every algebra, with one inequation beside the equations; with two the rules
below take the block, but over one bit, where an inequation is an equation. A constant is a variable here: none is compared with another one, and
the answer is a term over them. The diagrams have a limit of nodes. Nothing that was computed
past it is used, and the rules below take the block then. After a variable is opened the
rule is not tried again.

Other ways were weighed. Tables of which values allow which, for up to five applications and
with a loop of its own for Horn clauses, for quantifiers inside and for two values, need
more code and stop at the sixth application. A solver for closed sentences does not say what
has to hold of a free element, and there is none over `sbf`.

Over one bit, a closed prefix can use this rule without any applications.
The operator pass in `expand_calls` leaves it intact. The bit pass in
`run_phases` reads it before negations and quantifiers move inwards.
`qelim` reaches this pass through `anti_prenex`. For `sat` and `valid`,
the bitvector solver can answer the whole question first. On the
normalization route, `normalize_parts` sends time-free parts, including
those under temporal operators, to `normalize_non_temp`. Temporal
`valid` asks `sat` about the negation. Any part left by the quick
decision goes to `anti_prenex` as for `qelim`. On both routes,
`in_independent_parts` can split an equation under the prefix and
rebuilds the same binders around the result. The bit pass looks under
connectives for the head of each such prefix.

**What is left goes to a SAT solver, over {0, 1} where that is the same question.**
Every operation of a term acts on each point of the algebra alone (on each bit, in
`bv[m]`), so `t = 0` says something of every point and `t != 0` of some point. A
quantifier over an atomless algebra keeps that form: `ex x (p = 0 && q != 0 && r != 0)`
says that `ex x p = 0` holds everywhere, `ex x (p = 0 && q != 0)` somewhere, and the
same with `r` somewhere, perhaps elsewhere. So a formula over `sbf` whose functions are
all bound becomes a few sentences over {0, 1}, one for each combination of values that
its free elements and its constants can have at a point (`so_pointwise`), and an algebra
without a solver of its own has one. The answer says of the free elements which
combinations no point may have, `ex x (a & x' = 0 && x & b = 0)` that `a & b = 0`, or
that some point has one of them. There are 2^n combinations of n free elements, so a
block with more than four is not asked. Over a finite algebra the last step can fail,
since `q` and `r` may need the same bit. It is right there too with one such inequation,
and with up to `m` of them over `bv[m]` when all but one say the same at each bit, as
they do without a free variable, a constant or an unread term: each takes a bit of its
own. Then the bits need not be asked together. Any other closed sentence over `bv[m]`
whose terms and constants are all read is played bit by bit as one game, because one
quantifier chooses all bits of its variable at once.

The solver guesses the functions, looks for a counterexample, learns from it and
guesses again. It is the CaDiCaL that cvc5 already contains (MIT licence). A solver
for quantified Boolean formulas would have been one more dependency, with a licence
to check, for the same loop.

**The solver has a budget and the answer does not.** The budget counts work and
not time, so the same formula takes the same way on every machine. When it is
spent, the coefficients are written out and the formula goes on. The budgets in
`elimination_options` choose a method and never refuse a formula.

**The number of arguments is independent of the method.** The linker
records the arity. A rule that uses only the calls need never enumerate a
table. When a table is needed, `at_corners` follows just one branch at an
argument that is already 0 or 1. The key is a vector of bits, one per
argument. The calls of one function share a coefficient at each point.
A complete table can still cost 2^k elements.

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

Functions require Boolean algebras. Streams of functions are unsupported.

**The argument of a call says what kind of function it is.** A parameter is a
function when its head writes a type of functions. Its variable has the type of the
algebra, as everywhere, and the node `ref_arg` around it holds the number of
arguments and whether the coefficients are 0 and 1 (`function_kind`), in the head and
in every call. The expansion compares these nodes, so a call with another kind of
argument matches no definition: it is refused and never read some other way. The
linker finds most of these calls first and says what to write. A name that is bound
without a type gets the kind and the algebra from the head. A parameter without a
type is an element, also when the body applies it, since `a(0)` has a meaning for an
`sbf` element (below). The alternative was to let the calls decide, and then one
call could change what a definition says for another.

A term, as in `d(f | g)`, is refused: only a name can stand where the body applies its
parameter, and `ex h (h = f | g && d(h))` says the same. A function with several
values needs nothing of its own, since `src/adt` makes it several parameters.

Until the call is written out nobody knows how the function is used. So
`expand_functions` leaves its quantifier, `anti_prenex` leaves the whole formula, the
readings of a call at 0 and 1 leave it alone (`given_function`), and around a temporal
operator its values are not listed (`finite_over_time`).

**A function with several values is several functions.** `f:bf<B>[n->k]` is a tuple
of k functions `f.r1`, ..., `f.rk`. `src/adt` takes it apart with all other tuples,
before anything here reads the formula, so none of this knows of k.

**A free function follows the same rule as a free element.** Decisions and runs
require a closed formula. `spec_free_variables` collects the free names together
before simplification, including those in definitions the formula calls. `solve`
gives values to the free names. `n` and `qelim` leave them free. In
`ex b:sbf g:bf<sbf>[1->1](b) = 0` the element goes and the condition on g is
`g(0) & g(1) = 0`. The same elimination handles calls awaiting a definition,
free Boolean functions and applied elements of type sbf (`CALLS_AT_CORNERS` in
[anti_prenex.md](../../anti_prenex.md)).

**A name with a definition is called, never solved for.** This holds for any number of
arguments, so that `f(x)` has one meaning in a session. A call with the wrong number
stays the error it is in every other command, and does not turn into an unknown.

**A free function has no default algebra.** An element that nothing types is of type
`tau`. A function would then be answered over an algebra that nobody named, and `f(0) = 1`
has an answer in each of them. The message says what to write.

**`f < g` means less at every argument.** `f <= g` is `all x f(x) <= g(x)`, and
`<` is read the same way, so it says more than `f <= g && f != g`. Functions with
bitvector values are compared as unsigned numbers, as single values are.

**`f:sbf` without a number is an element that can be applied.** Its letters `x1`,
`x2`, ... are the arguments and other letters stay, which is what applying a
written value `{x1 y}:sbf` does. So `f(0)` never holds the letter `x1`, and
`ex f:sbf f(0) = a` says of `a` that it does not hold it, which is `a(0) = a(1)`.
The first application in the answer carries the type, `a:sbf(0) = a(1)`. A stream has
its step before its type, so every application of it carries the type. One rule of the
grammar (`applied_name`) reads a name, a stream or a member of a tuple with its type
before any number of arguments, and the name of a type ends where its letters end: a
product without a separator could end it at any letter, and read `a:s & bf(0)`. Behind
a type that ends with its name a product needs its `&` or a space, except before the
brace of a constant; behind a size, as in `f(x):bv[8](y)`, it needs none.
With one argument the tree keeps the product, marked, since `x:bv[8](y)` is one; with
the type of the value behind it, `a:sbf(0):sbf`, it is an application at once. The
linker asks one place (`takes_arguments`) whether the name takes arguments, for `a(0)`,
`a:sbf(0)`, `(a:sbf)(0)` and `a:sbf(0, 1)` alike. A parameter is an element, so
applying it determines its algebra when the head leaves it out. The first argument of
`@letters` is the parameter itself, or the stream. Expansion substitutes the caller's
term there, and `resolve_values` reads that term at the given arguments. A name with
a definition still names a call.

For `fex` and `fall`, the join or meet is pointwise. At one valuation of
the letters we can choose any bits for the calls of the bound element
that agree on equal argument tuples. Each such choice extends to a Boolean
table on the first k letters, where k is the largest arity used. The other
letters are fixed at this valuation. A shorter call supplies its missing
letters, and the bare element supplies all of them.

`quantify_letters` takes the two cofactors at each distinct call. Where
the tuple agrees with an earlier one and the values differ, the choice
contributes 0 to a join or 1 to a meet. Outer calls leave before calls in
their arguments, so both occurrences of an inner call still have one
value. The number of points depends on the calls in the term, even for
an element applied to many arguments.

An element or stream read from outside the block has fixed values at
these points. A bound element has a variable at each point. Only a
shared bound value carries the split from one atom to another. A term
outside the block can itself be read at the points. Inside a term the
translation leaves intact, the tree expansion reads each coefficient
with the argument letters set to zero.

**Functions that stand in each other's bounds leave together.** In
`all x f(x) ^ g(x) = x` both bounds of f hold `g(x)`. Taken one after the other, each
function writes the rest of the equation twice, so the work doubles with each of them.
Their values at x get names in one step instead. Where only one bound holds another
function nothing is written twice, and they leave one by one.

## What must stay true

- A constant function still takes arguments. Keep even an application of
  `0` or `1` until `apply_constants`, so that type inference sees the arguments
  and a comparison keeps the stream reads in them.
- Equal formulas are one node, so one binder can stand in two scopes: `ex x q(x, y)` below two
  quantifiers of `y`. A step that takes a quantifier out of its place once for each node would give
  both scopes one witness. `binders_apart` gives each its own variable first; `lifted` runs after it.
- Every rule is an equivalence, in every algebra unless the header of
  `so_eliminate.h` says otherwise. Each rule listed there has a flag in
  `elimination_options`, so that a test can run it alone against the oracle.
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
  inferred. What a name means is settled by the quantifier that binds it: a call of a
  bound name is an application or an error, never a call of a definition.
- A function type written on a free name or inferred by comparison holds for the
  expression. The linker reads its applications as it does under a quantifier.
  The printer puts the type on the first free application so the text gives back
  the algebra and arity. Only `solve` marks a function to give it a value even
  when simplification drops the last application.
- After expansion at the corners the applications can be leaves of a term
  BDD. A single equation or inequation over a finite algebra goes through
  `discharge` when its leaves are independent of the block. This keeps the
  corner values symbolic while eliminating all the argument variables.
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

- A call of `sbf[k]` with k varying arguments can still reach all 2^k
  coefficients.
- The solver is asked first when a plan would name more than
  16 values. That number is an estimate, not a measurement.
- `so_pointwise` refuses a formula that would become more than 256 parts or need more
  than 256 questions for one part, and one that binds an `sbf[k]`. It is not asked about
  a formula with more than four free elements or over an algebra whose questions leave
  the process. A question that meets a term that is not read, or a constant of which it
  is not known here whether it is 0 (in `tau`, every one but 0 and 1), has no answer.
  These go the general way.
- Parity constraints with an inner quantifier, `all x ex y f(x) ^ f(y) = u`, are not
  recognized as sums. Of those that are, the elimination writes out the bound elements that
  do not keep one place in every call, for at most 2^20 values. The others go the
  general way.
- The solver needs cvc5 and runs in builds for Linux. Other builds write the
  coefficients out.

## Where it is checked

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
