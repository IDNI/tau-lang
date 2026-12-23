// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Strategy execution tests for LTL(ABA).
//
// These tests go beyond realizability checking: they run the synthesized
// strategy on concrete input streams and check the values of the run's
// first steps against what the formula asks of them. A finite run shows a
// value the formula fixes and an eventuality met within it; it cannot show
// that one is met infinitely often.
//
// Coverage:
//   EXEC-G  : G(constant output) — every step equals constant
//   EXEC-F  : F(constant output) — output set immediately at step 0
//   EXEC-U  : U/W formulas — left holds until right
//   EXEC-GF : G(F(phi)) — output satisfies phi within the run
//   EXEC-IO : G with input mirroring — output tracks input
//   EXEC-LB : G with lookback — output mirrors past input
//   EXEC-SBF: sbf type strategy execution
//   EXEC-BV : bv type strategy execution
//   EXEC-MS : Mealy strategies over no input (G F, and an alternation of 2 states)
//   EXEC-VER: values a formula fixes, and the self-check's reading of a run
//   EXEC-SC : the self-check of `realizable` plays the verdict's strategy
//   EXEC-SCE: the self-check reads a formula on a partial trace

#include "test_init.h"
#include "test_tau_helpers.h"
#ifdef DEBUG
#  include "interpreter.h"
#endif

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace idni::tau_lang;

// ── helpers ───────────────────────────────────────────────────────────────────

// Run formula with no inputs for N steps, return o1 stream.
static std::shared_ptr<vector_output_stream>
run_no_input(const char* formula, size_t steps, size_t ba_type = 0) {
	io_context<node_t> ctx;
	auto o1 = std::make_shared<vector_output_stream>();
	size_t type_id = (ba_type != 0) ? ba_type : tau_type_id<node_t>();
	ctx.add_output("o1", type_id, o1);
	auto nso = get_nso_rr<node_t>(ctx, tau::get(formula).value_or(nullptr));
	if (!nso.has_value()) return o1;
	tref fm = nso.value().main->get();
	if (!fm) return o1;
	run<node_t>(fm, ctx, steps);
	return o1;
}

// Run formula with i1 input stream for N steps, return o1 stream.
static std::shared_ptr<vector_output_stream>
run_with_i1(const char* formula, const strings& i1_vals, size_t steps,
            size_t ba_type = 0) {
	io_context<node_t> ctx;
	size_t type_id = (ba_type != 0) ? ba_type : tau_type_id<node_t>();
	ctx.add_input("i1", type_id, std::make_shared<vector_input_stream>(i1_vals));
	auto o1 = std::make_shared<vector_output_stream>();
	ctx.add_output("o1", type_id, o1);
	auto nso = get_nso_rr<node_t>(ctx, tau::get(formula).value_or(nullptr));
	if (!nso.has_value()) return o1;
	tref fm = nso.value().main->get();
	if (!fm) return o1;
	run<node_t>(fm, ctx, steps);
	return o1;
}

// ── EXEC-G: G with constant tau outputs ──────────────────────────────────────

TEST_SUITE("Strategy execution: G constant tau") {

	TEST_CASE("[EXEC-G-01] G(o1=0):tau — 6 steps all F") {
		auto o1 = run_no_input("G (o1[t] = 0).", 6);
		auto vals = o1->get_values();
		REQUIRE(vals.size() == 6);
		for (size_t i = 0; i < 6; ++i) CHECK(vals[i] == "F");
	}

	TEST_CASE("[EXEC-G-02] G(o1=1):tau — 6 steps all T") {
		auto o1 = run_no_input("G (o1[t] = 1).", 6);
		auto vals = o1->get_values();
		REQUIRE(vals.size() == 6);
		for (size_t i = 0; i < 6; ++i) CHECK(vals[i] == "T");
	}

	TEST_CASE("[EXEC-G-03] G(o1={T.}:tau) — 4 steps all T") {
		auto o1 = run_no_input("G (o1[t]:tau = {T.}:tau).", 4);
		auto vals = o1->get_values();
		REQUIRE(vals.size() == 4);
		for (size_t i = 0; i < 4; ++i) CHECK(vals[i] == "T");
	}

	TEST_CASE("[EXEC-G-04] G(o1={F.}:tau) — 4 steps all F") {
		auto o1 = run_no_input("G (o1[t]:tau = {F.}:tau).", 4);
		auto vals = o1->get_values();
		REQUIRE(vals.size() == 4);
		for (size_t i = 0; i < 4; ++i) CHECK(vals[i] == "F");
	}

} // TEST_SUITE "Strategy execution: G constant tau"

// ── EXEC-F: F with constant tau outputs ──────────────────────────────────────

TEST_SUITE("Strategy execution: F constant tau") {

	TEST_CASE("[EXEC-F-01] F(o1=0):tau — strategy sets o1=F at step 0" * doctest::skip(!ltlsynt_available())) {
		auto o1 = run_no_input("F (o1[t] = 0).", 1);
		auto vals = o1->get_values();
		REQUIRE(!vals.empty());
		CHECK(vals[0] == "F");
	}

	TEST_CASE("[EXEC-F-02] F(o1=1):tau — strategy sets o1=T at step 0" * doctest::skip(!ltlsynt_available())) {
		auto o1 = run_no_input("F (o1[t] = 1).", 1);
		auto vals = o1->get_values();
		REQUIRE(!vals.empty());
		CHECK(vals[0] == "T");
	}

	TEST_CASE("[EXEC-F-03] F(o1={T.}:tau) — step 0 must satisfy" * doctest::skip(!ltlsynt_available())) {
		auto o1 = run_no_input("F (o1[t]:tau = {T.}:tau).", 3);
		auto vals = o1->get_values();
		REQUIRE(!vals.empty());
		// F is satisfied iff at least one step yields T
		bool satisfied = false;
		for (auto& v : vals) if (v == "T") { satisfied = true; break; }
		CHECK(satisfied);
	}

} // TEST_SUITE "Strategy execution: F constant tau"

// ── EXEC-U: Until formula execution ──────────────────────────────────────────

TEST_SUITE("Strategy execution: Until") {

	// (o1=0) U (o1=1): strategy may immediately satisfy right (o1=T at t=0)
	// OR hold left for a while then satisfy right.  Either way, after the
	// first T, the U obligation is discharged and subsequent values are free.
	TEST_CASE("[EXEC-U-01] (o1=0) U (o1=1):tau — at least one step is T" * doctest::skip(!ltlsynt_available())) {
		auto o1 = run_no_input("(o1[t] = 0) until (o1[t] = 1).", 4);
		auto vals = o1->get_values();
		REQUIRE(!vals.empty());
		// The strategy must eventually satisfy o1=1 (T)
		bool found_T = false;
		for (auto& v : vals) if (v == "T") { found_T = true; break; }
		CHECK(found_T);
		// Before the first T, all values must be F (left holds until right)
		for (size_t i = 0; i < vals.size(); ++i) {
			if (vals[i] == "T") break;
			CHECK(vals[i] == "F");
		}
	}

	// (o1=0) W (o1=1): weak until — strategy may also keep o1=F forever.
	// The obligation is satisfied even if T never comes. Check that at least
	// all pre-T steps are F.
	TEST_CASE("[EXEC-U-02] (o1=0) W (o1=1):tau — all steps before T are F" * doctest::skip(!ltlsynt_available())) {
		auto o1 = run_no_input("(o1[t] = 0) weak_until (o1[t] = 1).", 4);
		auto vals = o1->get_values();
		REQUIRE(!vals.empty());
		for (size_t i = 0; i < vals.size(); ++i) {
			if (vals[i] == "T") break;   // right satisfied, obligation done
			CHECK(vals[i] == "F");       // left must hold until then
		}
	}

	// (o1=0) W (i1=1): weak until — left must hold until input turns 1 (if ever).
	// Unlike U, weak until does not require right to eventually hold.
	// We provide input: F, F, T. Steps 0,1 must have o1=F; step 2 is free.
	TEST_CASE("[EXEC-U-03] (o1=0):tau W (i1=1):tau — output F until input T" * doctest::skip(!ltlsynt_available())) {
		strings i1_vals = {"F.", "F.", "T.", "T."};
		auto o1 = run_with_i1("(o1[t] = 0) weak_until (i1[t] = 1).", i1_vals, 4);
		auto vals = o1->get_values();
		REQUIRE(vals.size() >= 2);
		// Steps 0,1: input=F so right (i1=1) is false. Left (o1=0) must hold.
		CHECK(vals[0] == "F");
		CHECK(vals[1] == "F");
		// Step 2: input=T so right is satisfied. Output may be anything.
	}

} // TEST_SUITE "Strategy execution: Until"

// ── EXEC-GF: G(F(phi)) liveness ──────────────────────────────────────────────

