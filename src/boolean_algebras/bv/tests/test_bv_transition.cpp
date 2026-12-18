// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"
#include "boolean_algebras/bv/bv_transition.h"

namespace {
using words = bv_transition::words;
std::optional<bv_transition> read_transition(const std::string& s) {
	auto parsed = api<node_t>::get_spec_as_written(s);
	REQUIRE_MESSAGE(parsed.has_value(), s);
	return bv_transition::compile<node_t>(parsed.value());
}
}

TEST_CASE("Guarded words, nested choices and parallel assignment at every 3-bit point") {
	// The last leaf reuses a quotient which a failed first test can skip.
	auto p = read_transition(
		"o31[0]:bv[3] = {3}:bv[3] && o32[0]:bv[3] = {2}:bv[3] && always ("
		"(i31[t]:bv[3] != {0}:bv[3] && o31[t-1]:bv[3] / i31[t]:bv[3] > {1}:bv[3]) ? ("
		"(o32[t-1]:bv[3] >= i31[t]:bv[3]) ? ("
		"o32[t]:bv[3] = o31[t-1]:bv[3] && o31[t]:bv[3] = o32[t-1]:bv[3]) : ("
		"o31[t]:bv[3] = o31[t-1]:bv[3] + i31[t]:bv[3] && "
		"o32[t]:bv[3] = o32[t-1]:bv[3] - i31[t]:bv[3])) : ("
		"o31[t]:bv[3] = (o31[t-1]:bv[3] / i31[t]:bv[3]) * o32[t-1]:bv[3] && "
		"o32[t]:bv[3] = o32[t-1]:bv[3] % i31[t]:bv[3])).");
	REQUIRE(p);
	do_gc();
	CHECK(p->width() == 3);
	CHECK(p->initial() == words({3, 2}));
	for (unsigned x = 0; x < 8; ++x) for (unsigned y = 0; y < 8; ++y)
		for (unsigned u = 0; u < 8; ++u) {
			words s{x, y}, expected;
			if (u && x >= 2*u)
				expected = y >= u ? words{y, x} : words{(x+u)%8, (y+8-u)%8};
			else expected = {(u ? x/u : 7)*y%8, u ? y%u : y};
			REQUIRE(p->step(s, words{u}));
			CHECK(s == expected);
		}
	for (words bad : {words{}, words{8}, words{0, 0}}) {
		auto s = p->initial();
		CHECK_FALSE(p->step(s, bad));
		CHECK(s == p->initial());
	}
	for (words bad : {words{}, words{1}, words{8, 0}, words{0, 0, 0}}) {
		auto before = bad;
		CHECK_FALSE(p->step(bad, words{1}));
		CHECK(bad == before);
	}
}

TEST_CASE("Reversed comparisons preserve the source order of input names") {
	for (std::string op : {">", ">="}) {
		auto p = read_transition("o31[0]:bv[3] = {0}:bv[3] && always ("
			"(i32[t]:bv[3] " + op + " i31[t]:bv[3]) ? "
			"(o31[t]:bv[3] = o31[t-1]:bv[3] + {1}:bv[3]) : "
			"(o31[t]:bv[3] = o31[t-1]:bv[3])).");
		REQUIRE(p);
		REQUIRE(p->input_names() == std::vector<std::string>{"i32", "i31"});
		for (unsigned a = 0; a < 8; ++a) for (unsigned b = 0; b < 8; ++b) {
			auto s = p->initial();
			REQUIRE(p->step(s, words{a, b}));
			CHECK(s[0] == (op == ">" ? a > b : a >= b));
		}
	}
}

TEST_CASE("First matching guard wins even with repeated tags and a nontrivial default") {
	std::string spec = "o1[0]:bv[4] = {1}:bv[4] && always (";
	for (int k : {1, 2, 3, 1}) {
		spec += "(i1[t]:bv[4] = {" + std::to_string(k) + "}:bv[4]";
		if (k == 1 && spec.find('?') == std::string::npos)
			spec += " && o1[t-1]:bv[4] < {8}:bv[4]";
		spec += ") ? (o1[t]:bv[4] = o1[t-1]:bv[4] + {" +
			std::to_string(k == 1 && spec.find('?') != std::string::npos ? 4 : k)
			+ "}:bv[4]) : (";
	}
	auto p = read_transition(spec +
		"(o1[t-1]:bv[4] <= {3}:bv[4]) ? (o1[t]:bv[4] = o1[t-1]:bv[4]) : "
		"(o1[t]:bv[4] = o1[t-1]:bv[4] - {1}:bv[4])))))).");
	REQUIRE(p);
	for (unsigned u = 0; u < 16; ++u) for (unsigned x = 0; x < 16; ++x) {
		words s{x};
		REQUIRE(p->step(s, words{u}));
		auto y = u == 1 ? x + (x < 8 ? 1 : 4) :
			(u == 2 || u == 3 ? x + u : (x <= 3 ? x : x-1));
		CHECK(s[0] == y%16);
	}
}

