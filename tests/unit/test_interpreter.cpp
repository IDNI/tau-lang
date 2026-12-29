// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// AP-22: this file used to be a single empty TEST_CASE with 0 assertions.
// Coverage below focuses on the tref-based api<node>::get_interpreter()/
// step() overloads and on interpreter<node>'s public state, at the unit
// level. The string-based get_interpreter()/step()/get_inputs_for_step()
// path (with and without remapped streams) is already covered end-to-end
// by tests/api/test_api-string_api.cpp and by the full multi-time-step
// executions in tests/integration/test_integration-interpreter.cpp, so it
// is intentionally not duplicated here.

#include "test_init.h"
#include "test_tau_helpers.h"
// for the AP2-1 gc-pinning regression at the end of this file
#include "repl_evaluator.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <sstream>

using tau_api = api<node_t>;

TEST_SUITE("interpreter") {

	TEST_CASE("get_interpreter(tref) builds a working interpreter and "
		  "time_point starts at 0")
	{
		auto fm_r = tau_api::get_formula("always (o[t]:tau = i[t]:tau)");
		REQUIRE(fm_r.has_value());
		tref fm = fm_r.value();
		auto maybe_i = tau_api::get_interpreter(fm);
		REQUIRE(maybe_i.has_value());
		auto& i = maybe_i.value();
		CHECK(i.time_point == 0);

		auto maybe_inputs = tau_api::get_inputs_for_step(i);
		REQUIRE(maybe_inputs.has_value());
		auto& inputs = maybe_inputs.value();
		REQUIRE(inputs.size() == 1);
		CHECK(inputs[0].name == "i");
		auto maybe_outputs = tau_api::step(i, {
			{ inputs[0], "T" }
		});
		REQUIRE(maybe_outputs.has_value());
		auto outputs = maybe_outputs.value();
		// the output is reported at its own time point, the step's
		REQUIRE(outputs.contains({ "o", 0 }));
		CHECK(outputs.at({ "o", 0 }) == "T");
		// after a successful step the interpreter has moved on to the
		// next time point
		CHECK(i.time_point == 1);
	}

	// The step counter is an int_t. A step at the last time point Tau
	// represents is refused with the limit, before the counter would wrap
	// around to a negative time point and the run go on from there.
	TEST_CASE("a step at the last time point is refused") {
		auto fm_r = tau_api::get_formula("always (o[t]:tau = i[t]:tau)");
		REQUIRE(fm_r.has_value());
		auto maybe_i = tau_api::get_interpreter(fm_r.value());
		REQUIRE(maybe_i.has_value());
		auto& i = maybe_i.value();
		i.time_point = std::numeric_limits<int_t>::max();
		auto stepped = i.step(assignment<node_t>{});
		REQUIRE(!stepped.has_value());
		CHECK(report_has_code(stepped.report(),
			code::unsupported_operation));
		CHECK(i.time_point == std::numeric_limits<int_t>::max());
	}

	TEST_CASE("get_interpreter(tref) rejects a formula with a genuinely "
		  "free variable")
	{
		// `x` is neither an input/output stream nor bound by any
		// quantifier, so the resulting normalized formula still has a
		// free variable and get_interpreter must refuse to build an
		// interpreter for it.
		auto fm_r = tau_api::get_formula(
			"always (o[t]:tau = i[t]:tau && x = 0)");
		REQUIRE(fm_r.has_value());
		tref fm = fm_r.value();
		auto maybe_i = tau_api::get_interpreter(fm);
		CHECK(!maybe_i.has_value());
	}

	// The public run() builds its interpreter itself; it refuses a free
	// variable as get_interpreter does.
	TEST_CASE("run(tref) refuses a free variable") {
		io_context<node_t> ctx;
		ctx.add_output("o1", tau_type_id<node_t>(),
			std::make_shared<vector_output_stream>());
		auto nso = get_nso_rr<node_t>(ctx,
			tree<node_t>::get("always o1[t] = x.").value_or(nullptr));
		REQUIRE(nso.has_value());
		tref fm = nso.value().main->get();
		REQUIRE(fm != nullptr);
		auto ran = run<node_t>(fm, ctx, 1);
		CHECK(!ran.has_value());
		std::ostringstream os;
		ran.print(os);
		CHECK(os.str().find("x is a free variable") != std::string::npos);
	}

	// The REPL's run refuses a stream position before step 0 (an update
	// reads o[-1] as the step before the revision, a specification has
	// none); the public run() refuses it the same way instead of playing a
	// constraint that holds of nothing.
	TEST_CASE("run(tref) refuses a stream position before step 0") {
		io_context<node_t> ctx;
		auto o = std::make_shared<vector_output_stream>();
		ctx.add_output("o1", tau_type_id<node_t>(), o);
		tau::get_options opts;
		opts.parse.start = tau::wff;
		tref fm = tau::get("G(o1[t]:tau = {T.}:tau "
			"&& o1[-1]:tau = {T.}:tau)", opts).value_or(nullptr);
		REQUIRE(fm != nullptr);
		auto ran = run<node_t>(fm, ctx, 2);
		CHECK(!ran.has_value());
		std::ostringstream os;
		ran.print(os);
		CHECK(os.str().find("is before step 0") != std::string::npos);
		CHECK(o->get_values().empty());
	}

	// The control: the same specification without that position runs.
	TEST_CASE("run(tref) still runs a specification with no position "
		"before step 0")
	{
		io_context<node_t> ctx;
		auto o = std::make_shared<vector_output_stream>();
		ctx.add_output("o1", tau_type_id<node_t>(), o);
		tau::get_options opts;
		opts.parse.start = tau::wff;
		tref fm = tau::get("G(o1[t]:tau = {T.}:tau)", opts)
			.value_or(nullptr);
		REQUIRE(fm != nullptr);
		auto ran = run<node_t>(fm, ctx, 2);
		REQUIRE(ran.has_value());
		auto vals = o->get_values();
		REQUIRE(vals.size() == 2);
		for (auto& v : vals) CHECK(matches_to_any_of(v, strings{ "T" }));
	}

	TEST_CASE("a formula added to a specification starts at the first step") {
		auto fm = tau_api::get_formula("always (o1[t]:tau = 1 && "
			"([t > 0] -> o2[t]:tau = o1[t-1]:tau))");
		REQUIRE(fm.has_value());
		tau_spec<node_t> spec;
		REQUIRE(spec.add(fm.value()));
		auto i = tau_api::get_interpreter(spec);
		REQUIRE(i.has_value());
		auto row = tau_api::step_noninteractive(i.value());
		REQUIRE(row.has_value());
		REQUIRE(row->contains({ "o1", 0 }));
		CHECK(row->at({ "o1", 0 }) == "T");
	}

	TEST_CASE("a parsed specification uses every rule to cover a missing read") {
		auto i = tau_api::get_interpreter("(G o1[t]:tau = 1) && "
			"(G (o1[t-1]:tau = 1 -> o1[t]:tau = 1)).");
		REQUIRE(i.has_value());
		auto row = tau_api::step_noninteractive(i.value());
		REQUIRE(row.has_value());
		REQUIRE(row->contains({ "o1", 0 }));
		CHECK(row->at({ "o1", 0 }) == "T");
	}

	TEST_CASE("a rule introduced by an update covers its own missing read") {
		auto i = tau_api::get_interpreter("always o9[t]:tau = 0.");
		REQUIRE(i.has_value());
		auto update = tau_api::get_formula("(G o1[t]:tau = 1) && "
			"(G (o1[t-1]:tau = 1 -> o1[t]:tau = 1))");
		REQUIRE(update.has_value());
		auto accepted = i->update(update.value());
		REQUIRE(accepted.has_value());
		REQUIRE(accepted.value());
		auto row = tau_api::step_noninteractive(i.value());
		REQUIRE(row.has_value());
		REQUIRE(row->contains({ "o1", 0 }));
		CHECK(row->at({ "o1", 0 }) == "T");
	}

	TEST_CASE("a read that changes the formula prevents the first write") {
		io_context<node_t> ctx;
		auto out = std::make_shared<vector_output_stream>();
		ctx.add_output("o1", tau_type_id<node_t>(), out);
		auto fm = tau_api::get_formula("G (o1[t-1]:tau = 1 -> o1[t]:tau = 1)");
		REQUIRE(fm.has_value());
		auto ran = run<node_t>(fm.value(), ctx, 1);
		REQUIRE_FALSE(ran.has_value());
		std::ostringstream text;
		ran.print(text);
		CHECK(text.str().find("read before step 0") != std::string::npos);
		CHECK(out->get_values().empty());
	}

	TEST_CASE("get_interpreter(tref) rejects an unsatisfiable formula") {
		auto fm_r = tau_api::get_formula(
			"always (o[t]:tau = i[t]:tau && o[t]:tau != i[t]:tau)");
		REQUIRE(fm_r.has_value());
		tref fm = fm_r.value();
		auto maybe_i = tau_api::get_interpreter(fm);
		CHECK(!maybe_i.has_value());
	}

	TEST_CASE("get_inputs_for_step reports every input stream referenced "
		  "by the specification")
	{
		// bf-level `&` (not wff-level `&&`) combines the two tau-typed
		// input streams into a single bf value the equality can compare
		// against.
		auto fm_r = tau_api::get_formula(
			"always (o[t]:tau = i1[t]:tau & i2[t]:tau)");
		REQUIRE(fm_r.has_value());
		tref fm = fm_r.value();
		auto maybe_i = tau_api::get_interpreter(fm);
		REQUIRE(maybe_i.has_value());
		auto& i = maybe_i.value();

		auto maybe_inputs = tau_api::get_inputs_for_step(i);
		REQUIRE(maybe_inputs.has_value());
		auto& inputs = maybe_inputs.value();
		std::vector<std::string> names;
		for (auto& in : inputs) names.push_back(in.name);
		std::sort(names.begin(), names.end());
		CHECK(names == std::vector<std::string>({ "i1", "i2" }));

		auto maybe_outputs = tau_api::step(i, {
			{ { "i1", 0 }, "T" },
			{ { "i2", 0 }, "T" }
		});
		REQUIRE(maybe_outputs.has_value());
		CHECK(maybe_outputs.value().at({ "o", 0 }) == "T");
	}

	TEST_CASE("a bare-reparsed output var (no ctx-aware resolve_io_vars "
		  "pass) still registers and writes correctly")
	{
		io_context<node_t> ctx;
		auto o = std::make_shared<vector_output_stream>();
		ctx.add_output("o", tau_type_id<node_t>(), o);

		tau::get_options opts;
		opts.parse.start = tau::wff;
		tref fm = tau::get("G(o[t]:tau = {T.}:tau)", opts).value_or(nullptr);
		REQUIRE(fm != nullptr);

		auto ran = run<node_t>(fm, ctx, 3);
		REQUIRE(ran.has_value());
		auto vals = o->get_values();
		REQUIRE(vals.size() == 3);
		for (auto& v : vals) CHECK(matches_to_any_of(v, strings{ "T" }));
	}

	TEST_CASE("a strategy with memory emits a valid initial output at "
		  "step 0 in every pack with a Boolean carrier"
		* doctest::skip(!ltlsynt_available()))
	{
		// o[0] = 1 pins the first output and F(o[t] = 0) obliges a later
		// change, so the strategy needs memory and step 0 must emit
		// something other than the default zero; the carrier is whatever
		// this pack resolves it to. The data game decides the spec, so
		// the run plays its strategy.
		const size_t cid = get_ba_type_id<node_t>(
			pack_bool_carrier_type<node_t>());
		const std::string ct = get_ba_type_name<node_t>(cid).value();
		io_context<node_t> ctx;
		auto o = std::make_shared<vector_output_stream>();
		ctx.add_output("o", cid, o);

		tau::get_options opts;
		opts.parse.start = tau::wff;
		tref fm = tau::get("G(o[0]" + ct + " = {1}" + ct
			+ ") && F(o[t]" + ct + " = {0}" + ct + ")", opts).value_or(nullptr);
		REQUIRE(fm != nullptr);

		auto ran = run<node_t>(fm, ctx, 3);
		REQUIRE(ran.has_value());
		auto vals = o->get_values();
		REQUIRE(vals.size() == 3);
		// the pinned first output, not the default zero, and the
		// eventual obligation met inside the run
		CHECK(vals[0] == "1");
		CHECK(std::find(vals.begin(), vals.end(), "0") != vals.end());
	}

	TEST_CASE("an input-free lookback recurrence runs without a read set") {
		// no input stream, so step() skips the lookback read-set scan;
		// o[t] = o[t-1] ^ o[t-2] from 1, 1 repeats 1, 1, 0
		const size_t cid = get_ba_type_id<node_t>(
			pack_bool_carrier_type<node_t>());
		const std::string ct = get_ba_type_name<node_t>(cid).value();
		io_context<node_t> ctx;
		auto o = std::make_shared<vector_output_stream>();
		ctx.add_output("o", cid, o);

		tau::get_options opts;
		opts.parse.start = tau::wff;
		auto at = [&](const std::string& t) { return "o[" + t + "]" + ct; };
		tref fm = tau::get(at("0") + " = {1}" + ct + " && " + at("1")
			+ " = {1}" + ct + " && always ([t > 1] -> " + at("t") + " = " + at("t-1")
			+ " ^ " + at("t-2") + ")", opts).value_or(nullptr);
		REQUIRE(fm != nullptr);

		auto ran = run<node_t>(fm, ctx, 6);
		REQUIRE(ran.has_value());
		CHECK(o->get_values() == strings{ "1", "1", "0", "1", "1", "0" });
	}

#ifdef TAU_PACK_HAS_BA_SBF
	TEST_CASE("a specification over sbf keeps its hidden streams in sbf, "
		"whatever the pack's carrier") {
		// A verdict reads a time constraint through a flag stream _f<k>, which
		// takes the carrier the spec's own types name (bool_carrier_scope), sbf
		// here, so a pack whose carrier is bv[1] builds no bitvector term for it.
		const size_t sbf = sbf_type_id<node_t>();
		io_context<node_t> ctx;
		auto o = std::make_shared<vector_output_stream>();
		ctx.add_output("o1", sbf, o);
		tau::get_options opts;
		opts.parse.start = tau::wff;
		tref fm = tau::get("o1[0]:sbf = 0 && always ([t > 0] -> "
			"o1[t]:sbf = o1[t-1]:sbf')", opts).value_or(nullptr);
		REQUIRE(fm != nullptr);
		auto ran = run<node_t>(fm, ctx, 3);
		REQUIRE(ran.has_value());
		CHECK(o->get_values() == strings{ "0", "1", "0" });
		// every stream the run wrote is sbf
		CHECK_FALSE(ran.value().memory.empty());
		for (const auto& [var, val] : ran.value().memory)
			CHECK(find_ba_type<node_t>(var) == sbf);
	}
#endif
}

