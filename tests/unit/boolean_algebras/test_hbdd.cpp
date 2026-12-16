// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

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
