// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The expected verdicts follow from the recurrences. Near the start we
// can also compare the game with the step-by-step search.

#include "test_init.h"
#include "test_tau_helpers.h"

#include <iterator>
#include <string>
#include <vector>

namespace {

void check_verdict(const std::string& spec, bool expected) {
	CAPTURE(spec);
	CHECK( sat_or_fail(spec.c_str()) == expected );
}

std::string with_num(std::string text, const std::string& key, int_t v) {
	for (size_t at = text.find(key); at != std::string::npos;
		at = text.find(key, at))
		text.replace(at, key.size(), std::to_string(v));
	return text;
}

struct route_off {
	bool direct = ltl_fixpoint_route_param;
	route_off() { ltl_fixpoint_route_param = false; }
	~route_off() { ltl_fixpoint_route_param = direct; }
	route_off(const route_off&) = delete;
	route_off& operator=(const route_off&) = delete;
};

} // namespace

TEST_SUITE("far fixed steps: closed forms") {

	// o1 alternates from o1[0] = 0: o1[c] = 0 exactly when c is even.
	TEST_CASE("parity, c = 1..24") {
		const std::string spec = "always (o1[0]:sbf = 0 && o1[t]:sbf = "
			"o1[t-1]:sbf' && ([t = C] -> o1[t]:sbf = 0)).";
		for (int_t c = 1; c <= 24; ++c)
			check_verdict(with_num(spec, "C", c), c % 2 == 0);
	}

	// (o1, o2, o3) rotates from (0, 1, 1): o1[c] = 0 exactly when 3 | c.
	TEST_CASE("period 3, c = 1..24") {
		const std::string spec = "always (o1[0]:sbf = 0 && o2[0]:sbf = 1 "
			"&& o3[0]:sbf = 1 && o1[t]:sbf = o2[t-1]:sbf && o2[t]:sbf = "
			"o3[t-1]:sbf && o3[t]:sbf = o1[t-1]:sbf && ([t = C] -> "
			"o1[t]:sbf = 0)).";
		for (int_t c = 1; c <= 24; ++c)
			check_verdict(with_num(spec, "C", c), c % 3 == 0);
	}

	// o1[3k] is o1[0] complemented k times, and o1[1] and o1[2] are free. F
	// exactly when c = 3k with k odd.
	TEST_CASE("lookback 3, c = 1..24") {
		const std::string spec = "always (o1[0]:sbf = 0 && o1[t]:sbf = "
			"o1[t-3]:sbf' && ([t = C] -> o1[t]:sbf = 0)).";
		for (int_t c = 1; c <= 24; ++c)
			check_verdict(with_num(spec, "C", c),
				!(c % 3 == 0 && (c / 3) % 2 == 1));
	}

	// o1[c-1] is chosen before the input i1[c] is seen: F for every c.
	TEST_CASE("input anticipation, c = 1..24") {
		const std::string spec =
			"always ([t = C] -> o1[t-1]:sbf = i1[t]:sbf).";
		for (int_t c = 1; c <= 24; ++c)
			check_verdict(with_num(spec, "C", c), false);
	}

	// With the initial route off, the pipeline must still handle a distant
	// step without writing out the entire prefix.
	TEST_CASE("far parity and lookback 3 through the pipeline") {
		route_off pipeline;
		struct row { const char* spec; bool sat; };
		const row rows[] = {
			// The lookback covers the interval up to the guard.
			{ "always ([t > 49] -> o1[t]:sbf = o1[t-40]:sbf).", true },
			{ "always (o1[0]:sbf = 0 && o1[t]:sbf = o1[t-1]:sbf' && "
				"([t = 100001] -> o1[t]:sbf = 0)).", false },
			{ "always (o1[0]:sbf = 0 && o1[t]:sbf = o1[t-1]:sbf' && "
				"([t = 100000] -> o1[t]:sbf = 0)).", true },
			{ "always (o1[0]:sbf = 0 && o1[t]:sbf = o1[t-3]:sbf' && "
				"([t = 100002] -> o1[t]:sbf = 0)).", true },
			{ "always (o1[0]:sbf = 0 && o1[t]:sbf = o1[t-3]:sbf' && "
				"([t = 100005] -> o1[t]:sbf = 0)).", false },
			{ "always (o1[0]:sbf = 0 && o1[t]:sbf = o1[t-1]:sbf' && "
				"o1[100000]:sbf = 0 && o1[200001]:sbf = 1).", true },
			{ "always (o1[0]:sbf = 0 && o1[t]:sbf = o1[t-1]:sbf' && "
				"o1[100000]:sbf = 0 && o1[200001]:sbf = 0).", false },
			{ "always ([t = 100001] -> o1[t-1]:sbf = i1[t]:sbf).",
				false },
		};
		for (const row& r : rows) {
			CAPTURE(r.spec);
			const size_t before = clause_verdict_route_asked;
			CHECK( sat_or_fail(r.spec) == r.sat );
			CHECK( clause_verdict_route_asked > before );
			CHECK_FALSE( ltl_fixpoint_route_param );
		}
	}
}

