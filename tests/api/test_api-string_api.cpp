// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"

using tau_api = api<node_t>;

#include "test_api-fixture.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "testing"

TEST_SUITE("Tau API - string") {
	TEST_CASE_FIXTURE(api_fixture, "Querying") {
		for (const auto& term : terms) {
			CHECK(tau_api::is_term(term).value_or(false));
			CHECK(!tau_api::is_formula(term).value_or(true));
		}
		for (const auto& formula : formulas) {
			CHECK(!tau_api::is_term(formula).value_or(true));
			CHECK(tau_api::is_formula(formula).value_or(false));
		}
	}

	// A bare formula comes back without the trailing '.' of a spec.
	TEST_CASE_FIXTURE(api_fixture, "apply_defs/apply_all_defs on a bare formula") {
		auto all = tau_api::apply_all_defs("x = 0");
		REQUIRE(all.has_value());
		CHECK(all.value() == "x = 0");

		auto some = tau_api::apply_defs(std::set<std::string>{}, "x = 0");
		REQUIRE(some.has_value());
		CHECK(some.value() == "x = 0");
	}

	// A spec carrying its own definitions is read as a spec and comes back
	// as its main formula.
	TEST_CASE_FIXTURE(api_fixture, "apply_all_defs on a spec with real definitions") {
		auto applied = tau_api::apply_all_defs(
			"str_apply_all_defs_f(x) := x'.\n"
			"str_apply_all_defs_f(z) = 0.");
		REQUIRE(applied.has_value());
		CHECK(applied.value() == "z' = 0");
	}

	// AP-9: sat/realizable/unrealizable/valid/valid_spec routed a string
	// through get_spec_or_term(), wrapping it in a `spec` node. The
	// tref-level sat()/realizable() gate on is_formula() (a bare wff), so
	// every well-formed formula silently reported unsat/unrealizable
	// regardless of content; valid()/valid_spec() have no such gate, so
	// instead the whole-query BA fast path fed the still-`spec`-wrapped
	// tree to build_wff_neg(), which asserts on a bare wff and aborted.
	// Fixed by routing through get_formula_or_term(), like the
	// neighbouring string overloads (substitute, dnf, cnf, nnf, ...).
	TEST_CASE_FIXTURE(api_fixture, "sat/unsat/realizable/unrealizable/valid on well-formed input") {
		CHECK(tau_api::sat("ex x x = 0").value());
		CHECK(tau_api::realizable("<:x> = 0").value());
		CHECK(!tau_api::unsat("ex x x = 0").value());
		CHECK(!tau_api::unrealizable("<:x> = 0").value());

		// a genuine contradiction
		CHECK(!tau_api::sat("ex x (x = 0 && x != 0)").value());
		CHECK(tau_api::unsat("ex x (x = 0 && x != 0)").value());
		CHECK(!tau_api::realizable("<:x> = 0 && <:x> != 0").value());
		CHECK(tau_api::unrealizable("<:x> = 0 && <:x> != 0").value());

		// a tautology
		CHECK(tau_api::valid("all x x = x").value());
		CHECK(tau_api::valid_spec("all x x = x").value());
		CHECK(!tau_api::valid("all x x = 0").value());
		CHECK(!tau_api::valid_spec("all x x = 0").value());
	}

	// A decision takes no free variable: it is named, with what to write
	// instead, also where simplification would drop it. solve solves for it.
	TEST_CASE_FIXTURE(api_fixture, "a free variable is refused by every decision") {
		auto refuses = [](const auto& r, const std::string& names) {
			CHECK( !r.has_value() );
			CHECK( report_has_code(r.report(), code::invalid_argument) );
			std::ostringstream os;
			os << r.report();
			CAPTURE( os.str() );
			CHECK( os.str().find(names) != std::string::npos );
			CHECK( os.str().find("quantify") != std::string::npos );
		};
		for (const char* fm : { "x = 0", "x = x", "x = 0.",
			"always o1[t] = x", "ex y y = x" })
		{
			CAPTURE( fm );
			refuses(tau_api::sat(fm), "x is a free variable");
			refuses(tau_api::unsat(fm), "x is a free variable");
			refuses(tau_api::valid(fm), "x is a free variable");
			refuses(tau_api::valid_spec(fm), "x is a free variable");
		}
		refuses(tau_api::sat("x = 0 && y = 1"), "x, y are free variables");
		refuses(tau_api::unsat_core("x = 0 && x = 1.", false),
			"x is a free variable");
		CHECK( tau_api::sat("<:x> = 0").value() );
		CHECK( !tau_api::valid("<:x> = 0").value() );
		CHECK( tau_api::solve("x = 0").has_value() );
	}

#ifdef TAU_PACK_HAS_BA_BV
	// A spec with definitions reads as the Python binding reads it; a
	// formula without its trailing '.' still reads as before.
	TEST_CASE_FIXTURE(api_fixture, "a definition with a forward reference under since is read with its call"
		* doctest::skip(!ltlsynt_available())) {
		// Read on its own, the definition would be delayed apart from the
		// clause that calls it, which would then start a step late and
		// leave o1[0] free: T where the answer is F. Expanded, the
		// clause is delayed with the always part it joins.
		auto r = tau_api::sat("fwd_since_def() := (o2[t+1]:bv[1] = 1) "
			"S (o3[t]:bv[1] = 1). (always o1[t]:bv[1] = 0 "
			"&& fwd_since_def()) && (o1[0]:bv[1] = 1).");
		REQUIRE(r.has_value());
		CHECK(!r.value());
		// beside another always statement, which keeps step 0
		auto s = tau_api::sat("fwd_since_beside() := (o2[t+1]:bv[1] = 1) "
			"S (o3[t]:bv[1] = 1). (always o1[t]:bv[1] = 0) "
			"&& (always fwd_since_beside()) && (o1[0]:bv[1] = 1).");
		REQUIRE(s.has_value());
		CHECK(!s.value());
		auto u = tau_api::sat("fwd_since_alone() := (o2[t+1]:bv[1] = 1) "
			"S (o3[t]:bv[1] = 1). (always o1[t]:bv[1] = 0) "
			"&& (always fwd_since_alone()).");
		REQUIRE(u.has_value());
		CHECK(u.value());
		// Every statement starts at step 0: the since a call brings in
		// asks o3[0] = 1, against o3[0] = 0, whatever o2[t-1] reads at
		// step 0, so the rule gives F, with or without a future operator
		// (before, a since that joined the always part started at step 1
		// with o2[t-1], and was T). A call of a body that reads a stream
		// at a relative step beside a read back is refused for now; it
		// never answers T.
		auto v = tau_api::sat("fwd_since_bare() := (o1[t+1]:bv[1] = 1) "
			"S (o3[t]:bv[1] = 1). (o2[t-1]:bv[1] = 0) "
			"&& fwd_since_bare() && (o3[0]:bv[1] = 0).");
		CHECK((!v.has_value() || !v.value()));
		auto w = tau_api::sat("fwd_since_fut(x) := (o1[t+1]:bv[1] = x) "
			"S (o3[t]:bv[1] = 1). fwd_fut(x) := sometimes "
			"(o4[t]:bv[1] = x). (o2[t-1]:bv[1] = 0) "
			"&& fwd_since_fut({1}:bv[1]) && fwd_fut({1}:bv[1]) "
			"&& (o3[0]:bv[1] = 0).");
		CHECK((!w.has_value() || !w.value()));
	}
#endif // TAU_PACK_HAS_BA_BV

	// A refused spec leaves the session as it was: the types it read its
	// streams with do not reach a later formula.
	TEST_CASE_FIXTURE(api_fixture, "a refused spec leaves no stream type behind") {
		CHECK(!tau_api::sat("refused_rec[n](x) := refused_rec[n+1](x). "
			"always oleft[t]:bv[1] = oright[t]:bv[1].")
			.has_value());
		auto r = tau_api::substitute("oleft[t] = 0", "oleft[t]", "oright[t]");
		REQUIRE(r.has_value());
		CHECK(r.value() == "oright[t] = 0");
	}

	// `ex x always okept[t] = x` says that okept keeps its value. The stream is
	// replaced in the formula as written, so that no read of it is left.
	TEST_CASE_FIXTURE(api_fixture, "a stream that keeps a value is replaced") {
		for (const std::string& text : { std::string(
				"sometimes (ex x:sbf (always okept[t]:sbf = x))"),
			std::string("ex x:sbf (always okept[t]:sbf = x)") })
		{
			CAPTURE(text);
			auto r = tau_api::substitute(text, "okept[t]:sbf",
				"oput[t]:sbf");
			REQUIRE(r.has_value());
			CAPTURE(r.value());
			CHECK(r.value().find("oput[t]") != std::string::npos);
			CHECK(r.value().find("okept") == std::string::npos);
		}
	}

	// A decision on text answers its question and types no stream for the
	// specifications after it, whatever its verdict is.
	TEST_CASE("a decision leaves no stream type behind") {
		tau_api::reset_definitions();
		using text = const std::string&;
		const std::vector<std::pair<std::string,
			std::function<bool(text)>>> decisions = {
			{ "sat", [](text s) {
				return tau_api::sat(s).has_value(); } },
			{ "unsat", [](text s) {
				return tau_api::unsat(s).has_value(); } },
			{ "valid", [](text s) {
				return tau_api::valid(s).has_value(); } },
			{ "valid_spec", [](text s) {
				return tau_api::valid_spec(s).has_value(); } },
			{ "realizable", [](text s) {
				return tau_api::realizable(s).has_value(); } },
			{ "unrealizable", [](text s) {
				return tau_api::unrealizable(s).has_value(); } },
			{ "unsat_core", [](text s) {
				return tau_api::unsat_core(s).has_value(); } },
			{ "unsat_core of satisfiability", [](text s) {
				return tau_api::unsat_core(s, false).has_value(); } },
		};
		size_t n = 0;
		for (const auto& [name, decide] : decisions)
			for (const char* rest : { "",
				// no program satisfies it
				" && always @:sbf = 0 && always @:sbf = 1" })
		{
			CAPTURE(name);
			CAPTURE(rest);
			const std::string at = std::to_string(n++);
			const std::string o = "okeep" + at + "[t]";
			std::string more(rest);
			for (size_t i; (i = more.find('@')) != std::string::npos;)
				more.replace(i, 1, o);
			CHECK(decide("always " + o + ":sbf = ikeep" + at
				+ "[t]:sbf" + more + "."));
			auto later = tau_api::get_interpreter(
				"always " + o + ":tau = " + o + ":tau.");
			std::ostringstream why;
			why << later.report();
			INFO(why.str());
			CHECK(later.has_value());
		}
		tau_api::reset_definitions();
	}

	// Neither does a build, whether it fails or not: the types of a run are
	// its own.
	TEST_CASE("a build leaves no stream type behind") {
		tau_api::reset_definitions();
		CHECK(!tau_api::get_interpreter("always ofail[t]:sbf = 0 "
			"&& always ofail[t]:sbf = 1.").has_value());
		CHECK(!tau_api::get_interpreter(
			"always ofail[t]:sbf = ifail[t+1]:sbf.").has_value());
		CHECK(tau_api::get_interpreter(
			"always ofail[t]:tau = ofail[t]:tau.").has_value());
		CHECK(tau_api::get_interpreter(
			"always ofail[t]:sbf = 0.").has_value());
		tau_api::reset_definitions();
	}

	// can_extend asks what update would answer and changes nothing.
	TEST_CASE("can_extend leaves no stream type behind") {
		tau_api::reset_definitions();
		auto i = tau_api::get_interpreter("always oask[t]:sbf = 0.");
		REQUIRE(i.has_value());
		auto asked = tau_api::can_extend(i.value(),
			"always oasked[t]:sbf = 0");
		REQUIRE(asked.has_value());
		CHECK(asked.value());
		CHECK(tau_api::get_interpreter(
			"always oasked[t]:tau = oasked[t]:tau.").has_value());
		tau_api::reset_definitions();
	}

	TEST_CASE_FIXTURE(api_fixture, "the decision procedures read a spec with definitions") {
		const char* unsat_spec = "fd(x) := x'. always od[t] = fd(od[t]).";
		const char* sat_spec = "fd(x) := x'. always od[t] = fd(id[t]).";
		REQUIRE(tau_api::sat(unsat_spec).has_value());
		CHECK(!tau_api::sat(unsat_spec).value());
		CHECK(tau_api::unsat(unsat_spec).value());
		CHECK(tau_api::unrealizable(unsat_spec).value());
		REQUIRE(tau_api::sat(sat_spec).has_value());
		CHECK(tau_api::sat(sat_spec).value());
		CHECK(!tau_api::unsat(sat_spec).value());
		CHECK(tau_api::realizable(sat_spec).value());
		CHECK(!tau_api::valid(sat_spec).value());
		CHECK(tau_api::sat("ex x x = 0.").value());
	}

	// The warnings a print of @p rep shows.
	std::vector<std::string> printed_warnings(const report& rep) {
		std::vector<std::string> lines;
		rep.print(idni::diagnostics::sinks{ .error = {},
			.warning = [&](std::string_view l) { lines.emplace_back(l); },
			.info = {} });
		return lines;
	}

	// A trailing '.' makes the input a specification: it is decided with
	// the warnings of the formula alone, and the formula reading that lost
	// is kept in the report as a rejected candidate.
	TEST_CASE_FIXTURE(api_fixture, "a specification is decided without a "
		"warning about its '.'")
	{
		auto bare = tau_api::sat("ex x x = 0");
		auto spec = tau_api::sat("ex x x = 0.");
		REQUIRE(bare.has_value());
		REQUIRE(spec.has_value());
		CHECK(spec.value() == bare.value());
		CHECK(printed_warnings(spec.report())
			== printed_warnings(bare.report()));
		const auto& rep = spec.report();
		CHECK(std::ranges::any_of(rep.nodes(), [&](const auto& n) {
			return rep.str(n.key)
				== "the input is not a single formula or term"; }));
	}

	// boole_normal_form(const string&) routed through
	// get_spec_or_term(), so a one-line formula parsed as a spec node
	// (spec(main(wff(...)))) rather than a bare wff; that wrapped tree
	// reached tau_lang::boole_normal_form() -> syntactic_formula_simplification()
	// -> syntactic_path_simplification_dnf::on() -> build_wff_neg(), whose
	// assertion requires a bare wff and aborted the process for ordinary
	// well-formed input. Fixed by routing through get_formula_or_term(),
	// like dnf/cnf/nnf.
	// Only asserting a value here already proves the abort is gone (an
	// abort would take the whole test binary down), but pin the content
	// too, not merely that a value came back.
	TEST_CASE_FIXTURE(api_fixture, "boole_normal_form on well-formed input") {
		auto bnf = tau_api::boole_normal_form("x = 0 && y = 1");
		REQUIRE(bnf.has_value());
		CHECK(bnf.value() == "x = 0 && y' = 0");
	}


	TEST_CASE_FIXTURE(api_fixture, "free functions survive printing and reading") {
		for (bool normalize : { false, true }) {
			CAPTURE(normalize);
			auto transform = [normalize](const std::string& text) {
				return normalize ? tau_api::normalize_formula(text)
					: tau_api::eliminate_quantifiers(text);
			};
			auto read_again = [&](const std::string& text) {
				CAPTURE(text);
				auto first = transform(text);
				REQUIRE(first.has_value());
				const auto answer = first.value();
				CAPTURE(answer);
				auto second = transform(answer);
				REQUIRE(second.has_value());
				CHECK(second.value() == answer);
				return answer;
			};
			const auto meet = read_again("ex x:sbf f7:bf<sbf>[1->1](x) = 0");
			auto solution = tau_api::solve(meet);
			REQUIRE(solution.has_value());
			CHECK(solution.value().contains("f7(x1)"));
			auto closed = tau_api::sat("ex f7 (" + meet + ")");
			REQUIRE(closed.has_value());
			CHECK(closed.value());

			auto equivalent = [&](const std::string& binders,
				const std::string& text, const std::string& expected) {
				const auto answer = read_again(text);
				const auto question = binders + " ((" + answer
					+ ") <-> (" + expected + "))";
				CAPTURE(question);
				auto valid = tau_api::valid(question);
				REQUIRE(valid.has_value());
				CHECK(valid.value());
			};
			equivalent("all f7:bf<tau>[1->1] all x:tau",
				"f7:bf<tau>[1->1](x) = f7(f7(x))", "f7(x) = f7(f7(x))");
			equivalent("all f7:bf<sbf>[1->1] all a, b",
				"ex g7:bf<sbf>[1->1] (g7(a) = f7:bf<sbf>[1->1](b) && g7(b) = 0)",
				"f7(b) & (a ^ b)' = 0");
			equivalent("all f7:bf<sbf>[2->1] all h7:bf<sbf>[1->1] all a",
				"ex x:sbf f7:bf<sbf>[2->1](x, h7:bf<sbf>[1->1](a)) = 0",
				"f7(0, h7(a)) & f7(1, h7(a)) = 0");
			equivalent("all f7:bf<sbf>[1->1] all g7:bf<sbf>[1->1]",
				"f7:bf<sbf>[1->1] = g7", "f7(0) = g7(0) && f7(1) = g7(1)");
		}
	}

	// The free functions are asked for, as under the solve command; each is given
	// with its arguments x1, x2, ... and its value in them. The names are used
	// nowhere else: one with a definition, also from another test, is called and
	// not solved for. A type before the arguments needs a name of one letter
	// and digits.
	TEST_CASE_FIXTURE(api_fixture, "solve gives functions") {
		using solution = std::map<std::string, std::string>;
		auto f = tau_api::solve("all x:sbf sv_f(x) = x'");
		REQUIRE(f.has_value());
		CHECK(f.value() == solution{ { "sv_f(x1)", "x1'" } });

		auto h = tau_api::solve("all g:bf<sbf>[1->1] "
			"h7:bf<bf<sbf>[1->1]>[1->1](g) = g'");
		REQUIRE(h.has_value());
		CHECK(h.value() == solution{ { "h7(x1, x2)", "x1'" } });

		CHECK(tau_api::solve("f7:bf<sbf>[1->1](0) = 1 && f7(1) = 0")
			.has_value());
		CHECK(!tau_api::solve("f7:bf<sbf>[1->1](0) = 1 && (all x f7(x) = 0)")
			.has_value());
	}
	TEST_CASE_FIXTURE(api_fixture, "solve gives functions beside elements") {
		using solution = std::map<std::string, std::string>;
		auto both = tau_api::solve("(all x:sbf sv_f(x) = x') && y = sv_f(0)");
		REQUIRE(both.has_value());
		CHECK(both.value().size() == 2);
		CHECK(both.value().contains("y"));
		CHECK(both.value().at("sv_f(x1)") == "x1'");
		// what a quantifier binds is no unknown
		auto bound = tau_api::solve(
			"ex f:bf<sbf>[1->1] all x:sbf (f(x) = x' && y = f(0))");
		REQUIRE(bound.has_value());
		CHECK(bound.value().size() == 1);
		CHECK(bound.value().contains("y"));
		auto none = tau_api::solve("ex f:bf<sbf>[1->1] f(0) = 1");
		REQUIRE(none.has_value());
		CHECK(none.value() == solution{});
	}
	// no default algebra: the error says what to write
	TEST_CASE_FIXTURE(api_fixture, "solve refuses a function of no known algebra") {
		auto f = tau_api::solve("sv_f(0) = 1");
		REQUIRE(!f.has_value());
		std::ostringstream os;
		f.report().print(os);
		CHECK(os.str().find("the algebra of the function sv_f is not known")
			!= std::string::npos);
	}
	// a definition is called, and what it calls without a definition is free
	TEST_CASE_FIXTURE(api_fixture, "solve gives functions beside definitions") {
		using solution = std::map<std::string, std::string>;
		REQUIRE(tau_api::get_function_def("sv_dh(x:sbf) := x'").has_value());
		REQUIRE(tau_api::get_predicate_def("sv_dq(x:sbf) := sv_f(x) = x'")
			.has_value());
		auto f = tau_api::solve("all x:sbf sv_f(x) = sv_dh(x)");
		REQUIRE(f.has_value());
		CHECK(f.value() == solution{ { "sv_f(x1)", "x1'" } });
		CHECK(!tau_api::solve("sv_dh(0) = 0").has_value());
		auto q = tau_api::solve("all x:sbf sv_dq(x)");
		REQUIRE(q.has_value());
		CHECK(q.value() == solution{ { "sv_f(x1)", "x1'" } });
	}
	// a formula read for no solve still has the function as a call
	TEST_CASE_FIXTURE(api_fixture, "solve gives functions of a formula read before") {
		auto fm = tau_api::get_formula("all x:sbf sv_f(x) = x'");
		REQUIRE(fm.has_value());
		auto f = tau_api::solve(fm.value());
		REQUIRE(f.has_value());
		REQUIRE(f.value().size() == 1);
		CHECK(tau_api::to_str(f.value().begin()->first).find("sv_f(x1)") == 0);
		// the default type of a capture beside it is none of the function
		auto open = tau_api::get_formula("sv_f(0) = $a");
		REQUIRE(open.has_value());
		CHECK(!tau_api::solve(open.value()).has_value());
		// but sat refuses it, and names both ways out
		auto s = tau_api::sat("sv_f(0) = 1:sbf");
		REQUIRE(!s.has_value());
		std::ostringstream os;
		s.report().print(os);
		CHECK(os.str().find("with ex sv_f or all sv_f under charvar off")
			!= std::string::npos);
	}
	// api<node>::solve(const string&) rendered every solved
	// value with the generic bf-constant spelling ("0"/"1"), unlike the
	// REPL's solve/lgrs commands (print_solver_cmd_solution ->
	// serialize_constant), which use the declared type's own literal
	// (tau's is "F"/"T"). Pin the actual formatted text here so a
	// regression to "0"/"1" fails loudly -- the malformed-input tests
	// above never exercised this positive case.
	TEST_CASE_FIXTURE(api_fixture, "solve/lgrs render the declared type's own literal") {
		auto zero = tau_api::solve("x = 0", solver_mode::general);
		REQUIRE(zero.has_value());
		CHECK(zero.value() == std::map<std::string, std::string>{
			{ "x", "F" } });

		auto nonzero = tau_api::solve("x != 0", solver_mode::general);
		REQUIRE(nonzero.has_value());
		CHECK(nonzero.value() == std::map<std::string, std::string>{
			{ "x", "T" } });

		auto lg = tau_api::lgrs("x = 0");
		REQUIRE(lg.has_value());
		CHECK(lg.value() == std::map<std::string, std::string>{
			{ "x", "F" } });
	}

	// A spec read as written (realizable's reading, hooks off: get_spec_as_written)
	// keeps the arguments of the calls of its own definitions untyped, and no head
	// matched them (transform_ref_args_to_captures types a head's arguments):
	// apply_all_defs left the calls in place. Fails before the fix (the call stays).
#ifdef TAU_PACK_HAS_BA_BV
	TEST_CASE_FIXTURE(api_fixture, "apply_all_defs expands a spec's own typed definitions read as written") {
		auto expanded = [](const std::string& text) -> std::string {
			auto spec = tau_api::get_spec_as_written(text);
			REQUIRE(spec.has_value());
			auto a = tau_api::apply_all_defs(spec.value());
			REQUIRE(a.has_value());
			CHECK(!tau::get(a.value()).find_top(is<node_t, tau::ref>));
			return tau::get(a.value()).to_str();
		};
		CHECK(expanded("ad_quot(a:bv[8], b:bv[8]) := a / b. "
			"always o81[t]:bv[8] = ad_quot(i81[t]:bv[8], i82[t]:bv[8]).")
			== "always o81[t]:bv[8] = i81[t]:bv[8]/i82[t]:bv[8]");
		CHECK(expanded("ad_p(a:bv[8], b:bv[8]) := a / b = 1. "
			"always ad_p(i81[t]:bv[8], i82[t]:bv[8]).")
			== "always i81[t]:bv[8]/i82[t]:bv[8] = 1");
	}
#endif
	TEST_CASE_FIXTURE(api_fixture, "apply_all_defs expands a spec's own definitions over streams read as written") {
		auto expanded = [](const std::string& text) -> std::string {
			auto spec = tau_api::get_spec_as_written(text);
			REQUIRE(spec.has_value());
			auto a = tau_api::apply_all_defs(spec.value());
			REQUIRE(a.has_value());
			CHECK(!tau::get(a.value()).find_top(is<node_t, tau::ref>));
			return tau::get(a.value()).to_str();
		};
		// an untyped parameter, a call in a body, a recurrence
		CHECK(expanded("ad_f(a) := a'. always o83[t] = ad_f(i83[t]).")
			== "always o83[t]:tau = i83[t]:tau'");
		CHECK(expanded("ad_qa(x) := ad_qb(x) = 0. ad_qb(y) := y'. "
			"always ad_qa(o84[t]).") == "always o84[t]:tau' = 0");
		CHECK(expanded("ad_g[0](x) := x = 0. ad_g[n](x) := ad_g[n-1](x). "
			"always ad_g[2](o85[t]).") == "always o85[t]:tau = 0");
		// unchanged: the sbf case of "apply_all_defs on a spec with real definitions"
	}
}

