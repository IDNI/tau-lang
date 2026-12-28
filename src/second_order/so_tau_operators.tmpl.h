// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file so_tau_operators.tmpl.h
 * @brief Template implementations for so_tau_operators.h.
 */

#ifndef __IDNI__TAU__SECOND_ORDER__SO_TAU_OPERATORS_TMPL_H__
#define __IDNI__TAU__SECOND_ORDER__SO_TAU_OPERATORS_TMPL_H__
#include "so_tau_operators.h"

namespace idni::tau_lang::second_order {

namespace detail {

/// The closed terms of several types as the constants of the representation.
/// The constants 0 and 1 are those of every type.
template <NodeType node>
struct typed_constants : constants, algebras {
	using tau = tree<node>;
	std::vector<size_t> types;                           // by algebra
	std::vector<std::unique_ptr<tree_constants<node>>> of; // by algebra
	std::vector<std::pair<sid, cid>> table{ { 0, 0 }, { 0, 0 } };
	std::map<std::pair<sid, cid>, cid> ids;

	size_t type_of(sid s) const { return types[s]; }
	sid sort_of(size_t type) {
		for (sid s = 0; s < types.size(); ++s) if (types[s] == type) return s;
		types.push_back(type);
		of.push_back(std::make_unique<tree_constants<node>>(type));
		return static_cast<sid>(types.size() - 1);
	}
	cid number(sid s, cid c) {
		if (c == of[s]->zero_) return 0;
		if (c == of[s]->one_) return 1;
		auto [it, fresh] = ids.try_emplace({ s, c },
			static_cast<cid>(table.size()));
		if (fresh) table.push_back({ s, c });
		return it->second;
	}
	cid add(tref t, sid s) { return number(s, of[s]->add(t)); }
	/// @p c in the constants of @p s.
	cid in(cid c, sid s) const {
		return c == 0 ? of[s]->zero_ : c == 1 ? of[s]->one_ : table[c].second; }
	tref back(cid c, sid s) const { return of[s]->table[in(c, s)]; }

	cid zero() override { return 0; }
	cid one() override { return 1; }
	cid meet(cid a, cid b) override {
		if (a == 0 || b == 0) return 0;
		if (a == 1) return b;
		if (b == 1) return a;
		const sid s = table[a].first;
		return number(s, of[s]->meet(in(a, s), in(b, s)));
	}
	cid join(cid a, cid b) override {
		if (a == 1 || b == 1) return 1;
		if (a == 0) return b;
		if (b == 0) return a;
		const sid s = table[a].first;
		return number(s, of[s]->join(in(a, s), in(b, s)));
	}
	cid complement(cid a) override {
		if (a < 2) return 1 - a;
		const sid s = table[a].first;
		return number(s, of[s]->complement(in(a, s)));
	}
	cid ring_sum(cid a, cid b) override {
		if (a == 0) return b;
		if (b == 0) return a;
		if (a == 1) return complement(b);
		if (b == 1) return complement(a);
		const sid s = table[a].first;
		return number(s, of[s]->ring_sum(in(a, s), in(b, s)));
	}
	std::optional<bool> is_zero(cid a) override {
		if (a < 2) return a == 0;
		return of[table[a].first]->is_zero(table[a].second);
	}
	std::string to_string(cid a) override {
		return a == 0 ? "0" : a == 1 ? "1"
			: of[table[a].first]->to_string(table[a].second); }

	bool is_atomless(sid s) override {
		return pack_type_is_atomless<node>(types[s]); }
	unsigned atoms(sid s) override {
		return static_cast<unsigned>(pack_modular_width<node>(types[s])); }
	cid atom(sid s, unsigned p) override {
		std::string bits(atoms(s), '0');
		bits[bits.size() - 1 - p] = '1'; // most significant first
		return add(pack_modular_constant<node>(types[s], bits), s);
	}
	sid of_constant(cid c) override { return table[c].first; }
};

/// The operators of a formula over several algebras, for the translation.
template <NodeType node>
struct operator_symbols {
	using tau = tree<node>;
	/// An operator: its variable of the range, and its kind.
	struct link { tref range; opkind kind; };

