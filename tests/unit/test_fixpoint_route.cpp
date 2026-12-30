// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The direct fixpoint route (src/fixpoint_route.h): what it decides, read as
// `realizable` and `sat` hand the formula over, what it leaves to the LTL
// pipeline, and what a run that plays its strategy writes.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "api.h"
#include "fixpoint_route.h"
#include "scoped_value.h"

#include <algorithm>
#include <random>
#include <string>
#include <utility>
#include <vector>

using namespace idni::tau_lang;

namespace {

// Each case leaves the session as it was: the types of its streams would
// type those of the next one.
struct own_session { definitions_scope<node_t> session; };

// The formula `realizable` and `sat` give the route for @p spec: read as
// written, its definitions applied and its top-level
// always statements merged.
tref prepared(const char* spec) {
	CAPTURE(spec);
	// a stream keeps its type for the session, and a case may read two texts
	// that give one stream different types
	const definitions_scope<node_t> session;
	auto written = api<node_t>::get_spec_as_written(spec);
	REQUIRE(written.has_value());
	auto kept = api<node_t>::prepare_decision(written.value());
	REQUIRE(kept.has_value());
	tref fm = kept.value();
	if (tau::get(fm).is(tau::spec)) {
		auto main = api<node_t>::apply_all_defs(fm);
		REQUIRE(main.has_value());
		fm = main.value();
	}
	return inputs_before_start_as_outputs<node_t>(
		flatten_always_conjuncts<node_t>(fm));
}

fixpoint_verdict verdict(tref fm, int_t start_time = 0) {
	auto v = fixpoint_route_realizable<node_t>(fm, start_time);
	REQUIRE(v.has_value());
	return v.value();
}

fixpoint_verdict verdict(const char* spec, int_t start_time = 0) {
	CAPTURE(spec);
	return verdict(prepared(spec), start_time);
}

bool wins(const char* spec, int_t start_time = 0) {
	CAPTURE(spec);
	const tref fm = prepared(spec);
	const fixpoint_verdict v = verdict(fm, start_time);
	CHECK_MESSAGE(v != fixpoint_verdict::not_taken, spec);
	const bool system_won = v == fixpoint_verdict::realizable;
	// exactly one of the system and the environment wins
	if (start_time == 0) {
		namespace fr = fixpoint_route_detail;
		const tref opposite = ltl_finite_routing()
			? fr::environment_specification_over_finite_traces<node_t>(fm)
			: fr::environment_specification<node_t>(fm);
		const fr::infinite_traces_scope infinite;
		const auto other = fr::play<node_t>(opposite, 0, nullptr, false);
		REQUIRE(other.has_value());
		CHECK_MESSAGE(other.value() == (system_won ? fixpoint_verdict::unrealizable
			: fixpoint_verdict::realizable), spec);
	}
	return system_won;
}

void won(const std::string& spec, int_t start = 0) {
	CAPTURE(spec);
	CAPTURE(start);
	CHECK(wins(spec.c_str(), start));
}

void lost(const std::string& spec, int_t start = 0) {
	CAPTURE(spec);
	CAPTURE(start);
	CHECK_FALSE(wins(spec.c_str(), start));
}

// The verdict of the strategy of @p spec, which goes to @p strategy.
fixpoint_verdict strategy_of(const char* spec,
	std::shared_ptr<data_game_strategy<node_t>>& strategy,
	bool needs_machine = false)
{
	auto v = fixpoint_route_strategy<node_t>(prepared(spec), strategy,
		needs_machine);
	REQUIRE(v.has_value());
	return v.value();
}

// What `run` writes to o1 in @p steps steps of @p spec, i1 reading
// @p inputs, when the route gives the strategy it plays.
strings run_o1(const char* spec, const strings& inputs, size_t steps) {
	interpreter_options options;
	if (!inputs.empty()) options.input_remaps["i1"]
		= std::make_shared<vector_input_stream>(inputs);
	auto o1 = std::make_shared<vector_output_stream>();
	options.output_remaps["o1"] = o1;
	auto played = [] {
		auto it = ltl_route_tally.find("direct fixpoints");
		return it == ltl_route_tally.end() ? 0 : it->second;
	};
	CAPTURE(spec);
	const size_t before = played();
	auto i = api<node_t>::get_interpreter(spec, options);
	REQUIRE(i.has_value());
	CHECK(played() > before);
	auto ran = i.value().run_loop(steps);
	REQUIRE(ran.has_value());
	CHECK(ran.value());
	auto values = o1->get_values();
	REQUIRE(values.size() >= steps);
	return values;
}

bool holds_from(const strings& values, size_t from, const char* value) {
	return std::find(values.begin() + (std::ptrdiff_t) from, values.end(),
		value) != values.end();
}

} // namespace

