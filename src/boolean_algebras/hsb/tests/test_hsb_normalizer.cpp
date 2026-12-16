// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Unit tests for normalize_hsb and the canonical decomposition algorithm.
//
// Properties verified:
//   (N1) Semantic equivalence  — normalize(x) represents the same region as x.
//   (N2) Idempotency           — normalize(normalize(x)) == normalize(x).
//   (N3) Canonical form        — two semantically equal formulas produce ==
//                                outputs from normalize_hsb.
//   (N4) Disjointness          — every pair of output clauses has empty meet.
//   (N5) Phase-1 correctness   — hsb_halfspace::normalize() divides by the
//                                absolute value of the highest-indexed coeff.

#include <random>

#include "test_init.h"
#include "boolean_algebras/hsb/hsb.h"
#include "test_hsb_helpers.h"

using idni::tau_lang::hsb;
using idni::tau_lang::hsb_halfspace;
using idni::tau_lang::is_hsb_zero;
using idni::tau_lang::is_hsb_one;

// The exact value of a decimal literal.
static idni::tau_lang::hsb_rational exact_text(const char* s) {
	return *idni::tau_lang::hsb_rational::parse(s);
}

// =============================================================================
// Helpers
// =============================================================================

static hsb_halfspace make_raw_hs(std::vector<double> w, double b) {
	hsb_halfspace h; h.w = exact(w); h.b = exact(b);
	return h;
}

// Return true iff the formula tree contains any kind::not_ node.
static bool has_negation(const hsb& n) {
	if (!n.root_ref()) return false;
	auto k = n.root_kind();
	if (k == hsb::kind::not_) return true;
	if (k == hsb::kind::and_ || k == hsb::kind::or_)
		return has_negation(n.lhs()) || has_negation(n.rhs());
	return false;
}

// Collect top-level disjuncts of an hsb formula into a flat vector.
static void collect_clauses(const hsb& f, std::vector<hsb>& out) {
	if (!f.root_ref()) return;
	if (f.root_kind() == hsb::kind::or_) {
		collect_clauses(f.lhs(), out);
		collect_clauses(f.rhs(), out);
	} else {
		out.push_back(f);
	}
}

// =============================================================================
// TEST SUITE: hsb_halfspace::normalize() — Phase-1
// =============================================================================

TEST_SUITE("hsb_normalizer — hsb_halfspace::normalize (Phase 1)") {

	TEST_CASE("1D: divide by absolute value of highest-indexed coeff") {
		auto h  = make_raw_hs({4.0}, -8.0);
		auto hn = h.normalize();
		// divisor = |4| = 4: w=[1], b=-2
		CHECK(hn.w.size() == 1);
		CHECK(hn.w[0] == exact_text("1.0"));
		CHECK(hn.b   == exact_text("-2.0"));
	}

	TEST_CASE("1D: negative leading coefficient preserved in sign") {
		auto h  = make_raw_hs({-3.0}, 6.0);
		auto hn = h.normalize();
		// divisor = |-3| = 3: w=[-1], b=2
		CHECK(hn.w[0] == exact_text("-1.0"));
		CHECK(hn.b    == exact_text("2.0"));
	}

	TEST_CASE("2D: normalize divides by |w[highest non-zero]|") {
		// w=[4, 2], b=0 → highest non-zero index = 1, |w[1]|=2 → w=[2,1], b=0
		auto h  = make_raw_hs({4.0, 2.0}, 0.0);
		auto hn = h.normalize();
		REQUIRE(hn.w.size() == 2);
		CHECK(hn.w[0] == exact_text("2.0"));
		CHECK(hn.w[1] == exact_text("1.0"));
		CHECK(hn.b    == exact_text("0.0"));
	}

	TEST_CASE("2D: trailing zero coefficient — uses last non-zero") {
		// w=[0, -6], b=12 → highest non-zero index=1, |w[1]|=6 → w=[0,-1], b=2
		auto h  = make_raw_hs({0.0, -6.0}, 12.0);
		auto hn = h.normalize();
		REQUIRE(hn.w.size() == 2);
		CHECK(hn.w[0] == exact_text("0.0"));
		CHECK(hn.w[1] == exact_text("-1.0"));
		CHECK(hn.b    == exact_text("2.0"));
	}

	TEST_CASE("already-normalized halfspace is unchanged") {
		auto h  = make_raw_hs({1.0, -1.0}, 3.0);
		auto hn = h.normalize();
		// highest non-zero index=1, |w[1]|=1 → no change
		REQUIRE(hn.w.size() == 2);
		CHECK(hn.w[0] == exact_text("1.0"));
		CHECK(hn.w[1] == exact_text("-1.0"));
		CHECK(hn.b    == exact_text("3.0"));
	}

	TEST_CASE("zero vector is returned unchanged") {
		auto h  = make_raw_hs({0.0, 0.0}, 5.0);
		auto hn = h.normalize();
		REQUIRE(hn.w.size() == 2);
		CHECK(hn.w[0] == exact_text("0.0"));
		CHECK(hn.w[1] == exact_text("0.0"));
		CHECK(hn.b    == exact_text("5.0"));
	}

	TEST_CASE("is_strict() is preserved by normalization") {
		// strict halfspace (positive leading coeff)
		auto hs_strict = make_raw_hs({3.0}, -9.0);
		CHECK(hs_strict.is_strict() == hs_strict.normalize().is_strict());

		// non-strict halfspace (negative leading coeff)
		auto hs_nonstrict = make_raw_hs({-2.0}, 4.0);
		CHECK(hs_nonstrict.is_strict() == hs_nonstrict.normalize().is_strict());
	}

	TEST_CASE("normalize is idempotent on halfspaces") {
		auto h  = make_raw_hs({6.0, 3.0}, -9.0);
		auto n1 = h.normalize();
		auto n2 = n1.normalize();
		CHECK(n1 == n2);
	}

	TEST_CASE("two scaled halfspaces normalize to the same representation") {
		// 2*x[0] - 10 < 0  and  x[0] - 5 < 0 both represent {x[0] < 5}
		auto h1 = make_raw_hs({2.0}, -10.0).normalize();
		auto h2 = make_raw_hs({1.0}, -5.0).normalize();
		CHECK(h1 == h2);
	}

} // TEST_SUITE Phase-1

