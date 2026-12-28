// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Exercises the generic, descriptor-driven dispatcher over the smallest
// descriptor-complete pack, `node<tau_ba<sbf_ba>, sbf_ba>`. This file needs
// only sbf and tau, so it builds and runs in every pack that has them; the
// checks over the full converted-BA pack live in
// test_ba_descriptor_pack_full.cpp, which needs every algebra.
//
// The explicit instantiations below are the substance -- they force every
// member of the generic dispatcher and the descriptor-driven constant parser
// to compile and link for a descriptor-complete pack.
//
// The plugin template (src/boolean_algebras/_template) and the out-of-tree
// example (tests/external_ba) are checked here too, each in a pack beside
// sbf, so a change of the descriptor contract they no longer meet fails to
// compile in every build.

#include "test_init.h"
#include "tau.h"
#include "boolean_algebras/_template/my_ba.h"
#include "external_ba/ext_ba.h"
#define TAU_FIXTURE_TAU_SBF
#include "fixture_packs.h"

namespace idni::tau_lang {

using mini_node = node<tau_ba<sbf_ba>, sbf_ba>;
using mini_dispatcher = base_ba_dispatcher<tau_ba<sbf_ba>, sbf_ba>;

static_assert(assert_pack_descriptors_complete<mini_node>(),
	"sbf/tau descriptors incomplete for the minimal pack");

template struct base_ba_dispatcher<tau_ba<sbf_ba>, sbf_ba>;
template result<typename mini_node::constant_with_type>
ba_constants<mini_node>::get(const std::string&, tref, const std::string);

using template_node = node<my_ba, sbf_ba>;
using template_dispatcher = base_ba_dispatcher<my_ba, sbf_ba>;

static_assert(assert_pack_descriptors_complete<template_node>(),
	"the plugin template's descriptor is incomplete");
template struct base_ba_dispatcher<my_ba, sbf_ba>;

static_assert(assert_pack_descriptors_complete<node<ext_ba, sbf_ba>>(),
	"the out-of-tree example's descriptor is incomplete");

// The out-of-tree example declares no splitter that parts anything: it
// passes as two-element, which the minterm solver then reads 1 as the one
// atom of. The plugin template must now take exactly one elimination row,
// and its placeholder row is atomless, so it is not two-element.
static_assert(ba_two_element_v<node<ext_ba, sbf_ba>, ext_ba>);
static_assert(ba_descriptor<my_ba, template_node>::atomless
	&& !ba_two_element_v<template_node, my_ba>);
static_assert(!ba_has_literal_incomplete<template_node, my_ba>
	&& !ba_has_constant_form<template_node, my_ba>
	&& !ba_has_options<template_node, my_ba>);

} // namespace idni::tau_lang

TEST_SUITE("configuration") {

	TEST_CASE("bdd_init") {
		bdd_init<Bool>();
	}
}

TEST_SUITE("generic dispatcher over a descriptor-complete pack") {

	TEST_CASE("types() folds the descriptors in pack order") {
		CHECK( mini_dispatcher::types()
			== std::vector<std::string>{ "tau", "sbf" } );
	}

	TEST_CASE("type_names() spells the descriptors' names in pack order") {
		constexpr auto names = mini_dispatcher::type_names();
		CHECK( names.size() == 2 );
		CHECK( names[0] == "tau" );
		CHECK( names[1] == "sbf" );
	}

	TEST_CASE("default_type() resolves by descriptor priority") {
		tref t = mini_dispatcher::default_type();
		REQUIRE(t != nullptr);
		CHECK( ba_descriptor<tau_ba<sbf_ba>, mini_node>::matches_type(t) );
	}

	TEST_CASE("one() and zero() give the literals of the type's owner") {
		tref sbf_t = ba_descriptor<sbf_ba, mini_node>::type_tree();
		tref tau_t = ba_descriptor<tau_ba<sbf_ba>, mini_node>::type_tree();
		CHECK( mini_dispatcher::one(sbf_t).value() == "1" );
		CHECK( mini_dispatcher::zero(sbf_t).value() == "0" );
		CHECK( mini_dispatcher::one(tau_t).value() == "T" );
		CHECK( mini_dispatcher::zero(tau_t).value() == "F" );
	}

	TEST_CASE("a type no BA owns gives the literals of the Boolean carrier") {
		tref untyped = untyped_type<mini_node>();
		CHECK( mini_dispatcher::one(untyped).value() == "1" );
		CHECK( mini_dispatcher::zero(untyped).value() == "0" );
	}

	TEST_CASE("splitter_one() asks the owner of the type alone") {
		CHECK( mini_dispatcher::splitter_one(
			ba_descriptor<sbf_ba, mini_node>::type_tree()) != nullptr );
		CHECK( mini_dispatcher::splitter_one(untyped_type<mini_node>())
			== nullptr );
	}

	TEST_CASE("simplify_symbol() and simplify_term() keep an sbf term") {
		tref c = ba_descriptor<sbf_ba, mini_node>::splitter_one(nullptr);
		REQUIRE(c != nullptr);
		CHECK( mini_dispatcher::simplify_symbol(c) == c );
		auto t = mini_dispatcher::simplify_term(c);
		REQUIRE( t.has_value() );
		CHECK( t.value() == c );
	}
}

