// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Unit tests for src/heuristics/normalize_arith.h: the arithmetic form of a
// term and its lone-term spelling. Every expected spelling is built through
// the same construction hooks the heuristic uses, so equal spellings are one
// node. Where two atoms meet, the expectation orders them by `subtree_less`.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "heuristics/normalize_arith.h"

namespace {

bool same(tref a, tref b) { return tau::subtree_equals(a, b); }

const auto keep = [](tref t) { return t; };

tref norm(tref t) { return normalize_arith<node_t>(t, keep); }

/// A Boolean simplifier that records what it is handed and returns it.
struct recorder {
	std::vector<tref>* seen;
	tref operator()(tref t) const { seen->push_back(t); return t; }
};

} // namespace

TEST_SUITE("normalize_arith: no arithmetic type") {

	TEST_CASE("a term of a type without modular arithmetic is kept") {
		std::vector<tref> seen;
		const tref x = tau::build_bf_variable("x", sbf_type_id<node_t>());
		const tref y = tau::build_bf_variable("y", sbf_type_id<node_t>());
		const tref t = build_bf_and<node_t>(x, build_bf_neg<node_t>(y));
		CHECK(same(normalize_arith<node_t>(t, recorder{ &seen }), t));
		CHECK(seen.empty());
	}

	TEST_CASE("an untyped term is kept") {
		const tref t = build_bf_or<node_t>(tau::build_bf_variable("x", 0),
			tau::build_bf_variable("y", 0));
		CHECK(same(norm(t), t));
	}
}

#ifdef TAU_PACK_HAS_BA_BV

namespace {

size_t bvt(size_t n) { return bv_type_id<node_t>(n); }

tref bvvar(const char* name, size_t n = 8) {
	return tau::build_bf_variable(name, bvt(n));
}

tref k(const modular_word& w) {
	return pack_modular_constant<node_t>(bvt(w.width()), w.to_bits());
}
tref k(uint64_t v, size_t n = 8) { return k(modular_word(n, v)); }

tref add(tref l, tref r) { return build_bf_add<node_t>(l, r); }
tref sub(tref l, tref r) { return build_bf_sub<node_t>(l, r); }
tref mul(tref l, tref r) { return build_bf_mul<node_t>(l, r); }
tref shl(tref l, tref r) { return build_bf_shl<node_t>(l, r); }
tref cmp(tref t)         { return build_bf_neg<node_t>(t); }

/// @p a and @p b in content order.
std::pair<tref, tref> ordered(tref a, tref b) {
	return tau::subtree_less(b, a) ? std::pair{ b, a } : std::pair{ a, b };
}

/// The bv[8] lone-term spelling of the monomials @p ms, each its atoms in
/// content order with a coefficient, plus @p constant; a zero drops.
tref spelled(std::vector<std::pair<std::vector<tref>, uint8_t>> ms,
	uint8_t constant)
{
	std::erase_if(ms, [](const auto& m) { return m.second == 0; });
	std::ranges::sort(ms, [](const auto& a, const auto& b) {
		return std::ranges::lexicographical_compare(a.first, b.first,
			subtree_less<node_t>{});
	});
	auto monomial = [](const std::vector<tref>& atoms, uint8_t c) {
		tref acc = c == 1 ? nullptr : k(c);
		for (tref a : atoms) acc = acc ? mul(acc, a) : a;
		return acc;
	};
	tref acc = nullptr;
	for (const auto& [atoms, c] : ms) if (c <= 128) {
		const tref m = monomial(atoms, c);
		acc = acc ? add(acc, m) : m;
	}
	const bool constant_leads = acc == nullptr;
	if (constant_leads) acc = k(constant);
	for (const auto& [atoms, c] : ms) if (c > 128)
		acc = sub(acc, monomial(atoms, uint8_t(-c)));
	if (!constant_leads && constant != 0) acc = constant <= 128
		? add(acc, k(constant)) : sub(acc, k(uint8_t(-constant)));
	return acc;
}

} // namespace

