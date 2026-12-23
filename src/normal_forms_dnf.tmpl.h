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

// join_paths by a walk over the positions of each pair of paths: a path
// subsumed by another (the same decided literals plus further ones) is
// erased, and two paths differing in one decided literal, one subsuming the
// rest of the other, are resolved on it.
//
// The walk starts at path @p from_i, and for it at path @p from_j: a walk
// stopped there by acting_pairs_paths goes on as if it had run from the
// start.
inline void join_paths_by_position(std::vector<std::vector<int_t>>& paths,
	size_t from_i = 0, size_t from_j = 0)
{
	int_t j0 = static_cast<int_t>(from_j);
	for (int_t i = static_cast<int_t>(from_i); i < (int_t)paths.size();
		++i)
	{
		for (int_t j = std::exchange(j0, 0); j < (int_t)paths.size(); ++j) {
			poll_limits();
			if (i == j) continue;
			// i and j stay signed for the erase offsets below, so each
			// subscript into paths is converted once here.
			const size_t i_pos = static_cast<size_t>(i),
				j_pos = static_cast<size_t>(j);
			int_t dist = 0;
			size_t pos = 0;
			bool subset_relation_decided = false, is_i_subset_of_j = true,
				subset_check = true, equal = true;
			for (size_t k=0; k < paths[i_pos].size(); ++k) {
			if (paths[i_pos][k] == paths[j_pos][k]) continue;
			else if (dist == 2) break;
			else if (paths[i_pos][k] == 2) {
				if (!subset_relation_decided) {
					subset_relation_decided = true;
					is_i_subset_of_j = true;
					if (paths[j_pos][k] != 2)
						equal = false;
				} else {
					if (!is_i_subset_of_j) {
						subset_check = false;
						break;
					}
					if (paths[j_pos][k] != 2)
						equal = false;
				}
			}
			else if (paths[j_pos][k] == 2) {
				if (!subset_relation_decided) {
					subset_relation_decided = true;
					is_i_subset_of_j = false;
					// paths[i][k] != 2
					equal = false;
				} else {
					// paths[i][k] != 2
					equal = false;
					if (is_i_subset_of_j) {
						subset_check = false;
						break;
					}
				}
			}
			else dist += 1, pos = k;
		}
		if (subset_check && dist == 1) {
			if (is_i_subset_of_j) {
				// Resovle variable in paths
				paths[j_pos][pos] = 2;
				if (equal) {
					paths.erase(paths.begin()+i);
					--i;
					break;
				}
			} else {
				// Resolve variable in i
				paths[i_pos][pos] = 2;
			}
		} else if (subset_check && dist == 0) {
			// True subset relation between i and j
			if (is_i_subset_of_j) {
				// i -> j
				paths.erase(paths.begin()+j);
				if (i > j) --i;
				--j;
			} else {
				paths.erase(paths.begin()+i);
				if (j > i) --j;
				--i;
				break;
			}
		}
		}
	}
}

// join_paths_by_position for many paths, walking only the pairs of paths it
// acts on.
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
// The walk itself is the one of join_paths_by_position: for each path i in
// order, the paths acting with it in order, the same action on each, and,
// after path i changes, the paths acting with it after the current one.
//
// Many equal, nested or dense short paths act in many pairs, more than the
// walk visits. So the walk keeps at most max_pairs pairs (pairs_per_path per
// path) and checks at most max_checks candidates (an eighth of all pairs).
// At either bound it stops after the pair it is at and join_paths_by_position
// goes on from that pair, which it reaches with the same paths, so the
// result is the same. The memory stays linear in the number of paths, and
// the work before a bound is at most a fixed share of comparing every pair.
class acting_pairs_paths {
public:
	// The pairs kept per path and the share of all pairs checked, at most.
	static constexpr size_t pairs_per_path = 16, checks_share = 8;

