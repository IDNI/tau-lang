// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// A step or an update that does not end well is not taken: whatever stopped it,
// and wherever, the run is where it was and goes on as a new one that was never
// given it.

#include "test_api-runs.h"

#include <filesystem>

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "testing"

namespace {

// Stops a call at the n-th time it checks its limits.
struct stop_at_check {
	static inline size_t asked = 0, stop = 0;
	static call_limits limits(size_t n) {
		asked = 0;
		stop = n;
		call_limits l;
		l.interrupted = [] { return ++asked == stop; };
		return l;
	}
	static bool stopped() { return asked >= stop; }
};

// Calls @p f stopped at its first check, then at later and later ones, until it
// ends before the check it would be stopped at; @p after_each follows each call
// that was stopped. The number of those.
template <typename F, typename G>
size_t stopped_everywhere(F&& f, G&& after_each) {
	size_t stops = 0;
	for (size_t n = 1;; n += 1 + n / 2) {
		CAPTURE(n);
		with_limits(stop_at_check::limits(n), f);
		if (!stop_at_check::stopped()) return stops;
		++stops;
		after_each();
	}
}

// An output that fails to take the value of one step, once.
struct failing_output : serialized_constant_output_stream {
	struct state_t {
		size_t fail_at;
		std::vector<std::string> values = {};
	};
	std::shared_ptr<state_t> state;
	explicit failing_output(size_t n)
		: state(std::make_shared<state_t>(state_t{ n })) {}
	std::shared_ptr<serialized_constant_output_stream> rebuild() override {
		return std::make_shared<failing_output>(*this);
	}
	bool put(const std::string& value) override {
		if (state->values.size() == state->fail_at) {
			state->fail_at = SIZE_MAX;
			return false;
		}
		state->values.push_back(value);
		return true;
	}
};

} // namespace