// Coverage-driven additions (2026-08-01). interpreter.tmpl.h measured 79.6%
// line coverage. A large share of the gap is its I/O failure handling in
// read()/write(): what happens when an input stream errors outright, yields a
// value that is not a parseable BA constant, or an output stream refuses a
// write. No test supplied a misbehaving stream, so none of those branches ran.
//
// interpreter_options::input_remaps / output_remaps make these reachable from
// the public API with purpose-built streams, which is what the suite below
// does. Note the distinction the interpreter draws between the two ways an
// input stream can decline to produce a value: an EMPTY STRING means "no more
// inputs" and ends the run gracefully, whereas NULLOPT is a read error.
namespace {

// get() fails outright, as opposed to signalling end-of-input with "".
struct failing_input_stream : serialized_constant_input_stream {
	std::shared_ptr<serialized_constant_input_stream> rebuild() override {
		return std::make_shared<failing_input_stream>();
	}
	std::optional<std::string> get() override { return std::nullopt; }
};

// get() yields a value that is not a parseable BA constant.
struct garbage_input_stream : serialized_constant_input_stream {
	std::shared_ptr<serialized_constant_input_stream> rebuild() override {
		return std::make_shared<garbage_input_stream>();
	}
	std::optional<std::string> get() override {
		return std::string{ "! ) ( not a constant" };
	}
};

// put() reports failure for every write.
struct failing_output_stream : serialized_constant_output_stream {
	std::shared_ptr<serialized_constant_output_stream> rebuild() override {
		return std::make_shared<failing_output_stream>();
	}
	bool put(const std::string&) override { return false; }
};

} // namespace

