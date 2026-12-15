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
literal bits. It allows 2^20 expression visits across the pair products,
charged as both expression sizes times the representative count before
each traversal. Shapes outside the bounds yield no plan if a decision
would require an unexamined pair. These are local limits. They do not cap
the initial Tau parse or define a consensus tariff. The product can grow
exponentially and a single output can have quadratically many writer pairs.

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

### Example run

Linux on AMD EPYC 9V74, Clang 19.1.7 with -O2 and NDEBUG, BV pack,
base f322f2c7. Six alternating pairs pinned to one logical CPU per
case. Each time below is the median for a batch of 32 events. The last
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
