// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file joins.tmpl.h
 * @brief Template implementations for joins.h. joins.h says what each
 * function means; the comments here say how it is built.
 *
 * The pieces come from the foundations: `members` for the flattening and for
 * the parts of a member, `is_literal` and `complement_of` for the unit
 * elimination, `term_of` for the spellings of one equation,
 * `canonical_and`/`canonical_or` for the emission, and
 * `subtree_unordered_set`/`subtree_unordered_map` for every set and index —
 * all keyed by CONTENT, which is what a member carrying a right sibling
 * needs. The ∨-join's step 2 adds `formula_literal_key` for the KEYs,
 * `env_of`/`evaluates_true` (evaluate.h) with `shrink_memo` for the verdict,
 * and `guards`/`split_complement` (nnf.h) for GUARD SHAPE.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__NORMALISERS__JOINS_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__NORMALISERS__JOINS_TMPL_H__
#include "joins.h"

#include <algorithm>
#include <cassert>
#include <deque>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

namespace idni::tau_lang::anti_prenexing {

namespace detail {

/**
 * @brief §3 absorption: the PARTS of a member. The members of the DUAL
 * connective — an ∨-node inside an ∧-join — and `{m}` for anything else.
 *
 * Only a dual-connective member can be absorbed (it has more than one part);
 * any member can absorb. `members` (dag.h) is asked for the dual connective
 * explicitly: a member of the join's OWN connective cannot occur, the insert
 * rules having flattened it away.
 */
template <NodeType node, bool conj>
trefs parts_of(tref m) {
	using tau = tree<node>;
	constexpr auto dual = conj ? tau::wff_or : tau::wff_and;
	if (is_child<node>(m, dual)) return members<node>(m);
	return trefs{ m };
}

/// §3 SHRINK: the KEYs (§1, `formula_literal_key`) of the literals of @p q
/// reached through ∧ and ∨ alone, each once.
template <NodeType node>
trefs keys_reached(tref q) {
	using tau = tree<node>;
	trefs keys;
	auto visitor = [&keys](tref n) {
		const tau& t = tau::get(n);
		if (!t.is(tau::wff)) return t.is(tau::wff_and) || t.is(tau::wff_or);
		if (t.child_is(tau::wff_and) || t.child_is(tau::wff_or)) return true;
		if (!is_literal<node>(n)) return false;
		const tref k = formula_literal_key<node>(n).key;
		if (std::ranges::none_of(keys, [k](tref x) {
			return tau::subtree_equals(x, k); })) keys.push_back(k);
		return false;
	};
	pre_order<node>(q).visit(visitor);
	return keys;
}

/// The BDD `TERM_OF` of a literal over an equation of an atomless type with
/// a BDD-backed side or of a single-atom type, either regime, and whether
/// the type has a single atom; `nullptr` for any other member.
template <NodeType node>
std::pair<tref, bool> backed_sum(tref m) {
	using tau = tree<node>;
	using th = term_handle<node>;
	const tau& a = tau::get(atom_of<node>(m));
	if (!a.child_is(tau::bf_eq)) return {};
	const tref l = a[0].first(), r = a[0].second();
	const tref backed = th::is_bdd_backed(l) ? l : r;
	const size_t type = find_ba_type<node>(backed);
	const bool single = pack_modular_width<node>(type) == 1;
	if (!single && !(th::is_bdd_backed(backed)
		&& pack_type_is_atomless<node>(type))) return {};
	return { term_of<node>(m, regime::backed), single };
}

} // namespace detail

template <NodeType node>
bool is_guard(tref m) {
	using tau = tree<node>;
	return (is_child<node>(m, tau::wff_and) || is_child<node>(m, tau::wff_or))
		&& formula_size<node>(m) <= guard_size_max;
}

// --- the builder ----------------------------------------------------------------

template <NodeType node, bool conj>
bool join_builder<node, conj>::insert(tref r) {
	using tau = tree<node>;
	DBG(assert(r != nullptr && tau::get(r).is(tau::wff));)
	if (is_decided) return true;   // a decided join takes nothing further
	computed = nullptr;
	constexpr auto own = conj ? tau::wff_and : tau::wff_or;
	// Rule 3: a same-connective operand contributes its members. ONE level
	// is all there is to flatten — `members` applies associativity in both
	// nesting directions, so no member of the view is that connective
	// again — and the loop stops as soon as one of them decides.
	if (is_child<node>(r, own)) {
		// §3 CLOSED OPERANDS: an earlier ∨-join's members have met each
		// other already.
		const bool closed = !conj && is_closed_join<node>(r);
		const size_t group = next_group;
		if (closed) ++next_group;
		for (tref m : members<node>(r))
			if (insert_member(m, closed ? group : next_group++)) break;
		return is_decided;
	}
	return insert_member(r, next_group++);
}

template <NodeType node, bool conj>
bool join_builder<node, conj>::insert_member(tref m, size_t group) {
	using tau = tree<node>;
	if (is_decided) return true;
	const tree<node>& t = tau::get(m);
	// Rules 1 and 2: the neutral constant is skipped, the deciding one
	// decides. The hooks fold both as well, one construction later.
	if (conj ? t.equals_T() : t.equals_F()) return false;
	if (conj ? t.equals_F() : t.equals_T()) return is_decided = true;
	// Rule 4: already a member, in O(1) against the content-keyed set.
	if (present.contains(m)) return false;
	// Rule 5: unit elimination. Only a LITERAL decides — `complement_of`
	// strips or adds one `¬`, or spells a single-atom equation's complement
	// literal, and is not `NEG`, so nothing deeper is complemented here.
	if (is_literal<node>(m) && present.contains(complement_of<node>(m)))
		return is_decided = true;
	// Rules 4 and 5 once more on `TERM_OF`: the backed regime keeps the
	// sides as they stand, and over a single atom the disequation
	// conversion spells `¬(l = r)` as `l = r′`, so one equation has many
	// spellings.
	tref sum = nullptr;
	if (const auto [s, single] = detail::backed_sum<node>(m); s) {
		using th = term_handle<node>;
		const bool negated = is_negated_atom<node>(m);
		const auto [it, fresh] = sums.try_emplace(s, ms.size(), negated);
		if (!fresh) {
			const auto [at, was_negated] = it->second;
			if (was_negated != negated) return is_decided = true;
			// The content-first spelling stays, whatever the insertion order.
			if (tau::subtree_less(m, ms[at])) {
				sum_of[at] = nullptr;   // the entry moves with the spelling
				kill(at);
				it->second.first = ms.size();
				add(m, group, s);
			}
			return false;
		}
		// Over a single atom `s = 0` and `s′ = 0` exclude each other and
		// cover everything. The complement is an inverted edge, and the
		// interned conversion makes it the node `term_of` gives `s′`.
		if (single && sums.size() > 1) {
			const th h = th::is_bdd_backed(s) ? th::convert_to_handle(s)
				: th::build(s);
			const auto c = sums.find(th::convert_to_tau_node_or_term(
				h.bdd_not(), find_ba_type<node>(s)));
			if (c != sums.end() && c->second.second == negated)
				return is_decided = true;
		}
		sum = s;
	}
	// Rule 6.
	add(m, group, sum);
	return is_decided = meets_complement(m);
}

template <NodeType node, bool conj>
void join_builder<node, conj>::add(tref m, size_t group, tref sum) {
	ms.push_back(m);
	groups.push_back(group);
	live.push_back(true);
	sum_of.push_back(sum);
	present.insert(m);
	if (pass != nullptr) pass->index(ms.size() - 1);
}

template <NodeType node, bool conj>
void join_builder<node, conj>::kill(size_t i) {
	live[i] = false;
	present.erase(ms[i]);
	if (sum_of[i] != nullptr)
		if (const auto it = sums.find(sum_of[i]);
			it != sums.end() && it->second.first == i) sums.erase(it);
	if (pass != nullptr) pass->unindex(i);
}

template <NodeType node, bool conj>
bool join_builder<node, conj>::meets_complement(tref m) const {
	using tau = tree<node>;
	if (!is_guard<node>(m)) return false;
	// A slot lookup only: negating every small member of every join costs
	// more than its folds return (§3).
	const tref n = neg_of<node>(m);
	if (n == nullptr) return false;
	if (present.contains(n)) return true;
	constexpr auto own = conj ? tau::wff_and : tau::wff_or;
	if (!is_child<node>(n, own)) return false;
	for (tref p : members<node>(n)) if (!present.contains(p)) return false;
	return true;
}

template <NodeType node, bool conj>
bool join_builder<node, conj>::decided() const { return is_decided; }

// --- the result pass ------------------------------------------------------------

/**
 * The indices of one `result()`, kept current as members leave and enter:
 * the PARTS and the occurrence index for absorption, and step 2's indices
 * from the moment the ∨-join reaches it. Positions are never reused, so an
 * occurrence list stays ascending; every list skips its dead entries.
 */
template <NodeType node, bool conj>
struct join_builder<node, conj>::result_pass {
	using tau = tree<node>;

