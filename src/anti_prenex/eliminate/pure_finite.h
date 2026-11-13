// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file pure_finite.h
 * @brief §7 "Finite (pure Boolean)": `ELIMINATE_PURE_FINITE_CLAUSE`, the leaf
 * method of a finite type whose term language is pure, with its `opaque?`,
 * `SUBSUME_NEGATIVES`, `FINITE_TIER2`, and the closing that `FINITE_QUERY`
 * and `SOLVE_ARITHMETIC` share.
 *
 * THROUGH ONE NEGATIVE IT IS THE ATOMLESS MATHEMATICS, exact in every
 * Boolean algebra — the tier-1 lemma
 *
 *     ∃X.( f = 0 ∧ g ≠ 0 )  ≡  ∀_X f = 0 ∧ ∃_X f′·g ≠ 0
 *
 * — and a flat negative tree is one such clause per literal. Finiteness is
 * consulted at TIER 2 alone, where two negatives compete for the atoms of
 * the algebra: over `bv[1]`, `∃x(x ≠ 0 ∧ x′ ≠ 0)` is `F` while both single
 * conditions hold. There the clause is decided as a QUERY by
 * `DECIDE_FINITE` (blast.h), one per variable-disjoint part.
 *
 * A QUERY IS BUILT TO BE DECIDED, NEVER EMITTED: it is the finished spelling
 * of the prepared clause, and a query that stays open emits the re-wrap of
 * the prepared clause (invariant 3).
 *
 * WHAT IS SWALLOWED: a binder unit with a pure body is no atom, and a
 * LINEAR conjunct is no BA polynomial in the block, so the squeeze cannot
 * read either and the clause does not factor around them. They force tier 2
 * and enter its query whole, where the sweep reads them.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__ELIMINATE__PURE_FINITE_H__
#define __IDNI__TAU__ANTI_PRENEX__ELIMINATE__PURE_FINITE_H__

#include <functional>
#include <optional>

#include "../foundations/fwd.h"
#include "../foundations/ctx.h"
#include "../foundations/dag.h"
#include "../foundations/terms.h"
#include "../foundations/prims.h"
#include "../shared/parts.h"
#include "../normalisers/joins.h"
#include "../normalisers/nnf.h"
#include "conditions.h"
#include "atomless.h"
#include "blast.h"

