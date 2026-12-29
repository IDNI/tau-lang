// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include <random>

#include "test_init.h"
#include "backends/bdds/bdd_handle.h"
#include "boolean_algebras/sbf/sbf_ba.h"

TEST_SUITE("operator==") {

	TEST_CASE("hbdd == bool") {
		CHECK( get_one<Bool>() == true );
		CHECK( get_zero<Bool>() == false );
		CHECK( get_one<Bool>() != false );
		CHECK( get_zero<Bool>() != true );
	}

	// Equal contents must be one interned handle. A pair that breaks that
	// used to be caught by an assert on the private reference, which
	// compiled only in a debug build (and not at all in one without it); it
	// is a checked error now, reported at the next boundary, and the answer
	// stays the equality of the contents. Two handles made outside the
	// intern table, both of the default reference, are such a pair.
	TEST_CASE("two handles of one function that are not the interned one are reported") {
		using H = bdd_handle<Bool>;
		bdd_init<Bool>();
		(void) take_pending_report();
		hbdd<Bool> x = std::make_shared<H>(), y = std::make_shared<H>();
		CHECK( (x == y) );
		const report rep = take_pending_report();
		CHECK( !rep.nodes().empty() );
		(void) take_pending_report();
	}

	TEST_CASE("the interned handles of one function compare equal without a report") {
		bdd_init<Bool>();
		(void) take_pending_report();
		auto a = bdd_handle<Bool>::bit(true, 1), b = bdd_handle<Bool>::bit(true, 1),
			c = bdd_handle<Bool>::bit(true, 2);
		CHECK( (a == b) );
		CHECK( (a != c) );
		CHECK( take_pending_report().nodes().empty() );
	}
}

TEST_SUITE("operator&") {

	TEST_CASE("hbdd & hbdd") {
		CHECK( (get_one<Bool>() & get_one<Bool>()) == true );
		CHECK( (get_one<Bool>() & get_zero<Bool>()) == false );
		CHECK( (get_zero<Bool>() & get_one<Bool>()) == false );
		CHECK( (get_zero<Bool>() & get_zero<Bool>()) == false );
	}
}

TEST_SUITE("operator|") {

	TEST_CASE("hbdd | hbdd") {
		CHECK( (get_one<Bool>() | get_one<Bool>()) == true );
		CHECK( (get_one<Bool>() | get_zero<Bool>()) == true );
		CHECK( (get_zero<Bool>() | get_one<Bool>()) == true );
		CHECK( (get_zero<Bool>() | get_zero<Bool>()) == false );
	}
}

TEST_SUITE("operator^") {

	TEST_CASE("hbdd ^ hbdd") {
		CHECK( (get_one<Bool>() ^ get_one<Bool>()) == false );
		CHECK( (get_one<Bool>() ^ get_zero<Bool>()) == true );
		CHECK( (get_zero<Bool>() ^ get_one<Bool>()) == true );
		CHECK( (get_zero<Bool>() ^ get_zero<Bool>()) == false );
	}
}

TEST_SUITE("operator+") {

	TEST_CASE("hbdd + hbdd") {
		CHECK( (get_one<Bool>() + get_one<Bool>()) == false );
		CHECK( (get_one<Bool>() + get_zero<Bool>()) == true );
		CHECK( (get_zero<Bool>() + get_one<Bool>()) == true );
		CHECK( (get_zero<Bool>() + get_zero<Bool>()) == false );
	}
}

TEST_SUITE("operator~") {

	TEST_CASE("hbdd ~") {
		CHECK( (~get_one<Bool>()) == get_zero<Bool>() );
		CHECK( (~get_zero<Bool>()) == get_one<Bool>() );
	}
}

TEST_SUITE("Bool helpers") {
	TEST_CASE("zero/one/normalize/hash") {
		CHECK(Bool::zero().is_zero());
		CHECK(Bool::one().is_one());
		CHECK(normalize_bool(Bool(false)) == Bool(false));
		CHECK(normalize_bool(Bool(true)) == Bool(true));
		CHECK(std::hash<Bool>{}(Bool(false)) == 0);
		CHECK(std::hash<Bool>{}(Bool(true)) == 1);
	}
}

TEST_SUITE("BDD_Splitter") {
	TEST_CASE("DNF_clause_deletion1") {
		bdd_init<Bool>();
		auto a1 = bdd_handle<Bool>::bit(true, 1);
		auto a2 = bdd_handle<Bool>::bit(true, 2);
		auto a3 = bdd_handle<Bool>::bit(true, 3);

		auto d1 = a1 | a2 | a3;
		CHECK(sbf_splitter(d1, splitter_type::upper) == (a1 | a2));
	}

	TEST_CASE("DNF_clause_deletion2") {
		bdd_init<Bool>();
		auto a1 = bdd_handle<Bool>::bit(false, 1);
		auto a2 = bdd_handle<Bool>::bit(false, 2);
		auto a3 = bdd_handle<Bool>::bit(false, 3);

		auto d1 = a1 | a2 | a3;
		CHECK(sbf_splitter(d1, splitter_type::upper) == (a1 | a2));
	}

	TEST_CASE("single_DNF_clause") {
		bdd_init<Bool>();
		auto a1 = bdd_handle<Bool>::bit(true, 1);
		auto a2 = bdd_handle<Bool>::bit(true, 2);
		auto a3 = bdd_handle<Bool>::bit(true, 3);
		auto a4 = bdd_handle<Bool>::bit(true, 4);

		auto d1 = a1 & a2 & a3;
		CHECK(sbf_splitter(d1, splitter_type::upper) == (d1 & a4));
	}

	TEST_CASE("splitter strategies produce proper refinements") {
		bdd_init<Bool>();
		auto a1 = bdd_handle<Bool>::bit(true, 1);
		auto a2 = bdd_handle<Bool>::bit(true, 2);
		auto a3 = bdd_handle<Bool>::bit(true, 3);
		auto d1 = a1 | a2 | a3;
		auto lower = sbf_splitter(d1, splitter_type::lower);
		auto middle = sbf_splitter(d1, splitter_type::middle);
		auto upper = sbf_splitter(d1, splitter_type::upper);
		CHECK(lower != d1);
		CHECK(middle != d1);
		CHECK(upper == (a1 | a2));
		CHECK((lower & ~d1) == false);
		CHECK((middle & ~d1) == false);
		CHECK((upper & ~d1) == false);
	}

	TEST_CASE("bad splitter adds a fresh clause on unsplittable input") {
		bdd_init<Bool>();
		auto a1 = bdd_handle<Bool>::bit(true, 1);
		auto a2 = bdd_handle<Bool>::bit(true, 2);
		auto bad = sbf_splitter(a1 & a2, splitter_type::bad);
		CHECK(bad != (a1 & a2));
		CHECK((bad & ~(a1 & a2)) == false);
		CHECK(((a1 & a2) & ~bad) != false);
	}
}

