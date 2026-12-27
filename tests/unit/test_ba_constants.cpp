// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_Bool_helpers.h"

TEST_SUITE("Bool BA") {
	TEST_CASE("Bool") {
		tref t_ref = tau::get_ba_constant(Bool(true),  bool_type());
		tref f_ref = tau::get_ba_constant(Bool(false), bool_type());
		size_t t = tau::get(t_ref).get_ba_constant_id();
		size_t f = tau::get(f_ref).get_ba_constant_id();
		// an id follows the order the pool met its constants in: compare
		// the constants, not the ids
		CHECK( t != f );
		auto ct = bac::get(t);
		auto cf = bac::get(f);
		REQUIRE( ct.has_value() );
		REQUIRE( cf.has_value() );
		CHECK( ct.value() != cf.value() );
		CHECK( ct.value() == variant<bv, Bool>(Bool(true)) );
		CHECK( ct.value() != variant<bv, Bool>(Bool(false)) );
		CHECK( cf.value() == variant<bv, Bool>(Bool(false)) );
		CHECK( cf.value() != variant<bv, Bool>(Bool(true)) );
	}
}

struct ba_constants_fixture {
	tref true_binding, false_binding;

	ba_constants_fixture() :

	true_binding( tau::get_ba_constant(Bool(true),  bool_type())),
	false_binding(tau::get_ba_constant(Bool(false), bool_type()))

	{}
};

TEST_SUITE("constants from factory") {

	TEST_CASE_FIXTURE(ba_constants_fixture,
		"a constant of a type the pack does not have is refused for "
		"that type")
	{
		auto r = tau::get("{ some_source_code } : nonbool.");
		CHECK( r.has_error() );
		std::stringstream ss;
		ss << r.report();
		CHECK( ss.str().find("the type nonbool is not one of")
			!= std::string::npos );
	}
}

namespace idni::tau_lang {

struct sbf_ba_Bool_constants_fixture {
	sbf_ba _0, _1, _1_and_1, _0_and_1, _0_and_0,
			_1_or_1, _0_or_1, _0_or_0;
	sbf_ba sbf_t, sbf_f;
	template <typename BA>
	BA get_sbf_Bool(const std::string& src, const std::string&) {
		if (auto opt = parse_sbf<bv, sbf_ba>(src); opt.has_value())
			return std::get<BA>(opt.value().first);
		assert(false);
		return BA();
	}
	sbf_ba_Bool_constants_fixture() {
		sbf_t = bdd_handle<Bool>::htrue;
		sbf_f = bdd_handle<Bool>::hfalse;
		_0       = get_sbf_Bool<sbf_ba>("0", "sbf");
		_1       = get_sbf_Bool<sbf_ba>("1", "sbf");
		_1_and_1 = get_sbf_Bool<sbf_ba>("1&1", "sbf");
		_0_and_1 = get_sbf_Bool<sbf_ba>("0&1", "sbf");
		_0_and_0 = get_sbf_Bool<sbf_ba>("0&0", "sbf");
		_1_or_1  = get_sbf_Bool<sbf_ba>("1|1", "sbf");
		_0_or_1  = get_sbf_Bool<sbf_ba>("0|1", "sbf");
		_0_or_0  = get_sbf_Bool<sbf_ba>("0|0", "sbf");
	}
};

} // namespace idni::tau_lang

TEST_SUITE("sbf_ba and Bool BAs") {
	TEST_CASE_FIXTURE(sbf_ba_Bool_constants_fixture, "sbf_ba, Bool") {
		using node = node<bv, sbf_ba, Bool>;
		using tau = tree<node>;
		using bac = ba_constants<node>;

		// bool_type<node>() (not the test helper's bool_type()): the helper
		// builds the type tree in tree<node<bv, Bool>>, a different
		// instantiation whose trefs are foreign to this test's tree<node>.
		tref t_ref = tau::get_ba_constant(Bool(true),  bool_type<node>());
		tref f_ref = tau::get_ba_constant(Bool(false), bool_type<node>());
		size_t t = tau::get(t_ref).get_ba_constant_id();
		size_t f = tau::get(f_ref).get_ba_constant_id();
		CHECK( t != f );
		auto ct = bac::get(t);
		auto cf = bac::get(f);
		REQUIRE( ct.has_value() );
		REQUIRE( cf.has_value() );
		CHECK( ct.value() != cf.value() );
		CHECK( ct.value() == variant<bv, sbf_ba, Bool>(Bool(true)) );
		CHECK( ct.value() != variant<bv, sbf_ba, Bool>(Bool(false)) );
		CHECK( cf.value() == variant<bv, sbf_ba, Bool>(Bool(false)) );
		CHECK( cf.value() != variant<bv, sbf_ba, Bool>(Bool(true)) );

		t_ref = tau::get_ba_constant(sbf_t, sbf_type<node>());
		f_ref = tau::get_ba_constant(sbf_f, sbf_type<node>());
		t = tau::get(t_ref).get_ba_constant_id();
		f = tau::get(f_ref).get_ba_constant_id();
		CHECK( t != f );
		auto ct2 = bac::get(t);
		auto cf2 = bac::get(f);
		REQUIRE( ct2.has_value() );
		REQUIRE( cf2.has_value() );
		CHECK( ct2.value() != cf2.value() );
		CHECK( ct2.value() == variant<bv, sbf_ba, Bool>(sbf_t) );
		CHECK( ct2.value() != variant<bv, sbf_ba, Bool>(sbf_f) );
		CHECK( cf2.value() == variant<bv, sbf_ba, Bool>(sbf_f) );
		CHECK( cf2.value() != variant<bv, sbf_ba, Bool>(sbf_t) );
	}
}

TEST_SUITE("ba_constants pooling") {
	// Regression guard for the pooled-lookup fast path: repeated get of
	// the same (constant, type) must return the identical pooled tref and
	// id, whatever lookup structure backs the pool.
	TEST_CASE("repeated get returns the pooled tref with a stable id") {
		tref a = tau::get_ba_constant(Bool(true), bool_type());
		size_t id_a = tau::get(a).get_ba_constant_id();
		tref b = tau::get_ba_constant(Bool(true), bool_type());
		CHECK( a == b );
		CHECK( tau::get(b).get_ba_constant_id() == id_a );
		auto ca = bac::get(id_a);
		REQUIRE( ca.has_value() );
		CHECK( ca.value() == variant<bv, Bool>(Bool(true)) );
	}
}

TEST_SUITE("the text of a value") {
	// A statement is not tried as a term first (read_tau_constant).
	TEST_CASE("a = outside braces, quoted texts and comments makes a statement") {
		for (const char* text : { "G (o1[t]:sbf = 0)", "o1[0] != i1[0]",
			"{ {x}:sbf = 0 }:tau = o1[t]", "a <= b", "f(x) := x. f(1) = 1",
			"o1[t] = \"a\"", "# a\no1[0] = 0" })
				CHECK_MESSAGE( is_statement(text), text );
		for (const char* text : { "", "1", "F.", "{ always o1[t] = 0 }:tau",
			"{ G (o1[t] = 0) }:tau | { T }:tau'", "{ \"} = {\" }:str",
			"\"a = b\"", "{ T }:tau # a = b", "{ a = b", "G p" })
				CHECK_MESSAGE( !is_statement(text), text );
	}
}
