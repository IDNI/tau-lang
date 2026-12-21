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
2. `0x = 0`, `0 ∪ x = x`, `1x = x`, `1 ∪ x = 1` and constant-only atoms fold
   automatically — subsumed by `SIMPLIFY_TERM`/`SIMPLIFY_ATOM` (invariant 6).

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

atom shapes reaching the core (post phase 3), each optionally under one ¬:
    f = g   |   f ≤ g   |   f < g
    — never f ≠ g, and no mirrored/negated order operator (≰ ≮ ≥ > ≱ ≯)
    — over an arithmetic type an order atom is f < g alone: `f ≤ g` is
      written ¬(g < f) (invariant 4)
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
      tier-2 query (§7); 2a and the consistency check keep PURE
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
      variable as unsettled (§6). It stays a disjunctive conjunct for
      EXPAND, which may distribute over it like any other (§6, EXPAND).
      Untouched by the classification: SIMPLIFY's literal rules, |·|, h,
      FV. Post phase 3 no FUSED negated order operator exists
      (NORMALIZE_OPERATORS), but a ¬ over an order atom does — NEG builds
      one (§3), and over an arithmetic type it is how `≤` is written,
      `a ≤ b` as `¬(b < a)` (inv. 4) — and it is no negated equation: an
      ∨-node holding one is no tree. The class reads spelling, never the
      KEY (below): a complement literal is an equation, so an ∨-node
      holding one is no tree either. FLAT: a tree whose members are all
      literals; NESTED otherwise
    PLAIN conjunct: not an ∨-node — a literal, a unit, a reference.
      DISJUNCTIVE conjunct: an ∨-node, a negative tree included
    SINGLE-ATOM TYPE: an arithmetic type of width 1 (below) — bv[1]. Every
      term ranges over {0, 1}, so ¬(l = r), l = r′ and l′ = r are one
      literal. Read off the width the owning algebra declares, never off a
      BA's name
    COMPLEMENT LITERAL ā of an equation a = (l = r) of a single-atom type:
      a with ONE side complemented — the constant side when there is one,
      so `t = 0` and `t = 1` are each other's, otherwise r — as its regime
      builds a complement: a BDD-backed side by its BDD's complement edge,
      one O(1) flip of the interned reference (§1 term representation),
      any other side through the construction hooks, which fold `0′`, `1′`,
      a BA constant's complement and `t″`. So the complement literal of ā
      is a again. It is NEG(a) (§3) and the equation the disequation
      conversion writes for ¬a (§3). Every other atom has none: its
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
      having folded `t″`; of two BA constants, the content-second (§1).
      O(1) per side, a stripped backed side being its node with the edge
      flipped. The key need not occur in the formula: the census (§6) and
      the path sweep (§3) count and match literals by key, and
      `[atm ↦ T/F]` (§3) erases every spelling of atm's key. So a guard's
      two cases `h = 0` and `h = 1` are one atom in two signs, as `h = 0`
      and `¬(h = 0)` are at every other width

discharge (both valid in ANY BA — thm:boole-const):
    ∃X. f = 0   ≡   ∀_X f = 0
    ∃X. f ≠ 0   ≡   ∃_X f ≠ 0

    ≠ is NOTATION ONLY from phase 3 on: an emitted `h ≠ 0` denotes the
    formula-level ¬(h = 0) (invariant 4) — no fused ≠ atom is ever built.

term representation, phases 4 and 5 (PREPARE_TERMS … FINISH_TERMS):
    From phase 4 to the spelling every side of an EQUATION is ONE canonical
    BDD: converted once, at the push's start (§4), and spelled once, after
    phase 5's two SIMPLIFYs (§3) — a component's setup converts nothing, its
    close spells nothing.
    Every DECISION VARIABLE is a formula variable, free or bound; the LEAVES
    (terminals) hold everything else: BA constants, references,
    functional-quantifier chains, foreign-typed and arithmetic subterms.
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
        holding no subscript and folds a closed piece to its constant:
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
        The test is LEAF_FV(t) ∩ X ≠ ∅ (§3), read behind `usable` (COF) and
        the methods' `opaque?` (§7)

arithmetic form (NORMALIZE_ARITH, §3):
    ARITHMETIC TYPE of width n: a finite type whose values are the integers
      0 .. 2ⁿ − 1 and whose arithmetic operators compute modulo 2ⁿ — bv[n],
      for one. On any other type no form is read, and its arithmetic
      operators are opaque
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
    s ∸ t, |s − t|  the MONUS, s − t when t < s and 0 otherwise, and the
      DISTANCE of s and t, both over the integers in [0, 2ⁿ)
    FORM ROW of a form f at one of its summands c·L, L a single min, max or
      ≫ atom, against ONE operand s of L and a coefficient k ≠ 0:
        L = min(s, t), c = −k   MONUS, minuend s, subtrahend t:
                                f holds k × (s ∸ t) as k·AF(s) − k·L
        L = max(s, t), c = k    MONUS, minuend t, subtrahend s:
                                k × (t ∸ s) as k·L − k·AF(s)
        L = s ≫ j, j a constant, c = −k
                                SHIFT: k × (s ⊟ (s ≫ j)) as k·AF(s) − k·L
        L = min(s, t), c = −2k  ABS: k × |s − t| as k·AF(s) + k·AF(t) − 2k·L
      The row, its operands and its REST, f less the row's summands; none
      when c fits no row. It reads only and builds no term, and s may be
      any operand: what s, t and the rest must be is the caller's
      condition. With k = 1 and a REST of 0 the whole form is s ∸ t or
      |s − t|, in each of its spellings s ⊟ min(s, t), max(s, t) ⊟ t and
      s ⊞ t ⊟ 2 × min(s, t). Exact under any wrap: over the integers
      s − min(s, t) = s ∸ t, max(s, t) − s = t ∸ s, s − (s ≫ j) ≥ 0 and
      s + t − 2·min(s, t) = |s − t|, so each row's summands are k times its
      term modulo 2ⁿ
    WIDTH 1: on a type of width 1, ⊞ and ⊟ are + and × is ·; NORMALIZE_ARITH
      rewrites them so, and the term, now Boolean, goes to SIMPLIFY_TERM
      whole — it has no form. Met in the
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
| `qbf_node_max` | node budget for the BDD sweep of `DECIDE_FINITE` — peak live nodes of ONE sweep, checked by allocation high-water mark — past which it falls back to `ASK`. `K′ = 2²⁵` |
| `qbf_open_node_max` | node budget for the BDD sweep of `DECIDE_FINITE_OPEN`, counted as `qbf_node_max`'s, past which the open query re-wraps undecided, no `ASK` posed. An open query only detects: the enclosing block that closes the re-wrap decides it, so a smaller budget here spares work that block repeats. A query whose clause holds a unit, or whose own re-wrap is one, that gave up under this budget or a larger one is skipped (`gave_up`, below). `2²⁰` |
| `case_max` | threshold on a case pin's branch count, above which the case witness (`TRY_CASE_WITNESS`, `TRY_WITNESS_DEEP`) declines — each branch copies the surrounding spine, repaid only by the deleted binder; past it the conjunct is left to the decomposition and `EXPAND` (§6). `K″ = 16`. Phase 2's `TRY_WITNESS_DEEP` predates any ctx and reads the constant `K″` bare |
| `accept_growth` | growth factor of the per-component SIZE ACCEPTANCE (§5): a component push whose result exceeds `max(γ·\|input\|, accept_floor)` is discarded for the re-wrapped input (inv. 3). `γ = 16`. Neither taint nor flush attaches (cache scope, below) |
| `accept_floor` | absolute `\|·\|` under which acceptance never fires — moderate growth is routine and often repaid downstream; the test exists for detonation (§5). `2²⁰` |
| `propagate_growth` | cap on `SIMPLIFY`'s pin environment (§3): a pin whose admission would push `Σ‖witnesses‖` past this factor times `Σ‖TERM_OF(pinning conjunct)‖` is refused. `4`. Read BARE from the process-wide defaults — `SIMPLIFY` runs in every phase and has no ctx. Precision, never soundness; neither taint nor flush attaches |
| `pin_width_max` | budget `B` of the WIDTH GUARD on arithmetic pins (§3): an affine pin may rewrite an atom `a` only into one of width `≤ max(|a|, B)`. `10`. Read BARE — `SIMPLIFY` and phase 2 have no ctx. Precision, never soundness; neither taint nor flush attaches |
| `absorb_occ_max` | occurrence limit of the result joins' absorption pass (§3): a part occurring in more members than this is no candidate key, and a member all of whose parts exceed it stays unabsorbed. `32`. Read BARE — the joins have no ctx. Precision, never soundness |
| `guard_size_max` | size limit `\|g\|` of a COMPOUND GUARD — an ∧- or ∨-node the result joins, `SIMPLIFY`'s path sweep and `TRY_DECOMPOSE`'s unit census treat as one unit with its `neg(g)` (§3, §6); `GUARD_SPLIT` reads it as the size limit of any non-literal guard part (§3), and `FOLD_SMALL_UNITS` as that of a unit (§6). `32`. Read BARE — the joins and `SIMPLIFY` have no ctx. Precision, never soundness |
| `window_fm_atoms_max` | the most pair atoms `WINDOW FM` leaves after its merge (§7, arithmetic isolation); `0` switches the whole family off, `WINDOW FM` and `ANCHORED ENDS`. `6`. Read BARE, like `pin_width_max`. Precision, never soundness; neither taint nor flush attaches |
| `enum_max` | the most values the constant bounds of `ENUMERATE` may allow (§7, arithmetic isolation); `0` switches `ENUMERATE` off. `4`. Read BARE, like `pin_width_max`. Precision, never soundness; neither taint nor flush attaches |
| `lift_arms_max` | the most literals `SPLIT MIN/MAX` leaves of one literal once THE LIFT ROW is among its splits (§7, arithmetic isolation); past it the literal is split by its plain rows alone; `0` switches THE LIFT ROW off. `4`. Read BARE, like `pin_width_max`. Precision, never soundness; neither taint nor flush attaches |
| `test_points_max` | the most distinct candidates `TEST POINTS` takes, and the most forms its reading gives one term (§7, arithmetic isolation); `0` switches `TEST POINTS` off. `4`. Read BARE, like `pin_width_max`. Precision, never soundness; neither taint nor flush attaches |
| `case_literal_bits_max` | the most bits `EXPAND`'s case order charges one conjunct of a member, or the constant bounds of one variable (§6, the case order). `3`. Read BARE, like `pin_width_max`. Precision, never soundness; neither taint nor flush attaches |
| `case_bits_max` | the most bits `EXPAND`'s case order charges one member (§6, the case order). `16`. Read BARE, like `pin_width_max`. Precision, never soundness; neither taint nor flush attaches |
| `taint_count` | budget hits so far, GLOBAL, never reset: incremented by every source of taint, read by the memo wrappers, which cache only across an unchanged count (cache scope, below) |
| `gave_up` | STATE, GLOBAL, never reset or flushed: binder unit → the largest `qbf_open_node_max` under which an open query GAVE UP while it held or re-wrapped into that unit, keyed by the unit node itself. Written and read by `FINITE_QUERY` alone (§7), where an open query is skipped when its budget is at most the entry of a unit on its clause's ∧/∨/¬ skeleton, units opaque, or of its own re-wrap. No result table: a hit skips a sweep, so it exists in every build, as `taint_count` does. An entry goes with its unit node, so it holds no more than the live tree. A changed budget needs no flush: the entry holds the budget it was made under |
| `expand_case_max` | THE CASE BUDGET of `EXPAND` (§6): the live cases one outermost finite `EXPAND` may push, the finite `EXPAND`s nested in it included; past it each finite `EXPAND` re-wraps its input, deciding the re-wrap when it is closed. `1024`. Read BARE, so every component of the call reads one value. In no key: a stop that returns its re-wrap undecided is a taint source (cache scope, below) |
| `expand_depth` | CALL STATE: the finite `EXPAND`s open on the current path, raised at entry and restored on every return; a non-finite `EXPAND` leaves it alone. `0` marks the next finite `EXPAND` as an outermost one (§6) |
| `expand_cases` | CALL STATE: the cases pushed under the current outermost finite `EXPAND`, reset to `0` at its entry and counted at each live case over a finite block, before its push (§6) |
| `time_limit` | `ANTI_PRENEX`'s parameter, set through the API, `∞` by default: the one cutoff on a call's total work. A check point past it takes its graceful exit, and the call returns `⊥` (§3); a solver question posed under it ends by its deadline (§7 `ASK`). Termination does not rest on it (§8). In no key: a check point past it is a taint source, so a computation it cut short writes no entry (cache scope, below) |
| `keep_functional` | decided PER COMPONENT by the caller's callback (`ANTI_PRENEX`'s parameter): emit `∀_X`/`∃_X` symbolically instead of discharging them; in the `push_memo`/`elim_memo` keys (cache scope, below). ONE callback on a NODE, a pure function of it, held as `ctx.kf`: per component it is handed `REWRAP(body, X)` — the `∃` wrap of the whole block, its variables outermost first, over the body as that component's setup finds it: the dualised matrix for a `∀` run, the earlier components' results already in place (§5) — and per chain the canonical chain's term node, prefix and body: every chain present at entry (`RESOLVE_FUNCTIONAL_PLAIN`, §3), and ONCE per chain `DISCHARGE` emits in keep mode (§7), a chain not kept quantified at once. A yes ALLOWS keeping, never forces it: a closed piece of the slid chain folds (§1 transparency), and a settled sub-block with block variables still pending below its levels is quantified at once (§7). It sees each emission as built, never a later merged or rewritten chain. It reads what it needs off the node: a prefix or a variable list alone would not let a policy look at what is quantified. CONTRACT: the callback never changes once set — every call passes the same one. Two components of one block may be answered differently; every key carries its component's flag, and by the contract the flag alone, so the tables stay exact (cache scope, below) |
| `push_memo` | `(REWRAP(φ, X), keep_functional) → formula`, GLOBAL (cache scope, below) — the ordered `X` is carried by the wrap node, so formula and block are one key part. Also the state memo of `EXPAND`: an expansion state IS its formula, and merging is this table firing on canonically assembled children (§6) |
| `elim_memo` | `(REWRAP(clause, X), keep_functional) → formula`, GLOBAL — the wrap node carries the ordered `X`, as in `push_memo`. The key names everything an elimination reads, so it is exact |
| `cof_memo` | `(term, x) → (f₀, f₁, p, usable, pin)`, GLOBAL. Filled and read by `COF` alone, which `SIMPLIFY`'s equality propagation calls on backed terms (§3) under `(TERM_OF(c), y)` — a free `y` of an `X`-free term, where every other caller asks about a block variable of a BDD-backed term; consumers of `COF`: the phase-4 pin matches — `TRY_WITNESS` in COF mode, the case pin — and `DECOMPOSE_ARMS`'s pin arm, the same test met at a decomposition's atom: pin iff `usable ∧ f₀ ∪ f₁ = 1`, witness `f₁′`, residual `p = 0`, STRICT when `p` folds to `0` (§3, `TRY_WITNESS`); and `FOLD_DECIDED`. Every consumer forms the key itself, `TERM_OF(·)`, before calling `COF`. Pure functions of the key — a chain the term carries is part of it |
| `plain_cof_memo` | `(term, y) → (f₀, f₁, p, usable, pin)`, GLOBAL. The plain regime's pin records: `SIMPLIFY`'s equality propagation in phases 1 and 2 (§3) records its match under `(TERM_OF(c), y)`, the cofactors taken by substitution. The substitution stops at an arithmetic operator or a cast, where no expansion holds (§7, the router): an occurrence below one stays, and the record is not usable. Apart from `cof_memo`: a term with no decision variable is one node in both regimes, and the two recipes record different cofactors — a substitution reaches into a leaf outside arithmetic, a restrict into none. Read BARE — `SIMPLIFY` has no ctx. Pure functions of the key |
| `term_of_memo` | `equation → TERM_OF(equation)` (§3), the ring sum `l + r` as a BDD-backed term, the `¬` stripped from the key — GLOBAL. Not consulted in the plain regime when neither side is BDD-backed: the sum is then one XOR node built directly. Read BARE — `TERM_OF` has no ctx. Pure function of the key |
| `mem_size_memo` | `term → ‖term‖` (§1), GLOBAL. Read by `TRY_WITNESS`'s tie-break, by `SIMPLIFY`'s weak-pin choice under `pin_admission = weak_too` and by its `propagate_growth` bound (§3). Read BARE. Pure function of the key |
| `simplify_term_memo` | `plain term → SIMPLIFY_TERM(term)` (§3), GLOBAL. A backed term is the identity and a constant returns at once, so neither is recorded. Read BARE — `SIMPLIFY_TERM` has no ctx. Pure function of the key |
| `normalize_arith_memo` | `plain term → NORMALIZE_ARITH(term)` (§3), GLOBAL. Read BARE — `SIMPLIFY_ATOM` has no ctx. Pure function of the key |
| `atoms_memo` | `formula node → the atoms reachable in it through ∧, ∨ and ¬ alone` — units, references and temporal operators are opaque (§4), so a reference's formula argument contributes none — GLOBAL, purely structural. Read by the occurrence guard of `[atm ↦ T/F]` (§10) |
| `solver_memo` | canonical closed query → `sat`/`unsat`/`unknown`, the query's terms in `FINISH_TERMS`' spelling (§3), so its keys are canonical. GLOBAL — valid per solver configuration, flushed when it changes (cache scope, below) |
| `qbf_memo` | canonical closed pure-Boolean query → `T`/`F`, written only by the own sweeps of `DECIDE_FINITE` and `DECIDE_FINITE_OPEN`. GLOBAL — entries are mathematical truths, never flushed (cache scope, below) |