namespace {

using hb = bdd_handle<Bool>;

// f with the constants of the partial assignment m substituted
hbdd<Bool> under(const hbdd<Bool>& f, const std::map<int_t, Bool>& m) {
	std::map<int_t, hbdd<Bool>> c;
	for (const auto& [v, b] : m) c.emplace(v, b == true ? hb::htrue : hb::hfalse);
	return f->compose(c);
}

// The function over variables 1..3 whose truth table is the bits of t
hbdd<Bool> from_truth_table(unsigned t) {
	hbdd<Bool> f = hb::hfalse;
	for (unsigned row = 0; row < 8; ++row) {
		if (((t >> row) & 1u) == 0) continue;
		hbdd<Bool> c = hb::htrue;
		for (uint_t v = 1; v <= 3; ++v)
			c = c & hb::bit(((row >> (v - 1)) & 1u) != 0, v);
		f = f | c;
	}
	return f;
}

} // namespace

TEST_SUITE("get_one_zero") {
	TEST_CASE("a node whose low child is one is left by its high branch") {
		bdd_init<Bool>();
		// v1 ? v2 : 1
		auto f = (hb::bit(true, 1) & hb::bit(true, 2)) | hb::bit(false, 1);
		auto z = f->get_one_zero();
		REQUIRE(z.has_value());
		CHECK(under(f, z.value()) == false);
	}

	TEST_CASE("every function over three variables but one has a zero witness") {
		bdd_init<Bool>();
		for (unsigned t = 0; t < 255; ++t) {
			CAPTURE(t);
			auto f = from_truth_table(t);
			auto z = f->get_one_zero();
			REQUIRE(z.has_value());
			CHECK(under(f, z.value()) == false);
		}
		CHECK_FALSE(from_truth_table(255)->get_one_zero().has_value());
	}

	TEST_CASE("lgrs parametrizes only zeros") {
		bdd_init<Bool>();
		for (unsigned t = 0; t < 255; ++t) {
			CAPTURE(t);
			auto f = from_truth_table(t);
			auto s = f->lgrs();
			REQUIRE(s.has_value());
			CHECK(f->compose(s.value()) == false);
		}
	}
}

TEST_SUITE("get_vars") {
	// x2 x3 | x2' x3 x4 has two x3 nodes, and only the second has x4 below it.
	TEST_CASE("the variables below every node of a variable are collected") {
		bdd_init<Bool>();
		auto f = (hb::bit(true, 2) & hb::bit(true, 3))
			| (hb::bit(false, 2) & hb::bit(true, 3) & hb::bit(true, 4));
		CHECK(f->get_vars() == std::set<int_t>{ 2, 3, 4 });
	}

	TEST_CASE("every function over three variables gives the variables it depends on") {
		bdd_init<Bool>();
		for (unsigned t = 0; t < 256; ++t) {
			CAPTURE(t);
			auto f = from_truth_table(t);
			std::set<int_t> depends;
			for (int_t v = 1; v <= 3; ++v)
				if (under(f, { { v, false } }) != under(f, { { v, true } }))
					depends.insert(v);
			CHECK(f->get_vars() == depends);
		}
	}
}

