# Compile a fee-control policy into Tau

This experimental example turns a small JSON policy into a fixed set of
Tau equations over `bv[256]`. The equations describe one step of a fee
controller for a liquidity pool:

* A score table reads three observations and recommends one of four
  actions.
* A feedback rule reads a signed error and proposes a new fee, limited by
  a deadband, a ceiling and a largest change per step.
* The host supplies an approval bit. The fee and the error memory change
  only when approval is present and the proposal is within its limits.

You edit `policy.json`, not the equations. `controller.py` sums the score
layers into one row per combination of bins, packs the rows into 256-bit
words and writes the feedback rule with exact floor rounding. The sample
policy gives 111 equations. The largest policies the generator accepts give
about 2,300.

The generator is a build-time tool. It runs once per policy and its only
output is Tau source, so it needs no part of the Tau build. Python's
unbounded integers keep the 256-bit packing and the reference calculation
in the tests short.

## Generating and testing

From this directory, use Python 3.9 or newer with its standard library.

```sh
python3 controller.py policy.json > controller.tau
python3 -m unittest -v test_controller
```

The generator writes Tau source to standard output and the stream layout
to standard error. Outputs `o1` to `o15` form the application interface
described below. Outputs from `o16` onward hold intermediate results.

The unit tests parse the generated equations with a small evaluator and
compare the visible outputs with a direct calculation in signed integers.
They do not run Tau.

## Running the equations

`controller.tau` is ordinary Tau with modular bitvector arithmetic, and
the `tau` interpreter parses it. The interpreter cannot execute it in
practice, though: Tau 0.8.5 ran out of 8 GB of memory before the first
step. The equations contain dozens of `?:` selections, a case listed under
Known issues in the main README.

The equations are written for the prepared bitvector stream
(`src/prepared_bv_stream.h`, described in `docs/prepared_bv_stream.md`),
which a companion pull request adds. It checks this exact spelling once and
then evaluates each step directly. Leave bitvector widening off. The layout
line maps onto its `layout` argument in order, so
`bits=256 states=2 inputs=8 outputs=111 visible=15` is
`{256, 2, 8, 111, 15}`.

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

Precomputing the table trades equations for speed: more cuts and layers
give more equations. Authentication, authorization and settlement stay
with the application.