Every constant above (`K`, `K′`, the open budget, `K″`, `γ`, the floor,
the propagation factor, the width budget, the occurrence limit, the case
budget, the arc, pair-atom, value, lift and test-point caps and the case
order's bit caps) is provisional pending benchmarks.

COMPONENT STATE — `type`, `prio`, the six component knobs and
`keep_functional` — is set at component setup (§5) and
lives for that component alone. PHASE STATE — `order` and the callback `kf` —
is the same for every component of phase 4: the global order (§1), read
again by phase 5's two `SIMPLIFY`s (§3), and the caller's callback. GLOBAL —
`taint_count`, `gave_up` and the eleven tables — outlives the call (cache
scope, below). CALL STATE — `expand_depth` and `expand_cases` — is shared by
every component of the call, since an `EXPAND`'s cases push blocks that set
up components of their own.
The component knobs are read from the process-wide defaults at setup, so a
changed one applies from the next component on; `propagate_growth`,
`pin_width_max` and `absorb_occ_max` belong to `SIMPLIFY`, the pin sites
and the joins, which run in every
phase without a ctx, and are read bare at every use; `expand_case_max` is
read bare too, because its budget spans components;
`window_fm_atoms_max`, `enum_max`, `lift_arms_max` and `test_points_max`
belong to the arithmetic isolation and are read bare there;
`case_literal_bits_max` and `case_bits_max` belong to `EXPAND`'s case
order, a function of the expanded formula alone, and are read bare there.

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
`mem_size_memo`, `simplify_term_memo` and `normalize_arith_memo` are purely
structural;
`solver_memo` and `qbf_memo` involve none. `gave_up` is no table and
follows no such rule: an entry records that a sweep stopped, which also
depends on the nodes the universe held, and it is STATE, like
`taint_count`. `keep_functional` joins `push_memo`'s and
`elim_memo`'s keys alone — their entries embed `DISCHARGE`'s output, which
the flag switches, with `kf`'s answer on each chain it emits (§7), a pure
function of the chain because the callback never changes once set (§1 ctx
table) — while `cof_memo`'s key is the term as it arrives, a kept chain
included. Every tie-break is the content order (§1), so no entry embeds
construction history, and every BDD is built under the one global order
(§1), so a BDD-valued entry — `push_memo`, `elim_memo`, `cof_memo`, `term_of_memo` — holds
in every call. Seven knobs sit in no key — the solver configuration,
`qbf_node_max`, `qbf_open_node_max`, `accept_growth`, `accept_floor`,
`expand_case_max` and the call's `time_limit` — and are handled three ways.
TAINT: a computation that hit a budget — a
`qbf_node_max` sweep abandoned to `ASK` that ended
`unknown`, or a `qbf_open_node_max` sweep that stopped or was skipped
(`gave_up`), ONE source per stopped or skipped sweep, so an open query whose
one projection serves both closings counts once — or an `ASK` cut off before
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
keys contain, so a re-tuned γ or floor re-judges the same pushes. `qbf_memo`
is exempt from every flush: `DECIDE_FINITE` and `DECIDE_FINITE_OPEN` record
there only verdicts their own BDD sweeps produced — mathematical truths —
while verdicts from `DECIDE_FINITE`'s `ASK` fallback live in `solver_memo`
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
and a result is the same cold or warm, with or without them. `gave_up` is
the exception, being state and no table: a run that finds an entry skips an
open sweep a run without it makes, and the two results may differ, both
sound (inv. 3). A skip gives up at most an early `T`/`F` detection: the
enclosing block's sweep, with the bounds of its own scope, may narrow the
widths and finish where the inner one stopped. TAINT for the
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
   false. Every graceful exit re-wraps, and a call past its `time_limit`
   returns `⊥`, leaving the caller its input (§3); no method may answer `F`
   for "cannot decide".
4. **Negation is at formula level** from phase 3 onward — `¬(f = 0)`, never
   `f ≠ 0`, and no fused negated order operator. An ORDER ATOM over an
   arithmetic type has ONE spelling: strict `<`, every other relation
   through one `¬` (`a ≤ b` is `¬(b < a)`) — written by
   `NORMALIZE_OPERATORS` (§3). Equations are *not*
   zero-normalised; `SQUEEZE` — shared by `ELIMINATE_ATOMLESS_CLAUSE` and
   `ELIMINATE_PURE_FINITE_CLAUSE` (§7, shared helpers) — is the only place
   that rewrites one, apart from `SIMPLIFY_ATOM`'s arithmetic spelling
   through `NORMALIZE_ARITH` and its disequation conversion (§3), neither of
   which writes an equation in zero form. In a single-atom type `NEG` writes
   the negation of an equation as its complement literal (§1), the
   conversion's own spelling. Inside `ELIMINATE_FINITE_CLAUSE`,
   `ISOLATE_ARITHMETIC` (§7) rewrites a block variable's atoms too: it
   substitutes into them, turns a ring-linear disequation into a BA one,
   replaces the variable's order atoms by X-free order atoms, splits a
   literal over a `min` or `max` side, or under static ranges over a sum
   holding one, into one literal per arm, and
   `|s − t| ≤ d` into `s ∸ d ≤ t ∧ t ∸ d ≤ s`, `|s − t| < k` likewise at
   `d = k − 1` (SPLIT MIN/MAX), replaces the
   arcs of a variable by order atoms comparing their starts (WINDOW FM)
   or its literals by their instances at one end of a window
   (ANCHORED ENDS) or at the ends of its bounds beside FM_BOUNDS (THE
   MONOTONE MOVE),
   conjoins the range of a renamed range term, or the variable's bounds
   mapped through it, as order atoms holding the variable, conjoins the
   order of a renamed pair of variables as one order atom, and replaces the literals of a last variable by X-free
   atoms under one disjunction, their instances (ENUMERATE, TEST POINTS)
   and the arc atoms of merged pairs (TEST POINTS), each in the one
   spelling above.
5. **Case analysis stays inside the formula's own atom vocabulary — no
   manufactured atoms.** Every multiplying step — 2d, the case witness,
   the decomposition, `EXPAND` — distributes members the formula already
   contains or splits on an atom it already contains: the decomposition's
   F-arm conjoins the NEGATION of an atom of ψ — `NEG(a)`, in a single-atom
   type its complement literal (§1) — while `[a ↦ F]` erases every other
   occurrence of every spelling of its key (§1), so the vocabulary never
   grows. The key itself need not occur in ψ: it is another spelling of a
   literal ψ already holds. The isolation's WINDOW FM (§7) builds atoms
   outside the vocabulary, comparisons of the arcs' starts,
   ANCHORED ENDS the instances `φ[x ← p]` at one end of a window, THE
   MONOTONE MOVE the instances `d[x ← ℓ*]` at the ends of the bounds, and
   SPLIT MIN/MAX one literal per arm of a `min` or `max` side, one per arm
   form `c·AF(s) + R` of a sum holding one (THE LIFT ROW) and the
   halves `s ∸ d ≤ t` and `t ∸ d ≤ s` of `|s − t| ≤ d`, but under
   no case: their output is a conjunction. One step builds atoms and a case split outside
   the vocabulary: the isolation's ENUMERATE and TEST POINTS (§7) take a
   last block variable out by a disjunction over new atoms — the
   instances `φ[x ← j]` and `φ[x ← τ]`, and the arc atoms of merged pairs
   at the candidates — all free of the block. That
   disjunction is a result, X-free at its own block; an enclosing block
   meets it as a disjunctive conjunct and splits on it through 2d or
   `EXPAND`, whose case budget counts the cases.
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
   falls through, never approximates. A cheap step may also give up instead
   of falling through: `FINITE_QUERY`'s skip (§7) returns undecided, the
   answer a stopped sweep gives, never a verdict. It is why the memo
   wrappers sit outside the workers, the dispatcher tries the fast paths
   before 2d and the expansion, `PUSH_OVER_DISJUNCTION` orders its disjuncts
   smallest-first, `PUSH_OVER_CONJUNCTION` narrows scopes and checks the
   positives' consistency before anything multiplies, a block deletes its
   unate binders before its partition (§5), elimination tries
   witnesses before methods, the push kills binders — pin, case pin — then
   factors a shared disjunct, then decomposes licensed before expanding, and
   `EXPAND` queues its members by expected cost to the first `T`, within a
   class a member that expands again behind the conjunctions of literals
   (§6, the case order). A new branch joins the ladder at its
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
    if φ carries no quantifier: return φ
 0. φ ← CANONICALISE_BINDER_IDS(φ)     // formula binders AND functional-
                                       //   quantifier subscripts: makes every
                                       //   later substitution capture-safe and
                                       //   the canonical query keys (ASK,
                                       //   DECIDE_FINITE) collide across
                                       //   alpha-variants
 1. φ ← RESOLVE_FUNCTIONAL_PLAIN(φ, keep_functional)
                                       // every chain PRESENT in the input,
                                       //   the callback asked (§3); from
                                       //   here on a chain is a kept or a
                                       //   stuck one, and it stays
    φ ← TO_NNF(φ) ; φ ← SIMPLIFY(φ, ref_args = true)
                                       // the ONE ref_args caller: canonical
                                       //   entry state for reference
                                       //   arguments; from here on only
                                       //   substitution dirties one, and it
                                       //   re-simplifies what it touched (§1)
 2. φ′ ← ELIMINATE_BY_SUBSTITUTION(φ) ; if φ′ ≠ φ: φ ← SIMPLIFY(φ′)
                                       // no witness fired: φ stands as
                                       //   phase 1 simplified it
 3. φ ← NORMALIZE_OPERATORS(φ)
 4. φ ← PROCESS_ALL_BLOCKS(φ, keep_functional)
                                       // the push: binder ids
                                       //   re-canonicalised and one
                                       //   conversion at its start (§4);
                                       //   every equation side backed from
                                       //   here to the spelling
 5. φ ← SIMPLIFY(φ) ; φ ← SIMPLIFY(φ, pin_admission = weak_too)
    φ ← FINISH_TERMS(φ) ; φ ← FOLD_DEGENERATE_BINDERS(φ)
                                       // SIMPLIFY: the last readers of the
                                       //   backed terms, under the global
                                       //   order, the empty block in
                                       //   scope; the second admits weak
                                       //   pins (§3): on the final result
                                       //   nothing follows a weak pin, so
                                       //   it can only shrink the residual;
                                       //   FINISH_TERMS: the one spelling
                                       //   (§3)
    return CANONICALISE_BINDER_IDS(φ)
```

Phase order is fixed as given: phase 2 runs **before** phase 3.

**Time limit.** Once a check point finds `time_limit` past, the call returns
`⊥`, the null node — the timeout, told apart from every formula; the caller
still holds `φ`, sound as it stands (inv. 3). A partly pushed formula is of
no use to the caller, so nothing partial is returned. The clock is read
wherever work multiplies — each case `EXPAND` builds, each arm
`DECOMPOSE_ARMS` pushes, each branch the case witness emits — and before each
`ASK` and each sweep of `DECIDE_FINITE` and `DECIDE_FINITE_OPEN`. A check
point past the limit marks the call expired and takes the graceful exit
beside it, as does every check point
once the call met a FAIL (below): `EXPAND`,
`DECOMPOSE_ARMS` and the case witness stop multiplying and return their input
re-wrapped (inv. 3); `ASK` and `DECIDE_FINITE` answer `unknown`, and
`DECIDE_FINITE_OPEN` `undecided`, without posing or sweeping. The push runs
on, every later check point exiting the same way, and an expired call
returns `⊥` once phase 4 ends, skipping phase
5; a call that passes the limit without reaching a check point returns its
result. A query `ASK` poses ends by the call's deadline, wherever the
algebra can bound its decision, and may take all the time left; a query cut
off there marks the call expired (§7). Without a limit the algebra's own
bound, if any, applies.
Each exit is a taint source, so nothing it cut short is recorded (§1, cache
scope). Termination does not rest on the limit: without one, every call ends
(§8).

**FAIL.** A call that met a FAIL (§7) returns an error, never `⊥` and never
a formula, even past its limit: a routing bug is no verdict. It is read with
the timeout, once phase 4 ends, and phase 5 is skipped.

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
    // BDD-backed there, so only the spelled match applies). The call sites
    // straddle NORMALIZE_OPERATORS, so the SPELLED match is spelling-agnostic:
    // x = t | t = x | x + t = 0 | …, and g ≠ 0 may still occur at phase 2.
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
occurrence. The isolation's SOLVE alone admits a lattice witness,
arm-wise (§7, the guard on SOLVE); every other pin site refuses it. A
reference is no atom here: its arguments are rewritten unguarded.
Equality propagation, whose pinning conjunct stays, guards per atom
instead and keeps a refused atom as it stands (§3).

```
NORMALIZE_OPERATORS(φ):
    // Formula-level negation, every type:
    f ≠ 0     ↦  ¬(f = 0)

    // ONE SPELLING for an order atom (inv. 4). Applied ONLY where the operator
    // denotes ARITHMETIC comparison (today bv[n]) and the order is total on
    // the operands: the negated rewrites are total-order laws and fail for a
    // lattice order — over the powerset of {1,2}, a = {1}, b = {2}: ¬(a ≤ b)
    // holds, b < a does not. The mirror rewrites are plain swaps, valid in
    // any order, but guarded with the rest. Strict < alone remains, the
    // fewest operators, and a relation and its negation become one atom in
    // two signs, which the path sweep and TRY_DECOMPOSE's census pair. A
    // literal is rewritten together with its ¬: ¬(a ≤ b) ↦ b < a.
    a ≤ b     ↦  ¬(b < a)                           // bf_lteq
    a ≰ b     ↦  b < a                              // bf_nlteq
    a ≮ b     ↦  ¬(a < b)                           // bf_nlt
    a ≥ b     ↦  ¬(a < b)                           // bf_gteq
    a > b     ↦  b < a                              // bf_gt
    a ≱ b     ↦  a < b                              // bf_ngteq
    a ≯ b     ↦  ¬(b < a)                           // bf_ngt
    // Postcondition for arithmetic-typed content: only < remains, under at
    // most one ¬.
```

```
TO_NNF(φ):
    // ¬ down to the atoms, at most one per atom (inv. 4). Phase 1 rebuilds
    // the raw input bottom-up in one memoized pass; from phase 3 on every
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
    for (P, Q) in [ (conjuncts(m₁), conjuncts(m₂)), (conjuncts(m₂), conjuncts(m₁)) ]:
        for p ∈ P in content order:              // canonical: keys must collide
            if p takes part and conjuncts(p̄) ⊆ Q:
                G ← conjuncts(p̄)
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
too, by asymmetry and irreflexivity, laws of every strict order, so no type
is asked — constants
folding through the construction hooks; a COMPOUND GUARD member of a junction (§1,
`guard_size_max`) is a key like a literal — `g` holds its frame's value and
`neg(g)`, demanded and cached, the opposite, each matched as a whole node.
Neither pass re-spells an atom (inv. 4). Absorption and
canonical assembly are NOT `SIMPLIFY`'s: they belong to the result joins at the
construction sites; `SIMPLIFY` rewrites in place, and a chain keeps its nesting
minus, or with, its rewritten members. One IMPLICIT parameter, the block `X`
in scope — bound by the caller (orientation, below) — one option,
`pin_admission = strict_only`, the pins equality propagation substitutes,
set to `weak_too` by phase 5's second call alone (below), and one flag,
`ref_args = false`, set by phase 1 alone, which ESTABLISHES invariant 6: with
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
binding every free variable of `f`, plain or BDD-backed, is folded to its
constant unless a subscript hides in a leaf — its prefix quantified one
same-kind run at a time, innermost run first, as every mixed prefix is
under the global order (§1)), `NORM_EQUATION(atom, order)`
(`l = r ↦ l + r = 0`, descending through one `¬`), `TERM_OF(atom, order)` (for
an atom `l = r` — or `l ≠ r`, which phase 1 meets before
`NORMALIZE_OPERATORS` — the term `l + r`, read through one `¬`) and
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
  foreign-typed subterm, where no Shannon expansion holds — with constants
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
  a constant-only atom and equal sides. For a (¬)equation the joint ring sum
  `l + r` — `TERM_OF`'s, a BDD operation on backed terms — then goes through
  `SIMPLIFY_TERM` as a DECISION alone: `0` decides `=` as `T`, a
  nonzero constant as `F`, dually for `≠` (phase 1 meets it before
  `NORMALIZE_OPERATORS`); anything else leaves the atom as its sides stand.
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
  NOT idempotent: a
  second call may simplify further, since the check's result is not swept
  again; keys do not drift because an atom is simplified ONCE, at
  construction, and again only when a substitution rewrote it.

The `order` these four carry is the global order (§1) from phase 4 on; the
EMPTY order is the plain regime — phases 1 and 2. From phase 4 on every
variable is a variable of the order, so on a backed term the sweep and the
cofactor check find nothing the reduced BDD has not decided: `SIMPLIFY_TERM`
is the IDENTITY. A leaf is simplified where it is made — inside its term by
phases 1 and 2, by the argument hook after a substitution, by the
constructor for a chain — and never re-spelled after but by an open node
test (below) or, for an arithmetic leaf, by the arithmetic spelling (below); a term holding references is canonical only up to leaf
spelling (below). Where an operation meets two leaves, the library's LEAF
PRODUCT puts the members in content order, drops duplicates, takes a
complement pair to `0` and EVALUATES BA CONSTANTS: a product of constants,
an inverted constant.

A NODE TEST asks of a backed term whether every leaf is `0`, or every leaf
is `1`, and every decision on a term is one: `SIMPLIFY_ATOM`'s, on the
canonical sum (`0` decides `=` as `T`; a NONZERO answer, below, as `F`)
or on `s` for `s = 0`, `COF`'s pin and strict tests and
`FOLD_DECIDED`'s probe (§6), and `NEGATIVE_CONDITION`'s O1 (§7). A test is
answered at once unless each leaf is the asked constant or COMPOUND — a
product or complement of leaves — and one at least is compound: a constant
leaf answers it, and a single non-constant reference, chain, foreign-typed
or arithmetic leaf answers "no", as no sweep can change it. A test not
answered at once is OPEN, and only then does the path sweep run, on its
compound leaves alone and with no memo: `∃x. x·(r ∪ s) ∪ x′·r′·s′·t = 0`
discharges to `(r ∪ s)·r′·s′·t = 0`, a product the leaf product cannot see,
and the open test sweeps it to `0`, the atom to `T`. A leaf the sweep
changes is WRITTEN BACK: the test returns its term rebuilt over the swept
leaves. A test on a CARRIED term — an atom's `s`, `COF`'s `p`,
`NEGATIVE_CONDITION`'s `g` — hands the rebuild on, and the caller carries
it; one on a DERIVED term — `COF`'s union, the sum `l + r` of an atom whose
sides stay — discards its sweep.
Nodes are immutable and the rebuild is part of the test's result, so no
result depends on history.

The NONZERO question asks whether a backed term is never `0`. A constant
answers it at once: `1` or a nonzero constant leaf yes, `0` no. A term that
branches answers yes when every leaf is a BA constant and the MEET of its
leaves, each as reached (under an inverter its complement, a terminal as
itself), is nonzero: a term whose leaves are constants ranges over the
interval from the meet to the JOIN of its leaves, so a nonzero meet keeps
it off `0` under every assignment. In `bv[8]`, `x·3 ∪ x′·5 = 0` is `F`, the
meet being `1`. The test reads the term the node test hands back, in one
pass over its nodes, each once, and stops at the first leaf that is not a
constant, or once every question it carries is settled: the meet `0` when
NONZERO is asked alone.

**Disequation conversion.** A negated equation `¬(l = r)` — `l ≠ r` in
phase 1 — of a finite type (§7, the type table) that the decision leaves standing
becomes an equation when its canonical sum `h = l + r` has every leaf a BA
constant and the join of those leaves, each as reached, is an ATOM `q` of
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
atom does. `bv[1]` builds no BDD.

**Arithmetic spelling.** `NORMALIZE_ARITH(t)` is the one spelling of a term
of an arithmetic type (§1, arithmetic form): one bottom-up pass over `t`,
each node once, its form read from its children's finished forms, no
fixpoint loop, memoised in `normalize_arith_memo`. It runs in the plain
regime and never fails. The rebuild goes through the construction hooks,
which fold every operator on constant operands, so a constant subexpression
of any operator folds as it is built; every node it builds — `×`, `⊟`, a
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

LATTICE PAIRS is the first step of spelling a form, a lone term's and an
equation's `p` (below): while the form holds, as monomials of one atom of
its own type, both `max(a, b)` and `min(a, b)` — the operands equal up to
their order, compared as the spelled nodes they are — every `k × max(a, b)`
of such a pair becomes `k × (AF(a) + AF(b) − min(a, b))`, all pairs of a
round at once, the `min` the pair's first in content order. Exact under
any wrap: `{min(a, b), max(a, b)} = {a, b}`, so
`max(a, b) ⊞ min(a, b) = a ⊞ b`. A round removes its `max` atoms and brings
in forms of their operands only, so the rounds end within the nesting depth
of the lattice atoms, and a spelled form holds no pair: spelling a spelling
changes nothing. A node's form stays the plain sum of its children's
forms, `min` and `max` atoms included, and only its spelling is rewritten:
rewritten below a sum, the spelling would depend on how the sum is grouped.
A spelling reads back as the rewritten form. In `bv[8]`,
`max(a, b) ⊟ min(a, b)` is `a ⊞ b ⊟ 2 × min(a, b)`, and
`2 × (max(a, b) ⊞ min(a, b)) ⊟ 2 × max(a, b)` is `2 × min(a, b)`. A lone
`max`, a `max` inside a product monomial and a form holding one of the two
stay.

On an atom of an arithmetic type, `SIMPLIFY_ATOM` spells:

- A (¬)EQUATION `l = r`, in the plain regime.
  PIN: when one side is a lone variable `v` not occurring on the other
  side, `v` goes left and the other side gets the lone-term spelling; with
  two lone variables the smaller in content order goes left — `i ⊞ 1 = o`
  becomes `o = i ⊞ 1`. A cast of a variable is an atom, not a lone
  variable; the truncating assignment of a widened atom, `x = (τ)(…)`, is
  this shape. Otherwise the form `p = AF(l) − AF(r)`, constant `c`:
  LATTICE EQUATIONS — read on `p` up to its sign, before LATTICE PAIRS,
  the operands in either order, `k` and `d` constants:
  `p = max(s, t) − min(s, t)` is `s = t`; `p = min(s, k) − d` is `F` when
  `d > k`, `s = d` when `d < k`, `T` when `d = k = 0`;
  `p = max(s, k) − d` is `F` when `d < k`, `s = d` when `d > k`, `T` when
  `d = k = 2ⁿ − 1`; then `p = ±(μ − AF(s))`, `μ` a monomial `min(s, t)` or
  `max(s, t)` and `s` either operand, is the ORDER literal `¬(t < s)` for
  `min`, `¬(s < t)` for `max`, spelled as an order atom (below) under the
  equation's own negation: `min(s, k) = k` ends `¬(s < k)`. An equation
  made here is spelled as every equation.
  Exact: `{min(s, t), max(s, t)} = {s, t}`, so the two are equal exactly
  when `s = t`; `min(s, k)` lies in `[0, k]` and is `s` below `k`, `k`
  otherwise, and dually `max(s, k)` lies in `[k, 2ⁿ − 1]` and is `s` above
  `k`; `min(s, t) = s` exactly when `s ≤ t`, `max(s, t) = s` when `t ≤ s`,
  and only a coefficient `±1` is read: `2 × μ = 2 × s` is not `μ = s`.
  BOUNDARY's equations (below) meet them as well. LATTICE PAIRS then
  rewrites `p`. SIGN — the first monomial of `p` in content order whose coefficient is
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
  branches comes back stored; nothing crosses `=`. The lattice equations
  do not run there, so an equation written as such keeps its shape.
- An ORDER ATOM `l < r`, in both regimes — it is plain in every phase (§1).
  Each side alone gets the lone-term spelling; nothing crosses `<`.
  LATTICE ROWS, first, a whole side in its lone-term spelling being
  `min(s, t)` or `max(s, t)`, the operands in either order, `k` and `d`
  constants: `s < min(s, t)`, `max(s, t) < s` and `max(s, t) < min(s, t)`
  are `F`, `min(s, t) < max(s, t)` is `¬(s = t)`, `min(s, t) < s` is
  `t < s` and `s < max(s, t)` is `s < t`; CONSTANT OPERAND, the other side
  a constant: `min(s, k) < d` is `T` when `d > k` and `s < d` otherwise,
  `d < min(s, k)` is `F` when `d ≥ k` and `d < s` otherwise,
  `max(s, k) < d` is `F` when `d ≤ k` and `s < d` otherwise,
  `d < max(s, k)` is `T` when `d < k` and `d < s` otherwise. Exact:
  `min(s, t) ≤ s ≤ max(s, t)`, `{min(s, t), max(s, t)} = {s, t}`, and
  `min(s, k) ≤ k ≤ max(s, k)`, `min(s, k)` being `s` below `k` and
  `max(s, k)` above it. An order atom a row makes is spelled again, the
  rows first; it is smaller than its input, so the spelling ends. A side
  spelled as a complement `m′` is not read.
  THE MINUEND ROW, beside them, before CONSTANT RIGHT and BOUNDARY: a
  side `E` whose form is a MONUS — FORM ROW (§1) at one of its `min` or
  `max` summands and one operand of it, `k = 1`, with a REST of 0 — has
  as its CHAIN its minuend `m` and, while `m` is again such a monus, the
  chain of `m`. `s < E` is `F` when the chain of `E` holds `s`, compared
  as the spelled nodes they are and a constant by its value; CONSTANT
  RIGHT's spelling of it, `E < k`, `k` a nonzero constant, is `T` when
  the chain holds `k ⊟ 1`. BOUNDARY's spelling is not read. In `bv[8]`,
  `¬(z < (z ∸ d) ∸ d)` is `T`, and `(5 ∸ d) ∸ e < 6` is `T`. Exact: a
  monus never exceeds its minuend, `a ∸ b ≤ a` over the integers in
  `[0, 2ⁿ)`, so `E` lies at or below every member of its chain, and
  `E ≤ k ⊟ 1` is `E < k` for `k ≠ 0`.
  In the plain regime no atom a lattice row or a lattice equation takes is
  left by CONSTANT RIGHT or BOUNDARY, so an atom comes out the same as
  written and in their spelling: `k < min(s, k)` and
  `¬(min(s, k) < k ⊞ 1)` are both `F`, `max(s, 1) < 1` and
  `max(s, 1) = 0` both `F`.
  CONSTANT RIGHT: `c < t ↦ ¬(t < c ⊞ 1)`, and with `c = 2ⁿ − 1`, `c < t` is
  `F`. BOUNDARY: `t < 0` is `F`, `t < 1` is `t = 0`, `0 < t` is
  `¬(t = 0)`, `t < 2ⁿ − 1` is `¬(t = 2ⁿ − 1)`. An equation made here, by a
  row or by BOUNDARY, is
  spelled as an equation of its regime (above), as every new atom is: in
  `bv[8]`, `x ⊞ 1 < 1` becomes `x = 255`; in the backed regime its sides are
  first converted to BDDs, as at the push's start (§4).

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
  back is spelled PLAIN before the pass moves on — phases 1 and 2 are the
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
  memo of its own: it runs once.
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
  alone; a backed term is rewritten leaves first and then by one compose. A
  TERM key `[g ← t]` is matched the same way, by content, and a node is
  entered only if a variable of `g` the caller names is free in it. A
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
  the conversion. One memoised walk.
- `FINISH_TERMS(φ)` — the call's ONE spelling, at phase 5, after the two
  `SIMPLIFY`s (above): every BDD-backed term of `φ` spelled plain wherever
  it sits — under a binder, a re-wrap's included, under a temporal operator, inside a
  leaf. SHANNON SPELLING per BDD node, `x` its variable:
      x·f₁ ∪ x′·f₀,   or the OR FORM  x ∪ f₀  wherever f₁ = 1  and
      x′ ∪ f₁  wherever f₀ = 1,   else the RING SUM  x + f₀  wherever f₁ = f₀′
  memoised per node, so shared nodes stay shared and the output is linear in
  the BDD; constants fold through the construction hooks. No `SIMPLIFY_TERM`
  follows: a reduced BDD's spelling leaves the path sweep and the cofactor
  check nothing to do, and phase 5's two `SIMPLIFY`s, run just before, are
  the last readers of the backed terms. A SOLVER QUERY is built in the same
  spelling (§7 `ASK`), so `solver_memo` keys are canonical.
- `LEAF_FV(t)` — the free variables the LEAVES of `t` contribute: for a
  BDD-backed term the union over its leaves, for a plain term its whole `FV`.
  The leaf-hazard test (§1) is `LEAF_FV(t) ∩ X ≠ ∅`, read behind `usable`
  (`COF`, §6) and the methods' `opaque?` (§7).
