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
| can an argument read outside a finite trace? | `reads_other_steps` in the scope of the call |
| at which indexes does a rule apply, and which does it call from there? | `index_relation` |
| what is the value of a call that a step of a recurrence makes? | `recurrence_values` |
| what does a repeated state of a recurrence mean? | `recurrence_values::search` |

A body gets its scope where it is called, and is checked there (`expand_calls_for_check`).
So `q() := o1[t] = 0 || F (o2[t] = 1)` is taken, `sat G (q())` reads the first part at every
step, and `sat q()` is refused, since `t` stands under no temporal operator.
The calls of a formula are written out for this check only where a definition that one of
them reaches speaks of time, or an argument does outside every temporal operator. The
question is asked once for the whole formula: a counter of 60,000 steps over a number is
not written out, but beside a call of a definition that reads a stream it is, step by step.

## Which rule takes a call

**Which heads stand together.** Count arguments after expanding tuples. For a given
name and argument count, each number of indexes gives a separate signature
(`rr_sig`). Within one signature compare the untyped heads up to a one-to-one
renaming of variables (`untyped_definition_head`, `same_definition_head`).
The later statement of the same head supplies the body in the first one's place.
For example, with `P` a pair, `h[i,0](p:P)` and `h[k,0](u,v)` have one place.
The same holds if the later head changes a parameter's type.

Different heads of one signature are cases of one definition. Numbers, their
positions, and which variables repeat all count. So `h[n,n](x,y)`,
`h[n,m](x,y)` and `h[n,m](x,x)` have three places and share one type.
The numbers in a call can rule out a case. They cannot decide whether two
heads have the same place.

**With an index or without.** A definition `h(x)` and a recurrence `h[0](x)`, `h[n](x)` can both
be stated. The one stated later has the calls without an index. `definition_places` keeps
this in every list of definitions, that of the session, of a text and of a REPL line: a rule
`h[n](x)` takes the definitions `h(x)` before it out. So a list that holds both forms was
stated in the other order, and whoever reads it needs no order: `h(x)` has these calls,
whatever its types. The rule table leaves such a signature out of its
fixed points. Consequently the ordinary candidate lookup needs only the
table of heads. The definitions of the session count as stated before those of a text.

**When linking functions.** `definition_table::put` uses the places from
`definition_places::put` to group the cases by signature. A command states its
head before reading its body. In a specification, `linker::link_definitions`
places the whole block first. It binds the parameters of each surviving rule,
then links its body with those bindings and the same table as the main formula.
For example, in `h[0](f:sbf[1]) := f(0) = 1. p() := h(0:sbf). h(x:sbf) := x = 0.`
the call in `p` takes the plain head. Visiting the body of `h[0]` cannot state it
again. The original statement positions stay in the tree for `effective_definitions`,
which also places arithmetic directives.

`find_called` selects the signature by name and numbers of arguments and indexes.
An unindexed call takes the plain signature if present, otherwise the recurrence
with the fewest indexes.
`definitions_reached` follows calls in the bodies of that signature. The local heads
take part even when the question asks only for the session definitions it needs.
For instance, with a local `p() := T`, the types and time constraints of a stored
`p[n]()` reach `p[1]()` alone.

`cases_taken` gives the linker and `rules_taken` the possible cases of that
signature. A fixed coordinate lets `case_index` narrow the search to the two
lists for that number and for a variable, merged in declaration order. The
other coordinates still have to match. At concrete indexes a head at exactly
those numbers covers the call by itself only if it accepts all arguments.
A repeated parameter can leave a call for a more general index pattern.

**A definition with the name of an operation.** `abs(p)` can be a call of a definition or the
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
in scope. The heads tell the parser which calls to keep. A quotation in the body
can need the local rules to close those calls, so the question encloses this
reading (`text_around_scope`). Closure is checked when the rules and the body
are together. The session keeps its earlier reading.
The command joins the session relations first for typing. When expanding a
quotation, only the relations after that prefix count as declarations of the
command. Each nested quotation receives the enclosing declarations and looks
up the session bodies with its own declarations in scope.
When an outer quotation has no declarations, a waiting inner quotation
still gets the session's definitions at evaluation.
A predicate in a formula stored in the history can be defined on a later line.
If the grammar cannot read the line, `parse_repl_text` tries value names as
calls in the stored formula. Its calls get their time scope at use.

