// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Direct tests for src/satisfiability.tmpl.h.
//
// Coverage gap closed by this file: before it, the only entry points of
// satisfiability.tmpl.h exercised anywhere in the test-suite were
// `is_tau_formula_sat` and `transform_to_execution` (see
// test_integration-satisfiability1.cpp .. 5.cpp). The public functions
// `is_tau_impl`, `are_tau_equivalent` and `simp_tau_unsat_valid` had no direct
// test at all, and none of the internal helpers had one either.

#include "test_integration-satisfiability_helper.h"

// -----------------------------------------------------------------------------
// local helpers
// -----------------------------------------------------------------------------

// The `variable` nodes whose child is an io_var, exactly as every helper in
// satisfiability.tmpl.h collects them.
static trefs io_vars_of(tref fm) {
	return tau::get(fm).select_top(is_child<node_t, tau::io_var>);
}

static tref first_io_var(const char* s) {
	trefs vs = io_vars_of(parse_wff_or_fail(s));
	REQUIRE(vs.size() == 1);
	return vs[0];
}

// io_vars whose input/output classification is set. A bare `wff` parse leaves
// both is_input_variable() and is_output_variable() false -- the in/out data bit
// is assigned while parsing a *spec*, not derived from the `i`/`o` name prefix
// (verified: `i1[t-2]` parsed via parse_wff() reports in=0, out=0, and
// transform_io_var then takes its output branch for it). Any test that depends
// on the distinction must therefore go through spec_or_fail.
static trefs spec_io_vars(const char* spec) {
	return io_vars_of(spec_or_fail(spec));
}

// The matrix of `always <wff>.`, spec-parsed so its io_vars carry the in/out
// data bit. Any test that hands a whole formula to a helper which classifies
// io_vars must build it this way, not with wff_of.
static tref spec_always_body(const char* spec) {
	tref fm = spec_or_fail(spec);
	REQUIRE(fm != nullptr);
	// The wff *wrapping* the wff_always, so trim2 yields the scoped formula.
	tref aw = tau::get(fm).find_top(is_child<node_t, tau::wff_always>);
	REQUIRE(aw != nullptr);
	return tau::trim2(aw);
}

static tref io_var_named(const trefs& vs, const std::string& name) {
	for (tref v : vs) if (get_var_name<node_t>(v) == name) return v;
	return nullptr;
}

// Build a bare `constraint` node (not wrapped in a `wff`).
//
// A `wff`-wrapped constraint cannot be used here: the `wff` hook dispatches
// `tau::constraint` to `get_hook::wff_ctn` (src/hooks.tmpl.h:553,780), which
// rewrites `ctn_eq` into `lteq && gteq` and `ctn_neq` into `lt || gt`. So
// neither parsing `[t = 3]` nor calling `tau::build_wff_ctn_eq` can ever yield
// a `ctn_eq` node. Building the `constraint` node directly is safe because
// `get_hook::operator()` (src/hooks.tmpl.h:20-23) only fires for `bf`, `wff`
// and `shift` node types.
static tref make_ctn(node_t::type kind, bool num_first, size_t n) {
	tref cv = tau::get(tau::ctnvar, std::string("t"));
	tref nm = tau::get_num(n);
	return tau::get(tau::constraint, num_first
		? tau::get(kind, { nm, cv })
		: tau::get(kind, { cv, nm }));
}

// A spec as written: no construction hook has folded any of its literals.
static tref spec_as_written(const char* spec) {
	use_hooks_guard<node_t> hooks_off(false);
	return spec_or_fail(spec);
}

// The lookback of the warm-up stream pin_written_warm_ups adds, -1 without it.
static int_t warm_up_pin(tref fm) {
	for (tref v : io_vars_of(fm))
		if (get_var_name<node_t>(v) == "o__warmup")
			return get_io_var_shift<node_t>(v);
	return -1;
}

static bool str_has(const std::string& hay, const char* needle) {
	return hay.find(needle) != std::string::npos;
}