// =============================================================================
// TEST SUITE: hsb_halfspace::operator< — boundary ordering
// =============================================================================

TEST_SUITE("hsb_normalizer — hsb_halfspace::operator<") {

	TEST_CASE("smaller first coefficient is less") {
		auto h1 = make_raw_hs({1.0}, 0.0);
		auto h2 = make_raw_hs({2.0}, 0.0);
		CHECK(h1 < h2);
		CHECK(!(h2 < h1));
	}

	TEST_CASE("equal first coefficient: compare on bias") {
		auto h1 = make_raw_hs({1.0}, -3.0);
		auto h2 = make_raw_hs({1.0}, -1.0);
		CHECK(h1 < h2);
		CHECK(!(h2 < h1));
	}

	TEST_CASE("equal coefficients and bias: not less-than") {
		auto h1 = make_raw_hs({1.0, -2.0}, 5.0);
		auto h2 = make_raw_hs({1.0, -2.0}, 5.0);
		CHECK(!(h1 < h2));
		CHECK(!(h2 < h1));
	}

	TEST_CASE("2D: first differing component determines order") {
		auto h1 = make_raw_hs({1.0, 3.0}, 0.0);
		auto h2 = make_raw_hs({1.0, 5.0}, 0.0);
		CHECK(h1 < h2);
		CHECK(!(h2 < h1));
	}

	TEST_CASE("2D vs 1D with implicit zero padding") {
		auto h1 = make_raw_hs({0.0}, 5.0);    // 1D: [0], b=5
		auto h2 = make_raw_hs({0.0, 1.0}, 5.0); // 2D: [0,1], b=5 — bigger due to w[1]=1>0
		CHECK(h1 < h2);
		CHECK(!(h2 < h1));
	}

} // TEST_SUITE operator<

// =============================================================================
// TEST SUITE: normalize_hsb — trivial and constant inputs
// =============================================================================

TEST_SUITE("hsb_normalizer — normalize_hsb trivial inputs") {

	TEST_CASE("bottom → bottom") {
		CHECK(normal_form(hsb::bottom()) == hsb::bottom());
	}

	TEST_CASE("top → top") {
		CHECK(normal_form(hsb::top()) == hsb::top());
	}

	TEST_CASE("contradiction collapses to bottom") {
		// x[0] + 1 < 0  AND  -x[0] + 2 <= 0  =>  x[0] < -1 AND x[0] <= -2
		// These are compatible (x[0] < -2 region is non-empty... wait let me pick incompatible ones)
		// x[0] < 0 AND x[0] >= 0 — complement pair → infeasible
		auto pos = make_hs({1.0}, 0.0);   // x[0] < 0
		auto neg = ~pos;                   // x[0] >= 0
		CHECK(normal_form(pos & neg) == hsb::bottom());
	}

	TEST_CASE("tautology (h | ~h) collapses to top") {
		auto h = make_hs({1.0}, -5.0);
		CHECK(normal_form(h | ~h) == hsb::top());
	}

	TEST_CASE("2D tautology collapses to top") {
		auto h = make_hs({1.0, 1.0}, -7.0);
		CHECK(normal_form(h | ~h) == hsb::top());
	}

} // TEST_SUITE trivial

// =============================================================================
// TEST SUITE: normalize_hsb — (N1) Semantic equivalence
// =============================================================================