- `SQUEEZE_POSITIVES(φ)` — for an ∧/∨ skeleton whose leaves are positive
  equations, conjunctions `E₁ … E_k` of one equation `t = 0` per value type
  with `φ ≡ E₁ ∨ … ∨ E_k`, obtained by distributing ∧ over ∨ on terms, a
  conjunction squeezing to one union per value type — terms of two types
  never unite (prop:squeeze-pos; §6, 2b). One type, the common case, gives
  one equation per disjunct.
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
    result: one top-level absorption pass (d ∨ (d ∧ e) = d) — indexed the
    way SAT subsumption is. A member's PARTS are its members when it is the
    dual connective (here the conjuncts of an ∧-member), else itself. An
    occurrence list part → members; a member's candidates are the members
    of its RAREST part, the test a marking subset test; a part in more than
    absorb_occ_max members is no candidate key, and a member all of whose
    parts exceed it stays unabsorbed (precision, never soundness — EXPAND's
    cases share nearly every part and are skipped for free) — then ⋁ members
    EMITTED IN THE CONTENT ORDER (§1): insertion order drives evaluation and
    the short-circuits, but the assembled node is a function of the member
    SET — with flattening for associativity, assembly is AC-canonical, so
    converging expansion states build EQUAL memo keys (§6).

SIMPLIFIED_AND_JOIN — the dual: empty join T, T skipped, F decides, top-level ∧
    flattened, duplicates skipped, literal vs complement member → F, both
    also by TERM_OF on a backed equation of an atomless type or on
    any equation of a type with a single atom, whose complementary sums
    under agreeing signs → F as well, a compound
    guard against its cached neg as a member or an ∧-group of members → F,
    absorption d ∧ (d ∨ e) = d under the same index and limit, members emitted
    in the content order.
```

The joins READ `neg(r)` and never demand it: a guard whose negation no one has
computed takes no part. Negating every small member of every join costs more
than its folds return.

Shallow by design: every operand is already simplified (invariant 6), so only
the members' top-level interaction is new — exactly what the insert rules and
the absorption pass cover. A member is never descended into, and
`SIMPLIFIED_AND_JOIN` does **no equality propagation** between members:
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
  WEAK, with the residual `p = 0` kept by the conjunct itself. One match, ONE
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
  in content order, each rewritten by the pins admitted so far and then
  tested — a conjunct that is, or thereby BECOMES, a pin JOINS the
  environment for the conjuncts after it, so chained pins propagate within
  the pass, the environment kept idempotent (a new witness rewritten by the
  pins in force, the ranges in force rewritten by the new pin). Then REWRITE
  every conjunct under the environment the match ended with: the equations
  at the conjunction — a pinning one under the environment RE-DERIVED
  WITHOUT IT, the match rerun over the other candidates with its variable
  barred from being pinned, so it stays and keeps constraining its variable
  while every other pin reaches it (its own entry merely removed from the
  final environment would not do: a later admission can fold that pin into
  another's range, and the conjunct would meet its own equation and fold to
  `T`) — and the rest as the traversal meets them. So the
  result does not depend on the order of the equations, and the example
  above folds whichever conjunct sorts first. Not a fixpoint: nothing is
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
- **The environment is CAPPED.** A witness on its own is smaller than the
  equation it came from; what grows is the CHAINING of ranges. A pin is
  admitted only if, with it in and the ranges rewritten by it,
  `Σ‖witnesses‖` stays within `propagate_growth · Σ‖TERM_OF(pinning
  conjunct)‖` over the environment; a pin that would cross the line is
  refused and the match goes on to the next candidate — precision, never
  soundness (§1 ctx table).
- **Arithmetic pins are WIDTH-GUARDED** (the width guard, §3). In the
  MATCH stage, a candidate whose rewrite by the pins in force is refused is
  no candidate and stays a plain conjunct, and a new pin whose rewrite of a
  range in force — the entry `y ← r` read as the atom `y = r` — is refused
  is not admitted, so the environment stays idempotent. In the REWRITE stage
  an atom is rewritten by every entry whose variable it mentions or by none:
  it is admitted iff every arithmetic one among them is affine and
  `|a′| ≤ max(|a|, B)`, `a′` the atom under all of them. A refused atom is
  kept as it stands, the non-arithmetic entries included — sound, since the
  pinning conjuncts stay and constrain their variables.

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
fixpoint. `EXPAND`'s re-wrap exits (§6) rely on this route for an open
re-wrap; a closed one `EXPAND` decides itself.

A rewrite can close a unit as well: a substitution, or `SIMPLIFY`'s pin
propagation, that replaces the unit's last free variable. The closed unit is a
new query, and no enclosing block meets it any more, so the step that rewrote
it decides it there (`DECIDE_CLOSED_UNITS`, §7).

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
under a binder over its variable, or over a variable of the pin's witness;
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
        ctx.gave_up ← the global record           // likewise (§1)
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
(§4), decidable once a query-based method swallows it (§7). Not a taint
event (§1, cache scope): the verdict is a pure function of the completed
pair, and the entries the discarded push wrote remain correct answers to
their own keys.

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
    if φ is a negative tree (§1): return ELIMINATE_BLOCK(φ, X, ctx)
                             // one conjunct, taken whole by the leaf (§7);
                             //   where 2a applies it already took the tree
                             //   above. Pushing per member (2d) would hand
                             //   the finite method one unit per non-literal
                             //   member instead of one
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
    //     equation             ↦  pos += 1
    //     ¬ over an equation   ↦  neg += 1
    //     anything else        ↦  other += 1, not descended — an order
    //                             atom, a unit (§4), a reference, a temporal
    //                             operator, or ¬ over one of these
    // EARLY ABORT (inv. 8): the walk stops the moment the counts refute 2a
    // and 2b at once — other > 0, or pos > p together with neg > 0 or
    // free > 0. Per state, uncached (§9).

TRY_FAST_PATHS(φ, X, ctx) → formula | ⊥:
    P ← the top-level conjuncts of φ that are positive PURE equation
        literals (§1)         // ∅ unless φ is a conjunction; X-touching by
                              //   PUSH_OVER_CONJUNCTION's wrapper invariant.
                              //   An impure positive stays an ordinary
                              //   positive leaf and refutes 2a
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
        if not EX_DISTRIBUTES_OVER_NEGATIVES(types(X)): return ⊥
        return SIMPLIFIED_AND_JOIN(ELIMINATE_BLOCK(⋀P, X, ctx),
                                   DISTRIBUTE_TO_ATOMS(φ minus P, X, ctx, P))
                              // the wrapper narrows X to the clause (§7), so
                              //   this is the consistency check's key
                              //   (below): one elim_memo entry serves both

    if c.free = 0 and c.neg = 0 and c.pos > 0:                         // 2b
        // f₁=0 ∧ f₂=0 ≡ f₁∪f₂=0 (prop:squeeze-pos) + distributing ∧ over ∨, on
        // TERMS of one value type, any BA. c.free = 0 is required: the
        // term-level squeeze cannot carry a formula-level X-free part
        // through the cross product.
        S ← SQUEEZE_POSITIVES(φ)          // [E₁..E_k] ≜ E₁ ∨ … ∨ E_k, each Eⱼ
                                          //   one t = 0 per value type
        return SIMPLIFIED_OR_JOIN(ELIMINATE_BLOCK(E, X, ctx) : E ∈ S)
    return ⊥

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
    // in no disjunctive conjunct other than a negative tree (§1), which the
    // leaf takes whole, so no expansion can add x-material:
    // ∃X(A ∧ B) = ∃(X∖Xs)(∃Xs.A ∧ B), A = the conjuncts touching Xs,
    // Xs ∩ FV(B) = ∅ — the overlapping case A(x, y) ∧ B(y) the split cannot
    // reach. Settling is branch-independent work hoisted above the
    // branching — paid once here, not per case at the leaves — and it is
    // what drains expansion states so they merge (§6). A ψ whose ∨-nodes
    // are all negative trees, or none, is the degenerate case Xs = X, A = ψ:
    // the block is pushed home.
    parts, Xs ← INCIDENCE(the conjuncts, X)
    if |parts| > 1:
        acc ← an empty SIMPLIFIED_AND_JOIN
        for p in parts:
            insert PUSH_BLOCK(⋀p, X ∩ FV(p), ctx) into acc
            if acc decided F: return F        // eager F (inv. 7)
        return acc's result                   // each part settles on re-entry
    if Xs ≠ ∅:
        A ← ⋀ { c ∈ conjuncts of ψ : FV(c) ∩ Xs ≠ ∅ }   // plain conjuncts and
                                                        //   negative trees, by
                                                        //   Xs's definition
        r ← ELIMINATE_BLOCK(A, Xs, ctx)     // a SUB-block: an emission over
        if r = F: return F                  //   variables of X ∖ Xs pending
                                            //   below its levels is quantified
                                            //   at once (§7 DISCHARGE)
        if Xs = X: return r                                      // pushed home
        // r may hold a disjunction of the isolation's ENUMERATE or
        // TEST POINTS (§7), which re-enters this push for X ∖ Xs: |X|
        // shrank first, and EXPAND counts its cases.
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

PARTS(conjuncts, X) → parts:
    // ONE pass over cached FV sets — an intersection per conjunct, no
    // descent (§1): union-find merging block variables that co-occur in a
    // conjunct; parts = the conjuncts grouped by component. Near-linear.
    // The grouping alone is what §7 shares — the freeze, the squeeze's
    // components, the finite tier-2 split.

INCIDENCE(conjuncts, X) → (parts, Xs):
    // PARTS plus one kind test per conjunct: a variable flagged on touching
    // a disjunctive conjunct that is not a negative tree (§1, one cached
    // leaf test) → Xs, the unflagged remainder.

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
content order (§3, joins), X-free material leaves the key at birth
(`PUSH_BLOCK`) — which also keeps a decomposition's guard residue out of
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
    L ← []                                   // the live members
    for d in members of D:
        dc ← FOLD_DECIDED(the conjuncts of d, X, ctx)   // a nested tree among
                                                       //   them: literal-wise
        if dc = F: continue                  // dead case: no copy built
        if dc = []:                          // a member proven T makes D T:
            return PUSH_BLOCK(SIMPLIFIED_AND_JOIN(⋀E, ⋀(S ∖ {D})), X, ctx)
                                             //   ψ is E ∧ S′ — one push,
                                             //   before any case
        append (d, dc) to L
    acc ← an empty SIMPLIFIED_OR_JOIN
    for (d, dc) in stable_sort(L, by CASE_KEY):   // THE CASE ORDER, below:
                                                  //   one key per member,
                                                  //   ties in content order;
                                                  //   no key when |L| ≤ 1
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

**The case order.** `EXPAND` runs under `∃` alone — a `∀` run is pushed as
`¬∃¬` — so its loop ends at the first case that comes back `T`, and the live
members are pushed in the order likeliest to reach that `T` early. The
∨-join is a function of the member set, so the order selects only the exit
taken — a `T`, the surviving binder or the case budget — and a refutation
pushes the same cases in every order. `CASE_KEY` is a pure function of `ψ`
and `X`: it reads no `prio`, no memo state, no spent case and no clock. It is
computed once per member, in integers only, and not at all when one member
at most is live; its parts are compared in turn:

```
CASE_KEY(d) = ( binder_rank,    // the sure binder, below; 1 for every member
                                //   outside a finite open block
                guarded,        // ψ open: d has a conjunct free of X
                no_pin,         // d has no pin
                multiplies,     // d has a nested ∨ that is no negative tree
                c(d) · 2^h(d),  // in 64 bits
                |d| )
```

- `ψ` is OPEN when it has a free variable outside `X`. There a conjunct free
  of `X` is stripped by the wrapper and stays a conjunct of the result, so the
  case of a GUARDED member is never `T` alone: it goes after the unguarded
  ones.
- A PIN is `cof_pin(ℓ, x)` (§3) on a positive equation `ℓ` of `d` and some
  `x ∈ X ∩ FV(ℓ)` whose witness is AFFINE — the width guard's shape test
  alone; its test over the case is not run (§3). An odd ring-linear equation
  is no pin. The next step of a pin member's case deletes a binder, so the pin
  members form a class ahead of all but the binder rank and `guarded`.
- `multiplies` keeps a member whose case expands again behind the
  conjunctions of literals (inv. 8).
- `c(d)` is the summed size of the top-level conjuncts of `d` that touch `X`.
  `h(d)`, the bits of the share of the space `d` is estimated to keep, is
  `min(case_bits_max, Σ b)`: one charge per such conjunct, after
  `FOLD_DECIDED`, and one per bare block variable for its constant bounds,
  each at most `case_literal_bits_max`:

| conjunct `ℓ` of `d` touching `X` | `b(ℓ)` |
|---|---|
| a negated equation; a negative tree; a nested ∨ that is no negative tree | `0` |
| a positive equation with a STRICT pin, or with a usable `COF` entry (§1) on a block variable whose residual `p` is `0` | `0` |
| a positive equation with a WEAK pin, or ring-linear (§7, THE READING) with an odd coefficient on a block variable | `1` |
| any other positive equation | `case_literal_bits_max` |
| an order atom bounding a bare block variable `x` against a constant | none of its own: the constant bounds of `x` in `d`, together, are charged `min(case_literal_bits_max, n − ⌊log₂ k⌋)`, `n` the width and `k` the values left by the interval of their ends (`COUNT`'s ends, §7); `case_literal_bits_max` when `k = 0` |
| any other order atom, an end that is a term included | `1` |
| a binder unit, a reference, a temporal operator, anything else | `case_literal_bits_max` |

  `E`'s bounds are not counted. In a type without a width every row but the
  bounds row applies. The estimate decides nothing: an empty interval is
  charged, never folded.
- THE SURE BINDER, in a finite open block only. A member is a sure binder
  when a conjunct of it touching `X` is a reference or a temporal operator,
  or `¬` over one, or holds a block variable `x` that is an arithmetic
  CANDIDATE (§7) of that conjunct, read there `unread`, or `unreadable`
  outside every `min`, `max`, shift, division and remainder, and that nothing
  in `E ∧ d` takes: no pin on `x`, no positive ring-linear equation with an
  odd coefficient on `x`, and no constant upper bound on `x` with at most
  `enum_max` values its constant bounds allow (`ENUMERATE`, §7). `E` is read
  once per `EXPAND`. A sure binder's case ends the expansion at the
  surviving-binder exit unless a `T` comes first. When another live member
  is unguarded a `T` can come, and the sure binder goes last (`binder_rank`
  `2`); otherwise no case is `T` alone, and it goes first (`binder_rank`
  `0`), the cheapest way to the re-wrap.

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
SQUEEZE(clause, X) → (f, comps, negatives, clause):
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
 2. f, comps, negatives, clause ← SQUEEZE(clause, X)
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

Two engines serve a finite type — `bv[n]`, for one — split by
translatability. The solver is the owning algebra's closed decision (`ASK`).
A block variable under an arithmetic operator admits no Shannon expansion —
over `bv[2]`, `f(x) = x ⊞ 1` has `x·f(11) ∪ x′·f(00) = x′·01 ≠ f(x)` — so an
arithmetic subterm containing a block variable is the §1 leaf hazard: no
term-BDD move applies, and only `ISOLATE_ARITHMETIC` (below), the solver
and, for LINEAR content, the finite sweep see inside it. Order atoms are
arithmetic — every `<`, the
one order operator phase 3 leaves on an arithmetic type, denotes arithmetic
comparison today (`NORMALIZE_OPERATORS`, §3). The pure
remainder — (¬)equations over `∪ · ′ +`, constants and X-free leaves, PURE
RELATIVE TO the block (§1) — and the accepted
LINEAR conjuncts (§1) are what `ELIMINATE_PURE_FINITE_CLAUSE` decides
without the solver.

Linear arithmetic is rewritten in one place: `ISOLATE_ARITHMETIC` (step
1′, next subsection) eliminates or isolates at the word level the block
variables it can — a last stuck one by a disjunction free of the block —
and keeps its unsafe rewrites of a part only when no block variable is
left under arithmetic there. What it leaves is read, never rewritten. A LINEAR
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
 5. a ← T if A = ∅ else SOLVE_ARITHMETIC(A, X_A, ctx)
 6. // ∀Z distributes over ∧, so the per-side closings lose no VALIDITY;
    // UNSATISFIABILITY does not distribute — two open sides may share free
    // variables satisfiable only under incompatible assignments. That F is
    // found when an enclosing block closes them and decides the closed query.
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
    else:               // close the free variables Z both ways
        if ASK(∀Z.q, ctx) = sat:    return T          // q valid
        if ASK(∃Z.q, ctx) = unsat:  return F          // q unsatisfiable
 3. return REWRAP(clause, X)                          // undecided (inv. 3)
```

```
ASK(q, ctx[, LINEAR]) → sat | unsat | unknown:
    // A query from DECIDE_FINITE holds no arithmetic beyond LINEAR (§1) and
    // comes with LINEAR: the owner decides it by its decision for LINEAR
    // content where it declares one, else by its closed decision.
    // Key = q in FINISH_TERMS' spelling (§3), its binder ids canonicalised:
    // alpha-variants collide across components, blocks, runs, and the two
    // closings. An `unknown` the algebra gives is cached too —
    // the table is valid per solver configuration, flushed when it changes
    // (§1, cache scope). elim_memo cannot subsume this: different (clause, X)
    // can normalise to the same query after freezing.
    k ← CANONICALISE_BINDER_IDS(FINISH_TERMS(q))
    if ctx.solver_memo[k] exists: return ctx.solver_memo[k]
    if a CHECK POINT stops the call: return unknown   // unposed (§3)
    r ← the decision on k of the one algebra owning every type in k —
        its variables' and its atoms' — T ⇒ sat, F ⇒ unsat, undecided,
        unreadable or no single owner ⇒ unknown; under a time limit it ends
        by the call's deadline, with no bound of its own, wherever the
        algebra can bound it
    if the decision was cut off:          // its time ran out, or the process
                                          //   deciding it failed
        // No verdict on k: another route, or a call with more time, may
        // still decide it, and the next query is posed afresh.
        if no CHECK POINT stops the call:  // past the deadline the check
            ctx.taint_count ← ctx.taint_count + 1   //   point is the one
        return unknown                     //   taint (§1, cache scope)
    ctx.solver_memo[k] ← r ; return r
```

### Finite — arithmetic isolation

The router's step 1′. Over an arithmetic type of width `n` (§1) a block
variable under arithmetic often has an exact word-level elimination, or a
change of variable after which it sits at Boolean positions alone, where
the pure tiers decide it without the sweep: PURE RELATIVE TO X (§1) takes
the X-free arithmetic left behind as leaves. `ISOLATE_ARITHMETIC` applies
those moves one variable at a time. Every move is an equivalence of `∃x`
over the whole clause; none emits a binder, and none reads a bit. All but
two emit no disjunction and no case. SPLIT MIN/MAX, at a pivot's turn and
once before the final pass, replaces a literal one whole side of which is
a `min` or `max` holding a block variable, or under static ranges a sum
holding one, by one literal per arm, where its polarity makes that a
conjunction, and `|s − t| ≤ d`, in either spelling, by
`s ∸ d ≤ t ∧ t ∸ d ≤ s`. ENUMERATE and TEST POINTS, the last
moves, take a variable LAST in its part and stuck after every other move, and
replace the conjuncts holding it by a disjunction free of the block.
WINDOW FM, the conjunctive twin of TEST POINTS over arcs, takes a variable whose
occurrences are all short arcs inside a window, LAST or not, each scaling
it by a small coefficient or by none, and ANCHORED ENDS one whose other arcs
all start, or all end, a constant offset from a window, by the instance at
that end of the window. WHY:
one stuck innermost variable makes its part re-wrap, and the re-wrapped
unit forces every enclosing block that touches it to re-wrap too — a binder
unit forces tier 2, where an open query only detects — so the whole nest
waits for the closed outermost block. Eliminating the variable ends that
cascade at its source.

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
- SCALED: an order-atom side of form `c·x + r`, `c` even and nonzero, `r`
  free of `x`;
- SLOT: a single monomial holding `x`, of an arithmetic leaf or an
  order-atom side, a Boolean atom `g` with every `x` in it at a Boolean
  position — the slot `g`, by its key;
- BOOLEAN SIDE: a (¬)equation each side of which holding `x` is read as one
  Boolean atom (the last case of the side reading) — those sides, by their
  keys, the BOOLEAN SIDES of `x`;
- UNREADABLE otherwise: `x` in a product, under an opaque operator, or
  hidden.

An occurrence in a negative tree or a binder unit is UNREAD. Substitution
enters both — `∃x(x = τ ∧ φ) ≡ φ[x ← τ]` for any `φ`, RANGE RENAME's
exchange of a range term for `x`, THE PAIR RULE's exchange of `min(x, y)`
and `max(x, y)` for `x` and `y`, and ENUMERATE's instances — CONVERT
replaces one literal by an equivalent one, and SPLIT MIN/MAX one literal by
an equivalent conjunction, so none of them reads the other occurrences:
SOLVE with `v = 0` reads its equation alone, and with a LATTICE WITNESS
each other literal holding `x` whole, by its DIRECTION (the guard on
SOLVE, below), ENUMERATE its constant bounds alone, SPLIT MIN/MAX the
literal it splits alone, THE LIFT ROW beside the STATIC RANGES of its
terms, RANGE RENAME its occurrences outside the copies alone, each as FM
reads a bound, on `x` or on the operand, and THE PAIR RULE those of its
two variables outside the copies alone, each on the form of a sum or as
the literal `x = y`. THE MULTIPLE
(SOLVE with `v > 0`, below) replaces `c·x` by an equal term under its
equation, so it reads its equation and the occurrences it replaces, each
ring-linear or scaled, and leaves every other one as it is; PROP 3 reads
that none is left beside the equation.
COUNT, RENAME, FM, WINDOW FM and ANCHORED ENDS need every
occurrence of `x` read: each draws its conclusion from all of them. A
SCALED occurrence is read for COUNT, the MULTIPLE, WINDOW FM and ANCHORED
ENDS alone; every other move takes it as unreadable. THE MONOTONE MOVE
reads each literal holding `x` whole, as a plain bound, as an end on one
form of odd coefficient (FM, below) or by its DIRECTION (below), and no
occurrence, TEST POINTS each literal holding
`x` as its arc, every occurrence in it read, or on the forms of its sides
(below), and FOLD each literal conjunct by
the STATIC RANGES of its sides (below).

ENDS. A literal holding `x` gives it an END when it bounds a FORM of `x`,
`a·x + w` with `w` free of `x`, by a term free of `x`, the end:
- an order atom holding `x` on one side alone, that side affine or scaled,
  AS WRITTEN: the form of that side, the other side its end, a LOWER end
  `ℓ` for `ℓ < s` and `¬(s < ℓ)`, an UPPER end `υ` for `s < υ` and
  `¬(υ < s)`, `s` the form; the plain atom's end is STRICT;
