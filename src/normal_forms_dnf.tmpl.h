// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// normal_forms_dnf.tmpl.h - DNF/CNF core: reduce_paths, bf_reduced_dnf, reduce
// Split from normal_forms.tmpl.h for readability.
//
// The loops over the paths work on vectors of int, so they build no tree
// nodes and the polls of the tree store never reach them; they call
// poll_limits (global_limits.h) themselves, once per path compared.
//
// Path-vector encoding, shared by reduce_paths, join_paths,
// clause_to_vector, collect_paths, build_reduced_formula and
// dnf_cnf_to_reduced: a clause is a std::vector<int_t> indexed by the
// position of its BDD variable in `vars`, with
//     1  = the variable occurs positively,
//    -1  = negated,
//     2  = irrelevant (eliminated / don't-care).
// An EMPTY path denotes the constant clause (T in DNF, F in CNF); an EMPTY
// paths-VECTOR denotes the constant formula (F in DNF, T in CNF).
// dnf_cnf_to_reduced's {paths, vars} result flips both readings when
// `is_cnf` is set. `reduce` special-cases both empties on exit.

#ifndef __IDNI__TAU__NORMAL_FORMS_DNF_TMPL_H__
#define __IDNI__TAU__NORMAL_FORMS_DNF_TMPL_H__

#include <algorithm>
#include <bit>
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <utility>

#include "global_limits.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "normal_forms"

namespace idni::tau_lang {


// Merges the assignment `i` into `paths` by resolution, comparing the first
// `p` positions: a path that differs from `i` in exactly one decided
// position (and in no irrelevant one) is resolved on that position, which
// becomes 2, and the merged clause is reduced again recursively. `surface`
// is true when `i` is not yet in `paths`; a nested call empties the merged
// path instead, and the caller erases empty paths. If a merged clause
// becomes all-irrelevant, `paths` is cleared (the constant clause). Returns
// true when some merge happened, false when `i` must be added as a new path.
inline bool reduce_paths(std::vector<int_t>& i,
	std::vector<std::vector<int_t>>& paths, size_t p, bool surface = true)
{
	for (size_t j = 0; j < paths.size(); ++j) {
		poll_limits();
		if (paths[j].empty()) continue;
		// Get Hamming distance between i and path and position of last difference
		// while different irrelevant variables make assignments incompatible
		int_t dist = 0;
		size_t pos = 0;
		for (size_t k = 0; k < p; ++k) {
			if (i[k] == paths[j][k]) continue;
			else if (dist == 2) break;
			else if (i[k] == 2 || paths[j][k] == 2) { dist = 2; break; }
			else dist += 1, pos = k;
		}
		if (dist == 1) {
			// Remove i from paths if recursion depth is greater 0
			if(!surface) {
				paths[j] = {};
				// Resolve variable
				i[pos] = 2;
				if(std::ranges::all_of(i, [](const auto el) {return el == 2;}))
					return paths = {}, true;
				// Continue with resulting assignment
				reduce_paths(i, paths, p, false);
			} else {
				// Resolve variable
				paths[j][pos] = 2;
				if(std::ranges::all_of(paths[j], [](const auto el) {return el == 2;}))
					return paths = {}, true;
				// Continue with resulting assignment
				reduce_paths(paths[j], paths, p, false);
			}
			return true;
		}
	}
	return false;
}

// The paths of a DNF (or CNF) as collect_paths gathers them, each one added
// with the resolution of reduce_paths: a new path is resolved with the first
// path, in order, that equals it except for the sign of one decided
// position, and the resolvent is resolved again with the first such path,
// until none is left. reduce_paths finds that path by comparing it with
// every path (quadratic in the number of paths, which made the reduce of a
// large distributed DNF the whole cost of a decision); here a hash of each
// path, kept up to date as positions become irrelevant, finds the
// candidates of each decided position directly. The paths, their order
// and every resolution are the ones reduce_paths gives.
//
// Positions hold 1 (positive), -1 (negated) or 2 (irrelevant), as
// clause_to_vector writes them; after a path with another value, the paths
// are reduced by reduce_paths itself. A path that is resolved away is left
// empty in place (the order of the others is kept) and dropped by take().
class resolving_paths {
public:
	enum class added { kept, resolved, constant };

	// Adds @p i as reduce_paths followed by collect_paths' bookkeeping
	// does: kept as a new path, resolved into the paths, or the paths
	// became the constant clause (every position irrelevant), after
	// which there are no paths and nothing more may be added.
	added add(std::vector<int_t> i) {
		poll_limits();
		// Another value would break the lookup of a sign flip (a 0 is
		// its own flip), so from then on the paths are reduced by the
		// scan of reduce_paths, which takes any value. The paths found
		// until then are the ones reduce_paths gives as well.
		if (!by_scan_ && !std::ranges::all_of(i, [](int_t v) {
			return v == 1 || v == -1 || v == 2; }))
		{
			std::erase_if(paths_, [](const auto& v) {
				return v.empty(); });
			by_hash_.clear(), hashes_.clear();
			by_scan_ = true;
		}
		if (by_scan_) {
			if (!reduce_paths(i, paths_, i.size())) {
				paths_.push_back(std::move(i));
				return added::kept;
			}
			std::erase_if(paths_, [](const auto& v) {
				return v.empty(); });
			return paths_.empty() ? added::constant
				: added::resolved;
		}
		const uint64_t h = hash_of(i);
		auto hit = first_resolvent(i, h);
		if (!hit) {
			paths_.push_back(std::move(i));
			hashes_.push_back(h);
			index(paths_.size() - 1);
			return added::kept;
		}
		// the found path takes the resolvent, then resolves on
		size_t m = hit->first;
		if (make_irrelevant(m, hit->second)) return added::constant;
		while ((hit = first_resolvent(paths_[m], hashes_[m]))) {
			unindex(hit->first);
			paths_[hit->first].clear();
			if (make_irrelevant(m, hit->second))
				return added::constant;
		}
		return added::resolved;
	}

