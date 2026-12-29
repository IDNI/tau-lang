# Horn and two-literal systems over elements

## What a caller gets

`anti_prenexing::solve_horn<node>(clause, X, dual = false)` in
[`horn.h`](../../src/anti_prenex/eliminate/horn.h) and
`solve_two_literals<node>(clause, X)` in
[`two_literals.h`](../../src/anti_prenex/eliminate/two_literals.h)
take a conjunction of equations `E = 0` and inequations `G ≠ 0` and an
ordered nonempty block X of distinct variables of one Boolean algebra.
A *cell* below is a part of the algebra on which each variable and constant of
the system is 0 or 1, as an atom is in a finite algebra; `qlt` and `str` have
no such parts.
The elimination asks both where it would otherwise put the quantifier back:
after the query of a finite block found neither T nor F. A condition that
counts atoms is not used there: it is written with a bitvector subtraction,
which the elimination of an enclosing quantifier cannot read. `qelim` counts
atoms only at the outermost quantifiers, after the elimination.

A result holds a `condition` free of X and a `witness`, a tuple of terms in
block order.

* The condition is equivalent to `∃X clause`, for every value of the other
  variables. Reason: both methods decide the system one cell at a time, and
  in a Boolean algebra a system of equations holds exactly when it holds in
  every cell.
* When the witness is not empty, it satisfies the clause wherever the
  condition holds. Reason: it is put together from cell solutions, and
  each piece is a term in the other variables.
* An empty witness means the condition alone. `nullopt` means the method
  declines and the caller keeps the question.

## Which systems

| Method | Accepts an equation when | Witness without inequations |
|---|---|---|
| Horn | in every cell its solutions are closed under meet (dual: under join) | the least tuple (dual: the greatest) |
| Two literals | in every cell its solutions are closed under majority | the first tuple in X order, 0 before 1, cell by cell |

Reason for the recognition: these closure properties are exactly what
makes a set of bit vectors the models of Horn clauses, or of clauses with
at most two literals. Each equation is tested on its own diagram, so two
equations that fit only together are declined. A visible join
`a | b = 0` is first read as `a = 0` and `b = 0`, which spares the diagram
of the join; if the method then declines, the clause is read again with every
join whole. Reason: such a join
vanishes exactly when every summand does.

Both methods decline when:

* the type has no cells (`qlt`, `str`);
* a member of X is not a variable, has another type, or repeats;
* a conjunct that mentions X is not a plain equation or inequation of that
  type, or hides a member of X inside a leaf, for example under a
  quantifier over a function: the cells cannot see it;
* an equation fails the test of the method and is not a fitting join;
* several inequations remain in `bv[n]` with n > 1 and the rules of the
  next section do not cover them.

The answer does not depend on the order of the conjuncts, since the least,
the greatest and the first tuple are each unique. The two-literal witness
depends on the order of X, as its row in the table says.

## Inequations

Let W(G) be the part of the algebra where the system and `G = 1` hold
together in each cell.

* One inequation: the condition adds `W(G) ≠ 0`, and the witness takes a
  solution with `G = 1` on W(G) and the plain solution elsewhere. Reason:
  `G ≠ 0` needs one cell where G is 1. This holds in every algebra.
* One atom (`bool`, `bv[1]`): all inequations become one, their meet.
  Reason: there is only one cell, so all must hold in it.
* Atomless algebras (`sbf`, `tau`, `qint` and the like): the condition asks
  `W(G) ≠ 0` for each inequation separately; no witness. Reason: below
  every nonzero element there are as many disjoint nonzero pieces as
  needed, one for each inequation.
* Other algebras (`bv[n]`): an inequation that the diagrams show every
  solution meets is dropped. If for any two of the rest the diagrams show,
  for every value of the other variables, a cell where every solution makes
  one of the two equal to 1, each is asked separately; otherwise up to three are decided by counting atoms in each
  union of their regions. No witness when more than one remains. Reason:
  in an atomic algebra two inequations may need the same atom. More than
  three left when the pair test fails, or a type without a word width, are
  declined.

A uniform term for several inequations is not promised. Example: in an
atomless algebra `a ≤ x && x ≠ 0 && x′ ≠ 0` has a solution exactly when
a ≠ 1, and no single term t(a) is a solution for all such a.

## Cost

Let n be the size of X, D the largest diagram reached, A the cost of a
binary operation on diagrams and T that of an if-then-else.

* Horn: O((k + 1) D A) per equation over k members of X to read it, then
  at most n rounds of propagation; after the first, a round evaluates
  only the rules whose premises changed.
* Two literals: O(k² · ∀) per equation, where ∀ is one universal
  abstraction over the other k − 2 members; then O(n³ A + n² T) for the
  closure of the 2n × 2n table of labels and the witness.
* Each inequation in an atomless algebra costs one more solve. Counting m
  inequations uses 2ᵐ − 1 regions and every partition of them.

D and A themselves can double with each member of X. This happens
in the joint diagram of all equations, which is built for several
inequations outside atomless algebras and when the method declines an
inequation, in the projection that then finds its witness, and in the
universal abstractions of the two-literal parts. Labels and witness terms
are diagrams over the other variables and can grow with their number.
No step writes a diagram out as a disjunctive normal form.

## Relation to other code

The [closure of functions](../../src/second_order/so_closure.h) reads the
same Horn parts and two-value parts of an equation over function values,
and decides by least functions and by squaring implications.
