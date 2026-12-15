// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __BLOCK_ATOM_PROFILE_H__
#define __BLOCK_ATOM_PROFILE_H__

#include <functional>

#include "tau_tree.h"
#include "eliminability.h"

namespace idni::tau_lang {

/**
 * @internal
 * @brief Sign census of the atomic formulas a quantifier block scopes over.
 *
 * Chapter 5's steps 2a and 2b are guarded by whole-formula sign predicates:
 * 2a fires when *every* atom is negated, 2b when *no* atom is negated. This
 * struct answers both, and additionally reports whether the formula holds any
 * skipped (e.g. bitvector) node at all -- neither fast path may fire in that
 * case, because both rewrite atoms the eliminability analysis reserves for
 * predicate blasting or the solver.
 * @tparam node Tree node type.
 * @endinternal
 */
template<NodeType node>
struct block_atom_profile {
	/// Count of `f = 0` atoms.
	size_t positives = 0;
	/// Count of `!(f = 0)` atoms.
	size_t negatives = 0;
	/// Count of atoms neither fast path can handle: `bf_lt`, `bf_lteq`,
	/// `wff_ref`, nested quantifiers, negations of any of those.
	size_t others = 0;
	/// Counts of `f = 0` and `!(f = 0)` atoms that hold no block variable,
	/// when the census was asked to tell them apart (`profile_block_atoms`'s
	/// @p holds_block_var); such an atom is in neither count above.
	size_t free_positives = 0;
	size_t free_negatives = 0;
	/// Any node the eliminability analysis skips, anywhere in the formula.
	bool skip_content = false;
	/// Any node carrying a BA type that has atoms -- `bool`, or one whose
	/// owner does not declare it atomless. Only computed when the sign census
	/// would otherwise let `all_negated()` fire, since that is the only guard
	/// that needs it.
	bool atomic_ba_content = false;

	/// Paper step 2a's guard.
	///
	/// `distribute_block_over_atoms`, the law this guards, is Corollary 5.1
	/// with J1 empty and holds only in an *atomless* Boolean algebra: for
	/// `bv[1]`, `ex x (x != 0 && x' != 0)` is F while the distributed
	/// `ex x (x != 0) && ex x (x' != 0)` is T. `!skip_content` alone does not
	/// establish atomlessness (an analysis that skips nothing passes it), so
	/// the guard also requires `!atomic_ba_content`. An atom that holds no
	/// block variable is a constant for the law, whatever its sign: the
	/// distribution leaves it unbound.
	/// @return true when every atom over the block is a negated equation
	///         and nothing is skipped or atomic.
	bool all_negated() const {
		return !skip_content && !atomic_ba_content && others == 0
			&& positives == 0 && negatives > 0;
	}
	/// Paper step 2b's guard.
	/// @return true when every atom is an equation `f = 0` and nothing is
	///         skipped; valid in any Boolean algebra, so atomicity is not
	///         consulted.
	bool all_positive() const {
		return !skip_content && others == 0
			&& negatives == 0 && free_negatives == 0
			&& positives + free_positives > 0;
	}
};

/**
 * @internal
 * @brief Computes the sign census of @p formula's atomic formulas.
 *
 * Descends through `wff_and`/`wff_or` only; `wff_t`/`wff_f` are ignored (they
 * are not atoms). Everything else is counted and not descended into, so an
 * atom nested under a quantifier is counted once as `others` rather than
 * having its own atoms folded into the census of the enclosing scope.
 *
 * @p formula is expected to have been through
 * `normalize_atomic_formula_operators`, so negative atoms appear as
 * `!(f = 0)` and never as `bf_neq`.
 * @tparam node Tree node type.
 * @param formula Matrix of a quantifier block.
 * @param el Eliminability analysis marking content this pass must not
 *        rewrite (`el.skip(n)`).
 * @param guards_only When `true`, stop the census as soon as neither
 *        `all_negated()` nor `all_positive()` can still hold. Both predicates
 *        stay exact -- they require `others == 0` and one of the sign counts to
 *        be zero -- but the individual counts become lower bounds. Callers that
 *        read `positives`/`negatives`/`others` directly must leave it `false`
 *        (the default); the two hot call sites in `anti_prenex_block` only read
 *        the guards, and pay a full traversal per node per recursion level
 *        without this.
 * @param holds_block_var When set, an equation or negated equation for
 *        which it is false is counted in `free_positives`/`free_negatives`
 *        instead of `positives`/`negatives`.
 * @return The census.
 * @endinternal
 */
template<NodeType node>
block_atom_profile<node> profile_block_atoms(tref formula,
	const eliminability<node>& el, bool guards_only = false,
	const std::function<bool(tref)>& holds_block_var = {});

} // namespace idni::tau_lang

#include "block_atom_profile.tmpl.h"

#endif // __BLOCK_ATOM_PROFILE_H__
