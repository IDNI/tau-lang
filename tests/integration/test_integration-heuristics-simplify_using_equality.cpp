// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include <regex>

#include "test_init.h"
#include "test_tau_helpers.h"

#include "heuristics/simplify_using_equality.h"

// ── Helper ───────────────────────────────────────────────────────────────────

static auto make_uf() {
	return union_find_with_sets<
		decltype(simplify_using_equality_term_comp<node_t>), node_t>(
			simplify_using_equality_term_comp<node_t>);
}

// ── simplify_using_equality_term_comp ────────────────────────────────────────

TEST_SUITE("simplify_using_equality_term_comp") {

	TEST_CASE("0 < variable") {
		tref atm    = get_nso_rr("x = 0.").value().main->get();
		tref x_t    = tau::get(atm)[0].first();
		tref zero_t = tau::get(atm)[0].second();
		CHECK(simplify_using_equality_term_comp<node_t>(zero_t, x_t)   == true);
		CHECK(simplify_using_equality_term_comp<node_t>(x_t, zero_t)   == false);
	}

	TEST_CASE("0 < 1") {
		tref atm0   = get_nso_rr("x = 0.").value().main->get();
		tref atm1   = get_nso_rr("x = 1.").value().main->get();
		tref zero_t = tau::get(atm0)[0].second();
		tref one_t  = tau::get(atm1)[0].second();
		CHECK(simplify_using_equality_term_comp<node_t>(zero_t, one_t) == true);
		CHECK(simplify_using_equality_term_comp<node_t>(one_t, zero_t) == false);
	}

	TEST_CASE("1 < variable") {
		tref atm   = get_nso_rr("x = 1.").value().main->get();
		tref x_t   = tau::get(atm)[0].first();
		tref one_t = tau::get(atm)[0].second();
		CHECK(simplify_using_equality_term_comp<node_t>(one_t, x_t)   == true);
		CHECK(simplify_using_equality_term_comp<node_t>(x_t, one_t)   == false);
	}

	TEST_CASE("0 is irreflexive") {
		tref atm    = get_nso_rr("x = 0.").value().main->get();
		tref zero_t = tau::get(atm)[0].second();
		CHECK(simplify_using_equality_term_comp<node_t>(zero_t, zero_t) == false);
	}

	TEST_CASE("1 is irreflexive") {
		tref atm   = get_nso_rr("x = 1.").value().main->get();
		tref one_t = tau::get(atm)[0].second();
		CHECK(simplify_using_equality_term_comp<node_t>(one_t, one_t) == false);
	}

	TEST_CASE("variable is irreflexive") {
		tref atm = get_nso_rr("x = 0.").value().main->get();
		tref x_t = tau::get(atm)[0].first();
		CHECK(simplify_using_equality_term_comp<node_t>(x_t, x_t) == false);
	}

	TEST_CASE("two distinct variables have strict ordering") {
		tref atm_x = get_nso_rr("x = 0.").value().main->get();
		tref atm_y = get_nso_rr("y = 0.").value().main->get();
		tref x_t   = tau::get(atm_x)[0].first();
		tref y_t   = tau::get(atm_y)[0].first();
		bool xy    = simplify_using_equality_term_comp<node_t>(x_t, y_t);
		bool yx    = simplify_using_equality_term_comp<node_t>(y_t, x_t);
		CHECK(xy != yx);
	}
}

// ── simplify_using_equality_sort_atms ────────────────────────────────────────

