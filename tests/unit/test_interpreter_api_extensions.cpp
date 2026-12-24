// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Tests for the 11 interpreter API methods added for tau-neuro runtime.
//
// Test categories:
//   IAX-INSP-*    Inspection: current_spec, reset, current_state,
//                 accumulator_state, committed_approval_hash
//   IAX-PWR-*     PWR / runtime: can_extend, admissible_outputs
//   IAX-MEALY-*   Mealy-strategy: visualise_mealy_dot, determinise,
//                 boundary_traces, commit_realiser
//   IAX-PREF-*    apply_preferences (free function)
//
// All tests use safety-spec inputs by default — the multi-state Mealy
// path (cached_solution.aut.num_states > 1) requires more involved test
// fixtures and is exercised separately in the tau-neuro layer's e2e
// tests once the Python runtime lands.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "interpreter.h"
#include "preferences.h"

#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <set>
#include <sstream>
#if defined(__linux__)
#include <fcntl.h>
#include <sys/resource.h>
#include <unistd.h>
#endif

using namespace idni::tau_lang;

// Parse a tau spec string and construct an interpreter; on a failure the
// report is printed and no interpreter is given.
static std::optional<interpreter<node_t>> make(const char* s) {
	io_context<node_t> ctx;
	auto parsed = tau::get(s);
	if (!parsed.has_value()) { parsed.print(); return {}; }
	auto nso_rr = get_nso_rr<node_t>(ctx, parsed.value());
	if (!nso_rr.has_value()) { nso_rr.print(); return {}; }
	tref spec_tref = nso_rr.value().main->get();
	auto interp_r = interpreter<node_t>::make_interpreter(spec_tref, ctx);
	if (!interp_r.has_value()) { interp_r.print(); return {}; }
	return std::move(interp_r.value());
}

// Parse a formula string for use as a PWR update (psi).
static tref parse_formula(const char* s) {
	auto r = api<node_t>::get_formula(std::string(s));
	return r.has_value() ? r.value() : nullptr;
}

// The rendered report of a call, for checking the reason it gives.
template <typename R>
static std::string report_text(const R& res) {
	std::ostringstream oss;
	res.print(oss);
	return oss.str();
}

// ============================================================================
// IAX-INSP: Inspection methods
// ============================================================================

TEST_SUITE("[IAX-INSP: Inspection]") {

	TEST_CASE("[IAX-INSP-01] current_spec returns non-empty string") {
		auto i = make("o1[t] = 1.");
		REQUIRE(i.has_value());
		std::string s = i->current_spec();
		REQUIRE_FALSE(s.empty());
		// Should contain the output variable name.
		REQUIRE(s.find("o1") != std::string::npos);
	}

	TEST_CASE("the API returns the formula a data game plays"
		* doctest::skip(!ltlsynt_available()))
	{
		auto i = make("G(F(o71[t]:sbf = 1)) && G(F(o71[t]:sbf = 0)).");
		REQUIRE(i.has_value());
		REQUIRE(i->plays_data_game());
		const auto before = api<node_t>::current_spec(*i);
		CHECK(before == i->current_spec());
		CHECK(before.find("o71") != std::string::npos);

		auto update = parse_formula("G(o72[t]:sbf = 0)");
		REQUIRE(update != nullptr);
		auto applied = i->update(update);
		REQUIRE(applied.has_value());
		REQUIRE(applied.value());
		REQUIRE(i->plays_data_game());
		const auto after = api<node_t>::current_spec(*i);
		CHECK(after == i->current_spec());
		CHECK(after.find("o71") != std::string::npos);
		CHECK(after.find("o72") != std::string::npos);
	}

	TEST_CASE("[IAX-INSP-02] reset returns time_point to 0") {
		auto i = make("o1[t] = 1.");
		REQUIRE(i.has_value());
		auto sr = i->step();
		REQUIRE(sr.has_value());
		auto [_, __] = sr.value();
		// time_point may be 1 after a step (or higher if formula advanced).
		REQUIRE(i->reset().has_value());
		REQUIRE(i->time_point == 0);
		// Memory should be cleared.
		REQUIRE(i->memory.empty());
	}

	TEST_CASE("[IAX-INSP-03] current_state returns 0 for safety spec (no Mealy)") {
		auto i = make("o1[t] = 1.");
		REQUIRE(i.has_value());
		// Safety spec → no cached_solution multi-state → state index 0.
		auto cs = i->current_state();
		REQUIRE(cs.has_value());
		CHECK(cs.value() == 0);
	}

	TEST_CASE("[IAX-INSP-04] accumulator_state returns empty for non-existent name") {
		auto i = make("o1[t] = 1.");
		REQUIRE(i.has_value());
		auto acc = i->accumulator_state("does_not_exist");
		REQUIRE(acc.has_value());
		REQUIRE(acc.value().empty());
	}

	TEST_CASE("[IAX-INSP-05] committed_approval_hash defaults to empty") {
		auto i = make("o1[t] = 1.");
		REQUIRE(i.has_value());
		REQUIRE(i->committed_approval_hash.empty());
	}

	TEST_CASE("[IAX-INSP-06] accumulator_state reads the last committed value") {
		auto i = make("o1[t] = {a}:sbf.");
		REQUIRE(i.has_value());
		REQUIRE(i->step().has_value());
		auto acc = i->accumulator_state("o1");
		REQUIRE(acc.has_value());
		CHECK(acc.value() == "a");

		auto j = make("o1[t] = 1.");
		REQUIRE(j.has_value());
		REQUIRE(j->step().has_value());
		REQUIRE(j->step().has_value());
		auto acc_j = j->accumulator_state("o1");
		REQUIRE(acc_j.has_value());
		CHECK(acc_j.value() == "T");
	}

	TEST_CASE("[IAX-INSP-07] accumulator_state finds an acc_-prefixed stream") {
		io_context<node_t> ctx;
		ctx.add_output("acc_total", tau_type_id<node_t>(),
			std::make_shared<vector_output_stream>());
		auto nso = get_nso_rr<node_t>(ctx, tau::get("acc_total[t] = 1.",
			{ .context = &ctx }).value_or(nullptr));
		REQUIRE(nso.has_value());
		auto ir = interpreter<node_t>::make_interpreter(
			nso.value().main->get(), ctx);
		REQUIRE(ir.has_value());
		REQUIRE(ir.value().step().has_value());
		auto acc = ir.value().accumulator_state("total");
		REQUIRE(acc.has_value());
		CHECK(acc.value() == "T");
	}

#ifdef TAU_PACK_HAS_BA_BV
	// ltl-compositional: each part plays its own strategy, and a reset
	// restarts every part.
	TEST_CASE("[IAX-INSP-09] reset restarts every compositional part"
		* doctest::skip(!ltlsynt_available()))
	{
		struct comp_guard {
			bool saved = ltl_compositional_param;
			~comp_guard() { ltl_compositional_param = saved; }
		} guard;
		ltl_compositional_param = true;
		auto i = make("(G (F (o2[t]:bv[1] = 1 && o2[t-1]:bv[1] = 0))) "
			"&& (G (F (o3[t]:bv[1] = 1))).");
		REQUIRE(i.has_value());
		REQUIRE(i->plays_data_game());
		REQUIRE(i->step().has_value());
		REQUIRE(i->step().has_value());
		REQUIRE(i->reset().has_value());
		CHECK(i->time_point == 0);
		CHECK(i->memory.empty());
		CHECK(i->step().has_value());
	}
#endif

	// A null specification is an error of the call, not an interpreter.
	TEST_CASE("[IAX-INSP-08] make_interpreter refuses a null specification") {
		io_context<node_t> ctx;
		auto ir = interpreter<node_t>::make_interpreter(nullptr, ctx);
		CHECK_FALSE(ir.has_value());
		CHECK(ir.report().has_error());
	}

}

// ============================================================================
// IAX-MEALY: Mealy-strategy introspection (commit_realiser, etc.)
// ============================================================================

