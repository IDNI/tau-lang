# Optional modular equation decision

The BV option `bv-residue-decision` defaults to off. When enabled it tries an exact satisfiability check inside the existing quantifier-free decision route, after translation and before BDD or cvc5 solving. The original polarity, binder and cache checks still apply. On a separate route it can check a closed universal block followed by a single existential block, after the ordinary quantified translation. Widening bypasses this path. This is a Boolean decision only. It provides no model, preferred solution, history update or consensus work receipt.

For example, consider the following two formulas.

```text
ex x:bv[64] (x*x={9}:bv[64]).
ex x:bv[64] (x*x={5}:bv[64]).
```

The first has the witness 3. The second is impossible because the square of an odd integer is 1 modulo 8. Both use ordinary wrapping multiplication.

## Admitted form

The translated matrix must be an equality or conjunction of equalities between words at one width, 1 through 384. Terms use free bit-vector constants, numeric literals, addition, subtraction, negation and multiplication. Intermediate products of degree above four decline. The following checks are available.

- An affine system over the ring of integers modulo 2 to the word width. Every coefficient may be even, and rows can be dependent.
- Polynomials in one variable, with a common root required across the entire conjunction.
- Products involving several variables when affine substitution leaves at most one free variable per row. Separate components can have different roots.
- More general systems of degree at most four when the low-bit checks below certify existence or exclude every cell.

All rows must pass admission before a negative answer is possible. The implementation limits itself to 64 distinct symbols, 128 rows, expression depth 64, 4,096 visits, 16,384 monomial products and 16,384 residue rows. On unsupported syntax, exhausted effort or a missed deadline it declines. The existing decision path then uses the original deadline. These engineering limits bound the prototype. They do not set a fee or an eligibility rule for a chain.

## Why the affine check works

At each stage choose a coefficient of least 2-adic valuation v in the remaining matrix, and bring it to the first row and column of that matrix. Every active coefficient is divisible by 2^v. If the pivot row's constant is not divisible, no assignment works. Otherwise write the pivot as 2^v times an odd unit. Invert the unit by repeatedly replacing u with u(2−au) for the odd part a. The error 1−au squares on every iteration.

Subtract multiples of the pivot row to zero out the rest of that column. Row subtraction is reversible without dividing a variable by an even number. Every solution of the remaining rows extends through the pivot row, since its residual is divisible by 2^v for every assignment to the remaining variables. Conversely every original solution projects to a remaining solution. A zero row must have zero constant. This is dense elimination, so a graph algorithm may be preferable on sparse sums.

## Reducing products to one variable

For example, consider a sum and a product in the same conjunction.

```text
ex x:bv[256] ex y:bv[256] ((x+y={27}:bv[256]) && (x*y={176}:bv[256]))
```

The first equality gives y = 27 − x. It suffices to solve x(27 − x) = 176 in the word ring. The assignment x = 11, y = 16 works. Replacing 176 with 177 makes the conjunction impossible because two odd factors have even sum.

Initially each variable has its own free word. Store each variable as a multiple of its component's free word plus an offset. A two-variable affine row between distinct components becomes A·u + B·v + C = 0 in their free words. If A is odd, the row determines u = −A⁻¹(B·v + C) for every v. Substitute this expression into all labels for u. If only B is odd, solve for v instead. The substitution extends any assignment of the remaining free words to a solution of this row and represents every original solution. If both coefficients are even, leave the row in place. Dividing 2x + 2y = 0 by two at modulus four would lose the solution (0, 2).

At most 63 merges can succeed. Each scans at most 64 labels. Revisit every original equation, including cycles. If a row still refers to distinct free words, try the low-bit test below on the original equations. Otherwise evaluate that row at 0 through 4 to obtain its forward differences. Affine substitution preserves the degree bound, so no expansion is needed. These evaluations charge the same product budget. Test the rows for each free word together. Constant rows can go in any group. The groups share no unknowns, so their witnesses can be chosen independently.

## When several free words remain

A low-bit test on the original rows can sometimes decide the whole conjunction. For example, no two squares sum to 11 modulo four. The converse needs more care. A solution on low bits need not extend to a full word.

Use a common number k of low bits per variable, at most three. In each cell write x = r + 2^k t. For a row P, let g be its gradient at r. Write B for the lesser of the word width w and 2k plus the least valuation of a nonlinear coefficient, using B = w for an affine row. The binomial expansion of every term gives

    P(r + 2^k t) = P(r) + 2^k g·t + R(t)

