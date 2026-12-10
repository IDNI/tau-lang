// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"
#ifdef DEBUG // in release it is included with tau.h
#	include "solver.h"
#endif
#include "test_integration-solver_helper.h"


// A qlt variable is a point and a qlt constant a set of points: `c & x = 0`
// says that x lies outside c, `c & x != 0` that it lies in c. solve answers
// with one point per variable, and no solution when no points satisfy the
// system.
TEST_SUITE("points") {

	bool test_solve(const std::string& system) {
		return ::test_solve(system, qlt_type<node_t>());
	}
	bool test_no_solution(const std::string& system) {
		return ::test_no_solution(system, qlt_type<node_t>());
	}

	// The model of system, each value spelled as its point; empty when
	// solve finds none.
	std::map<std::string, std::string> points(const std::string& system) {
		tref form = get_nso_rr<node_t>(tau::get(system).value_or(nullptr))
			.value().main->get();
		solver_options options = {
			.splitter_one = node_t::ba::splitter_one(qlt_type<node_t>()),
			.mode = solver_mode::general
		};
		std::map<std::string, std::string> out;
		auto s = solve<node_t>(form, options);
		if (!s.has_value()) return out;
		for (const auto& [var, value] : s.value()) {
			const auto& c = tau::get(value)[0];
			REQUIRE( c.is_ba_constant() );
			const auto v = c.get_ba_constant();
			const qlt& q = std::get<qlt>(v);
			REQUIRE( q.pieces.size() == 1 );
			REQUIRE( q.pieces[0].lo.val == q.pieces[0].hi.val );
			out[tau::get(var).to_str()] = q.pieces[0].lo.val.to_string();
		}
		return out;
	}

	TEST_CASE("one var: {(0, 1)}:qlt x = 0.") {
		CHECK( test_solve("{(0, 1)}:qlt x = 0.") );
		CHECK( points("{(0, 1)}:qlt x = 0.")
			== std::map<std::string, std::string>{ { "x", "0" } } );
	}

	TEST_CASE("two vars: {(0, 1)}:qlt x | {[1, 2)}:qlt y = 0.") {
		CHECK( test_solve("{(0, 1)}:qlt x | {[1, 2)}:qlt y = 0.") );
	}

	TEST_CASE("complement: {(0, 1)}:qlt x | {(0, 1)}:qlt' y = 0.") {
		CHECK( test_solve("{(0, 1)}:qlt x | {(0, 1)}:qlt' y = 0.") );
		CHECK( points("{(0, 1)}:qlt x | {(0, 1)}:qlt' y = 0.")
			== std::map<std::string, std::string>{
				{ "x", "0" }, { "y", "1/2" } } );
	}

	// x would lie in (0, 1) and outside it.
	TEST_CASE("{(0, 1)}:qlt x != 0 && {(0, 1)}:qlt' x != 0.") {
		CHECK( test_no_solution("{(0, 1)}:qlt x != 0 && {(0, 1)}:qlt' x != 0.") );
	}

	TEST_CASE("{(0, 1)}:qlt x != 0 && {[1, 2)}:qlt y != 0.") {
		CHECK( test_solve("{(0, 1)}:qlt x != 0 && {[1, 2)}:qlt y != 0.") );
		CHECK( points("{(0, 1)}:qlt x != 0 && {[1, 2)}:qlt y != 0.")
			== std::map<std::string, std::string>{
				{ "x", "1/2" }, { "y", "1" } } );
	}

	TEST_CASE("x : qlt != {0}:qlt && x : qlt != {1}:qlt.") {
		CHECK( test_solve("x : qlt != {0}:qlt && x : qlt != {1}:qlt.") );
	}

	TEST_CASE("{(0, 1)}:qlt x = 0 && {(0, 1)}:qlt' x != 0.") {
		CHECK( test_solve("{(0, 1)}:qlt x = 0 && {(0, 1)}:qlt' x != 0.") );
	}

	TEST_CASE("{(0, 1)}:qlt x | {(0, 1)}:qlt y = 0 && {[1, 2)}:qlt y != 0.") {
		CHECK( test_solve(
			"{(0, 1)}:qlt x | {(0, 1)}:qlt y = 0 && {[1, 2)}:qlt y != 0.") );
	}

	// For points x & y' = 0 says x = y, so x & y' | x' & y, the symmetric
	// difference of {x} and {y}, is 0: no proper inclusion exists.
	TEST_CASE("x : qlt & y' = 0 is x = y") {
		CHECK( test_no_solution("x : qlt & (y : qlt)' = 0 && "
			"x : qlt & (y : qlt)' | (x : qlt)' & y : qlt != 0.") );
		CHECK( test_solve("x : qlt & (y : qlt)' = 0 && y : qlt > {2}:qlt.") );
	}

	// No point is the empty set, the whole order or an interval.
	TEST_CASE("x : qlt = c needs c to be one point") {
		CHECK( points("x : qlt != 0 && x : qlt' != 0.")
			== std::map<std::string, std::string>{ { "x", "0" } } );
		CHECK( test_no_solution("x : qlt = {[0, 1]}:qlt.") );
		CHECK( points("x : qlt = {1/2}:qlt.")
			== std::map<std::string, std::string>{ { "x", "1/2" } } );
	}

	// x is 3 and the interval [2, 4] holds other points.
	TEST_CASE("membership against a point and an interval") {
		CHECK( test_no_solution("{3}:qlt & x : qlt != 0 && "
			"{[2, 4]}:qlt & x : qlt' = 0.") );
		CHECK( points("{3}:qlt & x : qlt != 0 && {[2, 4]}:qlt & x : qlt' != 0.")
			== std::map<std::string, std::string>{ { "x", "3" } } );
	}

	TEST_CASE("order and membership between two variables") {
		CHECK( points("x : qlt < y : qlt && {[0, 1]}:qlt & y : qlt != 0 "
			"&& x : qlt != {0}:qlt.")
			== std::map<std::string, std::string>{
				{ "x", "-1" }, { "y", "0" } } );
		CHECK( test_no_solution("x : qlt > y : qlt && {[0, 1]}:qlt & x : qlt != 0 "
			"&& {[2, 3]}:qlt & y : qlt != 0.") );
	}
}

