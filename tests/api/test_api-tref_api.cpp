// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include <sstream>

#include <algorithm>

#include "test_init.h"
#include "test_tau_helpers.h"

using tau_api = api<node_t>;

#include "test_api-fixture.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "testing"

namespace {
// @p rep printed whole for a failed check. A DBG build asserts on a report
// with an open scope, and an abort inside doctest's report of a failed
// check hangs the process, so such a report is named, not printed.
std::string report_text(const report& rep) {
	report probe = rep;
	probe.info("probe");
	if (probe.nodes().back().parent >= 0)
		return "(a report with an open scope)";
	std::ostringstream os;
	rep.print(os);
	return os.str();
}
} // namespace

TEST_SUITE("Tau API - settings") {

	TEST_CASE("set_charvar") {
		tau_api::set_charvar(false);
		auto r = tau_api::get_term("xyz");
		CHECK(r.has_value());
		tref xyz = r.value();
		CHECK(xyz); // term must be variable, because charvar is false
		CHECK(tau::get(xyz)[0].is(tau::variable));

		tau_api::set_charvar(true);
		r = tau_api::get_term("xyz");
		CHECK(r.has_value());
		xyz = r.value();
		CHECK(xyz); // term must be bf_and, because charvar is true
		CHECK(tau::get(xyz)[0].is(tau::bf_and));
	}

	// the printer breaks lines inside a temporal or quantified formula
	TEST_CASE("set_indenting") {
		const bool saved = pretty_printer_indenting;
		auto r = tau_api::get_formula(
			"always (o1[t]:sbf = 0 && o2[t]:sbf = 0)");
		REQUIRE(r.has_value());
		tref fm = r.value();
		tau_api::set_indenting(true);
		const std::string on = tau_api::to_str(fm);
		tau_api::set_indenting(false);
		const std::string off = tau_api::to_str(fm);
		tau_api::set_indenting(saved);
		CHECK(on.find('\n') != std::string::npos);
		CHECK(off.find('\n') == std::string::npos);
		// the same text, laid out differently
		auto squeezed = [](std::string s) {
			std::erase_if(s, [](char c) {
				return c == ' ' || c == '\t' || c == '\n'; });
			return s;
		};
		CHECK(squeezed(on) == squeezed(off));
	}

	// highlighting colors the text when the terminal colors are on
	TEST_CASE("set_highlighting") {
		const bool saved_colors = idni::TC.enabled;
		const bool saved = pretty_printer_highlighting;
		auto r = tau_api::get_formula("x = 0 && z = 0 || y = 1");
		REQUIRE(r.has_value());
		tref fm = r.value();
		tau_api::set_colors(true);
		tau_api::set_highlighting(true);
		const std::string on = tau_api::to_str(fm);
		tau_api::set_highlighting(false);
		const std::string off = tau_api::to_str(fm);
		tau_api::set_colors(saved_colors);
		tau_api::set_highlighting(saved);
		CHECK(on.find("\x1b[") != std::string::npos);
		CHECK(off == "x = 0 && z = 0 || y = 1");
	}

	TEST_CASE("set_severity") {
		auto original_severity = logging::level();
		tau_api::set_severity(boost::log::trivial::trace);
		CHECK(logging::level() == boost::log::trivial::trace);
		tau_api::set_severity(boost::log::trivial::debug);
		CHECK(logging::level() == boost::log::trivial::debug);
		tau_api::set_severity(boost::log::trivial::info);
		CHECK(logging::level() == boost::log::trivial::info);
		tau_api::set_severity(boost::log::trivial::error);
		CHECK(logging::level() == boost::log::trivial::error);
		tau_api::set_severity(original_severity);
		CHECK(logging::level() == original_severity);
	}
}

TEST_SUITE("Tau API - tref - parsing") {

	TEST_CASE_FIXTURE(api_fixture, "get_term") {
		for (const auto& term : terms) {
			DBG(TAU_LOG_TRACE << "get_term: " << term;)
			CHECK(tau_api::get_term(term).has_value());
		}
	}

	TEST_CASE_FIXTURE(api_fixture, "get_formula") {
		for (const auto& formula : formulas) {
			DBG(TAU_LOG_TRACE << "get_formula: " << formula;)
			CHECK(tau_api::get_formula(formula).has_value());
		}
	}

	TEST_CASE_FIXTURE(api_fixture, "get_function_def") {
		for (const auto& function_def : function_defs) {
			DBG(TAU_LOG_TRACE << "get_function_def: " << function_def;)
			CHECK(tau_api::get_function_def(function_def).has_value());
		}
	}

	TEST_CASE_FIXTURE(api_fixture, "get_predicate_def") {
		for (const auto& predicate_def : predicate_defs) {
			DBG(TAU_LOG_TRACE << "get_predicate_def: " << predicate_def;)
			CHECK(tau_api::get_predicate_def(predicate_def).has_value());
		}
	}

	TEST_CASE_FIXTURE(api_fixture, "get_stream_def") {
		for (const auto& stream_def : stream_defs) {
			DBG(TAU_LOG_TRACE << "get_stream_def: " << stream_def;)
			CHECK(tau_api::get_stream_def(stream_def).has_value());
		}
	}

	TEST_CASE_FIXTURE(api_fixture, "get_spec") {
		for (const auto& spec : specs) {
			DBG(TAU_LOG_TRACE << "get_spec: " << spec;)
			CHECK(tau_api::get_spec(spec).has_value());
		}
	}

	TEST_CASE_FIXTURE(api_fixture, "get_definition") {
		for (const auto& definition : predicate_defs) {
			DBG(TAU_LOG_TRACE << "get_definition - predicate_def: " << definition;)
			CHECK(tau_api::get_definition(definition).has_value());
		}
		for (const auto& function_def : function_defs) {
			DBG(TAU_LOG_TRACE << "get_definition - function_def: " << function_def;)
			CHECK(tau_api::get_definition(function_def).has_value());
		}
	}

	TEST_CASE_FIXTURE(api_fixture, "get_definition with malformed input returns an error") {
		// Regression test for AP-N2: get_definition() used to dereference
		// the parse result unconditionally, crashing (DBG assert / null
		// deref in release) instead of returning nullptr on a malformed
		// definition string.
		CHECK(!tau_api::get_definition("this is not a definition").has_value());
	}

	TEST_CASE_FIXTURE(api_fixture, "a failed parse reports code::parse_error") {
		auto bad = tau_api::get_formula("&& x =");
		REQUIRE(!bad.has_value());
		CHECK(bad.has_error());
		CHECK(report_has_code(bad.report(), code::parse_error));
		// a successful parse carries a value and a clean report
		auto good = tau_api::get_formula("x = 0");
		REQUIRE(good.has_value());
		CHECK(!good.has_error());
	}

	TEST_CASE_FIXTURE(api_fixture, "add_definition reports invalid arguments") {
		tref head = tau_api::get_term("x").value_or(nullptr);
		REQUIRE(head != nullptr);
		auto r = tau_api::add_definition(nullptr, head);
		CHECK(!r.has_value());
		CHECK(report_has_code(r.report(), code::invalid_argument));
	}

	TEST_CASE_FIXTURE(api_fixture, "get_spec_or_term") {
		for (const auto& spec : specs) {
			DBG(TAU_LOG_TRACE << "get_spec_or_term - spec: " << spec;)
			auto r = tau_api::get_spec_or_term(spec);
			CHECK(r.has_value());
			tref s = r.value();
			CHECK(s);
			CHECK(tau::get(s).is(tau::spec));
		}
		for (const auto& term : terms) {
			DBG(TAU_LOG_TRACE << "get_spec_or_term - term: " << term;)
			auto r = tau_api::get_spec_or_term(term);
			CHECK(r.has_value());
			tref t = r.value();
			CHECK(t);
			CHECK(tau::get(t).is(tau::bf));
		}
	}

	// The report of a specification that parses is the caller's: here the
	// warning about a past conjunct beside a future operator, read at step
	// 0 only (a bare o31[t] = 0 there is refused: no implicit always).
	TEST_CASE_FIXTURE(api_fixture, "get_spec_or_term keeps the warnings of "
		"the spec")
	{
		auto r = tau_api::get_spec_or_term(
			"((o31[t] = 0) S (o33[t] = 0)) && F o32[t] = 1.");
		REQUIRE(r.has_value());
		const auto& rep = r.report();
		CHECK(std::ranges::any_of(rep.nodes(), [&](const auto& n) {
			return idni::diagnostics::is_warning(n.tag)
				&& rep.str(n.key).find("no future temporal operator")
					!= std::string::npos;
		}));
	}

	TEST_CASE_FIXTURE(api_fixture, "get_formula_or_term") {
		for (const auto& formula : formulas) {
			DBG(TAU_LOG_TRACE << "get_formula_or_term - formula: " << formula;)
			auto r = tau_api::get_formula_or_term(formula);
			CHECK(r.has_value());
			tref f = r.value();
			CHECK(f);
			DBG(using node = node_t;)
			DBG(TAU_LOG_TRACE << "get_formula_or_term - formula: " << TAU_LOG_FM_DUMP(f);)
			CHECK(tau::get(f).is(tau::wff));
		}
		for (const auto& term : terms) {
			DBG(TAU_LOG_TRACE << "get_formula_or_term - term: " << term;)
			auto r = tau_api::get_formula_or_term(term);
			CHECK(r.has_value());
			tref t = r.value();
			CHECK(t);
			CHECK(tau::get(t).is(tau::bf));
		}
	}
}

TEST_SUITE("Tau API - tref - querying") {

	// A null tref answers false, as a null htref does.
	TEST_CASE_FIXTURE(api_fixture, "the predicates answer false on a null tref") {
		CHECK(!tau_api::is_term(static_cast<tref>(nullptr)));
		CHECK(!tau_api::is_formula(static_cast<tref>(nullptr)));
		CHECK(!tau_api::contains(static_cast<tref>(nullptr), tau::bf));
		CHECK(!tau_api::contains(htref{}, tau::bf));
	}

	TEST_CASE_FIXTURE(api_fixture, "contains") {
		DBG(using node = node_t;)
		auto tr = tau_api::get_term("x + 0", false);
		CHECK(tr.has_value());
		tref t = tr.value();
		DBG(TAU_LOG_TRACE << "contains on term: " << TAU_LOG_FM_DUMP(t);)
		CHECK(tau_api::contains(t, tau::bf));
		CHECK(tau_api::contains(t, tau::bf_add));
		CHECK(tau_api::contains(t, tau::variable));
		CHECK(tau_api::contains(t, tau::bf_f));
		CHECK(!tau_api::contains(t, tau::bf_t));
		CHECK(!tau_api::contains(t, tau::wff));
		CHECK(!tau_api::contains(t, tau::wff_f));
		CHECK(!tau_api::contains(t, tau::wff_t));

		auto fr = tau_api::get_formula("x = 0 && y ^ 1 = 1", false);
		CHECK(fr.has_value());
		tref f = fr.value();
		DBG(TAU_LOG_TRACE << "contains on formula: " << TAU_LOG_FM_DUMP(f);)
		CHECK(tau_api::contains(f, tau::wff));
		CHECK(tau_api::contains(f, tau::wff_and));
		CHECK(tau_api::contains(f, tau::bf_eq));
		CHECK(tau_api::contains(f, tau::bf_xor));
		CHECK(tau_api::contains(f, tau::variable));
		CHECK(tau_api::contains(f, tau::bf));
		CHECK(tau_api::contains(f, tau::bf_f));
		CHECK(tau_api::contains(f, tau::bf_t));
		CHECK(!tau_api::contains(f, tau::wff_t));
		CHECK(!tau_api::contains(f, tau::wff_f));
		CHECK(!tau_api::contains(f, tau::spec));
	}

	TEST_CASE_FIXTURE(api_fixture, "is_term") {
		for (const auto& term : terms) {
			DBG(TAU_LOG_TRACE << "is_term: " << term;)
			auto r = tau_api::get_formula_or_term(term);
			CHECK(r.has_value());
			tref t = r.value();
			CHECK(tau_api::is_term(t));
			CHECK(!tau_api::is_formula(t));
		}
	}

	TEST_CASE_FIXTURE(api_fixture, "is_formula") {
		for (const auto& formula : formulas) {
			DBG(TAU_LOG_TRACE << "is_formula: " << formula;)
			auto r = tau_api::get_formula_or_term(formula);
			CHECK(r.has_value());
			tref f = r.value();
			CHECK(tau_api::is_formula(f));
			CHECK(!tau_api::is_term(f));
		}
	}

}

