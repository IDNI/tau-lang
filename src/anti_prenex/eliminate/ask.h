// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file ask.h
 * @brief §7 `ASK`: the owning algebra's closed decision on a query, cached
 * in §1 `solver_memo`.
 *
 * The decision is `pack_decide_closed` (ba_pack_traits.h), asked of the one
 * BA that owns every type of the query — its variables' and its atoms': a
 * whole closed formula decided whatever its quantifier prefix. A query of
 * `decide_finite` holds no arithmetic beyond LINEAR and is posed the owner's
 * decision for LINEAR content where it declares one. A query with
 * no single owner, or one the algebra cannot read — for bv, one holding a
 * functional quantifier or a reference — is `unknown`, the same answer as a
 * decision that gives up.
 *
 * Two caches may sit on the way: `solver_memo` here, keyed by the canonical
 * query and flushed when the solver configuration changes (§1 cache scope),
 * and whatever memo the algebra keeps behind its own decision.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__ELIMINATE__ASK_H__
#define __IDNI__TAU__ANTI_PRENEX__ELIMINATE__ASK_H__

#include "../foundations/fwd.h"
#include "../foundations/ctx.h"
#include "../foundations/prims.h"

namespace idni::tau_lang::anti_prenexing {

/**
 * @brief §7 `ASK(q)`: the owning algebra's closed decision on the CLOSED
 * query @p q, under `solver_memo` keyed by the query's canonical binder ids,
 * so that alpha-variants meet one entry.
 *
 * An `unknown` the algebra gives is cached too: the table is valid per
 * solver configuration and is flushed when it changes. A query with no single owner, or one the
 * algebra cannot read, is `unknown`. The owner is found in one walk over
 * the query, on a miss alone.
 * No ctx: nothing component-scoped is read. A free variable in @p q is a
 * caller bug, Debug-asserted. The caller canonicalises @p q
 * (`canonicalise_binder_ids`): it is the memo key as it stands.
 *
 * The clock is read before the algebra is asked (§3 time limit); a cached
 * verdict reads none. Past the limit, or after a FAIL (§7), the answer is
 * `unknown`, unposed and unrecorded. Under a limit the decision ends by the
 * call's deadline, with no bound of its own, wherever the algebra can bound
 * it; without one the algebra's own bound applies. A decision cut off — its
 * time ran out, or its process failed — is `unknown`, recorded nowhere and
 * one taint (§1 cache scope), and marks the call expired past its deadline;
 * the next query is posed afresh.
 *
 * @param decision `linear` for a query holding no arithmetic beyond LINEAR
 * (§1): the owner decides it by its decision for LINEAR content where it
 * declares one, else by its closed decision.
 */
template <NodeType node>
answer ask(tref q, closed_decision decision = closed_decision::plain);

/// The verdict on an open query `q` closed both ways, free variables `Z`:
/// `∀Z.q` holds, `∃Z.q` fails, neither, or not known.
enum class closing { valid, unsat, neither, unknown };

/**
 * @brief §7 the solver's two closings of an open query, `ASK(∀Z.q)` first:
 * `valid` on `sat`, then `unsat` when `ASK(∃Z.q)` is `unsat`, `neither`
 * when both answered, else `unknown`.
 *
 * @param all `∀Z.q`, canonical
 * @param ex `∃Z.q`, canonical
 */
template <NodeType node>
closing ask_closings(tref all, tref ex);

} // namespace idni::tau_lang::anti_prenexing

#include "ask.tmpl.h"

#endif // __IDNI__TAU__ANTI_PRENEX__ELIMINATE__ASK_H__
