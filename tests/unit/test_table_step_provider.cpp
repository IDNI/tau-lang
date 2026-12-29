// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Parity tests for table_step_provider: build a strategy + baked atoms
// in-process from a real solve_ltl_aba solution (no `tau compile`, no
// emitted C++), drive it through make_table_interpreter, and check its
// per-step outputs against the ordinary solve-provider interpreter on the
// same spec and the same input sequence.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "table_step_provider.h"
#include "cpp_codegen.h"
#include "ltl_aba.h"

#include <map>
#include <memory>
#include <sstream>

using namespace idni::tau_lang;

// These cases are about the LTL pipeline. The environment can run them on the
// direct fixpoint route instead.
[[maybe_unused]] static const int pipeline_by_default =
	setenv("TAU_LTL_FIXPOINT_ROUTE", "off", 0);

namespace {

std::string carrier_type_str() {
	return get_ba_type_name<node_t>(
		get_ba_type_id<node_t>(pack_bool_carrier_type<node_t>())).value();
}

// Parse `spec` (a full ". "-terminated tau spec string) against `ctx` --
// resolves io_vars to the same node identity ctx's registered streams use,
// which raw api<node_t>::get_formula() does not (a bare reparse leaves the
// interpreter unable to match a formula's io_var against ctx.inputs/outputs
// for anything beyond a single output-only spec).
tref parse_against(io_context<node_t>& ctx, const std::string& spec) {
	auto nso = get_nso_rr<node_t>(ctx, tau::get(spec).value_or(nullptr));
	if (!nso.has_value()) return nullptr;
	return nso.value().main->get();
}

// Run `fm` through the ordinary (solve-provider) interpreter for `steps`
// steps against `ctx` (already carrying the input/output streams), and
// return the values written to "o1".
strings run_solve_o1(tref fm, io_context<node_t>& ctx,
	std::shared_ptr<vector_output_stream> o1, size_t steps)
{
	run<node_t>(fm, ctx, steps);
	return o1->get_values();
}

// Same as run_solve_o1, but through a table-mode interpreter driven by
// `provider` instead of re-solving.
strings run_table_o1(std::shared_ptr<table_step_provider<node_t>> provider,
	io_context<node_t>& ctx, std::shared_ptr<vector_output_stream> o1,
	size_t steps, int_t lookback, int_t highest_initial_pos)
{
	// Captured before the move below, as program::run_table does.
	trefs live_probe_atoms = provider->live_probe_atoms();
	auto interp = interpreter<node_t>::make_table_interpreter(
		ctx, std::move(provider), lookback, highest_initial_pos,
		live_probe_atoms);
	REQUIRE(interp.has_value());
	// api<node_t>::step() is the public wrapper around step()+write() --
	// write() itself stays private to interpreter, reached only through it.
	for (size_t k = 0; k < steps; ++k) api<node_t>::step(*interp);
	return o1->get_values();
}

// Parse a single relative-time atom template (e.g. "o1[t]:tau != {T.}:tau.")
// the same shape edge_witness_templates stores: unresolved `t`, no ctx
// needed since ocltl_direct_decode_edge only ever grounds via
// update_to_time_point + rewriter::replace on the raw tref.
tref parse_tmpl_atom(const std::string& src) {
	return get_nso_rr<node_t>(tau::get(src).value_or(nullptr)).value().main->get();
}

// A grounded template atom holds after substituting `sol` in for its free
// vars: either trivially true, or satisfiable once any remaining witness
// (bare uconst) is existentially closed -- same check check_solution uses.
bool atom_holds(tref tmpl, const assignment<node_t>& memory,
	const solution<node_t>& sol, int_t formula_time_point = 0)
{
	auto updated_r = update_to_time_point<node_t>(tmpl, formula_time_point);
	REQUIRE(updated_r.has_value());
	tref updated = updated_r.value();
	tref grounded = rewriter::replace<node_t>(updated, memory);
	tref substituted = rewriter::replace<node_t>(grounded, sol);
	auto check_r = normalizer<node_t>(substituted);
	REQUIRE(check_r.has_value());
	tref check = check_r.value();
	if (tree<node_t>::get(check).equals_T()) return true;
	auto sat_r = is_non_temp_nso_satisfiable<node_t>(check);
	REQUIRE(sat_r.has_value());
	return sat_r.value();
}

} // namespace

