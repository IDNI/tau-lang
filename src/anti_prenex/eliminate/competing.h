// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file competing.h
 * @brief §3 `COUNT_COMPETING(φ)`: the binders a call would keep because
 * inequations compete for the elements of a finite algebra, eliminated by
 * counting those elements.
 *
 * Over an atomless algebra inequations are independent of each other: a region
 * two of them want is split. A finite algebra has atoms, and one atom serves
 * two inequations only when one value of the block satisfies both there. With
 *
 *     C_S = ∃X (f′ · ∏_{i ∈ S} g_i),
 *
 * the atoms at which some value of `X` allowed by `f = 0` serves every
 * inequation of `S` at once,
 *
 *     ∃X (f = 0 ∧ ⋀ᵢ ¬(g_i = 0))  ≡  ∀X f = 0 ∧
 *         ⋁_{P a partition of the inequations} ⋀_{∅ ≠ J ⊆ P} |⋃_{S ∈ J} C_S| ≥ |J|.
 *
 * It is exact where an atom takes any value of `X`, whatever the other atoms take.
 *
 * For two inequations: one atom serves both, or each has an atom and the two
 * have two atoms together. `x·a ≠ 0 ∧ x′·b ≠ 0` is `a ≠ 0 ∧ b ≠ 0 ∧ |a ∪ b| ≥ 2`.
 *
 * THE COUNT is arithmetic: `|u| ≥ 2` is `u & (u − 1) ≠ 0`, the lowest bit
 * dropped. No condition of the Boolean algebra alone says it, so a type without
 * modular arithmetic keeps its binder. For the same reason `ANTI_PRENEX` does not
 * call the step: where its result is quantified again — a fixpoint's next step, a
 * game's next region — the subtraction would send that block's query from the
 * sweep to the solver. It is for a formula that is an ANSWER, as the one
 * `api::eliminate_quantifiers` returns.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__ELIMINATE__COMPETING_H__
#define __IDNI__TAU__ANTI_PRENEX__ELIMINATE__COMPETING_H__

#include "../foundations/fwd.h"
#include "../foundations/dag.h"
#include "../foundations/terms.h"
#include "../foundations/prims.h"
#include "../normalisers/nnf.h"
#include "../normalisers/simplify.h"

namespace idni::tau_lang::anti_prenexing {

/// Does `f = 0` guarantee `g ≠ 0` for every value of the parameters?
/// The meet of the leaves of `f ∪ g` takes the meet over X and the
/// parameters together. An inconclusive test leaves the literal in place.
template <NodeType node>
bool already_met(typename tau_term_bdd<node>::ref f,
	typename tau_term_bdd<node>::ref g, ba_type_id type);

/// Can the remaining inequations be projected one by one, even when
/// which of them is met depends on the parameters?
template <NodeType node>
bool at_most_one_unmet(typename tau_term_bdd<node>::ref f,
	const typename tau_term_bdd<node>::refs& gs, const block& X, ba_type_id type);

/**
 * @brief §3 `COUNT_COMPETING(φ)`: @p phi with every outermost run of equal
 * binders replaced by its quantifier-free form, where the run is open, over
 * variables of one type with modular arithmetic, its body is quantifier-free,
 * every atom holding a variable of the run is an equation pure relative to it
 * with no such variable hidden in a leaf of its diagram, and each DNF clause
 * projects by pairs or has at most three inequations left to count after
 * removing those implied by its equations. A `∀` run is read as `¬∃¬`.
 * What this pass leaves over a number is finished inside out: larger systems
 * are counted when that is cheaper than an expansion, else the turning points
 * of the comparisons are tried, or the bits or the values of the variable
 * projected. A binder stays only where the copies for all its values would
 * pass `qbf_open_node_max`. ANTI_PRENEX takes none of these last steps.
 *
 * @param phi a formula in plain terms, as `ANTI_PRENEX` returns it
 * @return in the same spelling; @p phi itself when nothing is replaced
 */
template <NodeType node>
tref count_competing(tref phi);

} // namespace idni::tau_lang::anti_prenexing

#include "competing.tmpl.h"

#endif // __IDNI__TAU__ANTI_PRENEX__ELIMINATE__COMPETING_H__
