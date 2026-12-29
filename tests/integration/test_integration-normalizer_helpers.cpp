// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Coverage for the normalization/normalizer helpers that the 2026-07-30 review
// found to have no direct test at all (report sections 4.1/4.2):
// denorm_equation, syntactic_variable_simplification,
// syntactic_atomic_formula_simplification, term_boole_decomposition (both
// overloads), boole_decompose_equation_terms, is_non_temp_nso_unsat, is_valid,
// calculate_fixed_point, plus the fold_trivial_quantifiers and
// push_negation_one_in branches added while fixing NZ-9 and NF-13.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "normal_forms.h"
#include "normalizer.h"
#include "satisfiability.h"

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
		CHECK( are_nso_equivalent<node_t>(res, atom).value() );
	}

	// The pass must be meaning-preserving for a variable that does occur.
	TEST_CASE("variable present in the atom: result stays equivalent") {
		tref atom = parse_wff_or_fail("x y = 0");
		tref x = tau::build_variable("x", 0);
		tref res = syntactic_variable_simplification<node_t>(atom, x).value();
		CHECK( res != nullptr );
		CHECK( are_nso_equivalent<node_t>(res, atom).value() );
	}

	TEST_CASE("atomic formula simplification keeps meaning") {
		for (const char* s : { "x y = 0", "x y != 0", "x = y",
					"x y | x z = 0" }) {
			tref atom = parse_wff_or_fail(s);
			tref res = syntactic_atomic_formula_simplification<node_t>(
				atom).value();
			CAPTURE(s);
			CHECK( res != nullptr );
			CHECK( are_nso_equivalent<node_t>(res, atom).value() );
		}
	}

	// A contradictory atom must collapse; a tautological one likewise.
	TEST_CASE("atomic formula simplification detects a tautology") {
		tref atom = parse_wff_or_fail("x x' = 0");
		tref res = syntactic_atomic_formula_simplification<node_t>(atom).value();
		CHECK( tau::get(res).equals_T() );
	}
}

// --- term_boole_decomposition / boole_decompose_equation_terms ---------------

// The sides of every equation of @p fm Boole-decomposed, between two syntactic
// simplifications, as boole_normal_form begins.
static result<tref> with_decomposed_terms(tref fm) {
	return syntactic_formula_simplification<node_t>(fm)
		.and_then([](tref f) {
			return boole_decompose_equation_terms<node_t>(f); })
		.and_then([](tref f) {
			return syntactic_formula_simplification<node_t>(f); });
}

TEST_SUITE("term Boole decomposition") {

	// xy|xy' = x.
	TEST_CASE("the terms of xy|xy' = 0 decompose to x = 0") {
		tref fm = parse_wff_or_fail("xy|xy' = 0");
		auto res_r = with_decomposed_terms(fm);
		REQUIRE( res_r.has_value() );
		CHECK( str(res_r.value()) == "x = 0" );
	}

	TEST_CASE("T and F have no terms to decompose") {
		auto t_r = with_decomposed_terms(tau::_T());
		REQUIRE( t_r.has_value() );
		CHECK( tau::get(t_r.value()).equals_T() );
		auto f_r = with_decomposed_terms(tau::_F());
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
		CHECK( are_bf_equal<node_t>(step, term).value() );
	}

	TEST_CASE("full decomposition preserves the function") {
		for (const char* s : { "x y | x z", "x y' | x' y", "x", "x y z" }) {
			tref term = parse_bf_or_fail(s);
			auto bd_r = term_boole_decomposition<node_t>(term);
			CAPTURE(s);
			REQUIRE( bd_r.has_value() );
			tref bd = bd_r.value();
			CHECK( bd != nullptr );
			CHECK( are_bf_equal<node_t>(bd, term).value() );
		}
	}
}

// --- commute_quantifiers_over_time --------------------------------------------

TEST_SUITE("a value that every step names") {

	bool stays(const std::string& fm) {
		tref q = commute_quantifiers_over_time<node_t>(
			parse_wff_or_fail(fm), true);
		REQUIRE( q != nullptr );
		return tau::get(q).find_top(is_quantifier<node_t>) != nullptr;
	}

	// `ex x always B` is no quantifier any more where an equation of B says what x
	// is at a step, beside other terms too.
	TEST_CASE("an equation names it on either side of a sum") {
		for (const std::string t : { "bv[6]", "int[6]" })
			for (const std::string eq : { "x = o2 - o1", "o1 + x = o2",
				"x + o1 = o2", "o2 = o1 + x", "x - o1 = o2", "o1 - x = o2",
				"(o1 + (x - i1)) = o2" })
		{
			std::string fm = "ex x:" + t + " always (" + eq
				+ " && o3 != x + {1}:" + t + ")";
			for (const std::string s : { "o1", "o2", "o3", "i1" })
				for (size_t at = 0; (at = fm.find(s, at)) != fm.npos; )
					fm.replace(at, 2, s + "[t]:" + t), at += 5 + t.size();
			CAPTURE(fm);
			CHECK( !stays(fm) );
		}
		CHECK( !stays("ex x:sbf always (o1[t]:sbf ^ x = o2[t]:sbf "
			"&& o3[t]:sbf != x)") );
	}

	// A rounded sum does not say what was added.
	TEST_CASE("a rounded sum names nothing") {
		CHECK( stays("ex x:f16 always (o1[t]:f16 + x = o2[t]:f16 "
			"&& o3[t]:f16 != x)") );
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
			CHECK( are_nso_equivalent<node_t>(res, fm).value() );
		}
	}

	// An atom `$c = 0` or `$c != 0` over a capture of the type, built
	// without the hooks, which would fold `$c = 0 && $c != 0` themselves.
	static tref capture_atom(const char* name, size_t type, bool eq) {
		use_hooks_guard<node_t> hooks_off(false);
		tref c = tau::get_typed(tau::bf, tau::get(tau::capture, name), type);
		return eq ? tau::build_bf_eq_0(c) : tau::build_bf_neq_0(c);
	}

	static tref conjunction(tref a, tref b) {
		use_hooks_guard<node_t> hooks_off(false);
		return tau::build_wff_and(a, b);
	}

	TEST_CASE("the capture shortcut decides a conjunction of capture atoms") {
		const size_t type = tau_type_id<node_t>();
		CHECK( lean_capture_conjunction_sat<node_t>(conjunction(
			capture_atom("c", type, true), capture_atom("d", type, false)))
			== std::optional<bool>(true) );
		CHECK( lean_capture_conjunction_sat<node_t>(conjunction(
			capture_atom("c", type, true), capture_atom("c", type, false)))
			== std::optional<bool>(false) );
	}

	// lean-decide-crosscheck normalizes as well, and fails on a
	// disagreement. The closure binds each capture as a variable.
	TEST_CASE("the normalization agrees with the capture shortcut") {
		const size_t type = tau_type_id<node_t>();
		const bool saved = lean_decide_crosscheck_param;
		lean_decide_crosscheck_param = true;
		auto sat = is_non_temp_nso_satisfiable<node_t>(conjunction(
			capture_atom("c", type, true), capture_atom("d", type, false)));
		auto unsat = is_non_temp_nso_satisfiable<node_t>(conjunction(
			capture_atom("c", type, true), capture_atom("c", type, false)));
		lean_decide_crosscheck_param = saved;
		REQUIRE( sat.has_value() );
		CHECK( sat.value() );
		REQUIRE( unsat.has_value() );
		CHECK( !unsat.value() );
	}

	TEST_CASE("is_non_temp_nso_unsat closes over the captures") {
		const size_t type = tau_type_id<node_t>();
		auto unsat = is_non_temp_nso_unsat<node_t>(conjunction(
			capture_atom("c", type, true), capture_atom("c", type, false)));
		auto sat = is_non_temp_nso_unsat<node_t>(conjunction(
			capture_atom("c", type, true), capture_atom("d", type, false)));
		REQUIRE( unsat.has_value() );
		CHECK( unsat.value() );
		REQUIRE( sat.has_value() );
		CHECK( !sat.value() );
	}