TEST_SUITE("Bool engine members") {
	TEST_CASE("eliminations and evaluation over the two leaves") {
		bdd_init<Bool>();
		auto a = hb::bit(true, 1), b = hb::bit(true, 2);
		auto f = a & ~b;
		CHECK(hb::htrue->get_uelim() == true);
		CHECK(hb::hfalse->get_uelim() == false);
		CHECK(f->get_uelim() == false);
		CHECK(hb::htrue->get_eelim() == true);
		CHECK(hb::hfalse->get_eelim() == false);
		CHECK(f->get_eelim() == true);
		CHECK((a | ~a)->get_uelim() == true);
		for (unsigned row = 0; row < 4; ++row) {
			std::map<int_t, Bool> m{ { 1, Bool((row & 1u) != 0) },
				{ 2, Bool((row & 2u) != 0) } };
			CHECK(f->eval(m) == (row == 1));
		}
	}

	TEST_CASE("evaluation under an assignment that lacks a variable throws") {
		bdd_init<Bool>();
		auto f = hb::bit(true, 1) & hb::bit(true, 2);
		std::map<int_t, Bool> m{ { 1, Bool(true) } };
		CHECK_THROWS_AS(f->eval(m), std::out_of_range);
	}

	TEST_CASE("substitution and conditioning agree with composition") {
		bdd_init<Bool>();
		for (unsigned t = 0; t < 256; t += 7) {
			CAPTURE(t);
			auto f = from_truth_table(t);
			auto g = from_truth_table(255 - 3 * t % 256);
			for (size_t v = 1; v <= 3; ++v) {
				CAPTURE(v);
				const int_t iv = static_cast<int_t>(v);
				CHECK(f->subst(v, g) == f->compose({ { iv, g } }));
				CHECK(f->sub0(v) == under(f, { { iv, false } }));
				CHECK(f->sub1(v) == under(f, { { iv, true } }));
				CHECK(f->condition(v, g)
					== (f->compose({ { iv, under(g, { { iv, false } }) } })
					| f->compose({ { iv, ~under(g, { { iv, true } }) } })));
			}
		}
	}

	// The parity of 40 variables has 79 nodes and 2^40 paths: a walk that
	// followed every path to its last variable would not end.
	TEST_CASE("the walks of a 40-variable parity visit each node once") {
		bdd_init<Bool>();
		auto parity = [](uint_t from, uint_t to) {
			hbdd<Bool> f = hb::hfalse;
			for (uint_t v = from; v <= to; ++v) f = f ^ hb::bit(true, v);
			return f;
		};
		const auto p = parity(1, 40);
		const auto rest = parity(1, 39);
		const auto x41 = hb::bit(true, 41);
		CHECK(p->sub0(40) == rest);
		CHECK(p->sub1(40) == ~rest);
		CHECK(p->compose({ { 40, x41 } }) == (rest ^ x41));
		CHECK(p->subst(40, x41) == (rest ^ x41));
		CHECK(p->condition(40, x41) == hb::htrue);
		for (auto st : { splitter_type::lower, splitter_type::middle,
			splitter_type::upper, splitter_type::bad })
		{
			CAPTURE(static_cast<int>(st));
			const auto s = p->splitter(st);
			CHECK(s != hb::hfalse);
			CHECK(s != p);
			CHECK((s & ~p) == hb::hfalse);
		}
	}
}

// A failing check prints both of its operands. The comparison takes the right
// one by reference: one that took a temporary by value would move it away
// first, and the check would print what the move left, a null hbdd.
TEST_SUITE("checks over hbdd") {

	struct move_counter {
		static inline int moves = 0;
		move_counter() = default;
		move_counter(const move_counter&) = default;
		move_counter(move_counter&&) noexcept { ++moves; }
		bool operator==(const move_counter&) const { return true; }
	};

	TEST_CASE("a check does not move the right operand it prints") {
		const move_counter left;
		move_counter::moves = 0;
		CHECK(left == move_counter{});
		CHECK(move_counter::moves == 0);
	}

	TEST_CASE("a failing check on a temporary hbdd reports"
		* doctest::should_fail())
	{
		bdd_init<Bool>();
		const auto x1 = hb::bit(true, 1);
		CHECK(x1 == (x1 & hb::bit(true, 2)));
	}

	TEST_CASE("a null hbdd prints as null") {
		std::ostringstream os;
		os << hbdd<Bool>{};
		CHECK(os.str() == "null");
	}
}

