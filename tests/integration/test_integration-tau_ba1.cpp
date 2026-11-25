// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "tau_pack.h"
#include "test_tau_helpers.h"

namespace {
// tau_ba<bv, sbf_ba> is a different (smaller) node type than the ambient
// `node_t`/`tau` that test_tau_helpers.h defines for the rest of the suite
// (the 6-BA tau_ba<TAU_PACK_BASE_BAS> pack). `tref`s are
// only valid within the tree pool of the node type they were created in, so
// formulas fed to tau_ba<bv, sbf_ba> must be built via `small_tau`, not the
// ambient `tau` (see tests/unit/test_base_ba_dispatcher.cpp).
using small_node = idni::tau_lang::node<
	idni::tau_lang::tau_ba<idni::tau_lang::bv, idni::tau_lang::sbf_ba>,
	idni::tau_lang::bv, idni::tau_lang::sbf_ba>;
using small_tau = idni::tau_lang::tree<small_node>;

result<rr<small_node>> small_get_nso_rr(const char* sample) {
	tref spec = small_tau::get(sample).value_or(nullptr);
	if (spec == nullptr) return {};
	return idni::tau_lang::get_nso_rr<small_node>(spec);
}
} // namespace

TEST_SUITE("operators: negation") {

	TEST_CASE("{ F. }' = 0") {
		const char* sample = " { F. }' = 0 .";
		CHECK (normalize_and_check(sample, tau::wff_f));
	}

	TEST_CASE("{ T. }' = 0") {
		const char* sample = " { T. }' = 0 .";
		CHECK (normalize_and_check(sample, tau::wff_t));
	}
}

TEST_SUITE("tau_ba predicates") {

	TEST_CASE("is_zero detects contradiction") {
		tau_ba<bv, sbf_ba> fm(small_get_nso_rr("x = 0 && x != 0.")->main->get());
		CHECK(fm.is_zero().value());
		CHECK(!(fm == true));
	}

	TEST_CASE("is_one detects tautology") {
		tau_ba<bv, sbf_ba> fm(small_get_nso_rr("x = 0 || x != 0.")->main->get());
		CHECK(fm.is_one().value());
		CHECK(fm == true);
	}
}

TEST_SUITE("operators: conjunction") {

	TEST_CASE("{ T. } & { T. } = 0") {
		const char* sample = "{ T. } & { T. } = 0.";
		CHECK (normalize_and_check(sample, tau::wff_f));
	}

	TEST_CASE("{ F. } & { T. } = 0") {
		const char* sample = "{ F. } & { T. } = 0.";
		CHECK (normalize_and_check(sample, tau::wff_t));
	}

	TEST_CASE("{ T. } & { F. } = 0") {
		const char* sample = "{ T. } & { F. } = 0.";
		CHECK (normalize_and_check(sample, tau::wff_t));
	}

	TEST_CASE("{ F. } & { F. } = 0") {
		const char* sample = "{ F. } & { F. } = 0.";
		CHECK (normalize_and_check(sample, tau::wff_t));
	}
}

TEST_SUITE("operators: disjunction") {

	TEST_CASE("{ T. } | { T. } = 0") {
		const char* sample = "{ T. } | { T. } = 0.";
		CHECK (normalize_and_check(sample, tau::wff_f));
	}

	TEST_CASE("{ F. } | { T. } = 0") {
		const char* sample = "{ F. } | { T. } = 0.";
		CHECK (normalize_and_check(sample, tau::wff_f));
	}

	TEST_CASE("{ T. } | { F. } = 0") {
		const char* sample = "{ T. } | { F. } = 0.";
		CHECK (normalize_and_check(sample, tau::wff_f));
	}

	TEST_CASE("{ F. } | { F. } = 0") {
		const char* sample = "{ F. } | { F. } = 0.";
		CHECK (normalize_and_check(sample, tau::wff_t));
	}
}

TEST_SUITE("operators: exclusive or") {

	TEST_CASE("{ T. } ^ { T. } = 0") {
		const char* sample = "{ T. } ^ { T. } = 0.";
		CHECK (normalize_and_check(sample, tau::wff_t));
	}

	TEST_CASE("{ F. } ^ { T. } = 0") {
		const char* sample = "{ F. } ^ { T. } = 0.";
		CHECK (normalize_and_check(sample, tau::wff_f));
	}

	TEST_CASE("{ T. } ^ { F. } = 0") {
		const char* sample = "{ T. } ^ { F. } = 0.";
		CHECK (normalize_and_check(sample, tau::wff_f));
	}

	TEST_CASE("{ F. } ^ { F. } = 0") {
		const char* sample = "{ F. } ^ { F. } = 0.";
		CHECK (normalize_and_check(sample, tau::wff_t));
	}
}

TEST_SUITE("formulas: one level rec, no variables, no bindings and no quantifiers") {

	TEST_CASE("{ F. } = 0") {
		const char* sample = "{ F. } = 0.";
		CHECK (normalize_and_check(sample, tau::wff_t));
	}

	TEST_CASE("{ T. } = 0") {
		const char* sample = "{ T. } = 0.";
		CHECK (normalize_and_check(sample, tau::wff_f));
	}

	TEST_CASE("{ F. } != 0") {
		const char* sample = "{ F. } != 0.";
		CHECK (normalize_and_check(sample, tau::wff_f));
	}

	TEST_CASE("{ T. } != 0") {
		const char* sample = "{ T. } != 0.";
		CHECK (normalize_and_check(sample, tau::wff_t));
	}
}

