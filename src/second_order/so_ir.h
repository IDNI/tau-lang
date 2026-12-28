// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file so_ir.h
 * @brief Quantification over Boolean functions: the intermediate
 * representation the elimination works on.
 *
 * A formula with function variables is translated into this small DAG,
 * eliminated here, and translated back (see so_tau.h for the translation
 * from and to Tau trees). Nothing in this file knows Tau trees, so the whole
 * method can be tested against a brute-force oracle over small finite
 * algebras (tests/unit/test_second_order.cpp).
 *
 * TERMS denote elements of one Boolean algebra B: 0, 1, element variables,
 * closed constants of B (behind the constants interface below), opaque
 * leaves (a subterm the method does not read, with its free variables
 * recorded), the operations ' & | ^ (^ the ring sum), and APPLICATIONS
 * f(t1, ..., tk) of a function variable f of arity k to terms of B.
 * A k-ary Boolean function over B is f(x) = U_a f(a) x^a over its 2^k
 * minterm coefficients f(a) in B (a in {0,1}^k).
 *
 * FORMULAS are in negation normal form: T, F, t = 0, t != 0, n-ary
 * conjunction and disjunction, ex / all over a list of variables (element
 * or function variables), and opaque atoms (a formula the method does not
 * read, with a polarity and its free variables).
 *
 * Invariants: nodes are hash-consed, so equal content is one id; the
 * builders fold constants and units; no variable is bound inside its own scope
 * (the translation and the method only ever create fresh variables), so
 * substitution never captures. Two binders beside each other can share one, and
 * a step that takes binders out of their places renames them first, except a
 * function and a variable that a term not read holds, which cannot be renamed.
 */

#ifndef __IDNI__TAU__SECOND_ORDER__SO_IR_H__
#define __IDNI__TAU__SECOND_ORDER__SO_IR_H__

#include "so_points.h"

#include <algorithm>
#include <compare>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace idni::tau_lang::second_order {

using vid = uint32_t; // a variable (element or function)
using tid = uint32_t; // a term node
using cid = uint32_t; // a closed constant of B, owned by the constants interface
using sid = uint32_t; // an algebra, where a formula speaks of more than one

/// A formula node: a type of its own, so that a term is never taken for one.
struct fid {
	uint32_t v = 0;
	auto operator<=>(const fid&) const = default;
};
struct id_hash {
	size_t operator()(tid t) const { return std::hash<uint32_t>{}(t); }
	size_t operator()(fid f) const { return std::hash<uint32_t>{}(f.v); }
};

/**
 * @brief The one walk that rewrites. Equal formulas and equal terms are one node,
 * and each is done once: `once<fid>(fn)(x)` is `fn(x, walk)`, where fn goes on
 * with `walk(part)`, and what became of a node is remembered as long as the
 * walk lives. So fn may depend on the node alone, and not on the way to it.
 */
template <typename Id, typename Fn>
struct walk {
	explicit walk(Fn fn) : fn(std::move(fn)) {}
	Fn fn;
	std::unordered_map<Id, Id, id_hash> done{};
	Id operator()(Id x) {
		if (auto it = done.find(x); it != done.end()) return it->second;
		const Id r = fn(x, *this);
		done.emplace(x, r);
		return r;
	}
};
template <typename Id, typename Fn>
walk<Id, Fn> once(Fn fn) { return walk<Id, Fn>(std::move(fn)); }

/// fn of each of @p xs.
template <typename T, typename Fn>
std::vector<T> each(const std::vector<T>& xs, Fn&& fn) {
	std::vector<T> out;
	out.reserve(xs.size());
	for (const T& x : xs) out.push_back(fn(x));
	return out;
}

/**
 * @brief The closed constants of the base algebra B.
 *
 * The method combines constants only through these operations and asks
 * only whether a closed constant is 0. An answer it cannot give is
 * `nullopt`, and the method then never relies on the constant being 0.
 * `bits()` is the width m of a finite B = 2^m whose constants are read
 * bit by bit (bool: 1, bv[m]: m), or 0 when B offers no such reading.
 */