TEST_SUITE("the hash of a function by its names") {

	using H = bdd_handle<Bool>;
	using F = H::name_hash_field;

	hbdd<Bool> named(const char* n) {
		return H::bit(true, static_cast<uint_t>(var_dict(n)));
	}

	TEST_CASE("the field arithmetic is arithmetic modulo 2^61 - 1") {
		CHECK( F::reduce(F::p) == 0 );
		CHECK( F::reduce(~uint64_t{0}) == 7 );
		CHECK( F::sub(0, 1) == F::p - 1 );
		CHECK( F::mul(F::p - 1, F::p - 1) == 1 );
		CHECK( F::mul(uint64_t{1} << 60, 2) == 1 );
		// against multiplication by doubling and adding, modulo p
		auto slow = [](uint64_t a, uint64_t b) {
			uint64_t r = 0;
			for (; b; b >>= 1, a = F::add(a, a))
				if (b & 1) r = F::add(r, a);
			return r;
		};
		uint64_t x = 0x1234567890abcdefULL % F::p,
			y = 0x0fedcba987654321ULL % F::p;
		for (int i = 0; i < 1000; ++i) {
			CHECK( F::mul(x, y) == slow(x, y) );
			x = (x * 6364136223846793005ULL + 1442695040888963407ULL) % F::p;
			y = (y ^ (x << 7)) % F::p;
		}
	}

	TEST_CASE("the hash is the multilinear polynomial at the points of the names") {
		const auto p = named("hash-by-names-p"), q = named("hash-by-names-q"),
			r = named("hash-by-names-r");
		const uint64_t xp = H::name_point("hash-by-names-p"),
			xq = H::name_point("hash-by-names-q"),
			xr = H::name_point("hash-by-names-r");
		CHECK( H::htrue->hash() == 1 );
		CHECK( H::hfalse->hash() == 0 );
		CHECK( p->hash() == xp );
		// p q' : x_p (1 - x_q)
		CHECK( (p & ~q)->hash() == F::mul(xp, F::sub(1, xq)) );
		// a complement is 1 minus the function
		const auto f = (p & q) | (~p & r);
		CHECK( (~f)->hash() == F::sub(1, f->hash()) );
		// p q | p' r : x_p x_q + (1 - x_p) x_r
		CHECK( f->hash() == F::add(F::mul(xp, xq),
			F::mul(F::sub(1, xp), xr)) );
	}

	TEST_CASE("functions that differ hash apart, equal ones alike") {
		const auto p = named("hash-by-names-p"), q = named("hash-by-names-q");
		CHECK( (p & q)->hash() != (p | q)->hash() );
		CHECK( (p ^ q)->hash() != (p & ~q)->hash() );
		CHECK( ((p & q) | (p & ~q))->hash() == p->hash() );
	}

	TEST_CASE("two functions whose hashes meet are ordered by their names") {
		// the points of these two names meet; the first name is created
		// first, so its variable has the smaller number
		const auto a = named("x1797752304051701911"),
			b = named("x923986317444864846");
		REQUIRE( a->hash() == b->hash() );
		// split on x1797752304051701911, the first name: a is 1 there
		// std::is_gt and the like: the MSVC library refuses to compare an
		// ordering with 0 inside a doctest expression
		CHECK( std::is_gt(a <=> b) );
		CHECK( std::is_lt(b <=> a) );
		CHECK( std::is_eq(a <=> a) );
		// the hash still comes first
		const auto c = named("hash-by-names-p");
		CHECK( std::is_lt(a <=> c) == (a->hash() < c->hash()) );
	}

	TEST_CASE("a function built on a hashed one is hashed in its new nodes") {
		// names met first come first in the engine's order
		std::vector<std::string> z;
		for (int i = 0; i < 20; ++i)
			z.push_back("hash-cost-z" + std::to_string(i)), named(z.back().c_str());
		// x_i == y_i over 10 pairs, met in turn: 31 nodes
		hbdd<Bool> big = H::htrue;
		for (int i = 0; i < 10; ++i) {
			const auto x = named(("hash-cost-x" + std::to_string(i)).c_str()),
				y = named(("hash-cost-y" + std::to_string(i)).c_str());
			big = big & ((x & y) | (~x & ~y));
		}
		const uint64_t hb = big->hash();
		for (const auto& n : z) {
			CAPTURE(n);
			// one new node above big
			const auto d = named(n.c_str()) & big;
			const size_t before = H::name_polynomial_nodes;
			CHECK( d->hash() == F::mul(H::name_point(n), hb) );
			CHECK( H::name_polynomial_nodes - before == 1 );
		}
	}
}

TEST_CASE("a diagram of 200000 variables needs no native frame per variable") {
	// A private universe, so no earlier memo can shorten a descent.
	constexpr auto o = bdd_options<NODE_CAP>::create(40, 19);
	using engine = bdd<Bool, o>;
	bdd_init<Bool, o>();
	constexpr uint_t n = 200000;
	const auto zero = engine::F, one = engine::T;
	auto chain = one;
	for (uint_t v = n; v; --v) chain = engine::add(v, chain, zero);
	const auto last = engine::add(n + 1, one, zero);
	SUBCASE("set quantification reaches the last variable") {
		// Setting any conjunct false refutes the universal. Setting the
		// last one true leaves precisely the preceding conjuncts.
		auto prefix = one;
		for (uint_t v = n - 1; v; --v) prefix = engine::add(v, prefix, zero);
		CHECK((engine::quantify(chain, { n }, true) == zero));
		CHECK((engine::quantify(chain, { n }, false) == prefix));
	}
	SUBCASE("the relational product quantifies a later variable") {
		// The witness for the additional conjunct is true.
		CHECK((engine::and_exists(chain, last, { n + 1 }) == chain));
	}
	SUBCASE("the n-ary conjunction factors a deep common suffix") {
		// x1 implies x2. Both branches require x3 through x(n+2).
		const auto gate = engine::add(1, engine::add(2, one, zero), one);
		const auto rest = engine::get(engine::get(chain).h).h;
		const auto tail = engine::add(n + 2, one, zero);
		auto suffix = engine::add(n + 1, tail, zero);
		for (uint_t v = n; v > 2; --v) suffix = engine::add(v, suffix, zero);
		const auto expected = engine::add(1, engine::add(2, suffix, zero), suffix);
		const auto result = engine::bdd_and_many({ gate, rest, last, tail });
		REQUIRE(result == expected);
		// The first satisfying path takes every high branch. A stopped
		// visitor leaves that path in the caller's accumulator.
		std::vector<int_t> path;
		size_t calls = 0;
		CHECK(!engine::dnf(result, path, [&](const auto&) { ++calls; return false; }));
		CHECK(calls == 1);
		REQUIRE(path.size() == n + 2);
		CHECK(path.front() == 1);
		CHECK(path.back() == static_cast<int_t>(n + 2));
	}
	bdd_reset<Bool, o>();
}

TEST_SUITE("and_many") {
	TEST_CASE("and_many of shifted copies of one node equals the binary fold") {
		// The slices x_i = y_i are shifted copies of one node, so their
		// cofactors share an id and differ in shift or input inverter alone.
		bdd_init<Bool>();
		std::vector<hbdd<Bool>> eqs;
		for (uint_t i = 0; i < 8; ++i) {
			// bit() takes new variables in sequence.
			const hbdd<Bool> x = bdd_handle<Bool>::bit(true, 2 * i + 1);
			const hbdd<Bool> y = bdd_handle<Bool>::bit(true, 2 * i + 2);
			eqs.push_back(~(x ^ y));
		}
		// and_many runs after the fold's first step, with that pair of
		// slices already in and_memo.
		hbdd<Bool> fold = eqs[0] & eqs[1];
		const hbdd<Bool> many = bdd_handle<Bool>::and_many(eqs);
		for (size_t i = 2; i < eqs.size(); ++i) fold = fold & eqs[i];
		CHECK((many == fold));
	}
}

