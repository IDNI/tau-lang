// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file decompose.tmpl.h
 * @brief Template implementations for decompose.h. decompose.h says what each
 * procedure means; the comments here say how it is built.
 *
 * The pieces come from the files below: `members`, `formula_size`,
 * `fv_intersect`, `without`, `concat`, `complement_of` and the literal shapes
 * (foundations/dag.h) for the census, the licence and the arms, `literal_key`
 * (heuristics/syntactic_path_simplification.h) for the census's keys, `has_atom`
 * and `subst_atom` (foundations/subst.h) for the touched region and its
 * cofactors, `term_of` (foundations/terms.h) with `cof_pin`
 * (witness/witness.h) for the pin and `subst_var` (foundations/subst.h) for
 * its arm, `guard_neg` (normalisers/nnf.h) for the guard units,
 * `fold_decided` (push/expand.h) for the probe, `prio_of`
 * (foundations/ctx.h) for the innermost-first order, the result joins
 * (normalisers/joins.h) for every assembly, `simplify` and the width guard
 * (normalisers/simplify.h) at the arm edge and the pin, `call_should_stop`
 * (foundations/ctx.h) per arm pushed with `rewrap` (foundations/prims.h) for
 * its exit, and `push_block` — the hub, `push/push_block.h` — for every arm.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__PUSH__DECOMPOSE_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__PUSH__DECOMPOSE_TMPL_H__
#include "decompose.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <utility>
#include <vector>

