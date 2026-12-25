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
#include "../../second_order/so_link.h"
#include "../foundations/terms.h"

namespace idni::tau_lang::anti_prenexing {

template <NodeType node>
bool has_corners(ba_type_id type) {
	return type && (pack_type_is_atomless<node>(type)
			|| pack_type_is_atomic<node>(type))
		&& !pack_type_is_non_aba_omcat<node>(type);
}

template <NodeType node>
bool is_read_at_corners(ba_type_id type) {
	return has_corners<node>(type) && !pack_type_has_arith_ops<node>(type);
}

template <NodeType node, typename F>
tref over_corners(const trefs& args, F&& value_at) {
	using tau = tree<node>;
	auto from = [&](const auto& self, size_t j, size_t corner) -> tref {
		if (j == args.size()) return value_at(corner);
		tref at1 = self(self, j + 1, corner | (size_t(1) << j));
		tref at0 = self(self, j + 1, corner);
		return tau::build_bf_or(tau::build_bf_and(at1, args[j]),
			tau::build_bf_and(at0, tau::build_bf_neg(args[j])));
	};
	return from(from, 0, 0);
}

namespace corners_detail {

template <NodeType node>
bool is_call(tref n) {
	const auto& t = tree<node>::get(n);
	return t.is(tree<node>::bf) && t.child_is(tree<node>::bf_ref);
}

/// The arguments of the call @p n. For the application of a variable the
/// first one is that variable.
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
/// terms of its own type, and not the variable that an application applies.
/// None when the function is not read at its corners, is a bound variable or a
/// constant, whose application leaves by the elimination of functions, or has a
/// `fallback`: a recurrence takes it where it does not settle, and whether it
/// settles at t is not told by whether it does at 0 and at 1.
template <NodeType node>
std::vector<size_t> readable(tref n, const trefs& args, const trefs& outside) {
	using tau = tree<node>;
	const ba_type_id type = tau::get(n).get_ba_type();
	const tref call = tau::get(n)[0].first();
	// A declared Boolean function is Boolean even over bitvectors.
	// A later definition of a plain call could use arithmetic.
	const bool application = second_order::is_application<node>(call);
	if (application ? !has_corners<node>(type) : !is_read_at_corners<node>(type))
		return {};
	for (tref part : tau::get(call).children())
		if (tau::get(part).is(tau::fp_fallback)) return {};
	size_t first = 0;
	if (application) {
		tref f = second_order::applied_variable<node>(call);
		if (!f || std::ranges::none_of(outside, [f](tref v) {
			return tau::subtree_equals(v, f); })) return {};
		first = 1;
	}
	std::vector<size_t> out;
	for (size_t j = first; j < args.size(); ++j)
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
	auto holds_bound = [&outside](tref arg) {
		const trefs& inside = get_free_vars<node>(arg);
		return !std::includes(outside.begin(), outside.end(),
			inside.begin(), inside.end(), tau::subtree_less);
	};
	// for each function the arguments that a quantified element reaches
	subtree_map<node, std::set<size_t>> reached;
	for (tref n : tau::get(phi).select_all(is_call<node>)) {
		const trefs args = arguments<node>(n);
		const auto positions = readable<node>(n, args, outside);
		for (size_t j : positions) if (holds_bound(args[j]))
			reached[called<node>(n, args, positions)].insert(j);
	}
	for (auto f = reached.begin(); f != reached.end(); )
		if (f->second.size() > max_corner_args) f = reached.erase(f);
		else ++f;
	if (reached.empty()) return phi;
	// Post-order: an argument is read before the call it stands in. The table
	// has it twice, so it is simplified first: a nest of n calls would
	// otherwise unfold to 2^n terms.
	auto read = [&](tref n) -> tref {
		if (!is_call<node>(n)) return n;
		trefs args = arguments<node>(n);
		const auto positions = readable<node>(n, args, outside);
		if (positions.empty()) return n;
		const auto f = reached.find(called<node>(n, args, positions));
		if (f == reached.end()) return n;
		trefs terms;
		for (size_t j : f->second)
			terms.push_back(simplify_term<node>(args[j]));
		return over_corners<node>(terms, [&](size_t corner) {
			for (size_t j : f->second) {
				const ba_type_id type = tau::get(args[j]).get_ba_type();
				args[j] = corner & 1 ? tau::_1(type) : tau::_0(type);
				corner >>= 1;
			}
			return with_arguments<node>(n, args);
		});
	};
	return post_order<node>(phi).apply_unique(read);
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__NORMALISERS__CORNERS_TMPL_H__
