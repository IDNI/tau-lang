// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file ask.tmpl.h
 * @brief Template implementations for ask.h. Included by ask.h.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__ELIMINATE__ASK_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__ELIMINATE__ASK_TMPL_H__

#include <optional>

namespace idni::tau_lang::anti_prenexing {

template <NodeType node>
answer ask(tref k, ba_type_id type) {
	DBG(assert(get_free_vars<node>(k).empty());)
	if (const answer* a = find<node, table::solver_memo>(k)) return *a;
	// A CHECK POINT (§3), after the lookup so that a cached verdict reads no
	// clock: past the limit, or after a FAIL, the query is never posed and
	// nothing is recorded.
	if (call_should_stop<node>()) return answer::unknown;
	const std::optional<bool> r = pack_decide_closed<node>(type, k);
	// A decision that gave up, or a query it could not read, is `unknown`.
	const answer a = !r ? answer::unknown
		: *r ? answer::sat : answer::unsat;
	// `solver_memo` is not taint-aware: every verdict is recorded, `unknown`
	// included, and only the flush retires one (§1).
	store<node, table::solver_memo>(k, a);
	return a;
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__ELIMINATE__ASK_TMPL_H__