// -----------------------------------------------------------------------------
TEST_SUITE("satisfiability public API") {

	// Closes: `is_tau_impl` (src/satisfiability.tmpl.h:1517) had zero direct
	// tests. Formulas taken from its doc example at src/satisfiability.h:136-148.
	TEST_CASE("is_tau_impl: true case") {
		tref f1 = spec_or_fail("always o1[t] = 1.");
		tref f2 = spec_or_fail("always (o1[t] = 1 || o2[t] = 0).");
		CHECK( is_tau_impl<node_t>(f1, f2).value() );
	}

	TEST_CASE("is_tau_impl: false case") {
		// `always o1[t] = 1` says nothing about o2, so the negated
		// implication `(always o1[t] = 1) && (sometimes o2[t] != 0)` is
		// satisfiable and the implication does not hold.
		tref f1 = spec_or_fail("always o1[t] = 1.");
		tref f2 = spec_or_fail("always o2[t] = 0.");
		CHECK( !is_tau_impl<node_t>(f1, f2).value() );
	}

	// Closes: the "is fm valid" idiom `is_tau_impl(tau::_T(), fm)` used at
	// src/api.tmpl.h:439 and src/boolean_algebras/tau_ba.tmpl.h:105 was never
	// invoked directly from a test.
	TEST_CASE("is_tau_impl: validity idiom with _T() antecedent") {
		// A tautology: o1[t] is either 1 or not 1 at every time step.
		tref valid_fm = spec_or_fail("always (o1[t] = 1 || o1[t] != 1).");
		CHECK( is_tau_impl<node_t>(tau::_T(), valid_fm).value() );
		// Not a tautology: o1 need not be constantly 1.
		tref not_valid_fm = spec_or_fail("always o1[t] = 1.");
		CHECK( !is_tau_impl<node_t>(tau::_T(), not_valid_fm).value() );
	}

	TEST_CASE("trace events can use different steps on independent streams") {
		auto possible = [](const char* s) {
			auto negation = tau::build_wff_neg(spec_or_fail(s));
			auto valid = is_tau_impl<node_t>(tau::_T(), negation);
			REQUIRE(valid.has_value());
			return !valid.value();
		};
		// A fixed read can witness the disjunction on its own. It
		// must still agree with every other event on the same trace.
		CHECK(possible("F (o1[8]:sbf != 0 || "
			"o71[t]:tau != { always o72[t]:sbf = 0 }:tau)."));
		CHECK_FALSE(possible("F (o1[1]:sbf != 0 || o2[1]:sbf != 0) && "
			"F (o1[1]:sbf = 0 && o2[1]:sbf = 0)."));
		// A joint witness already exists at step 1. There is no
		// reason to construct the flag history out to step 21.
		CHECK(possible("F (o1[t]:sbf != o1[t-1]:sbf || "
			"o1[20]:sbf != 0 || ([t = 21] && o1[t]:sbf != 0)) && "
			"F (o2[t]:sbf != 1)."));
		CHECK(possible("F ([t = 1] && o1[t]:sbf = 0) && "
			"F ([t = 2] && o2[t]:sbf = 1)."));
		CHECK_FALSE(possible("F ([t = 1] && o1[t]:sbf = 0) && "
			"F (o1[1]:sbf = 1)."));
		CHECK_FALSE(possible("F ([t = 1] && o1[t]:sbf = 0) && "
			"F ([t = 2] && [t = 3] && o2[t]:sbf = 1)."));
	}

	// Satisfiability quantifies the inputs of a `sometimes` universally,
	// like the inputs of the `always` part (README "Satisfiability").
	TEST_CASE("is_tau_formula_sat: the inputs of a sometimes are universal") {
		auto sat = [](const char* spec) {
			auto r = is_tau_formula_sat<node_t>(spec_or_fail(spec));
			REQUIRE( r.has_value() );
			return r.value();
		};
		// Holding one input constant defeats the first goal. The
		// system can vary its own output freely in the second.
		CHECK_FALSE(sat("F (i1[t]:sbf != i1[7]:sbf && [t < 6])."));
		CHECK(sat("F (o1[t]:sbf != o1[1]:sbf && [t < 2])."));
		// the environment can keep i1 away from 1 forever
		CHECK( !sat("sometimes i1[t] = 1.") );
		CHECK( !sat("(always o1[t] = 1) && (sometimes i1[t] = 1).") );
		// a stronger formula than the unsatisfiable
		// `(always o1[t] = i1[t]) && (sometimes o1[t] = 1)`
		CHECK( !sat("(always o1[t] = i1[t]) && "
			"(sometimes (i1[t] = 1 && o1[t] = 1)).") );
		CHECK( !sat("(always o1[t] = 0) && (sometimes o1[t] = i1[t]).") );
		// the output can follow the input at the step it reads it
		CHECK( sat("sometimes o1[t] = i1[t].") );
		CHECK( sat("(always o1[t] = i1[t]) && "
			"(sometimes (i1[t] = 1 -> o2[t] = 1)).") );
	}

	// Each clause is enforced from its own deepest lookback (README
	// "Lookback initialization"): an always part reading the past asks
	// nothing at the first steps, where a sometimes part may hold.
	TEST_CASE("is_tau_formula_sat: a sometimes may hold during the always warm-up") {
		auto sat = [](const char* spec) {
			auto r = is_tau_formula_sat<node_t>(spec_or_fail(spec));
			REQUIRE( r.has_value() );
			return r.value();
		};
		CHECK( sat("(always o2[t] = 0 && o1[t-1] = 1) && "
			"(sometimes o2[t] = 1).") );
		// the unbounded continuation of this always part reads only one
		// step back, the always part as written two
		CHECK( sat("(always (i2[t] = o1[t-2] || o1[t-1] = 0) && "
			"o1[t-1] = o1[t]) && (sometimes i1[t] != o1[t]).") );
		// no warm-up left once the sometimes part reads as far back
		CHECK( !sat("(always o2[t] = 0 && o1[t-1] = 1) && "
			"(sometimes (o2[t] = 1 && o1[t-1] = 1)).") );
		CHECK( !sat("(always o2[t] = 0) && (sometimes o2[t] = 1).") );
	}

	// A clause is enforced from the deepest lookback it is written with,
	// also when normalization drops the literal that reads it.
	TEST_CASE("pin_written_warm_ups: a clause keeps the lookback it is written with") {
		auto pinned = [](const char* spec) {
			auto r = pin_written_warm_ups<node_t>(spec_as_written(spec));
			REQUIRE( r.has_value() );
			return r.value();
		};
		tref taut = pinned("(always o2[t] = 1 && o1[t-2] = o1[t-2]) && "
			"(sometimes o2[t-1] = 0).");
		CHECK( warm_up_pin(taut) == 2 );
		auto sat = is_tau_formula_sat<node_t>(taut);
		REQUIRE( sat.has_value() );
		CHECK( sat.value() );
		// a semantic tautology, and a literal another always statement
		// absorbs
		CHECK( warm_up_pin(pinned("(always o2[t] = 1 && "
			"(o1[t-2] = 0 || o1[t-2] != 0)) && (sometimes o2[t-1] = 0).")) == 2 );
		CHECK( warm_up_pin(pinned("(always o2[t] = 1) && "
			"(always (o2[t] = 1 || o1[t-2] = 0)) && "
			"(sometimes o2[t-1] = 0).")) == 2 );
		// a sometimes clause, and a formula without temporal operator
		CHECK( warm_up_pin(pinned("(always o2[t] = 1 && o3[t-1] = 0) && "
			"(sometimes (o2[t] = 0 && o1[t-1] = o1[t-1])).")) == 1 );
		CHECK( warm_up_pin(pinned("o2[t] = 1 && i1[t-1] = i1[t-1].")) == 1 );
		// a lookback that normalization keeps needs no pin
		CHECK( warm_up_pin(pinned("(always o2[t] = 1 && o1[t-2] = 0) && "
			"(sometimes o2[t-1] = 0).")) == -1 );
		CHECK( warm_up_pin(pinned("(always o2[t] = 1) && "
			"(sometimes o2[t-1] = 0).")) == -1 );
	}

	// Under a negation the always body gets the negated marker disjoined,
	// so the marker is conjoined once the negation is pushed; each always
	// statement keeps the lookback of the always part.
	TEST_CASE("pin_written_warm_ups: clauses read under a negation") {
		auto pinned = [](const char* spec) {
			auto r = pin_written_warm_ups<node_t>(spec_as_written(spec));
			REQUIRE( r.has_value() );
			return r.value();
		};
		tref neg = pinned("!((always (o2[t] = 1 && o1[t-2] = o1[t-2])) && "
			"(sometimes o2[t-1] = 0)).");
		CHECK( warm_up_pin(neg) == 2 );
		CHECK( tau::get(neg).find_top(is_child<node_t, tau::wff_or>) );
		// the merged always part reads two steps back, o2[t] = 1 alone
		// none: its negation is asked from step 2 on
		CHECK( warm_up_pin(pinned("!((always o2[t] = 1) && "
			"(always o1[t] = o1[t-2])).")) == 2 );
		// read under <-> the clause is left as written
		CHECK( warm_up_pin(pinned("(always (o2[t] = 1 && o1[t-2] = o1[t-2])) "
			"<-> (always o2[t] = 1).")) == -1 );
	}

	// is_tau_impl and are_tau_equivalent decide f1 && !f2 (and its mirror)
	// as written: the tautology still delays the always part.
	TEST_CASE("is_tau_impl / are_tau_equivalent: warm-ups as written") {
		tref plain = spec_as_written("always o2[t] = 1.");
		tref late = spec_as_written("always o2[t] = 1 && o1[t-2] = o1[t-2].");
		auto impl = [](tref a, tref b) {
			auto r = is_tau_impl<node_t>(a, b);
			REQUIRE( r.has_value() );
			return r.value();
		};
		CHECK( impl(plain, late) );
		CHECK( !impl(late, plain) );
		auto eq = are_tau_equivalent<node_t>(plain, late);
		REQUIRE( eq.has_value() );
		CHECK( !eq.value() );
		auto self = are_tau_equivalent<node_t>(late, late);
		REQUIRE( self.has_value() );
		CHECK( self.value() );
	}

	// The check is over traces, every input read as an output: the trace
	// with i1 = 1 violates `always i1[t] = 0`. Read as a game, the negated
	// side `sometimes i1[t] != 0` would be unrealizable and `T` would
	// imply `always i1[t] = 0`.
	TEST_CASE("is_tau_impl: T does not imply an always over an input") {
		tref fm = spec_or_fail("always i1[t] = 0.");
		auto impl = is_tau_impl<node_t>(tau::_T(), fm);
		REQUIRE( impl.has_value() );
		CHECK( !impl.value() );
		auto eq = are_tau_equivalent<node_t>(tau::_T(), fm);
		REQUIRE( eq.has_value() );
		CHECK( !eq.value() );
	}

	// An input read at one time point, at two, or beside an always part
	// that ties an output to it: the check reads every trace.
	TEST_CASE("is_tau_impl: inputs read as outputs in every shape") {
		auto impl = [](tref a, const char* b) {
			auto r = is_tau_impl<node_t>(a, spec_or_fail(b));
			REQUIRE( r.has_value() );
			return r.value();
		};
		// substituted
		CHECK( !impl(tau::_T(), "always (i1[t] = 0 || o1[t] = 1).") );
		CHECK( impl(tau::_T(), "always (i1[t] = 0 || i1[t] != 0).") );
		// two time points of i1
		CHECK( !impl(tau::_T(), "always i1[t] = i1[t-1].") );
		CHECK( impl(tau::_T(),
			"always (i1[t] = i1[t-1] || i1[t] != i1[t-1]).") );
		// an always part
		tref copy = spec_or_fail("always o1[t] = i1[t].");
		CHECK( !impl(copy, "always (i1[t] = 0 || o1[t] = 0).") );
		CHECK( impl(copy, "always (i1[t] != 0 || o1[t] = 0).") );
	}

	// The inputs are read as outputs wherever they stand: under a
	// quantifier binding the input, beside an output read earlier, at a
	// constant time point, in several inputs, and inside the terms of
	// another algebra.
	TEST_CASE("is_tau_impl: inputs as outputs in every position") {
		auto impl = [](const char* b) {
			auto r = is_tau_impl<node_t>(tau::_T(), spec_or_fail(b));
			REQUIRE( r.has_value() );
			return r.value();
		};
#ifdef TAU_PACK_HAS_BA_BV
		CHECK( impl("always ex i1[t]:bv[8] (o1[t]:bv[8] = i1[t]:bv[8]).") );
#endif
		CHECK( !impl("always (o1[t] = i1[t] || all i1[t] (i1[t] != 0)).") );
		CHECK( !impl("always o1[t-1] != i1[t].") );
		CHECK( !impl("always (i1[t] != i2[t] || o1[t] = 0).") );
		CHECK( !impl("always o1[t] = i1[0].") );
#ifdef TAU_PACK_HAS_BA_QINT
		CHECK( impl("always (i1[t]:qint = { [0, 1) }:qint"
			" || i1[t]:qint != { [0, 1) }:qint).") );
		CHECK( !impl("always (i1[t]:qint & { [0, 1) }:qint = 0"
			" || o1[t]:qint = 0).") );
#endif
		auto eq = are_tau_equivalent<node_t>(
			spec_or_fail("always (i1[t] = 0 || o1[t] = 1)."),
			spec_or_fail("always (o1[t] = 1 || i1[t] = 0)."));
		REQUIRE( eq.has_value() );
		CHECK( eq.value() );
	}

	// Closes: `are_tau_equivalent` (src/satisfiability.tmpl.h:1533) had zero
	// direct tests. Formulas from its doc example at src/satisfiability.h:162-171.
	TEST_CASE("are_tau_equivalent: equivalent pair") {
		tref f1 = spec_or_fail("always o1[t] = 1.");
		tref f2 = spec_or_fail("always !(o1[t] != 1).");
		CHECK( are_tau_equivalent<node_t>(f1, f2).value() );
	}

	// (a = 0 || b1 = 0) && ... && (a = 0 || b4 = 0) is
	// a = 0 || (b1 = 0 && ... && b4 = 0) by distributivity, so the
	// negated equivalence normalizes to F.
	TEST_CASE("are_tau_equivalent: distributed pair normalizes to F") {
		tref f1 = parse_wff_or_fail("(a = 0 || b1 = 0) && (a = 0 || b2 = 0)"
			" && (a = 0 || b3 = 0) && (a = 0 || b4 = 0)");
		tref f2 = parse_wff_or_fail("a = 0 || (b1 = 0 && b2 = 0 && b3 = 0"
			" && b4 = 0)");
		REQUIRE( f1 != nullptr );
		REQUIRE( f2 != nullptr );
		auto check = normalize_with_temp_simp<node_t>(
			tau::build_wff_neg(tau::build_wff_equiv(f1, f2)));
		REQUIRE( check.has_value() );
		CHECK( tau::get(check.value()).equals_F() );
		auto eq = are_tau_equivalent<node_t>(f1, f2);
		REQUIRE( eq.has_value() );
		CHECK( eq.value() );
	}

	// Paths without a verdict decided before a satisfiable one stay in the
	// report as demoted rejected candidates; with no satisfiable path,
	// every one of them is the failure.
	TEST_CASE("some_path_sat keeps the report of each undecided path") {
		tref fm = parse_wff_or_fail("a = 0 || b = 0 || c = 0");
		REQUIRE( fm != nullptr );
		auto count = [](const report& rep) {
			size_t n = 0;
			for (const auto& nd : rep.nodes())
				if (rep.str(nd.key) == "the path has no verdict"
					&& node_attr_text(rep, nd, tau_lang::label::value)) ++n;
			return n;
		};
		for (size_t undecided : { size_t{ 2 }, size_t{ 3 } }) {
			CAPTURE( undecided );
			size_t calls = 0;
			auto r = some_path_sat<node_t>(fm, [&](tref) {
				result<tref> v;
				if (++calls <= undecided)
					return v.with_error(code::solver_error,
						"no verdict");
				return v.with_value(tau::_T());
			});
			CHECK( count(r.report()) == undecided );
			if (undecided == 2) {
				REQUIRE( r.has_value() );
				CHECK( r.value() );
				CHECK( !r.report().has_error() );
			} else {
				CHECK( !r.has_value() );
				CHECK( report_has_code(r.report(), code::solver_error) );
			}
		}
	}

	// The paths of a static formula can be exponentially many: it is asked as
	// one question once `paths_before_whole` of them were refuted. The paths
	// of a formula over streams are the clauses its unrolling reads, so each
	// one is asked.
	TEST_CASE("some_path_sat asks a static formula of many paths as a whole") {
		// 32 paths
		std::string rules, over_streams;
		for (const char* v : { "a", "b", "c", "d", "e" }) {
			const std::string s(v), sep(rules.empty() ? "" : " && ");
			rules += sep + "(" + s + "1 = 0 || " + s + "2 = 0)";
			over_streams += sep + "(" + s + "1 o1[t] = 0 || "
				+ s + "2 o1[t] = 0)";
		}
		size_t calls = 0, undecided = 0;
		auto refute = [&](tref) {
			result<tref> v;
			if (++calls <= undecided)
				return v.with_error(code::solver_error, "no verdict");
			return v.with_value(tau::_F());
		};
		auto ask = [&](const std::string& fm, size_t without_verdict) {
			calls = 0, undecided = without_verdict;
			return some_path_sat<node_t>(parse_wff_or_fail(fm), refute);
		};
		auto r = ask(rules, 0);
		REQUIRE( r.has_value() );
		CHECK( r.value() );
		CHECK( calls == paths_before_whole );
		// x = 0 contradicts x y != 0 on every path
		r = ask("x = 0 && x y != 0 && " + rules, 0);
		REQUIRE( r.has_value() );
		CHECK( !r.value() );
		CHECK( calls == paths_before_whole );
		// a path without a verdict refutes nothing, and its error is a
		// warning once the whole formula decides
		r = ask("x = 0 && x y != 0 && " + rules, 2);
		REQUIRE( r.has_value() );
		CHECK( !r.value() );
		CHECK( calls == paths_before_whole + 2 );
		CHECK( !r.report().has_error() );
		r = ask(over_streams, 0);
		REQUIRE( r.has_value() );
		CHECK( !r.value() );
		CHECK( calls == 32 );
	}

	TEST_CASE("are_tau_equivalent: non-equivalent pair") {
		tref f1 = spec_or_fail("always o1[t] = 1.");
		tref f2 = spec_or_fail("always o1[t] = 0.");
		CHECK( !are_tau_equivalent<node_t>(f1, f2).value() );
	}

	// Closes: `simp_tau_unsat_valid` (src/satisfiability.tmpl.h:1549) had zero
	// direct tests. The valid case exercises the early `is_tau_impl(_T(), fm)`
	// return at line 1553.
	TEST_CASE("simp_tau_unsat_valid: valid formula collapses to T") {
		tref fm = spec_or_fail("always (o1[t] = 1 || o1[t] != 1).");
		CHECK( simp_tau_unsat_valid<node_t>(fm).value() == tau::_T() );
	}

	// Exercises the clause-filtering loop at src/satisfiability.tmpl.h:1557-1561:
	// the unsatisfiable disjunct is dropped, the satisfiable one survives.
	TEST_CASE("simp_tau_unsat_valid: drops an unsatisfiable disjunct") {
		// First disjunct is unsatisfiable: o2[t] = 0 together with
		// o2[t-1] = o2[t] forces o2[t-1] = 0, contradicting o2[t-1] != 0.
		// Second disjunct is satisfiable.
		tref fm = spec_or_fail(
			"(always (o2[t] = 0 && o2[t-1] = o2[t] && o2[t-1] != 0))"
			" || (always o1[t] = 1).");
		tref res = simp_tau_unsat_valid<node_t>(fm).value();
		REQUIRE( res != nullptr );
		CHECK( !tau::get(res).equals_F() );
		// simp_tau_unsat_valid guarantees no particular normal form for the
		// surviving disjuncts, so only satisfiability-equivalence is asserted.
		CHECK( is_tau_formula_sat<node_t>(res).value() );
	}

	// The whole formula is unsatisfiable, so `clauses` stays `{ _F() }` and
	// `build_wff_or({ _F() })` reduces back to `_F()`.
	TEST_CASE("simp_tau_unsat_valid: fully unsatisfiable formula yields F") {
		// From test_integration-satisfiability1.cpp:13 (known unsat).
		tref fm = spec_or_fail(
			"(always o1[t-1] = 0) && (sometimes o1[t] = 1 && o1[t-1] = 0).");
		tref res = simp_tau_unsat_valid<node_t>(fm).value();
		REQUIRE( res != nullptr );
		CHECK( tau::get(res).equals_F() );
	}

	// A lone clause over an input that no program meets is kept: as a
	// constant of type tau it may be joined to another such clause, and
	// the two join to one (`always i1[t] = 0` and `sometimes i1[t] != 0`).
	TEST_CASE("simp_tau_unsat_valid: keeps a lone unrealizable clause over an input") {
		tref fm = spec_or_fail("always i1[t] = 0.");
		auto res = simp_tau_unsat_valid<node_t>(fm);
		REQUIRE( res.has_value() );
		REQUIRE( res.value() != nullptr );
		CHECK( !tau::get(res.value()).equals_F() );
	}

	// Valid from step 0, whose witness is step 0, and unsatisfiable from 1.
	TEST_CASE("simp_tau_unsat_valid: validity holds from the start time") {
		tref fm = spec_or_fail("sometimes [t = 0].");
		CHECK( simp_tau_unsat_valid<node_t>(fm).value() == tau::_T() );
		auto later = simp_tau_unsat_valid<node_t>(fm, 1);
		REQUIRE( later.has_value() );
		CHECK( later.value() != tau::_T() );
	}
}