TEST_SUITE("simplify_using_equality_sort_atms") {

	TEST_CASE("equality precedes inequality") {
		tref fm   = get_nso_rr("x != 0 && y = 0.").value().main->get();
		trefs conjs = get_cnf_wff_clauses<node_t>(fm);
		simplify_using_equality_sort_atms<node_t>(conjs);
		REQUIRE(conjs.size() == 2);
		CHECK( tau::get(conjs[0]).child_is(tau::bf_eq));
		CHECK(!tau::get(conjs[1]).child_is(tau::bf_eq));
	}

	TEST_CASE("all equalities precede all inequalities") {
		tref fm = get_nso_rr("x != 0 && y = 0 && z != 0 && w = 0.").value().main->get();
		trefs conjs = get_cnf_wff_clauses<node_t>(fm);
		simplify_using_equality_sort_atms<node_t>(conjs);
		REQUIRE(conjs.size() == 4);
		CHECK( tau::get(conjs[0]).child_is(tau::bf_eq));
		CHECK( tau::get(conjs[1]).child_is(tau::bf_eq));
		CHECK(!tau::get(conjs[2]).child_is(tau::bf_eq));
		CHECK(!tau::get(conjs[3]).child_is(tau::bf_eq));
	}

	TEST_CASE("equational assignment before non-assignment equality") {
		// "w = 0" is an equational assignment (LHS is a bare variable)
		// "xy = 0" is an equality but not an assignment (LHS is a product)
		tref fm = get_nso_rr("xy = 0 && w = 0.").value().main->get();
		trefs conjs = get_cnf_wff_clauses<node_t>(fm);
		simplify_using_equality_sort_atms<node_t>(conjs);
		REQUIRE(conjs.size() == 2);
		CHECK(is_equational_assignment<node_t>(conjs[0]));
		CHECK(!is_equational_assignment<node_t>(conjs[1]));
	}

	TEST_CASE("only equalities: all remain equalities") {
		tref fm = get_nso_rr("x = 0 && y = 0.").value().main->get();
		trefs conjs = get_cnf_wff_clauses<node_t>(fm);
		simplify_using_equality_sort_atms<node_t>(conjs);
		REQUIRE(conjs.size() == 2);
		CHECK(tau::get(conjs[0]).child_is(tau::bf_eq));
		CHECK(tau::get(conjs[1]).child_is(tau::bf_eq));
	}

	TEST_CASE("only inequalities: all remain inequalities") {
		tref fm = get_nso_rr("x != 0 && y != 0.").value().main->get();
		trefs conjs = get_cnf_wff_clauses<node_t>(fm);
		simplify_using_equality_sort_atms<node_t>(conjs);
		REQUIRE(conjs.size() == 2);
		CHECK(!tau::get(conjs[0]).child_is(tau::bf_eq));
		CHECK(!tau::get(conjs[1]).child_is(tau::bf_eq));
	}

	// GitHub #120: an assignment is rewritten before it is registered, so
	// `x = t` must precede every assignment reading x. The chain written
	// in reverse comes out in dependency order.
	TEST_CASE("assignments are ordered by dependency") {
		tref fm = get_nso_rr("x = y' && y = z&w && z = 0.").value().main->get();
		trefs orig = get_cnf_wff_clauses<node_t>(fm);
		REQUIRE(orig.size() == 3);
		trefs conjs = orig;
		simplify_using_equality_sort_atms<node_t>(conjs);
		REQUIRE(conjs.size() == 3);
		CHECK(tau::get(conjs[0]) == tau::get(orig[2]));
		CHECK(tau::get(conjs[1]) == tau::get(orig[1]));
		CHECK(tau::get(conjs[2]) == tau::get(orig[0]));
	}

	TEST_CASE("independent assignments keep their input order") {
		tref fm = get_nso_rr("x = 0 && y = 1 && z = w.").value().main->get();
		trefs orig = get_cnf_wff_clauses<node_t>(fm);
		trefs conjs = orig;
		simplify_using_equality_sort_atms<node_t>(conjs);
		REQUIRE(conjs.size() == 3);
		for (size_t i = 0; i < 3; ++i)
			CHECK(tau::get(conjs[i]) == tau::get(orig[i]));
	}

	TEST_CASE("a dependency cycle keeps its input order") {
		tref fm = get_nso_rr("x = y' && y = x'.").value().main->get();
		trefs orig = get_cnf_wff_clauses<node_t>(fm);
		trefs conjs = orig;
		simplify_using_equality_sort_atms<node_t>(conjs);
		REQUIRE(conjs.size() == 2);
		CHECK(tau::get(conjs[0]) == tau::get(orig[0]));
		CHECK(tau::get(conjs[1]) == tau::get(orig[1]));
	}

	// The dependency order was found by comparing every pair of assignments
	// and scanning all of them for each pick, quadratic in their number. A
	// chain of a few thousand took seconds; it has to stay far below the
	// timeout.
	TEST_CASE("a long chain is ordered by dependency in little time"
		* doctest::timeout(120))
	{
		const size_t n = 6000;
		const size_t type = tau_type_id<node_t>();
		auto var = [&](size_t k) {
			return tau::build_bf_variable("v" + std::to_string(k), type);
		};
		// v_k = v_{k+1}' reads what v_{k+1} defines, the last one is 0
		auto link = [&](size_t k) {
			return k + 1 == n
				? tau::build_bf_eq(var(k), tau::_0(type))
				: tau::build_bf_eq(var(k), tau::build_bf_neg(var(k + 1)));
		};
		trefs conjs, expected;
		for (size_t k = 0; k < n; ++k) {
			conjs.push_back(link(k));
			expected.push_back(link(n - 1 - k));
		}
		simplify_using_equality_sort_atms<node_t>(conjs);
		REQUIRE(conjs.size() == n);
		// the definitions come first: v_{n-1} = 0, then v_{n-2}, ..., v_0
		bool in_order = true;
		for (size_t k = 0; k < n; ++k)
			in_order = in_order && tau::get(conjs[k]) == tau::get(expected[k]);
		CHECK(in_order);
	}

	TEST_CASE("a long chain already in dependency order is left alone") {
		const size_t n = 200;
		const size_t type = tau_type_id<node_t>();
		auto var = [&](size_t k) {
			return tau::build_bf_variable("v" + std::to_string(k), type);
		};
		trefs conjs;
		conjs.push_back(tau::build_bf_eq(var(n - 1), tau::_0(type)));
		for (size_t k = n - 1; k-- > 0;)
			conjs.push_back(
				tau::build_bf_eq(var(k), tau::build_bf_neg(var(k + 1))));
		const trefs orig = conjs;
		simplify_using_equality_sort_atms<node_t>(conjs);
		REQUIRE(conjs.size() == n);
		for (size_t k = 0; k < n; ++k)
			CHECK(tau::get(conjs[k]) == tau::get(orig[k]));
	}

	TEST_CASE("a reader placed before its definition folds either way") {
		// Both orders of the same chain give the same simplified formula.
		tref a = get_nso_rr("z = 0 && y = z&w && x = y'.").value().main->get();
		tref b = get_nso_rr("x = y' && y = z&w && z = 0.").value().main->get();
		auto ra_r = simplify_using_equality<node_t>(a);
		REQUIRE(ra_r.has_value());
		tref ra = ra_r.value();
		auto rb_r = simplify_using_equality<node_t>(b);
		REQUIRE(rb_r.has_value());
		tref rb = rb_r.value();
		CHECK(tau::get(ra) == tau::get(rb));
	}
}

