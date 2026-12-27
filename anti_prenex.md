# Anti-prenexing — pseudocode baseline

Spec: Chapter 5 of `taba0.5.tex` (= ch. 5, p. 51 of `taba0.5.pdf`). Paper steps
`2a`–`2k` are cited inline; step `(3)`, the universal branch, is handled by
dualisation in `PROCESS_BLOCK`. Steps `2e`–`2j` — one Boole decomposition
on a chosen pivot — are one licensed decomposition (§6) under a
no-duplication test: `TRY_DECOMPOSE`, on the atom whose two signs sit in
sibling conjuncts. When the chosen atom is a PIN — an equation whose zeros
fix a binder variable, so its truth substitutes that variable away (§3,
`TRY_WITNESS`) — its T-arm deletes that binder. All
remaining case analysis is `EXPAND` (§6), distributing disjuncts the
formula already contains. A disjunction of negated equations, a NEGATIVE
TREE (§1), never blocks a variable's settling and is taken whole by the
clause methods when it reaches a leaf.

Two phases, sharply separated:

1. **Push** (§4–§6) — an existential block is pushed inward, by identities valid
   in any BA (invariant 1), until every variable scopes a single conjunctive
   clause — the whole block at once when the matrix allows, variable by
   variable (the settle move, §6) when it does not.
2. **Eliminate** (§7) — **type-specific**: the clause is handed to the method
   for the block's Boolean-algebra type.

Two assumptions from the paper (`taba0.5.tex:2881–2887`):

1. The formula is a **DAG sharing common subtrees**, so a term may be used many
   times without blowup. `EXPAND`'s state merging depends on it — equal states
   are equal hash-consed nodes — and it makes the memo tables hit and the
   result joins' membership test O(1).
2. `0x = 0`, `0 ∪ x = x`, `1x = x` and `1 ∪ x = 1` fold automatically —
   subsumed by `SIMPLIFY_TERM`/`SIMPLIFY_ATOM` (invariant 6). Constant-only
   atoms fold through the node test's evaluation on demand where the terms
   are backed, and through `FUSE_CONSTANTS` and the construction hooks at the
   exits (§3).

Pseudocode only; baseline for further changes.

---

## 1. Notation

```
φ, ψ     formulas               f, g     terms (BFs)
x        one variable           X        block: ordered var list, outermost first
τ        a BA type                T, F     the truth constants
type(t)  the type of t's VALUE — for a cast, its target type
types(S) the types of the VARIABLES of S — a block, FV(φ), a query — read at
         each variable, O(1) each; one type unless casts join two (inv. 2)
f₀, f₁   cofactors f[x←0], f[x←1]
f′       complement             ∪ · +    join, meet, ring sum
|φ|      cached node count, LAZY: computed on the first query, memoised on
         the node, never recomputed — a tree count over the hash-consed DAG
         (the sort convention of 2d, the case witness, and EXPAND, and the
         metric of §5's size acceptance), O(1) at every query. An atom counts
         1, its terms are not children; a reference and a temporal operator
         count 1 like an atom; |¬ψ| = |Qx.ψ| = 1 + |ψ|; a connective chain is
         counted along its STORED BINARY SPINE, so k members give
         k−1 + Σ |members|
‖·‖      the count IN MEMORY (§10) of a TERM: for a PLAIN term its distinct
         term-structure nodes — operators, functional quantifiers and leaves
         once each, wrappers not counted, a leaf's inside not entered — and
         for a BDD-backed term the BDD's distinct nodes, its terminals
         counting 0 — TRY_WITNESS's tie-break among a variable's
         pins reads it, the cost every later compose or replace of the
         witness pays. No procedure reads a formula's in-memory count (the
         decomposition licence, §6, uses |·|); §10 names it only in the
         cost argument
neg(φ)   the NNF of ¬φ — TO_NNF's NEG (§3), factored — a pure function of
         the node: computed on first demand and cached on it
closed_join(φ)
         the per-node FACET of an ∨-node φ built by SIMPLIFIED_OR_JOIN (§3):
         steps 1–3 found nothing more among its members. Unconditional, like
         neg. Exact while no cap bit and no drop was refused in the join that
         set it; otherwise a hint whose loss costs precision only
h(φ)     cached structural hash, set at construction from the node's kind and
         its children's hashes — wide enough that collisions are negligible.
         Every input is canonical (phase-0 binder ids, source names for free
         variables, BDD-canonical terms), so h is a pure function of CONTENT:
         identical across runs, components, and inputs sharing subtrees
FV(φ)    cached free-variable set, LAZY: computed on the first query,
         memoised on the node, never recomputed — the union of the children's
         sets, the leaf occurrences inside backed terms and inside reference
         arguments included, formula-binder and functional-quantifier
         subscripts excluded — every X ∩ FV test in this document is an
         intersection of cached sets, never a walk

CONTENT ORDER — the canonical total order on nodes: by h, ties broken by
    structural comparison (kind by a fixed rank, children left to right,
    variables by identifier). A pure function of content — the tie-break of
    last resort everywhere (result-join emission, EXPAND's disjunct key), so
    no order anywhere depends on construction history

functional quantifiers (lem:xelim):   ∀ₓf = f₀·f₁      ∃ₓf = f₀ ∪ f₁
  over a block: ∀_X, ∃_X — one BDD quantification, never expanded to 2^|X| terms

atom shapes reaching the core (post phase 1), each optionally under one ¬:
    f = g   |   f ≤ g   |   f < g
    — never f ≠ g, and no mirrored/negated order operator (≰ ≮ ≥ > ≱ ≯)
    — where the order is total on its two sides an order atom is f < g
      alone: `f ≤ g` is written ¬(g < f) (invariant 4)
    — equations stay as written (invariant 4); order atoms are never rewritten
      into equations but by SIMPLIFY_ATOM's arithmetic spelling (§3) —
      never split by the push, they ride whole into clauses —
      consumed only by ELIMINATE_FINITE_CLAUSE — ISOLATE_ARITHMETIC first,
      which may substitute into one or replace a variable's bounds by
      X-free order atoms (§7), then its finite sweep for a LINEAR one, its
      solver path otherwise
    PURE (¬)equation: both terms built from variables, constants, the BA
      operations ∪ · ′ + and functional quantifiers alone — no reference, no
      arithmetic, no foreign-typed subterm (of a type other than the atom's
      value type, a cast's operand included). The literal shape §7's engines
      decide without a solver (the router's split extends it to LINEAR
      conjuncts and pure units); 2a's top-level positives and the
      consistency check (§6) take only these
    PURE RELATIVE TO X, for the block X at hand: PURE with one more kind of
      leaf — an X-FREE subterm of the atom's value type holding no reference
      and no cast, arithmetic included but of the LINEAR operators alone,
      as a tier-2 query reads every leaf at the bit level (§7) — an opaque
      element the BA operations act on, so every tier-0 and tier-1
      identity of §7 holds over it. A
      subterm holding a variable of X is no leaf: a block variable under
      arithmetic stays the leaf hazard (below). In the backed regime an
      arithmetic leaf is spelled already (§3), so two leaves equal after
      NORMALIZE_ARITH are one node. Read only where the block is known —
      the router's guard and split, the pure engine's freeze, and through
      LINEAR (below) its squeeze, tier choice, negative subsumption and
      tier-2 query (§7), and 2b's census (§6); 2a and the consistency check
      keep PURE
    LINEAR conjunct (finite types): a (¬)equation, a (¬)order atom or a
      negative tree whose terms are built from variables, constants, the BA
      operations ∪ · ′ + and the LINEAR operators — the arithmetic sum ⊞ and
      difference ⊟ (Tau's `+` and `-`; `+` here is the ring sum, Tau's `^`),
      multiplication by a constant `c × t`, division `t / c` and remainder
      `t % c` by a nonzero constant, shifts `t ≪ k` and `t ≫ k` by a
      constant, `min` and `max`, and a cast `(τ) t` between finite types of
      one owning algebra —
      holding at least one of them or an order atom; no reference, no
      functional quantifier, and no foreign-typed subterm but a cast's
      finite-typed operand. The finite sweep reads it natively
      (§7); no BA-level move reads inside it — a block variable under
      arithmetic is the leaf hazard (§7, the router) — so the squeeze takes
      it as neither a positive nor a negative. The router takes one, after
      ISOLATE_ARITHMETIC, only when it is not PURE RELATIVE TO the block and
      IS_LINEAR_ARITHMETIC accepts it (§3, §7). For the block X at hand, a
      conjunct PURE RELATIVE TO X is not LINEAR: the squeeze, the tier
      choice, the negative subsumption and the tier-2 query read it as pure
    NEGATIVE TREE: an ∨-node all of whose leaves are negated equations —
      ∧-nodes allowed inside; a top-level ∧ of such things is not one tree
      but several conjuncts, each a literal or a tree. The leaf methods take
      a tree whole (§7), so it is FINAL for scope narrowing: it never flags a
      variable as unsettled (§6). The exception is a MIXED tree: under a
      finite block X (§7), one holding a literal of a type X's sweep does not
      read — not finite, or not owned by X's algebra — which is X-free
      (inv. 2). The sweep cannot read it whole, so it is a disjunctive
      conjunct like any other: as the whole formula it is pushed per
      disjunct (2d), as a conjunct it flags its variables and EXPAND
      distributes it, ∃X((n ∨ c) ∧ R) = ∃X(n ∧ R) ∨ (c ∧ ∃X.R) for an
      X-free c. Every tree stays a disjunctive conjunct for EXPAND, which
      may distribute over it like any other (§6, EXPAND).
      Untouched by the classification: SIMPLIFY's literal rules, |·|, h,
      FV. Post phase 1 no FUSED negated order operator exists
      (NORMALIZE_OPERATORS), but a ¬ over an order atom does — NEG builds
      one (§3), and where the order is total on its two sides it is how
      `≤` is written, `a ≤ b` as `¬(b < a)` (inv. 4) — and it is no negated
      equation: an
      ∨-node holding one is no tree. The class reads spelling, never the
      KEY (below): a complement literal is an equation, so an ∨-node
      holding one is no tree either. FLAT: a tree whose members are all
      literals; NESTED otherwise
    PLAIN conjunct: not an ∨-node — a literal, a unit, a reference.
      DISJUNCTIVE conjunct: an ∨-node, a negative tree included
    SINGLE-ATOM TYPE: a finite type of width 1 (below) — bv[1], bool. Every
      term ranges over {0, 1}, so ¬(l = r), l = r′ and l′ = r are one
      literal. Read off the width the owning algebra declares, never off a
      BA's name
    COMPLEMENT LITERAL ā of an equation a = (l = r) of a single-atom type:
      a with ONE side complemented — the constant side when there is one,
      so `t = 0` and `t = 1` are each other's, otherwise r — as its regime
      builds a complement: a BDD-backed side by its BDD's complement edge,
      one O(1) flip of the interned reference (§1 term representation),
      any other side through the construction hooks, which fold `0′`, `1′`
      and `t″` and keep a BA constant's complement `{c}′` spelled. So the
      complement literal of ā is a again. It is NEG(a) (§3) and the
      equation the disequation conversion writes for ¬a (§3). Every other
      atom has none: its
      complement is ¬a
    KEY of a literal: the atom it is filed under, with its SIGN — the
      literal itself, positive, or the atom under its ¬, negative. An
      equation l = r of a single-atom type is filed with the complement
      STRIPPED from both sides: l is l₀ or l₀′, r is r₀ or r₀′, the key is
      l₀ = r₀, and the sign is the PARITY of the stripped complements — so
      l = r and l′ = r′ are the key's positives, l = r′ and l′ = r its
      negatives, and ā has a's key with the other sign. A side reads as
      complemented when it is `1`, the complement of `0`; a BDD-backed
      side whose reference carries the complement edge — the BDD stores a
      function and its complement as one node, and which reference carries
      the edge is a function of content; a plain side `t′`, the hooks
      having folded `t″`; of a BA constant and the algebra's own complement
      of it, the content-second (§1). A side `{c}′` strips its prime, and
      the constant rule then applies to `{c}` as well, each strip counting
      in the parity, so `{c}′` and `{~c}` are filed under the
      content-first of `c` and `~c`.
      O(1) per side, a stripped backed side being its node with the edge
      flipped. The key need not occur in the formula: the census (§6) and
      the path sweep (§3) count and match literals by key, and
      `[atm ↦ T/F]` (§3) erases every spelling of atm's key. So a guard's
      two cases `h = 0` and `h = 1` are one atom in two signs, as `h = 0`
      and `¬(h = 0)` are at every other width
    ORDER COMPARISON cmp(a, b) of two constants of one type: −1, 0 or 1,
      or none. On an arithmetic type (below) and on a single-atom type
      (above) the two compare as the words their binary digits read,
      unsigned, at any width; on a type whose owning algebra orders its
      constants, its answer — none for a constant that denotes no single
      value of its type; on any other type none. A finite type without
      arithmetic is not compared: its order is its lattice's, under which
      two constants may be incomparable. Read off what the owning algebra
      declares, never off a BA's name
    RANGE of a term t, held along a path by the path sweep and by the
      ∨-join's ENVs (§3): the interval they know t lies in, an upper bound
      (h, hs) and a lower bound (l, ls), each optional, a constant with a
      STRICTNESS flag. A literal SETS one bound of t's RANGE when its KEY
      is a strict order atom t < k or k < t, k a
      constant and t none, each denoting a value of its type under every
      assignment of its free variables (§3, `TRY_WITNESS`), as the owning
      algebra answers — every term of an arithmetic type does — so that
      ¬(a < b) is b ≤ a:
          t < k  T: upper (k, strict)       k < t  F: upper (k, non-strict)
          k < t  T: lower (k, strict)       t < k  F: lower (k, non-strict)
      and, on an arithmetic type of width n, when it is a BOUNDARY
      EQUATION t = 0 or t = 2ⁿ − 1, either side written first:
          t = 0       T: upper (1, strict)            F: lower (1, non-strict)
          t = 2ⁿ − 1  T: lower (2ⁿ − 1, non-strict)   F: upper (2ⁿ − 1, strict)
      The path sweep and the ∨-join read a non-strict f ≤ g whose sides
      both denote a value as above as ¬(g < f), and match it under that
      KEY: t ≤ k sets the upper bound (k, non-strict), k ≤ t the lower
      bound (k, non-strict). The KEY above, which the census (§6) and
      `[atm ↦ T/F]` (§3) share, files f ≤ g as written.
      A bound keeps the TIGHTER of two: the smaller h, strict before
      non-strict at equal h; dually the larger l, strict first. The RANGE
      CROSSES when h < l, or h = l and hs or ls: no value lies within it,
      as when one key is held both ways. LOOKUP of a key on t, a boundary
      equation read as its order form — t = 0 as t < 1, t = 2ⁿ − 1 as
      ¬(t < 2ⁿ − 1):
          t < k′   T when h < k′, or h = k′ and hs;   F when k′ ≤ l
          k′ < t   T when k′ < l, or k′ = l and ls;   F when h ≤ k′
      and open otherwise. These are laws of every total order, dense or
      discrete. Constants compare by the ORDER COMPARISON; a literal whose
      constant it cannot place sets nothing
    HANDLE of a literal: its term t when its KEY is an order atom t < k or
      k < t against a constant k, t not one, or when it is a boundary
      equation that sets a RANGE — whatever the type, whether its
      constants are ordered or not; its KEY otherwise. Purely syntactic.
      An ENV ANSWERS a handle when it holds a key with that handle, a
      derived key included, or a RANGE of that term

discharge (both valid in ANY BA — thm:boole-const):
    ∃X. f = 0   ≡   ∀_X f = 0
    ∃X. f ≠ 0   ≡   ∃_X f ≠ 0

    ≠ is NOTATION ONLY from phase 1 on: an emitted `h ≠ 0` denotes the
    formula-level ¬(h = 0) (invariant 4) — no fused ≠ atom is ever built.

term representation, phases 4 and 5 (PREPARE_TERMS … FINISH_TERMS):
    From phase 4 to the spelling every side of an EQUATION is ONE canonical
    BDD: converted once, at the push's start (§4), and spelled once, after
    phase 5's two SIMPLIFYs (§3) — a component's setup converts nothing, its
    close spells nothing.
    Every DECISION VARIABLE is a formula variable, free or bound; the LEAVES
    (terminals) hold everything else: BA constants, references,
    functional-quantifier chains, foreign-typed and arithmetic subterms.
    A constant leaf and its complement constant are ONE node, reached with
    or without the inverter, the content-first of the two the stored one;
    the complement is the algebra's own complement of the constant.
    This is thm:mnf over every variable,
    f(x⃗) = ⋃_{a ∈ 2^|x⃗|} f(a) · x⃗^a, the leaves its BA coefficients.
    THE ORDER is ONE GLOBAL COMPARATOR, the same for every call: the free
    variables by name, then the binder variables by canonical binder id,
    outermost first; ties by content order, the BA type included. Phase 0's
    ids decrease strictly inward (§3), so the innermost land at the BOTTOM;
    sibling scopes sharing an id share the variable — harmless, they never
    meet in one term. Every variable met at a Boolean position is a decision
    variable, and the comparator places any variable, one born during the
    call included. The BDD library holds this one order for every phase and
    every call, so no order change ever clears its tables.
    Only the sides of EQUATIONS are backed: an order atom is never cofactored
    (cof_memo keys are TERM_OF of equations) and the solver path consumes it
    as written, so it stays plain whatever it touches; reference arguments,
    inside leaves, stay plain too. The router's isolation builds the BDD of a
    plain Boolean atom as a KEY alone, never stored in the formula (§7). A
    variable-free side is its terminal. One
    BDD is one term node (interned), never reordered; a term of the formula
    is spelled at phase 5 alone.
    Consequences:
      - cofactoring on a variable is a RESTRICT over the levels above it —
        linear, memoised by the library: on x ∈ X for COF (§6), on a free y
        for SIMPLIFY's propagation (§3)
      - the block being eliminated sits at the BOTTOM of every term it
        touches — inner blocks are processed first (§4), and a variable of
        one survives only inside a unit or a leaf — so a sub-BDD hanging at
        X's levels holds X and leaves alone: ∀_X f replaces it by the MEET OF
        ITS LEAVES, ∃_X f by their join, read from below — one linear
        traversal. A settled sub-block (§6) with block variables still
        pending below it is quantified through their levels
      - substitution (TRY_WITNESS, at every call site) is a BDD compose
        PLUS rewriting x inside the leaves (r(x) ↦ r(t)) — sound for any term,
        reaches every occurrence, needs no leaf guard. Every reference argument
        it changes is handed ONCE to the caller's re-simplification, so
        arguments stay simplified (inv. 6): phase 1 simplifies them at entry
        (§3), and substitution is the only rewrite that reaches inside a
        reference (§4). Needed because references are
        leaves: a dead occurrence like x·x′ ∪ a inside an argument would keep
        the FV guards (X ∩ FV, `usable`) conservative
      - FUNCTIONAL QUANTIFIERS ARE TRANSPARENT — term operators binding their
        subscript: Y is excluded from FV and alpha-renamed with the formula
        binders. Cofactoring on x ∉ Y commutes with them —
        ∀_Y(x·b₁ ∪ x′·b₀) = x·∀_Y b₁ ∪ x′·∀_Y b₀, dually for ∃_Y: a
        Y-substitution is a homomorphism fixing x, and meet/join distribute
        over an orthogonal decomposition — so a chain SLIDES down its body to
        its subscripts' levels. The slide lives in the BDD library's term
        construction and runs wherever a chain is built into a BDD: at ENTRY
        on every chain kept or stuck inside a body `RESOLVE_FUNCTIONAL_PLAIN`
        builds (§3), in PHASE 4 on every chain kept or stuck at entry, met by
        the conversion (`PREPARE_TERMS`, §3), and on every chain `DISCHARGE`
        keeps (§7). With canonical ids — phase 0's, and again from phase 4's
        entry (§4) — the chain's subscripts are the lowest levels of its
        body, so the slide is one linear walk; nesting recurses
        innermost-first. The variables above
        stay decision structure; below each path through them the piece over
        the subscripts' levels becomes ONE LEAF, the chain over that piece,
        put through the constructor, which drops the chain from a piece
        holding no subscript and folds a closed piece to a term of constants:
        ∃_y(x·y ∪ x′·b), x outer, comes out x ∪ x′·b, as ∃_y y folds to 1.
        Such a leaf adds no hazard — its subscripts are bound by the chain,
        and whatever else it holds sat in a leaf already — so no chain hides
        a block variable. Under keep_functional, deep block nesting stacks
        quantifier chains at the leaves — linear per level, amortised by
        hash-consing, inherent to symbolic mode.
      - LEAF HAZARD: a block variable may occur inside a leaf — a reference
        argument, a foreign-typed or arithmetic subterm — where cofactoring
        does not reach: a leaf is opaque, its Shannon expansion may not be
        assumed, so a leaf-x makes f₀/f₁ not cofactors at all. A stuck
        chain's subscript hiding in such a leaf stays hidden there, the same
        hazard met by the chain's own quantification (§3, the stuck rule).
        A call of a function that nobody defined is no such leaf over a type
        without arithmetic: phase 3 has written it over the values of the
        function at 0 and 1, which hold no block variable
        (`CALLS_AT_CORNERS`, §3).
        The test is LEAF_FV(t) ∩ X ≠ ∅ (§3), read behind `usable` (COF) and
        the methods' `opaque?` (§7)

arithmetic form (NORMALIZE_ARITH, §3):
    FINITE TYPE of width n: a finite BA of n atoms, of weights 2⁰ … 2ⁿ⁻¹,
      whose constants read as n binary digits, so its values are the
      integers 0 .. 2ⁿ − 1 — bv[n] and bool (width 1), for two. Read off
      the width the owning algebra declares, never off a BA's name. A
      finite type need not be an arithmetic one
    ARITHMETIC TYPE of width n: a finite type of width n with arithmetic
      operators, which compute modulo 2ⁿ — bv[n], for one. On any other
      type no form is read, and its arithmetic operators are opaque
    ELABORATED INPUT: when arithmetic is widened, each atom is elaborated to
      one width — its operators compute at that width, its leaves are cast
      up to it — so every node computes modulo 2ⁿ of its own type's width.
      ANTI_PRENEX takes its input elaborated: the caller widens, the entry
      does not. Atoms built inside from elaborated pieces stay elaborated
    ATOM of a form: a subterm the form does not read — a variable, a
      Boolean term (∪ · ′ + at its top, the complement bridge apart), an
      opaque operator (/ % ≫ min max, ≪ by a non-constant, a reference, a
      functional-quantifier chain, a subterm of another type), a cast — a
      widening cast included — or a sum that is a factor of a product. A
      form spans nodes of ONE type; another type is reached only through a
      cast, an atom. An atom's arguments are spelled first; a Boolean atom
      is then KEYED by SIMPLIFY_TERM
    MONOMIAL: a product of atoms, a multiset in content order; a repeated
      atom is a repeated factor
    AF(t), the ARITHMETIC FORM of a term t of an arithmetic type of width n:
      a map from monomials to nonzero coefficients plus a constant, all
      words in [0, 2ⁿ) at any width, a zero coefficient dropping its
      monomial — read bottom-up through
        ⊞, ⊟        add / subtract the forms
        ×           the product of the forms when at most one factor is
                    non-constant or every factor is a single monomial; a
                    sum times a non-constant factor is not distributed, the
                    sum is an atom of the product. A constant always
                    distributes: 2 × (x ⊞ 1) = 2·x ⊞ 2
        t ≪ k       k constant: 2ᵏ · AF(t)
        f′          the COMPLEMENT BRIDGE, wherever a form is read, an
                    equation side included: −AF(f) − 1
        a constant  its value, the terminals 0 and 1 included; an
                    unreadable constant is an atom
      Constants fold modulo 2ⁿ whether or not arithmetic is widened: on
      elaborated input that is exact (3 ⊟ 5 is 2ⁿ − 2), although the
      construction hooks keep an underflowing constant difference symbolic
      while arithmetic is widened
    WIDTH 1: on an arithmetic type of width 1 every arithmetic operator is
      a Boolean one: ⊞ and ⊟ are +, × is ·, min is · and max is ∪;
      a ≪ b, a ≫ b and a % b are a·b′ — a shift by 1 clears the bit, a
      remainder by 1 is 0 and by 0 is a; a / b is a ∪ b′ — by 1 it is a,
      by 0 it is 1, the type's all ones.
      NORMALIZE_ARITH rewrites them so, and the term, now Boolean, goes to
      SIMPLIFY_TERM whole — it has no form. Met in the
      plain regime only: phase 1 simplifies every atom before the first BDD
      is built, and no later substitution carries a width-1 arithmetic
      operator, so the backed regime meets none (asserted) and no BDD is
      rebuilt
```

`ctx` carries:

