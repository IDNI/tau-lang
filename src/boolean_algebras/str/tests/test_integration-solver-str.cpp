// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include <map>

#include "test_init.h"
#include "test_tau_helpers.h"
#ifdef DEBUG // in release it is included with tau.h
#	include "solver.h"
#endif
#include "test_integration-solver_helper.h"

namespace {

size_t str_type() { return ba_type_id<str_ba, node_t>(); }

using values = std::map<std::string, std::string>;

// The string solve gives each variable of the system; empty when it finds
// no solution.
values model(const std::string& system) {
	tref form = get_nso_rr<node_t>(tau::get(system).value_or(nullptr))
		.value().main->get();
	solver_options options = {
		.splitter_one = node_t::ba::splitter_one(
			get_ba_type_tree<node_t>(str_type())),
		.mode = solver_mode::general
	};
	values out;
	auto s = solve<node_t>(form, options);
	if (!s.has_value()) return out;
	for (const auto& [var, value] : s.value()) {
		const auto& c = tau::get(value)[0];
		REQUIRE( c.is_ba_constant() );
		const auto v = c.get_ba_constant();
		const std::string* one = std::get<str_ba>(v).single();
		REQUIRE( one );
		out[tau::get(untype<node_t>(tau::get(var).first())).to_str()] = *one;
	}
	return out;
}

// The first three strings a solution makes up.
const std::string made_up_0, made_up_1(1, '\0'), made_up_2(1, '\1');

// A formula without free variables, decided.
bool holds(const std::string& sentence) {
	tref form = get_nso_rr<node_t>(tau::get(sentence).value_or(nullptr))
		.value().main->get();
	auto n = normalize_non_temp<node_t>(form);
	REQUIRE( n.has_value() );
	const auto& t = tau::get(n.value());
	const bool decided = t.equals_T() || t.equals_F();
	REQUIRE( decided );
	return t.equals_T();
}

} // namespace

// Each value follows from the rule: the least string the other values allow,
// the variables in the order of their names.
TEST_SUITE("solve") {
	TEST_CASE("equalities pass a literal on") {
		CHECK( model("x:str = { \"a\" }:str.") == values{ { "x", "a" } } );
		CHECK( model("x:str = y:str && y = { \"a\" }:str.")
			== values{ { "x", "a" }, { "y", "a" } } );
	}
	TEST_CASE("different strings are found") {
		CHECK( model("x:str != y:str.")
			== values{ { "x", made_up_0 }, { "y", made_up_1 } } );
		CHECK( model("x:str != y:str && y != z:str && x != z.")
			== values{ { "x", made_up_0 }, { "y", made_up_1 }, { "z", made_up_2 } } );
		CHECK( model("x:str != y:str && y != z:str.")
			== values{ { "x", made_up_0 }, { "y", made_up_1 }, { "z", made_up_0 } } );
	}
	TEST_CASE("a literal is avoided") {
		CHECK( model("x:str != { \"\" }:str.") == values{ { "x", made_up_1 } } );
		CHECK( model("x:str = y:str && y != { \"\" }:str.")
			== values{ { "x", made_up_1 }, { "y", made_up_1 } } );
		CHECK( model("x:str != { \"a\" }:str.")
			== values{ { "x", made_up_0 } } );
	}
	TEST_CASE("no solution") {
		CHECK( model("x:str != x.").empty() );
		CHECK( model("x:str = { \"a\" }:str && x = { \"b\" }:str.").empty() );
		CHECK( model("x:str = y:str && y = z:str && x != z.").empty() );
		CHECK( model("x:str = y:str && x = { \"a\" }:str "
			"&& y != { \"a\" }:str.").empty() );
	}
	TEST_CASE("a disjunction is solved by one of its parts") {
		auto m = model("(x:str = { \"a\" }:str && x != { \"a\" }:str) "
			"|| x = { \"b\" }:str.");
		CHECK( m == values{ { "x", "b" } } );
	}
}

TEST_SUITE("quantifiers") {
	TEST_CASE("there is always another string") {
		CHECK( holds("all x:str all y:str ex z:str (z != x && z != y).") );
		CHECK_FALSE( holds("ex x:str all y:str x = y.") );
		CHECK_FALSE( holds("ex x:str ex y:str all z:str (z = x || z = y).") );
		CHECK( holds("ex x:str (x != { \"\" }:str && x != { #x00 }:str).") );
	}
	TEST_CASE("equality is an equivalence") {
		CHECK( holds("all x:str all y:str all z:str "
			"((x = y && y = z) -> x = z).") );
		CHECK_FALSE( holds("all x:str all y:str all z:str "
			"((x != y && y != z) -> x != z).") );
	}
	TEST_CASE("different literals are different") {
		CHECK( holds("{ \"a\" }:str != { \"b\" }:str.") );
		CHECK( holds("{ \"a\" }:str = { #x61 }:str.") );
		CHECK_FALSE( holds(
			"ex x:str (x = { \"a\" }:str && x = { \"b\" }:str).") );
	}
}
