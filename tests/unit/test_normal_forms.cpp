// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"
#include "normal_forms.h"
#include "normalizer.h"

#include <bit>
#include <random>

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "testing"

static tref nnt(tref fm) {
	auto r = normalize_non_temp<node_t>(fm);
	REQUIRE(r.has_value());
	return r.value();
}

TEST_SUITE("normal forms: mnf for wffs") {

	TEST_CASE("simple case: 1 parsed as a bf") {
		const char* sample = "1";
		tau::get_options opts;
		opts.parse.start = tau::bf;
		tref fm = tau::get(sample, opts).value_or(nullptr);
		REQUIRE( fm );
		CHECK( tau::get(fm)[0].is(tau::bf_t) );
	}

	TEST_CASE("simple case: T") {
		const char* sample = "T.";
		tref fm = tau::get(tau::get(sample).value())
			.find_top(is<node_t, tau::wff>);
		fm = unequal_to_not_equal<node_t>(nnt(fm));
		CHECK( tau::get(fm)[0].is(tau::wff_t) );
	}

	TEST_CASE("simple case: F") {
		const char* sample = "F.";
		tref fm = tau::get(tau::get(sample).value())
			.find_top(is<node_t, tau::wff>);
		fm = unequal_to_not_equal<node_t>(nnt(fm));
		CHECK( tau::get(fm)[0].is(tau::wff_f) );
	}

	TEST_CASE("simple case: X = 0") {
		using node = node_t;
		const char* sample = "X = 0.";
		tref spec = tau::get(sample).value_or(nullptr);
		TAU_LOG_TRACE << "spec: " << TAU_LOG_FM_DUMP(spec);
		tref fm = tt(spec) | tau::spec | tau::main | tau::wff | tt::ref;
		tref result = unequal_to_not_equal<node_t>(nnt(fm));
		TAU_LOG_TRACE << "fm:     " << TAU_LOG_FM_DUMP(fm);
		TAU_LOG_TRACE << "result: " << TAU_LOG_FM_DUMP(result);
		CHECK( tau::subtree_equals(fm, result) );
	}

	TEST_CASE("simple case: X != 0") {
		const char* sample = "X != 0.";

		tref fm = tt(tau::get(sample).value())
			| tau::spec | tau::main | tau::wff | tt::ref;
		fm = unequal_to_not_equal<node_t>(nnt(fm));
		trefs check_eq  = tau::get(fm).select_all(is<node_t, tau::bf_eq>);
		trefs check_neg = tau::get(fm).select_all(is<node_t, tau::wff_neg>);
		CHECK( check_eq.size() == 1 );
		CHECK( check_neg.size() == 1 );
	}

	TEST_CASE("simple case: X = 0 && Y = 0") {
		const char* sample = "X = 0 && Y = 0.";
		tref fm = tt(tau::get(sample).value())
			| tau::spec | tau::main | tau::wff | tt::ref;
		fm = unequal_to_not_equal<node_t>(nnt(fm));
		trefs check_and = tau::get(fm).select_all(is<node_t, tau::wff_and>);
		trefs check_eq = tau::get(fm).select_all(is<node_t, tau::bf_eq>);
		CHECK( check_and.size() == 1 );
		CHECK( check_eq.size() == 2 );
	}

	TEST_CASE("simple case: X != 0 && Y != 0") {
		const char* sample = "X != 0 && Y != 0.";
		tref fm = tt(tau::get(sample).value())
			| tau::spec | tau::main | tau::wff | tt::ref;
		fm = unequal_to_not_equal<node_t>(nnt(fm));
		trefs check_eq = tau::get(fm).select_all(is<node_t, tau::bf_eq>);
		trefs check_neg = tau::get(fm).select_all(is<node_t, tau::wff_neg>);
		trefs check_and = tau::get(fm).select_all(is<node_t, tau::wff_and>);
		CHECK( check_eq.size() == 2 );
		CHECK( check_neg.size() == 2 );
		CHECK( check_and.size() == 1 );
	}

	TEST_CASE("simple case: X = 0 || Y = 0") {
		const char* sample = "X = 0 || Y = 0.";
		tref fm = tt(tau::get(sample).value())
			| tau::spec | tau::main | tau::wff | tt::ref;
		fm = unequal_to_not_equal<node_t>(nnt(fm));
		trefs check_eq = tau::get(fm).select_all(is<node_t, tau::bf_eq>);
		trefs check_or = tau::get(fm).select_all(is<node_t, tau::wff_or>);
		CHECK( check_eq.size() == 2 );
		CHECK( check_or.size() == 1 );
	}

}

static constexpr const char* uninterp_constants_sample =
	"(<:c>' & <:b>' & <:b> | <:c>' & <:b>' & <:c> & <:b>' | <:c>' & <:c> & <:b> & <:b> | <:c>' & <:c> & <:b> & <:c> & <:b>') & <:a> | (<:b>' & <:c>' & <:b> | <:b>' & <:c>' & <:c> & <:b>' | <:c> & <:b> & <:c>' & <:b> | <:c> & <:b> & <:c>' & <:c> & <:b>') & <:a>' = 0.";

TEST_SUITE("normal forms: bf_reduce_canonical") {


	TEST_CASE("uninterpreted constants") {
		const char* sample = uninterp_constants_sample;
		tref fm = bf_reduce_canonical<node_t>()(
			tt(tau::get(sample).value())
			| tau::spec | tau::main | tau::wff | tt::ref).value();
		CHECK( tau::get(fm) == tau::get_T() );
	}

}

/*TEST_CASE("uninterpreted constants") {
	const char* sample = "(<:c>' & <:b>' & <:b> | <:c>' & <:b>' & <:c> & <:b>' | <:c>' & <:c> & <:b> & <:b> | <:c>' & <:c> & <:b> & <:c> & <:b>') & <:a> | (<:b>' & <:c>' & <:b> | <:b>' & <:c>' & <:c> & <:b>' | <:c> & <:b> & <:c>' & <:b> | <:c> & <:b> & <:c>' & <:c> & <:b>') & <:a>' = 0.";
	auto src = make_tau_source(sample);
	auto statement = (make_statement(src)
		| tau::spec
		| tau::main
		| tau::wff).value();
	auto result = statement | reduce_bf<Bool>;
	CHECK( result == _F<Bool> );
}*/

TEST_SUITE("normal forms: dnf_bf") {

	TEST_CASE("uninterpreted constants") {
		const char* sample = uninterp_constants_sample;
		tref fm = tt(tau::get(sample).value())
			| tau::spec | tau::main | tau::wff | tau::bf_eq
			| tau::bf | tt::ref;
		auto dnf_r = to_dnf<node_t, false>(fm);
		REQUIRE(dnf_r.has_value());
		CHECK( tau::get(dnf_r.value()).equals_0() );
	}

	/*TEST_CASE("uninterpreted constants") {
		const char* sample = " o1[2]' & ((<:a> & (<:a> & <:c> | <:b> & <:c>' "
			"& <:a>' | <:a> & <:b> & <:c>'))' & <:b> & (<:a> & <:c> | <:b> "
			"& <:c>' & <:a>' | <:a> & <:b> & <:c>')' | <:a> & (<:a> & <:c> "
			"| <:b> & <:c>' & <:a>' | <:a> & <:b> & <:c>') & (<:b> & (<:a> "
			"& <:c> | <:b> & <:c>' & <:a>' | <:a> & <:b> & <:c>')')') | o1[2] "
			"& ((<:a> & (<:a> & <:c> | <:b> & <:c>' & <:a>' | <:a> & <:b> "
			"& <:c>'))' & <:b> & (<:a> & <:c> | <:b> & <:c>' & <:a>' | <:a> "
			"& <:b> & <:c>')' | <:a> & (<:a> & <:c> | <:b> & <:c>' & <:a>' "
			"| <:a> & <:b> & <:c>') & (<:b> & (<:a> & <:c> | <:b> & <:c>' "
			"& <:a>' | <:a> & <:b> & <:c>')')')' = 0.";
		auto src = make_tau_source(sample);
		auto statement = (make_statement(src)
			| tau::spec
			| tau::main
			| tau::wff
			| tau::bf_eq
			| tau::bf).value();
		auto result = bf_boole_normal_form(statement);
		CHECK( result == _0<Bool> );
	}*/


}

TEST_SUITE("path_expressions") {
	TEST_CASE("1") {
		const char* sample = "(a=0||b=0)&&x=0&&y=0&&(p=0||f=0)&&(t=0||q=0).";
		tref fm = get_nso_rr(sample).value().main->get();
		for (tref path : expression_paths<node_t>(fm)) {
			trefs paths = get_cnf_wff_clauses<node_t>(path);
			CHECK(paths.size() == 5);
			for (tref p : paths) CHECK(tau::get(p).is(tau::wff));
		}
	}
	TEST_CASE("2") {
		const char* sample = "x&(vw|y&(t|z|s|r)|gk)";
		tref fm = get_bf_nso_rr("", sample).value().main->get();
		for (tref path : expression_paths<node_t>(fm)) {
			trefs paths = get_cnf_bf_clauses<node_t>(path);
			CHECK(paths.size() == 3);
			for (tref p : paths) CHECK(tau::get(p).is(tau::bf));
		}
	}
	TEST_CASE("3") {
		const char* sample = " (F ((a=0||b=0)&&x=0&&y=0&&(p=0||f=0)&&(t=0||q=0))) && (G x = 0) || (G y = 0) && (G k = 0).";
		tref fm = get_nso_rr(sample).value().main->get();
		for (tref path : expression_paths<node_t>(fm)) {
			trefs paths = get_cnf_wff_clauses<node_t>(path);
			CHECK(paths.size() == 2);
			for (tref p : paths) CHECK(tau::get(p).is(tau::wff));
		}
	}
	TEST_CASE("4") {
		const char* sample = " x = 0 && y = 0 && (ex z z = 0 && k = 0 || t = 0).";
		tref fm = get_nso_rr(sample).value().main->get();
		trefs p {expression_paths<node_t>(fm).begin(),
			expression_paths<node_t>(fm).end()};
		CHECK(p.size() == 1);
	}
	// A disjunction below a negation is no fork: !(X || Y) is one conjunct
	// of every path, and the two paths !X and !Y would make it !X || !Y.
	TEST_CASE("5") {
		// the second conjunct is a disjunction of two always statements:
		// a bare `(a = 0 || b = 0)` would be read as one always
		// statement, whose body is no fork
		const char* sample =
			"!((G x = 0) || (F y = 0)) && ((G a = 0) || (G b = 0)).";
		tref fm = get_nso_rr(sample).value().main->get();
		auto negated_disjunction = [](tref c) {
			const auto& t = tau::get(c);
			return t.child_is(tau::wff_neg)
				&& tau::get(t[0].first()).child_is(tau::wff_or);
		};
		size_t paths = 0;
		for (tref path : expression_paths<node_t>(fm)) {
			++paths;
			trefs conjuncts = get_cnf_wff_clauses<node_t>(path);
			CHECK(conjuncts.size() == 2);
			CHECK(std::ranges::count_if(conjuncts, negated_disjunction) == 1);
		}
		CHECK(paths == 2);
	}
	// apply() erases the same two paths, and the formula is then F
	TEST_CASE("6") {
		// the second conjunct is a disjunction of two always statements:
		// a bare `(a = 0 || b = 0)` would be read as one always
		// statement, whose body is no fork
		const char* sample =
			"!((G x = 0) || (F y = 0)) && ((G a = 0) || (G b = 0)).";
		tref fm = get_nso_rr(sample).value().main->get();
		size_t calls = 0;
		auto to_T = [&](tref) { ++calls; return tau::_T(); };
		tref res = expression_paths<node_t>(fm).apply(to_T);
		CHECK(calls == 2);
		CHECK(tau::get(res).equals_T());
	}
}

TEST_SUITE("get_leaves") {

	// Distinct atoms: the wff_or hook folds `A || A` into `A`, so a chain
	// of one repeated atom would collapse to a single leaf.
	static tref atom_n(size_t i) {
		return tau::build_bf_eq_0(
			tau::build_bf_variable("v" + std::to_string(i), 0));
	}

	TEST_CASE("left-deep or-spine of 300k clauses does not overflow the stack") {
		// The or-spine of a DNF is a left-deep binary chain, so a recursive
		// flatten needs one frame per clause (nomic ratchet / GitHub #90).
		const size_t n = 300000;
		tref first = atom_n(0);
		tref fm = first;
		for (size_t i = 1; i < n; ++i) fm = tau::build_wff_or(fm, atom_n(i));
		trefs leaves = get_dnf_wff_clauses<node_t>(fm);
		CHECK(leaves.size() == n);
		// Leaves are the subtrees as they sit in the spine (sibling links
		// included), so compare trees, not trefs.
		CHECK(tau::get(leaves.front()) == tau::get(first));
		CHECK(tau::get(leaves.back()) == tau::get(atom_n(n - 1)));
	}

	TEST_CASE("shared subtrees keep their multiplicity and order") {
		// (a || b) || (b || c)  ->  [a, b, b, c]: b is reached through two
		// parents and must be spliced in twice, in spine order.
		tref a = atom_n(0), b = atom_n(1), c = atom_n(2);
		tref fm = tau::build_wff_or(tau::build_wff_or(a, b),
			tau::build_wff_or(b, c));
		trefs leaves = get_dnf_wff_clauses<node_t>(fm);
		REQUIRE(leaves.size() == 4);
		auto same = [](tref l, tref r) { return tau::get(l) == tau::get(r); };
		CHECK(same(leaves[0], a)); CHECK(same(leaves[1], b));
		CHECK(same(leaves[2], b)); CHECK(same(leaves[3], c));
	}
}

