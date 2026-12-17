# Optional polynomial identity check for bit vectors

Set `bv-polynomial-identities` to true to try this check after the existing quantifier-free BDD route declines or is disabled. The default is false. The input to the check is a binary disequality or the negation of a binary equality. It can answer a universal equality because the existing translator searches for a counterexample and reverses the verdict. The option affects Boolean decisions only.

For example, consider a balance update by one wrapping unit.

```text
all x:bv[17] ((x+{1}:bv[17])*(x+{1}:bv[17])=x*x+{2}:bv[17]*x+{1}:bv[17]).
```

The difference of the two sides has degree at most two. Three evaluations at 0, 1 and 2 settle this identity for every 17-bit input. Testing at 0 and 1 alone would incorrectly accept the identity `x*x=x`.

## Why the grid is sufficient

Let P be the left side minus the right side, using integer representatives of the literals. Projection to the low w bits commutes with addition, negation, subtraction and multiplication. We can therefore reason over the integers and reduce the final result modulo 2^w.

1. Associate a constant with the zero multi-index and a variable with zero and its unit vector. For addition and subtraction take the union, for negation keep the set, and for multiplication take all pairwise sums of indices. Before pruning this gives a downward closed superset of the monomial exponents. An index outside that set is higher than every monomial in at least one coordinate, so its mixed forward difference at zero vanishes.
2. In the integer Newton expansion, the coefficient of the product of binomial polynomials at index α is the mixed forward difference Δ^α P(0). For a monomial the univariate factor is the number of surjections from a set of size equal to the exponent onto αᵢ labels, by inclusion-exclusion. Relabeling acts freely, so that factor is divisible by αᵢ!. Factoring across coordinates and using linearity gives divisibility by the product of those factorials. This argument also covers exponent and index zero with the usual empty product.
3. Drop indices with sum of αᵢ − popcount(αᵢ) at least w. This sum counts the factors of two in the factorial product by summing floor divisions by powers of two. It never decreases as an index grows. Consequently no later product needs a discarded index to produce a retained one, and the retained set remains downward closed.
4. Evaluate both sides at every retained index. A difference gives a concrete counterexample modulo 2^w. Otherwise every retained mixed difference is a signed integer combination of zero residues on the grid. All other coefficients vanish modulo 2^w by steps 1–3. The Newton expansion has integer binomial values on all nonnegative inputs, so the two functions agree everywhere. No division in the word ring is needed.

This recognizes function identities even when formal coefficients differ. For instance, `2^(w-1) * x * (x-1)` is zero at every word since consecutive integers have even product.

## Factors of two and the grid

The bound counts factors shared by **formal coefficients**. A factor supplied only by evaluations is insufficient for this rule. For instance, x(x−1) is always even but its leading coefficient is odd. Its integer quotient by two can change parity between x=0 and x=2.

Write the word width as w. If D = 2^k Q in the integer polynomial ring, with 0 ≤ k ≤ w, then D vanishes modulo 2^w exactly when Q vanishes modulo 2^(w−k). A lower bound on k suffices. The implementation shrinks the grid only. It evaluates D with the original word mask. Masking D itself to w−k bits would accept false equalities, including 2^(w−1)x = 0 for w > 1.

1. Emit and check both sides before constructing a grid. The bound of a literal counts its trailing zeroes, capped at w, including zero. A variable starts at zero. Negation preserves the bound. Addition and subtraction take the minimum. Multiplication adds the bounds and caps the sum at w. These rules follow by divisibility of coefficients. For binary cA ± dA with the same term A, combine the scalars first. A bare A has scalar one. Unsigned wrap in the scalar calculation preserves the low w bits. The grid can use one copy of A, with the new scalar's contribution. Both input occurrences still count.
2. A subtree called with r bits has w−r guaranteed outside factors of two. If its bound is at least r the zero function suffices there. At a sum each child inherits r. In a product with bounds l and b, the left child gets r−b bits and the right gets r−l. Keep a sum index only when its factorial valuation is below r−l−b. This propagates a scalar even if its other operand alone would exceed the point limit. Exact equality of a base is checked by term identity, independent of the printed name.
3. To see why this loses no needed index, take a monomial contribution with valuation a+b from a product. Suppose an index α below its exponent has factorial valuation t with a+b+t < r. Split α coordinatewise between the two operand exponents, filling the left up to its exponent first. Each subindex has factorial valuation at most t. Its own term valuation plus that weight is strictly below the child budget, since the sibling bound is at most the sibling valuation. Both subindices therefore survive by induction. Their sum survives the product filter. The same argument applies to a scalar times a shared base. All other contributions vanish in the mixed difference. Unions and these monotone filters preserve downward closure.

For example, let P sum eight independent 64-bit words. In 2^63(P^4−P) = 0 only square-free indices of total degree at most four survive. Their number is 1+8+28+56+70 = 163, within the 256-point limit. The unpruned count is 495. Replacing the multiplier by 2^62 requires two bits. The grid then exceeds the limit and P=2 refutes the equality. A refusal always returns control to the caller under the original deadline.

## Limits and replay

The check accepts literals and free word symbols at one wrapping width of 1–64 bits, with the arithmetic operations above. It declines widening and unsupported expressions. Bounds are eight symbols, depth 64, 256 input visits, 256 program slots, 256 points, 16,384 index pair sums and 16,384 evaluation steps. Falling back preserves the original deadline. A missed deadline cannot produce a verdict here. Model construction and metering are unchanged.

The emitter counts occurrences, including repeated subterms. Adding n copies of x and comparing with zero takes n loads, n−1 additions and one load of zero. The program therefore needs 2n slots. At 128 copies it fits exactly. At 129 the check must decline even though the variable set and grid are the same. Depth is also a property of each path. A negation at depth 64 needs its operand at depth 65, even if a shallower path already visited that negation.

Grid evaluation starts only after these checks. For G points and S slots it executes at most G × S instructions, stopping at the first differing value or a missed deadline.

From the repository root on Linux with the Clang preset, use the same compiler for the SDK and driver.

```sh
./dev preset release-tests-bvonly --target test_bv_identity
ctest --test-dir build/release-bvonly -R '^test_bv_identity$' --output-on-failure
cmake -S tests/benchmark/bv_identity -B build/identity-replay \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang++ \
  -DTau_DIR="$PWD/build/release-bvonly/sdk"
cmake --build build/identity-replay
python3 tests/benchmark/bv_identity/replay.py build/identity-replay/bv_identity_replay > identity.csv
```

Append case names such as `increment-17 square-10 bitwise-32` to run a subset. The driver checks the default, sets the option through the options repository and times one `api::sat(string)` call per fresh process. The CSV includes the source, expected result, observed verdict, dispatch count and both API and whole-process times in nanoseconds. A verdict or dispatch mismatch fails the run. The script alternates order for six pairs per input with a 15-second solver setting, 21-second outer timeout and 1.5 GiB address-space cap on both sides. It stops a case after two unanswered reference calls and excludes incomplete comparisons from ratios. Compare the two medians separately for each timing column.
