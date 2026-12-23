// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// A brute-force oracle for the exact (widened) arithmetic mode,
// `--bv-widening` (README, "Exact (widened) arithmetic mode"). Small terms
// over two variables of one width, constants among them, are compared with a
// constant `c` of that width, `t = c`, `t < c`, `lo <= t <= hi` and
// `t > top` (the top of the declared type): Tau decides `ex x ex y (t R c)`
// and `all x all y (t R c)`, compared with enumerating every value of x and
// y. The terms include the shapes a simplification made while the formula
// is built could change: a complement, the top element, a quotient by 0, a
// difference or a sum with 0 of terms that need more bits than their type,
// and constant arithmetic.
//
// The arithmetic is the README's: the atom is computed at the width `W` its
// arithmetic needs (the widest node of the width rule, the leaves counting
// the declared width `w`), every leaf zero-extended to `W`:
// - `+`, `*` and a shift left by a constant are exact;
// - `-` below 0, a complement (`'`, `!&`, `!|`, `!^`) and a shift by a
//   variable amount take their value at `W`;
// - a quotient by 0 is the largest value of the dividend's width, a
//   remainder by 0 the dividend;
// - a cast to the declared width computes its operand as the default mode
//   does, modulo 2^w;
// - the comparison is exact.

#include "test_integration-satisfiability_helper.h"

#include <cstdint>
#include <string>
#include <vector>

