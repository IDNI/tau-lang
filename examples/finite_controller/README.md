# Compile a fee-control policy into Tau

This experimental example turns a small JSON policy into a fixed set of
Tau equations over `bv[256]`. The equations describe one step of a fee
controller for a liquidity pool.

* A score table reads three observations and recommends one of four
  actions.
* A feedback rule reads a signed error and proposes a new fee, limited by
  a deadband, a ceiling and a largest change per step.
* The host supplies an approval bit. The fee and the error memory change
  only when approval is present and the proposal is within its limits.

Edit `policy.json` to change the rule. `controller.py` sums the score
layers into one row per combination of bins, packs the rows into 256-bit
words and writes the feedback rule with exact floor rounding. The sample
policy gives 111 equations. The largest policies the generator accepts give
about 2,300.

The generator is a build-time tool. It runs once per policy and its only
output is Tau source, so it needs no part of the Tau build. Python's
unbounded integers keep the 256-bit packing and the reference calculation
in the tests short.

## Run the checked-in sample

This example uses the [prepared C++ stream](../../docs/prepared_bv_stream.md)
included in this change. It keeps the fee and the previous error between
steps. The ordinary CLI does not select this stream automatically. Running
this sample with the ordinary interpreter exhausted a 1,700 MiB memory
limit before producing a result.

Build with the bitvector pack and GMP development files. From the repository
root, run the following commands.

```sh
cmake --preset release-tests -DTAU_TEST_PREPARED_BV=ON
cmake --build build/release --target test_prepared_bv_stream
ctest --test-dir build/release -R '^test_prepared_bv_stream$' --output-on-failure
```

The C++ test reads [controller.tau](controller.tau) with the layout
`{256, 2, 8, 111, 15}`. It checks a rejected proposal followed by an
approved one on the same stream. Both propose 503. The first keeps 500
and the second commits 503. The first 15 outputs form the application
interface. The other equations supply intermediate values.

## Regenerate the sample

Use Python 3.9 or newer from this directory. The tests compare the file
with the generator output and check the policy against signed arithmetic.
The C++ test above exercises the runtime.

```sh
python3 controller.py policy.json > controller.tau
python3 -m unittest -v test_controller
```

## A step with the sample policy

Seed `i1[0]` with 500 and `i2[0]` with 32768. At time 1 give inputs i3
through i8 the values 11, 41, 100, 32780, 1 and 1 in that order.

The three bins are 1, 1 and 0. Adding the two score rows gives
(1, 3, 2, 4), so action 3 wins. The error is +12. The two feedback terms
round down to 2 and 1. The proposed change is within the limit of 50 and
approval is present, so the next state is (503, 32780). Changing approval
to 0 keeps the state at (500, 32768) and still reports the proposal.

| Time | Input | Meaning |
| --- | --- | --- |
| 0 | i1, i2 | Initial fee and previous encoded error |
| 1 onward | i3, i4, i5 | Three unsigned observations |
| 1 onward | i6 | Error plus 32768 |
| 1 onward | i7, i8 | Approval bit and enable bit |

The fee, observations and encoded errors must be in 0 through 65535.
A disabled frame, out-of-range value or invalid approval bit preserves both
state fields and zeroes the remaining report. At time zero the source
specifies only the two seeds.

| Output | Meaning on a valid step |
| --- | --- |
| o1, o2 | Committed fee and encoded error memory |
| o3 | Valid frame |
| o4 to o6 | Zero-based bins |
| o7 to o10 | Scores with the offset added |
| o11 | Recommended action from 0 through 3 |
| o12 | Proposed fee |
| o13 | Proposal leaves both state fields unchanged |
| o14 | Update permitted, including a permitted hold |
| o15 | Subtract this offset from each reported score to recover its signed value |

## Changing the policy

* Each list in `cuts` contains up to 31 strictly increasing values from
  0 through 65534. The bin counts cuts strictly below the observation.
  Equality stays in the lower bin. The product of the bin counts may be
  at most 4096.
* Provide 1 through 32 layers. A layer selects one or more distinct axes
  from 0, 1 and 2. Supply one row of four integers per combination in the
  order of the selected axes, with the last axis varying fastest. Each
  score must be between −1,000,000 and 1,000,000. The first maximum of the
  summed scores wins ties.
* Each gain is a pair of integers. Use a numerator from 1 through 1024 and
  a power-of-two denominator from 1 through 4096. For signed error e and
  previous signed error p, the increment is
  `floor(kp * (e - p)) + floor(ki * e)`. The bias in each unsigned
  division is an exact multiple of the denominator. Removing it preserves
  floor rounding even for negative values.
* Inside the inclusive deadband (0 through 32767), hold both state fields.
  Otherwise clamp the proposed fee to zero through `ceiling` and propose
  storing the new error. Commit only with approval, a proposal within the
  ceiling and an absolute change no greater than `max_change`. Both limits
  are unsigned 16-bit values.

More cuts and layers can increase the size of the table. Authentication, authorization and settlement stay
with the application.