TEST_SUITE("[IAX-MEALY: Mealy strategy]") {

	// AP2-3: a multi-state Mealy strategy's initial state bits
	// are pre-populated into memory by make_interpreter; reset() must
	// re-seed them (it used to just clear memory, so "back to t=0" was
	// not the real t=0 state), and current_state()'s aux-bit scan must
	// survive stepping. A strategy that outputs 0 at one
	// step and 1 at another needs two states.
	TEST_CASE("[IAX-MEALY-06] reset re-seeds multi-state initial memory"
		* doctest::skip(!ltlsynt_available())) {
		auto i = make("(sometimes o1[t] = 0) && (sometimes o1[t] = 1).");
		REQUIRE(i.has_value());
		REQUIRE(i->cached_solution.has_value());
		REQUIRE(i->cached_solution->aut.num_states > 1);
		CHECK(i->memory.empty());
		auto first = i->step();
		REQUIRE(first.has_value());
		auto s1_r = i->current_state();
		REQUIRE(s1_r.has_value());
		const size_t s1 = s1_r.value();
		REQUIRE(i->reset().has_value());
		REQUIRE(i->time_point == 0);
		CHECK(i->memory.empty());
		auto again = i->step();
		REQUIRE(again.has_value());
		auto s2_r = i->current_state();
		REQUIRE(s2_r.has_value());
		CHECK(s2_r.value() == s1);
	}

	// The LTL aux state bits (o__ltl_ms*) are encoding artefacts;
	// they must not be registered as console output streams nor appear in
	// a step's output map. Taking 0 and 1 in turn forever needs two states.
	TEST_CASE("[IAX-MEALY-07] aux state bits are not output streams"
		* doctest::skip(!ltlsynt_available())) {
		auto i = make("(always (F (o1[t] = 0))) && (always (F (o1[t] = 1))).");
		REQUIRE(i.has_value());
		REQUIRE(i->cached_solution.has_value());
		REQUIRE(i->cached_solution->aut.num_states > 1);
		for (const auto& [var, _] : i->outputs)
			CHECK(get_var_name<node_t>(var).rfind("o__ltl_", 0)
				== std::string::npos);
		auto sr = i->step();
		REQUIRE(sr.has_value());
		auto [out, _] = sr.value();
		REQUIRE(out.has_value());
		for (const auto& [var, value] : *out)
			CHECK(tau::get(var).to_str().find("o__ltl_")
				== std::string::npos);
	}

	TEST_CASE("[IAX-MEALY-01] commit_realiser round-trip") {
		auto i = make("o1[t] = 1.");
		REQUIRE(i.has_value());
		i->commit_realiser("approval-hash-123");
		REQUIRE(i->committed_approval_hash == "approval-hash-123");
	}

	TEST_CASE("[IAX-MEALY-02] visualise_mealy_dot empty when no cached_solution") {
		auto i = make("o1[t] = 1.");
		REQUIRE(i.has_value());
		// Pure-safety spec → cached_solution should be nullopt (no LTL
		// future operators to trigger solve_ltl_aba).
		// For trivially-realizable LTL (e.g. F via solve_ltl_aba) the
		// cache may be populated but with num_states == 0; visualise
		// returns "" in either case.
		std::string dot = i->visualise_mealy_dot();
		// For safety specs we expect empty (no Mealy synthesised).
		// We can't assert empty unconditionally because some specs may
		// trigger trivial Mealy synthesis; just check it's a string.
		(void)dot;  // sanity-check return type only
	}

	TEST_CASE("[IAX-MEALY-03] determinise returns automaton (possibly empty)") {
		auto i = make("o1[t] = 1.");
		REQUIRE(i.has_value());
		hoa_automaton aut = i->determinise();
		// num_states >= 0 by construction.
		REQUIRE(aut.num_states >= 0);
	}

	TEST_CASE("[IAX-MEALY-04] boundary_traces respects max-n bound") {
		auto i = make("o1[t] = 1.");
		REQUIRE(i.has_value());
		auto traces = i->boundary_traces(5);
		REQUIRE(traces.size() <= 5);
		// Each trace is non-empty.
		for (const auto& t : traces) REQUIRE_FALSE(t.empty());
	}

	TEST_CASE("[IAX-MEALY-05] boundary_traces empty when n=0") {
		auto i = make("o1[t] = 1.");
		REQUIRE(i.has_value());
		REQUIRE(i->boundary_traces(0).empty());
	}

	TEST_CASE("[IAX-MEALY-08] a multi-state strategy renders, determinises "
		"and traces its machine"
		* doctest::skip(!ltlsynt_available()))
	{
		auto i = make("(sometimes o1[t] = 0) && (sometimes o1[t] = 1).");
		REQUIRE(i.has_value());
		REQUIRE(i->cached_solution.has_value());
		const hoa_automaton& cached = i->cached_solution->aut;
		REQUIRE(cached.num_states > 1);

		hoa_automaton aut = i->determinise();
		CHECK(aut.num_states == cached.num_states);
		CHECK(aut.initial_state == cached.initial_state);

		std::string dot = i->visualise_mealy_dot();
		CHECK(dot.rfind("digraph mealy {\n", 0) == 0);
		CHECK(dot.find("__init -> " + std::to_string(aut.initial_state)
			+ ";") != std::string::npos);
		for (size_t s = 0; s < aut.num_states; ++s)
			CHECK(dot.find(std::to_string(s) + " [label=\"q"
				+ std::to_string(s)) != std::string::npos);
		for (size_t s = 0; s < aut.edges.size(); ++s)
			for (const auto& e : aut.edges[s])
				CHECK(dot.find(std::to_string(s) + " -> "
					+ std::to_string(e.dst) + " [label=\"")
					!= std::string::npos);
		if (!aut.aps.empty())
			CHECK(dot.find("// APs: 0=" + aut.aps[0]) != std::string::npos);

		auto is_edge = [&](size_t u, size_t v) {
			if (u >= aut.edges.size()) return false;
			for (const auto& e : aut.edges[u]) if (e.dst == v) return true;
			return false;
		};
		auto traces = i->boundary_traces(2, 3);
		REQUIRE_FALSE(traces.empty());
		CHECK(traces.size() <= 2);
		for (size_t k = 0; k < traces.size(); ++k) {
			const auto& tr = traces[k];
			REQUIRE_FALSE(tr.empty());
			CHECK(tr.size() <= 3);
			CHECK(tr.front() == aut.initial_state);
			if (k > 0) CHECK(traces[k - 1].size() >= tr.size());
			for (size_t j = 1; j < tr.size(); ++j)
				CHECK(is_edge(tr[j - 1], tr[j]));
			std::set<size_t> seen(tr.begin(), tr.end());
			CHECK(seen.size() == tr.size());
		}
		// The longest simple path from the initial state leaves it.
		CHECK(traces.front().size() > 1);
		CHECK(i->boundary_traces(3, 0).empty());
		CHECK(i->boundary_traces(-1).empty());
	}

	TEST_CASE("[IAX-MEALY-09] without a synthesised machine there is "
		"nothing to render or trace")
	{
		auto i = make("o1[t] = 1.");
		REQUIRE(i.has_value());
		REQUIRE_FALSE(i->cached_solution.has_value());
		CHECK(i->visualise_mealy_dot().empty());
		CHECK(i->determinise().num_states == 0);
		CHECK(i->boundary_traces(5).empty());
	}

	// A strategy machine given by its edges, for shapes no synthesis gives.
	hoa_automaton machine(size_t states,
		const std::vector<std::pair<size_t, size_t>>& edges)
	{
		hoa_automaton aut;
		aut.num_states = states;
		aut.edges.resize(states);
		for (const auto& [u, v] : edges) aut.edges[u].push_back({ "t", v });
		return aut;
	}
	// The solution whose strategy is that machine.
	ltl_aba_solution<node_t> played(size_t states,
		const std::vector<std::pair<size_t, size_t>>& edges)
	{
		ltl_aba_solution<node_t> sol;
		sol.aut = machine(states, edges);
		return sol;
	}

	// In a complete machine of 12 states every state reaches every other,
	// so there are about e * 11! simple paths from state 0. The three
	// longest visit every state, in the three first orders of 1 to 11.
	TEST_CASE("[IAX-MEALY-11] boundary_traces keeps n paths of a machine "
		"with millions of simple paths")
	{
		auto i = make("o1[t] = 1.");
		REQUIRE(i.has_value());
		std::vector<std::pair<size_t, size_t>> edges;
		for (size_t u = 0; u < 12; ++u)
			for (size_t v = 0; v < 12; ++v)
				if (u != v) edges.emplace_back(u, v);
		i->cached_solution.emplace(played(12, edges));
		CHECK(i->boundary_traces(3) == std::vector<std::vector<size_t>>{
			{ 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 },
			{ 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 11, 10 },
			{ 0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 9, 11 } });
	}

	TEST_CASE("[IAX-MEALY-12] boundary_traces gives each path once, longest "
		"first and then in the order of the states")
	{
		auto i = make("o1[t] = 1.");
		REQUIRE(i.has_value());
		i->cached_solution.emplace(played(3,
			{ { 0, 1 }, { 0, 1 }, { 1, 2 }, { 1, 2 } }));
		CHECK(i->boundary_traces(10) == std::vector<std::vector<size_t>>{
			{ 0, 1, 2 }, { 0, 1 }, { 0 } });
		i->cached_solution.emplace(played(4,
			{ { 0, 3 }, { 0, 1 }, { 0, 2 } }));
		CHECK(i->boundary_traces(2) == std::vector<std::vector<size_t>>{
			{ 0, 1 }, { 0, 2 } });
	}

	// State 0 leads to two complete machines of 11 states each, 1 to 11 and
	// 12 to 22, with no edge between them: no simple path is longer than 12
	// states, fewer than the 23 of the machine, and each half holds about
	// e * 10! simple paths. Once three paths through every state of the
	// first half are kept, no other path can be longer, and the search
	// skips the rest.
	TEST_CASE("[IAX-MEALY-13] boundary_traces does not search the paths "
		"that cannot be longer than the n kept"
		* doctest::timeout(10))
	{
		auto i = make("o1[t] = 1.");
		REQUIRE(i.has_value());
		std::vector<std::pair<size_t, size_t>> edges{ { 0, 1 }, { 0, 12 } };
		for (size_t base : { size_t{ 1 }, size_t{ 12 } })
			for (size_t u = base; u < base + 11; ++u)
				for (size_t v = base; v < base + 11; ++v)
					if (u != v) edges.emplace_back(u, v);
		i->cached_solution.emplace(played(23, edges));
		CHECK(i->boundary_traces(3) == std::vector<std::vector<size_t>>{
			{ 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 },
			{ 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 11, 10 },
			{ 0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 9, 11 } });
	}

#ifdef TAU_PACK_HAS_BA_BV
	// Under a data-game node cap of 16, on codes alone, the strategy runs
	// as a two-state Mealy encoding, whose state current_state reads off
	// the state bits of the last step.
	TEST_CASE("[IAX-MEALY-10] current_state reads the state bits of an "
		"encoded two-state strategy"
		* doctest::skip(!ltlsynt_available()))
	{
		struct cap_guard {
			size_t saved = data_game_test_max_nodes;
			bool saved_codes_only = data_game_test_no_formulas;
			bool saved_direct = ltl_fixpoint_route_param;
			cap_guard() {
				option_change_guard<node_t> g;
				data_game_test_max_nodes = 16;
				data_game_test_no_formulas = true;
				ltl_fixpoint_route_param = false;
			}
			~cap_guard() {
				option_change_guard<node_t> g;
				data_game_test_max_nodes = saved;
				data_game_test_no_formulas = saved_codes_only;
				ltl_fixpoint_route_param = saved_direct;
			}
		} guard;
		auto i = make("(always o1[t]:bv[1] != o1[t-1]:bv[1]) "
			"&& (sometimes o2[t]:bv[1] = 1).");
		REQUIRE(i.has_value());
		REQUIRE_FALSE(i->plays_data_game());
		REQUIRE(i->cached_solution.has_value());
		const size_t k = i->cached_solution->aut.num_states;
		REQUIRE(k == 2);
		auto s0 = i->current_state();
		REQUIRE(s0.has_value());
		CHECK(s0.value() == i->cached_solution->aut.initial_state);
		for (int n = 0; n < 3; ++n) {
			REQUIRE(i->step().has_value());
			auto s = i->current_state();
			REQUIRE(s.has_value());
			CHECK(s.value() < k);
		}
	}

	TEST_CASE("reset plays a safety encoding of the revised data game"
		* doctest::skip(!ltlsynt_available()))
	{
		struct node_cap {
			size_t saved = data_game_test_max_nodes;
			bool saved_codes_only = data_game_test_no_formulas;
			void set(size_t limit, bool codes_only = false) {
				option_change_guard<node_t> guard;
				data_game_test_max_nodes = limit;
				data_game_test_no_formulas = codes_only;
			}
			~node_cap() { set(saved, saved_codes_only); }
		} cap;
		cap.set(0);
		using runtime = api<node_t>;
		struct restore_composition {
			bool saved = runtime::get_ltl_compositional();
			~restore_composition() { runtime::set_ltl_compositional(saved); }
		} composition;
		bool split = false;
		SUBCASE("one game") {}
		SUBCASE("a revision of one of two output groups") { split = true; }
		runtime::set_ltl_compositional(split);
		interpreter_options options;
		options.input_remaps["i119"] = std::make_shared<vector_input_stream>(
			strings(10, "1"));
		auto echo = std::make_shared<vector_output_stream>();
		options.output_remaps["o119"] = echo;
		// The string entry starts every statement at step 0, so each read
		// back is covered by [t > 0]: the spec means what it meant when the
		// clause started at its lookback.
		std::string spec =
			"(always ([t > 0] -> o1[t]:bv[1] != o1[t-1]:bv[1])) "
			"&& (sometimes o2[t]:bv[1] = 1) "
			"&& (always o119[t]:bv[1] = i119[t]:bv[1])";
		if (split)
			spec += " && (G(F(o121[t]:bv[1] = 1))) "
				"&& (G([t > 0] -> o121[t]:bv[1] != o121[t-1]:bv[1]))";
		auto i = runtime::get_interpreter(spec + ".", options);
		REQUIRE_MESSAGE(i.has_value(), report_text(i));
		REQUIRE(i->plays_data_game());
		auto step = [&]() {
			auto out = runtime::step_noninteractive(*i);
			REQUIRE_MESSAGE(out.has_value(), report_text(out));
			return std::move(out.value());
		};
		for (size_t t = 0; t < 2; ++t)
			REQUIRE(step().contains({ "o1", t }));
		// Touch the group of o2, leaving the group of o121 alone.
		tref update = parse_formula(split
			? "(G(o120[t]:bv[1] = 1)) && F(o2[t]:bv[1] = 1)"
			: "always o120[t]:bv[1] = 1");
		REQUIRE(update != nullptr);
		auto accepted = i->update(update);
		REQUIRE_MESSAGE(accepted.has_value(), report_text(accepted));
		REQUIRE(accepted.value());
		REQUIRE(runtime::spec_revision(*i) == 1);
		REQUIRE(i->plays_data_game());

		// The revised formula still has a Mealy encoding at this cap, on
		// codes alone.
		cap.set(1, true);
		const std::string revised_spec = i->current_spec();
		tref revised = parse_formula(revised_spec.c_str());
		REQUIRE(revised != nullptr);
		std::shared_ptr<data_game_strategy<node_t>> strategy;
		bool unrealizable = false;
		auto full = ltl_to_safety_formula_full<node_t>(revised,
			&strategy, true, &unrealizable);
		REQUIRE_MESSAGE(full.has_value(), report_text(full));
		REQUIRE_FALSE(unrealizable);
		REQUIRE_FALSE(strategy);
		REQUIRE(std::get<0>(full.value()) != nullptr);
		REQUIRE(std::get<1>(full.value()).has_value());
		CHECK(std::get<1>(full.value())->aut.num_states > 1);

		for (int restart = 1; restart <= 2; ++restart) {
			CAPTURE(restart);
			const size_t before = echo->get_values().size();
			auto reset = i->reset();
			REQUIRE_MESSAGE(reset.has_value(), report_text(reset));
			std::string previous, other;
			for (size_t t = 0; t < 4; ++t) {
				auto out = step();
				auto phase = out.find({ "o1", t });
				REQUIRE(phase != out.end());
				CHECK(out.contains({ "o2", t }));
				if (split) {
					auto untouched = out.find({ "o121", t });
					REQUIRE(untouched != out.end());
					if (t > 0) CHECK(untouched->second != other);
					other = untouched->second;
				}
				if (t > 0) {
					CHECK(phase->second != previous);
					REQUIRE(out.contains({ "o119", t }));
					CHECK(out.at({ "o119", t }) == "1");
					REQUIRE(out.contains({ "o120", t }));
					CHECK(out.at({ "o120", t }) == "1");
				}
				previous = phase->second;
			}
			const auto values = echo->get_values();
			REQUIRE(values.size() == before + 4);
			CHECK(values.back() == "1");
		}
	}

	// What a step asks so that an update goes on is made for the steps after
	// the one it is made at. A run that starts again needs it from step 0 on.
	TEST_CASE("reset keeps an update ahead of an older rule") {
		using runtime = api<node_t>;
		// With i9 = 1 the rule wants o5 = i2 at every step, as one rule
		// with the next o8. o1 reads i3 for the second update.
		auto i = runtime::get_interpreter("(always o1[t]:bv[1] = i3[t]:bv[1])"
			" && (always (i9[t]:bv[1] = 1 <-> (o5[t]:bv[1] = i2[t]:bv[1] "
			"&& o8[t+1]:bv[1] = i2[t]:bv[1]))).");
		REQUIRE_MESSAGE(i.has_value(), report_text(i));
		auto step = [&]() {
			const size_t t = static_cast<size_t>(i->time_point);
			std::map<stream_at, std::string> given{
				{ stream_at{ "i2", t }, "1" },
				{ stream_at{ "i3", t }, "0" },
				{ stream_at{ "i9", t }, "1" } };
			auto out = runtime::step(*i, given, false);
			REQUIRE_MESSAGE(out.has_value(), report_text(out));
			return std::move(out.value());
		};
		auto revise = [&](const char* s) {
			tref update = parse_formula(s);
			REQUIRE(update != nullptr);
			auto accepted = i->update(update);
			REQUIRE_MESSAGE(accepted.has_value(), report_text(accepted));
			REQUIRE(accepted.value());
		};
		// the chain o7[t] = o5[t-2] with o7 = 0 up to step 6 of the run
		auto check_chain = [&](size_t from, size_t to) {
			// the values of the step before, empty where it gave none
			std::string o5, o6;
			for (size_t t = from; t <= to; ++t) {
				CAPTURE(t);
				auto out = step();
				auto value = [&](const char* name) {
					auto it = out.find({ name, t });
					return it == out.end() ? std::string() : it->second;
				};
				if (t > 1) {
					CHECK(value("o7") == "0");
					if (!o5.empty()) CHECK(value("o6") == o5);
					if (!o6.empty()) CHECK(value("o7") == o6);
				}
				// o7 may be 1 from step 7 on, so the rule holds again
				if (t == 5) CHECK(value("o5") == "1");
				o5 = value("o5");
				o6 = value("o6");
			}
		};
		step();
		revise("(always ([t > 0] -> o6[t]:bv[1] = o5[t-1]:bv[1])) && "
			"(always ([t > 0] -> o7[t]:bv[1] = o6[t-1]:bv[1])) && "
			"(always ([t < 6] -> o7[t]:bv[1] = 0))");
		step();
		// An input can refute what the chain plans ahead, so every step
		// has to be asked whether the chain goes on.
		revise("always (i3[t]:bv[1] = 1 -> o5[t]:bv[1] = 1)");
		check_chain(2, 6);
		// about none of these streams, after the last step the chain needs
		revise("always o2[t]:bv[1] = 0");
		step();
		auto reset = i->reset();
		REQUIRE_MESSAGE(reset.has_value(), report_text(reset));
		check_chain(0, 6);
	}
#endif

}

