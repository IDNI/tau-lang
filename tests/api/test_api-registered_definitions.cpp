// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"

using tau_api = api<node_t>;

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "testing"

namespace {

// Whether a node added to a copy of @p rep lands at the top level: no scope
// of @p rep is left open. A release build prints such a report too, with
// every later node nested under the scope.
bool no_open_scope(const report& rep) {
	report probe = rep;
	probe.info("probe");
	return probe.nodes().back().parent < 0;
}

// @p rep printed whole. A DBG build asserts on a report with an open scope,
// and an abort inside doctest's report of a failed check hangs the process,
// so such a report is named, not printed.
std::string printed(const report& rep) {
	if (!no_open_scope(rep)) return "(a report with an open scope)";
	std::ostringstream os;
	rep.print(os);
	return os.str();
}

// Whether the call @p text is refused as a type error: by get_formula,
// which types a call against the registered heads, or else by
// apply_all_defs, never expanded nor left as it was called.
bool refused_as_type_error(const std::string& text) {
	auto fm = tau_api::get_formula(text);
	if (!fm.has_value()) return report_has_code(fm.report(), code::type_error);
	auto a = tau_api::apply_all_defs(fm.value());
	INFO( printed(a.report()) );
	return !a.has_value() && no_open_scope(a.report())
		&& report_has_code(a.report(), code::type_error);
}

// Registers the definitions the cases call, and nothing else.
void register_definitions() {
	tau_api::reset_definitions();
	REQUIRE( tau_api::get_definition("rd_t(x) := T").has_value() );
	REQUIRE( tau_api::get_definition("rd_z(x) := x = 0").has_value() );
	REQUIRE( tau_api::get_definition("rd_f(x) := x'").has_value() );
	REQUIRE( tau_api::get_definition("rd_c(x) := rd_z(x)").has_value() );
	REQUIRE( tau_api::get_definition("rd_eq(x, y) := x = y").has_value() );
}

// The values the next step of @p i writes, by stream name, every input of
// the step given @p input.
std::map<std::string, std::string> step_with(interpreter<node_t>& i,
	const std::string& input = "")
{
	std::map<stream_at, std::string> assigned;
	auto inputs = tau_api::get_inputs_for_step(i);
	REQUIRE( inputs.has_value() );
	for (const auto& at : inputs.value()) assigned[at] = input;
	auto outputs = tau_api::step(i, assigned, false);
	INFO( printed(outputs.report()) );
	REQUIRE( outputs.has_value() );
	std::map<std::string, std::string> written;
	for (const auto& [at, value] : outputs.value()) written[at.name] = value;
	return written;
}

} // namespace