TEST_SUITE("normalize_arith: lone-term spelling") {

	TEST_CASE("constants fold modulo 2^n") {
		const tref x = bvvar("x");
		CHECK(same(norm(sub(add(x, k(3)), x)), k(3)));
		CHECK(same(norm(sub(add(x, k(3)), add(x, k(5)))), k(254)));
		CHECK(same(norm(sub(x, x)), k(0)));
	}

	TEST_CASE("a monomial is spelled with its coefficient first") {
		const tref x = bvvar("x");
		CHECK(same(norm(add(x, x)), mul(k(2), x)));
		CHECK(same(norm(mul(x, k(2))), mul(k(2), x)));
		CHECK(same(norm(mul(k(3), mul(x, k(5)))), mul(k(15), x)));
		// `1 ×` is omitted.
		CHECK(same(norm(sub(mul(k(2), x), x)), x));
	}

	TEST_CASE("added monomials, then subtracted ones, then the constant") {
		const auto [a, b] = ordered(bvvar("x"), bvvar("y"));
		// 3·b ⊞ 200·a ⊞ 7: 200 lies above 2^7, so `⊟ 56 × a` follows.
		const tref t = add(add(k(7), mul(a, k(200))), mul(b, k(3)));
		CHECK(same(norm(t), add(sub(mul(k(3), b), mul(k(56), a)), k(7))));
		// Content order decides between added monomials.
		CHECK(same(norm(add(b, a)), add(a, b)));
		CHECK(same(norm(sub(b, a)), sub(b, a)));
		CHECK(same(norm(sub(a, b)), sub(a, b)));
	}

	TEST_CASE("2^(n-1) is added, every value above subtracted") {
		const tref x = bvvar("x");
		CHECK(same(norm(add(k(128), x)), add(x, k(128))));
		CHECK(same(norm(add(k(129), x)), sub(x, k(127))));
		CHECK(same(norm(add(k(250), x)), sub(x, k(6))));
		CHECK(same(norm(mul(x, k(128))), mul(k(128), x)));
		CHECK(same(norm(mul(x, k(129))), sub(k(0), mul(k(127), x))));
	}

	TEST_CASE("with no monomial added the constant leads") {
		const tref x = bvvar("x");
		const tref minus_x = mul(x, k(255));
		CHECK(same(norm(minus_x), sub(k(0), x)));
		CHECK(same(norm(add(minus_x, k(5))), sub(k(5), x)));
		CHECK(same(norm(sub(minus_x, k(3))), sub(k(253), x)));
		const auto [a, b] = ordered(bvvar("y"), bvvar("z"));
		CHECK(same(norm(sub(sub(k(0), b), a)), sub(sub(k(0), a), b)));
	}

	TEST_CASE("-m - 1 of a single atom is written back as m'") {
		const tref x = bvvar("x");
		CHECK(same(norm(sub(mul(x, k(255)), k(1))), cmp(x)));
		CHECK(same(norm(cmp(x)), cmp(x)));
		// A monomial of two atoms is no single atom.
		const auto [a, b] = ordered(bvvar("y"), bvvar("z"));
		const tref ab = mul(a, b);
		CHECK(same(norm(sub(sub(k(0), ab), k(1))), sub(k(255), ab)));
	}
}