	// The paths in order, without the ones resolved away.
	std::vector<std::vector<int_t>> take() {
		std::erase_if(paths_, [](const auto& v) { return v.empty(); });
		by_hash_.clear(), hashes_.clear();
		return std::move(paths_);
	}

private:
	static uint64_t position_hash(size_t k, int_t v) {
		// splitmix64 of the position and its value
		uint64_t x = (static_cast<uint64_t>(k) << 2)
			^ static_cast<uint64_t>(v + 1);
		x += 0x9e3779b97f4a7c15ULL;
		x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
		x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
		return x ^ (x >> 31);
	}
	static uint64_t hash_of(const std::vector<int_t>& v) {
		uint64_t h = 0;
		for (size_t k = 0; k < v.size(); ++k) h += position_hash(k, v[k]);
		return h;
	}
	void index(size_t j) { by_hash_[hashes_[j]].push_back(j); }
	void unindex(size_t j) {
		auto it = by_hash_.find(hashes_[j]);
		DBG(assert(it != by_hash_.end());)
		if (it == by_hash_.end()) return;
		std::erase(it->second, j);
		if (it->second.empty()) by_hash_.erase(it);
	}
	// Makes position @p pos of path @p m irrelevant; true when the path
	// then is the constant clause, and the paths are gone.
	bool make_irrelevant(size_t m, size_t pos) {
		unindex(m);
		hashes_[m] += position_hash(pos, 2)
			- position_hash(pos, paths_[m][pos]);
		paths_[m][pos] = 2;
		if (std::ranges::all_of(paths_[m],
			[](int_t v) { return v == 2; }))
		{
			paths_.clear(), hashes_.clear(), by_hash_.clear();
			return true;
		}
		index(m);
		return false;
	}
	// The first path (lowest index) that equals @p i except for the sign
	// of one decided position, and that position: the path and position
	// reduce_paths resolves @p i with.
	std::optional<std::pair<size_t, size_t>> first_resolvent(
		const std::vector<int_t>& i, uint64_t h) const
	{
		std::optional<std::pair<size_t, size_t>> best;
		for (size_t k = 0; k < i.size(); ++k) {
			if (i[k] == 2) continue;
			const uint64_t hk = h - position_hash(k, i[k])
				+ position_hash(k, -i[k]);
			auto it = by_hash_.find(hk);
			if (it == by_hash_.end()) continue;
			for (size_t j : it->second) {
				if (best && j >= best->first) continue;
				const auto& c = paths_[j];
				if (c.size() != i.size() || c[k] != -i[k]) continue;
				bool same = true;
				for (size_t q = 0; q < i.size() && same; ++q)
					if (q != k && c[q] != i[q]) same = false;
				if (same) best.emplace(j, k);
			}
		}
		return best;
	}

	std::vector<std::vector<int_t>> paths_;
	std::vector<uint64_t> hashes_;
	std::unordered_map<uint64_t, std::vector<size_t>> by_hash_;
	bool by_scan_ = false;
};

// Joins the paths of a normal form: a path subsumed by another (the same decided
// literals plus further ones) is erased, and two paths differing in one decided
// literal, one subsuming the rest of the other, are resolved on it. The walk goes over
// the paths in order, and for each over the other paths in order.
//
// For many paths only the pairs that it acts on are walked.
//
// The walk acts on a pair of paths only when the decided positions of one
// (the general path) are decided in the other (the specific one) and the two
// differ in at most one of them. So all literals of the general path but at
// most one are literals of the specific one: of any m + 1 of them, m are.
//
// The pairs are found before the walk. A path with five literals or more is
// indexed under each four of five of its literals (its anchors), a path with
// two to four literals under each but one of them, and the paths with at
// most one literal are kept apart; then the general paths of a path are
// among the paths kept apart and those indexed under up to four of its
// literals. The anchors are rare literals, one from each of the rarest
// classes of literals that hold in the same paths, so that few paths share
// an index entry. In the walk, a path only loses literals. A path that loses
// one keeps its general paths (a general path decides no position the path
// lost, and so compares with it as before), and its new specific paths hold
// one of its two rarest literals (either literal of its one position when
// that is all it has; every path when it has none): they are found among the
// paths that held that literal at the start. A pair that no longer acts is
// dropped when it is read. A pair is kept once, from its specific path (from
// the later path when both decide the same positions), and the pairs of a
// path are dropped once the walk is past it.
//
// The paths that act with path i are visited in order, and after path i changes
// those that act with it after the current one: the walk over all pairs, without
// the pairs that it would leave as they are.
//
// Many equal, nested or dense short paths act in many pairs, more than the
// walk visits. So the walk keeps at most max_pairs pairs (pairs_per_path per
// path) and checks at most max_checks candidates (an eighth of all pairs).
// At either bound it goes on from the pair it is at with every later path, so the
// result is the same. The memory stays linear in the number of paths, and
// the work before a bound is at most a fixed share of comparing every pair.
class acting_pairs_paths {
public:
	// The pairs kept per path and the share of all pairs checked, at most.
	static constexpr size_t pairs_per_path = 16, checks_share = 8;

	// Whether the pairs of @p paths are worth an index: there are 64 paths or
	// more, and the lookups in it are fewer than an eighth of all pairs.
	static bool applies(const std::vector<std::vector<int_t>>& paths) {
		const size_t n = paths.size(), len = n ? paths[0].size() : 0;
		if (n < 64 || 2 * len + 1 >= (size_t{1} << 16)) return false;
		// the index lookups of each path, at most C(s, 1..4)
		size_t lookups = 0;
		for (const auto& path : paths) {
			poll_limits();
			size_t s = 0;
			for (int_t v : path) if (v != 2) ++s;
			lookups += s + s * (s - 1) / 2 + s * (s - 1) * (s - 2) / 6
				+ s * (s - 1) * (s - 2) * (s - 3) / 24;
		}
		return lookups < n * n / 8;
	}

	// The paths have one length, and their decided positions hold 1 or one other
	// value, as clause_to_vector writes them (1 and -1). @p max_pairs and
	// @p max_checks override the bounds (see above); with no check allowed every
	// pair is compared from the start.
	explicit acting_pairs_paths(std::vector<std::vector<int_t>>& paths,
		std::optional<size_t> max_pairs = {},
		std::optional<size_t> max_checks = {})
		: paths_(paths), n_(paths.size()),
		len_(n_ ? paths[0].size() : 0), words_((len_ + 63) / 64),
		max_pairs_(max_pairs.value_or(pairs_per_path * n_)),
		max_checks_(max_checks.value_or(n_ * n_ / checks_share)),
		decided_(n_ * words_, 0), positive_(n_ * words_, 0),
		alive_(n_, 1), over_(max_checks_ == 0)
	{
		if (!over_) listed_.resize(2 * len_), rank_.resize(2 * len_),
			pairs_.resize(n_);
		for (size_t i = 0; i < n_; ++i) {
			poll_limits();
			for (size_t k = 0; k < len_; ++k) {
				if (paths_[i][k] == 2) continue;
				const uint64_t bit = uint64_t{1} << (k % 64);
				decided_[i * words_ + k / 64] |= bit;
				if (paths_[i][k] == 1)
					positive_[i * words_ + k / 64] |= bit;
				if (!over_) listed_[literal(i, k)].push_back(i);
			}
		}
		if (over_) return;
		std::vector<size_t> order(2 * len_);
		for (size_t l = 0; l < order.size(); ++l) order[l] = l;
		std::ranges::sort(order, [&](size_t a, size_t b) {
			return listed_[a].size() != listed_[b].size()
				? listed_[a].size() < listed_[b].size() : a < b; });
		for (size_t r = 0; r < order.size(); ++r) rank_[order[r]] = r;
		find_general_paths();
	}

