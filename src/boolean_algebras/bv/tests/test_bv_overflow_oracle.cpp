// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// A brute-force oracle for bitvector arithmetic under `overflow off` and
// `overflow on` (overflow_mode.h). Small terms over two variables and every
// operator are generated. Each term t is checked at the input widths 2 and
// 3 (and, under `overflow off`, with y one bit wider than x), against the
// relations `t = c`, `t < c` and `lo <= t <= hi`:
// - Tau decides `ex x ex y (t R c)` and `all x all y (t R c)`, compared
//   with enumerating every value of x and y;
// - Tau decides, in one valid formula per term, its exact value (or that
//   it has none) at every assignment, with the binders as written and
//   renamed, so a wrong value at one assignment cannot hide behind the
//   aggregates;
// - for terms that divide, two partial atoms (the second at x') under
//   `||`, `&&` and negation, and as arguments of predicates that read
//   their argument (an argument of width 0 included);
// - one text under binders of two widths, and under a binder that shadows
//   an outer one of the same name;
// - malformed literals and impossible widths are refused;
// - a call of a function eliminated into formulas has the verdict of its
//   body written in place (check_function).
// The arithmetic is:
// - `overflow off`: exact integer arithmetic, each term of the width the
//   typing rule gives it (the untyped literal `0` adds no width), a division
//   or remainder by 0 has no value and makes its atom false;
// - `overflow on`: arithmetic modulo 2^W at the declared width W, `x / 0` is
//   all ones and `x % 0` is x.

#include "test_integration-satisfiability_helper.h"

#include <cctype>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace {

enum class op { x, y, one, zero, add, mul, div, mod, shl1, shl2, shr, shr1,
	shr2, shr3, band, bor, bxor, bnand, bnor, bxnor, neg, min, max, narrow };

struct term {
	op o;
	std::vector<term> ch;
};

term leaf(op o) { return { o, {} }; }
term bin(op o, term a, term b) { return { o, { std::move(a), std::move(b) } }; }
term un(op o, term a) { return { o, { std::move(a) } }; }

using u64 = std::uint64_t;
u64 mask(size_t w) { return w >= 64 ? ~u64{ 0 } : (u64{ 1 } << w) - 1; }

/// The declared widths of the inputs.
struct widths { size_t x, y; };

/// The width of @p t under `overflow off`: 0 for the zero (the untyped
/// literal `0` with nothing to give it a width); nullopt when the term does
/// not type (skipped).
std::optional<size_t> width_off(const term& t, widths W) {
	auto a = [&]() { return width_off(t.ch[0], W); };
	auto b = [&]() { return width_off(t.ch[1], W); };
	switch (t.o) {
	case op::x: return W.x;
	case op::y: return W.y;
	case op::one: return W.x;
	case op::zero: return 0;
	case op::add: { auto p = a(), q = b(); if (!p || !q) return {};
		return std::max(*p, *q) + ((*p > 0 && *q > 0) ? 1 : 0); }
	case op::mul: { auto p = a(), q = b(); if (!p || !q) return {}; return *p + *q; }
	case op::div: { auto p = a(), q = b(); if (!p || !q) return {}; return *p; }
	case op::mod: { auto p = a(), q = b(); if (!p || !q) return {}; return *q; }
	case op::shl1: { auto p = a(); if (!p || !*p) return {}; return *p + 1; }
	case op::shl2: { auto p = a(); if (!p || !*p) return {}; return *p + 2; }
	// a shift by a variable amount is refused under `overflow off`
	case op::shr: return {};
	case op::shr1: case op::shr2: case op::shr3: { auto p = a();
		if (!p || !*p) return {}; return p; }
	case op::band: case op::bor: case op::bxor: { auto p = a(), q = b();
		if (!p || !q) return {};
		if (*p == 0) return q;
		if (*q == 0) return p;
		if (*p != *q) return {};
		return p; }
	case op::bnand: case op::bnor: case op::bxnor: { auto p = a(), q = b();
		// a complement has the width of a nonzero operand
		if (!p || !q || *p == 0 || *q == 0 || *p != *q) return {};
		return p; }
	case op::neg: { auto p = a(); if (!p || !*p) return {}; return p; }
	case op::min: case op::max: { auto p = a(), q = b(); if (!p || !q) return {};
		return std::max(*p, *q); }
	case op::narrow: { auto p = a(); if (!p) return {}; return W.x; }
	}
	return {};
}

