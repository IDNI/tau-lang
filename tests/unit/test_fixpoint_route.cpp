// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The direct fixpoint route (src/fixpoint_route.h): which shapes it takes,
// read as written and as `realizable` and `sat` hand them over, what it
// decides, and what a run that plays its strategy writes.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "api.h"
#include "fixpoint_route.h"

#include <algorithm>

using namespace idni::tau_lang;
using K = fixpoint_part_kind;
using R = fixpoint_part_role;

namespace {

std::optional<fixpoint_shape<node_t>> shape_of(const char* spec) {
	tref fm = spec_main(spec);
	REQUIRE(fm != nullptr);
	return fixpoint_route_shape<node_t>(fm);
}

bool taken(const char* spec) { return shape_of(spec).has_value(); }

// The formula `realizable` and `sat` give the route for @p spec: read as
// written, its warm-ups kept, its definitions applied and its top-level
// always statements merged.
tref prepared(const char* spec) {
	auto written = api<node_t>::get_spec_as_written(spec);
	REQUIRE(written.has_value());
	auto kept = api<node_t>::simplify_keeping_warm_ups(written.value());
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

std::optional<fixpoint_shape<node_t>> prepared_shape(const char* spec) {
	return fixpoint_route_shape<node_t>(prepared(spec));
}

fixpoint_verdict verdict(const char* spec) {
	auto v = fixpoint_route_realizable<node_t>(prepared(spec), 0);
	REQUIRE(v.has_value());
	return v.value();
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

TEST_SUITE("fixpoint route: shapes taken") {

	TEST_CASE("always, sometimes and always sometimes") {
		auto s = shape_of("(always o1[t] = i1[t]) && (sometimes o2[t] = 1)"
			" && (always sometimes o3[t] = 1).");
		REQUIRE(s.has_value());
		CHECK(!s->implication);
		CHECK(s->count(K::always, R::guarantee) == 1);
		CHECK(s->count(K::sometimes, R::guarantee) == 1);
		CHECK(s->count(K::recurring, R::guarantee) == 1);
		CHECK(s->count(K::always, R::hard) == 0);
	}

	TEST_CASE("the spellings G, F and parentheses") {
		auto s = shape_of("(G (o1[t] = 0)) && (G (F (o1[t] = 1))).");
		REQUIRE(s.has_value());
		CHECK(s->count(K::always, R::guarantee) == 1);
		CHECK(s->count(K::recurring, R::guarantee) == 1);
	}

	TEST_CASE("fixed conjuncts") {
		auto s = shape_of("(always o1[t] = o1[0]) && o1[0] = 1.");
		REQUIRE(s.has_value());
		CHECK(s->count(K::always, R::guarantee) == 1);
		CHECK(s->count(K::fixed, R::guarantee) == 1);
	}

	TEST_CASE("a formula over fixed positions alone") {
		CHECK(taken("o1[0] = i1[0] && o1[1] = 0."));
	}

	TEST_CASE("one implication: assumptions and guarantees") {
		auto s = shape_of("((always sometimes i1[t] = 1)"
			" && (always i2[t] = 0) && i1[0] = 0)"
			" -> ((always sometimes o1[t] = 1) && (sometimes o2[t] = 1)"
			" && (always (i2[t] = 1 -> o1[t] = 0))).");
		REQUIRE(s.has_value());
		CHECK(s->implication);
		CHECK(s->count(K::recurring, R::assumption) == 1);
		CHECK(s->count(K::always, R::assumption) == 1);
		CHECK(s->count(K::fixed, R::assumption) == 1);
		CHECK(s->count(K::recurring, R::guarantee) == 1);
		CHECK(s->count(K::sometimes, R::guarantee) == 1);
		CHECK(s->count(K::always, R::guarantee) == 1);
	}

	// the tree the reader makes of `a -> b`
	TEST_CASE("an implication spelled as a disjunction") {
		auto s = shape_of("!(always sometimes i1[t] = 1)"
			" || (always sometimes o1[t] = 1).");
		REQUIRE(s.has_value());
		CHECK(s->implication);
		CHECK(s->count(K::recurring, R::assumption) == 1);
		CHECK(s->count(K::recurring, R::guarantee) == 1);
	}

	TEST_CASE("the always statements of a conjunction merged into one") {
		auto s = shape_of("always (o1[t] = i1[t] && (sometimes o2[t] = 1)"
			" && o3[0] = 1 && (sometimes o2[t] = 0)).");
		REQUIRE(s.has_value());
		CHECK(s->count(K::always, R::guarantee) == 1);
		CHECK(s->count(K::recurring, R::guarantee) == 2);
		CHECK(s->count(K::fixed, R::guarantee) == 1);
	}

	TEST_CASE("a time constraint and a read back inside a body") {
		CHECK(taken("always ([t > 0] -> o1[t] = o1[t-1])."));
	}
}

TEST_SUITE("fixpoint route: shapes left to the LTL pipeline") {

	TEST_CASE("a disjunction of statements") {
		CHECK(!taken("(always o1[t] = 0) || (always o1[t] = 1)."));
	}

	TEST_CASE("a negated statement") {
		CHECK(!taken("!(sometimes o1[t] = 0)."));
	}

	TEST_CASE("a conjunct beside the implication") {
		CHECK(!taken("(always o2[t] = 0)"
			" && ((always sometimes i1[t] = 1)"
			" -> (always sometimes o1[t] = 1))."));
		CHECK(!taken("o3[0] = 1 && ((always sometimes i1[t] = 1)"
			" -> (always sometimes o1[t] = 1))."));
	}

	TEST_CASE("a sometimes assumption") {
		CHECK(!taken("(sometimes i1[t] = 1) -> (sometimes o1[t] = 1)."));
	}

	TEST_CASE("a free variable") {
		CHECK(!taken("always o1[t] = x."));
	}

	TEST_CASE("sometimes always") {
		CHECK(!taken("sometimes always o1[t] = 1."));
	}

	TEST_CASE("a past operator in a body") {
		CHECK(!taken("always ((o1[t] = 1) since (i1[t] = 1))."));
	}

	TEST_CASE("until") {
		CHECK(!taken("(o1[t] = 0) until (o1[t] = 1)."));
	}

	TEST_CASE("a temporal operator in an always body beside others") {
		CHECK(!taken("always (o1[t] = 0 || sometimes o1[t] = 1)."));
	}

	TEST_CASE("two implications") {
		CHECK(!taken("((always sometimes i1[t] = 1)"
			" -> (always sometimes o1[t] = 1))"
			" && ((always sometimes i2[t] = 1)"
			" -> (always sometimes o2[t] = 1))."));
	}

	TEST_CASE("a goal beside the implication") {
		CHECK(!taken("(always sometimes o2[t] = 1)"
			" && ((always sometimes i1[t] = 1)"
			" -> (always sometimes o1[t] = 1))."));
	}

	TEST_CASE("an implication under another connective") {
		CHECK(!taken("(always o2[t] = 0) || ((always sometimes i1[t] = 1)"
			" -> (always sometimes o1[t] = 1))."));
	}
}

TEST_SUITE("fixpoint route: shapes as realizable and sat hand them over") {

	TEST_CASE("an implication") {
		auto s = prepared_shape("(always sometimes i1[t] = 1)"
			" -> ((always sometimes o1[t] = 1) && (always o2[t] = i1[t])).");
		REQUIRE(s.has_value());
		CHECK(s->implication);
		CHECK(s->count(K::recurring, R::assumption) == 1);
		CHECK(s->count(K::recurring, R::guarantee) == 1);
		CHECK(s->count(K::always, R::guarantee) == 1);
	}

	TEST_CASE("an implication that reads back") {
		auto s = prepared_shape("((always sometimes i1[t] = 1)"
			" && (always ([t > 0] -> i2[t] = i2[t-1])))"
			" -> (always sometimes (o1[t] = 1 && i1[t-1] = 1)).");
		REQUIRE(s.has_value());
		CHECK(s->implication);
		CHECK(s->count(K::recurring, R::assumption) == 1);
		CHECK(s->count(K::always, R::assumption) == 1);
		CHECK(s->count(K::recurring, R::guarantee) == 1);
	}

	TEST_CASE("a fixed antecedent whose negation folds") {
		auto s = prepared_shape("i1[0] != 0 -> (always o1[t] = 1).");
		REQUIRE(s.has_value());
		CHECK(s->implication);
		CHECK(s->count(K::fixed, R::assumption) == 1);
		CHECK(s->count(K::always, R::guarantee) == 1);
	}

	TEST_CASE("always beside always sometimes") {
		auto s = prepared_shape("(always o1[t] = i1[t])"
			" && (always sometimes o2[t] = 1)"
			" && (always sometimes o2[t] = 0).");
		REQUIRE(s.has_value());
		CHECK(s->count(K::always, R::guarantee) == 1);
		CHECK(s->count(K::recurring, R::guarantee) == 2);
	}

	// the lookback of the consequent also splits a sometimes statement
	// that reads nothing back
	TEST_CASE("sometimes beside a statement that reads back") {
		auto s = prepared_shape("(always sometimes i1[t-1] = 1)"
			" -> (sometimes o1[t] = 1).");
		REQUIRE(s.has_value());
		REQUIRE(s->count(K::sometimes, R::guarantee) == 1);
		for (const auto& p : s->parts) if (p.kind == K::sometimes)
			CHECK(p.first != nullptr);
	}

	TEST_CASE("a fixed disjunction beside a statement that reads back") {
		auto s = prepared_shape("(o1[0] = 0 || o1[1] = 1)"
			" && (always ([t > 0] -> o2[t] = i1[t-1])).");
		REQUIRE(s.has_value());
		CHECK(s->count(K::fixed, R::guarantee) == 1);
		CHECK(s->count(K::always, R::guarantee) == 1);
	}

	TEST_CASE("a specification with a definition") {
		auto s = prepared_shape("f(x) := x'. always o1[t] = f(i1[t]).");
		REQUIRE(s.has_value());
		CHECK(s->count(K::always, R::guarantee) == 1);
	}
}

TEST_SUITE("fixpoint route: verdicts") {

	TEST_CASE("recurring goals and assumptions") {
		CHECK(verdict("(always sometimes i1[t]:sbf = 1) -> (always sometimes"
			" (o1[t]:sbf = 1 && i1[t] = 1)).")
			== fixpoint_verdict::realizable);
		CHECK(verdict("always sometimes (o1[t]:sbf = 1 && i1[t]:sbf = 1).")
			== fixpoint_verdict::unrealizable);
		CHECK(verdict("(always sometimes o1[t]:sbf = 0)"
			" && (always sometimes o1[t] = 1).")
			== fixpoint_verdict::realizable);
	}

	TEST_CASE("a safety statement that blocks a goal") {
		CHECK(verdict("(always ([t > 0] -> o1[t]:sbf = o1[t-1]))"
			" && (always sometimes o1[t] = 1).")
			== fixpoint_verdict::realizable);
		CHECK(verdict("(always ([t > 0] -> o1[t]:sbf = o1[t-1]))"
			" && (always sometimes o1[t] = 1) && o1[0] = 0.")
			== fixpoint_verdict::unrealizable);
	}

	// No vertex of the repeating steps names a fixed position, so these stay
	// with the LTL pipeline: read as a position relative to the step, i1[0]
	// would move with it.
	TEST_CASE("a fixed position read at every step") {
		CHECK(verdict("always o1[t]:sbf = i1[0]:sbf.")
			== fixpoint_verdict::not_taken);
		CHECK(verdict("(always o1[t]:sbf = i1[0]:sbf)"
			" && (always ([t > 0] -> o1[t] = o1[t-1])).")
			== fixpoint_verdict::not_taken);
	}

	TEST_CASE("a fixed position read at the first steps only") {
		CHECK(verdict("always ([t < 2] -> o1[t]:sbf = i1[0]:sbf).")
			== fixpoint_verdict::realizable);
		CHECK(verdict("always ([t < 2] -> o1[t]:sbf = i1[1]:sbf).")
			== fixpoint_verdict::unrealizable);
	}
}

TEST_SUITE("fixpoint route: strategies") {

	TEST_CASE("a strategy comes with realizable alone") {
		std::shared_ptr<data_game_strategy<node_t>> strategy;
		CHECK(strategy_of("(always sometimes o1[t]:sbf = 0)"
			" && (always sometimes o1[t] = 1).", strategy)
			== fixpoint_verdict::realizable);
		CHECK(strategy != nullptr);
		CHECK(strategy_of("always sometimes (o1[t]:sbf = 1"
			" && i1[t]:sbf = 1).", strategy)
			== fixpoint_verdict::unrealizable);
		CHECK(strategy == nullptr);
	}

	TEST_CASE("a machine when one is needed") {
		std::shared_ptr<data_game_strategy<node_t>> strategy;
		CHECK(strategy_of("(always sometimes o1[t]:sbf = 0)"
			" && (always sometimes o1[t] = 1).", strategy, true)
			== fixpoint_verdict::realizable);
		REQUIRE(strategy != nullptr);
		CHECK(strategy->view != nullptr);
	}

	// `run` takes these as written: the normal form of the implication is a
	// disjunction of `sometimes` and `always`
	TEST_CASE("the formulas a run takes as written") {
		CHECK(fixpoint_route_plays<node_t>(prepared(
			"(always i1[t]:sbf = 1) -> (always o1[t]:sbf = 1).")));
		CHECK(!fixpoint_route_plays<node_t>(prepared(
			"always o1[t]:sbf = i1[t]:sbf.")));
		CHECK(!fixpoint_route_plays<node_t>(prepared(
			"(o1[t]:sbf = 0) until (o1[t] = 1).")));
	}
}

TEST_SUITE("fixpoint route: runs") {

	// no single step meets both goals, and each recurs
	TEST_CASE("two recurring goals in conflict") {
		auto o1 = run_o1("(always sometimes o1[t]:tau = 0)"
			" && (always sometimes o1[t] = 1).", {}, 8);
		CHECK(holds_from(o1, 4, "F"));
		CHECK(holds_from(o1, 4, "T"));
	}

	TEST_CASE("two sometimes goals in conflict") {
		auto o1 = run_o1("(sometimes o1[t]:tau = 0)"
			" && (sometimes o1[t] = 1).", {}, 8);
		CHECK(holds_from(o1, 0, "F"));
		CHECK(holds_from(o1, 0, "T"));
	}

	TEST_CASE("a recurring goal beside a safety statement") {
		auto o1 = run_o1("(always ([t > 0] -> o1[t]:tau = o1[t-1]'))"
			" && (always sometimes o1[t] = 1).", {}, 6);
		for (size_t t = 1; t < 6; ++t) CHECK(o1[t] != o1[t - 1]);
	}

	TEST_CASE("a recurring goal that waits for its assumption") {
		const strings i1{ "F", "T", "F", "T", "F", "T", "F", "T" };
		auto o1 = run_o1("(always sometimes i1[t]:tau = 1) -> (always"
			" sometimes (o1[t]:tau = 1 && i1[t] = 1)).", i1, 8);
		bool met = false;
		for (size_t t = 0; t < 8; ++t)
			met = met || (i1[t] == "T" && o1[t] == "T");
		CHECK(met);
	}

	// the guarantee holds up to the step that breaks the assumption
	TEST_CASE("an assumption the inputs break") {
		auto o1 = run_o1("(always i1[t]:tau = 1) -> (always"
			" o1[t]:tau = 1).", { "T", "T", "F", "T" }, 4);
		CHECK(o1[0] == "T");
		CHECK(o1[1] == "T");
	}

	TEST_CASE("a revision adds a goal in conflict") {
		auto o1 = run_o1("(always u[t]:tau = i1[t]:tau)"
			" && (always sometimes o1[t]:tau = 1).",
			{ "F", "always sometimes o1[t] = 0", "F", "F",
				"F", "F", "F", "F", "F", "F" }, 10);
		CHECK(holds_from(o1, 4, "F"));
		CHECK(holds_from(o1, 4, "T"));
	}
}