TEST_SUITE("far fixed steps: review counterexamples near") {

	// The counterexamples of the design reviews, each far numeral scaled to
	// one of the same parity below 100 (100000 -> 60, 100001 -> 61,
	// 100 -> 20 with o3[t-100] -> o3[t-20]).
	TEST_CASE("sbf") {
		// CX3: asked from step 3 on, where the inner constraint is dead; o2[61]
		// is o2[3] complemented 58 times, so o2[3] = 0, o2[2] = 1.
		check_verdict("always ([t > 2] -> (o2[0]:sbf = 0 && ([t < 2] -> "
			"o2[t]:sbf = o2[t-3]:sbf) && o2[t]:sbf = o2[t-1]:sbf' && "
			"o2[61]:sbf = 0)).", true);
		// The guard is live on [2, 39]: o2[k] = k mod 2.
		check_verdict("always (o2[0]:sbf = 0 && ([t < 40] -> o2[t]:sbf = "
			"o2[t-2]:sbf) && o2[t]:sbf = o2[t-1]:sbf' && "
			"o2[60]:sbf = 0).", true);
		check_verdict("always (o2[0]:sbf = 0 && ([t < 40] -> o2[t]:sbf = "
			"o2[t-2]:sbf) && o2[t]:sbf = o2[t-1]:sbf' && "
			"o2[61]:sbf = 0).", false);
		// CX4: o1 constant gives o1[30] = o1[60]; alternating, 29 steps
		// apart differ and 30 apart agree; within one window likewise.
		check_verdict("always (o1[t]:sbf = o1[t-1]:sbf && "
			"o1[30]:sbf = o1[60]:sbf').", false);
		check_verdict("always (o1[t]:sbf = o1[t-1]:sbf' && "
			"o1[31]:sbf = o1[60]:sbf').", true);
		check_verdict("always (o1[t]:sbf = o1[t-1]:sbf' && "
			"o1[30]:sbf = o1[60]:sbf').", false);
		check_verdict("always (o1[t]:sbf = o1[t-1]:sbf && "
			"o1[59]:sbf = o1[60]:sbf').", false);
		check_verdict("always (o1[t]:sbf = o1[t-1]:sbf' && "
			"o1[59]:sbf = o1[60]:sbf').", true);
		// o2 copies o1 after 50, o1 is t mod 2.
		check_verdict("always (o1[0]:sbf = 0 && o1[t]:sbf = o1[t-1]:sbf' "
			"&& ([t > 50] -> o2[t]:sbf = o1[t]:sbf) && "
			"o2[52]:sbf = 1).", false);
		check_verdict("always (o1[0]:sbf = 0 && o1[t]:sbf = o1[t-1]:sbf' "
			"&& ([t > 50] -> o2[t]:sbf = o1[t]:sbf) && "
			"o2[51]:sbf = 1).", true);
		// inputs: universal at their own step
		check_verdict("always (o1[t]:sbf = i1[t-1]:sbf && ([t = 61] -> "
			"o1[t]:sbf = 0)).", false);
		check_verdict("always (o1[0]:sbf = 0 && o2[t]:sbf = i1[t]:sbf && "
			"o1[t]:sbf = o1[t-1]:sbf' && o1[60]:sbf = 0).", true);
		check_verdict("always (o1[t]:sbf = o1[t-1]:sbf && "
			"i1[60]:sbf = 0).", false);
	}

#ifdef TAU_PACK_HAS_BA_BV
	TEST_CASE("bv") {
		// CX1: asked from step 20 on, so o1[19] is free and o2[20] =
		// o1[19] can be 1; o1 is 0 from 20 on.
		const std::string cx1 = "o1[t]:bv[1] = 0 && o2[t]:bv[1] = "
			"o1[t-1]:bv[1] && o3[t]:bv[1] = o3[t-20]:bv[1] && "
			"o2[20]:bv[1] = 1";
		auto from_20 = [](const std::string& b) {
			return "always ([t > 19] -> (" + b + "))."; };
		check_verdict(from_20(cx1), true);
		check_verdict(from_20(cx1 + " && o2[60]:bv[1] = 1"), false);
		check_verdict(from_20(cx1 + " && o4[60]:bv[1] = 1"), true);
		// CX2: o2[5] = o1[4] = 1.
		const std::string cx2 = "o2[t]:bv[1] = o1[t-1]:bv[1] && "
			"o3[t]:bv[1] = o3[t-5]:bv[1] && o1[4]:bv[1] = 1 && "
			"o2[60]:bv[1] = 1";
		check_verdict("always (" + cx2 + ").", true);
		check_verdict("always (" + cx2 + " && o2[5]:bv[1] = 0).", false);
		// o1 is 0 at every step
		check_verdict("always (o1[t]:bv[1] = 0 && o1[60]:bv[1] = 1).",
			false);
		check_verdict("always (([t > 60] -> o1[t]:bv[1] = 1) && "
			"o2[60]:bv[1] = 1).", true);
	}
#endif // TAU_PACK_HAS_BA_BV
}

