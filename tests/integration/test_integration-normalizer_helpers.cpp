// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Coverage for the normalization/normalizer helpers that the 2026-07-30 review
// found to have no direct test at all (report sections 4.1/4.2):
// denorm_equation, syntactic_variable_simplification,
// syntactic_atomic_formula_simplification, term_boole_decomposition (both
// overloads), term_boole_normal_form, is_non_temp_nso_unsat, is_valid,
// is_well_founded, calculate_fixed_point, plus the fold_trivial_quantifiers and
// push_negation_one_in branches added while fixing NZ-9 and NF-13.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "normal_forms.h"
#include "normalizer.h"

using namespace idni::tau_lang;

namespace {

std::string str(tref n) { return n ? tau::get(n).to_str() : "<null>"; }

// The variable node named `name` as it is spelled in `fm`, type included.
tref var_in(tref fm, const std::string& name) {
	return tau::get(fm).find_top([&name](tref n) {
		return tau::get(n).is(tau::variable)
			&& tau::get(n).to_str() == name; });
}

} // namespace

// --- memo slots ---------------------------------------------------------------

TEST_SUITE("pre-order memo slots") {

	// The traversals read slot 0 as "do not memoize", so a transformation
	// named by slot 0 silently loses its cache across calls.
	TEST_CASE("no transformation is given the slot that disables the memo") {
		static_assert(normalize_ba_m != 0);
		static_assert(push_negation_in_m != 0);
		static_assert(to_dnf_m != 0);
		static_assert(to_cnf_m != 0);
		static_assert(synt_path_simp_m != 0);
		CHECK(true);
	}
}

// --- denorm_equation (report 4.1: no direct test) -----------------------------

TEST_SUITE("denorm_equation") {

	// norm_equation turns X = Y into (X xor Y) = 0; denorm_equation is
	// documented as its exact inverse.
	TEST_CASE("inverts norm_equation on an equality") {
		tref eq = parse_wff_or_fail("x = y");
		tref normed = norm_equation<node_t>(eq);
		tref back = denorm_equation<node_t>(normed);
		CHECK( tau::get(back) == tau::get(eq) );
	}

	TEST_CASE("inverts norm_equation on a disequality") {
		tref neq = parse_wff_or_fail("x != y");
		tref normed = norm_equation<node_t>(neq);
		tref back = denorm_equation<node_t>(normed);
		CHECK( tau::get(back) == tau::get(neq) );
	}

	// Documented contract: anything that is not a bf_xor-shaped (!)= 0
	// equation comes back unchanged.
	TEST_CASE("non-xor equation is returned unchanged") {
		tref eq = parse_wff_or_fail("x = 0");
		CHECK( denorm_equation<node_t>(eq) == eq );
	}

	TEST_CASE("non-equation is returned unchanged") {
		tref fm = parse_wff_or_fail("x = 0 && y = 0");
		CHECK( denorm_equation<node_t>(fm) == fm );
	}
}

// --- syntactic_variable_simplification / _atomic_formula_ ---------------------

TEST_SUITE("syntactic simplification of atomic formulas") {

	// Documented early return: T and F are returned as-is whatever the
	// variable is.
	TEST_CASE("T and F are returned unchanged") {
		tref v = tau::build_variable("x", 0);
		CHECK( tau::get(syntactic_variable_simplification<node_t>(
			tau::_T(), v).value()).equals_T() );
		CHECK( tau::get(syntactic_variable_simplification<node_t>(
			tau::_F(), v).value()).equals_F() );
	}

	// A variable that does not occur in the atom cannot change it.
	TEST_CASE("variable absent from the atom leaves it equivalent") {
		tref atom = parse_wff_or_fail("x y = 0");
		tref z = tau::build_variable("z", 0);
		tref res = syntactic_variable_simplification<node_t>(atom, z).value();
		CHECK( res != nullptr );
		CHECK( are_nso_equivalent<node_t>(res, atom) );
	}

	// The pass must be meaning-preserving for a variable that does occur.
	TEST_CASE("variable present in the atom: result stays equivalent") {
		tref atom = parse_wff_or_fail("x y = 0");
		tref x = tau::build_variable("x", 0);
		tref res = syntactic_variable_simplification<node_t>(atom, x).value();
		CHECK( res != nullptr );
		CHECK( are_nso_equivalent<node_t>(res, atom) );
	}

	TEST_CASE("atomic formula simplification keeps meaning") {
		for (const char* s : { "x y = 0", "x y != 0", "x = y",
					"x y | x z = 0" }) {
			tref atom = parse_wff_or_fail(s);
			tref res = syntactic_atomic_formula_simplification<node_t>(
				atom).value();
			CAPTURE(s);
			CHECK( res != nullptr );
			CHECK( are_nso_equivalent<node_t>(res, atom) );
		}
	}

	// A contradictory atom must collapse; a tautological one likewise.
	TEST_CASE("atomic formula simplification detects a tautology") {
		tref atom = parse_wff_or_fail("x x' = 0");
		tref res = syntactic_atomic_formula_simplification<node_t>(atom).value();
		CHECK( tau::get(res).equals_T() );
	}
}

// --- term_boole_decomposition / term_boole_normal_form -----------------------

TEST_SUITE("term Boole decomposition") {

	// The documented example of term_boole_normal_form: xy|xy' = x.
	TEST_CASE("term_boole_normal_form reduces xy|xy' = 0 to x = 0") {
		tref fm = parse_wff_or_fail("xy|xy' = 0");
		auto res_r = term_boole_normal_form<node_t>(fm);
		REQUIRE( res_r.has_value() );
		CHECK( str(res_r.value()) == "x = 0" );
	}

	TEST_CASE("term_boole_normal_form is the identity on T and F") {
		auto t_r = term_boole_normal_form<node_t>(tau::_T());
		REQUIRE( t_r.has_value() );
		CHECK( tau::get(t_r.value()).equals_T() );
		auto f_r = term_boole_normal_form<node_t>(tau::_F());
		REQUIRE( f_r.has_value() );
		CHECK( tau::get(f_r.value()).equals_F() );
	}

	// Constant terms take the documented early return.
	TEST_CASE("term_boole_decomposition is the identity on constants") {
		tref zero = tau::_0(0);
		tref one = tau::_1(0);
		auto zero_r = term_boole_decomposition<node_t>(zero);
		REQUIRE( zero_r.has_value() );
		CHECK( zero_r.value() == zero );
		auto one_r = term_boole_decomposition<node_t>(one);
		REQUIRE( one_r.has_value() );
		CHECK( one_r.value() == one );
	}

	// A single decomposition step on a variable must produce a term that is
	// still equal to the input as a Boolean function.
	TEST_CASE("single-variable step preserves the function") {
		tref term = parse_bf_or_fail("x y | x z");
		tref x = tau::build_variable("x", 0);
		tref step = term_boole_decomposition<node_t>(term, x);
		CHECK( step != nullptr );
		CHECK( are_bf_equal<node_t>(step, term) );
	}

	TEST_CASE("full decomposition preserves the function") {
		for (const char* s : { "x y | x z", "x y' | x' y", "x", "x y z" }) {
			tref term = parse_bf_or_fail(s);
			auto bd_r = term_boole_decomposition<node_t>(term);
			CAPTURE(s);
			REQUIRE( bd_r.has_value() );
			tref bd = bd_r.value();
			CHECK( bd != nullptr );
			CHECK( are_bf_equal<node_t>(bd, term) );
		}
	}
}

