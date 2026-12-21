// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// A definition determines its variable, so the normalizer must remove the
// binder. Expected results are worked out by hand, with order atoms spelled
// as in anti_prenex.md §3: t < 1 as t = 0, c < t as t !< c + 1.

#include "test_integration-interpreter_helper.h"

namespace {

// Every expected result here is quantifier-free, so a binder left in the
// normalizer's result fails on its own, apart from the exact comparison.
void check_normalizes_to(const std::string& sample, const char* expected) {
	INFO(sample);
	auto r = normalizer<node_t>(parse_wff_or_fail(sample));
	REQUIRE(r.has_value());
	const std::string got = tau::get(r.value()).to_str();
	INFO(got);
	CHECK(tau::get(r.value()).find_top(is_quantifier<node_t>) == nullptr);
	CHECK(matches_wff_mod_and_or(r.value(), expected));
}

strings run_spec(const std::string& spec_src) {
	auto spec = spec_or_fail(spec_src.c_str());
	io_context<node_t> ctx;
	strings i1_values = { "{ 1 }", "5", "2", "7" };
	ctx.add_input("i1", bv_type_id<node_t>(8),
		std::make_shared<vector_input_stream>(i1_values));
	auto o2 = std::make_shared<vector_output_stream>();
	ctx.add_output("o2", bv_type_id<node_t>(8), o2);
	auto maybe_i = run<node_t>(spec, ctx, 4);
	REQUIRE(maybe_i.has_value());
	return o2->get_values();
}

} // namespace


