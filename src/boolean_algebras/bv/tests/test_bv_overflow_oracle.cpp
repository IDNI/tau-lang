// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// A brute-force oracle for bitvector arithmetic under `overflow off` and
// `overflow on` (overflow_mode.h). Small terms over two variables of width 2
// or 3 and every operator are generated; for each, a closed formula
// `ex x ex y (t R c)` and `all x all y (t R c)` is decided by Tau and by
// enumerating every value of x and y:
// - `overflow off`: exact integer arithmetic, each term of the width the
//   typing rule gives it, a division or remainder by 0 has no value and makes
//   its atom false;
// - `overflow on`: arithmetic modulo 2^W at the declared width W, `x / 0` is
//   all ones and `x % 0` is x.

#include "test_integration-satisfiability_helper.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace {

enum class op { x, y, one, add, mul, div, mod, shl1, shl2, shr, shr1, shr2,
	shr3, band, bor, bxor, neg, min, max, narrow };

struct term {
	op o;
	std::vector<term> ch;
};

term leaf(op o) { return { o, {} }; }
term bin(op o, term a, term b) { return { o, { std::move(a), std::move(b) } }; }
term un(op o, term a) { return { o, { std::move(a) } }; }

using u64 = std::uint64_t;
u64 mask(size_t w) { return w >= 64 ? ~u64{ 0 } : (u64{ 1 } << w) - 1; }

// The width of @p t under `overflow off` (0: not well typed, skipped).
size_t width_off(const term& t, size_t W) {
	auto a = [&]() { return width_off(t.ch[0], W); };
	auto b = [&]() { return width_off(t.ch[1], W); };
	switch (t.o) {
	case op::x: case op::y: case op::one: return W;
	case op::add: { size_t p = a(), q = b(); return p && q ? std::max(p, q) + 1 : 0; }
	case op::mul: { size_t p = a(), q = b(); return p && q ? p + q : 0; }
	case op::div: { size_t p = a(), q = b(); return p && q ? p : 0; }
	case op::mod: { size_t p = a(), q = b(); return p && q ? q : 0; }
	case op::shl1: { size_t p = a(); return p ? p + 1 : 0; }
	case op::shl2: { size_t p = a(); return p ? p + 2 : 0; }
	// a shift by a variable amount is refused under `overflow off`
	case op::shr: return 0;
	case op::shr1: case op::shr2: case op::shr3: return a();
	case op::band: case op::bor: case op::bxor: {
		size_t p = a(), q = b(); return p && p == q ? p : 0; }
	case op::neg: return a();
	case op::min: case op::max: { size_t p = a(), q = b(); return p && q ? std::max(p, q) : 0; }
	case op::narrow: return a() ? W : 0;
	}
	return 0;
}

// The value of @p t under `overflow off`: nullopt when a divisor is 0.
std::optional<u64> eval_off(const term& t, u64 x, u64 y, size_t W) {
	if (t.o == op::x) return x;
	if (t.o == op::y) return y;
	if (t.o == op::one) return 1;
	auto a = eval_off(t.ch[0], x, y, W);
	if (!a) return std::nullopt;
	if (t.o == op::neg) return mask(width_off(t, W)) & ~*a;
	if (t.o == op::shl1) return *a << 1;
	if (t.o == op::shl2) return *a << 2;
	if (t.o == op::shr1) return *a >> 1;
	if (t.o == op::shr2) return *a >> 2;
	if (t.o == op::shr3) return *a >> 3;
	if (t.o == op::narrow) return *a & mask(W);
	auto b = eval_off(t.ch[1], x, y, W);
	if (!b) return std::nullopt;
	switch (t.o) {
	case op::add: return *a + *b;
	case op::mul: return *a * *b;
	case op::div: if (*b == 0) return std::nullopt; return *a / *b;
	case op::mod: if (*b == 0) return std::nullopt; return *a % *b;
	case op::shr: return *b >= 64 ? 0 : *a >> *b;
	case op::band: return *a & *b;
	case op::bor: return *a | *b;
	case op::bxor: return *a ^ *b;
	case op::min: return std::min(*a, *b);
	case op::max: return std::max(*a, *b);
	default: return std::nullopt;
	}
}

// The value of @p t under `overflow on`, modulo 2^W.
u64 eval_on(const term& t, u64 x, u64 y, size_t W) {
	const u64 m = mask(W);
	if (t.o == op::x) return x;
	if (t.o == op::y) return y;
	if (t.o == op::one) return 1;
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
	case op::min: return std::min(a, b);
	case op::max: return std::max(a, b);
	default: return 0;
	}
}