#ifdef TAU_PACK_HAS_BA_QLT
	// The rule of the shortcut holds in a Boolean algebra; a variable of a
	// non-ABA omega-categorical type is a point, which its algebra decides.
	TEST_CASE("the capture shortcut leaves a type of points to its algebra") {
		const size_t qlt = find_ba_type<node_t>(
			spec_or_fail("x:qlt < {1}:qlt."));
		CHECK( !lean_capture_conjunction_sat<node_t>(
			capture_atom("c", qlt, true)).has_value() );
	}
#endif // TAU_PACK_HAS_BA_QLT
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

	// Where atoms are not fused, one `!` of three stays in front of its atom.
	TEST_CASE("three negations of an atom leave one") {
		tref atom = parse_wff_or_fail("x = 0");
		use_hooks_guard<node_t> hooks_off(false);
		auto negated = [](tref f) {
			return tau::get(tau::wff, tau::get(tau::wff_neg, f)); };
		tref once = negated(atom);
		tref res = push_negation_one_in<node_t, true, false>(
			negated(negated(once)));
		CHECK( tau::get(res) == tau::get(once) );
	}

	TEST_CASE("single negation of an atom is left alone (control)") {
		tref neg = parse_wff_or_fail("!(x = 0)");
		CHECK( push_negation_one_in<node_t>(neg) != nullptr );
	}
}

// --- is_valid / calculate_fixed_point -----------------------------------------
// Both are recurrence-relation gates.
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

	TEST_CASE("calculate_fixed_point rejects initial conditions only") {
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
			CHECK( are_nso_equivalent<node_t>(first, atom).value() );
		}
	}

	// Two different variables must not collide on one entry.
	TEST_CASE("the variable is part of the key") {
		tref atom = parse_wff_or_fail("x y = 0");
		tref rx = syntactic_variable_simplification<node_t>(
			atom, tau::build_variable("x", 0)).value();
		tref ry = syntactic_variable_simplification<node_t>(
			atom, tau::build_variable("y", 0)).value();
		CHECK( are_nso_equivalent<node_t>(rx, atom).value() );
		CHECK( are_nso_equivalent<node_t>(ry, atom).value() );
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
		auto res_r = with_decomposed_terms(fm);
		REQUIRE( res_r.has_value() );
		REQUIRE( res_r.value() != nullptr );
	}

	TEST_CASE("two function symbols in one term") {
		tref fm = parse_wff_or_fail("g(y) h(z) = 0");
		auto res_r = with_decomposed_terms(fm);
		REQUIRE( res_r.has_value() );
		tref res = res_r.value();
		REQUIRE( res != nullptr );
		CHECK( are_nso_equivalent<node_t>(res, fm).value() );
	}
}

// --- bf_var_dependence and the outcomes it settles ----------------------------

