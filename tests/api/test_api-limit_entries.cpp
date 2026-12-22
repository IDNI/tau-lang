// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Every public entry of the api, under a time limit reached in its call:
// limit_reached never leaves an entry, and each entry that answers with a
// result answers the limit with an error and no value.
//
// The list is the public part of api.h (every static member above its
// `private:`), each overload once, except the settings: set_*, the get_*
// that read an option, and count_limits read or write one value and open
// no command. A new entry needs a line here, and an entry that opens no
// command a line in `no_command` too.

#include "test_init.h"
#include "test_tau_helpers.h"

#include <chrono>
#include <functional>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using tau_api = api<node_t>;

namespace {

/// Where the time limit is reached in a call: when its command starts (its
/// reading took all of its time), at the first check of its work, or
/// nowhere (no limit).
enum class limit_at { start, work, none };

/// What a call of an entry left.
struct entry_outcome {
	bool escaped = false; ///< an exception left the entry
	bool opened = false;  ///< the entry opened a command
	bool result = false;  ///< the entry answers with a result
	bool value = false;   ///< the result has a value
	bool named = false;   ///< its report names the time limit
	std::string text;     ///< its report
};

/// Calls @p call with the time limit of 1 s reached @p at.
template <typename F>
entry_outcome under_time_limit(limit_at at, F&& call) {
	using namespace std::chrono_literals;
	const size_t saved = time_limit_param;
	if (at != limit_at::none) time_limit_param = 1;
	entry_outcome o;
	{
		// the command opened next counts this reading: all of its time,
		// or all of it but a nanosecond, which is gone at its first check
		limits_reading read(at == limit_at::start
			? limits_state::clock::duration(2s)
			: at == limit_at::work
			? limits_state::clock::duration(1s - 1ns)
			: limits_state::clock::duration::zero());
		try {
			auto r = call();
			if constexpr (requires { r.report(); r.has_value(); }) {
				o.result = true;
				o.value = r.has_value();
				for (const auto& n : r.report().nodes()) {
					const std::string text(r.report().str(n.key));
					if (text.find("time limit reached")
						!= std::string::npos) o.named = true;
					o.text += text + "\n";
				}
			}
		} catch (...) { o.escaped = true; }
		// a command that opened took the reading
		o.opened = at != limit_at::none && limits_spent_reading()
			== limits_state::clock::duration::zero();
	}
	time_limit_param = saved;
	return o;
}

/// An entry: its name and a call of it with the time limit reached @p at.
struct entry {
	std::string name;
	std::function<entry_outcome(limit_at)> call;
};

} // namespace

