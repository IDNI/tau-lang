// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Many runs in one process: each has streams and types of its own, and answers
// as it does alone, whatever the others are and in whatever order they are used.

#include "test_api-runs.h"

#include <random>

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "testing"

namespace {

const io_context<node_t>& session() {
	return *definitions<node_t>::instance().get_io_context();
}

// A run that takes rules on i0, given a rule that names a stream without a
// type, and what it answers then.
std::string untyped_rule() {
	run_t i = built("always (u[t] = i0[t] && o1[t]:sbf = i1[t]:sbf).");
	std::string out = give(i, { { { "i0", "always o9[t] = 1." },
		{ "i1", "0" } }, "" });
	out += give(i, { { { "i0", "F" }, { "i1", "1" } }, "" });
	return out + shown(i);
}

} // namespace

TEST_SUITE("the types of a run are its own") {

	TEST_CASE("two runs give one stream two types") {
		tau_api::reset_definitions();
		run_t bits = built("always o1[t]:sbf = i1[t]:sbf.");
		run_t numbers = built("always o1[t]:bv[8] = i1[t]:bv[8].");
		run_t programs = built("always o1[t] = i1[t].");
		for (size_t n = 0; n < 3; ++n) {
			const std::string at = "o1[" + std::to_string(n) + "]:";
			CHECK(give(bits, { { { "i1", "1" } }, "" })
				.starts_with(at + "sbf=1 "));
			CHECK(give(numbers, { { { "i1", "200" } }, "" })
				.starts_with(at + "bv[8]=200 "));
			CHECK(give(programs, { { { "i1", "T." } }, "" })
				.starts_with(at + "tau=T "));
		}
		CHECK(session().types.empty());
	}

	TEST_CASE("an update types a stream for its run alone") {
		tau_api::reset_definitions();
		run_t one = built("always o1[t]:sbf = i1[t]:sbf.");
		run_t two = built("always o1[t]:sbf = i1[t]:sbf.");
		CHECK(give(one, { {}, "always o9[t]:sbf = 1" }).starts_with("yes"));
		CHECK(give(two, { {}, "always o9[t]:bv[8] = {4}:bv[8]" })
			.starts_with("yes"));
		const event step{ { { "i1", "1" } }, "" };
		CHECK(give(one, step).find("o9[0]:sbf=1") != std::string::npos);
		CHECK(give(two, step).find("o9[0]:bv[8]=4") != std::string::npos);
		// a stream has one type within its run
		CHECK(!tau_api::update(one, "always o9[t]:bv[8] = {4}:bv[8]")
			.value_or(false));
		CHECK(session().types.empty());
	}

	// A rule with an untyped stream took the type that some other run or
	// question of the process had given the stream.
	TEST_CASE("an untyped stream of a rule depends on its run alone") {
		tau_api::reset_definitions();
		const std::string alone = untyped_rule();
		CHECK(alone.find("o9[1]:tau=T") != std::string::npos);
		run_t other = built("always o9[t]:sbf = i9[t]:sbf.");
		give(other, { { { "i9", "1" } }, "" });
		CHECK(tau_api::sat("always o9[t]:bv[8] = {3}:bv[8]")
			.has_value());
		CHECK(untyped_rule() == alone);
	}

	// What is registered on purpose still reaches the runs built after it.
	TEST_CASE("a declared stream keeps its type for later runs") {
		tau_api::reset_definitions();
		REQUIRE(tau_api::get_definition("f(x:sbf) := x'").has_value());
		run_t i = built("always o1[t]:sbf = f(i1[t]:sbf).");
		run_t j = built("always o1[t]:bv[8] = i1[t]:bv[8].");
		CHECK(give(i, { { { "i1", "0" } }, "" })
			.starts_with("o1[0]:sbf=1 "));
		CHECK(give(j, { { { "i1", "7" } }, "" })
			.starts_with("o1[0]:bv[8]=7 "));
		CHECK(give(i, { { { "i1", "1" } }, "" })
			.starts_with("o1[1]:sbf=0 "));
		tau_api::reset_definitions();
	}
}

TEST_SUITE("many runs in one process") {

	// The runs of every kind of specification, two of each, used in a random
	// order, beside questions and builds that fail. Each answer is that of a
	// new run given the same steps alone.
	void in_any_order(unsigned seed, size_t rounds) {
		CAPTURE(seed);
		tau_api::reset_definitions();
		std::mt19937 random(seed);
		auto below = [&](size_t n) { return (size_t)(random() % n); };
		std::vector<subject> kinds = subjects();
		std::erase_if(kinds, [](const subject& s) {
			return s.plays_a_game && !ltlsynt_available(); });
		struct used { const subject* s; run_t i; std::vector<event> given; };
		std::vector<used> runs;
		for (const subject& s : kinds) for (size_t n = 0; n < 2; ++n)
			runs.push_back({ &s, built(s.spec), {} });
		for (size_t n = 0; n < rounds; ++n) {
			CAPTURE(n);
			used& r = runs[below(runs.size())];
			CAPTURE(r.s->spec);
			switch (below(6)) {
			case 0: tau_api::sat("always o1[t]:sbf = i1[t]:sbf"); break;
			case 1: CHECK(!tau_api::get_interpreter(
				"always (o1[t]:sbf = 0 && o1[t]:sbf = 1).").has_value());
				break;
			default:
				r.given.push_back(r.s->events[below(r.s->events.size())]);
				CHECK(give(r.i, r.given.back())
					== replayed(r.s->spec, r.given).first);
			}
		}
		for (used& r : runs) {
			CAPTURE(r.s->spec);
			CHECK(shown(r.i) == replayed(r.s->spec, r.given).second);
		}
		CHECK(session().types.empty());
	}

	TEST_CASE("used in any order, each answers as it does alone") {
		for (unsigned seed : { 1u, 2u }) in_any_order(seed, 40);
	}

	TEST_CASE("the same with a sweep of the store at every step") {
		struct restore_t {
			size_t size = run_t::gc_min_size;
			double growth = run_t::gc_growth_factor;
			~restore_t() {
				run_t::gc_min_size = size;
				run_t::gc_growth_factor = growth;
			}
		} back;
		run_t::gc_min_size = 0;
		run_t::gc_growth_factor = 1e-9;
		in_any_order(3, 40);
	}
}