TEST_SUITE("formulas: two level rec, no variables, no bindings and no quantifiers") {

	TEST_CASE("{ { F. } = 0. } = 0") {
		const char* sample = "{ { F. } = 0. } = 0.";
		CHECK (normalize_and_check(sample, tau::wff_f));
	}

	TEST_CASE("{ { T. } = 0. } = 0") {
		const char* sample = "{ { T. } = 0. } = 0.";
		CHECK (normalize_and_check(sample, tau::wff_t));
	}

	TEST_CASE("{ { F.} = 0. } != 0") {
		const char* sample = "{ { F. } = 0. } != 0.";
		CHECK (normalize_and_check(sample, tau::wff_t));
	}

	TEST_CASE("{ { T. } = 0. } != 0") {
		const char* sample = "{ { T. } = 0. } != 0.";
		CHECK (normalize_and_check(sample, tau::wff_f));
	}
}

TEST_SUITE("regression/bf_and not trimmed") {

	// The problem was related to not trimming the bf_and_sym in the grammar.
	// We could write the same formula in different ways and it would be
	// process differently

	TEST_CASE("ab = ba") {
		const char* sample = "ab = ba.";
		CHECK (normalize_and_check(sample, tau::wff_t));
	}

	TEST_CASE("ab = (b & a)") {
		const char* sample = "ab = (b & a).";
		CHECK (normalize_and_check(sample, tau::wff_t));
	}

	TEST_CASE("(a & b) = ba") {
		const char* sample = "(a & b) = ba.";
		CHECK (normalize_and_check(sample, tau::wff_t));
	}

	TEST_CASE("(a & b) = (b & a)") {
		const char* sample = "(a & b) = (b & a).";
		CHECK (normalize_and_check(sample, tau::wff_t));
	}

	TEST_CASE("((a & b) = (b & a))") {
		const char* sample = "((a & b) = (b & a)).";
		CHECK (normalize_and_check(sample, tau::wff_t));
	}
}

// -----------------------------------------------------------------------------
// Regression: sugar connectives inside a Tau-BA constant (issue #69)
//
// A `{ ... }:tau` constant is parsed by `parse_tau` with reget_with_hooks off
// and, unlike every other parsed formula, never goes through `api::simplify`.
// Its main therefore used to reach the normalizer still carrying the sugar
// connectives (`->`, `<-`, `<->`, `^`, `? :`) that the construction hooks
// desugar everywhere else. Every pass below assumes NNF (only `&&`, `||` and
// negated atoms); `simplify_using_equality` in particular walked into an
// implication and registered its antecedent and consequent as *asserted*
// equalities of the enclosing conjunctive scope, which silently rewrote or
// dropped the surrounding conjuncts. The error went both ways: an
// unsatisfiable formula came back with a satisfiable residual, and a
// satisfiable one came back as `0`.
//
// Each case below is paired with the same formula written without sugar; the
// two must normalize to the same verdict.

TEST_SUITE("tau_ba constants: sugar connectives") {

	TEST_CASE("implication chain is unsatisfiable") {
		// o7=1 forces o9=1 forces o11=1, contradicting o11=0.
		const char* sample = "{ (o7[t]=1 -> o9[t]=1) "
			"&& (o9[t]=1 -> o11[t]=1) "
			"&& o7[t]=1 && o11[t]=0 } = 0.";
		CHECK (normalize_and_check(sample, tau::wff_t));
	}

	TEST_CASE("implication chain is unsatisfiable (desugared)") {
		const char* sample = "{ (!o7[t]=1 || o9[t]=1) "
			"&& (!o9[t]=1 || o11[t]=1) "
			"&& o7[t]=1 && o11[t]=0 } = 0.";
		CHECK (normalize_and_check(sample, tau::wff_t));
	}

	TEST_CASE("implication chain is satisfiable without the antecedent") {
		// Same chain, but o7=1 is not asserted, so o7=0 satisfies it.
		// Treating the antecedents as facts wrongly made this `0`.
		const char* sample = "{ (o7[t]=1 -> o9[t]=1) "
			"&& (o9[t]=1 -> o11[t]=1) && o11[t]=0 } = 0.";
		CHECK (normalize_and_check(sample, tau::wff_f));
	}

	TEST_CASE("implication chain is satisfiable without the antecedent"
		" (desugared)") {
		const char* sample = "{ (!o7[t]=1 || o9[t]=1) "
			"&& (!o9[t]=1 || o11[t]=1) && o11[t]=0 } = 0.";
		CHECK (normalize_and_check(sample, tau::wff_f));
	}

	TEST_CASE("reverse implication chain is satisfiable"
		" without the antecedent") {
		const char* sample = "{ (o9[t]=1 <- o7[t]=1) "
			"&& (o11[t]=1 <- o9[t]=1) && o11[t]=0 } = 0.";
		CHECK (normalize_and_check(sample, tau::wff_f));
	}

	TEST_CASE("equivalence chain is satisfiable") {
		// o7=o9=o11=0 satisfies it; o11=0 only forces o9 and o7 off.
		const char* sample = "{ (o7[t]=1 <-> o9[t]=1) "
			"&& (o9[t]=1 <-> o11[t]=1) && o11[t]=0 } = 0.";
		CHECK (normalize_and_check(sample, tau::wff_f));
	}

	TEST_CASE("equivalence chain is satisfiable (desugared)") {
		const char* sample = "{ (o7[t]=1 && o9[t]=1 "
			"|| !o7[t]=1 && !o9[t]=1) "
			"&& (o9[t]=1 && o11[t]=1 "
			"|| !o9[t]=1 && !o11[t]=1) && o11[t]=0 } = 0.";
		CHECK (normalize_and_check(sample, tau::wff_f));
	}
}

