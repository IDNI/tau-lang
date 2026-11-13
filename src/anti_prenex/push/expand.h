// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file expand.h
 * @brief §6 `EXPAND`, the floor of the conjunction's ladder — `∃X` distributed
 * over ONE disjunctive conjunct, one case per member — with `FOLD_DECIDED`,
 * the probe that folds a (¬)equation its cofactors prove `F`.
 *
 * WHAT ARRIVES is what the ladder leaves: a conjunction under a non-empty `X`
 * narrowed to `X ∩ FV(ψ)`, every conjunct touching `X`, at least one of them
 * an ∨-node, and no cheaper step having taken it.
 *
 * `push/push_block.h` is the file that includes this one: every case goes
 * back through `push_block`.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__PUSH__EXPAND_H__
#define __IDNI__TAU__ANTI_PRENEX__PUSH__EXPAND_H__

#include <optional>

#include "../foundations/fwd.h"
#include "../foundations/ctx.h"
#include "../foundations/dag.h"
#include "../foundations/prims.h"
#include "../foundations/terms.h"
#include "../foundations/subst.h"
#include "../normalisers/joins.h"
#include "../normalisers/simplify.h"
#include "../shared/cofactors.h"
#include "../eliminate/eliminate_block.h"
#include "../eliminate/isolate.h"
#include "../witness/witness.h"

namespace idni::tau_lang::anti_prenexing {

/**
 * @brief §6 `FOLD_DECIDED(C, X, ctx)`: the conjunct list with every
 * (¬)equation proven `F` by its one-variable probe folded out — a positive
 * one makes the list `F` (`nullopt`); a negated one rides out as `T`; a
 * negative tree's literal folds the tree up, and a tree folded to `T` is
 * dropped.
 *
 * THE PROBE, on the innermost block variable `x̂` of the term `f`: `f = 0`
 * forces `f₀·f₁ = 0` on every variable, so a residual `p` that is a nonzero
 * constant proves the atom `F` — the product of two cofactors, which
 * `SIMPLIFY_ATOM` does not see. One `COF` per (¬)equation, memoised there.
 */
template <NodeType node>
std::optional<trefs> fold_decided(const trefs& C, const block& X,
	ctx<node>& c);

/**
 * @brief §6 `EXPAND(ψ, X, ctx)`: `∃X` distributed over ONE disjunctive
 * conjunct `D`, one case per member, each handed back to `PUSH_BLOCK`; the
 * floor of the conjunction's ladder.
 *
 * `E` is the plain conjuncts through `FOLD_DECIDED`, whose `F` is the answer.
 * `D` minimises (the prio of its innermost block variable, its member count,
 * content order), so the expansion order is fixed by content and converging
 * states build equal memo keys. Every member of `D` goes through
 * `FOLD_DECIDED` before any case: a dead one builds nothing, and a member
 * proven `T` makes `D` `T` before any case is pushed. The live ones are
 * pushed in THE CASE ORDER below; each case is `SIMPLIFY`d over `E` and the
 * member alone. The cases need not be disjoint, since `∃X` distributes over
 * `∨`, so none carries the complement of another. A case deciding `T` ends
 * the expansion. Each case reads the clock first (§3 time limit); past the
 * limit, or after a FAIL (§7), the input comes back re-wrapped.
 *
 * THE CASE ORDER aims at the first `T`, which ends the expansion. The ∨-join
 * is a function of the member set, so the order selects only the exit taken.
 * With two live members or more, one key per member, a pure function of `ψ`
 * and `X`, compared in turn: a
 * SURE BINDER's rank (finite and open blocks only), GUARDED (open blocks: a
 * conjunct free of `X`, so the case is never `T` alone), no PIN (an affine
 * `cof_pin` on a block variable), a nested ∨ that is no negative tree, the
 * weight `c·2ʰ`, the size; then content order. `c` sums the conjuncts
 * touching `X`; `h` sums their bits, each at most `case_literal_bits_max`
 * and in all at most `case_bits_max`. A sure binder goes last when another
 * member is unguarded, else first.
 *
 * THE SURVIVING-BINDER EXIT, finite types only: a case whose result holds,
 * on its ∧/∨/¬ skeleton, a unit binding a variable of `X` stops the
 * expansion untainted, and the input comes back re-wrapped as one compact
 * unit for §7's closed query. Such a re-wrap stops the enclosing `EXPAND`'s
 * case alike, so the exit climbs to the outermost `EXPAND` of the path.
 *
 * THE CASE BUDGET, finite types only: the outermost finite `EXPAND` of a path
 * opens a budget of `expand_case_max` live cases, shared by every finite
 * `EXPAND` nested in its cases; a dead case spends none. Past it the input
 * comes back re-wrapped, tainted. A non-finite `EXPAND` neither spends nor
 * stops on it.
 *
 * THE SMALL-UNIT FOLD: at both finite exits, `ψ`'s small units are re-pushed
 * first (`fold_small_units`), and the re-wrap and its closed test read the
 * folded `ψ`; the re-wrap binds only the variables of `X` it still holds.
 *
 * THE CLOSED RE-WRAP: at both finite exits, a re-wrap with no free variable
 * (`FV(ψ) ⊆ X`) is decided by `decide_closed_finite_unit`, and its `T` or
 * `F` is the result, untainted. An undecided one comes back as above.
 */
template <NodeType node>
tref expand(tref psi, const block& X, ctx<node>& c);

/// §6 the surviving-binder test of `EXPAND` and `FOLD_SMALL_UNITS`: does a
/// unit reached through the ∧, ∨ and `¬` of @p r bind a variable of @p X in
/// its leading binder run? A unit's body is never entered.
template <NodeType node>
bool holds_surviving_binder(tref r, const block& X);

} // namespace idni::tau_lang::anti_prenexing

#include "expand.tmpl.h"

#endif // __IDNI__TAU__ANTI_PRENEX__PUSH__EXPAND_H__