TEST_SUITE("normalize_arith: reading forms") {

	TEST_CASE("the complement bridge reads f' as -f - 1") {
		const tref x = bvvar("x");
		CHECK(same(norm(cmp(add(x, k(1)))), sub(k(254), x)));
		CHECK(same(norm(add(cmp(x), x)), k(255)));
		CHECK(same(norm(add(cmp(x), k(1))), sub(k(0), x)));
	}

	TEST_CASE("a shift by a constant is a product with 2^k") {
		const tref x = bvvar("x"), y = bvvar("y");
		CHECK(same(norm(shl(x, k(2))), mul(k(4), x)));
		CHECK(same(norm(shl(x, k(8))), k(0)));
		CHECK(same(norm(shl(add(x, k(1)), k(1))), add(mul(k(2), x), k(2))));
		// By a non-constant it is opaque, its arguments spelled.
		CHECK(same(norm(shl(x, y)), shl(x, y)));
		CHECK(same(norm(shl(add(x, x), y)), shl(mul(k(2), x), y)));
	}

	TEST_CASE("a constant factor distributes, a sum times a non-constant does not") {
		const tref x = bvvar("x"), y = bvvar("y");
		CHECK(same(norm(mul(k(2), add(x, k(1)))), add(mul(k(2), x), k(2))));
		const tref s = add(x, k(1));
		const auto [p, q] = ordered(s, y);
		CHECK(same(norm(mul(s, y)), mul(p, q)));
		CHECK(same(norm(mul(y, s)), mul(p, q)));
		CHECK(same(norm(mul(s, mul(k(3), y))), mul(mul(k(3), p), q)));
		// The sum keeps its content and is spelled first.
		CHECK(same(norm(mul(add(x, add(k(1), x)), y)),
			norm(mul(add(mul(k(2), x), k(1)), y))));
	}

	TEST_CASE("single monomials multiply into one monomial") {
		const auto [a, b] = ordered(bvvar("x"), bvvar("y"));
		CHECK(same(norm(mul(mul(k(2), b), mul(a, k(3)))),
			mul(mul(k(6), a), b)));
		CHECK(same(norm(mul(a, a)), mul(a, a)));
		// A coefficient vanishing modulo 2^n drops the monomial.
		CHECK(same(norm(add(mul(mul(k(16), a), mul(k(16), b)), k(1))), k(1)));
	}

	TEST_CASE("two spellings of one form give one node") {
		const auto [a, b] = ordered(bvvar("x"), bvvar("y"));
		CHECK(same(norm(add(a, b)), norm(add(b, a))));
		CHECK(same(norm(mul(a, b)), norm(mul(b, a))));
		CHECK(same(norm(sub(add(mul(k(3), a), mul(k(2), b)), a)),
			norm(add(mul(k(2), b), mul(k(2), a)))));
		CHECK(same(norm(cmp(a)), norm(sub(sub(k(0), a), k(1)))));
	}

	TEST_CASE("a long chain of + and - nested both ways is one sum") {
		std::vector<tref> v;
		for (const char* n : { "a", "b", "c", "d", "e", "f", "g" })
			v.push_back(bvvar(n));
		std::vector<uint8_t> c(v.size(), 0);
		uint8_t constant = 5;
		const tref repeated = sub(v[0], v[1]);
		tref acc = k(5);
		for (size_t i = 0; i < 40; ++i) {
			const bool minus = i % 3 == 2, right = i % 4 >= 2;
			std::vector<uint8_t> d(v.size(), 0);
			uint8_t dk = 0;
			tref s;
			if (i % 5 == 4) s = repeated, d[0] = 1, d[1] = 255;
			else if (i % 7 == 6) s = k(i), dk = uint8_t(i);
			else s = v[i % 6], d[i % 6] = 1;
			// Nested right, `s - acc` turns the sign of what is gathered.
			const bool turn = right && minus, negate_s = !right && minus;
			acc = right ? (minus ? sub(s, acc) : add(s, acc))
				: (minus ? sub(acc, s) : add(acc, s));
			if (turn) {
				for (uint8_t& x : c) x = uint8_t(-x);
				constant = uint8_t(-constant);
			}
			for (size_t j = 0; j < v.size(); ++j)
				c[j] = uint8_t(negate_s ? c[j] - d[j] : c[j] + d[j]);
			constant = uint8_t(negate_s ? constant - dk : constant + dk);
		}
		// One summand cancelling: `g` is added and subtracted.
		acc = sub(add(acc, v[6]), v[6]);
		CHECK(c[6] == 0);
		std::vector<std::pair<std::vector<tref>, uint8_t>> ms;
		for (size_t j = 0; j < v.size(); ++j) ms.push_back({ { v[j] }, c[j] });
		REQUIRE(std::ranges::count_if(c, [](uint8_t x) { return x != 0; }) >= 2);
		CHECK(same(norm(acc), spelled(ms, constant)));
	}

	TEST_CASE("a sum inside a chain and also used elsewhere is read in both") {
		const tref x = bvvar("x"), y = bvvar("y"), z = bvvar("z");
		const tref inner = sub(add(x, k(3)), y);
		const tref t = add(add(inner, x), mul(inner, z));
		const tref atom = norm(inner);
		const auto [p, q] = ordered(atom, z);
		CHECK(same(norm(t), spelled({ { { x }, 2 }, { { y }, 255 },
			{ { p, q }, 1 } }, 3)));
	}
}