TEST_CASE("All-ones literal and overflow at the machine word boundary") {
	auto p = read_transition("o64[0]:bv[64] = 1:bv[64] && always ("
		"(i64[t]:bv[64] = {0}:bv[64]) ? (o64[t]:bv[64] = o64[t-1]:bv[64] + {1}:bv[64])"
		" : (o64[t]:bv[64] = o64[t-1]:bv[64] - i64[t]:bv[64])).");
	REQUIRE(p);
	auto s = p->initial();
	CHECK(s[0] == UINT64_MAX);
	REQUIRE(p->step(s, words{0}));
	CHECK(s[0] == 0);
	REQUIRE(p->step(s, words{1}));
	CHECK(s[0] == UINT64_MAX);
}

TEST_CASE("A missing or ambiguous next state cannot be compiled") {
	const std::string init = "o1[0]:bv[4] = {1}:bv[4] && ";
	const std::string hold = "o1[t]:bv[4] = o1[t-1]:bv[4]";
	const std::string start = "always ((i1[t]:bv[4] = {0}:bv[4]) ? (" + hold + ") : (";
	for (std::string bad : {"o1[t]:bv[4] = o1[t]:bv[4]",
		"o1[t]:bv[4] = o1[t-2]:bv[4]", "o1[t]:bv[4] = i1[t]:bv[4]",
		"o1[t]:bv[4] = o2[t-1]:bv[4]", "o1[t]:bv[4] = i1[t-1]:bv[4] + o1[t-1]:bv[4]"})
		CHECK_FALSE(read_transition(init + start + bad + "))."));
	CHECK_FALSE(read_transition(init + start + hold + " && " + hold + "))."));
	CHECK_FALSE(read_transition(init + "o2[0]:bv[4] = {2}:bv[4] && " + start + hold + "))."));
	CHECK_FALSE(read_transition(init + start + hold + ")) && always (" + hold + ")."));
	CHECK_FALSE(read_transition(start + hold + "))."));
}

TEST_CASE("Decline mixed widths, excess decision depth and unsupported guards") {
	const std::string hold = "o1[t]:bv[4] = o1[t-1]:bv[4]";
	const std::string init = "o1[0]:bv[4] = {0}:bv[4] && always (";
	for (std::string guard : {"i31[t]:bv[3] = {0}:bv[3]",
		"i1[t]:bv[4] = {0}:bv[4] || i1[t]:bv[4] = {1}:bv[4]",
		"o1[t]:bv[4] = {1}:bv[4]"}) {
		CHECK_FALSE(read_transition(init + "(" + guard + ") ? (" + hold + ") : (" + hold + "))."));
	}
	std::string nested = hold;
	for (int k = 0; k < 33; ++k)
		nested = "(i1[t]:bv[4] = {0}:bv[4]) ? (" + hold + ") : (" + nested + ")";
	CHECK_FALSE(read_transition(init + nested + ")."));
}

TEST_CASE("High and low bits at limb and machine word boundaries") {
	for (unsigned k : {0u, 1u, 22u, 44u, 63u}) {
		auto d = std::uint64_t(1) << k;
		auto literal = "{" + std::to_string(d) + "}:bv[64]";
		auto p = read_transition("o64[0]:bv[64] = {5}:bv[64] && always ("
			"(i64[t]:bv[64] = {0}:bv[64]) ? (o64[t]:bv[64] = o64[t-1]:bv[64] / "
			+ literal + ") : (o64[t]:bv[64] = o64[t-1]:bv[64] % " + literal + ")).");
		REQUIRE(p);
		for (auto x : words{0, 1, d-1, d, d+1, UINT64_MAX}) {
			words q{x}, r{x};
			REQUIRE(p->step(q, words{0}));
			REQUIRE(p->step(r, words{1}));
			CHECK(q[0] == x/d);
			CHECK(r[0] == x%d);
		}
	}
}