TEST_SUITE("table_step_provider") {

	// Every cube of a label is a row of the table, however many there are;
	// a label that does not read refuses the table, as it refuses the
	// generated program: an omitted edge would drop a transition of the
	// strategy from the run. The wide label is the label of the edge 600
	// times over, the same label with 600 times its cubes.
	TEST_CASE("an edge label of many cubes gives a table, and one that does "
		"not read refuses it" * doctest::skip(!ltlsynt_available())) {
		std::string ct = carrier_type_str();
		std::string spec = "G(o1[t]" + ct + " = {1}" + ct
			+ " <-> i1[t]" + ct + " = {1}" + ct + ").";
		size_t carrier_tid = get_ba_type_id<node_t>(
			pack_bool_carrier_type<node_t>());
		io_context<node_t> ctx;
		ctx.add_input("i1", carrier_tid,
			std::make_shared<vector_input_stream>(strings{ "1" }));
		ctx.add_output("o1", carrier_tid,
			std::make_shared<vector_output_stream>());
		tref fm = parse_against(ctx, spec);
		REQUIRE(fm != nullptr);
		auto r = solve_ltl_aba<node_t>(fm);
		REQUIRE(r.has_value());
		auto sol = r.value();
		REQUIRE(sol.has_value());
		REQUIRE(make_table_provider<node_t>(*sol).has_value());
		REQUIRE(!sol->aut.edges.empty());
		REQUIRE(!sol->aut.edges[sol->aut.initial_state].empty());
		auto wide = *sol;
		auto& label = wide.aut.edges[wide.aut.initial_state][0].guard_label;
		const std::string once = "(" + label + ")";
		label = once;
		for (size_t i = 1; i < 600; ++i) label += " | " + once;
		CHECK(make_table_provider<node_t>(wide).has_value());
		auto unread = *sol;
		unread.aut.edges[unread.aut.initial_state][0].guard_label = "0 |";
		CHECK(make_table_provider<node_t>(unread).has_error());
	}

	TEST_CASE("propositional spec: table provider matches the solve provider"
		* doctest::skip(!ltlsynt_available())) {
		std::string ct = carrier_type_str();
		size_t carrier_tid = get_ba_type_id<node_t>(pack_bool_carrier_type<node_t>());
		strings i1_vals = {"1", "0", "1", "1", "0"};
		std::string spec = "G(o1[t]" + ct + " = {1}" + ct
			+ " <-> i1[t]" + ct + " = {1}" + ct + ").";

		io_context<node_t> solve_ctx;
		solve_ctx.add_input("i1", carrier_tid, std::make_shared<vector_input_stream>(i1_vals));
		auto solve_o1 = std::make_shared<vector_output_stream>();
		solve_ctx.add_output("o1", carrier_tid, solve_o1);
		tref fm = parse_against(solve_ctx, spec);
		REQUIRE(fm != nullptr);

		auto r = solve_ltl_aba<node_t>(fm);
		REQUIRE(r.has_value()); // undecided is not "unrealizable"
		auto sol = r.value();
		REQUIRE(sol.has_value());
		auto table = make_table_provider<node_t>(*sol);
		REQUIRE(table.has_value());
		auto [provider, bounds] = table.value();
		REQUIRE(provider != nullptr);
		CHECK(bounds.first == 0);   // no lookback in this spec

		auto solve_vals = run_solve_o1(fm, solve_ctx, solve_o1, 5);

		io_context<node_t> table_ctx;
		table_ctx.add_input("i1", carrier_tid, std::make_shared<vector_input_stream>(i1_vals));
		auto table_o1 = std::make_shared<vector_output_stream>();
		table_ctx.add_output("o1", carrier_tid, table_o1);
		auto table_vals = run_table_o1(provider, table_ctx, table_o1, 5,
			bounds.first, bounds.second);

		REQUIRE(solve_vals.size() == 5);
		CHECK(table_vals == solve_vals);
	}

	// The flag path writes value_constant(carrier, prop ? 1 : 0), so it
	// assumes a carrier atom's prop truth IS the variable's value. A carrier
	// output constrained to 0 is the case where that assumption would show.
	TEST_CASE("a carrier-typed output constrained to 0 is emitted as 0 by "
	          "the table provider"
		* doctest::skip(!ltlsynt_available())) {
		std::string ct = carrier_type_str();
		size_t carrier_tid = get_ba_type_id<node_t>(pack_bool_carrier_type<node_t>());
		std::string spec = "G(o1[t]" + ct + " = {0}" + ct + ").";

		io_context<node_t> solve_ctx;
		auto solve_o1 = std::make_shared<vector_output_stream>();
		solve_ctx.add_output("o1", carrier_tid, solve_o1);
		tref fm = parse_against(solve_ctx, spec);
		REQUIRE(fm != nullptr);

		auto r = solve_ltl_aba<node_t>(fm);
		REQUIRE(r.has_value()); // undecided is not "unrealizable"
		auto sol = r.value();
		REQUIRE(sol.has_value());
		auto table = make_table_provider<node_t>(*sol);
		REQUIRE(table.has_value());
		auto [provider, bounds] = table.value();
		REQUIRE(provider != nullptr);

		auto solve_vals = run_solve_o1(fm, solve_ctx, solve_o1, 3);

		io_context<node_t> table_ctx;
		auto table_o1 = std::make_shared<vector_output_stream>();
		table_ctx.add_output("o1", carrier_tid, table_o1);
		auto table_vals = run_table_o1(provider, table_ctx, table_o1, 3,
			bounds.first, bounds.second);

		REQUIRE(solve_vals.size() == 3);
		for (auto& v : solve_vals) CHECK(v == "0");
		REQUIRE(table_vals.size() == 3);
		for (auto& v : table_vals) CHECK(v == "0");
	}

	// A table program keeps a stream it does not print (one of a program
	// set) in a vector beside its console
	// outputs (streams_of in program_main.cpp): such a stream prints no
	// label, so its longer name does not widen the label column, as in
	// `run`, which writes `o1[0] := 0`. Here the stream kept in a vector is
	// an output the specification writes, so the table plays it.
	TEST_CASE("a stream that is not printed does not widen the label column"
		* doctest::skip(!ltlsynt_available())) {
		std::string ct = carrier_type_str();
		size_t carrier_tid = get_ba_type_id<node_t>(pack_bool_carrier_type<node_t>());
		std::string spec = "G(o1[t]" + ct + " = {0}" + ct
			+ " && olonglabel[t]" + ct + " = {0}" + ct + ").";

		io_context<node_t> solve_ctx;
		solve_ctx.add_output("o1", carrier_tid,
			std::make_shared<vector_output_stream>());
		solve_ctx.add_output("olonglabel", carrier_tid,
			std::make_shared<vector_output_stream>());
		tref fm = parse_against(solve_ctx, spec);
		REQUIRE(fm != nullptr);
		auto r = solve_ltl_aba<node_t>(fm);
		REQUIRE(r.has_value());
		REQUIRE(r.value().has_value());
		auto table = make_table_provider<node_t>(*r.value());
		REQUIRE(table.has_value());
		auto [provider, bounds] = table.value();
		REQUIRE(provider != nullptr);

		io_context<node_t> table_ctx;
		table_ctx.add_output_console("o1", carrier_tid);
		table_ctx.add_output("olonglabel", carrier_tid,
			std::make_shared<vector_output_stream>());
		trefs live_probe_atoms = provider->live_probe_atoms();
		auto interp = interpreter<node_t>::make_table_interpreter(
			table_ctx, provider, bounds.first, bounds.second,
			live_probe_atoms);
		REQUIRE(interp.has_value());
		std::ostringstream printed;
		std::streambuf* saved = std::cout.rdbuf(printed.rdbuf());
		auto stepped = api<node_t>::step_noninteractive(*interp);
		std::cout.rdbuf(saved);
		REQUIRE_MESSAGE(stepped.has_value(), stepped.report());
		CAPTURE(printed.str());
		CHECK(printed.str().find("o1[0] := ") != std::string::npos);
		CHECK(printed.str().find("o1[0]  ") == std::string::npos);
	}

	TEST_CASE("a table interpreter holds the constants its strategy was "
	          "made for")
	{
		using tau = tree<node_t>;
		const size_t tid = get_ba_type_id<node_t>(
			pack_bool_carrier_type<node_t>());
		const std::vector<std::pair<tref, tref>> constants{ {
			tau::build_bf_uconst("", "c", tid),
			build_bf_t_type<node_t>(tid) } };
		auto interp = interpreter<node_t>::make_table_interpreter(
			io_context<node_t>{}, nullptr, 0, 0, trefs{}, constants);
		REQUIRE(interp.has_value());
		const auto held = interp.value().chosen_constants();
		REQUIRE(held.size() == 1);
		CHECK(tau::subtree_equals(held.begin()->first,
			constants[0].first));
		CHECK(tau::subtree_equals(held.begin()->second,
			constants[0].second));
	}

#ifdef TAU_PACK_HAS_BA_BV
	TEST_CASE("data-atom spec (bv): table provider matches the solve provider "
	          "on a real (non-carrier) guard atom"
		* doctest::skip(!ltlsynt_available()))
	{
		std::string ct = carrier_type_str();
		size_t carrier_tid = get_ba_type_id<node_t>(pack_bool_carrier_type<node_t>());
		size_t bv4_tid = bv_type_id<node_t>(4);
		strings i1_vals = {"2", "7", "4", "9", "0"};
		std::string spec = "G(o1[t]" + ct + " = {1}" + ct
			+ " <-> i1[t]:bv[4] < {5}:bv[4]).";

		io_context<node_t> solve_ctx;
		solve_ctx.add_input("i1", bv4_tid, std::make_shared<vector_input_stream>(i1_vals));
		auto solve_o1 = std::make_shared<vector_output_stream>();
		solve_ctx.add_output("o1", carrier_tid, solve_o1);
		tref fm = parse_against(solve_ctx, spec);
		REQUIRE(fm != nullptr);

		auto r = solve_ltl_aba<node_t>(fm);
		REQUIRE(r.has_value());
		auto sol = r.value();
		REQUIRE(sol.has_value());
		auto table = make_table_provider<node_t>(*sol);
		REQUIRE(table.has_value());
		auto [provider, bounds] = table.value();
		REQUIRE(provider != nullptr);

		auto solve_vals = run_solve_o1(fm, solve_ctx, solve_o1, 5);

		io_context<node_t> table_ctx;
		table_ctx.add_input("i1", bv4_tid, std::make_shared<vector_input_stream>(i1_vals));
		auto table_o1 = std::make_shared<vector_output_stream>();
		table_ctx.add_output("o1", carrier_tid, table_o1);
		auto table_vals = run_table_o1(provider, table_ctx, table_o1, 5,
			bounds.first, bounds.second);

		REQUIRE(solve_vals.size() == 5);
		CHECK(table_vals == solve_vals);
	}

	// Echo: the output's value IS the step's input, so no bakeable constant
	// exists (edge_witnesses cannot express it). make_table_provider routes
	// the data-typed output atom as a per-edge witness template; the
	// provider grounds it against the committed input and solves for o1
	// each step.
	TEST_CASE("input-dependent witness (bv echo): template output follows "
	          "the input, matching the solve provider"
		* doctest::skip(!ltlsynt_available()))
	{
		size_t bv4_tid = bv_type_id<node_t>(4);
		strings i1_vals = {"2", "7", "4", "9", "0"};
		std::string spec = "G(o1[t]:bv[4] = i1[t]:bv[4]).";

		io_context<node_t> solve_ctx;
		solve_ctx.add_input("i1", bv4_tid, std::make_shared<vector_input_stream>(i1_vals));
		auto solve_o1 = std::make_shared<vector_output_stream>();
		solve_ctx.add_output("o1", bv4_tid, solve_o1);
		tref fm = parse_against(solve_ctx, spec);
		REQUIRE(fm != nullptr);

		auto r = solve_ltl_aba<node_t>(fm);
		REQUIRE(r.has_value());
		auto sol = r.value();
		REQUIRE(sol.has_value());
		REQUIRE(sol->atoms.size() == 1);
		auto table = make_table_provider<node_t>(*sol);
		REQUIRE(table.has_value());
		auto [provider, bounds] = table.value();
		REQUIRE(provider != nullptr);

		auto solve_vals = run_solve_o1(fm, solve_ctx, solve_o1, 5);

		io_context<node_t> table_ctx;
		table_ctx.add_input("i1", bv4_tid, std::make_shared<vector_input_stream>(i1_vals));
		auto table_o1 = std::make_shared<vector_output_stream>();
		table_ctx.add_output("o1", bv4_tid, table_o1);
		auto table_vals = run_table_o1(provider, table_ctx, table_o1, 5,
			bounds.first, bounds.second);

		REQUIRE(solve_vals.size() == 5);
		CHECK(table_vals == solve_vals);
		// The echo itself: the emitted value is each step's own input.
		CHECK(table_vals == i1_vals);
	}

	// The strategy's edge carries the output atom negated: the witness
	// must make it false, so each output differs from the step's input.
	TEST_CASE("negated data output: the witness keeps the atom false"
		* doctest::skip(!ltlsynt_available()))
	{
		size_t bv4_tid = bv_type_id<node_t>(4);
		strings i1_vals = {"0", "3", "0", "15", "0"};
		std::string spec = "G(!(o1[t]:bv[4] = i1[t]:bv[4])).";

		io_context<node_t> ctx;
		ctx.add_input("i1", bv4_tid, std::make_shared<vector_input_stream>(i1_vals));
		auto o1 = std::make_shared<vector_output_stream>();
		ctx.add_output("o1", bv4_tid, o1);
		tref fm = parse_against(ctx, spec);
		REQUIRE(fm != nullptr);

		auto r = solve_ltl_aba<node_t>(fm);
		REQUIRE(r.has_value());
		auto sol = r.value();
		REQUIRE(sol.has_value());
		auto table = make_table_provider<node_t>(*sol);
		REQUIRE(table.has_value());
		auto [provider, bounds] = table.value();
		REQUIRE(provider != nullptr);

		auto table_vals = run_table_o1(provider, ctx, o1, 5,
			bounds.first, bounds.second);
		REQUIRE(table_vals.size() == i1_vals.size());
		for (size_t k = 0; k < i1_vals.size(); ++k) {
			CAPTURE(k);
			CHECK(table_vals[k] != i1_vals[k]);
		}
	}
#endif

	// Lookback shifts memory reads through the solve path's own catch-up
	// window (formula_time_point starts ahead of time_point by `lookback`);
	// during that window the solve provider existentially quantifies the
	// not-yet-reached output away (output defaults to zero), while the
	// table provider deterministically evaluates the guard from whatever
	// memory already holds. Both are well-defined; they only have to agree
	// once real history exists, i.e. from step `lookback` onward -- the
	// same convention test_ltl_strategy_exec.cpp's own lookback tests use.
	TEST_CASE("lookback-bearing spec: table provider matches the solve "
	          "provider from step `lookback` onward"
		* doctest::skip(!ltlsynt_available()))
	{
		std::string ct = carrier_type_str();
		size_t carrier_tid = get_ba_type_id<node_t>(pack_bool_carrier_type<node_t>());
		strings i1_vals = {"1", "0", "1", "1", "0", "0"};
		const size_t steps = 6;
		std::string spec = "G([t > 0] -> (o1[t]" + ct + " = {1}" + ct
			+ " <-> i1[t-1]" + ct + " = {1}" + ct + ")).";

		io_context<node_t> solve_ctx;
		solve_ctx.add_input("i1", carrier_tid, std::make_shared<vector_input_stream>(i1_vals));
		auto solve_o1 = std::make_shared<vector_output_stream>();
		solve_ctx.add_output("o1", carrier_tid, solve_o1);
		tref fm = parse_against(solve_ctx, spec);
		REQUIRE(fm != nullptr);

		auto r = solve_ltl_aba<node_t>(fm);
		REQUIRE(r.has_value());
		auto sol = r.value();
		REQUIRE(sol.has_value());
		auto table = make_table_provider<node_t>(*sol);
		REQUIRE(table.has_value());
		auto [provider, bounds] = table.value();
		REQUIRE(provider != nullptr);
		REQUIRE(bounds.first == 1);  // one step of lookback baked

		auto solve_vals = run_solve_o1(fm, solve_ctx, solve_o1, steps);

		io_context<node_t> table_ctx;
		table_ctx.add_input("i1", carrier_tid, std::make_shared<vector_input_stream>(i1_vals));
		auto table_o1 = std::make_shared<vector_output_stream>();
		table_ctx.add_output("o1", carrier_tid, table_o1);
		auto table_vals = run_table_o1(provider, table_ctx, table_o1, steps,
			bounds.first, bounds.second);

		REQUIRE(solve_vals.size() == steps);
		REQUIRE(table_vals.size() == steps);
		for (size_t k = (size_t)bounds.first; k < steps; ++k)
			CHECK(table_vals[k] == solve_vals[k]);
	}

	// o1's own past value is the lookback here, not an input's: the table
	// plays the data game's Mealy view (playable_table_solution), from
	// step 0 on, and agrees with the solve provider from the spec's
	// lookback on.
	TEST_CASE("output-lookback spec: table provider matches the solve "
	          "provider from step `lookback` onward"
		* doctest::skip(!ltlsynt_available()))
	{
		std::string ct = carrier_type_str();
		size_t carrier_tid = get_ba_type_id<node_t>(pack_bool_carrier_type<node_t>());
		const size_t steps = 5;
		std::string spec = "G([t > 0] -> o1[t-1]" + ct + " = {1}" + ct + ").";

		io_context<node_t> solve_ctx;
		auto solve_o1 = std::make_shared<vector_output_stream>();
		solve_ctx.add_output("o1", carrier_tid, solve_o1);
		tref fm = parse_against(solve_ctx, spec);
		REQUIRE(fm != nullptr);

		auto r = solve_ltl_aba<node_t>(fm);
		REQUIRE(r.has_value());
		auto sol = r.value();
		REQUIRE(sol.has_value());
		auto table = make_table_provider<node_t>(*sol);
		REQUIRE(table.has_value());
		auto [provider, bounds] = table.value();
		REQUIRE(provider != nullptr);
		CHECK(provider->strategy_state().has_value());

		auto solve_vals = run_solve_o1(fm, solve_ctx, solve_o1, steps);

		io_context<node_t> table_ctx;
		auto table_o1 = std::make_shared<vector_output_stream>();
		table_ctx.add_output("o1", carrier_tid, table_o1);
		auto table_vals = run_table_o1(provider, table_ctx, table_o1, steps,
			bounds.first, bounds.second);

		REQUIRE(solve_vals.size() == steps);
		REQUIRE(table_vals.size() == steps);
		for (size_t k = 1; k < steps; ++k)
			CHECK(table_vals[k] == solve_vals[k]);
	}

	// The abstraction's strategy chose o1 at each step on its own and broke
	// o2[t] = o1[t-1] at step 1; the table now plays the data game's Mealy
	// view, which keeps it.
	TEST_CASE("atoms over earlier outputs: the table keeps the spec"
		* doctest::skip(!ltlsynt_available()))
	{
		const size_t steps = 6;
		std::string spec =
			"(always ([t > 0] -> o2[t] = o1[t-1])) "
			"&& (sometimes ([t > 1] && o1[t-2] = 1)).";
		io_context<node_t> ctx;
		auto o1 = std::make_shared<vector_output_stream>();
		auto o2 = std::make_shared<vector_output_stream>();
		ctx.add_output("o1", tau_type_id<node_t>(), o1);
		ctx.add_output("o2", tau_type_id<node_t>(), o2);
		tref fm = parse_against(ctx, spec);
		REQUIRE(fm != nullptr);
		auto nfm = normalizer<node_t>(fm);
		REQUIRE(nfm.has_value());
		auto r = solve_ltl_aba<node_t>(nfm.value());
		REQUIRE(r.has_value());
		REQUIRE(r.value());
		auto table = make_table_provider<node_t>(*r.value());
		REQUIRE(table.has_value());
		auto [provider, bounds] = table.value();
		REQUIRE(provider != nullptr);
		run_table_o1(provider, ctx, o1, steps, bounds.first, bounds.second);
		auto v1 = o1->get_values(), v2 = o2->get_values();
		REQUIRE(v1.size() == steps);
		REQUIRE(v2.size() == steps);
		for (size_t k = 1; k < steps; ++k) CHECK(v2[k] == v1[k - 1]);
	}

	// Only the first edge has a template. Its input is needed while
	// that edge is possible. Neither guard reads the first input.
	TEST_CASE("an omitted tail of a table row has no witnesses") {
		using provider = table_step_provider<node_t>;
		codegen::strategy strat;
		strat.num_states = 2;
		strat.num_inputs = 2;
		strat.edges.resize(2);
		strat.edges[0].push_back({ { 0, -1 }, 0 });
		strat.edges[0].push_back({ { 0, 1 }, 1 });
		strat.edges[1].push_back({ {}, 1 });
		tref unused = parse_tmpl_atom("i1[t]:tau = 0.");
		tref copy = parse_tmpl_atom("o1[t]:tau = i2[t]:tau.");
		provider p(std::move(strat), { { "unused", unused } }, {}, {},
			{ { { copy } } }, {}, { 1 }, provider::from_start{});
		const size_t tid = tau_type_id<node_t>();
		const tref i1 = build_in_var_at_n<node_t>("i1", 0, tid);
		const tref i2 = build_in_var_at_n<node_t>("i2", 0, tid);
		auto reads = p.read_set({ i1, i2 }, {}, 0);
		REQUIRE(reads.has_value());
		CHECK(*reads == trefs{ i2 });
		const assignment<node_t> memory{ { i2, tau::_1(tid) } };
		auto first = p.produce({}, memory, 0, 0);
		REQUIRE(first.has_value());
		REQUIRE(first.value().has_value());
		CHECK(first.value()->contains(build_out_var_at_n<node_t>("o1", 0, tid)));
		CHECK(atom_holds(copy, memory, *first.value()));
		for (int_t t : { 1, 2 }) {
			auto next = p.produce({}, {}, t, t);
			REQUIRE(next.has_value());
			REQUIRE(next.value().has_value());
			CHECK(next.value()->empty());
		}
		reads = p.read_set({ i1, i2 }, {}, 2);
		REQUIRE(reads.has_value());
		CHECK(reads->empty());
	}

	// A data-game table plays its strategy from step 0 and so knows its
	// state, its lookback and which inputs a step reads; a reset puts the
	// strategy back in its initial state.
	TEST_CASE("data-game table: read set, state, lookback and reset"
		* doctest::skip(!ltlsynt_available()))
	{
		const char* spec =
			"(always ([t > 0] -> o2[t] = i1[t-1])) "
			"&& (sometimes ([t > 1] && o2[t-2] = 1)).";
		strings i1_vals = { "T.", "F.", "T.", "T.", "F.", "T.", "F." };
		io_context<node_t> ctx;
		auto o2 = std::make_shared<vector_output_stream>();
		ctx.add_output("o2", tau_type_id<node_t>(), o2);
		ctx.add_input("i1", tau_type_id<node_t>(),
			std::make_shared<vector_input_stream>(i1_vals));
		tref fm = parse_against(ctx, spec);
		REQUIRE(fm != nullptr);
		auto nfm = normalizer<node_t>(fm);
		REQUIRE(nfm.has_value());
		auto r = solve_ltl_aba<node_t>(nfm.value());
		REQUIRE(r.has_value());
		REQUIRE(r.value());
		const size_t initial = r.value()->aut.initial_state;
		auto table = make_table_provider<node_t>(*r.value());
		REQUIRE(table.has_value());
		auto [provider, bounds] = table.value();
		REQUIRE(provider != nullptr);
		CHECK(provider->lookback() == 2);
		CHECK(provider->strategy_state() == std::optional<size_t>(initial));
		auto reads = provider->read_set({
			build_in_var_at_n<node_t>("i1", 0, tau_type_id<node_t>()),
			build_in_var_at_n<node_t>("i9", 0, tau_type_id<node_t>()) },
			assignment<node_t>{}, 0);
		REQUIRE(reads.has_value());
		REQUIRE(reads->size() == 1);
		CHECK(get_var_name<node_t>(reads->front()) == "i1");

		auto probe = provider->live_probe_atoms();
		auto interp = interpreter<node_t>::make_table_interpreter(ctx,
			provider, bounds.first, bounds.second, probe);
		REQUIRE(interp.has_value());
		for (size_t k = 0; k < 4; ++k)
			REQUIRE(api<node_t>::step(*interp).has_value());
		auto v = o2->get_values();
		REQUIRE(v.size() == 4);
		// o2 follows i1 one step late once the strategy reads it.
		for (size_t k = 2; k < 4; ++k) CHECK(v[k] == i1_vals[k - 1].substr(0, 1));
		CHECK(provider->strategy_state() != std::optional<size_t>(initial));
		// a clone is where its original is, and stays there when the
		// original goes back
		auto clone = provider->clone();
		const auto moved = provider->strategy_state();
		CHECK(clone->strategy_state() == moved);
		CHECK(clone->lookback() == provider->lookback());
		REQUIRE(interp.value().reset().has_value());
		CHECK(provider->strategy_state() == std::optional<size_t>(initial));
		CHECK(clone->strategy_state() == moved);
		CHECK(interp.value().time_point == 0);
		CHECK(api<node_t>::step(*interp).has_value());
	}

	// Two tables that play on from the same step, one the clone of the
	// other, answer with the same values, whichever steps first.
	TEST_CASE("a table and its clone play on alike"
		* doctest::skip(!ltlsynt_available()))
	{
		const char* spec =
			"(always ([t > 0] -> o2[t] = i1[t-1])) "
			"&& (sometimes ([t > 1] && o2[t-2] = 1)).";
		const strings i1_vals = { "T.", "F.", "T.", "T.", "F.", "T.", "F." };
		io_context<node_t> parse_ctx;
		parse_ctx.add_output("o2", tau_type_id<node_t>(),
			std::make_shared<vector_output_stream>());
		parse_ctx.add_input("i1", tau_type_id<node_t>(),
			std::make_shared<vector_input_stream>(i1_vals));
		tref fm = parse_against(parse_ctx, spec);
		REQUIRE(fm != nullptr);
		auto nfm = normalizer<node_t>(fm);
		REQUIRE(nfm.has_value());
		auto r = solve_ltl_aba<node_t>(nfm.value());
		REQUIRE(r.has_value());
		REQUIRE(r.value());
		auto table = make_table_provider<node_t>(*r.value());
		REQUIRE(table.has_value());
		auto first = table.value().first;
		REQUIRE(first != nullptr);

		assignment<node_t> memory;
		const size_t tid = tau_type_id<node_t>();
		// the value of o2 at step t, put into the memory with that of i1
		auto step = [&](step_provider<node_t>& p, assignment<node_t>& m,
			int_t t) -> std::string
		{
			m[build_in_var_at_n<node_t>("i1", t, tid)]
				= i1_vals[(size_t)t] == "T." ? tau::_1(tid) : tau::_0(tid);
			auto got = p.produce({}, m, t, t);
			REQUIRE(got.has_value());
			REQUIRE(got.value().has_value());
			tref o2 = build_out_var_at_n<node_t>("o2", t, tid);
			auto it = got.value()->find(o2);
			if (it == got.value()->end()) return "free";
			m[o2] = it->second;
			return tau::get(it->second).to_str();
		};
		for (int_t t = 0; t < 3; ++t) step(*first, memory, t);
		auto second = first->clone();
		auto memory_2 = memory;
		strings out, out_2;
		for (int_t t = 3; t < 7; ++t) {
			out.push_back(step(*first, memory, t));
			out_2.push_back(step(*second, memory_2, t));
		}
		CHECK(out == out_2);
		CHECK(first->strategy_state() == second->strategy_state());
	}

	// A table that does not play the data game has no state, lookback or
	// read set of its own.
	TEST_CASE("abstraction table: no state, lookback or read set"
		* doctest::skip(!ltlsynt_available()))
	{
		std::string ct = carrier_type_str();
		size_t carrier_tid = get_ba_type_id<node_t>(pack_bool_carrier_type<node_t>());
		std::string spec = "G(o1[t]" + ct + " = {1}" + ct
			+ " <-> i1[t]" + ct + " = {1}" + ct + ").";
		io_context<node_t> ctx;
		ctx.add_input("i1", carrier_tid, std::make_shared<vector_input_stream>(
			strings{ "1", "0" }));
		ctx.add_output("o1", carrier_tid, std::make_shared<vector_output_stream>());
		tref fm = parse_against(ctx, spec);
		REQUIRE(fm != nullptr);
		auto r = solve_ltl_aba<node_t>(fm);
		REQUIRE(r.has_value());
		REQUIRE(r.value());
		REQUIRE_FALSE(r.value()->data_game);
		auto table = make_table_provider<node_t>(*r.value());
		REQUIRE(table.has_value());
		auto provider = table.value().first;
		REQUIRE(provider != nullptr);
		CHECK(provider->lookback() == 0);
		CHECK_FALSE(provider->strategy_state().has_value());
		CHECK_FALSE(provider->read_set({ build_in_var_at_n<node_t>(
			"i1", 0, carrier_tid) }, assignment<node_t>{}, 0).has_value());
	}

	// The bounds of the Mealy view are retired for a program's strategy: a
	// table is built from the view whatever they hold, as it was before.
	TEST_CASE("atoms over earlier outputs: the table has a Mealy view whatever the retired bounds"
		* doctest::skip(!ltlsynt_available()))
	{
		std::string ct = carrier_type_str();
		size_t carrier_tid = get_ba_type_id<node_t>(pack_bool_carrier_type<node_t>());
		std::string spec = "always (o2[t]" + ct + " = o1[t-1]" + ct
			+ " && o3[t]" + ct + " = o2[t-1]" + ct
			+ " && o3[t-1]" + ct + " = {0}" + ct + ").";
		io_context<node_t> ctx;
		for (const char* o : { "o1", "o2", "o3" })
			ctx.add_output(o, carrier_tid,
				std::make_shared<vector_output_stream>());
		tref fm = parse_against(ctx, spec);
		REQUIRE(fm != nullptr);
		auto nfm = normalizer<node_t>(fm);
		REQUIRE(nfm.has_value());
		auto r = solve_ltl_aba<node_t>(nfm.value());
		REQUIRE(r.has_value());
		REQUIRE(r.value());
		// a bound of 0 states and 0 edges used to leave no view, and so no
		// table
		const size_t saved_states = data_game_mealy_max_states,
			saved_edges = data_game_mealy_max_edges;
		data_game_mealy_max_states = 0;
		data_game_mealy_max_edges = 0;
		auto table = make_table_provider<node_t>(*r.value());
		data_game_mealy_max_states = saved_states;
		data_game_mealy_max_edges = saved_edges;
		CHECK(table.has_value());
	}

#ifdef TAU_PACK_HAS_BA_QLT
	// Exercises the witness/tref-factory path: edge_witnesses supplies a
	// precomputed value tref directly (the same ground constant the atom
	// itself carries), sidestepping codegen's own witness-picking (which
	// only ever surfaces as a C++ source string meant to be compiled).
	TEST_CASE("data-atom spec (qlt): witness output reaches the real stream"
		* doctest::skip(!ltlsynt_available())) {
		std::string spec = "G(o1[t]:qlt = {1/2}:qlt).";

		io_context<node_t> solve_ctx;
		auto solve_o1 = std::make_shared<vector_output_stream>();
		solve_ctx.add_output("o1", qlt_type_id<node_t>(), solve_o1);
		tref fm = parse_against(solve_ctx, spec);
		REQUIRE(fm != nullptr);

		auto r = solve_ltl_aba<node_t>(fm);
		REQUIRE(r.has_value());
		auto sol = r.value();
		REQUIRE(sol.has_value());
		REQUIRE(sol->atoms.size() == 1);
		REQUIRE(sol->aut.num_states >= 1);

		// Pull the atom's own ground constant operand -- no witness-picking
		// needed, an equality atom already carries the value it asserts.
		tref atom_ref = sol->atoms[0].first;
		const auto& t = tree<node_t>::get(atom_ref);
		REQUIRE(t.has_child());
		// Check via trim() (peeks through the bf wrapper) but keep `value`
		// itself untrimmed -- write()/serialize_constant expect the same
		// bf-wrapped shape build_bf_ba_constant produces, not the bare
		// ba_constant trim() would unwrap down to.
		tref lhs = t[0].first(), rhs = t[0].second();
		tref value = tree<node_t>::get(tau::trim(lhs)).is_ba_constant() ? lhs : rhs;
		REQUIRE(tree<node_t>::get(tau::trim(value)).is_ba_constant());

		codegen::strategy strat;
		strat.num_states = sol->aut.num_states;
		strat.initial_state = sol->aut.initial_state;
		strat.num_inputs = 0;
		strat.edges.resize(sol->aut.num_states);
		std::vector<std::vector<std::vector<std::pair<std::string, tref>>>>
			edge_witnesses(sol->aut.num_states);
		for (size_t s = 0; s < sol->aut.num_states; ++s) {
			edge_witnesses[s].resize(sol->aut.edges.size() > s
				? sol->aut.edges[s].size() : 0);
			size_t ei = 0;
			for (auto& e : sol->aut.edges[s]) {
				strat.edges[s].push_back({{}, e.dst});
				edge_witnesses[s][ei].emplace_back("o1", value);
				++ei;
			}
		}

		auto provider = std::make_shared<table_step_provider<node_t>>(
			std::move(strat), std::vector<std::pair<std::string, tref>>{},
			std::vector<std::string>{}, std::move(edge_witnesses));

		auto solve_vals = run_solve_o1(fm, solve_ctx, solve_o1, 3);

		io_context<node_t> table_ctx;
		auto table_o1 = std::make_shared<vector_output_stream>();
		table_ctx.add_output("o1", qlt_type_id<node_t>(), table_o1);
		auto table_vals = run_table_o1(provider, table_ctx, table_o1, 3, 0, 0);

		REQUIRE(solve_vals.size() == 3);
		CHECK(table_vals == solve_vals);
	}
#endif

	// Regression for the ocltl_direct_decode_edge solution-key mismatch:
	// solve_inequality_system_atomless returns keys shaped like its own
	// `vars` extraction (bf-wrapped variable), so a bare-variable lookup
	// must not miss and silently substitute a ground zero for a constrained
	// coordinate (o1 here), which would corrupt the deferred mutual atom
	// o1!=o2 on o2's turn. Must find o1's real witness and return a
	// solution where every atom holds.
	TEST_CASE("ocltl_direct_decode_edge: a solved coordinate's witness is "
	          "found and substituted into a deferred mutual atom") {
		trefs tmpls = {
			parse_tmpl_atom("o1[t]:tau != {T.}:tau."),
			parse_tmpl_atom("o1[t]:tau != {F.}:tau."),
			parse_tmpl_atom("o1[t]:tau != o2[t]:tau."),
		};
		assignment<node_t> memory;
		fresh_element_ledger ledger;
		auto sol_r = ocltl_direct_decode_edge<node_t>(tmpls, memory, 0,
			ledger);
		REQUIRE(sol_r.has_value());
		auto sol = sol_r.value();
		REQUIRE(sol.has_value());
		for (tref tmpl : tmpls)
			CHECK(atom_holds(tmpl, memory, sol.value()));
	}

	// Cross-step contract: round 2 is decided with round 1's commit already
	// in memory, and its witness for the coordinate referencing round 1's
	// value (o1[t-1]) semantically avoids it -- same ledger across rounds.
	TEST_CASE("ocltl_direct_decode_edge: round 2 avoids round 1's committed "
	          "witness") {
		trefs tmpls1 = {
			parse_tmpl_atom("o1[t]:tau != {T.}:tau."),
			parse_tmpl_atom("o1[t]:tau != {F.}:tau."),
		};
		assignment<node_t> memory;
		fresh_element_ledger ledger;
		auto sol1_r = ocltl_direct_decode_edge<node_t>(
			tmpls1, memory, 0, ledger);
		REQUIRE(sol1_r.has_value());
		auto sol1 = sol1_r.value();
		REQUIRE(sol1.has_value());
		for (tref tmpl : tmpls1) CHECK(atom_holds(tmpl, memory, sol1.value()));

		assignment<node_t> memory2 = sol1.value(); // round 1's commit
		trefs tmpls2 = {
			parse_tmpl_atom("o1[t]:tau != {T.}:tau."),
			parse_tmpl_atom("o1[t]:tau != {F.}:tau."),
			parse_tmpl_atom("o1[t]:tau != o1[t-1]:tau."),
		};
		auto sol2_r = ocltl_direct_decode_edge<node_t>(
			tmpls2, memory2, 1, ledger);
		REQUIRE(sol2_r.has_value());
		auto sol2 = sol2_r.value();
		REQUIRE(sol2.has_value());
		for (tref tmpl : tmpls2)
			CHECK(atom_holds(tmpl, memory2, sol2.value(), 1));
	}

	// An atom over committed values only is decided by memory: a false one
	// leaves the edge no solution for this history (the solver used to be
	// handed the bare F and crashed), a true one nothing to solve.
	TEST_CASE("ocltl_direct_decode_edge: an atom the committed values decide") {
		trefs tmpls = {
			parse_tmpl_atom("o1[t-1]:tau != {F.}:tau."),
			parse_tmpl_atom("o2[t]:tau != {F.}:tau."),
		};
		fresh_element_ledger ledger;
		assignment<node_t> zero, one;
		zero[build_out_var_at_n<node_t>("o1", 0, tau_type_id<node_t>())]
			= build_bf_f_type<node_t>(tau_type_id<node_t>());
		one[build_out_var_at_n<node_t>("o1", 0, tau_type_id<node_t>())]
			= build_bf_t_type<node_t>(tau_type_id<node_t>());
		auto zero_r = ocltl_direct_decode_edge<node_t>(
			tmpls, zero, 1, ledger);
		REQUIRE(zero_r.has_value());
		CHECK_FALSE(zero_r.value().has_value());
		auto sol = ocltl_direct_decode_edge<node_t>(tmpls, one, 1, ledger);
		REQUIRE(sol.has_value());
		REQUIRE(sol.value().has_value());
		for (tref tmpl : tmpls) CHECK(atom_holds(tmpl, one, *sol.value(), 1));
	}

	// At a step before the first one with a value to look back at, step() must
	// not read an output as "unconstrained" and zero-default into a value the
	// spec's body forbids. Witnesses are non-deterministic -- validate
	// against the disequalities via atom_holds, never a specific value.
	TEST_CASE("warm-up step never zero-defaults a coordinate the "
	          "spec's own disequalities forbid") {
		std::string spec =
			"G(! (o1[t]:tau = {T.}:tau) && ! (o1[t]:tau = {F.}:tau) "
			"&& ! (o2[t]:tau = {T.}:tau) && ! (o2[t]:tau = {F.}:tau) "
			"&& ! (o1[t]:tau = o2[t]:tau) "
			"&& ([t > 0] -> ! (o1[t]:tau = o1[t-1]:tau)) "
			"&& ([t > 0] -> ! (o2[t]:tau = o2[t-1]:tau))).";

		io_context<node_t> ctx;
		auto o1 = std::make_shared<vector_output_stream>();
		auto o2 = std::make_shared<vector_output_stream>();
		ctx.add_output("o1", tau_type_id<node_t>(), o1);
		ctx.add_output("o2", tau_type_id<node_t>(), o2);
		tref fm = parse_against(ctx, spec);
		REQUIRE(fm != nullptr);

		auto interp = interpreter<node_t>::make_interpreter(fm, ctx);
		REQUIRE(interp.has_value());

		// Step 0 has no step to look back at.
		auto sr0 = interp->step();
		REQUIRE(sr0.has_value());
		auto [sol0, cont0] = sr0.value();
		REQUIRE(sol0.has_value());

		assignment<node_t> empty_memory;
		trefs disequalities = {
			parse_tmpl_atom("o1[t]:tau != {T.}:tau."),
			parse_tmpl_atom("o1[t]:tau != {F.}:tau."),
			parse_tmpl_atom("o2[t]:tau != {T.}:tau."),
			parse_tmpl_atom("o2[t]:tau != {F.}:tau."),
			parse_tmpl_atom("o1[t]:tau != o2[t]:tau."),
		};
		for (tref atom : disequalities)
			CHECK(atom_holds(atom, empty_memory, sol0.value(), 0));
	}

	TEST_CASE("a delayed copy never postpones the current value") {
		auto check = [](size_t type, const std::string& name, const std::string& top) {
			io_context<node_t> ctx;
			auto o1 = std::make_shared<vector_output_stream>();
			ctx.add_output("o1", type, o1);
			ctx.add_output("o2", type, std::make_shared<vector_output_stream>());
			tref fm = parse_against(ctx, "always (o1[t]:" + name
				+ " = 1 && ([t > 1] -> o2[t]:" + name + " = o1[t-2]:" + name + ")).");
			REQUIRE(fm);
			REQUIRE(run<node_t>(fm, ctx, 3).has_value());
			CHECK(o1->get_values() == strings(3, top));
		};
		check(tau_type_id<node_t>(), "tau", "T");
#ifdef TAU_PACK_HAS_BA_SBF
		check(sbf_type_id<node_t>(), "sbf", "1");
#endif
#ifdef TAU_PACK_HAS_BA_BV
		check(bv_type_id<node_t>(4), "bv[4]", "15");
#endif
	}

	TEST_CASE("each guarded copy starts at its own depth") {
		io_context<node_t> ctx;
		auto o1 = std::make_shared<vector_output_stream>();
		auto o2 = std::make_shared<vector_output_stream>();
		auto o3 = std::make_shared<vector_output_stream>();
		ctx.add_output("o1", tau_type_id<node_t>(), o1);
		ctx.add_output("o2", tau_type_id<node_t>(), o2);
		ctx.add_output("o3", tau_type_id<node_t>(), o3);
		tref fm = parse_against(ctx, "always (o1[t]:tau = 1"
			" && ([t > 0] -> o2[t]:tau = o1[t-1]:tau)"
			" && ([t > 1] -> o3[t]:tau = o1[t-2]:tau)).");
		REQUIRE(fm);
		REQUIRE(run<node_t>(fm, ctx, 4).has_value());
		CHECK(o1->get_values() == strings(4, "T"));
		const auto second = o2->get_values(), third = o3->get_values();
		REQUIRE(second.size() == 4);
		REQUIRE(third.size() == 4);
		for (size_t t = 1; t < 4; ++t) CHECK(second[t] == "T");
		for (size_t t = 2; t < 4; ++t) CHECK(third[t] == "T");
	}

	TEST_CASE("a goal beside a rule leaves its first step in force") {
		io_context<node_t> ctx;
		auto o1 = std::make_shared<vector_output_stream>();
		auto o2 = std::make_shared<vector_output_stream>();
		ctx.add_output("o1", tau_type_id<node_t>(), o1);
		ctx.add_output("o2", tau_type_id<node_t>(), o2);
		tref fm = parse_against(ctx, "(always (o1[t]:tau = 1"
			" && ([t > 0] -> o2[t]:tau = o1[t-1]:tau)))"
			" && (sometimes ([t = 2] && o2[t]:tau = 1)).");
		REQUIRE(fm);
		REQUIRE(run<node_t>(fm, ctx, 3).has_value());
		CHECK(o1->get_values() == strings(3, "T"));
		REQUIRE(o2->get_values().size() == 3);
		CHECK(o2->get_values()[2] == "T");
	}

	// A carrier atom over an output and an input has no flag slot: its
	// truth does not give the output's value, so no table plays it.
	TEST_CASE("a carrier output atom over two streams: no table"
		* doctest::skip(!ltlsynt_available()))
	{
		std::string ct = carrier_type_str();
		size_t carrier_tid = get_ba_type_id<node_t>(pack_bool_carrier_type<node_t>());
		std::string spec = "G(o1[t]" + ct + " = i1[t]" + ct + ").";
		io_context<node_t> ctx;
		ctx.add_input("i1", carrier_tid, std::make_shared<vector_input_stream>(
			strings{ "1", "0" }));
		ctx.add_output("o1", carrier_tid, std::make_shared<vector_output_stream>());
		tref fm = parse_against(ctx, spec);
		REQUIRE(fm != nullptr);
		auto r = solve_ltl_aba<node_t>(fm);
		REQUIRE(r.has_value());
		REQUIRE(r.value());
		auto table = make_table_provider<node_t>(*r.value());
		CHECK_FALSE(table.has_value());
		std::ostringstream oss;
		table.print(oss);
		CHECK(oss.str().find("has no flag slot to play it by")
			!= std::string::npos);
	}

	// A self-lookback carrier atom names one variable (two free-var nodes),
	// so it is solved per edge like a data atom, not refused as "several
	// variables". The o1 = i1 test above is the control: it still has no
	// flag slot.
	TEST_CASE("a carrier output self-lookback atom: table is built"
		* doctest::skip(!ltlsynt_available()))
	{
		std::string ct = carrier_type_str();
		size_t carrier_tid = get_ba_type_id<node_t>(pack_bool_carrier_type<node_t>());
		std::string spec = "G(o1[t]" + ct + " != o1[t-1]" + ct + ").";
		io_context<node_t> ctx;
		ctx.add_output("o1", carrier_tid, std::make_shared<vector_output_stream>());
		tref fm = parse_against(ctx, spec);
		REQUIRE(fm != nullptr);
		auto r = solve_ltl_aba<node_t>(fm);
		REQUIRE(r.has_value());
		REQUIRE(r.value());
		auto table = make_table_provider<node_t>(*r.value());
		CHECK(table.has_value());
	}

	// Disequalities over an atomless type make an edge eligible for the
	// direct decode; an equality does not.
	TEST_CASE("direct decode eligibility of an edge") {
		trefs neq = { parse_tmpl_atom("o1[t]:tau != {T.}:tau."),
			parse_tmpl_atom("o1[t]:tau != {F.}:tau.") };
		CHECK(ocltl_direct_decode_edge_eligible<node_t>(neq));
		trefs mixed = { parse_tmpl_atom("o1[t]:tau != {T.}:tau."),
			parse_tmpl_atom("o1[t]:tau = {F.}:tau.") };
		CHECK_FALSE(ocltl_direct_decode_edge_eligible<node_t>(mixed));
	}

	// A table whose one edge carries only atomless disequalities decodes
	// each step's output directly: o1 is neither T nor F at every step.
	TEST_CASE("an eligible edge is played by the direct decode") {
		trefs neq = { parse_tmpl_atom("o1[t]:tau != {T.}:tau."),
			parse_tmpl_atom("o1[t]:tau != {F.}:tau.") };
		codegen::strategy strat;
		strat.num_states = 1;
		strat.initial_state = 0;
		strat.num_inputs = 0;
		strat.edges.resize(1);
		strat.edges[0].push_back({ {}, 0 });
		std::vector<std::vector<trefs>> templates(1);
		templates[0].push_back(neq);
		auto provider = std::make_shared<table_step_provider<node_t>>(
			std::move(strat), std::vector<std::pair<std::string, tref>>{},
			std::vector<std::string>{},
			std::vector<std::vector<std::vector<std::pair<std::string, tref>>>>{},
			std::move(templates));
		io_context<node_t> ctx;
		auto o1 = std::make_shared<vector_output_stream>();
		ctx.add_output("o1", tau_type_id<node_t>(), o1);
		auto vals = run_table_o1(provider, ctx, o1, 2, 0, 0);
		REQUIRE(vals.size() == 2);
		for (const auto& v : vals) {
			CHECK(v != "T");
			CHECK(v != "F");
		}
	}

	// A fixed step of the spec bounds the run's highest initial position.
	TEST_CASE("a fixed step gives the highest initial position"
		* doctest::skip(!ltlsynt_available()))
	{
		io_context<node_t> ctx;
		ctx.add_output("o1", tau_type_id<node_t>(),
			std::make_shared<vector_output_stream>());
		ctx.add_output("o2", tau_type_id<node_t>(),
			std::make_shared<vector_output_stream>());
		tref fm = parse_against(ctx, "(sometimes o2[t] = 1) && (o1[2] = 1).");
		REQUIRE(fm != nullptr);
		auto nfm = normalizer<node_t>(fm);
		REQUIRE(nfm.has_value());
		auto r = solve_ltl_aba<node_t>(nfm.value());
		REQUIRE(r.has_value());
		REQUIRE(r.value());
		auto table = make_table_provider<node_t>(*r.value());
		REQUIRE(table.has_value());
		auto [provider, bounds] = table.value();
		REQUIRE(provider != nullptr);
		CHECK(bounds.second == 2);
	}
}