TEST_SUITE("the Bool descriptor over the minimal pack") {

	TEST_CASE("is_one, is_zero, normalize and simplify_term answer for Bool") {
		using D = ba_descriptor<Bool, mini_node>;
		CHECK( D::is_one(Bool(true)).value() );
		CHECK( !D::is_one(Bool(false)).value() );
		CHECK( D::is_zero(Bool(false)).value() );
		CHECK( !D::is_zero(Bool(true)).value() );
		CHECK( D::normalize(Bool(true)).value().is_one() );
		CHECK( D::normalize(Bool(false)).value().is_zero() );
		CHECK( D::simplify_term(nullptr).value() == nullptr );
	}

	TEST_CASE("a Bool prints as 1 or 0") {
		std::ostringstream os;
		os << Bool(true) << Bool(false);
		CHECK( os.str() == "10" );
	}
}

TEST_SUITE("Bool constants and the constant source text") {

	using bool_node = node<Bool>;

	TEST_CASE("a Bool literal parses to its value, another text is an error") {
		using D = ba_descriptor<Bool, bool_node>;
		for (const char* src : { "0", "false", "F" }) {
			auto c = D::parse(src, nullptr);
			REQUIRE( c.has_value() );
			CHECK( std::get<Bool>(c.value().first).is_zero() );
		}
		for (const char* src : { "1", "true", "T" }) {
			auto c = D::parse(src, nullptr);
			REQUIRE( c.has_value() );
			CHECK( std::get<Bool>(c.value().first).is_one() );
		}
		CHECK( D::parse("maybe", nullptr).has_error() );
	}

	TEST_CASE("a BA without a splitter splits an element into itself") {
		auto s = base_ba_dispatcher<Bool>::splitter(
			std::variant<Bool>{ Bool(true) }, splitter_type::upper);
		REQUIRE( s.has_value() );
		CHECK( std::get<Bool>(s.value()).is_one() );
	}

	TEST_CASE("the source of a constant loses its braces, blanks and quotes") {
		CHECK( strip_ba_constant_source(" { a b } ") == "a b" );
		CHECK( strip_ba_constant_source("{ \"a b\" }", true) == "a b" );
		CHECK( strip_ba_constant_source("{ 'a b' }", true) == "a b" );
		CHECK( strip_ba_constant_source("{ 'a b' }") == "'a b'" );
	}

	TEST_CASE("the source of a constant keeps braces and quotes that do not pair") {
		// the first brace closes before the end: two groups, not one
		CHECK( strip_ba_constant_source("{a} and {b}") == "{a} and {b}" );
		CHECK( strip_ba_constant_source(" { {a} and {b} } ") == "{a} and {b}" );
		CHECK( strip_ba_constant_source("\"a\" and \"b\"", true)
			== "\"a\" and \"b\"" );
		CHECK( strip_ba_constant_source("'a' or 'b'", true) == "'a' or 'b'" );
		// control: a pair that does enclose the text goes, nested braces stay
		CHECK( strip_ba_constant_source("{ {a b} }") == "{a b}" );
		CHECK( strip_ba_constant_source("\"a \\\" b\"", true) == "a \\\" b" );
	}
}

TEST_SUITE("the plugin template beside sbf") {

	using D = ba_descriptor<my_ba, template_node>;

	TEST_CASE("value operations wrap a value and preserve a failed split") {
		using ops = ba_value_operations<my_ba,
			[](const my_ba& x) { return x; },
			[](const my_ba& x, splitter_type st) {
				result<my_ba> r;
				if (st == splitter_type::upper)
					return r.with_error(code::internal_error, "upper split failed");
				return r.with_value(x);
			}>;
		CHECK( ops::normalize(my_ba{true}).value() == my_ba{true} );
		auto s = ops::splitter(my_ba{true}, splitter_type::upper);
		CHECK_FALSE( s.has_value() );
		CHECK( s.has_error() );
		std::ostringstream os;
		s.print(os);
		CHECK( os.str().find("upper split failed") != std::string::npos );
	}

	TEST_CASE("parses its literals and refuses another text") {
		auto one = D::parse("1", D::type_tree());
		REQUIRE( one.has_value() );
		CHECK( std::get<my_ba>(one.value().first) == my_ba{ true } );
		CHECK( D::parse("2", D::type_tree()).has_error() );
		CHECK( template_dispatcher::one(D::type_tree()).value() == "1" );
		CHECK( template_dispatcher::zero(D::type_tree()).value() == "0" );
	}

	// splitter_one asks the owner of the type alone: a two-element algebra
	// declares none, and sbf's is not asked in its place.
	TEST_CASE("the owner of the type answers splitter_one, even without one") {
		CHECK( template_dispatcher::splitter_one(D::type_tree()) == nullptr );
		CHECK( template_dispatcher::splitter_one(
			ba_descriptor<sbf_ba, template_node>::type_tree()) != nullptr );
	}
}