TEST_SUITE("Tau API - tref - using definitions") {
	// Definitions are registered into a process-wide, persistent registry
	// (definitions<node>::instance()) as soon as they are parsed, so each
	// test below uses symbol names not used anywhere else in this file to
	// avoid clashing with definitions registered by other test cases.
	TEST_CASE_FIXTURE(api_fixture, "apply_def") {
		auto def_r = tau_api::get_function_def("apply_def_f(x) := x + 1");
		REQUIRE(def_r.has_value());
		tref def = def_r.value();
		auto expr_r = tau_api::get_term("apply_def_f(t)", false);
		REQUIRE(expr_r.has_value());
		tref expr = expr_r.value();
		// before applying the definition, the call to `apply_def_f` is
		// still an unresolved reference
		CHECK(tau_api::contains(expr, tau::ref));
		auto applied_r = tau_api::apply_def(def, expr);
		REQUIRE(applied_r.has_value());
		tref applied = applied_r.value();
		CHECK(!tau_api::contains(applied, tau::ref));
	}
	TEST_CASE_FIXTURE(api_fixture, "apply_defs") {
		auto f_r = tau_api::get_function_def("apply_defs_f(x) := x + 1");
		auto g_r = tau_api::get_function_def("apply_defs_g(x) := x'");
		REQUIRE(f_r.has_value());
		REQUIRE(g_r.has_value());
		tref f = f_r.value(), g = g_r.value();
		auto expr_r = tau_api::get_term(
			"apply_defs_f(t) + apply_defs_g(t)", false);
		REQUIRE(expr_r.has_value());
		tref expr = expr_r.value();
		CHECK(tau_api::contains(expr, tau::ref));
		auto applied_r = tau_api::apply_defs(
			subtree_set<node_t>{ f, g }, expr);
		REQUIRE(applied_r.has_value());
		tref applied = applied_r.value();
		CHECK(!tau_api::contains(applied, tau::ref));
	}
	// A definition parsed by the api is typed against the definitions
	// already registered, as the REPL types it, and checked against them
	// before it is stored: a call whose argument type disagrees with its
	// callee's parameter refuses the definition, and a refused definition
	// leaves the registry as it was. Accepted, the pair below made
	// normalize_formula("typed_against_registered_a(y:sbf) = 0")
	// enumerate the fixed point of typed_against_registered_a without end.
	// Each case starts and ends with an empty registry, so what it
	// registers reaches no other case.
	struct registry_guard {
		registry_guard() { tau_api::reset_definitions(); }
		~registry_guard() { tau_api::reset_definitions(); }
	};
	// The registered rules, as head and body trees.
	std::vector<std::pair<tref, tref>> registered_rules() {
		std::vector<std::pair<tref, tref>> v;
		for (const auto& [h, b] :
			definitions<node_t>::instance().get_sym_defs())
				v.emplace_back(h->get(), b->get());
		return v;
	}
	template <typename T>
	std::string report_text(const result<T>& r) {
		std::stringstream ss;
		r.report().print(ss);
		return ss.str();
	}
	bool has_text(const std::string& s, const std::string& part) {
		return s.find(part) != std::string::npos;
	}
	TEST_CASE_FIXTURE(api_fixture, "a definition is typed against the "
		"registered ones")
	{
		registry_guard guard;
		REQUIRE(tau_api::get_definition(
			"typed_against_registered_a[0](x:sbf):sbf := 0").has_value());
		REQUIRE(tau_api::get_definition(
			"typed_against_registered_b[0](x:tau):tau := 0").has_value());
		// a call that agrees with its callee is accepted
		REQUIRE(tau_api::get_definition("typed_against_registered_c[n]"
			"(x:tau):tau := typed_against_registered_b[n-1](x)'")
			.has_value());
		const auto before = registered_rules();
		REQUIRE(before.size() == 3);
		auto a = tau_api::get_definition("typed_against_registered_a[n]"
			"(x:sbf):sbf := typed_against_registered_b[n-1](x)");
		CHECK(!a.has_value());
		CHECK(report_has_code(a.report(), code::type_error));
		CHECK(has_text(report_text(a), "expected :tau, found :sbf"));
		CHECK(registered_rules() == before);
		auto b = tau_api::get_definition("typed_against_registered_b[n]"
			"(x:tau):tau := typed_against_registered_a[n-1](x)");
		CHECK(!b.has_value());
		CHECK(report_has_code(b.report(), code::type_error));
		CHECK(has_text(report_text(b), "expected :sbf, found :tau"));
		CHECK(registered_rules() == before);
		// the same for a function definition calling one of another type
		REQUIRE(tau_api::get_function_def(
			"typed_against_registered_q(x:tau):tau := x'").has_value());
		const auto with_q = registered_rules();
		auto p = tau_api::get_function_def("typed_against_registered_p"
			"(x:sbf):sbf := typed_against_registered_q(x)");
		CHECK(!p.has_value());
		CHECK(report_has_code(p.report(), code::type_error));
		CHECK(has_text(report_text(p), "expected :tau, found :sbf"));
		CHECK(registered_rules() == with_q);
	}
	// The constant is the same tree under each definition, and a value that was
	// calculated under the one before must not come back.
	TEST_CASE_FIXTURE(api_fixture, "a constant means the definition that is "
		"registered now")
	{
		registry_guard guard;
		auto define = [](const char* def) {
			REQUIRE(tau_api::get_predicate_def(def).has_value());
		};
		auto is_0 = [] {
			auto term = tau_api::get_term(
				"{ always called_in_a_constant(0:sbf) }:tau");
			REQUIRE(term.has_value());
			auto n = tau_api::normalize_term(term.value());
			REQUIRE(n.has_value());
			return tau::get(n.value()).equals_0();
		};
		define("called_in_a_constant(x:sbf) := x = 1");
		CHECK(is_0());
		define("called_in_a_constant(x:sbf) := x = 0");
		CHECK(!is_0());
		// behind a definition that stays
		define("calls_another(x:sbf) := x = 1");
		define("called_in_a_constant(x:sbf) := calls_another(x)");
		CHECK(is_0());
		define("calls_another(x:sbf) := x = 0");
		CHECK(!is_0());
	}
	// A definition read raw (simplified = false) is kept raw, but checked
	// like a typed one before it is registered.
	TEST_CASE_FIXTURE(api_fixture, "a raw definition is checked against "
		"the registered ones before it is registered")
	{
		registry_guard guard;
		REQUIRE(tau_api::get_definition(
			"raw_against_registered_a[0](x:sbf):sbf := 0").has_value());
		REQUIRE(tau_api::get_definition(
			"raw_against_registered_b[0](x:tau):tau := 0").has_value());
		const auto before = registered_rules();
		auto a = tau_api::get_definition("raw_against_registered_a[n]"
			"(x:sbf):sbf := raw_against_registered_b[n-1](x)", false);
		CHECK(!a.has_value());
		CHECK(report_has_code(a.report(), code::type_error));
		CHECK(has_text(report_text(a), "expected :tau, found :sbf"));
		CHECK(registered_rules() == before);
		auto b = tau_api::get_definition("raw_against_registered_b[n]"
			"(x:tau):tau := raw_against_registered_a[n-1](x)", false);
		CHECK(!b.has_value());
		CHECK(report_has_code(b.report(), code::type_error));
		CHECK(registered_rules() == before);
		// add_definition checks what it is given the same way
		auto raw = tau::get("raw_against_registered_b[n](x:tau):tau := "
			"raw_against_registered_a[n-1](x)",
			get_options<node_t>(tau::rec_relation, false));
		REQUIRE(raw.has_value());
		REQUIRE(raw.value());
		auto added = tau_api::add_definition(tau::get(raw.value()).first(),
			tau::get(raw.value()).second());
		CHECK(!added.has_value());
		CHECK(report_has_code(added.report(), code::type_error));
		CHECK(registered_rules() == before);
		// a raw definition that agrees is registered, and stays raw
		auto c = tau_api::get_definition("raw_against_registered_c[n]"
			"(x:tau):tau := raw_against_registered_b[n-1](x)'", false);
		REQUIRE(c.has_value());
		CHECK(registered_rules().size() == before.size() + 1);
		CHECK(registered_rules().back().first
			== tau::get(c.value()).first());
	}
	// The typed parse alone types a call by its callee's exact offset
	// arity and records no predicate: an offset-free (fixed-point) call to
	// an indexed family and a call to a predicate are checked against
	// their callee before the definition is registered.
	TEST_CASE_FIXTURE(api_fixture, "a fixed-point or predicate call is "
		"checked against the registered definitions")
	{
		registry_guard guard;
		REQUIRE(tau_api::get_definition(
			"call_against_registered_b[0](x:tau):tau := 0").has_value());
		REQUIRE(tau_api::get_predicate_def(
			"call_against_registered_p(x:sbf) := x = 0").has_value());
		const auto before = registered_rules();
		auto a = tau_api::get_definition("call_against_registered_a"
			"(x:sbf):sbf := call_against_registered_b(x)");
		CHECK(!a.has_value());
		CHECK(report_has_code(a.report(), code::type_error));
		CHECK(has_text(report_text(a), "disagrees with the argument "
			"types of its definition"));
		CHECK(registered_rules() == before);
		auto r = tau_api::get_predicate_def("call_against_registered_r"
			"(x:tau) := call_against_registered_p(x)");
		CHECK(!r.has_value());
		CHECK(report_has_code(r.report(), code::type_error));
		CHECK(has_text(report_text(r), "disagrees with the argument "
			"types of its definition"));
		CHECK(registered_rules() == before);
		// the calls that agree are accepted
		CHECK(tau_api::get_definition("call_against_registered_c"
			"(x:tau):tau := call_against_registered_b(x)").has_value());
		CHECK(tau_api::get_predicate_def("call_against_registered_s"
			"(x:sbf) := call_against_registered_p(x)").has_value());
		CHECK(registered_rules().size() == before.size() + 2);
		// a case whose types disagree with the registered cases of its
		// family, which the typed parse does not check for a predicate
		REQUIRE(tau_api::get_predicate_def(
			"call_against_registered_q[0](x:sbf) := x = 0").has_value());
		const auto with_q = registered_rules();
		auto q = tau_api::get_predicate_def(
			"call_against_registered_q[n](x:tau) := x = 1");
		CHECK(!q.has_value());
		CHECK(report_has_code(q.report(), code::type_error));
		CHECK(has_text(report_text(q), "the cases of a recurrence "
			"disagree on their argument types"));
		CHECK(registered_rules() == with_q);
	}
	// apply_def applies the definition it is given, which shadows a
	// registered one of the same name: the registered signature does not
	// type the given definition or the expression.
	TEST_CASE_FIXTURE(api_fixture, "apply_def's own definition shadows a "
		"registered one")
	{
		registry_guard guard;
		auto control = tau_api::apply_def(
			"shadowed_by_local_g(x:sbf):sbf := x'",
			"shadowed_by_local_g(y:sbf) = 0");
		REQUIRE(control.has_value());
		CHECK(control.value() == "y' = 0");
		REQUIRE(tau_api::get_function_def(
			"shadowed_by_local_f(x:tau):tau := x").has_value());
		const auto before = registered_rules();
		auto a = tau_api::apply_def("shadowed_by_local_f(x:sbf):sbf := x'",
			"shadowed_by_local_f(y:sbf) = 0");
		CHECK(a.has_value());
		if (a.has_value()) CHECK(a.value() == "y' = 0");
		else MESSAGE(report_text(a));
		auto as = tau_api::apply_defs(std::set<std::string>{
			"shadowed_by_local_f(x:sbf):sbf := x'" },
			"shadowed_by_local_f(y:sbf) = 0");
		CHECK(as.has_value());
		if (as.has_value()) CHECK(as.value() == "y' = 0");
		CHECK(registered_rules() == before);
	}
	TEST_CASE_FIXTURE(api_fixture, "apply_all_defs") {
		// apply_all_defs relies on rec_relations declared within the
		// expression itself (as opposed to apply_def/apply_defs, which
		// take the definitions explicitly), so a full spec is needed
		// here. It must be built via get_spec() specifically: get_spec()
		// returns a properly-typed `tau::spec` node, which is the shape
		// apply_all_defs' internals require to find the embedded
		// definitions -- a spec parsed via the generic tau::get() stays
		// wrapped in a `tau::start` node and is treated as an opaque,
		// definition-free expression instead. tau_spec parses one
		// spec_part per line, so the definition and the main clause must
		// be newline-separated (unlike the REPL's ". "-separated
		// multi-command syntax).
		auto spec_r = tau_api::get_spec(
			"apply_all_defs_f(x) := x'.\napply_all_defs_f(z) = 0.");
		REQUIRE(spec_r.has_value());
		tref spec = spec_r.value();
		CHECK(tau_api::contains(spec, tau::ref));
		auto applied_r = tau_api::apply_all_defs(spec);
		REQUIRE(applied_r.has_value());
		tref applied = applied_r.value();
		CHECK(tau_api::to_str(applied) == "z' = 0");
		CHECK(!tau_api::contains(applied, tau::ref));
	}
	// AP1-4: apply_all_defs used to route through apply_defs({}), which
	// never consulted the global definitions store -- a ref whose
	// definition was registered via get_definition() survived unexpanded
	// into every downstream pipeline (dnf/cnf/nnf/solve/lgrs).
	TEST_CASE_FIXTURE(api_fixture,
			"apply_all_defs expands globally registered defs") {
		REQUIRE(tau_api::get_definition(
			"apply_all_defs_glob(x) := x'").has_value());
		auto expr_r = tau_api::get_formula(
			"apply_all_defs_glob(z) = 0");
		REQUIRE(expr_r.has_value());
		tref expr = expr_r.value();
		CHECK(tau_api::contains(expr, tau::ref));
		auto applied_r = tau_api::apply_all_defs(expr);
		REQUIRE(applied_r.has_value());
		tref applied = applied_r.value();
		CHECK(!tau_api::contains(applied, tau::ref));
		CHECK(tau_api::to_str(applied) == "z' = 0");
	}

	// A registered definition replaces its call as a whole: the result is
	// the tree the API parses from the expected text. The REPL gives the
	// same values: after `whole_f(x) := x'.`, `normalize whole_f(0)` gives
	// 1, `normalize whole_f(0) & 1` 1 and `normalize whole_f(z)` z'; after
	// `whole_ft(x:sbf) := x'.`, `normalize whole_ft(z:sbf)` gives z' and
	// `normalize whole_ft(0:sbf)` 1; after `whole_p(x) := x = 0.`,
	// `normalize whole_p(z)` gives z = 0 and `normalize whole_p(0)` T;
	// after `whole_pt(x:sbf) := x = 0.`, `normalize whole_pt(z:sbf)` gives
	// z = 0.
	auto is_term = [](const result<tref>& got, const std::string& text) {
		REQUIRE(got.has_value());
		auto expected = tau_api::get_term(text);
		REQUIRE(expected.has_value());
		const match_result m = matches_tree_mod_and_or(got.value(),
			expected.value());
		INFO(m);
		CHECK(m);
	};
	auto is_formula = [](const result<tref>& got, const std::string& text) {
		REQUIRE(got.has_value());
		auto expected = tau_api::get_formula(text);
		REQUIRE(expected.has_value());
		const match_result m = matches_tree_mod_and_or(got.value(),
			expected.value());
		INFO(m);
		CHECK(m);
	};
	auto term = [](const std::string& text) {
		auto t = tau_api::get_term(text);
		REQUIRE(t.has_value());
		return t.value();
	};
	auto formula = [](const std::string& text) {
		auto f = tau_api::get_formula(text);
		REQUIRE(f.has_value());
		return f.value();
	};

	TEST_CASE_FIXTURE(api_fixture, "a registered function call is replaced "
			"as a whole") {
		auto def = tau_api::get_definition("whole_f(x) := x'");
		REQUIRE(def.has_value());
		is_term(tau_api::apply_all_defs(term("whole_f(0)")), "1");
		is_term(tau_api::apply_def(def.value(), term("whole_f(0)")), "1");
		is_term(tau_api::apply_all_defs(term("whole_f(0) & 1")), "1");
		is_term(tau_api::apply_all_defs(term("whole_f(z)")), "z'");
		is_formula(tau_api::apply_all_defs(formula("whole_f(z) = 0")),
			"z' = 0");
		REQUIRE(tau_api::get_function_def("whole_g(x) := x'").has_value());
		is_term(tau_api::apply_all_defs(term("whole_g(z)")), "z'");
	}

	TEST_CASE_FIXTURE(api_fixture, "a registered typed function call is "
			"replaced as a whole") {
		auto def = tau_api::get_definition("whole_ft(x:sbf) := x'");
		REQUIRE(def.has_value());
		is_term(tau_api::apply_all_defs(term("whole_ft(z:sbf)")), "z:sbf'");
		is_term(tau_api::apply_def(def.value(), term("whole_ft(z:sbf)")),
			"z:sbf'");
		is_term(tau_api::apply_all_defs(term("whole_ft(0:sbf)")), "1:sbf");
		REQUIRE(tau_api::get_definition("whole_fh(x):sbf := x'")
			.has_value());
		is_term(tau_api::apply_all_defs(term("whole_fh(z:sbf)")), "z:sbf'");
	}

	TEST_CASE_FIXTURE(api_fixture, "a registered predicate call is replaced "
			"as a whole") {
		auto def = tau_api::get_definition("whole_p(x) := x = 0");
		REQUIRE(def.has_value());
		is_formula(tau_api::apply_all_defs(formula("whole_p(z)")), "z = 0");
		is_formula(tau_api::apply_def(def.value(), formula("whole_p(z)")),
			"z = 0");
		is_formula(tau_api::apply_all_defs(formula("whole_p(0)")), "T");
		REQUIRE(tau_api::get_predicate_def("whole_q(x) := x = 0")
			.has_value());
		is_formula(tau_api::apply_all_defs(formula("whole_q(z)")), "z = 0");
	}

	TEST_CASE_FIXTURE(api_fixture, "a registered typed predicate call is "
			"replaced as a whole") {
		auto def = tau_api::get_definition("whole_pt(x:sbf) := x = 0");
		REQUIRE(def.has_value());
		is_formula(tau_api::apply_all_defs(formula("whole_pt(z:sbf)")),
			"z:sbf = 0");
		is_formula(tau_api::apply_def(def.value(),
			formula("whole_pt(z:sbf)")), "z:sbf = 0");
	}
}