| field | meaning |
|---|---|
| `order` | the global order (§1), the same for every component and every call — free variables on top, the innermost block at the **bottom** |
| `prio` | variable priority. inner → **higher** rank; within a component the non-arithmetic variables rank outermost (§5) — read by `EXPAND`'s disjunct key, `DECOMPOSE_ARMS`'s choice among a pin atom's pinned variables, and `FOLD_DECIDED`'s probe variable |
| `subsume_max` | threshold on a clause's negative count, above which `SUBSUME_NEGATIVES` (finite method only) skips its O3 scan. `K = 32`. Free to tune: subsumption costs no precision, so neither taint nor flush attaches (cache scope, below) |
| `qbf_node_max` | node budget for the BDD sweep of `DECIDE_FINITE` — peak live nodes of ONE sweep, checked by allocation high-water mark — past which the sweep gives up and the solver decides alone (§7). `K′ = 2²⁵` |
| `solver_turns` | the lengths of the solver's first turns in `DECIDE_FINITE` (§7): `100 ms, 1 s, 10 s, 60 s`. Past the list a turn is six times the one before it. An EMPTY list gives the solver no turn before the sweep gave up. Read BARE from the process-wide defaults. Precision and time, never soundness: both engines are exact, so neither taint nor flush attaches |
| `qbf_open_node_max` | node budget for the BDD sweep of `DECIDE_FINITE_OPEN`, counted as `qbf_node_max`'s, past which the open query re-wraps undecided, no `ASK` posed. An open query only detects: the enclosing block that closes the re-wrap decides it — at the top level `DECIDE_LEFTOVERS` (§3) closes it once more, with the units beside it — so a smaller budget here spares work that block repeats. `2²⁰` |
| `case_max` | threshold on a case pin's branch count, above which the case witness (`TRY_CASE_WITNESS`, `TRY_WITNESS_DEEP`) declines — each branch copies the surrounding spine, repaid only by the deleted binder; past it the conjunct is left to the decomposition and `EXPAND` (§6). `K″ = 16`. Phase 2's `TRY_WITNESS_DEEP` predates any ctx and reads the constant `K″` bare |
| `accept_growth` | growth factor of the per-component SIZE ACCEPTANCE (§5): a component push whose result exceeds `max(γ·\|input\|, accept_floor)` is discarded for the re-wrapped input (inv. 3). `γ = 16`. Neither taint nor flush attaches (cache scope, below) |
| `accept_floor` | absolute `\|·\|` under which acceptance never fires — moderate growth is routine and often repaid downstream; the test exists for detonation (§5). `2²⁰` |
| `propagate_growth` | cap on a pin of `SIMPLIFY` (§3): a pin is refused when its witness, or a range it rewrites, would exceed this factor times `‖TERM_OF(pinning conjunct)‖` of that pin's own conjunct. `4`. Read BARE from the process-wide defaults — `SIMPLIFY` runs in every phase and has no ctx. Precision, never soundness; neither taint nor flush attaches |
| `pin_width_max` | budget `B` of the WIDTH GUARD on arithmetic pins (§3): an affine pin may rewrite an atom `a` only into one of width `≤ max(|a|, B)`. `10`. Read BARE — `SIMPLIFY` and phase 2 have no ctx. Precision, never soundness; neither taint nor flush attaches |
| `absorb_occ_max` | occurrence limit of the result joins' absorption pass, and of the ∨-join's entailment and shrink (§3): a part occurring in more members than this is no candidate key, a member all of whose parts exceed it stays unabsorbed, an entailment test and a shrink each EXAMINE at most this many candidates — per visit and per conjunct —, GUARD SHAPE asks at most this many non-literal parts and walks at most this many live entries of the occurrence list it reads for a conjunct, a changed member queues at most this many through its handles, and a member that leaves or changes queues at most this many whose drop it refused. An index walk counts live entries only. `32`. Read BARE — the joins have no ctx. Precision, never soundness |
| `guard_size_max` | size limit `\|g\|` of a COMPOUND GUARD — an ∧- or ∨-node the result joins, `SIMPLIFY`'s path sweep and `TRY_DECOMPOSE`'s unit census treat as one unit with its `neg(g)` (§3, §6); `GUARD_SPLIT` reads it as the size limit of any non-literal guard part (§3), `FOLD_SMALL_UNITS` as that of a unit (§6), and the ∨-join as that of a conjunct its shrink drops, of a member its handle index files — every prover of its entailment and of its shrink, local or by resolution, is one — and of a part its guard test reads (§3). `32`. Read BARE — the joins and `SIMPLIFY` have no ctx. Precision, never soundness |
| `taint_count` | budget hits so far, GLOBAL, never reset: incremented by every source of taint, read by the memo wrappers, which cache only across an unchanged count (cache scope, below) |
| `split_world_max` | the WORLDS `SPLIT_FOREIGN_PARTS` (§5) may look at in one call of `ANTI_PRENEX`; a formula that needs more keeps its units as they are, and so does every formula at 0. `256`. Read BARE, outside every push. In no key: nothing that is stored depends on it |
| `expand_case_max` | THE CASE BUDGET of `EXPAND` (§6): the live cases one outermost finite `EXPAND` may push, the finite `EXPAND`s nested in it included; past it each finite `EXPAND` re-wraps its input, deciding the re-wrap when it is closed. `1024`. Read BARE, so every component of the call reads one value. In no key: a stop that returns its re-wrap undecided is a taint source (cache scope, below) |
| `expand_depth` | CALL STATE: the finite `EXPAND`s open on the current path, raised at entry and restored on every return; a non-finite `EXPAND` leaves it alone. `0` marks the next finite `EXPAND` as an outermost one (§6) |
| `expand_cases` | CALL STATE: the cases pushed under the current outermost finite `EXPAND`, reset to `0` at its entry and counted at each live case over a finite block, before its push (§6) |
| `time_limit` | `ANTI_PRENEX`'s parameter, set through the API, `∞` by default: the one cutoff on a call's total work. A check point past it takes its graceful exit, and the call returns its partly pushed formula with one warning (§3); a solver question posed under it ends by its deadline (§7 `ASK`). Termination does not rest on it (§8). In no key: a check point past it is a taint source, so a computation it cut short writes no entry (cache scope, below) |
| `keep_functional` | decided PER COMPONENT by the caller's callback (`ANTI_PRENEX`'s parameter): emit `∀_X`/`∃_X` symbolically instead of discharging them; in the `push_memo`/`elim_memo` keys (cache scope, below). ONE callback on a NODE, a pure function of it, held as `ctx.kf`: per component it is handed `REWRAP(body, X)` — the `∃` wrap of the whole block, its variables outermost first, over the body as that component's setup finds it: the dualised matrix for a `∀` run, the earlier components' results already in place (§5) — and per chain the canonical chain's term node, prefix and body: every chain present at entry (`RESOLVE_FUNCTIONAL_PLAIN`, §3), and ONCE per chain `DISCHARGE` emits in keep mode (§7), a chain not kept quantified at once. A yes ALLOWS keeping, never forces it: a closed piece of the slid chain folds (§1 transparency), and a settled sub-block with block variables still pending below its levels is quantified at once (§7). It sees each emission as built, never a later merged or rewritten chain. It reads what it needs off the node: a prefix or a variable list alone would not let a policy look at what is quantified. CONTRACT: the callback never changes once set — every call passes the same one. Two components of one block may be answered differently; every key carries its component's flag, and by the contract the flag alone, so the tables stay exact (cache scope, below) |
| `push_memo` | `(REWRAP(φ, X), keep_functional) → formula`, GLOBAL (cache scope, below) — the ordered `X` is carried by the wrap node, so formula and block are one key part. Also the state memo of `EXPAND`: an expansion state IS its formula, and merging is this table firing on canonically assembled children (§6) — the ∨-join's entailment, merge and shrink make an ∨'s assembly depend on its grouping too, which costs such convergences, never soundness |
| `elim_memo` | `(REWRAP(clause, X), keep_functional) → formula`, GLOBAL — the wrap node carries the ordered `X`, as in `push_memo`. The key names everything an elimination reads, so it is exact |
| `cof_memo` | `(term, x) → (f₀, f₁, p, usable, pin)`, GLOBAL. Filled and read by `COF` alone, which `SIMPLIFY`'s equality propagation calls on backed terms (§3) under `(TERM_OF(c), y)` — a free `y` of an `X`-free term, where every other caller asks about a block variable of a BDD-backed term; consumers of `COF`: the phase-4 pin matches — `TRY_WITNESS` in COF mode, the case pin — and `DECOMPOSE_ARMS`'s pin arm, the same test met at a decomposition's atom: pin iff `usable ∧ f₀ ∪ f₁ = 1`, witness `f₁′`, residual `p = 0`, STRICT when `p` folds to `0` (§3, `TRY_WITNESS`); and `FOLD_DECIDED`. Every consumer forms the key itself, `TERM_OF(·)`, before calling `COF`. Pure functions of the key — a chain the term carries is part of it |
| `plain_cof_memo` | `(term, y) → (f₀, f₁, p, usable, pin)`, GLOBAL. The plain regime's pin records: `SIMPLIFY`'s equality propagation in phases 1 to 3 (§3) records its match under `(TERM_OF(c), y)`, the cofactors taken by substitution. The substitution stops at an arithmetic operator or a cast, where no expansion holds (§7, the router): an occurrence below one stays, and the record is not usable. Apart from `cof_memo`: a term with no decision variable is one node in both regimes, and the two recipes record different cofactors — a substitution reaches into a leaf outside arithmetic, a restrict into none. Read BARE — `SIMPLIFY` has no ctx. Pure functions of the key |
| `term_of_memo` | `equation → TERM_OF(equation)` (§3), the ring sum `l + r` as a BDD-backed term, the `¬` stripped from the key — GLOBAL. Not consulted in the plain regime when neither side is BDD-backed: the sum is then one XOR node built directly. Read BARE — `TERM_OF` has no ctx. Pure function of the key |
| `mem_size_memo` | `term → ‖term‖` (§1), GLOBAL. Read by `TRY_WITNESS`'s tie-break, by `SIMPLIFY`'s weak-pin choice under `pin_admission = weak_too` and by its `propagate_growth` bound (§3). Read BARE. Pure function of the key |
| `simplify_term_memo` | `plain term → SIMPLIFY_TERM(term)` (§3), GLOBAL. A backed term is the identity and a constant returns at once, so neither is recorded. Read BARE — `SIMPLIFY_TERM` has no ctx. Pure function of the key |
| `normalize_arith_memo` | `plain term → NORMALIZE_ARITH(FUSE_CONSTANTS(term))` (§3), keyed by the term as written, so a hit skips both; `FUSE_CONSTANTS` on an arithmetic type alone. GLOBAL. Read BARE — `SIMPLIFY_ATOM` has no ctx. Pure function of the key |
| `atoms_memo` | `formula node → the atoms reachable in it through ∧, ∨ and ¬ alone` — units, references and temporal operators are opaque (§4), so a reference's formula argument contributes none — GLOBAL, purely structural. Read by the occurrence guard of `[atm ↦ T/F]` (§10) |
| `shrink_memo` | `(c, d) → bool`: whether `d` EVALUATES TO `T` under `ENV(c)` (§3, the ∨-join's shrink), GLOBAL. Read BARE — the joins have no ctx. Pure function of the key |
| `entail_memo` | `(e, d) → bool`: whether `d` EVALUATES TO `T` under `ENV⁺(e)` (§3, the ∨-join's entailment), GLOBAL. Read BARE — the joins have no ctx. Pure function of the key |
| `solver_memo` | canonical closed query → `sat`/`unsat`/`unknown`, the query's terms in `FINISH_TERMS`' spelling, then `FUSE_CONSTANTS`' (§3), so its keys are canonical. GLOBAL — valid per solver configuration, flushed when it changes (cache scope, below) |
| `qbf_memo` | canonical closed pure-Boolean query → `T`/`F`, written only by the own sweeps of `DECIDE_FINITE` and `DECIDE_FINITE_OPEN`. GLOBAL — entries are mathematical truths, never flushed (cache scope, below) |

Every constant above (`K`, `K′`, the open budget, `K″`, `γ`, the floor,
the propagation factor, the width budget, the occurrence limit and the case
budget) is provisional pending benchmarks.

COMPONENT STATE — `type`, `prio`, the six component knobs and
`keep_functional` — is set at component setup (§5) and
lives for that component alone. PHASE STATE — `order` and the callback `kf` —
is the same for every component of phase 4: the global order (§1), read
again by phase 5's two `SIMPLIFY`s (§3), and the caller's callback. GLOBAL —
`taint_count` and the thirteen tables — outlives the call (cache scope, below).
CALL STATE — `expand_depth` and `expand_cases` — is shared by every
component of the call, since an `EXPAND`'s cases push blocks that set up
components of their own.
The component knobs are read from the process-wide defaults at setup, so a
changed one applies from the next component on; `propagate_growth`,
`pin_width_max` and `absorb_occ_max` belong to `SIMPLIFY`, the pin sites
and the joins, which run in every
phase without a ctx, and are read bare at every use; `expand_case_max` is
read bare too, because its budget spans components.

The two conventions are distinct and cannot be merged: `order` is the global
order over every variable, the innermost block at the bottom, where BDD
quantification consumes it (§1); `prio` ranks one component's variables —
the order inside one quantifier run is free, so the non-arithmetic ones rank
outermost (§5) — and
is read by `EXPAND`'s disjunct key, which expands the disjunct whose latest
variable is outermost first, by `DECOMPOSE_ARMS`, which substitutes the
innermost pinned variable of a pin atom, and by `FOLD_DECIDED`, which probes
on the innermost variable of an atom.

**Cache scope** follows one rule: a table is GLOBAL — outliving the call,
shared across `ANTI_PRENEX` runs, components, and blocks — exactly when its key
names everything its entries depend on. The variable set is explicit: the
ordered `X` of `push_memo`/`elim_memo` fixes the type, every atom's block
subset (`FV(atm) ∩ P = FV(atm) ∩ X`), and the relative prios; `cof_memo`
and `plain_cof_memo` carry their variable; `atoms_memo`, `term_of_memo`,
`mem_size_memo`, `simplify_term_memo`, `normalize_arith_memo`,
`shrink_memo` and `entail_memo` are purely structural;
`solver_memo` and `qbf_memo` involve none. `keep_functional` joins `push_memo`'s and
`elim_memo`'s keys alone — their entries embed `DISCHARGE`'s output, which
the flag switches, with `kf`'s answer on each chain it emits (§7), a pure
function of the chain because the callback never changes once set (§1 ctx
table) — while `cof_memo`'s key is the term as it arrives, a kept chain
included. Every tie-break is the content order (§1), so no entry embeds
construction history — save what the joins read from the facets `neg` and
`closed_join`, which are SET only on the nodes something built, in this
call or an earlier one; an entry may differ by that, never in meaning — and
every BDD is built under the one global order
(§1), so a BDD-valued entry — `push_memo`, `elim_memo`, `cof_memo`, `term_of_memo` — holds
in every call. Eight knobs sit in no key — the solver configuration,
`qbf_node_max`, `qbf_open_node_max`, `solver_turns`, `accept_growth`,
`accept_floor`, `expand_case_max` and the call's `time_limit` — and are
handled three ways.
TAINT: a computation that hit a budget — a
`DECIDE_FINITE` in which the solver and the sweep both gave up,
or a `qbf_open_node_max` sweep that stopped, ONE source per
stopped sweep, so an open query whose one
projection serves both closings counts once — or an `ASK` cut off before
its decision ended (§7), ONE source per cut-off — returns its result (sound,
inv. 3) but writes no `push_memo`/`elim_memo` entry, and taint is
transitive through every result
assembled from it; so no entry embeds budget or counter state, and raising a
budget needs no flush, only recomputation where the budget bound. Taint is
CARRIED BY A COUNTER, never by the result: results are hash-consed nodes,
and the same formula can be built untainted elsewhere, so no mark may sit
on a node. `ctx.taint_count` counts budget hits; each source increments it,
and each memo wrapper reads it before its computation and writes the entry
only if it is unchanged after — transitivity for free, since a hit inside
the computation is a hit inside every enclosing one. FLUSH:
`solver_memo` is valid per solver configuration and is flushed when it
changes; a `push_memo`/`elim_memo` entry that embedded a genuine solver
`unknown` stays sound (inv. 3) yet blind to a stronger solver, so both are
flushed with it. NEITHER for the acceptance pair: its verdict is re-derived
outside every cache (§5) and acts only by re-wrapping a formula that later
keys contain, so a re-tuned γ or floor re-judges the same pushes. NEITHER
for `solver_turns`: both engines are exact, so the list moves which one
answers and when, never the answer. `qbf_memo`
is exempt from every flush: `DECIDE_FINITE` and `DECIDE_FINITE_OPEN` record
there only verdicts their own BDD sweeps produced — mathematical truths —
while verdicts from `DECIDE_FINITE`'s `ASK` live in `solver_memo`
under that table's flush rule. TAINT for the
time limit too: a check point past it takes the graceful exit beside it
(§3) and increments `taint_count` each time, so no `push_memo`/`elim_memo`
entry holds a computation it cut short; `ASK` reads the clock after its
`solver_memo` lookup and records no query it did not pose or whose decision
was cut off, `DECIDE_FINITE`
and `DECIDE_FINITE_OPEN` record nothing they did not sweep, and no other
table's computation reaches a check point. So every entry is a completed
computation's, and apart from
the case budget no cutoff counts work across computations — a hit costs
nothing and changes nothing that follows it, so the tables stay caches (§10)
and a result is the same cold or warm, with or without them, up to the
facets above: `neg` and `closed_join`, read where present, may change a
result's form, never its meaning. TAINT for the
case budget as well: an `EXPAND` that stops on it and returns its re-wrap
undecided increments `taint_count`, so every entry is a computation the
budget never cut short of a verdict; such a computation reads no remaining
budget, so its entry is exact. A stop whose closed re-wrap is decided (§6)
does not taint: a closed formula has one truth value, whatever the budget. The budget alone counts
across computations — the cases of one outermost finite `EXPAND`, nested
pushes included — and a hit inside it costs no case, so a warm run may finish an
expansion the cold run stopped: the two results may differ, both sound
(inv. 3).

---

## 2. Invariants

1. **The push holds no type-specific reasoning and discharges nothing itself.**
   Every identity it uses holds in any BA; the exception is 2a, which *asks*
   the type table (`EX_DISTRIBUTES_OVER_NEGATIVES`) rather than deciding
   anything. Every elimination goes through §7. Atomlessness is asserted in
   exactly two places — that capability and `ELIMINATE_ATOMLESS_CLAUSE`'s
   per-negative split (one `NEGATIVE_CONDITION` conjoined per negative) — and
   they are two uses of **one** theorem (`cor:Multivariate-BFs-over`).
2. **Type homogeneity is derived, not required, and only casts break it.** A
   term carries one BA type, its value's; the one way across is a cast, whose
   operand carries its own. So an atom mentions variables of two types only
   through a cast, and the partition in `PUSH_EX_BLOCK` merges types only
   there: a component is type-homogeneous unless casts join it.
   No procedure assumes one type per component — each reads `types(X)` of the
   block it is handed, or `type` of the atom or term at hand (§1).
   `COLLECT_RUN` does no type test. The partition descends into nested
   binders, so an atom inside a unit connects like any other; a reference
   connects nothing — it may mention variables of several components and
   types, and every elimination
   method freezes it — and a surviving binder is frozen unless its body is
   translatable for the method's engine, in which case the unit is swallowed
   whole into a query (§7), never opened.
3. **A surviving quantifier is sound.** Callers read it as *undecided*, never as
   false. Every graceful exit re-wraps, so a call past its `time_limit`
   returns a formula whose surviving quantifiers are undecided, with a
   warning (§3); no method may answer `F` for "cannot decide".
4. **Negation is at formula level** from phase 1's operator normalisation
   up to the exit's `FUSE_NEGATIONS` — `¬(f = 0)`, never
   `f ≠ 0`, and no fused negated order operator. An ORDER ATOM whose
   order is total on its two sides has ONE spelling: strict `<`, every
   other relation through one `¬` (`a ≤ b` is `¬(b < a)`) — written by
   `NORMALIZE_OPERATORS` (§3). `l = r` and `r = l` are one literal too, in
   the spelling the formula has first (`ONE_ORDER_OF_SIDES`, §3). Equations
   are *not* zero-normalised; `SQUEEZE` — shared by
   `ELIMINATE_ATOMLESS_CLAUSE` and `ELIMINATE_PURE_FINITE_CLAUSE` (§7, shared
   helpers) — is the only other place that rewrites one, apart from
   `SIMPLIFY_ATOM`'s arithmetic spelling
   through `NORMALIZE_ARITH` and its disequation conversion (§3), neither of
   which writes an equation in zero form. In a single-atom type `NEG` writes
   the negation of an equation as its complement literal (§1), the
   conversion's own spelling. Inside `ELIMINATE_FINITE_CLAUSE`,
   `ISOLATE_ARITHMETIC` (§7) rewrites a block variable's atoms too: it
   substitutes into them, turns a ring-linear disequation into a BA one,
   and replaces the variable's order atoms by X-free order atoms in the one
   spelling above.
5. **Case analysis stays inside the formula's own atom vocabulary — no
   manufactured atoms.** Every multiplying step — 2d, the case witness,
   the decomposition, `EXPAND` — distributes members the formula already
   contains or splits on an atom it already contains: the decomposition's
   F-arm conjoins the NEGATION of an atom of ψ — `NEG(a)`, in a single-atom
   type its complement literal (§1) — while `[a ↦ F]` erases every other
   occurrence of every spelling of its key (§1), so the vocabulary never
   grows. The key itself need not occur in ψ: it is another spelling of a
   literal ψ already holds.
   The paper's Boole decomposition is spread over the ladder: a
   pin substitutes out through the witness step (spine level), the case
   witness (all branches of one disjunct), and the decomposition's T-arm
   (a pin atom the census selects, at any depth); the licensed
   decomposition takes the both-signed atom whose worlds span sibling
   conjuncts — both cofactors erase every reachable occurrence, and the
   guard left behind is one-signed, so the census never re-selects its
   atom — and, past the atoms, the guard split takes a compound guard whose
   `neg` the formula already holds too; a constant-false atom folds through
   `FOLD_DECIDED`, a finished variable leaves through scope narrowing's
   settle move, and the rest is decided at the leaves, where the clause
   methods are complete.
6. **Everything the algorithm builds is simplified at the point of
   construction** — an atom by `SIMPLIFY_ATOM`, a cofactor by `SIMPLIFY_TERM`
   (on a backed term a restrict, canonical as built, §3), a formula built by
   substituting into one or conjoining onto one by `SIMPLIFY` — before it is
   recursed into. *Selecting* a subtree needs nothing: a disjunct of
   a simplified disjunction is already simplified, and dropping conjuncts only
   makes a conjunction less contradictory. *Assembling results* needs only their
   top-level interaction: `SIMPLIFIED_OR_JOIN`/`SIMPLIFIED_AND_JOIN` (§3). So the
   push adds no re-simplification pass of its own; its deep `SIMPLIFY`s —
   `EXPAND`'s case merge, where E's and d's material first meet, the
   shared-disjunct factoring, where the residues rᵢ first meet, and the
   case witness's and the decomposition's arm edges,
   where a substitution just rewrote the copy — are construction sites, not
   passes.
   Not cosmetic: expansion multiplies the formula, and every step that avoids
   one — the pin matches, the case pins, the decomposition's pin test,
   `FOLD_DECIDED`, O1–O3 — turns on a *syntactic* test over simplified
   values, so those steps fire exactly as often as the normal form is strong.
7. **Guarded disjunctions are assembled guard-first, and `F` propagates eagerly.**
   A guard is a term comparison; a body is a recursion. No body is built until
   its guard has survived, a guard that folds to `T` makes the later branches
   dead, and a conjunct that folds to `F` decides its clause immediately.
8. **Constant-time work before linear before exponential — the cost ladder is
   strict.** Every dispatch tries its options cheapest class first, and a
   cheaper step's success makes the dearer steps unreachable: a memo hit, a
   syntactic test on hash-consed values, a `T`/`F` fold — constant — before
   one traversal (`SIGN_CENSUS`, `TRY_WITNESS`, the incidence pass) before
   anything that multiplies (an expansion, 2b's cross product,
   a solver call). Sound because every step is one-way (§3): it decides or
   falls through, never approximates. It is why the memo wrappers sit
   outside the workers, the dispatcher tries the fast paths before 2d and
   the expansion, `PUSH_OVER_DISJUNCTION` orders its disjuncts
   smallest-first, `PUSH_OVER_CONJUNCTION` narrows scopes and checks the
   positives' consistency before anything multiplies, a block deletes its
   unate binders before its partition (§5), elimination tries
   witnesses before methods, the push kills binders — pin, case pin — then
   factors a shared disjunct, then decomposes licensed before expanding, and
   `EXPAND` queues cheap members first. A new branch joins the ladder at its
   cost class — never ahead of a cheaper one.

---

## 3. Top level

```
ANTI_PRENEX(φ, keep_functional = (· ↦ false), time_limit = ∞):
                                                  // keep_functional: a
                                                  //   CALLBACK on a NODE, pure:
                                                  //   a block's binder node
                                                  //   (§5) or a canonical
                                                  //   chain's term node (§3,
                                                  //   §7 DISCHARGE)
                                                  //   → bool (§1 ctx table)
 0. φ ← ELIMINATE_OPERATORS(φ)         // report a refusal on the written names
    φ ← CANONICALISE_BINDER_IDS(φ)     // formula binders AND functional-
                                       //   quantifier subscripts: makes every
                                       //   later substitution capture-safe and
                                       //   the canonical query keys (ASK,
                                       //   DECIDE_FINITE) collide across
                                       //   alpha-variants. A part of a formula
                                       //   (a step of a recurrence) has numbers
                                       //   of outer binders free: the ids start
                                       //   above those they would meet
    φ ← IN_INDEPENDENT_PARTS(φ)       // expose packed equations and disequations
    if φ is a closed question:
        return FOLD_CLOSED(φ, WHOLE_OR_ELIMINATE)

ELIMINATE(φ):                          // phases 1–5, same callback and deadline
 1. φ ← RESOLVE_FUNCTIONAL_PLAIN(φ, keep_functional)
                                       // every chain PRESENT in the input,
                                       //   the callback asked (§3); from
                                       //   here on a chain is a kept or a
                                       //   stuck one, and it stays
    φ ← NORMALIZE_OPERATORS(φ)         // first: NEG, the joins and
                                       //   SIMPLIFY_ATOM meet ONE spelling
                                       //   of every literal (inv. 4)
    φ ← ONE_ORDER_OF_SIDES(φ)          // once the quantifiers over functions
                                       //   have left: what they leave are
                                       //   equations as well
    φ ← TO_NNF(φ) ; φ ← SIMPLIFY(φ, ref_args = true)
                                       // ref_args, here and in phase 3:
                                       //   canonical entry state for
                                       //   reference arguments; from here on
                                       //   only substitution dirties one, and
                                       //   it re-simplifies what it touched
                                       //   (§1)
    if φ carries no quantifier:
        return FUSE_NEGATIONS(FUSE_CONSTANTS(DECIDE_LEFTOVERS(φ)))
                                       // neither a formula binder nor a
                                       //   functional quantifier: nothing
                                       //   to push — a SIMPLIFICATION, with
                                       //   no conversion (§4); nothing that
                                       //   holds a free variable is asked
                                       //   for T or F, the questions posed
                                       //   are an owner's ground decision
                                       //   on a constant-only piece, behind
                                       //   a check point (below), and the
                                       //   owner's zero test through which
                                       //   the hooks fold a constant-only
                                       //   atom FUSE_CONSTANTS rebuilds
 2. φ′ ← ELIMINATE_BY_SUBSTITUTION(φ) ; if φ′ ≠ φ: φ ← SIMPLIFY(φ′)
                                       // no witness fired: φ stands as
                                       //   phase 1 simplified it
 3. φ′ ← CALLS_AT_CORNERS(φ)
    if φ′ ≠ φ: φ ← CANONICALISE_BINDER_IDS(φ′)
        φ ← RESOLVE_FUNCTIONAL_PLAIN(φ, keep_functional)
        φ ← TO_NNF(φ) ; φ ← SIMPLIFY(φ, ref_args = true)
                                       // a call over a quantified element,
                                       //   by the values of its function at
                                       //   0 and 1 (§3): no leaf of a type
                                       //   read so holds a block variable.
                                       //   After the witnesses, which go
                                       //   into a call as it is written; the
                                       //   rest is phase 1's, for the chains
                                       //   that were stuck on a call and for
                                       //   the terms that changed
 4. φ ← PROCESS_ALL_BLOCKS(φ, keep_functional)
                                       // the push: binder ids
                                       //   re-canonicalised and one
                                       //   conversion at its start (§4);
                                       //   every equation side backed from
                                       //   here to the spelling
 5. φ ← SIMPLIFY(φ) ; φ ← SIMPLIFY(φ, pin_admission = weak_too)
    φ ← DECIDE_LEFTOVERS(φ)
    φ ← FINISH_TERMS(φ) ; φ ← FUSE_CONSTANTS(φ)
    φ ← FOLD_DEGENERATE_BINDERS(φ)
                                       // SIMPLIFY: the last readers of the
                                       //   backed terms, under the global
                                       //   order, the empty block in
                                       //   scope; the second admits weak
                                       //   pins (§3): on the final result
                                       //   nothing follows a weak pin, so
                                       //   it can only shrink the residual;
                                       //   DECIDE_LEFTOVERS: the units no
                                       //   enclosing block meets and the
                                       //   constant-only pieces (below);
                                       //   FINISH_TERMS: the one spelling
                                       //   (§3); FUSE_CONSTANTS: the
                                       //   complements pushed into the
                                       //   constants and each chain's
                                       //   constants merged (§3)
    φ ← FUSE_NEGATIONS(φ)              // every formula-level ¬ over an atom
                                       //   fused into its negated operator
                                       //   (≠, ≮, …), the spelling callers
                                       //   read; nothing inside the call
                                       //   sees it
    return CANONICALISE_BINDER_IDS(φ)

WHERE A QUANTIFIER IS LEFT, and no limit cut the call short:
    ψ ← the φ returned
    while ψ holds a formula binder, and SPLIT_FOREIGN_PARTS (§5) splits
            TO_NNF(NORMALIZE_OPERATORS(ψ)):
        ψ ← phases 0 to 5 over the split
        if ψ holds no formula binder: return ψ
    return φ                           // the first result: a split that does
                                       //   not end every quantifier counts for
                                       //   nothing
```

**Closed questions.** The input is already typed and widened, over the
carriers of the pack. Check closure before decomposing. Free variables
(including rigid constants), names inside values, time, constraints,
captures, references and applications still awaiting their own elimination
keep the ordinary path. Validate the whole input before a decisive sibling
can end the search.

```
FOLD_CLOSED(q, decide):
    read the leading runs of an NNF view of q with COLLECT_RUN (§4)
    m ← the matrix below them
    if m is neither ∧ nor ∨: return decide(q)
    P ← PARTS(MEMBERS(m), all prefix variables in order)       // §6
    if |P| ≤ 1: return decide(q)
    for each part in P:
        c ← its members joined as in m
        for (kind, X) in the runs, innermost first:
            c ← REWRAP(c, X ∩ FV(c), kind)
        emit c
    visit the emitted questions in stable order, long operations last
    return the same junction of their recursive FOLD_CLOSED results
        stopping at F for ∧ or T for ∨

WHOLE_OR_ELIMINATE(q):
    canonicalise q and find the owner of all its variables and atoms
    try that owner's counted quick decision where offered
    if undecided: r ← ELIMINATE(q)
    if r is residual: try the original q with the full owner decision
    return the truth obtained or r

After a proper split with a residual and no cutoff, the full owner of
the original question still gets its chance.
```

Nonempty domains let either binder pass a sibling free of its variable
across either junction. Transitive grouping gives each used binder exactly
one destination. Each cut reduces the number of members below the prefix.
An undecided member keeps its equivalent residual. A reported error fails
the call. Probe misses and user cutoffs never enter `solver_memo`.
The direct route normalizes the closed question here. A bounded data game
uses the same fold with only its remaining quick questions. Distribution
for a connected region with several owners is separate from independence.

The bit-vector owner counts cvc5 work with `rlimit` on each fresh solver.
For a closed quantified question the quick search gets 2¹⁶ units per
sign. The full search tries the question and its instantiation hint for
four such allowances each, then its negation for forty. Only UNSAT proves
anything in a counted quantified search. On the negation it proves T.
An exhausted allowance leaves the original unrestricted check available.
All attempts share the user's deadline for that owner decision.

Phase order is fixed as given. `NORMALIZE_OPERATORS` runs early in phase 1,
so every later step meets `¬(f = 0)` and, on an arithmetic type, `<` alone
(inv. 4), and every atom is spelled by `SIMPLIFY_ATOM` in that form.

**Without a quantifier.** A formula that carries no quantifier after phase 1
leaves there through `DECIDE_LEFTOVERS`, which meets no unit in it and
decides its constant-only pieces alone, and then `FUSE_CONSTANTS`, whose
rebuilt atoms the construction hooks fold when they are constant-only. The
result is equivalent to the input, in NNF with the complements pushed into
the constants and the constants of each chain merged (`FUSE_CONSTANTS`) and
the negations fused at the exit (`FUSE_NEGATIONS`);
outside a temporal operator every atom and every reference argument is
simplified (inv. 6) and
`SIMPLIFY`'s two passes have run once. Nothing else holds: the form is not
canonical, a second call may simplify further, a BA constant is not
normalised, and a chain `SIMPLIFY` rewrote is not re-joined. The path
reaches no FAIL. Its one check point sits before each ground decision: a
call that finds the limit past there returns its formula with the
timeout's warning, like every other call.

**Time limit.** Once a check point finds `time_limit` past, the call returns
the partly pushed formula, sound as it stands (inv. 3), with one warning
naming the timeout, which tells it from a call that finished. The clock is read
wherever work multiplies — each case `EXPAND` builds, each arm
`DECOMPOSE_ARMS` pushes, each branch the case witness emits — and before each
`ASK`, each sweep of `DECIDE_FINITE` and `DECIDE_FINITE_OPEN`, and each
ground decision of `DECIDE_LEFTOVERS`. A sweep under way reads it too, at
regular intervals of its work. A check
point past the limit marks the call expired and takes the graceful exit
beside it, as does every check point
once the call met a FAIL (below): `EXPAND`,
`DECOMPOSE_ARMS` and the case witness stop multiplying and return their input
re-wrapped (inv. 3); `ASK` and `DECIDE_FINITE` answer `unknown`, and
`DECIDE_FINITE_OPEN` `undecided`, without posing or sweeping; a sweep
under way stops and answers the same;
`DECIDE_LEFTOVERS` poses no ground decision, and its piece stays. The push runs
on, every later check point exiting the same way; phase 5 runs on the
partly pushed formula, and an expired call returns it with the warning; a
call that passes the limit without reaching a check point returns its
result with no warning. A query `ASK` poses ends by the call's deadline or
by the algebra's own bound, whichever comes first, wherever the algebra can
bound its decision; a query cut off at the call's deadline marks the call
expired (§7). A ground decision reads no clock: once posed, the
deadline does not bound it. A query cut off before the call's deadline — its own
bound ran out, or the process deciding it failed — answers `unknown` too but
does not mark the call expired; the call keeps the algebra's message of its
first such cut-off and returns its result with one warning carrying it,
tagged as a timeout (`label::timeout`), beside the timeout's warning when
the call expired as well.
Each exit is a taint source, so nothing it cut short is recorded (§1, cache
scope). Termination does not rest on the limit: without one, every call ends
(§8).

**Nested calls.** A call started while another runs ends by the earlier of
its own deadline and the enclosing call's, so it never outlives the call it
runs inside. It starts with its expired and failed flags lowered and no
cut-off message kept, and when it returns the enclosing call's state is back:
a nested call's expiry does not mark the enclosing call, which is marked by
its own next check point, and a nested call's cut-off warns in its own
result alone.

**FAIL.** A call that met a FAIL (§5, §7) returns an error, never a formula,
even past its limit: a routing bug or an untyped block variable is no verdict,
and it outranks the timeout. It is read with the timeout, once phase 4 ends,
and phase 5 is skipped; it is read again after phase 5's `DECIDE_LEFTOVERS`,
whose sweeps meet the same FAILs as the push's. The error names the first
FAIL's reason.

```
DECIDE_LEFTOVERS(φ):                   // phase 5, and the phase 1 exit
    // The units at φ's formula level have no enclosing block left to close
    // and decide them (§4). The walk passes ∧, ∨, ¬ and the temporal
    // operators and never enters a unit's body, as DECIDE_CLOSED_UNITS'.
    // Only units whose binder's type has the finite row count.
    // A CONSTANT-ONLY PIECE: a node at φ's formula level, outside every
    // unit's body, that holds no variable, no capture, no stream, no
    // reference and no temporal operator, holds a BA constant, and whose BA
    // constants are all of one type whose owner declares a ground decision.
    ctx ← the knobs of the ctx table (§1), no block in scope
    replace each closed unit u by DECIDE_CLOSED_FINITE_UNIT(u, ctx)   // §7
    for each group G of open units:
        // G: the open units among the members of one ∧-node; a unit
        //   anywhere else — the root, under ∨, ¬ or a temporal operator —
        //   is a group of its own. A unit enters only when opaque?(u) fails
        //   against the algebra owning its binder's type and u is PURE
        //   (§7 step 3): no ASK is posed here. G splits by that algebra,
        //   since one sweep reads the types of one.
        q ← ⋀G
        r ← DECIDE_FINITE(q, ctx) if q is closed      // FINITE_QUERY's
            else DECIDE_FINITE_OPEN(q, ctx)           //   closings, X = ∅;
                                                      //   a capture in Z
                                                      //   leaves q undecided
        T ⇒ every unit of G becomes T        // q valid: so is each unit
        F ⇒ the node G sits in becomes F     // q unsatisfiable: the ∧-node,
                                             //   or G's one unit
        else G stays
    for each piece p:
        if a CHECK POINT stops the call: p stays ; next p   // unposed (§3)
        r ← the ground decision on p of the owner of its type
                                     // the owner reads plain terms: in
                                     //   phase 5 p is handed over in
                                     //   FINISH_TERMS' spelling (§3), the
                                     //   one ASK's key starts from (§7)
        T or F ⇒ p becomes r
        else p stays
    return φ                     // the construction hooks fold each T and F
```

**Competing inequations, counted.** A binder over a bitvector type can be left
for one reason alone: two inequations want different values of its variable, and
whether one value serves both depends on how many elements there are.
`COUNT_COMPETING` says that number in the answer. `ANTI_PRENEX` does not call it:
the count is arithmetic, and where the result is quantified again (a fixpoint's
next step, a game's next region) it would send that query from the sweep to the
solver. A caller that hands the result to a user applies it last.

```
COUNT_COMPETING(φ):                    // φ in plain terms, simplified
    for each outermost maximal run ∃X.ψ of φ (a run ∀X.ψ as ¬∃X.¬ψ):
        keep it unless it is open, X is of one type with modular arithmetic of
            width w, ψ holds no binder, and each clause K of DNF(ψ), at most
            8 of them, is f = 0 ∧ ⋀ᵢ ¬(gᵢ = 0) ∧ (literals free of X) with
            pure equations and at most 3 inequations holding X
        replace ∃X.K by
            ∀X f = 0 ∧ (literals free of X) ∧
            ⋁ over the partitions P of the inequations:
                ⋀ over ∅ ≠ J ⊆ P: |⋃_{S ∈ J} C_S| ≥ |J|
        where C_S = ∃X (f′ · ∏_{i ∈ S} gᵢ), the atoms at which one value
            serves every inequation of S
    |u| ≥ 1 is u ≠ 0; |u| ≥ n+1 is |u & (u − 1)| ≥ n, the lowest bit dropped;
    |u| ≥ n is F for n > w
    // Exact where an atom of the algebra takes any value of X, whatever the
    // other atoms take.
    // Two inequations: C₁₂ ≠ 0, or C₁ ≠ 0 ∧ C₂ ≠ 0 ∧ |C₁ ∪ C₂| ≥ 2.
```

A group of several units is a question the push never asked: units sharing a
free variable can be jointly unsatisfiable, each satisfiable alone (§7, step
6 of the router, and `FINITE_TIER2`). Each replacement is an equivalence, so a
unit met in several groups takes any verdict one of them gives. In phase 5
the step sits after the `SIMPLIFY`s, whose propagation can replace a unit's
last free variable, and before `FINISH_TERMS`, while the terms are still
backed; on the phase 1 exit it meets plain terms and no unit. Nothing
simplifies after it but `FUSE_CONSTANTS` (§3), whose rebuilt atoms the
construction hooks fold. The atomless and non-ABA ω-categorical rows pose no
query (§7), so the step leaves their units as they stand. Past the limit the
check points of `DECIDE_FINITE` and `DECIDE_FINITE_OPEN` stop their sweeps
and the one before each ground decision stops it, and the units and pieces
they would decide stay (inv. 3).

```
ELIMINATE_BY_SUBSTITUTION(φ):                        // one global pass
    for every node n of φ, pre-order:
        if n = ∃x.ψ or n = ∀x.ψ:
            ψ* ← TRY_WITNESS_DEEP(n's binder kind, x, ψ)
            if ψ* ≠ ⊥: n ← ψ*
    return φ

TRY_WITNESS(x, ψ, ctx = ⊥) → formula | ⊥:
    // ∃x.(x = t ∧ ψ′(x)) ≡ ψ′(t), any type, when t denotes a value of x's
    // type (below). Returns the witnessed BODY, never a
    // binder — only the caller knows what failure means (x stays in the block
    // in ELIMINATE_BLOCK step 1, its direct caller; phase 2 reaches the same
    // match per spine through TRY_WITNESS_DEEP, with no ctx: nothing is
    // BDD-backed there, so only the spelled match applies). The SPELLED
    // match is spelling-agnostic: x = t | t = x | x + t = 0 | ….
    // On BDD-backed conjuncts — phase 4, ctx present — the match reads COF
    // (§6) on the conjunct's term, TERM_OF(c)
    // — cof_memo's key (§1), which every pin site forms itself: a
    // positive f = 0 PINS x iff usable ∧ f₀ ∪ f₁ = 1, a node test (§3).
    // Boole's expansion f = x′f₀ ∪ xf₁ puts the zeros of f at
    // f₀ ≤ x ≤ f₁′, an interval that f₀ ∪ f₁ = 1 (f₁′ ≤ f₀) collapses
    // to a point:
    //     f = 0   ≡   x = f₀  ∧  p = 0,   p = f₀f₁              — any BA
    // — the pin, and a RESIDUAL free of x. The one-point rule then gives
    // ∃x.(f = 0 ∧ ψ′) = p = 0 ∧ ψ′[x ← w] for ANY w agreeing with f₀
    // wherever p = 0 — any w in [f₁′, f₀]. THE WITNESS IS THE LOWER END
    // f₁′ = f₀·p′ — on a backed f₁ its complemented reference: it
    // carries the residual into every sibling's terms, where p = 0 then
    // folds syntactically; the upper end f₀ = f₁′ ∪ p would carry p as
    // inert bulk into the same terms. The paper's
    // reproductive solution f₀ ∪ x·f₁′ is x-free exactly under this test:
    // it is the case where the absorb arm deletes a binder. A pin is
    // STRICT when p folds to 0 — on a backed p a node test (§3) — that
    // is, f₁′ = f₀: the spelled match, and every atom with f₁ = f₀′.
    // The squeeze hides pins from the strict test: a settled sub-block
    // emits ∀_X f = 0 over ALL its positives
    // (§6, §7), so a pin y = t among them returns as (y + t) ∪ G = 0,
    // cofactors t ∪ G and t′ ∪ G, complementary only where G = 0; the
    // weak test reads it back — witness tG′, residual G = 0.
    // THE WITNESS MUST DENOTE A VALUE OF x's TYPE under every assignment of
    // its free variables, or x = t has no solution to substitute. Every term
    // of a Boolean algebra does; where the variables range over less than
    // the terms denote — qlt's points against its sets, for one — a pin
    // whose witness is no such value is no pin.
    // A witness of constants alone is evaluated for this question as a
    // node test evaluates a leaf of constants (FUSE_CONSTANTS, below);
    // the witness is substituted as it stands.
    // THE PINNING CONJUNCT STAYS, substituted like every sibling: its image
    // f[x ← f₁′] = f₁f₀ ∪ f₁′f₁ IS p = 0, so a strict pin folds it to T
    // and no site emits a residual on its own. Several pins on x: a strict
    // one first, else the smallest witness — the scan holds every COF
    // entry already. The result is SIMPLIFIED here (inv. 6): a formula
    // built by substitution, handed to every caller ready to recurse into.
    if some top-level conjunct of ψ pins x — the spelled match, or, with ctx,
            COF(TERM_OF(c), x, ctx).pin on an
            equation conjunct c — whose witness denotes a value of x's type
            and passes the WIDTH GUARD over ψ (below):
        c ← a strict pin among them, else the pin of smallest ‖f₁′‖
        return SIMPLIFY(ψ with x replaced by c's witness in EVERY conjunct,
                        c included)
    return ⊥

TRY_WITNESS_DEEP(Q, x, Φ) → formula | ⊥:             // phase 2 only
    // A SPINE is a flattened conjunction (Q = ∃) or disjunction (Q = ∀), and
    // ANY OTHER NODE is a one-member spine, so a lone pin or a bare case pin
    // fires like one among siblings; a
    // PIN is a spine member ≡ x = t (∃) or ≡ x ≠ t (∀) — TRY_WITNESS's
    // SPELLED match (nothing is BDD-backed at phase 2, §3), negated for ∀,
    // strict, so the member is dropped. For a spine S reached from Φ's
    // root through ∧, ∨, and
    // binders only:
    //     Qx.Φ  ≡  Φ[S ← (S minus the pin)[x ← t]]
    // under (a) x ∉ FV(t), and t denotes a value of x's type (TRY_WITNESS);
    // (b) CONFINEMENT — every free x of Φ lies inside S;
    // (c) FV(t) meets no variable bound on the path, EXCEPT Q-kind variables
    // bound before the first kind flip, whose binders commute above Qx. The ∀
    // form is the ∃ form under ¬∃x¬, so one argument covers both. The rewrite
    // is LOCAL to S — t never crosses a binder, phase-0 ids keep it
    // capture-safe; only the DELETION of Qx acts at a distance. Rewritten ⇒
    // original is the witness x := t, evaluable above Qx exactly by (c) —
    // counterexamples (∃ form): ∃x∀y.(x = y ∧ …) and ∃x∀y∃z.(x = z ∧ z = y),
    // both F while their rewrites need not be. Original ⇒ rewritten is
    // pointwise: post-TO_NNF, S sits POSITIVE and the pin licenses the
    // substitution inside it. Deep search lives here alone: the push recovers
    // spine-level pins (the witness step, ELIMINATE_BLOCK's pre-steps), but a
    // re-wrapped intermediate block hides a deep pin from phase 4 for good;
    // at ELIMINATE_BLOCK a clause holds no disjunction but a negative tree
    // (§1), which holds no pin, and §4 licenses no conjunct deletion inside
    // a unit.
    D ← ∅ ; flipped ← false ; crossed ← false ; n ← Φ
                                       // D: path-bound vars barred from FV(t)
    loop:
        S ← the members of n if n is a spine, else [n]   // any other node is
                                                         //   a one-member spine
        if some member of S is a pin with x ∉ FV(t) and FV(t) ∩ D = ∅
                that passes the WIDTH GUARD over S (below):
            // (b) holds free of charge: every node the descent visits
            //   contains ALL free occurrences of x
            return Φ with, at n: the pin dropped, x ← t in the members
                // on a one-member spine the join is empty: T for ∃, F for ∀
        if not crossed and some member of S is a CASE PIN for x
                (∨-of-branches for ∃, dualized for ∀; every branch pins x,
                x ∉ FV(tᵢ); ≤ K″ branches — the case_max constant, read
                bare: phase 2 predates any ctx):
            // In Qx's own body only. Below a binder the rewrite would copy
            //   every inner run's material once per branch before phase 4
            //   has pushed any of it; phase 4's case-witness step meets the
            //   same pin at Qx's block, over what the inner runs left. With
            //   no binder crossed, D is empty: the branch CHOICE depends on
            //   nothing bound below Qx
            return Φ with, at n: the spine replaced by
                ⋁ᵢ ((dᵢ minus its pin) ∧ (spine minus the member))[x ← tᵢ]
                // connectives and pin sense in the ∀ form under ¬∃x¬, as
                //   above; the rewrite is local to S, like the plain one; a
                //   bare case pin — n the member itself — carries nothing
        if n is a spine or the other connective (∨ for ∃, ∧ for ∀):
            if x free in ≥ 2 members: return ⊥      // x-free siblings ride
            n ← the one member holding x            //   along outside Qx
        else if n = Q′v.χ:
            crossed ← true
            if Q′ ≠ Q: flipped ← true
            if flipped: D ← D ∪ {v}    // Q-kind vars before the flip commute
            n ← χ                      //   above Qx and stay usable in t
        else: return ⊥                 // atom without a pin, reference,
                                       //   temporal operator: not descended
    // Cost: the descent walks only toward x's occurrences — linear in that
    // cone, one attempt per binder node, keeping the pass one-pass.
```

A CASE PIN for `x` (both phases use the notion): a disjunction `D = ⋁ᵢ dᵢ`
every branch of which has a conjunct pinning `x` with witness `tᵢ`
(`TRY_WITNESS`'s match — spelled at phase 2, COF's at phase 4, read on the
settled term and choosing among several pins of a branch as `TRY_WITNESS`
does), `x ∉ FV(tᵢ)` and each `tᵢ` a value of `x`'s type, with at most `K″`
branches, and every branch's pin passing the WIDTH GUARD (below) over its
own copy `(dᵢ minus its pin) ∧ R`. The match
stays at `D`'s TOP branches deliberately: expanding nested ∧/∨ structure into
deeper cases lets guard disjunctions that merely CONTAIN solving atoms
qualify, and their distribution duplicates without telescoping. A member that
is a unit stays opaque (§4): it is not a disjunction, so it is never a case
pin. Phase 2 matches it dualized inside `TRY_WITNESS_DEEP` above; phase 4
consumes it in the case-witness step (§6's ladder):

```
TRY_CASE_WITNESS(x, ψ, ctx) → (branches, R) | ⊥:      // ψ a conjunction; ∃ form —
    // Guarded assignments —                          //   phase 4 pushes ∃ only
    //   (c ∧ x = t₁) ∨ (¬c ∧ x = t₂) — are the shape a program rule takes
    //   after TO_NNF: Tau builds `c ? a : b` as (c ∧ a) ∨ (¬c ∧ b). The
    //   pins sit under the disjunction where neither
    //   TRY_WITNESS nor a clause can see them. The rewrite distributes and
    //   witnesses:
    //       ∃x.(D ∧ R) = ⋁ᵢ ∃x.(dᵢ ∧ R) = ⋁ᵢ (dᵢ ∧ R)[x ← tᵢ]
    //   — any BA; each branch's pin stays and becomes its residual
    //   (TRY_WITNESS). Distribution is the size trade EXPAND pays member by
    //   member; here every branch deletes the binder, so k substituted
    //   copies of R replace an expansion subtree. All-or-nothing: a branch
    //   without a pin would keep ∃x alive inside its copy — a partial or
    //   nested pin, or a case pin wider than case_max, is left to the
    //   decomposition and EXPAND (§6). tᵢ may mention other block
    //   variables — same-kind binders commute above x. R-side units take
    //   x ← tᵢ by §4's one licensed inside-a-unit rewrite.
    //   This function only MATCHES — no copy is built here: the ladder (§6)
    //   emits the rewrite branch by branch, so a deciding branch is the only
    //   copy ever paid for; phase 2's dualized match rewrites in place
    //   inside TRY_WITNESS_DEEP.
    for each conjunct D = ⋁ᵢ dᵢ of ψ that is a CASE PIN for x (above),
            smallest |D| first:
        return ( [ (dᵢ, tᵢ) : i ], ψ without D )
    return ⊥
    // Cost: one linear scan per x, only on the expansion-bound path.
```

THE STEP GUARD, at every pin site of a bound variable. A binder's variable has
one value in the whole of its scope, but a witness may not: a stream read at a
relative time (`o1[t]`, `o1[t−1]`) names another step below a temporal operator,
which binds the time anew, and a reference stands for a definition that may read
one. A witness holding either rewrites no occurrence of `x` below a temporal
operator, NOR IN THE ARGUMENTS OF A PREDICATE CALL: a call left in the formula
has no definition yet, and `k(y) := G(o₁[t] = y)` given later reads its argument
at every step. `∃x.(x = o₁[t] ∧ k(x))` is not `k(o₁[t])`; the pin is refused and
the binder stays. A function call `h(x) = 0` is no such place, its body being a
term read at the step of the call, and a witness of constants, variables and
reads at fixed steps (`o₁[0]`) goes everywhere. The equality propagation needs no
guard: temporal operators and references are opaque to it.

THE WIDTH GUARD, at every pin site, on an ARITHMETIC pin — one whose witness
`t` holds an arithmetic operator or a cast, inside a leaf included; every
other pin passes it. The witness is AFFINE when every operator in it is
`+`, `−`, `′`, a Boolean operator (`&`, `|`, `^`, `nand`, `nor`, `xnor`) or
a product with a ground factor; `min`, `max`, `/`, `%`, a shift, a cast, a
product of two non-ground factors, a reference or a functional quantifier
makes it non-affine. A ground witness counts as affine. The WIDTH `|a|` of an
atom is `|FV(a)|`, free and bound variables alike: a free variable is
quantified later as often as not, and the conversion pays for every operand.
Substituting `t` for `x` turns each atom `a` it rewrites — every atom that
mentions `x`, inside units included, the pinning conjunct aside — into one of
width at most `|a′| = |(FV(a) ∖ {x}) ∪ FV(t)|`, read off the cached
free-variable sets before anything is built. The rewrite of `a` is ADMITTED
iff

```
    t is affine  and  |a′| ≤ max(|a|, B)      // B = pin_width_max
```

WHY: a pin's substitution eliminates a variable, and every atom that mentions
it takes on the witness's variables. On an unrolled program the state pins
chain step by step — `x₂ = x₁ ⊞ …`, then `x₃ = x₂ ⊞ …` — and each bound
becomes a sum over all earlier steps, a growth no per-substitution size cap
stops, since each step adds a constant. The bound is on the result: an atom
grows to at most `B` variables, and one already wider never grows, so no
chain carries a bound past `B`. A non-affine operator costs the conversion
far more than an operand — a `min` inside a sum over several variables
multiplies its work, and several such atoms multiply each other's — so a
non-affine witness rewrites no atom. A ground witness and an affine
one-variable witness never widen an atom and always pass. Precision, never
soundness.

A pin of a BOUND variable — `TRY_WITNESS`, `TRY_WITNESS_DEEP`, a case pin,
`DECOMPOSE_ARMS`'s pin arm, and `ISOLATE_ARITHMETIC`'s SOLVE over the atoms
its pass names (§7) — passes only if every rewrite is admitted, and
counts as no pin otherwise: its elimination must substitute every
occurrence. A reference is no atom here: its arguments are rewritten
unguarded. Equality propagation, whose pinning conjunct stays, guards per
atom instead and keeps a refused atom as it stands (§3).

```
NORMALIZE_OPERATORS(φ):
    // Formula-level negation, every type. A literal is read with its ¬,
    // wherever it stands: the input need not be in NNF.
    f ≠ 0     ↦  ¬(f = 0)
    ¬(f ≠ 0)  ↦  f = 0

    // No mirrored and no fused negated order operator, every type. A swap
    // holds in any order, and a fused negation is its relation under ¬.
    a ≥ b     ↦  b ≤ a                              // bf_gteq
    a > b     ↦  b < a                              // bf_gt
    a ≰ b     ↦  ¬(a ≤ b)                           // bf_nlteq
    a ≮ b     ↦  ¬(a < b)                           // bf_nlt
    a ≱ b     ↦  ¬(b ≤ a)                           // bf_ngteq
    a ≯ b     ↦  ¬(b < a)                           // bf_ngt

    // ONE SPELLING for an order atom (inv. 4), where the order is TOTAL on
    // a and b. The algebra that owns the type answers this for the two
    // terms; no answer is no. These are total-order laws and fail for any
    // other order — over the powerset of {1,2}, a = {1}, b = {2}: ¬(a ≤ b)
    // holds, b < a does not. Strict < alone remains, the fewest operators,
    // and a relation and its negation become one atom in two signs, which
    // the path sweep and TRY_DECOMPOSE's census pair. A literal is
    // rewritten together with its ¬: ¬(a ≤ b) ↦ b < a.
    a ≤ b     ↦  ¬(b < a)                           // bf_lteq
    a ≰ b     ↦  b < a                              // bf_nlteq
    a ≮ b     ↦  ¬(a < b)                           // bf_nlt
    a ≥ b     ↦  ¬(a < b)                           // bf_gteq
    a > b     ↦  b < a                              // bf_gt
    a ≱ b     ↦  a < b                              // bf_ngteq
    a ≯ b     ↦  ¬(b < a)                           // bf_ngt
    // Postcondition: no ≠ and no mirrored or fused negated operator in any
    // type; where the order is total on the two sides only < remains,
    // under at most one ¬.

ONE_ORDER_OF_SIDES(φ):
    // = is symmetric in every type. The first spelling in φ stays, so an
    // equation that φ has once is returned as it was written.
    r = l     ↦  l = r                              // where φ has l = r before
```

```
TO_NNF(φ):
    // ¬ down to the atoms, at most one per atom (inv. 4). Phase 1 rebuilds
    // the raw input bottom-up in one memoized pass; from then on every
    // node is in NNF already and the only work is NEG, cached on the node
    // as neg(φ) (§1) — written by NEG's entry on first demand; the walk
    // keeps each ¬ψ it rewrites in passing in its own per-node memo, so a
    // later demand for neg(ψ) is one lookup there, never a recomputation.
    ¬ψ ↦ NEG(ψ)      atom ↦ atom      ∧ / ∨ ↦ re-emitted through the joins over
                                       //   the normalised members — phase 1
                                       //   canonicalises the raw input's chains
    Qx.ψ′ / always ψ′ / sometimes ψ′ ↦ rebuilt over the normalised body
    // One walk: a ¬ met on the way down is pushed one level and the walk
    // continues into the result; ¬¬ folds, a binder or a temporal operator
    // under ¬ flips, an equation of a single-atom type under ¬ becomes its
    // complement literal (§1), any other atom or a reference under ¬ keeps
    // its ¬ — never a fused ≠, never a negated order operator (inv. 4).

NEG(ψ) → the NNF of ¬ψ:                      // neg(ψ): computed once per node
    T ↦ F ; F ↦ T ; ¬ψ′ ↦ TO_NNF(ψ′)
    an equation of a single-atom type ↦ its complement literal ā (§1)
                                             // the conversion's spelling of
                                             //   ¬a (§3), so a guard's neg
                                             //   meets its other case
    any other atom, or a reference ↦ its ¬     // as written: no ≠, no negated
                                             //   order operator (inv. 4)
    ∃x.ψ′ ↦ ∀x.NEG(ψ′) ; ∀x.ψ′ ↦ ∃x.NEG(ψ′)  // a unit's quantifiers flip in —
                                             //   and back out on the second
                                             //   negation (§5)
    always ψ′ ↦ sometimes NEG(ψ′) ; sometimes ψ′ ↦ always NEG(ψ′)
                                             // temporal quantifiers dualise
                                             //   like binders; opacity is the
                                             //   PUSH's rule (§4), not TO_NNF's
    ⋀ⱼ mⱼ ↦ SIMPLIFIED_OR_JOIN(NEG(mⱼ) : j)                     // De Morgan
    ⋁ⱼ mⱼ ↦ FACTORED NEGATION, below

    // FACTORED NEGATION. A push result's members share material by
    // construction — EXPAND's cases, the decomposition arms, the case
    // witness's branches differ in a guard or one member and share the
    // rest. Plain De Morgan on ⋁ⱼ(C ∧ restⱼ) gives ⋀ⱼ(¬C ∨ ¬restⱼ): one
    // disjunction per member, each carrying every ¬c — a shape the
    // ENCLOSING block can only expand, member-fold. Pulling the shared
    // conjuncts out first,
    //     ¬⋁ⱼ(C ∧ restⱼ)  =  ⋁_{c∈C} ¬c  ∨  ¬⋁ⱼ restⱼ              — any BA
    // leaves a flat disjunction — one literal per shared conjunct, one
    // negated residue — which the enclosing ∃ distributes over for free
    // (2d's race); the hard shape survives only inside the residue. Always,
    // on the full intersection; the residue is negated by this same
    // recursion (§8). A member equal to C leaves the residue T, and ¬T = F
    // drops out of the join. Only this polarity factors: the dual,
    // ¬⋀ⱼ(D ∨ restⱼ) = ⋀¬d ∧ ¬⋀ restⱼ, would turn De Morgan's disjunction
    // — the shape ∃ distributes over — into a conjunction, the hard shape.
    C ← ⋂ⱼ conjuncts(mⱼ)        // a non-conjunction: its own one-element set
    if C = ∅:
        if the disjunction has two members:           // the if-then-else shape
            r ← GUARD_SPLIT(m₁, m₂)
            if r ≠ ⊥: return r
        return SIMPLIFIED_AND_JOIN(NEG(mⱼ) : j)                     // De Morgan
    rests ← SIMPLIFIED_OR_JOIN(SIMPLIFIED_AND_JOIN(conjuncts(mⱼ) ∖ C) : j)
    return SIMPLIFIED_OR_JOIN(NEG(c) : c ∈ C, NEG(rests))

GUARDS(p, Q) → G | ⊥:                     // GUARD_SPLIT's test on one part
    // p̄ and "takes part": GUARD_SPLIT's comment block below
    if p takes part and conjuncts(p̄) ⊆ Q: return conjuncts(p̄)
    return ⊥

GUARD_OF(m₁, m₂) → (p, P, Q, G) | ⊥:      // GUARD_SPLIT's recognition
    for (P, Q) in [ (conjuncts(m₁), conjuncts(m₂)), (conjuncts(m₂), conjuncts(m₁)) ]:
        for p ∈ P in content order:              // canonical: keys must collide
            if GUARDS(p, Q) = G: return (p, P, Q, G)
    return ⊥

GUARD_SPLIT(m₁, m₂) → the NNF of ¬(m₁ ∨ m₂) | ⊥:
    // Tau builds `c ? a : b` as (c ∧ a) ∨ (¬c ∧ b), and the push keeps that
    // shape: a guard free of the block leaves each case as a conjunct of its
    // result, nested once per conditional. De Morgan turns the pair into
    // (¬c ∨ ¬a) ∧ (c ∨ ¬b), a conjunction of disjunctions the enclosing block
    // can only expand. Negating the branches keeps the guards:
    //     ¬((g ∧ A) ∨ (ḡ ∧ B))  =  (g ∧ ¬A) ∨ (ḡ ∧ ¬B)    for ḡ ≡ ¬g — any BA
    // and the recursion on ¬A and ¬B splits a nested conditional the same way.
    // Conjuncts both branches share reach here as the residue of the
    // factoring above, so the two rules compose.
    // The COMPLEMENT p̄ of a part p: q when p = ¬q as written — an atom under
    // ¬, or a compound still raw in phase 1's walk — else NEG(p). A literal
    // always takes part; any other p — a junction, a binder, a temporal
    // operator, a reference — or the q of a raw ¬q only within
    // guard_size_max (§1), and its NEG is demanded and cached as the path
    // sweep's guard key is.
    // The guard has no fixed position: conjuncts flatten, so a compound
    // guard spreads into the parts of its own branch while its complement is
    // ONE part of the other, hence both directions. C = ∅ keeps p out of Q
    // and conjuncts(p̄) out of P.
    if GUARD_OF(m₁, m₂) = (p, P, Q, G):
        return SIMPLIFIED_OR_JOIN(
            SIMPLIFIED_AND_JOIN(p, NEG(SIMPLIFIED_AND_JOIN(P ∖ {p}))),
            SIMPLIFIED_AND_JOIN(G ∪ { NEG(SIMPLIFIED_AND_JOIN(Q ∖ G)) }))
    return ⊥
    // Cost: one subset test per part against Q's content set, and at most
    // one cached NEG per non-literal part.
```

`TO_NNF`, `SIMPLIFY` (TWO PASSES over an NNF formula, in this order: EQUALITY
PROPAGATION — see below — then the PATH SWEEP: per-path contradiction, unit
elimination and the tautology dual, every literal of a junction applied to its
siblings as ONE simultaneous environment (§10), each literal keyed by its KEY
(§1), so that in a single-atom type `l = r′` holds the opposite of `l = r` —
a strict atom `a < b` it holds TRUE making `b < a`, `a = b` and `b = a` FALSE
too, by asymmetry and irreflexivity, laws of every strict order; a literal
that sets a RANGE (§1), a derived key included, tightens its term's RANGE,
which answers every key on that term an exact match misses (§1 LOOKUP) — a
RANGE that crosses decides the junction as a key held both ways does. Each
bound of a RANGE lives while the key that set it is in force on the path
WITH THE VALUE that set it: under a binder over a variable of its term it
is SUSPENDED with that key (§4), and a key held again inside the binder
sets its own bound, which replaces a suspended one whatever its tightness;
leaving a frame restores the RANGES with the keys. Once a junction's
literals are all applied, a literal STRICTLY looser than its term's RANGE
on its side folds as one its frame already holds — in a conjunction the
weaker bound goes, `c < 2 ∧ c < 5` keeping `c < 2`, in a disjunction the
stronger, `c < 2 ∨ c < 5` keeping `c < 5` — and a tie, `t < 1` beside
`t = 0`, folds nothing — constants
folding through the construction hooks; a COMPOUND GUARD member of a junction (§1,
`guard_size_max`) is a key like a literal — `g` holds its frame's value and
`neg(g)`, demanded and cached, the opposite, each matched as a whole node. Such
a member, a binder unit too, may itself come back rewritten, and what it was
is then no fact for the members its rewriting rests on: so its keys hold in the
LARGER members of its junction only (of two of one size, in the later one). In
`(x = 0 ∧ g) ∨ (g ∧ (x = 1 ∨ (x = 0 ∧ g)))` the first member shortens the second
to `g ∧ x = 1`, and the second, equal to `g`, may then not take the first away.
Neither pass re-spells an atom (inv. 4). Absorption, the ∨-join's entailment,
merge and shrink, and canonical assembly are NOT `SIMPLIFY`'s: they belong to the
result joins at the construction sites; `SIMPLIFY` rewrites in place, and a chain keeps its nesting
minus, or with, its rewritten members. One IMPLICIT parameter, the block `X`
in scope — bound by the caller (orientation, below) — one option,
`pin_admission = strict_only`, the pins equality propagation substitutes,
set to `weak_too` by phase 5's second call alone (below), and one flag,
`ref_args = false`, set by phases 1 and 3, which ESTABLISH invariant 6: with
it every atom goes through `SIMPLIFY_ATOM`, and the traversal also descends
into reference arguments, recursively, running each through `SIMPLIFY_TERM`
— a reference's arguments are always terms, only the reference itself can be
a formula.
Elsewhere only the atoms propagation rewrote are re-simplified, and an argument
is touched only by a pin's substitution, which re-simplifies what it changed
(§1)), `FOLD_DEGENERATE_BINDERS` (drop a binder over a
constant scope or an absent variable — formula binders and functional
quantifiers alike; the term constructor applies the same rules when the
symbolic `∀_Y f`/`∃_Y f` term is formed: a subscript not free in `f` is
dropped, a repeated subscript is kept at its innermost occurrence, each
same-kind run sits in content order outermost first — one node per SET per
kind — an adjoining same-kind run of `f` is merged into it, and a chain
binding every free variable of `f`, plain or BDD-backed, is folded to a term
of constants unless a subscript hides in a leaf — its prefix quantified one
same-kind run at a time, innermost run first, as every mixed prefix is
under the global order (§1)), `NORM_EQUATION(atom, order)`
(`l = r ↦ l + r = 0`, descending through one `¬`), `TERM_OF(atom, order)` (for
an atom `l = r` the term `l + r`, read through one `¬`) and
`REWRAP(φ, X, kind = ∃)` (re-attach the block around `φ`, in `X`'s order —
every graceful exit of invariant 3; the kind defaults to `∃` and the dualised
`∀` form is available, `X` is duplicate-free, and the set is attached as given
— `REWRAP` narrows nothing, every caller narrows for itself) are primitives.
So are the two aggressive normalisers of invariant 6:

- `SIMPLIFY_TERM(t, order = ∅)` — constant folding, complement laws, per-path
  contradiction and the cofactor check; on a backed term the IDENTITY
  (below). Per-path contradiction is `prop:xfx` — `x·f(x) = x·f(1)`,
  `x′·f(x) = x′·f(0)` — so a sub-term under a literal is reduced by
  that literal's assignment; absorption is its literal instance (`x ∪ x·c =
  x`), and a compound one (`ab ∪ ab·c`) stays as written. The COFACTOR CHECK
  is one-level Shannon reduction of the WHOLE term over every free variable
  of `t`. For each `y`, `f₀ = t[y←0]` and `f₁ = t[y←1]`, the substitution
  reaching BOOLEAN POSITIONS only — under `∪ · ′ +` and the functional
  quantifiers, never under an arithmetic operator, a reference or a
  foreign-typed subterm, where no Shannon expansion holds — with `0` and `1`
  folding through the hooks; `f₀ = f₁`, a constant included, makes
  `t ← f₀`. Sound for a variable that also sits inside a reference: the
  reference is an opaque element the expansion is taken around. TWO PHASES, no interplay: the sweep first, then
  the check ONCE over the swept term, one pass over its variables on the
  running term; a cofactor is what the substitution hands back, folded by
  the hooks and simplified no further, and the check's result is emitted as
  it stands. It is what stops nested Boole normal forms from compounding as
  substitutions stack terms inside terms.
- `SIMPLIFY_ATOM(a, order = ∅)` — one recipe in both regimes. `SIMPLIFY_TERM`
  on both sides — on an atom of an arithmetic type the ARITHMETIC SPELLING
  (below) instead, which keys every Boolean atom it meets by
  `SIMPLIFY_TERM` —, the atom rebuilt through the construction hooks, which fold
  an atom of two constants and equal sides. For a (¬)equation the joint ring sum
  `l + r` — `TERM_OF`'s, a BDD operation on backed terms — then goes through
  `SIMPLIFY_TERM` as a DECISION alone: `0` decides `=` as `T`, a
  nonzero constant as `F`, dually for `≠`; anything else leaves the atom as
  its sides stand.
  On backed terms the decision is a NODE TEST on the canonical sum (below).
  A side that is `0` makes the sum the other side, simplified already. In
  the plain regime that skips the decision, a constant there folded by the
  hooks; on backed terms the decision is the node test "every leaf `0`" on
  that side (below), a yes deciding `=` as `T`, a NONZERO answer (below) as
  `F`, and the atom carries the side the test returns. In both regimes a
  negated equation the decision leaves standing then meets the DISEQUATION
  CONVERSION (below).
  Never reshaped but by the arithmetic spelling and the disequation
  conversion, neither of which writes an equation in zero form, and
  `NORM_EQUATION` (`SQUEEZE`) stays the one rewrite of an equation into zero
  form. Outside the arithmetic spelling an order atom is side-wise alone.
  An atom that is none any more is a CONDITION: a program of type `tau` that
  reads uninterpreted constants `<:c>` is `0` or not with their values, and the
  construction hooks put the formula over them that says when in the place of
  `{…} = 0`. A witness or a pin that is such a program makes any atom one.
  The recipe returns the formula in phase 1's spelling, operators normalised
  and `TO_NNF`, with the literal's `¬` inside; `[x ← t]`, whose atoms may
  stand under a `¬` it does not rewrite, brings its whole result back to that
  form when a condition arose. A condition holds no variable, so it is X-free
  wherever it stands.
  NOT idempotent: a
  second call may simplify further, since the check's result is not swept
  again; keys do not drift because an atom is simplified ONCE, at
  construction, and again only when a substitution rewrote it.

The `order` these four carry is the global order (§1) from phase 4 on; the
EMPTY order is the plain regime — phases 1 to 3. From phase 4 on every
variable is a variable of the order, so on a backed term the sweep and the
cofactor check find nothing the reduced BDD has not decided: `SIMPLIFY_TERM`
is the IDENTITY. A leaf is simplified where it is made — inside its term by
phases 1 to 3, by the argument hook after a substitution, by the
constructor for a chain — and never re-spelled after but by a node test
(below), for an arithmetic leaf by the arithmetic spelling (below),
or by the arithmetic isolation (§7), which fuses the BA constants of a
leaf (below); a term holding references is canonical only up to leaf
spelling (below). Where an operation meets two leaves, the library's LEAF
PRODUCT puts the members in content order, drops duplicates and takes a
complement pair to `0`. It evaluates nothing: a product of BA constants
stays a product of its members, and an inverted constant stays inverted.

A NODE TEST asks of a backed term whether every leaf is `0`, or every leaf
is `1`, and every decision on a term is one: `SIMPLIFY_ATOM`'s, on the
canonical sum (`0` decides `=` as `T`; a NONZERO answer, below, as `F`)
or on `s` for `s = 0`, `COF`'s pin and strict tests and
`FOLD_DECIDED`'s probe (§6), and `NEGATIVE_CONDITION`'s O1 (§7). A LEAF OF
CONSTANTS — a leaf whose term holds nothing but BA constants under product
and complement, at any depth of nesting — is EVALUATED by the test that
asks about it: `FUSE_CONSTANTS` on the leaf's term gives one constant. The
evaluated constant answers the test as a constant leaf does; the leaf in
the BDD is not changed, unless the leaf is the whole term and the test
decides it `0` or `1`: the test then hands back that constant as its term.
No leaf is evaluated in order to replace it. Otherwise, in a backed term
only the arithmetic isolation fuses the constants of a leaf: every leaf of
the conjuncts it takes in and installs passes `FUSE_CONSTANTS`, a leaf of
constants so becoming its evaluated constant (§7, arithmetic isolation). A test
is answered at once unless each leaf is the asked constant or COMPOUND — a
product or complement of leaves that is not a leaf of constants — and one
at least is compound: a constant leaf answers it, a leaf of constants read
as its evaluated constant, and a single non-constant reference, chain,
foreign-typed or arithmetic leaf answers "no", as no sweep can change it;
in `bv[8]`, `{3}·{5} = 0` is `F` with no sweep. A test not answered at
once is OPEN, and only then does the path sweep run, on its
compound leaves alone and with no memo: `∃x. x·(r ∪ s) ∪ x′·r′·s′·t = 0`
discharges to `(r ∪ s)·r′·s′·t = 0`, a product the leaf product cannot see,
and the open test sweeps it to `0`, the atom to `T`. A leaf the sweep
changes is WRITTEN BACK: the test returns its term rebuilt over the swept
leaves. A test on a CARRIED term — an atom's `s`, `COF`'s `p`,
`NEGATIVE_CONDITION`'s `g` — hands on the term it returns, a rebuild or a
decided constant, and the caller carries it; one on a DERIVED term — `COF`'s
union, the sum `l + r` of an atom whose sides stay — discards it.
Nodes are immutable and the rebuild is part of the test's result, so no
result depends on history.

The NONZERO question asks whether a backed term is never `0`. A constant
answers it at once, a leaf of constants as the node test evaluates it: `1`
or a nonzero constant leaf yes, `0` no. A term that branches answers yes
when every leaf is a BA constant or a leaf of constants and the MEET of its
leaves, each as reached (under an inverter its complement, a terminal as
itself, a leaf of constants as its evaluated constant), is nonzero: a term
whose leaves are constants ranges over the interval from the meet to the
JOIN of its leaves, so a nonzero meet keeps it off `0` under every
assignment. In `bv[8]`, `x·3 ∪ x′·5 = 0` is `F`, the meet being `1`, and
`x·3 ∪ x′·5 = 4` is `F`: the canonical sum's leaves `3 + 4` and `5 + 4` are
leaves of constants, evaluated `7` and `1`, and their meet `1` is nonzero.
The pass reads each leaf of constants as its evaluated constant and
computes its running meet and join with the algebra's own meet and join.
The test reads the term the node test hands back, in one pass over its nodes,
each once, and stops at the first leaf that is neither a constant nor a
leaf of constants, or once every question it carries is settled: the meet
`0` when NONZERO is asked alone.

**Disequation conversion.** A negated equation `¬(l = r)` of a finite type
(§7, the type table) that the decision leaves standing becomes an equation when its canonical sum `h = l + r` has every leaf a BA
constant or a leaf of constants and the join of those leaves, each as reached, is an ATOM `q` of
the type — a constant with exactly one atom of the algebra below it, as the
owning algebra answers. `h` then ranges over `{0, q}`, so `h ≠ 0` is
`h = q`. The sides stand: a side `0` becomes `q`, otherwise `r` becomes
`r + q`, one BDD operation; in `bv[8]`, `¬(x·4 = 0)` becomes `x·4 = 4`. In a
SINGLE-ATOM TYPE (§1) every term ranges over `{0, 1}`, so there `q = 1`
whatever the leaves, with no pass, and `¬a` becomes the COMPLEMENT LITERAL
`ā` (§1): `¬(0 = r)` becomes `1 = r`, `¬(l = 1)` becomes `l = 0`, and
`¬(l = r)` becomes `l = r′`, one complement edge on a backed `r`. `NEG`
writes the same `ā` (§3), so the two never disagree on a spelling and
neither undoes the other. Otherwise the join rides the decision's
NONZERO pass, which then stops only once the meet is `0` and the join
holds two atoms. An atomless type has no atom, so its disequations stay. An
equation is never turned into a disequation.

In the plain regime the sum `l + r` of a disequation the decision leaves
standing is built as a TEMPORARY BDD under the global comparator; the meet
and the join do not depend on the order. It answers NONZERO, a yes deciding
the disequation as `T`, and then the conversion. It is a test alone and is
never spelled: when neither fires, the BDD is dropped and the atom stays
exactly as the decision left it. A conversion writes its equation plainly,
`r + q` built through the construction hooks — in a single-atom type `ā`
(§1) — and that equation goes through `SIMPLIFY_ATOM` once, as every new
atom does. A single-atom type builds no BDD.

**Arithmetic spelling.** `NORMALIZE_ARITH(t)` is the one spelling of a term
of an arithmetic type (§1, arithmetic form): one bottom-up pass over `t`,
each node once, its form read from its children's finished forms, no
fixpoint loop, memoised in `normalize_arith_memo`. It runs in the plain
regime and never fails. The rebuild goes through the construction hooks,
which fold an arithmetic operator on constant operands; a Boolean operator
— meet, join or ring sum — whose arguments are all BA constants is computed
by `FUSE_CONSTANTS` on that node, and a BA constant's complement
`FUSE_CONSTANTS` takes in on entry (below), so a constant subexpression of
any operator is one constant as it is built; every node it builds — `×`, `⊟`, a
coefficient — has the type of the form it spells. A LONE TERM — a side, an
opaque operator's argument, a term outside an atom — is spelled:
- the form `−m − 1`, `m` a single atom, as `m′`;
- otherwise the monomials with coefficient `≤ 2ⁿ⁻¹` added, in content
  order, then those above subtracted as `⊟ (2ⁿ − c) × m`, in the same
  order, then the constant last — added if `≤ 2ⁿ⁻¹`, else subtracted as
  `2ⁿ − c`, omitted if `0`;
- when no monomial is added, the constant leads instead, as its value in
  `[0, 2ⁿ)`, and every monomial is subtracted after it: in `bv[8]`, `−x` is
  `0 ⊟ x`, `5 − x` is `5 ⊟ x`, `−x − 3` is `253 ⊟ x`;
- a form with no monomial as its constant;
- a monomial as `c × m₁ × … × mₖ`, the coefficient first, `1 ×` omitted.

On an atom of an arithmetic type, `SIMPLIFY_ATOM` spells, every term it
reads first passed through `FUSE_CONSTANTS` (below):

- A (¬)EQUATION `l = r`, in the plain regime.
  PIN: when one side is a lone variable `v` not occurring on the other
  side, `v` goes left and the other side gets the lone-term spelling; with
  two lone variables the smaller in content order goes left — `i ⊞ 1 = o`
  becomes `o = i ⊞ 1`. A cast of a variable is an atom, not a lone
  variable; the truncating assignment of a widened atom, `x = (τ)(…)`, is
  this shape. Otherwise the form `p = AF(l) − AF(r)`, constant `c`:
  SIGN — the first monomial of `p` in content order whose coefficient is
  not `2ⁿ⁻¹` decides: a coefficient `> 2ⁿ⁻¹` makes `p ← −p`; when every
  coefficient is `2ⁿ⁻¹` no choice is left, as VALUATION decides the atom
  unless `c` is `0` or `2ⁿ⁻¹`, each its own negative. VALUATION — with `v`
  the fewest trailing zero bits among the coefficients, a `c` with fewer
  decides the atom, `=` as `F` and `≠` as `T`: `2·x = 1` is `F`; no odd
  scaling. A form with no monomial decides by its constant. TWO SIDES — a
  monomial with coefficient `≤ 2ⁿ⁻¹` goes left with it, one above goes
  right with `2ⁿ − c`, the constant goes right as `−c`; each side then gets
  the lone-term spelling, an empty side is `0`: `x ⊟ y = 3` becomes
  `x = y ⊞ 3`.
- In the backed regime an equation keeps its shape: each arithmetic leaf is
  spelled by `NORMALIZE_ARITH` and the BDD rebuilt over the spelled leaves,
  as an open node test rebuilds over swept ones; a plain side whose BDD
  branches comes back stored; nothing crosses `=`.
- An ORDER ATOM `l < r`, in both regimes — it is plain in every phase (§1).
  Each side alone gets the lone-term spelling; nothing crosses `<`.
  CONSTANT RIGHT: `c < t ↦ ¬(t < c ⊞ 1)`, and with `c = 2ⁿ − 1`, `c < t` is
  `F`. Then, on `t < d` with `d` constant, `t` in its lone-term spelling,
  in this order: REMAINDER RANGE — when AF(t) (§1) is ONE atom `u % c`, `c`
  a nonzero constant, with coefficient 1 and a constant `k`, let
  `h = k ⊞ c ⊟ 1`; when `k ≤ h` (no wrap) `t` lies in `[k, h]`: `t < d` is
  `T` when `h < d` and `F` when `d ≤ k`; and BOUNDARY: `t < 0` is `F`,
  `t < 1` is `t = 0`, `0 < t` is `¬(t = 0)`, `t < 2ⁿ − 1` is
  `¬(t = 2ⁿ − 1)`. Values are `0 … 2ⁿ − 1` and `%` is unsigned (§7), so
  `u % c ≤ c − 1`, and `k ≤ h` keeps `k + (u % c)` in order. REMAINDER
  RANGE runs before BOUNDARY, which would respell `t < 2ⁿ − 1` as an
  equation the range no longer sees; through CONSTANT RIGHT it decides
  `c′ < t` as `¬(t < c′ ⊞ 1)`. The lone-term spelling of such a form is
  `u % c`, `(u % c) ⊞ k` or `(u % c) ⊟ (2ⁿ − k)`, so AF(t) is read off the
  spelled side's top. An equation made here is
  spelled as an equation of its regime (above), as every new atom is: in
  `bv[8]`, `x ⊞ 1 < 1` becomes `x = 255`; in the backed regime its sides are
  first converted to BDDs, as at the push's start (§4). The path sweep and
  the ∨-join's ENVs read BOUNDARY's equations back as the RANGE they came
  from (§1): `t = 0` as `t < 1`, `t = 2ⁿ − 1` as `¬(t < 2ⁿ − 1)`.

Then the decision runs as above.

The remaining primitives are defined by their contracts alone:

- `CANONICALISE_BINDER_IDS(φ)` — renames every binder, formula binders and
  functional-quantifier subscripts alike, to canonical ids BY DEPTH: a
  binder's id is `1 +` the maximum binder depth below it, in one id space
  shared by formula binders and functional quantifiers. Alpha-variants are
  then one node: phase 0's normaliser and the key of `ASK` and
  `DECIDE_FINITE` (§7). It runs at phase 0, again at phase 4's entry (§4),
  before any term is BDD-backed, undoing phase 2's renames apart
  (`[x ← t]`), and at the end. An outer binder's id strictly exceeds every
  id below it — siblings may share one — and that strict decrease is what
  makes `[x ← t]` capture-safe and puts the innermost block at the bottom of
  the global order (§1).
- `RESOLVE_FUNCTIONAL_PLAIN(φ, kf)` — resolves every functional-quantifier
  chain PRESENT in `φ` that the callback `kf` does not keep: the input's own
  chains, at entry (phase 1), under the global order (§1) like every BDD of
  the call. No term of `φ` is BDD-backed.

  The unit of work is the MAXIMAL chain at its top, any mix of `∀`/`∃`,
  found anywhere — under binders, in reference arguments, in chain bodies.
  The chains nested inside its body are resolved first: "innermost first"
  means NESTED, never adjacent binders. Per chain: canonicalise through the
  term constructor (absent subscripts dropped, a repeated one kept
  innermost, same-kind runs in content order, an adjoining run merged, a
  closed plain chain folded), then ask `kf` ONCE, on the canonical chain's
  NODE — prefix outermost first with kinds, the body below it, for the
  callback to read. Kept ⇒ the whole chain stays. Else the body is built as
  a BDD under the global order — phase 0's canonical ids put the subscripts,
  innermost lowest, at its bottom — and handed to THE CHAIN STEP: ONE
  quantification of the body's BDD by the prefix, one same-kind run at a
  time, innermost run first, each run one `bdd_ex`/`bdd_all`. What comes
  back is spelled PLAIN before the pass moves on — phases 1 to 3 are the
  plain regime (§3) — and a chain nothing of which resolved is the node as
  written.

  LEAF HAZARD: a subscript hiding in a leaf — a reference argument, a
  foreign-typed subterm — is reached by no quantification and STAYS. The
  others are taken from the prefix by the STUCK RULE, innermost first: the
  first hidden subscript opens a stuck run of its kind; an outer subscript
  of that kind is still quantified (it commutes into the run) or joins the
  run when hidden; the first subscript of the OTHER kind blocks everything
  outward. The kept prefix, in its order, is re-attached over the quantified
  body through the constructor. A choice of size, not of soundness —
  crossing an alternation by cofactors is legal, and duplicates the stuck
  chain — and a choice per NEST: a stuck chain nested deeper in the body was
  slid below the outer subscripts' levels by the build (§1 transparency),
  where an outer subscript's quantification crosses it.

  After this pass a chain in `φ` is a kept one or a stuck one, and both
  stay: no later step resolves a chain it finds in a leaf. The pass has no
  memo of its own: it runs once, and once more after phase 3 took a call out
  of the leaf that a chain was stuck on, where `kf` is asked again.
- `CALLS_AT_CORNERS(φ)` — phase 3: no quantified element, of a formula binder or
  of a chain, is left in an argument of a function that nobody defined.

  THE FORM. A function `g` of `k` arguments is a Boolean function, so it is the
  table of its values at the CORNERS `c ∈ {0,1}^k`:

      g(t₁, …, t_k) = ⋃_c g(c) · t₁^c₁ ⋯ t_k^c_k

  and the values may be any elements, chosen apart for each corner. A term over
  the arguments and these values is a BDD whose decision variables are the
  arguments' own and whose leaves are the values, and two terms are equal for
  every `g` iff they are equal for all values of these leaves: `g(x)`,
  `g(x ∪ c)`, `g(g(x))` and the same written out by hand are one kind of term.
  Phase 4 finds the variable at a Boolean position, where it has cofactors.

  BY ARGUMENT, not by element. `g(t)` over `n` elements in `t` has two values
  this way and the term `t` once; expanded by the elements it has a value for
  each of the up to `2^n` cofactors of `t`. What doubles the table is an
  ARGUMENT, and a function with more than `max_corner_args` arguments to read
  stays as it is, its variables surviving (inv. 3).

  EVERY CALL. An argument that a quantified element reaches in one call of `g` is
  read in every call of `g` in `φ`, its other arguments in none. The value at an
  argument that holds no element is a value of the same table —
  `g(x ∪ c) = g(1)·x ∪ g(c)·x′`, where `g(c)` is `g(1)·c ∪ g(0)·c′` — and as an
  opaque leaf it would hide that. Two calls that differ in an argument no element
  reaches stay two unknowns, as calls do in a formula without quantifiers.

  WHAT IT ASSUMES. That `g` is Boolean in its arguments. A definition written
  with `&`, `|`, `'`, `^`, `fex` and `fall` is. One that applies an operator to an
  argument need not be, nor one by a recurrence that does not settle: it takes
  its fallback, 0 when none is written, for a letter and not at 0 and 1, where it
  settles. A formula eliminated so and read with such a definition LATER says something
  else than the one with the quantifier. A definition given before is applied
  before this phase, so nothing is assumed of it. The comparison of two values
  with unresolved calls, and a call in a term that stands alone, assume the same.

  WHICH CALLS. A free Boolean function over an algebra with a complement,
  including a bitvector algebra. A call awaiting a definition over a type with
  arithmetic stays a leaf since that definition could be `x + 1`.
  A predicate is not given by its values at the corners and
  stays, and a call in ITS argument is read all the same, though the quantifier
  outside it stays. A call with a `fallback` stays: a recurrence takes it where
  it does not settle, and that is not told by 0 and 1. The application of a free
  variable of type sbf is a call, since replacing a letter is Boolean in what
  replaces it; that of a bound function has left in phase 1. The arguments are
  read inside out, so the inner call of `g(g(x))` is a table before the outer
  one is, and SIMPLIFIED, since the outer table has it twice: `n` calls in each
  other are `2^n` terms unfolded, and a term of a few letters when each is
  simplified before the next.

  A TERM. `fex x g(x)` that stands alone, as in `n fex x g(x)`, does not come
  here: the normalizer asks for the same reading once no definition applies, and
  evaluates the quantifier by its two cofactors.
- `φ[x ← t]` and `φ[atm ↦ T/F]` — capture-aware substitution, each returning
  an untouched subtree by one cached test, `FV` and `atoms_memo` (§10);
  `[x ← t]` descends into units (§4) and re-simplifies what it touches
  (§1), `[atm ↦ T/F]` reaches through ∧, ∨ and ¬ alone — units, references and
  temporal operators are opaque, so a formula argument of a reference is not
  in its vocabulary — and erases every occurrence it reaches of every
  spelling of atm's KEY (§1), each taking the constant its sign gives: the
  spellings are read off φ's `atoms_memo` row in one pass over it, and the
  one rewrite's occurrence test asks for each.

  `[x ← t]` is ONE substitution primitive, shared with the rest of the system.
  It prepares `t` itself: a backed `t` is composed as its own BDD, and
  spelled — in `FINISH_TERMS`' spelling (below) — only on FIRST NEED, when
  the walk reaches a leaf or a reference argument holding `x`, that spelling
  reused for the rest of the call; and when `t` carries a binder — formula
  binder or functional quantifier — the bound variables of `t` are RENAMED
  APART, to fresh ids above the largest id in `φ` and in `t`, the ids
  inside backed terms included, so no binder on any path of `φ` equals a
  subscript inside `t`. Ids are never renumbered there;
  phase 4's entry and phase 5 restore depth-canonical ids. The substitution
  is simultaneous and the key is matched by content; a node is entered only
  if `x` is free in it (one cached `FV` test), so a rebound `x` is left
  alone; a backed term is rewritten leaves first and then by one compose; a
  reference argument is rewritten and re-simplified once per changed
  argument; temporal operators are entered. On a backed term a renamed-apart
  subscript stays inside its chain's leaf, slid already (§1), never a
  decision variable of the term, and the global order places it like any
  variable.
- `COLLECT_RUN(h)` — the maximal same-kind quantifier run from `h`, with its
  matrix (§4).
- `CONNECTED_COMPONENTS(X, body)` — the partition of `X` by conjunct
  connectivity within a type, joined across types by casts, descending into
  nested binders, references connecting nothing (§5); each component in
  `X`'s order.
- `PREPARE_TERMS(φ)` — phase 4's ONE conversion, at its start (§4): both
  sides of every EQUATION of `φ`, wherever it sits — under binders, under
  temporal operators — built as a BDD under the global order (§1),
  everything else in the leaves, every chain kept or stuck at entry SLID to
  its subscripts' levels (§1 transparency); order atoms and reference
  arguments left plain. No binder unit exists yet: units are phase 4's own
  re-wraps. Every ∧/∨ chain comes back in CANONICAL ORDER, re-joined in the
  content order of its converted members as the joins emit it, so a
  whole-node match against a canonical join — a guard's `neg` — holds after
  the conversion — unless the re-join's entailment, merge or shrink removes
  or changes a member, which loses the match: precision only. One memoised
  walk.
- `FINISH_TERMS(φ)` — the call's ONE spelling, at phase 5, after the two
  `SIMPLIFY`s (above): every BDD-backed term of `φ` spelled plain wherever
  it sits — under a binder, a re-wrap's included, under a temporal operator, inside a
  leaf. SHANNON SPELLING per BDD node, `x` its variable:
      x·f₁ ∪ x′·f₀,   or the OR FORM  x ∪ f₀  wherever f₁ = 1  and
      x′ ∪ f₁  wherever f₀ = 1,   else the RING SUM  x + f₀  wherever f₁ = f₀′
  memoised per node, so shared nodes stay shared and the output is linear in
  the BDD; `FUSE_CONSTANTS`, which follows, merges the BA constants.
  An equation side with a free application takes the plain path sweep
  after spelling. Its literals then have the order they get on input,
  where the application has no fixed place after the decision variables.
  No cofactor check follows. Phase 5's two `SIMPLIFY`s are the last
  readers of the backed terms. A SOLVER QUERY is built in the same
  spelling, then passes `FUSE_CONSTANTS` (§7 `ASK`), so `solver_memo` keys
  are canonical.
- `FUSE_CONSTANTS(φ)` — on the plain terms of `φ`, a formula or one term:
  pushes every complement of a term inward and into the BA constants, `{c}′`
  becoming the algebra's own complement of `c`; then, for each CHAIN of one
  Boolean operator — meet, join or ring sum — merges the typed BA constant
  members of one type with that operator, as their algebra computes it.
  An arithmetic operator is no chain. It normalises no constant and decides
  nothing itself: an atom it rebuilds passes the construction hooks, which
  fold an atom of two constants through its owner's zero or one test, as they
  do everywhere. One walk, each node once. Run at the exit without a
  quantifier after `DECIDE_LEFTOVERS`, in phase 5 after `FINISH_TERMS`
  (above), on entry to the arithmetic spelling on the terms it reads
  (above), on the term of a leaf of constants when a test asks about it
  (above), in the arithmetic isolation on every leaf of the conjuncts it
  takes in and installs (§7), and on every query handed to an algebra
  after its `FINISH_TERMS`
  spelling and before its key is taken (§7 `ASK`, `DECIDE_FINITE`,
  `DECIDE_FINITE_OPEN`, the omcat row), so equal queries share one memo
  entry.
- `FUSE_NEGATIONS(φ)` — the codebase's NNF pass `to_nnf`: pushes every `¬` to
  the atoms and fuses a negated atom into its negated operator (`≠`, `≮`, …).
  Run at each exit of the entry, after which nothing inside the call reads the
  result.
- `LEAF_FV(t)` — the free variables the LEAVES of `t` contribute: for a
  BDD-backed term the union over its leaves, for a plain term its whole `FV`.
  The leaf-hazard test (§1) is `LEAF_FV(t) ∩ X ≠ ∅`, read behind `usable`
  (`COF`, §6) and the methods' `opaque?` (§7).
- `SPLIT_ARITHMETIC(clause, L, X)` — `(A, X_A), (B, X_B)`: `A` the impure
  conjuncts — neither PURE RELATIVE TO X nor in the accepted LINEAR set
  `L` — closed under the variables reaching them, to a fixpoint, with `X_A`
  those variables;
  `B` and `X_B` the rest, disjoint (§7, the router).
- `IS_LINEAR_ARITHMETIC(c)` — the router's guard: `c` is a LINEAR conjunct
  (§1) and the cost estimate admits its sweep (§9). Syntactic, one
  memoised walk per node (§7, the router).
- `LINEAR_ARITHMETIC_TO_BA(op, operands)` — the conversion: one LINEAR
  operator as Boolean operations on its operands' bits, the result's bits
  out; `BIT_BLAST` calls it per operator (§7, the finite sweep).
- `METHOD(T)`, `EX_DISTRIBUTES_OVER_NEGATIVES(T)` — the type table, read on
  a set of types `T` (§7).

**The result joins** assemble already-simplified formulas into a disjunction or
conjunction:

```
SIMPLIFIED_OR_JOIN(r₁, …, rₙ):     // INCREMENTAL: a builder fed one operand at
                                   //   a time, answering decided? in between,
                                   //   the n-ary form a loop over it (inv. 7);
                                   //   an empty join is F
    // A SET of top-level disjuncts, taken LEFT TO RIGHT: a deciding member
    // stops later operands from being evaluated — or BUILT — at all.
    inserting r:
        r = T                   →  the join is T
        r = F                   →  skip
        r = ⋁ rⱼ                →  insert each rⱼ       // flatten one level
        r already a member      →  skip                 // O(1), hash-consed (asm. 1)
        r a literal whose complement is a member  →  the join is T   // unit elim
                                // the complement: the literal with its ¬
                                //   toggled, or its complement literal
                                //   (§1) — one node construction, O(1)
        r a literal over an equation of an atomless type (§7) with a
          BDD-backed side, or of a type with a single atom (§3, the
          disequation conversion) in either regime, whose TERM_OF (§3) a
          member's equals — the sum a BDD in both regimes, in the plain
          one built under the global comparator
                                →  signs agree: the member becomes the
                                     content-first (§1) of the two
                                   signs differ: the join is T
        r such a literal of a type with a single atom whose TERM_OF is
          the complement of a member's, the signs agreeing
                                →  the join is T
                                // the rules above on the ring sum: the
                                //   backed regime keeps the sides as they
                                //   stand, and where a single atom is all
                                //   there is the disequation conversion
                                //   spells ¬(l = r) as l = r′, so one
                                //   equation has many spellings; the
                                //   content-first stays whatever the
                                //   insertion order
        r a compound guard (§1) whose CACHED neg(r) is a member, or is an ∨
          all of whose members are members        →  the join is T
                                // unit elim on a guard, g ∨ neg(g); a group
                                //   completed after r is caught at the result
        anything else           →  add r
    result, in this order:
      1. ABSORPTION — one top-level pass (d ∨ (d ∧ e) = d), indexed the way
         SAT subsumption is. A member's PARTS are its members when it is the
         dual connective (here the conjuncts of an ∧-member), else itself.
         An occurrence list part → members; a member's candidates are the
         members of its RAREST part, the test a marking subset test; a part
         in more than absorb_occ_max members is no candidate key, and a
         member all of whose parts exceed it stays unabsorbed (precision,
         never soundness — EXPAND's cases share nearly every part and are
         skipped for free).
      2. ENTAILMENT, MERGE AND SHRINK, only when some member is an ∧, to a
         fixpoint.
         A QUEUE of members, first all of them in the content order (§1).
         A VISIT of e: ENTAILMENT first, then MERGE, then SHRINK on each
         conjunct of e in the content order, every test on the members as
         they then stand. Drops apply ONE AT A TIME: the visit keeps the set
         of e's conjuncts dropped so far, every later test reads e's CURRENT
         parts — its parts minus that set — and the changed e re-enters
         once, at the end of the visit.
         // RESOLUTION's verdict on c reads e's other conjuncts: two drops
         //   that each lean on the other's conjunct are unsound together
         ENTAILMENT: e, of any size, leaves when another member d with
           |d| ≤ guard_size_max EVALUATES TO T under ENV⁺(e). An ENV⁺(e)
           that binds one key both ways, or whose RANGE crosses, means e is
           F: e leaves. No GUARD SHAPE: a whole member leaves, as in
           absorption.
           ENV⁺(e): the KEYs of e's literal conjuncts — a literal member is
             its own one — each with its own sign, the keys the path sweep
             derives from them, and the RANGES (§1) they set.
             // e ∨ d = d when e ⊨ d, any BA; d folding to T under e's
             //   literal conjuncts proves it. Step 1's d ∨ (d ∧ e′) = d is
             //   the case where d's parts are literal conjuncts of e;
             //   absorption through any other part stays step 1's
           entail_memo (§1) holds the verdict of EVALUATES per (e, d).
         MERGE: a member d whose parts are e's but for one literal part —
           l in e, the literal with l's KEY (§1) and the other sign in d:
           both leave, SIMPLIFIED_AND_JOIN of the shared parts enters.
           // (P ∧ l) ∨ (P ∧ ¬l) = P, any BA. The partner is found by a
           //   SIGNATURE — the parts' content hashes summed but l's, with
           //   l's KEY — one lookup per literal part, no list, no cap; a
           //   signature hit is confirmed on the part sets
         SHRINK: a conjunct c of e — c a literal or an ∨ of literals, |c| ≤
           guard_size_max; a member that is no ∧ is its own one conjunct —
           leaves e when a PROVER holds, another member d with |d| ≤
           guard_size_max, and GUARD SHAPE allows it:
             LOCAL — d EVALUATES TO T under ENV(c);
             RESOLUTION — c a literal, and every part of d lies among e's
               current parts but c, save exactly one: a literal l that
               EVALUATES TO T under ENV(c).
           // LOCAL: d ∨ (c ∧ e′) = d ∨ e′ when ¬c ⊨ d, any BA.
           //   RESOLUTION: the same when e′ ∧ ¬c ⊨ d — d's other parts lie
           //   in e′, and ¬c ⊨ l
           ENV(c): the KEYs of c's literals, each with the other sign, the
             keys the path sweep derives from them (§3 SIMPLIFY: a strict
             a < b holding T makes b < a, a = b, b = a F), and the RANGES
             (§1) they set. ONE derivation and one reading of RANGES serve
             the sweep and this step. An ENV(c) that binds one key both
             ways, or whose RANGE crosses, means c is T: c leaves e.
             // ENV(c) reads c ALONE, never e's other conjuncts: those are
             //   e's branch
           EVALUATES, under ENV(c) or ENV⁺(e): bottom-up over d,
             three-valued, building no node (the derived keys aside) — a
             literal takes its KEY's value under the ENV, else the value
             the ENV's RANGE of its term gives its KEY (§1 LOOKUP), or stays
             open; ∧ and ∨ fold; anything else (a binder, a temporal
             operator, a reference) stays open. T only when d's root folds
             to T.
           CANDIDATES, for ENTAILMENT and both provers: the HANDLE INDEX
             handle → members, over the members with |d| ≤ guard_size_max,
             files each literal reached through ∧ and ∨ alone under its
             HANDLE (§1). An ENV's candidates are the members filed under a
             handle it ANSWERS (§1), taken handle by handle in the order the
             ENV binds them — the content order of the literals it reads —
             each list in the content order. A candidate of ENTAILMENT or
             LOCAL holds in each of its conjuncts a handle the ENV answers
             (else d cannot fold to T); a candidate of RESOLUTION has its
             one part outside e's current parts but c a literal whose handle
             ENV(c) answers. At most absorb_occ_max candidates are EXAMINED
             per ENTAILMENT test and per c, one walk serving both provers,
             filter failures counted. A walk erases each dead entry it meets
             — one of a member that left or changed — and counts live
             entries alone.
           GUARD SHAPE: asked of a SHRINK drop only after its prover held.
             A member x ≠ e whose parts outside e's current parts are
             exactly conjuncts(c̄) is asked nothing: x is S ∧ c̄ with S among
             e's parts, FACTORED NEGATION (TO_NNF) strips S from x and e
             alike, and on the residues x is the guard's other half and
             nothing else, the conditional's branch there is T, and
             GUARD_SPLIT(e, x) = c ∧ NEG(e′) is the De Morgan of e′ ∨ x while
             e′ is one member. The drop is refused when, for any other member
             x ≠ e of any size and any group,
               GUARDS(c, conjuncts(x)) ≠ ⊥ — c a part of e that guards x;
               or c ∈ GUARDS(p, conjuncts(e)) for a part p of x — c lies in
                 the complement of a guard of x.
             The parts p asked: those of x reached through ∧ and ∨ alone
             that hold a KEY of c. A LITERAL part needs no NEG: only the
             part c̄ can guard c, so for c a literal the members on step 1's
             occurrence list of c̄ answer for every literal part — each one
             the exception above does not cover refuses — at most
             absorb_occ_max of its live entries walked; past that the drop
             is refused. The NON-LITERAL parts come from an index KEY →
             (member, part) over every member's top-level non-literal parts
             of at most guard_size_max nodes, built when a shrink prover
             first held; past absorb_occ_max of them the drop is refused.
             For c an ∨ of literals, the members x of the first clause —
             those holding all of conjuncts(c̄) — are sought along the
             shortest occurrence list among conjuncts(c̄), at most
             absorb_occ_max of its live entries; past that the drop is
             refused.
             A member the exception covers is asked nothing on any of these
             paths. A refusal is filed under the member x that refused it,
             in an index refuser → refused members.
             // NEG negates a conditional (g ∧ A) ∨ (ḡ ∧ B) branch-wise only
             //   while GUARD_OF finds it among the join's members; a drop
             //   that hides g from it puts NEG back on De Morgan. A refusal
             //   on any part involving c is a superset of what GUARD_OF's
             //   first match would refuse. Asked of every x, not d alone: a
             //   join of three members can lose one later, in an enclosing
             //   join's absorption
             GUARDS demands p̄ as GUARD_SPLIT does — NEG of a non-literal
             part within guard_size_max, cached (§1 neg).
           shrink_memo (§1) holds the verdict of LOCAL's EVALUATES per
             (c, d).
         A member a step changed or built re-enters through the insert rules
         above — it may decide the join (T), be a member already, or
         flatten — and the compound-guard rule of the insert rules runs once
         more on it. Then are queued, in the content order: the member
         itself; every member that EXAMINED its earlier self as a candidate
         (ENTAILMENT, MERGE or SHRINK), filter failures included — a built
         member has no earlier self; and, when it has at most
         guard_size_max nodes, the members already visited with a conjunct
         c whose ENV(c) answers a HANDLE it holds, from an index ENV handle
         → (member, conjunct) filled as the visits compute ENV(c), under
         absorb_occ_max. A member that LEAVES by ENTAILMENT or MERGE, or
         that SHRINK changed, queues the members whose drop it refused,
         from the refuser index, under absorb_occ_max; a drop a cap refused
         has no refuser and is queued by nothing.
         // a member not yet visited needs no re-queue: its visit reads the
         //   members as they then stand
      3. ABSORPTION once more, when step 2 changed a member.
    CLOSED OPERANDS: an ∨-node with the closed_join facet (§1) — an earlier
    SIMPLIFIED_OR_JOIN's result — had steps 1–3 run on its members. Such a
    node that is an operand, or that is met while an ∨ operand is flattened
    into its members, enters with its members as one GROUP, and steps 1–3
    test a pair only when its two members lie in different groups; every
    other member of an operand, a member inserted alone, and a member
    step 2 changed or built, is a group of its own. Steps 1–3 run
    only when the live members span at least two groups. GUARD SHAPE asks
    members of every group. The result gets the closed_join facet.
    // a join flattened into an enclosing one pays for its new pairs only.
    //   Exact while no cap bit and no drop was refused: ABSORPTION,
    //   ENTAILMENT, MERGE and both provers of SHRINK read their two members
    //   alone. A refusal reads third
    //   members, and a pair it refused stays skipped after that member
    //   leaves an enclosing join — precision only, as a cap
    Then ⋁ members EMITTED IN THE CONTENT ORDER (§1): insertion order drives
    evaluation and the short-circuits, but the assembled node is a function
    of the member set and its grouping. Without step 2 that is AC-canonical;
    step 2 is not confluent, so two nestings of one disjunction can build two
    equivalent nodes — memo hits lost (§6), never soundness.

SIMPLIFIED_AND_JOIN — the dual: empty join T, T skipped, F decides, top-level ∧
    flattened, duplicates skipped, literal vs complement member → F, both
    also by TERM_OF on a backed equation of an atomless type or on
    any equation of a type with a single atom, whose complementary sums
    under agreeing signs → F as well, a compound
    guard against its cached neg as a member or an ∧-group of members → F,
    absorption d ∧ (d ∨ e) = d under the same index and limit, members emitted
    in the content order.
    No entailment, no merge, no shrink, no closed groups: those steps are
    the ∨-join's alone, and its assembly stays AC-canonical.
```

The joins READ `neg(r)` and never demand it — save the ∨-join's GUARD SHAPE
test, which asks GUARDS only after a shrink prover held: a guard whose
negation no one has computed takes no part. Negating every small member of
every join costs more than its folds return.

Shallow by design: every operand is already simplified (invariant 6), so only
the members' top-level interaction is new — exactly what the insert rules,
the absorption pass and the ∨-join's entailment, merge and shrink cover.
A member is never descended into — save by the entailment test and the
shrink, which read a member's literal conjuncts or one conjunct c of it,
and evaluate a member of at most guard_size_max nodes, all without
rewriting them — and `SIMPLIFIED_AND_JOIN` does **no equality
propagation** between members:
conjuncts that must interact at term level — every `SIMPLIFY(atm ∧ …)`
construction of §6 — still go through `SIMPLIFY`.

**Equality propagation**, `SIMPLIFY`'s first pass. A conjunct pinning a FREE
variable licenses substituting the pin's witness for that variable in its
sibling conjuncts: the only step that carries an assumption from one conjunct
into another's *terms* (unit elimination is propositional; per-path
contradiction works inside a single term). It is what lets the syntactic tests
fire in cases like `f = xy ∪ x′a`, `x ∈ X`: `f₀ = a` and `f₁ = y` compare
unequal until `y := a` turns `f` into `a`.

- **The pin is `TRY_WITNESS`'s, on `X`-free terms.** A POSITIVE equation
  conjunct `c` — an equation under `¬` pins nothing — that is `X`-free pins
  a free `y` of `f = TERM_OF(c)` iff `usable ∧ f₀ ∪ f₁ = 1` on the cofactors
  `f₀ = SIMPLIFY_TERM(f[y←0])`, `f₁ = SIMPLIFY_TERM(f[y←1])` — in the
  plain regime substitutions that stop at an arithmetic operator or a cast,
  where no expansion holds (§7, the router), so a `y` below one stays and
  the record is not usable; on backed
  terms restricts (§1), the union test a node test (§3) — the record
  memoised under `(f, y)` in `plain_cof_memo`, on backed terms by `COF` in
  `cof_memo` (§1) — a pure function of its key,
  and the same conjunct is matched again at every construction site of a
  push; the witness is `f₁′`, STRICT when `p = f₀f₁` folds to `0` (a node
  test on backed terms) — the spelled shape `y + t = 0`, `y ∉ FV(t)`, is
  exactly the strict case, `t = f₁′` — else
  WEAK, with the residual `p = 0` kept by the conjunct itself.
  In the plain regime the OBVIOUS pin is taken as it stands, before any
  cofactor is formed: when `y` or `y′` is an operand of the ring sum `f`,
  alone, and `y` is free in no other operand, `y` is pinned strictly. Under
  `y` the witness is the sum `t` of the other operands; under `y′` it is
  `t′`, the complement pushed inward — over a sum onto its first operand.
  The cofactors are for the pins a spelling hides. On backed terms the two
  cofactors of such an `f` are one node with and without the complement,
  and the recipe above decides them at once. One match, ONE
  implementation, shared with `TRY_WITNESS` (§3): its spelled mode in the
  plain regime, `COF`'s recipe on backed terms (phases 4 and 5).
- **Only a STRICT pin is admitted** under `pin_admission = strict_only`, the
  default; a weak pin counts as none. WHY: met first in content order, a
  weak pin can block a strict pin on the same variable that would fold the
  conjunction to `F`. Several strict pins in one conjunct: the first the
  scan over `FV(f)` meets. Under `weak_too` — phase 5's second `SIMPLIFY`
  alone (§3) — a conjunct with no strict pin admits its weak pin of
  smallest `‖f₁′‖`, the first scanned on a tie. WHY: on the final result
  nothing follows a weak pin, so it can only shrink the residual. The
  option is `SIMPLIFY`'s alone: `TRY_WITNESS` admits weak pins (§3).
- **Orientation.** If either side pins a block variable, `TRY_WITNESS`
  eliminates that variable instead. A free `y` is propagated only when
  `FV(t) ∩ X = ∅` — substituting into a leaf would hide a block variable
  there (§1 leaf hazard) — which an `X`-free conjunct guarantees.
  "The block in scope" is `SIMPLIFY`'s implicit parameter: calls inside
  `PUSH_BLOCK` or an elimination method bind it to the component's `X`;
  phases 1, 2 and 5 bind it to `∅`, making the guard vacuous.
- **The pinning conjunct stays.** `y` is free, so the conjunct still
  constrains it; only the siblings change. Sound for a weak pin too, under
  `weak_too`: the conjunct keeps `p = 0` in place, and `f₁′ = f₀·p′` agrees
  with `f₀` wherever `p = 0`. Harmless for the squeeze: an X-free positive
  contributes the same term to both cofactors, which can only make
  `f₀ = f₁` more likely.
- **Deep, one pass, chained — two stages at the conjunction.** ONE traversal
  of the conjunction. MATCH first: the `X`-free positive equation conjuncts
  in DEPENDENCY ORDER, each rewritten by the pins admitted so far and then
  tested — a conjunct that is, or thereby BECOMES, a pin JOINS the
  environment for the conjuncts after it, so chained pins propagate within
  the pass, the environment kept idempotent (a new witness rewritten by the
  pins in force, the ranges in force rewritten by the new pin — those of
  the pins whose variable occurs in the conjunction: the range of any other
  pin is never read below it and stands as it is).
  DEPENDENCY ORDER: a candidate one side of which is a lone variable `y`
  not free in the other side DEFINES `y`; with a lone variable on each
  side it defines both. Every candidate READS its free variables, the one
  it defines aside — a candidate between two lone variables reads both. A
  candidate comes after every candidate that defines a variable it reads.
  Content order (§1) decides among the candidates free to come next, and
  among those on a cycle, which no order satisfies. A positive equation
  the stage reads without its being a candidate defines nothing and is
  placed by what it reads.
  WHY: a pin is judged when it joins — by the width guard, by the cap —
  against the witnesses as they stand then. Met after what it reads, a
  witness is as resolved as it will get, a constant where the chain is
  constant, and no range in force has to be rewritten for it. The chaining
  stays for what the order cannot settle: a pin that shows only once its
  conjunct is rewritten, and a cycle. Then REWRITE
  every conjunct under the environment the match ended with: the equations
  at the conjunction — a pinning one by BACK SUBSTITUTION: in the form it
  was matched in, under the pins admitted AFTER its own — and the rest as
  the traversal meets them. The example above folds whichever conjunct sorts
  first.
  WHY this keeps the conjunction's meaning: the match solves the pinning
  conjuncts into a triangle. A matched form holds no variable pinned before
  it, and the final range of a later pin holds no pinned variable, so the
  conjunct keeps the variable it pins; and every pin used is what its own
  conjunct says IN THE RESULT. Neither of two other rules will do. Its own
  entry merely removed from the final environment: a later admission can
  fold that pin into another's range, and the conjunct, as it was written,
  would meet its own equation and fold to `T`. An environment derived again
  without it: the other conjuncts, read as they were written, may pin what
  they no longer pin once this one has rewritten them. In
  `a = b c ∧ d = c ^ a` the second alone gives `c ↦ d ^ a`, and
  `a = b (d ^ a) ∧ d = c ^ b c` leaves `a` free. Not a fixpoint: nothing is
  re-matched after the rewrite, and a pin that only surfaces once the sweep
  has folded something waits for the next construction site that
  `SIMPLIFY`s it. The substitution descends through a
  sibling's whole ∧/∨ structure — a disjunctive sibling's members included —
  and INTO binder units (§4), a pin suspended under a binder over its variable
  or over a variable of its witness; temporal operators are opaque to both
  passes, as they are to `[atm ↦ T/F]`; a reference never matches — it is
  no equation — but a pin's substitution reaches its arguments like any
  other occurrence and re-simplifies an argument it changed, once (§1);
  under `ref_args` every argument goes through `SIMPLIFY_TERM`, changed or
  not. Each atom the pass rewrites is re-emitted through
  `SIMPLIFY_ATOM`. A case inherits `D`'s members already specialised at
  ψ's construction. The rewrite enlarges terms, never a formula count: §8's
  measure holds across every pin, a CHAINED one included.
- **Every witness is CAPPED.** A witness on its own is smaller than the
  equation it came from; what grows is the CHAINING of ranges. A pin is
  admitted only if its witness, as it joins, stays within
  `propagate_growth · ‖TERM_OF(its pinning conjunct)‖`, and every range it
  rewrites stays within that factor times the `TERM_OF` of that range's
  own pinning conjunct; a pin that would cross the line for one of them is
  refused and the match goes on to the next candidate — precision, never
  soundness (§1 ctx table). Each witness is judged against its own
  conjunct, so the verdict never depends on a pin the conjunct does not
  read.
- **Arithmetic pins are WIDTH-GUARDED** (the width guard, §3). In the
  MATCH stage, a candidate whose rewrite by the pins in force is refused is
  no candidate and stays a plain conjunct, and a new pin whose rewrite of a
  range in force — the entry `y ← r` read as the atom `y = r`, `y`
  occurring in the conjunction — is refused is not admitted, so the
  environment stays idempotent where it is read. In the REWRITE stage
  an atom is rewritten by every entry whose variable it mentions or by none:
  it is admitted iff every arithmetic one among them is affine and
  `|a′| ≤ max(|a|, B)`, `a′` the atom under all of them. A refused atom is
  kept as it stands, the non-arithmetic entries included — sound, since the
  pinning conjuncts stay and constrain their variables.
- **Two constants for one term are COMPARED.** A COMPARISON of two
  different constants `k` and `k′` is `SIMPLIFY_ATOM` on the equation
  `k = k′` (above), the one question asked. The MATCH stage meets it in two
  places. A candidate the pins in force rewrite into an equation of two
  different constants is one: `y = k′` under a pin `y ← k`. And a VALUE
  EQUATION is a positive equation conjunct one side of which is a constant
  `k` and the other, `t`, none, in every type — the stage reads every
  such conjunct, `X`-free or not, though only an `X`-free one is a
  candidate for a pin: the conjunction keeps the VALUE of each such `t`,
  the `k` of the first value equation met on it, `t` the term as that
  conjunct holds it under the entries in force. A value holds where a pin
  holds: in its conjunction and in every conjunction below it, suspended
  under a binder over a variable of `t`. A later value equation on the
  same `t` with another constant `k′`, in that conjunction or in one below
  it, is a comparison of the two.
  `F` decides the conjunction the later equation stands in as `F`.
  `T` admits a CONSTANT ENTRY `c₂ ← c₁` there, `c₁` being `0` or `1` when
  one of the two is, else the content-first of the two (§1), and `c₁` is
  the value of `t` there from then on: the REWRITE stage replaces `c₂` by
  `c₁` wherever it stands as a constant in that conjunction, as deep as a
  pin's substitution reaches and never inside another constant, so two
  value equations of one conjunction become one member. On backed terms a
  constant and its complement are one leaf (§1), so the complement follows.
  Left standing, the comparison changes nothing: a rewritten candidate
  stays the equation `k = k′`, two value equations stay as they are, and
  the value in force stays.
  A constant entry states a fact of the algebra, not of the conjunction:
  it is in every environment of its conjunction, the back substitution's
  included, is never suspended under a binder, meets no cap and no width
  guard — it substitutes nothing for a variable
  and replaces a constant by one of its type. WHY the question is asked:
  either answer shrinks the formula — a contradiction, or one spelling
  less of one element.

A heuristic, not a monotone gain: a `t` larger than `y` enlarges terms, and
larger terms compare equal less often.

The BDD is canonical over its decision variables only **up to leaf equality**:
semantically equal but structurally different leaves do not merge. That is the
single source of incompleteness behind every syntactic test in the document —
the pin matches, `FOLD_DECIDED`, O1–O3. All are one-way;
failure falls through to a more general path.

`NORM_EQUATION` rewrites an atom and is called in exactly one place:
`SQUEEZE` step 1, whose squeeze needs zero form. Everywhere
else equations stay as written — as `SIMPLIFY_ATOM` left them at construction,
simplified once there and again only when a substitution rewrote them, so no
key drifts — `TERM_OF` reads a term off an atom
without touching it, and every substitution keyed on an atom uses the atom as
it occurs in the formula.

---

## 4. Phase 4 driver — one post-order pass

```
PROCESS_ALL_BLOCKS(φ, kf):                    // kf: the caller's callback
    φ ← CANONICALISE_BINDER_IDS(φ)            // undoes phase 2's renames
                                              //   apart: every chain's
                                              //   subscripts the lowest
                                              //   levels of its body (§1)
    φ ← PREPARE_TERMS(φ)                      // the ONE conversion (§3)
    memo ← ∅                                  // node → formula, whole pass;
                                              //   exact because kf is a pure
                                              //   function of the block
    return PROCESS_NODE(φ, kf, memo)          // terms still backed: the one
                                              //   spelling follows phase 5's
                                              //   two SIMPLIFYs (§3)

PROCESS_NODE(n, kf, memo):                    // 2k: every quantifier, exactly once
    if memo[n] exists: return memo[n]         // asm. 1: a shared subtree is
                                              //   processed once, not once per site
    if n is a quantifier:
        blk ← COLLECT_RUN(n)
        blk.matrix ← PROCESS_NODE(blk.matrix, kf, memo)  // post-order: the matrix
        result ← PROCESS_BLOCK(blk, kf)                  //   is final first
    else if n is a formula node:
        result ← n rebuilt with PROCESS_NODE(·, kf, memo) on each child
    else:
        result ← n                            // a term: never descended into
    memo[n] ← result ; return result
```

```
COLLECT_RUN(h) → { kind, vars, matrix }:
    // Walk down from h while the next node is a quantifier; the first non-binder
    // is the matrix, so an intermediate binder is never a head of its own and
    // the run stays maximal. Only same-kind quantifiers commute: a kind change
    // ends the run and starts a new, inner one. No type test — a run may mix BA
    // types; PUSH_EX_BLOCK's partition splits it into components, homogeneous
    // unless casts join them (invariant 2).
```

A binder over a time variable binds no free variable: a time variable is an
offset or the `ctnvar` of a constraint, and `FV` counts neither. Its block
narrows to nothing (§5), so `ex t [t > 3]` comes back without its binder, and a
constraint is an X-free formula to every block.

No fixpoint is needed: a run is always eliminated over a final matrix, and a
binder that survives elimination is final AS A UNIT — its inner structure is
never re-opened, and one left standing at the top of a processed matrix stays
inside that matrix rather than joining the enclosing run. Final is not
untouchable: an outer block pushed down to such a unit hands it whole to §7,
where a method may swallow it into a solver or `DECIDE_FINITE` query and decide
it — so a clause that re-wrapped open is decided the moment enough enclosing
blocks have closed it. Re-running elimination on the unit alone would yield the
same re-wrap; deciding the LARGER query is new information, not re-examination,
and each enclosing block makes exactly one such attempt (§8) — still no
fixpoint. A unit left at the result's formula level, which no enclosing block
meets, gets one more attempt in phase 5 (`DECIDE_LEFTOVERS`, §3). `EXPAND`'s
re-wrap exits (§6) rely on this route for an open re-wrap; a closed one
`EXPAND` decides itself.

A rewrite can close a unit as well: a substitution, or `SIMPLIFY`'s pin
propagation, that replaces the unit's last free variable. The closed unit is a
new query, and no enclosing block meets it any more, so the step that rewrote
it decides it there (`DECIDE_CLOSED_UNITS`, §7); a unit phase 5's `SIMPLIFY`
closes is decided by `DECIDE_LEFTOVERS` (§3).

**What may touch a unit.** Two classes of REWRITE reach inside a unit's
body: substitution of a free variable, and `SIMPLIFY`'s two passes. (Reading is different: a
query-based method, or `DECIDE_CLOSED_UNITS`, swallows a unit wholesale, and its translation — the
solver's, `BIT_BLAST`'s — consumes the body without rewriting it.)
`TRY_WITNESS` — phase 2's deep pass, the elimination pre-steps, and the push's
witness steps — MUST descend: each use consumes the pinning conjunct that
licensed the substitution — dropped at phase 2, substituted into its `x`-free
residual at phase 4 (§3) — so an untouched inner occurrence would
desynchronise from the outer rewrite — and binder-id canonicalisation (§3,
phase 0) makes the descent capture-safe. `SIMPLIFY`
DESCENDS into a unit's body with both passes: a pin, or a key, of an
enclosing conjunction holds throughout that conjunction's scope, so rewriting
or folding its occurrences inside the unit is sound; a pin or key is SUSPENDED
under a binder over its variable, or over a variable of the pin's witness,
and a RANGE's bound (§1) with the key that set it;
the pinning conjunct remains in place (§3). Everything else treats a unit as
an opaque leaf — the census does
not descend, a unit is never a disjunctive conjunct (`EXPAND` reads no members out of one), and settledness
(§6) is judged with units opaque. The one whole-unit rewrite is
§5's dualisation, which flips a unit's quantifiers — temporal ones included
(§3, `NEG`) — in and back out. The one re-push of a unit is §6's
small-unit fold, at a re-wrap: a rewrite may have left the body trivial, so
the earlier re-wrap is no longer what a re-push yields.

---

## 5. One block

```
PROCESS_BLOCK(blk, kf):
    if blk.kind = ∀:                                  // paper step (3), by dualisation
        body ← TO_NNF(¬blk.matrix)                    // NEG builds no ≠ and no
        r    ← PUSH_EX_BLOCK(body, blk.vars, kf)      //   fused order operator
        return TO_NNF(¬r)                             //   (inv. 4), Debug-asserted
    return PUSH_EX_BLOCK(blk.matrix, blk.vars, kf)
```

The two negations flip already-pushed inner quantifiers in and back out; the ∃
machinery treats an inner binder as opaque and transports it — free-variable
substitution is the one operation that reaches inside a unit's body (§4, what
may touch a unit). The outbound negation is where `TO_NNF`'s factoring (§3)
pays: `r` is an OR-join of arms and cases that share material by
construction, and factored negation hands the enclosing block a flat
disjunction instead of a conjunction of one disjunction per member; on a
conditional's two cases `GUARD_SPLIT` keeps the guards in place.

```
PUSH_EX_BLOCK(body, X, kf):
    if some x ∈ X has no type: FAIL               // a caller error: no row of §7's
                                                  //   table takes an untyped x;
                                                  //   read on the whole block,
                                                  //   before the unate deletion
    body ← DELETE_UNATE_BINDERS(body, X)          // first, before the partition
                                                  //   and the callback (below):
                                                  //   a unate variable leaves
                                                  //   by substitution
    // Partition at ENTRY: merge two block variables of ONE TYPE when the
    // atoms of some top-level conjunct of `body` mention both, and two of
    // any types when one atom mentions both — through a cast, the one way
    // two types meet in an atom (inv. 2). An atom inside a nested binder
    // counts: the walk descends through every formula node, units and all.
    // A REFERENCE merges nothing: a block variable inside one is frozen by
    // every method (§7), never resolved, so a reference mentioning two
    // components straddles them harmlessly.
    // WHY CONJUNCTS: ∃P₁P₂(A ∧ B) = ∃P₁A ∧ ∃P₂B only when no conjunct
    // mentions both sets. Two components that share a conjunct but no
    // atom are still exact pushed in turn, but the first push carries the
    // other's variables as free parameters and splits on them world by
    // world, with no ∃ short-circuit. Within a type no conjunct is
    // shared, so same-type components push without interference, may reuse
    // prio ranks 1..|P|, and are TYPE-HOMOGENEOUS unless casts join them
    // (inv. 2), which gives ELIMINATE_BLOCK one type to dispatch on.
    // Connectivity only decays during the push — PUSH_OVER_CONJUNCTION
    // narrows scopes on the way.
    // The same walk marks a block variable ARITHMETIC when some atom
    // mentioning it holds an arithmetic operator or a cast (the width
    // guard's test, §3).
    X ← X ∩ FV(body), keeping X's order           // a variable the body does not
                                                  //   mention binds nothing: no
                                                  //   component is set up for it
    for P in CONNECTED_COMPONENTS(X, body):       // each keeps X's order;
                                                  //   0-based: P[0] outermost
        P ← EXPANSION_ORDER(P, body)              // any order is exact (§1);
                                                  //   this one keeps few
                                                  //   variables open at once
        ctx.order ← the global order              // PHASE state (§1): one
                                                  //   order for every component
        ctx.prio  ← ranks 1..|P|, inner → HIGHER: first P's non-
                    arithmetic variables, then the rest, each in P's
                    order — the non-arithmetic ones rank OUTERMOST, so
                    EXPAND's disjunct key retires them first and the
                    arithmetic meets them fixed
        ctx.kf ← kf                               // asked per emitted chain (§7)
        ctx.keep_functional ← kf(REWRAP(body, X)) // the callback, per component,
                                                  //   on ∃X over the body as it
                                                  //   stands (§1)
        ctx.subsume_max ← K = 32 ; ctx.qbf_node_max ← K′ = 2²⁵
        ctx.qbf_open_node_max ← 2²⁰ ; ctx.case_max ← K″ = 16
        ctx.accept_growth ← γ = 16 ; ctx.accept_floor ← 2²⁰
                                                  // constants (§1, ctx table)
        ctx.push_memo, ctx.elim_memo, ctx.cof_memo, ctx.atoms_memo,
            ctx.solver_memo, ctx.qbf_memo
            ← the global tables                   // cross-run, never reset (§1)
        ctx.taint_count ← the global counter      // likewise (§1, cache scope)
        prev ← body
        body ← PUSH_BLOCK(body, P, ctx)
        if |body| > max(ctx.accept_growth · |prev|, ctx.accept_floor):
            // SIZE ACCEPTANCE (below; inv. 3). The re-wrap takes only the
            //   P-touching conjuncts — ∃P(dep ∧ indep) = ∃P.dep ∧ indep,
            //   PUSH_BLOCK's own strip — so a reject withholds nothing a
            //   later component could still push
            dep  ← ⋀ { c ∈ conjuncts of prev : FV(c) ∩ P ≠ ∅ }
            body ← SIMPLIFIED_AND_JOIN(REWRAP(dep, P ∩ FV(dep)),
                                       the conjuncts of prev not in dep)
        // The component's close does nothing to terms: every chain was
        //   decided at its emission (§7 DISCHARGE), and the spelling waits
        //   for phase 5 (§3)
    return body
```

**Foreign parts.** A finite query reads the finite types of one algebra and no
reference (§7). A unit over a finite block that holds anything else is opaque
to it: it freezes every clause it sits in, and stays, closed or not. A FOREIGN
PART of a unit `U = Q Y.ψ` is a part that no such query reads and that holds no
variable bound in `U`: the members of one ∧ or one ∨ of `ψ` that are so, taken
together, at any depth, below the inner binders too. It has one truth for the
whole of `U`, hence over any BA

    U  ≡  (p ∧ U[p ↦ T]) ∨ (¬p ∧ U[p ↦ F])

and a query reads what is left once no foreign part is.

```
SPLIT_FOREIGN_PARTS(φ):                           // φ: what the phases left (§3)
    if φ holds a reference or a temporal operator: give up
    for each unit U = Q X.ψ of φ, the units below a binder that no query of
            its algebra reads first:
        Y ← the variables of X of one finite algebra ; Z ← the others
        if U holds no foreign part:
            if U is closed and an engine reads it: give up
                                                  // it was asked and has no
                                                  //   answer
            keep it
        if a variable free in φ stands in U outside its foreign parts: give up
                                                  // its questions would stay
                                                  //   open
        replace U by Q Z. ⋁ over the worlds of (E ∧ Q Y.R)
    return φ, every junction above a replaced unit joined again (§3)

the worlds of ψ:
    E ∧ R ← ψ, with E the conjuncts that hold no variable bound in U
    if R holds no foreign part: one world
    p ← the foreign part of R in the most junctions, of several the
        content-first
    the worlds of SIMPLIFY(E ∧ p ∧ R[p ↦ T]) and those of
        SIMPLIFY(E ∧ NEG(p) ∧ R[p ↦ F]) ; one that folds to F is left out
```

It runs outside the push, on what a whole call left with a quantifier in it, and
the phases then run over what it gives (§3). So nothing is done or asked where
the push alone removes every quantifier. Giving up is for the whole formula: a
result is kept only when it holds no quantifier, and one unit that has to stay
makes the rest of the work useless. At most `split_world_max` worlds are looked
at in one call.

**Size acceptance.** One component's push can return a result whose tree
count sits orders beyond its input while the DAG stays small — DETONATION:
cheap to build, ruinous to carry, as the result is raw material for every
later rewrite of this and every enclosing block, and rewrites specialise
shared subtrees apart — a substitution copies per context — so `|·|` bounds
what later passes can be made to touch, where DAG size does not. A
mid-flight tree count far past any threshold can still collapse before the
component closes, and no pre-push feature of the matrix predicts which, so
the test is an acceptance run once on the completed push: both sizes are
§1-cached, the comparison O(1). Rejection discards the result for the
unmodified input re-wrapped over the component (inv. 3), sound because
nothing of the discarded push survives; the P-free conjuncts stay outside
the wrap, and the unit reaches enclosing blocks as an ordinary opaque leaf
(§4), decidable once a query-based method swallows it (§7), or at the top
level by `DECIDE_LEFTOVERS` (§3). Not a taint
event (§1, cache scope): the verdict is a pure function of the completed
pair, and the entries the discarded push wrote remain correct answers to
their own keys.

```
EXPANSION_ORDER(P, body) → P reordered:
    // EXPAND (§6) splits on the disjunctive conjunct whose innermost variable
    // is outermost, so the prio order is the order variables RETIRE in: x
    // settles once every disjunctive conjunct holding it is expanded. The
    // cases multiply by what is touched and not yet settled — the vertex
    // separation of the order in the graph that links two variables of one
    // disjunctive conjunct — as a BDD's width does by its variable order.
    // The declaration order may be arbitrarily bad: a chain of m conjuncts
    // keeps ONE variable open along itself, up to m/2 at random.
    scopes ← { FV(D) ∩ P : D a disjunctive conjunct of body, or of a disjunct
               of body where body is a disjunction }
    if |P| < 3 or fewer than two scopes are non-empty: return P    // no choice
    repeat |P| times, retiring the variable that is least in
        ( arithmetic last,
          the number of retired variables, itself included, still linked to
              one that is not,
          not linked to a retired one last,
          its links to variables that are not retired,
          P's own order )
```

The greedy reads cached free-variable sets once and costs at most `|P|³` flag
tests. The order goes into `P` itself, so a wrap node and every memo key carry
it as they carried the declaration's (§1: the ordered `X` fixes the prios).

```
DELETE_UNATE_BINDERS(body, X):
    // ∃x.φ ≡ φ[x ← 0] when φ is DOWNWARD CLOSED in x — a value satisfying φ
    // drags every smaller one along, so 0 satisfies φ whenever anything
    // does — and ∃x.φ ≡ φ[x ← 1] when φ is UPWARD CLOSED. Valid in any BA:
    // the witness is an end of the order, so no pin is needed — but only an
    // end that is a value of x's type witnesses ∃x, and qlt's 0 and 1, for
    // one, are the order's ends and no points: such an x stays. Closure is
    // read off the literals of the NNF body, in ONE walk:
    //   f is MONOTONE in x when f[x ← 0] ≤ f[x ← 1] (f₀·f₁′ = 0), ANTITONE
    //     when f₁ ≤ f₀.
    //   A literal mentioning x is x-LOW — growing x can only make it false —
    //     when it is l = r with l + r monotone in x, or ¬(l = r) with l + r
    //     antitone; x-HIGH in the mirror cases.
    //   ∧ and ∨ preserve both closures: x-LOW in every literal mentioning x
    //     makes body downward closed in x, x-HIGH in every one upward closed.
    //   Any other literal mentioning x — an order atom, a unit, a reference,
    //     a temporal operator — makes x BINATE, and x stays.
    // The test is THE COFACTOR TEST: in phase 4 every side is BDD-backed,
    //   so for l + r = TERM_OF(literal) it takes
    //   COF(l + r, x)'s restricts f₀, f₁ and asks the node test "zero" of
    //   f₀·f₁′ (monotone) and f₁·f₀′ (antitone), both derived terms whose
    //   sweep is dropped. It is one-way: an unusable record — x hidden in a
    //   leaf — reads binate, and so does a node test that cannot answer.
    // The walk enters ∧ and ∨ only; a subtree whose FV misses X is not
    //   entered.
    L ← { x ∈ X ∩ FV(body) : every literal mentioning x is x-LOW }
    H ← { x ∈ X ∩ FV(body) : every literal mentioning x is x-HIGH }
    E ← { x ← 0 : x ∈ L } ∪ { x ← 1 : x ∈ H ∖ L }, keeping only an x whose end
        is a value of x's type
    if E = ∅: return body
    return SIMPLIFY(body[E])
        // one simultaneous substitution, 0 and 1 of x's own type: a constant
        //   leaves every other variable's polarity as it was, so L ∪ H goes
        //   together; the backed substitution restricts each BDD, and
        //   SIMPLIFY runs in the backed regime with X in scope (inv. 6)
```

**Unate binders.** The deletion is the cheapest binder kill there is — one
walk and one substitution, no pin to find, no case to build — so it runs
first, at block entry (inv. 8). It runs before the partition: a deleted
variable no longer connects the atoms it shared, so the components can only
get smaller. It runs before any component asks the callback, and it is
unconditional: a unate binder leaves even where `kf` would keep functional
quantifiers, since it never reaches the elimination `kf` governs, and the
substituted body is equivalent. A `∀` run arrives dualised (`PROCESS_BLOCK`),
so the one `∃` rule serves both kinds. A binate variable is left exactly as
it was: the test is one-way (§3), it deletes or does nothing.

---

## 6. The push — paper step 2

```
PUSH_BLOCK(φ, X, ctx):                            // memo wrapper
    // KEY CANONICALISATION, two halves of one idea — nothing enters the key
    // that ∃X does not scope:
    X ← X ∩ FV(φ), keeping X's order   // tight downstream quantification. FV
                                       //   includes leaf occurrences (§1)
    if X = ∅: return φ
    if φ = ⋀cᵢ and some cᵢ has FV(cᵢ) ∩ X = ∅:
        // ∃X(indep ∧ dep) = indep ∧ ∃X.dep. What a formula says about FREE
        //   variables never enters the key — expansion cases that differ only
        //   in emitted guard facts converge to ONE state (§6)
        indep ← ⋀ { cᵢ : FV(cᵢ) ∩ X = ∅ }
        return SIMPLIFIED_AND_JOIN(indep, PUSH_BLOCK(⋀ the rest, X, ctx))
    k ← (φ, X, ctx.keep_functional)
                   // the pair (φ, X) IS the wrap node REWRAP(φ, X), which
                   //   carries the ordered X (§1, ctx table).
                   // global: the key names all the entry depends on (§1, cache
                   //   scope), so it suffices across components and runs. No
                   //   in-progress state: every recursion edge strictly
                   //   decreases §8's measure, so no key recurs inside its
                   //   own computation
    if ctx.push_memo[k] exists: return ctx.push_memo[k]
    t ← ctx.taint_count
    r ← PUSH_BLOCK_UNCACHED(φ, X, ctx)
    if ctx.taint_count = t: ctx.push_memo[k] ← r   // no budget hit inside:
                                                   //   a tainted result is
                                                   //   returned, never cached
                                                   //   (§1, cache scope)
    return r

PUSH_BLOCK_UNCACHED(φ, X, ctx):                   // dispatcher
    if φ is not a conjunction:        // a conjunction tries the fast paths in
                                      //   PUSH_OVER_CONJUNCTION, after scope
                                      //   narrowing
        r ← TRY_FAST_PATHS(φ, X, ctx)                 // 2a / 2b
        if r ≠ ⊥: return r
    if φ is a negative tree (§1) and not mixed:
        return ELIMINATE_BLOCK(φ, X, ctx)
                             // one conjunct, taken whole by the leaf (§7);
                             //   where 2a applies it already took the tree
                             //   above. Pushing per member (2d) would hand
                             //   the finite method one unit per non-literal
                             //   member instead of one. A mixed tree takes
                             //   2d: the sweep cannot read it whole
    if φ = ⋁ dᵢ:  return PUSH_OVER_DISJUNCTION(φ, X, ctx)
    if φ = ⋀ cᵢ:  return PUSH_OVER_CONJUNCTION(φ, X, ctx)
    if φ is an atom, a negated atom, or a nested binder:
        return ELIMINATE_BLOCK(φ, X, ctx)
                             // a one-literal (or one-unit) clause. A nested
                             //   binder reaches §7 so a method may swallow the
                             //   unit into a query — once enough blocks close
                             //   it, it must be DECIDED, not wrapped deeper;
                             //   if nothing fires, the method's re-wrap is
                             //   exactly the REWRAP below
    return REWRAP(φ, X)      // reference, temporal operator, or ¬ over one:
                             //   pushed as far as it goes (inv. 3)
```

### 2a / 2b — the two whole-formula fast paths

Both end in small clauses handed to §7 — one atom, or the top-level positives
plus one; neither eliminates anything itself. Both classify per X-touching
leaf — a subtree no `x ∈ X` touches is a constant under `∃X` and stays
neutral.

**2a** distributes `∃X` to each negated atom in one pass, X-free parts riding
along: `∃X.(¬(f=0) ∧ (¬(g=0) ∨ c))` becomes `∃_X f ≠ 0 ∧ (∃_X g ≠ 0 ∨ c)`.
Positive literals at the TOP level ride too: with `p = 0` a conjunct, every
negated leaf takes it along as one clause, `∃X.(p=0 ∧ ¬(g=0))`, under a
single `∀_X p = 0` — so a guard literal left by a decomposition or an
expansion case does not refute the path.
**2b** collapses `⋀(⋁ positives)` by distributing on *terms*, reaching a
one-atom clause without an expansion.

```
SIGN_CENSUS(φ, X, p) → (pos, neg, other, free):
    // One walk over the ∧/∨ structure, classifying per X-touching leaf; p is
    // the number of top-level positive literals the caller tolerates. A
    // maximal X-free subtree — FV(n) ∩ X = ∅, one cached test (§1) — is
    // NEUTRAL: a constant under ∃X, counted once in free, not descended.
    // An X-touching node:
    //     ∧ / ∨                ↦  sum the children's counts
    //     equation PURE RELATIVE TO X (§1)  ↦  pos += 1
    //     ¬ over an equation   ↦  neg += 1
    //     anything else        ↦  other += 1, not descended — an order
    //                             atom, an equation not PURE RELATIVE TO
    //                             X, a unit (§4), a reference, a temporal
    //                             operator, or ¬ over one of these
    //   WHY the impure equation: 2b's squeeze would turn its arithmetic into
    //   the Boolean spelling of l + r = 0, which the router's arithmetic
    //   steps and the solver cannot read as written (§7).
    // EARLY ABORT (inv. 8): the walk stops the moment the counts refute 2a
    // and 2b at once — other > 0, or pos > p together with neg > 0 or
    // free > 0. Per state, uncached (§9).

TRY_FAST_PATHS(φ, X, ctx) → formula | ⊥:
    P ← the top-level conjuncts of φ that are positive PURE equation
        literals (§1)         // ∅ unless φ is a conjunction; X-touching by
                              //   PUSH_OVER_CONJUNCTION's wrapper invariant.
                              //   A positive that is PURE RELATIVE TO X
                              //   but not PURE stays an ordinary
                              //   positive leaf and refutes 2a; one not
                              //   PURE RELATIVE TO X counts in other and
                              //   refutes both paths
    c ← SIGN_CENSUS(φ, X, |P|)                          // above
    if c.other > 0: return ⊥

    if c.pos = |P| and c.neg > 0:                                      // 2a
        // Every positive leaf is one of the top-level literals — a conjunct
        // of EVERY DNF clause. ∃X(A ∧ B) ≡ ∃X A ∧ ∃X B for negated atoms —
        // Cor. 5.1, J₁ = ∅; the capability IS atomlessness (inv. 1). With
        // P, per DNF clause and f the squeeze of P:
        //     ∃X(P ∧ ⋀ᵢNᵢ ∧ C)  =  C ∧ ∀_X f=0 ∧ ⋀ᵢ ∃_X f′gᵢ≠0
        //                       =  C ∧ ⋀ᵢ ∃X(P ∧ Nᵢ)
        // — the clause identity §7 applies (cor:qelim-main), then the tier-1
        // identity per leaf — and the leaf-wise transform refactors back
        // through the ∧/∨ skeleton, c.free unconstrained. The ∀_X f=0 half
        // — one atom per component of P, §7 — is emitted ONCE at the top:
        // an X-free clause needs it, every other clause implies it, and §7
        // discharges it once — the library's memos — however
        // many leaves carry P. WHY: a decomposition's positive arm and
        // EXPAND's cases leave exactly such a top-level literal,
        // which would otherwise refute 2a and force an expansion. The push
        // routes; §7 reasons (inv. 1).
        // THE HORN CASE, any type: when every DNF clause of φ minus P holds
        // at most ONE X-touching literal — CLAUSE_DEGREE, summed over ∧ and
        // maximised over ∨ — there is no conjunction of negatives to
        // distribute over, and the rewrite is ∃ over ∨ alone, atomless or
        // not. Read per clause, so a formula that is Horn in no syntactic
        // sense qualifies when its clauses are.
        if not EX_DISTRIBUTES_OVER_NEGATIVES(types(X)) and
           CLAUSE_DEGREE(φ minus P, X) > 1: return ⊥
        return SIMPLIFIED_AND_JOIN(ELIMINATE_BLOCK(⋀P, X, ctx),
                                   DISTRIBUTE_TO_ATOMS(φ minus P, X, ctx, P))
                              // the wrapper narrows X to the clause (§7), so
                              //   this is the consistency check's key
                              //   (below): one elim_memo entry serves both

    if c.free = 0 and c.neg = 0 and c.pos > 0
            and no type of X is a type of points:                      // 2b
        // f₁=0 ∧ f₂=0 ≡ f₁∪f₂=0 (prop:squeeze-pos) + distributing ∧ over ∨, on
        // TERMS of one value type, any BA. c.free = 0 is required: the
        // term-level squeeze cannot carry a formula-level X-free part
        // through the cross product. A TYPE OF POINTS (an ω-categorical
        // order, §7's omcat row) is no BA: x = y is no x + y = 0 there.
        // What a step only DERIVES holds for points too — they embed into a
        // BA as distinct elements, so an implication between equations
        // carries over: TERM_OF as a key, the joins, SIMPLIFY, FOLD_DECIDED,
        // the pins. A step that claims a value EXISTS does not carry over, a
        // BA having more elements: those go by the type table (§7), the
        // common choice asks for a BA row, and 2b asks here. 2a stays: with
        // one literal a clause it is ∃ over ∨, any type.
        if not ctx.keep_functional and φ is closed, over one single-atom type:
            return ONE_TERM(φ, X) = 0     // T or F, nothing multiplied out;
                                          //   past 2¹⁶ BDD nodes go on below
        if not ctx.keep_functional and some c ∈ {0,1}^X has φ[X ← c] = T
                                          // whatever the other variables are:
            return T                      //   c is a witness. Read off the BDDs
                                          //   as bit patterns, 256 choices at
                                          //   once, all of them up to |X| = 8,
                                          //   before anything multiplies
        S ← PROJECT_POSITIVES(φ, X, ctx) ; if S = ⊥: return ⊥
                                          // [E₁..E_k] with ∃X.φ ≡ ⋁ ∃X.Eⱼ,
                                          //   each Eⱼ one t = 0 per value type
        return SIMPLIFIED_OR_JOIN(ELIMINATE_BLOCK(E, X, ctx) : E ∈ S)
    return ⊥

ONE_TERM(φ, X) → t with ∃X.φ ≡ t = 0:
    // In a SINGLE-ATOM TYPE (§1) every term is 0 or 1, so
    //     f = 0 ∨ g = 0  ≡  f g = 0,      f = 0 ∧ g = 0  ≡  f ∪ g = 0,
    // the second over any BA, the first there alone: every subformula is ONE
    // equation, and its BDD takes the place of a list of unions. ∀ₓ goes in
    // as below, as soon as no conjunct to come holds x. Closed, t is 0 or 1.
    // A block of 23 variables and 40 conjuncts, as a fixpoint over bv[1]
    // streams asks it, stays below 200 nodes where its lists hold thousands.
    // Not for a BA with more elements: x = 0 ∨ y = 0 says more than x y = 0.
    // An open block keeps the lists, whose disjuncts are smaller conditions.

PROJECT_POSITIVES(φ, X, ctx) → [E₁..E_k] | ⊥:
    // φ is an ∧/∨ skeleton of positive equations. Each Eⱼ is a conjunction
    // of one equation t = 0 per value type: ∧ goes over ∨ on terms, and a
    // conjunction squeezes to one union per type, since terms of two types
    // never unite (prop:squeeze-pos), but no cross product is written out.
    // A list of partial unions is a LIVE SET, pruned wherever two lists meet:
    // equal unions once, one whose node test says nonzero dropped (g = 0 is
    // F), and over a Boolean algebra g dropped when another h ≤ g is there:
    // g = 0 implies h = 0, through every later union and ∀ₓ, both monotone.
    // At a top-level ∧ the conjuncts come one after another, in EXPAND's
    // order, and
    //     ∀ₓ(h ∪ g) = ∀ₓh ∪ g                    for x ∉ FV(g)
    // so a variable is quantified as soon as no conjunct to come holds it,
    // and what is left tells fewer choices apart: a chain of m conjuncts of k
    // disjuncts keeps the few choices its one open variable tells apart, not
    // kᵐ. BELOW a disjunction nothing can be quantified, but the pruning is
    // the same; without it a clause set nested one level down multiplies out
    // before anything looks at it (five variables over one bit: 10⁷ unions,
    // of which 2 are not implied by another).
    // h ≤ g is asked of a sample of 0/1 choices first: one where h = 1 and
    // g = 0 answers no with nothing built, which is most pairs of a long list.
    // ⊥ when a list stays longer than 256: not 2b's block, the ladder's other
    // steps take it case by case.
    if φ = φ₁ ∨ … ∨ φₙ:                    // ∃X distributes over ∨
        return the live set of PROJECT_POSITIVES(φᵢ, X, ctx), all i
    if φ is an equation: return its one union
    L ← { 0 }                                            // one union per type
    for C in the conjuncts of φ, by the prio of the innermost variable:
        L ← the live set of { ∀ₓ…(h ∪ E) : h ∈ L, E ∈ UNIONS(C) }, x… the
            variables of X held by C and by no later conjunct, where types(X)
            is a Boolean algebra's and not ctx.keep_functional
                                             // COF's p; an unusable record
                                             //   leaves x to the leaf method
    return L

UNIONS(n) → [g₁..g_k] | ⊥:                   // each junction once
    an equation: its term; ∨: the live set of its members' lists together;
    ∧: the live set of the unions of one element from each member's list,
    taken member by member

DISTRIBUTE_TO_ATOMS(φ, X, ctx, P):
    // Rebuild φ's ∧/∨ skeleton, replacing each X-touching LITERAL l — atom plus
    // its enclosing ¬, if any — by ELIMINATE_BLOCK(⋀P ∧ l, X, ctx): the
    // top-level positives ride into every leaf's clause (2a, above). The ¬
    // goes INSIDE the elimination: replacing the bare atom under a kept ¬
    // would compute ¬(∀_X f = 0), not ∃_X f ≠ 0. X-free subtrees are left
    // verbatim, with no vacuous binder. Nodes are reassembled with the result
    // joins, so a decided literal folds through the skeleton.
```

### 2d — distribute over disjunction

```
PUSH_OVER_DISJUNCTION(⋁dᵢ, X, ctx):
    // A short-circuit race: the disjuncts are independent pushes and the
    // join's members are order-invariant — order changes only the work spent
    // before some disjunct decides T. Smallest first (inv. 8): |d| predicts
    // a disjunct's push cost, and the race is won by reaching a cheap
    // DECIDER — an elimination-cost ranking (clause < 2a-shaped < 2b-shaped
    // < expansion) queues frequent non-deciders ahead of near-certain ones
    // and pays a census per disjunct for a worse order.
    acc ← an empty SIMPLIFIED_OR_JOIN
    for d in stable_sort(dᵢ by |d|):             // cheap disjuncts first, so a T
        insert PUSH_BLOCK(d, X, ctx) into acc    //   short-circuits before anything
        if acc decided T: return T               //   is expanded. The insert is
    return acc's result                          //   the paper's "unit elimination
                                                 //   after each disjunct"
```

### Conjunction — narrow scopes, then dispatch

```
PUSH_OVER_CONJUNCTION(ψ = ⋀cᵢ, X, ctx):
    // Wrapper invariant: every conjunct touches X (PUSH_BLOCK strips the
    // rest), and X ⊆ FV(ψ). A DISJUNCTIVE conjunct is one whose top node is
    // ∨ — NNF (inv. 4), flat ∧-spines, and unit opacity (§4) make top-level
    // kind equal to reachable case structure, so classifying costs one kind
    // test per conjunct.

    // SCOPE NARROWING — one incidence pass, two moves: the push only ever
    // REMOVES connections and disjunct-occurrences, so both conditions are
    // monotone along the walk — narrow here, not only at block entry.
    // SPLIT where variable sets are disjoint: ∃X(ψ₁ ∧ ψ₂) = ∃X₁ψ₁ ∧ ∃X₂ψ₂,
    // Xᵢ = X ∩ FV(ψᵢ) — before the fast paths, so 2b's cross product is
    // paid per part (inv. 8). SETTLE where a variable's scope is final — x
    // in no disjunctive conjunct other than a final negative tree (§1, not
    // mixed), which the leaf takes whole, so no expansion can add x-material:
    // ∃X(A ∧ B) = ∃(X∖Xs)(∃Xs.A ∧ B), A = the conjuncts touching Xs,
    // Xs ∩ FV(B) = ∅ — the overlapping case A(x, y) ∧ B(y) the split cannot
    // reach. Settling is branch-independent work hoisted above the
    // branching — paid once here, not per case at the leaves — and it is
    // what drains expansion states so they merge (§6). A ψ whose ∨-nodes
    // are all final negative trees, or none, is the degenerate case Xs = X,
    // A = ψ: the block is pushed home.
    parts, Xs ← INCIDENCE(the conjuncts, X)
    if |parts| > 1:
        acc ← an empty SIMPLIFIED_AND_JOIN
        for p in parts:
            insert PUSH_BLOCK(⋀p, X ∩ FV(p), ctx) into acc
            if acc decided F: return F        // eager F (inv. 7)
        return acc's result                   // each part settles on re-entry
    if Xs ≠ ∅:
        A ← ⋀ { c ∈ conjuncts of ψ : FV(c) ∩ Xs ≠ ∅ }   // plain conjuncts and
                                                        //   final negative
                                                        //   trees, by
                                                        //   Xs's definition
        r ← ELIMINATE_BLOCK(A, Xs, ctx)     // a SUB-block: an emission over
        if r = F: return F                  //   variables of X ∖ Xs pending
                                            //   below its levels is quantified
                                            //   at once (§7 DISCHARGE)
        if Xs = X: return r                                      // pushed home
        return PUSH_BLOCK(SIMPLIFIED_AND_JOIN(r, the conjuncts of ψ not in A),
                          X ∖ Xs, ctx)

    r ← TRY_FAST_PATHS(ψ, X, ctx)      // 2a / 2b, on the narrowed ψ — the
    if r ≠ ⊥: return r                 //   wrapper stripped X-free conjuncts,
                                       //   so 2b's cross product carries
                                       //   nothing it need not

    // CONSISTENCY — before anything multiplies (inv. 8), ask §7 whether
    // the positive equations alone have a common zero in X: their squeeze,
    // discharged per component as ∀_{X_k} F_k = 0, folds to F exactly when
    // some component's meet of the leaves is a nonzero constant — joint
    // over every positive and every block variable of that component,
    // beyond FOLD_DECIDED's one-atom, one-variable probe.
    // Otherwise such a body is multiplied into cases that each die at
    // their own leaf. Routing, not reasoning (inv. 1): only the verdict F
    // is read — a non-F result is the solvability condition the leaves
    // restate more strongly. PURE positives only — anything else would
    // freeze or reach the solver. Memoized under the clause: paid exactly
    // when the positive set changed.
    P ← the positive PURE equation conjuncts of ψ (§1)
    if P ≠ ∅ and ELIMINATE_BLOCK(⋀P, X, ctx) = F: return F

    // Binder-killing steps, cheapest first (inv. 8); EXPAND, which
    // multiplies, is the floor.
    for x in X:
        ψ* ← TRY_WITNESS(x, ψ, ctx)               // a pin at spine level: one
        if ψ* ≠ ⊥:                                //   scan, no copies. On BDD-
            ψ* ← DECIDE_CLOSED_UNITS(ψ*, ψ, ctx)  //   backed conjuncts the
            return PUSH_BLOCK(ψ*, X ∖ {x}, ctx)   //   match reads COF on the
                                                  //   settled term (§3): pin
                                                  //   iff usable ∧ f₀ ∪ f₁ = 1,
                                                  //   witness f₁′, residual
                                                  //   p = 0 (§1, cof_memo)
    if METHOD(types(X)) is the atomless or the finite row:
        for x in X:                                // a variable nothing
            r ← TRY_COMMON_CHOICE(x, ψ, X, ctx)    //   competes for: no case
            if r ≠ ⊥:
                return PUSH_BLOCK(SIMPLIFY(r), X ∖ {x}, ctx)
    // INWARD: x in ONE ∨-conjunct D of several: ∃x goes to the conjuncts
    // holding it, ∃X(Aₓ ∧ B) = ∃(X∖x)(∃x.Aₓ ∧ B), x ∉ FV(B). D's cases are
    // built once and joined, at most as many as before, and only then meet
    // B's; EXPAND and the case witness would push each of them with a copy
    // of B. The other half of SETTLE, whose x is in no disjunctive conjunct.
    if ψ has two disjunctive conjuncts or more:
        for x in X, innermost first, held by exactly one of them:
            r ← PUSH_BLOCK(⋀ { c ∈ conjuncts of ψ : x ∈ FV(c) }, {x}, ctx)
            if a binder of x came back in r: continue      // open, finite type
            return PUSH_BLOCK(SIMPLIFIED_AND_JOIN(r, the other conjuncts),
                              X ∖ {x}, ctx)
    for x in X:                                    // a case witness beats the
        (branches, R) ← TRY_CASE_WITNESS(x, ψ, ctx)   // decomposition (inv. 8):
        if ⊥: continue                                //   every branch deletes
                                                      //   the binder
        // LAZY EMISSION — 2d's race over §3's rewrite without materialising
        //   the whole distribution: one branch at a time is substituted,
        //   SIMPLIFIED (inv. 6) and pushed, smallest first, and a branch
        //   that decides T leaves every later copy unbuilt — the same
        //   laziness the decomposition's arm order buys.
        acc ← an empty SIMPLIFIED_OR_JOIN
        for (dᵢ, tᵢ) in branches, smallest |dᵢ| first:
            bᵢ ← SIMPLIFY((dᵢ ∧ R)[x ← tᵢ])          // dᵢ's pin → its residual
            bᵢ ← DECIDE_CLOSED_UNITS(bᵢ, ψ, ctx)
            insert PUSH_BLOCK(bᵢ, (X ∖ {x}) ∩ FV(bᵢ), ctx) into acc
            if acc decided T: return T
        return acc's result
    f ← FACTOR_SHARED_DISJUNCT(ψ, X)   // below: a disjunct d that k ≥ 2
    if f ≠ ⊥:                          //   ∨-conjuncts share, factored out
        return PUSH_BLOCK(SIMPLIFY(f), X, ctx)       //   so that d is pushed
                                                     //   once; SIMPLIFY by
                                                     //   inv. 6
    r ← TRY_DECOMPOSE(ψ, X, ctx)       // one LICENSED Boole decomposition on
    if r ≠ ⊥: return r                 //   a census atom (§6): separates the
                                       //   worlds EXPAND would multiply
    return EXPAND(ψ, X, ctx)

TRY_COMMON_CHOICE(x, ψ, X, ctx) → formula | ⊥:
    // THE ATOMLESS RULE — squeeze, absorb, distribute — FOR ONE VARIABLE, IN
    // ANY BA, wherever it is exact. f: the union of the top-level equations
    // of ψ holding x; φ: ψ's other conjuncts, an ∧/∨ tree. Under f = 0 the
    // variable ranges over f₀ ≤ x ≤ f₁′ and is free on r = f₀′f₁′, and there
    // a literal WANTS a value of x:
    //     ¬(h = 0)  wants 1 on r·h₁·h₀′ and 0 on r·h₀·h₁′ ;  h = 0 the mirror
    // COMPETITION: at some ∧-node of φ (its top included) one member's
    //   literals want 1 where another member's want 0. On a type where ∃
    //   distributes over negatives (§7) two negatives do not compete.
    // Without competition:
    //     ∃x.(f = 0 ∧ φ)  ≡  ∀ₓf = 0 ∧ φ[¬(h = 0) ↦ ¬(∃ₓ(f′h) = 0),
    //                                     h = 0 ↦ ∀ₓ(f ∪ h) = 0]
    // Exact in any Boolean algebra where no two literals of φ compete; two
    //   negatives may, over an atomless type.
    // THE HORN CLAUSE is the special case of one literal in φ (tier 1, §7);
    //   a UNATE variable, and an interval whose every literal grows with x,
    //   the case where nothing wants 0; a PIN, r = 0.
    // ONE walk of φ, the wants unioned bottom-up, each junction read once;
    //   the tests are node tests on derived products. ⊥ when a literal
    //   holding x is not a (¬)equation PURE RELATIVE TO X with a usable
    //   record (COF), or anything else holds x — a unit, a reference, an
    //   order atom. The images are DISCHARGE's (§7).
    if some conjunct holding x is no equation and no ∧/∨ tree of (¬)equations
            PURE RELATIVE TO X, or some COF at x is unusable: return ⊥
    r ← (f₀ ∪ f₁)′
    if WANTS(φ) meets a competition: return ⊥
    return SIMPLIFIED_AND_JOIN(the conjuncts free of x, DISCHARGE(∃x. f = 0),
                               φ with every literal holding x by its image)

PARTS(conjuncts, X) → parts:
    // ONE pass over cached FV sets — an intersection per conjunct, no
    // descent (§1): union-find merging block variables that co-occur in a
    // conjunct; parts = the conjuncts grouped by component. Near-linear.
    // The grouping alone is what §7 shares — the freeze, the squeeze's
    // components, the finite tier-2 split.

INCIDENCE(conjuncts, X) → (parts, Xs):
    // PARTS plus one kind test per conjunct: a variable flagged on touching
    // a disjunctive conjunct that is not a final negative tree (§1: one
    // cached leaf test, then for a finite block one type test per atom of
    // the tree) → Xs, the unflagged remainder.

FACTOR_SHARED_DISJUNCT(ψ, X) → formula | ⊥:
    // Distributivity, any BA:
    //     (d ∨ r₁) ∧ … ∧ (d ∨ rₖ)  =  d ∨ (r₁ ∧ … ∧ rₖ)
    // ∃X distributes over the factored disjunction, so d is pushed once,
    // not once per conjunct holding it. One pass over the members of the
    // disjunctive conjuncts, keyed by content.
    for each disjunctive conjunct c of ψ, each member d of c with
            FV(d) ∩ X ≠ ∅:
        count c once for d
    d ← the member counted most, at least twice ; if none: return ⊥
                                       // ties: the larger |d|, then content
                                       //   order (§1)
    H ← the conjuncts of ψ holding d as a member
    R ← SIMPLIFIED_AND_JOIN(SIMPLIFIED_OR_JOIN(the members of c but d) : c ∈ H)
    return SIMPLIFIED_AND_JOIN(the conjuncts of ψ not in H,
                               SIMPLIFIED_OR_JOIN(d, R))
```

### The licensed decomposition, then expansion — paper steps 2e–2k

Below the shared-disjunct step two mechanisms remain. One licensed
decomposition is the paper's 2e–2j for atoms no step above can take, under
a no-duplication test on its built cofactors; when its atom is a PIN — an
equation whose truth substitutes a binder variable away — the T-arm deletes
that binder (`DECOMPOSE_ARMS`). `TRY_DECOMPOSE` takes the atom that
SEPARATES sibling conjuncts, judged in tree size over the conjuncts it
touches. `EXPAND` is the floor: it distributes `∃X` over ONE
disjunctive conjunct the formula already contains — one case per member,
the cases free to overlap — and hands
every case back to `PUSH_BLOCK`, which runs the full ladder on each and
re-enters here for the next disjunct. A case's state is an ordinary push
key, so SHARING is `push_memo` firing: two cases that converge (same
surviving dependent conjuncts, same pending disjuncts) are one key, solved
once. Everything is arranged for that convergence: children assemble in the
content order (§3, joins) — the ∨-join's entailment, merge and shrink make
an ∨'s assembly depend on its grouping too — X-free material leaves the key
at birth (`PUSH_BLOCK`) — which also keeps a decomposition's guard residue out of
sub-push keys — the witness steps and the pin arm substitute pins out, and
the settle move drains finished variables. Merging is best-effort — a missed
merge costs time, never soundness. Pending disjuncts are never specialised
with a case's free facts (the fact's conjunct stays in place, as in §4's
unit skip): branch-local rewriting of shared material would fragment the
sharing.

