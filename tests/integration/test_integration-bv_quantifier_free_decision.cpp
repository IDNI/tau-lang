// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Quantifier-free decision of bitvector formulas without binders and of closed ones
// whose binders are all of one kind (bv_ba_solver.tmpl.h, on by default). Dropping positive existential
// binders keeps satisfiability, dropping positive universal binders and
// negating the matrix inverts it, so the verdicts with the switch on must
// equal the verdicts without it -- on the shapes it takes and on the shapes it
// must leave alone (both kinds, a binder under a negation).

#include "test_init.h"
#include "test_tau_helpers.h"

#include <cstdio>

namespace {

struct qf_config {
	const bool saved = bv_quantifier_free_decision;
	qf_config(bool on) { bv_quantifier_free_decision = on; }
	~qf_config() { bv_quantifier_free_decision = saved; }
};

std::string norm(const std::string& sample, bool on) {
	qf_config c(on);
	auto wff = parse_wff_or_fail(sample);
	if (!wff) return "parse_error";
	auto r = normalizer<node_t>(wff);
	return r.has_value() ? tau::get(r.value()).to_str() : "normalize_error";
}

// A subset-sum over k guarded contributions: bv[1] selectors s_i, bv[8]
// contributions c_i pinned to v_i or 0 by the selector, and a sum equal to
// `target`. The first selector is forced to 1, so the smallest reachable sum
// is 2 and the largest is 2 + 3 + ... + (k + 1).
std::string subset_sum(size_t k, const std::string& quantifier, unsigned target) {
	std::string vars, body;
	for (size_t i = 0; i < k; ++i) {
		std::string s = "s" + std::to_string(i) + ":bv[1]";
		std::string c = "c" + std::to_string(i) + ":bv[8]";
		vars += (i ? ", " : "") + s + ", " + c;
		char v[8]; std::snprintf(v, sizeof v, "%02x", (unsigned) (2 + i));
		body += "(" + s + " = { #x1 }:bv[1] -> " + c + " = { #x" + v + " }:bv[8]) && ("
			+ s + " = { #x0 }:bv[1] -> " + c + " = { #x00 }:bv[8]) && ";
	}
	std::string sum;
	for (size_t i = 0; i < k; ++i) sum += (i ? " + " : "") + ("c" + std::to_string(i) + ":bv[8]");
	char t[8]; std::snprintf(t, sizeof t, "%02x", target);
	return quantifier + " " + vars + " (" + body + "s0:bv[1] = { #x1 }:bv[1] && "
		+ sum + " = { #x" + t + " }:bv[8])";
}

} // namespace