TEST_SUITE("fixpoint route: verdicts") {

	TEST_CASE_FIXTURE(own_session, "a step reads the common bit before the eight rows it changes") {
		// Copy the previous word or complement it, as the input says.
		// The address is local to the comparison. No move chooses it.
		std::shared_ptr<data_game_strategy<node_t>> strategy;
		REQUIRE(strategy_of("G ([t > 0] -> (all a:bv[1] all b:bv[1] all c:bv[1] "
			"o1[t]:bf<bv[1]>[3->1](a,b,c) = "
			"(o1[t-1]:bf<bv[1]>[3->1](a,b,c) ^ i1[t]:bv[1]))).",
			strategy) == fixpoint_verdict::realizable);
		const auto* codes = dynamic_cast<const code_strategy<node_t>*>(strategy.get());
		REQUIRE(codes != nullptr);
		const auto& w = codes->w;
		CHECK(w.bound.empty());
		const auto input = w.var(w.index.at("i1"), 0, 0);
		size_t rows = 0;
		for (const auto& [name, s] : w.index) if (name.starts_with("o1.b")) {
			++rows;
			CHECK(input < w.var(s, 0, 0));
		}
		CHECK(rows == 8);
	}

	TEST_CASE_FIXTURE(own_session, "an archive is forced at the first required step in every row") {
		// Over sbf the entries cannot be enumerated. The universal
		// equation at step 3 alone determines the entire witness.
		const tref fm = prepared("ex f:bf<sbf>[3->1] "
			"(G ([t >= 3] -> f = o1[t]:bf<sbf>[3->1])).");
		auto b = temporal_binders<node_t>::prepare(fm, true);
		REQUIRE(b.has_value());
		CHECK_FALSE(b.value().remaining);
		CHECK_FALSE(b.value().finite);
		size_t recorded = 0;
		for (tref v : get_free_vars<node_t>(b.value().fm))
			if (is_child<node_t, tau::io_var>(v) && is_io_initial<node_t>(v)) {
				CHECK(get_io_time_point<node_t>(v) == 3);
				++recorded;
			}
		CHECK(recorded == 8);
	}

	TEST_CASE_FIXTURE(own_session, "whole sets compared for equality have one code each") {
		const tref fm = prepared("G (o1[t]:sbf = i1[t]:sbf && o1[t] != {a}:sbf"
			" && o1[t] != {b}:sbf && o1[t] != {c}:sbf && o1[t] != {d}:sbf"
			" && o1[t] != {e}:sbf && o1[t] != {f}:sbf && o1[t] != {g}:sbf).");
		report rep;
		const auto w = make_code_window<node_t>({ { fm, "" } }, rep, true);
		REQUIRE(w.has_value());
		REQUIRE(w->streams.size() == 2);
		CHECK(w->sets.empty());
		// The seven generators, 0 and 1, and room for two other values.
		CHECK(w->named_count(w->streams.front().tid) == 9);
		CHECK(w->code_vars() == 8);
	}

	TEST_CASE_FIXTURE(own_session, "recurring goals and assumptions") {
		won("(always sometimes i1[t]:sbf = 1) -> (always sometimes"
			" (o1[t]:sbf = 1 && i1[t] = 1)).");
		lost("always sometimes (o1[t]:sbf = 1 && i1[t]:sbf = 1).");
		won("(always sometimes o1[t]:sbf = 0) && (always sometimes o1[t] = 1).");
		won("(G (o1[t]:sbf = i1[t]:sbf)) && (G (F (o2[t]:sbf = 1))) && (G (F (o2[t] = 0))).");
	}

	TEST_CASE_FIXTURE(own_session, "a safety statement that blocks a goal") {
		won("(always ([t > 0] -> o1[t]:sbf = o1[t-1])) && (always sometimes o1[t] = 1).");
		lost("(always ([t > 0] -> o1[t]:sbf = o1[t-1]))"
			" && (always sometimes o1[t] = 1) && o1[0] = 0.");
	}

	TEST_CASE_FIXTURE(own_session, "a sometimes assumption") {
		won("(sometimes i1[t]:sbf = 1) -> (sometimes (o1[t]:sbf = 1 && i1[t] = 1)).");
		lost("(sometimes i1[t]:sbf = 1) -> (always sometimes (o1[t]:sbf = 1 && i1[t] = 1)).");
	}

	TEST_CASE_FIXTURE(own_session, "statements beside the implication") {
		won("(always o2[t]:sbf = 0) && ((always sometimes"
			" i1[t]:sbf = 1) -> (always sometimes (o1[t]:sbf = 1 && i1[t] = 1))).");
		lost("(always ([t > 0] -> o2[t]:sbf = i1[t-1]:sbf))"
			" && ((always sometimes i1[t] = 1) -> (always sometimes o2[t] = 0)).");
		lost("(always sometimes (o2[t]:sbf = 1 && i2[t]:sbf = 1))"
			" && ((always sometimes i1[t]:sbf = 1) -> (always sometimes o1[t]:sbf = 1)).");
	}

	TEST_CASE_FIXTURE(own_session, "two implications") {
		won("((always sometimes i1[t]:sbf = 1) -> (always sometimes"
			" (o1[t]:sbf = 1 && i1[t] = 1))) && ((always sometimes"
			" i2[t]:sbf = 1) -> (always sometimes (o2[t]:sbf = 1 && i2[t] = 1))).");
	}

	TEST_CASE_FIXTURE(own_session, "negations and disjunctions of statements") {
		won("!(sometimes o1[t]:sbf = 0).");
		lost("!(sometimes i1[t]:sbf = 0).");
		won("(always o1[t]:sbf = 0) || (always o1[t] = 1).");
		// neither side is realizable alone
		won("(always (i1[t]:sbf = 0 && o1[t]:sbf = 0))"
			" || (sometimes (i1[t] != 0 && o1[t] = 1)).");
		lost("(always i1[t]:sbf = 0) || (always i1[t] = 1).");
	}

	TEST_CASE_FIXTURE(own_session, "sometimes always") {
		won("sometimes always o1[t]:sbf = i1[t]:sbf.");
		lost("sometimes always i1[t]:sbf = 0.");
		won("(sometimes always i1[t]:sbf = 1)"
			" -> (sometimes always (o1[t]:sbf = 1 && i1[t] = 1)).");
		lost("(always sometimes i1[t]:sbf = 1) -> (sometimes always i1[t] = 1).");
		lost("(sometimes always o1[t]:sbf = 0) && (always sometimes o1[t] = 1).");
	}

	TEST_CASE_FIXTURE(own_session, "a response") {
		won("always (i1[t]:sbf = 1 -> (sometimes o1[t]:sbf = 1)).");
		lost("always (i1[t]:sbf = 1 -> (sometimes (o1[t]:sbf = 1 && i2[t]:sbf = 1))).");
		won("(always sometimes i2[t]:sbf = 1) -> (always (i1[t]:sbf = 1"
			" -> (sometimes (o1[t]:sbf = 1 && i2[t] = 1)))).");
	}

	TEST_CASE_FIXTURE(own_session, "until, release and weak until") {
		won("(o1[t]:sbf = 0) until (o1[t] = 1).");
		lost("(o1[t]:sbf = 0) until (i1[t]:sbf = 1).");
		won("(o1[t]:sbf = 0) weak_until (i1[t]:sbf = 1).");
		won("(o1[t]:sbf = 1) release (o2[t]:sbf = i1[t]:sbf).");
		lost("(o1[t]:sbf = 1) release (i1[t]:sbf = 0).");
	}

	// one value of a stream may be the worst, or the best, in all of its
	// comparisons
	TEST_CASE_FIXTURE(own_session, "a stream one value decides") {
		won("always (i1[t]:sbf = 1 -> sometimes o1[t]:sbf = 1).");
		won("(always (i1[t]:sbf = 1 -> sometimes o1[t]:sbf = 1))"
			" && (always (i1[t] != 0 -> sometimes o1[t] = 0)).");
		lost("(always (i1[t]:sbf = 1 -> sometimes always"
			" o1[t]:sbf = 1)) && (always (i1[t] != 0 -> sometimes o1[t] = 0)).");
		// no input is 1 and 0 at once
		won("always ((i1[t]:sbf = 1 -> o1[t]:sbf = 1) && (i1[t] = 0 -> o1[t] = 0)).");
		lost("(always o1[t]:sbf = 1) && (sometimes o1[t] = 0).");
		// an input compared both ways
		won("(always sometimes i1[t]:sbf = 1) -> (always sometimes"
			" (i1[t] = 1 && o1[t]:sbf = 1)).");
		lost("(always sometimes i1[t]:sbf = 1) && (always"
			" (i1[t] = 1 -> sometimes o1[t]:sbf = 1)).");
		// an input compared with an output
		lost("(always (i1[t]:sbf = 1 -> sometimes o1[t]:sbf = 1))"
			" && (always o1[t] = i1[t]').");
	}

	// what is asked from step 1 on is not asked at step 0
	TEST_CASE_FIXTURE(own_session, "a decided read keeps its first step") {
		won("o1[0]:sbf = 1 && (always ([t > 0] -> (i1[t-1]:sbf = 1 -> o1[t]:sbf = 0))).");
		won("(always ([t > 0] -> (i1[t-1]:sbf = 1 ->"
			" o1[t]:sbf = 0))) && o1[0] = 1 && (always sometimes o2[t]:sbf = 1).");
		lost("o1[1]:sbf = 1 && (always ([t > 0] -> (i1[t-1]:sbf = 1 -> o1[t]:sbf = 0))).");
	}

	TEST_CASE_FIXTURE(own_session, "zero and one are opposite letters only on a bit") {
		for (const std::string type : { "bv[1]", "bv[2]", "sbf" }) {
			CAPTURE(type);
			const definitions_scope<node_t> session;
			const tref zero = spec_main("o1[t]:" + type + " = 0.");
			const tref one = spec_main("o1[t]:" + type + " = 1.");
			REQUIRE(zero);
			REQUIRE(one);
			for (bool reverse : { false, true }) {
				fixpoint_route_detail::letters<node_t> l(0, {});
				const int a = l.number(reverse ? one : zero);
				const int b = l.number(reverse ? zero : one);
				CHECK((a == l.neg(b)) == (type == "bv[1]"));
			}
		}
	}

	// a game has no vertex or edge for each set of requests or goals
	TEST_CASE_FIXTURE(own_session, "many requests and goals") {
		std::string requests, goals;
		for (int k = 1; k <= 8; ++k) {
			const std::string n = std::to_string(k), join = k > 1 ? " && " : "";
			requests += join + "(always (i" + n + "[t]:sbf = 1 -> sometimes o1[t]:sbf = 1))";
			goals += join + "(always sometimes o" + n + "[t]:sbf = 1)"
				" && (always sometimes o" + n + "[t] = 0)";
		}
		won(requests + ".");
		lost(requests + " && (sometimes always o1[t] = 0).");
		won(goals + ".");
	}

	TEST_CASE_FIXTURE(own_session, "an until that holds from some step on") {
		won("sometimes always ((o1[t]:sbf = 0) until (o1[t] = 1)).");
		lost("sometimes always ((o1[t]:sbf = 0) until (i1[t]:sbf = 1)).");
		won("(always sometimes i1[t]:sbf = 1) -> (sometimes always"
			" ((o1[t]:sbf = 0) until (i1[t] = 1 && o1[t] = 1))).");
	}

	TEST_CASE_FIXTURE(own_session, "a past operator over a future one") {
		won("always ((i1[t]:sbf = 1) since (sometimes o1[t]:sbf = 1)).");
		lost("always ((i1[t]:sbf = 1) since (o1[t]:sbf = 1 && (always i2[t]:sbf = 1))).");
		won("always (o1[t]:sbf = 1 -> ((i1[t]:sbf = 1) since"
			" ((o2[t]:sbf = 1) until (i2[t]:sbf = 1)))).");
		lost("always (o1[t]:sbf = 1 <-> (once"
			" (i1[t]:sbf = 1 && (sometimes i2[t]:sbf = 1)))).");
		won("always ((once (i1[t]:sbf = 1 && (always i2[t]:sbf = 0)))"
			" -> (always i2[t] = 0)).");
	}

	// what the play asks at each step is written in ever new ways that the
	// connectives make equal
	TEST_CASE_FIXTURE(own_session, "nested untils over the same reads") {
		won("((o2[t]:sbf = 1) || (o1[t]:sbf = 1)) release"
			" (!(o1[t] = 1) weak_until !(o2[t] = 1)).");
		lost("(!(o1[t]:sbf = 1) until (o2[t]:sbf = 1)) release"
			" ((i1[t]:sbf = 1 && !(o2[t] = 1)) release (i1[t] = 1)).");
		won("((i1[t]:sbf = 1) release !(o1[t]:sbf = 1)) until"
			" (!(o1[t] = 1) until (o2[t]:sbf = 1)).");
		lost("(sometimes o1[t]:sbf = 1) release ((!(i1[t]:sbf = 1) || o2[t]:sbf = 1) release"
			" (i1[t] = 1 && o1[t] = 1)).");
	}

	TEST_CASE_FIXTURE(own_session, "past operators") {
		won("always (o1[t]:sbf = 1 <-> (once i1[t]:sbf = 1)).");
		won("always (o1[t]:sbf = 1 <-> ((i1[t]:sbf = 1) since (i2[t]:sbf = 1))).");
		lost("(always (o1[t]:sbf = 1 -> (once i1[t]:sbf = 1))) && (sometimes o1[t] = 1).");
		won("(sometimes i1[t]:sbf = 1) -> ((always (o1[t]:sbf = 1 -> (once i1[t] = 1)))"
			" && (always sometimes o1[t] = 1)).");
	}

	// such a formula speaks of step 0 only, as every one without an operator
	// that reads the steps ahead: it gets no always
	TEST_CASE_FIXTURE(own_session, "past operators alone") {
		won("(historically o1[t]:sbf = 1) && o1[1]:sbf = 0.");
		lost("(always (historically o1[t]:sbf = 1)) && o1[1]:sbf = 0.");
		won("(historically (i1[t]:sbf = 1 || o1[t]:sbf = 1)) && o1[1]:sbf = 0.");
		lost("(always (historically (i1[t]:sbf = 1 || o1[t]:sbf = 1))) && o1[1]:sbf = 0.");
		lost("(historically o1[t]:sbf = 1) && o1[0]:sbf = 0.");
	}

	// i1[0] is the same input at every step
	TEST_CASE_FIXTURE(own_session, "a fixed position read at every step") {
		won("always o1[t]:sbf = i1[0]:sbf.");
		won("(always o1[t]:sbf = i1[0]:sbf) && (always ([t > 0] -> o1[t] = o1[t-1])).");
		lost("always o1[t]:sbf = i1[1]:sbf.");
		won("always ((i1[0]:sbf = 0 && o1[t]:sbf = 0) || (i1[0] != 0 && o1[t] = 1)).");
		lost("always (([t > 0] -> o1[t-1]:sbf = 0) && o1[0] = 1).");
	}

	TEST_CASE_FIXTURE(own_session, "a fixed position read at the first steps only") {
		won("always ([t < 2] -> o1[t]:sbf = i1[0]:sbf).");
		lost("always ([t < 2] -> o1[t]:sbf = i1[1]:sbf).");
	}

	TEST_CASE_FIXTURE(own_session, "fixed positions alone") {
		won("o1[0]:sbf = i1[0]:sbf && o1[1] = 0.");
		lost("o1[0]:sbf = i1[1]:sbf.");
	}

	// The event is asked with the rules at the steps it reads: an answer that
	// forgets them there says yes to an event the rules forbid. Asked as the
	// question without time and, by `wins`, as the game of the other player.
	TEST_CASE_FIXTURE(own_session, "an event beside rules") {
		const size_t before = ltl_route_tally["a question without time"];
		size_t asked = 0, won = 0;
		// of two products the solver and the elimination are asked at once,
		// and the first answer stands, so who gives it is not counted
		size_t raced = 0;
		for (const std::string event : {
			"o1[t]:bv[2] = {1}:bv[2]",
			"(o1[t]:bv[2] & {1}:bv[2]) = 0",
			"o1[t]:bv[2] > {1}:bv[2]",
			"o1[t]:bv[2] = {1}:bv[2] && o1[t+1]:bv[2] = {2}:bv[2]",
			"o1[t]:bv[2] * o1[t+1]:bv[2] = {3}:bv[2]",
			"o1[t]:bv[2] != o1[t+1]:bv[2]",
			"o1[t]:bv[2] < o2[t+1]:bv[2]" }) for (const std::string rule : {
			"o1[t]:bv[2] = 0",
			"o1[t]:bv[2] >= {2}:bv[2]",
			"(o1[t]:bv[2] & {1}:bv[2]) = 0",
			"o1[t]:bv[2] != {1}:bv[2]",
			"o1[t]:bv[2] = {3}:bv[2]",
			"[t > 1] -> o1[t]:bv[2] = 0",
			"o1[t]:bv[2] <= o2[t]:bv[2]" }) for (const std::string& both : {
			"(F (" + event + ")) && (always (" + rule + "))",
			"(always (" + rule + ")) && !(always !(" + event + "))",
			"(F (" + event + ")) && (always (" + rule
				+ ")) && o1[1]:bv[2] = {2}:bv[2]" })
		{
			CAPTURE(both);
			const size_t now = ltl_route_tally["a question without time"];
			won += wins(both.c_str());
			if (event.contains(" * "))
				raced += ltl_route_tally["a question without time"] - now;
			else ++asked;
		}
		CHECK(won == 83);
		// all but some of those whose rule says less at the first steps
		CHECK(ltl_route_tally["a question without time"]
			>= before + raced + asked - asked / 7);
	}

	// Formulas are compared by their trees: a read built with the hooks off
	// has to be the one built with them on.
	TEST_CASE_FIXTURE(own_session, "a read has one spelling") {
		const tref fm = prepared("G ([t > 1] -> (o1[t]:bv[2] = i1[t-1]:bv[2]"
			" && o1[t]:bv[2] != o1[t-2]:bv[2])).");
		auto reads = [&fm](bool hooks) {
			const use_hooks_guard<node_t> as_asked(hooks);
			return tau::get(shift_io_vars<node_t>(fm, 0)).select_top(
				is_child<node_t, tau::io_var>);
		};
		const trefs on = reads(true), off = reads(false);
		REQUIRE(on.size() == off.size());
		CHECK(on.size() >= 3);
		for (size_t i = 0; i < on.size(); ++i)
			CHECK(tau::subtree_equals(on[i], off[i]));
	}

	TEST_CASE_FIXTURE(own_session, "a specification with a definition") {
		won("f(x:sbf):sbf := x'. (always o1[t]:sbf = f(i1[t]:sbf))"
			" && (always sometimes o2[t]:sbf = 1).");
	}
}