TEST_SUITE("Tau API - tref - printing") {
	TEST_CASE_FIXTURE(api_fixture, "print") {
		auto fm_r = tau_api::get_formula("x = 0 && y = 1");
		REQUIRE(fm_r.has_value());
		tref fm = fm_r.value();
		std::ostringstream os;
		tau_api::print(os, fm);
		CHECK(!os.str().empty());
		CHECK(os.str() == tau_api::to_str(fm));
		// a null expression must not crash and must print nothing
		std::ostringstream null_os;
		tau_api::print(null_os, nullptr);
		CHECK(null_os.str().empty());
	}
	TEST_CASE_FIXTURE(api_fixture, "to_str") {
		auto fm_r = tau_api::get_formula("x = 0 && y = 1");
		REQUIRE(fm_r.has_value());
		tref fm = fm_r.value();
		CHECK(tau_api::to_str(fm) == "x = 0 && y = 1");
		CHECK(tau_api::to_str(nullptr) == "");
	}
}

TEST_SUITE("Tau API - tref - substitution") {
	TEST_CASE_FIXTURE(api_fixture, "substitute") {
		auto x_r = tau_api::get_term("x");
		auto y_r = tau_api::get_term("y");
		auto expr_r = tau_api::get_term("x + 1");
		REQUIRE(x_r.has_value());
		REQUIRE(y_r.has_value());
		REQUIRE(expr_r.has_value());
		tref x = x_r.value(), y = y_r.value(), expr = expr_r.value();
		auto sub_r = tau_api::substitute(expr, x, y);
		REQUIRE(sub_r.has_value());
		tref result = sub_r.value();
		CHECK(tau_api::to_str(result) == "y+1");
	}
	// A stream's direction is part of its node: a term parsed alone must
	// still match the stream inside a formula.
	TEST_CASE_FIXTURE(api_fixture, "substitute a stream inside a formula") {
		auto expr_r = tau_api::get_formula("o1[t] = 0");
		auto o1_r = tau_api::get_term("o1[t]");
		auto o2_r = tau_api::get_term("o2[t]");
		REQUIRE(expr_r.has_value());
		REQUIRE(o1_r.has_value());
		REQUIRE(o2_r.has_value());
		auto sub_r = tau_api::substitute(expr_r.value(), o1_r.value(),
			o2_r.value());
		REQUIRE(sub_r.has_value());
		CHECK(tau_api::to_str(sub_r.value()) == "o2[t] = 0");
		std::map<tref, tref> that_with{ { o1_r.value(), o2_r.value() } };
		auto map_r = tau_api::substitute(expr_r.value(), that_with);
		REQUIRE(map_r.has_value());
		CHECK(tau_api::to_str(map_r.value()) == "o2[t] = 0");
	}
	TEST_CASE_FIXTURE(api_fixture, "a pattern that does not occur is a warning") {
		auto expr_r = tau_api::get_term("x + 1");
		auto z_r = tau_api::get_term("z");
		auto y_r = tau_api::get_term("y");
		REQUIRE(expr_r.has_value());
		REQUIRE(z_r.has_value());
		REQUIRE(y_r.has_value());
		auto sub_r = tau_api::substitute(expr_r.value(), z_r.value(),
			y_r.value());
		REQUIRE(sub_r.has_value());
		CHECK(std::ranges::any_of(sub_r.report().nodes(),
			[](const auto& n) { return idni::diagnostics::is_warning(n.tag); }));
	}
	TEST_CASE_FIXTURE(api_fixture, "substitute map") {
		auto x_r = tau_api::get_term("x");
		auto y_r = tau_api::get_term("y");
		auto a_r = tau_api::get_term("a");
		auto b_r = tau_api::get_term("b");
		auto expr_r = tau_api::get_term("x + a");
		REQUIRE(x_r.has_value());
		REQUIRE(y_r.has_value());
		REQUIRE(a_r.has_value());
		REQUIRE(b_r.has_value());
		REQUIRE(expr_r.has_value());
		tref x = x_r.value(), y = y_r.value(), a = a_r.value(), b = b_r.value();
		tref expr = expr_r.value();
		std::map<tref, tref> that_with{ { x, y }, { a, b } };
		auto sub_r = tau_api::substitute(expr, that_with);
		REQUIRE(sub_r.has_value());
		tref result = sub_r.value();
		CHECK(tau_api::to_str(result) == "y+b");
	}
	// Issue #99: the map overload substitutes all pairs simultaneously in
	// one pass over the original expression, so a pair's replacement is
	// never re-matched by another pair. A swap is the observable witness:
	// applying the pairs one after another would collapse x and y into a
	// single variable instead of exchanging them.
	TEST_CASE_FIXTURE(api_fixture, "substitute map is simultaneous") {
		auto x_r = tau_api::get_term("x");
		auto y_r = tau_api::get_term("y");
		auto expr_r = tau_api::get_term("x + y");
		REQUIRE(x_r.has_value());
		REQUIRE(y_r.has_value());
		REQUIRE(expr_r.has_value());
		tref x = x_r.value(), y = y_r.value(), expr = expr_r.value();
		std::map<tref, tref> that_with{ { x, y }, { y, x } };
		auto sub_r = tau_api::substitute(expr, that_with);
		REQUIRE(sub_r.has_value());
		tref result = sub_r.value();
		CHECK(tau_api::to_str(result) == "y+x");
	}
	TEST_CASE_FIXTURE(api_fixture, "substitute map does not chain") {
		auto a_r = tau_api::get_term("a");
		auto b_r = tau_api::get_term("b");
		auto c_r = tau_api::get_term("c");
		auto expr_r = tau_api::get_term("a + c");
		REQUIRE(a_r.has_value());
		REQUIRE(b_r.has_value());
		REQUIRE(c_r.has_value());
		REQUIRE(expr_r.has_value());
		tref a = a_r.value(), b = b_r.value(), c = c_r.value(),
			expr = expr_r.value();
		// the b introduced by the first pair must not be rewritten to c
		std::map<tref, tref> that_with{ { a, b }, { b, c } };
		auto sub_r = tau_api::substitute(expr, that_with);
		REQUIRE(sub_r.has_value());
		tref result = sub_r.value();
		CHECK(tau_api::to_str(result) == "b+c");
	}

	// AP-6: substitute(tref, tref, tref) called is_term() on expr/that/with
	// unconditionally; is_term() dereferences its argument, so a null tref
	// asserted (debug) or was UB (release) instead of returning nullptr.
	TEST_CASE_FIXTURE(api_fixture, "substitute with a null argument is "
			"refused") {
		auto x_r = tau_api::get_term("x");
		REQUIRE(x_r.has_value());
		tref x = x_r.value();
		REQUIRE(x != nullptr);
		CHECK(!tau_api::substitute(nullptr, x, x).has_value());
		CHECK(!tau_api::substitute(x, nullptr, x).has_value());
		CHECK(!tau_api::substitute(x, x, nullptr).has_value());
	}

#ifdef TAU_PACK_HAS_BA_QLT
	// A qlt value is one rational: no substitution builds a Boolean
	// operation on points. The hooks folded the meet of two equal points
	// to the point (`{ 2 }:qlt`) before anything could refuse it.
	TEST_CASE_FIXTURE(api_fixture, "substitute map refuses a meet of points") {
		auto x_r = tau_api::get_term("x:sbf");
		auto y_r = tau_api::get_term("y:sbf");
		auto p_r = tau_api::get_term("{2}:qlt");
		auto expr_r = tau_api::get_term("x:sbf & y:sbf");
		REQUIRE(x_r.has_value());
		REQUIRE(y_r.has_value());
		REQUIRE(p_r.has_value());
		REQUIRE(expr_r.has_value());
		std::map<tref, tref> that_with{ { x_r.value(), p_r.value() },
			{ y_r.value(), p_r.value() } };
		auto sub_r = tau_api::substitute(expr_r.value(), that_with);
		CHECK(!sub_r.has_value());
		if (sub_r.has_value())
			MESSAGE("substituted: " << tau_api::to_str(sub_r.value()));
	}
	TEST_CASE_FIXTURE(api_fixture, "substitute refuses a meet with a point") {
		auto x_r = tau_api::get_term("x:sbf");
		auto p_r = tau_api::get_term("{2}:qlt");
		auto expr_r = tau_api::get_term("x:sbf & y:sbf");
		REQUIRE(x_r.has_value());
		REQUIRE(p_r.has_value());
		REQUIRE(expr_r.has_value());
		auto sub_r = tau_api::substitute(expr_r.value(), x_r.value(),
			p_r.value());
		CHECK(!sub_r.has_value());
		if (sub_r.has_value())
			MESSAGE("substituted: " << tau_api::to_str(sub_r.value()));
	}
	TEST_CASE_FIXTURE(api_fixture, "substitute of points keeps their equation") {
		auto x_r = tau_api::get_formula("x:qlt = y:qlt");
		auto xv = tau_api::get_term("x:qlt");
		auto p_r = tau_api::get_term("{2}:qlt");
		REQUIRE(x_r.has_value());
		REQUIRE(xv.has_value());
		REQUIRE(p_r.has_value());
		auto sub_r = tau_api::substitute(x_r.value(), xv.value(),
			p_r.value());
		REQUIRE(sub_r.has_value());
		const std::string s = tau_api::to_str(sub_r.value());
		CHECK(s.find("{ 2 }") != std::string::npos);
		CHECK(s.find('y') != std::string::npos);
		CHECK(s.find('x') == std::string::npos);
	}
	// The type of a point may come from outside the operator, here from
	// the other side of the equation: the result is typed as a whole
	// before it is folded, through every overload. Each returned the
	// formula with a meet of points in it.
	TEST_CASE_FIXTURE(api_fixture, "substitute refuses a meet that the other side makes a meet of points") {
		auto expr_r = tau_api::get_formula("x & y = z");
		auto z_r = tau_api::get_term("z");
		auto w_r = tau_api::get_term("w:qlt");
		REQUIRE(expr_r.has_value());
		REQUIRE(z_r.has_value());
		REQUIRE(w_r.has_value());
		tref expr = expr_r.value(), z = z_r.value(), w = w_r.value();
		auto one = tau_api::substitute(expr, z, w);
		CHECK(!one.has_value());
		if (one.has_value())
			MESSAGE("single: " << tau_api::to_str(one.value()));
		auto many = tau_api::substitute(expr,
			std::map<tref, tref>{ { z, w } });
		CHECK(!many.has_value());
		if (many.has_value())
			MESSAGE("map: " << tau_api::to_str(many.value()));
		auto handles = tau_api::substitute(tau::geth(expr), tau::geth(z),
			tau::geth(w));
		CHECK(!handles.has_value());
		auto text = tau_api::substitute("x & y = z", "z", "w:qlt");
		CHECK(!text.has_value());
		if (text.has_value()) MESSAGE("string: " << text.value());
		auto texts = tau_api::substitute("x & y = z",
			std::map<std::string, std::string>{ { "z", "w:qlt" } });
		CHECK(!texts.has_value());
		if (texts.has_value()) MESSAGE("string map: " << texts.value());
	}
	// The string overloads parsed their arguments with get_formula_or_term,
	// which simplifies: an untyped `x & x` was folded to `x` as a Boolean
	// meet before the substitution put a point for z, and the result
	// `x = w` was returned. They now parse the text as written, as the
	// REPL does, and the result is typed as a whole before it is folded.
	// (A quantified formula is not among the cases: its inference types
	// the free z, and an untyped pattern `z` does not match it, so nothing
	// is substituted; the REPL, which matches untyped patterns modulo
	// types, has the quantified cases.)
	TEST_CASE_FIXTURE(api_fixture, "the string overloads refuse a meet of a variable with itself made a meet of points") {
		for (const char* expr : { "x & x = z", "x | x = z" })
		{
			CAPTURE(expr);
			auto one = tau_api::substitute(expr, "z", "w:qlt");
			if (one.has_value()) MESSAGE("single: " << one.value());
			CHECK(!one.has_value());
			auto many = tau_api::substitute(expr,
				std::map<std::string, std::string>{ { "z", "w:qlt" } });
			if (many.has_value()) MESSAGE("map: " << many.value());
			CHECK(!many.has_value());
		}
		// control: with a Boolean type the meet folds after the
		// substitution, as it did before it
		auto sbf = tau_api::substitute("x & x = z", "z", "w:sbf");
		REQUIRE(sbf.has_value());
		CHECK(sbf.value() == "x = w");
	}
	// A result that is not typed in full is not folded: the next
	// substitution may make it a meet of points. In two steps the meet was
	// folded in the first (`x = w`), and the second gave `x = { 2 }:qlt`
	// where the one-step substitution is refused.
	TEST_CASE_FIXTURE(api_fixture, "an untyped result keeps its meet for the next substitution") {
		// the string overload: the meet is still in the result
		auto one = tau_api::substitute("x & x = z", "z", "w");
		REQUIRE(one.has_value());
		CHECK(one.value() != "x = w");
		CHECK(!tau_api::substitute("x & x = z", "z", "{2}:qlt").has_value());
		// the tree overloads, in two steps: the second makes the meet a
		// meet of points and is refused, as the one step is
		auto fm = tau_api::get_formula("x & x = z", false);
		auto z = tau_api::get_term("z", false);
		auto w = tau_api::get_term("w", false);
		auto w_typed = tau_api::get_term("w");
		auto p = tau_api::get_term("{2}:qlt");
		REQUIRE(fm.has_value());
		REQUIRE(z.has_value());
		REQUIRE(w.has_value());
		REQUIRE(w_typed.has_value());
		REQUIRE(p.has_value());
		auto first = tau_api::substitute(fm.value(), z.value(), w.value());
		REQUIRE(first.has_value());
		CHECK(tau_api::to_str(first.value()) != "x = w");
		auto second = tau_api::substitute(first.value(), w_typed.value(),
			p.value());
		if (second.has_value())
			MESSAGE("second step: " << tau_api::to_str(second.value()));
		CHECK(!second.has_value());
		// control: a result typed in full is folded as before
		auto sbf = tau_api::substitute("x & x = z", "z", "w:sbf");
		REQUIRE(sbf.has_value());
		CHECK(sbf.value() == "x = w");
	}
	// Controls: the same substitution with a Boolean type keeps the meet,
	// and a comparison of points is a result like any other. The point
	// type of the comparison is written: get_formula simplifies, and an
	// untyped `x < z` is simplified as an order of a Boolean algebra, to
	// `x z' = 0 && x != z`, where a point put for z is a complement of a
	// point and is refused (this control used the untyped form and failed).
	TEST_CASE_FIXTURE(api_fixture, "substitute keeps a Boolean meet and a comparison of points") {
		auto expr_r = tau_api::get_formula("x & y = z");
		auto cmp_r = tau_api::get_formula("x < z:qlt");
		auto z_r = tau_api::get_term("z");
		auto zq_r = tau_api::get_term("z:qlt");
		auto s_r = tau_api::get_term("w:sbf");
		auto w_r = tau_api::get_term("w:qlt");
		REQUIRE(expr_r.has_value());
		REQUIRE(cmp_r.has_value());
		REQUIRE(z_r.has_value());
		REQUIRE(zq_r.has_value());
		REQUIRE(s_r.has_value());
		REQUIRE(w_r.has_value());
		auto meet = tau_api::substitute(expr_r.value(), z_r.value(),
			s_r.value());
		REQUIRE(meet.has_value());
		const std::string m = tau_api::to_str(meet.value());
		CHECK(m.find('w') != std::string::npos);
		CHECK(m.find('z') == std::string::npos);
		auto cmp = tau_api::substitute(cmp_r.value(), zq_r.value(),
			w_r.value());
		if (!cmp.has_value()) {
			std::ostringstream os;
			cmp.report().print(os);
			MESSAGE("refused: " << os.str());
		}
		REQUIRE(cmp.has_value());
		const std::string c = tau_api::to_str(cmp.value());
		CHECK(c == "x < w");
	}
#endif // TAU_PACK_HAS_BA_QLT
}