TEST_SUITE("quantify") {
	TEST_CASE("one pass over a set equals one variable at a time") {
		using engine = bdd<Bool>;
		using handle = bdd_handle<Bool>;
		bdd_init<Bool>();
		const uint_t vars = 24, stride = 3;
		auto var = [](uint_t v) {
			return handle::get(engine::add(v, engine::T, engine::F));
		};
		// A random function over offset + 1 .. offset + 16; the same g at
		// two offsets gives two shifted copies of one skeleton.
		std::function<hbdd<Bool>(std::mt19937&, uint_t, int)> random_bdd =
			[&](std::mt19937& g, uint_t offset, int depth) {
			if (depth == 0) {
				const hbdd<Bool> l = var(offset + 1 + g() % 16);
				return g() % 2 ? l : ~l;
			}
			const hbdd<Bool> a = random_bdd(g, offset, depth - 1);
			const hbdd<Bool> b = random_bdd(g, offset, depth - 1);
			switch (g() % 3) {
				case 0: return a & b;
				case 1: return a | b;
				default: return a ^ b;
			}
		};
		std::mt19937 rng(20261009);
		for (int trial = 0; trial < 300; ++trial) {
			std::mt19937 g(rng()), g2 = g;
			const hbdd<Bool> f = random_bdd(g, 0, 4);
			const hbdd<Bool> x = trial % 3 == 0 ? f
				: trial % 3 == 1 ? f ^ random_bdd(g2, 1 + rng() % 8, 4)
				: f & ~random_bdd(g2, 1 + rng() % 8, 4);
			// Odd trials take the sweep's slice-major layout: one rank's
			// bits, `stride` apart; even ones a random set, unsorted and
			// reaching past the function's variables.
			std::vector<uint_t> vs;
			if (trial % 2) for (uint_t v = 1 + rng() % stride; v <= vars;
				v += stride) vs.push_back(v);
			else for (uint_t v = vars + 4; v >= 1; --v)
				if (rng() % 3 == 0) vs.push_back(v);
			for (const bool universal : { false, true }) {
				hbdd<Bool> one_by_one = x;
				for (const uint_t v : vs) one_by_one = universal
					? one_by_one->all(static_cast<int_t>(v))
					: one_by_one->ex(static_cast<int_t>(v));
				CHECK((x->quantify(vs, universal) == one_by_one));
			}
		}
	}
}

namespace {

/// `x ^ y` and `x + y` against `(y & ~x) | (x & ~y)` under the options @p o:
/// random functions, their complements, the constants, and shifted copies of
/// one skeleton, which share a cache entry under variable shifters.
template <auto o>
void check_xor() {
	using engine = bdd<Bool, o>;
	using handle = bdd_handle<Bool, o>;
	using h = hbdd<Bool, o>;
	bdd_init<Bool, o>();
	auto var = [](uint_t v) {
		return handle::get(engine::add(v, engine::T, engine::F));
	};
	// Over offset + 1 .. offset + 8, of & | ~ alone.
	std::function<h(std::mt19937&, uint_t, int)> random_bdd =
		[&](std::mt19937& g, uint_t offset, int depth) -> h {
		if (depth == 0) {
			const h l = var(offset + 1 + g() % 8);
			return g() % 2 ? l : ~l;
		}
		const h a = random_bdd(g, offset, depth - 1);
		const h b = random_bdd(g, offset, depth - 1);
		return g() % 2 ? a & b : a | b;
	};
	const h T = handle::htrue, F = handle::hfalse;
	std::mt19937 rng(20261014);
	for (int trial = 0; trial < 100; ++trial) {
		CAPTURE(trial);
		std::mt19937 g(rng()), g2 = g;
		const h x = random_bdd(g, 0, 3);
		const h y = trial % 2 ? random_bdd(g, rng() % 4, 3)
			: random_bdd(g2, 1 + rng() % 8, 3);
		for (const h& a : { x, ~x, T, F })
			for (const h& b : { y, ~y, x, ~x, T, F }) {
				const h expected = (b & ~a) | (a & ~b);
				CHECK((a ^ b) == expected);
				CHECK((a + b) == expected);
			}
		std::map<int_t, Bool> m;
		for (int_t v = 1; v <= 17; ++v) m.emplace(v, Bool(rng() % 2 == 1));
		CHECK((x ^ y)->eval(m)
			== ((x->eval(m) == true) != (y->eval(m) == true)));
	}
}

} // namespace

TEST_SUITE("exclusive or") {
	TEST_CASE("the engine's exclusive or is the symmetric difference under "
		"every option set") {
		check_xor<bdd_options<>::create()>();
		check_xor<bdd_options<NODE_CAP>::create()>();
		check_xor<bdd_options<NODE_CAP>::create(40, 22)>();
	}

	TEST_CASE("a raised flag stores no exclusive or") {
		constexpr auto o = bdd_options<NODE_CAP>::create(40, 22);
		using engine = bdd<Bool, o>;
		using handle = bdd_handle<Bool, o>;
		bdd_init<Bool, o>();
		auto var = [](uint_t v) {
			return handle::get(engine::add(v, engine::T, engine::F));
		};
		bool* const flags[] = { &bdd_node_table_exhausted,
			&engine::node_cap_reached };
		for (uint_t i = 0; i < 2; ++i) {
			// Spans no other case reaches, one per flag: with shifters a
			// pair's key holds its spans alone, so neither is memoised.
			const uint_t v = 101 + 50 * i, d = 20 + i;
			const hbdd<Bool, o> x = var(v) & var(v + 2 * d);
			const hbdd<Bool, o> y = var(v + d) | var(v + 3 * d);
			const size_t entries = engine::xor_memo.size();
			*flags[i] = true;
			(void) (x ^ y);
			*flags[i] = false;
			CHECK(engine::xor_memo.size() == entries);
			CHECK((x ^ y) == ((y & ~x) | (x & ~y)));
			CHECK(engine::xor_memo.size() > entries);
		}
	}
}