- a BOUNDARY disequation, a ring-linear disequation `¬(a·x + q = 0)` that
  excludes the value `0` or `2ⁿ − 1` of a form `c·x + r`, the BOUNDARY
  spelling (§3) of `0 < c·x + r` or `c·x + r < 2ⁿ − 1`: that form, the
  strict lower end `0` or the strict upper end `2ⁿ − 1`. It excludes ONE
  value `e` of the form when `a = c` and `q − r` is a constant, `e = r − q`,
  or `a = −c` and `q + r` is a constant, `e = q + r`; the disequation is
  never scaled to meet a form. On the form `x`, `a = ±1` and `q` a
  constant, these are `¬(x = 0)` and `¬(x = 2ⁿ − 1)`; another form is read
  only where an order atom gives it an end, a disequation opening no group:
  `¬(3 × x ⊞ w = 0)` is the lower end `0` of `3 × x ⊞ w` beside
  `z < 3 × x ⊞ w`, and `¬(x = 0)` the upper end `2ⁿ − 1` of `x ⊟ 1` beside
  `u < x ⊟ 1`;
- an order atom `α < β` holding `x` on both sides, each side affine or
  scaled, with ONE coefficient — `2ⁿ⁻¹·x` against `−2ⁿ⁻¹·x` is one —
  READ ON ITS SIDES: the second spelling `α < α ⊟ β` gives the form of
  `α` the end `α ⊟ β`, the third `β ⊟ α ⊟ 1 < β` the form of `β` the
  end `β ⊟ α ⊟ 1`, each the difference of the two rests, read as the
  written end above: `x ⊞ t < x ⊞ u` gives `x ⊞ t` the strict upper end
  `t ⊟ u` and `x ⊞ u` the strict lower end `u ⊟ t ⊟ 1`, each exactly the
  literal (below). Two coefficients (`x ⊞ t < 3 × x ⊞ u`,
  `x ⊞ t < u ⊟ x`) leave no end on any form;
- an order atom `α < β` with no end on the form `x` as written or on a
  side, its occurrences of `x` affine or scaled, on one side or on both,
  READ THROUGH A SPELLING: `α < β` is exactly each of `α < α ⊟ β`,
  `β ⊟ α ⊟ 1 < β`, `β′ < α′`, `(α ⊟ β)′ < α′` and `β′ < α ⊟ β`, and one
  of these whose one side has the form `x` and whose other side is free
  of `x` gives the end on the form `x`, read as the written end above,
  lower or upper, strict or not. Each side is tested on its coefficient
  and its rest, and nothing is built unless one is the form `x`; the end
  is then built as one term, the free side itself, its complement, or
  for `x` on both sides the difference of the two rests. `x′ < u` is
  `u′ < x`, `x ⊞ t < t` is `t′ < x`, `¬(t < t ⊟ x)` is `¬(t < x)`, and
  the overflow guard `¬(x ⊞ y < x)` is `¬(y′ < x)`. Exact: `α ⊟ β` and
  `β ⊟ α ⊟ 1` wrap exactly when `α < β` fails, and `v ↦ v′` reverses the
  order.

The ends of one literal are kept together: its end as written, or its
two side ends, the left one first, then an end on the form `x` read
through a further spelling; a BOUNDARY disequation's ends, one on each
form it bounds. A literal
has at most one end on the form `x`, the end of a side when that side is
the form `x`. A side end on another form carries no term, only its form:
FM over its group (THE MONOTONE MOVE, below) builds it, the difference of
the two rests, and the arcs read it by its form.
A GROUP is the set of ends on one form, two forms the same when they have
the same coefficient and the same rest, its constant included, the side
ignored. The ends of
`x` and their groups are read once per change of the conjuncts holding
`x`, the disequations after the order atoms, and every move reads them
there, each taking from a literal's ends the one on the form it reads:
COUNT's BOUND GROUPS are the groups' written ends; a PLAIN BOUND of `x`,
FM's BOUND, is an end on the form `x`, written, BOUNDARY or read through a
spelling, FM over one odd form takes the ends of its group, and a bound
on a range term's operand `p` is a written end on `p`'s form; THE PAIR
MERGE takes one end of each literal, its written end or one of its side
ends, and
merges a group's first lower and first upper end so taken; the SOURCES
of the STATIC RANGES and THE MONOTONE MOVE's bounds beside a literal with
a direction are the ends on the form `x`. COUNT and the arcs read a
BOUNDARY disequation on a form other than `x` as the disequation it is.

THE DIRECTION of a literal in `x`, UP or DOWN, is read on demand by THE
MONOTONE MOVE and THE ARM-WISE TEST (the guard on SOLVE, below) alone,
and RANGE RENAME's stand-back asks it, from the literal as it stands. It
is no occurrence and changes no fact above: a literal with a direction
is as unreadable to every other move as it was.
A term is INCREASING in `x` when it is
- `x` itself;
- `min(s, t)` or `max(s, t)`, each operand increasing or free of `x`, one
  increasing;
- `p ≫ k`, `k` a constant, or `p / c`, `c` a nonzero constant, `p`
  increasing;
- a sum whose form (§1) is a MONUS with no rest — FORM ROW (§1) at one of
  its `min` or `max` summands and one operand of it, `k = 1` — `s ∸ t`,
  `s` increasing or free of `x` and `t` decreasing or free of `x`, not
  both free: `s ⊟ min(s, t)` and `max(s, t) ⊟ t` alike;
- a sum whose form is one atom `T` alone, as `T`, or `−T − 1`, the
  complement `T′` of a decreasing `T`, an atom or such a monus.

DECREASING is the same with the two words swapped, `p′` decreasing for an
increasing `p`. Any other sum holding `x` has no direction, `p ⊞ r` and
`c × p` among them, but LOCAL's, its complement's and LOCAL BY RANGE's
(below), nor has `x` under any other operator. An order atom
`l < r` is DOWN when `l` is increasing and `r` decreasing, either one free
of `x` instead, UP when `l` is decreasing and `r` increasing, either one
free of `x` instead; an equation reads its difference `p`, or `−p`, as
`T = 0`, DOWN for an increasing `T` and UP for a decreasing one, so that
`T = F` reads as `T′ = 0` and the BOUNDARY spellings read alike; `¬`
swaps the two. Exact: each operator above is non-decreasing in an
increasing operand and non-increasing in a decreasing one, `s ∸ t`
non-increasing in `t`, `′` reversing the order; so a DOWN literal holding
at `x` holds at every `y ≤ x`, an UP one at every `y ≥ x`, and
`T = 0` is `T ≤ 0`. `⊞` and `×` wrap, which breaks the order.

LOCAL. A sum whose form is `x − r` — the summand `x` with coefficient
`1`, the rest `−AF(r)` — is INCREASING BETWEEN THE BOUNDS when `x` has a
plain lower bound, any end on the form `x`, whose end has the form
`AF(r)`, as it stands, `r < x` or `¬(x < r)`, or after strictness,
`e < x` with `e ⊞ 1` of that form: from `r` up the difference does not
wrap. A sum whose form is `r − x` is DECREASING BETWEEN THE BOUNDS when
`x` has a plain upper bound whose end has the form `AF(r)`, as it stands,
`x < r` or `¬(r < x)`, or after strictness, `x < e` with `e ⊟ 1` of that
form. A sum whose complement
`−f − 1` is either has the reverse trend: `x ⊞ y`, whose complement is
`y′ − x`, grows with `x` beside `¬(y′ < x)`, anchored above, and so
beside the overflow guard `¬(x ⊞ y < x)`, the same bound read through a
spelling; `x ⊟ 1` grows beside `¬(x = 0)`. The
certificate compares forms, never spellings. Such a term enters the test
above as any increasing or decreasing term, and a literal whose direction
rests on one is LOCAL, ANCHORED BELOW or ABOVE by each bound that
certifies one of its sums, that sum's `r` its ANCHOR END. Exact: beside
`r ≤ x`, `x ⊟ r` is the monus `x ∸ r`, and beside `x ≤ r`, `r ⊟ x` is
`r ∸ x`, each monotone in `x` on the whole line; so a DOWN literal
holding at `x` holds at every `y ≤ x` at or above each of its anchor ends
below, and dually for UP.

STATIC RANGES. A STATIC RANGE of a term is an interval `[lo, hi]` of
constants, `lo ≤ hi` in the unsigned order, that holds every value the
term takes where the part's literal conjuncts hold. Its SOURCES are the
PLAIN BOUNDS of each block variable `x`, its ends on the form `x` (the
reading, above), those read through a spelling included: each gives `x`
the range of its end, read as a
term with every variable in it at `[0, F]`, a strict end moved by one —
`y < c`, `c` a variable, gives `y ≤ F − 1`, and `x ≤ min(t, 9)` gives
`x ≤ 9` — and they meet to the tightest interval. A strict bound whose end
leaves no value, `x < e` with `hi(e) = 0` or `e < x` with `lo(e) = F`,
and bounds that cross leave no range: the part is `F`. A block variable
without a bound, and every other variable, has `[0, F]`. A term is read on
its form (§1), an order-atom side on the form of its reading and an
operand of `min`, `max`, `≫`, `/` and `%` on its own:
- THE ROW TERM first. At each `min`, `max` or `≫` summand `c·L`, in
  content order, and each operand `s` of `L`, FORM ROW (§1) with the `k`
  its row needs — `−c` for a MONUS over `min` and for a SHIFT, `c` for a
  MONUS over `max`, either `k` with `2k = −c` for ABS — FITS when the form
  holds every summand of `k·AF(s)`, and for ABS of `k·AF(t)` too, with its
  coefficient. The first that fits makes the form `k·R` plus its REST, the
  ROW TERM `R` of range `[lo s ∸ hi t, hi s ∸ lo t]` for `s ∸ t`,
  `[lo s − (lo s ≫ j), hi s − (hi s ≫ j)]` for `s ⊟ (s ≫ j)` and
  `[max(lo s ∸ hi t, lo t ∸ hi s), max(hi s ∸ lo t, hi t ∸ lo s)]` for
  `|s − t|`. With none, the form is its own rest.
- THE FORM RULE then reads `Σ cⱼ·mⱼ + k`, the row term's summand among
  them: the LOWER END `a = Σ cⱼ·eⱼ + k` as a word, `eⱼ = lo(mⱼ)` for
  `cⱼ ≤ 2ⁿ⁻¹` and `hi(mⱼ)` above, and the SPAN
  `w = Σ min(cⱼ, 2ⁿ − cⱼ)·(hi(mⱼ) − lo(mⱼ))` over the integers; the range
  is `[a, a + w]` when `a + w < 2ⁿ`, else `[0, F]`. A monomial of two atoms
  or more has `[0, F]`.
- An atom by its operator: a variable as above; `min(p, q)` has
  `[min(lo p, lo q), min(hi p, hi q)]`, and `max` dually; `p ≫ k`, `k` a
  constant, `[lo ≫ k, hi ≫ k]`; `p / c`, `c` a nonzero constant,
  `[lo / c, hi / c]`; `p % c`, `[0, min(hi, c − 1)]`; any other atom, a
  Boolean one included, `[0, F]`.

Exact: over the integers the form is `Σ c̃ⱼ·mⱼ + k`, each `c̃ⱼ` the
representative of `cⱼ` of least magnitude, so its values lie in an integer
interval of lower end `a` and length `w`; inside one copy of `[0, 2ⁿ)`
the word equals the integer less a fixed multiple of `2ⁿ`. Each row's
summands are `k` times its term (§1, FORM ROW), and each operator above is
monotone in its operands, `s ∸ t` non-increasing in `t`. Ranges live with
the part, read on demand: NORMALIZE_ARITH and SIMPLIFY_ATOM read none.

LOCAL BY RANGE. A sum whose form holds `x` in one summand `c·T`, `T` one
atom increasing or decreasing in `x` (THE DIRECTION, LOCAL and this
certificate included) and `c ≠ 2ⁿ⁻¹`, its other summands free of `x`, is
INCREASING or DECREASING BETWEEN THE BOUNDS when it has a STATIC RANGE —
its interval lies in one copy of `[0, 2ⁿ)` — with `x` read at `[0, F]`,
else at `[0, hi]`, at `[lo, F]` or at `[lo, hi]`, the first that gives
one: `[lo, hi]` is the range of `x` from its plain bounds as STATIC RANGES
reads them, ends that are no constant included, `[0, hi]` is tried only
when `hi < F`, `[lo, F]` only when `0 < lo`, `[lo, hi]` only when both
hold, and every other variable takes its static range. It has the trend
of `T` for `c < 2ⁿ⁻¹` and the reverse for `c` above. `[0, F]` gives a
direction on the whole line; otherwise it is anchored BELOW by `lo`,
ABOVE by `hi`, or both, as it read them, and a literal whose direction
rests on it is LOCAL, anchored so, the CONSTANT `lo` or `hi` its anchor
end. Such a term enters the test above as
any increasing or decreasing term. Exact: where the part's
literal conjuncts hold, `x` lies in the range read and every other atom in
its own, so the sum is `c̃·T` plus a rest free of `x` over the integers,
less one fixed multiple of `2ⁿ` (STATIC RANGES), and moves with `T`, or
against it for `c̃ < 0`. `2ⁿ⁻¹` is its own negative, and a row term may
read its summand with the other sign. In
`5 ≤ x ∧ u < x ⊟ min(t, 3) ∧ x ≤ a` the sum lies in one copy above `5`:
increasing, anchored below by `5 ≤ x`.

A CANDIDATE is a variable of `X` under an arithmetic operator or in an
order atom anywhere in the part, its trees and units included.
`RE_CHECK(x)` holds when no occurrence of `x` is unreadable or scaled and
its affine and slot occurrences carry ONE affine form or ONE slot between
them, none at all included. Every candidate is offered RANGE RENAME first,
which reads its occurrences outside the copies alone, as bounds, then THE
PAIR RULE, then SPLIT MIN/MAX,
which reads the literals it splits alone; `RE_CHECK` is read after them, on the halves. FM,
THE MONOTONE MOVE's first case,
comes next, on its own condition, whatever `RE_CHECK` says: a literal read
through a spelling bounds `x` on a form other than its written one, and
RENAME would re-spell what FM takes as it stands. One failing `RE_CHECK`
then takes SOLVE — with
`v = 0`, or with `v > 0` its COUNT against the pivot, which has its own
condition, its MULTIPLE and PROP 3 — then THE MONOTONE MOVE, then
WINDOW FM, then ANCHORED ENDS, whose own conditions stand in for
`RE_CHECK`, and is otherwise skipped, the pass going on with the next;
the final pass may still take it by THE MONOTONE MOVE, WINDOW FM,
ANCHORED ENDS, ENUMERATE or TEST POINTS (below). One passing `RE_CHECK` takes
RENAME, SOLVE and CONVERT, then THE MONOTONE MOVE, FM included, whose
condition RENAME's re-spelling and CONVERT's BOUNDARY disequations can
give, then WINDOW FM, then ANCHORED ENDS.
PIVOT ORDER: first the candidates whose every occurrence is read and
ring-linear, the least valuation among their (dis)equations first; then the
rest that pass `RE_CHECK`; LAST those failing it; ties in content order
(§1). In
`3 × x ⊞ y = z ∧ x < w` the pivot is `y`: its substitution leaves `x` one
bound, where pivoting `x` would put `3⁻¹` on `y` inside the order atom.
WHY last: a candidate failing `RE_CHECK` moves in the loop only by RANGE
RENAME, THE PAIR RULE, FM, SOLVE's moves, THE MONOTONE MOVE,
WINDOW FM or ANCHORED ENDS,
and solving it early can strand a sibling — in `x × x ⊞ x = a ∧ y ⊞ x = b`, `x ← b ⊟ y`
leaves `y` under the product,
where pivoting `y` first leaves only `x`, stuck already. A sibling solved
first can also take a bare occurrence outside every plain bound, which kept
RANGE RENAME from firing, unless SPLIT MIN/MAX has taken the term already. PIVOT ORDER reads the part
before the pivot's split and does not re-rank after it: a pivot the split
frees was ranked with those failing `RE_CHECK`, and its moves follow at
once.

FOLD, at the top of each round of `ISOLATE_PART` and once more after the
split before the final pass, decides literal conjuncts by their STATIC
RANGES, one at a time in content order: an order atom `l < r` is `T` when
`hi(l) < lo(r)` and `F` when `lo(l) ≥ hi(r)`; an equation, read on its
difference `p`, is `T` when the range of `p` is `[0, 0]`, `p` being `0` on
every model of the other literal conjuncts, and `F` when it holds no `0`; a
negated literal takes the negation. A literal is never decided by a range it
supplies itself: the ranges it is decided under are read from the OTHER
literal conjuncts. An order atom with an end on the form `x` read through
a spelling is decided by that end too, on the ranges of its two sides,
read as above: `¬(x ⊞ y < x)`, that is
`x ≤ y′`, is `T` where `hi(x) ≤ lo(y′)` and `F` where `hi(y′) < lo(x)`,
which the ranges of the written sides cannot see. One decided `T` drops
and leaves the sources before the
next is tried, so of two equal bounds the first in content order drops and
the other stays; one decided `F` makes the part `F`. The first round tries
every literal conjunct, a later one those built since and the holders of
each variable whose range changed. Exact: each range holds every value of
its term where the other literal conjuncts hold, so a decided literal has
one truth value there. `x ≤ 3 ∧ 5 ≤ x` is `F`, and `min(x, 5) < max(y, 7)`
drops as `T`.

**The moves**, for a pivot `x`:
- COUNT — every occurrence of `x` read, scaled ones included, and each in
  - a ring-linear disequation `¬(a·x + q = 0)`, of valuation `κ = v(a)`:
    the set `D`; or
  - an order atom holding `x` on one side alone, that side affine or scaled,
    `a·x + w`, the other side free of `x`: the set `I`.

  With a PIVOT — a ring-linear equation `e` of `x` of least valuation
  `v > 0` — an occurrence may also be in a literal reading `x` at valuation
  `≥ v` alone: a ring-linear equation, `e` among them, or an order atom with
  `x` on both sides, each of valuation `≥ v`. A slot, a Boolean side, an
  unread or unreadable occurrence, or `x` on both sides of an order atom
  below `v`, still makes COUNT decline: `2·x = 2 ∧ ¬(x = 1) ∧ x & 8 = 0`
  over `bv[4]` is `F`, yet the test at `k₀ = 1` passes — `x & 8` reads the
  bit the adaptation needs.

  The atoms of `I` are written ENDS (the reading, above), and those of one
  GROUP, on the form `a·x + w`, make one BOUND GROUP of valuation
  `k = v(a)`; a BOUNDARY end is no atom of `I`. The trivial ends `0`
  (lower) and `2ⁿ − 1` (upper), non-strict, belong to every group. Over
  the ends, `L(ℓ)` bounds `ℓ` from above and `H(υ)` bounds `υ` from below:
  - a constant: its value, for both;
  - a lower term whose coefficients and constant are all multiples of
    `2^τ`, `τ` the least of their valuations: `L = 2ⁿ − 2^τ`;
  - an upper term `2^τ·t + c`, `c` its constant, `τ` the least valuation of
    its coefficients: `H = c mod 2^τ`.

  The group's GUARANTEED WIDTH `δ`, a lower bound on the number of
  consecutive values `s` can take for every value of the other variables,
  is the minimum over every pair of a lower and an upper end of
  `max(0, H(υ) − L(ℓ) + 1 − [ℓ strict] − [υ strict])`, and `0` for a pair of
  two terms. It factorises: `0` when the group has a lower term and an upper
  term, else
  `max(0, minᵤ (H(υ) − [υ strict]) − maxₗ (L(ℓ) + [ℓ strict]) + 1)`. A
  strict end is never moved by one before `L` or `H` is taken: `∃x (x < z)`
  would read as `T`, false at `z = 0`.

  The TEST at a threshold `k₀` counts the literals of `D` and `I` of
  valuation below `k₀`:

  ```
  prev ← k₀ ; P ← 1
  for each valuation κ of a counted group, largest first:
      U ← 2^(prev − κ)
      for every counted group j with kⱼ ≤ κ:
          αⱼ ← min(⌊⌊δⱼ / 2^kⱼ⌋ / 2^(n − prev)⌋, U)
      W ← U − Σⱼ (U − αⱼ)                          // fails when W < 1
      P ← P·W ; prev ← κ
  μ_I ← P·2^prev                                   // no counted group: 2^k₀
  μ_D ← Σ 2^κ over the counted disequations
  passes when μ_D < μ_I
  ```

  `k₀` starts at `n`. With a pivot it starts at `v` — COUNT AGAINST THE
  PIVOT — the literals of valuation `≥ v` set aside from the start, and no
  literal below `v` is no move: `x` stays, nothing changes. While the test
  fails, the literals of the largest valuation below `k₀` are SET ASIDE and
  `k₀` becomes that valuation; COUNT declines when no literal is left below
  `k₀`. On a pass every counted literal drops; with `k₀ = n`, nothing set
  aside, `x` leaves `X` — with every `aⱼ` odd and no bound, the test is
  `|D| < 2ⁿ`. A pivot is always set aside, so `x` stays beside it. COUNT
  against the pivot runs in the loop's COUNT phase, as every COUNT does, and
  again as SOLVE's first step (below). WHY: a literal of
  valuation `κ` reads only the `n − κ` low bits of `x`, so the set-aside
  ones read no bit above the `n − k₀` lowest, and every solution of them
  can be adapted in the bits above to satisfy the counted ones. A group
  lets `⌊δ/2^k⌋` distinct values of its `n − k` low bits through; between
  two levels, the groups at or below a level share at least `W` values of
  those bits (inclusion–exclusion); so at least `μ_I` adaptations satisfy
  `I`, and a disequation excludes at most `2^κ` of them, the solutions of
  `a·x = −q`. So `∃x (S ∧ D′ ∧ I′) ≡ ∃x S`, `S` the set-aside literals and
  `D′`, `I′` the counted ones, for every value of the other variables, of
  `X` or not. A pivot reads the `n − v` low bits of `x` alone, as every
  literal of valuation `≥ v` does, so it is one more set-aside literal; a
  literal reading a bit of `x` above them could forbid every adaptation.