TEST_SUITE("hsb_normalizer — (N1) semantic equivalence") {

	TEST_CASE("1D single halfspace: normalize preserves region") {
		auto h = make_hs({1.0}, -5.0);       // x[0] < 5
		auto n = normal_form(h);
		CHECK(is_hsb_zero(n ^ h));            // symmetric difference == 0
	}

	TEST_CASE("1D interval: normalize preserves region") {
		// x[0] >= 0 AND x[0] < 3
		auto x = make_hs({-1.0}, 0.0) & make_hs({1.0}, -3.0);
		auto n = normal_form(x);
		CHECK(is_hsb_zero(n ^ x));
	}

	TEST_CASE("2D conjunction: normalize preserves region") {
		auto x = make_hs({1.0, 0.0}, -4.0) & make_hs({0.0, 1.0}, -4.0);
		auto n = normal_form(x);
		CHECK(is_hsb_zero(n ^ x));
	}

	TEST_CASE("2D disjunction: normalize preserves region") {
		auto a = make_hs({1.0, 0.0}, -2.0);
		auto b = make_hs({0.0, 1.0}, -2.0);
		auto x = a | b;
		auto n = normal_form(x);
		CHECK(is_hsb_zero(n ^ x));
	}

	TEST_CASE("negation of 2D halfspace: normalize preserves region") {
		auto h = make_hs({1.0, 0.0}, -3.0);
		auto x = ~h;
		auto n = normal_form(x);
		CHECK(is_hsb_zero(n ^ x));
	}

	TEST_CASE("De Morgan form: normalize preserves region") {
		auto a = make_hs({1.0}, -2.0);
		auto b = make_hs({-1.0}, -2.0);
		auto demorgan  = ~(~a & ~b);     // = a | b  (by De Morgan)
		auto direct    = a | b;
		CHECK(is_hsb_zero(normal_form(demorgan) ^ direct));
	}

	TEST_CASE("3D conjunction: normalize preserves region") {
		auto x = make_hs({1.0, 0.0, 0.0}, -5.0)
		       & make_hs({0.0, 1.0, 0.0}, -5.0)
		       & make_hs({0.0, 0.0, 1.0}, -5.0);
		auto n = normal_form(x);
		CHECK(is_hsb_zero(n ^ x));
	}

	// x[1] is unconstrained, so slicing passes over it to x[0]
	TEST_CASE("3D conjunction skipping a dimension: normalize preserves region") {
		auto x = make_hs({0.0, 0.0, 1.0}, -5.0) & make_hs({1.0}, -5.0);
		auto n = normal_form(x);
		CHECK(is_hsb_zero(n ^ x));
	}

	// two boundaries on x[1] that differ in their x[0] coefficient
	TEST_CASE("2D halfspaces crossing on x[1]: normalize preserves region") {
		auto x = make_hs({1.0, 1.0}, 0.0) | make_hs({-1.0, 1.0}, 0.0);
		auto n = normal_form(x);
		CHECK(is_hsb_zero(n ^ x));
	}

	TEST_CASE("scaled halfspace: semantic equivalence after normalize") {
		// 2*x[0] - 10 < 0  (same region as x[0] < 5)
		auto scaled = make_hs({2.0}, -10.0);
		auto unit   = make_hs({1.0}, -5.0);
		// The two formulas represent the same region, so normalize of the
		// scaled version is semantically equivalent to the unit version.
		CHECK(is_hsb_zero(normal_form(scaled) ^ unit));
	}

} // TEST_SUITE semantic-equivalence

// =============================================================================
// TEST SUITE: normalize_hsb — (N2) Idempotency
// =============================================================================

TEST_SUITE("hsb_normalizer — (N2) idempotency") {

	TEST_CASE("1D single halfspace is idempotent") {
		auto h  = make_hs({1.0}, -5.0);
		auto n1 = normal_form(h);
		auto n2 = normal_form(n1);
		CHECK(n1 == n2);
	}

	TEST_CASE("1D interval is idempotent") {
		auto x  = make_hs({-1.0}, 0.0) & make_hs({1.0}, -3.0);
		auto n1 = normal_form(x);
		auto n2 = normal_form(n1);
		CHECK(n1 == n2);
	}

	TEST_CASE("2D conjunction is idempotent") {
		auto x  = make_hs({1.0, 0.0}, -4.0) & make_hs({0.0, 1.0}, -4.0);
		auto n1 = normal_form(x);
		auto n2 = normal_form(n1);
		CHECK(n1 == n2);
	}

	TEST_CASE("L-shape (2D) is idempotent") {
		// [0,2) x [0,1)  union  [0,1) x [1,2)
		auto p1 = make_hs({-1.0, 0.0}, 0.0) & make_hs({1.0, 0.0}, -2.0)
		        & make_hs({0.0, -1.0}, 0.0) & make_hs({0.0, 1.0}, -1.0);
		auto p2 = make_hs({-1.0, 0.0}, 0.0) & make_hs({1.0, 0.0}, -1.0)
		        & make_hs({0.0, -1.0}, 1.0) & make_hs({0.0, 1.0}, -2.0);
		auto x  = p1 | p2;
		auto n1 = normal_form(x);
		auto n2 = normal_form(n1);
		CHECK(n1 == n2);
	}

	TEST_CASE("bottom is idempotent") {
		CHECK(normal_form(normal_form(hsb::bottom())) == hsb::bottom());
	}

	TEST_CASE("top is idempotent") {
		CHECK(normal_form(normal_form(hsb::top())) == hsb::top());
	}

} // TEST_SUITE idempotency