TEST_SUITE("a step that fails is not taken") {

	// Each step and update is stopped again and again, each time further on,
	// and then done. What a stop left behind would show in the answer, in the
	// state, or in the steps after it.
	TEST_CASE("a stop at any point") {
		for (const subject& s : subjects()) {
			if (s.plays_a_game && !ltlsynt_available()) continue;
			CAPTURE(s.spec);
			tau_api::reset_definitions();
			run_t i = built(s.spec);
			std::vector<event> given;
			// some of the events, the updates at the end among them
			const size_t stride = std::max<size_t>(1, s.events.size() / 5);
			for (size_t n = 0; n < s.events.size(); n += stride) {
				const event& e = n + stride < s.events.size()
					? s.events[n] : s.events.back();
				const std::string before = shown(i);
				run_t twin = clone_of(i);
				CHECK(stopped_everywhere([&] {
					const std::string got = give(twin, e);
					if (stop_at_check::stopped())
						CHECK(got.starts_with("error"));
					return true;
				}, [&] { CHECK(shown(twin) == before); }) > 0);
				given.push_back(e);
				CHECK(give(i, e) == replayed(s.spec, given).first);
				CHECK(shown(twin) == shown(i));
				i = std::move(twin);
			}
			for (size_t n = 0; n < 3; ++n) {
				given.push_back(s.events[n % s.events.size()]);
				CHECK(give(i, given.back())
					== replayed(s.spec, given).first);
			}
		}
	}

	// The first steps after an update read the steps before it: a step, or
	// another update, stopped there leaves them to the step taken again.
	TEST_CASE("a stop right after an update") {
		tau_api::reset_definitions();
		run_t i = just_revised();
		for (size_t t = 4; t < 9; ++t) {
			CAPTURE(t);
			const std::string before = shown(i);
			// on a clone, since the last call of each is not stopped
			run_t twin = clone_of(i);
			CHECK(stopped_everywhere([&] {
				give(twin, { {}, "always o3[t]:bv[8] = o2[t-1]:bv[8]" });
				return true;
			}, [&] { CHECK(shown(twin) == before); }) > 0);
			std::string got;
			CHECK(stopped_everywhere([&] {
				got = give(i, revised_input(t));
				return true;
			}, [&] { CHECK(shown(i) == before); }) > 0);
			CHECK_MESSAGE(got.starts_with(revised_answer(t)), got);
		}
	}

	TEST_CASE("a question about an update that is stopped") {
		tau_api::reset_definitions();
		const std::string update = "always o2[t]:bv[8] = i1[t]:bv[8]";
		run_t i = built("always ([t > 0] -> o1[t]:bv[8] = i1[t-1]:bv[8]).");
		give(i, { { { "i1", "4" } }, "" });
		const std::string before = shown(i);
		CHECK(stopped_everywhere([&] {
			return tau_api::can_extend(i, update).has_value();
		}, [&] { CHECK(shown(i) == before); }) > 0);
		CHECK(shown(i) == before);
		CHECK(give(i, { {}, update }).starts_with("yes"));
	}

	// Inputs the step refuses, for each reason it has.
	TEST_CASE("a refused input") {
		tau_api::reset_definitions();
		const std::string spec = "always (u[t] = i0[t] "
			"&& o1[t]:bv[8] = i1[t]:bv[8] "
			"&& ([t > 0] -> o2[t]:bv[8] = i1[t-1]:bv[8])).";
		run_t i = built(spec);
		std::vector<event> given{ { { { "i0", "F" }, { "i1", "4" } }, "" } };
		give(i, given[0]);
		const std::string before = shown(i);
		for (const inputs_t& refused : std::vector<inputs_t>{
			{ { "i0", "F" }, { "i1", "((" } },
			{ { "i0", "always (" }, { "i1", "1" } },
			// a rule that types a stream of the run otherwise
			{ { "i0", "always o1[t]:sbf = 0." }, { "i1", "1" } },
			{ { "i0", "F" }, { "i1", "1" }, { "i9", "1" } } })
		{
			CHECK(give(i, { refused, "" }).starts_with("error"));
			CHECK(shown(i) == before);
		}
		for (const char* rule : { "F", "always o3[t]:bv[8] = {9}:bv[8].", "F" }) {
			given.push_back({ { { "i0", rule }, { "i1", "6" } }, "" });
			CHECK(give(i, given.back()) == replayed(spec, given).first);
		}
	}

	TEST_CASE("an output that cannot be written") {
		tau_api::reset_definitions();
		auto o1 = std::make_shared<failing_output>(1);
		interpreter_options options;
		options.output_remaps["o1"] = o1;
		auto made = tau_api::get_interpreter(
			"always (o1[t]:bv[8] = i1[t]:bv[8] "
			"&& ([t > 0] -> o2[t]:bv[8] = i1[t-1]:bv[8])).", options);
		REQUIRE_MESSAGE(made.has_value(), text_of(made.report()));
		run_t i = std::move(made.value());
		CHECK(tau_api::take_step(i, { { "i1", "4" } }).has_value());
		CHECK(!tau_api::take_step(i, { { "i1", "2" } }).has_value());
		CHECK(i.time_point == 1);
		// the step is taken with another value, and reads the first one
		CHECK(words(tau_api::take_step(i, { { "i1", "3" } }))
			.starts_with("o1[1]:bv[8]=3 o2[1]:bv[8]=4"));
		CHECK(o1->state->values == std::vector<std::string>{ "4", "3" });
	}

	// The update of a step needs a file that cannot be opened: neither the
	// update nor the step is taken.
	TEST_CASE("an update whose file cannot be opened") {
		tau_api::reset_definitions();
		const auto missing = std::filesystem::temp_directory_path()
			/ "tau_no_such_directory" / "o3";
		const std::string spec = "o3 : bv[8] := out file(\""
			+ missing.generic_string() + "\").\n"
			"always (u[t] = i0[t] && o1[t]:bv[8] = i1[t]:bv[8]).";
		run_t i = built(spec);
		std::vector<event> given{ { { { "i0", "F" }, { "i1", "4" } }, "" } };
		give(i, given[0]);
		const std::string before = shown(i);
		CHECK(give(i, { { { "i0", "always o3[t]:bv[8] = {9}:bv[8]." },
			{ "i1", "5" } }, "" }).starts_with("error"));
		CHECK(shown(i) == before);
		given.push_back({ { { "i0", "always o2[t]:bv[8] = {9}:bv[8]." },
			{ "i1", "6" } }, "" });
		CHECK(give(i, given.back()) == replayed(spec, given).first);
	}

	// The loop of a run stops at the step that failed. Its inputs come from
	// a stream, which gives that step the same value again.
	TEST_CASE("the loop of a run goes on from the step that failed") {
		tau_api::reset_definitions();
		auto o1 = std::make_shared<failing_output>(2);
		interpreter_options options;
		options.output_remaps["o1"] = o1;
		options.input_remaps["i1"] = std::make_shared<vector_input_stream>(
			std::vector<std::string>{ "5", "2", "3", "4" });
		auto made = tau_api::get_interpreter(
			"always o1[t]:bv[8] = i1[t]:bv[8].", options);
		REQUIRE_MESSAGE(made.has_value(), text_of(made.report()));
		run_t i = std::move(made.value());
		auto four_steps = [&] {
			return i.run_loop(4, false, {}, [](report&&) {}).has_value(); };
		CHECK(!four_steps());
		CHECK(i.time_point == 2);
		CHECK(four_steps());
		CHECK(i.time_point == 4);
		CHECK(o1->state->values
			== std::vector<std::string>{ "5", "2", "3", "4" });
	}

	// The strategy of this run counts the steps up to 100, which read alike,
	// and has o1 where step 100 needs it (test_ltl_strategy_exec,
	// EXEC-CLN-05). Steps that are stopped, asked for and taken by a clone
	// must not move the count.
	TEST_CASE("a step on the way to a far one is counted once"
		* doctest::skip(!ltlsynt_available()))
	{
		tau_api::reset_definitions();
		const std::string spec = "(always ([t > 0] -> (o1[t]:bv[1] = 1 "
			"-> o1[t-1]:bv[1] = 0))) && (always ([t > 0] -> "
			"(o2[t]:bv[1] = 1 -> o1[t-1]:bv[1] = 1))) && (always "
			"sometimes o1[t]:bv[1] = 0) && o2[100]:bv[1] = 1.";
		run_t i = built(spec), alone = built(spec);
		REQUIRE(i.plays_data_game());
		std::vector<run_t> clones;
		std::vector<std::string> expected;
		for (size_t t = 0; t < 104; ++t) {
			CAPTURE(t);
			expected.push_back(give(alone, {}));
			CHECK(words(tau_api::query(i, {})) == expected.back());
			if (t == 50 || t == 98) clones.push_back(clone_of(i));
			// stopped at another check each time, or taken
			std::string got;
			with_limits(stop_at_check::limits(1 + t % 30),
				[&] { got = give(i, {}); return true; });
			if (stop_at_check::stopped()) {
				CHECK(got.starts_with("error"));
				REQUIRE(i.time_point == (int_t)t);
				got = give(i, {});
			}
			REQUIRE(got == expected.back());
		}
		CHECK(expected[100].find("o2[100]:bv[1]=1") != std::string::npos);
		for (run_t& c : clones)
			for (auto t = (size_t)c.time_point; t < 104; ++t)
				REQUIRE(give(c, {}) == expected[t]);
	}

	// A step that does not go on by itself, one that reads no input, is an
	// error of the interactive step(), and it was taken.
	TEST_CASE("a step that pauses was taken") {
		tau_api::reset_definitions();
		run_t i = built("always o1[t]:bv[8] = { 7 }:bv[8].");
		auto r = tau_api::step(i, {}, true);
		CHECK(!r.has_value());
		CHECK(report_has_code(r.report(), code::invalid_state));
		CHECK(i.time_point == 1);
	}

	// What a ledger takes back is all that was recorded since, the regions
	// that are left of each type among it: the next value chosen from them is
	// the one the step taken back had chosen.
	TEST_CASE("the regions of fresh values are put back") {
		const size_t tid = get_ba_type_id<node_t>(sbf_type<node_t>());
		tref whole = tree<node_t>::_1(tid), none = tree<node_t>::_0(tid);
		fresh_element_ledger ledger;
		ledger.fresh_regions[tid] = tree<node_t>::geth(whole);
		auto reach = ledger.reach();
		ledger.register_committed(none);
		ledger.fresh_regions[tid] = tree<node_t>::geth(none);
		ledger.fresh_regions[tid + 1] = tree<node_t>::geth(none);
		ledger.forget_since(std::move(reach));
		CHECK(!ledger.is_committed(none));
		REQUIRE(ledger.fresh_regions.size() == 1);
		CHECK(ledger.fresh_regions[tid]->get() == whole);
	}

	// An update can come from anybody who gives the run an input. One that
	// takes too long is refused and the step it came with is taken, so the run
	// goes on: a step that failed with it would be given it again for ever.
	TEST_CASE("an update that takes too long is refused, and the step taken") {
		const std::string hard = "always (o2[t]:bv[40] * o3[t]:bv[40] = "
			"i3[t]:bv[40] * i3[t]:bv[40] + {7}:bv[40] && "
			"o2[t]:bv[40] > {1}:bv[40] && o3[t]:bv[40] > {1}:bv[40]).";
		struct limits_back {
			~limits_back() {
				tau_api::set_update_time_limit(0);
				tau_api::set_time_limit(0);
			}
		} back;
		for (const bool of_update : { true, false }) {
			CAPTURE( of_update );
			tau_api::set_update_time_limit(of_update ? 2 : 0);
			tau_api::set_time_limit(of_update ? 0 : 20);
			auto run = tau_api::get_interpreter(
				"always (u[t] = i1[t] && o1[t]:bv[1] = 1).");
			REQUIRE( run.has_value() );
			auto& i = run.value();
			for (const std::string& given : { hard,
				std::string("always o4[t]:bv[1] = 1."), std::string("F") })
			{
				CAPTURE( given );
				const size_t t = static_cast<size_t>(i.time_point);
				auto out = tau_api::step(i, { { { "i1", t }, given } });
				REQUIRE( out.has_value() );
				CHECK( out.value().at({ "o1", t }) == "1" );
				CHECK( i.time_point == static_cast<int_t>(t) + 1 );
				if (given == hard) CHECK( tau_api::last_update(i).status
					== update_status::refused );
				if (given == "F")
					CHECK( out.value().at({ "o4", t }) == "1" );
			}
		}
	}
}