- SOLVE `e`, a ring-linear equation of `x` of least valuation `v`,
  `p = a·x + q`, `t` the lone-term spelling (§3) of `q`:
  - `v = 0`: substitute `x ← w`, `w` the lone-term spelling of `−a⁻¹·q`;
    `x` leaves `X` — the one-point rule, `e`'s image folding to `T`. A
    LATTICE WITNESS that passes THE ARM-WISE TEST (the guard on SOLVE,
    below) is substituted by its arms where a literal distributes: such a
    literal `L` becomes the two halves `L[x ← s]` and `L[x ← t]`, each its
    own conjunct, and every other one `L[x ← μ]`.
  - `v > 0`, `a = 2ᵛ·u`, four steps in this order:
    1. COUNT AGAINST THE PIVOT (COUNT, above, `e` the pivot) drops the
       literals below `v` it can.
    2. THE MULTIPLE: in every literal conjunct but `e`, each ring-linear or
       scaled occurrence `c·x` with `v(c) ≥ v` becomes `m·q`,
       `m = −(c ≫ v)·u⁻¹` taken modulo `2ⁿ⁻ᵛ` as its representative of
       least magnitude; `e` stays. Exact: `c·x = (c ≫ v)·2ᵛ·x`, and under
       `e`, `2ᵛ·x = −u⁻¹·q`; another representative adds `k·2ⁿ⁻ᵛ·q`, which
       under `e` is `−k·2ⁿ·u·x = 0`. The least keeps the multiplier small:
       beside `2·x ⊞ y = z`, `6·x` becomes `3·(z ⊟ y)`, not `131·(z ⊟ y)`
       over `bv[8]`. Each new side is built as a form and spelled as a lone
       term, each atom through SIMPLIFY_ATOM; a literal whose every
       occurrence is replaced loses `x`, an order atom included. The RESIDUE
       keeps `x`: the literals of valuation below `v`, the other side of an
       order atom mixing both, and the unread occurrences, as the multiple
       rewrites literal conjuncts alone.
    3. PROP 3, when `e` alone holds `x`, beside literals whose form cancels
       it, which take `x ← 0`: `e` gives way to `∃x.e`, the ring-linear
       equation `2ⁿ⁻ᵛ·q = 0`, and `x` leaves `X`. When `q` or `−q` is a
       plain Boolean term `t` — its lone-term spelling holds no arithmetic
       operator — `∃x.e` is spelled `t·M_v = 0` instead. Exact:
       `2ᵛ·u·x = −q` has a solution iff the `v` low bits of `q` are zero,
       iff `2ⁿ⁻ᵛ·q = 0`, and `−q` has the low zero bits of `q`.
    4. Otherwise THE RESIDUE PATH, the MASK, on the facts as the multiple
       left them: conjoin `t·M_v = 0` and substitute
       `x ← R·M_{n−v} ∪ x·M_{n−v}′`, `R` the lone-term spelling of
       `−u⁻¹·(t ≫ v)`. Exact: `2ᵛ·u·x ≡ −t` needs `t·M_v = 0`, and then
       `x ≡ −u⁻¹·(t ≫ v)` modulo `2ⁿ⁻ᵛ`, so `e ⟺ t·M_v = 0 ∧
       (x + R)·M_{n−v} = 0`; the `x` meeting the second conjunct are exactly
       the values of `R·M_{n−v} ∪ y·M_{n−v}′`, the new `x` in `y`'s place.
       The disequations of valuation below `v`, which would lose `x` only in
       part, are CONVERTED first, so the mask lands in Boolean content
       alone; `x` stays. Skipped when `x` is still in an order atom or fails
       `RE_CHECK`: the mask would put Boolean content into the comparison.
       `x` then stays STUCK, with fewer literals.

    WHY the multiple ahead of the mask: `R` holds `t ≫ v`, which hides every
    other block variable of `q`, so a chain over even pivots breaks at the
    second variable, and the mask is barred from order atoms; the multiple
    keeps `q` ring-linear and reaches order atoms. WHY Prop 3 linear: a
    variable of `q`, in the block or outer, stays readable as arithmetic,
    where `&` would hide it. WHY COUNT first: each disequation it drops is
    one the residue path would CONVERT into a pure negative, and two of those
    force tier 2.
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
- RANGE RENAME, every occurrence of `x` in the part — trees and units
  included, read or not — inside a copy of ONE RANGE TERM `g`, a term of
  the table whose OPERAND `p` is `x` itself or ONE BIJECTION of the type in
  `x` (below), every other argument free of `x`, or in a PLAIN BOUND on
  `p`, an end on `p`'s form (the reading, above): for `p = x` an end on the
  form `x`, a BOUND of FM's, written, BOUNDARY or read through a spelling;
  for a bijection a written end on `p`'s form.
  Every copy of `g` becomes `x`, and `g`'s range is conjoined as a bound on
  `x` in the same move, so that COUNT never counts over the uncut domain.
  Ends in the unsigned order, `F = 2ⁿ − 1`, the table written for `p = x`:

  | `g` | range | conjoined |
  |---|---|---|
  | `min(x, t)`, `min(t, x)` | `[0, t]` | `¬(t < x)` |
  | `max(x, t)`, `max(t, x)` | `[t, F]` | `¬(x < t)` |
  | `x ≫ k`, `k` a constant | `[0, F ≫ k]`, `{0}` when `k ≥ n` | `¬((F ≫ k) < x)` |
  | `x / c`, `c` a nonzero constant | `[0, F / c]` | `¬((F / c) < x)` |
  | `x % c`, `c` a nonzero constant | `[0, c − 1]` | `x < c` |

  Exact: as `x` runs over the type, `g` takes exactly the values of its
  range, so `∃x.φ(g(x)) ≡ ∃x.(x ∈ range(g) ∧ φ(x))` for any `φ` — a
  substitution, valid in every context. `x / 0` and `x % 0` take the
  algebra's convention, so they are no range term. The constant ends are
  built from constants and folded by the construction hooks; the bound goes
  through SIMPLIFY_ATOM. Copies are matched by content, never against a
  re-spelling. The move declines when `x` occurs outside every copy and
  every plain bound — bare anywhere else, a decision variable of a backed
  side included — or when a binder above a copy of `g` binds a variable of
  `g`, which the bound would let escape.

  THE OPERAND. A bijection of the type in `x` is a term whose form holds
  `x` in one linear monomial `c·x`, `c` odd, the rest free of `x` —
  `c × x ⊞ r`, `x ⊞ r`, `r ⊟ x`, `x′` — or a ring sum `x + r`, that node,
  `r` free of `x`. As `x` runs over the type so does `p`, so `g` takes the
  table's range; every occurrence of `x` lies inside a `p`, so `x` leaves
  with the term and no inverse is written. Exact: `∃x ψ(p(x)) ≡ ∃x ψ(x)`.
  A plain bound on a bijection is mapped THROUGH BOUNDS (below) with `p` in
  `x`'s place, and one that stays is written with `x` for `p`: beside
  `min(3 × x ⊞ r, t)`, `3 × x ⊞ r < t` becomes `x < t`. A ring sum's bounds
  are not read.

  LEVEL BY LEVEL. The move REPEATS at the variable's turn while it applies.
  Each firing takes the range term every occurrence shares, the first met
  whose operand is `x` or a bijection, through the bounds the earlier
  firings left, so a tower — `min(min(x, a), b)`, `min(x, M) ≫ k`,
  `max(min(x, c), u)` — loses every level, the largest tower all copies
  share found without reading it whole. Each firing removes one operator
  above `x` in every copy and adds none, so the firings end, at most one
  per operator above `x`. Exact: each firing is, and the four monotone
  rows are closed under composition. `x % c` is only ever the first level: it
  declines under bounds, as does a bijection above a level that left a
  bound on `x`. The stand-back, ENUMERATE's bound and the width rule
  (below) are read anew at each firing: `c < min(min(x, a), b)` becomes
  `c < min(x, b)` beside the bound `¬(a < x)`, the second level stands back,
  and SPLIT MIN/MAX leaves `c < x ∧ c < b`.

  FORM-LEVEL RANGE TERMS, read when no term of the table takes every
  occurrence. A form holds `x` in one when its monomials holding `x` are
  exactly the two of one FORM ROW (§1), read at the lattice or shift
  summand holding `x` against the bare `x` as `s`, with `k` the
  coefficient of the monomial `x` for a `min` or a shift and its negative
  for a `max`, the other operand `t`, `j` or `E` and the REST free of `x`;
  the forms are read after LATTICE PAIRS (§3), so a spelled form holds no
  pair:

  | monomials holding `x` | is | range of the renamed `x` | conjoined |
  |---|---|---|---|
  | `k·x`, `−k·min(x, t)` | `k × (x ∸ t)` | `[0, t′]` | `¬(t′ < x)` |
  | `k·x`, `−k·(x ≫ j)` | `k × (x ⊟ (x ≫ j))` | `[0, F ⊟ (F ≫ j)]` | `¬((F ⊟ (F ≫ j)) < x)` |
  | `−k·x`, `k·max(x, t)` | `k × (t ∸ x)` | `[0, t]` | `¬(t < x)` |
  | `k·x`, `−2k·min(x, E)` | `k × \|x − E\| − k·E` | `[0, max(E, E′)]` | `¬(max(E, E′) < x)` |

  WHERE: in a literal equation, on its difference `p`, so a pattern may
  lie across `=`; anywhere else — an order-atom side, an operand of an
  operator, a negative tree, a unit — on the form of each MAXIMAL SUM
  holding `x` as a monomial, the topmost node read through `⊞ ⊟ × ≪ ′`
  whose form holds the monomial `x`, the walk going on below one whose
  form holds `x` only inside its atoms. Every form holding `x` must show
  the same row with the same `t`, `j` or `E`; `k` may differ from form to
  form. Every occurrence of `x` must lie in such a form or in a plain bound:
  a lone copy of a table term beside the pattern, a third monomial holding
  `x` and a pattern lying across `=` inside a tree or a unit decline. The
  test reads every holder before a conjunct is touched, and the binder
  test reads `t`, `j` or `E` as it reads `g`'s operands. The rename writes
  each form as `k·x` plus its REST, which for the last row holds `−k·AF(E)`:
  a literal equation is rebuilt as THE MULTIPLE rebuilds its own, the new
  difference spelled against `0` through SIMPLIFY_ATOM; a maximal sum is
  replaced, by content, by the term of its new form. Exact: each form is
  `k·g(x)` plus a rest free of `x`, `g` the row's term, and as `x` runs
  over the type `g` takes exactly the values of its range, so
  `∃x.φ(g(x)) ≡ ∃x.(x ∈ range(g) ∧ φ(x))`, as for the table.
  `max(x, t) ⊟ t` and `u ⊟ min(u, x)` hold `x` in one lattice atom, and are
  the table's `max` and `min` rows. A firing removes the lattice or shift
  atom from every form, so a tower of both kinds goes level by level, the
  innermost level first: `min(x ⊟ (x ≫ 1), u)` loses `x ⊟ (x ≫ 1)` and
  then its `min`, `min(x, t) ⊟ (min(x, t) ≫ 1)` its `min` and then the
  shift. The first two rows go THROUGH BOUNDS (below) as `≫` does; the
  last two are not monotone in `x` and decline beside any plain bound. The
  range bounds are built through the hooks, so over a constant `E` the
  last one folds.

  THROUGH BOUNDS, when `p` has a plain bound, read below for `p = x`. `g`
  must be a `min`, `max`, `≫` or `/`, or a form-level `x ∸ t` or
  `x ⊟ (x ≫ j)`: `x % c` is not monotone, and declines. With `ℓ*` the lower
  ends after strictness, `ℓ ⊞ 1` for `ℓ < x`, and `υ*` the upper ones,
  `υ ⊟ 1` for `x < υ`:

  ```
  ∃x (⋀ ℓ ≤ x ∧ ⋀ x ≤ υ ∧ φ(g(x)))
      ⟺  FM_BOUNDS(lowers, uppers) ∧ ∃x (⋀ g[x ← ℓ*] ≤ x ∧ ⋀ x ≤ g[x ← υ*] ∧ φ(x))
  ```

  over every lower and upper end, `g(0) ≤ x` or `x ≤ g(F)` where a side has
  none. Exact: each of the six maps is non-decreasing with steps of `0` or
  `1`, so it sends the interval `[max ℓ*, min υ*]` ONTO
  `[g(max ℓ*), g(min υ*)]`, no value skipped, and it commutes with `max`
  and `min`; FM_BOUNDS holds exactly when the interval is not empty, a
  wrapping `ℓ ⊞ 1` or `υ ⊟ 1` included.
  WHAT IS WRITTEN. Each mapped end is built through the hooks, and one that
  folds to a constant replaces its bound: `x < 3` beside `min(x, 5)` becomes
  `x ≤ 2`. On the CONJUNCTIVE side — the uppers of `min(x, t)`, the
  lowers of `max(x, t)` — a mapped end that is no constant is not written:
  `x ≤ min(υ*, t)` is `x ≤ υ* ∧ x ≤ t`, so the bound stays as it stands,
  strictness included, and the table's bound is conjoined once. On the
  other side, and on both sides of `≫`, `/` and the two form-level rows,
  the mapped bound replaces its bound, `¬(x < g[x ← ℓ*])` or
  `¬(g[x ← υ*] < x)`, `g[x ← e]` of a form-level row being
  `e ⊟ min(e, t)` or `e ⊟ (e ≫ j)`, and the table's bound stands for a
  side with none; for `min` and `max` that side's
  `g(0) = 0` or `g(F) = F` adds nothing. Of FM_BOUNDS only what guards a
  replaced end is conjoined: its PAIR atoms when both sides have a bound,
  and the LONE atom of a strict end whose bound is replaced; a bound that
  stays implies its own. A mapped end is free of `x`; over a symbolic
  operand it is a lattice term in the polarity SPLIT MIN/MAX never splits,
  so it stays one bound of `x`. In `∃x (¬(x < lo) ∧ x < c ∧ min(x, t) ⊞ v = d)`
  the move leaves `lo < c ∧ ¬(x < min(lo, t)) ∧ x < c ∧ ¬(t < x) ∧ x ⊞ v = d`.
  Through bounds STANDS BACK when every copy of `g` is the lattice term of
  a literal conjunct SPLIT MIN/MAX reads as a row — its polarity, `g` or
  `g′` the whole side, or THE LIFT ROW at `g` the first row the split
  takes there, its cap included, the other side free of `x`: the split
  then takes `g` out, a whole side leaving `x` in plain bounds, with no
  lattice end. It stands back too when THE
  MONOTONE MOVE applies to `x` with a literal with a direction — every
  literal conjunct holding it a plain bound or a literal with a direction,
  at least one such, all of one direction, and every instance passing the
  move's width rule, all tested before anything is built: the move then
  leaves the same atoms without the range bound's pair. It declines when a constant end
  would give way to an end that is no constant while ENUMERATE's count
  holds on the bounds as they stand — a constant upper bound, at most
  `enum_max` values (below) — so `∃x (x < 3 ∧ max(x, a) × max(x, a) = b)`
  stays ENUMERATE's. THE WIDTH RULE, tested before a conjunct is touched:
  each mapped bound written passes the WIDTH GUARD's rule (§3),
  `|a′| ≤ max(|a|, B)`, `|a′| = |FV(ℓ) ∪ FV(g)|` and `|a|` the larger of
  its bound's literal width and `|FV(g)|`, `FV(g)` of a form-level row
  `{x} ∪ FV(t)`. A bound that stays, the table's bound and an atom of
  FM_BOUNDS, two ends compared as they stand (THE MONOTONE MOVE, below),
  need none. A failure declines, and `x` stays.
- THE PAIR RULE, once RANGE RENAME no longer applies to `x`: `x` and ONE
  other variable `y` of `X`, every occurrence of each in the part — trees
  and units included, read or not — either
  - inside a copy of `min(x, y)` or `max(x, y)`, its operands in either
    order;
  - one of the monomials `k·x`, `k·y` of one form, the SAME `k` on both: of
    `p` in a literal equation, and elsewhere of the form of each maximal
    sum, as in `x ⊞ y ⊟ 2 × min(x, y)`, LATTICE PAIRS's spelling (§3) of
    `max(x, y) ⊟ min(x, y)`; or
  - the literal `x = y` or `¬(x = y)`, an equation whose `p` is
    `±(x − y)` — as LATTICE EQUATIONS and LATTICE ROWS (§3) spell
    `max(x, y) = min(x, y)` and `min(x, y) < max(x, y)`.

  The partner `y` is the other operand of the first copy met. With `u` the
  first of the two in content order and `w` the other, every copy of `min`
  becomes `u`, every copy of `max` becomes `w`, and `¬(w < u)` is
  conjoined; the sums and the literal stay as they are. Exact: the image of
  `(x, y) ↦ (min(x, y), max(x, y))` is `{(a, b) : a ≤ b}`, and every
  occurrence is a function of that image — `k·x + k·y` is
  `k·(min(x, y) + max(x, y))`, `x = y` is `min(x, y) = max(x, y)` — so
  `∃x ∃y.φ` holds exactly when `φ`, `min(x, y)` read as `u` and
  `max(x, y)` as `w`, holds at some `u ≤ w`. Both stay in `X`, and the
  partner's turn is its own: an untried `y` is still offered every move,
  with no copy left. The sums are
  re-simplified, so `x ⊞ y ⊟ 2 × min(x, y)` becomes `w ⊟ u`. The bound
  holds `x` and `y` alone, so no binder above a copy captures a variable of
  it, and no width test applies.
- SPLIT MIN/MAX of a literal conjunct `ℓ` one WHOLE side of which is a
  LATTICE TERM `μ = min(s, t)` or `max(s, t)`, in CONJUNCTIVE polarity,
  or the DISTANCE `|s − t|` (THE ABS ROW, below), or, under STATIC
  RANGES, a sum holding one (THE LIFT ROW, below).
  It is read on the forms of the reading, not on the written sides: an
  order-atom side is `μ` when its form is the one monomial `μ`, a single
  `min` or `max` atom with coefficient `1` and constant `0`, and `μ′` when
  it is `−μ − 1`; an equation is read on its difference `p` up to its
  sign, `p = μ` being `μ = 0` and `p = μ + 1` being `μ = F`, `F = 2ⁿ − 1`,
  so that either side order and the spellings `μ ⊞ 1 = 0` and `μ′ = 0` of
  `μ = F` read alike. The arms `s`, `t` are the operands of the form's
  atom. Its rows:

  | `ℓ` | becomes |
  |---|---|
  | `max(s, t) < u` | `s < u ∧ t < u` |
  | `u < min(s, t)` | `u < s ∧ u < t` |
  | `¬(min(s, t) < u)` | `¬(s < u) ∧ ¬(t < u)` |
  | `¬(u < max(s, t))` | `¬(u < s) ∧ ¬(u < t)` |
  | `max(s, t) = 0` | `s = 0 ∧ t = 0` |
  | `¬(min(s, t) = 0)` | `¬(s = 0) ∧ ¬(t = 0)` |
  | `min(s, t) = F` | `s = F ∧ t = F` |
  | `¬(max(s, t) = F)` | `¬(s = F) ∧ ¬(t = F)` |

  A complement goes to the other side first, as a lone term, the arms
  staying as written: `μ′ < u ⟺ u′ < μ` and `u < μ′ ⟺ μ < u′`, so
  `min(s, t)′ < u` is `u′ < s ∧ u′ < t` — `s′ < u ∧ t′ < u` is as exact,
  but written on the arms' complements, the forms COUNT, `RE_CHECK` and
  the arcs read as written. Each half is its own literal conjunct, never
  one joined conjunct: a conjunct that is no literal reads its variables
  UNREAD. An order half goes through SIMPLIFY_ATOM; an equation row's half
  is built as the order atom BOUNDARY spells into it, `s < 1`, `0 < s`,
  `¬(s < F)` or `s < F`, so that SIMPLIFY_ATOM backs its sides. A half
  again of a row's shape, in the scope (below), is split in the same step:
  `max(max(a, b), c) < u` gives one literal per arm, and with a lattice
  term on both sides both split, `max(x, a) < min(x ⊞ 1, b)` giving four.
  Exact under any wrap, the order being the unsigned one: a maximum is
  below `u` iff both arms are, a minimum above `u` iff both arms are, the
  negated rows say the same of `≤`, `max(s, t) = 0` iff both arms are `0`,
  `min(s, t) = F` iff both are `F`, and the complement `v ↦ v′` reverses
  the order. The other polarity reads EITHER arm — `min(s, t) < u`,
  `u < max(s, t)`, `¬(max(s, t) < u)`, `¬(u < min(s, t))`,
  `min(s, t) = 0`, `¬(max(s, t) = 0)`, `max(s, t) = F`,
  `¬(min(s, t) = F)` — a disjunction, and is never split. Nor are
  `min(s, t) = u` for any other `u`, a lattice term that is no whole side,
  and a conjunct that is no literal. A part of width 1 has no form (§1),
  and the isolation declines it (below).

  THE ABS ROW. An order atom one whole side of which, read on its form, is
  the DISTANCE `|s − t|` — FORM ROW (§1) at a `min` summand and one
  operand of it, `k = 1`, ABS with a REST of 0, so that every spelling of
  `|s − t|` reads alike, on any operands:

  | `ℓ` | becomes |
  |---|---|
  | `¬(d < \|s − t\|)` | `¬(t < s ∸ d) ∧ ¬(s < t ∸ d)` |
  | `\|s − t\| < k`, `k` a nonzero constant | the same at `d = k − 1` |

  the second being CONSTANT RIGHT's spelling (§3) of the first at a
  constant `d`. Each monus `s ∸ d` is built as `s ⊟ min(s, d)`, and each
  half goes through SIMPLIFY_ATOM. Exact under any wrap, with no window: a
  monus never wraps, `s ∸ d ≤ t` holds iff `s ≤ t + d` over the integers,
  and the two halves together say `|s − t| ≤ d`. The other polarity,
  `d < |s − t|`, is a disjunction and is never split, nor is
  `|s − t| < u` for a `u` that is no constant.

  THE LIFT ROW. An order atom one side of which, read on its form, is
  `c·μ + R` — `μ` ONE `min` or `max` atom with operands `s`, `t`, `c ≠ 0`
  its coefficient, `R` the rest, which may hold other lattice atoms — is
  CERTIFIED when the form has a STATIC RANGE (above) with `μ` read as its
  own summand at the HULL of its arms, `[min(lo s, lo t), max(hi s, hi t)]`,
  in place of its own range, no row term read through it. The side then
  equals the lattice term of its two ARM FORMS `c·AF(s) + R` and
  `c·AF(t) + R`: `min` of them for a `min` with `c ≤ 2ⁿ⁻¹` or a `max` with
  `c` above, `max` otherwise. Where that lattice term is in conjunctive
  polarity the literal is a row of the table above, each half the literal
  with the side replaced by one arm form, spelled as a lone term, through
  SIMPLIFY_ATOM; the lifted term is never written. `min(s, t) ⊞ r`,
  `c × min(s, t)` and `r ⊟ min(s, t)` are the cases `(c, R) = (1, r)`,
  `(c, 0)`, `(−1, r)`; `μ` alone and `−μ − 1`, the rows as built, are the
  two whose certificate holds with no range, and are read as those rows.
  Exact: the form's interval holds both arm forms, so both lie in one copy
  of `[0, 2ⁿ)`, each its integer less one fixed multiple of `2ⁿ`, where
  their order is that of `s` and `t`, kept for `c ≤ 2ⁿ⁻¹`, `2ⁿ⁻¹`
  included as THE FORM RULE reads it, and reversed above, `c` read as
  `c − 2ⁿ` there. The hull is what makes the certificate cover the ARMS:
  `min(r₁, c) ⊞ min(r₂, c)` has a static value and no certificate. A
  literal may be lifted by a range it supplies itself — the guard
  `¬(x ⊞ min(s, 9) < x)` is the source `x ≤ min(s, 9)′` and holds its
  lattice term beside `x` — and stays exact: the half whose arm `μ` takes
  is the literal itself, point by point, so the range is needed only where
  the literal holds, and there its own bound holds. In the other
  polarity the literal stays as it is. A form that
  FORM ROW reads with a REST of 0 as a monus or a distance is not lifted:
  the first has a direction, the second is THE ABS ROW's. An equation is
  not lifted. THE LIFT ROW is read after the lattice rows of both sides
  and THE ABS ROW, on the left side first, at the first lattice summand in
  content order whose row lies in the scope (below).

  CAP. A half that is again a row, plain or LIFT, is split in the same
  step, so a chain goes level by level — `u < min(min(s, t), w) ⊞ 1` ends
  as three halves — and `k` lattice summands end as `2ᵏ` halves; with a
  lattice term on both sides the counts multiply. `lift_arms_max` bounds
  the halves ONE literal ends as once a LIFT ROW is among its splits,
  counted before a conjunct is touched, a half that is `T` not counted;
  past it the literal is split by its plain rows alone, as with the knob
  at `0`, and its halves are not split again in that step. Plain rows have
  no cap.

  THE SCOPE. At the pivot `x`, after its RANGE RENAME attempts and THE
  PAIR RULE, fired or not, the move takes the literals holding `x` whose
  lattice term holds `x`, in either arm, the lattice term of THE ABS ROW
  being the `min(s, t)` of its side and that of THE LIFT ROW its `μ`. A
  lattice term free of `x`, as in `x < min(a, b)`, stays whole: the
  literal is one bound or arc of `x` already, which FM
  and the arc moves read whole, and its halves would enlarge FM's output
  and add an atom to each disjunct of TEST POINTS. A PROTECTED
  OPERAND keeps its term whole too: an operand that is a bare variable `y`
  of `X`, `y ≠ x`, not yet tried in the pass, to which RANGE RENAME
  applies. The term is then `y`'s range term, and the rename takes the
  literal as it stands, where a half would be one more bound to map through
  the term. THE ABS ROW reads the two operands of `|s − t|` as those of a
  lattice term. In a chain that level stays and the levels above
  it split. The equation rows `max(s, t) = 0` and `min(s, t) = F` are
  exempt: their halves are the pins `y = 0`, `y = F`, which SOLVE takes
  whatever else holds `y`. A tried variable is never protected: RANGE
  RENAME is offered at its own turn alone. The test reads the part as it
  stands at the split, so a rename that only a later move would enable — a
  sibling's SOLVE taking `y`'s bare occurrence — is not protected; ranking
  the solvable candidates first makes that rare. Once the loop exits, every
  literal whose lattice term holds a variable of `X` is split, none
  protected, as every candidate has had its turn, and the final pass reads
  the halves. A literal free of `X` stays: the reading holds no form of it,
  and no move reads it.

  WHY: a lattice term holding `x` hides it, so the literal was unreadable;
  each half is a bound or an arc of `x` where its arm is one, so the split
  only gains. THE ABS ROW's halves where an operand is `x` are the plain
  bound `¬(x < t ∸ d)` and the DOWN literal `¬(t < x ∸ d)`, which THE
  MONOTONE MOVE takes. When no move follows, the halves stay, an
  equivalent and narrower spelling whose `x`-free halves leave for
  `indep`. Each half of a lattice row is strictly smaller than its literal;
  THE ABS ROW takes its term off a whole side and its halves hold no new
  one; a half of THE LIFT ROW holds `c·AF(s)` for `c·μ`, one lattice
  operator fewer. So the splits end.
