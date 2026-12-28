// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// hoa_label: the one reader of HOA edge labels and the folds over it. Every
// consumer (parse_hoa, the game reader, the ABA oracle, minimisation, code
// generation) reads a label here, so the folds and the cubes must agree
// on every label and every reader must refuse the same texts.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "ltl_aba.h"

#include <random>

using namespace idni::tau_lang;
using hoa_label::kind;

namespace {

// The label @p g printed back fully parenthesised, to pin its structure.
std::string shape(const std::string& g) {
	auto e = hoa_label::read(g);
	REQUIRE(e.has_value());
	return hoa_label::fold<std::string>(*e,
		[](const hoa_label::node& n, std::vector<std::string>& v)
			-> std::string
	{
		switch (n.k) {
		case kind::tt:   return "t";
		case kind::ff:   return "f";
		case kind::ap:   return std::to_string(n.ap);
		case kind::neg:  return "!" + v[n.lhs];
		case kind::conj: return "(" + v[n.lhs] + "&" + v[n.rhs] + ")";
		case kind::disj: return "(" + v[n.lhs] + "|" + v[n.rhs] + ")";
		}
		return "?";
	});
}

bool value(const hoa_label::expr& e, size_t bits) {
	return hoa_label::eval(e, [&](size_t ap) { return (bits >> ap) & 1; });
}

using cubes = std::vector<hoa_label::cube>;

// The cubes of a label in the order they come.
cubes cubes_of(const hoa_label::expr& e) {
	cubes out;
	hoa_label::for_each_cube(e, [&](const hoa_label::cube& c) {
		return out.push_back(c), true; });
	return out;
}

bool some_holds(const cubes& d, size_t bits) {
	return std::ranges::any_of(d, [bits](const hoa_label::cube& c) {
		return std::ranges::all_of(c, [bits](const auto& l) {
			return (((bits >> l.first) & 1) != 0) == l.second; }); });
}

// A random label over @p n APs, @p depth levels deep, with blanks.
std::string random_label(std::mt19937& g, size_t n, int depth) {
	std::uniform_int_distribution<int> pick(0, depth > 0 ? 6 : 2);
	switch (pick(g)) {
	case 0: return std::to_string(g() % n);
	case 1: return "!" + std::to_string(g() % n);
	case 2: return g() % 2 ? "t" : "f";
	case 3: return "!" + random_label(g, n, depth - 1);
	case 4: return random_label(g, n, depth - 1) + " & "
		+ random_label(g, n, depth - 1);
	case 5: return random_label(g, n, depth - 1) + "|"
		+ random_label(g, n, depth - 1);
	default: return "(" + random_label(g, n, depth - 1) + ")";
	}
}

} // namespace

