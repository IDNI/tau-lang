// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file normal_forms_transformations.h
 * @brief Shared formula-transformation helpers used by normal-form and interpreter code.
 *
 * This file declares the public rewrite and simplification helpers that support
 * normal-form conversion, quantifier elimination, and interpreter-specific
 * temporal formula alignment. Internal helpers reside in
 * normal_forms_transformations.tmpl.h.
 */

#ifndef __IDNI__TAU__NORMAL_FORMS_TRANSFORMATIONS_H__
#define __IDNI__TAU__NORMAL_FORMS_TRANSFORMATIONS_H__

#include "tau_tree.h"

namespace idni::tau_lang {

/**
 * @brief Memory slot identifiers for pre-order traversal caching.
 *
 * These slots are used as template parameters to `pre_order::apply_unique`
 * to select a specific static cache that avoids redundant rewriting on
 * already-visited sub-trees within a single traversal pass.
 */
enum MemorySlotPre {
	// Slot 0 means "no memoization" to the traversals; keep it unused.
	normalize_ba_m = 1,      ///< Cache slot for normalize_ba traversals.
	push_negation_in_m,      ///< Cache slot for push_negation_in traversals.
	to_dnf_m,                ///< Cache slot for to_dnf traversals.
	to_cnf_m,                ///< Cache slot for to_cnf traversals.
	synt_path_simp_m,        ///< Cache slot for syntactic path simplification traversals.
	/// Cache slot for `push_negation_in<node, is_wff, false>`. The two
	/// `fuse_atoms` instantiations rewrite an atom differently, so a shared
	/// memo would hand one caller the other's tree.
	push_negation_in_nofuse_m,
	/// Cache slot for `to_canonically_factored_nnf`
	/// (anti_prenex/normalisers/nnf.h). Separate from
	/// `push_negation_in_m`, whose pass fuses a negated atom into `!=` and
	/// friends — which that module must never build.
	factored_nnf_m
};

/**
 * @brief Convert `!=` (bf_neq) atoms to negated equalities.
 *
 * Rewrites every sub-formula of the form `$X != $Y` into `!($X = $Y)`.
 * @tparam node Tree node type.
 * @param fm The formula to transform.
 * @return Transformed formula with all `bf_neq` replaced by negated `bf_eq`.
 */
template <NodeType node>
tref unequal_to_not_equal(tref fm);

/**
 * @brief Rewrite the order atoms into literals over `<` and `<=`.
 *
 * Rewrites `$X !< $Y` into `!($X < $Y)`, `$X !<= $Y` into `!($X <= $Y)`,
 * and the `>` / `>=` atoms (and their negations) into the swapped `<` /
 * `<=` (negated) atoms, so that a formula only carries `bf_lt` and `bf_lteq`
 * order atoms, possibly under `wff_neg`. The order-atom counterpart of
 * unequal_to_not_equal, used by dnf_cnf_to_reduced to present the order
 * atoms as BDD variables.
 * @tparam node Tree node type.
 * @param fm The formula to transform.
 * @return Transformed formula with all order atoms as (negated) `bf_lt` / `bf_lteq`.
 */
template <NodeType node>
tref order_atoms_to_literals(tref fm);


/**
 * @brief Normalize an equality or disequality to the form `expr (!)= 0`.
 *
 * Rewrites `X = Y` to `(X + Y) = 0` and `X != Y` to `(X + Y) != 0`
 * by introducing an XOR term.
 * @tparam node Tree node type.
 * @param eq The equation (wrapped in wff) to normalize.
 * @return Normalized equation with zero right-hand side, or @p eq unchanged
 * when it is not a `bf_eq`/`bf_neq` wff.
 */
template <NodeType node>
tref norm_equation(tref eq);


/**
 * @brief Normalize all equalities and disequalities in `fm` to `expr (!)= 0`.
 *
 * Applies `norm_equation` to every `bf_eq`/`bf_neq` sub-formula via a
 * pre-order traversal.
 * @tparam node Tree node type.
 * @param fm The formula containing equations to normalize.
 * @return Formula with all equations in normalized form.
 */
template <NodeType node>
tref norm_all_equations(tref fm);


/**
 * @brief Expand one XOR node `A ^ B` into `A B' | A' B`.
 * @tparam node Tree node type.
 * @param fm The node to transform: a `bf` whose child is `bf_xor`.
 * @return The expansion, or `fm` unchanged when it has no `bf_xor` child.
 */
template <NodeType node>
tref apply_xor_def(tref fm);

/**
 * @brief Expand one XOR node `A ^ B` into `(A | B) & (A' | B')`.
 * @tparam node Tree node type.
 * @param fm The node to transform: a `bf` whose child is `bf_xor`.
 * @return The expansion, or `fm` unchanged when it has no `bf_xor` child.
 */
template <NodeType node>
tref apply_xor_def_cnf(tref fm);

/**
 * @brief Expand all XOR sub-expressions throughout `fm`.
 *
 * Applies `apply_xor_def` recursively to every `bf_xor` node via pre-order.
 * @tparam node Tree node type.
 * @param fm The formula to transform.
 * @return Formula with all XOR nodes expanded.
 */
template <NodeType node>
tref apply_all_xor_def(tref fm);


/**
 * @brief Push all negations to the literal level (NNF pre-step for DNF).
 *
 * Applies `push_negation_one_in` in one `pre_order` pass, cached in slot
 * `push_negation_in_m`. Operates on wff or bf depending on `is_wff`.
 * @tparam node Tree node type.
 * @tparam is_wff `true` for wff, `false` for bf (default: `true`).
 * @tparam fuse_atoms `true` (default) fuses a negated atom into its negated
 * operator (`!(x = y)` becomes `x != y`, `!(x < y)` becomes `x !< y`, ...);
 * `false` leaves every atom under its `!` and pushes only through the
 * connectives, the binders, the temporal operators and the sugar, which is
 * what the anti-prenexing module needs. Each instantiation has its own memo
 * slot.
 * @param fm Formula to transform.
 * @return Formula with all negations pushed to literals.
 */
template <NodeType node, bool is_wff = true, bool fuse_atoms = true>
tref push_negation_in(tref fm);

/**
 * @brief Apply full syntactic simplifications to a formula.
 *
 * Combines `simplify_using_equality` (equality propagation) and
 * `syntactic_path_simplification` (path contradiction/tautology removal) in
 * sequence.
 *
 * @note This pass takes no `skip` predicate, unlike `anti_prenex_block`'s
 * other steps. Neither
 * `simplify_using_equality` nor `syntactic_path_simplification` has a
 * BV-specific check to guard, so a caller that skips bitvector content
 * elsewhere in the pipeline must not assume this step leaves it alone --
 * `simplify_using_equality` ends in `to_nnf`, which does rewrite bitvector
 * comparison atoms.
 * @tparam node Tree node type.
 * @param formula Formula to simplify.
 * @return Simplified formula, or the error of `simplify_using_equality`.
 */
template <NodeType node>
result<tref> syntactic_formula_simplification(tref formula);

// Forward declarations needed by .tmpl.h bodies.
// Full declarations/definitions come from their respective heuristic headers.
/// @cond FORWARD_DECL
template <NodeType node>
result<tref> simplify_using_equality(tref fm);

template <NodeType node>
tref syntactic_path_simplification(tref fm);
/// @endcond

#include "normal_forms_transformations.tmpl.h"

} // namespace idni::tau_lang

#endif // __IDNI__TAU__NORMAL_FORMS_TRANSFORMATIONS_H__