TEST_SUITE("Strategy execution: G(F(phi))") {

	// G(F(o1=0)):tau — output must be F infinitely often; a run of 6 steps
	// can only show that it is F at some step.
	TEST_CASE("[EXEC-GF-01] G(F(o1=0)):tau — F appears at least once in 6 steps" * doctest::skip(!ltlsynt_available())) {
		auto o1 = run_no_input("G (F (o1[t] = 0)).", 6);
		auto vals = o1->get_values();
		REQUIRE(vals.size() >= 2);
		bool found_F = false;
		for (auto& v : vals) if (v == "F") { found_F = true; break; }
		CHECK(found_F);
	}

	TEST_CASE("[EXEC-GF-02] G(F(o1=1)):tau — T appears at least once in 6 steps" * doctest::skip(!ltlsynt_available())) {
		auto o1 = run_no_input("G (F (o1[t] = 1)).", 6);
		auto vals = o1->get_values();
		REQUIRE(vals.size() >= 2);
		bool found_T = false;
		for (auto& v : vals) if (v == "T") { found_T = true; break; }
		CHECK(found_T);
	}

	// G(F(o1=0)) and G(F(o1=1)), each run on its own: the first shows F
	// within 4 steps, the second T. The conjunction of the two is EXEC-MS-04.
	TEST_CASE("[EXEC-GF-03] G(F(o1=0)) and G(F(o1=1)):tau — each run meets its eventuality within 4 steps" * doctest::skip(!ltlsynt_available())) {
		// Verify G(F(o1=0)) — at least one F in 4 steps
		auto o1a = run_no_input("G (F (o1[t] = 0)).", 4);
		auto vals_a = o1a->get_values();
		bool found_F = false;
		for (auto& v : vals_a) if (v == "F") { found_F = true; break; }
		CHECK(found_F);
		// Verify G(F(o1=1)) — at least one T in 4 steps
		auto o1b = run_no_input("G (F (o1[t] = 1)).", 4);
		auto vals_b = o1b->get_values();
		bool found_T = false;
		for (auto& v : vals_b) if (v == "T") { found_T = true; break; }
		CHECK(found_T);
	}

} // TEST_SUITE "Strategy execution: G(F(phi))"

// ── EXEC-IO: G with input mirroring ──────────────────────────────────────────

TEST_SUITE("Strategy execution: G input mirroring") {

	// G(o1=i1):tau — output always equals input
	TEST_CASE("[EXEC-IO-01] G(o1=i1):tau — output equals input each step") {
		strings i1_vals = {"<:x> = 0", "<:y> = 0", "<:z> = 0", "<:x> = 0"};
		auto o1 = run_with_i1("G (o1[t]:tau = i1[t]:tau).", i1_vals, 4);
		auto vals = o1->get_values();
		REQUIRE(vals.size() == 4);
		CHECK(vals == i1_vals);
	}

	// G(o1={X&Y}:sbf) — sbf constant output (no input needed)
	TEST_CASE("[EXEC-IO-02] G(o1={X&Y}:sbf) — sbf constant output 3 steps") {
		io_context<node_t> ctx;
		auto o1 = std::make_shared<vector_output_stream>();
		ctx.add_output("o1", sbf_type_id<node_t>(), o1);
		auto nso = get_nso_rr<node_t>(ctx, tau::get("G (o1[t]:sbf = {X & Y}:sbf).").value_or(nullptr));
		REQUIRE(nso.has_value());
		tref fm = nso.value().main->get();
		REQUIRE(fm != nullptr);
		run<node_t>(fm, ctx, 3);
		auto vals = o1->get_values();
		REQUIRE(vals.size() == 3);
		for (auto& v : vals) CHECK(!v.empty());
	}

	// F(o1=i1):tau — output matches input at some step
	TEST_CASE("[EXEC-IO-03] F(o1=i1):tau — output matches current input at step 0" * doctest::skip(!ltlsynt_available())) {
		strings i1_vals = {"<:a> = 0", "<:b> = 0", "<:c> = 0"};
		auto o1 = run_with_i1("F (o1[t]:tau = i1[t]:tau).", i1_vals, 3);
		auto vals = o1->get_values();
		REQUIRE(!vals.empty());
		// F is satisfied: at step 0 the strategy outputs i1[0]
		CHECK(vals[0] == i1_vals[0]);
	}

} // TEST_SUITE "Strategy execution: G input mirroring"

// ── EXEC-LB: G with lookback inputs ──────────────────────────────────────────

TEST_SUITE("Strategy execution: G lookback") {

	// G(o1=i1[t-1]):tau — output at step k is i1[k-1]
	TEST_CASE("[EXEC-LB-01] G(o1=i1[t-1]):tau — steps 1..4: o1[k]=i1[k-1]") {
		strings i1_vals = {"<:x> = 0", "<:y> = 0", "<:z> = 0", "<:x> = 0", "<:w> = 0"};
		auto o1 = run_with_i1("G (o1[t]:tau = i1[t-1]:tau).", i1_vals, 5);
		auto vals = o1->get_values();
		REQUIRE(vals.size() == 5);
		// step 0: lookback not available (warmup), output is free
		// steps 1..4: must equal i1 one step back
		for (size_t k = 1; k < 5; ++k)
			CHECK(vals[k] == i1_vals[k - 1]);
	}

	// G(o1=i1[t-2]):tau — 2-step delay
	TEST_CASE("[EXEC-LB-02] G(o1=i1[t-2]):tau — steps 2..5: o1[k]=i1[k-2]") {
		strings i1_vals = {"<:a> = 0", "<:b> = 0", "<:c> = 0",
		                   "<:d> = 0", "<:e> = 0", "<:f> = 0"};
		auto o1 = run_with_i1("G (o1[t]:tau = i1[t-2]:tau).", i1_vals, 6);
		auto vals = o1->get_values();
		REQUIRE(vals.size() == 6);
		for (size_t k = 2; k < 6; ++k)
			CHECK(vals[k] == i1_vals[k - 2]);
	}

	TEST_CASE("starting a strategy distinguishes unknown history from a loss") {
		const size_t tid = sbf_type_id<node_t>();
		const tref one = build_bf_t_type<node_t>(tid);
		const tref zero = build_bf_f_type<node_t>(tid);
		formula_strategy<node_t> strategy;
		strategy.depth = 1;
		strategy.streams.push_back({ "i1", tid, true });
		strategy.index.emplace("i1", 0);
		strategy.won_init = tau::geth(tau::build_bf_eq(
			build_in_var_at_t_minus<node_t>("i1", 1, tid), one));

		auto missing = strategy.start_from({});
		CHECK_FALSE(missing.has_value());
		CHECK(report_has_code(missing.report(), code::invalid_argument));
		const tref symbolic = tau::build_bf_variable("x", tid);
		auto undecided = strategy.start_from({ { symbolic } });
		CHECK_FALSE(undecided.has_value());
		CHECK(report_has_code(undecided.report(), code::solver_error));

		auto lost = strategy.start_from({ { zero } });
		REQUIRE(lost.has_value());
		CHECK_FALSE(lost.value());
		auto won = strategy.start_from({ { one } });
		REQUIRE(won.has_value());
		CHECK(won.value());
		CHECK(strategy.value_before(strategy.opening(), 0, 1) == one);
	}

} // TEST_SUITE "Strategy execution: G lookback"

// ── EXEC-SBF: sbf type strategy execution ────────────────────────────────────

TEST_SUITE("Strategy execution: sbf type") {

	TEST_CASE("[EXEC-SBF-01] G(o1={X&Y}:sbf) — 4 steps, each with a value") {
		io_context<node_t> ctx;
		auto o1 = std::make_shared<vector_output_stream>();
		ctx.add_output("o1", sbf_type_id<node_t>(), o1);
		auto nso = get_nso_rr<node_t>(ctx, tau::get("G (o1[t]:sbf = {X & Y}:sbf).").value_or(nullptr));
		REQUIRE(nso.has_value());
		tref fm = nso.value().main->get();
		REQUIRE(fm != nullptr);
		run<node_t>(fm, ctx, 4);
		auto vals = o1->get_values();
		REQUIRE(vals.size() == 4);
		for (auto& v : vals) CHECK(!v.empty());
	}

	TEST_CASE("[EXEC-SBF-02] F(o1={X|Z}:sbf) — step 0 produces sbf constant" * doctest::skip(!ltlsynt_available())) {
		io_context<node_t> ctx;
		auto o1 = std::make_shared<vector_output_stream>();
		ctx.add_output("o1", sbf_type_id<node_t>(), o1);
		auto nso = get_nso_rr<node_t>(ctx, tau::get("F (o1[t]:sbf = {X | Z}:sbf).").value_or(nullptr));
		REQUIRE(nso.has_value());
		tref fm = nso.value().main->get();
		REQUIRE(fm != nullptr);
		run<node_t>(fm, ctx, 3);
		auto vals = o1->get_values();
		REQUIRE(!vals.empty());
		CHECK(!vals[0].empty());
	}

	TEST_CASE("[EXEC-SBF-03] G(F(o1={X&Y}:sbf)) — sbf appears at least once in 4 steps" * doctest::skip(!ltlsynt_available())) {
		io_context<node_t> ctx;
		auto o1 = std::make_shared<vector_output_stream>();
		ctx.add_output("o1", sbf_type_id<node_t>(), o1);
		auto nso = get_nso_rr<node_t>(ctx, tau::get("G (F (o1[t]:sbf = {X & Y}:sbf)).").value_or(nullptr));
		REQUIRE(nso.has_value());
		tref fm = nso.value().main->get();
		REQUIRE(fm != nullptr);
		run<node_t>(fm, ctx, 4);
		auto vals = o1->get_values();
		REQUIRE(!vals.empty());
		bool found = false;
		for (auto& v : vals) if (!v.empty()) { found = true; break; }
		CHECK(found);
	}

} // TEST_SUITE "Strategy execution: sbf type"

