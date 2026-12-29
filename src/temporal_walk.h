// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__TEMPORAL_WALK_H__
#define __IDNI__TAU__TEMPORAL_WALK_H__

#include "normal_forms.h"
#include "product_walk.h"

#include <map>
#include <unordered_map>

namespace idni::tau_lang {

// Walks the products of a conjunction of always and sometimes literals that
// holds at least one disjunction, without building its DNF. It gives @p emit
// each product that holds no literal beside its opposite and, when the walk is
// final, that @p clash passes. With each product it passes whether the walk is
// final (the same flag for all products).
// False stops at the caller's request. Nullopt, always before the first
// callback, leaves the ordered reductions to temporal_layer_to_dnf.
// A final product needs no merging or reordering and has passed clash.
template <NodeType node>
std::optional<bool> walk_temporal_products(tref fm, const auto& emit,
	const std::function<bool(tref, tref)>& clash)
{
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	if (!t.child_is(tau::wff_and)) return {};
	auto through_and = [](tref, tref parent) {
		return !parent || tau::get(parent).is(tau::wff_and)
			|| tau::get(parent).child_is(tau::wff_and);
	};
	if (!any_node<node>(fm, is_child<node>(tau::wff_or), through_and)) return {};

	// reduce numbers a key by its first appearance in the DNF (select_top),
	// clashing products included; the walk numbers keys in the same order.
	// Read the first product, deferring the right
	// sides of choices, last choice first. Thus X && Y gives first(X),
	// all of Y, then the rest of X. A deferred side is read just once.
	struct part {
		tref f;
		bool right; // inside the right operand of the root
		product_step step = product_step::taken;
		// first child, or the key of a literal; the most always literals one
		// product of this part holds
		size_t index = 0, always = 0;
	};
	std::vector<part> parts{ {fm, false} };
	std::vector<size_t> todo{0}, later;
	subtree_unordered_map<node, size_t> seen;
	bool final = true;
	while (!todo.empty() || !later.empty()) {
		poll_limits();
		auto& work = todo.empty() ? later : todo;
		const size_t i = work.back();
		work.pop_back();
		auto& p = parts[i];
		const auto& x = tau::get(p.f);
		const bool meet = x.child_is(tau::wff_and);
		if (meet || x.child_is(tau::wff_or)) {
			p.step = meet ? product_step::both : product_step::either;
			p.index = parts.size();
			(meet ? todo : later).push_back(p.index + 1);
			todo.push_back(p.index);
			const bool right = p.right;
			parts.push_back({x[0].first(), right});
			parts.push_back({x[0].second(), i == 0 || right});
			continue;
		}
		const bool neg = x.child_is(tau::wff_sometimes);
		if (!neg && !x.child_is(tau::wff_always)) return {};
		p.always = !neg;
		if (tau::get(tau::trim2(p.f)).find_top(is_temporal_quantifier<node>))
			final = false;
		// A literal is taken only when reduce reads it as written: its
		// reduction literal, spelled back, gives it again.
		p.f = tau::trim_right_sibling(p.f);
		auto lit = reduction_literals<node>(p.f);
		if (!lit.has_value()) return {};
		const tref l = lit.value();
		if (neg != tau::get(l).child_is(tau::wff_neg)) return {};
		const tref atom = neg ? tau::trim2(l) : l;
		if (!tau::get(atom).child_is(tau::wff_always)
			|| tau::get(push_negation_in<node>(not_equal_to_unequal<node>(l))) != x)
			return {};

		// A key is taken at most once in each operand of the root, in both
		// only with opposite signs, and then only when one operand of the
		// root is a conjunction (two lone literals could fold before reduce
		// numbers them); otherwise nullopt. So the products that remain can
		// neither absorb nor resolve each other.
		p.index = seen.size();
		const auto [it, fresh] = seen.emplace(atom, i);
		if (!fresh) {
			const size_t j = std::exchange(it->second, SIZE_MAX);
			if (j == SIZE_MAX || parts[j].right == p.right
				|| parts[j].always == p.always
				|| (!t[0][0].child_is(tau::wff_and)
					&& !t[0][1].child_is(tau::wff_and))) return {};
			p.index = parts[j].index;
			final = false;
		}
	}
	for (size_t i = parts.size(); i-- > 0;) {
		poll_limits();
		auto& p = parts[i];
		if (p.step == product_step::taken) continue;
		const size_t a = parts[p.index].always, b = parts[p.index + 1].always;
		p.always = p.step == product_step::both ? a + b : std::max(a, b);
	}
	final &= parts[0].always <= 1;

	struct product {
		const std::vector<part>& parts;
		decltype(emit) give;
		decltype(clash) test;
		bool final;
		struct member { tref unit; choice_set by; };
		using row = std::map<size_t, member>;
		row held = {};
		std::vector<typename row::iterator> path = {};
		std::unordered_map<std::pair<tref, tref>, bool> pairs = {};
		size_t rule = SIZE_MAX;
		trefs clause = {};

		product_step read(size_t i, choice_set& by, size_t& first, size_t& second) {
			const auto& p = parts[i];
			if (p.step != product_step::taken) {
				first = p.index, second = first + 1;
				return p.step;
			}
			auto refuse = [&](const member& other) {
				by |= other.by;
				return product_step::refused;
			};
			if (!final) {
				if (auto it = held.find(p.index); it != held.end())
					return refuse(it->second);
			}
			// A final product holds at most one always literal (a rule). Test
			// a new sometimes literal (a goal) against it, or a new rule
			// against the goals in reading order.
			if (final && test) {
				auto clashes = [&](tref g, tref f) {
					poll_limits();
					auto [it, fresh] = pairs.try_emplace({g, f});
					if (fresh) it->second = test(g, f);
					return it->second;
				};
				if (p.always) {
					for (auto it : path)
						if (clashes(p.f, it->second.unit)) return refuse(it->second);
					rule = path.size();
				} else if (rule != SIZE_MAX && clashes(path[rule]->second.unit, p.f))
					return refuse(path[rule]->second);
			}
			path.push_back(held.emplace(p.index, member{p.f, by}).first);
			return product_step::taken;
		}
		size_t size() const { return path.size(); }
		void keep(size_t n) {
			if (rule >= n) rule = SIZE_MAX;
			for (; path.size() > n; path.pop_back()) {
				poll_limits();
				held.erase(path.back());
			}
		}
		bool whole() {
			clause.clear();
			for (const auto& [key, m] : held) {
				poll_limits();
				clause.push_back(m.unit);
			}
			return give(clause, final);
		}
	};
	product row{parts, emit, clash, final};
	return for_each_product(size_t{0}, row);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__TEMPORAL_WALK_H__