TEST_SUITE("normal forms: onf") {

	/* TEST_CASE("T") {
		const char* sample = "T.";
		auto sample_src = make_tau_source(sample);
		sbf_ba_factory bf;
		auto sample_formula = make_nso_rr_using_factory<sbf_ba_factory_t, sbf_ba>(sample_src, bf);
		auto nts = std::get<tau_source_sym>(sample_formula.main->value).nts;
		auto var = make_node<tau_sym<sbf_ba>>(tau_source_sym(tau::variable, nts), {});
		auto result = onf(sample_formula.main, var);
		auto check = result | tau::wff_t;
		CHECK( check.has_value() );
		CHECK( true );
	}*/

	// NF-N2: onf_subformula used to key its replacement map with the
	// re-normalized equation node (a no-op unless the equation was already
	// in `f eq 0` form) and only searched the LHS operand for the target
	// variable, so "y = x" (variable on the RHS) was silently left
	// untransformed while the equivalent "x = y" was handled correctly.
	TEST_CASE("variable on either side of the equation is transformed the same way") {
		tref x = build_variable<node_t>("x", tau_type_id<node_t>());
		tref fm_lhs = get_nso_rr("x = y.").value().main->get();
		tref fm_rhs = get_nso_rr("y = x.").value().main->get();
		auto result_lhs_r = onf<node_t>(fm_lhs, x);
		REQUIRE(result_lhs_r.has_value());
		tref result_lhs = result_lhs_r.value();
		auto result_rhs_r = onf<node_t>(fm_rhs, x);
		REQUIRE(result_rhs_r.has_value());
		tref result_rhs = result_rhs_r.value();
		CHECK(tau::get(result_lhs).to_str() == tau::get(result_rhs).to_str());
		// a genuine onf transformation replaces the bare equation
		CHECK(tau::get(result_rhs).to_str() != tau::get(fm_rhs).to_str());
	}

	// NF-5: onf_wff::operator() rewrote the body returned by
	// get_inner_quantified_wff and returned *only* that body, dropping the
	// binder and everything above it -- so `onf` on a quantified formula
	// silently returned a formula with a different meaning.  The existing
	// tests were all quantifier-free, so the branch was uncovered.
	TEST_CASE("onf keeps the quantifier prefix") {
		tref x = build_variable<node_t>("x", tau_type_id<node_t>());
		tref fm = get_nso_rr("ex y (x = y).").value().main->get();
		REQUIRE( tau::get(fm).find_top(is<node_t, tau::wff_ex>) != nullptr );
		auto result_r = onf<node_t>(fm, x);
		REQUIRE(result_r.has_value());
		tref result = result_r.value();
		CHECK( tau::get(result).find_top(is<node_t, tau::wff_ex>) != nullptr );
	}

	// onf_subformula used to rewrite only the first equation found in a
	// clause, and nothing at all when that equation did not mention the
	// variable.  Every equation mentioning the variable must be rewritten.
	TEST_CASE("equation without the variable does not block a later equation") {
		tref x = build_variable<node_t>("x", tau_type_id<node_t>());
		tref fm = get_nso_rr("y = 0 && x | z = 0.").value().main->get();
		auto result_r = onf<node_t>(fm, x);
		REQUIRE(result_r.has_value());
		CHECK(tau::get(result_r.value()).to_str()
			!= tau::get(fm).to_str());
	}

	// Control: the equation mentioning the variable comes first, which was
	// already handled before.
	TEST_CASE("equation with the variable first is rewritten") {
		tref x = build_variable<node_t>("x", tau_type_id<node_t>());
		tref fm = get_nso_rr("x | z = 0 && y = 0.").value().main->get();
		auto result_r = onf<node_t>(fm, x);
		REQUIRE(result_r.has_value());
		CHECK(tau::get(result_r.value()).to_str()
			!= tau::get(fm).to_str());
	}

	TEST_CASE("all equations mentioning the variable are rewritten") {
		tref x = build_variable<node_t>("x", tau_type_id<node_t>());
		tref fm = get_nso_rr("x | y = 0 && x | z = 0.").value().main->get();
		auto result_r = onf<node_t>(fm, x);
		REQUIRE(result_r.has_value());
		std::string s = tau::get(result_r.value()).to_str();
		for (const char* eq : { "x | y = 0.", "x | z = 0." }) {
			std::string e = tau::get(
				get_nso_rr(eq).value().main->get()).to_str();
			CHECK(s.find(e) == std::string::npos);
		}
	}

	// The bf_neq loop of onf_subformula: a `!=` atom mentioning the onf
	// variable is rebuilt as the two negated inclusions
	// f_0 & x' != 0 || x & f_1' != 0, here the cofactor clauses
	// xy' != 0 || x'y != 0 (conjunct order is interning-order dependent,
	// so both orders are accepted).
	TEST_CASE("bf_neq atoms mentioning the variable are order-normalized") {
		tref x = build_variable<node_t>("x", tau_type_id<node_t>());
		tref fm = get_nso_rr("x != y.").value().main->get();
		auto result_r = onf<node_t>(fm, x);
		REQUIRE(result_r.has_value());
		tref result = result_r.value();
		std::string s = tau::get(result).to_str();
		CHECK(( s == "yx' != 0 || xy' != 0"
			|| s == "xy' != 0 || yx' != 0" ));
	}

	// The bounds are inclusions of the Boolean algebra. bv compares
	// numbers with `<=`, so the inclusion is written out: `x <= { 2 }`
	// would hold for x = 1 too, which `x & { 1 } = 0` excludes.
	TEST_CASE("an algebra with its own order gets the inclusion written out") {
		for (const char* sample : { "x:bv[2] & {1}:bv[2] = 0.",
			"x:bv[2] & {1}:bv[2] != 0.",
			"x:bv[2]' & {1}:bv[2] = 0.",
			"x:bv[2] & y = 0." })
		{
			tref fm = get_nso_rr(sample).value().main->get();
			tref x = tau::get(fm).find_top([](tref n) {
				return tau::get(n).is(tau::bf)
					&& tau::get(n).child_is(tau::variable)
					&& get_var_name<node_t>(tau::get(n).first()) == "x";
			});
			REQUIRE(x);
			auto result_r = onf<node_t>(fm, x);
			REQUIRE(result_r.has_value());
			const std::string s = tau::get(result_r.value()).to_str();
			CAPTURE(sample);
			CAPTURE(s);
			CHECK( s.find("<=") == std::string::npos );
			CHECK( !tau::get(result_r.value()).find_top([](tref n) {
				return tau::get(n).is(tau::bf_lteq)
					|| tau::get(n).is(tau::bf_nlteq); }) );
		}
	}

	// A bf_neq NOT mentioning the variable is skipped (the `continue`
	// guard at the top of the loop), while one mentioning it in the same
	// formula is still transformed.
	TEST_CASE("bf_neq atoms without the variable are left untouched") {
		tref x = build_variable<node_t>("x", tau_type_id<node_t>());
		tref fm = get_nso_rr("x != y && z != w.").value().main->get();
		auto result_r = onf<node_t>(fm, x);
		REQUIRE(result_r.has_value());
		tref result = result_r.value();
		std::string s = tau::get(result).to_str();
		// z != w survives untouched, x != y is decomposed away
		CHECK( s.find("z != w") != std::string::npos );
		CHECK( s.find("x != y") == std::string::npos );
	}
}

TEST_SUITE("normal forms: atm_formula_order_for_simplification") {

	// The comparator behind boole_normal_form's stable_sort of BDD atoms.
	// Priority: (1) initial-time atoms before lookback atoms, lowest
	// initial first; (2) among lookback atoms, higher lookback (max
	// shift) first, then lowest high time point... then (3) fewer free io
	// variables first; atoms without io variables always sort last.
	TEST_CASE("comparator arms") {
		auto atom = [](const char* sample) {
			tref fm = get_nso_rr(sample).value().main->get();
			tref a = tau::get(fm).find_top(
					is_atomic_bdd_var<node_t>);
			REQUIRE( a != nullptr );
			return a;
		};
		auto& cmp = atm_formula_order_for_simplification<node_t>;
		tref a0  = atom("o1[0] = 0.");
		tref a1  = atom("o1[1] = 0.");
		tref at  = atom("always o1[t] = 0.");
		tref at1 = atom("always o1[t-1] = 0.");
		tref at2 = atom("always o1[t-2] = 0.");
		tref a2io  = atom("o1[0] = i1[0].");
		tref ahigh = atom("o1[0] = i1[1].");
		tref clow  = atom("always o1[t] = i1[t-1].");
		tref x   = atom("x = 0.");
		// initial atoms: lowest initial time point first
		CHECK(  cmp(a0, a1) );
		CHECK( !cmp(a1, a0) );
		// irreflexive (strict weak ordering)
		CHECK( !cmp(a0, a0) );
		// lookback atoms: higher lookback wins
		CHECK(  cmp(at1, at) );
		CHECK( !cmp(at, at1) );
		CHECK(  cmp(at2, at1) );
		// initial atoms sort before lookback atoms
		CHECK(  cmp(a0, at) );
		CHECK( !cmp(at, a0) );
		// atoms without io variables always sort last
		CHECK( !cmp(x, a0) );
		CHECK(  cmp(a0, x) );
		// same lowest initial: lower highest initial wins
		CHECK(  cmp(a0, ahigh) );
		CHECK( !cmp(ahigh, a0) );
		// same lowest/highest initial: fewer io variables first
		CHECK(  cmp(a0, a2io) );
		CHECK( !cmp(a2io, a0) );
		// same lookback: higher high time point wins
		CHECK(  cmp(at1, clow) );
		CHECK( !cmp(clow, at1) );
		// same lookback and high time point: fewer io variables first
		tref c2io = atom("always o1[t-1] = i1[t-1].");
		CHECK(  cmp(at1, c2io) );
		CHECK( !cmp(c2io, at1) );
	}
}

TEST_SUITE("GetNewUninterpretedConstant") {

	// NF-2: get_new_uninterpreted_constant used to substr+stoi every
	// uconst_name in fm unconditionally, throwing on any uconst whose name
	// did not follow the "name" + digits convention (the header doc claims
	// a prefix filter that did not exist in the implementation).
	TEST_CASE("uconsts not matching the requested name prefix are ignored") {
		tref foreign = build_bf_uconst<node_t>("", "c", tau_type_id<node_t>());
		tref fm = tau::build_bf_eq(foreign, tau::_0(tau_type_id<node_t>()));
		tref result = get_new_uninterpreted_constant<node_t>(fm, "split",
			tau_type_id<node_t>());
		REQUIRE(result != nullptr);
		trefs names = tau::get(result).select_top(is<node_t, tau::uconst_name>);
		REQUIRE(names.size() == 1);
		CHECK(tau::get(names[0]).get_string() == ":split1");
	}

	TEST_CASE("fresh constant is numbered one past the largest matching suffix") {
		tref c1 = build_bf_uconst<node_t>("", "split1", tau_type_id<node_t>());
		tref c3 = build_bf_uconst<node_t>("", "split3", tau_type_id<node_t>());
		tref fm = tau::build_bf_or(c1, c3);
		tref result = get_new_uninterpreted_constant<node_t>(fm, "split", tau_type_id<node_t>());
		trefs names = tau::get(result).select_top(is<node_t, tau::uconst_name>);
		REQUIRE(names.size() == 1);
		CHECK(tau::get(names[0]).get_string() == ":split4");
	}

	// Freshness fix (normalizer.tmpl.h): two mints from different, mutually
	// unaware formulas (each with no uconst of the family in sight, so both
	// would locally compute the same "next" numeral) must still come out
	// distinct -- otherwise hash-consing would silently alias them into the
	// same node.
	TEST_CASE("two mints from different formulas never collide") {
		tref fm_a = tau::_1(tau_type_id<node_t>());
		tref fm_b = tau::_1(tau_type_id<node_t>());
		tref a = get_new_uninterpreted_constant<node_t>(
			fm_a, "freshtest", tau_type_id<node_t>());
		tref b = get_new_uninterpreted_constant<node_t>(
			fm_b, "freshtest", tau_type_id<node_t>());
		trefs names_a = tau::get(a).select_top(is<node_t, tau::uconst_name>);
		trefs names_b = tau::get(b).select_top(is<node_t, tau::uconst_name>);
		REQUIRE(names_a.size() == 1);
		REQUIRE(names_b.size() == 1);
		CHECK(tau::get(names_a[0]).get_string()
			!= tau::get(names_b[0]).get_string());
	}
}

// NF-4/NF-22: fold_trivial_quantifiers had zero direct unit tests. It folds
// `ex x T/F` and `all x T/F` down to their (constant) body.
TEST_SUITE("FoldTrivialQuantifiers") {
	TEST_CASE("existential quantifier over T folds to T") {
		tref x = build_variable<node_t>("x", tau_type_id<node_t>());
		tref fm = tau::build_wff_ex(x, tau::_T(), false);
		tref res = fold_trivial_quantifiers<node_t>(fm);
		CHECK( tau::get(res).equals_T() );
	}

	TEST_CASE("existential quantifier over F folds to F") {
		tref x = build_variable<node_t>("x", tau_type_id<node_t>());
		tref fm = tau::build_wff_ex(x, tau::_F(), false);
		tref res = fold_trivial_quantifiers<node_t>(fm);
		CHECK( tau::get(res).equals_F() );
	}

	TEST_CASE("universal quantifier over T folds to T") {
		tref x = build_variable<node_t>("x", tau_type_id<node_t>());
		tref fm = tau::build_wff_all(x, tau::_T(), false);
		tref res = fold_trivial_quantifiers<node_t>(fm);
		CHECK( tau::get(res).equals_T() );
	}

	TEST_CASE("universal quantifier over F folds to F") {
		tref x = build_variable<node_t>("x", tau_type_id<node_t>());
		tref fm = tau::build_wff_all(x, tau::_F(), false);
		tref res = fold_trivial_quantifiers<node_t>(fm);
		CHECK( tau::get(res).equals_F() );
	}

	TEST_CASE("non-trivial quantifier body is left untouched (control)") {
		// ex x (x = 0): the body is neither T nor F, so nothing is folded.
		tref fm = get_nso_rr("ex x x = 0.").value().main->get();
		tref res = fold_trivial_quantifiers<node_t>(fm);
		CHECK( tau::get(res).find_top(is_quantifier<node_t>) != nullptr );
	}
}

// NF-4: has_no_boolean_combs_of_models had zero direct unit tests. It
// rejects formulas that combine several "always"/"sometimes"-wrapped models
// with Boolean connectives, while allowing a plain non-temporal formula or a
// single top-level `always` wrapper.
TEST_SUITE("HasNoBooleanCombsOfModels") {
	TEST_CASE("plain non-temporal formula satisfies the predicate") {
		tref fm = get_nso_rr("x = 0.").value().main->get();
		CHECK( has_no_boolean_combs_of_models<node_t>(fm).value() );
	}

	TEST_CASE("single top-level always wrapper satisfies the predicate") {
		tref fm = get_nso_rr("always x = 0.").value().main->get();
		CHECK( has_no_boolean_combs_of_models<node_t>(fm).value() );
	}

	TEST_CASE("boolean combination of two models violates the predicate") {
		// (always x=0) && (always y=0): a Boolean (&&) combination of two
		// "always"-wrapped models, which is exactly what the predicate must
		// reject.
		tref fm = get_nso_rr(
			"(always x = 0) && (always y = 0).").value().main->get();
		CHECK( !has_no_boolean_combs_of_models<node_t>(fm).value() );
	}

	TEST_CASE("nested always under always violates the predicate") {
		// "always (always x = 0)." is rejected at parse time (nesting of
		// temporal quantifiers is not allowed as source syntax), so the
		// nested-always tree is built directly instead.
		tref x = build_bf_variable<node_t>("x", tau_type_id<node_t>());
		tref inner = tau::build_bf_eq(x, tau::_0(tau_type_id<node_t>()));
		tref fm = tau::build_wff_always(tau::build_wff_always(inner));
		CHECK( !has_no_boolean_combs_of_models<node_t>(fm).value() );
	}

	// S and T are decided by the LTL(ABA) pipeline like U, so they exempt
	// the formula as U does.
	TEST_CASE("past operators exempt the formula like until") {
		const char* models = "(always o1[t] = 0) || (always o2[t] = 0)";
		for (const char* op : { "until", "since", "trigger" }) {
			CAPTURE( op );
			std::string spec = std::string("(") + models
				+ ") && ((o3[t] = 0) " + op + " (o4[t] = 0)).";
			auto parsed = get_nso_rr(spec.c_str());
			REQUIRE( parsed.has_value() );
			auto res = has_no_boolean_combs_of_models<node_t>(
				parsed.value().main->get());
			REQUIRE( res.has_value() );
			CHECK( res.value() );
		}
	}
}

