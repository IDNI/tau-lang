// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"
#include "parser_helper.h"

#include "boolean_algebras/bv/heuristics/bv_widening.h"
#include <utility>

// The library computes bitvector arithmetic without overflow by default
// (bv_widening is true), and under it a constant operation whose exact
// result does not fit the operands' width is not folded: the node stays
// for the widening to compute (test_bv_ba_hooks.cpp has those cases). The
// cases of this file are the folds of modular arithmetic, so the binary
// starts with widening off; the default itself is checked below.
static const bool library_default_widening = std::exchange(bv_widening, false);

TEST_CASE("the library computes bitvector arithmetic without overflow by default") {
	CHECK(library_default_widening);
}


TEST_SUITE("bv operator hooks:intermediate cases") {
	// --- Intermediate value tests for all operators ---

	// Addition
	TEST_CASE("addition intermediate values") {
		CHECK(tau::get("{10}:bv[8] + {20}:bv[8]", parse_opts_bf).value_or(nullptr) == tau::get("{30}:bv[8]", parse_opts_bf).value_or(nullptr));
		CHECK(tau::get("{100}:bv[8] + {155}:bv[8]", parse_opts_bf).value_or(nullptr) == tau::get("{255}:bv[8]", parse_opts_bf).value_or(nullptr));
		CHECK(tau::get("{200}:bv[8] + {100}:bv[8]", parse_opts_bf).value_or(nullptr) == tau::get("{44}:bv[8]", parse_opts_bf).value_or(nullptr)); // 300 mod 256 = 44
	}

	// Bitwise operators on two constants intern as the value, not as a
	// symbolic term of the algebra (GitHub #120).
	TEST_CASE("bitwise constant folds intern as values") {
		CHECK(tau::get("{1}:bv[8] ^ {3}:bv[8]", parse_opts_bf).value_or(nullptr) == tau::get("{2}:bv[8]", parse_opts_bf).value_or(nullptr));
		CHECK(tau::get("{1}:bv[8] | {2}:bv[8]", parse_opts_bf).value_or(nullptr) == tau::get("{3}:bv[8]", parse_opts_bf).value_or(nullptr));
		CHECK(tau::get("{7}:bv[8] & {5}:bv[8]", parse_opts_bf).value_or(nullptr) == tau::get("{5}:bv[8]", parse_opts_bf).value_or(nullptr));
		CHECK(tau::get("{215}:bv[8] ^ {24}:bv[8] ^ {53}:bv[8] ^ {55}:bv[8]", parse_opts_bf).value_or(nullptr) == tau::get("{205}:bv[8]", parse_opts_bf).value_or(nullptr));
	}

	// Subtraction
	TEST_CASE("subtraction intermediate values") {
		CHECK(tau::get("{50}:bv[8] - {20}:bv[8]", parse_opts_bf).value_or(nullptr) == tau::get("{30}:bv[8]", parse_opts_bf).value_or(nullptr));
		CHECK(tau::get("{20}:bv[8] - {50}:bv[8]", parse_opts_bf).value_or(nullptr) == tau::get("{226}:bv[8]", parse_opts_bf).value_or(nullptr)); // wrap
		CHECK(tau::get("{100}:bv[8] - {44}:bv[8]", parse_opts_bf).value_or(nullptr) == tau::get("{56}:bv[8]", parse_opts_bf).value_or(nullptr));
	}

	// Multiplication
	TEST_CASE("multiplication intermediate values") {
		CHECK(tau::get("{10}:bv[8] * {20}:bv[8]", parse_opts_bf).value_or(nullptr) == tau::get("{200}:bv[8]", parse_opts_bf).value_or(nullptr));
		CHECK(tau::get("{15}:bv[8] * {17}:bv[8]", parse_opts_bf).value_or(nullptr) == tau::get("{255}:bv[8]", parse_opts_bf).value_or(nullptr));
		CHECK(tau::get("{100}:bv[8] * {3}:bv[8]", parse_opts_bf).value_or(nullptr) == tau::get("{44}:bv[8]", parse_opts_bf).value_or(nullptr)); // 300 mod 256 = 44
	}

	// Division
	TEST_CASE("division intermediate values") {
		CHECK(tau::get("{100}:bv[8] / {10}:bv[8]", parse_opts_bf).value_or(nullptr) == tau::get("{10}:bv[8]", parse_opts_bf).value_or(nullptr));
		CHECK(tau::get("{200}:bv[8] / {15}:bv[8]", parse_opts_bf).value_or(nullptr) == tau::get("{13}:bv[8]", parse_opts_bf).value_or(nullptr));
		CHECK(tau::get("{44}:bv[8] / {2}:bv[8]", parse_opts_bf).value_or(nullptr) == tau::get("{22}:bv[8]", parse_opts_bf).value_or(nullptr));
	}

	// Modulo
	TEST_CASE("modulo intermediate values") {
		CHECK(tau::get("{100}:bv[8] % {15}:bv[8]", parse_opts_bf).value_or(nullptr) == tau::get("{10}:bv[8]", parse_opts_bf).value_or(nullptr));
		CHECK(tau::get("{200}:bv[8] % {17}:bv[8]", parse_opts_bf).value_or(nullptr) == tau::get("{13}:bv[8]", parse_opts_bf).value_or(nullptr));
		CHECK(tau::get("{44}:bv[8] % {7}:bv[8]", parse_opts_bf).value_or(nullptr) == tau::get("{2}:bv[8]", parse_opts_bf).value_or(nullptr));
	}

	// Shift right
	TEST_CASE("shift right intermediate values") {
		CHECK(tau::get("{128}:bv[8] >> {1}:bv[8]", parse_opts_bf).value_or(nullptr) == tau::get("{64}:bv[8]", parse_opts_bf).value_or(nullptr));
		CHECK(tau::get("{255}:bv[8] >> {4}:bv[8]", parse_opts_bf).value_or(nullptr) == tau::get("{15}:bv[8]", parse_opts_bf).value_or(nullptr));
		CHECK(tau::get("{44}:bv[8] >> {2}:bv[8]", parse_opts_bf).value_or(nullptr) == tau::get("{11}:bv[8]", parse_opts_bf).value_or(nullptr));
	}

	// Shift left
	TEST_CASE("shift left intermediate values") {
		CHECK(tau::get("{2}:bv[8] << {3}:bv[8]", parse_opts_bf).value_or(nullptr) == tau::get("{16}:bv[8]", parse_opts_bf).value_or(nullptr));
		CHECK(tau::get("{15}:bv[8] << {2}:bv[8]", parse_opts_bf).value_or(nullptr) == tau::get("{60}:bv[8]", parse_opts_bf).value_or(nullptr));
		CHECK(tau::get("{44}:bv[8] << {1}:bv[8]", parse_opts_bf).value_or(nullptr) == tau::get("{88}:bv[8]", parse_opts_bf).value_or(nullptr));
	}
}