	void join() {
		for (cur_ = 0; cur_ < n_; ++cur_) {
			const size_t i = cur_;
			poll_limits();
			if (!alive_[i]) continue;
			if (!over_) acting(i, npos);
			size_t from = 0, listed = 0;
			while (alive_[i]) {
				const size_t j = over_ ? next_acting(i, from)
					: listed < acting_.size() ? acting_[listed++] : n_;
				if (j == n_) break;
				from = j + 1;
				poll_limits();
				// only i and j change on the way, so a pair can have
				// ceased to act
				const comparison cmp = compare(i, j);
				if (!cmp.acts()) continue;
				if (cmp.dist == 0) alive_[cmp.only_i ? i : j] = 0;
				else if (cmp.only_i) {
					make_irrelevant(i, cmp.pos);
					if (!over_) acting(i, j), listed = 0;
				} else {
					make_irrelevant(j, cmp.pos);
					if (!cmp.only_j) alive_[i] = 0;
				}
			}
			if (over_) drop_pairs();
			else release(pairs_[i]);
		}
		compact();
	}

	// Whether every pair is compared, from the start or from a bound on.
	bool gave_way() const { return over_; }

private:
	static constexpr size_t npos = static_cast<size_t>(-1);

	// What the walk asks of two paths: the decided
	// positions where they differ (dist, 2 standing for more) and
	// the last of them, and whether a position is decided in the first
	// path alone (only_i) or in the second alone (only_j).
	struct comparison {
		int dist = 0;
		size_t pos = 0;
		bool only_i = false, only_j = false;
		bool acts() const { return dist <= 1 && !(only_i && only_j); }
	};
	comparison compare(size_t i, size_t j) const {
		comparison c;
		const uint64_t* di = &decided_[i * words_];
		const uint64_t* dj = &decided_[j * words_];
		const uint64_t* pi = &positive_[i * words_];
		const uint64_t* pj = &positive_[j * words_];
		for (size_t w = 0; w < words_; ++w) {
			const uint64_t d = di[w] & dj[w] & (pi[w] ^ pj[w]);
			if (d) {
				if ((d & (d - 1)) || c.dist) {
					c.dist = 2;
					return c;
				}
				c.dist = 1;
				c.pos = 64 * w
					+ static_cast<size_t>(std::countr_zero(d));
			}
			c.only_i |= (di[w] & ~dj[w]) != 0;
			c.only_j |= (dj[w] & ~di[w]) != 0;
		}
		return c;
	}
	bool acts(size_t i, size_t j) const { return compare(i, j).acts(); }
	size_t literal(size_t i, size_t k) const {
		return 2 * k + (paths_[i][k] == 1 ? 1 : 0);
	}
	bool holds(size_t i, size_t lit) const {
		const int_t v = paths_[i][lit / 2];
		return v != 2 && (v == 1) == (lit % 2 == 1);
	}
	// The literals of path i, rarest first.
	std::vector<size_t> rarest_literals(size_t i) const {
		std::vector<size_t> lits;
		for (size_t k = 0; k < len_; ++k)
			if (paths_[i][k] != 2) lits.push_back(literal(i, k));
		std::ranges::sort(lits, [&](size_t a, size_t b) {
			return rank_[a] < rank_[b]; });
		return lits;
	}
	// The index key of up to four literals.
	static uint64_t key_of(const size_t* lits, size_t size) {
		uint64_t k = 0;
		for (size_t a = 0; a < size; ++a)
			k = (k << 16) | static_cast<uint64_t>(lits[a] + 1);
		return k;
	}
	// Counts @p count candidates checked; false at the bound.
	bool check(size_t count) {
		checks_ += count;
		if (checks_ > max_checks_) over_ = true;
		return !over_;
	}
	// Keeps the pair for each of the two paths the walk is not past.
	void add_pair(size_t i, size_t j) {
		if (i >= cur_) pairs_[i].push_back(j), ++kept_;
		if (j >= cur_) pairs_[j].push_back(i), ++kept_;
		if (kept_ > 2 * max_pairs_) over_ = true;
	}
	void release(std::vector<size_t>& p) {
		kept_ -= p.size();
		std::vector<size_t>().swap(p);
	}
	void drop_pairs() {
		std::vector<std::vector<size_t>>().swap(pairs_);
		std::vector<std::vector<size_t>>().swap(listed_);
	}
	// The pairs of each path with its general paths (see above).
	void find_general_paths() {
		// a literal's class: a hash of the paths it holds in
		std::vector<uint64_t> lit_class(2 * len_, 0);
		for (size_t lit = 0; lit < 2 * len_; ++lit)
			for (size_t i : listed_[lit]) {
				poll_limits();
				uint64_t x = i + 0x9e3779b97f4a7c15ULL;
				x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
				x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
				lit_class[lit] += x ^ (x >> 31);
			}
		std::unordered_map<uint64_t, std::vector<size_t>> indexed;
		std::vector<size_t> shorts;
		std::vector<char> anchor(2 * len_, 0);
		for (size_t i = 0; i < n_; ++i) {
			poll_limits();
			// the rarest literals, one of each class first
			std::vector<size_t> lits, rest;
			std::vector<uint64_t> classes;
			for (size_t lit : rarest_literals(i)) {
				if (std::ranges::find(classes, lit_class[lit])
					!= classes.end()) rest.push_back(lit);
				else {
					classes.push_back(lit_class[lit]);
					lits.push_back(lit);
				}
			}
			lits.insert(lits.end(), rest.begin(), rest.end());
			if (lits.size() <= 1) {
				shorts.push_back(i);
				continue;
			}
			const size_t m = std::min<size_t>(lits.size() - 1, 4);
			lits.resize(m + 1);
			std::ranges::sort(lits);
			for (size_t skip = 0; skip <= m; ++skip) {
				size_t k[4], size = 0;
				for (size_t a = 0; a <= m; ++a)
					if (a != skip) k[size++] = lits[a];
				indexed[key_of(k, size)].push_back(i);
			}
			for (size_t lit : lits) anchor[lit] = 1;
		}
		// the candidates of path j, each once
		std::vector<size_t> found, seen(n_, npos);
		for (size_t j = 0; j < n_; ++j) {
			poll_limits();
			found.clear();
			auto add_from = [&](const std::vector<size_t>& from) {
				if (!check(from.size())) return;
				for (size_t g : from)
					if (seen[g] != j)
						seen[g] = j, found.push_back(g);
			};
			add_from(shorts);
			std::vector<size_t> l;
			for (size_t k = 0; k < len_; ++k)
				if (paths_[j][k] != 2 && anchor[literal(j, k)])
					l.push_back(literal(j, k));
			size_t k[4];
			auto find = [&](size_t size) {
				if (over_) return;
				if (auto it = indexed.find(key_of(k, size));
					it != indexed.end()) add_from(it->second);
			};
			// the keys of one to four of its literals
			for (size_t a = 0; a < l.size(); ++a) {
				k[0] = l[a], find(1);
				for (size_t b = a + 1; b < l.size(); ++b) {
					k[1] = l[b], find(2);
					for (size_t c = b + 1; c < l.size(); ++c) {
						k[2] = l[c], find(3);
						for (size_t d = c + 1; d < l.size(); ++d)
							k[3] = l[d], find(4);
					}
				}
			}
			for (size_t g : found) {
				poll_limits();
				if (over_) return;
				if (g == j) continue;
				const comparison cmp = compare(g, j);
				// the pair is kept where g is the general path,
				// and with the same decided positions where it
				// is the earlier one
				if (cmp.acts() && !cmp.only_i
					&& (cmp.only_j || g < j)) add_pair(g, j);
			}
			if (over_) return;
		}
	}
	// The new specific paths of path i, which lost a literal (see above).
	void find_specific_paths(size_t i) {
		const std::vector<size_t> lits = rarest_literals(i);
		std::vector<size_t> from;
		if (lits.size() >= 2) from = { lits[0], lits[1] };
		else if (lits.size() == 1)
			from = { lits[0] & ~size_t{1}, lits[0] | 1 };
		else {
			if (!check(n_)) return;
			for (size_t j = 0; j < n_ && !over_; ++j) {
				poll_limits();
				if (j != i && alive_[j]) add_pair(i, j);
			}
			return;
		}
		for (size_t lit : from) {
			auto& list = listed_[lit];
			if (!check(list.size())) return;
			size_t w = 0;
			for (size_t j : list) {
				poll_limits();
				if (!alive_[j] || !holds(j, lit)) continue;
				list[w++] = j;
				if (j != i && acts(i, j)) add_pair(i, j);
			}
			list.resize(w);
		}
	}
	void make_irrelevant(size_t i, size_t pos) {
		paths_[i][pos] = 2;
		const uint64_t keep = ~(uint64_t{1} << (pos % 64));
		decided_[i * words_ + pos / 64] &= keep;
		positive_[i * words_ + pos / 64] &= keep;
		if (!over_) find_specific_paths(i);
	}
	// The first path from @p from on that path i acts with, n_ for none.
	size_t next_acting(size_t i, size_t from) const {
		for (; from < n_; ++from) {
			poll_limits();
			if (from != i && alive_[from] && acts(i, from)) break;
		}
		return from;
	}
	// The paths after @p after (all when npos) that path i acts with, in
	// order.
	void acting(size_t i, size_t after) {
		auto& p = pairs_[i];
		const size_t before = p.size();
		std::ranges::sort(p);
		p.erase(std::unique(p.begin(), p.end()), p.end());
		std::erase_if(p, [&](size_t j) {
			return !alive_[j] || !acts(i, j); });
		kept_ -= before - p.size();
		acting_.clear();
		for (size_t j : p)
			if (after == npos || j > after) acting_.push_back(j);
	}
	// The paths left, in order.
	void compact() {
		size_t w = 0;
		for (size_t i = 0; i < n_; ++i)
			if (alive_[i]) {
				if (w != i) paths_[w] = std::move(paths_[i]);
				++w;
			}
		paths_.resize(w);
	}
	std::vector<std::vector<int_t>>& paths_;
	const size_t n_, len_, words_, max_pairs_, max_checks_;
	// per path: a bit for each decided position, and for each holding 1
	std::vector<uint64_t> decided_, positive_;
	std::vector<char> alive_;
	// the paths that held each literal at the start
	std::vector<std::vector<size_t>> listed_;
	// the rank of each literal, rarest first
	std::vector<size_t> rank_;
	// the paths each path may act with
	std::vector<std::vector<size_t>> pairs_;
	std::vector<size_t> acting_;
	// the path the walk is at, the pairs kept (each counted for both
	// paths), the candidates checked, and whether a bound is reached
	size_t cur_ = 0, kept_ = 0, checks_ = 0;
	bool over_ = false;
};

// Simplifies `paths` in place: a path subsumed by another (the same decided
// literals plus further ones) is erased, and two paths differing in one
// decided literal, one subsuming the rest of the other, are resolved on it.
inline void join_paths(std::vector<std::vector<int_t>>& paths) {
	if (paths.size() < 2) return;
	acting_pairs_paths(paths, {}, acting_pairs_paths::applies(paths)
		? std::nullopt : std::optional<size_t>(0)).join();
}

// ------------------------------

// A term as a diagram over its variables: a vertex asks for one of them and leads on to
// the two cofactors of the term, and a way ends in the coefficient that is left when no
// variable is, normalized. Ways that lead to one cofactor share its vertex, so a parity of
// n variables has 2n - 1 vertices, where it has 2^n ways.
template <NodeType node>
class cofactor_diagram {
	using tau = tree<node>;
public:
	// Of the term @p fm, whose operations are all Boolean. Errors come from the
	// normalization of a coefficient. With @p one_value just to ask whether it has one
	// value: this ends at the second coefficient, and a call is asked for as a variable is.
	result<void> build(tref fm, bool one_value = false) {
		one_value_ = one_value;
		fm = apply_all_xor_def<node>(fm);
		const size_t type = find_ba_type<node>(fm);
		zero_ = tau::_0(type);
		// The cofactors are values of the type of fm: the complement of 0 is its
		// 1, also while the widening of bitvectors holds folds. Left as `0'` and
		// `1'`, the two coefficients of `x'` reduced to 0. A part without a
		// variable is not rebuilt by the assignments, so its folds are made
		// first: `(1' & 1)'` is 1.
		const bool rebuild = pack_widening_active<node>();
		return pack_at_own_width<node>(type, [&] {
			return build_from(rebuild ? tau::reget(fm) : fm); });
	}