// NF-4: are_nso_equivalent and is_nso_impl had zero direct unit tests; only
// exercised indirectly through normalizer/simplify_temporal_clause paths.
TEST_SUITE("AreNsoEquivalentAndIsNsoImpl") {
	TEST_CASE("are_nso_equivalent: true for semantically equal but "
		  "syntactically different formulas")
	{
		// x=0  and  !(x!=0)  are equivalent, but structurally different,
		// so this exercises the full normalize_non_temp based check
		// rather than the structural/ref fast paths.
		tref n1 = get_nso_rr("x = 0.").value().main->get();
		tref n2 = get_nso_rr("!(x != 0).").value().main->get();
		CHECK( are_nso_equivalent<node_t>(n1, n2).value() );
	}

	TEST_CASE("are_nso_equivalent: false for non-equivalent formulas") {
		tref n1 = get_nso_rr("x = 0.").value().main->get();
		tref n2 = get_nso_rr("y = 0.").value().main->get();
		CHECK( !are_nso_equivalent<node_t>(n1, n2).value() );
	}

	TEST_CASE("is_nso_impl: true when the antecedent is stronger") {
		// x=0 && y=0  implies  x=0
		tref n1 = get_nso_rr("x = 0 && y = 0.").value().main->get();
		tref n2 = get_nso_rr("x = 0.").value().main->get();
		CHECK( is_nso_impl<node_t>(n1, n2).value() );
	}

	TEST_CASE("is_nso_impl: false when the consequent is stronger") {
		// x=0  does not imply  x=0 && y=0 (y is unconstrained)
		tref n1 = get_nso_rr("x = 0.").value().main->get();
		tref n2 = get_nso_rr("x = 0 && y = 0.").value().main->get();
		CHECK( !is_nso_impl<node_t>(n1, n2).value() );
	}

	// GitHub #82: the implication used to be closed over every free
	// variable and normalized in one piece, so an antecedent/consequent
	// pair whose atoms fall into many variable-disjoint components (the
	// shape of the steps of a spec accumulating N clauses)
	// paid for one N-component Boole decomposition per check. It is now
	// decided per consequent conjunct against the antecedent conjuncts
	// its variables connect to. These pin the exactness of that split.
	TEST_CASE("is_nso_impl (#82): per-conjunct decomposition, all implied") {
		tref n1 = get_nso_rr("x = 0 && y = 0 && z = 0.").value().main->get();
		tref n2 = get_nso_rr("x = 0 && (y = 0 || w = 1).").value().main->get();
		CHECK( is_nso_impl<node_t>(n1, n2).value() );
	}

	TEST_CASE("is_nso_impl (#82): one unconnected conjunct is not implied") {
		// w is untouched by the antecedent, so `w = 0` is not implied even
		// though every other conjunct is.
		tref n1 = get_nso_rr("x = 0 && y = 0.").value().main->get();
		tref n2 = get_nso_rr("x = 0 && y = 0 && w = 0.").value().main->get();
		CHECK( !is_nso_impl<node_t>(n1, n2).value() );
	}

	TEST_CASE("is_nso_impl (#82): an unsatisfiable unconnected antecedent "
		  "component makes the implication vacuous")
	{
		// `x = 0 && x = 1` (over sbf, x = 1 means x is the top element)
		// is unsatisfiable, and it shares no variable with `w = 0`, so
		// deciding `w = 0` against its own (empty) component alone would
		// say false; the whole implication still holds because the
		// antecedent is unsatisfiable.
		tref n1 = get_nso_rr("x = 0 && x = 1 && y = 0.").value().main->get();
		tref n2 = get_nso_rr("y = 0 && w = 0.").value().main->get();
		CHECK( is_nso_impl<node_t>(n1, n2).value() );
	}

	TEST_CASE("is_nso_impl (#82): chained sharing merges components") {
		// z = 0 follows from x = 0 only through y: x=0 -> y=0 -> z=0, so
		// the component of `z = 0` must pull in both antecedent conjuncts.
		tref n1 = get_nso_rr(
			"x = 0 && (x != 0 || y = 0) && (y != 0 || z = 0).")
			.value().main->get();
		tref n2 = get_nso_rr("z = 0.").value().main->get();
		CHECK( is_nso_impl<node_t>(n1, n2).value() );
	}

	TEST_CASE("is_nso_impl (#82): 40 disjoint-support components") {
		// The reporter's shape, at a size the monolithic check could not
		// finish: N clauses with pairwise disjoint support, each implied
		// by its own antecedent clause.
		std::string a, c;
		for (int k = 0; k < 40; ++k) {
			std::string xk = "x" + std::to_string(k),
				yk = "y" + std::to_string(k);
			a += std::string(k ? " && " : "") + xk + " = 0 && " + yk + " = 0";
			c += std::string(k ? " && " : "") + "(" + xk + " != 0 || " + yk + " = 0)";
		}
		tref n1 = get_nso_rr((a + ".").c_str()).value().main->get();
		tref n2 = get_nso_rr((c + ".").c_str()).value().main->get();
		CHECK( is_nso_impl<node_t>(n1, n2).value() );
		// ... and a single broken component is detected.
		tref n3 = get_nso_rr((c + " && (x7 != 0 || y7 = 1).").c_str())
			.value().main->get();
		CHECK( !is_nso_impl<node_t>(n1, n3).value() );
	}
}

// NF-9: reduce_paths and join_paths (dense 0/1/2 path-vector reduction, used
// by bf_reduced_dnf) had no direct unit test; they were
// only exercised indirectly through the BfReducedDNF suite. `2` denotes an
// irrelevant/don't-care variable position.
TEST_SUITE("ReducePathsAndJoinPaths") {
	TEST_CASE("reduce_paths: merges an assignment at Hamming distance 1") {
		// existing path: x=0,y=0 ; new assignment: x=1,y=0
		// -> merge into x=irrelevant,y=0
		std::vector<int_t> i{1, 0};
		std::vector<std::vector<int_t>> paths{ {0, 0} };
		bool merged = reduce_paths(i, paths, 2);
		CHECK( merged );
		REQUIRE( paths.size() == 1 );
		CHECK( paths[0] == std::vector<int_t>{2, 0} );
	}

	TEST_CASE("reduce_paths: full collapse clears the path set") {
		// single variable: existing path x=0, new assignment x=1
		// covers both values -> the whole path set collapses (tautology)
		std::vector<int_t> i{1};
		std::vector<std::vector<int_t>> paths{ {0} };
		bool merged = reduce_paths(i, paths, 1);
		CHECK( merged );
		CHECK( paths.empty() );
	}

	TEST_CASE("reduce_paths: distance-2 assignment is not merged") {
		std::vector<int_t> i{1, 1};
		std::vector<std::vector<int_t>> paths{ {0, 0} };
		bool merged = reduce_paths(i, paths, 2);
		CHECK( !merged );
		REQUIRE( paths.size() == 1 );
		CHECK( paths[0] == std::vector<int_t>{0, 0} );
	}

	TEST_CASE("reduce_paths: differing don't-cares are incompatible") {
		// path has y=irrelevant while the assignment fixes y=1: even
		// though x differs, the differing irrelevant variable makes the
		// two incompatible for merging purposes.
		std::vector<int_t> i{1, 1};
		std::vector<std::vector<int_t>> paths{ {2, 0} };
		bool merged = reduce_paths(i, paths, 2);
		CHECK( !merged );
		REQUIRE( paths.size() == 1 );
		CHECK( paths[0] == std::vector<int_t>{2, 0} );
	}

	TEST_CASE("join_paths: merges complementary paths at Hamming distance 1") {
		// x=0,y=0 and x=1,y=0 -> x=irrelevant,y=0
		std::vector<std::vector<int_t>> paths{ {0, 0}, {1, 0} };
		join_paths(paths);
		REQUIRE( paths.size() == 1 );
		CHECK( paths[0] == std::vector<int_t>{2, 0} );
	}

	TEST_CASE("join_paths: a subsumed (subset) path is removed") {
		// x=1,y=irrelevant already covers x=1,y=0 -> the more specific
		// path is redundant and gets erased, regardless of input order.
		std::vector<std::vector<int_t>> paths1{ {1, 2}, {1, 0} };
		join_paths(paths1);
		REQUIRE( paths1.size() == 1 );
		CHECK( paths1[0] == std::vector<int_t>{1, 2} );

		std::vector<std::vector<int_t>> paths2{ {1, 0}, {1, 2} };
		join_paths(paths2);
		REQUIRE( paths2.size() == 1 );
		CHECK( paths2[0] == std::vector<int_t>{1, 2} );
	}

	TEST_CASE("join_paths: unrelated paths are left untouched (control)") {
		std::vector<std::vector<int_t>> paths{ {0, 0}, {1, 1} };
		join_paths(paths);
		CHECK( paths.size() == 2 );
	}
}

// The loops over path vectors build no tree nodes, so the polls of the tree
// store never reach them: reduce_paths and join_paths must poll the limits of
// the command themselves.
TEST_SUITE("PathReductionsPollTheLimits") {
	using paths_t = std::vector<std::vector<int_t>>;

	// The limit @p f reached, run as a command whose time limit passed
	// before it started, with a whole poll period before the next check;
	// none when @p f returned.
	template <typename F>
	static limit_kind past_the_time_limit(F&& f) {
		const size_t saved = time_limit_param;
		time_limit_param = 1;
		limit_kind reached = limit_kind::none;
		{
			limits_scope command;
			limits().deadline = limits_state::clock::now();
			limits_countdown = limits_poll_period;
			try { f(); }
			catch (const limit_reached& e) { reached = e.kind; }
		}
		time_limit_param = saved;
		return reached;
	}

	// The 2^(len-1) paths of the parity function: every two differ in at
	// least two positions, so no path resolves or subsumes another.
	static paths_t parity_paths(size_t len) {
		paths_t paths;
		for (size_t m = 0; m < (size_t{1} << len); ++m) {
			if (std::popcount(m) % 2) continue;
			std::vector<int_t> path(len);
			for (size_t k = 0; k < len; ++k)
				path[k] = (m >> k) & 1 ? 1 : -1;
			paths.push_back(std::move(path));
		}
		return paths;
	}

	TEST_CASE("join_paths of many unrelated paths ends at the time limit") {
		// 2048 paths of 12 positions: too many index lookups, so every
		// pair is compared
		paths_t paths = parity_paths(12);
		CHECK( !acting_pairs_paths::applies(paths) );
		CHECK( past_the_time_limit([&] { join_paths(paths); })
			== limit_kind::time );
	}

	TEST_CASE("join_paths of many unrelated paths outside a command "
		"leaves them (control)")
	{
		paths_t paths = parity_paths(12);
		join_paths(paths);
		CHECK( paths == parity_paths(12) );
	}

	TEST_CASE("reduce_paths over many paths ends at the time limit") {
		paths_t paths = parity_paths(14);
		std::vector<int_t> i = paths.back();
		CHECK( past_the_time_limit([&] { reduce_paths(i, paths, 14); })
			== limit_kind::time );
	}

	TEST_CASE("reduce_paths over many paths outside a command finds "
		"no merge (control)")
	{
		paths_t paths = parity_paths(14);
		std::vector<int_t> i = paths.back();
		CHECK( !reduce_paths(i, paths, 14) );
	}

	TEST_CASE("a few paths pass a passed time limit before the next "
		"check (control)")
	{
		paths_t paths{ {0, 0}, {1, 0} };
		CHECK( past_the_time_limit([&] { join_paths(paths); })
			== limit_kind::none );
		CHECK( paths.size() == 1 );
	}
}