// ── simplify_using_equality_direct_atm ───────────────────────────────────────

TEST_SUITE("simplify_using_equality_direct_atm") {

	TEST_CASE("non-equality atom returned unchanged") {
		tref atm    = get_nso_rr("x != 0.").value().main->get();
		tref result = simplify_using_equality_direct_atm<node_t>(atm);
		CHECK(tau::get(result) == tau::get(atm));
	}

	TEST_CASE("x = 0: variable already on left, returned unchanged") {
		tref atm    = get_nso_rr("x = 0.").value().main->get();
		tref result = simplify_using_equality_direct_atm<node_t>(atm);
		CHECK(tau::get(result) == tau::get(atm));
	}

	TEST_CASE("reversed equality 0 = x is reoriented to x = 0") {
		tref orig   = get_nso_rr("x = 0.").value().main->get();
		tref x_t    = tau::get(orig)[0].first();
		tref zero_t = tau::get(orig)[0].second();
		tref rev    = tau::build_bf_eq(zero_t, x_t);
		tref result = simplify_using_equality_direct_atm<node_t>(rev);
		CHECK(matches_wff_mod_and_or_any_of(result, { "x = 0" }));
	}

	TEST_CASE("reversed inequality 0 != x is reoriented to x != 0") {
		tref orig   = get_nso_rr("x != 0.").value().main->get();
		tref x_t    = tau::get(orig)[0].first();
		tref zero_t = tau::get(orig)[0].second();
		tref rev    = tau::build_bf_neq(zero_t, x_t);
		tref result = simplify_using_equality_direct_atm<node_t>(rev);
		CHECK(matches_wff_mod_and_or_any_of(result, { "x != 0" }));
	}

	TEST_CASE("idempotent for equality atom") {
		tref atm = get_nso_rr("xy = 0.").value().main->get();
		tref r1  = simplify_using_equality_direct_atm<node_t>(atm);
		tref r2  = simplify_using_equality_direct_atm<node_t>(r1);
		CHECK(tau::get(r1) == tau::get(r2));
	}
}

// ── simplify_using_equality_add_raw_equality ─────────────────────────────────

TEST_SUITE("simplify_using_equality_add_raw_equality") {

	TEST_CASE("T returns true") {
		auto uf  = make_uf();
		CHECK(simplify_using_equality_add_raw_equality<node_t>(uf, _T<node_t>()) == true);
	}

	TEST_CASE("F returns false") {
		auto uf  = make_uf();
		CHECK(simplify_using_equality_add_raw_equality<node_t>(uf, _F<node_t>()) == false);
	}

	TEST_CASE("x = y: both terms become connected") {
		auto uf  = make_uf();
		tref eq  = get_nso_rr("x = y.").value().main->get();
		tref x_t = tau::get(eq)[0].first();
		tref y_t = tau::get(eq)[0].second();
		bool ok  = simplify_using_equality_add_raw_equality<node_t>(uf, eq);
		CHECK(ok == true);
		CHECK(uf.connected(x_t, y_t));
	}

	TEST_CASE("x = x returns true with no connectivity contradiction") {
		auto uf  = make_uf();
		tref eq  = get_nso_rr("x = 0.").value().main->get();
		tref x_t = tau::get(eq)[0].first();
		bool ok  = simplify_using_equality_add_raw_equality<node_t>(uf, tau::build_bf_eq(x_t, x_t));
		CHECK(ok == true);
	}

	TEST_CASE("x = 0 then x = 1 is a contradiction") {
		auto uf  = make_uf();
		tref eq0 = get_nso_rr("x = 0.").value().main->get();
		tref eq1 = get_nso_rr("x = 1.").value().main->get();
		bool ok0 = simplify_using_equality_add_raw_equality<node_t>(uf, eq0);
		CHECK(ok0 == true);
		bool ok1 = simplify_using_equality_add_raw_equality<node_t>(uf, eq1);
		CHECK(ok1 == false);
	}

	TEST_CASE("x = y and y = z make x and z connected") {
		auto uf   = make_uf();
		tref eq1  = get_nso_rr("x = y.").value().main->get();
		tref eq2  = get_nso_rr("y = z.").value().main->get();
		tref x_t  = tau::get(eq1)[0].first();
		tref z_t  = tau::get(eq2)[0].second();
		simplify_using_equality_add_raw_equality<node_t>(uf, eq1);
		simplify_using_equality_add_raw_equality<node_t>(uf, eq2);
		CHECK(uf.connected(x_t, z_t));
	}
}

