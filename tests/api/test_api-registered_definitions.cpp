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
	// as the REPL expands it, never left as it was called.
	TEST_CASE("a call with a typed argument is expanded by apply_all_defs") {
		register_definitions();
		for (const char* type : { "tau", "sbf" }) {
			CAPTURE( type );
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
		register_definitions();
		for (const char* type : { "tau", "sbf" }) {
			CAPTURE( type );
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

	// A recursive definition expands a level a round, each level's call
	// typed against the head again: no count of the definitions bounds
	// the rounds, and f[10](z:sbf) is expanded to z = 0, as the REPL
	// expands it, never refused.
	TEST_CASE("a recursive definition is expanded at every level") {
		tau_api::reset_definitions();
		REQUIRE( tau_api::get_definition("rd_rec[0](x) := x = 0")
			.has_value() );
		REQUIRE( tau_api::get_definition("rd_rec[n](x) := rd_rec[n-1](x)")
			.has_value() );
		for (const char* type : { "sbf", "tau" }) {
			CAPTURE( type );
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
		const std::string defs = "rd_one(x:bv[8]) := x = 1. ";
		const std::string ltl =
			"G (i1[t]:bv[8] = 1 -> F rd_undefined(o1[t]:bv[8]))";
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
			+ "rd_one(y:bv[8]) || rd_undefined(y:bv[8])."));
		refused(tau_api::realizable(spec));
		refused(tau_api::unrealizable(spec));
		refused(tau_api::get_interpreter(spec));
		// the call in the body of a definition the spec calls
		refused(tau_api::realizable("rd_via(x:bv[8]) := rd_undefined(x). "
			"G (i1[t]:bv[8] = 1 -> F rd_via(o1[t]:bv[8]))."));
		preference_order po;
		po.entries.push_back({ "o1", "{ 1 }:bv[8]" });
		refused(tau_api::apply_preferences(spec, po));
		auto i = tau_api::get_interpreter("always o1[t]:bv[8] = 0.");
		INFO( printed(i.report()) );
		REQUIRE( i.has_value() );
		for (const std::string& revision : {
			std::string("always rd_undefined(o1[t]:bv[8])"), ltl })
		{
			CAPTURE( revision );
			refused(tau_api::can_extend(i.value(), revision));
			refused(tau_api::update(i.value(), revision));
		}
		// a call of a definition still decides
		auto defined = tau_api::sat(defs + "always rd_one(o1[t]:bv[8]).");
		INFO( printed(defined.report()) );
		REQUIRE( defined.has_value() );
		CHECK( defined.value() );
	}
}
