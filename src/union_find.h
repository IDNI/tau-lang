// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file union_find.h
 * @brief Union-find (disjoint-set) data structures for Tau formula terms.
 *
 * Provides `union_find`, `union_find_by_less`, `scoped_less`, and
 * `scoped_union_find` — supporting equality propagation and scope-aware
 * disjoint-set operations used by the simplification passes — and
 * `index_groups` and `linked_side_by_side` for the numbers 0 to n-1.
 */

#ifndef __IDNI__TAU__UNION_FIND_H__
#define __IDNI__TAU__UNION_FIND_H__

#include <algorithm>
#include <array>
#include <cstddef>
#include <deque>
#include <functional>
#include <map>
#include <numeric>
#include <optional>
#include <set>
#include <utility>
#include <vector>

namespace idni::tau_lang {

/// The numbers 0 to n-1 in groups, at first each one alone.
struct index_groups {
	std::vector<size_t> up;

	explicit index_groups(size_t n = 0) : up(n) {
		std::iota(up.begin(), up.end(), size_t{ 0 });
	}
	/// The number that stands for the group of @p i.
	size_t root(size_t i) {
		while (up[i] != i) i = up[i] = up[up[i]];
		return i;
	}
	/// Joins the groups of @p i and @p j under the root of @p j.
	void join(size_t i, size_t j) { up[root(i)] = root(j); }
	/// Joins @p i with the first number that came with @p key, which the map
	/// @p first remembers.
	void join_by(auto& first, const auto& key, size_t i) {
		const auto [it, fresh] = first.try_emplace(key, i);
		if (!fresh) join(i, it->second);
	}
	/// The group of each number, the groups counted in the order of their first members.
	std::vector<size_t> numbers() {
		std::vector<size_t> out(up.size()), number(up.size(), up.size());
		size_t count = 0;
		for (size_t i = 0; i < up.size(); ++i) {
			size_t& g = number[root(i)];
			if (g == up.size()) g = count++;
			out[i] = g;
		}
		return out;
	}
	/// @p members, one for each number, in these groups (numbers).
	template <typename T>
	std::vector<std::vector<T>> split(const std::vector<T>& members) {
		std::vector<std::vector<T>> out;
		const std::vector<size_t> of = numbers();
		for (size_t i = 0; i < of.size(); ++i) {
			if (of[i] == out.size()) out.emplace_back();
			out[of[i]].push_back(members[i]);
		}
		return out;
	}
};

/// The numbers 0 to n-1 in an order in which linked ones come soon after one another, those
/// of a lower @p rank before all others. @p links has each link at both its ends. The next
/// number is the one that leaves the fewest with a link to a later one, of these one that is
/// linked to an earlier one, then the one with the fewest links to later ones, then the
/// lowest.
inline std::vector<size_t> linked_side_by_side(const std::vector<std::set<size_t>>& links,
	const std::vector<size_t>& rank)
{
	const size_t n = links.size();
	std::vector<size_t> open, out; // open: how many links lead to later numbers
	for (const auto& x : links) open.push_back(x.size());
	std::vector<bool> placed(n);
	for (size_t waiting = 0; out.size() < n; ) {
		std::optional<std::array<size_t, 5>> best;
		for (size_t i = 0; i < n; ++i) {
			if (placed[i]) continue;
			size_t left = waiting + (open[i] > 0);
			for (size_t j : links[i]) left -= placed[j] && open[j] == 1;
			const std::array<size_t, 5> key{
				rank[i], left, open[i] == links[i].size(), open[i], i };
			if (!best || key < *best) best = key;
		}
		const size_t i = best->back();
		waiting = (*best)[1];
		placed[i] = true;
		for (size_t j : links[i]) --open[j];
		out.push_back(i);
	}
	return out;
}

/**
 * @brief Base disjoint-set: an element -> parent map with path
 * compression. Provides insert/root/connected only; the merge policy
 * lives in the derived structures.
 * @tparam data_t Element type.
 * @tparam less_t Ordering for the underlying map.
 */
template <typename data_t, class less_t = std::less<data_t>>

struct union_find : public std::map<data_t, data_t, less_t> {
	/**
	 * @brief Insert @p x if not already present and return it.
	 *
	 * Unlike `std::map::insert`, always returns the element (existing or new).
	 * @param x Element to insert.
	 * @return @p x.
	 */
	data_t insert(data_t x) {
		if (this->find(x) != this->end()) return x;
		this->emplace(x, x);
		return x;
	}

