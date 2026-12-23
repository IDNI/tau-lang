# Tables that change from step to step

Code: [`src/tables/`](../../src/tables). So far this is the store alone, which
nothing in the engine uses yet; a stream of functions is still refused when a
specification is read.

## What it does

A *table* of arity k over a Boolean algebra B is a Boolean function
`B^k -> B`. It is fixed by its 2^k coefficients, one **row** for each **key**
(a tuple of k values 0 or 1). A stream whose value at each step is such a
function is, by its meaning, 2^k ordinary streams.

A step of a specification over a table usually names a few keys and says one
thing about all the others:

```
bal[t](from[t]) = bal[t-1](from[t]) - amount[t]              a row is read and written
all a (a != from[t] -> bal[t](a) = bal[t-1](a))              every other key keeps its row
all a  votes[t](a) = votes[t-1](a) & gone[t]'                every row gets s(its row)
```

`tables::store` holds a table so that such a step costs the keys it names and
not the 2^k keys there are:

| the step | the store | cost |
|---|---|---|
| reads or writes the row of a named key | `get`, `set` | one operation of a hash map; after E bulk steps a `get` also applies at most `2*log2(E) + 2` functions |
| every other key keeps its row | nothing | none |
| every other key gets `s(its row)` | `bulk(s)` | one application of `s`; one composition on average |

## How it is put together

- A default row and a map from the keys whose row differs from it. The default
  row stands for every key that is not stored, so a table that is 0 almost
  everywhere takes the room of its other rows.
- A bulk step is applied to the default row at once and to no stored row. Each
  stored row carries the number of bulk steps that had happened when it was
  written, its **stamp**. `get` applies the functions that came after the
  stamp and stores the row with the current stamp.
- The functions come from a **family** closed under composition
  (`boolean_functions`: `s(p) = s1 & p | s0 & p'` by its two coefficients;
  `affine_maps`: `a*p + b` modulo 2^w). They are kept as a tree of partial
  compositions. Block (L, i) is the composition of the functions
  `i*2^L .. (i+1)*2^L - 1`, built when the last of them arrives if both its
  halves are there. The functions after any stamp are then covered by at most
  `2*log2(E) + 2` blocks, E being their number: the largest blocks that fit
  between the stamp and now.
- A block is kept only while a stored row can still be brought up to date
  through it. A row takes the largest block that starts where it stands, so
  once a block of the next size is built its left half is never taken again,
  and its right half only by a row written after the start of the larger
  block and not after the start of that half. Every other block is dropped:
  when the larger block is built, when the last row with such a stamp is
  read or written, and when a block starts before the oldest stamp. A right
  half whose left neighbour is missing is not asked about: the oldest stored
  row was written after the start of that neighbour, or it would be there,
  and not after the start of the right half, or that would not have been
  made, so the right half is one that a row takes. What
  stays is exactly the blocks that bringing the stored rows up to date now
  would apply: at most `2*log2(E) + 2` for each stamp in use, however long
  ago the rows were written.
- A constant function ("clear") makes every row the new default row: the map
  and all blocks are dropped.

## What else was considered

**One pending function for the whole table**, the row of a key being `f` of
what is stored for it. A bulk step would then only replace `f` by `s . f`. It
fails at the first write after a function that loses information: to write
the value `v` one must store some `r` with `f(r) = v`, and after "clear"
(`f` constant 0) there is none for `v != 0`. The same happens after a mask
`p & c`. It is right exactly when every bulk function has an inverse (`p + c`;
`a*p + b` with odd `a`), where `f^-1(v)` is stored. The stamp works for every
family, so the special case was not added.

**Applying a bulk function to every stored row at once.** Correct, and one
operation per stored row at each bulk step. With stamps a function is applied
to a row only when the row is read again, and a read applies at most as many
blocks as there were bulk steps since the row was written. That is not always
less work: the other method drops a row as soon as a function makes it the
default row, while a stamped row stays stored until it is read; and the
compositions of the tree come on top, at most one for each bulk step made
while a row is stored. A table with few stored rows that are never read again
therefore does more work than this method would.

**Keeping every block from the oldest stamp on.** Simpler. One row that is
never read again then holds about two functions for every bulk step since it
was written, without bound.

**A balanced tree or a list of the functions without composition.** A list
makes a read cost the number of bulk steps since the row was written. It is
what a family that is not closed under composition would need; none is in use.

## What has to stay true

- The row of a key not stored is the default row, and the default row is
  current after every bulk step.
- The value of a stored row `(r, e)` after E bulk steps is
  `s_E . ... . s_(e+1) (r)`. Reading replaces the pair by (that value, E) and
  changes no value.
- After every call the blocks kept are these and no others: for the stamp e
  of every stored row, the largest blocks that fit between e and now, each
  starting where the one before ended. `get` and `for_each` take exactly
  these. `bulk` may skip a function only when no row is stored, and `trim`
  may drop a block only when it starts before every stamp; `bulk` and `leave`
  may drop a half of a finished larger block only when no stamp lies after
  the start of the larger block and at or before the start of that half.
- A copy of a store shares nothing with the original: the interpreter copies a
  running specification, and a step of one copy must not change the other.

## What is missing

- The pass that rewrites a specification over table streams into one over
  scalars, and the step provider that runs it on a store.
- A representation that is never changed in place (a trie over the key bits):
  a copy is then one pointer, an earlier table is an old root, and equal
  tables have equal hashes. The map of this store is copied whole.
- Rows of several tables that are solved together, and the join and meet of
  all rows kept current.
- The table of an earlier step. `get` replaces a stored pair by the row
  brought up to date, a write replaces it, and a constant function drops the
  map, so the pair as it was is gone. Reading an earlier table needs, for
  every key a step touches, what the key had when the step began (its pair, or
  that it had none), with the number of bulk steps and the default row of that
  step, and the stamps of those pairs must count as stamps in use. A list of
  the values that were overwritten is not enough, because a bulk step changes
  rows without writing them.

## Tests

`tests/unit/test_tables_store.cpp` compares the store with the table listed key
by key, every bulk function applied to every row at once, on keys listed
(4 to 16) and on keys of 64 bits. It counts the operations: the blocks a read
applies and the blocks kept against the blocks that the stamps of the
stored rows call for, computed by the test itself. In part of the runs a copy
of the store is read at every key after every step, which shows that the
blocks kept are the blocks called for one by one, not only as many. The
random runs have up to a few hundred bulk steps; two directed cases carry the
counts to 20,000 and to 100,001 bulk steps.
