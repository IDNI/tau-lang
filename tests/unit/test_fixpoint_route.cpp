// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The direct fixpoint route (src/fixpoint_route.h): which shapes it takes,
// read as written.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "fixpoint_route.h"

using namespace idni::tau_lang;
using K = fixpoint_part_kind;
using R = fixpoint_part_role;

namespace {

std::optional<fixpoint_shape<node_t>> shape_of(const char* spec) {
	tref fm = spec_main(spec);
	REQUIRE(fm != nullptr);
	return fixpoint_route_shape<node_t>(fm);
}

bool taken(const char* spec) { return shape_of(spec).has_value(); }

} // namespace

TEST_SUITE("fixpoint route: shapes taken") {

	TEST_CASE("always, sometimes and always sometimes") {
		auto s = shape_of("(always o1[t] = i1[t]) && (sometimes o2[t] = 1)"
			" && (always sometimes o3[t] = 1).");
		REQUIRE(s.has_value());
		CHECK(!s->implication);
		CHECK(s->count(K::always, R::guarantee) == 1);
		CHECK(s->count(K::sometimes, R::guarantee) == 1);
		CHECK(s->count(K::recurring, R::guarantee) == 1);
		CHECK(s->count(K::always, R::hard) == 0);
	}

	TEST_CASE("the spellings G, F and parentheses") {
		auto s = shape_of("(G (o1[t] = 0)) && (G (F (o1[t] = 1))).");
		REQUIRE(s.has_value());
		CHECK(s->count(K::always, R::guarantee) == 1);
		CHECK(s->count(K::recurring, R::guarantee) == 1);
	}

	TEST_CASE("fixed conjuncts") {
		auto s = shape_of("(always o1[t] = o1[0]) && o1[0] = 1.");
		REQUIRE(s.has_value());
		CHECK(s->count(K::always, R::guarantee) == 1);
		CHECK(s->count(K::fixed, R::guarantee) == 1);
	}

	TEST_CASE("a formula over fixed positions alone") {
		CHECK(taken("o1[0] = i1[0] && o1[1] = 0."));
	}

	TEST_CASE("one implication: assumptions and guarantees") {
		auto s = shape_of("((always sometimes i1[t] = 1)"
			" && (always i2[t] = 0) && i1[0] = 0)"
			" -> ((always sometimes o1[t] = 1) && (sometimes o2[t] = 1)"
			" && (always (i2[t] = 1 -> o1[t] = 0))).");
		REQUIRE(s.has_value());
		CHECK(s->implication);
		CHECK(s->count(K::recurring, R::assumption) == 1);
		CHECK(s->count(K::always, R::assumption) == 1);
		CHECK(s->count(K::fixed, R::assumption) == 1);
		CHECK(s->count(K::recurring, R::guarantee) == 1);
		CHECK(s->count(K::sometimes, R::guarantee) == 1);
		CHECK(s->count(K::always, R::guarantee) == 1);
	}

	TEST_CASE("always statements and fixed conjuncts beside the implication")
	{
		auto s = shape_of("(always o2[t] = 0) && o3[0] = 1"
			" && ((always sometimes i1[t] = 1)"
			" -> (always sometimes o1[t] = 1)).");
		REQUIRE(s.has_value());
		CHECK(s->implication);
		CHECK(s->count(K::always, R::hard) == 1);
		CHECK(s->count(K::fixed, R::hard) == 1);
		CHECK(s->count(K::recurring, R::guarantee) == 1);
	}

	TEST_CASE("an F assumption") {
		CHECK(taken("(sometimes i1[t] = 1) -> (sometimes o1[t] = 1)."));
	}

	TEST_CASE("a time constraint and a read back inside a body") {
		CHECK(taken("always ([t > 0] -> o1[t] = o1[t-1])."));
	}
}

TEST_SUITE("fixpoint route: shapes left to the LTL pipeline") {

	TEST_CASE("a disjunction of statements") {
		CHECK(!taken("(always o1[t] = 0) || (always o1[t] = 1)."));
	}

	TEST_CASE("a negated statement") {
		CHECK(!taken("!(sometimes o1[t] = 0)."));
	}

	TEST_CASE("an implication spelled as a disjunction") {
		CHECK(!taken("!(always sometimes i1[t] = 1)"
			" || (always sometimes o1[t] = 1)."));
	}

	TEST_CASE("sometimes always") {
		CHECK(!taken("sometimes always o1[t] = 1."));
	}

	TEST_CASE("a past operator in a body") {
		CHECK(!taken("always ((o1[t] = 1) since (i1[t] = 1))."));
	}

	TEST_CASE("until") {
		CHECK(!taken("(o1[t] = 0) until (o1[t] = 1)."));
	}

	TEST_CASE("a temporal operator in an always body beside others") {
		CHECK(!taken("always (o1[t] = 0 || sometimes o1[t] = 1)."));
	}

	TEST_CASE("two implications") {
		CHECK(!taken("((always sometimes i1[t] = 1)"
			" -> (always sometimes o1[t] = 1))"
			" && ((always sometimes i2[t] = 1)"
			" -> (always sometimes o2[t] = 1))."));
	}

	TEST_CASE("a goal beside the implication") {
		CHECK(!taken("(always sometimes o2[t] = 1)"
			" && ((always sometimes i1[t] = 1)"
			" -> (always sometimes o1[t] = 1))."));
	}

	TEST_CASE("an implication under another connective") {
		CHECK(!taken("(always o2[t] = 0) || ((always sometimes i1[t] = 1)"
			" -> (always sometimes o1[t] = 1))."));
	}
}
