// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file terms.h
 * @brief Anti-prenexing foundations: TERM BDDs and the term-level primitives
 * of §3.
 *
 * THE §1 TERM REPRESENTATION: every variable met at a Boolean position is a
 * decision variable of the BDD, and everything else sits in the leaves.
 * Cofactoring is child selection; `∀_P` and `∃_P` are the meet and the join
 * of what hangs at `P`'s levels; substitution is a BDD compose plus a rewrite
 * of the leaves. What the BDD cannot see is the LEAF HAZARD: a variable may
 * also occur inside a leaf, where no quantification reaches it.
 *
 * THE LIBRARY UNDERNEATH is `tau_term_bdd_handle<node>` (aliased
 * `term_handle`) and `tau_term_bdd<node>` below it (tau_bdd.h). `build(term)`
 * makes every variable at a Boolean position a decision variable and
 * everything else a leaf, which IS this representation. A BDD-backed term is
 * stored as a `bf(BDD_ID)` node, interned per type, so the same BDD is the
 * same Tau node everywhere.
 *
 * ONE ORDER, THE LIBRARY'S global comparator, for every call (§1): nothing
 * here takes or stores an order. The two simplifiers take the REGIME instead
 * (fwd.h), `plain` by default, the regime of phases 1 and 2, where nothing
 * is BDD-backed (§3). Debug builds check at every BDD primitive's entry that
 * the reference passed in is a reduced ordered BDD
 * (`tau_term_bdd::is_ordered`).
 *
 * WHEN A TERM IS BDD-BACKED: exactly when its BDD branches. A BDD that has
 * become a single leaf or a terminal comes back as its plain term, so a term
 * with no variable at a Boolean position never carries a `BDD_ID`.
 *
 * `term_of` and `norm_equation` live here because both are term operations
 * (`l + r` is a ring sum). NAME CLASH: inside this namespace `norm_equation`
 * hides `tau_lang::norm_equation` (normal_forms_transformations.h), which
 * does NOT descend through a formula negation. Call that one fully qualified.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__FOUNDATIONS__TERMS_H__
#define __IDNI__TAU__ANTI_PRENEX__FOUNDATIONS__TERMS_H__

#include <optional>

#include "fwd.h"
#include "dag.h"

