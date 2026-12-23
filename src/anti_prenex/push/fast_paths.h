// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file fast_paths.h
 * @brief §6 the two WHOLE-FORMULA fast paths — 2a, which distributes `∃X` to
 * every negated atom in one pass, and 2b, which collapses a positive
 * skeleton on TERMS — the sign census that says which one may fire, and §3's
 * `SQUEEZE_POSITIVES` behind 2b.
 *
 * Both end in SMALL CLAUSES handed to §7 — one atom, or the top-level
 * positives plus one — and neither eliminates anything itself. Both classify
 * per X-TOUCHING LEAF: a subtree no `x ∈ X` touches is a constant under `∃X`
 * and rides along neutral.
 *
 * WHAT ARRIVES is what `PUSH_BLOCK`'s wrapper leaves: `X` non-empty and
 * narrowed to `X ∩ FV(φ)`, and, for a conjunction, every conjunct touching
 * `X` — the strip has hoisted the others outside the block already.
 *
 * `push/push_block.h` is the file that includes this one.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__PUSH__FAST_PATHS_H__
#define __IDNI__TAU__ANTI_PRENEX__PUSH__FAST_PATHS_H__

#include <optional>
#include <vector>

#include "../foundations/fwd.h"
#include "../foundations/ctx.h"
#include "../foundations/dag.h"
#include "../foundations/terms.h"
#include "../normalisers/joins.h"
#include "../shared/cofactors.h"
#include "../eliminate/eliminate_block.h"

namespace idni::tau_lang::anti_prenexing {

/// §6 `SIGN_CENSUS`'s counts: one per X-touching leaf, one per maximal
/// X-free subtree.
struct census {
	size_t pos   = 0;  ///< equations PURE RELATIVE TO `X` (§1)
	size_t neg   = 0;  ///< negated equations
	size_t other = 0;  ///< an order atom, an impure equation, a unit, a
	                   ///< reference, a temporal operator, or `¬` over one
	                   ///< of these
	size_t free  = 0;  ///< maximal subtrees `X` does not touch
};

/**
 * @brief §6 `SIGN_CENSUS(φ, X, p)`: ONE walk over the ∧/∨ structure,
 * classifying per X-touching leaf. @p p is the number of top-level positive
 * literals the caller tolerates.
 *
 * A maximal X-free subtree is NEUTRAL: counted once in `free` and not
 * descended. An X-touching ∧/∨ is descended and counts nothing; every other
 * X-touching node is a leaf of the classification and is not descended.
 * An equation not PURE RELATIVE TO `X` counts as `other`: 2b's squeeze
 * would spell its arithmetic as a Boolean `l + r = 0` the router's
 * arithmetic steps and the solver cannot read as written (§7).
 *
 * EARLY ABORT (invariant 8): the walk stops classifying the moment the counts
 * refute 2a and 2b at once — `other > 0`, or `pos > p` together with
 * `neg > 0` or `free > 0` — so the counts of an aborted census say which
 * refutation fired and nothing more.
 *
 * A node reached twice is classified once (§10), which is the count 2a asks
 * for: a duplicate of a top-level positive IS that top-level literal.
 * Uncached (§9).
 */
template <NodeType node>
census sign_census(tref phi, const block& X, size_t p);

/**
 * @brief §6 `TRY_FAST_PATHS(φ, X, ctx)`: `∃X.φ` by 2a or by 2b, or `nullopt`
 * when neither fires.
 *
 * `P` is the top-level conjunct list of PURE positive equations (§1), empty
 * unless `φ` is a conjunction; an impure positive stays an ordinary positive
 * leaf and refutes 2a. 2b takes any positive, pure or not: the term identity
 * behind it holds in every BA.
 *
 * 2a asks the type table whether `∃` distributes over negatives of the
 * block's types and gives up where it does not — the one type-specific
 * question the push asks (invariant 1), asked before anything is eliminated.
 */
template <NodeType node>
std::optional<tref> try_fast_paths(tref phi, const block& X, ctx<node>& c);

/**
 * @brief §6 `DISTRIBUTE_TO_ATOMS(φ, X, ctx, P)`: `φ`'s ∧/∨ skeleton rebuilt
 * with every X-touching LITERAL `l` — atom plus its enclosing `¬`, if any —
 * replaced by `ELIMINATE_BLOCK(⋀P ∧ l, X, ctx)`, so that the top-level
 * positives ride into every leaf's clause.
 *
 * X-free subtrees are left verbatim, with no vacuous binder, and the nodes
 * above are reassembled with the result joins, so a decided literal folds
 * through the skeleton.
 *
 * WHAT MAY STAND IN `φ`: ∧-nodes, ∨-nodes, literals and X-free subtrees —
 * 2a's census has refuted everything else.
 */
template <NodeType node>
tref distribute_to_atoms(tref phi, const block& X, ctx<node>& c,
	const trefs& P);

/**
 * @brief §3 `SQUEEZE_POSITIVES(φ)`: disjuncts `E₁ … E_k` with
 * `φ ≡ E₁ ∨ … ∨ E_k`, each `Eⱼ` the terms `t` of a conjunction of
 * equations `t = 0`, one per value type, for an ∧/∨ skeleton whose leaves
 * are positive equations (Debug-asserted).
 *
 * ∧ is distributed over ∨ on TERMS, a conjunction squeezing to one union per
 * value type (`prop:squeeze-pos`) — terms of two types never unite — so the
 * list is as long as the skeleton has DNF clauses, the honest cost of 2b
 * (invariant 8). One type, the common case, gives one term per disjunct. A
 * shared sub-skeleton is squeezed once.
 *
 * Each union is the library's `bdd_or` of the two terms' BDDs, and the list
 * is NOT deduplicated — an equal disjunct elsewhere in the list is left
 * standing.
 */
template <NodeType node>
std::vector<trefs> squeeze_positives(tref phi);

/**
 * @brief §6 `PROJECT_POSITIVES(φ, X, ctx)`: 2b's disjuncts, `E₁ … E_k` with
 * `∃X.φ ≡ ∃X.E₁ ∨ … ∨ ∃X.E_k`, without the cross product of φ's conjuncts.
 *
 * The conjuncts are squeezed one after another, in EXPAND's order, into a
 * LIVE SET of partial unions. A block variable that no conjunct to come
 * holds is quantified at once, `∀_x (h ∪ g) = ∀_x h ∪ g`; then partial unions
 * that became equal are one, one with no zero is dropped, and one that
 * another lies below is dropped, since `h ≤ g` makes `g = 0` imply `h = 0`
 * through every later union and quantification. On a chain of conjuncts the
 * set stays as small as the choices its open variables tell apart, where the
 * product multiplies all of them.
 *
 * The lists are pruned at every junction, not at the top alone: below a
 * disjunction nothing is quantified, but equal and implied unions go there too,
 * and a member of a top-level disjunction is projected on its own. `nullopt`
 * when a list stays longer than 256: the block is then not 2b's.
 *
 * In keep mode, and over a type that is no Boolean algebra, no variable is
 * quantified here: the disjuncts are `SQUEEZE_POSITIVES(φ)`'s, deduplicated.
 */
template <NodeType node>
std::optional<std::vector<trefs>> project_positives(tref phi, const block& X,
	ctx<node>& c);

} // namespace idni::tau_lang::anti_prenexing

#include "fast_paths.tmpl.h"

#endif // __IDNI__TAU__ANTI_PRENEX__PUSH__FAST_PATHS_H__
