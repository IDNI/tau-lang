// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Several statements in one specification, `A. B.`, read as their
// conjunction: the verdicts and the runs of `A && B`, in a text, on an input
// and in a constant of type tau. Each statement keeps its own rules: a time t
// outside every temporal operator is refused, and no always is added.

#include "test_init.h"
#include "test_tau_helpers.h"

using tau_api = api<node_t>;

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "testing"

namespace {

std::string text_of(const report& rep) {
	std::ostringstream os;
	os << rep;
	return os.str();
}

std::string verdict(const result<bool>& r) {
	return !r.has_value() ? "none" : r.value() ? "yes" : "no";
}

// What a run of @p spec does on @p inputs, the values of i1 step by step.
std::string run_of(const std::string& spec,
	const std::vector<std::string>& inputs)
{
	tau_api::reset_definitions();
	auto i = tau_api::get_interpreter(spec);
	if (!i.has_value()) return "refused";
	std::string trace;
	for (const auto& value : inputs) {
		std::map<std::string, std::string> given;
		for (const auto& stream : i.value().inputs)
			given[get_var_name<node_t>(stream.first)] = value;
		auto r = tau_api::take_step(i.value(), given);
		if (!r.has_value()) return trace + "stopped";
		for (const auto& [at, v] : r.value().outputs)
			trace += at.name + "=" + v.text + " ";
		trace += "| ";
	}
	return trace;
}

struct pair_of_texts { const char* statements; const char* conjunction; };

} // namespace

