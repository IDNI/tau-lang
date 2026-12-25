// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file so_tau.tmpl.h
 * @brief Template implementations for so_tau.h.
 */

#ifndef __IDNI__TAU__SECOND_ORDER__SO_TAU_TMPL_H__
#define __IDNI__TAU__SECOND_ORDER__SO_TAU_TMPL_H__
#include "so_tau.h"

#include <bit>

// The solver for closed sentences over a finite algebra calls CaDiCaL, which
// is part of the cvc5 library: there where a pack links it, and where a
// shared library shows its symbols without exporting them by name.
#if defined(__linux__) && __has_include(<cvc5/cvc5.h>)
#define TAU_SECOND_ORDER_HAS_SOLVER 1
#include "so_cegar.h"
#endif

namespace idni::tau_lang::second_order {

namespace detail {

/// The closed terms of one type as the constants of the representation.
template <NodeType node>
struct tree_constants : constants {
	using tau = tree<node>;
	explicit tree_constants(size_t type) : type(type) {
		zero_ = add(tau::_0(type));
		one_ = add(tau::_1(type));
	}
	size_t type;
	trefs table;
	subtree_unordered_map<node, cid> ids;
	std::map<cid, std::optional<bool>> judged;
	cid zero_ = 0, one_ = 0;

	cid add(tref t) {
		t = tau::trim_right_sibling(t);
		auto [it, fresh] = ids.try_emplace(t, static_cast<cid>(table.size()));
		if (fresh) table.push_back(t);
		return it->second;
	}
	cid zero() override { return zero_; }
	cid one() override { return one_; }
	cid meet(cid a, cid b) override {
		return add(fuse_constants<node>(tau::build_bf_and(table[a], table[b]))); }
	cid join(cid a, cid b) override {
		return add(fuse_constants<node>(tau::build_bf_or(table[a], table[b]))); }
	cid ring_sum(cid a, cid b) override {
		return add(fuse_constants<node>(tau::build_bf_xor(table[a], table[b]))); }
	cid complement(cid a) override {
		return add(fuse_constants<node>(tau::build_bf_neg(table[a]))); }
	std::optional<bool> is_zero(cid a) override {
		if (auto it = judged.find(a); it != judged.end()) return it->second;
		return judged[a] = judge(table[a]);
	}
	std::optional<bool> judge(tref t) const {
		if (tau::get(t).equals_0()) return true;
		if (tau::get(t).equals_1()) return false;
		// whether a specification is 0 is a question of realizability:
		// too much to ask for a simplification
		if (is_tau_type<node>(type)) return std::nullopt;
		tref w = tau::build_bf_eq_0(t);
		if (tau::get(w).equals_T()) return true;
		if (tau::get(w).equals_F()) return false;
		return pack_decide_ground<node>(type, w);
	}
	cid at_letters(cid a, const std::vector<bool>& bits) override {
		tref c = pack_constant_at_letters<node>(type, table[a], bits);
		return c ? add(c) : a;
	}
	bool atomless() override { return pack_type_is_atomless<node>(type); }
	unsigned bits() override {
		return static_cast<unsigned>(pack_modular_width<node>(type)); }
	std::optional<std::string> digits(cid a) const {
		return pack_modular_bits<node>(type, table[a]); }
	/// Can every constant met so far be read bit by bit?
	bool all_read() const {
		for (cid a = 0; a < table.size(); ++a) if (!digits(a)) return false;
		return true;
	}
	bool bit(cid a, unsigned j) override {
		const auto d = digits(a); // most significant first
		return d && j < d->size() && (*d)[d->size() - 1 - j] == '1';
	}
	std::optional<cid> from_bits(const std::vector<bool>& b) override {
		std::string digits; // most significant first
		for (auto it = b.rbegin(); it != b.rend(); ++it)
			digits += *it ? '1' : '0';
		tref c = pack_modular_constant<node>(type, digits);
		return c ? std::optional<cid>(add(c)) : std::nullopt;
	}
	std::string to_string(cid a) override { return TAU_TO_STR(table[a]); }
};

/// The translation of one formula over one base type, there and back.
template <NodeType node>
struct translation {
	using tau = tree<node>;
	struct head { unsigned arity; std::string apply; };

	translation(size_t type, size_t& names) : type(type), C(type), g(C), op(g),
		names(names) {}
	size_t type;
	tree_constants<node> C;
	ir g;
	ops op;
	size_t& names;                       // the counter of fresh names
	/// Has the formula to read no free variable?
	bool closed = false;
	/// The widest numbers whose order is read bit by bit. A comparison of wider
	/// ones is not refused: functions in it leave by their coefficients.
	static constexpr unsigned max_order_bits = 16;
	subtree_map<node, head> heads;       // the functions over this type
	subtree_map<node, vid> ids;
	std::map<vid, tref> variables;
	trefs leaves, opaques;
	subtree_unordered_map<node, tid> tmemo;
	subtree_unordered_map<node, fid> fmemo;
	std::map<tid, tref> tback;
	std::map<fid, tref> fback;

	static tref fresh_variable(size_t& names, size_t type) {
		return tau::build_variable("y@" + std::to_string(++names), type); }

