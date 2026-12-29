// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__TEMPORAL_WALK_H__
#define __IDNI__TAU__TEMPORAL_WALK_H__

#include "normal_forms.h"
#include "backends/bdds/data_bdd.h"

namespace idni::tau_lang {

// Walk the products of a temporal conjunction whose units start together.
// False stops at the caller's request. Nullopt, always before the first
// callback, leaves the ordered reductions to temporal_layer_to_dnf.
// emit gets a second argument saying the product is final: no merging
// or reordering remains, and the optional pair test has run on the way.
//
// The diagram tests membership in a product, not truth on a trace. A || B
// must give A, B in that order, never A, !A && B. Select both sides of &&
// and exactly one side of ||, leaving all occurrences on the other side
// unselected. The selections form an antichain, even after deleting clashes.
// Thus no variable is free on a path to T and high first gives the order
// of distribution, left operand slowest.
template <NodeType node>
std::optional<bool> walk_temporal_products(tref fm, const auto& emit,
	const std::function<bool(tref, tref)>& clash)
{
	using tau = tree<node>;
	using id = data_bdd::id;
	const auto& t = tau::get(fm);
	if (!t.child_is(tau::wff_and)) return {};
	const tref l = t[0].first(), r = t[0].second();
	// Look for a choice on the temporal layer only.
	bool choice = false;
	auto find_choice = [&](tref n) {
		const auto& x = tau::get(n);
		choice |= x.child_is(tau::wff_or);
		return !choice && (x.is(tau::wff_and) || x.child_is(tau::wff_and));
	};
	pre_order<node>(fm).visit_unique(find_choice);
	if (!choice) return {};

	// Each operand reads each key once. Thus none of its products can
	// absorb or resolve another. Across the two operands allow opposite
	// signs only. Two surviving products differing on just one side
	// still have incomparable supports (a shared literal on the other
	// side would be a clash). If both sides differ, each contributes
	// at least one private literal, so containment would need at least
	// two sign changes. Neither join_paths nor resolving_paths can act.
	data_bdd bdd{ size_t{1} << 16, size_t{1} << 17 };
	trefs units;
	subtree_unordered_map<node, id> last;
	size_t split = 0;
	std::vector<id> key;
	id allowed = data_bdd::T;
	bool flat = true;
	struct masks { id take, none; size_t always; };
	// Bound the depth of both this descent and data_bdd::apply. Filling
	// either table or reaching the bound changes no answer.
	constexpr size_t bound = 256;
	auto read = [&](auto& self, tref f, size_t depth) -> std::optional<masks> {
		if (depth == bound || units.size() == bound || bdd.full) return {};
		const auto& x = tau::get(f);
		const bool meet = x.child_is(tau::wff_and);
		if (meet || x.child_is(tau::wff_or)) {
			auto a = self(self, x[0].first(), depth + 1);
			if (!a) return {};
			auto b = self(self, x[0].second(), depth + 1);
			if (!b) return {};
			const id none = bdd.conj(a->none, b->none);
			if (meet) return masks{ bdd.conj(a->take, b->take),
				none, a->always + b->always };
			const id lhs = bdd.conj(a->take, b->none);
			const id rhs = bdd.conj(a->none, b->take);
			return masks{ bdd.disj(lhs, rhs), none,
				std::max(a->always, b->always) };
		}
		const bool neg = x.child_is(tau::wff_sometimes);
		if (!neg && !x.child_is(tau::wff_always)) return {};
		if (tau::get(tau::trim2(f)).find_top(is_temporal_quantifier<node>))
			flat = false;
		// Reducing below the root must also leave the spelling alone.
		f = tau::trim_right_sibling(f);
		auto lit = reduction_literals<node>(f);
		if (!lit.has_value()) return {};
		const tref p = lit.value();
		if (neg != tau::get(p).child_is(tau::wff_neg)) return {};
		const tref atom = neg ? tau::trim2(p) : p;
		if (!tau::get(atom).child_is(tau::wff_always)
			|| tau::get(push_negation_in<node>(not_equal_to_unequal<node>(p))) != x)
			return {};
		const id i = static_cast<id>(units.size());
		const auto [it, fresh] = last.emplace(atom, i);
		key.push_back(it->second);
		if (!fresh) {
			const id j = it->second;
			if (j >= split || tau::get(units[j]).child_is(tau::wff_sometimes) == neg)
				return {};
			it->second = i;
			// A pair of singletons could fold before reduce numbers
			// the variables. A product with a conjunctive side cannot.
			if (!tau::get(l).child_is(tau::wff_and)
				&& !tau::get(r).child_is(tau::wff_and)) return {};
			const id both = bdd.conj(bdd.var(j), bdd.var(i));
			allowed = bdd.conj(allowed, bdd.neg(both));
		}
		units.push_back(f);
		return masks{ bdd.var(i), bdd.var(i, false), neg ? 0u : 1u };
	};
	auto a = read(read, l, 0);
	if (!a) return {};
	split = units.size();
	auto b = read(read, r, 0);
	if (!b || bdd.full) return {};
	const id products = bdd.conj(a->take, b->take);
	if (bdd.full) return {};
	const id live = bdd.conj(products, allowed);
	if (bdd.full) return {};
	if (live == data_bdd::F) return true;

	// With one always at most there is nothing to merge. With no
	// discarded products the final reduce sees the same first appearances.
	const bool final = flat && allowed == data_bdd::T
		&& a->always + b->always <= 1;
	// select_top numbers a key on its first appearance in the products
	// BEFORE clause_to_vector drops clashes. Reordering a clause by that
	// order never changes first appearances. each_node visits high first.
	std::vector<id> order;
	std::vector<bool> seen(units.size());
	bdd.each_node(products, [&](const data_bdd::nd& x) {
		const id k = key[x.var];
		if (x.hi != data_bdd::F && !seen[k])
			seen[k] = true, order.push_back(k);
	});
	trefs selected(units.size()), clause;
	// A refused pair rules out every suffix on this path and every
	// later path holding it. Keep the table local to this normalization.
	const size_t count = units.size();
	std::vector<signed char> pairs;
	if (final && clash && a->always + b->always)
		pairs.resize(count * count);
	auto accepts = [&](id i) {
		if (pairs.empty()) return true;
		const bool aw = tau::get(units[i]).child_is(tau::wff_always);
		for (id j = 0; j < i; ++j) {
			if (!selected[j] || aw == tau::get(selected[j]).child_is(tau::wff_always))
				continue;
			auto& ok = pairs[i * count + j];
			if (!ok) ok = clash(units[aw ? i : j], units[aw ? j : i]) ? -1 : 1;
			if (ok < 0) return false;
		}
		return true;
	};
	auto walk = [&](auto& self, id n) -> bool {
		if (n == data_bdd::F) return true;
		poll_limits();
		if (n == data_bdd::T) {
			clause.clear();
			for (id k : order) if (selected[k]) clause.push_back(selected[k]);
			return emit(clause, final);
		}
		const auto& x = bdd.nodes[n];
		if (x.hi != data_bdd::F && accepts(x.var)) {
			selected[key[x.var]] = units[x.var];
			if (!self(self, x.hi)) return false;
			selected[key[x.var]] = nullptr;
		}
		return self(self, x.lo);
	};
	return walk(walk, live);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__TEMPORAL_WALK_H__