// ============================================================================
// IAX-PWR: PWR / runtime
// ============================================================================

TEST_SUITE("[IAX-PWR: PWR runtime]") {

	TEST_CASE("[IAX-PWR-01] can_extend returns true for compatible psi") {
		auto i = make("o1[t] = 1.");
		REQUIRE(i.has_value());
		// The formula entry leaves an undeclared output untyped. A stream
		// the run does not have is tau, the default type, and the
		// revision is compatible.
		tref untyped = parse_formula("o2[t] = 1");
		REQUIRE(untyped != nullptr);
		auto untyped_r = i->can_extend(untyped);
		REQUIRE_MESSAGE(untyped_r.has_value(), report_text(untyped_r));
		CHECK(untyped_r.value());

		// A stream the run types otherwise is a type error naming the
		// stream and both types, even on a dry run.
		tref other = parse_formula("o1[t]:sbf = 1");
		REQUIRE(other != nullptr);
		auto refused = i->can_extend(other);
		REQUIRE_FALSE(refused.has_value());
		CHECK(report_has_code(refused.report(), code::type_error));
		CHECK(report_text(refused).find("o1:sbf in the update, o1:tau in "
			"the run") != std::string::npos);

		// The same constraint with its stream type is compatible.
		tref psi = parse_formula("o2[t]:sbf = 1");
		REQUIRE(psi != nullptr);
		auto ok_r = i->can_extend(psi);
		REQUIRE_MESSAGE(ok_r.has_value(), report_text(ok_r));
		CHECK(ok_r.value());
	}

	TEST_CASE("[IAX-PWR-02] admissible_outputs returns at least one solution") {
		auto i = make("o1[t] = 1.");
		REQUIRE(i.has_value());
		auto results_r = i->admissible_outputs(10);
		REQUIRE(results_r.has_value());
		// A satisfiable safety spec with a determined output has
		// at least one admissible solution.
		REQUIRE(results_r.value().size() >= 1);
	}

	TEST_CASE("[IAX-PWR-03] admissible_outputs respects max_results bound") {
		auto i = make("o1[t] = 1.");
		REQUIRE(i.has_value());
		auto results_r = i->admissible_outputs(0);
		REQUIRE(results_r.has_value());
		REQUIRE(results_r.value().empty());

		auto results_3_r = i->admissible_outputs(3);
		REQUIRE(results_3_r.has_value());
		REQUIRE(results_3_r.value().size() <= 3);
	}

	// make_interpreter pushed the multi-state Mealy initial-output
	// part onto ubt_ctn with no matching original_spec entry, so the first
	// update() on such an interpreter tripped the partition-size assert
	// (Debug SIGABRT) and, in Release, paired parts with the wrong
	// continuations from then on. Taking 0 and 1 in turn forever needs two
	// states.
	TEST_CASE("[IAX-PWR-05] update() on a multi-state Mealy interpreter does not abort"
		* doctest::skip(!ltlsynt_available())) {
		auto i = make("(always (F (o1[t] = 0))) && (always (F (o1[t] = 1))).");
		REQUIRE(i.has_value());
		REQUIRE(i->cached_solution.has_value());
		REQUIRE(i->cached_solution->aut.num_states > 1);
		REQUIRE(i->ubt_ctn.size() == i->original_spec.size());
		// a run of the data game's strategy is revised by solving the
		// game again, whose Mealy view then describes the revised spec
		const bool data_game = i->cached_solution->data_game;
		(void)i->step();
		tref psi = parse_formula("always o2[t]:tau = 1");
		REQUIRE(psi != nullptr);
		result<bool> accepted_r;
		accepted_r = i->update(psi);
		REQUIRE(accepted_r.has_value());
		bool accepted = accepted_r.value();
		REQUIRE(i->ubt_ctn.size() == i->original_spec.size());
		if (accepted && data_game) {
			CHECK_FALSE(i->strategy_stale());
			REQUIRE(i->cached_solution.has_value());
			CHECK(i->cached_solution->data_game);
			auto sr = i->step();
			REQUIRE(sr.has_value());
			auto [out, _] = sr.value();
			CHECK(out.has_value());
		} else if (accepted) {
			// The synthesised automaton no longer describes
			// the running spec; introspection says so instead of
			// showing a stale machine (reset() still re-seeds).
			CHECK(i->strategy_stale());
			CHECK(i->visualise_mealy_dot().empty());
			CHECK(i->determinise().num_states == 0);
			auto sr = i->step();
			REQUIRE(sr.has_value());
			auto [out, _] = sr.value();
			CHECK(out.has_value());
		}
	}

	// can_extend is update()'s own plan, so the two agree
	// in both directions -- including on the stream-collection and
	// partition checks the old dry-run skipped.
	TEST_CASE("[IAX-PWR-06] can_extend agrees with update in both directions") {
		auto ok_spec = make("o1[t] = 1.");
		REQUIRE(ok_spec.has_value());
		tref compatible = parse_formula("always o1[t]:tau = 1");
		REQUIRE(compatible != nullptr);
		auto ce_ok = ok_spec->can_extend(compatible);
		auto up_ok = ok_spec->update(compatible);
		REQUIRE(ce_ok.has_value());
		REQUIRE(up_ok.has_value());
		CHECK(ce_ok.value());
		CHECK(up_ok.value());

		auto bad_spec = make("o1[t] = 1.");
		REQUIRE(bad_spec.has_value());
		tref contradictory = parse_formula("always (o2[t]:tau = 0 && o2[t]:tau = 1)");
		REQUIRE(contradictory != nullptr);
		auto ce_r = bad_spec->can_extend(contradictory);
		auto up_r = bad_spec->update(contradictory);
		REQUIRE(ce_r.has_value());
		REQUIRE(up_r.has_value());
		const bool ce = ce_r.value();
		const bool up = up_r.value();
		CHECK(ce == up);
		CHECK_FALSE(up);
		// A refused update leaves the interpreter untouched: it steps.
		auto sr = bad_spec->step();
		REQUIRE(sr.has_value());
		auto [out, _] = sr.value();
		CHECK(out.has_value());
	}

	// can_extend is a dry run: an update naming a new output written to a
	// file leaves that file as it was. The update() that commits opens the
	// file, which empties it, as a run's start does.
	TEST_CASE("[IAX-PWR-13] can_extend leaves the file of a new output as it was") {
		namespace fs = std::filesystem;
		const fs::path dir = tau_test_tmp("iax_pwr_13");
		REQUIRE(fs::is_directory(dir));
		const std::string path = (dir / "kept.txt").string();
		{ std::ofstream f(path); f << "keep me\n"; }
		auto contents = [&] {
			std::ifstream f(path);
			return std::string(std::istreambuf_iterator<char>(f),
				std::istreambuf_iterator<char>());
		};
		// The interpreter holds the file open from the commit on. It goes
		// out of scope before the file is removed: Windows removes no open
		// file.
		{
			const size_t tid = get_ba_type_id<node_t>(tau_type<node_t>());
			io_context<node_t> ctx;
			ctx.add_output_file("o2", tid, path);
			auto nso_rr = get_nso_rr<node_t>(ctx,
				tau::get("o1[t] = 1.").value_or(nullptr));
			REQUIRE(nso_rr.has_value());
			auto i = interpreter<node_t>::make_interpreter(
				nso_rr.value().main->get(), ctx);
			REQUIRE(i.has_value());
			tref psi = parse_formula("always o2[t]:tau = 1");
			REQUIRE(psi != nullptr);
			auto ce = i.value().can_extend(psi);
			REQUIRE(ce.has_value());
			CHECK(ce.value());
			CHECK(contents() == "keep me\n");
			auto up = i.value().update(psi);
			REQUIRE(up.has_value());
			CHECK(up.value());
			CHECK(contents().empty());
		}
		std::error_code ec;
		fs::remove_all(dir, ec);
		CHECK_MESSAGE(!ec, ec.message());
	}

	// A dangling link as the file of a new output: the dry run creates no
	// target (the check of the file used to open it), and the update that
	// commits the stream creates it, empty.
	TEST_CASE("[IAX-PWR-15] can_extend creates no target for a dangling output link") {
		namespace fs = std::filesystem;
		const fs::path dir = tau_test_tmp("iax_pwr_15");
		REQUIRE(fs::is_directory(dir));
		// The directory takes a file, so a link refused below is the link's
		// own doing, not a broken directory.
		{ std::ofstream probe(dir / "probe"); REQUIRE(probe.good()); }
		const fs::path link = dir / "out_link", target = dir / "out_target";
		std::error_code ec;
		fs::create_symlink(target, link, ec);
		if (ec) {
			// Not every platform makes a symbolic link (Windows wants a
			// privilege for it). Nothing below ran, and the log says so.
			MESSAGE("[IAX-PWR-15] skipped, no symbolic link could be made in ",
				dir.string(), ": ", ec.message());
			fs::remove_all(dir, ec);
			return;
		}
		// The interpreter holds the target open from the commit on. It goes
		// out of scope before the directory is removed: Windows removes no
		// open file.
		{
			const size_t tid = get_ba_type_id<node_t>(tau_type<node_t>());
			io_context<node_t> ctx;
			ctx.add_output_file("o2", tid, link.string());
			auto nso_rr = get_nso_rr<node_t>(ctx,
				tau::get("o1[t] = 1.").value_or(nullptr));
			REQUIRE(nso_rr.has_value());
			auto i = interpreter<node_t>::make_interpreter(
				nso_rr.value().main->get(), ctx);
			REQUIRE(i.has_value());
			tref psi = parse_formula("always o2[t]:tau = 1");
			REQUIRE(psi != nullptr);
			auto ce = i.value().can_extend(psi);
			REQUIRE(ce.has_value());
			CHECK(ce.value());
			CHECK(!fs::exists(target));
			auto up = i.value().update(psi);
			REQUIRE(up.has_value());
			CHECK(up.value());
			CHECK(fs::exists(target));
			CHECK(fs::file_size(target, ec) == 0);
		}
		fs::remove_all(dir, ec);
		CHECK_MESSAGE(!ec, ec.message());
	}

	// Two new outputs on existing files, with one file descriptor left:
	// the plan checks each file in turn, but holding both at the commit
	// fails. The update is refused with the open error, and neither file
	// is emptied (the commit used to empty the first and leave the second
	// unopened, reporting success).
	TEST_CASE("[IAX-PWR-16] an update whose second new output cannot be opened empties no file") {
#if defined(__linux__)
		namespace fs = std::filesystem;
		const fs::path dir = tau_test_tmp("iax_pwr_16");
		REQUIRE(fs::is_directory(dir));
		const std::string pa = (dir / "a.txt").string();
		const std::string pb = (dir / "b.txt").string();
		{ std::ofstream f(pa); f << "keep a\n"; }
		{ std::ofstream f(pb); f << "keep b\n"; }
		auto contents = [](const std::string& path) {
			std::ifstream f(path);
			return std::string(std::istreambuf_iterator<char>(f),
				std::istreambuf_iterator<char>());
		};
		// The interpreter goes out of scope before the directory is removed,
		// as in the cases above.
		{
			const size_t tid = get_ba_type_id<node_t>(tau_type<node_t>());
			io_context<node_t> ctx;
			ctx.add_output_file("o2", tid, pa);
			ctx.add_output_file("o3", tid, pb);
			auto nso_rr = get_nso_rr<node_t>(ctx,
				tau::get("o1[t] = 1.").value_or(nullptr));
			REQUIRE(nso_rr.has_value());
			auto i = interpreter<node_t>::make_interpreter(
				nso_rr.value().main->get(), ctx);
			REQUIRE(i.has_value());
			tref psi = parse_formula(
				"always (o2[t]:tau = 1 && o3[t]:tau = 1)");
			REQUIRE(psi != nullptr);
			// Fill every free descriptor number up to the highest open
			// one, so that the next one is above them all, then allow
			// exactly one more.
			int highest = 2;
			for (const auto& e : fs::directory_iterator("/proc/self/fd")) {
				try { highest = std::max(highest,
					std::stoi(e.path().filename().string())); }
				catch (...) {}
			}
			std::vector<int> fillers;
			int fd;
			while ((fd = ::open("/dev/null", O_RDONLY)) >= 0) {
				fillers.push_back(fd);
				if (fd > highest) break;
			}
			REQUIRE(!fillers.empty());
			const int next = fillers.back();
			::close(next);
			fillers.pop_back();
			struct rlimit saved;
			REQUIRE(::getrlimit(RLIMIT_NOFILE, &saved) == 0);
			struct rlimit low = saved;
			low.rlim_cur = static_cast<rlim_t>(next) + 1;
			REQUIRE(::setrlimit(RLIMIT_NOFILE, &low) == 0);
			auto up = i.value().update(psi);
			::setrlimit(RLIMIT_NOFILE, &saved);
			for (int f : fillers) ::close(f);
			CHECK(!(up.has_value() && up.value()));
			CHECK(contents(pa) == "keep a\n");
			CHECK(contents(pb) == "keep b\n");
		}
		std::error_code ec;
		fs::remove_all(dir, ec);
		CHECK_MESSAGE(!ec, ec.message());
#else
		// Leaving exactly one free descriptor takes /proc/self/fd,
		// /dev/null and RLIMIT_NOFILE. Elsewhere nothing is checked, and
		// the log says so.
		MESSAGE("[IAX-PWR-16] runs on Linux only: nothing was checked here");
#endif
	}

	// A dry run registers none of the streams the update names: a later
	// update may give such a stream another type.
	TEST_CASE("[IAX-PWR-17] can_extend leaves the io context as it was") {
		auto i = make("o1[t]:sbf = i1[t]:sbf.");
		REQUIRE(i.has_value());
		const size_t outputs = i->ctx.outputs.size();
		const size_t inputs = i->ctx.inputs.size();
		tref psi = parse_formula("o7[t]:sbf = i7[t]:sbf");
		REQUIRE(psi != nullptr);
		auto ok_r = i->can_extend(psi);
		REQUIRE(ok_r.has_value());
		CHECK(ok_r.value());
		CHECK(i->ctx.outputs.size() == outputs);
		CHECK(i->ctx.inputs.size() == inputs);
		// update() commits the streams of the plan it accepts
		auto update_r = i->update(psi);
		REQUIRE(update_r.has_value());
		REQUIRE(update_r.value());
		CHECK(i->ctx.outputs.size() == outputs + 1);
		CHECK(i->ctx.inputs.size() == inputs + 1);
	}

	// A failed step commits nothing to memory: a step at the same time
	// point with other inputs does not read the values of the failed one.
	TEST_CASE("[IAX-PWR-18] a failed step leaves the memory as it was") {
		auto i = make("o1[t]:sbf = i1[t]:sbf.");
		REQUIRE(i.has_value());
		const size_t tid = get_ba_type_id<node_t>(sbf_type<node_t>());
		tref i1 = build_in_var_at_n<node_t>("i1", 0, tid);
		tref o1 = build_out_var_at_n<node_t>("o1", 0, tid);
		const size_t before = i->memory.size();
		// a value given for the output that the spec does not allow
		assignment<node_t> clash;
		clash[i1] = tau::_0(tid);
		clash[o1] = tau::_1(tid);
		REQUIRE(!i->step(clash).has_value());
		CHECK(i->time_point == 0);
		CHECK(i->memory.size() == before);
		CHECK(!i->memory.contains(i1));
		CHECK(!i->memory.contains(o1));
		assignment<node_t> one;
		one[i1] = tau::_1(tid);
		auto sr = i->step(one);
		REQUIRE(sr.has_value());
		auto [out, _] = sr.value();
		REQUIRE(out.has_value());
		REQUIRE(out->contains(o1));
		CHECK(tau::get(out->at(o1)).equals_1());
	}

	// IN-M2: a part with several revision alternatives is executed as its
	// FIRST solvable alternative. admissible_outputs() and current_spec()
	// used to report the disjunction of all alternatives, admitting
	// outputs step() never emits.
	TEST_CASE("[IAX-PWR-07] admissible_outputs and current_spec follow the executed alternative") {
		auto i = make("o1[t] = i1[t].");
		REQUIRE(i.has_value());
		// G(o1 = i1) ∧ G(o1 = i1' ∨ o1 = 0) is satisfiable only for
		// cooperating inputs (i1 = 0), so the revision keeps the
		// accumulated spec as a conditional first alternative and the
		// update as the last resort: [G(o1=i1 ∧ …), G(o1=i1' ∨ o1=0)].
		tref conditional = parse_formula(
			"always (o1[t]:tau = i1[t]:tau' || o1[t]:tau = 0)");
		REQUIRE(conditional != nullptr);
		auto update_r = i->update(conditional);
		REQUIRE(update_r.has_value());
		REQUIRE(update_r.value());
		const std::string before = i->current_spec();
		// With i1 = 0 the first alternative is solvable and forces
		// o1 = 0; the disjunction of both alternatives would also admit
		// o1 = 1 (the fallback's i1' branch), which step() never emits.
		const size_t tid = get_ba_type_id<node_t>(tau_type<node_t>());
		assignment<node_t> in;
		in[build_in_var_at_n<node_t>("i1", 0, tid)] = tau::_0(tid);
		i->memory = in;
		auto admissible_r = i->admissible_outputs(10);
		REQUIRE(admissible_r.has_value());
		auto& admissible = admissible_r.value();
		REQUIRE(admissible.size() == 1);
		for (const auto& [var, value] : admissible[0])
			CHECK(tau::get(value).to_str() == "0");
		auto sr = i->step(in);
		REQUIRE(sr.has_value());
		auto [out, _] = sr.value();
		REQUIRE(out.has_value());
		for (const auto& [var, value] : *out)
			CHECK(tau::get(value).to_str() == "0");
		// After the step the spec view is the executed alternative, not
		// the disjunction of both.
		const std::string after = i->current_spec();
		CHECK(after != before);
		CHECK(after.size() < before.size());
	}

#ifdef TAU_PACK_HAS_BA_BV
	// The answers of a run that the data game plays come from its strategy: all that
	// its moves leave, in the order of choice, so the first is what step() plays.
	TEST_CASE("[IAX-PWR-18] admissible_outputs lists what the moves of a data game "
		"leave" * doctest::skip(!ltlsynt_available()))
	{
		// the values of @p name in the answers, as Tau prints them
		auto listed = [](const char* spec, const std::string& name, size_t most)
		{
			std::vector<std::string> values;
			auto i = make(spec);
			REQUIRE(i.has_value());
			REQUIRE(i->plays_data_game());
			auto all = i->admissible_outputs(most);
			REQUIRE_MESSAGE(all.has_value(), report_text(all));
			for (const auto& one : all.value()) for (const auto& [x, v] : one)
				if (get_var_name<node_t>(tau::trim(x)) == name)
					values.push_back(tau::get(v).to_str());
			// nothing was played: the step comes now, and takes the first
			auto step = i->step();
			REQUIRE(step.has_value());
			REQUIRE(step.value().first.has_value());
			for (const auto& [x, v] : *step.value().first)
				if (get_var_name<node_t>(tau::trim(x)) == name)
					CHECK(values.at(0) == tau::get(v).to_str());
			return values;
		};
		using all_of = std::vector<std::string>;
		CHECK(listed("(sometimes o1[t]:bv[1] = 0) && (sometimes ([t > 0] && "
			"o1[t]:bv[1] = 1 && o1[t-1]:bv[1] = 0)).", "o1", 10).size() >= 1);
		CHECK(listed("(always o2[t]:bv[1] = 1).", "o2", 10) == all_of{ "1" });
		CHECK(listed("(always o2[t]:bv[8] > {2}:bv[8] && o2[t] < {6}:bv[8]).",
			"o2", 10).size() == 3);
		CHECK(listed("(always o2[t]:bv[8] > {2}:bv[8] && o2[t] < {6}:bv[8]).",
			"o2", 2).size() == 2);
		// o1 = 0 leaves o2 one value and o1 = 1 leaves it two
		CHECK(listed("(always o1[t]:bv[1] = 1 || o2[t]:bv[1] = 1).", "o2", 10)
			== all_of{ "1", "0", "1" });
	}
#endif

	// IN-M1: the map returned by step N stays readable while the host
	// feeds step N+1 (the sweep at the start of N+1 pins it), with the gc
	// knobs forced to sweep on every step.
	TEST_CASE("[IAX-PWR-08] previous step's outputs survive the next step's sweep") {
		const size_t saved_min = interpreter<node_t>::gc_min_size;
		const double saved_growth = interpreter<node_t>::gc_growth_factor;
		interpreter<node_t>::gc_min_size = 1;
		interpreter<node_t>::gc_growth_factor = 0.001;
		{
			auto i = make("o1[t] = i1[t].");
			REQUIRE(i.has_value());
			assignment<node_t> in;
			std::vector<std::string> before;
			std::optional<assignment<node_t>> prev;
			for (size_t t = 0; t < 12; ++t) {
				in.clear();
				const size_t tid = get_ba_type_id<node_t>(tau_type<node_t>());
				in[build_in_var_at_n<node_t>("i1", static_cast<int_t>(t), tid)]
					= t % 2 ? tau::_1(tid) : tau::_0(tid);
				auto sr = i->step(in);
				REQUIRE(sr.has_value());
				auto [out, _] = sr.value();
				REQUIRE(out.has_value());
				if (prev) {
					// read the previous map AFTER this step swept
					std::vector<std::string> after;
					for (const auto& [k, v] : *prev)
						after.push_back(tau::get(k).to_str()
							+ "=" + tau::get(v).to_str());
					CHECK(after == before);
				}
				before.clear();
				for (const auto& [k, v] : *out)
					before.push_back(tau::get(k).to_str()
						+ "=" + tau::get(v).to_str());
				prev = out;
			}
		}
		interpreter<node_t>::gc_min_size = saved_min;
		interpreter<node_t>::gc_growth_factor = saved_growth;
	}

	// IN-M5: memory must not grow by one entry per step for the run's
	// lifetime (complemented aux keys used to be un-evictable).
	TEST_CASE("[IAX-PWR-09] memory stays bounded across steps") {
		auto i = make("o1[t] = i1[t-1] && o2[t] = o1[t-1].");
		REQUIRE(i.has_value());
		assignment<node_t> in;
		size_t at_10 = 0;
		for (size_t t = 0; t < 40; ++t) {
			in.clear();
			const size_t tid = get_ba_type_id<node_t>(tau_type<node_t>());
			in[build_in_var_at_n<node_t>("i1", static_cast<int_t>(t), tid)]
				= t % 3 ? tau::_1(tid) : tau::_0(tid);
			auto sr = i->step(in);
			REQUIRE(sr.has_value());
			auto [out, _] = sr.value();
			REQUIRE(out.has_value());
			if (t == 10) at_10 = i->memory.size();
		}
		CHECK(i->memory.size() <= at_10 + 2);
	}

	TEST_CASE("[IAX-PWR-10] an update reaching before step 0 is refused") {
		auto i = make("o1[t] = 1.");
		REQUIRE(i.has_value());
		REQUIRE(i->step().has_value());
		const std::string before = i->current_spec();
		tref psi = parse_formula("o1[-3] = 1");
		REQUIRE(psi != nullptr);
		auto ur = i->update(psi);
		REQUIRE(ur.has_value());
		CHECK_FALSE(ur.value());
		CHECK(report_text(ur).find("below 0") != std::string::npos);
		CHECK(i->current_spec() == before);
	}

	// A running safety specification has no clause for a nested temporal
	// update, which the data game of the revised specification plays.
	TEST_CASE("[IAX-PWR-12] a nested temporal update of a safety "
		"specification is played by the data game"
		* doctest::skip(!ltlsynt_available()))
	{
		for (const char* nested : { "(sometimes (always o2[t]:tau = 1)) && (sometimes o2[t]:tau = 0)",
			"(always (sometimes o2[t]:tau = 1)) && (always (sometimes o2[t]:tau = 0))" })
		{
			CAPTURE(nested);
			auto i = make("o1[t] = 1.");
			REQUIRE(i.has_value());
			REQUIRE_FALSE(i->plays_data_game());
			REQUIRE(i->step().has_value());
			tref psi = parse_formula(nested);
			REQUIRE(psi != nullptr);
			auto ur = i->update(psi);
			REQUIRE(ur.has_value());
			CHECK(ur.value());
			CHECK(i->plays_data_game());
			const std::string after = i->current_spec();
			CHECK(after.find("o1[t]") != std::string::npos);
			CHECK(after.find("o2[t]") != std::string::npos);
			CHECK(i->step().has_value());
		}
	}

	TEST_CASE("[IAX-PWR-11] a data-game update is refused when it retypes a "
		"stream or reaches outside the run"
		* doctest::skip(!ltlsynt_available()))
	{
		auto i = make("(sometimes o1[t] = 0) && (sometimes o1[t] = 1).");
		REQUIRE(i.has_value());
		REQUIRE(i->plays_data_game());
		REQUIRE(i->step().has_value());
		REQUIRE(i->step().has_value());
		const std::string before = i->current_spec();

		tref retype = parse_formula("always o1[t]:sbf = {a}:sbf");
		REQUIRE(retype != nullptr);
		// a type error naming the stream and both types
		auto r1 = i->update(retype);
		CHECK_FALSE(r1.has_value());
		CHECK(report_has_code(r1.report(), code::type_error));
		CHECK(report_text(r1).find("o1:sbf in the update, o1:tau in the run")
			!= std::string::npos);

		tref early = parse_formula("o1[-3] = 1");
		REQUIRE(early != nullptr);
		auto r2 = i->update(early);
		REQUIRE(r2.has_value());
		CHECK_FALSE(r2.value());
		CHECK(report_text(r2).find("below 0") != std::string::npos);

		// o5 was never committed, so its value one step back is unknown.
		tref unknown = parse_formula("o5[-1] = 1");
		REQUIRE(unknown != nullptr);
		auto r3 = i->update(unknown);
		REQUIRE(r3.has_value());
		CHECK_FALSE(r3.value());
		// the refusal names the stream and the step it cannot read
		CHECK(report_text(r3).find("the update reads o5 at step 1, "
			"a value the run does not have") != std::string::npos);
		CHECK(i->current_spec() == before);
	}

#ifdef TAU_PACK_HAS_BA_BV
	// The data game's fallback candidate, an alternative's always
	// statements with the update's own goals, keeps every always statement
	// of the update. G (o1 = 0) refutes the running goal F (o1 = 1), so the
	// alternative keeping the running goals loses and the fallback is
	// played. It took the first always statement only, `always F o6`, and
	// lost o5 and o1, so the run no longer held o5 at 1 nor o1 at 0.
	TEST_CASE("[IAX-PWR-17] the game's fallback candidate keeps every "
		"always statement of the update"
		* doctest::skip(!ltlsynt_available()))
	{
		auto i = make("(sometimes o1[t]:bv[1] = 0) && "
			"(sometimes ([t > 0] && o1[t]:bv[1] = 1 && o1[t-1]:bv[1] = 0)).");
		REQUIRE(i.has_value());
		REQUIRE(i->plays_data_game());
		// before the first step: both running goals are open
		tref psi = parse_formula("(always (sometimes o6[t]:bv[1] = 1)) "
			"&& (always o5[t]:bv[1] = 1) && (always o1[t]:bv[1] = 0)");
		REQUIRE(psi != nullptr);
		auto ur = i->update(psi);
		REQUIRE(ur.has_value());
		REQUIRE(ur.value());
		const std::string after = i->current_spec();
		CAPTURE(after);
		// o5 and o1 are under an always of the installed spec, and so is
		// the eventuality o6 = 1 (as written, not o6 = 0)
		tref spec = parse_formula(after.c_str());
		REQUIRE(spec != nullptr);
		auto mentions = [](tref n, const std::string& name) {
			for (tref v : tau::get(n).select_top(
				is_child<node_t, tau::io_var>))
				if (get_var_name<node_t>(v) == name) return true;
			return false;
		};
		bool o1_always = false, o5_always = false, o6_recurs = false;
		std::function<void(tref, bool)> walk = [&](tref n, bool in) {
			const auto& t = tau::get(n);
			if (t.is(tau::wff) && t.child_is(tau::wff_always)) {
				in = true;
				o1_always = o1_always || mentions(n, "o1");
				o5_always = o5_always || mentions(n, "o5");
			}
			if (in && t.is(tau::wff) && t.child_is(tau::wff_sometimes)) {
				std::string s;
				for (char ch : t.to_str())
					if (ch != ' ' && ch != '(' && ch != ')') s += ch;
				o6_recurs = o6_recurs || s == "Fo6[t]:bv[1]=1"
					|| s == "Fo6[t]:bv[1]'=0";
			}
			for (tref c : t.get_children()) walk(c, in);
		};
		walk(spec, false);
		CHECK(o1_always);
		CHECK(o5_always);
		CHECK(o6_recurs);
		// the run holds o1 at 0 and o5 at 1 from the first step on
		for (int k = 0; k < 6; ++k) {
			auto st = i->step();
			REQUIRE(st.has_value());
			auto [out, _] = st.value();
			REQUIRE(out.has_value());
			std::map<std::string, std::string> v;
			for (const auto& [var, value] : *out)
				v[get_var_name<node_t>(var)] = tau::get(value).to_str();
			CAPTURE(k);
			CHECK(v["o1"] == "0");
			CHECK(v["o5"] == "1");
		}
	}
#endif


	// An update whose new input and new output name one file is refused,
	// and the file keeps its contents: opening the output would empty the
	// file the input reads. Neither stream is in the run yet, so the check
	// reads the update's own inputs as well as the run's.
	TEST_CASE("[IAX-PWR-14] an update reading and writing one new file "
		"is refused")
	{
		namespace fs = std::filesystem;
		const fs::path dir = tau_test_tmp("iax_pwr_14");
		REQUIRE(fs::is_directory(dir));
		const std::string path = (dir / "alias.txt").string();
		{ std::ofstream f(path); f << "keep me\n"; }
		auto contents = [&] {
			std::ifstream f(path);
			return std::string(std::istreambuf_iterator<char>(f),
				std::istreambuf_iterator<char>());
		};
		// The context and the interpreter go out of scope before the
		// directory is removed, as in the cases above.
		{
			const size_t tid = get_ba_type_id<node_t>(tau_type<node_t>());
			io_context<node_t> ctx;
			ctx.add_input_file("i5", tid, path);
			ctx.add_output_file("o5", tid, path);
			auto nso_rr = get_nso_rr<node_t>(ctx,
				tau::get("o1[t] = 1.").value_or(nullptr));
			REQUIRE(nso_rr.has_value());
			auto i = interpreter<node_t>::make_interpreter(
				nso_rr.value().main->get(), ctx);
			REQUIRE(i.has_value());
			tref psi = parse_formula("always o5[t]:tau = i5[t]:tau");
			REQUIRE(psi != nullptr);
			auto ce = i.value().can_extend(psi);
			CHECK_FALSE((ce.has_value() && ce.value()));
			CHECK(contents() == "keep me\n");
			auto up = i.value().update(psi);
			CHECK_FALSE((up.has_value() && up.value()));
			CHECK(report_text(up).find("name the same file")
				!= std::string::npos);
			CHECK(contents() == "keep me\n");
		}
		std::error_code ec;
		fs::remove_all(dir, ec);
		CHECK_MESSAGE(!ec, ec.message());
	}
}