/// The value of @p t under `overflow off`: nullopt when a divisor is 0.
std::optional<u64> eval_off(const term& t, u64 x, u64 y, widths W) {
	if (t.o == op::x) return x;
	if (t.o == op::y) return y;
	if (t.o == op::one) return 1;
	if (t.o == op::zero) return 0;
	auto a = eval_off(t.ch[0], x, y, W);
	if (!a) return std::nullopt;
	const size_t w = width_off(t, W).value_or(0);
	if (t.o == op::neg) return mask(w) & ~*a;
	if (t.o == op::shl1) return *a << 1;
	if (t.o == op::shl2) return *a << 2;
	if (t.o == op::shr1) return *a >> 1;
	if (t.o == op::shr2) return *a >> 2;
	if (t.o == op::shr3) return *a >> 3;
	if (t.o == op::narrow) return *a & mask(W.x);
	auto b = eval_off(t.ch[1], x, y, W);
	if (!b) return std::nullopt;
	switch (t.o) {
	case op::add: return *a + *b;
	case op::mul: return *a * *b;
	case op::div: if (*b == 0) return std::nullopt; return *a / *b;
	case op::mod: if (*b == 0) return std::nullopt; return *a % *b;
	case op::band: return *a & *b;
	case op::bor: return *a | *b;
	case op::bxor: return *a ^ *b;
	case op::bnand: return mask(w) & ~(*a & *b);
	case op::bnor: return mask(w) & ~(*a | *b);
	case op::bxnor: return mask(w) & ~(*a ^ *b);
	case op::min: return std::min(*a, *b);
	case op::max: return std::max(*a, *b);
	default: return std::nullopt;
	}
}

/// The value of @p t under `overflow on`, modulo 2^W.
u64 eval_on(const term& t, u64 x, u64 y, size_t W) {
	const u64 m = mask(W);
	if (t.o == op::x) return x;
	if (t.o == op::y) return y;
	if (t.o == op::one) return 1;
	if (t.o == op::zero) return 0;
	u64 a = eval_on(t.ch[0], x, y, W);
	if (t.o == op::neg) return m & ~a;
	if (t.o == op::shl1) return (a << 1) & m;
	if (t.o == op::shl2) return (a << 2) & m;
	if (t.o == op::shr1) return a >> 1;
	if (t.o == op::shr2) return a >> 2;
	if (t.o == op::shr3) return a >> 3;
	if (t.o == op::narrow) return a;
	u64 b = eval_on(t.ch[1], x, y, W);
	switch (t.o) {
	case op::add: return (a + b) & m;
	case op::mul: return (a * b) & m;
	case op::div: return b == 0 ? m : a / b;
	case op::mod: return b == 0 ? a : a % b;
	case op::shr: return b >= W ? 0 : a >> b;
	case op::band: return a & b;
	case op::bor: return a | b;
	case op::bxor: return a ^ b;
	case op::bnand: return m & ~(a & b);
	case op::bnor: return m & ~(a | b);
	case op::bxnor: return m & ~(a ^ b);
	case op::min: return std::min(a, b);
	case op::max: return std::max(a, b);
	default: return 0;
	}
}

