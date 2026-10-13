// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file ask.h
 * @brief §7 `ASK`: the owning algebra's closed decision on a query, cached
 * in §1 `solver_memo`.
 *
 * The decision is `pack_decide_closed` (ba_pack_traits.h), asked of the BA
 * that owns the query's type: a whole closed formula decided whatever its
 * quantifier prefix. A query the algebra cannot read — for bv, one holding
 * a functional quantifier or a reference — is `unknown`, the same answer as
 * a decision that gives up.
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
 * query @p q of type @p type, under `solver_memo` keyed by the query's
 * canonical binder ids, so that alpha-variants meet one entry.
 *
 * `unknown` is cached too: the table is valid per solver configuration and
 * is flushed when it changes. A query the algebra cannot read is `unknown`.
 * No ctx: nothing component-scoped is read. A free variable in @p q is a
 * caller bug, Debug-asserted. The caller canonicalises @p q
 * (`canonicalise_binder_ids`): it is the memo key as it stands.
 *
 * The clock is read before the algebra is asked (§3 time limit); a cached
 * verdict reads none. Past the limit, or after a FAIL (§7), the answer is
 * `unknown`, unposed and unrecorded. The query itself runs unbounded once
 * posed.
 */
template <NodeType node>
answer ask(tref q, ba_type_id type);

} // namespace idni::tau_lang::anti_prenexing

#include "ask.tmpl.h"

#endif // __IDNI__TAU__ANTI_PRENEX__ELIMINATE__ASK_H__