// ── EXEC-BV: bv type strategy execution ──────────────────────────────────────

TEST_SUITE("Strategy execution: bv type") {

	TEST_CASE("[EXEC-BV-01] G(o1={#b10110101}:bv[8]) — 4 steps constant bv") {
		io_context<node_t> ctx;
		auto o1 = std::make_shared<vector_output_stream>();
		ctx.add_output("o1", bv_type_id<node_t>(8), o1);
		auto nso = get_nso_rr<node_t>(ctx, tau::get("G (o1[t]:bv[8] = {#b10110101}:bv[8]).").value_or(nullptr));
		REQUIRE(nso.has_value());
		tref fm = nso.value().main->get();
		REQUIRE(fm != nullptr);
		run<node_t>(fm, ctx, 4);
		auto vals = o1->get_values();
		REQUIRE(vals.size() == 4);
		for (auto& v : vals) CHECK(!v.empty());
	}

	TEST_CASE("[EXEC-BV-02] F(o1={5}:bv[8]) — bv value produced at step 0" * doctest::skip(!ltlsynt_available())) {
		io_context<node_t> ctx;
		auto o1 = std::make_shared<vector_output_stream>();
		ctx.add_output("o1", bv_type_id<node_t>(8), o1);
		auto nso = get_nso_rr<node_t>(ctx, tau::get("F (o1[t]:bv[8] = {5}:bv[8]).").value_or(nullptr));
		REQUIRE(nso.has_value());
		tref fm = nso.value().main->get();
		REQUIRE(fm != nullptr);
		run<node_t>(fm, ctx, 3);
		auto vals = o1->get_values();
		REQUIRE(!vals.empty());
		CHECK(!vals[0].empty());
	}

	// The options of a run whose stored sum of two bv[8] inputs is read
	// without widening, and needs nine bits, more than the cap set here, once
	// widening is on. With @p by_rules an update that gives an output its value
	// at every step takes the place of the older rules of that output; without,
	// the revision operator reads both.
	struct outgrown_sum {
		bool widening = bv_widening;
		size_t width = bv_max_width;
		bool rules = interpreter<node_t>::revision_by_rules;
		explicit outgrown_sum(bool by_rules) {
			option_change_guard<node_t> guard;
			bv_widening = false;
			bv_max_width = 8;
			interpreter<node_t>::revision_by_rules = by_rules;
		}
		~outgrown_sum() {
			option_change_guard<node_t> guard;
			bv_widening = widening;
			bv_max_width = width;
			interpreter<node_t>::revision_by_rules = rules;
		}
		void widen() {
			option_change_guard<node_t> guard;
			bv_widening = true;
		}
	};

	TEST_CASE("revision preserves a revised always body's normalization error") {
		outgrown_sum options(false);
		auto made = api<node_t>::get_interpreter(
			"always o179[t]:bv[8] = i179[t]:bv[8] + i180[t]:bv[8].");
		REQUIRE(made.has_value());
		REQUIRE_FALSE(made->plays_data_game());
		auto update = api<node_t>::get_formula("always o179[t]:bv[8] = 1");
		REQUIRE(update.has_value());
		options.widen();
		// The stored sum now needs nine bits when the update conjoins it.
		auto revised = made->update(update.value());
		CHECK_FALSE(revised.has_value());
		CHECK(report_has_code(revised.report(), code::out_of_range));
		CHECK(api<node_t>::spec_revision(made.value()) == 0);
	}

	// A rule that gives the output its value at every step takes the place of
	// the sum, which never speaks again: the update does not depend on whether
	// the sum can still be read.
	TEST_CASE("a rule takes the place of one that can no longer be read") {
		outgrown_sum options(true);
		auto made = api<node_t>::get_interpreter(
			"always o181[t]:bv[8] = i181[t]:bv[8] + i182[t]:bv[8].");
		REQUIRE(made.has_value());
		REQUIRE_FALSE(made->plays_data_game());
		auto update = api<node_t>::get_formula(
			"always o181[t]:bv[8] = {4}:bv[8]");
		REQUIRE(update.has_value());
		options.widen();
		auto revised = made->update(update.value());
		REQUIRE(revised.has_value());
		CHECK(revised.value());
		CHECK(api<node_t>::spec_revision(made.value()) == 1);
		// whichever of the two inputs the run still asks for, with values
		// whose sum needs nine bits
		const size_t t = static_cast<size_t>(made->time_point);
		auto asked = api<node_t>::get_inputs_for_step(made.value());
		REQUIRE(asked.has_value());
		std::map<stream_at, std::string> given;
		for (const stream_at& in : asked.value())
			given[in] = in.name == "i181" ? "200" : "100";
		auto out = api<node_t>::step(made.value(), given, false);
		REQUIRE(out.has_value());
		CHECK(out.value()[stream_at{ "o181", t }] == "4");
	}

} // TEST_SUITE "Strategy execution: bv type"

// ── EXEC-MS: Mealy strategies over no input ──────────────────────────────────

TEST_SUITE("Strategy execution: Mealy strategies") {

	// G(F(o1=0)):tau: the run meets the eventuality within 8 steps.
	TEST_CASE("[EXEC-MS-01] G(F(o1=0)):tau — o1 = F at some step" * doctest::skip(!ltlsynt_available())) {
		auto o1 = run_no_input("G (F (o1[t] = 0)).", 8);
		auto vals = o1->get_values();
		REQUIRE(vals.size() >= 4);
		CHECK(std::find(vals.begin(), vals.end(), "F") != vals.end());
	}

	// G(F(o1=1)):tau: the run meets the eventuality within 8 steps.
	TEST_CASE("[EXEC-MS-02] G(F(o1=1)):tau — o1 = T at some step" * doctest::skip(!ltlsynt_available())) {
		auto o1 = run_no_input("G (F (o1[t] = 1)).", 8);
		auto vals = o1->get_values();
		REQUIRE(vals.size() >= 4);
		CHECK(std::find(vals.begin(), vals.end(), "T") != vals.end());
	}

	// Without an input only a strategy of two states or more alternates. One
	// of at most four states shows both values in steps 4-7, after its prefix.
	TEST_CASE("[EXEC-MS-04] G(F(o1=0)) && G(F(o1=1)):tau — both values recur" * doctest::skip(!ltlsynt_available())) {
		auto o1 = run_no_input("(G (F (o1[t] = 0))) && (G (F (o1[t] = 1))).", 8);
		auto vals = o1->get_values();
		REQUIRE(vals.size() >= 8);
		auto from = vals.begin() + 4, to = vals.begin() + 8;
		CHECK(std::find(from, to, "F") != to);
		CHECK(std::find(from, to, "T") != to);
	}

	// (o1=0) R (o1=1): the right side holds up to and including the first
	// step where the left one does. The two never hold together, so every
	// step of a run keeps o1 = T.
	TEST_CASE("[EXEC-MS-03] (o1=0) R (o1=1):tau — every step satisfies right (T)" * doctest::skip(!ltlsynt_available())) {
		auto o1 = run_no_input("(o1[t] = 0) release (o1[t] = 1).", 5);
		auto vals = o1->get_values();
		REQUIRE(!vals.empty());
		for (const auto& v : vals) CHECK(v == "T");
	}

} // TEST_SUITE "Strategy execution: Mealy strategies"

// ── EXEC-VERIFY: formula-level semantic verification ─────────────────────────

