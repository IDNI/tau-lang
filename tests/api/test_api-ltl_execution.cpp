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