	const trefs& vars() const { return vars_; }

	// The coefficient that every way ends in, nullptr where two differ.
	tref only_coefficient() const {
		return ends_.size() == 1 ? ends_.begin()->first : nullptr; }

	// Calls @p f with the coefficient of each way that does not end in 0 and with the
	// way: for each variable 1, -1 for 0, or 2 where it is not asked. The way with 1
	// comes first.
	void each_way(const auto& f) const {
		std::vector<int_t> way(vars_.size(), 2);
		auto walk = [&](auto& self, size_t n) -> void {
			poll_limits();
			const vertex& v = vertices_[n];
			if (v.coefficient) {
				if (v.coefficient != zero_) f(v.coefficient, way);
				return;
			}
			way[v.var] = 1;
			self(self, v.high);
			way[v.var] = -1;
			self(self, v.low);
			way[v.var] = 2;
		};
		walk(walk, root_);
	}

private:
	struct vertex {
		size_t var = 0, high = 0, low = 0;
		tref coefficient = nullptr; // at an end, where nothing is asked
	};

	static bool is_var(tref n) {
		const auto& t = tau::get(n);
		return t.child_is(tau::variable) || t.child_is(tau::bf_fall)
			|| t.child_is(tau::bf_fex);
	}

	result<void> build_from(tref fm) {
		result<void> r;
		// This defines the variable order used to calculate DNF
		// It is made canonical by sorting the variables
		vars_ = tau::get(fm).select_top(is_var);
		// A call with a variable that it is no Boolean function of is a literal of
		// the coefficients.
		if (tau::get(fm).find_top(is<node, tau::bf_ref>))
			std::erase_if(vars_, [fm](tref v) {
				return tau::get(v).child_is(tau::variable)
					&& !is_boolean_in<node>(fm, tau::get(v).first()); });
		std::sort(vars_.begin(), vars_.end(), lex_var_comp<node>);
		TAU_TRY(root_, add(fm, 0));
		return r.with_value();
	}

