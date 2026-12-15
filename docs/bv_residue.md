# Optional modular equation decision

The BV option `bv-residue-decision` defaults to off. When enabled it tries an exact satisfiability check inside the existing quantifier-free decision route, after translation and before BDD or cvc5 solving. The original quantifier, polarity, binder and cache checks still apply. Widening bypasses this path. This is a Boolean decision only. It provides no model, preferred solution, history update or consensus work receipt.

For example, consider the following two formulas.

```text
ex x:bv[64] (x*x={9}:bv[64]).
ex x:bv[64] (x*x={5}:bv[64]).
```

The first has the witness 3. The second is impossible because the square of an odd integer is 1 modulo 8. Both use ordinary wrapping multiplication.

## Admitted form

The translated matrix must be an equality or conjunction of equalities between words at one width, 1 through 384. Terms use free bit-vector constants, numeric literals, addition, subtraction, negation and multiplication. Two exact cases qualify.

- An affine system over the ring of integers modulo 2 to the word width. Every coefficient may be even, and rows can be dependent.
- Polynomials of degree at most four in one variable, with a common root required across the entire conjunction. Intermediate products of excessive degree and cross products of different variables decline.

All rows must pass admission before a negative answer is possible. The implementation limits itself to 64 distinct symbols, 128 rows, expression depth 64, 4,096 visits, 16,384 monomial products and 16,384 residue rows. On unsupported syntax, exhausted effort or a missed deadline it declines. The existing decision path then uses the original deadline. These engineering limits bound the prototype. They do not set a fee or an eligibility rule for a chain.

## Why the affine check works

At each stage choose a coefficient of least 2-adic valuation v in the remaining matrix, and bring it to the first row and column of that matrix. Every active coefficient is divisible by 2^v. If the pivot row's constant is not divisible, no assignment works. Otherwise write the pivot as 2^v times an odd unit. Invert the unit by repeatedly replacing u with u(2−au) for the odd part a. The error 1−au squares on every iteration.

Subtract multiples of the pivot row to zero out the rest of that column. Row subtraction is reversible without dividing a variable by an even number. Every solution of the remaining rows extends through the pivot row, since its residual is divisible by 2^v for every assignment to the remaining variables. Conversely every original solution projects to a remaining solution. A zero row must have zero constant. This is dense elimination, so a graph algorithm may be preferable on sparse sums.

## Why the polynomial check works

Store the five forward differences of P at zero. Integer Newton interpolation expresses P(x) as the sum of difference j times the integer binomial coefficient (x choose j). Compute the differences by small integer additions and subtractions. No factorial needs a modular inverse.

If all nonconstant differences are divisible by a power of two and the constant is not, this entire class has no root. When all constant terms vanish the current representative solves every row. Otherwise split the remaining argument into even and odd values. With E denoting shift by one and D = E−I, the new difference operator is E²−I = 2D+D². The odd branch also shifts the initial values once. Both child tables are exact for the original modulus. One input bit is fixed each time and the two branches cover disjoint classes. At zero remaining bits the representative is the only possible argument. A work limit returns no decision.

The arithmetic scratch type uses unsigned 32-bit limbs and 64-bit accumulators. Reduction modulo 2^512 followed by masking agrees with every supported width. In the multiplication loop the maximum product plus one output limb and the carry is (2^32−1)^2 + 2(2^32−1) = 2^64−1.

## Review

Run the BV pack test `test_bv_residue`. Its two-bit exhaustions cover all 4,096 systems of two equations in two variables and all 1,024 coefficient vectors through degree four. The wide cases exercise conflicting roots, deadline and fallback. Compare both settings of the option on the same source and machine, with fixed limits. An unanswered reference case measures a coverage difference and is excluded from timing ratios.

## Replay the API comparison on Linux

From the repository root, build the BV test and use its SDK with the same C++ compiler. These commands assume the default Clang preset.

```sh
./dev preset release-tests-bvonly --target test_bv_residue
ctest --test-dir build/release-bvonly -R '^test_bv_residue$' --output-on-failure
cmake -S tests/benchmark/bv_residue -B build/bv-replay \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang++ \
  -DTau_DIR="$PWD/build/release-bvonly/sdk"
cmake --build build/bv-replay
python3 tests/benchmark/bv_residue/replay.py build/bv-replay/bv_residue_replay > bv-results.csv
```

The driver checks the default, writes the option through the options repository and times one `api::sat(string)` call per process. The timer includes parsing, normalization and solving. It excludes startup, option binding and printing. The CSV records every source string, expected and actual verdict, elapsed nanoseconds and number of decisions by this path. The bitwise controls must use the existing path. The program exits on a wrong answer, unexpected dispatch, process failure or an unanswered enabled call.

The script alternates order for eight pairs per case. Each child has a two-second solver setting, a six-second process timeout and a 1.5 GiB address-space limit. A missing Boolean is recorded as `unanswered`, regardless of cause. Two missing baseline answers end that case early. The summary on stderr gives disabled and enabled median milliseconds only for complete pairs across all eight trials. The inputs exercise specific arithmetic identities. They do not estimate whole-program or network throughput.