TEST_SUITE("normalize_arith: atoms") {

	TEST_CASE("an opaque operator's arguments are spelled as lone terms") {
		const tref x = bvvar("x"), y = bvvar("y");
		CHECK(same(norm(build_bf_div<node_t>(add(x, x), y)),
			build_bf_div<node_t>(mul(k(2), x), y)));
		CHECK(same(norm(add(build_bf_mod<node_t>(x, add(y, y)), x)),
			norm(add(x, build_bf_mod<node_t>(x, mul(k(2), y))))));
	}

	TEST_CASE("a Boolean atom is keyed by the caller's simplifier") {
		const tref x = bvvar("x"), y = bvvar("y");
		const tref b = build_bf_and<node_t>(x, add(y, y));
		const tref keyed = build_bf_and<node_t>(x, mul(k(2), y));
		std::vector<tref> seen;
		const tref r = normalize_arith<node_t>(add(b, b), recorder{ &seen });
		REQUIRE(seen.size() == 1);
		CHECK(same(seen[0], keyed));
		CHECK(same(r, mul(k(2), keyed)));
		// What the simplifier answers is read back as a form.
		auto to_zero = [&keyed](tref t) {
			return same(t, keyed) ? k(0) : t; };
		CHECK(same(normalize_arith<node_t>(add(b, x), to_zero), x));
	}

	TEST_CASE("only a maximal Boolean term is keyed") {
		const tref x = bvvar("x"), y = bvvar("y"), z = bvvar("z");
		std::vector<tref> seen;
		const tref t = build_bf_or<node_t>(build_bf_and<node_t>(x, y), z);
		CHECK(same(normalize_arith<node_t>(t, recorder{ &seen }), t));
		REQUIRE(seen.size() == 1);
		CHECK(same(seen[0], t));
		seen.clear();
		const tref u = build_bf_or<node_t>(
			build_bf_and<node_t>(add(x, x), y), z);
		const tref spelled = build_bf_or<node_t>(
			build_bf_and<node_t>(mul(k(2), x), y), z);
		CHECK(same(normalize_arith<node_t>(u, recorder{ &seen }), spelled));
		REQUIRE(seen.size() == 1);
		CHECK(same(seen[0], spelled));
		// A Boolean term also met outside one is keyed there on its own.
		seen.clear();
		const tref b = build_bf_and<node_t>(x, y);
		normalize_arith<node_t>(add(build_bf_or<node_t>(b, z), b),
			recorder{ &seen });
		CHECK(seen.size() == 2);
	}

	TEST_CASE("a cast is an atom whose operand is spelled at its own width") {
		const tref z = bvvar("z", 16);
		const tref c = build_bf_cast<node_t>(add(z, z), bvt(8));
		const tref spelled = build_bf_cast<node_t>(mul(k(2, 16), z), bvt(8));
		CHECK(same(norm(c), spelled));
		CHECK(same(norm(add(c, c)), mul(k(2), spelled)));
	}

	TEST_CASE("width 1 goes to the Boolean simplifier whole") {
		const tref x = bvvar("x", 1), y = bvvar("y", 1);
		const tref t = add(x, y), b = build_bf_xor<node_t>(x, y);
		std::vector<tref> seen;
		CHECK(same(normalize_arith<node_t>(t, recorder{ &seen }), b));
		REQUIRE(seen.size() == 1);
		CHECK(same(seen[0], b));
		// Below a cast as well.
		seen.clear();
		const tref c = build_bf_cast<node_t>(t, bvt(8));
		normalize_arith<node_t>(add(c, bvvar("w")), recorder{ &seen });
		REQUIRE(seen.size() == 1);
		CHECK(same(seen[0], b));
	}

	TEST_CASE("width 1: + and - become ^, * becomes &") {
		const tref x = bvvar("x", 1), y = bvvar("y", 1), z = bvvar("z", 1);
		const tref xy = build_bf_xor<node_t>(x, y);
		CHECK(same(norm(add(x, y)), xy));
		CHECK(same(norm(sub(x, y)), xy));
		CHECK(same(norm(mul(x, y)), build_bf_and<node_t>(x, y)));
		CHECK(same(norm(mul(add(x, y), sub(z, x))), build_bf_and<node_t>(
			xy, build_bf_xor<node_t>(z, x))));
		// inside a cast in a wider term
		const tref w = bvvar("w");
		const tref c = norm(add(build_bf_cast<node_t>(mul(sub(x, y), z),
			bvt(8)), w));
		const auto [p, q] = ordered(build_bf_cast<node_t>(
			build_bf_and<node_t>(xy, z), bvt(8)), w);
		CHECK(same(c, add(p, q)));
	}

	TEST_CASE("width 1: every other operator stays") {
		const tref x = bvvar("x", 1), y = bvvar("y", 1), z = bvvar("z", 1);
		const tref d = build_bf_div<node_t>(add(x, y), z);
		CHECK(same(norm(d), build_bf_div<node_t>(
			build_bf_xor<node_t>(x, y), z)));
		CHECK(same(norm(shl(x, y)), shl(x, y)));
		// a cast's operand of another type is not entered
		const tref a = bvvar("a"), b = bvvar("b");
		const tref c = build_bf_cast<node_t>(add(a, b), bvt(1));
		CHECK(same(norm(add(c, x)), build_bf_xor<node_t>(c, x)));
	}
}