struct constants {
	virtual ~constants() = default;
	virtual cid zero() = 0;
	virtual cid one() = 0;
	virtual cid meet(cid a, cid b) = 0;
	virtual cid join(cid a, cid b) = 0;
	virtual cid complement(cid a) = 0;
	virtual cid ring_sum(cid a, cid b) {
		return join(meet(a, complement(b)), meet(complement(a), b));
	}
	virtual std::optional<bool> is_zero(cid a) = 0;
	/// a with the letters x1, x2, ... replaced by the bits, where the elements
	/// of B have letters.
	virtual cid at_letters(cid a, const std::vector<bool>&) { return a; }
	/// Has every nonzero element a nonzero element strictly below it?
	virtual bool atomless() { return false; }
	virtual unsigned bits() { return 0; }
	virtual bool bit(cid, unsigned) { return false; }
	/// The constant with these digits, the lowest first, where bits() != 0.
	virtual std::optional<cid> from_bits(const std::vector<bool>&) {
		return std::nullopt; }
	virtual std::string to_string(cid a) { return "c" + std::to_string(a); }
};

/// The kinds of term nodes.
enum class tk : uint8_t { zero, one, var, cst, leaf, neg, conj, disj, xr, app };

/// The kinds of formula nodes.
enum class fk : uint8_t { t, f, eq0, ne0, conj, disj, ex, all, opaque };

/// What an operator keeps: union and 0 (hemi), all operations (hom), or the
/// ring sum (xhemi). See so_operators.h.
enum class opkind : uint8_t { none, hemi, hom, xhemi };

/// A variable: an element of B, or a function of `arity` arguments over B
/// whose minterm coefficients range over B, or over {0, 1} only when
/// `bool_coeffs` (the functions of an `sbf[k]` variable).
struct var_info {
	std::string name;
	bool fn = false;
	unsigned arity = 0;
	bool bool_coeffs = false;
	/// The coefficients range over the elements of B without the letters
	/// x1 .. x_arity: a variable of type sbf (so_letters.h).
	bool letters = false;
	/// An operator maps the algebra `domain` to the algebra `sort`. Of an
	/// element and of a function `sort` is the algebra.
	opkind op = opkind::none;
	sid sort = 0, domain = 0;
	/// What this variable was made for: the variable it renames, or the operator
	/// that it is a value of.
	std::optional<vid> from{};
};

struct tnode {
	tk k;
	uint32_t a = 0;          // var: vid; cst: cid; leaf: leaf id; app: vid
	std::vector<tid> ch{};   // neg: 1; conj/disj/xr: 2; app: the arguments
	bool operator==(const tnode&) const = default;
};

struct fnode {
	fk k;
	uint32_t a = 0;           // eq0/ne0: tid; opaque: opaque id
	bool pos = true;          // opaque: polarity
	std::vector<fid> ch{};    // conj/disj: members; ex/all: the body
	std::vector<vid> vars{};  // ex/all: the bound variables, in order
	bool is_atom() const { return k == fk::eq0 || k == fk::ne0; }
	bool joins() const { return k == fk::conj || k == fk::disj; }
	bool binds() const { return k == fk::ex || k == fk::all; }
	bool operator==(const fnode&) const = default;
};

struct node_hash {
	size_t operator()(const tnode& n) const {
		size_t h = static_cast<size_t>(n.k) * 1000003u ^ n.a;
		for (auto c : n.ch) h = h * 31 + c + 0x9e3779b9;
		return h;
	}
	size_t operator()(const fnode& n) const {
		size_t h = static_cast<size_t>(n.k) * 1000033u ^ n.a ^ (n.pos ? 7 : 0);
		for (auto c : n.ch) h = h * 31 + c.v + 0x9e3779b9;
		for (auto c : n.vars) h = h * 37 + c + 0x7f4a7c15;
		return h;
	}
};

/// Free variables of a node: element variables and function variables
/// (the head of an application, or one recorded inside a leaf).
using varset = std::set<vid>;
using vids = std::vector<vid>;
using vidset = varset;

/**
 * @brief The IR store: variables, hash-consed terms and formulas, and their
 * cached free variables.
 */