// A statement with temporal operators in it beside one that reads back: the
// steps before the lookback are written out, and the rest starts at it.
TEST_SUITE("fixpoint route: nested statements beside a read back") {

	const std::string back = " && (always ([t > 1] -> o2[t]:sbf = i2[t-2]:sbf)).";

	TEST_CASE_FIXTURE(own_session, "a request and its answer") {
		won("(always (i1[t]:sbf = 1 -> (sometimes o1[t]:sbf = 1)))" + back);
		// the answer to a request of step 0 or 1 comes at one of them
		const std::string late = " && (always ([t > 1] -> o1[t] = 0))";
		lost("(always (i1[t]:sbf = 1"
			" -> (sometimes o1[t]:sbf = 1))) && o1[1] = 0" + late + back);
		won("(always (i1[t]:sbf = 1 -> (sometimes"
			" (o1[t]:sbf = 1 || [t > 1])))) && o1[1] = 0" + late + back);
	}

	TEST_CASE_FIXTURE(own_session, "until, release and weak until") {
		const std::string never = " && o1[0]:sbf = 0 && o3[0]:sbf = 0";
		lost("((o1[t]:sbf = 1) until (o3[t]:sbf = 1)"
			" || (always o1[t] = 1))" + never + back);
		won("((o1[t]:sbf = 1) until (o3[t]:sbf = 1)"
			" || (always o1[t] = 1)) && o1[0]:sbf = 1 && o3[0]:sbf = 0" + back);
		lost("((o3[t]:sbf = 1) release (o1[t]:sbf = 1)"
			" || (always o3[t] = 1))" + never + back);
		lost("((o1[t]:sbf = 1) weak_until (o3[t]:sbf = 1)"
			" || (always o3[t] = 1))" + never + back);
	}

	TEST_CASE_FIXTURE(own_session, "past operators keep the first steps") {
		won("(always (o1[t]:sbf = 1 <-> (once i1[t]:sbf = 1)))" + back);
		// i1 = 1 at step 0 alone
		lost("(always ((once (i1[t]:sbf = 1 && [t = 0]))"
			" -> o1[t]:sbf = 1)) && o1[5] = 0" + back);
		lost("(always (historically o1[t]:sbf = 1)) && o1[0] = 0" + back);
		won("(always ([t > 1] -> ((o1[t]:sbf = 1)"
			" since (o3[t]:sbf = 1)))) && o3[1] = 0 && o3[2] = 0 && o1[1] = 1 && o1[2] = 1" + back);
		lost("(always ([t > 1] -> ((o1[t]:sbf = 1)"
			" since (o3[t]:sbf = 1)))) && o3[1] = 0 && o3[2] = 0 && o1[1] = 0 && o1[2] = 1" + back);
	}

	TEST_CASE_FIXTURE(own_session, "a read before step 0 that decides") {
		CHECK(!api<node_t>::get_spec_as_written(
			"(o1[t-1]:sbf = 1) until (o3[t]:sbf = 1).").has_value());
		won("([t > 0] && o1[t-1]:sbf = 1) until (o3[t]:sbf = 1).");
	}
}