TEST_SUITE("normalize_arith: LATTICE PAIRS") {

	tref bmin(tref l, tref r) { return build_bf_min<node_t>(l, r); }
	tref bmax(tref l, tref r) { return build_bf_max<node_t>(l, r); }

	/// @p t spelled, and its spelling spelled again unchanged.
	tref norm2(tref t) {
		const tref s = norm(t);
		CHECK(same(norm(s), s));
		return s;
	}

	TEST_CASE("max(a, b) ⊟ min(a, b) is a ⊞ b ⊟ 2 × min(a, b)") {
		const tref a = bvvar("x"), b = bvvar("y");
		const tref mn = bmin(a, b);
		CHECK(same(norm2(sub(bmax(a, b), mn)),
			spelled({ { { a }, 1 }, { { b }, 1 }, { { mn }, 254 } }, 0)));
		// the operands swapped between max and min; the min stays as written
		CHECK(same(norm2(sub(bmax(b, a), mn)),
			spelled({ { { a }, 1 }, { { b }, 1 }, { { mn }, 254 } }, 0)));
		const tref nm = bmin(b, a);
		CHECK(same(norm2(sub(bmax(a, b), nm)),
			spelled({ { { a }, 1 }, { { b }, 1 }, { { nm }, 254 } }, 0)));
	}

	TEST_CASE("a coefficient k: k × max(a, b) becomes k × (a ⊞ b ⊟ min(a, b))") {
		const tref a = bvvar("x"), b = bvvar("y");
		const tref mn = bmin(a, b), mx = bmax(a, b);
		CHECK(same(norm2(add(mul(k(3), mx), mn)),
			spelled({ { { a }, 3 }, { { b }, 3 }, { { mn }, 254 } }, 0)));
		CHECK(same(norm2(sub(mn, mul(k(5), mx))),
			spelled({ { { a }, 251 }, { { b }, 251 }, { { mn }, 6 } }, 0)));
	}

	TEST_CASE("the pair under the complement bridge") {
		const tref a = bvvar("x"), b = bvvar("y");
		// max(a, b)′ ⊟ min(a, b) is −max − 1 − min, that is −a − b − 1
		CHECK(same(norm2(sub(cmp(bmax(a, b)), bmin(a, b))),
			spelled({ { { a }, 255 }, { { b }, 255 } }, 255)));
	}

	TEST_CASE("in a sum with other monomials") {
		const tref a = bvvar("x"), b = bvvar("y"), z = bvvar("z");
		CHECK(same(norm2(add(add(add(bmax(a, b), z), bmin(b, a)), k(4))),
			spelled({ { { a }, 1 }, { { b }, 1 }, { { z }, 1 } }, 4)));
		CHECK(same(norm2(sub(sub(z, bmax(a, b)), bmin(a, b))),
			spelled({ { { a }, 255 }, { { b }, 255 }, { { z }, 1 } }, 0)));
	}

	TEST_CASE("min(a, b) and min(b, a) both present: the first in content order pairs") {
		const tref a = bvvar("x"), b = bvvar("y");
		const auto [m1, m2] = ordered(bmin(a, b), bmin(b, a));
		CHECK(same(norm2(add(add(bmax(a, b), m2), m1)),
			spelled({ { { a }, 1 }, { { b }, 1 }, { { m2 }, 1 } }, 0)));
	}

	TEST_CASE("untouched: a lone max, a max under ×, one of the pair") {
		const tref a = bvvar("x"), b = bvvar("y"), z = bvvar("z");
		const tref mx = bmax(a, b), mn = bmin(a, b);
		CHECK(same(norm2(mx), mx));
		CHECK(same(norm2(add(mx, k(1))), add(mx, k(1))));
		const auto [p, q] = ordered(mx, z);
		CHECK(same(norm2(add(mul(mx, z), mn)),
			spelled({ { { p, q }, 1 }, { { mn }, 1 } }, 0)));
		const tref other = bmin(a, z);
		CHECK(same(norm2(sub(mx, other)),
			spelled({ { { mx }, 1 }, { { other }, 255 } }, 0)));
	}

	TEST_CASE("a lattice atom of another type under a cast") {
		const tref u = bvvar("u", 16), v = bvvar("v", 16);
		const tref cmx = build_bf_cast<node_t>(bmax(u, v), bvt(8)),
			cmn = build_bf_cast<node_t>(bmin(u, v), bvt(8));
		CHECK(same(norm2(sub(cmx, cmn)),
			spelled({ { { cmx }, 1 }, { { cmn }, 255 } }, 0)));
		// a pair under the cast is spelled at its own width
		const auto [p, q] = ordered(u, v);
		CHECK(same(norm2(build_bf_cast<node_t>(add(bmax(u, v), bmin(u, v)),
			bvt(8))), build_bf_cast<node_t>(add(p, q), bvt(8))));
	}

	TEST_CASE("width 2: −2 is 2") {
		const tref a = bvvar("x", 2), b = bvvar("y", 2);
		const tref mn = bmin(a, b);
		std::vector<tref> ms{ a, b, mn };
		std::ranges::sort(ms, subtree_less<node_t>{});
		auto mono = [&](tref m) { return m == mn ? mul(k(2, 2), m) : m; };
		tref expected = mono(ms[0]);
		for (size_t i = 1; i < ms.size(); ++i)
			expected = add(expected, mono(ms[i]));
		CHECK(same(norm2(sub(bmax(a, b), mn)), expected));
	}

	TEST_CASE("width 1 has no form") {
		const tref a = bvvar("x", 1), b = bvvar("y", 1);
		CHECK(same(norm(sub(bmax(a, b), bmin(a, b))),
			build_bf_xor<node_t>(bmax(a, b), bmin(a, b))));
	}

	TEST_CASE("one spelling, however the pair is grouped") {
		const tref a = bvvar("x"), b = bvvar("y"), z = bvvar("z");
		const tref mx = bmax(a, b), mn = bmin(a, b);
		const tref two = k(2);
		CHECK(same(norm2(sub(mul(two, add(mx, mn)), mul(two, mx))),
			mul(two, mn)));
		CHECK(same(norm2(sub(add(mul(two, mx), mul(two, mn)),
			mul(two, mx))), mul(two, mn)));
		// a lone term alone, and as an opaque argument beside a sibling
		// holding the pair, read before and after it
		const tref pair = add(mx, mn), u = sub(pair, mx);
		CHECK(same(norm2(u), mn));
		const auto [p, q] = ordered(a, b);
		const tref g = build_bf_div<node_t>(pair, z),
			gs = build_bf_div<node_t>(add(p, q), z);
		CHECK(same(norm2(build_bf_div<node_t>(u, g)),
			build_bf_div<node_t>(mn, gs)));
		CHECK(same(norm2(build_bf_div<node_t>(g, u)),
			build_bf_div<node_t>(gs, mn)));
		const auto [r, s] = ordered(gs, mn);
		CHECK(same(norm2(add(g, u)), add(r, s)));
		CHECK(same(norm2(add(u, g)), add(r, s)));
	}

	TEST_CASE("a nested pair takes a second round") {
		const tref b = bvvar("b"), c = bvvar("c"), d = bvvar("d");
		const tref inner = bmax(c, d);
		const tref t = add(add(bmax(inner, b), bmin(inner, b)), bmin(c, d));
		CHECK(same(norm2(t),
			spelled({ { { b }, 1 }, { { c }, 1 }, { { d }, 1 } }, 0)));
	}
}