TEST_SUITE("hoa_label") {

	TEST_CASE("[HL-01] ! binds before &, & before |, and both group left") {
		CHECK(shape("0") == "0");
		CHECK(shape("!0&1") == "(!0&1)");
		CHECK(shape("0&1|2") == "((0&1)|2)");
		CHECK(shape("0|1&2") == "(0|(1&2))");
		CHECK(shape("0&1&2") == "((0&1)&2)");
		CHECK(shape("0|1|2") == "((0|1)|2)");
		CHECK(shape("!(0|1)&2") == "(!(0|1)&2)");
		CHECK(shape("!!0") == "!!0");
		CHECK(shape("!t | f") == "(!t|f)");
		CHECK(shape("(((0)))") == "0");
	}

	TEST_CASE("[HL-02] blanks are free and an empty label is t") {
		CHECK(shape(" \t0 &\t!1 | ( 2 ) ") == "((0&!1)|2)");
		CHECK(shape("") == "t");
		CHECK(shape("  \t ") == "t");
	}

	TEST_CASE("[HL-03] text that is not a label is refused") {
		for (const char* g : { "0&", "&0", "0|", "|0", "!", "0!", "0 1",
			"(0", "0)", "()", "(0|1))", "!(0", "x", "0&x", "T", "-1",
			"0 & & 1", "[0]", "1234567890", "0 (1)", ")(" })
		{
			CAPTURE(g);
			CHECK_FALSE(hoa_label::read(g).has_value());
		}
		CHECK(hoa_label::read("123456789").has_value());
	}

	TEST_CASE("[HL-04] a deep label reads without recursion") {
		const size_t depth = 200000;
		std::string nested = std::string(depth, '(') + "0"
			+ std::string(depth, ')');
		auto e = hoa_label::read(nested);
		REQUIRE(e.has_value());
		CHECK(value(*e, 1));
		std::string negs = std::string(depth, '!') + "0";
		auto n = hoa_label::read(negs);
		REQUIRE(n.has_value());
		CHECK(value(*n, 1)); // an even number of negations
		const cubes d = cubes_of(*n);
		CHECK(some_holds(d, 1));
		CHECK_FALSE(some_holds(d, 0));
	}

	TEST_CASE("[HL-05] ap_bound is one past the largest index") {
		CHECK(hoa_label::ap_bound(*hoa_label::read("t")) == 0);
		CHECK(hoa_label::ap_bound(*hoa_label::read("0")) == 1);
		CHECK(hoa_label::ap_bound(*hoa_label::read("3 & !7 | 1")) == 8);
	}

	TEST_CASE("[HL-06] eval, the cubes and truth table agree on every label") {
		std::mt19937 g(20261026);
		const size_t n = 5;
		for (int k = 0; k < 400; ++k) {
			std::string text = random_label(g, n, 4);
			CAPTURE(text);
			auto e = hoa_label::read(text);
			REQUIRE(e.has_value());
			const cubes d = cubes_of(*e);
			auto t = strategy_minimize_detail::guard_table(text, n);
			REQUIRE(t.has_value());
			for (size_t bits = 0; bits < (size_t{ 1 } << n); ++bits) {
				CAPTURE(bits);
				bool v = value(*e, bits);
				CHECK(some_holds(d, bits) == v);
				CHECK((((*t)[bits / 64] >> (bits % 64)) & 1) == v);
			}
		}
	}

	TEST_CASE("[HL-06b] the cubes of a nested label") {
		auto e = hoa_label::read("(0 | 1) & !(2 & 0) & (!1 | 2)");
		REQUIRE(e.has_value());
		const cubes d = cubes_of(*e);
		for (size_t bits = 0; bits < 8; ++bits) {
			CAPTURE(bits);
			CHECK(some_holds(d, bits) == value(*e, bits));
		}
		// (0|1) & (!2|!0) & (!1|2): 0&!1&!2 and 1&2&!0 are what is left
		CHECK(d.size() == 2);
		// a disjunction of disjunctions: the cubes in the order written
		const cubes o = cubes_of(*hoa_label::read("(0 | 1) | (2 | 3)"));
		REQUIRE(o.size() == 4);
		for (size_t k = 0; k < 4; ++k)
			CHECK(o[k] == hoa_label::cube{ { k, true } });
	}

	// The rows of a program and the literals of a game stand in the order
	// of the cubes, so the order is part of what is asked for.
	TEST_CASE("[HL-06c] the cubes come in the order written, until one ends "
		"the walk")
	{
		const auto e = *hoa_label::read("(0 | 1) & (3 | 2)");
		const cubes all{ { { 0, true }, { 3, true } },
			{ { 0, true }, { 2, true } }, { { 1, true }, { 3, true } },
			{ { 1, true }, { 2, true } } };
		CHECK(cubes_of(e) == all);
		cubes seen;
		CHECK_FALSE(hoa_label::for_each_cube(e, [&](const auto& c) {
			return seen.push_back(c), seen.size() < 2; }));
		CHECK(seen == cubes(all.begin(), all.begin() + 2));
	}

	// Each of the 39 factors between (0|1) and !0&!1 has two sides, none of
	// which mends the contradiction.
	TEST_CASE("[HL-06d] a contradiction ends every cube that holds it") {
		std::string text = "(0|1)";
		for (size_t ap = 2; ap < 80; ap += 2) text += "&("
			+ std::to_string(ap) + "|" + std::to_string(ap + 1) + ")";
		CHECK(cubes_of(*hoa_label::read(text + "&!0&!1")).empty());
	}

	TEST_CASE("[HL-06e] no cube is read past literals that are dead") {
		cubes seen;
		CHECK(hoa_label::for_each_cube(*hoa_label::read("(0|1) & (2|3)"),
			[&](const auto& c) { return seen.push_back(c), true; },
			[](const auto& c) { return c.contains(0) || c.contains(3); }));
		CHECK(seen == cubes{ { { 1, true }, { 2, true } } });
	}

	TEST_CASE("[HL-07] the readers refuse the same texts") {
		for (const char* g : { "0&", "(0", "x", "0 1", "!" }) {
			CAPTURE(g);
			CHECK_FALSE(hoa_label::read(g).has_value());
			CHECK_FALSE(strategy_minimize_detail::guard_table(g, 2)
				.has_value());
		}
	}

	TEST_CASE("[HL-08] sum_of_products keeps the products as written") {
		auto sop = [](const std::string& g) {
			auto e = hoa_label::read(g);
			REQUIRE(e.has_value());
			return hoa_label::sum_of_products(*e);
		};
		auto p = sop("0&!1 | !t & 2 | f");
		REQUIRE(p.has_value());
		REQUIRE(p->size() == 3);
		std::vector<std::string> texts;
		for (const auto& product : *p) {
			std::string s;
			for (const auto& l : product)
				s += (s.empty() ? "" : "&") + l.str();
			texts.push_back(s);
		}
		CHECK(texts == std::vector<std::string>{ "0&!1", "!t&2", "f" });
		CHECK(sop("t").has_value());
		CHECK_FALSE(sop("!(0|1)").has_value());
		CHECK_FALSE(sop("(0|1)&2").has_value());
		CHECK_FALSE(sop("!!0").has_value());
	}
}

TEST_SUITE("hoa_label in parse_hoa") {

	const std::string head =
		"HOA: v1\nStates: 1\nStart: 0\nAP: 2 \"p0\" \"p1\"\n"
		"acc-name: all\nAcceptance: 0 t\n--BODY--\nState: 0\n";

	TEST_CASE("[HL-10] every label shape reaches the automaton") {
		for (const char* g : { "t", "!t", "!(0 | 1)", "(0|1) & !1",
			"0&!1 | !0&1", "" })
		{
			CAPTURE(g);
			auto r = parse_hoa(head + "[" + g + "] 0\n--END--\n");
			REQUIRE(r.has_value());
			REQUIRE(r.value().edges[0].size() == 1);
			CHECK(r.value().edges[0][0].guard_label == g);
		}
	}

	TEST_CASE("[HL-11] a label that is not one, or names an AP outside "
	          "the table, refuses the automaton") {
		for (const char* g : { "0&", "(0", "x", "2", "0 & 5",
			"99999999999" })
		{
			CAPTURE(g);
			CHECK(parse_hoa(head + "[" + g + "] 0\n--END--\n")
				.has_error());
		}
	}
}
