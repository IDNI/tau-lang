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
	c.what = detail::call.what;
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
/// counter is arithmetic, not a cache, and `taint()` is its only writer.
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

inline call_scope::call_scope(std::chrono::steady_clock::duration limit, asked_for what)
	: saved(std::exchange(detail::call, {}))
{
	detail::call.what = what;
	using clock = std::chrono::steady_clock;
	const clock::time_point now = clock::now();
	// `now + limit` would overflow past the clock's range.
	const clock::time_point own = limit >= clock::time_point::max() - now
		? clock::time_point::max()
		: now + std::max(limit, clock::duration::zero());
	detail::call.deadline = std::min(own, saved.deadline);
	// ASK handles a fresh question locally. It cannot replace a required
	// answer the caller was already missing when the reduction began.
	detail::call.cut_off = time_budget_exhausted();
	detail::call.stopped = !detail::call.cut_off.empty();
}

inline call_scope::~call_scope() { detail::call = std::move(saved); }

template <NodeType node>
bool call_should_stop() {
	using clock = std::chrono::steady_clock;
	if (detail::call.failed || limits_due() || detail::call.stopped) {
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

inline bool block_result::fits() const {
	if (!detail::call.expand_depth) return !nested && cases == expand_case_max;
	const size_t used = detail::call.expand_cases;
	return nested && used <= expand_case_max && cases <= expand_case_max - used;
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
#ifndef TAU_CACHE
	if constexpr (table_traits<node, T>::gated) return nullptr;
#endif
	if constexpr (table_traits<node, T>::taint_aware) {
		static map_t m; // each side registers its own map
		return &m;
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
	if constexpr (table_traits<node, T>::taint_aware) {
		const auto* row = m->shared.find(key);
		return row ? &row->value : nullptr;
	} else {
		auto it = m->find(key);
		return it == m->end() ? nullptr : &it->second;
	}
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
	if (auto* m = table_ptr<node, T>()) {
		if constexpr (table_traits<node, T>::taint_aware)
			m->shared.keep(key, block_result{value, expand_case_max, false});
		else m->insert_or_assign(key, std::move(value));
	}
}

template <NodeType node, table T, typename Compute>
	requires (table_traits<node, T>::gated)
typename table_traits<node, T>::value_t
memoised(const typename table_traits<node, T>::key_t& key, Compute&& compute,
	asked_for what)
{
	DBG(assert(detail::key_is_nonnull(key));)
	auto* m = table_ptr<node, T>();
	if (!m) return compute();                    // no table: plain computation
	if constexpr (table_traits<node, T>::taint_aware) {
		const bool nested = detail::call.expand_depth != 0;
		auto& used = detail::call.expand_cases;
		if (const auto* row = m->find(what, key)) {
			if (nested) used += row->cases;
			return row->value;
		}
		const size_t start = used;
		const size_t before = taint_count<node>();
		const auto at_entry = asked_for::departures();
		auto value = compute();
		// A decided closed re-wrap can go over budget without taint.
		if (taint_count<node>() == before && (!nested || used <= expand_case_max))
			m->keep(what, at_entry, key, block_result{value,
				nested ? used - start : expand_case_max, nested});
		return value;
	} else {
		if (auto it = m->find(key); it != m->end()) return it->second;
		const auto before = asked_for::departures();
		auto value = compute();
		if (asked_for::departures() == before) m->insert_or_assign(key, value);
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
	const asked_for::form_scope form;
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