// ── simplify_using_equality_add_equality ─────────────────────────────────────

TEST_SUITE("simplify_using_equality_add_equality") {

	TEST_CASE("x = y (non-zero RHS) delegates to add_raw_equality") {
		auto uf  = make_uf();
		tref eq  = get_nso_rr("x = y.").value().main->get();
		tref x_t = tau::get(eq)[0].first();
		tref y_t = tau::get(eq)[0].second();
		bool ok  = simplify_using_equality_add_equality<node_t>(uf, eq);
		CHECK(ok == true);
		CHECK(uf.connected(x_t, y_t));
	}

	TEST_CASE("x = 0: term x connected to 0") {
		auto uf     = make_uf();
		tref eq     = get_nso_rr("x = 0.").value().main->get();
		tref x_t    = tau::get(eq)[0].first();
		tref zero_t = tau::get(eq)[0].second();
		bool ok     = simplify_using_equality_add_equality<node_t>(uf, eq);
		CHECK(ok == true);
		CHECK(uf.connected(x_t, zero_t));
	}

	TEST_CASE("x|y = 0 decomposes: x and y each connected to 0") {
		auto uf     = make_uf();
		tref eq     = get_nso_rr("x|y = 0.").value().main->get();
		tref eq_x   = get_nso_rr("x = 0.").value().main->get();
		tref eq_y   = get_nso_rr("y = 0.").value().main->get();
		tref x_t    = tau::get(eq_x)[0].first();
		tref y_t    = tau::get(eq_y)[0].first();
		tref zero_t = tau::get(eq_x)[0].second();
		bool ok     = simplify_using_equality_add_equality<node_t>(uf, eq);
		CHECK(ok == true);
		CHECK(uf.connected(x_t, zero_t));
		CHECK(uf.connected(y_t, zero_t));
	}

	TEST_CASE("x = 0 then x = 1 is a contradiction") {
		auto uf  = make_uf();
		tref eq0 = get_nso_rr("x = 0.").value().main->get();
		tref eq1 = get_nso_rr("x = 1.").value().main->get();
		simplify_using_equality_add_equality<node_t>(uf, eq0);
		CHECK(simplify_using_equality_add_equality<node_t>(uf, eq1) == false);
	}
}

// ── simplify_using_equality_simplify_equation ────────────────────────────────

TEST_SUITE("simplify_using_equality_simplify_equation") {

	TEST_CASE("T returned as-is") {
		auto uf  = make_uf();
		tref T   = _T<node_t>();
		tref res = simplify_using_equality_simplify_equation<node_t>(uf, T);
		CHECK(tau::get(res) == tau::get(T));
	}

	TEST_CASE("F returned as-is") {
		auto uf  = make_uf();
		tref F   = _F<node_t>();
		tref res = simplify_using_equality_simplify_equation<node_t>(uf, F);
		CHECK(tau::get(res) == tau::get(F));
	}

	TEST_CASE("no known equalities: equation returned unchanged") {
		auto uf  = make_uf();
		tref eq  = get_nso_rr("x = y.").value().main->get();
		tref res = simplify_using_equality_simplify_equation<node_t>(uf, eq);
		CHECK(tau::get(res) == tau::get(eq));
	}

	TEST_CASE("term known equal to 0 is replaced") {
		auto uf    = make_uf();
		tref eq_x0 = get_nso_rr("x = 0.").value().main->get();
		simplify_using_equality_add_raw_equality<node_t>(uf, eq_x0);
		tref eq_xy = get_nso_rr("x = y.").value().main->get();
		tref res   = simplify_using_equality_simplify_equation<node_t>(uf, eq_xy);
		// x was merged with 0 (0 < x), so x is replaced by 0; result differs from input
		CHECK(tau::get(res) != tau::get(eq_xy));
	}

	TEST_CASE("x = y known: x replaced by canonical representative in another eq") {
		auto uf   = make_uf();
		tref eq   = get_nso_rr("x = y.").value().main->get();
		simplify_using_equality_add_raw_equality<node_t>(uf, eq);
		// Now simplify "x = z": x should be replaced by the UF root (y or x)
		tref eq2  = get_nso_rr("x = z.").value().main->get();
		tref res  = simplify_using_equality_simplify_equation<node_t>(uf, eq2);
		// x and y are merged; the LHS of res should be the canonical rep
		tref lhs  = tau::get(res)[0].first();
		bool lhs_is_root = tau::get(lhs) == tau::get(uf.find(tau::get(eq)[0].first()));
		CHECK(lhs_is_root);
	}
}

