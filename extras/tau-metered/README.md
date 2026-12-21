# Deterministic work budgets for Tau

This opt-in native C++ target addresses request 3 of
[issue #211](https://github.com/IDNI/tau-lang/issues/211). Default Tau builds
and the ordinary `TAU::TAU` API are unchanged. No compiler, solver binary,
or WebAssembly image is bundled with the target.

## Build and use

Configure with `TAU_BUILD_METERED_NATIVE=ON` and the path to a local
Wasmtime C SDK 51.0.0 in `TAU_METERED_WASMTIME_PREFIX`. Build
`tau_metered_native` and install component `MeteredSDK`. Consumers
use `find_package(TauMeteredSource CONFIG REQUIRED)` and link
`TAU::METERED`. The header is `<metered_tau.h>`.

Provision the five local files named in `tools/profile.manifest.json`.
The engine accepts exactly the profile recorded there. Given the four
matching raw build outputs, use the pinned WASI SDK 34 `llvm-objdump`:

```sh
python3 tools/provision-profile.py ./images \
  --objdump /path/to/llvm-objdump --tau /path/to/tau_work_budget.wasm \
  --ltlsynt /path/to/ltlsynt --ltlfilt /path/to/ltlfilt \
  --autfilt /path/to/autfilt
python3 tools/provision-profile.py --check ./images
```

The raw-file digest list is `tools/raw-inputs.json`. See the
[source build recipes](tools/rebuild/README.md) to produce these inputs.
Rebuilding a
different binary requires a new profile and new receipts, not a bypass
of authentication. Source builds use Emscripten SDK 6.0.12 for Tau and
the cvc5 closure, and Spot 2.16 with WASI SDK 34 for the three separate
commands. No existing default WebAssembly distribution is changed.

```cpp
#include <metered_tau.h>

idni::tau_lang::metered::engine tau("images");
auto result = tau.get_interpreter("o1[t]:sbf = 1.", 100'000'000);
```

Inspect the report before using the interpreter. A missing, unreadable, or
unqualified profile is reported by `get_interpreter` as `operational` at
`profile`, with zero logical work and no value. The SDK itself is built
with C++23; the public header is usable from C++20.
`budget` means the call
stopped before publishing a value or state. `used` is a deterministic
work count, not elapsed time. `operational` is local failure, never a
consensus verdict. The successful descriptor identifies the version
through `engine::profile_id()`. Compare receipts only for the same
profile and exact starting state. Pass the same typed input sequence
on each node; a logical map presented in a different input order may
take different host-ordering work.

## Meter and state boundary

Typed input admission and serialization, module initialization and restore,
guest execution, the supported Spot requests, return transfer and
publication share one count. The profile executes the Tau and cvc5 guest
and separately provisioned Spot commands. A successful publication
retains the prepared store instead of making another full memory copy.
On the next call, the host charges for restoring its memory into a
fresh candidate before inspecting those bytes. A refusing call never
mutates the previous store.

Named external files and ambient oracle services are not admitted in
this profile. It does not lift a live account cap, authorize untrusted
interpreter artifacts, or claim to close requests 1, 2 or 4.

## Reuse blank reactor initialization

On a new interpreter build, the host can restore a saved copy of the
reactor immediately after `_initialize`, before any rule or inputs enter
the guest. Each build still gets a fresh Wasmtime store and pays the
original initialization charge. If the remaining cap cannot cover that
charge, the original initialization path reports the actual stopping
site. The authenticated images and profile ID are unchanged.

On Linux x86-64, a paired benchmark across 217 completed builds measured
43.4% less total build time with the candidate running first and 46.7%
less with it running second. These timings exclude engine loading and JIT
compilation. Other calls took 1.9–2.6% longer in aggregate in the same run.
The cached linear-memory payload is 3.31 MiB per engine, plus bookkeeping.

The standalone change reproduced 923 archived receipts and 60 held-out
receipts byte for byte. The paired test also compared committed states.
Concurrent cold callers captured one snapshot, and two injected
allocation failures fell back with matching results. The installed SDK
replay below passed on x86-64 with the pinned images. The earlier AArch64
replay predates this change.

## Independent starts for a repeated rule

For several independent interpreters of the same source, retain a
successful preparation on the caller side. The engine keeps no lookup
table of rules. A single start can keep using `get_interpreter`.

```cpp
auto p = tau.prepare("o1[t]:sbf = 1.", 200'000'000);
if (p.value) {
    auto a = tau.instantiate(*p.value, 200'000'000);
    auto b = tau.instantiate(*p.value, 200'000'000);
    // Check a.report and b.report independently before stepping.
}
```

Preparation executes an ordinary metered build. Only success can produce
a handle. Each subsequent admission reports the same logical charge as
another build with that budget. The handle is bound to the live engine
profile that created it. It has no serialized form. A foreign engine or
moved-from handle returns `invalid`. Local capacity failures are operational.

The initial store never executes again. The handle retains that store,
the original source and a private receipt. New interpreters share read-only
initial bytes. Every step or update restores into a separate candidate.
Only a successful commit replaces that interpreter's starting state.
Dropping the handle leaves any outstanding readers valid. The last owner
releases the retained start. Limit the number of live preparations as each
distinct one retains a guest memory, even when no reader is active.

For a successful build of cost `U` and a reply of `n` bytes, the last two
charges are `1 + ceil(n / 32)` for transfer and `1` for publication.
Let `C = U - 2 - ceil(n / 32)`. The pinned guest cannot inspect the cap
to change a successful path. By the time the transfer is reached, all
guest and solver events have already occurred.

| Budget | Outcome | Work used |
| --- | --- | --- |
| Below C | Execute the original path, preserving the first refusal | As observed |
| C through U − 2 | Transfer refused, no interpreter | C |
| U − 1 | Publication refused, no interpreter | U − 1 |
| At least U | New independent interpreter | U |

The profile ID, images, tariffs and ordinary entry point are unchanged.
Build the guest from the [pinned source checkout](tools/rebuild/README.md).

## Replay the installed SDK

From this directory, with `/path/to/install` the relocated MeteredSDK
prefix and the matching Wasmtime SDK available:

```sh
cmake -S tools/replay -B /tmp/tau-metered-replay \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH=/path/to/install \
  -DTAU_METERED_WASMTIME_PREFIX=/path/to/wasmtime-c-api
cmake --build /tmp/tau-metered-replay
/tmp/tau-metered-replay/tau-metered-replay /path/to/images
```

This checks the Spot child and publication cutoffs, exact stage receipts,
384-bit arithmetic, step rollback, and both an accepted and a declined
explicit update. It fails even in Release builds if an expectation changes.

The replay also compares every receipt field for ordinary and prepared
starts on both sides of the final charges. It drops the handle before
stepping, checks rollback and verifies that the sibling starts unchanged.
To reproduce the timed comparison after the correctness checks, run

```sh
/tmp/tau-metered-replay/tau-metered-replay /path/to/images --benchmark > /tmp/starts.csv
```

Each row times four independent admissions, first steps and releases.
The prepared arm pays for a new preparation in each row. The test alternates
which arm goes first for eight pairs per rule and compares the receipts
outside the timer. Both arms use the same warmed engine. Engine loading,
image compilation and file I/O are excluded. Report the median of
`prepared_ns / ordinary_ns` within each rule. A value below 1 means the
prepared batch took less time. This measures repeated starts only.

One Linux x86-64 Release run of this installed consumer with Wasmtime
51.0.0 gave the following paired results. Timings vary with host load.

| Rule | Median prepared / ordinary | Faster pairs |
| --- | ---: | ---: |
| Simple Boolean | 0.338 | 8/8 |
| QLT | 0.346 | 8/8 |
| Temporal | 0.264 | 8/8 |
| BV384 | 0.472 | 7/8 |

The replay passed on the pinned images. A separate regression run matched
923 archived replies byte for byte. The latter archive is separate from
the SDK replay. The full Tau Release suite, AArch64 and a fresh build of
the guest from the updated development branch remain unverified for this
change. Use the pinned guest revision for this profile.