TEST_SUITE("interpreter: misbehaving streams") {

	TEST_CASE("an input stream that errors makes the step fail") {
		interpreter_options opts;
		opts.input_remaps["i"] = std::make_shared<failing_input_stream>();
		opts.output_remaps["o"] = std::make_shared<vector_output_stream>();
		auto maybe_i = tau_api::get_interpreter("G(o[t] = i[t]).", opts);
		REQUIRE(maybe_i.has_value());
		CHECK(!tau_api::step(maybe_i.value()).has_value());
	}

	TEST_CASE("an unparseable input value makes the step fail") {
		interpreter_options opts;
		opts.input_remaps["i"] = std::make_shared<garbage_input_stream>();
		opts.output_remaps["o"] = std::make_shared<vector_output_stream>();
		auto maybe_i = tau_api::get_interpreter("G(o[t] = i[t]).", opts);
		REQUIRE(maybe_i.has_value());
		CHECK(!tau_api::step(maybe_i.value()).has_value());
	}

	// A tau formula with a free variable is no stream value.
	TEST_CASE("an open formula as an input value fails the step with a reason") {
		interpreter_options opts;
		opts.input_remaps["i"] = std::make_shared<vector_input_stream>(
			std::vector<std::string>{ "x = 0.", "T." });
		opts.output_remaps["o"] = std::make_shared<vector_output_stream>();
		auto maybe_i = tau_api::get_interpreter("G(o[t] = i[t]).", opts);
		REQUIRE(maybe_i.has_value());
		auto stepped = tau_api::step(maybe_i.value());
		CHECK(!stepped.has_value());
		CHECK(stepped.report().has_error());
		std::ostringstream oss;
		stepped.print(oss);
		CHECK(oss.str().find("must be closed") != std::string::npos);
	}

	// A step stops at the first input with no value yet, and is entered
	// again once it has one: an input that had a value keeps it, and its
	// next value is for the next step. The run gives what it gives when
	// i2 had its values from the start.
	TEST_CASE("a step entered again keeps the values its inputs had") {
		auto run_with = [](bool i2_late) {
			interpreter_options opts;
			auto i2 = std::make_shared<vector_input_stream>();
			auto o1 = std::make_shared<vector_output_stream>();
			opts.input_remaps["i1"] = std::make_shared<vector_input_stream>(
				std::vector<std::string>{ "T", "F" });
			opts.input_remaps["i2"] = i2;
			opts.output_remaps["o1"] = o1;
			auto maybe_i = tau_api::get_interpreter(
				"always (o1[t] = i1[t] & i2[t]).", opts);
			REQUIRE(maybe_i.has_value());
			if (i2_late) {
				CHECK(!tau_api::step(maybe_i.value()).has_value());
				CHECK(maybe_i.value().time_point == 0);
			}
			i2->put("T");
			i2->put("T");
			for (int k = 0; k < 2; ++k)
				CHECK(tau_api::step(maybe_i.value()).has_value());
			return o1->get_values();
		};
		const strings at_once = run_with(false);
		REQUIRE(at_once.size() == 2);
		CHECK(at_once[0] != at_once[1]);
		CHECK(run_with(true) == at_once);
	}

	// A value the step refuses (one that does not parse) is not read again
	// when the step is entered again: the next value is, as a correction.
	TEST_CASE("a refused input value gives way to the next one") {
		interpreter_options opts;
		auto o1 = std::make_shared<vector_output_stream>();
		opts.input_remaps["i1"] = std::make_shared<vector_input_stream>(
			std::vector<std::string>{ "((", "T" });
		opts.output_remaps["o1"] = o1;
		auto maybe_i = tau_api::get_interpreter("G(o1[t] = i1[t]).", opts);
		REQUIRE(maybe_i.has_value());
		CHECK(!tau_api::step(maybe_i.value()).has_value());
		CHECK(maybe_i.value().time_point == 0);
		CHECK(tau_api::step(maybe_i.value()).has_value());
		CHECK(o1->get_values().size() == 1);
	}

	TEST_CASE("an output stream that refuses the write makes the step fail") {
		interpreter_options opts;
		opts.input_remaps["i"] = std::make_shared<vector_input_stream>(
			std::vector<std::string>{ "T", "F" });
		opts.output_remaps["o"] = std::make_shared<failing_output_stream>();
		auto maybe_i = tau_api::get_interpreter("G(o[t] = i[t]).", opts);
		REQUIRE(maybe_i.has_value());
		CHECK(!tau_api::step(maybe_i.value()).has_value());
	}

	// A refused write must route to the step-error path, not the input wait:
	// continue_running separates the two from the report alone, so the write
	// failure has to carry its own message and no input-wait flag.
	TEST_CASE("a refused output write is a genuine step error, not an input "
		  "wait")
	{
		interpreter_options opts;
		opts.input_remaps["i"] = std::make_shared<vector_input_stream>(
			std::vector<std::string>{ "T", "F" });
		opts.output_remaps["o"] = std::make_shared<failing_output_stream>();
		auto maybe_i = tau_api::get_interpreter("G(o[t] = i[t]).", opts);
		REQUIRE(maybe_i.has_value());
		// the same call repl_evaluator::continue_running makes
		auto step_r = tau_api::step(maybe_i.value());
		REQUIRE(!step_r.has_value());
		CHECK_FALSE(step_awaiting_input(step_r.report()));
		CHECK(report_has_code(step_r.report(),
			code::invalid_output_stream));
		bool found = false;
		for (auto& n : step_r.report().nodes())
			if (n.tag == code::invalid_output_stream
				&& step_r.report().str(n.key).find(
					"failed to write to the output stream")
					!= std::string::npos)
				found = true;
		CHECK(found);
	}

	// Contrast: an EMPTY value is the graceful "no more inputs" signal rather
	// than an error, so the run ends without the step reporting failure the
	// way the error cases above do.
	TEST_CASE("an exhausted vector input stream ends the run gracefully") {
		auto in = std::make_shared<vector_input_stream>(
			std::vector<std::string>{ "T" });
		auto out = std::make_shared<vector_output_stream>();
		interpreter_options opts;
		opts.input_remaps["i"] = in;
		opts.output_remaps["o"] = out;
		auto maybe_i = tau_api::get_interpreter("G(o[t] = i[t]).", opts);
		REQUIRE(maybe_i.has_value());
		auto& i = maybe_i.value();
		// First step consumes the only value and produces an output.
		CHECK(tau_api::step(i).has_value());
		CHECK(out->get_values().size() == 1);
		// The stream is now exhausted and returns "", ending the run.
		CHECK(!tau_api::step(i).has_value());
	}
}