struct ir {
	explicit ir(constants& c) : C(c) {
		T_ = mk_f({ fk::t });
		F_ = mk_f({ fk::f });
		zero_ = mk_t({ tk::zero });
		one_ = C.is_zero(C.one()).value_or(false) ? zero_ : mk_t({ tk::one });
	}

	constants& C;
	std::vector<var_info> vars;
	// Nodes are read by reference while others are made: a deque leaves them
	// where they are, a vector would move them.
	std::deque<tnode> terms;
	std::deque<fnode> formulas;
	std::vector<varset> leaf_fv;    // per leaf id
	std::vector<varset> opaque_fv;  // per opaque id
	varset unread;                  // the variables in all of them

	// --- variables ----------------------------------------------------------

	vid new_var(const std::string& name) {
		vars.push_back({ name, false, 0, false, false });
		return static_cast<vid>(vars.size() - 1);
	}
	vid new_fn(const std::string& name, unsigned arity, bool bool_coeffs = false) {
		vars.push_back({ name, true, arity, bool_coeffs, false });
		return static_cast<vid>(vars.size() - 1);
	}
	vid new_op(const std::string& name, opkind k, sid domain = 0, sid range = 0) {
		vars.push_back({ name, false, 1, false, false, k, range, domain });
		return static_cast<vid>(vars.size() - 1);
	}
	/// A fresh element variable named after @p base.
	vid fresh(const std::string& base) {
		return new_var(base + "_" + std::to_string(vars.size()));
	}
	vid fresh(const std::string& base, sid sort) {
		const vid v = fresh(base);
		vars[v].sort = sort;
		return v;
	}
	/// Another variable like @p v.
	vid again(vid v) {
		const vid w = fresh(vars[v].name);
		var_info like = vars[v];
		like.name = vars[w].name;
		like.from = v;
		vars[w] = std::move(like);
		return w;
	}
	/// The variable of the text that @p v was made for, or v itself.
	vid origin(vid v) const {
		while (vars[v].from) v = *vars[v].from;
		return v;
	}
	bool is_op(vid v) const { return vars[v].op != opkind::none; }
	bool is_fn(vid v) const { return vars[v].fn; }
	uint32_t new_leaf(varset fv) {
		unread.insert(fv.begin(), fv.end());
		leaf_fv.push_back(std::move(fv));
		return static_cast<uint32_t>(leaf_fv.size() - 1);
	}
	uint32_t new_opaque(varset fv) {
		unread.insert(fv.begin(), fv.end());
		opaque_fv.push_back(std::move(fv));
		return static_cast<uint32_t>(opaque_fv.size() - 1);
	}

	// --- terms --------------------------------------------------------------

	tid zero() const { return zero_; }
	tid one() const { return one_; }
	const tnode& t(tid x) const { return terms[x]; }
	const fnode& f(fid x) const { return formulas[x.v]; }

