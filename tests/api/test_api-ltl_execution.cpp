// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.txt

// IN-RT4: execution of top-level LTL specifications through the PUBLIC
// api::get_interpreter / api::step path -- the one every REPL `run` and
// every embedding takes.  Every other execution test on this branch calls
// make_interpreter/run directly, which is why the IN-R1/IN-R2 layering
// split (normalize() rewriting temporal operators before the LTL pipeline
// saw them) was invisible to the suite.  One case per operator family;
// the assertions are the parts of the behaviour every correct strategy
// must share.

#include "test_init.h"
#include "test_tau_helpers.h"

#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

using tau_api = api<node_t>;

namespace {

// Drive `spec` for `steps` steps through the api, feeding `input_at(step)`
// to every requested input; returns the output values in step order
// (one entry per step, the first output stream's value, "" if none).
std::vector<std::string> drive(const char* spec, size_t steps,
	const std::function<std::string(size_t)>& input_at)
{
	std::vector<std::string> values;
	auto maybe_i = tau_api::get_interpreter(spec);
	REQUIRE_MESSAGE(maybe_i.has_value(), spec);
	auto& i = maybe_i.value();
	for (size_t step = 0; step < steps; ++step) {
		std::map<stream_at, std::string> assigned;
		auto inputs = tau_api::get_inputs_for_step(i);
		REQUIRE_MESSAGE(inputs.has_value(), spec << " step " << step);
		for (auto& input_at_ : inputs.value())
			assigned[input_at_] = input_at(step);
		auto outputs = tau_api::step(i, assigned, /*interactive=*/false);
		REQUIRE_MESSAGE(outputs.has_value(), spec << " step " << step);
		std::string v;
		for (auto& [at, val] : *outputs) { v = val; break; }
		values.push_back(v);
	}
	return values;
}

} // namespace