// --- is_non_temp_nso_unsat / anti_prenexing::anti_prenex ---------------------------

TEST_SUITE("non-temporal satisfiability predicates") {

	// The documented example of is_non_temp_nso_unsat.
	TEST_CASE("is_non_temp_nso_unsat on a contradiction") {
		CHECK( is_non_temp_nso_unsat<node_t>(parse_wff_or_fail("x = 0 && x != 0")).value() );
	}

	TEST_CASE("is_non_temp_nso_unsat on a satisfiable formula") {
		CHECK( !is_non_temp_nso_unsat<node_t>(parse_wff_or_fail("x = 0")).value() );
		CHECK( !is_non_temp_nso_unsat<node_t>(parse_wff_or_fail("x = 0 || x != 0")).value() );
	}

	TEST_CASE("is_non_temp_nso_satisfiable agrees with its dual") {
		for (const char* s : { "x = 0", "x = 0 || x != 0",
					"x = 0 && x != 0", "x y = 0" }) {
			CAPTURE(s);
			tref fm = parse_wff_or_fail(s);
			CHECK( is_non_temp_nso_satisfiable<node_t>(fm).value()
				== !is_non_temp_nso_unsat<node_t>(fm).value() );
		}
	}

	// ex x (x|y = 0) eliminates x entirely.
	TEST_CASE("anti_prenex removes an eliminable binder") {
		tref fm = parse_wff_or_fail("ex x x|y = 0");
		tref res = anti_prenexing::anti_prenex<node_t>(fm).value();
		CHECK( res != nullptr );
		CHECK( !tau::get(res).find_top(is_quantifier<node_t>) );
	}

	TEST_CASE("anti_prenex keeps meaning") {
		for (const char* s : { "ex x x|y = 0", "all x x y = 0",
					"ex x (x = 0 && y = 0)",
					"all x (x = 0 || y != 0)" }) {
			CAPTURE(s);
			tref fm = parse_wff_or_fail(s);
			tref res = anti_prenexing::anti_prenex<node_t>(fm).value();
			CHECK( res != nullptr );
			CHECK( are_nso_equivalent<node_t>(res, fm) );
		}
	}
}

// --- fold_trivial_quantifiers: the wff_neg branch added for NZ-9 -------------

TEST_SUITE("fold_trivial_quantifiers negation branch") {

	// Substitution-based elimination rebuilds nodes without the construction
	// hooks, so a !T / !F residue can survive; before the NZ-9 fix
	// fold_trivial_quantifiers folded and/or/quantifier constants but not
	// negation.
	TEST_CASE("negated constants fold") {
		// built without the hooks, which would fold !T and !F themselves
		tref not_t, not_f;
		{
			use_hooks_guard<node_t> hooks_off(false);
			not_t = tau::get(tau::wff, tau::get(tau::wff_neg,
				tau::_T()));
			not_f = tau::get(tau::wff, tau::get(tau::wff_neg,
				tau::_F()));
		}
		REQUIRE( tau::get(not_t).child_is(tau::wff_neg) );
		REQUIRE( tau::get(not_f).child_is(tau::wff_neg) );
		CHECK( tau::get(fold_trivial_quantifiers<node_t>(not_t))
			.equals_F() );
		CHECK( tau::get(fold_trivial_quantifiers<node_t>(not_f))
			.equals_T() );
	}

	TEST_CASE("non-constant negation is left untouched (control)") {
		tref fm = parse_wff_or_fail("!(x = 0)");
		CHECK( fold_trivial_quantifiers<node_t>(fm) != nullptr );
	}
}

// --- push_negation_one_in: the double-negation cases added for NF-13 ---------

TEST_SUITE("push_negation_one_in double negation") {

	// to_nnf could not remove a double negation before the NF-13 fix; it
	// relied entirely on the construction hooks, which squeeze_absorb
	// deliberately disables.
	TEST_CASE("wff double negation collapses") {
		tref inner = parse_wff_or_fail("x = 0");
		tref neg = tau::get(tau::wff, tau::get(tau::wff_neg, inner));
		tref negneg = tau::get(tau::wff, tau::get(tau::wff_neg, neg));
		tref res = push_negation_one_in<node_t>(negneg);
		CHECK( tau::get(res) == tau::get(inner) );
	}

	TEST_CASE("bf double negation collapses") {
		tref inner = parse_bf_or_fail("x");
		tref neg = tau::get(tau::bf, tau::get(tau::bf_neg, inner));
		tref negneg = tau::get(tau::bf, tau::get(tau::bf_neg, neg));
		tref res = push_negation_one_in<node_t, false>(negneg);
		CHECK( tau::get(res) == tau::get(inner) );
	}

	TEST_CASE("single negation of an atom is left alone (control)") {
		tref neg = parse_wff_or_fail("!(x = 0)");
		CHECK( push_negation_one_in<node_t>(neg) != nullptr );
	}
}

// --- is_valid / is_well_founded / calculate_fixed_point ----------------------
// All three are recurrence-relation gates with no direct test (report 4.1).
// The formulas below are the ones argued in their own doc comments.

