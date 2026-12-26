// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file nnf.h
 * @brief §3 `TO_NNF`, its `NEG` with FACTORED NEGATION, and §3
 * `NORMALIZE_OPERATORS`.
 *
 * NEGATION AT FORMULA LEVEL (invariant 4): no `bf_neq` and no negated or
 * mirrored order operator is ever built here, so `¬(f = 0)` stays spelled
 * that way and an atom under a `¬` keeps it — but an equation of a
 * single-atom type, which becomes its complement literal (§1,
 * `single_atom_complement`). That is what separates this pass
 * from `tau_lang::to_nnf`, which fuses a negated atom into `!=`, `!<`, … —
 * hence its own memo slot and the `fuse_atoms = false` instantiation of
 * `push_negation_one_in`.
 *
 * ONE WALK: a single `pre_order::apply_unique_pure`, where `down` rewrites ONE
 * negation at the node it stands on and hands the result back for the walk to
 * descend into, and `up` re-emits every `wff_and`/`wff_or` it closes through
 * the matching join, whether or not the walk changed it. `up` carries no
 * marker: a marker stack pushed in `down` and popped in `up` would
 * desynchronise, because `apply_unique_pure` skips `up` on a memo hit.
 * Unconditional re-emission costs nothing on an already canonical chain,
 * which the joins return unchanged.
 *
 * THE NEG SLOT `neg(φ)` (dag.h) is filled by `canonically_factored_neg`, on
 * first demand, and not at the inner `¬ψ` nodes a walk happens to pass.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__NORMALISERS__NNF_H__
#define __IDNI__TAU__ANTI_PRENEX__NORMALISERS__NNF_H__

#include <optional>

#include "../foundations/fwd.h"
#include "../foundations/dag.h"
#include "joins.h"

namespace idni::tau_lang::anti_prenexing {

/**
 * @brief §3 `TO_NNF(φ)`: every `¬` pushed down to the atoms, at most one per
 * atom (invariant 4), the connective chains re-emitted through the result
 * joins.
 *
 * `¬ψ ↦ NEG(ψ)`; an atom stays as written; a binder and a temporal operator
 * are rebuilt over the normalised body; `∧` and `∨` are re-emitted through
 * the joins over the normalised members, so a chain comes back deduplicated,
 * flattened and in content order.
 *
 * The name does not hide `tau_lang::to_nnf`, the codebase's own NNF pass:
 * that one fuses a negated atom into `!=` and the negated order operators,
 * which this module must never build.
 */
template <NodeType node>
tref to_canonically_factored_nnf(tref phi);

/**
 * @brief §3 `NEG(ψ)`: the NNF of `¬ψ`, a pure function of the node, computed
 * on first demand and kept in the `neg(φ)` slot (dag.h `neg_of` / `set_neg`).
 *
 * `T ↦ F`, `F ↦ T`, `¬ψ′ ↦ TO_NNF(ψ′)`; an equation of a single-atom type
 * becomes its complement literal (§1); any other atom or a reference gets
 * its `¬` as written; a binder flips (`∃ ↔ ∀`, never renaming); `always` and
 * `sometimes` dualise; `⋀ⱼ mⱼ` is De Morgan; `⋁ⱼ mⱼ` is the FACTORED
 * negation — the shared conjuncts pulled out first, so that the enclosing
 * `∃` distributes over a flat disjunction instead of expanding a conjunction
 * of disjunctions. With none shared, two members whose parts hold a guard
 * and its complement take the GUARD SPLIT, `¬((g ∧ A) ∨ (ḡ ∧ B)) =
 * (g ∧ ¬A) ∨ (ḡ ∧ ¬B)`, so a negated conditional keeps its guards.
 */
template <NodeType node>
tref canonically_factored_neg(tref psi);

/// `NEG(m)` when `m` is a compound guard (joins.h `is_guard`), else `nullptr`:
/// what `SIMPLIFY`'s path sweep and `TRY_DECOMPOSE`'s unit census demand.
template <NodeType node>
tref guard_neg(tref m);

/**
 * @brief §3 `GUARDS(p, Q)`: `G = conjuncts(p̄)` when `p` takes part and all
 * of `G` is in `Q`, else `nullopt` (the spec's `⊥`). `Q` is the other
 * member's parts as a content set.
 *
 * The COMPLEMENT `p̄` is `q` for a `p = ¬q` as written, else `NEG(p)`. A
 * literal always takes part, anything else only within `guard_size_max`,
 * and its `NEG` is demanded and cached.
 */
template <NodeType node>
std::optional<trefs> guards(tref p, const subtree_unordered_set<node>& Q);

/// §3 `GUARD_OF`'s match `(p, P, Q, G)`: the guard part `p`, its member's
/// parts `P`, the other member's parts `Q` and `G = GUARDS(p, Q)`.
struct guard_match {
	tref p;
	const trefs& P;
	const trefs& Q;
	trefs G;
};

/**
 * @brief §3 `GUARD_OF(m₁, m₂)`: the first part `p`, in content order, of
 * either member that `GUARDS` the other, or `nullopt`.
 *
 * Takes the two members' parts and their content sets, as `NEG`'s factored
 * negation holds them. Sorts `parts` in place; the match refers into it.
 */
template <NodeType node>
std::optional<guard_match> guard_of(std::vector<trefs>& parts,
	const std::vector<subtree_unordered_set<node>>& in_part);

/**
 * @brief Does `phi` hold a `bf_neq`, or a negated or mirrored order operator
 * (`≰ ≮ ≥ > ≱ ≯`)? Invariant 4 forbids all of them in NEG's output, so a
 * `true` on one is a construction bug; it is the Debug assertion's predicate.
 */
template <NodeType node>
bool holds_fused_operator(tref phi);

/**
 * @brief §3 `NORMALIZE_OPERATORS(φ)`: `f ≠ 0 ↦ ¬(f = 0)`, a mirrored order
 * operator swapped and a fused negated one under `¬`, for every type; where
 * the order is total on the two sides (`order_is_total`), the order rewrites
 * (`≤ ≰ ≮ ≥ > ≱ ≯` into `<`).
 *
 * The negated rewrites are total-order laws and are unsound for a lattice
 * order, which is why the owning algebra is asked for the two sides.
 * A comparison is rewritten together with its `¬`, wherever it stands, so the
 * input need not be in NNF and `¬(f ≠ 0)` becomes `f = 0`. Postcondition:
 * no fused operator; where the order is total only `<` remains, under at
 * most one `¬` (invariant 4).
 *
 * It is `normalize_atomic_formula_operators<node, true, true>` under its spec
 * name; that pass caches per instantiation, so the flag keeps these results
 * apart from every other caller's.
 */
template <NodeType node>
tref normalize_operators(tref phi);

/// §3 `ONE_ORDER_OF_SIDES(φ)`: `l = r` and `r = l` are one literal, spelled as
/// @p phi has it first. An equation that stands there once stays as written.
template <NodeType node>
tref one_order_of_sides(tref phi);

} // namespace idni::tau_lang::anti_prenexing

#include "nnf.tmpl.h"

#endif // __IDNI__TAU__ANTI_PRENEX__NORMALISERS__NNF_H__
