// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The ways to take the steps of a run, against games solved without Tau
// (test_api-ways_games.h): whatever the inputs are, each step must leave the
// run in a state the system wins from. An input a step did not ask for may
// have had any value.

#include "test_api-runs.h"
#include "test_api-ways_games.h"

#include <array>
#include <optional>
#include <random>

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "testing"

#ifdef TAU_PACK_HAS_BA_BV

namespace {

using widths_t = std::vector<std::pair<std::string, size_t>>;

widths_t widths_of(const std::string& text) {
	widths_t all;
	std::istringstream in(text);
	for (std::string word; in >> word; ) {
		const size_t colon = word.find(':');
		all.emplace_back(word.substr(0, colon),
			std::stoul(word.substr(colon + 1)));
	}
	return all;
}

// The number a printed bitvector value shows: `0`, `3` or `{ 1 }`.
std::optional<size_t> number_in(const std::string& text) {
	const size_t from = text.find_first_of("0123456789");
	if (from == std::string::npos) return {};
	return std::stoul(text.substr(from));
}

using outputs_t = std::map<std::string, std::string>;

// The states of its game a run may be in.
struct referee {
	const small_game* game;
	widths_t ins, outs;
	std::set<size_t> at{ 0 };

	explicit referee(const small_game& g)
		: game(&g), ins(widths_of(g.ins)), outs(widths_of(g.outs)) {}

	// What is wrong with a step that read @p given and played @p played;
	// empty when nothing is.
	std::string step(const inputs_t& given, const outputs_t& played) {
		size_t letter = 0, bit = 0;
		std::vector<size_t> any; // the bits of the inputs not asked for
		for (const auto& [name, width] : ins) {
			const auto it = given.find(name);
			const size_t value = it == given.end() ? 0
				: number_in(it->second).value_or(0);
			for (size_t b = 0; b < width; ++b, ++bit)
				if (it == given.end()) any.push_back(bit);
				else letter |= (value >> b & 1) << bit;
		}
		for (const auto& [name, width] : outs) {
			const auto it = played.find(name);
			if (it == played.end()) return "no value of " + name;
			const auto value = number_in(it->second);
			if (!value) return name + " = " + it->second;
			for (size_t b = 0; b < width; ++b, ++bit)
				letter |= (*value >> b & 1) << bit;
		}
		if (played.size() != outs.size()) return "an output too many";
		std::set<size_t> next;
		for (size_t s : at)
			for (size_t m = 0; m < (size_t{ 1 } << any.size()); ++m) {
				size_t l = letter;
				for (size_t b = 0; b < any.size(); ++b)
					l |= (m >> b & 1) << any[b];
				const char c = game->next[s][l];
				next.insert((size_t)(c <= '9' ? c - '0' : c - 'a' + 10));
			}
		at = std::move(next);
		for (size_t s : at) if (game->wins[s] != '1')
			return "the specification cannot be kept any more";
		return {};
	}
};

std::string shown(const inputs_t& in, const outputs_t& out) {
	std::string s;
	for (const auto& [name, v] : in) s += name + "=" + v + " ";
	s += "->";
	for (const auto& [name, v] : out) s += " " + name + "=" + v;
	return s + "; ";
}

outputs_t outputs_of(const tau_api::step_outcome& o) {
	outputs_t out;
	for (const auto& [at, v] : o.outputs) out[at.name] = v.text;
	return out;
}

outputs_t outputs_of(const std::map<stream_at, std::string>& o) {
	outputs_t out;
	for (const auto& [at, v] : o) out[at.name] = v;
	return out;
}

// The numbers of @p out: the calls print a value with or without its type.
std::map<std::string, std::optional<size_t>> values_by_name(const outputs_t& out) {
	std::map<std::string, std::optional<size_t>> all;
	for (const auto& [name, v] : out) all[name] = number_in(v);
	return all;
}

struct played_step {
	inputs_t in;
	outputs_t out;
};

// Takes a step of @p i, giving an input only once the run asks for it.
played_step asked_step(run_t& i, const inputs_t& values) {
	played_step s;
	while (true) {
		auto r = tau_api::take_step(i, s.in);
		REQUIRE_MESSAGE(r.has_value(), text_of(r.report()));
		if (r.value().missing.empty()) {
			s.out = outputs_of(r.value());
			return s;
		}
		const size_t before = s.in.size();
		for (const auto& m : r.value().missing)
			s.in[m.name] = values.at(m.name);
		REQUIRE(s.in.size() > before);
	}
}

constexpr size_t steps_of_a_run = 7;

// What o1 = 1 says about the past of i1 and i2, read up to two steps back and
// mostly in a way that folds away, and its values by the definition of the
// operators. A comparison of a starred read holds where the read is before
// step 0 (README "Lookback initialization").
struct past_rule {
	using bits_t = std::vector<std::array<bool, 2>>; // i1 and i2 at each step
	struct operand { size_t kind, stream, back; };
	char op; // S, T, H (of a) or O (of a)
	operand a, b;

