// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
// the bv fixture, not test_bool_only_helpers.h: unify's cases need two distinct
// concrete ba_type ids, which a one-BA pack does not have
#include "test_Bool_helpers.h"

#include "ba_types.h"


TEST_SUITE("assumptions") {

	TEST_CASE("untyped_type_id is 0") {
		// Assumed in some parts of the code
		CHECK( idni::tau_lang::untyped_type_id<node_t>() == 0 );
	}

}

TEST_SUITE("unify") {

	using type_t = size_t;

	bool match(const type_t& type1, const type_t& type2, const type_t& result) {
		auto merged = unify<node_t>(type1, type2);
		return result == merged.value();
	}

	bool nomatch(const type_t& type1, const type_t& type2) {
		auto merged = unify<node_t>(type1, type2);
		return !merged.has_value();
	}

	// Types by name: an id follows the order the types are registered in.
	type_t untyped_id() { return untyped_type_id<node_t>(); }
	type_t bool_id() { return bool_type_id<node_t>(); }
	type_t bv8_id() { return bv_type_id<node_t>(8); }

	TEST_CASE("untyped with untyped") {
		CHECK(match(untyped_id(), untyped_id(), untyped_id()));
	}

	TEST_CASE("untyped with any type") {
		CHECK(match(untyped_id(), bool_id(), bool_id()));
		CHECK(match(bool_id(), untyped_id(), bool_id()));
	}

	TEST_CASE("same types") {
		CHECK(match(bv8_id(), bv8_id(), bv8_id()));
	}

	TEST_CASE("different types") {
		CHECK(nomatch(bool_id(), bv8_id()));
	}
}

// A text without an annotation has the default type of the pack, bool here,
// and the printer leaves out that type alone.
TEST_SUITE("default type") {

	TEST_CASE("a binder prints any type but the default one") {
		tref b = parse_wff_or_fail("ex x x = 0");
		CHECK( find_ba_type<node_t>(b) == bool_type_id<node_t>() );
		CHECK( is_default_type<node_t>(find_ba_type<node_t>(b)) );
		CHECK( tau::get(b).to_str() == "ex b1 b1 = 0" );
		tref v = parse_wff_or_fail("ex x x:bv[8] = 0");
		CHECK( !is_default_type<node_t>(find_ba_type<node_t>(v)) );
		CHECK( tau::get(v).to_str() == "ex b1:bv[8] b1 = 0" );
	}
}
