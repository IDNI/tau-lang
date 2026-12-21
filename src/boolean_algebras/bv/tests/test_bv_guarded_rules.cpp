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
	auto p = read_rules("always (((" + g + ") -> o9[t]:bv[3] = {1}:bv[3])"
		" && o9[t]:bv[3] = {0}:bv[3]).");
	REQUIRE(p);
	REQUIRE(p->disagreement());
	CHECK(p->disagreement()->inputs.size() == 20);
	for (auto& [_, x] : p->disagreement()->inputs) CHECK(x != bits(3));
	// Disjunction still needs the bounded product.
	CHECK_FALSE(read_rules("always ((((" + g + ") || i10[t]:bv[3] = {0}:bv[3])"
		" -> o9[t]:bv[3] = {1}:bv[3]) && o9[t]:bv[3] = {0}:bv[3])."));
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

TEST_CASE("Approval deadlines differ by one height") {
	auto height = [](int i) { return "i" + std::to_string(100+i) + "[t]:bv[24]"; };
	std::string guard = height(1) + " >= {1}:bv[24]";
	for (int i = 32; i > 1; --i)
		guard += " && " + height(i) + " > " + height(i-1);
	for (int h : {31, 32}) {
		auto p = read_rules("always (((" + guard + ") -> o101[t]:bv[1] = {1}:bv[1])"
			" && (" + height(32) + " <= {" + std::to_string(h) +
			"}:bv[24] -> o101[t]:bv[1] = {0}:bv[1])).");
		REQUIRE(p);
		CHECK(p->disagreement().has_value() == (h == 32));
		if (auto& d = p->disagreement()) {
			CHECK(d->first == 0);
			CHECK(d->second == 1);
			for (int j = 1; j <= 32; ++j)
				CHECK(d->inputs.at("i" + std::to_string(100+j)) == std::bitset<24>(j).to_string());
		}
	}
}

TEST_CASE("Join lower bounds before skipping holes, without wrapping") {
	for (int h : {6, 7}) {
		auto p = read_rules("always (((i1[t]:bv[3] >= {4}:bv[3] && i2[t]:bv[3] >= {2}:bv[3]"
			" && i1[t]:bv[3] < i3[t]:bv[3] && i3[t]:bv[3] >= i2[t]:bv[3]"
			" && i3[t]:bv[3] != {6}:bv[3] && !(i3[t]:bv[3] = {5}:bv[3]))"
			" -> o1[t]:bv[3] = {1}:bv[3]) && (i3[t]:bv[3] <= {" + std::to_string(h)
			+ "}:bv[3] -> o1[t]:bv[3] = {0}:bv[3])).");
		REQUIRE(p);
		CHECK(p->disagreement().has_value() == (h == 7));
		if (auto& d = p->disagreement()) CHECK(d->inputs.at("i3") == bits(7));
	}
	auto top = "{#x" + std::string(96, 'f') + "}:bv[384]";
	for (auto guard : {"i201[t]:bv[384] > " + top,
		"i201[t]:bv[384] = " + top + " && i201[t]:bv[384] < i202[t]:bv[384]",
		"i201[t]:bv[384] >= " + top + " && i201[t]:bv[384] != " + top}) {
		auto p = read_rules("always (((" + guard + ") -> o1[t]:bv[3] = {1}:bv[3])"
			" && o1[t]:bv[3] = {0}:bv[3]).");
		REQUIRE(p);
		CHECK_FALSE(p->disagreement());
	}
}

TEST_CASE("Fee tiers preserve gaps, nested overlaps and the final unsigned value") {
	auto p = read_rules("always ("
		"((i1[t]:bv[3] >= {1}:bv[3] && i1[t]:bv[3] < {4}:bv[3]) -> o1[t]:bv[3] = {1}:bv[3]) && "
		"(i1[t]:bv[3] = {2}:bv[3] -> o1[t]:bv[3] = {1}:bv[3]) && "
		"(i1[t]:bv[3] = {4}:bv[3] -> o1[t]:bv[3] = {3}:bv[3]) && "
		"(i1[t]:bv[3] > {5}:bv[3] -> o1[t]:bv[3] = {2}:bv[3]) && "
		"(i1[t]:bv[3] = {7}:bv[3] -> o1[t]:bv[3] = {2}:bv[3]) && "
		"(o2[t]:bv[3] = i2[t]:bv[3])).");
	REQUIRE(p);
	REQUIRE_FALSE(p->disagreement());
	do_gc();
	for (size_t x = 0; x < 8; ++x) {
		plan::fields row{{"i1", bits(x)}, {"i2", bits(7-x)}};
		auto all = p->evaluate(row);
		auto one = p->evaluate(row, "o1");
		REQUIRE(all);
		REQUIRE(one);
		CHECK(all->at("o2") == bits(7-x));
		all->erase("o2");
		CHECK(*one == *all);
		if (x == 0 || x == 5) CHECK(one->empty());
		else CHECK(one->at("o1") == bits(x < 4 ? 1 : x == 4 ? 3 : 2));
		row.erase("i2");
		CHECK_FALSE(p->evaluate(row, "o1"));
	}
}

TEST_CASE("Alternatives, cyclic orders and input disequality retain exact search") {
	for (auto guard : {
		"!(i1[t]:bv[3] < i2[t]:bv[3] && i2[t]:bv[3] < i1[t]:bv[3])",
		"i1[t]:bv[3] <= i2[t]:bv[3] && i2[t]:bv[3] <= i1[t]:bv[3]",
		"i1[t]:bv[3] != i2[t]:bv[3] || i1[t]:bv[3] = i2[t]:bv[3]",
		"i1[t]:bv[3] != i2[t]:bv[3]"}) {
		auto p = read_rules("always (((" + std::string(guard)
			+ ") -> o1[t]:bv[3] = {1}:bv[3]) && o1[t]:bv[3] = {0}:bv[3]).");
		REQUIRE(p);
		CHECK(p->disagreement());
	}
}