// ── simplify_using_equality (main entry point) ───────────────────────────────

TEST_SUITE("simplify_using_equality") {
	TEST_CASE("1") {
		const char* sample = "xy|zx = 0 && xy = 0.";
		tref fm = get_nso_rr(sample).value().main->get();
		auto res_r = simplify_using_equality<node_t>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		CHECK( matches_wff_mod_and_or_any_of(res, { "yx|zx = 0" }) );
	}
	TEST_CASE("2") {
		const char* sample = "(o1[1]' = 0 && s = 0 && o1[1] = 0 && y|y'w != 0 && y != 0 && w != 0 && z != 0 && o1[0]' = 0 || o1[0]o1[1]'|o1[0]' = 0 && s = 0 && (s = 0 && o1[1] = 0 && y|y'w != 0 && y != 0 && w != 0 && z != 0 || z|z's != 0 && s != 0 && y|y'w != 0 && w != 0 && (z != 0 || y = 0 || o1[1]' = 0) && (y != 0 || z = 0) || z|z's != 0 && y|y'w != 0 && y != 0 && w != 0 && (s != 0 || o1[1] = 0) && (z != 0 || o1[1]' = 0)) && o1[0]' != 0) && v != 0 && x != 0 && o1[0] != 0.";
		tref fm = get_nso_rr(sample).value().main->get();
		auto res_r = simplify_using_equality<node_t>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		CHECK(tau::get(res).equals_F());
	}
	TEST_CASE("3") {
		const char* sample = "(w != 0 || o1[0]'&x = 0) && x&o1[0]'|o2[0] = 0 && x'|o1[0] != 1.";
		tref fm = get_nso_rr(sample).value().main->get();
		auto res_r = simplify_using_equality<node_t>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		CHECK(tau::get(res).equals_F());
	}
	TEST_CASE("4") {
		const char* sample = "zyx = 0 && x&(v|y&(t|z|s|r)|g) = w.";
		tref fm = get_nso_rr(sample).value().main->get();
		auto res_r = simplify_using_equality<node_t>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		// the simplification keeps the meaning of the formula
		auto equiv = normalizer<node_t>(tau::build_wff_equiv(fm, res));
		REQUIRE(equiv.has_value());
		CHECK(tau::get(equiv.value()).equals_T());
	}
	TEST_CASE("6") {
		const char* sample = "(ex x x = 0) && (ex x x != 0) && ad != 0 && z = 0 && ad = z.";
		tref fm = get_nso_rr(sample).value().main->get();
		auto res_r = simplify_using_equality<node_t>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		CHECK(tau::get(res).equals_F());
	}
	TEST_CASE("7") {
		const char* sample = "xy = 0 && vw = 0 && (yw|xy|vw = 0 && xv|yw|xy|vw = 0).";
		tref fm = get_nso_rr(sample).value().main->get();
		auto res_r = simplify_using_equality<node_t>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		// Each atom is a bf_eq between two plain variables, so its
		// orientation is a content-hash tie-break, and the conjunct order
		// is AND commutativity -- matches_wff_mod_and_or absorbs both, so
		// one shape covers every printed permutation.
		CHECK( matches_wff_mod_and_or(res, "yx = 0 && wv = 0 && wy = 0 && vx = 0") );
	}
	TEST_CASE("8") {
		const char* sample = "xyk|x'yk:bv[16] < 1 && y = 1.";
		tref fm = get_nso_rr(sample).value().main->get();
		auto res_r = simplify_using_equality<node_t>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		CHECK( matches_wff_mod_and_or(res, "y:bv[16]' = 0 && k:bv[16] < 1") );
	}
	TEST_CASE("9") {
		const char* sample = "xyk|x'yk:bv[16] !< 1 && y = 1.";
		tref fm = get_nso_rr(sample).value().main->get();
		auto res_r = simplify_using_equality<node_t>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		CHECK( matches_wff_mod_and_or(res, "y:bv[16]' = 0 && k:bv[16]' = 0") );
	}
	TEST_CASE("10") {
		const char* sample = "xyk|x'yk:bv[16] > 0 && y = 1.";
		tref fm = get_nso_rr(sample).value().main->get();
		auto res_r = simplify_using_equality<node_t>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		CHECK( matches_wff_mod_and_or(res, "y:bv[16]' = 0 && {0}:bv[16] < k") );
	}
	TEST_CASE("11") {
		const char* sample = "xyk|x'yk:bv[16] !> 0 && y = 1.";
		tref fm = get_nso_rr(sample).value().main->get();
		auto res_r = simplify_using_equality<node_t>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		CHECK( matches_wff_mod_and_or(res, "y:bv[16]' = 0 && k:bv[16] = 0") );
	}
	TEST_CASE("12") {
		const char* sample = "xyk|x'yk:bv[16] <= 0 && y = 1.";
		tref fm = get_nso_rr(sample).value().main->get();
		auto res_r = simplify_using_equality<node_t>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		CHECK( matches_wff_mod_and_or(res, "y:bv[16]' = 0 && k:bv[16] = 0") );
	}
	TEST_CASE("13") {
		const char* sample = "xyk|x'yk:bv[16] !<= 0 && y = 1.";
		tref fm = get_nso_rr(sample).value().main->get();
		auto res_r = simplify_using_equality<node_t>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		CHECK( matches_wff_mod_and_or(res, "y:bv[16]' = 0 && k !<= {0}:bv[16]") );
	}
	TEST_CASE("14") {
		const char* sample = "xyk|x'yk:bv[16] >= 1 && y = 1.";
		tref fm = get_nso_rr(sample).value().main->get();
		auto res_r = simplify_using_equality<node_t>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		CHECK( matches_wff_mod_and_or(res, "y:bv[16]' = 0 && k:bv[16]' = 0") );
	}
	TEST_CASE("15") {
		const char* sample = "xyk|x'yk:bv[16] !>= 1 && y = 1.";
		tref fm = get_nso_rr(sample).value().main->get();
		auto res_r = simplify_using_equality<node_t>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		CHECK( matches_wff_mod_and_or(res, "y:bv[16]' = 0 && 1 !<= k:bv[16]") );
	}
	// ── 3-level nested OR: uf_stack balance and branch isolation ────────────────

	TEST_CASE("nested_or_3_identical_branches_simplified") {
		// Three identical branches; each has x=0 so y=x simplifies to y=0.
		// Exercises the uf_stack push/pop path for 3+ nested disjunctions and
		// verifies the stack remains balanced (caught by the DBG assert inside
		// simplify_using_equality).
		const char* sample =
			"(x = 0 && y = x) || ((x = 0 && y = x) || (x = 0 && y = x)).";
		tref fm = get_nso_rr(sample).value().main->get();
		auto res_r = simplify_using_equality<node_t>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		CHECK(tau::get(res).to_str() == "x = 0 && y = 0");
	}

	TEST_CASE("nested_or_3_branch_isolation") {
		// x=0 established in branch 1 must NOT propagate into branches 2/3.
		// If the uf_stack leaks across OR boundaries, y=x and z=x would be
		// incorrectly simplified to y=0 and z=0.
		const char* sample = "(x = 0) || (y = x || z = x).";
		tref fm = get_nso_rr(sample).value().main->get();
		auto res_r = simplify_using_equality<node_t>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		// y=x and z=x stay in some orientation -- they must NOT become
		// y=0/z=0. Disjunct order is wff_or commutativity, and each
		// equality's own operand orientation is a content-hash tie-break
		// too, since both sides are plain variables and term_comp falls
		// through to tau::subtree_less. matches_wff_mod_and_or absorbs
		// both. An equality between operands of different term_comp
		// categories (e.g. an io variable against a plain one) would
		// still have to match exactly.
		CHECK(matches_wff_mod_and_or(res, "x = 0 || x = y || x = z"));
	}

	TEST_CASE("nested_or_3_distinct_branches_each_simplified") {
		// Three distinct branches: each has its own equality that simplifies
		// a different atom. The equalities must not bleed across branches.
		const char* sample =
			"(x = 0 && y = x) || ((x = 1 && z = x) || (x = 0 && w = x)).";
		tref fm = get_nso_rr(sample).value().main->get();
		auto res_r = simplify_using_equality<node_t>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		CHECK(tau::get(res).to_str() ==
			"x = 0 && y = 0 || x' = 0 && z = 1 || x = 0 && w = 0");
	}

	TEST_CASE("nested_or_scope_inherits_and_undoes") {
		// The inner disjunct z = y sees y = 0 from its enclosing scope;
		// its own z ~ 0 must be gone in the sibling w = z, and the
		// first disjunct's y ~ 0 must be gone in the outer sibling w = y,
		// while x = 0 reaches every disjunct.
		const char* sample =
			"x = 0 && (y = x && (z = y || w = z) || w = y).";
		tref fm = get_nso_rr(sample).value().main->get();
		auto res_r = simplify_using_equality<node_t>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		CHECK(matches_wff_mod_and_or(res,
			"x = 0 && (y = 0 && (z = 0 || w = z) || w = y)"));
	}

	// ── IO variable all_inputs guard ─────────────────────────────────────────────

	// ── IO variable all_inputs guard ─────────────────────────────────────────────
	// The uf_find lambda inside simplify_using_equality_simplify_equation must
	// preserve subterms whose variables are ALL input streams. The time-offset
	// variable 't' inside io_var nodes (e.g. i1[t] → variable{io_var{..., t}})
	// must NOT be treated as a non-input variable — fix uses visit_subtree to
	// skip io_var subtrees so that 't' is never visited by the input_vars check.

	TEST_CASE("io_output_var_replaced_by_input_var") {
		// After establishing o1 ↔ i1, a second occurrence of o1 is substituted
		// with i1. This verifies the output stream IS simplified, and that the
		// input stream i1[t] contained in the result does NOT trigger the bug
		// (i.e. i1[t] is not itself further replaced once it appears as a result).
		const char* s = "o1[t] = i1[t] && o2[t] = o1[t].";
		tref fm = get_nso_rr(s).value().main->get();
		auto res_r = simplify_using_equality<node_t>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		// Operand orientation within each equality (output left, input
		// right) is decided by term_comp's documented input/output
		// priority, never reaching the subtree_less tie-break, so it is
		// exact and hash-policy-independent here -- assert both conjuncts'
		// strings precisely. Which conjunct comes first is AND
		// commutativity, decided by a content hash, so that part is
		// checked order-insensitively.
		trefs conjs = get_cnf_wff_clauses<node_t>(res);
		strings got;
		for (tref c : conjs) got.push_back(tau::get(c).to_str());
		std::ranges::sort(got);
		strings expected = {
			"o1[t]:tau = i1[t]:tau", "o2[t]:tau = i1[t]:tau" };
		std::ranges::sort(expected);
		CHECK(got == expected);
	}

	TEST_CASE("io_output_var_replaced_when_equality_added_later") {
		// Same as above but the equalities are in reversed order: o2=o1 comes
		// first, then o1=i1 is added to the UF. o1 and o2 collapse to a
		// single representative, used consistently in both conjuncts, and
		// i1[t] is not itself substituted.
		//
		// o1 and o2 are the same term_comp category, so which one wins as
		// the representative is decided by tau::subtree_less -- a content
		// hash, not a canonical order.
		// Rather than enumerate the two possible full strings, match the
		// structural invariant directly: whichever variable is first is
		// backreferenced as the representative in the second conjunct, and
		// the two variables differ.
		const char* s = "o2[t] = o1[t] && o1[t] = i1[t].";
		tref fm = get_nso_rr(s).value().main->get();
		auto res_r = simplify_using_equality<node_t>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		std::string out = tau::get(res).to_str();
		static const std::regex re(
			R"(^(o1|o2)\[t\]:tau = (o1|o2)\[t\]:tau && \2\[t\]:tau = i1\[t\]:tau$)");
		std::smatch m;
		REQUIRE(std::regex_match(out, m, re));
		CHECK(m[1].str() != m[2].str());
	}

	TEST_CASE("io_input_var_not_substituted_despite_being_in_uf") {
		// After adding i1[t] = 0 to the UF, uf.find(i1[t]) = 0. Without the
		// all_inputs guard, o1[t] = i1[t] would be simplified to o1[t] = 0.
		// With the guard, i1[t] is preserved because it is an input stream.
		// The bug (before fix) was that the time-offset variable 't' inside
		// i1[t]'s io_var subtree was mistakenly treated as a non-input variable,
		// setting all_inputs = false and allowing the substitution.
		const char* s = "i1[t] = 0 && o1[t] = i1[t].";
		tref fm = get_nso_rr(s).value().main->get();
		auto res_r = simplify_using_equality<node_t>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		// i1[t] must NOT be replaced by 0 in the second conjunct
		CHECK(tau::get(res).to_str() == "i1[t]:tau = 0 && o1[t]:tau = i1[t]:tau");
	}
}

