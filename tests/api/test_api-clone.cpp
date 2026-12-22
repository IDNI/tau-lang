// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Copies of a run: a clone goes on by itself, a run goes back to a checkpoint,
// a query changes nothing. Whatever was done before, a run answers as a new one
// that took the same steps and updates alone: that new run is where the
// expected values of these tests come from.

#include "test_init.h"
#include "test_tau_helpers.h"

#include <filesystem>
#include <fstream>
#include <random>

using tau_api = api<node_t>;

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "testing"

namespace {

using run_t = interpreter<node_t>;
using inputs_t = std::map<std::string, std::string>;

std::string text_of(const report& rep) {
	std::ostringstream os;
	os << rep;
	return os.str();
}

run_t built(const std::string& spec) {
	auto made = tau_api::get_interpreter(spec);
	REQUIRE_MESSAGE(made.has_value(), text_of(made.report()));
	return std::move(made.value());
}

run_t clone_of(const run_t& i, const interpreter_options& options = {}) {
	auto made = tau_api::clone(i, options);
	REQUIRE_MESSAGE(made.has_value(), text_of(made.report()));
	return std::move(made.value());
}

checkpoint<node_t> checkpoint_of(const run_t& i) {
	auto made = tau_api::checkpoint_of(i);
	REQUIRE_MESSAGE(made.has_value(), text_of(made.report()));
	return std::move(made.value());
}

void restore(run_t& i, const checkpoint<node_t>& at) {
	auto done = tau_api::restore(i, at);
	REQUIRE_MESSAGE(done.has_value(), text_of(done.report()));
}

// Something a run is given: the inputs of a step, or an update.
struct event {
	inputs_t inputs;
	std::string update;
	bool is_step() const { return update.empty(); }
};

std::string words(const update_result& u) {
	return std::string(update_status_name(u.status)) + "/"
		+ (u.reason ? std::string(update_refusal_name(*u.reason)) : "") + "/"
		+ std::to_string(u.revision_before) + "/"
		+ std::to_string(u.revision_after);
}

// All that the outcome of a step says, in one line.
std::string words(const result<tau_api::step_outcome>& r) {
	if (!r.has_value()) return "error";
	std::string out;
	for (const auto& [at, v] : r.value().outputs) out += at.name + "["
		+ std::to_string(at.time_point) + "]:" + v.type + "=" + v.text + " ";
	for (const auto& at : r.value().missing) out += "missing " + at.name + " ";
	return out + words(r.value().update);
}

std::string give(run_t& i, const event& e) {
	if (e.is_step()) return words(tau_api::take_step(i, e.inputs));
	auto r = tau_api::update(i, e.update);
	return (r.has_value() ? r.value() ? "yes " : "no " : "error ")
		+ words(tau_api::last_update(i));
}

// All that a run shows of its state.
std::string shown(run_t& i) {
	std::string out = std::to_string(i.time_point) + " "
		+ std::to_string(tau_api::spec_revision(i)) + " "
		+ tau_api::current_spec(i) + " asks for";
	auto asked = tau_api::get_inputs_for_step(i);
	REQUIRE_MESSAGE(asked.has_value(), text_of(asked.report()));
	std::set<std::string> names;
	for (const auto& at : asked.value()) names.insert(at.name);
	for (const auto& name : names) out += " " + name;
	return out;
}

// A specification, and the events the tests give its runs.
struct subject {
	std::string spec;
	std::vector<event> events;
	bool plays_a_game = false;
};

// The inputs of a step: each of @p names with one of @p values.
std::vector<event> steps(const std::vector<std::string>& names,
	const std::vector<std::string>& values)
{
	std::vector<event> all{ {} };
	for (const auto& name : names) {
		std::vector<event> more;
		for (const auto& e : all) for (const auto& v : values) {
			more.push_back(e);
			more.back().inputs[name] = v;
		}
		all = std::move(more);
	}
	return all;
}

std::vector<subject> subjects() {
	std::vector<subject> all;
	auto add = [&](std::string spec, std::vector<event> events,
		std::vector<std::string> updates, bool game = false)
	{
		for (auto& u : updates) events.push_back({ {}, std::move(u) });
		all.push_back({ std::move(spec), std::move(events), game });
	};
	// a router: rules arrive on an input
	auto rules = steps({ "i0", "i7" }, { "F" });
	for (const char* rule : { "always o5[t]:sbf = i7[t]:sbf.",
		"always o6[t]:sbf = i7[t-1]:sbf.",
		"always (o5[t]:sbf = 0 && o5[t]:sbf = 1).",
		"always o5[t]:sbf = 0." })
		for (const char* i7 : { "0", "1" })
			rules.push_back({ { { "i0", rule }, { "i7", i7 } }, "" });
	add("always ((!(i0[t] = 0)) ? (u[t] = i0[t] && o0[t] = 0) : o0[t] = 1).",
		rules, { "always o7[t]:sbf = 1" });
	// an update that arrives one step late, and `this` in it
	add("always (u[t] = i0[t-1] && o1[t]:sbf = i1[t]:sbf).",
		{ { { { "i0", "F" }, { "i1", "0" } }, "" },
		  { { { "i0", "always o2[t]:sbf = i1[t]:sbf." }, { "i1", "1" } }, "" },
		  { { { "i0", "always o2[t]:sbf = 0." }, { "i1", "1" } }, "" } }, {});
	// lookbacks, an output left open, a fixed step, a goal
	add("always (o1[t]:bv[8] = i1[t-1]:bv[8] && o2[t]:bv[8] > i1[t]:bv[8]) "
		"&& o3[4]:bv[8] = 7 && (sometimes o4[t]:bv[8] = 3).",
		steps({ "i1" }, { "0", "5", "200" }),
		{ "always o2[t]:bv[8] = 255", "always o5[t]:bv[8] = o1[t-2]:bv[8]",
		  "always o1[t]:bv[8] = 1" });
	// a past operator and an uninterpreted constant
	add("always ((o1[t]:bv[1] = 1 <-> ((i1[t]:bv[1] = 1) since "
		"(i2[t]:bv[1] = 1))) && o2[t]:bv[8] = <:c>:bv[8]).",
		steps({ "i1", "i2" }, { "0", "1" }),
		{ "always o3[t]:bv[8] = <:c>:bv[8]" });
	// a strategy with a state
	add("G((i1[t]:bv[1] = 1 -> F(o1[t]:bv[1] = 1)) && F(o1[t]:bv[1] = 0)).",
		steps({ "i1" }, { "0", "1" }), { "always o2[t]:bv[1] = 1" }, true);
	return all;
}

// A run together with everything it was given, from its first step.
struct handle {
	run_t i;
	std::vector<event> given;
};

// The last answer and the state of a new run of @p spec that is given the
// events @p given alone.
std::pair<std::string, std::string> replayed(const std::string& spec,
	const std::vector<event>& given)
{
	run_t i = built(spec);
	std::string last;
	for (const event& e : given) last = give(i, e);
	return { last, shown(i) };
}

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
	return path.string();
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
			= "always o1[t]:bv[8] = o1[t-1]:bv[8] + i1[t]:bv[8].";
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
		for (const char* u : { "always o2[t]:bv[8] = 1",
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
		run_t i = built("always o5[t]:bv[8] = i1[t-1]:bv[8].");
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
		CHECK(tau_api::get_interpreter("always o9[t]:bv[8] = 1.")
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
		give(i, { { { "i1", "1" } }, "" });
		REQUIRE(o1->get_values().size() == 1);
		run_t clone = clone_of(i);
		CHECK(give(clone, { { { "i1", "2" } }, "" })
			.starts_with("o1[1]:bv[8]=2"));
		CHECK(give(clone, { {}, "always o2[t]:bv[8] = 1" })
			.starts_with("yes"));
		give(clone, { { { "i1", "3" } }, "" });
		REQUIRE(tau_api::query(i, { { "i1", "4" } }).has_value());
		CHECK(o1->get_values().size() == 1);
		give(i, { { { "i1", "5" } }, "" });
		CHECK(o1->get_values() == std::vector<std::string>{ "1", "5" });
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
			const event second_output{ {}, "always o2[t]:bv[8] = 7" };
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
		CHECK(give(two, { {}, "always o9[t]:bv[8] = 4" })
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
