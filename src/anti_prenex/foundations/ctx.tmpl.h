// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file ctx.tmpl.h
 * @brief Template implementations for ctx.h. Included by ctx.h.
 *
 * `table_ptr` below is the ONLY place in `src/anti_prenex/` that spells
 * `#ifdef TAU_CACHE`; everything else treats a null table as a miss, a no-op
 * or a plain computation.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__FOUNDATIONS__CTX_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__FOUNDATIONS__CTX_TMPL_H__
#include "ctx.h"

#include <algorithm>
#include <cassert>
#include <type_traits>
#include <utility>

namespace idni::tau_lang::anti_prenexing {

// --- ctx ------------------------------------------------------------------------

template <NodeType node>
ctx<node> ctx<node>::for_component(const block& P, bool keep_functional,
	const subtree_unordered_set<node>& arithmetic)
{
	// The six knobs are the struct's default member initialisers, which
	// read options.h HERE, when this `ctx` is constructed, so a knob changed
	// between two components applies to the second one (§1: the constants
	// are provisional and tunable).
	ctx c;
	c.P = P;
	c.keep_functional = keep_functional;
	int_t rank = 0;
	for (tref x : P) if (!arithmetic.contains(x)) c.prio[x] = ++rank;
	for (tref x : P) if (arithmetic.contains(x)) c.prio[x] = ++rank;
	return c;
}

template <NodeType node>
int_t prio_of(tref x, const ctx<node>& c) {
	const auto it = c.prio.find(x);
	DBG(assert(it != c.prio.end());)
	return it == c.prio.end() ? 0 : it->second;
}

template <NodeType node>
tref innermost(const block& vs, const ctx<node>& c) {
	DBG(assert(!vs.empty());)
	return *std::max_element(vs.begin(), vs.end(), [&c](tref a, tref b) {
		return prio_of<node>(a, c) < prio_of<node>(b, c); });
}

// --- taint ----------------------------------------------------------------------

namespace detail {

/// The one mutable home of §1 `taint_count`, per node type. Never gated: the
/// counter is arithmetic, not a cache. `taint()` and `attempt_scope` are its
/// only writers.
template <NodeType node>
size_t& taint_counter() {
	static size_t count = 0;
	return count;
}

/// Debug-only check that a key names real nodes: a bare `tref` key IS the
/// node, a `(tref, bool)` key holds one, and the cofactor tables'
/// `(tref, tref)` holds one in EACH half. A null in either half would be
/// dereferenced by `hash_lcrs_tref` in every build type.
template <typename key_t>
bool key_is_nonnull(const key_t& key) {
	if constexpr (std::is_same_v<key_t, tref>)
		return key != nullptr;
	else if constexpr (std::is_same_v<key_t, std::pair<tref, tref>>)
		return key.first != nullptr && key.second != nullptr;
	else return key.first != nullptr;
}

} // namespace detail

template <NodeType node>
size_t taint_count() { return detail::taint_counter<node>(); }

template <NodeType node>
void taint() { ++detail::taint_counter<node>(); }

// --- the call: its time limit, FAIL and the case budget --------------------------

namespace detail {

/// The running call's state.
inline call_state call;

} // namespace detail

inline call_scope::call_scope(std::chrono::steady_clock::duration limit)
	: saved(std::exchange(detail::call, {}))
{
	using clock = std::chrono::steady_clock;
	const clock::time_point now = clock::now();
	// `now + limit` would overflow past the clock's range.
	const clock::time_point own = limit >= clock::time_point::max() - now
		? clock::time_point::max()
		: now + std::max(limit, clock::duration::zero());
	detail::call.deadline = std::min(own, saved.deadline);
}

inline call_scope::~call_scope() { detail::call = std::move(saved); }

template <NodeType node>
bool call_should_stop() {
	using clock = std::chrono::steady_clock;
	check_limits();
	// A budget that ran out in the unit of work leaves the unit without an
	// answer, whatever the call computes after that.
	if (detail::call.failed || attempt_ended()
		|| !time_budget_exhausted().empty()) {
		taint<node>();
		return true;
	}
	if (detail::call.deadline == clock::time_point::max()
		|| clock::now() < detail::call.deadline) return false;
	taint<node>();
	detail::call.expired = true;
	return true;
}

inline bool time_limit_expired() { return detail::call.expired; }

inline std::optional<question_bound> ask_bound(
	std::optional<std::chrono::steady_clock::duration> turn)
{
	using clock = std::chrono::steady_clock;
	const bool limited = detail::call.deadline != clock::time_point::max();
	if (!limited && !turn) return std::nullopt;
	const clock::time_point now = clock::now();
	question_bound b{ detail::call.deadline, limited
		? detail::call.deadline - now : clock::duration::max() };
	if (const auto& outer = shared_deadline()) {
		b.deadline = std::min(b.deadline, *outer);
		b.per_question = std::min(b.deadline - now,
			shared_question_budget());
	}
	if (turn) b.per_question = std::min(b.per_question, *turn);
	return b;
}

template <NodeType node>
void fail(const failure& why) {
	taint<node>();
	if (!detail::call.failed) detail::call.why = why;
	detail::call.failed = true;
}

inline bool call_failed() { return detail::call.failed; }

inline const failure& call_failure() { return detail::call.why; }

inline void note_cut_off(const std::string& message) {
	if (detail::call.cut_off.empty()) detail::call.cut_off = message;
}

inline const std::string& call_cut_off() { return detail::call.cut_off; }

inline case_budget_scope::case_budget_scope() {
	if (detail::call.expand_depth == 0) detail::call.expand_cases = 0;
	++detail::call.expand_depth;
}

inline case_budget_scope::~case_budget_scope() { --detail::call.expand_depth; }

inline bool case_budget_scope::spend() {
	return ++detail::call.expand_cases <= expand_case_max;
}

template <NodeType node>
attempt_scope<node>::attempt_scope(size_t max)
	: taints(taint_count<node>()), cases(detail::call.expand_cases)
{
	DBG(assert(!in_attempt());)
	detail::call.attempt_left = max;
}

template <NodeType node>
attempt_scope<node>::~attempt_scope() {
	if (attempt_ended()) {
		detail::taint_counter<node>() = taints;
		detail::call.expand_cases = cases;
	}
	detail::call.attempt_left.reset();
}

inline bool in_attempt() { return detail::call.attempt_left.has_value(); }

inline bool attempt_ended() { return detail::call.attempt_left == size_t{ 0 }; }

inline size_t within_attempt(size_t budget) {
	return std::min(budget, detail::call.attempt_left.value_or(budget));
}

inline void charge_attempt(size_t cost) {
	if (in_attempt()) *detail::call.attempt_left -= within_attempt(cost);
}

template <NodeType node>
bool ends_attempt(size_t cost) {
	charge_attempt(cost);
	if (!attempt_ended()) return false;
	taint<node>();
	return true;
}

// --- the tables -------------------------------------------------------------------

template <NodeType node, table T>
typename table_traits<node, T>::map_t* table_ptr() {
	using map_t = typename table_traits<node, T>::map_t;
	// A function-local static bound to a GC-registered `create_cache`
	// instance, the idiom `get_free_vars` uses (tau_tree_extractors.tmpl.h).
	// The map OBJECT outlives every sweep — a sweep assigns a rebuilt map
	// to it — so this pointer stays good; iterators and entry references
	// do not (ctx.h, LIFETIME).
	if constexpr (table_traits<node, T>::gated) {
#ifdef TAU_CACHE
		static map_t& m = tree<node>::template create_cache<map_t>();
		return &m;
#else
		return nullptr; // the table does not exist in this build
#endif
	} else {
		static map_t& m = tree<node>::template create_cache<map_t>();
		return &m;
	}
}

// --- reads, writes, the wrapper, the flush -------------------------------------------

template <NodeType node, table T>
const typename table_traits<node, T>::value_t*
find(const typename table_traits<node, T>::key_t& key) {
	DBG(assert(detail::key_is_nonnull(key));)
	auto* m = table_ptr<node, T>();
	if (!m) return nullptr;                      // gated, TAU_CACHE off
	auto it = m->find(key);
	return it == m->end() ? nullptr : &it->second;
}

template <NodeType node, table T>
std::optional<typename table_traits<node, T>::value_t>
lookup(const typename table_traits<node, T>::key_t& key) {
	if (const auto* v = find<node, T>(key)) return *v;
	return std::nullopt;
}

template <NodeType node, table T>
	requires (!table_traits<node, T>::gated)
TAU_ANTI_PRENEX_NO_DANGLING
const typename table_traits<node, T>::value_t&
store(const typename table_traits<node, T>::key_t& key,
	typename table_traits<node, T>::value_t value)
{
	DBG(assert(detail::key_is_nonnull(key));)
	auto* m = table_ptr<node, T>();              // never null: unconditional
	return m->insert_or_assign(key, std::move(value)).first->second;
}

template <NodeType node, table T>
	requires (table_traits<node, T>::gated)
void store(const typename table_traits<node, T>::key_t& key,
	typename table_traits<node, T>::value_t value)
{
	DBG(assert(detail::key_is_nonnull(key));)
	if (auto* m = table_ptr<node, T>())
		m->insert_or_assign(key, std::move(value));
}

template <NodeType node, table T, typename Compute>
	requires (table_traits<node, T>::gated)
typename table_traits<node, T>::value_t
memoised(const typename table_traits<node, T>::key_t& key, Compute&& compute)
{
	DBG(assert(detail::key_is_nonnull(key));)
	auto* m = table_ptr<node, T>();
	if (!m) return compute();                    // no table: plain computation
	if (auto it = m->find(key); it != m->end()) return it->second;
	if constexpr (table_traits<node, T>::taint_aware) {
		// §1 cache scope, TAINT: a computation that hit a budget returns
		// its result (sound, invariant 3) and writes no entry. Transitivity
		// is free — a hit inside the computation is a hit inside every
		// enclosing one, so every wrapper up the stack sees the counter
		// move too.
		const size_t before = taint_count<node>();
		auto value = compute();
		if (taint_count<node>() == before)
			m->insert_or_assign(key, value);
		return value;
	} else {
		auto value = compute();
		m->insert_or_assign(key, value);
		return value;
	}
}

template <NodeType node, table T, typename Compute>
	requires (!table_traits<node, T>::gated)
TAU_ANTI_PRENEX_NO_DANGLING
const typename table_traits<node, T>::value_t&
memoised(const typename table_traits<node, T>::key_t& key, Compute&& compute)
{
	static_assert(!table_traits<node, T>::taint_aware,
		"a structural facet is a pure function of its node: a budget hit "
		"cannot change it, so the taint rule does not apply");
	DBG(assert(detail::key_is_nonnull(key));)
	auto* m = table_ptr<node, T>();              // never null: unconditional
	if (auto it = m->find(key); it != m->end()) return it->second;
	// `compute()` may fill the same table for this node's children; those
	// insertions leave existing entries where they are, and the iterator
	// below is taken afterwards, so nothing here can dangle (ctx.h,
	// LIFETIME).
	auto value = compute();
	return m->insert_or_assign(key, std::move(value)).first->second;
}

namespace detail {

/// One step of the flush sweep: clear table `T` if its policy says so.
template <NodeType node, table T>
void clear_if_solver_flushed() {
	if constexpr (table_traits<node, T>::solver_flushed)
		if (auto* m = table_ptr<node, T>()) m->clear();
}

} // namespace detail

template <NodeType node>
void flush_solver_dependent() {
	// Driven by the `solver_flushed` flag over `all_tables` rather than by
	// a hand-written list, so a table added later cannot be missed here.
	[]<size_t... I>(std::index_sequence<I...>) {
		(detail::clear_if_solver_flushed<node, all_tables[I]>(), ...);
	}(std::make_index_sequence<all_tables.size()>{});
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__FOUNDATIONS__CTX_TMPL_H__