// -----------------------------------------------------------------------------
TEST_SUITE("satisfiability helpers") {

	// Closes: `transform_io_var` (src/satisfiability.tmpl.h:109) was only ever
	// reached indirectly. The three cases are the ones argued in its doc
	// comment at src/satisfiability.tmpl.h:100-106.
	TEST_CASE("transform_io_var: relative, current and constant time points") {
		// Every case here goes through spec_or_fail, because the in/out data
		// bit is assigned by *spec* parsing (see spec_io_vars). This used to
		// use bare wff parses, which left the io_vars classified as neither --
		// and the function's `else` branch then rebuilt them as outputs, which
		// happens to be the right answer for an `o`-named variable. So the
		// test passed while pinning the defect NEW-1 describes; it now
		// exercises the real is_output_variable() branch.
		trefs prev_vars = spec_io_vars("always o1[t-1] = 0.");
		tref v_prev = io_var_named(prev_vars, "o1");
		REQUIRE( v_prev != nullptr );
		REQUIRE( tau::get(v_prev).is_output_variable() );
		REQUIRE( get_io_var_shift<node_t>(v_prev) == 1 );
		tref r_prev = transform_io_var<node_t>(v_prev, 5).value();
		CHECK( is_io_initial<node_t>(r_prev) );
		CHECK( get_io_time_point<node_t>(r_prev) == 4 );
		CHECK( get_var_name<node_t>(r_prev) == "o1" );
		// UNVERIFIED: expected printed form of a lone `variable` node holding
		// an output io_var at a constant time point; derived from the printer
		// (src/tau_tree_printers.tmpl.h:813-827) and from the io-var spelling
		// used in test_integration-interpreter.cpp expectations.
		CHECK( tau::get(r_prev).to_str() == "o1[4]:tau" );

		// o1[t] @ 5 -> o1[5]  (shift 0)
		tref v_now = io_var_named(spec_io_vars("always o1[t] = 0."), "o1");
		REQUIRE( v_now != nullptr );
		REQUIRE( get_io_var_shift<node_t>(v_now) == 0 );
		tref r_now = transform_io_var<node_t>(v_now, 5).value();
		CHECK( is_io_initial<node_t>(r_now) );
		CHECK( get_io_time_point<node_t>(r_now) == 5 );

		// o1[0] is already constant and must be returned unchanged. This one
		// takes the is_io_initial early return before classification is ever
		// consulted, so a bare wff parse is fine here.
		tref v_const = first_io_var("o1[0] = 0");
		REQUIRE( is_io_initial<node_t>(v_const) );
		CHECK( transform_io_var<node_t>(v_const, 5).value() == v_const );

		// input streams take the build_in_var_at_n branch -- reachable only
		// with a classified io_var, hence the spec parse (see spec_io_vars)
		tref v_in = io_var_named(spec_io_vars("always i1[t-2] = 0."), "i1");
		REQUIRE( v_in != nullptr );
		REQUIRE( tau::get(v_in).is_input_variable() );
		tref r_in = transform_io_var<node_t>(v_in, 5).value();
		CHECK( tau::get(r_in).is_input_variable() );
		CHECK( get_io_time_point<node_t>(r_in) == 3 );
	}

	// Closes: `fm_at_time_point` (src/satisfiability.tmpl.h:277) is declared
	// public in src/satisfiability.h:41 but had no test.
	TEST_CASE("fm_at_time_point: instantiates a whole formula") {
		// Spec-parsed: fm_at_time_point calls transform_io_var, which needs the
		// in/out classification (see spec_io_vars). A wff_of parse leaves it
		// unset, and the old `else`-defaults-to-output behaviour made that look
		// like it worked for `o`-named variables.
		tref fm = spec_always_body("always o1[t] = o1[t-1].");
		REQUIRE( fm != nullptr );
		trefs vs = io_vars_of(fm);
		REQUIRE( vs.size() == 2 );
		tref res = fm_at_time_point<node_t>(fm, vs, 5).value();
		REQUIRE( res != nullptr );
		trefs rvs = io_vars_of(res);
		REQUIRE( rvs.size() == 2 );
		bool has4 = false, has5 = false;
		for (tref v : rvs) {
			CHECK( is_io_initial<node_t>(v) );
			int_t tp = get_io_time_point<node_t>(v);
			if (tp == 4) has4 = true;
			if (tp == 5) has5 = true;
		}
		CHECK( has4 );
		CHECK( has5 );
		// UNVERIFIED: expected printed form; the substitution is structural so
		// the shape is preserved, but the conjunct/operand order after
		// re-interning through the hooks is not something the code guarantees.
		CHECK( tau::get(res).to_str() == "o1[5]:tau = o1[4]:tau" );
	}

	TEST_CASE("fm_at_time_point: constant time points are left alone") {
		// Spec-parsed for the same reason as the case above.
		tref fm = spec_always_body("always o1[t] = o1[0].");
		REQUIRE( fm != nullptr );
		trefs vs = io_vars_of(fm);
		REQUIRE( vs.size() == 2 );
		tref res = fm_at_time_point<node_t>(fm, vs, 5).value();
		trefs rvs = io_vars_of(res);
		REQUIRE( rvs.size() == 2 );
		bool has0 = false, has5 = false;
		for (tref v : rvs) {
			int_t tp = get_io_time_point<node_t>(v);
			if (tp == 0) has0 = true;
			if (tp == 5) has5 = true;
		}
		CHECK( has0 );
		CHECK( has5 );
	}

	// Closes: `calculate_ctn` (src/satisfiability.tmpl.h:200) had no test at
	// all, and in particular its `is_left` operand-order handling
	// (lines 213-230) was completely unverified.
#ifdef TAU_PACK_HAS_BA_SBF
	TEST_CASE("calculate_ctn: all six kinds, both operand orders") {
		// calculate_ctn (src/satisfiability.tmpl.h) types its Boolean
		// constants through pack_bool_carrier_type, not a hardcoded sbf --
		// core naming no BA (AGENTS.md). Match that here instead of
		// assuming sbf specifically, which only holds when sbf outranks
		// every other carrier the configured pack offers.
		const size_t carrier_tid =
			get_ba_type_id<node_t>(pack_bool_carrier_type<node_t>());
		tref ba_1 = tau::_1(carrier_tid), ba_0 = tau::_0(carrier_tid);

		// equality / inequality are operand-order independent by construction
		for (bool num_first : { false, true }) {
			tref eq = make_ctn(tau::ctn_eq, num_first, 3);
			CHECK( calculate_ctn<node_t>(eq, 3) == ba_1 );
			CHECK( calculate_ctn<node_t>(eq, 2) == ba_0 );

			tref neq = make_ctn(tau::ctn_neq, num_first, 3);
			CHECK( calculate_ctn<node_t>(neq, 3) == ba_0 );
			CHECK( calculate_ctn<node_t>(neq, 2) == ba_1 );
		}

		// `[t >= 3]` (num on the right) means time_point >= 3
		tref t_gteq_3 = make_ctn(tau::ctn_gteq, false, 3);
		CHECK( calculate_ctn<node_t>(t_gteq_3, 2) == ba_0 );
		CHECK( calculate_ctn<node_t>(t_gteq_3, 3) == ba_1 );
		CHECK( calculate_ctn<node_t>(t_gteq_3, 4) == ba_1 );
		// `[3 >= t]` (num on the left) means 3 >= time_point
		tref three_gteq_t = make_ctn(tau::ctn_gteq, true, 3);
		CHECK( calculate_ctn<node_t>(three_gteq_t, 2) == ba_1 );
		CHECK( calculate_ctn<node_t>(three_gteq_t, 3) == ba_1 );
		CHECK( calculate_ctn<node_t>(three_gteq_t, 4) == ba_0 );

		// `[t > 3]` vs `[3 > t]`
		tref t_gt_3 = make_ctn(tau::ctn_gt, false, 3);
		CHECK( calculate_ctn<node_t>(t_gt_3, 3) == ba_0 );
		CHECK( calculate_ctn<node_t>(t_gt_3, 4) == ba_1 );
		tref three_gt_t = make_ctn(tau::ctn_gt, true, 3);
		CHECK( calculate_ctn<node_t>(three_gt_t, 2) == ba_1 );
		CHECK( calculate_ctn<node_t>(three_gt_t, 3) == ba_0 );

		// `[t <= 3]` vs `[3 <= t]` (the doc example at
		// src/satisfiability.tmpl.h:194-197 uses `t <= 3`)
		tref t_lteq_3 = make_ctn(tau::ctn_lteq, false, 3);
		CHECK( calculate_ctn<node_t>(t_lteq_3, 2) == ba_1 );
		CHECK( calculate_ctn<node_t>(t_lteq_3, 3) == ba_1 );
		CHECK( calculate_ctn<node_t>(t_lteq_3, 5) == ba_0 );
		tref three_lteq_t = make_ctn(tau::ctn_lteq, true, 3);
		CHECK( calculate_ctn<node_t>(three_lteq_t, 2) == ba_0 );
		CHECK( calculate_ctn<node_t>(three_lteq_t, 3) == ba_1 );
		CHECK( calculate_ctn<node_t>(three_lteq_t, 5) == ba_1 );

		// `[t < 3]` vs `[3 < t]`
		tref t_lt_3 = make_ctn(tau::ctn_lt, false, 3);
		CHECK( calculate_ctn<node_t>(t_lt_3, 2) == ba_1 );
		CHECK( calculate_ctn<node_t>(t_lt_3, 3) == ba_0 );
		tref three_lt_t = make_ctn(tau::ctn_lt, true, 3);
		CHECK( calculate_ctn<node_t>(three_lt_t, 3) == ba_0 );
		CHECK( calculate_ctn<node_t>(three_lt_t, 4) == ba_1 );
	}
#endif // TAU_PACK_HAS_BA_SBF

	// Closes: `is_initial_ctn_phase` (src/satisfiability.tmpl.h:257) had no
	// test. Unlike calculate_ctn it reads `condition` without looking at which
	// side the numeral is on, i.e. it is deliberately side-independent; that
	// property was entirely unverified. Equality/inequality kinds are excluded
	// because the function DBG-asserts they were converted away already.
	TEST_CASE("is_initial_ctn_phase: boundaries and side-independence") {
		for (bool num_first : { false, true }) {
			// gteq: condition >= time_point, condition == 3
			tref gteq = make_ctn(tau::ctn_gteq, num_first, 3);
			CHECK(  is_initial_ctn_phase<node_t>(gteq, 0) );
			CHECK(  is_initial_ctn_phase<node_t>(gteq, 3) );
			CHECK( !is_initial_ctn_phase<node_t>(gteq, 4) );

			// gt: condition + 1 >= time_point
			tref gt = make_ctn(tau::ctn_gt, num_first, 3);
			CHECK(  is_initial_ctn_phase<node_t>(gt, 4) );
			CHECK( !is_initial_ctn_phase<node_t>(gt, 5) );

			// lteq: condition + 1 >= time_point (doc example: t <= 3 is in
			// the initial phase for time_point in {0..4})
			tref lteq = make_ctn(tau::ctn_lteq, num_first, 3);
			CHECK(  is_initial_ctn_phase<node_t>(lteq, 0) );
			CHECK(  is_initial_ctn_phase<node_t>(lteq, 4) );
			CHECK( !is_initial_ctn_phase<node_t>(lteq, 5) );

			// lt: condition >= time_point
			tref lt = make_ctn(tau::ctn_lt, num_first, 3);
			CHECK(  is_initial_ctn_phase<node_t>(lt, 3) );
			CHECK( !is_initial_ctn_phase<node_t>(lt, 4) );
		}
	}

	// Closes: `constant_io_comp` (src/satisfiability.tmpl.h:385) had no test.
	// Case taken from its doc example at src/satisfiability.tmpl.h:377-381.
	TEST_CASE("constant_io_comp: sorts { o1[2], i1[2], o1[0] }") {
		trefs vs = {
			tau::trim(build_out_var_at_n<node_t>("o1", 2, 0)),
			tau::trim(build_in_var_at_n<node_t>("i1", 2, 0)),
			tau::trim(build_out_var_at_n<node_t>("o1", 0, 0)),
		};
		std::sort(vs.begin(), vs.end(), constant_io_comp<node_t>);
		// ascending time point first
		CHECK( get_io_time_point<node_t>(vs[0]) == 0 );
		CHECK( tau::get(vs[0]).is_output_variable() );
		// tie on time point 2: input before output
		CHECK( get_io_time_point<node_t>(vs[1]) == 2 );
		CHECK( tau::get(vs[1]).is_input_variable() );
		CHECK( get_io_time_point<node_t>(vs[2]) == 2 );
		CHECK( tau::get(vs[2]).is_output_variable() );
	}

	// Closes: `is_run_satisfiable` (src/satisfiability.tmpl.h:440) had no
	// test. The two short-circuits at lines 448-449 and the two quantification
	// branches at lines 466-468 are pinned here. Formulas from the doc example
	// at src/satisfiability.tmpl.h:425-437.
	TEST_CASE("is_run_satisfiable: T and F short-circuits") {
		CHECK(  is_run_satisfiable<node_t>(tau::_T()).value() );
		CHECK( !is_run_satisfiable<node_t>(tau::_F()).value() );
	}

	TEST_CASE("is_run_satisfiable: satisfiable fully instantiated run") {
		// The always-part of "smaller_lookback_one_st"
		// (test_integration-satisfiability1.cpp:17) instantiated at 0 and 1:
		// an output stream constantly equal to 1 exists.
		tref run = parse_wff_or_fail("o1[0] = 1 && o1[1] = o1[0]");
		REQUIRE( run != nullptr );
		CHECK( is_run_satisfiable<node_t>(run).value() );
	}

	TEST_CASE("is_run_satisfiable: unsatisfiable fully instantiated run") {
		// o1[1] = o1[0] = 0 contradicts o1[1] != 0. Output streams are
		// existentially quantified, so no assignment exists.
		tref run = parse_wff_or_fail("o1[0] = 0 && o1[1] = o1[0] && o1[1] != 0");
		REQUIRE( run != nullptr );
		CHECK( !is_run_satisfiable<node_t>(run).value() );
	}

	TEST_CASE("is_run_satisfiable: input streams are universally quantified") {
		// `i1[0] = 0` does not hold for every value of the input stream, so
		// the universally quantified run is unsatisfiable. The input/output
		// distinction only exists for spec-parsed io_vars (see
		// spec_io_vars), so the run has to be built from one.
		tref in_run = tau::trim2(spec_or_fail("always i1[0] = 0."));
		REQUIRE( in_run != nullptr );
		REQUIRE( io_var_named(io_vars_of(in_run), "i1") != nullptr );
		REQUIRE( tau::get(io_var_named(io_vars_of(in_run), "i1"))
			.is_input_variable() );
		CHECK( !is_run_satisfiable<node_t>(in_run).value() );
		// ...while the same formula over an output stream is satisfiable.
		tref out_run = tau::trim2(spec_or_fail("always o1[0] = 0."));
		REQUIRE( out_run != nullptr );
		CHECK( is_run_satisfiable<node_t>(out_run).value() );
	}

	// Closes: `get_lookback_after_normalization` (src/satisfiability.tmpl.h:67)
	// had no test; `get_max_shift`/`get_max_initial` had no direct test on a
	// hand-built io_var vector either. Case from the doc example at
	// src/satisfiability.tmpl.h:60-64, extended with a shift and a temporary.
	TEST_CASE("get_lookback_after_normalization / get_max_shift / get_max_initial") {
		trefs vs = {
			tau::trim(build_out_var_at_n<node_t>("o1", 0, 0)),
			tau::trim(build_out_var_at_n<node_t>("o1", 2, 0)),
			tau::trim(build_in_var_at_t<node_t>(
				build_var_name<node_t>("i1"), 0, "t")),
			tau::trim(build_out_var_at_t_minus<node_t>("o2", 3, 0, "t")),
			tau::trim(build_out_var_at_t_minus<node_t>("_f0", 5, 0, "t")),
		};
		// only the constant-time variables count, largest wins
		CHECK( get_lookback_after_normalization<node_t>(vs) == 2 );
		CHECK( get_max_initial<node_t>(vs) == 2 );
		// largest relative shift, temporaries included
		CHECK( get_max_shift<node_t>(vs) == 5 );
		// ...and excluded (the `_`-prefixed flag stream is skipped)
		CHECK( get_max_shift<node_t>(vs, true) == 3 );

		// degenerate inputs
		trefs empty;
		CHECK( get_lookback_after_normalization<node_t>(empty) == 0 );
		CHECK( get_max_shift<node_t>(empty) == 0 );
		CHECK( get_max_initial<node_t>(empty) == -1 );
	}

	// Closes: `has_temporary_io_var` (src/satisfiability.tmpl.h:79) had no test.
	TEST_CASE("has_temporary_io_var") {
		tref with_temp = tau::build_bf_eq_0(
			build_out_var_at_n<node_t>("_f0", 0, 0));
		REQUIRE( with_temp != nullptr );
		CHECK( has_temporary_io_var<node_t>(with_temp) );

		tref without = parse_wff_or_fail("o1[0] = 0 && i1[t] = 1");
		REQUIRE( without != nullptr );
		CHECK( !has_temporary_io_var<node_t>(without) );
	}

	// Closes: SO-7. `transform_ctn_to_streams`
	// (src/satisfiability.tmpl.h:794) numbers its generated flag streams from a
	// function-local *static* counter (line 816), so results depend on call
	// history unless `reset_ctn_id` is passed. Nothing pinned that before.
	TEST_CASE("transform_ctn_to_streams: static flag counter and reset") {
		tref fm = parse_wff_or_fail("[t <= 3] && o1[t] = 0");
		REQUIRE( fm != nullptr );
		REQUIRE( tau::get(fm).find_top(is<node_t, tau::constraint>) != nullptr );

		// reset first, so the test does not depend on earlier test cases
		tref inits = tau::_T(), rules = tau::_T();
		tref r0 = transform_ctn_to_streams<node_t>(fm, inits, rules, 0, 0, true).value();
		REQUIRE( r0 != nullptr );
		std::string s0 = tau::get(r0).to_str();
		CHECK( str_has(s0, "_f0") );
		// the constraint is gone, replaced by the flag stream
		CHECK( tau::get(r0).find_top(is<node_t, tau::constraint>) == nullptr );
		// `t <= 3` with start_time 0 is in its initial phase for t in {0..4},
		// so initial conditions and a recurrence rule were produced
		CHECK( inits != tau::_T() );
		CHECK( rules != tau::_T() );

		// no reset: the static counter keeps counting up
		tref inits1 = tau::_T(), rules1 = tau::_T();
		tref r1 = transform_ctn_to_streams<node_t>(fm, inits1, rules1, 0, 0,
									false).value();
		std::string s1 = tau::get(r1).to_str();
		CHECK( str_has(s1, "_f1") );
		CHECK( !str_has(s1, "_f0") );

		tref inits2 = tau::_T(), rules2 = tau::_T();
		tref r2 = transform_ctn_to_streams<node_t>(fm, inits2, rules2, 0, 0,
									false).value();
		CHECK( str_has(tau::get(r2).to_str(), "_f2") );

		// reset again: numbering restarts at _f0 and the very first result is
		// reproduced exactly
		tref inits3 = tau::_T(), rules3 = tau::_T();
		tref r3 = transform_ctn_to_streams<node_t>(fm, inits3, rules3, 0, 0,
									true).value();
		CHECK( str_has(tau::get(r3).to_str(), "_f0") );
		CHECK( r3 == r0 );
	}

	TEST_CASE("transform_ctn_to_streams: formula without constraints is returned as is") {
		tref fm = parse_wff_or_fail("o1[t] = 0");
		tref inits = tau::_T(), rules = tau::_T();
		tref res = transform_ctn_to_streams<node_t>(fm, inits, rules, 0, 0,
									true).value();
		CHECK( res == fm );
		// flag_initials is unconditionally (re)set to T at line 812
		CHECK( inits == tau::_T() );
		CHECK( rules == tau::_T() );
	}

	// Closes: `transform_back_non_initials` (src/satisfiability.tmpl.h:700)
	// had no test. With io_vars at constant time points 2 and 3 the lookback
	// is 3, so o1[3] becomes o1[t] (3 - 3 == 0) and o1[2] becomes o1[t-1].
	TEST_CASE("transform_back_non_initials: constant time points become relative") {
		tref fm = parse_wff_or_fail("o1[3] = 0 && o1[2] = 0");
		REQUIRE( fm != nullptr );
		REQUIRE( io_vars_of(fm).size() == 2 );
		tref res = transform_back_non_initials<node_t>(fm, 1);
		REQUIRE( res != nullptr );
		trefs rvs = io_vars_of(res);
		REQUIRE( rvs.size() == 2 );
		bool shift0 = false, shift1 = false;
		for (tref v : rvs) {
			CHECK( !is_io_initial<node_t>(v) );
			int_t sh = get_io_var_shift<node_t>(v);
			if (sh == 0) shift0 = true;
			if (sh == 1) shift1 = true;
		}
		CHECK( shift0 );
		CHECK( shift1 );
	}

	TEST_CASE("transform_back_non_initials: variables at or below the bound stay put") {
		// highest_init_cond = 3 skips both io_vars (line 714), so nothing
		// is rewritten.
		tref fm = parse_wff_or_fail("o1[3] = 0 && o1[2] = 0");
		tref res = transform_back_non_initials<node_t>(fm, 3);
		REQUIRE( res != nullptr );
		for (tref v : io_vars_of(res))
			CHECK( is_io_initial<node_t>(v) );
	}

	// Closes: `make_initial_run` (src/satisfiability.tmpl.h:1203) had no test.
	TEST_CASE("make_initial_run: T for zero lookback, instantiated run otherwise") {
		// Spec-parsed: make_initial_run instantiates through
		// transform_io_var, which needs the in/out classification.
		tref aw = spec_always_body("always o1[t] = o1[t-1].");
		REQUIRE( aw != nullptr );
		// The loop body never runs, so `run` stays the empty-conjunct
		// identity `T`, reported as a value (not an error) so callers can
		// tell it apart from a normalization failure.
		auto empty_run = make_initial_run<node_t>(aw, 0);
		REQUIRE( empty_run.has_value() );
		CHECK( tau::get(empty_run.value()).equals_T() );

		auto run_res = make_initial_run<node_t>(aw, 2);
		REQUIRE( run_res.has_value() );
		tref run = run_res.value();
		REQUIRE( run != nullptr );
		// every io_var of the run refers to a constant time point
		trefs rvs = io_vars_of(run);
		CHECK( !rvs.empty() );
		for (tref v : rvs) CHECK( is_io_initial<node_t>(v) );
	}

	// The initial segment of the always part lies right before the run, in
	// absolute time: at start_time 3 it is asked at steps 3.., not 0...
	TEST_CASE("make_initial_run: the segment starts at start_time") {
		tref aw = spec_always_body("always o1[t] = 0.");
		REQUIRE( aw != nullptr );
		auto run_res = make_initial_run<node_t>(aw, 1, 0, 3);
		REQUIRE( run_res.has_value() );
		trefs rvs = io_vars_of(run_res.value());
		REQUIRE( !rvs.empty() );
		for (tref v : rvs) {
			CHECK( is_io_initial<node_t>(v) );
			CHECK( get_io_time_point<node_t>(v) == 3 );
		}
	}

	// The always part forces o1[3] = 0, and the sometimes can only read
	// o1[3] and later steps, so it cannot hold at start_time 3.
	TEST_CASE("is_tau_formula_sat: a sometimes after a start_time reads the always part there") {
		auto sat = [](const char* spec, int_t start_time) {
			auto r = is_tau_formula_sat<node_t>(spec_or_fail(spec),
								start_time);
			REQUIRE( r.has_value() );
			return r.value();
		};
		CHECK( !sat("(always o1[t] = 0) && (sometimes o1[t-1] = 1).", 0) );
		CHECK( !sat("(always o1[t] = 0) && (sometimes o1[t-1] = 1).", 3) );
		// control: the sometimes reads another stream, which is free
		CHECK( sat("(always o1[t] = 0) && (sometimes o2[t-1] = 1).", 3) );
	}

	// Closes: `transform_to_eventual_variables`
	// (src/satisfiability.tmpl.h:1056) had no test. The no-`sometimes`
	// early return at line 1062 is the identity, which
	// `transform_to_execution` relies on to detect non-temporal formulas.
	TEST_CASE("transform_to_eventual_variables: identity without a sometimes") {
		tref fm = spec_or_fail("always o1[t] = 1.");
		auto res = transform_to_eventual_variables<node_t>(fm, true, 0).value();
		CHECK( res.first == fm );
		CHECK( res.second == 0 );
	}

	// The inputs of a sometimes stay free streams, quantified at their
	// step by the fixpoint searches: no constant stands in for them.
	TEST_CASE("transform_to_eventual_variables: the inputs of a sometimes stay streams") {
		tref fm = spec_or_fail("sometimes o1[t] = i1[t].");
		auto res = transform_to_eventual_variables<node_t>(fm, true, 0);
		REQUIRE( res.has_value() );
		REQUIRE( res.value().first != nullptr );
		CHECK( tau::get(res.value().first).find_top(
			is_child<node_t, tau::uconst_name>) == nullptr );
		CHECK( tau::get(res.value().first).find_top(
			is_child<node_t, tau::io_var>) != nullptr );
	}

	TEST_CASE("transform_to_eventual_variables: introduces an _eN flag stream") {
		tref fm = spec_or_fail(
			"(always o1[t] = 1) && (sometimes o2[t-2] = 0).");
		auto res = transform_to_eventual_variables<node_t>(fm, true, 0).value();
		REQUIRE( res.first != nullptr );
		CHECK( res.first != fm );
		// max_st_lookback is the greatest lookback among the `sometimes`
		// clauses only (select_top_until stops at the always-part)
		CHECK( res.second == 2 );
		// a generated `_e0` stream must now be present
		CHECK( has_temporary_io_var<node_t>(res.first) );
		// the result keeps a `sometimes` clause tracking the flags
		CHECK( tau::get(res.first)
			.find_top(is_child<node_t, tau::wff_sometimes>) != nullptr );
	}

	// Closes: `always_to_unbounded_continuation`
	// (src/satisfiability.tmpl.h:904) had no test. The `_F()` return at
	// line 980 (run became unsatisfiable) is the interesting one.
	TEST_CASE("always_to_unbounded_continuation: unsatisfiable always-part yields F") {
		// o1[t] = 0 with o1[t-1] = o1[t] forces o1[t-1] = 0, contradicting
		// o1[t-1] != 0, so the very first run is already unsatisfiable.
		tref spec = spec_or_fail(
			"always (o1[t] = 0 && o1[t-1] = o1[t] && o1[t-1] != 0).");
		tref aw = tau::get(spec).find_top(is_child<node_t, tau::wff_always>);
		REQUIRE( aw != nullptr );
		auto res = always_to_unbounded_continuation<node_t>(aw, 0, false);
		REQUIRE( res.has_value() );
		CHECK( res.value() == tau::_F() );
	}

	TEST_CASE("always_to_unbounded_continuation: satisfiable always-part is not F") {
		// Always-part of "smaller_lookback_one_st"
		// (test_integration-satisfiability1.cpp:17): o1 constantly 1.
		tref spec = spec_or_fail("always o1[t] = o1[t-1] && o1[t-1] = 1.");
		tref aw = tau::get(spec).find_top(is_child<node_t, tau::wff_always>);
		REQUIRE( aw != nullptr );
		auto res = always_to_unbounded_continuation<node_t>(aw, 0, false);
		REQUIRE( res.has_value() );
		REQUIRE( res.value() != nullptr );
		CHECK( !tau::get(res.value()).equals_F() );
	}

	// Asked from step 2147483647, the run of the always part asks step
	// 2147483648, which Tau does not represent. The spec is refused with
	// that time point, and the decision passes the refusal on as it is:
	// it used to add that the temporal normalization stopped and the
	// specification could not be decided, as if a search had no result.
	TEST_CASE("always_to_unbounded_continuation: a time point past the last is refused") {
		tref spec = spec_or_fail("always o1[t] = o1[t-1]'.");
		tref aw = tau::get(spec).find_top(is_child<node_t, tau::wff_always>);
		REQUIRE( aw != nullptr );
		auto res = always_to_unbounded_continuation<node_t>(aw,
			2147483647, false);
		REQUIRE( !res.has_value() );
		CHECK( refused_time_point(res.report()) );
		CHECK( !refused_time_point(always_to_unbounded_continuation<node_t>(
			aw, 0, false).report()) );
	}

	TEST_CASE("is_tau_formula_sat: a time point past the last is a refusal") {
		auto res = is_tau_formula_sat<node_t>(
			spec_or_fail("always o1[t] = o1[t-1]'."), 2147483647);
		REQUIRE( !res.has_value() );
		CHECK( refused_time_point(res.report()) );
		CHECK( report_has_code(res.report(), code::unsupported_operation) );
		CHECK( !report_has_code(res.report(), code::solver_error) );
		// the same spec from step 0 is decided
		auto from_0 = is_tau_formula_sat<node_t>(
			spec_or_fail("always o1[t] = o1[t-1]'."));
		REQUIRE( from_0.has_value() );
		CHECK( from_0.value() );
	}

	// find_fixpoint_chi on a three-stage delay chain with the target
	// o4[t] = 1. From the state where o1..o4 are all 0 at time 1, o4 can
	// only become 1 four steps later (o1[2] = 1 gives o4[5] = 1), so the
	// fixpoint needs at least four unrolling steps and must accept that
	// state.
	static std::pair<tref, int_t> delay_chain_chi(const char* extra) {
		std::string aw = std::string("always (o2[t] = o1[t-1] && "
			"o3[t] = o2[t-1] && o4[t] = o3[t-1]") + extra + ").";
		tref chi_base = spec_always_body(aw.c_str());
		tref st = spec_always_body("always o4[t] = 1.");
		REQUIRE( chi_base != nullptr );
		REQUIRE( st != nullptr );
		trefs io_vars = io_vars_of(tau::build_wff_and(chi_base, st));
		std::set<std::pair<std::string, int_t>> initials;
		auto res = find_fixpoint_chi<node_t>(chi_base, st, io_vars,
			initials, 1);
		REQUIRE( res.has_value() );
		return res.value();
	}

	static tref all_zero_at_1() {
		return spec_always_body("always (o1[1] = 0 && o2[1] = 0 "
			"&& o3[1] = 0 && o4[1] = 0).");
	}

	TEST_CASE("find_fixpoint_chi: reachability grows past the lookback") {
		auto [chi, steps] = delay_chain_chi("");
		CHECK( steps >= 4 );
		auto sat = is_run_satisfiable<node_t>(
			tau::build_wff_and(chi, all_zero_at_1()));
		REQUIRE( sat.has_value() );
		CHECK( sat.value() );
	}

	TEST_CASE("find_fixpoint_chi: an unreachable target stays unreachable") {
		// With o1 held at 0 the zero state never reaches o4[t] = 1.
		auto [chi, steps] = delay_chain_chi(" && o1[t] = 0");
		auto sat = is_run_satisfiable<node_t>(
			tau::build_wff_and(chi, all_zero_at_1()));
		REQUIRE( sat.has_value() );
		CHECK( !sat.value() );
	}
}