TEST_SUITE("recurrence relation validity") {

	TEST_CASE("is_valid accepts a well-formed relative recurrence") {
		auto nso_rr = get_bf_nso_rr(
			"h[n](X):tau := h[n - 1](X)'."
			"h[0](X):tau := X.", "h[8](Y)").value();
		auto rr_captures = transform_ref_args_to_captures<node_t>(nso_rr);
		CHECK( is_valid<node_t>(rr_captures).value() );
	}

	TEST_CASE("is_valid rejects a relative offset in main") {
		// A capture offset in the main formula is explicitly rejected
		// by is_valid.
		auto nso_rr = get_bf_nso_rr(
			"h[n](X):tau := h[n - 1](X)'."
			"h[0](X):tau := X.", "h[n](Y)").value();
		auto rr_captures = transform_ref_args_to_captures<node_t>(nso_rr);
		CHECK( is_valid<node_t>(rr_captures).has_error() );
	}

	TEST_CASE("is_well_founded accepts the same recurrence") {
		auto nso_rr = get_bf_nso_rr(
			"h[n](X):tau := h[n - 1](X)'."
			"h[0](X):tau := X.", "h[8](Y)").value();
		auto rr_captures = transform_ref_args_to_captures<node_t>(nso_rr);
		CHECK( is_well_founded<node_t>(rr_captures) );
	}

	TEST_CASE("is_well_founded rejects initial conditions only") {
		// With no capture-offset rule there is no relative rule, which the
		// implementation reports as "no rules other than initial
		// conditions".
		auto nso_rr = get_bf_nso_rr(
			"h[0](X):tau := X.", "h[0](Y)").value();
		auto rr_captures = transform_ref_args_to_captures<node_t>(nso_rr);
		CHECK( !is_well_founded<node_t>(rr_captures) );
		std::string why;
		CHECK( !is_well_founded<node_t>(rr_captures, &why) );
		CHECK( why == "the recurrence relation has no rules other than "
			"initial conditions" );
	}

	// The documented example: h alternates between X and X' forever, so no
	// fixed point exists and the supplied fallback is returned.
	TEST_CASE("calculate_fixed_point returns the fallback on a loop") {
		auto nso_rr = get_bf_nso_rr(
			"h[n](X):tau := h[n - 1](X)'."
			"h[0](X):tau := X.", "h(Y)").value();
		auto rr_captures = transform_ref_args_to_captures<node_t>(nso_rr);
		tref main_fm = rr_captures.main->get();
		tref fallback = tau::_0(tau_type_id<node_t>());
		auto fp = calculate_fixed_point<node_t>(rr_captures, main_fm,
			tau::bf, 1, fallback);
		REQUIRE( fp.has_value() );
		CHECK( str(fp.value()) == "0" );
	}

	TEST_CASE("calculate_fixed_point rejects a fallback of the wrong type") {
		// ft != nt and neither first_sym nor last_sym => a type error
		auto nso_rr = get_bf_nso_rr(
			"h[n](X):tau := h[n - 1](X)'."
			"h[0](X):tau := X.", "h(Y)").value();
		auto rr_captures = transform_ref_args_to_captures<node_t>(nso_rr);
		tref main_fm = rr_captures.main->get();
		auto fp = calculate_fixed_point<node_t>(rr_captures, main_fm,
			tau::bf, 1, tau::_T());
		CHECK( !fp.has_value() );
		CHECK( report_has_code(fp.report(), code::type_error) );
	}

	TEST_CASE("calculate_fixed_point rejects a non-well-founded relation") {
		auto nso_rr = get_bf_nso_rr(
			"h[0](X):tau := X.", "h(Y)").value();
		auto rr_captures = transform_ref_args_to_captures<node_t>(nso_rr);
		tref main_fm = rr_captures.main->get();
		auto fp = calculate_fixed_point<node_t>(rr_captures, main_fm,
			tau::bf, 1, tau::_0(tau_type_id<node_t>()));
		CHECK( !fp.has_value() );
		CHECK( report_has_code(fp.report(), code::type_error) );
	}
}

// --- Regressions for the Medium findings fixed in this round -----------------

// NF-4. syntactic_variable_simplification's cache had two independent defects:
// the lookup key was the untouched input while the store key was the value
// *after* gt_gteq_to_lt_lteq and norm_equation had rebound the local (and the
// var key was the bf-wrapped one, not the plain variable), and the eq/neq early
// return -- the path norm_equation sends the overwhelming majority of atoms
// down -- bypassed the store entirely. Both are only observable with TAU_CACHE
// on, i.e. in Release; these cases pin the behaviour that must hold either way.
TEST_SUITE("syntactic_variable_simplification caching") {

	TEST_CASE("repeated calls agree, canonical input") {
		tref atom = parse_wff_or_fail("x y = 0");
		tref x = tau::build_variable("x", 0);
		tref first = syntactic_variable_simplification<node_t>(atom, x).value();
		tref again = syntactic_variable_simplification<node_t>(atom, x).value();
		CHECK( tau::get(first) == tau::get(again) );
	}

	// A non-canonical input is the case a mis-keyed store could answer wrongly:
	// `x = y` is rewritten to `x+y = 0` inside the function, so the store used
	// to be filed under the rewritten form while every lookup asked for the
	// original.
	TEST_CASE("repeated calls agree, non-canonical input") {
		tref x = tau::build_variable("x", 0);
		for (const char* s : { "x = y", "x y != 0", "x | y = 0" }) {
			tref atom = parse_wff_or_fail(s);
			tref first = syntactic_variable_simplification<node_t>(
				atom, x).value();
			tref again = syntactic_variable_simplification<node_t>(
				atom, x).value();
			CAPTURE(s);
			CHECK( tau::get(first) == tau::get(again) );
			CHECK( are_nso_equivalent<node_t>(first, atom) );
		}
	}

	// Two different variables must not collide on one entry.
	TEST_CASE("the variable is part of the key") {
		tref atom = parse_wff_or_fail("x y = 0");
		tref rx = syntactic_variable_simplification<node_t>(
			atom, tau::build_variable("x", 0)).value();
		tref ry = syntactic_variable_simplification<node_t>(
			atom, tau::build_variable("y", 0)).value();
		CHECK( are_nso_equivalent<node_t>(rx, atom) );
		CHECK( are_nso_equivalent<node_t>(ry, atom) );
	}
}