For a stored definition, `note_calls` records a set of names and arities.
The source of each Tau quotation and the entries it refers to add to that
set. A repeated quotation or a second inference pass adds nothing new.
When a history reference is pasted into a quotation, `entry_text` prints the
operators as they are held in the tree. So a sign mask, which an answer shows as
`abs(x)`, does not become a call of a later `abs`, while a call written as `abs`
takes that definition.

Before expansion, `adt_callee::parameters` prefers a match by written
parameter to a match by member. A bare 0 or 1 can fill a whole tuple.
Among equally good matches at different expanded arities the later
declaration decides how many members to supply.

After expansion, specificity compares the number of distinct index
variables first, fewer first. Among ties, the larger argument pattern
wins. Its size is the number of nodes in the argument terms minus the
number of distinct parameters. Remaining ties favor the earlier rule.

`rule_of` looks for the most specific rule with the name and types of
the call, an applicable index and equal arguments at repeated parameters.
It answers

- `takes`: with the body;
- `no`: no rule does, and the call stays, since a definition given later may;
- `waits`: an argument holds a call that is still written out, or a fixed point that is
  still calculated, and the rule depends on its value;
- `open`: the arguments are equal for some values and not for others, or a letter of the head
  stands at an uninterpreted constant, as in `f[<:c>](x)` beside `f[n](x) := ...`.
  Ordinary expansion refuses it. A constant that still waits for its type leaves a call open too: the time check
  of a line meets one, and reads the call as written.

The types that are compared stand on the arguments: an argument has the type of its term
from the moment it is built.

A round (`expand_once`) holds every call against the rules once, the inner ones first. A
call that waits is asked again in the next round. `rule_of` tries the rules of the name
most specific first (`order_rules_most_specific_first`), in the order of definition among
equals, and gives the first that takes the call, waits for it or leaves it open. So
`h(x, x, y)` defined before `h(x, y, y)` takes `h(0, 0, 0)`.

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

**A map that is repeated.** `r[n](x, y) := r[n-1](y, x + y)` says nothing but its own call
further down, so `r[N]` is N times one map of the arguments. `find_repeated_map` marks such a
rule: one index, no second rule for the same numbers, and arguments without the index, a
call, a binder or a partial cast. `body_for_steps` keeps its bodies for 1, 2, 4, ... steps,
each the one before put into itself, and a round takes the largest that passes no number with
a rule of its own. So a call at N takes about 2 log2(N) of these steps in place of N. The
arithmetic of the arguments is folded on the way, else x + {1} would be as long as the number
of steps. A folded term keeps every parameter and every read: a comparison whose read is
missing has no value, also where the arithmetic would drop the read. While overflow is
looked for, or a value is told to a round, the steps are taken one by one.

**Ordinary expansion.** When the choice of a rule depends on an equality
left open, the message says how to write the cases in the body. The search
for a fixed point can keep track of the cases across rounds, as described below.

## The type of a definition

```
foo(x, y) := x.    solve x:sbf = foo(1, 0)               foo is a function of type sbf
                   valid all b:bv[4] foo(b, 0) = b       refused, with both calls
```

A Boolean function shares a type between its parameters and its result. Under
`overflow off` the width rule applies to arithmetic in a function body just
as in a comparison. For `f(a:bv[8]) := a + a`, `term_typer` types both reads
at eight bits and the result at nine. The wrapper of the head carries the
result. Each argument of a call is checked at the type of its parameter,
including on a later pass after substitution. A written result type must
match the computed one. A predicate has one type per parameter.

An open result can share a type with the parameters or wait for a width
calculation. Before opening the binders, `term_typing_state::mark_results`
starts with the operations that compute widths and with signatures whose
positions already differ. It follows calls back to their callers, including
aliases. In these definitions the argument positions stay separate while
the result is open. The ordinary inference rounds let a later definition or
a later use of a stream settle it. A result annotation constrains the result.