// -----------------------------------------------------------------------------
TEST_SUITE("satisfiability regression") {

	// An unresolved function/predicate symbol has no definition to decide
	// it: transform_to_execution reports an error and gives no verdict
	// (issue #196: answering F turned `sat k() = 7` into F and
	// `valid k() != 7` into T).
	TEST_CASE("transform_to_execution: unresolved ref is an error, not a verdict") {
		// `f` has no recurrence relation defining it, so it survives as a
		// `ref` node under `wff_ref` (the bare `f(x).` spec shape is the one
		// used in test_integration-nso_rr_fixed_point.cpp:84).
		tref fm = spec_or_fail("f(x).");
		REQUIRE( fm != nullptr );
		REQUIRE( tau::get(fm).find_top(is<node_t, tau::ref>) != nullptr );
		auto r = transform_to_execution<node_t>(fm);
		REQUIRE( r.has_error() );
	}

	// Closes: the purely non-temporal branch at
	// src/satisfiability.tmpl.h:1451-1466 was unpinned: with no always-part
	// and no sometimes-part the decision is delegated to
	// is_non_temp_nso_satisfiable, and the formula itself is returned when
	// satisfiable.
	TEST_CASE("transform_to_execution: non-temporal unsatisfiable formula returns F") {
		tref fm = spec_or_fail("o1[0] = 0 && o1[1] = o1[0] && o1[1] != 0.");
		REQUIRE( fm != nullptr );
		REQUIRE( tau::get(fm)
			.find_top(is_child<node_t, tau::wff_always>) == nullptr );
		REQUIRE( tau::get(fm)
			.find_top(is_child<node_t, tau::wff_sometimes>) == nullptr );
		CHECK( transform_to_execution<node_t>(fm).value() == tau::_F() );
	}

	TEST_CASE("transform_to_execution: non-temporal satisfiable formula is returned unchanged") {
		tref fm = spec_or_fail("o1[0] = 0 && o1[1] = o1[0].");
		REQUIRE( fm != nullptr );
		tref res = transform_to_execution<node_t>(fm).value();
		REQUIRE( res != nullptr );
		CHECK( !tau::get(res).equals_F() );
		// `elim_aw(fm)` is the identity here: there is no `wff_always` child
		CHECK( res == fm );
	}
}

	// Closes: SO-16. `get_uninterpreted_constants_constraints` is a live
	// interpreter dependency (model computation for the uninterpreted
	// constants of a specification during its execution) with zero direct
	// coverage.
	TEST_CASE("get_uninterpreted_constants_constraints: continuation with a constant") {
		trefs with_inputs = spec_io_vars("always o1[t] = i1[t].");
		REQUIRE( with_inputs.size() == 2 );
		// `i = _i_0` for the input stream, as a continuation that pins an
		// input to an uninterpreted constant
		tref guard = tau::_T();
		for (tref v : with_inputs) {
			if (!tau::get(v).is_input_variable()) continue;
			guard = tau::build_wff_and(guard, tau::build_bf_eq(
				tau::get(tau::bf, v), tau::build_bf_uconst(
					"_" + tau::get(v).to_str(), "0",
					tau::get(v).get_ba_type())));
		}
		REQUIRE( guard != nullptr );
		REQUIRE( guard != tau::_T() );
		// The guard alone is a valid unbound continuation: its io_vars
		// sit at constant time positions, per the function's contract.
		trefs io_vars = tau::get(guard)
			.select_top(is_child<node_t, tau::io_var>);
		REQUIRE( !io_vars.empty() );
		tref ctns = get_uninterpreted_constants_constraints<node_t>(
			guard, io_vars, 0).value();
		REQUIRE( ctns != nullptr );
		// The function computes a MODEL for the guard's uninterpreted
		// constants: no uconst survives into the returned constraints.
		CHECK( tau::get(ctns).find_top(
			is_child<node_t, tau::uconst_name>) == nullptr );
		// io_vars is rewritten to constant-time instances by contract
		for (tref v : io_vars)
			CHECK( is_io_initial<node_t>(v) );
	}