namespace {

/// `a->and_exists(b, vs)` against `a & b` with the variables of `vs`
/// quantified one at a time, under the options @p o: random functions,
/// their complements, the constants, equal and complementary operands, and
/// shifted copies of one skeleton; sets empty, full, and random, unsorted
/// and reaching past the functions' variables.
template <auto o>
void check_and_exists() {
	using engine = bdd<Bool, o>;
	using handle = bdd_handle<Bool, o>;
	using h = hbdd<Bool, o>;
	bdd_init<Bool, o>();
	auto var = [](uint_t v) {
		return handle::get(engine::add(v, engine::T, engine::F));
	};
	// Over offset + 1 .. offset + 8.
	std::function<h(std::mt19937&, uint_t, int)> random_bdd =
		[&](std::mt19937& g, uint_t offset, int depth) -> h {
		if (depth == 0) {
			const h l = var(offset + 1 + g() % 8);
			return g() % 2 ? l : ~l;
		}
		const h a = random_bdd(g, offset, depth - 1);
		const h b = random_bdd(g, offset, depth - 1);
		switch (g() % 3) {
			case 0: return a & b;
			case 1: return a | b;
			default: return a ^ b;
		}
	};
	const h T = handle::htrue, F = handle::hfalse;
	std::mt19937 rng(20261015);
	for (int trial = 0; trial < 40; ++trial) {
		CAPTURE(trial);
		std::mt19937 g(rng()), g2 = g;
		const h x = random_bdd(g, 0, 3);
		const h y = trial % 2 ? random_bdd(g, rng() % 4, 3)
			: random_bdd(g2, 1 + rng() % 8, 3);
		std::vector<std::vector<uint_t>> sets(3);
		for (uint_t v = 1; v <= 18; ++v) sets[1].push_back(v);
		for (uint_t v = 20; v >= 1; --v)
			if (rng() % 3 == 0) sets[2].push_back(v);
		for (const h& a : { x, ~x, T, F })
			for (const h& b : { y, ~y, x, ~x, T, F })
				for (const std::vector<uint_t>& vs : sets) {
					h expected = a & b;
					for (const uint_t v : vs) expected =
						expected->ex(static_cast<int_t>(v));
					CHECK((a->and_exists(b, vs) == expected));
				}
	}
}

} // namespace

TEST_SUITE("and_exists") {
	TEST_CASE("the relational product is the conjunction quantified, under "
		"every option set") {
		check_and_exists<bdd_options<>::create()>();
		check_and_exists<bdd_options<NODE_CAP>::create()>();
		check_and_exists<bdd_options<NODE_CAP>::create(40, 22)>();
	}

	TEST_CASE("a raised flag stores no relational product") {
		constexpr auto o = bdd_options<NODE_CAP>::create(40, 22);
		using engine = bdd<Bool, o>;
		using handle = bdd_handle<Bool, o>;
		bdd_init<Bool, o>();
		auto var = [](uint_t v) {
			return handle::get(engine::add(v, engine::T, engine::F));
		};
		bool* const flags[] = { &bdd_node_table_exhausted,
			&engine::node_cap_reached };
		for (uint_t i = 0; i < 2; ++i) {
			// Variables no other case reaches, one span per flag.
			const uint_t v = 301 + 50 * i, d = 20 + i;
			const hbdd<Bool, o> x = var(v) & var(v + 2 * d);
			const hbdd<Bool, o> y = var(v + d) | var(v + 3 * d);
			const std::vector<uint_t> vs{ v + d, v + 2 * d };
			const size_t entries = engine::and_ex_memo.size();
			*flags[i] = true;
			CHECK((x->and_exists(y, vs) == handle::hfalse));
			*flags[i] = false;
			CHECK(engine::and_ex_memo.size() == entries);
			CHECK((x->and_exists(y, vs) == var(v)));
			CHECK(engine::and_ex_memo.size() > entries);
		}
	}
}

TEST_SUITE("support") {
	TEST_CASE("the support holds every variable a function depends on") {
		using engine = bdd<Bool>;
		using handle = bdd_handle<Bool>;
		bdd_init<Bool>();
		auto var = [](uint_t v) {
			return handle::get(engine::add(v, engine::T, engine::F));
		};
		// Two nodes of variable 2 lead to 3 and to 4.
		const hbdd<Bool> f = (var(1) & var(2) & var(3))
			| (~var(1) & var(2) & var(4));
		CHECK(f->get_vars() == std::set<int_t>{ 1, 2, 3, 4 });
		CHECK(handle::htrue->get_vars().empty());
		std::mt19937 rng(20261016);
		for (int trial = 0; trial < 200; ++trial) {
			hbdd<Bool> g = rng() % 2 ? handle::htrue : handle::hfalse;
			for (int k = 0; k < 6; ++k) {
				const hbdd<Bool> l = var(1 + rng() % 12)
					& (rng() % 2 ? var(1 + rng() % 12) : ~var(1 + rng() % 12));
				g = rng() % 2 ? g | l : g ^ l;
			}
			const std::set<int_t> s = g->get_vars();
			for (uint_t v = 1; v <= 12; ++v)
				CHECK(s.contains(static_cast<int_t>(v))
					== !(g->ex(static_cast<int_t>(v))
						== g->all(static_cast<int_t>(v))));
		}
	}
}