// AP-8: only get_interpreter (below) had negative/malformed-input tests;
// every other string-API parse entry point was untested for the malformed
// or empty-string case. Each of these mirrors the style of the two
// get_interpreter negative tests: feed a syntactically invalid (or empty)
// string in and check the function fails gracefully (no crash, no value)
// instead of asserting/crashing on the null tref that the underlying parse
// produces.
TEST_SUITE("Tau API - string - malformed input") {
	// with an unbalanced bracket alone, and one left open under many others
	static const strings malformed = { "", "x ) ( invalid !!!", "o[t] =",
		"(", ")", std::string(300, '(') };

	TEST_CASE_FIXTURE(api_fixture, "is_term / is_formula reject malformed input") {
		for (const auto& s : malformed) {
			CHECK(!tau_api::is_term(s).value_or(true));
			CHECK(!tau_api::is_formula(s).value_or(true));
		}
	}

	TEST_CASE_FIXTURE(api_fixture, "apply_def/apply_defs/apply_all_defs reject malformed input") {
		for (const auto& s : malformed) {
			CHECK(!tau_api::apply_def(s, "x + 1").has_value());
			CHECK(!tau_api::apply_def("f(x) := x + 1", s).has_value());
			CHECK(!tau_api::apply_defs(std::set<std::string>{ s }, "x + 1")
				.has_value());
			CHECK(!tau_api::apply_all_defs(s).has_value());
		}
	}

	// Stream types last for the process: o2 is typed bv[1] by the cases
	// above and would print as o2[t]:bv[1], so the case names its own
	// untyped streams.
	TEST_CASE_FIXTURE(api_fixture, "substitute a stream inside a formula") {
		auto r = tau_api::substitute("osub1[t] = 0", "osub1[t]",
			"osub2[t]");
		REQUIRE(r.has_value());
		CHECK(r.value() == "osub2[t] = 0");
	}

	TEST_CASE_FIXTURE(api_fixture, "substitute rejects malformed input") {
		for (const auto& s : malformed) {
			CHECK(!tau_api::substitute(s, "x", "y").has_value());
			CHECK(!tau_api::substitute("x", s, "y").has_value());
			CHECK(!tau_api::substitute("x", "x", s).has_value());
			CHECK(!tau_api::substitute(
				s, std::map<std::string, std::string>{ { "x", "y" } })
				.has_value());
		}
	}

	TEST_CASE_FIXTURE(api_fixture, "normal forms reject malformed input") {
		for (const auto& s : malformed) {
			CHECK(!tau_api::boole_normal_form(s).has_value());
			CHECK(!tau_api::dnf(s).has_value());
			CHECK(!tau_api::cnf(s).has_value());
			CHECK(!tau_api::nnf(s).has_value());
		}
	}

	TEST_CASE_FIXTURE(api_fixture, "procedures reject malformed input") {
		for (const auto& s : malformed) {
			CHECK(!tau_api::syntactic_term_simplification(s).has_value());
			CHECK(!tau_api::syntactic_formula_simplification(s).has_value());
			CHECK(!tau_api::normalize_term(s).has_value());
			CHECK(!tau_api::normalize_formula(s).has_value());
			CHECK(!tau_api::anti_prenex(s).has_value());
			CHECK(!tau_api::eliminate_quantifiers(s).has_value());
			CHECK(!tau_api::simplify(s).has_value());
		}
	}

	// A procedure of formulas reads a term as text that does not parse, and
	// a procedure of terms a formula; each reads its own kind.
	TEST_CASE_FIXTURE(api_fixture, "procedures reject a term for a formula "
		"and a formula for a term")
	{
		const std::string term = "x & x", fm = "x = 0 && x = 0";
		auto refused = [](const auto& r) {
			return !r.has_value()
				&& report_has_code(r.report(), code::parse_error);
		};
		CHECK(refused(tau_api::normalize_formula(term)));
		CHECK(refused(tau_api::anti_prenex(term)));
		CHECK(refused(tau_api::syntactic_formula_simplification(term)));
		CHECK(refused(tau_api::normalize_term(fm)));
		CHECK(refused(tau_api::syntactic_term_simplification(fm)));
		CHECK(tau_api::normalize_formula(fm).has_value());
		CHECK(tau_api::anti_prenex(fm).has_value());
		CHECK(tau_api::syntactic_formula_simplification(fm).has_value());
		CHECK(tau_api::normalize_term(term).has_value());
		CHECK(tau_api::syntactic_term_simplification(term).has_value());
	}

	TEST_CASE_FIXTURE(api_fixture, "formula checks reject malformed input") {
		for (const auto& s : malformed) {
			// realizable/valid/valid_spec/sat all bottom out on a
			// parse failure, reported as a structured error rather
			// than a value.
			CHECK(!tau_api::realizable(s).has_value());
			CHECK(!tau_api::valid(s).has_value());
			CHECK(!tau_api::valid_spec(s).has_value());
			CHECK(!tau_api::sat(s).has_value());
			// AP1-11: malformed input is INVALID, not
			// "unsatisfiable" -- unrealizable/unsat now report an
			// error for it, matching the htref overloads, instead
			// of claiming a verdict for garbage.
			CHECK(!tau_api::unrealizable(s).has_value());
			CHECK(!tau_api::unsat(s).has_value());
		}
	}

	TEST_CASE_FIXTURE(api_fixture, "solve/lgrs reject malformed input") {
		for (const auto& s : malformed) {
			CHECK(!tau_api::solve(s, solver_mode::general).has_value());
			CHECK(!tau_api::lgrs(s).has_value());
		}
	}
}

