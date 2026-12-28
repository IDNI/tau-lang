// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file so_written.tmpl.h
 * @brief Template implementations for so_written.h.
 */

#ifndef __IDNI__TAU__SECOND_ORDER__SO_WRITTEN_TMPL_H__
#define __IDNI__TAU__SECOND_ORDER__SO_WRITTEN_TMPL_H__
#include "so_written.h"

#include <algorithm>
#include <functional>

namespace idni::tau_lang::second_order {

namespace detail {

template <NodeType node>
struct step_definer {
	using tau = tree<node>;
	static constexpr const char* prefix = "s@";
	size_t names = 0;

	static bool is_step(tref n) {
		const auto& t = tau::get(n);
		if (!t.is(tau::bf) || !t.child_is(tau::bf_ref)) return false;
		const auto& r = tau::get(t[0].first());
		return r.is(tau::ref) && r.child_is(tau::sym)
			&& r[0].get_string() == apply_step;
	}
	static bool has_step(tref n) { return tau::get(n).find_top(is_step); }

	explicit step_definer(tref fm) {
		for (tref v : tau::get(fm).select_all(is<node, tau::var_name>))
			if (const std::string s = tau::get(v).get_string();
				s.starts_with(prefix)) names = std::max(names,
					size_t(std::strtoull(s.c_str() + 2, nullptr, 10)));
	}
	tref name(size_t type) {
		return tau::build_variable(prefix + std::to_string(++names), type); }
	static tref bf(tref v) { return tau::get(tau::bf, v); }

