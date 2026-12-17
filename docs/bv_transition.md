# Executing a guarded word transition

Use this opt-in SDK helper when a client has a complete event, owns the
previous state and wants the next state of an explicit assignment tree.
It evaluates one tick. It neither determines realizability nor predicts a
future trace. The caller still owns authentication, input availability,
ordering, resource limits, effects and persistence. No changes to the
interpreter, its simplifier or its accounting are needed.

## Example

The [transfer](../tests/benchmark/bv_transition/transfer.tau) starts
with three units in a bank and zero in escrow. Event 1 moves one unit
if funds remain. Otherwise any positive event refunds all held funds.
An event of zero leaves both balances unchanged. When the state is
`(2,1)` and event 1 arrives, **both tests are true**. The answer is
`(1,2)` because the first test wins. After four consecutive events
of kind 1 the state is back to `(3,0)`.

Include `boolean_algebras/bv/bv_transition.h` after the usual Tau SDK
headers. Given a successful `api<N>::get_spec_as_written` result named
`parsed`, in the same initialized wrapping BV context,

```cpp
auto p = bv_transition::compile<N>(parsed.value());
if (p) {
    auto state = p->initial();
    bv_transition::words event{1};
    bool ok = p->step(state, event);
    // With the transfer example, ok is true and state is {2, 1}.
}
```

The plan owns its program. A caller can reuse it with independent states.
Tick zero is the reset with no input. Supply the words in `state_names()`
and `input_names()` order, respectively. Query both orders, even for
numbered names. Every field must be present and fit `width()`, including
inputs in untaken branches. Invalid spans return false without a write.
A valid event can cause a hold, which returns true. Success means that
the step ran. To observe a business decision, expose it in the state or
check the relevant change.

## Contract and limits

* One literal reset at index zero per output, plus one always conditional.
  Both arms can contain further conditionals. All leaves must assign
  every reset output once. A bare identity assignment is explicit.
* A guard is a conjunction of unsigned comparisons. Terms can contain
  literals, current `iN[t]`, previous `oN[t-1]` and binary `+ - * / %`.
  Each update expression must refer to a previous output. The helper
  declines same-tick dependencies, stream declarations, mixed widths,
  deeper history, quantifiers and additional temporal obligations.