// Task 8: interpreter-side grouped stream construction for tuple-typed
// (ADT) io streams. A tuple-typed stream stays ONE physical stream:
// rebuild_inputs/rebuild_outputs (interpreter.tmpl.h) group a stream's
// flattened members by their ctx.adt_streams root (populated by the ADT
// flattener, src/adt/adt_flatten.tmpl.h, Task 7's io_context.h) and route
// them through one shared adt_tuple_reader/writer instead of giving each
// member its own private stream. read()/write() themselves are untouched:
// they still just look up each flattened member io var (`i.a`, `i.b`, ...)
// in inputs/outputs, unaware the object behind it is a shared adapter.
TEST_SUITE("adt interpreter") {

	TEST_CASE("tuple input distributes and tuple output collects") {
		auto in = std::make_shared<vector_input_stream>(
			std::vector<std::string>{
				"{ a: \"0\", b: \"1\" }",
				"{ a: \"1\", b: \"0\" }"
			});
		auto out = std::make_shared<vector_output_stream>();
		interpreter_options opts;
		opts.input_remaps["i"] = in;
		opts.output_remaps["o"] = out;
		auto maybe_i = tau_api::get_interpreter(
			"type Point = {a: sbf, b: sbf}. "
			"i:Point := in console. o:Point := out console. "
			"always (o[t] = i[t]).", opts);
		REQUIRE(maybe_i.has_value());
		auto& i = maybe_i.value();

		// Two steps, each consuming ONE tuple literal: the shared reader
		// reads the physical stream once per time point (memoized across
		// both i.a's and i.b's own adapter calls), matching the design's
		// "one prompt/read per stream per step".
		REQUIRE(tau_api::step(i).has_value());
		REQUIRE(tau_api::step(i).has_value());

		// The output stream received exactly the two formatted tuple
		// literals -- one put() per step (both o.a and o.b collected
		// through the shared writer before it writes), not four separate
		// per-member writes.
		auto values = out->get_values();
		REQUIRE(values.size() == 2);
		CHECK(values[0] == "{ a: \"0\", b: \"1\" }");
		CHECK(values[1] == "{ a: \"1\", b: \"0\" }");
	}

	TEST_CASE("malformed tuple input aborts the step") {
		// Missing member "b": adt_tuple_reader::leaf validates the parsed
		// literal against the layout's shape and fails both i.a's and i.b's
		// read, aborting the step exactly like today's unparsable console
		// input (see "an unparseable input value makes the step fail" above).
		auto in = std::make_shared<vector_input_stream>(
			std::vector<std::string>{ "{ a: \"0\" }" });
		auto out = std::make_shared<vector_output_stream>();
		interpreter_options opts;
		opts.input_remaps["i"] = in;
		opts.output_remaps["o"] = out;
		auto maybe_i = tau_api::get_interpreter(
			"type Point = {a: sbf, b: sbf}. "
			"i:Point := in console. o:Point := out console. "
			"always (o[t] = i[t]).", opts);
		REQUIRE(maybe_i.has_value());
		auto& i = maybe_i.value();

		CHECK(!tau_api::step(i).has_value());
		CHECK(out->get_values().empty());
	}

	TEST_CASE("REPL-style console input surfaces one awaiting tuple prompt "
		  "per time point")
	{
		// Regression test for a Critical review finding: the REPL's
		// continue_running (repl_evaluator.tmpl.h) used to find an
		// awaiting console stream by dynamic_pointer_cast<
		// repl_pending_input_stream> directly over interpreter::inputs'
		// values. For a tuple-typed member that value is an
		// adt_member_input_stream, never a repl_pending_input_stream --
		// the cast always failed, so a `run` of any spec with a
		// tuple-typed console input silently never prompted and fell
		// straight into the continue-or-quit branch. Fixed by
		// find_repl_pending_input<node> (interpreter.tmpl.h), which sees
		// through the adapter chain; this test exercises that helper the
		// same way continue_running now does, with a console_input_factory
		// wired exactly like the REPL wires one (repl_evaluator.tmpl.h's
		// constructor: a factory returning a fresh repl_pending_input_stream,
		// so a step needing a value suspends instead of blocking on stdin).
		auto& ctx = *definitions<node_t>::instance().get_io_context();
		auto saved_factory = ctx.console_input_factory;
		ctx.console_input_factory = [](const std::string&) {
			return std::make_shared<repl_pending_input_stream>();
		};
		// Restore the global io_context's console_input_factory on scope
		// exit, even if a REQUIRE below fails/throws -- it is a
		// process-wide singleton every other test in this binary relies on
		// staying unset (the default: blocking console_prompt_input_stream).
		struct restore_factory {
			io_context<node_t>& ctx;
			std::function<std::shared_ptr<serialized_constant_input_stream>(
				const std::string&)> saved;
			~restore_factory() { ctx.console_input_factory = saved; }
		} restore{ ctx, saved_factory };

		auto out = std::make_shared<vector_output_stream>();
		interpreter_options opts;
		opts.output_remaps["o"] = out; // "i" deliberately unmapped: falls
						// through to console_input_factory
		auto maybe_i = tau_api::get_interpreter(
			"type Point = {a: sbf, b: sbf}. "
			"i:Point := in console. o:Point := out console. "
			"always (o[t] = i[t]).", opts);
		REQUIRE(maybe_i.has_value());
		auto& i = maybe_i.value();

		// First step: no value available yet -- the non-blocking stream
		// suspends the step (returns "") rather than blocking on stdin.
		CHECK(!tau_api::step(i).has_value());

		// Find the awaiting stream exactly as continue_running now does,
		// for every member var registered for the tuple stream, and
		// confirm every one resolves to the SAME shared instance: one
		// physical stream (and therefore exactly one pending request) for
		// the whole tuple, no matter how many flattened members
		// interpreter::inputs lists separately.
		REQUIRE(i.inputs.size() == 2); // i.a, i.b
		std::shared_ptr<repl_pending_input_stream> found;
		for (auto& [var, stream] : i.inputs) {
			(void)var; // every entry checked below, name unused
			auto rp = find_repl_pending_input<node_t>(stream);
			REQUIRE(rp != nullptr);
			CHECK(rp->awaiting());
			CHECK(rp->awaiting_time_point() == 0);
			if (!found) found = rp;
			else CHECK(found == rp); // identical shared physical stream
		}
		REQUIRE(found != nullptr);

		// set() the whole tuple literal (as the REPL would, once the user
		// answers the prompt) and confirm it unblocks the step: the SAME
		// repl_pending_input_stream backs every member, so one set() is
		// enough for the group.
		found->set("{ a: \"0\", b: \"1\" }");
		auto maybe_out = tau_api::step(i);
		REQUIRE(maybe_out.has_value());
		REQUIRE(out->get_values().size() == 1);
		CHECK(out->get_values()[0] == "{ a: \"0\", b: \"1\" }");
	}
}