// As the revision asks at the step of an update: the time constraints and the
// fixed positions count from step 0.
TEST_SUITE("fixpoint route: a later start") {

	TEST_CASE_FIXTURE(own_session, "steps far away") {
		won("(always sometimes o1[t]:sbf = 1) && o1[1073741823]:sbf = 0.");
		lost("(always sometimes o1[t]:sbf = 1) && i1[1073741823]:sbf = 0.");
		won("(sometimes [t > 1000000]) && (always sometimes o1[t]:sbf = 1).");
		// o2 is 1 at the odd steps
		const std::string turns = "o2[0]:bv[1] = 0 && (always ([t > 0]"
			" -> o2[t]:bv[1] = o2[t-1]')) && (always sometimes o2[t] = 1)";
		won(turns + " && o2[100001] = 1.");
		lost(turns + " && o2[100000] = 1.");
	}
	TEST_CASE_FIXTURE(own_session, "time constraints") {
		const char* freed_until_4 = "(always ([t >= 4] -> o1[t]:sbf = 0))"
			" && (sometimes o1[t] = 1).";
		won(freed_until_4, 0);
		won(freed_until_4, 3);
		lost(freed_until_4, 4);
		lost(freed_until_4, 9);
	}

	TEST_CASE_FIXTURE(own_session, "fixed positions") {
		const char* at_6 = "(always ([t = 6] -> o1[t]:sbf = 0))"
			" && (always sometimes o1[t] = 1) && o1[6] = 1.";
		lost(at_6, 0);
		lost(at_6, 5);
		const char* at_7 = "(always ([t = 6] -> o1[t]:sbf = 0))"
			" && (always sometimes o1[t] = 1) && o1[7] = 1.";
		won(at_7, 0);
		won(at_7, 5);
		// i1[1] is known at every step but step 0
		lost("always o1[t]:sbf = i1[1]:sbf.", 0);
		won("always o1[t]:sbf = i1[1]:sbf.", 1);
	}

	TEST_CASE_FIXTURE(own_session, "a recurring comparison of a fixed step and step t") {
		won("(always sometimes o1[t]:sbf = i1[4]:sbf) && (always sometimes o1[t] = 1).", 3);
		lost("(sometimes always o1[t]:sbf = i1[4]:sbf) && (always sometimes o1[t] = 1).", 3);
	}

	// A read under its guard stays relative to the step. Revision can ask about
	// the running part at a later step before it supplies the steps played,
	// so any play of the steps just before the start counts. Only step 2 can
	// meet the goal, and exactly where o2[0] was 1.
	TEST_CASE_FIXTURE(own_session, "a lookback written out at step 0, asked from a later step") {
		const char* spec = "(always (([t > 1] && [t < 3]"
			" && o2[t-2]:sbf = 1) || o1[t]:sbf = 0)) && (sometimes o1[t] = 1).";
		for (int_t start : { 1, 2 }) {
			won(spec, start);
			// Substitute each possible truth of the read at step 2.
			won("(always ([t = 2] || o1[t]:sbf = 0)) && (sometimes o1[t] = 1).", start);
			lost("(always o1[t]:sbf = 0) && (sometimes o1[t] = 1).", start);
		}
		lost(spec, 3);
		lost(spec, 4);
		lost("(always (([t < 3] && o2[t]:sbf = 1)"
			" || o1[t]:sbf = 0)) && (sometimes o1[t] = 1).", 4);
	}

	TEST_CASE_FIXTURE(own_session, "past operators of a revision that folded the run") {
		const scoped_value past{ ltl_past_from_start_time, true };
		won("always (o1[t]:sbf = 1 <-> (once i1[t]:sbf = 1)).", 2);
		won("(always (once o1[t]:sbf = 1)) && o1[3] = 0.", 2);
		lost("(always (once o1[t]:sbf = 1)) && o1[3] = 0.", 3);
	}

	// Asked from the steps 0 to 6: T satisfiable, F not, and `-` no answer. The last
	// row can be met at step 2 alone, where o2[0] was 1. With the option of the route
	// off each path is still decided by the route.
	TEST_CASE_FIXTURE(own_session, "the verdicts at a later start") {
		struct row { const char* spec; std::string verdicts; };
		for (const row& q : {
			row{ "(always ([t >= 4] -> o1[t]:sbf = 0)) && (sometimes o1[t] = 1).",
				"TTTTFFF" },
			row{ "(always ([t = 6] -> o1[t]:sbf = 0)) && o1[6] = 1.",
				"FFFFFFF" },
			row{ "(always o1[t]:sbf = 0) && o1[6] = 1.", "FFFFFFF" },
			row{ "(always ([t > 0] -> o1[t]:sbf = o1[t-1])) && o1[6] = 1"
				" && o1[7] = 0.", "FFFFFFF" },
			row{ "(always ([t > 6] -> o1[t]:sbf = i1[t-1]:sbf))"
				" && (sometimes ([t > 7] && o1[t] = 1)).", "FFFFFFF" },
			row{ "(always (([t > 1] && [t < 3] && o2[t-2]:sbf = 1)"
				" || o1[t]:sbf = 0)) && (sometimes o1[t] = 1).", "TTTFFFF" } })
		{
			CAPTURE(q.spec);
			tref fm = prepared(q.spec);
			for (bool on : { true, false }) {
				CAPTURE(on);
				const scoped_value route{ ltl_fixpoint_route_param, on };
				std::string got;
				for (int_t start = 0; start < 7; ++start) {
					auto v = is_tau_formula_sat<node_t>(fm, start, false);
					got += !v.has_value() ? '-' : v.value() ? 'T' : 'F';
				}
				CHECK(got == q.verdicts);
			}
		}
	}
}

TEST_SUITE("fixpoint route: the steps before a time constraint") {

	// The first clause asks something from step 1 on. There it reads o2[0] = 1,
	// so o1 = 1 has to hold at step 0 or 1.
	TEST_CASE_FIXTURE(own_session, "a past operator sees them") {
		auto wins_as_read = [](const char* spec) {
			CAPTURE(spec);
			const auto v = verdict(spec_main(spec));
			CHECK(v != fixpoint_verdict::not_taken);
			return v == fixpoint_verdict::realizable;
		};
		const std::string clause
			= "(always ([t > 0] -> (o2[t-1]:sbf = 0"
				" || (once o1[t]:sbf = 1)))) && o2[0] = 1 && ";
		CHECK(wins_as_read((clause + "o1[0] = 1 && o1[1] = 0.").c_str()));
		CHECK(wins_as_read((clause + "o1[0] = 0 && o1[1] = 1.").c_str()));
		CHECK(!wins_as_read((clause + "o1[0] = 0 && o1[1] = 0.").c_str()));
	}
}

