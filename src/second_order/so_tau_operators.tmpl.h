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
	std::vector<sid> leaf_sorts;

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

/// The translation of one formula with operators, there and back.
template <NodeType node>
struct operator_translation {
	using tau = tree<node>;
	/// An operator: its variable of the range, and its kind.
	struct link { tref range; opkind kind; };

	/// @p written has the names that variables had before they were renamed.
	operator_translation(size_t& names,
		const std::map<std::string, std::string>& written)
		: g(C), op(g), names(names), written(written) {}
	typed_constants<node> C;
	ir g;
	ops op;
	size_t& names;
	const std::map<std::string, std::string>& written;
	subtree_map<node, link> operators;   // by the variable of the domain
	subtree_set<node> ranges;
	subtree_map<node, vid> ids;
	std::map<vid, tref> variables;
	trefs leaves, opaques;
	subtree_unordered_map<node, tid> tmemo;
	subtree_unordered_map<node, fid> fmemo;
	std::map<std::pair<tid, sid>, tref> tback;
	std::map<fid, tref> fback;

	static bool is_algebra(size_t type) {
		return pack_type_is_atomless<node>(type)
			|| pack_modular_width<node>(type) > 0;
	}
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

	// --- there --------------------------------------------------------------------

	std::string name_of(tref v) const {
		std::string name = get_var_name<node>(v);
		if (auto it = written.find(name); it != written.end()) name = it->second;
		// a part of an operator is named after it
		if (const size_t i = name.find('@'); i && i != std::string::npos)
			name.resize(i);
		// a number is printed so
		return is_bound_var_name(name) ? "b" + name : name;
	}
	vid id_of(tref v) {
		v = tau::trim_right_sibling(v);
		if (auto it = ids.find(v); it != ids.end()) return it->second;
		const sid s = C.sort_of(tau::get(v).get_ba_type());
		vid x;
		if (auto h = operators.find(v); h != operators.end())
			x = g.new_op(name_of(v), h->second.kind, s,
				C.sort_of(tau::get(h->second.range).get_ba_type()));
		else {
			x = g.new_var(name_of(v));
			g.vars[x].sort = s;
		}
		ids.emplace(v, x);
		variables[x] = v;
		return x;
	}
	varset free_of(tref n) {
		varset out;
		for (tref v : trefs(get_free_vars<node>(n))) out.insert(id_of(v));
		return out;
	}
	tid leaf(tref t) {
		const sid s = C.sort_of(tau::get(t).get_ba_type());
		const varset fv = free_of(t);
		if (fv.empty() && !tau::get(t).find_top([](tref n) {
			const auto& x = tau::get(n);
			return x.is(tau::ref) || x.is(tau::capture) || x.is(tau::variable); }))
				return g.cst(C.add(t, s));
		leaves.push_back(tau::trim_right_sibling(t));
		C.leaf_sorts.push_back(s);
		return g.leaf(g.new_leaf(fv));
	}
	fid opaque(tref w) {
		opaques.push_back(tau::trim_right_sibling(w));
		return g.opaque(g.new_opaque(free_of(w)), true);
	}

	tid term(tref t) {
		if (auto it = tmemo.find(t); it != tmemo.end()) return it->second;
		const tid r = read_term(t);
		tmemo.emplace(tau::trim_right_sibling(t), r);
		return r;
	}
	tid read_term(tref t) {
		const auto& b = tau::get(t);
		if (!b.is(tau::bf) || !b.has_child()) return leaf(t);
		const auto& c = b[0];
		auto l = [&] { return term(c.first()); };
		auto r = [&] { return term(c.second()); };
		switch (c.get_type()) {
		case tau::bf_f: return g.zero();
		case tau::bf_t: return g.one();
		case tau::bf_neg: return g.neg(l());
		case tau::bf_and: return g.conj({ l(), r() });
		case tau::bf_or: return g.disj({ l(), r() });
		case tau::bf_xor: return g.xr({ l(), r() });
		case tau::bf_nand: return g.neg(g.conj({ l(), r() }));
		case tau::bf_nor: return g.neg(g.disj({ l(), r() }));
		case tau::bf_xnor: return g.neg(g.xr({ l(), r() }));
		case tau::ba_constant:
			return g.cst(C.add(t, C.sort_of(b.get_ba_type())));
		// a constant <:c> is an element that is given, like a free variable
		case tau::variable: return g.var(id_of(c.get()));
		case tau::bf_fall: case tau::bf_fex: {
			const tid u = term(c.second());
			for (tref v : trefs(get_free_vars<node>(c.second()))) {
				if (!tau::subtree_equals(v, c.first())) continue;
				substitution s0, s1;
				s0.vars[id_of(v)] = g.zero();
				s1.vars[id_of(v)] = g.one();
				auto a = op.subst(u, s0), b1 = op.subst(u, s1);
				if (!a || !b1) return leaf(t);
				return c.is(tau::bf_fall) ? g.conj(*a, *b1) : g.disj(*a, *b1);
			}
			return u;
		}
		default: return leaf(t);
		}
	}

