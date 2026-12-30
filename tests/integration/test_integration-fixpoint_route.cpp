// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The direct fixpoint route (src/fixpoint_route.h) under the commands of the
// API. Every expected answer is worked out by hand from the meaning of the
// formula, over infinite and over finite traces, and each is asked with the
// route and, where ltlsynt runs, of the LTL pipeline. The runs are checked
// step by step against what the specification says of their streams.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "api.h"

#include <memory>
#include <string>

using namespace idni::tau_lang;

namespace {

struct route_scope {
	bool outer = ltl_fixpoint_route_param;
	explicit route_scope(bool on) { ltl_fixpoint_route_param = on; }
	~route_scope() { ltl_fixpoint_route_param = outer; }
};

struct semantics_scope {
	std::string outer = ltl_semantics_param;
	explicit semantics_scope(const char* s) { ltl_semantics_param = s; }
	~semantics_scope() { ltl_semantics_param = outer; }
};

bool answer(result<bool> r) {
	REQUIRE(r.has_value());
	return r.value();
}

// The verdicts of the route, including the two shortcuts for finite traces.
size_t routed() {
	auto count = [](const char* by) {
		const auto it = ltl_route_tally.find(by);
		return it == ltl_route_tally.end() ? 0 : it->second;
	};
	return count("direct fixpoints") + (ltl_finite_routing()
		? count("a trace ended in its first steps")
			+ count("ltlsynt beside the direct fixpoints")
		: count("a question without time"));
}

// The four commands on @p formula. A specification is satisfiable when some
// program meets it on every input.
void check_commands(const std::string& formula, bool realizable) {
	using api = api<node_t>;
	CHECK(answer(api::realizable(formula)) == realizable);
	CHECK(answer(api::unrealizable(formula)) == !realizable);
	CHECK(answer(api::sat(formula)) == realizable);
	CHECK(answer(api::unsat(formula)) == !realizable);
}

// @p route_alone: the pipeline takes long on the formula.
void check(const char* formula, bool infinite, bool finite,
	bool route_alone = false)
{
	CAPTURE(formula);
	for (bool over_finite : { false, true }) {
		CAPTURE(over_finite);
		semantics_scope semantics(over_finite ? "finite" : "infinite");
		const bool expected = over_finite ? finite : infinite;
		{
			route_scope route(true);
			const size_t before = routed();
			check_commands(formula, expected);
			CHECK(routed() > before);
		}
		if (route_alone || !ltlsynt_available()) continue;
		route_scope pipeline(false);
		CHECK(answer(api<node_t>::realizable(formula)) == expected);
	}
}

// The values of o1 and o2 in @p steps steps of @p spec, i1 reading @p inputs.
struct played { strings i1, o1, o2; };
played run(const char* spec, const strings& inputs, size_t steps) {
	interpreter_options options;
	options.input_remaps["i1"]
		= std::make_shared<vector_input_stream>(inputs);
	auto o1 = std::make_shared<vector_output_stream>();
	auto o2 = std::make_shared<vector_output_stream>();
	options.output_remaps["o1"] = o1;
	options.output_remaps["o2"] = o2;
	auto i = api<node_t>::get_interpreter(spec, options);
	REQUIRE(i.has_value());
	auto ran = i.value().run_loop(steps);
	REQUIRE(ran.has_value());
	CHECK(ran.value());
	played p{ inputs, o1->get_values(), o2->get_values() };
	REQUIRE(p.o1.size() >= steps);
	REQUIRE(p.o2.size() >= steps);
	return p;
}

// Its own game is large. o2[0] = 1 meets it: at step 0 the last `historically`
// asks one step alone, and the `sometimes` in it is met there.
const std::string deep =
	"((i1[t]:bv[1] = 1)"
	" S ((((o2[t]:bv[1] = 1 && o1[t]:bv[1] = 1)"
	" R (historically o2[t]:bv[1] = 1))"
	" S ((i1[t]:bv[1] = 1) W (historically o2[t]:bv[1] = 1)))"
	" S (((o2[t]:bv[1] = 1 -> i1[t]:bv[1] = 1)"
	" R ((i1[t]:bv[1] = 1) W (o2[t]:bv[1] = 1)))"
	" U (historically ((o2[t]:bv[1] = 1) W (o1[t]:bv[1] = 1))))))"
	" W (historically ((!(sometimes (!(i1[t]:bv[1] = 1))))"
	" W (sometimes (historically o2[t]:bv[1] = 1))))";

const strings some_inputs{ "0", "1", "1", "0", "0", "0", "1", "0", "0", "1",
	"0", "0" };

} // namespace