TEST_SUITE("fixpoint route: finite traces") {

	// The verdicts of @p spec over infinite traces and over finite ones,
	// whose end the system chooses.
	void check_both(const char* spec, bool infinite, bool finite) {
		CAPTURE(spec);
		CHECK(wins(spec) == infinite);
		const scoped_value scope{ ltl_semantics_param, "finite" };
		CHECK(wins(spec) == finite);
	}

	TEST_CASE_FIXTURE(own_session, "what recurs holds at the last step") {
		check_both("(always sometimes o1[t]:sbf = 0)"
			" && (always sometimes o1[t] = 1).", true, false);
		check_both("(always sometimes o1[t]:sbf = 0)"
			" && (sometimes always o1[t] = 1).", false, false);
		check_both("always (i1[t]:sbf = 1 -> (sometimes o1[t]:sbf = 1)).", true, true);
	}

	TEST_CASE_FIXTURE(own_session, "the inputs stay the environment's") {
		check_both("always i1[t]:sbf = 0.", false, false);
		check_both("(o1[t]:sbf = 1) until (i1[t]:sbf = 1).", false, false);
		check_both("(i1[t]:sbf = 1) until (o1[t]:sbf = 1).", true, true);
		check_both("(i1[t]:sbf = 1) release (o1[t]:sbf = 1).", true, true);
		check_both("(o1[t]:sbf = 1) weak_until (i1[t]:sbf = 1).",
			true, true);
	}

	TEST_CASE_FIXTURE(own_session, "past operators") {
		check_both("always (o1[t]:sbf = 1 <-> (once i1[t]:sbf = 1)).",
			true, true);
		check_both("sometimes (historically i1[t]:sbf = 1).", false, false);
		// the goal of the inner sometimes is a step of the trace
		check_both("(sometimes (once (sometimes o2[t]:sbf = 1)))"
			" && (always o2[t] = 0).", false, false);
		check_both("(sometimes (once (sometimes o2[t]:sbf = 1)))"
			" && (always (o2[t] = 0 || [t = 2])).", true, true);
	}

	// the comparison is false at the last step, a starred one true
	TEST_CASE_FIXTURE(own_session, "a read past the end") {
		check_both("always o1[t]:sbf = i1[t+1]:sbf.", false, false);
		check_both("always o1[t]:sbf = i1[t+1*]:sbf.", false, true);
		check_both("(always [t = 0]) && (always o1[t+1]:sbf != 0).",
			false, true);
		check_both("(always [t = 0]) && (always o1[t+1]:sbf = 0).",
			false, false);
		check_both("sometimes o1[t]:sbf = o1[t+1]:sbf.", true, true);
		check_both("always i1[3]:sbf = 1.", false, false);
		check_both("always i1[3*]:sbf = 1.", false, true);
	}

	TEST_CASE_FIXTURE(own_session, "a read past the end inside a past operator") {
		const scoped_value scope{ ltl_semantics_param, "finite" };
		won("always ((o1[t+1]:sbf = 1) S (o2[t]:sbf = 1)).");
		lost("(always ((o1[t+1]:sbf = 1) S (o2[t]:sbf = 1))) && o2[0] = 0.");
		// at the last step the witness is that step
		lost("(always ((o1[t+1]:sbf = 1) S (o2[t]:sbf = 1)))"
			" && (always (o2[t] = 0 || [t = 0])) && (sometimes [t = 1]).");
		won("(always ((o1[t+1*]:sbf = 1) S (o2[t]:sbf = 1)))"
			" && (always (o2[t] = 0 || [t = 0])) && (sometimes [t = 1]).");
		lost("always ((o2[t]:sbf = 1) T (o1[t+1]:sbf = 1)).");
		won("always ((o2[t]:sbf = 1) T (o1[t+1*]:sbf = 1)).");
	}

	TEST_CASE_FIXTURE(own_session, "the system ends the trace before the step that is lost") {
		check_both("always ([t = 0] || i1[0]:sbf = 1).", false, true);
		check_both("(always ([t = 0] || i1[0]:sbf = 1))"
			" && (sometimes [t = 1]).", false, false);
		// i1[1] is read at step 0 too, where it has to exist
		check_both("always ([t > 1000000000] || i1[1]:sbf = 1).",
			false, false);
		check_both("(always ([t > 0] -> o1[t-1]:sbf = 1))"
			" && (always o1[t] = 0).", false, true);
		check_both("(always ([t > 0] -> o1[t-1]:sbf = 1))"
			" && (always o1[t] = 0) && (sometimes [t = 2]).",
			false, false);
	}

	// A read x[t-k] says that there is a step t-k: false at step 0, its
	// negation and a starred read true there.
	TEST_CASE_FIXTURE(own_session, "a read before step 0") {
		const scoped_value scope{ ltl_semantics_param, "finite" };
		lost("always o1[t-1]:sbf = 1.");
		won("always o1[t-1]:sbf != 1.");
		won("always o1[t-1*]:sbf = 1.");
		lost("always o1[t-1*]:sbf != 1.");
		won("!(always o1[t-1]:sbf = 1).");
		won("sometimes o1[t-1]:sbf = 1.");
		lost("sometimes i1[t-1]:sbf = 1.");
		won("sometimes i1[t-1*]:sbf = 1.");
		won("(o1[t]:sbf = 0) until (o1[t-1]:sbf = 0).");
		won("(always o1[t]:sbf = 0) && (always !(o1[t-1] = 0)).");
		lost("(always o1[t]:sbf = 0) && (always !(o1[t-1] = 0)) && (sometimes [t = 1]).");
		// no statement beside such a read starts later for it
		lost("(always o1[t]:sbf = 0) && (always o2[t-1*]:sbf = 0) && o1[0] = 1.");
		lost("((always o1[t]:sbf = 0) || (always o2[t]:sbf = 0))"
			" && (always o3[t-1*]:sbf = 0) && o1[0] = 1 && o2[0] = 1.");
		// each operator, the read below it
		won("always (o1[t]:sbf = 1 <-> (once o2[t-1]:sbf = 1)).");
		lost("(historically o1[t-1]:sbf = 1).");
		won("(historically o1[t-1*]:sbf = 1).");
		won("(o1[t-1]:sbf = 0) release (o1[t]:sbf = 0).");
		lost("always ((o1[t-1]:sbf = 1) since (o2[t-1]:sbf = 1)).");
		won("always ((o1[t-1]:sbf = 1) since (o2[t]:sbf = 1)).");
		won("always ((o1[t-1]:sbf = 1) trigger (o2[t]:sbf = 1)).");
	}

	TEST_CASE_FIXTURE(own_session, "a moving step beside a fixed one") {
		check_both("(sometimes ([t = 1] && o1[t]:sbf = o2[1]:sbf))"
			" && (always [t <= 1]).", false, true);
		check_both("(sometimes ([t = 1] && o1[t]:sbf = i1[1]:sbf))"
			" && (always [t <= 1]).", false, true);
		// at step 0 the system does not know i1[1]
		check_both("(sometimes ([t = 0] && o1[t]:sbf = i1[1]:sbf))"
			" && (always [t <= 1]).", false, false);
	}

	TEST_CASE_FIXTURE(own_session, "the parts share the end of the trace") {
		const scoped_value parts{ ltl_compositional_param, true };
		// each part alone is realizable, the first on a trace of one step
		check_both("(always o1[t]:sbf = i1[t+1*]:sbf)"
			" && o2[0]:sbf = 0 && (sometimes o2[t] = 1).", false, false);
	}

	// The constant has a program at d = 0 and none at any other value of d.
	TEST_CASE_FIXTURE(own_session, "a comparison of tau constants alone") {
		const scoped_value scope{ ltl_semantics_param, "finite" };
		auto asked = [](const char* spec) {
			CAPTURE(spec);
			return verdict(spec_main(spec));
		};
		CHECK(asked("{ always i1[t]:sbf & <:d>:sbf = 0 }:tau != 0.")
			== fixpoint_verdict::realizable);
		CHECK(asked("{ always i1[t]:sbf & <:d>:sbf = 0 }:tau = 0.")
			== fixpoint_verdict::unrealizable);
		CHECK(asked("{ always i1[t]:sbf & <:d>:sbf = 0 }:tau != 0"
			" && { always i1[t]:sbf & <:d>:sbf = 0 }:tau = 0.")
			== fixpoint_verdict::unrealizable);
	}

	TEST_CASE_FIXTURE(own_session, "a run follows infinite traces") {
		const scoped_value scope{ ltl_semantics_param, "finite" };
		CHECK(!fixpoint_route_plays<node_t>(
			prepared("always sometimes o1[t]:sbf = 1.")));
	}
}

TEST_SUITE("fixpoint route: left to the LTL pipeline") {

	TEST_CASE_FIXTURE(own_session, "a free variable") {
		CHECK(verdict(spec_main("always o1[t]:sbf = x:sbf."))
			== fixpoint_verdict::not_taken);
	}

	TEST_CASE_FIXTURE(own_session, "a step before the start") {
		CHECK(verdict("(always sometimes o1[t]:sbf = 1) && o1[1] = 0.", 2)
			== fixpoint_verdict::not_taken);
		CHECK(verdict("always (o1[t]:sbf = 1 <-> (once i1[t]:sbf = 1)).",
			2) == fixpoint_verdict::not_taken);
	}
}