TEST_SUITE("quantifier-free bitvector decision") {

	// The existential closure of a trace check over bitvector streams, as
	// `is_run_satisfiable_by_steps` builds it: cvc5's quantified logic takes about a
	// second on it, so the bitvector decision must take the quantifier-free path.
	TEST_CASE("on by default: a wide existential closure is decided quantifier-free") {
		CHECK(bv_quantifier_free_decision);
		std::string fm = "ex v5:bv[24], v1:bv[24], v12:bv[8]";
		std::string terms;
		for (size_t j = 1; j <= 16; ++j) {
			std::string k = "k" + std::to_string(j) + ":bv[8]";
			fm += ", " + k;
			terms += (j > 1 ? " || " : "") + ("(v1:bv[24] > { "
				+ std::to_string(1000 * j) + " }:bv[24] && " + k
				+ " != { " + std::to_string(j + 1) + " }:bv[8])");
		}
		fm += " ((v12:bv[8] = { 1 }:bv[8]) ? ((" + terms
			+ ") ? (v5:bv[24] = { 0 }:bv[24]) : (v5:bv[24] = { 1 }:bv[24]))"
			" : (v5:bv[24] = { 1 }:bv[24]))";
		auto wff = parse_wff_or_fail(fm);
		REQUIRE(wff);
		const size_t before = bv_quantifier_free_decisions;
		auto r = bv_formula_sat_status<node_t>(wff).value();
		REQUIRE(r.has_value());
		CHECK(r.value() == bv_sat_status::sat);
		CHECK(bv_quantifier_free_decisions == before + 1);
	}

	// The solver is asked once, and its sat counts.
	TEST_CASE("a formula without quantifiers is its own matrix") {
		const std::string text = "<:a>:bv[24] ^ <:b>:bv[24] = { 5 }:bv[24]"
			" && <:a>:bv[24] > { 9 }:bv[24]";
		// a is b with two of its last three bits turned, so a > 9 asks b > 7
		for (const auto& [asked, status] : {
			std::pair{ text, bv_sat_status::sat },
			std::pair{ text + " && <:b>:bv[24] < { 8 }:bv[24]",
				bv_sat_status::unsat } })
		{
			CAPTURE(asked);
			auto wff = parse_wff_or_fail(asked);
			REQUIRE(wff);
			const size_t before = bv_quantifier_free_decisions;
			auto r = bv_formula_sat_status<node_t>(wff).value();
			REQUIRE(r.has_value());
			CHECK(r.value() == status);
			CHECK(bv_quantifier_free_decisions == before + 1);
		}
	}

	TEST_CASE("existential closure: same verdicts as the quantified path") {
		// target 2: only the forced first contribution -- satisfiable.
		CHECK(norm(subset_sum(6, "ex", 2), true) == "T");
		CHECK(norm(subset_sum(6, "ex", 2), false) == "T");
		// target 255: above the largest reachable sum (2 + ... + 7 = 27).
		CHECK(norm(subset_sum(6, "ex", 255), true) == "F");
		CHECK(norm(subset_sum(6, "ex", 255), false) == "F");
		// target 27: everything on.
		CHECK(norm(subset_sum(6, "ex", 27), true) == "T");
		CHECK(norm(subset_sum(6, "ex", 27), false) == "T");
	}

	TEST_CASE("universal closure: inverted matrix, same verdicts") {
		// Not every assignment sums to 2, and none sums to 255, so both are F.
		CHECK(norm(subset_sum(6, "all", 2), true) == "F");
		CHECK(norm(subset_sum(6, "all", 2), false) == "F");
		// A universal tautology over the bitvector order.
		CHECK(norm("all x:bv[4] (x:bv[4] < { 3 }:bv[4] || x:bv[4] >= { 3 }:bv[4])", true) == "T");
		CHECK(norm("all x:bv[4] (x:bv[4] < { 3 }:bv[4] || x:bv[4] >= { 3 }:bv[4])", false) == "T");
		CHECK(norm("all x:bv[4] (x:bv[4] < { 3 }:bv[4])", true) == "F");
		CHECK(norm("all x:bv[4] (x:bv[4] < { 3 }:bv[4])", false) == "F");
	}

	TEST_CASE("the larger instance the quantified path does not finish in time") {
		// 14 contributions: the quantified path took over a minute per query
		// on the box this was measured on; here it decides in milliseconds.
		CHECK(norm(subset_sum(14, "ex", 2), true) == "T");
		CHECK(norm(subset_sum(14, "ex", 255), true) == "F");
		CHECK(norm(subset_sum(14, "all", 255), true) == "F");
	}

	// The matrix is tried on its bits within bv_bitblast_qf_max_nodes
	// before a solver is built: a narrow matrix is decided there, and a
	// wide one, a chain of sixteen 8-bit values whose BDD outgrows the
	// budget, goes to the solver, which the counter shows. With no budget
	// every matrix goes to the solver.
	TEST_CASE("the bits decide a narrow matrix and leave a wide one to the solver") {
		std::string chain = "ex a:bv[8], b:bv[8], c:bv[8], d:bv[8], e:bv[8], "
			"f:bv[8], g:bv[8], h:bv[8], i:bv[8], j:bv[8], k:bv[8], l:bv[8], "
			"m:bv[8], o:bv[8], p:bv[8], q:bv[8] (a:bv[8] < b:bv[8] && "
			"b:bv[8] < c:bv[8] && c:bv[8] < d:bv[8] && d:bv[8] < e:bv[8] && "
			"e:bv[8] < f:bv[8] && f:bv[8] < g:bv[8] && g:bv[8] < h:bv[8] && "
			"h:bv[8] < i:bv[8] && i:bv[8] < j:bv[8] && j:bv[8] < k:bv[8] && "
			"k:bv[8] < l:bv[8] && l:bv[8] < m:bv[8] && m:bv[8] < o:bv[8] && "
			"o:bv[8] < p:bv[8] && p:bv[8] < q:bv[8] && "
			"q:bv[8] - a:bv[8] >= { 15 }:bv[8])";
		size_t before = bv_quantifier_free_decisions;
		CHECK(norm("ex x:bv[8], y:bv[8] (x:bv[8] < y:bv[8] && "
			"y:bv[8] < { 3 }:bv[8])", true) == "T");
		CHECK(bv_quantifier_free_decisions == before);
		before = bv_quantifier_free_decisions;
		CHECK(norm(chain, true) == "T");
		CHECK(bv_quantifier_free_decisions == before + 1);
		const size_t nodes = bv_bitblast_qf_max_nodes;
		bv_bitblast_qf_max_nodes = 0;
		before = bv_quantifier_free_decisions;
		CHECK(norm("ex x:bv[8], y:bv[8] (x:bv[8] < y:bv[8] && "
			"y:bv[8] < { 4 }:bv[8])", true) == "T");
		CHECK(bv_quantifier_free_decisions == before + 1);
		bv_bitblast_qf_max_nodes = nodes;
	}

	// The universal identity needs a closed formula: all x (x = 0 || y = 1)
	// is satisfiable (y = 1), while the inverted matrix x != 0 && y != 1 is
	// satisfiable too, so the peel would answer unsat. The pass must decline
	// and leave the verdict to the quantified path. Called directly, because
	// the normalizer closes every formula before it asks; the switch is on
	// for the first query so a cached verdict cannot mask the peel, and the
	// switch-off check uses a fresh variable name for the same reason.
	TEST_CASE("left alone: a universal with a free variable") {
		{
			qf_config c(true);
			auto fm = parse_wff_or_fail("all x:bv[2] (x:bv[2] = { 0 }:bv[2] || y:bv[2] = { 1 }:bv[2])");
			REQUIRE(fm);
			auto r = bv_formula_sat_status<node_t>(fm).value();
			REQUIRE(r.has_value());
			CHECK(r.value() == bv_sat_status::sat);
		}
		{
			qf_config c(false);
			auto fm = parse_wff_or_fail("all x:bv[2] (x:bv[2] = { 0 }:bv[2] || z:bv[2] = { 1 }:bv[2])");
			REQUIRE(fm);
			auto r = bv_formula_sat_status<node_t>(fm).value();
			REQUIRE(r.has_value());
			CHECK(r.value() == bv_sat_status::sat);
		}
	}

	TEST_CASE("left alone: both kinds, or a binder under a negation") {
		// Alternation: the quantified path, with and without the switch.
		CHECK(norm("all x:bv[2] ex y:bv[2] (y:bv[2] > x:bv[2])", true) == "F");
		CHECK(norm("all x:bv[2] ex y:bv[2] (y:bv[2] > x:bv[2])", false) == "F");
		CHECK(norm("ex y:bv[2] all x:bv[2] (y:bv[2] >= x:bv[2])", true) == "T");
		CHECK(norm("ex y:bv[2] all x:bv[2] (y:bv[2] >= x:bv[2])", false) == "T");
		// A negated existential is a universal in disguise: declined, same verdict.
		CHECK(norm("!(ex x:bv[4] (x:bv[4] > { 14 }:bv[4]))", true) == "F");
		CHECK(norm("!(ex x:bv[4] (x:bv[4] > { 14 }:bv[4]))", false) == "F");
		CHECK(norm("!(ex x:bv[4] (x:bv[4] > { 15 }:bv[4]))", true) == "T");
		CHECK(norm("!(ex x:bv[4] (x:bv[4] > { 15 }:bv[4]))", false) == "T");
	}

	// A functional quantifier is a binder of both kinds: its translation
	// holds a quantifier per bit, which no quantifier-free logic takes.
	// Under an existential closure, past the width the bits decide, the
	// pass would hand those quantifiers to the quantifier-free solver. It
	// must decline, and the quantified path decides the formula. Called
	// directly, as above, so the normalizer cannot decide it first.
	TEST_CASE("left alone: a functional quantifier") {
		for (const char* w : { "4", "24" }) {
			CAPTURE(w);
			const std::string t = std::string(":bv[") + w + "]";
			qf_config c(true);
			const size_t before = bv_quantifier_free_decisions;
			// x + b takes every value as x does: its join is never 0
			auto ex_fm = parse_wff_or_fail("ex b" + t + " ((fex x" + t
				+ " (x" + t + " + b" + t + ")) = { 0 }" + t + ")");
			REQUIRE(ex_fm);
			auto ex_r = bv_formula_sat_status<node_t>(ex_fm).value();
			REQUIRE(ex_r.has_value());
			CHECK(ex_r.value() == bv_sat_status::unsat);
			auto all_fm = parse_wff_or_fail("all b" + t + " ((fex x" + t
				+ " (x" + t + " + b" + t + ")) != { 0 }" + t + ")");
			REQUIRE(all_fm);
			auto all_r = bv_formula_sat_status<node_t>(all_fm).value();
			REQUIRE(all_r.has_value());
			CHECK(all_r.value() == bv_sat_status::sat);
			CHECK(bv_quantifier_free_decisions == before);
		}
		// it alternates with a quantifier around it, and alone it does not
		auto around = parse_wff_or_fail("ex b:bv[4] ((fex x:bv[4]"
			" (x:bv[4] + b:bv[4])) = { 0 }:bv[4])");
		REQUIRE(around);
		CHECK(has_alternating_quantifiers<node_t>(around));
		auto alone = parse_wff_or_fail("(fex x:bv[4] (x:bv[4]"
			" + { 1 }:bv[4])) = { 0 }:bv[4]");
		REQUIRE(alone);
		CHECK(!has_alternating_quantifiers<node_t>(alone));
	}
}