	// Whether the walk over the pairs applies to @p paths: the paths have
	// one length, their decided positions hold 1 or one other value, as
	// clause_to_vector writes them (1 and -1), and the index lookups are
	// fewer than an eighth of all pairs.
	static bool applies(const std::vector<std::vector<int_t>>& paths) {
		const size_t n = paths.size(), len = n ? paths[0].size() : 0;
		if (n < 64 || 2 * len + 1 >= (size_t{1} << 16)) return false;
		std::optional<int_t> other;
		// the index lookups of each path, at most C(s, 1..4)
		size_t lookups = 0;
		for (const auto& path : paths) {
			poll_limits();
			if (path.size() != len) return false;
			size_t s = 0;
			for (int_t v : path) {
				if (v == 2) continue;
				++s;
				if (v == 1) continue;
				if (!other) other = v;
				else if (*other != v) return false;
			}
			lookups += s + s * (s - 1) / 2 + s * (s - 1) * (s - 2) / 6
				+ s * (s - 1) * (s - 2) * (s - 3) / 24;
		}
		return lookups < n * n / 8;
	}

	// @p max_pairs and @p max_checks override the bounds (see above).
	explicit acting_pairs_paths(std::vector<std::vector<int_t>>& paths,
		std::optional<size_t> max_pairs = {},
		std::optional<size_t> max_checks = {})
		: paths_(paths), n_(paths.size()),
		len_(n_ ? paths[0].size() : 0), words_((len_ + 63) / 64),
		max_pairs_(max_pairs.value_or(pairs_per_path * n_)),
		max_checks_(max_checks.value_or(n_ * n_ / checks_share)),
		decided_(n_ * words_, 0), positive_(n_ * words_, 0),
		alive_(n_, 1), listed_(2 * len_), rank_(2 * len_), pairs_(n_)
	{
		for (size_t i = 0; i < n_; ++i) {
			poll_limits();
			for (size_t k = 0; k < len_; ++k) {
				if (paths_[i][k] == 2) continue;
				const uint64_t bit = uint64_t{1} << (k % 64);
				decided_[i * words_ + k / 64] |= bit;
				if (paths_[i][k] == 1)
					positive_[i * words_ + k / 64] |= bit;
				listed_[literal(i, k)].push_back(i);
			}
		}
		std::vector<size_t> order(2 * len_);
		for (size_t l = 0; l < order.size(); ++l) order[l] = l;
		std::ranges::sort(order, [&](size_t a, size_t b) {
			return listed_[a].size() != listed_[b].size()
				? listed_[a].size() < listed_[b].size() : a < b; });
		for (size_t r = 0; r < order.size(); ++r) rank_[order[r]] = r;
		find_general_paths();
	}

	void join() {
		if (over_) {
			// no path has changed yet
			drop_pairs();
			join_paths_by_position(paths_);
			return;
		}
		for (size_t i = 0; i < n_; ++i) {
			cur_ = i;
			poll_limits();
			if (alive_[i]) {
				acting(i, npos);
				for (size_t c = 0; c < acting_.size(); ++c) {
					poll_limits();
					const size_t j = acting_[c];
					const comparison cmp = compare(i, j);
					// acting() keeps the pairs that act, and only
					// i and j change on the way; a pair that did not
					// act would be left as join_paths_by_position
					// leaves it
					if (!cmp.acts()) continue;
					bool i_gone = false;
					if (cmp.dist == 1) {
						if (!cmp.only_i) {
							make_irrelevant(j, cmp.pos);
							i_gone = !cmp.only_j;
						} else {
							make_irrelevant(i, cmp.pos);
							acting(i, j);
							c = npos;
						}
					} else if (!cmp.only_i) alive_[j] = 0;
					else i_gone = true;
					if (i_gone) alive_[i] = 0;
					if (over_) return by_position(i, j);
					if (i_gone) break;
				}
			}
			release(pairs_[i]);
		}
		compact();
	}

	// Whether join() reached a bound and gave way to
	// join_paths_by_position.
	bool gave_way() const { return over_; }

private:
	static constexpr size_t npos = static_cast<size_t>(-1);