namespace idni::tau_lang::anti_prenexing {

// --- §1 vocabulary with a library counterpart -----------------------------------
//
// Not declared here — used directly, on a `bf` term `t` or a formula `phi`:
//
//   BDD-backed term        term_handle<node>::is_bdd_backed(t)
//   FINISH_TERMS(φ)        term_handle<node>::convert_to_tau_terms(phi)
//   ∀_X f  /  ∃_X f        quantify_over(tbdd::all / tbdd::ex, f, X)
//   f[x ← bit]             tau_term_bdd<node>::bdd_cofactor (behind `cofactor`)
//   symbolic ∀_Y f / ∃_Y f tau_term_bdd<node>::build_functional_quantifiers
//   the slide of a chain   tau_term_bdd<node>::build_bdd of the chain
//   RESOLVE_FUNCTIONAL_PLAIN resolve_functional_quantifiers_plain (below)
//   φ[x ← t]  /  f[x ← t]  tree<node>::substitute(φ, bf(x), t, hook)
//
// BDD-BACKED: the term is a `bf(BDD_ID)` node — backed by a BDD with at
// least one decision variable. The `bf` WRAPPER is the form that counts; a
// bare `BDD_ID` node is not one.
//
// FINISH_TERMS, the call's ONE SPELLING, after phase 5's `SIMPLIFY`: every
// `BDD_ID` term of `phi` converted back to a plain `bf`, wherever it sits,
// by the library's `to_tau_term` — Shannon per node, the OR form where a
// cofactor is 1, the ring sum where the cofactors are complements. One
// memoised walk with no node kind special-cased, and the inverse of
// `prepare_terms` up to term normal form:
// `prepare_terms(convert_to_tau_terms(prepared))` yields the same BDD and,
// by interning, the same `BDD_ID` node.
//
// SYMBOLIC ∀_Y / ∃_Y: the library's chain constructor takes `quants`
// outermost first. It is canonical — absent subscripts dropped, each
// same-kind run in content order, an adjoining run of the body merged — and
// it folds a chain that binds every free variable of its body, plain or
// backed, to its constant, unless a subscript hides in a leaf.
//
// THE SLIDE: building a chain into a BDD slides it down its body to its
// subscripts' levels (§1 transparency). The variables above stay decision
// structure, and each piece over the subscripts' levels becomes one leaf, the
// constructor's chain over that piece, so a closed piece folds.

// --- the representation boundary (PREPARE_TERMS) ---------------------------------

/**
 * @brief §3 primitive `PREPARE_TERMS(φ)`: phase 4's ONE conversion, at its
 * start — the whole formula put into §1's term representation, which it
 * keeps until phase 5's spelling.
 *
 * Both sides of every EQUATION holding a variable — one cached free-variable
 * test each — are rebuilt as terms backed by a BDD under the library's one
 * order, everything not at a Boolean position going into the leaves; a side
 * whose BDD does not branch stays plain. An ORDER ATOM is left plain whatever
 * it touches: it is never cofactored (`cof_memo` keys are `TERM_OF` of
 * equations) and the solver path or the finite sweep consumes it as written.
 *
 * The walk ENTERS formula binders and temporal operators and stops at a term,
 * so a reference argument stays plain. A term-level functional-quantifier
 * chain is SLID by the build (§1): the variables above its subscripts' levels
 * are decision variables like any other.
 *
 * Every ∧/∨ chain comes back in CANONICAL ORDER, re-joined in the content
 * order of its converted members as the joins emit it, so a whole-node match
 * against a canonical join — a guard's `neg` — holds after the conversion.
 *
 * One walk, memoised per node and per term. Idempotent: an already prepared
 * term is returned as it is.
 *
 * @param phi a `wff`
 */
template <NodeType node>
tref prepare_terms(tref phi);

// --- cofactors and quantification -----------------------------------------------

/**
 * @brief §1 cofactor by CHILD SELECTION, the RESTRICT: `f[x ← bit]` for a
 * BDD-backed `f` and a variable `x` at any depth. It is the library's
 * `bdd_cofactor`, with the result emitted through
 * `convert_to_tau_node_or_term`. Canonical over the decision variables, and
 * NOT run through `simplify_term`, by `cof` (cofactors.h) either. Returns
 * `f` itself when `x` is not one of its decision variables, or when `f` is
 * plain.
 */
template <NodeType node>
tref cofactor(tref f, tref x, bool bit);

/**
 * @brief §1 `∀_X f = f₀·f₁` (`kind == tbdd::all`) and `∃_X f = f₀ ∪ f₁`
 * (`tbdd::ex`) over a whole block: ONE BDD quantification, never expanded to
 * 2^|X| terms. When `X` covers all decision variables this is the meet (the
 * join) of the leaves in a single traversal. Returns `f` itself for a plain
 * `f` or an empty `X`.
 */
template <NodeType node>
tref quantify_over(quantifier<node> kind, tref f, const block& X);

/// Does the term carry a functional quantifier anywhere, a BDD-backed term's
/// leaves included?
template <NodeType node>
bool carries_functional_quantifier(tref f);

/**
 * @brief The MAXIMAL functional-quantifier chain hanging off the `bf` node
 * @p n: its prefix OUTERMOST FIRST with the kinds, and the body it sits on.
 * An empty prefix — and @p n itself — when @p n is no chain. Kinds mix
 * freely: the whole nest is one chain. This is also how a
 * `keep_functional_fn` (fwd.h) reads the chain node it is handed.
 */
template <NodeType node>
std::pair<typename tau_term_bdd<node>::quants, tref> strip_chain(tref n);

// --- the resolver (RESOLVE_FUNCTIONAL_PLAIN) --------------------------------------
//
// THE UNIT OF WORK IS THE MAXIMAL CHAIN, any mix of `∀` and `∃`, taken at its
// top and quantified by `bdd_quant`, one same-kind run at a time, innermost
// run first. The resolver canonicalises its prefix through the library's
// constructor and then asks `keep` ONCE, on that canonical chain's node
// (`strip_chain` reads prefix and body off it). A yes keeps the whole chain,
// and nothing inside it is looked at again.
//
// THE STUCK RULE says what a chain resolves into. A subscript sitting inside a
// LEAF — in a reference argument, in a foreign-typed subterm — is reached by no
// quantification (§1 LEAF HAZARD) and stays. The rest are decided INNERMOST
// FIRST: ahead of the first hidden subscript every subscript is quantified; the
// first hidden one opens a stuck run of ITS KIND, into which an outer subscript
// of that kind still commutes — quantified when it is not hidden, joining the
// run when it is — and the first subscript of the OTHER kind blocks, staying
// along with everything outward of it. So `∃x ∀y (x·r(y))` resolves nothing,
// `∀y ∃x (x·r(y))` gives `∀y r(y)`, and `∃x ∃y (x·y·r(y))` gives
// `∃y (y·r(y))`. The prefix left over is re-attached over the result through
// the constructor. A choice of SIZE, not of soundness: crossing an alternation
// by cofactors is legal, and duplicates the stuck chain.
//
// The resolver has no memo of its own: the entry pass runs once.

/**
 * @brief §3 `RESOLVE_FUNCTIONAL_PLAIN(φ, kf)`: resolve the
 * functional-quantifier chains of `n` that `keep` does not keep, at ENTRY
 * (phase 1).
 *
 * `n` may be a `bf` term or a `wff` formula, and nothing in it is BDD-backed
 * (Debug-asserted). Chains are found everywhere — under binders, in reference
 * arguments, in chain bodies — and what is resolved before a chain is what sits
 * NESTED inside it, never an adjacent binder.
 *
 * The body of a chain to resolve is built as a BDD under the global order,
 * phase 0's canonical ids putting its subscripts, innermost lowest, at the
 * bottom, and what comes back is spelled PLAIN before the pass moves on, phase
 * 1 being the plain regime. A chain nested in the body that a kept or stuck
 * one left standing is SLID by that build below the outer subscripts' levels,
 * where their quantification crosses it (§1 transparency). A body whose BDD
 * does not branch holds every subscript in a leaf, and that chain stays as it
 * is.
 *
 * After this pass a chain is a kept one or a stuck one, and both stay: no later
 * step resolves a chain it finds in a leaf.
 */
template <NodeType node>
tref resolve_functional_quantifiers_plain(tref n,
	const keep_functional_fn<node>& keep = keep_no_functional<node>);

// --- the node test ---------------------------------------------------------------

/// What a §3 NODE TEST asks, as a mask, and what it answers, the class of
/// the term it hands back: the terminal `0`, the terminal `1`, a BA
/// constant that is neither, or a term that branches over BA constants and
/// leaves of constants whose MEET, each leaf as reached, is nonzero. Asking
/// `meet_nonzero` runs the NONZERO pass on a term no other class takes, and
/// opens no test; `nonzero` asks for any of the last three.
struct node_question {
	enum : unsigned char { zero = 1, one = 2, constant = 4,
		meet_nonzero = 8, nonzero = one | constant | meet_nonzero };
};

/// What `node_test` hands back: the term — the typed `0` or `1` when the test
/// decides it so, else rebuilt over its swept leaves when the test was OPEN
/// and a sweep changed one — and the term's class (`node_question`), `0` when
/// it is none of the four.
struct node_answer {
	tref term = nullptr;
	unsigned char cls = 0;
	/// The JOIN of the term's leaves, each as reached, when the NONZERO pass
	/// ran asked for it and it is an ATOM of the type; nullptr otherwise.
	tref atom = nullptr;
	/// Is the term of a class the mask @p q asks for?
	bool is(unsigned char q) const { return (cls & q) != 0; }
};

/**
 * @brief §3 NODE TEST, every decision on a term in the backed regime: is
 * @p t — BDD-backed, a single leaf or a constant — of a class @p asked asks
 * for?
 *
 * A leaf is a BA CONSTANT, a LEAF OF CONSTANTS (BA constants alone under
 * product and complement, at any depth), COMPOUND (a product or complement
 * of leaves that is no leaf of constants) or ATOMIC (a single reference,
 * chain, foreign-typed or arithmetic subterm), each inverted or not. A leaf
 * of constants is read as a constant leaf is, its term evaluated, each
 * operator over constants at the width of its type; the leaf in the BDD
 * stays. The test is OPEN when every
 * leaf is compound or one same asked value, terminals included, and one at
 * least is compound: each compound leaf then goes through the path sweep,
 * with no table of the test's own, and the term is rebuilt through the leaf
 * product. Otherwise no sweep could change the answer, which is given at
 * once.
 *
 * The answer is the class of the term handed back: the typed `0` or `1` when
 * the class is `zero` or `one`, else @p t or its rebuild. A caller testing a
 * CARRIED term keeps the term handed back, one testing a DERIVED term drops
 * it.
 *
 * THE NONZERO PASS, when @p asked holds `meet_nonzero` and no other class
 * takes the term handed back: one walk over its BDD, each node once, the
 * meet of the leaves taken with the algebra's own meet on the constants
 * read, stopping at the first leaf that is neither a BA constant nor a leaf
 * of constants or once the meet is `0`. With @p width ≥ 2, the modular
 * width of the term's type, it also reads the join, the algebra's own, for
 * `node_answer::atom`, and stops on the meet only once the join holds two
 * atoms as well.
 */
template <NodeType node>
node_answer node_test(tref t, unsigned char asked, size_t width = 0);

/**
 * @brief Is the BDD @p r, its compound leaves swept as the node test sweeps
 * them, `0` ITSELF: the terminal, or a constant leaf or leaf of constants whose
 * algebra reads `0` off its form (`is_syntactic_zero`)?
 *
 * What an inclusion `a ⊆ b` asks of `a · b′`. The node test "zero" asks the
 * algebra's zero test, which need not be closed under union: over inputs two
 * formulas of type tau that no program satisfies can have the union `1`, and
 * then `a · b′` tested zero does not put `a` below `b`.
 */
template <NodeType node>
bool is_zero_itself(const typename tau_term_bdd<node>::ref& r);

// --- exact arithmetic --------------------------------------------------------------

/// Is the node @p n marked exact, an operator or a cast typed under
/// `overflow off`?
template <NodeType node>
bool is_exact_node(tref n) { return tree<node>::get(n).value.ext != 0; }

/// Does the plain term or formula @p t hold an operator that is no Boolean
/// one (`is_non_boolean_term`), a cast included?
template <NodeType node>
bool holds_arithmetic(tref t);

/// Is a mode of EXACT ARITHMETIC (§1) in force: `overflow off`
/// (`arith_overflow_off`) or a widening (`pack_widening_active`)?
template <NodeType node>
bool is_exact_mode();

/**
 * @brief §1 EXACT ARITHMETIC: does the arithmetic of the plain term @p t
 * stand as written, because an exact mode is in force or a node of @p t is
 * marked exact?
 *
 * The width such an operator computes at is read off the text. A term
 * respelled modulo 2ⁿ has the value of @p t here and another one when its
 * text is read again: `x ⊟ 200` in `bv[8]` is `x ⊞ 56`, which then computes
 * at 9 bits. The leaves of a BDD-backed @p t are not looked into: each is
 * asked about where it is spelled.
 */
template <NodeType node>
bool is_exact_arithmetic(tref t);

/**
 * @brief §3 `FUSE_CONSTANTS` on the plain formula or term @p t, after the
 * widening: each comparison has its width, so the complement of a constant,
 * which waits for it, is taken here (`settled_widths_scope`).
 *
 * The argument of a reference to a predicate gets its width from the
 * comparisons of the definition, which is put in its place later: there such a
 * complement stays as written.
 */
template <NodeType node>
tref fused(tref t);

// --- the two aggressive normalisers of invariant 6 --------------------------------

/**
 * @brief §3 `SIMPLIFY_TERM(t, order = ∅)`: constant folding, complement
 * laws, per-path contradiction and the cofactor check in the `plain` regime,
 * the spec's empty order; in the `backed` regime, its global one (fwd.h),
 * the IDENTITY.
 *
 * Per-path contradiction is the rule `prop:xfx` — `x·f(x) = x·f(1)` and
 * `x′·f(x) = x′·f(0)` — so a subterm under a literal is reduced by that
 * literal's assignment. Absorption is its literal instance (`x ∪ x·c = x`);
 * a compound one (`ab ∪ ab·c`) stays as written.
 *
 * The first three laws are THE SWEEP, the existing
 * `syntactic_path_simplification` (heuristics/), which takes the term whole.
 *
 * THE COFACTOR CHECK is one-level Shannon reduction of the WHOLE term over
 * every free variable of `t`. For each `y`, `f₀ = t[y←0]` and
 * `f₁ = t[y←1]`, the substitution reaching BOOLEAN POSITIONS only — under
 * `∪ · ′ +` and the functional quantifiers, never under an arithmetic
 * operator, a reference or a foreign-typed subterm, where no Shannon
 * expansion holds — with constants folding through the construction hooks;
 * `f₀ = f₁`, a constant included, makes `t ← f₀`. It is what stops nested
 * Boole normal forms from compounding as substitutions stack terms inside
 * terms.
 *
 * TWO PHASES, no interplay: the sweep first, then the check ONCE over the
 * swept term. A cofactor is what the substitution hands back, folded by the
 * hooks and simplified no further. So this is NOT idempotent: a second call
 * may simplify further.
 *
 * THE BACKED REGIME: every variable is a decision variable of the term's BDD
 * or sits in a leaf, where no expansion is licensed (§1's leaf hazard), so
 * the sweep and the check find nothing the reduced BDD has not decided. A
 * leaf is simplified where it is made and re-spelled by an open `node_test`
 * alone. A raw tree combining stored BDDs under a Boolean operator is never
 * handed in: terms are combined by the library's operations (Debug-asserted,
 * here and in `simplify_atom`).
 *
 * Canonical up to LEAF EQUALITY only (§3): that is the single source of
 * incompleteness behind every syntactic test of the spec.
 */
template <NodeType node>
tref simplify_term(tref t, regime rg = regime::plain);

/**
 * @brief §3 `SIMPLIFY_ATOM(a, order = ∅)`: ONE recipe in both regimes. `a`
 * is a `wff` atom, optionally under one `¬`, which is folded through.
 *
 * The sides go through `simplify_term` — on an arithmetic type
 * (`pack_type_has_arith_ops`) of modular width at least 2
 * (`pack_modular_width`) the ARITHMETIC SPELLING below instead, and on width
 * 1 in the plain regime `normalize_arith`, which on an arithmetic type
 * reads the side fused (`fuse_constants`) and rewrites `⊞` and `⊟` to `+`
 * and `×` to `·` before `simplify_term` — and
 * the atom is rebuilt through the construction hooks, which fold a
 * constant-only atom and equal sides. For a (¬)equation the joint ring sum
 * `l + r` (`term_of`) then DECIDES the atom and does nothing else: `0`
 * decides `=` as `T`, a nonzero constant as `F`,
 * dually for `≠`. It is what sees two sides no hook can compare, two `BDD_ID`
 * nodes above all. In the plain regime the decision is `simplify_term` of
 * the sum, skipped when either simplified side is `0`.
 *
 * In the backed regime the sides stand and the decision is a `node_test`: on
 * the canonical sum, a DERIVED term whose sweep is dropped; or, when a side
 * is `0`, the test "zero" and NONZERO on the other side, whose rebuild the
 * atom CARRIES. A NONZERO answer decides `=` as `F`.
 *
 * THE DISEQUATION CONVERSION, in both regimes, of a disequation the
 * decision leaves standing in a type with modular width `n`: for `n = 1` the
 * complement literal `single_atom_complement` writes, `l = r′` or a constant
 * side complemented; for `n ≥ 2`, `l = r + q`, a side `0` becoming `q`, the
 * join of the leaves of `l + r` when that join is an atom `q`.
 * In the plain regime the sum is a
 * TEMPORARY BDD, a test alone that also answers NONZERO (`T`), and the
 * equation is written through the hooks and simplified once; when nothing
 * fires the atom comes back as the decision left it. With @p convert false
 * the decision runs and the conversion does not.
 *
 * THE ARITHMETIC SPELLING, before the decision, reads every term fused
 * first (`fuse_constants`, §3). A (¬)equation in the plain
 * regime is spelled by `normalize_arith_equation`: a lone variable pinned
 * left, else the form `AF(l) − AF(r)` signed, decided by its valuation or
 * split into two sides — `i ⊞ 1 = o` becomes `o = i ⊞ 1`, `x ⊟ y = 3`
 * becomes `x = y ⊞ 3`, `2·x = 1` is `F`. In the backed regime it keeps its
 * shape: each arithmetic leaf is spelled by `normalize_arith` and the BDD
 * rebuilt over the spelled leaves, a plain side whose BDD branches coming
 * back stored; nothing crosses `=`. An order atom, plain
 * in both regimes, has each side spelled by `normalize_arith`, and `l < r`
 * then meets CONSTANT RIGHT, `c < t ↦ ¬(t < c ⊞ 1)` (`F` for `c = 2ⁿ − 1`),
 * and BOUNDARY: `t < 0` is `F`, `t < 1` is `t = 0`, `t < 2ⁿ − 1` is
 * `¬(t = 2ⁿ − 1)`, so `0 < t` is `¬(t = 0)`. Such an equation is spelled as
 * an equation of its regime, from the side as written: in `bv[8]`,
 * `x ⊞ 1 < 1` becomes `x = 255`, as `x ⊞ 1 = 0` does; in the backed
 * regime its sides first get the BDDs `prepare_terms` gives. Width 1 has no
 * arithmetic spelling, and the backed regime meets no width-1 arithmetic
 * operator (Debug-asserted).
 *
 * EXACT ARITHMETIC (`is_exact_arithmetic`) stands as written: a side of it
 * has its operators over constants alone computed, each at the width of its
 * type, and goes through `simplify_term`, the operators left opaque, and
 * nothing crosses `=`. A pinned variable goes left only once no arithmetic
 * is left on either side. The form still DECIDES an equation, and CONSTANT
 * RIGHT, BOUNDARY and the range of a remainder apply as above, since none of
 * them touches an operator.
 *
 * Beyond the arithmetic spelling and the conversion the atom is NEVER
 * reshaped, neither writes an equation in zero form, and `norm_equation`
 * stays the one rewrite of an equation into zero form. Outside the
 * arithmetic spelling an order atom is simplified side-wise alone. NOT
 * IDEMPOTENT, like `simplify_term`.
 */
template <NodeType node>
tref simplify_atom(tref a, regime rg = regime::plain, bool convert = true);

// --- reading and rewriting equations ---------------------------------------------

/// §3 `TERM_OF(atom, order)`: for an equation `l = r` or `l ≠ r`, seen
/// through one optional `¬`, the term `l + r`. Read off without touching the
/// atom (invariant 4). In the backed regime the ring sum is ALWAYS a BDD
/// operation, even on sides that are leaves alone; in the plain regime it is
/// the `bf_xor` of the two sides, unless a side is BDD-backed. `nullptr` on
/// anything else, which is a caller bug and is Debug-asserted.
template <NodeType node>
tref term_of(tref atom, regime rg = regime::plain);

/// §3 `NORM_EQUATION(atom, order)`: `l = r ↦ l + r = 0`, descending through
/// one `¬`, the ring sum `term_of`'s in the regime @p rg. Anything that is no
/// equation comes back as it is.
template <NodeType node>
tref norm_equation(tref atom, regime rg = regime::plain);

/**
 * @brief §1 `AF(t)`, the ARITHMETIC FORM of the plain term @p t as
 * `NORMALIZE_ARITH` reads it (normalize_arith.h), its Boolean atoms keyed by
 * `simplify_term`; nullptr when @p t's own type has a modular width below 2
 * or @p t is EXACT ARITHMETIC, which no form may respell.
 * Memoised per term in `arith_form_memo`; the form stays valid until a
 * collection.
 */
template <NodeType node>
const arith_form* arith_form_of(tref t);

// --- in-memory size and the leaf hazard -------------------------------------------

/**
 * @brief §1 `‖t‖`: the size of a TERM as it is held IN MEMORY (§10), the
 * cost every later compose or replace of the term pays.
 *
 * When `t` is BDD-backed, this is the unique node count of its BDD, leaves
 * included and the terminals counted as zero. When `t` is plain it is the
 * number of distinct term-structure nodes: each operator, functional
 * quantifier and leaf (a variable, constant or reference) counts once, the
 * `bf` wrappers are not counted, and a leaf's own nodes are not entered.
 * There is no formula overload; the formula measure is `formula_size`.
 */
template <NodeType node>
size_t mem_size(tref t);

/**
 * @brief §1 LEAF HAZARD: the free variables contributed by the LEAVES of a
 * BDD-backed term alone; for a plain term, simply its `FV`. Sorted like
 * `get_free_vars`.
 *
 * A block variable that shows up here is hidden from cofactoring: it sits
 * inside a reference argument or a foreign-typed subterm, including one
 * inside a functional quantifier's body. This differs from `FV` in exactly
 * that case — a block variable that is both a decision variable and hidden in
 * a leaf.
 *
 * Both cases are cached sets, `get_free_vars`' and the library's
 * `get_free_leaf_vars`', so the reference is valid until a collection.
 */
template <NodeType node>
const trefs& leaf_fv(tref f);

/// Does @p hit hold of some node of @p n? One `find_top` walk, stopping at
/// the first; a BDD-backed term is read leaf by leaf, since what a stored
/// BDD could hide sits in a leaf.
template <NodeType node, typename Hit>
bool holds_anywhere(tref n, const Hit& hit);

// --- the PURE and LINEAR shapes -------------------------------------------------

/**
 * @brief §1 PURE term: built from variables, constants, the BA operations
 * `∪ · ′ +` and functional quantifiers alone — no reference, no arithmetic
 * operator (a width cast is one), no subterm of another type.
 *
 * @p type is the BA type the term is read under; a node carrying the untyped
 * id `0` carries no type of its own and is of it. A BDD-backed term is read
 * LEAF BY LEAF: its decision variables are variables, so everything a stored
 * BDD could hide sits in a leaf.
 *
 * The shape has a name because it is the literal shape §7's engines decide
 * without a solver; §6's 2a takes only these as its top-level positives, and
 * so does the consistency check.
 *
 * @param X when given, the term is read PURE RELATIVE TO @p X (§1): an
 *        arithmetic subterm free of @p X, of @p type, built from the LINEAR
 *        operators alone and holding no reference and no cast, is one more
 *        kind of leaf. A subterm holding a variable of @p X is never one.
 */
template <NodeType node>
bool is_pure_term(tref t, ba_type_id type, const block* X = nullptr);

/**
 * @brief §1 PURE (¬)equation: an equation, seen through one optional `¬`,
 * both of whose sides are pure terms of the atom's value type — a subterm of
 * another type, a cast's operand included, is foreign. An ORDER ATOM is never
 * one, and neither is anything that is no equation — a reference, a unit, a
 * temporal operator — nor an equation of a non-ABA ω-categorical type, whose
 * sides are points: `x = y` is not `x + y = 0` there, `0` being a point too.
 *
 * A `bf_neq` atom is no equation here: after phase 1 a negative leaf is
 * `¬(l = r)` (invariant 4), so none is left where this is asked.
 *
 * @param X when given, both sides are read PURE RELATIVE TO @p X
 *        (`is_pure_term`)
 */
template <NodeType node>
bool is_pure_equation(tref literal, const block* X = nullptr);

/**
 * @brief §1 PURE, extended to a whole formula as §7's router reads a
 * binder unit's body: every atom reachable through ∧, ∨, ¬ and formula
 * binders is a pure equation — or, when @p n is a binder unit, a LINEAR atom
 * `is_linear_arithmetic` accepts — and nothing else occurs: no reference, no
 * other order atom, no `bf_neq`, no temporal operator. `T` and `F` are pure.
 * The shape `BIT_BLAST` reads whole (§7).
 *
 * @param types when given, receives the types of a pure @p n: its binders'
 *        and its atoms' value types, which are all the types it holds but a
 *        cast's operand's, of the cast's own algebra (§1 LINEAR)
 * @param X when given and @p n is no binder unit, its equations are read
 *        PURE RELATIVE TO @p X (`is_pure_term`); a unit stays strict (§7)
 */
template <NodeType node>
bool is_pure_formula(tref n, type_set* types = nullptr,
	const block* X = nullptr);

/// Is @p n a node of a formula's SKELETON: a `wff` wrapper, ∧, ∨, ¬ or a
/// formula binder? A walk entering these alone reaches every atom, binder
/// bodies included, and enters neither an atom's terms nor a binder's
/// variable nor a temporal operator.
template <NodeType node>
bool is_formula_skeleton(tref n);

/**
 * @brief §7 the types one sweep reads together: finite types of one owning
 * algebra, `owner`, which the first type admitted fixes unless it is given.
 * The untyped id `0` carries no type of its own and is admitted.
 */
template <NodeType node>
class finite_types {
public:
	explicit finite_types(std::optional<size_t> owner = std::nullopt)
		: owner(owner) {}
	bool admits(ba_type_id t);
private:
	std::optional<size_t> owner;
	/// The last type admitted: a run of one type asks the pack once.
	ba_type_id last = 0;
};

/**
 * @brief §3 `IS_LINEAR_ARITHMETIC(c)`: is @p c a LINEAR conjunct (§1), every
 * type in it finite and of one algebra?
 *
 * A constant operand is a constant node of its operation's type. Shape
 * alone, with no cost estimate (§9); a BDD-backed term is read leaf by leaf.
 * Memoised per node in `linear_memo`.
 */
template <NodeType node>
bool is_linear_arithmetic(tref c);

/**
 * @brief §1 the LINEAR conjuncts of the block @p X, the set `L` §7's finite
 * side reads: @p c is LINEAR (`is_linear_arithmetic`) and not PURE RELATIVE
 * TO @p X, which the squeeze and the tiers read as pure instead.
 *
 * Not memoised: the answer depends on @p X.
 */
template <NodeType node>
bool is_accepted_linear(tref c, const block& X);

} // namespace idni::tau_lang::anti_prenexing

#include "terms.tmpl.h"

#endif // __IDNI__TAU__ANTI_PRENEX__FOUNDATIONS__TERMS_H__