// ── Sub-formulas that are not facts of the enclosing scope ───────────────────
//
// The pass models a conjunction (its conjuncts are facts of the current
// scope), a disjunction (which opens a scope) and atomic formulas. `to_nnf`,
// which it runs first, is what guarantees nothing else appears. When that
// guarantee did not hold, descending into an implication registered its
// antecedent and consequent as asserted equalities of the enclosing
// conjunctive scope: `(x=0 -> y=0) && (y=0 -> z=0)` came back as
// `(x=0 -> y=0) && z = 0`, with the second link turned into an assertion --
// a formula equivalent to neither the input nor its negation (issue #69).
//
// The sugar node has to be built with the construction hooks off, since they
// are what desugars `->`. That is not a contrivance: a Tau-BA constant is
// parsed exactly that way (`tau_spec` sets `reget_with_hooks = false`) and,
// unlike every other parsed formula, never goes through `api::simplify`,
// whose `reget` is what desugars them.
//
// The fix is in `to_nnf`, so what these pin is the contract -- whatever shape
// the input arrives in, the result must still mean the same thing. The
// `visit` guard added alongside is defence in depth for a shape `to_nnf`
// might not cover and is not reachable from here.

// Builds `wff(sym(args...))` without the hooks that would desugar it.
static tref raw_sugar(typename node_t::type sym, const trefs& args) {
	use_hooks_guard<node_t> hooks_off(false);
	return tau::get(tau::wff, tau::get(sym, args));
}