// The path reductions for many paths (resolving_paths in collect_paths,
// acting_pairs_paths in join_paths) give the paths, in the order, that the
// scans over all paths give: reduce_paths on each added path, and
// join_every_pair.
TEST_SUITE("PathReductionsForManyPaths") {
	using paths_t = std::vector<std::vector<int_t>>;

	// n paths of len positions, each position decided with probability
	// 2 / (2 + irrelevant), holding 1 or `other`
	static paths_t random_paths(std::mt19937& rng, size_t n, size_t len,
		unsigned irrelevant, int_t other)
	{
		paths_t paths(n, std::vector<int_t>(len, 2));
		for (auto& path : paths)
			for (auto& v : path) {
				const unsigned r = static_cast<unsigned>(rng() % (2 + irrelevant));
				if (r < 2) v = r ? 1 : other;
			}
		return paths;
	}

	// The paths collect_paths keeps: reduce_paths on each added path, as
	// before resolving_paths, or resolving_paths.
	static paths_t collect_by_scan(const paths_t& added) {
		paths_t paths;
		for (auto i : added) {
			if (std::ranges::all_of(i, [](int_t v) { return v == 2; }))
				return {};
			if (!reduce_paths(i, paths, i.size()))
				paths.emplace_back(std::move(i));
			else {
				std::erase_if(paths,
					[](const auto& v) { return v.empty(); });
				if (paths.empty()) return {};
			}
		}
		return paths;
	}
	static paths_t collect_resolving(const paths_t& added) {
		resolving_paths resolved;
		for (auto i : added) {
			if (std::ranges::all_of(i, [](int_t v) { return v == 2; }))
				return {};
			if (resolved.add(std::move(i))
				== resolving_paths::added::constant) return {};
		}
		return resolved.take();
	}

	TEST_CASE("resolving_paths resolves as reduce_paths does") {
		std::mt19937 rng(20261213);
		for (size_t trial = 0; trial < 2000; ++trial) {
			const size_t len = 1 + rng() % (trial % 7 ? 8 : 40);
			const size_t n = rng() % (trial % 5 ? 30 : 300);
			const paths_t added = random_paths(rng, n, len,
				static_cast<unsigned>(rng() % 5), -1);
			CAPTURE(trial);
			CHECK( collect_resolving(added) == collect_by_scan(added) );
		}
	}

	// The paths join_paths leaves, position by position for every pair: a path that
	// another one covers goes, and of two that differ in one decided position the
	// more specific one loses it, or both become one.
	static void join_every_pair(paths_t& paths) {
		std::vector<char> alive(paths.size(), 1);
		for (size_t i = 0; i < paths.size(); ++i)
			for (size_t j = 0; alive[i] && j < paths.size(); ++j) {
				if (i == j || !alive[j]) continue;
				auto &a = paths[i], &b = paths[j];
				size_t differ = 0, pos = 0;
				bool only_i = false, only_j = false;
				for (size_t k = 0; k < a.size(); ++k) {
					if (a[k] == b[k]) continue;
					if (b[k] == 2) only_i = true;
					else if (a[k] == 2) only_j = true;
					else ++differ, pos = k;
				}
				if (differ > 1 || (only_i && only_j)) continue;
				if (differ == 0) alive[only_i ? i : j] = 0;
				else if (only_i) a[pos] = 2;
				else {
					b[pos] = 2;
					if (!only_j) alive[i] = 0;
				}
			}
		size_t k = 0;
		std::erase_if(paths, [&](const auto&) { return !alive[k++]; });
	}

	TEST_CASE("join_paths over the acting pairs walks as over all pairs") {
		std::mt19937 rng(1213);
		size_t walked_pairs = 0;
		for (size_t trial = 0; trial < 800; ++trial) {
			const size_t len = 1 + rng() % (trial % 7 ? 9 : 60);
			const size_t n = trial % 3 ? rng() % 40 : 64 + rng() % 300;
			const unsigned irrelevant = static_cast<unsigned>(len > 20
				? 20 + rng() % 40 : rng() % 6);
			// the values clause_to_vector writes, and 0 and 1
			const int_t other = trial % 11 ? -1 : 0;
			paths_t paths = random_paths(rng, n, len, irrelevant,
				other);
			// and the same after collect_paths' resolutions
			if (trial % 2 && other == -1)
				paths = collect_by_scan(paths);
			paths_t by_position = paths, joined = paths,
				by_pairs = paths;
			join_every_pair(by_position);
			join_paths(joined);
			CAPTURE(trial);
			CHECK( joined == by_position );
			if (acting_pairs_paths::applies(paths)) ++walked_pairs;
			// also where join_paths compares all pairs
			if (by_pairs.size() > 1) {
				acting_pairs_paths(by_pairs).join();
				CHECK( by_pairs == by_position );
			}
		}
		CHECK( walked_pairs > 0 );
	}

	TEST_CASE("join_paths over the paths of a distributed product") {
		// the paths of a product of factors, each a choice of options over
		// positions of its own: an option decides one position, the last
		// one two, and the signs are drawn. Paths resolve on a sign, and
		// a path with the last option of a factor is subsumed by one with
		// its first.
		std::mt19937 rng(42);
		const size_t factors = 6, options = 4;
		paths_t paths;
		std::vector<size_t> choice(factors, 0);
		for (bool more = true; more;) {
			std::vector<int_t> path(factors * options, 2);
			for (size_t f = 0; f < factors; ++f) {
				const size_t base = f * options;
				path[base + choice[f]] = rng() % 2 ? 1 : -1;
				if (choice[f] == options - 1) path[base] = 1;
			}
			paths.push_back(std::move(path));
			more = false;
			for (size_t f = 0; f < factors && !more; ++f)
				if (++choice[f] < options) more = true;
				else choice[f] = 0;
		}
		REQUIRE( acting_pairs_paths::applies(paths) );
		paths_t by_position = paths;
		join_every_pair(by_position);
		join_paths(paths);
		CHECK( paths == by_position );
	}

	TEST_CASE("resolving_paths takes another value by the scan") {
		// clause_to_vector writes 1, -1 and 2; from a path with another
		// value on, the paths are reduced by reduce_paths itself
		std::mt19937 rng(1312);
		for (size_t trial = 0; trial < 500; ++trial) {
			const size_t len = 1 + rng() % 8;
			paths_t added = random_paths(rng, rng() % 40, len,
				rng() % 4, -1);
			for (size_t a = added.empty() ? 0 : rng() % added.size();
				a < added.size(); ++a)
				for (auto& v : added[a])
					if (v == -1 && rng() % 2) v = 0;
			CAPTURE(trial);
			CHECK( collect_resolving(added) == collect_by_scan(added) );
		}
	}

	TEST_CASE("join_paths gives way to the walk over all pairs at a bound") {
		// at a bound on the pairs kept or on the candidates checked, the
		// walk over the pairs stops, before its walk or in it, and the
		// walk over all pairs goes on from the pair it reached
		std::mt19937 rng(131213);
		size_t gave_way = 0;
		for (size_t trial = 0; trial < 600; ++trial) {
			const size_t len = 1 + rng() % (trial % 5 ? 9 : 40);
			const size_t n = 2 + rng() % (trial % 4 ? 60 : 300);
			paths_t paths = random_paths(rng, n, len,
				static_cast<unsigned>(rng() % 6), -1);
			if (trial % 2) paths = collect_by_scan(paths);
			if (paths.size() < 2) continue;
			paths_t by_position = paths;
			join_every_pair(by_position);
			const size_t m = paths.size();
			acting_pairs_paths walk(paths, rng() % (2 * m + 2),
				rng() % (m * m / 2 + 2));
			walk.join();
			if (walk.gave_way()) ++gave_way;
			CAPTURE(trial);
			CHECK( paths == by_position );
		}
		CHECK( gave_way > 0 );
	}

	TEST_CASE("join_paths of many equal or nested paths") {
		// every pair of equal paths acts, and so does every pair of paths
		// whose decided positions nest: many more pairs than the walk
		// visits, and the walk over the pairs gives way at its bound
		paths_t equal(3000,
			std::vector<int_t>{ 1, -1, 1, -1, 1, -1, 1, -1, 2, 2 });
		paths_t nested;
		for (size_t m = 0; m < (size_t{1} << 10); ++m) {
			std::vector<int_t> path(11, 2);
			path[0] = 1;
			for (size_t b = 0; b < 10; ++b)
				if (m >> b & 1) path[b + 1] = 1;
			nested.push_back(std::move(path));
		}
		for (paths_t* paths : { &equal, &nested }) {
			REQUIRE( acting_pairs_paths::applies(*paths) );
			paths_t by_position = *paths, joined = *paths;
			join_every_pair(by_position);
			acting_pairs_paths walk(joined);
			walk.join();
			CHECK( walk.gave_way() );
			CHECK( joined == by_position );
		}
	}
}

TEST_SUITE("GetFreeVars") {
	// The shadowing shapes are built programmatically: the parser
	// alpha-renames bound variables, so parsed samples cannot contain
	// a variable that is both free and re-bound
	TEST_CASE("free occurrence before binder of same variable (B6)") {
		// (x = 0) && (ex x x = 0): x is free in the left conjunct;
		// the binder of the right conjunct must not erase it
		tref eq = get_nso_rr("x = 0.").value().main->get();
		auto x = build_variable<node_t>("x", tau_type_id<node_t>());
		tref fm = tau::build_wff_and(eq,
			tau::build_wff_ex(x, eq, false));
		const trefs& fv = get_free_vars<node_t>(fm);
		CHECK( fv.size() == 1 );
		CHECK( (fv.size() == 1 && tau::get(fv[0]).to_str() == "x") );
	}

	TEST_CASE("free occurrence after binder of same variable (B6 control)") {
		tref eq = get_nso_rr("x = 0.").value().main->get();
		auto x = build_variable<node_t>("x", tau_type_id<node_t>());
		tref fm = tau::build_wff_and(
			tau::build_wff_ex(x, eq, false), eq);
		const trefs& fv = get_free_vars<node_t>(fm);
		CHECK( fv.size() == 1 );
		CHECK( (fv.size() == 1 && tau::get(fv[0]).to_str() == "x") );
	}

	TEST_CASE("bound occurrences are not free (B6 control)") {
		tref eq = get_nso_rr("x = 0.").value().main->get();
		auto x = build_variable<node_t>("x", tau_type_id<node_t>());
		tref fm = tau::build_wff_ex(x, eq, false);
		const trefs& fv = get_free_vars<node_t>(fm);
		CHECK( fv.empty() );
	}

	TEST_CASE("distinct binder leaves other variables free (B6 control)") {
		// ex y (xy = 0): only x is free
		tref eq = get_nso_rr("xy = 0.").value().main->get();
		auto y = build_variable<node_t>("y", tau_type_id<node_t>());
		tref fm = tau::build_wff_ex(y, eq, false);
		const trefs& fv = get_free_vars<node_t>(fm);
		CHECK( fv.size() == 1 );
		CHECK( (fv.size() == 1 && tau::get(fv[0]).to_str() == "x") );
	}
}

TEST_SUITE("ToNNF") {
	TEST_CASE("double negation bf") {
		// !!(a = 0) → a = 0 (push double negation in)
		const char* sample = "!!(a = 0).";
		tref fm = get_nso_rr(sample).value().main->get();
		tref res = to_nnf<node_t>(fm);
		CHECK( !tau::get(res).find_top(is<node_t, tau::wff_neg>) );
		CHECK( tau::get(res).find_top(is<node_t, tau::bf_eq>) );
	}
	TEST_CASE("de Morgan wff: !(a=0 && b=0) → a!=0 || b!=0") {
		const char* sample = "!(a = 0 && b = 0).";
		tref fm = get_nso_rr(sample).value().main->get();
		tref res = to_nnf<node_t>(fm);
		// No wff_and at top, the result is a disjunction of negated atoms
		CHECK( !tau::get(res).find_top(is<node_t, tau::wff_and>) );
		CHECK( tau::get(res).find_top(is<node_t, tau::wff_or>) );
	}

	// Negation normal form is `&&`, `||` and negated atoms and nothing
	// else. The sugar connectives never survive `tau::get` -- the
	// construction hooks rewrite them away, which is why they have to be
	// built with hooks off here. That is not a contrivance: a Tau-BA
	// constant is parsed exactly that way (`tau_spec` sets
	// `reget_with_hooks = false`) and, unlike every other parsed formula,
	// never goes through `api::simplify`, whose `reget` is what desugars
	// them. to_nnf leaving them in place made every consumer of its output
	// read the tree wrong; simplify_using_equality took an implication's
	// antecedent for an asserted fact (issue #69).

	// Builds `wff(sym(args...))` without the hooks that would desugar it.
	static auto raw_sugar = [](typename node_t::type sym,
		const trefs& args)
	{
		use_hooks_guard<node_t> hooks_off(false);
		return tau::get(tau::wff, tau::get(sym, args));
	};

	TEST_CASE("sugar: a = 0 -> b = 0") {
		tref a = get_nso_rr("a = 0.").value().main->get();
		tref b = get_nso_rr("b = 0.").value().main->get();
		tref fm = raw_sugar(tau::wff_imply, { a, b });
		REQUIRE( tau::get(fm).find_top(is<node_t, tau::wff_imply>) );
		tref res = to_nnf<node_t>(fm);
		CHECK( !tau::get(res).find_top(is<node_t, tau::wff_imply>) );
		CHECK( tau::get(res).find_top(is<node_t, tau::wff_or>) );
	}

	TEST_CASE("sugar: !(a = 0 -> b = 0)") {
		tref a = get_nso_rr("a = 0.").value().main->get();
		tref b = get_nso_rr("b = 0.").value().main->get();
		tref fm = raw_sugar(tau::wff_neg,
			{ raw_sugar(tau::wff_imply, { a, b }) });
		REQUIRE( tau::get(fm).find_top(is<node_t, tau::wff_imply>) );
		tref res = to_nnf<node_t>(fm);
		CHECK( !tau::get(res).find_top(is<node_t, tau::wff_imply>) );
		// !(a=0 -> b=0) is a=0 && b!=0
		CHECK( tau::get(res).find_top(is<node_t, tau::wff_and>) );
	}

	TEST_CASE("sugar: a = 0 <- b = 0") {
		tref a = get_nso_rr("a = 0.").value().main->get();
		tref b = get_nso_rr("b = 0.").value().main->get();
		tref fm = raw_sugar(tau::wff_rimply, { a, b });
		REQUIRE( tau::get(fm).find_top(is<node_t, tau::wff_rimply>) );
		tref res = to_nnf<node_t>(fm);
		CHECK( !tau::get(res).find_top(is<node_t, tau::wff_rimply>) );
		CHECK( tau::get(res).find_top(is<node_t, tau::wff_or>) );
	}

	TEST_CASE("sugar: a = 0 <-> b = 0") {
		tref a = get_nso_rr("a = 0.").value().main->get();
		tref b = get_nso_rr("b = 0.").value().main->get();
		tref fm = raw_sugar(tau::wff_equiv, { a, b });
		REQUIRE( tau::get(fm).find_top(is<node_t, tau::wff_equiv>) );
		tref res = to_nnf<node_t>(fm);
		CHECK( !tau::get(res).find_top(is<node_t, tau::wff_equiv>) );
		CHECK( !tau::get(res).find_top(is<node_t, tau::wff_imply>) );
	}

	TEST_CASE("sugar: a = 0 ^^ b = 0") {
		tref a = get_nso_rr("a = 0.").value().main->get();
		tref b = get_nso_rr("b = 0.").value().main->get();
		tref fm = raw_sugar(tau::wff_xor, { a, b });
		REQUIRE( tau::get(fm).find_top(is<node_t, tau::wff_xor>) );
		tref res = to_nnf<node_t>(fm);
		CHECK( !tau::get(res).find_top(is<node_t, tau::wff_xor>) );
	}

	TEST_CASE("sugar: a = 0 ? b = 0 : c = 0") {
		tref a = get_nso_rr("a = 0.").value().main->get();
		tref b = get_nso_rr("b = 0.").value().main->get();
		tref c = get_nso_rr("c = 0.").value().main->get();
		tref fm = raw_sugar(tau::wff_conditional, { a, b, c });
		REQUIRE( tau::get(fm).find_top(is<node_t, tau::wff_conditional>) );
		tref res = to_nnf<node_t>(fm);
		CHECK( !tau::get(res).find_top(is<node_t, tau::wff_conditional>) );
		CHECK( !tau::get(res).find_top(is<node_t, tau::wff_imply>) );
	}
}

