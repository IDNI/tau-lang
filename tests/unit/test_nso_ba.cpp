// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// BA-3: dedicated unit tests for nso_ba (boolean_algebras/nso_ba.h), the BA
// operators (&, |, ~, ^, +, is_zero/is_one, ==, !=, <=>, <, <=, >, >=) defined
// directly on tree<node<BAs...>> so that trees themselves satisfy the BA
// interface expected by the solver infrastructure.

#include "test_init.h"
#include "test_bool_only_helpers.h"


TEST_SUITE("nso_ba bf operators") {

	TEST_CASE("and/or/xor/neg dispatch to the bf builders") {
		auto pbf = parse_bf();
		tref x = tau::get("X", pbf).value_or(nullptr);
		tref y = tau::get("Y", pbf).value_or(nullptr);
		REQUIRE(x != nullptr);
		REQUIRE(y != nullptr);

		CHECK( (tau::get(x) & tau::get(y)) == tau::get(tau::build_bf_and(x, y)) );
		CHECK( (tau::get(x) | tau::get(y)) == tau::get(tau::build_bf_or(x, y)) );
		CHECK( (tau::get(x) ^ tau::get(y)) == tau::get(tau::build_bf_xor(x, y)) );
		// operator+ is a synonym for operator^
		CHECK( (tau::get(x) + tau::get(y)) == tau::get(tau::build_bf_xor(x, y)) );
		CHECK( (~tau::get(x)) == tau::get(tau::build_bf_neg(x)) );
	}

	TEST_CASE("zero/one absorption and identity") {
		auto pbf = parse_bf();
		tref x    = tau::get("X", pbf).value_or(nullptr);
		tref zero = tau::get("0", pbf).value_or(nullptr);
		tref one  = tau::get("1", pbf).value_or(nullptr);
		REQUIRE(x != nullptr);
		REQUIRE(zero != nullptr);
		REQUIRE(one != nullptr);

		CHECK( (tau::get(x) & tau::get(zero)) == tau::get(zero) );
		CHECK( (tau::get(x) & tau::get(one))  == tau::get(x) );
		CHECK( (tau::get(x) | tau::get(zero)) == tau::get(x) );
		CHECK( (tau::get(x) | tau::get(one))  == tau::get(one) );
		CHECK( (tau::get(x) ^ tau::get(zero)) == tau::get(x) );
		CHECK( (~tau::get(zero)) == tau::get(one) );
		CHECK( (~tau::get(one))  == tau::get(zero) );
	}

	TEST_CASE("trivial 0/1 folds keep the type whichever side is untyped") {
		const size_t tid = get_ba_type_id<node_t>(
			pack_bool_carrier_type<node_t>());
		REQUIRE(tid != 0);
		const tau& z0 = tau::get_0(0);
		const tau& o0 = tau::get_1(0);
		const tau& zt = tau::get_0(tid);
		const tau& ot = tau::get_1(tid);

		// untyped 0 / 1 against a typed operand: order must not matter
		CHECK( (z0 & ot) == (ot & z0) );
		CHECK( (z0 & ot) == zt );
		CHECK( (o0 | zt) == (zt | o0) );
		CHECK( (o0 | zt) == ot );
		// control: both typed, both orders give the typed constant
		CHECK( (zt & ot) == zt );
		CHECK( (ot & zt) == zt );
		CHECK( (ot | zt) == ot );
		CHECK( (zt | ot) == ot );
	}

	TEST_CASE("is_zero/is_one predicates") {
		auto pbf = parse_bf();
		tref x    = tau::get("X", pbf).value_or(nullptr);
		tref zero = tau::get("0", pbf).value_or(nullptr);
		tref one  = tau::get("1", pbf).value_or(nullptr);

		CHECK( is_zero(tau::get(zero)) );
		CHECK_FALSE( is_one(tau::get(zero)) );
		CHECK( is_one(tau::get(one)) );
		CHECK_FALSE( is_zero(tau::get(one)) );
		// a bare variable is neither the syntactic zero nor one
		CHECK_FALSE( is_zero(tau::get(x)) );
		CHECK_FALSE( is_one(tau::get(x)) );
	}

	TEST_CASE("equality/inequality and bf == bool / bool == bf") {
		auto pbf = parse_bf();
		tref x     = tau::get("X", pbf).value_or(nullptr);
		tref x_dup = tau::get("X", pbf).value_or(nullptr);
		tref y     = tau::get("Y", pbf).value_or(nullptr);
		tref zero  = tau::get("0", pbf).value_or(nullptr);
		tref one   = tau::get("1", pbf).value_or(nullptr);

		CHECK( tau::get(x) == tau::get(x_dup) );
		CHECK( tau::get(x) != tau::get(y) );

		CHECK( tau::get(zero) == false );
		CHECK( false == tau::get(zero) );
		CHECK( tau::get(one) == true );
		CHECK( true == tau::get(one) );
	}

	TEST_CASE("ordering operators are consistent with operator<=>") {
		auto pbf = parse_bf();
		tau lt = tau::get(tau::get("X", pbf).value_or(nullptr));
		tau rt = tau::get(tau::get("Y", pbf).value_or(nullptr));

		CHECK( (lt <=> lt) == std::weak_ordering::equivalent );
		auto cmp = lt <=> rt;
		CHECK( (lt < rt)  == (cmp < 0) );
		CHECK( (lt <= rt) == (cmp <= 0) );
		CHECK( (lt > rt)  == (cmp > 0) );
		CHECK( (lt >= rt) == (cmp >= 0) );
		// exactly one direction should hold since lt != rt
		CHECK( (lt < rt) != (lt > rt) );
	}
}

