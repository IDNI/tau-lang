// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The backward walk of continuation_use::verdict (src/satisfiability.tmpl.h):
// a far fixed step of an always part is decided by walking the steps backward
// and jumping each stretch between fixed steps by the period of its states.
// Every expected answer below is worked out by hand from the semantics of a
// clause asked from its deepest lookback (README "Lookback initialization");
// each is checked with the walk off (the step-by-step computation), on its
// default setting and forced on every shape it reads, and the three must agree.

#include "test_init.h"
#include "test_tau_helpers.h"

#include <algorithm>
#include <functional>
#include <iterator>
#include <string>
#include <vector>

namespace {

// Sets the hooks of the walk while alive and clears its counters.
struct walk_hooks {
	continuation_schedule_setting mode;
	int_t min_run, short_gap;
	size_t max_entries;
	explicit walk_hooks(continuation_schedule_setting m, int_t mr = 32,
		int_t sg = 0, size_t me = 4096)
		: mode(continuation_schedule_mode),
		  min_run(continuation_schedule_min_run),
		  short_gap(continuation_schedule_short_gap),
		  max_entries(continuation_schedule_max_entries)
	{
		continuation_schedule_mode = m;
		continuation_schedule_min_run = mr;
		continuation_schedule_short_gap = sg;
		continuation_schedule_max_entries = me;
		continuation_schedule_engaged = 0;
		for (size_t& f : continuation_schedule_fallback) f = 0;
		continuation_schedule_periods.clear();
	}
	~walk_hooks() {
		continuation_schedule_mode = mode;
		continuation_schedule_min_run = min_run;
		continuation_schedule_short_gap = short_gap;
		continuation_schedule_max_entries = max_entries;
	}
	walk_hooks(const walk_hooks&) = delete;
	walk_hooks& operator=(const walk_hooks&) = delete;
};

[[maybe_unused]] size_t fallbacks(continuation_schedule_fallback_reason why) {
	return continuation_schedule_fallback[static_cast<size_t>(why)];
}

// The three settings every verdict is compared on: off (without the walk, by
// the direct fixpoint route or, with route_off, step by step), automatic, and
// forced on every shape with every stretch of more than one step jumped.
enum class setting { off, automatic, forced };

struct hooks_for {
	walk_hooks h;
	explicit hooks_for(setting s)
		: h(s == setting::off ? continuation_schedule_setting::off
			: s == setting::automatic
				? continuation_schedule_setting::automatic
				: continuation_schedule_setting::force,
			s == setting::forced ? 0 : 32,
			s == setting::forced ? 1 : 0) {}
};

// is_tau_formula_sat of @p spec under @p s; no verdict fails the case.
bool sat_under(setting s, const std::string& spec) {
	hooks_for h(s);
	return sat_or_fail(spec_or_fail(spec.c_str()));
}

// The same verdict on all three settings, and it is @p expected.
void check_verdict(const std::string& spec, bool expected) {
	CAPTURE(spec);
	CHECK( sat_under(setting::off, spec) == expected );
	CHECK( sat_under(setting::automatic, spec) == expected );
	CHECK( sat_under(setting::forced, spec) == expected );
}

std::string with_num(std::string text, const std::string& key, int_t v) {
	for (size_t at = text.find(key); at != std::string::npos;
		at = text.find(key, at))
		text.replace(at, key.size(), std::to_string(v));
	return text;
}

// The always part of the one path of @p spec after normalization, decided
// by always_to_unbounded_continuation with use = verdict (no memo).
auto verdict_of_always(const char* spec) {
	auto n = normalize_with_temp_simp<node_t>(spec_or_fail(spec));
	REQUIRE( n.has_value() );
	REQUIRE( get_dnf_wff_clauses<node_t>(n.value()).size() == size_t{ 1 } );
	tref aw = tau::get(n.value()).find_top(
		is_child<node_t, tau::wff_always>);
	REQUIRE( aw != nullptr );
	// the counters speak of this call only
	continuation_schedule_engaged = 0;
	for (size_t& f : continuation_schedule_fallback) f = 0;
	continuation_schedule_periods.clear();
	return always_to_unbounded_continuation<node_t>(aw, 0, false, 0,
		continuation_use::verdict);
}

bool is_f(auto& r) {
	REQUIRE( r.has_value() );
	return tau::get(r.value()).equals_F();
}

using period = std::pair<size_t, size_t>;

// The direct fixpoint route is off while one lives.
struct route_off {
	bool direct = ltl_fixpoint_route_param;
	route_off() { ltl_fixpoint_route_param = false; }
	~route_off() { ltl_fixpoint_route_param = direct; }
	route_off(const route_off&) = delete;
	route_off& operator=(const route_off&) = delete;
};

} // namespace

