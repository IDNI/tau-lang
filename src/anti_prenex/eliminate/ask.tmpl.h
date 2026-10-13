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
answer ask(tref k) {
	DBG(assert(get_free_vars<node>(k).empty());)
	if (const answer* a = find<node, table::solver_memo>(k)) return *a;
	// A CHECK POINT (§3), after the lookup so that a cached verdict reads no
	// clock: past the limit the query is never posed and nothing is
	// recorded.
	if (time_limit_hit<node>()) return answer::unknown;
	const std::optional<bv_sat_status> r =
		bv_formula_sat_status<node>(k).value_or(std::nullopt);
	// A solver that gave up, or a query it could not translate, is `unknown`.
	const answer a = r == bv_sat_status::sat ? answer::sat
		: r == bv_sat_status::unsat ? answer::unsat : answer::unknown;
	// `solver_memo` is not taint-aware: every verdict is recorded, `unknown`
	// included, and only the flush retires one (§1).
	store<node, table::solver_memo>(k, a);
	return a;
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__ELIMINATE__ASK_TMPL_H__