where every coefficient of R is divisible by 2^B. Take q to be the lesser of B and k plus the least valuation in g. There are three possibilities.

- If P(r) is not divisible by 2^q the whole cell fails.
- If q = w and P(r) vanishes, every point in this cell satisfies this row.
- Otherwise a row with q < B becomes affine modulo two after dividing by 2^q and reducing the required precision to w − q. Its coefficient bits indicate the gradient entries of valuation q − k. Equality q = B gives no such guarantee.

When all remaining rows are affine after that reduction and their coefficient vectors are independent over the two-element field, the system has a solution. First solve for the low bit of t. For a solution through j bits, changing t by 2^j times a bit vector corrects the next bit using the same parity matrix because all higher terms of each scaled polynomial have even coefficients. Rows that have reached their precision drop out. Each subset of independent rows still has full row rank, so a correction exists at every step. This proves existence without producing a model.

An exact representative is also a witness. A surviving singular cell otherwise remains unresolved. The result is negative only if every cell fails. The routine reserves the entire cover under the existing product limit before inspecting any cell. A term of degree d takes d² word products for its value and all derivative contributions, with one extra budget unit per row. The dimension determines how many low bits fit. The deadline still applies.

## When every input must have an output

A formula such as

```text
all x:bv[256] ex y:bv[256] (({2}:bv[256]*x+{1}:bv[256])*y={1}:bv[256]).
```

asks whether every odd word has an inverse. It is true. Dropping the addition of one makes it false at x = 0. Both questions involve one common wrapping width.

For a closed prefix of one or more universal inputs followed by one or more existential outputs, first use the low-bit check above. The body must be a conjunction of admitted polynomial equalities, possibly just one. Every variable must be bound exactly once by this prefix, with no free symbols, annotations or additional quantifiers. The translator supplies the bound variable identities.

Group the cells by the input residues. For each input group, a single output cell suffices if the same lifting argument works for **every** choice of higher input bits. Compute q using the full gradient, but test row independence using **only output columns**. After the input bits are fixed, their effect moves to the right hand side of each binary linear system. Full row rank in the output columns allows every such right hand side. The selected output bits may depend on the inputs. A solution at just the representative cannot certify this group.

If every output cell for some input group violates a divisibility condition, there is no response for that group and the formula is false. If all groups have a certified output cell it is true. Any remaining case can try the sufficient response check below. For example, `all x ex y (x*y=x)` has the constant response y = 1, yet at large widths the group containing zero is singular and the low-bit test can decline. There is no change to model generation.

## A common response for singular inputs

Consider `all x ex y (x*y = 7*x*x + 13*x)` with wrapping words. Dividing by x loses cases because x need not be invertible. The response y = 7*x + 13 works even at x = 0. A compatible response can be found without choosing values of x.

When the low-bit test is inconclusive, try the following sufficient condition. Each monomial must contain at most one occurrence of an output variable. Equivalently, write each equation as

    P_i(X) + sum_j A_ij(X) Y_j = 0.

For every output j substitute a polynomial in the inputs X of total degree at most three. Include the constant term and give each output and input monomial pair its own unknown coefficient. The same output must use the same coefficients in every equation. Multiplying by A_ij and collecting like input monomials then produces linear congruences in these coefficients. No product of two unknown coefficients is needed. The ordinary modular linear solver can check the entire matrix at once.

A solution makes every substituted polynomial formally zero in the word ring. Evaluation at any input tuple therefore gives a simultaneous response. The proof only needs existence of the coefficients. The decision path emits no model. A failed coefficient check yields **no verdict**. Total relations need not have low-degree responses, and different formal polynomials can give the same function. For example, adding 2^(w−1) times x*(x−1) changes coefficients but leaves all word values unchanged.

The bound is 64 columns across all outputs and 128 coefficient rows across all equations. The routine charges every coefficient insertion against the remaining product allowance and keeps the original deadline. A bound or unsupported monomial falls through. The existence-only path never uses this substitution.

## Why the polynomial check works

Store the five forward differences of P at zero. Integer Newton interpolation expresses P(x) as the sum of difference j times the integer binomial coefficient (x choose j). Compute the differences by small integer additions and subtractions. No factorial needs a modular inverse.