TEST_SUITE("ToDNF") {
	TEST_CASE("bf: (a&b)|(a&c) is already DNF") {
		const char* sample = "ab|ac = 0.";
		tref fm = get_nso_rr(sample).value().main->get();
		// fm is the wff node; [0] is the bf_eq child; first() is the bf
		tref bf = tau::get(fm)[0].first();
		auto res_r = to_dnf<node_t, false>(bf);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		// Result is an OR of AND terms
		CHECK( tau::get(res).find_top(is<node_t, tau::bf_or>) );
	}
	TEST_CASE("wff: x=0 && (y=0 || z=0) distributed to DNF") {
		// (x=0 && y=0) || (x=0 && z=0)
		const char* sample = "x = 0 && (y = 0 || z = 0).";
		tref fm = get_nso_rr(sample).value().main->get();
		auto res_r = to_dnf<node_t, true>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		// DNF result must be an OR
		CHECK( tau::get(res).find_top(is<node_t, tau::wff_or>) );
		// DNF result must contain x=0
		auto has_x_eq = tau::get(res).find_top(is<node_t, tau::bf_eq>);
		CHECK( has_x_eq != nullptr );
	}
}

TEST_SUITE("ToCNF") {
	TEST_CASE("bf: (a|b)&(a|c) is already CNF") {
		const char* sample = "(a|b)&(a|c) = 0.";
		tref fm = get_nso_rr(sample).value().main->get();
		tref bf = tau::get(fm)[0].first();
		auto res_r = to_cnf<node_t, false>(bf);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		// Result is an AND of OR terms
		CHECK( tau::get(res).find_top(is<node_t, tau::bf_and>) );
	}
	TEST_CASE("wff: (x=0||y=0) && (z=0||w=0) is already CNF") {
		const char* sample = "(x = 0 || y = 0) && (z = 0 || w = 0).";
		tref fm = get_nso_rr(sample).value().main->get();
		auto res_r = to_cnf<node_t, true>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		// Top-level should be an AND
		CHECK( tau::get(res).find_top(is<node_t, tau::wff_and>) );
	}
}

TEST_SUITE("ReduceWff") {
	TEST_CASE("contradiction x=0 && x!=0 → F") {
		const char* sample = "x = 0 && x != 0.";
		tref fm = get_nso_rr(sample).value().main->get();
		auto res_r = reduce<node_t>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		CHECK( tau::get(res).equals_F() );
	}
	TEST_CASE("tautology x=0 || x!=0 → T") {
		const char* sample = "x = 0 || x != 0.";
		tref fm = get_nso_rr(sample).value().main->get();
		auto res_r = reduce<node_t>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		CHECK( tau::get(res).equals_T() );
	}

	// NF-1. The construction hooks leave a bv comparison as a raw `bf_lt`
	// atom (they only expand comparisons for plain BAs), so `reduce`'s
	// BDD-variable classifier has to treat it as an opaque atom.  When it did
	// not, clause_to_vector matched no branch for the atom and just descended
	// past it: the atom was left out of the path vector and
	// build_reduced_formula rebuilt the clause without it.  With the
	// comparison as the *only* atom the variable set came out empty and
	// reduce answered F for a perfectly satisfiable formula.
	TEST_CASE("bv comparison as the only atom is not reduced to F") {
		const char* sample = "x:bv[8] < y:bv[8].";
		auto rr = get_nso_rr(sample);
		REQUIRE( rr.has_value() );
		tref fm = rr.value().main->get();
		REQUIRE( tau::get(fm).find_top(is<node_t, tau::bf_lt>) );
		auto res_r = reduce<node_t>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		CHECK( !tau::get(res).equals_F() );
		CHECK( tau::get(res).find_top(is<node_t, tau::bf_lt>) );
	}

	TEST_CASE("bv comparison is not dropped from a conjunction") {
		const char* sample = "x:bv[8] < y:bv[8] && z:bv[8] = 0.";
		auto rr = get_nso_rr(sample);
		REQUIRE( rr.has_value() );
		tref fm = rr.value().main->get();
		auto res_r = reduce<node_t>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		CHECK( tau::get(res).find_top(is<node_t, tau::bf_lt>) );
		CHECK( tau::get(res).find_top(is<node_t, tau::bf_eq>) );
	}

	// A negated comparison does not reach the BDD-variable selection as a
	// `wff_neg` wrapper: `dnf_cnf_to_reduced` runs `push_negation_in` first,
	// and that rewrites `!(a < b)` into the `bf_nlt` atom
	// (normal_forms_nnf.tmpl.h). So the negated comparison kinds have to be
	// classified as BDD variables in their own right -- classifying only
	// `bf_lt`/`bf_lteq` would still drop these.
	TEST_CASE("negated bv comparison as the only atom is not reduced to F") {
		const char* sample = "!(x:bv[8] < y:bv[8]).";
		auto rr = get_nso_rr(sample);
		REQUIRE( rr.has_value() );
		tref fm = rr.value().main->get();
		auto res_r = reduce<node_t>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		CHECK( !tau::get(res).equals_F() );
		CHECK( (tau::get(res).find_top(is<node_t, tau::bf_nlt>)
			|| tau::get(res).find_top(is<node_t, tau::bf_lt>)) );
	}

	TEST_CASE("negated bv comparison is not dropped from a conjunction") {
		const char* sample = "!(x:bv[8] < y:bv[8]) && z:bv[8] = 0.";
		auto rr = get_nso_rr(sample);
		REQUIRE( rr.has_value() );
		tref fm = rr.value().main->get();
		auto res_r = reduce<node_t>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		CHECK( !tau::get(res).equals_F() );
		CHECK( tau::get(res).find_top(is<node_t, tau::bf_eq>) );
		CHECK( (tau::get(res).find_top(is<node_t, tau::bf_nlt>)
			|| tau::get(res).find_top(is<node_t, tau::bf_lt>)) );
	}

	TEST_CASE("bv <= comparison is not dropped from a conjunction") {
		const char* sample = "x:bv[8] <= y:bv[8] && z:bv[8] = 0.";
		auto rr = get_nso_rr(sample);
		REQUIRE( rr.has_value() );
		tref fm = rr.value().main->get();
		auto res_r = reduce<node_t>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		CHECK( tau::get(res).find_top(is<node_t, tau::bf_lteq>) );
		CHECK( tau::get(res).find_top(is<node_t, tau::bf_eq>) );
	}
}

TEST_SUITE("BfReducedDNF") {
	TEST_CASE("ab|ab' reduces to a") {
		// ab | ab' = a(b|b') = a·1 = a
		const char* sample = "ab|ab' = 0.";
		tref fm = get_nso_rr(sample).value().main->get();
		tref bf = tau::get(fm)[0].first();
		auto res_r = bf_reduced_dnf<node_t>(bf);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		CHECK( tau::get(res).to_str() == "a" );
	}
	TEST_CASE("ab|a'b reduces to b") {
		// ab | a'b = (a|a')b = 1·b = b
		const char* sample = "ab|a'b = 0.";
		tref fm = get_nso_rr(sample).value().main->get();
		tref bf = tau::get(fm)[0].first();
		auto res_r = bf_reduced_dnf<node_t>(bf);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		CHECK( tau::get(res).to_str() == "b" );
	}
	TEST_CASE("ab|ab'|a'b|a'b' reduces to 1") {
		// covers all 4 minterms → 1
		const char* sample = "ab|ab'|a'b|a'b' = 0.";
		tref fm = get_nso_rr(sample).value().main->get();
		tref bf = tau::get(fm)[0].first();
		auto res_r = bf_reduced_dnf<node_t>(bf);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		CHECK( tau::get(res).equals_1() );
	}

	TEST_CASE("make_paths_disjoint=true: ac|a'b'c preserves disjoint paths") {
		// ac | a'b'c:
		//   the ways to 1 are [a=1,b=*,c=1] and [a=0,b=0,c=1].
		//   reduce_paths cannot merge them because the b=* entry blocks the
		//   2-incompatibility rule in reduce_paths.
		//   join_paths CAN merge them via the subset rule:
		//     [a=0,b=0,c=1] gets a→* → merged result is ac | b'c.
		//   With make_paths_disjoint=true, join is skipped and both paths survive,
		//   so the result retains a bf_or with more terms than the joined form.
		const char* sample = "ac|a'b'c = 0.";
		tref fm = get_nso_rr(sample).value().main->get();
		tref bf = tau::get(fm)[0].first();
		auto res_disjoint_r = bf_reduced_dnf<node_t>(bf, /*make_paths_disjoint=*/true);
		REQUIRE(res_disjoint_r.has_value());
		tref res_disjoint = res_disjoint_r.value();
		auto res_joined_r = bf_reduced_dnf<node_t>(bf, /*make_paths_disjoint=*/false);
		REQUIRE(res_joined_r.has_value());
		tref res_joined = res_joined_r.value();
		// The two calls must yield structurally different results
		CHECK( tau::get(res_disjoint) != tau::get(res_joined) );
		// The disjoint version retains a bf_or (both paths kept)
		CHECK( tau::get(res_disjoint).find_top(is<node_t, tau::bf_or>) );
	}

	// The odd-parity function of n variables, as its 2^(n-1) minterms.
	// No two minterms differ in one literal and none subsumes another, so
	// the reduction keeps every path, and the result has exactly 2^(n-1)
	// terms.
	static std::string odd_parity_minterms(size_t n) {
		std::string s;
		for (size_t m = 0; m < (size_t{1} << n); ++m) {
			if (std::popcount(m) % 2 == 0) continue;
			if (!s.empty()) s += '|';
			for (size_t k = 0; k < n; ++k) {
				s += static_cast<char>('a' + k);
				if (!(m >> k & 1)) s += '\'';
			}
		}
		return s + " = 0.";
	}
	static size_t reduced_terms(const std::string& sample) {
		tref fm = get_nso_rr(sample.c_str()).value().main->get();
		tref bf = tau::get(fm)[0].first();
		auto res_r = bf_reduced_dnf<node_t>(bf);
		REQUIRE(res_r.has_value());
		// the terms of an OR chain are one more than its ORs
		return tau::get(res_r.value()).select_all(
			is<node_t, tau::bf_or>).size() + 1;
	}

	// No timing tells the hashed merge from the scan at this size; the timeout
	// only bounds the whole enumeration generously, and the term counts pin the
	// result.
	TEST_CASE("many paths of one coefficient are all kept"
		* doctest::timeout(120))
	{
		CHECK( reduced_terms(odd_parity_minterms(8)) == 128 );
	}
	TEST_CASE("few paths of one coefficient are all kept") {
		CHECK( reduced_terms(odd_parity_minterms(3)) == 4 );
	}
	TEST_CASE("a parity written with ^ has the same terms") {
		CHECK( reduced_terms("a^b^c = 0.") == 4 );
		CHECK( reduced_terms("a^b^c^d^e^f^g^h^i^j^k^l = 0.") == 2048 );
	}

	// Two parities of the same variables, joined from the left and from the right,
	// differ nowhere. There are 2^22 ways to see it and few cofactors.
	TEST_CASE("a term over 22 variables that is 0 is reduced by its cofactors"
		* doctest::timeout(60))
	{
		tref left = nullptr, right = nullptr;
		const std::string names = "abcdefghjklmnpqrsvwxyz";
		for (size_t k = 0; k < names.size(); ++k) {
			tref x = parse_bf_or_fail(names.substr(k, 1) + ":sbf"),
				y = parse_bf_or_fail(names.substr(names.size() - 1 - k, 1)
					+ ":sbf");
			left = left ? tau::build_bf_xor(left, x) : x;
			right = right ? tau::build_bf_xor(y, right) : y;
		}
		auto reduced = bf_reduced_dnf<node_t>(tau::build_bf_xor(left, right));
		REQUIRE( reduced.has_value() );
		CHECK( tau::get(reduced.value()).equals_0() );
	}

	// Whether a term has one value is asked without a normal form: a call is asked for
	// as a variable is, where a normal form of two such parities has 2^22 terms.
	TEST_CASE("a term over 22 calls that is 0 has one value"
		* doctest::timeout(60))
	{
		tref left = nullptr, right = nullptr;
		const std::string names = "abcdefghjklmnpqrsvwxyz";
		for (size_t k = 0; k < names.size(); ++k) {
			tref x = parse_bf_or_fail("foo(" + names.substr(k, 1) + ":sbf)"),
				y = parse_bf_or_fail("foo("
					+ names.substr(names.size() - 1 - k, 1) + ":sbf)");
			left = left ? tau::build_bf_xor(left, x) : x;
			right = right ? tau::build_bf_xor(y, right) : y;
		}
		auto zero = bf_only_value<node_t>(tau::build_bf_xor(left, right));
		REQUIRE( zero.has_value() );
		REQUIRE( zero.value() != nullptr );
		CHECK( tau::get(zero.value()).equals_0() );
		auto two = bf_only_value<node_t>(left);
		REQUIRE( two.has_value() );
		CHECK( two.value() == nullptr );
	}

	// `foo(x) & x & foo(1)'` is not 0: foo need not be a Boolean function, so its value
	// at x is asked before x is.
	TEST_CASE("a call is asked for before the variable in it") {
		tref x = parse_bf_or_fail("x:sbf"), call = parse_bf_or_fail("foo(x:sbf)");
		tref at_1 = rewriter::replace<node_t>(call, x, tau::_1(find_ba_type<node_t>(x)));
		auto value = bf_only_value<node_t>(tau::build_bf_and(
			tau::build_bf_and(x, call), tau::build_bf_neg(at_1)));
		REQUIRE( value.has_value() );
		CHECK( (!value.value() || !tau::get(value.value()).equals_0()) );
	}

	// The reduced form with every way to a coefficient walked for itself, 1
	// before 0 at each variable.
	static tref reduced_way_by_way(tref fm) {
		trefs vars = tau::get(fm).select_top(is_child<node_t, tau::variable>);
		std::ranges::sort(vars, lex_var_comp<node_t>);
		subtree_map<node_t, resolving_paths> ways;
		tref whole = nullptr;
		std::vector<int_t> way(vars.size(), 2);
		auto walk = [&](auto& self, tref f, size_t p) -> void {
			while (p < vars.size() && !tau::get(f).find_top([&](tref n) {
				return tau::subtree_equals(n, vars[p]); })) ++p;
			if (p == vars.size()) {
				// no variable is left, so this is the coefficient alone
				auto c = bf_reduced_dnf<node_t>(f);
				REQUIRE( c.has_value() );
				if (std::ranges::all_of(way, [](int_t v) { return v == 2; }))
					whole = c.value();
				else if (!tau::get(c.value()).equals_0()
					&& ways[c.value()].add(way)
						== resolving_paths::added::constant) whole = c.value();
				return;
			}
			const size_t type = find_ba_type<node_t>(vars[p]);
			tref one = rewriter::replace<node_t>(f, vars[p], tau::_1(type));
			tref zero = rewriter::replace<node_t>(f, vars[p], tau::_0(type));
			const bool same = tau::subtree_equals(one, zero);
			way[p] = same ? 2 : 1;
			self(self, one, p + 1);
			if (!same) way[p] = -1, self(self, zero, p + 1);
			way[p] = 2;
		};
		walk(walk, fm, 0);
		if (whole) return whole;
		if (ways.empty()) return tau::_0(find_ba_type<node_t>(fm));
		tref out = nullptr;
		for (auto& [coefficient, resolved] : ways) {
			auto paths = resolved.take();
			join_paths(paths);
			for (const auto& path : paths) {
				tref part = nullptr;
				for (size_t k = 0; k < vars.size(); ++k) {
					if (path[k] == 2) continue;
					tref literal = path[k] == 1 ? vars[k]
						: tau::build_bf_neg(vars[k]);
					part = part ? tau::build_bf_and(part, literal) : literal;
				}
				if (!tau::get(coefficient).equals_1())
					part = tau::build_bf_and(coefficient, part);
				out = out ? tau::build_bf_or(out, part) : part;
			}
		}
		return out;
	}

	TEST_CASE("ways that share their cofactors give the form of each way walked "
		"for itself")
	{
		trefs leaves;
		for (const char* leaf : { "a:sbf", "b:sbf", "c:sbf", "d:sbf", "e:sbf",
			"{x}:sbf", "{y}:sbf" }) leaves.push_back(parse_bf_or_fail(leaf));
		std::mt19937 rng(1229);
		size_t several = 0;
		for (size_t trial = 0; trial < 400; ++trial) {
			auto term = [&](auto& self, size_t size) -> tref {
				tref t = nullptr;
				if (size == 1) t = leaves[rng() % leaves.size()];
				else {
					const size_t first = 1 + rng() % (size - 1);
					tref x = self(self, first), y = self(self, size - first);
					t = rng() % 2 ? tau::build_bf_and(x, y)
						: tau::build_bf_or(x, y);
				}
				return rng() % 3 ? t : tau::build_bf_neg(t);
			};
			tref fm = term(term, 2 + rng() % 12);
			auto reduced = bf_reduced_dnf<node_t>(fm);
			REQUIRE( reduced.has_value() );
			CAPTURE( tau::get(fm).to_str() );
			CHECK( tau::subtree_equals(reduced.value(), reduced_way_by_way(fm)) );
			if (tau::get(reduced.value()).find_top(is<node_t, tau::bf_or>)) ++several;
		}
		CHECK( several > 0 );
	}
}

