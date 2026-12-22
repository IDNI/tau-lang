// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file common_choice.h
 * @brief §6 `TRY_COMMON_CHOICE`: one block variable eliminated by the
 * atomless rule — squeeze, absorb, distribute — wherever that rule is exact
 * for the algebra at hand.
 *
 * `∃x.(f = 0 ∧ ψ)`, `f` the union of the top-level equations holding `x` and
 * `ψ` the rest, an ∧/∨ tree. Under `f = 0` the variable ranges over
 * `f₀ ≤ x ≤ f₁′`, and is free on the region `r = f₀′f₁′`. On `r` a literal
 * WANTS a value of `x`:
 *
 *     ¬(h = 0)   wants 1 on r·h₁·h₀′,  0 on r·h₀·h₁′
 *       h = 0    wants 1 on r·h₀·h₁′,  0 on r·h₁·h₀′
 *
 * THE RULE. When no ∧-node of `ψ` has two members of which one wants 1 where
 * the other wants 0, then in ANY Boolean algebra
 *
 *     ∃x.(f = 0 ∧ ψ)  ≡  f₀f₁ = 0 ∧ ψ[ ¬(h = 0) ↦ ¬(∃ₓ(f′h) = 0),
 *                                       h = 0   ↦  ∀ₓ(f ∪ h) = 0 ]
 *
 * It is exact in any Boolean algebra where no two literals of `ψ` compete.
 *
 * WHAT IT COVERS. One negative over any number of equations — the Horn
 * clause, §7's tier 1 — has no second literal to compete with. A unate `x`
 * has no 0-wants, or no 1-wants; so has an interval whose other literals all
 * grow, or all shrink, with `x`. A pin has `r = 0`. The members of an ∨ never
 * compete: each DNF clause takes one of them.
 *
 * WHERE ∃ DISTRIBUTES OVER NEGATIVES (an atomless type) two negatives never
 * compete either: a region both want is split between them. A positive
 * competes as above.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__WITNESS__COMMON_CHOICE_H__
#define __IDNI__TAU__ANTI_PRENEX__WITNESS__COMMON_CHOICE_H__

#include <optional>

#include "../foundations/fwd.h"
#include "../foundations/ctx.h"
#include "../foundations/dag.h"
#include "../foundations/terms.h"
#include "../normalisers/joins.h"
#include "../shared/cofactors.h"

namespace idni::tau_lang::anti_prenexing {

/**
 * @brief §6 `TRY_COMMON_CHOICE(x, ψ, X)`: a formula equivalent to `∃x.ψ` with
 * no binder over `x`, or `nullopt` when the rule above does not apply.
 *
 * @p psi is a conjunction or a single conjunct, its equations BDD-backed.
 * The rule reads (¬)equations PURE RELATIVE TO @p X (§1) whose record at `x`
 * is usable (`COF`): `x` in anything else — an order atom, a unit, a
 * reference, a leaf — declines. A subformula free of `x` comes back as it
 * stands. The images are `DISCHARGE`'s, so keep mode reads them as it reads
 * the leaf's (§7).
 *
 * @p distributes §7 `EX_DISTRIBUTES_OVER_NEGATIVES` of the block's types. The
 * caller asks for a block of a Boolean algebra's elements only: a variable
 * that denotes a point has no lattice between its bounds.
 */
template <NodeType node>
std::optional<tref> try_common_choice(tref x, tref psi, const block& X,
	bool distributes, ctx<node>& c);

} // namespace idni::tau_lang::anti_prenexing

#include "common_choice.tmpl.h"

#endif // __IDNI__TAU__ANTI_PRENEX__WITNESS__COMMON_CHOICE_H__