TEST_SUITE("Tau API - string - execution") {

	TEST_CASE("handle syntax error") {
		auto maybe_i = tau_api::get_interpreter("o[t] =");
		CHECK(!maybe_i.has_value());
	}

	TEST_CASE("a spec that fails to build keeps its report") {
		auto maybe_i = tau_api::get_interpreter("G(o[t] = i[t] | k[t]).");
		REQUIRE(!maybe_i.has_value());
		CHECK(report_has_code(maybe_i.report(), code::invalid_input_stream));
		std::stringstream ss;
		ss << maybe_i.report();
		CHECK(ss.str().find("undefined I/O stream") != std::string::npos);
	}

#ifdef TAU_PACK_HAS_BA_SBF
	TEST_CASE("handle type error") {
		auto maybe_i = tau_api::get_interpreter("always (o[t]:tau = i[t]:sbf)");
		CHECK(!maybe_i.has_value());
	}

	TEST_CASE("reset_definitions lets a stream be retyped") {
		tau_api::reset_definitions();
		// a build from a tau_spec types its streams for later ones, where
		// one from text leaves the session as it was
		tau_spec<node_t> spec;
		REQUIRE(spec.parse("G(o7[t]:sbf = i7[t]:sbf)."));
		auto first = tau_api::get_interpreter(spec);
		REQUIRE(first.has_value());
		CHECK(!tau_api::get_interpreter("G(o7[t]:tau = o7[t]:tau).")
			.has_value());

		tau_api::reset_definitions();
		CHECK(tau_api::get_interpreter("G(o7[t]:tau = o7[t]:tau).")
			.has_value());

		// The interpreter built before the reset keeps its own streams.
		auto& i = first.value();
		auto maybe_inputs = tau_api::get_inputs_for_step(i);
		REQUIRE(maybe_inputs.has_value());
		auto& inputs = maybe_inputs.value();
		REQUIRE(inputs.size() == 1);
		std::map<stream_at, std::string> assigned;
		for (const auto& at : inputs) assigned[at] = "1";
		CHECK(tau_api::step(i, assigned).has_value());
		tau_api::reset_definitions();
	}
#endif // TAU_PACK_HAS_BA_SBF


	// A tautological literal still carries its lookback (README "Lookback
	// initialization"). Every statement starts at step 0, and at steps 0 and
	// 1 `o1[t-2] = o1[t-2]` reads a missing sample, whose truth value the
	// always statement depends on (`sometimes o2[t-1] = 0` at step 0 as
	// well): the specification is refused, naming the read.
	TEST_CASE("each clause keeps the warm-up it is written with"
		* doctest::skip(!ltlsynt_available())) {
		const char* spec = "(always (o2[t] = 1 && o1[t-2] = o1[t-2])) && "
			"(sometimes o2[t-1] = 0)";
		auto s = tau_api::sat(spec);
		CHECK( !s.has_value() );
		CHECK( report_has_code(s.report(), code::unsupported_operation) );
		CHECK( !tau_api::realizable(spec).has_value() );
		CHECK( !tau_api::unsat(spec).has_value() );

		// the interpreter refuses it as well: o2 is no longer free at
		// steps 0 and 1
		auto maybe_i = tau_api::get_interpreter(
			"always (o2[t] = 1 && o1[t-2] = o1[t-2]).");
		CHECK( !maybe_i.has_value() );
		tau_api::reset_definitions();
	}

	// Every entry point that decides or runs a specification refuses the
	// same missing samples, whatever polarity it decides: every statement
	// starts at step 0. A negation or an implication is read in negation
	// normal form, where the comparison still reads before step 0: refused
	// alike, naming the read.
	TEST_CASE("the warm-ups as written reach every entry point"
		* doctest::skip(!ltlsynt_available())) {
		const char* spec = "(always (o2[t] = 1 && o1[t-2] = o1[t-2])) && "
			"(sometimes o2[t-1] = 0)";
		const std::string neg = std::string("!(") + spec + ")";
		CHECK( !tau_api::valid(neg).has_value() );
		CHECK( !tau_api::valid_spec(neg).has_value() );
		CHECK( !tau_api::valid(spec).has_value() );
		CHECK( !tau_api::valid("(always o2[t] = 1) -> "
			"(always (o2[t] = 1 && o1[t-2] = o1[t-2]))").has_value() );
		// Known gap, not the rule's answer: no choice of the missing
		// samples changes the truth of this implication (whenever its
		// antecedent holds, o2 is 1 at every step), so the rule decides it,
		// valid (T). Only the sat, unsat and valid commands of the REPL
		// bound a comparison that reads before step 0 (there it is T); an
		// entry point of the library refuses it, naming the read. Expect T
		// here once the library bounds it too.
		CHECK( !tau_api::valid("(always (o2[t] = 1 && o1[t-2] = o1[t-2])) "
			"-> (always o2[t] = 1)").has_value() );
		CHECK( !tau_api::unrealizable(spec).has_value() );
		auto core = tau_api::unsat_core(std::string(spec) + ".", false);
		CHECK( !core.has_value() );
		tau_api::reset_definitions();

		// get_spec_as_written refuses it too, so no tref of it reaches the
		// tref procedures or get_interpreter(tref)
		CHECK( !tau_api::get_spec_as_written(std::string(spec) + ".")
			.has_value() );
		CHECK( !tau_api::get_spec_as_written(neg + ".").has_value() );
		CHECK( !tau_api::get_spec_as_written(
			"always (o2[t] = 1 && o1[t-2] = o1[t-2]).").has_value() );
		tau_api::reset_definitions();
	}

	// A clause with a forward reference is read one step later, and so is
	// a statement of it that reads no stream: `F [t<0]` becomes `F [t<1]`
	// and starts at step 1, where it does not hold.
	TEST_CASE("a statement that reads no stream starts with its clause") {
		const std::string never = "(F [t<0]) || (F ([t<0] && o1[t+1] = 0))";
		CHECK( !tau_api::sat(never).value() );
		CHECK( tau_api::unsat(never).value() );
		CHECK( tau_api::valid("!(" + never + ")").value() );
		CHECK( tau_api::sat("(G [t>=0]) || (G ([t<5] && o1[t+1] = 0))")
			.value() );
		tau_api::reset_definitions();
	}

	TEST_CASE("using get_inputs_for_step") {

		// Make the interpreter for a given specification as a string
		auto maybe_i = tau_api::get_interpreter("G(o[t] = i[t]).");
		CHECK(maybe_i.has_value());
		auto& i = maybe_i.value();

		std::vector<std::string> collected_outputs;

		size_t step = 0;
		while (step < 3) {

			DBG(TAU_LOG_TRACE << "Step " << step;)
			step++;

			// Find out what inputs are expected for the next step
			auto maybe_inputs = tau_api::get_inputs_for_step(i);
			CHECK(maybe_inputs.has_value());
			auto& inputs = maybe_inputs.value();
#ifdef DEBUG
			TAU_LOG_TRACE << "Inputs:";
			if (inputs.empty()) TAU_LOG_TRACE << "No inputs";
			for (auto& input_at : inputs)
				TAU_LOG_TRACE << input_at.name << "[" << input_at.time_point<< "]";
#endif

			// Assign values to the inputs (spec has only `i` input stream)
			std::map<stream_at, std::string> assigned_inputs;
			for (auto& input_at : inputs) {
				assigned_inputs[input_at] = step % 2 == 0 ? "T." : "F.";
				DBG(TAU_LOG_TRACE << "Assigned " << input_at.name << "[" << input_at.time_point << "] = `" << assigned_inputs[input_at] << "`";)
			}

			// Step the interpreter with the assigned values
			// and retrieve outputs
			auto maybe_outputs = tau_api::step(i, assigned_inputs);
			CHECK(maybe_outputs.has_value());
			auto outputs = maybe_outputs.value();

#ifdef DEBUG
			TAU_LOG_TRACE << "Outputs:";
			if (outputs.empty()) TAU_LOG_TRACE << "No outputs";
#endif
			// Collect the outputs (we have only one output stream `o`)
			for (auto& [output_at, value] : outputs) {
				collected_outputs.push_back(value);
				DBG(TAU_LOG_TRACE << output_at.name << "[" << output_at.time_point << "] = `" << value << "`";)
			}
		}
#ifdef DEBUG
		std::stringstream ss;
		for (size_t i = 0; i < collected_outputs.size(); ++i)
			ss << (i > 0 ? ", " : " ") << collected_outputs[i];
		TAU_LOG_TRACE << "Collected outputs: " << ss.str();
#endif
		CHECK(collected_outputs == std::vector<std::string>({ "F", "T", "F" }));
	}

	// The context of an interpreter also holds the inputs of the other
	// machines of the process, so api::step has to check a supplied name
	// against the streams of its own machine, as the ctypes binding does.
	TEST_CASE("step refuses an input of another interpreter") {
		// the other machine is created first, so that the context copy
		// held by the machine under test already contains its input
		auto maybe_b = tau_api::get_interpreter(
			"G(o_step_other[t] = i_step_other[t]).");
		REQUIRE(maybe_b.has_value());
		auto maybe_a = tau_api::get_interpreter(
			"G(o_step_own[t] = i_step_own[t]).");
		REQUIRE(maybe_a.has_value());
		auto& a = maybe_a.value();

		// the stray input of the other machine is not accepted
		auto stray = tau_api::step(a, {
			{stream_at{"i_step_own", 0}, "T."},
			{stream_at{"i_step_other", 0}, "F."}}, false);
		CHECK(!stray.has_value());
		CHECK(report_has_code(stray.report(), code::invalid_input_stream));

		// control: the own input alone is stepped as before
		auto own = tau_api::step(a, {{stream_at{"i_step_own", 0}, "T."}},
			false);
		REQUIRE(own.has_value());
		CHECK(own.value().at(stream_at{"o_step_own", 0}) == "T");
	}

	// get_inputs_for_step now goes through calculate_initial_spec() like
	// step() does, so a caller can tell "the spec never initialized" apart
	// from "this step genuinely needs no inputs" via has_value().
	TEST_CASE("get_inputs_for_step returns a result carrying the inputs") {
		auto maybe_i = tau_api::get_interpreter("G(o[t] = i[t]).");
		REQUIRE(maybe_i.has_value());
		auto& i = maybe_i.value();

		auto inputs = tau_api::get_inputs_for_step(i);
		REQUIRE(inputs.has_value());
		REQUIRE(inputs.value().size() == 1);
		CHECK(inputs.value()[0].name == "i");
	}

	TEST_CASE("current_spec and spec_revision follow applied updates") {
		auto maybe_i = tau_api::get_interpreter("G(u[t] = i[t]).");
		REQUIRE(maybe_i.has_value());
		auto& i = maybe_i.value();

		// feeds every input of the next step the same value
		auto submit = [&i](const std::string& value) {
			std::map<stream_at, std::string> assigned;
			auto inputs = tau_api::get_inputs_for_step(i);
			REQUIRE(inputs.has_value());
			for (auto& at : inputs.value())
				assigned[at] = value;
			return tau_api::step(i, assigned);
		};

		CHECK(tau_api::spec_revision(i) == 0);
		const std::string initial = tau_api::current_spec(i);
		CHECK(!initial.empty());

		// a step that carries no update leaves both untouched
		CHECK(submit("T.").has_value());
		CHECK(tau_api::spec_revision(i) == 0);
		CHECK(tau_api::current_spec(i) == initial);

		// an applied update bumps the revision exactly once
		CHECK(submit("always u[t] = i[t] | i[t-1].").has_value());
		CHECK(tau_api::spec_revision(i) == 1);
		const std::string updated = tau_api::current_spec(i);
		CHECK(updated != initial);

		// and a plain step after it still does not
		CHECK(submit("F.").has_value());
		CHECK(tau_api::spec_revision(i) == 1);
		CHECK(tau_api::current_spec(i) == updated);
	}

	// The running spec puts the value played at a fixed step in it at every
	// step, as the `this` stream quotes it: once step 0 has read i[0], the
	// current spec carries that value, not an open i[0].
	TEST_CASE("current_spec carries the value played at a fixed step") {
		auto maybe_i = tau_api::get_interpreter("G(o[t] = i[0]).");
		REQUIRE(maybe_i.has_value());
		auto& i = maybe_i.value();

		// before step 0 nothing is played: i[0] is still open
		CHECK(tau_api::current_spec(i).find("i[0]") != std::string::npos);
		CHECK(i.current_spec().find("i[0]") != std::string::npos);

		std::map<stream_at, std::string> assigned;
		auto inputs = tau_api::get_inputs_for_step(i);
		REQUIRE(inputs.has_value());
		for (auto& at : inputs.value()) assigned[at] = "T.";
		REQUIRE(tau_api::step(i, assigned).has_value());

		const std::string spec = tau_api::current_spec(i);
		CAPTURE(spec);
		CHECK(spec.find("i[0]") == std::string::npos);
		CHECK(i.current_spec().find("i[0]") == std::string::npos);
		// the rest of the spec stays as it was
		CHECK(spec.find("o[t]") != std::string::npos);
	}

	// reset() clears the execution snapshot and takes time back to 0; the
	// memo that remembers which time point step_spec was built for must go
	// with it, or the first step after the reset returns early on the EMPTY
	// step_spec and the "complete outputs" fallback emits default-zero
	// outputs instead of replaying the spec.
	TEST_CASE("reset replays the spec from time 0 instead of the stale memo") {
		auto maybe_i = tau_api::get_interpreter("G(o[t] = i[t]).");
		REQUIRE(maybe_i.has_value());
		auto& i = maybe_i.value();

		auto submit = [&i](const std::string& value) -> std::string {
			std::map<stream_at, std::string> assigned;
			auto inputs = tau_api::get_inputs_for_step(i);
			REQUIRE(inputs.has_value());
			for (auto& at : inputs.value())
				assigned[at] = value;
			auto outs = tau_api::step(i, assigned);
			REQUIRE(outs.has_value());
			REQUIRE(outs.value().size() == 1);
			return outs.value().begin()->second;
		};

		const std::string first = submit("T.");
		CHECK(first == "T");
		REQUIRE(i.reset().has_value());
		CHECK(i.time_point == 0);
		// The same input at time 0 again must produce the same output.
		CHECK(submit("T.") == first);
		CHECK(submit("F.") == "F");
	}

	TEST_CASE("a rejected update leaves spec_revision and current_spec alone") {
		auto maybe_i = tau_api::get_interpreter("G(u[t] = i[t]).");
		REQUIRE(maybe_i.has_value());
		auto& i = maybe_i.value();

		auto submit = [&i](const std::string& value) {
			std::map<stream_at, std::string> assigned;
			auto inputs = tau_api::get_inputs_for_step(i);
			REQUIRE(inputs.has_value());
			for (auto& at : inputs.value())
				assigned[at] = value;
			return tau_api::step(i, assigned);
		};

		// advance so the absolute positions below read before the start
		CHECK(submit("T.").has_value());
		CHECK(submit("T.").has_value());

		const size_t revision = tau_api::spec_revision(i);
		const std::string spec = tau_api::current_spec(i);

		// update() refuses this one: it takes effect at step 3, where the
		// fixed position -4 is step -1, before the run started ("the
		// constant time position is below 0"). The step still succeeds,
		// but nothing may move. (Position -2 is step 1, which the run
		// played; the update reads it from the run's history.)
		CHECK(submit("u[-4] = i[-4].").has_value());
		CHECK(tau_api::spec_revision(i) == revision);
		CHECK(tau_api::current_spec(i) == spec);
	}

	// A revision is a specification: one with a free variable is refused
	// with the reason, and nothing moves.
	TEST_CASE("an update with a free variable is refused") {
		auto maybe_i = tau_api::get_interpreter("G(o[t] = i[t]).");
		REQUIRE(maybe_i.has_value());
		auto& i = maybe_i.value();
		const size_t revision = tau_api::spec_revision(i);
		const std::string spec = tau_api::current_spec(i);
		auto refused = [](const auto& verdict) {
			std::ostringstream os;
			os << verdict.report();
			INFO(os.str());
			return verdict.has_value() && !verdict.value()
				&& os.str().find("x is a free variable")
					!= std::string::npos;
		};
		CHECK(refused(tau_api::can_extend(i, "always o2[t] = x")));
		CHECK(refused(tau_api::update(i, "always o2[t] = x")));
		CHECK(tau_api::spec_revision(i) == revision);
		CHECK(tau_api::current_spec(i) == spec);
	}

	// The revision is read as written: `x = x` names x although it folds to
	// T. The tip before applied it.
	TEST_CASE("an update with a folded free variable is refused") {
		auto maybe_i = tau_api::get_interpreter("G(o[t] = i[t]).");
		REQUIRE(maybe_i.has_value());
		auto& i = maybe_i.value();
		const size_t revision = tau_api::spec_revision(i);
		const std::string spec = tau_api::current_spec(i);
		auto refused = [](const auto& verdict) {
			std::ostringstream os;
			os << verdict.report();
			INFO(os.str());
			return verdict.has_value() && !verdict.value()
				&& os.str().find("x is a free variable")
					!= std::string::npos;
		};
		CHECK(refused(tau_api::can_extend(i, "x:sbf = x:sbf")));
		CHECK(refused(tau_api::update(i, "x:sbf = x:sbf")));
		CHECK(tau_api::spec_revision(i) == revision);
		CHECK(tau_api::current_spec(i) == spec);
	}

	// A revision that calls a registered definition brings the body with
	// it: a free variable of the body is one of the revision, refused as
	// the REPL refuses `rd_q(x) := x = y. run 1 steps always rd_q(o1[t]).`
	TEST_CASE("an update calling a registered predicate with a free "
			"variable is refused") {
		REQUIRE(tau_api::get_definition("fvp_open(x:tau) := x = y")
			.has_value());
		auto maybe_i = tau_api::get_interpreter("always o[t] = i[t].");
		REQUIRE(maybe_i.has_value());
		auto& i = maybe_i.value();
		const size_t revision = tau_api::spec_revision(i);
		const std::string spec = tau_api::current_spec(i);
		auto refused = [](const auto& verdict) {
			std::ostringstream os;
			os << verdict.report();
			INFO(os.str());
			return verdict.has_value() && !verdict.value()
				&& os.str().find("y is a free variable")
					!= std::string::npos;
		};
		CHECK(refused(tau_api::can_extend(i, "always fvp_open(o2[t]:tau)")));
		CHECK(refused(tau_api::update(i, "always fvp_open(o2[t]:tau)")));
		CHECK(tau_api::spec_revision(i) == revision);
		CHECK(tau_api::current_spec(i) == spec);
	}

	TEST_CASE("an update calling a registered function with a free "
			"variable is refused") {
		REQUIRE(tau_api::get_definition("fvf_open(x:tau) := x & y")
			.has_value());
		auto maybe_i = tau_api::get_interpreter("always o[t] = i[t].");
		REQUIRE(maybe_i.has_value());
		auto& i = maybe_i.value();
		const size_t revision = tau_api::spec_revision(i);
		const std::string spec = tau_api::current_spec(i);
		auto refused = [](const auto& verdict) {
			std::ostringstream os;
			os << verdict.report();
			INFO(os.str());
			return verdict.has_value() && !verdict.value()
				&& os.str().find("y is a free variable")
					!= std::string::npos;
		};
		CHECK(refused(tau_api::can_extend(i, "always o2[t]:tau = fvf_open(1)")));
		CHECK(refused(tau_api::update(i, "always o2[t]:tau = fvf_open(1)")));
		CHECK(tau_api::spec_revision(i) == revision);
		CHECK(tau_api::current_spec(i) == spec);
	}

	TEST_CASE("an update calling a closed registered predicate is "
			"applied") {
		REQUIRE(tau_api::get_definition("fvp_closed(x:tau) := x = 0")
			.has_value());
		auto maybe_i = tau_api::get_interpreter("always o[t] = i[t].");
		REQUIRE(maybe_i.has_value());
		auto& i = maybe_i.value();
		const size_t revision = tau_api::spec_revision(i);
		auto applied = [](const auto& verdict) {
			std::ostringstream os;
			os << verdict.report();
			INFO(os.str());
			return verdict.has_value() && verdict.value()
				&& os.str().find("free variable") == std::string::npos;
		};
		CHECK(applied(tau_api::can_extend(i, "always fvp_closed(o2[t]:tau)")));
		CHECK(applied(tau_api::update(i, "always fvp_closed(o2[t]:tau)")));
		CHECK(tau_api::spec_revision(i) != revision);
	}

	// The same check runs before realizable: the REPL refuses each open
	// case below with "y is a free variable" and answers T to the closed
	// one.
	TEST_CASE("realizable refuses a free variable of a definition body") {
		auto names_y = [](const auto& verdict) {
			const auto& rep = verdict.report();
			for (const auto& n : rep.nodes())
				if (n.tag == code::invalid_argument
					&& rep.str(n.key).find("y is a free variable")
						!= std::string_view::npos) return true;
			return false;
		};
		auto own = tau_api::realizable(
			"rfv_p(x:tau) := x = y. always rfv_p(o[t]:tau).");
		CHECK(!own.has_value());
		CHECK(names_y(own));
		REQUIRE(tau_api::get_definition("rfv_q(x:tau) := x = y")
			.has_value());
		auto registered = tau_api::realizable("always rfv_q(o[t]:tau).");
		CHECK(!registered.has_value());
		CHECK(names_y(registered));
		auto closed = tau_api::realizable(
			"rfv_c(x:tau) := x = 0. always rfv_c(o[t]:tau).");
		REQUIRE(closed.has_value());
		CHECK(closed.value());
	}

	// A revision that is a term, not a formula, is a parse error, as the
	// contract of can_extend and update says, also when it has a free
	// variable. The tip before answered false with the free-variable
	// warning.
	TEST_CASE("an update that is a term is a parse error") {
		auto maybe_i = tau_api::get_interpreter("G(o[t] = i[t]).");
		REQUIRE(maybe_i.has_value());
		auto& i = maybe_i.value();
		const size_t revision = tau_api::spec_revision(i);
		const std::string spec = tau_api::current_spec(i);
		auto parse_error = [](const auto& verdict) {
			std::ostringstream os;
			os << verdict.report();
			INFO(os.str());
			return !verdict.has_value()
				&& report_has_code(verdict.report(),
					code::parse_error);
		};
		CHECK(parse_error(tau_api::can_extend(i, "y:sbf")));
		CHECK(parse_error(tau_api::update(i, "y:sbf")));
		CHECK(tau_api::spec_revision(i) == revision);
		CHECK(tau_api::current_spec(i) == spec);
	}

	// A stream a revision names without a type is the run's stream of
	// that name, of the run's type; one the run does not have is tau, the
	// default type, as in the specification the interpreter was built
	// from. Stream types are global, so each case has streams of its own.
	template <typename R>
	bool revision_accepted(const R& verdict) {
		const bool accepted = verdict.has_value() && verdict.value();
		if (!accepted) {
			std::ostringstream os;
			os << verdict.report();
			MESSAGE(os.str());
		}
		return accepted;
	}

	TEST_CASE("an update reads an untyped output stream as tau") {
		auto maybe_i = tau_api::get_interpreter("always orev1[t] = 0.");
		REQUIRE(maybe_i.has_value());
		auto& i = maybe_i.value();
		const size_t revision = tau_api::spec_revision(i);
		CHECK(revision_accepted(tau_api::can_extend(i, "always orev1[t] = 1")));
		CHECK(revision_accepted(tau_api::update(i, "always orev1[t] = 1")));
		CHECK(tau_api::spec_revision(i) == revision + 1);
		const std::string spec = tau_api::current_spec(i);
		CHECK(spec.find("orev1[t]:tau") != std::string::npos);
		CHECK(spec.find(":nat") == std::string::npos);
	}

	TEST_CASE("an update reads an untyped input stream as tau") {
		auto maybe_i = tau_api::get_interpreter(
			"always orev2[t] = irev2[t].");
		REQUIRE(maybe_i.has_value());
		auto& i = maybe_i.value();
		const size_t revision = tau_api::spec_revision(i);
		const std::string psi = "always orev2[t] = irev2[t]'";
		CHECK(revision_accepted(tau_api::can_extend(i, psi)));
		CHECK(revision_accepted(tau_api::update(i, psi)));
		CHECK(tau_api::spec_revision(i) == revision + 1);
	}

#ifdef TAU_PACK_HAS_BA_SBF
	TEST_CASE("an update reads a new untyped stream as tau") {
		auto maybe_i = tau_api::get_interpreter("always orev3[t]:sbf = 0.");
		REQUIRE(maybe_i.has_value());
		auto& i = maybe_i.value();
		const size_t revision = tau_api::spec_revision(i);
		const std::string psi = "always (orev3[t]:sbf = 0 && orev4[t] = 1)";
		CHECK(revision_accepted(tau_api::can_extend(i, psi)));
		CHECK(revision_accepted(tau_api::update(i, psi)));
		CHECK(tau_api::spec_revision(i) == revision + 1);
		CHECK(tau_api::current_spec(i).find("orev4[t]:tau")
			!= std::string::npos);
	}

	TEST_CASE("an update with typed streams is accepted") {
		auto maybe_i = tau_api::get_interpreter("always orev5[t]:sbf = 0.");
		REQUIRE(maybe_i.has_value());
		auto& i = maybe_i.value();
		const size_t revision = tau_api::spec_revision(i);
		const std::string psi = "always orev5[t]:sbf = 1";
		CHECK(revision_accepted(tau_api::can_extend(i, psi)));
		CHECK(revision_accepted(tau_api::update(i, psi)));
		CHECK(tau_api::spec_revision(i) == revision + 1);
	}

	// A stream the running spec types otherwise than a revision annotates
	// it is a type error naming the stream and both types.
	TEST_CASE("an update typing a stream otherwise than the running spec "
		"is a type error")
	{
		auto maybe_i = tau_api::get_interpreter("always orev6[t]:sbf = 0.");
		REQUIRE(maybe_i.has_value());
		auto& i = maybe_i.value();
		const size_t revision = tau_api::spec_revision(i);
		const std::string spec = tau_api::current_spec(i);
		auto refused = [](const auto& verdict) {
			std::ostringstream os;
			os << verdict.report();
			const std::string text = os.str();
			const bool ok = !verdict.has_value()
				&& report_has_code(verdict.report(), code::type_error)
				&& text.find("orev6:tau in the update, orev6:sbf in the run")
					!= std::string::npos;
			if (!ok) MESSAGE(text);
			return ok;
		};
		const char* psi = "always orev6[t]:tau = 1";
		CHECK(refused(tau_api::can_extend(i, psi)));
		CHECK(refused(tau_api::update(i, psi)));
		CHECK(tau_api::spec_revision(i) == revision);
		CHECK(tau_api::current_spec(i) == spec);
	}

	// UNVERIFIED (derived by hand 21 Dec 2026, not run). The streams of a
	// revision are the streams of the run (one namespace, one type per
	// stream): orev6b, named without a type, is the run's sbf stream, as
	// in a step input or a constant of type tau, so the revision is
	// accepted and applied once. A stream the run does not have (orev6c)
	// is tau, the default type, and is accepted beside it. Before, the
	// revision was typed by itself, orev6b was tau, and both calls were
	// refused with `orev6b:tau in the update, orev6b:sbf in the run`.
	TEST_CASE("an update naming a running stream without a type takes "
		"the run's type")
	{
		auto maybe_i = tau_api::get_interpreter("always orev6b[t]:sbf = 0.");
		REQUIRE(maybe_i.has_value());
		auto& i = maybe_i.value();
		const size_t revision = tau_api::spec_revision(i);
		auto text_of = [](const auto& r) {
			std::ostringstream os;
			os << r.report();
			return os.str();
		};
		const std::string psi = "always orev6b[t] = 1";
		auto dry = tau_api::can_extend(i, psi);
		CHECK(text_of(dry).find("in the update") == std::string::npos);
		CHECK(revision_accepted(dry));
		auto done = tau_api::update(i, psi);
		CHECK(text_of(done).find("in the update") == std::string::npos);
		CHECK(revision_accepted(done));
		CHECK(tau_api::spec_revision(i) == revision + 1);
		auto beside = tau_api::update(i,
			"always (orev6b[t] = 1 && orev6c[t] = 0)");
		CHECK(text_of(beside).find("in the update") == std::string::npos);
		CHECK(revision_accepted(beside));
	}

	// A value of a tau stream is typed as a revision is: the update stream
	// u reads it as one. A stream of the run that it annotates with
	// another type is a type error, and the step is not taken.
	// UNVERIFIED (re-derived by hand 21 Dec 2026, not run): a stream it
	// names without a type is the run's stream of that name, of the run's
	// sbf type (one namespace of streams), so `always orev7[t] = 1.` is
	// taken as `always orev7[t]:sbf = 1.` is, and the revision is applied
	// once. Before, the value was typed by itself, orev7 was tau there,
	// and that input was refused with the type error as well.
	TEST_CASE("a step input typing a stream otherwise than the running spec "
		"is a type error")
	{
		auto maybe_i = tau_api::get_interpreter(
			"always (u[t] = irev7[t] && orev7[t]:sbf = 0).");
		REQUIRE(maybe_i.has_value());
		auto& i = maybe_i.value();
		const size_t revision = tau_api::spec_revision(i);
		auto needed = tau_api::get_inputs_for_step(i);
		REQUIRE(needed.has_value());
		REQUIRE(needed.value().size() == 1);
		const stream_at at = needed.value().front();
		auto step_with = [&](const std::string& value) {
			std::map<stream_at, std::string> inputs{ { at, value } };
			return tau_api::step(i, inputs, false);
		};
		auto text_of = [](const auto& r) {
			std::ostringstream os;
			os << r.report();
			return os.str();
		};
		auto annotated = step_with("always orev7[t]:tau = 1.");
		CHECK(!annotated.has_value());
		CHECK(report_has_code(annotated.report(), code::type_error));
		CHECK(text_of(annotated).find(
			"orev7:tau in the input, orev7:sbf in the run")
				!= std::string::npos);
		CHECK(tau_api::spec_revision(i) == revision);
		auto untyped = step_with("always orev7[t] = 1.");
		if (!untyped.has_value()) MESSAGE(text_of(untyped));
		CHECK(untyped.has_value());
		CHECK(text_of(untyped).find("in the input") == std::string::npos);
		CHECK(tau_api::spec_revision(i) == revision + 1);
	}

	// UNVERIFIED (derived by hand 21 Dec 2026, not run). The streams of a
	// constant of type tau are the streams of the formula around it (one
	// namespace, one type per stream): the constant's orev9, named without
	// a type, is the run's sbf orev9, the type the formula's inference
	// gives it while the constant is read. The step writes orev9[0] = 0
	// and the update on u, which is applied: the specification is revised
	// once and no type error is warned. Before, the constant was typed by
	// itself, its orev9 was tau, and the update was declined with the
	// warning `orev9:tau in the update, orev9:sbf in the run`.
	TEST_CASE("a step whose specification writes an update of its own "
		"stream applies it")
	{
		auto maybe_i = tau_api::get_interpreter("always (orev9[t]:sbf = 0 "
			"&& u[t] = { always orev9[t] = 1 }:tau).");
		REQUIRE(maybe_i.has_value());
		auto& i = maybe_i.value();
		const size_t revision = tau_api::spec_revision(i);
		auto r = tau_api::step_noninteractive(i);
		std::string warnings;
		r.report().print(idni::diagnostics::sinks{ .error = {},
			.warning = [&](std::string_view l) { warnings += l; },
			.info = {} });
		CHECK(r.has_value());
		CHECK(warnings.find("in the update") == std::string::npos);
		if (r.has_value())
			CHECK(r.value().count(stream_at{ "orev9", 0 }) == 1);
		CHECK(tau_api::spec_revision(i) == revision + 1);
	}

	// An uninterpreted constant is one symbol of one type for the whole
	// run. A revision or a step input that names a constant of the run
	// with another type, tau when it gives none, is a type error naming
	// the constant and both types, as for a stream.
	TEST_CASE("an update naming a constant of the run with another type "
		"is a type error")
	{
		auto maybe_i = tau_api::get_interpreter(
			"always orev20[t]:sbf = <:crev20>.");
		REQUIRE(maybe_i.has_value());
		auto& i = maybe_i.value();
		const size_t revision = tau_api::spec_revision(i);
		const std::string spec = tau_api::current_spec(i);
		auto refused = [](const auto& verdict) {
			std::ostringstream os;
			os << verdict.report();
			const std::string text = os.str();
			const bool ok = !verdict.has_value()
				&& report_has_code(verdict.report(), code::type_error)
				&& text.find("<:crev20>:tau in the update, "
					"<:crev20>:sbf in the run") != std::string::npos;
			if (!ok) MESSAGE(text);
			return ok;
		};
		for (const std::string psi : { "always orev21[t] = <:crev20>",
			"always orev21[t]:tau = <:crev20>:tau" })
		{
			CAPTURE(psi);
			CHECK(refused(tau_api::can_extend(i, psi)));
			CHECK(refused(tau_api::update(i, psi)));
			CHECK(tau_api::spec_revision(i) == revision);
			CHECK(tau_api::current_spec(i) == spec);
		}
		const std::string typed = "always orev25[t]:sbf = <:crev20>:sbf";
		CHECK(revision_accepted(tau_api::can_extend(i, typed)));
		CHECK(revision_accepted(tau_api::update(i, typed)));
		CHECK(tau_api::spec_revision(i) == revision + 1);
	}

	TEST_CASE("a step input naming a constant of the run with another type "
		"is a type error")
	{
		auto maybe_i = tau_api::get_interpreter(
			"always (u[t] = irev22[t] && orev22[t]:sbf = <:crev22>).");
		REQUIRE(maybe_i.has_value());
		auto& i = maybe_i.value();
		const size_t revision = tau_api::spec_revision(i);
		auto needed = tau_api::get_inputs_for_step(i);
		REQUIRE(needed.has_value());
		REQUIRE(needed.value().size() == 1);
		const stream_at at = needed.value().front();
		auto step_with = [&](const std::string& value) {
			std::map<stream_at, std::string> inputs{ { at, value } };
			return tau_api::step(i, inputs, false);
		};
		auto text_of = [](const auto& r) {
			std::ostringstream os;
			os << r.report();
			return os.str();
		};
		auto untyped = step_with("always orev23[t] = <:crev22>.");
		CHECK(!untyped.has_value());
		CHECK(report_has_code(untyped.report(), code::type_error));
		CHECK(text_of(untyped).find(
			"<:crev22>:tau in the input, <:crev22>:sbf in the run")
				!= std::string::npos);
		CHECK(tau_api::spec_revision(i) == revision);
		auto typed = step_with("always orev24[t]:sbf = <:crev22>:sbf.");
		if (!typed.has_value()) MESSAGE(text_of(typed));
		CHECK(typed.has_value());
		CHECK(tau_api::spec_revision(i) == revision + 1);
	}
#endif // TAU_PACK_HAS_BA_SBF

	TEST_CASE("with remapped streams") {

		// Remap input and output streams from default console to custom streams
		std::vector<std::string> i_values = { "T", "F", "T" };
		auto i_stream = std::make_shared<vector_input_stream>(i_values);
		auto o_stream = std::make_shared<vector_output_stream>();
		interpreter_options opts;
		opts.input_remaps["i"] = i_stream;
		opts.output_remaps["o"] = o_stream;

		// Make the interpreter for a given specification as string
		auto maybe_i = tau_api::get_interpreter("G(o[t] = i[t]).", opts);
		CHECK(maybe_i.has_value());
		auto& i = maybe_i.value();

		size_t step = 0;
		while (step < 3) {

			DBG(TAU_LOG_TRACE << "Step " << step;)
			step++;

			// Step the interpreter and retrieve outputs
			auto maybe_outputs = tau_api::step(i);
			CHECK(maybe_outputs.has_value());
			auto outputs = maybe_outputs.value();

#ifdef DEBUG
			TAU_LOG_TRACE << "Outputs:";
			if (outputs.empty()) TAU_LOG_TRACE << "No outputs";
			for (auto& [output_at, value] : outputs)
				TAU_LOG_TRACE << output_at.name << "[" << output_at.time_point << "] = `" << value << "`";
#endif
		}

		auto o_values = o_stream->get_values();
#ifdef DEBUG
		std::stringstream ss;
		ss << "Input values: [ ";
		for (size_t t = 0; t < i_values.size(); ++t)
			ss << (t > 0 ? ", " : " ") << i_values[t];
		ss << " ]";
		TAU_LOG_TRACE << ss.str();
		ss.str("");
		ss << "Output values: [ ";
		for (size_t t = 0; t < o_values.size(); ++t)
			ss << (t > 0 ? ", " : " ") << o_values[t];
		ss << " ]";
		TAU_LOG_TRACE << ss.str();
#endif
		CHECK( o_values.size() == i_values.size() );
		CHECK( o_values == i_values );
	}

#ifdef TAU_PACK_HAS_BA_SBF
	// The lookback read set stops scanning once every input was found and
	// skips formulas holding none of them. Pins the exact read set: ilb[t]
	// is found only by the lookahead step (ilb[t-1]), and ila[1] drops out
	// once the committed ilb[0] = 1 is substituted (1 | ila[1] = 1). The
	// stream names are this test's own: definitions persist across tests.
	// Written in the forward form: every statement starts at step 0, so
	// ola[t] = ila[t] | ilb[t-1] would read ilb before step 0 and be
	// refused; the forward form is read back as that clause delayed one
	// step, which starts at step 1 as the clause did before, with no time
	// constraint (a guard would add a flag stream and its reads).
	TEST_CASE("get_inputs_for_step keeps lookahead inputs and drops "
		  "inputs the committed memory decides")
	{
		auto maybe_i = tau_api::get_interpreter(
			"G (ola[t+1]:sbf = ila[t+1]:sbf | ilb[t]:sbf).");
		REQUIRE(maybe_i.has_value());
		auto& i = maybe_i.value();
		const std::vector<std::vector<std::string>> expected = {
			{ "ilb" }, { "ilb" }, { "ila", "ilb" } };
		std::vector<std::string> outs;
		for (size_t step = 0; step < expected.size(); ++step) {
			auto inputs = tau_api::get_inputs_for_step(i);
			REQUIRE(inputs.has_value());
			std::vector<std::string> names;
			std::map<stream_at, std::string> assigned;
			for (auto& at : inputs.value()) {
				names.push_back(at.name);
				CHECK(at.time_point == step);
				// ila is always 0, ilb is 1 at step 0 and 0 afterwards
				assigned[at] = at.name == "ilb" && step == 0
					? "1" : "0";
			}
			std::sort(names.begin(), names.end());
			CHECK(names == expected[step]);
			auto o = tau_api::step(i, assigned);
			REQUIRE(o.has_value());
			REQUIRE(o.value().contains({ "ola", step }));
			outs.push_back(o.value().at({ "ola", step }));
		}
		CHECK(outs[1] == "1");
		CHECK(outs[2] == "0");
	}
#endif // TAU_PACK_HAS_BA_SBF
}

