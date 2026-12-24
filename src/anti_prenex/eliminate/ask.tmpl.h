// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file ask.tmpl.h
 * @brief Template implementations for ask.h. Included by ask.h.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__ELIMINATE__ASK_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__ELIMINATE__ASK_TMPL_H__
#include "ask.h"

#include <algorithm>
#include <chrono>
#include <optional>
#include <string>
#include <utility>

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
	// An `unknown` of the decision for LINEAR content is none of the plain
	// one, which is posed over it.
	if (const answer* a = find<node, table::solver_memo>(k);
		a && (*a != answer::unknown || decision == closed_decision::linear))
			return *a;
	// A CHECK POINT (§3), after the lookup so that a cached verdict reads no
	// clock: past the limit, or after a FAIL, the query is never posed and
	// nothing is recorded.
	if (call_should_stop<node>()) return answer::unknown;
	// Nor is it posed in an attempt, which it ends (§4).
	if (ends_attempt<node>(SIZE_MAX)) return answer::unknown;
	// Once the algebra's own bound cut a question of the call off, a later
	// one gets a short turn.
	std::optional<std::chrono::steady_clock::duration> length;
	if (turn) length = turn->length;
	if (!call_cut_off().empty()) length = std::min(
		length.value_or(after_cut_off_turn), after_cut_off_turn);
	// The scope keeps a cut-off from the boundary of the unit of work and
	// from every later question, and drops its report.
	const std::optional<question_bound> b = ask_bound(length);
	time_budget_handled scope(b ? std::optional(b->per_question)
		: std::nullopt);
	// The scope dates its deadline from its own, later clock read.
	if (b) shared_deadline() = b->deadline;
	// The owner's decision reads no type of its own, so any type of the
	// owner names it; `0` names none, which is `unknown`.
	auto r = pack_decide_closed<node>(ask_detail::owning_type<node>(k), k,
		decision);
	// A cut-off is no verdict on `k`: another route, or a call with more
	// time, may still decide it.
	if (scope.ran_out()) {
		const bool own_bound = scope.own_bound();
		// Taken, since the check point stops on a budget left standing.
		std::string message = take_time_budget_exhausted();
		// Past the deadline the check point marks the call expired and is
		// the one taint.
		if (call_should_stop<node>()) return answer::unknown;
		if (turn) {
			turn->out_of_time = true;
			turn->own_bound = own_bound;
			if (own_bound) turn->message = std::move(message);
		} else {
			taint<node>();
			note_cut_off(message);
		}
		return answer::unknown;
	}
	// Neither is an error of the algebra — a refusal, a translation it could
	// not make, a solver process that failed —, which waits for the report of
	// the unit of work.
	if (r.has_error()) {
		note_pending_failure(std::move(r));
		taint<node>();
		return answer::unknown;
	}
	// A decision that gave up, or a query it could not read, is `unknown`.
	const std::optional<bool> v = r.value();
	const answer a = !v ? answer::unknown
		: *v ? answer::sat : answer::unsat;
	// `solver_memo` is not taint-aware: every answer the algebra gives is
	// recorded, `unknown` included, and only the flush retires one (§1).
	store<node, table::solver_memo>(k, a);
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