If all nonconstant differences are divisible by a power of two and the constant is not, this entire class has no root. When all constant terms vanish the current representative solves every row. Otherwise split the remaining argument into even and odd values. With E denoting shift by one and D = E−I, the new difference operator is E²−I = 2D+D². The odd branch also shifts the initial values once. Both child tables are exact for the original modulus. One input bit is fixed each time and the two branches cover disjoint classes. At zero remaining bits the representative is the only possible argument. A work limit returns no decision.

The arithmetic scratch type uses unsigned 32-bit limbs and 64-bit accumulators. Reduction modulo 2^512 followed by masking agrees with every supported width. In the multiplication loop the maximum product plus one output limb and the carry is (2^32−1)^2 + 2(2^32−1) = 2^64−1.

## Review

Run the BV pack test `test_bv_residue`. Its two-bit exhaustions cover all 4,096 affine systems of two equations in two variables, all 1,024 coefficient vectors through degree four and 144 systems pairing a two-variable affine row with a product in both row orders. The prefix tests check every two-bit bivariate quadratic against explicit universal and existential loops. Wider checks include unresolved cells, free variables, mixed quantifiers and simultaneous outputs. The wide cases exercise conflicting roots, cycles, independent components, deadline and fallback. Compare both settings of the option on the same source and machine, with fixed limits. An unanswered reference case measures a coverage difference and is excluded from timing ratios.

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

### Compare the component reduction across two builds

Build the same driver in two separate checkouts with the commands above. Use the original single-variable and affine implementation at `a506cc7ef17aa62355ea8418d91502b1b9646868` for the first checkout. Run from the checkout with component reduction.

```sh
python3 tests/benchmark/bv_residue/components.py \
  ../prior/build/bv-replay/bv_residue_replay \
  build/bv-replay/bv_residue_replay > components.csv
```

This comparison enables the option in both builds. It checks the expected dispatch as well as the verdict. The ratio divides the prior median API time by the new median API time. The additional `process_ns` column measures the whole child invocation including startup and exit. The inputs include unchanged controls, irreducible products and wide pairs that differ only above a long common suffix of low bits.

### Compare lifting with the component-only solver

Use the same benchmark driver source in both checkouts. Start the prior checkout at `0e55dcc02fd4d25f5d332f3eed1ef00d9e46947e` and copy the current `tests/benchmark/bv_residue/main.cpp` into that checkout before building the driver there. This gives both drivers the same optional timeout argument. The default remains two seconds for the earlier scripts.

```sh
old=../prior/build/bv-replay/bv_residue_replay
new=build/bv-replay/bv_residue_replay
python3 tests/benchmark/bv_residue/lift.py "$old" "$new" 24 64 128 256 320 384 > lift.csv
python3 tests/benchmark/bv_residue/lift.py "$old" "$new" 320 384 --extended > extended.csv
```

Each case alternates order for six pairs with both options enabled. The primary comparison uses 15 seconds of solver time and 1.5 GiB of address space per child. The separate extended comparison retries three hard inputs with 60 seconds and 3 GiB in both builds. The outer process limits are 21 and 70 seconds respectively. Keep these comparisons separate. The script omits ratios whenever the reference failed to return a Boolean. The earlier components comparison now expects the previously unlinked products to be decided as well.

### Compare closed universal and existential blocks

Use the same prior and current drivers with the option enabled. The reference at `0e55dcc` passes alternating questions to the existing solvers. `total.py` uses the 15-second settings and alternating order from the primary comparison. The singular case now has the constant response y = 1.

```sh
python3 tests/benchmark/bv_residue/total.py "$old" "$new" 16 24 128 192 256 320 > total.csv
```

### Compare the response check with low-bit lifting alone

Use `c7465218798c409f189f99517463cc1e57170a18` as the prior checkout and build the unchanged replay driver on each side. The following comparison uses six alternating pairs per input and the same 15-second setting in both builds.

```sh
python3 tests/benchmark/bv_residue/responses.py \
  ../prior/build/bv-replay/bv_residue_replay \
  build/bv-replay/bv_residue_replay 24 64 96 128 160 192 > responses.csv
```

The regular control remains on the original low-bit route. The nonlinear-output and constant-obstruction controls must keep falling through to the prior solver. Some reference calls can miss the budget. Do not assign ratios to incomplete cases.