TEST_SUITE("Tau API - LTL execution through get_interpreter") {

	TEST_CASE("[IN-RT4-G] always: every step satisfies the invariant") {
		auto v = drive("always o1[t] = 1.", 3, [](size_t) { return "T."; });
		REQUIRE(v.size() == 3);
		for (auto& x : v) CHECK(x == "T");
	}

	TEST_CASE("[IN-RT4-G-echo] always with an input: o1 mirrors i1") {
		auto v = drive("always o1[t] = i1[t].", 4,
			[](size_t s) { return s % 2 == 0 ? "T." : "F."; });
		REQUIRE(v.size() == 4);
		CHECK(v == std::vector<std::string>{"T", "F", "T", "F"});
	}

	TEST_CASE("[IN-RT4-F] F: the obligation is discharged within the run"
		* doctest::skip(!ltlsynt_available())) {
		auto v = drive("F (o1[t] = 1).", 3, [](size_t) { return "T."; });
		REQUIRE(v.size() == 3);
		bool seen = false;
		for (auto& x : v) if (x == "T") seen = true;
		CHECK(seen);
	}

	TEST_CASE("[IN-RT4-U] U: zeros until the release, never a stray value"
		* doctest::skip(!ltlsynt_available())) {
		auto v = drive("(o1[t] = 0) until (o1[t] = 1).", 3, [](size_t) { return "T."; });
		REQUIRE(v.size() == 3);
		size_t first_one = v.size();
		for (size_t k = 0; k < v.size(); ++k)
			if (v[k] == "T") { first_one = k; break; }
		CHECK(first_one < v.size());            // the release happens
		for (size_t k = 0; k < first_one; ++k)  // and nothing else before it
			CHECK(v[k] == "F");
	}

	TEST_CASE("[IN-RT4-W] W: the left side holds while the input release never comes"
		* doctest::skip(!ltlsynt_available())) {
		auto v = drive("(o1[t] = 1) weak_until (i1[t] = 1).", 3, [](size_t) { return "F."; });
		REQUIRE(v.size() == 3);
		for (auto& x : v) CHECK(x == "T");
	}

	TEST_CASE("[IN-RT4-R] R: the released side holds up to and including the release"
		* doctest::skip(!ltlsynt_available())) {
		// (o1=1) R (o1=1): o1 is 1 up to and including the release, and the
		// release is o1 = 1 itself, so the first step is 1 and releases.
		auto v = drive("(o1[t] = 1) release (o1[t] = 1).", 3, [](size_t) { return "T."; });
		REQUIRE(v.size() == 3);
		CHECK(v[0] == "T");
	}

	TEST_CASE("[IN-RT4-S] past: always(o2=1) beside a Since obligation executes"
		* doctest::skip(!ltlsynt_available())) {
		auto v = drive("always (o1[t] = 1) && ((o1[t] = 1) since (o1[t] = 1)).", 3,
			[](size_t) { return "T."; });
		REQUIRE(v.size() == 3);
		for (auto& x : v) CHECK(x == "T");
	}

	TEST_CASE("[IN-RT4-CTL] ctl_star A at the root executes as its body") {
		auto v = drive("A (always o1[t] = 1).", 3, [](size_t) { return "T."; });
		REQUIRE(v.size() == 3);
		for (auto& x : v) CHECK(x == "T");
	}

	// IN-R6: an executed E reduction carries a witness output w_0. It is
	// registered as an internal stream and force-routed through the LTL
	// pipeline (its G(w → F χ) shape lies outside the safety pipeline's
	// eventual-variable transform), so the spec executes — and the
	// witness never appears among the user-visible outputs.
	TEST_CASE("[IN-RT4-E] ctl_star E executes; the witness is not printed"
		* doctest::skip(!ltlsynt_available())) {
		auto maybe_i = tau_api::get_interpreter(
			"E (sometimes (o1[t] = 1)).");
		REQUIRE(maybe_i.has_value());
		auto& i = maybe_i.value();
		bool saw_o1 = false;
		for (size_t step = 0; step < 3; ++step) {
			std::map<stream_at, std::string> assigned;
			auto outputs = tau_api::step(i, assigned,
				/*interactive=*/false);
			REQUIRE_MESSAGE(outputs.has_value(), "step " << step);
			for (auto& [at, val] : *outputs) {
				CHECK(at.name.rfind("w_", 0) != 0);
				if (at.name == "o1") saw_o1 = true;
			}
		}
		CHECK(saw_o1);
	}

	// A qlt Since runs through the api as through run: its auxiliary
	// state bits are not among the step outputs.
#ifdef TAU_PACK_HAS_BA_QLT
	TEST_CASE("a qlt Since steps through the api without its state bits"
		* doctest::skip(!ltlsynt_available())) {
		auto maybe_i = tau_api::get_interpreter(
			"! ((o5[t]:qlt = {1/4}:qlt) since (o5[t]:qlt = {3/4}:qlt)).");
		REQUIRE_MESSAGE(maybe_i.has_value(), maybe_i.report());
		auto& i = maybe_i.value();
		for (size_t step = 0; step < 4; ++step) {
			std::map<stream_at, std::string> assigned;
			auto outputs = tau_api::step(i, assigned,
				/*interactive=*/false);
			REQUIRE_MESSAGE(outputs.has_value(),
				"step " << step << ": " << outputs.report());
			REQUIRE(outputs->size() == 1);
			CHECK(outputs->begin()->first.name == "o5");
			CHECK(outputs->begin()->second != "3/4");
		}
	}
#endif // TAU_PACK_HAS_BA_QLT

	// A step solution can carry an auxiliary state bit keyed by its
	// complement and an output named with a leading `_` that has no output
	// stream. write() leaves both unwritten; the step outputs leave them out.
	TEST_CASE("step outputs are the outputs write() writes") {
		struct fixed_provider : step_provider<node_t> {
			result<std::optional<solution<node_t>>> produce(
				const trefs&, const assignment<node_t>&,
				int_t time_point, int_t) override
			{
				using tau = tree<node_t>;
				const size_t sbf = sbf_type_id<node_t>();
				solution<node_t> sol;
				sol[tau::build_out_var_at_n("o1", time_point, sbf)]
					= tau::_1(sbf);
				sol[tau::build_bf_neg(tau::build_out_var_at_n(
					"o__ltl_s0__", time_point, sbf))] = tau::_0(sbf);
				sol[tau::build_out_var_at_n("_g", time_point, sbf)]
					= tau::_1(sbf);
				return result<std::optional<solution<node_t>>>(
					std::optional<solution<node_t>>(std::move(sol)));
			}
		};
		io_context<node_t> ctx;
		auto o1 = std::make_shared<vector_output_stream>();
		ctx.add_output("o1", sbf_type_id<node_t>(), o1);
		auto maybe_i = interpreter<node_t>::make_table_interpreter(
			ctx, std::make_shared<fixed_provider>(), 0);
		REQUIRE(maybe_i.has_value());
		auto& i = maybe_i.value();
		for (size_t step = 0; step < 2; ++step) {
			auto outputs = tau_api::step(i, {}, /*interactive=*/false);
			REQUIRE_MESSAGE(outputs.has_value(),
				"step " << step << ": " << outputs.report());
			REQUIRE(outputs->size() == 1);
			CHECK(outputs->begin()->first == stream_at{ "o1", step });
			CHECK(outputs->begin()->second == "1");
		}
		CHECK(o1->get_values() == strings{ "1", "1" });
	}

	// With a node table of one node the data game cannot hold its codes
	// and decides this spec on formulas: once o7 has met i9, no move reads
	// i9, and the run stops asking for it.
#ifdef TAU_PACK_HAS_BA_BV
	TEST_CASE("a strategy over formulas asks only for the inputs its move reads"
		* doctest::skip(!ltlsynt_available())) {
		struct one_node {
			const size_t saved = data_game_test_max_nodes;
			one_node() {
				option_change_guard<node_t> guard;
				data_game_test_max_nodes = 1;
			}
			~one_node() {
				option_change_guard<node_t> guard;
				data_game_test_max_nodes = saved;
			}
		} table;
		auto maybe_i = tau_api::get_interpreter(
			"(sometimes o7[t]:bv[1] = i9[t]:bv[1]) "
			"&& (sometimes (o8[t]:bv[1] = i8[t-1]:bv[1])) "
			"&& (sometimes ((i7[t-1]:bv[1] = i7[t]:bv[1] "
			"|| i7[t-1]:bv[1] = 1))).");
		REQUIRE(maybe_i.has_value());
		auto& i = maybe_i.value();
		bool asked_i9 = false, dropped_i9 = false;
		for (size_t step = 0; step < 6; ++step) {
			auto inputs = tau_api::get_inputs_for_step(i);
			REQUIRE(inputs.has_value());
			std::map<stream_at, std::string> assigned;
			bool i9 = false;
			for (auto& in : inputs.value()) {
				i9 = i9 || in.name == "i9";
				assigned[in] = step % 2 ? "0" : "1";
			}
			CHECK(std::ranges::any_of(inputs.value(),
				[](const auto& in) { return in.name == "i7"; }));
			CHECK(std::ranges::any_of(inputs.value(),
				[](const auto& in) { return in.name == "i8"; }));
			asked_i9 = asked_i9 || i9;
			dropped_i9 = dropped_i9 || (asked_i9 && !i9);
			auto outputs = tau_api::step(i, assigned, /*interactive=*/false);
			REQUIRE_MESSAGE(outputs.has_value(), "step " << step);
		}
		CHECK(asked_i9);
		CHECK(dropped_i9);
	}
#endif // TAU_PACK_HAS_BA_BV
}