namespace {

// The grid: relations x guards x fixed conjuncts, near sizes. Every
// relation comes with every guard alone, every fixed conjunct alone and
// each guard with the fixed conjunct of its row, the guard step C and the
// fixed step P each taking both of their values along the way.
std::vector<std::string> grid_specs() {
	const char* relations[] = {
		"o1[t]:sbf = o1[t-1]:sbf",
		"o1[t]:sbf = o1[t-1]:sbf'",
		"o1[t]:sbf = o1[t-2]:sbf'",
		"o1[t]:sbf = o2[t-1]:sbf && o2[t]:sbf = o1[t-1]:sbf'",
		"o1[t]:sbf = 0",
		"o2[t]:sbf = o1[t-1]:sbf",
		"o1[t]:sbf = i1[t-1]:sbf",
		"o1[t-1]:sbf = i1[t]:sbf",
		"o1[t]:sbf = o1[0]:sbf'",
	};
	const char* guards[] = { "",
		" && ([t = C] -> o1[t]:sbf = 0)",
		" && ([t > C] -> o2[t]:sbf = 1)",
		" && ([t < C] -> o1[t]:sbf = 1)" };
	const char* fixeds[] = { "",
		" && o1[P]:sbf = 0",
		" && o1[P]:sbf = o1[Q]:sbf'",
		" && o2[P]:sbf = 1" };
	std::vector<std::string> specs;
	size_t k = 0;
	for (const char* r : relations)
	for (size_t g = 0; g < std::size(guards); ++g)
	for (size_t f = 0; f < std::size(fixeds); ++f) {
		if (g != 0 && f != 0 && g != f) continue;
		const int_t c = k % 2 == 0 ? 3 : 21;
		const int_t p = (k / 2) % 2 == 0 ? 5 : 20;
		++k;
		std::string s = std::string("always (") + r + guards[g]
			+ fixeds[f] + ").";
		s = with_num(with_num(with_num(s, "C", c), "Q", p + 1),
			"P", p);
		specs.push_back(s);
	}
	return specs;
}

constexpr size_t grid_parts = 9;

// Compare each question with and without the direct route. In the
// implication the inputs can cooperate, so its answer can differ from sat.
void check_grid_verdicts(size_t part) {
	const auto all = grid_specs();
	tref other = spec_or_fail("always o5[t]:sbf = 1.");
	struct answers { bool sat, valid_neg; tref simp; };
	auto decide = [&](size_t i) {
		tref fm = spec_or_fail(all[i].c_str());
		const bool sat = sat_or_fail(fm);
		auto v = is_tau_impl<node_t>(tau::_T(), tau::build_wff_neg(fm));
		REQUIRE( v.has_value() );
		tref simp = nullptr;
		if (i % 5 == 0) {
			auto r = simp_tau_unsat_valid<node_t>(tau::build_wff_or(fm, other));
			REQUIRE( r.has_value() );
			simp = r.value();
			REQUIRE( simp != nullptr );
		}
		return answers{ sat, v.value(), simp };
	};
	// Changing the route drops the verdict memos. Change it once per shard.
	std::vector<answers> direct;
	for (size_t i = part; i < all.size(); i += grid_parts) {
		CAPTURE(all[i]);
		direct.push_back(decide(i));
	}
	route_off pipeline;
	for (size_t i = part; i < all.size(); i += grid_parts) {
		CAPTURE(all[i]);
		const auto& a = direct[i / grid_parts];
		const auto b = decide(i);
		CHECK( a.sat == b.sat );
		CHECK( a.valid_neg == b.valid_neg );
		if (a.simp) CHECK( tau::get(a.simp) == tau::get(b.simp) );
	}
}

} // namespace

