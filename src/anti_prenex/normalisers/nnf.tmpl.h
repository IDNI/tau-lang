// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file nnf.tmpl.h
 * @brief Template implementations for nnf.h. nnf.h says what each function
 * means; the comments here say how it is built.
 *
 * What is reused: `push_negation_one_in<node, true, false>` for the cases
 * that are one level of the existing push (`¬¬`, the binders, the temporal
 * operators, the sugar connectives) — its binder cases pass
 * `calculate_quant_id = false` and its temporal cases dualise, so nothing
 * here re-implements them; `normalize_atomic_formula_operators` for
 * `NORMALIZE_OPERATORS`; the joins for every emission; `members`,
 * `complement_of`, `formula_size` and `neg_of`/`set_neg` (dag.h).
 *
 * What `down` builds is RAW: a `build_wff_or`/`build_wff_and` chain whose
 * members are still negations. The walk descends into it and normalises every
 * member, and `up` re-emits the finished junction through the join — together
 * the spec's `SIMPLIFIED_OR_JOIN(NEG(mⱼ) : j)`, without a second pass and
 * without building the join's result before its members are in NNF.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__NORMALISERS__NNF_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__NORMALISERS__NNF_TMPL_H__
#include "nnf.h"

#include <algorithm>
#include <cassert>
#include <map>
#include <optional>
#include <utility>
#include <vector>

// `push_negation_one_in`, `normalize_atomic_formula_operators` and the
// `MemorySlotPre` slots all come from this one header, which is what
// assembles them in the right order.
#include "normal_forms.h"

