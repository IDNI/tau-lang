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
 * needs. The ∨-join's step 2 adds `formula_literal_key` and
 * `range_source_of` for the KEYs and HANDLEs,
 * `env_of`/`env_plus_of`/`evaluates_true` (evaluate.h) with `shrink_memo`
 * and `entail_memo` for the verdicts, and `guards`/`split_complement`
 * (nnf.h) for GUARD SHAPE.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__NORMALISERS__JOINS_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__NORMALISERS__JOINS_TMPL_H__
#include "joins.h"

#include <algorithm>
#include <cassert>
#include <deque>
#include <optional>
#include <ranges>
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
		if constexpr (conj) {
			for (tref m : members<node>(r))
				if (insert_member(m, next_group++)) break;
			return is_decided;
		}
		// §3 CLOSED OPERANDS: an earlier ∨-join's members have met each
		// other already, wherever that join sits in the operand's spine.
		// TO_NNF re-emits every link of a left-nested chain, so a link
		// reaches the join as `closed prefix ∨ m`: read as one group per
		// member, it would re-test every pair of the prefix at every link,
		// quadratic in the chain. The spine is walked as `members` walks
		// it (get_leaves: an explicit stack, members left to right); a
		// link carries its right sibling, and the facet is on the node
		// without it.
		trefs stack{ r };
		while (!stack.empty()) {
			const tref n = stack.back();
			stack.pop_back();
			if (!is_child<node>(n, own)) {
				if (insert_member(n, next_group++)) return true;
				continue;
			}
			if (is_closed_join<node>(tau::trim_right_sibling(n))) {
				const size_t group = next_group++;
				for (tref m : members<node>(n))
					if (insert_member(m, group)) return true;
				continue;
			}
			const tau& op = tau::get(n)[0];
			stack.push_back(op.second());
			stack.push_back(op.first());
		}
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
 * occurrence list stays ascending. A walk of step 2 erases the entries of
 * dead members it meets; every other reader skips them.
 */
template <NodeType node, bool conj>
struct join_builder<node, conj>::result_pass {
	using tau = tree<node>;

	/**
	 * An index list read front to back, its entries `items[head..]` in
	 * order. A walk moves the live entries it passed up behind the dead
	 * ones it met and drops the dead ones off the front, so each dead entry
	 * is stepped over once and the walk is paid by its insertion.
	 */
	template <typename T>
	struct walk_list {
		std::vector<T> items;
		size_t head = 0;

		auto begin() const {
			return items.begin() + static_cast<std::ptrdiff_t>(head);
		}
		auto end() const { return items.end(); }
		bool empty() const { return head == items.size(); }
		/// Appends @p x unless it is the last entry already.
		void push_back_once(const T& x) {
			if (empty() || !(items.back() == x)) items.push_back(x);
		}
		/// Inserts @p x after every entry not ordered after it by @p less,
		/// the order the entries are kept in.
		template <typename Less>
		void insert_ordered(const T& x, const Less& less) {
			if (empty() || !less(x, items.back())) items.push_back(x);
			else items.insert(std::upper_bound(items.begin()
				+ static_cast<std::ptrdiff_t>(head), items.end(), x,
				less), x);
		}
		/// Calls @p visit on the live entries in order until it returns
		/// `true`, erasing the dead ones met; returns whether it stopped.
		/// @p visit must not add to this list.
		template <typename Dead, typename Visit>
		bool walk(const Dead& dead, Visit&& visit) {
			size_t i = head;
			bool erased = false, stopped = false;
			for (; i < items.size() && !stopped; ++i)
				if (dead(items[i])) erased = true;
				else stopped = visit(items[i]);
			if (erased) {
				size_t w = i;
				for (size_t r = i; r-- > head;)
					if (!dead(items[r])) items[--w] = items[r];
				head = w;
			}
			return stopped;
		}
	};

	/// The entry of a member that left or changed.
	struct dead_entry {
		const join_builder* b;
		bool operator()(size_t x) const { return !b->live[x]; }
		bool operator()(const std::pair<size_t, tref>& xp) const {
			return !b->live[xp.first];
		}
	};