* One wrapping BV width from 1 through 64. A numeric one is `{1}`,
  whereas the Boolean-algebra top `1` has all bits set.
  [SMT-LIB FixedSizeBitVectors](https://smt-lib.org/theories-FixedSizeBitVectors.shtml)
  specifies unsigned division by zero as all ones and remainder by zero
  as the dividend. Native unsigned operations followed by masking
  implement reduction modulo the word size. For divisor
  \(2^k\), the quotient is a logical shift by \(k\), and the remainder
  is the low \(k\) bits.
* At most 32 inputs, 32 outputs, 32 conditional nodes, expression depth
  64 and a compiler visit budget of 4096. An empty optional is a refusal.
  Use the ordinary path when the helper declines or when stream or solver
  semantics are required. These limits apply after parsing.

## Why the update is simultaneous

A term reads only literals, the previous state and this event. Induction
on its expression gives the same unsigned word in its register. A cached
register is available only along paths on which its definition ran.
All conjuncts ran on the true edge. A failed early comparison may have
skipped later terms, so the false edge inherits only the incoming cache.

Operand order matters when compiling a test. The unsigned comparisons
$a>b$ and $b<a$ agree, as do $a\ge b$ and $b\le a$. But when the
first test reads two new inputs, their order determines the positions
in the input span. Visit $a$ before $b$ and swap only the register
indices in the instruction. For example, for a first guard
`i32 > i31` the span `[2, 1]` must select the true arm. Discovering
the inputs in the opposite order would compare 1 with 2 instead.

In a chain of tests \(g_i\), the indicator of reaching leaf \(i\) is
\(g_i\prod_{j<i}(1-g_j)\). The final default has the remaining product.
These indicators are disjoint and sum to one by telescoping. This
argument applies independently inside each arm of a nested conditional.

For a leading chain of three or more comparisons of the same input with
small literal tags, an index starts execution at the **first** possible
match. Everything skipped starts with a false equality. The selected
test and its normal failure path still run, including repeated tags.
An unlisted tag goes to the first unindexed test or default. The index
ends before any unrelated guard.

At the selected leaf the registers already contain all changed values.
An identity assignment leaves its slot alone. Writing the remaining
slots in any order gives exactly the simultaneous tuple. This proves
the one-step claim for the stated assignment semantics. Induction from
the reset gives the result on each supplied finite event sequence.

The compiler copies bounded expression maps at branches. The program
stores one instruction per emitted operation and separate destination
lists. A step validates both spans, executes only the selected path
and writes only its changes. It uses fixed scratch for 4096 words
(32 KiB), with no per-step heap allocation in the helper. The replay
driver allocates space for the trace. General symbolic startup can
still be expensive, as can parsing large generated expressions.

### When a state word can be omitted

If every leaf preserves the same modular total, a client can sometimes
write a smaller Tau program. In the transfer example the sum of the bank
and escrow is always three. Keep just the escrow, substitute
`{3}:bv[2] - o1[t-1]:bv[2]` for the old bank in its guard and recover
the new bank as three minus the new escrow. A deposit adds one to
escrow, a refund clears it and a hold preserves it. Every branch
therefore reconstructs the original two outputs, including when both
guards match. The same test works for the bank plus cumulative payments
in the charter, and the bank plus pending and paid amounts in the grant.
This is a source-level choice. The helper keeps every declared word.
Dropping one requires a proof for every reachable branch and all guard
operands must still be available. Reconstructing a word can cost time.

## Contract examples and trusted inputs

All [examples](../tests/benchmark/bv_transition) are small policies
for testing. None moves assets or verifies signatures.

* [Charter](../tests/benchmark/bv_transition/charter.tau) uses a trusted
  vote count out of five, a proposal kind, an amount and an epoch. The
  initial bank is 1000. A payment needs three votes, a reserve of 250,
  a per-payment cap and at most 200 total in this epoch. Four votes
  pause spending or advance exactly one epoch while running. Five
  resume or adjust the cap within 1 to 150. Renewal snapshots the paid
  total, so leftover allowance does not carry forward. Kinds 0 through
  5 encode pay, pause, resume, renew, increase and decrease. The event
  order is kind, votes, amount, epoch.
* [Grant](../tests/benchmark/bv_transition/grant.tau) has a trusted
  logical clock. Kind 0 advances time. Kind 1 with four or five votes
  can reserve up to 250 while keeping 250 in the bank. A claim (kind 2)
  requires the authenticated flag and a time in the half-open window
  from funding time plus two through funding time plus five, excluding
  the latter. At or after expiry the **next event** refunds the grant
  and consumes that event, even a clock tick or otherwise eligible
  claim. The clock never wraps. A missing tick can stall progress.
  The event order is kind, votes, amount, authenticated flag.
* [Swap](../tests/benchmark/bv_transition/swap.tau) takes direction,
  amount and minimum output. It computes its own quote. Both reserves
  are positive and at most \(2^{24}-1\). The capacity guard bounds the
  updated input reserve before adding. With a fee multiplier of
  997/1000, the numerator fits in 58 bits. Direction 1 exchanges the
  input and output sides. An invalid direction, empty trade, zero
  payout, insufficient output or capacity failure holds the state.
* [Wide payout](../tests/benchmark/bv_transition/wide.py) generates Tau
  for a different interface. The caller supplies direction, amount,
  proposed payout and minimum output. The reserves and amounts can
  use all 64 bits. Tau checks the proposal. It needs neither a
  trusted quote nor a wider BV type. The extra guard work and larger
  source are the cost of this interface. No liquidity-token accounting,
  routing, external transfers or price oracle is modeled.

## Checking a wide payout

Orient reserves as input \(x\) and output \(y\). Require \(a>0\),
\(x+a\le 2^{64}-1\), \(0<q<y\) and \(q\) at least the requested
minimum. The [reference fee formula](https://github.com/Uniswap/v2-periphery/blob/master/contracts/libraries/UniswapV2Library.sol)
gives the integer quote \(\lfloor997ay/D\rfloor\), where
\(D=1000x+997a>0\). Define

\[
R=997a(y-q)-1000xq.
\]

The proposal is exact iff \(R\ge0\) and \(R-D<0\).
The strict upper check rejects underpayment, even when a smaller
payout preserves the reserve product. Moreover,

\[
1000((x+a)(y-q)-xy)=R+3a(y-q)>0.
\]

Use three digits in base \(B=2^{25}\), with \(P=B^2\) and \(M=B^3\).
This is the smallest power-of-two radix with three digits covering
\(D\le1000(2^{64}-1)\). Neither \(M\) nor \(D\) needs a word.
For each product \(fst\) scale each convolution column by the
fee \(f\). Collect the three columns of degree below three. The
remaining coefficient of \(M\) is exactly

\[
 H(f,s,t)=(fs_1)t_2+(fs_2)\lfloor t/B\rfloor.
\]

It is below \(1000\cdot 2^{128}/M<2^{63}\). Write \(H_+\)
for the tail of \(997a(y-q)\) and \(H_-\) for that of \(1000xq\).
For the low columns let \(P_i,N_i\) denote the two unsigned sums.
Each has at most three scaled products, hence is at most
\((B-1)K\) for \(K=3000(B-1)\). Set \(c_0=K\) and compute once

\[
 w_i=((B-1)K+c_i+P_i)-N_i,\quad
 c_{i+1}=\lfloor w_i/B\rfloor,\quad r_i=w_i\bmod B.
\]

Inductively \(0\le c_i\le2K\). The subtotal before subtraction
is at least \(N_i\) and at most \(2BK<2^{64}\). Subtracting the
bias and summing the three column identities gives

\[
 R=M(c_3+H_+-K-H_-)+Pr_2+L,\qquad L=Br_1+r_0.
\]

Since \(0<D<M\), require \(c_3+H_+=K+H_-\). Both sides fit in
64 bits. To test the remaining strict inequality split each of
\(a,x\) at \(P\) before weighting by 997 and 1000 respectively.
Call the resulting sums \(D_l,D_h\), so \(D=D_l+PD_h\).
The low sum is unnormalized but below \(1997P\). Therefore

\[
 r_2+\lfloor(1997P+L-D_l)/P\rfloor < 1997+D_h
\]

is exactly \(Pr_2+L<D\). The offset prevents underflow,
\(1998P<2^{64}\), and \(D_h\le1997(2^{14}-1)\).
Repeated terms in the emitted guard share the plan's expression cache.
Run the directed arithmetic regression with
`python3 -m unittest discover -s tests/benchmark/bv_transition -p test_wide.py`.

## Replay on Linux

From the repository root with the Release BV dependencies available,

```sh
./dev preset release-tests-bvonly --target TAU_static -DTAU_BUILD_STATIC_LIBRARY=ON -DTAU_LTO=OFF
b=build/release-bvonly
cmake --build "$b" --target test_bv_transition
ctest --test-dir "$b" -R '^test_bv_transition$' --output-on-failure --no-tests=error
prefix="$PWD/build/transition-sdk"
cmake --install "$b" --component Library --prefix "$prefix"
cfg=$(find "$prefix" -name TauConfig.cmake -print -quit)
d=tests/benchmark/bv_transition
cmake -S "$d" -B build/transition -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang++ -DTau_DIR="$(dirname "$cfg")"
cmake --build build/transition --target bv_transition_replay
python3 -B "$d/replay.py" build/transition/bv_transition_replay --pairs 6 --ground
```

Use the SDK's compiler and library search paths. Python 3.10 or newer
suffices. The script compares every state with a separate integer model.
The three small examples also run end to end through `api::step`.
`--ground` substitutes the previous state and inputs at directed steps,
leaving the output unknown for Tau. This checks the arithmetic and
choice of branch in isolation. Add `--symbolic` to try the interpreter
on the original larger specifications for one event with a 30-second
limit per example. A timeout yields no speed ratio.

The CSV separates parsing, setup, the event loop and the entire fresh
process. The loop includes recording outputs and binding inputs. The
interpreter uses serialized streams, while the helper takes words.
Report both process and loop measurements. There is no transaction
throughput or consensus cost measurement here.

### Cost of starting a process versus reusing a plan

The three short controls use 32 events each. To test a longer stream,
repeat that input sequence without resetting the state. Each repetition
extends the independent reference trace too. For instance,

```sh
for name in counter transfer nonlinear
do
    python3 -B "$d/replay.py" build/transition/bv_transition_replay \
        --pairs 6 --only "$name" --control-repeats 256 > "timing-$name.csv"
done
```

For each pair, divide the interpreter's `process_ns` by the helper's
`process_ns`. Report the median of the six ratios, including both orders.
Repeat with factors 1, 8 and 128 for the shorter traces.

An illustrative Linux x86-64 run with Clang 19, Release BV-only and
LTO off gave these fresh-process ratios. Each pair used the same logical
CPU. The three longest workloads ran on separate cores concurrently.
The host was shared. The ranges in the last column are the smallest
and largest of all six paired ratios at 8192 events.

| Control | 32 | 256 | 4096 | 8192 | Range at 8192 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 4-bit counter | 2.81× | 13.94× | 161.17× | 280.30× | 250–398× |
| 2-bit transfer and refund | 3.47× | 12.63× | 154.03× | 301.57× | 232–331× |
| 3-bit arithmetic | 4.58× | 13.45× | 158.35× | 323.10× | 207–363× |

The first measurements used an external loop over the same replay
driver. Repeating the 8192-event point with the option above gave
339× for the counter (202–376×), 238× for the transfer (168–302×)
and 328× for arithmetic (192–355×). These are observations on a
shared machine, with no promised lower bound.

The longer traces amortize parsing and process startup. This comparison
includes general stream handling versus already bound words. The table
says nothing about interpreter speed on the larger policy and payout
examples. All four hit the 30-second cap in the one-event attempt.
A hand-written payout check can be considerably faster than the helper.

## Full-width payout comparison

The installed SDK processed the same 16,384 events **8.6% faster in the event loop** with the shared calculation. This is the median of six paired original/patched time ratios (1.086×), alternating which generator ran first in fresh processes. The baseline was [616045586](https://github.com/TheDarkLightX/tau-lang/commit/61604558622e7453b32b9f3e090cb84b8db1e878). Both versions matched the integer model at every step.

| Phase | Original median | Patched median | Median paired ratio |
| --- | ---: | ---: | ---: |
| Parse | 311.83 ms | 307.30 ms | 0.996× |
| Plan setup | 127.96 µs | 112.86 µs | 1.139× |
| Event loop | 1.500 ms | 1.380 ms | 1.086× |
| Whole process | 342.64 ms | 337.93 ms | 0.997× |

The loop includes input binding and output recording. Parsing dominated fresh-process time. Each version won three of the six whole-process pairs, so there is **no demonstrated end-to-end speedup**. The paired ratios are computed before taking the median, which explains why they differ from ratios of the displayed medians.

The focused CTest and all 59 grounded replay steps passed. Each generator also passed 18 directed interpreter checks covering both directions, 31-, 137- and 138-bit numerators, and quotes one below, equal to and one above the floor. These checks fix the previous state and inputs. With the full symbolic specification, both versions timed out at 30 seconds on the one-event attempt. The comparison therefore ended with incomplete results for symbolic execution and whole-process speedup. The timeouts establish neither a symbolic speedup nor a slowdown.

To repeat the timing comparison, run `python3 tests/benchmark/bv_transition/replay.py <driver> --only payout --pairs 1 --ticks 16384` once per revision in each of six alternating pairs, using the same installed driver. Use `--ground --symbolic` separately for the directed replay and capped interpreter attempt.