After the body and the calls have supplied their types, `take_one_type`
gives the remaining parameters the common type of the other parameters.
When none has a type it uses the result type if known. This applies at
the end of a definition, so its callers see those types before taking
their own defaults. It does not solve a width equation backwards.
In `f(x:bv[8], y) := x + y` a call can give `y` four bits. Without
that information `y` takes eight. Both sums have nine bits.

When a stored definition calls a function, `validate_rr_types_in` checks
the result type on the call as well as the arguments. Replacing a nine-bit
sum by a sixteen-bit product leaves the stored caller expecting nine bits.
The diagnostic names the caller, both widths and the function that changed.
Defining the caller again lets the ordinary width rule type its body anew.

The rules of a recurrence share their types. A type given by
any rule takes precedence over calls and defaults. `validate_rr_types_in` refuses
a call that disagrees with it.

The linker checks the function types of the surviving cases as a group, even
when a call selects just one index. `linker::together` keeps the heads that
gave the arity and the algebra so an error can name both sides of a conflict.
An added case extends this information. A replacement discards it, so a
recurrence can be rewritten case by case in the REPL. The next use or addition
checks the cases then in force. A specification checks the completed group.
When no coordinate of a call is fixed the group already says what it takes.

Placing a block of n cases of one signature, with heads of bounded size,
costs one hash of each head, and the type check visits each surviving case once per
linking pass. Each index contributes one list entry per case. This gives
linear expected work and space for reading the heads. Matching calls costs
the candidates inspected, and inferring a previously unknown function type
can require another pass.

After each round `infer_ba_types_region` asks `types_from_calls` for the types the
definition leaves open. An error names both calls if they disagree. A definition that has just
taken a type is typed in the next round, and with it the calls in its own body, so a type
goes from definition to definition whatever the order they stand in. Defaults come last.

When a scope closes, `update` reads one snapshot of its types. A predicate
settles its parameters independently. A function can settle its variables,
constants and calls together. A nested binder hides the outer meaning of
each name it binds. If a bound name was waiting for a parameter, the walk
resumes that scope with the equations learned from the rest of the body.
Once the leaves have settled, a final pass checks calls and operators
again because substitution can change their operands.

Two calls can stand in two commands. The types that calls gave to the definitions of the
session are therefore kept beside them (`definitions::types_taken`), each with its call,
which the error names. The rule reads them first. Four things keep them right:

- They belong to what the session states (`definitions::state`), not to every rule that is
  in the table while a command runs, which are those of its text, too. A definition that
  another one has replaced is no longer stated.
- A definition of the session is known in a text by how it came there, not by its words. A
  text can state the same definition itself, and then has one of its own. So the text says
  which ones it was joined with (`tau_spec::add_called`). Only for a tree that somebody else
  joined, whose own definitions have their types already, the words decide (`is_stated`).
- A definition written anew forgets them.
- What is refused gives none: the inference of a text, a command of a session and a call of
  the library each take back what was added since they began (`definitions::types_scope`).

The constants of type tau in a text call its definitions as the text does.
The reader takes the visible heads from `rules_in_force` before assigning
defaults to arguments. For `foo(x:sbf) := x = 0` the zero in `{ foo(0) }:tau`
therefore has type `sbf`. The bodies are expanded in the usual enclosing scope.
For `f(x:bv[8]) := x'` the head as written has only a parameter type.
The argument and the result of `f` in a value share that type. A function
whose body computes a width passes its solved result into the value through
the same visible head, even across a level with no calls of its own.

A definition that a text calls in its constants only, and that leaves a
type open or calls one that does, is held
like one of the session, for as long as these constants are read (`definitions::text_scope`):
the first call that has a type gives it, and a call at another type in the next constant is
refused. This holds at each depth, for the definitions a constant states too. Two constants
that state the same definition have two.