TEST_SUITE("Tau API - tref - normal forms") {
	TEST_CASE_FIXTURE(api_fixture, "boole_normal_form") {
		auto fm_r = tau_api::get_formula("x = 0 && y = 1");
		REQUIRE(fm_r.has_value());
		auto bnf_r = tau_api::boole_normal_form(fm_r.value());
		REQUIRE(bnf_r.has_value());
		CHECK(tau_api::contains(bnf_r.value(), tau::wff));
	}
	TEST_CASE_FIXTURE(api_fixture, "dnf") {
		auto fm_r = tau_api::get_formula("(x = 0 || y = 0) && z = 0");
		REQUIRE(fm_r.has_value());
		auto d_r = tau_api::dnf(fm_r.value());
		REQUIRE(d_r.has_value());
		// distributing && over || yields a top-level disjunction
		CHECK(tau_api::contains(d_r.value(), tau::wff_or));
	}
	TEST_CASE_FIXTURE(api_fixture, "cnf") {
		auto fm_r = tau_api::get_formula("x = 0 || (y = 0 && z = 0)");
		REQUIRE(fm_r.has_value());
		auto c_r = tau_api::cnf(fm_r.value());
		REQUIRE(c_r.has_value());
		// distributing || over && yields a top-level conjunction
		CHECK(tau_api::contains(c_r.value(), tau::wff_and));
	}
	TEST_CASE_FIXTURE(api_fixture, "nnf") {
		auto fm_r = tau_api::get_formula("!(x = 0 && y = 0)");
		REQUIRE(fm_r.has_value());
		auto n_r = tau_api::nnf(fm_r.value());
		REQUIRE(n_r.has_value());
		// De Morgan must have pushed the negation to the leaves, turning
		// the negated conjunction into a disjunction of negated atoms
		CHECK(tau_api::contains(n_r.value(), tau::wff_or));
	}
	// pnf: the quantifiers at the front, the matrix below them has none,
	// and the result is equivalent to the input. On the left y is free and
	// x bound, on the right the other way round: moving a binder out
	// without a name of its own would capture the other side's variable.
	TEST_CASE_FIXTURE(api_fixture, "pnf moves the quantifiers to the front "
		"without capturing a variable")
	{
		const char* cases[] = {
			"(ex x x = y) && (all y y = 0 || x != 0)",
			"!(ex x ex y x = y) || all z z = w",
			// two equal quantified subformulas get binders of their own
			"((ex x x = y) && z = 0) || ((ex x x = y) && w = 0)",
			"ex x ((all y x != y) && (ex y x = y || y = 0))",
			// a deep prefix, and a binder of a name already bound
			// above it, which binds its own body only
			"ex a ex b ex c ex d (a = b && (all e e = c || d = 0))",
			"ex x (x = y && (ex x x != y) && x != 0)",
			"y = 0 && z = 1" };
		for (const char* f : cases) {
			CAPTURE(f);
			auto fm_r = tau_api::get_formula(f);
			REQUIRE(fm_r.has_value());
			auto p = tau_api::pnf(fm_r.value());
			REQUIRE(p.has_value());
			const std::string printed = tau_api::to_str(p.value());
			CAPTURE(printed);
			tref m = p.value();
			while (tau::get(m).child_is(tau::wff_all)
				|| tau::get(m).child_is(tau::wff_ex))
				m = tau::get(m)[0].second();
			CHECK(tau::get(m).find_top(is_quantifier<node_t>) == nullptr);
			auto eq = tau_api::valid(close_formula(std::string("(") + f
				+ ") <-> (" + printed + ")", true));
			REQUIRE(eq.has_value());
			CHECK(eq.value());
		}
	}
	// A quantifier under always cannot leave it, and pnf says so. Nor can
	// a binder move over a temporal operand: Tau reads the formula by its
	// temporal layer, so ex x (x != y && sometimes o1[t] = 0) is read as
	// always sometimes, where (ex x x != y) && sometimes o1[t] = 0 is a
	// sometimes; a formula with both a quantifier and a temporal operator
	// is refused. A disjunct beside a future operator is no conjunct the
	// parse scopes, so the binder that reads o1[t] there is written under
	// always. A term and a null tree are not formulas.
	TEST_CASE_FIXTURE(api_fixture, "pnf refuses what it cannot prenex") {
		const char* temporal[] = {
			"always (ex x (x = o1[t] && x != i1[t]))",
			"(ex x x != y) && sometimes o1[t] = 0",
			"(ex x x != y) && always o1[t] = 0",
			"(always (ex x x = o1[t])) || ((o1[t] = 0) U (o2[t] = 0))",
			"(all x x = 0 || x != y) && ((o1[t] = 0) W (o2[t] = 0))",
			"(ex x x != y) && ((o1[t] = 0) R (o2[t] = 0))" };
		for (const char* f : temporal) {
			CAPTURE(f);
			auto fm_r = tau_api::get_formula(f);
			REQUIRE(fm_r.has_value());
			auto p = tau_api::pnf(fm_r.value());
			CHECK(!p.has_value());
			CHECK(report_has_code(p.report(),
				code::unsupported_operation));
		}
		auto t_r = tau_api::get_term("x'");
		REQUIRE(t_r.has_value());
		auto t = tau_api::pnf(t_r.value());
		CHECK(!t.has_value());
		CHECK(report_has_code(t.report(), code::invalid_argument));
		auto null_p = tau_api::pnf(static_cast<tref>(nullptr));
		CHECK(!null_p.has_value());
		CHECK(report_has_code(null_p.report(), code::invalid_argument));
	}
}

