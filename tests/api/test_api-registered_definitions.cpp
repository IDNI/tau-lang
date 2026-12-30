// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_api-runs.h"

namespace {

void register_definitions() {
	for (const char* rule : { "rd_t(x) := T", "rd_z(x) := x = 0",
		"rd_f(x) := x'", "rd_c(x) := rd_z(x)", "rd_eq(x, y) := x = y" })
		api_definition(rule);
}

struct with_definitions : registry_guard {
	with_definitions() { register_definitions(); }
};

#define CHECK_TYPE_ERROR(call) do { \
	INFO(#call); \
	const auto& expansion = (call); \
	REQUIRE(no_open_scope(expansion.report())); \
	CHECK_REFUSED(expansion, code::type_error); \
} while (false)

// The call @p text is refused as a type error: by get_formula, which types
// a call against the registered heads, or else by apply_all_defs, never
// expanded nor left as it was called.
void check_ill_typed_call(const std::string& text) {
	CAPTURE(text);
	auto fm = tau_api::get_formula(text);
	if (fm.has_value()) CHECK_TYPE_ERROR(tau_api::apply_all_defs(fm.value()));
	else CHECK_REFUSED(fm, code::type_error);
}

// A complete expansion has no calls left.
tref expanded(const std::string& text) {
	CAPTURE(text);
	tref tree = API_VALUE(tau_api::apply_all_defs(api_formula(text)));
	CHECK(!tau::get(tree).find_top(is<node_t, tau::ref>));
	return tree;
}

void check_fixed_point(const std::string& call, tref expected, bool check_names = false) {
	CAPTURE(call);
	tref tree = expanded(call);
	CHECK(API_VALUE(are_nso_equivalent<node_t>(tree, expected)));
	auto text = API_VALUE(tau_api::apply_all_defs(call));
	if (check_names) CHECK(text.find("rd_") == std::string::npos);
	CHECK(text == tau_api::to_str(tree));
}

// Give every input the same value and read o1.
std::string play_o1(run_t& i, const std::string& input = "") {
	CAPTURE(input);
	std::map<stream_at, std::string> assigned;
	auto inputs = API_VALUE(tau_api::get_inputs_for_step(i));
	for (const auto& at : inputs) assigned[at] = input;
	auto outputs = API_VALUE(tau_api::step(i, assigned, false));
	std::string o1;
	for (const auto& [at, value] : outputs)
		if (at.name == "o1") o1 = value;
	return o1;
}

} // namespace