```
COF(f, x, ctx) → (f₀, f₁, p, usable, pin):       // the cof_memo recipe — 2f's
    on a ctx.cof_memo[(f, x)] miss, compute and record:        //   test
        f₀ ← f[x←0] ; f₁ ← f[x←1]               // restricts (§1), canonical
                                                 //   as built
        usable ← (x ∉ FV(f₀) ∪ FV(f₁))           // §1 leaf hazard
        p ← usable ? f₀·f₁ : ⊥                   // f has a zero iff p = 0
        pin ← usable ∧ f₀ ∪ f₁ = 1               // the zeros of f fix x:
                                                 //   witness f₁′, the
                                                 //   complemented reference;
                                                 //   residual p = 0
                                                 //   (TRY_WITNESS, §3);
                                                 //   STRICT iff p = 0
        // The pin and strict tests are node tests (§3): an open one sweeps,
        //   and p is recorded as its test returns it
    return ctx.cof_memo[(f, x)]

FOLD_DECIDED(C, X, ctx) → conjunct list | F:
    // f = 0 forces f₀f₁ = 0 on EVERY variable, so p NONZERO (§3) proves
    // the atom F outright — a fold SIMPLIFY_ATOM cannot see (it decides an
    // atom whose ring sum is a constant; here the PRODUCT of two cofactors
    // is). One memoized probe per (¬)equation; a negative
    // tree conjunct (§1) is read literal-wise.
    for each (¬)equation conjunct c of C, and each literal c of a negative
            tree conjunct t of C:
        f ← TERM_OF(c)
        x̂ ← the highest-prio variable of FV(f) ∩ X ; if none: continue
        (f₀, f₁, p, usable, _) ← COF(f, x̂, ctx)
        if usable and p is NONZERO:              // a node test (§3)
            if c is positive: return F           // the atom is F; the case dies
            if c is a conjunct: drop c from C    // ¬F = T rides out
            else: t ← t[c ↦ T] through the joins // inside a tree T folds up;
                                                 //   a tree folded to T is
                                                 //   dropped
    return C
```