// -----------------------------------------------------------------------------
// pin_written_warm_ups reads the lookback a clause keeps off the body rebuilt
// through the construction hooks, the tree the decision procedures normalize
// (src/satisfiability.h, pin_written_warm_ups).
TEST_SUITE("pin_written_warm_ups on the folded body") {

	// The body of the statement @p stmt (a wff wrapping wff_always or
	// wff_sometimes), as in spec_always_body.
	static tref statement_body(tref stmt) {
		REQUIRE( stmt != nullptr );
		return tau::trim2(stmt);
	}

	// Deepest lookback the normal form of @p body keeps once the body is
	// rebuilt through the construction hooks.
	static int_t folded_kept_lookback(tref body) {
		auto nf = normalize_non_temp<node_t>(tau::reget(body));
		REQUIRE( nf.has_value() );
		return nf.value() ? get_max_shift<node_t>(io_vars_of(nf.value()))
			: 0;
	}

	// Deepest lookback @p body is written with.
	static int_t written_lookback(tref body) {
		return get_max_shift<node_t>(io_vars_of(body));
	}

	// A clause whose normal form keeps the lookback it is written with
	// needs no marker: the formula comes back as the node it was given,
	// in both polarities and without temporal operator.
	TEST_CASE("pin_written_warm_ups: a clause that keeps its lookback is returned as is") {
		const char* specs[] = {
#ifdef TAU_PACK_HAS_BA_BV
			// a definition over the previous value and an input, and a
			// conditional second output
			"always o1[t]:bv[8] = o1[t-1]:bv[8] + i1[t]:bv[8] && "
				"(i1[t]:bv[8] = { 0 } ? o2[t]:bv[8] = o1[t-1]:bv[8] "
				": o2[t]:bv[8] = { 1 }).",
			// the same always part under a negation
			"!(always o1[t]:bv[8] = o1[t-1]:bv[8] + i1[t]:bv[8]).",
#endif
			// a conditional whose branches differ keeps the lookback of
			// its condition
			"always (o1[t-2] = 0 ? o2[t] = 1 : o2[t] = 0).",
			// an always part and a sometimes clause, both reading the past
			"(always o2[t] = 1 && o1[t-2] = 0) && (sometimes o3[t] = o3[t-1]).",
			// no temporal operator
			"o2[t] = 1 && i1[t-1] = 0.",
		};
		for (const char* spec : specs) {
			CAPTURE( spec );
			tref fm = spec_as_written(spec);
			REQUIRE( fm != nullptr );
			auto r = pin_written_warm_ups<node_t>(fm);
			REQUIRE( r.has_value() );
			CHECK( r.value() == fm );
			CHECK( warm_up_pin(r.value()) == -1 );
		}
		// the always body of the conditional whose branches differ
		// keeps its lookback once folded
		tref body = statement_body(tau::get(spec_as_written(
			"always (o1[t-2] = 0 ? o2[t] = 1 : o2[t] = 0)."))
			.find_top(is_child<node_t, tau::wff_always>));
		CHECK( written_lookback(body) == 2 );
		CHECK( folded_kept_lookback(body) == 2 );
	}

	// Without a marker the tree the decision procedures receive is the
	// folded one: built as written, pinned and rebuilt through the hooks,
	// it is the node the folded build gives, and so are its normal form
	// and its execution form.
	TEST_CASE("pin_written_warm_ups: without a marker the decided tree is the folded one") {
		const char* specs[] = {
#ifdef TAU_PACK_HAS_BA_BV
			"always o1[t]:bv[8] = o1[t-1]:bv[8] + i1[t]:bv[8] && "
				"(i1[t]:bv[8] = { 0 } ? o2[t]:bv[8] = o1[t-1]:bv[8] "
				": o2[t]:bv[8] = { 1 }).",
#endif
			"always (o1[t-2] = 0 ? o2[t] = 1 : o2[t] = 0).",
			"(always o2[t] = 1 && o1[t-2] = 0) && (sometimes o3[t] = o3[t-1]).",
		};
		for (const char* spec : specs) {
			CAPTURE( spec );
			// the folded side first, before the specification is pinned
			tref folded = tau::reget(spec_or_fail(spec));
			REQUIRE( folded != nullptr );
			auto folded_nf = normalize_with_temp_simp<node_t>(folded);
			REQUIRE( folded_nf.has_value() );
			auto folded_ex = transform_to_execution<node_t>(folded);
			REQUIRE( folded_ex.has_value() );
			const std::string folded_nf_str =
				tau::get(folded_nf.value()).to_str();
			const std::string folded_ex_str =
				tau::get(folded_ex.value()).to_str();

			tref raw = spec_as_written(spec);
			REQUIRE( raw != nullptr );
			auto pinned = pin_written_warm_ups<node_t>(raw);
			REQUIRE( pinned.has_value() );
			REQUIRE( pinned.value() == raw );
			tref decided = tau::reget(pinned.value());
			CHECK( decided == folded );
			auto nf = normalize_with_temp_simp<node_t>(decided);
			REQUIRE( nf.has_value() );
			CHECK( nf.value() == folded_nf.value() );
			CHECK( tau::get(nf.value()).to_str() == folded_nf_str );
			auto ex = transform_to_execution<node_t>(decided);
			REQUIRE( ex.has_value() );
			CHECK( ex.value() == folded_ex.value() );
			CHECK( tau::get(ex.value()).to_str() == folded_ex_str );
		}
	}

	// A clause whose folded body drops the literal that carries its
	// lookback keeps the marker at the lookback it is written with: a
	// tautology, an absorbed literal, and a conditional the hooks fold
	// to one branch; the cases over bv[8] run where the pack holds bv.
	TEST_CASE("pin_written_warm_ups: the marker follows the normal form of the folded body") {
		struct pin_case { const char* spec; int_t k; };
		const pin_case always_cases[] = {
			{ "(always (o2[t] = 1 && o1[t-2] = o1[t-2])) && "
				"(sometimes o2[t-1] = 0).", 2 },
			{ "(always (o2[t] = 1 && (o1[t-2] | o1[t-2]') = 1)) && "
				"(sometimes o2[t-1] = 0).", 2 },
			// a conditional whose branches are the same folds to its
			// branch and drops the literal that carries the lookback
			{ "always (o1[t-2] = 0 ? o2[t] = 1 : o2[t] = 1).", 2 },
			{ "(always (o3[t] = 1 && "
				"(o1[t-3] = 0 ? o2[t] = o2[t-1] : o2[t] = o2[t-1]))) && "
				"(sometimes o3[t-1] = 0).", 3 },
#ifdef TAU_PACK_HAS_BA_BV
			{ "(always (o2[t]:bv[8] = 1 && "
				"o1[t-2]:bv[8] = o1[t-2]:bv[8])) && "
				"(sometimes o2[t-1]:bv[8] = 0).", 2 },
			{ "always (o1[0]:bv[8] = { 3 } && o1[1]:bv[8] = { 2 } && "
				"o1[2]:bv[8] = { 0 } && "
				"(o1[t-1]:bv[8] = { 2 } ? "
				"(o1[t-1]:bv[8] = o1[t-3]:bv[8] ? "
				"o1[t]:bv[8] = o1[t-1]:bv[8] : o1[t]:bv[8] = o1[t-1]:bv[8]) "
				": o1[t]:bv[8] = i1[t]:bv[8])).", 3 },
			// a conditional on a constant folds to one branch
			{ "always (o1[0]:bv[8] = { 3 } && "
				"({ 3 }:bv[8] < { 200 }:bv[8] ? o1[t]:bv[8] = i1[t]:bv[8] "
				": o1[t]:bv[8] = o1[t-2]:bv[8])).", 2 },
#endif
		};
		for (const auto& c : always_cases) {
			CAPTURE( c.spec );
			tref fm = spec_as_written(c.spec);
			REQUIRE( fm != nullptr );
			tref body = statement_body(tau::get(fm)
				.find_top(is_child<node_t, tau::wff_always>));
			CHECK( written_lookback(body) == c.k );
			CHECK( folded_kept_lookback(body) < c.k );
			auto r = pin_written_warm_ups<node_t>(fm);
			REQUIRE( r.has_value() );
			CHECK( r.value() != fm );
			CHECK( warm_up_pin(r.value()) == c.k );
		}
		// a sometimes clause
		{
			const char* spec = "(always (o2[t] = 1 && o3[t-1] = 0)) && "
				"(sometimes (o2[t] = 0 && o1[t-1] = o1[t-1])).";
			tref fm = spec_as_written(spec);
			REQUIRE( fm != nullptr );
			tref body = statement_body(tau::get(fm)
				.find_top(is_child<node_t, tau::wff_sometimes>));
			CHECK( written_lookback(body) == 1 );
			CHECK( folded_kept_lookback(body) < 1 );
			auto r = pin_written_warm_ups<node_t>(fm);
			REQUIRE( r.has_value() );
			CHECK( warm_up_pin(r.value()) == 1 );
		}
		// under a negation, and two always statements, one absorbing a
		// literal of the other
		{
			auto r = pin_written_warm_ups<node_t>(spec_as_written(
				"!((always (o2[t] = 1 && o1[t-2] = o1[t-2])) && "
				"(sometimes o2[t-1] = 0))."));
			REQUIRE( r.has_value() );
			CHECK( warm_up_pin(r.value()) == 2 );
			auto a = pin_written_warm_ups<node_t>(spec_as_written(
				"(always o2[t] = 1) && "
				"(always (o2[t] = 1 || o1[t-2] = 0)) && "
				"(sometimes o2[t-1] = 0)."));
			REQUIRE( a.has_value() );
			CHECK( warm_up_pin(a.value()) == 2 );
		}
	}
}