TEST_SUITE("Tau API - tref - procedures") {
	TEST_CASE_FIXTURE(api_fixture, "simplify") {
		auto t_r = tau_api::get_term("x", false);
		REQUIRE(t_r.has_value());
		tref t = t_r.value();
		auto s_r = tau_api::simplify(t);
		REQUIRE(s_r.has_value());
		tref s = s_r.value();
		CHECK(tau_api::to_str(s) == "x");
		// simplify must be idempotent on an already-simplified term
		auto s2_r = tau_api::simplify(s);
		REQUIRE(s2_r.has_value());
		CHECK(s2_r.value() == s);
		CHECK(!tau_api::simplify(nullptr).has_value());
	}
	TEST_CASE_FIXTURE(api_fixture, "infer") {
		auto t_r = tau_api::get_term("x", false);
		REQUIRE(t_r.has_value());
		tref t = t_r.value();
		auto inferred_r = tau_api::infer(t);
		REQUIRE(inferred_r.has_value());
		CHECK(tau_api::to_str(inferred_r.value()) == "x");
		CHECK(!tau_api::infer(nullptr).has_value());
	}
	// Without types the sides of -, &&& and ||| stay the formulas they are.
	TEST_CASE_FIXTURE(api_fixture, "get_formula reads the sides of a "
		"semantic operator without types") {
		for (const char* text : { "-(G o1[t-1] = 0)",
			"(G o1[t-1] = 0) &&& -(G i1[t] = 0)",
			"(G o1[t-1] = 0) ||| (G o2[t-2] = 0)" })
		{
			CAPTURE(text);
			auto fm = tau_api::get_formula(text, false);
			REQUIRE(fm.has_value());
			CHECK(tau::get(fm.value()).find_top(
				is_semantic_operator<node_t>) != nullptr);
		}
	}
	// A conflicting type annotation is a user type error, not an
	// internal one. The parse with simplified=false infers no types, so
	// it accepts the conflict and infer is the call that refuses it. The
	// names are one letter and digits, as charvar (on here) reads them.
	TEST_CASE_FIXTURE(api_fixture, "infer reports a type conflict as a "
		"type error") {
		auto raw = tau_api::get_formula("x9310:sbf = y9310:tau", false);
		REQUIRE(raw.has_value());
		auto inferred = tau_api::infer(raw.value());
		CHECK(!inferred.has_value());
		CHECK(report_has_code(inferred.report(), code::type_error));
		CHECK(!report_has_code(inferred.report(), code::internal_error));
	}
#if defined(TAU_PACK_HAS_BA_BV)
	// An expression infer refuses must not pin the types of its streams:
	// they feed the inference of every later spec.
	TEST_CASE_FIXTURE(api_fixture, "infer refused leaves stream types unset") {
		// The parse checks the semantics of each part on its own, so the
		// refused expression is joined from two parts it accepts: the free
		// t of the second is kept as a fragment.
		auto future_r = tau_api::get_formula("F(o9300[t]:bv[8] = 0)", false);
		REQUIRE(future_r.has_value());
		auto bare_r = tau_api::get_formula("o9301[t]:bv[8] = 1", false);
		REQUIRE(bare_r.has_value());
		// The bare o9301 is beside a future operator but not a conjunct, so
		// scoping leaves it and the semantic check refuses it after the
		// inference typed it bv[8].
		auto refused_r = tau_api::infer(
			tau::build_wff_or(future_r.value(), bare_r.value()));
		CHECK(!refused_r.has_value());
		CHECK(!report_has_code(refused_r.report(), code::internal_error));
		// o9301 was not typed bv[8] by the refused call.
		CHECK(tau_api::get_interpreter(
			"G(o9301[t]:bv[16] = 1).").has_value());
		// Control: an accepted expression still types its streams.
		auto accepted_r = tau_api::get_formula(
			"G(o9302[t]:bv[8] = 0)", false);
		REQUIRE(accepted_r.has_value());
		CHECK(tau_api::infer(accepted_r.value()).has_value());
		CHECK(!tau_api::get_interpreter(
			"G(o9302[t]:bv[16] = 1).").has_value());
	}
#endif // TAU_PACK_HAS_BA_BV
	TEST_CASE_FIXTURE(api_fixture, "syntactic_term_simplification") {
		auto t_r = tau_api::get_term("x & x", false);
		REQUIRE(t_r.has_value());
		auto s_r = tau_api::syntactic_term_simplification(t_r.value());
		REQUIRE(s_r.has_value());
		CHECK(tau_api::to_str(s_r.value()) == "x");
	}
	TEST_CASE_FIXTURE(api_fixture, "syntactic_formula_simplification") {
		auto fm_r = tau_api::get_formula("x = 0 && x = 0", false);
		REQUIRE(fm_r.has_value());
		auto s_r = tau_api::syntactic_formula_simplification(fm_r.value());
		REQUIRE(s_r.has_value());
		CHECK(tau_api::to_str(s_r.value()) == "x = 0");
	}
	TEST_CASE_FIXTURE(api_fixture, "normalize_term") {
		auto t_r = tau_api::get_term("x & x'");
		REQUIRE(t_r.has_value());
		auto n_r = tau_api::normalize_term(t_r.value());
		REQUIRE(n_r.has_value());
		CHECK(tau_api::to_str(n_r.value()) == "0");
	}
	TEST_CASE_FIXTURE(api_fixture, "normalize_formula") {
		auto fm_r = tau_api::get_formula("x & x' = 0");
		REQUIRE(fm_r.has_value());
		auto n_r = tau_api::normalize_formula(fm_r.value());
		REQUIRE(n_r.has_value());
		CHECK(tau_api::to_str(n_r.value()) == "T");
	}
#ifdef TAU_PACK_HAS_BA_BV
	TEST_CASE_FIXTURE(api_fixture,
		"normalize_formula on two bv[1] variables")
	{
		auto fm_r = tau_api::get_formula("x:bv[1] = 1 || y:bv[1] = 0");
		REQUIRE(fm_r.has_value());
		auto n_r = tau_api::normalize_formula(fm_r.value());
		REQUIRE(n_r.has_value());
		tref spec = tau::get("x:bv[1] = 1 || y:bv[1] = 0.")
			.value_or(nullptr);
		REQUIRE(spec != nullptr);
		auto s_r = tau_api::normalize_formula(spec);
		REQUIRE(s_r.has_value());
		CHECK(tau::get(n_r.value()) == tau::get(s_r.value()));
	}
#endif // TAU_PACK_HAS_BA_BV
	TEST_CASE_FIXTURE(api_fixture, "anti_prenex") {
		// r(x, y) is an undefined predicate reference, so the existential
		// cannot be resolved away as a trivially-closed subformula; it
		// must survive anti_prenex (possibly reordered/renamed).
		auto fm_r = tau_api::get_formula("(ex x r(x, y)) && z = 0");
		REQUIRE(fm_r.has_value());
		auto a_r = tau_api::anti_prenex(fm_r.value());
		REQUIRE(a_r.has_value());
		CHECK(tau_api::contains(a_r.value(), tau::wff_ex));
	}
	TEST_CASE_FIXTURE(api_fixture, "eliminate_quantifiers") {
		auto fm_r = tau_api::get_formula("ex x x = 0");
		REQUIRE(fm_r.has_value());
		auto e_r = tau_api::eliminate_quantifiers(fm_r.value());
		REQUIRE(e_r.has_value());
		CHECK(!tau_api::contains(e_r.value(), tau::wff_ex));
	}
	// The definitions are applied before the formula is simplified, so a
	// call is expanded and its quantifier eliminated; the htref overload
	// answers as the tref one.
	TEST_CASE_FIXTURE(api_fixture, "eliminate_quantifiers: htref answers as tref") {
		REQUIRE(tau_api::get_definition("l6_eq_p(x) := x = 0 || x' = 0")
			.has_value());
		for (const char* src : { "ex y (l6_eq_p(y) && y = x)",
				"all y (l6_eq_p(y) || x = y)" })
		{
			CAPTURE(src);
			auto fm_r = tau_api::get_formula(src);
			REQUIRE(fm_r.has_value());
			auto t_r = tau_api::eliminate_quantifiers(fm_r.value());
			REQUIRE(t_r.has_value());
			CHECK(tau_api::to_str(t_r.value()).find("l6_eq_p")
				== std::string::npos);
			CHECK(!tau_api::contains(t_r.value(), tau::wff_ex));
			CHECK(!tau_api::contains(t_r.value(), tau::wff_all));
			auto h_r = tau_api::eliminate_quantifiers(
				tau::geth(fm_r.value()));
			REQUIRE(h_r.has_value());
			CHECK(tau_api::to_str(h_r.value()) ==
				tau_api::to_str(t_r.value()));
		}
	}
	TEST_CASE_FIXTURE(api_fixture, "realizable") {
		// realizable/unrealizable require a plain formula (is_formula()
		// gates on a wff node), not a full multi-clause spec.
		// a specification has no free variable: <:x> is a constant
		auto fm_r = tau_api::get_formula("<:x> = 0");
		REQUIRE(fm_r.has_value());
		auto r = tau_api::realizable(fm_r.value());
		REQUIRE(r.has_value());
		CHECK(r.value());
	}
	TEST_CASE_FIXTURE(api_fixture, "unrealizable") {
		auto fm_r = tau_api::get_formula("F");
		REQUIRE(fm_r.has_value());
		auto r = tau_api::unrealizable(fm_r.value());
		REQUIRE(r.has_value());
		CHECK(r.value());
	}
	TEST_CASE_FIXTURE(api_fixture, "sat") {
		auto t_r = tau_api::get_formula("T");
		auto f_r = tau_api::get_formula("F");
		REQUIRE(t_r.has_value());
		REQUIRE(f_r.has_value());
		auto sat_t = tau_api::sat(t_r.value());
		auto sat_f = tau_api::sat(f_r.value());
		REQUIRE(sat_t.has_value());
		REQUIRE(sat_f.has_value());
		CHECK(sat_t.value());
		CHECK(!sat_f.value());
	}
	TEST_CASE_FIXTURE(api_fixture, "unsat") {
		auto t_r = tau_api::get_formula("T");
		auto f_r = tau_api::get_formula("F");
		REQUIRE(t_r.has_value());
		REQUIRE(f_r.has_value());
		auto unsat_f = tau_api::unsat(f_r.value());
		auto unsat_t = tau_api::unsat(t_r.value());
		REQUIRE(unsat_f.has_value());
		REQUIRE(unsat_t.has_value());
		CHECK(unsat_f.value());
		CHECK(!unsat_t.value());
	}
	// A tree starts at step 0 as its text does: a read before it is refused
	// where the formula can depend on it, and no statement waits for its
	// reads. G ([t >= 1] && ...) fails at step 0. In the second and third
	// formula o1 is 1 wherever the open comparison is asked.
	TEST_CASE_FIXTURE(api_fixture, "a tree starts at step 0, as its text does"
		* doctest::skip(!ltlsynt_available())) {
		const std::optional<bool> T{ true }, F{ false }, refused;
		struct question {
			std::string text;
			std::optional<bool> sat, valid;
		};
		for (const question& asked : std::vector<question>{
			{ "G o1[t-1]:sbf = 0", refused, refused },
			{ "(G o1[t]:sbf = 1) && (G (o1[t-1]:sbf = 1 -> o1[t]:sbf = 1))",
				T, F },
			{ "(G (o1[t]:sbf = 1 && o2[t-1]:sbf = 1)) -> (G o1[t]:sbf = 1)",
				T, T },
			{ "G ([t > 0] -> o1[t-1]:sbf = 0)", T, F },
			{ "G ([t >= 1] && o1[t-1]:sbf = 0)", F, F },
			{ "G o1[t+1]:sbf = o1[t]:sbf", T, F },
			{ "F o1[t-1]:sbf = i1[t-1]:sbf", refused, refused },
			{ "(G o1[t]:sbf = i1[t]:sbf) && (F o2[t-1]:sbf = 0)",
				refused, refused } })
		{
			const std::string& text = asked.text;
			CAPTURE(text);
			tau_api::reset_definitions();
			auto tree_r = tau_api::get_formula(text);
			REQUIRE(tree_r.has_value());
			const tref tree = tree_r.value();
			const std::optional<bool> sat = asked.sat, valid = asked.valid,
				unsat = sat ? std::optional<bool>(!*sat) : refused;
			auto answers = [&](const char* name, auto&& r,
				std::optional<bool> expected)
			{
				CAPTURE(name);
				INFO(report_text(r.report()));
				CHECK(r.has_value() == expected.has_value());
				if (r.has_value() && expected)
					CHECK(r.value() == *expected);
				if (!r.has_value()) CHECK(report_text(r.report())
					.find("before step 0") != std::string::npos);
			};
			answers("sat", tau_api::sat(tree), sat);
			answers("sat of the text", tau_api::sat(text), sat);
			answers("realizable", tau_api::realizable(tree), sat);
			answers("realizable of the text", tau_api::realizable(text), sat);
			answers("unsat", tau_api::unsat(tree), unsat);
			answers("unrealizable", tau_api::unrealizable(tree), unsat);
			answers("valid", tau_api::valid(tree), valid);
			answers("valid of the text", tau_api::valid(text), valid);
			answers("valid_spec", tau_api::valid_spec(tree), valid);
		}
		// the core is refused at any read before step 0 that is left open
		auto core = tau_api::unsat_core(
			tau_api::get_formula("G o1[t-1]:sbf = 0").value(), true);
		CHECK(!core.has_value());
		CHECK(report_text(core.report()).find("before step 0")
			!= std::string::npos);
	}
	// Every statement starts at step 0 (README "Lookback
	// initialization"), also in the core: always o1[t] = 1 meets
	// o1[0] = 0 at step 0, and always o3[t] = 1 meets o3[1] = 0. Unguarded,
	// o2[t-1] reads before step 0 there and the spec is refused, naming
	// the read; should a later rule decide it, its core must conflict all
	// the same. Guarded by [t > 0], the spec is decided, and its core,
	// either pair in the parts the start at step 0 writes, read back is
	// unsatisfiable (unrealizable) under the same rule.
	TEST_CASE_FIXTURE(api_fixture, "unsat_core starts every statement at "
			"step 0") {
		tau_api::reset_definitions();
		const std::string open = "(always (o2[t-1]:sbf = 0"
			" && o3[t]:sbf = 1 && o1[t]:sbf = 1))"
			" && (o3[1]:sbf = 0) && (o1[0]:sbf = 0).";
		const std::string guarded = "(always (([t > 0] -> o2[t-1]:sbf = 0)"
			" && o3[t]:sbf = 1 && o1[t]:sbf = 1))"
			" && (o3[1]:sbf = 0) && (o1[0]:sbf = 0).";
		for (bool realizability : { false, true }) {
			CAPTURE(realizability);
			for (const std::string& spec : { open, guarded }) {
				CAPTURE(spec);
				auto core = tau_api::unsat_core(spec, realizability);
				// the refusal, named when a check below fails
				INFO(report_text(core.report()));
				if (spec == open && !core.has_value()) {
					// refused only because it reads before step 0
					bool before_zero = false;
					for (const auto& n : core.report().nodes())
						if (std::string(core.report().str(n.key)).find(
							"before step 0") != std::string::npos)
							before_zero = true;
					CHECK(before_zero);
					continue;
				}
				REQUIRE(core.has_value());
				REQUIRE(!core.value().empty());
				std::string joined;
				for (const auto& c : core.value())
					joined += (joined.empty() ? "(" : " && (")
						+ c + ")";
				CAPTURE(joined);
				auto back = realizability
					? tau_api::unrealizable(joined)
					: tau_api::unsat(joined);
				REQUIRE(back.has_value());
				CHECK(back.value());
			}
		}
	}
	TEST_CASE_FIXTURE(api_fixture, "realizable implies sat"
		* doctest::skip(!ltlsynt_available())) {
		// realizable(fm) => sat(fm), never the converse: whenever
		// realizable finds a winning program, sat must agree the
		// formula has a satisfying trace. Battery covers a
		// non-temporal formula, G, sometimes, F, and one U shape.
		const char* formulas[] = {
			"<:x> = 0",
			"always o1[t] = 0",
			"sometimes o1[t] = 0",
			"F (o1[t] = 1)",
			"(o1[t] = 0) until (o1[t] = 1)",
		};
		for (const char* fm_str : formulas) {
			auto fm_r = tau_api::get_formula(fm_str);
			REQUIRE(fm_r.has_value());
			auto real = tau_api::realizable(fm_r.value());
			REQUIRE(real.has_value());
			auto s = tau_api::sat(fm_r.value());
			if (real.value()) {
				REQUIRE(s.has_value());
				CHECK(s.value());
			} else
				// The implication holds vacuously here: assert
				// the false antecedent explicitly instead of
				// silently skipping the case.
				CHECK(!real.value());
		}
	}
	TEST_CASE_FIXTURE(api_fixture, "valid") {
		auto t_r = tau_api::get_formula("T");
		auto x_r = tau_api::get_formula("all x x = 0");
		REQUIRE(t_r.has_value());
		REQUIRE(x_r.has_value());
		auto valid_t = tau_api::valid(t_r.value());
		auto valid_x = tau_api::valid(x_r.value());
		REQUIRE(valid_t.has_value());
		REQUIRE(valid_x.has_value());
		CHECK(valid_t.value());
		CHECK(!valid_x.value());
	}
	TEST_CASE_FIXTURE(api_fixture, "valid_spec") {
		auto t_r = tau_api::get_formula("T");
		auto x_r = tau_api::get_formula("all x x = 0");
		REQUIRE(t_r.has_value());
		REQUIRE(x_r.has_value());
		auto valid_t = tau_api::valid_spec(t_r.value());
		auto valid_x = tau_api::valid_spec(x_r.value());
		REQUIRE(valid_t.has_value());
		REQUIRE(valid_x.has_value());
		CHECK(valid_t.value());
		// all x x = 0 is not logically equivalent to T
		CHECK(!valid_x.value());
	}
	// issue #132: a term is not a formula. valid and valid_spec are both
	// public and both reject it before any negation or backend call
	// (a bv term used to abort the process on a cvc5 exception). A closed
	// term of type tau is a set of programs, which they decide: `0` holds
	// none.
	TEST_CASE_FIXTURE(api_fixture, "valid and valid_spec reject a term") {
		auto empty_r = tau_api::get_term("0");
		REQUIRE(empty_r.has_value());
		auto empty = tau_api::valid(empty_r.value());
		REQUIRE(empty.has_value());
		CHECK(!empty.value());
		for (const auto& t : { "x", "x & y'", "0:sbf" }) {
			CAPTURE(t);
			auto term_r = tau_api::get_term(t);
			REQUIRE(term_r.has_value());
			auto v = tau_api::valid(term_r.value());
			auto vs = tau_api::valid_spec(term_r.value());
			CHECK(!v.has_value());
			CHECK(!vs.has_value());
			CHECK(report_has_code(v.report(), code::invalid_argument));
			CHECK(report_has_code(vs.report(), code::invalid_argument));
		}
	}
	// valid_spec asks about the negation of a full-LTL formula. A spec
	// root must have its main formula negated, not the spec node itself.
	TEST_CASE_FIXTURE(api_fixture, "valid_spec negates the main formula of a spec root"
		* doctest::skip(!ltlsynt_available())) {
		const std::pair<const char*, bool> cases[] = {
			{ "G (o1[t] = 0) || F (o1[t] != 0).", true },
			{ "G (i1[t] = 0 -> i1[t] = 0).", true },
			{ "G (o1[t] = 0).", false },
			{ "F (o1[t] = 0).", false },
		};
		for (const auto& [src, expected] : cases) {
			CAPTURE(src);
			auto spec_r = tau_api::get_spec(src);
			REQUIRE(spec_r.has_value());
			REQUIRE(tau::get(spec_r.value()).is(tau::spec));
			auto vs = tau_api::valid_spec(spec_r.value());
			REQUIRE(vs.has_value());
			CHECK(vs.value() == expected);
		}
	}
	TEST_CASE_FIXTURE(api_fixture, "realizable keeps rejecting a term") {
		auto term_r = tau_api::get_term("x");
		REQUIRE(term_r.has_value());
		auto r = tau_api::realizable(term_r.value());
		CHECK(!r.has_value());
		CHECK(report_has_code(r.report(), code::invalid_argument));
	}
}