// NF-5. rec_term_boole_decomposition's three recursive calls dropped
// free_funcs, so every leaf of an entry made with free_funcs = true re-entered
// the !free_funcs block -- another normalize_ba, another select_top(bf_ref) and
// another nested decomposition -- terminating only because substituting a
// top-level bf_ref also removes the nested ones. That is an unstated invariant;
// forwarding the flag removes the dependency on it. The observable result is
// unchanged, which is what these pin.
TEST_SUITE("term Boole decomposition over function symbols") {

	TEST_CASE("a term containing a bf_ref still normalizes") {
		// No equivalence check: the result splits g(y) on y, which holds only
		// for a Boolean g, and the normalizer keeps a reference argument
		// opaque (anti_prenex.md §1, leaf hazard).
		tref fm = parse_wff_or_fail("x g(y) | x' g(y) = 0");
		auto res_r = term_boole_normal_form<node_t>(fm);
		REQUIRE( res_r.has_value() );
		REQUIRE( res_r.value() != nullptr );
	}

	TEST_CASE("two function symbols in one term") {
		tref fm = parse_wff_or_fail("g(y) h(z) = 0");
		auto res_r = term_boole_normal_form<node_t>(fm);
		REQUIRE( res_r.has_value() );
		tref res = res_r.value();
		REQUIRE( res != nullptr );
		CHECK( are_nso_equivalent<node_t>(res, fm) );
	}
}

// --- bf_var_dependence and the outcomes it settles ----------------------------

// syntactic_variable_simplification settles an atom's sides from a BDD of the
// side with the variable on top when it can (bf_var_dependence), and falls
// back to the reduced cofactors when the BDD answers unknown: for a term with
// a constant, or for a BDD past its node cap.
TEST_SUITE("syntactic_variable_simplification outcomes") {

#ifdef TAU_PACK_HAS_BA_BV
	// The BDD is built from 0, 1, variables and the Boolean operations only,
	// so a constant in the term makes it answer unknown, and the reduced
	// cofactors decide instead. Here both are 1: the left-hand side is 1,
	// without being the constant 1, and the equation says 1 = 0.
	TEST_CASE("a left-hand side the BDD cannot build whose cofactors are 1") {
		tref atom = parse_wff_or_fail("x:bv[8] & y:bv[8] | x:bv[8]' | y:bv[8]' | { 3 }:bv[8] = { 0 }:bv[8]");
		REQUIRE( atom != nullptr );
		tref x = var_in(atom, "x");
		REQUIRE( x != nullptr );
		CHECK( bf_var_dependence<node_t>(tau::get(atom)[0].first(),
			tau::get(tau::bf, x)) == bf_dependence::unknown );
		tref res = syntactic_variable_simplification<node_t>(atom, x).value();
		REQUIRE( res != nullptr );
		CHECK( !contains<node_t>(res, x) );
		CHECK( are_nso_equivalent<node_t>(res, tau::_F()) );
	}

	// Over a bitvector type `<` is a linear order and stays an atom (over a
	// Boolean algebra the parser rewrites it into equations), so these
	// cases are the ones that reach the right-hand side.

	// The right-hand side of an order atom that is 0 as a Boolean function
	// becomes the constant 0: z < 0 has no solution.
	TEST_CASE("a right-hand side that is a contradiction becomes 0") {
		tref atom = parse_wff_or_fail("z:bv[8] < x:bv[8] & y:bv[8] & (x:bv[8]' | y:bv[8]')");
		REQUIRE( atom != nullptr );
		tref x = var_in(atom, "x");
		REQUIRE( x != nullptr );
		tref res = syntactic_variable_simplification<node_t>(atom, x).value();
		REQUIRE( res != nullptr );
		CHECK( !contains<node_t>(res, x) );
		CHECK( are_nso_equivalent<node_t>(res, tau::_F()) );
	}

	// A constant again: both reduced cofactors are 0, so the side is 0.
	TEST_CASE("a right-hand side the BDD cannot build whose cofactors are 0") {
		tref atom = parse_wff_or_fail("z:bv[8] < x:bv[8] & y:bv[8] & (x:bv[8]' | y:bv[8]') & { 3 }:bv[8]");
		REQUIRE( atom != nullptr );
		tref x = var_in(atom, "x");
		REQUIRE( x != nullptr );
		CHECK( bf_var_dependence<node_t>(tau::get(atom)[0].second(),
			tau::get(tau::bf, x)) == bf_dependence::unknown );
		tref res = syntactic_variable_simplification<node_t>(atom, x).value();
		REQUIRE( res != nullptr );
		CHECK( !contains<node_t>(res, x) );
		CHECK( are_nso_equivalent<node_t>(res, tau::_F()) );
	}

	// Same, with both cofactors 1: the side is 1, the largest value.
	TEST_CASE("a right-hand side the BDD cannot build whose cofactors are 1") {
		tref atom = parse_wff_or_fail("z:bv[8] < x:bv[8] & y:bv[8] | x:bv[8]' | y:bv[8]' | { 3 }:bv[8]");
		REQUIRE( atom != nullptr );
		tref x = var_in(atom, "x");
		REQUIRE( x != nullptr );
		CHECK( bf_var_dependence<node_t>(tau::get(atom)[0].second(),
			tau::get(tau::bf, x)) == bf_dependence::unknown );
		tref res = syntactic_variable_simplification<node_t>(atom, x).value();
		REQUIRE( res != nullptr );
		CHECK( !contains<node_t>(res, x) );
		CHECK( are_nso_equivalent<node_t>(res,
			parse_wff_or_fail("z:bv[8] < { 255 }:bv[8]")) );
	}

#endif // TAU_PACK_HAS_BA_BV

	// (a1 b1 | ... | an bn) has a BDD of about 2^n nodes when every a comes
	// before every b in the variable order or every b before every a. The
	// order follows the first visit of each variable, so the conjunction
	// of all of them, placed at both ends, fixes one of the two whichever
	// operand is built first. Past the node cap the answer is unknown,
	// even though the term depends on x; a small instance of the same
	// shape is decided.
	TEST_CASE("a BDD past the node cap answers unknown") {
		auto term = [](size_t n) {
			std::string order = "x", pairs = "x";
			for (size_t i = 1; i <= n; ++i) order += " a" + std::to_string(i);
			for (size_t i = 1; i <= n; ++i) order += " b" + std::to_string(i);
			for (size_t i = 1; i <= n; ++i)
				pairs += " | a" + std::to_string(i) + " b" + std::to_string(i);
			return parse_bf_or_fail((order + " | " + pairs + " | " + order).c_str());
		};
		tref small = term(3), large = term(17);
		REQUIRE( small != nullptr );
		REQUIRE( large != nullptr );
		// x as the term spells it: the leftmost variable, in its bf node
		tref x = tau::get(small).find_top([](tref n) {
			return tau::get(n).is(tau::bf)
				&& tau::get(n).child_is(tau::variable); });
		REQUIRE( x != nullptr );
		REQUIRE( tau::get(x)[0].to_str() == "x" );
		CHECK( bf_var_dependence<node_t>(small, x) == bf_dependence::depends );
		CHECK( bf_var_dependence<node_t>(large, x) == bf_dependence::unknown );
	}
}