	/**
	 * @brief Find the root of the set containing @p x, inserting @p x if absent.
	 *
	 * Walks the parent chain in a loop, then points every element of it at
	 * the root (path compression).
	 * @param x Element to find root for.
	 * @return Root representative of @p x's set.
	 */
	data_t root(data_t x) {
		auto it = this->find(x);
		if (it == this->end()) return insert(x), x;
		// The root is the entry that is its own parent. The map's order
		// decides it, not data_t's ==: a merge of two roots that neither
		// orders before the other stores one in the entry of the other.
		auto top = it;
		for (auto p = this->find(top->second); p != top;
			p = this->find(top->second))
			top = p;
		const data_t r = top->second;
		for (auto p = it; p != top; ) {
			auto next = this->find(p->second);
			p->second = r;
			p = next;
		}
		return r;
	}

	/**
	 * @brief Return `true` if @p x and @p y belong to the same set.
	 * @param x First element.
	 * @param y Second element.
	 */
	bool connected(data_t x, data_t y) {
		return root(x) == root(y);
	}
};


/**
 * @brief Disjoint-set whose merge keeps the `less_t`-smaller root as the
 * representative of the merged set.
 * @tparam data_t Element type.
 * @tparam less_t Comparator deciding which root survives a merge.
 */
template <typename data_t, class less_t = std::less<data_t>>
struct union_find_by_less : public union_find<data_t, less_t> {

	/**
	 * @brief Union the sets containing @p x and @p y, choosing the lesser root.
	 * @param x First element.
	 * @param y Second element.
	 * @return Root of the merged set (the lesser of the two roots per
	 * `less_t`; @p y's root when neither is less).
	 */
	data_t merge(data_t x, data_t y) {
		static const less_t comp;
		auto root_x = this->root(x), root_y = this->root(y);
		if (root_x == root_y) return root_x;
		// Union by less: the less_t-smaller root becomes the parent
		if (comp(root_x, root_y)) {
			this->operator[](root_y) = root_x;
			return root_x;
		} else if (comp(root_y, root_x)) {
			this->operator[](root_x) = root_y;
			return root_y;
		}
		this->operator[](root_x) = root_y;
		return root_y;
	}
};

/**
 * @brief Comparator for scope-tagged elements: order by scope first, then by `less_t`.
 * @tparam data_t Element type.
 * @tparam less_t Secondary comparator.
 */
template<typename data_t, class less_t = std::less<data_t>>
struct scoped_less {
	using scope = size_t;
	using element = std::pair<scope, data_t>;

	/** @brief Compare @p a and @p b lexicographically (scope first, then data). */
	bool operator()(const element& a, const element& b) const {
			static const less_t comp;
			if (a.first < b.first) return true;
			if (a.first > b.first) return false;
			// same scope
			return (comp(a.second, b.second));
	}
};

/**
 * @brief Scope-aware union-find supporting nested scopes.
 *
 * `insert` finds an element in the innermost active scope that holds it and
 * otherwise registers it in the global scope, visible from every scope.
 * `push` registers it in the innermost active scope, which shadows any
 * outer registration until that scope is closed.
 * @tparam data_t Element type.
 * @tparam less_t Comparator for choosing the root on merge.
 */
template<typename data_t, class less_t = std::less<data_t>>
struct scoped_union_find {
	using scope = size_t;
	using element = std::pair<scope, data_t>;

	/**
	 * @brief Error payload declared for an unbalanced `close`; currently
	 * never produced — `close()` always returns `std::nullopt`.
	 */
	struct scope_error {
		data_t element;
	};

	/// The disjoint sets over (scope, element) pairs.
	union_find_by_less<std::pair<size_t, data_t>, scoped_less<data_t, less_t>> uf;
	/// Id of the most recently opened scope; never decreases, so a closed
	/// scope's id is never reused.
	scope current = 0;
	/// Ids of the active scopes, outermost first.
	std::deque<size_t> scopes;
	/// Id of the global scope.
	scope global = 0;
	/// The elements registered in each active scope, in the order of
	/// registration. A list per scope lets a caller that wants only the
	/// innermost scope read it without scanning every element of `uf`,
	/// those of closed scopes included. A closed scope's list is dropped:
	/// its id is never reused, so nothing asks for it again.
	std::map<scope, std::vector<data_t>> members;
	/// How many changes were noted so far, and for each active scope the
	/// number of the last one that can be seen from it.
	size_t noted = 0;
	std::map<scope, size_t> changes;

