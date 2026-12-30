// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file so_tau.tmpl.h
 * @brief Template implementations for so_tau.h.
 */

#ifndef __IDNI__TAU__SECOND_ORDER__SO_TAU_TMPL_H__
#define __IDNI__TAU__SECOND_ORDER__SO_TAU_TMPL_H__
#include "so_tau.h"
#include "../anti_prenex/foundations/dag.h"

#include <array>
#include <bit>
#include <type_traits>

// The solver of what is left (so_cegar.h) calls CaDiCaL, which is part of the
// cvc5 library: there where a pack links it, and where a shared library shows
// its symbols without exporting them by name.
#if defined(__linux__) && __has_include(<cvc5/cvc5.h>)
#define TAU_SECOND_ORDER_HAS_SOLVER 1
#include "so_cegar.h"
#include "so_pointwise.h"
#endif

namespace idni::tau_lang::second_order {

namespace detail {

/// Closed terms have one numbering. Between algebras only 0 and 1
/// have a number in common, so they need no tree of a particular type.
template <NodeType node, bool many>
struct closed_terms : constants {
	using tau = tree<node>;
	struct algebra {
		size_t type;
		subtree_unordered_map<node, cid> ids{};
	};
	std::conditional_t<many, std::vector<algebra>, std::array<algebra, 1>> sorts;
	trefs table;
	std::vector<sid> sids;
	std::map<cid, std::optional<bool>> judged;

	size_t type_of(sid s) const { return sorts[s].type; }
	sid sid_of(cid c) const { return many ? sids[c] : 0; }
	cid add(tref t, sid s = 0) {
		t = tau::trim_right_sibling(t);
		auto [it, fresh] = sorts[s].ids.try_emplace(t, static_cast<cid>(table.size()));
		if (fresh) {
			table.push_back(t);
			if constexpr (many) sids.push_back(s);
		}
		return it->second;
	}
	cid zero() override { return 0; }
	cid one() override { return 1; }
	cid meet(cid a, cid b) override {
		if (many && a < 2) return a ? b : 0;
		if (many && b < 2) return b ? a : 0;
		return add(fuse_constants<node>(tau::build_bf_and(table[a], table[b])), sid_of(a));
	}
	cid join(cid a, cid b) override {
		if (many && a < 2) return a ? 1 : b;
		if (many && b < 2) return b ? 1 : a;
		return add(fuse_constants<node>(tau::build_bf_or(table[a], table[b])), sid_of(a));
	}
	cid ring_sum(cid a, cid b) override {
		if (many && a < 2) return a ? complement(b) : b;
		if (many && b < 2) return b ? complement(a) : a;
		return add(fuse_constants<node>(tau::build_bf_xor(table[a], table[b])), sid_of(a));
	}
	cid complement(cid a) override {
		if (many && a < 2) return 1 - a;
		return add(fuse_constants<node>(tau::build_bf_neg(table[a])), sid_of(a));
	}
	std::string to_string(cid a) override {
		if (many && a < 2) return a ? "1" : "0";
		return TAU_TO_STR(table[a]);
	}
	std::optional<bool> is_zero(cid a) override {
		if (many && a < 2) return a == 0;
		if (auto it = judged.find(a); it != judged.end()) return it->second;
		return judged[a] = judge(table[a], type_of(sid_of(a)));
	}
	static std::optional<bool> judge(tref t, size_t type) {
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
};

/// Over one algebra the letters and digits of a constant have a fixed meaning.
template <NodeType node>
struct tree_constants : closed_terms<node, false> {
	using base = closed_terms<node, false>;
	using base::table, base::add;
	explicit tree_constants(size_t type) : type(type) {
		this->sorts[0].type = type;
		add(tree<node>::_0(type));
		add(tree<node>::_1(type));
	}
	size_t type;
	static sid sort_of(size_t) { return 0; }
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
};

template <NodeType node>
tref argument(size_t type, size_t i, bool letters = false) {
	using tau = tree<node>;
	const auto name = "x" + std::to_string(i);
	return letters ? pack_letter_constant<node>(type, name)
		: tau::get(tau::bf, tau::build_variable(name, type));
}

/// The functions of a formula over one algebra, for the translation.
template <NodeType node>
struct function_symbols {
	using tau = tree<node>;
	struct head { unsigned arity; std::string apply; };

	explicit function_symbols(size_t type) : C(type) {}
	tree_constants<node> C;
	/// Has the formula to read no free variable?
	bool closed = false;
	/// The widest numbers whose order is read bit by bit. A comparison of wider
	/// ones is not refused: functions in it leave by their coefficients.
	static constexpr unsigned max_order_bits = 16;
	subtree_map<node, head> heads;       // the functions over this type

	/// Records the functions applied anywhere in @p n over this type.
	void read_heads(tref n) {
		for (tref a : tau::get(n).select_all(is_application<node>)) {
			tref v = applied_variable<node>(a);
			if (!v || tau::get(v).get_ba_type() != C.type) continue;
			const unsigned k = static_cast<unsigned>(application_arity<node>(a));
			auto [it, fresh] = heads.try_emplace(tau::trim_right_sibling(v),
				head{ k, tau::get(a)[0].get_string() });
			if (!fresh && it->second.apply == apply_letters)
				it->second.arity = std::max(k, it->second.arity);
		}
	}