// =============================================================================
// TEST SUITE: normalize_hsb — (N3) Canonical form
// =============================================================================

TEST_SUITE("hsb_normalizer — (N3) canonical form") {

	TEST_CASE("two scalings of the same halfspace produce == output") {
		// x[0] < 5  written as H_{[1],-5} and H_{[2],-10}
		auto h1 = make_hs({1.0}, -5.0);
		auto h2 = make_hs({2.0}, -10.0);
		CHECK(normal_form(h1) == normal_form(h2));
	}

	TEST_CASE("conjunction order does not change canonical form") {
		auto a = make_hs({-1.0, 0.0}, 0.0);  // x[0] >= 0
		auto b = make_hs({1.0, 0.0}, -3.0);  // x[0] < 3
		// (a & b) and (b & a) are syntactically different but equal formulas
		CHECK(normal_form(a & b) == normal_form(b & a));
	}

	TEST_CASE("disjunction order does not change canonical form") {
		auto a = make_hs({1.0, 0.0}, -2.0);
		auto b = make_hs({0.0, 1.0}, -3.0);
		CHECK(normal_form(a | b) == normal_form(b | a));
	}

	TEST_CASE("factored vs expanded form produce == output") {
		// a & (b | c)  ==  (a & b) | (a & c)  syntactically different
		auto a = make_hs({-1.0, 0.0}, 0.0);  // x[0] >= 0
		auto b = make_hs({1.0, 0.0}, -2.0);  // x[0] < 2
		auto c = make_hs({0.0, 1.0}, -3.0);  // x[1] < 3

		auto factored  = a & (b | c);
		auto expanded  = (a & b) | (a & c);
		CHECK(normal_form(factored) == normal_form(expanded));
	}

	TEST_CASE("L-shape: two syntactic orderings give same canonical output") {
		// [0,2)x[0,1) union [0,1)x[1,2)
		auto xs0_ge_0 = make_hs({-1.0, 0.0},  0.0);
		auto xs0_lt_1 = make_hs({ 1.0, 0.0}, -1.0);
		auto xs0_lt_2 = make_hs({ 1.0, 0.0}, -2.0);
		auto xs1_ge_0 = make_hs({ 0.0,-1.0},  0.0);
		auto xs1_lt_1 = make_hs({ 0.0, 1.0}, -1.0);
		auto xs1_ge_1 = make_hs({ 0.0,-1.0},  1.0);
		auto xs1_lt_2 = make_hs({ 0.0, 1.0}, -2.0);

		auto lshape_v1 = (xs0_ge_0 & xs0_lt_2 & xs1_ge_0 & xs1_lt_1)
		               | (xs0_ge_0 & xs0_lt_1 & xs1_ge_1 & xs1_lt_2);

		// Same region, reversed disjunct order and shuffled conjuncts
		auto lshape_v2 = (xs1_ge_1 & xs1_lt_2 & xs0_ge_0 & xs0_lt_1)
		               | (xs1_ge_0 & xs1_lt_1 & xs0_lt_2 & xs0_ge_0);

		CHECK(normal_form(lshape_v1) == normal_form(lshape_v2));
	}

	TEST_CASE("De Morgan rewrite gives same canonical form as original disjunction") {
		auto a = make_hs({ 1.0}, -4.0);
		auto b = make_hs({-1.0}, -4.0);
		auto disjunction  = a | b;
		auto demorgan     = ~(~a & ~b);   // logically equal
		CHECK(normal_form(disjunction) == normal_form(demorgan));
	}

	TEST_CASE("triple-negation collapses to same form as original") {
		auto h = make_hs({1.0}, -5.0);
		// ~~~h == ~h  (by ~~A = A applied twice: ~~~h = ~(~~h) = ~h)
		CHECK(normal_form(~~~h) == normal_form(~h));
	}

	TEST_CASE("a bound the others imply is dropped") {
		auto ge1 = make_hs({-1.0}, 1.0);  // x[0] >= 1
		auto ge2 = make_hs({-1.0}, 2.0);  // x[0] >= 2
		CHECK(normal_form(ge1 & ge2) == normal_form(ge2));
		CHECK(normal_form(ge2 & ge1) == normal_form(ge2));
	}

	TEST_CASE("adjacent cells with a convex union are one cell") {
		auto lt1 = make_hs({1.0}, -1.0);
		auto lt2 = make_hs({1.0}, -2.0);
		auto lt3 = make_hs({1.0}, -3.0);
		CHECK(normal_form(lt1 | lt2) == normal_form(lt2));
		CHECK(normal_form((lt1 | lt2) | lt3) == normal_form(lt3));
		// two quadrants of the half plane x[1] < 0
		auto x0_lt0 = make_hs({1.0, 0.0}, 0.0);
		auto x1_lt0 = make_hs({0.0, 1.0}, 0.0);
		CHECK(normal_form((x0_lt0 & x1_lt0) | (~x0_lt0 & x1_lt0))
			== normal_form(x1_lt0));
	}

	// A run that narrows a constant step by step keeps one bound per side.
	TEST_CASE("a chain of lower bounds keeps the last one") {
		hsb v = hsb::top();
		for (int k = 1; k <= 20; ++k)
			v = normal_form(v & make_hs({-1.0}, double(k)));
		CHECK(v == normal_form(make_hs({-1.0}, 20.0)));
	}

	// The complement of a union of boxes needs no DNF of its negation.
	TEST_CASE("a union of three boxes in 6 dimensions normalizes") {
		auto lt0 = [](size_t i) {
			std::vector<double> w(6, 0.0);
			w[i] = 1.0;
			return make_hs(w, 0.0);
		};
		auto b = ((lt0(0) & lt0(1)) | (lt0(2) & lt0(3))) | (lt0(4) & lt0(5));
		const hsb n = idni::tau_lang::normalize_hsb(b);
		CHECK(is_hsb_zero(n & ~b));
		CHECK(is_hsb_zero(b & ~n));
		const hsb c = idni::tau_lang::normalize_hsb(~b);
		CHECK(is_hsb_zero(c & b));
		CHECK(is_hsb_one(c | b));
	}

	TEST_CASE("the parity of 6 halfspaces has 32 cells") {
		hsb p = hsb::bottom();
		for (size_t i = 0; i < 6; ++i) {
			std::vector<double> w(6, 0.0);
			w[i] = 1.0;
			auto h = make_hs(w, 0.0);
			p = (p & ~h) | (~p & h);
		}
		const hsb n = idni::tau_lang::normalize_hsb(p);
		std::vector<hsb> clauses;
		collect_clauses(n, clauses);
		CHECK(clauses.size() == 32);
	}

	// The option hsb-max-dnf-clauses is retired: with the value that used to
	// make this normalization give up (UNKNOWN), it is normalized all the same.
	TEST_CASE("hsb-max-dnf-clauses has no effect on the cells") {
		auto saved = idni::tau_lang::hsb_max_dnf_clauses;
		idni::tau_lang::hsb_max_dnf_clauses = 1;
		auto a = make_hs({1.0, 0.0}, 0.0);
		auto b = make_hs({0.0, 1.0}, 0.0);
		const hsb x = (a & ~b) | (~a & b);
		const hsb n = idni::tau_lang::normalize_hsb(x);
		CHECK(is_hsb_zero(n ^ x));
		std::vector<hsb> clauses;
		collect_clauses(n, clauses);
		CHECK(clauses.size() == 2);
		idni::tau_lang::hsb_max_dnf_clauses = saved;
	}

} // TEST_SUITE canonical-form