An alias or tuple declaration must survive the flattening of the surrounding
text long enough to flatten the values it contains. The joint stream pass
and the value reader use the same inherited declarations. A value's own
declarations are local to it and its children. The cache of readings also
has this scope, since the same words can call different definitions in two
values. A rereading of a stored definition or history entry uses the type
declarations saved with it. The interpreter keeps the declarations of the
`run` command or specification file with the run, including through a pause.
`read_value` makes them visible to both stream typing and the reading of
the input. The reader checks reserved stream names in a value
as written, before simplification.

The streams of a command are typed before any of its constants is read
(`command_stream_types`), since a stream has one type in all of them. For this the text of the
command, the texts of its constants and the definitions that only the constants call count as
one text in parts: a definition that is written with a type, or that takes one from a call in
any part, gives it to the streams beside its calls and in its body.
A call in one of these parts means the nearest definition around it. So a definition that a
constant states has a name of its own there, which the constants inside it take, too
(`tau_constant_bodies`).

A value read alone is typed in the same way, as a queue of one text. A text
counts as seen only after it was typed without error, so a refused text is
typed again the next time. The
same text at another depth, under another defining body or with another
setting for names can have a different meaning.

```
k() := {1}:bv[1].  o1[0] != 0 && { o1[0] = k() }:tau != 0           o1 is a bv[1]
q(x) := o1[0] = x. o1[0] != 0 && { q({1}:bv[1]) }:tau != 0          so it is here
```

A directive on `overflow` or `rounding` splits a text, and each part is typed in the mode that
holds where it stands (`infer_ba_types_pass`). The definitions of the text still have one
type, wherever their calls stand. If a definition leaves a type open, the
parts are first read without defaults until no definition or stream gains
a type. The final pass applies defaults.

A type is taken when a command reaches a definition, not when a definition that calls it is
stated: `g(x:sbf) := h(x)` leaves `h` open until `g` is used.

The definitions keep their text. The types taken go into the head only where a definition is
typed and in the list that the user sees.

## The text of a formula with calls

```
p(x:bv[4]) := x = {0} || (o1[t-1]:sbf = 0 && p(x - {1})).

p({1})      {1} = {0} || (o1[t-1]:sbf = 0 && ({0} = {0} || (o1[t-1]:sbf = 0 && T)))
```

A command and all it calls are one text. A call means the nearest definition of its head, and
it is short for the body. So a formula with calls means the text a user would type who writes
each body in place of its call. `calls_written_out` gives this text. The checks of time and the
start at step 0 read it, and say of a formula with calls what they say of the text.

**Preserve reads until the start check.** `sat G (0:sbf = 0 || o1[t-1]:sbf = 0)`
gives T. `sat G (o1[t-1]:sbf = 0)` is refused. The writer evaluates indices
and closed arguments. When an argument reads back, the writer expands the
call before checking which comparisons use that argument. A call without
an index requests the fixed point. Where the selected round can read another step,
`calls_and_fixed_points_written_out` asks the writer for its indexed text.

**A recursion that falls away needs no body.** The writer folds a copy
alongside the text. A call eliminated from the copy that can reach a
recursive call gets `T`, or `0` where a value stands. Over finite traces the
writer keeps reads until their comparisons get the constraints for the
existence of the steps. At `p({2})` the two outer calls require the
preceding output to be 0 at every step after the first.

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
have a value, as `p({1})` of `p(x) := x = {0} || ex y (y < x && p(y))` has,
but no finite expansion. The writer leaves calls without a rule and defers
fixed points to the fixed-point calculation. Expansion can continue indefinitely
with new arguments or with a call nested in a growing argument, as in
`h(x, y) := h(h(x, y), y)` beside `h(x, x) := x`. A configured time or memory
limit can stop it.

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
rounds of a fixed point.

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

Where a command argument begins with a type alias, the text could also be
read as an equation between products of one-letter names. Before the line is
cut into commands, the declaration word is marked, by the same pass that
collects the declared type names for a conditional. The grammar reads it as a
declaration where one fits there, and as letters where not.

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

Each variable index in a body must be bound by the head. `is_valid` rejects
a shift in a reachable head, even by zero. A call can use a nonnegative
integer, a head index or a head
index less a number. It may refer to a later index. With
`g[1,n](x) := g[n-1,0](x)`, `g[1,3](x)` becomes `g[2,0](x)`, which can
remain as written when no rule covers it.