	bool is_algebra(size_t type) const { return type == C.type; }
	/// Is the order in the comparison @p w read? Over one bit and without bits
	/// it is the algebra's; over more it is the order of numbers. That one is
	/// read bit by bit where a function stands in it or the whole formula is to
	/// be decided, and otherwise stays the comparison that it is.
	bool reads_order(tref w, size_t) {
		const unsigned m = C.bits();
		return m <= 1 || (m <= max_order_bits && (closed
			|| tau::get(w).find_top(is_application<node>)));
	}
	vid new_variable(ir& g, tref v) const {
		const std::string name = TAU_TO_STR(v);
		auto h = heads.find(v);
		const vid x = h == heads.end() ? g.new_var(name)
			: g.new_fn(name, h->second.arity, h->second.apply == apply_sbf);
		if (h != heads.end()) g.vars[x].letters = h->second.apply == apply_letters;
		return x;
	}
};

/// Whether the body uses the variable of this term or formula quantifier.
template <NodeType node>
bool uses_binder(const tree<node>& q) {
	return anti_prenexing::free_in<node>(q.second(), q.first());
}

/// The translation of one formula, there and back. @p Symbols has the constants
/// of the algebras and knows what a variable stands for: an element, and besides a
/// function over one algebra (function_symbols) or an operator between two
/// (operator_symbols in so_tau_operators.tmpl.h).
template <NodeType node, typename Symbols = function_symbols<node>>
struct translation : Symbols {
	using tau = tree<node>;
	using Symbols::C;
	/// A function is applied in a term, an operator in an atom of its own.
	static constexpr bool functions =
		std::is_same_v<Symbols, function_symbols<node>>;

	translation(const auto& over, size_t& names)
		: Symbols(over), g(C), op(g), names(names) {}
	ir g;
	ops op;
	size_t& names;                       // the counter of fresh names
	subtree_map<node, vid> ids;
	std::map<vid, tref> variables;
	trefs leaves, opaques;
	subtree_unordered_map<node, tid> tmemo;
	subtree_unordered_map<node, fid> fmemo;
	std::map<std::pair<tid, sid>, tref> tback;
	std::map<tid, letter_spread::projection> projections;
	std::map<fid, tref> fback;

	// --- there --------------------------------------------------------------------

	vid id_of(tref v) {
		v = tau::trim_right_sibling(v);
		if (auto it = ids.find(v); it != ids.end()) return it->second;
		const vid x = this->new_variable(g, v);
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
	/// The algebra of the term @p t.
	sid algebra_of(tref t) { return C.sort_of(tau::get(t).get_ba_type()); }
	tid leaf(tref t) {
		const sid s = algebra_of(t);
		const varset fv = free_of(t);
		if (fv.empty() && !tau::get(t).find_top([](tref n) {
			const auto& x = tau::get(n);
			return x.is(tau::ref) || x.is(tau::capture) || x.is(tau::variable); }))
				return g.cst(C.add(t, s));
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
	/// Different scopes can return projections of the same parameter.
	/// An omitted argument of an element is its own letter.
	tid at_letters(vid v, std::vector<tid> args = {}) {
		while (args.size() < g.vars[v].arity)
			args.push_back(g.cst(C.add(argument<node>(C.type, args.size() + 1, true))));
		return g.app(v, std::move(args));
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
		case tau::ba_constant: return g.cst(C.add(t, algebra_of(t)));
		case tau::variable:
			// a constant <:c> is an element that is given, like a free variable
			if constexpr (!functions) return g.var(id_of(c.get()));
			else {
				if (c.get_ba_type() != C.type) return leaf(t);
				const auto& vs = get_free_vars<node>(t);
				if (vs.empty()) return leaf(t); // a constant <:c> with its own value
				const vid x = id_of(vs.front());
				if (g.vars[x].letters) return at_letters(x);
				return g.is_fn(x) ? leaf(t) : g.var(x);
			}
		case tau::bf_ref:
			if constexpr (functions)
				if (is_application<node>(c.first())) return application(t, c.first());
			return leaf(t);
		case tau::bf_fall: case tau::bf_fex: {
			const tid u = term(c.second());
			if (!uses_binder<node>(c)) return u;
			const vid v = id_of(c.first());
			if constexpr (functions) if (g.is_fn(v)) {
				if (op.hidden_in_leaf(u, vidset{ v })) return leaf(t);
				return op.quantify_letters(u, v, c.is(tau::bf_fex));
			}
			auto a = op.subst(u, { { { v, g.zero() } }, {} });
			auto b1 = op.subst(u, { { { v, g.one() } }, {} });
			if (!a || !b1) return leaf(t);
			return c.is(tau::bf_fall) ? g.conj(*a, *b1) : g.disj(*a, *b1);
		}
		default: return leaf(t);
		}
	}
	tid application(tref t, tref call) {
		const trefs args = call_arguments<node>(call);
		std::vector<tid> as;
		for (size_t i = 1; i < args.size(); ++i) as.push_back(term(args[i]));
		if (tref v = applied_variable<node>(call); v) {
			if (tau::get(v).get_ba_type() != C.type) return leaf(t);
			const vid f = id_of(v);
			if (g.vars[f].letters) return at_letters(f, std::move(as));
			if (!g.is_fn(f) || g.vars[f].arity != as.size()) return leaf(t);
			return g.app(f, std::move(as));
		}
		return leaf(t); // a constant (resolve_values has written it out)
	}

	fid formula(tref w) {
		if (auto it = fmemo.find(w); it != fmemo.end()) return it->second;
		const fid r = read_formula(w);
		fmemo.emplace(tau::trim_right_sibling(w), r);
		return r;
	}
	/// @hemi(@in(h, t), @out(h', y)) is h(t) = y.
	fid application(tref w) {
		tref in = Symbols::part(w, 0), out = Symbols::part(w, 1);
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
		if constexpr (!functions)
			if (Symbols::is_atom(w)) return application(w);
		if (!b.is(tau::wff) || !b.has_child()) return opaque(w);
		const auto& c = b[0];
		auto l = [&] { return formula(c.first()); };
		auto r = [&] { return formula(c.second()); };
		// an atom of two terms of one algebra
		auto here = [&] {
			const size_t type = tau::get(c.first()).get_ba_type();
			return type == tau::get(c.second()).get_ba_type()
				&& this->is_algebra(type); };
		auto order = [&](bool swap, bool strict, bool negated) {
			const size_t type = tau::get(c.first()).get_ba_type();
			if (!here() || !this->reads_order(w, type)) return opaque(w);
			tref x = swap ? c.second() : c.first(),
				y = swap ? c.first() : c.second();
			fid f;
			if (pack_modular_width<node>(type) > 1) {
				// a total order: x < y is !(y <= x)
				if (strict) std::swap(x, y);
				const tid a = term(x), b = term(y);
				if (op.holds_leaf(a) || op.holds_leaf(b)) return opaque(w);
				const auto below = op.numeric_below(a, b);
				if (!below) return opaque(w);
				f = strict ? g.neg(*below) : *below;
			} else {
				const tid a = term(x), b = term(y);
				f = g.eq0(g.conj(a, g.neg(b)));
				if (strict) f = g.conj(f, g.ne0(g.xr(a, b)));
			}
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
			if constexpr (!functions)
				if (this->ranges.contains(c.first())) return r();
			// A time variable can occur without being free. Leave its block unread.
			if (!uses_binder<node>(c)) return occurs(c.first(), c.second()) ? opaque(w) : r();
			const vid x = id_of(c.first());
			return g.quant(c.is(tau::wff_ex) ? fk::ex : fk::all, { x }, r());
		}
		case tau::bf_eq: case tau::bf_neq: {
			if (!here()) return opaque(w);
			const fid eq = g.eq({ term(c.first()), term(c.second()) });
			return c.is(tau::bf_eq) ? eq : g.neg(eq);
		}
		case tau::bf_lteq: return order(false, false, false);
		case tau::bf_gteq: return order(true, false, false);
		case tau::bf_nlteq: return order(false, false, true);
		case tau::bf_ngteq: return order(true, false, true);
		case tau::bf_lt: return order(false, true, false);
		case tau::bf_gt: return order(true, true, false);
		case tau::bf_nlt: return order(false, true, true);
		case tau::bf_ngt: return order(true, true, true);
		default: break;
		}
		return opaque(w);
	}

