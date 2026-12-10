// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md
//
// Mixed-BA solver tests: formulas combine constraints from two distinct
// Boolean algebras via wff_and (&&), exercising the solver's ability to find
// solutions across heterogeneous BA-typed sub-formulas.  Single-equation
// APIs (find_solution, solve_system) cannot mix BA types in one equation;
// only the top-level solve() with &&-connected typed sub-formulas is tested.

#include "test_init.h"
#include "test_tau_helpers.h"
#ifdef DEBUG // in release it is included with tau.h
#	include "solver.h"
#endif
#include "test_integration-solver_helper.h"


TEST_SUITE("solve") {

	bool test_solve(const std::string& system, const solver_options& options) {
		return ::test_solve(system, options);
	}
	bool test_solve(const std::string& system, const tref type = tau_type<node_t>()) {
		return ::test_solve(system, type);
	}
	bool test_no_solution(const std::string& system, const tref type = tau_type<node_t>()) {
		return ::test_no_solution(system, type);
	}

	TEST_CASE("qint + qlt: {[0, 1)}:qint x != 0 && {0}:qlt < y:qlt && y < {1}:qlt") {
		const char* system = "{[0, 1)}:qint x != 0 && {0}:qlt < y:qlt && y < {1}:qlt.";
		CHECK( test_solve(system) );
	}

	TEST_CASE("hsb + qint: {x[0] < 0}:hsb a != 0 && {[0, 1)}:qint b != 0") {
		const char* system = "{x[0] < 0}:hsb a != 0 && {[0, 1)}:qint b != 0.";
		CHECK( test_solve(system) );
	}

	TEST_CASE("qlt + hsb: {0}:qlt < x:qlt && x < {1}:qlt && {x[0] < 0}:hsb a != 0") {
		const char* system = "{0}:qlt < x:qlt && x < {1}:qlt && {x[0] < 0}:hsb a != 0.";
		CHECK( test_solve(system) );
	}

	TEST_CASE("qint + qlt + hsb: three independent typed constraints") {
		const char* system = "{[0, 1)}:qint x != 0 && {0}:qlt < y:qlt && y < {1}:qlt && {x[0] < 0}:hsb a != 0.";
		CHECK( test_solve(system) );
	}

	TEST_CASE("unsatisfiable: qint x = 0 && qint x != 0 (mixed system)") {
		const char* system = "{[0, 1)}:qint x = 0 && {0}:qlt < y:qlt && y < {1}:qlt && {[0, 1)}:qint x != 0.";
		CHECK( test_no_solution(system) );
	}
}

// The point solver of a type whose variables are points is asked only for
// such a type, and its model is checked against every atom. A type without a
// point solver, or a model that misses an atom, is a fault of Tau's, not a
// question left undecided: the answer is an internal error, never UNKNOWN.
TEST_SUITE("verified point solver") {

	TEST_CASE("a type without a point solver is an internal error") {
		// tau is a Boolean algebra, whose solve never asks for points
		inequality_system<node_t> sys;
		sys.insert(get_nso_rr<node_t>(tau::get("x : tau != 0.")
			.value_or(nullptr)).value().main->get());
		solver_options options;
		options.type_id = ba_types<node_t>::id(tau_type<node_t>());
		auto sol = omcat_solve_verified<node_t>(sys, options);
		REQUIRE( !sol.has_value() );
		CHECK( report_has_code(sol.report(), code::internal_error) );
		CHECK( !report_has_code(sol.report(), code::solver_error) );
	}
}