```
TRY_DECOMPOSE(ψ, X, ctx) → formula | ⊥:
    // Reached only past the shared-disjunct step: what remains is case
    // structure SPANNING conjuncts — an atom's two signs at member tops of two
    // DIFFERENT disjunctive conjuncts — a shape no step above takes flat.
    // One Boole decomposition on such an atom separates the worlds:
    //     ∃X ψ  =  ∃X (a ∧ ψ[a ↦ T])  ∨  ∃X (¬a ∧ ψ[a ↦ F])      — any BA
    // Exact for ANY atom of ψ (inv. 5); arms by DECOMPOSE_ARMS below, a pin
    // atom's T-arm substituting its binder away. Both cofactors erase every
    // occurrence of every spelling of the atom's key (§1), and an arm keeps
    // at most one ONE-SIGNED guard literal, so the census below (both signs
    // required) never re-selects the atom (inv. 5).

    // CENSUS, rank order COVER: one pass over the member tops of ψ's
    // disjunctive conjuncts — a literal member, or a literal conjunct of
    // an ∧-member, one level deep (equation and order atoms; a negative
    // tree's members count like any other) — counting signed
    // coverage by KEY (§1): in a single-atom type a literal counts under
    // its key with its parity sign, so a guard's two cases `h = 0` and
    // `h = 1` cover one atom in both signs, the candidate a being the key;
    // a candidate must occur in BOTH signs; rank by total
    // coverage, ties by the weaker side, then content order. The rank
    // only orders the tries — the licence decides. Ranking by cofactor
    // size instead selects atoms that partition the LEAST structure.
    cands ← the top 3 both-signed atoms by coverage
    if cands = ∅: return TRY_GUARD_SPLIT(ψ, X, ctx)

    // THE LICENCE, on BUILT cofactors of the TOUCHED region — the
    // conjuncts carrying the atom; the rest is one shared subtree in
    // both arms, its sub-pushes folding through push_memo:
    //     Σc∋a |c[a ↦ T]| + |c[a ↦ F]|   ≤   Σc∋a |c| + (Σc∋a |c|)/4
    // The decomposition must SEPARATE material, not copy it: a passing
    // atom partitions its region between the arms; a failing one would
    // specialise shared bulk per path — the multiplication the ladder
    // exists to avoid. First licensed candidate wins.
    // PROBE FIRST: a candidate FOLD_DECIDED proves F is folded, not
    // decomposed — every occurrence erased, no guard, no arm —
    // and the smaller body re-enters the ladder (inv. 8). One memoized COF
    // lookup per candidate.
    for a in cands:
        if FOLD_DECIDED([a], X, ctx) = F:
            b ← SIMPLIFY(ψ[a ↦ F]) ; return PUSH_BLOCK(b, X ∩ FV(b), ctx)
    a ← first of cands passing ; if none: return TRY_GUARD_SPLIT(ψ, X, ctx)
    return DECOMPOSE_ARMS(a, ψ[a ↦ T], ψ[a ↦ F], X, ctx)
                                  // the touched conjuncts' cofactors are the
                                  //   licence's, already built

TRY_GUARD_SPLIT(ψ, X, ctx) → formula | ⊥:
    // The same separation on a COMPOUND unit, reached when the atom census
    // has no candidate or licenses none. The census reads literals one ∧
    // deep, so a guard whose atoms meet both signs only deeper — under an ∨
    // inside an ∧-member — is split here, as a whole.
    //     ∃X ψ  =  ∃X (g ∧ ψ[g ↦ T])  ∨  ∃X (neg(g) ∧ ψ[g ↦ F])    — any BA
    // JUNCTIONS: the disjunctive conjuncts of ψ and the ∧-members of each.
    // UNITS, each X-free with |g| ≤ guard_size_max: a member of a junction
    //   that is no literal, the X-free members of a disjunctive conjunct as
    //   one ∨, and the X-free conjuncts of an ∧-member as one ∧.
    // A unit OCCURS in a junction as a member or, spelled with the
    //   junction's connective, as a SUBSET of its members.
    // A candidate g occurs in some junction and neg(g) — demanded and cached
    //   — in another; rank by the junctions covered, ties by the weaker side,
    //   then content order.
    // ψ[g ↦ v] puts v for every occurrence of g and ¬v for every occurrence
    //   of neg(g), each a whole member or a whole group, folded through its
    //   junction. Every junction the unit touches is a constant in one arm
    //   and loses the group in the other, so that material separates; a
    //   disjunctive conjunct both arms carry unchanged is COPIED.
    // THE LICENCE is TRY_DECOMPOSE's over the disjunctive conjuncts, a copied
    //   one counted once per arm. With U the copied conjuncts and C the rest,
    //   c[g ↦ v] counting 0 where the unit at c's top makes c T:
    //       Σc∈C |c[g ↦ T]| + |c[g ↦ F]|  +  2·Σc∈U |c|
    //           ≤   Σc∈C∪U |c| + (Σc∈C∪U |c|)/4
    //   Tested only when U ≠ ∅ and |X| ≥ 2. WHY: copies compound across a
    //   program's time steps, and a split that copies nothing separates
    //   material alone. Under one block variable EXPAND can settle nothing
    //   first, so a refused split would return in every EXPAND case.
    // The arms are DECOMPOSE_ARMS' with neg(g) for ¬a; a unit is no
    //   equation, so there is no pin arm.
    g ← the best candidate ; if none: return ⊥
    if U ≠ ∅ and |X| ≥ 2 and the licence fails: return ⊥   // on to EXPAND
    return DECOMPOSE_ARMS(g, ψ[g ↦ T], ψ[g ↦ F], X, ctx)

DECOMPOSE_ARMS(a, C_T, C_F, X, ctx):
    // The two arms of ∃X ψ = ∃X (a ∧ C_T) ∨ ∃X (¬a ∧ C_F).
    // PIN ARM: when a is an equation whose settled term f PINS a block
    // variable — COF at x gives pin, the witness step's own test on the
    // same key, with a witness that denotes a value of x's type (§3) —
    // then under a,
    // x = f₁′ uniquely, and the T-arm is ∃(X ∖ {x}) (a ∧ C_T)[x ← f₁′]:
    // the same worlds with one binder fewer, the guard kept and substituted
    // into its residual p = 0 (TRY_WITNESS, §3), T for a strict pin. This
    // is the paper's 2g at whatever depth the census found the atom — a
    // spine-level pin was the witness step's, a disjunct pinning on every
    // branch the case witness's; a nested or partial pin, or a case pin
    // wider than case_max, arrives here. Several pinned block variables:
    // the innermost (ctx.prio). The substitution is unlicensed, like every
    // binder-killing substitution: the arms were licensed in guard form,
    // and the deleted binder repays the copy. Occurrences inside units stay
    // sound unreplaced: a has one truth value per world, and x ← f₁′
    // resolves a unit-internal copy by itself; a rebound x is left alone
    // (capture-aware substitution, §10).
    // An X-free guard hoists through PUSH_BLOCK's strip; an X-containing
    // one rides as a dependent conjunct.
    // Smaller arm first — ∃'s T short-circuit never builds the second; an
    // arm that folds to a constant is no case and is inserted as it stands.
    f ← a is an equation ? TERM_OF(a) : ⊥
                                                  // cof_memo's key (§1), formed
                                                  //   by the caller at every
                                                  //   pin site
    x ← f ≠ ⊥ ? the innermost x ∈ X ∩ FV(f) with COF(f, x, ctx).pin,
                f₁′ a value of x's type and the WIDTH GUARD (§3) passed
                over a ∧ C_T : ⊥                  // the pin, if any
    arm_T ← x = ⊥ ? (a ∧ C_T, X) : ((a ∧ C_T)[x ← f₁′], X ∖ {x})
                                                  // binder deleted; a → p = 0
    arm_F ← (NEG(a) ∧ C_F, X)                     // ¬a, in a single-atom type
                                                  //   its complement literal
                                                  //   (§1); a guard unit's
                                                  //   neg(g)
    acc ← an empty SIMPLIFIED_OR_JOIN
    for (φ, Y) in ⟨arm_T, arm_F⟩, smaller |φ| first:
        b ← SIMPLIFY(φ)                                            // inv. 6
        b ← DECIDE_CLOSED_UNITS(b, the arm before [x ← f₁′], ctx)
        if b ∈ {T, F}: insert b into acc
        else: insert PUSH_BLOCK(b, Y ∩ FV(b), ctx) into acc
        if acc decided T: break
    return acc's result
```

