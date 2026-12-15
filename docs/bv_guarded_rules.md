# Checking and running current-step bit-vector rules

An account may require a signature for payments over a limit. A second
rule may deny some of the same payments. Before accepting both rules,
the host needs to know if **any** input makes their demands incompatible.
At run time it needs the verdict for a particular payment.

The optional C++ header below handles these questions for a small fragment.
It has no effect on the interpreter, solver, CLI or stored specifications.
Use a pack with the bit-vector algebra. After `tau_init<N>()`, with
`N = tau_pack::node_t`, the following sequence prepares a rulebook.

```cpp
#include "tau.h"
#include "boolean_algebras/bv/bv_guarded_rules.h"

using namespace idni::tau_lang;

std::optional<bv_guarded_rules> prepare(const std::string& source) {
    using N = tau_pack::node_t;
    auto parsed = api<N>::get_spec_as_written(source);
    if (!parsed.has_value()) {
        parsed.print_pending();
        return {};
    }
    return bv_guarded_rules::compile<N>(parsed.value());
}
```

Use a successfully parsed tree in its original context. The returned plan
owns its data and may outlive the tree. The host still manages the parser
context and releases its references. No text parsing happens during evaluation.

* A missing plan gives no verdict. Reject the request or use the regular
  Tau API. A refusal must never authorize a payment.
* If `p.disagreement()` is present, the two zero-based positions refer to
  the flattened conjunction in source order. The result includes an input
  record and both values demanded of one output. This book cannot run.
* Otherwise `p.evaluate(event)` returns the forced outputs. Pass exactly
  the plan's input names, with binary strings of the declared widths,
  most significant bit first. There is no prefix. A malformed event or an
  unknown projection returns no result. A successful result may be empty.
  An inactive implication places no constraint on its output. Require an
  explicit allow value for any permission check.
* `p.evaluate(event, "o5")` projects the same result to one name. It
  validates the entire input record and visits only that output's rules.
  A missing assignment for a known output still means unconstrained.

## Amending a rulebook

If the host already stores rules separately, parse each complete
`always (...).` module with `get_spec_as_written` in the same live context.
Keep its tree alive with `tree<N>::geth(parsed.value())`. Replace the
affected handle on a successful edit and pass the entire ordered list to
the compiler. For example, given a vector of live handles named `modules`,

```cpp
std::optional<bv_guarded_rules> combine(const idni::htrefs& modules) {
    idni::trefs roots;
    for (auto& h : modules) {
        if (!h) return {};
        roots.push_back(h->get());
    }
    return bv_guarded_rules::compile_conjunction<tau_pack::node_t>(roots);
}
```

The host must bind those modules and their order to the authorized
version. Use handles only in their original context. On a failed parse,
refusal or disagreement do not install the proposed version. A successful
plan owns its values, so the caller can drop the handles when done.

For this fragment, satisfying every `always Aᵢ` means that at every tick
all the Aᵢ hold. Flattening the modules in order therefore gives the
same obligations and source indices as a single `always` over their
conjunction. Compilation charges the missing conjunction nodes, checks
stream widths and applies the same work limits across the complete list.
It rechecks writers from different modules against each other. Even a
one-clause edit requires rebuilding the plan. No earlier verdict is reused.

## Accepted language

The spec consists of a single `always` over a conjunction. Each conjunct
is an assignment of a literal to a current output, a guarded implication,
or a conditional with assignments or further branches. All leaves of a
conjunct write the same output. Guards combine negation, conjunction and
disjunction over unsigned comparisons (`<`, `<=`, `=`, `!=`, `>=`, `>`).
The left operand is a current input. The right operand is a braced literal
or another current input of the same width. An unconditional output may
also copy a current input if it is the only writer. Use ordinary i and o
streams with offset t. History, revisions, extra definitions and arithmetic
are outside this profile. Compilation may decline any unsupported shape.

For a family of identical rules, separate the transaction inputs from
per-account policy data. For example, a trusted host can supply i11 and
i28 from the active account record and i1 and i18 from the verified
transaction. It must enforce that separation itself.

```tau
always ((i1[t]:bv[24] > i11[t]:bv[24] && !(i18[t]:bv[384] = i28[t]:bv[384]))
    ? o5[t]:bv[24] = {0}:bv[24] : o5[t]:bv[24] = {1}:bv[24]).
```