// NF-1 / NF-2 regression: api::boole_normal_form(const std::string&) used
// get_spec_or_term, so it handed a `spec` node to a function that requires a
// wff and aborted on *every* well-formed input; and boole_normal_form's own
// is_atomic admits bf_lt/bf_lteq while its two consumers asserted bf_eq, so a
// bitvector comparison aborted too. Both were Debug-only aborts (the asserts do
// not exist in Release) and neither had a test, because the only existing test
// for this entry point feeds it malformed strings.
TEST_SUITE("Tau API - boole_normal_form regressions") {

	TEST_CASE_FIXTURE(api_fixture, "NF-1: valid input no longer aborts") {
		auto eq = tau_api::boole_normal_form("x = 0");
		REQUIRE( eq.has_value() );
		CHECK( *eq == "x = 0" );
		auto taut = tau_api::boole_normal_form("x = 0 || x != 0");
		REQUIRE( taut.has_value() );
		CHECK( *taut == "T" );
		auto contra = tau_api::boole_normal_form("x = 0 && x != 0");
		REQUIRE( contra.has_value() );
		CHECK( *contra == "F" );
		auto reduced = tau_api::boole_normal_form("xy|xy' = 0");
		REQUIRE( reduced.has_value() );
		CHECK( *reduced == "x = 0" );
	}

#ifdef TAU_PACK_HAS_BA_BV
	TEST_CASE_FIXTURE(api_fixture, "NF-2: bitvector comparisons no longer abort") {
		// Non-bv `<` is expanded by the construction hooks, but a bv one is
		// not, so it reaches the BDD-variable selection as a bf_lt.
		for (const char* s : { "x:bv[8] < y:bv[8]", "x:bv[8] <= y:bv[8]",
					"x:bv[8] > y:bv[8]", "x:bv[8] != y:bv[8]",
					"x:bv[8] < y:bv[8] && z = 0" }) {
			CAPTURE(s);
			auto r = tau_api::boole_normal_form(s);
			CHECK( r.has_value() );
		}
	}
#endif // TAU_PACK_HAS_BA_BV

	TEST_CASE_FIXTURE(api_fixture, "malformed input still rejected") {
		for (const char* s : { "", "x ) ( invalid !!!", "o[t] =" })
			CHECK( !tau_api::boole_normal_form(s).has_value() );
	}
}

