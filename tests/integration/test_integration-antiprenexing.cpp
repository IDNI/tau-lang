// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The elimination of quantifiers over data: what is left of a formula when a
// run of binders is gone, asked of the normalization.

#include "test_answers.h"

TEST_SUITE("AntiPrenexBlockPipeline") {
	// The elimination of quantifiers through the full normalize pipeline
	// (normalize_non_temp). Single-level quantifiers:
	TEST_CASE("ex_all_single: ex x all y xy=0 → T") {
		// ∃x. ∀y. xy=0 : pick x=0, then 0·y=0 for all y
		CHECK( normalize_and_check("ex x all y xy = 0.", tau::wff_t) );
	}
	TEST_CASE("all_ex_single: all x ex y xy=0 → T") {
		// ∀x. ∃y. xy=0 : pick y=0, then x·0=0 for any x
		CHECK( normalize_and_check("all x ex y xy = 0.", tau::wff_t) );
	}
	TEST_CASE("ex_all_neg: ex x all y xy!=0 → F") {
		// ∃x. ∀y. xy≠0 : for any x, pick y=0 → x·0=0, contradiction
		CHECK( normalize_and_check("ex x all y xy != 0.", tau::wff_f) );
	}
	TEST_CASE("all_ex_neg: all x ex y xy!=0 → F") {
		// ∀x. ∃y. xy≠0 : for x=0, need y s.t. 0≠0, impossible
		CHECK( normalize_and_check("all x ex y xy != 0.", tau::wff_f) );
	}
	// Two-level quantifier alternation:
	TEST_CASE("all_ex_all: all x ex y all z xyz=0 → T") {
		// pick y=0: x·0·z=0 for all x,z
		CHECK( normalize_and_check("all x ex y all z xyz = 0.", tau::wff_t) );
	}
	TEST_CASE("ex_all_ex: ex x all y ex z xyz!=0 → F") {
		// for x=0: 0·y·z=0 for all y,z, so can never be ≠0
		CHECK( normalize_and_check("ex x all y ex z xyz != 0.", tau::wff_f) );
	}
	// Mixed with disjunction/conjunction (exercises B11/B12/B13):
	TEST_CASE("ex_all_disjunction: ex x all y (xy=0 || x'y=0) → T") {
		// ∃x=0: 0·y=0 for all y ✓ (disjunct 1 satisfied)
		CHECK( normalize_and_check("ex x all y (xy = 0 || x'y = 0).", tau::wff_t) );
	}
	TEST_CASE("all_ex_conjunction: all x ex y (xy=0 && x'y=0) → T") {
		// pick y=0: x·0=0 and x'·0=0 for any x ✓
		CHECK( normalize_and_check("all x ex y (xy = 0 && x'y = 0).", tau::wff_t) );
	}
	// subs_elim path: ex x (x=t && phi(x)) → phi(t)
	TEST_CASE("subs_elim: ex x (xy=0 && x=w) → wy=0") {
		// x:=w gives wy=0.
		CHECK( normalize_and_check_mod_and_or(
			"ex x (xy = 0 && x = w).", "wy = 0") );
	}
	TEST_CASE("subs_elim: ex x (x=w) → T") {
		// After substitution the body reduces to T.
		CHECK( normalize_and_check("ex x (x = w).", tau::wff_t) );
	}
	// An equation that gives x under an `||`: x:=w makes it true.
	TEST_CASE("an equation under a disjunction: ex x (x=w || z=0) → T") {
		CHECK( normalize_and_check("ex x (x = w || z = 0).", tau::wff_t) );
	}
	// Regression tests: a BV-typed atom unrelated to the (non-BV) block
	// variable must not be dropped/mishandled.
#ifdef TAU_PACK_HAS_BA_BV
	TEST_CASE("bv atom alongside block var: ex x ((xy=0||Z=3) && xw=0) -> T") {
		// x = 0 makes both xy = 0 and xw = 0 true regardless of y, w, Z:
		// tautology, independently of how the unrelated Z:bv[8] atom is
		// handled.
		CHECK( normalize_and_check(
			"ex x ((xy = 0 || Z:bv[8] = { 3 }:bv[8]) && xw = 0).",
			tau::wff_t) );
	}
	TEST_CASE("bv atom survives block elimination: contradicts outer Z != 3") {
		// The BV constraint Z = 3 pulled inside the block must still
		// propagate out intact; ANDed with Z != 3 outside, the whole
		// formula is unsatisfiable.
		CHECK( normalize_and_check(
			"(ex x (xy = 0 && xw = 0 && Z:bv[8] = { 3 }:bv[8])) "
			"&& Z:bv[8] != { 3 }:bv[8].",
			tau::wff_f) );
	}
#endif // TAU_PACK_HAS_BA_BV
}