Fixing i11 and i28 in the input record has exactly the effect of substituting
their values as literals. The program makes the same comparisons and
takes the same branches. This lets the host compile a shared template
once. It does not establish that a text supplied by a user belongs to the
template. The host is responsible for binding the authorized program and
row, validating signatures, metering, state transitions and storage.

## Why the test is exact

Each conjunct maps the current inputs to at most one required value of
one output. At any particular input the demands can all be met exactly
when no two present values for the same output differ. If they agree,
choose that value and choose any value where there is no demand. Repeating
this choice at each tick gives a strategy. If a pair disagrees, the
environment can supply its witness at the first tick. Testing every pair
of writers of each output therefore suffices. A solitary writer needs no
search. This argument relies on the current-input restriction and does
not hold for arbitrary temporal formulas or constraints on output sets.

### Checking multiple writers

For a given output, a sequence of implications ending in a literal
assignment can only demand that literal or leave the output unconstrained.
If all such writers agree on the literal, there is no pair to check. During
evaluation the first active writer suffices because a plan with a conflict
refuses evaluation.

If every writer of an output guards a literal assignment by an interval
on the same input, sort those intervals by their first value. Keep the
exclusive upper endpoint, or the end of the domain when the maximum is
included. Intersect bounds within each guard. Merge overlapping bands only
when they demand the same value, retaining the larger endpoint even when
one band contains another. A different demand on an overlap sends the
group to the ordered pair check. A successful index is disjoint. Only the
last band starting at or below the input could contain it. Checking its
upper bound preserves gaps, including when the input lies beyond all bands.

### Conjunctive orders

For two different fixed demands, ask whether both triggers can hold.
Collect mandatory comparisons from both implication chains. Direct
negation complements the three comparison outcomes. A disjunction,
conditional, negation of a compound guard or disequality between two
inputs uses the bounded search below. Comparisons against literals give
each input an interval with individual excluded values.

Represent x ≤ y by a directed edge and x < y by a strict edge. Reverse
the operands for ≥ and >. Equality contributes both weak directions.
Inputs on a directed cycle must all agree, since following the cycle
returns to the starting value. One strict edge on that cycle is impossible.
The two iterative graph traversals group mutually reachable inputs and
process the resulting components in dependency order.

For each component start at the greatest of the literal lower bounds and
the predecessor values, advancing a strict predecessor by one. Advance
past excluded values from any member. A successor beyond the maximum
is impossible. Check the result against every member's upper bound.

Inductively, every solution is at least this large on the predecessors.
Each bound above is therefore necessary. Every skipped value is forbidden.
Exhausting an interval proves the triggers disjoint. Otherwise the values
assigned this way satisfy every edge and literal, giving the least joint
input. Replay both original demands on that input before recording a
conflict. For 32 increasing heights starting at 1 or later, the earliest
last height is 32. A veto through 31 is compatible. A veto through 32
conflicts on heights 1 through 32.

### Remaining Boolean combinations

For a literal c mark zero and the points where the comparison can change.
The three bits of m encode the truth values below, at and above c.
The two low bits of `m ^ (m >> 1)` indicate whether to cut at c and
at c+1 respectively. Drop the successor of the maximum. One left endpoint
per resulting interval suffices for comparisons with literals alone.

For k inputs related by comparisons of the same width, take their common
cuts and keep the first k values of each interval, or all its values
if it is shorter. Within each interval, map the distinct inputs in
ascending order to these representatives. This preserves every equality
and order comparison, including ties and comparisons across intervals.
The resulting tuple takes exactly the same branches. Conversely each
tested tuple is a concrete input. Only the two writers' inputs enter
the product. Fill other inputs with zero in the witness.

Scan pairs (i,j) with i < j in descending lexicographic order. A forward
deletion pass can drop every occurrence before the largest first endpoint,
since its conflict remains. Dropping that endpoint would leave no
conflict. Keeping it lets the pass drop everything up to the largest
conflicting second endpoint. Thus the reported pair matches source-order
deletion when its checks all decide. The plan does not reproduce solver
warnings, work charges, traces or unknown results.

## Limits and cost

