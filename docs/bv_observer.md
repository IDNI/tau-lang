# Streaming one linear observation

A client that reads one fixed weighted sum of state words can sometimes
discard most of the state between ticks. This is useful for a reporting
stream or a running total. Keep the [full recurrence](bv_recurrence.md)
if the client needs individual balances, can change weights, or must
later resume full execution. For a universal equality use its
`check` method directly.

The observer consumes every event, even when its memory is empty. It
inherits the recurrence's wrapping arithmetic, fixed reset and unrestricted
inputs. It cannot decide solvency, preserve hidden guards or skip effects.
The interpreter, metering, solver selection and existing SDK calls are
unchanged.

## Example

With the two-account transfer in [the recurrence example](bv_recurrence.md#example),
include `boolean_algebras/bv/bv_observer.h` and use the same compiled
plan `p`, bit formatter and event. Check the optionals before use.

```cpp
auto o = bv_observer::compile(*p, {{"o1", bits(1)}, {"o2", bits(1)}});
if (o) {
    auto start = o->initial();
    auto tick = o->next(start.state, event);
    if (tick) {
        // Both values encode 7. The total needs no changing state.
        assert(tick->value == start.value && tick->state.empty());
    }
}
```

Supply a weight for every state word, including zeros. The value uses
the same fixed-width binary string as the SDK. The plan owns its tables.
Feed back only the state returned by this observer, starting at reset.
The byte vector contains `state_bits()` significant bits, low bit first
within each byte. Wrong lengths, nonzero padding or invalid input fields
give an empty optional. This check cannot detect same-size memory from a
different instance. State is for the caller's own stream, with no stable
serialization contract across builds.

## Why old outputs can be forgotten

Write $x'=Ax+Bu+c$ over $R=\mathbb Z/2^w\mathbb Z$. Let $L$ be the chosen
row and put $z=x-x_0$, $d=Ax_0+c-x_0$, $G=[B\mid d]$ and $v=(u,1)$.
Then $z'=Az+Gv$. The span of reachable displacements is

```math
K = \sum_{j=0}^{n-1} \operatorname{im}(A^jG).
```

Expansion gives one inclusion by Cayley–Hamilton. For the other, consecutive
all-zero runs differ by $A^jd$ at times $j+1$ and $j$. A unit input at tick
one changes the state at $j+1$ by the corresponding column of $A^jB$.
This uses no division and imposes no field assumption.

Once the current value has been emitted, the future effect of the old
state is its profile

```math
P(z)=(LAz, LA^2z,\ldots, LA^nz).
```

For the same future inputs, subtracting two runs cancels the inputs and
offsets. Their future outputs agree exactly when their profiles agree.
The first $n$ equalities imply all later ones by
[Cayley–Hamilton over rings](https://stacks.math.columbia.edu/tag/00DX).
Starting at $LA$ matters. For $a'=a+u$, $b'=a$, the newly emitted $a'-b'$
is $u$ and no past value is needed. Conversely, in $a'=a+u$, $b'=b+a$,
$c'=c+b$, observing only $c$ can still require all three words.

Compute $H_j=LA^jG$ up to $2n$ by propagating one row. Each column of
the successive blocks $H_{j+1},\ldots,H_{j+n}$ gives a profile of an
age-$j$ generator of $K$. Store one more entry $H_{j+n+1}$ during
compilation. It is the same linear combination of the first $n$ entries
for every profile, so every row operation preserves its meaning.

## Exact packing over a ring

Choose a nonzero entry with the fewest trailing zero bits $e$ among
all remaining profiles, excluding the extra entry. Every coefficient is
divisible by $2^e$, including the extra entry. Scale the pivot profile by
the inverse of the odd part to get pivot $2^e$. Subtract multiples to
clear that coordinate in every remaining profile. Division here only
extracts the quotient of a known multiple, modulo $2^{w-e}$. Its discarded
high bits annihilate the entire pivot profile. No even element is inverted.

Later profiles have zeros in all earlier pivot positions. Thus the first
pivot determines its multiplier uniquely in $w-e$ bits. Subtract it and
repeat. The packed state contains exactly $\log_2|P(K)|$ bits, the minimum
for distinguishing profiles over this whole module. The reachable set can
be smaller than its span. This is no claim of a minimum across arbitrary
nonlinear encoders on that smaller set.

At reset the memory is zero and the value is $Lx_0$. Each tick emits
$Lx_0+P(z)_1+H_0v$ using one-based indexing. The next profile is the shift
of the old one plus $P(Gv)$. Compilation reduces each shifted pivot and
each fresh impulse to coordinates and checks that the residual vanishes.
Linearity now proves the update by induction. The argument uses the
state-space quotient in [Forney and Trott](https://arxiv.org/abs/cs/0408038)
and the related [cut formula for abelian codes](https://github.com/openai/math/blob/main/preprints/Arithmetic-tensor-geometry-December-11-2026/build/main.tex#L7024-L7040).
No approximation is used.

## Cost and replay

For $n$ state words, $m$ inputs and $r\le n$ pivots, compilation takes
$O(n^3(m+1))$ fixed-capacity word operations and $O(n^2(m+1))$ temporary
words. It retains $O((r+1)(r+m+1))$ coefficients. One step uses
$O((r+1)(r+m+1))$ word operations plus input validation, bit packing and
output conversion. The bit count excludes the tables, current output,
allocator overhead and scratch space. Full rank and short runs can lose.
For $w\le64$, reducing unsigned 64-bit products and sums to $w$ bits
agrees with the original arithmetic because $2^w$ divides $2^{64}$.

After building the [replay driver project](bv_recurrence.md#work-and-replay),
run the following on Linux with Python 3.9 or later and one available CPU.

```sh
cmake --build build/recurrence --target bv_observer_replay
python3 tests/benchmark/bv_recurrence/observe.py build/recurrence/bv_observer_replay > observations.csv
python3 tests/benchmark/bv_recurrence/observe.py build/recurrence/bv_observer_replay --sustained > long.csv
```

Both modes start with the same specification and input maps. One returns
every state to the caller who computes the chosen value. The other compiles
an observer and returns just that value with its next memory. The driver
retains the same value sequence in both modes. All outputs including tick
zero are checked against independent integer updates after timing. The
four ratios on stderr compare execution, setup plus execution from an
existing plan, parse plus all setup and execution, and fresh process wall
time. Setup includes selecting weights and constructing initial memory.
Six fresh pairs alternate order. Failed pairs get no ratio.

The pool has one accumulated total and rotating age buckets. Each tick
adds the old sum of the buckets to the total, rotates the buckets, and
adds the new deposit to the returning bucket. The total and the sum of
the buckets suffice to predict every future total. A hand-written running
sum is therefore also possible for this particular example. The observer
derives its update from the supplied recurrence without a pool-specific rule.

## When does the setup pay off?

These synthetic cases compare **the two paths in this revision** on one
pinned EPYC 9V74 CPU, Linux x86-64, Clang 19.1.7 `-O2 -DNDEBUG`, the
sbf/tau/bv pack and cvc5 1.3.1. Each column gives the median of six paired
time ratios, full divided by observer. Values below one favor full.
The plan column charges setup from a compiled recurrence. The next
column also charges parsing and recurrence compilation. Wall time
includes process startup and text transport. Other builds shared the host.

| Readout | Ticks | State bits | From plan | With parse | Wall |
| --- | ---: | ---: | ---: | ---: | ---: |
| Transfer with fee, sum of first two | 16,384 | 72 → 24 | 2.70× | 1.42× | 1.19× |
| Same, parity in high bit | 16,384 | 72 → 1 | 3.23× | 1.33× | 1.11× |
| Same, total | 16,384 | 72 → 0 | 4.05× | 1.43× | 1.13× |
| Last of three delayed words | 16,384 | 24 → 24 | 2.41× | 1.32× | 1.24× |
| 384-bit transfer, first account | 4,096 | 768 → 384 | 1.29× | 1.12× | 1.01× |
| Pool, 16 words | 16,384 | 384 → 48 | 14.42× | 1.45× | 1.36× |
| Pool, 32 words | 16,384 | 768 → 48 | 32.16× | 1.35× | 1.32× |
| Pool, 32 words | 128 | 768 → 48 | 4.32× | 1.09× | 1.09× |
| Pool, 32 words | 1 | 768 → 48 | 0.10× | 0.90× | 0.92× |
| Pool, 32 words | 131,072 | 768 → 48 | 34.94× | 3.24× | 2.72× |

For the 32-word pool at 16,384 ticks, median times from a compiled plan
were 130.79 ms and 4.21 ms. For one tick they were 20 and 194 microseconds.
The two paths sometimes trade places. In an earlier run before cleaning up
signed conversions, the 384-bit case had a wall ratio of 0.87× and the
32-word pool at 16,384 ticks had a ratio of 1.28×. Small differences are
within the observed variation.
At full rank the observer can still avoid converting hidden words to
named strings. That accounts for part of the measured gain. A specialized
integer loop with a known update avoids both APIs' conversion costs.
These measurements say nothing about node throughput or metering.