A needed cycle with the same arguments is refused. With different arguments
expansion can end at a folded comparison or keep growing. For
`f[n](x:bv[8]) := x = {0} || f[n](x - {1})`, both `n f[5]({3}:bv[8])`
and `n f({3}:bv[8])` give T.

A fixed point has no value when the value of one of its steps holds a call that needs its own.
Which calls a value holds is told when all is put in: `T || f[n](x)` holds none. So a circle
among relations and indexes that no step needs does not count, and no walk over names and
indexes decides it. That walk (`circle_from`) serves the check of a definition before its
arguments are known and the writer's check of a recursive call that
falls away. The check of moving indexes uses the same rules by signature. A step
of a fixed point already has the number of the rule that took its call,
so it reads the indexes in the order of the expansion rules.

## Fixed points and loops

`calculate_fixed_point` puts 0, 1, 2 and so on into the first place that the call leaves
empty. One round is the requested relation at that index, over all argument tuples.
Two rounds agree when their formulas are logically equivalent or their
terms equal at every tuple. Under `overflow off` the comparison includes
every possible quotient and remainder at zero. If agreement depends on
one of them, Tau refuses the question. The state also holds the earlier rounds and
the values of helpers that the next round can read. When the state repeats,
`recurrence_values::search` checks the rounds of the requested relation
throughout the period. A helper can still change while that relation stays
fixed. A change at even one tuple makes every call use its fallback.

**Constants.** An assignment to the uninterpreted constants is fixed
before the first round. The state still compares formulas for all
assignments together. On its return, `agreement` gives the condition on
the constants under which two rounds agree. It quantifies all other
free variables, including the independent arguments and stream samples.
The requested relation settles where each round of the period agrees
with its first. Elsewhere the fallback applies.

The same condition determines where an earlier round extends the loop.
Each assignment uses its own earliest beginning for `first` and `last`.
A predicate can express the choice directly. A function term cannot
branch on a formula. In that case `replace_fixed_points` evaluates the
enclosing formula on both branches of the condition. A bare term whose
values differ keeps its call.

**Constant operators.** Fixed arguments give a fixed list of image
names. This includes nested images and the finitely many rows of a
recurrence without operators. An unindexed call of another recurrence
at fixed arguments has its own search. The outer round uses the value
that search returns. An uncovered index in the argument of an image
must remain visible to the check for missing rules.

A word domain gives a fixed list of columns even when arguments change.
The columns are parameters of the ordinary loop search. Agreement
compares every recurring phase at every tuple, leaving the columns
free in the condition that selects the answer. For example, on one
bit, starting at 1 and complementing the image of the previous row
gives 1 forever under the zero map. Under identity the rows alternate
between 1 and 0, so the default result is 0. The caller can test the
same column to distinguish the two cases.

On an infinite domain, a step can introduce a fresh image at every
round. For example, shifting each free Boolean generator to the next
is a hom. Starting at the first generator and adjoining it to the
image of the previous row gives a strictly increasing sequence.
Searching for a repeated symbolic row need never end.

`fixed_point_transformer::operator_rounds` expands plain helpers and
checks for a seed s at zero and a single step F at each later index.
The step can read the previous value at the same tuple. The proof
uses independent parameters for the tuple, and two arbitrary elements
x and y subject to y = F(x). Write A for s ≤ x ≤ y and B for y ≤ x ≤ s,
in the Boolean order. The proof obligations are

- At x = s, A or B holds.
- A implies y ≤ F(y), and B implies F(y) ≤ y.
- Under A or B, each comparison P using the call has P(y) equivalent
  to P(F(y)). Here a fixed actual argument can specialize its parameter.