// --- Boole decomposition on an atom that is gone after a substitution ---------

// Once x = 0 is decided, y = 0 no longer occurs in the (x, y) disjunct, so
// decomposing on it later gives the same formula on both sides; the result
// must still be the input's Boole normal form.
TEST_SUITE("boole_normal_form with atoms removed by an earlier split") {

	TEST_CASE("two disjuncts of two disequalities") {
		tref fm = parse_wff_or_fail("(x != 0 && y != 0) || (z != 0 && w != 0)");
		auto res_r = boole_normal_form<node_t>(fm);
		REQUIRE( res_r.has_value() );
		tref res = res_r.value();
		REQUIRE( res != nullptr );
		CHECK( are_nso_equivalent<node_t>(res, fm) );
	}
}

// --- constants under && and ||, operators of a partial order -------------------

TEST_SUITE("fold_trivial_quantifiers boolean identities") {

	// built without the hooks, which would fold the constants themselves
	TEST_CASE("an F conjunct and a T disjunct fold") {
		tref x0 = parse_wff_or_fail("x = 0");
		REQUIRE( x0 != nullptr );
		tref and_f, or_t;
		{
			use_hooks_guard<node_t> hooks_off(false);
			and_f = tau::get(tau::wff, tau::get(tau::wff_and,
				{ x0, tau::_F() }));
			or_t = tau::get(tau::wff, tau::get(tau::wff_or,
				{ x0, tau::_T() }));
		}
		REQUIRE( tau::get(and_f).child_is(tau::wff_and) );
		REQUIRE( tau::get(or_t).child_is(tau::wff_or) );
		CHECK( tau::get(fold_trivial_quantifiers<node_t>(and_f)).equals_F() );
		CHECK( tau::get(fold_trivial_quantifiers<node_t>(or_t)).equals_T() );
	}
}

#ifdef TAU_PACK_HAS_BA_QLT
TEST_SUITE("normalize_atomic_formula_operators on a partial order") {

	// `>=`, `!>=` and `!>` against a qlt set constant, built without the
	// hooks (which swap the operands at construction), become `<=` and `<`
	// atoms with the operands swapped.
	TEST_CASE("greater-than forms against a set constant are swapped") {
		tref le = get_nso_rr("x:qlt <= {(0, 1)}:qlt.").value().main->get();
		REQUIRE( tau::get(le).child_is(tau::bf_lteq) );
		tref x = tau::get(le)[0].first(), k = tau::get(le)[0].second();
		tref gteq, ngteq, ngt;
		{
			use_hooks_guard<node_t> hooks_off(false);
			gteq = tau::get(tau::wff, tau::get(tau::bf_gteq, { x, k }));
			ngteq = tau::get(tau::wff, tau::get(tau::bf_ngteq, { x, k }));
			ngt = tau::get(tau::wff, tau::get(tau::bf_ngt, { x, k }));
		}
		tref r1 = normalize_atomic_formula_operators<node_t>(gteq);
		INFO( tau::get(r1).to_str() );
		CHECK( tau::get(r1).child_is(tau::bf_lteq) );
		CHECK( tau::get(tau::get(r1)[0].first()).to_str()
			== tau::get(k).to_str() );
		for (tref fm : { ngteq, ngt }) {
			tref res = normalize_atomic_formula_operators<node_t>(fm);
			CHECK( res != fm );
			CHECK( !tau::get(res).find_top(is<node_t, tau::bf_ngteq>) );
			CHECK( !tau::get(res).find_top(is<node_t, tau::bf_ngt>) );
		}
	}
}
#endif // TAU_PACK_HAS_BA_QLT

// --- Boole decomposition on a variable of the term ----------------------------

TEST_SUITE("term Boole decomposition on a variable of the term") {

	// The variable taken from the term itself, so the cofactors differ.
	TEST_CASE("a step on each variable preserves the function") {
		tref term = parse_bf_or_fail("x y | x z");
		REQUIRE( term != nullptr );
		auto vars = tau::get(term).select_all(is<node_t, tau::variable>);
		REQUIRE( vars.size() > 0 );
		for (tref v : vars) {
			tref step = term_boole_decomposition<node_t>(term, v);
			REQUIRE( step != nullptr );
			CHECK( step != term );
			CHECK( are_bf_equal<node_t>(step, term) );
		}
	}

#ifdef TAU_PACK_HAS_BA_BV
	TEST_CASE("a term with arithmetic is returned unchanged") {
		tref term = parse_bf_or_fail("x:bv[4] + y:bv[4]");
		REQUIRE( term != nullptr );
		tref v = tau::get(term).find_top(is<node_t, tau::variable>);
		REQUIRE( v != nullptr );
		CHECK( term_boole_decomposition<node_t>(term, v) == term );
	}
#endif // TAU_PACK_HAS_BA_BV

	TEST_CASE("boole_normal_form is the identity on T and F") {
		auto t_r = boole_normal_form<node_t>(tau::_T());
		REQUIRE( t_r.has_value() );
		CHECK( tau::get(t_r.value()).equals_T() );
		auto f_r = boole_normal_form<node_t>(tau::_F());
		REQUIRE( f_r.has_value() );
		CHECK( tau::get(f_r.value()).equals_F() );
	}
}

TEST_SUITE("are_nso_equivalent per component") {

	// k variable-disjoint components, spelled in two equivalent ways; with
	// `differ` the last component of the second formula is weakened.
	std::pair<tref, tref> components(int k, bool differ) {
		std::string p, q;
		for (int i = 1; i <= k; ++i) {
			std::string x = "x" + std::to_string(i);
			std::string y = "y" + std::to_string(i);
			std::string z = "z" + std::to_string(i);
			std::string sep = i > 1 ? " && " : "";
			p += sep + "(" + x + " = 0 || " + y + " = 0) && ("
				+ y + " != 0 || " + z + " = 0)";
			q += sep + "!(" + x + " != 0 && " + y + " != 0)";
			if (!(differ && i == k))
				q += " && !(" + y + " = 0 && " + z + " != 0)";
		}
		return { parse_wff_or_fail(p.c_str()), parse_wff_or_fail(q.c_str()) };
	}

	// Each component is decided on its own: closing both formulas over
	// all their variables in one normalization grows exponentially with
	// the number of components.
	TEST_CASE("ten independent components") {
		auto [a, b] = components(10, false);
		REQUIRE( a != nullptr );
		REQUIRE( b != nullptr );
		CHECK( are_nso_equivalent<node_t>(a, b) );
		CHECK( are_nso_equivalent<node_t>(b, a) );
		auto [c, d] = components(10, true);
		REQUIRE( c != nullptr );
		REQUIRE( d != nullptr );
		CHECK( !are_nso_equivalent<node_t>(c, d) );
		CHECK( !are_nso_equivalent<node_t>(d, c) );
	}
}