// A formula and what is left of it, worked out by hand and asked as an
// equivalence for all values.
TEST_SUITE("answers of eliminations") {

	TEST_CASE("one binder over several atoms") {
		check_answers({
			{ "T", "all y, w (ex x (x&y = 0 || x&w = 0))" },
			{ "T", "all y, w, z, k ((ex x (z = 0 && (x&y = 0 || x&w = 0) && x&k != 0)) "
				"<-> (z = 0 && (k&y' != 0 || k&w' != 0)))" },
			{ "T", "all y, w, z ((ex x (z = 0 && (x&y = 0 || x&w = 0))) <-> (z = 0))" },
			{ "T", "all y, w, z ((ex x (z = 0 && (x&y != 0 || x&w != 0))) <-> (z = 0 "
				"&& (y != 0 || w != 0)))" },
			{ "T", "all y, w, z, k ((ex x (z = 0 && (x&y = 0 || x&w = 0) && x&k = 0)) "
				"<-> (z = 0))" },
			{ "T", "all y ((ex x (x&y != 0)) <-> (y != 0))" },
			{ "T", "all y, w ((ex x (x&y != 0 && x&w != 0)) <-> (y != 0 && w != 0))" },
			{ "T", "all y, w ((ex x (x&y != 0 || x&w != 0)) <-> (y != 0 || w != 0))" },
			{ "T", "all y, w ((ex x (x&y = 0 && x&w != 0)) <-> (w&y' != 0))" },
			{ "T", "all y, w, z (ex x ((x&y = 0 || x&w = 0) && x&z = 0))" },
			{ "T", "all y, w, z ((ex x ((x&y = 0 || w = 0) && z = 0)) <-> (z = 0))" },
			{ "T", "all y, w, z ((ex x ((x&y = 0 || x&w = 0) && x&z != 0)) <-> (z&y' != 0 "
				"|| z&w' != 0))" },
			{ "T", "all y, v, k ((ex x ((x&y = 0 || v = 0) && x&k != 0)) <-> (k&y' != 0 "
				"|| v = 0 && k != 0))" },
			{ "T", "all y, w, v ((ex x ((x&w = 0 || v = 0) && x&y != 0)) <-> (y&w' != 0 "
				"|| v = 0 && y != 0))" },
			{ "T", "all y, z, k ((ex x (((x|y)&x'&y' = 0 || x&k = 0) && z = 0)) "
				"<-> (z = 0))" },
			{ "T", "all y, z, k ((ex x (((x|y')|(x'|y) = 0 || x&k = 0) && z = 0)) "
				"<-> (z = 0))" },
			{ "F", "ex x (x = 0 && x' = 0)" },
			{ "T", "all y, v, w ((ex x ((!(x = y) || v = 0) && !(x < w))) <-> (!(y = 1 "
				"&& w = 1 && v != 0)))" },
			{ "T", "all z, w ((ex x ex y ((x ^ y = 0 || z = 0) && x&w != 0)) <-> (w != 0))" },
			{ "T", "all y, z, w ((ex x ((x ^ y = 0 || z = 0) && x&w != 0)) <-> (y&w != 0 "
				"|| z = 0 && w != 0))" },
			{ "T", "all a, b, c, d, e, f, g, h (ex x ((x&a = 0 || x&b != 0) && (x&c = 0 "
				"|| x&d != 0) && (x&e = 0 || x&f != 0) && (x&g = 0 "
				"|| x&h != 0)))" },
			{ "T", "all y, w, z, k ((ex x (z = 0 && (x&y != 0 || (x&w = 0 && x&k != 0)))) "
				"<-> (z = 0 && (y != 0 || k&w' != 0)))" },
			{ "T", "all y, z, w, k ((ex x ((x&y = 0 || x&w = 0) && x&z != 0 && (x&z = 0 "
				"|| x&k = 0))) <-> (z&y'&k' != 0 || z&w'&k' != 0))" },
			{ "T", "all y, z, k ((ex x ((x < z || x&y = 0) && x&k != 0)) <-> (z&k != 0 "
				"|| k&y' != 0))" },
			{ "T", "ex x ex y (x&y = 0 && y&x = 0 && !(x|y = 0) && !(x = y))" },
			{ "T", "all y, z, w, k ((ex x (((x&y&z = 0 && x&w = 0 && x&k != 0) || w = 0 "
				"|| x&y&z != 0) && x&y = 0)) <-> (w = 0 || k&y'&w' != 0))" },
			{ "T", "all y, z, w, k ((all x (((x&y&z = 0 && x&w = 0 && x&k = 0) || w = 0 "
				"|| x&y&z != 0) && x&y = 0)) <-> (y = 0 && w = 0))" },
			{ "T", "all y, w, z, k ((ex x ((x&y = 0 || x&w = 0) && !(x&z = 0) && (x&z = 0 "
				"|| x&k = 0))) <-> (z&y'&k' != 0 || z&w'&k' != 0))" },
			{ "T", "all b ((ex x (x < b)) <-> b != 0)" },
			{ "T", "all a, b ((ex x (x&a = 0 && x < b)) <-> b != 0)" },
			{ "T", "all y, w ((ex x (x&y != 0 && !(x < w))) <-> y != 0)" },
			{ "T", "all y ((ex x (x&y != 0 && (ex z (x&z = 0)))) <-> y != 0)" },
			{ "T", "all a, b ((ex x (a = 0 || x&b != 0)) <-> (a = 0 || b != 0))" },
			{ "T", "all a, b (ex x (a != 0 || x&b = 0))" },
			{ "T", "all a, b, c, d, e, f, g, h, i (ex x ((x&a = 0 || x&b = 0 || x&c = 0) "
				"&& (x&d = 0 || x&e = 0 || x&f = 0) && (x&g = 0 || x&h = 0 "
				"|| x&i = 0)))" },
			{ "T", "all y ((ex x (x ^ y = 0)) && (ex x (x'&y | x&y' = 0)))" },
			{ "F", "ex y ex x ((x|y')|(x'|y) = 0)" },
		});
	}

	TEST_CASE("several binders") {
		check_answers({
			{ "T", "all y, w ((ex x (x&y = 0 && x = w)) <-> (w&y = 0))" },
			{ "T", "all w (ex x (x = w))" },
			{ "T", "all x (x = 0 || x != 0)" },
			{ "F", "ex y all x x&y != 0" },
			{ "T", "all y, w, z ((ex x (x&y = 0 && w&z = 0)) <-> (w&z = 0))" },
			{ "T", "all w, z (ex x (x = w || z = 0))" },
			{ "T", "all c, z, w (ex x ex y ((x = c || z = 0) && (y&z = 0 || y&w = 0)))" },
			{ "F", "ex c all a ex b (a&b = 0 && b&c != 0)" },
			{ "F", "ex y ex x ((x|y)&x'&y' != 0)" },
			{ "T", "ex a all b ex c (a&b = 0 || c = 0)" },
			{ "T", "all w (ex x ex y (((x|y')&(x'|y') = 0 || w = 0) && x&y != 0))" },
			{ "F", "ex x ex y ((y|y')&x = 0 && x&y != 0)" },
			{ "T", "all w ((ex x ex y (((y|y')&x = 0 || w = 0) && x&y != 0)) <-> (w = 0))" },
			{ "T", "all w ((ex x ex y ((y|y')&w = 0 && x&y != 0)) <-> (w = 0))" },
			{ "F", "ex z ex x ex y ((y|y')&(x|z) = 0 && x&y != 0)" },
			{ "F", "ex x ex y ex z ((z|z')&(x&y) = 0 && x&y != 0)" },
			{ "T", "all a, b, c, d (ex x, y, z ((x&a = 0 || y&b = 0) && (z&c = 0 "
				"|| x&d = 0)))" },
			{ "T", "all a ((ex q (!(q = 0) && (a&q = 0 || q = 0))) <-> (a' != 0))" },
			{ "T", "all a, s ((ex q (!(q = 0) && (a&q = 0 || q = 0) && (!(q = a) "
				"|| !(s' = 0) || a&q = q || !(q = 0)) && (!(a' = 0) "
				"|| !(s' = 0) || a&q = a || a = q || !(q = 0)) && (!(a&q = q) "
				"|| !(s' = 0) || q = a || a&q = 0 || q = 0))) <-> (a' != 0))" },
			{ "T", "all a, b ((ex x (x&a = 0 && !(x&b = 0))) <-> (b&a' != 0))" },
			{ "T", "all a, b ((ex x, y (x&y&a = 0 && !(x&y&b = 0))) <-> (b&a' != 0))" },
			{ "T", "all a, w ((ex x (x&a = 0 && w = 0)) <-> (w = 0))" },
			{ "T", "all w ex x, y (x&w = 0 && y&w = 0)" },
		});
	}

	// The equation is under every connective, also negated, and beside parts that
	// do not read the variable.
	TEST_CASE("a variable that an equation gives") {
		check_answers({
			{ "T", "all c, d, e ((ex a (a = c && d = e)) <-> (d = e))" },
			{ "T", "all c, d ((ex a (c = d)) <-> (c = d))" },
			{ "T", "all c, d ((ex a (a = c && a = d)) <-> (c = d))" },
			{ "T", "all c (ex a (a&c = 0))" },
			{ "T", "all c ((ex a, b (a = b && c = 0)) <-> (c = 0))" },
			{ "T", "all c (ex a (a' = c))" },
			{ "T", "all c, d (ex a (a ^ c = d))" },
			{ "T", "all c, d (ex a (c ^ a = d))" },
			{ "T", "all b, c, e ((ex a (e = 0 && (b = 0 || a = c))) <-> (e = 0))" },
			{ "T", "all b, c (ex a ((a = c) -> (b = 0)))" },
			{ "T", "all b, c (ex a ((a = c) ^^ (b = 0)))" },
			{ "T", "all b, c (ex a ((b = 0) <- (a = c)))" },
			{ "T", "all b, c (ex a ((a = c) <-> (b = 0)))" },
			{ "T", "all b, c, d, e ((ex a ((b = 0) ? (a = c) : (d = e))) <-> (b = 0 "
				"|| d = e))" },
			{ "T", "all c (ex a (a != c))" },
			{ "T", "ex a, b (a = b)" },
			{ "T", "all c, d, e ((ex a (!(a = c) && d = e)) <-> (d = e))" },
			{ "T", "all c, d ((ex a (a = c && !(a = d))) <-> (c != d))" },
			{ "T", "all c ((ex a ((ex y a = y) && c = 0)) <-> (c = 0))" },
		});
	}

	TEST_CASE("only disequations") {
		check_answers({
			{ "T", "all y, z ((all b (b&y = 0 || b&z = 0)) <-> (y = 0 || z = 0))" },
			{ "T", "all y, z, w, u ((ex b (b&y != 0 && b&z != 0 || b&w != 0 && b&u != 0)) "
				"<-> (y != 0 && z != 0 || w != 0 && u != 0))" },
			{ "T", "all x, y, z, w ((ex b ((b&y != 0 || z != 0) && (b&x != 0 || w != 0))) "
				"<-> ((y != 0 || z != 0) && (x != 0 || w != 0)))" },
			{ "T", "all p, q, r, s, t, u, y, z ((ex b ((p != 0 || q != 0) && (r != 0 "
				"|| s != 0) && (t != 0 || u != 0) && (b&y != 0 || b&z != 0))) "
				"<-> ((p != 0 || q != 0) && (r != 0 || s != 0) && (t != 0 "
				"|| u != 0) && (y != 0 || z != 0)))" },
			{ "T", "all y, z ((ex a, b (a&b != 0 && a&y != 0 && b&z != 0)) <-> (y != 0 "
				"&& z != 0))" },
		});
	}

#ifdef TAU_PACK_HAS_BA_BV
	TEST_CASE("a type of two elements") {
		check_answers({
			{ "F", "ex x:bv[1] (x != 0 && x' != 0)" },
			{ "T", "ex x:bv[1] (x != 0)" },
			{ "F", "ex x:bv[1], y:bv[1] (x&y != 0 && x&y' != 0)" },
			{ "T", "ex x:bv[1], y:bv[1] (x&y != 0)" },
		});
	}
#endif // TAU_PACK_HAS_BA_BV

#ifdef TAU_PACK_HAS_BA_QLT
	// Between two fractions there is always another one, and between a and b
	// there is one when a < b.
	TEST_CASE("bounds of a dense order") {
		check_answers({
			{ "T", "ex v:qlt, w:qlt ({0}:qlt < w && w < v && v < {1}:qlt)" },
			{ "F", "ex a:qlt, v:qlt, w:qlt (a < w && w < v && v < a)" },
			{ "T", "all a:qlt, b:qlt ((ex x:qlt (a < x && x < b)) <-> a < b)" },
			{ "T", "ex x:qlt ({1/4}:qlt < x && x < {3/4}:qlt)" },
		});
	}
#endif // TAU_PACK_HAS_BA_QLT
}