namespace idni::tau_lang::anti_prenexing {

namespace detail {

/// `¬m` for every member, in the member view's order.
template <NodeType node>
trefs negated_members(const trefs& ms) {
	trefs out;
	out.reserve(ms.size());
	for (tref m : ms) out.push_back(build_wff_neg<node>(m));
	return out;
}

/// §3 `GUARD_SPLIT`'s COMPLEMENT `p̄` of a part, or `nullptr` when `p` takes
/// no part: a literal always does, anything else within `guard_size_max`.
template <NodeType node>
tref split_complement(tref p) {
	using tau = tree<node>;
	if (is_literal<node>(p)) return complement_of<node>(p);
	if (is_child<node>(p, tau::wff_neg)) {
		const tref q = tau::trim2(p);
		return formula_size<node>(q) <= guard_size_max ? q : nullptr;
	}
	if (formula_size<node>(p) > guard_size_max) return nullptr;
	return canonically_factored_neg<node>(tau::trim_right_sibling(p));
}

/**
 * @brief §3 `GUARD_SPLIT(m₁, m₂)` over the two members' parts, or `nullptr`
 * (the spec's `⊥`).
 *
 * `GUARD_OF`'s match gives
 *
 *     (p ∧ ¬(P ∖ {p}))  ∨  (G ∧ ¬(Q ∖ G))       G = conjuncts(p̄)
 *
 * built raw like De Morgan's chain; the two remainders go through the ∧-join
 * here, as the factoring's residue does. Sorts `parts` in place.
 */
template <NodeType node>
tref guard_split(std::vector<trefs>& parts,
	const std::vector<subtree_unordered_set<node>>& in_part)
{
	using tau = tree<node>;
	const std::optional<guard_match> match = guard_of<node>(parts, in_part);
	if (!match) return nullptr;
	const auto& [p, P, Q, G] = *match;
	trefs rest_P;
	for (tref x : P) if (!tau::subtree_equals(x, p)) rest_P.push_back(x);
	const subtree_unordered_set<node> in_G(G.begin(), G.end());
	trefs rest_Q;
	for (tref x : Q) if (!in_G.contains(x)) rest_Q.push_back(x);
	trefs side = G;
	side.push_back(build_wff_neg<node>(simplified_and_join<node>(rest_Q)));
	return build_wff_or<node>(
		build_wff_and<node>(p, build_wff_neg<node>(
			simplified_and_join<node>(rest_P))),
		build_wff_and<node>(side));
}

/**
 * @brief §3 `NEG`'s FACTORED NEGATION of `⋁ⱼ mⱼ`, one level.
 *
 * `C = ⋂ⱼ parts(mⱼ)` over the members' conjuncts — the same PARTS the
 * ∨-join's absorption pass takes, so `parts_of<node, false>` (joins.tmpl.h)
 * is the one definition. `C = ∅` tries `GUARD_SPLIT` on two members and
 * otherwise falls back to De Morgan, a `wff_and` chain of the negated
 * members. Otherwise
 *
 *     ¬⋁ⱼ(C ∧ restⱼ)  =  ⋁_{c∈C} ¬c  ∨  ¬⋁ⱼ restⱼ
 *
 * which holds in any BA: the residue is assembled through the joins right
 * here (its members are already simplified, invariant 6), and the outer
 * disjunction is raw, for the walk to negate member by member. A member equal
 * to `C` leaves the empty ∧, which is `T`, so the residue join decides `T`
 * and its `¬` folds to `F` through the hooks and drops out of the chain.
 */
template <NodeType node>
tref factored_neg_of_disjunction(const trefs& ms) {
	std::vector<trefs> parts;
	std::vector<subtree_unordered_set<node>> in_part;
	parts.reserve(ms.size());
	in_part.reserve(ms.size());
	for (tref m : ms) {
		trefs p = parts_of<node, false>(m);
		in_part.emplace_back(p.begin(), p.end());
		parts.push_back(std::move(p));
	}
	// `shared` doubles as C's membership test below and as the duplicate
	// guard here: a raw input member may spell the same conjunct twice.
	subtree_unordered_set<node> shared;
	trefs C;
	for (tref p : parts.front()) {
		if (shared.contains(p)) continue;
		bool in_all = true;
		for (size_t j = 1; j < ms.size() && in_all; ++j)
			in_all = in_part[j].contains(p);
		if (in_all) C.push_back(p), shared.insert(p);
	}
	if (C.empty()) {
		if (ms.size() == 2)
			if (const tref r = guard_split<node>(parts, in_part)) return r;
		return build_wff_and<node>(negated_members<node>(ms));
	}
	trefs residues;
	residues.reserve(ms.size());
	for (size_t j = 0; j < ms.size(); ++j) {
		trefs rest;
		for (tref p : parts[j])
			if (!shared.contains(p)) rest.push_back(p);
		residues.push_back(simplified_and_join<node>(rest));
	}
	const tref rests = simplified_or_join<node>(residues);
	trefs out;
	out.reserve(C.size() + 1);
	for (tref c : C) out.push_back(build_wff_neg<node>(c));
	out.push_back(build_wff_neg<node>(rests));
	return build_wff_or<node>(out);
}

/// §3 `TO_NNF`'s `down`: ONE negation rewritten at the node it stands on, the
/// result handed back for the walk to descend into. Every other node is
/// returned unchanged — the traversal itself rebuilds the binders and the
/// temporal operators over their normalised bodies.
template <NodeType node>
tref nnf_down(tref n) {
	using tau = tree<node>;
	if (!is_child<node>(n, tau::wff_neg)) return n;
	const tref psi = tau::trim2(n);
	// `neg(ψ)` IS the NNF of `¬ψ` (§1), so a hit ends this subtree: the
	// walk descends into a formula that is already normalised.
	if (const tref hit = neg_of<node>(psi); hit != nullptr) return hit;
	// The disequation conversion's own spelling, so a guard's `neg` meets
	// its other case (§3).
	if (const tref c = single_atom_complement<node>(psi)) return c;
	tref r;
	// A chain handed to the walk is raw: the n-ary builder folds left
	// through the hooks (the neutral seed folds away on the first step),
	// neither sorting nor deduplicating — that is `up`'s join, once the
	// members are normalised.
	if (is_child<node>(psi, tau::wff_and))
		r = build_wff_or<node>(
			negated_members<node>(members<node>(psi)));
	else if (is_child<node>(psi, tau::wff_or))
		r = factored_neg_of_disjunction<node>(members<node>(psi));
	// The rest is one level of the existing push: `¬¬` folds, a binder
	// flips (never renaming — its builders pass `calculate_quant_id =
	// false`), `always` / `sometimes` dualise, a sugar connective
	// dualises. With `fuse_atoms = false` any other ATOM comes back
	// unchanged, which is invariant 4: no `bf_neq`, no negated or mirrored
	// order operator is ever built here. A reference falls through the same
	// way.
	else r = push_negation_one_in<node, true, false>(n);
	// The walk descends below what `down` returns but never rewrites it, so
	// a rewrite that folds to a lone negation (a factoring left with one
	// `¬c`) is rewritten here; its operand is a strict part of `ψ`.
	return r != n && is_child<node>(r, tau::wff_neg) ? nnf_down<node>(r) : r;
}

/// §3 `TO_NNF`'s `up`: every `wff_and`/`wff_or` the walk closes re-emitted
/// through the matching join over its normalised members, whether or not it
/// changed (nnf.h says why). Anything else comes back as it stands, a term
/// node included: the descent stops at a term, but `up` still sees it.
template <NodeType node>
tref nnf_up(tref r) {
	using tau = tree<node>;
	if (is_child<node>(r, tau::wff_and))
		return simplified_and_join<node>(members<node>(r));
	if (is_child<node>(r, tau::wff_or))
		return simplified_or_join<node>(trefs{ r });
	return r;
}

} // namespace detail

template <NodeType node>
tref to_canonically_factored_nnf(tref phi) {
	DBG(assert(phi != nullptr);)
	auto down = [](tref n) { return detail::nnf_down<node>(n); };
	auto up = [](tref n) { return detail::nnf_up<node>(n); };
	// The slot is this pass's own: `push_negation_in_m` would hand back
	// the fused normalisation of the other pass (invariant 4).
	return pre_order<node>(phi)
		.template apply_unique_pure<MemorySlotPre::factored_nnf_m>(
			down, while_is_formula<node>, up);
}

template <NodeType node>
tref canonically_factored_neg(tref psi) {
	DBG(assert(psi != nullptr);)
	if (const tref hit = neg_of<node>(psi); hit != nullptr) return hit;
	// A nested NEG reaching its own `ψ` would be a cycle: §8's termination
	// argument rules it out, and this catches it if it ever happens.
	DBG(thread_local subtree_unordered_set<node> in_progress;)
	DBG(assert(!in_progress.contains(psi));)
	DBG(in_progress.insert(psi);)
	DBG(struct leave { tref p; ~leave() { in_progress.erase(p); } }
		on_exit{ psi };)
	// `build_wff_neg` folds `¬¬ψ′` and the two constants through the hooks
	// before the walk starts, so the walk gets `TO_NNF(¬ψ)`. This call is
	// the first demand for `neg(ψ)`, so it fills the slot.
	const tref negated = to_canonically_factored_nnf<node>(
		build_wff_neg<node>(psi));
	set_neg<node>(psi, negated);
	return negated;
}

template <NodeType node>
bool holds_fused_operator(tref phi) {
	using tau = tree<node>;
	return tau::get(phi).find_top([](tref m) {
		const auto& t = tau::get(m);
		return t.is(tau::bf_neq) || t.is(tau::bf_nlt)
			|| t.is(tau::bf_nlteq) || t.is(tau::bf_gt)
			|| t.is(tau::bf_gteq) || t.is(tau::bf_ngt)
			|| t.is(tau::bf_ngteq);
	}) != nullptr;
}

template <NodeType node>
tref guard_neg(tref m) {
	if (!is_guard<node>(m)) return nullptr;
	return canonically_factored_neg<node>(tree<node>::trim_right_sibling(m));
}

template <NodeType node>
std::optional<trefs> guards(tref p, const subtree_unordered_set<node>& Q) {
	const tref p_bar = detail::split_complement<node>(p);
	if (p_bar == nullptr) return std::nullopt;
	trefs G = detail::parts_of<node, false>(p_bar);
	if (!std::ranges::all_of(G, [&Q](tref g) { return Q.contains(g); }))
		return std::nullopt;
	return G;
}

template <NodeType node>
std::optional<guard_match> guard_of(std::vector<trefs>& parts,
	const std::vector<subtree_unordered_set<node>>& in_part)
{
	using tau = tree<node>;
	for (trefs& P : parts) std::sort(P.begin(), P.end(), tau::subtree_less);
	for (size_t i = 0; i < 2; ++i)
		for (tref p : parts[i])
			if (std::optional<trefs> G = guards<node>(p, in_part[1 - i]))
				return guard_match{ p, parts[i], parts[1 - i],
					std::move(*G) };
	return std::nullopt;
}

template <NodeType node>
tref normalize_operators(tref phi) {
	DBG(assert(phi != nullptr);)
	return normalize_atomic_formula_operators<node, true, true>(phi);
}

template <NodeType node>
tref one_order_of_sides(tref phi) {
	using tau = tree<node>;
	DBG(assert(phi != nullptr);)
	// Symmetry holds in every type. A mirror needs no diagram, even
	// when either side alone would exhaust the table.
	subtree_unordered_set<node> met;
	subtree_unordered_map<node, tref> same;
	trefs equations;
	auto collect = [&](tref n) {
		const tau& t = tau::get(n);
		if (!t.child_is(tau::bf_eq)) return true;
		const tref sides[] = { t[0].second(), t[0].first() };
		const tref eq = tau::get_raw(t[0].value, sides, 2);
		const tref mirror = tau::get_raw(t.value, &eq, 1);
		if (met.contains(mirror) && !tau::subtree_equals(mirror, n))
			same.emplace(n, mirror);
		else if (met.insert(n).second) equations.push_back(n);
		return false;
	};
	auto up = [](tref) {};
	pre_order<node>(phi).visit_unique(collect, while_is_formula<node>, up);

	// Keep the names in scope and the stream offsets unchanged, even for
	// an inessential input. With no variables the keys are the calls.
	// Both lists are already in content order. Keep the equations in
	// encounter order within each list, skipping singletons altogether.
	auto less = [](const trefs& a, const trefs& b) {
		return std::ranges::lexicographical_compare(a, b, subtree_less<node>{});
	};
	std::map<trefs, trefs, decltype(less)> groups;
	if (equations.size() > 1)
		for (tref n : equations)
			groups[get_free_vars_or_refs<node>(n)].push_back(n);
	for (const auto& [names, group] : groups) {
		if (group.size() == 1) continue;
		std::map<size_t, equation_index<node>> diagrams;
		for (tref n : group) {
			const size_t type = tau::get(n)[0][0].get_ba_type();
			if (!type || !pack_owner_index<node>(type)
				|| !boolean_folds_allowed<node>(type)) continue;
			auto& index = diagrams[type];
			const auto root = index.read(n, type);
			if (!root) continue;
			const auto [it, fresh] = index.first.try_emplace(*root, n);
			if (!fresh) same.emplace(n, tau::trim_right_sibling(it->second));
		}
	}
	if (same.empty()) return phi;
	auto as_met = [&same](tref n) {
		// At most two steps. The first spelling of a mirrored pair
		// may itself have met an earlier equation at the same root.
		for (auto it = same.find(n); it != same.end(); it = same.find(n))
			n = it->second;
		return n;
	};
	return pre_order<node>(phi).apply_unique(as_met, while_is_formula<node>);
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__NORMALISERS__NNF_TMPL_H__