	tid var(vid v) { return mk_t({ tk::var, v }); }
	tid leaf(uint32_t l) { return mk_t({ tk::leaf, l }); }
	tid cst(cid c) {
		if (auto z = C.is_zero(c); z && *z) return zero_;
		if (auto z = C.is_zero(C.complement(c)); z && *z) return one_;
		return mk_t({ tk::cst, c });
	}
	tid app(vid f, std::vector<tid> args) {
		return mk_t({ tk::app, f, std::move(args) });
	}
	tid neg(tid x) {
		const tnode& n = terms[x];
		switch (n.k) {
		case tk::zero: return one_;
		case tk::one: return zero_;
		case tk::neg: return n.ch[0];
		case tk::cst: return cst(C.complement(n.a));
		default: return mk_t({ tk::neg, 0, { x } });
		}
	}
	tid conj(tid x, tid y) {
		if (x == zero_ || y == zero_) return zero_;
		if (x == one_) return y;
		if (y == one_) return x;
		if (x == y) return x;
		if (is_neg_of(x, y)) return zero_;
		if (terms[x].k == tk::cst && terms[y].k == tk::cst)
			return cst(C.meet(terms[x].a, terms[y].a));
		if (x > y) std::swap(x, y);
		return mk_t({ tk::conj, 0, { x, y } });
	}
	tid disj(tid x, tid y) {
		if (x == one_ || y == one_) return one_;
		if (x == zero_) return y;
		if (y == zero_) return x;
		if (x == y) return x;
		if (is_neg_of(x, y)) return one_;
		if (terms[x].k == tk::cst && terms[y].k == tk::cst)
			return cst(C.join(terms[x].a, terms[y].a));
		if (x > y) std::swap(x, y);
		return mk_t({ tk::disj, 0, { x, y } });
	}
	tid xr(tid x, tid y) {
		if (x == zero_) return y;
		if (y == zero_) return x;
		if (x == one_) return neg(y);
		if (y == one_) return neg(x);
		if (x == y) return zero_;
		if (is_neg_of(x, y)) return one_;
		if (terms[x].k == tk::cst && terms[y].k == tk::cst)
			return cst(C.ring_sum(terms[x].a, terms[y].a));
		if (x > y) std::swap(x, y);
		return mk_t({ tk::xr, 0, { x, y } });
	}
	// Two sides in braces, conj({ a, b }): what stands in braces is made from left
	// to right, while a compiler is free in which argument of a call it makes first.
	// The number of a node decides on which side it stands, and so the text.
	tid conj(const tid (&s)[2]) { return conj(s[0], s[1]); }
	tid disj(const tid (&s)[2]) { return disj(s[0], s[1]); }
	tid xr(const tid (&s)[2]) { return xr(s[0], s[1]); }
	tid conj(const std::vector<tid>& xs) {
		tid r = one_;
		for (tid x : xs) r = conj(r, x);
		return r;
	}
	tid disj(const std::vector<tid>& xs) {
		tid r = zero_;
		for (tid x : xs) r = disj(r, x);
		return r;
	}
	/// x^a for a bit: x when a is 1, x' when a is 0.
	tid lit(tid x, bool a) { return a ? x : neg(x); }
	/// The exponent t^s = AND_l (t_l + s_l)': the Boolean value that the two
	/// argument tuples are equal.
	tid exponent(const std::vector<tid>& t, const std::vector<tid>& s) {
		if (t.size() != s.size()) return zero_;
		tid r = one_;
		for (size_t l = 0; l < t.size(); ++l)
			r = conj(r, neg(xr(t[l], s[l])));
		return r;
	}
	template <typename Value>
	tid table_at(const std::vector<tid>& args, Value value) {
		auto bit = [&](tid x) -> std::optional<bool> {
			if (x == zero()) return false;
			if (x == one()) return true;
			return {};
		};
		auto join = [&](tid x, tid lo, tid hi) {
			return lo == hi ? lo : disj({ conj(neg(x), lo), conj(x, hi) });
		};
		return at_corners(args, bit, join, value);
	}
	/// The minterm x̄^ā = AND_i x_i^{a_i} for the bitstring @p a (bit i of
	/// the integer is a_i).
	tid minterm(const std::vector<tid>& x, uint64_t a) {
		tid r = one_;
		for (tid term : x) {
			r = conj(r, lit(term, a & 1));
			a >>= 1;
		}
		return r;
	}

	// --- formulas -----------------------------------------------------------

	fid T() const { return T_; }
	fid F() const { return F_; }
	fid eq0(tid x) {
		if (x == zero_) return T_;
		if (x == one_) return F_;
		if (terms[x].k == tk::cst)
			if (auto z = C.is_zero(terms[x].a)) return *z ? T_ : F_;
		return mk_f({ fk::eq0, x });
	}
	fid ne0(tid x) {
		if (x == zero_) return F_;
		if (x == one_) return T_;
		if (terms[x].k == tk::cst)
			if (auto z = C.is_zero(terms[x].a)) return *z ? F_ : T_;
		return mk_f({ fk::ne0, x });
	}
	/// t = s, as (t + s) = 0.
	fid eq(tid x, tid y) { return eq0(xr(x, y)); }
	fid eq(const tid (&s)[2]) { return eq(s[0], s[1]); }
	fid opaque(uint32_t id, bool pos) {
		fnode n{ fk::opaque, id };
		n.pos = pos;
		return mk_f(std::move(n));
	}
	fid conj(std::vector<fid> xs) { return junction(fk::conj, std::move(xs)); }
	fid disj(std::vector<fid> xs) { return junction(fk::disj, std::move(xs)); }
	fid conj(fid x, fid y) { return conj(std::vector<fid>{ x, y }); }
	fid disj(fid x, fid y) { return disj(std::vector<fid>{ x, y }); }
	fid ex(const std::vector<vid>& vs, fid body) { return quant(fk::ex, vs, body); }
	fid all(const std::vector<vid>& vs, fid body) { return quant(fk::all, vs, body); }