TEST_SUITE("solve") {

	bool test_solve(const std::string& system, const solver_options& options) {
		return ::test_solve(system, options);
	}
	bool test_solve(const std::string& system, const tref type = qlt_type<node_t>()) {
		return ::test_solve(system, type);
	}
	bool test_solve_min(const std::string& system, const tref type = qlt_type<node_t>()) {
		return ::test_solve_min(system, type);
	}
	bool test_solve_max(const std::string& system, const tref type = qlt_type<node_t>()) {
		return ::test_solve_max(system, type);
	}
	bool test_no_solution(const std::string& system, const tref type = qlt_type<node_t>()) {
		return ::test_no_solution(system, type);
	}
	bool test_no_extreme_min(const std::string& system, const tref type = qlt_type<node_t>()) {
		return ::test_no_extreme_min(system, type);
	}
	bool test_no_extreme_max(const std::string& system, const tref type = qlt_type<node_t>()) {
		return ::test_no_extreme_max(system, type);
	}

	// The typed 0 and 1 are the ends of the order, not points: a variable
	// never equals either, so these systems constrain nothing and every mode
	// solves them.
	TEST_CASE("x : qlt != 0") {
		const char* system = "x : qlt != 0.";
		CHECK( test_solve(system) );
		CHECK( test_solve_min(system) );
		CHECK( test_solve_max(system) );
	}

	TEST_CASE("x : qlt != 0 && x : qlt != 1") {
		const char* system = "x : qlt != 0 && x : qlt != 1.";
		CHECK( test_solve(system) );
		CHECK( test_solve_min(system) );
		CHECK( test_solve_max(system) );
	}

	TEST_CASE("{(0, 1)}:qlt x != 0 && {[1, 2)}:qlt y != 0") {
		const char* system = "{(0, 1)}:qlt x != 0 && {[1, 2)}:qlt y != 0.";
		CHECK( test_solve(system) );
	}

	TEST_CASE("unsatisfiable: x : qlt = 0 && x : qlt != 0") {
		const char* system = "x : qlt = 0 && x : qlt != 0.";
		CHECK( test_no_solution(system) );
	}

	// Regression: normalization renders <= as a negated ordering atom
	// (bf_nlt/bf_nlteq). The omcat gate in solve() must still recognize
	// those as ordering atoms and route the system to qlt's own solver;
	// previously it fell through to the ABA solve_inequality_system, which
	// cannot handle ordering atoms and crashed.
	TEST_CASE("interval via <=: {0}:qlt <= x:qlt && x:qlt <= {1}:qlt") {
		const char* system = "{0}:qlt <= x:qlt && x:qlt <= {1}:qlt.";
		CHECK( test_solve(system) );
	}
}

// solve's answer for a qlt system in general mode.
static result<solution<node_t>> solve_qlt(const std::string& system) {
	return test_solve_result(system,
		test_solve_options(qlt_type<node_t>(), solver_mode::general));
}

// Whether solve declines a qlt system with code::unsat and no other error.
static bool declined(const std::string& system) {
	return test_no_solution(system, qlt_type<node_t>());
}