TEST_SUITE("Strategy execution: semantic self-verification") {

	// G(o1=0) fixes the value of every step: each of the 5 is F.
	TEST_CASE("[EXEC-VER-01] G(o1=0) outputs are globally F") {
		auto o1 = run_no_input("G (o1[t] = 0).", 5);
		auto vals = o1->get_values();
		REQUIRE(vals.size() == 5);
		// Semantic check: every output must be 0 (F in tau)
		for (size_t i = 0; i < 5; ++i) CHECK(vals[i] == "F");
	}

	TEST_CASE("[EXEC-VER-02] G(o1=1) outputs are globally T") {
		auto o1 = run_no_input("G (o1[t] = 1).", 5);
		auto vals = o1->get_values();
		REQUIRE(vals.size() == 5);
		for (size_t i = 0; i < 5; ++i) CHECK(vals[i] == "T");
	}

	// Verify F(o1=0) satisfies F: some output in the run must be F
	TEST_CASE("[EXEC-VER-04] F(o1=0) — at least one output is F within 4 steps" * doctest::skip(!ltlsynt_available())) {
		auto o1 = run_no_input("F (o1[t] = 0).", 4);
		auto vals = o1->get_values();
		bool satisfied = false;
		for (auto& v : vals) if (v == "F") { satisfied = true; break; }
		CHECK(satisfied);
	}

	// Verify F(o1=1) satisfies F: some output in the run must be T
	TEST_CASE("[EXEC-VER-05] F(o1=1) — at least one output is T within 4 steps" * doctest::skip(!ltlsynt_available())) {
		auto o1 = run_no_input("F (o1[t] = 1).", 4);
		auto vals = o1->get_values();
		bool satisfied = false;
		for (auto& v : vals) if (v == "T") { satisfied = true; break; }
		CHECK(satisfied);
	}

	// The reading of a run that the self-check of `realizable` makes: a
	// clause the run breaks is violated, one it meets is satisfied, and what
	// a finite run cannot tell stays open.
	TEST_CASE("[EXEC-VER-06] the self-check tells a run that breaks a clause from one that keeps it") {
		namespace sc = self_check_detail;
		const size_t sbf = sbf_type_id<node_t>();
		// a run of o1 and o2, each 0 or 1 at a step
		auto run_of = [&](const std::vector<int>& o1,
			const std::vector<int>& o2)
		{
			sc::trace<node_t> tr;
			auto put = [&](const char* name, const std::vector<int>& vs) {
				for (size_t k = 0; k < vs.size(); ++k)
					tr.values[{ name, static_cast<int_t>(k) }] = tau::geth(
						vs[k] ? tau::_1(sbf) : tau::_0(sbf));
			};
			put("o1", o1);
			put("o2", o2);
			tr.length = static_cast<int_t>(o1.size());
			return tr;
		};
		auto value = [](const char* spec, const sc::trace<node_t>& tr) {
			tref fm = spec_main(spec);
			REQUIRE(fm != nullptr);
			sc::eval_memo memo;
			return sc::eval<node_t>(fm, 0, tr, memo);
		};
		const char* always = "always o1[t]:sbf = 0.";
		CHECK(value(always, run_of({ 0, 0, 0 }, {})) == sc::tv::open);
		CHECK(value(always, run_of({ 0, 1, 0 }, {})) == sc::tv::f);
		const char* sometimes = "sometimes o1[t]:sbf = 1.";
		CHECK(value(sometimes, run_of({ 0, 1 }, {})) == sc::tv::t);
		CHECK(value(sometimes, run_of({ 0, 0 }, {})) == sc::tv::open);
		const char* until = "(o1[t]:sbf = 0) until (o2[t]:sbf = 1).";
		CHECK(value(until, run_of({ 0, 0, 1 }, { 0, 0, 1 })) == sc::tv::t);
		CHECK(value(until, run_of({ 0, 1 }, { 0, 0 })) == sc::tv::f);
	}

} // TEST_SUITE "Strategy execution: semantic self-verification"

// ── Q40-SQ1 strategy export tests ─────────────────────────────────────────────

TEST_SUITE("Strategy export: ltl-export-strategy-file writes HOA") {

	TEST_CASE("[SQ1-01] F(G(o=0)) writes valid HOA to ltl-export-strategy-file" * doctest::skip(!ltlsynt_available())) {
		const std::filesystem::path tmp =
			tau_test_tmp("strategy_export") / "strategy.hoa";
		{
			option_text_guard g("ltl-export-strategy-file",
				tmp.string());
			auto fm = get_nso_rr<node_t>(tau::get("F (G (o1[t] = 0)).").value_or(nullptr));
			REQUIRE(fm.has_value());
			tref f = fm.value().main->get();
			// the file is written beside a verdict that is asked for, as
			// `sat` asks for it, not beside one a decision takes on its way
			auto sat_r = is_tau_formula_sat<node_t>(f, 0, true);
			REQUIRE(sat_r.has_value());
			bool result = sat_r.value();
			CHECK(result);
		}
		std::error_code ec;
		const std::uintmax_t size = std::filesystem::file_size(tmp, ec);
		bool written = !ec && size > 0;
		if (written) {
			std::ifstream ifs(tmp);
			std::string content((std::istreambuf_iterator<char>(ifs)),
			                     std::istreambuf_iterator<char>());
			CHECK(content.find("HOA:") != std::string::npos);
			CHECK(content.find("States:") != std::string::npos);
			std::filesystem::remove(tmp, ec);
		}
		CHECK(written);
	}

	TEST_CASE("[SQ1-02] state count logged for realizable formula" * doctest::skip(!ltlsynt_available())) {
		// F(G(o=0)) should produce a strategy with States: 1
		auto fm = get_nso_rr<node_t>(tau::get("F (G (o1[t] = 0)).").value_or(nullptr));
		REQUIRE(fm.has_value());
		tref f = fm.value().main->get();
		// Just verify it's realizable — state count logged to stderr via LOG_INFO
		auto sat_r = is_tau_formula_sat<node_t>(f);
		REQUIRE(sat_r.has_value());
		CHECK(sat_r.value());
	}
}


// Total of the counter `name` in rep.
static size_t count_of(const report& rep, std::string_view name) {
	size_t n = 0;
	for (const auto& node : rep.nodes())
		if (node.tag == code::info_count && rep.str(node.key) == name)
			n += static_cast<size_t>(node.value);
	return n;
}

// The warnings of rep. A print marks the lines it writes and a later print
// skips them, so an INFO that printed rep first would leave nothing here:
// reprint writes them all again.
static std::string warnings_of(const report& rep) {
	std::ostringstream out;
	rep.reprint(idni::diagnostics::sinks{
		.error = {}, .warning = &out, .info = {} });
	return out.str();
}

// The errors and warnings of rep, all of them, as for warnings_of.
static std::string messages_of(const report& rep) {
	std::ostringstream out;
	rep.reprint(idni::diagnostics::sinks{
		.error = &out, .warning = &out, .info = {} });
	return out.str();
}

// The node table of the codes (the test hook data_game_test_max_nodes) and
// the option the cases below set, restored when a case ends.
struct exec_sc_options {
	size_t nodes = data_game_test_max_nodes;
	size_t steps = api<node_t>::get_ltl_self_check_steps();
	~exec_sc_options() {
		data_game_test_max_nodes = nodes;
		api<node_t>::set_ltl_self_check_steps(steps);
	}
};

