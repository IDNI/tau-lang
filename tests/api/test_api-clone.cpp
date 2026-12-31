// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Copies of a run: a clone goes on by itself, a run goes back to a checkpoint,
// a query changes nothing. Whatever was done before, a run answers as a new one
// that took the same steps and updates alone: that new run is where the
// expected values of these tests come from.

#include "test_api-runs.h"

#include <filesystem>
#include <fstream>
#include <random>

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "testing"

namespace {

// A run together with everything it was given, from its first step.
struct handle {
	run_t i;
	std::vector<event> given;
};

// Plays @p rounds random operations on runs, clones and checkpoints of @p s and
// checks each answer against a new run.
void play_at_random(const subject& s, unsigned seed, size_t rounds) {
	CAPTURE(s.spec);
	CAPTURE(seed);
	std::mt19937 random(seed);
	auto below = [&](size_t n) { return (size_t)(random() % n); };
	struct kept_state {
		checkpoint<node_t> at;
		std::vector<event> given;
	};
	std::vector<handle> runs;
	std::vector<kept_state> states;
	runs.push_back({ built(s.spec), {} });
	for (size_t n = 0; n < rounds; ++n) {
		CAPTURE(n);
		handle& h = runs[below(runs.size())];
		const event& e = s.events[below(s.events.size())];
		switch (below(8)) {
		case 0:
			if (runs.size() < 4)
				runs.push_back({ clone_of(h.i), h.given });
			break;
		case 1:
			states.push_back({ checkpoint_of(h.i), h.given });
			CHECK(states.back().at.time_point() == h.i.time_point);
			break;
		case 2:
			if (states.empty()) break;
			{
				const auto& to = states[below(states.size())];
				restore(h.i, to.at);
				h.given = to.given;
			}
			break;
		case 3: {
			if (!e.is_step()) break;
			const std::string before = shown(h.i);
			auto asked = h.given;
			asked.push_back(e);
			CHECK(words(tau_api::query(h.i, e.inputs))
				== replayed(s.spec, asked).first);
			CHECK(shown(h.i) == before);
			break;
		}
		default:
			h.given.push_back(e);
			CHECK(give(h.i, e) == replayed(s.spec, h.given).first);
		}
	}
	for (handle& h : runs) {
		// the state it ended in, and three steps from there
		CHECK(shown(h.i) == replayed(s.spec, h.given).second);
		for (size_t n = 0; n < 3; ++n) {
			h.given.push_back(s.events[n % s.events.size()]);
			CHECK(give(h.i, h.given.back())
				== replayed(s.spec, h.given).first);
		}
	}
}

// A file name that no file has.
std::string free_name(const std::string& name) {
	const auto path = std::filesystem::temp_directory_path()
		/ (name + "_" + std::to_string(std::random_device{}()));
	std::filesystem::remove(path);
	return path.generic_string();
}

} // namespace

TEST_SUITE("copies of a run") {

	TEST_CASE("random steps, updates, queries, clones and restores answer as "
		"a new run does")
	{
		for (const subject& s : subjects()) {
			if (s.plays_a_game && !ltlsynt_available()) continue;
			tau_api::reset_definitions();
			for (unsigned seed : { 1u, 2u }) play_at_random(s, seed, 16);
		}
	}

	// The same with the tree store swept at every step: a run, a clone and a
	// checkpoint each keep what they need.
	TEST_CASE("the same with a sweep at every step") {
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
		for (const subject& s : subjects()) {
			if (s.plays_a_game && !ltlsynt_available()) continue;
			tau_api::reset_definitions();
			play_at_random(s, 3, 16);
		}
	}

	TEST_CASE("many checkpoints, dropped and gone back to in any order") {
		tau_api::reset_definitions();
		const std::string spec
			= "always ([t > 0] -> o1[t]:bv[8] = o1[t-1]:bv[8] + i1[t]:bv[8]).";
		run_t i = built(spec);
		std::vector<checkpoint<node_t>> states;
		std::vector<std::string> next;
		for (size_t n = 0; n < 60; ++n) {
			states.push_back(checkpoint_of(i));
			next.push_back(give(i, { { { "i1",
				std::to_string(n % 7) } }, "" }));
		}
		std::mt19937 random(5);
		while (!states.empty()) {
			const size_t n = random() % states.size();
			restore(i, states[n]);
			CHECK(i.time_point == states[n].time_point());
			// the event of the step the state was taken before
			CHECK(give(i, { { { "i1", std::to_string(
				states[n].time_point() % 7) } }, "" }) == next[n]);
			states.erase(states.begin() + (std::ptrdiff_t)n);
			next.erase(next.begin() + (std::ptrdiff_t)n);
		}
	}

	// A group of updates is applied whole or not at all: on a clone, whose
	// state the run takes when every one was accepted.
	TEST_CASE("a run takes the state of its clone") {
		tau_api::reset_definitions();
		run_t i = built("always o1[t]:bv[8] = i1[t]:bv[8].");
		auto next = clone_of(i);
		for (const char* u : { "always o2[t]:bv[8] = {1}:bv[8]",
			"always o3[t]:bv[8] = i1[t]:bv[8]" })
		{
			auto done = tau_api::update(next, u);
			REQUIRE(done.has_value());
			CHECK(done.value());
		}
		CHECK(tau_api::spec_revision(i) == 0);
		CHECK(checkpoint_of(next).spec_revision() == 2);
		restore(i, checkpoint_of(next));
		CHECK(tau_api::spec_revision(i) == 2);
		CHECK(words(tau_api::take_step(i, { { "i1", "9" } }))
			== words(tau_api::take_step(next, { { "i1", "9" } })));
	}

	// The first steps after the update read the steps before it: the clone, the
	// state and the run each have them, whichever plays first.
	TEST_CASE("a copy taken right after an update goes on as the run") {
		tau_api::reset_definitions();
		run_t i = just_revised();
		run_t clone = clone_of(i);
		const auto state = checkpoint_of(i);
		CHECK(shown(clone) == shown(i));
		auto plays_on = [](run_t& run) {
			for (size_t t = 4; t < 9; ++t) {
				CAPTURE(t);
				const std::string got = give(run, revised_input(t));
				CHECK_MESSAGE(got.starts_with(revised_answer(t)), got);
			}
		};
		plays_on(clone);
		plays_on(i);
		restore(i, state);
		CHECK(i.time_point == 4);
		plays_on(i);
	}

	TEST_CASE("a run does not take the state of another run") {
		tau_api::reset_definitions();
		run_t i = built("always o1[t]:bv[8] = i1[t]:bv[8].");
		run_t other = built("always o1[t]:bv[8] = i1[t]:bv[8].");
		give(other, { { { "i1", "3" } }, "" });
		auto done = tau_api::restore(i, checkpoint_of(other));
		CHECK(!done.has_value());
		CHECK(report_has_code(done.report(), code::invalid_argument));
		CHECK(i.time_point == 0);
	}
}