// SO-1: the DLO diversion in solve(const equations&, ...) only fired for a
// system that is *entirely* ordering atoms with no equality.  A mixed system
// therefore fell through to the BA-level solve_system, where
// check_extreme_solution only rejects on equals_F() after
// bf_reduce_canonical -- which cannot evaluate an ordering atom, so an extreme
// solution violating it silently passed -- and, with no equality present,
// solve_inequality_system's minterm_inequality_system_iterator dereferenced an
// empty traverser on the bf_gt node.  solve() now solves the system WITHOUT
// its ordering atoms and then verifies each of them against the solution
// (ground qlt comparisons fold to T/F at construction), declining on anything
// that does not verify.
TEST_SUITE("SO-1 mixed ordering systems") {

	TEST_CASE("unsat equality/ordering mix is declined, not mis-solved") {
		CHECK( declined(
			"x : qlt = {1/2}:qlt && x : qlt > {3/4}:qlt.") );
	}

	TEST_CASE("sat disequality/ordering mix yields a verified solution") {
		auto sol = solve_qlt(
			"x : qlt != {0}:qlt && x : qlt > {3/4}:qlt.");
		REQUIRE( sol.has_value() );
		REQUIRE( sol.value().size() == 1 );
		// The solution must satisfy the ordering atom it was verified
		// against: substituting it into the system's atoms must not
		// produce F (ground qlt comparisons fold at construction).
		tref atoms = get_nso_rr<node_t>(tau::get(
			"x : qlt != {0}:qlt && x : qlt > {3/4}:qlt.").value_or(nullptr))
			.value().main->get();
		tref subst = rewriter::replace<node_t>(atoms, sol.value());
		CHECK( !tau::get(subst).find_top(is<node_t, tau::wff_f>) );
	}
}

// SO-14: the DLO ordering path (is_qlt_ordering_atom gate,
// solve_qlt_ordering_system, qlt_pick_witness) had zero direct coverage.
TEST_SUITE("SO-14 qlt ordering systems") {

	TEST_CASE("bounded interval yields a witness inside it") {
		auto sol = solve_qlt(
			"x : qlt > {3/4}:qlt && x : qlt < {7/8}:qlt.");
		REQUIRE( sol.has_value() );
		REQUIRE( sol.value().size() == 1 );
	}

	TEST_CASE("one-sided bound is satisfiable") {
		CHECK( solve_qlt("x : qlt >= {5}:qlt.").has_value() );
	}

	TEST_CASE("empty interval is declined") {
		CHECK( declined(
			"x : qlt > {7/8}:qlt && x : qlt < {3/4}:qlt.") );
	}

	TEST_CASE("two independent variables both get witnesses") {
		auto sol = solve_qlt(
			"x : qlt > {1}:qlt && y : qlt < {0}:qlt.");
		REQUIRE( sol.has_value() );
		CHECK( sol.value().size() == 2 );
	}
}

// Relations between qlt variables are solved jointly: every model returned
// must satisfy each atom of its input, and only unsatisfiable systems may be
// declined.
TEST_SUITE("relational qlt ordering systems") {

	// Substituting the model folds every ground atom; all must be T.
	bool satisfies(const std::string& system, const solution<node_t>& sol) {
		tref form = get_nso_rr<node_t>(tau::get(system).value_or(nullptr)).value().main->get();
		for (tref atom : get_cnf_wff_clauses<node_t>(form)) {
			tref v = bf_reduce_canonical<node_t>()(
				rewriter::replace<node_t>(atom, sol)).value();
			if (!tau::get(v).equals_T()) return false;
		}
		return true;
	}

	bool solved_and_satisfied(const std::string& system) {
		auto sol = solve_qlt(system);
		return sol.has_value() && satisfies(system, sol.value());
	}

	TEST_CASE("strict pair") {
		CHECK( solved_and_satisfied("x : qlt < y : qlt.") );
	}

	TEST_CASE("strict pair, reversed names") {
		CHECK( solved_and_satisfied("y : qlt < x : qlt.") );
		CHECK( solved_and_satisfied("x : qlt > y : qlt.") );
	}

	TEST_CASE("increasing and decreasing chains") {
		CHECK( solved_and_satisfied("x : qlt < y : qlt && y : qlt < z : qlt.") );
		CHECK( solved_and_satisfied("z : qlt < y : qlt && y : qlt < x : qlt.") );
		CHECK( solved_and_satisfied(
			"x2 : qlt < x1 : qlt && x1 : qlt < x3 : qlt && x2 : qlt < x3 : qlt.") );
	}

	TEST_CASE("two variables below one") {
		CHECK( solved_and_satisfied("x : qlt < y : qlt && z : qlt < y : qlt.") );
	}

	TEST_CASE("relations bounded by constants") {
		CHECK( solved_and_satisfied("x : qlt < y : qlt && y : qlt < {0}:qlt.") );
		CHECK( solved_and_satisfied("x : qlt < y : qlt && x : qlt > {3}:qlt.") );
		CHECK( solved_and_satisfied(
			"{0}:qlt < x : qlt && x : qlt < y : qlt && y : qlt < {1}:qlt.") );
	}

	TEST_CASE("disequalities") {
		CHECK( solved_and_satisfied("x : qlt < y : qlt && x : qlt != {0}:qlt.") );
		CHECK( solved_and_satisfied(
			"x : qlt <= y : qlt && x : qlt != y : qlt.") );
		CHECK( solved_and_satisfied(
			"{0}:qlt < x : qlt && x : qlt < {1}:qlt && x : qlt != {1/2}:qlt.") );
	}

	TEST_CASE("non-strict cycle forces equality") {
		CHECK( solved_and_satisfied(
			"x : qlt <= y : qlt && y : qlt <= x : qlt && x : qlt > {2}:qlt.") );
	}

	TEST_CASE("inconsistent systems are declined") {
		CHECK( declined("x : qlt < y : qlt && y : qlt < x : qlt.") );
		CHECK( declined("x : qlt < y : qlt && y : qlt <= x : qlt.") );
		CHECK( declined(
			"x : qlt <= y : qlt && y : qlt <= x : qlt && x : qlt != y : qlt.") );
		CHECK( declined(
			"{1}:qlt < x : qlt && x : qlt < y : qlt && y : qlt < {1}:qlt.") );
	}

	TEST_CASE("constant-bound controls") {
		CHECK( solved_and_satisfied("x : qlt > {1}:qlt.") );
		CHECK( solved_and_satisfied("x : qlt > {3/4}:qlt && x : qlt < {7/8}:qlt.") );
	}
}