TEST_SUITE("several statements") {

	const std::vector<pair_of_texts> texts = {
		{ "always o1[t] = i1[t]. always o2[t] = i1[t]'.",
			"always o1[t] = i1[t] && always o2[t] = i1[t]'." },
		{ "always o1[t] = i1[t].\nalways o2[t] = o1[t].\n"
				"always o3[t] = 1.",
			"always o1[t] = i1[t] && always o2[t] = o1[t] "
				"&& always o3[t] = 1." },
		// without the last '.', and with comments between
		{ "always o1[t] = 0. # one\n# two\nalways o2[t] = 1",
			"always o1[t] = 0 && always o2[t] = 1" },
		// a statement that reads back, from the step after the first
		{ "o1[0] = 0. always ([t > 0] -> o1[t] = o1[t-1]'). "
				"always o2[t] = i1[t].",
			"o1[0] = 0 && always ([t > 0] -> o1[t] = o1[t-1]') "
				"&& always o2[t] = i1[t]." },
		// contradictory statements
		{ "always o1[t] = 0. always o1[t] = 1.",
			"always o1[t] = 0 && always o1[t] = 1." },
		{ "always o1[t] = i1[t]. sometimes o1[t] = 1.",
			"always o1[t] = i1[t] && sometimes o1[t] = 1." },
		// definitions before the first, between two and after the last
		{ "f(x) := x'. always o1[t] = f(i1[t]). g(x) := f(x)'. "
				"always o2[t] = g(i1[t]).",
			"f(x) := x'. g(x) := f(x)'. always o1[t] = f(i1[t]) "
				"&& always o2[t] = g(i1[t])." },
		{ "always o1[t] = 1. always o2[t] = h(o1[t]). h(x) := x'.",
			"h(x) := x'. always o1[t] = 1 && always o2[t] = h(o1[t])." },
	};

	TEST_CASE("the verdicts are those of the conjunction") {
		for (const auto& [statements, conjunction] : texts) {
			CAPTURE(statements);
			const std::string a(statements), b(conjunction);
			CHECK(verdict(tau_api::sat(b)) != "none");
			CHECK(verdict(tau_api::sat(a)) == verdict(tau_api::sat(b)));
			CHECK(verdict(tau_api::realizable(a))
				== verdict(tau_api::realizable(b)));
			CHECK(verdict(tau_api::valid(a))
				== verdict(tau_api::valid(b)));
		}
	}

	TEST_CASE("the runs are those of the conjunction") {
		const std::vector<std::string> inputs{ "T", "F", "F", "T" };
		for (const auto& [statements, conjunction] : texts) {
			CAPTURE(statements);
			const std::string run = run_of(conjunction, inputs);
			CHECK(run_of(statements, inputs) == run);
			// both refused says nothing, but of one no run can meet
			CHECK((run != "refused") == (verdict(
				tau_api::realizable(conjunction)) == "yes"));
		}
	}

	// the main formula of a constant of type tau, and a rule on an input
	TEST_CASE("a constant holds several statements") {
		CHECK(verdict(tau_api::valid("{ always o1[t] = 0. "
			"always o2[t] = 1. }:tau = { always o1[t] = 0 "
			"&& always o2[t] = 1 }:tau")) == "yes");
		CHECK(verdict(tau_api::valid("{ always o1[t] = 0. "
			"always o1[t] = 1. }:tau = 0")) == "yes");
		CHECK(verdict(tau_api::valid("{ always o1[t] = 0. "
			"always o2[t] = 1. }:tau = { always o1[t] = 0 }:tau"))
				== "no");
	}

	TEST_CASE("a rule on an input and an update hold several statements") {
		for (const char* rule : { "always o5[t] = 1. always o6[t] = i1[t].",
			"always o5[t] = 1 && always o6[t] = i1[t]." })
		{
			CAPTURE(rule);
			tau_api::reset_definitions();
			auto i = tau_api::get_interpreter("always u[t] = i0[t].");
			REQUIRE_MESSAGE(i.has_value(), text_of(i.report()));
			auto given = tau_api::take_step(i.value(),
				{ { "i0", rule } });
			REQUIRE_MESSAGE(given.has_value(), text_of(given.report()));
			CHECK(given.value().update.status == update_status::applied);
			auto after = tau_api::take_step(i.value(),
				{ { "i0", "F." }, { "i1", "T" } });
			REQUIRE_MESSAGE(after.has_value(), text_of(after.report()));
			CHECK(after.value().outputs[{ "o5", 1 }].text == "T");
			CHECK(after.value().outputs[{ "o6", 1 }].text == "T");

			tau_api::reset_definitions();
			auto j = tau_api::get_interpreter("always o7[t] = 0.");
			REQUIRE_MESSAGE(j.has_value(), text_of(j.report()));
			auto done = tau_api::update(j.value(), rule);
			REQUIRE_MESSAGE(done.has_value(), text_of(done.report()));
			CHECK(done.value());
			auto step = tau_api::take_step(j.value(), { { "i1", "T" } });
			REQUIRE_MESSAGE(step.has_value(), text_of(step.report()));
			CHECK(step.value().outputs[{ "o5", 0 }].text == "T");
			CHECK(step.value().outputs[{ "o6", 0 }].text == "T");
			CHECK(step.value().outputs[{ "o7", 0 }].text == "F");
		}
	}

	// Each statement is a specification of its own for this check: the
	// always of one binds no time of another.
	TEST_CASE("a free time in a statement is refused and named") {
		auto r = tau_api::get_interpreter(
			"always o1[t] = 0. o2[t] = 1.");
		CHECK(!r.has_value());
		const std::string why = text_of(r.report());
		INFO(why);
		CHECK(why.find("too open") != std::string::npos);
		CHECK(why.find("o2[t]") != std::string::npos);
	}

	TEST_CASE("a term beside a formula is refused") {
		auto r = tau_api::get_interpreter("always o1[t] = 0. o2[0].");
		CHECK(!r.has_value());
		CHECK(text_of(r.report()).find("Multiple main formulas")
			!= std::string::npos);
	}

	// Two formulas on two lines with no '.' between them are no two
	// statements: a line can be meant to go on in the next.
	TEST_CASE("a statement ends with its '.'") {
		auto r = tau_api::get_interpreter(
			"always o1[t] = 0\nalways o2[t] = 1.");
		CHECK(!r.has_value());
		const std::string why = text_of(r.report());
		INFO(why);
		CHECK(why.find("Multiple main formulas") != std::string::npos);
		CHECK(why.find("ends with a '.'") != std::string::npos);
		for (const char* ended : { "always o1[t] = 0. # one\nalways o2[t] = 1.",
			"always o1[t] = 0\n.\nalways o2[t] = 1." })
		{
			CAPTURE(ended);
			CHECK(tau_api::get_interpreter(ended).has_value());
		}
	}

	// `.` with no space after it is still the '.' of a member path or the
	// end of a definition.
	TEST_CASE("a text of several statements has one reading") {
		for (const char* text : { "x = 0. y = 0. z = 0.",
			"f(x) := x'. x = 0. y = f(x)." })
		{
			CAPTURE(text);
			tau_guards::use_configured();
			auto parsed = tau_parser::instance().parse(text,
				std::string(text).size(), { .start = tau_parser::spec });
			REQUIRE(parsed.found);
			CHECK(!parsed.is_ambiguous());
		}
	}

	// `o1[t] <= 1` holds for every value, and folds to T: the output is
	// written all the same, so the run plays it.
	TEST_CASE("an output whose constraint always holds is played") {
		const std::string trace = run_of(
			"always o1[t]:sbf <= 1 && always o2[t]:sbf = i1[t]:sbf.",
			{ "1", "0" });
		CAPTURE(trace);
		const size_t end = trace.find("| ");
		REQUIRE(end != std::string::npos);
		const std::string steps[] = { trace.substr(0, end),
			trace.substr(end + 2) };
		CHECK(steps[0].find("o1=0 ") != std::string::npos);
		CHECK(steps[0].find("o2=1 ") != std::string::npos);
		CHECK(steps[1].find("o1=0 ") != std::string::npos);
		CHECK(steps[1].find("o2=0 ") != std::string::npos);
	}

#ifdef TAU_PACK_HAS_BA_BV
	// One mode for the whole specification: it has one main formula. A
	// directive that changes the mode between two statements is refused,
	// whichever way it changes it, also from the mode in force before the
	// text; one that repeats the mode changes nothing.
	TEST_CASE("an overflow directive between two statements is refused") {
		auto off = [](std::string_view directive, bool if_none) {
			return directive.empty() ? if_none
				: directive.find("off") != directive.npos; };
		for (const char* before : { "", "overflow on. ", "overflow off. " })
			for (const char* between : { "", "overflow on. ",
				"overflow off. " })
			{
				CAPTURE(before);
				CAPTURE(between);
				// (the cases before it give o1 another type)
				tau_api::reset_definitions();
				const bool first_off = off(before, !overflow_on_by_default);
				const std::string text = before
					+ std::string("always o1[t]:bv[8] = i1[t]:bv[8]. ")
					+ between + "always o2[t]:bv[8] = o1[t].";
				auto r = tau_api::get_interpreter(text);
				INFO(text_of(r.report()));
				CHECK(r.has_value()
					== (off(between, first_off) == first_off));
				if (!r.has_value()) CHECK(text_of(r.report())
					.find("one overflow mode") != std::string::npos);
				CHECK(tau_api::sat(text).has_value() == r.has_value());
			}
	}

	TEST_CASE("so is a rounding directive") {
		// (the cases before it give o1 another type)
		tau_api::reset_definitions();
		CHECK(tau_api::get_interpreter("rounding up. "
			"always o1[t]:f32 = i1[t]:f32 / {3.0}:f32. "
			"always o2[t]:f32 = o1[t].").has_value());
		// the mode in force, written again, changes nothing
		CHECK(tau_api::get_interpreter(
			"always o1[t]:f32 = i1[t]:f32. rounding even. "
			"always o2[t]:f32 = o1[t].").has_value());
		auto r = tau_api::get_interpreter("rounding up. "
			"always o1[t]:f32 = i1[t]:f32 / {3.0}:f32. rounding down. "
			"always o2[t]:f32 = i1[t]:f32 / {3.0}:f32.");
		CHECK(!r.has_value());
		CHECK(text_of(r.report()).find("one rounding mode")
			!= std::string::npos);
	}

	TEST_CASE("a definition after a directive types its streams") {
		for (const char* directive : { "overflow off. ", "rounding down. " })
		{
			CAPTURE(directive);
			tau_api::reset_definitions();
			auto r = tau_api::get_interpreter(std::string(directive)
				+ "p() := always o1[t]:bv[8] = o2[t]:bv[8]. p().");
			INFO(text_of(r.report()));
			CHECK(r.has_value());
			// a stream that the definition leaves open takes no
			// default type: the main formula gives it another
			tau_api::reset_definitions();
			CHECK(tau_api::get_interpreter(std::string(directive)
				+ "q() := always o1[t] = o2[t]. "
				"always o1[t]:bv[8] = {2}:bv[8].").has_value());
		}
	}
#endif // TAU_PACK_HAS_BA_BV
}