// The Boolean operators make the implicit `always` of each operand explicit
// and combine the operands without normalizing them.
TEST_SUITE("operators: implicit always of the operands") {

	using tau_t = tau_ba<TAU_PACK_BASE_BAS>;

	tref main_of(const tau_t& x) { return x.nso_rr.main->get(); }

	// Both readings of `ba-complement`: the program reading is the default,
	// the trace reading holds inside an interpreter activity.
	const bool readings[] = { true, false };

	TEST_CASE("an operator does not normalize its operands") {
		tau_t x(parse_wff_or_fail("(o1[t] = 0 || o2[t] = 0) && o3[t] = 0"));
		tau_t y(parse_wff_or_fail(
			"(always o4[t] = 0) || (sometimes o5[t] = 0)"));
		CHECK( matches_wff_mod_and_or(main_of(x & y),
			"(always ((o1[t] = 0 || o2[t] = 0) && o3[t] = 0))"
			" && ((always o4[t] = 0) || (sometimes o5[t] = 0))") );
		tau_t a(parse_wff_or_fail("always o1[t] = 0"));
		tau_t b(parse_wff_or_fail("sometimes o1[t] != 0"));
		CHECK( matches_wff_mod_and_or(main_of(a & b),
			"(always o1[t] = 0) && (sometimes o1[t] != 0)") );
	}

	TEST_CASE("an operand holding only since is under one always") {
		tau_t s(parse_wff_or_fail("(o1[t] = 0) S (o2[t] = 0)"));
		tau_t f(parse_wff_or_fail("sometimes o3[t] = 0"));
		tref placed = parse_wff_or_fail(
			"always ((o1[t] = 0) S (o2[t] = 0))");
		for (bool program : readings) {
			CAPTURE( program );
			std::optional<tau_ba_trace_scope> trace;
			if (!program) trace.emplace();
			REQUIRE( ba_complement_program() == program );
			CHECK( matches_wff_mod_and_or(main_of(~s),
				"sometimes ((o1[t] != 0) trigger (o2[t] != 0))") );
			CHECK( matches_wff_mod_and_or(main_of(s | f),
				"(always ((o1[t] = 0) S (o2[t] = 0)))"
				" || (sometimes o3[t] = 0)") );
			// the program reading builds the exclusive or with the
			// hooks off
			tref xored = nullptr;
			{
				use_hooks_guard<node_t> hooks(!program);
				xored = tau::build_wff_xor(placed, main_of(f));
			}
			CHECK( matches_tree_mod_and_or(main_of(s + f), xored) );
		}
	}

	TEST_CASE("a bare operand beside a sometimes operand gets its always") {
		tau_t o(parse_wff_or_fail("o1[t] = 0"));
		tau_t f(parse_wff_or_fail("sometimes o2[t] = 0"));
		CHECK( matches_wff_mod_and_or(main_of(o & f),
			"(always o1[t] = 0) && (sometimes o2[t] = 0)") );
		for (bool program : readings) {
			CAPTURE( program );
			std::optional<tau_ba_trace_scope> trace;
			if (!program) trace.emplace();
			REQUIRE( ba_complement_program() == program );
			CHECK( matches_wff_mod_and_or(main_of(o | f),
				"(always o1[t] = 0) || (sometimes o2[t] = 0)") );
		}
	}

	TEST_CASE("a main without a temporal variable gets no temporal operator") {
		tau_t x(parse_wff_or_fail("always x = 0"));
		tau_t y(parse_wff_or_fail("sometimes y = 0"));
		for (bool program : readings) {
			CAPTURE( program );
			std::optional<tau_ba_trace_scope> trace;
			if (!program) trace.emplace();
			REQUIRE( ba_complement_program() == program );
			tref n = main_of(~x);
			CHECK( !tau::get(n).find_top(is_temporal_quantifier<node_t>) );
			CHECK( matches_wff_mod_and_or(n, "x != 0") );
		}
		tref c = main_of(x & y);
		CHECK( !tau::get(c).find_top(is_temporal_quantifier<node_t>) );
		CHECK( matches_wff_mod_and_or(c, "x = 0 && y = 0") );
	}
}