std::string str(const term& t, widths W) {
	auto p = [&](size_t i) { return "(" + str(t.ch[i], W) + ")"; };
	switch (t.o) {
	case op::x: return "x";
	case op::y: return "y";
	case op::one: return "{1}:bv[" + std::to_string(W.x) + "]";
	case op::zero: return "0";
	case op::add: return p(0) + " + " + p(1);
	case op::mul: return p(0) + " * " + p(1);
	case op::div: return p(0) + " / " + p(1);
	case op::mod: return p(0) + " % " + p(1);
	case op::shl1: return p(0) + " << {1}";
	case op::shl2: return p(0) + " << {2}";
	case op::shr: return p(0) + " >> " + p(1);
	case op::shr1: return p(0) + " >> {1}";
	case op::shr2: return p(0) + " >> {2}";
	case op::shr3: return p(0) + " >> {3}";
	case op::band: return p(0) + " & " + p(1);
	case op::bor: return p(0) + " | " + p(1);
	case op::bxor: return p(0) + " ^ " + p(1);
	case op::bnand: return p(0) + " !& " + p(1);
	case op::bnor: return p(0) + " !| " + p(1);
	case op::bxnor: return p(0) + " !^ " + p(1);
	case op::neg: return p(0) + "'";
	case op::min: return "min(" + str(t.ch[0], W) + ", " + str(t.ch[1], W) + ")";
	case op::max: return "max(" + str(t.ch[0], W) + ", " + str(t.ch[1], W) + ")";
	case op::narrow: return "(bv[" + std::to_string(W.x) + "]) " + p(0);
	}
	return "";
}

// The generated terms: every operator over the leaves (the literal 0 always
// next to a variable), constant shifts, and two levels of the arithmetic
// operators.
std::vector<term> terms() {
	std::vector<term> leaves = { leaf(op::x), leaf(op::y), leaf(op::one),
		leaf(op::zero) };
	const std::vector<op> binary = { op::add, op::mul, op::div, op::mod,
		op::shr, op::band, op::bor, op::bxor, op::bnand, op::bnor, op::bxnor,
		op::min, op::max };
	auto constant = [](op o) { return o == op::one || o == op::zero; };
	std::vector<term> out;
	for (op o : binary)
		for (const auto& a : leaves) for (const auto& b : leaves)
			if (!(constant(a.o) && constant(b.o)))
				out.push_back(bin(o, a, b));
	out.push_back(un(op::neg, leaf(op::x)));
	out.push_back(un(op::narrow, bin(op::add, leaf(op::x), leaf(op::y))));
	out.push_back(un(op::narrow, bin(op::mul, leaf(op::x), leaf(op::y))));
	for (op o : { op::shl1, op::shl2, op::shr1, op::shr2, op::shr3 }) {
		out.push_back(un(o, leaf(op::y)));
		out.push_back(un(o, bin(op::add, leaf(op::x), leaf(op::y))));
		out.push_back(un(o, bin(op::mul, leaf(op::x), leaf(op::y))));
	}
	const std::vector<op> arith = { op::add, op::mul, op::div, op::mod };
	for (op o1 : arith) for (op o2 : arith) {
		out.push_back(bin(o2, bin(o1, leaf(op::x), leaf(op::y)), leaf(op::x)));
		out.push_back(bin(o2, leaf(op::y), bin(o1, leaf(op::x), leaf(op::one))));
	}
	out.push_back(un(op::neg, bin(op::add, leaf(op::x), leaf(op::y))));
	out.push_back(bin(op::bnand, bin(op::add, leaf(op::x), leaf(op::y)),
		bin(op::add, leaf(op::y), leaf(op::x))));
	out.push_back(bin(op::add, bin(op::mul, leaf(op::x), leaf(op::zero)),
		leaf(op::y)));
	return out;
}

enum class rel { eq, lt, interval };

/// The bound variables' names: `x y`, or renamed (alpha) `u v`.
struct names { std::string x = "x", y = "y"; };

std::string rename(const std::string& s, const names& n) {
	if (n.x == "x") return s;
	std::string o;
	for (size_t i = 0; i < s.size(); ++i) {
		const bool word = (i == 0 || !std::isalnum(static_cast<unsigned char>(s[i - 1])))
			&& (i + 1 == s.size() || !std::isalnum(static_cast<unsigned char>(s[i + 1])));
		if (word && s[i] == 'x') o += n.x;
		else if (word && s[i] == 'y') o += n.y;
		else o += s[i];
	}
	return o;
}