// The joint ordering solver called directly on hand-built atoms, so each atom
// reaches it in exactly the shape written: negated, in the nXX spelling,
// oriented with > / >=, or against the typed 0 / 1 ends of the order. A
// returned model must satisfy every atom; a declined system returns nullopt.
TEST_SUITE("qlt joint ordering solver: atom shapes") {

	tref atom(const char* src) {
		return get_nso_rr<node_t>(tau::get(src).value_or(nullptr))
			.value().main->get();
	}
	tref lhs(tref a) { return tau::get(a)[0].first(); }
	tref rhs(tref a) { return tau::get(a)[0].second(); }
	tref neg(tref a) { return tau::build_wff_neg(a); }

	// the bf nodes of `x : qlt`, `y : qlt` and the typed 0 / 1 of qlt
	tref x() { return lhs(atom("x : qlt < y : qlt.")); }
	tref y() { return rhs(atom("x : qlt < y : qlt.")); }
	tref q0() { return tau::_0(ba_types<node_t>::id(qlt_type<node_t>())); }
	tref q1() { return tau::_1(ba_types<node_t>::id(qlt_type<node_t>())); }

	std::optional<solution<node_t>> dlo(const trefs& atoms) {
		inequality_system<node_t> sys;
		for (tref a : atoms) sys.insert(a);
		solver_options options = {
			.splitter_one = node_t::ba::splitter_one(qlt_type<node_t>()),
			.mode = solver_mode::general,
			.type_id = ba_types<node_t>::id(qlt_type<node_t>())
		};
		return qlt_dlo_order_solve<node_t>(sys, options);
	}

	bool solved_and_satisfied(const trefs& atoms) {
		auto sol = dlo(atoms);
		if (!sol) return false;
		for (tref a : atoms)
			if (!check_solution<node_t>(a, sol.value())) return false;
		return true;
	}

	TEST_CASE("negated comparisons flip over the total order") {
		// !(x < y) is y <= x, !(x <= y) is y < x
		CHECK( solved_and_satisfied({ neg(atom("x : qlt < y : qlt.")) }) );
		CHECK( solved_and_satisfied({ neg(atom("x : qlt <= y : qlt.")) }) );
		CHECK( solved_and_satisfied({ neg(atom("x : qlt = y : qlt.")) }) );
		CHECK( solved_and_satisfied({ neg(atom("x : qlt != y : qlt.")) }) );
		// !(x < y) && !(y <= x) has no model
		CHECK( !dlo({ neg(atom("x : qlt < y : qlt.")),
			neg(atom("y : qlt <= x : qlt.")) }).has_value() );
	}

	TEST_CASE("nXX spellings read as negations") {
		CHECK( solved_and_satisfied({ atom("x : qlt !< y : qlt.") }) );
		CHECK( solved_and_satisfied({ atom("x : qlt !> y : qlt.") }) );
		CHECK( solved_and_satisfied({ atom("x : qlt !<= y : qlt.") }) );
		CHECK( solved_and_satisfied({ atom("x : qlt !>= y : qlt.") }) );
		// x !< y && x !> y forces x = y, so x != y has no model
		CHECK( !dlo({ atom("x : qlt !< y : qlt."),
			atom("x : qlt !> y : qlt."),
			atom("x : qlt != y : qlt.") }).has_value() );
	}

	TEST_CASE("> and >= are oriented as < and <=") {
		CHECK( solved_and_satisfied({ atom("x : qlt > y : qlt.") }) );
		CHECK( solved_and_satisfied({ atom("x : qlt >= y : qlt."),
			atom("y : qlt > {2}:qlt.") }) );
		CHECK( !dlo({ atom("x : qlt > y : qlt."),
			atom("y : qlt >= x : qlt.") }).has_value() );
	}

	TEST_CASE("equality between variables merges them into one class") {
		tref eq = tau::build_bf_eq(x(), y());
		CHECK( solved_and_satisfied({ eq, atom("y : qlt > {1}:qlt.") }) );
		CHECK( !dlo({ eq, atom("x : qlt != y : qlt.") }).has_value() );
	}

	TEST_CASE("atoms against the typed 0 / 1 are decided for every point") {
		// Construction folds `x <= 1`, `0 <= x`, `x > 1`, `x < 0`,
		// `x != 1` and `x = 1` to T / F, so the non-strict and violated
		// forms are reached through negations, which it keeps.
		CHECK( tau::get(tau::build_bf_neq(x(), q1())).equals_T() );
		CHECK( tau::get(tau::build_bf_eq(x(), q1())).equals_F() );
		// holding ones add no constraint
		CHECK( solved_and_satisfied({ tau::build_bf_lt(x(), q1()),
			atom("x : qlt > {5}:qlt.") }) );
		CHECK( solved_and_satisfied({ tau::build_bf_lt(q0(), x()) }) );
		CHECK( solved_and_satisfied({ tau::build_bf_nlteq(x(), q0()) }) );
		CHECK( solved_and_satisfied({ tau::build_bf_ngteq(x(), q1()) }) );
		CHECK( solved_and_satisfied({ neg(tau::build_bf_lteq(q1(), x())) }) );
		// violated ones decline: the value would be the typed end itself
		CHECK( !dlo({ tau::build_bf_nlt(x(), q1()) }).has_value() );
		CHECK( !dlo({ tau::build_bf_nlt(q0(), x()) }).has_value() );
		CHECK( !dlo({ neg(tau::build_bf_lt(x(), q1())) }).has_value() );
	}

	TEST_CASE("constants other than finite singletons decline") {
		CHECK( !dlo({ atom("x : qlt < {(0, 1)}:qlt.") }).has_value() );
		CHECK( !dlo({ atom("x : qlt < {(0, 1) | (2, 3)}:qlt.") })
			.has_value() );
		// a named endpoint is a singleton, but not a finite one
		CHECK( !dlo({ atom("x : qlt < {a}:qlt.") }).has_value() );
	}

	TEST_CASE("an atom outside the ordering fragment declines") {
		CHECK( !dlo({ atom("x : qlt < y : qlt || y : qlt < x : qlt.") })
			.has_value() );
	}

	// Outside the fragment the capability searches the cells instead.
	TEST_CASE("the capability solves what the ordering solver declines") {
		inequality_system<node_t> sys;
		sys.insert(atom("x : qlt < y : qlt || y : qlt < x : qlt."));
		sys.insert(atom("{[0, 1]}:qlt & x : qlt != 0."));
		solver_options options = {
			.splitter_one = node_t::ba::splitter_one(qlt_type<node_t>()),
			.mode = solver_mode::general,
			.type_id = ba_types<node_t>::id(qlt_type<node_t>())
		};
		auto sol = qlt_omcat_solve_inequality_system<node_t>(sys, options);
		REQUIRE( sol.has_value() );
		REQUIRE( sol.value().has_value() );
		for (tref a : sys)
			CHECK( check_solution<node_t>(a, *sol.value()) );
		// no points satisfy it: a value, nullopt
		inequality_system<node_t> unsat;
		unsat.insert(atom("{3}:qlt & x : qlt != 0."));
		unsat.insert(atom("{5}:qlt & x : qlt != 0."));
		auto none = qlt_omcat_solve_inequality_system<node_t>(unsat, options);
		REQUIRE( none.has_value() );
		CHECK( !none.value().has_value() );
		// a compound side of an order atom is the set it denotes
		inequality_system<node_t> compound;
		compound.insert(atom("(x : qlt & {3}:qlt) < {1}:qlt."));
		auto c = qlt_omcat_solve_inequality_system<node_t>(compound, options);
		REQUIRE( c.has_value() );
		REQUIRE( c.value().has_value() );
		for (tref a : compound)
			CHECK( check_solution<node_t>(a, *c.value()) );
	}

#ifdef TAU_PACK_HAS_BA_SBF
	TEST_CASE("an unread disequality over another algebra is skipped") {
		auto sol = dlo({ atom("x : qlt > {1}:qlt."),
			atom("{a}:sbf w != 0.") });
		REQUIRE( sol.has_value() );
		CHECK( check_solution<node_t>(atom("x : qlt > {1}:qlt."),
			sol.value()) );
	}
#endif
}

