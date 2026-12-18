# Coupled single-step bit-vector recurrences

A transfer from one counter to another can preserve their sum across
every step, even if the amount changes every time. This opt-in SDK helper
answers that question for **wrapping arithmetic**. It also computes each
state without another solver call.

**Limits.** The sum is modulo `2^w`. With 24 bits, paying 3 from a balance
of 2 gives 16777215. Proving conservation here says nothing about overdrafts,
authorization, transaction ordering or eligibility. Guards, comparisons,
mixed widths, widening, products of variables, deeper history and general
temporal properties are outside this path. The interpreter, its effects,
error handling and metering are unchanged. Do not skip observable ticks.

For a client that only needs one fixed linear readout at every tick,
see the [optional streaming observer](bv_observer.md).
For several readouts or a guarded update with an explicit hold branch,
see the [joint monitor](bv_monitor.md).

## Example

```tau
o1[0]:bv[24] = {2}:bv[24] && o2[0]:bv[24] = {5}:bv[24] &&
always (o1[t]:bv[24] = o1[t-1]:bv[24] - i1[t]:bv[24] &&
        o2[t]:bv[24] = o2[t-1]:bv[24] + i1[t]:bv[24]).
```

After `tau_init<N>()`, parse this text with `api<N>::get_spec_as_written`.
Include `boolean_algebras/bv/bv_recurrence.h` after the usual SDK headers.
In the same context, given the successful parse result `parsed`,

```cpp
auto p = bv_recurrence::compile<N>(parsed.value());
if (p) {
    auto bits = [](unsigned v) { return std::bitset<24>(v).to_string(); };
    auto sum = p->check({{"o1", bits(1)}, {"o2", bits(1)}}, bits(7));
    auto start = p->initial();
    bv_recurrence::fields event{{"i1", bits(3)}};
    auto next = p->next(start, event);
    auto end = p->advance(start, event, 65536);
}
```

Here `sum->holds` is true. Include `<bitset>` for the conversion above.
Tick zero returns the fixed state with no input. Each subsequent tick
takes an exact map of input names to binary strings (MSB first). Supply
all state names too, even those with zero weights. There is no implicit
mutable state. The plan owns the coefficients and can outlive the tree.
An empty optional means unsupported or invalid. Continue with the usual
interpreter on compile refusal. A failed invariant has a value with
`holds == false` and a shortest counterexample.

## Which systems compile?

The parser tree must contain a conjunction of always equalities, including
the implicit always wrappers added by the parser. Use numbered outputs with
one literal initializer each at step zero and the same number of transition
equations as outputs. Every term uses the same width (1 to 384). Current
outputs, previous outputs, current inputs, constants, addition, subtraction
and multiplication by a literal on either side are admitted. Tau's Boolean
top `1:bv[w]` is all ones. The arithmetic one is `{1}:bv[w]`.

