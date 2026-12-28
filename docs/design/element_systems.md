# Horn and two-literal systems over elements

## What a caller gets

`anti_prenexing::solve_horn<node>(clause, X, dual = false)` in
[`horn.h`](../../src/anti_prenex/eliminate/horn.h) and
`solve_two_literals<node>(clause, X)` in
[`two_literals.h`](../../src/anti_prenex/eliminate/two_literals.h)
take plain or prepared conjuncts and an ordered nonempty block of distinct
variables of one Boolean algebra. A successful `element_solution` has an
X-free `condition` equivalent to the existential closure over X. Its
`witness` gives terms in block order that work whenever the condition holds.
Terms can be BDD-backed. An empty tuple means condition only. A false
condition decides impossibility. `nullopt` leaves the question with the caller.
Neither method is wired into the normalizer.

Write an equality as the vanishing of its failure term E (xor of its sides).
Leave X-free conjuncts alone. Split a visible join at zero before building
a joint diagram and retry the original equations if a summand fails.
For each equation use only the k variables of X it mentions.

| Method | Recognition on the diagram | Solution for equations |
|---|---|---|
| Horn | Take the greatest increasing part I(E) and, for each x, the part x′ I(E at x=0). Require their join to cover E. | Start at zero and propagate the increasing bodies to their heads. The least tuple works exactly when every headless part vanishes there. Complementing the unknowns gives dual Horn and the greatest tuple. |
| Two literals | Accept k ≤ 2 directly. For each pair meet E over all other unknowns and require these parts to cover E. | Each forbidden pair supplies both implications. Close by joining paths and meeting their labels. Opposite directions between a variable and its complement must have disjoint labels. The same closure gives the pointwise first tuple in X order, preferring zero. |

Both require pure relative equations with visible decisions for X.
Points such as `qlt`, mixed blocks, hidden occurrences, uncertified
covers and dependent formula structure beyond literals can be declined.
Coverage is per input equation. Combining separate difficult equations into
a single diagram can expose more cases at the cost of making that diagram.

## Inequations

For g ≠ 0 find where the system also admits g = 1 pointwise, using the
same method or general cofactors. Require this region to be nonzero.
For one demand, use its tuple there and the base tuple elsewhere.
Several demands on a single atom must hold together. In atomless algebras
each demand can be asked separately. Otherwise reuse the independence
test and the partition and counting method in [`competing.h`](../../src/anti_prenex/eliminate/competing.h).
Counting takes at most three remaining demands and needs modular words.
Several remaining demands can give a condition alone. A general term for
a split cannot be promised even for x ≠ 0 and x′ ≠ 0.

## Cost and choice

Let n be the block size, D the largest diagram reached, A the cost of a
binary apply, and T that of an if-then-else. Memoized calls visit at most
O(D²) pairs and O(D³) triples respectively, plus leaf algebra and key costs.
Put Q = O(D A + n log(n+1)) for an abstraction and V = O(D T + n log(n+1))
for composition, allowing for sorting. These bounds start with diagrams.
Reading syntax, free-variable sets, zero tests and printing are extra.
Intermediate diagrams and plain output can grow exponentially.

* Horn takes O((k+1) D A) per equation for the sweeps. With r rules,
  d denials and L body occurrences of unknowns, propagation takes at most
  n waves, O(n(r V + L) + d V), and O(n + r + d + L) stored references
  besides diagrams and memo tables. Sparse forward chains can finish in one wave.
* Two literals takes O(D) cofactor work plus a constant number of applies
  for k ≤ 2, otherwise O(k² Q) per equation. With p retained parts,
  closure and extraction use O(n² + p) references and O(n³ A + n² T) time.
* Each additional atomless demand can cost another solve. General witness
  extraction on a joined diagram costs O(n V) after building it. Counting
  m demands uses 2ᵐ − 1 regions and every nonempty subset of each partition.

Prefer a pin or direct abstraction for a small joint diagram when only a
condition is needed. Avoid the dense matrix for sparse Horn chains. The two
methods share input, coverage checks, witnesses for demands and counting.
Horn and two-literal relations are incomparable. Encoding reachability
itself by Horn rules would introduce quadratic state and cubic rule instances.
The [function closure](../../src/second_order/so_closure.h) should retain
its symbolic rows. The explicit matrix can also serve already enumerated
rows without expanding function tables. See the [proofs and hand-in](../../BUILDER.md).
