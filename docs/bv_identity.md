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

Write the word width as w. If D = 2^k Q in the integer polynomial ring, with 0 ≤ k ≤ w, then D vanishes modulo 2^w exactly when Q vanishes modulo 2^(w−k). A lower bound on k suffices. This reduces the precision needed to construct the grid. The checker still uses the original word mask on D. Masking D itself to w−k bits would accept false equalities, including 2^(w−1)x = 0 for w > 1.

1. Emit and check both sides before constructing a grid. The bound of a literal counts its trailing zeroes, capped at w, including zero. A variable starts at zero. Negation preserves the bound. Addition and subtraction take the minimum. Multiplication adds the bounds and caps the sum at w. These rules follow by divisibility of coefficients. For binary cA ± dA with the same term A, combine the scalars first. A bare A has scalar one. Unsigned wrap in the scalar calculation preserves the low w bits. The grid can use one copy of A, with the new scalar's contribution. Both input occurrences still count.
2. A subtree called with r bits has w−r guaranteed outside factors of two. If its bound is at least r the zero function suffices there. At a sum each child inherits r. In a product with bounds l and b, the left child gets r−b bits and the right gets r−l. Keep a sum index only when its factorial valuation is below r−l−b. This propagates a scalar even if its other operand alone would exceed the point limit. Exact equality of a base is checked by term identity, independent of the printed name.
3. To see why this loses no needed index, take a monomial contribution with valuation a+b from a product. Suppose an index α below its exponent has factorial valuation t with a+b+t < r. Split α coordinatewise between the two operand exponents, filling the left up to its exponent first. Each subindex has factorial valuation at most t. Its own term valuation plus that weight is strictly below the child budget, since the sibling bound is at most the sibling valuation. Both subindices therefore survive by induction. Their sum survives the product filter. The same argument applies to a scalar times a shared base. All other contributions vanish in the mixed difference. Unions and these monotone filters preserve downward closure.

## Projecting onto the linear forms

Let P be the sum of eight 64-bit words. In `2^63 (P^4 − P) = 0` only parity matters. The unpruned degree bound gives 495 points. The support rule above retains 1+8+28+56+70 = 163 square-free indices. But only P matters, and every P is attained with seven inputs fixed to zero. This leaves two points, P=0 and P=1. With factor 2^62 the remaining precision is two bits. Four points survive, and the third, P=2, refutes the equality.

With two or more independent axes, the checker sizes the projected grid before evaluating it. If projection cannot settle the question within its limits, the support grid is still available. With at most one axis the factorial bound below already limits the entire walk.

1. **Collect the observations.** Each stack entry is a constant, a linear form in the original symbols and a remainder polynomial in rows already collected. Keep a degree bound and a lower bound on the factors of two in every remainder coefficient. Sums combine the affine parts and take the minimum of the remainder bounds. A scalar multiplies all parts. At a nonlinear product, write each nonzero linear form as 2^s times a primitive row, record that row and take the minimum of s, the constant's valuation and the remainder bound. Add the two operand bounds and put the product in the remainder. Apply the same minimum to the final difference. Induction gives D(x) = 2^k F(Ax) modulo 2^w, with total degree at most d. At k=w the function is zero.
2. **Eliminate dependent columns.** Work modulo 2^r with r=w−k. Pick a pivot of least valuation g among the remaining columns. In its row, clear each other remaining entry by subtracting a multiple of the pivot column. Divide both entries by 2^g before inverting the odd pivot part modulo 2^(r−g). These column operations are invertible. The pivot column is divisible throughout by 2^g. Previously cleared rows stay clear. Stop when all remaining entries vanish. A parity-only rank test would lose information. For example, (x+2y)^2 can differ from x^2 modulo 16.
3. **Price each axis.** In the transformed input coordinates each monomial of exponent β has a factor 2^Σ(gᵢβᵢ). Only β ≥ α coordinatewise can contribute to difference α. The factorial rule therefore leaves only indices with total degree at most d and Σ(gᵢαᵢ + αᵢ − popcount(αᵢ)) < r. The surviving set is downward closed.
4. **Evaluate in pivot order.** The column operations after permutation form a unit upper triangular change of coordinates. Its inverse shifts each axis by a function of the later coordinates. For a fixed suffix, the consecutive first coordinates are translated by one common amount. Take forward differences along that interval. Applied to a translated binomial polynomial of order j, difference i vanishes for i > j and equals one for i = j. Grouping the rows and columns by first-coordinate order gives a block upper triangular matrix. Each diagonal block is the same interpolation problem on a downward closed suffix set. Induction gives determinant one up to ordering, so these evaluations still determine the surviving coefficients. The implementation needs the pivot order alone. Dropping that order would miss `8(2a+b) ≠ 0` modulo 16 at (0,1).

The projection pass records at most two rows per nonlinear multiplication and one for the final difference. It chooses at most one pivot per symbol. The extra matrix work is bounded by the number of program slots times the square of the symbol count. Independent variables can pay this cost and still need the support grid.

## A single axis needs at most 66 points

With one pivot i every other column of A is a multiple of column i modulo 2^r. Every value of Ax can therefore be reached by varying xᵢ alone, even when several symbols occur in the original formula. Set the other symbols to zero. Without a pivot the origin suffices.

The walk stops as soon as the factorial valuation reaches the remaining bit width. At full width 65! has 63 factors of two and 66! has 64, by n − popcount(n). Thus the only possible indices are 0 through 65. A smaller degree, a smaller width or an even pivot can only shorten the walk. At the program limit this costs at most 66 × 256 = 16,896 instructions. The existing deadline still applies at each point.

For example, compare b + x(x−1)…(x−63) with b. The common b cancels in projection. Over 63 bits the product vanishes since it is a multiple of 64!. Over 64 bits the first mismatch is at 64, just beyond the 64 points that fit the general work budget for a full program.

For a stronger test, start with roots 0 through n−1 for n = 65 or 66. Replace each multiple of 16 by zero to fit the program limit. If 16 does not divide the input, each replaced factor keeps its valuation. If 16 divides the input, the counts of factors divisible by 2, 4, 8 and 16 already give 33+17+9+5 = 64 factors of two. At n = 65 the first mismatch is 65, since 65! has valuation 63. At n = 66 the product vanishes everywhere since 66! has valuation 64. Its leading coefficient is still one.

## Limits and replay

The check accepts literals and free symbols at one wrapping width of 1–64 bits, the width of the unsigned evaluator. It declines widening and unsupported expressions. Falling back preserves the original deadline. A missed deadline cannot produce a verdict here. Model construction and metering are unchanged.

The remaining limits are implementation choices. They bound the cost of a failed attempt before fallback.

- A point fits in one 64-bit word with eight byte coordinates. The 256-point limit admits the full square-free grid on those eight symbols.
- A depth of 64 permits a chain of 64 factors. A balanced version of the example with the common b needs 256 slots, counting one initial x, 63 three-slot differences, 63 products, two loads of b and one addition. The same limit on visits bounds the work of emitting that program.
- The general grid has a budget of one instruction per word bit at every point, or 256 × 64 = 16,384 instructions. A full 256-slot program can visit 64 points within it. Index pair sums have a separate budget of the same size. Only the projected walk with at most one axis uses the factorial bound instead. A larger general limit would also admit unrelated multi-axis grids.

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

The seven projection and boundary cases are opt-in because the reference solver can exhaust its budget. Run them with

```sh
python3 tests/benchmark/bv_identity/replay.py build/identity-replay/bv_identity_replay \
  scaled-63 scaled-62 unscaled-32 fall-63 fall-64 roots-65 roots-66 > boundaries.csv
```
