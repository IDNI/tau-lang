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
 * needs.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__NORMALISERS__JOINS_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__NORMALISERS__JOINS_TMPL_H__
#include "joins.h"

#include <algorithm>
#include <cassert>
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

/**
 * @brief §3 the absorption pass of the result joins, `d ∧ (d ∨ e) = d`,
 * indexed the way SAT subsumption is.
 *
 * An occurrence index maps a part to the members holding it, built once per
 * pass. A member `d` looks for what it absorbs among the members of its
 * RAREST part alone, and absorbs `m′` — a member with strictly MORE parts —
 * iff `parts(d) ⊆ parts(m′)`, tested against the occurrence index: `p ∈
 * parts(m′)` iff `m′` occurs in `occ[p]`, which holds every member index in
 * ascending order, so membership is a binary search.
 *
 * `absorb_occ_max` (options.h) is the cost guard: a part occurring in more
 * members than the limit is no candidate key, so a member all of whose parts
 * exceed it stays unabsorbed. That costs precision, never soundness.
 *
 * Strictly more parts keeps the relation acyclic: two members with the same
 * part set never absorb each other. An already absorbed absorber is skipped —
 * by transitivity of ⊆ its own absorber absorbs whatever it would, and that
 * absorber's key passed the occurrence test too.
 */
template <NodeType node, bool conj>
trefs absorb(const trefs& ms) {
	using tau = tree<node>;
	if (ms.size() < 2) return ms;
	// Only a dual-connective member has more than one part, so without one
	// no member can hold another's parts strictly.
	constexpr auto dual = conj ? tau::wff_or : tau::wff_and;
	bool has_dual = false;
	for (tref m : ms) if (is_child<node>(m, dual)) { has_dual = true; break; }
	if (!has_dual) return ms;
	// The parts of every member, deduplicated, as a list (to iterate, for
	// an absorber) and as an occurrence index (to test, for an absorbed
	// candidate).
	std::vector<trefs> parts(ms.size());
	subtree_unordered_map<node, std::vector<size_t>> occ;
	for (size_t i = 0; i < ms.size(); ++i) {
		trefs& own = parts[i] = parts_of<node, conj>(ms[i]);
		// Deduplicated in place: occurrence lists grow in member order,
		// so a part repeated within this member already ends in `i`.
		size_t kept = 0;
		for (tref p : own) {
			std::vector<size_t>& o = occ[p];
			if (!o.empty() && o.back() == i) continue;
			o.push_back(i);
			own[kept++] = p;
		}
		own.resize(kept);
	}
	std::vector<bool> absorbed(ms.size(), false);
	for (size_t d = 0; d < ms.size(); ++d) {
		if (absorbed[d]) continue;
		const std::vector<size_t>* key = nullptr;
		for (tref p : parts[d]) {
			const std::vector<size_t>& o = occ.find(p)->second;
			if (!key || o.size() < key->size()) key = &o;
		}
		if (key == nullptr || key->size() > absorb_occ_max) continue;
		for (size_t m : *key) {
			if (m == d || absorbed[m]) continue;
			if (parts[m].size() <= parts[d].size()) continue;
			bool subset = true;
			for (tref p : parts[d]) {
				const std::vector<size_t>& o = occ.find(p)->second;
				if (!std::binary_search(o.begin(), o.end(), m)) {
					subset = false;
					break;
				}
			}
			if (subset) absorbed[m] = true;
		}
	}
	trefs survivors;
	survivors.reserve(ms.size());
	for (size_t i = 0; i < ms.size(); ++i)
		if (!absorbed[i]) survivors.push_back(ms[i]);
	return survivors;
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
	constexpr auto own = conj ? tau::wff_and : tau::wff_or;
	// Rule 3: a same-connective operand contributes its members. ONE level
	// is all there is to flatten — `members` applies associativity in both
	// nesting directions, so no member of the view is that connective
	// again — and the loop stops as soon as one of them decides.
	if (is_child<node>(r, own)) {
		for (tref m : members<node>(r)) if (insert_member(m)) break;
		return is_decided;
	}
	return insert_member(r);
}

template <NodeType node, bool conj>
bool join_builder<node, conj>::insert_member(tref m) {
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
	if (const auto [s, single] = detail::backed_sum<node>(m); s) {
		using th = term_handle<node>;
		const bool negated = is_negated_atom<node>(m);
		const auto [it, fresh] = sums.try_emplace(s, ms.size(), negated);
		if (!fresh) {
			const auto [at, was_negated] = it->second;
			if (was_negated != negated) return is_decided = true;
			// The content-first spelling stays, whatever the insertion order.
			if (tau::subtree_less(m, ms[at])) {
				present.erase(ms[at]);
				present.insert(m);
				ms[at] = m;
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
	}
	// Rule 6.
	ms.push_back(m);
	present.insert(m);
	return is_decided = meets_complement(m);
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

template <NodeType node, bool conj>
tref join_builder<node, conj>::result() {
	if (is_decided) return conj ? _F<node>() : _T<node>();
	if (ms.empty())  return conj ? _T<node>() : _F<node>();
	// A guard's `neg` group may have been completed after the guard.
	if (std::ranges::any_of(ms, [this](tref m) {
		return meets_complement(m); }))
	{
		is_decided = true;
		return conj ? _F<node>() : _T<node>();
	}
	trefs survivors = detail::absorb<node, conj>(ms);
	// The constructor sorts into content order, deduplicates and folds
	// left-nested through the hooked binary builder; a single survivor
	// comes back trimmed. That emission is what makes the join a function
	// of the member SET (§3, AC-canonicity).
	return conj ? canonical_and<node>(std::move(survivors))
		    : canonical_or<node>(std::move(survivors));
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