TEST_SUITE("Tau API - tref - solving") {
	TEST_CASE_FIXTURE(api_fixture, "solve") {
		auto eq_r = tau_api::get_formula("x | y = 0");
		REQUIRE(eq_r.has_value());
		auto solution = tau_api::solve(eq_r.value(), solver_mode::general);
		REQUIRE(solution.has_value());
		CHECK(!solution.value().empty());
	}
	// A tree read over finite traces has `[t >= 1]` beside a read of o1[t-1].
	// A solver takes the read as a value; a time constraint of the user has
	// none, and its formula is refused, not solved without it.
	TEST_CASE_FIXTURE(api_fixture, "solve a tree read over finite traces") {
		// the cases before leave o1 of type tau in the session
		tau_api::reset_definitions();
		option_text_guard semantics("ltl-semantics", "finite");
		auto solved = [](const std::string& text) {
			auto fm = tau_api::get_formula(text);
			REQUIRE(fm.has_value());
			return tau_api::solve(fm.value(), solver_mode::general);
		};
		for (const std::string text : { "o1[t-1]:sbf = 1",
			"o1[t-1]:sbf = 1 && o2[t]:sbf = 0",
			"o1[t-1]:sbf != 0 || o2[t]:sbf != 0" })
		{
			auto s = solved(text);
			CAPTURE(text);
			REQUIRE_MESSAGE(s.has_value(), report_text_of(s));
			CHECK(!s.value().empty());
		}
		for (const std::string text : { "[t < 1] && o1[t-1]:sbf = 1",
			"[t >= 2] && o1[t-1]:sbf = 1" })
		{
			auto s = solved(text);
			CAPTURE(text);
			CHECK(!s.has_value());
			CHECK(report_has_code(s.report(), code::unsupported_operation));
		}
	}
#ifdef TAU_PACK_HAS_BA_BV
	// A cast has its type before the variables have theirs: an order beside
	// it is written over the bits only once all of them are typed.
	TEST_CASE_FIXTURE(api_fixture, "solve a formula parsed without its types") {
		for (const std::string op : { ">", "<" }) {
			CAPTURE(op);
			auto raw = tau_api::get_formula("(f16) x9400:int[8] " + op
				+ " (f16) y9400:int[8] && x9400 = {-1}:int[8]"
				" && y9400 = {-2}:int[8]", false);
			REQUIRE(raw.has_value());
			auto s = tau_api::solve(raw.value(), solver_mode::general);
			CHECK(s.has_value() == (op == ">"));
		}
		auto least = tau_api::solve("(f16) x9401:int[8] > {1.0}:f16",
			solver_mode::minimum);
		CHECK(least.has_value());
	}
#endif // TAU_PACK_HAS_BA_BV
	// solve and eliminate_quantifiers take a formula: a term is rejected
	// instead of being solved or returned as if it had been eliminated.
	TEST_CASE_FIXTURE(api_fixture, "solve and eliminate_quantifiers reject a term") {
		for (const auto& t : { "x", "x & y'", "0" }) {
			CAPTURE(t);
			auto term_r = tau_api::get_term(t);
			REQUIRE(term_r.has_value());
			auto s = tau_api::solve(term_r.value(), solver_mode::general);
			auto q = tau_api::eliminate_quantifiers(term_r.value());
			CHECK(!s.has_value());
			CHECK(!q.has_value());
			CHECK(report_has_code(s.report(), code::invalid_argument));
			CHECK(report_has_code(q.report(), code::invalid_argument));
		}
	}
#ifdef TAU_PACK_HAS_BA_QLT
	// --min and --max answer for the variables as written. The parser
	// folds `x <= x` to T, and the empty solution it then gave says that
	// a least solution was found; x ranges over all rationals and has
	// none. The string overload reads the variables before the fold.
	TEST_CASE_FIXTURE(api_fixture, "solve gives no extreme of a qlt variable that nothing bounds") {
		for (const auto mode : { solver_mode::minimum,
			solver_mode::maximum })
		{
			auto s = tau_api::solve("x:qlt <= x", mode);
			CHECK(!s.has_value());
			CHECK(report_fails_only_with(s.report(),
				code::solver_error));
			std::ostringstream os;
			s.report().print(os);
			CHECK(os.str().find("nothing bounds the variable")
				!= std::string::npos);
			if (s.has_value()) MESSAGE("solutions: " << s.value().size());
		}
		// control: in general mode every assignment is a solution
		CHECK(tau_api::solve("x:qlt <= x", solver_mode::general)
			.has_value());
	}
	// --min orders the variables by their first appearance as written. A
	// free variable named like a quantifier's bound variable that comes
	// earlier in the text was left out of that walk and put last, so the
	// minimum was taken for y first: x := 1, y := 0 instead of x := 0, y := 1.
	// The string overload keeps the bound name (the REPL renames it).
	TEST_CASE_FIXTURE(api_fixture, "solve keeps the order of a free variable that shares a name with a bound one") {
		auto value_is = [](const std::map<std::string, std::string>& m,
			const std::string& name, char digit) {
			auto it = m.find(name);
			return it != m.end()
				&& it->second.find(digit) != std::string::npos
				&& it->second.find(digit == '0' ? '1' : '0')
					== std::string::npos;
		};
		auto s = tau_api::solve("(ex x ({0}:qlt <= x:qlt)) && "
			"((x:qlt = {0}:qlt && y:qlt = {1}:qlt) || "
			"(x = {1}:qlt && y = {0}:qlt))", solver_mode::minimum);
		REQUIRE(s.has_value());
		CHECK(value_is(s.value(), "x", '0'));
		CHECK(value_is(s.value(), "y", '1'));
		// control: the bound variable has another name, nothing is hidden
		auto c = tau_api::solve("(ex z ({0}:qlt <= z:qlt)) && "
			"((x:qlt = {0}:qlt && y:qlt = {1}:qlt) || "
			"(x = {1}:qlt && y = {0}:qlt))", solver_mode::minimum);
		REQUIRE(c.has_value());
		CHECK(value_is(c.value(), "x", '0'));
		CHECK(value_is(c.value(), "y", '1'));
	}
	// The tree overload takes the variables asked for beside a formula
	// that was simplified already.
	TEST_CASE_FIXTURE(api_fixture, "solve answers for the variables asked for") {
		auto fm_r = tau_api::get_formula("y:qlt = {0}:qlt");
		auto x_r = tau_api::get_term("x:qlt");
		REQUIRE(fm_r.has_value());
		REQUIRE(x_r.has_value());
		const trefs asked{ tau::get(x_r.value()).first() };
		REQUIRE(tau::get(asked[0]).is(tau::variable));
		auto s = tau_api::solve(fm_r.value(), solver_mode::minimum, asked);
		CHECK(!s.has_value());
		CHECK(report_fails_only_with(s.report(), code::solver_error));
		// the formula's own variable alone has its least value, and a
		// general solution does not look at what was asked
		auto own = tau_api::solve(fm_r.value(), solver_mode::minimum);
		REQUIRE(own.has_value());
		CHECK(own.value().size() == 1);
		auto any = tau_api::solve(fm_r.value(), solver_mode::general,
			asked);
		CHECK(any.has_value());
		// no solution at all comes before no extreme
		auto none_r = tau_api::get_formula(
			"y:qlt = {0}:qlt && y = {1}:qlt");
		REQUIRE(none_r.has_value());
		auto none = tau_api::solve(none_r.value(), solver_mode::minimum,
			asked);
		CHECK(!none.has_value());
		CHECK(report_fails_only_with(none.report(), code::unsat));
	}
#endif // TAU_PACK_HAS_BA_QLT
	TEST_CASE_FIXTURE(api_fixture, "lgrs") {
		auto eq_r = tau_api::get_formula("x | y = 0");
		REQUIRE(eq_r.has_value());
		auto solution = tau_api::lgrs(eq_r.value());
		REQUIRE(solution.has_value());
		CHECK(!solution.value().empty());
	}
	TEST_CASE_FIXTURE(api_fixture, "lgrs rejects a null tref") {
		auto solution = tau_api::lgrs(static_cast<tref>(nullptr));
		CHECK(!solution.has_value());
	}
}

TEST_SUITE("Tau API - tref - execution") {
	TEST_CASE_FIXTURE(api_fixture, "get_interpreter") {
		// a bare formula, unlike a parsed spec, records no stream types in
		// the io_context: they are written out
		auto fm_r = tau_api::get_formula("always (o[t]:tau = i[t]:tau)");
		REQUIRE(fm_r.has_value());
		auto maybe_i = tau_api::get_interpreter(fm_r.value());
		CHECK(maybe_i.has_value());
		auto spec_r = tau_api::get_spec("always (o[t]:tau = i[t]:tau).");
		REQUIRE(spec_r.has_value());
		CHECK(tau_api::get_interpreter(spec_r.value()).has_value());
	}
}