TEST_SUITE("simplify_using_equality: non-conjunctive sub-formulas") {

	TEST_CASE("implication chain keeps both links") {
		tref x0 = get_nso_rr("x = 0.").value().main->get();
		tref y0 = get_nso_rr("y = 0.").value().main->get();
		tref z0 = get_nso_rr("z = 0.").value().main->get();
		tref fm = tau::build_wff_and(
			raw_sugar(tau::wff_imply, { x0, y0 }),
			raw_sugar(tau::wff_imply, { y0, z0 }));
		auto res_r = simplify_using_equality<node_t>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		// The same chain built through the hooks, i.e. desugared.
		tref expected = tau::build_wff_and(
			tau::build_wff_imply(x0, y0),
			tau::build_wff_imply(y0, z0));
		CHECK( are_nso_equivalent<node_t>(res, expected).value() );
	}

	TEST_CASE("reverse implication chain keeps both links") {
		tref x0 = get_nso_rr("x = 0.").value().main->get();
		tref y0 = get_nso_rr("y = 0.").value().main->get();
		tref z0 = get_nso_rr("z = 0.").value().main->get();
		tref fm = tau::build_wff_and(
			raw_sugar(tau::wff_rimply, { y0, x0 }),
			raw_sugar(tau::wff_rimply, { z0, y0 }));
		auto res_r = simplify_using_equality<node_t>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		tref expected = tau::build_wff_and(
			tau::build_wff_rimply(y0, x0),
			tau::build_wff_rimply(z0, y0));
		CHECK( are_nso_equivalent<node_t>(res, expected).value() );
	}

	TEST_CASE("equivalence chain keeps both links") {
		tref x0 = get_nso_rr("x = 0.").value().main->get();
		tref y0 = get_nso_rr("y = 0.").value().main->get();
		tref z0 = get_nso_rr("z = 0.").value().main->get();
		tref fm = tau::build_wff_and(
			raw_sugar(tau::wff_equiv, { x0, y0 }),
			raw_sugar(tau::wff_equiv, { y0, z0 }));
		auto res_r = simplify_using_equality<node_t>(fm);
		REQUIRE(res_r.has_value());
		tref res = res_r.value();
		tref expected = tau::build_wff_and(
			tau::build_wff_equiv(x0, y0),
			tau::build_wff_equiv(y0, z0));
		CHECK( are_nso_equivalent<node_t>(res, expected).value() );
	}
}