TEST_SUITE("satisfiability argument guards and limits") {

	template <typename R>
	static bool rejected_with(const R& res, code c) {
		return !res.has_value() && report_has_code(res.report(), c);
	}

	TEST_CASE("a null formula is an invalid argument everywhere") {
		CHECK( rejected_with(is_run_satisfiable<node_t>(nullptr),
			code::invalid_argument) );
		CHECK( rejected_with(pin_written_warm_ups<node_t>(nullptr),
			code::invalid_argument) );
		CHECK( rejected_with(is_tau_formula_sat<node_t>(nullptr, 0, false),
			code::invalid_argument) );
		CHECK( rejected_with(transform_to_execution<node_t>(nullptr),
			code::invalid_argument) );
		CHECK( rejected_with(is_tau_impl<node_t>(nullptr, tau::_T()),
			code::invalid_argument) );
		CHECK( rejected_with(is_tau_impl<node_t>(tau::_T(), nullptr),
			code::invalid_argument) );
		CHECK( rejected_with(are_tau_equivalent<node_t>(nullptr, tau::_T()),
			code::invalid_argument) );
		CHECK( rejected_with(are_tau_equivalent<node_t>(tau::_T(), nullptr),
			code::invalid_argument) );
		CHECK( rejected_with(simp_tau_unsat_valid<node_t>(nullptr, 0, false),
			code::invalid_argument) );
	}

	TEST_CASE("implication between CTL* formulas is not decided") {
		tref ctl = spec_or_fail("A (always o5[t]:tau = 0).");
		REQUIRE( ctl != nullptr );
		CHECK( rejected_with(is_tau_impl<node_t>(ctl, tau::_T()),
			code::unsupported_operation) );
		CHECK( rejected_with(is_tau_impl<node_t>(tau::_T(), ctl),
			code::unsupported_operation) );
	}

	TEST_CASE("equivalence of full-LTL formulas is decided by the LTL pipeline"
		* doctest::skip(!ltlsynt_available()))
	{
		tref until = spec_or_fail("(o6[t]:tau = 1) until (o6[t]:tau = 0).");
		tref always = spec_or_fail("always o6[t]:tau = 1.");
		tref eventually = spec_or_fail("T until (o6[t]:tau = 0).");
		tref sometimes = spec_or_fail("sometimes (always o6[t]:tau = 0).");
		REQUIRE( until != nullptr );
		REQUIRE( always != nullptr );
		REQUIRE( eventually != nullptr );
		REQUIRE( sometimes != nullptr );
		auto differ = are_tau_equivalent<node_t>(until, always);
		REQUIRE( differ.has_value() );
		CHECK_FALSE( differ.value() );
		auto same = are_tau_equivalent<node_t>(eventually,
			spec_or_fail("sometimes o6[t]:tau = 0."));
		REQUIRE( same.has_value() );
		CHECK( same.value() );
		// and so is an implication: F G implies F
		auto implies = is_tau_impl<node_t>(sometimes, eventually);
		REQUIRE( implies.has_value() );
		CHECK( implies.value() );
		auto converse = is_tau_impl<node_t>(eventually, sometimes);
		REQUIRE( converse.has_value() );
		CHECK_FALSE( converse.value() );
	}

#ifdef TAU_PACK_HAS_BA_BV
	// The check is over traces: G F i1 = 1 has traces although no program
	// realizes it, so it is not equivalent to F here, whether or not the
	// caller has read the inputs as outputs already. The sets of programs
	// are compared by the Tau algebra (`{ always (sometimes i1[t] = 1) }:tau
	// = 0`), not here.
	TEST_CASE("full-LTL equivalence reads the inputs as outputs"
		* doctest::skip(!ltlsynt_available()))
	{
		tref recur = spec_or_fail("always (sometimes i7[t]:bv[1] = 1).");
		REQUIRE( recur != nullptr );
		auto as_written = are_tau_equivalent<node_t>(recur, tau::_F());
		REQUIRE( as_written.has_value() );
		CHECK_FALSE( as_written.value() );
		auto trace = are_tau_equivalent<node_t>(
			inputs_as_outputs<node_t>(recur), tau::_F());
		REQUIRE( trace.has_value() );
		CHECK_FALSE( trace.value() );
	}
#endif // TAU_PACK_HAS_BA_BV

	TEST_CASE("equivalence of CTL* formulas is not decided") {
		tref ctl = spec_or_fail("A (always o5[t]:tau = 0).");
		REQUIRE( ctl != nullptr );
		CHECK( rejected_with(are_tau_equivalent<node_t>(ctl, tau::_T()),
			code::unsupported_operation) );
	}

	// The chi search has no step cap either. Its first fixpoint test comes
	// after as many steps as the lookback, so a lookback of 501 takes it
	// past step 500, where the former cap (max-fixpoint-steps, 500 by
	// default) gave up. An identity kept as written, with the hooks off,
	// keeps the window of 501 steps while every iterate is T, so the search
	// is cheap. A sat query rarely reaches the chi search: the flags of its
	// sometimes part can most often be forced down at the first step.
	TEST_CASE("the chi search takes the steps it needs past step 500") {
		trefs io = spec_io_vars("always o1[t-501] = 0.");
		REQUIRE(io.size() == 1);
		tref term = tau::get(tau::bf, io.front());
		tref identity;
		{
			use_hooks_guard<node_t> keep_identity(false);
			identity = tau::build_bf_eq(term, term);
		}
		std::set<std::pair<std::string, int_t>> initials;
		auto res = find_fixpoint_chi<node_t>(identity, tau::_T(), io,
			initials, 501);
		REQUIRE(res.has_value());
		CHECK(res.value().second == 500);
		CHECK(tau::get(res.value().first).equals_T());
	}

#if defined(TAU_PACK_HAS_BA_QLT) && defined(TAU_PACK_HAS_BA_SBF)
	// The chi iterates of o1[t] <= B toward o1[t] != 0, for a tau block B
	// that reads a qlt constant and an sbf constant at every step under a
	// path quantifier: the step from the first iterate asks whether B != 0,
	// which no decision computes (the path E picks is not held to one value
	// of the sbf constant), so
	// the implication between the first two iterates is undecided. The
	// iterates are monotone: the search takes another step instead of
	// stopping, and the next iterate repeats the one before it, which
	// confirms the fixpoint.
	TEST_CASE("the chi search steps past an undecided implication") {
		tref chi_base = spec_always_body("always (o1[t]:tau <= "
			"{ E(G(i1[t]:qlt > <:c>:qlt"
			" && i3[t]:sbf & <:d>:sbf = 0)) }:tau).");
		tref st = spec_always_body("always (o1[t]:tau != 0).");
		trefs io_vars = io_vars_of(tau::build_wff_and(chi_base, st));
		std::set<std::pair<std::string, int_t>> initials;
		auto res = find_fixpoint_chi<node_t>(chi_base, st, io_vars,
			initials, 1);
		REQUIRE(res.has_value());
		CHECK(res.value().second <= 3);
	}

	// The same block one delay away from the flag: o2[t] = o1[t-1], and
	// the flag asks o2[t] != 0. chi_1 adds the states with o1[1] != 0, and
	// chi_2 the states where B != 0 alone lets the flag down, so both the
	// implication of chi_1 by chi_2 and the one before it ask whether
	// B != 0, and chi_2 is a new tree; the next step repeats chi_2. Two
	// undecided steps in a row do not end the search: it takes the third
	// step and keeps its fixpoint.
	TEST_CASE("the chi search steps past undecided implications in a row") {
		tref chi_base = spec_always_body("always (o2[t]:tau = "
			"o1[t-1]:tau && o1[t]:tau <= "
			"{ E(G(i1[t]:qlt > <:c>:qlt"
			" && i3[t]:sbf & <:d>:sbf = 0)) }:tau).");
		tref st = spec_always_body("always (o2[t]:tau != 0).");
		REQUIRE(chi_base != nullptr);
		REQUIRE(st != nullptr);
		trefs io_vars = io_vars_of(tau::build_wff_and(chi_base, st));
		std::set<std::pair<std::string, int_t>> initials;
		auto res = find_fixpoint_chi<node_t>(chi_base, st, io_vars,
			initials, 1);
		REQUIRE(res.has_value());
		CHECK(res.value().second <= 4);
	}
#endif // TAU_PACK_HAS_BA_QLT && TAU_PACK_HAS_BA_SBF

	// The chi search sets itself no bound: only the user's limits end a
	// chain that has not reached its fixpoint. No chain that never converges
	// can be written here (the note at the top of satisfiability.tmpl.h
	// argues the chains of the decided algebras become constant), so the
	// case takes a chain whose first fixpoint test comes after a million
	// steps, the identity of the case past step 500 with a lookback of a
	// million, and a command whose time limit has passed: the search polls
	// the limits at every step and ends with the time limit.
	TEST_CASE("the chi search ends at the time limit") {
		trefs io = spec_io_vars("always o1[t-1000000] = 0.");
		REQUIRE(io.size() == 1);
		tref term = tau::get(tau::bf, io.front());
		tref identity;
		{
			use_hooks_guard<node_t> keep_identity(false);
			identity = tau::build_bf_eq(term, term);
		}
		std::set<std::pair<std::string, int_t>> initials;
		const size_t saved = time_limit_param;
		time_limit_param = 1;
		limit_kind reached = limit_kind::none;
		{
			limits_scope command;
			limits().deadline = limits_state::clock::now();
			try {
				(void) find_fixpoint_chi<node_t>(identity,
					tau::_T(), io, initials, 1000000);
			} catch (const limit_reached& e) { reached = e.kind; }
		}
		time_limit_param = saved;
		CHECK( reached == limit_kind::time );
	}

	// The delay chain needs more than two unrolling steps (see
	// find_fixpoint_chi above); the search has no step cap and reaches
	// the fixpoint.
	TEST_CASE("find_fixpoint_chi takes the steps its fixpoint needs") {
		tref chi_base = spec_always_body("always (o2[t] = o1[t-1] && "
			"o3[t] = o2[t-1] && o4[t] = o3[t-1]).");
		tref st = spec_always_body("always o4[t] = 1.");
		REQUIRE( chi_base != nullptr );
		REQUIRE( st != nullptr );
		trefs io_vars = io_vars_of(tau::build_wff_and(chi_base, st));
		std::set<std::pair<std::string, int_t>> initials;
		auto weakened = find_fixpoint_chi<node_t>(chi_base, st, io_vars,
			initials, 1);
		REQUIRE( weakened.has_value() );
		CHECK( weakened.value().second > 2 );
		CHECK( !tau::get(weakened.value().first).equals_F() );
		// without a target the continuation strengthens instead, and the
		// chain reaches its fixpoint too
		auto plain = find_fixpoint_chi<node_t>(chi_base, tau::_T(), io_vars,
			initials, 1);
		REQUIRE( plain.has_value() );
		CHECK( !tau::get(plain.value().first).equals_F() );
	}

	// With a lookback of two the search takes a second step, where it
	// finds the time budget spent: an error, as in find_fixpoint_chi.
	TEST_CASE("find_fixpoint_phi stops with an error once a time budget ran out") {
		tref fm = spec_always_body("always o1[t] = o1[t-2].");
		trefs io_vars = io_vars_of(fm);
		std::set<std::pair<std::string, int_t>> initials;
		time_budget_handled scope;
		note_time_budget_exhausted("test budget");
		auto res = find_fixpoint_phi<node_t>(fm, tau::_T(), io_vars,
			initials, 2);
		CHECK( rejected_with(res, code::solver_error) );
	}

	// Both endpoints matter, but there are no variables to quantify
	// in the gap. A deadline already reached must still be observed.
	TEST_CASE("the run decided by steps skips gaps and checks its time limit") {
		const tref at_first = tau::build_bf_eq_0(
			build_out_var_at_n<node_t>("o1", 0, tau_type_id<node_t>()));
		const tref at_last = tau::build_bf_eq_0(build_out_var_at_n<node_t>(
			"o1", 2147483647, tau_type_id<node_t>()));
		const trefs steps{ at_first, at_last };
		auto yes = is_run_satisfiable_by_steps<node_t>(steps);
		REQUIRE(yes.has_value());
		CHECK(yes.value());
		const tref at_first_input = build_in_var_at_n<node_t>("i1", 0,
			tau_type_id<node_t>());
		const tref at_last_output = build_out_var_at_n<node_t>("o1",
			2147483647, tau_type_id<node_t>());
		// The earlier input occurs only in the final constraint.
		// Quantifying it existentially would give the wrong answer.
		auto no = is_run_satisfiable_by_steps<node_t>({
			at_last, tau::build_bf_eq(at_first_input, at_last_output) });
		REQUIRE(no.has_value());
		CHECK_FALSE(no.value());
		const size_t saved = time_limit_param;
		time_limit_param = 1;
		limit_kind reached = limit_kind::none;
		{
			limits_scope command;
			limits().deadline = limits_state::clock::now();
			try { (void) is_run_satisfiable_by_steps<node_t>(steps); }
			catch (const limit_reached& e) { reached = e.kind; }
		}
		time_limit_param = saved;
		CHECK( reached == limit_kind::time );
	}

	// The control: outside a command nothing is polled, and steps that lie
	// close together keep their verdicts.
	TEST_CASE("the run decided by steps keeps its verdict") {
		const trefs sat{ parse_wff_or_fail("o1[0] = 0"),
			parse_wff_or_fail("o1[3] = o1[0]") };
		REQUIRE( sat[0] != nullptr );
		REQUIRE( sat[1] != nullptr );
		auto yes = is_run_satisfiable_by_steps<node_t>(sat);
		REQUIRE( yes.has_value() );
		CHECK( yes.value() );
		const trefs unsat{ parse_wff_or_fail("o1[0] = 0"),
			parse_wff_or_fail("o1[3] = o1[0]"),
			parse_wff_or_fail("o1[3] != 0") };
		REQUIRE( unsat[2] != nullptr );
		auto no = is_run_satisfiable_by_steps<node_t>(unsat);
		REQUIRE( no.has_value() );
		CHECK( !no.value() );
	}

	// The initial run of a sometimes clause that looks 2147483647 steps
	// back instantiates the always part at as many time points; an always
	// part without streams (T) builds no node there. The loop polls the
	// limits of the command, so a command whose time limit has passed ends
	// with that limit. (Before, this case did not return.)
	TEST_CASE("the initial run ends at the time limit") {
		const size_t saved = time_limit_param;
		time_limit_param = 1;
		limit_kind reached = limit_kind::none;
		{
			limits_scope command;
			limits().deadline = limits_state::clock::now();
			try {
				(void) make_initial_run<node_t>(tau::_T(),
					2147483647);
			} catch (const limit_reached& e) { reached = e.kind; }
		}
		time_limit_param = saved;
		CHECK( reached == limit_kind::time );
	}

	// The control: in a command whose limit is not reached, a short
	// initial run of an always part without streams is still T.
	TEST_CASE("the initial run keeps its value within the time limit") {
		const size_t saved = time_limit_param;
		time_limit_param = 60;
		limit_kind reached = limit_kind::none;
		tref run = nullptr;
		{
			limits_scope command;
			try {
				auto res = make_initial_run<node_t>(tau::_T(), 3);
				if (res.has_value()) run = res.value();
			} catch (const limit_reached& e) { reached = e.kind; }
		}
		time_limit_param = saved;
		CHECK( reached == limit_kind::none );
		REQUIRE( run != nullptr );
		CHECK( tau::get(run).equals_T() );
	}

	// Every phi iterate of an always part that reads 501 steps back is the
	// same formula over two stream positions: the search sees that tree
	// again at its first step and ends where the fixpoint test is first
	// made, with the step count of the unrolling.
	TEST_CASE("find_fixpoint_phi: a long lookback keeps an iterate of the state") {
		tref fm = spec_always_body("always o1[t] = o1[t-501].");
		trefs io_vars = io_vars_of(fm);
		std::set<std::pair<std::string, int_t>> initials;
		auto res = find_fixpoint_phi<node_t>(fm, tau::_T(), io_vars,
			initials, 501);
		REQUIRE( res.has_value() );
		CHECK( res.value().second == 500 );
		std::set<int_t> time_points;
		for (tref v : io_vars_of(res.value().first))
			time_points.insert(get_io_time_point<node_t>(v));
		CHECK( time_points == std::set<int_t>{ 0, 501 } );
	}

	// o3 stays 0, so o2 must be 0 one step earlier and o1 two steps
	// earlier: the iterates strengthen twice before the fixpoint.
	TEST_CASE("find_fixpoint_phi: the iterates strengthen until the fixpoint") {
		tref fm = spec_always_body("always (o2[t] = o1[t-1] && "
			"o3[t] = o2[t-1] && o3[t] = 0).");
		trefs io_vars = io_vars_of(fm);
		std::set<std::pair<std::string, int_t>> initials;
		auto res = find_fixpoint_phi<node_t>(fm, tau::_T(), io_vars,
			initials, 1);
		REQUIRE( res.has_value() );
		CHECK( res.value().second == 2 );
		tref zero = spec_always_body("always (o1[1] = 0 && o2[1] = 0).");
		auto implied = is_nso_impl<node_t>(res.value().first, zero);
		REQUIRE( implied.has_value() );
		CHECK( implied.value() );
	}

	TEST_CASE("print_fixpoint_info writes to stderr in debug output mode") {
		std::stringstream captured;
		auto* old = std::cerr.rdbuf(captured.rdbuf());
		const bool saved = use_debug_output_in_sat;
		use_debug_output_in_sat = true;
		print_fixpoint_info("fixpoint message", "fixpoint result", true);
		print_fixpoint_info("not printed", "not printed", false);
		{
			// a check that a decision asks itself prints no trace
			fixpoint_trace_scope quiet(false);
			print_fixpoint_info("not printed", "not printed", true);
		}
		use_debug_output_in_sat = saved;
		std::cerr.rdbuf(old);
		CHECK( captured.str() == "fixpoint message\nfixpoint result\n" );
	}

	TEST_CASE("fixpoint_trace_hold prints its lines with the flag renames") {
		std::stringstream captured;
		auto* old = std::cerr.rdbuf(captured.rdbuf());
		const bool saved = use_debug_output_in_sat;
		use_debug_output_in_sat = true;
		{
			fixpoint_trace_hold held;
			print_fixpoint_info("m", "_f0[t] = 0 && _f10[t] = o1[t]",
				true);
			// nothing prints before the release
			CHECK( captured.str().empty() );
			held.release({ { "_f0", "_f1" } });
			print_fixpoint_info("n", "_f0[t] = 0", true);
		}
		use_debug_output_in_sat = saved;
		std::cerr.rdbuf(old);
		// a whole name is renamed (_f10 stays); a line still held when
		// the hold ends prints as built
		CHECK( captured.str() == "m\n_f1[t] = 0 && _f10[t] = o1[t]\n"
			"n\n_f0[t] = 0\n" );
	}
}