	/// Step 2's order of members: the content order (§1), a dead member
	/// and a live one of equal content by position.
	struct content_order {
		const join_builder* b;
		bool operator()(size_t x, size_t y) const {
			if (tau::subtree_less(b->ms[x], b->ms[y])) return true;
			if (tau::subtree_less(b->ms[y], b->ms[x])) return false;
			return x < y;
		}
	};

	/// The members holding a part, ascending, and how many are live.
	struct occurrences {
		walk_list<size_t> at;
		size_t live = 0;
	};
	/// A literal part, its KEY, and the member's MERGE signature on it.
	struct literal_part {
		tref l;
		canon_t key;
		size_t signature;
	};
	/// §3 step 2: MERGE's signatures, the CANDIDATES, the re-queue's
	/// examiners, ENV index and refusers, GUARD SHAPE's non-literal parts,
	/// the queue.
	struct step2 {
		std::vector<std::vector<literal_part>> literals;
		/// signature → (member, index into its `literals`)
		std::unordered_map<size_t,
			std::vector<std::pair<size_t, size_t>>> signatures;
		/// for the members within `guard_size_max`: each part's KEYs and
		/// HANDLEs, and the member's handles, each once
		std::vector<std::vector<trefs>> part_keys, part_handles;
		std::vector<trefs> handles;
		/// HANDLE → the members within `guard_size_max` filing a literal
		/// under it, in `content_order`
		subtree_unordered_map<node, walk_list<size_t>> candidates;
		std::vector<std::vector<size_t>> examiners;
		/// ENV handle → the members visited with a conjunct whose ENV
		/// answers it
		subtree_unordered_map<node, walk_list<size_t>> env_members;
		/// refuser → the members whose drop it refused
		std::vector<walk_list<size_t>> refused;
		/// built when a shrink prover first held
		bool guard_parts_built = false;
		subtree_unordered_map<node,
			walk_list<std::pair<size_t, tref>>> guard_parts;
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

	dead_entry dead() const { return { &b }; }

	/// Whether the member at @p x has the part @p p.
	bool holds(size_t x, tref p) const {
		const auto it = occ.find(p);
		return it != occ.end() && std::binary_search(it->second.at.begin(),
			it->second.at.end(), x);
	}