Compilation admits at most 32,768 syntax visits after the outer always,
depth 96 per conjunct (root depth zero), widths through 4,096 and 2^23
literal bits. The pair budget is 2^20. Charge both expression sizes once
for a pair settled by order or equal demands, or multiply by the
representative count for a product. Shapes outside the bounds yield no
plan if a decision would require an unexamined pair. These local limits
do not cap the initial Tau parse or define a consensus tariff. The product can grow
exponentially and a single output can have quadratically many writer pairs.

For a successful index of r single-input ranges, sorting costs O(r log r)
comparisons and lookup O(log r) after input validation. The graph passes
are linear in vertices and edges. With m atoms and maximum width w, the
ordered maps and exclusion sets give O(w m log(m+1)) time per order pair
and O(w m) additional space. These bounds apply after parsing.

With fixed input schema and bounded rule size, independent outputs require
no pair products. The plan uses linear storage and an ordered output index.
A projection costs a logarithmic lookup plus the selected writers and
input validation. Returning every output still requires at least linear
work. Reading one very large conjunction as text can dominate the call.

## Replay

From a Linux checkout with a C++23 compiler, run the focused test and
build the SDK consumers with the same compiler.

```sh
./dev preset release-tests-bvonly --target test_bv_guarded_rules
ctest --test-dir build/release-bvonly -R '^test_bv_guarded_rules$' --output-on-failure
cmake -S tests/benchmark/bv_guarded_rules -B build/guarded-replay \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang++ \
  -DTau_DIR="$PWD/build/release-bvonly/sdk"
cmake --build build/guarded-replay
python3 tests/benchmark/bv_guarded_rules/replay.py build/guarded-replay/bv_guarded_replay > results.csv
build/guarded-replay/bv_guarded_family
python3 tests/benchmark/bv_guarded_rules/order.py build/guarded-replay/bv_guarded_replay > order.csv
python3 tests/benchmark/bv_guarded_rules/amend.py build/guarded-replay/bv_guarded_amend > amend.csv
python3 tests/benchmark/bv_guarded_rules/amend.py build/guarded-replay/bv_guarded_amend --extended > extended.csv
```

The first driver checks numerical outputs against an integer oracle or
checks expected verdicts and ordered conflict positions. Both arms parse
the same text with Tau. The general SDK uses get_interpreter and step with
output sent to a sink, or realizable and unsat_core with realizability
enabled. The step clock includes conversion from binary strings to Tau
literals, stream handling and full output production. The plan accepts the
binary strings directly. It has no clock, input parser, update protocol
or output sink. Both arms return all named results on the timed step cases.
The script measures parsing, preparation, 32 steps where applicable, and
whole child process time. It uses six fresh-process pairs with alternating
order and caps of 12 seconds and 1.5 GiB per child. It reports ratios of
medians only for complete cases. Any numerical disagreement stops replay.

The second consumer visits 2^20 distinct in-memory account records in
permuted order. It checks each result against a direct integer calculation.
It reports source preparation, table construction and the loop separately.
The loop includes lookup, event construction, bit conversion and the oracle.
It exercises one shared rule with varying parameters. It does not load
2^20 independent programs or process network transactions.

The order driver checks opposing clauses against the general SDK. It
verifies the returned witness against the original inequalities. For fee
tiers it checks 512 complete records against integer arithmetic, including
gaps where the output must stay unconstrained. A second positional argument
can point to a previous build of the same driver binary for a plan-to-plan
comparison. It reports the ratio of medians and the smallest paired ratio
when all six pairs complete. Status 11 is a plan refusal.

The amendment driver measures initial construction and one changed fee
separately. All three arms recheck the entire policy. The text arm parses
the whole source twice. The two retained arms parse all modules once and
then parse only the changed module. One manually builds a combined tree
before compilation, and the other calls `compile_conjunction` directly.
They use the same header. Each child checks every fee and every gap before
and after the edit, outside the two timed calls. The process time includes
these checks. The default cap covers both calls in 12 seconds. The separate
`--extended` run allows 90 seconds for 256 and 512 tiers. Both runs retain
the 1.5 GiB address space limit. No comparison is inferred from a timeout.

### Initial run