The first two establish that no tuple can enter a nonconstant cycle.
The third makes each observed truth constant from the first successor
on, including along an infinite chain. For instance, for F(x) = s | h(x)
with a hemi h, every row contains s. Once a row strictly contains s it
cannot return to s. If the first successor is s then s is fixed.
The proof uses `operator_domain` as a premise for all choices of the
maps. The indexed successor used in the question shares its images
with the caller. The comparisons are those in which this very call
stands as written. `k(A())` and `k(1)` are two calls, also where
`A()` is 1. If P(s) and P(F(s)) also agree for every comparison, the
seed itself answers the question. The trace writer keeps the successor
with its written arguments, since one that folds away can still read
a step that a finite trace does not have.

A bare term or a call used as an argument needs the value itself.
Proving F(F(s)) = F(s) at every tuple suffices, even if the seed and
successor are incomparable. Failure to establish the required property
calls for an explicit index. There is no cutoff on the number of rounds.

**Values by need.** `recurrence_values` calculates the call of a step by its rule. A call that
stands in the body is calculated when it is met, and remembered. So the state holds the calls
that some step has needed, and nobody has to say beforehand which these are. A step that reads
further back than every one before it makes the state larger, and the search goes on with that.

**Sharing a value.** When a rule passes on its own arguments, the search can
remember the call directly. For other arguments it first tries fresh parameters.
A value at those parameters serves every instance, so `f[n](x) := f[n-1](x + {1})`
needs just one such calculation per index.

If the calculation at fresh parameters fails, the search retries with
the actual arguments and remembers which calls need them. This applies
both to recursion at the same index and to missing rules, as in
`h[n](x) := x = 0 || u[n](x)`.

A head such as `g[n](x, x)` selects by argument value. The search remembers
the computed arguments, since `2 | 1` and `(2 | 1) | 1` are one argument.
When comparing predicate rounds, `rule_of` can keep the bodies under the
equalities that select them, in rule order, with a final head covering the
other tuples.

**Arguments of a round.** Independent variables already range over all tuples.
For a call at a constant, a repeated variable, a stream read or a computed
argument, the search also follows the relation at fresh typed parameters.
Where a head asks whether two arguments are equal, as `g[n](x, x)` does, two
rounds of the relation are compared on each side of the comparisons that the
heads ask, at any width and in any algebra. A list of
tuples is left only where a call goes down within a round.

`follow_indexes` follows the moving index through the calls a rule makes.
A countdown confined to one round can follow the supplied arguments.
When it also reads earlier rounds and needs concrete arguments to reach a
base, the search registers the finite table before calculating its cells.
Calls within a round share those cells. A variable or stream can read the
selected predicate round by equality with each tuple.

When `settled_value` finds an ordered sequence of rounds or a strict decrease
of a finite argument on every recursive read, the search can follow just
the supplied arguments. An increasing or decreasing value can stop at
its endpoint. None of these shortcuts changes the fallback of the call.

**Reaching an equality on words.** `settled_value` first checks that
all recursive reads have one delay and that the starting rows for all
residues agree. For a constant predicate seed over wrapping words,
`word_orbit` checks the step with each recursive read in turn set to
the opposite truth. Each alone must force that truth. With all reads
set to the seed, the result must change from the seed exactly on an
equality `A(x) = B(x)`. The equality can come from a repeated parameter
or from the body. Each read gives a move from x to the tuple it reads.
After k iterations the tuples that changed are exactly those that can
meet the equality in zero through k − 1 moves. These sets grow and the
word domain is finite, so the whole relation settles.

Write `D = A - B` in wrapping arithmetic of width w. The first move can
take a tuple into a smaller set. On that set each move M must add a
fixed stride to D. The search takes `d_M = D(M(N(x))) - D(N(x))` for
one first move N with the moving coordinates set to zero. Only parameters
preserved by every move remain. It then proves this identity for **every**
N and x by arithmetic normalization or by ruling out a counterexample.
An unproved identity leaves the ordinary iteration in charge.

From each first image `N(x)` the differences run through `D(N(x))`
plus every sum of strides. Modulo 2^w these sums are exactly the
multiples of the greatest common divisor of the strides and 2^w.
Indeed, repeated addition of the stride with the fewest trailing
zeros already gives all those multiples. For d the bitwise OR of the
strides, the two sides at `N(x)` need only agree on the low bits selected
by `~d & (d - 1)`, all bits when d is zero. The initial equality counts
separately. For example, `M(x,y) = (x, (y | {1}) + {1})` visits every
even second word, and may start at an odd one. It reaches the diagonal
exactly when x is even or x = y. This formula applies to the whole
relation before the caller supplies either argument.