TEST_SUITE("solver entry points") {

	static std::map<std::string, std::string> as_strings(
		const solution<node_t>& s)
	{
		std::map<std::string, std::string> m;
		for (const auto& [k, v] : s)
			m.emplace(tau::get(k).to_str(), tau::get(v).to_str());
		return m;
	}

	// A raw (hook-free) variable-free equality, as hooks would have
	// folded it to T or F on construction.
	static tref raw_eq_0(tref lhs) {
		use_hooks_guard<node_t> hooks_off(false);
		return tau::build_bf_eq_0(lhs);
	}

	static tref raw_neq_0(tref lhs) {
		use_hooks_guard<node_t> hooks_off(false);
		return tau::build_bf_neq_0(lhs);
	}

	TEST_CASE("lgrs reports why it failed") {
		auto null_eq = lgrs<node_t>(nullptr);
		CHECK( !null_eq.has_value() );
		CHECK( report_has_code(null_eq.report(), code::invalid_argument) );
		auto t = lgrs<node_t>(tau::_T());
		REQUIRE( t.has_value() );
		CHECK( t.value().empty() );
		// x | a = 0 needs a = 0, so it has no solution
		tref eq = spec_or_fail("x | { a }:sbf = 0.");
		REQUIRE( eq != nullptr );
		eq = apply_all_xor_def<node_t>(norm_all_equations<node_t>(eq));
		auto none = lgrs<node_t>(eq);
		CHECK( !none.has_value() );
		CHECK( report_has_code(none.report(), code::unsat) );
	}

	TEST_CASE("solve answers T, F and null directly") {
		solver_options gen{ .mode = solver_mode::general };
		auto null_fm = solve<node_t>(static_cast<tref>(nullptr), gen);
		CHECK( !null_fm.has_value() );
		CHECK( report_has_code(null_fm.report(), code::invalid_argument) );
		auto t = solve<node_t>(tau::_T(), gen);
		REQUIRE( t.has_value() );
		CHECK( t.value().empty() );
		auto f = solve<node_t>(tau::_F(), gen);
		CHECK( !f.has_value() );
		CHECK( report_has_code(f.report(), code::unsat) );
	}

	// x = 0 || y' = 0: the first path leaves y at its extreme, the
	// second pins y to 1; only one of them is extreme in each mode.
	TEST_CASE("solve keeps the extreme solution over all paths") {
		tref fm = spec_or_fail("x = 0 || y' = 0.");
		REQUIRE( fm != nullptr );
		auto mn = solve<node_t>(fm, { .mode = solver_mode::minimum });
		REQUIRE( mn.has_value() );
		CHECK( as_strings(mn.value())
			== std::map<std::string, std::string>{ { "x", "0" } } );
		auto mx = solve<node_t>(fm, { .mode = solver_mode::maximum });
		REQUIRE( mx.has_value() );
		CHECK( as_strings(mx.value())
			== std::map<std::string, std::string>{ { "y", "1" } } );
	}

	TEST_CASE("solve reads through a sometimes") {
		tref fm = spec_or_fail("sometimes x = 0 && y = 0.");
		REQUIRE( fm != nullptr );
		auto s = solve<node_t>(fm, { .mode = solver_mode::general });
		REQUIRE( s.has_value() );
		CHECK( as_strings(s.value()) == std::map<std::string, std::string>{
			{ "x", "0" }, { "y", "0" } } );
	}

	TEST_CASE("solve does not solve an unresolved reference") {
		tref fm = spec_or_fail("p(x) && x = 0.");
		REQUIRE( fm != nullptr );
		auto s = solve<node_t>(fm, { .mode = solver_mode::general });
		CHECK( !s.has_value() );
		CHECK( report_has_code(s.report(), code::unsupported_operation) );
	}

	TEST_CASE("a variable-free true equality has the empty solution") {
		const size_t sbf = sbf_type_id<node_t>();
		tref zero_eq = raw_eq_0(tau::_0(sbf));
		auto s = find_solution<node_t>(zero_eq);
		REQUIRE( s.has_value() );
		REQUIRE( s.value().has_value() );
		CHECK( s.value().value().empty() );
		equation_system<node_t> sys{ zero_eq, {} };
		CHECK( find_maximal_solution<node_t>(sys).value().has_value() );
		CHECK( find_minimal_solution<node_t>(sys).value().has_value() );
		equation_system<node_t> neq_sys{ std::nullopt,
			{ raw_neq_0(tau::_1(sbf)) } };
		CHECK( find_maximal_solution<node_t>(neq_sys).value().has_value() );
		CHECK( find_minimal_solution<node_t>(neq_sys).value().has_value() );
	}

	TEST_CASE("a variable-free false equality has no solution") {
		const size_t sbf = sbf_type_id<node_t>();
		tref one_eq = raw_eq_0(tau::_1(sbf));
		tref zero_neq = raw_neq_0(tau::_0(sbf));
		CHECK( !find_solution<node_t>(one_eq).value().has_value() );
		CHECK( !find_maximal_solution<node_t>(
			equation_system<node_t>{ one_eq, {} }).value().has_value() );
		CHECK( !find_minimal_solution<node_t>(
			equation_system<node_t>{ one_eq, {} }).value().has_value() );
		CHECK( !find_maximal_solution<node_t>(
			equation_system<node_t>{ std::nullopt, { zero_neq } }).value().has_value() );
		CHECK( !find_minimal_solution<node_t>(
			equation_system<node_t>{ std::nullopt, { zero_neq } }).value().has_value() );
	}
}