TEST_SUITE("SyntacticFormulaSimplification") {
	TEST_CASE("path contradiction x=0 && x!=0 → F") {
		const char* sample = "x = 0 && x != 0.";
		tref fm = get_nso_rr(sample).value().main->get();
		auto res_r = syntactic_formula_simplification<node_t>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		CHECK( tau::get(res).equals_F() );
	}
	TEST_CASE("equality propagation x=0 && xy=0 → x=0") {
		// x=0 implies xy=0, so the conjunct xy=0 is redundant
		const char* sample = "x = 0 && xy = 0.";
		tref fm = get_nso_rr(sample).value().main->get();
		auto res_r = syntactic_formula_simplification<node_t>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		CHECK( matches_to_str_to_any_of(res, {
			"x = 0",
			"yx = 0",
		}) );
	}
	TEST_CASE("tautological path x=0 || x!=0 → T") {
		const char* sample = "x = 0 || x != 0.";
		tref fm = get_nso_rr(sample).value().main->get();
		auto res_r = syntactic_formula_simplification<node_t>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		CHECK( tau::get(res).equals_T() );
	}
}

// TC-4: simplify_temporal_clause's `return std::nullopt` at
// normalizer.tmpl.h:777 is the only way a temporal clause is dropped, and it
// had no test -- the existing coverage exercises the implied-always path only.
TEST_SUITE("SimplifyTemporalClauseUnsat") {

	TEST_CASE("an unsatisfiable always/sometimes pair drops the clause") {
		tref p = get_nso_rr("x = 0.").value().main->get();
		tref q = get_nso_rr("x != 0.").value().main->get();
		// always x = 0 && sometimes x != 0: the pair is unsatisfiable, so
		// the whole clause is dropped.
		tref clause = tau::build_wff_and(tau::build_wff_always(p),
			tau::build_wff_sometimes(q));
		CHECK( !simplify_temporal_clause<node_t>(clause).has_value() );
	}

	TEST_CASE("a satisfiable always/sometimes pair keeps the clause") {
		tref p = get_nso_rr("x = 0.").value().main->get();
		tref q = get_nso_rr("y = 0.").value().main->get();
		tref clause = tau::build_wff_and(tau::build_wff_always(p),
			tau::build_wff_sometimes(q));
		auto res = simplify_temporal_clause<node_t>(clause);
		REQUIRE( res.has_value() );
		CHECK( *res != nullptr );
	}

	// The always part reads one step back, so it asks nothing at step 0,
	// where the sometimes part can hold (README "Lookback initialization").
	TEST_CASE("an always part with a deeper lookback keeps the clause") {
		tref clause = get_nso_rr("(always (o2[t] = 0 && o1[t-1] = 1)) "
			"&& (sometimes o2[t] = 1).").value().main->get();
		REQUIRE( clause != nullptr );
		CHECK( simplify_temporal_clause<node_t>(clause).has_value() );
	}

	// o2[t] = 0 implies o2[t] = 0 || o1[t-1] = 1, but only from step 1 on
	// is the second sometimes asked, where the first may no longer hold.
	TEST_CASE("an implied sometimes part with a deeper lookback is kept") {
		tref clause = get_nso_rr("(sometimes o2[t] = 0) && "
			"(sometimes (o2[t] = 0 || o1[t-1] = 1)).").value().main->get();
		REQUIRE( clause != nullptr );
		auto res = simplify_temporal_clause<node_t>(clause);
		REQUIRE( res.has_value() );
		CHECK( tau::get(*res).select_top(
			is_child<node_t, tau::wff_sometimes>).size() == 2 );
		// the implied part reading no further back is dropped
		tref same = get_nso_rr("(sometimes (o2[t] = 0 && o1[t-1] = 1)) && "
			"(sometimes (o2[t] = 0 || o1[t-1] = 1)).").value().main->get();
		auto res2 = simplify_temporal_clause<node_t>(same);
		REQUIRE( res2.has_value() );
		CHECK( tau::get(*res2).select_top(
			is_child<node_t, tau::wff_sometimes>).size() == 1 );
	}

	// A sometimes part implied by an always part is replaced by T rather than
	// dropping the clause (normalizer.tmpl.h:781-782).
	TEST_CASE("a sometimes part implied by an always part is eliminated") {
		tref strong = get_nso_rr("x = 0 && y = 0.").value().main->get();
		tref weak = get_nso_rr("x = 0.").value().main->get();
		tref clause = tau::build_wff_and(tau::build_wff_always(strong),
			tau::build_wff_sometimes(weak));
		auto res = simplify_temporal_clause<node_t>(clause);
		REQUIRE( res.has_value() );
		// The sometimes part is gone; only the always part is left.
		CHECK( !tau::get(*res).find_top(is<node_t, tau::wff_sometimes>) );
	}

	// The lookback of each part is computed once per part and kept across
	// the pair loop of eliminate_implied, including for a part replaced by
	// T mid-loop; the surviving parts must be the ones a recomputation
	// per pair keeps. Parts 2 and 4 are implied by part 1 and go; the part
	// reading one step back is not implied by it and stays.
	TEST_CASE("several implied sometimes parts: the survivors are unchanged") {
		tref clause = get_nso_rr("(sometimes (o2[t] = 0 && o3[t] = 0)) && "
			"(sometimes o2[t] = 0) && "
			"(sometimes (o2[t] = 0 || o1[t-1] = 1)) && "
			"(sometimes o3[t] = 0).").value().main->get();
		REQUIRE( clause != nullptr );
		auto res = simplify_temporal_clause<node_t>(clause);
		REQUIRE( res.has_value() );
		CHECK( tau::get(*res).select_top(
			is_child<node_t, tau::wff_sometimes>).size() == 2 );
	}

	// Control: the same shape over always parts. The first part implies the
	// other three, which all read no further back, so one part is left.
	TEST_CASE("several implied always parts leave the strongest one") {
		tref clause = get_nso_rr("(always (o2[t] = 0 && o3[t] = 0)) && "
			"(always o2[t] = 0) && (always o3[t] = 0) && "
			"(always (o2[t] = 0 || o3[t] = 0)).").value().main->get();
		REQUIRE( clause != nullptr );
		auto res = simplify_temporal_clause<node_t>(clause);
		REQUIRE( res.has_value() );
		CHECK( tau::get(*res).select_top(
			is_child<node_t, tau::wff_always>).size() == 1 );
	}

	// The single-part short-circuit at normalizer.tmpl.h:747-749.
	TEST_CASE("a clause with a single temporal part is returned as is") {
		tref p = get_nso_rr("x = 0.").value().main->get();
		tref only_aw = tau::build_wff_always(p);
		auto r1 = simplify_temporal_clause<node_t>(only_aw);
		REQUIRE( r1.has_value() );
		CHECK( *r1 == only_aw );
		tref only_st = tau::build_wff_sometimes(p);
		auto r2 = simplify_temporal_clause<node_t>(only_st);
		REQUIRE( r2.has_value() );
		CHECK( *r2 == only_st );
	}
}

// Regression: normalize_non_temp can legitimately return a formula that is
// neither T nor F: a closed bv scope the solver cannot settle (here bv
// arithmetic plus a call of q, which no definition applies to and which the
// solver cannot translate) comes back with its quantifier intact. All three
// predicates below asserted that could not happen, so each aborted a Debug
// build on this input. They then reported it as UNKNOWN; they now give the
// user's error that sat gives for the call (refuse_unresolved_calls): q has
// no meaning, so neither a verdict nor an UNKNOWN is the answer.
TEST_SUITE("UndecidableNormalizationFallback") {

	static tref undecidable() {
		return get_nso_rr("ex x (x:bv[8] * y:bv[8] = { 1 }:bv[8]"
			" && q(x)).").value().main->get();
	}

	// the error of sat for the call, and no UNKNOWN beside it
	static void check_unresolved_call(result<bool> res) {
		CHECK( !res.has_value() );
		CHECK( report_fails_only_with(res.report(), code::not_found) );
		std::ostringstream os;
		res.report().print(os);
		CHECK( os.str().find("unresolved function or predicate symbol: "
			"no definition applies to it") != std::string::npos );
		CHECK( os.str().find("q(") != std::string::npos );
		CHECK( os.str().find("UNKNOWN") == std::string::npos );
	}

	TEST_CASE("normalize_non_temp leaves it quantified") {
		auto res_r = normalize_non_temp<node_t>(undecidable());
		REQUIRE( res_r.has_value() );
		tref res = res_r.value();
		REQUIRE( res != nullptr );
		CHECK( !tau::get(res).equals_T() );
		CHECK( !tau::get(res).equals_F() );
		CHECK( tau::get(res).find_top(is_quantifier<node_t>) != nullptr );
	}

	// An error with no value: a negative answer would read as a definite
	// F for sat and as T for valid of the negation.
	TEST_CASE("is_nso_impl refuses the call no definition applies to") {
		check_unresolved_call(is_nso_impl<node_t>(tau::_T(), undecidable()));
	}

	TEST_CASE("is_non_temp_nso_unsat refuses the call no definition applies to") {
		check_unresolved_call(is_non_temp_nso_unsat<node_t>(undecidable()));
	}

	TEST_CASE("is_non_temp_nso_satisfiable refuses the call no definition "
		"applies to")
	{
		check_unresolved_call(
			is_non_temp_nso_satisfiable<node_t>(undecidable()));
	}

	// The formula reads q, a predicate no rule defines, so its equivalence
	// with T is decided over the meanings of q: where q is false the formula
	// is F, so the two are not equivalent. Compared as it stands, the
	// equivalence was left undecided (the cap cases of test_bv_widening
	// keep an equivalence that is undecided and has no call).
	TEST_CASE("are_nso_equivalent decides the equivalence over the meanings of a call") {
		auto res = are_nso_equivalent<node_t>(tau::_T(), undecidable());
		REQUIRE( res.has_value() );
		CHECK( !res.value() );
	}

	// Control: a decidable formula still gets a real answer.
	TEST_CASE("decidable formulas are unaffected") {
		tref taut = get_nso_rr("x = 0 || x != 0.").value().main->get();
		CHECK( is_nso_impl<node_t>(tau::_T(), taut).value() );
		CHECK( !is_non_temp_nso_unsat<node_t>(taut).value() );
		CHECK( is_non_temp_nso_satisfiable<node_t>(taut).value() );
	}
}

// A temporal operator directly inside a quantifier scope is undecidable by
// any case-split on the bound variable alone, so
// complete_quantifier_elimination leaves it quantified (normalize eliminates
// it, see QuantifiersOverTime), and decision_of reads it as undecided, as
// every other undecided shape: the predicates that call it give the error in
// their result, with no negative answer to log.
TEST_SUITE("TemporalUnderQuantifier") {

	// Build the shape directly, as the pipeline meets it.
	static tref temporal_under_quantifier() {
		tref spec = get_nso_rr("always o1[t]b != 0.").value().main->get();
		return tau::build_wff_all_many(get_free_vars<node_t>(spec), spec);
	}

	static tref bv_undecided() {
		return get_nso_rr("ex x (x:bv[8] * y:bv[8] = { 1 }:bv[8]"
			" && q(x)).").value().main->get();
	}

	TEST_CASE("normalization keeps a temporal operator under a quantifier") {
		auto res_r = normalize_non_temp<node_t>(temporal_under_quantifier());
		REQUIRE( res_r.has_value() );
		tref res = res_r.value();
		REQUIRE( res != nullptr );
		CHECK( tau::get(res).find_top(is_quantifier<node_t>) != nullptr );
		CHECK( tau::get(res).find_top(
			is_child<node_t, tau::wff_always>) != nullptr );
	}

	TEST_CASE("decision_of reads a temporal operator under a quantifier as undecided") {
		auto res_r = normalize_non_temp<node_t>(temporal_under_quantifier());
		REQUIRE( res_r.has_value() );
		tref res = res_r.value();
		CHECK( decision_of<node_t>(res, "temporal-test").has_error() );
	}

	TEST_CASE("decision_of reads a non-temporal undecided formula as undecided") {
		auto res_r = normalize_non_temp<node_t>(bv_undecided());
		REQUIRE( res_r.has_value() );
		tref res = res_r.value();
		CHECK( decision_of<node_t>(res, "bv-test").has_error() );
		// decided over the meanings of q, which no rule defines
		auto eq = are_nso_equivalent<node_t>(tau::_T(), bv_undecided());
		REQUIRE( eq.has_value() );
		CHECK( !eq.value() );
	}

	TEST_CASE("decided formulas stay decided") {
		CHECK( decision_of<node_t>(tau::_T(), "t-test").value() );
		CHECK( !decision_of<node_t>(tau::_F(), "f-test").value() );
	}

	// No end-to-end are_nso_equivalent case here: its
	// has_no_boolean_combs_of_models precondition (DBG-asserted) rejects
	// a quantified temporal formula handed in directly. The pipeline
	// reaches decision_of with formulas it built itself; the direct cases
	// above pin what it says of them.
}