```
EXPAND(ψ, X, ctx):
    // Reached only when every step above failed: ψ connected, mixed census,
    // no spine pin, no case pin, no shared disjunct, no atom or guard
    // licensed to separate, no settled variable.
    //     ∃X(E ∧ (⋁ⱼ dⱼ) ∧ S′)  =  ⋁ⱼ ∃X(E ∧ dⱼ ∧ S′)      — any BA
    // The cases may OVERLAP: ∃ distributes over ∨, so they need not be
    // disjoint, and no case carries the complement of another.
    // A NEGATIVE TREE (§1) is distributed over like any disjunct (§9).
    E ← FOLD_DECIDED(the plain conjuncts of ψ, X, ctx)
    if E = F: return F
    finite ← METHOD(types(X)) = ELIMINATE_FINITE_CLAUSE      // §7 type table
    if finite:
        if ctx.expand_depth = 0: ctx.expand_cases ← 0  // an outermost finite
                                                       //   EXPAND: a fresh
                                                       //   case budget
        ctx.expand_depth ← ctx.expand_depth + 1        // restored on every
                                                       //   return
    S ← the disjunctive conjuncts of ψ
    D ← the member of S minimising
          ( max{ ctx.prio[x] : x ∈ FV(D) ∩ X },  member count,  content order )
        // Fixed by content, not by path: the expansion order is the analog of
        //   a BDD's variable order and must be canonical for keys to collide.
        //   Expanding the disjunct whose latest variable is outermost retires
        //   variables in quantifier order — once every disjunct touching x is
        //   expanded, x settles (scope narrowing) and drains.
    acc ← an empty SIMPLIFIED_OR_JOIN
    for d in stable_sort(members of D, by |d|):       // 2d's convention: cheap
                                                      //   deciders first — the
                                                      //   literals, then the
                                                      //   rest
        dc ← FOLD_DECIDED(the conjuncts of d, X, ctx)   // a nested tree among
                                                       //   them: literal-wise
        if dc = F: continue                  // dead case: no copy built
        if dc = []:                          // a member proven T makes D T:
            return PUSH_BLOCK(SIMPLIFIED_AND_JOIN(⋀E, ⋀(S ∖ {D})), X, ctx)
                                             //   ψ is E ∧ S′ — one push, no
                                             //   cases, the built ones subsumed
        c ← SIMPLIFY(⋀E ∧ ⋀dc)          // DEEP, but over E ∪ d alone — the
                                  //   pending disjuncts S∖{D} are NEVER
                                  //   re-simplified: normalization is paid
                                  //   where material meets, not per case
                                  //   over the whole ψ
        if c = F: continue                           // dead too
        if finite:                                   // a live case spends
            ctx.expand_cases ← ctx.expand_cases + 1  //   one of the budget
            if ctx.expand_cases > expand_case_max:
                return EXIT(stopped = yes)           // the case budget
        r ← PUSH_BLOCK(SIMPLIFIED_AND_JOIN(c, ⋀(S ∖ {D})), X, ctx)
                                  // the wrapper narrows X and strips what the
                                  //   case decided about free variables; the
                                  //   ladder re-runs in full — witnessing the
                                  //   pins d exposed, settling what d
                                  //   completed, splitting what d disconnected
        if finite and r holds a surviving binder over a variable of X:
            return EXIT(stopped = no)            // the surviving-binder exit
        insert r into acc
        if acc decided T: return T                       // ∃'s short-circuit
    return acc's result

    EXIT(stopped):                       // both re-wrap exits (inv. 3)
        ψ ← FOLD_SMALL_UNITS(ψ, ctx)     // below
        if X ∩ FV(ψ) = ∅: return ψ       // ∃X ψ = ψ: exact, untainted
        u ← REWRAP(ψ, X ∩ FV(ψ))         // a fold may drop a last use
        if FV(ψ) ⊆ X:                    // the re-wrap is closed
            d ← DECIDE_CLOSED_FINITE_UNIT(u, ctx)   // §7
            if d ∈ {T, F}: return d
        if stopped: ctx.taint_count ← ctx.taint_count + 1
        return u
```