- THE MONOTONE MOVE: every conjunct holding `x` a literal, either a BOUND
  of FM's, a literal with an end on the form `x` (the reading, above) — an
  order atom one side of which is `x` itself, the other free of `x`, as
  written or read through a spelling, or a BOUNDARY disequation — its PLAIN
  lowers and uppers, or a literal with a DIRECTION (above), all of ONE
  direction. A literal with an end on the form `x` is a bound and is
  never asked for a direction: `¬(y ⊞ x < x)` is, for `y`, the bound
  `y ≤ x′`, never an UP literal anchored by itself. A conjunct that is no
  literal, a literal with no direction and the two directions together
  decline. Its first case, FM, has no literal with a direction: the bounds
  become `FM_BOUNDS`'s conjunction, each atom built from its ends' terms,
  and `x` leaves `X`; `a ≤ x ∧ ¬(x ⊞ y < x) ∧ x ≤ h` gives
  `¬(y′ < a) ∧ ¬(h < a)`. FM ON ONE ODD FORM: FM takes as well a variable
  every literal of which has an end in ONE GROUP (the reading, above) of
  odd coefficient, the form `c·x + r`: `∃x` is `FM_BOUNDS` over that
  group's ends, one of each literal — written, of a side or BOUNDARY — read
  as bounds on the form, a side end's term the difference of the two
  rests. The form `x` goes first when every literal has an end on it, else
  the group of a side of the first order atom holding `x` in content order
  that qualifies, its left side's before its right side's: an order atom
  holding `x` on one side alone has ends in at most one group besides the
  form `x`, so two groups qualify only where every order atom holds `x` on
  both sides, and each such group holds an end of each of them. Exact:
  `x ↦ c·x ⊞ r` is a bijection of the type, so `∃x` of bounds on
  `c·x + r` is `∃y` of the same bounds on `y`. An even coefficient is not
  taken: `c·x + r` then misses values. Beside `z` stuck,
  `lo ≤ 3 × x ⊞ w ∧ 3 × x ⊞ w ≤ z` gives `¬(z < lo)`;
  `lo ≤ 3 × x ⊞ t ∧ 3 × x ⊞ t ≤ hi ∧ 3 × x ⊞ t < 3 × x ⊞ u`, the last
  literal's left side end the strict upper `t ⊟ u`, gives
  `¬(hi < lo) ∧ lo < t ⊟ u`; `¬(3 × x ⊞ w = 0) ∧ ¬(z < 3 × x ⊞ w)` gives
  `0 < z`. With every
  non-plain literal DOWN, the set `D`, empty for FM:

  ```
  ∃x φ   ⟺   FM_BOUNDS(lowers, uppers) ∧ ⋀_{ℓ*} ⋀_{d ∈ D} d[x ← ℓ*]
  ```

  over the lower ends after strictness `ℓ*`, THROUGH BOUNDS' own, `ℓ ⊞ 1`
  for `ℓ < x`, or the terminal `0` alone when there is no lower; dually,
  with every non-plain literal UP, each at every upper end `υ*`, `υ ⊟ 1`
  for `x < υ`, or at the terminal `1`, every bit set, when there is no
  upper. `x` leaves `X`. Exact: let `λ` be the largest `ℓ*`. A solution
  `x` lies at or above `λ`, so every `d`, being DOWN, holds at `λ` and at
  every `ℓ*` below it; conversely FM_BOUNDS puts `λ` within every bound, a
  wrapping `ℓ ⊞ 1` included, so `x = λ` meets every bound and every `d`.
  With no lower `λ = 0`, the pure-literal rule at the word level. A LOCAL
  literal is taken at every end of its side as well. Anchored on the other
  side, it is taken at each end as it stands: FM_BOUNDS puts each end
  beyond the anchor, so `t < x ∧ u < x ⊟ t ∧ x ≤ a ∧ x ≤ b` gives
  `u < a ⊟ t ∧ u < b ⊟ t` beside FM_BOUNDS. Anchored on the side it is
  taken at, DOWN anchored below or UP anchored above, it is taken as it
  stands at the end of each bound that anchors it, and at every other end
  `ℓ*` of that side CLAMPED by its anchor ends there: the instance is
  `d[x ← max(ℓ*, r₁, …)]`, dually `d[x ← min(υ*, r₁, …)]`, over the anchor
  ends `rᵢ` of `d` on that side, those of `ℓ*`'s own bound left out, and
  the end as it stands when none is left. A constant anchor end of LOCAL
  BY RANGE is written only where the end lies past it — `lo` above a lower
  end's `lo`, as STATIC RANGES reads that bound, `hi` below an upper end's
  `hi` — so the bound that gives the meet stays as it stands. The clamp
  needs no builder of its own: FORM ROW (§1) reads `max(ℓ, r) ⊟ r` as the
  monus `ℓ ∸ r`, and THE MINUEND ROW folds `ℓ < max(ℓ, r) ⊟ r` to `F`.
  `ℓ ≤ x ∧ x ≤ r ∧ r ⊟ x ≤ B` gives `ℓ ≤ r`, the instance `r ⊟ r ≤ B`
  folding; `x ≤ r ∧ x ≤ c ∧ r ⊟ x ≤ B` gives `r ⊟ min(c, r) ≤ B`, that is
  `r ∸ c ≤ B`; `5 ≤ x ∧ u < x ⊟ min(t, 3) ∧ x ≤ a` gives
  `5 ≤ a ∧ u < a ⊟ min(t, 3)`, and beside `b ≤ x` the DOWN literal
  `x ⊟ min(t, 3) < u` is taken at `5` and at `max(b, 5)`. Exact, below and
  dually above: let `λ` be the largest `ℓ*` and `c` the largest anchor end
  of `d` below. Each anchor end lies at or below the end of a lower bound,
  so `c ≤ λ`, and `d`, DOWN at and above `c` — between `c` and the range's
  `hi` for LOCAL BY RANGE anchored on both sides, which FM_BOUNDS keeps
  `λ` below — holds at every clamped end once it holds at `λ`, every one
  lying between `c` and `λ` and one of them `λ` itself; an anchor's own
  end is its own clamp. FM_BOUNDS is the whole guard of a wrapping end: no
  other is written. The instance
  at the type's end is built at the terminal, not at a typed constant: the
  construction hooks fold `min` and `max` against the terminals alone.
  Each instance is its own conjunct, as ANCHORED ENDS writes its own,
  through `[x ← ℓ*]` (§3); FM_BOUNDS's atoms go through SIMPLIFY_ATOM.
  THE WIDTH RULE, tested before a conjunct is touched: each instance
  `d[x ← ℓ*]` passes THE PAIR TEST (the arcs, below) of `d` and the bound
  of `ℓ`; a failure declines, and `x` stays. An atom of FM_BOUNDS is not
  tested: it compares two ends, each read from one literal and holding
  only its variables, and nests neither in another term, so FM tests no
  width. The output is
  a conjunction of instances of the formula's own literals beside
  FM_BOUNDS, so the move has no cap and needs no LAST. A literal whose form
  cancels `x` takes `x ← 0` first. A `∀` reaches it as the
  dual cube, where `¬` has swapped the directions.

**The arcs**, which WINDOW FM, ANCHORED ENDS and TEST POINTS read alike.
A literal holding `x` is an ARC HOLDER when every occurrence of `x` in it
is read and it is
- an order atom with an END (the reading, above) as written or on a
  side: `a × x ⊞ t` on one side, `a ≠ 0`, and a side `u` free of `x` on
  the other — the affine or scaled form `(a, t)`, the complement `x′` read
  as `−x − 1` through the complement bridge — or `x` on both sides with
  one coefficient, read as the end of one of its sides; or
- a ring-linear disequation `¬(a·x + q = 0)`, `a` odd, the BOUNDARY
  disequations `¬(x = 0)` and `¬(x = 2ⁿ − 1)` among them.

`x` on both sides of one atom with two coefficients (`x ⊞ t < u ⊟ x`,
`x′ < x`, `x ⊞ t < 3 × x ⊞ u`), an even disequation, a slot, a Boolean
side and an equation are no arc holder: the values of `x` they leave need
not be an arc. WINDOW FM and ANCHORED ENDS need every holder of `x` an
arc holder; TEST POINTS reads the others on the forms of their sides.

Each literal is an ARC under an `x`-free GUARD `g`, `g ∧ (b × x ⊟ s ≤ d)`:
the `x` whose multiple `b·x` is one of the `d ⊞ 1` values
`s, s ⊞ 1, …, s ⊞ d` of the cyclic order, start `s`, length `d` and
coefficient `b`. A UNIT arc has `b = 1`, the arcs of the table below; with
`F = 2ⁿ − 1`:

| literal | guard | start `s` | length `d` |
|---|---|---|---|
| `x ⊞ t < u` | `¬(u = 0)` | `⊟t` | `u ⊟ 1` |
| `¬(x ⊞ t < u)` | — | `u ⊟ t` | `F ⊟ u` |
| `u < x ⊞ t` | `¬(u = F)` | `u ⊞ 1 ⊟ t` | `F ⊟ u ⊟ 1` |
| `¬(u < x ⊞ t)` | — | `⊟t` | `u` |
| the same four with `t ⊟ x` | the same | `t ⊟ s₀ ⊟ d`, `s₀` the start of the row at `t = 0` | the same |
| `¬(a·x + q = 0)`, `a` odd | — | `τ ⊞ 1`, `τ = −a⁻¹·q` | `F ⊟ 1` |

Each order row reads the form `y = a × x ⊞ t` of its end as an interval
`[lo, hi]` of the unsigned order, in ARC TERMS, `b` the lesser of `a` and
`⊟a`:
`a × x ⊞ t ∈ [lo, hi] ⟺ b × x ⊟ s ≤ hi ⊟ lo`, `s = lo ⊟ t` for `a = b`
and `s = t ⊟ hi` for `a = ⊟b`. An end on a side reads as the rows read
the end it is: `x ⊞ t < x ⊞ u` on its left side, `x ⊞ t < t ⊟ u`, is the
arc of start `⊟t` and length `F ⊟ (u ⊟ t)` under `¬(t ⊟ u = 0)`, and
`¬(x ⊞ t < x ⊞ u)` the arc of start `⊟u` and length `(u ⊟ t) ⊟ 1`, the
full circle at `u = t`. A NON-UNIT arc, `b ≠ 1`, is read by the order
rows with `b × x` for `x`, `2 × x ⊞ t < 2 × x ⊞ u` among them; TEST
POINTS declines it, and WINDOW FM and ANCHORED ENDS read it. The guard keeps
out the empty interval, which no arc spells: never drop one. CONSTANT RIGHT's
`¬(s < c ⊞ 1)` is the second row with `u = c ⊞ 1`, so it needs no row of
its own; a BOUNDARY equation is
SOLVE's, never an arc. The ORDER ROWS are every row but the disequation's.

THE PAIR MERGE comes first. Each order atom enters by ONE end: its
written end, or, holding `x` on both sides, the end of the side whose
group holds another literal's written end of the other kind, lower
against upper, the left side first, else the end of its left side; read
on the groups alone, the choice does not depend on the order of the
literals. A lower and an upper end so taken in ONE GROUP (the reading,
above), on the form `y = a × x ⊞ t`, make one arc:
`lo* ≤ y ≤ hi*` is `¬(hi* < lo*) ∧ y ⊟ lo* ≤ hi* ⊟ lo*`.
`lo*` and `hi*` are the ends after strictness: `ℓ ⊞ 1` for a strict lower
`ℓ < y`, guarded by `¬(ℓ = F)`, and `υ ⊟ 1` for a strict upper `y < υ`,
guarded by `¬(υ = 0)`. With several lowers or uppers in one group, its
first lower and its first upper in content order merge and the rest stay
single arcs. A merged pair whose length holds a monomial is also kept
SPLIT, as the two arcs its ends make alone, `lo* ≤ y` and `y ≤ hi*`, each
after strictness under its own guard, in content order. ANCHORED ENDS
alone reads the split;
WINDOW FM and TEST POINTS read the merged arc, with its guard, and count
it as one. THE ARC ORDER lists the arcs of ends first, single or merged,
in content order of their first end, then the disequations in content
order.

THE PAIR TEST: an atom built from arcs `i` and `j` passes the WIDTH
GUARD's rule (§3), `|a′| ≤ max(|a|, B)`, `|a|` the widest literal of arcs
`i` and `j` and `|a′|` the variables of their literals but `x`, read off
the cached sets. WHY: each such atom merges the variables of two literals,
and the next level merges again, the widening the width guard exists to
stop.

THE ATOM MERGE, of WINDOW FM's PAIR ATOMS `¬(c < f)`: before a
conjunct is touched, the move builds the form `f` of each pair in turn. A
form with no monomial decides its atom at once, and so does `c = 2ⁿ − 1`:
`T` drops, `F` makes the result `F`. Two pair atoms whose forms differ in
the constant alone, `P ⊞ k₁ ≤ c₁` and `P ⊞ k₂ ≤ c₂`, are two arcs of `P`;
when they hold at most `2ⁿ + 1` points together, `c₁ + c₂ ≤ 2ⁿ − 1`, their
intersection is one arc or empty, and they MERGE into one atom
`P ⊟ s ≤ d`, or into `F` when it is empty. Otherwise both stay. Only the
new pair atoms merge, each into the first earlier one of its form it
merges with. The move declines when a pair fails the pair test (above), or
when more than `window_fm_atoms_max` pair atoms are left after the merge,
the pairs stopping at the first atom past the cap; `x` then stays. Each
atom left goes through SIMPLIFY_ATOM.

- WINDOW FM, every occurrence of `x` an order row of the arcs (above) — a
  disequation of `x` declines: its start holds an inverse — and a WINDOW
  `w`, a unit arc of least length `c`, the first in THE ARC ORDER among
  them. Every arc's LENGTH is a constant, read on its form, which holds no
  monomial:
  `x ⊞ t < x ⊞ t ⊞ 3`, read on its left side as `x ⊞ t < ⊟3`, and a
  merged pair with variable ends both qualify. A non-unit arc `i` needs
  `dᵢ ≥ bᵢ − 1`, and two non-unit arcs decline: a shorter arc is a
  remainder condition on `x`, and a pair of two needs a floor. Each pair
  of arcs `{i, j}`, `j` a unit arc — of two unit arcs the later one —
  gives the pair atom

  ```
  ¬(c_{ij} < bᵢ × sⱼ ⊟ sᵢ ⊞ bᵢ·dⱼ),   c_{ij} = bᵢ·dⱼ + dᵢ
  ```

  which says that `bᵢ × sⱼ ⊟ sᵢ` lies in `[⊟bᵢ·dⱼ, dᵢ]`; over two unit
  arcs, that `sⱼ ⊟ sᵢ` lies in `[⊟dⱼ, dᵢ]`. CONSTANT RIGHT spells the atom
  `bᵢ × sⱼ ⊟ sᵢ ⊞ bᵢ·dⱼ < c_{ij} ⊞ 1`, and BOUNDARY makes it an equation at
  `c_{ij} = 0` (§3). WINDOW FM needs,
  computed in words without overflow, `bᵢ·c + dᵢ ≤ 2ⁿ − 1` for every arc
  `i ≠ w` and `bᵢ·(c + dⱼ) + dᵢ ≤ 2ⁿ − 1` for every pair without `w`. Then

  ```
  ∃x ⋀ⱼ (gⱼ ∧ bⱼ × x ⊟ sⱼ ≤ dⱼ)   ⟺   ⋀ⱼ gⱼ  ∧  ⋀_{ {i,j} } ¬(c_{ij} < bᵢ × sⱼ ⊟ sᵢ ⊞ bᵢ·dⱼ)
  ```

  and `x` leaves `X`. Over exactly two arcs, `j` a unit arc and
  `dᵢ ≥ bᵢ − 1`, WINDOW FM also takes `c_{ij} ≥ 2ⁿ − 1`, over the
  integers: the two arcs ALWAYS MEET, and `∃x` is `gᵢ ∧ gⱼ` alone, with no
  pair atom and so no pair test. No bound on `b` is needed besides these:
  `dᵢ ≥ bᵢ − 1` and the window's condition give `bᵢ·(c + 1) ≤ 2ⁿ`.
  Exact. (1) One pair: with `x = sⱼ ⊞ dⱼ ⊟ z`,
  `0 ≤ z ≤ dⱼ`, `bᵢ × x ⊟ sᵢ` is `e ⊟ bᵢ·z`, `e` the atom's form. As
  integers `e − bᵢ·z` runs down from `e < 2ⁿ` to `e − bᵢ·dⱼ` in steps of
  `bᵢ`. When `e ≤ c_{ij}` it ends at most `dᵢ`, and its first value at or
  below `dᵢ` is above `dᵢ − bᵢ ≥ −1`, so in `[0, dᵢ]`; when `e > c_{ij}`
  every value lies in `(dᵢ, 2ⁿ)`. So the atom holds iff the two arcs
  share a point, `c_{ij} < 2ⁿ` being an integer. (1) needs no window: two
  arcs that always meet have `e ≤ 2ⁿ − 1 ≤ c_{ij}`, so they share a point
  whatever their starts. (2) The family: put
  `x = s_w ⊞ v`. Arc `i` holds `x` iff `bᵢ·v + D` lies in `[0, dᵢ]`
  modulo `2ⁿ`, `D = bᵢ × s_w ⊟ sᵢ`. Over the window, `0 ≤ v ≤ c`,
  `bᵢ·v + D` stays in `[D, D + bᵢ·c]`, which `bᵢ·c + dᵢ < 2ⁿ` lets meet
  one copy `[m·2ⁿ, m·2ⁿ + dᵢ]` at most; let `Vᵢ` be the integer interval
  of the `v`, unbounded, with `bᵢ·v + D` in that copy. By (1) the pair
  atom of `i` and `w` holds iff `Vᵢ` meets the window; let every such atom
  hold, or the result is `F` as it must be. A unit arc `j` then has `Vⱼ`
  in `[−dⱼ, c + dⱼ]`, within `c + dⱼ` of each `v` of the window, so over
  `Vⱼ` the value `bᵢ·v + D` stays within `bᵢ·(c + dⱼ)` of the copy of
  `Vᵢ`, and `bᵢ·(c + dⱼ) + dᵢ < 2ⁿ` keeps it off every other copy: by (1)
  the pair atom of `i` and `j` holds iff `Vᵢ` and `Vⱼ` meet. Integer
  intervals that meet pairwise share a point, the window `[0, c]` among
  them, and that point lies on every arc. The output is a conjunction: no
  case, so WINDOW FM needs no LAST and no cap on its arcs. A literal whose
  form cancels `x` takes `x ← 0` first, as before FM. Its pair atoms go
  through THE ATOM MERGE (above).
- ANCHORED ENDS, where WINDOW FM declines: every occurrence of `x` an order
  row of the arcs (above) — a disequation declines — each merged pair
  SPLIT (above) read as its two arcs. The WINDOW `w` is a unit arc of
  constant length `c`, the least such length, the first in THE ARC ORDER
  on a tie; no other window is tried. Every other arc `j`, of coefficient
  `bⱼ` and a length `dⱼ` that may be any term, is
  - START-ANCHORED at `kⱼ` when the form `bⱼ × s_w ⊟ sⱼ` holds no monomial,
    its constant is `kⱼ`, and `kⱼ + bⱼ·c ≤ 2ⁿ − 1` over the integers — a
    unit arc starting `kⱼ` before the window;
  - END-ANCHORED at `kⱼ` when the form `sⱼ ⊞ dⱼ ⊟ bⱼ × s_w ⊟ bⱼ·c` holds no
    monomial, its constant is `kⱼ`, and `kⱼ + bⱼ·c ≤ 2ⁿ − 1` — a unit arc
    ending `kⱼ` past the window;

  the products computed in words without overflow. ANCHORED ENDS needs
  every arc but `w` anchored, all in one direction:

  ```
  every other arc end-anchored:      ∃x φ   ⟺   φ[x ← s_w ⊞ c]
  every other arc start-anchored:    ∃x φ   ⟺   φ[x ← s_w]
  ```

  `φ` the literals holding `x`, the window's own included, and `x` leaves
  `X`. Every other arc anchored both ways takes the end, `s_w ⊞ c`: both
  instances are exact, and they spell the result differently. It is
  ENUMERATE with one instance, at the window's last or first value, for
  any number of values. Each literal's instance is its own conjunct, never
  joined: a conjunct that is no literal reads every variable in it as
  unread, which would strand a sibling. The window's instance is its
  guards; another arc's is its guard and its REACH atom `¬(dⱼ < kⱼ)`, the
  arc reaching the window, spelled as the literal at that point:
  `hi < x ⊞ 7` beside the window `x < 5` gives `hi < 11`. A reach atom
  holds the variables of one literal but `x`, so it passes THE PAIR TEST
  by itself and no pair atom is built; one with no variable folds, `T`
  dropping and `F` making the result `F`. Exact: put `x = s_w ⊞ v`,
  `0 ≤ v ≤ c`, the values the window holds. A start-anchored arc has
  `bⱼ × x ⊟ sⱼ = kⱼ + bⱼ·v`, an integer of `[kⱼ, kⱼ + bⱼ·c]` that never
  wraps, so it holds `x` iff `kⱼ + bⱼ·v ≤ dⱼ`: a PREFIX of the window,
  which holds `v = 0` unless it is empty. An end-anchored arc has
  `bⱼ × x ⊟ sⱼ = dⱼ ⊟ (kⱼ + bⱼ·(c − v))`, the bracket again an integer of
  `[kⱼ, kⱼ + bⱼ·c]`, so it holds `x` iff `kⱼ + bⱼ·(c − v) ≤ dⱼ`: a SUFFIX,
  which holds `v = c` unless it is empty. Each literal is its guard and
  its arc, every arc but the window is monotone along the window in one
  direction, so the end those arcs share satisfies every literal iff some
  value of the window does. The static condition keeps the anchoring
  exact: past it the integer wraps inside the window, and the arc's values
  there need be no prefix or suffix. An anchored arc is the one exception
  to the constant length WINDOW FM asks of every arc: its constant
  offset to the window stands in for it. No multiplier enters: at the
  window's end `bⱼ × x ⊟ sⱼ` folds into a constant. The output is a
  conjunction, so ANCHORED ENDS needs no LAST and no cap on its arcs;
  `window_fm_atoms_max = 0` switches it off with WINDOW FM. A
  literal whose form cancels `x` takes `x ← 0` first, as before FM.

