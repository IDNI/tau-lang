# Reusing a generated bitvector program across steps

An application may run the same rule thousands of times while only a few
inputs change. A pool monitor, for example, can update one reserve and keep
the results for unrelated pools. This experimental C++ interface checks a
restricted source format once and keeps values and dependencies between
frames. Existing interpreter callers keep their current behavior.

## Trying it

Include `prepared_bv_stream.h` in a host built with the bitvector pack.
Use matching GMP C++ headers and libraries (`-lgmpxx -lgmp`). Initialize Tau
as usual, use indexed variable names and leave bitvector widening disabled.
Here `N` is the host's Tau node type.

```cpp
using host = idni::tau_lang::api<N>;
using stream = idni::tau_lang::prepared_bv_stream<N>;
auto made = stream::make(
    "(o1[0]:bv[4] = i1[0]:bv[4]) && (always "
    "(o1[t]:bv[4] = (o1[t-1]:bv[4] + i2[t]:bv[4]))).",
    {4, 1, 2, 1, 1});
if (made.has_value()) {
    auto& s = made.value();
    auto first = host::step(s, {{{"i1", 0}, "15"}});
    if (first.has_value()) {
        auto next = host::step(s, {{{"i2", 1}, "1"}});
        // On success next.value() contains o1 at time 1 with value "0".
    }
}
```

If preparation fails, the host can start the ordinary interpreter with
the original source. There is no automatic switch during execution.
Keep the stream serial and free of ambient definitions, updates, pauses
and external I/O. The optional boolean argument to `step` has no effect.
The host chooses the visible outputs and supplies all requested inputs.

## Contract for generators

The five layout fields are width, state count, input count including seeds,
equation count and visible output count. Use a single unsigned width from
4 through 4096 in multiples of four. All names and constants carry the same
`:bv[width]` suffix.

* Seed the first K outputs in order, one per state, from the corresponding
  first K inputs at time zero. At that step this interface returns the seed
  values and fills any other visible fields with zero.
* Use the exact separator ` && (always ` and finish with `).` and an optional
  newline. For both the seed and recurrence, repeatedly pair adjacent
  clauses as `(left && right)`, carrying the last odd clause unchanged.
* Define each numbered output exactly once per recurrence. Operands may
  read old states `o1[t-1]` through `oK[t-1]`, live inputs from `i(K+1)[t]`
  onward, previously defined outputs at `[t]` and constants. Use every old
  state and every live input. Numbers in names start at 1, with no leading
  zeros. Write constants as `{ 0 }`, `{ 1 }` or full-width uppercase hex
  such as `{ #x0F }:bv[8]`.
* Each clause copies a value, applies a single binary operation as in the
  example, or selects with `((a < b) ? (out = yes) : (out = no))`.
  Equality also works as a condition. Both arms must write the same output.
  Arithmetic wraps at the chosen width. The available operations are
  `+ - * / % & |`. Division by zero returns all ones and remainder by zero
  returns the dividend.
* `get_inputs_for_step` gives the required names and time. Supply exactly
  that map of canonical unsigned decimal values. A rejected input leaves
  the clock and state unchanged. Each response includes the requested
  prefix of outputs, which must include all states. A stream reset requires
  new seeds. A global API reset invalidates the stream.

The first recurrence evaluates all equations. Later frames schedule the
consumers of changed values in source order. Previously computed operands
are therefore available before each scheduled equation runs. This costs
memory for the graph, registers and formatted results. Small programs and
frames that change most inputs may gain little. The reader accepts a
narrow spelling deliberately. It does not extend the language or solve
arbitrary relations. Hosts remain responsible for resource limits.

## Focused tests

With the bitvector pack and GMP development files installed, run from the
repository root.

```sh
cmake --preset release-tests -DTAU_TEST_PREPARED_BV=ON
cmake --build build/release --target test_prepared_bv_stream
ctest --test-dir build/release -R '^test_prepared_bv_stream$' --output-on-failure
```

The tests compare a running sum with the interpreter, exhaust the four-bit
operand pairs against unsigned arithmetic, and exercise rejected frames,
malformed programs and reset behavior. These checks cover a finite sample.
