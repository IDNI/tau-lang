# Numbers: signed integers, floating point, and overflow

Code: `src/boolean_algebras/bv/heuristics/bv_lowering.*` and `float_lowering.*`,
`src/floating_point/`, `src/boolean_algebras/bv/float/`, `src/overflow_mode.h`,
`src/rounding_mode.h`, `src/ba_types_inference_off.tmpl.h`. The user's view is in the
README, [Bitvectors](../../README.md#bitvectors) with the sections after it.

## One idea: three readings of the same bits

`bv[n]`, `int[n]` and `float[e,p]` (with `e + p = n`) have the same values, the
patterns of n bits, and they are the same Boolean algebra. They differ in how a
pattern is *read* as a number:

```
sat {9}:bv[4] < {3}:bv[4]          F      1001 read as 9
sat {-7}:int[4] < {3}:int[4]       T      1001 read as -7
sat bits({1.0}:f32) = {#x3f800000}:bv[32]     T
```

`&`, `|`, `'` and `=` act on the bits in all three. The reading decides the arithmetic,
the order, constants and printing, and casts.

**Why not types of their own?** A float as a *value*, with one NaN, is the other
possible design. Such a type has `2^n - 2^p + 3` values, which is no power of two, so it
is no Boolean algebra of bits. It would need its own quantifier elimination, its own
codes in the data game and conversions that are relations. With the bits as values
all of that exists already. The price: the many NaN patterns are different elements,
which `=` and `<` tell apart. Arithmetic treats them alike.

## Signed integers

**A signed operator is written with the unsigned ones when it is built.** Two's
complement gives the same bits for `+`, `-`, `*`, `<<` and `=`. For the order, with
`m = 2^(n-1)` and sums modulo `2^n`,

    a < b (signed)   is   a + m < b + m (unsigned)

and `min`, `max`, `>>`, wider casts, `/` and `%` are written out in a similar way
(`bv_lowering.h` lists them). The other way was to teach a signed order to every
engine: the bit blaster, predicate blasting, the finite sweep and the linear
arithmetic of anti-prenexing, the data game, code generation. This way none of them
has changed, and what they can do for unsigned numbers they do for signed ones.

**What a node means is told by the types of its operands.** `<` over `int` operands is
signed, over `bv` operands unsigned. A lowered node reaches its operands through casts
to `bv[n]`, so it reads as unsigned, and lowering it again changes nothing. A pass that
changed the meaning of `<` in place, and relied on having run once, would add `m`
twice when a typed tree is typed again (a definition, a history entry, an update),
and answer wrongly without a message.

**A shift reads its count separately.** Check the type of the count before giving
it the working width of the shift. A signed cast, a typed zero and a literal
marked only `:int` already have a reading. After conversion the cast that carries
an unsigned count into a shift of an `int` can look like a signed cast in the
source. A shift typed already keeps that conversion. So the question whether a count
is signed is asked when the shift gets its type, and never again
(`term_typer::shift_step`). In `x << (bv[4]) y` over `int[4]` the two casts keep the bits
and fold, the count of the typed shift is `y` itself, and a normal form or the call of
a definition that asked again would refuse what was right. The printer writes the cast
over such a count.

**A comparison names its operands as they are written.** The order of floating-point
numbers is written with five unsigned comparisons, in two forms: `x < y` speaks of `x`
first, and so does `x > y`. `solve --min` and `--max` read the order of the unknowns
from the typed tree. Reading it from the source instead would not serve a history
entry, nor a tree that a program gives, since both are lowered already.

**It happens in the construction hooks**, so a comparison that an engine builds itself
is signed too. The printer goes the other way (`raise_bv_readings`) and shows the signed
operators where it knows the shape. A shape it does not know stays under its casts and
reads back to the same formula. A tree read as written, with the hooks off, is lowered
at the end of its typing. A comparison that folds to `T` or `F` there is built once more
without folding, also where the hooks are on: it keeps the streams and variables that the
checks of a specification and `solve` look for, and folds later, in the normal form.

**A signed atom keeps its variables.** `x <= {127}` over `int[8]` holds for every value,
and `{0} % w` is 0 for every `w`. Folded as they are built, they would take `x` and `w`
out of the formula before a command reads it: `sat` would not refuse the free `x`, and
`solve --max` would give it no value. `lower_bv_readings` builds such an atom or term
once more without folding, and it folds later, in the normal form, as one over `bv[n]`
does.

**Rounding is toward zero** for `/` and `%`, as in C, C++, Rust, Java and in the
operators of SMT solvers. Python rounds down. `>>` copies the sign and rounds down.

**A bare `1` is refused at `int` and `float`.** In a Boolean algebra `1` is the top, all
bits one: 255 in `bv[8]`, -1 in `int[8]`, a NaN in a float. At `bv` this is an old trap.
At the new types it cannot be written. On an *input stream* every decimal is the number
it names, `1` included, since programs send decimals.

## Which solution plain `solve` prints

`solve_path` leaves equations of an arithmetic type together. Reading `x = t` as an
assignment first would give every input of `t` left free by the other equations all
ones. Instead, `solve_arithmetic_partition` substitutes known constants, then chooses
how to solve what remains. Pure equalities within `lgrs-max-vars` start with all
bits set. A remaining arithmetic operation calls for the bitvector solver's model.

In two bits `x = {0} + u` reduces to `x = u`, so both get 3. In `x = {0} - u` the
difference remains and the model gives both 0. There is no general preference for
zero in arithmetic. In four bits `x + u = {3}` gives `x = 4` and `u = 15`.

Under quantifier alternation the bit solver gets the first chance at a
model. It takes the low branch wherever it can still reach true. If the
first table runs out of room, the tables double up to the retry bound,
with the product width fixed by each size. A refusal or a full last table
leaves the model to cvc5. The two can choose different values. The same
sizes apply with a time or memory limit, and every attempt keeps the
original deadline. A limit can end the search at any of them.

`solve --min` and `--max` first read the extreme from the decision diagram of the
bits, also for a formula without alternating quantifiers, which then gets the smaller of
`bv-bitblast-max-nodes` and `bv-bitblast-qf-max-nodes`: from the highest bit down, a bit
takes the wanted value if the formula can still be true with the bits fixed so far.
Where the bits decline, cvc5 finds a model and moves it bit by bit; without a quantifier
one cvc5 solver keeps the bits as assumptions. Under a time or memory limit, or when the
caller can cancel the command, each bit is asked by a solver of its own, since a session
can be neither forked nor cut into slices.

## One reading of a formula for cvc5 and for the bits

A question over words goes to cvc5, to a decision diagram of its bits, or to one after
the other. `read_formula` (`bv_ba_solver.tmpl.h`) reads the tree for both. It has one
table of the operators and writes its terms through a parameter: `cvc5_terms` makes them
in cvc5, `word_terms` (`cvc5_bitblast.h`) in a table of its own, which no solver holds.
So a shift by the whole width, a division by zero or the sign of an order cannot be read
in two ways, and a question that the bits decide makes no term of cvc5. A question that
they leave is read once more for cvc5.

*Why not two readings?* They would agree by care alone, for each operator and each width.
*Why does `word_terms` keep the operators, where the circuits could be built during the
reading?* The order of the variables, the widest product and whether a shift is computed
have to be known before the first node, and the values that are read no more are found by
walking the terms.

One table keeps the answers, a row for each question, with a place in it for each way to
decide (`closed_decision`). An answer goes into the place of another way only where that
way would come to it alone. The quick way counts its work and may leave open what the
others decide, so it never reads theirs.

*Why not any answer for every way?* A question would then be open or decided by what was
asked before it.

### The order of the bits

The size of a diagram hangs on the order of its variables, the answer does not. The bits of
the variables that one comparison reads stand side by side, bit i of each beside bit i of
the others, as a carry and `x = y` need it. Other variables stand one after the other, each
near those it shares a conjunction or a disjunction with. The elimination of quantifiers
(`blast.tmpl.h`) and this table take the same order (`bit_places`, `data_bdd.h`).

Comparisons in one conjunction or disjunction can also tie individual
bits, as in `x & 4 = 4 <-> y & 4 = 4`. Masks, constant shifts and
division by a power of two can select such bits. The order groups the
variables involved. Unrelated comparisons with constants can keep
each variable's bits together.

A question that is asked for its values keeps all variables side by side. The values are
the first ones in the order of the bits, so another order would give others.

## Floating point

**One implementation of the operations, used three times.** `float_core.h` computes IEEE
754 operations for every format, over a type of words it gets as a parameter:

| words | used by |
|---|---|
| numbers (`float_words.h`) | constants, `run`, generated programs |
| bits of a decision diagram (`float_circuits.h`) | the data game |
| terms of a question (`float_terms.h`) | questions to cvc5, and to the bits, as plain bitvector formulas |

So the three cannot disagree, and the small formats, where every pair of values can be
tried, test the code that also runs for `f32` and `f64`.

*Why not cvc5's floating point?* By default it takes `f32` and `f64` only. Its option for
other formats is marked experimental, and in a comparison with an exact reference it
converted wrongly between some small formats (`float[4,4]` to `float[5,3]` turned 1.0 into
0). *Why not the machine's?* Processors differ in the NaN they give, compilers may fuse
`a*b + c`, and C leaves several cases undefined. A specification must have one answer
on every machine.

**Arithmetic gives one NaN.** IEEE 754 leaves the pattern open. An operation of Tau that
computes a new number gives sign 0 and fraction `10...0`. There are no flags and no traps,
since a specification has no place to look at them. `-x`, `abs` and `copysign` act on the
sign bit, of a NaN too, and `min` and `max` return one of their operands as it is.

**`=` is identity of the bits**, so `{0.0} = {-0.0}` is false and a NaN equals itself.
Replacing equals by equals has to be sound; every normal form rests on it. C's `==` is
`feq`.

**`<` is the total order of IEEE 754**, and C's comparisons have names (`flt`, `fle`, ...).
With C's `<`, `x >= y` would not be `!(x < y)` when a NaN is involved, and every rewriting
of an order would need an exception. The total order is an unsigned order of the bits
after a simple change, so comparisons, classes (`isnan`) and signs never need a float
circuit.

**An operation that rounds is a call that no engine looks into.** It stands in the tree as
`bf_float_op` under a cast. A float `+` left as `+` would be read by the bitvector
engines as a sum modulo `2^n`, and be wrong without a message. The node holds the
operation, the formats and the rounding mode, so a tree means the same wherever it is
used.

**Rounding is a directive** (`rounding up`), as `overflow` is, and is fixed when a formula is
typed. A decimal constant is always rounded to nearest, so that a printed value reads back
as itself under every mode.

**Formats** have 3 to 15 exponent bits and a precision of 2 to 113, at most
`2^(e-1) - 1`. Outside that bound a format is degenerate: the square root of a number can
be subnormal, and a solver can give a wrong answer there. `exp`, `sin` and the like are left
out: libraries round them differently, so there is no one answer.

## Overflow

`overflow on` wraps at the declared width. Under `overflow off` the width is part
of the type: a sum is one bit wider than its wider operand, except beside a bare 0,
which has no bits (`exact_width`), and bits are dropped only by a written cast.

An annotation such as `{1}:int` fixes the family even when its width is to be
inferred. The segment that holds a variable, constant or binder keeps that
family as a constraint. In particular, the format of a floating-point sum
can supply the format of `{1}:float` but cannot turn `{1}:int` into a float.
The term reader checks the family and any written width before it replaces
the annotation with a type id. It keeps that check once per type id, so an
argument and a whole atom report the same unknown name on every round.

A parameter belongs to its definition through every round. In
`f(x) := x`, the width of a free `x:bv[8]` in the main formula cannot
give the parameter eight bits. When the outer scope updates its variables
it leaves the names bound in each head to the definition's scope, just as
it leaves a quantified name to its quantifier.

For signed differences and the width of a numeral under unary minus see
[Typed widths](../../README.md#typed-widths-overflow-off). `behind_minus`
applies only to a numeral without its own signed type.
A partial cast in a join or meet must be defined for every
value of the bound variable.

Under `overflow on` the operands and the result of ordinary arithmetic have one
width, and the count of a shift has its own. Under `overflow off` the operands keep
their widths, linked by the width rule of the operation, and the count of a shift
must be a written number. A cast separates its operand from its result. Under
`overflow off` an argument of a call of a name with no definition and no type can
have a width of its own; where the name has a definition, the argument has the type
of its parameter. See [the type of a definition](definitions.md#the-type-of-a-definition)
for the order in which the body, calls and defaults supply these types.

In a function `guess_numbers` gives a bare numeral in `min` or `max`
the width required by its position, then tries the operand beside it.
At a shared position it uses the wider of the available operand types.
The printer keeps a conversion between signed and unsigned words in
`min` and `max`. Dropping it would leave operands of different families,
even when the result type alone gives the width.
An indexed function must keep one result type. It can use `min` and
`max` under `overflow off`, but the operations tested by `can_wrap` are
refused. Division and remainder in this mode need a formula to carry
their domain condition, even without an index.

**The bits of a bare 0.** The width table gives a bare `0` no bits, so `x + 0` has the
width of `x`, and `0 / y` has none either. That is right for the number 0, and at `y = 0` the
quotient can be any other. So the widths are settled by the table first, and a second
pass, operands first, gives each term the type that holds its numbers
(`hold_numbers`). Where its place gives the quotient no width, a divisor known to
be nonzero leaves it at zero bits. The same check as for a division mark
(`nonzero_word`) recognizes a written nonzero number or a set bit in a union.
Thus even the widest word can take `0 / {1}:bv[1]` as a summand. A divisor that
can vanish gives the quotient its own width, so adding it can require a carry.
The sides of a comparison meet at the type that holds both. Giving the quotient
that extra width in the table itself would reject `x:bv[8] + (0 / y) = z:bv[8]`
even where a condition covers the case of zero.

**Division at zero.** In an exact formula the typer keeps the operands
of `/` and `%` across folding and signed lowering, each with a mark. The mark
goes where the text covers the divisor (`without_covered_divisions`): with the
divisor 0 the formula folds to one that does not hold the quotient, as in
`y = 0 ? z = 0 : z = x / y`. What is covered is then an operation like any other
to all that reads the formula. The typing asks this at its end, and it is
asked again after calls are expanded, since a call can bring the case or the
zero.

For a mark that is left, `division_readings` gives the result a name at the step
and inside the binders its operands need. At a nonzero divisor the name stands
for the ordinary result. At zero the result is unknown. Equal typed operands
at the same step agree for each operation. In particular `o1[t]` and
`o1[3]` name the same sample at step 3.

`division_reader::in_one_scope` groups statements with open divisions
and no temporal operator in their bodies. It combines invariants and
groups goals by their sole possible step when the clocks determine one.
For `F a && G b` it includes `b` at the witness of `a` if the operations
match and the combined invariant has no lookback. Under negation the
same grouping applies to failures. Goals forced together by data alone
can remain separate.

`decide_divisions` first tries independent results to avoid pairwise
equalities between nested divisions. If the bounds disagree, it uses
the equalities where available. A strategy must respect them from the
start. If the bounds still disagree, the user must specify the zero case.

Both readings are asked in two places. A formula is asked where it is decided, a
command before any of its routes, since a normal form keeps no mark. A value of
type tau is asked where the value is decided (`settled_divisions`): it is one
set of programs wherever it stands, so no text around it can cover its zero.
An update that a run carries is asked by the revision (`plan_update`). A step that
decided it would fail, and the run would end where the update is only refused.

**It is a directive of the text and not an option of the tool**, since it changes what the
specification means. It must travel with the specification and not with the command
line. A typed tree holds its widths and no mode. A text does not say its mode: one text
can stand in two modes in one command, so whatever keeps a value by its text has the mode
and the rounding in the key.

**A definition from the other mode brings its own operators into an answer.** The mark
(`ext`) says that an operator computes at the width of its type. For an unsigned sum,
product or shift that is right in either mode, so an answer under `overflow off` marks
them all, and they print under a cast to their width. At zero the result of a wrapping division
is fixed and the result of an exact division is unknown. Each division,
remainder and signed sum keeps the mode in which it was typed
(`off_marked_as`).

The older option `bv-widening` computes the arithmetic of an atom at a sufficient width
and cuts the result once. The direct route widens the atoms with the streams in place.
The closed question, each play of a game and each move keep those widths through
substitution (`pack_own_width_scopes`), also where a play only asks who wins. A product
of two eight-bit operands stays at sixteen bits when a value takes the place of a
stream. The two options do not combine, and `overflow off` is the one to extend.

## What must stay true

- An operator that depends on the reading never reaches an engine over `int` or `float`
  operands. A new operator needs its lowering, its way back for the printer, and a row
  in the width table of `overflow off`.
- Lowering is idempotent.
- The operators the lowering adds carry the exact mark (`ext`), so that `bv-widening`
  does not widen them a second time. The mark speaks of the operator alone: like one over
  `int[n]`, it keeps its own width, and what stands around it is widened as if it were a
  cast (`bv_keeps_own_width`).
- No machine floating point in anything a specification can observe, reading and
  printing included.
- A text that is read again (a history entry, an unsat core) is printed with every
  type (`print_all_types_scope`), which raises the lowered operators. The lowering
  keeps `o1 < 1` over `int[2]` as `o1 + 2 < 3` over `bv[2]`. Read back under
  `overflow off`, that sum would get three bits, so `o1 < 1` is printed. An operator
  of the width rule is printed with its casts. Raising a raised tree changes nothing.
- `anti_prenex` treats a cast as something it cannot look into. An `int` variable is
  therefore shown to it as a `bv` variable for the length of a question
  (`bv_carrier_view`, `bv_written_view`).

## What is missing

- `overflow on` is still the default. The plan is `overflow off`, and
  `overflow_on_by_default` marks the one place to change.
- Under `overflow off` an indexed function still requires a fixed width across
  its steps. Division and remainder in a function still need a predicate
  to carry the condition on the divisor.
- The product, quotient or square root of two unknown floats is a circuit with a
  multiplier. In the data game that is out of reach from about 16 bits on, so a goal over
  `f32` streams that needs one may take very long.
- A quantifier alternation *through* float arithmetic (`all x ex y (y + y = x)`) is hard
  already at 16 bits. Quantifiers over comparisons alone are quick.
- A printed result does not say under which rounding its operations stand.

## Where it is checked

- `tests/numeric_oracle/`: `ieee_ref.py` computes every operation on exact fractions, with
  no floating point. It generates the tables of `test_float_core.cpp` and the
  `test_repl-numeric_independent_*` cases. **A solver is never the reference**: cvc5 and
  z3 were each found wrong on some small format.
- `test_bv_lowering.cpp`, `test_float_lowering.cpp`, `test_float_terms.cpp` in
  `src/boolean_algebras/bv/tests/`.
