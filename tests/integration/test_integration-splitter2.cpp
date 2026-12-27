// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"

TEST_SUITE("Tau_splitter_tau_coeff") {
	TEST_CASE("Tau_splitter_tau_coeff1") {
		const char *sample = "{always o1[t]o2[t] = 0.} v != 0.";
		auto [fm, s] = get_nso_rr_tau_splitter(sample, splitter_type::upper);
		CHECK(fm != nullptr);
		CHECK(s != nullptr);
		CHECK(is_splitter<bas_pack>(fm, s).value());
	}

	TEST_CASE("Tau_splitter_tau_coeff2") {
		const char *src = "{always o1[t]|o2[t] = 0.}&v = 0.";
		auto [fm, s] = get_nso_rr_tau_splitter(src, splitter_type::upper);
		CHECK(fm != nullptr);
		CHECK(s != nullptr);
		auto s_str = tau::get(s).to_str();
		CHECK(is_splitter<bas_pack>(fm, s).value());
	}
}

TEST_CASE("the reverse coefficient split complements a tau value") {
	tref eq = spec_or_fail("{always o1[t] = 0.} & x = 0.");
	REQUIRE(tau::get(eq).child_is(tau::bf_eq));
	// Dropping x leaves a nonzero constant equal to zero. A proper
	// strengthening has to enlarge that constant, then keep x.
	auto r = good_reverse_splitter_using_function<bas_pack>(
		eq, splitter_type::upper, eq, tau::_F(), eq, nullptr);
	REQUIRE(r.has_value());
	CHECK_FALSE(r.has_error());
	REQUIRE(is_splitter<bas_pack>(eq, r.value()).value());
}