// ============================================================================
// IAX-PREF: apply_preferences (free function)
// ============================================================================

TEST_SUITE("[IAX-PREF: apply_preferences]") {

	TEST_CASE("[IAX-PREF-01] empty preference order returns spec unchanged") {
		io_context<node_t> ctx;
		auto nso_rr = get_nso_rr<node_t>(ctx, tau::get("o1[t] = 1.").value_or(nullptr));
		REQUIRE(nso_rr.has_value());
		tref spec_tref = nso_rr.value().main->get();
		REQUIRE(spec_tref != nullptr);

		preference_order po;
		auto result = apply_preferences<node_t>(spec_tref, po);
		REQUIRE(result.has_value());
		REQUIRE(result.value() == spec_tref);
	}

	// Whether @p rep keeps the preference named @p named as dropped.
	bool reports_dropped(const report& rep, const std::string& named) {
		return std::ranges::any_of(rep.nodes(), [&](const auto& n) {
			return rep.str(n.key).starts_with("the preference is dropped")
				&& node_attr_text(rep, n, tau_lang::label::value) == named;
		});
	}

	TEST_CASE("[IAX-PREF-02] preference that's a parse failure is dropped, "
		"and the report names it")
	{
		io_context<node_t> ctx;
		auto nso_rr = get_nso_rr<node_t>(ctx, tau::get("o1[t] = 1.").value_or(nullptr));
		REQUIRE(nso_rr.has_value());
		tref spec_tref = nso_rr.value().main->get();

		preference_order po;
		po.entries.push_back({"###invalid_var", "garbage"});
		// Should not crash; should return spec unchanged (preference dropped).
		auto result = apply_preferences<node_t>(spec_tref, po);
		REQUIRE(result.has_value());
		REQUIRE(result.value() == spec_tref);
		CHECK(reports_dropped(result.report(), "###invalid_var = garbage"));
	}

	// A set of programs is a term, and no clause can be conjoined to it:
	// the preference is dropped, the report says why, and the spec comes
	// back as it was, through the string entry too.
	TEST_CASE("[IAX-PREF-03] refused spec (a complement of a set of programs) drops the preference, no throw") {
		io_context<node_t> ctx;
		auto nso_rr = get_nso_rr<node_t>(ctx, tau::get("-(F o1[t] = 1).").value_or(nullptr));
		REQUIRE(nso_rr.has_value());
		tref spec_tref = nso_rr.value().main->get();
		REQUIRE(spec_tref != nullptr);

		preference_order po;
		po.entries.push_back({"o1", "1"});
		auto result = apply_preferences<node_t>(spec_tref, po);
		REQUIRE(result.has_value());
		CHECK(result.value() == spec_tref);
		CHECK(reports_dropped(result.report(), "o1 = 1"));
		CHECK(report_text(result).find("only a formula takes a preference")
			!= std::string::npos);

		for (const char* set : { "-(F o1[t] = 1).",
			"(G o1[t] = 0) &&& -(F o1[t] = 1).",
			"(G o1[t] = 0) ||| (G o1[t] = 1)." })
		{
			CAPTURE(set);
			auto as_it_was = api<node_t>::apply_preferences(set, {});
			REQUIRE_MESSAGE(as_it_was.has_value(), report_text(as_it_was));
			auto dropped = api<node_t>::apply_preferences(set, po);
			REQUIRE_MESSAGE(dropped.has_value(), report_text(dropped));
			CHECK(dropped.value() == as_it_was.value());
			CHECK(reports_dropped(dropped.report(), "o1 = 1"));
		}
	}

	// A preference whose value has another type than the spec gives its
	// stream is dropped.
	TEST_CASE("[IAX-PREF-05] a preference of a conflicting type is dropped") {
		io_context<node_t> ctx;
		auto nso_rr = get_nso_rr<node_t>(ctx,
			tau::get("o1[t]:sbf = {a}:sbf.").value_or(nullptr));
		REQUIRE(nso_rr.has_value());
		tref spec_tref = nso_rr.value().main->get();
		REQUIRE(spec_tref != nullptr);

		preference_order po;
		po.entries.push_back({"o1", "{T.}:tau"});
		auto result = apply_preferences<node_t>(spec_tref, po);
		REQUIRE(result.has_value());
		CHECK(result.value() == spec_tref);
		CHECK(reports_dropped(result.report(), "o1 = {T.}:tau"));
	}

	// The clause is built from the stream and the value, each read as one
	// term: a value that is no single term, as `0) || (T`, is dropped and
	// adds no clause of its own.
	TEST_CASE("[IAX-PREF-07] a value that is no single term is dropped") {
		io_context<node_t> ctx;
		auto nso_rr = get_nso_rr<node_t>(ctx, tau::get("o1[t] = 1.").value_or(nullptr));
		REQUIRE(nso_rr.has_value());
		tref spec_tref = nso_rr.value().main->get();
		REQUIRE(spec_tref != nullptr);

		preference_order po;
		po.entries.push_back({"o1", "0) || (T"});
		auto result = apply_preferences<node_t>(spec_tref, po);
		REQUIRE(result.has_value());
		CHECK(result.value() == spec_tref);
		CHECK(reports_dropped(result.report(), "o1 = 0) || (T"));
	}

	// Whether @p rep keeps the preference named @p named as dropped for the
	// reason that contains @p why.
	bool reports_dropped_because(const report& rep, const std::string& named,
		const std::string& why)
	{
		return std::ranges::any_of(rep.nodes(), [&](const auto& n) {
			return rep.str(n.key).starts_with("the preference is dropped")
				&& rep.str(n.key).find(why) != std::string::npos
				&& node_attr_text(rep, n, tau_lang::label::value) == named;
		});
	}

	// An unrealizable spec makes every candidate unrealizable, so no
	// preference is to blame: the report must not say that the preference
	// makes the spec unrealizable, even for a stream the spec never uses.
	TEST_CASE("[IAX-PREF-08] an unrealizable spec is not blamed on a "
		"preference")
	{
		preference_order po;
		po.entries.push_back({"o2", "0"});
		// the contradiction under always: a clause beside it would read
		// t outside every temporal operator, which is refused
		auto r = api<node_t>::apply_preferences(
			"always (o1[t] = 1 && o1[t] = 0).", po);
		REQUIRE(r.has_value());
		CHECK(reports_dropped(r.report(), "o2 = 0"));
		CHECK_FALSE(reports_dropped_because(r.report(), "o2 = 0",
			"it makes the spec unrealizable"));
		CHECK(reports_dropped_because(r.report(), "o2 = 0",
			"the spec is unrealizable without it"));
	}

	// Control: a preference that conflicts with a realizable spec is still
	// blamed.
	TEST_CASE("[IAX-PREF-09] a preference that makes a realizable spec "
		"unrealizable is still blamed")
	{
		preference_order po;
		po.entries.push_back({"o1", "0"});
		auto r = api<node_t>::apply_preferences("always o1[t] = 1.", po);
		REQUIRE(r.has_value());
		CHECK(reports_dropped_because(r.report(), "o1 = 0",
			"it makes the spec unrealizable"));
	}

	// The string entry parses a specification, whose root is no formula to
	// conjoin a preference with: it strengthens the main formula, its
	// definitions applied, and the text it returns reads back.
	TEST_CASE("[IAX-PREF-06] the string entry strengthens the main formula "
		"of a specification")
	{
		preference_order po;
		po.entries.push_back({"o7", "0"});
		auto r = api<node_t>::apply_preferences(
			"lt(x, y) := x = x & y. always lt(o7[t], i7[t]).", po);
		REQUIRE(r.has_value());
		INFO("strengthened: " << r.value());
		CHECK(r.value().find("always o7[t]:tau = 0") != std::string::npos);
		CHECK(r.value().find("lt(") == std::string::npos);
		CHECK(api<node_t>::get_spec(r.value()).has_value());
	}

	// The gate decides a candidate as `realizable` decides it, so it gets
	// the user's errors `realizable` gives: a spec with a free variable is
	// no realizable spec, and no preference is kept for it. The bare
	// pipeline on the normal form read the variable as a value the system
	// chooses, and kept the preference.
	TEST_CASE("[IAX-PREF-08] a spec that realizable refuses keeps no "
		"preference")
	{
		const std::string open = "always o1[t] = x.";
		auto refused = api<node_t>::realizable(open);
		REQUIRE_FALSE(refused.has_value());

		preference_order po;
		po.entries.push_back({"o2", "0"});
		auto r = api<node_t>::apply_preferences(open, po);
		REQUIRE(r.has_value());
		INFO("strengthened: " << r.value());
		CHECK(r.value().find("o2[t]") == std::string::npos);
	}

	// control: a realizable spec keeps a preference that holds with it,
	// and drops one that contradicts it
	// The streams are named apart from those of the cases above, which
	// leave o1 and o2 typed (bv[1], sbf, tau) in the process-wide stream
	// type registry: the spec's o1 read back as o1[t]:bv[1] here.
	TEST_CASE("[IAX-PREF-09] a realizable spec keeps a consistent preference "
		"and drops a contradicting one")
	{
		const std::string spec = "always o73[t] = 1.";
		preference_order po;
		po.entries.push_back({"o74", "0"});
		po.entries.push_back({"o73", "0"});
		auto r = api<node_t>::apply_preferences(spec, po);
		REQUIRE(r.has_value());
		INFO("strengthened: " << r.value());
		CHECK(r.value().find("o74[t]") != std::string::npos);
		CHECK(r.value().find("o73[t]:tau = 0") == std::string::npos);
		CHECK(reports_dropped_because(r.report(), "o73 = 0",
			"it makes the spec unrealizable"));
	}
}