// A data quantifier binds one value for its whole scope. normalize moves one
// whose scope holds a temporal operator under `always` (`all`) or
// `sometimes` (`ex`), and replaces one over a type of finitely many values
// (bool, bv) by the conjunction or disjunction of its instances, so no
// quantifier is left for the temporal layer.
TEST_SUITE("QuantifiersOverTime") {

	static tref normalized(const char* src) {
		auto nso = get_nso_rr(src);
		REQUIRE( nso.has_value() );
		auto res = normalize<node_t>(nso.value().main->get());
		REQUIRE( res.has_value() );
		REQUIRE( res.value() != nullptr );
		return res.value();
	}

	TEST_CASE("an existential beside a read it is compared with later is expanded") {
		tref res = normalized("always (ex x:bv[2] (o1[t]:bv[2] = x"
			" && sometimes o2[t]:bv[2] = x)).");
		CHECK( tau::get(res).find_top(is_quantifier<node_t>) == nullptr );
		CHECK( tau::get(res).find_top(
			is_child<node_t, tau::wff_sometimes>) != nullptr );
	}

	TEST_CASE("a universal over bv[1] under sometimes is expanded") {
		tref res = normalized("always (all x:bv[1] (sometimes o1[t]:bv[1] = x)).");
		CHECK( tau::get(res).find_top(is_quantifier<node_t>) == nullptr );
	}

	// one output equal to every value at every step
	TEST_CASE("a universal over always moves under it") {
		CHECK( tau::get(normalized(
			"all x:bv[2] (always o1[t]:bv[2] = x).")).equals_F() );
	}

	TEST_CASE("an existential over sometimes moves under it") {
		CHECK( tau::get(normalized(
			"ex x:bv[2] (sometimes o1[t]:bv[2] = x).")).equals_T() );
	}
}

// A time constraint (`[t > 3]`) is resolved before a non-temporal question
// is asked: evaluated at a step, or turned into a flag stream. One that
// survives normalization decides nothing: read as T or F, satisfiability
// would say F and unsatisfiability "not F" for the same formula. It is a
// broken contract, an internal error with no verdict.
TEST_SUITE("UnresolvedTimeConstraint") {

	// The constraint the pipeline resolves before it gets here, built
	// directly: no command hands one to these predicates.
	static tref time_constraint() {
		return tau::build_wff_ctn_gt(tau::get(tau::ctnvar, "t"),
			tau::get_num(uint64_t{3}));
	}

	TEST_CASE("decision_of reads a residual time constraint as undecided") {
		auto res_r = normalize_non_temp<node_t>(time_constraint());
		REQUIRE( res_r.has_value() );
		tref res = res_r.value();
		REQUIRE( res != nullptr );
		REQUIRE( tau::get(res).find_top(is<node_t, tau::constraint>)
			!= nullptr );
		CHECK( decision_of<node_t>(res, "ctn-test").has_error() );
	}

	TEST_CASE("the predicates give an internal error, not a verdict") {
		auto sat = is_non_temp_nso_satisfiable<node_t>(time_constraint());
		CHECK( !sat.has_value() );
		CHECK( report_has_code(sat.report(), code::internal_error) );
		auto unsat = is_non_temp_nso_unsat<node_t>(time_constraint());
		CHECK( !unsat.has_value() );
		CHECK( report_has_code(unsat.report(), code::internal_error) );
	}

	// Control: a formula normalization decides keeps its answer.
	TEST_CASE("a decided formula keeps its verdict") {
		tref fm = get_nso_rr("x = 0.").value().main->get();
		auto sat = is_non_temp_nso_satisfiable<node_t>(fm);
		REQUIRE( sat.has_value() );
		CHECK( sat.value() );
		auto unsat = is_non_temp_nso_unsat<node_t>(fm);
		REQUIRE( unsat.has_value() );
		CHECK( !unsat.value() );
	}
}

// NF-6 / AP-16. squeeze_absorb turns the process-global tree<node>::use_hooks
// off for its traversal through use_hooks_guard, which restores the value it
// found on every exit of its scope: an exception thrown through the scope
// does not leave the hooks off, and a caller that had turned them off keeps
// them off.
TEST_SUITE("UseHooksGuard") {

	TEST_CASE("restores the previous value on scope exit") {
		const bool before = tau::use_hooks;
		{
			use_hooks_guard<node_t> g(false);
			CHECK( tau::use_hooks == false );
		}
		CHECK( tau::use_hooks == before );
	}

	TEST_CASE("restores a false previous value, not `true`") {
		// The old code's second failure mode: it did not save, it assigned.
		tau::use_hooks = false;
		{
			use_hooks_guard<node_t> g(false);
			CHECK( tau::use_hooks == false );
		}
		CHECK( tau::use_hooks == false );
		tau::use_hooks = true;
	}

	TEST_CASE("restores on an exception thrown through the scope") {
		const bool before = tau::use_hooks;
		try {
			use_hooks_guard<node_t> g(false);
			throw std::runtime_error("unwind");
		} catch (const std::runtime_error&) {}
		CHECK( tau::use_hooks == before );
	}

	TEST_CASE("squeeze_absorb leaves hooks as it found them") {
		const bool before = tau::use_hooks;
		tref fm = get_nso_rr("x y = 0 && x z != 0.").value().main->get();
		squeeze_absorb<node_t>(fm);
		CHECK( tau::use_hooks == before );
	}
}

// Three normalizer helpers with no caller in the suite (coverage 2026-09-16).
TEST_SUITE("normalizer helpers") {
	static tau::get_options wff_opts() {
		tau::get_options o; o.parse.start = tau::wff; o.reget_with_hooks = false;
		return o;
	}
	static tau::get_options bf_opts() {
		tau::get_options o; o.parse.start = tau::bf; o.reget_with_hooks = false;
		return o;
	}
	TEST_CASE("is_nso_equivalent_to_any_of finds an equivalent formula in a list") {
		using node = node_t;
		tref a = tau::get("x = 0 && y = 0", wff_opts()).value_or(nullptr);
		tref b = tau::get("y = 0 && x = 0", wff_opts()).value_or(nullptr);
		tref c = tau::get("x = 0 || y = 0", wff_opts()).value_or(nullptr);
		trefs previous{ c };
		CHECK_FALSE( is_nso_equivalent_to_any_of<node>(a, previous).value() );
		previous.push_back(b);
		CHECK( is_nso_equivalent_to_any_of<node>(a, previous).value() );
	}

	TEST_CASE("is_bf_same_to_any_of compares Boolean functions, not trees") {
		using node = node_t;
		tref a = tau::get("x & y", bf_opts()).value_or(nullptr);
		tref b = tau::get("y & x", bf_opts()).value_or(nullptr);
		tref c = tau::get("x | y", bf_opts()).value_or(nullptr);
		trefs previous{ c };
		CHECK_FALSE( is_bf_same_to_any_of<node>(a, previous).value() );
		previous.push_back(b);
		CHECK( is_bf_same_to_any_of<node>(a, previous).value() );
	}
}

// Trees parsed with the hooks off keep the shapes the construction hooks
// would rewrite away (double negations, sugar connectives, constant
// operands), which is what reaches these passes from a Tau-BA constant.
TEST_SUITE("normal form passes over hook-free trees") {
	static std::string str(tref t) { return tau::get(t).to_str(); }

	TEST_CASE("to_nnf removes a double negation") {
		CHECK( str(to_nnf<node_t>(parse_wff_or_fail("!!(x = 0)", false))) == "x = 0" );
	}

	TEST_CASE("to_nnf dualises what a removed double negation leaves") {
		// control: a single negation of a conjunction
		CHECK( str(to_nnf<node_t>(parse_wff_or_fail("!(x = 0 && y = 0)", false)))
			== "x != 0 || y != 0" );
		// !!!B is !B, which must itself be pushed in
		CHECK( str(to_nnf<node_t>(parse_wff_or_fail("!!!(x = 0)", false))) == "x != 0" );
		CHECK( str(to_nnf<node_t>(parse_wff_or_fail("!!!(x = 0 && y = 0)", false)))
			== "x != 0 || y != 0" );
		CHECK( str(to_nnf<node_t>(parse_wff_or_fail("!!!!(x = 0)", false))) == "x = 0" );
		CHECK( str(to_nnf<node_t>(parse_wff_or_fail("!!!(x = 0 <- y = 0)", false)))
			== "y = 0 && x != 0" );
	}

	TEST_CASE("to_nnf dualises the past operators") {
		CHECK( str(to_nnf<node_t>(parse_wff_or_fail("!(x = 0 S y = 0)", false))) == "x != 0 T y != 0" );
		CHECK( str(to_nnf<node_t>(parse_wff_or_fail("!(x = 0 T y = 0)", false))) == "x != 0 S y != 0" );
	}

	TEST_CASE("to_nnf dualises negated sugar connectives") {
		CHECK( str(to_nnf<node_t>(parse_wff_or_fail("!(x = 0 <- y = 0)", false))) == "y = 0 && x != 0" );
		CHECK( str(to_nnf<node_t>(parse_wff_or_fail("!(x = 0 <-> y = 0)", false)))
			== "x != 0 && y = 0 || y != 0 && x = 0" );
		CHECK( str(to_nnf<node_t>(parse_wff_or_fail("!(x = 0 ^^ y = 0)", false)))
			== "(x != 0 || y = 0) && (y != 0 || x = 0)" );
		CHECK( str(to_nnf<node_t>(parse_wff_or_fail("!(x = 0 ? y = 0 : z = 0)", false)))
			== "x = 0 && y != 0 || x != 0 && z != 0" );
	}

	TEST_CASE("push_negation_in removes a double complement of a term") {
		CHECK( str(push_negation_in<node_t, false>(parse_bf_or_fail("x''", false))) == "x" );
	}

	TEST_CASE("push_negation_in dualises what a removed triple complement leaves") {
		CHECK( str(push_negation_in<node_t, false>(parse_bf_or_fail("x'''", false))) == "x'" );
		CHECK( str(push_negation_in<node_t, false>(parse_bf_or_fail("(a&b)'''", false))) == "a'|b'" );
	}

	TEST_CASE("to_dnf distributes a product of sums of a term") {
		auto r = to_dnf<node_t, false>(parse_bf_or_fail("(a|b)(c|d)", false));
		REQUIRE( r.has_value() );
		CHECK( str(r.value()) == "ac|ad|cb|db" );
	}

	TEST_CASE("raw distribution keeps the typed seed and ordered products") {
		tref a = parse_bf_or_fail("a:sbf"), b = parse_bf_or_fail("b:sbf");
		tref c = parse_bf_or_fail("c:sbf"), d = parse_bf_or_fail("d:sbf");
		use_hooks_guard<node_t> hooks_off(false);
		tref dnf = distribute_normal_forms<node_t, false>(
			tau::build_bf_or(a, b), tau::build_bf_or(c, d));
		tref cnf = distribute_normal_forms<node_t, true>(
			tau::build_bf_and(a, b), tau::build_bf_and(c, d));
		const size_t type = sbf_type_id<node_t>();
		tref sum = tau::_0(type), product = tau::_1(type);
		const std::pair<tref, tref> pairs[] = {{a, c}, {a, d}, {b, c}, {b, d}};
		for (const auto& [l, r] : pairs) {
			sum = tau::build_bf_or(sum, tau::build_bf_and(l, r));
			product = tau::build_bf_and(product, tau::build_bf_or(l, r));
		}
		CHECK(dnf == sum);
		CHECK(cnf == product);
	}

	TEST_CASE("reduce drops clauses decided by a constant literal") {
		auto r1 = reduce<node_t>(parse_wff_or_fail("x = 0 || F", false));
		REQUIRE( r1.has_value() );
		CHECK( str(r1.value()) == "x = 0" );
		auto r2 = reduce<node_t, true>(parse_wff_or_fail("x = 0 && T", false));
		REQUIRE( r2.has_value() );
		CHECK( str(r2.value()) == "x = 0" );
		auto r3 = reduce<node_t>(parse_wff_or_fail("x = 0 || !T", false));
		REQUIRE( r3.has_value() );
		CHECK( str(r3.value()) == "x = 0" );
		auto r4 = reduce<node_t>(parse_wff_or_fail("x = 0 || !F", false));
		REQUIRE( r4.has_value() );
		CHECK( tau::get(r4.value()).equals_T() );
		auto r5 = reduce<node_t, true>(parse_wff_or_fail("x = 0 && !F", false));
		REQUIRE( r5.has_value() );
		CHECK( str(r5.value()) == "x = 0" );
		auto r6 = reduce<node_t, true>(parse_wff_or_fail("x = 0 && !T", false));
		REQUIRE( r6.has_value() );
		CHECK( tau::get(r6.value()).equals_F() );
	}

	TEST_CASE("reduce of a constant formula") {
		auto t_cnf = reduce<node_t, true>(parse_wff_or_fail("T", false));
		REQUIRE( t_cnf.has_value() );
		CHECK( tau::get(t_cnf.value()).equals_T() );
		auto f_cnf = reduce<node_t, true>(parse_wff_or_fail("F", false));
		REQUIRE( f_cnf.has_value() );
		CHECK( tau::get(f_cnf.value()).equals_F() );
		auto f_dnf = reduce<node_t>(parse_wff_or_fail("F", false));
		REQUIRE( f_dnf.has_value() );
		CHECK( tau::get(f_dnf.value()).equals_F() );
	}

	TEST_CASE("reduce leaves a bitvector term to the path simplifier") {
		tref t = tau::get(parse_wff_or_fail("x:bv[8] + y = 0", false))[0].first();
		auto r = reduce<node_t>(t);
		REQUIRE( r.has_value() );
		CHECK( str(r.value()) == "x+y" );
	}

	TEST_CASE("bf_reduce_canonical reduces the arguments of a reference") {
		tref t = parse_bf_or_fail("f(ab|ab')", false);
		tref res = bf_reduce_canonical<node_t>()(t).value();
		REQUIRE( res != nullptr );
		// the argument reduces to `a`; f has no type that says it is a
		// Boolean function, so f(a) is not read by its values at 0 and 1
		CHECK( matches_bf_mod_and_or(res, "f(a)") );
	}

	TEST_CASE("replace_free_vars_by assigns every free variable") {
		tref t = tau::get(parse_wff_or_fail("xy | z = 0", false))[0].first();
		tref zero = tau::_0_trimmed(find_ba_type<node_t>(t));
		tref res = replace_free_vars_by<node_t>(t, zero);
		CHECK( get_free_vars<node_t>(res).empty() );
		CHECK( tau::get(res).equals_0() );
	}
}