// The 90 specs of the grid are decided in nine cases, every ninth spec in
// each, so the shards of the suite (tests/CMakeLists.txt) run them in
// parallel.
TEST_SUITE("far fixed steps: grid, game and step-by-step search") {

	TEST_CASE("verdicts agree, part 1 of 9") {
		check_grid_verdicts(0);
	}

	TEST_CASE("verdicts agree, part 2 of 9") {
		check_grid_verdicts(1);
	}

	TEST_CASE("verdicts agree, part 3 of 9") {
		check_grid_verdicts(2);
	}

	TEST_CASE("verdicts agree, part 4 of 9") {
		check_grid_verdicts(3);
	}

	TEST_CASE("verdicts agree, part 5 of 9") {
		check_grid_verdicts(4);
	}

	TEST_CASE("verdicts agree, part 6 of 9") {
		check_grid_verdicts(5);
	}

	TEST_CASE("verdicts agree, part 7 of 9") {
		check_grid_verdicts(6);
	}

	TEST_CASE("verdicts agree, part 8 of 9") {
		check_grid_verdicts(7);
	}

	TEST_CASE("verdicts agree, part 9 of 9") {
		check_grid_verdicts(8);
	}
}

TEST_SUITE("far fixed steps: fixed positions and guards") {

	TEST_CASE("parity on both sides of 1002") {
		const std::string spec = "always (o1[0]:sbf = 0 && o1[t]:sbf "
			"= o1[t-1]:sbf' && ([t = C] -> o1[t]:sbf = 0)).";
		for (int_t c : { 1001, 1002, 1003 })
			check_verdict(with_num(spec, "C", c), c % 2 == 0);
	}

#ifdef TAU_PACK_HAS_BA_BV
	// The sample at 4 fixes o2[5]. Each later o2 can still be 1.
	TEST_CASE("a delayed copy at a near and a far step") {
		const std::string spec = "always (o2[t]:bv[1] = o1[t-1]:bv[1] "
			"&& o3[t]:bv[1] = o3[t-5]:bv[1] && o1[4]:bv[1] = 1 && "
			"o2[C]:bv[1] = 1).";
		for (int_t c : { 60, 100000 })
			check_verdict(with_num(spec, "C", c), true);
	}

	TEST_CASE("two steps between fixed positions") {
		check_verdict("always (o2[t]:bv[1] = o1[t-1]:bv[1] "
			"&& o1[4]:bv[1] = 1 && o2[7]:bv[1] = 1).", true);
	}

	TEST_CASE("far contradiction is F at its step") {
		check_verdict("always (o1[t]:bv[1] = 0 && "
			"o1[100000]:bv[1] = 1).", false);
	}
#endif // TAU_PACK_HAS_BA_BV

	TEST_CASE("a wide comparison and a moving read beside a fixed step") {
		// o1 is constant, so o1[30] = o1[60].
		check_verdict("always (o1[t]:sbf = o1[t-1]:sbf "
			"&& o1[30]:sbf = o1[60]:sbf').", false);
		// At 50 the rule requires o1[50] = o1[50]'.
		check_verdict("always (o1[t]:sbf = "
			"o1[t-1]:sbf' && o1[t]:sbf = o1[50]:sbf').", false);
	}
}