TEST_SUITE("solve over a set of atoms") {

	// Each atom is solved as written: `x = {a}` asks x to be {a}, not 0.
	TEST_CASE("equations with a constant side are solved as written") {
		tref ex = spec_or_fail("x:sbf = {a}:sbf.");
		tref ey = spec_or_fail("y:sbf = {b}:sbf.");
		REQUIRE( ex != nullptr );
		REQUIRE( ey != nullptr );
		REQUIRE( tau::get(ex).child_is(tau::bf_eq) );
		REQUIRE( tau::get(ey).child_is(tau::bf_eq) );
		equations<node_t> eqs{ ex, ey };
		solver_options options{ .mode = solver_mode::general,
			.type_id = sbf_type_id<node_t>() };
		auto s = solve<node_t>(eqs, options);
		REQUIRE( s.has_value() );
		REQUIRE( s.value().has_value() );
		for (tref eq : { ex, ey }) {
			auto holds = normalizer<node_t>(
				rewriter::replace<node_t>(eq, s.value().value()));
			REQUIRE( holds.has_value() );
			CHECK( tau::get(holds.value()).equals_T() );
		}
	}

#ifdef TAU_PACK_HAS_BA_QLT
	// The variables of a non-ABA ordered type are points, so the owning
	// BA's point solver answers, and its model satisfies every atom.
	TEST_CASE("an ordered type is solved by its point solver") {
		tref lt = spec_or_fail("x:qlt < {1}:qlt.");
		REQUIRE( lt != nullptr );
		REQUIRE( tau::get(lt).child_is(tau::bf_lt) );
		equations<node_t> eqs;
		eqs.insert(lt);
		solver_options options{ .mode = solver_mode::general,
			.type_id = find_ba_type<node_t>(lt) };
		auto s = solve<node_t>(eqs, options);
		REQUIRE( s.has_value() );
		CHECK( s.value().has_value() );
	}
#endif // TAU_PACK_HAS_BA_QLT

#ifdef TAU_PACK_HAS_BA_BV
	// A bitvector comparison is the order of the numbers, which the theory
	// solver of the type decides: x < 3 has the solutions 0, 1 and 2. It
	// was answered with no solution, checked against the empty solution
	// of the other atoms.
	TEST_CASE("an ordering atom of a type with arithmetic is solved by its theory") {
		tref lt = spec_or_fail("x:bv[4] < {3}:bv[4].");
		REQUIRE( lt != nullptr );
		REQUIRE( tau::get(lt).child_is(tau::bf_lt) );
		equations<node_t> eqs;
		eqs.insert(lt);
		solver_options options{ .mode = solver_mode::general,
			.type_id = find_ba_type<node_t>(lt) };
		auto s = solve<node_t>(eqs, options);
		REQUIRE( s.has_value() );
		REQUIRE( s.value().has_value() );
		auto holds = bf_reduce_canonical<node_t>()(
			rewriter::replace<node_t>(lt, s.value().value()));
		REQUIRE( holds.has_value() );
		CHECK( tau::get(holds.value()).equals_T() );
	}

	// The least x with 3 < x < 9 and x != 4 is 5: the extreme solver of
	// the type answers the whole system. Solved without the order
	// comparisons, the rest gave 0 and one try more, which missed them.
	TEST_CASE("ordering atoms of a type with arithmetic in minimum mode") {
		tref gt = spec_or_fail("x:bv[4] > {3}:bv[4].");
		tref lt = spec_or_fail("x:bv[4] < {9}:bv[4].");
		tref ne = spec_or_fail("x:bv[4] != {4}:bv[4].");
		REQUIRE( gt != nullptr );
		REQUIRE( lt != nullptr );
		REQUIRE( ne != nullptr );
		equations<node_t> eqs;
		for (tref atom : { gt, lt, ne }) eqs.insert(atom);
		solver_options options{ .mode = solver_mode::minimum,
			.type_id = find_ba_type<node_t>(lt) };
		auto s = solve<node_t>(eqs, options);
		REQUIRE( s.has_value() );
		REQUIRE( s.value().has_value() );
		tref is5 = spec_or_fail("x:bv[4] = {5}:bv[4].");
		REQUIRE( is5 != nullptr );
		auto holds = bf_reduce_canonical<node_t>()(
			rewriter::replace<node_t>(is5, s.value().value()));
		REQUIRE( holds.has_value() );
		CHECK( tau::get(holds.value()).equals_T() );
	}

	// x < 3 and 5 < x: no number lies between, a decided no solution.
	TEST_CASE("ordering atoms of a type with arithmetic without a solution") {
		tref lt = spec_or_fail("x:bv[4] < {3}:bv[4].");
		tref gt = spec_or_fail("x:bv[4] > {5}:bv[4].");
		REQUIRE( lt != nullptr );
		REQUIRE( gt != nullptr );
		equations<node_t> eqs;
		eqs.insert(lt);
		eqs.insert(gt);
		solver_options options{ .mode = solver_mode::general,
			.type_id = find_ba_type<node_t>(lt) };
		auto s = solve<node_t>(eqs, options);
		REQUIRE( s.has_value() );
		CHECK( !s.value().has_value() );
	}
#endif // TAU_PACK_HAS_BA_BV
}

TEST_SUITE("solve_system on an equality without a zero") {

	// x | a = 0 needs a = 0, so it has no zero
	static tref no_zero_eq() {
		tref eq = spec_or_fail("x | { a }:sbf = 0.");
		REQUIRE( eq != nullptr );
		return apply_all_xor_def<node_t>(norm_all_equations<node_t>(eq));
	}

	static solver_options sbf_general() {
		return { .mode = solver_mode::general,
			.type_id = sbf_type_id<node_t>() };
	}

	// After the extreme solutions fail, the general solve has only the
	// equality left to solve.
	TEST_CASE("the equality alone") {
		equation_system<node_t> system{ no_zero_eq(), {} };
		auto s = solve_system<node_t>(system, sbf_general());
		REQUIRE( s.has_value() );
		CHECK( !s.value().has_value() );
	}

	// The general solve finds the equality has no LGRS.
	TEST_CASE("the equality and an inequality") {
		tref neq = spec_or_fail("y : sbf != 0.");
		REQUIRE( neq != nullptr );
		equation_system<node_t> system{ no_zero_eq(), { neq } };
		auto s = solve_system<node_t>(system, sbf_general());
		REQUIRE( s.has_value() );
		CHECK( !s.value().has_value() );
	}
}

#if defined(TAU_PACK_HAS_BA_SBF) && defined(TAU_PACK_HAS_BA_BV) \
	&& !defined(__EMSCRIPTEN__)
// The solvers a decision creates are counted in a fresh process: the cases
// before this one in a process may have created some. Each worker decides
// one specification and prints how many cvc5 solvers the decision created
// (cvc5_solvers_created); the case below runs this binary on each worker
// alone and compares them.
namespace {
void carrier_solver_worker(const char* spec) {
	const size_t before = cvc5_solvers_created;
	auto r = is_tau_formula_sat<node_t>(spec_or_fail(spec));
	REQUIRE( r.has_value() );
	CHECK( r.value() );
	std::cout << "solvers=" << cvc5_solvers_created - before << std::endl;
}
std::optional<size_t> carrier_solvers_of(const std::string& worker) {
	auto run = tau_test_run({ tau_test_exe_path(), "-tc=" + worker }, "",
		120);
	if (run.exit_code != 0) return std::nullopt;
	const std::string key = "solvers=";
	const auto at = run.out.find(key);
	if (at == std::string::npos) return std::nullopt;
	return std::stoull(run.out.substr(at + key.size()));
}
}

TEST_SUITE("the carrier of a decision") {
	TEST_CASE("carrier solver worker sbf") {
		carrier_solver_worker("(always o1[t]:sbf = o1[t-1]:sbf) && "
			"(sometimes o1[t]:sbf = 1).");
	}
	// bv[32] is wider than the bits decide (bv-bitblast-max-width), so
	// this decision creates a cvc5 solver
	TEST_CASE("carrier solver worker bv") {
		carrier_solver_worker("(always o1[t]:bv[32] = o1[t-1]:bv[32]) && "
			"(sometimes o1[t]:bv[32] = {1}:bv[32]).");
	}
	// The hidden streams of a decision over sbf are sbf
	// (formula_bool_carrier_type), so the decision builds no bitvector
	// term and creates no cvc5 solver.
	TEST_CASE("deciding a sometimes over sbf brings up no bitvector solver"
		* doctest::skip(tau_test_exe_path().empty())) {
		auto sbf = carrier_solvers_of("carrier solver worker sbf");
		auto bv = carrier_solvers_of("carrier solver worker bv");
		REQUIRE( sbf.has_value() );
		REQUIRE( bv.has_value() );
		CHECK( *sbf == 0 );
		CHECK( *bv > 0 );
	}
}
#endif