	/// Does @p n hold the variable @p v?
	static bool mentions(tref n, tref v) {
		const std::string name = get_var_name<node>(v);
		return tau::get(n).find_top([&](tref x) {
			return tau::get(x).is(tau::variable)
				&& get_var_name<node>(x) == name; }) != nullptr;
	}
	/// Is an operator applied to the variable of a fall or fex around it? The
	/// name of its value stands outside the term.
	static bool below_binder(tref n) {
		return tau::get(n).find_top([](tref q) {
			const auto& b = tau::get(q);
			return (b.is(tau::bf_fall) || b.is(tau::bf_fex))
				&& tau::get(b.second()).find_top([&](tref s) {
					return is_step(s) && mentions(s, b.first()); }); })
			!= nullptr;
	}
	/// A name for a value, and the formula that says what it is.
	struct value { tref v, says; };
	/// @p w with the names in @p named from @p from on that @p pick holds of
	/// bound around it, and with them those defined by one of these.
	template <typename P>
	static tref bound(tref w, std::vector<value>& named, size_t from, const P& pick) {
		std::vector<value> here, stay;
		for (size_t i = from; i < named.size(); ++i)
			(pick(named[i]) || std::ranges::any_of(here, [&](const value& x) {
				return mentions(named[i].says, x.v); })
					? here : stay).push_back(named[i]);
		named.resize(from);
		named.insert(named.end(), stay.begin(), stay.end());
		for (size_t i = here.size(); i-- > 0; ) w = tau::build_wff_ex(here[i].v,
			tau::build_wff_and(here[i].says, w), false);
		return w;
	}
	/// v = @step(p1, a1, ..., t), the parts z_i of the union bound in it.
	tref definition(tref v, tref step) {
		const size_t type = tau::get(step).get_ba_type();
		const trefs args = call_arguments<node>(tau::get(step)[0].first());
		tref all = tau::_T(), u = tau::_0(type);
		trefs parts;
		for (size_t i = 0; i + 2 < args.size(); i += 2) {
			tref z = name(type);
			parts.push_back(z);
			tref m = tau::build_bf_eq_0(tau::build_bf_and(args[i], args.back()));
			all = tau::build_wff_and(all, tau::build_wff_or(
				tau::build_wff_and(m, tau::build_bf_eq_0(bf(z))),
				tau::build_wff_and(tau::build_wff_neg(m),
					tau::build_bf_eq(bf(z), args[i + 1]))));
			u = tau::build_bf_or(u, bf(z));
		}
		all = tau::build_wff_and(all, tau::build_bf_eq(bf(v), u));
		for (size_t i = parts.size(); i-- > 0; )
			all = tau::build_wff_ex(parts[i], all, false);
		return all;
	}
	/// The atom @p w, a `wff`, with names for its steps. A value at a stream is
	/// one of its step and is bound here.
	tref atom(tref w, std::vector<value>& named) {
		w = tau::trim_right_sibling(w);
		const size_t from = named.size();
		// an inner one first, so that its name stands in the outer ones
		while (tref s = tau::get(w).find_top([](tref n) {
			return is_step(n) && std::ranges::none_of(
				call_arguments<node>(tau::get(n)[0].first()), has_step); }))
		{
			s = tau::trim_right_sibling(s);
			tref v = name(tau::get(s).get_ba_type());
			named.push_back({ v, definition(v, s) });
			w = tau_lang::substitute<node>(w, s, bf(v));
		}
		return bound(w, named, from, [](const value& x) {
			return tau::get(x.says).find_top(is<node, tau::io_var>); });
	}
	/// @p n without steps. The other names are bound as far out as the variables
	/// in their formulas allow: below a quantifier over an operator a name would
	/// be a variable in its arguments.
	tref formula(tref n, std::vector<value>& named) {
		const auto& t = tau::get(n);
		if (!has_step(n) || t.is(tau::bf)) return n;
		if (t.is(tau::wff) && t.has_child()
			&& std::ranges::none_of(t[0].get_children(), [](tref c) {
				return tau::get(c).is(tau::wff); })) return atom(n, named);
		const bool binder = t.is(tau::wff_ex) || t.is(tau::wff_all);
		const bool stop = !binder && !operator_linker<node>::is_connective(n);
		trefs ch;
		for (tref c : t.children()) {
			const size_t from = named.size();
			tref x = formula(c, named);
			if (binder || stop) x = tau::get(x).is(tau::wff)
				? bound(x, named, from, [&](const value& y) {
					return stop || mentions(y.says, t.first()); }) : x;
			ch.push_back(x);
		}
		return tau::get(t.value, ch);
	}
};

} // namespace detail

template <NodeType node>
result<tref> define_steps(tref fm) {
	using definer = detail::step_definer<node>;
	result<tref> r;
	if (!fm || !definer::has_step(fm)) return r.with_value(fm);
	if (definer::below_binder(fm))
		return r.with_error(code::unsupported_operation, std::string("a definition "
			"applies an operator to the variable of a fall or fex around the call")
			+ detail::operator_linker<node>::term_binder_reason);
	definer d(fm);
	std::vector<typename definer::value> named;
	fm = d.formula(fm, named);
	fm = definer::bound(fm, named, 0, [](const auto&) { return true; });
	if (definer::has_step(fm)) return r.with_error(code::unsupported_operation,
		"an operator is applied in a term outside all formulas: its value is "
		"defined by a formula, so it is supported in formulas");
	return r.with_value(fm);
}

template <NodeType node>
result<void> operators_apart(tref fm) {
	using tau = tree<node>;
	result<void> r;
	if (!fm) return r;
	std::set<std::string> ops, elements;
	for (tref c : tau::get(fm).select_all(is<node, tau::uconst_name>)) {
		const std::string s = tau::get(c).get_string();
		const size_t at = s.find('(');
		(at == std::string::npos ? elements : ops).insert(s.substr(0, at));
	}
	for (const std::string& s : ops) if (elements.contains(s))
		return r.with_error(code::type_error, "<" + s + "> is an operator in "
			"the command and an element in a definition that it calls: write "
			"the operator with its type and its arguments in the command");
	return r;
}

} // namespace idni::tau_lang::second_order

#endif // __IDNI__TAU__SECOND_ORDER__SO_WRITTEN_TMPL_H__