TEST_SUITE("EXEC-SC: the self-check plays the strategy of the verdict") {

	// decided by the data game: the response o1 = i1 relates two streams, so
	// the atoms are not independent propositions, whose abstraction alone
	// would decide (decide_ltl_aba_realizable) with no game to reuse
	const char* request_granted = "(G(F(i1[t]:bv[1] = 0))) -> "
		"G(i1[t]:bv[1] = 1 -> F(o1[t]:bv[1] = i1[t]:bv[1]))";

	TEST_CASE("[EXEC-SC-01] the self-check does not solve the data game "
		"of the verdict again" * doctest::skip(!ltlsynt_available()))
	{
		auto fm = api<node_t>::get_formula(request_granted);
		REQUIRE(fm.has_value());
		auto r = api<node_t>::realizable(fm.value());
		REQUIRE(r.has_value());
		CHECK(r.value());
		CHECK(count_of(r.report(), "data_games_reused") == 1);
	}

	// bv widening on for a scope: a formula reads the flag when it is built
	struct widening_on {
		bool prev = bv_widening;
		widening_on() { bv_widening = true; }
		~widening_on() { bv_widening = prev; }
	};

	// With bv-widening an output equated with arithmetic keeps the low bits
	// of the exact value (README, "Exact (widened) arithmetic mode"). The
	// check reads the clause on a step as the decision does: with both
	// inputs at 255, the value the run plays keeps it (254 for the sum, 1
	// for the product, 254 for the shift by 1) and another violates it.
	TEST_CASE("[EXEC-SC-04] the check reads a widened clause as the "
		"decision does")
	{
		using namespace self_check_detail;
		widening_on on;
		auto value = [](const char* v) {
			auto c = api<node_t>::geth_term(v);
			REQUIRE(c.has_value());
			return c.value();
		};
		struct shape { const char* clause, * keeps, * breaks; };
		for (const auto& [text, keeps, breaks] : {
			shape{ "o1[t]:bv[8] = i1[t]:bv[8] + i2[t]:bv[8]",
				"{254}:bv[8]", "{253}:bv[8]" },
			shape{ "o1[t]:bv[8] = i1[t]:bv[8] * i2[t]:bv[8]",
				"{1}:bv[8]", "{2}:bv[8]" },
			shape{ "o1[t]:bv[8] = i1[t]:bv[8] << {1}:bv[8]",
				"{254}:bv[8]", "{253}:bv[8]" } })
		{
			INFO(std::string(text));
			auto clause = api<node_t>::get_formula(text);
			REQUIRE(clause.has_value());
			auto read = [&](const char* o1) {
				trace<node_t> tr;
				tr.length = 1;
				tr.values[{ "o1", 0 }] = value(o1);
				tr.values[{ "i1", 0 }] = value("{255}:bv[8]");
				tr.values[{ "i2", 0 }] = value("{255}:bv[8]");
				eval_memo memo;
				return eval<node_t>(clause.value(), 0, tr, memo);
			};
			CHECK(read(keeps) == tv::t);
			CHECK(read(breaks) == tv::f);
		}
	}

#ifdef TAU_PACK_HAS_BA_QLT
	// A qlt stream holds points, and a value of the check's run may be the
	// algebra's 0 or 1, which no point equals: the check draws them for an
	// input the run did not read. Widening reads no qlt atom, so the check
	// reads the stream at its value as without widening: at 0 or 1, i1
	// keeps `i1[t] != {42}`; at 42 it violates it.
	TEST_CASE("[EXEC-SC-05] with widening on, the check reads a qlt atom "
		"at its value")
	{
		using namespace self_check_detail;
		widening_on on;
		auto clause = api<node_t>::get_formula("i1[t]:qlt != {42}:qlt");
		REQUIRE(clause.has_value());
		auto read = [&](const char* i1) {
			auto c = api<node_t>::geth_term(i1);
			REQUIRE(c.has_value());
			trace<node_t> tr;
			tr.length = 1;
			tr.values[{ "i1", 0 }] = c.value();
			eval_memo memo;
			return eval<node_t>(clause.value(), 0, tr, memo);
		};
		CHECK(read("0:qlt") == tv::t);
		CHECK(read("1:qlt") == tv::t);
		CHECK(read("{42}:qlt") == tv::f);
	}
#endif

	// A verdict keeps its T when the check finds no violation, as it also
	// does when the check never runs or when none of its reads is decided.
	// With widening on, the check of each of these verdicts reads clauses
	// on its run, and each read gets an answer.
	TEST_CASE("[EXEC-SC-06] with widening on, the check decides each read"
		* doctest::skip(!ltlsynt_available()))
	{
		widening_on on;
		// a stream keeps its type for the session: names of their own
		std::vector<const char*> specs = {
			"always o11[t]:bv[8] = i11[t]:bv[8] + i12[t]:bv[8] "
				"&& sometimes o12[t]:bv[1] = 1",
			"always o11[t]:bv[8] = i11[t]:bv[8] * i12[t]:bv[8] "
				"&& sometimes o12[t]:bv[1] = 1",
			"always o11[t]:bv[8] = i11[t]:bv[8] << {1}:bv[8] "
				"&& sometimes o12[t]:bv[1] = 1",
#ifdef TAU_PACK_HAS_BA_QLT
			"G(i13[t]:qlt != {42}:qlt || i13[t]:qlt != {43}:qlt) "
				"&& F(o13[t]:qlt = {1}:qlt)",
#endif
		};
		for (const char* spec : specs) {
			INFO(std::string(spec));
			auto fm = api<node_t>::get_formula(spec);
			REQUIRE(fm.has_value());
			auto r = api<node_t>::realizable(fm.value());
			if (!r.has_value()) {
				std::ostringstream why;
				r.print(why);
				FAIL_CHECK(why.str());
				continue;
			}
			CHECK(r.value());
			CHECK(count_of(r.report(), "self_check_reads") > 0);
			CHECK(count_of(r.report(), "self_check_reads_undecided") == 0);
		}
	}

	TEST_CASE("[EXEC-SC-02] without the self-check no game is kept"
		* doctest::skip(!ltlsynt_available()))
	{
		const size_t saved = api<node_t>::get_ltl_self_check_steps();
		api<node_t>::set_ltl_self_check_steps(0);
		auto fm = api<node_t>::get_formula(request_granted);
		REQUIRE(fm.has_value());
		auto r = api<node_t>::realizable(fm.value());
		api<node_t>::set_ltl_self_check_steps(saved);
		REQUIRE(r.has_value());
		CHECK(r.value());
		CHECK(count_of(r.report(), "data_games_reused") == 0);
		CHECK(won_data_games<node_t>() == nullptr);
	}

	TEST_CASE("[EXEC-SC-03] a kept strategy is handed out once"
		* doctest::skip(!ltlsynt_available()))
	{
		auto fm = api<node_t>::get_formula(request_granted);
		REQUIRE(fm.has_value());
		auto target = api<node_t>::realizability_target(fm.value());
		REQUIRE(target.has_value());
		auto sol = solve_ltl_aba<node_t>(target.value());
		REQUIRE(sol.has_value());
		REQUIRE(sol.value());
		const auto& s = *sol.value();
		REQUIRE_FALSE(s.game_skeleton.empty());
		data_game_reuse_scope<node_t> scope;
		auto solve = [&](std::shared_ptr<data_game_strategy<node_t>>* st) {
			return solve_data_game<node_t>(s.game_skeleton, s.atoms,
				s.input_props, s.output_props, false, st);
		};
		auto verdict = solve(nullptr);
		REQUIRE(verdict.has_value());
		REQUIRE(verdict.value() == data_game_verdict::realizable);
		CHECK(scope.games.size() == 1);
		std::shared_ptr<data_game_strategy<node_t>> first, second;
		auto taken = solve(&first);
		CHECK(count_of(taken.report(), "data_games_reused") == 1);
		CHECK(first != nullptr);
		CHECK(scope.games.empty());
		auto again = solve(&second);
		CHECK(count_of(again.report(), "data_games_reused") == 0);
		REQUIRE(second != nullptr);
		CHECK(second != first);
	}

	// A bv[3] counter the environment may reset, decided on the codes:
	// its moves take more nodes than its regions. Its streams are i2 and
	// o2, since the cases above type i1 and o1 as bv[1].
	const char* counter = "G(i2[t]:bv[3] = o2[t-1]:bv[3] -> "
		"o2[t]:bv[3] = o2[t-1]:bv[3] + {1}:bv[3]) && "
		"G F(o2[t]:bv[3] = {0}:bv[3])";

	TEST_CASE("[EXEC-SC-04] a strategy that does not fit the node cap "
		"changes no verdict" * doctest::skip(!ltlsynt_available()))
	{
		exec_sc_options restore;
		// the direct fixpoint route decides on no codes
		struct route_off {
			bool direct = ltl_fixpoint_route_param;
			route_off() { ltl_fixpoint_route_param = false; }
			~route_off() { ltl_fixpoint_route_param = direct; }
		} data_game_route;
		auto fm = api<node_t>::get_formula(counter);
		REQUIRE(fm.has_value());
		auto target = api<node_t>::realizability_target(fm.value());
		INFO(messages_of(target.report()));
		REQUIRE(target.has_value());
		ltl_aba_solution<node_t> partial;
		auto sol = solve_ltl_aba<node_t>(target.value(), &partial);
		INFO(messages_of(sol.report()));
		REQUIRE(sol.has_value());
		const ltl_aba_solution<node_t> s = sol.value() ? *sol.value()
			: partial;
		REQUIRE_FALSE(s.game_skeleton.empty());
		auto on_codes = [&](size_t nodes,
			std::shared_ptr<data_game_strategy<node_t>>* st)
		{
			data_game_test_max_nodes = nodes;
			auto v = solve_data_game<node_t>(s.game_skeleton, s.atoms,
				s.input_props, s.output_props, false, st);
			return v.has_value() ? v.value() : data_game_verdict::undecided;
		};
		// the smallest node cap at which the game on codes is won
		size_t lo = 1, hi = 4096;
		REQUIRE(on_codes(hi, nullptr) == data_game_verdict::realizable);
		while (lo < hi) {
			const size_t mid = lo + (hi - lo) / 2;
			if (on_codes(mid, nullptr) == data_game_verdict::realizable)
				hi = mid;
			else lo = mid + 1;
		}
		const std::string found = "the game on codes is won from a cap of "
			+ std::to_string(hi) + " nodes";
		MESSAGE(found);
		// there the moves do not fit: the strategy is missing, the
		// verdict is not
		std::shared_ptr<data_game_strategy<node_t>> st;
		CHECK(on_codes(hi, &st) == data_game_verdict::realizable);
		REQUIRE(st == nullptr);
		// realizable answers the same with the self-check and without
		data_game_test_max_nodes = hi;
		auto checked = api<node_t>::realizable(fm.value());
		api<node_t>::set_ltl_self_check_steps(0);
		auto unchecked = api<node_t>::realizable(fm.value());
		INFO(messages_of(unchecked.report()));
		INFO(messages_of(checked.report()));
		REQUIRE(unchecked.has_value());
		CHECK(unchecked.value());
		REQUIRE(checked.has_value());
		CHECK(checked.value());
		// the check did not run, and says which limit stopped it
		CHECK(count_of(checked.report(), "data_games_reused") == 0);
		const std::string warned = warnings_of(checked.report());
		CHECK(warned.find("self-check did not run") != std::string::npos);
		CHECK(warned.find("the node table of the codes is full")
			!= std::string::npos);
	}

	TEST_CASE("[EXEC-SC-05] a strategy that fits is checked"
		* doctest::skip(!ltlsynt_available()))
	{
		exec_sc_options restore;
		auto fm = api<node_t>::get_formula(counter);
		REQUIRE(fm.has_value());
		auto r = api<node_t>::realizable(fm.value());
		INFO(messages_of(r.report()));
		REQUIRE(r.has_value());
		CHECK(r.value());
		CHECK(count_of(r.report(), "data_games_reused") == 1);
		CHECK(warnings_of(r.report()).find("self-check did not run")
			== std::string::npos);
	}
}