// The success return of each string entry point, beside the malformed input
// of the suites above (AP-8). Where the exact output string is stable it is
// asserted directly, as in the boole_normal_form cases above; otherwise what
// comes out must parse back in.
TEST_SUITE("Tau API - string - normal form success paths") {

	TEST_CASE_FIXTURE(api_fixture, "dnf / cnf / nnf return re-parseable formulas") {
		for (const char* s : { "x = 0 && (y = 0 || z = 0)",
					"x = 0 || y = 0",
					"!(x = 0 && y = 0)" }) {
			CAPTURE(s);
			auto d = tau_api::dnf(s);
			REQUIRE( d.has_value() );
			CHECK( tau_api::is_formula(*d).value_or(false) );
			auto c = tau_api::cnf(s);
			REQUIRE( c.has_value() );
			CHECK( tau_api::is_formula(*c).value_or(false) );
			auto n = tau_api::nnf(s);
			REQUIRE( n.has_value() );
			CHECK( tau_api::is_formula(*n).value_or(false) );
		}
	}

	TEST_CASE_FIXTURE(api_fixture, "normalize_formula reduces a tautology") {
		auto taut = tau_api::normalize_formula("x = 0 || x != 0");
		REQUIRE( taut.has_value() );
		CHECK( *taut == "T" );
		auto contra = tau_api::normalize_formula("x = 0 && x != 0");
		REQUIRE( contra.has_value() );
		CHECK( *contra == "F" );
	}

	TEST_CASE_FIXTURE(api_fixture, "normalize_term returns a re-parseable term") {
		auto t = tau_api::normalize_term("x & x");
		REQUIRE( t.has_value() );
		CHECK( tau_api::is_term(*t).value_or(false) );
	}

	TEST_CASE_FIXTURE(api_fixture, "syntactic simplification success paths") {
		auto term = tau_api::syntactic_term_simplification("x & x");
		REQUIRE( term.has_value() );
		CHECK( tau_api::is_term(*term).value_or(false) );

		auto fm = tau_api::syntactic_formula_simplification(
			"x = 0 && x = 0");
		REQUIRE( fm.has_value() );
		CHECK( tau_api::is_formula(*fm).value_or(false) );
	}

	TEST_CASE_FIXTURE(api_fixture, "simplify success path") {
		auto s = tau_api::simplify("x & x", true);
		REQUIRE( s.has_value() );
		auto s2 = tau_api::simplify("x & x", false);
		REQUIRE( s2.has_value() );
	}
}