	/// The members holding a part, ascending, and how many are live.
	struct occurrences {
		std::vector<size_t> at;
		size_t live = 0;
	};
	/// A literal part, its KEY, and the member's MERGE signature on it.
	struct literal_part {
		tref l;
		canon_t key;
		size_t signature;
	};
	/// §3 step 2: MERGE's signatures, SHRINK's candidates, the re-queue's
	/// examiners and ENV index, GUARD SHAPE's non-literal parts, the queue.
	struct step2 {
		std::vector<std::vector<literal_part>> literals;
		/// signature → (member, index into its `literals`)
		std::unordered_map<size_t,
			std::vector<std::pair<size_t, size_t>>> signatures;
		/// for the members within `guard_size_max`: their keys, and each
		/// part's keys
		std::vector<trefs> keys;
		std::vector<std::vector<trefs>> part_keys;
		subtree_unordered_map<node, std::vector<size_t>> candidates;
		std::vector<std::vector<size_t>> examiners;
		subtree_unordered_map<node, std::vector<size_t>> env_members;
		/// built at the first positive evaluation
		bool guard_parts_built = false;
		subtree_unordered_map<node,
			std::vector<std::pair<size_t, tref>>> guard_parts;
		std::vector<char> queued;
		std::deque<size_t> queue;
		bool changed = false;
	};