TEST_SUITE("Tau API - every entry answers a limit") {

	TEST_CASE("no entry lets limit_reached out, and each answers it") {
		// The arguments, read before any limit.
		const std::string s_fm = "x = 0 || y = 0";
		const std::string s_term = "x | y";
		const std::string s_spec = "always o1[t] = i1[t].";
		const std::string s_run = "always o1[t] = 1.";
		const std::string s_eq = "x & y = 0";
		const std::string s_fdef = "le_f(x) := x'";
		const std::string s_pdef = "le_p(x) := x = 0";
		const std::string s_sdef = "o9 := out console";
		auto fm_r = tau_api::get_formula(s_fm);
		auto term_r = tau_api::get_term(s_term);
		auto spec_r = tau_api::get_spec(s_spec);
		auto eq_r = tau_api::get_formula(s_eq);
		auto x_r = tau_api::get_term("x");
		auto def_r = tau_api::get_function_def(s_fdef);
		REQUIRE( fm_r.has_value() );
		REQUIRE( term_r.has_value() );
		REQUIRE( spec_r.has_value() );
		REQUIRE( eq_r.has_value() );
		REQUIRE( x_r.has_value() );
		REQUIRE( def_r.has_value() );
		const tref fm = fm_r.value(), term = term_r.value(),
			spec = spec_r.value(), eq = eq_r.value(), x = x_r.value(),
			def = def_r.value();
		const htref hfm = tau::geth(fm), hterm = tau::geth(term),
			hspec = tau::geth(spec), heq = tau::geth(eq),
			hx = tau::geth(x), hdef = tau::geth(def);
		// a term of type tau, built with the hooks off
		const htref htau_term = [] {
			use_hooks_guard<node_t> hooks_off(false);
			auto t = tau::get("{ always o5[t]:sbf = i5[t]:sbf }:tau",
				parse_bf());
			REQUIRE_MESSAGE( t.has_value(), t.report() );
			REQUIRE( t.value() );
			return tau::geth(t.value());
		}();
		const tref tau_term = htau_term->get();
		const htref hsbf_spec = tau::geth(
			spec_or_fail("always o6[t]:sbf = 1."));
		using expr = program_set_expr<node_t>;
		const expr set = expr::literal(hsbf_spec->get());
		const htref hrun_spec = tau::geth(spec_or_fail(s_run.c_str()));
		const tref run_spec = hrun_spec->get();
		// a fresh interpreter for each call that takes one, made before the
		// limit
		auto interpreter_of = [&] {
			auto i = tau_api::get_interpreter(s_run);
			REQUIRE( i.has_value() );
			return i;
		};
		std::ostringstream os;
		tau_api::free_variable_reading read;
		interpreter_options iopts;

#define TAU_ENTRY(label, ...) \
		entry{ label, [&](limit_at at) { \
			return under_time_limit(at, [&] { return __VA_ARGS__; }); } }
#define TAU_BLOCK_ENTRY(label, ...) \
		entry{ label, [&](limit_at at) { \
			return under_time_limit(at, [&] { __VA_ARGS__ }); } }
#define TAU_INTERPRETER_ENTRY(label, ...) \
		entry{ label, [&](limit_at at) { \
			auto made = interpreter_of(); \
			auto& i = made.value(); \
			return under_time_limit(at, [&] { return __VA_ARGS__; }); } }
#define TAU_SPEC_ENTRY(label, ...) \
		entry{ label, [&](limit_at at) { \
			tau_spec<node_t> ts; \
			REQUIRE( ts.parse(s_run) ); \
			return under_time_limit(at, [&] { return __VA_ARGS__; }); } }

		const std::vector<entry> entries{
			// parsing
			TAU_ENTRY("get_term", tau_api::get_term(s_term)),
			TAU_ENTRY("geth_term", tau_api::geth_term(s_term)),
			TAU_ENTRY("get_formula", tau_api::get_formula(s_fm)),
			TAU_ENTRY("geth_formula", tau_api::geth_formula(s_fm)),
			TAU_ENTRY("get_function_def",
				tau_api::get_function_def(s_fdef)),
			TAU_ENTRY("geth_function_def",
				tau_api::geth_function_def(s_fdef)),
			TAU_ENTRY("get_predicate_def",
				tau_api::get_predicate_def(s_pdef)),
			TAU_ENTRY("geth_predicate_def",
				tau_api::geth_predicate_def(s_pdef)),
			TAU_ENTRY("get_stream_def", tau_api::get_stream_def(s_sdef)),
			TAU_ENTRY("geth_stream_def",
				tau_api::geth_stream_def(s_sdef)),
			TAU_ENTRY("get_spec", tau_api::get_spec(s_spec)),
			TAU_ENTRY("get_spec_as_written",
				tau_api::get_spec_as_written(s_spec)),
			TAU_ENTRY("geth_spec", tau_api::geth_spec(s_spec)),
			TAU_ENTRY("get_definition", tau_api::get_definition(s_fdef)),
			TAU_ENTRY("geth_definition",
				tau_api::geth_definition(s_fdef)),
			TAU_ENTRY("get_spec_or_term",
				tau_api::get_spec_or_term(s_spec)),
			TAU_ENTRY("geth_spec_or_term",
				tau_api::geth_spec_or_term(s_spec)),
			TAU_ENTRY("get_formula_or_term",
				tau_api::get_formula_or_term(s_fm)),
			TAU_ENTRY("geth_formula_or_term",
				tau_api::geth_formula_or_term(s_fm)),
			// definitions
			TAU_ENTRY("add_definition", tau_api::add_definition(
				tau::get(def).first(), tau::get(def).second())),
			// queries
			TAU_INTERPRETER_ENTRY("released", tau_api::released(i)),
			TAU_ENTRY("contains(tref)", tau_api::contains(fm, tau::wff)),
			TAU_ENTRY("contains(htref)",
				tau_api::contains(hfm, tau::wff)),
			TAU_ENTRY("is_term(string)", tau_api::is_term(s_term)),
			TAU_ENTRY("is_term(tref)", tau_api::is_term(term)),
			TAU_ENTRY("is_term(htref)", tau_api::is_term(hterm)),
			TAU_ENTRY("is_formula(string)", tau_api::is_formula(s_fm)),
			TAU_ENTRY("is_formula(tref)", tau_api::is_formula(fm)),
			TAU_ENTRY("is_formula(htref)", tau_api::is_formula(hfm)),
			// definitions applied
			TAU_ENTRY("apply_def(string)",
				tau_api::apply_def(s_fdef, "le_f(x)")),
			TAU_ENTRY("apply_def(tref)", tau_api::apply_def(def, term)),
			TAU_ENTRY("apply_def(htref)",
				tau_api::apply_def(hdef, hterm)),
			TAU_ENTRY("apply_defs(string)", tau_api::apply_defs(
				std::set<std::string>{ s_fdef }, "le_f(x)")),
			TAU_ENTRY("apply_defs(tref)", tau_api::apply_defs(
				subtree_set<node_t>{ def }, term)),
			TAU_ENTRY("apply_defs(htref)", tau_api::apply_defs(
				std::set<htref>{ hdef }, hterm)),
			TAU_ENTRY("apply_all_defs(string)",
				tau_api::apply_all_defs(s_term)),
			TAU_ENTRY("apply_all_defs(tref)",
				tau_api::apply_all_defs(term)),
			TAU_ENTRY("apply_all_defs(htref)",
				tau_api::apply_all_defs(hterm)),
			// printing
			TAU_BLOCK_ENTRY("print(tref)", tau_api::print(os, fm); return 0;),
			TAU_BLOCK_ENTRY("print(htref)",
				tau_api::print(os, hfm); return 0;),
			TAU_ENTRY("to_str(tref)", tau_api::to_str(fm)),
			TAU_ENTRY("to_str(htref)", tau_api::to_str(hfm)),
			// substitution
			TAU_ENTRY("substitute(string, that, with)",
				tau_api::substitute(s_term, "x", "y")),
			TAU_ENTRY("substitute(tref, that, with)",
				tau_api::substitute(term, x, term)),
			TAU_ENTRY("substitute(htref, that, with)",
				tau_api::substitute(hterm, hx, hterm)),
			TAU_ENTRY("substitute(string, map)", tau_api::substitute(
				s_term, std::map<std::string, std::string>{
					{ "x", "y" } })),
			TAU_ENTRY("substitute(tref, map)", tau_api::substitute(
				term, std::map<tref, tref>{ { x, term } })),
			TAU_ENTRY("substitute(htref, map)", tau_api::substitute(
				hterm, std::map<htref, htref>{ { hx, hterm } })),
			// normal forms
			TAU_ENTRY("boole_normal_form(string)",
				tau_api::boole_normal_form(s_fm)),
			TAU_ENTRY("boole_normal_form(tref)",
				tau_api::boole_normal_form(fm)),
			TAU_ENTRY("boole_normal_form(htref)",
				tau_api::boole_normal_form(hfm)),
			TAU_ENTRY("dnf(string)", tau_api::dnf(s_fm)),
			TAU_ENTRY("dnf(tref)", tau_api::dnf(fm)),
			TAU_ENTRY("dnf(htref)", tau_api::dnf(hfm)),
			TAU_ENTRY("cnf(string)", tau_api::cnf(s_fm)),
			TAU_ENTRY("cnf(tref)", tau_api::cnf(fm)),
			TAU_ENTRY("cnf(htref)", tau_api::cnf(hfm)),
			TAU_ENTRY("nnf(string)", tau_api::nnf(s_fm)),
			TAU_ENTRY("nnf(tref)", tau_api::nnf(fm)),
			TAU_ENTRY("nnf(htref)", tau_api::nnf(hfm)),
			TAU_ENTRY("onf(string)", tau_api::onf(s_fm, "x")),
			TAU_ENTRY("onf(tref)", tau_api::onf(fm, x)),
			TAU_ENTRY("onf(htref)", tau_api::onf(hfm, hx)),
			TAU_ENTRY("pnf(string)", tau_api::pnf(s_fm)),
			TAU_ENTRY("pnf(tref)", tau_api::pnf(fm)),
			TAU_ENTRY("pnf(htref)", tau_api::pnf(hfm)),
			TAU_ENTRY("mnf(string)", tau_api::mnf(s_fm)),
			TAU_ENTRY("mnf(tref)", tau_api::mnf(fm)),
			TAU_ENTRY("mnf(htref)", tau_api::mnf(hfm)),
			// procedures
			TAU_ENTRY("syntactic_term_simplification(string)",
				tau_api::syntactic_term_simplification(s_term)),
			TAU_ENTRY("syntactic_term_simplification(tref)",
				tau_api::syntactic_term_simplification(term)),
			TAU_ENTRY("syntactic_term_simplification(htref)",
				tau_api::syntactic_term_simplification(hterm)),
			TAU_ENTRY("syntactic_formula_simplification(string)",
				tau_api::syntactic_formula_simplification(s_fm)),
			TAU_ENTRY("syntactic_formula_simplification(tref)",
				tau_api::syntactic_formula_simplification(fm)),
			TAU_ENTRY("syntactic_formula_simplification(htref)",
				tau_api::syntactic_formula_simplification(hfm)),
			TAU_ENTRY("normalize_term(string)",
				tau_api::normalize_term(s_term)),
			TAU_ENTRY("normalize_term(tref)",
				tau_api::normalize_term(term)),
			TAU_ENTRY("normalize_term(htref)",
				tau_api::normalize_term(hterm)),
			TAU_ENTRY("normalize_formula(string)",
				tau_api::normalize_formula(s_fm)),
			TAU_ENTRY("normalize_formula(tref)",
				tau_api::normalize_formula(fm)),
			TAU_ENTRY("normalize_formula(htref)",
				tau_api::normalize_formula(hfm)),
			TAU_ENTRY("anti_prenex(string)", tau_api::anti_prenex(s_fm)),
			TAU_ENTRY("anti_prenex(tref)", tau_api::anti_prenex(fm)),
			TAU_ENTRY("anti_prenex(htref)", tau_api::anti_prenex(hfm)),
			TAU_ENTRY("eliminate_quantifiers(string)",
				tau_api::eliminate_quantifiers(s_fm)),
			TAU_ENTRY("eliminate_quantifiers(tref)",
				tau_api::eliminate_quantifiers(fm)),
			TAU_ENTRY("eliminate_quantifiers(htref)",
				tau_api::eliminate_quantifiers(hfm)),
			// realizability
			TAU_ENTRY("realizable(string)", tau_api::realizable(s_spec)),
			TAU_ENTRY("realizable(tref)", tau_api::realizable(spec)),
			TAU_ENTRY("realizable(htref)", tau_api::realizable(hspec)),
			TAU_ENTRY("aiger", tau_api::aiger(s_spec)),
			TAU_ENTRY("bit_spec", tau_api::bit_spec(s_spec)),
			TAU_ENTRY("realizability_target",
				tau_api::realizability_target(spec)),
			TAU_ENTRY("program_set_compile(tref)",
				tau_api::program_set_compile(tau_term)),
			TAU_ENTRY("program_set_compile(expr)",
				tau_api::program_set_compile(set)),
			TAU_ENTRY("program_set_realizable(tref)",
				tau_api::program_set_realizable(tau_term)),
			TAU_ENTRY("program_set_realizable(expr)",
				tau_api::program_set_realizable(set)),
			TAU_ENTRY("program_set_realizable(tref, values)",
				tau_api::program_set_realizable(tau_term,
					subtree_map<node_t, tref>{})),
			TAU_ENTRY("program_set_realizable(expr, values)",
				tau_api::program_set_realizable(set,
					subtree_map<node_t, tref>{})),
			TAU_ENTRY("unrealizable(string)",
				tau_api::unrealizable(s_spec)),
			TAU_ENTRY("unrealizable(tref)", tau_api::unrealizable(spec)),
			TAU_ENTRY("unrealizable(htref)",
				tau_api::unrealizable(hspec)),
			TAU_BLOCK_ENTRY("add_overflow_warnings",
				result<bool> r; tau_api::add_overflow_warnings(spec, r);
				return r;),
			TAU_BLOCK_ENTRY("add_sometimes_input_hint",
				result<bool> r; tau_api::add_sometimes_input_hint(spec, r);
				return r;),
			TAU_BLOCK_ENTRY("add_free_variable_warning",
				result<bool> r;
				tau_api::add_free_variable_warning(read, r, false);
				return r;),
			// satisfiability
			TAU_ENTRY("sat(string)", tau_api::sat(s_fm)),
			TAU_ENTRY("sat(tref)", tau_api::sat(fm)),
			TAU_ENTRY("sat(tref, read)", tau_api::sat(fm, read)),
			TAU_ENTRY("sat_prepared", tau_api::sat_prepared(fm)),
			TAU_ENTRY("sat(htref)", tau_api::sat(hfm)),
			TAU_ENTRY("unsat(string)", tau_api::unsat(s_fm)),
			TAU_ENTRY("unsat(tref)", tau_api::unsat(fm)),
			TAU_ENTRY("unsat(tref, read)", tau_api::unsat(fm, read)),
			TAU_ENTRY("unsat(htref)", tau_api::unsat(hfm)),
			TAU_ENTRY("valid(string)", tau_api::valid(s_fm)),
			TAU_ENTRY("valid(tref)", tau_api::valid(fm)),
			TAU_ENTRY("valid(tref, read)", tau_api::valid(fm, read)),
			TAU_ENTRY("valid(htref)", tau_api::valid(hfm)),
			TAU_ENTRY("valid_spec(string)", tau_api::valid_spec(s_spec)),
			TAU_ENTRY("valid_spec(tref)", tau_api::valid_spec(spec)),
			TAU_ENTRY("valid_spec(htref)", tau_api::valid_spec(hspec)),
			TAU_ENTRY("unsat_core(string)", tau_api::unsat_core(s_spec)),
			TAU_ENTRY("unsat_core(tref)", tau_api::unsat_core(spec)),
			// solving
			TAU_ENTRY("solve(string)", tau_api::solve(s_eq)),
			TAU_ENTRY("solve(tref)", tau_api::solve(eq)),
			TAU_ENTRY("solve(htref)", tau_api::solve(heq)),
			TAU_ENTRY("lgrs(string)", tau_api::lgrs(s_eq)),
			TAU_ENTRY("lgrs(tref)", tau_api::lgrs(eq)),
			TAU_ENTRY("lgrs(htref)", tau_api::lgrs(heq)),
			// execution
			TAU_ENTRY("get_interpreter(string)",
				tau_api::get_interpreter(s_run)),
			TAU_ENTRY("get_interpreter(string, options)",
				tau_api::get_interpreter(s_run, iopts)),
			TAU_ENTRY("get_interpreter(tref)",
				tau_api::get_interpreter(run_spec)),
			TAU_ENTRY("get_interpreter(tref, options)",
				tau_api::get_interpreter(run_spec, iopts)),
			TAU_SPEC_ENTRY("get_interpreter(tau_spec)",
				tau_api::get_interpreter(ts)),
			TAU_SPEC_ENTRY("get_interpreter(tau_spec, options)",
				tau_api::get_interpreter(ts, iopts)),
			TAU_INTERPRETER_ENTRY("get_inputs_for_step",
				tau_api::get_inputs_for_step(i)),
			TAU_INTERPRETER_ENTRY("step(interpreter)", tau_api::step(i)),
			TAU_INTERPRETER_ENTRY("step(interpreter, inputs)",
				tau_api::step(i, {}, false)),
			TAU_INTERPRETER_ENTRY("step_noninteractive",
				tau_api::step_noninteractive(i)),
			TAU_INTERPRETER_ENTRY("current_spec", tau_api::current_spec(i)),
			TAU_INTERPRETER_ENTRY("spec_revision",
				tau_api::spec_revision(i)),
			TAU_INTERPRETER_ENTRY("run", tau_api::run(i, true)),
			TAU_INTERPRETER_ENTRY("can_extend",
				tau_api::can_extend(i, "always o2[t] = 0")),
			TAU_INTERPRETER_ENTRY("update",
				tau_api::update(i, "always o2[t] = 0")),
			TAU_INTERPRETER_ENTRY("admissible_outputs",
				tau_api::admissible_outputs(i, 4)),
			TAU_INTERPRETER_ENTRY("approval_hash",
				tau_api::approval_hash(i)),
			// the inspection of an interpreter is a command too: a reset
			// may solve again, and a path search is exponential
			TAU_INTERPRETER_ENTRY("reset_interpreter",
				tau_api::reset_interpreter(i)),
			TAU_INTERPRETER_ENTRY("current_state",
				tau_api::current_state(i)),
			TAU_INTERPRETER_ENTRY("accumulator_state",
				tau_api::accumulator_state(i, "a")),
			TAU_INTERPRETER_ENTRY("boundary_traces",
				tau_api::boundary_traces(i, 4)),
			TAU_ENTRY("apply_preferences", tau_api::apply_preferences(
				s_spec, preference_order{})),
			// inference and simplification
			TAU_ENTRY("infer", tau_api::infer(fm)),
			TAU_ENTRY("simplify(string)", tau_api::simplify(s_fm)),
			TAU_ENTRY("simplify(tref)", tau_api::simplify(fm)),
			TAU_ENTRY("simplify(htref)", tau_api::simplify(hfm)),
			TAU_ENTRY("simplify_as_written",
				tau_api::simplify_as_written(fm)),
			TAU_ENTRY("pin_main", tau_api::pin_main(fm)),
			TAU_ENTRY("simplify_keeping_warm_ups",
				tau_api::simplify_keeping_warm_ups(fm)),
			// the store, last: they drop the definitions, and reset frees
			// every node no htref holds
			TAU_ENTRY("tref_count", tau_api::tref_count()),
			TAU_BLOCK_ENTRY("reset_definitions",
				tau_api::reset_definitions(); return 0;),
			TAU_ENTRY("reset", tau_api::reset()),
		};
#undef TAU_ENTRY
#undef TAU_BLOCK_ENTRY
#undef TAU_INTERPRETER_ENTRY
#undef TAU_SPEC_ENTRY
		// The entries that open no command: they only read or write what
		// they are given, and check no limit. The three add_ helpers add to
		// the result of a decision another entry made: given a result
		// without a verdict, as here, they add nothing, and the decisions
		// they make with a verdict are calls of the entries above.
		const std::set<std::string> no_command{
			"add_overflow_warnings", "add_sometimes_input_hint",
			"add_free_variable_warning",
			"released", "contains(tref)", "contains(htref)",
			"is_term(tref)", "is_term(htref)", "is_formula(tref)",
			"is_formula(htref)", "print(tref)", "print(htref)",
			"to_str(tref)", "to_str(htref)", "current_spec",
			"spec_revision", "approval_hash", "tref_count",
			"reset_definitions", "reset",
		};

		for (const auto& e : entries) {
			CAPTURE(e.name);
			const bool commands = !no_command.contains(e.name);
			// reached when the command starts: an entry that answers with
			// a result answers the limit
			const auto at_start = e.call(limit_at::start);
			CHECK_FALSE( at_start.escaped );
			CHECK( at_start.opened == commands );
			if (at_start.opened && at_start.result) {
				CHECK_FALSE( at_start.value );
				CHECK( at_start.named );
			}
			// reached at the first check of the work: the entry answers
			// the limit, or the work finished before any check, or the
			// entry answers what it answers under no limit
			const auto in_work = e.call(limit_at::work);
			const auto unlimited = e.call(limit_at::none);
			CHECK_FALSE( in_work.escaped );
			CHECK_FALSE( unlimited.escaped );
			if (in_work.result && !in_work.value && unlimited.value)
				CHECK_MESSAGE( in_work.named, in_work.text );
		}
		// the session goes on under no limit
		auto after = tau_api::sat(s_fm);
		REQUIRE( after.has_value() );
		CHECK( after.value() );
	}
}