	fid formula(tref w) {
		if (auto it = fmemo.find(w); it != fmemo.end()) return it->second;
		const fid r = read_formula(w);
		fmemo.emplace(tau::trim_right_sibling(w), r);
		return r;
	}
	/// @hemi(@in(h, t), @out(h', y)) is h(t) = y.
	fid application(tref w) {
		tref in = part(w, 0), out = part(w, 1);
		if (!in || !out) return opaque(w);
		tref h = applied_variable<node>(in);
		const trefs t = call_arguments<node>(in), y = call_arguments<node>(out);
		if (!h || t.size() != 2 || y.size() != 2) return opaque(w);
		return g.eq({ g.app(id_of(h), { term(t[1]) }), term(y[1]) });
	}
	fid read_formula(tref w) {
		const auto& b = tau::get(w);
		if (b.equals_T()) return g.T();
		if (b.equals_F()) return g.F();
		if (is_operator_atom<node>(w)) return application(w);
		if (!b.is(tau::wff) || !b.has_child()) return opaque(w);
		const auto& c = b[0];
		auto l = [&] { return formula(c.first()); };
		auto r = [&] { return formula(c.second()); };
		// an atom of two terms of one algebra
		auto here = [&] {
			const size_t type = tau::get(c.first()).get_ba_type();
			return type == tau::get(c.second()).get_ba_type() && is_algebra(type);
		};
		// the order of numbers is not the algebra's, but for bv[1]
		auto below = [&](bool swap, bool strict, bool negated) {
			const size_t type = tau::get(c.first()).get_ba_type();
			if (!here() || pack_modular_width<node>(type) > 1
				|| tau::get(get_ba_type_tree<node>(type)).get_string()
					== "int") return opaque(w);
			const tid x = term(swap ? c.second() : c.first()),
				y = term(swap ? c.first() : c.second());
			const fid le = g.eq0(g.conj(x, g.neg(y)));
			const fid f = strict ? g.conj(le, g.ne0(g.xr(x, y))) : le;
			return negated ? g.neg(f) : f;
		};
		switch (c.get_type()) {
		case tau::wff_and: return g.conj({ l(), r() });
		case tau::wff_or: return g.disj({ l(), r() });
		case tau::wff_neg: return g.neg(l());
		case tau::wff_imply: return g.disj({ g.neg(l()), r() });
		case tau::wff_rimply: return g.disj({ l(), g.neg(r()) });
		case tau::wff_equiv: { const fid x = l(), y = r();
			return g.conj({ g.disj(g.neg(x), y), g.disj(x, g.neg(y)) }); }
		case tau::wff_xor: { const fid x = l(), y = r();
			return g.conj({ g.disj(x, y), g.disj({ g.neg(x), g.neg(y) }) }); }
		case tau::wff_conditional: {
			const fid x = l(), y = r(), z = formula(c.third());
			return g.conj({ g.disj(g.neg(x), y), g.disj(x, z) }); }
		case tau::wff_ex: case tau::wff_all: {
			// the operator is bound by the quantifier over its first variable
			if (ranges.contains(c.first())) return r();
			for (tref v : trefs(get_free_vars<node>(c.second())))
				if (tau::subtree_equals(v, c.first())) {
					const vid x = id_of(c.first());
					const fid m = r();
					return c.is(tau::wff_ex) ? g.ex({ x }, m) : g.all({ x }, m);
				}
			// a variable that occurs nowhere says nothing, since no algebra is
			// empty; so does the t of `all t`, which is a number by now and not
			// the t in o1[t], here as in a formula without operators
			if (!tau::get(c.first()).is(tau::variable)) return opaque(w);
			if (const std::string x = get_var_name<node>(c.first());
				tau::get(c.second()).find_top([&x](tref n) {
					return tau::get(n).is(tau::variable)
						&& get_var_name<node>(n) == x; })) return opaque(w);
			return r();
		}
		case tau::bf_eq:
			return here() ? g.eq({ term(c.first()), term(c.second()) }) : opaque(w);
		case tau::bf_neq:
			return here() ? g.neg(g.eq({ term(c.first()), term(c.second()) }))
				: opaque(w);
		case tau::bf_lteq: return below(false, false, false);
		case tau::bf_gteq: return below(true, false, false);
		case tau::bf_nlteq: return below(false, false, true);
		case tau::bf_ngteq: return below(true, false, true);
		case tau::bf_lt: return below(false, true, false);
		case tau::bf_gt: return below(true, true, false);
		case tau::bf_nlt: return below(false, true, true);
		case tau::bf_ngt: return below(true, true, true);
		default: break;
		}
		return opaque(w);
	}

	// --- and back --------------------------------------------------------------------