	/** @brief Construct with a single global scope active. */
	scoped_union_find() {
		scopes.push_back(current);
	}

	/** @brief Open a new nested scope. */
	void open() {
		current++;
		scopes.push_back(current);
	}

	/**
	 * @brief Close the current scope; closing the global scope is a
	 * silent no-op.
	 * @return Always `std::nullopt`; no `scope_error` is reported on an
	 * unbalanced close.
	 */
	std::optional<scope_error> close() {
		if (scopes.size() == 1) {
			// The silent tolerance here is LOAD-BEARING, not a
			// bug -- e.g. get_nso_rr on a lone
			// rec_relation drives a resolver that closes at the
			// global scope (an assert here SIGABRTs that path).
			// Callers treat close() at global scope as a no-op;
			// scope_error remains for a future strict mode.
			return std::nullopt;
		}
		members.erase(scopes.back());
		changes.erase(scopes.back());
		scopes.pop_back();
		return std::nullopt;
	}

	/**
	 * @brief The elements registered in the innermost active scope.
	 * @return The same elements `uf` holds under that scope, each once.
	 */
	const std::vector<data_t>& innermost_members() {
		static const std::vector<data_t> none;
		auto it = members.find(scopes.back());
		return it == members.end() ? none : it->second;
	}

	/// @brief Note a change that is seen from scope @p s.
	void note_change(scope s) { changes[s] = ++noted; }

	/**
	 * @brief The number of the last change that the active scopes see.
	 *
	 * What only a closed scope held is not among them. Two equal numbers with
	 * the same innermost scope mean that nothing was learned in between.
	 */
	size_t last_change() const {
		size_t last = 0;
		for (const auto& [_, n] : changes) last = std::max(last, n);
		return last;
	}

	/** @brief Return the root of the scoped element @p e. */
	element root(const element& e) {
		return uf.root(e);
	}

	/**
	 * @brief Register @p data in scope @p s unless `uf` holds it there
	 * already, keeping `members` in step with `uf`.
	 */
	element add(scope s, const data_t& data) {
		element e{s, data};
		if (uf.find(e) == uf.end()) {
			uf.emplace(e, e);
			members[s].push_back(data);
			note_change(s);
		}
		return e;
	}

	/**
	 * @brief Look up @p data in enclosing scopes; insert into global scope if absent.
	 * @param data Element to find or insert.
	 * @return Scoped element for @p data.
	 */
	element insert(const data_t& data) {
		for(auto it = scopes.rbegin(); it != scopes.rend(); ++it)
			if (auto eit = uf.find(element{*it, data}); eit != uf.end())
				return eit->first;
		return add(global, data);
	}

	/**
	 * @brief Insert @p data into the innermost active scope.
	 * @param data Element to push.
	 * @return Scoped element for @p data.
	 */
	element push(const data_t& data) {
		return add(scopes.back(), data);
	}

	/**
	 * @brief Merge the sets containing @p d1 and @p d2, each resolved as by
	 * `insert`.
	 * @param d1 First element.
	 * @param d2 Second element.
	 * @return Root of the merged set.
	 */
	element merge(const data_t& d1, const data_t& d2) {
		auto e1 = insert(d1);
		auto e2 = insert(d2);
		return uf.merge(e1, e2);
	}

	/**
	 * @brief Return the scope level at which @p data was registered,
	 * registering it in the global scope when absent.
	 * @param data Element to query.
	 * @return Scope index of the innermost active scope holding @p data, or
	 * the global scope.
	 */
	scope scope_of(const data_t& data) {
		for(auto it = scopes.rbegin(); it != scopes.rend(); ++it)
			if (auto eit = uf.find(element{*it, data}); eit != uf.end())
				return eit->first.first;
		return add(global, data).first; // global scope
	}

	/**
	 * @brief Return `true` if @p data is present in any active scope.
	 * @param data Element to check.
	 */
	bool contains(const data_t& data) {
		for(auto it = scopes.rbegin(); it != scopes.rend(); ++it)
			if (uf.contains(element{*it, data}))
				return true;
		return false;
	}
};

} // idni::tau_lang

#endif // __IDNI__TAU__UNION_FIND_H__
