// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "backends/bdds/bdd_handle.h"

using namespace idni::tau_lang;

TEST_SUITE("bdd variable width") {
	using bdd_t = bdd<Bool>;

	TEST_CASE("a default reference keeps every variable distinct") {
		bdd_init<Bool>();
		bdd_node_table_exhausted = false;
		const auto first = bdd_t::add(1, bdd_t::T, bdd_t::F);
		for (uint_t v : { 4095u, 4096u, 4097u, 8193u,
			std::numeric_limits<uint_t>::max() })
		{
			CAPTURE(v);
			const auto last = bdd_t::add(v, bdd_t::T, bdd_t::F);
			CHECK_FALSE( bdd_node_table_exhausted );
			CHECK( static_cast<uint_t>(last.shift) == v );
			const auto pair = bdd_t::bdd_and(first, last);
			CHECK( bdd_t::cofactor(pair, 1, true) == last );
			CHECK( bdd_t::cofactor(pair, v, true) == first );
			CHECK( bdd_t::cofactor(pair, v, false) == bdd_t::F );
		}
		bdd_node_table_exhausted = false;
	}
	TEST_CASE("equal children need no variable") {
		bdd_init<Bool>();
		bdd_node_table_exhausted = false;
		CHECK( bdd_t::add(4097, bdd_t::T, bdd_t::T) == bdd_t::T );
		CHECK_FALSE( bdd_node_table_exhausted );
	}
}