namespace {

// An input stream whose read fails, as opposed to one that ends with "".
struct failing_input_stream : serialized_constant_input_stream {
	std::shared_ptr<serialized_constant_input_stream> rebuild() override {
		return std::make_shared<failing_input_stream>();
	}
	std::optional<std::string> get() override { return std::nullopt; }
};

// Whether @p rep holds a warning.
bool has_warning(const report& rep) {
	return std::ranges::any_of(rep.nodes(), [](const auto& n) {
		return idni::diagnostics::is_warning(n.tag);
	});
}

// Whether @p rep holds a warning whose message holds @p text.
bool has_warning_with(const report& rep, std::string_view text) {
	return std::ranges::any_of(rep.nodes(), [&](const auto& n) {
		return idni::diagnostics::is_warning(n.tag)
			&& rep.str(n.key).find(text) != std::string::npos;
	});
}

// Takes what is written to std::cerr, where the log writes its warnings,
// while it lives.
struct cerr_capture {
	std::ostringstream text;
	std::streambuf* saved = std::cerr.rdbuf(text.rdbuf());
	~cerr_capture() { std::cerr.rdbuf(saved); }
};

// Restores the color and highlighting switches of the text the engine
// prints.
struct colors_guard {
	const bool colors = idni::TC.enabled;
	const bool highlighting = pretty_printer_highlighting;
	~colors_guard() {
		tau_api::set_colors(colors);
		tau_api::set_highlighting(highlighting);
	}
};

} // namespace

