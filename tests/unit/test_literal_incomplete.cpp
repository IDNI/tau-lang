// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// literal_incomplete: a truncated literal is "keep reading", a malformed one
// is not. One trio per algebra that declares the capability, spelled the way
// that algebra's own parser reads a stream value; the case below requires a
// trio for every algebra of the pack that declares it.

#include <map>
#include <string_view>

#include "test_init.h"
#include "test_tau_helpers.h"

namespace {

// A literal cut short, the same literal complete, and one that is wrong from
// its first byte.
struct literal_trio {
	const char* truncated;
	const char* complete;
	const char* malformed;
};

// The trio of each algebra, by its type name.
const std::map<std::string_view, literal_trio> trios = {
	{ "bv",    { "#b",            "#b101",          "}" } },
	{ "sbf",   { "( a",           "a",              ")" } },
	{ "qint",  { "[0, 1",         "[0, 1)",         "]" } },
	{ "qlt",   { "[1, 2",         "[1, 2]",         "]" } },
	{ "hsb",   { "x[0] <",        "x[0] <= 0",      "<" } },
	{ "nlang", { "not (it rains", "not (it rains)", ")" } },
	{ "str",   { "{ \"a\"",       "{ \"a\" }",      "}" } },
};

} // namespace

TEST_SUITE("literal_incomplete distinguishes truncation from malformation") {
	TEST_CASE("every algebra that declares the capability") {
		size_t declared = 0;
		pack_visit_all<node_t>([&]<typename BA>() {
			if constexpr (ba_has_literal_incomplete<node_t, BA>) {
				using d = ba_descriptor<BA, node_t>;
				const std::string name = d::type_name;
				CAPTURE(name);
				++declared;
				auto it = trios.find(name);
				const bool has_trio = it != trios.end();
				const std::string no_trio = "no trio for " + name;
				CHECK_MESSAGE(has_trio, no_trio);
				if (!has_trio) return;
				const literal_trio& t = it->second;
				CHECK(d::literal_incomplete(t.truncated));
				CHECK_FALSE(d::literal_incomplete(t.complete));
				CHECK_FALSE(d::literal_incomplete(t.malformed));
			}
		});
		// sbf is in every pack and declares the capability
		CHECK(declared > 0);
	}
}