	// --- and back --------------------------------------------------------------------

	/// The algebra of a term; every term but 0 and 1 has one.
	std::optional<sid> sort(tid t) {
		const tnode& n = g.t(t);
		switch (n.k) {
		case tk::var: case tk::app: return g.vars[n.a].sort;
		case tk::cst: return C.sid_of(n.a);
		case tk::leaf: return algebra_of(leaves[n.a]);
		default:
			for (tid c : n.ch) if (auto s = sort(c)) return s;
			return std::nullopt;
		}
	}
	tref variable(vid x) {
		auto [it, fresh] = variables.try_emplace(x, nullptr);
		if (fresh) it->second = fresh_variable<node>(names, C.type_of(g.vars[x].sort));
		return it->second;
	}
	tref back_t(tid t, sid s = 0) {
		if (auto it = tback.find({ t, s }); it != tback.end()) return it->second;
		const tnode& n = g.t(t);
		auto ch = [&](size_t i) { return back_t(n.ch[i], s); };
		tref r = nullptr;
		switch (n.k) {
		case tk::zero: r = tau::_0(C.type_of(s)); break;
		case tk::one: r = tau::_1(C.type_of(s)); break;
		case tk::var:
			if (auto it = projections.find(t); it != projections.end())
				r = projection<node>(back_t(it->second.term, s), it->second.bits);
			else r = tau::get(tau::bf, variable(n.a));
			break;
		case tk::cst: r = C.table[n.a]; break;
		case tk::leaf: r = leaves[n.a]; break;
		case tk::neg: r = tau::build_bf_neg(ch(0)); break;
		case tk::conj: case tk::disj: case tk::xr: {
			// the first operand first: a new variable is named when it is met
			const tref a = ch(0), b = ch(1);
			r = n.k == tk::conj ? tau::build_bf_and(a, b)
				: n.k == tk::disj ? tau::build_bf_or(a, b)
				: tau::build_bf_xor(a, b);
			break;
		}
		case tk::app:
			if constexpr (functions) {
				trefs args{ tau::get(tau::bf, variable(n.a)) };
				for (size_t i = 0; i < n.ch.size(); ++i) args.push_back(ch(i));
				const auto& f = g.vars[n.a];
				r = build_application<node>(f.letters ? apply_letters
					: f.bool_coeffs ? apply_sbf : apply_bf, args, C.type);
			}
			break; // of an operator none is left
		}
		DBG(assert(r != nullptr);)
		tback[{ t, s }] = r;
		return r;
	}
	std::optional<fid> spread(letter_spread& s, fid phi,
		const vids& asked = {})
	{
		if constexpr (functions) s.letters = [this](cid c) {
			return pack_constant_letters<node>(C.type, C.table[c]);
		};
		auto result = s.run(phi, asked);
		if (result) projections = std::move(s.projections);
		return result;
	}
	tref back(fid f) {
		if (auto it = fback.find(f); it != fback.end()) return it->second;
		const fnode& n = g.f(f);
		tref r = nullptr;
		switch (n.k) {
		case fk::t: r = tau::_T(); break;
		case fk::f: r = tau::_F(); break;
		case fk::eq0: case fk::ne0: {
			const tnode& t = g.t(n.a);
			const sid s = sort(n.a).value_or(0);
			if (t.k == tk::xr) {
				const tref a = back_t(t.ch[0], s), b = back_t(t.ch[1], s);
				r = tau::build_bf_eq(a, b);
			} else r = tau::build_bf_eq_0(back_t(n.a, s));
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

/// The variable that the quantifier @p x binds, over a formula or in a term, or
/// nullptr where @p x is no quantifier.
template <NodeType node>
tref bound_variable(tref x) {
	using tau = tree<node>;
	const auto& t = tau::get(x);
	if (!t.has_child() || !is_logical_or_functional_quant<node>(t.first()))
		return nullptr;
	tref v = tau::trim_right_sibling(t[0].first());
	return tau::get(v).is(tau::variable) ? v : nullptr;
}

/// The quantifier @p x with its variable under the name @p name.
template <NodeType node>
tref with_binder_named(tref x, const std::string& name) {
	using tau = tree<node>;
	const auto& t = tau::get(x);
	const auto& q = t[0];
	tref v = tau::trim_right_sibling(q.first());
	tref w = tau::build_variable(name, tau::get(v).get_ba_type());
	return tau::get(t.value, tau::get(q.value, w, tau_lang::substitute<node>(
		tau::trim_right_sibling(q.second()),
		tau::get(tau::bf, v), tau::get(tau::bf, w))));
}

/// @p n with every bound variable renamed to a name no other binder has.
template <NodeType node>
tref names_apart(tref n, size_t& names) {
	using tau = tree<node>;
	auto rename = [&names](tref x) -> tref {
		if (!bound_variable<node>(x) || !uses_binder<node>(tau::get(x)[0])) return x;
		return with_binder_named<node>(x, "b@" + std::to_string(++names));
	};
	return post_order<node>(n).apply_unique(rename);
}

/// A constant uses only the arguments whose letters occur in it.
template <NodeType node>
tref constant_at(tref c, std::span<const tref> zs) {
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

template <NodeType node>
bool applies_letters(tref a) {
	return is_application<node>(a)
		&& tree<node>::get(a)[0].get_string() == apply_letters;
}

/// A term quantifier can stand outside every formula quantifier, and
/// expansion of a definition can expose the first application of its variable.
template <NodeType node>
tref quantified_value(tref t) {
	using tau = tree<node>;
	size_t names = last_name<node>(t);
	translation<node> tr(tau::get(t)[0][0].get_ba_type(), names);
	tref apart = names_apart<node>(tau::trim_right_sibling(t), names);
	tr.read_heads(apart);
	tref value = tr.back_t(tr.term(apart));
	if (value != apart) return value;
	// Under arithmetic the join or meet is the one over the coefficients. A
	// pending definition can still hold the variable.
	const auto& q = tau::get(apart)[0];
	tref f = tau::trim_right_sibling(q.first());
	tref a = application_of<node>(q.second(), f);
	if (!a || tau::get(a)[0].get_string() != apply_bf
		|| given_function<node>(q.second(), f)) return t;
	function_table table{ f };
	value = open_table<node>(tau::trim_right_sibling(q.second()), table, names);
	for (const auto& [_, c] : table.coefficients)
		value = q.is(tau::bf_fex) ? tau::build_bf_fex(c, value)
			: tau::build_bf_fall(c, value);
	// a value applied at its letters has the coefficients in it now
	return resolve_values<node>(value).value_or(value);
}

/// The term @p t that a definition gave, at the arguments @p zs, or nullptr
/// where a call in it is not expanded yet. A comparison with a function
/// requires a constant. Letter substitution also accepts an open term.
template <NodeType node>
tref value_at(tref t, std::span<const tref> zs, result<tref>& r, bool letters = false) {
	using tau = tree<node>;
	const auto& b = tau::get(t);
	const auto& c = b[0];
	switch (c.get_type()) {
	case tau::bf_t: case tau::bf_f: return tau::trim_right_sibling(t);
	case tau::ba_constant: return constant_at<node>(t, zs);
	case tau::bf_fex: case tau::bf_fall:
		if (letters) {
			tref value = quantified_value<node>(t);
			if (is_functional_quantifier<node>(tau::get(value).first())) return nullptr;
			return value_at<node>(value, zs, r, true);
		}
		break;
	case tau::bf_neg: case tau::bf_and: case tau::bf_or: case tau::bf_xor:
	case tau::bf_nand: case tau::bf_nor: case tau::bf_xnor: {
		trefs ch;
		bool open = false;
		for (tref x : c.children()) {
			ch.push_back(value_at<node>(x, zs, r, letters));
			open = open || !ch.back();
		}
		return open ? nullptr : tau::get(b.value, tau::get(c.value, ch));
	}
	default: break;
	}
	if (letters) {
		// A substitution may have put a term in the place of a. In
		// a(us)(zs) it is the arguments us that are read at zs, and
		// the remaining zs replace letters which us did not reach. The
		// coefficients 0 and 1 of a function hold no letters.
		trefs args;
		std::string kind = apply_letters;
		if (c.is(tau::variable)) args.push_back(tau::trim_right_sibling(t));
		else if (tref a = term_application<node>(t)) {
			kind = tau::get(a)[0].get_string();
			if (kind != apply_letters && kind != apply_sbf) return nullptr;
			args = call_arguments<node>(a);
			for (size_t i = 1; i < args.size(); ++i) {
				args[i] = value_at<node>(args[i], zs, r, true);
				if (!args[i]) return nullptr;
			}
		} else return nullptr;
		if (kind == apply_letters)
			for (size_t i = args.size() - 1; i < zs.size(); ++i)
				args.push_back(zs[i]);
		return build_application<node>(kind, args, b.get_ba_type());
	}
	if (!c.find_top(is<node, tau::ref>) && !r.has_error())
		r.error(code::type_error, "a definition gives an element that is no "
			"constant where a function stands", {{ label::value,
				truncate_for_message(TAU_TO_STR(t)) }});
	return nullptr;
}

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
	return rewrite_applications<node>(n, [&](tref x, tref a) -> tref {
		const auto& name = tau::get(a)[0].get_string();
		if (!name.starts_with(asked_prefix)) return x;
		tref f = applied_variable<node>(a);
		if (std::ranges::none_of(marks, [f](const auto& m) {
			return tau::subtree_equals(m.f, f); }))
				marks.push_back({ tau::trim_right_sibling(f),
					name.ends_with(apply_letters) ? 0 : application_arity<node>(a) });
		return tau::_0(tau::get(f).get_ba_type());
	});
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
	tref call = tau::get(n).find_top(applies_letters<node>);
	if (!call) return r.with_value(n);
	const size_t type = tau::get(call_arguments<node>(call).front()).get_ba_type();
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
	const auto parts = tr.spread(s, phi, asked);
	if (!parts) return r.with_value(expand_functions<node>(n, names));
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

/// Solve for the values forced by the clauses. A symbolic value is tied
/// to its parameter term in the same problem as the conflict condition,
/// so the ordinary solver chooses the parameters just once.
template <NodeType node>
void open_horn(asked_functions<node>& out, trefs& fs, size_t& names) {
	using tau = tree<node>;
	if (fs.empty() || !out.splits.empty()) return;
	const auto& root = tau::get(out.formula);
	if (!root.child_is(tau::wff_all) && !(root.child_is(tau::wff_and)
		&& root.find_top(is<node, tau::wff_all>))) return;
	const size_t type = tau::get(fs.front()).get_ba_type();
	for (tref f : fs) if (tau::get(f).get_ba_type() != type) return;
	size_t fresh = names;
	translation<node> tr(type, fresh);
	tref n = names_apart<node>(tau::trim_right_sibling(out.formula), fresh);
	tr.read_heads(n);
	vidset F, taken;
	for (tref f : fs) F.insert(tr.id_of(f));
	std::vector<fid> parts;
	auto record = [&](const horn_matrix& h, vid v) {
		function_table table{ tr.variable(v), tr.g.vars[v].arity };
		table.dual = h.dual(v);
		for (tid t : h.samples(v)) {
			if (t == tr.g.zero() || t == tr.g.one()) {
				table.samples.push_back(tr.back_t(t));
				continue;
			}
			const vid c = tr.g.fresh("c");
			table.samples.push_back(tr.variable(c));
			parts.push_back(tr.g.eq(tr.g.var(c), t));
		}
		out.functions.push_back(std::move(table));
		taken.insert(v);
	};
	const auto ms = tr.op.members(tr.formula(n), fk::conj);
	for (const auto& part : tr.op.grouped(ms, F)) {
		fid q = tr.g.conj(part);
		if (tr.g.f(q).k == fk::all) {
			vidset in;
			for (vid v : tr.g.fv(q)) if (F.contains(v)) in.insert(v);
			if (!in.empty()) {
				horn_matrix h(tr.g);
				if (auto r = h.run(in, q, &tr.op)) {
					q = *r;
					for (vid v : in) if (!tr.g.mentions(q, v)) record(h, v);
				}
			}
		}
		parts.push_back(q);
	}
	if (taken.empty()) return;
	const fid rest = tr.g.conj(std::move(parts));
	std::erase_if(fs, [&](tref f) {
		const vid v = tr.id_of(f);
		if (taken.contains(v)) return true;
		if (tr.g.mentions(rest, v)) return false;
		out.unused.push_back({ f, tr.g.vars[v].arity });
		return true;
	});
	out.formula = tr.back(rest);
	names = fresh;
}

/// A single remaining function may have a solution in its formal arguments.
/// A split table needs the ordinary reconstruction from its parts.
template <NodeType node>
bool open_symbolic(asked_functions<node>& out, tref v, size_t& names) {
	using tau = tree<node>;
	if (!tau::get(out.formula).find_top(is<node, tau::wff_all>)
		|| get_var_name<node>(v).find('@') != std::string::npos) return false;
	auto split = std::ranges::find_if(out.splits, [&](const auto& s) {
		return tau::subtree_equals(v, s.v); });
	const bool letters = split != out.splits.end();
	if (letters && (!split->letters || split->parts.size() != 1
		|| !tau::subtree_equals(v, split->parts.front()))) return false;
	const size_t type = tau::get(v).get_ba_type();
	size_t fresh = names;
	translation<node> tr(type, fresh);
	tref n = names_apart<node>(tau::trim_right_sibling(out.formula), fresh);
	tr.read_heads(n);
	if (tr.heads.size() != 1) return false;
	const vid f = tr.id_of(v);
	const fid phi = tr.formula(n);
	ir& g = tr.g;
	if (!tr.leaves.empty() || !tr.opaques.empty() || !g.is_fn(f)
		|| !g.mentions(phi, f)) return false;
	vids params;
	for (vid p : g.fv(phi)) if (p != f) {
		if (g.is_fn(p) || !tau::get(tr.variable(p)).child_is(tau::var_name)) return false;
		params.push_back(p);
	}
	const auto value = eliminator(g).solve_for(f, phi, params);
	if (!value) return false;
	out.formula = tr.back(value->rest);
	// The scalar residual can bind a variable used as a formal argument here.
	tr.tback.clear();
	for (size_t i = 0; i < value->args.size(); ++i)
		tr.tback[{ g.var(value->args[i]), 0 }] = argument<node>(type, i + 1, letters);
	tref term = tr.back_t(value->term);
	if (letters) {
		term = fuse_constants<node>(term);
		out.splits.erase(split);
	}
	out.functions.push_back({ v, value->args.size(), letters, {}, { term } });
	names = fresh;
	return true;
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
	for (const auto& f : asked.functions) reaches(f.f, static_cast<unsigned>(f.arity));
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
	v.reserve(cs.size());
	for (tref c : cs) v.push_back(C.add(c));
	for (size_t i = 1; v.size() > 1; ++i) {
		const cid x = C.add(argument<node>(type, i, true)), nx = C.complement(x);
		for (size_t a = 0; a < v.size(); a += 2)
			v[a / 2] = v[a] == v[a + 1] ? v[a]
				: C.join(C.meet(nx, v[a]), C.meet(x, v[a + 1]));
		v.resize(v.size() / 2);
	}
	return C.table[v[0]];
}

/// A printed minterm omits only arguments unused in the whole table.
/// A sparse table can have more arguments than bits in a word.
template <NodeType node>
tref at_point(size_t type, tref c, size_t k, bool letters, auto bit, size_t omit = 0) {
	using tau = tree<node>;
	if (tau::get(c).equals_0()) return c;
	for (size_t i = 0; i < k; ++i, omit >>= 1) {
		if (omit & 1) continue;
		tref x = argument<node>(type, i + 1, letters);
		c = tau::build_bf_and(c, bit(i) ? x : tau::build_bf_neg(x));
	}
	return c;
}

/// The function with the minterm coefficients @p cs as a term over those of
/// x1, x2, ... that it depends on.
template <NodeType node>
tref function_value(size_t type, const trefs& cs) {
	using tau = tree<node>;
	size_t used = 0;
	for (size_t bit = 1; bit < cs.size(); bit <<= 1)
		for (size_t a = 0; a < cs.size(); ++a)
			if (!(a & bit) && !tau::subtree_equals(cs[a], cs[a | bit])) {
				used |= bit;
				break;
			}
	if (!used) return cs[0];
	const size_t k = static_cast<size_t>(std::bit_width(used));
	tref value = tau::_0(type);
	for (size_t a = 0; a < cs.size(); ++a) if (!(a & ~used))
		value = tau::build_bf_or(value, at_point<node>(type, cs[a], k, false,
			[a](size_t i) { return (a >> i) & 1; }, ~used));
	return value;
}

/// Restore an element or function from the points the formula used.
/// Missing points have value zero. A complete table has its usual order,
/// first argument changing fastest.
template <NodeType node>
tref close_table(size_t type, const coefficient_map& values, bool letters) {
	using tau = tree<node>;
	if (values.empty()) return tau::_0(type);
	const auto k = values.begin()->first.size();
	if (std::has_single_bit(values.size())
		&& size_t(std::bit_width(values.size()) - 1) == k) {
		trefs cs;
		for (point p(k); p; ++p) cs.push_back(values.at(p.bits));
		return letters ? join_by_letters<node>(type, cs) : function_value<node>(type, cs);
	}
	tref sum = tau::_0(type);
	for (const auto& [p, c] : values)
		sum = tau::build_bf_or(sum, at_point<node>(type, c, k, letters,
			[&](size_t i) { return p[i]; }));
	return letters ? fuse_constants<node>(sum) : sum;
}

/// The work units that one sentence may take at its points, and that one question
/// about bits may take (so_cegar.h).
inline constexpr uint64_t decision_budget = 20000000;

/// The outermost quantifier @p n, which binds a function, without functions.
template <NodeType node>
result<tref> eliminate_in(tref n, size_t& names) {
	using tau = tree<node>;
	result<tref> r;
	n = names_apart<node>(tau::trim_right_sibling(n), names);
	// The base types of the functions bound in n, by their names: a type gets its
	// number when the session first meets it.
	std::map<std::string, size_t> types;
	for (tref q : tau::get(n).select_all(is_quantifier<node>)) {
		tref v = tau::get(q).first();
		if (!application_of<node>(tau::get(q).second(), v)) continue;
		const size_t type = tau::get(v).get_ba_type();
		types.emplace(ba_types<node>::name_or_invalid(type), type);
	}
	for (const auto& [name, type] : types) {
		if (!pack_type_is_atomless<node>(type) && !pack_type_is_finite<node>(type))
		{
			r.error(code::type_error, "ex and all over functions need a "
				"Boolean algebra: " + name + " is none");
			return r;
		}
		translation<node> tr(type, names);
		tr.read_heads(n);
		tr.closed = get_free_vars<node>(n).empty();
		fid phi = tr.formula(n);
		if (std::ranges::any_of(tr.g.vars,
			[](const var_info& v) { return v.letters; }))
		{
			letter_spread s(tr.g);
			const auto spread = tr.spread(s, phi);
			if (!spread) continue; // expand in the tree, including unread parts
			phi = *spread;
		}
		elimination_options o;
#ifdef TAU_SECOND_ORDER_HAS_SOLVER
		// over {0, 1} where the points can be asked apart, else, for a closed
		// sentence, over a finite algebra all of whose constants are read bit
		// by bit; past the budget the other rules go on. The points
		// take a zero test for each minterm of the constants, too many
		// questions for an oracle.
		uint64_t left = decision_budget;
		o.decide = [&tr, &left, type](ir& g, const vids& F, fid f)
			-> std::optional<fid>
		{
			const fid block = g.ex(F, f);
			const bool closed = g.fv(block).empty();
			pointwise at_points(g, [&](fid p) {
				return cegar_decide(g, {}, p, left, { .width = 1 }); });
			if (left && (!closed || g.C.bits() != 1) && !pack_type_uses_oracle<node>(type))
				if (const auto r = at_points.eliminate(block)) return r;
			if (!closed || !g.C.bits() || !tr.C.all_read()) return std::nullopt;
			const auto r = cegar_decide(g, F, f, decision_budget);
			if (!r) return std::nullopt;
			return *r ? g.T() : g.F();
		};
#endif
		eliminator e(tr.g, o);
		const fid psi = e.eliminate_all(phi);
		TAU_LOG_METHOD << "Functions over " << ba_types<node>::name_or_invalid(type)
			<< " eliminated: own variables " << e.st.own << ", constant "
			<< e.st.constant << ", dropped "
			<< e.st.dropped << ", naming "
			<< e.st.naming << ", tuple " << e.st.tuple << ", pairs "
			<< e.st.pairs << ", pinned " << e.st.pinned << ", closure "
			<< e.st.closure << ", inequations " << e.st.inequations
			<< ", prefix " << e.st.prefix << ", horn " << e.st.horn
			<< ", Horn clauses " << e.st.horn_clauses
			<< ", fold " << e.st.fold << ", opened "
			<< e.st.opened << ", coefficients " << e.st.coefficients
			<< ", decided " << e.st.decided << ", over functions " << e.st.inner
			<< ", left " << e.st.failed;
		n = tr.back(psi);
	}
	// what sits in a term or an atom that is not read
	return r.with_value(expand_functions<node>(n, names));
}

/// Eliminate each outermost matching quantifier once, stopping at terms.
/// A temporal operator in its scope leaves the inner blocks to be tried.
template <NodeType node>
result<tref> eliminate_blocks(tref phi, result<tref> r, auto binds,
	auto temporal, auto eliminate)
{
	using tau = tree<node>;
	size_t names = last_name<node>(phi);
	subtree_unordered_map<node, tref> memo;
	std::function<tref(tref)> rec = [&](tref n) -> tref {
		const auto& t = tau::get(n);
		if (r.has_error() || t.is(tau::bf) || !t.has_child()) return n;
		if (auto it = memo.find(n); it != memo.end()) return it->second;
		tref out = n;
		if (is_child_quantifier<node>(n) && binds(n) && !t.find_top(temporal)) {
			auto e = eliminate(n, names);
			if (e.has_value()) out = e.value();
			r.merge(std::move(e));
		} else out = map_children<node, false>(n, rec);
		memo.emplace(tau::trim_right_sibling(n), out);
		return out;
	};
	tref out = rec(phi);
	if (r.has_error()) return r;
	return r.with_value(out);
}

} // namespace detail

template <NodeType node>
tref horn_bits(tref phi) {
	using tau = tree<node>;
	auto prefix = [](tref n) -> tref {
		if (!is_child_quantifier<node>(n)) return n;
		const size_t type = tau::get(tau::get(n)[0].first()).get_ba_type();
		if (!type || type == untyped_type_id<node>()
			|| pack_modular_width<node>(type) != 1 || has_application<node>(n)
			|| !get_free_vars<node>(n).empty()) return n;
		size_t names = 0;
		detail::translation<node> tr(type, names);
		const fid f = tr.formula(n);
		if (!tr.leaves.empty() || !tr.opaques.empty()) return n;
		const auto r = horn_matrix(tr.g).run({}, f);
		return r ? tr.back(*r) : n;
	};
	// A temporal body can contain several such sentences. Try each
	// prefix once, never its successive suffixes.
	if (is_child_quantifier<node>(phi)) return prefix(phi);
	auto enter = [](tref n) {
		return while_is_formula<node>(n) && !is_quantifier<node>(n);
	};
	return pre_order<node>(phi).apply_unique_until_change(prefix, enter);
}

/// @p n with every constant that is applied to arguments written out, and
/// every value of a definition that is read as a function.
template <NodeType node>
result<tref> resolve_values(tref n) {
	using tau = tree<node>;
	result<tref> r;
	if (!has_application<node>(n)) return r.with_value(n);
	auto resolve = [&r](tref y) {
		const auto& b = tau::get(y);
		if (!b.is(tau::bf) || !b.has_child()) return y;
		if (is_functional_quantifier<node>(b.first()))
			return application_of<node>(b[0].second(), b[0].first())
				? detail::quantified_value<node>(y) : y;
		tref a = detail::term_application<node>(y);
		// A difference over quantified coordinates is read as two
		// translates of the same table, including when solving for it.
		if (!a) return detail::complementary_arguments<node>(y, true);
		if (applied_variable<node>(a)) return y;
		const trefs args = call_arguments<node>(a);
		const auto zs = std::span(args).subspan(1);
		const auto& kind = tau::get(a)[0].get_string();
		tref u = kind == apply_value || kind == apply_letters
			? detail::value_at<node>(args[0], zs, r, kind == apply_letters)
			: detail::constant_at<node>(args[0], zs);
		return u ? u : y;
	};
	tref out = post_order<node>(n).apply_unique(resolve);
	if (r.has_error()) return r;
	return r.with_value(out);
}

template <NodeType node>
result<tref> eliminate_functions(tref phi) {
	using tau = tree<node>;
	result<tref> r;
	if (!has_application<node>(phi)) return r.with_value(phi);
	TAU_TRY(phi, resolve_values<node>(phi));
	// A neighbour can itself be applied across a connective, so
	// include its binder even when the prefix binds no function.
	auto binds_function = [](tref n) {
		tref body = n;
		while (tau::get(body).is(tau::wff) && is_child_quantifier<node>(body)) {
			const auto& q = tau::get(body)[0];
			if (application_of<node>(q.second(), q.first())) return true;
			body = q.second();
		}
		return tau::get(n).find_top(detail::applies_letters<node>) != nullptr;
	};
	return detail::eliminate_blocks<node>(phi, std::move(r), binds_function,
		is_temporal_quantifier<node>, detail::eliminate_in<node>);
}

template <NodeType node>
result<asked_functions<node>> open_functions(tref phi) {
	using tau = tree<node>;
	result<asked_functions<node>> r;
	std::vector<typename asked_functions<node>::mark> marks;
	phi = detail::take_marks<node>(phi, marks);
	// A stored definition was read without solve. Give its corner the
	// same function as a direct use, including for the solution check.
	if (tau::get(phi).find_top(is_uconst<node>)) {
		auto corner = [](tref x) -> tref {
			const auto& t = tau::get(x);
			if (!t.is(tau::bf) || !t.child_is(tau::variable)
				|| !t[0].child_is(tau::uconst_name)) return x;
			const auto row = constant_corner::read(t[0][0].get_string());
			if (!row) return x;
			const size_t type = t[0].get_ba_type();
			trefs args{ tau::get(tau::bf, tau::build_variable(
				"<" + row->name + ">", type)) };
			for (char b : row->bits) args.push_back(b == '1' ? tau::_1(type) : tau::_0(type));
			return build_application<node>(row->kind, args, type);
		};
		phi = pre_order<node>(phi).apply_unique_until_change(corner);
	}
	TAU_TRY(phi, resolve_values<node>(phi));
	asked_functions<node> out{ phi, phi, {}, {}, {} };
	for (const auto& m : marks)
		if (!application_of<node>(phi, m.f)) out.unused.push_back(m);
	size_t names = detail::last_name<node>(phi);
	TAU_TRY(out.formula, detail::open_letters<node>(out.formula, names,
		out.splits));
	trefs fs;
	for (tref v : trefs(get_free_vars<node>(out.formula)))
		if (application_of<node>(out.formula, v)) fs.push_back(v);
	detail::open_horn<node>(out, fs, names);
	if (fs.size() == 1 && detail::open_symbolic<node>(out, fs.front(), names))
		return r.with_value(std::move(out));
	for (tref v : fs) {
		detail::function_table f{ v };
		out.formula = detail::open_table<node>(out.formula, f, names);
		if (f.coefficients.empty()) continue;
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
	auto give = [&solution](tref v, tref value) {
		solution.insert_or_assign(tau::get(tau::bf, v), value); };
	subtree_map<node, detail::coefficient_map> coefficients;
	for (const auto& f : asked.functions) {
		if (!f.samples.empty()) {
			const size_t type = tau::get(f.f).get_ba_type();
			auto sample = [&](size_t i) {
				tref t = f.samples[i];
				return tau::get(t).is(tau::variable) ? take(t) : t;
			};
			tref value = sample(0);
			for (size_t i = 1; i < f.samples.size(); ++i) {
				tref x = detail::argument<node>(type, i);
				tref a = sample(i);
				value = f.dual ? tau::build_bf_or(value, tau::build_bf_and(x, a))
					: tau::build_bf_and(value, tau::build_bf_or(x, a));
			}
			give(f.f, value);
			continue;
		}
		auto& cs = coefficients[f.f];
		for (const auto& [p, c] : f.coefficients) {
			tref v = take(c);
			cs.emplace(p, f.letters ? pack_constant_at_letters<node>(
				tau::get(f.f).get_ba_type(), v, std::vector<bool>(f.arity)) : v);
		}
	}
	for (const auto& s : asked.splits) {
		const size_t type = tau::get(s.v).get_ba_type();
		if (!s.function) {
			trefs values;
			for (tref p : s.parts) values.push_back(take(p));
			give(s.v, detail::join_by_letters<node>(type, values));
			continue;
		}
		detail::coefficient_map cs;
		std::map<std::vector<bool>, trefs> columns;
		for (point a(size_t(std::bit_width(s.parts.size()) - 1)); a; ++a) {
			auto it = coefficients.find(s.parts[a.index]);
			if (it == coefficients.end()) continue;
			for (const auto& [p, c] : it->second) {
				if (s.letters) {
					auto key = p;
					key.insert(key.end(), a.bits.begin(), a.bits.end());
					cs.emplace(std::move(key), c);
				} else columns.try_emplace(p, s.parts.size(), tau::_0(type))
					.first->second[a.index] = c;
			}
			coefficients.erase(it);
		}
		for (const auto& [p, values] : columns)
			cs.emplace(p, detail::join_by_letters<node>(type, values));
		give(s.v, detail::close_table<node>(type, cs, s.letters));
	}
	for (const auto& f : asked.functions)
		if (auto it = coefficients.find(f.f); it != coefficients.end())
			give(f.f, detail::close_table<node>(tau::get(f.f).get_ba_type(),
				it->second, f.letters));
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
		auto it = solution.find(tau::get(tau::bf, f));
		if (it == solution.end() || !application_of<node>(n, f)) continue;
		const size_t type = tau::get(f).get_ba_type();
		tref value = it->second;
		n = detail::at_applications<node>(n, f, [&](tref, tref call) {
			trefs args = call_arguments<node>(call);
			if (detail::applies_letters<node>(call)) {
				args[0] = value;
				return build_application<node>(apply_letters, args, type);
			}
			subtree_map<node, tref> at;
			for (size_t i = 1; i < args.size(); ++i)
				at.emplace(detail::argument<node>(type, i), tau::trim_right_sibling(args[i]));
			return rewriter::replace<node>(value, at);
		});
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
		for (size_t i = 1; i <= arguments; ++i) xs.push_back(detail::argument<node>(type, i));
		tref value = it->second;
		const auto& head = tau::get(f)[0].get_string();
		// In an sbf literal the argument places are its letters. A letter
		// already in a coefficient must stay free, so keep formal arguments
		// in that case, as for a function over a different algebra.
		if (head.starts_with('<') && pack_constant_letters<node>(type, tau::_0(type))) {
			bool apart = true;
			for (tref c : tau::get(value).select_all(is<node, tau::ba_constant>))
				if (auto l = pack_constant_letters<node>(type, c))
					for (size_t i = 1; i <= arguments; ++i)
						if (l->contains("x" + std::to_string(i))) apart = false;
			if (apart) {
				subtree_map<node, tref> letters;
				for (size_t i = 0; i < arguments; ++i)
					letters.emplace(xs[i], detail::argument<node>(type, i + 1, true));
				it->second = fuse_constants<node>(rewriter::replace<node>(value, letters));
				return;
			}
		}
		solution.erase(it);
		// written like the head of a definition, which is a call
		solution.emplace(tau::get_typed(tau::bf, tau::get_typed(tau::bf_ref,
			tau::build_ref(head, xs), type), type),
			value);
	};
	for (const auto& s : asked.splits)
		if (s.function && !s.letters) name(s.v, s.arity);
	for (const auto& m : asked.unused) if (m.arity) name(m.f, m.arity);
	// one that was split is no function here, or has its name already
	for (const auto& f : asked.functions)
		if (!f.letters && std::ranges::none_of(asked.splits, [&f](const auto& s) {
			return tau::subtree_equals(s.v, f.f); }))
				name(f.f, f.arity);
}

} // namespace idni::tau_lang::second_order

#endif // __IDNI__TAU__SECOND_ORDER__SO_TAU_TMPL_H__