	/// @p written has the names that variables had before they were renamed.
	explicit operator_symbols(const std::map<std::string, std::string>& written)
		: written(written) {}
	typed_constants<node> C;
	const std::map<std::string, std::string>& written;
	subtree_map<node, link> operators;   // by the variable of the domain
	subtree_set<node> ranges;

	static bool is_algebra(size_t type) {
		return pack_type_is_atomless<node>(type)
			|| pack_modular_width<node>(type) > 0;
	}
	/// The order of numbers is not the algebra's, but for bv[1].
	static bool reads_order(tref, size_t type) {
		return pack_modular_width<node>(type) <= 1
			&& tau::get(get_ba_type_tree<node>(type)).get_string() != "int";
	}
	static bool is_atom(tref w) { return is_operator_atom<node>(w); }
	/// The call in an operator's atom: 0 for h(t), 1 for its value.
	static tref part(tref atom, size_t i) {
		const trefs parts = call_arguments<node>(tau::get(atom)[0].first());
		if (parts.size() != 2 || !tau::get(parts[i]).child_is(tau::bf_ref))
			return nullptr;
		return tau::get(parts[i])[0].first();
	}
	/// Records the operators applied in @p n; the type of one that is not
	/// between Boolean algebras is returned.
	std::optional<size_t> read_operators(tref n) {
		for (tref a : tau::get(n).select_all(is_operator_atom<node>)) {
			tref in = part(a, 0), out = part(a, 1);
			tref h = in ? applied_variable<node>(in) : nullptr;
			tref r = out ? applied_variable<node>(out) : nullptr;
			if (!h || !r) continue;
			for (tref v : { h, r })
				if (const size_t type = tau::get(v).get_ba_type();
					!is_algebra(type) || !pack_ends_order<node>(type))
						return type;
			const std::string kind = tau::get(tau::get(a)[0].first())[0]
				.get_string();
			r = tau::trim_right_sibling(r);
			operators.try_emplace(tau::trim_right_sibling(h), link{ r,
				kind == apply_hemi ? opkind::hemi : kind == apply_hom
					? opkind::hom : opkind::xhemi });
			ranges.insert(r);
		}
		return {};
	}

