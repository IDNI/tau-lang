# Definitions and recurrences

Code: `src/nso_rr.*` (which rule takes a call, the text of a formula with calls, and the
rounds of an expansion),
`src/normalizer.tmpl.h` (which recurrences are allowed, fixed points and loops). What the
user writes is in the README,
[Functions and predicates](../../README.md#functions-and-predicates).

## What it does

```
h(x, x) := T. h(x, y) := F. f(z) := z.     n h(f(0), 0)          T
g[0](y) := F. g[n](y) := !g[n-1](y).       n g[3](a)             T
                                           n g(a) fallback last  the value of a loop
```

A call is short for the body of its rule. Each question about it has one place in the code
that answers it:

| question | place |
|---|---|
| which rule takes this call? | `expansion_rules::rule_of` |
| what is the text of a formula with calls? | `call_writer` |
| at which indexes does a rule apply, and which does it call from there? | `index_relation` |
| what is the value of a call that a step of a recurrence makes? | `recurrence_values` |
| what does a repeated state of a recurrence mean? | the end of `calculate_fixed_point` |

A body gets its scope where it is called, and is checked there (`expand_calls_for_check`).
So `q() := o1[t] = 0 || F (o2[t] = 1)` is taken, `sat G (q())` reads the first part at every
step, and `sat q()` is refused, since `t` stands under no temporal operator.

## Which rule takes a call

**With an index or without.** A definition `h(x)` and a recurrence `h[0](x)`, `h[n](x)` can both
be stated. The one stated later has the calls without an index. `definition_places` keeps
this in every list of definitions, that of the session, of a text and of a REPL line: a rule
`h[n](x)` takes the definitions `h(x)` before it out. So a list that holds both forms was
stated in the other order, and whoever reads it needs no order: `h(x)` has these calls,
whatever its types. The rule table leaves such a signature out of its
fixed points. Consequently the ordinary candidate lookup needs only the
table of heads. The definitions of the session count as stated before those of a text.

`find_called` selects the signature by name and numbers of arguments and indexes.
`definitions_reached` follows calls in the bodies of that signature. The local heads
take part even when the question asks only for the session definitions it needs.
For instance, with a local `p() := T`, the types and time constraints of a stored
`p[n]()` reach `p[1]()` alone.

**A definition with the name of an operation.** `neg(p)` can be a call of a definition or the
operation on numbers, and `Go(p)` a call or `G` over `o(p)`. Two places decide, each what it
can know. Before the parse a defined name is marked as a name, whatever the number of its
arguments (`mark_names`), so the grammar reads every call of it as a call. The number is not
known there: a tuple stands for as many arguments as it has members, and its type may be
declared later. In the tree, once the tuples are spread, `with_operations` replaces the calls
that no definition with that number of arguments answers by the operation. A name that no
definition has is decided before the tuples are spread, since no operation takes one.
Counting the members in the text would need the types of the arguments before the parse.

A name such as `abs` can stand for a user definition throughout a question.
`definitions_for` reads a stored body that used the operation with the local heads
in scope. A quotation uses the same lookup. The session keeps its earlier reading.
The command joins the session relations first for typing. When expanding a
quotation, only the relations after that prefix count as declarations of the
command. Each nested quotation receives the enclosing declarations and looks
up the session bodies with its own declarations in scope.
When an outer quotation has no declarations, a waiting inner quotation
still gets the session's definitions at evaluation.
A predicate in a formula stored in the history can be defined on a later line.
If the grammar cannot read the line, `parse_repl_text` tries value names as
calls in the stored formula. Its calls get their time scope at use.

Specificity compares the number of distinct index variables first, fewer
first. Among ties, the larger argument pattern wins. Its size is the number
of nodes in the argument terms minus the number of distinct parameters.

The most specific rule whose head has the name and the types of the call, at an index from
which its body can be built, and whose repeated parameters stand at equal arguments.
`rule_of` tells it from the call and the set of rules alone. It answers

- `takes`: with the body;
- `no`: no rule does, and the call stays, since a definition given later may;
- `waits`: an argument holds a call that is still written out, or a fixed point that is
  still calculated, and the rule depends on its value;
- `open`: the arguments are equal for some values and not for others, or a letter of the head
  stands at an uninterpreted constant, as in `f[<:c>](x)` beside `f[n](x) := ...`. That is
  refused. A constant that still waits for its type leaves a call open too: the time check
  of a line meets one, and reads the call as written.

The types that are compared stand on the arguments: an argument has the type of its term
from the moment it is built.

A round (`expand_once`) holds every call against the rules once, the inner ones first. A
call that waits is asked again in the next round. So neither the order of the definitions
nor the order in which calls are written out can change a result: a rule with distinct
parameters does not look at the arguments, and one that repeats a parameter waits for them.
One case is left to the order of the definitions: two heads that fit a call and have as many
index variables and as many repeated parameters, `h(x, x, y)` beside `h(x, y, y)` at
`h(0, 0, 0)`. The one defined first takes it.

When folding is on, the round drops a quantifier whose body has become
`T` or `F` on the way back up (`fold_constant_scope`). A caller of
`nso_rr_apply` gets the constant without a second normalisation.

**Equal is a matter of value.** `arguments_equal` asks for every value whether the arguments
of each repeated parameter are equal, then whether they never are all equal, and gives no
answer when neither holds. The text of an argument would not do: it depends on what has been
written out and simplified, and `{1} + {1}` and `{2}` are one value.
The function is the only place that knows what equal means.
A match keeps the typed argument for this comparison and the node it
substitutes in the body separately. Only a binder that can catch a free
name in the body needs the substitution after the body has been built.

**Refused, and not split into cases.** A call `h(a, b)` could be written out as
`(a = b && ...) || (a != b && ...)` for a predicate. A function has no such term over every
algebra, and a recurrence would unfold both cases at every step. The message says how to
write the case split in the body.

## The text of a formula with calls

```
p(x:bv[4]) := x = {0} || (o1[t-1]:sbf = 0 && p(x - {1})).

p({1})      {1} = {0} || (o1[t-1]:sbf = 0 && ({0} = {0} || (o1[t-1]:sbf = 0 && T)))
```

A command and all it calls are one text. A call means the nearest definition of its head, and
it is short for the body. So a formula with calls means the text a user would type who writes
each body in place of its call. `calls_written_out` gives this text. The checks of time and the
start at step 0 read it, and say of a formula with calls what they say of the text.

**Nothing in the text is folded.** `sat G (0:sbf = 0 || o1[t-1]:sbf = 0)` is refused, since it
reads a step before step 0. The same read behind a call has to be refused as well, and a fold
on the way would take it away. Only an index and an argument without a variable get their
value. For example, `{1} - {1}` is `{0}`. A call without an index requests
the fixed point. Where the selected round can read another step,
`calls_and_fixed_points_written_out` asks the writer for its indexed text.

**A recursion that falls away needs no body.** In the text above the call after `{0} = {0}` has
no say, and nobody could write it out: its recursion has no end. So a copy of the formula is
folded beside the text. A call that is gone from the copy and can come back to itself, or calls
one that can, gets `T`, or `0` where a value stands. A read inside such a call does not matter:
by hand nobody could write that text, since it has no end, so there is nothing to compare with.

Over finite traces the evaluation also uses the writer to keep each read until its
comparison gets the constraint that the step exists. In the copy, `p({2})` calls `p({1})`
and then `p({0})`. There the disjunction sees T from `{0} = {0}` and drops the recursive
branch even though it reads `o1[t-1]`. The two outer calls still require the preceding
output to be 0 at every step after the first.

Names and indexes tell of most calls that they cannot come back. For the others the rules are
followed that take the call and those in its body (`can_come_back`): with `a(x, x) := x = 0` and
`a(x, y) := a(x, y)` the text of `a(0, 0)` ends, and that of `a(0, 1)` does not. A call is met
again when its rule is, at the same indexes. The arguments count only where a head that repeats
a parameter is on the way back: with `a(x, x) := x = 0` and `a(x, y) := a(x - {1}, y)` the call
`a({2}, {0})` ends, since `a({1}, {0})` is another call. An argument whose value is not known
tells no call from another.

Every other call gets its body, also when it has no say. With `a():sbf := o1[t-1]` the question
`sat G (a() = a())` is refused like `sat G (o1[t-1]:sbf = o1[t-1]:sbf)`.

**No text.** A call that keeps its say and comes back to itself is refused. So is one that
comes back with nothing but another bound variable, as `p(x) := ex y p(y)`: such a call can
have a value, as `p({1})` of `p(x) := x = {0} || ex y (y < x && p(y))` has, but no text. A call that asks for
a fixed point stays as it is, and so does one without a rule. A recursion that goes on to new
arguments for ever runs until a limit of the user. So does one that comes back only inside a
growing argument, as `h(x, y) := h(h(x, y), y)` beside `h(x, x) := x`: each round has a longer
text, and that the same call stands in it is not noticed.

**A constant of type tau.** Its value is asked for wherever a comparison with it is built, also
while a definition that holds it is put in place. So `apply_definitions_in_force` gives it only
the definitions that its calls reach. With all of them, the definition that holds
the constant would be among them, and building its body would ask for the constant again.
The rules of one recurrence are typed together, so they come together. Of one that takes no
call at its index, as `g[1]` where the constant calls `g[0]`, only the head comes if a constant
stands in its body (`rules_taken`).
A definition whose constant does lead back to it, as `p(x:tau) := x = { p(0) }:tau`, is
refused like any other call that comes back to itself. The constants in a text are checked
before anything in it is folded, so the check meets the text again while it is under way. A
fold that met it first would leave the comparison as it is, and the work would go on with that.
A constant is known by its main formula
together with the definitions it states (`text_of`). A constant `{ q() := ... . q() }:tau` can
hold another one with the main formula `q()`, whose `q` is another.

The session keeps a definition as it was read, so one that states no types has none. The
constant and the definitions it calls are therefore typed as one text before any call is
written out, as a command and the definitions it calls are.
The other order, the calls first and then the types, has to keep every rule that depends on a
type from being used in between: an order between terms, a constant without its value, the
rounds of a fixed point. And it gives other answers than the command: `k() := 1` is of type
tau, and called beside a value of `sbf` it is refused inside braces as outside them.

The nearest definition is the constant's own, then one of the text around the constant, from
the inside out, and last the session's. It hides one further out rule by rule, where it has
the same head or is a recurrence that takes its calls (`gives_way`), in braces as outside. With
`f[0]() := F` in the braces and `f[n]() := T` around them the steps of `f` are F, T, T, and so
on. This holds for the calls in a body as well. With
`foo(x) := x = 1` and `bar(x) := foo(x)` in the session, the constant in the command
`foo(x) := x = 0. { G bar(0) }:tau != 0` calls the session's `bar`, and that calls the `foo` of
the command. So such a constant is written out by all three lists at once, and not by one after
the other: after the command's alone nothing in it would call `foo` yet, and the session's
would bring their own.

A definition of the command never reaches the session, so its constants are written out when
the command is read (`expand_enclosing_definitions`), at every depth: a constant inside a
constant, the literals of a set expression, and a constant in the body of a definition of the
session that the command calls (`tau_spec::build` puts the two together). Only the outermost
text does this. A constant inside it is read earlier, when nobody knows yet which definitions
stand around, and so is a definition that is stored. A comparison with a constant that calls a
definition it does not state therefore stays as written until the outermost text is there
(`waits_for_expansion`), and only then is the constant checked for free variables. Folded at
once, `{ { G foo(0) }:tau != 0 }` would have the value that the session's `foo` gives it. It
would have a value even where `foo` has a free variable. Where no text around a constant states
a definition, it stays as it is and asks the session when its value is asked for. One that
holds a waiting comparison is written out all the same, so that none waits in a text that has
been read.

The definitions of the session that a command does not call are not read with it
(`definitions_read_with`). One that no longer types, or whose constant leads back to it, would
refuse a command that has nothing to do with it. The library reads a text in the same way with
the registered definitions that it calls (`registered_definitions_called`). Both look into the
constants too (`calls_at_any_depth`), so each constant is written out when the text is read.
Otherwise a value remembered for the tree of a constant would outlive the definition it was
calculated with.

An alias at the start of a command argument can also read as an equation
between products of letters. The same pass that collects declared type names
for a conditional marks the declaration keyword before the parser divides
the line into commands. The grammar still decides whether the declaration
fits there. If it cannot, the REPL reads the letters as usual.

**Names.** `transform_ref_args_to_captures` collects parameter terms in
the head. It uses the same typed term for an argument on its own and for
one inside an expression. In the body only occurrences of head parameters
become captures, stopping at a binder of the parameter.

A name that a quantifier binds is no call: in `ex f all x f(x) = x` the `f` is the
bound one, whatever `f` is defined as. A free name in a body never comes under a binder around
the call. The binder is renamed where it would. The binders of elements are kept apart by
their numbers.

**A definition is read before its arguments are known.** Whether `p(x)` in the body of another
definition ends, only a command can tell. So the check of a definition, and of a command that
stores a formula, leaves a call that can come back to itself as it stands
(`calls_can_come_back`, by names and indexes alone).

The rounds go from the outside in, and each writes out only what the round before brought in.
The evaluation expands the same calls a second time, with folding (`expand_until_settled`).

## Which recurrences are allowed

Every index of a body is bound by the head, and no head shifts an index (`is_valid`). Beyond
that a rule may call what it likes, a later index too. An index of a call is a number, an
index of the head, or one less a number. A call at numbers has a value unless it comes back
to itself with the same arguments. With other arguments it may still end where a comparison
folds: `f[n](x) := x = {0} || f[n](x - {1})` at `f[5]({3})`.

That no rule calls a later index would be enough for an end, and is not needed for one:
`g[1,n](x) := g[n-1,0](x)` calls a later index from `n = 3` on, and `g[1,1](x)` is `g[0,0](x)`
all the same. Nor does a fixed point need it.

A fixed point has no value when the value of one of its steps holds a call that needs its own.
Which calls a value holds is told when all is put in: `T || f[n](x)` holds none. So a circle
among relations and indexes that no step needs does not count, and no walk over names and
indexes decides it. That walk (`circle_from`) serves the check of a definition before its
arguments are known and the writer's check of a recursive call that
falls away. Only that walk groups the index rules by signature. A step
of a fixed point already has the number of the rule that took its call,
so it reads the indexes in the order of the expansion rules.

## Fixed points and loops

`calculate_fixed_point` asks for the value of the call at 0, 1, 2 and so on until the state of
the recurrence repeats: the values that the next step can read.

**Values by need.** `recurrence_values` calculates the call of a step by its rule. A call that
stands in the body is calculated when it is met, and remembered. So the state holds the calls
that some step has needed, and nobody has to say beforehand which these are. A step that reads
further back than every one before it makes the state larger, and the search goes on with that.

**Sharing a value.** When a rule passes on its own arguments, the search can
remember the call directly. For other arguments it first tries fresh parameters.
A value at those parameters serves every instance, so `f[n](x) := f[n-1](x + {1})`
needs just one such calculation per index.

A failure at fresh parameters says nothing about an instance. Consider
`f[n](x) := x = {0} || f[n](x - {1})`. To calculate a value for arbitrary
`z`, the search would need that same general value at `z - {1}`. It returns
to the caller that supplied the arguments and remembers that this calculation
needs the arguments. At a given index the calls at 3, 2, 1 and 0 are distinct,
and substitution at 0 leaves no further call. The same applies when a rule is
missing. In `h[n](x) := x = 0 || u[n](x)`, only the call at the actual argument
can say whether the value of `u` is needed.

The search needs the argument values from the start in two cases.

- One of a relation that selects its rule by its arguments, such as `g[n](x, x)`. It is
  remembered at the values of its arguments, which are calculated first, since `2 | 1` and
  `(2 | 1) | 1` are one argument. The rule that takes `g[n](k[n-1](x), 1)` depends on the value of
  `k` at the step before, and that value is in the state.
- One of a relation that hands its parameter to a fixed point, as `g[n](x) := q(x)`. It is
  remembered in the same way: the fixed point at a variable can be the default of a loop where it
  settles at the argument. It is also no Boolean function of its argument, so two such values are
  never compared before the argument is there.

Term equality, formula equivalence and comparison of rounds use
`same_over_unresolved_calls`. It asks each comparison directly if no
call needs an interpretation. Otherwise a single interpretation can
distinguish the two sides, while equality must cover every interpretation.

**A call without a value** needs its own, or no rule takes it where the definitions leave it
open. The active calls are distinguished by their whole typed trees, including indexes
and arguments. A failure belongs to the call as it stood in the body. Only a value
that still holds that call when all is put in needs the error. For every other value
the reason stays in the report and is not printed.

What the repeat says is told before any value is chosen:

1. one value over the whole repeat: the fixed point;
2. steps that hold the fixed point itself, as `r[n]() := !r[n-1]() || r()`: an error, since the
   loop hangs on the value that is asked for;
3. steps that call a name without a definition: nothing is known of the loop.
   `p[n]() := !p[n-1]() || q()` from `T` alternates while `q()` is F and stays `T` while it is T.
   The call stays as it was written, with its fallback, since the name can get a definition;
4. several distinct values in a loop, which has a first value, a last value and a default.

**Where a loop begins.** The states repeat from some step on, the values possibly from an
earlier one: a state holds the steps a rule reaches back to, and is compared only past the
largest number written. Every index that moves has to be past it: with `g[n,1]() := T` and
`p[n]() := g[n,n-1]()` the step 2 still takes the rule of a number. `first` and `last` belong to
the values. So from the state that repeats the search goes back as long as the value before is
the one a turn later. A step without a value ends the way back.

A step before the loop can call a name without a definition or an index without a rule. After
`p[0]() := u(0) = 0`, `p[1]() := F` and `p[n]() := !p[n-1]()` the loop begins at step 0 if u(0)
is 0, and at step 1 if not. Then the search goes on as if the step belonged to the loop, and
walks backwards around the recorded period. The first possible beginning it
meets supplies the step to print. The search keeps comparing the selected
class at every possible beginning. If it varies, the call stays as written
unless it depends on itself.

### Comparing rounds

`validate_recurrence_bodies` follows the families used by the indexed rules.
A temporal operator in one of them is a syntax error. Program constants
have their own scope. The check sees the rules that would be in force
after a replacement, so a failed replacement can leave the registry intact.

For data conditions one step represents a whole interval. Cut at every
numeral of a clock test and immediately after it, at the first available
step of a lookback, and at and just after every coincidence of a moving
read and a fixed one. Within an interval the clock tests have constant
truth values and the same pairs of reads agree. For finite traces, take
the end at the step itself and at every later position tested by an end
guard. These are all the possible orders of the guard positions relative
to the end. Assign a variable to each stream and position shared across
both conditions, then ask ordinary formula equivalence. No interval needs
to be traversed step by step.

Finite comparisons already have the guards from `rules_over_finite`.
An infinite comparison that needs a sample before zero stays open.
The writer expands the returning indexed step for the start check. Its
predecessor can be a base case with the same simplified value and no
read. For instance `f(y) := y | y'` is constant, yet the comparison
`f(o1[t-1]) = 1` asks for a sample at step −1 when read at zero.

### When the state can grow

`find_unused_indexes` removes a coordinate from the key only if the
family covers the indexes and no head tests the coordinate, no rule
shifts it or uses it as data, and every position receiving it is itself
unused. This last property is closed under mutual calls. In
`g[n,0]() := T` and `g[n,m]() := g[n,m-1]()` the first position is
unused. On the diagonal, the dependency at the next round is the
previous diagonal entry. Without the base case there is a separate open
call `g[n,0]()` for each n, so that identification would be invalid.

There need not be a finite state even when all calls at given numbers
terminate. Consider the following declarations.

```text
a[0,0]() := T.
a[0,m]() := F.
a[n,0]() := T.
a[n,1]() := F.
a[n,2]() := F.
a[n,m]() := !(a[n-1,m]() <-> a[n-1,m-3]()).
p[n]() := a[n,n]().
```

p[n] is true exactly where n = 3k and k has no two adjacent ones in binary. These
places come with arbitrarily long gaps and never end, so no state repeats and the
search goes on until a limit of the user.
The integer representation of a concrete index has a largest value too.

## What has to stay true

- Nothing but `rule_of` decides that a rule applies: not the order of a list, not a match of
  one head alone.
- The body of a rule is put in by `expansion_pass` alone: in a round, or for one call
  (`recurrence_values`, `call_writer`). It moves the numbers of the bound variables out of the
  way first: `ex 1` of a body and `ex 1` around the call are the same name.
- `expand_once` gives back the formula itself when no rule took a call. Its callers tell the
  end of an expansion by `took`, since a rule can also give its call back (`p(x) := p(x)`).
- Indexes need not fall. A path that keeps producing distinct calls can grow
  without end, for example when a symbolic argument grows by one operation at
  each call. The command's time and memory limits apply to that search too.
  The check of a definition asks `index_relation`.
- A value of a recurrence is reduced only after every call in it has its value or surely has
  none. Two values are compared as the representatives of their classes, so that what is
  calculated from them depends on the class alone.
- Every list of definitions is made by `definition_places`. One that joins those of the
  session to those of a text is made by `add_given_definitions`, `with_called_definitions`
  or `add_called_definitions`.
- `call_writer` folds a copy to tell which calls have a say. It folds the
  arguments compared for a repeated parameter the same way, leaving calls
  that still matter to be written out. Only the original arguments go into
  the body.
- A new way to tell two arguments apart belongs into `arguments_equal`, and "not decided"
  must stay without an answer there.

## What is missing

- A call at a constant index, `g[<:c>](x)`, is refused where a letter of a head would take it.
  The constant is one number for the whole query, so the call is what it is at each number
  under the condition that the constant is that number. Only a head that has the constant
  itself, `g[<:c>](x) := ...`, takes it.
