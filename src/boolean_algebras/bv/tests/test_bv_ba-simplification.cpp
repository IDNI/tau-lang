// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"

#include "boolean_algebras/bv/bv_ba.h"
#include "integration/parser_helper.h"

TEST_SUITE("bv to tau tree translation") {

	TEST_CASE("1") {
		const char* sample = "(ex x x = { 1 }:bv[16]) && { 16 } : bv[7] - { 8 } = h && asdf' = j+k:bv[4] || !(j = i)";
		tref src = parse_wff_or_fail(sample);
		// tau::get(src).print_tree(std::cout << "parse tree: ") << "\n";
		subtree_map<node_t, bv> vars, free_vars;
		bv bv_tree = bv_eval_node<node_t>(src, vars, free_vars).value();
		tref tau_tree = cvc5_tree_to_tau_tree<node_t>(bv_tree);
		CHECK(tau::get(src).to_str() == tau::get(tau_tree).to_str());
	}
}

TEST_SUITE("bv division hook") {

	TEST_CASE("{0} / {0} is top") {
		CHECK(tau::get("{0}:bv[8] / {0}:bv[8]", parse_opts_bf).value_or(nullptr)
			== tau::get("1:bv[8]", parse_opts_bf).value_or(nullptr)); // <- top element 1111....
	}

	TEST_CASE("non-zero {c} / {c} is 1") {
		CHECK(tau::get("{42}:bv[8] / {42}:bv[8]", parse_opts_bf).value_or(nullptr)
			== tau::get("{1}:bv[8]", parse_opts_bf).value_or(nullptr)); // <- 1 (not top element)
	}
}

TEST_SUITE("bv modulo hook") {

	TEST_CASE("1 % 0 is top") {
		CHECK(tau::get("1:bv[8] % 0:bv[8]", parse_opts_bf).value_or(nullptr)
			== tau::get("1:bv[8]", parse_opts_bf).value_or(nullptr)); // <- top element 1111....
	}
}

TEST_SUITE("bv subtraction hook") {
	TEST_CASE("literal subtraction wraps at the carrier width") {
		for (auto width : { 7u, 256u, 257u, 4096u }) {
			auto type = bv_type_id<node_t>(width);
			auto literal = [type](const bv& x) {
				return tau::build_bf_ba_constant(x, type);
			};
			auto a = make_bitvector_value(width, 2);
			auto b = make_bitvector_value(width, 5);
			for (int i = 0; i < 2; ++i) {
				auto expected = normalize_bv(make_bitvector_sub(a, b));
				CHECK(tau::build_bf_sub(literal(a), literal(b)) == literal(expected));
				std::swap(a, b);
			}
		}
	}
}

TEST_CASE("bv literal extremes include the high partial digit") {
	for (auto w : { 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 256u, 257u, 4096u }) {
		auto zero = make_bitvector_bottom_elem(w);
		auto top = make_bitvector_top_elem(w);
		CHECK(is_bv_syntactic_zero(zero));
		CHECK_FALSE(is_bv_syntactic_one(zero));
		CHECK(is_bv_syntactic_one(top));
		CHECK_FALSE(is_bv_syntactic_zero(top));
		auto low = make_bitvector_value(w, "0" + std::string(w - 1, '1'), 2);
		CHECK_FALSE(is_bv_syntactic_one(low));
	}
}