TEST_SUITE("Tau API - string - quantifier handling success paths") {

	TEST_CASE_FIXTURE(api_fixture, "anti_prenex returns a re-parseable formula") {
		auto a = tau_api::anti_prenex("ex x (x = 0 && y = 0)");
		REQUIRE( a.has_value() );
		CHECK( tau_api::is_formula(*a).value_or(false) );
	}

	// eliminate_quantifiers applies the definitions, then eliminates.
	TEST_CASE_FIXTURE(api_fixture, "eliminate_quantifiers removes the quantifier") {
		auto r = tau_api::eliminate_quantifiers("ex x x = 0");
		REQUIRE( r.has_value() );
		CHECK( tau_api::is_formula(*r).value_or(false) );
		CHECK( r->find("ex ") == std::string::npos );

		auto r2 = tau_api::eliminate_quantifiers("all x (x = 0 || x != 0)");
		REQUIRE( r2.has_value() );
		CHECK( r2->find("all ") == std::string::npos );
	}
}

TEST_SUITE("Tau API - string - substitution success paths") {

	TEST_CASE_FIXTURE(api_fixture, "substitute one term for another") {
		auto r = tau_api::substitute("x + y", "x", "z");
		REQUIRE( r.has_value() );
		CHECK( tau_api::is_term(*r).value_or(false) );
		CHECK( r->find('z') != std::string::npos );
		CHECK( r->find('x') == std::string::npos );
	}

	// The map overload loops, substituting each pair in turn.
	TEST_CASE_FIXTURE(api_fixture, "substitute several terms at once") {
		auto r = tau_api::substitute("x + y",
			std::map<std::string, std::string>{ {"x", "z"}, {"y", "w"} });
		REQUIRE( r.has_value() );
		CHECK( tau_api::is_term(*r).value_or(false) );
		CHECK( r->find('z') != std::string::npos );
		CHECK( r->find('w') != std::string::npos );
	}

	TEST_CASE_FIXTURE(api_fixture, "substitute rejects malformed arguments") {
		// Each of the three parse sites in the three-argument overload.
		CHECK( !tau_api::substitute("! ) (", "x", "z").has_value() );
		CHECK( !tau_api::substitute("x + y", "! ) (", "z").has_value() );
		CHECK( !tau_api::substitute("x + y", "x", "! ) (").has_value() );
	}

	TEST_CASE_FIXTURE(api_fixture, "substitute rejects a malformed pair") {
		CHECK( !tau_api::substitute("x + y",
			std::map<std::string, std::string>{ {"x", "! ) ("} })
			.has_value() );
		CHECK( !tau_api::substitute("x + y",
			std::map<std::string, std::string>{ {"! ) (", "z"} })
			.has_value() );
	}

	TEST_CASE_FIXTURE(api_fixture, "substitute rejects one pattern replaced twice") {
		auto r = tau_api::substitute("x + y",
			std::map<std::string, std::string>{ {"x", "z"}, {"(x)", "w"} });
		CHECK( !r.has_value() );
		CHECK( report_has_code(r.report(), code::invalid_argument) );
		// The same replacement under two spellings is one substitution.
		auto same = tau_api::substitute("x + y",
			std::map<std::string, std::string>{ {"x", "z"}, {"(x)", "z"} });
		REQUIRE( same.has_value() );
		CHECK( same->find('z') != std::string::npos );
	}

	// apply_defs' success return was uncovered: the existing tests only feed
	// it malformed definitions.
	TEST_CASE_FIXTURE(api_fixture, "apply_defs expands a valid definition") {
		auto r = tau_api::apply_defs(
			std::set<std::string>{ "f(x) := x + 1" }, "f(y)");
		REQUIRE( r.has_value() );
		CHECK( *r == "y+1" );
	}
}

TEST_SUITE("Tau API - string - solving success paths") {

	// solve/lgrs each build a std::map<std::string, std::string> from the
	// tref-level solution; those five-line blocks were entirely uncovered.
	TEST_CASE_FIXTURE(api_fixture, "solve returns a variable to value map") {
		auto s = tau_api::solve("x = 0");
		REQUIRE( s.has_value() );
		CHECK( !s->empty() );
		for (const auto& [var, val] : *s) {
			CAPTURE(var);
			CAPTURE(val);
			CHECK( !var.empty() );
		}
	}

	// The string-level solve(formula, mode) overload's success path.
	// Typed sbf so the untyped default (tau, whose zero renders as "F")
	// does not change what "0" is checking here.
	TEST_CASE_FIXTURE(api_fixture, "solve with a mode renders the solution to strings") {
		auto s = tau_api::solve("x:sbf = 0", solver_mode::general);
		REQUIRE( s.has_value() );
		REQUIRE( s.value().size() == 1 );
		CHECK( s.value().begin()->first == "x" );
		CHECK( s.value().begin()->second == "0" );
	}

	// lgrs takes one equation between Boolean terms: a disjunction of two is
	// an invalid argument, and the message names what lgrs takes.
	TEST_CASE_FIXTURE(api_fixture, "lgrs rejects a non-equality gracefully") {
		auto r = tau_api::lgrs("x = 0 || y = 0");
		CHECK( !r.has_value() );
		CHECK( report_has_code(r.report(), code::invalid_argument) );
		std::stringstream ss;
		ss << r.report();
		CHECK( ss.str().find("lgrs takes one equation between Boolean "
			"terms") != std::string::npos );
	}

	// A single equality is the ordinary case: lgrs builds the general
	// solution and renders it to strings. Typed sbf so the untyped default
	// (tau, whose zero renders as "F") does not change what "0" is checking.
	TEST_CASE_FIXTURE(api_fixture, "lgrs renders the solution to strings") {
		auto s = tau_api::lgrs("x:sbf = 0");
		REQUIRE( s.has_value() );
		REQUIRE( s.value().size() == 1 );
		CHECK( s.value().begin()->first == "x" );
		CHECK( s.value().begin()->second == "0" );
	}

	// An equation that folds to T or F (here already while it is parsed) is
	// answered: T by the identity on the free variables left (none here),
	// F by code::unsat. devel 4641b3a1b refused both as invalid arguments.
	TEST_CASE_FIXTURE(api_fixture, "lgrs answers an equation that folds to T or F") {
		auto t = tau_api::lgrs("x:sbf = x:sbf");
		REQUIRE( t.has_value() );
		CHECK( t.value().empty() );
		auto f = tau_api::lgrs("{a}:sbf = 0:sbf");
		REQUIRE( !f.has_value() );
		CHECK( report_has_code(f.report(), code::unsat) );
		CHECK( !report_has_code(f.report(), code::invalid_argument) );
	}

	TEST_CASE_FIXTURE(api_fixture, "solve and lgrs reject a temporal formula alike") {
		for (const char* s : { "always x = 0", "sometimes x = 0" }) {
			CAPTURE(s);
			auto solved = tau_api::solve(s);
			auto lgrs = tau_api::lgrs(s);
			CHECK( !solved.has_value() );
			CHECK( !lgrs.has_value() );
			std::stringstream ss_solved, ss_lgrs;
			ss_solved << solved.report();
			ss_lgrs << lgrs.report();
			CHECK( ss_solved.str().find("temporal quantifier")
				!= std::string::npos );
			CHECK( ss_lgrs.str().find("temporal quantifier")
				!= std::string::npos );
		}
	}

	TEST_CASE_FIXTURE(api_fixture, "solve and lgrs reject malformed input") {
		for (const char* s : { "", "x ) ( invalid !!!" }) {
			CAPTURE(s);
			CHECK( !tau_api::solve(s).has_value() );
			CHECK( !tau_api::lgrs(s).has_value() );
		}
	}
}

TEST_SUITE("Tau API - string - rejected stream") {

	// A spec naming a stream that is neither an input nor an output is
	// rejected and leaves nothing behind for the specs given after it.
	TEST_CASE("a rejected stream name does not poison later specs") {
		for (const char* bad : { "o[t] = i[t] | k[t].", "o[t] = k[0]." }) {
			CAPTURE(bad);
			auto rejected = tau_api::get_interpreter(bad);
			CHECK( !rejected.has_value() );
			auto accepted = tau_api::get_interpreter("G(o[t] = i[t]).");
			CHECK_MESSAGE( accepted.has_value(), accepted.report() );
		}
	}
}