	// The vertex of the cofactor @p fm, where the variables before @p p are decided.
	result<size_t> add(tref fm, size_t p) {
		result<size_t> r;
		poll_limits(); // cofactors that all differ are 2^n
		if (one_value_ && ends_.size() > 1) return r.with_value(size_t{0});
		const trefs in_fm = tau::get(fm).select_all(is_var);
		const subtree_set<node> left(in_fm.begin(), in_fm.end());
		while (p < vars_.size() && !left.contains(vars_[p])) ++p;
		if (auto it = made_.find({ fm, p }); it != made_.end())
			return r.with_value(it->second);
		size_t n = 0;
		if (tref x = one_value_ && p == vars_.size() ? literal_left(fm) : nullptr) {
			const size_t type = find_ba_type<node>(x);
			for (tref value : { tau::_1(type), tau::_0(type) }) {
				TAU_TRY(n, add(rewriter::replace<node>(fm, x, value), p));
			}
		} else if (p == vars_.size()) {
			TAU_TRY(const tref c, coefficient(fm));
			const auto [it, fresh] = ends_.try_emplace(c, vertices_.size());
			if (fresh) vertices_.push_back({ .coefficient = c });
			n = it->second;
		} else {
			const size_t type = find_ba_type<node>(vars_[p]);
			const tref one = rewriter::replace<node>(fm, vars_[p], tau::_1(type)),
				zero = rewriter::replace<node>(fm, vars_[p], tau::_0(type));
			TAU_TRY(n, add(one, p + 1));
			if (tau::get(one) != tau::get(zero)) {
				TAU_TRY(const size_t low, add(zero, p + 1));
				vertices_.push_back({ .var = p, .high = n, .low = low });
				n = vertices_.size() - 1;
			}
		}
		made_.emplace(std::make_pair(fm, p), n);
		return r.with_value(n);
	}

	// A call with a variable that the cofactor @p fm holds, or a variable that stands in
	// such a call, too; nullptr where none is left. One that stands in another one comes
	// after it.
	static tref literal_left(tref fm) {
		tref x = nullptr;
		for (tref n : tau::get(fm).select_top([](tref m) {
			return is_var(m) || (tau::get(m).child_is(tau::bf_ref)
				&& tau::get(m).find_top(is_child<node, tau::variable>)); }))
			if (!x || tau::get(n).find_top([x](tref m) {
				return tau::subtree_equals(m, x); })) x = n;
		return x;
	}

	// @p fm, which has no variable left, normalized. Each 0 is zero_.
	result<tref> coefficient(tref fm) const {
		result<tref> r;
		auto is_0 = [&fm] { return tau::get(fm).equals_0(); };
		if (is_0()) return r.with_value(zero_);
		TAU_TRY(fm, normalize_ba<node>(fm));
		if (is_0()) return r.with_value(zero_);
		TAU_TRY(fm, (to_dnf<node, false>(fm)));
		if (is_0()) return r.with_value(zero_);
		TAU_TRY(fm, reduce<node>(fm));
		return r.with_value(is_0() ? zero_ : fm);
	}

