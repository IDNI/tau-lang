# Generate a feedback controller in Tau

This experimental example turns a JSON policy into a fixed set of
`bv[256]` equations. A pool operator could use three observations to score
four possible actions and a separate signed error to propose a change to
a fee parameter. The table recommends an action. Only the feedback rule
proposes a new parameter. The host supplies the approval input and decides
how to handle the recommendation.

From this directory, use Python 3.9 or newer with its standard library.

```sh
python3 controller.py policy.json > controller.tau
python3 -m unittest -v test_controller
```

The generator writes Tau source to standard output and the stream layout
to standard error. The total output count includes intermediate equations.
The first 15 outputs form the application interface. The example requires
no language extension. Use modular bitvector semantics with widening off.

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
| 0 | i1, i2 | Initial parameter and previous encoded error |
| 1 onward | i3, i4, i5 | Three unsigned observations |
| 1 onward | i6 | Error plus 32768 |
| 1 onward | i7, i8 | Approval bit and enable bit |

The parameter, observations and encoded errors must be in 0 through 65535.
A disabled frame, out-of-range value or invalid approval bit preserves both
state fields and zeroes the remaining report. At time zero the source
specifies only the two seeds.

| Output | Meaning on a valid step |
| --- | --- |
| o1, o2 | Committed parameter and encoded error memory |
| o3 | Valid frame |
| o4 to o6 | Zero-based bins |
| o7 to o10 | Scores with the offset added |
| o11 | Recommended action from 0 through 3 |
| o12 | Proposed parameter |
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
  Otherwise clamp the proposed parameter to zero through `ceiling` and
  propose storing the new error. Commit only with approval, a proposal
  within the ceiling and an absolute change no greater than `max_change`.
  Both limits are unsigned 16-bit values.

Precomputing cells costs space. The generator packs the winning action
and scores into words using a common offset and exact integer scale.
Larger policies can produce more equations. The included tests parse
the generated equations with a small evaluator and compare the visible
outputs with a direct signed calculation. They do not exercise the Tau
interpreter. This example leaves authentication, authorization and
settlement to the application.