Linux on AMD EPYC 9V74, Clang 19.1.7 with -O2 and NDEBUG, BV pack,
base f322f2c7, before the order and band indexes. Six alternating
pairs pinned to one logical CPU per case. Each time below is the median for a batch of 32 events. The last
column starts with source text and includes both preparation and the
batch. Initialization of the process and test harness is separate.

| Account case | SDK step loop | Plan loop | From text, SDK / plan |
|---|---:|---:|---:|
| One rule, 16-bit IDs | 71.71 ms | 14.55 µs | 4.89× |
| One rule, 384-bit IDs | 191.89 ms | 27.77 µs | 9.65× |
| Four rules and amount, 16-bit IDs | 271.15 ms | 32.78 µs | 5.12× |
| Four rules and amount, 384-bit IDs | 409.99 ms | 47.19 µs | 5.89× |
| Sixteen rules and amount, 16-bit IDs | 1033.87 ms | 88.86 µs | 5.33× |
| One varying limit and signer, 16-bit IDs | 49.61 ms | 13.04 µs | 7.00× |
| One varying limit and signer, 384-bit IDs | 136.24 ms | 22.40 µs | 16.41× |

For the 32-clause approval conflict the SDK core call on the parsed
spec took 2.792 s. Compiling the plan with its conflict took 120 µs.
Parsing included, the times were 2.925 s and 130.4 ms. The two vote
checks from text improved by 1.50× and 2.12×. In the stress replay,
a monolithic 512-account text exceeded a 12 s process cap even with
the plan. No speed ratio is assigned to a timeout.

Three runs of the separate shared-policy example each produced 655,362
allows and 393,214 denials. Median loop time was 6.14 s. The simulated
table used 160 bytes per record on this host. Times depend on the machine,
compiler and application boundary. These measurements cover the calls
above, with no claim about block throughput.

### Orders and policy changes

Linux, AMD EPYC 9V74, Clang 19.1.7, -O2 and NDEBUG, BV pack. Six
alternating runs per arm on one logical CPU. Other builds and replays
sometimes ran concurrently. These are ratios of medians. The SDK uses
the realizability core call. The plan compiles and checks the same
input, including replay of any conflict witness.

| Opposing clauses | SDK after parsing | Plan after parsing | SDK / plan after parsing | SDK / plan from text |
|---|---:|---:|---:|---:|
| 32 heights, veto through 31 | 129.77 ms | 86.34 µs | 1,503× | 1.83× |
| 32 heights, veto through 32 | 259.24 ms | 97.29 µs | 2,665× | 2.87× |
| 64 heights, veto through 64 | 705.91 ms | 143.97 µs | 4,903× | 2.42× |
| 8 ordered 384-bit values | 696.74 ms | 91.08 µs | 7,650× | 20.94× |
| 12 inputs, strict edge on cycle | 52.68 ms | 69.97 µs | 753× | 2.14× |

For 128 fee tiers, 512 lookups took 1.116 ms with the earlier plan at
`2711cd5ca56413ffc71ad0b321f0c6a3efdd75cd` and 0.153 ms with the index.
Including parsing and preparation, this comparison was 1.05×. The earlier
plan declined 256 tiers. At 512 tiers both monolithic calls in the order
driver exceeded 12 seconds.

The next comparison measures one changed fee with the new header in all
three arms. Each row uses six complete trials. A retained host keeps the
other parsed clauses alive and rechecks the complete proposal. Building
a joint tree manually also realizes most of this benefit. The new call
avoids the need for the host to assemble internal syntax nodes.

| Tiers | Edit from text | Edit with a retained tree per rule | Edit with retained modules | Load plus edit, text / modules |
|---|---:|---:|---:|---:|
| 32 | 180.16 ms | 5.93 ms | 6.17 ms | 1.85× |
| 128 | 1,275.83 ms | 6.82 ms | 7.09 ms | 3.10× |
| 256 | 5,953.23 ms | 7.63 ms | 7.34 ms | 6.74× |
| 512 | 31,697.99 ms | 7.96 ms | 8.12 ms | 16.67× |

The 256- and 512-tier full-text runs did not complete six pairs with
the initial 12-second cap. Their comparisons use the extended run.
Loading many separate modules requires memory for the retained trees.
Both approaches still validate the entire proposed policy on each edit.
These timings exclude persistence, authentication and network processing.