TEST_SUITE("nso_ba wff operators") {

	// A bf operand meets an equation through the equation's normalised
	// left-hand side; the complement of an equation complements that side.
	TEST_CASE("a bf operand and an equation fold into one equation") {
		auto pbf = parse_bf();
		auto pwff = parse_wff();
		tref x  = tau::get("X", pbf).value_or(nullptr);
		tref eq = tau::get("Y = 0", pwff).value_or(nullptr);
		tref ne = tau::get("Y != 0", pwff).value_or(nullptr);
		REQUIRE(x != nullptr);
		REQUIRE(eq != nullptr);
		REQUIRE(ne != nullptr);
		// the left-hand side the equations normalise to
		tref y = tau::get(norm_equation<node_t>(eq))[0][0].get();
		REQUIRE(y == tau::get(norm_equation<node_t>(ne))[0][0].get());

		CHECK( (tau::get(x) & tau::get(eq))
			== tau::get(tau::build_bf_eq_0(tau::build_bf_and(x, y))) );
		CHECK( (tau::get(x) & tau::get(ne))
			== tau::get(tau::build_bf_neq_0(tau::build_bf_and(x, y))) );
		CHECK( (tau::get(x) | tau::get(eq))
			== tau::get(tau::build_bf_eq_0(tau::build_bf_or(x, y))) );
		CHECK( (tau::get(x) | tau::get(ne))
			== tau::get(tau::build_bf_neq_0(tau::build_bf_or(x, y))) );
		CHECK( (tau::get(x) ^ tau::get(eq))
			== tau::get(tau::build_bf_eq_0(tau::build_bf_xor(x, y))) );
		CHECK( (tau::get(x) ^ tau::get(ne))
			== tau::get(tau::build_bf_neq_0(tau::build_bf_xor(x, y))) );
		CHECK( (~tau::get(eq))
			== tau::get(tau::build_bf_eq_0(tau::build_bf_neg(y))) );
		CHECK( (~tau::get(ne))
			== tau::get(tau::build_bf_neq_0(tau::build_bf_neg(y))) );
	}

	// The fold is commutative: an equation on the left meets a bf on the
	// right exactly as the bf on the left meets the equation.
	TEST_CASE("an equation and a bf operand fold in either order") {
		auto pbf = parse_bf();
		auto pwff = parse_wff();
		tref x  = tau::get("X", pbf).value_or(nullptr);
		tref eq = tau::get("Y = 0", pwff).value_or(nullptr);
		tref ne = tau::get("Y != 0", pwff).value_or(nullptr);
		REQUIRE(x != nullptr);
		REQUIRE(eq != nullptr);
		REQUIRE(ne != nullptr);
		tref y = tau::get(norm_equation<node_t>(eq))[0][0].get();

		CHECK( (tau::get(eq) & tau::get(x))
			== tau::get(tau::build_bf_eq_0(tau::build_bf_and(x, y))) );
		CHECK( (tau::get(ne) & tau::get(x))
			== tau::get(tau::build_bf_neq_0(tau::build_bf_and(x, y))) );
		CHECK( (tau::get(eq) | tau::get(x))
			== tau::get(tau::build_bf_eq_0(tau::build_bf_or(x, y))) );
		CHECK( (tau::get(ne) | tau::get(x))
			== tau::get(tau::build_bf_neq_0(tau::build_bf_or(x, y))) );
		CHECK( (tau::get(eq) ^ tau::get(x))
			== tau::get(tau::build_bf_eq_0(tau::build_bf_xor(x, y))) );
		CHECK( (tau::get(ne) ^ tau::get(x))
			== tau::get(tau::build_bf_neq_0(tau::build_bf_xor(x, y))) );
		// control: two wffs still combine as wffs
		CHECK( (tau::get(eq) & tau::get(ne))
			== tau::get(tau::build_wff_and(eq, ne)) );
	}

	// A bf against a wff that is no (in)equation has no fold. It used to
	// return the left operand in a release build (the assert compiles
	// out), silently dropping the other one; the operators have no error
	// channel, so they now note a pending error and return the left operand.
	TEST_CASE("a bf against a conjunction wff is reported, not dropped silently") {
		auto pbf = parse_bf();
		auto pwff = parse_wff();
		tref x = tau::get("X", pbf).value_or(nullptr);
		tref w = tau::get("Y = 0 && Z = 0", pwff).value_or(nullptr);
		REQUIRE(x != nullptr);
		REQUIRE(w != nullptr);
		REQUIRE(tau::get(w)[0].is(tau::wff_and));

		auto reported = [](auto&& op) {
			(void) take_pending_report();
			op();
			const report rep = take_pending_report();
			return !rep.nodes().empty();
		};
		CHECK( reported([&] { (void) (tau::get(x) & tau::get(w)); }) );
		CHECK( reported([&] { (void) (tau::get(w) & tau::get(x)); }) );
		CHECK( reported([&] { (void) (tau::get(x) | tau::get(w)); }) );
		CHECK( reported([&] { (void) (tau::get(w) | tau::get(x)); }) );
		CHECK( reported([&] { (void) (tau::get(x) ^ tau::get(w)); }) );
		CHECK( reported([&] { (void) (tau::get(w) ^ tau::get(x)); }) );
		// the left operand is returned, and a fold reports nothing
		CHECK( (tau::get(x) & tau::get(w)) == tau::get(x) );
		(void) take_pending_report();
		CHECK( !reported([&] { (void) (tau::get(x) & tau::get(x)); }) );
	}

	TEST_CASE("and/or/xor/neg on wff T/F constants") {
		tref t = tau::_T();
		tref f = tau::_F();

		CHECK( (tau::get(t) & tau::get(f)) == tau::get(f) );
		CHECK( (tau::get(t) | tau::get(f)) == tau::get(t) );
		CHECK( (tau::get(t) ^ tau::get(f)) == tau::get(t) );
		CHECK( (tau::get(t) ^ tau::get(t)) == tau::get(f) );
		CHECK( (~tau::get(t)) == tau::get(f) );
		CHECK( (~tau::get(f)) == tau::get(t) );

		CHECK( is_one(tau::get(t)) );
		CHECK( is_zero(tau::get(f)) );
		CHECK( tau::get(t) == true );
		CHECK( tau::get(f) == false );
	}

	// Compiled only outside a debug build, where the assert is compiled
	// out and the fallback return is the real, observable behavior.
#ifndef DEBUG
	TEST_CASE("mixing bf and wff operands falls back to the left operand "
	          "(nso_ba wrong types)") {
		auto pbf = parse_bf();
		tref x = tau::get("X", pbf).value_or(nullptr);
		tref t = tau::_T();

		CHECK( (tau::get(x) & tau::get(t)) == tau::get(x) );
		CHECK( (tau::get(x) | tau::get(t)) == tau::get(x) );
		CHECK( (tau::get(x) ^ tau::get(t)) == tau::get(x) );
	}
#endif

#ifdef DEBUG
#if defined(_WIN32) || defined(__EMSCRIPTEN__)
	constexpr bool has_fork_death_check = false;
#else
	constexpr bool has_fork_death_check = true;
#endif

	// A debug build's assert turns a mismatched call into a real abort;
	// only a fork can observe that without killing the whole test process.
	TEST_CASE("mixing bf and wff operands aborts (nso_ba wrong types)"
	          * doctest::skip(!has_fork_death_check)) {
#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
		auto pbf = parse_bf();
		tref x = tau::get("X", pbf).value_or(nullptr);
		tref t = tau::_T();

		CHECK( dies_by_sigabrt([&]{ tau::get(x) & tau::get(t); }) );
		CHECK( dies_by_sigabrt([&]{ tau::get(x) | tau::get(t); }) );
		CHECK( dies_by_sigabrt([&]{ tau::get(x) ^ tau::get(t); }) );
#endif
	}
#endif
}
