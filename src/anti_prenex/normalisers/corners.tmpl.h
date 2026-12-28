// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file corners.tmpl.h
 * @brief Template implementations for corners.h.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__NORMALISERS__CORNERS_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__NORMALISERS__CORNERS_TMPL_H__
#include "corners.h"

#include <algorithm>
#include <set>
#include <vector>

#include "../../boolean_algebras/ba_pack_traits.h"
#include "../../global_limits.h"
#include "../../second_order/so_link.h"
#include "../foundations/subst.h"
#include "../foundations/terms.h"

namespace idni::tau_lang::anti_prenexing {

template <NodeType node>
bool has_corners(ba_type_id type) {
	return type && (pack_type_is_atomless<node>(type)
			|| pack_type_is_atomic<node>(type))
		&& !pack_type_is_non_aba_omcat<node>(type);
}

namespace corners_detail {

/// The different terms among some arguments: each argument reads a bit of the
/// table over them, possibly inverted. A constant reads no bit.
template <NodeType node>
struct choices {
	trefs terms;
	std::vector<std::pair<size_t, bool>> places;

	explicit choices(const trefs& args) {
		using tau = tree<node>;
		using level = path_sweep_level<node, false>;
		subtree_map<node, std::pair<size_t, bool>> index;
		for (tref a : args) {
			const auto [key, flipped] = level::canon(a);
			const auto& t = tau::get(key);
			if (t.equals_0() || t.equals_1()) {
				places.emplace_back(args.size(), t.equals_1() != flipped);
				continue;
			}
			const auto [it, fresh] = index.try_emplace(key, terms.size(), false);
			const auto [place, inverted] = it->second;
			places.emplace_back(place, inverted != flipped);
			if (!fresh) continue;
			terms.push_back(tau::trim_right_sibling(key));
			// simplify_term writes the complement of x & y as x' | y'
			const auto [other, negated] = level::canon(
				simplify_term<node>(tau::build_bf_neg(key)));
			index.try_emplace(other, place, !negated);
		}
	}
};

} // namespace corners_detail

template <NodeType node, typename F>
tref over_corners(const corners_detail::choices<node>& table, F&& value_at) {
	std::vector<bool> corner(table.places.size());
	return second_order::detail::table_at<node>(table.terms, [&](const auto& bits) {
		poll_limits();
		size_t i = 0;
		for (auto [j, flip] : table.places)
			corner[i++] = (j < bits.size() && bits[j]) != flip;
		return value_at(corner);
	});
}

namespace corners_detail {

template <NodeType node>
bool is_call(tref n) {
	return second_order::detail::term_application<node>(n) != nullptr;
}

/// The arguments of the call @p n: the variable that it applies, and what
/// that is applied to.
template <NodeType node>
trefs arguments(tref n) {
	return second_order::call_arguments<node>(
		tree<node>::get(n)[0].first());
}

/// The call @p n with the arguments @p args.
template <NodeType node>
tref with_arguments(tref n, const trefs& args) {
	using tau = tree<node>;
	const auto& term = tau::get(n);
	const auto& ref = term[0];
	const auto& call = ref[0];
	trefs parts;
	for (tref part : call.children()) {
		const auto& p = tau::get(part);
		if (p.is(tau::ref_args)) {
			trefs written;
			for (tref a : p.children()) written.push_back(
				tau::get(tau::get(a).value, args[written.size()]));
			part = tau::get(p.value, written);
		}
		parts.push_back(part);
	}
	return tau::get(term.value, tau::get(ref.value,
		tau::get(call.value, parts)));
}

/// The arguments of the call @p n that can be read at 0 and 1, by position:
/// terms of its own type, and not the variable that it applies.
/// None when the function has no corners, and when it is a bound variable or a
/// constant, whose application leaves by the elimination of functions.
template <NodeType node>
std::vector<size_t> readable(tref n, const trefs& args, const trefs& outside) {
	using tau = tree<node>;
	const ba_type_id type = tau::get(n).get_ba_type();
	const tref call = tau::get(n)[0].first();
	if (!has_corners<node>(type)) return {};
	const tref f = second_order::applied_variable<node>(call);
	if (!f || std::ranges::none_of(outside, [f](tref v) {
		return tau::subtree_equals(v, f); })) return {};
	std::vector<size_t> out;
	for (size_t j = 1; j < args.size(); ++j)
		if (const auto& a = tau::get(args[j]);
			a.is(tau::bf) && a.get_ba_type() == type) out.push_back(j);
	return out;
}

/// The function that the call @p n calls, as its value at 0: one node for all
/// its calls, with its name, its indexes and its type. An argument that is not
/// readable is a part of the function.
template <NodeType node>
tref called(tref n, trefs args, const std::vector<size_t>& readable) {
	for (size_t j : readable) args[j] = tree<node>::_0(
		tree<node>::get(args[j]).get_ba_type());
	return with_arguments<node>(n, args);
}

} // namespace corners_detail

template <NodeType node>
tref calls_at_corners(tref phi) {
	using tau = tree<node>;
	using namespace corners_detail;
	if (!tau::get(phi).find_top(is_call<node>)) return phi;
	const trefs outside = get_free_vars<node>(phi);
	auto bound_here = [phi](tref x) { return !free_in<node>(phi, x); };
	// A companion call such as g(c) must meet the same table as g(x).
	// It need never open a larger table than the calls with binders.
	struct reach {
		std::set<size_t> positions;
		size_t elements = 0;
	};
	subtree_map<node, reach> reached;
	for (tref n : tau::get(phi).select_all(is_call<node>)) {
		const trefs args = arguments<node>(n);
		const auto positions = readable<node>(n, args, outside);
		if (positions.empty()) continue;
		const auto count = static_cast<size_t>(
			std::ranges::count_if(get_free_vars<node>(n), bound_here));
		if (!count) continue;
		auto& f = reached[called<node>(n, args, positions)];
		f.elements = std::max(f.elements, count);
		for (size_t j : positions)
			if (std::ranges::any_of(get_free_vars<node>(args[j]), bound_here))
				f.positions.insert(j);
	}
	if (reached.empty()) return phi;
	// Post-order: an argument is read before the call it stands in. The table
	// has it twice, so it is simplified first: a nest of n calls would
	// otherwise unfold to 2^n terms.
	subtree_map<node, tref> companions;
	bool took_cofactors = false;
	auto read = [&](tref n, tref) -> tref {
		trefs args = arguments<node>(n);
		const auto positions = readable<node>(n, args, outside);
		if (positions.empty()) return n;
		const auto f = reached.find(called<node>(n, args, positions));
		if (f == reached.end()) return n;
		trefs terms;
		for (size_t j : f->second.positions)
			terms.push_back(simplify_term<node>(args[j]));
		choices<node> table(terms);
		trefs bound = get_free_vars<node>(n);
		std::erase_if(bound, std::not_fn(bound_here));
		if (bound.empty() && table.terms.size() > f->second.elements) return n;
		const auto type = tau::get(n).get_ba_type();
		// Only Boolean operations commute with the split on an element.
		// Arithmetic, casts and calls that do not read it are coefficients.
		auto hidden = [&bound](tref m) {
			const auto& t = tau::get(m);
			return t.is(tau::bf) && !t.child_is(tau::variable)
				&& !is_boolean_operation<node>(t.first()) && fv_meets<node>(m, bound);
		};
		const bool by_element = !bound.empty() && bound.size() < table.terms.size()
			&& std::ranges::none_of(args, [&](tref t) {
				return tau::get(t).find_top(hidden); });
		if (by_element) {
			trefs elements;
			for (tref x : bound) elements.push_back(tau::get_typed(tau::bf, x, type));
			table = choices<node>(elements);
		}
		const tref result = over_corners<node>(table, [&](const std::vector<bool>& corner) {
			if (by_element) {
				subtree_map<node, tref> at;
				for (size_t i = 0; i < bound.size(); ++i)
					at.emplace(bound[i], corner[i] ? tau::_1(type) : tau::_0(type));
				return subst_var<node>(n, at);
			}
			size_t i = 0;
			for (size_t j : f->second.positions)
				args[j] = corner[i++] ? tau::_1(type) : tau::_0(type);
			return with_arguments<node>(n, args);
		});
		if (by_element) took_cofactors = true;
		else if (bound.empty() && !table.terms.empty()) companions.emplace(n, result);
		return result;
	};
	const tref written = second_order::detail::rewrite_applications<node>(phi, read);
	// A cofactor can be a companion that was read separately, as g(1,c)
	// beside g(x,xc). Give it the same table whichever was visited first.
	return took_cofactors && !companions.empty()
		? rewriter::replace<node>(written, companions) : written;
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__NORMALISERS__CORNERS_TMPL_H__