// A variable of qlt is a point, which only qlt's own point solver gives. That
// solver checks its model itself, so a model failing an atom of the system is
// a defect of the solver: an internal error, not a system it cannot decide.
TEST_SUITE("point solver contract") {

	tref atom(const char* src) {
		return get_nso_rr<node_t>(tau::get(src).value_or(nullptr))
			.value().main->get();
	}

	TEST_CASE("every BA whose variables are points has a point solver") {
		static_assert(ba_has_omcat_solve_inequality_system<node_t, qlt>);
		CHECK( pack_type_is_non_aba_omcat<node_t>(
			ba_types<node_t>::id(qlt_type<node_t>())) );
	}

	TEST_CASE("a model that fails an atom is an internal error") {
		const size_t type_id = ba_types<node_t>::id(qlt_type<node_t>());
		tref gt = atom("x : qlt > {1}:qlt.");
		tref x = tau::get(gt)[0].first();
		inequality_system<node_t> sys;
		sys.insert(gt);
		solution<node_t> wrong;
		wrong[x] = qlt_point_constant<node_t>(qlt_rational(0, 1), type_id);
		auto r = check_point_model<node_t>(sys, wrong);
		REQUIRE_FALSE( r.has_value() );
		CHECK( report_has_code(r.report(), code::internal_error) );
		CHECK_FALSE( report_has_code(r.report(), code::solver_error) );
		solution<node_t> right;
		right[x] = qlt_point_constant<node_t>(qlt_rational(2, 1), type_id);
		CHECK( check_point_model<node_t>(sys, right).has_value() );
	}
}