// syntactic_variable_simplification settles an atom's sides from a BDD of the
// side with the variable on top when it can (bf_var_dependence), and falls
// back to the reduced cofactors when the BDD answers unknown: for a term
// with a node that is no Boolean operation, atom or pooled constant, or for
// a BDD past its node cap. A pooled constant is one more BDD atom.
TEST_SUITE("syntactic_variable_simplification outcomes") {

#ifdef TAU_PACK_HAS_BA_BV
	// A constant is one more BDD atom, so the BDD decides a side holding
	// one. Here the left-hand side is 1 as a Boolean function of x, y and
	// { 3 }, without being the constant 1, and the equation says 1 = 0.
	TEST_CASE("a left-hand side with a constant that is 1") {
		tref atom = parse_wff_or_fail("x:bv[8] & y:bv[8] | x:bv[8]' | y:bv[8]' | { 3 }:bv[8] = { 0 }:bv[8]");
		REQUIRE( atom != nullptr );
		tref x = var_in(atom, "x");
		REQUIRE( x != nullptr );
		CHECK( bf_var_dependence<node_t>(tau::get(atom)[0].first(),
			tau::get(tau::bf, x)) == bf_dependence::one );
		tref res = syntactic_variable_simplification<node_t>(atom, x).value();
		REQUIRE( res != nullptr );
		CHECK( !contains<node_t>(res, x) );
		CHECK( are_nso_equivalent<node_t>(res, tau::_F()).value() );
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
		CHECK( are_nso_equivalent<node_t>(res, tau::_F()).value() );
	}

	// A constant again: the side is 0 whatever { 3 } is.
	TEST_CASE("a right-hand side with a constant that is 0") {
		tref atom = parse_wff_or_fail("z:bv[8] < x:bv[8] & y:bv[8] & (x:bv[8]' | y:bv[8]') & { 3 }:bv[8]");
		REQUIRE( atom != nullptr );
		tref x = var_in(atom, "x");
		REQUIRE( x != nullptr );
		CHECK( bf_var_dependence<node_t>(tau::get(atom)[0].second(),
			tau::get(tau::bf, x)) == bf_dependence::zero );
		tref res = syntactic_variable_simplification<node_t>(atom, x).value();
		REQUIRE( res != nullptr );
		CHECK( !contains<node_t>(res, x) );
		CHECK( are_nso_equivalent<node_t>(res, tau::_F()).value() );
	}

	// Same, with a side that is 1, the largest value.
	TEST_CASE("a right-hand side with a constant that is 1") {
		tref atom = parse_wff_or_fail("z:bv[8] < x:bv[8] & y:bv[8] | x:bv[8]' | y:bv[8]' | { 3 }:bv[8]");
		REQUIRE( atom != nullptr );
		tref x = var_in(atom, "x");
		REQUIRE( x != nullptr );
		CHECK( bf_var_dependence<node_t>(tau::get(atom)[0].second(),
			tau::get(tau::bf, x)) == bf_dependence::one );
		tref res = syntactic_variable_simplification<node_t>(atom, x).value();
		REQUIRE( res != nullptr );
		CHECK( !contains<node_t>(res, x) );
		CHECK( are_nso_equivalent<node_t>(res,
			parse_wff_or_fail("z:bv[8] < { 255 }:bv[8]")).value() );
	}

	// bf_var_dependence on sides with constants, one case per answer. The
	// sides are parsed without the hooks of the tree builder, which would
	// fold them: they fold the first to 0 = 0, so x is gone before
	// bf_var_dependence reads the side. A chain of one operator groups to
	// the right, so a complement and its operand at the end of a chain are
	// bracketed apart.
	TEST_CASE("bf_var_dependence with constants") {
		auto dep = [](const char* s, const char* v) {
			tref atom = parse_wff_or_fail(s, false);
			REQUIRE( atom != nullptr );
			tref x = var_in(atom, v);
			REQUIRE( x != nullptr );
			return bf_var_dependence<node_t>(tau::get(atom)[0].first(),
				tau::get(tau::bf, x));
		};
		// y { 3 } and its complement: equal constant trees are one atom
		CHECK( dep("x:bv[8] & y:bv[8] & { 3 }:bv[8] & (x:bv[8]' | (y:bv[8] & { 3 }:bv[8])') = { 0 }:bv[8]",
			"x") == bf_dependence::zero );
		CHECK( dep("(x:bv[8] | (y:bv[8] & { 3 }:bv[8])') | y:bv[8] & { 3 }:bv[8] = { 0 }:bv[8]",
			"x") == bf_dependence::one );
		CHECK( dep("x:bv[8] & { 3 }:bv[8] = { 0 }:bv[8]", "x")
			== bf_dependence::depends );
		CHECK( dep("x:bv[8] & y:bv[8] & { 3 }:bv[8] | x:bv[8]' & y:bv[8] & { 3 }:bv[8] = { 0 }:bv[8]",
			"x") == bf_dependence::independent );
		// y does not occur in the left-hand side at all
		CHECK( dep("x:bv[8] & { 3 }:bv[8] = y:bv[8]", "y")
			== bf_dependence::independent );
	}

	// Two different constants are two independent atoms although they are
	// related in bv[8]: { 3 } & { 4 } is 0 there. The BDD answers depends,
	// the side is left as it is, and the result stays equivalent: a missed
	// simplification, never a wrong one.
	TEST_CASE("related constants: depends only skips the simplification") {
		tref atom = parse_wff_or_fail(
			"x:bv[8] & { 3 }:bv[8] & y:bv[8] & { 4 }:bv[8] = { 0 }:bv[8]");
		REQUIRE( atom != nullptr );
		tref x = var_in(atom, "x");
		REQUIRE( x != nullptr );
		CHECK( bf_var_dependence<node_t>(tau::get(atom)[0].first(),
			tau::get(tau::bf, x)) == bf_dependence::depends );
		tref res = syntactic_variable_simplification<node_t>(atom, x).value();
		REQUIRE( res != nullptr );
		CHECK( are_nso_equivalent<node_t>(res, atom).value() );
		CHECK( are_nso_equivalent<node_t>(res, tau::_T()).value() );
	}

	// A side independent of x loses it, from one reduced cofactor.
	TEST_CASE("a side with a constant independent of the variable") {
		tref atom = parse_wff_or_fail("x:bv[8] & y:bv[8] & { 3 }:bv[8] | x:bv[8]' & y:bv[8] & { 3 }:bv[8] = { 0 }:bv[8]");
		REQUIRE( atom != nullptr );
		tref x = var_in(atom, "x");
		REQUIRE( x != nullptr );
		tref res = syntactic_variable_simplification<node_t>(atom, x).value();
		REQUIRE( res != nullptr );
		CHECK( !contains<node_t>(res, x) );
		CHECK( are_nso_equivalent<node_t>(res, atom).value() );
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

	// The cap holds inside one apply, not only between term nodes. A is the
	// or of the products a_i b_i and B the same over c_i d_i; each is about
	// 2^(m+1) nodes. The xor chains put the variables in the order a, c, b,
	// d (reversed or not, the same chain), so A & B pairs the 2^m residuals
	// of A after the a-block with those of B after the c-block: about 2^(2m)
	// nodes from a single apply. A builder that tested the cap only after
	// the apply returned would first build all of them. The small instance
	// of the shape stays below the cap and is decided.
	TEST_CASE("the node cap stops a single apply that explodes") {
		auto term = [](size_t m) {
			std::vector<std::string> order;
			for (const char* blk : { "a", "c", "b", "d" })
				for (size_t i = 1; i <= m; ++i)
					order.push_back(blk + std::to_string(i));
			std::string s1 = "x", s2 = "x", a, b;
			for (const auto& v : order) s1 += " ^ " + v;
			for (auto it = order.rbegin(); it != order.rend(); ++it)
				s2 += " ^ " + *it;
			for (size_t i = 1; i <= m; ++i) {
				std::string n = std::to_string(i);
				a += (i > 1 ? " | " : "") + std::string("(a") + n + " b" + n + ")";
				b += (i > 1 ? " | " : "") + std::string("(c") + n + " d" + n + ")";
			}
			return parse_bf_or_fail(("(" + s1 + ") | ((" + a + ") (" + b
				+ ")) | (" + s2 + ")").c_str());
		};
		const size_t saved = bf_dependence_max_nodes;
		bf_dependence_max_nodes = size_t{1} << 16;
		tref small = term(3), large = term(12);
		REQUIRE( small != nullptr );
		REQUIRE( large != nullptr );
		tref x = tau::get(small).find_top([](tref n) {
			return tau::get(n).is(tau::bf)
				&& tau::get(n).child_is(tau::variable); });
		REQUIRE( x != nullptr );
		REQUIRE( tau::get(x)[0].to_str() == "x" );
		CHECK( bf_var_dependence<node_t>(small, x) == bf_dependence::depends );
		CHECK( bf_var_dependence<node_t>(large, x) == bf_dependence::unknown );
		bf_dependence_max_nodes = saved;
	}

	// y P | y' P, with P the parity of x1 ... xn, is independent of y: the
	// side is cleared of y. P has 2^(n-1) BDD paths to 1 and its reduced
	// DNF as many clauses, so past bf_independent_reduce_max_paths the side
	// keeps P as it is, with its xor, instead of being reduced to that DNF
	// (exponential in n: n = 28 never finished). A small parity is reduced
	// as before, and its result stays equivalent.
	TEST_CASE("an independent side with many BDD paths is not reduced") {
		auto atom_of = [](size_t n) {
			std::string p = "x1";
			for (size_t i = 2; i <= n; ++i) p += " ^ x" + std::to_string(i);
			return parse_wff_or_fail(("(y & (" + p + ") | y' & (" + p
				+ ")) = 0").c_str());
		};
		auto has_xor = [](tref fm) {
			return tau::get(fm).find_top(is<node_t, tau::bf_xor>) != nullptr;
		};
		static_assert(bf_independent_reduce_max_paths < (size_t{1} << 11));
		tref large = atom_of(12), small = atom_of(3);
		REQUIRE( large != nullptr );
		REQUIRE( small != nullptr );
		tref yl = var_in(large, "y"), ys = var_in(small, "y");
		REQUIRE( yl != nullptr );
		REQUIRE( ys != nullptr );
		size_t paths = 0;
		REQUIRE( bf_var_dependence<node_t>(tau::get(large)[0].first(),
			tau::get(tau::bf, yl), paths) == bf_dependence::independent );
		CHECK( paths == (size_t{1} << 11) );
		REQUIRE( bf_var_dependence<node_t>(tau::get(small)[0].first(),
			tau::get(tau::bf, ys), paths) == bf_dependence::independent );
		CHECK( paths == 4 );
		tref res = syntactic_variable_simplification<node_t>(large, yl).value();
		REQUIRE( res != nullptr );
		CHECK( !contains<node_t>(res, yl) );
		CHECK( has_xor(res) );
		res = syntactic_variable_simplification<node_t>(small, ys).value();
		REQUIRE( res != nullptr );
		CHECK( !contains<node_t>(res, ys) );
		CHECK( !has_xor(res) );
		CHECK( are_nso_equivalent<node_t>(res, small).value() );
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
		CHECK( are_nso_equivalent<node_t>(res, fm).value() );
	}
}

// --- the order of the atoms Boole normal form decomposes on --------------------

TEST_SUITE("atom order of the Boole normal form") {

	static tref atom_of(const char* src) {
		tref fm = get_nso_rr(src).value().main->get();
		return tau::get(fm).find_top(is_atomic_bdd_var<node_t>);
	}

	// An atom with an initial condition comes before one without, the
	// lowest step first, at any step, not only at step 0.
	TEST_CASE("an initial condition after step 0 orders as an initial condition") {
		auto& cmp = atm_formula_order_for_simplification<node_t>;
		tref a2 = atom_of("o1[2] = 0.");
		tref a5 = atom_of("o1[5] = 0.");
		tref at1 = atom_of("always o1[t-1] = 0.");
		REQUIRE( a2 != nullptr );
		REQUIRE( a5 != nullptr );
		REQUIRE( at1 != nullptr );
		CHECK( cmp(a2, a5) );
		CHECK( !cmp(a5, a2) );
		CHECK( cmp(a5, at1) );
		CHECK( !cmp(at1, a5) );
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
TEST_SUITE("normalize_atomic_formula_operators on a dense order") {

	// qlt values are points, so the order is total: `x >= k` is the
	// negation of `x < k`, as for any total order.
	TEST_CASE("greater-than forms against a point are negations") {
		tref le = get_nso_rr("x:qlt <= {1/2}:qlt.").value().main->get();
		REQUIRE( tau::get(le).child_is(tau::bf_lteq) );
		tref x = tau::get(le)[0].first(), k = tau::get(le)[0].second();
		tref gteq;
		{
			use_hooks_guard<node_t> hooks_off(false);
			gteq = tau::get(tau::wff, tau::get(tau::bf_gteq, { x, k }));
		}
		tref r1 = normalize_atomic_formula_operators<node_t>(gteq);
		INFO( tau::get(r1).to_str() );
		CHECK( tau::get(r1).child_is(tau::wff_neg) );
		CHECK( tau::get(r1).find_top(is<node_t, tau::bf_lt>) != nullptr );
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
			CHECK( are_bf_equal<node_t>(step, term).value() );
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

	// The non-Boolean path simplifies orig to a Boolean term without
	// decomposing it; that result must not be cached as its own fixed point,
	// or an equal term given later would come back unreduced.
	TEST_CASE("a simplified arithmetic term does not shadow its own decomposition") {
		tref arith = parse_bf_or_fail("x1:bv[8] & y1:bv[8] | (x1:bv[8] + z1:bv[8] - z1:bv[8]) & y1:bv[8]'");
		REQUIRE( arith != nullptr );
		auto first = term_boole_decomposition<node_t>(arith);
		REQUIRE( first.has_value() );
		// the Boolean term that simplification leaves behind: this is the
		// term the buggy res -> res entry is keyed on
		tref left = first.value();
		REQUIRE( left != arith );
		REQUIRE( tau::get(left).find_top(is_non_boolean_term<node_t>) == nullptr );
		// its decomposition, computed the way term_boole_decomposition does
		// for a Boolean term (uncached)
		tref bd = push_negation_in<node_t, false>(left);
		auto vars = get_free_vars_appearance_order<node_t>(bd);
		REQUIRE( !vars.empty() );
		std::ranges::stable_sort(vars, variable_order_for_simplification<node_t>);
		auto expected = rec_term_boole_decomposition<node_t>(bd, vars, 0);
		REQUIRE( expected.has_value() );
		// precondition: simplification leaves something Boole decomposition
		// still reduces, otherwise the stale entry would be harmless
		REQUIRE( expected.value() != left );
		auto second = term_boole_decomposition<node_t>(left);
		REQUIRE( second.has_value() );
		CHECK( second.value() == expected.value() );
	}

	// Control: the same Boolean term on a cold cache is reduced.
	TEST_CASE("a Boolean bv term is decomposed on a cold cache") {
		tref plain = parse_bf_or_fail("x2:bv[8] & y2:bv[8] | x2:bv[8] & y2:bv[8]'");
		REQUIRE( plain != nullptr );
		auto res = term_boole_decomposition<node_t>(plain);
		REQUIRE( res.has_value() );
		const std::string s = str(res.value());
		CHECK( s.find('&') == std::string::npos );
		CHECK( s.find('|') == std::string::npos );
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

TEST_SUITE("temporal_layer_to_dnf") {

	TEST_CASE("sat stops before writing the remaining temporal products") {
		const scoped_value direct{ltl_fixpoint_route_param, false};
		const scoped_value safety{ltl_safety_route_param, "fixpoints"};
		const bool printing = logging::level() <= boost::log::trivial::debug;
		std::string s;
		for (int i = 500; i < (printing ? 504 : 528); i += 2) {
			if (!s.empty()) s += " && ";
			s += "((F (o" + std::to_string(i) + "[t]:sbf != 0)) || "
				"(F (o" + std::to_string(i + 1) + "[t]:sbf != 0)))";
		}
		const tref fm = spec_or_fail((s + ".").c_str());
		// All outputs can stay one. A complete join would need 16383
		// distinct disjunctions even without their operands.
		const size_t before = tau::m_size();
		auto r = is_tau_formula_sat<node_t>(fm);
		REQUIRE(r.has_value());
		CHECK(r.value());
		if (!printing) CHECK(tau::m_size() - before < 16383);
	}

	TEST_CASE("two simplified products give the reader one path when their join is unchanged") {
		const tref fm = spec_or_fail("(F (o11[t]:sbf = 0)) && "
			"((F (o11[t]:sbf & o12[t]:sbf = 0)) || "
			"(F (o11[t]:sbf & o13[t]:sbf = 0))).");
		// At a zero of o11 both meets are zero.
		trefs read;
		temporal_reader all_rows{ [](tref) { return true; }, [&](tref c) {
			read.push_back(c);
			return true;
		} };
		auto r = normalize_with_temp_simp<node_t>(fm, asked_for::verdict(), all_rows);
		REQUIRE(r.has_value());
		CHECK(r.value() == nullptr);
		REQUIRE(read.size() == 1);
		CHECK(tau::subtree_equals(read[0], spec_or_fail("F (o11[t]:sbf = 0).")));
	}

	TEST_CASE("implication and equivalence rename only the first refuting row") {
		const tref fm = spec_or_fail(
			"((F (i21[t]:sbf != 0)) || (F (i22[t]:sbf != 0))) && "
			"((F (o23[t]:sbf != 0)) || (F (o24[t]:sbf != 0))).");
		auto full = normalize_with_temp_simp<node_t>(fm);
		REQUIRE(full.has_value());
		tref renamed;
		{
			use_hooks_guard<node_t> off(false);
			renamed = inputs_as_outputs<node_t>(full.value());
		}
		auto paths = expression_paths<node_t>(renamed);
		const size_t first = log_unfolded_size<node_t>(*paths.begin(), SIZE_MAX / 2);
		// A trace with all streams one refutes both comparisons with F.
		for (bool equiv : { false, true }) {
			const size_t before = trace_check_decided_nodes;
			auto r = equiv ? are_tau_equivalent<node_t>(fm, tau::_F())
				: is_tau_impl<node_t>(fm, tau::_F());
			REQUIRE(r.has_value());
			CHECK_FALSE(r.value());
			if (logging::level() > boost::log::trivial::debug)
				CHECK(trace_check_decided_nodes - before == first);
		}
	}

	TEST_CASE("the complete temporal layer decides whether rows can be read") {
		const tref fm = spec_or_fail("((F (i31[t]:sbf = 0)) || "
			"(F (o32[t]:sbf = 0))) && (F (o33[t]:sbf = 0)).");
		path_answers<node_t> paths;
		// An input can choose the disjunct in a game. On a trace all
		// streams are outputs, unless a name needs the whole check.
		auto game = paths.reader(fm, false);
		auto trace = paths.reader(fm, true);
		CHECK_FALSE((game.read && game.accepts(fm)));
		if (logging::level() <= boost::log::trivial::debug) {
			CHECK_FALSE(trace.read);
			return;
		}
		REQUIRE(static_cast<bool>(trace.read));
		CHECK(trace.accepts(fm));
		for (const char* name : { "o_in_i31", "w_ps0_b" }) {
			const tref stream = tau::build_out_var_at_t(
				build_var_name<node_t>(name), sbf_type_id<node_t>());
			const tref added = tau::build_wff_sometimes(tau::build_bf_eq_0(stream));
			CHECK_FALSE(trace.accepts(tau::build_wff_and(fm, added)));
		}
		const tref quoted = spec_or_fail("o34[t]:tau = {G (o35[t]:sbf = 0)}:tau.");
		CHECK_FALSE(trace.accepts(tau::build_wff_and(fm, quoted)));
		const scoped_value finite{ltl_semantics_param, "finite"};
		CHECK_FALSE(paths.reader(fm, true).read);
	}

	TEST_CASE("a long temporal conjunction needs no depth bound or square of pairs") {
		const size_t type = sbf_type_id<node_t>();
		auto goal = [type](size_t i) {
			return tau::build_wff_sometimes(tau::build_bf_neq(
				tau::build_out_var_at_t_indexed(i, type), tau::_0(type)));
		};
		const tref a = goal(1), b = goal(2);
		tref fm = tau::build_wff_or(a, b);
		trefs rest;
		tref rule = nullptr;
		SUBCASE("100000 goals after a choice") {
			for (size_t i = 3; i <= 100002; ++i) rest.push_back(goal(i));
		}
		SUBCASE("one rule among 20000 goals") {
			rule = spec_or_fail("G (o20001[t]:sbf = 0).");
			for (size_t i = 3; i <= 20000; ++i) {
				if (i == 10000) rest.push_back(rule);
				rest.push_back(goal(i));
			}
		}
		{
			use_hooks_guard<node_t> hooks_off(false);
			for (tref m : rest) fm = tau::build_wff_and(fm, m);
		}
		// In the second case even a byte per pair would need 381 MiB.
		call_limits given;
		if (rule) given.memory_mb = 320;
		call_limits_scope scope(given);
		limits_scope command;
		size_t rows = 0, pairs = 0;
		auto walked = walk_temporal_products<node_t>(fm,
			[&](const trefs& row, bool final) {
				REQUIRE(final);
				REQUIRE(row.size() == rest.size() + 1);
				// a is first in the first product. b first appears last.
				CHECK(row[rows ? rest.size() : 0] == (rows ? b : a));
				CHECK(std::equal(rest.begin(), rest.end(), row.begin() + (rows ? 0 : 1)));
				++rows;
				return true;
			}, [&](tref g, tref) {
				REQUIRE(g == rule);
				++pairs;
				return false; // every goal uses another stream
			});
		REQUIRE(walked.has_value());
		CHECK(*walked);
		CHECK(rows == 2);
		CHECK(pairs == (rule ? 20000u : 0u));
		if (!rule) return;

		// Expire as the rule starts checking the goals to its left.
		limit_kind reached = limit_kind::none;
		pairs = 0;
		try {
			(void) walk_temporal_products<node_t>(fm,
				[](const trefs&, bool) { return false; },
				[&](tref, tref) {
					if (!pairs++) limits().deadline = limits_state::clock::now();
					return false;
				});
		} catch (const limit_reached& e) { reached = e.kind; }
		CHECK(reached == limit_kind::time);
		CHECK(pairs <= limits_poll_period);
	}

	// All 1024 choices require o901 to be zero at every step and nonzero
	// at some step. Even just their different || roots would cost 1023
	// fresh nodes. Leave room for preparing all 22 units.
	TEST_CASE("a temporal dual rules out a product before its clauses are written") {
		std::string s = "(G (o901[t]:sbf = 0))";
		for (int i = 902; i < 922; i += 2)
			s += " && ((G (o" + std::to_string(i) + "[t]:sbf = 0)) || "
				"(G (o" + std::to_string(i + 1) + "[t]:sbf = 0)))";
		const tref fm = tau::build_wff_and(spec_or_fail((s + ".").c_str()),
			spec_or_fail("F (o901[t]:sbf != 0)."));
		const size_t before = tau::m_size();
		auto d = temporal_layer_to_dnf<node_t>(fm);
		REQUIRE( d.has_value() );
		CHECK( tau::get(d.value()).equals_F() );
		const size_t created = tau::m_size() - before;
		MESSAGE("dual, new tree nodes = ", created);
		CHECK( created < 512 );
	}

	// No literal is the syntactic dual of a rule. Both rules nonetheless
	// forbid both goals. Building the 4 * 1024 products just to find this
	// out would already need 4095 distinct disjunction nodes.
	TEST_CASE("normalization cuts a forbidden goal before writing its suffix") {
		std::string s =
			"((G (o951[t]:sbf = 0 && o952[t]:sbf = 0 && o953[t]:sbf = 0)) || "
			"(G (o951[t]:sbf = 0 && o952[t]:sbf = 0 && o954[t]:sbf = 0))) && "
			"((F (o951[t]:sbf != 0)) || (F (o952[t]:sbf != 0)))";
		for (int i = 955; i < 975; i += 2)
			s += " && ((F (o" + std::to_string(i) + "[t]:sbf != 0)) || "
				"(F (o" + std::to_string(i + 1) + "[t]:sbf != 0)))";
		const tref fm = spec_or_fail((s + ".").c_str());
		const size_t before = tau::m_size();
		auto d = normalize_with_temp_simp<node_t>(fm);
		REQUIRE( d.has_value() );
		CHECK( tau::get(d.value()).equals_F() );
		const size_t created = tau::m_size() - before;
		MESSAGE("forbidden goals, new tree nodes = ", created);
		CHECK( created < 4095 );
	}

	// Distribution gives ac, ad, bc, bd. First appearances a,c,d,b
	// determine the order *within* each product when reduce rebuilds it.
	TEST_CASE("the first alternative and the order inside all four follow the formula") {
		const tref a = spec_or_fail("always o71[t] = 0.");
		const tref b = spec_or_fail("always o72[t] = 0.");
		const tref c = spec_or_fail("always o73[t] = 0.");
		const tref d = spec_or_fail("always o74[t] = 0.");
		const tref fm = tau::build_wff_and(tau::build_wff_or(a, b),
			tau::build_wff_or(c, d));
		const std::vector<trefs> expected{ {a,c}, {a,d}, {c,b}, {d,b} };
		for (size_t stop : { 1u, 4u, 1u }) {
			size_t n = 0;
			auto walked = walk_temporal_products<node_t>(fm,
				[&](const trefs& row, bool final) {
					REQUIRE( n < expected.size() );
					CHECK_FALSE( final ); // the two always bodies must be merged
					CHECK( row == expected[n] );
					return ++n != stop || stop == expected.size();
				});
			REQUIRE( walked.has_value() );
			CHECK( *walked == (stop == expected.size()) );
			CHECK( n == stop );
			tau::clear_caches();
		}
		tref want = tau::_F();
		for (const trefs& row : expected)
			want = tau::build_wff_or(want, tau::build_wff_always(
				tau::build_wff_and(tau::trim2(row[0]), tau::trim2(row[1]))));
		auto nf = normalize_with_temp_simp<node_t>(fm);
		REQUIRE( nf.has_value() );
		CHECK( str(nf.value()) == str(want) );
	}

	// The first raw product ac!a disappears. The key a still comes
	// first when its opposite survives beside c and b.
	TEST_CASE("a discarded product still numbers a surviving opposite literal") {
		const tref a = spec_or_fail("always o75[t]:sbf = 0.");
		const tref b = spec_or_fail("always o76[t]:sbf = 0.");
		const tref c = spec_or_fail("always o77[t]:sbf = 0.");
		const tref na = spec_or_fail("sometimes o75[t]:sbf != 0.");
		const tref fm = tau::build_wff_and(
			tau::build_wff_and(tau::build_wff_or(a, b), c), na);
		const trefs expected{ na, c, b };
		size_t n = 0;
		auto walked = walk_temporal_products<node_t>(fm,
			[&](const trefs& row, bool) {
				CHECK( row == expected );
				++n;
				return true;
			});
		REQUIRE( walked.has_value() );
		CHECK( *walked );
		CHECK( n == 1 );
		auto d = temporal_layer_to_dnf<node_t>(fm);
		REQUIRE( d.has_value() );
		CHECK( str(d.value()) == str(tau::build_wff_and(expected)) );
	}

	// The first goal contradicts one conjunct of the rule. The other
	// goal and either choice of the last pair can hold together.
	TEST_CASE("a refused rule and goal cut their suffix and leave the other goal") {
		const tref rule = spec_or_fail("always (o81[t]:sbf = 0 && o82[t]:sbf = 0).");
		const tref bad = spec_or_fail("sometimes o81[t]:sbf != 0.");
		const tref good = spec_or_fail("sometimes o83[t]:sbf != 0.");
		const tref a = spec_or_fail("sometimes o84[t]:sbf != 0.");
		const tref b = spec_or_fail("sometimes o85[t]:sbf != 0.");
		const tref fm = tau::build_wff_and(rule, tau::build_wff_and(
			tau::build_wff_or(bad, good), tau::build_wff_or(a, b)));
		trefs last;
		auto walked = walk_temporal_products<node_t>(fm,
			[&](const trefs& row, bool final) {
				CHECK( final );
				REQUIRE( row.size() == 3 );
				CHECK( row[0] == rule );
				CHECK( row[2] == good );
				last.push_back(row[1]);
				return true;
			}, temporal_pair_clashes<node_t>);
		REQUIRE( walked.has_value() );
		CHECK( *walked );
		CHECK( last == (trefs{a, b}) );
	}

	// Choosing a prefix changes neither the rule nor the forbidden goal.
	// Their joint impossibility needs just one theory query for both paths.
	TEST_CASE("a refused pair is remembered across distinct prefixes") {
		const tref a = spec_or_fail("sometimes o86[t]:sbf != 0.");
		const tref b = spec_or_fail("sometimes o87[t]:sbf != 0.");
		const tref rule = spec_or_fail("always (o88[t]:sbf = 0 && o89[t]:sbf = 0).");
		const tref goal = spec_or_fail("sometimes o89[t]:sbf != 0.");
		const tref fm = tau::build_wff_and(tau::build_wff_or(a, b),
			tau::build_wff_and(rule, goal));
		size_t queries = 0, rows = 0;
		auto walked = walk_temporal_products<node_t>(fm,
			[&](const trefs&, bool) { ++rows; return true; },
			[&](tref g, tref f) {
				if (f == goal) ++queries;
				return temporal_pair_clashes<node_t>(g, f);
			});
		REQUIRE( walked.has_value() );
		CHECK( *walked );
		CHECK( queries == 1 );
		CHECK( rows == 0 );
	}

	// The same key occurs twice. a && (a || b) is a by absorption;
	// publishing even the first row before declining would duplicate it.
	TEST_CASE("a reduction across products falls back before the first callback") {
		const tref a = spec_or_fail("always o51[t] = 0.");
		const tref b = spec_or_fail("always o52[t] = 0.");
		const tref fm = tau::build_wff_and(a, tau::build_wff_or(a, b));
		size_t n = 0;
		auto walked = walk_temporal_products<node_t>(fm,
			[&](const trefs&, bool) { ++n; return true; });
		CHECK_FALSE( walked.has_value() );
		CHECK( n == 0 );
		auto d = temporal_layer_to_dnf<node_t>(fm);
		REQUIRE( d.has_value() );
		CHECK( tau::get(d.value()) == tau::get(a) );
	}

	// The temporal layer of the spec @p s in DNF, the always statements of
	// each clause merged.
	tref layer_dnf(const char* s) {
		auto r = temporal_layer_to_dnf<node_t>(spec_or_fail(s));
		REQUIRE( r.has_value() );
		return merge_clause_always_statements<node_t>(r.value());
	}

	// A clause is complete only at the root of the temporal layer: an always
	// statement conjoined further out still joins the always part of the
	// clause. Every statement starts at step 0 whatever joins it (README
	// "Lookback initialization"), so `always o1[t] = 0` contradicts
	// `sometimes o1[t] != 0` in the clause as in the formula written.
	TEST_CASE("a statement that joins a clause moves no start") {
		for (const char* s : {
			"(((always o1[t] = 0) || (always o2[t] = 1)) && "
			"(sometimes o1[t] != 0)) && (always o2[t-1] = 0).",
			"((always o1[t] = 0) || (always o2[t] = 1)) && "
			"((sometimes o1[t] != 0) && (always o2[t-1] = 0)).",
			"(always o2[t-1] = 0) && ((sometimes o1[t] != 0) && "
			"((always o2[t] = 1) || (always o1[t] = 0))).",
			"((always o2[t-1] = 0) && (sometimes o1[t] != 0)) && "
			"((always o2[t] = 1) || (always o1[t] = 0)).",
			"!(!(((always o1[t] = 0) || (always o2[t] = 1)) && "
			"(sometimes o1[t] != 0)) || !(always o2[t-1] = 0)).",
		}) {
			CAPTURE( s );
			CHECK_FALSE( sat_or_fail(layer_dnf(s)) );
			CHECK_FALSE( sat_or_fail(s) );
		}
	}

	// `always (o2[t] = 0 && o2[0] = 1)` starts at step 0 beside a statement
	// that looks back too: F.
	TEST_CASE("a look back beside a statement leaves its first step") {
		const char* s = "(((always o1[t-1] = 0) || (sometimes o1[t-1] != 0))"
			" && (sometimes o4[t] = 1)) && (always (o2[t] = 0 && o2[0] = 1)).";
		CHECK_FALSE( sat_or_fail(layer_dnf(s)) );
		CHECK_FALSE( sat_or_fail(s) );
	}

	// The same with the look back in one of two alternatives: F in both.
	TEST_CASE("a look back in one alternative moves the start of none") {
		const char* s = "(((sometimes o3[t] = 1) || ((sometimes o3[t] = 1) && "
			"(always o2[t-1] = 0))) && (sometimes o4[t] = 1)) && "
			"(always (o1[t] = 0 && o1[0] = 1)).";
		CHECK_FALSE( sat_or_fail(layer_dnf(s)) );
		CHECK_FALSE( sat_or_fail(s) );
	}

	// Controls: with one lookback the start of no clause moves.
	TEST_CASE("always statements of one lookback keep their verdicts") {
		CHECK( !sat_or_fail("(((always o1[t] = 0) || (always (o1[t] = 0 && "
			"o3[t] = 1))) && (sometimes o1[t] != 0)) && (always o2[t] = 0).") );
		CHECK( !sat_or_fail("((always o1[t] = 0) || (always (o1[t] = 0 && "
			"o3[t] = 1))) && ((sometimes o1[t] != 0) && (always o2[t] = 0)).") );
		CHECK( !sat_or_fail("(((always o1[t] = 0) || (sometimes o1[t] != 0))"
			" && (sometimes o4[t] = 1)) && (always (o2[t] = 0 && o2[0] = 1)).") );
	}

	// What stands beside one always part is still reduced: the second
	// alternative of the right operand is absorbed.
	TEST_CASE("clauses with the same always part are reduced together") {
		tref got = layer_dnf("((always o1[t] = 0) && (sometimes o2[t] = 0)) && "
			"((sometimes o2[t] = 0) || (sometimes o3[t] = 0)).");
		CHECK( get_dnf_wff_clauses<node_t>(got).size() == 1 );
		CHECK( sat_or_fail(got) );
	}

	// A lookback puts the product through the separate groups. In the
	// product xa, xb, ya, yb the first group is a and its goals are x,y.
	TEST_CASE("different starts keep first group order and goal order within it") {
		const tref x = spec_or_fail("sometimes o91[t]:sbf != 0.");
		const tref y = spec_or_fail("sometimes o92[t]:sbf != 0.");
		const tref a = spec_or_fail("always o93[t]:sbf = 0.");
		const tref b = spec_or_fail("always o94[t-1]:sbf = 0.");
		const tref fm = tau::build_wff_and(tau::build_wff_or(x, y),
			tau::build_wff_or(a, b));
		auto d = temporal_layer_to_dnf<node_t>(fm);
		REQUIRE( d.has_value() );
		tref want = tau::_F();
		for (tref g : {a, b}) for (tref f : {x, y})
			want = tau::build_wff_or(want, tau::build_wff_and(g, f));
		CHECK( str(d.value()) == str(want) );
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
		CHECK( are_nso_equivalent<node_t>(a, b).value() );
		CHECK( are_nso_equivalent<node_t>(b, a).value() );
		auto [c, d] = components(10, true);
		REQUIRE( c != nullptr );
		REQUIRE( d != nullptr );
		CHECK( !are_nso_equivalent<node_t>(c, d).value() );
		CHECK( !are_nso_equivalent<node_t>(d, c).value() );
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

	// The front end refuses a bare atom that reads t beside a future operator, so
	// the formulas below are built from separately parsed pieces.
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

	// The front end rejects this shape, an internal builder can make it. The
	// binder is not scoped onto `x = 0` alone, which would free the other x.
	TEST_CASE("a binder free in a temporal member keeps its scope") {
		tref body = parse_wff_or_fail("x = 0 && always o1[t] = x");
		tref x = var_in(body, "x");
		REQUIRE( x != nullptr );
		tref fm = build_wff_ex<node_t>(x, body, false);
		part_recorder rec;
		auto r = normalize_parts<node_t>(fm, rec);
		REQUIRE( r.has_value() );
		CHECK( matches_tree_mod_and_or(r.value(), fm) );
	}

	// There is no implicit always: a conjunct that reads `t` beside a call
	// whose definition has a temporal operator is refused, as beside the
	// operator itself.
	TEST_CASE("a bare conjunct beside a definition with an LTL operator") {
		CHECK( !get_nso_rr("p(x) := (o1[t] = x) U (o2[t] = x). "
			"o3[t] = 0 && p(0).").has_value() );
		auto nso = get_nso_rr("p(x) := (o1[t] = x) U (o2[t] = x). "
			"(always o3[t] = 0) && p(0).");
		REQUIRE( nso.has_value() );
		auto r = normalizer<node_t>(nso.value());
		REQUIRE( r.has_value() );
		CHECK( matches_wff_mod_and_or(r.value(),
			"(always o3[t] = 0) && ((o1[t] = 0) U (o2[t] = 0))") );
	}
}

// --- scope_temporal_layer -------------------------------------------------------

// No implicit always: a part without a future operator is read at step 0, as
// written; only the always members of a conjunction are merged.
TEST_SUITE("scope_temporal_layer") {

	// The front end refuses a bare atom that reads t beside a future operator, so
	// the formulas below are built from separately parsed pieces.
	TEST_CASE("a time-free conjunct beside a future operator stays as written") {
		tref fm = tau::build_wff_and(parse_wff_or_fail("x = 0"),
			parse_wff_or_fail("sometimes o1[t] = 0"));
		auto r = scope_temporal_layer<node_t>(fm);
		REQUIRE( r.has_value() );
		CHECK( matches_wff_mod_and_or(r.value(),
			"(x = 0) && (sometimes o1[t] = 0)") );
	}

	TEST_CASE("the members of a chain beside a future one get no always") {
		tref fm = tau::build_wff_or(parse_wff_or_fail("o2[t] = 0"),
			tau::build_wff_or(parse_wff_or_fail("o3[t] = 0"),
				parse_wff_or_fail("sometimes o1[t] = 0")));
		auto r = scope_temporal_layer<node_t>(fm);
		REQUIRE( r.has_value() );
		CHECK( matches_tree_mod_and_or(r.value(), fm) );
	}

	TEST_CASE("the always members of a conjunction are merged") {
		tref fm = parse_wff_or_fail("(always o1[t] = 0) && "
			"(always o2[t] = 0) && ((o3[t] = 0) U (o4[t] = 0))");
		auto r = scope_temporal_layer<node_t>(fm);
		REQUIRE( r.has_value() );
		CHECK( matches_wff_mod_and_or(r.value(),
			"(always (o1[t] = 0 && o2[t] = 0))"
			" && ((o3[t] = 0) U (o4[t] = 0))") );
	}

	TEST_CASE("the always members of a nested conjunction are merged") {
		tref fm = parse_wff_or_fail("((always o1[t] = 0) && "
			"(always o2[t] = 0) && ((o3[t] = 0) U (o4[t] = 0)))"
			" || (sometimes o5[t] = 0)");
		auto r = scope_temporal_layer<node_t>(fm);
		REQUIRE( r.has_value() );
		CHECK( matches_wff_mod_and_or(r.value(),
			"((always (o1[t] = 0 && o2[t] = 0))"
			" && ((o3[t] = 0) U (o4[t] = 0)))"
			" || (sometimes o5[t] = 0)") );
	}

	TEST_CASE("an always over a temporal operator is merged with the others") {
		tref fm = parse_wff_or_fail(
			"(always o1[t] = 0) && (always sometimes o2[t] = 0)");
		auto r = scope_temporal_layer<node_t>(fm);
		REQUIRE( r.has_value() );
		CHECK( matches_wff_mod_and_or(r.value(),
			"always (o1[t] = 0 && sometimes o2[t] = 0)") );
	}

	TEST_CASE("nothing is placed below a temporal operator or beside one") {
		tref below = parse_wff_or_fail(
			"sometimes (x = 0 && sometimes o1[t] = 0)");
		auto r = scope_temporal_layer<node_t>(below);
		REQUIRE( r.has_value() );
		CHECK( r.value() == below );
		tref fm = tau::build_wff_and(parse_wff_or_fail("y = 0"), below);
		r = scope_temporal_layer<node_t>(fm);
		REQUIRE( r.has_value() );
		CHECK( matches_wff_mod_and_or(r.value(), "(y = 0) && "
			"(sometimes (x = 0 && sometimes o1[t] = 0))") );
	}

	// A specification starts at step 0: `(a S b)` alone speaks of step 0.
	TEST_CASE("a formula with past operators only stays as written") {
		const char* src = "(o1[t] = 0) S (o2[t] = 0)";
		auto r = scope_temporal_layer<node_t>(parse_wff_or_fail(src));
		REQUIRE( r.has_value() );
		CHECK( matches_wff_mod_and_or(r.value(), src) );
	}

	TEST_CASE("a past part beside a future operator stays as written") {
		for (const char* src : {
			"((o1[t] = 0) S (o2[t] = 0)) -> (sometimes o3[t] = 0)",
			"(!((o1[t] = 0) S (o2[t] = 0))) <-> (sometimes o3[t] = 0)",
			"((o1[t] = 0) S (o2[t] = 0)) && (sometimes o3[t] = 0)",
			"((o4[t] = 0) S (o5[t] = 0)) || (((o1[t] = 0) S (o2[t] = 0))"
				" -> (sometimes o3[t] = 0))" })
		{
			CAPTURE(src);
			auto r = scope_temporal_layer<node_t>(parse_wff_or_fail(src));
			REQUIRE( r.has_value() );
			CHECK( matches_wff_mod_and_or(r.value(), src) );
		}
	}

	TEST_CASE("a formula without a temporal variable stays bare") {
		tref fm = parse_wff_or_fail("(always x = 0) && (sometimes y = 0)");
		auto r = scope_temporal_layer<node_t>(fm);
		REQUIRE( r.has_value() );
		CHECK( matches_wff_mod_and_or(r.value(), "x = 0 && y = 0") );
	}

	TEST_CASE("a formula without a temporal variable keeps an LTL operator") {
		tref fm = tau::build_wff_and(parse_wff_or_fail("x = 0"),
			parse_wff_or_fail("(y = 0) U (z = 0)"));
		auto r = scope_temporal_layer<node_t>(fm);
		REQUIRE( r.has_value() );
		CHECK( matches_wff_mod_and_or(r.value(),
			"(x = 0) && ((y = 0) U (z = 0))") );
	}

	TEST_CASE("a binder free in a temporal member keeps its scope") {
		tref body = parse_wff_or_fail("x = 0 && sometimes o1[t] = x");
		tref x = var_in(body, "x");
		REQUIRE( x != nullptr );
		tref fm = build_wff_ex<node_t>(x, body, false);
		auto r = scope_temporal_layer<node_t>(fm);
		REQUIRE( r.has_value() );
		CHECK( matches_tree_mod_and_or(r.value(), fm) );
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

	TEST_CASE("the members without a temporal operator are one part") {
		CHECK( matches_wff_mod_and_or(walk("(ex x (x = 0 && y = 0)) && "
			"(always o1[t] = 0) && (ex x (x = 0 && z = 0))"),
			"(y = 0 && z = 0) && (always o1[t] = 0)") );
		CHECK( tau::get(walk("(ex x x = 0) || (always o1[t] = 0)")).equals_T() );
	}

	TEST_CASE("an always member or the sometimes of its complement stay") {
		CHECK( matches_wff_mod_and_or(walk("(always o1[t] = 0) || "
			"(sometimes o1[t] != 0)"),
			"(always o1[t] = 0) || (sometimes o1[t] != 0)") );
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

	TEST_CASE("sometimes members of equal lookback are not merged") {
		CHECK( matches_wff_mod_and_or(walk("(sometimes o1[t] = 0) || "
			"(sometimes o2[t] = 0)"),
			"(sometimes o1[t] = 0) || (sometimes o2[t] = 0)") );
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

	TEST_CASE("a sometimes member keeps the literal that it starts with") {
		const char* fm = "(always (o1[t-1] = 0 && o3[t-1] = 0)) && "
			"(sometimes (o2[t] = 0 && o3[t-1] = 0))";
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

	// `o2[t] = 0` holds from step 0 on beside a read that looks back. In the
	// second one `o2[t-3] != 0` can be T at the steps before 3.
	TEST_CASE("an always member that looks back starts at step 0") {
		CHECK_FALSE( sat_or_fail("(always (o2[t] = 0 && o1[t-1] = 0)) && "
			"(sometimes o2[t] != 0).") );
		CHECK( sat_or_fail("(always (o1[t-1] = 0 && o2[t] = 0)) && "
			"(sometimes o2[t-3] != 0).") );
	}

	// The spec's rules are applied before normalize, so `p` reaches the
	// placement expanded; `always o1[t] = 0` and `always o1[t] != 0` are no
	// complements.
	TEST_CASE("an always member is no literal to resolve on") {
		auto nso = get_nso_rr("p(x) := sometimes o2[t] = x. "
			"((always o1[t] = 0) && p(0)) || "
			"((always o1[t] != 0) && p(0)).");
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

	// A part without a stream has one value and gets no always.
	TEST_CASE("a formula with an LTL operator gets its temporal-free parts normalized") {
		tref fm = tau::build_wff_and(
			parse_wff_or_fail("ex x (x = 0 && y = 0)"),
			parse_wff_or_fail("(o1[t] = 0) U (o2[t] = 0)"));
		CHECK( matches_wff_mod_and_or(walk(fm),
			"(y = 0) && ((o1[t] = 0) U (o2[t] = 0))") );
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

	// The key of a sometimes unit, `always !β`, is a node temporal_unit_key
	// builds and only its memo holds. A sweep freed it while the entry of
	// the live unit stayed, until the memo's value type named the key to the
	// collector; the interpreter's next revision then hashed the freed node.
	// Last in the file: the sweep reaches every cache.
	TEST_CASE("the key of a sometimes unit outlives a garbage collection") {
		// An earlier case can have left an entry under an equal unit that
		// nothing holds: the sweep drops that one, and rightly so.
		tau::clear_caches();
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
