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

// In minimum and maximum mode a search that keeps no extreme candidate asks
// the formula for any solution. When one exists and a path was left
// undecided, that path may hold the extreme: the answer is its error, never
// the "no minimum solution was found" of a search that decided every path.
TEST_SUITE("the answer of a search without a candidate") {

	using found_t = std::optional<result<solution<node_t>>>;
	using undecided_t = std::optional<result<std::optional<solution<node_t>>>>;

	found_t some_solution() {
		found_t f;
		f.emplace(solution<node_t>());
		return f;
	}
	undecided_t an_undecided_path() {
		undecided_t u;
		u.emplace();
		u->error(code::solver_error, "a path of the test was not decided");
		return u;
	}

	TEST_CASE("an undecided path answers before the extreme not found") {
		for (solver_mode mode : { solver_mode::minimum,
			solver_mode::maximum })
		{
			result<solution<node_t>> r;
			auto a = answer_without_candidate<node_t>(r, mode,
				some_solution(), an_undecided_path());
			REQUIRE_FALSE( a.has_value() );
			CHECK( report_has_code(a.report(), code::solver_error) );
			CHECK_FALSE( report_has_code(a.report(), code::unsat) );
			// no "Solutions exist, but no ... solution was found"
			CHECK_FALSE( no_extreme_reason(a.report()).has_value() );
		}
	}

	// A path is undecided only with an error: one without is Tau's fault.
	TEST_CASE("an undecided path without an error is an internal error") {
		result<solution<node_t>> r;
		undecided_t u;
		u.emplace();
		auto a = answer_without_candidate<node_t>(r, solver_mode::general,
			found_t{}, std::move(u));
		REQUIRE_FALSE( a.has_value() );
		CHECK( report_has_code(a.report(), code::internal_error) );
		CHECK_FALSE( report_has_code(a.report(), code::solver_error) );
	}

	// Control: with every path decided, the answer stays "not found".
	TEST_CASE("every path decided keeps the extreme not found") {
		result<solution<node_t>> r;
		auto a = answer_without_candidate<node_t>(r, solver_mode::minimum,
			some_solution(), undecided_t{});
		REQUIRE_FALSE( a.has_value() );
		auto reason = no_extreme_reason(a.report());
		CHECK( reason.has_value() );
		CHECK_FALSE( no_extreme_proven(a.report()) );
	}

	// Control: no solution at all is unsat, an undecided path or not.
	TEST_CASE("a formula without solutions stays unsat") {
		for (bool with_undecided : { false, true }) {
			result<solution<node_t>> r;
			found_t none;
			none.emplace();
			none->error(code::unsat,
				idni::tau_lang::messages::no_solution_found);
			auto a = answer_without_candidate<node_t>(r,
				solver_mode::maximum, std::move(none),
				with_undecided ? an_undecided_path() : undecided_t{});
			REQUIRE_FALSE( a.has_value() );
			CHECK( report_fails_only_with(a.report(), code::unsat) );
		}
	}
}
