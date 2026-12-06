// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The comparison behind the start-up check of the cvc5 library version
// (src/backends/cvc5/cvc5_version.h).

#include "test_init.h"
#include "backends/cvc5/cvc5_version.h"

using namespace idni::tau_lang;

TEST_SUITE("cvc5 version check") {

TEST_CASE("parse reads major.minor.patch") {
	auto v = parse_cvc5_version("1.3.1");
	REQUIRE(v.has_value());
	CHECK((*v)[0] == 1);
	CHECK((*v)[1] == 3);
	CHECK((*v)[2] == 1);
	auto d = parse_cvc5_version("1.3.2-dev.12.abcdef0");
	REQUIRE(d.has_value());
	CHECK((*d)[2] == 2);
	auto t = parse_cvc5_version("1.3.10");
	REQUIRE(t.has_value());
	CHECK((*t)[2] == 10);
}

TEST_CASE("parse refuses what is not a version") {
	CHECK_FALSE(parse_cvc5_version("").has_value());
	CHECK_FALSE(parse_cvc5_version("1.3").has_value());
	CHECK_FALSE(parse_cvc5_version("1..3").has_value());
	CHECK_FALSE(parse_cvc5_version("v1.3.1").has_value());
	CHECK_FALSE(parse_cvc5_version("unknown").has_value());
}

TEST_CASE("the same version passes") {
	CHECK(cvc5_version_mismatch("1.3.1", "1.3.1").empty());
	CHECK(cvc5_version_mismatch("1.3.2", "1.3.2").empty());
	// a build suffix of the same release is the same release
	CHECK(cvc5_version_mismatch("1.3.1", "1.3.1-modified").empty());
}

// The message must name both versions and say what to do.
static void check_names_both(const std::string& err,
	const std::string& built, const std::string& loaded)
{
	CHECK(err.find("built against cvc5 " + built + ",") != std::string::npos);
	CHECK(err.find("reports version " + loaded + ".") != std::string::npos);
	CHECK(err.find("rebuild Tau against cvc5 " + loaded) != std::string::npos);
	CHECK(err.find("load the cvc5 " + built + " library") != std::string::npos);
}

TEST_CASE("another patch version fails") {
	const std::string err = cvc5_version_mismatch("1.3.1", "1.3.2");
	REQUIRE_FALSE(err.empty());
	check_names_both(err, "1.3.1", "1.3.2");
}

TEST_CASE("another minor version fails") {
	const std::string err = cvc5_version_mismatch("1.3.1", "1.1.2");
	REQUIRE_FALSE(err.empty());
	check_names_both(err, "1.3.1", "1.1.2");
}

TEST_CASE("another major version fails") {
	const std::string err = cvc5_version_mismatch("1.3.1", "2.3.1");
	REQUIRE_FALSE(err.empty());
	check_names_both(err, "1.3.1", "2.3.1");
}

TEST_CASE("1.3.10 is not 1.3.1") {
	CHECK_FALSE(cvc5_version_mismatch("1.3.1", "1.3.10").empty());
	CHECK_FALSE(cvc5_version_mismatch("1.3.10", "1.3.1").empty());
}

TEST_CASE("an unreadable version fails") {
	CHECK_FALSE(cvc5_version_mismatch("1.3.1", "").empty());
	CHECK_FALSE(cvc5_version_mismatch("1.3.1", "unknown").empty());
	CHECK_FALSE(cvc5_version_mismatch("", "1.3.1").empty());
	const std::string err = cvc5_version_mismatch("1.3.1", "");
	CHECK(err.find("reports version (none).") != std::string::npos);
	CHECK(err.find("rebuild Tau against cvc5 (none)") != std::string::npos);
}

}
