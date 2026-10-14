// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Unit tests for src/anti_prenex/eliminate/linear_arithmetic.h: §7
// LINEAR_ARITHMETIC_TO_BA, every operator against integer arithmetic.
// Spec: anti_prenex.md §7 (the LINEAR_ARITHMETIC_TO_BA block), §1 (LINEAR).
//
// A bit is a TRUTH TABLE over every assignment of eight input bits, so one
// computation is checked on all 256 assignments at once: an operand of
// width n takes n input bits, a second one the next n, and the result is
// read back as an integer per assignment. Widths run from 1 to 4, constants
// over every value, 0, 1 and all-ones among them. The table counts the
// operations built on it, which is how folding is observed.

#include "test_init.h"
#include "anti_prenex/eliminate/linear_arithmetic.h"

#include <algorithm>
#include <bitset>
#include <cstdint>

namespace ap = idni::tau_lang::anti_prenexing;

namespace {

/// A bit as its truth table over all assignments of eight input bits.
struct table {
	std::bitset<256> v;
	/// Operations built since the last reset.
	inline static size_t ops = 0;

	friend table operator&(const table& a, const table& b) {
		return ++ops, table{ a.v & b.v }; }
	friend table operator|(const table& a, const table& b) {
		return ++ops, table{ a.v | b.v }; }
	friend table operator^(const table& a, const table& b) {
		return ++ops, table{ a.v ^ b.v }; }
	friend table operator~(const table& a) { return ++ops, table{ ~a.v }; }
	friend bool operator==(const table& a, bool b) {
		return b ? a.v.all() : a.v.none(); }
};

using la_t = ap::linear_arithmetic<table>;
using word = la_t::word;
using bits = la_t::bits;

const la_t la{ table{}, table{ std::bitset<256>().set() } };

/// Input bit `j`: set on the assignments whose bit `j` is set.
table input(size_t j) {
	table t;
	for (size_t a = 0; a < 256; ++a) t.v[a] = (a >> j) & 1;
	return t;
}

/// A word of width @p n over the input bits from @p first on.
word variable(size_t first, size_t n) {
	word w;
	for (size_t i = 0; i < n; ++i) w.push_back(input(first + i));
	return w;
}

/// The value @p k as @p n bits.
bits bits_of(uint64_t k, size_t n) {
	bits b(n);
	for (size_t i = 0; i < n; ++i) b[i] = (k >> i) & 1;
	return b;
}

/// The value the word @p w takes on assignment @p a.
uint64_t value(const word& w, size_t a) {
	uint64_t v = 0;
	for (size_t i = 0; i < w.size(); ++i) v |= uint64_t(w[i].v[a]) << i;
	return v;
}

/// The value of the operand of width @p n read from input bit @p first on.
uint64_t operand(size_t a, size_t first, size_t n) {
	return (a >> first) & ((uint64_t{1} << n) - 1);
}

/// Does @p r equal @p expected, mod `2^n`, on every assignment?
template <typename Expected>
bool agrees(const word& r, size_t n, Expected&& expected) {
	const uint64_t mask = (uint64_t{1} << n) - 1;
	for (size_t a = 0; a < 256; ++a)
		if (value(r, a) != (expected(a) & mask)) return false;
	return true;
}

/// The operations @p f builds.
template <typename F>
size_t ops_of(F&& f) {
	table::ops = 0;
	f();
	return table::ops;
}

} // namespace