TEST_SUITE("definitional existentials") {

	TEST_CASE("an equation defines: substituted where read, T where unread") {
		// x := 5, and 5 < 7 holds.
		check_normalizes_to("ex x (x:bv[8] = { 5 }:bv[8] && x:bv[8] < { 7 }:bv[8])", "T");
		// x := y + 1 in the reader.
		check_normalizes_to("ex x (x:bv[8] = y:bv[8] + { 1 }:bv[8] && x:bv[8] < { 7 }:bv[8])",
			"y:bv[8] + { 1 }:bv[8] < { 7 }:bv[8]");
	}

	TEST_CASE("a sum with the variable once as a summand defines it") {
		// x + y = z solves to x = z - y: a unit coefficient always has a
		// solution, so the quantifier is T.
		check_normalizes_to("ex x (x:bv[8] + y:bv[8] = z:bv[8])", "T");
		// 2x = 1 has no solution in eight bits.
		check_normalizes_to("ex x (x:bv[8] + x:bv[8] = { 1 }:bv[8])", "F");
	}

	TEST_CASE("a chain of equations under nested binders") {
		// c := ((y ^ z) + 3) % 6, and a remainder modulo 6 is below 6.
		check_normalizes_to("ex a ex b ex c (a:bv[8] = y:bv[8] ^ z:bv[8] && b:bv[8] = a:bv[8] + { 3 }:bv[8] && c:bv[8] = b:bv[8] % { 6 }:bv[8] && c:bv[8] < { 6 }:bv[8])", "T");
	}

	TEST_CASE("a conditional defines: exclusive cells") {
		// x := (c < 1 ? 4 : 3): the reader x = 3 || a = 0 fails only when c < 1.
		check_normalizes_to("ex x ((c:bv[8] < { 1 }:bv[8] || x:bv[8] = { 3 }:bv[8]) && (c:bv[8] !< { 1 }:bv[8] || x:bv[8] = { 4 }:bv[8]) && (x:bv[8] = { 3 }:bv[8] || a = 0))",
			"c:bv[8] != 0 || a = 0");
		// unread: exactly one cell holds and it gives x a value
		check_normalizes_to("ex x ((c:bv[8] < { 1 }:bv[8] || x:bv[8] = { 3 }:bv[8]) && (c:bv[8] !< { 1 }:bv[8] || x:bv[8] = { 4 }:bv[8]))", "T");
	}

	TEST_CASE("a nested conditional after CNF distribution") {
		// x := (c < 1 ? 4 : (c < 2 ? 5 : 6)): x = 5 only in the middle cell.
		check_normalizes_to("ex x ((c:bv[8] !< { 1 }:bv[8] || x:bv[8] = { 4 }:bv[8]) && (c:bv[8] < { 1 }:bv[8] || c:bv[8] !< { 2 }:bv[8] || x:bv[8] = { 5 }:bv[8]) && (c:bv[8] < { 1 }:bv[8] || c:bv[8] < { 2 }:bv[8] || x:bv[8] = { 6 }:bv[8]) && (x:bv[8] != { 5 }:bv[8] || a = 0))",
			"c:bv[8] = 0 || c:bv[8] !< { 2 }:bv[8] || a = 0");
	}

	TEST_CASE("a guard that is a disjunction of conjunctions") {
		// pid != k ? (hit ? x = 1 : x = 0) : x = 0, with hit = (q = 2 && r = 3) || q = 4;
		// x = 1 exactly when p != 1 && hit.
		check_normalizes_to("ex x ((p:bv[8] = { 1 }:bv[8] || (q:bv[8] = { 2 }:bv[8] && r:bv[8] = { 3 }:bv[8]) || q:bv[8] = { 4 }:bv[8] || x:bv[8] = { 0 }:bv[8]) && (p:bv[8] = { 1 }:bv[8] || q:bv[8] != { 2 }:bv[8] || r:bv[8] != { 3 }:bv[8] || x:bv[8] = { 1 }:bv[8]) && (p:bv[8] = { 1 }:bv[8] || q:bv[8] != { 4 }:bv[8] || x:bv[8] = { 1 }:bv[8]) && (p:bv[8] != { 1 }:bv[8] || x:bv[8] = { 0 }:bv[8]) && (x:bv[8] = { 1 }:bv[8] || a = 0))",
			"a = 0 || (p:bv[8] != { 1 }:bv[8] && ((q:bv[8] = { 2 }:bv[8] && r:bv[8] = { 3 }:bv[8]) || q:bv[8] = { 4 }:bv[8]))");
	}

	TEST_CASE("two equations for one variable: one defines, the other stays a condition") {
		// Either equation may define x; both ways leave y + 1 = z, and
		// x < 9 reads y + 1 < 9.
		check_normalizes_to("ex x (x:bv[8] = y:bv[8] + { 1 }:bv[8] && x:bv[8] = z:bv[8] && x:bv[8] < { 9 }:bv[8])",
			"z:bv[8] = y:bv[8] + { 1 }:bv[8] && y:bv[8] + { 1 }:bv[8] < { 9 }:bv[8]");
		// x := 1 turns the second equation into 1 = 2.
		check_normalizes_to("ex x (x:bv[8] = { 1 }:bv[8] && x:bv[8] = { 2 }:bv[8])", "F");
	}

	TEST_CASE("a partial definition whose remainder is satisfiable is T") {
		// c !< 1 gives x := 3 < 5; c < 1 leaves x free, and x = 0 < 5.
		check_normalizes_to("ex x ((c:bv[8] < { 1 }:bv[8] || x:bv[8] = { 3 }:bv[8]) && x:bv[8] < { 5 }:bv[8])", "T");
	}

	TEST_CASE("non-exclusive cells keep the consistency atoms") {
		// D1 = c !< 2 (x := 3), D2 = c !< 5 (x := 4), D3 = c < 2 (x := 6):
		// D1 and D2 overlap and clash, so c < 5; every cell left misses x = 4.
		check_normalizes_to("ex x ((c:bv[8] < { 2 }:bv[8] || x:bv[8] = { 3 }:bv[8]) && (c:bv[8] < { 5 }:bv[8] || x:bv[8] = { 4 }:bv[8]) && (c:bv[8] !< { 2 }:bv[8] || x:bv[8] = { 6 }:bv[8]) && (x:bv[8] = { 4 }:bv[8] || a = 0))",
			"c:bv[8] < { 5 }:bv[8] && a = 0");
	}

	TEST_CASE("a witness under a universal binder leaves only its guard") {
		// x = y + 1 cannot hold for every y, so the universal is a = 0, and x = 0 meets x < 3.
		check_normalizes_to("ex x (all y:bv[8] (x:bv[8] = y:bv[8] + { 1 }:bv[8] || a = 0) && x:bv[8] < { 3 }:bv[8])",
			"a = 0");
	}

	TEST_CASE("a reader is no definition, and the quantifier is T") {
		// x := 1 satisfies both conjuncts.
		check_normalizes_to("ex x (x:bv[8] < { 3 }:bv[8] && (x:bv[8] = { 1 }:bv[8] || a = 0))", "T");
	}

	TEST_CASE("the variable is read outside the scope of its definition") {
		// The inner block says x in {1, 2, 3}, and each is below 9.
		check_normalizes_to("ex x (ex y (x:bv[8] = y:bv[8] + { 1 }:bv[8] && y:bv[8] < { 3 }:bv[8]) && x:bv[8] < { 9 }:bv[8])", "T");
	}

	TEST_CASE("an inner binder of the same name shadows the outer one") {
		// The inner block is T (x := 5 < 7), and the outer x := 4 > 3.
		check_normalizes_to("ex x (ex x (x:bv[8] = { 5 }:bv[8] && x:bv[8] < { 7 }:bv[8]) && x:bv[8] > { 3 }:bv[8])", "T");
	}

	TEST_CASE("a defining cell keeps its other conjuncts under its guard") {
		// c < 1: x := 4, the reader needs d = 0; c !< 1: x := 3 with a = 0 && b = 0,
		// the reader holds. The split on the guard (anti_prenex.md §6,
		// DECOMPOSE_ARMS) returns the disjunction of the two guarded arms.
		check_normalizes_to("ex x ((c:bv[8] < { 1 }:bv[8] || (x:bv[8] = { 3 }:bv[8] && a = 0 && b = 0)) && (c:bv[8] !< { 1 }:bv[8] || x:bv[8] = { 4 }:bv[8]) && (x:bv[8] = { 3 }:bv[8] || d = 0))",
			"(c:bv[8] = 0 && d = 0) || (c:bv[8] != 0 && a = 0 && b = 0)");
	}

	TEST_CASE("renamings of one unsatisfiable temporal spec are unsat") {
		// The first conjunct keeps o2 constant from step 1 and o1 != o2; at
		// t = 3 the equivalence then reads o1[3] = o2[1] (F) <-> o1[1] != o2[3] (T).
		// Every statement starts at step 0: [t > 1] covers the reads two
		// steps back.
		for (const char* spec : {
			"always ([t > 1] -> (!(((o2[t-1]:bv[2] = o2[t]) -> (o2[t-2] = o1[t-2]:bv[2]))) && ((o1[t] = o2[t-2]) <-> (o1[t-2] != o2[t]))))",
			"always ([t > 1] -> (!(((o1[t-1]:bv[2] = o1[t]) -> (o1[t-2] = o2[t-2]:bv[2]))) && ((o2[t] = o1[t-2]) <-> (o2[t-2] != o1[t]))))",
			"always ([t > 1] -> (!(((o9[t-1]:bv[2] = o9[t]) -> (o9[t-2] = o5[t-2]:bv[2]))) && ((o5[t] = o9[t-2]) <-> (o5[t-2] != o9[t]))))",
		}) {
			CAPTURE(spec);
			auto r = api<node_t>::sat(std::string(spec));
			REQUIRE(r.has_value());
			CHECK_FALSE(r.value());
		}
	}

	TEST_CASE("definitions are substituted inside the disjunctions that read them") {
		// y := 1, x := 5: (a = 0 || 1 < z) && (d = 0 || 5 < z) && 5 < z, where
		// the conjunct 5 < z, spelled z !< 6, implies both disjunctions.
		check_normalizes_to("ex x ex y ((y:bv[8] = { 1 }:bv[8] && (a = 0 || (y:bv[8] = { 1 }:bv[8] && y:bv[8] < z:bv[8]))) && x:bv[8] = { 5 }:bv[8] && (d = 0 || (x:bv[8] = { 5 }:bv[8] && x:bv[8] < z:bv[8])) && x:bv[8] < z:bv[8])",
			"z:bv[8] !< { 6 }:bv[8]");
	}

	TEST_CASE("a run with a computed value read by a guard") {
		// o1 = i1 + 1 = 2, 6, 3, 8, so o1 > 3 gives 0, 1, 0, 1.
		const char* spec = "always ((o1[t]:bv[8] = i1[t]:bv[8] + { 1 }:bv[8]) && ((o1[t]:bv[8] > { 3 }:bv[8]) ? (o2[t]:bv[8] = { 1 }:bv[8]) : (o2[t]:bv[8] = { 0 }:bv[8]))).";
		CHECK(run_spec(spec) == strings{ "0", "{ 1 }", "0", "{ 1 }" });
	}
}