TEST_SUITE("far fixed steps: closed forms") {

	// o1 alternates from o1[0] = 0, and the clause starts at 1: o1[c] = 0
	// exactly when c is even.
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

	// The clause starts at 3: o1[3k] is o1[0] complemented k times, o1[1]
	// and o1[2] are free, and a guard before 3 is dead. F exactly when
	// c = 3k with k odd.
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

	// The far cases on the default setting of the walk: decided by it, where
	// the direct fixpoint route, which is asked first, does not decide them.
	TEST_CASE("far parity and lookback 3 take the walk") {
		route_off step_by_step;
		struct row { const char* spec; bool sat; };
		const row rows[] = {
			// The lookback covers the interval up to the guard.
			// No periodic stretch is long enough to jump.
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
			walk_hooks h(continuation_schedule_setting::automatic);
			CHECK( sat_or_fail(r.spec) == r.sat );
			CHECK( continuation_schedule_engaged > size_t{ 0 } );
		}
	}
}

TEST_SUITE("far fixed steps: review counterexamples near") {

	// The counterexamples of the design reviews, each far numeral scaled to
	// one of the same parity below 100 (100000 -> 60, 100001 -> 61,
	// 100 -> 20 with o3[t-100] -> o3[t-20]).
	TEST_CASE("sbf") {
		// CX3: the clause starts at 3 and its guard is dead there; o2[61]
		// is o2[3] complemented 58 times, so o2[3] = 0, o2[2] = 1.
		check_verdict("always (o2[0]:sbf = 0 && ([t < 2] -> o2[t]:sbf = "
			"o2[t-3]:sbf) && o2[t]:sbf = o2[t-1]:sbf' && "
			"o2[61]:sbf = 0).", true);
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
		// CX1: the clause starts at 20, so o1[19] is free and o2[20] =
		// o1[19] can be 1; o1 is 0 from 20 on.
		const std::string cx1 = "o1[t]:bv[1] = 0 && o2[t]:bv[1] = "
			"o1[t-1]:bv[1] && o3[t]:bv[1] = o3[t-20]:bv[1] && "
			"o2[20]:bv[1] = 1";
		check_verdict("always (" + cx1 + ").", true);
		check_verdict("always (" + cx1 + " && o2[60]:bv[1] = 1).", false);
		check_verdict("always (" + cx1 + " && o4[60]:bv[1] = 1).", true);
		// CX2: the clause starts at 5, where o2[5] = o1[4] = 1.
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

// The specs of the grid whose index is @p part modulo grid_parts, specs of
// every relation: the forced walk gives every verdict the step-by-step
// computation gives, of sat, of valid on the negation (trace_check_sat),
// and the simplification of simp_tau_unsat_valid (of every fifth spec of
// the grid), tree for tree.
void check_grid_verdicts(size_t part) {
	const std::vector<std::string> all = grid_specs();
	std::vector<size_t> mine;
	for (size_t i = part; i < all.size(); i += grid_parts)
		mine.push_back(i);
	tref other = spec_or_fail("always o5[t]:sbf = 1.");
	struct answers {
		std::vector<int> sat, valid_neg;
		std::vector<tref> simp;
		size_t engaged = 0;
	};
	auto decide_all = [&](setting s) {
		hooks_for h(s);
		answers a;
		for (size_t i : mine) {
			tref fm = spec_or_fail(all[i].c_str());
			auto sat = is_tau_formula_sat<node_t>(fm);
			a.sat.push_back(sat.has_value()
				? int(sat.value()) : -1);
			// a clause asks the route too: without it, `off` is the
			// step-by-step computation and `forced` the walk
			route_off step_by_step;
			auto v = is_tau_impl<node_t>(tau::_T(),
				tau::build_wff_neg(fm));
			a.valid_neg.push_back(v.has_value()
				? int(v.value()) : -1);
			if (i % 5 == 0) {
				auto r = simp_tau_unsat_valid<node_t>(
					tau::build_wff_or(fm, other));
				a.simp.push_back(r.has_value()
					? r.value() : nullptr);
			}
		}
		a.engaged = continuation_schedule_engaged;
		return a;
	};
	const answers off = decide_all(setting::off);
	const answers forced = decide_all(setting::forced);
	for (size_t i = 0; i < off.sat.size(); ++i) {
		CAPTURE(all[mine[i]]);
		CHECK( off.sat[i] == forced.sat[i] );
		CHECK( off.valid_neg[i] == forced.valid_neg[i] );
	}
	std::vector<size_t> simp_of;
	for (size_t i : mine) if (i % 5 == 0) simp_of.push_back(i);
	for (size_t i = 0; i < off.simp.size(); ++i) {
		CAPTURE(all[simp_of[i]]);
		REQUIRE( off.simp[i] != nullptr );
		REQUIRE( forced.simp[i] != nullptr );
		CHECK( tau::get(off.simp[i]) == tau::get(forced.simp[i]) );
	}
	CHECK( off.engaged == size_t{ 0 } );
	CHECK( forced.engaged > size_t{ 0 } );
}

} // namespace

// The 90 specs of the grid are decided in nine cases, every ninth spec in
// each, so the shards of the suite (tests/CMakeLists.txt) run them in
// parallel.
TEST_SUITE("far fixed steps: grid, off against forced") {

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

TEST_SUITE("far fixed steps: the walk") {

	// The parity stretch [3, 1000] has period 2 from its start, and 1001
	// is odd. Whether two states are found the same by identity (the two
	// normalizations gave one tree) or only by decided equivalence can move
	// the start the search reports, never the period of parity nor the
	// verdict: the check reads the decided values, at 1001 and one period
	// on, and a period that is a multiple of 2.
	TEST_CASE("detector: parity at 1001 has period 2") {
		walk_hooks h(continuation_schedule_setting::automatic);
		const std::string spec = "always (o1[0]:sbf = 0 && o1[t]:sbf "
			"= o1[t-1]:sbf' && ([t = C] -> o1[t]:sbf = 0)).";
		for (int_t c : { 1001, 1003 }) {
			CAPTURE(c);
			auto r = verdict_of_always(with_num(spec, "C", c).c_str());
			CHECK( is_f(r) );
			CHECK( continuation_schedule_engaged == size_t{ 1 } );
			REQUIRE( continuation_schedule_periods.size() == size_t{ 1 } );
			const period got = continuation_schedule_periods.front();
			CHECK( got.second % 2 == size_t{ 0 } );
			CHECK( got.second > size_t{ 0 } );
		}
		auto even = verdict_of_always(with_num(spec, "C", 1002).c_str());
		CHECK( !is_f(even) );
		CHECK( continuation_schedule_engaged == size_t{ 1 } );
	}

#ifdef TAU_PACK_HAS_BA_BV
	// CX2: the stretch [11, 99999] is anchored at W_100000 = (o2 = 1 &&
	// o1[A-1] = 1), then o1[A] = 1 is carried one step, then the state is
	// the relation alone: (mu, lambda) = (2, 1).
	TEST_CASE("detector: CX2 has period (2, 1)") {
		walk_hooks h(continuation_schedule_setting::automatic);
		auto r = verdict_of_always("always (o2[t]:bv[1] = o1[t-1]:bv[1] "
			"&& o3[t]:bv[1] = o3[t-5]:bv[1] && o1[4]:bv[1] = 1 && "
			"o2[100000]:bv[1] = 1).");
		CHECK( !is_f(r) );
		CHECK( continuation_schedule_engaged == size_t{ 1 } );
		CHECK( continuation_schedule_periods
			== std::vector<period>{ { 2, 1 } } );
	}

	// Over the bound the walk gives the decision back, which still
	// answers T (CX2 near, so the step-by-step computation is quick).
	TEST_CASE("detector: max_entries = 1 falls back and answers T") {
		walk_hooks h(continuation_schedule_setting::automatic, 32, 0, 1);
		auto r = verdict_of_always("always (o2[t]:bv[1] = o1[t-1]:bv[1] "
			"&& o3[t]:bv[1] = o3[t-5]:bv[1] && o1[4]:bv[1] = 1 && "
			"o2[60]:bv[1] = 1).");
		CHECK( !is_f(r) );
		CHECK( fallbacks(continuation_schedule_fallback_reason::size)
			== size_t{ 1 } );
		CHECK( continuation_schedule_engaged == size_t{ 0 } );
	}

	// A stretch of two steps ([5, 6], anchored at 7) whose states do not
	// repeat within them is walked out: o2[7] = 1 needs o1[6] = 1, which
	// is free.
	TEST_CASE("detector: a stretch with no period is walked out") {
		walk_hooks h(continuation_schedule_setting::force, 0, 1);
		auto r = verdict_of_always("always (o2[t]:bv[1] = o1[t-1]:bv[1] "
			"&& o1[4]:bv[1] = 1 && o2[7]:bv[1] = 1).");
		CHECK( !is_f(r) );
		CHECK( continuation_schedule_periods
			== std::vector<period>{ { 2, 0 } } );
	}

	// One fixed step far, the other far beyond: the far F of a step at
	// 100000 is found at that step.
	TEST_CASE("far contradiction is F at its step") {
		walk_hooks h(continuation_schedule_setting::automatic);
		auto r = verdict_of_always("always (o1[t]:bv[1] = 0 && "
			"o1[100000]:bv[1] = 1).");
		CHECK( is_f(r) );
		CHECK( continuation_schedule_engaged == size_t{ 1 } );
	}
#endif // TAU_PACK_HAS_BA_BV

	// Shapes the walk does not read take the step-by-step computation: a
	// fixed conjunct over more than one window, and a read of a fixed step
	// after the first step (both near, so that computation is quick).
	TEST_CASE("out of scope shapes are not walked") {
		walk_hooks h(continuation_schedule_setting::force, 0, 1);
		// o1 is constant, so o1[30] = o1[60]
		auto wide = verdict_of_always("always (o1[t]:sbf = o1[t-1]:sbf "
			"&& o1[30]:sbf = o1[60]:sbf').");
		CHECK( is_f(wide) );
		CHECK( continuation_schedule_engaged == size_t{ 0 } );
		// at 50, o1[50] = o1[50]'
		auto forward = verdict_of_always("always (o1[t]:sbf = "
			"o1[t-1]:sbf' && o1[t]:sbf = o1[50]:sbf').");
		CHECK( is_f(forward) );
		CHECK( continuation_schedule_engaged == size_t{ 0 } );
	}
}

TEST_SUITE("far fixed steps: jump_stretch") {

	// Integer states, a step x -> x + 1 (so no state repeats as a value)
	// and an equivalence that makes the states periodic from mu0 with
	// period lambda0: Brent's search finds exactly (mu0, lambda0), within
	// 3 * max(mu0 + 1, lambda0, 16) steps.
	struct counted {
		size_t calls = 0;
		int64_t false_at = -1;
		schedule_step_outcome operator()(const int64_t& prev,
			int64_t& next)
		{
			++calls;
			next = prev + 1;
			return next == false_at ? schedule_step_outcome::is_false
				: schedule_step_outcome::ok;
		}
	};
	auto periodic(int64_t mu0, int64_t lambda0, int64_t undecided = -1) {
		return [=](const int64_t& a, const int64_t& b) {
			if (a == undecided || b == undecided) return false;
			if (a == b) return true;
			return a >= mu0 && b >= mu0 && (a - b) % lambda0 == 0;
		};
	}
	using jump_t = schedule_jump<int64_t>;

	TEST_CASE("brent_semantic") {
		const std::pair<int64_t, int64_t> cases[] = {
			{ 0, 1 }, { 20, 1 }, { 20, 3 }, { 40, 7 }, { 5, 33 } };
		for (const auto& c : cases) {
			const int64_t mu0 = c.first, lambda0 = c.second;
			CAPTURE(mu0);
			CAPTURE(lambda0);
			counted step;
			auto r = jump_stretch<int64_t, std::less<int64_t>>(0, 200,
				4096, std::ref(step), periodic(mu0, lambda0));
			REQUIRE( r.what == jump_t::kind::period );
			CHECK( r.mu == static_cast<size_t>(mu0) );
			CHECK( r.lambda == static_cast<size_t>(lambda0) );
			CHECK( step.calls <= 3 * std::max({ static_cast<size_t>(
				mu0 + 1), static_cast<size_t>(lambda0),
				size_t{ 16 } }) );
			// the state at n is the one at mu + (n - mu) mod lambda
			CHECK( r.at(200) == mu0 + (200 - mu0) % lambda0 );
		}
	}

	TEST_CASE("brent_semantic: an undecided equivalence gives a later start") {
		counted step;
		auto r = jump_stretch<int64_t, std::less<int64_t>>(0, 200, 4096,
			std::ref(step), periodic(20, 3, 20));
		REQUIRE( r.what == jump_t::kind::period );
		CHECK( r.mu == size_t{ 21 } );
		CHECK( r.lambda == size_t{ 3 } );
	}

	TEST_CASE("brent_semantic: walked out, F within n, size") {
		{
			// detection of (40, 7) needs 70 steps
			counted step;
			auto r = jump_stretch<int64_t, std::less<int64_t>>(0, 60,
				4096, std::ref(step), periodic(40, 7));
			CHECK( r.what == jump_t::kind::walked_out );
			CHECK( r.seq.size() == size_t{ 61 } );
			CHECK( r.at(60) == int64_t{ 60 } );
		}
		{
			// F at step 30, within n = 40: exact
			counted step;
			step.false_at = 30;
			auto r = jump_stretch<int64_t, std::less<int64_t>>(0, 40,
				4096, std::ref(step), periodic(1000, 1));
			CHECK( r.what == jump_t::kind::is_false );
		}
		{
			// F at step 30, past n = 29: never formed
			counted step;
			step.false_at = 30;
			auto r = jump_stretch<int64_t, std::less<int64_t>>(0, 29,
				4096, std::ref(step), periodic(1000, 1));
			CHECK( r.what == jump_t::kind::walked_out );
			CHECK( step.calls == size_t{ 29 } );
		}
		{
			counted step;
			auto r = jump_stretch<int64_t, std::less<int64_t>>(0, 200,
				10, std::ref(step), periodic(40, 7));
			CHECK( r.what == jump_t::kind::fallback );
			CHECK( r.reason
				== continuation_schedule_fallback_reason::size );
		}
		{
			// a repeat by identity: the state x -> (x + 1) mod 5
			auto mod5 = [](const int64_t& prev, int64_t& next) {
				next = (prev + 1) % 5;
				return schedule_step_outcome::ok;
			};
			auto never = [](const int64_t&, const int64_t&) {
				return false;
			};
			auto r = jump_stretch<int64_t, std::less<int64_t>>(2, 1000,
				4096, mod5, never);
			REQUIRE( r.what == jump_t::kind::period );
			CHECK( r.mu == size_t{ 0 } );
			CHECK( r.lambda == size_t{ 5 } );
			CHECK( r.at(1000) == int64_t{ (2 + 1000) % 5 } );
		}
	}
}

TEST_SUITE("the way that decides a clause") {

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

	// The direct fixpoint route reads a clause as a decision diagram. That
	// of a product or a quotient of two values grows exponentially with
	// their width, and the step-by-step computation closes such a clause in
	// its first step.
	TEST_CASE("a product of two values is not asked of the fixpoint route") {
		CHECK( asked_for("o1[t-1]:bv[4] + o2[t-1]:bv[4]") > size_t{ 0 } );
		CHECK( asked_for("o1[t-1]:bv[4] * {3}:bv[4]") > size_t{ 0 } );
		CHECK( asked_for("o1[t-1]:bv[4] * o2[t-1]:bv[4]") == size_t{ 0 } );
		CHECK( asked_for("o1[t-1]:bv[4] / o2[t-1]:bv[4]") == size_t{ 0 } );
	}
}
