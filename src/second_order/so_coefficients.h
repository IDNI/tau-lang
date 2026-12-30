// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__SECOND_ORDER__SO_COEFFICIENTS_H__
#define __IDNI__TAU__SECOND_ORDER__SO_COEFFICIENTS_H__

#include <cstdlib>
#include <span>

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
/// Each join of two parts keeps @p mark, which tells it from a join that
/// the user wrote.
template <NodeType node, typename Value>
tref table_at(std::span<const tref> zs, Value value, size_t mark = 0) {
	using tau = tree<node>;
	return at_corners(zs, [](tref x) -> std::optional<bool> {
		if (tau::get(x).equals_0()) return false;
		if (tau::get(x).equals_1()) return true;
		return {};
	}, [mark](tref x, tref lo, tref hi) -> tref {
		if (tau::subtree_equals(lo, hi)) return lo;
		// During inference the construction hooks are off.
		const size_t type = tau::get(x).get_ba_type();
		auto term = [type](auto op, auto... args) {
			return tau::get_typed(tau::bf, tau::get_typed(op, args..., type), type);
		};
		tref join = term(tau::bf_or, term(tau::bf_and, term(tau::bf_neg, x), lo),
			term(tau::bf_and, x, hi));
		const auto& o = tau::get(join)[0];
		return mark && o.is(tau::bf_or) ? tau::get_typed(tau::bf,
			tau::get(o.value.replace_data(mark), o.first(), o.second()), type) : join;
	}, value, [](tref x) { return tau::trim_right_sibling(x); });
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

/// The application under a term, or nullptr for any other node.
template <NodeType node>
tref term_application(tref y) {
	using tau = tree<node>;
	const auto& b = tau::get(y);
	if (!b.is(tau::bf) || !b.child_is(tau::bf_ref)) return nullptr;
	tref a = b[0].first();
	return is_application<node>(a) ? a : nullptr;
}

/// Visit each applied term once, innermost first, with its call.
template <NodeType node, typename Value, typename... Enter>
tref rewrite_applications(tref n, Value value, Enter... enter) {
	auto write = [&](tref y) -> tref {
		tref a = term_application<node>(y);
		return a ? value(y, a) : y;
	};
	return post_order<node>(n).apply_unique(write, enter...);
}

/// Replace the applications of @p f in its own scope, innermost first.
template <NodeType node, typename Value>
tref at_applications(tref n, tref f, Value value) {
	using tau = tree<node>;
	return rewrite_applications<node>(n, [&](tref y, tref a) {
		tref h = applied_variable<node>(a);
		return h && tau::subtree_equals(h, f) ? value(y, a) : y;
	}, [f](tref x) {
		return !is_logical_or_functional_quant<node>(x) || !tau::subtree_equals(
			tau::get(x).first(), f); });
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

struct function_table {
	tref f;
	size_t arity = 0;
	bool letters = false;
	coefficient_map coefficients{};
	/// For a Horn witness the common corner and one value per argument
	/// suffice. A single sample gives the whole term in its arguments.
	trefs samples{};
	bool dual = false;
};

/// One element per point used, shared by all the calls of f. Inside
/// a term that cannot be split, an sbf coefficient is read at zero in
/// each argument letter. Its remaining letters are unrestricted.
template <NodeType node>
tref open_table(tref body, function_table& table, size_t& names,
	std::optional<bool> existential = {}, bool across_time = false)
{
	using tau = tree<node>;
	const size_t type = tau::get(table.f).get_ba_type();
	bool bits = false;
	body = at_applications<node>(body, table.f, [&](tref y, tref call) {
		const auto& kind = tau::get(call)[0].get_string();
		table.letters = kind == apply_letters;
		// An applied sbf already is one element for the whole scope.
		if (across_time && table.letters) return y;
		bits = kind == apply_sbf;
		const trefs args = call_arguments<node>(call);
		table.arity = args.size() - 1;
		return table_at<node>(std::span(args).subspan(1), [&](const auto& p) {
			auto [it, fresh] = table.coefficients.try_emplace(p);
			if (fresh) it->second = fresh_variable<node>(names, type);
			tref c = tau::get_typed(tau::bf, it->second, type);
			return table.letters ? projection<node>(c, std::vector<bool>(p.size())) : c;
		});
	});
	if (table.coefficients.empty() || (!bits && !existential)) return body;
	const bool ex = existential.value_or(true);
	const trefs fv = get_free_vars<node>(body);
	for (const auto& [_, c] : table.coefficients) {
		if (!std::binary_search(fv.begin(), fv.end(), c, tau::subtree_less)) continue;
		if (bits) body = ex ? tau::build_wff_and(is_bit<node>(c), body)
			: tau::build_wff_or(tau::build_wff_neg(is_bit<node>(c)), body);
		if (existential) body = ex ? tau::build_wff_ex(c, body, false)
			: tau::build_wff_all(c, body, false);
	}
	return body;
}

/// The quantifiers over functions left in @p n written over the minterm
/// coefficients of the functions. One whose function a call still takes stays.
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
		if (!application_of<node>(body, v) || given_function<node>(body, v))
			return x;
		const size_t type = tau::get(v).get_ba_type();
		if (across_time && (!type || type == untyped_type_id<node>()
			|| !(pack_type_is_atomless<node>(type)
				|| pack_type_is_finite<node>(type)))) return x;
		function_table table{ v };
		body = open_table<node>(body, table, names, ex, across_time);
		return table.coefficients.empty() ? x : body;
	};
	return post_order<node>(n).apply_unique(expand);
}

} // namespace idni::tau_lang::second_order::detail

#endif // __IDNI__TAU__SECOND_ORDER__SO_COEFFICIENTS_H__
