# Fewer checks for sparse conflicts

A rule requiring approval for transfers over a limit may conflict with a
veto keyed to a signer. Some inputs avoid the conflict, so checking whether
a trace exists can miss it. Use `api::unsat_core(spec, true)` to ask whether
a strategy can satisfy the rules for **all** inputs. For an ordinary
unsatisfiable subset use `false`.

The option `core-batch-deletion` defaults to off. Set it through the options
repository after initializing Tau and before running queries. It changes
only how a conflict is reduced. There is no cross-query cache.

```cpp
auto set = idni::options().set_text("core-batch-deletion", "true");
set.print_pending();
if (!set.has_value()) return 1;
```

## Same ordered core when every check decides

The whole specification is checked first. A clean result gives an empty
list. A missing verdict on the whole specification gives an error. With
a conflict, each candidate is a retained prefix of occurrences and a
contiguous suffix of undecided occurrences. The prefix can have gaps in
the original source. Each check uses the same warm-up anchors as the
singleton pass, even if the deepest lookback has been dropped.

Let C(S) mean that the anchored set S conflicts. For A contained in B,
C(A) implies C(B) because any solution to B would solve A. If dropping
a run leaves a conflict, so does dropping every shorter prefix of that
run. The singleton pass would therefore make the same deletions. If a
probe leaves a solution, remember the last occurrence it dropped. When
the scan reaches that occurrence with the same retained prefix, dropping
it would repeat the exact same probe. Retain it and start over with the
new prefix. This gives the same source-order choices, including when
several different minimal cores exist. It does not minimize cardinality.

Start by testing the last occurrence alone. Halve an unsuccessful run.
After retaining one occurrence, start with a single deletion and double
successful runs up to the known boundary. Each unsuccessful multi-item
probe spends one credit. Deleting m occurrences at once earns m−1 credits
against the singleton cost. With an initial bit_width(n) credits the
number of subset checks is at most n + bit_width(n), plus the whole check.
This bounds checks only. There is no bound here on the cost of a check.
A dense conflict can be slower.

Even a three-occurrence core can take a linear number of checks. Let
`n = 2^m`, with `m >= 3`, and suppose a set conflicts exactly when it
contains positions 0, 3 and 6. Finding 0 takes m failed probes of lengths
`n-1, n/2-1, ..., 1`, leaving two credits. After keeping 0 and again
after keeping 3, the scan drops one occurrence, fails to drop the next
two together and drops one more. Those two failed batches spend both
credits. The remaining `n-7` checks are singletons, for a total of
`m + 2*3 + (n-7) = n + m - 1`. Sparsity alone gives no logarithmic bound.

An undecided run emits the existing warning and switches to singletons.
An undecided singleton stays. Only a positive conflict check can drop
occurrences. With a partial solver or an exhausted budget, warnings, work
and the retained subset may differ. Inspect the result and its report.
Do not use a diagnostic core as evidence that a change is authorized.

## Replay on Linux

Build the BV pack and use its compiler for the SDK consumer. From the
repository root, with the default Clang preset, run

```sh
./dev preset release-tests-bvonly --target test_core_deletion
cmake --build build/release-bvonly --target test_api-undecided_verdicts
ctest --test-dir build/release-bvonly -R '^test_(core_deletion|api-undecided_verdicts)$' --output-on-failure
cmake -S tests/benchmark/core_deletion -B build/core-replay \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang++ \
  -DTau_DIR="$PWD/build/release-bvonly/sdk"
cmake --build build/core-replay
python3 tests/benchmark/core_deletion/replay.py build/core-replay/core_deletion_replay > core.csv
python3 tests/benchmark/core_deletion/replay.py build/core-replay/core_deletion_replay --stress > stress.csv
```

The unit test compares every nonconstant monotone predicate on five
occurrences with independent forward deletion. The API test covers
multiple cores, mixed lookbacks and missing verdicts.

The replay uses fresh processes and six pairs in alternating order.
It times one string API call, including parsing, and records outer process
time separately. The CSV includes the input, ordered result and warnings
count. The reported check count includes the initial whole check when
the core routine reports a count. Zero means no count was emitted.
Clause visits sum the sizes of the subset probes only. The script checks
the expected result length and identical output between settings. A child
has eight seconds and 1.5 GiB of address space. Two incomplete pairs stop
that case. Only complete sets of six pairs enter the timing summary.

By default sizes are 8, 16 and 32. Supply other sizes after the executable
to override them. The stress panel moves the payment conflict earlier
and includes an interval with every allowed value excluded individually.
These are generated diagnostic cases, independent of transaction execution.