	/// t = 0 or t != 0, by @p k.
	fid atom(fk k, tid x) { return k == fk::eq0 ? eq0(x) : ne0(x); }
	/// The conjunction or the disjunction, by @p k.
	fid junction(fk k, std::vector<fid> xs) {
		const fid unit = k == fk::conj ? T_ : F_;
		const fid absorb = k == fk::conj ? F_ : T_;
		std::vector<fid> m;
		for (fid x : xs) {
			if (x == unit) continue;
			if (x == absorb) return absorb;
			if (formulas[x.v].k == k)
				for (fid c : formulas[x.v].ch) m.push_back(c);
			else m.push_back(x);
		}
		std::sort(m.begin(), m.end());
		m.erase(std::unique(m.begin(), m.end()), m.end());
		for (fid x : m)
			if (auto it = neg_memo.find(x); it != neg_memo.end()
				&& std::binary_search(m.begin(), m.end(), it->second))
				return absorb;
		if (m.empty()) return unit;
		if (m.size() == 1) return m[0];
		return mk_f({ k, 0, true, std::move(m), {} });
	}
	/// `ex vs body` or `all vs body`, by @p k.
	fid quant(fk k, const std::vector<vid>& vs, fid body) {
		if (body == T_ || body == F_) return body;
		const varset& s = fv(body);
		std::vector<vid> kept;
		std::unordered_set<vid> seen;
		for (vid v : vs)
			if (s.contains(v) && (vs.size() == 1 || seen.insert(v).second))
				kept.push_back(v);
		if (kept.empty()) return body;
		// one block: a quantifier of the same kind right below merges in
		const fnode& b = formulas[body.v];
		if (b.k == k) {
			kept.insert(kept.end(), b.vars.begin(), b.vars.end());
			return mk_f({ k, 0, true, { b.ch[0] }, std::move(kept) });
		}
		return mk_f({ k, 0, true, { body }, std::move(kept) });
	}

	/// The negation, in negation normal form.
	fid neg(fid x) {
		if (auto it = neg_memo.find(x); it != neg_memo.end()) return it->second;
		const fnode& n = formulas[x.v];
		fid r;
		switch (n.k) {
		case fk::t: r = F_; break;
		case fk::f: r = T_; break;
		case fk::eq0: r = ne0(n.a); break;
		case fk::ne0: r = eq0(n.a); break;
		case fk::opaque: r = opaque(n.a, !n.pos); break;
		case fk::conj: case fk::disj:
			r = junction(n.k == fk::conj ? fk::disj : fk::conj,
				each(n.ch, [this](fid c) { return neg(c); }));
			break;
		case fk::ex: r = all(n.vars, neg(n.ch[0])); break;
		case fk::all: r = ex(n.vars, neg(n.ch[0])); break;
		default: r = x;
		}
		// never the reverse: where the negation folds, to T say, x is no
		// negation of it to give back
		neg_memo[x] = r;
		return r;
	}

	// --- rewriting and reading -------------------------------------------------