TEST_SUITE("fixpoint route: strategies") {

	// Each output can take a new value outside any finite list.
	// Keep the comparisons of a move in a small table even before the
	// inputs and the values of the earlier steps are known.
	TEST_CASE_FIXTURE(own_session, "three outputs avoid two steps and an input") {
		const no_mealy_view moves_only;
		std::string spec = "G ([t > 1] -> (";
		for (int i = 1; i <= 3; ++i) {
			const std::string x = "o" + std::to_string(i) + "[t]:tau";
			if (i > 1) spec += " && ";
			spec += x + " != i1[t]:tau";
			for (int j = 1; j <= 3; ++j)
				for (int k = j < i ? 0 : 1; k <= 2; ++k)
					spec += " && " + x + " != o" + std::to_string(j)
						+ (k ? "[t-" + std::to_string(k) + "]" : "[t]") + ":tau";
		}
		spec += ")).";
		std::shared_ptr<data_game_strategy<node_t>> strategy;
		REQUIRE(strategy_of(spec.c_str(), strategy) == fixpoint_verdict::realizable);
		auto st = std::dynamic_pointer_cast<code_strategy<node_t>>(strategy);
		REQUIRE(st != nullptr);
		CHECK(st->bdd.size() < 8192);
	}

	TEST_CASE_FIXTURE(own_session, "a strategy comes with realizable alone") {
		std::shared_ptr<data_game_strategy<node_t>> strategy;
		CHECK(strategy_of("(always sometimes o1[t]:sbf = 0)"
			" && (always sometimes o1[t] = 1).", strategy)
			== fixpoint_verdict::realizable);
		CHECK(strategy != nullptr);
		CHECK(strategy_of("always sometimes (o1[t]:sbf = 1 && i1[t]:sbf = 1).", strategy)
			== fixpoint_verdict::unrealizable);
		CHECK(strategy == nullptr);
	}

	TEST_CASE_FIXTURE(own_session, "a machine has each step of those that repeat") {
		std::shared_ptr<data_game_strategy<node_t>> strategy;
		const char* spec = "(always sometimes o1[t]:sbf = 1) && o1[1000]:sbf = 0.";
		CHECK(strategy_of(spec, strategy) == fixpoint_verdict::realizable);
		REQUIRE(strategy);
		CHECK(!strategy->view);
		CHECK(strategy_of(spec, strategy, true)
			== fixpoint_verdict::realizable);
		REQUIRE(strategy);
		CHECK(strategy->view);
	}
	TEST_CASE_FIXTURE(own_session, "a machine when one is needed") {
		std::shared_ptr<data_game_strategy<node_t>> strategy;
		CHECK(strategy_of("(always sometimes o1[t]:sbf = 0)"
			" && (always sometimes o1[t] = 1).", strategy, true)
			== fixpoint_verdict::realizable);
		REQUIRE(strategy != nullptr);
		CHECK(strategy->view != nullptr);
	}

	// The environment reads the outputs of the steps before, and each clause
	// starts where it does in the specification: a read of the output before
	// step 0 would let it win `G ([t > 0] -> o1[t-1] = 1)`.
	TEST_CASE_FIXTURE(own_session, "the specification of the environment") {
		won("G ([t > 0] -> o1[t-1]:bv[1] = 1).");
		won("(o1[0]:bv[1] = 0) && (G (o1[t+1]:bv[1] = 1)).");
		won("G ([t > 1] -> o1[t]:bv[1] = i1[t-2]:bv[1]).");
		lost("G (o1[t]:bv[1] = i1[t+1]:bv[1]).");
		lost("F (o1[t]:bv[3] > i1[t]:bv[3]).");
		lost("(o1[0]:bv[1] = 1) <-> (F (i1[t+1]:bv[1] = 1)).");
		won("(i1[0]:bv[1] = 1) <-> (F (o1[t]:bv[1] = 1)).");
		lost("G (H (i1[t]:bv[1] = 0)).");
		won("G ((o1[t]:bv[1] = 1) <-> (O (i1[t]:bv[1] = 1))).");
		lost("G ([t > 0] -> ((o1[t]:bv[1] = 1) <-> (O (F (i1[t]:bv[1] = 1))))).");
		lost("(o1[3]:bv[1] = 1) <-> (i1[4]:bv[1] = 1).");
		won("(o1[4]:bv[1] = 1) <-> (i1[4]:bv[1] = 1).");
	}

	// `run` takes these as written, not in the normal form of their Boolean
	// structure
	TEST_CASE_FIXTURE(own_session, "the formulas a run takes as written") {
		CHECK(fixpoint_route_plays<node_t>(prepared(
			"(always sometimes i1[t]:sbf = 1) -> (always sometimes o1[t]:sbf = 1).")));
		CHECK(!fixpoint_route_plays<node_t>(prepared(
			"always o1[t]:sbf = i1[t]:sbf.")));
		CHECK(fixpoint_route_plays<node_t>(prepared(
			"(o1[t]:sbf = 0) until (o1[t] = 1).")));
		CHECK(fixpoint_route_plays<node_t>(prepared(
			"sometimes always ((o1[t]:sbf = 0) until (o1[t] = 1)).")));
	}
}

TEST_SUITE("fixpoint route: values of the constants") {

	// The condition on the constants of @p spec that the route gives.
	tref constants_of_spec(const char* spec) {
		auto v = fixpoint_route_constants<node_t>(prepared(spec));
		REQUIRE(v.has_value());
		REQUIRE_MESSAGE(v.value().has_value(), spec);
		return *v.value();
	}

	// Whether @p condition holds with the only constant it reads at @p value.
	bool holds_at(tref condition, tref value) {
		subtree_map<node_t, tref> values;
		for (tref c : constants_of<node_t>(condition))
			values.emplace(c, value);
		REQUIRE(values.size() == 1);
		auto n = normalize_non_temp<node_t>(
			rewriter::replace<node_t>(condition, values));
		REQUIRE(n.has_value());
		const auto& t = tau::get(n.value());
		REQUIRE((t.equals_T() || t.equals_F()));
		return t.equals_T();
	}

	TEST_CASE_FIXTURE(own_session, "one value for the whole run") {
		const size_t sbf = get_ba_type_id<node_t>(sbf_type<node_t>());
		tref c = constants_of_spec("(always o1[t]:sbf = <:c>)"
			" && (always sometimes o1[t] = 1).");
		CHECK(holds_at(c, tau::_1(sbf)));
		CHECK(!holds_at(c, tau::_0(sbf)));
	}

	TEST_CASE_FIXTURE(own_session, "no value wins") {
		CHECK(tau::get(constants_of_spec("(always o1[t]:sbf = <:c>)"
			" && (sometimes o1[t] = 0) && (sometimes o1[t] = 1)."))
			.equals_F());
	}

	TEST_CASE_FIXTURE(own_session, "parts with a constant each") {
		const scoped_value parts{ ltl_compositional_param, true };
		tref c = constants_of_spec("(always o1[t]:sbf = <:c>)"
			" && (always sometimes o1[t] = 1) && (always o2[t]:sbf = <:d>)"
			" && (sometimes o2[t] = 0).");
		CHECK(constants_of<node_t>(c).size() == 2);
	}

	TEST_CASE_FIXTURE(own_session, "the pipeline answers what the route does not take") {
		auto v = fixpoint_route_constants<node_t>(spec_main(
			"always (o1[t]:sbf = <:c> && o2[t]:sbf = x:sbf)."));
		REQUIRE(v.has_value());
		CHECK(!v.value().has_value());
	}
}