TEST_SUITE("variable_order_for_simplification") {
	static tref var_of(tref bf) { return tau::get(bf).first(); }

	TEST_CASE("fixed steps, then relative ones, inputs before outputs, others last") {
		const size_t ty = tau_type_id<node_t>();
		auto at = [&](bool in, const char* name, int_t step) {
			return var_of(in ? tau::build_in_var_at_n(std::string(name), step, ty)
				: tau::build_out_var_at_n(std::string(name), step, ty)); };
		auto back = [&](bool in, const char* name, size_t shift) {
			return var_of(in ? tau::build_in_var_at_t_minus(std::string(name), shift, ty)
				: tau::build_out_var_at_t_minus(std::string(name), shift, ty)); };
		auto now = [&](bool in, const char* name) {
			const auto n = tau::build_var_name(std::string(name));
			return var_of(in ? tau::build_in_var_at_t(n, ty)
				: tau::build_out_var_at_t(n, ty)); };
		// The variables of one line are equal in this order.
		const std::vector<trefs> order = {
			{ at(true, "i1", 0), at(true, "i2", 0) },
			{ at(false, "o1", 0), at(false, "o2", 0) },
			{ at(true, "i1", 2) }, { at(false, "o1", 2) },
			{ at(true, "i1", 10) },
			{ back(true, "i1", 10) },
			{ back(true, "i1", 1), back(true, "i2", 1) },
			{ back(false, "o1", 1), back(false, "o2", 1) },
			{ now(true, "i1"), now(true, "i2") }, { now(false, "o1") },
			{ tau::build_variable(std::string("x"), ty),
				tau::build_variable(std::string("a"), ty) } };
		auto before = variable_order_for_simplification<node_t>;
		for (size_t i = 0; i < order.size(); ++i)
			for (size_t j = 0; j < order.size(); ++j)
				for (tref l : order[i]) for (tref r : order[j]) {
					CAPTURE(tau::get(l).to_str());
					CAPTURE(tau::get(r).to_str());
					CHECK( before(l, r) == (i < j) );
				}
	}
}

TEST_SUITE("squeeze_absorb") {
	static tref main_of(const char* src) {
		return get_nso_rr(src).value().main->get();
	}
	static size_t count(tref t, typename node_t::type nt) {
		return tau::get(t).select_all([nt](tref n) {
			return tau::get(n).is(nt); }).size();
	}

	// The root of a conjunction (or disjunction) chain squeezes all its
	// clauses; the inner joins of the rebuilt chain must not squeeze their
	// part of them again. Counts the clause sets squeezed: one for the
	// chain of x and the k operands, and one for each operand's own chain.
	TEST_CASE("each conjunction or disjunction chain is squeezed once") {
		struct counting_policy : squeeze_detail::over_all_vars<node_t> {
			size_t clause_sets = 0;
			void begin() {
				++clause_sets;
				squeeze_detail::over_all_vars<node_t>::begin();
			}
		};
		for (bool dual : { false, true }) {
			const std::string eq = dual ? " != 0" : " = 0";
			const std::string outer = dual ? " || " : " && ";
			const std::string inner = dual ? " && " : " || ";
			for (size_t k : { 2u, 4u, 8u }) {
				std::string src = "x" + eq;
				for (size_t i = 1; i <= k; ++i) {
					const std::string idx = std::to_string(i);
					src += outer + "(b" + idx + eq + inner
						+ "c" + idx + eq + ")";
				}
				src += '.';
				CAPTURE(src);
				tref fm = main_of(src.c_str());
				counting_policy policy;
				tref res = squeeze_detail::squeeze_absorb_impl<node_t>(
					fm, policy);
				REQUIRE( res != nullptr );
				CHECK( policy.clause_sets == k + 1 );
			}
		}
	}

	// Control: equations of a chain separated by other clauses are still
	// squeezed together, and the operands keep their own equations.
	TEST_CASE("equations of a chain split by other clauses are squeezed") {
		tref fm = main_of(
			"xy = 0 && (a = 0 || b = 0) && xz = 0 && (c = 0 || d = 0).");
		tref res = squeeze_absorb<node_t>(fm);
		REQUIRE( res != nullptr );
		CHECK( count(res, tau::bf_eq) == 5 );
		CHECK( are_nso_equivalent<node_t>(fm, res).value() );
	}

	TEST_CASE("disjoined inequalities sharing a variable are squeezed") {
		tref fm = main_of("xy != 0 || xz != 0.");
		tref res = squeeze_absorb<node_t>(fm);
		CHECK( tau::get(res).to_str() == "xy|xz != 0" );
		CHECK( count(res, tau::bf_neq) == 1 );
		CHECK( are_nso_equivalent<node_t>(fm, res).value() );
	}

	TEST_CASE("conjunctions inside a disjunction use the dual assumptions") {
		for (const char* src : {
			"(xy = 0 && xz != 0) || x = 0.",
			"(xy != 0 && xz != 0) || x != 0.",
			"(xy = 0 || xz = 0) && x != 0.",
			"(xy != 0 || xz = 0) && x = 0." })
		{
			const std::string input = src;
			CAPTURE(input);
			tref fm = main_of(src);
			tref res = squeeze_absorb<node_t>(fm);
			CHECK( are_nso_equivalent<node_t>(fm, res).value() );
		}
	}
}

TEST_SUITE("squeeze_absorb assumption scopes") {
	static tref sa_main(const char* src) {
		return get_nso_rr(src).value().main->get();
	}
	// The body of a main written under always: the main keeps the always
	// the specification is written under, and squeeze_absorb does not go
	// below a temporal quantifier, so the cases squeeze the body.
	static tref sa_body(const char* src) {
		tref fm = sa_main(src);
		return tau::get(fm).child_is(tau::wff_always)
			? tau::get(fm)[0].first() : fm;
	}

	// A != 0 disjunct of a disjunction under a conjunction takes the != 0
	// assumption of the enclosing disjunction.
	TEST_CASE("an inequality in a nested disjunction takes the dual assumption") {
		tref fm = sa_main("x != 0 || (w = 0 && (x != 0 || v = 0)).");
		tref res = squeeze_absorb<node_t>(fm);
		REQUIRE( res != nullptr );
		CHECK( are_nso_equivalent<node_t>(fm, res).value() );
	}

	// The equations share a variable directly or through the
	// assumption they absorb, whichever way the variables sort. The
	// formulas are bare: squeeze_absorb does not enter a temporal
	// quantifier, so below `always` nothing would be squeezed; sa_body
	// takes the body of an `always` the main may still be written under.
	TEST_CASE("absorbed equations are squeezed whatever the assumption's variable sorts as") {
		for (const char* src : {
			"ab|ax|bx' != 0 || (a = 0 && b = 0).",
			"axy != 0 || (xy = 0 && yz = 0).",
			"zxy != 0 || (xy = 0 && yw = 0)." })
		{
			const std::string input = src;
			CAPTURE(input);
			tref fm = sa_body(src);
			tref res = squeeze_absorb<node_t>(fm);
			REQUIRE( res != nullptr );
			CHECK( tau::get(res).select_all([](tref n) {
				return tau::get(n).is(tau::bf_eq); }).size() == 1 );
			CHECK( are_nso_equivalent<node_t>(fm, res).value() );
		}
	}

	// Control: equations sharing no variable stay apart.
	TEST_CASE("absorbed equations with no common variable stay apart") {
		tref fm = sa_body("axy != 0 || (xy = 0 && zw = 0).");
		tref res = squeeze_absorb<node_t>(fm);
		REQUIRE( res != nullptr );
		CHECK( tau::get(res).select_all([](tref n) {
			return tau::get(n).is(tau::bf_eq); }).size() == 2 );
		CHECK( are_nso_equivalent<node_t>(fm, res).value() );
	}

	// An equation with no free variable is keyed by its function calls.
	TEST_CASE("an equation over a call alone is kept") {
		tref fm = sa_main("g(0) = 0 && x = 0.");
		tref res = squeeze_absorb<node_t>(fm);
		REQUIRE( res != nullptr );
		CHECK( tau::get(res).find_top(is<node_t, tau::bf_ref>) != nullptr );
	}
}

TEST_SUITE("HasNoBooleanCombsOfModels without hooks") {

	// The hooks fold `always always`, so the nested tree is built without them.
	TEST_CASE("an always nested in an always violates the predicate") {
		tref fm;
		{
			use_hooks_guard<node_t> hooks_off(false);
			tref x = build_bf_variable<node_t>("x", tau_type_id<node_t>());
			tref inner = tau::build_bf_eq(x, tau::_0(tau_type_id<node_t>()));
			fm = tau::build_wff_always(tau::build_wff_always(inner));
		}
		REQUIRE( tau::get(fm)[0].is(tau::wff_always) );
		REQUIRE( tau::get(fm)[0][0][0].is(tau::wff_always) );
		auto res = has_no_boolean_combs_of_models<node_t>(fm);
		REQUIRE( res.has_value() );
		CHECK( !res.value() );
	}
}

TEST_SUITE("fuse_constants") {

	TEST_CASE("two constants of one type around a variable merge") {
		tref t = parse_bf_or_fail("{a}:sbf & x:sbf & {b}:sbf");
		CHECK( matches_bf_mod_and_or(fuse_constants<node_t>(t),
			"{a & b}:sbf & x:sbf") );
	}

	// 3' = 252 and 5' = 250, joined to 254.
	TEST_CASE("a complemented meet becomes a join with one constant") {
		tref t = parse_bf_or_fail("({3}:bv[8] & y:bv[8] & {5}:bv[8])'");
		CHECK( matches_bf_mod_and_or(fuse_constants<node_t>(t),
			"{254}:bv[8] | y:bv[8]'") );
	}

	// The hooks keep `{c}:tau'` as written, so only the push complements it.
	TEST_CASE("the complement of a tau constant is pushed into it") {
		tref c = parse_bf_or_fail("{o5[t] = 0.}:tau");
		tref t = parse_bf_or_fail("{o5[t] = 0.}:tau'");
		REQUIRE( tau::get(t).child_is(tau::bf_neg) );
		const tau& k = tau::get(c)[0];
		REQUIRE( k.is(tau::ba_constant) );
		tref res = fuse_constants<node_t>(t);
		REQUIRE( tau::get(res).child_is(tau::ba_constant) );
		CHECK( tau::get(res)[0].get() == tau::get_ba_constant(
			~k.get_ba_constant(), k.get_ba_type()) );
	}

	// 12 | 10 = 14
	TEST_CASE("a join chain merges its constants") {
		tref t = parse_bf_or_fail("{12}:bv[8] | x:bv[8] | {10}:bv[8]");
		CHECK( matches_bf_mod_and_or(fuse_constants<node_t>(t),
			"{14}:bv[8] | x:bv[8]") );
	}

	// 12 ^ 10 = 6
	TEST_CASE("a ring-sum chain merges its constants") {
		tref t = parse_bf_or_fail("{12}:bv[8] ^ x:bv[8] ^ {10}:bv[8]");
		CHECK( matches_bf_mod_and_or(fuse_constants<node_t>(t),
			"{6}:bv[8] ^ x:bv[8]") );
	}

	// 12 & 10 = 8 in the chain below the sum.
	TEST_CASE("arithmetic is no chain, a chain below it still merges") {
		tref sum = parse_bf_or_fail("{3}:bv[8] + x:bv[8] + {5}:bv[8]");
		CHECK( fuse_constants<node_t>(sum) == sum );
		tref t = parse_bf_or_fail(
			"({3}:bv[8] + x:bv[8]) + ({12}:bv[8] & y:bv[8] & {10}:bv[8])");
		CHECK( matches_bf_mod_and_or(fuse_constants<node_t>(t),
			"({3}:bv[8] + x:bv[8]) + ({8}:bv[8] & y:bv[8])") );
	}

	// Typing rejects this chain, so it is built directly: 12 & 6 = 4 in
	// bv[8] and 10 & 3 = 2 in bv[16].
	TEST_CASE("constants of two types merge per type only") {
		tref x = parse_bf_or_fail("x:bv[8]");
		tref c12 = parse_bf_or_fail("{12}:bv[8]");
		tref c6 = parse_bf_or_fail("{6}:bv[8]");
		tref c10 = parse_bf_or_fail("{10}:bv[16]");
		tref c3 = parse_bf_or_fail("{3}:bv[16]");
		tref t = tau::build_bf_and(tau::build_bf_and(tau::build_bf_and(
			tau::build_bf_and(c12, x), c10), c6), c3);
		tref expected = tau::build_bf_and(tau::build_bf_and(
			parse_bf_or_fail("{4}:bv[8]"), x),
			parse_bf_or_fail("{2}:bv[16]"));
		tref res = fuse_constants<node_t>(t);
		CHECK( matches_tree_mod_and_or(res, expected) );
		auto constants = [](tref n) {
			trefs cs = tau::get(n).select_all(is<node_t, tau::ba_constant>);
			std::ranges::sort(cs);
			return cs;
		};
		CHECK( constants(res) == constants(expected) );
	}

	TEST_CASE("a formula fuses every atom") {
		tref fm = parse_wff_or_fail(
			"({12}:bv[8] & x:bv[8] & {10}:bv[8]) = y:bv[8]"
			" && (z:bv[8] | {12}:bv[8] | {10}:bv[8]) != 0");
		CHECK( matches_wff_mod_and_or(
			fuse_constants<node_t>(fm),
			"{8}:bv[8] & x:bv[8] = y:bv[8]"
			" && z:bv[8] | {14}:bv[8] != 0") );
	}

	// 12 & 10 = 8 in the argument of a reference.
	TEST_CASE("a reference argument fuses") {
		tref fm = parse_wff_or_fail("f({12}:bv[8] & x:bv[8] & {10}:bv[8])");
		CHECK( matches_wff_mod_and_or(
			fuse_constants<node_t>(fm),
			"f({8}:bv[8] & x:bv[8])") );
	}

	TEST_CASE("nothing to fuse returns the same node") {
		tref t = parse_bf_or_fail("(x:bv[8] & y:bv[8]) | {12}:bv[8] | z:bv[8]'");
		CHECK( fuse_constants<node_t>(t) == t );
		tref fm = parse_wff_or_fail("x:bv[8] & {12}:bv[8] = y:bv[8] && z:bv[8] != 0");
		CHECK( fuse_constants<node_t>(fm) == fm );
	}

#ifdef TAU_PACK_HAS_BA_QINT
	TEST_CASE("sets of intervals merge past a variable") {
		tref t = parse_bf_or_fail("{[0,2)}:qint & x:qint & {[1,3)}:qint");
		CHECK( matches_bf_mod_and_or(fuse_constants<node_t>(t),
			"{[1,2)}:qint & x:qint") );
	}
#endif // TAU_PACK_HAS_BA_QINT
}