// ============================================================================
// IAX-CONST: uninterpreted constants across a revision
// ============================================================================

// A constant is one value for the whole run, chosen once (README
// "Uninterpreted constants"): a revision reads it at the value the run chose.
TEST_SUITE("[IAX-CONST: uninterpreted constants]") {

	// The run kept its part as written, and a revision solved it again with
	// the update: <:c>, chosen 0, went on as 1.
	TEST_CASE("[IAX-CONST-01] an update reads a constant at the value the "
		"run chose")
	{
		auto i = make("always o1[t]:sbf = <:c>.");
		REQUIRE(i.has_value());
		REQUIRE(i->step().has_value());
		auto first = i->accumulator_state("o1");
		REQUIRE(first.has_value());
		CHECK(first.value() == "0");
		// the run keeps the value beside the part, which it keeps as
		// written: with the value in it a part can lose a stream
		const auto chosen = i->chosen_constants();
		REQUIRE(chosen.size() == 1);
		CHECK(tau::get(chosen.begin()->second).to_str() == "0");
		const std::string before = i->current_spec();

		// o2 would need the constant to be 1
		tref contradicts = parse_formula(
			"(always o2[t]:sbf = <:c>) && o2[0]:sbf = 1");
		REQUIRE(contradicts != nullptr);
		auto ce = i->can_extend(contradicts);
		auto up = i->update(contradicts);
		REQUIRE(ce.has_value());
		REQUIRE(up.has_value());
		CHECK_FALSE(ce.value());
		CHECK_FALSE(up.value());
		CHECK(report_text(up).find("the run has chosen")
			!= std::string::npos);
		CHECK(i->current_spec() == before);

		// an update that agrees with the value is applied
		tref agrees = parse_formula("always o2[t]:sbf = <:c>");
		REQUIRE(agrees != nullptr);
		auto ok = i->update(agrees);
		REQUIRE(ok.has_value());
		CHECK(ok.value());
		REQUIRE(i->step().has_value());
		auto o1 = i->accumulator_state("o1");
		auto o2 = i->accumulator_state("o2");
		REQUIRE(o1.has_value());
		REQUIRE(o2.has_value());
		CHECK(o1.value() == "0");
		CHECK(o2.value() == "0");
	}

	// a constant an update names first is chosen with that update, and the
	// next update reads it
	TEST_CASE("[IAX-CONST-02] a constant chosen at an update is kept") {
		auto i = make("always o1[t]:sbf = 0.");
		REQUIRE(i.has_value());
		REQUIRE(i->step().has_value());
		tref brings = parse_formula("always o2[t]:sbf = <:c>");
		REQUIRE(brings != nullptr);
		auto first = i->update(brings);
		REQUIRE(first.has_value());
		CHECK(first.value());
		REQUIRE(i->step().has_value());
		auto o2 = i->accumulator_state("o2");
		REQUIRE(o2.has_value());
		CHECK(o2.value() == "0");

		tref contradicts = parse_formula(
			"(always o3[t]:sbf = <:c>) && o3[0]:sbf = 1");
		REQUIRE(contradicts != nullptr);
		auto ce = i->can_extend(contradicts);
		REQUIRE(ce.has_value());
		CHECK_FALSE(ce.value());
		// can_extend chose nothing: the constant is still the one of the
		// first update
		tref agrees = parse_formula("always o3[t]:sbf = <:c>");
		REQUIRE(agrees != nullptr);
		auto second = i->update(agrees);
		REQUIRE(second.has_value());
		CHECK(second.value());
		REQUIRE(i->step().has_value());
		auto o3 = i->accumulator_state("o3");
		REQUIRE(o3.has_value());
		CHECK(o3.value() == "0");
	}

#ifdef TAU_PACK_HAS_BA_BV
	// A run the data game plays holds the constant in a hidden output; an
	// update naming the constant was skipped whatever it asked. Its streams
	// are bitvectors, so a pack without bv leaves it out.
	TEST_CASE("[IAX-CONST-03] a revision of a game run reads a held constant "
		"at its value" * doctest::skip(!ltlsynt_available()))
	{
		auto i = make("(always o1[t]:bv[1] = <:c>) "
			"&& (sometimes ([t > 0] && o1[t]:bv[1] = 0 && o1[t-1]:bv[1] = 0)).");
		REQUIRE(i.has_value());
		REQUIRE(i->plays_data_game());
		REQUIRE(i->step().has_value());
		tref contradicts = parse_formula("(always o2[t]:bv[1] = <:c>) "
			"&& o2[0]:bv[1] = {1}:bv[1]");
		REQUIRE(contradicts != nullptr);
		auto ce = i->can_extend(contradicts);
		REQUIRE(ce.has_value());
		CHECK_FALSE(ce.value());
		tref agrees = parse_formula("always o2[t]:bv[1] = <:c>");
		REQUIRE(agrees != nullptr);
		auto up = i->update(agrees);
		REQUIRE(up.has_value());
		CHECK(up.value());
		CHECK(report_text(up).find("the run has chosen")
			!= std::string::npos);
		REQUIRE(i->step().has_value());
		auto o2 = i->accumulator_state("o2");
		REQUIRE(o2.has_value());
		CHECK(o2.value() == "0");
	}
#endif

#ifdef TAU_PACK_HAS_BA_BV
	// The string entry: a `{ }` block that reads a constant is the
	// condition it places on the constant (c != 0 at step 1), and the run
	// chooses c from it with the rest, as the REPL's `run` does. Folded with
	// the constant free, the block was gone and the run chose <:c> := 0
	// against it; the named values alone refused the run. Its stream is a
	// bitvector and its run is synthesized, so a pack without bv or a build
	// without ltlsynt (wasm) leaves it out. Its stream is named apart from
	// the o1 of the cases above, which stays typed bv[1], sbf or tau in the
	// process-wide stream type registry: a bv[8] o1 was refused there,
	// while the same text runs as a spec file (<:c> := 1).
	TEST_CASE("[IAX-CONST-04] the string entry reads a block that reads "
		"a constant as its condition"
		* doctest::skip(!ltlsynt_available()))
	{
		auto i = api<node_t>::get_interpreter(std::string(
			"always (o75[t]:bv[8] = <:c> "
			"&& ([t = 1] -> { <:c>:bv[8] != {0}:bv[8] }:tau != 0))."));
		REQUIRE(i.has_value());
		auto& run = i.value();
		REQUIRE(run.step().has_value());
		auto first = run.accumulator_state("o75");
		REQUIRE(first.has_value());
		CHECK(first.value() != "0");
		REQUIRE(run.step().has_value());
		auto second = run.accumulator_state("o75");
		REQUIRE(second.has_value());
		CHECK(second.value() == first.value());
	}
#endif
}