// ── issue #130: a representative must not contain its own class member ──────

TEST_SUITE("simplify_using_equality: self-containing representatives") {

	// `x & y' = x` also merges its negations `x' | y` and `x'`. With the
	// hash-first order `x' | y` could represent `x'`, and rewriting then
	// descended into the replacement forever (std::bad_alloc). Which input
	// hit it depended on the variable names, so every naming is checked.
	const std::vector<std::string> self_absorbing = {
		"x = x & y' && x' != 0.",
		"a = a & b && a' != 0.",
		"u = u & v && u' != 0.",
		"y = y & w && y' != 0.",
		"x = x & y' && z = x'.",
		"x' & z = 0 && x = x & y'.",
		"y' != 0 && w'y = y.",
	};

	TEST_CASE("a compound term orders after its own subterm") {
		tref atm   = get_nso_rr("x' | y = x'.").value().main->get();
		tref big   = tau::get(atm)[0].first();
		tref small = tau::get(atm)[0].second();
		CHECK(simplify_using_equality_term_comp<node_t>(small, big) == true);
		CHECK(simplify_using_equality_term_comp<node_t>(big, small) == false);
	}

	TEST_CASE("the representative of a negation class is the smaller term") {
		for (const auto& src : { "x & y' = x.", "a & b = a.",
			"u & v = u.", "y & w = y." })
		{
			CAPTURE(src);
			auto uf = make_uf();
			tref eq = get_nso_rr(src).value().main->get();
			simplify_using_equality_add_raw_equality<node_t>(uf, eq);
			// the negated right-hand side: x', a', u', y'
			tref neg = tau::build_bf_neg(tau::get(eq)[0].second());
			tref rep = uf.find(neg);
			CHECK((tau::get(rep) == tau::get(neg)
				|| !tau::get(rep).find_top([&](tref n) {
					return tau::get(n) == tau::get(neg); })));
		}
	}

	TEST_CASE("simplification terminates and keeps the meaning") {
		for (const auto& src : self_absorbing) {
			CAPTURE(src);
			tref fm  = get_nso_rr(src.c_str()).value().main->get();
			auto res_r = simplify_using_equality<node_t>(fm);
			REQUIRE( res_r.has_value() );
			tref res = res_r.value();
			REQUIRE(res != nullptr);
			CHECK( are_nso_equivalent<node_t>(res, fm).value() );
		}
	}
}