TEST_SUITE("anti_prenex/eliminate/linear_arithmetic") {

TEST_CASE("L1: sum, difference, comparison, min and max of two variables") {
	for (size_t n = 1; n <= 4; ++n) {
		CAPTURE(n);
		const word s = variable(0, n), t = variable(n, n);
		auto S = [n](size_t a) { return operand(a, 0, n); };
		auto T = [n](size_t a) { return operand(a, n, n); };
		CHECK(agrees(la.add(s, t), n, [&](size_t a) {
			return S(a) + T(a); }));
		const word b = la.borrows(s, t, n + 1);
		CHECK(agrees(la.difference(s, t, b), n, [&](size_t a) {
			return S(a) - T(a); }));
		CHECK(agrees(word{ b.back() }, 1, [&](size_t a) {
			return uint64_t(S(a) < T(a)); }));
		CHECK(agrees(la.select(b.back(), s, t), n, [&](size_t a) {
			return std::min(S(a), T(a)); }));
		CHECK(agrees(la.select(b.back(), t, s), n, [&](size_t a) {
			return std::max(S(a), T(a)); }));
	}
}

TEST_CASE("L2: the same operators with a constant side, either way round") {
	for (size_t n = 1; n <= 4; ++n)
	for (uint64_t k = 0; k < (uint64_t{1} << n); ++k) {
		CAPTURE(n);
		CAPTURE(k);
		const word s = variable(0, n), c = la.constant(bits_of(k, n));
		auto S = [n](size_t a) { return operand(a, 0, n); };
		CHECK(agrees(la.add(s, c), n, [&](size_t a) {
			return S(a) + k; }));
		CHECK(agrees(la.add(c, s), n, [&](size_t a) {
			return k + S(a); }));
		const word b = la.borrows(s, c, n + 1);
		CHECK(agrees(la.difference(s, c, b), n, [&](size_t a) {
			return S(a) - k; }));
		CHECK(agrees(word{ b.back() }, 1, [&](size_t a) {
			return uint64_t(S(a) < k); }));
		const word d = la.borrows(c, s, n + 1);
		CHECK(agrees(la.difference(c, s, d), n, [&](size_t a) {
			return k - S(a); }));
		CHECK(agrees(word{ d.back() }, 1, [&](size_t a) {
			return uint64_t(k < S(a)); }));
		CHECK(agrees(la.select(d.back(), c, s), n, [&](size_t a) {
			return std::min(k, S(a)); }));
	}
}

TEST_CASE("L3: two constants fold to the constant, building nothing") {
	for (size_t n = 1; n <= 4; ++n)
	for (uint64_t j = 0; j < (uint64_t{1} << n); ++j)
	for (uint64_t k = 0; k < (uint64_t{1} << n); ++k) {
		CAPTURE(n);
		CAPTURE(j);
		CAPTURE(k);
		const word s = la.constant(bits_of(j, n));
		const word t = la.constant(bits_of(k, n));
		const uint64_t mask = (uint64_t{1} << n) - 1;
		word sum, diff;
		word b;
		CHECK(ops_of([&] {
			sum = la.add(s, t);
			b = la.borrows(s, t, n + 1);
			diff = la.difference(s, t, b);
		}) == 0);
		CHECK(la_t::constant_of(sum) == bits_of((j + k) & mask, n));
		CHECK(la_t::constant_of(diff) == bits_of((j - k) & mask, n));
		CHECK((b.back() == true) == (j < k));
		CHECK(la_t::decided_less(s, t) == (j < k));
	}
}

TEST_CASE("L4: a product by every constant, through its signed digits") {
	for (size_t n = 1; n <= 4; ++n)
	for (uint64_t k = 0; k < (uint64_t{1} << n); ++k) {
		CAPTURE(n);
		CAPTURE(k);
		const word s = variable(0, n);
		CHECK(agrees(la.multiply(s, bits_of(k, n)), n, [&](size_t a) {
			return operand(a, 0, n) * k; }));
	}
	// `x·15 = (x≪4) ⊟ x`: one subtraction, nothing more.
	const word x = variable(0, 8);
	const size_t one_subtraction = ops_of([&] {
		const word y = la.shift_left(x, 4);
		la.difference(y, x, la.borrows(y, x, 8));
	});
	word r;
	CHECK(ops_of([&] { r = la.multiply(x, bits_of(15, 8)); })
		== one_subtraction);
	CHECK(agrees(r, 8, [](size_t a) { return a * 15; }));
	// All-ones is `−x`, one subtraction from 0.
	const size_t negation = ops_of([&] {
		const word z = la.constant(bits_of(0, 8));
		la.difference(z, x, la.borrows(z, x, 8));
	});
	CHECK(ops_of([&] { r = la.multiply(x, bits_of(255, 8)); })
		== negation);
	CHECK(agrees(r, 8, [](size_t a) { return 256 - a; }));
}

TEST_CASE("L5: a quotient and a remainder by every nonzero constant") {
	for (size_t n = 1; n <= 4; ++n)
	for (uint64_t k = 1; k < (uint64_t{1} << n); ++k) {
		CAPTURE(n);
		CAPTURE(k);
		const word s = variable(0, n);
		const la_t::division d = la.divide(s, bits_of(k, n));
		CHECK(agrees(d.quotient, n, [&](size_t a) {
			return operand(a, 0, n) / k; }));
		CHECK(agrees(d.remainder, n, [&](size_t a) {
			return operand(a, 0, n) % k; }));
	}
	// A wider dividend, still exhaustive: eight bits by 3, 5, 6, 7, 10.
	const word x = variable(0, 8);
	for (uint64_t k : { 3u, 5u, 6u, 7u, 10u }) {
		CAPTURE(k);
		const la_t::division d = la.divide(x, bits_of(k, 8));
		CHECK(agrees(d.quotient, 8, [k](size_t a) { return a / k; }));
		CHECK(agrees(d.remainder, 8, [k](size_t a) { return a % k; }));
	}
}

TEST_CASE("L6: shifts by every count, at and past the width") {
	for (size_t n = 1; n <= 4; ++n)
	for (uint64_t k = 0; k < (uint64_t{1} << n); ++k) {
		CAPTURE(n);
		CAPTURE(k);
		const word s = variable(0, n);
		const size_t m = la_t::count(bits_of(k, n), n);
		CHECK(m == std::min<uint64_t>(k, n));
		CHECK(agrees(la.shift_left(s, m), n, [&](size_t a) {
			return k >= n ? 0 : operand(a, 0, n) << k; }));
		CHECK(agrees(la.shift_right(s, m), n, [&](size_t a) {
			return k >= n ? 0 : operand(a, 0, n) >> k; }));
	}
}

TEST_CASE("L7: a cast keeps the low bits and zero-extends") {
	for (size_t m = 1; m <= 4; ++m)
	for (size_t n = 1; n <= 4; ++n) {
		CAPTURE(m);
		CAPTURE(n);
		const word s = variable(0, m);
		const word r = la.cast(s, n);
		CHECK(r.size() == n);
		CHECK(agrees(r, n, [m](size_t a) { return operand(a, 0, m); }));
	}
}

TEST_CASE("L8: what a constant decides builds nothing") {
	const word x = variable(0, 4);
	const word zero = la.constant(bits_of(0, 4));
	word r;
	CHECK(ops_of([&] { r = la.add(x, zero); }) == 0);
	CHECK(agrees(r, 4, [](size_t a) { return operand(a, 0, 4); }));
	CHECK(ops_of([&] {
		r = la.difference(x, zero, la.borrows(x, zero, 5)); }) == 0);
	CHECK(agrees(r, 4, [](size_t a) { return operand(a, 0, 4); }));
	// Products and quotients by powers of two are shifts.
	for (uint64_t k : { 0u, 1u, 2u, 4u, 8u })
		CHECK(ops_of([&] { la.multiply(x, bits_of(k, 4)); }) == 0);
	for (uint64_t k : { 1u, 2u, 4u, 8u })
		CHECK(ops_of([&] { la.divide(x, bits_of(k, 4)); }) == 0);
	CHECK(ops_of([&] { la.shift_left(x, 2); la.shift_right(x, 2);
		la.cast(x, 2); la.cast(x, 6); }) == 0);
	// A comparison whose constant top bits decide it needs no chain: the
	// shifted word stays below 8.
	const word low = la.shift_right(x, 2);
	CHECK(la_t::decided_less(low, la.constant(bits_of(8, 4))) == true);
	CHECK(!la_t::decided_less(x, la.constant(bits_of(8, 4))).has_value());
	CHECK(ops_of([&] { la.select(table{}, x, low); }) == 0);
}

TEST_CASE("L9: constant_of reads a constant word and refuses a variable one") {
	CHECK(la_t::constant_of(la.constant(bits_of(5, 3))) == bits_of(5, 3));
	CHECK(!la_t::constant_of(variable(0, 3)).has_value());
}

TEST_CASE("L10: a comparison from the top bit down is the chain's last borrow") {
	for (size_t n = 1; n <= 4; ++n) {
		CAPTURE(n);
		const word s = variable(0, n), t = variable(n, n);
		auto S = [n](size_t a) { return operand(a, 0, n); };
		auto T = [n](size_t a) { return operand(a, n, n); };
		const table lt = la.less(s, t);
		CHECK(agrees(word{ lt }, 1, [&](size_t a) {
			return uint64_t(S(a) < T(a)); }));
		CHECK(lt.v == la.borrows(s, t, n + 1).back().v);
		for (uint64_t k = 0; k < (uint64_t{1} << n); ++k) {
			CAPTURE(k);
			const word c = la.constant(bits_of(k, n));
			CHECK(agrees(word{ la.less(s, c) }, 1, [&](size_t a) {
				return uint64_t(S(a) < k); }));
			CHECK(agrees(word{ la.less(c, s) }, 1, [&](size_t a) {
				return uint64_t(k < S(a)); }));
			for (uint64_t j = 0; j < (uint64_t{1} << n); ++j) {
				CAPTURE(j);
				const word d = la.constant(bits_of(j, n));
				table r;
				CHECK(ops_of([&] { r = la.less(d, c); }) == 0);
				CHECK((r == true) == (j < k));
			}
		}
	}
	// A top bit that decides leaves every bit below it unread.
	word s = la.cast(variable(0, 3), 4), t = la.cast(variable(3, 3), 4);
	t[3] = la.constant(bits_of(1, 1))[0];
	table r;
	CHECK(ops_of([&] { r = la.less(s, t); }) == 0);
	CHECK(r == true);
}

} // TEST_SUITE
