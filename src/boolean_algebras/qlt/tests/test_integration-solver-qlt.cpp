// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"
#ifdef DEBUG // in release it is included with tau.h
#	include "solver.h"
#endif
#include "test_integration-solver_helper.h"


// A qlt variable and a qlt constant are points. solve answers with one point
// per variable, and no solution when no points satisfy the system.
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

	// A qlt variable and a qlt constant are points; the systems of the
	// earlier set language are written with comparisons.
	TEST_CASE("one var outside (0, 1)") {
		const char* sys = "x:qlt <= {0}:qlt || x >= {1}:qlt.";
		CHECK( test_solve(sys) );
		CHECK( points(sys).size() == 1 );
	}

	TEST_CASE("two vars outside two intervals") {
		CHECK( test_solve("(x:qlt <= {0}:qlt || x >= {1}:qlt) && "
			"(y:qlt < {1}:qlt || y >= {2}:qlt).") );
	}

	TEST_CASE("one var outside, one inside (0, 1)") {
		const char* sys = "(x:qlt <= {0}:qlt || x >= {1}:qlt) && "
			"{0}:qlt < y:qlt && y < {1}:qlt.";
		CHECK( test_solve(sys) );
		CHECK( points(sys)["y"] == "1/2" );
	}

	// x would lie in (0, 1) and outside it.
	TEST_CASE("inside and outside (0, 1)") {
		CHECK( test_no_solution("{0}:qlt < x:qlt && x < {1}:qlt && "
			"(x <= {0}:qlt || x >= {1}:qlt).") );
	}

	TEST_CASE("two vars in two intervals") {
		const char* sys = "{0}:qlt < x:qlt && x < {1}:qlt && "
			"{1}:qlt <= y:qlt && y < {2}:qlt.";
		CHECK( test_solve(sys) );
		CHECK( points(sys).size() == 2 );
	}

	TEST_CASE("x : qlt != {0}:qlt && x : qlt != {1}:qlt.") {
		CHECK( test_solve("x : qlt != {0}:qlt && x : qlt != {1}:qlt.") );
	}

	TEST_CASE("equal points: x = y && x != y has no solution") {
		CHECK( test_no_solution("x : qlt = y : qlt && x != y.") );
		CHECK( test_solve("x : qlt = y : qlt && y : qlt > {2}:qlt.") );
	}

	TEST_CASE("x : qlt equals one point") {
		CHECK( test_no_solution("x : qlt = {0}:qlt && x = {1}:qlt.") );
		CHECK( points("x : qlt = {1/2}:qlt.")
			== std::map<std::string, std::string>{ { "x", "1/2" } } );
	}

	// x is 3, and [2, 4] holds a point other than x.
	TEST_CASE("a point and a quantified point of an interval") {
		CHECK( test_no_solution("x : qlt = {3}:qlt && all z:qlt "
			"(({2}:qlt <= z && z <= {4}:qlt) -> z = x).") );
		CHECK( points("x : qlt = {3}:qlt && ex z:qlt "
			"({2}:qlt <= z && z <= {4}:qlt && z != x).")
			== std::map<std::string, std::string>{ { "x", "3" } } );
	}

	TEST_CASE("order and bounds between two variables") {
		CHECK( test_solve("x : qlt < y : qlt && {0}:qlt <= y && y <= {1}:qlt "
			"&& x : qlt != {0}:qlt.") );
		CHECK( test_no_solution("x : qlt > y : qlt && {0}:qlt <= x && "
			"x <= {1}:qlt && {2}:qlt <= y && y <= {3}:qlt.") );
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

	// A bare 0 or 1 is the rational: excluding it leaves other points, so
	// the system is solved, and since Q has no least or greatest point
	// --min and --max say that no extreme exists.
	TEST_CASE("x : qlt != 0") {
		const char* system = "x : qlt != 0.";
		CHECK( test_solve(system) );
		CHECK( test_no_extreme_min(system) );
		CHECK( test_no_extreme_max(system) );
	}

	TEST_CASE("x : qlt != 0 && x : qlt != 1") {
		const char* system = "x : qlt != 0 && x : qlt != 1.";
		CHECK( test_solve(system) );
		CHECK( test_no_extreme_min(system) );
		CHECK( test_no_extreme_max(system) );
	}

	using model = std::map<std::string, std::string>;

	// What solve answers for system in mode: the model, each value of the
	// type qlt spelled as its point (a rational or a name) and any other
	// as it prints; or, without a model, the text of the first error
	// under the key "error".
	model answer(const std::string& system, solver_mode mode,
		const trefs& asked = {})
	{
		tref form = get_nso_rr<node_t>(tau::get(system).value_or(nullptr))
			.value().main->get();
		solver_options options = {
			.splitter_one = node_t::ba::splitter_one(qlt_type<node_t>()),
			.mode = mode
		};
		options.asked_points = asked;
		model out;
		auto s = solve<node_t>(form, options);
		if (!s.has_value()) {
			for (const auto& n : s.report().nodes())
				if (diag::is_error(n.tag)) {
					out["error"] = std::string(s.report().str(n.key));
					break;
				}
			return out;
		}
		for (const auto& [var, value] : s.value()) {
			const auto& c = tau::get(value)[0];
			std::string text = tau::get(value).to_str();
			if (c.is_ba_constant())
				if (const auto v = c.get_ba_constant();
					std::holds_alternative<qlt>(v))
				{
					const qlt& q = std::get<qlt>(v);
					REQUIRE( q.pieces.size() == 1 );
					REQUIRE( q.pieces[0].lo.val == q.pieces[0].hi.val );
					text = q.pieces[0].lo.val.to_string();
				}
			out[tau::get(var).to_str()] = text;
		}
		return out;
	}
	bool refused_with(const model& m, std::string_view start) {
		auto it = m.find("error");
		return m.size() == 1 && it != m.end()
			&& std::string_view(it->second).starts_with(start);
	}

	// A closed bound is attained, an open one or none is not. The extreme
	// is matched as a value: any solution satisfies the system, 2 as well
	// as 7/4. (Control: 47fbb88fc gives these values; 54291fffe gave 2.)
	TEST_CASE("extremes of one qlt variable") {
		CHECK( answer("{7/4}:qlt <= x:qlt.", solver_mode::minimum)
			== model{ { "x", "7/4" } } );
		CHECK( test_no_extreme_max("{7/4}:qlt <= x:qlt.") );
		CHECK( test_no_extreme_min("{1/3}:qlt < x:qlt && x < {2/3}:qlt.") );
		CHECK( test_no_extreme_min("x:qlt < {0}:qlt || x = {2}:qlt.") );
		CHECK( answer("x:qlt < {0}:qlt || x = {2}:qlt.",
			solver_mode::maximum) == model{ { "x", "2" } } );
	}

	TEST_CASE("a mixed system can have a least solution and no greatest") {
		const char* system = "(x:qlt >= {0}:qlt && b:sbf = 0) || "
			"(x >= {1}:qlt && b = 1).";
		CHECK( test_solve_min(system) );
		CHECK_FALSE( test_no_extreme_min(system) );
		CHECK( test_no_extreme_max(system) );
	}

	// The qlt variables named in @p names, in that order (the order of
	// their first appearance, as the REPL and the string API ask).
	trefs in_order(std::initializer_list<const char*> names) {
		trefs out;
		for (const char* nm : names) {
			auto fm = tau::get(std::string(nm) + ":qlt < {0}:qlt",
				parse_wff());
			REQUIRE( fm.has_value() );
			tref v = tau::get(fm.value()).find_top(
				is<node_t, tau::variable>);
			REQUIRE( v != nullptr );
			out.push_back(v);
		}
		return out;
	}

	// --min and --max of several qlt variables are lexicographic, in the
	// order of the variables asked for (the REPL and the string API ask in
	// the order of first appearance), then in the order of the formula.
	// Componentwise there is no extreme here, and an UNKNOWN was answered.
	TEST_CASE("extremes of several qlt variables are lexicographic") {
		const char* system = "(x:qlt = {0}:qlt && y:qlt = {1}:qlt) || "
			"(x = {1}:qlt && y = {0}:qlt).";
		const trefs xy = in_order({ "x", "y" });
		const trefs yx = in_order({ "y", "x" });
		REQUIRE( xy.size() == 2 );
		REQUIRE( yx.size() == 2 );
		CHECK( answer(system, solver_mode::minimum, xy)
			== model{ { "x", "0" }, { "y", "1" } } );
		CHECK( answer(system, solver_mode::maximum, xy)
			== model{ { "x", "1" }, { "y", "0" } } );
		CHECK( answer(system, solver_mode::minimum, yx)
			== model{ { "x", "1" }, { "y", "0" } } );
		CHECK( answer(system, solver_mode::maximum, yx)
			== model{ { "x", "0" }, { "y", "1" } } );
	}
	// Each variable bounded, and still no lexicographic extreme: the first
	// one has an open bound, or the second once the first is at its extreme.
	TEST_CASE("a lexicographic extreme can be missing though every variable is bounded") {
		const trefs xy = in_order({ "x", "y" });
		CHECK( refused_with(answer("{0}:qlt < x:qlt && x <= {1}:qlt && "
			"{0}:qlt <= y:qlt && y <= {1}:qlt.", solver_mode::minimum, xy),
			std::string(idni::tau_lang::messages::no_least_solution)
			+ ": the solutions have no least point in the order x, y "
			"(the order of first appearance): x has no least value") );
		CHECK( refused_with(answer("x:qlt <= {1}:qlt && {0}:qlt <= y:qlt "
			"&& y < x.", solver_mode::maximum, xy),
			std::string(idni::tau_lang::messages::no_greatest_solution)
			+ ": the solutions have no greatest point in the order x, y "
			"(the order of first appearance): y has no greatest value "
			"once x is greatest") );
		// y first: y is at most 1 and x below it has no greatest value
		const trefs yx = in_order({ "y", "x" });
		CHECK( refused_with(answer("x:qlt <= {1}:qlt && {0}:qlt <= y:qlt "
			"&& y < x.", solver_mode::maximum, yx),
			std::string(idni::tau_lang::messages::no_greatest_solution)
			+ ": the solutions have no greatest point in the order y, x "
			"(the order of first appearance): y has no greatest value") );
	}

	// A named point `{c}` is the constant `<:c>`, whose value belongs to
	// the model: one of the variables of the extreme, in the order of its
	// first appearance. On the tip before, the answer was the one that held
	// wherever c lay (`x := c` for `{c} <= x`), or UNKNOWN when it changed
	// with c.
	TEST_CASE("a named point is one of the variables of an extreme") {
		CHECK( test_no_extreme_min("x:qlt < {c}:qlt && y:qlt = {0}:qlt.") );
		CHECK( test_no_extreme_min("x:qlt < {c}:qlt && y:qlt = {0}:qlt "
			"&& z:qlt = {0}:qlt.") );
		CHECK( test_no_extreme_min("x:qlt < {a}:qlt && x < {b}:qlt.") );
		CHECK( test_no_extreme_max("{c}:qlt < x:qlt.") );
		// no x is least for every c: c has no least value
		CHECK( test_no_extreme_min("{c}:qlt <= x:qlt.") );
		const model m = answer("{c}:qlt <= x:qlt && x <= {c}:qlt && "
			"y:qlt = {3}:qlt && x <= {5}:qlt.", solver_mode::maximum);
		CHECK( m.size() == 3 );
		CHECK( (m.contains("x") && m.at("x") == "5") );
		CHECK( (m.contains("y") && m.at("y") == "3") );
		CHECK( std::ranges::any_of(m, [](const auto& kv) {
			return kv.first.starts_with("<:c>") && kv.second == "5"; }) );
	}
	TEST_CASE("an extreme a named point has none of") {
		const char* system = "{c}:qlt <= x:qlt && {2}:qlt <= x.";
		// c has no least value, whether x comes first (x is 2) or not:
		// with no asked points the order is that of the form solve reads
		const model m = answer(system, solver_mode::minimum);
		CHECK( refused_with(m,
			std::string(idni::tau_lang::messages::no_least_solution)
			+ ": the solutions have no least point in the order ") );
		CHECK( (m.contains("error") && m.at("error").find(
			"<:c> has no least value") != std::string::npos) );
		CHECK( test_no_extreme_min(system) );
		CHECK( test_no_extreme_max(system) );
	}

	// On a conjunction of independent constraints the product extreme
	// consists of the extremes of both coordinates.
	TEST_CASE("extremes of points beside a variable of another type") {
		const model low = answer("x:qlt >= {0}:qlt && b:sbf = 0.",
			solver_mode::minimum);
		CHECK( low.size() == 2 );
		CHECK( low.contains("b") );
		CHECK( (low.contains("x") && low.at("x") == "0") );
		const model high = answer("x:qlt <= {0}:qlt && b:sbf = 0.",
			solver_mode::maximum);
		CHECK( (high.contains("x") && high.at("x") == "0") );
		CHECK( test_no_extreme_min("x:qlt > {0}:qlt && b:sbf = 0.") );

		// no solution of the other type is no solution
		CHECK( refused_with(answer("x:qlt > {0}:qlt && b:sbf = c:sbf && "
			"b != c.", solver_mode::minimum),
			std::string(idni::tau_lang::messages::no_solution_found)) );
	}

	// A variable of the type qlt that was asked for and is no longer in
	// the formula is bounded by nothing: no extreme, unless there is no
	// solution at all; a general solution does not ask.
	TEST_CASE("a qlt variable that nothing bounds has no extreme") {
		auto with_x = tau::get("x:qlt < {0}:qlt", parse_wff());
		REQUIRE( with_x.has_value() );
		tref x = tau::get(with_x.value()).find_top(
			is<node_t, tau::variable>);
		REQUIRE( x != nullptr );
		const trefs asked{ x };
		CHECK( refused_with(answer("y:qlt = {0}:qlt.",
			solver_mode::minimum, asked), std::string(
				idni::tau_lang::messages::no_least_solution)
			+ ": nothing bounds the variable") );
		CHECK( refused_with(answer("y:qlt = {0}:qlt.",
			solver_mode::maximum, asked), std::string(
				idni::tau_lang::messages::no_greatest_solution)
			+ ": nothing bounds the variable") );
		CHECK( answer("y:qlt = {0}:qlt.", solver_mode::general, asked)
			== model{ { "y", "0" } } );
		CHECK( refused_with(answer("y:qlt = {0}:qlt && y = {1}:qlt.",
			solver_mode::minimum, asked),
			std::string(idni::tau_lang::messages::no_solution_found)) );
		// a variable still in the formula is not missing
		CHECK( answer("{0}:qlt <= x:qlt.", solver_mode::minimum, asked)
			== model{ { "x", "0" } } );
	}

	TEST_CASE("x in (0, 1) and y in [1, 2)") {
		const char* system = "{0}:qlt < x:qlt && x < {1}:qlt && "
			"{1}:qlt <= y:qlt && y < {2}:qlt.";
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

	// In general mode the conjuncts that share no variable are solved one
	// group at a time. A point asked for goes to the group that reads it;
	// one that no group reads sends the formula to be solved whole.
	TEST_CASE("asked points in general mode follow the groups of conjuncts") {
		const char* system = "b:sbf = 0 && c:sbf = 1.";
		solver_options options = test_solve_options(qlt_type<node_t>(),
			solver_mode::general);
		options.asked_points = in_order({ "b" });
		CHECK( test_solve(system, options) );
		options.asked_points = in_order({ "x" });
		CHECK( test_solve(system, options) );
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

	// A typed 0 or 1 built inside is the rational 0 or 1, as a bare 0 or 1
	// written in a qlt term is: no hook folds a comparison with it.
	TEST_CASE("atoms against the typed 0 / 1 read them as rationals") {
		CHECK_FALSE( tau::get(tau::build_bf_neq(x(), q1())).equals_T() );
		CHECK_FALSE( tau::get(tau::build_bf_eq(x(), q1())).equals_F() );
		CHECK( solved_and_satisfied({ tau::build_bf_lt(x(), q1()),
			atom("x : qlt < {1/2}:qlt.") }) );
		CHECK( solved_and_satisfied({ tau::build_bf_lt(q0(), x()),
			tau::build_bf_lt(x(), q1()) }) );
		CHECK( !dlo({ tau::build_bf_lt(x(), q0()),
			tau::build_bf_lt(q1(), x()) }).has_value() );
	}

	TEST_CASE("a named point is a variable of the ordering") {
		// a named point is the constant of its name, which the model
		// gives a value (it declined)
		CHECK( solved_and_satisfied({ atom("x : qlt < {a}:qlt.") }) );
	}

	TEST_CASE("an atom outside the ordering fragment declines") {
		CHECK( !dlo({ atom("x : qlt < y : qlt || y : qlt < x : qlt.") })
			.has_value() );
	}

	// Outside the fragment the capability searches the cells instead.
	TEST_CASE("the capability solves what the ordering solver declines") {
		inequality_system<node_t> sys;
		sys.insert(atom("x : qlt < y : qlt || y : qlt < x : qlt."));
		sys.insert(atom("{0}:qlt <= x : qlt && x : qlt <= {1}:qlt."));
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
		unsat.insert(atom("x : qlt = {3}:qlt || x : qlt = {4}:qlt."));
		unsat.insert(atom("x : qlt = {5}:qlt || x : qlt = {6}:qlt."));
		auto none = qlt_omcat_solve_inequality_system<node_t>(unsat, options);
		REQUIRE( none.has_value() );
		CHECK( !none.value().has_value() );
		// a disjunction of order atoms
		inequality_system<node_t> compound;
		compound.insert(atom("x : qlt < {1}:qlt || x : qlt > {5}:qlt."));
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

	// The solver gives each type its own atoms, and type checking keeps a
	// variable of another type out of a qlt atom, so the point search
	// meeting one is a fault of Tau's, not a question left undecided.
	TEST_CASE("a variable of another type is an internal error") {
		inequality_system<node_t> sys;
		sys.insert(atom("x : qlt < y : qlt || y : qlt < x : qlt."));
		sys.insert(atom("{a}:sbf w != 0."));
		solver_options options = {
			.splitter_one = node_t::ba::splitter_one(qlt_type<node_t>()),
			.mode = solver_mode::general,
			.type_id = ba_types<node_t>::id(qlt_type<node_t>())
		};
		auto sol = qlt_omcat_solve_inequality_system<node_t>(sys, options);
		REQUIRE( !sol.has_value() );
		CHECK( report_has_code(sol.report(), code::internal_error) );
		CHECK( !report_has_code(sol.report(), code::solver_error) );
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

	// One closed upper bound b: a <= b && e <= b && (b != c || (a < b &&
	// e < b)); its equivalence is checked in the REPL suite
	// (ba_qlt-qelim_weak_bounds_with_an_exclusion).
	TEST_CASE("disequalities beside several bounds and one closed bound are eliminated") {
		tref r = residual(
			"a : qlt <= x : qlt && e : qlt <= x : qlt && x : qlt <= b : qlt"
			" && x : qlt != c : qlt.");
		REQUIRE( r != nullptr );
		CHECK( !tau::get(r).find_top(is<node_t, tau::wff_ex>) );
	}
	// Several bounds on both sides, all closed, with an exclusion: left
	// alone.
	TEST_CASE("disequalities beside several bounds on both sides are left alone") {
		CHECK( residual(
			"a : qlt <= x : qlt && e : qlt <= x : qlt && x : qlt <= b : qlt"
			" && x : qlt <= f : qlt && x : qlt != c : qlt.") == nullptr );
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
		// bounds on one side only leave infinitely many points, whatever
		// is excluded
		tref one_sided = residual("a : qlt < x : qlt && x : qlt != b : qlt.");
		REQUIRE( one_sided != nullptr );
		CHECK( tau::get(one_sided).equals_T() );
		// a conjunct without the variable
		CHECK( residual(
			"a : qlt < x : qlt && x : qlt < b : qlt && a : qlt < c : qlt.")
			== nullptr );
		// the variable on both sides
		CHECK( residual(
			"a : qlt < x : qlt && x : qlt < x : qlt && x : qlt < b : qlt.")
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
	// asked about the variable of the binder at the top of text: parsing
	// renames bound variables, so sat() with x would ask about another one
	std::optional<bool> sat_binder(const char* text) {
		const tref binder = wff(text);
		return qlt_omcat_qe<node_t>(tau::get(binder)[0].first(), binder);
	}

	// GitHub #187: a compound term over a qlt variable is refused now
	// (qlt is no Boolean algebra); bounds on the variable itself decide.
	TEST_CASE("a compound term holding the variable is refused") {
		CHECK( !get_nso_rr<node_t>(tau::get(
			"(x : qlt & {3}:qlt) < {1}:qlt && x : qlt > {5}:qlt.")
			.value_or(nullptr)).has_value() );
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
		CHECK( sat_binder("ex x : qlt (x : qlt > {3}:qlt"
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
		CHECK( sat_binder("all x : qlt (x : qlt > {3}:qlt && y : qlt < {2}:qlt).")
			== false );
	}

	// More free parameters than the default cell cap. This universal
	// must be refuted by its own strict lower bound.
	TEST_CASE("all over a proper interval can be refuted without cells") {
		CHECK( sat_binder("all x : qlt (x : qlt > {3}:qlt && y : qlt < {2}:qlt"
			" && a : qlt < {2}:qlt && b : qlt < {2}:qlt).") == false );
	}

	// GitHub #188, ruled again on 2 December 2026: a bare 0 or 1 in a qlt
	// term is the rational, so a comparison with it stays an equation.
	TEST_CASE("a variable may equal the rational 0 or 1") {
		for (const char* src : { "x : qlt = 1.", "x : qlt = 0.",
			"1 = x : qlt.", "x : qlt != 1.", "x : qlt != 0." })
		{
			INFO(src);
			tref f = wff(src);
			CHECK( !tau::get(f).equals_F() );
			CHECK( !tau::get(f).equals_T() );
		}
		CHECK( tau::get(wff("x : qlt = {1}:qlt.")).find_top(
			is<node_t, tau::bf_eq>) != nullptr );
	}

	// The interval collector reads no implication, equivalence or exclusive
	// or; the cells read each by its truth table. x = 4 is below 5 and not
	// below 3, and x = 1 is 1 and not 0.
	TEST_CASE("the cells read an implication, an equivalence and an exclusive or") {
		CHECK( sat("x : qlt > {5}:qlt -> x : qlt < {3}:qlt.") == true );
		CHECK( sat_binder("all x : qlt (x : qlt < {3}:qlt -> x : qlt < {5}:qlt).")
			== true );
		CHECK( sat_binder("all x : qlt (x : qlt < {5}:qlt -> x : qlt < {3}:qlt).")
			== false );
		CHECK( sat_binder("all x : qlt (x : qlt > {5}:qlt <-> x : qlt > {3}:qlt).")
			== false );
		CHECK( sat_binder("ex x : qlt (x : qlt > {5}:qlt ^^ x : qlt > {3}:qlt).")
			== true );
		CHECK( sat("x : qlt = 1 -> x : qlt = 0.") == true );
		CHECK( sat_binder("all x : qlt (x : qlt = 1 -> x : qlt = 0).") == false );
	}

	// A binder of another variable is a quantifier the body states, which
	// the cells read: some point lies above x, and not every point does.
	TEST_CASE("a binder of another variable is read as part of the body") {
		CHECK( sat("ex y : qlt (y : qlt > x : qlt).") == true );
		CHECK( sat("all y : qlt (y : qlt > x : qlt).") == false );
	}
}

// A witness is a point in the first gap, or the only point left.
TEST_SUITE("pick witness") {

	qlt_interval interval(const qlt_rational& lo, qlt_bound lb,
		const qlt_rational& hi, qlt_bound hb)
	{
		return { { lo, lb }, { hi, hb }, {} };
	}

	bool inside(const qlt_interval& p, const qlt_rational& w) {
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

	TEST_CASE("exclusions split the interval in numeric order") {
		auto q = interval({0, 1}, qlt_bound::CLOSED, {4, 1}, qlt_bound::OPEN);
		q.excluded = { {3, 1}, {0, 1}, {-1, 1}, {1, 1} };
		// The first gap is (0,1), even though 2 is available later.
		CHECK(q.witness() == qlt_rational(1, 2));
		q.lower({1, 1}, qlt_bound::CLOSED);
		CHECK(q.witness() == qlt_rational(2, 1));
		q.upper({1, 1}, qlt_bound::CLOSED);
		CHECK_FALSE(q.witness().has_value());
	}

	TEST_CASE("below the least long long") {
		auto op = interval(neg_inf, qlt_bound::OPEN, least, qlt_bound::OPEN);
		auto wo = op.witness();
		REQUIRE(wo);
		CHECK(inside(op, *wo));
		auto closed = interval(neg_inf, qlt_bound::OPEN,
			least, qlt_bound::CLOSED);
		auto w = closed.witness();
		REQUIRE(w);
		CHECK(inside(closed, *w));
	}

	TEST_CASE("above the greatest long long") {
		auto op = interval(greatest, qlt_bound::OPEN, pos_inf, qlt_bound::OPEN);
		auto wo = op.witness();
		REQUIRE(wo);
		CHECK(inside(op, *wo));
		auto closed = interval(greatest, qlt_bound::CLOSED,
			pos_inf, qlt_bound::OPEN);
		auto w = closed.witness();
		REQUIRE(w);
		CHECK(inside(closed, *w));
	}

	TEST_CASE("between two close reciprocals") {
		// The midpoint's reduced denominator exceeds long long; the
		// witness is the simplest rational of the gap.
		auto q = interval(qlt_rational(1, 4000000009), qlt_bound::OPEN,
			qlt_rational(1, 4000000007), qlt_bound::OPEN);
		auto w = q.witness();
		REQUIRE(w);
		CHECK(inside(q, *w));
		CHECK(*w == qlt_rational(1, 4000000008));
	}
}

// A comparison of a named point with a number, both constants as a value
// read for an input stream holds them, holds for some places of the name and
// not for others: the hooks leave it standing. It is no verdict, and a
// candidate solution resting on it was accepted as holding.
TEST_SUITE("var_free_holds on a comparison the hooks leave") {
	TEST_CASE("a comparison of a named point with a number is undecided") {
		using desc = ba_descriptor<qlt, node_t>;
		const size_t type = get_ba_type_id<node_t>(qlt_type<node_t>());
		tref c = tau::get(tau::bf, desc::point_constant(type,
			qlt_rational::make_sym("c")));
		tref zero = tau::get(tau::bf, desc::point_constant(type,
			qlt_rational(0, 1)));
		tref eq = tau::build_bf_eq(c, zero);
		REQUIRE( !tau::get(eq).equals_T() );
		REQUIRE( !tau::get(eq).equals_F() );
		auto h = var_free_holds<node_t>(eq);
		CHECK( !h.has_value() );
		CHECK( report_has_code(h.report(), code::solver_error) );
	}
}