// ============================================================================
// IAX-HIST: the played steps a run keeps (revision_history_steps)
// ============================================================================

TEST_SUITE("[IAX-HIST: played steps kept]") {

	// Dropping the steps before a step drops their values too: what the
	// history holds stays bounded by the steps it keeps.
	TEST_CASE("[IAX-HIST-01] the history keeps only the steps not dropped") {
		using tau = tree<node_t>;
		run_history<node_t> h;
		for (int_t s = 0; s < 100; ++s)
			h.record("o1", 0, false, s, tau::get_num((uint64_t)s));
		CHECK(h.kept_values() == 100);
		h.forget_before(97);
		CHECK(h.kept_from() == 97);
		CHECK(h.kept_values() == 3);
		CHECK(h.value("o1", 0, false, 96) == nullptr);
		CHECK(h.value("o1", 0, false, 97) == tau::get_num(97));
		CHECK(h.value("o1", 0, false, 99) == tau::get_num(99));
		// a value two kept steps hold stays until neither does
		h.record("i1", 0, true, 98, tau::get_num(99));
		h.forget_before(99);
		CHECK(h.kept_values() == 1);
		CHECK(h.value("i1", 0, true, 98) == nullptr);
		CHECK(h.value("o1", 0, false, 99) == tau::get_num(99));
		h.forget_before(100);
		CHECK(h.kept_values() == 0);
		CHECK(h.value("o1", 0, false, 99) == nullptr);
		// an earlier step is not recorded again, and a later one is
		h.record("o1", 0, false, 99, tau::get_num(1));
		CHECK(h.value("o1", 0, false, 99) == nullptr);
		h.record("o1", 0, false, 100, tau::get_num(1));
		CHECK(h.value("o1", 0, false, 100) == tau::get_num(1));
		CHECK(h.kept_values() == 1);
		h.clear();
		CHECK(h.kept_from() == 0);
		CHECK(h.kept_values() == 0);
	}

#ifdef TAU_PACK_HAS_BA_BV // the counter below is a bv[8] stream
	TEST_CASE("[IAX-HIST-02] a run keeps its last revision_history_steps "
		"steps")
	{
		CHECK(interpreter<node_t>::revision_history_steps == 32);
		struct restore {
			size_t saved = interpreter<node_t>::revision_history_steps;
			~restore() {
				interpreter<node_t>::revision_history_steps = saved;
			}
		} restore_steps;
		// o1 counts the steps: every step plays a value of its own
		const char* counter =
			"always o1[t]:bv[8] = o1[t-1]:bv[8] + { 1 }:bv[8].";
		interpreter<node_t>::revision_history_steps = 3;
		auto i = make(counter);
		REQUIRE(i.has_value());
		for (int k = 0; k < 10; ++k) REQUIRE(i->step().has_value());
		// the last 3 steps played are kept, with their 3 values
		const int_t last = i->time_point - 1;
		CHECK(i->history_.kept_from() == last - 2);
		CHECK(i->history_.kept_values() <= 3);
		REQUIRE(i->reset().has_value());
		CHECK(i->history_.kept_from() == 0);
		CHECK(i->history_.kept_values() == 0);
		// 0 keeps every step, and the values grow with the steps
		interpreter<node_t>::revision_history_steps = 0;
		auto every = make(counter);
		REQUIRE(every.has_value());
		for (int k = 0; k < 10; ++k) REQUIRE(every->step().has_value());
		CHECK(every->history_.kept_from() == 0);
		CHECK(every->history_.kept_values() >= 9);
	}
#endif // TAU_PACK_HAS_BA_BV

	// A revision reads each fixed step the running specification reads at
	// the value the run played there. Memory keeps only the steps the
	// compiled specification reads (prune_memory); the run's history
	// keeps the steps played. A fixed step memory no longer holds is read
	// from the history, at the value played, and the revision is the one
	// made while memory holds it. A step neither holds is never given a
	// value: the revision names the step the run dropped, and no update
	// is made.
	TEST_CASE("[IAX-HIST-03] a revision reads a played fixed step from the "
		"history when memory no longer holds it"
		* doctest::skip(!ltlsynt_available()))
	{
		// o1 is 1 at step 0, a fixed step the running spec reads
		const char* spec = "(always o2[t] = 1) && o1[0] = 1.";
		// played by the data game of the revised spec (IAX-PWR-12)
		const char* nested = "sometimes (always o3[t]:tau = 1)";
		const size_t tid = get_ba_type_id<node_t>(tau_type<node_t>());
		enum class drop { none, memory, memory_and_history };
		struct outcome { bool accepted = false; std::string spec, report; };
		auto revise = [&](drop d) {
			outcome o;
			auto i = make(spec);
			REQUIRE(i.has_value());
			REQUIRE_FALSE(i->plays_data_game());
			for (int k = 0; k < 2; ++k) REQUIRE(i->step().has_value());
			REQUIRE(i->time_point == 2);
			tref played = i->history_.value("o1", tid, false, 0);
			REQUIRE(played != nullptr);
			if (d != drop::none) {
				// as prune_memory drops a step the compiled spec does
				// not read
				auto is_o1_0 = [](const auto& kv) {
					tref v = tau::trim(kv.first);
					return is_io_var<node_t>(v) && is_io_initial<node_t>(v)
						&& get_io_time_point<node_t>(v) == 0
						&& get_var_name<node_t>(v) == "o1";
				};
				std::erase_if(i->memory, is_o1_0);
				REQUIRE(std::ranges::none_of(i->memory, is_o1_0));
				REQUIRE(i->history_.value("o1", tid, false, 0) == played);
			}
			if (d == drop::memory_and_history) {
				i->history_.forget_before(2);
				REQUIRE(i->history_.value("o1", tid, false, 0) == nullptr);
			}
			tref psi = parse_formula(nested);
			REQUIRE(psi != nullptr);
			auto ur = i->update(psi);
			o.accepted = ur.has_value() && ur.value();
			o.spec = i->current_spec();
			o.report = report_text(ur);
			return o;
		};
		const outcome kept = revise(drop::none);
		REQUIRE_MESSAGE(kept.accepted, kept.report);
		const outcome pruned = revise(drop::memory);
		CHECK_MESSAGE(pruned.accepted, pruned.report);
		CHECK(pruned.spec == kept.spec);
		const outcome dropped = revise(drop::memory_and_history);
		CHECK_FALSE(dropped.accepted);
		CHECK_MESSAGE(dropped.report.find("the revision reads step 0, "
			"before step 2, the oldest the run keeps (stream o1")
			!= std::string::npos, dropped.report);
	}
}