// Fourier-Motzkin elimination of an existential qlt variable bounded on both
// sides by other terms: every lower bound meets every upper bound, strictly
// iff either bound is strict. A body outside the fragment gives nullptr.
TEST_SUITE("qlt residual elimination") {

	tref wff(const char* src) {
		return get_nso_rr<node_t>(tau::get(src).value_or(nullptr))
			.value().main->get();
	}
	// the variable node of `x : qlt`
	tref var_x() {
		return tau::get(tau::get(wff("x : qlt < y : qlt."))[0].first())
			.first();
	}
	tref residual(const char* body) {
		return qlt_dlo_fm_residual<node_t>(var_x(), wff(body));
	}
	bool eliminates_to(const char* body, const char* expected) {
		tref r = residual(body);
		return r && tau::get(r) == tau::get(wff(expected));
	}

	TEST_CASE("bounds with the variable on the right are normalised") {
		CHECK( eliminates_to("b : qlt > x : qlt && a : qlt < x : qlt.",
			"a : qlt < b : qlt.") );
		CHECK( eliminates_to("a : qlt <= x : qlt && x : qlt < b : qlt.",
			"a : qlt < b : qlt.") );
		CHECK( eliminates_to("b : qlt >= x : qlt && a : qlt <= x : qlt.",
			"a : qlt <= b : qlt.") );
	}

	TEST_CASE("negated bounds are flipped") {
		CHECK( eliminates_to(
			"!(x : qlt <= a : qlt) && !(x : qlt >= b : qlt).",
			"a : qlt < b : qlt.") );
		CHECK( eliminates_to(
			"!(x : qlt > b : qlt) && !(x : qlt < a : qlt).",
			"a : qlt <= b : qlt.") );
	}

	TEST_CASE("nXX spellings are read as their positive forms") {
		CHECK( eliminates_to("x : qlt !< a : qlt && x : qlt !> b : qlt.",
			"a : qlt <= b : qlt.") );
		CHECK( eliminates_to(
			"x : qlt !<= a : qlt && x : qlt !>= b : qlt.",
			"a : qlt < b : qlt.") );
	}

	// GitHub #148: a variable pinned to one term is replaced by it, so a
	// disequality next to the pin is kept instead of dropped.
	TEST_CASE("a pinned variable is replaced by its pin") {
		CHECK( eliminates_to("a : qlt < x : qlt && x : qlt = b : qlt.",
			"a : qlt < b : qlt.") );
		CHECK( eliminates_to(
			"a : qlt <= x : qlt && x : qlt <= a : qlt && x : qlt != b : qlt.",
			"a : qlt != b : qlt.") );
		CHECK( eliminates_to(
			"{1}:qlt <= x : qlt && x : qlt <= {1}:qlt && x : qlt != a : qlt.",
			"{1}:qlt != a : qlt.") );
	}

	// Density: finitely many disequalities cannot exhaust an interval with
	// an interior point, so only the single-point case depends on them.
	TEST_CASE("disequalities beside two bounds are eliminated by density") {
		CHECK( eliminates_to(
			"a : qlt <= x : qlt && x : qlt <= b : qlt && x : qlt != c : qlt.",
			"a : qlt < b : qlt || a : qlt = b : qlt && a : qlt != c : qlt.") );
		// two exclusions: checked by value in the ordering test below
		CHECK( residual(
			"a : qlt <= x : qlt && x : qlt <= b : qlt && x : qlt != c : qlt"
			" && x : qlt != d : qlt.") != nullptr );
		// a strict bound leaves an interior point whenever L < U
		CHECK( eliminates_to(
			"a : qlt < x : qlt && x : qlt <= b : qlt && x : qlt != c : qlt.",
			"a : qlt < b : qlt.") );
		CHECK( eliminates_to(
			"a : qlt < x : qlt && x : qlt < b : qlt && x : qlt != c : qlt"
			" && x : qlt != d : qlt.",
			"a : qlt < b : qlt.") );
		// a constant bound and a constant exclusion
		CHECK( eliminates_to(
			"{1}:qlt <= x : qlt && x : qlt <= b : qlt && x : qlt != {2}:qlt.",
			"{1}:qlt < b : qlt || {1}:qlt = b : qlt && {1}:qlt != {2}:qlt.") );
	}

	TEST_CASE("disequalities beside several bounds on one side are left alone") {
		CHECK( residual(
			"a : qlt <= x : qlt && e : qlt <= x : qlt && x : qlt <= b : qlt"
			" && x : qlt != c : qlt.") == nullptr );
	}

	// The residual of each shape, with points for its free variables, must
	// agree with the direct answer for every ordering of L, U and two
	// excluded values over three points, in each strictness.
	TEST_CASE("the density rule agrees with a direct check on every ordering") {
		auto operand = [&](const char* src, bool first) {
			const auto& t = tau::get(wff(src))[0];
			return first ? t.first() : t.second();
		};
		const char* names[] = { "a", "b", "c", "d" };
		tref vars[4], pts[3];
		for (int i = 0; i < 4; ++i) {
			std::string src = std::string(names[i]) + " : qlt < {7}:qlt.";
			vars[i] = operand(src.c_str(), true);
		}
		for (int v = 0; v < 3; ++v) {
			std::string src = "y : qlt < {" + std::to_string(v) + "}:qlt.";
			pts[v] = operand(src.c_str(), false);
		}
		size_t checked = 0;
		for (int ls = 0; ls < 2; ++ls) for (int us = 0; us < 2; ++us) {
			std::string body = std::string("a : qlt ") + (ls ? "<" : "<=")
				+ " x : qlt && x : qlt " + (us ? "<" : "<=")
				+ " b : qlt && x : qlt != c : qlt && x : qlt != d : qlt.";
			tref res = residual(body.c_str());
			REQUIRE( res != nullptr );
			for (int L = 0; L < 3; ++L) for (int U = 0; U < 3; ++U)
			for (int c1 = 0; c1 < 3; ++c1) for (int c2 = 0; c2 < 3; ++c2) {
				subtree_map<node_t, tref> at{ { vars[0], pts[L] },
					{ vars[1], pts[U] }, { vars[2], pts[c1] },
					{ vars[3], pts[c2] } };
				tref inst = rewriter::replace<node_t>(res, at);
				auto n = normalizer<node_t>(inst);
				REQUIRE( n.has_value() );
				const bool expected = L < U || (L == U && !ls && !us
					&& L != c1 && L != c2);
				CAPTURE(body); CAPTURE(L); CAPTURE(U);
				CAPTURE(c1); CAPTURE(c2);
				CHECK( tau::get(n.value()).equals_T() == expected );
				CHECK( tau::get(n.value()).equals_F() == !expected );
				++checked;
			}
		}
		CHECK( checked == 324 );
	}

	TEST_CASE("bodies outside the fragment are left alone") {
		// a disequality beside a one-sided bound is the interval
		// computation's, which decides it
		CHECK( residual("a : qlt < x : qlt && x : qlt != b : qlt.")
			== nullptr );
		// a conjunct without the variable
		CHECK( residual(
			"a : qlt < x : qlt && x : qlt < b : qlt && a : qlt < c : qlt.")
			== nullptr );
		// the variable on both sides
		CHECK( residual(
			"a : qlt < x : qlt && x : qlt < x : qlt & b : qlt.")
			== nullptr );
		// the variable inside a compound term
		CHECK( residual("a : qlt < x : qlt' && x : qlt < b : qlt.")
			== nullptr );
	}
}