/// The value of @p t at x, y in the mode @p off; nullopt when undefined.
std::optional<u64> value_at(const term& t, u64 x, u64 y, widths W, bool off) {
	if (off) return eval_off(t, x, y, W);
	return eval_on(t, x, y, W.x);
}

/// A constant of width @p w, or the untyped 0 for width 0.
std::string cst(u64 v, size_t w) {
	if (w == 0) return "0";
	return "{" + std::to_string(v) + "}:bv[" + std::to_string(w) + "]";
}

// Checks Tau against enumeration for the term @p t at the widths @p W, under
// @p off, with the relation @p r.
void check(const term& t, widths W, bool off, rel r) {
	auto wo = off ? width_off(t, W) : std::optional<size_t>{ W.x };
	if (!wo || *wo == 0 || *wo > 12) return;
	const size_t w = *wo;
	const u64 lo = 1, hi = u64{ 1 } << (w - 1);
	auto holds_at = [&](u64 x, u64 y) {
		auto v = value_at(t, x, y, W, off);
		if (!v) return false;
		switch (r) {
		case rel::eq: return *v == lo;
		case rel::lt: return *v < hi;
		case rel::interval: return lo <= *v && *v <= hi;
		}
		return false;
	};
	const std::string ts = "(" + str(t, W) + ")";
	const std::string atom = r == rel::eq ? ts + " = " + cst(lo, w)
		: r == rel::lt ? ts + " < " + cst(hi, w)
		: cst(lo, w) + " <= " + ts + " <= " + cst(hi, w);
	const std::string wx = std::to_string(W.x), wy = std::to_string(W.y);
	bool exists = false, forall = true;
	for (u64 x = 0; x <= mask(W.x); ++x) for (u64 y = 0; y <= mask(W.y); ++y) {
		const bool h = holds_at(x, y);
		exists = exists || h;
		forall = forall && h;
	}
	idni::tau_lang::overflow_mode_scope mode(off);
	CAPTURE(off);
	const std::string ex = "ex x:bv[" + wx + "] ex y:bv[" + wy + "] ("
		+ atom + ").";
	const std::string all = "all x:bv[" + wx + "] all y:bv[" + wy + "] ("
		+ atom + ").";
	CAPTURE(ex);
	CHECK(sat_or_fail(ex.c_str()) == exists);
	CAPTURE(all);
	CHECK(sat_or_fail(all.c_str()) == forall);
}

// The value of @p t at every assignment, one valid formula per value of x:
// for each y the term has its exact value, or no value (an undefined term
// makes both `t = 0` and `t != 0` false). Checked with the binders as
// written and renamed. A formula per row keeps each one small: a single
// table of all assignments took minutes per term in a Devel build.
void check_values(const term& t, widths W, bool off) {
	auto wo = off ? width_off(t, W) : std::optional<size_t>{ W.x };
	if (!wo || *wo > 12) return;
	const size_t w = *wo;
	const std::string wx = std::to_string(W.x), wy = std::to_string(W.y);
	idni::tau_lang::overflow_mode_scope mode(off);
	CAPTURE(off);
	for (const names& n : { names{}, names{ "u", "v" } }) {
		const std::string ts = "(" + rename(str(t, W), n) + ")";
		for (u64 x = 0; x <= mask(W.x); ++x) {
			std::string row;
			for (u64 y = 0; y <= mask(W.y); ++y) {
				auto v = value_at(t, x, y, W, off);
				const std::string at = n.y + " = {" + std::to_string(y)
					+ "}:bv[" + wy + "]";
				const std::string val = v
					? ts + " = " + cst(*v, w)
					: "!(" + ts + " = " + cst(0, w) + ") && !(" + ts
						+ " != " + cst(0, w) + ")";
				row += (row.empty() ? "" : " || ") + ("(" + at + " && " + val + ")");
			}
			const std::string f = "all " + n.x + ":bv[" + wx + "] all " + n.y
				+ ":bv[" + wy + "] (" + n.x + " != {" + std::to_string(x)
				+ "}:bv[" + wx + "] || " + row + ").";
			CAPTURE(f);
			CHECK(sat_or_fail(f.c_str()));
		}
	}
}