// AP-2: htref is a shared_ptr; every htref overload except nnf and
// eliminate_quantifiers dereferenced it (expr->get()) unconditionally, so a
// null htref was UB instead of a safe default return. A representative
// sample across the different return-type shapes (bool, htref, string,
// optional<map>) is checked here rather than exhaustively covering all ~26
// overloads.
TEST_SUITE("Tau API - htref - null guards (AP-2)") {
	// tau_api::is_term/dnf/solve/etc. are each overloaded on tref and on
	// htref; a bare `nullptr` literal is ambiguous between "null raw
	// pointer" and "null shared_ptr" but overload resolution picks the
	// tref version, silently missing the htref overload under test. Use
	// an explicit htref{} to unambiguously exercise the htref overload.
	TEST_CASE_FIXTURE(api_fixture, "bool-returning overloads reject a null htref") {
		CHECK(tau_api::is_term(htref{}) == false);
		CHECK(tau_api::is_formula(htref{}) == false);
		CHECK(!tau_api::sat(htref{}).has_value());
		CHECK(!tau_api::valid(htref{}).has_value());
	}

	TEST_CASE_FIXTURE(api_fixture, "htref-returning overloads reject a null htref") {
		CHECK(!tau_api::dnf(htref{}).has_value());
		CHECK(!tau_api::cnf(htref{}).has_value());
		CHECK(!tau_api::simplify(htref{}).has_value());
	}

	TEST_CASE_FIXTURE(api_fixture, "to_str rejects a null htref") {
		CHECK(tau_api::to_str(htref{}) == "");
	}

	TEST_CASE_FIXTURE(api_fixture, "solve/lgrs reject a null htref") {
		CHECK(!tau_api::solve(htref{}, solver_mode::general).has_value());
		CHECK(!tau_api::lgrs(htref{}).has_value());
	}

	TEST_CASE_FIXTURE(api_fixture, "substitute rejects null htref arguments") {
		auto x_r = tau_api::geth_term("x");
		REQUIRE(x_r.has_value());
		htref x = x_r.value();
		REQUIRE(x != nullptr);
		CHECK(!tau_api::substitute(htref{}, x, x).has_value());
		CHECK(!tau_api::substitute(x, htref{}, x).has_value());
		CHECK(!tau_api::substitute(x, x, htref{}).has_value());
	}
}

// AP1-30 + AP1-31(a): direct add_definition and get_stream_def edge coverage.
TEST_SUITE("Tau API - tref - definition/stream edges") {
	TEST_CASE_FIXTURE(api_fixture, "add_definition: null args return an error, "
			"first real id is 1-based") {
		CHECK( !tau_api::add_definition(nullptr, nullptr).has_value() );
		auto def_r = tau_api::get_definition("ap130_f(x) := x'");
		REQUIRE( def_r.has_value() );
		tref def = def_r.value();
		// AP1-6: a registered definition's id is always > 0
		auto id_r = tau_api::add_definition(
			tau::get(def).first(), tau::get(def).second());
		REQUIRE( id_r.has_value() );
		CHECK( id_r.value() > 0 );
	}

	TEST_CASE_FIXTURE(api_fixture, "get_stream_def: malformed input "
			"is refused (AP1-2 pinned)") {
		CHECK( !tau_api::get_stream_def("not a stream def").has_value() );
		CHECK( !tau_api::get_stream_def("").has_value() );
	}
}

// Each entry point rejects an argument of the wrong kind with a report
// naming code::invalid_argument (or code::parse_error for text that does
// not parse), never a value.
TEST_SUITE("Tau API - tref - argument guards") {
	TEST_CASE_FIXTURE(api_fixture, "function and predicate definitions "
			"check the kind of their body") {
		auto pred_as_fun = tau_api::get_function_def("ag_f(x) := x = 0");
		CHECK(!pred_as_fun.has_value());
		CHECK(report_has_code(pred_as_fun.report(), code::invalid_argument));
		auto fun_as_pred = tau_api::get_predicate_def("ag_p(x) := x'");
		CHECK(!fun_as_pred.has_value());
		CHECK(report_has_code(fun_as_pred.report(), code::invalid_argument));
		auto bad_fun = tau_api::get_function_def("ag_f(x) :=");
		CHECK(!bad_fun.has_value());
		CHECK(report_has_code(bad_fun.report(), code::parse_error));
		auto bad_pred = tau_api::get_predicate_def(":= x = 0");
		CHECK(!bad_pred.has_value());
		CHECK(report_has_code(bad_pred.report(), code::parse_error));
		// a rejected definition is not registered: the call stays a ref
		auto applied = tau_api::apply_all_defs(
			tau_api::get_formula("ag_p(y)").value());
		REQUIRE(applied.has_value());
		CHECK(tau_api::contains(applied.value(), tau::ref));
	}

	TEST_CASE_FIXTURE(api_fixture, "a spec that does not parse reports "
			"its parse errors") {
		auto bad = tau_api::get_spec(") = (");
		CHECK(!bad.has_value());
		CHECK(report_has_code(bad.report(), code::parse_error));
		auto bad_as_written = tau_api::get_spec_as_written(") = (");
		CHECK(!bad_as_written.has_value());
		CHECK(report_has_code(bad_as_written.report(), code::parse_error));
	}

	TEST_CASE_FIXTURE(api_fixture, "null expressions are invalid arguments") {
		tref x = tau_api::get_term("x").value_or(nullptr);
		REQUIRE(x != nullptr);
		auto check_invalid = [](const auto& res) {
			CHECK(!res.has_value());
			CHECK(report_has_code(res.report(), code::invalid_argument));
		};
		check_invalid(tau_api::apply_defs(subtree_set<node_t>{}, nullptr));
		check_invalid(tau_api::apply_all_defs(static_cast<tref>(nullptr)));
		check_invalid(tau_api::substitute(static_cast<tref>(nullptr),
			std::map<tref, tref>{ { x, x } }));
		check_invalid(tau_api::substitute(x,
			std::map<tref, tref>{ { x, nullptr } }));
		check_invalid(tau_api::normalize_formula(static_cast<tref>(nullptr)));
		check_invalid(tau_api::normalize_term(static_cast<tref>(nullptr)));
		check_invalid(tau_api::anti_prenex(static_cast<tref>(nullptr)));
		check_invalid(tau_api::eliminate_quantifiers(static_cast<tref>(nullptr)));
		check_invalid(tau_api::unrealizable(static_cast<tref>(nullptr)));
		check_invalid(tau_api::unsat(static_cast<tref>(nullptr)));
		check_invalid(tau_api::unsat_core(static_cast<tref>(nullptr)));
		tref fm = tau_api::get_formula("x = 0").value_or(nullptr);
		REQUIRE(fm != nullptr);
		check_invalid(tau_api::onf(fm, static_cast<tref>(nullptr)));
	}

	TEST_CASE_FIXTURE(api_fixture, "a substitution pair mixing a term "
			"and a formula is rejected") {
		tref fm = tau_api::get_formula("x = 0").value_or(nullptr);
		tref x = tau_api::get_term("x").value_or(nullptr);
		REQUIRE(fm != nullptr);
		REQUIRE(x != nullptr);
		auto r = tau_api::substitute(x, std::map<tref, tref>{ { x, fm } });
		CHECK(!r.has_value());
		CHECK(report_has_code(r.report(), code::invalid_argument));
		auto r2 = tau_api::substitute(fm, std::map<tref, tref>{ { x, fm } });
		CHECK(!r2.has_value());
		CHECK(report_has_code(r2.report(), code::invalid_argument));
	}

	TEST_CASE_FIXTURE(api_fixture, "formula procedures reject a term and "
			"term procedures reject a formula") {
		tref term = tau_api::get_term("x & y").value_or(nullptr);
		tref fm = tau_api::get_formula("x & y = 0").value_or(nullptr);
		REQUIRE(term != nullptr);
		REQUIRE(fm != nullptr);
		auto nf = tau_api::normalize_formula(term);
		CHECK(!nf.has_value());
		CHECK(report_has_code(nf.report(), code::invalid_argument));
		auto nt = tau_api::normalize_term(fm);
		CHECK(!nt.has_value());
		CHECK(report_has_code(nt.report(), code::invalid_argument));
		auto s = tau_api::sat(term);
		CHECK(!s.has_value());
		CHECK(report_has_code(s.report(), code::invalid_argument));
		auto core = tau_api::unsat_core(term);
		CHECK(!core.has_value());
		CHECK(report_has_code(core.report(), code::invalid_argument));
		auto l = tau_api::lgrs(term);
		CHECK(!l.has_value());
		CHECK(report_has_code(l.report(), code::invalid_argument));
	}

	TEST_CASE_FIXTURE(api_fixture, "solve rejects a temporal quantifier") {
		auto fm_r = tau_api::get_formula("always o1[t] = 0");
		REQUIRE(fm_r.has_value());
		auto s = tau_api::solve(fm_r.value(), solver_mode::general);
		CHECK(!s.has_value());
		CHECK(report_has_code(s.report(), code::invalid_argument));
	}

	TEST_CASE_FIXTURE(api_fixture, "an interpreter is not built for a "
			"specification with free variables") {
		tau_spec<node_t> spec;
		REQUIRE(spec.parse("always o1[t] = x."));
		auto i = tau_api::get_interpreter(spec);
		CHECK(!i.has_value());
		CHECK(report_has_code(i.report(), code::invalid_argument));
	}

	TEST_CASE_FIXTURE(api_fixture, "get_interpreter leaves the caller's "
			"tau_spec as it was") {
		tau_api::reset_definitions();
		tau_spec<node_t> spec;
		REQUIRE(spec.parse("always o1[t]:sbf = 0."));
		auto built_interpreter = tau_api::get_interpreter(spec);
		INFO(report_text(built_interpreter.report()));
		REQUIRE(built_interpreter.has_value());
		// never built by the caller: no tree as written yet, and get()
		// builds in the default mode, as for a spec never run
		CHECK(spec.as_written() == nullptr);
		tau_spec<node_t> fresh;
		REQUIRE(fresh.parse("always o1[t]:sbf = 0."));
		auto built = spec.get();
		auto expected = fresh.get();
		REQUIRE(built.has_value());
		REQUIRE(expected.has_value());
		CHECK(built.value() == expected.value());
	}
}

