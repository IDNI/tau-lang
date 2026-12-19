// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include <algorithm>
#include <limits>

#include "test_init.h"
#include "test_tau_helpers.h"

#include "heuristics/trivial_skolem.h"


TEST_SUITE("trivial_skolem") {

	TEST_CASE("direct assignment eliminates the variable") {
		auto a1 = build_variable<node_t>("a1", tau_type_id<node_t>());
		tref phi = parse_wff_or_fail("a1 = c");
		tref result = trivial_skolem_ex<node_t>({ a1 }, phi);
		CHECK( result == tau::_T() );
	}

	TEST_CASE("direct assignment on the right also eliminates the variable") {
		auto a1 = build_variable<node_t>("a1", tau_type_id<node_t>());
		tref phi = parse_wff_or_fail("c = a1");
		tref result = trivial_skolem_ex<node_t>({ a1 }, phi);
		CHECK( result == tau::_T() );
	}

	TEST_CASE("leftover clause is preserved when a variable is eliminated") {
		auto a1 = build_variable<node_t>("a1", tau_type_id<node_t>());
		tref phi = parse_wff_or_fail("a1 = c && d = e");
		tref result = trivial_skolem_ex<node_t>({ a1 }, phi);
		tref expected = parse_wff_or_fail("d = e");
		CHECK( result == expected );
	}

	TEST_CASE("variable occurring in zero clauses is kept") {
		auto a1 = build_variable<node_t>("a1", tau_type_id<node_t>());
		tref phi = parse_wff_or_fail("c = d");
		tref result = trivial_skolem_ex<node_t>({ a1 }, phi);
		tref expected = build_wff_ex_many<node_t>({ a1 }, phi);
		CHECK( result == expected );
	}

	TEST_CASE("variable occurring in two clauses is kept, both clauses preserved") {
		auto a1 = build_variable<node_t>("a1", tau_type_id<node_t>());
		tref phi = parse_wff_or_fail("a1 = c && a1 = d");
		tref result = trivial_skolem_ex<node_t>({ a1 }, phi);
		tref expected = build_wff_ex_many<node_t>({ a1 }, phi);
		CHECK( result == expected );
	}

	TEST_CASE("occurrences are counted in a formula of great depth") {
		// The data check of a strategy hands over conjunctions tens of
		// thousands of levels deep. A count that made one call per level
		// overflowed the stack there, and sat ended with SIGSEGV.
		auto a1 = build_variable<node_t>("a1", tau_type_id<node_t>());
		tref phi = parse_wff_or_fail("a1 = c && d = a1");
		const size_t depth = 300000;
		for (size_t i = 0; i < depth; ++i)
			phi = tau::build_wff_and(tau::build_bf_eq_0(
				tau::build_bf_variable("w" + std::to_string(i),
					tau_type_id<node_t>())), phi);
		CHECK( trivial_skolem_count_occurrences<node_t>(phi, a1) == 2 );
		// a shared subtree counts once per path to it
		tref twice = tau::build_wff_or(phi, tau::build_wff_and(
			parse_wff_or_fail("e = 0"), phi));
		CHECK( trivial_skolem_count_occurrences<node_t>(twice, a1) == 4 );
	}

	TEST_CASE("a shared subtree cannot wrap the occurrence count to one") {
		auto a1 = build_variable<node_t>("a1", tau_type_id<node_t>());
		tref once = parse_wff_or_fail("a1 = c");
		tref many = parse_wff_or_fail("a1 = d");
		tref phi;
		{
			// Keep both edges to the same child. With w bits in size_t,
			// the tree has 2^w occurrences below the negation and one
			// in the isolated equation, but only w extra conjunctions.
			use_hooks_guard<node_t> hooks_off(false);
			for (int i = 0; i < std::numeric_limits<size_t>::digits; ++i)
				many = tau::build_wff_and(many, many);
			phi = tau::build_wff_and(once, tau::build_wff_neg(many));
		}
		REQUIRE(trivial_skolem_count_occurrences<node_t>(phi, a1)
			== std::numeric_limits<size_t>::max());
		trefs kept;
		CHECK(trivial_skolem_eliminate<node_t>({ a1 }, { a1 }, phi, kept) == phi);
		CHECK(kept == trefs{ a1 });
	}

	// The occurrences were counted by one walk of the formula per variable,
	// so many variables over a large formula cost their number times its
	// size. One pass has to serve all of them; the answers stay the same.
	TEST_CASE("many variables over a large formula are decided in little time"
		* doctest::timeout(120))
	{
		const size_t n = 3000;
		const size_t type = tau_type_id<node_t>();
		trefs vars;
		tref phi = nullptr;
		for (size_t k = 0; k < n; ++k) {
			const std::string i = std::to_string(k);
			vars.push_back(build_variable<node_t>("s" + i, type));
			tref atm = tau::build_bf_eq(tau::build_bf_variable("s" + i, type),
				tau::build_bf_variable("c" + i, type));
			phi = phi ? tau::build_wff_and(phi, atm) : atm;
		}
		trefs kept;
		tref result = trivial_skolem_eliminate<node_t>(vars, vars, phi, kept);
		// each variable occurs once, in its own solvable atom
		CHECK(result == tau::_T());
		CHECK(kept.empty());
	}

	TEST_CASE("variables among many keep their counts: repeated ones are kept") {
		const size_t n = 200;
		const size_t type = tau_type_id<node_t>();
		trefs vars;
		tref phi = nullptr;
		for (size_t k = 0; k < n; ++k) {
			const std::string i = std::to_string(k);
			vars.push_back(build_variable<node_t>("s" + i, type));
			tref v = tau::build_bf_variable("s" + i, type);
			tref c = tau::build_bf_variable("c" + i, type);
			// every tenth variable also occurs in a second atom
			tref atm = k % 10 == 0
				? tau::build_wff_and(tau::build_bf_eq(v, c),
					tau::build_bf_eq(v, tau::build_bf_variable("e" + i, type)))
				: tau::build_bf_eq(v, c);
			phi = phi ? tau::build_wff_and(phi, atm) : atm;
		}
		trefs kept;
		trivial_skolem_eliminate<node_t>(vars, vars, phi, kept);
		REQUIRE(kept.size() == n / 10);
		for (size_t k = 0; k < kept.size(); ++k)
			CHECK(kept[k] == vars[10 * k]);
		for (tref v : vars)
			CHECK(trivial_skolem_count_occurrences<node_t>(phi, v)
				== (std::find(kept.begin(), kept.end(), v) != kept.end()
					? 2 : 1));
	}

	TEST_CASE("non-invertible operator keeps the variable quantified") {
		auto a1 = build_variable<node_t>("a1", tau_type_id<node_t>());
		tref phi = parse_wff_or_fail("a1 & c = 0");
		tref result = trivial_skolem_ex<node_t>({ a1 }, phi);
		tref expected = build_wff_ex_many<node_t>({ a1 }, phi);
		CHECK( result == expected );
	}

	TEST_CASE("witness referencing another target variable is rejected, both kept") {
		auto a1 = build_variable<node_t>("a1", tau_type_id<node_t>());
		auto a2 = build_variable<node_t>("a2", tau_type_id<node_t>());
		tref phi = parse_wff_or_fail("a1 = a2 && c = 0");
		tref result = trivial_skolem_ex<node_t>({ a1, a2 }, phi);
		tref expected = build_wff_ex_many<node_t>({ a1, a2 }, phi);
		CHECK( result == expected );
	}

	TEST_CASE("negation is invertible") {
		auto a1 = build_variable<node_t>("a1", tau_type_id<node_t>());
		tref phi = parse_wff_or_fail("a1' = c");
		tref result = trivial_skolem_ex<node_t>({ a1 }, phi);
		CHECK( result == tau::_T() );
	}

	TEST_CASE("xor is invertible (left operand)") {
		auto a1 = build_variable<node_t>("a1", tau_type_id<node_t>());
		tref phi = parse_wff_or_fail("a1 ^ c = d");
		tref result = trivial_skolem_ex<node_t>({ a1 }, phi);
		CHECK( result == tau::_T() );
	}

	TEST_CASE("xor is invertible (right operand)") {
		auto a1 = build_variable<node_t>("a1", tau_type_id<node_t>());
		tref phi = parse_wff_or_fail("c ^ a1 = d");
		tref result = trivial_skolem_ex<node_t>({ a1 }, phi);
		CHECK( result == tau::_T() );
	}

	TEST_CASE("addition is invertible (left operand)") {
		auto a1 = build_variable<node_t>("a1", bv_type_id<node_t>(4));
		tref phi = parse_wff_or_fail("a1:bv[4] + c:bv[4] = d:bv[4]");
		tref result = trivial_skolem_ex<node_t>({ a1 }, phi);
		CHECK( result == tau::_T() );
	}

	TEST_CASE("addition is invertible (right operand)") {
		auto a1 = build_variable<node_t>("a1", bv_type_id<node_t>(4));
		tref phi = parse_wff_or_fail("c:bv[4] + a1:bv[4] = d:bv[4]");
		tref result = trivial_skolem_ex<node_t>({ a1 }, phi);
		CHECK( result == tau::_T() );
	}

	TEST_CASE("subtraction is invertible (minuend, left operand)") {
		auto a1 = build_variable<node_t>("a1", bv_type_id<node_t>(4));
		tref phi = parse_wff_or_fail("a1:bv[4] - c:bv[4] = d:bv[4]");
		tref result = trivial_skolem_ex<node_t>({ a1 }, phi);
		CHECK( result == tau::_T() );
	}

	TEST_CASE("subtraction is invertible (subtrahend, right operand)") {
		auto a1 = build_variable<node_t>("a1", bv_type_id<node_t>(4));
		tref phi = parse_wff_or_fail("c:bv[4] - a1:bv[4] = d:bv[4]");
		tref result = trivial_skolem_ex<node_t>({ a1 }, phi);
		CHECK( result == tau::_T() );
	}

	TEST_CASE("chained composed operators eliminate the variable") {
		auto a1 = build_variable<node_t>("a1", bv_type_id<node_t>(4));
		tref phi = parse_wff_or_fail("(a1:bv[4] + c:bv[4])' ^ e:bv[4] = d:bv[4]");
		tref result = trivial_skolem_ex<node_t>({ a1 }, phi);
		CHECK( result == tau::_T() );
	}

	TEST_CASE("all variables eliminated returns the literal T") {
		auto a1 = build_variable<node_t>("a1", bv_type_id<node_t>(4));
		auto a2 = build_variable<node_t>("a2", bv_type_id<node_t>(4));
		auto a3 = build_variable<node_t>("a3", bv_type_id<node_t>(4));
		tref phi = parse_wff_or_fail(
			"a1:bv[4] = c:bv[4] && a2:bv[4] ^ c:bv[4] = d:bv[4] "
			"&& a3:bv[4] - c:bv[4] = e:bv[4]");
		tref result = trivial_skolem_ex<node_t>({ a1, a2, a3 }, phi);
		CHECK( result == tau::_T() );
	}

	TEST_CASE("partial elimination keeps only non-invertible variables quantified") {
		auto a1 = build_variable<node_t>("a1", bv_type_id<node_t>(4));
		auto a2 = build_variable<node_t>("a2", bv_type_id<node_t>(4));
		auto a3 = build_variable<node_t>("a3", bv_type_id<node_t>(4));
		tref phi = parse_wff_or_fail(
			"a1:bv[4] = c:bv[4] + f:bv[4] "
			"&& a2:bv[4] & c:bv[4] = {0}:bv[4] "
			"&& a3:bv[4] ^ c:bv[4] = {0}:bv[4] "
			"&& d:bv[4] = {0}:bv[4]");
		tref result = trivial_skolem_ex<node_t>({ a1, a2, a3 }, phi);
		tref expected_matrix = build_wff_and<node_t>(
			parse_wff_or_fail("a2:bv[4] & c:bv[4] = {0}:bv[4]"),
			parse_wff_or_fail("d:bv[4] = {0}:bv[4]"));
		tref expected = build_wff_ex_many<node_t>({ a2 }, expected_matrix);
		CHECK( result == expected );
		CHECK( !contains<node_t>(result, a1) );
		CHECK( !contains<node_t>(result, a3) );
	}

	TEST_CASE("elimination works when the defining equation is nested inside a disjunction") {
		auto a1 = build_variable<node_t>("a1", tau_type_id<node_t>());
		tref phi = parse_wff_or_fail("b = 0 || a1 = c");
		tref result = trivial_skolem_ex<node_t>({ a1 }, phi);
		CHECK( result == tau::_T() );
	}

	TEST_CASE("elimination also works when the defining equation is the left disjunct") {
		auto a1 = build_variable<node_t>("a1", tau_type_id<node_t>());
		tref phi = parse_wff_or_fail("a1 = c || b = 0");
		tref result = trivial_skolem_ex<node_t>({ a1 }, phi);
		CHECK( result == tau::_T() );
	}

	TEST_CASE("elimination inside a disjunction nested within a conjunction") {
		auto a1 = build_variable<node_t>("a1", tau_type_id<node_t>());
		tref phi = parse_wff_or_fail("e = 0 && (b = 0 || a1 = c)");
		tref result = trivial_skolem_ex<node_t>({ a1 }, phi);
		tref expected = parse_wff_or_fail("e = 0");
		CHECK( result == expected );
	}

	TEST_CASE("atom under implication is not substituted, variable stays kept") {
		auto a1 = build_variable<node_t>("a1", tau_type_id<node_t>());
		tref phi = parse_wff_or_fail("(a1 = c) -> (b = 0)");
		tref result = trivial_skolem_ex<node_t>({ a1 }, phi);
		tref expected = build_wff_ex_many<node_t>({ a1 }, phi);
		CHECK( result == expected );
	}

	TEST_CASE("atom under wff xor is not substituted, variable stays kept") {
		auto a1 = build_variable<node_t>("a1", tau_type_id<node_t>());
		tref phi = parse_wff_or_fail("(a1 = c) ^^ (b = 0)");
		tref result = trivial_skolem_ex<node_t>({ a1 }, phi);
		tref expected = build_wff_ex_many<node_t>({ a1 }, phi);
		CHECK( result == expected );
	}

	TEST_CASE("atom under reverse implication is not substituted, variable stays kept") {
		auto a1 = build_variable<node_t>("a1", tau_type_id<node_t>());
		tref phi = parse_wff_or_fail("(b = 0) <- (a1 = c)");
		tref result = trivial_skolem_ex<node_t>({ a1 }, phi);
		tref expected = build_wff_ex_many<node_t>({ a1 }, phi);
		CHECK( result == expected );
	}

	TEST_CASE("atom under equivalence is not substituted, variable stays kept") {
		auto a1 = build_variable<node_t>("a1", tau_type_id<node_t>());
		tref phi = parse_wff_or_fail("(a1 = c) <-> (b = 0)");
		tref result = trivial_skolem_ex<node_t>({ a1 }, phi);
		tref expected = build_wff_ex_many<node_t>({ a1 }, phi);
		CHECK( result == expected );
	}

	// "b = 0 ? a1 = c : d = e" desugars (via build_wff_conditional/
	// build_wff_imply hooks) to "(b != 0 || a1 = c) && (b = 0 || d = e)":
	// a1 = c occurs exactly once, only under wff_or/wff_and (no negation,
	// xor, implication or quantifier boundary), so it is in a monotone
	// position and IS eliminable, unlike the negation/xor/imply/rimply/
	// equiv cases above where the same atom is duplicated (once positive,
	// once negated) by the desugaring and is therefore kept by the
	// occurrence-count check instead.
	TEST_CASE("atom under desugared conditional is substituted away") {
		auto a1 = build_variable<node_t>("a1", tau_type_id<node_t>());
		tref phi = parse_wff_or_fail("(b = 0) ? (a1 = c) : (d = e)");
		tref result = trivial_skolem_ex<node_t>({ a1 }, phi);
		tref expected = parse_wff_or_fail("b = 0 || d = e");
		CHECK( tau::get(result) == tau::get(expected) );
	}

	TEST_CASE("atom under temporal boundary is not substituted, variable stays kept") {
		auto a1 = build_variable<node_t>("a1", tau_type_id<node_t>());
		// The entire formula must be under temporal scope
		tref phi = parse_wff_or_fail("always (a1 = c && d = e)");
		tref result = trivial_skolem_ex<node_t>({ a1 }, phi);
		tref expected = build_wff_ex_many<node_t>({ a1 }, phi);
		CHECK( result == expected );
	}

	TEST_CASE("unique occurrence inside inequality is not eliminated") {
		auto a1 = build_variable<node_t>("a1", tau_type_id<node_t>());
		tref phi = parse_wff_or_fail("a1 != c");
		tref result = trivial_skolem_ex<node_t>({ a1 }, phi);
		tref expected = build_wff_ex_many<node_t>({ a1 }, phi);
		CHECK( result == expected );
	}

	TEST_CASE("two target variables sharing one atom are both kept") {
		auto a1 = build_variable<node_t>("a1", tau_type_id<node_t>());
		auto a2 = build_variable<node_t>("a2", tau_type_id<node_t>());
		tref phi = parse_wff_or_fail("a1 = a2");
		tref result = trivial_skolem_ex<node_t>({ a1, a2 }, phi);
		tref expected = build_wff_ex_many<node_t>({ a1, a2 }, phi);
		CHECK( result == expected );
	}

	TEST_CASE("atom under negation is not substituted, variable stays kept") {
		auto a1 = build_variable<node_t>("a1", tau_type_id<node_t>());
		tref phi = parse_wff_or_fail("!(a1 = c)");
		tref result = trivial_skolem_ex<node_t>({ a1 }, phi);
		tref expected = build_wff_ex_many<node_t>({ a1 }, phi);
		CHECK( result == expected );
	}

	TEST_CASE("atom under negation keeps the variable even when a sibling clause is unaffected") {
		auto a1 = build_variable<node_t>("a1", tau_type_id<node_t>());
		tref phi = parse_wff_or_fail("!(a1 = c) && d = e");
		tref result = trivial_skolem_ex<node_t>({ a1 }, phi);
		tref expected = build_wff_ex_many<node_t>({ a1 }, phi);
		CHECK( result == expected );
	}

	TEST_CASE("a variable with one eligible occurrence and one hidden occurrence is kept") {
		// a1 occurs once in the eligible atom (a1 = c) and again inside the
		// negated atom (a1 = d); eliminating a1 via the first occurrence
		// would leave the second one dangling free once the quantifier is
		// dropped, so a1 must be kept regardless of the eligible atom.
		auto a1 = build_variable<node_t>("a1", tau_type_id<node_t>());
		tref phi = parse_wff_or_fail("a1 = c && !(a1 = d)");
		tref result = trivial_skolem_ex<node_t>({ a1 }, phi);
		tref expected = build_wff_ex_many<node_t>({ a1 }, phi);
		CHECK( result == expected );
	}

	TEST_CASE("atom inside a nested quantifier over a different variable is not substituted") {
		auto a1 = build_variable<node_t>("a1", tau_type_id<node_t>());
		tref phi = parse_wff_or_fail("(ex y a1 = y) && c = 0");
		tref result = trivial_skolem_ex<node_t>({ a1 }, phi);
		tref expected = build_wff_ex_many<node_t>({ a1 }, phi);
		CHECK( result == expected );
	}

	// The block pipeline passes the binders' own variable nodes
	// (collect_quantifier_block), which carry the scope as right sibling and
	// so are never the same tref as an occurrence in the scope.
	TEST_CASE("a binder's variable node is matched against its occurrences") {
		tref fm = parse_wff_or_fail("ex a1 (a1 = c || d = 0)");
		REQUIRE( tau::get(fm)[0].is(tau::wff_ex) );
		tref var = tau::get(fm)[0].first();
		tref body = tau::get(fm)[0].second();
		CHECK( trivial_skolem_count_occurrences<node_t>(body, var) == 1 );
		CHECK( trivial_skolem_ex<node_t>({ var }, body) == tau::_T() );
	}

	TEST_CASE("a binder's variable node occurring twice is kept") {
		tref fm = parse_wff_or_fail("ex a1 (a1 = c && a1 = d)");
		REQUIRE( tau::get(fm)[0].is(tau::wff_ex) );
		tref var = tau::get(fm)[0].first();
		tref body = tau::get(fm)[0].second();
		CHECK( trivial_skolem_count_occurrences<node_t>(body, var) == 2 );
		CHECK( is_child<node_t>(
			trivial_skolem_ex<node_t>({ var }, body), tau::wff_ex) );
	}

	TEST_CASE("eliminate: a witness free of the bound variables is accepted") {
		auto a1 = build_variable<node_t>("a1", tau_type_id<node_t>());
		auto b = build_variable<node_t>("b", tau_type_id<node_t>());
		tref phi = parse_wff_or_fail("a1 = c || b = 0");
		trefs kept;
		CHECK( trivial_skolem_eliminate<node_t>({ a1 }, { b, a1 }, phi, kept)
			== tau::_T() );
		CHECK( kept.empty() );
	}

	TEST_CASE("eliminate: a witness over a bound variable is rejected") {
		auto a1 = build_variable<node_t>("a1", tau_type_id<node_t>());
		auto b = build_variable<node_t>("b", tau_type_id<node_t>());
		tref phi = parse_wff_or_fail("a1 = b || c = 0");
		trefs kept;
		CHECK( trivial_skolem_eliminate<node_t>({ a1 }, { b, a1 }, phi, kept)
			== phi );
		REQUIRE( kept.size() == 1 );
		CHECK( kept[0] == a1 );
	}
}