TEST_SUITE("a query of a run") {

	// The answer is about the values asked for, and the run never hears of
	// them: with o5[t] = i1[t-1] a value asked for at one step would show at
	// the next.
	TEST_CASE("a value asked for is not remembered") {
		tau_api::reset_definitions();
		run_t i = built("always ([t > 0] -> o5[t]:bv[8] = i1[t-1]:bv[8]).");
		give(i, { { { "i1", "5" } }, "" });
		auto asked = tau_api::query(i, { { "i1", "255" } });
		REQUIRE_MESSAGE(asked.has_value(), text_of(asked.report()));
		CHECK(words(asked).starts_with("o5[1]:bv[8]=5"));
		CHECK(words(tau_api::take_step(i, { { "i1", "6" } }))
			.starts_with("o5[1]:bv[8]=5"));
		CHECK(words(tau_api::take_step(i, { { "i1", "7" } }))
			.starts_with("o5[2]:bv[8]=6"));
	}

	TEST_CASE("many queries of every kind leave the run as it was") {
		tau_api::reset_definitions();
		const std::string spec = "always ((!(i0[t] = 0)) "
			"? (u[t] = i0[t] && o0[t] = 0) : o0[t] = 1).";
		run_t i = built(spec), never_asked = built(spec);
		const std::string before = shown(i);
		const update_result last = tau_api::last_update(i);
		for (size_t n = 0; n < 40; ++n) {
			auto applied = tau_api::query(i,
				{ { "i0", "always o5[t]:sbf = 1." } });
			REQUIRE_MESSAGE(applied.has_value(),
				text_of(applied.report()));
			CHECK(applied.value().update
				== update_result::accepted(0, true));
			auto refused = tau_api::query(i, { { "i0",
				"always (o5[t]:sbf = 0 && o5[t]:sbf = 1)." } });
			REQUIRE(refused.has_value());
			CHECK(refused.value().update == update_result::refused(0,
				update_refusal::unsat));
			// an input that is missing, one that does not parse, a
			// stream that is not there
			auto missing = tau_api::query(i, {});
			REQUIRE(missing.has_value());
			REQUIRE(missing.value().missing.size() == 1);
			CHECK(missing.value().missing[0].name == "i0");
			CHECK(!tau_api::query(i, { { "i0", "((" } }).has_value());
			CHECK(!tau_api::query(i, { { "i0", "F" },
				{ "i44", "F" } }).has_value());
			// one that is stopped
			auto stop = std::make_shared<cancel_token>();
			stop->cancel();
			CHECK(!with_limits({ .cancel = stop }, [&] {
				return tau_api::query(i, { { "i0", "F" } });
			}).has_value());
		}
		CHECK(shown(i) == before);
		CHECK(tau_api::last_update(i) == last);
		for (const char* rule : { "F", "always o5[t]:sbf = 1.", "F" })
			CHECK(give(i, { { { "i0", rule } }, "" })
				== give(never_asked, { { { "i0", rule } }, "" }));
	}

	// What is asked types nothing for a later specification.
	TEST_CASE("a query leaves no type in the session") {
		tau_api::reset_definitions();
		run_t i = built("always u[t] = i0[t].");
		REQUIRE(tau_api::query(i, { { "i0", "always o9[t]:sbf = 1." } })
			.has_value());
		CHECK(tau_api::get_interpreter("always o9[t]:bv[8] = {1}:bv[8].")
			.has_value());
	}
}