**The surviving-binder exit** (finite types only). `r` holds a surviving
binder over `X` when a unit reached through its ∧, ∨ and ¬ — never inside a
unit — binds a variable of `X`: the case left that variable undecided, so
the expansion has stopped eliminating. `EXPAND` re-wraps its input instead (inv. 3): ONE compact unit, which the
enclosing blocks narrow until it is closed and §7's `FINITE_QUERY` decides it
whole (§4, final is not untouchable) — or which `EXPAND` decides at once
when it is closed already (the closed re-wrap, below). A stopped inner `EXPAND`'s re-wrap is a
surviving binder for the enclosing `EXPAND`'s case, so the exit climbs to the
outermost `EXPAND` of the path; what the ladder split, witnessed or settled
above it stays. Finite only: a query-based method swallows the unit later,
while the atomless engine freezes every unit (§7) and its cases still
eliminate the components they do not freeze. The exit is a function of the
case results, not a budget event, and taints nothing (§1, cache scope).

**The case budget** (finite types only). On a closed finite block every case
decides, so the surviving-binder exit never fires, and nested `EXPAND`s
multiply their cases. The outermost finite `EXPAND` of a path opens a
budget of `expand_case_max` cases, which every finite `EXPAND` nested in its
cases shares; each live case spends one before its push, and a dead case
pushes nothing and spends none. Past the budget a finite `EXPAND`
re-wraps its input (inv. 3) and taints (§1, cache scope) unless the closed
re-wrap is decided (below) or the small-unit fold (below) leaves no
variable of `X`: the folded input is then the exact result. The enclosing finite
`EXPAND`s stop at their next case, through the budget or the surviving
binder their case now holds. A memo hit spends no case. A non-finite
`EXPAND` neither spends, stops nor opens a budget: its re-wrap would never
be swept (§7), and a finite block under each of its cases opens a budget of
its own.

**The closed re-wrap.** A re-wrap whose input has no free variable outside
`X` is a closed unit, and when it comes from the top-level block's last
component no enclosing block will meet it (§4). Both exits therefore decide
a closed re-wrap at once, through `DECIDE_CLOSED_FINITE_UNIT` (§7) — one
closed query, whose BDD shares the bits of every variable across the cases
the expansion would have enumerated one by one. `T` or `F` is `EXPAND`'s
result; an undecided one leaves the re-wrap. An inner `EXPAND` that decides
returns no binder, so nothing climbs from it; its enclosing `EXPAND`
continues and, past the budget, stops at its next live case.

**The small-unit fold.** A rewrite inside a unit — a substitution, or
`SIMPLIFY`'s pins (§4) — can leave its body trivial, `∃y (t = y)` say, and
an opaque unit is copied into every arm and every re-wrap that carries it.
Each re-wrap therefore re-pushes the small units of what it wraps first:

```
FOLD_SMALL_UNITS(φ, ctx) → formula:
    for each distinct unit u reached through φ's ∧, ∨ and ¬ — never
            inside a unit — with |u| ≤ guard_size_max:
        Y ← COLLECT_RUN(u).vars          // u's leading run (§4)
        r ← PROCESS_NODE(u, ctx.kf, ∅)   // §4's pass: every run of u,
                                         //   innermost first, so an inner
                                         //   run a rewrite made trivial
                                         //   folds too; components of their
                                         //   own (§5). The call state is
                                         //   shared, so a finite EXPAND
                                         //   inside spends from the
                                         //   enclosing case budget
        if r holds no unit binding a variable of Y: put r for u in φ
    return φ, rebuilt through the result joins   // a decided unit folds
```

A unit the push cannot eliminate stays as it was: its re-push would only
re-wrap it. Each distinct unit is pushed once per walk, and the copies an
arm carries share it; `push_memo` serves it across walks. A fold can remove the
last use of a variable of the re-wrapped block, so each re-wrap after a fold
narrows its block to the variables still used; with none left it is the
folded formula itself.

---

## 7. Elimination — the type dispatch

```
ELIMINATE_BLOCK(clause, X, ctx):                      // memo wrapper
    // Reached when a block — or a settled sub-block (§6, scope narrowing) —
    // scopes a single conjunctive clause, every conjunct of which mentions
    // some x ∈ X. Other block variables may occur in the clause: the settle
    // move's Xs excludes them, and the methods read them as free.
    if clause ∈ {T, F}: return clause
    X ← X ∩ FV(clause), keeping X's order  // PUSH_BLOCK's key canonicalisation:
                                           //   nothing enters the key that ∃X
                                           //   does not scope — 2a's leaf
                                           //   clauses and 2b's terms arrive
                                           //   under the whole block
    if X = ∅: return clause
    k ← (clause, X, ctx.keep_functional)   // exact key (ctx table): the pair
                      //   is the wrap node REWRAP(clause, X), which carries
                      //   the ordered X; nothing below recurses back into the
                      //   push
    if ctx.elim_memo[k] exists: return ctx.elim_memo[k]
    t ← ctx.taint_count
    r ← ELIMINATE_BLOCK_UNCACHED(clause, X, ctx)
    if ctx.taint_count = t: ctx.elim_memo[k] ← r   // no budget hit inside:
                                                   //   a tainted result is
                                                   //   returned, never cached
                                                   //   (§1, cache scope)
    return r

ELIMINATE_BLOCK_UNCACHED(clause, X, ctx):
    // Type-agnostic pre-steps — pure identities, run once here, not per method.
 1. for x in X:                                // a witness beats any method:
        if clause ∈ {T, F}: break              //   cheaper and exact (inv. 8)
        ψ* ← TRY_WITNESS(x, clause, ctx)
        if ψ* ≠ ⊥: clause ← ψ* ; X ← X ∖ {x}   // ⊥ leaves x and clause untouched
    if the pass witnessed a variable:
        clause ← DECIDE_CLOSED_UNITS(clause, the clause on entry, ctx)
    if clause ∈ {T, F}: return clause
 2. // The witness pass substitutes into every conjunct, the pin included,
    // so a conjunct can lose its last block variable — the pin's residual
    // p = 0, or a sibling. STRIP those, PUSH_BLOCK's own move,
    // ∃X(indep ∧ dep) = indep ∧ ∃X.dep, one cached FV test per conjunct:
    // the method contract (every conjunct mentions some x ∈ X) then holds.
    indep ← ⋀ { c ∈ conjuncts of clause : FV(c) ∩ X = ∅ }
    clause ← ⋀ the rest
    drop from X every variable not occurring in clause
    if X = ∅: return SIMPLIFIED_AND_JOIN(indep, clause)
 3. M ← METHOD(types(X))                      // the narrowed X's own types
    if M = ⊥: return SIMPLIFIED_AND_JOIN(indep, REWRAP(clause, X))
                                               // no method: undecided (inv. 3)
    return SIMPLIFIED_AND_JOIN(indep, M(clause, X, ctx))
```

```
DECIDE_CLOSED_UNITS(φ, before, ctx):
    // A rewrite of before into φ that replaced a unit's last free variable
    // closed the unit (§4). No enclosing block meets it any more to hand
    // it to a method, so it is decided here. Only the units at φ's formula
    // level count: the walk passes the connectives and never enters a
    // unit's body. A unit closed in before already is no news: it was
    // decided, or left final, where it closed.
    fresh ← { closed units of φ } ∖ { closed units of before }
    if fresh = ∅: return φ
    replace each u ∈ fresh whose binder's type has the finite row by
        DECIDE_CLOSED_FINITE_UNIT(u, ctx)    // T or F folds into the
                                             //   connective above
    // A unit of any other row stays as it is, final (§4).
    return φ
```

The type table — a row is a capability of the algebra owning `τ`, never the
algebra's name, so a type joins a row by declaring its capability; a new kind
of type is one row plus one method obeying the contract. It is read on the
set `types(X)`: one type takes its own row; several — joined by casts
(inv. 2) — take the finite row when every one is finite and one algebra
owns them all, `⊥` otherwise, and `EX_DISTRIBUTES_OVER_NEGATIVES` is false for them:

| `τ` | `METHOD(τ)` | `EX_DISTRIBUTES_OVER_NEGATIVES(τ)` |
|---|---|---|
| atomless | `ELIMINATE_ATOMLESS_CLAUSE` | **true** — `cor:Multivariate-BFs-over` |
| finite | `ELIMINATE_FINITE_CLAUSE` — a router: pure Boolean and accepted linear arithmetic ↦ `ELIMINATE_PURE_FINITE_CLAUSE`, the rest of arithmetic ↦ solver | **false** — `bv[1]`: `∃x(x≠0 ∧ x′≠0)` is F |
| non-ABA ω-categorical | `ELIMINATE_OMCAT_CLAUSE` — the owning theory's elimination, one variable at a time | **false** — a variable denotes a point, no BA law applies |
| anything else | `⊥` → re-wrap | **false** — fail closed |

An untyped variable belongs to no row, not even this one: block setup (§5)
FAILs on it, so the table is never read for it.

**Method contract.**

- **Given:** a single conjunctive clause — a negative tree (§1) is one
  conjunct of it; `X` non-empty; every `x ∈ X` occurs in the clause; every
  conjunct mentions some `x ∈ X` (`ELIMINATE_BLOCK`'s narrowing and strip
  guarantee both); `types(X)` a set the row takes (above).
  Other variables of the enclosing component may occur in the clause and are
  read as FREE — the settle move's sub-blocks (§6) are how they arrive.
- **Return:** a formula equivalent to `∃X.clause`. Discharge what the method
  can; **re-wrap** what it cannot. Never answer `F` for "cannot decide"
  (invariant 3).
- **Freezing is the method's own job** — which conjunct shapes are unusable is
  method-specific: an order atom blocks the atomless squeeze yet is native to
  the solver, and a surviving binder is opaque to the atomless engine yet
  swallowed whole — never opened — by a query-based method whose engine can
  translate its body (§4 finality). Freeze per COMPONENT, never per clause —
  the closure is `FREEZE_OPAQUE_COMPONENTS`, shared, each method passing its
  own `opaque?`:

```
FREEZE_OPAQUE_COMPONENTS(clause, X, opaque?) → (frozen, clause, X):
    // opaque? is the METHOD's predicate — each §7 step 1 names its own.
    // WHY components: ∃ does not distribute over ∧ across shared variables.
    // A transparent conjunct sharing an x with an opaque one cannot keep its
    // own ∃x — re-wrapping around the opaque conjunct alone would leave that
    // occurrence outside the wrap — and its OTHER variables then bind further
    // conjuncts the same way. The closure the bullet names is exactly:
    // freeze every connected component that contains an opaque conjunct.
    parts ← PARTS(the conjuncts of clause, X)                          // §6
            // every conjunct touches some x ∈ X, so the grouping is total
    O  ← ⋃ { p ∈ parts : some conjunct of p is opaque? }
    if O = ∅: return (T, clause, X)
    Xf ← X ∩ FV(⋀O), keeping X's order
    // THE VISIBLE VARIABLES FIRST: ∃X_h ∃X_p(A ∧ B) = ∃X_h((∃X_p.A) ∧ B),
    // X_p the variables of Xf no opaque conjunct holds, A the conjuncts
    // holding some of them — transparent, X_h free in them for the method.
    Xp ← Xf ∖ ⋃ { FV(m) : m ∈ O opaque? }
    if Xp ≠ ∅:
        A ← { m ∈ O : FV(m) ∩ Xp ≠ ∅ }
        r ← the calling METHOD(⋀A, Xp, ctx)
        if r binds no variable of Xp:             // a finite open query does
            return (REWRAP(⋀(O ∖ A) ∧ r, Xf ∖ Xp),
                    clause without O's conjuncts, X ∖ Xf)
    return (REWRAP(⋀O, Xf),                       // inv. 3
            clause without O's conjuncts, X ∖ Xf)
```

### Shared helpers

Shared by the atomless and finite methods — both engines' mathematics is
any-BA up to this point. `SQUEEZE` normalises the clause, is the only
place an equation is rewritten (invariant 4), and groups the positives into
COMPONENTS by block-variable incidence among themselves — negatives ignored
— the unit every condition below is computed over. `SUBSUME_NEGATIVES`
prunes the negatives and is the finite method's step alone — its comment
carries the why. `POSITIVE_CONDITION` emits `pos`, one atom per component;
`NEGATIVE_CONDITION` emits the exact condition for ONE negative literal
against the components it touches, and `TREE_CONDITION` assembles those in
a tree's own ∧/∨ structure; conjoining one per negative conjunct is the
atomless method's licence alone (inv. 1).

```
SQUEEZE(clause, X, ctx) → (f, comps, negatives, clause):
 1. clause ← NORM_EQUATION applied to every (¬)equation outside a LINEAR
    conjunct, the literals of a negative tree included, each result
    through SIMPLIFY_ATOM (inv. 6), the clause re-read into conjuncts
    //   zero form for the squeeze; "positives"/"negatives" mean f = 0 / ¬(f = 0).
    //   One exception: a negative the disequation conversion (§3) turns
    //   into an equation leaves as the positive h = q, its sides standing.
    //   Every step below reads a positive through TERM_OF, so its f is
    //   h + q all the same. A literal of a negative tree is NOT converted
    //   here: a converted leaf would leave the ∨-node no tree (§1).
    //   A swallowed binder unit is not an atom, and a LINEAR conjunct
    //   (finite method, §1) is no BA polynomial in X — both ride along
    //   untouched, neither a positive nor a negative
    //   A tree can collapse once its literals are rewritten: a literal
    //   that folds to F leaves (a ∧ b) ∨ F = a ∧ b, a conjunction whose
    //   members join the clause's conjuncts; one that folds to T turns
    //   the tree into T, which drops. So every conjunct is a literal, a
    //   tree, or one of the untouched kinds above.
 2. f ← ⋃ { positives of clause }, one union per value type   // squeeze
    //   terms of two types never unite: f is one union per type, ⋃{} the
    //   0 of its type. A pure positive's variables share its type, so every
    //   component below is single-typed and lies inside its type's f.
    comps ← [(F_k, X_k)]: PARTS (§6) over the POSITIVES alone, negatives
            ignored — F_k the union of part k's terms, X_k = X ∩ FV(F_k),
            so each type's f = ⋃_k F_k over its pairwise disjoint X_k. A
            positive whose zero form lost its last block variable
            (x + b = x + c gives b + c = 0) is a part of its own over NO
            variable: PARTS tolerates it, and
            DISCHARGE over the empty block emits the atom as it is
    unless ctx.keep_functional, in a part of eight terms or more:
        for x ∈ X_k in no conjunct but part k's positives, fewest terms first:
            replace the terms holding x by ∀ₓ of their union     // COF's p
            X_k ← X_k ∖ {x}
    //   EARLY QUANTIFICATION, exact in any BA: ∃x(t ∪ s = 0 ∧ ψ) is
    //   ∀ₓt ∪ s = 0 ∧ ψ for x ∉ FV(s), FV(ψ). The union of a whole part can
    //   be exponential in its length — steps o_{t−1}·i_t ≤ o_t ≤ i_t ∪ o_{t−1}
    //   between outer variables i — where one variable at a time stays
    //   constant. f and F_k are then over the variables left, the
    //   conditions below the same functions, SUBSUME's test the same too
    //   (gᵢgⱼ′ holds no such x), and clause stays as it was.
    //   The push's own incidence pass counts negatives as connections, so a
    //   clause whose positives are linked only through negative material
    //   — the shape a negative tree (§1) brings to the leaf whole — arrives
    //   as one component; this grouping is finer, and it is the unit the
    //   conditions below are exact over: quantifiers over disjoint
    //   variable sets distribute over ∪ and ·, so nothing of one component
    //   ever enters another's term.
    return (f, comps, the NEGATIVE CONJUNCTS of clause — literals and trees,
            clause)

SUBSUME_NEGATIVES(f, clause, X, ctx) → (negatives, clause, X):  // finite only
    // O3, term-order subsumption. Only the BA order relates two atoms —
    //   propositional simplification cannot see it. ⊑ relates two terms of
    //   one value type, and terms of two types never compare. Tested modulo the
    //   positive part as f′gᵢgⱼ′ = 0, written gᵢ ⊑ gⱼ: under f = 0, f′ = 1
    //   and the test collapses to gᵢ ≤ gⱼ. Dropping costs no precision
    //   (∃_X f′gᵢ ≤ ∃_X f′gⱼ). Finite-only: the quadratic meets are repaid
    //   only where a surviving negative fattens a QUERY — the tier-2 blast,
    //   or the unit it re-wraps. The atomless per-negative saving is
    //   one memoized DISCHARGE, which does not repay them, so that method
    //   squeezes without subsuming, at a small result-size price; if size
    //   ever binds, the scan can return there behind a low threshold. BDD
    //   size is not monotone under ≤ — no cheap prescreen; ctx.subsume_max
    //   gates the scan, counted over the literals it reads.
    // Three rules, one primitive. In the CONJUNCTION of single negatives,
    //   gᵢ ⊑ gⱼ makes ¬(gⱼ = 0) redundant — the larger goes. Inside a FLAT
    //   tree (§1) — a disjunction — the direction flips: gᵢ ⊑ gⱼ makes
    //   ¬(gᵢ = 0) redundant, the smaller goes. Across: a single below some
    //   member of a tree implies the tree, which goes; a single above every
    //   member of a tree is implied by it and goes; a tree G₂ goes when
    //   every member of another tree G₁ is below some member of G₂. A
    //   NESTED tree takes part in none of this.
    if the literal count over the singles and the flat trees ≤ ctx.subsume_max:
        for each flat tree G:
            drop each member gᵢ with gᵢ ⊑ gⱼ for another member gⱼ of G
                // survivors only, in order: of an equivalent pair the first
                //   is kept
        keep ← []
        for each single negative ¬(gⱼ = 0) of clause, in order:
            // survivors only: mutually subsuming negatives are equal — testing
            //   against all would drop both
            if no gᵢ in keep has gᵢ ⊑ gⱼ: keep += gⱼ
        drop each flat tree with a member above some g ∈ keep
        drop each g ∈ keep above every member of some flat tree
        drop each flat tree G₂ with every member of another flat tree G₁
            below some member of G₂         // survivors only, in order
        clause ← clause with the dropped negatives removed
    drop from X every variable not occurring in clause
    //   subsumption can remove a variable's last occurrence; such a variable
    //   sat only in dropped negatives, never in f
    return (the negative conjuncts of clause, clause, X)
```

```
POSITIVE_CONDITION(comps, ctx) → formula:
    // pos, per component. The meet distributes over a union of terms with
    // disjoint decision supports:
    //     ∀_X f = ⋃_k ∀_{X_k} F_k       — any BA
    // so ∀_X f = 0 is one atom per component, each discharged over its own
    // variables on its own term and memoized under its own key (the
    // library's memos, §1): a clause that changed one component's positives
    // keeps every other component's entry, and the atoms emitted are the
    // smallest the identity allows — the shape unit elimination and the
    // pin tests consume. Exact by thm:boole-const per component. pos holds
    // even where it folds to T (no positives ⇒ f = 0 vacuously).
    acc ← an empty SIMPLIFIED_AND_JOIN
    for (F_k, X_k) in comps:
        insert DISCHARGE(∃X_k. F_k = 0, ctx) into acc           // ⇒ ∀_{X_k} F_k = 0
        if acc decided F: break
    return acc's result

NEGATIVE_CONDITION(g, comps, X, ctx) → formula:
    // The condition for ONE negative ¬(g = 0), modulo the sibling pos:
    // exact in ANY BA — the tier-1 lemma (Finite section). It absorbs
    // against the components g TOUCHES only: with f = ⋃_k F_k over
    // disjoint X_k, K the components sharing a block variable with g,
    // F_K = ⋃_{k∈K} F_k and X_g = X ∩ FV(g),
    //     ∃_X f′·g  =  ∃_{X_K ∪ X_g}(F_K′·g) · ∏_{k∉K} (∀_{X_k} F_k)′
    // and under pos every factor of the product is 1. The rest of the
    // clause never enters the absorption term — what kept it growing.
    // The shortcuts rest on:  ∃_X f′ = (∀_X f)′,  and  ∃_X(f′·g) = g · ∃_X f′
    // for g independent of X.
    if g ≡ 1: return T               // O1, the node test "every leaf 1" (§3),
                                     //   its rebuild the g of O2 and O3:
                                     //   ∃_X f′g = (∀_X f)′ = 0′ ≠ 0, by pos
    K ← { k : X_k ∩ FV(g) ≠ ∅ } ; X_g ← X ∩ FV(g)
    if K = ∅:                        // O2: no component touches g — every
        return DISCHARGE(∃X_g. g ≠ 0, ctx)   //   factor is 1 under pos. An
                                     //   X-free g lands here with X_g = ∅ and
                                     //   emits g ≠ 0 itself: under §1's term
                                     //   representation a BDD-backed g is
                                     //   canonical over its decision
                                     //   variables, so "g independent
                                     //   of X" IS FV(g) ∩ X = ∅, and no
                                     //   cofactor test is needed for it
    return DISCHARGE(∃(X_K ∪ X_g). F_K′·g ≠ 0, ctx)      // ⇒ ∃_{X_K ∪ X_g} F_K′g ≠ 0

TREE_CONDITION(t, comps, X, ctx) → formula:
    // The condition for a negative tree conjunct t (§1), modulo pos: t with
    // every literal ¬(g = 0) replaced by NEGATIVE_CONDITION(g, …), its ∨
    // nodes assembled by SIMPLIFIED_OR_JOIN and its ∧ nodes by
    // SIMPLIFIED_AND_JOIN, bottom-up, memoized per node within this call —
    // comps and X are fixed here, so a memo local to the call is exact, and
    // a tree's repeated subtrees and literals pay once. Exact wherever
    // one condition per DNF clause of t is (the atomless method): distribute
    // ∃X over t's disjunctions, apply the clause identity to each DNF
    // clause — the same positive part throughout — and refactor, sound
    // because each condition depends on its own literal and the positives
    // alone, and pos is the one conjunct every DNF clause shares, so a
    // condition exact modulo pos stays exact inside the joins. The
    // tree is never flattened: the DNF is the proof, not the computation.
    // The result is a negative tree over the free variables — conditions
    // are negated equations — a conjunct like any other for the enclosing
    // block.
    return t[¬(g = 0) ↦ NEGATIVE_CONDITION(g, comps, X, ctx)]
```

### Atomless

