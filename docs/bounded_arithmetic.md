# Checking unsigned products and rounded quotients

Use `build_bounded_quotient` to check a proposed quotient. Its four input
streams carry the factors, divisor and quotient. The builder checks the
rounding direction without a separate remainder or distance stream.

Include `tau.h` followed by `bounded_arithmetic.h`.

```cpp
using tau = tree<node>;
auto product_ok = build_bounded_product<node>(16, a, b, product);
auto divisor_ok = build_bounded_difference<node>(16, before, b, divisor);
auto rounded_ok = build_bounded_quotient<node>(16, a, b, divisor,
	quotient, quotient_rounding::up);
```

Here each argument after the bit count and before the rounding mode is a
canonical current input term built with
`tau::build_in_var_at_t(tau::build_var_name("i1"), type)` or its structural
equivalent. Raw parsed subtrees may carry different annotations. The
builders reject those shapes. Preserve the source clock and type when
constructing ports. Reconstructing a port from a name alone can silently
change what a source expression means.

Use the same unsigned modular carrier for all inputs, with width at least twice the
bit count. The example can use `bv[32]`. The same builders work with
112-bit amounts in `bv[256]`. Choose the bit count to cover both factors,
the denominator and the expected quotient. A supplied full product can use
the entire carrier.

Check each result for diagnostics before using its formula. Mixed types,
wrong clocks, missing terms, outputs, compound expressions, invalid widths
and carriers without modular semantics are construction errors. A valid
formula evaluates to false on an out-of-range value or a bad witness.

For a bit count k, let B = 2^k. The product check requires a and b below B
and the full product equal to the supplied value. Both quotient checks
require a, b, divisor d and proposed quotient q below B.

| Mode | Unsigned check | Example with a = 5, b = 4 and d = 7 |
|---|---|---|
| down | a b − q d < d | q = 2, distance 6 |
| up | q d − a b < d | q = 3, distance 1 |

Each product is at most (B − 1)². The carrier modulus is at least B².
If subtraction wraps, the result is at least B² − (B − 1)² = 2B − 1,
which exceeds d. A passing difference therefore lies between 0 and d − 1
over the integers. This excludes zero divisors and fixes q uniquely.
Exact multiples pass in both modes. If q needs more than k bits, no
witness can pass.

When a caller must check a supplied distance r, use
`build_bounded_division<node>(16, a, b, divisor, quotient, r, mode)`.
It requires r < d and checks a b = q d + r for down or a b + r = q d
for up. Keep that check when another constraint uses the same r.
The four-input check means that some such r exists.

Use the actual input terms that define a, b and d. A separately supplied
copy needs its own equality check against those terms. The difference builder
requires x below B, y below x and d = x − y at the carrier width. Conjoin
its result with the division formula when d is the balance after a debit.
For the example above, use `tau::build_wff_and(divisor_ok.value(),
rounded_ok.value())` after both calls succeed. This checks the rounded quotient
`ceil((a * b) / (before - b))`. The separate product formula is only
needed to check a supplied product.

The surrounding specification controls how to respond to a failed
check. The builders supply no missing values or transaction policy.