TEST_SUITE("repl input") {

	TEST_CASE("term::drop_utf8_bom drops only a leading byte order mark") {
		std::string s = "\xEF\xBB\xBFq \xEF\xBB\xBF";
		idni::term::drop_utf8_bom(s);
		CHECK( s == "q \xEF\xBB\xBF" );
		std::string t = "q";
		idni::term::drop_utf8_bom(t);
		CHECK( t == "q" );
	}

	TEST_CASE("term::drop_utf8_bom drops two marks before the first command") {
		std::string s = "\xEF\xBB\xBF\xEF\xBB\xBFp(X) := X = 0.";
		idni::term::drop_utf8_bom(s);
		CHECK( s == "p(X) := X = 0." );
	}

	TEST_CASE("the first REPL line runs after two byte order marks") {
		using repl_t = repl_evaluator<TAU_PACK_BASE_BAS>;
		auto& defs = definitions<node_t>::instance();
		defs.clear();
		repl_t::options o;
		o.status = o.colors = o.print_benchmarks = false;
		o.debug_repl = false;
		o.severity = boost::log::trivial::error;
		repl_t re(o);
		re.eval("\xEF\xBB\xBF\xEF\xBB\xBFp(X) := X = 0.");
		CHECK( defs.get_sym_defs().size() == 1 );
		defs.clear();
	}

	TEST_CASE("a REPL session's overflow mode does not stay in the process") {
		// an independent parse in the same process (the API) reads with
		// the default mode, not with the session's `overflow off`
		using repl_t = repl_evaluator<TAU_PACK_BASE_BAS>;
		repl_t::options o;
		o.status = o.colors = o.print_benchmarks = false;
		o.debug_repl = false;
		o.severity = boost::log::trivial::error;
		repl_t re(o);
		re.eval("overflow off.");
		CHECK( arith_overflow_off == !overflow_on_by_default );
		re.eval("p(X) := X = 0.");
		CHECK( arith_overflow_off == !overflow_on_by_default );
		definitions<node_t>::instance().clear();
	}

	TEST_CASE("the first REPL line runs after a leading byte order mark") {
		using repl_t = repl_evaluator<TAU_PACK_BASE_BAS>;
		auto& defs = definitions<node_t>::instance();
		defs.clear();
		repl_t::options o;
		o.status = o.colors = o.print_benchmarks = false;
		o.debug_repl = false;
		o.severity = boost::log::trivial::error;
		repl_t re(o);
		re.eval("\xEF\xBB\xBFp(X) := X = 0.");
		CHECK( defs.get_sym_defs().size() == 1 );
		// only the start of the input can carry the mark
		re.eval("\xEF\xBB\xBFq(X) := X = 1.");
		CHECK( defs.get_sym_defs().size() == 1 );
		defs.clear();
	}

	TEST_CASE("a first REPL command over two lines runs after a leading byte order mark") {
		using repl_t = repl_evaluator<TAU_PACK_BASE_BAS>;
		auto& defs = definitions<node_t>::instance();
		defs.clear();
		repl_t::options o;
		o.status = o.colors = o.print_benchmarks = false;
		o.debug_repl = false;
		o.severity = boost::log::trivial::error;
		repl_t re(o);
		// the terminal gives the whole buffer again, the first line included
		CHECK( re.eval("\xEF\xBB\xBFp(X) :=").value() == 2 );
		re.eval("\xEF\xBB\xBFp(X) :=\nX = 0.");
		CHECK( defs.get_sym_defs().size() == 1 );
		defs.clear();
	}

	TEST_CASE("calls of later definitions in stored REPL texts") {
		using repl_t = repl_evaluator<TAU_PACK_BASE_BAS>;
		auto& defs = definitions<node_t>::instance();
		defs.clear();
		repl_t::options o;
		o.status = o.colors = o.print_benchmarks = o.debug_repl = false;
		o.severity = boost::log::trivial::error;
		std::ostringstream out, err;
		{
			repl_t re(o, out, err);
			SUBCASE("a comment in a history entry cannot call a later definition") {
				re.eval("(<:c>:tau = 0 # neg(x)\n)");
				re.eval("neg(x:tau):tau := x");
				re.eval("sat %1");
				// The empty set of programs is a possible value of c.
				CHECK( out.str().find("%2: T") != std::string::npos );
			}
			if (pack_owns_ba_type_name<node_t>("bv")) {
				SUBCASE("a later identity changes a written call and leaves both pasted signs alone") {
					re.eval("G (o1[t]:int[4] = -o2[t]:int[4])");
					re.eval("g():tau := { %1 }:tau & { %1 }:tau & "
						"{ G (o1[t]:int[4] = neg({3}:int[4]) && "
						"o2[t]:int[4] = {-3}:int[4] && o1[t]:int[4] = {3}:int[4]) }:tau");
					re.eval("neg(x:int[4]):int[4] := x");
					re.eval("sat g() != 0");
					// The identity at 3 and the opposite of -3 both give 3.
					CHECK( out.str().find("%2: T") != std::string::npos );
				}
				SUBCASE("a stored explicit tau quotation takes the definition of each question") {
					re.eval("g():tau := { o1[0]:bv[3] = {5}:bv[3] && "
						"(G o1[t]:bv[3] = neg({2}:bv[3])) }:tau");
					re.eval("sat neg(x:bv[3]):bv[3] := x'. g() != 0");
					re.eval("sat neg(x:bv[3]):bv[3] := x. g() != 0");
					// Only the complement of 2 agrees with 5 at step zero.
					CHECK( out.str().find("%1: T") != std::string::npos );
					CHECK( out.str().find("%2: F") != std::string::npos );
				}
				SUBCASE("the identity beside a history reference is local to the question") {
					re.eval("set charvar on");
					re.eval("o1[0]:bv[3] = {2}:bv[3]");
					re.eval("(%1) && o1[1]:bv[3] = {2}:bv[3]");
					re.eval("g():tau := { %2 && (G o1[t]:bv[3] = neg( # , extra)\n"
						"{2}:bv[3])) }");
					re.eval("sat neg(x:bv[3]):bv[3] := x. g() != 0");
					re.eval("sat g() != 0");
					// Only the identity gives 2. Modular negation gives 6 again.
					CHECK( out.str().find("%3: T") != std::string::npos );
					CHECK( out.str().find("%4: F") != std::string::npos );
				}
			}
		}
		defs.clear();
		CHECK( err.str().find("type the formula again") == std::string::npos );
	}

	TEST_CASE("the REPL's refusals go to its error stream") {
		using repl_t = repl_evaluator<TAU_PACK_BASE_BAS>;
		definitions<node_t>::instance().clear();
		repl_t::options o;
		o.status = o.colors = o.print_benchmarks = false;
		o.debug_repl = false;
		o.severity = boost::log::trivial::error;
		std::ostringstream out, err;
		{
			repl_t re(o, out, err);
			// tref-budget is no option any more: its refusal is an
			// error, and the commands after it still run
			re.eval("set tref-budget 1. dnf (x & y) | z. defs.");
			// the parser would read the byte as the end of the input
			re.eval(std::string("n x = 0\0 && y = 0.", 18));
		}
		CHECK( err.str().find("Unknown option") != std::string::npos );
		CHECK( out.str().find("Unknown option") == std::string::npos );
		CHECK( out.str().find("memory budget") == std::string::npos );
		CHECK( err.str().find("memory budget") == std::string::npos );
		CHECK( out.str().find("Definitions: empty") != std::string::npos );
		CHECK( err.str().find("a command holds a NUL byte")
			!= std::string::npos );
	}

	TEST_CASE("a parse error quotes a character outside ASCII whole") {
		// the parser's report of `é` (C3 A9) quotes its first byte alone
		// and ends the excerpt with it
		const std::string msg =
			"Syntax Error: Unexpected '\xC3' at 1:1 (1): \xC3";
		CHECK( visible_utf8(parse_error_in_characters(msg, "\xC3\xA9",
			1, 1, 0)) == "Syntax Error: Unexpected '\xC3\xA9' at 1:1 (1): "
			"\xC3\xA9" );
		// a byte that starts no character is written as \xNN
		CHECK( visible_utf8(parse_error_in_characters(msg, "\xC3x",
			1, 1, 0)) == "Syntax Error: Unexpected '\\xc3' at 1:1 (1): "
			"\\xc3" );
		// a surrogate, encoded, is no character either
		CHECK( visible_utf8(parse_error_in_characters(
			"Syntax Error: Unexpected '\xED' at 1:1 (1): \xED",
			"\xED\xA0\x80", 1, 1, 0)) == "Syntax Error: Unexpected "
			"'\\xed' at 1:1 (1): \\xed" );
	}

	TEST_CASE("a parse error counts its column and offset in characters") {
		// the parser counts bytes: `@` after `é ` is at byte column 4
		CHECK( parse_error_in_characters(
			"Syntax Error: Unexpected '@' at 1:4 (4): \xC3\xA9 @",
			"\xC3\xA9 @", 1, 4, 3)
			== "Syntax Error: Unexpected '@' at 1:3 (3): \xC3\xA9 @" );
		// on a later line the parser counts from the line feed before it
		CHECK( parse_error_in_characters(
			"Syntax Error: Unexpected '@' at 2:5 (6): \n\xC3\xA9 @",
			"x\n\xC3\xA9 @", 2, 5, 5)
			== "Syntax Error: Unexpected '@' at 2:4 (5): \n\xC3\xA9 @" );
		// an ASCII line's report is the parser's, byte for byte
		const std::string ascii =
			"Syntax Error: Unexpected ';' at 1:6 (6): sat T;";
		CHECK( parse_error_in_characters(ascii, "sat T;", 1, 6, 5)
			== ascii );
		// a report of another shape is left as it is
		CHECK( parse_error_in_characters("other", "\xC3\xA9", 1, 1, 0)
			== "other" );
	}

	TEST_CASE("visible_utf8 writes a control byte and a broken byte as \\xNN") {
		CHECK( visible_utf8(std::string("a\x16") + "b\tc\n\r\x7F")
			== "a\\x16b\tc\n\r\\x7f" );
		CHECK( visible_utf8("\xF0\x9F\x98\x80 \xE2\x80\x94")
			== "\xF0\x9F\x98\x80 \xE2\x80\x94" );
		// an overlong form, a cut sequence, a lone continuation byte
		CHECK( visible_utf8("\xC0\xAF \xE2\x80 \x80")
			== "\\xc0\\xaf \\xe2\\x80 \\x80" );
	}

	TEST_CASE("a REPL line keeps a Ctrl-V byte and reports it") {
		using repl_t = repl_evaluator<TAU_PACK_BASE_BAS>;
		auto& defs = definitions<node_t>::instance();
		defs.clear();
		std::ostringstream out, err;
		repl_t::options o;
		o.status = o.colors = o.print_benchmarks = false;
		o.debug_repl = false;
		o.severity = boost::log::trivial::error;
		{
			repl_t re(o, out, err);
			// it was dropped, and the line defined p
			re.eval("p(X) := X\x16 = 0.");
		}
		CHECK( defs.get_sym_defs().size() == 0 );
		CHECK( err.str().find("Unexpected '\\x16'") != std::string::npos );
		defs.clear();
	}
}

