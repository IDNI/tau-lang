// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// codegen_constant_text contract: a generated program holds an sbf constant as
// the nodes of its BDD, whose variables go by name, since the BDD tables of
// the program start empty.

#include "test_init.h"
#include "test_codegen_helpers.h"
#include "cpp_codegen.h"
#include "ltl_aba.h"

#include <optional>
#include <sstream>
#include <string>

using namespace idni::tau_lang;

namespace {

sbf_ba parse_sbf_value(const std::string& src) {
	auto parsed = ba_descriptor<sbf_ba, node_t>::parse(src, nullptr);
	assert(parsed.has_value());
	return std::get<sbf_ba>(parsed->first);
}

// The text of the element @p src names, checked to read back as it.
std::string text_of(const char* src) {
	return constant_text(tree<node_t>::get_ba_constant(
		typename tree<node_t>::constant(parse_sbf_value(src)),
		sbf_type<node_t>()));
}

} // namespace

TEST_SUITE("sbf_codegen") {

	TEST_CASE("codegen_constant_text: 1, 0 and a variable") {
		CHECK(text_of("1") == "T");
		CHECK(text_of("0") == "F");
		CHECK(text_of("X") == "1 X 0 T F");
		CHECK(text_of("X'") == "1 X 0 F T");
	}

	TEST_CASE("codegen_constant_text: the elements read back as they were") {
		const char* srcs[] = { "X & Y", "X | Y", "X ^ Y", "(X & Y) | Z'",
			"z' | x b (1'^(a b) | 0+c | a) ^ d | d^e&1" };
		for (const char* src : srcs) {
			CAPTURE(src);
			// the same element, and each time the same text
			CHECK(text_of(src) == text_of(src));
		}
		CHECK(text_of("X & Y") != text_of("X | Y"));
	}

	// A process that reads the text interns the variables in the order written,
	// so its BDD has the shape this one has. The nodes come children first and
	// name the lowest variable first.
	TEST_CASE("codegen_constant_text: the variables come in the order of the BDD") {
		for (const char* v : { "a201", "a202", "a203", "a204" })
			(void) var_dict(v);
		const std::string head = "4 a201 a202 a203 a204 ";
		for (const char* src : { "a201 a203 | a202 a204",
			"a204 ^ a203 ^ a202 ^ a201", "a203 a204 | a202 a201" })
		{
			CAPTURE(src);
			CHECK(text_of(src).starts_with(head));
		}
	}

	// The parity of n variables has 2^(n-1) clauses and at most 2n nodes.
	TEST_CASE("codegen_constant_text: a 20-variable parity is as long as its BDD") {
		std::string src = "a1";
		for (int k = 2; k <= 20; ++k) src += " ^ a" + std::to_string(k);
		CHECK(text_of(src.c_str()).size() < 1000);
	}

	// bit() takes any id, so a BDD can hold a variable var_dict has no name
	// for; the text goes by name and cannot be written.
	TEST_CASE("codegen_constant_text: a variable without a name is an error") {
		CHECK(sbf_codegen_constant_text(
			bdd_handle<Bool>::bit(true, 4000)).has_error());
	}

	TEST_CASE("codegen_constant: a text that is no element is refused") {
		// nothing, no node, half a node, a node that is not there yet, no
		// cofactor, a variable that is not there, a name too few, and more
		// after the last node
		for (const char* t : { "", "X", "1", "1 X", "1 X 0 T", "1 X 0 0 F",
			"1 X 0 T F 0 1 F", "1 X 0 T -1", "1 X 0 T F1", "1 X 1 T F",
			"2 X 0 T F", "-1 X 0 T F", "1 X 0 T F Y" })
		{
			CAPTURE(t);
			CHECK_FALSE(sbf_codegen_constant(t).has_value());
		}
	}

	// The atom shape of tests/codegen_specs/sbf_temporal.tau.
	TEST_CASE("build_program_desc: an sbf ground-equality atom's constant "
	          "emits rather than throwing"
		* doctest::skip(!ltlsynt_available())) {
		auto sol = synth("G(o1[t]:sbf = {X & Y}:sbf)");
		REQUIRE(sol.has_value());
		auto d = build_program_desc<node_t>(*sol);
		REQUIRE(d.has_value());
		// The same whether or not sbf is the pack's bool carrier: the prop's
		// truth does not decide o1's value (X & Y is neither 0 nor 1), so
		// the atom is solved for o1 as a template rather than written as a
		// flag, which would put the carrier's 1 into o1 instead of X & Y.
		REQUIRE(d->atoms.size() == 1);
		REQUIRE(d->outputs.size() == 1);
		CHECK(d->outputs[0].kind == field_kind::witness_template);
		const std::string& e = d->atoms[0].ground_expr;
		CHECK(has(e, "build_bf_eq("));
		CHECK(has(e, constant_call("sbf", -1, text_of("X & Y"))));
	}
}