TEST_SUITE("normalize_arith: widths above 64") {

	TEST_CASE("bv[65]") {
		const tref x = bvvar("x", 65);
		const modular_word three(65, 3);
		CHECK(same(norm(sub(sub(k(0, 65), x), k(3, 65))), sub(k(-three), x)));
		CHECK(same(norm(add(x, x)), mul(k(2, 65), x)));
		CHECK(same(norm(sub(sub(k(0, 65), x), k(1, 65))), cmp(x)));
		CHECK(same(norm(add(x, k(-three))), sub(x, k(3, 65))));
	}

	TEST_CASE("bv[128]") {
		const tref x = bvvar("x", 128);
		const modular_word half = modular_word(128, 1).shl(127);
		CHECK(same(norm(shl(x, k(127, 128))), mul(k(half), x)));
		CHECK(same(norm(shl(x, k(128, 128))), k(0, 128)));
		CHECK(same(norm(add(x, k(half))), add(x, k(half))));
		CHECK(same(norm(add(x, k(half + modular_word(128, 1)))),
			sub(x, k(half - modular_word(128, 1)))));
		CHECK(same(norm(mul(x, k(-modular_word(128, 1)))),
			sub(k(0, 128), x)));
	}
}

TEST_SUITE("normalize_arith_equation") {

	arith_equation spell(tref l, tref r) {
		return normalize_arith_equation<node_t>(l, r, keep);
	}

	TEST_CASE("a lone variable is pinned left, the other side spelled") {
		const tref o = bvvar("o"), i = bvvar("i");
		const arith_equation e = spell(add(k(1), add(i, i)), o);
		CHECK(!e.holds);
		CHECK(same(e.lhs, o));
		CHECK(same(e.rhs, add(mul(k(2), i), k(1))));
		const auto [a, b] = ordered(bvvar("a"), bvvar("b"));
		const arith_equation v = spell(b, a);
		CHECK(same(v.lhs, a));
		CHECK(same(v.rhs, b));
	}

	TEST_CASE("the form decides, or splits into two sides") {
		const auto [a, b] = ordered(bvvar("x"), bvvar("y"));
		CHECK(spell(mul(k(2), a), k(1)).holds == false);
		CHECK(spell(add(a, b), add(b, a)).holds == true);
		CHECK(spell(add(a, k(1)), a).holds == false);
		const arith_equation e = spell(sub(b, a), k(3));
		CHECK(!e.holds);
		CHECK(same(e.lhs, a));
		CHECK(same(e.rhs, sub(b, k(3))));
		const arith_equation z = spell(add(a, a), a);
		CHECK(same(z.lhs, a));
		CHECK(same(z.rhs, k(0)));
	}

	TEST_CASE("a lattice term against its own operand is an order literal") {
		const auto [a, b] = ordered(bvvar("x"), bvvar("y"));
		const tref mn = build_bf_min<node_t>(a, b);
		const tref mx = build_bf_max<node_t>(b, a);
		// `min(a, b) = a` is `¬(b < a)`
		const arith_equation e = spell(mn, a);
		CHECK(e.order);
		CHECK(!e.holds);
		CHECK(same(e.lhs, b));
		CHECK(same(e.rhs, a));
		// `max(b, a) = b` is `¬(b < a)`, read on `p` up to its sign
		const arith_equation f = spell(sub(k(0), mx), sub(k(0), b));
		CHECK(f.order);
		CHECK(same(f.lhs, b));
		CHECK(same(f.rhs, a));
		CHECK(!spell(mul(k(2), mn), mul(k(2), a)).order);
		const arith_equation g = spell(mn, b);
		CHECK(g.order);
		CHECK(same(g.lhs, a));
		CHECK(same(g.rhs, b));
	}

	TEST_CASE("a type of width 1 or none gets normalize_arith per side") {
		const tref x = bvvar("x", 1), y = bvvar("y", 1);
		std::vector<tref> seen;
		const arith_equation e = normalize_arith_equation<node_t>(
			add(x, y), x, recorder{ &seen });
		CHECK(!e.holds);
		CHECK(same(e.lhs, build_bf_xor<node_t>(x, y)));
		CHECK(same(e.rhs, x));
		CHECK(seen.size() == 2);
	}
}