```
ELIMINATE_ATOMLESS_CLAUSE(clause, X, ctx):
    //  ∃X.( f=0 ∧ ⋀ⱼ gⱼ≠0 )  ≡  ∀_X f=0 ∧ ⋀ⱼ ∃_X f′·gⱼ ≠ 0     (cor:qelim-main)
    //  — and a negative tree conjunct becomes its TREE_CONDITION.

 1. // opaque? = not a (¬)equation, a negative tree read literal-wise (opaque
    // iff a literal is): a reference, an order atom, and EVERY binder
    // unit — this engine answers no queries, so it can swallow none. ALSO
    // opaque: a (¬)equation whose term hides a block variable in a leaf,
    // LEAF_FV(t) ∩ X ≠ ∅ (§3) — quantification is cofactoring (§1 leaf
    // hazard), so DISCHARGE would emit that x free.
    frozen, clause, X ← FREEZE_OPAQUE_COMPONENTS(clause, X, opaque?)
    if X = ∅: return frozen
 2. f, comps, negatives, clause ← SQUEEZE(clause, X, ctx)
    // O1 and O2 reason under pos as a sibling assumption.
    pos ← POSITIVE_CONDITION(comps, ctx)               // ⇒ ⋀_k ∀_{X_k} F_k = 0
    if pos = F: return F        // some component has no common zero: ∃X.clause is F
    // ONE condition PER negative is the OTHER use of atomlessness (inv. 1);
    // each condition alone is any-BA-exact (NEGATIVE_CONDITION).
    neg ← an empty SIMPLIFIED_AND_JOIN
    for n in negatives:                                // literals and trees
        insert (n a tree ? TREE_CONDITION(n, comps, X, ctx)
                : NEGATIVE_CONDITION(TERM_OF(n), comps, X, ctx)) into neg
        if neg decided F: return F   // one unsatisfiable negative decides
    return SIMPLIFIED_AND_JOIN(frozen, pos, neg's result)

    // No positives ⇒ comps = ∅ ⇒ O2 fires for every negative: the result
    // ⋀ⱼ ∃_{X_gⱼ} gⱼ ≠ 0 is the clause-level instance of 2a.
```

```
DISCHARGE(∃X.atom, ctx):
    // ∃X. f = 0  ⇒  ∀_X f = 0            ∃X. h ≠ 0  ⇒  ∃_X h ≠ 0
    // No memo of its own (§1, ctx table): kf is asked once per emitted
    // chain, and a quantification is covered by the library's memos.
    // Every chain phase 4 emits is decided HERE, at its emission: kept, or
    // quantified at once — a component's close does nothing to terms (§5).
    if ctx.keep_functional and X's levels are the lowest of the term:
                                 // a settled SUB-block (§6) with block
                                 //   variables still pending below its
                                 //   levels is quantified at once, whatever
                                 //   kf would answer: no chain hides a block
                                 //   variable (§1 transparency)
        c ← ∀_X f, or ∃_X h, built by the term constructor (§1: absent
            subscripts dropped, same-kind segments merged, a chain with no
            free variable but its own folded to its constant)
        if c is no chain, or ctx.kf(c):   // kf asked ONCE per emission, on
                                          //   the chain as built (§1 ctx
                                          //   table); a yes ALLOWS keeping
            if c is a chain: c ← c SLID to X's levels (§1 transparency)
                // one linear walk: the outer variables above stay decision
                //   structure, each piece over X's levels becomes one leaf,
                //   the chain over it — a closed piece folds to its constant
            emit SIMPLIFY_ATOM of the functional-quantifier atom over c ;
            return
    one BDD quantification under ctx.order; emit SIMPLIFY_ATOM of the result
    // keep mode off, a pending sub-block, or a chain kf does not keep. With
    //   X at the term's bottom (§1) it is the meet (join) of the leaves, read
    //   from below — one linear traversal.
```

### Finite — the router

Two engines serve a finite type — `bv[n]` and `bool` (§1) — split by
translatability. `bool` has no arithmetic operators, so its clauses are pure
and only the pure side serves it. The solver is the owning algebra's closed
decision (`ASK`); an owner that declares none answers undecided.
A block variable under an arithmetic operator admits no Shannon expansion —
over `bv[2]`, `f(x) = x ⊞ 1` has `x·f(11) ∪ x′·f(00) = x′·01 ≠ f(x)` — so an
arithmetic subterm containing a block variable is the §1 leaf hazard: no
term-BDD move applies, and only `ISOLATE_ARITHMETIC` (below), the solver
and, for LINEAR content, the finite sweep see inside it. Order atoms are
arithmetic — every `<`, the
one order operator phase 1 leaves on an arithmetic type, denotes arithmetic
comparison today (`NORMALIZE_OPERATORS`, §3). The pure
remainder — (¬)equations over `∪ · ′ +`, constants and X-free leaves, PURE
RELATIVE TO the block (§1) — and the accepted
LINEAR conjuncts (§1) are what `ELIMINATE_PURE_FINITE_CLAUSE` decides
without the solver.

Linear arithmetic is rewritten in one place: `ISOLATE_ARITHMETIC` (step
1′, next subsection) eliminates or isolates at the word level the block
variables it can, and keeps its rewrite of a part only when no block
variable is left under arithmetic there. What it leaves is read, never
rewritten. A LINEAR
conjunct has an exact bit-level reading: bit i of a sum is the parity of the
summands' bits i and the carry into i, the carry the majority of the bits
below, and every other LINEAR operator reduces to sums, shifts and
comparisons. So the finite sweep reads it natively: `BIT_BLAST` hands each
LINEAR operator to `LINEAR_ARITHMETIC_TO_BA`, which computes the result's
bits as Boolean operations on the operands' bits. No helper variable reaches
the formula and nothing is emitted. Arithmetic stays as written everywhere
else: the push sees word-level atoms, and a re-wrap or an `ASK` carries the
original, up to the isolation's safe moves. One guard, `IS_LINEAR_ARITHMETIC(c)`, names the conjuncts the
finite side takes: it checks the LINEAR shape and estimates the sweep's
cost, declining what it predicts too wide — a large constant multiplier or
divisor, a long shift (§9) — which then stays the solver's. No BA-level move
reads inside a LINEAR conjunct, so it rides through the squeeze untouched and
forces tier 2, where the sweep reads it.

Functional quantifiers cut the other way: over same-type pure content they are
BA polynomials (lem:xelim; §1 transparency), hence PURE — the finite side
reads them natively — while the solver has no term-level binder, so an IMPURE
conjunct carrying one is unreadable for both engines and freezes (step 1). For
`|Y| = 1` the two-cofactor expansion `∀_y f = f₀·f₁` is a cheap refinement
that returns such a conjunct to the solver.

```
ELIMINATE_FINITE_CLAUSE(clause, X, ctx):
 1. // opaque? = unreadable for BOTH engines: a conjunct with a reference in its
    // terms, a binder unit whose body is not translatable (a reference, a
    // type that is not finite or not owned by the block's algebra, or a
    // functional quantifier inside) — the sweep reads every finite type at
    // its own width, the solver one algebra's —, or an IMPURE conjunct
    // carrying a functional quantifier — a chain reaching this point is a
    // kept or a stuck one (§3), and the solver has no term-level binder.
    // A chain in an equation side was SLID (§1 transparency), every closed
    // piece folded, so one left holds a reference, arithmetic or foreign-typed
    // leaf: every chain sits in an impure conjunct or a unit, and freezes.
    // A unit holding a mixed tree (§1), as an EXPAND exit or the size
    // acceptance re-wraps one, has a foreign type in its body and freezes.
    // A binder unit with a translatable body is swallowed whole into a query
    // below — how a clause that re-wrapped open gets decided once enclosing
    // blocks close it (§4).
    frozen, clause, X ← FREEZE_OPAQUE_COMPONENTS(clause, X, opaque?)
    if X = ∅: return frozen
 1′. // Word-level isolation (next subsection): AFTER the freeze, BEFORE the
    // guard, which reads what it leaves. indep: the conjuncts it left free
    // of X.
    indep, clause, X ← ISOLATE_ARITHMETIC(clause, X, ctx)
    if clause = F: return F
    if X = ∅: return SIMPLIFIED_AND_JOIN(frozen, indep, clause)
 2. // Linear arithmetic (intro above): AFTER the freeze — a variable
    // reaching a frozen conjunct is gone either way — and BEFORE the split,
    // so a LINEAR conjunct and the pure conjuncts sharing its variables land
    // on the finite side together. A conjunct PURE RELATIVE TO X (§1) is
    // not taken: in L it would force tier 2 for nothing.
    L ← { c ∈ conjuncts of clause : c not PURE RELATIVE TO X
                                    and IS_LINEAR_ARITHMETIC(c) }
 3. // The split. PURE = PURE RELATIVE TO X (§1): such a (¬)equation
    // (functional-quantifier terms count, see above), a negative tree of
    // such literals (§1), a conjunct of L, or a binder unit whose body is
    // recursively PURE (§1), its
    // LINEAR atoms accepted by the guard; everything else — an order atom or
    // arithmetic outside L, a binder unit with such inside — is the
    // solver's. Same closure discipline as freezing, aimed at the
    // solver instead of a re-wrap: {impure conjuncts} × {variables reaching
    // them} to a fixpoint. The fixpoint makes X_A and X_B disjoint, so
    // ∃X(A ∧ B) ≡ ∃X_A.A ∧ ∃X_B.B.
    (A, X_A), (B, X_B) ← SPLIT_ARITHMETIC(clause, L, X)
 4. b ← T if B = ∅ else ELIMINATE_PURE_FINITE_CLAUSE(B, X_B, ctx)
    if b = F: return F                                // one side false decides
 4′. r ← ELIMINATE_UNCONTESTED(A, X_A, ctx)     // a variable that pure literals
    if r ≠ ⊥: return SIMPLIFIED_AND_JOIN(frozen, indep, b, r)  // alone hold
 5. a ← T if A = ∅ else SOLVE_ARITHMETIC(A, X_A, ctx)
 6. // ∀Z distributes over ∧, so the per-side closings lose no VALIDITY;
    // UNSATISFIABILITY does not distribute — two open sides may share free
    // variables satisfiable only under incompatible assignments. That F is
    // found when an enclosing block closes them and decides the closed query,
    // at the top level by DECIDE_LEFTOVERS (§3) when both are PURE units.
    return SIMPLIFIED_AND_JOIN(frozen, indep, b, a)
```

```
DECIDE_CLOSED_FINITE_UNIT(u, ctx):    // u closed, its binder of a finite type
                                      //   (§7, DECIDE_CLOSED_UNITS)
    if opaque?(u): return u           // step 1's test, against the algebra
                                      //   owning u's binder type
    r ← u PURE (step 3) ? DECIDE_FINITE(u, ctx) : ASK(u, ctx)
    T or sat ⇒ return T ;  F or unsat ⇒ return F
    return u                          // unknown: u stays, final (§4)
```

```
SOLVE_ARITHMETIC(clause, X, ctx):                     // the solver path
 1. q ← ∃X.clause     // no functional quantifier is present: the router's
                      //   step 1 froze every conjunct carrying one; one here
                      //   is a caller mistake, asserted.
                      // binder units enter q as written — the solver accepts
                      //   quantified bv formulas; alternation depth = how many
                      //   enclosing blocks re-wrapped (§4)
 2. if q is closed:
        ASK(q, ctx):  sat ⇒ return T,  unsat ⇒ return F,  unknown ⇒ step 3
    else if every member of Z is a variable:   // a capture has no binder
        // close the free variables Z both ways
        if ASK(∀Z.q, ctx) = sat:    return T          // q valid
        if ASK(∃Z.q, ctx) = unsat:  return F          // q unsatisfiable
 3. return REWRAP(clause, X)                          // undecided (inv. 3)
```

```
ASK(q, ctx[, LINEAR][, turn t]) → sat | unsat | unknown | out of time:
    // A query from DECIDE_FINITE holds no arithmetic beyond LINEAR (§1) and
    // comes with LINEAR: the owner decides it by its decision for LINEAR
    // content where it declares one, else by its closed decision.
    // With a TURN t (DECIDE_FINITE) the decision ends by t as well. A
    // decision cut off within a turn, other than at the call's deadline,
    // answers `out of time`: an ordinary event, not a cut-off — nothing is
    // recorded, nothing tainted, no message kept. The caller is told
    // whether the algebra's own bound ended it. Only a call with a turn
    // answers `out of time`.
    // Key = q in FINISH_TERMS' spelling, then FUSE_CONSTANTS' (§3), its
    // binder ids canonicalised:
    // alpha-variants collide across components, blocks, runs, and the two
    // closings. An `unknown` the algebra gives is cached too —
    // the table is valid per solver configuration, flushed when it changes
    // (§1, cache scope). elim_memo cannot subsume this: different (clause, X)
    // can normalise to the same query after freezing.
    k ← CANONICALISE_BINDER_IDS(FUSE_CONSTANTS(FINISH_TERMS(q)))
    if ctx.solver_memo[k] exists: return ctx.solver_memo[k]
    if a CHECK POINT stops the call: return unknown   // unposed (§3)
    r ← the decision on k of the one algebra owning every type in k —
        its variables' and its atoms' — T ⇒ sat, F ⇒ unsat, undecided,
        unreadable, no single owner or an owner declaring no closed
        decision ⇒ unknown; it ends by the call's deadline or by the
        algebra's own bound, whichever comes first, wherever the
        algebra can bound it
    if the decision was cut off within a turn, and not at the call's
            deadline: return out of time
    if the decision was cut off:          // its time ran out, or the process
                                          //   deciding it failed
        // No verdict on k: another route, or a call with more time, may
        // still decide it, and the next query is posed afresh.
        if no CHECK POINT stops the call:  // past the deadline the check
            ctx.taint_count ← ctx.taint_count + 1   //   point is the one
                                           //   taint (§1, cache scope)
            if the call keeps no cut-off message:  // its one warning (§3)
                keep the algebra's message of this cut-off
        return unknown
    ctx.solver_memo[k] ← r ; return r
```

### Finite — arithmetic isolation

The router's step 1′. Over an arithmetic type of width `n` (§1) a block
variable under arithmetic often has an exact word-level elimination, or a
change of variable after which it sits at Boolean positions alone, where
the pure tiers decide it without the sweep: PURE RELATIVE TO X (§1) takes
the X-free arithmetic left behind as leaves. `ISOLATE_ARITHMETIC` applies
those moves one variable at a time. Every move is an equivalence of `∃x`
over the whole clause; none emits a disjunction, a binder or a case, and
none reads a bit.

Notation: `M_k` is the constant `2ᵏ − 1`, the `k` low bits, `M_k′` its
complement. For a constant `a ≠ 0` of the type, `v(a)` is its number of
trailing zero bits (§3, VALUATION), `a = 2^v(a)·u` with `u` odd, and `u⁻¹`
the inverse of `u` modulo `2ⁿ`. FREE OF x: holding no `x`; other variables
of `X` may occur.

**The reading.** The router runs in the backed regime (§1). A SIDE of an
equation reads as a form (§1, arithmetic form):
- one arithmetic leaf: its form, the leaf spelled already (§3);
- one decision variable alone: its monomial;
- the complement of either: `−AF − 1`, the complement bridge;
- the terminal `0` as `0`, the terminal `1` — every bit set — as `2ⁿ − 1`,
  any other constant leaf as its value, as the owning algebra answers;
- any other BDD: ONE Boolean atom, the BDD its key — unless a leaf of it
  holds `x`, which HIDES `x` there.

An equation `l = r`, under its `¬` or not, reads as its DIFFERENCE
`p = READ(l) − READ(r)`; an order atom, plain in every phase (§1), reads
side by side as written, nothing crossing `<`. A plain Boolean atom holding
a variable of `X` — inside an order atom or an arithmetic leaf — is keyed by
its BDD under the global order (§1), built as the KEY alone and never
stored in the clause, so its restricts at `x` are read off a BDD, as a
backed side's are.

In each literal conjunct holding `x`, the monomials holding `x` — of `p` for
an equation, of each side for an order atom — give `x` one OCCURRENCE:
- RING-LINEAR: a (¬)equation whose `p = a·x + q`, the monomial `x` the only
  one holding `x`, `q` free of `x` — a RING-LINEAR (DIS)EQUATION of `x`, of
  valuation `v(a)`;
- AFFINE: an order-atom side of form `c·x + r`, `c` odd, `r` free of `x` —
  the affine form `(c, r)`;
- SLOT: a single monomial holding `x`, of an arithmetic leaf or an
  order-atom side, a Boolean atom `g` with every `x` in it at a Boolean
  position — the slot `g`, by its key;
- BOOLEAN SIDE: a (¬)equation each side of which holding `x` is read as one
  Boolean atom (the last case of the side reading) — those sides, by their
  keys, the BOOLEAN SIDES of `x`;
- UNREADABLE otherwise: `x` in a product, under an opaque operator, with an
  even coefficient in an order atom, or hidden.

An occurrence in a negative tree or a binder unit is UNREAD. Substitution
enters both — `∃x(x = τ ∧ φ) ≡ φ[x ← τ]` for any `φ` — and CONVERT
replaces one literal by an equivalent one, so neither reads the other
occurrences. COUNT, RENAME and FM need every occurrence of `x` read: each
draws its conclusion from all of them.

A CANDIDATE is a variable of `X` under an arithmetic operator or in an
order atom anywhere in the part, its trees and units included.
`RE_CHECK(x)` holds when no occurrence of `x` is unreadable and its affine
and slot occurrences carry ONE affine form or ONE slot between them, none
at all included; a candidate failing it is skipped and the pass goes on
with the next. PIVOT ORDER: first the candidates whose every occurrence is
read and ring-linear, the least valuation among their (dis)equations first;
then the rest; ties in content order (§1). In
`3 × x ⊞ y = z ∧ x < w` the pivot is `y`: its substitution leaves `x` one
bound, where pivoting `x` would put `3⁻¹` on `y` inside the order atom.

**The moves**, for a pivot `x`:
- COUNT — every occurrence of `x` read and in one of `k` ring-linear
  disequations `¬(aⱼ·x + qⱼ = 0)`, and `Σⱼ 2^v(aⱼ) < 2ⁿ` (`k < 2ⁿ` when every
  `aⱼ` is odd): the `k` disequations drop and `x` leaves `X`. Each excludes
  the solutions of `aⱼ·x = −qⱼ`, none or `2^v(aⱼ)` values, so for every value
  of the other variables — of `X` or not — some `x` is left.
- SOLVE `e`, a ring-linear equation of `x` of least valuation `v`,
  `p = a·x + q`, `t` the lone-term spelling (§3) of `q`:
  - `v = 0`: substitute `x ← w`, `w` the lone-term spelling of `−a⁻¹·q`;
    `x` leaves `X` — the one-point rule, `e`'s image folding to `T`.
  - `v > 0`, `a = 2ᵛ·u`: conjoin `t·M_v = 0` and substitute
    `x ← R·M_{n−v} ∪ x·M_{n−v}′`, `R` the lone-term spelling of
    `−u⁻¹·(t ≫ v)`. Exact: `2ᵛ·u·x ≡ −t` needs `t·M_v = 0`, and then
    `x ≡ −u⁻¹·(t ≫ v)` modulo `2ⁿ⁻ᵛ`, so `e ⟺ t·M_v = 0 ∧
    (x + R)·M_{n−v} = 0`; the `x` meeting the second conjunct are exactly the
    values of `R·M_{n−v} ∪ y·M_{n−v}′`, the new `x` in `y`'s place. Every
    ring-linear (dis)equation of `x` of valuation `≥ v` loses `x`,
    `aⱼ·(x·M_{n−v}′)` being a multiple of `2ⁿ`; the disequations of
    valuation below `v`, which would lose `x` only in part, are CONVERTED
    first, so the mask lands in Boolean content alone; `x` stays. Skipped
    when `x` has an occurrence in an order atom: the mask would put Boolean
    content into the comparison.
- CONVERT a ring-linear disequation `¬(a·x + q = 0)` of valuation `v`,
  `a = 2ᵛ·u`, `t` and `R` read from its `q` as in SOLVE, into ONE pure
  disequation, `x` at Boolean positions:
  - `v = 0`: `¬(x = R)`, `R` the lone-term spelling of `−a⁻¹·q`;
  - `v > 0`: `¬(t·M_v ∪ (x + R)·M_{n−v} = 0)`. Exact: negating SOLVE's
    equivalence gives `¬(t·M_v = 0) ∨ ¬((x + R)·M_{n−v} = 0)`, and
    `¬(A = 0) ∨ ¬(B = 0) ⟺ ¬(A ∪ B = 0)` in any BA.
- RENAME, every occurrence of `x` read — the renamed slot IS `x`, so no
  binder is added:
  - one affine form `(c, r) ≠ (1, 0)`: substitute `x ← c⁻¹·(x − r)`, spelled
    as a lone term. `x ↦ c·x ⊞ r` is a bijection of the type, so
    `∃x.φ(x) ≡ ∃x.φ(c⁻¹·(x − r))`; every affine occurrence re-spells to `x`,
    the constants distributing (§1), and a ring-linear (dis)equation stays
    one.
  - one slot `s`, every occurrence of `x` a slot or a BOOLEAN SIDE one,
    and every Boolean side `f` FACTORING THROUGH `s`:
    `(f₀ + f₁)·d′ = 0`, `f₀`, `f₁`, `s₀`, `s₁` the restricts at `x`, `d = s₀ + s₁` the bits where `s` reads
    `x` — so `f` reads `x` only where `s` does. Every Boolean term `f`
    holding `x` becomes `f₀ + (x + s₀)·(f₀ + f₁ + d′)`, `s` itself becoming
    `x`, and the CUBE `x·d′ = s₀·s₁` is conjoined. The terms are each
    Boolean side, and each Boolean atom holding `x` of the form of every
    arithmetic leaf and order-atom side, found as the form reads it (§1)
    and taken by its key, never matched against `s`'s spelling: SIMPLIFY_TERM
    is not idempotent. Exact: `s = s₀ + x·d`, so the image `h` of `f` has
    `h(s) = f₀ + x·d·(f₀ + f₁) = f`; `s` takes exactly the values of the
    cube, so `∃x.φ(f(x), …) ≡ ∃x.(cube ∧ φ(h(x), …))`. Skipped when `x`
    has an occurrence in an order atom and `d` is not the terminal `1`: the
    cube is no bound, so FM cannot follow, and SOLVE gains nothing from it.
- FM, every occurrence of `x` read and a BOUND — an order atom one side of
  which is `x` itself, the other free of `x`, or `¬(x = 0)` and
  `¬(x = 2ⁿ − 1)`, the BOUNDARY spellings (§3) of `0 < x` and `x < 2ⁿ − 1`:
  the bounds become `FM_BOUNDS`'s conjunction and `x` leaves `X`.

**The guard on SOLVE.** SOLVE's substitution — `x ← w`, or the mask, whose
witness in a unit's atoms is `R·M_{n−v} ∪ x·M_{n−v}′` — passes the WIDTH
GUARD (§3), `e` its pin, all or nothing as the pin of a bound variable does.
The rewrites to admit are those of every atom that mentions `x` inside a
binder unit of the part, in both passes, and in the SAFE pass also those of
every other atom of the part that mentions `x`. Refused, SOLVE does not
apply: `e` stays as it stands, an equation and so no bound and no
disequation, which leaves `x` to neither FM nor COUNT; the ALL pass CONVERTS
every ring-linear disequation of `x`, as for a variable without an equation.
WHY: on an unrolled program each step's state word solves to the previous
one plus the step's inputs while a sibling word stays under arithmetic, so
the part re-wraps anyway and every step adds a summand to each atom the
substitution reaches. A unit's atoms are always swept again — a unit is
decided wholesale or re-pushed — so a widening there is never free; the ALL
pass is kept only when the part ends fully pure, so its own atoms are
guarded in the SAFE pass alone. A non-ground `t` puts `≫` into `R`, so the
mask never enters a unit; a ground witness always passes, so a substitution
that closes a unit is never refused.

Every atom the step builds stays in the backed regime: an equation's sides
are BDDs, each arithmetic leaf spelled by `NORMALIZE_ARITH` (§3, the backed
rule), never through the plain regime's PIN or TWO SIDES spelling, which
would move an isolated `x` back under `⊞` — `g(x) = z ⊟ y` would become
`g(x) ⊞ y = z`. An order atom stays plain. A substitution is `[x ← t]` (§3),
a compose plus the rewrite inside the leaves (§1), as for `TRY_WITNESS`'s
pins; each move's result is SIMPLIFIED (inv. 6). Every conjunct the step
takes in, and every conjunct it installs after a move, has each leaf of
its backed terms passed through `FUSE_CONSTANTS` (§3): in
`bv[8]`, SOLVE on `x + 5 = 0` substitutes `x ← 251` into `x·{3}′·y = 0`,
and the conjunct installed is `{248}·y = 0`, not `({251}·{3}′)·y = 0`;
into `x·{3}′·(z ⊞ 1)·y = 0` it installs `{248}·(z ⊞ 1)·y = 0`.

**The transaction.** A part that keeps a block variable under arithmetic
goes to tier 2 or to the solver, which would then read the REWRITTEN
arithmetic — an inverse multiplier dense where the original was small, a
mask where there was none — and an open query would re-wrap the rewrite. So
a part keeps the result of every move only when it leaves the step fully
pure: every conjunct holding a variable of `X` is a literal or a negative
tree PURE RELATIVE TO X (§1), or a binder unit the split takes to the
finite side (step 3), with no variable of `X` under arithmetic or in an
order atom.
Otherwise the part is isolated again, from the part as it entered, with the
SAFE moves alone — COUNT, FM, and SOLVE with `v = 0` and
`a ∈ {1, 2ⁿ − 1}` guarded over the whole part — which bring in no new
multiplier, no mask and no atom the width guard refuses. It runs
from the part as it entered: a safe move after an unsafe one may read its
terms.

A part whose variables are not of one arithmetic type, or that holds a
cast, is left as it is: every form here is read at one width.

```
ISOLATE_ARITHMETIC(clause, X, ctx) → (indep, clause, X):
    // Per PART (§6): a move on x touches only the conjuncts holding x, so
    // parts stay apart and each keeps or drops its rewrite alone.
    indep ← an empty SIMPLIFIED_AND_JOIN ; kept ← an empty SIMPLIFIED_AND_JOIN
    for part in PARTS(the conjuncts of clause, X):
        Xp ← X ∩ FV(⋀part), keeping X's order
        if Xp holds no candidate, or is not of one arithmetic type, or part
                holds a cast:
            insert ⋀part into kept ; continue                   // declined
        r ← ISOLATE_PART(⋀part, Xp, ALL, ctx)
        if r is not fully pure (the transaction, above):
            r ← ISOLATE_PART(⋀part, Xp, SAFE, ctx)
        insert r's conjuncts free of X into indep, the others into kept
        if indep or kept decided F: return (F, F, ∅)
    clause ← kept's result
    return (indep's result, clause, X ∩ FV(clause), keeping X's order)

ISOLATE_PART(φ, X, moves, ctx) → formula:
    tried ← ∅                                       // each candidate tried at
    loop:                                           //   most once per pass:
                                                    //   the pass terminates
        for x a candidate COUNT takes:              // first: a substitution
            φ ← COUNT(x, φ) ; X ← X ∖ {x}           //   reaching its disequations
                                                    //   could spoil the count
        if φ ∈ {T, F}: return φ
        x ← the first candidate of X ∖ tried in PIVOT ORDER
        if none: return φ
        tried ← tried ∪ {x}
        if not RE_CHECK(x): continue                // skipped; x stays as it is
        φ, outcome ← ISOLATE_VARIABLE(x, φ, moves)
        if outcome = ELIMINATED: X ← X ∖ {x}        // SETTLED or STUCK: x stays

ISOLATE_VARIABLE(x, φ, moves) → (φ, ELIMINATED | SETTLED | STUCK):
    // Each move at most once, in this order; SAFE skips RENAME and CONVERT.
    if moves = ALL and RENAME applies to x: φ ← RENAME(x, φ)
    refused ← false
    if x has a ring-linear equation:
        e ← one of least valuation v, first in content order ; p = a·x + q
        if v = 0 and (moves = ALL or a ∈ {1, 2ⁿ − 1}):
            if the guard on SOLVE admits it (above):
                return (SOLVE(e, φ), ELIMINATED)
            refused ← true
        if v > 0 and moves = ALL and x is in no order atom:
            if the guard on SOLVE admits it:        // decided before CONVERT
                φ ← CONVERT every ring-linear disequation of x of
                        valuation < v
                φ ← SOLVE(e, φ)                     // the mask; x stays
            else: refused ← true
    if moves = ALL and (x has no ring-linear equation or refused):
        φ ← CONVERT every ring-linear disequation of x
    if FM applies to x: return (FM(x, φ), ELIMINATED)
    if x is under no arithmetic operator and in no order atom:
        return (φ, SETTLED)
    return (φ, STUCK)
```

```
FM_BOUNDS(lowers, uppers):
    // A LOWER bound ℓ: ℓ < x (strict) or ¬(x < ℓ) (non-strict); an UPPER υ:
    // x < υ (strict) or ¬(υ < x) (non-strict). ¬(x = 0) is the strict lower
    // 0, ¬(x = 2ⁿ − 1) the strict upper 2ⁿ − 1; CONSTANT RIGHT's
    // ¬(x < c ⊞ 1), the spelling of c < x (§3), is the non-strict lower
    // c ⊞ 1. Some x exists iff every lower end lies at or below every upper
    // end — over the unsigned order, a conjunction over the pairs, no case.
    PAIR(ℓ, υ):
        ℓ < x,     x < υ        ↦   ℓ < υ ∧ ℓ ⊞ 1 < υ   // ℓ < υ guards the
                                                         //   wrap of ℓ ⊞ 1
        ¬(x < ℓ),  x < υ        ↦   ℓ < υ
        ℓ < x,     ¬(υ < x)     ↦   ℓ < υ
        ¬(x < ℓ),  ¬(υ < x)     ↦   ¬(υ < ℓ)
    LONE, when the other side has no bound:
        ℓ < x  ↦  ℓ < 2ⁿ − 1        x < υ  ↦  0 < υ        non-strict  ↦  T
    return ⋀ PAIR(ℓ, υ) over every lower ℓ and upper υ, or ⋀ LONE over the
           one side present — each atom through SIMPLIFY_ATOM (§3)
```

### Finite (pure Boolean)

The pure side of the router, the table's finite row. It also takes the
accepted LINEAR conjuncts, which force tier 2 (router intro).
Everything through one negative is the atomless mathematics — exact in EVERY
BA — and finiteness is consulted only at tier 2, exactly where atomlessness
would have been: invariant 1's two sites stay two.

Tier-1 exactness (one negative, ANY BA): `∃X.(f=0 ∧ g≠0) ≡ ∀_X f=0 ∧
∃_X f′g ≠ 0`. One variable, under `f₀f₁ = 0`: the witness `x = f₀ ∪ f₁′g₁` has
`f(x) = 0` and `g(x) ≥ f₁′g₁`, and `x = f₀` has `g(x) ≥ f₀′g₀` — one of the two
is nonzero whenever `∃ₓ(f′g) = f₀′g₀ ∪ f₁′g₁ ≠ 0`. A block by induction, the
intermediate factor collapsing under the absorption `∃_y(f′g) ≤ ∃_y f′ =
(∀_y f)′`. Competition for atoms needs a SECOND negative — the type-table row:
`bv[1]`, `∃x(x≠0 ∧ x′≠0)` is F while both single-negative conditions hold.
A FLAT negative tree (§1) under the squeeze is tier-1 material too: `∃X`
distributes over its ∨, every disjunct is a one-negative clause, and `pos`
factors out — `pos ∧ ⋁ᵢ cond(gᵢ)`. A NESTED tree's tier-1 material is
exactly its root's literal members: a DNF clause picks one member at every
∨ and all members at every ∧, so it holds one literal iff it is a literal
member at the root. Every other DNF clause holds two or more negatives, and
so does every DNF clause of two or more negative conjuncts — flattening
could never turn tier-2 material into tier-1 material, which is why a tree
is never flattened. What does turn it is a variable for which the negatives do
not compete (`TRY_COMMON_CHOICE`, §6): it leaves by the same mathematics
however many negatives hold it.

```
ELIMINATE_PURE_FINITE_CLAUSE(clause, X, ctx):
 1. // opaque? = the atomless step-1 condition plus arithmetic holding a
    // variable of X — an X-free one is a leaf (PURE RELATIVE TO X, §1) — MINUS
    // binder units with recursively pure bodies and MINUS LINEAR conjuncts
    // the guard accepts, both swallowed into the tier-2 query (§4). A no-op
    // when called from the router, whose split already guarantees it.
    frozen, clause, X ← FREEZE_OPAQUE_COMPONENTS(clause, X, opaque?)
    if X = ∅: return frozen
 2. f, comps, negatives, clause ← SQUEEZE(clause, X, ctx)
    negatives, clause, X ← SUBSUME_NEGATIVES(f, clause, X, ctx)
    //   modulo the whole f: the strongest test; a variable subsumption drops
    //   from X sat in no positive, so comps stand
    if X = ∅: return SIMPLIFIED_AND_JOIN(frozen, clause)
 3. pos ← POSITIVE_CONDITION(comps, ctx)  // exact in ANY BA (thm:boole-const
    if pos = F: return F                  //   per component); implied by the
                                          //   clause, so F here decides even
                                          //   before tier 2
 3′. r ← HORN_PARTS(clause, X, comps, ctx)            // the parts the atomless
    if r ≠ ⊥: return SIMPLIFIED_AND_JOIN(frozen, pos, r)   //   rule answers
 4. if clause holds no binder unit, no LINEAR conjunct, and at most one
        negative conjunct, that one a literal or a FLAT tree:
        // Tiers 0–1 — the shared pos/neg emission, exact here by the tier-1
        // lemma (intro above). A binder unit or a LINEAR conjunct forces
        // tier 2: the clause does not factor around it.
        if negatives = ∅: return SIMPLIFIED_AND_JOIN(frozen, pos)
        neg ← SIMPLIFIED_OR_JOIN(NEGATIVE_CONDITION(g, comps, X, ctx)
                                 : ¬(g = 0) a literal of the one negative)
        if neg = F: return F
        return SIMPLIFIED_AND_JOIN(frozen, pos, neg)
 4′. if clause holds no binder unit, no LINEAR conjunct, and exactly one
        negative conjunct, a NESTED tree t with literal members L ≠ ∅ and
        non-literal members T′ at its root:
        // The middle tier: the root's literal members are the tree's whole
        // tier-1 material (intro above) and are decided exactly; the rest
        // stays ONE query and, undecided, ONE unit. Exact:
        //     ∃X(f=0 ∧ (⋁L ∨ ⋁T′)) = ⋁_L ∃X(f=0 ∧ ℓ) ∨ ∃X(f=0 ∧ ⋁T′),
        // and the second disjunct implies pos.
        r ← an empty SIMPLIFIED_OR_JOIN
        for ¬(g = 0) in L:
            insert NEGATIVE_CONDITION(g, comps, X, ctx) into r
        if r not decided T:
            insert FINITE_TIER2(clause with ⋁T′ in t's place, X, ctx) into r
        return SIMPLIFIED_AND_JOIN(frozen, pos, r's result)
 5. return SIMPLIFIED_AND_JOIN(frozen, pos, FINITE_TIER2(clause, X, ctx))
                                          // pos: the queries below drop the
                                          //   parts it already decides

HORN_PARTS(clause, X, comps, ctx) → formula | ⊥:              // modulo pos
    // ∃X distributes over the PARTS (§6) of the clause, so each part takes the
    // tier-1 lemma (intro above) on its own: several negatives that share no
    // variable — the settle move's sub-blocks (§6), linked through outer
    // variables alone — are each a one-negative clause. What no part answers
    // goes back to the tiers 4–5, which then see it alone.
    acc ← an empty SIMPLIFIED_AND_JOIN ; rest ← ∅
    for part in PARTS(the conjuncts of clause, X) holding a
            non-positive conjunct:
        r ← HORN_PART(part, comps, ctx)
        if r = ⊥: rest ← rest ∪ part
        else:     insert r into acc ; if acc decided F: return F
    if rest is every such part: return ⊥
    insert ELIMINATE_PURE_FINITE_CLAUSE(rest, X ∩ FV(rest), ctx) into acc
    return acc's result

HORN_PART(part, comps, ctx) → formula | ⊥:
 1. if part's only non-positive conjunct is ONE negative, a literal or a FLAT
        tree:                                    // tier 1, the part's own
        return SIMPLIFIED_OR_JOIN(NEGATIVE_CONDITION(g, comps, X_part, ctx)
                                  : ¬(g = 0) a literal of the one negative)
 2. return ELIMINATE_UNCONTESTED(part, X_part, ctx)

ELIMINATE_UNCONTESTED(clause, X, ctx) → formula | ⊥:
    if clause is one (¬)equation with a BDD-backed side, term h,
       and LEAF_FV(h) ∩ X = ∅:
        return DISCHARGE(∃X.⋀clause, ctx)
    // The common choice (§6): several negatives, or a unit, a LINEAR or an
    // arithmetic conjunct beside them, but no competition for x and x in none
    // of the last three. The rest starts afresh, so a clause can reach tier 1
    // on the way, and a query is asked with fewer variables.
    φ ← ⋀clause ; X′ ← X
    for x in X:                       // one pass, each on what the last left
        r ← TRY_COMMON_CHOICE(x, φ, X′, ctx)
        if r ≠ ⊥: φ ← r ; X′ ← X′ ∖ {x}
    return ⊥ if X′ = X else ELIMINATE_BLOCK(φ, X′, ctx)

FINITE_TIER2(clause, X, ctx) → formula:
    // Tier 2 — two or more negatives in every DNF clause (several negative
    // conjuncts, or a nested tree's non-literal members), a swallowed
    // binder unit, or a LINEAR conjunct. NP-complete even closed, so
    // the tier never expands the formula 2^k ways: on a closed query the
    // solver and one shared BDD sweep take turns (inside DECIDE_FINITE),
    // then surrender. A negative tree blasts
    // as written: BIT_BLAST is compositional.
    // ONE QUERY PER PART. A query needs only what its non-positive
    // material touches: split the clause by PARTS (§6) over ALL its
    // conjuncts into variable-disjoint parts, then
    //     ∃X ⋀_parts = ⋀_parts ∃X_part. part                   — any BA
    // and a part holding positives alone is ∃X_part(⋀F = 0) = its own pos
    // atoms (thm:boole-const), emitted by the caller already — so it is
    // dropped; every other part is one query over its own variables, and
    // an undecided one re-wraps as its own, smaller unit. This is
    // NEGATIVE_CONDITION's absorption rule applied to a query instead of
    // a literal: a nested tree's non-literal rest, or several negative
    // conjuncts, touch only some components, and the untouched ones never
    // enter the blast. ∀Z distributes over ∧, so the per-part closings
    // lose no validity; unsatisfiability does not distribute — two open
    // parts may share free variables satisfiable only under incompatible
    // assignments. That F is found when an enclosing block closes the
    // re-wrapped survivors and decides the closed query, at the top level by
    // DECIDE_LEFTOVERS (§3).
    acc ← an empty SIMPLIFIED_AND_JOIN
    for part in PARTS(the conjuncts of clause, X) holding a
            non-positive conjunct, smallest first:
        r ← FINITE_QUERY(⋀part, X ∩ FV(⋀part), ctx)
        insert r into acc
        if acc decided F: break                          // eager F (inv. 7)
    return acc's result

FINITE_QUERY(clause, X, ctx) → formula:
    q ← ∃X.clause
    if q is closed:
        r ← DECIDE_FINITE(q, ctx)
        if r ≠ unknown: return r
        clause ← FOLD_SMALL_UNITS(clause, ctx)           // §6
        return REWRAP(clause, X ∩ FV(clause))            // inv. 3
    // Open: close the free variables Z both ways — detection only, the solver
    // path's shape. Sound and still readable: every variable in a pure or
    // LINEAR clause's terms has a finite type, read at its width (inv. 2).
    // A literal of another type sits in a mixed tree (§1), which the push
    // never hands the leaf, or in a unit, which the router freezes (step 1).
    // The closing needs every member of Z a variable; a capture has no
    // binder, so a Z holding one is not closed and the query is undecided.
    r ← DECIDE_FINITE_OPEN(q, ctx)             // T: q valid, F: q unsat
    if r ≠ undecided: return r
    clause ← FOLD_SMALL_UNITS(clause, ctx)
    return REWRAP(clause, X ∩ FV(clause))
    // Open and undecided: re-wrap and wait for an enclosing block to close —
    // and then decide — the unit (§4), or for DECIDE_LEFTOVERS (§3) at the
    // top level. Exact open elimination (Hall's theorem
    // on the negatives' coefficient minterms; ch. 2 §Distinct Representatives,
    // thm:main-ineq) is deliberately not used: 2^k-governed, and its
    // cardinality conditions leave the pure fragment (popcount arithmetic).
```

