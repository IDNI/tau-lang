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

	// A single clause has no clause to drop: the splitter conjoins the first
	// reserved variable the clause lacks. The clause's variables are named,
	// as sbf's are, so none of them is a reserved one.
	TEST_CASE("single_DNF_clause") {
		bdd_init<Bool>();
		auto named = [](const std::string& n) {
			return bdd_handle<Bool>::bit(true, lit_var(var_dict(n)));
		};
		const auto d1 = named("c1") & named("c2") & named("c3");
		const auto split1 = d1 & named("_split1");
		CHECK(sbf_splitter(d1, splitter_type::upper) == split1);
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
		// highest_var takes the engine's reference, which a handle keeps
		// private outside a DEBUG build, so the parity is built again there.
		using engine = bdd<Bool>;
		engine::bdd_ref r = engine::F;
		for (int_t v = 1; v <= 40; ++v) {
			const engine::bdd_ref x = engine::bit(v);
			r = engine::bdd_or(engine::bdd_and(r, engine::bdd_not(x)),
				engine::bdd_and(engine::bdd_not(r), x));
		}
		CHECK(hb::get(r) == p);
		CHECK(engine::highest_var(r) == 40u);
		CHECK(p->sub0(40) == rest);
		CHECK(p->sub1(40) == ~rest);
		CHECK(p->compose({ { 40, x41 } }) == (rest ^ x41));
		CHECK(p->subst(40, x41) == (rest ^ x41));
		CHECK(p->condition(40, x41) == hb::htrue);
	}

	// Each splitter of a 40-variable parity is a proper part of it. The bad
	// one conjoins the first reserved variable the function lacks: _split1,
	// then _split2 for the result, which holds _split1. The parity's
	// variables are named, as sbf's are, so none of them is a reserved one.
	TEST_CASE("the splitters of a 40-variable parity are proper parts") {
		bdd_init<Bool>();
		auto named = [](const std::string& n) {
			return hb::bit(true, lit_var(var_dict(n)));
		};
		hbdd<Bool> p = hb::hfalse;
		for (int k = 1; k <= 40; ++k) p = p ^ named("p" + std::to_string(k));
		for (auto st : { splitter_type::lower, splitter_type::middle,
			splitter_type::upper, splitter_type::bad })
		{
			CAPTURE(static_cast<int>(st));
			const auto s = p->splitter(st);
			CHECK(s != hb::hfalse);
			CHECK(s != p);
			CHECK((s & ~p) == hb::hfalse);
		}
		const auto bad = p->splitter(splitter_type::bad);
		const auto split1 = p & named("_split1");
		CHECK(bad == split1);
		const auto bad2 = bad->splitter(splitter_type::bad);
		const auto split2 = bad & named("_split2");
		CHECK(bad2 == split2);
	}
}