namespace {

enum class op { x, y, one, zero, top, add, sub, mul, div, mod, shl, shr,
	shl1, shl2, shr1, band, bor, bxor, bnand, bnor, bxnor, neg, min, max,
	narrow };

struct term {
	op o;
	std::vector<term> ch;
};

term leaf(op o) { return { o, {} }; }
term bin(op o, term a, term b) { return { o, { std::move(a), std::move(b) } }; }
term un(op o, term a) { return { o, { std::move(a) } }; }

using u64 = std::uint64_t;
u64 mask(size_t w) { return w >= 64 ? ~u64{ 0 } : (u64{ 1 } << w) - 1; }

bool is_leaf(op o) {
	return o == op::x || o == op::y || o == op::one || o == op::zero
		|| o == op::top;
}

u64 widened(const term& t, u64 x, u64 y, size_t w, size_t W);

/// Whether @p t holds a variable or an operation whose value depends on
/// the width it runs at: then a shift by it has no known amount.
bool unknown_amount(const term& t) {
	switch (t.o) {
	case op::x: case op::y: case op::sub: case op::div: case op::neg:
	case op::bnand: case op::bnor: case op::bxnor: case op::narrow:
		return true;
	default: break;
	}
	for (const auto& c : t.ch) if (unknown_amount(c)) return true;
	return false;
}

/// The bits a shift left by @p amount adds: its value when it is known.
size_t growth(const term& amount, size_t w) {
	return unknown_amount(amount) ? 0 : widened(amount, 0, 0, w, 60);
}

/// The width the rule of the mode gives @p t, its leaves of width @p w.
size_t needed(const term& t, size_t w) {
	if (is_leaf(t.o)) return w;
	const size_t a = needed(t.ch[0], w);
	switch (t.o) {
	case op::neg: case op::shr1: return a;
	case op::shl1: return a + 1;
	case op::shl2: return a + 2;
	case op::narrow: return w;
	default: break;
	}
	const size_t b = needed(t.ch[1], w);
	switch (t.o) {
	case op::add: return std::max(a, b) + 1;
	case op::mul: return a + b;
	case op::shl: return a + growth(t.ch[1], w);
	case op::div: case op::mod: case op::shr: return a;
	default: return std::max(a, b);
	}
}

/// The widest node of @p t.
size_t widest(const term& t, size_t w) {
	size_t m = needed(t, w);
	if (t.o == op::narrow) return m; // a boundary: its operand is not read
	for (const auto& c : t.ch) m = std::max(m, widest(c, w));
	return m;
}

/// The value of @p t in the default mode, modulo 2^w.
u64 modular(const term& t, u64 x, u64 y, size_t w) {
	const u64 m = mask(w);
	switch (t.o) {
	case op::x: return x;
	case op::y: return y;
	case op::one: return 1;
	case op::zero: return 0;
	case op::top: return m;
	default: break;
	}
	const u64 a = modular(t.ch[0], x, y, w);
	switch (t.o) {
	case op::neg: return m & ~a;
	case op::shl1: return (a << 1) & m;
	case op::shl2: return (a << 2) & m;
	case op::shr1: return a >> 1;
	case op::narrow: return a;
	default: break;
	}
	const u64 b = modular(t.ch[1], x, y, w);
	switch (t.o) {
	case op::add: return (a + b) & m;
	case op::sub: return (a - b) & m;
	case op::mul: return (a * b) & m;
	case op::div: return b == 0 ? m : a / b;
	case op::mod: return b == 0 ? a : a % b;
	case op::shl: return b >= w ? 0 : (a << b) & m;
	case op::shr: return b >= w ? 0 : a >> b;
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

/// The value of @p t in the mode, computed at @p W, its leaves of width @p w.
u64 widened(const term& t, u64 x, u64 y, size_t w, size_t W) {
	const u64 m = mask(W);
	switch (t.o) {
	case op::x: return x;
	case op::y: return y;
	case op::one: return 1;
	case op::zero: return 0;
	case op::top: return mask(w);
	case op::narrow: return modular(t.ch[0], x, y, w);
	default: break;
	}
	const u64 a = widened(t.ch[0], x, y, w, W);
	switch (t.o) {
	case op::neg: return m & ~a;
	case op::shl1: return (a << 1) & m;
	case op::shl2: return (a << 2) & m;
	case op::shr1: return a >> 1;
	default: break;
	}
	const u64 b = widened(t.ch[1], x, y, w, W);
	switch (t.o) {
	case op::add: return (a + b) & m;
	case op::sub: return (a - b) & m;
	case op::mul: return (a * b) & m;
	case op::div: return b == 0 ? mask(needed(t.ch[0], w)) : a / b;
	case op::mod: return b == 0 ? a : a % b;
	case op::shl: return b >= W ? 0 : (a << b) & m;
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

std::string str(const term& t, size_t w) {
	const std::string ty = ":bv[" + std::to_string(w) + "]";
	auto p = [&](size_t i) { return "(" + str(t.ch[i], w) + ")"; };
	switch (t.o) {
	case op::x: return "x";
	case op::y: return "y";
	case op::one: return "{1}" + ty;
	case op::zero: return "{0}" + ty;
	case op::top: return "{" + std::to_string(mask(w)) + "}" + ty;
	case op::add: return p(0) + " + " + p(1);
	case op::sub: return p(0) + " - " + p(1);
	case op::mul: return p(0) + " * " + p(1);
	case op::div: return p(0) + " / " + p(1);
	case op::mod: return p(0) + " % " + p(1);
	case op::shl: return p(0) + " << " + p(1);
	case op::shr: return p(0) + " >> " + p(1);
	case op::shl1: return p(0) + " << {1}" + ty;
	case op::shl2: return p(0) + " << {2}" + ty;
	case op::shr1: return p(0) + " >> {1}" + ty;
	case op::band: return p(0) + " & " + p(1);
	case op::bor: return p(0) + " | " + p(1);
	case op::bxor: return p(0) + " ^ " + p(1);
	case op::bnand: return p(0) + " !& " + p(1);
	case op::bnor: return p(0) + " !| " + p(1);
	case op::bxnor: return p(0) + " !^ " + p(1);
	case op::neg: return p(0) + "'";
	case op::min: return "min(" + str(t.ch[0], w) + ", " + str(t.ch[1], w) + ")";
	case op::max: return "max(" + str(t.ch[0], w) + ", " + str(t.ch[1], w) + ")";
	case op::narrow: return "(bv[" + std::to_string(w) + "]) " + p(0);
	}
	return "";
}

const std::vector<op> binary_ops = { op::add, op::sub, op::mul, op::div,
	op::mod, op::shl, op::shr, op::band, op::bor, op::bxor, op::bnand,
	op::bnor, op::bxnor, op::min, op::max };

// Every binary operator over every pair of leaves, constants included.
std::vector<term> flat_terms() {
	const std::vector<term> leaves = { leaf(op::x), leaf(op::y),
		leaf(op::one), leaf(op::zero), leaf(op::top) };
	std::vector<term> out;
	for (op o : binary_ops)
		for (const auto& a : leaves) for (const auto& b : leaves)
			out.push_back(bin(o, a, b));
	return out;
}

// The shapes a simplification made while a formula is built could change:
// over terms that need more bits than their type, and under a complement.
std::vector<term> shaped_terms() {
	const term x = leaf(op::x), y = leaf(op::y), one = leaf(op::one),
		zero = leaf(op::zero), top = leaf(op::top);
	const std::vector<term> wide = { bin(op::add, x, y), bin(op::add, x, x),
		bin(op::mul, x, y), un(op::shl1, x) };
	std::vector<term> out;
	for (const auto& t : wide) {
		const term n = un(op::neg, t);
		out.push_back(n);
		out.push_back(bin(op::bor, t, n));
		out.push_back(bin(op::bxor, t, n));
		out.push_back(bin(op::band, t, n));
		out.push_back(bin(op::sub, t, t));
		out.push_back(un(op::neg, bin(op::sub, t, t)));
		out.push_back(bin(op::bxor, t, t));
		out.push_back(un(op::neg, bin(op::bxor, t, t)));
		out.push_back(bin(op::add, t, zero));
		out.push_back(bin(op::mul, t, one));
		out.push_back(bin(op::mul, t, zero));
		out.push_back(un(op::neg, bin(op::mul, t, zero)));
		out.push_back(bin(op::band, t, zero));
		out.push_back(bin(op::band, t, top));
		out.push_back(bin(op::bor, t, top));
		out.push_back(bin(op::min, t, top));
		out.push_back(bin(op::max, t, top));
		out.push_back(bin(op::min, t, zero));
		out.push_back(bin(op::div, t, zero));
		out.push_back(bin(op::div, t, y));
		out.push_back(bin(op::sub, bin(op::add, t, zero), top));
		out.push_back(bin(op::shl, zero, bin(op::add, one, one)));
	}
	for (op o : { op::add, op::sub, op::mul, op::div }) {
		out.push_back(un(op::neg, bin(o, x, y)));
		out.push_back(un(op::neg, bin(o, one, one)));
		out.push_back(un(op::neg, bin(o, top, one)));
		out.push_back(bin(op::add, bin(o, x, y), one));
	}
	out.push_back(bin(op::add, bin(op::div, x, zero), one));
	// dividends whose value, taken at W, passes their width
	for (const auto& t : { un(op::neg, x), bin(op::sub, x, y),
		bin(op::shl, x, y), bin(op::bnand, x, y),
		bin(op::add, un(op::neg, x), one) })
		for (const auto& d : { y, zero, one, top })
			out.push_back(bin(op::div, t, d));
	out.push_back(bin(op::div, bin(op::div, x, y), zero));
	out.push_back(bin(op::div, bin(op::div, un(op::neg, x), one), y));
	out.push_back(bin(op::div, bin(op::band, un(op::neg, x), y), zero));
	out.push_back(bin(op::add, bin(op::sub, x, y), one));
	out.push_back(bin(op::add, un(op::neg, x), one));
	out.push_back(bin(op::shl, x, bin(op::add, one, one)));
	out.push_back(bin(op::shl, one, bin(op::add, one, one)));
	out.push_back(un(op::narrow, bin(op::add, x, y)));
	out.push_back(un(op::narrow, bin(op::mul, x, y)));
	out.push_back(bin(op::add, un(op::narrow, bin(op::add, x, y)), one));
	return out;
}

enum class rel { eq, lt, interval, above_top };

// Checks Tau against enumeration for the term @p t, of declared width @p w,
// with the relation @p r.
void check(const term& t, size_t w, rel r) {
	const u64 lo = 1, hi = u64{ 1 } << (w - 1), top = mask(w);
	// the constant side has the declared width
	const size_t W = std::max(widest(t, w), w);
	REQUIRE(W <= 60);
	auto holds_at = [&](u64 x, u64 y) {
		const u64 v = widened(t, x, y, w, W);
		switch (r) {
		case rel::eq: return v == lo;
		case rel::lt: return v < hi;
		case rel::interval: return lo <= v && v <= hi;
		case rel::above_top: return v > top;
		}
		return false;
	};
	const std::string ty = ":bv[" + std::to_string(w) + "]";
	auto cst = [&](u64 v) { return "{" + std::to_string(v) + "}" + ty; };
	const std::string ts = "(" + str(t, w) + ")";
	const std::string atom = r == rel::eq ? ts + " = " + cst(lo)
		: r == rel::lt ? ts + " < " + cst(hi)
		: r == rel::interval ? cst(lo) + " <= " + ts + " <= " + cst(hi)
		: ts + " > " + cst(top);
	bool exists = false, forall = true;
	for (u64 x = 0; x <= mask(w); ++x) for (u64 y = 0; y <= mask(w); ++y) {
		const bool h = holds_at(x, y);
		exists = exists || h;
		forall = forall && h;
	}
	const std::string ex = "ex x" + ty + " ex y" + ty + " (" + atom + ").";
	const std::string all = "all x" + ty + " all y" + ty + " (" + atom + ").";
	CAPTURE(ex);
	CHECK(sat_or_fail(ex.c_str()) == exists);
	CAPTURE(all);
	CHECK(sat_or_fail(all.c_str()) == forall);
}

// Sets bv_widening for the scope, as the formula must be built under it.
struct widening_on {
	bool prev = idni::tau_lang::bv_widening;
	widening_on() { idni::tau_lang::bv_widening = true; }
	~widening_on() { idni::tau_lang::bv_widening = prev; }
};

void check_all(const std::vector<term>& terms, size_t w) {
	widening_on on;
	for (const auto& t : terms)
		for (rel r : { rel::eq, rel::lt, rel::interval, rel::above_top })
			check(t, w, r);
}

} // namespace

TEST_SUITE("bv widening oracle") {

	TEST_CASE("every operator over two leaves, at width 2") {
		check_all(flat_terms(), 2);
	}

	TEST_CASE("the shapes a simplification could change, at width 2") {
		check_all(shaped_terms(), 2);
	}

	TEST_CASE("the shapes a simplification could change, at width 3") {
		check_all(shaped_terms(), 3);
	}
}