	static std::string text(const operand& o) {
		const std::string x = "i" + std::to_string(o.stream + 1) + "[t"
			+ (o.back ? "-" + std::to_string(o.back) + "*" : "") + "]:bv[1]";
		return "(" + (o.kind == 0 ? x + " = " + x
			: o.kind == 1 ? x + " = 0 && " + x + " = 1"
			: o.kind == 2 ? x + " = 0 || " + x + " = 1" : x + " = 1") + ")";
	}
	std::string text() const {
		return op == 'H' || op == 'O' ? std::string{ op, ' ' } + text(a)
			: text(a) + " " + op + " " + text(b);
	}
	static bool holds(const operand& o, const bits_t& in, size_t t) {
		return t < o.back || o.kind == 0 || o.kind == 2
			|| (o.kind == 3 && in[t - o.back][o.stream]);
	}
	bool holds(const bits_t& in, size_t t) const {
		const bool x = holds(a, in, t), y = holds(b, in, t);
		auto before = [&](bool at_start) {
			return t ? holds(in, t - 1) : at_start; };
		return op == 'S' ? y || (x && before(false))
			: op == 'T' ? y && (x || before(true))
			: op == 'H' ? x && before(true) : x || before(false);
	}
};

// The inputs of a run: a value of each input at each step.
std::vector<inputs_t> drawn_inputs(const small_game& g, unsigned seed) {
	std::mt19937 random(seed);
	std::vector<inputs_t> all(steps_of_a_run);
	for (auto& step : all) for (const auto& [name, width] : widths_of(g.ins))
		step[name] = std::to_string(random() % (size_t{ 1 } << width));
	return all;
}

} // namespace