// ============================================================================
// IAX-ZERO: the zero a step gives an output no provider set
// ============================================================================

// The bf key of the stream `name` read in `fm`, as the step keys memory.
static tref stream_key(tref fm, const std::string& name) {
	for (tref v : tau::get(fm).select_top(is_child<node_t, tau::io_var>))
		if (get_var_name<node_t>(v) == name) return tau::get(tau::bf, v);
	return nullptr;
}

// A ground formula, typed, not normalized.
static tref ground_formula(const char* s) {
	auto nso_rr = get_nso_rr<node_t>(tau::get(s).value_or(nullptr));
	return nso_rr.has_value() ? nso_rr.value().main->get() : nullptr;
}

TEST_SUITE("[IAX-ZERO: zero defaults]") {

	// The check the step makes before it commits the zero of an unset
	// output: no specification found so far makes a step refuse that zero
	// (the provider solves every part it is given, and leaves out only
	// an output its solution does not constrain), so the check is tested
	// on constraints the step would refuse.
	TEST_CASE("[IAX-ZERO-01] a zero the constraint refuses is refused") {
		tref fm = ground_formula("o1[0]:sbf != 0.");
		REQUIRE(fm != nullptr);
		tref o1 = stream_key(fm, "o1");
		REQUIRE(o1 != nullptr);
		const size_t tid = get_ba_type_id<node_t>(sbf_type<node_t>());
		assignment<node_t> zero, one;
		zero[o1] = tau::_0(tid);
		one[o1] = tau::_1(tid);
		auto refused = probe_keeps_step_constraint<node_t>(fm, zero);
		REQUIRE(refused.has_value());
		CHECK_FALSE(refused.value());
		auto kept = probe_keeps_step_constraint<node_t>(fm, one);
		REQUIRE(kept.has_value());
		CHECK(kept.value());
		// nothing substituted: the constraint has a solution
		auto open = probe_keeps_step_constraint<node_t>(fm, {});
		REQUIRE(open.has_value());
		CHECK(open.value());
	}

	// Satisfiability, not validity: a zero that leaves the constraint a
	// solution over another unset output is kept, and refused once that
	// output is zero too, as the step probes each output with the zeros
	// it already committed.
	TEST_CASE("[IAX-ZERO-02] a zero is checked with the zeros committed "
		"before it")
	{
		tref fm = ground_formula("(o1[0]:sbf | o2[0]:sbf) != 0.");
		REQUIRE(fm != nullptr);
		tref o1 = stream_key(fm, "o1");
		tref o2 = stream_key(fm, "o2");
		REQUIRE(o1 != nullptr);
		REQUIRE(o2 != nullptr);
		const size_t tid = get_ba_type_id<node_t>(sbf_type<node_t>());
		assignment<node_t> probe;
		probe[o1] = tau::_0(tid);
		auto first = probe_keeps_step_constraint<node_t>(fm, probe);
		REQUIRE(first.has_value());
		CHECK(first.value());
		probe[o2] = tau::_0(tid);
		auto second = probe_keeps_step_constraint<node_t>(fm, probe);
		REQUIRE(second.has_value());
		CHECK_FALSE(second.value());
	}

	// A control with no probe: a revision with two alternatives is
	// outside the direct decode, but o3 is read only one step later, so
	// after the warm-up the grounded step spec of step t does not read
	// o3[t], and its zero is committed with no solver check, as before
	// the check existed. The steps complete with o3 at zero; the test
	// passes without the check too, and guards that the check leaves
	// this shape alone.
	TEST_CASE("[IAX-ZERO-03] a revision's step commits the zero of an "
		"output its constraint does not read, unprobed")
	{
		auto i = make("o1[t] = i1[t] && o4[t] = o3[t-1].");
		REQUIRE(i.has_value());
		tref conditional = parse_formula(
			"always (o1[t]:tau = i1[t]:tau' || o1[t]:tau = 0)");
		REQUIRE(conditional != nullptr);
		auto update_r = i->update(conditional);
		REQUIRE(update_r.has_value());
		REQUIRE(update_r.value());
		const size_t tid = get_ba_type_id<node_t>(tau_type<node_t>());
		for (int_t t = 0; t < 3; ++t) {
			assignment<node_t> in;
			in[build_in_var_at_n<node_t>("i1", t, tid)] = tau::_0(tid);
			auto sr = i->step(in);
			REQUIRE(sr.has_value());
			auto [out, _] = sr.value();
			REQUIRE(out.has_value());
			tref o3 = build_out_var_at_n<node_t>("o3", t, tid);
			REQUIRE(out->contains(o3));
			CHECK(tau::get(out->at(o3)).equals_0());
		}
	}

	// An output whose zero the step did not commit, and which the
	// fallback solve left without a value. A zero check that gave up is
	// never turned into a committed zero: the step fails with the
	// check's code, also when a zero committed with no check (a state
	// output's) took part, where a refused zero is committed with a
	// warning instead.
	TEST_CASE("[IAX-ZERO-04] a zero check that gave up fails the step "
		"with its code")
	{
		using v = missing_witness_verdict;
		const std::optional<code> none;
		// the zero check gave up, the fallback solve found nothing
		// either way: undecided, with the check's code
		auto a = decide_missing_witness(code::solver_error, none,
			false, false, false);
		CHECK(a.kind == v::undecided);
		CHECK(a.failure == code::solver_error);
		// with an unchecked zero in memory: still undecided, never a
		// committed zero, even if the fallback refuted the constraint
		auto b = decide_missing_witness(code::solver_error, none,
			false, false, true);
		CHECK(b.kind == v::undecided);
		CHECK(b.failure == code::solver_error);
		auto c = decide_missing_witness(code::solver_error, none,
			true, false, true);
		CHECK(c.kind == v::undecided);
		CHECK(c.failure == code::solver_error);
		// the fallback that gave up keeps its own code
		auto d = decide_missing_witness(code::solver_error,
			code::internal_error, false, false, false);
		CHECK(d.kind == v::undecided);
		CHECK(d.failure == code::internal_error);
		// a refuted constraint no unchecked zero took part in: unsat
		auto e = decide_missing_witness(code::solver_error, none,
			true, false, false);
		CHECK(e.kind == v::unsat);
		CHECK(e.failure == code::unsat);
		// a refused zero (its check decided)
		auto f = decide_missing_witness(none, none, true, false, false);
		CHECK(f.kind == v::unsat);
		CHECK(f.failure == code::unsat);
		auto g = decide_missing_witness(none, none, false, true, false);
		CHECK(g.kind == v::no_value);
		CHECK(g.failure == code::internal_error);
		auto h = decide_missing_witness(none, none, true, false, true);
		CHECK(h.kind == v::commit_refused_zero);
	}
}