// Satisfiability of a spec whose main formula calls its own definitions:
// the definitions are applied first (spec_or_fail keeps the main formula
// only).
bool sat_with_definitions(const std::string& s) {
	auto parsed = tau::get(s.c_str());
	REQUIRE( parsed.has_value() );
	auto nso = get_nso_rr<node_t>(parsed.value());
	REQUIRE( nso.has_value() );
	auto fm = nso_rr_apply<node_t>(nso.value());
	REQUIRE( fm.has_value() );
	return sat_or_fail(fm.value());
}

// Two partial atoms, `t = c` and `t2 = c` with t2 the term at x' in place
// of x, under `||`, `&&` and negation, and as arguments of a predicate:
// each atom is false where its term has no value, its negation true.
void check_pairs(const term& t, widths W, bool off) {
	if (W.x != W.y) return;
	const term t2 = [&] {
		std::function<term(const term&)> sub = [&](const term& a) -> term {
			if (a.o == op::x) return un(op::neg, leaf(op::x));
			term b{ a.o, {} };
			for (const auto& c : a.ch) b.ch.push_back(sub(c));
			return b;
		};
		return sub(t);
	}();
	auto w1 = off ? width_off(t, W) : std::optional<size_t>{ W.x };
	auto w2 = off ? width_off(t2, W) : std::optional<size_t>{ W.x };
	if (!w1 || !w2 || *w1 > 12 || *w2 > 12) return;
	const std::string ws = std::to_string(W.x);
	const std::string a1 = "(" + str(t, W) + ") = " + cst(0, *w1);
	const std::string a2 = "(" + str(t2, W) + ") = " + cst(0, *w2);
	auto atom_at = [&](const term& tt, u64 x, u64 y) {
		auto v = value_at(tt, x, y, W, off);
		return v && *v == 0;
	};
	struct form { std::string text; std::function<bool(u64, u64)> holds; };
	std::vector<form> forms = {
		{ "(" + a1 + ") || (" + a2 + ")",
			[&](u64 x, u64 y) { return atom_at(t, x, y) || atom_at(t2, x, y); } },
		{ "!(" + a1 + ") && (" + a2 + ")",
			[&](u64 x, u64 y) { return !atom_at(t, x, y) && atom_at(t2, x, y); } },
		{ "!((" + a1 + ") && (" + a2 + "))",
			[&](u64 x, u64 y) { return !(atom_at(t, x, y) && atom_at(t2, x, y)); } },
	};
	// A predicate reads its argument: a call is false where the argument
	// has no value, and otherwise says whether the value is the one the
	// predicate asks for. An argument of width 0 (the zero of whatever it
	// meets) is given the parameter's width, W.x.
	auto pwidth = [&](size_t w) { return w > 0 ? w : W.x; };
	auto pname = [&](size_t w) { return "q" + std::to_string(pwidth(w)); };
	// q<w>(a) := a = 1, at width w; for an argument of width 0 the only
	// value it can have is 0, so the call asks for 0 there
	auto call_at = [&](const term& tt, size_t w, u64 x, u64 y) {
		auto v = value_at(tt, x, y, W, off);
		return v && *v == (w > 0 ? 1u : 0u);
	};
	auto qdef = [&](size_t w) {
		const std::string pw = std::to_string(pwidth(w));
		return "q" + pw + "z(a:bv[" + pw + "]) := a = {0}:bv[" + pw
			+ "]. q" + pw + "(a:bv[" + pw + "]) := a = {1}:bv[" + pw + "]. ";
	};
	auto callee = [&](size_t w) { return w > 0 ? pname(w) : pname(w) + "z"; };
	forms.push_back({ callee(*w1) + "(" + str(t, W) + ") || " + callee(*w2)
		+ "(" + str(t2, W) + ")",
		[&](u64 x, u64 y) { return call_at(t, *w1, x, y) || call_at(t2, *w2, x, y); } });
	idni::tau_lang::overflow_mode_scope mode(off);
	CAPTURE(off);
	for (const auto& f : forms) {
		bool exists = false, forall = true;
		for (u64 x = 0; x <= mask(W.x); ++x) for (u64 y = 0; y <= mask(W.y); ++y) {
			const bool h = f.holds(x, y);
			exists = exists || h;
			forall = forall && h;
		}
		const std::string defs = qdef(*w1)
			+ (pwidth(*w1) != pwidth(*w2) ? qdef(*w2) : "");
		const std::string ex = defs + "ex x:bv[" + ws + "] ex y:bv[" + ws
			+ "] (" + f.text + ").";
		const std::string all = defs + "all x:bv[" + ws + "] all y:bv[" + ws
			+ "] (" + f.text + ").";
		CAPTURE(ex);
		CHECK(sat_with_definitions(ex) == exists);
		CAPTURE(all);
		CHECK(sat_with_definitions(all) == forall);
	}
}