TEST_SUITE("Tau API - string - step error paths") {

	// step() looks each supplied input name up in the interpreter's context
	// and bails when it is absent. Previously uncovered.
	TEST_CASE("step rejects an unknown input stream name") {
		auto maybe_i = tau_api::get_interpreter("G(o[t] = i[t]).");
		REQUIRE( maybe_i.has_value() );
		auto& i = maybe_i.value();
		std::map<stream_at, std::string> inputs;
		inputs[stream_at{ "no_such_stream", 0 }] = "T.";
		CHECK( !tau_api::step(i, inputs).has_value() );
	}

	// step() takes the inputs interpreter::step would read: each at the
	// current time point, none missing.
	TEST_CASE("step rejects a missing input") {
		auto maybe_i = tau_api::get_interpreter(
			"always (oa[t] = ia[t] | ib[t]).");
		REQUIRE_MESSAGE( maybe_i.has_value(), maybe_i.report() );
		auto& i = maybe_i.value();
		std::map<stream_at, std::string> inputs;
		inputs[stream_at{ "ia", 0 }] = "T.";
		auto r = tau_api::step(i, inputs, /*interactive=*/false);
		CHECK( !r.has_value() );
		CHECK( report_has_code(r.report(), code::invalid_input_stream) );
		CHECK( i.time_point == 0 );
		inputs[stream_at{ "ib", 0 }] = "T.";
		CHECK( tau_api::step(i, inputs, false).has_value() );
	}

	TEST_CASE("step rejects an input at another time point") {
		auto maybe_i = tau_api::get_interpreter("G(o[t] = i[t]).");
		REQUIRE( maybe_i.has_value() );
		auto& i = maybe_i.value();
		REQUIRE( tau_api::step(i, {{ stream_at{ "i", 0 }, "T." }}, false)
			.has_value() );
		for (size_t t : { size_t{0}, size_t{2} }) {
			CAPTURE(t);
			auto r = tau_api::step(i,
				{{ stream_at{ "i", 1 }, "F." }, { stream_at{ "i", t }, "T." }},
				false);
			CHECK( !r.has_value() );
			CHECK( report_has_code(r.report(), code::invalid_argument) );
		}
		CHECK( i.time_point == 1 );
	}

#ifdef TAU_PACK_HAS_BA_SBF
	TEST_CASE("step names a tuple stream supplied as a whole") {
		auto maybe_i = tau_api::get_interpreter(
			"type Ps = {a: sbf, b: sbf}. ips:Ps := in console. "
			"ops:Ps := out console. always (ops[t] = ips[t]).");
		REQUIRE_MESSAGE( maybe_i.has_value(), maybe_i.report() );
		auto& i = maybe_i.value();
		auto r = tau_api::step(i,
			{{ stream_at{ "ips", 0 }, "{ a: \"1\", b: \"0\" }" }}, false);
		CHECK( !r.has_value() );
		std::stringstream ss;
		ss << r.report();
		CHECK( ss.str().find("tuple stream") != std::string::npos );
	}
#endif // TAU_PACK_HAS_BA_SBF

	// A syntactically valid stream name with an unparseable value hits the
	// "Failed to parse input value" branch. The BA's own parse failure
	// must survive as a report node in its own right, and step's own
	// node must name which stream and time point were refused.
	TEST_CASE("step rejects an unparseable input value") {
		auto maybe_i = tau_api::get_interpreter("G(o[t] = i[t]).");
		REQUIRE( maybe_i.has_value() );
		auto& i = maybe_i.value();
		std::map<stream_at, std::string> inputs;
		inputs[stream_at{ "i", 0 }] = "! ) ( not a constant";
		auto r = tau_api::step(i, inputs);
		CHECK( !r.has_value() );
		CHECK( report_has_code(r.report(), code::parse_error) );

		bool found_ba_cause = false;
		bool found_step_summary = false;
		bool found_name_attr = false;
		bool found_time_point_attr = false;
		for (const auto& n : r.report().nodes()) {
			if (n.tag != code::parse_error) continue;
			std::string msg(r.report().str(n.key));
			if (msg.starts_with("Failed to parse input value"))
				found_step_summary = true;
			else if (!msg.empty())
				found_ba_cause = true;
			if (auto name = node_attr_text(r.report(), n, tau_lang::label::name)) {
				found_name_attr = true;
				CHECK( *name == "i" );
			}
			if (auto tp = node_attr_value(r.report(), n, tau_lang::label::time_point)) {
				found_time_point_attr = true;
				CHECK( *tp == 0 );
			}
		}
		// the BA's own reason (e.g. a parser error) is preserved as its
		// own node, distinct from step's summary line
		CHECK( found_ba_cause );
		CHECK( found_step_summary );
		CHECK( found_name_attr );
		CHECK( found_time_point_attr );
	}

	// A value written as a spec writes a constant, `{ v }` or `{ v }:T`,
	// reads as v when T is the type of the stream. Stream types last for the
	// process, so each case names its own streams.
	TEST_CASE("step reads a braced input value") {
		for (const char* v : { "{ x }", "{ x }:sbf", " { x } : sbf ", "{ x }:sbf." }) {
			CAPTURE(v);
			auto maybe_i = tau_api::get_interpreter(
				"always (osbf_braced[t]:sbf = isbf_braced[t]:sbf).");
			REQUIRE( maybe_i.has_value() );
			std::map<stream_at, std::string> inputs;
			inputs[stream_at{ "isbf_braced", 0 }] = v;
			auto r = tau_api::step(maybe_i.value(), inputs);
			REQUIRE( r.has_value() );
			CHECK( r.value()[stream_at{ "osbf_braced", 0 }] == "x" );
		}
	}

	// A value that is not exactly one braced constant goes to the BA parser
	// as it is written.
	TEST_CASE("split_braced_constant takes one braced constant only") {
		using tau_lang::split_braced_constant;
		for (const char* v : { "", "  ", "x", "{ x", "{ a } & { b }",
				"{ x }:", "{ x }:.", "x { y }",
				"{ a }:tau | { b }:tau'.", "{ a }:tau & { b }" }) {
			CAPTURE(v);
			CHECK( !split_braced_constant(v).has_value() );
		}
		auto nested = split_braced_constant(" { {a}:sbf } : bv [ 8 ] . ");
		REQUIRE( nested.has_value() );
		CHECK( nested->first == "{a}:sbf" );
		CHECK( nested->second == "bv[8]" );
		auto bare = split_braced_constant("{x}.");
		REQUIRE( bare.has_value() );
		CHECK( bare->first == "x" );
		CHECK( bare->second.empty() );
	}

	TEST_CASE("step parses an unbalanced brace as a bare value") {
		auto maybe_i = tau_api::get_interpreter(
			"always (osbf_unbalanced[t]:sbf = isbf_unbalanced[t]:sbf).");
		REQUIRE( maybe_i.has_value() );
		std::map<stream_at, std::string> inputs;
		inputs[stream_at{ "isbf_unbalanced", 0 }] = "{ x";
		auto r = tau_api::step(maybe_i.value(), inputs);
		CHECK( !r.has_value() );
		CHECK( report_has_code(r.report(), code::parse_error) );
		CHECK( !report_has_code(r.report(), code::type_error) );
	}

#ifdef TAU_PACK_HAS_BA_BV
	TEST_CASE("step reads a braced bv input value by its type or family") {
		for (const char* v : { "{ #x01 }:bv[8]", "{ #x01 }:bv", "{ 1 }" }) {
			CAPTURE(v);
			auto maybe_i = tau_api::get_interpreter(
				"always (obv_braced[t]:bv[8] = ibv_braced[t]:bv[8]).");
			REQUIRE( maybe_i.has_value() );
			std::map<stream_at, std::string> inputs;
			inputs[stream_at{ "ibv_braced", 0 }] = v;
			auto r = tau_api::step(maybe_i.value(), inputs);
			REQUIRE( r.has_value() );
			CHECK( r.value()[stream_at{ "obv_braced", 0 }] == "{ 1 }" );
		}
	}

	// A bare decimal given to an input is the number: a bare 1 is the
	// number one (in a formula a bare 1 is all ones). A step writes each
	// value so that it reads back as itself: the number one as `{ 1 }`.
	TEST_CASE("step reads a bare bv 1 as the number one and writes values "
		"that read back")
	{
		// a width of its own for each pair of streams: the first use of a
		// stream gives it its type for the session
		auto echo = [](const std::string& width, const std::string& v) {
			const std::string in = "ibv_echo" + width,
				out = "obv_echo" + width, type = ":bv[" + width + "]";
			auto maybe_i = tau_api::get_interpreter("G(" + out + "[t]" + type
				+ " = " + in + "[t]" + type + ").");
			REQUIRE( maybe_i.has_value() );
			std::map<stream_at, std::string> inputs;
			inputs[stream_at{ in, 0 }] = v;
			auto r = tau_api::step(maybe_i.value(), inputs);
			REQUIRE( r.has_value() );
			return r.value()[stream_at{ out, 0 }];
		};
		const std::string bv4 = "4";
		CHECK( echo(bv4, "1") == "{ 1 }" );
		CHECK( echo(bv4, echo(bv4, "1")) == "{ 1 }" );
		CHECK( echo(bv4, "{1}") == "{ 1 }" );
		CHECK( echo(bv4, echo(bv4, "{1}")) == "{ 1 }" );
		CHECK( echo(bv4, "#x1") == "{ 1 }" );
		CHECK( echo(bv4, "15") == "15" );
		CHECK( echo(bv4, echo(bv4, "15")) == "15" );
		CHECK( echo(bv4, "5") == "5" );
		CHECK( echo(bv4, "0") == "0" );
		// a wide stream: a bare 1 is one, all ones is its number
		const std::string bv24 = "24";
		CHECK( echo(bv24, "1") == "{ 1 }" );
		CHECK( echo(bv24, echo(bv24, "1")) == "{ 1 }" );
		CHECK( echo(bv24, "16777215") == "16777215" );
		CHECK( echo(bv24, echo(bv24, "16777215")) == "16777215" );
	}

	// A bare 1 in a formula is still all ones: `x = 1` holds at 255, not
	// at the number one a bare input 1 gives.
	TEST_CASE("a bare bv 1 in a formula is all ones, in an input one") {
		auto run = [](const std::string& v) {
			auto maybe_i = tau_api::get_interpreter(
				"G((ibv_top[t]:bv[8] = 1)"
				" ? (obv_top[t]:bv[8] = {1}:bv[8])"
				" : (obv_top[t]:bv[8] = {0}:bv[8])).");
			REQUIRE( maybe_i.has_value() );
			std::map<stream_at, std::string> inputs;
			inputs[stream_at{ "ibv_top", 0 }] = v;
			auto r = tau_api::step(maybe_i.value(), inputs);
			REQUIRE( r.has_value() );
			return r.value()[stream_at{ "obv_top", 0 }];
		};
		CHECK( run("255") == "{ 1 }" );
		CHECK( run("1") == "0" );
		CHECK( run("{1}") == "0" );
		// the output `{ 1 }` fed back is the number one, not all ones
		CHECK( run(run("255")) == "0" );
	}

	TEST_CASE("step reads and writes the bv[1] value 1 bare") {
		auto maybe_i = tau_api::get_interpreter(
			"G(obv1_echo[t]:bv[1] = ibv1_echo[t]:bv[1]).");
		REQUIRE( maybe_i.has_value() );
		std::map<stream_at, std::string> inputs;
		inputs[stream_at{ "ibv1_echo", 0 }] = "1";
		auto r = tau_api::step(maybe_i.value(), inputs);
		REQUIRE( r.has_value() );
		CHECK( r.value()[stream_at{ "obv1_echo", 0 }] == "1" );
	}

	TEST_CASE("step rejects a braced input value of another type") {
		for (const char* v : { "{ 1 }:bv[16]", "{ 1 }:sbf" }) {
			CAPTURE(v);
			auto maybe_i = tau_api::get_interpreter(
				"always (obv_other[t]:bv[8] = ibv_other[t]:bv[8]).");
			REQUIRE( maybe_i.has_value() );
			std::map<stream_at, std::string> inputs;
			inputs[stream_at{ "ibv_other", 0 }] = v;
			auto r = tau_api::step(maybe_i.value(), inputs);
			CHECK( !r.has_value() );
			CHECK( report_has_code(r.report(), code::type_error) );
		}
	}
#endif // TAU_PACK_HAS_BA_BV

	// The "this" pseudo-stream is skipped rather than looked up.
	TEST_CASE("step skips the \"this\" pseudo-stream") {
		auto maybe_i = tau_api::get_interpreter("G(o[t] = i[t]).");
		REQUIRE( maybe_i.has_value() );
		auto& i = maybe_i.value();
		std::map<stream_at, std::string> inputs;
		inputs[stream_at{ "this", 0 }] = "ignored";
		inputs[stream_at{ "i", 0 }] = "T.";
		CHECK( tau_api::step(i, inputs).has_value() );
	}

	// get_interpreter's own parse-failure branch: note that "o[t] =" (used by
	// the "handle syntax error" case above) still parses as a spec and fails
	// later, so a harder malformed string is needed to reach it.
	TEST_CASE("get_interpreter reports spec parse failure") {
		CHECK( !tau_api::get_interpreter("x ) ( invalid !!!").has_value() );
	}

	// An input value that parses to a tau constant holding an open (free
	// variable) formula is rejected.
	TEST_CASE("step rejects an input constant with an open tau formula") {
		auto maybe_i = tau_api::get_interpreter("G(o[t] = i[t]).");
		REQUIRE( maybe_i.has_value() );
		auto& i = maybe_i.value();
		std::map<stream_at, std::string> inputs;
		inputs[stream_at{ "i", 0 }] = "o[t] = x";
		CHECK( !tau_api::step(i, inputs).has_value() );
	}

	// A step with no inputs computes its outputs but reports "do not
	// auto-continue" by returning empty (the REPL then asks the user).
	TEST_CASE("step without inputs does not auto-continue") {
		auto maybe_i = tau_api::get_interpreter("G(o7[t] = 0).");
		REQUIRE( maybe_i.has_value() );
		auto& i = maybe_i.value();
		std::map<stream_at, std::string> inputs;
		auto paused = tau_api::step(i, inputs);
		CHECK( !paused.has_value() );
		CHECK( report_has_code(paused.report(), code::invalid_state) );
		// the paused step ran: the next one is step 1
		auto next = tau_api::step(i, inputs, false);
		REQUIRE( next.has_value() );
		CHECK( next.value().contains(stream_at{ "o7", 1 }) );
	}

	// A step whose u output proposes an acceptable update routes through
	// interpreter::update (the string API's own update call site).
	TEST_CASE("step performs a proposed spec update") {
		// i9/o8, not i1/o1: this suite shares one io context, and the
		// witness suite below re-types i1 as :bv[24]
		auto maybe_i = tau_api::get_interpreter(
			"always (u[t] = i9[t] && o8[t] = 0).");
		REQUIRE( maybe_i.has_value() );
		auto& i = maybe_i.value();
		std::map<stream_at, std::string> inputs;
		inputs[stream_at{ "i9", 0 }] = "F";
		auto out0 = tau_api::step(i, inputs);
		REQUIRE( out0.has_value() );
		inputs.clear();
		inputs[stream_at{ "i9", 1 }] = "always o8[t] = 0";
		auto out1 = tau_api::step(i, inputs);
		REQUIRE( out1.has_value() );
		// the accepted update echoes on the u output
		bool u_echoed = false;
		for (auto& [at, v] : out1.value())
			if (at.name == "u"
				&& v == "always o8[t]:tau = 0") u_echoed = true;
		CHECK( u_echoed );
	}
}

#ifdef TAU_PACK_HAS_BA_BV
// GitHub #89: the witness the interpreter picks for an output the spec leaves
// free depended on what else the process had done before -- the same spec
// text stepped with the same inputs gave o9 = 0 in a fresh process and o9 = 7
// after another bitvector spec had run first. Clause order in the normalized
// step formula follows node ordering, node ordering follows the node hash,
// and a bv constant's hash was std::hash<cvc5::Term>, i.e. the term's
// creation id. That is what made the value differ between drivers (CLI vs
// bindings vs a spec-update router) in the report: each front-end creates a
// different set of terms before the spec's constants. Hashing constants by
// content makes the order, and so the witness, a function of the spec alone.
TEST_SUITE("Tau API - witness stability (#89)") {
	static std::vector<std::string> drive(const char* spec,
		const std::vector<std::string>& i1_values)
	{
		auto maybe_i = tau_api::get_interpreter(spec);
		REQUIRE(maybe_i.has_value());
		auto& i = maybe_i.value();
		std::vector<std::string> out;
		for (size_t t = 0; t < i1_values.size(); ++t) {
			std::map<stream_at, std::string> in;
			in[stream_at("i1", t)] = i1_values[t];
			auto maybe_out = tau_api::step(i, in);
			REQUIRE(maybe_out.has_value());
			for (auto& [at, v] : maybe_out.value())
				if (at.name == "o9") out.push_back(v);
		}
		return out;
	}

	TEST_CASE("free-region witness does not depend on prior activity") {
		const char* spec7 = "always (i1[t]:bv[24] > { #x0003e8 }:bv[24]"
			" -> o9[t]:bv[24] = { #x000007 }:bv[24]).";
		const char* spec50 = "always (i1[t]:bv[24] > { #x0003e8 }:bv[24]"
			" -> o9[t]:bv[24] = { #x000032 }:bv[24]).";
		const std::vector<std::string> in{ "2000", "500", "0" };
		// Only t=0 is constrained (2000 > 1000). At t=1 and t=2 the
		// implication is vacuous, o9 is free, and every satisfying
		// value is equally legal -- so the witness itself is not
		// pinned. Pinning it meant re-pinning on every parser regen,
		// since nonterminal renumbering moves node hashes and so
		// clause order, and it differed per platform as well.
		// What must hold is that the witness is a function of the spec
		// alone: the same spec, with a different bv spec driven in
		// between, must answer the same. That is the #89 regression --
		// it produced 7, 7, 7 after other activity where the spec on
		// its own gave 7, 0, 0.
		auto before = drive(spec7, in);
		auto other = drive(spec50, in);
		auto after = drive(spec7, in);
		REQUIRE(before.size() == 3);
		REQUIRE(other.size() == 3);
		REQUIRE(after.size() == 3);
		INFO("before: " << before[0] << "," << before[1] << ","
			<< before[2] << " after: " << after[0] << ","
			<< after[1] << "," << after[2] << " other: "
			<< other[0] << "," << other[1] << "," << other[2]);
		// the constrained step is the spec's own constant, not a choice
		CHECK(before[0] == "7");
		CHECK(after[0] == "7");
		CHECK(other[0] == "50");
		// a free step may be any bv[24], so that whole range is the
		// witness's legal set -- checked rather than pinned
		auto in_bv24 = [](const std::string& v) {
			if (v.empty() || v.size() > 8) return false;
			if (v.find_first_not_of("0123456789") != std::string::npos)
				return false;
			return std::stoul(v) <= ((1UL << 24) - 1);
		};
		for (size_t t = 1; t < 3; ++t) {
			CAPTURE(t);
			CHECK(in_bv24(before[t]));
			CHECK(in_bv24(after[t]));
			CHECK(in_bv24(other[t]));
		}
		// same spec, different prior activity, same free region --
		// checked both ways round, so neither spec is the only one
		// whose stability is tested
		auto other_after = drive(spec50, in);
		REQUIRE(other_after.size() == 3);
		CHECK(before == after);
		CHECK(other == other_after);
	}
}