/// 40000 distinct skeletons, past the unique table's first size, each made
/// twice under the options @p o: one entry each, and none added by the second
/// round.
template <auto o>
void check_unique_growth() {
	using engine = bdd<Bool, o>;
	bdd_init<Bool, o>();
	auto var = [](uint_t v) { return engine::add(v, engine::T, engine::F); };
	// x1·x(1+a)·x(1+a+b): one top skeleton per gap pair.
	auto f = [&var](uint_t a, uint_t b) {
		return engine::bdd_and(var(1), engine::bdd_and(var(1 + a),
			var(1 + a + b)));
	};
	const size_t before = engine::V.size();
	std::vector<typename engine::bdd_ref> first;
	for (uint_t a = 1; a <= 200; ++a)
		for (uint_t b = 1; b <= 200; ++b) first.push_back(f(a, b));
	const size_t grown = engine::V.size();
	CHECK(grown - before >= 40000);
	size_t i = 0;
	for (uint_t a = 1; a <= 200; ++a)
		for (uint_t b = 1; b <= 200; ++b) CHECK((f(a, b) == first[i++]));
	CHECK(engine::V.size() == grown);
	CHECK(engine::Mn.size() == engine::V.size());
}

/// Every key of a table over `uint64_t` entries with @p index_bits index
/// bits is found at its index after the table has grown, and an absent key
/// is not.
template <unsigned index_bits>
void check_unique_table_width() {
	std::vector<uint64_t> entries;
	bdd_unique_table<uint64_t, std::vector<uint64_t>, index_bits> t{ entries };
	constexpr size_t n = 70000;
	for (size_t i = 0; i < n; ++i) {
		const uint64_t key = 7 * i + 3;
		CHECK(t.find(key) == t.npos);
		entries.push_back(key);
		t.emplace(key, i);
	}
	CHECK(t.size() == n);
	for (size_t i = 0; i < n; ++i) CHECK(t.find(7 * i + 3) == i);
	CHECK(t.find(7 * n + 3) == t.npos);
}

TEST_SUITE("engine tables") {
	TEST_CASE("the unique table keeps every node one entry across its growth") {
		check_unique_growth<bdd_options<>::create()>();
	}

	TEST_CASE("the unique table keeps every node one entry at an id width "
		"of 50 bits") {
		check_unique_growth<bdd_options<>::create(50, 12)>();
	}

	TEST_CASE("the unique table finds every entry at each index width") {
		check_unique_table_width<41>();
		check_unique_table_width<63>();
		check_unique_table_width<64>();
	}

	TEST_CASE("a computed table answers a key it holds, and nothing else") {
		// At most 16 slots, so most of the 64 keys are replaced.
		bdd_cache<uint_t, uint_t, 4> c;
		for (uint_t k = 0; k < 64; ++k) c.emplace(k, 2 * k);
		CHECK(c.size() <= 16);
		size_t held = 0;
		for (uint_t k = 0; k < 64; ++k)
			if (const auto it = c.find(k); it != c.end()) {
				CHECK(it->second == 2 * k);
				++held;
			}
		CHECK(held == c.size());
		CHECK(c.find(64) == c.end());
	}

	TEST_CASE("a computed table grows up to its limit and no further") {
		// The first table has 2^12 slots; the limits leave it or double it.
		bdd_cache<uint_t, uint_t, 12> small;
		bdd_cache<uint_t, uint_t, 14> large;
		for (uint_t k = 0; k < 20000; ++k)
			small.emplace(k, 2 * k), large.emplace(k, 2 * k);
		CHECK(small.size() <= (size_t{ 1 } << 12));
		CHECK(large.size() > (size_t{ 1 } << 12));
		CHECK(large.size() <= (size_t{ 1 } << 14));
		size_t held = 0;
		for (uint_t k = 0; k < 20000; ++k)
			if (const auto it = large.find(k); it != large.end()) {
				CHECK(it->second == 2 * k);
				++held;
			}
		CHECK(held == large.size());
	}

	TEST_CASE("a computed table keeps its entries when it is moved") {
		bdd_cache<uint_t, uint_t, 14> a;
		for (uint_t k = 0; k < 100; ++k) a.emplace(k, 2 * k);
		bdd_cache<uint_t, uint_t, 14> b = std::move(a);
		CHECK(b.size() == 100);
		CHECK(b.find(7)->second == 14);
		a = std::move(b);
		CHECK(a.size() == 100);
		b = bdd_cache<uint_t, uint_t, 14>();
		CHECK(b.size() == 0);
		CHECK(b.find(7) == b.end());
	}
}