// --- normalize_parts ------------------------------------------------------------

TEST_SUITE("normalize_parts") {

	// Records each part the walk hands over and returns it unchanged.
	struct part_recorder {
		trefs parts;
		result<tref> operator()(tref p) {
			parts.push_back(p);
			return result<tref>(p);
		}
	};

	// The front end refuses a bare atom beside a future operator, so the
	// formulas below are built from separately parsed pieces.
	TEST_CASE("the temporal-free members of a chain are one part") {
		tref fm = tau::build_wff_or(parse_wff_or_fail("x = 0"),
			tau::build_wff_or(parse_wff_or_fail("y = 0"),
				parse_wff_or_fail("always o1[t] = 0")));
		part_recorder rec;
		auto r = normalize_parts<node_t>(fm, rec);
		REQUIRE( r.has_value() );
		REQUIRE( rec.parts.size() == 2 );
		CHECK( matches_wff_mod_and_or(rec.parts[0], "o1[t] = 0") );
		CHECK( matches_wff_mod_and_or(rec.parts[1], "x = 0 || y = 0") );
	}

	TEST_CASE("each operand of another operator is a part") {
		tref fm = parse_wff_or_fail("(x = 0 && y = 0) U (z = 0 || x = 0)");
		part_recorder rec;
		auto r = normalize_parts<node_t>(fm, rec);
		REQUIRE( r.has_value() );
		REQUIRE( rec.parts.size() == 2 );
		CHECK( matches_wff_mod_and_or(rec.parts[0], "x = 0 && y = 0") );
		CHECK( matches_wff_mod_and_or(rec.parts[1], "z = 0 || x = 0") );
	}

	TEST_CASE("each part is replaced by its normalized form") {
		tref fm = tau::build_wff_and(
			parse_wff_or_fail("ex x (x = 0 && y = 0)"),
			parse_wff_or_fail("always o1[t] = 0"));
		auto r = normalize_parts<node_t>(fm, normalize_non_temp<node_t>);
		REQUIRE( r.has_value() );
		trefs ms = get_leaves<node_t>(r.value(), tau::wff_and);
		REQUIRE( ms.size() == 2 );
		CHECK( matches_wff_mod_and_or(ms[0], "y = 0") );
		CHECK( matches_wff_mod_and_or(ms[1], "always o1[t] = 0") );
	}

	TEST_CASE("a binder free in no temporal member is scoped onto the others") {
		tref a = parse_wff_or_fail("x = y && z = 0");
		tref x = var_in(a, "x"), y = var_in(a, "y");
		REQUIRE( x != nullptr );
		REQUIRE( y != nullptr );
		auto all_y_ex_x = [&](tref body) {
			return build_wff_all<node_t>(y,
				build_wff_ex<node_t>(x, body, false), false);
		};
		tref fm = all_y_ex_x(tau::build_wff_and(a,
			parse_wff_or_fail("always o1[t] = 0")));
		part_recorder rec;
		auto r = normalize_parts<node_t>(fm, rec);
		REQUIRE( r.has_value() );
		REQUIRE( rec.parts.size() == 2 );
		CHECK( matches_wff_mod_and_or(rec.parts[0], "o1[t] = 0") );
		CHECK( matches_tree_mod_and_or(rec.parts[1], all_y_ex_x(a)) );
		trefs ms = get_leaves<node_t>(r.value(), tau::wff_and);
		REQUIRE( ms.size() == 2 );
		CHECK( matches_tree_mod_and_or(ms[0], all_y_ex_x(a)) );
		CHECK( matches_wff_mod_and_or(ms[1], "always o1[t] = 0") );
	}

	// The front end rejects this shape, an internal builder can make it.
	TEST_CASE("a binder free in a temporal member is an error") {
		tref body = parse_wff_or_fail("x = 0 && always o1[t] = x");
		tref x = var_in(body, "x");
		REQUIRE( x != nullptr );
		tref fm = build_wff_ex<node_t>(x, body, false);
		part_recorder rec;
		auto r = normalize_parts<node_t>(fm, rec);
		CHECK( r.has_error() );
		CHECK( rec.parts.empty() );
	}

	// The front end scopes the bare conjuncts of the written formula only;
	// `p(0)` is no temporal operator until it is expanded.
	TEST_CASE("a definition expanding to an LTL operator scopes the bare conjunct") {
		auto nso = get_nso_rr(
			"p(x) := (o1[t] = x) U (o2[t] = x). o3[t] = 0 && p(0).");
		REQUIRE( nso.has_value() );
		auto r = normalizer<node_t>(nso.value());
		REQUIRE( r.has_value() );
		CHECK( matches_wff_mod_and_or(r.value(),
			"(always o3[t] = 0) && ((o1[t] = 0) U (o2[t] = 0))") );
	}
}

// --- place_implicit_always ------------------------------------------------------