TEST_SUITE("the streams of a clone") {

	TEST_CASE("a clone writes to none of the streams of its original") {
		tau_api::reset_definitions();
		auto o1 = std::make_shared<vector_output_stream>();
		interpreter_options options;
		options.output_remaps["o1"] = o1;
		auto made = tau_api::get_interpreter(
			"always o1[t]:bv[8] = i1[t]:bv[8].", options);
		REQUIRE_MESSAGE(made.has_value(), text_of(made.report()));
		run_t i = std::move(made.value());
		give(i, { { { "i1", "4" } }, "" });
		REQUIRE(o1->get_values().size() == 1);
		run_t clone = clone_of(i);
		CHECK(give(clone, { { { "i1", "2" } }, "" })
			.starts_with("o1[1]:bv[8]=2"));
		CHECK(give(clone, { {}, "always o2[t]:bv[8] = {1}:bv[8]" })
			.starts_with("yes"));
		give(clone, { { { "i1", "3" } }, "" });
		REQUIRE(tau_api::query(i, { { "i1", "4" } }).has_value());
		CHECK(o1->get_values().size() == 1);
		give(i, { { { "i1", "5" } }, "" });
		CHECK(o1->get_values() == std::vector<std::string>{ "4", "5" });
		// it has no input to read either: its input is at its end
		auto unread = tau_api::step_noninteractive(clone);
		CHECK(!unread.has_value());
		// streams of its own, by name
		auto own = std::make_shared<vector_output_stream>();
		interpreter_options attached;
		attached.output_remaps["o1"] = own;
		run_t second = clone_of(i, attached);
		give(second, { { { "i1", "6" } }, "" });
		CHECK(own->get_values() == std::vector<std::string>{ "6" });
		CHECK(o1->get_values().size() == 2);
	}

	// An output file is emptied when it is opened, so a clone may not even
	// open one: neither one its original writes nor one an update brings.
	TEST_CASE("a clone opens no file") {
		tau_api::reset_definitions();
		const std::string first = free_name("tau_clone_o1"),
			second = free_name("tau_clone_o2");
		auto lines = [](const std::string& name) {
			std::ifstream file(name);
			size_t n = 0;
			for (std::string line; std::getline(file, line);)
				n += !line.empty();
			return n;
		};
		{
			run_t i = built("o1 : bv[8] := out file(\"" + first + "\").\n"
				"o2 : bv[8] := out file(\"" + second + "\").\n"
				"always o1[t] = i1[t]:bv[8].");
			const event step{ { { "i1", "1" } }, "" };
			const event second_output{ {}, "always o2[t]:bv[8] = {7}:bv[8]" };
			give(i, step);
			run_t clone = clone_of(i);
			give(clone, step);
			CHECK(give(clone, second_output).starts_with("yes"));
			give(clone, step);
			CHECK(!std::filesystem::exists(second));
			// back to before the update, and on to the state of the
			// clone, which writes the second file: i opens it now
			const auto before = checkpoint_of(i);
			restore(i, checkpoint_of(clone));
			CHECK(std::filesystem::exists(second));
			give(i, step);
			restore(i, before);
			give(i, step);
		}
		// two steps of i, one after each restore; the clone wrote none
		CHECK(lines(first) == 3);
		CHECK(lines(second) == 1);
		std::filesystem::remove(first);
		std::filesystem::remove(second);
	}

	TEST_CASE("two clones give one new stream two types") {
		tau_api::reset_definitions();
		run_t i = built("always o1[t]:bv[8] = i1[t]:bv[8].");
		run_t one = clone_of(i), two = clone_of(i);
		CHECK(give(one, { {}, "always o9[t]:sbf = 1" }).starts_with("yes"));
		CHECK(give(two, { {}, "always o9[t]:bv[8] = {4}:bv[8]" })
			.starts_with("yes"));
		const event step{ { { "i1", "1" } }, "" };
		CHECK(give(one, step).find("o9[0]:sbf=1") != std::string::npos);
		CHECK(give(two, step).find("o9[0]:bv[8]=4") != std::string::npos);
		CHECK(give(i, step).find("o9") == std::string::npos);
	}

	TEST_CASE("a reset of the engine releases a clone") {
		tau_api::reset_definitions();
		run_t i = built("always o1[t]:bv[8] = i1[t]:bv[8].");
		run_t clone = clone_of(i);
		CHECK(!tau_api::released(clone));
		tau_api::reset();
		CHECK(tau_api::released(clone));
	}
}
