// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file horn.h
 * @brief Horn equations over elements, and §7 THE HORN PARTS of a finite
 * clause: what the atomless rule —
 * squeeze, absorb, distribute — answers on a finite type, before any query.
 *
 * `∃` distributes over the variable-disjoint parts of a clause, so every part
 * is judged on its own:
 *
 * - AT MOST ONE UNMET NEGATIVE at each value of the parameters. A literal
 *   or a flat tree alone is the tier-1 lemma of §7. Each literal with
 *   ∀_X(f ∪ g) ≠ 0 already holds at every zero of f, even for a tuple X.
 * - SEVERAL NEGATIVES THAT DO NOT COMPETE: a variable all of them want on one
 *   side leaves by the same mathematics (`witness/common_choice.h`), however
 *   many they are, and what is left can be a one-negative part.
 *
 * Two remaining negatives can still compete for atoms. The residual keeps
 * the equation, since a tuple outside its forced part need not be a zero.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__ELIMINATE__HORN_H__
#define __IDNI__TAU__ANTI_PRENEX__ELIMINATE__HORN_H__

#include <optional>
#include <vector>

#include "../foundations/fwd.h"
#include "../foundations/ctx.h"
#include "../foundations/dag.h"
#include "../foundations/terms.h"
#include "../shared/parts.h"
#include "../normalisers/joins.h"
#include "../witness/common_choice.h"
#include "atomless.h"
#include "conditions.h"
#include "competing.h"

namespace idni::tau_lang::anti_prenexing {

/// The condition is equivalent to ∃X.⋀clause. When it holds, the terms
/// in witness, in X order, solve the clause. Several inequations can
/// require a split or a matching: an empty witness means condition only.
/// Terms may be BDD-backed, as in ELIMINATE_BLOCK. A counted condition
/// compares numbers of atoms by a subtraction, which the elimination of
/// an enclosing block cannot read.
struct element_solution {
	tref condition;
	trefs witness;
	bool counted = false;
};

/**
 * @brief Solve Horn equations in the elements X of one Boolean algebra.
 * The failure term of each equation must be a join of increasing parts
 * and parts p·x′ with p increasing in the other unknowns. The dual reads
 * all unknowns complemented. Equations alone give the least solution
 * (greatest for the dual). One inequation also gets a witness.
 *
 * Takes the conjuncts, plain or prepared, with distinct variable nodes
 * in a nonempty X. X-free conjuncts pass through. Returns nullopt if a
 * dependent literal is unreadable, the cover cannot be certified or
 * competing inequations exceed the counting method.
 */
template <NodeType node>
std::optional<element_solution> solve_horn(const trefs& clause, const block& X,
	bool dual = false);

/// §7 `ELIMINATE_BLOCK` and the pure finite method, for what a step here
/// leaves; eliminate_block.h and pure_finite.h document them.
template <NodeType node>
tref eliminate_block(tref clause, const block& X, ctx<node>& c);
template <NodeType node>
tref eliminate_pure_finite_clause(const trefs& conjuncts, const block& X,
	ctx<node>& c);

/**
 * @brief §7 `HORN_PART(part, comps, ctx)`: `∃X_part.part` modulo the clause's
 * `pos`, or `nullopt` when it takes a query.
 *
 * @param comps the squeezed positives of the whole clause
 */
template <NodeType node>
std::optional<tref> horn_part(const part<node>& p,
	const std::vector<component<node>>& comps, ctx<node>& c);

/**
 * @brief §7 `HORN_PARTS(clause, X, comps, ctx)`: `∃X.⋀conjuncts` modulo the
 * clause's `pos`, or `nullopt` when no part of it is one of the above.
 *
 * The parts `HORN_PART` answers are joined, the first `F` deciding, and what
 * is left of the clause goes back to the pure finite method, whose tiers then
 * see it alone.
 *
 * @param conjuncts the clause squeezed and subsumed; @param X its block
 */
template <NodeType node>
std::optional<tref> horn_parts(const trefs& conjuncts, const block& X,
	const std::vector<component<node>>& comps, ctx<node>& c);

/**
 * @brief Every variable of @p X that one pass finds nothing to compete for in
 * `⋀conjuncts` eliminated, and `ELIMINATE_BLOCK` over the rest; `nullopt` when
 * there is none. For a
 * clause with conjuncts no tier reads — a unit, arithmetic — as long as the
 * variable is in none of them.
 */
template <NodeType node>
std::optional<tref> eliminate_uncontested(const trefs& conjuncts, const block& X,
	ctx<node>& c);

} // namespace idni::tau_lang::anti_prenexing

#include "horn.tmpl.h"

#endif // __IDNI__TAU__ANTI_PRENEX__ELIMINATE__HORN_H__