// =============================================================================
// TEST SUITE: normalize_hsb — (N4) Disjointness of output clauses
// =============================================================================

TEST_SUITE("hsb_normalizer — (N4) disjointness of output clauses") {

	TEST_CASE("1D two-clause output: clauses are disjoint") {
		// disjunction of two non-overlapping intervals
		auto x = make_hs({1.0}, 5.0) | make_hs({-1.0}, -10.0);
		// x[0] < -5  OR  x[0] >= 10
		auto n = normal_form(x);
		std::vector<hsb> clauses;
		collect_clauses(n, clauses);
		for (size_t i = 0; i < clauses.size(); ++i)
			for (size_t j = i + 1; j < clauses.size(); ++j)
				CHECK(is_hsb_zero(clauses[i] & clauses[j]));
	}

	TEST_CASE("L-shape: two output clauses are disjoint") {
		auto xs0_ge_0 = make_hs({-1.0, 0.0},  0.0);
		auto xs0_lt_1 = make_hs({ 1.0, 0.0}, -1.0);
		auto xs0_lt_2 = make_hs({ 1.0, 0.0}, -2.0);
		auto xs1_ge_0 = make_hs({ 0.0,-1.0},  0.0);
		auto xs1_lt_1 = make_hs({ 0.0, 1.0}, -1.0);
		auto xs1_ge_1 = make_hs({ 0.0,-1.0},  1.0);
		auto xs1_lt_2 = make_hs({ 0.0, 1.0}, -2.0);

		auto lshape = (xs0_ge_0 & xs0_lt_2 & xs1_ge_0 & xs1_lt_1)
		            | (xs0_ge_0 & xs0_lt_1 & xs1_ge_1 & xs1_lt_2);

		auto n = normal_form(lshape);
		std::vector<hsb> clauses;
		collect_clauses(n, clauses);
		REQUIRE(clauses.size() == 2);

		CHECK(is_hsb_zero(clauses[0] & clauses[1]));
	}

	TEST_CASE("2D three-clause disjunction: all pairs disjoint") {
		// three non-overlapping strips along x[1]
		auto s1 = make_hs({ 0.0,-1.0},  0.0) & make_hs({0.0, 1.0}, -1.0); // [0,1)
		auto s2 = make_hs({ 0.0,-1.0},  1.0) & make_hs({0.0, 1.0}, -2.0); // [1,2)
		auto s3 = make_hs({ 0.0,-1.0},  2.0) & make_hs({0.0, 1.0}, -3.0); // [2,3)
		auto x  = s1 | s2 | s3;

		auto n = normal_form(x);
		std::vector<hsb> clauses;
		collect_clauses(n, clauses);
		for (size_t i = 0; i < clauses.size(); ++i)
			for (size_t j = i + 1; j < clauses.size(); ++j)
				CHECK(is_hsb_zero(clauses[i] & clauses[j]));
	}

} // TEST_SUITE disjointness

