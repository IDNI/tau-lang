// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// A brute-force oracle for bitvector arithmetic under `overflow off` and
// `overflow on` (overflow_mode.h). Small terms over two variables and every
// operator are generated. Each term t is checked at the input widths 2 and
// 3 (and, under `overflow off`, with y one bit wider than x), against the
// relations `t = c`, `t < c` and `lo <= t <= hi`:
// - Tau decides `ex x ex y (t R c)` and `all x all y (t R c)`, compared
//   with enumerating every value of x and y;
// - for every fourth term, Tau also decides `x = a && y = b && t R c` for
//   every value a, b, so that a wrong value at one assignment cannot hide
//   behind the aggregates.
// The arithmetic is:
// - `overflow off`: exact integer arithmetic, each term of the width the
//   typing rule gives it (the untyped literal `0` adds no width), a division
//   or remainder by 0 has no value and makes its atom false;
// - `overflow on`: arithmetic modulo 2^W at the declared width W, `x / 0` is
//   all ones and `x % 0` is x.

#include "test_integration-satisfiability_helper.h"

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

// Checks Tau against enumeration for the term @p t at the widths @p W, under
// @p off, with the relation @p r; @p each also checks every assignment.
void check(const term& t, widths W, bool off, rel r, bool each) {
	auto wo = off ? width_off(t, W) : std::optional<size_t>{ W.x };
	if (!wo || *wo == 0 || *wo > 12) return;
	const size_t w = *wo;
	const u64 lo = 1, hi = u64{ 1 } << (w - 1);
	auto holds_at = [&](u64 x, u64 y) {
		u64 v;
		if (off) {
			auto e = eval_off(t, x, y, W);
			if (!e) return false;
			v = *e;
		} else v = eval_on(t, x, y, W.x);
		switch (r) {
		case rel::eq: return v == lo;
		case rel::lt: return v < hi;
		case rel::interval: return lo <= v && v <= hi;
		}
		return false;
	};
	auto c = [&](u64 v) {
		return "{" + std::to_string(v) + "}:bv[" + std::to_string(w) + "]";
	};
	const std::string ts = "(" + str(t, W) + ")";
	const std::string atom = r == rel::eq ? ts + " = " + c(lo)
		: r == rel::lt ? ts + " < " + c(hi)
		: c(lo) + " <= " + ts + " <= " + c(hi);
	const std::string wx = std::to_string(W.x), wy = std::to_string(W.y);
	bool exists = false, forall = true;
	idni::tau_lang::overflow_mode_scope mode(off);
	CAPTURE(off);
	for (u64 x = 0; x <= mask(W.x); ++x) for (u64 y = 0; y <= mask(W.y); ++y) {
		const bool h = holds_at(x, y);
		exists = exists || h;
		forall = forall && h;
		if (!each) continue;
		const std::string one = "x:bv[" + wx + "] = {" + std::to_string(x)
			+ "}:bv[" + wx + "] && y:bv[" + wy + "] = {" + std::to_string(y)
			+ "}:bv[" + wy + "] && " + atom + ".";
		CAPTURE(one);
		CHECK(sat_or_fail(one.c_str()) == h);
	}
	const std::string ex = "ex x:bv[" + wx + "] ex y:bv[" + wy + "] ("
		+ atom + ").";
	const std::string all = "all x:bv[" + wx + "] all y:bv[" + wy + "] ("
		+ atom + ").";
	CAPTURE(ex);
	CHECK(sat_or_fail(ex.c_str()) == exists);
	CAPTURE(all);
	CHECK(sat_or_fail(all.c_str()) == forall);
}

void run(bool off) {
	size_t i = 0;
	for (const auto& t : terms()) {
		const bool each = i % 4 == 0;
		for (size_t W : { size_t{ 2 }, size_t{ 3 } }) {
			check(t, { W, W }, off, rel::eq, each && W == 2);
			check(t, { W, W }, off, rel::lt, false);
			check(t, { W, W }, off, rel::interval, false);
		}
		// inputs of different widths: only `overflow off` types them
		if (off) check(t, { 2, 3 }, off, i % 2 ? rel::lt : rel::eq, false);
		++i;
	}
}

} // namespace

TEST_SUITE("overflow oracle") {
	TEST_CASE("overflow off: exact arithmetic over bv[2] and bv[3]") {
		run(true);
	}
	TEST_CASE("overflow on: modular arithmetic over bv[2] and bv[3]") {
		run(false);
	}
}