	/// The node @p x over fn of each of its parts, built again; x where it has none,
	/// and where fn has set @p stop.
	template <typename Fn>
	tid over(tid x, Fn&& fn, const bool& stop = go_on) {
		const tnode& n = terms[x];
		if (n.k == tk::app) {
			std::vector<tid> at = each(n.ch, fn);
			return stop ? x : app(n.a, std::move(at));
		}
		if (n.ch.empty()) return x;
		const tid a = fn(n.ch[0]), b = n.k == tk::neg ? a : fn(n.ch[1]);
		return stop ? x : n.k == tk::neg ? neg(a) : n.k == tk::conj ? conj(a, b)
			: n.k == tk::disj ? disj(a, b) : xr(a, b);
	}
	template <typename Fn>
	fid over(fid x, Fn&& fn, const bool& stop = go_on) {
		const fnode& n = formulas[x.v];
		if (!n.joins() && !n.binds()) return x;
		std::vector<fid> parts = each(n.ch, fn);
		return stop ? x : n.binds() ? quant(n.k, n.vars, parts[0])
			: junction(n.k, std::move(parts));
	}
	static constexpr bool go_on = false;
	/// @p phi with fn of each of its equations and inequations.
	template <typename Fn>
	fid over_atoms(fid phi, Fn&& fn) {
		return once<fid>([&](fid x, auto& self) {
			return f(x).is_atom() ? fn(x) : over(x, self); })(phi);
	}
	/// @p phi with fn of the term of each of its equations and inequations.
	template <typename Fn>
	fid over_terms(fid phi, Fn&& fn) {
		return over_atoms(phi, [&](fid x) { return atom(f(x).k, fn(f(x).a)); });
	}

	const std::vector<tid>& parts(tid x) const { return terms[x].ch; }
	const std::vector<fid>& parts(fid x) const { return formulas[x.v].ch; }
	/// fn of each node of @p x, itself included, a node before its parts and the
	/// last part first. False prunes a subtree. Setting stop ends the walk.
	template <typename Id, typename Fn>
	void visit(Id x, Fn&& fn, const bool& stop = go_on) const {
		std::unordered_set<Id, id_hash> seen;
		std::vector<Id> todo{ x };
		while (!stop && !todo.empty()) {
			const Id y = todo.back();
			todo.pop_back();
			if (seen.insert(y).second && fn(y) && !stop)
				todo.insert(todo.end(), parts(y).begin(), parts(y).end());
		}
	}

	// --- free variables (cached) ---------------------------------------------

	// Cache requested roots and shared children. Accumulate an unshared
	// chain directly into the caller's set, without retaining its prefixes.
	const varset& fv_t(tid x) {
		auto [it, fresh] = tfv.try_emplace(x);
		varset& s = it->second;
		if (fresh) gather(x, s, true);
		return s;
	}
	const varset& fv(fid x) {
		const fnode& root = f(x);
		if (root.is_atom()) return fv_t(root.a);
		auto [it, fresh] = ffv.try_emplace(x);
		varset& s = it->second;
		if (!fresh) return s;
		if (root.binds()) {
			s = fv(root.ch[0]);
			for (vid v : root.vars) s.erase(v);
			return s;
		}
		std::vector<fid> todo{ x };
		while (!todo.empty()) {
			const fid a = todo.back();
			todo.pop_back();
			const fnode& n = f(a);
			if (a != x && (n.binds() || fuses[a.v] > 1 || ffv.contains(a)))
				include(s, fv(a));
			else if (n.k == fk::opaque) include(s, opaque_fv[n.a]);
			else if (n.is_atom()) gather(n.a, s);
			else todo.insert(todo.end(), n.ch.begin(), n.ch.end());
		}
		return s;
	}
	bool mentions(fid x, vid v) { return fv(x).contains(v); }
	bool mentions_t(tid x, vid v) { return fv_t(x).contains(v); }

	// --- printing (diagnostics and tests) --------------------------------------