// =============================================================================
// TEST SUITE: normalize_hsb — output structure
// =============================================================================

TEST_SUITE("hsb_normalizer — output structure") {

	TEST_CASE("non-trivial output has no negation nodes") {
		auto h = make_hs({1.0}, -5.0);
		auto n = normal_form(h);
		if (n.root_kind() != hsb::kind::bot && n.root_kind() != hsb::kind::top)
			CHECK(!has_negation(n));
	}

	TEST_CASE("2D conjunction output has no negation nodes") {
		auto x = make_hs({1.0, 0.0}, -4.0) & make_hs({0.0, 1.0}, -4.0);
		auto n = normal_form(x);
		CHECK(!has_negation(n));
	}

	TEST_CASE("complement of halfspace output has no negation nodes") {
		auto h = make_hs({1.0, 0.0}, -3.0);
		auto n = normal_form(~h);
		if (n.root_kind() != hsb::kind::bot && n.root_kind() != hsb::kind::top)
			CHECK(!has_negation(n));
	}

	TEST_CASE("L-shape output has exactly two clauses") {
		auto xs0_ge_0 = make_hs({-1.0, 0.0},  0.0);
		auto xs0_lt_1 = make_hs({ 1.0, 0.0}, -1.0);
		auto xs0_lt_2 = make_hs({ 1.0, 0.0}, -2.0);
		auto xs1_ge_0 = make_hs({ 0.0,-1.0},  0.0);
		auto xs1_lt_1 = make_hs({ 0.0, 1.0}, -1.0);
		auto xs1_ge_1 = make_hs({ 0.0,-1.0},  1.0);
		auto xs1_lt_2 = make_hs({ 0.0, 1.0}, -2.0);

		auto lshape = (xs0_ge_0 & xs0_lt_2 & xs1_ge_0 & xs1_lt_1)
		            | (xs0_ge_0 & xs0_lt_1 & xs1_ge_1 & xs1_lt_2);

		auto n = normal_form(lshape);
		std::vector<hsb> clauses;
		collect_clauses(n, clauses);
		CHECK(clauses.size() == 2);
	}

	TEST_CASE("single halfspace normalizes to a single clause") {
		auto h = make_hs({1.0}, -5.0);
		auto n = normal_form(h);
		std::vector<hsb> clauses;
		collect_clauses(n, clauses);
		CHECK(clauses.size() == 1);
	}

} // TEST_SUITE output-structure

// =============================================================================
// TEST SUITE: normalize_hsb — multi-dimensional
// =============================================================================

TEST_SUITE("hsb_normalizer — multi-dimensional inputs") {

	TEST_CASE("2D scaled halfspace normalizes canonically") {
		// 2*x[0] + 4*x[1] - 8 < 0  ==  x[0] + 2*x[1] - 4 < 0
		// Both represent the same open halfspace.
		auto h1 = make_hs({2.0, 4.0}, -8.0);
		auto h2 = make_hs({1.0, 2.0}, -4.0);
		CHECK(normal_form(h1) == normal_form(h2));
	}

	TEST_CASE("2D conjunction with scaled halfspaces normalizes canonically") {
		auto a1 = make_hs({2.0, 0.0}, -6.0);  // 2*x[0] < 6 ≡ x[0] < 3
		auto a2 = make_hs({1.0, 0.0}, -3.0);  // x[0] < 3
		auto b  = make_hs({0.0, 1.0}, -4.0);
		CHECK(normal_form(a1 & b) == normal_form(a2 & b));
	}

	TEST_CASE("3D box: normalize gives semantically equivalent region") {
		auto x = make_hs({ 1.0, 0.0, 0.0}, -5.0)
		       & make_hs({-1.0, 0.0, 0.0},  0.0)
		       & make_hs({ 0.0, 1.0, 0.0}, -5.0)
		       & make_hs({ 0.0,-1.0, 0.0},  0.0)
		       & make_hs({ 0.0, 0.0, 1.0}, -5.0)
		       & make_hs({ 0.0, 0.0,-1.0},  0.0);
		auto n = normal_form(x);
		CHECK(!is_hsb_zero(n));
		CHECK(is_hsb_zero(n ^ x));
	}

	TEST_CASE("3D: idempotent") {
		auto x  = make_hs({1.0, 0.0, 0.0}, -5.0) & make_hs({0.0, 1.0, 0.0}, -3.0);
		auto n1 = normal_form(x);
		auto n2 = normal_form(n1);
		CHECK(n1 == n2);
	}

	TEST_CASE("2D: non-axis-aligned halfspace normalizes correctly") {
		// x[0] + x[1] < 5  (diagonal halfspace)
		auto h = make_hs({1.0, 1.0}, -5.0);
		auto n = normal_form(h);
		CHECK(!is_hsb_zero(n));
		CHECK(is_hsb_zero(n ^ h));
	}

	TEST_CASE("2D: scaled diagonal halfspace normalizes to same as unit") {
		// 3*(x[0]+x[1]) < 15  ≡  x[0]+x[1] < 5
		auto h_scaled = make_hs({3.0, 3.0}, -15.0);
		auto h_unit   = make_hs({1.0, 1.0}, -5.0);
		CHECK(normal_form(h_scaled) == normal_form(h_unit));
	}

} // TEST_SUITE multi-dimensional