bool has_one(const term& t) {
	if (t.o == op::one) return true;
	for (const auto& c : t.ch) if (has_one(c)) return true;
	return false;
}

// One text under binders of different widths, and under a binder that
// shadows an outer one of the same name: `(t) = 0` (an untyped 0, so the
// text does not fix a width) at x, y of bv[2] and of bv[3]. Two equal
// subtrees that the binders type differently keep their own widths and
// their own divisor conditions.
void check_scopes(const term& t, bool off) {
	if (has_one(t)) return;
	const std::string a = "(" + str(t, { 2, 2 }) + ") = 0";
	bool ex[2] = { false, false }, all[2] = { true, true };
	for (size_t i = 0; i < 2; ++i) {
		const widths W{ 2 + i, 2 + i };
		auto wo = off ? width_off(t, W) : std::optional<size_t>{ W.x };
		if (!wo || *wo == 0 || *wo > 12) return;
		for (u64 x = 0; x <= mask(W.x); ++x) for (u64 y = 0; y <= mask(W.y); ++y) {
			auto v = value_at(t, x, y, W, off);
			const bool h = v && *v == 0;
			ex[i] = ex[i] || h;
			all[i] = all[i] && h;
		}
	}
	idni::tau_lang::overflow_mode_scope mode(off);
	CAPTURE(off);
	auto bind = [&](const char* q, size_t w) {
		const std::string ws = std::to_string(w);
		return std::string(q) + " x:bv[" + ws + "] " + q + " y:bv[" + ws
			+ "] (" + a + ")";
	};
	const std::string f1 = "(" + bind("ex", 2) + ") || (" + bind("ex", 3) + ").";
	const std::string f2 = "(" + bind("all", 2) + ") && (" + bind("all", 3) + ").";
	const std::string f3 = "ex x:bv[3] ex y:bv[3] (x = {5}:bv[3] && y = {6}:bv[3] && "
		+ bind("ex", 2) + ").";
	const std::string f4 = "(" + bind("ex", 3) + ") || (" + bind("ex", 2) + ").";
	CAPTURE(f1);
	CHECK(sat_or_fail(f1.c_str()) == (ex[0] || ex[1]));
	CAPTURE(f2);
	CHECK(sat_or_fail(f2.c_str()) == (all[0] && all[1]));
	CAPTURE(f3);
	CHECK(sat_or_fail(f3.c_str()) == ex[0]);
	CAPTURE(f4);
	CHECK(sat_or_fail(f4.c_str()) == (ex[0] || ex[1]));
}

/// Whether @p s is refused: it does not parse, or does not type.
bool refused(const char* s) {
	auto parsed = tau::get(s);
	if (!parsed.has_value() || !parsed.value()) return true;
	auto nso = get_nso_rr<node_t>(parsed.value());
	return !nso.has_value();
}

bool has_division(const term& t) {
	if (t.o == op::div || t.o == op::mod) return true;
	for (const auto& c : t.ch) if (has_division(c)) return true;
	return false;
}

// The parts of the oracle, one doctest case each (see TEST_SUITE below).
// Verdicts and pairs run at the widths (2,2) and (3,3); values run at the
// widths @p W only. Inputs of different widths (x and y of different
// widths) are typed by `overflow off` only.
enum class part { verdicts, values, pairs };