TEST_SUITE("fixpoint route: the commands") {

	TEST_CASE("goals that recur") {
		check("(G F (o1[t]:sbf = 0)) && (G F (o1[t]:sbf = 1))",
			true, false);
		check("(G F (i1[t]:sbf = 1)) -> (G F (o1[t]:sbf = 1"
			" && i1[t]:sbf = 1))", true, true);
		check("G F (o1[t]:sbf = 1 && i1[t]:sbf = 1)", false, false);
		check("G (i1[t]:sbf = 1 -> F (o1[t]:sbf = 1))", true, true);
	}

	TEST_CASE("nested untils") {
		check("((o1[t]:sbf = 1) U (o2[t]:sbf = 1)) U (o3[t]:sbf = 1)",
			true, true);
		check("((o1[t]:sbf = 1) U (o2[t]:sbf = 1)) U (i1[t]:sbf = 1)",
			false, false);
		// the environment may never set i1, and then o1 holds forever
		check("G ((o1[t]:sbf = 1) W (i1[t]:sbf = 1))", true, true);
		check("(G ((o1[t]:sbf = 1) W (i1[t]:sbf = 1)))"
			" && (F (o1[t]:sbf = 0))", false, false);
	}

	TEST_CASE("past operators") {
		check("G (o1[t]:sbf = 1 <-> (O (i1[t]:sbf = 1)))", true, true);
		check("G ((o1[t]:sbf = 1) S (i1[t]:sbf = 1))", false, false);
		check("(F (O (F (o1[t]:sbf = 1)))) && (G (o1[t]:sbf = 0))",
			false, false);
	}

	TEST_CASE("a rule from step one leaves the first witness but prevents recurrence") {
		// At step 1 the once can remember that the bit was 1 at step 0.
		// A recurring goal would also need a witness at or after step 1.
		check("(G ([t < 1] || o1[t]:bv[1] = 0))"
			" && (F ([t = 1] && O (F (o1[t]:bv[1] = 1))))", true, true);
		check("(G ([t < 1] || o1[t]:bv[1] = 0))"
			" && (F ([t = 1] && O (G F (o1[t]:bv[1] = 1))))", false, false);
	}

	TEST_CASE("what a finite trace leaves out") {
		check("G (o1[t]:sbf = i1[t+1]:sbf)", false, false);
		// a trace of one step meets it, and none that has to reach a second
		check("G (o1[t]:sbf = i1[t+1*]:sbf)", false, true);
		check("(G (o1[t]:sbf = i1[t+1*]:sbf)) && (F [t = 1])",
			false, false);
		check("G ([t = 0] || i1[0]:sbf = 1)", false, true);
		check("(G ([t = 0] || i1[0]:sbf = 1)) && (F [t = 1])",
			false, false);
	}

	TEST_CASE("a formula nested deep") {
		check(deep.c_str(), true, true, true);
		check(("(" + deep + ") && (sometimes i1[t]:bv[1] = 1)").c_str(),
			false, false, true);
	}

	TEST_CASE("steps far away") {
		check("(G ([t = 1000000] <-> o1[t]:sbf = 1))"
			" && (F (o1[t]:sbf = 1))", true, true, true);
		check("(G ([t >= 1000000] || o1[t]:sbf = 0))"
			" && (F (o1[t]:sbf = 1)) && (G [t < 1000000])",
			false, false, true);
	}
}

TEST_SUITE("fixpoint route: runs that keep the specification") {

	TEST_CASE("an output that remembers an input") {
		const auto p = run("always (o1[t]:bv[1] = 1 <->"
			" (once i1[t]:bv[1] = 1)) && (always o2[t]:bv[1] = 0).",
			some_inputs, 10);
		bool seen = false;
		for (size_t t = 0; t < 10; ++t) {
			seen = seen || p.i1[t] == "1";
			CAPTURE(t);
			CHECK(p.o1[t] == (seen ? "1" : "0"));
			CHECK(p.o2[t] == "0");
		}
	}

	TEST_CASE("a request is answered, never without one") {
		// o1 answers a request of i1 that is still open, and o2 says one is
		const auto p = run("(always (i1[t]:bv[1] = 1"
			" -> (sometimes o1[t]:bv[1] = 1)))"
			" && (always (o1[t] = 1 -> i1[t] = 1 || ([t > 0]"
			" && o2[t-1]:bv[1] = 1)))"
			" && (always (o2[t] = 1 <-> (o1[t] = 0"
			" && (i1[t] = 1 || ([t > 0] && o2[t-1] = 1))))).",
			some_inputs, 12);
		bool open = false;
		size_t answers = 0;
		for (size_t t = 0; t < 12; ++t) {
			open = open || p.i1[t] == "1";
			CAPTURE(t);
			if (p.o1[t] == "1") {
				CHECK(open);
				open = false;
				++answers;
			}
			CHECK(p.o2[t] == (open ? "1" : "0"));
		}
		CHECK(answers > 0);
	}

	// the program wins a stronger formula, which asks the same of o1
	TEST_CASE("a formula nested deep beside a rule") {
		const auto p = run(("(" + deep
			+ ") && (always o1[t]:bv[1] = i1[t]:bv[1]).").c_str(),
			some_inputs, 12);
		for (size_t t = 0; t < 12; ++t) CHECK(p.o1[t] == p.i1[t]);
	}

	TEST_CASE("the same program each time") {
		// the program meets a stronger formula; what ran before, over other
		// types too, changes nothing in it
		const auto once = run((deep + ".").c_str(), some_inputs, 12);
		check_commands("(G (o3[t]:bv[8] = i3[t]:bv[8] + {1}:bv[8]))"
			" && (G F (o4[t]:sbf = i4[t]:sbf))", true);
		run("always (o1[t]:bv[1] = i1[t]:bv[1] "
			"&& o2[t]:bv[1] = i1[t]:bv[1]').", some_inputs, 3);
		const auto again = run((deep + ".").c_str(), some_inputs, 12);
		CHECK(once.o1 == again.o1);
		CHECK(once.o2 == again.o2);
	}

	TEST_CASE("an until in an until") {
		// ((o1 = 1) U (o2 = 1)) U (o1 = 0 && o2 = 0): the goal comes, and
		// every step before it lies on a stretch of o1 = 1 up to an o2 = 1
		const auto p = run("((o1[t]:bv[1] = 1) until (o2[t]:bv[1] = 1))"
			" until (o1[t] = 0 && o2[t] = 0).", some_inputs, 12);
		size_t goal = 0;
		while (goal < 12 && (p.o1[goal] != "0" || p.o2[goal] != "0"))
			++goal;
		REQUIRE(goal < 12);
		if (goal > 0) CHECK(p.o2[goal - 1] == "1");
		for (size_t t = 0; t < goal; ++t)
			CHECK((p.o1[t] == "1" || p.o2[t] == "1"));
	}
}