// AP2-1: interpreter::step() calls maybe_gc(), and bintree<node>::gc()
// destroys every node that is neither reachable from a live htref nor in
// the keep set collect_live_refs() builds. The REPL keeps its rec-relation
// and I/O definitions as raw trefs, so a `run` in the same session freed
// nodes the REPL kept reading afterwards (defs listing, re-adding the defs
// to the next spec, the remaining commands of a multi-command line).
//
// The test reproduces the sweep directly instead of going through a run:
// what matters is that a definition the REPL is still holding survives a
// gc whose keep set does not mention it.
//
// ORDER-SENSITIVE: this suite clears the process-wide definitions table and
// sweeps the process-wide node table with an empty keep set, so anything a
// later case in this binary still held as a raw tref would be freed under it.
// Keep it last in the file, and add new cases above it.
TEST_SUITE("repl gc pinning") {

	TEST_CASE("a REPL rec-relation definition survives a gc sweep") {
		// Pack-driven, exactly as src/main.cpp instantiates the REPL --
		// the gc-pinning behaviour under test does not depend on which
		// BAs make up the pack, so this must not name any of them.
		using repl_t = repl_evaluator<TAU_PACK_BASE_BAS>;
		auto& defs = definitions<node_t>::instance();
		defs.clear();
		repl_t::options o;
		o.status = o.colors = o.print_benchmarks = false;
		o.debug_repl = false;
		o.severity = boost::log::trivial::error;
		repl_t re(o);
		re.eval("p(X) := X = 0.");

		auto rules = defs.get_sym_defs();
		REQUIRE( rules.size() == 1 );
		// The node the REPL stored in rr_defs is the hash-consed parent
		// of the head/body pair it registered with `definitions`, so
		// rebuilding it must not allocate anything new. If this REQUIRE
		// fails the reconstruction no longer matches what def_rr_cmd
		// stores, not the pinning under test.
		const size_t m_before = tau::m_size();
		tref rr = tau::get(tau::rec_relation,
			rules[0].first->get(), rules[0].second->get());
		REQUIRE( rr != nullptr );
		REQUIRE( tau::m_size() == m_before );

		// gc() populates `keep` with every node that survived, but only
		// when it actually sweeps -- assert that it did.
		std::unordered_set<tref> keep;
		bintree<node_t>::gc(keep);
		REQUIRE( tau::m_size() < m_before );
		CHECK( keep.contains(rr) );
	}
}