TEST_SUITE("bv operator hooks:corner cases") {
	// --- Corner tests for all operators ---

	// --- Division corner cases ---
	TEST_CASE("division 0 / 0") {
		tref src = tau::get("{0}:bv[8] / {0}:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("1:bv[8]", parse_opts_bf).value_or(nullptr); // <- top element 1111....
		CHECK(src == expected);
	}

	TEST_CASE("division 1 / 0") {
		tref src = tau::get("{1}:bv[8] / {0}:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("1:bv[8]", parse_opts_bf).value_or(nullptr); // <- top element 1111....
		CHECK(src == expected);
	}

	TEST_CASE("division 0 / 1") {
		tref src = tau::get("{0}:bv[8] / {1}:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("0:bv[8]", parse_opts_bf).value_or(nullptr);
		CHECK(src == expected);
	}

	TEST_CASE("division X / 1") {
		tref src = tau::get("{42}:bv[8] / {1}:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("{42}:bv[8]", parse_opts_bf).value_or(nullptr);
		CHECK(src == expected);
	}

	// Addition tests
	TEST_CASE("bv addition: 0 + 0 = 0") {
		auto fm = normalize_test_tau("G(o1[t]:bv[8] = {0}:bv[8] + {0}:bv[8]).");
		CHECK(fm != nullptr);
	}

	TEST_CASE("bv addition: constants") {
		auto fm = normalize_test_tau(
			"G(o1[t]:bv[8] = {1}:bv[8] + {1}:bv[8]).");
		CHECK(fm != nullptr);
	}

	// Subtraction tests
	TEST_CASE("bv subtraction: 1 - 0 = 1") {
		auto fm = normalize_test_tau(
			"G(o1[t]:bv[8] = {1}:bv[8] - {0}:bv[8]).");
		CHECK(fm != nullptr);
	}

	TEST_CASE("bv subtraction: 1 - 1 = 0") {
		auto fm = normalize_test_tau(
			"G(o1[t]:bv[8] = {1}:bv[8] - {1}:bv[8]).");
		CHECK(fm != nullptr);
	}

	// Multiplication tests
	TEST_CASE("bv multiplication: 1 * 0 = 0") {
		auto fm = normalize_test_tau(
			"G(o1[t]:bv[8] = {1}:bv[8] * {0}:bv[8]).");
		CHECK(fm != nullptr);
	}

	TEST_CASE("bv multiplication: 2 * 3") {
		auto fm = normalize_test_tau(
			"G(o1[t]:bv[8] = {2}:bv[8] * {3}:bv[8]).");
		CHECK(fm != nullptr);
	}

	// Shift right tests
	TEST_CASE("bv shift right: 8 >> 1 = 4") {
		auto fm = normalize_test_tau(
			"G(o1[t]:bv[8] = {8}:bv[8] >> {1}:bv[8]).");
		CHECK(fm != nullptr);
	}

	// Shift left tests
	TEST_CASE("bv shift left: 1 << 1 = 2") {
		auto fm = normalize_test_tau(
			"G(o1[t]:bv[8] = {1}:bv[8] << {1}:bv[8]).");
		CHECK(fm != nullptr);
	}

	TEST_CASE("division X / X") {
		tref src = tau::get("{77}:bv[8] / {77}:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("{1}:bv[8]", parse_opts_bf).value_or(nullptr); // <- 1 (not top element)
		CHECK(src == expected);
	}

	TEST_CASE("division symbolic X / X") {
		tref src = tau::get("X:bv[8] / X:bv[8]", parse_opts_bf).value_or(nullptr);
		tref folded = tau::get("{1}:bv[8]", parse_opts_bf).value_or(nullptr); // <- must stay unevaluated (bvudiv(0,0) = all_ones)
		CHECK(src != nullptr);
		CHECK(src != folded);
	}

	// --- Modulo corner cases ---
	TEST_CASE("modulo 0 % 0") {
		tref src = tau::get("{0}:bv[8] % {0}:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("0:bv[8]", parse_opts_bf).value_or(nullptr); // <- same element (not bottom element)
		CHECK(src == expected);
	}

	TEST_CASE("modulo 1 % 0") {
		tref src = tau::get("{1}:bv[8] % {0}:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("{1}:bv[8]", parse_opts_bf).value_or(nullptr); // <- same element (not bottom element)
		CHECK(src == expected);
	}

	TEST_CASE("modulo top % 0") {
		tref src = tau::get("1:bv[8] % 0:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("1:bv[8]", parse_opts_bf).value_or(nullptr); // <- top element 1111....
		CHECK(src == expected);
	}

	TEST_CASE("modulo 0 % 1") {
		tref src = tau::get("{0}:bv[8] % {1}:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("0:bv[8]", parse_opts_bf).value_or(nullptr);
		CHECK(src == expected);
	}

	TEST_CASE("modulo X % 1") {
		tref src = tau::get("{99}:bv[8] % {1}:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("0:bv[8]", parse_opts_bf).value_or(nullptr);
		CHECK(src == expected);
	}

	TEST_CASE("modulo X % X") {
		tref src = tau::get("{77}:bv[8] % {77}:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("0:bv[8]", parse_opts_bf).value_or(nullptr);
		CHECK(src == expected);
	}

	// --- Addition corner cases ---
	TEST_CASE("addition 0 + 0") {
		tref src = tau::get("{0}:bv[8] + {0}:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("0:bv[8]", parse_opts_bf).value_or(nullptr);
		CHECK(src == expected);
	}

	TEST_CASE("addition 0 + X") {
		tref src = tau::get("{0}:bv[8] + {55}:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("{55}:bv[8]", parse_opts_bf).value_or(nullptr);
		CHECK(src == expected);
	}

	TEST_CASE("addition X + 0") {
		tref src = tau::get("{99}:bv[8] + {0}:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("{99}:bv[8]", parse_opts_bf).value_or(nullptr);
		CHECK(src == expected);
	}

	TEST_CASE("addition 1 + 1") {
		tref src = tau::get("{1}:bv[8] + {1}:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("{2}:bv[8]", parse_opts_bf).value_or(nullptr);
		CHECK(src == expected);
	}

	TEST_CASE("addition X + 1") {
		tref src = tau::get("{42}:bv[8] + {1}:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("{43}:bv[8]", parse_opts_bf).value_or(nullptr);
		CHECK(src == expected);
	}

	TEST_CASE("addition 1 + X") {
		tref src = tau::get("{1}:bv[8] + {42}:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("{43}:bv[8]", parse_opts_bf).value_or(nullptr);
		CHECK(src == expected);
	}

	// --- Subtraction corner cases ---
	TEST_CASE("subtraction 0 - 0") {
		tref src = tau::get("{0}:bv[8] - {0}:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("0:bv[8]", parse_opts_bf).value_or(nullptr);
		CHECK(src == expected);
	}

	TEST_CASE("subtraction 0 - X") {
		tref src = tau::get("{0}:bv[8] - {5}:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("{251}:bv[8]", parse_opts_bf).value_or(nullptr); // 256-5=251 (wrap)
		CHECK(src == expected);
	}

	TEST_CASE("subtraction X - 0") {
		tref src = tau::get("{77}:bv[8] - {0}:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("{77}:bv[8]", parse_opts_bf).value_or(nullptr);
		CHECK(src == expected);
	}

	TEST_CASE("subtraction 1 - 1") {
		tref src = tau::get("{1}:bv[8] - {1}:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("0:bv[8]", parse_opts_bf).value_or(nullptr);
		CHECK(src == expected);
	}

	TEST_CASE("subtraction X - 1") {
		tref src = tau::get("{42}:bv[8] - {1}:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("{41}:bv[8]", parse_opts_bf).value_or(nullptr);
		CHECK(src == expected);
	}

	TEST_CASE("subtraction 1 - X") {
		tref src = tau::get("{1}:bv[8] - {42}:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("{215}:bv[8]", parse_opts_bf).value_or(nullptr); // 1-42 mod 256 = 215
		CHECK(src == expected);
	}

	TEST_CASE("subtraction X - X") {
		tref src = tau::get("{77}:bv[8] - {77}:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("0:bv[8]", parse_opts_bf).value_or(nullptr);
		CHECK(src == expected);
	}

	// --- Multiplication corner cases ---
	TEST_CASE("multiplication 0 * 0") {
		tref src = tau::get("{0}:bv[8] * {0}:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("0:bv[8]", parse_opts_bf).value_or(nullptr);
		CHECK(src == expected);
	}

	TEST_CASE("multiplication 0 * X") {
		tref src = tau::get("{0}:bv[8] * {99}:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("0:bv[8]", parse_opts_bf).value_or(nullptr);
		CHECK(src == expected);
	}

	TEST_CASE("multiplication X * 0") {
		tref src = tau::get("{99}:bv[8] * {0}:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("0:bv[8]", parse_opts_bf).value_or(nullptr);
		CHECK(src == expected);
	}

	TEST_CASE("multiplication 1 * 1") {
		tref src = tau::get("{1}:bv[8] * {1}:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("{1}:bv[8]", parse_opts_bf).value_or(nullptr);
		CHECK(src == expected);
	}

	TEST_CASE("multiplication X * 1") {
		tref src = tau::get("{42}:bv[8] * {1}:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("{42}:bv[8]", parse_opts_bf).value_or(nullptr);
		CHECK(src == expected);
	}

	TEST_CASE("multiplication 1 * X") {
		tref src = tau::get("{1}:bv[8] * {42}:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("{42}:bv[8]", parse_opts_bf).value_or(nullptr);
		CHECK(src == expected);
	}

	// --- Shift right corner cases ---
	TEST_CASE("shift right by 0") {
		tref src = tau::get("{128}:bv[8] >> {0}:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("{128}:bv[8]", parse_opts_bf).value_or(nullptr);
		CHECK(src == expected);
	}

	TEST_CASE("shift right by width") {
		tref src = tau::get("{255}:bv[8] >> {8}:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("0:bv[8]", parse_opts_bf).value_or(nullptr);
		CHECK(src == expected);
	}

	TEST_CASE("shift right by more than width") {
		tref src = tau::get("{255}:bv[8] >> {12}:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("0:bv[8]", parse_opts_bf).value_or(nullptr);
		CHECK(src == expected);
	}

	// --- Shift left corner cases ---
	TEST_CASE("shift left by 0") {
		tref src = tau::get("{1}:bv[8] << {0}:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("{1}:bv[8]", parse_opts_bf).value_or(nullptr);
		CHECK(src == expected);
	}

	TEST_CASE("shift left by width") {
		tref src = tau::get("{1}:bv[8] << {8}:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("0:bv[8]", parse_opts_bf).value_or(nullptr);
		CHECK(src == expected);
	}

	TEST_CASE("shift left by more than width") {
		tref src = tau::get("{1}:bv[8] << {12}:bv[8]", parse_opts_bf).value_or(nullptr);
		tref expected = tau::get("0:bv[8]", parse_opts_bf).value_or(nullptr);
		CHECK(src == expected);
	}
}
// Shifting zero gives zero whatever the shift amount.
TEST_SUITE("bv operator hooks:zero shifted") {

	TEST_CASE("0 >> X and 0 << X are 0 for a symbolic X") {
		const size_t bv8 = bv_type_id<node_t>(8);
		tref zero = tau::_0(bv8);
		tref x = tau::build_bf_variable("x", bv8);
		CHECK( tau::build_bf_shr(zero, x) == zero );
		CHECK( tau::build_bf_shl(zero, x) == zero );
	}
}

// A symbol hook that cannot read a constant's width leaves the symbol as it
// is: the tree under construction never receives a null node.
TEST_SUITE("bv operator hooks:unreadable width") {

	TEST_CASE("each arithmetic hook returns the symbol unchanged") {
		tref bare = tau::get(tau::typed,
			tau::get(node_t(tau::type, dict("bv"))));
		const size_t id = ba_types<node_t>::id(bare);
		REQUIRE( is_bv_type_family<node_t>(id) );
		REQUIRE( !get_bv_width<node_t>(id).has_value() );
		typename node_t::constant v = { make_bitvector_value(8, 5) };
		use_hooks_guard<node_t> hooks_off(false);
		tref c = tau::build_bf_ba_constant(v, id);
		tref one = tau::build_bf_t_type(id);
		auto unchanged = [](tref symbol, tref (*hook)(tref)) {
			return hook(symbol) == symbol;
		};
		CHECK( unchanged(tau::build_bf_add(one, c), term_add<node_t>) );
		CHECK( unchanged(tau::build_bf_sub(one, c), term_sub<node_t>) );
		CHECK( unchanged(tau::build_bf_mul(one, c), term_mul<node_t>) );
		CHECK( unchanged(tau::build_bf_div(one, c), term_div<node_t>) );
		CHECK( unchanged(tau::build_bf_mod(one, c), term_mod<node_t>) );
		CHECK( unchanged(tau::build_bf_shr(one, c), term_shr<node_t>) );
		CHECK( unchanged(tau::build_bf_shl(one, c), term_shl<node_t>) );
	}
}
