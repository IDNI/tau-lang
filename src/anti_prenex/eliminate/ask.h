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
 * reference — is `unknown`, the same answer as a decision that gives up.
 *
 * Two caches may sit on the way: `solver_memo` here, keyed by the canonical
 * query and flushed when the solver configuration changes (§1 cache scope),
 * and whatever memo the algebra keeps behind its own decision.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__ELIMINATE__ASK_H__
#define __IDNI__TAU__ANTI_PRENEX__ELIMINATE__ASK_H__

#include <chrono>
#include <string>

#include "../foundations/fwd.h"
#include "../foundations/ctx.h"
#include "../foundations/prims.h"

namespace idni::tau_lang::anti_prenexing {

/// §7 a TURN of `ASK`, posed by `decide_finite`: its length in, and how a
/// decision it cut off ended out.
struct ask_turn {
	std::chrono::steady_clock::duration length;
	/// The decision was cut off within the turn, not at the call's deadline:
	/// `out of time`, which `ask` answers as `unknown`.
	bool out_of_time = false;
	/// With `out_of_time`: the algebra's own bound ended the turn.
	bool own_bound = false;
	/// With `own_bound`: the algebra's message of the cut-off.
	std::string message{};
};

/**
 * @brief §7 `ASK(q)`: the owning algebra's closed decision on the CLOSED
 * query @p q, under `solver_memo` keyed by the query's canonical binder ids,
 * so that alpha-variants meet one entry.
 *
 * An `unknown` the algebra gives is cached too: the table is valid per
 * solver configuration and is flushed when it changes. It answers a `linear`
 * query alone: a plain one is posed again, since the plain decision may
 * decide what the one for LINEAR content gave up on, and the algebra's own
 * memo answers what it already asked. A query with no single owner, or one
 * the algebra cannot read, is `unknown`. The owner is found in one walk over
 * the query, on a miss alone. An error of the algebra's decision is
 * `unknown` as well, recorded nowhere and one taint, and waits in
 * `pending_report` (tau_diagnostics.h) for the report of the unit of work.
 * No ctx: nothing component-scoped is read. A free variable in @p q is a
 * caller bug, Debug-asserted. The caller canonicalises @p q
 * (`canonicalise_binder_ids`): it is the memo key as it stands.
 *
 * The clock is read before the algebra is asked (§3 time limit); a cached
 * verdict reads none. Past the limit, or after a FAIL (§7), the answer is
 * `unknown`, unposed and unrecorded; and so it is in an attempt (§4), which the
 * question ends. Under a limit the decision ends by the
 * call's deadline or by the algebra's own bound, whichever comes first. A
 * decision cut off — its time ran out — is `unknown`, recorded nowhere and
 * one taint (§1 cache scope), and marks the call expired past its deadline;
 * the next query is posed afresh. Once the algebra's own bound cut a query
 * of the call off, each later one ends within `after_cut_off_turn`
 * (options.h), so a call spends the bound once.
 *
 * With a @p turn the decision ends by the turn's length from now as well. A
 * decision the turn cut off, other than at the call's deadline, is OUT OF
 * TIME: `unknown`, recorded nowhere, no taint and no cut-off message kept;
 * @p turn says so, and whether the algebra's own bound ended it.
 *
 * @param decision `linear` for a query holding no arithmetic beyond LINEAR
 * (§1): the owner decides it by its decision for LINEAR content where it
 * declares one, else by its closed decision.
 * @param turn in: the turn's length; out: whether it ran out of time
 */
template <NodeType node>
answer ask(tref q, closed_decision decision = closed_decision::plain,
	ask_turn* turn = nullptr);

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