TEST_SUITE("fixpoint route: games of several rules") {

	// n pairs `if i_k recurs, o_k recurs`, one output at a time: each in turn.
	// The route keeps every pair: an input of type tau is not played at the
	// value that is the worst for the system (values_played).
	std::string fairness_pairs(int n) {
		std::string s;
		for (int k = 1; k <= n; ++k) {
			const std::string i = "i" + std::to_string(k) + "[t]:tau = 1",
				o = "o" + std::to_string(k) + "[t]:bv[1] = 1";
			s += (k > 1 ? " && " : "") + ("((always sometimes " + i)
				+ ") -> (always sometimes " + o + "))";
			for (int m = 1; m < k; ++m) s += " && (always !(" + o + " && o"
				+ std::to_string(m) + "[t]:bv[1] = 1))";
		}
		return s;
	}
	// the same where one of the outputs is to stop: lost, by all pairs together
	std::string lost_pairs(int n) {
		std::string s = fairness_pairs(n) + " && (";
		for (int k = 1; k <= n; ++k) s += (k > 1 ? " || " : "")
			+ ("(sometimes always !(o" + std::to_string(k))
			+ "[t]:bv[1] = 1))";
		return s + ")";
	}
	// n requests answered later, one at a time; the first is never answered
	// while it stands
	std::string lost_requests(int n) {
		std::string s = "(always (i1[t]:bv[1] = 1 -> !(o1[t]:bv[1] = 1)))";
		for (int k = 1; k <= n; ++k) {
			const std::string o = "o" + std::to_string(k) + "[t]:bv[1] = 1";
			s += " && (always (i" + std::to_string(k)
				+ "[t]:bv[1] = 1 -> (sometimes " + o + ")))";
			for (int m = 1; m < k; ++m) s += " && (always !(" + o + " && o"
				+ std::to_string(m) + "[t]:bv[1] = 1))";
		}
		return s;
	}

	TEST_CASE_FIXTURE(own_session, "recurring grants one at a time") {
		won(fairness_pairs(3));
		lost(lost_pairs(2));
		lost(lost_requests(2));
		// A separate part can copy its input at every step.
		CHECK(verdict((fairness_pairs(3)
			+ " && (always sometimes o9[t]:sbf = i9[t]:sbf)").c_str())
			== fixpoint_verdict::realizable);
		lost("(always sometimes i1[t]:sbf = 1) && (always sometimes o1[t]:sbf = 1)");
		won("(always sometimes (o1[t]:sbf = i1[t]:sbf)) && (always sometimes o1[t]:sbf = 0)");
	}

	// Beside a rule that looks back, `[t = 0] -> ..` is a statement over step 0,
	// as one with `o1[0]` beside the `always` is. In the writings below the work
	// for a game does not double with each such rule: the first attempt makes it,
	// inside the `always` and beside it.
	TEST_CASE_FIXTURE(own_session, "rules about the first steps") {
		namespace fr = fixpoint_route_detail;
		// whether the first attempt, with @p work, makes the game of @p spec
		auto at_once = [](const std::string& spec, size_t work) {
			const scoped_value budget{ ltl_route_verdict_work, work };
			bool more = false;
			CAPTURE(spec);
			auto g = fr::game_of<node_t>(prepared(spec.c_str()), 0, false,
				[&](const fr::game<node_t>&, size_t) {
					more = true;
					return std::optional<bool>();
				}, false, false,
				[&](const auto&) { return more = true; });
			REQUIRE(g.has_value());
			return !more && g.value().has_value();
		};
		// @p n of the rule, `#` its number, and one output that reads them all
		auto rules = [](const std::string& rule, int n) {
			std::string all, one;
			for (int k = 1; k <= n; ++k) {
				for (char c : rule)
					all += c == '#' ? std::to_string(k) : std::string(1, c);
				all += " && ";
				one += (k == 1 ? "o" : " | o") + std::to_string(k)
					+ "[t]:bv[1]";
			}
			return all + "(always o99[t]:bv[1] = (" + one + "))";
		};
		const std::string counts = "((o#[t]:bv[1] = 1"
			" <-> (i#[t]:bv[1] = 1 && o5#[t-1]:bv[2] = {2}:bv[2]))"
			" && ((i#[t]:bv[1] = 1 && o#[t]:bv[1] = 0)"
			" -> o5#[t]:bv[2] = o5#[t-1]:bv[2] + {1}:bv[2])"
			" && ((i#[t]:bv[1] = 0 || o#[t]:bv[1] = 1) -> o5#[t]:bv[2] = o5#[t-1]:bv[2]))";
		struct family { std::string rule; std::vector<int> sizes; };
		for (const family& each : std::vector<family>{
			// a remembered bit, its first step inside the always and beside it
			{ "(always (([t = 0] -> (o#[t]:bv[1] = 1"
				" <-> i#[t]:bv[1] = 0)) && ([t > 0] -> (o#[t]:bv[1] = 1"
				" <-> (i#[t]:bv[1] = 0 && o#[t-1]:bv[1] = 1)))))", { 5, 9 } },
			{ "(o#[0]:bv[1] = 1 <-> i#[0]:bv[1] = 0) && (always ([t > 0] -> (o#[t]:bv[1] = 1"
				" <-> (i#[t]:bv[1] = 0 && o#[t-1]:bv[1] = 1))))", { 5, 9 } },
			// a counter, the same two ways
			{ "(always (([t = 0] -> (o#[t]:bv[1] = 0"
				" && (i#[t]:bv[1] = 1 -> o5#[t]:bv[2] = {1}:bv[2])"
				" && (i#[t]:bv[1] = 0 -> o5#[t]:bv[2] = 0)))"
				" && ([t > 0] -> " + counts + ")))", { 5 } },
			{ "(o#[0]:bv[1] = 0 && (i#[0]:bv[1] = 1 -> o5#[0]:bv[2] = {1}:bv[2])"
				" && (i#[0]:bv[1] = 0 -> o5#[0]:bv[2] = 0))"
				" && (always ([t > 0] -> " + counts + "))", { 5 } },
			// nothing remembered
			{ "(o#[0]:bv[1] = 1 <-> i#[0]:bv[1] = 0) && (always ([t > 0] -> (o#[t]:bv[1] = 1"
				" <-> i#[t]:bv[1] = 1)))", { 5, 13 } },
			// one fixed step after the first, each rule of several comparisons
			{ "(o#[2]:bv[1] = 1 <-> (i#[2]:bv[1] = 0 && i5#[2]:bv[1] = 0))",
				{ 5, 9 } },
			// steps exactly as far apart as the rule looks back
			{ "(always (([t = 1] -> (o#[t]:bv[1] = 1"
				" <-> (i#[t]:bv[1] = 0 && o#[t-1]:bv[1] = 0)))"
				" && ([t > 1] -> (o#[t]:bv[1] = 1"
				" <-> (i#[t]:bv[1] = 0 || o#[t-1]:bv[1] = 1)))))", { 5 } },
			// and one step further
			{ "(o#[2]:bv[1] = 1 <-> (i#[2]:bv[1] = 0 && o#[0]:bv[1] = 0))"
				" && (always ([t > 2] -> (o#[t]:bv[1] = 1"
				" <-> (i#[t]:bv[1] = 0 || o#[t-1]:bv[1] = 1))))", { 5, 8 } },
			// the first step beside a rule that looks back two
			{ "(always (([t = 0] -> (o#[t]:bv[1] = 1"
				" <-> i#[t]:bv[1] = 0)) && ([t = 1] -> (o#[t]:bv[1] = 1"
				" <-> (i#[t]:bv[1] = 0 && o#[t-1]:bv[1] = 1)))"
				" && ([t > 1] -> (o#[t]:bv[1] = 1"
				" <-> (i#[t]:bv[1] = 0 && o#[t-2]:bv[1] = 1)))))", { 5 } } })
		{
			CAPTURE(each.rule);
			for (int n : each.sizes) {
				CAPTURE(n);
				CHECK(at_once(rules(each.rule, n), 1000));
			}
		}
		// far steps are read comparison by comparison, so that there is no
		// window from one to the other
		for (const char* spec : {
			"always (o1[0]:sbf = 0 && ([t > 0] -> o1[t]:sbf = o1[t-1]:sbf')"
				" && o1[100000]:sbf = 0 && o1[200001]:sbf = 1)",
			"(always (o1[0]:sbf = 0 && ([t > 0] -> o1[t]:sbf = o1[t-1]:sbf')))"
				" && o1[100000]:sbf = 0 && o1[200001]:sbf = 1" })
		{
			CAPTURE(spec);
			CHECK(at_once(spec, 1000));
			CHECK(verdict(spec) == fixpoint_verdict::realizable);
		}
	}

}

TEST_SUITE("fixpoint route: runs") {

	// no single step meets both goals, and each recurs
	TEST_CASE_FIXTURE(own_session, "two recurring goals in conflict") {
		auto o1 = run_o1("(always sometimes o1[t]:tau = 0)"
			" && (always sometimes o1[t] = 1).", {}, 8);
		CHECK(holds_from(o1, 4, "F"));
		CHECK(holds_from(o1, 4, "T"));
	}

	TEST_CASE_FIXTURE(own_session, "two sometimes goals in conflict") {
		auto o1 = run_o1("(sometimes o1[t]:tau = 0) && (sometimes o1[t] = 1).", {}, 8);
		CHECK(holds_from(o1, 0, "F"));
		CHECK(holds_from(o1, 0, "T"));
	}

	TEST_CASE_FIXTURE(own_session, "a recurring goal beside a safety statement") {
		auto o1 = run_o1("(always ([t > 0] -> o1[t]:tau = o1[t-1]'))"
			" && (always sometimes o1[t] = 1).", {}, 6);
		for (size_t t = 1; t < 6; ++t) CHECK(o1[t] != o1[t - 1]);
	}

	TEST_CASE_FIXTURE(own_session, "a recurring goal that waits for its assumption") {
		const strings i1{ "F", "T", "F", "T", "F", "T", "F", "T" };
		auto o1 = run_o1("(always sometimes i1[t]:tau = 1) -> (always"
			" sometimes (o1[t]:tau = 1 && i1[t] = 1)).", i1, 8);
		bool met = false;
		for (size_t t = 0; t < 8; ++t)
			met = met || (i1[t] == "T" && o1[t] == "T");
		CHECK(met);
	}

	// a program that answers each request by itself has a state for each set
	// of them
	TEST_CASE_FIXTURE(own_session, "one output for many requests") {
		std::string s = "(always sometimes o1[t]:tau = 0)";
		for (int k = 1; k <= 8; ++k)
			s += " && (always (i" + std::to_string(k) + "[t]:sbf = 1 ->"
				" sometimes o1[t] = 1))";
		std::shared_ptr<data_game_strategy<node_t>> strategy;
		CHECK(strategy_of((s + ".").c_str(), strategy)
			== fixpoint_verdict::realizable);
		CHECK(strategy);
	}

	// the guarantee holds up to the step that breaks the assumption
	TEST_CASE_FIXTURE(own_session, "an assumption the inputs break") {
		auto o1 = run_o1("(always i1[t]:tau = 1) -> (always"
			" o1[t]:tau = 1).", { "T", "T", "F", "T" }, 4);
		CHECK(o1[0] == "T");
		CHECK(o1[1] == "T");
	}

	TEST_CASE_FIXTURE(own_session, "a step past many that read alike") {
		auto o1 = run_o1("o1[0]:bv[1] = 0 && (always ([t > 0]"
			" -> o1[t]:bv[1] = o1[t-1]')) && (always sometimes"
			" o1[t] = 1) && o1[91] = 1.", {}, 100);
		for (size_t t = 0; t < 100; ++t)
			CHECK(o1[t] == (t % 2 ? "1" : "0"));
	}
	TEST_CASE_FIXTURE(own_session, "sometimes always settles") {
		auto o1 = run_o1("(sometimes always o1[t]:tau = 1) && (sometimes o1[t] = 0).", {}, 8);
		CHECK(holds_from(o1, 0, "F"));
		CHECK(!holds_from(o1, 6, "F"));
	}

	TEST_CASE_FIXTURE(own_session, "until reaches its goal") {
		auto o1 = run_o1("(o1[t]:tau = 0) until (o1[t] = 1).", {}, 6);
		const auto goal = std::find(o1.begin(), o1.end(), "T");
		REQUIRE(goal != o1.end());
		CHECK(std::all_of(o1.begin(), goal,
			[](const std::string& x) { return x == "F"; }));
	}

	TEST_CASE_FIXTURE(own_session, "an until that holds from some step on") {
		auto o1 = run_o1("sometimes always ((o1[t]:tau = 0) until (o1[t] = 1)).", {}, 8);
		CHECK(holds_from(o1, 4, "T"));
	}

	TEST_CASE_FIXTURE(own_session, "a past operator over a future one") {
		auto o1 = run_o1("always ((i1[t]:tau = 1) since"
			" (sometimes o1[t]:tau = 1)).", strings(8, "F"), 8);
		CHECK(holds_from(o1, 4, "T"));
	}

	// the flag of `once` remembers the input
	TEST_CASE_FIXTURE(own_session, "an output that follows the past of an input") {
		auto o1 = run_o1("(always (o1[t]:tau = 1 <-> (once i1[t]:tau = 1)))"
			" && (always sometimes o2[t]:tau = 1).",
			{ "F", "T", "F", "F" }, 4);
		CHECK(o1[0] != "T");
		for (size_t t = 1; t < 4; ++t) CHECK(o1[t] == "T");
	}

	TEST_CASE_FIXTURE(own_session, "an output equal to a fixed input at every step") {
		auto o1 = run_o1("(always o1[t]:tau = i1[0]:tau)"
			" && (always sometimes o2[t]:tau = 1).",
			{ "T", "F", "F", "T" }, 4);
		for (size_t t = 0; t < 4; ++t) CHECK(o1[t] == "T");
	}

	TEST_CASE_FIXTURE(own_session, "a revision adds a goal in conflict") {
		auto o1 = run_o1("(always u[t]:tau = i1[t]:tau) && (always sometimes o1[t]:tau = 1).",
			{ "F", "always sometimes o1[t] = 0", "F", "F",
				"F", "F", "F", "F", "F", "F" }, 10);
		CHECK(holds_from(o1, 4, "F"));
		CHECK(holds_from(o1, 4, "T"));
	}
}

