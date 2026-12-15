// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"
#include "boolean_algebras/bv/bv_guarded_rules.h"
#include <bitset>

namespace {
using plan = bv_guarded_rules;

std::optional<plan> read_rules(const std::string& text) {
	auto spec = api<node_t>::get_spec_as_written(text);
	REQUIRE_MESSAGE(spec.has_value(), text);
	return plan::compile<node_t>(spec.value());
}

std::string bits(size_t n) { return std::bitset<3>(n).to_string(); }
}

TEST_CASE("Current step assignments outlive the input tree") {
	auto p = read_rules("always ((o1[t]:bv[3] = i1[t]:bv[3]) && "
		"((i1[t]:bv[3] > {3}:bv[3] && !(i2[t]:bv[3] = {2}:bv[3])) || "
		"i1[t]:bv[3] = {7}:bv[3] ? o2[t]:bv[3] = {0}:bv[3] : "
		"o2[t]:bv[3] = {1}:bv[3])).");
	REQUIRE(p);
	CHECK_FALSE(p->disagreement());
	do_gc();
	for (size_t x = 0; x < 8; ++x) for (size_t y = 0; y < 8; ++y) {
		auto v = p->evaluate({{"i1", bits(x)}, {"i2", bits(y)}});
		REQUIRE(v);
		CHECK(v->size() == 2);
		CHECK(v->at("o1") == bits(x));
		auto one = p->evaluate({{"i1", bits(x)}, {"i2", bits(y)}}, "o2");
		REQUIRE(one);
		CHECK(one->size() == 1);
		CHECK(one->at("o2") == v->at("o2"));
		CHECK(v->at("o2") == bits(!((x > 3 && y != 2) || x == 7)));
	}
	CHECK_FALSE(p->evaluate({{"i1","000"}, {"i2","000"}}, "absent"));
	CHECK_FALSE(p->evaluate({{"i1","000"}}));
	CHECK_FALSE(p->evaluate({{"i1","001"}, {"i2","1"}}));
	CHECK_FALSE(p->evaluate({{"i1","001"}, {"i2","00x"}}));
	CHECK_FALSE(p->evaluate({{"i1","001"}, {"i2","000"}, {"i3","001"}}));
}

TEST_CASE("Reverse conflict selection preserves both source positions") {
	auto p = read_rules("always ("
		"(o3[t]:bv[3] = {0}:bv[3]) && "
		"(i3[t]:bv[3] >= {4}:bv[3] -> o4[t]:bv[3] = {1}:bv[3]) && "
		"(i3[t]:bv[3] <= {4}:bv[3] -> o4[t]:bv[3] = {0}:bv[3]) && "
		"(i3[t]:bv[3] = {7}:bv[3] -> o4[t]:bv[3] = {0}:bv[3]) && "
		"(o3[t]:bv[3] = {1}:bv[3])).");
	REQUIRE(p);
	auto& d = p->disagreement();
	REQUIRE(d);
	CHECK(d->first == 1);
	CHECK(d->second == 3);
	CHECK(d->inputs.at("i3") == "111");
	CHECK(d->output == "o4");
	CHECK(d->left == "001");
	CHECK(d->right == "000");
	CHECK_FALSE(p->evaluate({{"i3", "000"}}));
}

TEST_CASE("A gap is unconstrained, a shared endpoint is a conflict") {
	for (size_t a = 0; a < 8; ++a) for (size_t b = 0; b < 8; ++b) {
		auto p = read_rules("always ((i4[t]:bv[3] > {" + std::to_string(a) +
			"}:bv[3] -> o6[t]:bv[3] = {0}:bv[3]) && (i4[t]:bv[3] < {" +
			std::to_string(b) + "}:bv[3] -> o6[t]:bv[3] = {1}:bv[3])).");
		REQUIRE(p);
		CHECK(p->disagreement().has_value() == (a + 1 < b));
		if (auto& d = p->disagreement()) {
			CHECK(d->inputs.at("i4") == bits(a+1));
			continue;
		}
		for (size_t x = 0; x < 8; ++x) {
			auto v = p->evaluate({{"i4", bits(x)}});
			REQUIRE(v);
			if (x > a || x < b) CHECK(v->at("o6") == bits(x < b));
			else CHECK(v->empty());
		}
	}
}

