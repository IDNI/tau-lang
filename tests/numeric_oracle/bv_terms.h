// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The two-variable questions of the overflow and widening oracles.
// The declared width, the width of a subterm and the width at which
// arithmetic is done can all differ. Each oracle supplies its own widths.

#ifndef __IDNI__TAU__TESTS__NUMERIC_ORACLE__BV_TERMS_H__
#define __IDNI__TAU__TESTS__NUMERIC_ORACLE__BV_TERMS_H__

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace bv_oracle {

using std::size_t;
struct widths { size_t x, y; };
struct names { std::string x = "x", y = "y"; };

enum class op { x, y, one, zero, top, add, sub, mul, div, mod, shl, shr,
	shl1, shl2, shr1, shr2, shr3, band, bor, bxor, bnand, bnor, bxnor, neg, min, max,
	narrow };

struct term {
	op o;
	std::vector<term> ch;
};

inline term leaf(op o) { return { o, {} }; }
inline term bin(op o, term a, term b) { return { o, { std::move(a), std::move(b) } }; }
inline term un(op o, term a) { return { o, { std::move(a) } }; }

using u64 = std::uint64_t;
inline u64 mask(size_t w) { return w >= 64 ? ~u64{ 0 } : (u64{ 1 } << w) - 1; }

// Widening spells zero and shift counts with the declared type and
// includes constant pairs, the largest value, subtraction and variable <<.
inline std::vector<term> flat_terms(bool typed) {
	std::vector<term> leaves{ leaf(op::x), leaf(op::y), leaf(op::one), leaf(op::zero) };
	if (typed) leaves.push_back(leaf(op::top));
	std::vector<term> out;
	for (op o : { op::add, op::sub, op::mul, op::div, op::mod, op::shl,
		op::shr, op::band, op::bor, op::bxor, op::bnand, op::bnor, op::bxnor,
		op::min, op::max })
	{
		if (!typed && (o == op::sub || o == op::shl)) continue;
		for (const auto& a : leaves) for (const auto& b : leaves)
			if (typed || a.o == op::x || a.o == op::y || b.o == op::x || b.o == op::y)
				out.push_back(bin(o, a, b));
	}
	return out;
}

inline std::string cst(u64 v, size_t w) {
	return w ? "{" + std::to_string(v) + "}:bv[" + std::to_string(w) + "]" : "0";
}

inline std::string str(const term& t, size_t w, bool typed, const names& n = {}) {
	auto child = [&](size_t i) { return str(t.ch[i], w, typed, n); };
	auto p = [&](size_t i) { return "(" + child(i) + ")"; };
	const std::string ty = typed ? ":bv[" + std::to_string(w) + "]" : "";
	switch (t.o) {
	case op::x: return n.x;
	case op::y: return n.y;
	case op::one: return cst(1, w);
	case op::zero: return cst(0, typed ? w : 0);
	case op::top: return cst(mask(w), w);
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
	case op::shr2: return p(0) + " >> {2}" + ty;
	case op::shr3: return p(0) + " >> {3}" + ty;
	case op::band: return p(0) + " & " + p(1);
	case op::bor: return p(0) + " | " + p(1);
	case op::bxor: return p(0) + " ^ " + p(1);
	case op::bnand: return p(0) + " !& " + p(1);
	case op::bnor: return p(0) + " !| " + p(1);
	case op::bxnor: return p(0) + " !^ " + p(1);
	case op::neg: return p(0) + "'";
	case op::min: return "min(" + child(0) + ", " + child(1) + ")";
	case op::max: return "max(" + child(0) + ", " + child(1) + ")";
	case op::narrow: return "(bv[" + std::to_string(w) + "]) " + p(0);
	}
	return "";
}

inline std::string quantified(const std::string& q, widths w,
	const std::string& body, const names& n = {})
{
	return q + " " + n.x + ":bv[" + std::to_string(w.x) + "] " + q + " "
		+ n.y + ":bv[" + std::to_string(w.y) + "] (" + body + ")";
}

enum class rel { eq, lt, interval, above_top };

struct comparison {
	rel r;
	size_t w;
	u64 lo = 1, hi = u64{ 1 } << (w - 1), top = mask(w);

	bool holds(u64 v) const {
		switch (r) {
		case rel::eq: return v == lo;
		case rel::lt: return v < hi;
		case rel::interval: return lo <= v && v <= hi;
		case rel::above_top: return v > top;
		}
		return false;
	}
	std::string atom(const std::string& text) const {
		const auto t = "(" + text + ")";
		switch (r) {
		case rel::eq: return t + " = " + cst(lo, w);
		case rel::lt: return t + " < " + cst(hi, w);
		case rel::interval: return cst(lo, w) + " <= " + t + " <= " + cst(hi, w);
		case rel::above_top: return t + " > " + cst(top, w);
		}
		return {};
	}
};

// Fixed-width operations, also used inside a narrowing cast.
inline u64 binary(op o, u64 a, u64 b, size_t w) {
	const u64 m = mask(w);
	switch (o) {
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

/// The value of @p t in the default mode, modulo 2^w.
inline u64 modular(const term& t, u64 x, u64 y, size_t w) {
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
	case op::shr2: return a >> 2;
	case op::shr3: return a >> 3;
	case op::narrow: return a;
	default: break;
	}
	return binary(t.o, a, modular(t.ch[1], x, y, w), w);
}

} // namespace bv_oracle

#endif // __IDNI__TAU__TESTS__NUMERIC_ORACLE__BV_TERMS_H__