namespace {

struct set_moves : code_strategy<node_t> {
	using code_strategy<node_t>::code_strategy;
	using code_strategy<node_t>::left_to;
	using code_strategy<node_t>::left_in_words;
};

TEST_CASE_FIXTURE(own_session, "a move splitting one cell leaves the other cells out") {
	const size_t sbf = get_ba_type_id<node_t>(sbf_type<node_t>());
	code_window w;
	w.streams.resize(3);
	w.streams[2].group = 2;
	auto& g = w.sets.emplace_back();
	g.constants = 6;
	g.atoms = { tau::geth(tau::_1(sbf)) };
	g.cells.values = { 6, 6, 8 };
	for (size_t s = 0; s < 2; ++s) {
		w.streams[s].set = 0;
		w.streams[s].width = 0;
		g.slots.emplace_back(s, 0);
	}
	w.layout();
	set_moves st(std::move(w), data_bdd(1 << 14));
	st.streams.resize(3);
	const auto& cells = st.w.sets.front().cells;
	auto bit = [&](size_t c) {
		return st.bdd.var(cells.var(set_cells::outputs, c)); };
	// The second output splits the part outside the first one in two.
	st.moves = { { st.bdd.conj(bit(0), bit(128)) } };
	const std::vector<trefs> open(3, trefs{ nullptr });
	const auto outside = bit(0);
	CHECK(st.left_to(0, 0, open) == outside);
	// With both outputs open the input cell itself must be occupied.
	const auto occupied = st.bdd.var(cells.var(set_cells::inputs, 0));
	CHECK(st.left_to(0, 2, open) == occupied);
	// A move of another group still reads the first output when only
	// the second one is open. It must leave something outside it.
	for (bool full : { false, true }) {
		auto win = open;
		win[0][0] = full ? tau::_1(sbf) : tau::_0(sbf);
		auto left = st.left_in_words(0, win, 2, nullptr,
			std::vector<int>(st.w.vars(), -1));
		REQUIRE(left.has_value());
		auto truth = normalize_non_temp<node_t>(left.value());
		REQUIRE(truth.has_value());
		CHECK(tau::get(truth.value()).equals_T() == !full);
	}
	CHECK_FALSE(st.bdd.full);
}

// The moves of a strategy over `n` streams of a dense order that comparisons
// tie to each other, each read at the current step only: point s is stream s.
struct order_moves : code_strategy<node_t> {
	using code_strategy<node_t>::order_slot;

	static code_window tied(size_t n) {
		code_window w;
		for (size_t s = 0; s < n; ++s) {
			code_window::stream x;
			x.name = "o" + std::to_string(s + 1);
			x.order = true;
			x.width = 0;
			x.tid = 1;
			w.streams.push_back(x);
			w.points.push_back({ .s = s, .k = 0, .tid = 1, .constant = {} });
		}
		w.layout();
		return w;
	}

	explicit order_moves(size_t n)
		: code_strategy<node_t>(tied(n), data_bdd(100000)) {}

	data_bdd::id literal(size_t p, size_t q, int r) {
		return order_literal(w, bdd, p, q, r);
	}

	// Places the points from `first` on where `move` holds, each among those
	// before it.
	bool place(data_bdd::id move, size_t first, std::vector<int>& bits) {
		std::vector<order_slot> slots;
		for (size_t p = first; p < w.points.size(); ++p) {
			order_slot x{ p, {} };
			for (size_t q = 0; q < p; ++q) x.beside.push_back(q);
			slots.push_back(x);
		}
		return settle(move, bits, slots,
			[&](data_bdd::id rest, std::vector<int>& b) {
				return pick(rest, b); });
	}
};

} // namespace

// A move over dense linear order values: outputs 0 to 5 copy inputs 0 to 5
// and one more output is above them all, asked for many orders of the inputs.
TEST_SUITE("the relations a move chooses") {
	TEST_CASE("they are a weak order, and the table keeps its size") {
		constexpr size_t n = 6, top = 2 * n;
		order_moves st(top + 1);
		const code_window& w = st.w;
		data_bdd& bdd = st.bdd;
		data_bdd::id move = data_bdd::T;
		for (size_t s = 0; s < n; ++s)
			move = bdd.conj(move, bdd.conj(st.literal(s, n + s, 0),
				st.literal(n + s, top, -1)));
		// the regions the outputs are taken out of are made once
		size_t nodes = 0;
		std::mt19937 any(1);
		for (int step = 0; step < 200; ++step) {
			std::vector<int> value;
			for (size_t s = 0; s < n; ++s) value.push_back((int)(any() % 5));
			for (size_t s = 0; s < n; ++s) value.push_back(value[s]);
			value.push_back(5);
			// how p compares with q, and what `bits` says of it
			auto below = [&](size_t p, size_t q) { return value[p] < value[q]; };
			std::vector<int> bits(w.vars(), -1);
			for (size_t i = 0; i < w.rel_points.size(); ++i) {
				auto [p, q] = w.rel_points[i];
				if (p >= n || q >= n) continue;
				bits[2 * i] = below(p, q);
				bits[2 * i + 1] = value[p] == value[q];
			}
			REQUIRE(st.place(move, n, bits));
			// the inputs and the move leave one order only
			bool right = true;
			for (size_t i = 0; i < w.rel_points.size(); ++i) {
				auto [p, q] = w.rel_points[i];
				right = right && bits[2 * i] == below(p, q)
					&& bits[2 * i + 1] == (value[p] == value[q]);
			}
			CHECK(right);
			if (!step) nodes = bdd.size();
		}
		CHECK(bdd.size() == nodes);
	}

	TEST_CASE("no move where the order of the inputs forbids it") {
		order_moves st(3);
		// output 2 is at least input 1 and at most input 0, and not input 0
		const auto move = st.bdd.conj(st.bdd.neg(st.literal(2, 1, -1)),
			st.literal(2, 0, -1));
		auto [v, flip] = *st.w.relation(0, 1);
		for (int r : { -1, 0, 1 }) {
			std::vector<int> bits(st.w.vars(), -1);
			bits[v] = (flip ? -r : r) < 0;
			bits[v + 1] = r == 0;
			CHECK(st.place(move, 2, bits) == (r > 0));
		}
		// what is asked of the inputs is that and no more
		slot_quantifiers known;
		CHECK(quantify_slot(st.w, st.bdd, known, move, 2, true)
			== st.literal(1, 0, -1));
		CHECK(quantify_slot(st.w, st.bdd, known, st.bdd.neg(move), 2, false)
			== st.bdd.neg(st.literal(1, 0, -1)));
	}
}
