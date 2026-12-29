// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// What the api says became of an update (api::last_update): whether it was
// applied, was implied already or was refused, and why; the same for a rule
// on an input, for update() and for can_extend().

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

// A run of a specification that takes a rule on i0 when the rule is not 0
// and says so on o0, as a host that is governed by rules writes it.
struct router {
	interpreter<node_t> i;

	static router make() {
		tau_api::reset_definitions();
		auto built = tau_api::get_interpreter("always ((!(i0[t] = 0)) "
			"? (u[t] = i0[t] && o0[t] = 0) : o0[t] = 1).");
		REQUIRE_MESSAGE(built.has_value(), text_of(built.report()));
		return { std::move(built.value()) };
	}
	// The outcome of a step that reads @p rule on i0.
	tau_api::step_outcome give(const std::string& rule) {
		std::map<std::string, std::string> inputs{ { "i0", rule } };
		// a rule in force can read streams of its own
		for (const auto& stream : i.inputs)
			inputs.emplace(get_var_name<node_t>(stream.first), "0");
		auto r = tau_api::take_step(i, inputs);
		REQUIRE_MESSAGE(r.has_value(), text_of(r.report()));
		REQUIRE(r.value().missing.empty());
		return r.value();
	}
	std::string output(const tau_api::step_outcome& done,
		const std::string& name)
	{
		for (const auto& [at, value] : done.outputs)
			if (at.name == name) return value.text;
		return "no output";
	}
};

update_result applied(size_t at) { return update_result::accepted(at, true); }
update_result unchanged(size_t at) {
	return update_result::accepted(at, false);
}
update_result refused(size_t at, update_refusal why) {
	return update_result::refused(at, why);
}

std::string words(const update_result& u) {
	return std::string(update_status_name(u.status)) + " "
		+ (u.reason ? std::string(update_refusal_name(*u.reason)) : "-")
		+ " " + std::to_string(u.revision_before)
		+ " " + std::to_string(u.revision_after);
}

#define CHECK_UPDATE(got, expected) CHECK(words(got) == words(expected))

} // namespace