	/// Records the functions applied anywhere in @p n over this type.
	void read_heads(tref n) {
		for (tref a : tau::get(n).select_all(is_application<node>)) {
			tref v = applied_variable<node>(a);
			if (!v || tau::get(v).get_ba_type() != type) continue;
			heads.try_emplace(tau::trim_right_sibling(v), head{
				static_cast<unsigned>(call_arguments<node>(a).size() - 1),
				tau::get(a)[0].get_string() });
		}
	}

	// --- there --------------------------------------------------------------------

	vid id_of(tref v) {
		v = tau::trim_right_sibling(v);
		if (auto it = ids.find(v); it != ids.end()) return it->second;
		const std::string name = TAU_TO_STR(v);
		auto h = heads.find(v);
		const vid x = h == heads.end() ? g.new_var(name)
			: g.new_fn(name, h->second.arity, h->second.apply == apply_sbf);
		if (h != heads.end()) g.vars[x].letters = h->second.apply == apply_letters;
		ids.emplace(v, x);
		variables[x] = v;
		return x;
	}
	varset free_of(tref n) {
		varset out;
		for (tref v : trefs(get_free_vars<node>(n))) out.insert(id_of(v));
		return out;
	}
	/// Does the variable @p v stand anywhere in @p n, as a time too?
	static bool occurs(tref v, tref n) {
		const auto& x = tau::get(v);
		return tau::get(n).find_top([&x](tref y) {
			const auto& t = tau::get(y);
			return t.is(tau::variable) && t.has_child() && x.has_child()
				&& tau::subtree_equals(t.first(), x.first()); }) != nullptr;
	}
	tid leaf(tref t) {
		const varset fv = free_of(t);
		if (fv.empty() && !tau::get(t).find_top([](tref n) {
			const auto& x = tau::get(n);
			return x.is(tau::ref) || x.is(tau::capture) || x.is(tau::variable); }))
				return g.cst(C.add(t));
		leaves.push_back(tau::trim_right_sibling(t));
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
		case tau::ba_constant: return g.cst(C.add(t));
		case tau::variable: {
			if (c.get_ba_type() != type) return leaf(t);
			for (tref v : trefs(get_free_vars<node>(t))) {
				const vid x = id_of(v);
				return g.is_fn(x) ? leaf(t) : g.var(x);
			}
			return leaf(t); // a constant <:c>, a symbol with a value of its own
		}
		case tau::bf_ref:
			if (is_application<node>(c.first())) return application(t, c.first());
			return leaf(t);
		case tau::bf_fall: case tau::bf_fex: {
			const tid u = term(c.second());
			for (tref v : trefs(get_free_vars<node>(tau::get(c.second()).get()))) {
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
	tid application(tref t, tref call) {
		const trefs args = call_arguments<node>(call);
		std::vector<tid> as;
		for (size_t i = 1; i < args.size(); ++i) as.push_back(term(args[i]));
		if (tref v = applied_variable<node>(call); v) {
			if (tau::get(v).get_ba_type() != type) return leaf(t);
			const vid f = id_of(v);
			if (!g.is_fn(f) || g.vars[f].arity != as.size()) return leaf(t);
			return g.app(f, std::move(as));
		}
		return leaf(t); // a constant (apply_constants has written it out)
	}

	fid formula(tref w) {
		if (auto it = fmemo.find(w); it != fmemo.end()) return it->second;
		const fid r = read_formula(w);
		fmemo.emplace(tau::trim_right_sibling(w), r);
		return r;
	}
	fid read_formula(tref w) {
		const auto& b = tau::get(w);
		if (b.equals_T()) return g.T();
		if (b.equals_F()) return g.F();
		if (!b.is(tau::wff) || !b.has_child()) return opaque(w);
		const auto& c = b[0];
		auto l = [&] { return formula(c.first()); };
		auto r = [&] { return formula(c.second()); };
		// the atom reads this algebra
		auto here = [&] {
			return tau::get(c.first()).get_ba_type() == type
				&& tau::get(c.second()).get_ba_type() == type; };
		// its order is the algebra's over one bit and without bits; over more
		// it is the order of numbers. That one is read bit by bit where a
		// function stands in it or the whole formula is to be decided, and
		// otherwise stays the comparison that it is
		const unsigned m = C.bits();
		auto below = [&](tref x, tref y) -> std::optional<fid> {
			const tid a = term(x), b = term(y);
			if (m <= 1) return g.eq0(g.conj(a, g.neg(b)));
			if (op.holds_leaf(a) || op.holds_leaf(b)) return std::nullopt;
			return op.numeric_below(a, b);
		};
		auto strictly = [&](tref x, tref y) -> std::optional<fid> {
			if (m > 1) { // a total order
				const auto f = below(y, x);
				return f ? std::optional<fid>(g.neg(*f)) : f;
			}
			return g.conj({ *below(x, y), g.ne0(g.xr({ term(x), term(y) })) });
		};
		auto order = [&](const auto& holds, bool swap, bool negated) {
			if (!here() || (m > 1 && (m > max_order_bits
				|| !(closed || tau::get(w).find_top(is_application<node>)))))
					return opaque(w);
			const auto f = swap ? holds(c.second(), c.first())
				: holds(c.first(), c.second());
			if (!f) return opaque(w);
			return negated ? g.neg(*f) : *f;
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
		case tau::wff_ex: case tau::wff_all: {
			for (tref v : trefs(get_free_vars<node>(c.second())))
				if (tau::subtree_equals(v, c.first())) {
					const vid x = id_of(c.first());
					const fid m = r();
					return c.is(tau::wff_ex) ? g.ex({ x }, m) : g.all({ x }, m);
				}
			// a variable that does not occur binds nothing; one of time
			// occurs, but not as a free variable: such a block is not read
			return occurs(c.first(), c.second()) ? opaque(w) : r();
		}
		case tau::bf_eq:
			return here() ? g.eq({ term(c.first()), term(c.second()) }) : opaque(w);
		case tau::bf_neq:
			return here() ? g.neg(g.eq({ term(c.first()), term(c.second()) }))
				: opaque(w);
		case tau::bf_lteq: return order(below, false, false);
		case tau::bf_gteq: return order(below, true, false);
		case tau::bf_nlteq: return order(below, false, true);
		case tau::bf_ngteq: return order(below, true, true);
		case tau::bf_lt: return order(strictly, false, false);
		case tau::bf_gt: return order(strictly, true, false);
		case tau::bf_nlt: return order(strictly, false, true);
		case tau::bf_ngt: return order(strictly, true, true);
		default: break;
		}
		return opaque(w);
	}

	// --- and back --------------------------------------------------------------------

	tref variable(vid x) {
		auto [it, fresh] = variables.try_emplace(x, nullptr);
		if (fresh) it->second = fresh_variable(names, type);
		return it->second;
	}
	tref back_t(tid t) {
		if (auto it = tback.find(t); it != tback.end()) return it->second;
		const tnode n = g.t(t);
		tref r = nullptr;
		switch (n.k) {
		case tk::zero: r = tau::_0(type); break;
		case tk::one: r = tau::_1(type); break;
		case tk::var: r = tau::get(tau::bf, variable(n.a)); break;
		case tk::cst: r = C.table[n.a]; break;
		case tk::leaf: r = leaves[n.a]; break;
		case tk::neg: r = tau::build_bf_neg(back_t(n.ch[0])); break;
		case tk::conj: r = tau::build_bf_and(back_t(n.ch[0]), back_t(n.ch[1])); break;
		case tk::disj: r = tau::build_bf_or(back_t(n.ch[0]), back_t(n.ch[1])); break;
		case tk::xr: r = tau::build_bf_xor(back_t(n.ch[0]), back_t(n.ch[1])); break;
		case tk::app: {
			trefs args{ tau::get(tau::bf, variable(n.a)) };
			for (tid c : n.ch) args.push_back(back_t(c));
			r = build_application<node>(g.vars[n.a].bool_coeffs
				? apply_sbf : apply_bf, args, type);
			break;
		}
		}
		tback[t] = r;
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
			r = t.k == tk::xr
				? tau::build_bf_eq(back_t(t.ch[0]), back_t(t.ch[1]))
				: tau::build_bf_eq_0(back_t(n.a));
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

/// @p n with every bound variable renamed to a name no other binder has.
template <NodeType node>
tref names_apart(tref n, size_t& names) {
	using tau = tree<node>;
	auto rename = [&names](tref x) -> tref {
		const auto& t = tau::get(x);
		if (!t.has_child()) return x;
		const auto& q = t[0];
		const bool formula = q.is(tau::wff_ex) || q.is(tau::wff_all);
		if (!formula && !q.is(tau::bf_fex) && !q.is(tau::bf_fall)) return x;
		tref v = tau::trim_right_sibling(q.first()), body = q.second();
		if (!tau::get(v).is(tau::variable)) return x;
		if (std::ranges::none_of(get_free_vars<node>(body), [v](tref w) {
			return tau::subtree_equals(v, w); })) return x;
		tref w = tau::build_variable("b@" + std::to_string(++names),
			tau::get(v).get_ba_type());
		body = tau_lang::substitute<node>(tau::trim_right_sibling(body),
			tau::get(tau::bf, v), tau::get(tau::bf, w));
		return tau::get(t.value, tau::get(q.value, w, body));
	};
	return post_order<node>(n).apply_unique(rename);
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
		return tau::build_bf_or(tau::build_bf_and(tau::build_bf_neg(x), lo),
			tau::build_bf_and(x, hi));
	}, value);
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

/// A constant uses only the arguments whose letters occur in it.
template <NodeType node>
tref constant_at(tref c, const trefs& zs) {
	using tau = tree<node>;
	const size_t type = tau::get(c).get_ba_type();
	c = tau::trim_right_sibling(c);
	const auto letters = pack_constant_letters<node>(type, c);
	if (!letters || letters->empty()) return c;
	std::vector<size_t> positions;
	trefs args;
	for (size_t i = 0; i < zs.size(); ++i)
		if (letters->contains("x" + std::to_string(i + 1))) {
			positions.push_back(i);
			args.push_back(zs[i]);
		}
	if (args.empty()) return c;
	std::vector<bool> bits(zs.size());
	return table_at<node>(args, [&](const auto& at) {
		for (size_t i = 0; i < at.size(); ++i) bits[positions[i]] = at[i];
		return pack_constant_at_letters<node>(type, c, bits);
	});
}

/// The term @p t that a definition gave, at the arguments @p zs, or nullptr
/// where a call in it is not expanded yet. An element that is no constant is an
/// error, as it is where it is compared with a function directly.
template <NodeType node>
tref value_at(tref t, const trefs& zs, result<tref>& r) {
	using tau = tree<node>;
	const auto& b = tau::get(t);
	const auto& c = b[0];
	switch (c.get_type()) {
	case tau::bf_t: case tau::bf_f: return tau::trim_right_sibling(t);
	case tau::ba_constant: return constant_at<node>(t, zs);
	case tau::bf_neg: case tau::bf_and: case tau::bf_or: case tau::bf_xor:
	case tau::bf_nand: case tau::bf_nor: case tau::bf_xnor: {
		trefs ch;
		bool open = false;
		for (tref x : c.children()) {
			ch.push_back(value_at<node>(x, zs, r));
			open = open || !ch.back();
		}
		return open ? nullptr : tau::get(b.value, tau::get(c.value, ch));
	}
	default: break;
	}
	if (!c.find_top(is<node, tau::ref>) && !r.has_error())
		r.error(code::type_error, "a definition gives an element that is no "
			"constant where a function stands", {{ label::value,
				truncate_for_message(TAU_TO_STR(t)) }});
	return nullptr;
}

/// @p n with every constant that is applied to arguments written out, and
/// every value of a definition that is read as a function.
template <NodeType node>
tref apply_constants(tref n, result<tref>& r) {
	using tau = tree<node>;
	auto write = [&r](tref y) -> tref {
		const auto& b = tau::get(y);
		if (!b.is(tau::bf) || !b.child_is(tau::bf_ref)
			|| !is_application<node>(b[0].first())
			|| applied_variable<node>(b[0].first())) return y;
		const trefs args = call_arguments<node>(b[0].first());
		const trefs zs(args.begin() + 1, args.end());
		tref u = tau::get(b[0].first())[0].get_string() == apply_value
			? value_at<node>(args[0], zs, r) : constant_at<node>(args[0], zs);
		return u ? u : y;
	};
	return post_order<node>(n).apply_unique(write);
}

/// `c = 0 || c = 1`: the coefficient of a function with coefficients 0 and 1.
template <NodeType node>
tref is_bit(tref c) {
	using tau = tree<node>;
	tref z = tau::get(tau::bf, c);
	return tau::build_wff_or(tau::build_bf_eq_0(z),
		tau::build_bf_eq_0(tau::build_bf_neg(z)));
}

/// Those of the variables @p cs that are free in @p n.
template <NodeType node>
trefs coefficients_in(tref n, const trefs& cs) {
	using tau = tree<node>;
	const trefs fv = get_free_vars<node>(n);
	trefs out;
	for (tref c : cs) if (std::ranges::any_of(fv, [c](tref v) {
		return tau::subtree_equals(v, c); })) out.push_back(c);
	return out;
}

/// Where an applied variable of type sbf cannot be handled.
inline constexpr const char* letters_message = "a variable of type sbf is "
	"applied to arguments in a formula with free variables, streams or terms "
	"that cannot be split by its letters x1, x2, .... Write its number of "
	"arguments: f:sbf[n] for values 0 and 1 at the arguments 0 and 1, "
	"f:bf<sbf>[n->1] for any values";

/// @p n without the marks for the functions that are asked for (so_link.h),
/// which go to @p marks.
template <NodeType node>
tref take_marks(tref n,
	std::vector<typename asked_functions<node>::mark>& marks)
{
	using tau = tree<node>;
	auto is_mark = [](tref x) {
		return is_application<node>(x) && tau::get(x)[0].get_string()
			.starts_with(asked_prefix); };
	if (!has_application<node>(n) || !tau::get(n).find_top(is_mark)) return n;
	// 0 for the term and not T for its atom, which may have become a part of
	// another one
	auto take = [&](tref x) -> tref {
		const auto& t = tau::get(x);
		if (!t.is(tau::bf) || !t.child_is(tau::bf_ref)
			|| !is_mark(t[0].first())) return x;
		tref a = t[0].first(), f = applied_variable<node>(a);
		const bool letters = tau::get(a)[0].get_string().ends_with(
			apply_letters);
		if (std::ranges::none_of(marks, [f](const auto& m) {
			return tau::subtree_equals(m.f, f); }))
				marks.push_back({ tau::trim_right_sibling(f), letters ? 0
					: call_arguments<node>(a).size() - 1 });
		return tau::_0(tau::get(f).get_ba_type());
	};
	return post_order<node>(n).apply_unique(take);
}

/// @p n, a formula to solve, about the parts of its unknowns of type sbf, when
/// an applied variable of that type is among them; the parts go to @p splits.
template <NodeType node>
result<tref> open_letters(tref n, size_t& names,
	std::vector<typename asked_functions<node>::split>& splits)
{
	using tau = tree<node>;
	result<tref> r;
	const trefs fv = get_free_vars<node>(n);
	tref call = tau::get(n).find_top([](tref x) {
		return is_application<node>(x)
			&& tau::get(x)[0].get_string() == apply_letters; });
	if (!call) return r.with_value(n);
	const size_t type = tau::get(applied_variable<node>(call)).get_ba_type();
	n = names_apart<node>(tau::trim_right_sibling(n), names);
	translation<node> tr(type, names);
	tr.read_heads(n);
	const fid phi = tr.formula(n);
	std::vector<vid> asked;
	trefs vs;
	for (tref v : fv) if (tau::get(v).is(tau::variable)
		&& tau::get(v).get_ba_type() == type)
	{
		vs.push_back(tau::trim_right_sibling(v));
		asked.push_back(tr.id_of(v));
	}
	letter_spread s(tr.g);
	const auto parts = s.run(phi, asked);
	if (!parts) {
		r.error(code::unsupported_operation, letters_message);
		return r;
	}
	for (size_t i = 0; i < vs.size(); ++i) {
		const auto h = tr.heads.find(vs[i]);
		const bool function = h != tr.heads.end();
		const bool letters = function && h->second.apply == apply_letters;
		const std::vector<vid> ps = s.parts_for(asked[i]);
		if (!letters && ps.size() == 1) continue; // it is solved for as it is
		trefs ts;
		for (vid p : ps) ts.push_back(tr.variable(p));
		splits.push_back({ vs[i], letters, function,
			function ? h->second.arity : 0, std::move(ts) });
	}
	return r.with_value(tr.back(*parts));
}

/// Renames the letters x1, x2, ... in the constants of @p solution that the
/// solver made, where they would read as the arguments of a function.
template <NodeType node>
void letters_apart(const asked_functions<node>& asked,
	subtree_map<node, tref>& solution)
{
	using tau = tree<node>;
	std::map<size_t, unsigned> reach; // by type, the most arguments
	auto reaches = [&reach](tref f, unsigned k) {
		auto& m = reach[tau::get(f).get_ba_type()];
		m = std::max(m, k);
	};
	for (const auto& f : asked.functions) reaches(f.f,
		static_cast<unsigned>(std::bit_width(f.coefficients.size()) - 1));
	for (const auto& s : asked.splits) reaches(s.v, s.arity
		+ static_cast<unsigned>(std::bit_width(s.parts.size()) - 1));
	for (const auto& [type, k] : reach) {
		if (!pack_constant_letters<node>(type, tau::_0(type))) continue;
		auto letters_of = [type](tref n, std::set<std::string>& out) {
			for (tref c : tau::get(n).select_all(is<node, tau::ba_constant>))
				if (tau::get(c).get_ba_type() == type)
					if (auto l = pack_constant_letters<node>(type, c); l)
						out.insert(l->begin(), l->end());
		};
		std::set<std::string> named, all;
		letters_of(asked.formula, named);
		letters_of(asked.written, all);
		for (const auto& [_, value] : solution) letters_of(value, all);
		all.insert(named.begin(), named.end());
		std::map<std::string, std::string> to;
		size_t fresh = 0;
		for (unsigned i = 1; i <= k; ++i) {
			const std::string x = "x" + std::to_string(i);
			if (!all.contains(x) || named.contains(x)) continue;
			std::string y;
			do y = "y" + std::to_string(++fresh); while (all.contains(y));
			to.emplace(x, y);
		}
		if (to.empty()) continue;
		for (auto& [_, value] : solution)
			if (find_ba_type<node>(value) == type)
				value = pack_constant_with_letters<node>(type, value, to);
	}
}

/// U_a cs[a] X^a over the letters X = x1, x2, ..., bit i of a the (i+1)-th.
template <NodeType node>
tref join_by_letters(size_t type, const trefs& cs) {
	tree_constants<node> C(type);
	std::vector<cid> v;
	for (tref c : cs) v.push_back(C.add(c));
	for (size_t i = 1; v.size() > 1; ++i) {
		const cid x = C.add(pack_letter_constant<node>(type,
			"x" + std::to_string(i))), nx = C.complement(x);
		std::vector<cid> w;
		for (size_t a = 0; a < v.size(); a += 2) w.push_back(v[a] == v[a + 1]
			? v[a] : C.join(C.meet(nx, v[a]), C.meet(x, v[a + 1])));
		v = std::move(w);
	}
	return C.table[v[0]];
}

/// The function with the minterm coefficients @p cs as a term over those of
/// x1, x2, ... that it depends on.
template <NodeType node>
tref function_value(size_t type, const trefs& cs) {
	using tau = tree<node>;
	size_t letters = 0;
	for (size_t i = 0; (size_t(1) << i) < cs.size(); ++i)
		for (size_t a = 0; a < cs.size(); ++a)
			if (!tau::subtree_equals(cs[a], cs[a ^ (size_t(1) << i)]))
				letters |= size_t(1) << i;
	if (!letters) return cs[0];
	tref value = tau::_0(type);
	for (size_t a = 0; a < cs.size(); ++a) {
		if (a & ~letters) continue;
		tref c = cs[a];
		for (size_t i = 0; (size_t(1) << i) < cs.size(); ++i) {
			if (!((letters >> i) & 1)) continue;
			tref x = tau::get(tau::bf, tau::build_variable(
				"x" + std::to_string(i + 1), type));
			c = tau::build_bf_and(c, (a >> i) & 1 ? x : tau::build_bf_neg(x));
		}
		value = tau::build_bf_or(value, c);
	}
	return value;
}

/// The work units one sentence may take (so_cegar.h).
inline constexpr uint64_t decision_budget = 20000000;

/// The quantifiers over functions left in @p n written over the minterm
/// coefficients of the functions.
template <NodeType node>
result<tref> expand_functions(tref n, size_t& names) {
	using tau = tree<node>;
	result<tref> r;
	auto expand = [&](tref x) -> tref {
		const auto& t = tau::get(x);
		if (!t.is(tau::wff) || !t.has_child()
			|| !(t[0].is(tau::wff_ex) || t[0].is(tau::wff_all))) return x;
		const bool ex = t[0].is(tau::wff_ex);
		tref v = tau::trim_right_sibling(t[0].first());
		tref body = tau::trim_right_sibling(t[0].second());
		tref a = application_of<node>(body, v);
		if (!a) return x;
		if (tau::get(a)[0].get_string() == apply_letters) {
			// its coefficients have no letters: that is lost here
			r.error(code::unsupported_operation, letters_message);
			return x;
		}
		const bool bits = tau::get(a)[0].get_string() == apply_sbf;
		const size_t type = tau::get(v).get_ba_type();
		std::map<std::vector<bool>, tref> table;
		trefs cs;
		body = over_coefficients<node>(body, v, [&](const auto& p) {
			auto [it, fresh] = table.try_emplace(p);
			if (fresh) cs.push_back(it->second =
				translation<node>::fresh_variable(names, type));
			return tau::get_typed(tau::bf, it->second, type);
		});
		// one that the body does not use may be any
		const trefs used = coefficients_in<node>(body, cs);
		if (bits) for (tref c : used) body = ex
			? tau::build_wff_and(is_bit<node>(c), body)
			: tau::build_wff_or(tau::build_wff_neg(is_bit<node>(c)), body);
		for (tref c : used) body = ex ? tau::build_wff_ex(c, body, false)
			: tau::build_wff_all(c, body, false);
		return body;
	};
	tref out = post_order<node>(n).apply_unique(expand);
	if (r.has_error()) return r;
	return r.with_value(out);
}

/// The outermost quantifier @p n, which binds a function, without functions.
template <NodeType node>
result<tref> eliminate_in(tref n, size_t& names) {
	using tau = tree<node>;
	result<tref> r;
	n = names_apart<node>(tau::trim_right_sibling(n), names);
	// the base types of the functions bound in n
	std::set<size_t> types;
	for (tref q : tau::get(n).select_all([](tref x) {
		return tau::get(x).is(tau::wff_ex) || tau::get(x).is(tau::wff_all); }))
	{
		tref v = tau::get(q).first();
		if (application_of<node>(tau::get(q).second(), v))
			types.insert(tau::get(v).get_ba_type());
	}
	for (size_t type : types) {
		if (!pack_type_is_atomless<node>(type) && !pack_type_is_finite<node>(type))
		{
			r.error(code::type_error, "ex and all over functions need a "
				"Boolean algebra: " + ba_types<node>::name_or_invalid(type)
				+ " is none");
			return r;
		}
		translation<node> tr(type, names);
		tr.read_heads(n);
		tr.closed = get_free_vars<node>(n).empty();
		fid phi = tr.formula(n);
		if (std::ranges::any_of(tr.g.vars,
			[](const var_info& v) { return v.letters; }))
		{
			auto spread = get_free_vars<node>(n).empty()
				? letter_spread(tr.g).run(phi) : std::nullopt;
			if (!spread) {
				r.error(code::unsupported_operation, letters_message);
				return r;
			}
			phi = *spread;
		}
		elimination_options o;
#ifdef TAU_SECOND_ORDER_HAS_SOLVER
		// a sentence over a finite algebra all of whose constants are read
		// bit by bit; past the budget the coefficients are written out
		o.decide = [&tr](ir& g, const vids& F, fid f) -> std::optional<bool> {
			if (!g.C.bits() || !tr.C.all_read()) return std::nullopt;
			return cegar_decide(g, F, f, decision_budget);
		};
#endif
		eliminator e(tr.g, o);
		const fid psi = e.eliminate_all(phi);
		LOG_DEBUG << "Functions over " << ba_types<node>::name_or_invalid(type)
			<< " eliminated: constant " << e.st.constant << ", dropped "
			<< e.st.dropped << ", naming "
			<< e.st.naming << ", tuple " << e.st.tuple << ", pairs "
			<< e.st.pairs << ", pinned " << e.st.pinned << ", inequations "
			<< e.st.inequations << ", prefix " << e.st.prefix << ", horn " << e.st.horn
			<< ", fold " << e.st.fold << ", opened "
			<< e.st.opened << ", coefficients " << e.st.coefficients
			<< ", decided " << e.st.decided << ", left " << e.st.failed;
		n = tr.back(psi);
	}
	// what sits in a term or an atom that is not read
	return expand_functions<node>(n, names);
}

/// The outermost closed sentences in @p n that apply a variable of type sbf,
/// without functions. Such a variable is read in a closed formula, from the
/// outermost quantifier that closes it and not the one that binds it: what
/// stands around the sentence says nothing about it.
template <NodeType node>
result<tref> eliminate_closed_letters(tref n, size_t& names) {
	using tau = tree<node>;
	result<tref> r;
	auto letters = [](tref x) {
		return is_application<node>(x)
			&& tau::get(x)[0].get_string() == apply_letters; };
	if (!tau::get(n).find_top(letters)) return r.with_value(n);
	std::function<tref(tref)> rec = [&](tref x) -> tref {
		const auto& t = tau::get(x);
		if (r.has_error() || t.is(tau::bf) || !t.find_top(letters)) return x;
		if (is_child_quantifier<node>(x) && get_free_vars<node>(x).empty()) {
			auto e = eliminate_in<node>(x, names);
			tref out = e.has_value() ? e.value() : x;
			r.merge(std::move(e));
			return out;
		}
		trefs ch;
		for (tref c : t.children()) ch.push_back(rec(c));
		return std::ranges::equal(ch, t.get_children()) ? x
			: tau::get(t.value, ch);
	};
	tref out = rec(n);
	if (r.has_error()) return r;
	return r.with_value(out);
}

} // namespace detail

template <NodeType node>
result<tref> resolve_values(tref n) {
	result<tref> r;
	if (!has_application<node>(n)) return r.with_value(n);
	tref out = detail::apply_constants<node>(n, r);
	if (r.has_error()) return r;
	return r.with_value(out);
}

template <NodeType node>
result<tref> eliminate_functions(tref phi) {
	using tau = tree<node>;
	result<tref> r;
	if (!has_application<node>(phi)) return r.with_value(phi);
	TAU_TRY(phi, resolve_values<node>(phi));
	size_t names = detail::last_name<node>(phi);
	TAU_TRY(phi, detail::eliminate_closed_letters<node>(phi, names));
	subtree_unordered_map<node, tref> memo;
	auto binds_function = [](tref n) {
		while (tau::get(n).is(tau::wff) && tau::get(n).has_child()
			&& (tau::get(n)[0].is(tau::wff_ex)
				|| tau::get(n)[0].is(tau::wff_all)))
		{
			const auto& q = tau::get(n)[0];
			if (application_of<node>(q.second(), q.first())) return true;
			n = q.second();
		}
		return false;
	};
	std::function<tref(tref)> rec = [&](tref n) -> tref {
		const auto& t = tau::get(n);
		if (r.has_error() || t.is(tau::bf) || !t.has_child()) return n;
		if (auto it = memo.find(n); it != memo.end()) return it->second;
		tref out = n;
		if (t.is(tau::wff) && binds_function(n)) {
			auto e = detail::eliminate_in<node>(n, names);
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

template <NodeType node>
result<asked_functions<node>> open_functions(tref phi) {
	using tau = tree<node>;
	result<asked_functions<node>> r;
	std::vector<typename asked_functions<node>::mark> marks;
	phi = detail::take_marks<node>(phi, marks);
	TAU_TRY(phi, resolve_values<node>(phi));
	asked_functions<node> out{ phi, phi, {}, {}, {} };
	for (const auto& m : marks)
		if (!application_of<node>(phi, m.f)) out.unused.push_back(m);
	size_t names = detail::last_name<node>(phi);
	TAU_TRY(out.formula,
		detail::eliminate_closed_letters<node>(phi, names));
	TAU_TRY(out.formula, detail::open_letters<node>(out.formula, names,
		out.splits));
	for (tref v : trefs(get_free_vars<node>(out.formula))) {
		tref a = application_of<node>(out.formula, v);
		if (!a) continue;
		const size_t k = call_arguments<node>(a).size() - 1;
		typename asked_functions<node>::one f{ v,
			tau::get(a)[0].get_string() == apply_sbf, {} };
		const size_t type = tau::get(v).get_ba_type();
		for (point p(k); p; ++p)
			f.coefficients.push_back(detail::translation<node>
				::fresh_variable(names, type));
		out.formula = detail::over_coefficients<node>(out.formula, v,
			[&](const auto& at) {
				size_t a = 0;
				for (size_t i = at.size(); i-- > 0; ) a = 2 * a + at[i];
				return tau::get_typed(tau::bf, f.coefficients[a], type);
			});
		if (f.bits) for (tref c : detail::coefficients_in<node>(out.formula,
			f.coefficients)) out.formula = tau::build_wff_and(
				detail::is_bit<node>(c), out.formula);
		out.functions.push_back(std::move(f));
	}
	return r.with_value(std::move(out));
}

template <NodeType node>
void close_functions(const asked_functions<node>& asked,
	subtree_map<node, tref>& solution)
{
	using tau = tree<node>;
	detail::letters_apart<node>(asked, solution);
	// the solver gives its values to terms, and a term around a variable can
	// be built in more than one way: compare the variables
	auto take = [&solution](tref v) -> tref {
		auto it = std::ranges::find_if(solution, [v](const auto& kv) {
			tref k = kv.first;
			if (tau::get(k).is(tau::bf)) k = tau::trim(k);
			return tau::subtree_equals(k, v); });
		if (it == solution.end()) return tau::_0(tau::get(v).get_ba_type());
		tref value = tau::trim_right_sibling(it->second);
		solution.erase(it);
		return value;
	};
	subtree_map<node, trefs> coefficients;
	for (const auto& f : asked.functions) {
		trefs cs;
		for (tref c : f.coefficients) cs.push_back(take(c));
		coefficients.emplace(f.f, std::move(cs));
	}
	auto give = [&solution](tref v, tref value) {
		solution.insert_or_assign(tau::get(tau::bf, v), value); };
	for (const auto& s : asked.splits) {
		const size_t type = tau::get(s.v).get_ba_type();
		std::vector<trefs> parts;
		for (tref p : s.parts) {
			if (!s.function) { parts.push_back({ take(p) }); continue; }
			// a part that the formula does not apply may be any function
			auto it = coefficients.find(p);
			if (it != coefficients.end()) {
				parts.push_back(std::move(it->second));
				coefficients.erase(it);
			} else {
				trefs& unused = parts.emplace_back();
				for (point a(s.arity); a; ++a) unused.push_back(tau::_0(type));
			}
		}
		trefs cs;
		if (s.letters) {
			for (const auto& p : parts) cs.insert(cs.end(), p.begin(), p.end());
			give(s.v, detail::join_by_letters<node>(type, cs));
			continue;
		}
		for (size_t b = 0; b < parts[0].size(); ++b) {
			trefs at;
			for (const auto& p : parts) at.push_back(p[b]);
			cs.push_back(detail::join_by_letters<node>(type, at));
		}
		give(s.v, s.function ? detail::function_value<node>(type, cs) : cs[0]);
	}
	for (const auto& [f, cs] : coefficients)
		give(f, detail::function_value<node>(tau::get(f).get_ba_type(), cs));
	for (const auto& m : asked.unused)
		give(m.f, tau::_0(tau::get(m.f).get_ba_type()));
}

template <NodeType node>
tref put_functions(const asked_functions<node>& asked,
	const subtree_map<node, tref>& solution)
{
	using tau = tree<node>;
	size_t names = detail::last_name<node>(asked.written);
	tref n = detail::names_apart<node>(asked.written, names);
	for (tref f : trefs(get_free_vars<node>(asked.written))) {
		tref a = application_of<node>(asked.written, f);
		auto it = solution.find(tau::get(tau::bf, f));
		if (!a || it == solution.end()) continue;
		const size_t type = tau::get(f).get_ba_type();
		const bool letters = tau::get(a)[0].get_string() == apply_letters;
		tref value = it->second;
		auto write = [&](tref y) -> tref {
			const auto& b = tau::get(y);
			if (!b.is(tau::bf) || !b.child_is(tau::bf_ref)
				|| !is_application<node>(b[0].first())) return y;
			tref h = applied_variable<node>(b[0].first());
			if (!h || !tau::subtree_equals(h, f)) return y;
			trefs args = call_arguments<node>(b[0].first());
			if (letters) { // the constant in place of the variable
				args[0] = value;
				return build_application<node>(apply_letters, args, type);
			}
			subtree_map<node, tref> at;
			for (size_t i = 1; i < args.size(); ++i)
				at.emplace(tau::get(tau::bf, tau::build_variable(
					"x" + std::to_string(i), type)),
					tau::trim_right_sibling(args[i]));
			return rewriter::replace<node>(value, at);
		};
		n = post_order<node>(n).apply_unique(write);
	}
	return resolve_values<node>(n).value_or(n);
}

template <NodeType node>
void name_arguments(const asked_functions<node>& asked,
	subtree_map<node, tref>& solution)
{
	using tau = tree<node>;
	auto name = [&solution](tref f, size_t arguments) {
		auto it = solution.find(tau::get(tau::bf, f));
		if (it == solution.end()) return;
		const size_t type = tau::get(f).get_ba_type();
		trefs xs;
		for (size_t i = 1; i <= arguments; ++i) xs.push_back(tau::get(tau::bf,
			tau::build_variable("x" + std::to_string(i), type)));
		tref value = it->second;
		solution.erase(it);
		// written like the head of a definition, which is a call
		solution.emplace(tau::get_typed(tau::bf, tau::get_typed(tau::bf_ref,
			tau::build_ref(tau::get(f)[0].get_string(), xs), type), type),
			value);
	};
	for (const auto& s : asked.splits)
		if (s.function && !s.letters) name(s.v, s.arity);
	for (const auto& m : asked.unused) if (m.arity) name(m.f, m.arity);
	// one that was split is no function here, or has its name already
	for (const auto& f : asked.functions)
		if (std::ranges::none_of(asked.splits, [&f](const auto& s) {
			return tau::subtree_equals(s.v, f.f); }))
				name(f.f, static_cast<size_t>(
					std::bit_width(f.coefficients.size()) - 1));
}

} // namespace idni::tau_lang::second_order

#endif // __IDNI__TAU__SECOND_ORDER__SO_TAU_TMPL_H__