TEST_CASE("Refuse history, fixed time, output reads, other shapes and excessive products") {
	CHECK_FALSE(plan::compile<node_t>(nullptr));
	for (auto s : {
		"always (o7[t]:bv[3] = i7[t-1]:bv[3]).",
		"always (o7[t]:bv[3] = i7[0]:bv[3]).",
		"always (o7[t]:bv[3] = o8[t]:bv[3]).",
		"always (i7[t]:bv[3] = {1}:bv[3]).",
		"always (o7[t]:bv[3] = i7[t]:bv[3] + {1}:bv[3]).",
		"always (o7[t]:bv[3] = i7[t]:bv[3] && o7[t]:bv[3] = {1}:bv[3]).",
		"always (i7[t]:bv[3] = {2}:bv[3] ? o7[t]:bv[3] = {0}:bv[3] : o8[t]:bv[3] = {0}:bv[3]).",
		"o7[t]:bv[3] = {2}:bv[3]."})
		CHECK_FALSE(read_rules(s));
	std::string g;
	for (size_t i = 10; i < 30; ++i) {
		if (!g.empty()) g += " && ";
		g += "i" + std::to_string(i) + "[t]:bv[3] != {3}:bv[3]";
	}
	CHECK_FALSE(read_rules("always (((" + g + ") -> o9[t]:bv[3] = {1}:bv[3])"
		" && o9[t]:bv[3] = {0}:bv[3])."));
}

TEST_CASE("The same output can have independent signers and agreeing writers") {
	std::string top(96, 'f');
	std::string signer = "i40[t]:bv[384] = {#x" + top + "}:bv[384]";
	auto p = read_rules("always ((" + signer + " -> o40[t]:bv[3] = {3}:bv[3]) && "
		"(i41[t]:bv[3] != {0}:bv[3] -> o40[t]:bv[3] = {3}:bv[3])).");
	REQUIRE(p);
	CHECK_FALSE(p->disagreement());
	for (bool yes : {false, true}) for (bool second : {false, true}) {
		auto v = p->evaluate({{"i40", std::string(384, yes ? '1' : '0')},
			{"i41", bits(second)}}, "o40");
		REQUIRE(v);
		if (yes || second) CHECK(v->at("o40") == "011");
		else CHECK(v->empty());
	}
	auto c = read_rules("always ((" + signer + " -> o40[t]:bv[3] = {3}:bv[3]) && "
		"(i41[t]:bv[3] != {0}:bv[3] -> o40[t]:bv[3] = {4}:bv[3])).");
	REQUIRE(c);
	REQUIRE(c->disagreement());
	CHECK(c->disagreement()->inputs.at("i40") == std::string(384, '1'));
	CHECK(c->disagreement()->inputs.at("i41") != "000");
}

TEST_CASE("Conditional paths can disagree on only one joint assignment") {
	auto p = read_rules("always ((i50[t]:bv[3] = {4}:bv[3] ? "
		"(i51[t]:bv[3] = {5}:bv[3] ? o50[t]:bv[3] = {2}:bv[3] : "
		"o50[t]:bv[3] = {1}:bv[3]) : o50[t]:bv[3] = {1}:bv[3]) && "
		"o50[t]:bv[3] = {1}:bv[3]).");
	REQUIRE(p);
	REQUIRE(p->disagreement());
	CHECK(p->disagreement()->inputs.at("i50") == bits(4));
	CHECK(p->disagreement()->inputs.at("i51") == bits(5));
}

TEST_CASE("Relative order inside one literal interval is observable") {
	// Three distinct values must fit at or above the same boundary.
	for (size_t k = 0; k <= 7; ++k) {
		auto p = read_rules("always (((i60[t]:bv[3] >= {" + std::to_string(k)
			+ "}:bv[3] && i60[t]:bv[3] < i61[t]:bv[3]) -> o60[t]:bv[3] = {0}:bv[3])"
			" && (i61[t]:bv[3] < i62[t]:bv[3] -> o60[t]:bv[3] = {1}:bv[3])).");
		REQUIRE(p);
		CHECK(p->disagreement().has_value() == (k <= 5));
		if (auto& d = p->disagreement()) {
			CHECK(d->inputs.at("i60") >= bits(k));
			CHECK(d->inputs.at("i60") < d->inputs.at("i61"));
			CHECK(d->inputs.at("i61") < d->inputs.at("i62"));
		}
	}
}

TEST_CASE("A parameterized rule has the same verdict as literal substitution") {
	auto p = read_rules("always ((i70[t]:bv[3] > i71[t]:bv[3] && "
		"!(i72[t]:bv[3] = i73[t]:bv[3])) ? "
		"o70[t]:bv[3] = {0}:bv[3] : o70[t]:bv[3] = {1}:bv[3]).");
	REQUIRE(p);
	REQUIRE_FALSE(p->disagreement());
	for (size_t x = 0; x < 8; ++x) for (size_t cap = 0; cap < 8; ++cap)
	for (size_t key = 0; key < 8; ++key) for (size_t expected = 0; expected < 8; ++expected) {
		auto v = p->evaluate({{"i70", bits(x)}, {"i71", bits(cap)},
			{"i72", bits(key)}, {"i73", bits(expected)}});
		REQUIRE(v);
		CHECK(v->at("o70") == bits(x <= cap || key == expected));
	}
}
