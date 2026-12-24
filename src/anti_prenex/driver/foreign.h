// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file foreign.h
 * @brief §5 FOREIGN PARTS: what keeps every finite query out of a unit, and
 * the split that takes it out of the unit.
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
#include "../normalisers/nnf.h"
#include "../normalisers/simplify.h"
#include "../eliminate/finite.h"
#include "driver.h"

namespace idni::tau_lang::anti_prenexing {

/// `φ` with `f(u)` for each distinct unit `u` reached through its ∧, ∨ and ¬,
/// never inside a unit, rebuilt through the result joins above a unit that
/// changed. `f` gives `u` back to keep it.
template <NodeType node, typename F>
tref map_units(tref phi, F&& f);

/**
 * @brief §5 `SPLIT_FOREIGN_PARTS(φ)`: @p phi, what one `anti_prenex` call left
 * with a quantifier in it, with every frozen unit over a finite block split
 * over its foreign parts. The quantifiers around the units can go past them
 * then, and an engine can read what each binds.
 *
 * `nullptr`, and nothing is asked again, unless every question this brings is
 * closed once the quantifiers around it are gone and none was undecided
 * before: when there is no foreign part, when a variable free in @p phi stands
 * in such a unit outside its foreign parts, when a finite unit an engine could
 * read was left, when @p phi holds a reference or a temporal operator, when
 * the splits take more than `split_world_max` worlds, and once the call should
 * stop (§3).
 *
 * @param phi in canonically factored NNF, its terms plain
 * @param worlds what this call and the ones before it have looked at
 */
template <NodeType node>
tref split_foreign_parts(tref phi, size_t& worlds);

} // namespace idni::tau_lang::anti_prenexing

#include "foreign.tmpl.h"

#endif // __IDNI__TAU__ANTI_PRENEX__DRIVER__FOREIGN_H__