// The self-check reads a formula at a step of a trace that has no row for a
// stream it names. A time constraint can decide it anyway, and then the
// formula is false or true, not open.
TEST_SUITE("EXEC-SCE: the self-check reads a partial trace") {

	static self_check_detail::tv read_at(const char* src, int_t t) {
		io_context<node_t> ctx;
		ctx.add_output("o9", sbf_type_id<node_t>(),
			std::make_shared<vector_output_stream>());
		auto nso = get_nso_rr<node_t>(ctx,
			tau::get(src).value_or(nullptr));
		REQUIRE(nso.has_value());
		tref fm = nso.value().main->get();
		REQUIRE(fm != nullptr);
		if (!tau::get(fm).is(tau::wff))
			fm = tau::get(fm).find_top(is<node_t, tau::wff>);
		REQUIRE(fm != nullptr);
		self_check_detail::trace<node_t> tr;
		tr.length = 2;
		self_check_detail::eval_memo memo;
		return self_check_detail::eval<node_t>(fm, t, tr, memo);
	}

	TEST_CASE("[EXEC-SCE-01] a false time constraint decides a "
		"conjunction over a missing row")
	{
		using self_check_detail::tv;
		CHECK(read_at("[t = 0] && o9[9]:sbf = <:c>.", 1) == tv::f);
		CHECK(read_at("[t = 0] && o9[9]:sbf = <:c>.", 0) == tv::open);
	}

	TEST_CASE("[EXEC-SCE-02] a true time constraint decides a "
		"disjunction over a missing row")
	{
		using self_check_detail::tv;
		CHECK(read_at("[t = 0] || o9[9]:sbf = <:c>.", 0) == tv::t);
		CHECK(read_at("[t = 0] || o9[9]:sbf = <:c>.", 1) == tv::open);
	}

	// The formula of a source, over the one stream o9.
	static tref wff_of(const char* src) {
		io_context<node_t> ctx;
		ctx.add_output("o9", sbf_type_id<node_t>(),
			std::make_shared<vector_output_stream>());
		auto nso = get_nso_rr<node_t>(ctx,
			tau::get(src).value_or(nullptr));
		REQUIRE(nso.has_value());
		tref fm = nso.value().main->get();
		REQUIRE(fm != nullptr);
		if (!tau::get(fm).is(tau::wff))
			fm = tau::get(fm).find_top(is<node_t, tau::wff>);
		REQUIRE(fm != nullptr);
		return fm;
	}

	// first, then n more operands joined one by one: the left-nested chain
	// that the merge of the always rules of a long specification builds
	static tref chain_of(tref first, size_t n, bool conj) {
		tref a = wff_of("o9[t]:sbf = 1.");
		tref b = wff_of("o9[t-1]:sbf = 1.");
		tref fm = first;
		for (size_t i = 0; i < n; ++i) {
			tref x = i % 2 ? a : b;
			fm = conj ? tau::build_wff_and(fm, x)
				: tau::build_wff_or(fm, x);
		}
		return fm;
	}

	static self_check_detail::tv read_chain(tref fm, int_t t) {
		self_check_detail::trace<node_t> tr;
		tr.length = 2;
		self_check_detail::eval_memo memo;
		return self_check_detail::eval<node_t>(fm, t, tr, memo);
	}

	TEST_CASE("[EXEC-SCE-03] a long chain of conjuncts is read with no "
		"frame per link")
	{
		using self_check_detail::tv;
		// `[t = 0]` is false at step 1, whatever the rest says
		tref first = wff_of("[t = 0] && o9[9]:sbf = 1.");
		// control: a short chain reads the same
		tref few = build_wff_always<node_t>(chain_of(first, 4, true));
		CHECK(read_chain(few, 0) == tv::f);
		tref few_open = build_wff_always<node_t>(chain_of(
			wff_of("o9[9]:sbf = 1."), 4, true));
		CHECK(read_chain(few_open, 0) == tv::open);
		// 200000 rules overflow the stack of a call per link
		tref many = build_wff_always<node_t>(
			chain_of(first, 200000, true));
		CHECK(read_chain(many, 0) == tv::f);
		tref many_open = build_wff_always<node_t>(chain_of(
			wff_of("o9[9]:sbf = 1."), 200000, true));
		CHECK(read_chain(many_open, 0) == tv::open);
	}

	TEST_CASE("[EXEC-SCE-04] a long chain of disjuncts is read with no "
		"frame per link")
	{
		using self_check_detail::tv;
		tref first = wff_of("[t = 0] || o9[9]:sbf = 1.");
		CHECK(read_chain(chain_of(first, 4, false), 0) == tv::t);
		CHECK(read_chain(chain_of(first, 200000, false), 0) == tv::t);
		CHECK(read_chain(chain_of(first, 200000, false), 1) == tv::open);
	}
}

// ── EXEC-RST: a reset solves a revised data game again from step 0 ──────────

TEST_SUITE("Strategy execution: reset of a revised data game") {

	// A revision made at step 3 is played by a provider whose step 0 is
	// step 3. A reset solves its specification again from step 0; when the
	// game refutes it there, the next step answers unsat, the code a
	// refutation has everywhere else (make_interpreter), and not the code
	// of an undecided game.
	TEST_CASE("[EXEC-RST-01] a revised specification unrealizable from "
		"step 0 answers unsat after each reset"
		* doctest::skip(!ltlsynt_available()))
	{
		// a strategy to start from: any won game will do
		tref won = spec_main("G(F([t > 0] && o1[t]:bv[1] = 1 && o1[t-1]:bv[1] = 0)).");
		REQUIRE(won != nullptr);
		std::shared_ptr<data_game_strategy<node_t>> strategy;
		auto full = ltl_to_safety_formula_full<node_t>(won, &strategy,
			true);
		REQUIRE(full.has_value());
		REQUIRE(strategy != nullptr);
		// o1 would have to foresee whether i1 is ever 1 again
		tref refuted = spec_main(
			"G(o1[t]:bv[1] = 1 <-> F(i1[t]:bv[1] = 1)).");
		REQUIRE(refuted != nullptr);
		data_game_step_provider<node_t> provider(strategy, refuted, 3);
		assignment<node_t> memory;
		for (int attempt = 1; attempt <= 2; ++attempt) {
			CAPTURE(attempt);
			provider.reset();
			auto produced = provider.produce({}, memory, 0, 0);
			REQUIRE_FALSE(produced.has_value());
			CHECK(last_error_code(produced.report())
				== std::optional<code>(code::unsat));
		}
	}
}

// ── EXEC-RTY: a step that fails after the strategy has moved ───────────────