	join_builder& b;
	std::vector<trefs> parts;  ///< each position's parts, deduplicated
	subtree_unordered_map<node, occurrences> occ;
	std::optional<step2> s2;

	explicit result_pass(join_builder& jb) : b(jb) {
		for (size_t i = 0; i < b.ms.size(); ++i) if (b.live[i]) index(i);
	}

	bool by_content(size_t x, size_t y) const {
		return tau::subtree_less(b.ms[x], b.ms[y]);
	}

	/// Whether the member at @p x has the part @p p.
	bool holds(size_t x, tref p) const {
		const auto it = occ.find(p);
		return it != occ.end() && std::ranges::binary_search(
			it->second.at, x);
	}

	void index(size_t i);
	void unindex(size_t i);
	void index_step2(size_t i);
	void index_guard_parts(size_t i);
	void run();
	void absorb();
	void merge_and_shrink();
	bool try_merge(size_t e);
	void shrink(size_t e);
	bool proven(size_t e, tref c, const key_env<node>& env);
	bool guard_shape_allows(size_t e, tref c,
		std::optional<subtree_unordered_set<node>>& conjuncts_e);
	void reenter(tref m, const std::vector<size_t>& from);
};

template <NodeType node, bool conj>
void join_builder<node, conj>::result_pass::index(size_t i) {
	if (parts.size() <= i) parts.resize(i + 1);
	trefs own = detail::parts_of<node, conj>(b.ms[i]);
	// Deduplicated in place: occurrence lists grow in position order, so a
	// part repeated within this member already ends in `i`.
	size_t kept = 0;
	for (tref p : own) {
		occurrences& o = occ[p];
		if (!o.at.empty() && o.at.back() == i) continue;
		o.at.push_back(i);
		++o.live;
		own[kept++] = p;
	}
	own.resize(kept);
	parts[i] = std::move(own);
	if (s2) index_step2(i);
}

template <NodeType node, bool conj>
void join_builder<node, conj>::result_pass::unindex(size_t i) {
	for (tref p : parts[i]) --occ.find(p)->second.live;
}

template <NodeType node, bool conj>
void join_builder<node, conj>::result_pass::index_step2(size_t i) {
	step2& s = *s2;
	const size_t n = b.ms.size();
	if (s.literals.size() < n) {
		s.literals.resize(n);
		s.keys.resize(n);
		s.part_keys.resize(n);
		s.examiners.resize(n);
		s.queued.resize(n, 0);
	}
	// MERGE tries the literal parts and SHRINK the conjuncts in content order.
	trefs& ps = parts[i];
	if (!std::ranges::is_sorted(ps, tau::subtree_less))
		std::ranges::sort(ps, tau::subtree_less);
	// The partner sums the same parts but `l`, and holds `l`'s KEY. The key's
	// hash is mixed, or every positive literal, its own key, would give the
	// member's sum as its signature.
	const hash_lcrs_tref<node> content_hash;
	auto mixed = [](std::uint64_t h) {
		h *= idni::grcprime;
		return h ^ (h >> 29);
	};
	size_t sum = 0;
	for (tref p : ps) sum += content_hash(p);
	for (tref p : ps) {
		if (!is_literal<node>(p)) continue;
		const canon_t k = formula_literal_key<node>(p);
		const size_t sig = sum - content_hash(p) + mixed(content_hash(k.key));
		s.signatures[sig].emplace_back(i, s.literals[i].size());
		s.literals[i].push_back({ p, k, sig });
	}
	if (formula_size<node>(b.ms[i]) <= guard_size_max) {
		for (tref p : ps) {
			trefs pk = detail::keys_reached<node>(p);
			for (tref k : pk)
				if (std::ranges::none_of(s.keys[i], [k](tref x) {
					return tau::subtree_equals(x, k); }))
						s.keys[i].push_back(k);
			s.part_keys[i].push_back(std::move(pk));
		}
		auto less = [this](size_t x, size_t y) { return by_content(x, y); };
		for (tref k : s.keys[i]) {
			std::vector<size_t>& l = s.candidates[k];
			if (l.empty() || less(l.back(), i)) l.push_back(i);
			else l.insert(std::upper_bound(l.begin(), l.end(), i, less), i);
		}
	}
	if (s.guard_parts_built) index_guard_parts(i);
}

template <NodeType node, bool conj>
void join_builder<node, conj>::result_pass::index_guard_parts(size_t i) {
	step2& s = *s2;
	// Only an ∧-member has parts strictly inside it.
	if (!is_child<node>(b.ms[i], tau::wff_and)) return;
	for (size_t j = 0; j < parts[i].size(); ++j) {
		const tref p = parts[i][j];
		if (is_literal<node>(p) || formula_size<node>(p) > guard_size_max)
			continue;
		const trefs walked = s.part_keys[i].empty()
			? detail::keys_reached<node>(p) : trefs{};
		for (tref k : s.part_keys[i].empty() ? walked : s.part_keys[i][j])
			s.guard_parts[k].emplace_back(i, p);
	}
}

template <NodeType node, bool conj>
void join_builder<node, conj>::result_pass::run() {
	absorb();
	if constexpr (!conj) {
		bool has_conjunction = false;
		for (size_t i = 0; i < b.ms.size() && !has_conjunction; ++i)
			has_conjunction = b.live[i]
				&& is_child<node>(b.ms[i], tau::wff_and);
		if (!has_conjunction) return;
		merge_and_shrink();
		if (s2->changed && !b.is_decided) absorb();
	}
}

/**
 * §3 ABSORPTION, indexed the way SAT subsumption is: `d` absorbs a member of
 * another group with strictly more parts, among the members of `d`'s RAREST
 * part, when each of `d`'s parts is found in that member's occurrence lists.
 * The counts are read as the pass starts; the absorbed leave together.
 */
template <NodeType node, bool conj>
void join_builder<node, conj>::result_pass::absorb() {
	std::vector<size_t> absorbed;
	std::vector<char> gone(b.ms.size(), 0);
	for (size_t d = 0; d < b.ms.size(); ++d) {
		if (!b.live[d] || gone[d]) continue;
		const occurrences* key = nullptr;
		for (tref p : parts[d]) {
			const occurrences& o = occ.find(p)->second;
			if (!key || o.live < key->live) key = &o;
		}
		if (key == nullptr || key->live > absorb_occ_max) continue;
		for (size_t m : key->at) {
			if (m == d || !b.live[m] || gone[m]
				|| b.groups[m] == b.groups[d]) continue;
			if (parts[m].size() <= parts[d].size()) continue;
			if (std::ranges::all_of(parts[d], [&](tref p) {
				return holds(m, p); }))
			{
				gone[m] = 1;
				absorbed.push_back(m);
			}
		}
	}
	for (size_t m : absorbed) b.kill(m);
}

template <NodeType node, bool conj>
void join_builder<node, conj>::result_pass::merge_and_shrink() {
	step2& s = s2.emplace();
	std::vector<size_t> order;
	for (size_t i = 0; i < b.ms.size(); ++i) if (b.live[i]) order.push_back(i);
	std::ranges::sort(order, [this](size_t x, size_t y) {
		return by_content(x, y); });
	for (size_t i : order) index_step2(i);
	for (size_t i : order) {
		s.queue.push_back(i);
		s.queued[i] = 1;
	}
	while (!s.queue.empty() && !b.is_decided) {
		const size_t e = s.queue.front();
		s.queue.pop_front();
		s.queued[e] = 0;
		if (b.live[e] && !try_merge(e)) shrink(e);
	}
}

/// §3 MERGE: `(P ∧ l) ∨ (P ∧ l̄) = P`, in any BA. A signature hit is a
/// partner only once the part sets confirm it.
template <NodeType node, bool conj>
bool join_builder<node, conj>::result_pass::try_merge(size_t e) {
	step2& s = *s2;
	size_t partner = e;
	tref l = nullptr;
	for (const literal_part& lp : s.literals[e]) {
		for (const auto& [d, j] : s.signatures.find(lp.signature)->second) {
			if (d == e || !b.live[d]) continue;
			if (s.examiners[d].empty() || s.examiners[d].back() != e)
				s.examiners[d].push_back(e);
			if (b.groups[d] == b.groups[e]) continue;
			const literal_part& other = s.literals[d][j];
			if (other.key.flipped == lp.key.flipped
				|| !tau::subtree_equals(other.key.key, lp.key.key)
				|| parts[d].size() != parts[e].size()) continue;
			if (std::ranges::all_of(parts[e], [&](tref p) {
				return p == lp.l || holds(d, p); }))
			{
				partner = d;
				l = lp.l;
				break;
			}
		}
		if (partner != e) break;
	}
	if (partner == e) return false;
	trefs shared;
	for (tref p : parts[e]) if (p != l) shared.push_back(p);
	b.kill(e);
	b.kill(partner);
	reenter(simplified_and_join<node>(shared), {});
	return true;
}

/// §3 SHRINK: `d ∨ (c ∧ e′) = d ∨ e′` when `¬c ⊨ d`, in any BA. The verdict
/// on `c` reads `c` and `d` alone, so the visit's drops apply together.
template <NodeType node, bool conj>
void join_builder<node, conj>::result_pass::shrink(size_t e) {
	step2& s = *s2;
	auto droppable = [](tref c) {
		if (formula_size<node>(c) > guard_size_max) return false;
		if (is_literal<node>(c)) return true;
		return is_child<node>(c, tau::wff_or) && std::ranges::all_of(
			members<node>(c), [](tref l) { return is_literal<node>(l); });
	};
	trefs dropped;
	std::optional<subtree_unordered_set<node>> conjuncts_e;
	for (tref c : parts[e]) {
		if (!droppable(c)) continue;
		const key_env<node> env = env_of<node>(c);
		// Registered whether or not a candidate exists yet: a member that
		// enters later and holds one of these keys re-queues `e`.
		for (const auto& [k, v] : env.binds) {
			std::vector<size_t>& l = s.env_members[k];
			if (l.empty() || l.back() != e) l.push_back(e);
		}
		// `c` is `T`.
		if (env.both_ways) dropped.push_back(c);
		else if (proven(e, c, env)
			&& guard_shape_allows(e, c, conjuncts_e)) dropped.push_back(c);
	}
	if (dropped.empty()) return;
	trefs rest;
	for (tref p : parts[e])
		if (std::ranges::find(dropped, p) == dropped.end()) rest.push_back(p);
	const std::vector<size_t> from = std::move(s.examiners[e]);
	b.kill(e);
	reenter(simplified_and_join<node>(rest), from);
}

/// §3 CANDIDATES: whether a live member within `guard_size_max` of another
/// group EVALUATES TO `T` under `ENV(c)`; at most `absorb_occ_max` examined.
template <NodeType node, bool conj>
bool join_builder<node, conj>::result_pass::proven(size_t e, tref c,
	const key_env<node>& env)
{
	step2& s = *s2;
	auto reads_env = [&env](const trefs& pk) {
		return std::ranges::any_of(pk, [&env](tref k) {
			return env.value(k).has_value(); });
	};
	std::vector<size_t> seen;
	for (const auto& [k, v] : env.binds) {
		const auto it = s.candidates.find(k);
		if (it == s.candidates.end()) continue;
		for (size_t d : it->second) {
			if (d == e || !b.live[d]
				|| std::ranges::find(seen, d) != seen.end()) continue;
			if (seen.size() == absorb_occ_max) return false;
			seen.push_back(d);
			if (s.examiners[d].empty() || s.examiners[d].back() != e)
				s.examiners[d].push_back(e);
			if (b.groups[d] == b.groups[e]) continue;
			// A conjunct reading no key of ENV(c) stays open.
			if (!std::ranges::all_of(s.part_keys[d], reads_env)) continue;
			const tref dm = b.ms[d];
			if (memoised<node, table::shrink_memo>({ c, dm }, [&] {
				return evaluates_true<node>(dm, env); })) return true;
		}
	}
	return false;
}

/**
 * §3 GUARD SHAPE: refuses the drop of `c` from `e` when, for a member
 * `x ≠ e` not made of exactly `conjuncts(c̄)`, `c` guards `x` or lies in the
 * complement of a guard of `x` that `e` holds. `GUARDS` may start a nested
 * `TO_NNF`, so its parts are collected before it is asked.
 */
template <NodeType node, bool conj>
bool join_builder<node, conj>::result_pass::guard_shape_allows(size_t e,
	tref c, std::optional<subtree_unordered_set<node>>& conjuncts_e)
{
	step2& s = *s2;
	const tref c_bar = detail::split_complement<node>(c);
	const trefs G = c_bar ? detail::parts_of<node, false>(c_bar) : trefs{};
	auto exact = [&](size_t x) {
		return !G.empty() && parts[x].size() == G.size()
			&& std::ranges::all_of(G, [&](tref g) { return holds(x, g); });
	};
	if (is_literal<node>(c)) {
		// Only the part `c̄` can guard `c`, and `c` guards exactly the
		// members holding `c̄`: one look at its occurrence list.
		if (const auto it = occ.find(c_bar); it != occ.end()) {
			size_t others = it->second.live;
			if (holds(e, c_bar)) --others;
			if (b.present.contains(c_bar)) --others;
			if (others > 0) return false;
		}
	} else if (!G.empty()) {
		// `c` guards the members holding all of `conjuncts(c̄)`, sought
		// along the shortest of their occurrence lists.
		const occurrences* rarest = nullptr;
		for (tref g : G) {
			const auto it = occ.find(g);
			if (it == occ.end()) { rarest = nullptr; break; }
			if (!rarest || it->second.live < rarest->live)
				rarest = &it->second;
		}
		if (rarest != nullptr) {
			size_t walked = 0;
			for (size_t x : rarest->at) {
				if (x == e || !b.live[x]) continue;
				if (++walked > absorb_occ_max) return false;
				if (parts[x].size() != G.size() && std::ranges::all_of(G,
					[&](tref g) { return holds(x, g); })) return false;
			}
		}
	}
	if (!s.guard_parts_built) {
		s.guard_parts_built = true;
		for (size_t i = 0; i < b.ms.size(); ++i)
			if (b.live[i]) index_guard_parts(i);
	}
	std::vector<std::pair<size_t, tref>> asked;
	for (tref l : members<node>(c)) {
		const auto it = s.guard_parts.find(formula_literal_key<node>(l).key);
		if (it == s.guard_parts.end()) continue;
		for (const auto& [x, p] : it->second) {
			if (x == e || !b.live[x] || exact(x)) continue;
			if (std::ranges::find(asked, std::pair{ x, p }) != asked.end())
				continue;
			if (asked.size() == absorb_occ_max) return false;
			asked.emplace_back(x, p);
		}
	}
	if (asked.empty()) return true;
	if (!conjuncts_e) conjuncts_e.emplace(parts[e].begin(), parts[e].end());
	for (const auto& [x, p] : asked)
		if (const std::optional<trefs> Gp = guards<node>(p, *conjuncts_e);
			Gp && std::ranges::any_of(*Gp, [c](tref g) {
				return tau::subtree_equals(g, c); })) return false;
	return true;
}

/// A changed or built member through the insert rules, then the re-queue in
/// content order: what it became, @p from (the members that examined its
/// earlier self), and the visited members whose ENV binds a key it holds.
template <NodeType node, bool conj>
void join_builder<node, conj>::result_pass::reenter(tref m,
	const std::vector<size_t>& from)
{
	step2& s = *s2;
	s.changed = true;
	const size_t first = b.ms.size();
	if (b.insert(m)) return;
	const size_t end = b.ms.size();
	std::vector<size_t> batch;
	// A member already waiting is visited anyway.
	auto take = [&](size_t x) {
		if (s.queued[x]) return false;
		s.queued[x] = 1;
		batch.push_back(x);
		return true;
	};
	for (size_t i = first; i < end; ++i) if (b.live[i]) take(i);
	for (size_t x : from) if (b.live[x]) take(x);
	size_t through_keys = 0;
	for (size_t i = first; i < end && through_keys < absorb_occ_max; ++i) {
		if (!b.live[i]) continue;
		for (tref k : s.keys[i]) {
			const auto it = s.env_members.find(k);
			if (it == s.env_members.end()) continue;
			for (size_t x : it->second) {
				if (through_keys == absorb_occ_max) break;
				if (b.live[x] && take(x)) ++through_keys;
			}
		}
	}
	std::ranges::sort(batch, [this](size_t x, size_t y) {
		return by_content(x, y); });
	s.queue.insert(s.queue.end(), batch.begin(), batch.end());
}

template <NodeType node, bool conj>
tref join_builder<node, conj>::result() {
	using tau = tree<node>;
	if (computed != nullptr) return computed;
	const auto deciding = [] { return conj ? _F<node>() : _T<node>(); };
	const auto neutral = [] { return conj ? _T<node>() : _F<node>(); };
	if (is_decided) return deciding();
	if (present.empty()) return neutral();
	// A guard's `neg` group may have been completed after the guard.
	for (size_t i = 0; i < ms.size(); ++i)
		if (live[i] && meets_complement(ms[i])) {
			is_decided = true;
			return deciding();
		}
	// §3: the result pass needs a dual-connective member, the only kind with
	// more than one part, and members of at least two groups.
	constexpr auto dual = conj ? tau::wff_or : tau::wff_and;
	bool has_dual = false, seen = false, two_groups = false;
	size_t group = 0;
	for (size_t i = 0; i < ms.size(); ++i) {
		if (!live[i]) continue;
		has_dual = has_dual || is_child<node>(ms[i], dual);
		if (!seen) seen = true, group = groups[i];
		else two_groups = two_groups || groups[i] != group;
	}
	if (has_dual && two_groups) {
		result_pass rp(*this);
		pass = &rp;
		rp.run();
		pass = nullptr;
		if (is_decided) return deciding();
		// A MERGE whose shared parts join to `F` leaves no member.
		if (present.empty()) return neutral();
	}
	trefs survivors;
	survivors.reserve(present.size());
	for (size_t i = 0; i < ms.size(); ++i)
		if (live[i]) survivors.push_back(ms[i]);
	// The constructor sorts into content order, deduplicates and folds
	// left-nested through the hooked binary builder; a single survivor
	// comes back trimmed (§3, canonical assembly).
	computed = conj ? canonical_and<node>(std::move(survivors))
			: canonical_or<node>(std::move(survivors));
	if constexpr (!conj)
		if (is_child<node>(computed, tau::wff_or))
			set_closed_join<node>(computed);
	return computed;
}

// --- the n-ary forms ------------------------------------------------------------

template <NodeType node>
tref simplified_and_join(const trefs& rs) {
	join_builder<node, true> b;
	for (tref r : rs) if (b.insert(r)) break;
	return b.result();
}

template <NodeType node>
tref simplified_or_join(const trefs& rs) {
	join_builder<node, false> b;
	for (tref r : rs) if (b.insert(r)) break;
	return b.result();
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__NORMALISERS__JOINS_TMPL_H__