namespace idni::tau_lang::anti_prenexing {

namespace decompose_detail {

/// §6 the census's signed coverage of one atom at member tops.
struct coverage {
	size_t pos = 0, neg = 0;
};

/// §6 the number of census candidates the licence tries.
inline constexpr size_t census_top = 3;

/// §6 THE LICENCE: arms of size @p arms may replace a region of size
/// @p region when `arms ≤ region + region/4`, multiplied out by 4.
inline bool licensed(size_t arms, size_t region) {
	return 4 * arms <= 5 * region;
}

/// §6 a JUNCTION a guard unit may occur in: a disjunctive conjunct of `ψ`,
/// or one of its ∧-members, with its members as a list and by content.
template <NodeType node>
struct guard_junction {
	bool conj = false;
	size_t conjunct = 0;
	tref m = nullptr;
	trefs ms;
	subtree_unordered_set<node> has;
};

/// `u` occurs in `j` as a member or, spelled with `j`'s connective, as a
/// group of its members.
template <NodeType node>
bool guard_occurs(tref u, const guard_junction<node>& j) {
	using tau = tree<node>;
	if (!is_child<node>(u, j.conj ? tau::wff_and : tau::wff_or))
		return j.has.contains(u);
	for (tref p : members<node>(u)) if (!j.has.contains(p)) return false;
	return true;
}

/// `j`'s members without those of the occurrence `u`.
template <NodeType node>
trefs guard_remove(tref u, const guard_junction<node>& j) {
	using tau = tree<node>;
	subtree_unordered_set<node> out;
	if (is_child<node>(u, j.conj ? tau::wff_and : tau::wff_or))
		for (tref p : members<node>(u)) out.insert(p);
	else out.insert(u);
	trefs rest;
	for (tref p : j.ms) if (!out.contains(p)) rest.push_back(p);
	return rest;
}

} // namespace decompose_detail

// --- TRY_DECOMPOSE ------------------------------------------------------------------

template <NodeType node>
std::optional<tref> try_decompose(tref psi, const block& X, ctx<node>& c) {
	using namespace decompose_detail;
	using tau = tree<node>;
	DBG(assert(psi != nullptr && !X.empty());)
	DBG(assert(is_child<node>(psi, tau::wff_and));)
	const trefs cs = members<node>(psi);

	// THE CENSUS, one pass over the member tops of the disjunctive
	// conjuncts; an ∧-member's literal conjuncts count, one level deep, as a
	// disjunct that is a conjunction holds its case atoms there. A literal
	// counts under its KEY (§1), so `h = 0` and `h = 1` are one atom.
	subtree_map<node, coverage> census;
	auto count = [&census](tref l) {
		if (!is_literal<node>(l)) return;
		const canon_t key = literal_key<node>(l);
		coverage& k = census[key.key];
		++(key.flipped ? k.neg : k.pos);
	};
	for (tref s : cs) {
		if (!is_child<node>(s, tau::wff_or)) continue;
		for (tref m : members<node>(s)) {
			if (!is_child<node>(m, tau::wff_and)) count(m);
			else for (tref l : members<node>(m)) count(l);
		}
	}
	std::vector<std::pair<tref, coverage>> ranked;
	for (const auto& [a, k] : census)
		if (k.pos > 0 && k.neg > 0) ranked.emplace_back(a, k);
	if (ranked.empty()) return try_guard_split<node>(cs, X, c);
	// The rank only orders the tries; the licence decides.
	const size_t n = std::min(census_top, ranked.size());
	std::partial_sort(ranked.begin(),
		ranked.begin() + static_cast<std::ptrdiff_t>(n), ranked.end(),
		[](const std::pair<tref, coverage>& l,
			const std::pair<tref, coverage>& r)
		{
			const size_t lt = l.second.pos + l.second.neg;
			const size_t rt = r.second.pos + r.second.neg;
			if (lt != rt) return lt > rt;
			const size_t lw = std::min(l.second.pos, l.second.neg);
			const size_t rw = std::min(r.second.pos, r.second.neg);
			if (lw != rw) return lw > rw;
			return tau::subtree_less(l.first, r.first);
		});
	// A census key may be a chain member, which carries its right sibling.
	trefs cands;
	cands.reserve(n);
	for (size_t i = 0; i < n; ++i)
		cands.push_back(tau::trim_right_sibling(ranked[i].first));

	// PROBE FIRST. The wrapper narrows `X` to what the folded body holds.
	for (tref a : cands)
		if (!fold_decided<node>({ a }, X, c))
			return push_block<node>(simplify<node>(
				subst_atom<node>(psi, a, false), regime::backed, c.P),
				X, c);

	// THE LICENCE on BUILT cofactors of the touched region,
	// `Σ|m[a ↦ T]| + |m[a ↦ F]| ≤ Σ|m| + Σ|m|/4`: the untouched conjuncts
	// are one shared subtree in both arms.
	for (tref a : cands) {
		trefs on_T, on_F, untouched;
		size_t lhs = 0, rhs = 0;
		for (tref m : cs) {
			if (!has_atom<node>(m, a)) {
				untouched.push_back(m);
				continue;
			}
			on_T.push_back(subst_atom<node>(m, a, true));
			on_F.push_back(subst_atom<node>(m, a, false));
			rhs += formula_size<node>(m);
			lhs += formula_size<node>(on_T.back())
				+ formula_size<node>(on_F.back());
		}
		if (!licensed(lhs, rhs)) continue;
		return decompose_arms<node>(a,
			simplified_and_join<node>(concat(on_T, untouched)),
			simplified_and_join<node>(concat(on_F, untouched)),
			X, c);
	}
	return try_guard_split<node>(cs, X, c);
}

// --- TRY_GUARD_SPLIT ----------------------------------------------------------------

template <NodeType node>
std::optional<tref> try_guard_split(const trefs& cs, const block& X,
	ctx<node>& c)
{
	using namespace decompose_detail;
	using tau = tree<node>;
	// A one-literal group is the atom census's.
	auto compound = [](const trefs& free) {
		return free.size() > 1
			|| (free.size() == 1 && !is_literal<node>(free[0]));
	};
	// The junctions, the cases of a conjunct before the conjunct itself,
	// and the units, in content order so that a tie goes to the first.
	std::vector<guard_junction<node>> js;
	subtree_set<node> units;
	for (size_t i = 0; i < cs.size(); ++i) {
		if (!is_child<node>(cs[i], tau::wff_or)) continue;
		guard_junction<node> top{ false, i, cs[i], {}, {} };
		trefs free;
		for (tref m : members<node>(cs[i])) {
			top.ms.push_back(m), top.has.insert(m);
			if (!fv_meets<node>(m, X)) {
				free.push_back(m);
				if (!is_literal<node>(m)) units.insert(m);
				continue;
			}
			if (!is_child<node>(m, tau::wff_and)) continue;
			guard_junction<node> cj{ true, i, m, {}, {} };
			trefs f;
			for (tref e : members<node>(m)) {
				cj.ms.push_back(e), cj.has.insert(e);
				if (fv_meets<node>(e, X)) continue;
				f.push_back(e);
				if (!is_literal<node>(e)) units.insert(e);
			}
			if (compound(f) && f.size() < cj.ms.size())
				units.insert(simplified_and_join<node>(f));
			js.push_back(std::move(cj));
		}
		if (compound(free) && free.size() < top.ms.size())
			units.insert(simplified_or_join<node>(free));
		js.push_back(std::move(top));
	}
	tref best = nullptr, best_neg = nullptr;
	size_t best_cover = 0, best_weak = 0;
	for (tref g : units) {
		const tref ng = guard_neg<node>(g);
		if (ng == nullptr) continue;
		size_t pos = 0, neg = 0;
		for (const guard_junction<node>& j : js) {
			if (guard_occurs<node>(g, j)) ++pos;
			else if (guard_occurs<node>(ng, j)) ++neg;
		}
		if (pos == 0 || neg == 0) continue;
		const size_t cover = pos + neg, weak = std::min(pos, neg);
		if (best == nullptr || cover > best_cover
			|| (cover == best_cover && weak > best_weak))
			best = g, best_neg = ng, best_cover = cover,
			best_weak = weak;
	}
	if (best == nullptr) return std::nullopt;
	// `ψ[best ↦ v]` per conjunct: a case holding the unit or its `neg`
	// becomes `F` in one arm and loses the group in the other, then the
	// conjunct itself the same way, with its cases replaced.
	trefs on_T, on_F;
	size_t touched_arms = 0, touched = 0, copied = 0;
	size_t k = 0;
	for (size_t i = 0; i < cs.size(); ++i) {
		if (k == js.size() || js[k].conjunct != i) {
			on_T.push_back(cs[i]), on_F.push_back(cs[i]);
			continue;
		}
		subtree_unordered_map<node, std::pair<tref, tref>> cases;
		for (; js[k].conj; ++k) {
			const guard_junction<node>& j = js[k];
			if (guard_occurs<node>(best, j)) cases.emplace(j.m,
				std::pair{ simplified_and_join<node>(
					guard_remove<node>(best, j)), _F<node>() });
			else if (guard_occurs<node>(best_neg, j)) cases.emplace(j.m,
				std::pair{ _F<node>(), simplified_and_join<node>(
					guard_remove<node>(best_neg, j)) });
		}
		const guard_junction<node>& top = js[k++];
		const bool holds = guard_occurs<node>(best, top);
		const bool holds_neg = !holds && guard_occurs<node>(best_neg, top);
		for (const bool v : { true, false }) {
			trefs ms;
			if (holds) {
				if (v) continue;
				ms = guard_remove<node>(best, top);
			} else if (holds_neg) {
				if (!v) continue;
				ms = guard_remove<node>(best_neg, top);
			} else ms = top.ms;
			for (tref& m : ms)
				if (const auto it = cases.find(m); it != cases.end())
					m = v ? it->second.first : it->second.second;
			(v ? on_T : on_F).push_back(simplified_or_join<node>(ms));
		}
		// Copied when both arms rebuild it unchanged, its cases included;
		// by content, since `cs[i]` may carry its right sibling.
		if (!holds && !holds_neg && tau::subtree_equals(on_T.back(), cs[i])
			&& tau::subtree_equals(on_F.back(), cs[i]))
		{
			copied += formula_size<node>(cs[i]);
			continue;
		}
		touched += formula_size<node>(cs[i]);
		if (!holds) touched_arms += formula_size<node>(on_T.back());
		if (!holds_neg) touched_arms += formula_size<node>(on_F.back());
	}
	// TRY_DECOMPOSE's licence with the copied conjuncts counted once per arm.
	// With one block variable EXPAND cannot settle anything first, so a
	// refused split comes back in every case and nests EXPANDs.
	if (X.size() >= 2 && copied > 0
		&& !licensed(touched_arms + 2 * copied, touched + copied))
		return std::nullopt;
	return decompose_arms<node>(best, simplified_and_join<node>(on_T),
		simplified_and_join<node>(on_F), X, c, best_neg);
}

// --- DECOMPOSE_ARMS -----------------------------------------------------------------

template <NodeType node>
tref decompose_arms(tref a, tref C_T, tref C_F, const block& X, ctx<node>& c,
	tref na)
{
	using tau = tree<node>;
	DBG(assert(a != nullptr && C_T != nullptr && C_F != nullptr);)
	DBG(assert(!X.empty() && (is_atomic_fm<node>(a) || na != nullptr));)
	a = tau::trim_right_sibling(a);

	// A pin's T-arm keeps its guard, substituted into the residual
	// `p = 0`, and loses the binder.
	const tref guarded = simplified_and_join<node>({ a, C_T });

	// THE PIN, the innermost block variable first (§1 `prio`), passing the
	// width guard over the T-arm (§3). An order atom is no equation, and
	// `term_of` is asked of an equation alone.
	tref x = nullptr, w = nullptr;
	if (is_child<node>(a, tau::bf_eq)) {
		block vs = fv_intersect<node>(
			term_of<node>(a, regime::backed), X);
		std::ranges::sort(vs, [&c](tref l, tref r) {
			return prio_of<node>(l, c) > prio_of<node>(r, c); });
		for (tref v : vs) {
			const std::optional<pin<node>> p = cof_pin<node>(a, v);
			if (!p) continue;
			// The step guard, then the width guard (§3).
			if (held_at_other_steps<node>(guarded, v)
				&& witness_depends_on_step<node>(p->witness))
					continue;
			const width_guard<node> g(v, p->witness);
			if (g.arithmetic
				&& !g.admits(atoms_mentioning<node>(guarded, v), a))
					continue;
			x = v, w = p->witness;
			break;
		}
	}
	const tref guarded_neg = simplified_and_join<node>({
		na != nullptr ? na : complement_of<node>(a), C_F });
	// Each arm with the formula it was rewritten from.
	struct arm { tref phi; block Y; tref before; };
	std::array<arm, 2> arms{{
		x == nullptr ? arm{ guarded, X, guarded }
			: arm{ subst_var<node>(guarded, x, w, regime::backed),
				without<node>(X, { x }), guarded },
		{ guarded_neg, X, guarded_neg } }};
	// Smaller first, the T-arm on a tie: `∃`'s `T` short-circuit leaves the
	// other arm unpushed.
	if (formula_size<node>(arms[1].phi)
		< formula_size<node>(arms[0].phi)) std::swap(arms[0], arms[1]);

	join_builder<node, false> acc;
	for (const auto& [phi, Y, before] : arms) {
		tref r = decide_closed_units<node>(
			simplify<node>(phi, regime::backed, c.P), before, c);
		// An arm folded to a constant is no case, and is inserted as it
		// stands.
		if (!tau::get(r).equals_T() && !tau::get(r).equals_F()) {
			// Work multiplies per arm, so the check point is here
			// (§3).
			if (call_should_stop<node>())
				return rewrap<node>(simplified_or_join<node>(
					{ guarded, guarded_neg }), X);
			r = push_block<node>(r, Y, c);
		}
		if (acc.insert(r)) break;
	}
	return acc.result();
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__PUSH__DECOMPOSE_TMPL_H__