// The interval collector behind omcat_qe reads a conjunction of bounds on one
// variable. What it may not do is read a bound off a compound term, drop a
// closed conjunct it cannot read, or take an end of the order for a point.
TEST_SUITE("qlt interval collector") {

	tref wff(const char* src) {
		return get_nso_rr<node_t>(tau::get(src).value_or(nullptr))
			.value().main->get();
	}
	// the variable node of `x : qlt`
	tref var_x() {
		return tau::get(tau::get(wff("x : qlt < y : qlt."))[0].first())
			.first();
	}
	std::optional<bool> sat(const char* body) {
		return qlt_omcat_qe<node_t>(var_x(), wff(body));
	}

	// GitHub #187: a compound term is the set it denotes, not a bound on
	// the variable: x & {3} is empty above 5, x' holds points above 1.
	TEST_CASE("a compound term holding the variable is no bound on it") {
		CHECK( sat("(x : qlt & {3}:qlt) < {1}:qlt && x : qlt > {5}:qlt.") == true );
		CHECK( sat("x : qlt' < {1}:qlt && x : qlt > {5}:qlt.") == false );
		CHECK( sat("x : qlt < {1}:qlt && x : qlt > {5}:qlt.") == false );
		CHECK( sat("x : qlt < {7}:qlt && x : qlt > {5}:qlt.") == true );
	}

	// GitHub #189: the interval collector cannot read the closed conjunct,
	// so the cells decide the body as a whole.
	TEST_CASE("a closed conjunct without the variable is not dropped") {
		CHECK( sat("x : qlt > {5}:qlt && ex y : qlt (y < {0}:qlt && y > {1}:qlt).")
			== false );
		CHECK( sat("x : qlt > {5}:qlt && all y : qlt (y > {1}:qlt).")
			== false );
		CHECK( sat("x : qlt > {5}:qlt && ex y : qlt (y > {1}:qlt).")
			== true );
	}
	// The answer holds for every value of the other variables (the
	// contract of omcat_qe in ba_descriptor.h), so a conjunct on another
	// free variable is decided with the rest: x > 5 && a < 0 holds for
	// some a only, and has no answer.
	TEST_CASE("a conjunct on another free variable is decided with the rest") {
		CHECK_FALSE( sat("x : qlt > {5}:qlt && a : qlt < {0}:qlt.").has_value() );
		CHECK( sat("x : qlt > {5}:qlt && x : qlt < {3}:qlt && a : qlt < {0}:qlt.")
			== false );
	}
	// A non-empty interval of x proves nothing while a conjunct without x
	// may be false: here for every value of y.
	TEST_CASE("a conjunct of another variable that is false for every value") {
		CHECK( sat("x : qlt > {3}:qlt && all z : qlt (z : qlt < y : qlt).")
			== false );
		CHECK( sat("ex x : qlt (x : qlt > {3}:qlt"
			" && all z : qlt (z : qlt < y : qlt)).") == false );
	}
	TEST_CASE("control: a conjunct of another variable that always holds") {
		CHECK( sat("x : qlt > {3}:qlt && ex z : qlt (z : qlt < y : qlt).")
			== true );
	}
	TEST_CASE("control: an empty interval refutes whatever the other conjunct") {
		CHECK( sat("x : qlt > {3}:qlt && x : qlt < {2}:qlt"
			" && y : qlt < {2}:qlt.") == false );
	}
	TEST_CASE("control: all over an interval short of Q is F") {
		CHECK( sat("all x : qlt (x : qlt > {3}:qlt && y : qlt < {2}:qlt).")
			== false );
	}

	// GitHub #188: the typed 0 and 1 are the ends of the order, not points.
	TEST_CASE("a variable never equals an end of the order") {
		CHECK( tau::get(wff("x : qlt = 1.")).equals_F() );
		CHECK( tau::get(wff("x : qlt = 0.")).equals_F() );
		CHECK( tau::get(wff("1 = x : qlt.")).equals_F() );
		CHECK( tau::get(wff("x : qlt != 1.")).equals_T() );
		CHECK( tau::get(wff("x : qlt != 0.")).equals_T() );
	}
	TEST_CASE("a compound term against an end stays an equation") {
		tref f = wff("(x : qlt & y : qlt) = 1.");
		CHECK( !tau::get(f).equals_F() );
		CHECK( !tau::get(f).equals_T() );
		CHECK( tau::get(wff("x : qlt = {1}:qlt.")).find_top(
			is<node_t, tau::bf_eq>) != nullptr );
	}
}