Term equality, formula equivalence and comparison of rounds use
`same_over_unresolved_calls`. It asks each comparison directly if no
call needs an interpretation. Otherwise a single interpretation can
distinguish the two sides, while equality must cover every interpretation.

**A fixed point inside a round.** With another empty place the round `y[i,](x)` of
`y[,](x)` is itself a fixed point. It gets a search of its own over the next empty place
(`whole_row`), and so does a call `y[n-1,](x)` in a rule. Each index of a call is marked with
the search whose rounds change it (`moves_t`), and the search that changes it last keeps its
value and its circles (`home_of`): an earlier row belongs to the outer search, a cell of the
row at hand to the inner one, and a call at fixed numbers to the outermost. So the state of
the outer search holds the rows that its next round can read. An inner search that needs a
value of an outer one ends, the outer one calculates it on its own stack, and the inner one
begins again. A chain of three hundred rows then nests no calls of the engine.

The outer state says nothing of what goes on inside a row. `follow_indexes` therefore
refuses what could carry it into the next round:

- an earlier round read at an inner index. A relation that hands both indexes on, as
  `z[m,n]`, and counts the outer one down inside the row would otherwise tell the parity of
  the row, whatever the state says;
- a head that compares an outer and an inner index. It takes over later in each row. With
  `d` going round as T, T, F, F, the rows of `y[n,0]() := T`, `y[n,n]() := d[n]()` and
  `y[n,m]() := y[n,m-1]()` are T, T, F, F, and the first two alone look settled.

It also refuses a row of the requested relation that is started at an inner index, since
that one starts a further one in turn. For all three, an index that no rule reads counts like
any other. A written number in the call is the same in every round. Only a head that
compares two indexes makes the search go on past it.

**A call without a value** needs its own, or no rule takes it where the definitions leave it
open. The active calls are distinguished by their whole typed trees, including indexes
and arguments. A failure belongs to the call as it stood in the body. Only a value
that still holds that call when all is put in needs the error. For every other value
the reason stays in the report and is not printed.

What the repeat says is told before any value is chosen:

1. one relation over the whole repeat: the fixed point;
2. steps that hold the fixed point itself, as `r[n]() := !r[n-1]() || r()`: an error, since the
   loop hangs on the value that is asked for;
3. steps where a missing definition can change the answer.
   `p[n]() := !p[n-1]() || q()` from `T` alternates while `q()` is F and stays `T` while it is T.
   The fixed point call keeps its fallback until the definition is available.
   A missing rule may read a stream. At a given sample, equal arguments of
   the same call must give the same value. If two rounds of the repeat
   differ for every interpretation, case 4 applies;
4. several distinct rounds in a loop, which has a first round, a last round and a default.

**Where a loop begins.** The states repeat from some step on, the values possibly from an
earlier one: a state holds the steps a rule reaches back to, and is compared only past the
largest number written. Every index that moves has to be past it: with `g[n,1]() := T` and
`p[n]() := g[n,n-1]()` the step 2 still takes the rule of a number. `first` and `last` belong to
the requested relation. From the repeated state the search goes back as long as the
whole round before agrees with the one a turn later. A step without a value ends the
way back. Only then is the chosen round read at the arguments of the call.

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
read and a fixed one. For finite traces, take the end at the step itself
and at every later position tested by an end guard. Assign a variable to each stream and position shared across
both conditions, then ask ordinary formula equivalence. No interval needs
to be traversed step by step.