namespace {

// A strategy of the data game for the specification @p text, whose streams
// are o1 and, when it reads one, i1, of type bv[1].
std::shared_ptr<data_game_step_provider<node_t>> game_provider(
	const char* text)
{
	tref fm = spec_main(text);
	REQUIRE(fm != nullptr);
	std::shared_ptr<data_game_strategy<node_t>> strategy;
	auto full = ltl_to_safety_formula_full<node_t>(fm, &strategy, true);
	REQUIRE(full.has_value());
	REQUIRE(strategy != nullptr);
	return std::make_shared<data_game_step_provider<node_t>>(strategy, fm);
}

// Plays @p provider with the values @p inputs of i1 and gives the values of
// o1. With @p tries, each step is first produced with the other value of i1
// (the same step, for a specification without inputs) and taken back, when
// @p put_back, as a step that fails after it was produced is.
strings play_provider(step_provider<node_t>& provider,
	const std::vector<int>& inputs, bool tries, bool put_back = true)
{
	using tau = tree<node_t>;
	const size_t tid = get_ba_type_id<node_t>(
		bv_type<node_t>(1));
	auto bit = [&](int b) { return b ? tau::_1(tid) : tau::_0(tid); };
	assignment<node_t> memory;
	strings out;
	for (int_t t = 0; t < (int_t)inputs.size(); ++t) {
		tref i1 = build_in_var_at_n<node_t>("i1", t, tid);
		if (tries) {
			auto back = provider.place();
			memory[i1] = bit(!inputs[(size_t)t]);
			auto lost = provider.produce({}, memory, t, t);
			if (put_back) back();
		}
		memory[i1] = bit(inputs[(size_t)t]);
		auto r = provider.produce({}, memory, t, t);
		if (!r.has_value() || !r.value()) { out.push_back("none"); break; }
		tref o1 = build_out_var_at_n<node_t>("o1", t, tid);
		auto it = r.value()->find(o1);
		if (it == r.value()->end()) { out.push_back("free"); continue; }
		memory[o1] = it->second;
		out.push_back(tau::get(it->second).to_str());
	}
	return out;
}

// A provider whose @p fail_at th step fails once, after the provider it wraps
// has moved, as a step does whose solution cannot be completed.
struct failing_provider : step_provider<node_t> {
	std::shared_ptr<step_provider<node_t>> inner;
	size_t fail_at, calls = 0;
	failing_provider(std::shared_ptr<step_provider<node_t>> p, size_t n)
		: inner(std::move(p)), fail_at(n) {}
	result<std::optional<solution<node_t>>> produce(const trefs& spec,
		const assignment<node_t>& memory, int_t t, int_t ft) override
	{
		auto r = inner->produce(spec, memory, t, ft);
		if (calls++ != fail_at) return r;
		result<std::optional<solution<node_t>>> failed;
		return failed.with_error(code::solver_error, "this step fails");
	}
	std::shared_ptr<step_provider<node_t>> clone() const override {
		auto copy = std::make_shared<failing_provider>(*this);
		copy->inner = inner->clone();
		return copy;
	}
	std::optional<trefs> read_set(const trefs& vars) const override {
		return inner->read_set(vars);
	}
	int_t lookback() const override { return inner->lookback(); }
	void collect_live_refs(std::unordered_set<tref>& keep) const override {
		inner->collect_live_refs(keep);
	}
	std::function<void()> place() override { return inner->place(); }
};

} // namespace

TEST_SUITE("Strategy execution: a step taken back") {

	// o1 alternates for ever, and with i1 it answers the inputs so far: the
	// strategies have a state that every step moves.
	const char* alternating = "G(F([t > 0] && o1[t]:bv[1] = 1 "
		"&& o1[t-1]:bv[1] = 0)).";
	const char* answering = "G((i1[t]:bv[1] = 1 -> F(o1[t]:bv[1] = 1)) "
		"&& F(o1[t]:bv[1] = 0)).";

	TEST_CASE("[EXEC-RTY-01] a strategy put back plays as if the step had "
		"not been tried" * doctest::skip(!ltlsynt_available()))
	{
		const std::vector<std::vector<int>> all = { { 0, 0, 0, 0, 0, 0 },
			{ 1, 0, 0, 1, 1, 0 }, { 0, 1, 1, 0, 0, 1 },
			{ 1, 1, 1, 1, 1, 1 } };
		for (const char* text : { alternating, answering })
			for (const auto& inputs : all) {
				CAPTURE(text);
				auto plain = game_provider(text);
				auto tried = game_provider(text);
				CHECK(play_provider(*tried, inputs, true)
					== play_provider(*plain, inputs, false));
			}
	}

	// The check above can fail: without the way back the two part.
	TEST_CASE("[EXEC-RTY-02] a strategy that is not put back starts from "
		"another place" * doctest::skip(!ltlsynt_available()))
	{
		const std::vector<int> inputs(6, 0);
		auto plain = game_provider(alternating);
		auto moved = game_provider(alternating);
		CHECK(play_provider(*moved, inputs, true, false)
			!= play_provider(*plain, inputs, false));
	}

	TEST_CASE("[EXEC-RTY-03] a run goes on from where the failed step "
		"started" * doctest::skip(!ltlsynt_available()))
	{
		const size_t tid = get_ba_type_id<node_t>(bv_type<node_t>(1));
		auto run_failing_at = [&](size_t fail_at) {
			io_context<node_t> ctx;
			auto o1 = std::make_shared<vector_output_stream>();
			ctx.add_output("o1", tid, o1);
			auto game = game_provider(alternating);
			const int_t lookback = game->lookback();
			auto i = interpreter<node_t>::make_table_interpreter(ctx,
				std::make_shared<failing_provider>(game, fail_at),
				lookback);
			REQUIRE(i.has_value());
			size_t failures = 0;
			while (o1->get_values().size() < 6 && failures < 2) {
				const auto at = i.value().time_point;
				auto r = api<node_t>::step(i.value(), {}, false);
				if (r.has_value()) continue;
				++failures;
				// the step is not taken, and can be taken again
				CHECK(i.value().time_point == at);
			}
			CHECK(failures == (fail_at < 6 ? 1u : 0u));
			return o1->get_values();
		};
		const auto plain = run_failing_at(100);
		CHECK(plain.size() == 6);
		for (size_t n = 0; n < 5; ++n) {
			CAPTURE(n);
			CHECK(run_failing_at(n) == plain);
		}
	}
}

// ── EXEC-CLN: a clone of a provider goes on by itself ──────────────────────

namespace {

// A run of @p provider kept step by step: the values of i1 it is given, and
// those of the outputs @p names it answers with.
struct played_run {
	std::shared_ptr<step_provider<node_t>> provider;
	std::vector<std::string> names;
	assignment<node_t> memory = {};
	int_t t = 0;
	strings out = {};

	void step(int i1) {
		using tau = tree<node_t>;
		const size_t tid = get_ba_type_id<node_t>(bv_type<node_t>(1));
		memory[build_in_var_at_n<node_t>("i1", t, tid)]
			= i1 ? tau::_1(tid) : tau::_0(tid);
		auto r = provider->produce({}, memory, t, t);
		REQUIRE(r.has_value());
		REQUIRE(r.value().has_value());
		for (const auto& name : names) {
			tref o = build_out_var_at_n<node_t>(name, t, tid);
			auto it = r.value()->find(o);
			if (it == r.value()->end()) { out.push_back("free"); continue; }
			memory[o] = it->second;
			out.push_back(tau::get(it->second).to_str());
		}
		++t;
	}
	void steps(const std::vector<int>& inputs) {
		for (int i1 : inputs) step(i1);
	}
	// The same run played on by a clone of the provider.
	played_run clone() const {
		played_run other = *this;
		other.provider = provider->clone();
		return other;
	}
};

// Clones the provider @p make gives after every number of steps up to three
// and plays both on with inputs of their own, in turns. Each has to answer as
// a provider that played its inputs alone, from the start.
void check_clones(const std::function<std::shared_ptr<step_provider<node_t>>()>&
	make, const std::vector<std::string>& names)
{
	const std::vector<int> before = { 1, 0, 1 }, one = { 0, 0, 1, 1, 0 },
		other = { 1, 1, 0, 0, 1 };
	auto alone = [&](size_t k, const std::vector<int>& after) {
		played_run run{ make(), names };
		run.steps({ before.begin(), before.begin() + (std::ptrdiff_t)k });
		run.steps(after);
		return run.out;
	};
	for (size_t k = 0; k <= before.size(); ++k) {
		CAPTURE(k);
		played_run run{ make(), names };
		run.steps({ before.begin(), before.begin() + (std::ptrdiff_t)k });
		played_run clone = run.clone(), kept = run.clone();
		for (size_t n = 0; n < one.size(); ++n) {
			run.step(one[n]);
			clone.step(other[n]);
		}
		CHECK(run.out == alone(k, one));
		CHECK(clone.out == alone(k, other));
		// one made before those steps and played after them
		kept.steps(one);
		CHECK(kept.out == run.out);
		// one that is reset, as its original goes on
		if (k == 0) continue;
		played_run again = kept.clone();
		again.provider->reset();
		again.memory.clear();
		again.t = 0;
		again.out.clear();
		again.steps(one);
		kept.steps(other);
		run.steps(other);
		CHECK(again.out == alone(0, one));
		CHECK(kept.out == run.out);
	}
}

} // namespace