TEST_SUITE("bdd_reset") {
	TEST_CASE("a reset universe holds its seed alone and rebuilds every "
		"function as before") {
		// An option set no other case uses: the reset reaches no other case.
		constexpr auto o = bdd_options<NODE_CAP>::create(40, 21);
		using engine = bdd<Bool, o>;
		using handle = bdd_handle<Bool, o>;
		using h = hbdd<Bool, o>;
		bdd_init<Bool, o>();
		const size_t seed = engine::V.size();
		const size_t seed_handles = handle::Mn().size();
		auto var = [](uint_t v) {
			return handle::get(engine::add(v, engine::T, engine::F));
		};
		// Random functions over x1..x8, through every memoised operation,
		// each read as its truth table.
		auto truth_tables = [&var]() {
			std::mt19937 g(20261030);
			std::vector<std::vector<bool>> tables;
			for (int trial = 0; trial < 20; ++trial) {
				h f = handle::hfalse;
				for (int k = 0; k < 6; ++k) {
					const h l = var(1 + g() % 8) & ~var(1 + g() % 8);
					switch (g() % 4) {
						case 0: f = f | l; break;
						case 1: f = f ^ l; break;
						case 2: f = f->and_exists(~l,
							{ static_cast<uint_t>(1 + g() % 8) });
							break;
						default: f = handle::and_many({ f | l, ~l | var(
							1 + g() % 8), var(1 + g() % 8) | f })
							->all(static_cast<int_t>(1 + g() % 8));
					}
				}
				std::vector<bool> t;
				for (int a = 0; a < 256; ++a) {
					std::map<int_t, Bool> m;
					for (int_t v = 1; v <= 8; ++v)
						m.emplace(v, Bool((a >> (v - 1) & 1) == 1));
					t.push_back(f->eval(m) == true);
				}
				tables.push_back(std::move(t));
			}
			return tables;
		};
		const std::vector<std::vector<bool>> before = truth_tables();
		const size_t grown = engine::V.size();
		REQUIRE(grown > seed);
		REQUIRE(engine::and_memo.size() > 0);
		engine::node_cap = grown + 1;
		engine::node_cap_reached = true;
		bdd_reset<Bool, o>();
		CHECK(engine::V.size() == seed);
		CHECK(engine::Mn.size() == seed);
		CHECK(handle::Mn().size() == seed_handles);
		CHECK(engine::and_memo.size() == 0);
		CHECK(engine::and_many_memo.empty());
		CHECK(engine::and_ex_memo.size() == 0);
		CHECK(engine::and_ex_sets.empty());
		CHECK(engine::node_cap == SIZE_MAX);
		CHECK(!engine::node_cap_reached);
		REQUIRE(handle::htrue);
		REQUIRE(handle::hfalse);
		CHECK(handle::htrue != handle::hfalse);
		CHECK(handle::htrue->is_one());
		CHECK(handle::hfalse->is_zero());
		CHECK(truth_tables() == before);
		CHECK(engine::V.size() == grown);
	}
}

TEST_SUITE("stop hook") {
	TEST_CASE("a stop cuts an operation short and leaves the universe and "
		"the memos exact") {
		// An option set no other case uses: the reset reaches no other case.
		constexpr auto o = bdd_options<NODE_CAP>::create(40, 20);
		using engine = bdd<Bool, o>;
		using handle = bdd_handle<Bool, o>;
		using h = hbdd<Bool, o>;
		bdd_init<Bool, o>();
		auto var = [](uint_t v) {
			return handle::get(engine::add(v, engine::T, engine::F));
		};
		// Under the order x1..x14, y1..y14, the disjunction of the pairs
		// xi ∧ yi has some 2^15 nodes: far more calls of add than one poll.
		constexpr uint_t n = 14;
		auto pairs = [&var]() {
			h f = handle::hfalse;
			for (uint_t i = 1; i <= n; ++i)
				f = f | (var(i) & var(n + i));
			return f;
		};
		auto holds = [](const h& f) {
			std::mt19937 g(20261217);
			for (int trial = 0; trial < 2000; ++trial) {
				std::map<int_t, Bool> m;
				bool expected = false;
				std::vector<bool> x(n + 1);
				for (uint_t i = 1; i <= n; ++i) {
					x[i] = g() % 2 == 1;
					m.emplace(static_cast<int_t>(i), Bool(x[i]));
				}
				for (uint_t i = 1; i <= n; ++i) {
					const bool y = g() % 2 == 1;
					m.emplace(static_cast<int_t>(n + i), Bool(y));
					expected = expected || (x[i] && y);
				}
				if ((f->eval(m) == true) != expected) return false;
			}
			return true;
		};
		static size_t calls = 0;
		// No hook: nothing is polled, and the result is the disjunction.
		const size_t seed = engine::V.size();
		size_t grown = 0;
		{
			REQUIRE(engine::stop_hook == nullptr);
			const h r = pairs();
			CHECK(!engine::stopped_by_hook);
			CHECK(holds(r));
			grown = engine::V.size();
		}
		bdd_reset<Bool, o>();
		REQUIRE(engine::V.size() == seed);
		// A hook that stops at its first call.
		engine::stop_hook = [] { return ++calls, true; };
		{
			const h stopped = pairs();
			CHECK(calls == 1);
			CHECK(engine::stopped_by_hook);
			CHECK(engine::V.size() < grown);
		}
		engine::stop_hook = nullptr;
		engine::stopped_by_hook = false;
		// Resumed over the stopped run's universe and memos: the result of a
		// fresh computation, and the nodes of one.
		{
			const h r = pairs();
			CHECK(calls == 1);
			CHECK(!engine::stopped_by_hook);
			CHECK(holds(r));
			CHECK(engine::V.size() == grown);
		}
		engine::stop_hook = [] { return true; };
		engine::stopped_by_hook = true;
		engine::poll_countdown = 1;
		bdd_reset<Bool, o>();
		CHECK(engine::stop_hook == nullptr);
		CHECK(!engine::stopped_by_hook);
		// The reseed interns hfalse and htrue, each through one call of add.
		CHECK(engine::poll_countdown == engine::stop_poll_interval - 2);
	}
}
