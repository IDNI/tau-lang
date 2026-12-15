// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// bounded_cache — std::map with a configurable max-size bound.
//
// Used for the string-keyed synthesis cache of `call_ltlsynt_game`
// (ltl_aba_synthesis.tmpl.h), in runtime-bound mode with the bound
// `cache_bound` below, and, with the same bound, for the verdict memos of
// is_tau_formula_sat and transform_to_execution (satisfiability.tmpl.h),
// keyed on a start time, which a running specification's updates keep
// adding. The other tref-keyed caches made with `create_cache` (e.g. in
// src/normal_forms.tmpl.h) use a plain `std::map`, unbounded apart from the
// tree GC pruning their stale keys and values.
//
// It can replace `std::map<K, V, Cmp>` at a site following the
// convention:
//
//     using cache_t = std::map<K, V, Cmp>;
//     static cache_t& cache = tree<node>::template create_cache<cache_t>();
//
// Why this exists
// ---------------
// The parser tree library's GC pass prunes entries whose tref keys or
// values were collected, but in a long-running process the entries that
// survive every GC accumulate without limit, and a string-keyed cache gets
// no pruning at all. Memory grows with the number of distinct formulas
// seen.
//
// `bounded_cache<K, V, Cmp, Max>` adds a hard upper bound: when an
// insert would push size past the bound, the oldest entry (by FIFO insert
// order) is evicted first.  The eviction queue is a `std::list<iterator>`
// with an index from each entry to its place in it: an insert costs
// O(log n), as in std::map, plus O(1) for the queue, and an eviction or an
// erase takes its entry out of the queue in O(1).
//
// FIFO rather than LRU: the bookkeeping is cheaper (no list splice on
// every `find` hit), and on the synthesis workloads hot formulas keep
// being re-inserted, so insertion order approximates access recency for
// the hot set. Splicing the queue on `find` hits would turn it into LRU.
//
// Conformance
// -----------
// Provides the subset of `std::map` the cache sites use:
//   - operator[],   find,    contains
//   - emplace, insert (the copy and move overloads)
//   - begin / end  (returning the underlying map iterators)
//   - size,    empty,   clear,    erase
//
// Iterator validity matches std::map's exactly EXCEPT that `emplace`
// / `insert` / `operator[]` erase the evicted entries, invalidating any
// iterator to them (including one obtained from `begin()`). Do not hold
// an iterator across a mutating call.
//
// GC integration
// --------------
// The parser's `bintree<T>::create_cache<cache_t>()` copies its initial
// cache, and its gc_callback rebuilds the cache from the entries whose
// `tref`s survived into a default-constructed one, which it move-assigns.
// A runtime bound given to the constructor would not survive that rebuild,
// so such a cache names it as its `Bound` template argument.

#ifndef __IDNI__TAU__BOUNDED_CACHE_H__
#define __IDNI__TAU__BOUNDED_CACHE_H__

#include <cstddef>
#include <iterator>
#include <list>
#include <map>
#include <unordered_map>
#include <utility>

namespace idni::tau_lang {

/**
 * @brief The runtime bound consulted by the string-keyed synthesis caches
 * and the verdict memos keyed on a start time (0 = unbounded).
 *
 * Read by the cache of `call_ltlsynt_game` and by the verdict memos of
 * satisfiability.tmpl.h. A cache bounded by `&cache_bound` reads the
 * current value on every insert, so `--cache-bound` / REPL `set
 * cache-bound` / `api::set_cache_bound` take effect immediately. Default
 * 4096.
 */
inline std::size_t cache_bound = 4096;

/**
 * @brief std::map with a configurable max-size bound and FIFO eviction
 * (see the file header for the rationale and the std::map subset offered).
 *
 * Two bounding modes. Default construction uses the compile-time `Max`
 * template parameter, unless `Bound` names a runtime bound. Constructing
 * with a pointer to a runtime bound switches to runtime mode: the pointee
 * is read on every insert, so a `set cache-bound N` tightens or loosens a
 * live cache. In both modes a bound of 0 means unbounded; in runtime mode
 * the FIFO queue is maintained even while the bound is 0, so a later
 * non-zero bound still knows the insertion order.
 * @tparam K Key type.
 * @tparam V Mapped type.
 * @tparam Cmp Key comparator.
 * @tparam Max Compile-time bound; 0 means unbounded -- same as std::map.
 * @tparam Bound The runtime bound a default-constructed cache reads, as
 * one constructed with it; nullptr selects compile-time mode. A cache made
 * with `create_cache` names its bound here (see GC integration above).
 */
template <typename K, typename V,
          typename Cmp = std::less<K>,
          std::size_t Max = 0, // Max == 0 means unbounded — same as std::map
          const std::size_t* Bound = nullptr>
struct bounded_cache {
	using map_t = std::map<K, V, Cmp>;
	using key_type    = K;
	using mapped_type = V;
	using value_type  = typename map_t::value_type;
	using iterator    = typename map_t::iterator;
	using const_iterator = typename map_t::const_iterator;
	using key_compare = Cmp;
	using size_type   = std::size_t;

	/// @brief Runtime mode over `Bound` when it is given, else compile-time
	/// mode: the bound is the `Max` template parameter.
	bounded_cache() = default;
	/// @brief Runtime mode: the bound is read from @p runtime_bound on
	/// every insert (see the class comment).
	/// @param runtime_bound Bound to read; must outlive the cache. A null
	/// pointer selects compile-time mode.
	explicit bounded_cache(const std::size_t* runtime_bound)
		: runtime_bound_(runtime_bound) {}

