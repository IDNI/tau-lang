// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"

TEST_SUITE("census") {

	TEST_CASE("counts the wrapper nodes and their first children") {
		tref fm = tau::get("x = 0 && y = 0 || x = 0 && z = 0.")
			.value_or(nullptr);
		REQUIRE( fm != nullptr );
		const auto c = tau::census();
		CHECK( c.nodes == tau::m_size() );
		CHECK( c.wrappers() == c.wff + c.bf );
		CHECK( c.under_wrapper > 0 );
		// the operator of `x = 0` sits under two wrappers, which differ
		// in their right sibling
		CHECK( c.under_wrapper < c.wrappers() );
	}
}