	std::string name_of(tref v) const {
		std::string name = get_var_name<node>(v);
		if (auto it = written.find(name); it != written.end()) name = it->second;
		// a part of an operator is named after it
		if (const size_t i = name.find('@'); i && i != std::string::npos)
			name.resize(i);
		// a number is printed so
		return is_bound_var_name(name) ? "b" + name : name;
	}
	vid new_variable(ir& g, tref v) {
		const sid s = C.sort_of(tau::get(v).get_ba_type());
		if (auto h = operators.find(v); h != operators.end())
			return g.new_op(name_of(v), h->second.kind, s,
				C.sort_of(tau::get(h->second.range).get_ba_type()));
		const vid x = g.new_var(name_of(v));
		g.vars[x].sort = s;
		return x;
	}
};

/// @p n with every bound variable whose name another binder or a free variable
/// has renamed; @p written has the names that the text gave to some and gets those
/// that the new ones stand for.
template <NodeType node>
tref binders_apart(tref n, size_t& names,
	std::map<std::string, std::string>& written)
{
	using tau = tree<node>;
	std::set<std::string> taken;
	for (tref v : trefs(get_free_vars<node>(n)))
		taken.insert(get_var_name<node>(v));
	auto rename = [&](tref x) -> tref {
		tref v = bound_variable<node>(x);
		if (!v) return x;
		const std::string name = get_var_name<node>(v);
		if (taken.insert(name).second) return x;
		const std::string apart = "b@" + std::to_string(++names);
		auto it = written.find(name);
		written.emplace(apart, it == written.end() ? name : it->second);
		return with_binder_named<node>(x, apart);
	};
	// From the outside in: equal subformulas are one node, and only once the
	// quantifiers around two of them have names of their own do they differ
	// where one witness cannot serve both.
	subtree_unordered_map<node, tref> memo;
	std::function<tref(tref)> rec = [&](tref x) -> tref {
		x = tau::trim_right_sibling(x);
		if (!tau::get(x).has_child()) return x;
		if (auto it = memo.find(x); it != memo.end()) return it->second;
		tref y = rename(x);
		trefs ch;
		bool same = true;
		for (tref c : tau::get(y).children()) {
			ch.push_back(rec(c));
			same = same && ch.back() == tau::trim_right_sibling(c);
		}
		return memo[x] = same ? y : tau::get(tau::get(y).value, ch);
	};
	return rec(n);
}

/// Why the operator of @p why stays.
template <NodeType node>
std::string operator_message(const operator_refusal& why) {
	if (why.why == operator_refusal::reason::unread)
		return "the operator " + why.op + " is applied in a part of its scope "
			"that is not read as a formula over Boolean algebras, so its "
			"quantifier cannot be eliminated";
	return "the operator " + why.op + " is applied to an argument with "
		+ why.var + ", which is bound by all within the scope of "
		+ why.op + " (by ex, where " + why.op + " is bound by all), and the "
		"algebra of the arguments has infinitely many elements. Formulas of "
		"this shape are undecidable in general. Bind it outside the "
		"quantifier over " + why.op + ", or take a finite algebra for the "
		"arguments, as in " + why.op + ":hemi<bv[4],sbf>";
}

/// The quantifier @p n without operators.
template <NodeType node>
result<tref> eliminate_operators_in(tref n, size_t& names) {
	using tau = tree<node>;
	result<tref> r;
	std::map<std::string, std::string> written = names_as_written<node>(n);
	n = binders_apart<node>(tau::trim_right_sibling(n), names, written);
	translation<node, operator_symbols<node>> tr(written, names);
	if (auto type = tr.read_operators(n); type) {
		r.error(code::type_error, "an operator is a map between Boolean "
			"algebras: " + ba_types<node>::name_or_invalid(*type) + " is "
			+ (operator_symbols<node>::is_algebra(*type)
				? "a type of numbers, take bv[n] for their bits" : "none"));
		return r;
	}
	operator_eliminator e(tr.g, tr.C);
	const auto psi = e.run(tr.formula(n));
	if (!psi) {
		r.error(code::unsupported_operation, operator_message<node>(*e.refused));
		return r;
	}
	TAU_LOG_METHOD << "Operators eliminated: one direction " << e.st.direction
		<< ", values " << e.st.values << " (" << e.st.selectors
		<< " with selectors), types " << e.st.types << ", columns "
		<< e.st.columns;
	tref out = tr.back(*psi);
	if (has_operator<node>(out)) {
		r.error(code::unsupported_operation, "an operator is applied in a part "
			"of its scope that is not read as a formula over Boolean "
			"algebras, so its quantifier cannot be eliminated");
		return r;
	}
	return r.with_value(out);
}

} // namespace detail

template <NodeType node>
result<tref> eliminate_operators(tref phi) {
	using tau = tree<node>;
	result<tref> r;
	if (!has_operator<node>(phi)) return r.with_value(phi);
	// `F [t >= k]`, step k exists, stands beside a comparison that reads step k
	// over finite traces (guard_reads_outside_trace). It holds no variable, so it
	// is a part like any other that is not read.
	auto over_time = [](tref n) {
		const auto& t = tau::get(n);
		return is_temporal_quantifier<node>(n) && !(t.is(tau::wff_sometimes)
			&& tau::get(t.first()).child_is(tau::constraint)); };
	size_t names = detail::last_name<node>(phi);
	subtree_unordered_map<node, tref> memo;
	std::function<tref(tref)> rec = [&](tref n) -> tref {
		const auto& t = tau::get(n);
		if (r.has_error() || t.is(tau::bf) || !t.has_child()) return n;
		if (auto it = memo.find(n); it != memo.end()) return it->second;
		tref out = n;
		if (is_child_quantifier<node>(n) && has_operator<node>(n)
			&& !t.find_top(over_time))
		{
			auto e = detail::eliminate_operators_in<node>(n, names);
			if (e.has_value()) out = e.value();
			r.merge(std::move(e));
		} else {
			trefs ch;
			for (tref c : t.children()) ch.push_back(rec(c));
			if (!std::ranges::equal(ch, t.get_children()))
				out = tau::get(t.value, ch);
		}
		memo.emplace(tau::trim_right_sibling(n), out);
		return out;
	};
	tref out = rec(phi);
	if (r.has_error()) return r;
	return r.with_value(out);
}

} // namespace idni::tau_lang::second_order

#endif // __IDNI__TAU__SECOND_ORDER__SO_TAU_OPERATORS_TMPL_H__