	std::string str_t(tid x) {
		const tnode& n = terms[x];
		switch (n.k) {
		case tk::zero: return "0";
		case tk::one: return "1";
		case tk::var: return vars[n.a].name;
		case tk::cst: return "{" + C.to_string(n.a) + "}";
		case tk::leaf: return "L" + std::to_string(n.a);
		case tk::neg: return "(" + str_t(n.ch[0]) + ")'";
		case tk::conj: return "(" + str_t(n.ch[0]) + " & " + str_t(n.ch[1]) + ")";
		case tk::disj: return "(" + str_t(n.ch[0]) + " | " + str_t(n.ch[1]) + ")";
		case tk::xr: return "(" + str_t(n.ch[0]) + " ^ " + str_t(n.ch[1]) + ")";
		case tk::app: {
			std::string s = vars[n.a].name + "(";
			for (size_t i = 0; i < n.ch.size(); ++i)
				s += (i ? ", " : "") + str_t(n.ch[i]);
			return s + ")";
		}
		}
		return "?";
	}
	std::string str(fid x) {
		const fnode& n = formulas[x.v];
		switch (n.k) {
		case fk::t: return "T";
		case fk::f: return "F";
		case fk::eq0: return str_t(n.a) + " = 0";
		case fk::ne0: return str_t(n.a) + " != 0";
		case fk::opaque: return std::string(n.pos ? "" : "!") + "O" + std::to_string(n.a);
		case fk::conj: case fk::disj: {
			std::string s = "(";
			for (size_t i = 0; i < n.ch.size(); ++i)
				s += (i ? (n.k == fk::conj ? " && " : " || ") : "") + str(n.ch[i]);
			return s + ")";
		}
		case fk::ex: case fk::all: {
			std::string s = n.k == fk::ex ? "ex " : "all ";
			for (size_t i = 0; i < n.vars.size(); ++i)
				s += (i ? ", " : "") + vars[n.vars[i]].name;
			return "(" + s + " " + str(n.ch[0]) + ")";
		}
		}
		return "?";
	}

private:
	tid zero_ = 0, one_ = 0;
	fid T_{}, F_{};
	using node_hash_index = std::unordered_multimap<size_t, uint32_t>;
	node_hash_index tmap, fmap;
	std::vector<uint8_t> tuses, fuses; // number of parents, saturated at two
	std::unordered_map<tid, varset> tfv;
	std::unordered_map<fid, varset, id_hash> ffv;
	std::unordered_map<fid, fid, id_hash> neg_memo;

	static void include(varset& s, const varset& from) {
		s.insert(from.begin(), from.end());
	}
	void gather(tid x, varset& s, bool root = false) {
		std::vector<tid> todo{ x };
		while (!todo.empty()) {
			const tid a = todo.back();
			todo.pop_back();
			if ((!root || a != x) && (tuses[a] > 1 || tfv.contains(a))) {
				include(s, fv_t(a));
				continue;
			}
			const tnode& n = t(a);
			if (n.k == tk::leaf) include(s, leaf_fv[n.a]);
			if (n.k == tk::var || n.k == tk::app) s.insert(n.a);
			todo.insert(todo.end(), n.ch.begin(), n.ch.end());
		}
	}
	static void used(uint8_t& n) { if (n < 2) ++n; }

	// The deque owns each node. Hash collisions compare its full contents.
	template <typename Node>
	static uint32_t intern(Node n, std::deque<Node>& nodes, node_hash_index& ids) {
		const size_t hash = node_hash{}(n);
		const auto [begin, end] = ids.equal_range(hash);
		for (auto it = begin; it != end; ++it)
			if (nodes[it->second] == n) return it->second;
		const auto id = static_cast<uint32_t>(nodes.size());
		nodes.push_back(std::move(n));
		ids.emplace(hash, id);
		return id;
	}
	tid mk_t(tnode n) {
		const tid id = intern(std::move(n), terms, tmap);
		if (id == tuses.size()) {
			tuses.push_back(0);
			for (tid c : terms[id].ch) used(tuses[c]);
		}
		return id;
	}
	fid mk_f(fnode n) {
		const fid id{ intern(std::move(n), formulas, fmap) };
		if (id.v == fuses.size()) {
			fuses.push_back(0);
			const fnode& a = f(id);
			for (fid c : a.ch) used(fuses[c.v]);
			if (a.is_atom()) used(tuses[a.a]);
		}
		return id;
	}
	bool is_neg_of(tid x, tid y) const {
		return (terms[x].k == tk::neg && terms[x].ch[0] == y)
			|| (terms[y].k == tk::neg && terms[y].ch[0] == x);
	}
};

} // namespace idni::tau_lang::second_order

#endif // __IDNI__TAU__SECOND_ORDER__SO_IR_H__