TEST_SUITE("the ways to take a step") {

	TEST_CASE("every way of taking the steps keeps the specification") {
		for (const small_game& g : small_games()) {
			if (g.synthesized && !ltlsynt_available()) continue;
			if (g.wins[0] != '1') continue;
			tau_api::reset_definitions();
			CAPTURE(g.spec);
			for (unsigned seed : { 1u, 2u }) {
				const auto values = drawn_inputs(g, seed);
				const auto others = drawn_inputs(g, seed + 100);
				CAPTURE(seed);
				std::string log, wrong;

				// one input after the other, as the run asks for them;
				// a clone goes on from the middle with other inputs
				run_t asked = built(g.spec);
				referee judge(g);
				std::vector<played_step> run;
				for (size_t t = 0; t < steps_of_a_run && wrong.empty(); ++t)
				{
					if (t == steps_of_a_run / 2) {
						run_t other = clone_of(asked);
						referee its_judge = judge;
						std::string its_log = log, its_wrong;
						for (size_t k = t; k < steps_of_a_run
							&& its_wrong.empty(); ++k)
						{
							auto s = asked_step(other, others[k]);
							its_log += shown(s.in, s.out);
							its_wrong = its_judge.step(s.in, s.out);
						}
						CHECK_MESSAGE(its_wrong.empty(), "a clone: ",
							its_wrong, " after ", its_log);
					}
					run.push_back(asked_step(asked, values[t]));
					log += shown(run.back().in, run.back().out);
					wrong = judge.step(run.back().in, run.back().out);
				}
				CHECK_MESSAGE(wrong.empty(), "take_step: ", wrong,
					" after ", log);
				if (!wrong.empty()) continue;

				// all inputs of the run at once, the ones the step does not
				// read too; an input that no program depends on is none of
				// the run (`{0} = {0}` beside it), and its name is refused
				run_t whole = built(g.spec);
				const auto of_run = tau_api::input_types(whole);
				judge = referee(g);
				log.clear();
				for (size_t t = 0; t < steps_of_a_run && wrong.empty(); ++t)
				{
					inputs_t given = values[t];
					std::erase_if(given, [&](const auto& in) {
						return !of_run.contains(in.first); });
					auto r = tau_api::take_step(whole, given);
					REQUIRE_MESSAGE(r.has_value(), text_of(r.report()));
					CHECK(r.value().missing.empty());
					const auto out = outputs_of(r.value());
					log += shown(values[t], out);
					wrong = judge.step(values[t], out);
				}
				CHECK_MESSAGE(wrong.empty(), "take_step with every input: ",
					wrong, " after ", log);

				// step() with the inputs get_inputs_for_step() names, and
				// step_noninteractive() from streams that hold the same
				// values: both play what take_step() played
				interpreter_options options;
				for (const auto& [name, width] : widths_of(g.ins)) {
					std::vector<std::string> column;
					for (const auto& s : run)
						if (auto it = s.in.find(name); it != s.in.end())
							column.push_back(it->second);
					options.input_remaps[name]
						= std::make_shared<vector_input_stream>(column);
				}
				auto made = tau_api::get_interpreter(g.spec, options);
				REQUIRE_MESSAGE(made.has_value(), text_of(made.report()));
				run_t streamed = std::move(made.value());
				run_t named = built(g.spec);
				for (size_t t = 0; t < run.size(); ++t) {
					CAPTURE(t);
					auto reads = tau_api::get_inputs_for_step(named);
					REQUIRE_MESSAGE(reads.has_value(),
						text_of(reads.report()));
					std::map<stream_at, std::string> given;
					for (const auto& at : reads.value())
						given[at] = values[t].at(at.name);
					CHECK(given.size() == run[t].in.size());
					auto r = tau_api::step(named, given, false);
					REQUIRE_MESSAGE(r.has_value(), text_of(r.report()));
					CHECK(values_by_name(outputs_of(r.value())) == values_by_name(run[t].out));
					auto s = tau_api::step_noninteractive(streamed);
					REQUIRE_MESSAGE(s.has_value(), text_of(s.report()));
					CHECK(values_by_name(outputs_of(s.value())) == values_by_name(run[t].out));
				}
			}
		}
	}

	TEST_CASE("an update that changes nothing keeps a rule about the past") {
		std::mt19937 rng(1);
		auto any = [&](size_t n) { return static_cast<size_t>(rng() % n); };
		auto operand = [&](size_t kinds) {
			return past_rule::operand{ any(kinds), any(2), any(3) }; };
		for (size_t n = 0; n < 40; ++n) {
			// the reads of b all fold away
			const past_rule rule{ "TTTSHO"[any(6)], operand(4), operand(3) };
			past_rule::bits_t in(5);
			for (auto& at : in) at = { any(2) == 1, any(2) == 1 };
			const std::string spec = "always (o1[t]:bv[1] = 1 <-> ("
				+ rule.text() + ")).";
			for (bool updated : { false, true }) {
				CAPTURE(spec);
				CAPTURE(updated);
				tau_api::reset_definitions();
				run_t i = built(spec);
				for (size_t t = 0; t < in.size(); ++t) {
					CAPTURE(t);
					const auto s = asked_step(i, {
						{ "i1", in[t][0] ? "1" : "0" },
						{ "i2", in[t][1] ? "1" : "0" }, { "i3", "0" } });
					CHECK(number_in(s.out.at("o1"))
						== size_t{ rule.holds(in, t) });
					if (!updated || t > 0) continue;
					auto r = tau_api::update(i, "always "
						"(i3[t]:bv[1] = 1 -> o1[t]:bv[1] = 0)");
					REQUIRE_MESSAGE(r.has_value(), text_of(r.report()));
					CHECK(r.value());
				}
			}
		}
	}

	TEST_CASE("a specification no program keeps has no run") {
		for (const small_game& g : small_games()) {
			if (g.synthesized && !ltlsynt_available()) continue;
			if (g.wins[0] == '1') continue;
			tau_api::reset_definitions();
			CAPTURE(g.spec);
			CHECK_FALSE(tau_api::get_interpreter(g.spec).has_value());
			auto r = tau_api::realizable(g.spec);
			REQUIRE_MESSAGE(r.has_value(), text_of(r.report()));
			CHECK_FALSE(r.value());
		}
	}
}

#endif // TAU_PACK_HAS_BA_BV