// tau_spec built from added trees and parsed parts together.
TEST_SUITE("tau_spec - added and parsed parts") {
	static bool has_error_with(const tau_spec<node_t>& spec, const char* text) {
		for (const auto& e : spec.errors())
			if (e.find(text) != std::string::npos) return true;
		return false;
	}

	// Two main formulas are two statements of one specification, their
	// conjunction, as `x = 0. y = 0.` is.
	TEST_CASE_FIXTURE(api_fixture, "a second added main is a statement") {
		tref w1 = tau_api::get_formula("x = 0").value_or(nullptr);
		tref w2 = tau_api::get_formula("y = 0").value_or(nullptr);
		REQUIRE(w1 != nullptr);
		REQUIRE(w2 != nullptr);
		tau_spec<node_t> spec;
		CHECK(spec.add(w1));
		CHECK(spec.add(w2));
		CHECK(spec.errors().empty());
		tau_spec<node_t> whole;
		CHECK(whole.parse("x = 0 && y = 0."));
		auto got = spec.get(), expected = whole.get();
		REQUIRE(got.has_value());
		REQUIRE(expected.has_value());
		CHECK(got.value() == expected.value());
	}

	TEST_CASE_FIXTURE(api_fixture, "an added term is no statement") {
		tref w = tau_api::get_formula("x = 0").value_or(nullptr);
		tref t = tau_api::get_term("y").value_or(nullptr);
		REQUIRE(w != nullptr);
		REQUIRE(t != nullptr);
		tau_spec<node_t> spec;
		CHECK(spec.add(w));
		CHECK(!spec.add(t));
		CHECK(has_error_with(spec, "Multiple main formulas"));
		CHECK(!spec.get().has_value());
	}

	TEST_CASE_FIXTURE(api_fixture, "a parsed main after an added one is a "
			"second main") {
		tref w1 = tau_api::get_formula("x = 0").value_or(nullptr);
		REQUIRE(w1 != nullptr);
		tau_spec<node_t> spec;
		CHECK(spec.add(w1));
		CHECK(spec.parse("o1[t] = 0."));
		auto got = spec.get();
		CHECK(!got.has_value());
		CHECK(report_has_code(got.report(), code::parse_error));
		CHECK(has_error_with(spec, "Multiple main formulas"));
	}

	TEST_CASE_FIXTURE(api_fixture, "parsed definitions join an added main") {
		tref main = tau_api::get_formula("ts_h(x) = 0").value_or(nullptr);
		REQUIRE(main != nullptr);
		tau_spec<node_t> spec;
		CHECK(spec.add(main));
		CHECK(spec.parse("ts_h(x) := x."));
		auto got = spec.get();
		REQUIRE(got.has_value());
		CHECK(tau::get(got.value()).to_str() == "ts_h(x) := x. ts_h(x) = 0.");
	}

	TEST_CASE_FIXTURE(api_fixture, "an added definition is type checked "
			"with the parsed main") {
		tau_spec<node_t> helper;
		REQUIRE(helper.parse("ts_k(x) := x:sbf. o9[t]:sbf = ts_k(i9[t])."));
		auto h = helper.get();
		REQUIRE(h.has_value());
		trefs defs = tau::get(h.value()).select_all(
			is<node_t, tau::rec_relation>);
		REQUIRE(defs.size() == 1);
		tau_spec<node_t> spec;
		CHECK(spec.add(defs[0]));
		CHECK(spec.parse("o8[t]:tau = ts_k(y)."));
		auto got = spec.get();
		CHECK(!got.has_value());
		CHECK(report_has_code(got.report(), code::parse_error));
		CHECK(has_error_with(spec, "type inference failed"));
	}

	TEST_CASE_FIXTURE(api_fixture, "an added spec brings its definitions") {
		tau_spec<node_t> helper;
		REQUIRE(helper.parse("i7 : sbf := in console. "
			"o7 : sbf := out console. "
			"ts_g(x:sbf) := x'. o7[t] = ts_g(i7[t])."));
		auto h = helper.get();
		REQUIRE(h.has_value());
		tau_spec<node_t> spec;
		CHECK(spec.add(h.value()));
		auto got = spec.get();
		REQUIRE(got.has_value());
		// the definitions come first, then the stream definitions; a
		// function definition lists its return type, so that it reads
		// back as the function it is, and a parameter of a type other
		// than tau its type (`ts_g(x)` reads back over tau)
		CHECK(tau::get(got.value()).to_str() == "ts_g(x:sbf):sbf := x'. "
			"i7:sbf := in console. o7:sbf := out console. "
			"o7[t]:sbf = ts_g(i7[t]:sbf).");
	}

	TEST_CASE_FIXTURE(api_fixture, "a type declared twice keeps one "
			"declaration") {
		typename tau::get_options opts;
		opts.parse.start = tau::type_def;
		opts.infer_ba_types = false;
		tref pt = tau::get("type Pt = {a: sbf, b: sbf}", opts).value_or(nullptr);
		tref qt = tau::get("type Qt = {a: sbf}", opts).value_or(nullptr);
		REQUIRE(pt != nullptr);
		REQUIRE(qt != nullptr);
		tau_spec<node_t> spec;
		CHECK(spec.add(pt));
		CHECK(spec.add(qt));
		CHECK(spec.add(pt));
		CHECK(spec.parse("ex x:Pt x = 0."));
		auto got = spec.get();
		REQUIRE(got.has_value());
		CHECK(spec.errors().empty());
		// the tuple is flattened into one variable per member
		CHECK(tau::get(got.value()).select_all(
			is<node_t, tau::variable>).size() >= 2);
	}

	// Trees read without ADT flattening, as a caller of tau::get may.
	static tref unflattened(const char* src, size_t start) {
		typename tau::get_options opts;
		opts.parse.start = start;
		opts.infer_ba_types = false;
		opts.flatten_adts = false;
		return tau::get(src, opts).value_or(nullptr);
	}

	template <typename T>
	static bool report_says(const result<T>& r, const char* text) {
		std::stringstream ss;
		r.report().print(ss);
		return ss.str().find(text) != std::string::npos;
	}

	static std::string built_from_text(const char* src) {
		tau_spec<node_t> spec;
		if (!spec.parse(src)) return "";
		auto got = spec.get();
		return got.has_value() && got.value()
			? tau::get(got.value()).to_str() : "";
	}

	TEST_CASE_FIXTURE(api_fixture, "an added spec keeps its type "
			"definitions and is flattened with them") {
		tref raw = unflattened("type Pair = {a: sbf, b: sbf}. "
			"x:Pair = y:Pair.", tau::spec);
		REQUIRE(raw != nullptr);
		REQUIRE(!tau::get(raw).select_all(
			is<node_t, tau::type_def>).empty());
		tau_spec<node_t> spec;
		CHECK(spec.add(raw));
		auto got = spec.get();
		REQUIRE(got.has_value());
		REQUIRE(got.value() != nullptr);
		const std::string s = tau::get(got.value()).to_str();
		// no annotation names the tuple type: it is read member by
		// member, as the same spec given as text is
		CHECK(s.find("Pair") == std::string::npos);
		CHECK(s == built_from_text("type Pair = {a: sbf, b: sbf}. "
			"x:Pair = y:Pair."));
	}

	TEST_CASE_FIXTURE(api_fixture, "an added main is flattened with an "
			"added type definition") {
		tref pt = unflattened("type Pair = {a: sbf, b: sbf}", tau::type_def);
		tref fm = unflattened("x:Pair = y:Pair", tau::wff);
		REQUIRE(pt != nullptr);
		REQUIRE(fm != nullptr);
		tau_spec<node_t> spec;
		CHECK(spec.add(pt));
		CHECK(spec.add(fm));
		auto got = spec.get();
		REQUIRE(got.has_value());
		REQUIRE(got.value() != nullptr);
		const std::string s = tau::get(got.value()).to_str();
		CHECK(s.find("Pair") == std::string::npos);
		CHECK(s == built_from_text("type Pair = {a: sbf, b: sbf}. "
			"x:Pair = y:Pair."));
	}

	TEST_CASE_FIXTURE(api_fixture, "a member access in an added spec on a "
			"variable of no declared type is refused") {
		tref raw = unflattened("type Pair = {a: sbf, b: sbf}. "
			"z.a = 0.", tau::spec);
		REQUIRE(raw != nullptr);
		tau_spec<node_t> spec;
		CHECK(spec.add(raw));
		auto got = spec.get();
		CHECK(!got.has_value());
		CHECK(report_says(got,
			"a member is read of a variable that has no tuple type"));
		CHECK(has_error_with(spec,
			"ADT flattening of the added parts failed"));
		tau_spec<node_t> text;
		REQUIRE(text.parse("type Pair = {a: sbf, b: sbf}. z.a = 0."));
		auto in_text = text.get();
		CHECK(!in_text.has_value());
		CHECK(report_says(in_text,
			"a member is read of a variable that has no tuple type"));
	}

	TEST_CASE_FIXTURE(api_fixture, "an added main is flattened with a type "
			"declared in the parsed text") {
		tref fm = unflattened("x:Pair = y:Pair", tau::wff);
		REQUIRE(fm != nullptr);
		tau_spec<node_t> spec;
		REQUIRE(spec.parse("type Pair = {a: sbf, b: sbf}."));
		CHECK(spec.add(fm));
		auto got = spec.get();
		REQUIRE(got.has_value());
		REQUIRE(got.value() != nullptr);
		const std::string s = tau::get(got.value()).to_str();
		CHECK(s.find("Pair") == std::string::npos);
		CHECK(s == built_from_text("type Pair = {a: sbf, b: sbf}. "
			"x:Pair = y:Pair."));
	}

	TEST_CASE_FIXTURE(api_fixture, "an added tree that was flattened "
			"already is joined unchanged") {
		tau_spec<node_t> helper;
		REQUIRE(helper.parse("type Pair = {a: sbf, b: sbf}. "
			"x:Pair = y:Pair."));
		auto h = helper.get();
		REQUIRE(h.has_value());
		REQUIRE(h.value() != nullptr);
		using tt = tau::traverser;
		tref hm = tt(h.value()) | tau::main | tau::wff | tt::ref;
		REQUIRE(hm != nullptr);
		// printed and read again, a flattened member is a member access
		const std::string printed = tau::get(hm).to_str();
		tref fm = unflattened(printed.c_str(), tau::wff);
		REQUIRE(fm != nullptr);
		REQUIRE(!tau::get(fm).select_all(
			is<node_t, tau::member_path>).empty());
		// flattened with the type the text declares as its own, the
		// member access on x would be refused
		tau_spec<node_t> spec;
		REQUIRE(spec.parse("type Pair = {a: sbf, b: sbf}."));
		CHECK(spec.add(fm));
		auto got = spec.get();
		REQUIRE(got.has_value());
		REQUIRE(got.value() != nullptr);
		tau_spec<node_t> alone;
		CHECK(alone.add(fm));
		auto as_given = alone.get();
		REQUIRE(as_given.has_value());
		REQUIRE(as_given.value() != nullptr);
		CHECK(tau::get(got.value()).to_str()
			== tau::get(as_given.value()).to_str());
	}

	TEST_CASE_FIXTURE(api_fixture, "a parsed call expands a tuple argument "
			"by the formals of an added definition") {
		// an earlier spec reads ts_q with a tuple formal of other members
		tau_spec<node_t> earlier;
		REQUIRE(earlier.parse("type TsUv = {u: sbf, v: sbf}. "
			"ts_q(p:TsUv) := p.u | p.v. ts_q(z:TsUv) = 0."));
		REQUIRE(earlier.get().has_value());
		tref pair = unflattened("type Pair = {a: sbf, b: sbf}",
			tau::type_def);
		tref def = unflattened("ts_q(p:Pair) := p.a | p.b",
			tau::rec_relation);
		REQUIRE(pair != nullptr);
		REQUIRE(def != nullptr);
		tau_spec<node_t> spec;
		CHECK(spec.add(pair));
		CHECK(spec.add(def));
		REQUIRE(spec.parse("ts_q(x:Pair) = 0."));
		auto got = spec.get();
		REQUIRE(got.has_value());
		REQUIRE(got.value() != nullptr);
		CHECK(tau::get(got.value()).to_str() == built_from_text(
			"type Pair = {a: sbf, b: sbf}. "
			"ts_q(p:Pair) := p.a | p.b. ts_q(x:Pair) = 0."));
	}
}

// Each htref overload given a live handle answers what its tref overload
// answers for the tree the handle holds.
TEST_SUITE("Tau API - htref - handles answer as their tref overloads") {
	TEST_CASE_FIXTURE(api_fixture, "queries read the tree of the handle") {
		auto t_r = tau_api::geth_term("x + 0", false);
		auto f_r = tau_api::geth_formula("x = 0 && y = 1", false);
		REQUIRE(t_r.has_value());
		REQUIRE(f_r.has_value());
		htref t = t_r.value();
		htref f = f_r.value();
		REQUIRE(t != nullptr);
		REQUIRE(f != nullptr);
		CHECK(tau_api::contains(t, tau::bf_add));
		CHECK(!tau_api::contains(t, tau::wff));
		CHECK(tau_api::contains(f, tau::wff_and));
		CHECK(tau_api::is_term(t));
		CHECK(!tau_api::is_formula(t));
		CHECK(tau_api::is_formula(f));
		CHECK(!tau_api::is_term(f));
	}

	TEST_CASE_FIXTURE(api_fixture, "substitute, dnf, cnf and simplify") {
		tref e = tau_api::get_term("x | y").value_or(nullptr);
		tref x = tau_api::get_term("x").value_or(nullptr);
		tref z = tau_api::get_term("z").value_or(nullptr);
		REQUIRE(e != nullptr);
		REQUIRE(x != nullptr);
		REQUIRE(z != nullptr);
		auto hs = tau_api::substitute(tau::geth(e), tau::geth(x),
			tau::geth(z));
		auto ts = tau_api::substitute(e, x, z);
		REQUIRE(hs.has_value());
		REQUIRE(ts.has_value());
		CHECK(tau_api::to_str(hs.value()) == tau_api::to_str(ts.value()));

		tref d = tau_api::get_formula("(x = 0 || y = 0) && z = 0")
			.value_or(nullptr);
		REQUIRE(d != nullptr);
		auto hd = tau_api::dnf(tau::geth(d));
		auto td = tau_api::dnf(d);
		REQUIRE(hd.has_value());
		REQUIRE(td.has_value());
		CHECK(tau_api::to_str(hd.value()) == tau_api::to_str(td.value()));
		CHECK(tau_api::contains(hd.value(), tau::wff_or));

		tref c = tau_api::get_formula("x = 0 || (y = 0 && z = 0)")
			.value_or(nullptr);
		REQUIRE(c != nullptr);
		auto hc = tau_api::cnf(tau::geth(c));
		auto tc = tau_api::cnf(c);
		REQUIRE(hc.has_value());
		REQUIRE(tc.has_value());
		CHECK(tau_api::to_str(hc.value()) == tau_api::to_str(tc.value()));
		CHECK(tau_api::contains(hc.value(), tau::wff_and));

		auto hsi = tau_api::simplify(tau::geth(x));
		REQUIRE(hsi.has_value());
		CHECK(tau_api::to_str(hsi.value()) == "x");
	}

	TEST_CASE_FIXTURE(api_fixture, "sat and valid") {
		for (const char* src : { "T", "F", "ex x x = 0", "all x x = 0",
			"ex x (x = 0 && x != 0)" })
		{
			CAPTURE(src);
			tref fm = tau_api::get_formula(src).value_or(nullptr);
			REQUIRE(fm != nullptr);
			auto hs = tau_api::sat(tau::geth(fm));
			auto ts = tau_api::sat(fm);
			REQUIRE(hs.has_value());
			REQUIRE(ts.has_value());
			CHECK(hs.value() == ts.value());
			auto hv = tau_api::valid(tau::geth(fm));
			auto tv = tau_api::valid(fm);
			REQUIRE(hv.has_value());
			REQUIRE(tv.has_value());
			CHECK(hv.value() == tv.value());
		}
	}

	TEST_CASE_FIXTURE(api_fixture, "solve and lgrs map each variable to a value") {
		tref fm = tau_api::get_formula("x | y = 0").value_or(nullptr);
		REQUIRE(fm != nullptr);
		auto hs = tau_api::solve(tau::geth(fm), solver_mode::general);
		auto ts = tau_api::solve(fm, solver_mode::general);
		REQUIRE(hs.has_value());
		REQUIRE(ts.has_value());
		CHECK(!hs.value().empty());
		CHECK(hs.value().size() == ts.value().size());
		for (const auto& [var, val] : hs.value()) {
			CHECK(var != nullptr);
			CHECK(val != nullptr);
		}
		auto hl = tau_api::lgrs(tau::geth(fm));
		auto tl = tau_api::lgrs(fm);
		REQUIRE(hl.has_value());
		REQUIRE(tl.has_value());
		CHECK(!hl.value().empty());
		CHECK(hl.value().size() == tl.value().size());
	}

	TEST_CASE_FIXTURE(api_fixture, "eliminate_quantifiers rejects a null handle") {
		auto e = tau_api::eliminate_quantifiers(htref{});
		CHECK(!e.has_value());
		CHECK(report_has_code(e.report(), code::invalid_argument));
	}
}

TEST_SUITE("Tau API - tref - argument guards (single pair)") {
	// the three-argument substitute refuses a pair whose sides differ in kind
	TEST_CASE_FIXTURE(api_fixture, "substitute refuses a pair mixing a term and a formula") {
		tref x = tau_api::get_term("x | y").value_or(nullptr);
		tref that = tau_api::get_term("x").value_or(nullptr);
		tref fm = tau_api::get_formula("x = 0").value_or(nullptr);
		REQUIRE(x != nullptr);
		REQUIRE(that != nullptr);
		REQUIRE(fm != nullptr);
		auto r = tau_api::substitute(x, that, fm);
		CHECK(!r.has_value());
		CHECK(report_has_code(r.report(), code::invalid_argument));
		auto r2 = tau_api::substitute(fm, that, fm);
		CHECK(!r2.has_value());
		CHECK(report_has_code(r2.report(), code::invalid_argument));
	}
}