TEST_SUITE("normalize_arith: memo") {

	TEST_CASE("the memo is asked for the whole term and its answer kept") {
		const tref x = bvvar("x");
		const tref t = add(x, x);
		size_t calls = 0;
		tref key = nullptr;
		auto passing = [&](tref k, const auto& compute) {
			++calls, key = k;
			return compute();
		};
		CHECK(same(normalize_arith<node_t>(t, keep, passing), mul(k(2), x)));
		CHECK(calls == 1);
		CHECK(same(key, t));
		auto canned = [&](tref, const auto&) { return x; };
		CHECK(same(normalize_arith<node_t>(t, keep, canned), x));
	}

	TEST_CASE("a term of no arithmetic type does not reach the memo") {
		size_t calls = 0;
		auto counting = [&](tref, const auto& compute) {
			++calls;
			return compute();
		};
		const tref s = tau::build_bf_variable("s", sbf_type_id<node_t>());
		normalize_arith<node_t>(s, keep, counting);
		CHECK(calls == 0);
	}
}

namespace {

arith_form form_of(tref t) { return normalize_arith_form<node_t>(t, keep); }

/// @p f is the bv[8] form of the monomials @p ms, each its atoms in content
/// order with a nonzero coefficient, plus @p constant.
bool form_is(const arith_form& f,
	std::vector<std::pair<std::vector<tref>, uint8_t>> ms, uint8_t constant)
{
	std::ranges::sort(ms, [](const auto& a, const auto& b) {
		return std::ranges::lexicographical_compare(a.first, b.first,
			subtree_less<node_t>{});
	});
	if (f.constant != modular_word(8, constant)
		|| f.terms.size() != ms.size()) return false;
	for (size_t i = 0; i < ms.size(); ++i)
		if (f.terms[i].c != modular_word(8, ms[i].second)
			|| !std::ranges::equal(f.terms[i].m, ms[i].first, same))
				return false;
	return true;
}

/// Two forms with the same monomials, coefficients and constant.
bool same_form(const arith_form& a, const arith_form& b) {
	return a.constant == b.constant && std::ranges::equal(a.terms, b.terms,
		[](const arith_summand& s, const arith_summand& t) {
			return s.c == t.c && std::ranges::equal(s.m, t.m, same); });
}

} // namespace