[Tau's lookback rule](../README.md#lookback-initialization) starts the
whole always part at the deepest lag. The fixed initializers still apply
at zero. We conservatively require a nonzero previous-state coefficient
modulo the width in **each** equation both before and after elimination.
For example, `x - x` contributes no lag even when `x` reads the past.
This also declines independent current-only components whose first tick
could change under separate simplification. The helper requires a fresh
tree under wrapping semantics. Keep widening off throughout parsing and
compilation. It does not infer the settings used for a saved tree.

Compilation bounds each of the input and output sets at 32 names, expression
depth at 64 edges, and visits to formula and arithmetic nodes at 4096
(a literal multiplier is part of the product visit). These limits apply
after parsing. Exceeding a limit gives no verdict.

## Why the transition is unique

Write each equality as left minus right, distribute literal factors and
group coefficients of current outputs, lags, inputs and the constant.
Induction over these three arithmetic operations gives exactly

```math
M x_t = P x_{t-1} + Q u_t + b \quad\text{in }R=\mathbb Z/2^w\mathbb Z.
```

A leading even entry can require a row swap. An odd pivot is a unit.
Start its inverse at 1 modulo 2. Replacing $v$ by $v(2-av)$ squares
$1-av$, doubling the number of correct low bits. Every row swap, unit
scaling and addition of a multiple of a different row is reversible.
When no odd pivot remains in the required column, compilation declines.
Successful reduction gives $[I\mid A\ B\ c]$. For example,

```math
X=x+Y,\quad Y=2X+y+u \quad\Longrightarrow\quad X=-x-y-u,\quad Y=X-x .
```

No order of assignments was assumed. For each old state and input, the
reduced system gives exactly one next state. Induction from the fixed
initial state gives the same trace as the equations. The implementation
computes in 384 bits since projection onto the low $w$ bits preserves
addition, subtraction and multiplication. All zero tests use that projection.

## Why a finite check decides an unbounded equality

For $x_t=A x_{t-1}+B u_t+c$, ask whether $Lx_t=k$ at **all** times
for **all** input sequences. Check $Lx_0=k$ first.

The invariant checker, observer and monitor use the same coordinates
$z_t=x_t-x_0$. Substituting $x_{t-1}=z_{t-1}+x_0$ gives
$z_t=A z_{t-1}+B u_t+d$, where $d=Ax_0+c-x_0$. The private
`reset_drift()` helper evaluates the step at the reset with zero inputs
and subtracts the reset. This term can be nonzero even without inputs.
For example, if $3x_t=x_{t-1}+1$ and $x_0=-1$, then $x_1=0$ since
3 is invertible modulo $2^w$. Thus $d=1$. Omitting it would keep the
readout at $-1$ and miss a violation at tick one.

Expanding the recurrence gives

```math
L(x_t-x_0)=\sum_{j=0}^{t-1} LA^j d
        +\sum_{s=1}^t LA^{t-s} B u_s.
```

For $n$ state words start with the row $r=L$. Test $rd=0$ and every
column of $rB=0$, then replace $r$ by $rA$. Do this $n$ times.
The [Cayley–Hamilton theorem over rings](https://stacks.math.columbia.edu/tag/00DX)
expresses $A^n$ in terms of lower powers. Multiplication by $A$ extends
the same conclusion to every higher power. There is no division by an
even element or assumption that the ring is a field.

If the first failed test occurs at power $j$, all shorter traces satisfy
the equality. If $rd$ fails, use all-zero inputs. Otherwise set only the
reported input to arithmetic one at tick 1 and use zeros everywhere else.
At tick $j+1$ only the offending term survives. A bad initial value
already fails at tick zero. Testing all inputs together would miss two
opposite coefficients. Testing fewer powers would miss a signal that
moves one state coordinate per tick.

## Work and replay

With $m$ inputs the dense table takes $O(n(n+m))$ words. After reading the
tree, elimination takes $O(n^2(n+m)+n\log w)$ ring operations. A step takes
$O(n(n+m))$, plus field validation and conversion. One invariant takes
$O(n^2(n+m))$ with one live row and linear scratch space. These counts
charge fixed-capacity word operations, excluding string and map costs.

For a constant input $u$, `advance` applies the homogeneous matrix with
top block $[A\mid Bu+c]$ and last row $[0\ldots0\ 1]$ by
[binary exponentiation](https://cp-algorithms.com/algebra/binary-exp.html).
The last coordinate stays 1, so the result after $h$ applications is the
exact endpoint, including $h=0$. Cost is $O(n(n+m)+(n+1)^3\log(h+1))$.
Use `next` for short runs or when intermediate states matter.

From a Linux checkout with a C++23 compiler and Python 3.9 or later,

```sh
./dev preset release-tests-bvonly --target test_bv_recurrence
ctest --test-dir build/release-bvonly -R '^test_bv_recurrence$' --output-on-failure
dir=tests/benchmark/bv_recurrence
cmake -S "$dir" -B build/recurrence -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_COMPILER=clang++ -DTau_DIR="$PWD/build/release-bvonly/sdk"
cmake --build build/recurrence
exe=build/recurrence/bv_recurrence_replay
python3 "$dir/check_words.py" "$exe"
python3 "$dir/replay.py" "$exe" > results.csv
python3 "$dir/replay.py" "$exe" --sustained > sustained.csv
python3 "$dir/replay.py" "$exe" --endpoints > endpoints.csv
build/recurrence/bv_recurrence_endpoint > control.csv
c++ -std=c++17 -O2 "$dir/affine_check.cpp" -o build/recurrence/affine_check
build/recurrence/affine_check > exhaustive.csv
```

The test enumerates the original coupled equations, follows concrete
edges to reachability closure and replays each failure. The separate
word check uses a two-by-two determinant formula across limb boundaries.
The timing driver alternates six process pairs. It compares every returned
value with integer arithmetic outside the clock. It reports median paired
ratios for parse + setup + execution, prepared calls including tick zero,
and process wall time. The SDK returns decimal strings and the plan returns
binary strings. The API comparison includes their normal conversion costs.
Only wall time includes process startup and the benchmark's text transport.

Each child gets 1.5 GiB of address space and 12 seconds (120 seconds for
the separate long stream). Two failed pairs end a case. Failures have
status codes and no ratio. The endpoint panel observes fewer outputs on
the powered side. The control retains only the final state on both paths
and includes a hand-written unsigned loop for scale. Pin to one available
CPU for comparisons and report compiler, pack and solver versions.

The optional `affine_check.cpp` is an independent check of the mathematical
criterion. It enumerates all matrices, input columns, offsets, starts,
rows and targets in eight tiny domains. Breadth-first search supplies the
earliest failure over arbitrary inputs, and each reported trace is replayed
on the original state graph. The output includes 105,177,152 queries, with
949,292 first failures at tick $n$. This separate program exercises neither
the Tau parser nor the production arithmetic.
