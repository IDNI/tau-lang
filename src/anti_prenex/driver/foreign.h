// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file foreign.h
 * @brief §5 FOREIGN PARTS: what keeps every finite query out of a unit, and
 * the two steps that take it out of the unit.
 *
 * A finite query reads the finite types of one algebra, and no reference
 * (§7). A unit over a finite block that holds anything else is FROZEN: no
 * block that encloses it ever decides it, closed or not. A FOREIGN PART of
 * the unit is a part of it that no such query reads and that holds no variable
 * the unit binds. It has one truth for the whole unit `U`, so for every part
 * `p` and any algebra
 *
 *     U  =  (p ∧ U[p ↦ T])  ∨  (¬p ∧ U[p ↦ F])
 *
 * and a query reads what is left once no foreign part is. The members of one
 * ∧ or one ∨ that are foreign make one part together, at any depth of the
 * unit, below its inner binders too.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__DRIVER__FOREIGN_H__
#define __IDNI__TAU__ANTI_PRENEX__DRIVER__FOREIGN_H__

#include "../foundations/fwd.h"
#include "../foundations/ctx.h"
#include "../foundations/dag.h"
#include "../foundations/prims.h"
#include "../foundations/terms.h"
#include "../normalisers/joins.h"
#include "../normalisers/simplify.h"
#include "../eliminate/finite.h"
#include "../push/expand.h"

namespace idni::tau_lang::anti_prenexing {

/// `φ` with `f(u)` for each distinct unit `u` reached through its ∧, ∨ and ¬,
/// never inside a unit, rebuilt through the result joins above a unit that
/// changed. `f` gives `u` back to keep it.
template <NodeType node, typename F>
tref map_units(tref phi, F&& f);

/**
 * @brief §4 the truth of the unit @p u as `T` or `F`, `nullptr` when @p u is
 * not one question or stays undecided. A truth value is its own.
 *
 * Defined in driver/driver.tmpl.h, whose pass it runs.
 *
 * @param brief by the bounded routes of `DECIDE_UNIT` alone, without the push
 *        that has no bound
 */
template <NodeType node>
tref unit_truth(tref u, const keep_functional_fn<node>& kf, bool brief);

/**
 * @brief §5 `DECIDE_OVER_FOREIGN(φ, P, kf)`: @p phi with every unit that binds
 * a variable of the block @p P and is CLOSED BUT FOR ITS FOREIGN PARTS as a
 * formula over them. A unit that is not, or that stays undecided, stays as it
 * is.
 *
 * With a truth for every foreign part such a unit is one question (§4), so its
 * WORLDS are decided, one part after the other: the one found in the most
 * junctions first, each world simplified under the parts it has fixed, which
 * settles those they contradict or imply.
 *
 * TWO BOUNDS answer for many worlds at once. In NNF (invariant 4) a formula
 * grows with each of its members, so no world is above the unit with `T` for
 * every part left, nor below the one with `F`: the first false, or the second
 * true, is the truth of them all. Both are asked by the bounded routes alone.
 *
 * At most `split_world_max` worlds are looked at, the inner ones included;
 * past them, and once the call should stop (§3), the unit stays as it is.
 */
template <NodeType node>
tref decide_over_foreign(tref phi, const block& P,
	const keep_functional_fn<node>& kf);

/// §5: does a variable of @p P sit in a foreign part of a frozen unit of
/// @p phi whose finite queries do not read its type?
template <NodeType node>
bool sits_in_foreign(tref phi, const block& P);

/**
 * @brief §5 `SPLIT_ON_FOREIGN(φ, P)`: @p phi with every unit `sits_in_foreign`
 * finds split over those of its foreign parts that hold a variable of @p P,
 * which leaves @p P outside the units. No world is decided: the units may be
 * open.
 *
 * A unit with more than `split_world_max` worlds stays as it is, and so does
 * every unit once the call should stop (§3).
 */
template <NodeType node>
tref split_on_foreign(tref phi, const block& P);

} // namespace idni::tau_lang::anti_prenexing

#include "foreign.tmpl.h"

#endif // __IDNI__TAU__ANTI_PRENEX__DRIVER__FOREIGN_H__