std::string str(const term& t, size_t W) {
	auto p = [&](size_t i) { return "(" + str(t.ch[i], W) + ")"; };
	switch (t.o) {
	case op::x: return "x";
	case op::y: return "y";
	case op::one: return "{1}:bv[" + std::to_string(W) + "]";
	case op::add: return p(0) + " + " + p(1);
	case op::mul: return p(0) + " * " + p(1);
	case op::div: return p(0) + " / " + p(1);
	case op::mod: return p(0) + " % " + p(1);
	case op::shl1: return p(0) + " << {1}";
	case op::shl2: return p(0) + " << {2}";
	case op::shr1: return p(0) + " >> {1}";
	case op::shr2: return p(0) + " >> {2}";
	case op::shr3: return p(0) + " >> {3}";
	case op::shr: return p(0) + " >> " + p(1);
	case op::band: return p(0) + " & " + p(1);
	case op::bor: return p(0) + " | " + p(1);
	case op::bxor: return p(0) + " ^ " + p(1);
	case op::neg: return p(0) + "'";
	case op::min: return "min(" + str(t.ch[0], W) + ", " + str(t.ch[1], W) + ")";
	case op::max: return "max(" + str(t.ch[0], W) + ", " + str(t.ch[1], W) + ")";
	case op::narrow: return "(bv[" + std::to_string(W) + "]) " + p(0);
	}
	return "";
}

// The generated terms: every operator over the leaves, and two levels of
// the arithmetic operators.
std::vector<term> terms() {
	std::vector<term> leaves = { leaf(op::x), leaf(op::y), leaf(op::one) };
	const std::vector<op> binary = { op::add, op::mul, op::div, op::mod,
		op::shr, op::band, op::bor, op::bxor, op::min, op::max };
	std::vector<term> out;
	for (op o : binary)
		for (const auto& a : leaves) for (const auto& b : leaves)
			if (!(a.o == op::one && b.o == op::one))
				out.push_back(bin(o, a, b));
	out.push_back(un(op::neg, leaf(op::x)));
	out.push_back(un(op::shl1, leaf(op::x)));
	for (op o : { op::shl1, op::shl2, op::shr1, op::shr2, op::shr3 }) {
		out.push_back(un(o, leaf(op::y)));
		out.push_back(un(o, bin(op::add, leaf(op::x), leaf(op::y))));
		out.push_back(un(o, bin(op::mul, leaf(op::x), leaf(op::y))));
	}
	out.push_back(un(op::narrow, bin(op::add, leaf(op::x), leaf(op::y))));
	out.push_back(un(op::narrow, bin(op::mul, leaf(op::x), leaf(op::y))));
	const std::vector<op> arith = { op::add, op::mul, op::div, op::mod };
	for (op o1 : arith) for (op o2 : arith) {
		out.push_back(bin(o2, bin(o1, leaf(op::x), leaf(op::y)), leaf(op::x)));
		out.push_back(bin(o2, leaf(op::y), bin(o1, leaf(op::x), leaf(op::one))));
	}
	out.push_back(un(op::neg, bin(op::add, leaf(op::x), leaf(op::y))));
	out.push_back(un(op::shl1, bin(op::mul, leaf(op::x), leaf(op::y))));
	out.push_back(bin(op::shr, bin(op::add, leaf(op::x), leaf(op::y)), leaf(op::y)));
	return out;
}

struct verdicts { bool exists = false, forall = true; };

// Checks Tau's `ex x ex y (t R c)` and `all x all y (t R c)` against
// enumeration, R alternating between `=` and `<`.
void check(const term& t, size_t W, bool off, size_t i) {
	const size_t w = off ? width_off(t, W) : W;
	if (w == 0 || w > 12) return;
	const bool lt = i % 2 == 1;
	const u64 c = (i / 2) % 2 == 0 ? 1 : (u64{ 1 } << (w - 1));
	verdicts v;
	for (u64 x = 0; x <= mask(W); ++x) for (u64 y = 0; y <= mask(W); ++y) {
		bool holds;
		if (off) {
			auto e = eval_off(t, x, y, W);
			holds = e && (lt ? *e < c : *e == c);
		} else {
			u64 e = eval_on(t, x, y, W);
			holds = lt ? e < c : e == c;
		}
		v.exists = v.exists || holds;
		v.forall = v.forall && holds;
	}
	const std::string ws = std::to_string(W);
	const std::string atom = str(t, W) + (lt ? " < " : " = ") + "{"
		+ std::to_string(c) + "}:bv[" + std::to_string(w) + "]";
	const std::string ex = "ex x:bv[" + ws + "] ex y:bv[" + ws + "] ("
		+ atom + ").";
	const std::string all = "all x:bv[" + ws + "] all y:bv[" + ws + "] ("
		+ atom + ").";
	idni::tau_lang::overflow_mode_scope mode(off);
	CAPTURE(off);
	CAPTURE(ex);
	CHECK(sat_or_fail(ex.c_str()) == v.exists);
	CAPTURE(all);
	CHECK(sat_or_fail(all.c_str()) == v.forall);
}

} // namespace

TEST_SUITE("overflow oracle") {
	TEST_CASE("overflow off: exact arithmetic over bv[2] and bv[3]") {
		size_t i = 0;
		for (const auto& t : terms()) {
			check(t, 2 + i % 2, true, i);
			++i;
		}
	}
	TEST_CASE("overflow on: modular arithmetic over bv[2] and bv[3]") {
		size_t i = 0;
		for (const auto& t : terms()) {
			check(t, 2 + i % 2, false, i);
			++i;
		}
	}
}