The last two moves take a variable `x` LAST in the part: every conjunct
holding `x` holds no other variable of `X`, which makes their output free
of `X`. A literal whose form cancels `x` takes `x ← 0` first, as before FM
and COUNT. Their output is a disjunction, so each has a cap; under an
enclosing `∀` it dualises into clauses that `EXPAND` multiplies (below).

- ENUMERATE, `x` with a CONSTANT UPPER BOUND — an upper bound of FM's on
  `x` itself whose end is a constant `c`, `x < c` or `¬(c < x)`, or read
  through a spelling, as `¬(x′ < c)` and `¬(x ⊞ c < c)` are `x ≤ c′` —
  and at most `enum_max` values the constant bounds allow: those from the
  greatest constant lower bound to the least constant upper bound, both
  ends inclusive after strictness, the lower end `0` when there is no
  constant lower bound:

  ```
  ∃x φ   ⟺   ⋁ⱼ φ[x ← j]      over the values j the constant bounds allow
  ```

  They are built over the
  conjuncts holding `x` alone, the others untouched, and each is SIMPLIFIED
  (inv. 6): one that folds to `T` makes the result `T`, one that folds to
  `F` drops. No other occurrence needs to be read — products, opaque
  operators and negative trees take the substitution as SOLVE's do — but
  ENUMERATE declines when `x` is free in a binder unit, a conjunct or one
  nested inside a conjunct. WHY: every instance
  would copy the unit, and enclosing blocks then sweep every copy. It is
  the formula-level twin of the sweep's NARROWING (`BIT_BLAST`, below).