	// The comparison of the walk of join_paths_by_position: the decided
	// positions where two paths differ (dist, 2 standing for more) and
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
		for (auto& p : pairs_) release(p);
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
		find_specific_paths(i);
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
	// Leaves the walk to join_paths_by_position after the pair of paths
	// i and j: at path i after path j when i is left, else at the path
	// after i. Both walks reach that pair with the same paths.
	void by_position(size_t i, size_t j) {
		size_t from_i = 0, from_j = 0;
		for (size_t x = 0; x < i; ++x)
			if (alive_[x]) ++from_i;
		if (alive_[i])
			for (size_t x = 0; x <= j; ++x)
				if (alive_[x]) ++from_j;
		drop_pairs();
		compact();
		join_paths_by_position(paths_, from_i, from_j);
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
	if (acting_pairs_paths::applies(paths)) acting_pairs_paths(paths).join();
	else join_paths_by_position(paths);
}

// ------------------------------

// Starting from variable at position p+1 in vars write to i which variables are irrelevant in assignment:
// every var no longer selected by `is_var` in `fm` is set to 2.
template <NodeType node>
void elim_vars_in_assignment(tref fm, const auto& vars, auto& i,
	const size_t p, const auto& is_var)
{
	using tau = tree<node>;
	// auto is_var = [](tref n){return
	// 	is_child<node>(n, tau::variable) ||
	// 		is_child<node>(n, tau::uconst_name);};
	auto cvars = tau::get(fm).select_all(is_var);
	subtree_set<node> cur_vars(
		std::make_move_iterator(cvars.begin()),
		std::make_move_iterator(cvars.end()));

	for (size_t v_iter = p + 1; v_iter < vars.size(); ++v_iter)
		if (!cur_vars.contains(vars[v_iter])) i[v_iter] = 2;
}

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "assign_and_reduce"

// Enumerates the assignments of vars[p..] in `fm` (recording 1, -1 or 2 per
// position in `i`), and at each complete assignment normalizes the remaining
// coefficient and files its path under it in `dnf` (coefficient ->
// resolving_paths), merging each path as reduce_paths does. At a complete
// assignment every position holds 1, -1 or 2, which resolving_paths looks
// up by hash instead of scanning all the paths of the coefficient. A zero
// coefficient is dropped. `is_wff` selects T/F instead of 1/0. Returns true
// once some coefficient's paths reduce to the whole space (the formula is
// that coefficient alone), which stops the enumeration; the error of
// normalize_ba, to_dnf or reduce otherwise.
template <NodeType node>
result<bool> assign_and_reduce(tref fm, const trefs& vars, std::vector<int_t>& i,
	auto& dnf, const auto& is_var, size_t p, bool is_wff)
{
	using tau = tree<node>;
	result<bool> r;
	LOG_TRACE << "assign_and_reduce/fm: " << LOG_FM(fm);
	LOG_TRACE << "assign_and_reduce/p: " << LOG_VAL(p);
	auto report = [&](bool v) -> result<bool> {
		LOG_TRACE << "assign_and_reduce/result: " << LOG_VAL(v);
		return r.with_value(v);
	};

	// Check if all variables are assigned
	if(vars.size() == p) {
		tref fm_simp = nullptr;
		if (!is_wff) {
			// Do not add to dnf if the coefficient is 0
			if (tau::get(fm).equals_0()) return report(false);
			TAU_TRY(fm_simp, normalize_ba<node>(fm));
			if (tau::get(fm_simp).equals_0()) return report(false);
			TAU_TRY(fm_simp, (to_dnf<node, false>(fm_simp)));
			if (tau::get(fm_simp).equals_0()) return report(false);
			TAU_TRY(fm_simp, reduce<node>(fm_simp));
			if (tau::get(fm_simp).equals_0()) return report(false);
		} else {
			if (tau::get(fm).equals_F()) return report(false);
			// fm is a Tau formula
			TAU_TRY(fm_simp, (to_dnf<node, false>(fm)));
			if (tau::get(fm_simp).equals_F()) return report(false);
			TAU_TRY(fm_simp, reduce<node>(fm_simp));
			if (tau::get(fm_simp).equals_F()) return report(false);
		}
		LOG_DEBUG << "Assignment " << LOG_VAL(i)
			<< " leaves the coefficient " << LOG_FM(fm_simp);
		if (std::ranges::all_of(i, [](const auto el){return el == 2;})){
			//bool t = is<node>(fm->child[0], tau::bf_t);
			dnf.emplace(fm_simp, resolving_paths());
			LOG_DEBUG << "Every variable is irrelevant: the term is the"
				" coefficient alone, enumeration stops";
			return r.with_value(true);
		}

		// p != 0 always here (the p == 0 arm returned above). The
		// path is kept as a new one, or resolved into the paths of
		// the coefficient; only the constant clause (the paths cover
		// every assignment) ends the enumeration.
		auto it = dnf.find(fm_simp);
		if (it == dnf.end()) it = dnf.emplace(fm_simp,
			resolving_paths()).first;
		return report(it->second.add(i)
			== resolving_paths::added::constant);
	}
	// variable was already eliminated
	if (i[p] == 2) {
		TAU_TRY(auto sub, assign_and_reduce<node>(fm, vars, i, dnf, is_var,
						p + 1, is_wff));
		if (sub) return report(true);
		i[p] = 0;
		return report(false);
	}
	// Substitute 1 and 0 for v and simplify
	const auto& v = vars[p];
	tref t = is_wff ? tau::_T() : tau::_1(find_ba_type<node>(v));
	tref f = is_wff ? tau::_F() : tau::_0(find_ba_type<node>(v));
	tref fm_v1 = rewriter::replace<node>(fm, v, t);
	tref fm_v0 = rewriter::replace<node>(fm, v, f);

	elim_vars_in_assignment<node>(fm_v1, vars, i, p, is_var);
	if (tau::get(fm_v1) == tau::get(fm_v0)) {
		i[p] = 2;
		TAU_TRY(auto sub, assign_and_reduce<node>(fm_v1, vars, i, dnf, is_var,
						p + 1, is_wff));
		if (sub) return report(true);
		i[p] = 0;
	} else {
		i[p] = 1;
		TAU_TRY(auto sub_v1, assign_and_reduce<node>(fm_v1, vars, i, dnf, is_var,
						p + 1, is_wff));
		if (sub_v1) return report(true);
		i[p] = 0;
		elim_vars_in_assignment<node>(fm_v0, vars, i, p, is_var);
		i[p] = -1;
		TAU_TRY(auto sub_v0, assign_and_reduce<node>(fm_v0, vars, i, dnf, is_var,
						p + 1, is_wff));
		if (sub_v0) return report(true);
		i[p] = 0;
	}
	return report(false);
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
	fm = apply_all_xor_def<node>(fm);
	// Function can only be applied to a BF
	const auto& t = tau::get(fm);
	DBG(assert(t.is(tau::bf));)
#ifdef TAU_CACHE
	using cache_t = std::map<std::pair<tref, bool>, tref,
				subtree_pair_less<node, bool>>;
	static cache_t& cache = tree<node>::template create_cache<cache_t>();
	if (auto it = cache.find(std::make_pair(fm, make_paths_disjoint));
		it != cache.end()) return r.with_value(trace(it->second));
#endif //TAU_CACHE
	// This defines the variable order used to calculate DNF
	// It is made canonical by sorting the variables
	auto is_var = [](tref n) {
		return tau::get(n).child_is(tau::variable)
			|| tau::get(n).child_is(tau::bf_fall)
			|| tau::get(n).child_is(tau::bf_fex);
	};
	auto vars = t.select_top(is_var);
	// A function applied in fm is no element: f(0) has no value at f = 0.
	// Such an application is a literal of the coefficients.
	if (second_order::has_application<node>(fm))
		std::erase_if(vars, [fm](tref v) {
			return tau::get(v).child_is(tau::variable)
				&& second_order::application_of<node>(fm,
					tau::get(v).first()); });
	std::sort(vars.begin(), vars.end(), lex_var_comp<node>);

	std::vector<int_t> i(vars.size()); // Record assignments of vars

	// Resulting DNF - make it ordered for consistency
	// Key is coefficient, value is possible variable assignments for coefficient
	subtree_map<node, resolving_paths> resolved;

	LOG_DEBUG << "Boole normal form of " << LOG_FM(fm)
		<< " over the variable order " << LOG_VAL(vars);
	// The cofactors are values of the type of fm: the complement of 0 is its
	// 1, also while the widening of bitvectors holds folds. Left as `0'` and
	// `1'`, the two coefficients of `x'` reduced to 0. A part without a
	// variable is not rebuilt by the assignments, so its folds are made
	// first: `(1' & 1)'` is 1.
	const bool rebuild = pack_widening_active<node>();
	TAU_TRY(auto assigned, pack_at_own_width<node>(find_ba_type<node>(fm),
		[&] { return assign_and_reduce<node>(
			rebuild ? tau::reget(fm) : fm, vars, i, resolved,
			is_var, 0, false); }));
	// The paths of each coefficient, without the ones resolved away
	subtree_map<node, std::vector<std::vector<int_t>>> dnf;
	for (auto& [coeff, paths] : resolved)
		dnf.emplace_hint(dnf.end(), coeff, paths.take());
	LOG_DEBUG << "Coefficients and their paths to true: " << LOG_VAL(dnf);
	if (assigned) {
		// A fully reduced formula has exactly one coefficient. Anything
		// else is an upstream bug, so the reduction fails rather than
		// returning a DNF built from a corrupt coefficient map.
		DBG(assert(dnf.size() == 1);)
		if (dnf.size() == 1) return r.with_value(trace(dnf.begin()->first));
		return r.with_error(code::internal_error,
			"bf_reduced_dnf: a reduced formula yielded "
			+ std::to_string(dnf.size())
			+ " coefficients instead of one",
			{{label::value, truncate_for_message(TAU_TO_STR(fm))}});
	}
	if (dnf.empty()) return r.with_value(trace(_0<node>(find_ba_type<node>(fm))));
	if (!make_paths_disjoint)
		for (auto& [coeff, paths] : dnf) join_paths(paths);

	// Convert map structure dnf back to rewrite tree
	tref reduced_dnf = nullptr;
	bool first = true;
	for (const auto& [coeff, paths] : dnf) {
		const auto& t = tau::get(coeff);
		bool is_one = t[0].is(tau::bf_t);
		// assign_and_reduce stops as soon as the paths of a coefficient
		// cover every assignment, so each coefficient left has a path.
		DBG(assert(!paths.empty());)
		if (paths.empty())
			return r.with_error(code::internal_error,
				"bf_reduced_dnf: a coefficient has no path left "
				"after the reduction",
				{{label::value, truncate_for_message(TAU_TO_STR(fm))}});
		for (const auto& path : paths) {
			bool first_var = true;
			tref var_path = nullptr;
			for (size_t k = 0; k < vars.size(); ++k) {
				if (path[k] == 2) continue;
				if (first_var) var_path = path[k] == 1 ? vars[k]
					: tau::build_bf_neg(vars[k]),
					first_var = false;
				else var_path = path[k] == 1
					? tau::build_bf_and(var_path, vars[k])
					: tau::build_bf_and(var_path,
						tau::build_bf_neg(vars[k]));
			}
			if (first) reduced_dnf = is_one ? var_path
				: tau::build_bf_and(coeff, var_path),
				first = false;
			else reduced_dnf = is_one
				? tau::build_bf_or(reduced_dnf, var_path)
				: tau::build_bf_or(reduced_dnf,
					tau::build_bf_and(coeff, var_path));
		}
	}
#ifdef TAU_CACHE
	cache.emplace(std::make_pair(fm, make_paths_disjoint), reduced_dnf);
	cache.emplace(std::make_pair(reduced_dnf, make_paths_disjoint),
								reduced_dnf);
#endif //TAU_CACHE
	return r.with_value(trace(reduced_dnf));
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
	using tau = tree<node>;
	if (paths.empty()) return is_cnf ? (wff ? tau::_T() : tau::_1(type_id))
					 : (wff ? tau::_F() : tau::_0(type_id));
	tref reduced_fm = is_cnf ? (wff ? tau::_F() : tau::_0(type_id))
				 : (wff ? tau::_T() : tau::_1(type_id));
	bool first = true;
	for (const auto& path : paths) {
		if (path.empty()) continue;
		bool first_var = true;
		tref var_path = is_cnf  ? (wff ? tau::_F() : tau::_0(type_id))
					: (wff ? tau::_T() : tau::_1(type_id));
		DBG(assert(path.size() == vars.size());)
	for (size_t k = 0; k < vars.size(); ++k) {
		if (path[k] == 2) continue;
		if (first_var) var_path = path[k] == 1 ? vars[k]
			: wff ? tau::build_wff_neg(vars[k])
				: tau::build_bf_neg(vars[k]), first_var = false;
		else {
			if (!is_cnf) {
				if (wff) var_path = path[k] == 1
					? tau::build_wff_and(var_path, vars[k])
					: tau::build_wff_and(var_path,
						tau::build_wff_neg(vars[k]));
				else var_path = path[k] == 1
					? tau::build_bf_and(var_path, vars[k])
					: tau::build_bf_and(var_path,
						tau::build_bf_neg(vars[k]));
			}
			else {
				if (wff) var_path = path[k] == 1
					? tau::build_wff_or(var_path, vars[k])
					: tau::build_wff_or(var_path,
						tau::build_wff_neg(vars[k]));
				else var_path = path[k] == 1
					? tau::build_bf_or(var_path, vars[k])
					: tau::build_bf_or(var_path,
						tau::build_bf_neg(vars[k]));
			}
		}
	}
	if (first) reduced_fm = var_path, first = false;
	else reduced_fm = is_cnf
		? (wff  ? tau::build_wff_and(reduced_fm, var_path)
			: tau::build_bf_and( reduced_fm, var_path))
		: (wff  ? tau::build_wff_or( reduced_fm, var_path)
			: tau::build_bf_or(  reduced_fm, var_path));
	}
	DBG(assert(reduced_fm != nullptr);)
	return not_equal_to_unequal<node>(reduced_fm);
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
	auto smt_replace = [&](tref n) -> tref {
		auto d = sometimes_as_negated_always<node>(n);
		if (!d.has_value()) {
			r.merge(std::move(d));
			return nullptr;
		}
		return d.value();
	};
	LOG_TRACE << "dnf_cnf_to_reduced/fm: " << LOG_FM(fm);
	bool is_wff = !tau::get(fm).is_term();
	if (is_wff) fm = push_negation_in<node>(fm);
	else fm = push_negation_in<node, false>(fm);
	// Pull negation out of equality
	if (is_wff) {
		// Substitute all sometimes by !always! and push inner equality in
		fm = pre_order<node>(fm).apply_unique(smt_replace);
		if (r.has_error()) return r;
		fm = unequal_to_not_equal<node>(fm);
		fm = order_atoms_to_literals<node>(fm);
	} else fm = apply_all_xor_def<node>(fm); // term case
	trefs vars = is_wff ? tau::get(fm).select_top(is_wff_bdd_var<node>)
			 : tau::get(fm).select_top(is_bf_bdd_var<node>);
	if (vars.empty()) {
		if (tau::get(fm).equals_T() || tau::get(fm).equals_1()) {
			if (is_cnf)
				return r.with_value(
					std::pair<std::vector<std::vector<int_t>>,
						trefs>{});
			std::vector<std::vector<int_t>> paths;
			paths.emplace_back();
			return r.with_value(std::make_pair(std::move(paths),
				std::move(vars)));
		} else {
			if (is_cnf) {
				std::vector<std::vector<int_t>> paths;
				paths.emplace_back();
				return r.with_value(std::make_pair(std::move(paths),
							      std::move(vars)));
			}
			return r.with_value(
				std::pair<std::vector<std::vector<int_t>>, trefs>{});
		}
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
	// Terms can only contain bf_neg, bf_and, bf_xor and bf_or
	if (!is_wff) {
		if (tau::get(fm).find_top(is_non_boolean_term<node>)) {
			tref res = syntactic_path_simplification<node>(fm);
			LOG_TRACE << "reduce/res: " << LOG_FM(res);
			// Cache this branch too, like every other exit: bv and
			// tau-constant terms would otherwise be re-simplified on
			// every call.
#ifdef TAU_CACHE
			return r.with_value(cache.emplace(fm, res).first->second);
#endif // TAU_CACHE
			return r.with_value(res);
		}
	}
	TAU_TRY(auto reduced, dnf_cnf_to_reduced<node>(fm, is_cnf));
	auto [paths, vars] = std::move(reduced);
	if (paths.empty()) {
		auto res = is_cnf ? (is_wff ? tau::_T() : tau::_1(type_id))
				  : (is_wff ? tau::_F() : tau::_0(type_id));
		LOG_TRACE << "reduce/res: " << LOG_FM(res);
#ifdef TAU_CACHE
		return r.with_value(cache.emplace(fm, res).first->second);
#endif // TAU_CACHE
		return r.with_value(res);
	}
	if (paths.size() == 1 && paths[0].empty()) {
		auto res = is_cnf ? (is_wff ? tau::_F() : tau::_0(type_id))
				  : (is_wff ? tau::_T() : tau::_1(type_id));
		LOG_TRACE << "reduce/res: " << LOG_FM(res);
#ifdef TAU_CACHE
		return r.with_value(cache.emplace(fm, res).first->second);
#endif // TAU_CACHE
		return r.with_value(res);
	}
	auto reduced_fm = build_reduced_formula<node>(paths, vars, is_cnf, is_wff, type_id);
	if (is_wff) reduced_fm = push_negation_in<node>(reduced_fm);
	else reduced_fm = push_negation_in<node, false>(reduced_fm);
	LOG_TRACE << "reduce/reduced_fm: " << LOG_FM(reduced_fm);
#ifdef TAU_CACHE
	return r.with_value(cache.emplace(fm, reduced_fm).first->second);
#endif // TAU_CACHE
	return r.with_value(reduced_fm);
}

/**
 * @brief Reduce a temporal DNF whose clauses are not complete yet.
 *
 * Below the root of the temporal layer a clause still meets the conjuncts
 * distributed over it further up. An always statement among them joins the
 * always part of the clause, which then starts at a deeper lookback (README
 * "Lookback initialization"). Nothing follows from an always part before
 * that: once its start is delayed, `G x && F !x` is no contradiction,
 * `G x || F !x` no tautology, and `c` does not absorb `c && G x`. So clauses
 * are reduced together only when they have the same always part, and with
 * that part set aside. reduce reads what stands beside it: the `sometimes`
 * statements, each a clause of its own with its own start, and the
 * conjuncts without a temporal variable. They mean the same whatever joins
 * the clause. The reduction of a temporal dual is left to the caller, on
 * complete clauses.
 * @param fm A temporal DNF with the always statements of each clause
 *        merged (merge_clause_always_statements).
 * @return The reduced DNF, its clauses grouped by always part in the order
 *         these first occur; the error of a failed reduce otherwise.
 */
template <NodeType node>
result<tref> reduce_beside_always_parts(tref fm) {
	using tau = tree<node>;
	result<tref> r;
	LOG_TRACE << "reduce_beside_always_parts/fm: " << LOG_FM(fm);
	// Each always part, T for the clauses without one, and the disjunction
	// of what its clauses hold beside it.
	std::vector<std::pair<tref, tref>> groups;
	subtree_map<node, size_t> group_of;
	for (tref clause : get_dnf_wff_clauses<node>(fm)) {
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
	}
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

// `true` when the sorted (by subtree_less) lists v1 and v2 share at least i
// elements.
template<NodeType node>
bool is_ordered_overlap_at_least(size_t i, const trefs& v1, const trefs& v2) {
	using tau = tree<node>;
	if (v1.size() < i) return false;
	if (v2.size() < i) return false;
	size_t j = 0, k = 0;
	while (j < v1.size() && k < v2.size()) {
		if (i == 0) return true;
		// Check match
		if (tau::get(v1[j]) == tau::get(v2[k])) --i, ++j, ++k;
		else if (tau::subtree_less(v1[j], v2[k])) ++j;
		else ++k;
	}
	return i == 0;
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

// The DNF of `a && b` (cnf: the CNF of `a || b`; `&` and `|` for bf) for
// two normal forms of the same kind, by distributing every clause of a over
// every clause of b.
template <NodeType node, bool cnf>
tref distribute_normal_forms(tref a, tref b) {
	using tau = tree<node>;
	if (tau::get(a).is(tau::wff)) {
		DBG(assert(tau::get(b).is(tau::wff));)
		auto clauses = [](tref n) {
			return cnf ? get_cnf_wff_clauses<node>(n)
				: get_dnf_wff_clauses<node>(n);
		};
		tref res = cnf ? tau::_T() : tau::_F();
		for (tref c1 : clauses(a))
			for (tref c2 : clauses(b))
				res = cnf
					? tau::build_wff_and(res, tau::build_wff_or(c1, c2))
					: tau::build_wff_or(res, tau::build_wff_and(c1, c2));
		return res;
	}
	DBG(assert(tau::get(a).is(tau::bf) && tau::get(b).is(tau::bf));)
	auto clauses = [](tref n) {
		return cnf ? get_cnf_bf_clauses<node>(n)
			: get_dnf_bf_clauses<node>(n);
	};
	const size_t type = find_ba_type<node>(a);
	tref res = cnf ? tau::_1(type) : tau::_0(type);
	for (tref c1 : clauses(a))
		for (tref c2 : clauses(b))
			res = cnf
				? tau::build_bf_and(res, tau::build_bf_or(c1, c2))
				: tau::build_bf_or(res, tau::build_bf_and(c1, c2));
	return res;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__NORMAL_FORMS_DNF_TMPL_H__
