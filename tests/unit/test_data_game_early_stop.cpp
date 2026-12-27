// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// A data game ends once its start is won by the positions found so far
// (data_game_solver::settles). The verdicts and the outputs of the runs are
// those of the game solved to its end, which data_game_test_whole_game asks
// for; over a wide type only the first ends.

#include "test_init.h"
#include "test_tau_helpers.h"

using tau_api = api<node_t>;

namespace {

struct whole_game_scope {
	bool outer = data_game_test_whole_game;
	explicit whole_game_scope(bool whole) { data_game_test_whole_game = whole; }
	~whole_game_scope() { data_game_test_whole_game = outer; }
};

// What a run of @p spec writes when i1 reads @p inputs, step by step, and
// whether it is realizable.
std::string play(const std::string& spec,
	const std::vector<std::string>& inputs, bool whole)
{
	const whole_game_scope scope(whole);
	tau_api::reset_definitions();
	const auto verdict = tau_api::realizable(spec);
	std::string out = !verdict.has_value() ? "undecided"
		: verdict.value() ? "T " : "F";
	if (out != "T ") return out;
	auto i = tau_api::get_interpreter(spec);
	if (!i.has_value()) return out + "refused";
	for (const auto& value : inputs) {
		std::map<std::string, std::string> given;
		for (const auto& stream : i.value().inputs)
			given[get_var_name<node_t>(stream.first)] = value;
		auto r = tau_api::take_step(i.value(), given);
		if (!r.has_value()) return out + "stopped";
		for (const auto& [at, v] : r.value().outputs)
			out += at.name + "=" + v.text + " ";
	}
	return out;
}

const std::vector<std::string> inputs{ "3", "0", "7", "21", "1", "1", "30",
	"2", "5", "0", "0", "9" };

} // namespace

#ifdef TAU_PACK_HAS_BA_BV
TEST_SUITE("data game: ending once the start is won") {

	TEST_CASE("the start reads the same played input in either representation") {
		struct restore_regions {
			size_t nodes = data_game_test_max_nodes;
			bool no_formulas = data_game_test_no_formulas;
			~restore_regions() {
				data_game_test_max_nodes = nodes;
				data_game_test_no_formulas = no_formulas;
			}
		} restore;
		for (bool whole : { false, true }) for (bool codes : { false, true }) {
			CAPTURE(whole);
			CAPTURE(codes);
			const whole_game_scope scope(whole);
			data_game_test_max_nodes = codes ? 0 : 1;
			data_game_test_no_formulas = codes;
			const char* goal = "F (i1[t-1]:bv[1] = 1)";
			// A 1 meets the goal at entry. After a 0 the environment
			// can play zeros forever, including on the very next move.
			for (bool one : { true, false }) {
				tau_api::reset_definitions();
				auto won = tau_api::realizable_after(goal,
					one ? "i1[0]:bv[1] = 1" : "i1[0]:bv[1] = 0");
				REQUIRE(won.has_value());
				CHECK(won.value() == one);
			}
		}
	}

	// 40 or 60 steps lead to the goals, and some positions are farther
	TEST_CASE("the same verdict and the same run as the whole game") {
		const char* specs[] = {
			// from one start, to one value
			"(o1[0]:bv[6] = {1}:bv[6]) && (G (o1[t+1]:bv[6]"
				" = o1[t]:bv[6] + {1}:bv[6])) && (F (o1[t]:bv[6]"
				" = {40}:bv[6])).",
			// from any start
			"(G (o1[t+1]:bv[6] = o1[t]:bv[6] + {3}:bv[6]))"
				" && (F (o1[t]:bv[6] = {40}:bv[6])).",
			// with a choice at each step, and an output of its own
			"(o1[0]:bv[6] = {1}:bv[6]) && (G ((o1[t+1]:bv[6]"
				" = o1[t]:bv[6] + {1}:bv[6]) || (o1[t+1]:bv[6]"
				" = o1[t]:bv[6] + {2}:bv[6]))) && (F (o1[t]:bv[6]"
				" = {60}:bv[6])) && (G (o2[t]:bv[6] >= o1[t]:bv[6])).",
			// an input that sets the pace
			"(o1[0]:bv[6] = {0}:bv[6]) && (G (o1[t+1]:bv[6]"
				" = o1[t]:bv[6] + (i1[t]:bv[6] & {1}:bv[6])"
				" + {1}:bv[6])) && (F (o1[t]:bv[6] > {50}:bv[6])).",
			// again and again
			"(o1[0]:bv[6] = {1}:bv[6]) && (G (o1[t+1]:bv[6]"
				" = o1[t]:bv[6] + {1}:bv[6])) && (G F (o1[t]:bv[6]"
				" = {40}:bv[6])).",
			// never to be reached, and reached
			"(o1[0]:bv[6] = {1}:bv[6]) && (G (o1[t+1]:bv[6]"
				" = o1[t]:bv[6] + {1}:bv[6])) && (G (o1[t]:bv[6]"
				" != {40}:bv[6])).",
			// never reached
			"(o1[0]:bv[6] = {1}:bv[6]) && (G (o1[t+1]:bv[6]"
				" = o1[t]:bv[6] + {2}:bv[6])) && (F (o1[t]:bv[6]"
				" = {40}:bv[6])).",
		};
		const size_t before = data_game_early_stops;
		for (const char* spec : specs) {
			CAPTURE(spec);
			const std::string whole = play(spec, inputs, true);
			CHECK( whole != "undecided" );
			CHECK( play(spec, inputs, false) == whole );
		}
		CHECK( data_game_early_stops > before );
	}

	TEST_CASE("the hook solves the game to its end") {
		const size_t before = data_game_early_stops;
		play("(o1[0]:bv[6] = {1}:bv[6]) && (G (o1[t+1]:bv[6]"
			" = o1[t]:bv[6] + {1}:bv[6])) && (F (o1[t]:bv[6]"
			" = {40}:bv[6])).", inputs, true);
		CHECK( data_game_early_stops == before );
	}

	TEST_CASE("a value of a wide type a few steps from the start") {
		CHECK( play("(o1[0]:bv[32] = {2}:bv[32]) && (G (o1[t+1]:bv[32]"
			" = o1[t]:bv[32] + {3}:bv[32])) && (F (o1[t]:bv[32]"
			" = {14}:bv[32])).", { "", "", "", "", "" }, false)
				== "T o1=2 o1=5 o1=8 o1=11 o1=14 " );
	}
}
#endif // TAU_PACK_HAS_BA_BV