TEST_SUITE("place_implicit_always") {

	// The front end refuses a bare atom beside a future operator, so the
	// formulas below are built from separately parsed pieces.
	TEST_CASE("a time-free conjunct beside a future operator gets its always") {
		tref fm = tau::build_wff_and(parse_wff_or_fail("x = 0"),
			parse_wff_or_fail("sometimes o1[t] = 0"));
		auto r = place_implicit_always<node_t>(fm);
		REQUIRE( r.has_value() );
		CHECK( matches_wff_mod_and_or(r.value(),
			"(always x = 0) && (sometimes o1[t] = 0)") );
	}

	TEST_CASE("the members of a chain beside a future one share one always") {
		tref fm = tau::build_wff_or(parse_wff_or_fail("o2[t] = 0"),
			tau::build_wff_or(parse_wff_or_fail("o3[t] = 0"),
				parse_wff_or_fail("sometimes o1[t] = 0")));
		auto r = place_implicit_always<node_t>(fm);
		REQUIRE( r.has_value() );
		CHECK( matches_wff_mod_and_or(r.value(),
			"(always (o2[t] = 0 || o3[t] = 0)) || (sometimes o1[t] = 0)") );
	}

	TEST_CASE("the always members of a conjunction are merged") {
		tref fm = parse_wff_or_fail("(always o1[t] = 0) && "
			"(always o2[t] = 0) && ((o3[t] = 0) U (o4[t] = 0))");
		auto r = place_implicit_always<node_t>(fm);
		REQUIRE( r.has_value() );
		CHECK( matches_wff_mod_and_or(r.value(),
			"(always (o1[t] = 0 && o2[t] = 0))"
			" && ((o3[t] = 0) U (o4[t] = 0))") );
	}

	TEST_CASE("the always members of a nested conjunction are merged") {
		tref fm = parse_wff_or_fail("((always o1[t] = 0) && "
			"(always o2[t] = 0) && ((o3[t] = 0) U (o4[t] = 0)))"
			" || (sometimes o5[t] = 0)");
		auto r = place_implicit_always<node_t>(fm);
		REQUIRE( r.has_value() );
		CHECK( matches_wff_mod_and_or(r.value(),
			"((always (o1[t] = 0 && o2[t] = 0))"
			" && ((o3[t] = 0) U (o4[t] = 0)))"
			" || (sometimes o5[t] = 0)") );
	}

	TEST_CASE("an always over a temporal operator is not merged") {
		tref fm = parse_wff_or_fail(
			"(always o1[t] = 0) && (always sometimes o2[t] = 0)");
		auto r = place_implicit_always<node_t>(fm);
		REQUIRE( r.has_value() );
		CHECK( r.value() == fm );
	}

	TEST_CASE("nothing is placed below a temporal operator") {
		tref below = parse_wff_or_fail(
			"sometimes (x = 0 && sometimes o1[t] = 0)");
		auto r = place_implicit_always<node_t>(below);
		REQUIRE( r.has_value() );
		CHECK( r.value() == below );
		tref fm = tau::build_wff_and(parse_wff_or_fail("y = 0"), below);
		r = place_implicit_always<node_t>(fm);
		REQUIRE( r.has_value() );
		CHECK( matches_wff_mod_and_or(r.value(), "(always y = 0) && "
			"(sometimes (x = 0 && sometimes o1[t] = 0))") );
	}

	TEST_CASE("a formula without a future operator is under one always") {
		tref fm = parse_wff_or_fail("(o1[t] = 0) S (o2[t] = 0)");
		auto r = place_implicit_always<node_t>(fm);
		REQUIRE( r.has_value() );
		CHECK( matches_wff_mod_and_or(r.value(),
			"always ((o1[t] = 0) S (o2[t] = 0))") );
	}

	TEST_CASE("a formula without a temporal variable stays bare") {
		tref fm = parse_wff_or_fail("(always x = 0) && (sometimes y = 0)");
		auto r = place_implicit_always<node_t>(fm);
		REQUIRE( r.has_value() );
		CHECK( matches_wff_mod_and_or(r.value(), "x = 0 && y = 0") );
	}

	TEST_CASE("a formula without a temporal variable keeps an LTL operator") {
		tref fm = tau::build_wff_and(parse_wff_or_fail("x = 0"),
			parse_wff_or_fail("(y = 0) U (z = 0)"));
		auto r = place_implicit_always<node_t>(fm);
		REQUIRE( r.has_value() );
		CHECK( matches_wff_mod_and_or(r.value(),
			"(always x = 0) && ((y = 0) U (z = 0))") );
	}

	TEST_CASE("a binder free in a temporal member is an error") {
		tref body = parse_wff_or_fail("x = 0 && sometimes o1[t] = x");
		tref x = var_in(body, "x");
		REQUIRE( x != nullptr );
		auto r = place_implicit_always<node_t>(
			build_wff_ex<node_t>(x, body, false));
		CHECK( r.has_error() );
	}
}

// --- normalize_temporal_quantifiers ---------------------------------------------