TEST_SUITE("the result of an update") {

	TEST_CASE("a step that carries no rule") {
		auto run = router::make();
		auto done = run.give("F.");
		CHECK_UPDATE(done.update, update_result::nothing(0));
		CHECK(run.output(done, "o0") == "T");
	}

#ifdef TAU_PACK_HAS_BA_SBF
	// The refused rules, each with the reason, and what they have in common:
	// nothing changes, and the specification goes on as if none were given.
	const std::vector<std::pair<std::string, update_refusal>> refusals = {
		{ "always (o5[t]:sbf = 0 && o5[t]:sbf = 1)",
			update_refusal::unsat },
		{ "always (o5[t]:sbf = i7[t]:sbf && o5[t]:sbf != i7[t]:sbf)",
			update_refusal::unsat },
		{ "always i7[t]:sbf = 0", update_refusal::restricts_inputs },
		{ "always (i7[t]:sbf = 0 && o5[t]:sbf = 1)",
			update_refusal::restricts_inputs },
		{ "always o5[t]:sbf = i7[t+1]:sbf",
			update_refusal::unrealizable },
	};

	TEST_CASE("a rule is applied once, then it is implied") {
		auto run = router::make();
		const std::string rule = "always o5[t]:sbf = 1";
		CHECK_UPDATE(run.give(rule + ".").update, applied(0));
		CHECK(tau_api::spec_revision(run.i) == 1);
		const std::string spec = tau_api::current_spec(run.i);
		CHECK_UPDATE(run.give(rule + ".").update, unchanged(1));
		CHECK(tau_api::spec_revision(run.i) == 1);
		CHECK(tau_api::current_spec(run.i) == spec);
		auto after = run.give("F.");
		CHECK_UPDATE(after.update, update_result::nothing(1));
		CHECK(run.output(after, "o5") == "1");
		CHECK_UPDATE(run.give("always o5[t]:sbf = 0.").update, applied(1));
		CHECK(tau_api::spec_revision(run.i) == 2);
	}

	// The run of a specification with a part that is not decided plays a
	// formula that implies it, here `always o2[t] = 0`. An update would revise
	// that one and forget the quantifier, which the text asks for once o2 is
	// not 0: it is refused with the reason, and the run goes on.
	TEST_CASE("a run that plays a stronger formula takes no update") {
		tau_api::reset_definitions();
		auto built = tau_api::get_interpreter("always (o2[t]:sbf = 0 || "
			"(all x:sbf sometimes o1[t]:sbf = x)).");
		REQUIRE_MESSAGE(built.has_value(), text_of(built.report()));
		auto& i = built.value();
		// what was written, so that a run made from it is this one again
		const std::string spec = tau_api::current_spec(i);
		CHECK(spec.find("all ") != std::string::npos);
		auto again = tau_api::get_interpreter(spec + ".");
		REQUIRE_MESSAGE(again.has_value(), text_of(again.report()));
		CHECK(tau_api::current_spec(again.value()).find("all ")
			!= std::string::npos);
		CHECK_FALSE(tau_api::update(again.value(),
			"always o2[t]:sbf = 1").has_value());
		for (const char* rule : { "always o2[t]:sbf = 1",
			"always o3[t]:sbf = 1" })
		{
			auto asked = tau_api::can_extend(i, rule);
			CHECK_FALSE(asked.has_value());
			auto taken = tau_api::update(i, rule);
			CHECK_FALSE(taken.has_value());
			CHECK(text_of(taken.report()).find("this run takes no update")
				!= std::string::npos);
			CHECK_UPDATE(i.last_update,
				refused(0, update_refusal::failed));
			CHECK(tau_api::spec_revision(i) == 0);
			CHECK(tau_api::current_spec(i) == spec);
		}
		auto done = tau_api::take_step(i, {});
		REQUIRE_MESSAGE(done.has_value(), text_of(done.report()));
		bool named = false;
		for (const auto& [at, value] : done.value().outputs)
			if (at.name == "o2") {
				named = true;
				CHECK(value.text == "0");
			}
		CHECK(named);
	}

	// The start of a statement that reads ahead stands in the text of the
	// specification, so that it is read back: o2[0] is free, o2[1] is 0.
	TEST_CASE("a run that plays a stronger formula gives its specification") {
		tau_api::reset_definitions();
		auto built = tau_api::get_interpreter("(always (o2[t+1]:sbf = 0 || "
			"(all x:sbf sometimes o1[t]:sbf = x))) && o2[0]:sbf = 1.");
		REQUIRE_MESSAGE(built.has_value(), text_of(built.report()));
		const std::string spec = tau_api::current_spec(built.value());
		INFO(spec);
		CHECK(spec.find("all ") != std::string::npos);
		auto again = tau_api::get_interpreter(spec + ".");
		REQUIRE_MESSAGE(again.has_value(), text_of(again.report()));
		for (const char* o2 : { "1", "0" }) {
			auto done = tau_api::take_step(again.value(), {});
			REQUIRE_MESSAGE(done.has_value(), text_of(done.report()));
			for (const auto& [at, value] : done.value().outputs)
				if (at.name == "o2") CHECK(value.text == o2);
		}
	}

	// CONTROL: the same rule updates a run that plays what was written.
	TEST_CASE("a run that plays its specification takes the update") {
		tau_api::reset_definitions();
		auto built = tau_api::get_interpreter("always o2[t]:sbf = 0.");
		REQUIRE_MESSAGE(built.has_value(), text_of(built.report()));
		auto taken = tau_api::update(built.value(), "always o2[t]:sbf = 1");
		REQUIRE_MESSAGE(taken.has_value(), text_of(taken.report()));
		CHECK(taken.value());
		CHECK_UPDATE(built.value().last_update, applied(0));
	}

	// Rules that give an output its value, in a row: one the running rules
	// ask already leaves the specification as it is, however it is written.
	TEST_CASE("a rule that older rules imply together changes nothing") {
		auto run = router::make();
		CHECK_UPDATE(run.give("always o5[t]:sbf = 0.").update, applied(0));
		CHECK_UPDATE(run.give("always (i7[t]:sbf = 1 -> o5[t]:sbf = 1).")
			.update, applied(1));
		const std::string spec = tau_api::current_spec(run.i);
		for (const char* rule : {
			"always (i7[t]:sbf = 1 -> o5[t]:sbf = 1).",
			"always (i7[t]:sbf = 0 -> o5[t]:sbf = 0).",
			"always (i7[t]:sbf = 1 -> o5[t]:sbf = i7[t]:sbf)." })
		{
			CAPTURE(rule);
			CHECK_UPDATE(run.give(rule).update, unchanged(2));
			CHECK(tau_api::current_spec(run.i) == spec);
		}
		CHECK_UPDATE(run.give("always (i7[t]:sbf = 1 -> o5[t]:sbf = 0).")
			.update, applied(2));
	}

	// Two rules that read the step before hold the third together from step 1
	// on. At step 0, after a reset, they ask nothing, so the third is new.
	TEST_CASE("a rule that holds at step 0 too is not implied by later steps") {
		auto run = router::make();
		// i7 is read before the rules about its last value come
		run.give("always o6[t]:sbf = i7[t]:sbf.");
		run.give("always o5[t]:sbf = 0.");
		CHECK_UPDATE(run.give("always (i7[t-1]:sbf = 0 -> o5[t]:sbf = 1).")
			.update, applied(2));
		CHECK_UPDATE(run.give("always (i7[t-1]:sbf != 0 -> o5[t]:sbf = 1).")
			.update, applied(3));
		REQUIRE(run.i.reset().has_value());
		auto told = tau_api::update(run.i, "always o5[t]:sbf = 1.");
		REQUIRE_MESSAGE(told.has_value(), text_of(told.report()));
		auto done = tau_api::take_step(run.i,
			{ { "i0", "F." }, { "i7", "0" } });
		REQUIRE_MESSAGE(done.has_value(), text_of(done.report()));
		CHECK(run.output(done.value(), "o5") == "1");
	}

	// The rule that keeps the value of the step before asks nothing at step 0
	// of a run that starts again: the rule before it gives the value there.
	TEST_CASE("a rule that looks back plays from step 0 after a reset") {
		auto run = router::make();
		run.give("always o5[t]:sbf = i7[t]:sbf.");
		CHECK_UPDATE(run.give("always (i8[t]:sbf = 1 -> o5[t]:sbf = "
			"o5[t-1*]:sbf).").update, applied(1));
		REQUIRE(run.i.reset().has_value());
		for (const char* i7 : { "1", "0" }) {
			auto done = tau_api::take_step(run.i,
				{ { "i0", "F." }, { "i7", i7 }, { "i8", "1" } });
			REQUIRE_MESSAGE(done.has_value(), text_of(done.report()));
			CHECK(run.output(done.value(), "o5") == "1");
		}
	}

	TEST_CASE("the clock printed on u reads back from the start of the run") {
		std::string text;
		{
			auto run = router::make();
			run.give("always o5[t]:sbf = i7[t]:sbf.");
			auto done = run.give("always (i8[t]:sbf = 1 -> "
				"o5[t]:sbf = o5[t-1*]:sbf).");
			CHECK_UPDATE(done.update, applied(1));
			text = run.output(done, "u");
			CHECK(text.find("__") == std::string::npos);
			REQUIRE(text.find("[run ") != std::string::npos);
		}
		if (!text.ends_with('.')) text += '.';
		auto run = router::make();
		run.give("always o5[t]:sbf = i7[t]:sbf.");
		CHECK_UPDATE(run.give(text).update, applied(1));
		auto step = [&](const char* i7, const char* expected) {
			auto done = tau_api::take_step(run.i,
				{ { "i0", "F." }, { "i7", i7 }, { "i8", "1" } });
			REQUIRE_MESSAGE(done.has_value(), text_of(done.report()));
			CHECK(run.output(done.value(), "o5") == expected);
		};
		// The update can read the 0 just played. At reset the copy
		// supplies its first value again.
		step("1", "0");
		REQUIRE(run.i.reset().has_value());
		step("1", "1");
		step("0", "1");
	}

	// No step after the update has run < 1, so nothing asks for the step
	// before o6 began. A run that starts again has such a step.
	TEST_CASE("a clock of the run that has expired counts again after a reset") {
		auto run = router::make();
		run.give("always o5[t]:sbf = i7[t]:sbf.");
		CHECK_UPDATE(run.give("always (o6[t]:sbf = o5[t-1*]:sbf && "
			"([run < 1] -> o6[t-1]:sbf = 1)).").update, applied(1));
		auto reset = run.i.reset();
		REQUIRE_FALSE(reset.has_value());
		CHECK(text_of(reset.report()).find("o6[t-1]") != std::string::npos);
	}

	// The step played last settles the past operator. With the goal, which can miss
	// the steps of o5 that the run no longer has, the reads of the update are asked
	// for a second time. After either the star says that step 0 has no step before.
	TEST_CASE("a starred read has no value again after a reset of a run that "
		"keeps one step" * doctest::skip(!ltlsynt_available()))
	{
		struct restore_steps {
			size_t steps = tau_api::get_revision_history_steps();
			~restore_steps() { tau_api::set_revision_history_steps(steps); }
		} restore;
		tau_api::set_revision_history_steps(1);
		for (const char* goal : { "", " && (sometimes (always "
			"(o7[t]:sbf = 1 || o5[t-3]:sbf = 1)))" })
		{
			CAPTURE(goal);
			auto run = router::make();
			run.give("always o5[t]:sbf = i7[t]:sbf.");
			run.give("F.");
			run.give("F.");
			CHECK_UPDATE(run.give("(always (o6[t]:sbf = o5[t-1*]:sbf && "
				"(O (o5[-1]:sbf = 0))))" + std::string(goal) + ".").update,
				applied(1));
			auto reset = run.i.reset();
			REQUIRE_MESSAGE(reset.has_value(), text_of(reset.report()));
			std::string o6;
			for (const char* i7 : { "1", "0" }) {
				auto done = tau_api::take_step(run.i,
					{ { "i0", "F." }, { "i7", i7 } });
				REQUIRE_MESSAGE(done.has_value(), text_of(done.report()));
				o6 = run.output(done.value(), "o6");
			}
			CHECK(o6 == "1");
		}
	}

	TEST_CASE("a reset refuses a rule that needs the output before step 0") {
		auto run = router::make();
		run.give("always o5[t]:sbf = i7[t]:sbf.");
		CHECK_UPDATE(run.give("always (i8[t]:sbf = 1 -> o5[t]:sbf = "
			"o5[t-1]:sbf).").update, applied(1));
		const auto step = run.i.time_point;
		auto reset = run.i.reset();
		REQUIRE_FALSE(reset.has_value());
		const auto why = text_of(reset.report());
		CHECK(why.find("o5[t-1]") != std::string::npos);
		CHECK(why.find("at step 0 is a read before step 0, and the statement "
			"can depend on it there") != std::string::npos);
		// The refused reset leaves the previous output in place.
		CHECK(run.i.time_point == step);
		auto done = tau_api::take_step(run.i,
			{ { "i0", "F." }, { "i7", "1" }, { "i8", "1" } });
		REQUIRE_MESSAGE(done.has_value(), text_of(done.report()));
		CHECK(run.output(done.value(), "o5") == "0");
	}

	TEST_CASE("a clock can cover the read at a restart") {
		auto run = router::make();
		run.give("always o5[t]:sbf = i7[t]:sbf.");
		CHECK_UPDATE(run.give("always ([t > 0] && i8[t]:sbf = 1 -> "
			"o5[t]:sbf = o5[t-1]:sbf).").update, applied(1));
		auto reset = run.i.reset();
		REQUIRE_MESSAGE(reset.has_value(), text_of(reset.report()));
		auto done = tau_api::take_step(run.i,
			{ { "i0", "F." }, { "i7", "1" }, { "i8", "1" } });
		REQUIRE_MESSAGE(done.has_value(), text_of(done.report()));
		CHECK(run.output(done.value(), "o5") == "1");
	}

	TEST_CASE("the printed rule and reset both read the first input at step one") {
		for (const char* rule : { "always o6[t]:sbf = 1.", "sometimes o6[t]:sbf = 1." }) {
			CAPTURE(rule);
			tau_api::reset_definitions();
			auto built = tau_api::get_interpreter(
				"always ([t > 0] -> o5[t]:sbf = i7[t-1]:sbf).");
			REQUIRE_MESSAGE(built.has_value(), text_of(built.report()));
			auto& run = built.value();
			for (int j = 0; j < 3; ++j)
				REQUIRE(tau_api::take_step(run, { { "i7", "0" } }).has_value());
			auto told = tau_api::update(run, rule);
			REQUIRE_MESSAGE(told.has_value(), text_of(told.report()));
			REQUIRE(told.value());
			const auto text = tau_api::current_spec(run);
			INFO(text);
			auto read = tau_api::get_interpreter(text + ".");
			REQUIRE_MESSAGE(read.has_value(), text_of(read.report()));
			auto reset = run.reset();
			REQUIRE_MESSAGE(reset.has_value(), text_of(reset.report()));
			for (auto* i : { &run, &read.value() }) {
				for (size_t t = 0; t < 4; ++t) {
					auto done = tau_api::take_step(*i, { { "i7", t % 2 ? "0" : "1" } });
					REQUIRE_MESSAGE(done.has_value(), text_of(done.report()));
					if (!t) continue;
					REQUIRE(done.value().outputs.contains({ "o5", t }));
					CHECK(done.value().outputs.at({ "o5", t }).text == (t % 2 ? "1" : "0"));
				}
			}
		}
	}

	// README, “The time of an update”. The guards received at steps 2
	// and 3 open at 3 and 5. At 5 the newer rule reads step 3.
	TEST_CASE("two guarded reads keep their steps on the run clock at reset") {
		auto run = router::make();
		run.give("always o5[t]:sbf = i7[t]:sbf.");
		CHECK_UPDATE(run.give("always ([t > 0] && i8[t]:sbf = 1 -> "
			"o5[t]:sbf = o5[t-1]:sbf).").update, applied(1));
		CHECK_UPDATE(run.give("always ([t > 1] && i9[t]:sbf = 1 -> "
			"o5[t]:sbf = o5[t-2]:sbf).").update, applied(2));
		auto reset = run.i.reset();
		REQUIRE_MESSAGE(reset.has_value(), text_of(reset.report()));
		const std::array<std::array<const char*, 4>, 8> steps{ {
			// i7, i8, i9 and what o5 is
			{ "1", "1", "1", "1" }, { "0", "1", "1", "0" },
			{ "1", "0", "1", "1" }, { "0", "1", "0", "1" },
			{ "0", "0", "1", "0" }, { "0", "1", "1", "1" },
			{ "1", "0", "1", "0" }, { "0", "1", "1", "1" } } };
		for (const auto& [i7, i8, i9, o5] : steps) {
			auto done = tau_api::take_step(run.i, { { "i0", "F." },
				{ "i7", i7 }, { "i8", i8 }, { "i9", i9 } });
			REQUIRE_MESSAGE(done.has_value(), text_of(done.report()));
			CHECK(run.output(done.value(), "o5") == o5);
		}
	}

	TEST_CASE("a goal beside a copy leaves the copy at step zero") {
		for (size_t check : { 0u, 8u }) {
			CAPTURE(check);
			struct restore_check {
				size_t steps = tau_api::get_ltl_self_check_steps();
				~restore_check() { tau_api::set_ltl_self_check_steps(steps); }
			} restore;
			tau_api::set_ltl_self_check_steps(check);
			tau_api::reset_definitions();
			auto built = tau_api::get_interpreter(
				"(always o5[t]:sbf = i7[t]:sbf) && (sometimes o6[t]:sbf = 1).");
			REQUIRE_MESSAGE(built.has_value(), text_of(built.report()));
			auto& i = built.value();
			REQUIRE(tau_api::take_step(i, { { "i7", "0" } }).has_value());
			auto told = tau_api::update(i, "always ([t > 0] && i8[t]:sbf = 1 "
				"-> o5[t]:sbf = o5[t-1]:sbf).");
			REQUIRE_MESSAGE(told.has_value(), text_of(told.report()));
			REQUIRE(told.value());
			auto reset = i.reset();
			REQUIRE_MESSAGE(reset.has_value(), text_of(reset.report()));
			// The copy supplies steps 0 and 1. Step 2 repeats step 1.
			for (size_t t = 0; t < 3; ++t) {
				auto done = tau_api::take_step(i,
					{ { "i7", t == 1 ? "0" : "1" }, { "i8", "1" } });
				REQUIRE_MESSAGE(done.has_value(), text_of(done.report()));
				REQUIRE(done.value().outputs.contains({ "o5", t }));
				CHECK(done.value().outputs.at({ "o5", t }).text == (t ? "0" : "1"));
			}
		}
	}

	TEST_CASE("step zero of an update received at step two stays at two") {
		for (const char* rule : { "always ([t < 1] -> o5[t]:sbf = 1).",
			"o5[0]:sbf = 1." }) {
			CAPTURE(rule);
			auto run = router::make();
			run.give("always o5[t]:sbf = 0.");
			CHECK_UPDATE(run.give(rule).update, applied(1));
			auto reset = run.i.reset();
			REQUIRE_MESSAGE(reset.has_value(), text_of(reset.report()));
			CHECK(run.output(run.give("F."), "o5") == "0");
			CHECK(run.output(run.give("F."), "o5") == "0");
			CHECK(run.output(run.give("F."), "o5") == "1");
			CHECK(run.output(run.give("F."), "o5") == "0");
		}
	}

	TEST_CASE("a played fixed step is over and the guard on the copy stays") {
		tau_api::reset_definitions();
		auto built = tau_api::get_interpreter("o5[0]:sbf = 1 && "
			"(always ([t > 0] -> o5[t]:sbf = o5[t-1]:sbf)).");
		REQUIRE_MESSAGE(built.has_value(), text_of(built.report()));
		auto& i = built.value();
		REQUIRE(tau_api::take_step(i, {}).has_value());
		auto told = tau_api::update(i, "always (i8[t]:sbf = 1 -> o5[t]:sbf = 0).");
		REQUIRE_MESSAGE(told.has_value(), text_of(told.report()));
		REQUIRE(told.value());
		auto reset = i.reset();
		REQUIRE_MESSAGE(reset.has_value(), text_of(reset.report()));
		for (size_t t = 0; t < 3; ++t) {
			auto done = tau_api::take_step(i, { { "i8", t == 1 ? "1" : "0" } });
			REQUIRE_MESSAGE(done.has_value(), text_of(done.report()));
			REQUIRE(done.value().outputs.contains({ "o5", t }));
			CHECK(done.value().outputs.at({ "o5", t }).text == "0");
		}
	}

	// The revised statement already has the value of i7[0]. The new
	// condition first asks for 1 at step 2.
	TEST_CASE("reset plays the value substituted for a fixed input") {
		tau_api::reset_definitions();
		auto built = tau_api::get_interpreter("always o5[t]:sbf = i7[0]:sbf.");
		REQUIRE_MESSAGE(built.has_value(), text_of(built.report()));
		auto& i = built.value();
		auto first = tau_api::take_step(i, { { "i7", "0" } });
		REQUIRE_MESSAGE(first.has_value(), text_of(first.report()));
		auto told = tau_api::update(i,
			"always ([t > 0] && i8[t]:sbf = 1 -> o5[t]:sbf = 1).");
		REQUIRE_MESSAGE(told.has_value(), text_of(told.report()));
		REQUIRE(told.value());
		auto reset = i.reset();
		REQUIRE_MESSAGE(reset.has_value(), text_of(reset.report()));
		CHECK(i.time_point == 0);
		for (size_t t = 0; t < 4; ++t) {
			auto next = tau_api::take_step(i,
				{ { "i7", "1" }, { "i8", t == 3 ? "0" : "1" } });
			REQUIRE_MESSAGE(next.has_value(), text_of(next.report()));
			REQUIRE(next.value().outputs.contains({ "o5", t }));
			CHECK(next.value().outputs.at({ "o5", t }).text == (t == 2 ? "1" : "0"));
		}
	}

	TEST_CASE("a one-step demand that is over stays gone at reset") {
		tau_api::reset_definitions();
		auto built = tau_api::get_interpreter("always ([t = 0] ? "
			"o5[t]:sbf = 1 : o5[t]:sbf = 0).");
		REQUIRE_MESSAGE(built.has_value(), text_of(built.report()));
		auto& i = built.value();
		for (int step = 0; step < 3; ++step)
			REQUIRE(tau_api::take_step(i, {}).has_value());
		auto told = tau_api::update(i,
			"always ([t > 0] -> o5[t]:sbf = o5[t-1]:sbf).");
		REQUIRE_MESSAGE(told.has_value(), text_of(told.report()));
		REQUIRE(told.value());
		auto reset = i.reset();
		REQUIRE_MESSAGE(reset.has_value(), text_of(reset.report()));
		for (size_t step = 0; step < 6; ++step) {
			auto done = tau_api::take_step(i, {});
			REQUIRE_MESSAGE(done.has_value(), text_of(done.report()));
			REQUIRE(done.value().outputs.contains({ "o5", step }));
			CHECK(done.value().outputs.at({ "o5", step }).text == "0");
		}
	}

	TEST_CASE("an immediate rule beside a read that starts at step three") {
		auto run = router::make();
		run.give("always o5[t]:sbf = i7[t]:sbf.");
		CHECK_UPDATE(run.give("always (([t > 0] && i8[t]:sbf = 1 -> "
			"o5[t]:sbf = o5[t-1]:sbf) && o6[t]:sbf = 1).").update,
			applied(1));
		auto reset = run.i.reset();
		REQUIRE_MESSAGE(reset.has_value(), text_of(reset.report()));
		for (size_t t = 0; t < 4; ++t) {
			auto done = tau_api::take_step(run.i,
				{ { "i0", "F." }, { "i7", t % 2 ? "0" : "1" }, { "i8", "1" } });
			REQUIRE_MESSAGE(done.has_value(), text_of(done.report()));
			CHECK(run.output(done.value(), "o5") == (t == 1 ? "0" : "1"));
			CHECK(run.output(done.value(), "o6") == "1");
		}
	}

	TEST_CASE("a row of replacements keeps just the last change of value") {
		auto run = router::make();
		run.give("always o5[t]:sbf = 0.");
		auto bounds = [&] {
			const auto text = tau_api::current_spec(run.i);
			return std::count(text.begin(), text.end(), '[');
		};
		std::ptrdiff_t two = 0;
		for (size_t k = 1; k <= 48; ++k) {
			const auto step = run.give(k % 2
				? "always ([t > 0] -> o5[t]:sbf = 1)."
				: "always ([t > 0] -> o5[t]:sbf = 0).");
			CHECK_UPDATE(step.update, applied(k));
			if (k == 2) two = bounds();
		}
		CHECK(bounds() == two);
		auto reset = run.i.reset();
		REQUIRE_MESSAGE(reset.has_value(), text_of(reset.report()));
		// The last two replacements take effect at 48 and 49.
		// Their guards open one step later.
		for (size_t t = 0; t < 49; ++t) run.give("F.");
		CHECK(run.output(run.give("F."), "o5") == "1");
		CHECK(run.output(run.give("F."), "o5") == "0");
	}

	TEST_CASE("three and four guarded updates keep the first steps at reset") {
		struct restore_check {
			size_t steps = tau_api::get_ltl_self_check_steps();
			~restore_check() { tau_api::set_ltl_self_check_steps(steps); }
		} restore;
		for (size_t check : { 0u, 8u }) for (bool fourth : { false, true }) {
			CAPTURE(check);
			CAPTURE(fourth);
			tau_api::set_ltl_self_check_steps(check);
			auto run = router::make();
			run.give("always o5[t]:sbf = i7[t]:sbf.");
			for (size_t k = 1; k <= 3; ++k) {
				const std::string rule = "always ([t >= " + std::to_string(k)
					+ "] && i8[t]:sbf = 1 -> o5[t]:sbf = o5[t-"
					+ std::to_string(k) + "]:sbf).";
				CHECK_UPDATE(run.give(rule).update, applied(k));
			}
			// The first three guards open at 3, 5 and 7. The fourth
			// opens at 6 and wins over either of the last two.
			if (fourth) CHECK_UPDATE(run.give("always ([t > 0] && "
				"i9[t]:sbf = 1 -> o5[t]:sbf = o5[t-1]:sbf).").update,
				applied(4));
			for (int pass = 0; pass < 2; ++pass) {
				auto reset = run.i.reset();
				REQUIRE_MESSAGE(reset.has_value(), text_of(reset.report()));
				auto step = [&](const char* i7, const char* i8, const char* i9,
					const char* expected)
				{
					std::map<std::string, std::string> ins{
						{ "i0", "F." }, { "i7", i7 }, { "i8", i8 } };
					if (fourth) ins.emplace("i9", i9);
					auto done = tau_api::take_step(run.i, ins);
					REQUIRE_MESSAGE(done.has_value(), text_of(done.report()));
					CHECK(run.output(done.value(), "o5") == expected);
				};
				step("1", "1", "1", "1");
				step("0", "1", "0", "0");
				step("1", "0", "0", "1");
				step("0", "1", "1", "1");
				step("0", "0", "0", "0");
				step("0", "1", "0", "1");
				step("1", "1", "1", fourth ? "1" : "0");
				step("1", "1", "0", "0");
				step("0", "1", "1", fourth ? "0" : "1");
			}
		}
	}

	// A rule that asks something only of some inputs can be kept by every
	// program, though no program can force its negation: it is applied, as
	// the same rule written with ?: is.
	TEST_CASE("a guarded rule on an input is applied") {
		for (const char* rule : {
			"always (i7[t]:sbf = 1 -> o5[t]:sbf = 1).",
			"always (i7[t]:sbf = 1 ? o5[t]:sbf = 1 : o5[t]:sbf = 0)." })
		{
			CAPTURE(rule);
			auto run = router::make();
			CHECK_UPDATE(run.give(rule).update, applied(0));
			auto done = tau_api::take_step(run.i,
				{ { "i0", "F." }, { "i7", "1" } });
			REQUIRE_MESSAGE(done.has_value(), text_of(done.report()));
			CHECK(run.output(done.value(), "o5") == "1");
		}
	}

	TEST_CASE("a refused rule on an input names its reason") {
		auto run = router::make();
		CHECK_UPDATE(run.give("always o5[t]:sbf = 1.").update, applied(0));
		const std::string spec = tau_api::current_spec(run.i);
		for (const auto& [rule, why] : refusals) {
			CAPTURE(rule);
			auto done = run.give(rule + ".");
			CHECK_UPDATE(done.update, refused(1, why));
			CHECK(run.output(done, "o0") == "T");
			CHECK(run.output(done, "o5") == "1");
			CHECK(tau_api::spec_revision(run.i) == 1);
			CHECK(tau_api::current_spec(run.i) == spec);
		}
		// the run goes on, and takes the next rule
		CHECK_UPDATE(run.give("always o5[t]:sbf = 0.").update, applied(1));
	}

	// i7 is new to the run, so i7[t-1] reads no step at the rule's first
	// step: the rule depends on it there and is refused, and the starred
	// read makes the comparison true.
	TEST_CASE("a rule with a weak read of a new stream is applied") {
		auto run = router::make();
		CHECK_UPDATE(run.give("always o5[t]:sbf = i7[t-1]:sbf.").update,
			refused(0, update_refusal::history));
		CHECK_UPDATE(run.give("always o5[t]:sbf = i7[t-1*]:sbf.").update,
			applied(0));
		auto first = tau_api::take_step(run.i,
			{ { "i0", "F." }, { "i7", "1" } });
		REQUIRE_MESSAGE(first.has_value(), text_of(first.report()));
		auto second = tau_api::take_step(run.i,
			{ { "i0", "F." }, { "i7", "0" } });
		REQUIRE_MESSAGE(second.has_value(), text_of(second.report()));
		CHECK(run.output(second.value(), "o5") == "1");
	}

	// A step takes a rule that reads t outside every temporal operator to
	// u, and the update is then refused.
	TEST_CASE("a rule with a free time is refused as open") {
		auto run = router::make();
		CHECK_UPDATE(run.give("o5[t]:sbf = 1.").update,
			refused(0, update_refusal::open_time));
		CHECK(tau_api::spec_revision(run.i) == 0);
	}

	TEST_CASE("update and can_extend give the same result as a step") {
		auto run = router::make();
		run.give("F.");
		auto both = [&](const std::string& rule,
			const update_result& expected)
		{
			CAPTURE(rule);
			const size_t revision = tau_api::spec_revision(run.i);
			auto asked = tau_api::can_extend(run.i, rule);
			CHECK_UPDATE(tau_api::last_update(run.i), expected);
			CHECK(tau_api::spec_revision(run.i) == revision);
			auto done = tau_api::update(run.i, rule);
			CHECK_UPDATE(tau_api::last_update(run.i), expected);
			CHECK(tau_api::spec_revision(run.i)
				== expected.revision_after);
			CHECK(asked.has_value() == done.has_value());
			if (asked.has_value() && done.has_value())
				CHECK(asked.value() == done.value());
		};
		both("always o5[t]:sbf = 1", applied(0));
		// with the '.' of a specification, as a stream takes it
		both("always o5[t]:sbf = 1.", unchanged(1));
		for (const auto& [rule, why] : refusals)
			both(rule, refused(1, why));
		both("o5[t]:sbf = 1", refused(1, update_refusal::open_time));
		both("always o5[t]:sbf = x",
			refused(1, update_refusal::free_variable));
		both("always o5[t]:tau = 1", refused(1, update_refusal::type));
		both("this is no formula ((", refused(1, update_refusal::parse));
		both("always o5[t]:sbf = 0", applied(1));
	}

	// o9 is new to the run, so o9[t-1] reads no step at the first step of the update.
	// Each comparison that reads it is true or false on its own there, also where the
	// text says the same of every value.
	TEST_CASE("an update keeps a missing step that its text folds away") {
		tau_api::reset_definitions();
		REQUIRE(tau_api::get_definition(
			"ur_eq(x:sbf, y:sbf) := x = y").has_value());
		auto built = tau_api::get_interpreter(
			"always (u[t] = i0[t] && o1[t]:sbf = 0).");
		REQUIRE_MESSAGE(built.has_value(), text_of(built.report()));
		router run{ std::move(built.value()) };
		run.give("F.");
		const size_t revision = tau_api::spec_revision(run.i);
		for (const std::string part : {
			"o9[t-1]:sbf = o9[t-1]:sbf",
			"o9[t-1]:sbf & 0 = 0",
			"(o9[t-1]:sbf = 0 || !(o9[t-1]:sbf = 0))",
			"ur_eq(o9[t-1]:sbf, o9[t-1]:sbf)" })
		{
			CAPTURE(part);
			const std::string rule = "always ([t > 0] || (" + part
				+ " && o1[t]:sbf = 1))";
			const auto expected = refused(revision, update_refusal::history);
			auto asked = tau_api::can_extend(run.i, rule);
			CHECK_UPDATE(tau_api::last_update(run.i), expected);
			CHECK(!std::move(asked).value_or(true));
			auto told = tau_api::preview(run.i, rule);
			REQUIRE_MESSAGE(told.has_value(), text_of(told.report()));
			CHECK_UPDATE(told.value().update, expected);
			auto done = tau_api::update(run.i, rule);
			CHECK_UPDATE(tau_api::last_update(run.i), expected);
			CHECK(!std::move(done).value_or(true));
			CHECK_UPDATE(run.give(rule + ".").update, expected);
		}
		tau_api::reset_definitions();
	}

	// The same texts over a step that was played, and one that nothing depends on.
	TEST_CASE("an update that folds a step away takes one that was played") {
		for (const std::string part : {
			"o0[t-1]:tau = o0[t-1]:tau",
			"(o0[t-1]:tau = 0 || !(o0[t-1]:tau = 0))",
			"([t > 0] -> o9[t-1]:sbf = o9[t-1]:sbf)",
			"(o9[t-1]:sbf = o9[t-1]:sbf || o5[t]:sbf = o5[t]:sbf)" })
		{
			CAPTURE(part);
			auto run = router::make();
			run.give("F.");
			auto done = tau_api::update(run.i, "always (" + part
				+ " && o5[t]:sbf = 1)");
			CHECK_UPDATE(tau_api::last_update(run.i), applied(0));
			CHECK(std::move(done).value_or(false));
		}
	}

	// Both operations test the value at its own depth.
	TEST_CASE("can_extend reads a block over a constant as update does") {
		for (const std::string rule : {
			"always o5[t]:sbf = 1 && { <:c>:sbf = 0 }:tau != 0",
			"always o5[t]:sbf = 1 && { <:c>:sbf = 0 }:tau = 0",
			"always o5[t]:tau = { <:c>:sbf != 0 }:tau",
			"always (o5[t]:sbf = <:c>:sbf && { <:c>:sbf != 0 }:tau = 1)" })
		{
			CAPTURE(rule);
			auto run = router::make();
			run.give("F.");
			auto asked = tau_api::can_extend(run.i, rule);
			const auto expected = words(tau_api::last_update(run.i));
			auto done = tau_api::update(run.i, rule);
			CHECK(words(tau_api::last_update(run.i)) == expected);
			REQUIRE(asked.has_value() == done.has_value());
			if (asked.has_value())
				CHECK(asked.value() == done.value());
		}
	}

	// The type error is the step's own: the step is not taken.
	TEST_CASE("a rule that types a stream of the run otherwise fails its "
		"step")
	{
		auto run = router::make();
		CHECK_UPDATE(run.give("always o5[t]:sbf = 1.").update, applied(0));
		const auto at = run.i.time_point;
		auto r = tau_api::take_step(run.i,
			{ { "i0", "always o5[t]:tau = 1." } });
		CHECK(!r.has_value());
		CHECK(report_has_code(r.report(), code::type_error));
		CHECK_UPDATE(tau_api::last_update(run.i),
			refused(1, update_refusal::type));
		CHECK(run.i.time_point == at);
		CHECK_UPDATE(run.give("F.").update, update_result::nothing(1));
	}

	// The specification itself can turn down a rule that could be kept.
	TEST_CASE("a rule the specification does not take") {
		tau_api::reset_definitions();
		auto i = tau_api::get_interpreter("always (i1[t]:sbf = 0 "
			"? u[t] = 0 : u[t] = i0[t]).");
		REQUIRE_MESSAGE(i.has_value(), text_of(i.report()));
		const std::string rule = "always o5[t]:sbf = 1.";
		auto shut = tau_api::take_step(i.value(),
			{ { "i0", rule }, { "i1", "0" } });
		REQUIRE_MESSAGE(shut.has_value(), text_of(shut.report()));
		CHECK_UPDATE(shut.value().update,
			refused(0, update_refusal::not_taken));
		auto open = tau_api::take_step(i.value(),
			{ { "i0", rule }, { "i1", "1" } });
		REQUIRE_MESSAGE(open.has_value(), text_of(open.report()));
		CHECK_UPDATE(open.value().update, applied(0));
	}

	TEST_CASE("take_step names the inputs that were not given and changes "
		"nothing")
	{
		tau_api::reset_definitions();
		auto i = tau_api::get_interpreter(
			"always o1[t]:sbf = i1[t]:sbf & i2[t]:sbf.");
		REQUIRE_MESSAGE(i.has_value(), text_of(i.report()));
		auto r = tau_api::take_step(i.value(), { { "i1", "1" } });
		REQUIRE_MESSAGE(r.has_value(), text_of(r.report()));
		CHECK(r.value().missing
			== std::vector<stream_at>{ { "i2", 0 } });
		CHECK(r.value().outputs.empty());
		CHECK(i.value().time_point == 0);
		r = tau_api::take_step(i.value(),
			{ { "i1", "1" }, { "i2", "1" } });
		REQUIRE_MESSAGE(r.has_value(), text_of(r.report()));
		CHECK(r.value().missing.empty());
		REQUIRE(r.value().outputs.contains({ "o1", 0 }));
		CHECK(r.value().outputs[{ "o1", 0 }].text == "1");
		CHECK(r.value().outputs[{ "o1", 0 }].type == "sbf");
		CHECK(i.value().time_point == 1);
	}

	// An update given as a union reads the steps the run played, and one
	// that is not decided is refused: the step is taken either way.
	TEST_CASE("a union of updates that read the steps before") {
		tau_api::reset_definitions();
		auto i = tau_api::get_interpreter("always u[t] = (i1[t] | i2[t]) "
			"&& always o1[t]:sbf = i3[t]:sbf.");
		REQUIRE_MESSAGE(i.has_value(), text_of(i.report()));
		auto step = [&](const char* i1, const char* i2) {
			auto r = tau_api::take_step(i.value(),
				{ { "i1", i1 }, { "i2", i2 }, { "i3", "1" } });
			REQUIRE_MESSAGE(r.has_value(), text_of(r.report()));
			CHECK(r.value().outputs[{ "o1",
				(size_t)(i.value().time_point - 1) }].text == "1");
			return r.value().update;
		};
		CHECK(step("F", "F").status == update_status::none);
		// a step the run does not have
		auto no_step = step("always o2[t]:sbf = o1[-7]:sbf",
			"always o3[t]:sbf = o1[-7]:sbf");
		CHECK(no_step.status == update_status::refused);
		CHECK(no_step.reason == update_refusal::history);
		if (!ltlsynt_available()) return;
		CHECK(step("always o2[t]:sbf = o1[-1]:sbf",
			"always o3[t]:sbf = o1[-1]:sbf").status
				== update_status::applied);
		CHECK(step("F", "F").status == update_status::none);
	}

	// What preview() lists: the step a statement holds from, whether it holds
	// as a whole today, a word of it, and where it would be broken.
	struct loss { size_t since; bool held; std::string names, where; };

	void check_preview(interpreter<node_t>& i, const std::string& rule,
		const update_result& expected, const std::vector<loss>& losses)
	{
		CAPTURE(rule);
		const std::string spec = tau_api::current_spec(i);
		auto told = tau_api::preview(i, rule);
		REQUIRE_MESSAGE(told.has_value(), text_of(told.report()));
		CHECK_UPDATE(told.value().update, expected);
		CHECK_UPDATE(tau_api::last_update(i), expected);
		const auto& lost = told.value().lost;
		REQUIRE(lost.size() == losses.size());
		for (size_t k = 0; k < lost.size(); ++k) {
			CAPTURE(lost[k].statement);
			CAPTURE(lost[k].where);
			CHECK(lost[k].since == losses[k].since);
			CHECK(lost[k].held == losses[k].held);
			CHECK(lost[k].statement.find(losses[k].names)
				!= std::string::npos);
			if (losses[k].where.empty()) {
				CHECK(lost[k].where.empty());
				continue;
			}
			// a condition can read the step before: asked where there
			// is one
			auto same = tau_api::valid("always ([t > 0] -> (((" + lost[k].where
				+ ") && (" + losses[k].where + ")) || (!(" + lost[k].where
				+ ") && !(" + losses[k].where + "))))");
			REQUIRE_MESSAGE(same.has_value(), text_of(same.report()));
			CHECK(same.value());
		}
		CHECK(tau_api::current_spec(i) == spec);
	}

	TEST_CASE("preview tells what an update would break") {
		tau_api::reset_definitions();
		auto built = tau_api::get_interpreter(
			"always (o1[t]:sbf = 0 && o2[t]:sbf = 0).");
		REQUIRE_MESSAGE(built.has_value(), text_of(built.report()));
		auto& i = built.value();
		REQUIRE(tau_api::take_step(i, {}).has_value());
		const std::string by_i1 =
			"always (i1[t]:sbf = 0 -> o1[t]:sbf = 1)";
		check_preview(i, by_i1, applied(0),
			{ { 0, true, "o1[t]", "i1[t]:sbf = 0" } });
		// asked again, nothing has changed
		check_preview(i, by_i1, applied(0),
			{ { 0, true, "o1[t]", "i1[t]:sbf = 0" } });
		check_preview(i, "always o2[t]:sbf = 0", unchanged(0), {});
		check_preview(i, "always (o2[t]:sbf = 0 && o2[t]:sbf = 1)",
			refused(0, update_refusal::unsat), {});
		check_preview(i, "always o7[t]:sbf = 1", applied(0), {});
		// where the value played before was not 0
		check_preview(i, "always o1[t]:sbf = o1[t-1]:sbf", applied(0),
			{ { 0, true, "o1[t]", "o1[t-1]:sbf != 0" } });

		REQUIRE(tau_api::update(i, by_i1).value_or(false));
		// `o1 = 0` has lost the steps with i1 = 0 before, and would lose
		// more; by_i1 agrees with the update
		check_preview(i, "always (i2[t]:sbf = 0 -> o1[t]:sbf = 1)", applied(1),
			{ { 0, false, "o1[t]", "i2[t]:sbf = 0 && i1[t]:sbf != 0" } });
		// `o1 = 0` gets its steps back
		check_preview(i, "always o1[t]:sbf = 0", applied(1),
			{ { 1, true, "i1[t]", "i1[t]:sbf = 0" } });
		check_preview(i, "always (o1[t]:sbf = 0 && o2[t]:sbf = 1)", applied(1),
			{ { 0, true, "o2[t]", "T" }, { 1, true, "i1[t]", "i1[t]:sbf = 0" } });
	}

	TEST_CASE("preview tells which goal an update would end") {
		tau_api::reset_definitions();
		auto built = tau_api::get_interpreter("(always (i1[t]:sbf = 0 -> "
			"o2[t]:sbf = 0)) && (sometimes o1[t+1]:sbf = 1).");
		REQUIRE_MESSAGE(built.has_value(), text_of(built.report()));
		check_preview(built.value(), "always o1[t]:sbf = 0", applied(0),
			{ { 0, true, "F ([t >= 1] && o1[t]:sbf = 1)", "" } });
		// a statement beside the goal is broken at a step
		check_preview(built.value(), "always o2[t]:sbf = 1", applied(0),
			{ { 0, true, "always", "i1[t]:sbf = 0" } });
	}

	TEST_CASE("preview does not list a goal that is met") {
		tau_api::reset_definitions();
		auto built = tau_api::get_interpreter("(always (i1[t]:sbf = 0 -> "
			"o1[t]:sbf = 1)) && (sometimes o1[t]:sbf = 1).");
		REQUIRE_MESSAGE(built.has_value(), text_of(built.report()));
		auto& i = built.value();
		REQUIRE(tau_api::take_step(i, { { "i1", "0" } }).has_value());
		check_preview(i, "always o1[t]:sbf = 0", applied(0),
			{ { 0, true, "always", "i1[t]:sbf = 0" } });
	}

	TEST_CASE("a refused update leaves no stream type behind") {
		auto run = router::make();
		auto r = tau_api::update(run.i,
			"always (o6[t]:sbf = 0 && o6[t]:sbf = 1)");
		REQUIRE(r.has_value());
		CHECK(!r.value());
		auto later = tau_api::get_interpreter(
			"always o6[t]:tau = o6[t]:tau.");
		CHECK_MESSAGE(later.has_value(), text_of(later.report()));
	}
#endif // TAU_PACK_HAS_BA_SBF
}