	void index(size_t i);
	void unindex(size_t i);
	void index_step2(size_t i);
	void index_guard_parts(size_t i);
	void run();
	void absorb();
	void entail_merge_shrink();
	bool entail(size_t e);
	bool try_merge(size_t e);
	void shrink(size_t e);
	template <typename Test>
	bool examine(size_t e, const key_env<node>& env, Test&& test);
	bool answers_each_part(size_t d, const key_env<node>& env) const;
	bool resolves(size_t e, tref c, size_t d, const key_env<node>& env,
		const subtree_unordered_set<node>& dropped) const;
	bool guard_shape_allows(size_t e, tref c,
		const subtree_unordered_set<node>& dropped,
		std::optional<subtree_unordered_set<node>>& conjuncts_e);
	void take(size_t x, std::vector<size_t>& batch);
	void release(size_t x, std::vector<size_t>& batch);
	void enqueue(std::vector<size_t>& batch);
	void reenter(tref m, std::vector<size_t>& batch);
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
		if (!o.at.empty() && o.at.items.back() == i) continue;
		o.at.items.push_back(i);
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
		s.part_keys.resize(n);
		s.part_handles.resize(n);
		s.handles.resize(n);
		s.examiners.resize(n);
		s.refused.resize(n);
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
		return static_cast<size_t>(h ^ (h >> 29));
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
		auto add_once = [](trefs& hs, tref h) {
			if (std::ranges::none_of(hs, [h](tref x) {
				return tau::subtree_equals(x, h); })) hs.push_back(h);
		};
		for (tref p : ps) {
			trefs pk = detail::keys_reached<node>(p), ph;
			for (tref k : pk) {
				tref h = nullptr;
				range_source_of<node>(k, std::nullopt, false, &h);
				add_once(ph, h);
				add_once(s.handles[i], h);
			}
			s.part_keys[i].push_back(std::move(pk));
			s.part_handles[i].push_back(std::move(ph));
		}
		for (tref h : s.handles[i])
			s.candidates[h].insert_ordered(i, content_order{ &b });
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
			s.guard_parts[k].items.emplace_back(i, p);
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
		entail_merge_shrink();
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

/// §3 step 2: the queue, first every member in content order; a VISIT
/// tries ENTAILMENT, then MERGE, then SHRINK.
template <NodeType node, bool conj>
void join_builder<node, conj>::result_pass::entail_merge_shrink() {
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
		if (b.live[e] && !entail(e) && !try_merge(e)) shrink(e);
	}
}

/// §3 ENTAILMENT: `e ∨ d = d` when `e ⊨ d`, in any BA, proven by `d`
/// folding to `T` under `e`'s literal conjuncts; a contradictory `ENV⁺(e)`
/// makes `e` itself `F`. A whole member leaves, so GUARD SHAPE is not asked.
template <NodeType node, bool conj>
bool join_builder<node, conj>::result_pass::entail(size_t e) {
	const key_env<node> env = env_plus_of<node>(s2->literals[e]
		| std::views::transform(&literal_part::key));
	const tref em = b.ms[e];
	if (!env.both_ways && !examine(e, env, [&](size_t d) {
		const tref dm = b.ms[d];
		return answers_each_part(d, env)
			&& memoised<node, table::entail_memo>({ em, dm }, [&] {
				return evaluates_true<node>(dm, env); });
	})) return false;
	std::vector<size_t> batch;
	b.kill(e);
	release(e, batch);
	enqueue(batch);
	return true;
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
	std::vector<size_t> batch;
	b.kill(e);
	b.kill(partner);
	release(e, batch);
	release(partner, batch);
	reenter(simplified_and_join<node>(shared), batch);
	return true;
}

/// §3 SHRINK: `d ∨ (c ∧ e′) = d ∨ e′` when `¬c ⊨ d` (LOCAL) or
/// `e′ ∧ ¬c ⊨ d` (RESOLUTION), in any BA. RESOLUTION's verdict reads `e`'s
/// other conjuncts, so the drops apply one at a time: each test reads `e`'s
/// parts minus those dropped so far, and `e` re-enters once.
template <NodeType node, bool conj>
void join_builder<node, conj>::result_pass::shrink(size_t e) {
	step2& s = *s2;
	auto droppable = [](tref c) {
		if (formula_size<node>(c) > guard_size_max) return false;
		if (is_literal<node>(c)) return true;
		return is_child<node>(c, tau::wff_or) && std::ranges::all_of(
			members<node>(c), [](tref l) { return is_literal<node>(l); });
	};
	subtree_unordered_set<node> dropped;
	std::optional<subtree_unordered_set<node>> conjuncts_e;
	for (tref c : parts[e]) {
		if (!droppable(c)) continue;
		const key_env<node> env = env_of<node>(c);
		// Registered whether or not a candidate exists yet: a member that
		// enters later and holds one of these handles re-queues `e`.
		for (tref h : env.handles) s.env_members[h].push_back_once(e);
		// A contradictory ENV(c): `c` is `T`.
		if (!env.both_ways && !(examine(e, env, [&](size_t d) {
				const tref dm = b.ms[d];
				return (answers_each_part(d, env)
					&& memoised<node, table::shrink_memo>({ c, dm }, [&] {
						return evaluates_true<node>(dm, env); }))
					|| (is_literal<node>(c)
						&& resolves(e, c, d, env, dropped));
			}) && guard_shape_allows(e, c, dropped, conjuncts_e))) continue;
		dropped.insert(c);
		if (conjuncts_e) conjuncts_e->erase(c);
	}
	if (dropped.empty()) return;
	trefs rest;
	for (tref p : parts[e]) if (!dropped.contains(p)) rest.push_back(p);
	std::vector<size_t> batch;
	for (size_t x : s.examiners[e]) if (b.live[x]) take(x, batch);
	b.kill(e);
	release(e, batch);
	reenter(simplified_and_join<node>(rest), batch);
}

/// §3 CANDIDATES: @p test on the members filed under a HANDLE @p env
/// answers, handle by handle in the order bound, each list in the content
/// order; at most `absorb_occ_max` live ones other than `e` are EXAMINED,
/// each recorded as an examiner `e` of it, those of `e`'s group untested.
/// Returns whether a test held.
template <NodeType node, bool conj>
template <typename Test>
bool join_builder<node, conj>::result_pass::examine(size_t e,
	const key_env<node>& env, Test&& test)
{
	step2& s = *s2;
	std::vector<size_t> seen;
	bool held = false;
	for (tref h : env.handles) {
		const auto it = s.candidates.find(h);
		if (it == s.candidates.end()) continue;
		if (it->second.walk(dead(), [&](size_t d) {
			if (d == e || std::ranges::find(seen, d) != seen.end())
				return false;
			if (seen.size() == absorb_occ_max) return true;
			seen.push_back(d);
			if (s.examiners[d].empty() || s.examiners[d].back() != e)
				s.examiners[d].push_back(e);
			if (b.groups[d] == b.groups[e]) return false;
			return held = test(d);
		})) return held;
	}
	return false;
}

/// §3 CANDIDATES, ENTAILMENT's and LOCAL's filter: each conjunct of @p d
/// holds a HANDLE @p env answers, else @p d cannot fold to `T`.
template <NodeType node, bool conj>
bool join_builder<node, conj>::result_pass::answers_each_part(size_t d,
	const key_env<node>& env) const
{
	return std::ranges::all_of(s2->part_handles[d], [&env](const trefs& hs) {
		return std::ranges::any_of(hs, [&env](tref h) {
			return env.answers(h); });
	});
}

/// §3 RESOLUTION on the literal @p c of `e`: every part of @p d lies among
/// `e`'s current parts — its parts but @p dropped — but @p c, save exactly
/// one, a literal whose HANDLE @p env answers and that EVALUATES TO `T`.
template <NodeType node, bool conj>
bool join_builder<node, conj>::result_pass::resolves(size_t e, tref c,
	size_t d, const key_env<node>& env,
	const subtree_unordered_set<node>& dropped) const
{
	const trefs& ps = parts[d];
	// One part aside, `d`'s parts are distinct current parts of `e` but `c`.
	if (ps.size() > parts[e].size() - dropped.size()) return false;
	size_t outside = ps.size();
	for (size_t j = 0; j < ps.size(); ++j) {
		if (holds(e, ps[j]) && !dropped.contains(ps[j])
			&& !tau::subtree_equals(ps[j], c)) continue;
		if (outside != ps.size()) return false;
		outside = j;
	}
	if (outside == ps.size() || !is_literal<node>(ps[outside])) return false;
	return std::ranges::any_of(s2->part_handles[d][outside], [&env](tref h) {
			return env.answers(h); })
		&& evaluates_true<node>(ps[outside], env);
}

/**
 * §3 GUARD SHAPE: refuses the drop of `c` from `e` when, for a member
 * `x ≠ e` that the exception does not cover, `c` guards `x` or lies in the
 * complement of a guard of `x` that `e` holds; a refusal is filed under its
 * refuser `x`, one past a cap under no one. `GUARDS` may start a nested
 * `TO_NNF`, so its parts are collected before it is asked.
 */
template <NodeType node, bool conj>
bool join_builder<node, conj>::result_pass::guard_shape_allows(size_t e,
	tref c, const subtree_unordered_set<node>& dropped,
	std::optional<subtree_unordered_set<node>>& conjuncts_e)
{
	step2& s = *s2;
	const tref c_bar = detail::split_complement<node>(c);
	const trefs G = c_bar ? detail::parts_of<node, false>(c_bar) : trefs{};
	const size_t current = parts[e].size() - dropped.size();
	// `e`'s current parts, built at the first need; `shrink` keeps the set
	// in step with `dropped`.
	auto current_parts = [&]() -> const subtree_unordered_set<node>& {
		if (!conjuncts_e) {
			conjuncts_e.emplace();
			for (tref p : parts[e])
				if (!dropped.contains(p)) conjuncts_e->insert(p);
		}
		return *conjuncts_e;
	};
	// The exception: `x`'s parts outside `e`'s current parts are exactly
	// `conjuncts(c̄)`.
	auto excepted = [&](size_t x) {
		if (G.empty() || parts[x].size() > current + G.size()) return false;
		const subtree_unordered_set<node>& in_e = current_parts();
		size_t outside = 0;
		for (tref p : parts[x]) {
			if (in_e.contains(p)) continue;
			if (std::ranges::none_of(G, [p](tref g) {
				return tau::subtree_equals(g, p); })) return false;
			++outside;
		}
		return outside == G.size();
	};
	// Walks the live members holding a part, `e` aside: false when one
	// `refuses`, or past absorb_occ_max of them.
	auto walk_allows = [&](occurrences& o, auto&& refuses) {
		std::optional<size_t> refuser;
		size_t walked = 0;
		if (!o.at.walk(dead(), [&](size_t x) {
			if (x == e) return false;
			if (++walked > absorb_occ_max) return true;
			if (!refuses(x)) return false;
			refuser = x;
			return true;
		})) return true;
		if (refuser) s.refused[*refuser].push_back_once(e);
		return false;
	};
	if (is_literal<node>(c)) {
		// Only the part `c̄` can guard `c`, and `c` guards exactly the
		// members holding `c̄`.
		if (const auto it = occ.find(c_bar); it != occ.end()
			&& !walk_allows(it->second, [&](size_t x) {
				return !excepted(x); })) return false;
	} else if (!G.empty()) {
		// `c` guards the members holding all of `conjuncts(c̄)`, sought
		// along the shortest of their occurrence lists.
		occurrences* rarest = nullptr;
		for (tref g : G) {
			const auto it = occ.find(g);
			if (it == occ.end()) { rarest = nullptr; break; }
			if (!rarest || it->second.live < rarest->live)
				rarest = &it->second;
		}
		if (rarest != nullptr && !walk_allows(*rarest, [&](size_t x) {
			return std::ranges::all_of(G, [&](tref g) {
				return holds(x, g); }) && !excepted(x); })) return false;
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
		if (it->second.walk(dead(), [&](const std::pair<size_t, tref>& xp) {
			if (xp.first == e
				|| std::ranges::find(asked, xp) != asked.end()
				|| excepted(xp.first)) return false;
			if (asked.size() == absorb_occ_max) return true;
			asked.push_back(xp);
			return false;
		})) return false;
	}
	if (asked.empty()) return true;
	for (const auto& [x, p] : asked)
		if (const std::optional<trefs> Gp = guards<node>(p, current_parts());
			Gp && std::ranges::any_of(*Gp, [c](tref g) {
				return tau::subtree_equals(g, c); }))
		{
			s.refused[x].push_back_once(e);
			return false;
		}
	return true;
}

/// Adds @p x to @p batch unless it waits in the queue already.
template <NodeType node, bool conj>
void join_builder<node, conj>::result_pass::take(size_t x,
	std::vector<size_t>& batch)
{
	if (s2->queued[x]) return;
	s2->queued[x] = 1;
	batch.push_back(x);
}

/// The members whose drop @p x refused, at most `absorb_occ_max` live ones,
/// into @p batch: @p x left or changed.
template <NodeType node, bool conj>
void join_builder<node, conj>::result_pass::release(size_t x,
	std::vector<size_t>& batch)
{
	size_t walked = 0;
	s2->refused[x].walk(dead(), [&](size_t y) {
		if (walked++ == absorb_occ_max) return true;
		take(y, batch);
		return false;
	});
}

template <NodeType node, bool conj>
void join_builder<node, conj>::result_pass::enqueue(
	std::vector<size_t>& batch)
{
	std::ranges::sort(batch, [this](size_t x, size_t y) {
		return by_content(x, y); });
	s2->queue.insert(s2->queue.end(), batch.begin(), batch.end());
}

/// A changed or built member through the insert rules, then the re-queue in
/// content order: what it became, @p batch, and, when it is within
/// `guard_size_max`, the visited members whose ENV answers a HANDLE it
/// holds, at most `absorb_occ_max` live ones.
template <NodeType node, bool conj>
void join_builder<node, conj>::result_pass::reenter(tref m,
	std::vector<size_t>& batch)
{
	step2& s = *s2;
	s.changed = true;
	const size_t first = b.ms.size();
	if (b.insert(m)) return;
	const size_t end = b.ms.size();
	size_t walked = 0;
	for (size_t i = first; i < end; ++i) {
		if (!b.live[i]) continue;
		take(i, batch);
		for (tref h : s.handles[i]) {
			const auto it = s.env_members.find(h);
			if (it == s.env_members.end()) continue;
			it->second.walk(dead(), [&](size_t x) {
				if (walked == absorb_occ_max) return true;
				++walked;
				take(x, batch);
				return false;
			});
		}
	}
	enqueue(batch);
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
