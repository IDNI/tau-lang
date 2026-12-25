// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__SECOND_ORDER__SO_COEFFICIENTS_H__
#define __IDNI__TAU__SECOND_ORDER__SO_COEFFICIENTS_H__

#include <cstdlib>

#include "so_points.h"

namespace idni::tau_lang::second_order::detail {

/// The highest number in a name y@N or b@N of @p n: names made from here on
/// are new to it. A formula to solve has coefficients of these names already.
template <NodeType node>
size_t last_name(tref n) {
	using tau = tree<node>;
	size_t last = 0;
	for (tref v : tau::get(n).select_all(is<node, tau::variable>)) {
		const std::string name = get_var_name<node>(v);
		if (name.size() > 2 && name[1] == '@'
			&& (name[0] == 'y' || name[0] == 'b')) last = std::max(last,
				size_t(std::strtoull(name.c_str() + 2, nullptr, 10)));
	}
	return last;
}

template <NodeType node>
tref fresh_variable(size_t& names, size_t type) {
	return tree<node>::build_variable("y@" + std::to_string(++names), type);
}

/// A table read at the arguments @p zs. Only the points they reach need
/// values. The values and the arguments are terms of the same algebra.
template <NodeType node, typename Value>
tref table_at(const trefs& zs, Value value) {
	using tau = tree<node>;
	return at_corners(zs, [](tref x) -> std::optional<bool> {
		if (tau::get(x).equals_0()) return false;
		if (tau::get(x).equals_1()) return true;
		return {};
	}, [](tref x, tref lo, tref hi) {
		if (tau::subtree_equals(lo, hi)) return lo;
		// During inference the construction hooks are off.
		const size_t type = tau::get(x).get_ba_type();
		auto term = [type](auto op, auto... args) {
			return tau::get_typed(tau::bf, tau::get_typed(op, args..., type), type);
		};
		return term(tau::bf_or, term(tau::bf_and, term(tau::bf_neg, x), lo),
			term(tau::bf_and, x, hi));
	}, value);
}

/// Read the part of an element at a point of its letters.
template <NodeType node>
tref projection(tref value, const std::vector<bool>& bits) {
	using tau = tree<node>;
	const size_t type = tau::get(value).get_ba_type();
	trefs args{ value };
	for (bool b : bits) args.push_back(b ? tau::_1(type) : tau::_0(type));
	return build_application<node>(apply_letters, args, type);
}

/// The occurrences of @p f in @p n written over the same coefficients.
template <NodeType node, typename Value>
tref over_coefficients(tref n, tref f, Value value) {
	using tau = tree<node>;
	auto write = [&](tref y) -> tref {
		const auto& b = tau::get(y);
		if (!b.is(tau::bf) || !b.child_is(tau::bf_ref)
			|| !is_application<node>(b[0].first())) return y;
		const tref h = applied_variable<node>(b[0].first());
		if (!h || !tau::subtree_equals(h, f)) return y;
		const trefs args = call_arguments<node>(b[0].first());
		return table_at<node>(trefs(args.begin() + 1, args.end()), value);
	};
	auto inside = [f](tref x) {
		return !binds_variable<node>(x) || !tau::subtree_equals(
			tau::get(x).first(), f); };
	return post_order<node>(n).apply_unique(write, inside);
}

/// `c = 0 || c = 1`: the coefficient of a function with coefficients 0 and 1.
template <NodeType node>
tref is_bit(tref c) {
	using tau = tree<node>;
	const size_t type = tau::get(c).get_ba_type();
	tref z = tau::get_typed(tau::bf, c, type);
	return tau::build_wff_or(tau::build_bf_eq_0(z),
		tau::build_bf_eq(z, tau::_1(type)));
}

using coefficient_map = std::map<std::vector<bool>, tref>;

/// Those of the variables @p cs that are free in @p n.
template <NodeType node>
trefs coefficients_in(tref n, const coefficient_map& cs) {
	using tau = tree<node>;
	const trefs fv = get_free_vars<node>(n);
	trefs out;
	for (const auto& [_, c] : cs) if (std::binary_search(fv.begin(), fv.end(), c,
		tau::subtree_less)) out.push_back(c);
	return out;
}

/// One element per point used, shared by all the calls of f. Inside
/// a term that cannot be split, an sbf coefficient is read at zero in
/// each argument letter. Its remaining letters are unrestricted.
template <NodeType node>
tref open_table(tref body, tref f, size_t& names, coefficient_map& table,
	bool letters)
{
	using tau = tree<node>;
	const size_t type = tau::get(f).get_ba_type();
	return over_coefficients<node>(body, f, [&](const auto& p) {
		auto [it, fresh] = table.try_emplace(p);
		if (fresh) it->second = fresh_variable<node>(names, type);
		tref c = tau::get_typed(tau::bf, it->second, type);
		return letters ? projection<node>(c, std::vector<bool>(p.size())) : c;
	});
}

/// The quantifiers over functions left in @p n written over the minterm
/// coefficients of the functions.
template <NodeType node>
tref expand_functions(tref n, size_t& names, bool across_time = false) {
	using tau = tree<node>;
	auto expand = [&](tref x) -> tref {
		const auto& t = tau::get(x);
		if (!is_child_quantifier<node>(x)
			|| (across_time && !is_quantifier_over_time<node>(x))) return x;
		const bool ex = t[0].is(tau::wff_ex);
		tref v = tau::trim_right_sibling(t[0].first());
		tref body = tau::trim_right_sibling(t[0].second());
		tref a = application_of<node>(body, v);
		if (!a) return x;
		const bool bits = tau::get(a)[0].get_string() == apply_sbf;
		const size_t type = tau::get(v).get_ba_type();
		// An applied sbf already is one element for the whole scope.
		const bool letters = tau::get(a)[0].get_string() == apply_letters;
		if (across_time && letters) return x;
		if (across_time && (!type || type == untyped_type_id<node>()
			|| !(pack_type_is_atomless<node>(type)
				|| pack_type_is_finite<node>(type)))) return x;
		coefficient_map cs;
		body = open_table<node>(body, v, names, cs, letters);
		if (cs.empty()) return x; // an inner binder has the same name
		// one that the body does not use may be any
		const trefs used = coefficients_in<node>(body, cs);
		if (bits) for (tref c : used) body = ex
			? tau::build_wff_and(is_bit<node>(c), body)
			: tau::build_wff_or(tau::build_wff_neg(is_bit<node>(c)), body);
		for (tref c : used) body = ex ? tau::build_wff_ex(c, body, false)
			: tau::build_wff_all(c, body, false);
		return body;
	};
	return post_order<node>(n).apply_unique(expand);
}

} // namespace idni::tau_lang::second_order::detail

#endif // __IDNI__TAU__SECOND_ORDER__SO_COEFFICIENTS_H__