void run(bool off, part p, widths W = { 0, 0 }) {
	const bool mixed = W.x != W.y;
	size_t index = 0;
	for (const auto& t : terms()) {
	++index;
	switch (p) {
	case part::verdicts:
		for (size_t w : { size_t{ 2 }, size_t{ 3 } }) {
			check(t, { w, w }, off, rel::eq);
			check(t, { w, w }, off, rel::lt);
			check(t, { w, w }, off, rel::interval);
		}
		break;
	case part::values:
		if (mixed) check(t, W, off, rel::eq);
		check_values(t, W, off);
		break;
	case part::pairs:
		if (has_division(t))
			for (size_t w : { size_t{ 2 }, size_t{ 3 } })
				check_pairs(t, { w, w }, off);
		// every term that divides, and every third other one
		if (has_division(t) || index % 3 == 0) check_scopes(t, off);
		break;
	}
	}
}

// Functions eliminated into formulas: a call has the verdict of its body
// written in place. Under `overflow off` the body is the term itself,
// `f(a, b) := t`; under `overflow on` it is a conditional term,
// `f(a, b) := (a = b ? t : a)`. The formulas are `ex x ex y (f(x, y) = 1)`
// and `all x all y !(f(x, y) = 1)` (a call whose body has no value makes its
// atom false, and the negation true), compared with enumeration.
void check_function(const term& t, widths W, bool off) {
	auto wo = off ? width_off(t, W) : std::optional<size_t>{ W.x };
	if (!wo || *wo == 0 || *wo > 12) return;
	const size_t w = *wo;
	const u64 c = 1;
	bool exists = false, none = true;
	for (u64 x = 0; x <= mask(W.x); ++x) for (u64 y = 0; y <= mask(W.y); ++y) {
		std::optional<u64> v = off ? eval_off(t, x, y, W)
			: std::optional<u64>{ x == y ? eval_on(t, x, y, W.x) : x };
		const bool h = v && *v == c;
		exists = exists || h;
		none = none && !h;
	}
	const std::string wx = std::to_string(W.x), wy = std::to_string(W.y);
	const std::string tb = rename(str(t, W), names{ "a", "b" });
	const std::string def = "f(a:bv[" + wx + "], b:bv[" + wy + "]) := "
		+ (off ? tb : "(a = b ? " + tb + " : a)") + ". ";
	const std::string atom = "f(x, y) = " + cst(c, w);
	const std::string ex = def + "ex x:bv[" + wx + "] ex y:bv[" + wy
		+ "] (" + atom + ").";
	const std::string all = def + "all x:bv[" + wx + "] all y:bv[" + wy
		+ "] !(" + atom + ").";
	idni::tau_lang::overflow_mode_scope mode(off);
	CAPTURE(off);
	CAPTURE(ex);
	CHECK(sat_or_fail(ex.c_str()) == exists);
	CAPTURE(all);
	CHECK(sat_or_fail(all.c_str()) == none);
}

// The value of a call at every assignment (one valid formula per value of
// x, as check_values does): `f(a, b) := t` under `overflow off`, and
// `f(a, b) := (a = b ? t : a)` under `overflow on`, so that a wrong case, a
// wrong value at one assignment or swapped arguments fail. (The verdicts of
// check_function alone cannot fail on a wrong case under `on`: the else
// branch makes `f(x, y) = 1` hold at x = 1, y = 0 whatever t is.)
void check_function_values(const term& t, widths W, bool off) {
	auto wo = off ? width_off(t, W) : std::optional<size_t>{ W.x };
	if (!wo || *wo == 0 || *wo > 12) return;
	const size_t w = *wo;
	const std::string wx = std::to_string(W.x), wy = std::to_string(W.y);
	const std::string tb = rename(str(t, W), names{ "a", "b" });
	const std::string def = "f(a:bv[" + wx + "], b:bv[" + wy + "]) := "
		+ (off ? tb : "(a = b ? " + tb + " : a)") + ". ";
	idni::tau_lang::overflow_mode_scope mode(off);
	CAPTURE(off);
	for (u64 x = 0; x <= mask(W.x); ++x) {
		std::string row;
		for (u64 y = 0; y <= mask(W.y); ++y) {
			std::optional<u64> v = off ? eval_off(t, x, y, W)
				: std::optional<u64>{ x == y ? eval_on(t, x, y, W.x) : x };
			const std::string at = "y = {" + std::to_string(y) + "}:bv["
				+ wy + "]";
			const std::string val = v
				? "f(x, y) = " + cst(*v, w)
				: "!(f(x, y) = " + cst(0, w) + ") && !(f(x, y) != "
					+ cst(0, w) + ")";
			row += (row.empty() ? "" : " || ") + ("(" + at + " && " + val + ")");
		}
		const std::string f = def + "all x:bv[" + wx + "] all y:bv[" + wy
			+ "] (x != {" + std::to_string(x) + "}:bv[" + wx + "] || "
			+ row + ").";
		CAPTURE(f);
		CHECK(sat_or_fail(f.c_str()));
	}
}