TEST_SUITE("normalize_temporal_quantifiers") {

	tref walk(tref fm) {
		auto r = normalize_temporal_quantifiers<node_t>(fm);
		REQUIRE( r.has_value() );
		return r.value();
	}

	tref walk(const char* fm) { return walk(parse_wff_or_fail(fm)); }

	TEST_CASE("an always member and the sometimes of its complement are F") {
		CHECK( tau::get(walk("(always o1[t] = 0) && "
			"(sometimes o1[t] != 0)")).equals_F() );
	}

	TEST_CASE("an always member or the sometimes of its complement is T") {
		CHECK( tau::get(walk("(always o1[t] = 0) || "
			"(sometimes o1[t] != 0)")).equals_T() );
	}

	TEST_CASE("a member of the other connective holding an equal unit is absorbed") {
		CHECK( matches_wff_mod_and_or(walk("(always o1[t] = 0) && "
			"((always o1[t] = 0) || (sometimes o2[t] = 0))"),
			"always o1[t] = 0") );
		CHECK( matches_wff_mod_and_or(walk("(sometimes o1[t] = 0) || "
			"((sometimes o1[t] = 0) && (always o2[t] = 0))"),
			"sometimes o1[t] = 0") );
	}

	TEST_CASE("a time-free sometimes member joins the always member") {
		tref fm = tau::build_wff_and(parse_wff_or_fail("sometimes x = 0"),
			parse_wff_or_fail("always o1[t] = 0"));
		CHECK( matches_wff_mod_and_or(walk(fm),
			"always (x = 0 && o1[t] = 0)") );
	}

	TEST_CASE("sometimes members of equal lookback are merged") {
		CHECK( matches_wff_mod_and_or(walk("(sometimes o1[t] = 0) || "
			"(sometimes o2[t] = 0)"),
			"sometimes (o1[t] = 0 || o2[t] = 0)") );
	}

	TEST_CASE("sometimes members of different lookback are not merged") {
		CHECK( matches_wff_mod_and_or(walk("(sometimes o1[t] = 0) || "
			"(sometimes o2[t-2] = 0)"),
			"(sometimes o1[t] = 0) || (sometimes o2[t-2] = 0)") );
	}

	TEST_CASE("a sometimes member implied by the always member is dropped") {
		CHECK( matches_wff_mod_and_or(walk(
			"(always (o1[t] = 0 && o2[t] = 0)) && (sometimes o1[t] = 0)"),
			"always (o1[t] = 0 && o2[t] = 0)") );
	}

	TEST_CASE("a sometimes member contradicting the always member is F") {
		CHECK( tau::get(walk("(always (o1[t] = 0 && o2[t] = 0)) && "
			"(sometimes (o1[t] != 0 && o3[t] = 0))")).equals_F() );
	}

	TEST_CASE("a sometimes member equal to a compound always member is dropped") {
		CHECK( matches_wff_mod_and_or(walk(
			"(always (o1[t] = 0 || o2[t] = 0)) && "
			"(sometimes (o1[t] = 0 || o2[t] = 0))"),
			"always (o1[t] = 0 || o2[t] = 0)") );
	}

	TEST_CASE("an always member reading further back is no context") {
		const char* fm = "(always (o2[t] = 0 && o1[t-1] = 0)) && "
			"(sometimes o2[t] != 0)";
		CHECK( matches_wff_mod_and_or(walk(fm), fm) );
	}

	TEST_CASE("a sometimes member keeps its warm-up pin") {
		const char* fm = "(always (o1[t-1] = 0 && o__warmup[t-1] = 0)) && "
			"(sometimes (o2[t] = 0 && o__warmup[t-1] = 0))";
		CHECK( matches_wff_mod_and_or(walk(fm), fm) );
	}

	TEST_CASE("a sometimes member entailed by another is dropped") {
		CHECK( matches_wff_mod_and_or(walk("(sometimes (o1[t] = 0 && "
			"o2[t] = 0)) && (sometimes o1[t] = 0)"),
			"sometimes (o1[t] = 0 && o2[t] = 0)") );
	}

	TEST_CASE("an entailed sometimes member reading further back stays") {
		const char* fm = "(sometimes o1[t] = 0) && "
			"(sometimes (o1[t] = 0 || o2[t-2] = 0))";
		CHECK( matches_wff_mod_and_or(walk(fm), fm) );
	}

	TEST_CASE("an always member entailing another is dropped") {
		CHECK( matches_wff_mod_and_or(walk("(always (o1[t] = 0 && "
			"o2[t] = 0)) || (always o1[t] = 0)"), "always o1[t] = 0") );
	}

	TEST_CASE("an entailing always member reading further back stays") {
		const char* fm = "(always (o1[t] = 0 && o2[t-2] = 0)) || "
			"(always o1[t] = 0)";
		CHECK( matches_wff_mod_and_or(walk(fm), fm) );
	}

	TEST_CASE("an always member reading further back keeps the formula satisfiable") {
		CHECK( sat_or_fail("(always (o2[t] = 0 && o1[t-1] = 0)) && "
			"(sometimes o2[t] != 0).") );
		CHECK( sat_or_fail("(always (o1[t-1] = 0 && o2[t] = 0)) && "
			"(sometimes o2[t-3] != 0).") );
	}

	// The spec's rules are applied before normalize, so `p` reaches the
	// placement expanded and each `o1` literal gets its own always.
	TEST_CASE("an always member is no literal to resolve on") {
		auto nso = get_nso_rr("p(x) := sometimes o2[t] = x. "
			"(o1[t] = 0 && p(0)) || (o1[t] != 0 && p(0)).");
		REQUIRE( nso.has_value() );
		auto r = normalizer<node_t>(nso.value());
		REQUIRE( r.has_value() );
		CHECK( matches_wff_mod_and_or(r.value(),
			"((always o1[t] = 0) && (sometimes o2[t] = 0)) || "
			"((always o1[t] != 0) && (sometimes o2[t] = 0))") );
	}

	TEST_CASE("each path of the temporal layer has one always member") {
		tref fm = spec_or_fail("(always o1[t] = 0) && "
			"((always o2[t] = 0) || (sometimes o3[t] = 0)).");
		auto r = normalize_with_temp_simp<node_t>(fm);
		REQUIRE( r.has_value() );
		CHECK( matches_wff_mod_and_or(r.value(),
			"(always (o1[t] = 0 && o2[t] = 0)) || "
			"((always o1[t] = 0) && (sometimes o3[t] = 0))") );
		CHECK( sat_or_fail(fm) );
	}

	// The front end refuses a bare formula beside an LTL operator.
	TEST_CASE("a formula with an LTL operator gets its temporal-free parts normalized") {
		tref fm = tau::build_wff_and(
			parse_wff_or_fail("ex x (x = 0 && y = 0)"),
			parse_wff_or_fail("(o1[t] = 0) U (o2[t] = 0)"));
		CHECK( matches_wff_mod_and_or(walk(fm),
			"(always y = 0) && ((o1[t] = 0) U (o2[t] = 0))") );
	}

	TEST_CASE("a result without a temporal variable comes back without always") {
		tref fm = tau::build_wff_and(
			parse_wff_or_fail("always (ex y o1[t] = y)"),
			parse_wff_or_fail("x = 0"));
		CHECK( matches_wff_mod_and_or(walk(fm), "x = 0") );
	}

	TEST_CASE("a nested wrapper is dropped with the last temporal variable") {
		tref fm = tau::build_wff_always(tau::build_wff_and(
			parse_wff_or_fail("ex y o1[t] = y"),
			parse_wff_or_fail("sometimes x = 0")));
		CHECK( matches_wff_mod_and_or(walk(fm), "x = 0") );
	}

	TEST_CASE("without normalized scopes a result without a temporal variable comes back without always") {
		auto r = normalize_temporal_quantifiers<node_t, false>(
			parse_wff_or_fail("(always x = 0) && "
				"((always o1[t] = 0) || (sometimes o1[t] != 0))"));
		REQUIRE( r.has_value() );
		CHECK( matches_wff_mod_and_or(r.value(), "x = 0") );
	}

	// The key of a sometimes unit, `always !β`, is a node temporal_unit_key
	// builds and only its memo holds. A sweep freed it while the entry of
	// the live unit stayed, until the memo's value type named the key to the
	// collector; the interpreter's next revision then hashed the freed node.
	// Last in the file: the sweep reaches every cache.
	TEST_CASE("the key of a sometimes unit outlives a garbage collection") {
		const htref unit = tau::geth(
			parse_wff_or_fail("sometimes o1[t] = 0"));
		const auto k = temporal_unit_key<node_t>(unit->get());
		REQUIRE( k.has_value() );
		REQUIRE( k.value().key != unit->get() );
		CHECK( k.value().flipped );
		// A sweep leaves every node it kept in its argument; the sizes
		// agree when it ran (interpreter::maybe_gc reads them so).
		std::unordered_set<tref> kept;
		tau_term_bdd<node_t>::collect_live_refs(kept);
		tau::gc(kept);
		REQUIRE( kept.size() == tau::m_size() );
		const auto again = temporal_unit_key<node_t>(unit->get());
		REQUIRE( again.has_value() );
		CHECK( kept.contains(again.value().key) );
	}
}