	/// @brief A copy of @p o: its entries, inserted in the order of its
	/// queue, so the copy's queue holds iterators into its own map.
	bounded_cache(const bounded_cache& o) : runtime_bound_(o.runtime_bound_) {
		if (!o.tracked()) map_ = o.map_;
		else for (const_iterator it : o.order_) emplace(*it);
	}
	bounded_cache& operator=(const bounded_cache& o) {
		if (this != &o) *this = bounded_cache(o);
		return *this;
	}
	// A moved std::map keeps its nodes, which the queue and the index
	// point to.
	bounded_cache(bounded_cache&&) noexcept = default;
	bounded_cache& operator=(bounded_cache&&) noexcept = default;

	// --- queries ----------------------------------------------------

	/// @brief True iff the cache holds no entry.
	bool empty()       const noexcept { return map_.empty(); }
	/// @brief Number of entries currently held.
	std::size_t size() const noexcept { return map_.size(); }
	/// @brief The compile-time bound `Max`.
	static constexpr std::size_t max_size() noexcept { return Max; }
	/// @brief The bound in effect: the runtime pointee, else `Max`.
	std::size_t bound() const noexcept {
		return runtime_bound_ ? *runtime_bound_ : Max;
	}

	/// @brief Lookup by key, as std::map::find.
	iterator       find(const K& k)       { return map_.find(k); }
	/// @brief Lookup by key, as std::map::find.
	const_iterator find(const K& k) const { return map_.find(k); }

	/// @brief True iff @p k is present.
	bool contains(const K& k) const { return map_.contains(k); }

	/// @brief Iterator to the first entry of the underlying map.
	iterator       begin()       { return map_.begin(); }
	/// @brief Iterator to the first entry of the underlying map.
	const_iterator begin() const { return map_.begin(); }
	/// @brief Past-the-end iterator of the underlying map.
	iterator       end()         { return map_.end(); }
	/// @brief Past-the-end iterator of the underlying map.
	const_iterator end()   const { return map_.end(); }

	// --- mutations --------------------------------------------------

	/// @brief Access or default-insert the value for @p k; an insert may
	/// evict the oldest entry.
	V& operator[](const K& k) {
		auto it = map_.find(k);
		if (it != map_.end()) return it->second;
		auto [ins, _] = map_.emplace(k, V{});
		on_insert(ins);
		return ins->second;
	}

	/// @brief Construct an entry from @p args, as std::map::emplace; a new
	/// entry may evict the oldest one.
	/// @return {iterator to the entry, `true` if it was inserted}.
	template <typename... Args>
	std::pair<iterator, bool> emplace(Args&&... args) {
		auto r = map_.emplace(std::forward<Args>(args)...);
		if (r.second) on_insert(r.first);
		return r;
	}

	/// @brief Insert a copy of @p v, as std::map::insert; a new entry may
	/// evict the oldest one.
	std::pair<iterator, bool> insert(const value_type& v) {
		auto r = map_.insert(v);
		if (r.second) on_insert(r.first);
		return r;
	}

	/// @brief Insert @p v by move, as std::map::insert; a new entry may
	/// evict the oldest one.
	std::pair<iterator, bool> insert(value_type&& v) {
		auto r = map_.insert(std::move(v));
		if (r.second) on_insert(r.first);
		return r;
	}

	/// @brief Erase the entry for @p k; returns the number erased (0 or 1).
	std::size_t erase(const K& k) {
		auto it = map_.find(k);
		if (it == map_.end()) return 0;
		erase(it);
		return 1;
	}

	/// @brief Erase the entry at @p it and return the following iterator.
	iterator erase(iterator it) {
		if (tracked()) dequeue(it);
		return map_.erase(it);
	}

	/// @brief Remove every entry (and the FIFO queue when tracked).
	void clear() {
		map_.clear();
		if (tracked()) {
			order_.clear();
			position_.clear();
		}
	}

	// --- introspection (used by tests/unit/test_bounded_cache.cpp) --

	/// @brief Number of entries evicted so far.
	std::size_t evictions() const noexcept { return evictions_; }

private:
	// Whether the FIFO queue is maintained at all: always in runtime
	// mode (the bound can become non-zero later), only for Max != 0 in
	// compile-time mode.
	bool tracked() const noexcept { return Max != 0 || runtime_bound_; }

	// Enqueue the new entry @p it and evict the oldest entries while the
	// size exceeds a non-zero bound.
	void on_insert(iterator it) {
		if (!tracked()) return; // unbounded, compile-time mode
		order_.push_back(it);
		position_.emplace(&*it, std::prev(order_.end()));
		const std::size_t b = bound();
		if (b == 0) return; // unbounded right now; keep the queue
		while (map_.size() > b && !order_.empty()) {
			iterator victim = order_.front();
			order_.pop_front();
			position_.erase(&*victim);
			map_.erase(victim);
			++evictions_;
		}
	}

	// Take the entry @p it out of the FIFO queue.
	void dequeue(iterator it) {
		if (auto p = position_.find(&*it); p != position_.end()) {
			order_.erase(p->second);
			position_.erase(p);
		}
	}

	map_t map_;

	// Iterator-stable FIFO queue.  std::map iterators are stable
	// across insert/erase (only the erased iterator is invalidated),
	// so this is sound.
	std::list<iterator> order_;

	// The place of each entry in order_, by the address of the entry,
	// which std::map keeps until the entry is erased.
	std::unordered_map<const value_type*,
		typename std::list<iterator>::iterator> position_;

	const std::size_t* runtime_bound_ = Bound;

	std::size_t evictions_ = 0;
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOUNDED_CACHE_H__