TEST_SUITE("normalize_arith_form") {

	TEST_CASE("the form of sums, products and constants") {
		const tref x = bvvar("x"), y = bvvar("y");
		CHECK(form_is(form_of(add(sub(x, y), k(3))),
			{ { { x }, 1 }, { { y }, 255 } }, 3));
		CHECK(form_is(form_of(add(mul(k(3), x), y)),
			{ { { x }, 3 }, { { y }, 1 } }, 0));
		CHECK(form_is(form_of(k(5)), {}, 5));
		CHECK(form_is(form_of(sub(x, x)), {}, 0));
		const auto [a, b] = ordered(x, y);
		CHECK(form_is(form_of(mul(y, mul(k(2), x))), { { { a, b }, 2 } }, 0));
	}

	TEST_CASE("the complement bridge: x' is -x - 1") {
		const tref x = bvvar("x");
		CHECK(form_is(form_of(cmp(x)), { { { x }, 255 } }, 255));
		CHECK(form_is(form_of(cmp(add(x, k(1)))), { { { x }, 255 } }, 254));
	}

	TEST_CASE("Boolean atoms in a sum, keyed by the simplifier") {
		const tref x = bvvar("x"), y = bvvar("y"), z = bvvar("z");
		const tref g = build_bf_and<node_t>(x, y);
		CHECK(form_is(form_of(add(add(g, z), g)),
			{ { { g }, 2 }, { { z }, 1 } }, 0));
		// The atom's arguments are spelled first.
		const tref h = build_bf_or<node_t>(x, add(y, y));
		const tref keyed = build_bf_or<node_t>(x, mul(k(2), y));
		CHECK(form_is(form_of(sub(h, k(1))), { { { keyed }, 1 } }, 255));
		CHECK(form_is(form_of(build_bf_div<node_t>(x, y)),
			{ { { build_bf_div<node_t>(x, y) }, 1 } }, 0));
	}

	TEST_CASE("the spelling reads back as the same form") {
		const tref x = bvvar("x"), y = bvvar("y"), z = bvvar("z");
		const tref g = build_bf_and<node_t>(x, y);
		for (tref t : { add(sub(x, y), k(3)), add(mul(k(3), x), y),
			cmp(x), sub(mul(x, k(255)), k(1)), add(add(g, z), g),
			sub(k(5), mul(k(200), z)), mul(add(x, k(1)), y),
			shl(add(x, y), k(3)) })
				CHECK(same_form(form_of(norm(t)), form_of(t)));
	}

	TEST_CASE("bv[128]") {
		const tref x = bvvar("x", 128);
		const arith_form f = form_of(sub(k(0, 128), x));
		REQUIRE(f.terms.size() == 1);
		CHECK(f.terms[0].c == -modular_word(128, 1));
		CHECK(f.constant.is_zero());
	}
}

#endif // TAU_PACK_HAS_BA_BV