namespace idni::tau_lang::anti_prenexing {

/**
 * @brief §7 the finite method's `opaque?`: the atomless condition plus
 * arithmetic holding a block variable, MINUS a binder unit with a recursively pure body and
 * MINUS a LINEAR conjunct the guard accepts, both swallowed into the tier-2
 * query.
 *
 * A LINEAR conjunct (`is_linear_arithmetic`) is opaque iff its algebra is
 * not @p owner. Otherwise a (¬)EQUATION is opaque when it is not pure
 * relative to @p X (`is_pure_equation` given @p X) — only arithmetic holding
 * a block variable freezes — or when its term hides a block variable in a leaf
 * (`atomless_opaque`). A NEGATIVE TREE is read literal-wise, opaque iff one
 * of its literals is. A BINDER UNIT is opaque iff impure (`is_pure_formula`)
 * or holding a type that is not finite or not owned by @p owner. Anything
 * else — a reference, another order atom, a temporal operator — is
 * opaque.
 *
 * @param owner the block's algebra, its position in the pack
 *        (`pack_owner_index`)
 */
template <NodeType node>
bool pure_finite_opaque(tref conjunct, const block& X,
	std::optional<size_t> owner);

/// §7 `SUBSUME_NEGATIVES`' result: the surviving negatives in clause order,
/// the clause without the dropped ones, and the block narrowed to what still
/// occurs.
template <NodeType node>
struct subsume_result {
	trefs negatives;
	trefs conjuncts;
	block X;
};

/**
 * @brief §7 `SUBSUME_NEGATIVES(f, clause, X, ctx)`: term-order subsumption
 * among the single negatives and the flat trees, modulo the positive part
 * @p f; skipped above `ctx.subsume_max` literals. Costs no precision.
 *
 * `gᵢ ⊑ gⱼ` relates two terms of one value type `τ`: it is `f′·gᵢ·gⱼ′ = 0`
 * with `f` the union of `τ`'s positives, `0` when it has none; under `f = 0`
 * it is `gᵢ ≤ gⱼ`, so `gᵢ ≠ 0` implies `gⱼ ≠ 0`. Terms of two types never
 * compare. In the CONJUNCTION of singles the larger goes;
 * inside a flat tree, a DISJUNCTION, the smaller goes; across, a tree implied
 * by a single goes, a single implied by a tree goes, and a tree implied by
 * another tree goes. Each rule tests against the survivors in clause order
 * alone, so of an equivalent pair the first stays. A flat tree reduced to
 * one literal is a single from then on; a nested tree takes part in none of
 * this.
 *
 * `X` is narrowed whether the scan ran or not: a variable whose last
 * occurrence went with a dropped negative sat in no positive.
 *
 * @param f the squeeze's `f`, one union of the clause's positive terms per
 *        value type
 * @param conjuncts the squeezed clause, in zero form
 */
template <NodeType node>
subsume_result<node> subsume_negatives(const trefs& f, const trefs& conjuncts,
	const block& X, ctx<node>& c);

/**
 * @brief §6 `FOLD_SMALL_UNITS(φ, ctx)`: every distinct unit `u` on the
 * ∧/∨/¬ skeleton of @p phi with `|u| ≤ guard_size_max` re-pushed by §4's
 * `PROCESS_NODE` under `ctx.kf` with a fresh memo, every run of `u`
 * innermost first; a result holding no unit that binds a variable of `u`'s
 * leading run takes the unit's place, and @p phi is rebuilt through the
 * result joins. A unit the push cannot eliminate stays as it was.
 *
 * The re-push shares the call state, so a finite `EXPAND` inside it spends
 * from the enclosing case budget. Declared here, below the push, for
 * `FINITE_QUERY`; defined in driver/driver.tmpl.h beside `COLLECT_RUN`.
 */
template <NodeType node>
tref fold_small_units(tref phi, const ctx<node>& c);

/**
 * @brief §7 the closing shared by `FINITE_QUERY` and `SOLVE_ARITHMETIC`:
 * `∃X.clause` as ONE query on finished terms, decided closed as it is, or
 * open by closing its free variables both ways — valid gives `T`,
 * unsatisfiable gives `F` — else re-wrapped over the prepared clause as
 * @p fold leaves it (invariant 3).
 *
 * @param clause the prepared clause, its conjuncts joined by
 *        `simplified_and_join`
 * @param decide answers a closed query, its binder ids canonical, `true`,
 *        `false`, or nothing, as a `std::optional<bool>(tref)`
 * @param close answers the two closings of an open one, `∀Z.q` and `∃Z.q`,
 *        canonical, as a `closing(tref, tref)`: one projection on the
 *        sweep's path (`decide_finite_open`), two asks on the solver's
 *        (`ask_closings`)
 * @param fold maps the prepared clause to the one the re-wrap carries:
 *        `FINITE_QUERY` folds its small units and re-wraps `X ∩ FV` of the
 *        result; `SOLVE_ARITHMETIC` passes nothing and re-wraps `X`
 */
template <NodeType node, typename Decide, typename Close,
	typename Fold = std::identity>
tref query_or_rewrap(tref clause, const block& X, Decide&& decide,
	Close&& close, Fold&& fold = {});

/**
 * @brief §7 `FINITE_TIER2(clause, X, ctx)`: one query per variable-disjoint
 * part holding a non-positive conjunct, smallest first.
 *
 * `∃X` distributes over the parts, and a part of positives alone is its
 * own `pos`, which the caller emits, so it is left out. The per-part
 * closings lose no validity, but UNSATISFIABILITY does not distribute: two
 * open parts may share a free variable satisfiable only under incompatible
 * assignments, which is found when an enclosing block closes the re-wrapped
 * survivors. A part decided `F` decides the clause, and the later parts are
 * never queried (invariant 7).
 *
 * A negative the squeeze left free of the block — `¬(x + b = x + c)` gives
 * `¬(b + c = 0)` — is a part of its own over no variable, and its query is
 * the conjunct itself.
 *
 * An open query is SKIPPED when `ctx.qbf_open_node_max` is at most the cap
 * `gave_up` (ctx.h) holds for a unit on its clause's ∧/∨/¬ skeleton or for
 * its own re-wrap: that unit's sweep stopped under this cap already. A query
 * that GAVE UP and re-wraps records the re-wrap, its `NEG` and the re-wrap
 * before the fold, each under its cap.
 */
template <NodeType node>
tref finite_tier2(const trefs& conjuncts, const block& X, ctx<node>& c);

/**
 * @brief §7 `ELIMINATE_PURE_FINITE_CLAUSE(clause, X, ctx)`: a formula
 * equivalent to `∃X.⋀conjuncts` over a finite type whose term language is
 * pure — the atomless mathematics through one negative, the query engine
 * from two.
 *
 * The method contract (§7) holds on entry, as for the atomless method.
 * FREEZE what the engine cannot read; SQUEEZE and SUBSUME the rest; `pos`,
 * one atom per component, implied by the clause, so its `F` decides. Then by
 * the clause's shape: with no unit and no LINEAR conjunct, at most one
 * negative that is a literal or a flat tree is TIER 0–1, its conditions
 * exact; one NESTED tree with literal members at its root is the MIDDLE
 * TIER, those literals decided exactly and the rest one query; everything
 * else is TIER 2.
 *
 * `F` comes out only where the clause is unsatisfiable; what no query
 * decides is re-wrapped, never answered `F` (invariant 3).
 */
template <NodeType node>
tref eliminate_pure_finite_clause(const trefs& conjuncts, const block& X,
	ctx<node>& c);

} // namespace idni::tau_lang::anti_prenexing

#include "pure_finite.tmpl.h"

#endif // __IDNI__TAU__ANTI_PRENEX__ELIMINATE__PURE_FINITE_H__