// =============================================================================
// TEST SUITE: normalize_hsb — boundary cells
// =============================================================================

// Whether @p p lies in the region of @p f.
static bool member(const hsb& f, const std::vector<idni::tau_lang::hsb_rational>& p) {
	switch (f.root_kind()) {
	case hsb::kind::bot: return false;
	case hsb::kind::top: return true;
	case hsb::kind::halfspace: return f.root_halfspace().contains(p);
	case hsb::kind::not_: return !member(f.inner(), p);
	case hsb::kind::and_: return member(f.lhs(), p) && member(f.rhs(), p);
	case hsb::kind::or_: return member(f.lhs(), p) || member(f.rhs(), p);
	}
	return false;
}

// normalize_hsb keeps every point of @p x, boundary points included, adds
// none, and keeps no empty cell.
static void check_boundary_preserved(const hsb& x) {
	auto n = normal_form(x);
	CHECK(is_hsb_zero(n ^ x));
	const std::string coords[] = { "-2", "-1", "-1/2", "0", "1/2", "1", "2" };
	for (const auto& a : coords)
		for (const auto& b : coords) {
			std::vector<idni::tau_lang::hsb_rational> p{
				exact_text(a.c_str()), exact_text(b.c_str()) };
			CAPTURE(a); CAPTURE(b);
			CHECK(member(n, p) == member(x, p));
		}
	std::vector<hsb> clauses;
	collect_clauses(n, clauses);
	for (const auto& c : clauses) CHECK_FALSE(is_hsb_zero(c));
}

// The interval constraints of the decomposition solve each halfspace for its
// highest-indexed variable; a normal such as (1, 1) has its strictness set by
// the sign of the lowest-indexed one, so the cells meeting on such a boundary
// are where the two readings could part.
TEST_SUITE("hsb_normalizer — boundary cells") {

	// x[1] >= -x[0] && x[1] <= x[0]: both non-strict, the wedge holds its
	// apex (0, 0) and both edges
	TEST_CASE("closed wedge keeps its apex and edges") {
		check_boundary_preserved(
			make_hs({-1.0, -1.0}, 0.0) & make_hs({-1.0, 1.0}, 0.0));
	}

	// The boundaries -x[0] and x[0] of x[1] cross at 0 and swap order there,
	// so each side of the crossing needs its own cells.
	//
	// x[1] < -x[0] && x[1] > x[0]: both strict, no edge point
	TEST_CASE("open wedge keeps no edge point") {
		check_boundary_preserved(
			make_hs({1.0, 1.0}, 0.0) & make_hs({1.0, -1.0}, 0.0));
	}

	// x[1] < -x[0] && x[1] <= x[0]: one strict, one non-strict edge
	TEST_CASE("half-open wedge keeps one edge") {
		check_boundary_preserved(
			make_hs({1.0, 1.0}, 0.0) & make_hs({-1.0, 1.0}, 0.0));
	}

	TEST_CASE("union and complement of wedges") {
		auto closed = make_hs({-1.0, -1.0}, 0.0) & make_hs({-1.0, 1.0}, 0.0);
		auto open = make_hs({1.0, 1.0}, 0.0) & make_hs({1.0, -1.0}, 0.0);
		check_boundary_preserved(closed | open);
		check_boundary_preserved(~closed);
		check_boundary_preserved(~(closed | open));
	}

	// x[1] >= -x[0] && x[1] < 1 - x[0] && x[0] >= 0: a band between two
	// parallel (1, 1) boundaries
	TEST_CASE("band between parallel boundaries") {
		check_boundary_preserved(make_hs({-1.0, -1.0}, 0.0)
			& make_hs({1.0, 1.0}, -1.0) & make_hs({-1.0, 0.0}, 0.0));
	}

} // TEST_SUITE boundary cells

