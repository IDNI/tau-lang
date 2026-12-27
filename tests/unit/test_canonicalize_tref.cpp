// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"

// ── matches_tree_mod_and_or / canonicalize_tref ──────────────────────────────
//
// Exercises the tree-based comparison in test_helpers.h that replaced the
// enumerated-string-orderings in test_tau_bdd.cpp,
// test_integration-heuristics-simplify_using_equality.cpp and
// test_integration-heuristics-syntactic_path_simplification.cpp. The
// negative cases are the point of this suite: a canonicalizer that
// collapses everything to the same key would make every positive case
// below pass too.

TEST_SUITE("matches_tree_mod_and_or") {

	TEST_CASE("identical formula matches") {
		tref fm = tau::get("x = 0 || y = 0", parse_wff()).value_or(nullptr);
		CHECK(matches_wff_mod_and_or(fm, "x = 0 || y = 0"));
	}

	TEST_CASE("top-level OR operands reordered still match") {
		tref fm = tau::get("x = 0 || y = 0", parse_wff()).value_or(nullptr);
		CHECK(matches_wff_mod_and_or(fm, "y = 0 || x = 0"));
	}

	TEST_CASE("top-level AND operands reordered still match") {
		tref fm = tau::get("x = 0 && y = 0", parse_wff()).value_or(nullptr);
		CHECK(matches_wff_mod_and_or(fm, "y = 0 && x = 0"));
	}

	TEST_CASE("AND/OR reordered at two nesting levels still match") {
		tref fm = tau::get(
			"x = 0 && (y = 0 || z = 0) || w = 0", parse_wff()).value_or(nullptr);
		CHECK(matches_wff_mod_and_or(fm,
			"w = 0 || (z = 0 || y = 0) && x = 0"));
	}

	TEST_CASE("undelimited bf_and juxtaposition reordered still matches") {
		tref fm = tau::get("xy", parse_bf()).value_or(nullptr);
		CHECK(matches_bf_mod_and_or(fm, "yx"));
	}

	TEST_CASE("undelimited bf_and reordered inside bf_or still matches") {
		tref fm = tau::get("xy|zk", parse_bf()).value_or(nullptr);
		CHECK(matches_bf_mod_and_or(fm, "kz|yx"));
	}

	// ── negative controls ────────────────────────────────────────────────
	// Prove the helper rejects genuinely different formulas, not just that
	// it accepts reordered ones -- a canonicalizer that always returns the
	// same key would pass every case above vacuously.

	TEST_CASE("negative: different OR operand does not match") {
		tref fm = tau::get("x = 0 || y = 0", parse_wff()).value_or(nullptr);
		CHECK_FALSE(matches_wff_mod_and_or(fm, "x = 0 || z = 0"));
	}

	TEST_CASE("negative: different AND operand does not match") {
		tref fm = tau::get("x = 0 && y = 0", parse_wff()).value_or(nullptr);
		CHECK_FALSE(matches_wff_mod_and_or(fm, "x = 0 && z = 0"));
	}

	TEST_CASE("negative: different nesting (associativity) does not match") {
		// (x=0 && y=0) || z=0 is not the same formula as x=0 && (y=0 ||
		// z=0), despite sharing every atom and connective -- the
		// canonicalizer must not conflate genuinely different structure.
		tref fm = tau::get("(x = 0 && y = 0) || z = 0", parse_wff()).value_or(nullptr);
		CHECK_FALSE(matches_wff_mod_and_or(fm,
			"x = 0 && (y = 0 || z = 0)"));
	}

	TEST_CASE("negative: a nested chain of the other connective does not"
		" splice in")
	{
		// Unlike the associativity case, the top connectives agree here,
		// so only the inner chains tell the two formulas apart.
		tref fm = tau::get("(x = 0 && y = 0) || (z = 0 && w = 0)",
			parse_wff()).value_or(nullptr);
		CHECK_FALSE(matches_wff_mod_and_or(fm,
			"x = 0 || y = 0 || z = 0 || w = 0"));
		CHECK(matches_wff_mod_and_or(fm,
			"(w = 0 && z = 0) || (y = 0 && x = 0)"));
	}

	TEST_CASE("negative: a nested bf_and chain does not splice into"
		" bf_or")
	{
		tref fm = tau::get("xy|zw", parse_bf()).value_or(nullptr);
		CHECK_FALSE(matches_bf_mod_and_or(fm, "x|y|z|w"));
		CHECK(matches_bf_mod_and_or(fm, "wz|yx"));
	}

	TEST_CASE("equality between two plain variables ignores orientation") {
		// Both operands fall into term_comp's same, final category (a
		// plain variable, neither io nor an uninterpreted constant), so
		// their order is a content-hash tie-break (subtree_less), not
		// canonical. "x = y" and "y = x" are the same case, not two.
		tref fm = tau::get("x = y", parse_wff()).value_or(nullptr);
		CHECK(matches_wff_mod_and_or(fm, "y = x"));
	}

	TEST_CASE("negative: equality across term_comp categories keeps"
		" orientation")
	{
		// An output stream variable and an input stream variable are
		// different term_comp categories with a documented priority
		// order, so this orientation is meant to be canonical --
		// swapping it is a real bug, not noise, and must still fail.
		// Built through get_nso_rr rather than parse_wff() directly: a
		// bare parse leaves io_var's data field (which is_input_variable/
		// is_output_variable key off) unset, so both operands would read
		// as plain variables and the test would pass vacuously.
		tref fm = get_nso_rr("o1[t] = i1[t].").value().main->get();
		tref exp = get_nso_rr("i1[t] = o1[t].").value().main->get();
		CHECK_FALSE(matches_tree_mod_and_or(fm, exp));
	}

	TEST_CASE("negative: undelimited bf_and with a different operand"
		" does not match")
	{
		tref fm = tau::get("xy", parse_bf()).value_or(nullptr);
		CHECK_FALSE(matches_bf_mod_and_or(fm, "xz"));
	}

	TEST_CASE("negative: extra operand does not match") {
		tref fm = tau::get("x = 0 || y = 0", parse_wff()).value_or(nullptr);
		CHECK_FALSE(matches_wff_mod_and_or(fm, "x = 0 || y = 0 || z = 0"));
	}

	// ── nesting across connectives ──────────────────────────────────────
	// An operand of the same connective splices in (associativity); one of
	// the other connective keeps its own place, so the pairs below differ.

	TEST_CASE("negative: a disjunction under a conjunction is no conjunct list") {
		tref fm = tau::get("x = 0 && (y = 0 || z = 0)", parse_wff()).value_or(nullptr);
		CHECK_FALSE(matches_wff_mod_and_or(fm, "x = 0 && y = 0 && z = 0"));
	}

	TEST_CASE("negative: a conjunction under a disjunction is no disjunct list") {
		tref fm = tau::get("(x = 0 && y = 0) || z = 0", parse_wff()).value_or(nullptr);
		CHECK_FALSE(matches_wff_mod_and_or(fm, "x = 0 || y = 0 || z = 0"));
	}

	TEST_CASE("negative: exclusive or does not match its complement") {
		tref fm = tau::get("(x = 0 && y != 0) || (x != 0 && y = 0)",
			parse_wff()).value_or(nullptr);
		CHECK_FALSE(matches_wff_mod_and_or(fm,
			"(x = 0 && y = 0) || (x != 0 && y != 0)"));
	}

	TEST_CASE("negative: a bf or under a bf and is no product of three") {
		tref fm = tau::get("x & (y | z)", parse_bf()).value_or(nullptr);
		CHECK_FALSE(matches_bf_mod_and_or(fm, "x & y & z"));
	}

	TEST_CASE("a nested chain of the same connective still matches") {
		tref fm = tau::get("(x = 0 && y = 0) && z = 0", parse_wff()).value_or(nullptr);
		CHECK(matches_wff_mod_and_or(fm, "x = 0 && (y = 0 && z = 0)"));
		tref bf = tau::get("x & (y & z)", parse_bf()).value_or(nullptr);
		CHECK(matches_bf_mod_and_or(bf, "(x & y) & z"));
	}

	// ── the identity of a node ──────────────────────────────────────────
	// A node is compared as the tree identifies it: its type and the
	// direction of a stream count.

#ifdef TAU_PACK_HAS_BA_BV
	TEST_CASE("negative: the same formula over another width does not match") {
		tref fm = tau::get("x:bv[8] = 0", parse_wff()).value_or(nullptr);
		CHECK(matches_wff_mod_and_or(fm, "x:bv[8] = 0"));
		CHECK_FALSE(matches_wff_mod_and_or(fm, "x:bv[16] = 0"));
	}

	TEST_CASE("negative: the same formula over another algebra does not match") {
		tref fm = tau::get("x:sbf = 0", parse_wff()).value_or(nullptr);
		CHECK(matches_wff_mod_and_or(fm, "x:sbf = 0"));
		CHECK_FALSE(matches_wff_mod_and_or(fm, "x:bv[8] = 0"));
	}
#endif

	TEST_CASE("negative: an output does not match the same stream read as an input") {
		tref out = get_nso_rr("o1[t] = 0.").value().main->get();
		auto as_input = [](tref n) {
			const auto& t = tau::get(n);
			return t.is(tau::io_var)
				? t.replace_value(t.value.replace_data(1)) : n;
		};
		tref in = pre_order<node_t>(out).apply_unique(as_input);
		REQUIRE(in != out);
		CHECK_FALSE(matches_tree_mod_and_or(out, in));
	}

	TEST_CASE("a stream parsed bare matches the resolved stream it names") {
		// a bare parse leaves the direction unset; the name gives it
		tref fm = get_nso_rr("o1[t] = 0.").value().main->get();
		const std::string printed = tau::get(fm).to_str();
		CHECK(matches_wff_mod_and_or(fm, printed.c_str()));
	}

	// ── what a failed comparison prints ─────────────────────────────────
	// doctest prints the result of a comparison when its check fails: the
	// actual formula, the expected one and both keys.

	TEST_CASE("a mismatch prints the actual formula and the expected one") {
		tref fm = tau::get("x = 0 || y = 0", parse_wff()).value_or(nullptr);
		auto m = matches_wff_mod_and_or(fm, "x = 0 || z = 0");
		CHECK_FALSE(m);
		std::ostringstream os;
		os << m;
		const std::string text = os.str();
		CAPTURE(text);
		const size_t actual = text.find("actual:");
		const size_t expected = text.find("expected:");
		REQUIRE(actual != std::string::npos);
		REQUIRE(expected != std::string::npos);
		CHECK(text.find("y = 0", actual) < expected);
		CHECK(text.find("z = 0", expected) != std::string::npos);
		CHECK(text.find("key of the actual:") != std::string::npos);
		CHECK(text.find("key of the expected:") != std::string::npos);
	}
}
