# Checking a transfer and reporting several values per tick

Use `bv_monitor` when a caller needs a fixed list of linear readouts
and, optionally, one decision to update or hold the **whole** state.
For a transfer this can expose the sender balance, recipient balance and
total with only one changing coordinate. For a pool it can expose several
aggregates without saving the individual buckets.

**Limits.** This is an opt-in SDK monitor for a restricted executable
fragment. The interpreter, proof procedures, effects and metering are
unchanged. Each tick must still be supplied. A false guard emits the old
values. A malformed event is an error. Holds can be cheap enough that a
full-state loop with cached outputs wins. Compilation, wide arithmetic
and full-rank observations can also cost more than a direct update.

## Example

At width four, a payment of ten from the reset below fits the sender's
balance but would overflow the recipient. A payment of nine succeeds.

```tau
o1[0]:bv[4] = {12}:bv[4] && o2[0]:bv[4] = {6}:bv[4] &&
always ((i1[t]:bv[4] <= o1[t-1]:bv[4] &&
         i1[t]:bv[4] <= {15}:bv[4] - o2[t-1]:bv[4]) ?
        (o1[t]:bv[4] = o1[t-1]:bv[4] - i1[t]:bv[4] &&
         o2[t]:bv[4] = o2[t-1]:bv[4] + i1[t]:bv[4]) :
        (o1[t]:bv[4] = o1[t-1]:bv[4] &&
         o2[t]:bv[4] = o2[t-1]:bv[4])).
```

Include `boolean_algebras/bv/bv_monitor.h`. Use a fresh, unmodified
`api<N>::get_spec_as_written` result in the original BV pack context.
With `spec` its successfully parsed tree, request three rows in this order.

```cpp
using fields = bv_monitor::fields;
fields x{{"o1","0001"},{"o2","0000"}}, y{{"o1","0000"},{"o2","0001"}};
fields sum{{"o1","0001"},{"o2","0001"}};
if (auto m = bv_monitor::compile_guarded<N>(spec, {x, y, sum})) {
    auto s = m->initial();
    auto hold = m->next(s.state, {{"i1","1010"}});
    assert(hold && !hold->applied && hold->values == s.values);
    auto paid = m->next(hold->state, {{"i1","1001"}});
    assert(paid && paid->applied);
    assert((paid->values == std::vector<std::string>{"0011","1111","0010"}));
    assert(m->state_bits() == 4);
}
```

The total is 18 modulo 16, hence the third value is 2. An unsigned
comparison uses the wrapped values of its operands. The two explicit
tests above exclude overdraft and recipient overflow for this update.
A different guard may allow both. There is no general solvency check.

### Admission and calling convention

* Use `bv_monitor::compile(plan, rows)` for an existing unguarded
  [recurrence](bv_recurrence.md). Only `compile_guarded` accepts a
  conditional. It requires literal initialization and exactly one
  `always (test ? update : hold)`. The true branch is the same square,
  invertible system of simultaneous affine equations as the recurrence.
  The false branch must copy every state word exactly once using
  `oN[t] = oN[t-1]`. No missing, swapped or additional equations.
* The test is a conjunction of at most 32 comparisons using `=`, `!=`,
  `<`, `<=`, `>` or `>=`. Each side can use affine arithmetic on previous
  state, current inputs and literals. No current output in the test.
  All words have the same wrapping width from 1 through 384. The size
  and traversal limits of the recurrence also apply. Refusal yields an
  empty optional. An application can keep using the original interpreter.
* Supply 1 to 32 complete rows, including zeros. The emitted vector is in
  row order, with duplicates preserved. Tick zero consumes no input and
  has `applied == false`. Thereafter `applied` reports the chosen branch,
  even if an applied update changes nothing. Supply all inputs, including
  guard-only inputs, even on a hold. Strings are MSB first and exact width.
* Through width 64, `initial_words()` and `step_words(sample, inputs)`
  take native unsigned values. Bind each input once in `input_names()`
  order. A step validates all slots before any mutation, uses bounded
  stack scratch and reuses the caller's buffers. Failure returns false
  and leaves the sample unchanged. On success inspect `sample.applied`.
  Each slot is read directly. Input validation costs linear time in the
  number of inputs. This fixed schema requires no dynamic dictionary.
* Feed back only the same plan's own state, starting at reset. The size
  and padding checks cannot authenticate a same-size buffer. The state
  is private to this stream. Keep the full recurrence if you need to
  restore hidden fields or change the readouts later.

### Retaining a trace

Use `replay(events)` for a finite batch from reset. It returns a frame at
tick zero and at every applied tick. Keep the batch length to include
trailing holds. At tick $t$, take the values of the last frame with
`tick <= t`. The update applied exactly when $t > 0$ and that frame has
`tick == t`. An applied payment of zero still gets its own frame.

The monitor checks a new event against the previous state. On a hold,
both the state and all readouts stay fixed. Repeating the same complete
input must therefore hold again. After an applied update even an identical
input needs another check. Any malformed event rejects the whole batch.
For $a$ applied steps the trace owns $a+1$ output vectors. Use `next` when
only the current output is needed.