**The blast.** A finite type `τ` of width `n` (§1) is the powerset algebra of
its `n` atoms `a₁ … aₙ`, and `u ↦ (a₁ ≤ u, …, aₙ ≤ u)` is a BA isomorphism
`τ ≅ bool^n`: every PURE
operation acts per bit, and no operation couples two bit positions — the same
coordinatewise-ness whose failure under arithmetic (a carry couples bits)
drives the router's split. `BIT_BLAST` rides the isomorphism compositionally —
terms, atoms, connectives, quantifiers — so `q` holds in `τ` iff its blast
holds as a QBF over `bool`: soundness is inherited from the isomorphism, not
argued per case. LINEAR operators (§1) couple positions only through the
weights the type declares — `aᵢ` of weight `2^(i−1)`, arithmetic unsigned
mod `2ⁿ`, a cast between two finite types keeping the unsigned value mod
the target's `2ⁿ` — so their bits are computed exactly by `LINEAR_ARITHMETIC_TO_BA`
(below), and their soundness rests on that reading.

```
BIT_BLAST(φ) → QBF over two-valued variables:
    // ⟦t⟧ᵢ ≜ "bit i of t", i = 1..n, n the width of type(t); per variable x,
    // n two-valued variables x⁽ⁱ⁾ ≜ (aᵢ ≤ x), n the width of x's type, the
    // first w(x) fresh and the rest F (NARROWING, below)
    // — slice i holds bit i of every variable that wide. Bits of variables
    // and constants are read against ONE atom enumeration per type — mixing
    // two enumerations within a blast misaligns coordinates.

    // Terms — coordinatewise, which is the whole translation:
    ⟦x⟧ᵢ = x⁽ⁱ⁾, F for i > w(x)      ⟦c⟧ᵢ = bit i of the constant c
    ⟦s · t⟧ᵢ = ⟦s⟧ᵢ ∧ ⟦t⟧ᵢ           ⟦s ∪ t⟧ᵢ = ⟦s⟧ᵢ ∨ ⟦t⟧ᵢ
    ⟦t′⟧ᵢ    = ¬⟦t⟧ᵢ                 ⟦s + t⟧ᵢ = ⟦s⟧ᵢ ⊕ ⟦t⟧ᵢ
    ⟦∀ₓt⟧ᵢ = ⟦t⟧ᵢ[x⁽ⁱ⁾←F] ∧ ⟦t⟧ᵢ[x⁽ⁱ⁾←T]     // functional-quantifier terms are
    ⟦∃ₓt⟧ᵢ = ⟦t⟧ᵢ[x⁽ⁱ⁾←F] ∨ ⟦t⟧ᵢ[x⁽ⁱ⁾←T]     //   cofactor meets/joins — pure,
                                     //   and slice i sees only x's bit i; a
                                     //   block ∀_X/∃_X iterates per variable
                                     //   of X
    // LINEAR operators — not coordinatewise, so the whole vector
    // ⟦t⟧ = (⟦t⟧₁ … ⟦t⟧ₙ) goes in and comes out:
    ⟦op(t₁, …)⟧ = LINEAR_ARITHMETIC_TO_BA(op, ⟦t₁⟧, …)

    // Atoms — the GENERAL form: a swallowed unit's body is not zero-normalised
    // (SQUEEZE rewrites only the clause it was handed), so l = r
    // may not be assumed to be zero form; f = 0 is the special case ⋀ᵢ ¬⟦f⟧ᵢ.
    l = r   ↦   ⋀_{i=1..n} ( ⟦l⟧ᵢ ↔ ⟦r⟧ᵢ )       // n the width of the atom's type
    s < t   ↦   LINEAR_ARITHMETIC_TO_BA(<, ⟦s⟧, ⟦t⟧)       // a LINEAR atom

    // Connectives ¬/∧/∨ map unchanged, atoms rewritten in place. There is NO
    // ≠ case: ¬(g = 0) is a formula-level ¬ (inv. 4), and De Morgan alone
    // gives ¬⋀ᵢ¬⟦g⟧ᵢ = ⋁ᵢ⟦g⟧ᵢ — the "linearly many equations" of the n-fold
    // expansion appear as n branches of ONE shared BDD, never as n formula
    // copies. Equalities decompose per bit; the negatives' ⋁ᵢ all read the
    // SAME existential bits — that shared coupling IS the k ≥ 2 competition.
    ∃x.ψ   ↦   ∃x⁽¹⁾ … ∃x⁽ʷ⁾. BIT_BLAST(ψ)     // w = w(x); ∀x dually;
                                     //   nesting kept.
                                     //   Exact with no guard formulas: every
                                     //   bit assignment IS an element of bv[n],
                                     //   and a narrowed bit drops only values
                                     //   that make the body F (∃) or T (∀)

    anything else ↦ FAIL             // arithmetic or an order atom outside
                                     //   the guard's LINEAR set, a reference:
                                     //   here a routing bug — the
                                     //   coordinatewise rules would be
                                     //   SILENTLY WRONG, so never approximate.
                                     //   FAIL aborts the call: it marks the
                                     //   call failed and taints (§1, cache
                                     //   scope), the sweep stops, nothing is
                                     //   recorded, ASK is not asked, and
                                     //   ANTI_PRENEX returns an error (§3).
                                     //   It is NOT `unknown` — mapping it
                                     //   there would mask the bug as a sound
                                     //   re-wrap
```

**Narrowing.** The blast reads a bound variable `x` of width `n` at a WIDTH
`w(x) ≤ n`: its bits above `w(x)` are `F` and get no variable, and the
carries, borrows and comparisons over them fold where
`LINEAR_ARITHMETIC_TO_BA` meets constant operands. A SCOPE of `x` is one
formula binder of `x` in `q`, its BODY what the binder's run of same-kind
binders quantifies (`DECIDE_FINITE`). A BOUND on `x` is a literal whose
other side is a constant of `x`'s type: `x < k` gives the width `BL(k − 1)`,
`0` for `k = 0`, and `¬(c < x)` the width `BL(c)` — `BL(v)` the bit length
of `v`, `BL(0) = 0`. A scope's width is the least one given by

    ∃:  a bound among the body's conjuncts — the body itself unless an ∧;
    ∀:  a disjunct of the body — the body itself unless an ∨ — whose
        complement is a bound: ¬(x < k) or c < x;

and `n` when none does; a bound anywhere else is not read. `w(x)` is the
greatest width over `x`'s scopes — sibling scopes sharing an id share its
bits (§3, `CANONICALISE_BINDER_IDS`) — and `n` when `x` is also a
functional-quantifier subscript of `q` or a binder of `DECIDE_FINITE_OPEN`'s
run `Z`. Exact: in each scope a value `x ≥ 2^{w(x)}` falsifies the ∃
conjunct or satisfies the ∀ disjunct, so the body is `F` under ∃ and `T`
under ∀ there and the quantifier loses nothing without it. `Z` keeps `n`:
`B` answers both closings, and a bound would decide one of them alone. The
formula is never rewritten; the key, a re-wrap and `ASK` stay word-level.

```
LINEAR_ARITHMETIC_TO_BA(op, operands) → the result's bits:
    // The conversion: one LINEAR operator as Boolean operations on its
    // operands' bit vectors, read through the weights the type declares
    // (above) — the solver's reading too. Exact, so the sweep stays COMPLETE
    // on the fragment; no helper variable reaches the formula, and a
    // constant operand is its bit vector.
    s ⊞ t:    rᵢ = sᵢ ⊕ tᵢ ⊕ cᵢ,   c₁ = F,  cᵢ₊₁ = maj(sᵢ, tᵢ, cᵢ)
                                     // cₙ₊₁ dropped: mod 2ⁿ
    s ⊟ t:    rᵢ = sᵢ ⊕ tᵢ ⊕ bᵢ,   b₁ = F,  bᵢ₊₁ = maj(¬sᵢ, tᵢ, bᵢ)
    t ≪ k:    rᵢ = tᵢ₋ₖ for i > k, F otherwise          // k ≥ n gives 0
    t ≫ k:    rᵢ = tᵢ₊ₖ for i ≤ n − k, F otherwise
    c × t:    ⊞ of t ≪ (j − 1) over the set bits j of c
                                     // the same vector through c's signed
                                     //   digits (non-adjacent form), ⊟ for a
                                     //   negative one: fewer adders
    t / c, t % c:   the bits of ⌊t / c⌋ and of t − c·⌊t / c⌋ over the
                    integers — c ≠ 0, the guard declines c = 0, whose
                    meaning stays the solver's
                                     // c = 2ᵏ: q = t ≫ k, r = t · (2ᵏ − 1)
    min(s, t): rᵢ = (s < t) ? sᵢ : tᵢ        max(s, t): rᵢ = (s < t) ? tᵢ : sᵢ
    (τ) t:    rᵢ = tᵢ for i ≤ m, F otherwise, i = 1..n   // t of width m, τ of
                                     //   width n: low bits kept, zero-extended
    s < t:    ⋁ₖ ( ¬sₖ ∧ tₖ ∧ ⋀_{j>k} (sⱼ ↔ tⱼ) )      // one bit, unsigned
```

```
DECIDE_FINITE(q, ctx) → T | F | unknown:
    // q: CLOSED, pure or LINEAR, every variable of a finite type, read at its
    // own type's width, narrowed by its bounds (NARROWING).
    // BIT_BLAST(q) is a QBF; one BDD sweep decides it: abstract each block's
    // bits (∃ = ∨ of cofactors, ∀ = ∧) innermost-out, as early as the body
    // allows, so intermediates stay small — alternation depth (§4) is just
    // repetition. A run of same-kind binders is abstracted in one pass. Over
    // a junction the bits leave while the body is built: ∀ over ∧ and ∃ over
    // ∨ distribute, each member abstracted alone; ∃ over ∧, and ∀ over ∨
    // dually, is a RELATIONAL PRODUCT — members sharing no block bit stay
    // apart, the rest are conjoined one at a time in an order that keeps few
    // block bits open, and a bit is abstracted as soon as no member left
    // holds it. Elsewhere a block's bits leave once its sub-BDD is built.
    // The closed query's outermost run needs only whether the product is
    // nonzero, which the plain conjunction answers too: the two race under a
    // node budget that grows each round, the first to finish deciding — a
    // tight conjunction is small whole and large in projections, a loose one
    // the other way round. COMPLETE on this fragment; `unknown` arises only from the
    // node budget and the time limit (§3). The BDD is propositional, NOT
    // §1's term BDD: the blast is syntactic from q. Pure content never mixes
    // indices (BIT_BLAST), so its matrix is a
    // Boolean combination of n single-index slices — slice-major variable
    // order keeps the equalities' ⋀ᵢ linear; the negatives' ⋁ᵢ is
    // the honest exponential (inv. 8) behind ctx.qbf_node_max. LINEAR content
    // mixes them: a carry or a comparison stays one bit wide in slice-major
    // order, while a shift by k and a constant multiplier or divisor c widen
    // the sweep by about 2ᵏ and c — what the guard estimates (§9).
    // TWO ENGINES decide q, and they blow up on different instances: the
    // sweep, and ASK — q holds no arithmetic beyond LINEAR, so ASK poses
    // the owner's decision for LINEAR content. They TAKE TURNS, the solver
    // first: where it can answer at all it mostly answers at once.
    //   solver turn i:  ctx.solver_turns[i]; past the list, six times
    //                   turn i−1; the algebra's own bound (§3) ends a
    //                   turn that would pass it, and that turn is its last
    //   sweep slice i:  five times solver turn i
    // A solver turn is one ASK, begun afresh: a decision cannot be
    // resumed. The sweep is ONE sweep, which keeps its state from slice to
    // slice. An engine GIVES UP when it cannot answer: the solver on an
    // `unknown`, or after its last turn; the sweep at ctx.qbf_node_max.
    // The other then runs on alone — the sweep to its end or its budget,
    // the solver for one ASK under the algebra's own bound.
    k ← CANONICALISE_BINDER_IDS(FUSE_CONSTANTS(FINISH_TERMS(q)))   // ASK's key
    if ctx.qbf_memo[k] exists: return ctx.qbf_memo[k]
    if ctx.solver_memo[k] = sat:   return T   // constant before exponential
    if ctx.solver_memo[k] = unsat: return F   //   (inv. 8): an earlier
                                              //   verdict decides without
                                              //   either engine; a cached
                                              //   `unknown` means the
                                              //   solver gave up on k
    solver ← gave up if ctx.solver_memo[k] = unknown, else in play
    turns ← solver in play and ctx.solver_turns is not empty
                                     // no turns: the sweep first, the solver
                                     //   after it gave up
    S ← the BDD sweep over BIT_BLAST(q), budgeted by ctx.qbf_node_max,
        not yet begun
    for i = 0, 1, …:
        if turns:
            a ← ASK(q, ctx, LINEAR, turn i)          // cached in solver_memo
            sat ⇒ return T ; unsat ⇒ return F        //   under ITS flush rule
            unknown, or out of time at the algebra's own bound ⇒
                solver gave up ; turns ← no
        run S on — for slice i while there are turns, to its end otherwise
        if S ended with r ∈ {T, F}:
            ctx.qbf_memo[k] ← r ; return r           // mathematical truth —
                                                     //   never flushed (§1)
        if the budget stopped S:                     // the sweep gave up
            if solver in play:
                a ← ASK(q, ctx, LINEAR)              // alone, no turn
                sat ⇒ return T ; unsat ⇒ return F
            break
    // Both gave up, nothing decided: a taint source (§1, cache scope). If
    // the algebra's own bound ended the solver's last turn, the algebra's
    // message of it is kept now, as ASK keeps a cut-off's (§3). A check
    // point that stops the call ends the loop wherever it stands (§3).
    ctx.taint_count ← ctx.taint_count + 1 ; return unknown
```

```
DECIDE_FINITE_OPEN(q, ctx) → T | F | undecided:
    // q: OPEN in Z = FV(q), otherwise as DECIDE_FINITE's. ONE PROJECTION
    // answers both closings: the sweep of ∀Z.q with Z's bits left free
    // builds B(Z), the BDD of q itself — whatever q's shape: a junction is
    // built whole, as the relational product or the conjunction of its
    // members, its own block's bits abstracted and Z's kept — and then
    // ∀Z.q holds iff B = 1 and ∃Z.q iff B ≠ 0. No closing sweeps on its own.
    kA ← CANONICALISE_BINDER_IDS(FUSE_CONSTANTS(FINISH_TERMS(∀Z.q)))
    kE ← kA with its Z binders flipped    // canonical: ids depend on depth
                                          //   alone
    // DECIDE_FINITE's table reads, per key: qbf_memo, then a sat/unsat
    // entry of solver_memo; a cached `unknown` stays a miss.
    if kA reads T: return T
    if kE reads F: return F
    if kA reads F and kE reads T: return undecided
    B ← the BDD sweep over BIT_BLAST(kA), Z's bits free and unnarrowed,
        budgeted by ctx.qbf_open_node_max
    if B was built:                       // mathematical truths — never
        ctx.qbf_memo[kA] ← (B = 1)        //   flushed (§1)
        ctx.qbf_memo[kE] ← (B ≠ 0)
        B = 1 ⇒ return T ; B = 0 ⇒ return F ; else return undecided
    // The budget stopped B: no ASK. The enclosing block that closes the
    // re-wrap decides it, through DECIDE_FINITE and its ASK; at the top
    // level DECIDE_LEFTOVERS (§3) closes it once more, with no ASK.
    ctx.taint_count ← ctx.taint_count + 1   // ONE taint source per query: the
    return undecided                        //   one stopped sweep is its one
                                            //   budget hit (§1, cache scope)
```

### Non-ABA ω-categorical

A variable of such a type denotes a POINT of an ω-categorical structure — a
dense linear order, for one — not an element of a Boolean algebra, so no
shared helper reaches it: `∃x(x = c)` holds only when `c` is a point. The
owning theory eliminates one variable at a time, asked about a variable `x`
and `ψ`, the conjuncts that mention it: `QE(x, ψ)` decides `∃x.ψ` for EVERY
value of the other variables, or answers undetermined; `QE_RESIDUAL(x, ψ)`
gives a quantifier-free formula equivalent to `∃x.ψ`, or none. Nothing is
frozen: a conjunct the theory cannot read — a reference, a surviving binder —
makes it decline, and the variable keeps its binder.

```
ELIMINATE_OMCAT_CLAUSE(clause, X, ctx):
    // The theory reads ψ in FINISH_TERMS' spelling, then FUSE_CONSTANTS'.
 1. // Existentials commute: drop, in any order and until none drops, every
    // variable the theory decides outright. A variable two-sided between
    // others is one-sided once they are gone.
    repeat until no variable is dropped:
        for x in X:
            ψ ← ⋀ { c ∈ clause : x ∈ FV(c) }
            if ψ ≠ ∅ and QE(x, ψ) = F: return F
            if ψ = ∅ or QE(x, ψ) = T:  drop x, and ψ from clause
 2. for x in X, innermost first:
        ψ ← ⋀ { c ∈ clause : x ∈ FV(c) } ; if ψ = ∅: continue
        QE(x, ψ) = F:             return F
        QE(x, ψ) = T:             drop ψ from clause
        r ← QE_RESIDUAL(x, ψ) ≠ ⊥: replace ψ by r, in NNF and
                                     NORMALIZE_OPERATORS' spelling (inv. 4)
        else:                     replace ψ by REWRAP(ψ, {x})   // inv. 3
        // An outer variable meets a re-wrap as a conjunct the theory does
        // not read, so the surviving binders nest in X's order.
 3. return SIMPLIFIED_AND_JOIN(clause)
```

---

## 8. Termination

THE MEASURE of a push key `(φ, X)` is lexicographic: `|X|`, then THE SUM
`Σ|c|₈` over the top-level disjunctive conjuncts `c` of `φ` (a non-conjunction
is its own one conjunct: an ∨-node counts whole, anything else 0), then
`|φ|₈`. `|·|₈` is §1's `|·|` with negation free, `|¬ψ|₈ = |ψ|₈`: a literal
counts 1.

NO GROWTH AT AN EDGE: `SIMPLIFY` never raises the count of anything it
rewrites. Equality propagation rewrites TERMS alone — inside atoms,
reference arguments and units — and an atom, a reference and a temporal
operator count 1 whatever their terms (§1); `SIMPLIFY_ATOM` hands back an
atom or folds it to a constant, never reshaped (§3); the path sweep and the
hooks only remove nodes, and neither pass builds a connective. So a pin —
top-level or nested, chained or not — can enlarge terms but no count, and
the case-edge, arm-edge and factoring-edge `SIMPLIFY` leave every conjunct
at or below the count its construction gave it. Nor does the sum grow: a
disjunctive conjunct the sweep collapses leaves only disjunctions that lay
inside it.

| edge | measure |
|---|---|
| `PUSH_BLOCK` key canonicalisation | the stripped remainder is a proper sub-conjunction at no higher sum, and the strip fires at most once per chain — the remainder holds no X-free conjunct |
| `PUSH_OVER_DISJUNCTION`, `PUSH_OVER_CONJUNCTION` scope narrowing | a disjunct lowers the sum — its own disjunctive conjuncts lie inside it, below the disjunction's count; one part of the split is a proper sub-conjunction at no higher sum; the settle move strictly shrinks `X`; its replacement may hold one positive per component and a negative tree over the remaining variables (§7), conjuncts like any other to the smaller block |
| the common choice (§6) | `X` strictly shrinks: the result holds no `x`; the images are literals in the literals' places, so no count grows |
| `TRY_FAST_PATHS` (2a, 2b) | leaves: both go straight to `ELIMINATE_BLOCK` — 2a's as one clause `⋀P ∧ l` per negative leaf plus the one clause `⋀P` — never back into `PUSH_BLOCK` |
| the inward move (§6) | twice `X` strictly shrinks: `{x}` against a larger `X` — another ∨-conjunct meets it, and holds no `x` — and then `X ∖ {x}` |
| the witness and case-witness steps (§6) | `X` strictly shrinks — the pin or case pin deletes its binder before re-entry; the residual it leaves is free of that binder |
| the shared-disjunct step (§6) | the sum, at unchanged `|X|`: the `k ≥ 2` disjunctive conjuncts holding `d` become ONE, `d ∨ (r₁ ∧ … ∧ rₖ)`, which lowers the sum by `(k−1)·|d|₈` at least; the joins only fold, and the factoring-edge `SIMPLIFY` grows nothing (the measure, above) |
| `TRY_DECOMPOSE`, binary arms (§6) | the sum, at unchanged `|X|` — `|X|` strictly smaller in a pin atom's T-arm, whose binder is substituted away: both arms lose every occurrence of every spelling of the atom's key (§1), so each disjunctive conjunct carrying one strictly shrinks as the constant folds away, the others are untouched, and the guard is a literal, adding nothing to the sum — one-signed, invisible to the both-signs census; the arm-edge `SIMPLIFY` grows nothing (the measure, above) |
| `TRY_DECOMPOSE`, a guard unit's arms (§6) | the sum, at unchanged `|X|`: the unit and its `neg` sit in two different junctions, and in each arm every junction holding either folds to a constant or loses the group, so each disjunctive conjunct carrying one strictly shrinks or drops and the others — the copies the licence weighs — are untouched. A guard conjoined as an ∨ adds its count, but its own occurrence takes more: an ∨-junction holding it folds to `T` and drops a conjunct strictly containing the group, an ∧-junction loses it with its spine node. The guard and its `neg` are X-free and leave through `PUSH_BLOCK`'s strip, so the unit census never meets them again; the arm-edge `SIMPLIFY` grows nothing (the measure, above). A split the licence refuses is no edge: the ladder goes on to `EXPAND` |
| `TRY_DECOMPOSE`'s fold (§6) | the sum, at unchanged `|X|`: a candidate `FOLD_DECIDED` proves `F` is folded, not decomposed, every occurrence of every spelling of the atom's key erased — each disjunctive conjunct carrying it strictly shrinks, no arm |
| `EXPAND` | the sum, at unchanged `|X|`: each case drops `D` and gains only disjunctions lying properly inside ONE member — together smaller than `D` — and no complement of another case; the pending disjuncts `S ∖ {D}` are carried untouched, and the case-edge `SIMPLIFY` builds no disjunction node and grows none (the measure, above). A member proven `T` drops `D` outright. The surviving-binder exit and the case budget re-wrap `ψ`, deciding a closed re-wrap by one closed query, and recurse no further: they only cut the case loop short |
| `FOLD_SMALL_UNITS` (§6) | the unit size: each `PROCESS_NODE` runs on a unit of at most `guard_size_max` nodes, and a fold inside it reaches only units strictly inside that one — the nesting is shallower than `guard_size_max` |
| `ELIMINATE_BLOCK` pre-steps | `X` shrinks, an X-free conjunct is hoisted, or the clause is decided |
| `ELIMINATE_FINITE_CLAUSE` (router) | `ISOLATE_ARITHMETIC` first: at most two passes per part, each candidate tried at most once per pass and each of its moves at most once — rewrites, no recursion; then one guard test per conjunct — no rewrite, no recursion — then two variable-disjoint sub-clauses, each handed to its engine exactly once; no re-entry into the push |
| `ELIMINATE_OMCAT_CLAUSE` | each variable leaves `X` once — dropped, decided, eliminated into its residual or re-wrapped; step 1 repeats only while it drops one; no re-entry into the push |
| swallowed binder units (`ELIMINATE_PURE_FINITE_CLAUSE`, `SOLVE_ARITHMETIC`) | a unit is decided wholesale or re-wrapped, never opened; each enclosing block makes exactly one attempt on it (one post-order pass, §4) — no fixpoint across blocks |
| `DECIDE_LEFTOVERS` (§3) | no recursion edge: one walk of the result's formula level, then one closed decision per closed unit, one `DECIDE_FINITE` or `DECIDE_FINITE_OPEN` per group of units and one ground decision per piece; it never re-enters the push |
| `FUSE_CONSTANTS` (§3) | no recursion edge: one walk over the plain terms it is handed, each node once; an atom it rebuilds passes the construction hooks, and it never re-enters the push |
| `HORN_PARTS`, `ELIMINATE_UNCONTESTED` | a part answered by tier 1 is a leaf; the common choice re-enters `ELIMINATE_BLOCK` over a strictly smaller block; what is left re-enters the pure finite method with a part less |
| `FINITE_TIER2` | one query per variable-disjoint part of the clause — rewrites, no recursion; each part decided or re-wrapped exactly once |
| `DECIDE_FINITE` | one syntactic `BIT_BLAST` pass and one BDD sweep over a finite bit set, budgeted by `ctx.qbf_node_max`; the solver's turns in between are each one bounded `ASK`, and at the algebra's own bound they end |
| `DECIDE_FINITE_OPEN` | one syntactic `BIT_BLAST` pass, then one BDD sweep over a finite bit set, budgeted by `ctx.qbf_open_node_max`; no `ASK` |
| `PROCESS_ALL_BLOCKS` | one post-order pass over a finite tree; each run is eliminated once |
| §5 size acceptance | no recursion edge: the test runs on a COMPLETED component push and only replaces its result by a re-wrap (inv. 3) |
| the consistency check (§6) | no recursion edge: one §7 call on the positives, which never re-enters the push; it returns `F` or the push proceeds on the unchanged body |
| negative trees (§1) | no edge: under every rewrite of the push — substitution, propagation, unit elimination, cofactoring — a tree stays a tree or shrinks; only dualisation flips it, at a block boundary. No rewrite adds a literal of another type, so a final tree stays final; a mixed tree is a disjunctive conjunct under the rows of 2d and `EXPAND` |
| `TO_NNF`, factored negation (§3) | `NEG(rests)` recurses on a NEW node, not a subformula — but every residue member lost the shared conjuncts, so `\|rests\|` is strictly below the negated disjunction's |
| `TO_NNF`, `GUARD_SPLIT` (§3) | `NEG` recurses on `SIMPLIFIED_AND_JOIN(P ∖ {p})` and `SIMPLIFIED_AND_JOIN(Q ∖ G)`, NEW nodes — but each lost its guard and the whole other member, so each is strictly below the negated disjunction |
| `SIMPLIFIED_OR_JOIN`'s entailment, merge and shrink (§3) | no recursion edge in the queue: every step removes a member or a conjunct of one — entailment a member, merge two members for one smaller, the shrink, local or by resolution, a conjunct — and a re-queue follows a step, a member that leaves or changes queuing those it refused, so the fixpoint ends within the members' total size; a changed member re-enters through the insert rules only |
| the shrink's GUARD SHAPE test (§3) | `NEG(p)` for a part `p` of `e` or of another member, `\|p\| ≤ guard_size_max`, demanded only after a shrink prover held. `\|NEG(ψ)\|₈ ≤ \|ψ\|₈`, and every ∨-join built inside `NEG(φ)` has at least two members of total `\|·\|₈ ≤ \|φ\|₈`, so each part its shrink negates is strictly below `\|φ\|₈`: no `NEG` re-enters a node in progress, and the work under one demand is bounded by `guard_size_max` |

An elimination method does not re-enter `ANTI_PRENEX` itself. The one
re-entry is the tau algebra's probes on a constant, which run `ANTI_PRENEX` on
that constant's own formula: a nested call (§3), whose phases run over a
formula lying inside the enclosing formula. So the nesting is finite, and
every call's phases run once. Every recursion edge of the push strictly decreases the measure: the
witness step, the case witness, the settle move and the pin arm shrink `|X|`;
the shared-disjunct step, the decomposition arms, the fold and `EXPAND`
lower the sum at unchanged `|X|`; 2d lowers the sum, and the strip and the
scope split shrink `|φ|₈` under an unchanged or smaller sum. So no key recurs
inside its own computation, `push_memo` needs no in-progress state, and
every call ends with no budget on the push; `time_limit` (§3) bounds only
how long a caller waits.

---

## 9. Open items

- **The guard's cost estimate.** `IS_LINEAR_ARITHMETIC` admits a LINEAR
  conjunct only when its predicted sweep stays narrow: a carry or a
  comparison costs one bit of width in slice-major order, a constant
  multiplier or divisor `c` about `c` (fewer through signed digits), a shift
  by `k` about `2ᵏ`, and two constraints aligning the same words differently
  multiply. The estimate's form and its threshold are left to the
  linear-arithmetic benchmark; a declined conjunct stays the solver's, which
  sees the original.
- **Word-level moves beyond the isolation are not specified.**
  `ISOLATE_ARITHMETIC` (§7) solves, converts, renames, counts and takes
  plain bounds; a part it leaves with a block variable under arithmetic
  goes to the sweep closed and re-wraps open. Not specified: a bound on an
  offset `x ⊞ t`, or on a variable that also has Boolean content or a
  disequation; a variable entering one sum through two slots. The push still reads arithmetic only as whole atoms: its witness
  steps pin a lone-variable side alone (§3), and an isolable equation is
  solved at the router.
- **`SIGN_CENSUS` is not cached.** Its result is a pure function of
  `(node, X ∩ FV)` and could be cached per node the way `atoms_memo` is
  (§1) if profiling shows it hot; it aborts the moment 2a and 2b are both
  refuted, so this is not done.
- **The paper's absorb arm (2i/2j) is not implemented.** With `p = 0`
  proven it substitutes the reproductive solution `r(x) = f₀ ∪ x·f₁′`. The
  pin test at every block variable of an atom covers much of its reach, and
  its arm neither deletes a binder nor erases an atom, so it earns no step
  on the ladder. Reopen only if a family walls with many `p = 0` candidates
  and no pin ones.
- **The acceptance dial.**
  `accept_growth`/`accept_floor` trade output boundedness against decision
  fidelity: tight settings catch every detonation but also discard pushes
  whose mid-flight size would have collapsed before the component closed —
  a formula the looser setting still decides. Deferred: the one family the
  dial does not clear — matrices dominated by deep definitional binder
  units, opaque to the census and every ladder step — which needs
  a mechanism of its own, not a setting.
- **No second decomposition on the atom cheapest to cut.** Judging an
  atom's two cofactors together in in-memory size (§10), sharing everything
  the atom does not touch, licenses one step, not the chain: each cut is
  cheap and admits the next, so the chain is paid in full, cut by cut,
  and its arms feed the pin arm atoms the census would not have
  chosen. Reopen only with a licence on the chain — a width bound on the
  diagram the steps build.
- **A negative tree is not withheld from `EXPAND`, and a disjunct's
  negative members are not merged into one residual case.** Both were
  tried, on the argument that `∃X` distributes over a disjunction of
  negatives exactly, so it need never be a case, and measured harmful. The
  tree keeps what costs nothing: finality for scope narrowing, and the leaf,
  unless it is mixed (§1).
- **The consistency check runs every time.** Its memo makes an unchanged
  positive set free, so it is paid once per change of the positives —
  linear, alongside the witness scans. Recorded fallback if that overhead
  ever shows: re-check only when the positive count has doubled since the
  last check on the path (a path-scoped counter, saved and restored around
  `PUSH_BLOCK`) — logarithmically many checks per path, at the price of a
  detection delay of up to the count at the last check, during which the
  cases below an inconsistency keep multiplying.

---

## 10. Implementation notes — porting hazards

Constraints on any implementation of this document, each independent of the
§5/§6 policy — miss one and walls reappear that no acceptance setting or
time limit can explain, because the executor's cost stops tracking the
algorithm's:

- **Every pass over formulas must cache its result per node.** The formula
  is stored with identical subformulas shared (assumption 1), so it has two
  sizes: `|·|`, the count as written out in full, where a shared part counts
  once per place it appears, and `‖·‖`, the count in memory, where it counts
  once. The algorithm's cost tracks the second only if every pass —
  dualisation (`TO_NNF`/`¬` in `PROCESS_BLOCK` — the `neg(φ)` property,
  §1), constructor flattening, the result joins' member expansion, the
  census and incidence passes, phase 2's traversal, substitution — processes
  a subformula once, however many places it appears in. A pass without that
  cache costs the written-out size, which the push drives far beyond the
  in-memory size (§5).
- **Substitution needs occurrence guards.** `[x ← t]` must return an
  untouched subtree by one cached-FV test; `[atm ↦ T/F]` needs the
  analogous guard — `atoms_memo` (§1), a per-node atom vocabulary with
  exactly the substitution's own reach: ∧, ∨ and ¬ alone, units, references
  and temporal operators opaque (§4) — asked for every spelling of atm's
  key (§1). One memo per rewrite, shared across
  every conjunct of the site: the copies overlap.
- **Unit elimination sweeps once.** Inside `SIMPLIFY`, the literal
  conjuncts' truth assignments bind DISTINCT atoms — a complement pair has
  already decided the junction — or tighten one term's RANGE (§1), whose
  bounds keep the tighter of what they are given, a crossing deciding the
  junction as a complement pair does — so they commute: apply them as one
  simultaneous environment in one sweep over the non-literal siblings, not
  one literal at a time with a restart per change; the looser bounds of a
  junction fold once all its literals are applied. A RANGE's bound holds its
  constant as a word in [0, 2ⁿ) on an arithmetic type, the boundary
  constants 1 and 2ⁿ − 1 included, so no node is built, and the constant
  node on any other; a looked-up constant is read only once its term is
  found to have a RANGE. A compound guard key
  binds its node as a whole, met before any atom inside it, so it commutes
  with them too; among each other compound members do not commute, and the
  order by size (§3) says which rests on which.
- **The ∨-join pays for its new pairs only.** Its entailment, merge and
  shrink test pairs of members, and a join's result is flattened into
  enclosing joins again and again. The `closed_join` facet lets an
  enclosing join skip the pairs an earlier join already tested, and
  `shrink_memo` and `entail_memo` turn a repeated evaluation into a lookup
  wherever a join is called. Per join: one sort into the content order,
  the indices, a hash lookup per literal part for MERGE, per visit one
  ENV⁺(e) linear in e's width, every ENV answering a key or a handle in
  O(1) at any width, at most absorb_occ_max candidates examined per
  entailment test and per conjunct, each of at most guard_size_max nodes,
  and per drop at most absorb_occ_max live entries of an occurrence list
  for the literal guard parts and at most absorb_occ_max non-literal ones.
  An index walk erases each dead entry it meets, once, so that walk is
  paid by the entry's insertion.
- **Both passes of `SIMPLIFY` are context-sensitive.** A node's result
  depends on the facts in force on its path, and of those only on the ones
  that MATTER to the node. So a result is remembered per node and per the
  set of facts in force that matter to it, the set compared by content: a
  shared subtree met on two paths is one computation when the two sets
  agree and two when they differ, and the first bullet's per-node caching
  holds across the paths that agree.
  - Propagation: a pin matters when its variable is free in the node; a
    CONSTANT ENTRY always; a VALUE when the computation on the node looks
    up its term and the answer comes from outside the node.
  - The sweep: what matters is fixed by the node as written. A key matters
    when it is the KEY (§1) of a literal of the node or is derived from one
    of its strict atoms; a bound of a RANGE when a literal of the node
    bounds its term; a COMPOUND GUARD key when the KEY of every literal of
    the guard is the KEY of a literal of the node. While the node is swept,
    a fact that does not matter to it is ABSENT: a lookup of it finds
    nothing, also from a node rebuilt inside it and when a rebuilt node is
    swept again from its top.

  The sweep is the EXISTING path simplifier, spelling-preserving;
  propagation is its own pass before it.
- **`|φ|` and `FV(φ)` are computed once per node and memoised on it (§1),
  never recomputed** — LAZY: the first query on a node pays for it, every
  later one reads the memo. That is what makes the acceptance comparison, the
  sort keys, and every `X ∩ FV` test in this document O(1).
- **The result tables are caches, never premises.** `push_memo`, `elim_memo`,
  `cof_memo`, `plain_cof_memo`, `solver_memo`, `qbf_memo`, `term_of_memo`,
  `mem_size_memo`, `simplify_term_memo`, `normalize_arith_memo`,
  `shrink_memo` and `entail_memo` (§1) may be absent altogether — a build
  without caching, the Debug build — so no result may depend on a hit: a
  miss costs time and nothing else. The structural facets are not caches
  and always exist: `|·|`, `neg`, `closed_join`, the negative-tree flag,
  and `atoms_memo`.