// =============================================================================
// TEST SUITE: normalize_hsb — crossing boundaries
// =============================================================================

// The points of {-2, -1, -1/2, 0, 1/2, 1, 2}^dim, on and between the
// boundaries of small integer halfspaces.
static std::vector<std::vector<idni::tau_lang::hsb_rational>> grid(size_t dim) {
	const char* coords[] = { "-2", "-1", "-1/2", "0", "1/2", "1", "2" };
	std::vector<std::vector<idni::tau_lang::hsb_rational>> pts{ {} };
	for (size_t d = 0; d < dim; ++d) {
		std::vector<std::vector<idni::tau_lang::hsb_rational>> next;
		for (auto& p : pts)
			for (auto c : coords) {
				auto q = p;
				q.push_back(exact_text(c));
				next.push_back(std::move(q));
			}
		pts = std::move(next);
	}
	return pts;
}

// normalize_hsb gives the region of @p x, checked exactly through LRA and on
// the points of grid(dim), in disjoint nonempty clauses.
static void check_same_region(const hsb& x, size_t dim) {
	auto n = normal_form(x);
	CHECK(is_hsb_zero(n ^ x));
	size_t wrong = 0;
	for (const auto& p : grid(dim))
		if (member(n, p) != member(x, p)) ++wrong;
	CHECK(wrong == 0);
	if (n.root_kind() == hsb::kind::bot) return;
	std::vector<hsb> clauses;
	collect_clauses(n, clauses);
	for (size_t i = 0; i < clauses.size(); ++i) {
		CHECK_FALSE(is_hsb_zero(clauses[i]));
		for (size_t j = i + 1; j < clauses.size(); ++j)
			CHECK(is_hsb_zero(clauses[i] & clauses[j]));
	}
}

// A random formula over halfspaces with coefficients and bias in [-2, 2].
static hsb random_formula(std::mt19937& rng, size_t dim, int depth) {
	std::uniform_int_distribution<int> coef(-2, 2), op(0, 3);
	if (depth == 0 || op(rng) == 0) {
		std::vector<double> w(dim);
		bool nonzero = false;
		while (!nonzero)
			for (auto& c : w) {
				int v = coef(rng);
				c = v;
				nonzero |= v != 0;
			}
		return make_hs(w, coef(rng));
	}
	switch (op(rng)) {
	case 1: return random_formula(rng, dim, depth - 1)
		& random_formula(rng, dim, depth - 1);
	case 2: return random_formula(rng, dim, depth - 1)
		| random_formula(rng, dim, depth - 1);
	default: return ~random_formula(rng, dim, depth - 1);
	}
}

TEST_SUITE("hsb_normalizer — crossing boundaries") {

	// x[1] < -x[0] && x[1] > x[0]: (-2, -1) lies in the wedge
	TEST_CASE("wedge left of the crossing keeps its points") {
		auto x = make_hs({1.0, 1.0}, 0.0) & make_hs({1.0, -1.0}, 0.0);
		auto n = normal_form(x);
		std::vector<idni::tau_lang::hsb_rational> p{
			exact_text("-2"), exact_text("-1") };
		CHECK(member(n, p));
		check_same_region(x, 2);
	}

	// three boundaries of x[1] crossing pairwise at different x[0]
	TEST_CASE("triangle of three crossing boundaries") {
		auto x = make_hs({-1.0, -1.0}, 0.0)   // x[1] >= -x[0]
		       & make_hs({-1.0, 1.0}, 0.0)    // x[1] <= x[0]
		       & make_hs({1.0, 2.0}, -2.0);   // x[1] < 1 - x[0]/2
		check_same_region(x, 2);
		check_same_region(~x, 2);
	}

	// x[2] between two planes crossing along x[0] = x[1]
	TEST_CASE("3D wedge between crossing planes") {
		auto x = make_hs({1.0, 0.0, -1.0}, 0.0)   // x[2] > x[0]
		       & make_hs({0.0, -1.0, 1.0}, 0.0)   // x[2] <= x[1]
		       & make_hs({0.0, 0.0, 1.0}, -1.0);  // x[2] < 1
		check_same_region(x, 3);
		check_same_region(~x, 3);
	}

	TEST_CASE("random 2D formulas keep their region") {
		std::mt19937 rng(20261028);
		for (int t = 0; t < 40; ++t) {
			auto x = random_formula(rng, 2, 3);
			CAPTURE(t);
			check_same_region(x, 2);
		}
	}

	TEST_CASE("random 3D formulas keep their region") {
		std::mt19937 rng(28102026);
		for (int t = 0; t < 15; ++t) {
			auto x = random_formula(rng, 3, 2);
			CAPTURE(t);
			check_same_region(x, 3);
		}
	}

} // TEST_SUITE crossing boundaries