## Why joint compression preserves the guard

All arithmetic below is in $R=\mathbb Z/2^w\mathbb Z$. Write an applied
step as $x'=Ax+Bu+c$, translate $z=x-x_0$, and set
$d=Ax_0+c-x_0$ and $G=[B\mid d]$. An applied step now gives
$z'=Az+G(u,1)^T$ and a hold gives $z'=z$. Let

$$K=\sum_{j=0}^{n-1}\operatorname{im}(A^jG).$$

By [Cayley–Hamilton over a commutative ring](https://stacks.math.columbia.edu/tag/00DX),
$AK\subseteq K$. The initial displacement is zero. Induction puts every
reachable displacement in $K$, including those after any number of holds.
The guard may exclude much of this module. Omitting the drift can make
even an input-free recurrence look constant.

Let $L$ stack the requested rows. Use $D=LA$ for an unguarded step, as
in the [single observer](bv_observer.md). With a guard, use $D=[L;H]$
(vertical concatenation). A hold repeats the current output, so an
already emitted value may still be needed. Build $H$ from the state
coefficients of the following forms.

* For `=` and `!=`, use one row $a-b$. Subtract the **whole** affine
  rows, including input and constant terms, before centering. The
  difference is zero modulo $2^w$ exactly when the wrapped words agree.
* For unsigned order, keep both operands. At width three, $(0,1)$ and
  $(7,0)$ have the same difference but opposite order.

For example, start with $x=y$ and apply $(x+u,y+v)$ only when $x=y$.
If the readout is $x-y$, one $w$-bit coordinate suffices. On equality
it becomes $u-v$ and otherwise it holds. Every difference is reachable
in one step and a subsequent zero input repeats it, so fewer bits cannot
distinguish all future readouts. Other readouts or updates can require
more coordinates.

Take the joint profile $(DA^jz)_{0\le j<n}$. Equal profiles imply equal
guard decisions for the same input, since the constant and input terms
agree. They imply equal held outputs and equal applied outputs. On an
applied step the difference between displacements is multiplied by $A$.
Cayley–Hamilton supplies the last shifted row. A hold preserves the old
profile. This proves agreement of the entire visible trace and branch
sequence by induction, even for singular $A$.

### Computing the profile without storing the block matrix

1. Reduce the generators of $K$ to at most $n$ columns $C$. For each
   source row $r$ of the profile, reduce the augmented row $[rC\mid r]$
   using **only the prefix** for pivot selection. Carry all row operations
   through the suffix. Each surviving suffix $p_i$ is an actual form on
   displacements, so the compiler can calculate $p_iA$, $p_iB$ and $p_id$.
2. Choose a nonzero prefix entry of least 2-adic order $e$. Its odd
   factor is invertible. Normalize to $2^e$ and eliminate that column
   from the remaining rows by exact division of divisible residues.
   Each operation preserves the span. A zero prefix means a form vanishes
   on $K$ and so does its shift. This justifies stopping a row sequence
   early. Two possible suffixes with the same prefix agree on $K$.
3. The stored scalar $p_i z$ is divisible by $2^{e_i}$. Keep only bits
   $e_i$ through $w-1$. To encode a required row $r$, solve
   $rC=\sum_i a_i p_i C$ by elimination. Reject on failed divisibility
   or a nonzero residual. Check the applied and held outputs, guard
   forms and every shifted state row this way. Apply the resulting
   coefficients to the restored values, adding the appropriate input
   and constant terms. All evaluations use one old snapshot.
4. On the whole module $K$, the pivot values attain every tuple of the
   indicated multiples. Set the coefficients of the selected generator
   columns in reverse pivot order. Each next adjustment can reach any
   multiple of its pivot and preserves later rows. Thus
   $\sum_i(w-e_i)$ is the exact log base two of this profile's image
   size on $K$. This need not be minimal on a guarded reachable set or
   for a client observing only the truth of a comparison.

For $n$ state words, $m$ inputs, $q$ rows in $L$ and $H$ combined,
and $r\le n$ pivots, compilation uses $O(n^3(m+q+1))$
fixed-capacity word operations and $O(n^2(m+q+1))$ temporary words.
Each step uses $O((r+q+1)(r+m+1))$ word operations plus packing and I/O.
`state_bits()` excludes code, coefficients, current outputs, scratch,
padding and allocator overhead. When $w$ is a multiple of eight and
$\text{state bits}=rw$, every pivot order is zero. The monitor can then
copy whole bytes in the same order as the general packing loop. A single
reduced coordinate or partial byte still uses the general loop.

## Replay

Build the [recurrence drivers](bv_recurrence.md#work-and-replay) with
the BV SDK. Run on Linux with Python 3.9 or newer on one available CPU.

```sh
dir=tests/benchmark/bv_recurrence
m=build/recurrence/bv_monitor_replay
t=build/recurrence/bv_recurrence_replay
python3 "$dir/monitor.py" "$m" > compiled.csv
python3 "$dir/monitor.py" "$m" --trace --pairs 12 > trace.csv
python3 "$dir/monitor.py" "$m" --tau "$t" > interpreter.csv
python3 "$dir/monitor.py" "$m" --tau "$t" --long > long.csv
```

Each run checks reset, every emitted word and, where exposed, the branch
against a separate Python integer model. The interpreter emits the whole
state in decimal and exposes no branch flag. The transfer requests both
balances. For the small pool check the interpreter emits all four fields
and the monitor emits four aggregates. The compiled baseline gets the
plain update, a hand-coded guard, direct projections and cached output
on a hold. The scalar comparison uses one observer per unguarded row.

The three timings cover the prepared loop with output capture, parsing
plus setup plus the loop, and the entire child process including text I/O.
The word driver also charges input and output conversion in the loop.
The script alternates order across six pairs and reports median paired
ratios. Failed cases have no ratio. The per-process limits are 1.5 GiB
and 60 seconds (30 for interpreter runs).

### Retained trace versus a hand-coded guard

`--trace` compares `replay` with the hand-coded guard both copying held
outputs (`full`) and reusing them (`full-share`). Both sharing modes resolve
the output at every tick inside the timer. The ratios divide baseline
time by replay time within each pair, then take the median. The last two
columns use `full`. Clang 19 Release, one logical CPU on shared Linux.

| Batch | Loop vs full | Loop vs full-share | Parse + setup + loop | Process |
|---|---:|---:|---:|---:|
| 16,384 identical rejected pool inputs, 24 bits | 5.00× | 1.49× | 0.69× | 0.71× |
| 1,024 transfers, 511 applied, 384 bits | 1.19× | 1.30× | 0.57× | 0.80× |

The pool used 12 pairs. The shorter transfer loop used 60 pairs including
48 extra repetitions because its timing varied. The held pool needs just
the reset frame. Distinct rejected inputs still require validation and
guard evaluation. With 16,384 distinct upper-half inputs, the loop ratio
against `full-share` fell to 0.23× (six pairs). For both batches in the
table, the shorter hand-guarded source won
once parsing was included.

### Single-step measurements before batch replay

One Linux x86-64 host (AMD EPYC 9V74, Clang 19.1.7, installed Release
BV SDK with LTO off), pinned to one logical CPU per run. These are
synthetic SDK traces. Each number divides baseline time by the named
joint monitor time within a pair, then takes the median of six pairs.
Below one means the monitor was slower. The state column counts only
changing bits. Parsing varies with host load and can dominate short jobs.

| Baseline and workload | Events | State bits | Loop | Parse + setup + loop | Process |
|---|---:|---:|---:|---:|---:|
| Full, four 24-bit pool words | 16,384 | 96 → 48 | 3.22× | 1.41× | 1.24× |
| Full, 32 pool words | 16,384 | 768 → 48 | 36.12× | 1.52× | 1.47× |
| Four single observers, same pool | 16,384 | 143 → 48 | 2.88× | 1.07× | 1.07× |
| Full, 32 pool words, one event | 1 | 768 → 48 | 9.17× | 1.07× | 1.06× |
| Full, capped pool, 8,266 applied | 16,384 | 768 → 48 | 17.32× | 0.83× | 0.85× |
| Full, capped pool, all held | 16,384 | 768 → 48 | 0.54× | 0.71× | 0.73× |
| Full, transfer at 24 bits | 16,384 | 48 → 24 | 1.33× | 0.69× | 0.88× |
| Full, transfer at 384 bits | 1,024 | 768 → 384 | 0.88× | 0.73× | 0.81× |
| Full, all eight outputs, full rank | 8,192 | 192 → 192 | 2.89× | 1.15× | 1.14× |

The pool rotates buckets. Its four reports are the accumulated total,
the sum of the buckets, their sum and twice the bucket sum. Only two
independent coordinates change. At one event the loop is measured in
microseconds and timing noise can dominate. On guarded examples the
hand-coded baseline parses a shorter source. The monitor pays for the
conditional and every hold equation. Cache a compiled plan when the
same program is reused. For frequent holds the baseline already has
the previous outputs and can simply copy them.

The interpreter comparison uses the **same guarded transfer source** in
each arm, requesting both balances. This measures the cost of replacing
general interpretation for this fragment. It is separate from the
comparison with an already compiled, hand-guarded update above.

| 24-bit transfer vs interpreter | Events | Loop | Parse + setup + loop | Process |
|---|---:|---:|---:|---:|
| Named monitor | 512 | 9,143× | 55.89× | 31.71× |
| Native slots with conversions | 512 | 11,785× | 58.09× | 34.02× |
| Named monitor | 2,048 | 8,130× | 196.95× | 112.61× |
| Native slots with conversions | 2,048 | 12,898× | 207.72× | 115.26× |

Of the 2,048 events, 1,023 applied and 1,025 held. Median loop times
were 3,996 ms for the interpreter, 0.483 ms for the named monitor and
0.325 ms for native slots. The separate median process times were
4,145 ms, 37.3 ms and 36.6 ms. Ratios of medians can differ from the
paired estimates. These figures exclude transaction validation, storage
and consensus. No default Tau or node execution path is changed.