// The calls of the api on a running interpreter. Each case names streams no
// other case of this suite names: a stream keeps its type for the process.
#ifdef TAU_PACK_HAS_BA_SBF
TEST_SUITE("Tau API - interpreter calls") {

	TEST_CASE("run steps until the input ends") {
		interpreter_options opts;
		opts.input_remaps["i61"] = std::make_shared<vector_input_stream>(
			std::vector<std::string>{ "1", "0" });
		auto o61 = std::make_shared<vector_output_stream>();
		opts.output_remaps["o61"] = o61;
		auto i = tau_api::get_interpreter("G(o61[t]:sbf = i61[t]:sbf).", opts);
		REQUIRE(i.has_value());
		auto r = tau_api::run(i.value(), /*quit_on_idle=*/true);
		REQUIRE_MESSAGE(r.has_value(), r.report());
		CHECK(r.value());
		CHECK(o61->get_values() == std::vector<std::string>{ "1", "0" });
	}

	// A run keeps no report per step: what it returns is as large after
	// many steps as after a few, and each step's report goes to the
	// caller's callback once the step is done.
	TEST_CASE("run keeps no report per step") {
		auto run_steps = [](const std::string& in, const std::string& out,
			size_t n)
		{
			interpreter_options opts;
			opts.input_remaps[in] = std::make_shared<vector_input_stream>(
				std::vector<std::string>(n, "1"));
			opts.output_remaps[out] = std::make_shared<vector_output_stream>();
			auto i = tau_api::get_interpreter(
				out + "[t]:sbf = " + in + "[t]:sbf.", opts);
			REQUIRE(i.has_value());
			auto bare = tau_api::run(i.value(), /*quit_on_idle=*/true);
			REQUIRE_MESSAGE(bare.has_value(), bare.report());
			return bare.report().nodes().size();
		};
		const size_t few = run_steps("i91", "o91", 4);
		const size_t many = run_steps("i92", "o92", 64);
		CHECK(many == few);

		interpreter_options opts;
		opts.input_remaps["i93"] = std::make_shared<vector_input_stream>(
			std::vector<std::string>{ "1", "0", "1" });
		opts.output_remaps["o93"] = std::make_shared<vector_output_stream>();
		auto i = tau_api::get_interpreter("G(o93[t]:sbf = i93[t]:sbf).", opts);
		REQUIRE(i.has_value());
		size_t handed = 0;
		auto r = tau_api::run(i.value(), /*quit_on_idle=*/true,
			[&handed](report&&) { ++handed; });
		REQUIRE_MESSAGE(r.has_value(), r.report());
		CHECK(handed == 3);
	}

	TEST_CASE("run reports a step that fails") {
		interpreter_options opts;
		opts.input_remaps["i62"] = std::make_shared<failing_input_stream>();
		opts.output_remaps["o62"] = std::make_shared<vector_output_stream>();
		auto i = tau_api::get_interpreter("G(o62[t]:sbf = i62[t]:sbf).", opts);
		REQUIRE(i.has_value());
		auto r = tau_api::run(i.value(), /*quit_on_idle=*/true);
		CHECK_FALSE(r.has_value());
		CHECK(r.report().has_error());
	}

	// A step that reads no input does not go on by itself: step() stops
	// there with an error, and step_noninteractive() hands its outputs back.
	TEST_CASE("step_noninteractive returns what a step that pauses wrote") {
		auto paused = tau_api::get_interpreter("G(o63[t]:sbf = 1).");
		REQUIRE(paused.has_value());
		auto stepped = tau_api::step(paused.value());
		CHECK_FALSE(stepped.has_value());
		CHECK(report_has_code(stepped.report(), code::invalid_state));
		auto running = tau_api::get_interpreter("G(o63[t]:sbf = 1).");
		REQUIRE(running.has_value());
		auto outputs = tau_api::step_noninteractive(running.value());
		REQUIRE_MESSAGE(outputs.has_value(), outputs.report());
		REQUIRE(outputs->size() == 1);
		CHECK(outputs->begin()->first == stream_at{ "o63", 0 });
		CHECK(outputs->begin()->second == "1");
	}

	TEST_CASE("step_noninteractive reports a step that fails") {
		interpreter_options opts;
		opts.input_remaps["i64"] = std::make_shared<failing_input_stream>();
		opts.output_remaps["o64"] = std::make_shared<vector_output_stream>();
		auto i = tau_api::get_interpreter("G(o64[t]:sbf = i64[t]:sbf).", opts);
		REQUIRE(i.has_value());
		auto r = tau_api::step_noninteractive(i.value());
		CHECK_FALSE(r.has_value());
		CHECK(r.report().has_error());
	}

	// A call that fails building its interpreter leaves the remaps of the
	// global io_context as they were; one that succeeds writes its own.
	TEST_CASE("get_interpreter writes its remaps only when it succeeds") {
		const auto& ctx = *definitions<node_t>::instance().get_io_context();
		interpreter_options opts;
		opts.output_remaps["o73"] = std::make_shared<vector_output_stream>();
		auto unsat = tau_api::get_interpreter(
			"o73[t]:sbf = 0 && o73[t]:sbf = 1.", opts);
		REQUIRE_FALSE(unsat.has_value());
		CHECK_FALSE(ctx.output_remaps.contains("o73"));
		auto sat = tau_api::get_interpreter("G(o73[t]:sbf = 1).", opts);
		REQUIRE_MESSAGE(sat.has_value(), sat.report());
		CHECK(ctx.output_remaps.contains("o73"));
	}

	TEST_CASE("can_extend answers without changing the interpreter") {
		auto i = tau_api::get_interpreter("G(o65[t]:sbf = i65[t]:sbf).");
		REQUIRE(i.has_value());
		const std::string spec = tau_api::current_spec(i.value());
		const size_t revision = tau_api::spec_revision(i.value());
		auto r = tau_api::can_extend(i.value(),
			"o65[t]:sbf = i65[t]:sbf | i65[t-1]:sbf");
		REQUIRE_MESSAGE(r.has_value(), r.report());
		CHECK(tau_api::current_spec(i.value()) == spec);
		CHECK(tau_api::spec_revision(i.value()) == revision);
		auto garbage = tau_api::can_extend(i.value(), ")(");
		CHECK_FALSE(garbage.has_value());
		CHECK(garbage.report().has_error());
	}

	// A revision that gives the running specification up for the update
	// clause says so in the report of the call that asked for it, and
	// nowhere else: can_extend replaces nothing, and its caller decides
	// what to print.
	TEST_CASE("can_extend reports a revision that drops the spec and logs "
		"nothing")
	{
		auto i = tau_api::get_interpreter("always o74[t]:sbf = 0.");
		REQUIRE_MESSAGE(i.has_value(), i.report());
		std::string logged;
		auto r = [&] {
			cerr_capture err;
			auto asked = tau_api::can_extend(i.value(),
				"F (o74[t]:sbf = 1)");
			logged = err.text.str();
			return asked;
		}();
		REQUIRE_MESSAGE(r.has_value(), r.report());
		CHECK(logged.find("accumulated specification") == std::string::npos);
		CHECK(has_warning_with(r.report(), "the update clause replaces the "
			"accumulated specification"));
	}

	TEST_CASE("update commits the revision it accepts, and only that") {
		auto i = tau_api::get_interpreter("G(o66[t]:sbf = i66[t]:sbf).");
		REQUIRE(i.has_value());
		const size_t revision = tau_api::spec_revision(i.value());
		const std::string before = tau_api::current_spec(i.value());
		auto accepted = tau_api::update(i.value(),
			"o66[t]:sbf = i66[t]:sbf | i66[t-1]:sbf");
		REQUIRE_MESSAGE(accepted.has_value(), accepted.report());
		CHECK(accepted.value());
		CHECK(tau_api::spec_revision(i.value()) == revision + 1);
		const std::string after = tau_api::current_spec(i.value());
		CHECK(after != before);
		// an unsatisfiable revision is refused with its reason, and the
		// spec stays as it was
		auto refused = tau_api::update(i.value(),
			"o66[t]:sbf = i66[t]:sbf && o66[t]:sbf != i66[t]:sbf");
		REQUIRE_MESSAGE(refused.has_value(), refused.report());
		CHECK_FALSE(refused.value());
		CHECK(has_warning(refused.report()));
		CHECK(tau_api::spec_revision(i.value()) == revision + 1);
		CHECK(tau_api::current_spec(i.value()) == after);
		auto garbage = tau_api::update(i.value(), "this is not a formula ((");
		CHECK_FALSE(garbage.has_value());
		CHECK(garbage.report().has_error());
	}

	TEST_CASE("admissible_outputs holds at most as many outputs as asked") {
		auto i = tau_api::get_interpreter("G(o67[t]:sbf = i67[t]:sbf).");
		REQUIRE(i.has_value());
		auto four = tau_api::admissible_outputs(i.value(), 4);
		REQUIRE_MESSAGE(four.has_value(), four.report());
		CHECK_FALSE(four->empty());
		CHECK(four->size() <= 4);
		auto one = tau_api::admissible_outputs(i.value(), 1);
		REQUIRE_MESSAGE(one.has_value(), one.report());
		CHECK(one->size() <= 1);
	}

	TEST_CASE("approval_hash is the hash last committed, empty before") {
		auto i = tau_api::get_interpreter("G(o68[t]:sbf = i68[t]:sbf).");
		REQUIRE(i.has_value());
		CHECK(tau_api::approval_hash(i.value()).empty());
		i.value().commit_realiser("approved");
		CHECK(tau_api::approval_hash(i.value()) == "approved");
	}

	TEST_CASE("set_colors colors the highlighted text of the engine") {
		colors_guard restore;
		auto i = tau_api::get_interpreter(
			"o69[t]:sbf = 0 && o70[t]:sbf = 1.");
		REQUIRE(i.has_value());
		tau_api::set_highlighting(true);
		tau_api::set_colors(true);
		CHECK(tau_api::current_spec(i.value()).find("\x1b[")
			!= std::string::npos);
		tau_api::set_colors(false);
		CHECK(tau_api::current_spec(i.value()).find("\x1b[")
			== std::string::npos);
	}

	TEST_CASE("realizability_target merges the always statements") {
		auto fm = tau_api::get_formula(
			"(always o71[t]:sbf = 0) && (always o72[t]:sbf = 1)");
		REQUIRE(fm.has_value());
		auto target = tau_api::realizability_target(fm.value());
		REQUIRE_MESSAGE(target.has_value(), target.report());
		CHECK(tau::get(target.value()).select_all(
			is<node_t, tau::wff_always>).size() == 1);
		auto of_spec = tau_api::realizable(fm.value());
		auto of_target = tau_api::realizable(target.value());
		REQUIRE_MESSAGE(of_spec.has_value(), of_spec.report());
		REQUIRE_MESSAGE(of_target.has_value(), of_target.report());
		CHECK(of_spec.value() == of_target.value());
		CHECK_FALSE(tau_api::realizability_target(nullptr).has_value());
	}

	// Past max-constant-size the solver gives up on a value, so the
	// enumeration is not exhausted: the answer is the budget message, not a
	// list that reads as complete.
	TEST_CASE("admissible_outputs past max-constant-size is the budget error") {
		auto i = tau_api::get_interpreter(
			"o84[t]:sbf != 0 && o84[t]:sbf != 1.");
		REQUIRE(i.has_value());
		const size_t saved = tau_api::get_max_constant_size();
		tau_api::set_max_constant_size(0);
		auto unbounded = tau_api::admissible_outputs(i.value(), 4);
		tau_api::set_max_constant_size(1);
		auto past = tau_api::admissible_outputs(i.value(), 4);
		tau_api::set_max_constant_size(saved);
		REQUIRE_MESSAGE(unbounded.has_value(), unbounded.report());
		CHECK(unbounded->size() == 4);
		const std::string text = report_text_of(past);
		INFO(text);
		CHECK_FALSE(past.has_value());
		CHECK(text.find("passed the constant size budget")
			!= std::string::npos);
	}
}
#endif // TAU_PACK_HAS_BA_SBF

#ifdef TAU_PACK_HAS_BA_BV
TEST_SUITE("Tau API - aiger") {

	TEST_CASE("aiger gives the circuit of a bv[1] spec"
		* doctest::skip(!ltlsynt_available()))
	{
		auto circuit = tau_api::aiger("G(o81[t]:bv[1] = i81[t-1]:bv[1]).");
		REQUIRE_MESSAGE(circuit.has_value(), circuit.report());
		CHECK(circuit.value().starts_with("aag "));
	}

	TEST_CASE("aiger refuses a spec outside bv[1] and an unrealizable one"
		* doctest::skip(!ltlsynt_available()))
	{
		auto sbf = tau_api::aiger("G(o82[t]:sbf = i82[t]:sbf).");
		CHECK_FALSE(sbf.has_value());
		CHECK(sbf.report().has_error());
		auto contradiction = tau_api::aiger(
			"G(o83[t]:bv[1] = 1 && o83[t]:bv[1] = 0).");
		CHECK_FALSE(contradiction.has_value());
		CHECK(contradiction.report().has_error());
	}
}
#endif // TAU_PACK_HAS_BA_BV
