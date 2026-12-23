// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// An update written as an expression of specifications (`A | B`, `A'`) is
// compiled with hidden streams. Their names enter the hashes of the trees, and
// so the order in which a run tries its alternatives: they must come from the
// run alone. Two processes that play the same run then make the same choices,
// whatever else each of them did.

#include "test_init.h"
#include "test_tau_helpers.h"

using tau_api = api<node_t>;

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "testing"

#ifdef TAU_PACK_HAS_BA_SBF

namespace {

std::string text_of(const report& rep) {
	std::ostringstream os;
	os << rep;
	return os.str();
}

using run_t = interpreter<node_t>;

run_t built(const std::string& spec) {
	auto made = tau_api::get_interpreter(spec);
	REQUIRE_MESSAGE(made.has_value(), text_of(made.report()));
	return std::move(made.value());
}

// One step with @p rule on i0 and @p other on every other input; the outputs.
std::string give(run_t& i, const std::string& rule,
	const std::string& other = "0")
{
	std::map<std::string, std::string> inputs;
	for (const auto& stream : i.inputs) {
		const std::string name = get_var_name<node_t>(stream.first);
		inputs[name] = name == "i0" ? rule : other;
	}
	auto r = tau_api::take_step(i, inputs);
	REQUIRE_MESSAGE(r.has_value(), text_of(r.report()));
	std::string out;
	for (const auto& [at, v] : r.value().outputs)
		out += at.name + "=" + v.text + ",";
	return out + std::string(update_status_name(r.value().update.status))
		+ ";";
}

// The hidden streams of @p ctx with their types, in one line.
std::string hidden_of(const io_context<node_t>& ctx) {
	std::string names;
	auto add = [&](const auto& remaps) {
		for (const auto& [name, _] : remaps)
			if (is_program_set_stream(name)) names += name + " ";
	};
	add(ctx.input_remaps);
	add(ctx.output_remaps);
	return names;
}

const std::string rules = "always (u[t] = i0[t] && o2[t]:sbf = i2[t]:sbf).";
// a union, with a selector; its second operand leaves o4 open
const std::string either = "{ always o2[t]:sbf = 0 }:tau "
	"| { always (o3[t]:sbf = 0 && o4[t]:sbf != 0) }:tau";
// a complement, with predictions of the inputs
const std::string anything_but = "{ always o2[t]:sbf = 0 }:tau'";

// A run with two expression updates: its hidden names, its outputs, the
// specification it shows.
std::string play() {
	run_t i = built(rules);
	std::string out = give(i, either) + give(i, "F", "1");
	out += give(i, anything_but) + give(i, "F", "1") + give(i, "F", "0");
	return "HIDDEN " + hidden_of(i.ctx) + "| " + out + "| "
		+ tau_api::current_spec(i);
}

// What another process can have done before: runs with expression updates of
// their own, accepted, repeated and refused, over inputs of other types.
std::vector<run_t> other_work() {
	std::vector<run_t> alive;
	for (const char* type : { "tau", "sbf" }) {
		tau_api::reset_definitions();
		alive.push_back(built("always (u[t] = i0[t] && o7[t]:" +
			std::string(type) + " = i2[t]:" + type + ")."));
		run_t& i = alive.back();
		const std::string zero = "{ always o7[t]:" + std::string(type)
			+ " = 0 }:tau";
		give(i, zero + " | { always o8[t]:sbf = 0 }:tau");
		give(i, zero + "'");
		give(i, "{ always i2[t]:" + std::string(type) + " = 0 }:tau "
			"| { always (o8[t]:sbf = 0 && o8[t]:sbf = 1) }:tau");
		give(i, zero + "'");
	}
	tau_api::reset_definitions();
	return alive;
}

// The line a worker of this suite prints, run in a process of its own.
std::string line_of(const std::string& worker) {
	auto run = tau_test_run({ tau_test_exe_path(), "-tc=" + worker }, "",
		300);
	INFO(worker << " stderr: " << run.err);
	CHECK(run.exit_code == 0);
	std::istringstream lines(run.out);
	for (std::string line; std::getline(lines, line);)
		if (line.starts_with("HIDDEN ")) return line;
	return "no line of " + worker + " in: " + run.out;
}

} // namespace

TEST_SUITE("the hidden streams of a run") {

	TEST_CASE("hidden names worker of a fresh process"
		* doctest::skip(!ltlsynt_available()))
	{
		std::cout << play() << std::endl;
	}

	TEST_CASE("hidden names worker after other work"
		* doctest::skip(!ltlsynt_available()))
	{
		const auto alive = other_work();
		std::cout << play() << std::endl;
	}

	TEST_CASE("two processes that play one run name its hidden streams alike"
		* doctest::skip(!ltlsynt_available()
			|| tau_test_exe_path().empty()))
	{
		const std::string fresh
			= line_of("hidden names worker of a fresh process");
		// the updates were compiled, or the test says nothing
		CHECK(fresh.find("w_psup") != std::string::npos);
		CHECK(line_of("hidden names worker after other work") == fresh);
	}

	TEST_CASE("so do two runs of one process"
		* doctest::skip(!ltlsynt_available()))
	{
		tau_api::reset_definitions();
		const std::string first = play();
		CHECK(first.find("w_psup") != std::string::npos);
		CHECK(play() == first);
		const auto alive = other_work();
		CHECK(play() == first);
	}

	// The names and their types are the run's own: the session, which types
	// every later specification, holds none after a call.
	TEST_CASE("a run leaves none of its hidden streams in the session"
		* doctest::skip(!ltlsynt_available()))
	{
		tau_api::reset_definitions();
		const auto& session
			= *definitions<node_t>::instance().get_io_context();
		run_t i = built(rules);
		// a complement: a union is one of its sides, with nothing hidden
		give(i, anything_but);
		CHECK(!hidden_of(i.ctx).empty());
		CHECK(hidden_of(session).empty());
		give(i, "F");
		CHECK(hidden_of(session).empty());
		// a run of a term is compiled as a whole
		run_t whole = built("{ always o5[t]:sbf = i5[t]:sbf }:tau'.");
		CHECK(!hidden_of(whole.ctx).empty());
		CHECK(hidden_of(session).empty());
		give(whole, "F");
		CHECK(hidden_of(session).empty());
		// two runs, stepped in turn, keep apart
		give(i, either);
		give(whole, "F");
		give(i, "F");
		CHECK(hidden_of(session).empty());
	}

	// reset() solves the game of the run again.
	TEST_CASE("a run with hidden streams is reset"
		* doctest::skip(!ltlsynt_available()))
	{
		tau_api::reset_definitions();
		run_t whole = built("{ always o5[t]:sbf = 0 }:tau "
			"| { always o6[t]:sbf = 0 }:tau.");
		const std::string first = give(whole, "F") + give(whole, "F");
		auto again = tau_api::reset_interpreter(whole);
		REQUIRE_MESSAGE(again.has_value(), text_of(again.report()));
		CHECK(give(whole, "F") + give(whole, "F") == first);
	}
}

#endif // TAU_PACK_HAS_BA_SBF