TEST_CASE("Weak cycles identify one value, strict cycles are impossible") {
	auto var = [](int i) { return "i" + std::to_string(300+i) + "[t]:bv[3]"; };
	for (std::string op : {" <= ", " = ", " < "}) {
		std::string guard = var(1) + " >= {1}:bv[3]";
		for (int i = 1; i <= 12; ++i)
			guard += " && " + var(i) + op + var(i % 12 + 1);
		auto p = read_rules("always (((" + guard + ") -> o1[t]:bv[3] = {1}:bv[3])"
			" && (i309[t]:bv[3] != {1}:bv[3] -> o1[t]:bv[3] = {0}:bv[3])).");
		REQUIRE(p);
		CHECK(p->disagreement().has_value() == (op != " < "));
		if (auto& d = p->disagreement()) {
			CHECK(d->inputs.size() == 12);
			for (auto& [_, x] : d->inputs) CHECK(x == bits(2));
		}
	}
}

TEST_CASE("Every three-input weak or strict order against direct enumeration") {
	using namespace bv_guarded_detail;
	const std::string values[] = {"00", "01", "10", "11"};
	// Six directed pairs, each absent, weak or strict.
	for (unsigned r = 0; r < 729; ++r)
	for (unsigned lo = 0; lo < 4; ++lo)
	for (unsigned hi = 0; hi < 4; ++hi) {
		graph g;
		for (size_t i = 0; i < 3; ++i) g[i].range.first = values[0];
		g[0].range.first = values[lo];
		g[1].excluded.insert(values[1]);
		if (hi < 3) g[2].range.past = values[hi+1];
		unsigned choice = r;
		for (size_t i = 0; i < 3; ++i) for (size_t j = 0; j < 3; ++j) {
			if (i == j) continue;
			if (choice % 3) g[i].precedes(g[j], choice % 3 == 2);
			choice /= 3;
		}
		auto holds = [](unsigned a, unsigned b, unsigned rel) {
			return rel % 3 == 0 || (rel % 3 == 1 ? a <= b : a < b);
		};
		unsigned least = 64;
		for (unsigned k = 0; k < 64; ++k) {
			auto a = k/16, b = k/4%4, c = k%4;
			if (a >= lo && b != 1 && c <= hi && holds(a,b,r) && holds(a,c,r/3)
				&& holds(b,a,r/9) && holds(b,c,r/27) && holds(c,a,r/81)
				&& holds(c,b,r/243)) {
				least = k;
				break;
			}
		}
		REQUIRE(least_values(g) == (least < 64));
		if (least == 64) continue;
		CHECK(g[0].range.first == values[least/16]);
		CHECK(g[1].range.first == values[least/4%4]);
		CHECK(g[2].range.first == values[least%4]);
	}
}

TEST_CASE("Amend one parsed module and recheck all writers across the boundary") {
	auto pin = [](const std::string& text) {
		auto parsed = api<node_t>::get_spec_as_written(text);
		REQUIRE(parsed.has_value());
		return tree<node_t>::geth(parsed.value());
	};
	auto allow = pin("always ((o2[t]:bv[3] = {1}:bv[3]) && "
		"(i1[t]:bv[3] >= {4}:bv[3] -> o1[t]:bv[3] = {1}:bv[3])).");
	auto old = pin("always (i1[t]:bv[3] < {4}:bv[3] -> o1[t]:bv[3] = {0}:bv[3]).");
	auto edit = pin("always (i1[t]:bv[3] <= {4}:bv[3] -> o1[t]:bv[3] = {0}:bv[3]).");
	auto copy = pin("always (o1[t]:bv[3] = i1[t]:bv[3]).");
	auto history = pin("always (o3[t]:bv[3] = i1[t-1]:bv[3]).");
	do_gc();
	auto join = [](const trefs& roots) { return plan::compile_conjunction<node_t>(roots); };
	CHECK_FALSE(join({}));
	CHECK_FALSE(join({allow->get(), nullptr}));
	CHECK_FALSE(join({old->get(), copy->get()}));
	CHECK_FALSE(join({history->get(), old->get()}));
	CHECK_FALSE(join(trefs(16385, old->get())));
	auto a = join({allow->get(), old->get()});
	REQUIRE(a);
	CHECK_FALSE(a->disagreement());
	auto b = join({allow->get(), edit->get()});
	REQUIRE(b);
	auto& d = b->disagreement();
	REQUIRE(d);
	CHECK(d->first == 1);
	CHECK(d->second == 2);
	CHECK(d->inputs.at("i1") == bits(4));
	CHECK_FALSE(b->evaluate({{"i1", bits(4)}}));
	auto permuted = join({edit->get(), allow->get()});
	REQUIRE(permuted);
	REQUIRE(permuted->disagreement());
	CHECK(permuted->disagreement()->first == 0);
	CHECK(permuted->disagreement()->second == 2);
	allow.reset();
	old.reset();
	edit.reset();
	do_gc();
	for (size_t v = 0; v < 8; ++v) {
		auto out = a->evaluate({{"i1", bits(v)}});
		REQUIRE(out);
		CHECK(out->at("o1") == bits(v >= 4));
		CHECK(out->at("o2") == bits(1));
	}
}
