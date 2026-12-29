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

#include "numeric_oracle/bv_terms.h"
#include "scoped_value.h"

namespace bv_oracle {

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
	if (t.ch.empty()) return w;
	const size_t a = needed(t.ch[0], w);
	switch (t.o) {
	case op::neg: case op::shr1: case op::shr2: case op::shr3: return a;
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
	case op::shr2: return a >> 2;
	case op::shr3: return a >> 3;
	default: break;
	}
	const u64 b = widened(t.ch[1], x, y, w, W);
	if (t.o == op::div && !b) return mask(needed(t.ch[0], w));
	return binary(t.o, a, b, W);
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
		for (op o : { op::bor, op::bxor, op::band }) out.push_back(bin(o, t, n));
		for (op o : { op::sub, op::bxor }) {
			out.push_back(bin(o, t, t));
			out.push_back(un(op::neg, bin(o, t, t)));
		}
		out.push_back(bin(op::add, t, zero));
		out.push_back(bin(op::mul, t, one));
		out.push_back(bin(op::mul, t, zero));
		out.push_back(un(op::neg, bin(op::mul, t, zero)));
		out.push_back(bin(op::band, t, zero));
		for (op o : { op::band, op::bor, op::min, op::max })
			out.push_back(bin(o, t, top));
		out.push_back(bin(op::min, t, zero));
		out.push_back(bin(op::div, t, zero));
		out.push_back(bin(op::div, t, y));
		out.push_back(bin(op::sub, bin(op::add, t, zero), top));
	}
	out.push_back(bin(op::shl, zero, bin(op::add, one, one)));
	for (op o : { op::sub, op::div }) out.push_back(un(op::neg, bin(o, x, y)));
	for (op o : { op::add, op::sub, op::mul, op::div }) {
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
	out.push_back(bin(op::add, un(op::neg, x), one));
	out.push_back(bin(op::shl, x, bin(op::add, one, one)));
	out.push_back(bin(op::shl, one, bin(op::add, one, one)));
	out.push_back(un(op::narrow, bin(op::add, x, y)));
	out.push_back(un(op::narrow, bin(op::mul, x, y)));
	out.push_back(bin(op::add, un(op::narrow, bin(op::add, x, y)), one));
	return out;
}

void check_all(const std::vector<term>& terms, size_t w) {
	// the formula must be built under the mode
	const scoped_value on{ bv_widening, true };
	for (const auto& t : terms) {
		const auto text = str(t, w, true);
		CAPTURE(text);
		CAPTURE(w);
		// the constant side has the declared width
		const size_t W = std::max(widest(t, w), w);
		REQUIRE(W <= 60);
		for (rel r : { rel::eq, rel::lt, rel::interval, rel::above_top }) {
			const comparison test{ r, w };
			const auto atom = test.atom(text);
			bool exists = false, forall = true;
			for (u64 x = 0; x <= mask(w); ++x) for (u64 y = 0; y <= mask(w); ++y) {
				const bool h = test.holds(widened(t, x, y, w, W));
				exists |= h;
				forall &= h;
			}
			for (auto [q, want] : { std::pair{ "ex", exists }, std::pair{ "all", forall } }) {
				const auto formula = quantified(q, { w, w }, atom) + ".";
				CAPTURE(formula);
				CHECK(sat_or_fail(formula.c_str()) == want);
			}
		}
	}
}

} // namespace bv_oracle

TEST_SUITE("bv widening oracle") {
	using namespace bv_oracle;

	TEST_CASE("every operator over two leaves, at width 2") {
		check_all(flat_terms(true), 2);
	}

	TEST_CASE("the shapes a simplification could change, at width 2") {
		check_all(shaped_terms(), 2);
	}

	TEST_CASE("the shapes a simplification could change, at width 3") {
		check_all(shaped_terms(), 3);
	}
}
