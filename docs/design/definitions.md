# Definitions and recurrences

Code: `src/nso_rr.*` (which rule takes a call, and the rounds of an expansion),
`src/normalizer.tmpl.h` (which recurrences are allowed, fixed points and loops). What the
user writes is in the README,
[Functions and predicates](../../README.md#functions-and-predicates).

## What it does

```
h(x, x) := T. h(x, y) := F. f(z) := z.     n h(f(0), 0)          T
g[0](y) := F. g[n](y) := !g[n-1](y).       n g[3](a)             T
                                           n g(a) fallback last  the value of a loop
```

A call is short for the body of its rule. Three questions come before a call is written out,
and each has one place in the code that answers it:

| question | place |
|---|---|
| which rule takes this call? | `expansion_rules::rule_of` |
| at which indexes does a rule apply, and which does it call from there? | `index_relation` |
| what does a repeated state of a recurrence mean? | the end of `calculate_fixed_point` |

## Which rule takes a call

**With an index or without.** A definition `h(x)` and a recurrence `h[0](x)`, `h[n](x)` can both
be stated. The one stated later has the calls without an index. `definition_places` keeps
this in every list of definitions, that of the session, of a text and of a REPL line: a rule
`h[n](x)` takes the definitions `h(x)` before it out. So a list that holds both forms was
stated in the other order, and whoever reads it needs no order: `h(x)` has these calls,
whatever its types. The definitions of the session count as stated before those of a text.

The most specific rule whose head has the name and the types of the call, at an index from
which its body can be built, and whose repeated parameters stand at equal arguments.
`rule_of` tells it from the call and the set of rules alone. It answers

- `takes`: with the body;
- `no`: no rule does, and the call stays, since a definition given later may;
- `waits`: an argument holds a call that is still written out, or a fixed point that is
  still calculated, and the rule depends on its value;
- `open`: the arguments are equal for some values and not for others. That is refused.

The types that are compared stand on the arguments. `transform_ref_args_to_captures`, which
prepares every set of rules and the formula they are applied to, gives each argument of a
call the type of its term (`type_call_arguments`): a body read as typed has none on the
`0:sbf` of `f[n-1](0:sbf)`.

A round (`expand_once`) holds every call against the rules once, the inner ones first. A
call that waits is asked again in the next round. So neither the order of the definitions
nor the order in which calls are written out can change a result: a rule with distinct
parameters does not look at the arguments, and one that repeats a parameter waits for them.
One case is left to the order of the definitions: two heads that fit a call and have as many
index variables and as many repeated parameters, `h(x, x, y)` beside `h(x, y, y)` at
`h(0, 0, 0)`. The one defined first takes it.

**Equal is a matter of value.** `arguments_equal` asks for every value whether the arguments
of each repeated parameter are equal, then whether they never are all equal, and gives no
answer when neither holds. The text of an argument would not do: it depends on what has been
written out and simplified, and `{1} + {1}` and `{2}` are one value.
The function is the only place that knows what equal means.

**Refused, and not split into cases.** A call `h(a, b)` could be written out as
`(a = b && ...) || (a != b && ...)` for a predicate. A function has no such term over every
algebra, and a recurrence would unfold both cases at every step. The message says how to
write the case split in the body.

## Which recurrences are allowed

Every index of a body is bound by the head, and no head shifts an index (`is_valid`). Beyond
that a rule may call what it likes, a later index too. An index of a call is a number, an
index of the head, or one less a number. A call at numbers has a value unless it comes back
to itself with the same arguments. With other arguments it may still end where a comparison folds:
`f[n](x) := x = {0} || f[n](x - {1})` at `f[5]({3})`. The check of a text writes calls out with
nothing folded (`calls_end_statically`), and there such a call has no end. So it asks
`comes_back_at_its_numbers` when a call at numbers stands below itself, and leaves the call
as it is. A call below itself is not enough: in `g[0](g[0](y))` one is the argument of the
other.

That no rule calls a later index would be enough for an end, and is not needed for one:
`g[1,n](x) := g[n-1,0](x)` calls a later index from `n = 3` on, and `g[1,1](x)` is `g[0,0](x)`
all the same. Nor does a fixed point need it.

A fixed point is refused when a call at an index it is calculated from comes back to itself
(`circle_from`, asked by `calculate_fixed_point`). Relations and indexes that it does not
reach do not count. Only the rule that surely takes a call is followed. Where the arguments
select the rule the expansion tells, as it does for every call at numbers: it refuses a
formula it comes back to.

## Fixed points and loops

`calculate_fixed_point` enumerates the call at 0, 1, 2 and so on until the state of the
recurrence repeats; its comment says what the state is. What the
repeat says is told before any value is chosen:

1. one value over the whole repeat: the fixed point;
2. steps that call a name without a definition: nothing is known of the loop.
   `p[n]() := !p[n-1]() || q()` from `T` alternates while `q()` is F and stays `T` while it is T.
   The call stays as it was written, with its fallback, since the name can get a definition;
3. steps of which it is not decided whether they differ: an error;
4. a loop, which alone has a first value, a last value and a default.

## What has to stay true

- Nothing but `rule_of` decides that a rule applies: not the order of a list, not a match of
  one head alone.
- The body of a rule is put in by `expansion_pass` alone (a round, or `take_call` for one
  call). It moves the numbers of the bound variables out of the way first: `ex 1` of a body and
  `ex 1` around the call are the same name.
- `expand_once` gives back the formula itself when no rule took a call. Its callers tell the
  end of an expansion by `took`, since a rule can also give its call back (`p(x) := p(x)`).
- Indexes need not fall. Whatever needs an end of the calls asks `index_relation` for it.
- Every list of definitions is made by `definition_places`. One that joins those of the
  session to those of a text is made by `add_given_definitions`, `with_called_definitions`
  or `add_called_definitions`.
- A new way to tell two arguments apart belongs into `arguments_equal`, and "not decided"
  must stay without an answer there.

## What is missing

- A recurrence that calls a relation with a repeated parameter at an index that moves, with
  an argument that moves too (`g[n](h[n-2](x), x)`), is refused. Without an index
  (`h(z[n](x), 0)`) it is calculated.
- The fixed point of a rule that calls its own index is refused, also where the argument comes
  to an end (`f[n](x) := x = {0} || f[n](x - {1})` at `f({3})`).
- A loop can begin at an index at which it does not go round yet, where a rule calls a later
  second index: the search begins at the largest number written. Then `first` and `last` take
  the wrong steps.
- A loop that hangs on a fixed point which a name without a definition leaves open, or on a
  call that no rule covers, is given its default (the questions marked `open` in
  `tests/repl/regressions/definitions.txt`).
- The default of a loop is not told when it is not decided whether two of its steps differ.