TEST_SUITE("the way that decides a clause") {

	TEST_CASE("time guards and separate fixed comparisons go to the game") {
		// At step 100001 the output knows the input. The environment
		// can keep two inputs equal at every step. The two fixed
		// outputs in the last clause can be chosen equal.
		struct row { const char* text; bool sat; };
		for (const row& q : {
			row{ "sometimes ([t = 100001] && o1[t]:sbf = i1[t]:sbf).", true },
			row{ "sometimes ([t = 100001] && i1[t]:sbf != i2[t]:sbf).", false },
			row{ "sometimes (o1[100000]:sbf = o2[100000]:sbf || "
				"i1[t]:sbf != i2[t]:sbf).", true }
		}) {
			CAPTURE(q.text);
			tref fm = spec_or_fail(q.text);
			const size_t before = clause_verdict_route_asked;
			auto v = is_clause_sat<node_t>(fm);
			REQUIRE( v.has_value() );
			CHECK( v.value() == q.sat );
			CHECK( clause_verdict_route_asked > before );
		}

		// A trace may choose the inputs as well as the outputs.
		tref fm = spec_or_fail("(sometimes i1[100000]:sbf = i2[100000]:sbf) "
			"&& (sometimes o1[t]:sbf != o2[t]:sbf).");
		const size_t before = clause_verdict_route_asked;
		auto v = trace_check_sat<node_t>(fm);
		REQUIRE( v.has_value() );
		CHECK( v.value() );
		CHECK( clause_verdict_route_asked > before );
	}

	TEST_CASE("one comparison reads two distant steps") {
		// An input that stays constant prevents a difference. On a trace we can
		// choose different values at 0 and 100000 instead.
		tref fm = spec_or_fail("sometimes i1[t]:sbf != i1[100000]:sbf.");
		auto v = is_clause_sat<node_t>(fm);
		REQUIRE( v.has_value() );
		CHECK_FALSE( v.value() );
		auto trace = trace_check_sat<node_t>(fm);
		REQUIRE( trace.has_value() );
		CHECK( trace.value() );

		// The output can meet the fixed alternative on its own.
		tref either = spec_or_fail("sometimes (o1[0]:sbf != o1[100000]:sbf "
			"|| i1[t]:sbf != i1[100000]:sbf).");
		auto met = is_clause_sat<node_t>(either);
		REQUIRE( met.has_value() );
		CHECK( met.value() );
	}

	TEST_CASE("a clause decided after a time budget ran out is asked again") {
		tau::clear_caches();
		// with no input it is a question without time, which has its own budget
		tref fm = spec_or_fail("always o7[t]:sbf != 0.");
		{
			time_budget_handled budget;
			note_time_budget_exhausted("earlier");
			auto spent = is_clause_sat<node_t>(fm);
			REQUIRE( spent.has_value() );
			CHECK( spent.value() );
		}
		const size_t before = clause_verdict_route_asked;
		auto v = is_clause_sat<node_t>(fm);
		REQUIRE( v.has_value() );
		CHECK( v.value() );
		CHECK( clause_verdict_route_asked > before );
	}

#ifdef TAU_PACK_HAS_BA_BV

	// How often the route is asked whether o1 is at some step at most the
	// value of @p before_it one step earlier. It need not be: each caller
	// names a value that a program can keep below o1 for ever.
	size_t asked_for(const std::string& before_it) {
		CAPTURE(before_it);
		tref fm = spec_or_fail(("sometimes ([t > 0] && o1[t]:bv[4] <= "
			+ before_it + ").").c_str());
		const size_t before = clause_verdict_route_asked;
		auto v = is_tau_impl<node_t>(tau::_T(), fm);
		REQUIRE( v.has_value() );
		CHECK_FALSE( v.value() );
		return clause_verdict_route_asked - before;
	}

	TEST_CASE("the data game chooses how to decide arithmetic") {
		CHECK( asked_for("o1[t-1]:bv[4] + o2[t-1]:bv[4]") > size_t{ 0 } );
		CHECK( asked_for("o1[t-1]:bv[4] * {3}:bv[4]") > size_t{ 0 } );
		CHECK( asked_for("o1[t-1]:bv[4] * o2[t-1]:bv[4]") > size_t{ 0 } );
		CHECK( asked_for("o1[t-1]:bv[4] / o2[t-1]:bv[4]") > size_t{ 0 } );
		CHECK( asked_for("o1[t-1]:bv[4] % o2[t-1]:bv[4]") > size_t{ 0 } );
	}
#endif // TAU_PACK_HAS_BA_BV
}