- TEST POINTS, every conjunct holding `x` a literal: an ARC HOLDER (the
  arcs, above) or a literal `p < q`, `p = q` or a negation read on the
  FORMS of its sides. The arc holders are read as the arcs read them, THE
  PAIR MERGE first, a merged pair one arc with its guard; every arc must be
  a unit arc, the disequation row among them, and a non-unit arc declines.
  Every other literal is read on its forms. A side is read on its form
  (§1). A FORM OF THE SIDE IN `x` is that form with every `min` or `max`
  atom holding `x`, at any depth, read at the form of one of its
  operands: `min(s, t)` is `s` or `t` at every value. The side is
  PIECEWISE UNIT when each such form holds `x` in the monomial `x` alone,
  with coefficient `0`, `1` or `−1`; `x` under any other operator, in a
  product or in a Boolean atom declines. A monus and a distance need no
  row: `s − min(s, t)` reads as `0` or `s − t`, `s + t − 2·min(s, t)` as
  `t − s` or `s − t`. A literal is taken when both sides are piecewise
  unit and no two COMPARED forms hold `x` with opposite signs; forms
  standing on one side are not compared (`min(x, a) ⊟ min(x, b) < u` is
  taken; `|x − a| ⊞ |x − b| ≤ d` declines: `2·x`). A BOUNDARY
  disequation and a complement are read on their forms, as every side
  is.

  THE STARTS. An arc gives ONE start, its own `s` (the arcs' table): a
  merged pair the start of its merged arc, its lower end's on `x ⊞ t` and
  its upper end's on `t ⊟ x`. Every other literal gives the breakpoints of
  its sides and its own starts. A side's BREAKPOINTS are, for each `min`
  or `max` atom holding `x`, at any depth, and each pair of a form `P` of
  one operand and a form `Q` of the other, the starts of `P < Q` and of
  `¬(P < Q)`. A literal's own starts are, per pair of a form of its left
  side and one of its right side, the ONE start of the literal read on
  that pair; an equation is read on its difference `p`, each form of `p`
  against `0`. A start is that of the arc (above) of the end the pair
  gives the form holding `x`, the left one when both do, with no guard:

  | read on a pair of forms | start | negated |
  |---|---|---|
  | `x ⊞ t < u` | `⊟t` | `u ⊟ t` |
  | `u < x ⊞ t` | `u ⊞ 1 ⊟ t` | `⊟t` |
  | `t ⊟ x < u` | `t ⊟ u ⊞ 1` | `t ⊞ 1` |
  | `u < t ⊟ x` | `t ⊞ 1` | `t ⊟ u` |
  | `x ⊞ t < x ⊞ u` | `⊟t` | `⊟u` |
  | `t ⊟ x < u ⊟ x` | `u ⊞ 1` | `t ⊞ 1` |
  | `x ⊞ t = 0` | `⊟t` | `1 ⊟ t` |
  | `t ⊟ x = 0` | `t` | `t ⊞ 1` |

  A pair neither form of which holds `x` gives none. The CANDIDATES are the
  starts so collected: the arcs' starts and, over the other literals `L`,
  `T(L)`, the breakpoints of `L`'s sides and its own starts. With `gⱼ` the
  guards of the arc `j`,

  ```
  ∃x ⋀ⱼ Lⱼ(x)   ⟺   ⋀_{arcs j} gⱼ  ∧  ⋁_τ ( ⋀_{arcs j, sⱼ ≠ τ} Aⱼ(τ)  ∧  ⋀_{others L} L[x ← τ] )
  ```

  over the candidates `τ`: an arc writes nothing at its own start, and
  elsewhere `Aⱼ(τ)`, for a merged pair its ARC ATOM `¬(dⱼ < τ ⊟ sⱼ)` where
  that passes the width rule (below), else the instances of its two
  literals, and for an arc of one literal its instance `Lⱼ[x ← τ]`. A
  literal holds on the `x` where, for some choice of forms, the choice is
  the one in force and the literal holds on it. Walking down from a common
  point, the first point left lies just below a start of one literal's
  set: a breakpoint, the arc of the literal on one pair, or an arc's
  start; if the walk never leaves, every value is common and any candidate
  shows it, so the move needs one: with no candidate it declines. The
  guards are free of `x`, and under them an arc of one literal is that
  literal, a merged pair its two literals; an arc atom holds at `τ` iff
  `τ` lies on the arc, which its own start always does. A wrong candidate
  only fails, so no guard keeps out an empty arc of a breakpoint or of an
  own start. Over arcs alone the move is
  `⋀ⱼ gⱼ ∧ ⋁ᵢ ⋀_{j≠i} Aⱼ(sᵢ)`: some point lies on every arc iff the start
  of one lies on all the others.

  A CANDIDATE is a form, spelled as a lone term and deduplicated as that
  term, the arcs' starts collected first in THE ARC ORDER, a candidate met
  again keeping the literal it was first read from; it is the own start of
  every arc whose start is spelled so. A candidate that is the constant
  `0` is the terminal, as THE MONOTONE MOVE builds its end, since the hooks
  fold `min` and `max` against the terminals alone. The instances keep
  their `min` and `max`, now free of `x`, each arc atom goes through
  SIMPLIFY_ATOM, and each disjunct is SIMPLIFIED (inv. 6), as ENUMERATE's
  instances: one that folds to `T` leaves the guards alone, one that folds
  to `F` drops.

  The reading declines once a term has more than `test_points_max` forms,
  and the candidates are counted as they are collected, the move declining
  at the first distinct one past `test_points_max`. THE WIDTH RULE, tested
  before anything is written: every instance passes THE PAIR TEST (above)
  of its literal and the literal its candidate was read from — an arc's
  start is read from its literal, a merged pair's from its lower literal
  on `x ⊞ t` and its upper one on `t ⊟ x` — else the move declines. A
  merged pair writes its arc atom where that passes the WIDTH GUARD's rule
  (§3), `|a′|` the variables the atom holds and `|a|` the widest of the
  pair's two literals and the literal its candidate was read from, else
  its two instances, each tested as an instance. A guard is not tested: it
  compares two sides the formula holds, each from one literal, as an atom
  of FM_BOUNDS does. The move declines too when a conjunct holding `x` is
  no literal it takes, a binder unit among them, as ENUMERATE, and when
  `x` has a ring-linear equation of valuation `0`: that is SOLVE's, and a
  SOLVE its guard refused must not come back through the laxer pair test.
  FM keeps its cases, every arc anchored at `0` or `F`, or every literal
  with an end on one form of odd coefficient, a disequation only as its
  BOUNDARY end: there its conjunction over the pairs beats a disjunction.
  COUNT runs first, and keeps the case it answers `T`.

In the final pass THE MONOTONE MOVE, FM its first case, then WINDOW FM
and ANCHORED ENDS go before ENUMERATE and TEST POINTS: their output is a
conjunction. Under an enclosing `∀` a disjunction of disjuncts of
`m₁, …, m_v` atoms dualises into clauses that `EXPAND` multiplies into
`m₁·…·m_v` CASES. Where both last moves apply, the one of fewer cases
goes, ENUMERATE on a tie, both counted on the reading before anything is
written, each an upper estimate before folding: ENUMERATE's `hᵛ`, `v` its
values and `h` the literals holding `x` that hold another variable — a
literal of `x` alone folds at a constant; TEST POINTS' the product over
its candidates of the atoms of that disjunct, a merged pair `1` as its arc
atom and `2` as its instances, every other literal `1` and the
candidate's own arc none. `x < 3` beside the ranges `c ≤ x ⊞ t ≤ d` and
`e ≤ x ⊞ s ≤ f` counts `4³ = 64` for ENUMERATE and `2³ = 8` for TEST
POINTS, three candidates of two atoms; `x < 4 ∧ min(x ⊞ r, t) < u` counts
`1⁴ = 1` against `1·2·2 = 4`. WHY the caps: the cases grow as powers, 8
at three candidates of two atoms, so three such results fit
`expand_case_max`.

**The guard on SOLVE.** SOLVE's substitution — `x ← w`, or the mask, whose
witness in a unit's atoms is `R·M_{n−v} ∪ x·M_{n−v}′` — passes the WIDTH
GUARD (§3), `e` its pin, all or nothing as the pin of a bound variable does.
The rewrites to admit are those of every atom that mentions `x` inside a
binder unit of the part, in both passes, and in the SAFE pass also those of
every other atom of the part that mentions `x`. Refused, SOLVE does not
apply: `e` stays as it stands, an equation and so no bound and no
disequation, which leaves `x` to no FM and to no COUNT that takes it out;
the ALL pass CONVERTS
every ring-linear disequation of `x`, as for a variable without an equation,
unless `x` fails `RE_CHECK`, which leaves it no move at all. WHY: on an
unrolled program each step's state word solves to the previous one plus
the step's inputs while a sibling word stays under arithmetic, so
the part re-wraps anyway and every step adds a summand to each atom the
substitution reaches. A unit's atoms are always swept again — a unit is
decided wholesale or re-pushed — so a widening there is never free; the ALL
pass is kept only when the part ends fully pure, so its own atoms are
guarded in the SAFE pass alone. A non-ground `t` puts `≫` into `R`, so the
mask never enters a unit; a ground witness always passes, so a substitution
that closes a unit is never refused.

THE ARM-WISE TEST. A LATTICE WITNESS is a `w` of SOLVE with `v = 0` whose
lone-term spelling is ONE `min` or `max` atom `μ` with operands `s`, `t`,
each affine by the guard's shape test (§3): a chain arm
`min(min(a, b), c)` and a clamp in an arm are not. Every other non-affine
witness is guarded as above. The RECEIVING LITERALS are the conjuncts but
`e` that hold `x`, each read whole before anything is built. The test
passes when each one is a literal of one of three rows:
1. WHOLE SIDE: `x` a whole side of an order atom, read on its form, the
   complement `x′` included, the other side free of `x`, or a BOUNDARY
   equation `x = 0` or `x = F` (§3) or its negation, read on its
   difference, either polarity, or a literal whose form cancels `x`.
   Written once, `L[x ← μ]`, its rewrite admitted when
   `|(FV(L) ∖ {x}) ∪ FV(s) ∪ FV(t)| ≤ max(|L|, B)`. SPLIT MIN/MAX takes
   it at its turns by its own scope, protection and spelling, and RANGE
   RENAME may take an arm variable first.
2. DISTRIBUTED: any other literal whose DIRECTION (above) is UP under a
   `min`, DOWN under a `max`, read with no anchor — LOCAL never
   certifies, and LOCAL BY RANGE reads `x` at `[0, F]`, then at the HULL
   of the arms, `[min(lo s, lo t), max(hi s, hi t)]` by their STATIC
   RANGES, never between bounds. Written as the two halves `L[x ← s]` and
   `L[x ← t]`, each its own conjunct, each rewrite admitted by the guard
   as that of an affine witness, `s`, resp. `t`.
3. KEPT WHOLE: a literal of the other direction, read as in row 2, whose
   terms reach `x` through no monus and no sum of LOCAL BY RANGE. Written
   once, `L[x ← μ]`, never as a clause, and admitted as row 1.

Any other receiving literal fails the test: a conjunct that is no literal,
a negative tree holding `x` among them; a ring-linear (dis)equation of `x`
that is no BOUNDARY spelling, `x = s` among them, which has no direction;
a literal with no direction read so, `μ` landing in a sum LOCAL BY RANGE
does not certify at the hull among them; a literal of row 3's direction
through a monus or such a sum. A literal with `x` and an arm as its two
whole sides is a row-1 literal like any other: LATTICE ROWS (§3) fold its
image to `T`, `F` or a literal over the arms. Exact: for a set `φ` of
words, `φ(min(s, t)) ≡ φ(s) ∧ φ(t)` for all `s`, `t` iff `φ` is closed
upward, and dually for `max`; an UP literal is so on the whole line, or,
certified at the hull, on the hull, which holds `μ`, `s` and `t`. A
literal written once is the substitution itself.

The units' test is unchanged: a lattice witness is not affine, so a binder
unit holding `x` refuses it in both passes. The arm-wise test stands in
for the test over the part's other atoms. Passed, with `a ∈ {1, 2ⁿ − 1}`,
SOLVE writes the rows in both passes alike and is safe. Failed, or with
another odd `a`, the SAFE pass refuses it and the ALL pass substitutes
`x ← μ` in every holder, an unsafe move. Cost: one direction per
receiving literal, two halves at most; along a chain whose two arms both
hold the next variable the halves double per SOLVE, the width rule ends
that at `2^(B − |L|)`, and equal halves are one conjunct.

THE MULTIPLE's witness is `t`, the lone-term spelling of `q`, and the
rewrites to admit are those of the literals it rewrites. They are the
part's own, so the ALL pass rewrites them unguarded and the SAFE pass guards
them, all or nothing over the literals of valuation `≥ v`. Refused, there
is no multiple, and `x` keeps its literals as they stand. An order atom
mixing a side of valuation `≥ v` with one below keeps `x`, which the
guard's width does not count. PROP 3 needs no guard: its atom holds the
variables of `e` but `x`.

Every atom the step builds stays in the backed regime: an equation's sides
are BDDs, each arithmetic leaf spelled by `NORMALIZE_ARITH` (§3, the backed
rule), never through the plain regime's PIN or TWO SIDES spelling, which
would move an isolated `x` back under `⊞` — `g(x) = z ⊟ y` would become
`g(x) ⊞ y = z`. An order atom stays plain. A substitution is `[x ← t]` (§3),
a compose plus the rewrite inside the leaves (§1), as for `TRY_WITNESS`'s
pins, and RANGE RENAME's is `[g ← x]`, the same primitive with a term key;
each move's result is SIMPLIFIED (inv. 6).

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
SAFE moves alone — FOLD, COUNT, THE MONOTONE MOVE, RANGE RENAME, THE PAIR
RULE, SPLIT MIN/MAX, WINDOW FM, ANCHORED ENDS,
ENUMERATE, TEST POINTS, SOLVE with `v = 0` and `a ∈ {1, 2ⁿ − 1}` guarded over the whole
part, a lattice witness by THE ARM-WISE TEST, PROP 3, and the
MULTIPLE with `a ∈ {2ᵛ, 2ⁿ − 2ᵛ}` when PROP 3 follows, guarded over the
literals it rewrites — which bring no new multiplier, no mask and no atom
the width guard refuses into an atom holding a variable of `X`. PROP 3
replaces `e` by `e` without `x`, scaled by a power of two. A multiple that
leaves a residue runs in the ALL pass alone. WHY: the SAFE pass keeps only
what eliminates, as its SOLVE does, and a multiple that leaves `x` would
widen atoms without removing it. A multiple the SAFE pass would not take
counts as unsafe in the ALL pass. TEST POINTS builds `a⁻¹·q` and new
sums at the arcs' starts, and ENUMERATE and TEST POINTS copy conjuncts,
but only into atoms free of `X`, which never reach this block's tier 2 or
solver; so both run in both passes and neither counts as unsafe, and an
ALL pass that fired no unsafe move takes the SAFE pass's
steps. WINDOW FM brings no inverse and no mask; a block variable in both
starts of a pair gets the sum or difference of its two coefficients there —
`x ⊞ y < 3 ∧ x ⊟ y < 3` gives `2·y ⊞ 2 ≤ 4` — and a pair atom scales a
start by a coefficient of the formula, `bᵢ × sⱼ`; so WINDOW FM too runs in
both passes, does not count as unsafe, and stays in a part that does not
end fully pure.
So does ANCHORED ENDS: it brings no inverse and no mask, and its
instances scale nothing, `bⱼ × x` folding into a constant at the window's
end.
SOLVE by THE ARM-WISE TEST brings no inverse and no mask: every
atom it writes holds the variables of one receiving literal and of `μ`,
under the width rule, and a literal written once holds `μ`, whose
operator the part held in `e` already. COUNT only
removes literals, so a COUNT that sets literals aside is safe too, COUNT
against the pivot among them, and so is FOLD, which builds no atom. THE
MONOTONE MOVE is safe: an end read through a spelling or on a side holds
only variables of its literal, its coefficients the literal's or their
negation, a BOUNDARY end is a constant, and FM on one odd form writes no
coefficient of the form, so an atom of FM_BOUNDS, two ends compared,
brings no inverse and no mask and holds the variables of two bounds
alone; a direction
never passes `×`, nor `⊞` but in
LOCAL's `x − r` and `r − x`, their complements, and LOCAL BY RANGE's
`c·T` beside its rest, so `x` stands only under `min`, `max`, `≫`, `/`,
`′`, a monus and those sums, and an end enters there with coefficient
`±1` or under `c`, a coefficient the literal held, under a `min` or `max`
with anchor ends when clamped, bringing no inverse and no mask; an
instance holds the variables of one literal and one bound, an anchor end
holding only variables of its literal or none, and the width rule bounds
it, as WINDOW FM's `bᵢ × sⱼ`. RANGE
RENAME is safe: each atom it rewrites keeps or loses variables, its range
bound holds only variables of an atom that held `g`, a bound on an operand
written with `x` holds only variables of that bound, and an atom it builds
through bounds holds those of `g` and one bound, under the width rule, or
of two bounds, an atom of FM_BOUNDS; a form-level rename writes `k·x` for two monomials of one
form, `k` a coefficient that form held, and for `|x − E|` subtracts
`k·AF(E)`, whose variables the form held, so it brings no inverse and no
mask. THE PAIR RULE is safe: each atom it rewrites keeps or
loses variables, and its bound holds its two variables alone. SPLIT
MIN/MAX is safe: a half of a lattice row is its literal with one side
narrowed to an arm, a half of THE ABS ROW holds no variable its literal
did not and no multiplier but `−1`, and a half of THE LIFT ROW holds no
variable its literal did not, its coefficients the literal's or `c` times
one of an arm's, which the certificate keeps below `2ⁿ`; none brings an
inverse, a mask or a wider atom, and none needs a width test.
The SAFE pass runs from the part as it entered: a safe move after an
unsafe one may read its terms. It starts with no candidate tried, so it
splits at each turn too.

A part whose variables are not of one arithmetic type, or that holds a
cast, is left as it is: every form here is read at one width. So is a part
of width 1, which has no form (§1).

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
        φ ← FOLD(φ)                                 // both passes; drops
                                                    //   literals alone
        for x a candidate COUNT takes:              // first: a substitution
            φ ← COUNT(x, φ)                         //   reaching its disequations
            if COUNT set nothing aside: X ← X ∖ {x} //   could spoil the count;
                                                    //   x is taken again after
                                                    //   a drop in part; a pivot
                                                    //   is always set aside
        if φ ∈ {T, F}: return φ
        x ← the first candidate of X ∖ tried in PIVOT ORDER
        if none: exit the loop
        tried ← tried ∪ {x}
        while RANGE RENAME applies to x:            // both passes; reads the
            φ ← RANGE RENAME(x, φ)                  //   plain bounds alone
        if THE PAIR RULE applies to x:              // both passes; the
            φ ← THE PAIR RULE(x, φ)                 //   partner's turn stays
        φ ← SPLIT MIN/MAX(φ) of the literals        // both passes; no COUNT
                holding x whose lattice term holds  //   before ISOLATE_VARIABLE
                x, a protected operand's term kept
        φ, outcome ← ISOLATE_VARIABLE(x, φ, moves)
        if outcome = ELIMINATED: X ← X ∖ {x}        // SETTLED or STUCK: x stays
    // Every candidate has had its turn, so no operand is protected.
    φ ← SPLIT MIN/MAX(φ) of the literals whose lattice term holds a
            variable of X
    φ ← FOLD(φ)
    // The final pass, in both passes: a candidate is tried once, so one a
    // sibling's later move left LAST is taken up again here; LAST is read
    // after the split.
    for x a candidate of X, in content order, LAST in φ (every conjunct
            holding x holds no other variable of X):
        if THE MONOTONE MOVE applies to x:                  // FM its first
            φ ← THE MONOTONE MOVE(x, φ)                     //   case; no cap
        else if WINDOW FM applies to x: φ ← WINDOW FM(x, φ) // ≤ window_fm_atoms_max
                                                            //   pair atoms
        else if ANCHORED ENDS applies to x:                 // no cap: one
            φ ← ANCHORED ENDS(x, φ)                         //   instance a
                                                            //   literal
        else if ENUMERATE or TEST POINTS applies to x:      // ≤ enum_max
            φ ← the one of fewer cases(x, φ),               //   values, ≤
                ENUMERATE on a tie                          //   test_points_max
                                                            //   candidates
        else: continue                                      // x stays STUCK
        X ← X ∖ {x}                     // the output is free of X: no
    return φ                            //   sibling changes, one pass

ISOLATE_VARIABLE(x, φ, moves) → (φ, ELIMINATED | SETTLED | STUCK):
    // Each move at most once, in this order; SAFE skips RENAME, CONVERT and
    // the mask. FM, THE MONOTONE MOVE's first case, first, on its own
    // condition; failing RE_CHECK, x then takes SOLVE, the mask aside, then
    // THE MONOTONE MOVE, then WINDOW FM, then ANCHORED ENDS.
    if FM applies to x: return (THE MONOTONE MOVE(x, φ), ELIMINATED)
    checked ← RE_CHECK(x)
    if moves = ALL and checked and RENAME applies to x: φ ← RENAME(x, φ)
    refused ← false
    if x has a ring-linear equation:
        e ← one of least valuation v, first in content order ; p = a·x + q
        if v = 0 and (moves = ALL or a ∈ {1, 2ⁿ − 1}):
            if the guard on SOLVE admits it (above):
                return (SOLVE(e, φ), ELIMINATED)
            refused ← true
        if v > 0:
            if COUNT against the pivot e takes x: φ ← COUNT(x, φ)
            H ← the literals but e with an occurrence c·x, v(c) ≥ v
            prop3 ← every conjunct holding x but e is in H and holds
                    no other occurrence, or its form cancels x
            safe ← prop3 and a ∈ {2ᵛ, 2ⁿ − 2ᵛ} and the guard on the
                    MULTIPLE admits H (above)
            if H ≠ ∅ and (moves = ALL or safe):
                φ ← the MULTIPLE in H               // unsafe unless safe
            else if H ≠ ∅: prop3 ← false
            if prop3:
                return (PROP 3(e, φ), ELIMINATED)   // the cancelling ones
                                                    //   take x ← 0
            checked ← RE_CHECK(x)                   // the residue, read anew
            if moves = ALL and checked and x is in no order atom:
                if the guard on SOLVE admits it:    // decided before CONVERT
                    φ ← CONVERT every ring-linear disequation of x of
                            valuation < v
                    φ ← SOLVE(e, φ)                 // the mask; x stays
                else: refused ← true
    if not checked:
        if THE MONOTONE MOVE applies to x:
            return (THE MONOTONE MOVE(x, φ), ELIMINATED)
        if WINDOW FM applies to x: return (WINDOW FM(x, φ), ELIMINATED)
        if ANCHORED ENDS applies to x:
            return (ANCHORED ENDS(x, φ), ELIMINATED)
        return (φ, STUCK)                           // skipped; x stays as it is
    if moves = ALL and (x has no ring-linear equation or refused):
        φ ← CONVERT every ring-linear disequation of x
    // FM included: RENAME and CONVERT can give its condition.
    if THE MONOTONE MOVE applies to x:
        return (THE MONOTONE MOVE(x, φ), ELIMINATED)
    if WINDOW FM applies to x: return (WINDOW FM(x, φ), ELIMINATED)
    if ANCHORED ENDS applies to x: return (ANCHORED ENDS(x, φ), ELIMINATED)
    if x is under no arithmetic operator and in no order atom:
        return (φ, SETTLED)
    return (φ, STUCK)
```

```
FM_BOUNDS(lowers, uppers):
    // A LOWER bound ℓ: ℓ < x (strict) or ¬(x < ℓ) (non-strict); an UPPER υ:
    // x < υ (strict) or ¬(υ < x) (non-strict), as written or read through a
    // spelling (the reading), ¬(x ⊞ y < x) the non-strict upper y′.
    // ¬(x = 0) is the strict lower 0, ¬(x = 2ⁿ − 1) the strict upper
    // 2ⁿ − 1; CONSTANT RIGHT's
    // ¬(x < c ⊞ 1), the spelling of c < x (§3), is the non-strict lower
    // c ⊞ 1. Some x exists iff every lower end lies at or below every upper
    // end — over the unsigned order, a conjunction over the pairs, no case.
    // FM on one odd form reads its bounds with that form for x.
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
is never flattened.

```
ELIMINATE_PURE_FINITE_CLAUSE(clause, X, ctx):
 1. // opaque? = the atomless step-1 condition plus arithmetic holding a
    // variable of X — an X-free one is a leaf (PURE RELATIVE TO X, §1) — MINUS
    // binder units with recursively pure bodies and MINUS LINEAR conjuncts
    // the guard accepts, both swallowed into the tier-2 query (§4). A no-op
    // when called from the router, whose split already guarantees it.
    frozen, clause, X ← FREEZE_OPAQUE_COMPONENTS(clause, X, opaque?)
    if X = ∅: return frozen
 2. f, comps, negatives, clause ← SQUEEZE(clause, X)
    negatives, clause, X ← SUBSUME_NEGATIVES(f, clause, X, ctx)
    //   modulo the whole f: the strongest test; a variable subsumption drops
    //   from X sat in no positive, so comps stand
    if X = ∅: return SIMPLIFIED_AND_JOIN(frozen, clause)
 3. pos ← POSITIVE_CONDITION(comps, ctx)  // exact in ANY BA (thm:boole-const
    if pos = F: return F                  //   per component); implied by the
                                          //   clause, so F here decides even
                                          //   before tier 2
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

FINITE_TIER2(clause, X, ctx) → formula:
    // Tier 2 — two or more negatives in every DNF clause (several negative
    // conjuncts, or a nested tree's non-literal members), a swallowed
    // binder unit, or a LINEAR conjunct. NP-complete even closed, so
    // the ladder inside the tier is by representation cost (inv. 8): one
    // shared BDD sweep, then the solver on a closed query (inside
    // DECIDE_FINITE), then
    // surrender — never the 2^k formula expansion. A negative tree blasts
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
    // re-wrapped survivors and decides the closed query.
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
    // An open query GIVES UP when its sweep stops on the node budget or it
    // is skipped. Its sweep would build again the projection of a unit that
    // gave up under this budget or a larger one: a unit on the clause's
    // skeleton — under an alternation the NEG of an inner query's re-wrap —
    // or its own re-wrap, asked again. Skipping loses at most an early T/F
    // detection (§1, cache scope).
    w ← REWRAP(clause, X)
    held ← the largest gave_up[u] over u = w and every unit u on clause's
           ∧/∨/¬ skeleton, units opaque; ⊥ when there is none
    r ← DECIDE_FINITE_OPEN(q, ctx, held)       // T: q valid, F: q unsat
    if r ≠ undecided: return r
    clause ← FOLD_SMALL_UNITS(clause, ctx)
    U ← REWRAP(clause, X ∩ FV(clause))
    if r gave up and X ∩ FV(clause) ≠ ∅:
        // NEG(U) fills U's neg slot, which the enclosing run's dualisation
        // reads.
        for u in {U, NEG(U), w}:
            gave_up[u] ← max(gave_up[u], ctx.qbf_open_node_max)
    return U
    // Open and undecided: re-wrap and wait for an enclosing block to close —
    // and then decide — the unit (§4). Exact open elimination (Hall's theorem
    // on the negatives' coefficient minterms; ch. 2 §Distinct Representatives,
    // thm:main-ineq) is deliberately not used: 2^k-governed, and its
    // cardinality conditions leave the pure fragment (popcount arithmetic).
```

**The blast.** `bv[n]` is the powerset algebra of its `n` atoms `a₁ … aₙ`, and
`u ↦ (a₁ ≤ u, …, aₙ ≤ u)` is a BA isomorphism `bv[n] ≅ bool^n`: every PURE
operation acts per bit, and no operation couples two bit positions — the same
coordinatewise-ness whose failure under arithmetic (a carry couples bits)
drives the router's split. `BIT_BLAST` rides the isomorphism compositionally —
terms, atoms, connectives, quantifiers — so `q` holds in `bv[n]` iff its blast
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
    // the sweep by about 2ᵏ and c — what the guard estimates (§9). Past the
    // budget, ASK: sweep and solver blow up on different instances — a
    // complementary fallback. q holds no arithmetic beyond LINEAR, so ASK
    // poses the owner's decision for LINEAR content.
    k ← CANONICALISE_BINDER_IDS(FINISH_TERMS(q))      // ASK's key
    if ctx.qbf_memo[k] exists: return ctx.qbf_memo[k]
    if ctx.solver_memo[k] = sat:   return T   // constant before exponential
    if ctx.solver_memo[k] = unsat: return F   //   (inv. 8): a verdict from an
                                              //   earlier budget fallback
                                              //   decides without re-running
                                              //   the sweep; a cached
                                              //   `unknown` stays a miss —
                                              //   the sweep may still succeed
    r ← the BDD sweep over BIT_BLAST(q), budgeted by ctx.qbf_node_max
    if r ∈ {T, F}: ctx.qbf_memo[k] ← r ; return r    // mathematical truth —
                                                     //   never flushed (§1)
    ASK(q, ctx, LINEAR):                             // cached in solver_memo
                 sat ⇒ return T, unsat ⇒ return F,
                 unknown ⇒ ctx.taint_count ← ctx.taint_count + 1 ; return unknown
                                                     //   under ITS flush rule;
                                                     //   the budget bound and
                                                     //   nothing decided: a
                                                     //   taint source (§1,
                                                     //   cache scope)
```

```
DECIDE_FINITE_OPEN(q, ctx, held) → T | F | undecided:
    // q: OPEN in Z = FV(q), otherwise as DECIDE_FINITE's. ONE PROJECTION
    // answers both closings: the sweep of ∀Z.q with Z's bits left free
    // builds B(Z), the BDD of q itself — whatever q's shape: a junction is
    // built whole, as the relational product or the conjunction of its
    // members, its own block's bits abstracted and Z's kept — and then
    // ∀Z.q holds iff B = 1 and ∃Z.q iff B ≠ 0. No closing sweeps on its own.
    kA ← CANONICALISE_BINDER_IDS(FINISH_TERMS(∀Z.q))
    kE ← kA with its Z binders flipped    // canonical: ids depend on depth
                                          //   alone
    // DECIDE_FINITE's table reads, per key: qbf_memo, then a sat/unsat
    // entry of solver_memo; a cached `unknown` stays a miss.
    if kA reads T: return T
    if kE reads F: return F
    if kA reads F and kE reads T: return undecided
    // held: FINITE_QUERY's, ⊥ on every other path, so no closed query and
    // no solver path reads gave_up. A skip comes after the table reads and
    // the check point (§3), and like a stopped sweep it GIVES UP.
    if held ≠ ⊥ and ctx.qbf_open_node_max ≤ held:
        ctx.taint_count ← ctx.taint_count + 1
        return undecided, given up
    B ← the BDD sweep over BIT_BLAST(kA), Z's bits free and unnarrowed,
        budgeted by ctx.qbf_open_node_max
    if B was built:                       // mathematical truths — never
        ctx.qbf_memo[kA] ← (B = 1)        //   flushed (§1)
        ctx.qbf_memo[kE] ← (B ≠ 0)
        B = 1 ⇒ return T ; B = 0 ⇒ return F ; else return undecided
    // The budget stopped B: no ASK. The enclosing block that closes the
    // re-wrap decides it, through DECIDE_FINITE and its ASK. Only the node
    // budget gives up: a FAIL, a check point, the full-table flag and the
    // id width do not.
    ctx.taint_count ← ctx.taint_count + 1   // ONE taint source per query: the
    return undecided, given up              //   one stopped sweep is its one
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
    // The theory reads ψ in FINISH_TERMS' spelling.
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
| `PUSH_OVER_DISJUNCTION`, `PUSH_OVER_CONJUNCTION` scope narrowing | a disjunct lowers the sum — its own disjunctive conjuncts lie inside it, below the disjunction's count; one part of the split is a proper sub-conjunction at no higher sum; the settle move strictly shrinks `X`; its replacement may hold one positive per component and a negative tree over the remaining variables (§7), conjuncts like any other to the smaller block, and a disjunction of the isolation's ENUMERATE or TEST POINTS, free of the sub-block, which the smaller block takes through 2d or `EXPAND` like any ∨, its cases counted by the case budget |
| `TRY_FAST_PATHS` (2a, 2b) | leaves: both go straight to `ELIMINATE_BLOCK` — 2a's as one clause `⋀P ∧ l` per negative leaf plus the one clause `⋀P` — never back into `PUSH_BLOCK` |
| the witness and case-witness steps (§6) | `X` strictly shrinks — the pin or case pin deletes its binder before re-entry; the residual it leaves is free of that binder |
| the shared-disjunct step (§6) | the sum, at unchanged `|X|`: the `k ≥ 2` disjunctive conjuncts holding `d` become ONE, `d ∨ (r₁ ∧ … ∧ rₖ)`, which lowers the sum by `(k−1)·|d|₈` at least; the joins only fold, and the factoring-edge `SIMPLIFY` grows nothing (the measure, above) |
| `TRY_DECOMPOSE`, binary arms (§6) | the sum, at unchanged `|X|` — `|X|` strictly smaller in a pin atom's T-arm, whose binder is substituted away: both arms lose every occurrence of every spelling of the atom's key (§1), so each disjunctive conjunct carrying one strictly shrinks as the constant folds away, the others are untouched, and the guard is a literal, adding nothing to the sum — one-signed, invisible to the both-signs census; the arm-edge `SIMPLIFY` grows nothing (the measure, above) |
| `TRY_DECOMPOSE`, a guard unit's arms (§6) | the sum, at unchanged `|X|`: the unit and its `neg` sit in two different junctions, and in each arm every junction holding either folds to a constant or loses the group, so each disjunctive conjunct carrying one strictly shrinks or drops and the others — the copies the licence weighs — are untouched. A guard conjoined as an ∨ adds its count, but its own occurrence takes more: an ∨-junction holding it folds to `T` and drops a conjunct strictly containing the group, an ∧-junction loses it with its spine node. The guard and its `neg` are X-free and leave through `PUSH_BLOCK`'s strip, so the unit census never meets them again; the arm-edge `SIMPLIFY` grows nothing (the measure, above). A split the licence refuses is no edge: the ladder goes on to `EXPAND` |
| `TRY_DECOMPOSE`'s fold (§6) | the sum, at unchanged `|X|`: a candidate `FOLD_DECIDED` proves `F` is folded, not decomposed, every occurrence of every spelling of the atom's key erased — each disjunctive conjunct carrying it strictly shrinks, no arm |
| `EXPAND` | the sum, at unchanged `|X|`: each case drops `D` and gains only disjunctions lying properly inside ONE member — together smaller than `D` — and no complement of another case; the pending disjuncts `S ∖ {D}` are carried untouched, and the case-edge `SIMPLIFY` builds no disjunction node and grows none (the measure, above). A member proven `T` drops `D` outright. The surviving-binder exit and the case budget re-wrap `ψ`, deciding a closed re-wrap by one closed query, and recurse no further: they only cut the case loop short |
| `FOLD_SMALL_UNITS` (§6) | the unit size: each `PROCESS_NODE` runs on a unit of at most `guard_size_max` nodes, and a fold inside it reaches only units strictly inside that one — the nesting is shallower than `guard_size_max` |
| `ELIMINATE_BLOCK` pre-steps | `X` shrinks, an X-free conjunct is hoisted, or the clause is decided |
| `ELIMINATE_FINITE_CLAUSE` (router) | `ISOLATE_ARITHMETIC` first: at most two passes per part, FOLD at the top of each round and once before the final pass, each literal tried at most once per FOLD and only dropped, none built; each candidate tried at most once per pass and each of its moves, THE MONOTONE MOVE, WINDOW FM and ANCHORED ENDS included, at most once, SOLVE by the arms of a lattice witness writing at most two halves per receiving literal, the width rule bounding a chain, THE MONOTONE MOVE building one instance per end and literal and the FM_BOUNDS atoms, its direction reading at most four static ranges per sum LOCAL BY RANGE tries, RANGE RENAME at most once per operator above the candidate, a form-level firing removing a lattice or shift atom from every copy, each firing building one mapped bound per bound and at most two FM_BOUNDS guards per pair of bounds; THE PAIR RULE at most once per turn, building one bound; SPLIT MIN/MAX at each turn and once before the final pass, at most once per lattice operator of the literals it takes, each half of a lattice row strictly smaller than its literal, each half of THE ABS ROW holding one distance fewer, each half of THE LIFT ROW one lattice operator fewer, at most `lift_arms_max` halves of one literal once a LIFT ROW is among its splits, its certificate reading one static range per lattice summand it tries, none built, plus RANGE RENAME's test, cached per variable until its holders change, per untried bare operand; then one final pass in which each last variable takes THE MONOTONE MOVE, WINDOW FM, ANCHORED ENDS, ENUMERATE or TEST POINTS at most once, both counts taken before either writes, TEST POINTS building at most `test_points_max` disjuncts, its reading at most `test_points_max` forms per term, its output free of the block — rewrites, no recursion; then one guard test per conjunct — no rewrite, no recursion — then two variable-disjoint sub-clauses, each handed to its engine exactly once; no re-entry into the push |
| `ELIMINATE_OMCAT_CLAUSE` | each variable leaves `X` once — dropped, decided, eliminated into its residual or re-wrapped; step 1 repeats only while it drops one; no re-entry into the push |
| swallowed binder units (`ELIMINATE_PURE_FINITE_CLAUSE`, `SOLVE_ARITHMETIC`) | a unit is decided wholesale or re-wrapped, never opened; each enclosing block makes at most one attempt on it (one post-order pass, §4), none when `FINITE_QUERY` skips its open query (§7) — no fixpoint across blocks |
| `FINITE_TIER2` | one query per variable-disjoint part of the clause — rewrites, no recursion; each part decided or re-wrapped exactly once. An open query's skip test is one walk over the part's ∧/∨/¬ skeleton, units opaque, with one `gave_up` read per unit and one for its re-wrap, and no walk while `gave_up` is empty |
| `DECIDE_FINITE` | one syntactic `BIT_BLAST` pass, then one BDD sweep over a finite bit set, budgeted by `ctx.qbf_node_max` |
| `DECIDE_FINITE_OPEN` | one syntactic `BIT_BLAST` pass, then one BDD sweep over a finite bit set, budgeted by `ctx.qbf_open_node_max`, or neither when skipped; no `ASK` |
| `PROCESS_ALL_BLOCKS` | one post-order pass over a finite tree; each run is eliminated once |
| §5 size acceptance | no recursion edge: the test runs on a COMPLETED component push and only replaces its result by a re-wrap (inv. 3) |
| the consistency check (§6) | no recursion edge: one §7 call on the positives, which never re-enters the push; it returns `F` or the push proceeds on the unchanged body |
| negative trees (§1) | no edge: under every rewrite of the push — substitution, propagation, unit elimination, cofactoring — a tree stays a tree or shrinks; only dualisation flips it, at a block boundary |
| `TO_NNF`, factored negation (§3) | `NEG(rests)` recurses on a NEW node, not a subformula — but every residue member lost the shared conjuncts, so `\|rests\|` is strictly below the negated disjunction's |
| `TO_NNF`, `GUARD_SPLIT` (§3) | `NEG` recurses on `SIMPLIFIED_AND_JOIN(P ∖ {p})` and `SIMPLIFIED_AND_JOIN(Q ∖ G)`, NEW nodes — but each lost its guard and the whole other member, so each is strictly below the negated disjunction |

No elimination method re-enters `ANTI_PRENEX`, so the phases of §3 run once per
call. Every recursion edge of the push strictly decreases the measure: the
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
  `ISOLATE_ARITHMETIC` (§7) solves, a lattice witness by its arms,
  converts, renames — an affine form, a
  slot, a range term over a variable or one bijection in it, or a
  form-level one, through its plain bounds and level by level, or a pair
  of variables entering through their `min` and `max` — counts, takes plain
  bounds, literals monotone in the variable at the ends of its bounds,
  by their operators or by the static ranges of their sums,
  short arcs of constant length and, inside a window, short arcs
  with small coefficients or ends anchored at a constant offset from it,
  and takes a last variable by
  its arcs, by the values of a small constant range or at the test
  points of its piecewise-unit literals; a part it leaves with a block variable under arithmetic
  goes to the sweep closed and re-wraps open. Not specified: a bound on a
  variable that also has Boolean content; a lattice witness spelled as a
  sum, `x = min(s, t) ⊞ r`, and one whose receiving literals are monotone
  only between bounds; a variable entering one sum
  through two slots; a complement, a `⊞ k` or an `|p − E|` level of a
  range term above a level that left a bound, which is not monotone in the
  bare variable, and likewise the form-level `t ∸ x` and `|x − E|` beside a
  plain bound; literals of both directions beside each other, whose pairs
  need a clause; ENUMERATE and TEST POINTS with several block variables
  left, which would recurse locally on each case under one shared case
  budget; the coset form of TEST POINTS' arcs for one common coefficient
  `2ᵛ` on `x`, which rounds each start up to a multiple of `2ᵛ`;
  ENUMERATE through binder units; the
  MULTIPLE inside negative trees and binder units, whose occurrences are
  unread, so an even pivot beside one takes the mask. The push still reads
  arithmetic only as whole atoms: its witness steps pin a lone-variable
  side alone (§3), and an isolable equation is solved at the router.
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
  tree keeps what costs nothing: finality for scope narrowing, and the leaf.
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
  already decided the junction — so they commute: apply them as one
  simultaneous environment in one sweep over the non-literal siblings, not
  one literal at a time with a restart per change. A compound guard key
  binds its node as a whole, met before any atom inside it, so it commutes
  with them too.
- **Both passes of `SIMPLIFY` are context-sensitive.** A node's result
  depends on the keys, or pins, in force on its path, so their memos are
  keyed by (node, environment version), and a shared subtree met under two
  environments is two computations: the first bullet's per-node caching
  holds per environment, never across. The sweep is the EXISTING path
  simplifier, spelling-preserving; propagation is its own pass before it.
- **`|φ|` and `FV(φ)` are computed once per node and memoised on it (§1),
  never recomputed** — LAZY: the first query on a node pays for it, every
  later one reads the memo. That is what makes the acceptance comparison, the
  sort keys, and every `X ∩ FV` test in this document O(1).
- **The result tables are caches, never premises.** `push_memo`, `elim_memo`,
  `cof_memo`, `plain_cof_memo`, `solver_memo`, `qbf_memo`, `term_of_memo`,
  `mem_size_memo`, `simplify_term_memo` and `normalize_arith_memo` (§1) may be
  absent altogether — a build without caching, the Debug build — so no result may
  depend on a hit: a miss costs time and nothing else. The structural facets
  are not caches and always exist: `|·|`, `neg`, the negative-tree flag, and
  `atoms_memo`. Nor is `gave_up` (§1), which is state, like `taint_count`:
  it exists in every build, so a skip it causes is the same in all of
  them.