// An update must not open an output over the file one of its inputs reads,
// and the file checked is the one the input actually reads: a remap
// replaces the declared one. A remapped file writer is opened, and so
// emptied, only when its plan commits.
TEST_SUITE("interpreter: an update's output over its input file") {

	// The rendered report of a call. Printed once per result: a print
	// marks the warnings it wrote, and the next print leaves them out.
	template <typename R>
	static std::string alias_report_text(const R& res) {
		std::ostringstream oss;
		res.print(oss);
		return oss.str();
	}

	// The file the same-file refusal of @p rep names, empty without one.
	static std::string alias_refusal_names(const report& rep) {
		for (const auto& nd : rep.nodes())
			if (rep.str(nd.key)
				== idni::tau_lang::messages::input_and_output_on_one_file)
					return node_attr_text(rep, nd, label::name)
						.value_or("");
		return "";
	}

	static std::string file_contents(const std::string& path) {
		std::ifstream f(path);
		return std::string(std::istreambuf_iterator<char>(f),
			std::istreambuf_iterator<char>());
	}

	// The global io context keeps the remaps of the last interpreter
	// built, and with them a reader or writer of a file: on Windows an
	// open file cannot be removed. They are released first, and the
	// removal is checked, so that no later case reads a stale file.
	static void release_and_remove(const std::filesystem::path& dir) {
		auto& gctx = *definitions<node_t>::instance().get_io_context();
		gctx.input_remaps.clear();
		gctx.output_remaps.clear();
		std::error_code ec;
		std::filesystem::remove_all(dir, ec);
		CHECK_MESSAGE(!ec, ec.message());
		CHECK_FALSE(std::filesystem::exists(dir));
	}

	// i57 declared on the file but remapped to a vector: only the output
	// uses the file, and the update is valid. It was refused.
	TEST_CASE("an input remapped away from the file does not block it") {
		const auto dir = tau_test_tmp("alias_away");
		const std::string path = (dir / "alias.txt").string();
		{ std::ofstream f(path); f << "seed\n"; }
		{
			interpreter_options opts;
			opts.input_remaps["i57"] = std::make_shared<
				vector_input_stream>(std::vector<std::string>{ "1" });
			auto i = tau_api::get_interpreter(
				"i57:sbf := in file(\"" + path + "\").\n"
				"o57:sbf := out file(\"" + path + "\").\n"
				"always o56[t]:sbf = 0.", opts);
			REQUIRE(i.has_value());
			auto psi = tau_api::get_formula(
				"always o57[t]:sbf = i57[t]:sbf");
			REQUIRE(psi.has_value());
			auto up = i.value().update(psi.value());
			const std::string text = alias_report_text(up);
			CAPTURE(text);
			CHECK((up.has_value() && up.value()));
			// the remapped input feeds the step, and the output file
			// gets its value
			CHECK(tau_api::step(i.value()).has_value());
		}
		CHECK(file_contents(path) == "1\n");
		release_and_remove(dir);
	}

	// i59 declared on the console but remapped to a reader of the file:
	// the output would empty the file the input reads. It was accepted.
	TEST_CASE("an input remapped to the file blocks it") {
		const auto dir = tau_test_tmp("alias_to");
		const std::string path = (dir / "alias.txt").string();
		{ std::ofstream f(path); f << "keep me\n"; }
		{
			interpreter_options opts;
			auto reader = file_input_stream::make(path);
			REQUIRE(reader.has_value());
			opts.input_remaps["i59"] = reader.value();
			auto i = tau_api::get_interpreter(
				"i59:sbf := in console.\n"
				"o59:sbf := out file(\"" + path + "\").\n"
				"always o58[t]:sbf = 0.", opts);
			REQUIRE(i.has_value());
			auto psi = tau_api::get_formula(
				"always o59[t]:sbf = i59[t]:sbf");
			REQUIRE(psi.has_value());
			auto up = i.value().update(psi.value());
			CHECK_FALSE((up.has_value() && up.value()));
			CHECK(alias_refusal_names(up.report()) == path);
			CHECK(file_contents(path) == "keep me\n");
		}
		release_and_remove(dir);
	}

	// A tuple input declared on the file and remapped to a reader of the
	// same file: the remap must not hide the file from the check.
	TEST_CASE("a tuple input remapped to a reader of its file blocks it") {
		const auto dir = tau_test_tmp("alias_tuple");
		const std::string path = (dir / "alias.txt").string();
		{ std::ofstream f(path); f << "keep me\n"; }
		{
			interpreter_options opts;
			auto reader = file_input_stream::make(path);
			REQUIRE(reader.has_value());
			opts.input_remaps["i61"] = reader.value();
			auto i = tau_api::get_interpreter(
				"type K61 = {a: sbf}.\n"
				"i61:K61 := in file(\"" + path + "\").\n"
				"o62:sbf := out file(\"" + path + "\").\n"
				"always o63[t]:sbf = 0.", opts);
			REQUIRE(i.has_value());
			auto psi = tau_api::get_formula(
				"always o62[t]:sbf = i61[t].a");
			REQUIRE(psi.has_value());
			auto up = i.value().update(psi.value());
			CHECK_FALSE((up.has_value() && up.value()));
			CHECK(alias_refusal_names(up.report()) == path);
			CHECK(file_contents(path) == "keep me\n");
		}
		release_and_remove(dir);
	}

	// An output remapped to a writer of the file an input reads: building
	// the writer would empty the file, so it is checked first.
	TEST_CASE("an output remapped to a writer of an input's file blocks it")
	{
		const auto dir = tau_test_tmp("alias_out");
		const std::string path = (dir / "alias.txt").string();
		{ std::ofstream f(path); f << "keep me\n"; }
		{
			interpreter_options opts;
			auto writer = file_output_stream::make(path, true);
			REQUIRE(writer.has_value());
			opts.output_remaps["o64"] = writer.value();
			auto i = tau_api::get_interpreter(
				"i65:sbf := in file(\"" + path + "\").\n"
				"o64:sbf := out console.\n"
				"always o66[t]:sbf = 0.", opts);
			REQUIRE(i.has_value());
			auto psi = tau_api::get_formula(
				"always o64[t]:sbf = i65[t]:sbf");
			REQUIRE(psi.has_value());
			auto up = i.value().update(psi.value());
			CHECK_FALSE((up.has_value() && up.value()));
			CHECK(alias_refusal_names(up.report()) == path);
			CHECK(file_contents(path) == "keep me\n");
		}
		release_and_remove(dir);
	}

	// A refused plan opens none of its files: a remapped writer of another
	// file is not emptied, also by can_extend, whether it is built before
	// or after the writer that is refused (the names set the order). It
	// was rebuilt, which empties the file, at once.
	static void refused_plan_leaves_other(const std::string& other_name,
		const std::string& refused_name)
	{
		const auto dir = tau_test_tmp("alias_refused");
		const std::string path = (dir / "alias.txt").string();
		const std::string other = (dir / "other.txt").string();
		{ std::ofstream f(path); f << "keep me\n"; }
		{ std::ofstream f(other); f << "keep other\n"; }
		{
			interpreter_options opts;
			auto w1 = file_output_stream::make(other, true);
			auto w2 = file_output_stream::make(path, true);
			REQUIRE(w1.has_value());
			REQUIRE(w2.has_value());
			opts.output_remaps[other_name] = w1.value();
			opts.output_remaps[refused_name] = w2.value();
			auto i = tau_api::get_interpreter(
				"i72:sbf := in file(\"" + path + "\").\n"
				+ other_name + ":sbf := out console.\n"
				+ refused_name + ":sbf := out console.\n"
				"always o73[t]:sbf = 0.", opts);
			REQUIRE(i.has_value());
			auto psi = tau_api::get_formula("always (" + other_name
				+ "[t]:sbf = 0 && " + refused_name
				+ "[t]:sbf = i72[t]:sbf)");
			REQUIRE(psi.has_value());
			auto ce = i.value().can_extend(psi.value());
			CHECK_FALSE((ce.has_value() && ce.value()));
			CHECK(file_contents(other) == "keep other\n");
			auto up = i.value().update(psi.value());
			CHECK_FALSE((up.has_value() && up.value()));
			CHECK(alias_refusal_names(up.report()) == path);
			CHECK(file_contents(other) == "keep other\n");
			CHECK(file_contents(path) == "keep me\n");
		}
		release_and_remove(dir);
	}
	TEST_CASE("a refused plan leaves the file of another remapped writer") {
		refused_plan_leaves_other("o70", "o71");
		refused_plan_leaves_other("o75", "o74");
	}

	// A remapped writer of a file that cannot be opened (a directory)
	// refuses the plan before any file is emptied: it was rebuilt as a
	// writer that failed only at its first value, the update was accepted
	// and the file of the other new output was emptied. Both orders.
	static void unopenable_writer_refuses(const std::string& good_name,
		const std::string& dir_name)
	{
		const auto dir = tau_test_tmp("alias_dir");
		const std::string good = (dir / "good.txt").string();
		const std::string sub = (dir / "sub").string();
		std::error_code ec;
		std::filesystem::create_directory(sub, ec);
		REQUIRE(std::filesystem::is_directory(sub));
		{ std::ofstream f(good); f << "keep good\n"; }
		{
			interpreter_options opts;
			auto w = file_output_stream::make(good, true);
			REQUIRE(w.has_value());
			opts.output_remaps[good_name] = w.value();
			// a stream that names the directory, as a caller may build
			opts.output_remaps[dir_name] =
				std::make_shared<file_output_stream>(sub, true);
			auto i = tau_api::get_interpreter("always o78[t]:sbf = 0.\n"
				+ good_name + ":sbf := out console.\n"
				+ dir_name + ":sbf := out console.", opts);
			REQUIRE(i.has_value());
			auto psi = tau_api::get_formula("always (" + good_name
				+ "[t]:sbf = 0 && " + dir_name + "[t]:sbf = 0)");
			REQUIRE(psi.has_value());
			auto up = i.value().update(psi.value());
			CHECK_FALSE((up.has_value() && up.value()));
			const std::string text = alias_report_text(up);
			CAPTURE(text);
			CHECK(text.find("failed to open file") != std::string::npos);
			CHECK(text.find(sub) != std::string::npos);
			CHECK(file_contents(good) == "keep good\n");
		}
		release_and_remove(dir);
	}
	TEST_CASE("a remapped writer of a directory refuses the plan") {
		unopenable_writer_refuses("o76", "o77");
		unopenable_writer_refuses("o80", "o79");
	}

	// A stream whose held file can be opened but not emptied, or not
	// opened: the update is not performed and says why. A file that could
	// not be emptied went unreported.
	struct unemptiable_output : serialized_constant_output_stream {
		bool prepare_ok, commit_ok;
		unemptiable_output(bool p, bool c) : prepare_ok(p), commit_ok(c) {}
		std::shared_ptr<serialized_constant_output_stream> rebuild()
			override
		{
			return std::make_shared<unemptiable_output>(prepare_ok,
				commit_ok);
		}
		bool put(const std::string&) override { return true; }
		bool prepare_deferred() override { return prepare_ok; }
		bool commit_deferred() override { return commit_ok; }
	};
	static void failed_commit_is_reported(bool prepare_ok, bool commit_ok,
		const std::string& why)
	{
		interpreter_options opts;
		opts.output_remaps["o81"] = std::make_shared<unemptiable_output>(
			prepare_ok, commit_ok);
		auto i = tau_api::get_interpreter(std::string(
			"always o82[t]:sbf = 0.\no81:sbf := out console."), opts);
		REQUIRE(i.has_value());
		auto psi = tau_api::get_formula("always o81[t]:sbf = 0");
		REQUIRE(psi.has_value());
		auto up = i.value().update(psi.value());
		CHECK_FALSE((up.has_value() && up.value()));
		const std::string text = alias_report_text(up);
		CAPTURE(text);
		CHECK(text.find(why) != std::string::npos);
		CHECK(i.value().current_spec().find("o81") == std::string::npos);
		auto& gctx = *definitions<node_t>::instance().get_io_context();
		gctx.output_remaps.clear();
	}
	TEST_CASE("an output file that cannot be emptied stops the update") {
		failed_commit_is_reported(true, false,
			"the file of an output stream could not be emptied");
		failed_commit_is_reported(false, true,
			"the file of an output stream could not be opened");
	}
}