// SAT-1 regression: the string overloads of sat/unsat/valid/realizable parse
// through get_spec_or_term, which yields a `spec` root for any formula. The
// tref overloads then either rejected that root (realizable required a bare
// wff, so sat() answered false for every satisfiable formula) or handed it
// whole to the normalizer (get_nso_rr only unwrapped a spec containing a
// ref), where the syntactic simplifier negated a non-wff and aborted Debug.
// Every case below is decided through the REPL with the same answers.
TEST_SUITE("Tau API - string - sat/valid decide plain formulas") {

	TEST_CASE_FIXTURE(api_fixture, "SAT-1: sat and unsat decide") {
		CHECK( tau_api::sat("ex x (x = 0 || x != 0)").value() );
		CHECK( !tau_api::sat("ex x (x = 0 && x != 0)").value() );
		CHECK( tau_api::unsat("ex x (x = 0 && x != 0)").value() );
		CHECK( tau_api::sat("ex x:bv[8] x = {0}:bv[8]").value() );
		CHECK( tau_api::sat("ex x:bv[8] (x = {0}:bv[8] && x / x = {255}:bv[8])").value() );
		CHECK( !tau_api::sat("ex x:bv[8] (x = {0}:bv[8] && x / x = {1}:bv[8])").value() );
	}

	TEST_CASE_FIXTURE(api_fixture, "SAT-1: valid decides, quantified bv included") {
		CHECK( tau_api::valid("all x (x = 0 || x != 0)").value() );
		CHECK( !tau_api::valid("all x x = 0").value() );
		CHECK( tau_api::valid("all x:bv[8] (x != {0}:bv[8] -> x / x = {1}:bv[8])").value() );
		CHECK( !tau_api::valid("all x:bv[8] x / x = {1}:bv[8]").value() );
	}

	TEST_CASE_FIXTURE(api_fixture, "SAT-1: realizable decides") {
		CHECK( tau_api::realizable("<:x> = 0 || <:x> != 0").value() );
		CHECK( tau_api::unrealizable("<:x> = 0 && <:x> != 0").value() );
	}
}
#endif // TAU_PACK_HAS_BA_BV

// The decision procedures over a parsed spec, what the bindings hand them.
TEST_SUITE("Tau API - spec decisions and unsat core") {
	TEST_CASE_FIXTURE(api_fixture, "sat takes a spec root") {
		auto spec = tau_api::get_spec("f(x) := x'. always o1[t] = f(o1[t]).");
		REQUIRE(spec.has_value());
		auto s = tau_api::sat(spec.value());
		REQUIRE(s.has_value());
		CHECK(!s.value());
		auto ok = tau_api::get_spec("always o2[t] = i2[t].");
		REQUIRE(ok.has_value());
		CHECK(tau_api::sat(ok.value()).value());
	}

	TEST_CASE_FIXTURE(api_fixture, "unsat_core is minimal") {
		auto core = tau_api::unsat_core(
			"always (o3[t] = i3[t] && o4[t] = i4[t]) && always o3[t] = 1 "
			"&& always o4[t] = o4[t].");
		REQUIRE(core.has_value());
		CHECK(core.value().size() == 2);
		auto none = tau_api::unsat_core(
			"always o3[t] = i3[t] && always o4[t] = 1.");
		REQUIRE(none.has_value());
		CHECK(none.value().empty());
		CHECK(!tau_api::unsat_core("not a spec ((").has_value());
	}

	// A spec whose main formula calls a definition is read folded: the
	// conflicting conjunct o1 = o1' is its core, folded to F, and the
	// conjunct over o2 is left out.
	TEST_CASE_FIXTURE(api_fixture, "unsat_core folds a spec that calls a definition") {
		auto core = tau_api::unsat_core(
			"f(x) := x'. always o1[t] = f(o1[t]) && always o2[t] = i2[t].");
		REQUIRE(core.has_value());
		REQUIRE(core.value().size() == 1);
		INFO(core.value()[0]);
		CHECK(core.value()[0] == "F");
	}
}

TEST_SUITE("Tau API - string - solution and definition rendering") {

	// A solved value that is a compound BA constant keeps its own
	// type-tagged spelling instead of going through serialize_constant.
	TEST_CASE_FIXTURE(api_fixture, "solve/lgrs keep a compound constant's own spelling") {
		auto s = tau_api::solve("x:sbf = {a}:sbf", solver_mode::general);
		REQUIRE(s.has_value());
		CHECK(s.value() == std::map<std::string, std::string>{
			{ "x", "{ a }:sbf" } });
		auto l = tau_api::lgrs("x:sbf = {a}:sbf");
		REQUIRE(l.has_value());
		CHECK(l.value() == std::map<std::string, std::string>{
			{ "x", "{ a }:sbf" } });
	}

	TEST_CASE_FIXTURE(api_fixture, "apply_def expands the call it is given") {
		auto a = tau_api::apply_def("str_apply_def_f(x) := x'",
			"str_apply_def_f(y)");
		REQUIRE(a.has_value());
		CHECK(a.value() == "y'");
		auto b = tau_api::apply_def("str_apply_def_g(x) := x + 1",
			"str_apply_def_g(y)");
		REQUIRE(b.has_value());
		CHECK(b.value() == "y+1");
	}

	TEST_CASE_FIXTURE(api_fixture, "apply_def expands a call inside a formula") {
		auto a = tau_api::apply_def("str_apply_def_gg(x) := x'",
			"str_apply_def_gg(y) = 0");
		REQUIRE(a.has_value());
		CHECK(a.value() == "y' = 0");
	}

	TEST_CASE_FIXTURE(api_fixture, "apply_def expands a predicate call") {
		auto a = tau_api::apply_def("str_apply_def_hh(x) := x = 0",
			"str_apply_def_hh(y)");
		REQUIRE(a.has_value());
		CHECK(a.value() == "y = 0");
	}

	TEST_CASE_FIXTURE(api_fixture, "apply_def expands a call in a spec-form formula") {
		auto a = tau_api::apply_def("str_apply_def_ii(x) := x'",
			"str_apply_def_ii(y) = 0.");
		REQUIRE(a.has_value());
		CHECK(a.value() == "y' = 0");
	}

	// The definitions given to apply_def(s) apply to that call only.
	TEST_CASE_FIXTURE(api_fixture, "apply_def does not register its definition") {
		auto a = tau_api::apply_def("str_apply_def_once(x) := x'",
			"str_apply_def_once(y) = 0");
		REQUIRE(a.has_value());
		CHECK(a.value() == "y' = 0");
		auto b = tau_api::apply_defs(
			std::set<std::string>{ "str_apply_defs_once(x) := x + 1" },
			"str_apply_defs_once(y) = 0");
		REQUIRE(b.has_value());
		CHECK(b.value() == "y+1 = 0");
		auto c = tau_api::apply_all_defs(
			"str_apply_def_once(y) = 0 && str_apply_defs_once(y) = 0");
		REQUIRE(c.has_value());
		CHECK(c.value().find("str_apply_def_once") != std::string::npos);
		CHECK(c.value().find("str_apply_defs_once") != std::string::npos);
	}

	TEST_CASE_FIXTURE(api_fixture, "apply_all_defs applies the registered definitions") {
		REQUIRE(tau_api::get_definition("str_apply_all_defs_jj(x) := x'")
			.has_value());
		auto a = tau_api::apply_all_defs("str_apply_all_defs_jj(y) = 0");
		REQUIRE(a.has_value());
		CHECK(a.value() == "y' = 0");
		auto b = tau_api::apply_all_defs("str_apply_all_defs_jj(y)");
		REQUIRE(b.has_value());
		CHECK(b.value() == "y'");
		auto c = tau_api::apply_all_defs("str_apply_all_defs_jj(y) = 0.");
		REQUIRE(c.has_value());
		CHECK(c.value() == "y' = 0");
	}

	// A spec's own definition of a head is nearer to its calls than a
	// registered one, so it wins there.
	TEST_CASE_FIXTURE(api_fixture, "a spec's own definition wins over a registered one") {
		REQUIRE(tau_api::get_definition("str_own_wins(x) := F").has_value());
		const std::string spec = "str_own_wins(x) := T. str_own_wins(1).";
		// a verdict missing counts against each check
		CHECK(tau_api::sat(spec).value_or(false));
		CHECK_FALSE(tau_api::unsat(spec).value_or(true));
		CHECK(tau_api::valid(spec).value_or(false));
		CHECK(tau_api::realizable(spec).value_or(false));
	}

	TEST_CASE_FIXTURE(api_fixture, "pnf moves a quantifier to the front") {
		auto a = tau_api::pnf("(ex x x = 0) && y = 0");
		REQUIRE(a.has_value());
		CHECK(a.value().starts_with("ex "));
		auto eq = tau_api::valid("all y (((ex x x = 0) && y = 0) <-> ("
			+ a.value() + "))");
		REQUIRE(eq.has_value());
		CHECK(eq.value());
		// streams of its own: o1 and i1 are typed bv[1] and bv[24] by the
		// cases above, and x cannot be both
		auto b = tau_api::pnf(
			"always (ex x (x = opnf1[t] && x != ipnf1[t]))");
		CHECK(!b.has_value());
		CHECK(report_has_code(b.report(), code::unsupported_operation));
		// moving ex x over sometimes would read it as always sometimes
		auto c = tau_api::pnf("(ex x x != y) && sometimes o1[t] = 0");
		CHECK(!c.has_value());
		CHECK(report_has_code(c.report(), code::unsupported_operation));
	}

	TEST_CASE_FIXTURE(api_fixture, "the geth parsers name what they parse") {
		CHECK(tau_api::geth_function_def("geth_f(x) := x'").has_value());
		CHECK(tau_api::geth_predicate_def("geth_p(x) := x = 0").has_value());
		CHECK(tau_api::geth_stream_def("geth_s := out console").has_value());
		CHECK(tau_api::geth_spec("always o1[t] = 0.").has_value());
		CHECK(tau_api::geth_definition("geth_d(x) := x'").has_value());
		CHECK(tau_api::geth_spec_or_term("x'").has_value());
		CHECK(tau_api::geth_formula_or_term("x = 0").has_value());
		CHECK(!tau_api::geth_function_def("(((").has_value());
		CHECK(!tau_api::geth_spec("(((").has_value());
	}

	TEST_CASE_FIXTURE(api_fixture, "simplify_as_written keeps what simplify folds") {
		auto folded = tau_api::simplify("x = 0 && T");
		REQUIRE(folded.has_value());
		CHECK(folded.value() == "x = 0");
		auto fm = tau_api::get_formula("o63[t-1] = 0 && o63[t] = 1");
		REQUIRE(fm.has_value());
		auto written = tau_api::simplify_as_written(fm.value());
		REQUIRE(written.has_value());
		CHECK(tree<node_t>::get(written.value()).to_str().find("o63[t-1]") != std::string::npos);
	}

	TEST_CASE_FIXTURE(api_fixture, "simplify_keeping_warm_ups keeps a tautology of a lookback") {
		// the verdict hangs on the warm-up of the clause as written
		const std::string spec = "always o60[t] = o60[t-1]";
		auto fm = tau_api::get_formula_or_term(spec);
		REQUIRE(fm.has_value());
		auto kept = tau_api::simplify_keeping_warm_ups(fm.value());
		REQUIRE(kept.has_value());
		CHECK(tree<node_t>::get(kept.value()).to_str().find("t-1") != std::string::npos);
	}

	TEST_CASE_FIXTURE(api_fixture, "sat_prepared agrees with sat") {
		for (const char* spec : { "always o61[t] = 0",
				"(always o61[t] = 0) && (always o61[t] = 1)" }) {
			auto fm = tau_api::get_formula_or_term(spec);
			REQUIRE(fm.has_value());
			auto prepared = tau_api::simplify_keeping_warm_ups(fm.value());
			REQUIRE(prepared.has_value());
			auto a = tau_api::sat_prepared(prepared.value());
			auto b = tau_api::sat(spec);
			REQUIRE(a.has_value());
			REQUIRE(b.has_value());
			CHECK(a.value() == b.value());
		}
	}

#ifdef TAU_PACK_HAS_BA_BV
	TEST_CASE_FIXTURE(api_fixture, "bit_spec gives the formula aiger synthesizes") {
		auto fm = tau_api::bit_spec("always o62[t]:bv[1] = i62[t]:bv[1].");
		REQUIRE(fm.has_value());
		CHECK(tree<node_t>::get(fm.value()).to_str().find("o62[t]") != std::string::npos);
	}
#endif // TAU_PACK_HAS_BA_BV

	TEST_CASE_FIXTURE(api_fixture, "bit_spec refuses what it cannot parse") {
		CHECK(!tau_api::bit_spec("(((").has_value());
	}

	// <:r> is a hemimorphism: <:r>({p & q}) lies below <:r>({p}). Each entry
	// has to know it, `valid` as a premise.
	TEST_CASE_FIXTURE(api_fixture, "a constant operator in text") {
		const std::string none = "<:r>:hemi<sbf,sbf>({p}:sbf) = 0",
			some = "<:r>:hemi<sbf,sbf>({p & q}:sbf) != 0";
		CHECK(tau_api::sat(none).value());
		CHECK(!tau_api::sat(none + " && " + some).value());
		CHECK(tau_api::unsat(none + " && " + some).value());
		CHECK(!tau_api::realizable(none + " && " + some).value());
		CHECK(tau_api::unrealizable(none + " && " + some).value());
		CHECK(!tau_api::valid(none).value());
		CHECK(tau_api::valid("!(" + none + " && " + some + ")").value());
		CHECK(tau_api::valid_spec("!(" + none + " && " + some + ")").value());
		// a bound operator likewise
		CHECK(tau_api::sat("ex h:hemi<sbf,sbf> h({p}:sbf) = {q}:sbf").value());
		CHECK(tau_api::unsat("ex h:hemi<sbf,sbf> (h({p}:sbf) = 0 && "
			"h({p & q}:sbf) != 0)").value());
	}

	TEST_CASE_FIXTURE(api_fixture, "a constant operator in a specification") {
		// a parameter without a type is of type tau
		const std::string def = "str_op_zero(x:sbf) := x = 0.\n";
		CHECK(tau_api::sat(def
			+ "str_op_zero(<:r>:hemi<sbf,sbf>({p}:sbf)).").value());
		CHECK(!tau_api::sat(def + "str_op_zero(<:r>:hemi<sbf,sbf>({p}:sbf))"
			" && <:r>({p & q}:sbf) != 0.").value());
		CHECK(tau_api::get_interpreter(
			"always o71[t]:sbf = <:r>:hemi<sbf,sbf>({p}:sbf).").has_value());
		CHECK(!tau_api::get_interpreter("always (o71[t]:sbf = "
			"<:r>:hemi<sbf,sbf>({p}:sbf) && o71[t] = 0 && "
			"<:r>({p & q}:sbf) != 0).").has_value());
		// what is known of it holds for the whole specification
		CHECK(!tau_api::sat("str_op_value(x:sbf) := <:r>:hemi<sbf,sbf>(x) = 0.\n"
			"str_op_value({p}:sbf).").has_value());
		// neither decided nor run
		CHECK(!tau_api::get_formula("<:r>:hemi<sbf,sbf>({p}:sbf) = 0")
			.has_value());
	}
}