// get_definition registers a definition, and the decision procedures apply
// it to a formula that calls it, as the REPL does after `rd_t(x) := T.`:
// `sat rd_t(0)` is T there.
TEST_SUITE("Tau API - registered definitions") {

	TEST_CASE("sat unsat and valid apply a registered definition") {
		register_definitions();
		auto t = tau_api::sat("rd_t(0)");
		INFO( printed(t.report()) );
		REQUIRE( t.has_value() );
		CHECK( t.value() );
		auto f = tau_api::sat("rd_z(1)");
		INFO( printed(f.report()) );
		REQUIRE( f.has_value() );
		CHECK( !f.value() );
		auto u = tau_api::unsat("rd_z(1)");
		REQUIRE( u.has_value() );
		CHECK( u.value() );
		auto v = tau_api::valid("rd_z(0)");
		REQUIRE( v.has_value() );
		CHECK( v.value() );
		auto nv = tau_api::valid("rd_z(1)");
		REQUIRE( nv.has_value() );
		CHECK( !nv.value() );
		auto vs = tau_api::valid_spec("rd_z(0)");
		REQUIRE( vs.has_value() );
		CHECK( vs.value() );
		tau_api::reset_definitions();
	}

	TEST_CASE("a registered function and a definition that calls another") {
		register_definitions();
		auto one = tau_api::sat("rd_f(0) = 1");
		INFO( printed(one.report()) );
		REQUIRE( one.has_value() );
		CHECK( one.value() );
		auto zero = tau_api::sat("rd_f(1) = 1");
		REQUIRE( zero.has_value() );
		CHECK( !zero.value() );
		auto c = tau_api::sat("rd_c(1)");
		INFO( printed(c.report()) );
		REQUIRE( c.has_value() );
		CHECK( !c.value() );
		auto c0 = tau_api::valid("rd_c(0)");
		REQUIRE( c0.has_value() );
		CHECK( c0.value() );
		tau_api::reset_definitions();
	}

	TEST_CASE("realizable and unrealizable apply a registered definition") {
		register_definitions();
		auto r = tau_api::realizable("rd_t(0)");
		INFO( printed(r.report()) );
		REQUIRE( r.has_value() );
		CHECK( r.value() );
		auto u = tau_api::unrealizable("rd_z(1)");
		REQUIRE( u.has_value() );
		CHECK( u.value() );
		auto copy = tau_api::realizable("always rd_eq(o1[t], i1[t])");
		INFO( printed(copy.report()) );
		REQUIRE( copy.has_value() );
		CHECK( copy.value() );
		auto pinned = tau_api::realizable(
			"always rd_eq(o1[t], i1[t]) && always o1[t] = 0");
		INFO( printed(pinned.report()) );
		REQUIRE( pinned.has_value() );
		CHECK( !pinned.value() );
		tau_api::reset_definitions();
	}

	TEST_CASE("the tref and htref overloads apply a registered definition") {
		register_definitions();
		auto fm = tau_api::get_formula("rd_z(1)");
		REQUIRE( fm.has_value() );
		auto s = tau_api::sat(fm.value());
		INFO( printed(s.report()) );
		REQUIRE( s.has_value() );
		CHECK( !s.value() );
		auto v = tau_api::valid(fm.value());
		REQUIRE( v.has_value() );
		CHECK( !v.value() );
		auto r = tau_api::realizable(fm.value());
		REQUIRE( r.has_value() );
		CHECK( !r.value() );
		auto h = tau_api::geth_formula("rd_t(0)");
		REQUIRE( h.has_value() );
		auto hs = tau_api::sat(h.value());
		REQUIRE( hs.has_value() );
		CHECK( hs.value() );
		tau_api::reset_definitions();
	}

	// A spec's own definition may call a registered one, and is kept over
	// a registered one of its head.
	TEST_CASE("a spec calls a registered definition") {
		register_definitions();
		auto own = tau_api::sat("rd_o(x) := rd_z(x). rd_o(1).");
		INFO( printed(own.report()) );
		REQUIRE( own.has_value() );
		CHECK( !own.value() );
		auto kept = tau_api::sat("rd_z(x) := T. rd_z(1).");
		INFO( printed(kept.report()) );
		REQUIRE( kept.has_value() );
		CHECK( kept.value() );
		auto core = tau_api::unsat_core("rd_z(1).", false);
		INFO( printed(core.report()) );
		REQUIRE( core.has_value() );
		CHECK( core.value().size() == 1 );
		tau_api::reset_definitions();
	}

	// A formula with a trailing '.' is read as a spec, and the formula
	// reading is reported as a rejected candidate under a scope of its own,
	// closed before the spec is decided.
	TEST_CASE("a call with a trailing dot is decided and its report prints") {
		register_definitions();
		auto s = tau_api::sat("rd_t(0).");
		CHECK( no_open_scope(s.report()) );
		INFO( printed(s.report()) );
		REQUIRE( s.has_value() );
		CHECK( s.value() );
		auto f = tau_api::sat("rd_z(1).");
		CHECK( no_open_scope(f.report()) );
		INFO( printed(f.report()) );
		REQUIRE( f.has_value() );
		CHECK( !f.value() );
		auto r = tau_api::realizable("rd_z(1).");
		CHECK( no_open_scope(r.report()) );
		INFO( printed(r.report()) );
		REQUIRE( r.has_value() );
		CHECK( !r.value() );
		tau_api::reset_definitions();
	}

	// The REPL gives F for `dnf rd_z(1)`, `cnf`, `nnf`, `mnf` and `pnf` alike,
	// and x = 0 for each of them on rd_z(x).
	TEST_CASE("the normal forms apply a registered definition") {
		register_definitions();
		using normal_form = result<std::string> (*)(const std::string&);
		const std::pair<const char*, normal_form> forms[] = {
			{ "dnf", &tau_api::dnf }, { "cnf", &tau_api::cnf },
			{ "nnf", &tau_api::nnf }, { "mnf", &tau_api::mnf },
			{ "pnf", &tau_api::pnf } };
		for (const auto& [name, form] : forms) {
			CAPTURE( name );
			auto f = form("rd_z(1)");
			INFO( printed(f.report()) );
			REQUIRE( f.has_value() );
			CHECK( f.value() == "F" );
			auto x = form("rd_z(x)");
			INFO( printed(x.report()) );
			REQUIRE( x.has_value() );
			CHECK( x.value() == "x = 0" );
		}
		tau_api::reset_definitions();
	}

	// The REPL has no command of its own for the Boole normal form; its
	// `normalize rd_z(1)` is F.
	TEST_CASE("boole_normal_form applies a registered definition") {
		register_definitions();
		auto f = tau_api::boole_normal_form("rd_z(1)");
		INFO( printed(f.report()) );
		REQUIRE( f.has_value() );
		CHECK( f.value() == "F" );
		tau_api::reset_definitions();
	}

	// As the REPL's `normalize rd_z(1)` and `normalize rd_z(x)`.
	TEST_CASE("normalize_formula applies a registered definition") {
		register_definitions();
		auto f = tau_api::normalize_formula("rd_z(1)");
		INFO( printed(f.report()) );
		REQUIRE( f.has_value() );
		CHECK( f.value() == "F" );
		auto x = tau_api::normalize_formula("rd_z(x)");
		INFO( printed(x.report()) );
		REQUIRE( x.has_value() );
		CHECK( x.value() == "x = 0" );
		tau_api::reset_definitions();
	}

	// The REPL's `solve rd_z(x)` and `lgrs rd_z(x)` give x := { F }:tau,
	// which the string API renders F.
	TEST_CASE("solve and lgrs apply a registered definition") {
		register_definitions();
		const std::map<std::string, std::string> zero{ { "x", "F" } };
		auto s = tau_api::solve("rd_z(x)");
		INFO( printed(s.report()) );
		REQUIRE( s.has_value() );
		CHECK( s.value() == zero );
		auto l = tau_api::lgrs("rd_z(x)");
		INFO( printed(l.report()) );
		REQUIRE( l.has_value() );
		CHECK( l.value() == zero );
		tau_api::reset_definitions();
	}

	// Read as a term. After `rd_f(x) := x'.` the REPL gives 1 for
	// `dnf rd_f(0) | 0` and `normalize rd_f(0)`, and y'z for
	// `dnf rd_f(y) & z`, and `cnf`, `nnf`, `mnf` and `normalize` alike.
	TEST_CASE("the term normal forms apply a registered function") {
		register_definitions();
		using term_form = result<tref> (*)(tref);
		const std::pair<const char*, term_form> forms[] = {
			{ "dnf", &tau_api::dnf }, { "cnf", &tau_api::cnf },
			{ "nnf", &tau_api::nnf }, { "mnf", &tau_api::mnf },
			{ "normalize_term", &tau_api::normalize_term } };
		auto zero = tau_api::get_term("rd_f(0)");
		REQUIRE( zero.has_value() );
		auto yz = tau_api::get_term("rd_f(y) & z");
		REQUIRE( yz.has_value() );
		for (const auto& [name, form] : forms) {
			CAPTURE( name );
			auto one = form(zero.value());
			INFO( printed(one.report()) );
			REQUIRE( one.has_value() );
			CHECK( matches_bf_mod_and_or(one.value(), "1") );
			auto y = form(yz.value());
			INFO( printed(y.report()) );
			REQUIRE( y.has_value() );
			CHECK( matches_bf_mod_and_or(y.value(), "y'z") );
		}
		auto s = tau_api::normalize_term("rd_f(0)");
		INFO( printed(s.report()) );
		REQUIRE( s.has_value() );
		CHECK( s.value() == "1" );
		tau_api::reset_definitions();
	}

	// The REPL has no command of its own for the Boole normal form; its
	// `normalize rd_f(0)` is 1.
	TEST_CASE("boole_normal_form applies a registered function") {
		register_definitions();
		auto zero = tau_api::get_term("rd_f(0)");
		REQUIRE( zero.has_value() );
		auto one = tau_api::boole_normal_form(zero.value());
		INFO( printed(one.report()) );
		REQUIRE( one.has_value() );
		CHECK( matches_bf_mod_and_or(one.value(), "1") );
		tau_api::reset_definitions();
	}

	// After `rd_z(x) := x = 0.` the REPL's `run always o1[t] = 0 &&
	// rd_z(0).` writes o1[0] := F. After `rd_eq(x, y) := x = y.` its
	// `run always rd_eq(o1[t], i1[t]).` writes T, then F, for the inputs T,
	// then F.
	TEST_CASE("get_interpreter applies a registered definition") {
		register_definitions();
		auto z = tau_api::get_interpreter("always o1[t] = 0 && rd_z(0).");
		INFO( printed(z.report()) );
		REQUIRE( z.has_value() );
		CHECK( step_with(z.value())["o1"] == "F" );
		auto copy = tau_api::get_interpreter("always rd_eq(o1[t], i1[t]).");
		INFO( printed(copy.report()) );
		REQUIRE( copy.has_value() );
		CHECK( step_with(copy.value(), "T.")["o1"] == "T" );
		CHECK( step_with(copy.value(), "F.")["o1"] == "F" );
		tau_api::reset_definitions();
	}

	// The REPL's run adds its definitions to a tau_spec, with the main
	// formula, as a tau_spec built with add() here.
	TEST_CASE("each get_interpreter overload applies a registered definition") {
		register_definitions();
		const char* text = "always rd_eq(o1[t], i1[t]).";
		tau_spec<node_t> parsed;
		REQUIRE( parsed.parse(text) );
		auto as_written = tau_api::get_spec_as_written(text);
		REQUIRE( as_written.has_value() );
		tau_spec<node_t> added;
		REQUIRE( added.add(as_written.value()) );
		auto tree = tau_api::get_spec(text);
		REQUIRE( tree.has_value() );
		std::vector<std::pair<const char*, result<interpreter<node_t>>>> built;
		built.emplace_back("parsed tau_spec", tau_api::get_interpreter(parsed));
		built.emplace_back("added tau_spec", tau_api::get_interpreter(added));
		built.emplace_back("tref", tau_api::get_interpreter(tree.value()));
		for (auto& [name, i] : built) {
			CAPTURE( name );
			INFO( printed(i.report()) );
			REQUIRE( i.has_value() );
			CHECK( step_with(i.value(), "T.")["o1"] == "T" );
			CHECK( step_with(i.value(), "F.")["o1"] == "F" );
		}
		tau_api::reset_definitions();
	}

	TEST_CASE("an added main calls a parsed definition") {
		for (bool chain : { false, true }) for (bool open : { false, true }) {
			CAPTURE( chain );
			CAPTURE( open );
			tau_api::reset_definitions();
			tau_spec<node_t> spec;
			if (!chain) {
				auto main = tau_api::get_formula("f(0) = 0");
				REQUIRE( main.has_value() );
				REQUIRE( spec.add(main.value()) );
				REQUIRE( spec.parse(open ? "f(x) := x & y." : "f(x) := x.") );
			} else {
				REQUIRE( tau_api::get_definition(open ? "h(x) := x & y"
					: "h(x) := x").has_value() );
				auto added = tau_api::get_spec_as_written(
					"g(x) := f(x)'. always o1[t] = g(0).");
				REQUIRE( added.has_value() );
				REQUIRE( spec.add(added.value()) );
				REQUIRE( spec.parse("f(x) := h(x)'.") );
			}
			auto i = tau_api::get_interpreter(spec);
			INFO( printed(i.report()) );
			if (open) {
				CHECK_FALSE( i.has_value() );
				CHECK( printed(i.report()).find("y is a free variable")
					!= std::string::npos );
			} else {
				REQUIRE( i.has_value() );
				if (chain) CHECK( step_with(i.value())["o1"] == "F" );
			}
		}
		tau_api::reset_definitions();
	}

	TEST_CASE("only the definition that applies can contribute a free name") {
		for (bool open : { false, true }) {
			CAPTURE( open );
			tau_api::reset_definitions();
			REQUIRE( tau_api::get_definition(open ? "f(x) := x"
				: "f(x) := x & y").has_value() );
			auto i = tau_api::get_interpreter(open
				? "f(x) := x & y. always o1[t] = f(0)."
				: "f(x) := x. always o1[t] = f(0).");
			INFO( printed(i.report()) );
			if (open) {
				CHECK_FALSE( i.has_value() );
				CHECK( printed(i.report()).find("y is a free variable")
					!= std::string::npos );
			} else {
				REQUIRE( i.has_value() );
				CHECK( step_with(i.value())["o1"] == "F" );
			}
		}
		tau_api::reset_definitions();
	}

	// tau_spec::add keeps the definitions of a specification apart from its
	// main formula: an interpreter of it runs with them, as one of the text
	// does, and names a free variable of either.
	TEST_CASE("a specification given with add runs with its own definitions") {
		tau_api::reset_definitions();
		struct { const char* text; const char* one; const char* zero; } specs[] = {
			{ "ow_n(x) := x'. always o1[t] = ow_n(i1[t]).", "F", "T" },
			{ "ow_n(x) := x'. ow_m(x) := ow_n(ow_n(x)). "
				"always o1[t] = ow_m(i1[t]).", "T", "F" },
			{ "ow_e(x, y) := x = y. always ow_e(o1[t], i1[t]).", "T", "F" },
			{ "ow_s(t) := o1[t] = i1[t]'. always ow_s(t).", "F", "T" } };
		for (const auto& [text, one, zero] : specs) {
			CAPTURE( text );
			auto written = tau_api::get_spec_as_written(text);
			REQUIRE( written.has_value() );
			tau_spec<node_t> added, parsed;
			REQUIRE( added.add(written.value()) );
			REQUIRE( parsed.parse(text) );
			for (auto* spec : { &parsed, &added }) {
				CAPTURE( spec == &added );
				auto i = tau_api::get_interpreter(*spec);
				INFO( printed(i.report()) );
				CHECK( i.has_value() );
				if (!i.has_value()) continue;
				CHECK( step_with(i.value(), "T.")["o1"] == one );
				CHECK( step_with(i.value(), "F.")["o1"] == zero );
			}
		}
		struct { const char* text; const char* name; } refused[] = {
			{ "ow_f(x) := x & y. always o1[t] = ow_f(i1[t]).", "y is a free" },
			{ "ow_n(x) := x'. always o1[t] = ow_n(y).", "y is a free" },
			{ "ow_n(x) := x'. always o1[t] = ow_g(i1[t]).", "Define ow_g" } };
		for (const auto& [text, name] : refused) {
			CAPTURE( text );
			auto written = tau_api::get_spec_as_written(text);
			REQUIRE( written.has_value() );
			tau_spec<node_t> added, parsed;
			REQUIRE( added.add(written.value()) );
			REQUIRE( parsed.parse(text) );
			for (auto* spec : { &parsed, &added }) {
				CAPTURE( spec == &added );
				auto i = tau_api::get_interpreter(*spec);
				INFO( printed(i.report()) );
				CHECK( !i.has_value() );
				CHECK( printed(i.report()).find(name) != std::string::npos );
			}
		}
		tau_api::reset_definitions();
	}

	// An interpreter runs the definitions registered when it is built. The
	// REPL's `rd_z(x) := x = 0.`, `run 1 steps always rd_z(o1[t]).`,
	// `rd_z(x) := x = 1.` and `run 1 steps` write F at both steps.
	TEST_CASE("an interpreter keeps the definitions it was built with") {
		register_definitions();
		auto i = tau_api::get_interpreter("always rd_z(o1[t]).");
		INFO( printed(i.report()) );
		REQUIRE( i.has_value() );
		REQUIRE( tau_api::get_definition("rd_z(x) := x = 1").has_value() );
		CHECK( step_with(i.value())["o1"] == "F" );
		CHECK( step_with(i.value())["o1"] == "F" );
		tau_api::reset_definitions();
	}

	// A revision reads the definitions the interpreter was built with too:
	// rd_z(o1[t]) is o1[t] = 0 there, which replaces o1[t] = 1, as the
	// REPL's run of `u[t] = i1[t] && o1[t] = 1` writes F from the step
	// after the input o1[t] = 0.
	TEST_CASE("a revision applies the definitions the interpreter was built with") {
		register_definitions();
		auto i = tau_api::get_interpreter("always o1[t] = 1.");
		INFO( printed(i.report()) );
		REQUIRE( i.has_value() );
		REQUIRE( tau_api::get_definition("rd_z(x) := x = 1").has_value() );
		const char* revision = "always rd_z(o1[t]:tau)";
		auto extends = tau_api::can_extend(i.value(), revision);
		INFO( printed(extends.report()) );
		REQUIRE( extends.has_value() );
		CHECK( extends.value() );
		auto updated = tau_api::update(i.value(), revision);
		INFO( printed(updated.report()) );
		REQUIRE( updated.has_value() );
		CHECK( updated.value() );
		CHECK( step_with(i.value())["o1"] == "F" );
		tau_api::reset_definitions();
	}

	// A revision is checked for free variables with the definitions it is
	// applied with: a body registered later with the free variable y
	// refuses nothing, and the body the interpreter keeps with y refuses
	// the revision although the body registered later is closed. The
	// REPL's run of `always o1[t] = rd_f(0)` writes T after
	// `rd_f(x) := x'.` and is refused after `rd_f(x) := x & y.`: y is a
	// free variable.
	TEST_CASE("a revision is checked with the definitions the interpreter was built with") {
		auto refused = [](const result<bool>& verdict) {
			const std::string text = printed(verdict.report());
			INFO( text );
			return verdict.has_value() && !verdict.value()
				&& text.find("y is a free variable") != std::string::npos;
		};
		register_definitions();
		REQUIRE( tau_api::get_definition("rd_g(x) := x & y").has_value() );
		auto i = tau_api::get_interpreter("always o1[t] = 0.");
		INFO( printed(i.report()) );
		REQUIRE( i.has_value() );
		REQUIRE( tau_api::get_definition("rd_f(x) := x & y").has_value() );
		REQUIRE( tau_api::get_definition("rd_g(x) := x").has_value() );

		const char* closed = "always o1[t]:tau = rd_f(0)";
		auto extends = tau_api::can_extend(i.value(), closed);
		INFO( printed(extends.report()) );
		REQUIRE( extends.has_value() );
		CHECK( extends.value() );
		auto updated = tau_api::update(i.value(), closed);
		INFO( printed(updated.report()) );
		REQUIRE( updated.has_value() );
		CHECK( updated.value() );
		CHECK( step_with(i.value())["o1"] == "T" );

		const char* open = "always o1[t]:tau = rd_g(1)";
		CHECK( refused(tau_api::can_extend(i.value(), open)) );
		CHECK( refused(tau_api::update(i.value(), open)) );
		CHECK( step_with(i.value())["o1"] == "T" );
		tau_api::reset_definitions();
	}

	// The value of a tau input applies the definitions the interpreter was
	// built with, as a revision does. The REPL's `rd_z(x) := x = 0.`, then
	// `run 2 steps always (u[t] = i1[t] && o1[t] = 1).` with the inputs
	// `always rd_z(o1[t]).` and `F.` writes T, then F, as it does with the
	// input `always o1[t] = 0.` (the control). The input was refused as an
	// open formula.
	TEST_CASE("a tau input applies the definitions the interpreter was built with") {
		for (const char* input : { "always rd_z(o1[t]).",
			"always o1[t] = 0." })
		{
			CAPTURE( input );
			register_definitions();
			auto i = tau_api::get_interpreter(
				"always (u[t] = i1[t] && o1[t] = 1).");
			INFO( printed(i.report()) );
			REQUIRE( i.has_value() );
			REQUIRE( tau_api::get_definition("rd_z(x) := x = 1")
				.has_value() );
			CHECK( step_with(i.value(), input)["o1"] == "T" );
			CHECK( step_with(i.value(), "F.")["o1"] == "F" );
			tau_api::reset_definitions();
		}
	}

	// simplify, anti_prenex and the syntactic simplifications apply no
	// definition, as the REPL keeps `rd_z(1)` and `rd_f(0)` as written. The
	// call they give back is one apply_all_defs still applies a registered
	// definition to: F for rd_z(1) and 1 for rd_f(0), as the REPL's
	// `normalize rd_z(1)` and `normalize rd_f(0)`.
	TEST_CASE("a registered call comes back from simplify as it was called") {
		register_definitions();
		using pass = result<tref> (*)(tref);
		const std::pair<const char*, pass> formula_passes[] = {
			{ "simplify", [](tref x) { return tau_api::simplify(x); } },
			{ "anti_prenex", &tau_api::anti_prenex },
			{ "syntactic_formula_simplification",
				&tau_api::syntactic_formula_simplification } };
		auto z = tau_api::get_formula("rd_z(1)");
		REQUIRE( z.has_value() );
		for (const auto& [name, p] : formula_passes) {
			CAPTURE( name );
			auto s = p(z.value());
			INFO( printed(s.report()) );
			REQUIRE( s.has_value() );
			CHECK( tau::get(s.value()).find_top(is<node_t, tau::ref>) );
			auto a = tau_api::apply_all_defs(s.value());
			INFO( printed(a.report()) );
			REQUIRE( a.has_value() );
			CHECK( tau::get(a.value()).equals_F() );
		}
		const std::pair<const char*, pass> term_passes[] = {
			{ "simplify", [](tref x) { return tau_api::simplify(x); } },
			{ "syntactic_term_simplification",
				&tau_api::syntactic_term_simplification } };
		auto f = tau_api::get_term("rd_f(0)");
		REQUIRE( f.has_value() );
		for (const auto& [name, p] : term_passes) {
			CAPTURE( name );
			auto s = p(f.value());
			INFO( printed(s.report()) );
			REQUIRE( s.has_value() );
			CHECK( tau::get(s.value()).find_top(is<node_t, tau::ref>) );
			auto a = tau_api::apply_all_defs(s.value());
			INFO( printed(a.report()) );
			REQUIRE( a.has_value() );
			CHECK( !tau::get(a.value()).find_top(is<node_t, tau::ref>) );
			CHECK( tau::get(a.value()).to_str() == "1" );
		}
		tau_api::reset_definitions();
	}

	// apply_all_defs and apply_defs type a call against the head of the
	// definition it calls, as simplify does: a call whose argument is
	// typed matches a head get_definition stored untyped, and is expanded
	// as the REPL expands it, never left as it was called. The definitions
	// are registered anew for each type: one has one type.
	TEST_CASE("a call with a typed argument is expanded by apply_all_defs") {
		for (const char* type : { "tau", "sbf" }) {
			CAPTURE( type );
			register_definitions();
			const std::string z = std::string("z:") + type;
			auto f = tau_api::get_formula("rd_f(" + z + ") = 0");
			REQUIRE( f.has_value() );
			auto a = tau_api::apply_all_defs(f.value());
			INFO( printed(a.report()) );
			REQUIRE( a.has_value() );
			CHECK( !tau::get(a.value()).find_top(is<node_t, tau::ref>) );
			CHECK( tau::get(a.value()).to_str() == "z' = 0" );
			auto p = tau_api::get_formula("rd_z(" + z + ")");
			REQUIRE( p.has_value() );
			auto ap = tau_api::apply_all_defs(p.value());
			INFO( printed(ap.report()) );
			REQUIRE( ap.has_value() );
			CHECK( !tau::get(ap.value()).find_top(is<node_t, tau::ref>) );
			CHECK( tau::get(ap.value()).to_str() == "z = 0" );
			auto as = tau_api::apply_all_defs("rd_f(" + z + ") = 0");
			INFO( printed(as.report()) );
			REQUIRE( as.has_value() );
			CHECK( as.value() == "z' = 0" );
			auto d = tau_api::apply_def("rd_g(x) := x'",
				"rd_g(" + z + ") = 0");
			INFO( printed(d.report()) );
			REQUIRE( d.has_value() );
			CHECK( d.value() == "z' = 0" );
		}
		tau_api::reset_definitions();
	}

	// A call whose argument is typed other than the typed parameter of
	// its definition is a type error, as the REPL refuses it, and so is
	// an expansion that gives a parameter arguments of two types; the
	// agreeing call is expanded.
	TEST_CASE("a call its definition's parameter types refuse is a type error") {
		register_definitions();
		REQUIRE( tau_api::get_definition("rd_s(x:sbf) := x = 0")
			.has_value() );
		auto agree = tau_api::get_formula("rd_s(z:sbf)");
		REQUIRE( agree.has_value() );
		auto a = tau_api::apply_all_defs(agree.value());
		INFO( printed(a.report()) );
		REQUIRE( a.has_value() );
		CHECK( tau::get(a.value()).to_str() == "z = 0" );
		auto disagree = tau_api::get_formula("rd_s(z:tau)");
		REQUIRE( disagree.has_value() );
		auto e = tau_api::apply_all_defs(disagree.value());
		CHECK( !e.has_value() );
		REQUIRE( no_open_scope(e.report()) );
		CHECK( report_has_code(e.report(), code::type_error) );
		// a definition given to apply_defs, not registered
		auto def = tau::get("rd_h(x:sbf) := x = 0",
			get_options<node_t>(tau::rec_relation, true));
		REQUIRE( def.has_value() );
		REQUIRE( def.value() );
		auto call = tau_api::get_formula("rd_h(z:tau)");
		REQUIRE( call.has_value() );
		auto d = tau_api::apply_defs(subtree_set<node_t>{ def.value() },
			call.value());
		CHECK( !d.has_value() );
		REQUIRE( no_open_scope(d.report()) );
		CHECK( report_has_code(d.report(), code::type_error) );
		auto two = tau_api::get_formula("rd_eq(z:tau, w:sbf)");
		REQUIRE( two.has_value() );
		auto t = tau_api::apply_all_defs(two.value());
		CHECK( !t.has_value() );
		REQUIRE( no_open_scope(t.report()) );
		CHECK( report_has_code(t.report(), code::type_error) );
		tau_api::reset_definitions();
	}

	// A call a definition's body makes with the argument of a typed call
	// (rd_c(x) := rd_z(x) called as rd_c(z:sbf)) is typed against its own
	// head and expanded too, never left as rd_z(z:sbf); one that the
	// typed parameter of its definition refuses is a type error.
	TEST_CASE("a call an expansion brings in is typed and expanded") {
		for (const char* type : { "tau", "sbf" }) {
			CAPTURE( type );
			register_definitions();
			const std::string z = std::string("z:") + type;
			auto c = tau_api::get_formula("rd_c(" + z + ")");
			REQUIRE( c.has_value() );
			auto a = tau_api::apply_all_defs(c.value());
			INFO( printed(a.report()) );
			REQUIRE( a.has_value() );
			CHECK( !tau::get(a.value()).find_top(is<node_t, tau::ref>) );
			CHECK( tau::get(a.value()).to_str() == "z = 0" );
			auto as = tau_api::apply_all_defs("rd_c(" + z + ")");
			INFO( printed(as.report()) );
			REQUIRE( as.has_value() );
			CHECK( as.value() == "z = 0" );
			auto d = tau_api::apply_defs(std::set<std::string>{
				"rd_n(x) := rd_m(x) = 0", "rd_m(x) := x'" },
				"rd_n(" + z + ")");
			INFO( printed(d.report()) );
			REQUIRE( d.has_value() );
			CHECK( d.value() == "z' = 0" );
		}
		REQUIRE( tau_api::get_definition("rd_s(x:sbf) := x = 0")
			.has_value() );
		REQUIRE( tau_api::get_definition("rd_cs(x) := rd_s(x)")
			.has_value() );
		auto agree = tau_api::get_formula("rd_cs(z:sbf)");
		REQUIRE( agree.has_value() );
		auto a = tau_api::apply_all_defs(agree.value());
		INFO( printed(a.report()) );
		REQUIRE( a.has_value() );
		CHECK( tau::get(a.value()).to_str() == "z = 0" );
		CHECK( refused_as_type_error("rd_cs(z:tau)") );
		tau_api::reset_definitions();
	}

	// A definition read raw keeps its parameter's annotation as written,
	// untyped; the call is still typed against it, and refused by it, as
	// the REPL refuses rd_r(z:tau) after rd_r(x:sbf) := x = 0.
	TEST_CASE("a raw definition's annotated parameter refuses a call") {
		tau_api::reset_definitions();
		REQUIRE( tau_api::get_definition("rd_r(x:sbf) := x = 0", false)
			.has_value() );
		auto agree = tau_api::get_formula("rd_r(z:sbf)");
		REQUIRE( agree.has_value() );
		auto a = tau_api::apply_all_defs(agree.value());
		INFO( printed(a.report()) );
		REQUIRE( a.has_value() );
		CHECK( tau::get(a.value()).to_str() == "z = 0" );
		CHECK( refused_as_type_error("rd_r(z:tau)") );
		tau_api::reset_definitions();
	}

	// A bare family parameter (x:bv) takes an argument of a width of the
	// family (bv[8]), as inference unifies the two: the call is expanded,
	// never refused as a type error. A width of another family is refused.
	TEST_CASE("a bare family parameter takes an argument of a width of it") {
		tau_api::reset_definitions();
		auto def = tau_api::get_definition("rd_b(x:bv) := x = 0");
		INFO( printed(def.report()) );
		// a bare family a definition cannot complete is refused when
		// it is registered, and no call then reaches it
		if (!def.has_value()) {
			CHECK( report_has_code(def.report(), code::type_error) );
			return;
		}
		auto call = tau_api::get_formula("rd_b(z:bv[8])");
		REQUIRE( call.has_value() );
		auto a = tau_api::apply_all_defs(call.value());
		INFO( printed(a.report()) );
		CHECK( !report_has_code(a.report(), code::type_error) );
		REQUIRE( a.has_value() );
		CHECK( !tau::get(a.value()).find_top(is<node_t, tau::ref>) );
		// the expansion is typed with the width, as the REPL types the
		// definition with the call: no node of it keeps the bare family
		tref x = tau::get(def.value()).find_top(is<node_t, tau::variable>);
		tref z = tau::get(a.value()).find_top(is<node_t, tau::variable>);
		REQUIRE( x );
		REQUIRE( z );
		const size_t bare = tau::get(x).get_ba_type();
		if (bare != tau::get(z).get_ba_type())
			CHECK( !tau::get(a.value()).find_top([bare](tref n) {
				return tau::get(n).get_ba_type() == bare; }) );
		CHECK( refused_as_type_error("rd_b(z:sbf)") );
		tau_api::reset_definitions();
	}

	// The steps of rd_fp are T, F, F, T, T, ..., whatever its argument, so
	// its fixed point is T. One that folds, as {a|a'} to 1, names the same
	// value: the enumeration must not take the folding for a step.
	TEST_CASE("a fixed point call at an argument that folds") {
		tau_api::reset_definitions();
		for (const char* rule : { "rd_fp[0](x:sbf) := T",
			"rd_fp[1](x:sbf) := F",
			"rd_fp[n](x:sbf) := rd_fp[n-1](x) || !rd_fp[n-2](x)" })
				REQUIRE( tau_api::get_definition(rule).has_value() );
		for (const char* call : { "rd_fp({a}:sbf)", "rd_fp({a|a'}:sbf)",
			"rd_fp({a&a'}:sbf)", "all x:sbf rd_fp(x | x')" })
		{
			CAPTURE( call );
			auto v = tau_api::valid(call);
			INFO( printed(v.report()) );
			REQUIRE( v.has_value() );
			CHECK( v.value() );
		}
		tau_api::reset_definitions();
	}

	// A recursive definition expands a level a round, each level's call
	// typed against the head again: no count of the definitions bounds
	// the rounds, and f[10](z:sbf) is expanded to z = 0, as the REPL
	// expands it, never refused. A formula that is read gives it its type, so
	// it is stated anew for the second one.
	TEST_CASE("a recursive definition is expanded at every level") {
		for (const char* type : { "sbf", "tau" }) {
			CAPTURE( type );
			tau_api::reset_definitions();
			REQUIRE( tau_api::get_definition("rd_rec[0](x) := x = 0")
				.has_value() );
			REQUIRE( tau_api::get_definition(
				"rd_rec[n](x) := rd_rec[n-1](x)").has_value() );
			const std::string call =
				std::string("rd_rec[10](z:") + type + ")";
			auto f = tau_api::get_formula(call);
			INFO( printed(f.report()) );
			REQUIRE( f.has_value() );
			auto a = tau_api::apply_all_defs(f.value());
			INFO( printed(a.report()) );
			REQUIRE( a.has_value() );
			CHECK( !tau::get(a.value()).find_top(is<node_t, tau::ref>) );
			CHECK( tau::get(a.value()).to_str() == "z = 0" );
			auto as = tau_api::apply_all_defs(call);
			INFO( printed(as.report()) );
			REQUIRE( as.has_value() );
			CHECK( as.value() == "z = 0" );
			auto d = tau_api::apply_defs(std::set<std::string>{
				"rd_drec[0](x) := x = 0",
				"rd_drec[n](x) := rd_drec[n-1](x)" },
				std::string("rd_drec[10](z:") + type + ")");
			INFO( printed(d.report()) );
			REQUIRE( d.has_value() );
			CHECK( d.value() == "z = 0" );
		}
		tau_api::reset_definitions();
	}

	// A fixed point call with a typed argument (rd_g(z:sbf)) unfolds
	// rd_g[i-1](z:sbf) inside the fixed point calculation, where its calls
	// are never typed again: the definitions are typed with the argument's
	// type before they are applied, so the calls the expansion makes match
	// them, and the fixed point is z = 0, as the REPL's `normalize
	// rd_g(z:sbf)` gives it, never "a call remains". A recurrence
	// whose steps differ (F, then z = 0) reaches the same fixed point.
	TEST_CASE("a fixed point call with a typed argument is calculated") {
		for (const char* type : { "sbf", "tau" }) {
			CAPTURE( type );
			tau_api::reset_definitions();
			REQUIRE( tau_api::get_definition("rd_g[0](x) := x = 0")
				.has_value() );
			REQUIRE( tau_api::get_definition(
				"rd_g[n](x) := rd_g[n-1](x)").has_value() );
			REQUIRE( tau_api::get_definition("rd_k[0](x) := F")
				.has_value() );
			REQUIRE( tau_api::get_definition(
				"rd_k[n](x) := rd_k[n-1](x) || x = 0").has_value() );
			const std::string z = std::string("z:") + type;
			auto zero = tau_api::get_formula(z + " = 0");
			REQUIRE( zero.has_value() );
			for (const char* name : { "rd_g", "rd_k" }) {
				CAPTURE( name );
				const std::string call =
					std::string(name) + "(" + z + ")";
				auto f = tau_api::get_formula(call);
				INFO( printed(f.report()) );
				REQUIRE( f.has_value() );
				auto a = tau_api::apply_all_defs(f.value());
				INFO( printed(a.report()) );
				REQUIRE( a.has_value() );
				CHECK( !tau::get(a.value()).find_top(
					is<node_t, tau::ref>) );
				auto eq = are_nso_equivalent<node_t>(a.value(),
					zero.value());
				REQUIRE( eq.has_value() );
				CHECK( eq.value() );
				auto as = tau_api::apply_all_defs(call);
				INFO( printed(as.report()) );
				REQUIRE( as.has_value() );
				CHECK( as.value().find("rd_") == std::string::npos );
				CHECK( as.value() == tau_api::to_str(a.value()) );
			}
			// the definitions given to apply_defs, not registered
			const std::set<std::string> given{
				"rd_dg[0](x) := x = 0",
				"rd_dg[n](x) := rd_dg[n-1](x)" };
			const std::string call = "rd_dg(" + z + ")";
			auto d = tau_api::apply_defs(given, call);
			INFO( printed(d.report()) );
			REQUIRE( d.has_value() );
			CHECK( d.value().find("rd_") == std::string::npos );
			subtree_set<node_t> defs;
			for (const std::string& text : given) {
				auto def = tau::get(text,
					get_options<node_t>(tau::rec_relation, true));
				REQUIRE( def.has_value() );
				REQUIRE( def.value() );
				defs.insert(def.value());
			}
			auto dc = tau_api::get_formula(call);
			INFO( printed(dc.report()) );
			REQUIRE( dc.has_value() );
			auto dt = tau_api::apply_defs(defs, dc.value());
			INFO( printed(dt.report()) );
			REQUIRE( dt.has_value() );
			CHECK( !tau::get(dt.value()).find_top(is<node_t, tau::ref>) );
			auto deq = are_nso_equivalent<node_t>(dt.value(),
				zero.value());
			REQUIRE( deq.has_value() );
			CHECK( deq.value() );
			CHECK( d.value() == tau_api::to_str(dt.value()) );
		}
		tau_api::reset_definitions();
	}

	// A fixed point call whose argument the typed parameter of its
	// definition refuses stays a type error, as the REPL refuses
	// `normalize rd_gs(z:tau)` after rd_gs[0](x:sbf) := x = 0.
	TEST_CASE("a fixed point call its parameter types refuse is a type error") {
		tau_api::reset_definitions();
		REQUIRE( tau_api::get_definition("rd_gs[0](x:sbf) := x = 0")
			.has_value() );
		REQUIRE( tau_api::get_definition(
			"rd_gs[n](x:sbf) := rd_gs[n-1](x)").has_value() );
		auto agree = tau_api::get_formula("rd_gs(z:sbf)");
		REQUIRE( agree.has_value() );
		auto a = tau_api::apply_all_defs(agree.value());
		INFO( printed(a.report()) );
		REQUIRE( a.has_value() );
		CHECK( !tau::get(a.value()).find_top(is<node_t, tau::ref>) );
		CHECK( refused_as_type_error("rd_gs(z:tau)") );
		auto s = tau_api::apply_all_defs(std::string("rd_gs(z:tau)"));
		CHECK( !s.has_value() );
		REQUIRE( no_open_scope(s.report()) );
		CHECK( report_has_code(s.report(), code::type_error) );
		auto d = tau_api::apply_defs(std::set<std::string>{
			"rd_dgs[0](x:sbf) := x = 0",
			"rd_dgs[n](x:sbf) := rd_dgs[n-1](x)" }, "rd_dgs(z:tau)");
		CHECK( !d.has_value() );
		REQUIRE( no_open_scope(d.report()) );
		CHECK( report_has_code(d.report(), code::type_error) );
		tau_api::reset_definitions();
	}

	// Everything is hard-typed: a definition has one type, as at the prompt.
	// One whose text gives none takes it from its calls, and two calls at two
	// types are refused, in one formula and in two, with both of them named. A
	// function and a predicate, with an index and without one, are alike.
	TEST_CASE("calls of one definition at two types are refused") {
		auto registered = [] {
			tau_api::reset_definitions();
			for (const char* text : { "rd_g[0](x) := x = 0",
				"rd_g[n](x) := rd_g[n-1](x)", "rd_h(x) := x = 0",
				"rd_u(x) := x'" })
					REQUIRE( tau_api::get_definition(text).has_value() );
		};
		// each call at sbf and at tau, and what the first one is
		struct two_calls { std::string one, other, first; };
		const std::vector<two_calls> cases{
			{ "rd_h(w:sbf)", "rd_h(v:tau)", "w:sbf = 0" },
			{ "rd_g(w:sbf)", "rd_g(v:tau)", "w:sbf = 0" },
			{ "rd_u(w:sbf) = 0", "rd_u(v:tau) = 0", "w:sbf = 1" } };
		for (const auto& [one, other, first] : cases) {
			CAPTURE( one );
			const std::string name = one.substr(0, one.find('('));
			registered();
			CHECK( refused_as_type_error(one + " && " + other) );
			// a formula that is refused gives no type
			CHECK( tau_api::apply_all_defs(other).has_value() );
			registered();
			auto f = tau_api::get_formula(one);
			REQUIRE( f.has_value() );
			auto a = tau_api::apply_all_defs(f.value());
			INFO( printed(a.report()) );
			REQUIRE( a.has_value() );
			auto expected = tau_api::get_formula(first);
			REQUIRE( expected.has_value() );
			auto eq = are_nso_equivalent<node_t>(a.value(), expected.value());
			REQUIRE( eq.has_value() );
			CHECK( eq.value() );
			// the type stays with the definition
			CHECK( refused_as_type_error(other) );
			auto second = tau_api::apply_all_defs(other);
			CHECK( !second.has_value() );
			const std::string says = printed(second.report());
			CAPTURE( says );
			CHECK( says.find(name + "(w") != std::string::npos );
			CHECK( says.find(name + "(v") != std::string::npos );
			// and a definition stated anew starts afresh
			registered();
			CHECK( tau_api::apply_all_defs(other).has_value() );
		}
		// definitions given to apply_defs, not registered: one text each time
		const std::set<std::string> given{
			"rd_dg[0](x) := x = 0", "rd_dg[n](x) := rd_dg[n-1](x)" };
		auto both = tau_api::apply_defs(given, "rd_dg(z:sbf) && rd_dg(w:tau)");
		CHECK( !both.has_value() );
		REQUIRE( no_open_scope(both.report()) );
		CHECK( report_has_code(both.report(), code::type_error) );
		CHECK( tau_api::apply_defs(given, "rd_dg(z:sbf)").has_value() );
		CHECK( tau_api::apply_defs(given, "rd_dg(w:tau)").has_value() );
		tau_api::reset_definitions();
	}

	// What is refused gives no type, also a call that is refused after its text is
	// typed: here for the free variable.
	TEST_CASE("a call of the library that is refused gives a definition no type") {
		tau_api::reset_definitions();
		REQUIRE( tau_api::get_definition("rd_f(x) := x").has_value() );
		CHECK( !tau_api::valid("rd_f(w:sbf) = w").has_value() );
		auto v = tau_api::valid("all w:bv[4] rd_f(w) = w");
		INFO( printed(v.report()) );
		REQUIRE( v.has_value() );
		CHECK( v.value() );
		tau_api::reset_definitions();
	}

	// A definition that a text states is one of its own, also where a registered one is the
	// same word for word: neither gives the other a type.
	TEST_CASE("a text that states a registered definition has one of its own") {
		const std::string own = "rd_f(x) := x. all v:sbf rd_f(v) = v",
			registered = "all w:bv[4] rd_f(w) = w";
		for (const auto& texts : { std::pair{ own, registered },
			std::pair{ registered, own } })
		{
			tau_api::reset_definitions();
			REQUIRE( tau_api::get_definition("rd_f(x) := x").has_value() );
			for (const std::string& text : { texts.first, texts.second }) {
				CAPTURE( text );
				auto v = tau_api::valid(text);
				INFO( printed(v.report()) );
				REQUIRE( v.has_value() );
				CHECK( v.value() );
			}
		}
		// a call of the registered one gives it the type
		CHECK( !tau_api::valid("all v:tau rd_f(v) = v").has_value() );
		tau_api::reset_definitions();
	}

	// The witness for a is its complement. The call gives both variables
	// their algebra, which the definition keeps for the next call.
	TEST_CASE("a registered parameter and its witness take the type of the call") {
		tau_api::reset_definitions();
		REQUIRE( tau_api::get_definition("rd_p(x) := ex y y = x'").has_value() );
		auto v = tau_api::valid("all a:sbf rd_p(a)");
		INFO( printed(v.report()) );
		REQUIRE( v.has_value() );
		CHECK( v.value() );
		auto other = tau_api::valid("all b:bv[4] rd_p(b)");
		CHECK( !other.has_value() );
		const auto message = printed(other.report());
		CAPTURE( message );
		CHECK( message.find("the type sbf") != std::string::npos );
		CHECK( message.find("the type bv[4]") != std::string::npos );
		tau_api::reset_definitions();
	}

	// A quantified variable of the name of a parameter is no occurrence of
	// it: the definition typed with the argument of its call leaves the
	// binder's variable its own type. For rd_qe(z:tau, w:sbf), ex x x = w is T.
	// For rd_qa, all x x != w is F. Both give z = 0. Retyped with
	// the parameter, the bound x would be a tau equated with an sbf, and
	// the fixed point would not be calculated.
	TEST_CASE("a quantified variable of a parameter's name keeps its type") {
		tau_api::reset_definitions();
		REQUIRE( tau_api::get_definition(
			"rd_qe[0](x, y) := x = 0 && (ex x x = y:sbf)").has_value() );
		REQUIRE( tau_api::get_definition(
			"rd_qe[n](x, y) := rd_qe[n-1](x, y)").has_value() );
		REQUIRE( tau_api::get_definition(
			"rd_qa[0](x, y) := x = 0 || (all x x != y:sbf)").has_value() );
		REQUIRE( tau_api::get_definition(
			"rd_qa[n](x, y) := rd_qa[n-1](x, y)").has_value() );
		auto zero = tau_api::get_formula("z:tau = 0");
		REQUIRE( zero.has_value() );
		for (const char* name : { "rd_qe", "rd_qa" }) {
			CAPTURE( name );
			const std::string call = std::string(name) + "(z:tau, w:sbf)";
			auto f = tau_api::get_formula(call);
			INFO( printed(f.report()) );
			REQUIRE( f.has_value() );
			auto a = tau_api::apply_all_defs(f.value());
			INFO( printed(a.report()) );
			REQUIRE( a.has_value() );
			CHECK( !tau::get(a.value()).find_top(is<node_t, tau::ref>) );
			auto eq = are_nso_equivalent<node_t>(a.value(), zero.value());
			REQUIRE( eq.has_value() );
			CHECK( eq.value() );
			auto as = tau_api::apply_all_defs(call);
			INFO( printed(as.report()) );
			REQUIRE( as.has_value() );
			CHECK( as.value() == tau_api::to_str(a.value()) );
		}
		tau_api::reset_definitions();
	}

	// A fixed point definition whose rules mix an annotated and an untyped
	// parameter (rd_m[0](x:sbf) := x = 0, rd_m[n](x) := rd_m[n-1](x)) is
	// read for rd_m(z:sbf), whose argument has the annotation's type, and
	// its fixed point is z = 0, never "a call remains".
	TEST_CASE("a fixed point call of rules with a mixed parameter is calculated") {
		tau_api::reset_definitions();
		REQUIRE( tau_api::get_definition("rd_m[0](x:sbf) := x = 0")
			.has_value() );
		REQUIRE( tau_api::get_definition("rd_m[n](x) := rd_m[n-1](x)")
			.has_value() );
		auto zero = tau_api::get_formula("z:sbf = 0");
		REQUIRE( zero.has_value() );
		auto f = tau_api::get_formula("rd_m(z:sbf)");
		INFO( printed(f.report()) );
		REQUIRE( f.has_value() );
		auto a = tau_api::apply_all_defs(f.value());
		INFO( printed(a.report()) );
		REQUIRE( a.has_value() );
		CHECK( !tau::get(a.value()).find_top(is<node_t, tau::ref>) );
		auto eq = are_nso_equivalent<node_t>(a.value(), zero.value());
		REQUIRE( eq.has_value() );
		CHECK( eq.value() );
		auto as = tau_api::apply_all_defs(std::string("rd_m(z:sbf)"));
		INFO( printed(as.report()) );
		REQUIRE( as.has_value() );
		CHECK( as.value() == tau_api::to_str(a.value()) );
		tau_api::reset_definitions();
	}

	// A definition whose body has a free variable other than its
	// parameters (rd_f(x) := x = y), and one that calls it
	// (rd_fc(x) := rd_f(x)), have one type as any other: rd_f(z:sbf) and
	// rd_f(w:tau) in one formula are a type error, and a single call expands.
	TEST_CASE("a definition with a free variable besides its parameters has one type") {
		tau_api::reset_definitions();
		REQUIRE( tau_api::get_definition("rd_f(x) := x = y")
			.has_value() );
		REQUIRE( tau_api::get_definition("rd_fc(x) := rd_f(x)")
			.has_value() );
		for (const char* text : { "rd_f(z:sbf) && rd_f(w:tau)",
			"rd_fc(z:sbf) && rd_fc(w:tau)" })
		{
			CAPTURE( text );
			CHECK( refused_as_type_error(text) );
			auto s = tau_api::apply_all_defs(std::string(text));
			CHECK( !s.has_value() );
			REQUIRE( no_open_scope(s.report()) );
			CHECK( printed(s.report()).find('#') == std::string::npos );
		}
		for (const char* text : { "rd_f(z:sbf)", "rd_fc(z:sbf)" }) {
			CAPTURE( text );
			auto f = tau_api::get_formula(text);
			INFO( printed(f.report()) );
			REQUIRE( f.has_value() );
			auto a = tau_api::apply_all_defs(f.value());
			INFO( printed(a.report()) );
			REQUIRE( a.has_value() );
			CHECK( !tau::get(a.value()).find_top(is<node_t, tau::ref>) );
			CHECK( tau_api::to_str(a.value()).find('#')
				== std::string::npos );
		}
		tau_api::reset_definitions();
	}

	// A definition that calls itself comes back to the formula it started
	// from: a cycle, refused as the REPL refuses it, never returned with
	// its call left in it.
	TEST_CASE("a definition that calls itself is refused as a cycle") {
		tau_api::reset_definitions();
		REQUIRE( tau_api::get_definition("rd_l(x) := rd_l(x)")
			.has_value() );
		auto f = tau_api::get_formula("rd_l(z:sbf)");
		INFO( printed(f.report()) );
		REQUIRE( f.has_value() );
		auto a = tau_api::apply_all_defs(f.value());
		INFO( printed(a.report()) );
		CHECK( !a.has_value() );
		tau_api::reset_definitions();
	}

	// A call of no definition stays an error, and the error prints.
	TEST_CASE("an undefined call is an error that prints") {
		tau_api::reset_definitions();
		for (const char* text : { "rd_undefined(0)", "rd_undefined(0)." }) {
			CAPTURE( text );
			auto s = tau_api::sat(text);
			CHECK( !s.has_value() );
			REQUIRE( no_open_scope(s.report()) );
			std::ostringstream os;
			s.report().print(os);
			CHECK( os.str().find("unresolved function or predicate symbol")
				!= std::string::npos );
		}
	}

	// A call that no definition applies to has no meaning, so every route
	// to a decision gives the error sat gives, before it decides anything:
	// a spec with definitions of its own (as the Python binding passes
	// one), a running spec's revision, the preferences of a spec. Through
	// the LTL(ABA) pipeline they said instead that the LTL skeleton has no
	// proposition for the call, so realizability could not be decided.
	TEST_CASE("an undefined call is the user's error on every route") {
		tau_api::reset_definitions();
#ifdef TAU_PACK_HAS_BA_BV
		const std::string type = ":bv[8]";
#else
		const std::string type = ":sbf";
#endif
		const std::string defs = "rd_one(x" + type + ") := x = 1. ";
		const std::string ltl = "G (i1[t]" + type
			+ " = 1 -> F rd_undefined(o1[t]" + type + "))";
		const std::string spec = defs + ltl + ".";
		auto refused = [](auto&& res) {
			INFO( printed(res.report()) );
			CHECK( !res.has_value() );
			CHECK( report_fails_only_with(res.report(), code::not_found) );
			const std::string text = printed(res.report());
			CHECK( text.find("unresolved function or predicate symbol: no "
				"definition applies to it") != std::string::npos );
			CHECK( text.find("rd_undefined(") != std::string::npos );
		};
		refused(tau_api::sat(spec));
		refused(tau_api::unsat(spec));
		refused(tau_api::valid(spec));
		// a spec without a temporal operator: valid normalizes it
		refused(tau_api::valid(defs
			+ "all y (rd_one(y" + type + ") || rd_undefined(y" + type
			+ "))."));
		refused(tau_api::realizable(spec));
		refused(tau_api::unrealizable(spec));
		refused(tau_api::get_interpreter(spec));
		// the call in the body of a definition the spec calls
		refused(tau_api::realizable("rd_via(x" + type
			+ ") := rd_undefined(x). G (i1[t]" + type
			+ " = 1 -> F rd_via(o1[t]" + type + "))."));
		preference_order po;
		po.entries.push_back({ "o1", "{ 1 }" + type });
		refused(tau_api::apply_preferences(spec, po));
		auto i = tau_api::get_interpreter("always o1[t]" + type + " = 0.");
		INFO( printed(i.report()) );
		REQUIRE( i.has_value() );
		for (const std::string& revision : {
			"always rd_undefined(o1[t]" + type + ")", ltl })
		{
			CAPTURE( revision );
			refused(tau_api::can_extend(i.value(), revision));
			refused(tau_api::update(i.value(), revision));
		}
		// a call of a definition still decides
		auto defined = tau_api::sat(defs + "always rd_one(o1[t]" + type + ").");
		INFO( printed(defined.report()) );
		REQUIRE( defined.has_value() );
		CHECK( defined.value() );
	}

	// Over finite traces an argument is a read of the comparison it stands
	// in: `x = x` with o1[t-1] for x is false at step 0, so nothing folds
	// before the calls are expanded.
	TEST_CASE("over finite traces a call is expanded before a comparison folds") {
		tau_api::reset_definitions();
		option_text_guard semantics("ltl-semantics", "finite");
		const std::vector<std::pair<std::string, bool>> asked{
			{ "rd_same(x:sbf) := x = x. G rd_same(o1[t-1]:sbf).", false },
			{ "rd_same(x:sbf) := x = x. G rd_same(o1[t]:sbf).", true },
			{ "rd_unit(x:sbf) := x = 1. G (rd_unit(o1[t]:sbf)"
				" && o2[t-1]:sbf = o2[t-1]:sbf).", false },
			{ "rd_unit(x:sbf) := x = 1. G (rd_unit(o1[t]:sbf)"
				" && o2[t]:sbf = o2[t]:sbf).", true } };
		for (const auto& question : asked) {
			const std::string& spec = question.first;
			CAPTURE(spec);
			auto answers = [&](const auto& r) {
				INFO( printed(r.report()) );
				REQUIRE( r.has_value() );
				CHECK( r.value() == question.second );
			};
			answers(tau_api::sat(spec));
			answers(tau_api::realizable(spec));
		}
	}

	// A text is read as stated after the registered definitions: of a recurrence and a
	// definition without an index its own one has the calls without an index.
	TEST_CASE("the definition of a text has the calls without an index") {
		const std::string plain = "rd_h(x:sbf) := x = 1",
			first = "rd_h[0](x:sbf) := x = 0",
			next = "rd_h[n](x:sbf) := rd_h[n-1](x)";
		auto answers = [](const std::vector<std::string>& registered,
			const std::string& text, bool right)
		{
			CAPTURE( text );
			tau_api::reset_definitions();
			for (const std::string& d : registered)
				REQUIRE( tau_api::get_definition(d).has_value() );
			auto s = tau_api::sat(text);
			INFO( printed(s.report()) );
			REQUIRE( s.has_value() );
			CHECK( s.value() == right );
			tau_api::reset_definitions();
		};
		answers({ plain }, first + ". " + next + ". rd_h(1:sbf).", false);
		answers({ first, next }, plain + ". rd_h(1:sbf).", true);
		answers({ first, next }, plain + ". rd_h[2](0:sbf) && rd_h(1:sbf).",
			true);
		// among the registered ones the later has them
		answers({ first, next, plain }, "rd_h(1:sbf)", true);
		answers({ plain, first, next }, "rd_h(1:sbf)", false);
		answers({ first, next, plain },
			"rd_h[2](0:sbf) && { always rd_h(1:sbf) }:tau != 0", true);
	}

	// A recurrence removes the definition without an index of its name.
	TEST_CASE("a recurrence takes the place of a registered definition") {
		tau_api::reset_definitions();
		auto rules_after = [](const char* text) {
			REQUIRE( tau_api::get_definition(text).has_value() );
			return definitions<node_t>::instance().size();
		};
		CHECK( rules_after("rd_h(x:sbf) := x = 1") == 1 );
		CHECK( rules_after("rd_k(x:sbf) := x = 1") == 2 );
		CHECK( rules_after("rd_h[0](x:sbf) := x = 0") == 2 );
		CHECK( rules_after("rd_h[n](x:sbf) := rd_h[n-1](x)") == 3 );
		CHECK( rules_after("rd_h(x:sbf) := x = 1") == 4 );
		CHECK( rules_after("rd_h[0](x:sbf) := x = 0") == 3 );
		tau_api::reset_definitions();
	}

	// `x = x` and `x & 0` lose their x when they are simplified. A call can put a read
	// there that no step before the first one has, and the statement depends on it.
	TEST_CASE("a registered definition keeps what a call reads before step 0"
		* doctest::skip(!ltlsynt_available())) {
		const std::pair<const char*, const char*> cases[] {
			{ "rd_same(x:sbf) := x = x", "rd_same(o1[t-1]:sbf)" },
			{ "rd_none(x:sbf) := x & 0", "rd_none(o1[t-1]:sbf) = 0" } };
		for (const auto& c : cases) {
			const char* rule = c.first;
			CAPTURE( rule );
			const std::string spec = std::string("always (o2[t]:sbf = 1 && ")
				+ c.second + ")";
			tau_api::reset_definitions();
			// as in a text that states the definition itself
			auto stated = tau_api::sat(std::string(rule) + ". " + spec + ".");
			INFO( "stated in the text: " << printed(stated.report()) );
			CHECK( !stated.has_value() );
			CHECK( report_has_code(stated.report(), code::unsupported_operation) );
			REQUIRE( tau_api::get_definition(rule).has_value() );
			auto s = tau_api::sat(spec);
			INFO( printed(s.report()) );
			CHECK( !s.has_value() );
			CHECK( report_has_code(s.report(), code::unsupported_operation) );
			CHECK( !tau_api::get_interpreter(spec + ".").has_value() );
			if (auto fm = tau_api::get_formula(spec); fm.has_value())
				CHECK( !tau_api::sat(fm.value()).has_value() );
		}
		// every step has its own o1[t]
		REQUIRE( tau_api::get_definition(cases[0].first).has_value() );
		auto now = tau_api::sat("always (o2[t]:sbf = 1 && rd_same(o1[t]:sbf))");
		INFO( printed(now.report()) );
		REQUIRE( now.has_value() );
		CHECK( now.value() );
		tau_api::reset_definitions();
	}

	// README, `tau` as the default type: a variable passed as an argument needs its own type
	// or one from its context, and p(a) after p(x : sbf) is refused.
	TEST_CASE("a call is typed alike with a definition of the text and a registered one"
		* doctest::skip(!ltlsynt_available())) {
		for (const char* rule : { "rd_same(x:sbf) := x = x",
			"rd_one(x:sbf) := x = 1", "rd_part(x:sbf) := x & 1" })
			for (const char* spec : { "always (CALL)", "always (o2[t]:sbf = 1 && CALL)",
				"always (CALL && o2[t]:sbf = 1)", "always ([t < 1] || CALL)",
				"always ([t < 1] || (o2[t]:sbf = 1 && CALL))" })
		{
			const std::string definition = rule;
			std::string text = spec;
			const bool back = text.find("[t < 1]") != std::string::npos;
			text.replace(text.find("CALL"), 4, definition.substr(0, definition.find('('))
				+ (back ? "(o1[t-1]:sbf)" : "(o1[t]:sbf)")
				+ (definition.find('&') != std::string::npos ? " = 1" : ""));
			CAPTURE( rule );
			CAPTURE( text );
			tau_api::reset_definitions();
			auto stated = tau_api::sat(definition + ". " + text + ".");
			INFO( "stated in the text: " << printed(stated.report()) );
			REQUIRE( stated.has_value() );
			CHECK( stated.value() );
			REQUIRE( tau_api::get_definition(rule).has_value() );
			auto kept = tau_api::sat(text);
			INFO( "registered: " << printed(kept.report()) );
			CHECK( kept.has_value() );
			if (kept.has_value()) CHECK( kept.value() );
			auto i = tau_api::get_interpreter(text + ".");
			INFO( "run: " << printed(i.report()) );
			CHECK( i.has_value() );
		}
		const std::string rule = "rd_one(x:sbf) := x = 1", bare = "always (rd_one(o1[t]))";
		tau_api::reset_definitions();
		auto stated = tau_api::sat(rule + ". " + bare + ".");
		INFO( "stated in the text: " << printed(stated.report()) );
		CHECK( !stated.has_value() );
		CHECK( report_has_code(stated.report(), code::type_error) );
		REQUIRE( tau_api::get_definition(rule).has_value() );
		auto kept = tau_api::sat(bare);
		INFO( "registered: " << printed(kept.report()) );
		CHECK( !kept.has_value() );
		CHECK( report_has_code(kept.report(), code::type_error) );
		// the type can stand at another place of the text
		CHECK( tau_api::sat("always (rd_one(o1[t]) && o1[t]:sbf = 1)").has_value() );
		tau_api::reset_definitions();
	}

	TEST_CASE("a definition is given back and applied simplified") {
		tau_api::reset_definitions();
		auto same = tau_api::get_predicate_def("rd_same(x:sbf) := x = x");
		INFO( printed(same.report()) );
		REQUIRE( same.has_value() );
		CHECK( tau::get(same.value())[1].equals_T() );
		REQUIRE( tau_api::get_definition("rd_part(x:sbf) := x = 0 && (T || F)")
			.has_value() );
		auto call = tau_api::get_formula("rd_part(z:sbf)");
		REQUIRE( call.has_value() );
		auto applied = tau_api::apply_all_defs(call.value());
		INFO( printed(applied.report()) );
		REQUIRE( applied.has_value() );
		CHECK( tau::get(applied.value()).to_str() == "z = 0" );
		tau_api::reset_definitions();
	}

	// Both sides of the equality have one type. The y in the predicate
	// is the y of the main formula, also when the call goes through an alias.
	TEST_CASE("supplied predicates share the type of a free variable with the caller") {
		tau_api::reset_definitions();
		subtree_set<node_t> defs;
		for (const char* text : { "rd_p(x) := x = y", "rd_q(x) := rd_p(x)" }) {
			auto d = tau::get(text, get_options<node_t>(tau::rec_relation, true));
			REQUIRE( d.has_value() );
			REQUIRE( d.value() );
			defs.insert(d.value());
		}
		auto call = tau_api::get_formula("rd_q(z:sbf)");
		auto expected = tau_api::get_formula("z:sbf = y:sbf");
		REQUIRE( call.has_value() );
		REQUIRE( expected.has_value() );
		auto expanded = tau_api::apply_defs(defs, call.value());
		INFO( printed(expanded.report()) );
		REQUIRE( expanded.has_value() );
		const auto match = matches_tree_mod_and_or(expanded.value(), expected.value());
		INFO( match );
		CHECK( match );

		auto clash = tau_api::get_formula("rd_q(z:sbf) && y:tau = 0");
		REQUIRE( clash.has_value() );
		auto refused = tau_api::apply_defs(defs, clash.value());
		CHECK( !refused.has_value() );
		REQUIRE( no_open_scope(refused.report()) );
		CHECK( report_has_code(refused.report(), code::type_error) );
	}

	// The bare zero takes the parameter's type, so this is 0:tau = 0:tau.
	TEST_CASE("a declared tau parameter accepts a bare zero") {
		auto a = tau_api::apply_def("rd_zero(x:tau) := x = 0", "rd_zero(0)");
		INFO( printed(a.report()) );
		REQUIRE( a.has_value() );
		CHECK( a.value() == "T" );
	}
}