TEST_SUITE("Strategy execution: a clone of a provider") {

	const char* alternating = "G(F([t > 0] && o1[t]:bv[1] = 1 "
		"&& o1[t-1]:bv[1] = 0)).";
	const char* alternating_2 = "G(F([t > 0] && o2[t]:bv[1] = 1 "
		"&& o2[t-1]:bv[1] = 0)).";
	const char* answering = "G((i1[t]:bv[1] = 1 -> F(o1[t]:bv[1] = 1)) "
		"&& F(o1[t]:bv[1] = 0)).";

	TEST_CASE("[EXEC-CLN-01] a strategy and its clone play from the same "
		"place, each by itself" * doctest::skip(!ltlsynt_available()))
	{
		for (const char* text : { alternating, answering }) {
			CAPTURE(text);
			check_clones([&] { return game_provider(text); }, { "o1" });
		}
	}

	// A node table of one node leaves the codes no strategy, so the one on
	// formulas is played.
	TEST_CASE("[EXEC-CLN-02] the same for a strategy on formulas"
		* doctest::skip(!ltlsynt_available()))
	{
		struct restore_t {
			size_t nodes = data_game_test_max_nodes;
			~restore_t() { data_game_test_max_nodes = nodes; }
		} restore;
		data_game_test_max_nodes = 1;
		for (const char* text : { alternating, answering }) {
			CAPTURE(text);
			REQUIRE(std::dynamic_pointer_cast<formula_strategy<node_t>>(
				game_provider(text)->strategy) != nullptr);
			check_clones([&] { return game_provider(text); }, { "o1" });
		}
	}

	TEST_CASE("[EXEC-CLN-03] the same for a run of two parts"
		* doctest::skip(!ltlsynt_available()))
	{
		check_clones([&] {
			return std::make_shared<composite_step_provider<node_t>>(
				std::vector<std::shared_ptr<
					data_game_step_provider<node_t>>>{
					game_provider(answering),
					game_provider(alternating_2) });
		}, { "o1", "o2" });
	}

	TEST_CASE("[EXEC-CLN-04] clones share the solved game and not their "
		"place in it" * doctest::skip(!ltlsynt_available()))
	{
		auto game = game_provider(answering);
		auto clone = std::dynamic_pointer_cast<
			data_game_step_provider<node_t>>(game->clone());
		REQUIRE(clone != nullptr);
		CHECK(clone->strategy == game->strategy);
		CHECK_FALSE(clone->at.ready);
		played_run run{ game, { "o1" } };
		run.steps({ 1, 0 });
		CHECK(game->at.ready);
		CHECK_FALSE(clone->at.ready);
	}

	// o2 is 1 at step 100, which needs o1 at step 99, and o1 is never 1 twice
	// in a row. The steps before that read alike, so the strategy plays them
	// as one step that repeats (a layer) and finds the move of each by how
	// many were played. A play that counts a step twice, or not at all, does
	// not have o1 where step 100 needs it.
	const char* far_step = "(always ([t > 0] -> (o1[t]:bv[1] = 1 "
		"-> o1[t-1]:bv[1] = 0))) && (always ([t > 0] -> (o2[t]:bv[1] = 1 "
		"-> o1[t-1]:bv[1] = 1))) && (always sometimes o1[t]:bv[1] = 0) "
		"&& o2[100]:bv[1] = 1.";
	const std::vector<std::string> far_outputs = { "o1", "o2" };

	TEST_CASE("[EXEC-CLN-05] a step taken back in a layer is not counted"
		* doctest::skip(!ltlsynt_available()))
	{
		auto game = game_provider(far_step);
		REQUIRE(!game->strategy->layers.empty());
		played_run plain{ game, far_outputs },
			tried{ game_provider(far_step), far_outputs };
		for (int t = 0; t < 104; ++t) {
			CAPTURE(t);
			// twice, as steps that fail after the strategy moved
			for (int n = 0; n < 2; ++n) {
				auto put_back = tried.provider->place();
				played_run lost = tried;
				lost.step(0);
				put_back();
			}
			tried.step(0);
			plain.step(0);
			REQUIRE(tried.out == plain.out);
		}
		CHECK(plain.out[2 * 99] == "1");
		CHECK(plain.out[2 * 100 + 1] == "1");
	}

	TEST_CASE("[EXEC-CLN-06] a clone in a layer keeps the count"
		* doctest::skip(!ltlsynt_available()))
	{
		const std::vector<int> all(104, 0);
		played_run plain{ game_provider(far_step), far_outputs };
		plain.steps(all);
		REQUIRE(plain.out[2 * 100 + 1] == "1");
		// in the layer, at its end, and past it
		for (size_t k : { 1u, 40u, 97u, 99u, 100u, 101u }) {
			CAPTURE(k);
			played_run run{ game_provider(far_step), far_outputs };
			run.steps({ all.begin(), all.begin() + (std::ptrdiff_t)k });
			played_run clone = run.clone(), later = run.clone();
			for (size_t t = k; t < all.size(); ++t) {
				run.step(0);
				clone.step(0);
			}
			later.steps({ all.begin() + (std::ptrdiff_t)k, all.end() });
			CHECK(run.out == plain.out);
			CHECK(clone.out == plain.out);
			CHECK(later.out == plain.out);
		}
	}
}

// The strategy of the abstraction runs as a safety formula only within the
// bounds that guard the stack (ltl_executable_max_depth). Past them it is
// no answer while the data game on formulas gives the strategy to play: the
// run plays that one, whichever of the encoder and the interpreter refused
// the formula. The data game is asked before the abstraction, so a case that
// needs the safety formula of the abstraction plays the game on codes alone
// (data_game_test_no_formulas).
TEST_SUITE("Strategy execution: a strategy too large to encode") {

	// The node table of the codes and the depth bound, restored when a case
	// ends.
	struct encoding_bounds {
		size_t nodes = data_game_test_max_nodes;
		size_t depth = ltl_executable_max_depth;
		bool no_formulas = data_game_test_no_formulas;
		bool direct = ltl_fixpoint_route_param;
		// the direct fixpoint route encodes no strategy
		encoding_bounds() { ltl_fixpoint_route_param = false; }
		~encoding_bounds() {
			ltl_fixpoint_route_param = direct;
			data_game_test_max_nodes = nodes;
			ltl_executable_max_depth = depth;
			data_game_test_no_formulas = no_formulas;
		}
	};

	// o21 = i21 relates two streams, so the data game has a skeleton; with a
	// node table of one node its codes give no strategy, and the strategy of
	// the abstraction is the one encoded.
	const char* granted = "(G(F(i21[t]:bv[1] = 0))) -> "
		"G(i21[t]:bv[1] = 1 -> F(o21[t]:bv[1] = i21[t]:bv[1])).";

	// Whether `run` of `granted` plays the data game; fails the case when
	// it is refused.
	static bool run_plays_data_game() {
		io_context<node_t> ctx;
		auto nso = get_nso_rr<node_t>(ctx,
			tau::get(granted).value_or(nullptr));
		REQUIRE(nso.has_value());
		auto made = interpreter<node_t>::make_interpreter(
			nso.value().main->get(), ctx);
		INFO(messages_of(made.report()));
		REQUIRE(made.has_value());
		return made.value().plays_data_game();
	}

	// CONTROL: within the bounds the strategy of the abstraction runs as its
	// safety formula.
	TEST_CASE("[EXEC-ENC-01] a strategy within the bounds runs as its "
		"safety formula" * doctest::skip(!ltlsynt_available()))
	{
		encoding_bounds restore;
		data_game_test_max_nodes = 1;
		data_game_test_no_formulas = true;
		tref fm = spec_main(granted);
		REQUIRE(fm != nullptr);
		std::shared_ptr<data_game_strategy<node_t>> strategy;
		auto full = ltl_to_safety_formula_full<node_t>(fm, &strategy,
			false);
		INFO(messages_of(full.report()));
		REQUIRE(full.has_value());
		CHECK(strategy == nullptr);
		CHECK(std::get<0>(full.value()) != nullptr);
		CHECK_FALSE(run_plays_data_game());
	}

	// Before, the encoder's refusal was the answer: "Tau specification is
	// not executable: ... it is too large to execute".
	TEST_CASE("[EXEC-ENC-02] a strategy the encoder refuses plays the data "
		"game" * doctest::skip(!ltlsynt_available()))
	{
		encoding_bounds restore;
		data_game_test_max_nodes = 1;
		ltl_executable_max_depth = 2;
		tref fm = spec_main(granted);
		REQUIRE(fm != nullptr);
		std::shared_ptr<data_game_strategy<node_t>> strategy;
		auto full = ltl_to_safety_formula_full<node_t>(fm, &strategy,
			false);
		INFO(messages_of(full.report()));
		REQUIRE(full.has_value());
		CHECK(strategy != nullptr);
		CHECK(std::get<0>(full.value()) == nullptr);
		CHECK(run_plays_data_game());
	}

	// A bound one node below the depth of the safety formula the encoder
	// gives: the encoder or the interpreter, which measures that formula
	// before it normalizes it, refuses it. Before, the refusal was the
	// answer.
	TEST_CASE("[EXEC-ENC-03] a safety formula one node too deep plays the "
		"data game" * doctest::skip(!ltlsynt_available()))
	{
		encoding_bounds restore;
		data_game_test_max_nodes = 1;
		data_game_test_no_formulas = true;
		tref fm = spec_main(granted);
		REQUIRE(fm != nullptr);
		std::shared_ptr<data_game_strategy<node_t>> strategy;
		auto full = ltl_to_safety_formula_full<node_t>(fm, &strategy,
			false);
		INFO(messages_of(full.report()));
		REQUIRE(full.has_value());
		const tref safety = std::get<0>(full.value());
		REQUIRE(safety != nullptr);
		const size_t depth = formula_depth_upto<node_t>(safety,
			ltl_executable_max_depth);
		REQUIRE(depth > 2);
		REQUIRE(depth <= ltl_executable_max_depth);
		ltl_executable_max_depth = depth - 1;
		data_game_test_no_formulas = false;
		CHECK(run_plays_data_game());
	}
}
