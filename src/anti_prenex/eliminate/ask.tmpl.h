// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file ask.tmpl.h
 * @brief Template implementations for ask.h. Included by ask.h.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__ELIMINATE__ASK_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__ELIMINATE__ASK_TMPL_H__
#include "ask.h"

#include <optional>

namespace idni::tau_lang::anti_prenexing {

namespace ask_detail {

/// A type of the one algebra owning every type of @p q — its variables' and
/// its atoms' — or `0`, which no algebra owns, when there is no such one.
template <NodeType node>
ba_type_id owning_type(tref q) {
	using tau = tree<node>;
	ba_type_id type = 0;
	std::optional<size_t> owner;
	bool single = true;
	// `type` is the last type seen: a run of one type asks the pack once.
	auto visit = [&](tref m) {
		const tau& t = tau::get(m);
		const ba_type_id bt = t.is(tau::variable) ? t.get_ba_type()
			: is_atomic_fm<node>(m) ? find_ba_type<node>(m) : 0;
		if (bt == 0 || bt == type) return true;
		const std::optional<size_t> o = pack_owner_index<node>(bt);
		if (type != 0 && o != owner) return single = false;
		type = bt;
		owner = o;
		return true;
	};
	pre_order<node>(q).search_unique(visit);
	return single && owner ? type : 0;
}

} // namespace ask_detail

template <NodeType node>
answer ask(tref k, closed_decision decision, ask_turn* turn) {
	DBG(assert(get_free_vars<node>(k).empty());)
	// A procedure can decline a question another one answers.
	const auto key = std::pair{ k, decision };
	if (const answer* a = find<node, table::solver_memo>(key)) return *a;
	// A CHECK POINT (§3), after the lookup so that a cached verdict reads no
	// clock: past the limit, or after a FAIL, the query is never posed and
	// nothing is recorded.
	if (call_should_stop<node>()) return answer::unknown;
	// The scope keeps a cut-off from the boundary of the unit of work and
	// from every later question, and drops its report.
	const std::optional<question_bound> b = ask_bound(turn
		? std::optional(turn->length) : std::nullopt);
	time_budget_handled scope(b ? std::optional(b->per_question)
		: std::nullopt);
	// The scope dates its deadline from its own, later clock read.
	if (b) shared_deadline() = b->deadline;
	// The owner's decision reads no type of its own, so any type of the
	// owner names it; `0` names none, which is `unknown`.
	auto decided = pack_decide_closed<node>(
		ask_detail::owning_type<node>(k), k, decision);
	// A cut-off is no verdict on `k`: another route, or a call with more
	// time, may still decide it.
	if (scope.ran_out()) {
		// Past the deadline the check point marks the call expired and is
		// the one taint. The message is read before the scope drops it.
		if (call_should_stop<node>()) return answer::unknown;
		if (turn) {
			turn->out_of_time = true;
			turn->own_bound = scope.own_bound();
			if (turn->own_bound) turn->message = time_budget_exhausted();
		} else {
			taint<node>();
			note_cut_off(time_budget_exhausted());
		}
		return answer::unknown;
	}
	// A decision that gave up, or a query it could not read, is `unknown`.
	// A failure with a cause (a refusal, a translation error) is one the
	// algebra cannot read either: no verdict, and no cut-off. `ask` has no
	// report to carry it: the route that decides the query in its stead,
	// or the normalizer's own decision of what is left, reports it.
	if (decided.has_error()) {
		LOG_DEBUG << "anti-prenexing: the closed decision failed: "
			<< decided.report();
		taint<node>();  // no enclosing block may remember a failed step
		return answer::unknown;
	}
	const std::optional<bool> r = std::move(decided)
		.value_or(std::nullopt);
	const answer a = !r ? answer::unknown
		: *r ? answer::sat : answer::unsat;
	store<node, table::solver_memo>(key, a);
	return a;
}

template <NodeType node>
closing ask_closings(tref all, tref ex) {
	const answer a = ask<node>(all);
	if (a == answer::sat) return closing::valid;
	const answer e = ask<node>(ex);
	if (e == answer::unsat) return closing::unsat;
	return a == answer::unknown || e == answer::unknown ? closing::unknown
		: closing::neither;
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__ELIMINATE__ASK_TMPL_H__