// qlt_pick_witness answers a point of the interval, or none when no point the
// representation fits can be named.
TEST_SUITE("pick witness") {

	qlt interval(const qlt_rational& lo, qlt_bound lb,
		const qlt_rational& hi, qlt_bound hb)
	{
		qlt_piece p;
		p.lo = qlt_endpoint{ lo, lb };
		p.hi = qlt_endpoint{ hi, hb };
		return qlt{{ p }};
	}

	bool inside(const qlt& q, const qlt_rational& w) {
		const auto& p = q.pieces[0];
		const bool above = p.lo.val.is_neg_inf() || p.lo.val < w
			|| (p.lo.bound == qlt_bound::CLOSED && p.lo.val == w);
		const bool below = p.hi.val.is_pos_inf() || w < p.hi.val
			|| (p.hi.bound == qlt_bound::CLOSED && p.hi.val == w);
		return above && below;
	}

	const qlt_rational least(std::numeric_limits<long long>::min(), 1);
	const qlt_rational greatest(std::numeric_limits<long long>::max(), 1);
	const qlt_rational neg_inf = qlt_rational::make_neg_inf();
	const qlt_rational pos_inf = qlt_rational::make_pos_inf();

	TEST_CASE("below the least long long") {
		auto op = interval(neg_inf, qlt_bound::OPEN, least, qlt_bound::OPEN);
		auto wo = qlt_pick_witness<node_t>(op);
		REQUIRE(wo);
		CHECK(inside(op, *wo));
		auto closed = interval(neg_inf, qlt_bound::OPEN,
			least, qlt_bound::CLOSED);
		auto w = qlt_pick_witness<node_t>(closed);
		REQUIRE(w);
		CHECK(inside(closed, *w));
	}

	TEST_CASE("above the greatest long long") {
		auto op = interval(greatest, qlt_bound::OPEN, pos_inf, qlt_bound::OPEN);
		auto wo = qlt_pick_witness<node_t>(op);
		REQUIRE(wo);
		CHECK(inside(op, *wo));
		auto closed = interval(greatest, qlt_bound::CLOSED,
			pos_inf, qlt_bound::OPEN);
		auto w = qlt_pick_witness<node_t>(closed);
		REQUIRE(w);
		CHECK(inside(closed, *w));
	}

	TEST_CASE("between two close reciprocals") {
		// The midpoint's reduced denominator exceeds long long.
		auto q = interval(qlt_rational(1, 4000000009), qlt_bound::OPEN,
			qlt_rational(1, 4000000007), qlt_bound::OPEN);
		auto w = qlt_pick_witness<node_t>(q);
		REQUIRE(w);
		CHECK(inside(q, *w));
	}
}