	bool one_value_ = false;
	tref zero_ = nullptr;
	trefs vars_;
	std::vector<vertex> vertices_;
	subtree_map<node, size_t> ends_; // the vertex of each coefficient
	std::map<std::pair<tref, size_t>, size_t, subtree_pair_less<node, size_t>> made_;
	size_t root_ = 0;
};

// A path joins literals with the inner connective, a normal form joins
// paths with its dual. A term never uses a formula builder, even for tau.
template <NodeType node, bool wff>
struct normal_form_ops {
	using tau = tree<node>;
	static tref neg(tref a) {
		return wff ? tau::build_wff_neg(a) : tau::build_bf_neg(a);
	}
	static tref meet(tref a, tref b) {
		return wff ? tau::build_wff_and(a, b) : tau::build_bf_and(a, b);
	}
	static tref join(tref a, tref b) {
		return wff ? tau::build_wff_or(a, b) : tau::build_bf_or(a, b);
	}
	static tref combine(bool conj, tref a, tref b) {
		return conj ? meet(a, b) : join(a, b);
	}
	static tref clause(const auto& path, const auto& vars, bool cnf) {
		DBG(assert(path.size() == vars.size());)
		tref out = nullptr;
		for (size_t k = 0; k < vars.size(); ++k) {
			if (path[k] == 2) continue;
			tref lit = path[k] == 1 ? vars[k] : neg(vars[k]);
			out = out ? combine(!cnf, out, lit) : lit;
		}
		return out;
	}
};

template <NodeType node>
inline tref normal_form_bound(bool wff, bool top, size_t type) {
	using tau = tree<node>;
	if (wff) return top ? tau::_T() : tau::_F();
	return top ? tau::_1(type) : tau::_0(type);
}

// Given a BF b, calculate the Boole normal form (DNF corresponding to the paths to true in the BDD) of b
// where the variable order is given by the function lex_var_comp. A term with
// a non-Boolean operation is returned unchanged.
/** @internal @copydoc bf_reduced_dnf @endinternal */
template <NodeType node>
result<tref> bf_reduced_dnf(tref fm, bool make_paths_disjoint) {
	using tau = tree<node>;
	result<tref> r;
	LOG_TRACE << "bf_reduced_dnf/fm: " << LOG_FM(fm);
	// Not static: a static [&] lambda dangles on later calls.
	auto trace = [&](tref fm) {
		LOG_TRACE << "bf_reduced_dnf/result: " << LOG_FM(fm);
		return fm;
	};
	// We do not treat terms that contain a non-Boolean operation
	if (rewriter::find_top<node>(fm, is_non_boolean_term<node>)) {
		LOG_DEBUG << "Term has a non-Boolean operation, left as is: "
			<< LOG_FM(fm);
		return r.with_value(fm);
	}
	// Function can only be applied to a BF
	DBG(assert(tau::get(fm).is(tau::bf));)
#ifdef TAU_CACHE
	using cache_t = std::map<std::pair<tref, bool>, tref,
				subtree_pair_less<node, bool>>;
	static cache_t& cache = tree<node>::template create_cache<cache_t>();
	if (auto it = cache.find(std::make_pair(fm, make_paths_disjoint));
		it != cache.end()) return r.with_value(trace(it->second));
#endif //TAU_CACHE
	cofactor_diagram<node> diagram;
	TAU_TRY_VOID(diagram.build(fm));
	LOG_DEBUG << "Boole normal form of " << LOG_FM(fm)
		<< " over the variable order " << LOG_VAL(diagram.vars());
	if (tref only = diagram.only_coefficient()) return r.with_value(trace(only));
	// Resulting DNF - make it ordered for consistency
	// Key is coefficient, value is possible variable assignments for coefficient
	subtree_map<node, resolving_paths> ways;
	diagram.each_way([&ways](tref coefficient, const std::vector<int_t>& way) {
		ways[coefficient].add(way); });
	// Convert map structure dnf back to rewrite tree
	tref reduced_dnf = nullptr;
	for (auto& [coefficient, resolved] : ways) {
		auto paths = resolved.take();
		if (!make_paths_disjoint) join_paths(paths);
		for (const auto& path : paths) {
			tref part = normal_form_ops<node, false>::clause(path, diagram.vars(), false);
			if (!tau::get(coefficient)[0].is(tau::bf_t))
				part = tau::build_bf_and(coefficient, part);
			reduced_dnf = reduced_dnf ? tau::build_bf_or(reduced_dnf, part) : part;
		}
	}
#ifdef TAU_CACHE
	cache.emplace(std::make_pair(fm, make_paths_disjoint), reduced_dnf);
#endif //TAU_CACHE
	return r.with_value(trace(reduced_dnf));
}

// The value of the term @p fm where it is one whatever its variables and its calls are,
// nullptr where it is not. No normal form is written for it. A term with a non-Boolean
// operation is returned unchanged.
template <NodeType node>
result<tref> bf_only_value(tref fm) {
	result<tref> r;
	if (rewriter::find_top<node>(fm, is_non_boolean_term<node>))
		return r.with_value(fm);
#ifdef TAU_CACHE
	// The value and whether there is one. The trees of an entry are marked when the
	// store is cleaned, so a term without one has itself there and never nullptr.
	using cache_t = subtree_unordered_map<node, std::pair<tref, bool>>;
	static cache_t& cache = tree<node>::template create_cache<cache_t>();
	if (auto it = cache.find(fm); it != cache.end())
		return r.with_value(it->second.second ? it->second.first : nullptr);
#endif //TAU_CACHE
	cofactor_diagram<node> diagram;
	TAU_TRY_VOID(diagram.build(fm, true));
	const tref value = diagram.only_coefficient();
#ifdef TAU_CACHE
	cache.emplace(fm, std::make_pair(value ? value : fm, value != nullptr));
#endif //TAU_CACHE
	return r.with_value(value);
}

/** @internal @copydoc bf_reduce_canonical::operator() @endinternal */
template <NodeType node>
result<tref> bf_reduce_canonical<node>::operator() (tref fm) const {
	using tau = tree<node>;
	result<tref> r;
	const auto& t = tau::get(fm);
	subtree_map<node, tref> changes = {};
	for (tref bf : t.select_top(is<node, tau::bf>)) {
		if (tau::get(bf).child_is(tau::bf_ref)) {
			// Reduce the matched bf's own ref arguments, not the
			// input's grandchild, which only coincides with the ref
			// when the input is the bf itself.
			for (tref arg : tau::get(bf)[0]
					.select_top(is<node, tau::bf>)) {
				TAU_TRY(tref dnf, bf_reduced_dnf<node>(arg));
				if (tau::get(dnf) != tau::get(arg))
					changes.emplace(arg, dnf);
			}
		}
		TAU_TRY(tref dnf, bf_reduced_dnf<node>(bf));
		if (tau::get(dnf) != tau::get(bf)) changes[bf] = dnf;
	}
	tref x = changes.empty()? fm : rewriter::replace<node>(fm, changes);
	LOG_DEBUG << "Every term of " << LOG_FM(fm) << " in reduced DNF: "
		<< LOG_FM(x);
	return r.with_value(x);
}

// The path vector of one DNF (or CNF) clause over the variable positions
// `var_pos`, and whether the clause is decided: constantly F in DNF / T in
// CNF (a constant literal, or a variable together with its negation), in
// which case the vector is incomplete. An internal_error when a negated
// literal is missing from `var_pos`.
template <NodeType node>
result<std::pair<std::vector<int_t>, bool>> clause_to_vector(tref clause,
	const auto& var_pos, const bool wff, const bool is_cnf)
{
	using tau = tree<node>;
	result<std::pair<std::vector<int_t>, bool>> r;
	std::vector<int_t> i(var_pos.size());
	for (size_t k = 0; k < var_pos.size(); ++k) i[k] = 2;
	bool clause_is_decided = false;
	auto var_assigner = [&](tref n) {
		if (clause_is_decided) return false;
		const auto& t = tau::get(n);
		if (!is_cnf && t.is(wff ? tau::wff_f : tau::bf_f)) {
			clause_is_decided = true;
			return false;
		}
		if (is_cnf && t.is(wff ? tau::wff_t : tau::bf_t)) {
			clause_is_decided = true;
			return false;
		}
		if (t.is(wff ? tau::wff_neg : tau::bf_neg)) {
			const auto& v = t[0];
			// Check if v is a T/F or 1/0
			if (v.equals_T() || v.equals_1()) {
				if (!is_cnf) clause_is_decided = true;
				return false;
			} else if (v.equals_F() || v.equals_0()) {
				if (is_cnf) clause_is_decided = true;
				return false;
			}
			auto it = var_pos.find(v.get());
			// Every literal of the clause was collected into var_pos
			// by the caller; a miss is an upstream bug. Without the
			// assertion (release) `i[it->second]` would read through
			// end(), so the clause is refused instead.
			DBG(assert(it != var_pos.end());)
			if (it == var_pos.end()) {
				r.error(code::internal_error,
					"get_assignment: negated literal missing "
					"from the clause's variable positions",
					{{label::value, truncate_for_message(
						TAU_TO_STR(clause))}});
				return false;
			}
			if (i[it->second] == 1) {
				// clause is false for DNF, true for CNF
				clause_is_decided = true;
				return false;
			}
			i[it->second] = -1;
			return false;
		}
		if (auto it = var_pos.find(n); it != var_pos.end()) {
			if (i[it->second] == -1) {
				// clause is false for DNF, true for CNF
				clause_is_decided = true;
				return false;
			}
			i[it->second] = 1;
			return false;
		}
		else return true;
	};
	pre_order<node>(clause).visit_unique(var_assigner);
	if (r.has_error()) return r;
	return r.with_value(std::make_pair(std::move(i), clause_is_decided));
}

// The path vectors of the clauses of `new_fm` over `vars`, decided clauses
// skipped. `decided` is set false as soon as one clause is not decided. With
// `all_reductions` each path is merged by reduce_paths as it is added. An
// empty result with `decided` false means a constant clause (T in DNF, F in
// CNF) absorbed the formula; errors come from clause_to_vector.
template <NodeType node>
result<std::vector<std::vector<int_t>>> collect_paths(tref new_fm, bool wff,
	const auto& vars, bool& decided, bool is_cnf, bool all_reductions)
{
	using tau = tree<node>;
	result<std::vector<std::vector<int_t>>> r;
	std::vector<std::vector<int_t>> paths;
	resolving_paths resolved;
	// unordered_tau_map<int_t, BAs...> var_pos;
	subtree_map<node, size_t> var_pos;
	for (size_t k = 0; k < vars.size(); ++k)
		var_pos.emplace(vars[k], k);
	for (tref clause : get_leaves<node>(new_fm, is_cnf
					? (wff ? tau::wff_and : tau::bf_and)
					: (wff ? tau::wff_or  : tau::bf_or))) {
		TAU_TRY(auto cv,
			clause_to_vector<node>(clause, var_pos, wff, is_cnf));
		auto [i, clause_is_decided] = std::move(cv);
		if (clause_is_decided) continue;
		// There is at least one satisfiable clause
		decided = false;
		if (std::ranges::all_of(i, [](const auto el) {return el == 2;}))
			return r.with_value(std::vector<std::vector<int_t>>{});
		if (all_reductions) {
			// reduce_paths on each added path, without its scan
			if (resolved.add(std::move(i))
				== resolving_paths::added::constant)
				return r.with_value(
					std::vector<std::vector<int_t>>{});
		} else paths.emplace_back(std::move(i));
	}
	if (all_reductions) return r.with_value(resolved.take());
	return r.with_value(std::move(paths));
}

// Rebuilds a wff (or a bf of type `type_id` when !wff) from `paths` over
// `vars` in DNF (CNF when is_cnf), with `!(a = b)` turned back into `a != b`;
// an empty `paths` gives the constant formula (F in DNF, T in CNF).
template <NodeType node>
tref build_reduced_formula(const auto& paths, const auto& vars, bool is_cnf,
	bool wff, size_t type_id)
{
	if (paths.empty()) return normal_form_bound<node>(wff, is_cnf, type_id);
	const tref unit = normal_form_bound<node>(wff, !is_cnf, type_id);
	auto build = [&]<bool formula>() {
		using ops = normal_form_ops<node, formula>;
		tref out = nullptr;
		for (const auto& path : paths) {
			if (path.empty()) continue;
			tref part = ops::clause(path, vars, is_cnf);
			if (!part) part = unit;
			out = out ? ops::combine(is_cnf, out, part) : part;
		}
		return out ? out : unit;
	};
	return not_equal_to_unequal<node>(wff ? build.template operator()<true>()
		: build.template operator()<false>());
}

/** @internal @copydoc sometimes_as_negated_always @endinternal */
template <NodeType node>
result<tref> sometimes_as_negated_always(tref n) {
	using tau = tree<node>;
	result<tref> r;
	if (!is_child<node>(n, tau::wff_sometimes)) return r.with_value(n);
	TAU_TRY(tref simp, syntactic_formula_simplification<node>(
		tau::build_wff_neg(tau::trim2(n))));
	return r.with_value(tau::build_wff_neg(tau::build_wff_always(simp)));
}

// The signed literals read by reduce, also for a single temporal unit.
template <NodeType node>
result<tref> reduction_literals(tref fm) {
	result<tref> r;
	auto smt_replace = [&](tref n) -> tref {
		auto d = sometimes_as_negated_always<node>(n);
		if (!d.has_value()) {
			r.merge(std::move(d));
			return nullptr;
		}
		return d.value();
	};
	// Substitute all sometimes by !always! and push inner equality in
	fm = pre_order<node>(push_negation_in<node>(fm)).apply_unique(smt_replace);
	if (r.has_error()) return r;
	// Pull negation out of equality
	return r.with_value(order_atoms_to_literals<node>(
		unequal_to_not_equal<node>(fm)));
}

//TODO: decide if to treat xor in bf case
// The reduced path representation of a DNF (CNF when is_cnf) formula or
// term: its BDD variables and the joined, resolved paths over them, in the
// encoding described at the top of this file. For a wff, negations are
// pushed in, `sometimes φ` becomes `!always !φ`, and disequalities and order
// atoms become literals first. Errors come from the simplification of a
// `sometimes` body or from collect_paths.
template<NodeType node>
result<std::pair<std::vector<std::vector<int_t>>, trefs>>
dnf_cnf_to_reduced(tref fm, bool is_cnf) {
	using tau = tree<node>;
	result<std::pair<std::vector<std::vector<int_t>>, trefs>> r;
	LOG_TRACE << "dnf_cnf_to_reduced/fm: " << LOG_FM(fm);
	bool is_wff = !tau::get(fm).is_term();
	if (is_wff) {
		TAU_TRY(fm, reduction_literals<node>(fm));
	} else fm = apply_all_xor_def<node>(push_negation_in<node, false>(fm));
	trefs vars = is_wff ? tau::get(fm).select_top(is_wff_bdd_var<node>)
			 : tau::get(fm).select_top(is_bf_bdd_var<node>);
	if (vars.empty()) {
		const bool top = tau::get(fm).equals_T() || tau::get(fm).equals_1();
		std::vector<std::vector<int_t>> paths;
		if (top != is_cnf) paths.emplace_back();
		return r.with_value(std::make_pair(std::move(paths), std::move(vars)));
	}
	bool decided = true;
	TAU_TRY(auto paths, collect_paths<node>(fm, is_wff, vars, decided,
					is_cnf, true));
	join_paths(paths);
	if (paths.empty() && !decided) paths.emplace_back();
	LOG_TRACE << "dnf_cnf_to_reduced/paths: " << LOG_VAL(paths);
	return r.with_value(std::make_pair(std::move(paths), std::move(vars)));
}

// Assume that fm is in DNF (or CNF -> set is_cnf to true)
/** @internal @copydoc reduce @endinternal */
template<NodeType node, bool is_cnf>
result<tref> reduce(tref fm) {
	using tau = tree<node>;
	result<tref> r;
	bool is_wff = !tau::get(fm).is_term();
	size_t type_id = is_wff ? 0 : find_ba_type<node>(fm);
#ifdef TAU_CACHE
	using cache_t = subtree_unordered_map<node, tref>;
	static cache_t& cache = tree<node>::template create_cache<cache_t>();
	if (auto it = cache.find(fm); it != end(cache))
		return r.with_value(it->second);
#endif // TAU_CACHE
	LOG_TRACE << "reduce/fm: " << LOG_FM(fm);
	tref res;
	const char* trace = "reduce/res: ";
	if (!is_wff && tau::get(fm).find_top(is_non_boolean_term<node>)) {
		res = syntactic_path_simplification<node>(fm);
	} else {
		TAU_TRY(auto reduced, dnf_cnf_to_reduced<node>(fm, is_cnf));
		const auto& [paths, vars] = reduced;
		if (paths.empty() || (paths.size() == 1 && paths[0].empty()))
			res = normal_form_bound<node>(is_wff,
				paths.empty() ? is_cnf : !is_cnf, type_id);
		else {
			res = build_reduced_formula<node>(paths, vars, is_cnf, is_wff, type_id);
			res = is_wff ? push_negation_in<node>(res)
				: push_negation_in<node, false>(res);
			trace = "reduce/reduced_fm: ";
		}
	}
	LOG_TRACE << trace << LOG_FM(res);
#ifdef TAU_CACHE
	res = cache.emplace(fm, res).first->second;
#endif // TAU_CACHE
	return r.with_value(res);
}

// A later conjunction can still delay an always part. Group incomplete
// clauses by that part, in order of first appearance, and reduce only
// what stands beside it. A producer can decline before any reduce runs.
template <NodeType node>
std::optional<result<tref>> reduce_always_groups(const auto& feed) {
	using tau = tree<node>;
	result<tref> r;
	// Each always part, T for the clauses without one, and the disjunction
	// of what its clauses hold beside it.
	std::vector<std::pair<tref, tref>> groups;
	subtree_map<node, size_t> group_of;
	auto add = [&](tref clause) {
		tref always_part = tau::_T();
		tref rest = tau::_T();
		for (tref conj : get_cnf_wff_clauses<node>(clause)) {
			if (has_temp_var<node>(conj)
				&& !is_child<node>(conj, tau::wff_sometimes))
					always_part = tau::build_wff_and(
						always_part, conj);
			else rest = tau::build_wff_and(rest, conj);
		}
		const auto [it, fresh] = group_of.emplace(
			always_part, groups.size());
		if (fresh) groups.emplace_back(always_part, rest);
		else {
			tref& rests = groups[it->second].second;
			rests = tau::build_wff_or(rests, rest);
		}
	};
	if (!feed(add)) return std::nullopt;
	tref res = tau::_F();
	for (const auto& [always_part, rests] : groups) {
		TAU_TRY(tref reduced, reduce<node>(rests));
		for (tref clause : get_dnf_wff_clauses<node>(reduced))
			res = tau::build_wff_or(res,
				tau::build_wff_and(always_part, clause));
	}
	LOG_TRACE << "reduce_beside_always_parts/res: " << LOG_FM(res);
	return r.with_value(res);
}

template <NodeType node>
result<tref> reduce_beside_always_parts(tref fm) {
	LOG_TRACE << "reduce_beside_always_parts/fm: " << LOG_FM(fm);
	auto grouped = reduce_always_groups<node>([&](const auto& add) {
		for (tref c : get_dnf_wff_clauses<node>(fm)) add(c);
		return true;
	});
	return std::move(*grouped);
}

// The number of elements the sorted (by subtree_less) lists v1 and v2
// share.
template<NodeType node>
int_t get_ordered_overlap(const trefs& v1, const trefs& v2) {
	using tau = tree<node>;
	int_t i = 0;
	size_t j = 0, k = 0;
	while (j < v1.size() && k < v2.size()) {
		// Check match
		if (tau::get(v1[j]) == tau::get(v2[k])) ++i, ++j, ++k;
		else if (tau::subtree_less(v1[j], v2[k])) ++j;
		else ++k;
	}
	return i;
}

// The two operands are already in normal form. Offer products in the
// order of distribution, stopping when the reader declines one.
template <NodeType node, bool cnf, bool wff>
bool each_normal_product(tref a, tref b, const auto& emit) {
	using tau = tree<node>;
	constexpr auto branch = wff ? (cnf ? tau::wff_and : tau::wff_or)
		: (cnf ? tau::bf_and : tau::bf_or);
	const auto left = get_leaves<node>(a, branch);
	const auto right = get_leaves<node>(b, branch);
	for (tref l : left) for (tref r : right)
		if (!emit(normal_form_ops<node, wff>::combine(!cnf, l, r))) return false;
	return true;
}

// The DNF of `a && b` (cnf: the CNF of `a || b`; `&` and `|` for bf) for
// two normal forms of the same kind, by distributing every clause of a over
// every clause of b.
template <NodeType node, bool cnf>
tref distribute_normal_forms(tref a, tref b) {
	using tau = tree<node>;
	auto product = [=]<bool wff>() {
		using ops = normal_form_ops<node, wff>;
		const size_t type = wff ? 0 : find_ba_type<node>(a);
		tref res = normal_form_bound<node>(wff, cnf, type);
		each_normal_product<node, cnf, wff>(a, b, [&](tref c) {
			res = ops::combine(cnf, res, c);
			return true;
		});
		return res;
	};
	const bool wff = tau::get(a).is(tau::wff);
	DBG(assert(tau::get(b).is(wff ? tau::wff : tau::bf));)
	DBG(assert(wff || tau::get(a).is(tau::bf));)
	return wff ? product.template operator()<true>()
		: product.template operator()<false>();
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__NORMAL_FORMS_DNF_TMPL_H__