// get_definition registers a definition, and the decision procedures apply
// it to a formula that calls it, as the REPL does after `rd_t(x) := T.`:
// `sat rd_t(0)` is T there.
TEST_SUITE("Tau API - registered definitions") {

	TEST_CASE_FIXTURE(with_definitions, "valid ranges over the hemis of an inline definition") {
		// Preserving zero is compulsory. Preserving one is optional.
		CHECK(API_VALUE(tau_api::valid("J(x:sbf) := <:r>:hemi<sbf,sbf>(x) = 0. J(0)")));
		CHECK_FALSE(API_VALUE(tau_api::valid("J(x:sbf) := <:r>:hemi<sbf,sbf>(x) = 0. J(1)")));
	}

	TEST_CASE_FIXTURE(with_definitions, "sat unsat and valid apply a registered definition") {
		CHECK(API_VALUE(tau_api::sat("rd_t(0)")));
		CHECK_FALSE(API_VALUE(tau_api::sat("rd_z(1)")));
		CHECK(API_VALUE(tau_api::unsat("rd_z(1)")));
		CHECK(API_VALUE(tau_api::valid("rd_z(0)")));
		CHECK_FALSE(API_VALUE(tau_api::valid("rd_z(1)")));
		CHECK(API_VALUE(tau_api::valid_spec("rd_z(0)")));
	}

	TEST_CASE_FIXTURE(with_definitions, "a registered function and a definition that calls another") {
		CHECK(API_VALUE(tau_api::sat("rd_f(0) = 1")));
		CHECK_FALSE(API_VALUE(tau_api::sat("rd_f(1) = 1")));
		CHECK_FALSE(API_VALUE(tau_api::sat("rd_c(1)")));
		CHECK(API_VALUE(tau_api::valid("rd_c(0)")));
	}

	TEST_CASE_FIXTURE(with_definitions, "realizable and unrealizable apply a registered definition") {
		CHECK(API_VALUE(tau_api::realizable("rd_t(0)")));
		CHECK(API_VALUE(tau_api::unrealizable("rd_z(1)")));
		CHECK(API_VALUE(tau_api::realizable("always rd_eq(o1[t], i1[t])")));
		// The copy cannot stay at zero for every input.
		CHECK_FALSE(API_VALUE(tau_api::realizable(
			"always rd_eq(o1[t], i1[t]) && always o1[t] = 0")));
	}

	TEST_CASE_FIXTURE(with_definitions, "the tref and htref overloads apply a registered definition") {
		tref fm = api_formula("rd_z(1)");
		CHECK_FALSE(API_VALUE(tau_api::sat(fm)));
		CHECK_FALSE(API_VALUE(tau_api::valid(fm)));
		CHECK_FALSE(API_VALUE(tau_api::realizable(fm)));
		auto h = API_VALUE(tau_api::geth_formula("rd_t(0)"));
		CHECK(API_VALUE(tau_api::sat(h)));
	}

	// A spec's own definition may call a registered one, and is kept over
	// a registered one of its head.
	TEST_CASE_FIXTURE(with_definitions, "a spec calls a registered definition") {
		CHECK_FALSE(API_VALUE(tau_api::sat("rd_o(x) := rd_z(x). rd_o(1).")));
		CHECK(API_VALUE(tau_api::sat("rd_z(x) := T. rd_z(1).")));
		CHECK(API_VALUE(tau_api::unsat_core("rd_z(1).", false)).size() == 1);
	}

	// A formula with a trailing '.' is read as a spec, and the formula
	// reading is reported as a rejected candidate under a scope of its own,
	// closed before the spec is decided.
	TEST_CASE_FIXTURE(with_definitions, "a call with a trailing dot is decided and its report prints") {
		using decision = result<bool> (*)(const std::string&);
		auto decided = [](decision ask, const char* text, bool expected) {
			CAPTURE(text);
			CAPTURE(expected);
			auto r = ask(text);
			INFO(api_report(r.report()));
			CHECK(no_open_scope(r.report()));
			REQUIRE(r.has_value());
			CHECK(r.value() == expected);
		};
		decided(tau_api::sat, "rd_t(0).", true);
		decided(tau_api::sat, "rd_z(1).", false);
		decided(tau_api::realizable, "rd_z(1).", false);
	}

	using formula_form = result<std::string> (*)(const std::string&);
	const std::pair<const char*, formula_form> forms[] = {
		{ "dnf", &tau_api::dnf }, { "cnf", &tau_api::cnf },
		{ "nnf", &tau_api::nnf }, { "mnf", &tau_api::mnf },
		{ "pnf", &tau_api::pnf } };

	TEST_CASE_FIXTURE(registry_guard, "an unused argument must call a head of the right arity") {
		const std::set<std::string> defs{ "rd_first(x,y) := x", "rd_ignore(x) := 1" };
		const std::string bad = "x:sbf = rd_ignore(rd_first(1))";
		const std::string good = "x:sbf = rd_ignore(rd_first(1,0))";
		CHECK_REFUSED(tau_api::apply_defs(defs, bad), code::not_found);
		CHECK(tau_api::apply_defs(defs, good).has_value());
		for (const auto& def : defs) api_definition(def);
		for (const auto& [name, form] : forms) {
			CAPTURE(name);
			CHECK_REFUSED(form(bad), code::not_found);
			CHECK(form(good).has_value());
		}
		CHECK_REFUSED(tau_api::boole_normal_form(bad), code::not_found);
		CHECK_REFUSED(tau_api::onf(bad, "x"), code::not_found);
		CHECK_REFUSED(tau_api::apply_all_defs(bad), code::not_found);
		CHECK_REFUSED(tau_api::normalize_formula(bad), code::not_found);
		CHECK_REFUSED(tau_api::normalize_term("rd_ignore(rd_first(1))"), code::not_found);
		CHECK_REFUSED(tau_api::eliminate_quantifiers(bad), code::not_found);
		CHECK_REFUSED(tau_api::solve(bad), code::not_found);
		CHECK_REFUSED(tau_api::lgrs(bad), code::not_found);
	}

	// The REPL gives F for `dnf rd_z(1)`, `cnf`, `nnf`, `mnf` and `pnf` alike,
	// and x = 0 for each of them on rd_z(x).
	TEST_CASE_FIXTURE(with_definitions, "the normal forms apply a registered definition") {
		for (const auto& [name, form] : forms) {
			CAPTURE(name);
			CHECK(API_VALUE(form("rd_z(1)")) == "F");
			CHECK(API_VALUE(form("rd_z(x)")) == "x = 0");
		}
	}

	// The REPL has no command of its own for the Boole normal form; its
	// `normalize rd_z(1)` is F.
	TEST_CASE_FIXTURE(with_definitions, "boole_normal_form applies a registered definition") {
		CHECK(API_VALUE(tau_api::boole_normal_form("rd_z(1)")) == "F");
	}

	// As the REPL's `normalize rd_z(1)` and `normalize rd_z(x)`.
	TEST_CASE_FIXTURE(with_definitions, "normalize_formula applies a registered definition") {
		CHECK(API_VALUE(tau_api::normalize_formula("rd_z(1)")) == "F");
		CHECK(API_VALUE(tau_api::normalize_formula("rd_z(x)")) == "x = 0");
	}

	// The REPL's `solve rd_z(x)` and `lgrs rd_z(x)` give x := { F }:tau,
	// which the string API renders F.
	TEST_CASE_FIXTURE(with_definitions, "solve and lgrs apply a registered definition") {
		const std::map<std::string, std::string> zero{ { "x", "F" } };
		CHECK(API_VALUE(tau_api::solve("rd_z(x)")) == zero);
		CHECK(API_VALUE(tau_api::lgrs("rd_z(x)")) == zero);
	}

	// Read as a term. After `rd_f(x) := x'.` the REPL gives 1 for
	// `dnf rd_f(0) | 0` and `normalize rd_f(0)`, and y'z for
	// `dnf rd_f(y) & z`, and `cnf`, `nnf`, `mnf` and `normalize` alike.
	TEST_CASE_FIXTURE(with_definitions, "the term normal forms apply a registered function") {
		using term_form = result<tref> (*)(tref);
		const std::pair<const char*, term_form> forms[] = {
			{ "dnf", &tau_api::dnf }, { "cnf", &tau_api::cnf },
			{ "nnf", &tau_api::nnf }, { "mnf", &tau_api::mnf },
			{ "normalize_term", &tau_api::normalize_term } };
		tref zero = api_term("rd_f(0)"), yz = api_term("rd_f(y) & z");
		for (const auto& [name, form] : forms) {
			CAPTURE(name);
			CHECK(matches_bf_mod_and_or(API_VALUE(form(zero)), "1"));
			CHECK(matches_bf_mod_and_or(API_VALUE(form(yz)), "y'z"));
		}
		CHECK(API_VALUE(tau_api::normalize_term("rd_f(0)")) == "1");
	}

	// The REPL has no command of its own for the Boole normal form; its
	// `normalize rd_f(0)` is 1.
	TEST_CASE_FIXTURE(with_definitions, "boole_normal_form applies a registered function") {
		tref one = API_VALUE(tau_api::boole_normal_form(api_term("rd_f(0)")));
		CHECK(matches_bf_mod_and_or(one, "1"));
	}

	// After `rd_z(x) := x = 0.` the REPL's `run always o1[t] = 0 &&
	// rd_z(0).` writes o1[0] := F. After `rd_eq(x, y) := x = y.` its
	// `run always rd_eq(o1[t], i1[t]).` writes T, then F, for the inputs T,
	// then F.
	TEST_CASE_FIXTURE(with_definitions, "get_interpreter applies a registered definition") {
		auto z = built("always o1[t] = 0 && rd_z(0).");
		CHECK(play_o1(z) == "F");
		auto copy = built("always rd_eq(o1[t], i1[t]).");
		CHECK(play_o1(copy, "T.") == "T");
		CHECK(play_o1(copy, "F.") == "F");
	}

	// The REPL's run adds its definitions to a tau_spec, with the main
	// formula, as a tau_spec built with add() here.
	TEST_CASE_FIXTURE(with_definitions, "each get_interpreter overload applies a registered definition") {
		const char* text = "always rd_eq(o1[t], i1[t]).";
		tau_spec<node_t> parsed;
		REQUIRE(parsed.parse(text));
		auto as_written = API_VALUE(tau_api::get_spec_as_written(text));
		tau_spec<node_t> added;
		REQUIRE(added.add(as_written));
		auto tree = API_VALUE(tau_api::get_spec(text));
		std::vector<std::pair<const char*, result<interpreter<node_t>>>> built;
		built.emplace_back("parsed tau_spec", tau_api::get_interpreter(parsed));
		built.emplace_back("added tau_spec", tau_api::get_interpreter(added));
		built.emplace_back("tref", tau_api::get_interpreter(tree));
		for (auto& [name, i] : built) {
			CAPTURE(name);
			INFO(api_report(i.report()));
			REQUIRE(i.has_value());
			CHECK(play_o1(i.value(), "T.") == "T");
			CHECK(play_o1(i.value(), "F.") == "F");
		}
	}

	TEST_CASE_FIXTURE(registry_guard, "an added main calls a parsed definition") {
		for (bool chain : { false, true }) for (bool open : { false, true }) {
			CAPTURE(chain);
			CAPTURE(open);
			tau_api::reset_definitions();
			tau_spec<node_t> spec;
			if (!chain) {
				REQUIRE(spec.add(api_formula("f(0) = 0")));
				REQUIRE(spec.parse(open ? "f(x) := x & y." : "f(x) := x."));
			} else {
				api_definition(open ? "h(x) := x & y" : "h(x) := x");
				tref added = API_VALUE(tau_api::get_spec_as_written(
					"g(x) := f(x)'. always o1[t] = g(0)."));
				REQUIRE(spec.add(added));
				REQUIRE(spec.parse("f(x) := h(x)'."));
			}
			auto i = tau_api::get_interpreter(spec);
			INFO(api_report(i.report()));
			if (open) {
				CHECK_FALSE(i.has_value());
				CHECK(api_report(i.report()).find("y is a free variable")
					!= std::string::npos);
			} else {
				REQUIRE(i.has_value());
				if (chain) CHECK(play_o1(i.value()) == "F");
			}
		}
	}

	TEST_CASE_FIXTURE(registry_guard, "only the definition that applies can contribute a free name") {
		for (bool open : { false, true }) {
			CAPTURE(open);
			tau_api::reset_definitions();
			api_definition(open ? "f(x) := x" : "f(x) := x & y");
			auto i = tau_api::get_interpreter(open
				? "f(x) := x & y. always o1[t] = f(0)."
				: "f(x) := x. always o1[t] = f(0).");
			INFO(api_report(i.report()));
			if (open) {
				CHECK_FALSE(i.has_value());
				CHECK(api_report(i.report()).find("y is a free variable")
					!= std::string::npos);
			} else {
				REQUIRE(i.has_value());
				CHECK(play_o1(i.value()) == "F");
			}
		}
	}

	// tau_spec::add keeps the definitions of a specification apart from its
	// main formula: an interpreter of it runs with them, as one of the text
	// does, and names a free variable of either.
	TEST_CASE_FIXTURE(registry_guard, "a specification given with add runs with its own definitions") {
		struct example { const char *text, *one, *zero, *error; };
		const example cases[] = {
			{ "ow_n(x) := x'. always o1[t] = ow_n(i1[t]).", "F", "T", nullptr },
			{ "ow_n(x) := x'. ow_m(x) := ow_n(ow_n(x)). "
				"always o1[t] = ow_m(i1[t]).", "T", "F", nullptr },
			{ "ow_e(x, y) := x = y. always ow_e(o1[t], i1[t]).", "T", "F", nullptr },
			{ "ow_s(t) := o1[t] = i1[t]'. always ow_s(t).", "F", "T", nullptr },
			{ "ow_f(x) := x & y. always o1[t] = ow_f(i1[t]).", nullptr, nullptr, "y is a free" },
			{ "ow_n(x) := x'. always o1[t] = ow_n(y).", nullptr, nullptr, "y is a free" },
			{ "ow_n(x) := x'. always o1[t] = ow_g(i1[t]).", nullptr, nullptr, "Define ow_g" } };
		for (const auto& [text, one, zero, error] : cases) {
			CAPTURE(text);
			auto written = API_VALUE(tau_api::get_spec_as_written(text));
			tau_spec<node_t> added, parsed;
			REQUIRE(added.add(written));
			REQUIRE(parsed.parse(text));
			for (auto* spec : { &parsed, &added }) {
				CAPTURE(spec == &added);
				auto i = tau_api::get_interpreter(*spec);
				INFO(api_report(i.report()));
				if (error) {
					CAPTURE(error);
					CHECK_FALSE(i.has_value());
					CHECK(api_report(i.report()).find(error) != std::string::npos);
				} else {
					CHECK(i.has_value());
					if (!i.has_value()) continue;
					CHECK(play_o1(i.value(), "T.") == one);
					CHECK(play_o1(i.value(), "F.") == zero);
				}
			}
		}
	}

	// An interpreter runs the definitions registered when it is built. The
	// REPL's `rd_z(x) := x = 0.`, `run 1 steps always rd_z(o1[t]).`,
	// `rd_z(x) := x = 1.` and `run 1 steps` write F at both steps.
	TEST_CASE_FIXTURE(with_definitions, "an interpreter keeps the definitions it was built with") {
		auto i = built("always rd_z(o1[t]).");
		api_definition("rd_z(x) := x = 1");
		CHECK(play_o1(i) == "F");
		CHECK(play_o1(i) == "F");
	}

	// A revision reads the definitions the interpreter was built with too:
	// rd_z(o1[t]) is o1[t] = 0 there, which replaces o1[t] = 1, as the
	// REPL's run of `u[t] = i1[t] && o1[t] = 1` writes F from the step
	// after the input o1[t] = 0.
	TEST_CASE_FIXTURE(with_definitions, "a revision applies the definitions the interpreter was built with") {
		auto i = built("always o1[t] = 1.");
		api_definition("rd_z(x) := x = 1");
		check_revision(i, "always rd_z(o1[t]:tau)", check_accepted);
		CHECK(play_o1(i) == "F");
	}

	// The first step needs r(1) = 0 at each run of these rules, and the
	// revision r(1) = 1. A run keeps the operator that it chose, so the
	// revision is declined and the run goes on.
	TEST_CASE_FIXTURE(registry_guard, "a call of a definition in a revision reads the operator that the run chose") {
		api_definition("rd_all(x:sbf) := <:r>:hemi<sbf,sbf>(x) = 1");
		auto i = built("always (o1[t]:sbf = 1 && <:r>:hemi<sbf,sbf>(o1[t]:sbf | {p}:sbf) = 0"
			" && o2[t]:bv[1] = 1 && u[t] = 0:tau).");
		played(i, {});
		REQUIRE(i.time_point == 1);
		const auto revision = tau_api::spec_revision(i);
		check_revision(i, "rd_all(1) && (always o2[t]:bv[1] = 0).",
			[](const result<bool>& answer) {
				REQUIRE(answer.has_value());
				CHECK_FALSE(answer.value());
			});
		CHECK(tau_api::spec_revision(i) == revision);
	}

	TEST_CASE_FIXTURE(registry_guard, "a revision checks even an unused argument against the heads of its run") {
		api_definition("rd_first(x,y) := x");
		api_definition("rd_ignore(x) := 1");
		auto i = built("always o1[t]:tau = 0.");
		tau_api::reset_definitions();
		api_definition("rd_first(x) := x");
		check_revision(i, "always o1[t]:tau = rd_ignore(rd_first(1))",
			[](const result<bool>& answer) {
				CHECK_REFUSED(answer, code::not_found);
				CHECK(api_report(answer.report()).find("takes 2 argument") != std::string::npos);
			});
		check_revision(i, "always o1[t]:tau = rd_ignore(rd_first(1,0))", check_accepted);
	}

	// A revision is checked for free variables with the definitions it is
	// applied with: a body registered later with the free variable y
	// refuses nothing, and the body the interpreter keeps with y refuses
	// the revision although the body registered later is closed. The
	// REPL's run of `always o1[t] = rd_f(0)` writes T after
	// `rd_f(x) := x'.` and is refused after `rd_f(x) := x & y.`: y is a
	// free variable.
	TEST_CASE_FIXTURE(with_definitions, "a revision is checked with the definitions the interpreter was built with") {
		api_definition("rd_g(x) := x & y");
		auto i = built("always o1[t] = 0.");
		api_definition("rd_f(x) := x & y");
		api_definition("rd_g(x) := x");

		check_revision(i, "always o1[t]:tau = rd_f(0)", check_accepted);
		CHECK(play_o1(i) == "T");
		check_open_revision(i, "always o1[t]:tau = rd_g(1)", "y", api_report);
		CHECK(play_o1(i) == "T");
	}

	// The value of a tau input applies the definitions the interpreter was
	// built with, as a revision does. The REPL's `rd_z(x) := x = 0.`, then
	// `run 2 steps always (u[t] = i1[t] && o1[t] = 1).` with the inputs
	// `always rd_z(o1[t]).` and `F.` writes T, then F, as it does with the
	// input `always o1[t] = 0.` (the control). The input was refused as an
	// open formula.
	TEST_CASE_FIXTURE(registry_guard, "a tau input applies the definitions the interpreter was built with") {
		for (const char* input : { "always rd_z(o1[t]).", "always o1[t] = 0." }) {
			CAPTURE(input);
			tau_api::reset_definitions();
			register_definitions();
			auto i = built("always (u[t] = i1[t] && o1[t] = 1).");
			api_definition("rd_z(x) := x = 1");
			CHECK(play_o1(i, input) == "T");
			CHECK(play_o1(i, "F.") == "F");
		}
	}

	// simplify, anti_prenex and the syntactic simplifications apply no
	// definition, as the REPL keeps `rd_z(1)` and `rd_f(0)` as written. The
	// call they give back is one apply_all_defs still applies a registered
	// definition to: F for rd_z(1) and 1 for rd_f(0), as the REPL's
	// `normalize rd_z(1)` and `normalize rd_f(0)`.
	TEST_CASE_FIXTURE(with_definitions, "a registered call comes back from simplify as it was called") {
		using pass = result<tref> (*)(tref);
		const pass simplify = [](tref x) { return tau_api::simplify(x); };
		auto after = [](tref tree, pass p) {
			tref kept = API_VALUE(p(tree));
			CHECK(tau::get(kept).find_top(is<node_t, tau::ref>));
			return API_VALUE(tau_api::apply_all_defs(kept));
		};
		tref z = api_formula("rd_z(1)");
		const std::pair<const char*, pass> formulas[] = {
			{ "simplify", simplify }, { "anti_prenex", &tau_api::anti_prenex },
			{ "syntactic_formula_simplification", &tau_api::syntactic_formula_simplification } };
		for (auto [name, p] : formulas) {
			CAPTURE(name);
			CHECK(tau::get(after(z, p)).equals_F());
		}
		tref f = api_term("rd_f(0)");
		const std::pair<const char*, pass> terms[] = {
			{ "simplify", simplify },
			{ "syntactic_term_simplification", &tau_api::syntactic_term_simplification } };
		for (auto [name, p] : terms) {
			CAPTURE(name);
			tref a = after(f, p);
			CHECK(!tau::get(a).find_top(is<node_t, tau::ref>));
			CHECK(tau::get(a).to_str() == "1");
		}
	}

	// apply_all_defs and apply_defs type a call against the head of the
	// definition it calls, as simplify does: a call whose argument is
	// typed matches a head get_definition stored untyped, and is expanded
	// as the REPL expands it, never left as it was called. The definitions
	// are registered anew for each type: one has one type.
	TEST_CASE_FIXTURE(registry_guard, "a call with a typed argument is expanded by apply_all_defs") {
		for (const char* type : { "tau", "sbf" }) {
			CAPTURE(type);
			tau_api::reset_definitions();
			register_definitions();
			const std::string z = std::string("z:") + type;
			const std::string call = "rd_f(" + z + ") = 0";
			CHECK(tau::get(expanded(call)).to_str() == "z' = 0");
			CHECK(tau::get(expanded("rd_z(" + z + ")")).to_str() == "z = 0");
			CHECK(API_VALUE(tau_api::apply_all_defs(call)) == "z' = 0");
			CHECK(API_VALUE(tau_api::apply_def("rd_g(x) := x'",
				"rd_g(" + z + ") = 0")) == "z' = 0");
		}
	}

	// A call whose argument is typed other than the typed parameter of
	// its definition is a type error, as the REPL refuses it, and so is
	// an expansion that gives a parameter arguments of two types; the
	// agreeing call is expanded.
	TEST_CASE_FIXTURE(with_definitions, "a call its definition's parameter types refuse is a type error") {
		api_definition("rd_s(x:sbf) := x = 0");
		tref a = API_VALUE(tau_api::apply_all_defs(api_formula("rd_s(z:sbf)")));
		CHECK(tau::get(a).to_str() == "z = 0");
		CHECK_TYPE_ERROR(tau_api::apply_all_defs(api_formula("rd_s(z:tau)")));

		// Supply the definition directly instead of registering it.
		tref def = parse_or_fail("rd_h(x:sbf) := x = 0",
			get_options<node_t>(tau::rec_relation, true));
		CHECK_TYPE_ERROR(tau_api::apply_defs(subtree_set<node_t>{ def },
			api_formula("rd_h(z:tau)")));
		CHECK_TYPE_ERROR(tau_api::apply_all_defs(api_formula("rd_eq(z:tau, w:sbf)")));
	}

	// A call a definition's body makes with the argument of a typed call
	// (rd_c(x) := rd_z(x) called as rd_c(z:sbf)) is typed against its own
	// head and expanded too, never left as rd_z(z:sbf); one that the
	// typed parameter of its definition refuses is a type error.
	TEST_CASE_FIXTURE(registry_guard, "a call an expansion brings in is typed and expanded") {
		for (const char* type : { "tau", "sbf" }) {
			CAPTURE(type);
			tau_api::reset_definitions();
			register_definitions();
			const std::string z = std::string("z:") + type;
			const std::string call = "rd_c(" + z + ")";
			CHECK(tau::get(expanded(call)).to_str() == "z = 0");
			CHECK(API_VALUE(tau_api::apply_all_defs(call)) == "z = 0");
			CHECK(API_VALUE(tau_api::apply_defs(std::set<std::string>{
				"rd_n(x) := rd_m(x) = 0", "rd_m(x) := x'" },
				"rd_n(" + z + ")")) == "z' = 0");
		}
		api_definition("rd_s(x:sbf) := x = 0");
		api_definition("rd_cs(x) := rd_s(x)");
		tref a = API_VALUE(tau_api::apply_all_defs(api_formula("rd_cs(z:sbf)")));
		CHECK(tau::get(a).to_str() == "z = 0");
		check_ill_typed_call("rd_cs(z:tau)");
	}

	// A definition read raw keeps its parameter's annotation as written,
	// untyped; the call is still typed against it, and refused by it, as
	// the REPL refuses rd_r(z:tau) after rd_r(x:sbf) := x = 0.
	TEST_CASE_FIXTURE(registry_guard, "a raw definition's annotated parameter refuses a call") {
		api_definition("rd_r(x:sbf) := x = 0", false);
		tref a = API_VALUE(tau_api::apply_all_defs(api_formula("rd_r(z:sbf)")));
		CHECK(tau::get(a).to_str() == "z = 0");
		check_ill_typed_call("rd_r(z:tau)");
	}

	// A bare family parameter (x:bv) takes an argument of a width of the
	// family (bv[8]), as inference unifies the two: the call is expanded,
	// never refused as a type error. A width of another family is refused.
	TEST_CASE_FIXTURE(registry_guard, "a bare family parameter takes an argument of a width of it") {
		auto def = tau_api::get_definition("rd_b(x:bv) := x = 0");
		INFO(api_report(def.report()));
		// a bare family a definition cannot complete is refused when
		// it is registered, and no call then reaches it
		if (!def.has_value()) {
			CHECK(report_has_code(def.report(), code::type_error));
			return;
		}
		auto a = tau_api::apply_all_defs(api_formula("rd_b(z:bv[8])"));
		INFO(api_report(a.report()));
		CHECK(!report_has_code(a.report(), code::type_error));
		REQUIRE(a.has_value());
		CHECK(!tau::get(a.value()).find_top(is<node_t, tau::ref>));
		// the expansion is typed with the width, as the REPL types the
		// definition with the call: no node of it keeps the bare family
		tref x = tau::get(def.value()).find_top(is<node_t, tau::variable>);
		tref z = tau::get(a.value()).find_top(is<node_t, tau::variable>);
		REQUIRE(x);
		REQUIRE(z);
		const size_t bare = tau::get(x).get_ba_type();
		if (bare != tau::get(z).get_ba_type())
			CHECK(!tau::get(a.value()).find_top([bare](tref n) {
				return tau::get(n).get_ba_type() == bare; }));
		check_ill_typed_call("rd_b(z:sbf)");
	}

	// The steps of rd_fp are T, F, F, T, T, ..., whatever its argument, so
	// its fixed point is T. One that folds, as {a|a'} to 1, names the same
	// value: the enumeration must not take the folding for a step.
	TEST_CASE_FIXTURE(registry_guard, "a fixed point call at an argument that folds") {
		for (const char* rule : { "rd_fp[0](x:sbf) := T",
			"rd_fp[1](x:sbf) := F",
			"rd_fp[n](x:sbf) := rd_fp[n-1](x) || !rd_fp[n-2](x)" })
				api_definition(rule);
		for (const char* call : { "rd_fp({a}:sbf)", "rd_fp({a|a'}:sbf)",
			"rd_fp({a&a'}:sbf)", "all x:sbf rd_fp(x | x')" })
		{
			CAPTURE(call);
			CHECK(API_VALUE(tau_api::valid(call)));
		}
	}

	// A recursive definition expands a level a round, each level's call
	// typed against the head again: no count of the definitions bounds
	// the rounds, and f[10](z:sbf) is expanded to z = 0, as the REPL
	// expands it, never refused. A formula that is read gives it its type, so
	// it is stated anew for the second one.
	TEST_CASE_FIXTURE(registry_guard, "a recursive definition is expanded at every level") {
		for (const char* type : { "sbf", "tau" }) {
			CAPTURE(type);
			tau_api::reset_definitions();
			api_definition("rd_rec[0](x) := x = 0");
			api_definition("rd_rec[n](x) := rd_rec[n-1](x)");
			const std::string call =
				std::string("rd_rec[10](z:") + type + ")";
			CHECK(tau::get(expanded(call)).to_str() == "z = 0");
			CHECK(API_VALUE(tau_api::apply_all_defs(call)) == "z = 0");
			CHECK(API_VALUE(tau_api::apply_defs(std::set<std::string>{
				"rd_drec[0](x) := x = 0", "rd_drec[n](x) := rd_drec[n-1](x)" },
				std::string("rd_drec[10](z:") + type + ")")) == "z = 0");
		}
	}

	// A fixed point call with a typed argument (rd_g(z:sbf)) unfolds
	// rd_g[i-1](z:sbf) inside the fixed point calculation, where its calls
	// are never typed again: the definitions are typed with the argument's
	// type before they are applied, so the calls the expansion makes match
	// them, and the fixed point is z = 0, as the REPL's `normalize
	// rd_g(z:sbf)` gives it, never "a call remains". A recurrence
	// whose steps differ (F, then z = 0) reaches the same fixed point.
	TEST_CASE_FIXTURE(registry_guard, "a fixed point call with a typed argument is calculated") {
		for (const char* type : { "sbf", "tau" }) {
			CAPTURE(type);
			tau_api::reset_definitions();
			api_definition("rd_g[0](x) := x = 0");
			api_definition("rd_g[n](x) := rd_g[n-1](x)");
			api_definition("rd_k[0](x) := F");
			api_definition("rd_k[n](x) := rd_k[n-1](x) || x = 0");
			const std::string z = std::string("z:") + type;
			tref zero = api_formula(z + " = 0");
			for (const char* name : { "rd_g", "rd_k" })
				check_fixed_point(std::string(name) + "(" + z + ")", zero, true);
			// the definitions given to apply_defs, not registered
			const std::set<std::string> given{
				"rd_dg[0](x) := x = 0",
				"rd_dg[n](x) := rd_dg[n-1](x)" };
			const std::string call = "rd_dg(" + z + ")";
			auto d = API_VALUE(tau_api::apply_defs(given, call));
			CHECK(d.find("rd_") == std::string::npos);
			subtree_set<node_t> defs;
			for (const auto& text : given)
				defs.insert(parse_or_fail(text, get_options<node_t>(tau::rec_relation, true)));
			tref dt = API_VALUE(tau_api::apply_defs(defs, api_formula(call)));
			CHECK(!tau::get(dt).find_top(is<node_t, tau::ref>));
			CHECK(API_VALUE(are_nso_equivalent<node_t>(dt, zero)));
			CHECK(d == tau_api::to_str(dt));
		}
	}

	// A fixed point call whose argument the typed parameter of its
	// definition refuses stays a type error, as the REPL refuses
	// `normalize rd_gs(z:tau)` after rd_gs[0](x:sbf) := x = 0.
	TEST_CASE_FIXTURE(registry_guard, "a fixed point call its parameter types refuse is a type error") {
		api_definition("rd_gs[0](x:sbf) := x = 0");
		api_definition("rd_gs[n](x:sbf) := rd_gs[n-1](x)");
		expanded("rd_gs(z:sbf)");
		check_ill_typed_call("rd_gs(z:tau)");
		CHECK_TYPE_ERROR(tau_api::apply_all_defs(std::string("rd_gs(z:tau)")));
		CHECK_TYPE_ERROR(tau_api::apply_defs(std::set<std::string>{
			"rd_dgs[0](x:sbf) := x = 0",
			"rd_dgs[n](x:sbf) := rd_dgs[n-1](x)" }, "rd_dgs(z:tau)"));
	}

	// Everything is hard-typed: a definition has one type, as at the prompt.
	// One whose text gives none takes it from its calls, and two calls at two
	// types are refused, in one formula and in two, with both of them named. A
	// function and a predicate, with an index and without one, are alike.
	TEST_CASE_FIXTURE(registry_guard, "calls of one definition at two types are refused") {
		auto registered = [] {
			tau_api::reset_definitions();
			for (const char* text : { "rd_g[0](x) := x = 0",
				"rd_g[n](x) := rd_g[n-1](x)", "rd_h(x) := x = 0",
				"rd_u(x) := x'" })
					api_definition(text);
		};
		// each call at sbf and at tau, and what the first one is
		struct two_calls { std::string one, other, first; };
		const std::vector<two_calls> cases{
			{ "rd_h(w:sbf)", "rd_h(v:tau)", "w:sbf = 0" },
			{ "rd_g(w:sbf)", "rd_g(v:tau)", "w:sbf = 0" },
			{ "rd_u(w:sbf) = 0", "rd_u(v:tau) = 0", "w:sbf = 1" } };
		for (const auto& [one, other, first] : cases) {
			CAPTURE(one);
			const std::string name = one.substr(0, one.find('('));
			registered();
			check_ill_typed_call(one + " && " + other);
			// a formula that is refused gives no type
			CHECK(tau_api::apply_all_defs(other).has_value());
			registered();
			tref a = API_VALUE(tau_api::apply_all_defs(api_formula(one)));
			CHECK(API_VALUE(are_nso_equivalent<node_t>(a, api_formula(first))));
			// the type stays with the definition
			check_ill_typed_call(other);
			auto second = tau_api::apply_all_defs(other);
			CHECK(!second.has_value());
			const std::string says = api_report(second.report());
			CAPTURE(says);
			CHECK(says.find(name + "(w") != std::string::npos);
			CHECK(says.find(name + "(v") != std::string::npos);
			// and a definition stated anew starts afresh
			registered();
			CHECK(tau_api::apply_all_defs(other).has_value());
		}
		// definitions given to apply_defs, not registered: one text each time
		const std::set<std::string> given{
			"rd_dg[0](x) := x = 0", "rd_dg[n](x) := rd_dg[n-1](x)" };
		CHECK_TYPE_ERROR(tau_api::apply_defs(given, "rd_dg(z:sbf) && rd_dg(w:tau)"));
		CHECK(tau_api::apply_defs(given, "rd_dg(z:sbf)").has_value());
		CHECK(tau_api::apply_defs(given, "rd_dg(w:tau)").has_value());
	}

	// What is refused gives no type, also a call that is refused after its text is
	// typed: here for the free variable.
	TEST_CASE_FIXTURE(registry_guard, "a call of the library that is refused gives a definition no type") {
		api_definition("rd_f(x) := x");
		CHECK(!tau_api::valid("rd_f(w:sbf) = w").has_value());
		CHECK(API_VALUE(tau_api::valid("all w:bv[4] rd_f(w) = w")));
	}

	// A definition that a text states is one of its own, also where a registered one is the
	// same word for word: neither gives the other a type.
	TEST_CASE_FIXTURE(registry_guard, "a text that states a registered definition has one of its own") {
		const std::string own = "rd_f(x) := x. all v:sbf rd_f(v) = v",
			registered = "all w:bv[4] rd_f(w) = w";
		for (const auto& texts : { std::pair{ own, registered },
			std::pair{ registered, own } })
		{
			tau_api::reset_definitions();
			api_definition("rd_f(x) := x");
			for (const std::string& text : { texts.first, texts.second }) {
				CAPTURE(text);
				CHECK(API_VALUE(tau_api::valid(text)));
			}
		}
		// a call of the registered one gives it the type
		CHECK(!tau_api::valid("all v:tau rd_f(v) = v").has_value());
	}

	// The witness for a is its complement. The call gives both variables
	// their algebra, which the definition keeps for the next call.
	TEST_CASE_FIXTURE(registry_guard, "a registered parameter and its witness take the type of the call") {
		api_definition("rd_p(x) := ex y y = x'");
		CHECK(API_VALUE(tau_api::valid("all a:sbf rd_p(a)")));
		auto other = tau_api::valid("all b:bv[4] rd_p(b)");
		CHECK(!other.has_value());
		const auto message = api_report(other.report());
		CAPTURE(message);
		CHECK(message.find("the type sbf") != std::string::npos);
		CHECK(message.find("the type bv[4]") != std::string::npos);
	}

	// A quantified variable of the name of a parameter is no occurrence of
	// it: the definition typed with the argument of its call leaves the
	// binder's variable its own type. For rd_qe(z:tau, w:sbf), ex x x = w is T.
	// For rd_qa, all x x != w is F. Both give z = 0. Retyped with
	// the parameter, the bound x would be a tau equated with an sbf, and
	// the fixed point would not be calculated.
	TEST_CASE_FIXTURE(registry_guard, "a quantified variable of a parameter's name keeps its type") {
		api_definition("rd_qe[0](x, y) := x = 0 && (ex x x = y:sbf)");
		api_definition("rd_qe[n](x, y) := rd_qe[n-1](x, y)");
		api_definition("rd_qa[0](x, y) := x = 0 || (all x x != y:sbf)");
		api_definition("rd_qa[n](x, y) := rd_qa[n-1](x, y)");
		tref zero = api_formula("z:tau = 0");
		for (const char* name : { "rd_qe", "rd_qa" })
			check_fixed_point(std::string(name) + "(z:tau, w:sbf)", zero);
	}

	// A fixed point definition whose rules mix an annotated and an untyped
	// parameter (rd_m[0](x:sbf) := x = 0, rd_m[n](x) := rd_m[n-1](x)) is
	// read for rd_m(z:sbf), whose argument has the annotation's type, and
	// its fixed point is z = 0, never "a call remains".
	TEST_CASE_FIXTURE(registry_guard, "a fixed point call of rules with a mixed parameter is calculated") {
		api_definition("rd_m[0](x:sbf) := x = 0");
		api_definition("rd_m[n](x) := rd_m[n-1](x)");
		check_fixed_point("rd_m(z:sbf)", api_formula("z:sbf = 0"));
	}

	// A definition whose body has a free variable other than its
	// parameters (rd_f(x) := x = y), and one that calls it
	// (rd_fc(x) := rd_f(x)), have one type as any other: rd_f(z:sbf) and
	// rd_f(w:tau) in one formula are a type error, and a single call expands.
	TEST_CASE_FIXTURE(registry_guard, "a definition with a free variable besides its parameters has one type") {
		api_definition("rd_f(x) := x = y");
		api_definition("rd_fc(x) := rd_f(x)");
		for (const char* text : { "rd_f(z:sbf) && rd_f(w:tau)",
			"rd_fc(z:sbf) && rd_fc(w:tau)" })
		{
			CAPTURE(text);
			check_ill_typed_call(text);
			auto s = tau_api::apply_all_defs(std::string(text));
			CHECK(!s.has_value());
			REQUIRE(no_open_scope(s.report()));
			CHECK(api_report(s.report()).find('#') == std::string::npos);
		}
		for (const char* text : { "rd_f(z:sbf)", "rd_fc(z:sbf)" }) {
			CAPTURE(text);
			CHECK(tau_api::to_str(expanded(text)).find('#') == std::string::npos);
		}
	}

	// A definition that calls itself comes back to the formula it started
	// from: a cycle, refused as the REPL refuses it, never returned with
	// its call left in it.
	TEST_CASE_FIXTURE(registry_guard, "a definition that calls itself is refused as a cycle") {
		api_definition("rd_l(x) := rd_l(x)");
		auto a = tau_api::apply_all_defs(api_formula("rd_l(z:sbf)"));
		INFO(api_report(a.report()));
		CHECK_FALSE(a.has_value());
	}

	// A call of no definition stays an error, and the error prints.
	TEST_CASE_FIXTURE(registry_guard, "an undefined call is an error that prints") {
		for (const char* text : { "rd_undefined(0)", "rd_undefined(0)." }) {
			CAPTURE(text);
			auto s = tau_api::sat(text);
			CHECK(!s.has_value());
			REQUIRE(no_open_scope(s.report()));
			std::ostringstream os;
			s.report().print(os);
			CHECK(os.str().find("unresolved function or predicate symbol")
				!= std::string::npos);
		}
	}

	// A call that no definition applies to has no meaning, so every route
	// to a decision gives the error sat gives, before it decides anything:
	// a spec with definitions of its own (as the Python binding passes
	// one), a running spec's revision, the preferences of a spec. Through
	// the LTL(ABA) pipeline they said instead that the LTL skeleton has no
	// proposition for the call, so realizability could not be decided.
	TEST_CASE_FIXTURE(registry_guard, "an undefined call is the user's error on every route") {
#ifdef TAU_PACK_HAS_BA_BV
		const std::string type = ":bv[8]";
#else
		const std::string type = ":sbf";
#endif
		const std::string defs = "rd_one(x" + type + ") := x = 1. ";
		const std::string ltl = "G (i1[t]" + type
			+ " = 1 -> F rd_undefined(o1[t]" + type + "))";
		const std::string spec = defs + ltl + ".";
		CAPTURE(spec);
		auto refused = [](auto&& res) {
			INFO(api_report(res.report()));
			CHECK(!res.has_value());
			CHECK(report_fails_only_with(res.report(), code::not_found));
			const std::string text = api_report(res.report());
			CHECK(text.find("unresolved function or predicate symbol: no "
				"definition applies to it") != std::string::npos);
			CHECK(text.find("rd_undefined(") != std::string::npos);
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
		auto i = built("always o1[t]" + type + " = 0.");
		for (const std::string& revision : {
			"always rd_undefined(o1[t]" + type + ")", ltl })
			check_revision(i, revision, refused);
		// a call of a definition still decides
		CHECK(API_VALUE(tau_api::sat(defs + "always rd_one(o1[t]" + type + ").")));
	}

	// Over finite traces an argument is a read of the comparison it stands
	// in: `x = x` with o1[t-1] for x is false at step 0, so nothing folds
	// before the calls are expanded.
	TEST_CASE_FIXTURE(registry_guard, "over finite traces a call is expanded before a comparison folds") {
		option_text_guard semantics("ltl-semantics", "finite");
		const std::vector<std::pair<std::string, bool>> asked{
			{ "rd_same(x:sbf) := x = x. G rd_same(o1[t-1]:sbf).", false },
			{ "rd_same(x:sbf) := x = x. G rd_same(o1[t]:sbf).", true },
			{ "rd_unit(x:sbf) := x = 1. G (rd_unit(o1[t]:sbf)"
				" && o2[t-1]:sbf = o2[t-1]:sbf).", false },
			{ "rd_unit(x:sbf) := x = 1. G (rd_unit(o1[t]:sbf)"
				" && o2[t]:sbf = o2[t]:sbf).", true } };
		for (const auto& [spec, expected] : asked) {
			CAPTURE(spec);
			CHECK(API_VALUE(tau_api::sat(spec)) == expected);
			CHECK(API_VALUE(tau_api::realizable(spec)) == expected);
		}
	}

	// A text is read as stated after the registered definitions: of a recurrence and a
	// definition without an index its own one has the calls without an index.
	TEST_CASE_FIXTURE(registry_guard, "the definition of a text has the calls without an index") {
		const std::string plain = "rd_h(x:sbf) := x = 1",
			first = "rd_h[0](x:sbf) := x = 0",
			next = "rd_h[n](x:sbf) := rd_h[n-1](x)";
		auto answers = [](const std::vector<std::string>& registered,
			const std::string& text, bool right)
		{
			CAPTURE(text);
			tau_api::reset_definitions();
			for (const std::string& d : registered)
				api_definition(d);
			CHECK(API_VALUE(tau_api::sat(text)) == right);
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
	TEST_CASE_FIXTURE(registry_guard, "a recurrence takes the place of a registered definition") {
		auto rules_after = [](const char* text) {
			api_definition(text);
			return definitions<node_t>::instance().size();
		};
		CHECK(rules_after("rd_h(x:sbf) := x = 1") == 1);
		CHECK(rules_after("rd_k(x:sbf) := x = 1") == 2);
		CHECK(rules_after("rd_h[0](x:sbf) := x = 0") == 2);
		CHECK(rules_after("rd_h[n](x:sbf) := rd_h[n-1](x)") == 3);
		CHECK(rules_after("rd_h(x:sbf) := x = 1") == 4);
		CHECK(rules_after("rd_h[0](x:sbf) := x = 0") == 3);
	}

	// `x = x` and `x & 0` lose their x when they are simplified. A call can put a read
	// there that no step before the first one has, and the statement depends on it.
	TEST_CASE_FIXTURE(registry_guard, "a registered definition keeps what a call reads before step 0"
		* doctest::skip(!ltlsynt_available())) {
		const std::pair<const char*, const char*> cases[] {
			{ "rd_same(x:sbf) := x = x", "rd_same(o1[t-1]:sbf)" },
			{ "rd_none(x:sbf) := x & 0", "rd_none(o1[t-1]:sbf) = 0" } };
		for (const auto& c : cases) {
			const char* rule = c.first;
			CAPTURE(rule);
			const std::string spec = std::string("always (o2[t]:sbf = 1 && ")
				+ c.second + ")";
			tau_api::reset_definitions();
			// as in a text that states the definition itself
			CAPTURE(spec);
			CHECK_REFUSED(tau_api::sat(std::string(rule) + ". " + spec + "."),
				code::unsupported_operation);
			api_definition(rule);
			CHECK_REFUSED(tau_api::sat(spec), code::unsupported_operation);
			CHECK(!tau_api::get_interpreter(spec + ".").has_value());
			if (auto fm = tau_api::get_formula(spec); fm.has_value())
				CHECK(!tau_api::sat(fm.value()).has_value());
		}
		// every step has its own o1[t]
		api_definition(cases[0].first);
		CHECK(API_VALUE(tau_api::sat("always (o2[t]:sbf = 1 && rd_same(o1[t]:sbf))")));
	}

	// README, `tau` as the default type: a variable passed as an argument needs its own type
	// or one from its context, and p(a) after p(x : sbf) is refused.
	TEST_CASE_FIXTURE(registry_guard, "a call is typed alike with a definition of the text and a registered one"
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
			CAPTURE(rule);
			CAPTURE(text);
			tau_api::reset_definitions();
			CHECK(API_VALUE(tau_api::sat(definition + ". " + text + ".")));
			api_definition(rule);
			auto kept = tau_api::sat(text);
			INFO("registered: " << api_report(kept.report()));
			CHECK(kept.has_value());
			if (kept.has_value()) CHECK(kept.value());
			auto i = tau_api::get_interpreter(text + ".");
			INFO("run: " << api_report(i.report()));
			CHECK(i.has_value());
		}
		const std::string rule = "rd_one(x:sbf) := x = 1", bare = "always (rd_one(o1[t]))";
		tau_api::reset_definitions();
		CAPTURE(bare);
		CHECK_REFUSED(tau_api::sat(rule + ". " + bare + "."), code::type_error);
		api_definition(rule);
		CHECK_REFUSED(tau_api::sat(bare), code::type_error);
		// the type can stand at another place of the text
		CHECK(tau_api::sat("always (rd_one(o1[t]) && o1[t]:sbf = 1)").has_value());
	}

	TEST_CASE_FIXTURE(registry_guard, "a definition is given back and applied simplified") {
		tref same = API_VALUE(tau_api::get_predicate_def("rd_same(x:sbf) := x = x"));
		CHECK(tau::get(same)[1].equals_T());
		api_definition("rd_part(x:sbf) := x = 0 && (T || F)");
		tref a = API_VALUE(tau_api::apply_all_defs(api_formula("rd_part(z:sbf)")));
		CHECK(tau::get(a).to_str() == "z = 0");
	}

	// Both sides of the equality have one type. The y in the predicate
	// is the y of the main formula, also when the call goes through an alias.
	TEST_CASE_FIXTURE(registry_guard, "supplied predicates share the type of a free variable with the caller") {
		subtree_set<node_t> defs;
		for (const char* text : { "rd_p(x) := x = y", "rd_q(x) := rd_p(x)" })
			defs.insert(parse_or_fail(text, get_options<node_t>(tau::rec_relation, true)));
		tref call = api_formula("rd_q(z:sbf)");
		tref expected = api_formula("z:sbf = y:sbf");
		tref actual = API_VALUE(tau_api::apply_defs(defs, call));
		CHECK(matches_tree_mod_and_or(actual, expected));
		CHECK_TYPE_ERROR(tau_api::apply_defs(defs, api_formula("rd_q(z:sbf) && y:tau = 0")));
	}

	// The bare zero takes the parameter's type, so this is 0:tau = 0:tau.
	TEST_CASE_FIXTURE(registry_guard, "a declared tau parameter accepts a bare zero") {
		CHECK(API_VALUE(tau_api::apply_def("rd_zero(x:tau) := x = 0", "rd_zero(0)")) == "T");
	}
}