Over finite traces `rules_over_finite` guards the reads introduced by
the rules, including those a rule passes to another indexed call.
The arguments of the call asking for a fixed point supply no guards
to that search. Otherwise a missing sample at zero could hide the
only step at which two predicates differ. An independent fixed point
in a rule contributes its selected text through `with_fixed_points`.
The inner call is expanded apart from the rule. Its parameters and the
names bound around it can acquire reads when the text goes back in.
In particular, when the inner rule binds `h`, eliminating the operator
in `ex h:hemi<sbf,sbf> h(x) = h(x)` could leave just T. The expansion
for a rule stops before guarding and eliminating operators. The enclosing
rule then sees the comparison with the reads of `x` in scope. If it
reads the previous step, the round differs from T at zero. That one
difference separates the rounds for the whole relation.

For a selected round, including `first` and `last`, `value_at` gives
`call_writer` the indexed call with the original arguments. The writer
uses the original rules so that even a read in a term that folds to a
constant reaches its comparison. For a default or an explicit expression
the search returns the fallback itself. The usual finite comparison
guards then see just the reads in the answer.

For example, let `r[0](x:sbf) := x = x` and `r[n](x:sbf) := r[n-1](x)`.
The rounds agree. In `r(h(o1[t+1]))` the linker can put the read in
the formula defining a value `v`, leaving just `r(v)` in its scope.
`reads_other_steps` asks `comparison_reads` about the names in scope
at the call, following one value through another. It also checks the
original rules of calls inside the defining formula. One possible
missing read suffices to keep the selected text. If two scopes share
the subtree `r(v)`, the writer can give both the text `v = v`. Each
comparison then gets the reads of its own binding. At the last step
the equality for `o1[t+1]` is false. With `o1[t+1*]` it is true.

A head such as `r[0](x, x, y)` tests positions one and two to choose a
body. A comparison in the body can read the third argument even where
that argument had no part in choosing the rule. `observed_arguments`
follows the same parameter substitutions back from the positions tested
by heads first, then from other uses. The first set determines which
arguments must exist for rule selection, including through a permutation
of arguments. The second pass completes the set of observed arguments.
Both predicates and functions use these sets. The same check for a
missing read applies to a named value as to the stream itself. Tau
refuses a possibly missing argument needed to select the rule, even
with a star. Put that case split in the body.

An infinite comparison that needs a sample before zero stays open.
The writer expands the returning indexed step for the start check. Its
predecessor can be a base case with the same simplified value and no
read. For instance `f(y) := y | y'` is constant, yet the comparison
`f(o1[t-1]) = 1` asks for a sample at step −1 when read at zero.

### Distances between moving indexes

`find_unused_indexes` removes a coordinate from the key only if the
family covers the indexes and no head tests the coordinate, no rule
shifts it or uses it as data, and every position receiving it is itself
unused. In `g[n,0]() := T` and `g[n,m]() := g[n,m-1]()` the first position
is unused. Without the base case it is not: there is a separate open call
`g[n,0]()` for each n.

Before enumeration, `follow_indexes` starts with the index of the first empty place
moving. Its initial value is above every number a text can name. An index of an inner
search is any number (`inner_index`).
`index_relation::calls_of` keeps the fixed numbers and applies
the heads in rule order. Each moving index is recorded by its distance
below the largest moving index. A return to the same distances and
numbers needs no further walk.

For each signature and pattern of fixed numbers, Tau counts the ordered
pairs of moving positions once, and today refuses a spread greater than the
total count so far times the largest written shift. This can refuse a
question that has an answer, where argument values or a later equality of
indexes exclude a path.
An explicitly indexed call needs no such check.

## What has to stay true

- `rule_of` selects the most specific matching head and breaks ties by
  definition order.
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
- `call_writer` folds a copy to tell which calls have a say. It looks up
  reads in the original subtree, which still occurs in its binding even
  when a child in the copy has folded. It folds the
  arguments compared for a repeated parameter the same way, leaving calls
  that still matter to be written out. Only the original arguments go into
  the body.
- A new way to tell two arguments apart belongs into `arguments_equal`, and "not decided"
  must stay without an answer there.

## What is missing

- A call at a constant index, `g[<:c>](x)`, is refused where a letter of a head would take it.
  The constant is one number at its depth, so the call is what it is at each number
  under the condition that the constant is that number. Only a head that has the constant
  itself, `g[<:c>](x) := ...`, takes it.