	/// The algebra of a term; every term but 0 and 1 has one.
	std::optional<sid> sort(tid t) const {
		const tnode& n = g.terms[t];
		switch (n.k) {
		case tk::var: case tk::app: return g.vars[n.a].sort;
		case tk::cst: return C.table[n.a].first;
		case tk::leaf: return C.leaf_sorts[n.a];
		default:
			for (tid c : n.ch) if (auto s = sort(c)) return s;
			return std::nullopt;
		}
	}
	tref variable(vid x) {
		auto [it, fresh] = variables.try_emplace(x, nullptr);
		if (fresh) it->second = translation<node>::fresh_variable(names,
			C.types[g.vars[x].sort]);
		return it->second;
	}
	tref back_t(tid t, sid s) {
		if (auto it = tback.find({ t, s }); it != tback.end()) return it->second;
		const tnode n = g.t(t);
		auto ch = [&](size_t i) { return back_t(n.ch[i], s); };
		tref r = nullptr;
		switch (n.k) {
		case tk::zero: r = tau::_0(C.types[s]); break;
		case tk::one: r = tau::_1(C.types[s]); break;
		case tk::var: r = tau::get(tau::bf, variable(n.a)); break;
		case tk::cst: r = C.back(n.a, s); break;
		case tk::leaf: r = leaves[n.a]; break;
		case tk::neg: r = tau::build_bf_neg(ch(0)); break;
		case tk::conj: r = tau::build_bf_and(ch(0), ch(1)); break;
		case tk::disj: r = tau::build_bf_or(ch(0), ch(1)); break;
		case tk::xr: r = tau::build_bf_xor(ch(0), ch(1)); break;
		case tk::app: break; // none is left
		}
		DBG(assert(r != nullptr);)
		tback[{ t, s }] = r;
		return r;
	}
	tref back(fid f) {
		if (auto it = fback.find(f); it != fback.end()) return it->second;
		const fnode n = g.f(f);
		tref r = nullptr;
		switch (n.k) {
		case fk::t: r = tau::_T(); break;
		case fk::f: r = tau::_F(); break;
		case fk::eq0: case fk::ne0: {
			const tnode t = g.t(n.a);
			const sid s = sort(n.a).value_or(0);
			r = t.k == tk::xr
				? tau::build_bf_eq(back_t(t.ch[0], s), back_t(t.ch[1], s))
				: tau::build_bf_eq_0(back_t(n.a, s));
			if (n.k == fk::ne0) r = tau::build_wff_neg(r);
			break;
		}
		case fk::opaque:
			r = n.pos ? opaques[n.a] : tau::build_wff_neg(opaques[n.a]);
			break;
		case fk::conj: case fk::disj:
			for (fid c : n.ch) {
				tref x = back(c);
				r = !r ? x : n.k == fk::conj ? tau::build_wff_and(r, x)
					: tau::build_wff_or(r, x);
			}
			break;
		case fk::ex: case fk::all:
			r = back(n.ch[0]);
			for (size_t i = n.vars.size(); i-- > 0; )
				r = n.k == fk::ex
					? tau::build_wff_ex(variable(n.vars[i]), r, false)
					: tau::build_wff_all(variable(n.vars[i]), r, false);
			break;
		}
		fback[f] = r;
		return r;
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
		const auto& t = tau::get(x);
		const auto& q = t[0];
		tref v = tau::trim_right_sibling(q.first()), body = q.second();
		if (!tau::get(v).is(tau::variable)) return x;
		const std::string name = get_var_name<node>(v);
		if (taken.insert(name).second) return x;
		const std::string apart = "b@" + std::to_string(++names);
		auto it = written.find(name);
		written.emplace(apart, it == written.end() ? name : it->second);
		const size_t type = tau::get(v).get_ba_type();
		tref w = tau::build_variable(apart, type);
		// The expansion of definitions can run with hooks off. The key
		// still has to match the typed term around the variable.
		body = tau_lang::substitute<node>(tau::trim_right_sibling(body),
			tau::get_typed(tau::bf, v, type), tau::get_typed(tau::bf, w, type));
		return tau::get(t.value, tau::get(q.value, w, body));
	};
	// From the outside in: equal subformulas are one node, and only once the
	// quantifiers around two of them have names of their own do they differ
	// where one witness cannot serve both.
	subtree_unordered_map<node, tref> memo;
	std::function<tref(tref)> rec = [&](tref x) -> tref {
		x = tau::trim_right_sibling(x);
		if (!tau::get(x).has_child()) return x;
		if (auto it = memo.find(x); it != memo.end()) return it->second;
		const auto& q = tau::get(x)[0];
		tref y = q.is(tau::wff_ex) || q.is(tau::wff_all) || q.is(tau::bf_fex)
			|| q.is(tau::bf_fall) ? rename(x) : x;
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
	operator_translation<node> tr(names, written);
	if (auto type = tr.read_operators(n); type) {
		r.error(code::type_error, "an operator is a map between Boolean "
			"algebras: " + ba_types<node>::name_or_invalid(*type) + " is "
			+ (operator_translation<node>::is_algebra(*type)
				? "a type of numbers, take bv[n] for their bits" : "none"));
		return r;
	}
	operator_eliminator e(tr.g, tr.C);
	const auto psi = e.run(tr.formula(n));
	if (!psi) {
		r.error(code::unsupported_operation, operator_message<node>(*e.refused));
		return r;
	}
	LOG_DEBUG << "Operators eliminated: one direction " << e.st.direction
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