void run_functions(bool off) {
	for (const auto& t : terms()) {
		for (size_t W : { size_t{ 2 }, size_t{ 3 } })
			check_function(t, { W, W }, off);
		check_function_values(t, { 2, 2 }, off);
	}
}

} // namespace

// The cases run as separate ctest shards (TAU_TEST_SHARDS_ in
// tests/CMakeLists.txt): one per case, in this order.
TEST_SUITE("overflow oracle") {
	TEST_CASE("overflow off: verdicts over bv[2] and bv[3]") {
		run(true, part::verdicts);
	}
	TEST_CASE("overflow off: the value at every assignment, bv[2]") {
		run(true, part::values, { 2, 2 });
	}
	TEST_CASE("overflow off: the value at every assignment, bv[3]") {
		run(true, part::values, { 3, 3 });
	}
	TEST_CASE("overflow off: partial atom pairs") {
		run(true, part::pairs);
	}
	TEST_CASE("overflow off: mixed input widths, x:bv[2] and y:bv[3]") {
		run(true, part::values, { 2, 3 });
	}
	TEST_CASE("overflow off: mixed input widths, x:bv[3] and y:bv[2]") {
		run(true, part::values, { 3, 2 });
	}
	TEST_CASE("overflow on: verdicts over bv[2] and bv[3]") {
		run(false, part::verdicts);
	}
	TEST_CASE("overflow on: the value at every assignment, bv[2]") {
		run(false, part::values, { 2, 2 });
	}
	TEST_CASE("overflow on: the value at every assignment, bv[3]") {
		run(false, part::values, { 3, 3 });
	}
	TEST_CASE("overflow on: partial atom pairs") {
		run(false, part::pairs);
	}
	TEST_CASE("overflow off: a call has the verdict of its body in place") {
		run_functions(true);
	}
	TEST_CASE("overflow on: a call of a function defined by cases") {
		run_functions(false);
	}
	TEST_CASE("overflow off: malformed literals and impossible widths are refused") {
		idni::tau_lang::overflow_mode_scope mode(true);
		for (const char* s : {
			"ex x:bv[2] (x / {4}:bv[2] = 0).",
			"ex x:bv[2] (0 / {4}:bv[2] = 0).",
			"ex x:bv[2] ex y:bv[3] ((x & y) = {1}:bv[2]).",
			"ex x:bv[2] ex y:bv[2] (x + y = {1}:bv[2]).",
			"ex x:bv[2] ex y:bv[2] (x * y = {1}:bv[3]).",
			"ex x:bv[2] ex y:bv[2] (x << y = {1}:bv[2]).",
			"ex x:bv[2] (x << {4}:bv[2] = {1}:bv[6]).",
			"ex x:bv[2] (x - {1}:bv[2] = {1}:bv[3]).",
			"ex x:bv[2] ((0 !& 0) * x = {1}:bv[2]).",
			"ex x:bv[65536] (x = {1}:bv[2]).",
		}) {
			CAPTURE(s);
			CHECK(refused(s));
		}
	}
}
