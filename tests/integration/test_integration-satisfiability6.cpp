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

// A spec as written: no construction hook has folded any of its literals.
static tref spec_as_written(const char* spec) {
	use_hooks_guard<node_t> hooks_off(false);
	return spec_or_fail(spec);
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

	// A sometimes may hold at a step the time constraint of the always part leaves
	// out.
	TEST_CASE("is_tau_formula_sat: a sometimes may hold before the always part asks") {
		auto sat = [](const char* spec) {
			auto r = is_tau_formula_sat<node_t>(spec_or_fail(spec));
			REQUIRE( r.has_value() );
			return r.value();
		};
		CHECK( sat("(always ([t > 0] -> (o2[t] = 0 && o1[t-1] = 1))) && "
			"(sometimes o2[t] = 1).") );
		// the unbounded continuation of this always part reads only one
		// step back, the always part as written two
		CHECK( sat("(always ([t > 1] -> ((i2[t] = o1[t-2] || o1[t-1] = 0) && "
			"o1[t-1] = o1[t]))) && (sometimes i1[t] != o1[t]).") );
		CHECK( !sat("(always ([t > 0] -> (o2[t] = 0 && o1[t-1] = 1))) && "
			"(sometimes ([t > 0] && o2[t] = 1 && o1[t-1] = 1)).") );
		CHECK( !sat("(always o2[t] = 0) && (sometimes o2[t] = 1).") );
	}

	// A statement starts later by a time constraint, which no normal form
	// drops: o2[0] is free in the first formula. A comparison that folds
	// away asks nothing, so the statement around it is asked at every step.
	TEST_CASE("a time constraint gives a statement its start") {
		auto sat = [](const char* spec) {
			auto r = is_tau_formula_sat<node_t>(spec_or_fail(spec));
			REQUIRE( r.has_value() );
			return r.value();
		};
		CHECK( sat("(always ([t < 2] || o2[t] = 1)) && "
			"(sometimes o2[t-1] = 0).") );
		CHECK( !sat("(always (o2[t] = 1 && o1[t-2] = o1[t-2])) && "
			"(sometimes o2[t-1] = 0).") );
		CHECK( !sat("(always (o2[t] = 1 && (o1[t-2] = 0 || o1[t-2] != 0))) && "
			"(sometimes o2[t-1] = 0).") );
		CHECK( !sat("(always o2[t] = 1) && "
			"(always (o2[t] = 1 || o1[t-2] = 0)) && "
			"(sometimes o2[t-1] = 0).") );
	}

	TEST_CASE("is_tau_impl / are_tau_equivalent: a start and a read that folds") {
		tref plain = spec_as_written("always o2[t] = 1.");
		tref late = spec_as_written("always ([t < 2] || o2[t] = 1).");
		tref folds = spec_as_written("always (o2[t] = 1 && o1[t-2] = o1[t-2]).");
		auto impl = [](tref a, tref b) {
			auto r = is_tau_impl<node_t>(a, b);
			REQUIRE( r.has_value() );
			return r.value();
		};
		auto same = [](tref a, tref b) {
			auto r = are_tau_equivalent<node_t>(a, b);
			REQUIRE( r.has_value() );
			return r.value();
		};
		CHECK( impl(plain, late) );
		CHECK( !impl(late, plain) );
		CHECK( !same(plain, late) );
		CHECK( same(late, late) );
		CHECK( impl(plain, folds) );
		CHECK( same(plain, folds) );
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

	// Asked at every step and for every value of x, each formula read as it
	// stands beside the other: no `always` is put around it.
	TEST_CASE("are_equal_at_every_step: open formulas over the traces") {
		// its streams known as inputs and outputs, which a wff parse
		// leaves open
		auto parsed = [](const char* text) {
			tref fm = parse_wff_or_fail(text);
			REQUIRE( fm != nullptr );
			io_context<node_t> ctx;
			return resolve_io_vars<node_t>(ctx, fm);
		};
		auto same = [](tref f, tref g) {
			auto r = are_equal_at_every_step<node_t>(f, g);
			REQUIRE( r.has_value() );
			return r.value();
		};
		auto equal = [&](const char* a, const char* b) {
			return same(parsed(a), parsed(b)); };
		CHECK( equal("o1[t] = x", "x = o1[t]") );
		CHECK( !equal("o1[t] = x", "o1[t] = y") );
		CHECK( !equal("o1[t] = x", "always o1[t] = x") );
		CHECK( !equal("o1[t] = x", "(o2[t] = 0) U (o1[t] = x)") );
		CHECK( equal("(o2[t] = 0) U (o1[t] = x)",
			"(o2[t] = 0) U ((o2[t] = 0) U (o1[t] = x))") );
		CHECK( equal("[t < 1] && o1[t] = x",
			"[t < 1] && [t < 2] && o1[0] = x") );
		CHECK( !equal("[t < 1]", "[t < 2]") );
		// an input is one of the streams of a trace
		CHECK( !equal("i1[t] = x", "sometimes i1[t] = x") );

		// Reads ahead, built here: a parse delays each formula alone.
		tref p = parsed("o1[t] = x");
		tref now = tau::get(p).find_top(is_child<node_t, tau::io_var>);
		tref t = tau::get(io_var_node<node_t>(now))[1][0].get();
		tref next = rewriter::replace<node_t>(p, now,
			io_var_read_at<node_t>(now, tau::get(tau::fwd_shift, t,
				tau::get_num(size_t{ 1 }))));
		CHECK( !same(p, next) );
		CHECK( same(tau::build_wff_sometimes(p),
			tau::build_wff_sometimes(tau::build_wff_or(p, next))) );
		CHECK( same(tau::build_wff_always(p),
			tau::build_wff_always(tau::build_wff_and(p, next))) );
		CHECK( !same(tau::build_wff_always(p),
			tau::build_wff_always(next)) );

		// Every read ahead: the delayed statement keeps its start.
		tref first = parsed("[t < 1]");
		CHECK( same(tau::build_wff_and(first, next),
			tau::build_wff_and(first, parsed("o1[1] = x"))) );
		CHECK( !same(tau::build_wff_and(first, next),
			tau::build_wff_and(first, parsed("o1[2] = x"))) );

		// Reads back: o1[t-1] = x has a truth value of its own at step 0.
		// Two formulas that are equal for one choice of it are left
		// undecided.
		tref before = delay_part<node_t>(p, 1);
		CHECK( !same(p, before) );
		CHECK( !same(tau::_T(), tau::build_wff_always(before)) );
		CHECK( same(tau::build_wff_and(before, before), before) );
		tref at_first = tau::build_wff_or(parsed("[t >= 1]"),
			parsed("o2[t] = 0"));
		auto undecided = [](tref f, tref g) {
			return !are_equal_at_every_step<node_t>(f, g).has_value(); };
		CHECK( undecided(before, tau::build_wff_and(before, at_first)) );
		tref covered = tau::build_wff_or(first, before);
		CHECK( !same(covered, tau::build_wff_and(covered, at_first)) );
		tref later = tau::build_wff_and(parsed("[t >= 1]"), before);
		CHECK( undecided(tau::build_wff_since(tau::_T(), before),
			tau::build_wff_since(tau::_T(), later)) );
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
			"(always o1[t-1] = 0) && (sometimes (o1[t] = 1 && o1[t-1] = 0)).");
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

	TEST_CASE("is_run_satisfiable_by_steps: T and F short-circuits") {
		CHECK(  is_run_satisfiable_by_steps<node_t>({ tau::_T() }).value() );
		CHECK( !is_run_satisfiable_by_steps<node_t>({ tau::_F() }).value() );
	}

	TEST_CASE("is_run_satisfiable_by_steps: satisfiable fully instantiated run") {
		// The always-part of "smaller_lookback_one_st"
		// (test_integration-satisfiability1.cpp:17) instantiated at 0 and 1:
		// an output stream constantly equal to 1 exists.
		tref run = parse_wff_or_fail("o1[0] = 1 && o1[1] = o1[0]");
		REQUIRE( run != nullptr );
		CHECK( is_run_satisfiable_by_steps<node_t>({ run }).value() );
	}

	TEST_CASE("is_run_satisfiable_by_steps: unsatisfiable fully instantiated run") {
		// o1[1] = o1[0] = 0 contradicts o1[1] != 0. Output streams are
		// existentially quantified, so no assignment exists.
		tref run = parse_wff_or_fail("o1[0] = 0 && o1[1] = o1[0] && o1[1] != 0");
		REQUIRE( run != nullptr );
		CHECK( !is_run_satisfiable_by_steps<node_t>({ run }).value() );
	}

	TEST_CASE("is_run_satisfiable_by_steps: input streams are universally quantified") {
		// `i1[0] = 0` does not hold for every value of the input stream, so
		// the universally quantified run is unsatisfiable. The input/output
		// distinction only exists for spec-parsed io_vars (see
		// spec_io_vars), so the run has to be built from one.
		tref in_run = tau::trim2(spec_or_fail("always i1[0] = 0."));
		REQUIRE( in_run != nullptr );
		REQUIRE( io_var_named(io_vars_of(in_run), "i1") != nullptr );
		REQUIRE( tau::get(io_var_named(io_vars_of(in_run), "i1"))
			.is_input_variable() );
		CHECK( !is_run_satisfiable_by_steps<node_t>({ in_run }).value() );
		// ...while the same formula over an output stream is satisfiable.
		tref out_run = tau::trim2(spec_or_fail("always o1[0] = 0."));
		REQUIRE( out_run != nullptr );
		CHECK( is_run_satisfiable_by_steps<node_t>({ out_run }).value() );
	}

	TEST_CASE("get_max_shift / get_max_initial") {
		trefs vs = {
			tau::trim(build_out_var_at_n<node_t>("o1", 0, 0)),
			tau::trim(build_out_var_at_n<node_t>("o1", 2, 0)),
			tau::trim(build_in_var_at_t<node_t>(
				build_var_name<node_t>("i1"), 0, "t")),
			tau::trim(build_out_var_at_t_minus<node_t>("o2", 3, 0, "t")),
			tau::trim(build_out_var_at_t_minus<node_t>("_f0", 5, 0, "t")),
		};
		// only the constant-time variables count, largest wins
		CHECK( get_max_initial<node_t>(vs) == 2 );
		// largest relative shift, temporaries included
		CHECK( get_max_shift<node_t>(vs) == 5 );
		// ...and excluded (the `_`-prefixed flag stream is skipped)
		CHECK( get_max_shift<node_t>(vs, true) == 3 );

		// degenerate inputs
		trefs empty;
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

	// The always part forces o1[3] = 0, and the sometimes can only read
	// o1[3] and later steps, so it cannot hold after start_time 3.
	TEST_CASE("is_tau_formula_sat: a sometimes after a start_time reads the always part there") {
		auto sat = [](const char* spec, int_t start_time) {
			auto r = is_tau_formula_sat<node_t>(spec_or_fail(spec),
								start_time);
			REQUIRE( r.has_value() );
			return r.value();
		};
		CHECK( !sat("(always o1[t] = 0) && "
			"(sometimes ([t > 0] && o1[t-1] = 1)).", 0) );
		CHECK( !sat("(always o1[t] = 0) && "
			"(sometimes ([t > 3] && o1[t-1] = 1)).", 3) );
		// control: the sometimes reads another stream, which is free
		CHECK( sat("(always o1[t] = 0) && (sometimes o2[t-1] = 1).", 3) );
	}

	TEST_CASE("transform_to_execution: unsatisfiable always-part yields F") {
		// o1[t] = 0 with o1[t-1] = o1[t] forces o1[t-1] = 0, contradicting
		// o1[t-1] != 0.
		auto res = transform_to_execution<node_t>(spec_or_fail(
			"always (o1[t] = 0 && o1[t-1] = o1[t] && o1[t-1] != 0)."));
		REQUIRE( res.has_value() );
		CHECK( res.value() == tau::_F() );
	}

	TEST_CASE("transform_to_execution: satisfiable always-part is not F") {
		// Always-part of "smaller_lookback_one_st"
		// (test_integration-satisfiability-bool.cpp): o1 constantly 1.
		auto res = transform_to_execution<node_t>(spec_or_fail(
			"always (o1[t] = o1[t-1] && o1[t-1] = 1)."));
		REQUIRE( res.has_value() );
		CHECK( !tau::get(res.value()).equals_F() );
	}

	// The direct fixpoint route writes no time point, and answers.
	TEST_CASE("is_tau_formula_sat: asked from the last time point") {
		for (const char* on : { "true", "false" }) {
			option_text_guard route("ltl-fixpoint-route", on);
			for (int_t from : { 0, 2147483647 }) {
				auto res = is_tau_formula_sat<node_t>(
					spec_or_fail("always o1[t] = o1[t-1]'."), from);
				REQUIRE( res.has_value() );
				CHECK( res.value() );
			}
		}
	}

	// A three-stage delay chain. From the state where o1..o4 are all 0 at
	// step 1, o4 can only become 1 four steps later (o1[2] = 1 gives
	// o4[5] = 1): the goal is reached past the lookback.
	static bool delay_chain_reaches_1(const char* extra) {
		const std::string spec = std::string("(always (([t > 1] -> "
			"(o2[t] = o1[t-1] && o3[t] = o2[t-1] && o4[t] = o3[t-1]")
			+ extra + ")) && o1[1] = 0 && o2[1] = 0 && o3[1] = 0 "
			"&& o4[1] = 0)) && (sometimes ([t > 0] && o4[t] = 1)).";
		auto res = is_tau_formula_sat<node_t>(spec_or_fail(spec.c_str()));
		REQUIRE( res.has_value() );
		return res.value();
	}

	TEST_CASE("is_tau_formula_sat: a goal reached past the lookback") {
		CHECK( delay_chain_reaches_1("") );
	}

	TEST_CASE("is_tau_formula_sat: an unreachable goal stays unreachable") {
		// With o1 held at 0 the zero state never reaches o4[t] = 1.
		CHECK( !delay_chain_reaches_1(" && o1[t] = 0") );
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

	// A clause without a temporal operator reads fixed steps, so it says the
	// same at every step and is asked as an always part is.
	TEST_CASE("transform_to_execution: non-temporal unsatisfiable formula returns F") {
		tref fm = spec_or_fail("o1[0] = 0 && o1[1] = o1[0] && o1[1] != 0.");
		REQUIRE( fm != nullptr );
		REQUIRE( tau::get(fm)
			.find_top(is_child<node_t, tau::wff_always>) == nullptr );
		REQUIRE( tau::get(fm)
			.find_top(is_child<node_t, tau::wff_sometimes>) == nullptr );
		CHECK( transform_to_execution<node_t>(fm).value() == tau::_F() );
	}

	TEST_CASE("transform_to_execution: non-temporal satisfiable formula returns T") {
		tref fm = spec_or_fail("o1[0] = 0 && o1[1] = o1[0].");
		REQUIRE( fm != nullptr );
		CHECK( transform_to_execution<node_t>(fm).value() == tau::_T() );
	}

	// The inputs of a step are given before its outputs and before every later
	// step, also in a clause without a temporal operator. It was asked for some
	// value of each stream, inputs too.
	TEST_CASE("transform_to_execution: a non-temporal clause has its inputs given") {
		auto refused = [&](const char* text) {
			tref fm = spec_or_fail(text);
			REQUIRE( fm != nullptr );
			auto res = transform_to_execution<node_t>(fm);
			REQUIRE( res.has_value() );
			return tau::get(res.value()).equals_F();
		};
		CHECK( refused("i1[0] = 1.") );
		CHECK( refused("o2[0] = 0 && i1[2] != 0.") );
		// the output of step 0 is chosen before the input of step 1
		CHECK( refused("o1[0] = i1[1].") );
		CHECK_FALSE( refused("o1[1] = i1[1].") );
		CHECK_FALSE( refused("o1[1] = i1[0].") );
	}
}

TEST_SUITE("satisfiability argument guards and limits") {

	template <typename R>
	static bool rejected_with(const R& res, code c) {
		return !res.has_value() && report_has_code(res.report(), c);
	}

	TEST_CASE("a null formula is an invalid argument everywhere") {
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

	// o3 stays 0, so o2 must be 0 one step earlier and o1 two steps
	// earlier.
	TEST_CASE("is_tau_impl: what a rule asks of the steps before") {
		tref rule = spec_or_fail("always (o3[t] = 0 && ([t > 0] -> "
			"(o2[t] = o1[t-1] && o3[t] = o2[t-1]))).");
		auto implies = [&](const char* spec) {
			auto res = is_tau_impl<node_t>(rule, spec_or_fail(spec));
			REQUIRE( res.has_value() );
			return res.value();
		};
		CHECK( implies("always (o1[t] = 0 && o2[t] = 0).") );
		CHECK( !implies("always o4[t] = 0.") );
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

	// x = 0 || y' = 0: with x = 0 y is free, so it is 0 in the least
	// solution; the greatest has x = 1, which y = 1 allows.
	TEST_CASE("solve keeps the extreme solution over all paths") {
		tref fm = spec_or_fail("x = 0 || y' = 0.");
		REQUIRE( fm != nullptr );
		auto mn = solve<node_t>(fm, { .mode = solver_mode::minimum });
		REQUIRE( mn.has_value() );
		CHECK( as_strings(mn.value())
			== std::map<std::string, std::string>{
				{ "x", "0" }, { "y", "0" } } );
		auto mx = solve<node_t>(fm, { .mode = solver_mode::maximum });
		REQUIRE( mx.has_value() );
		CHECK( as_strings(mx.value())
			== std::map<std::string, std::string>{
				{ "x", "1" }, { "y", "1" } } );
	}

	TEST_CASE("solve reads through a sometimes") {
		// a variable is one value for the whole run, so y needs no scope
		// where it stands beside the operator
		for (const char* src : { "sometimes (x = 0 && y = 0).",
			"sometimes x = 0 && y = 0." })
		{
			CAPTURE(src);
			tref fm = spec_or_fail(src);
			REQUIRE( fm != nullptr );
			auto s = solve<node_t>(fm,
				{ .mode = solver_mode::general });
			REQUIRE( s.has_value() );
			CHECK( as_strings(s.value())
				== std::map<std::string, std::string>{
					{ "x", "0" }, { "y", "0" } } );
		}
	}

	// x cannot be zero, so the second alternative must hold.
	TEST_CASE("solve keeps the alternatives under sometimes") {
		auto check = [](const char* alternatives, const char* rest,
			const char* required) {
			CAPTURE(alternatives);
			tref fm = tau::build_wff_and(
				tau::build_wff_sometimes(spec_or_fail(alternatives)),
				spec_or_fail(rest));
			auto s = solve<node_t>(fm, solver_options{});
			REQUIRE( s.has_value() );
			auto holds = normalizer<node_t>(rewriter::replace<node_t>(
				spec_or_fail(required), s.value()));
			REQUIRE( holds.has_value() );
			CHECK( tau::get(holds.value()).equals_T() );
		};
		check("x = 0 || y = 0.", "x != 0.", "x != 0 && y = 0.");
		check("x = 0 || o1[0] = 0.", "o1[0] = 0 && x != 0.",
			"x != 0 && o1[0] = 0.");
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
		CHECK( find_extreme_solution<node_t>(sys,
			solver_mode::maximum).value().has_value() );
		CHECK( find_extreme_solution<node_t>(sys,
			solver_mode::minimum).value().has_value() );
		equation_system<node_t> neq_sys{ std::nullopt,
			{ raw_neq_0(tau::_1(sbf)) } };
		CHECK( find_extreme_solution<node_t>(neq_sys,
			solver_mode::maximum).value().has_value() );
		CHECK( find_extreme_solution<node_t>(neq_sys,
			solver_mode::minimum).value().has_value() );
	}

	TEST_CASE("a variable-free false equality has no solution") {
		const size_t sbf = sbf_type_id<node_t>();
		tref one_eq = raw_eq_0(tau::_1(sbf));
		tref zero_neq = raw_neq_0(tau::_0(sbf));
		CHECK( !find_solution<node_t>(one_eq).value().has_value() );
		CHECK( !find_extreme_solution<node_t>(
			equation_system<node_t>{ one_eq, {} },
			solver_mode::maximum).value().has_value() );
		CHECK( !find_extreme_solution<node_t>(
			equation_system<node_t>{ one_eq, {} },
			solver_mode::minimum).value().has_value() );
		CHECK( !find_extreme_solution<node_t>(
			equation_system<node_t>{ std::nullopt, { zero_neq } },
			solver_mode::maximum).value().has_value() );
		CHECK( !find_extreme_solution<node_t>(
			equation_system<node_t>{ std::nullopt, { zero_neq } },
			solver_mode::minimum).value().has_value() );
	}
}

TEST_SUITE("solve over a set of atoms") {

#if defined(DEBUG) && !defined(_WIN32) && !defined(__EMSCRIPTEN__)
	TEST_CASE("the Boolean solver checks the declared type of its atoms") {
		tref eq = spec_or_fail("x:sbf = 0.");
		REQUIRE( eq != nullptr );
		equations<node_t> eqs{ eq };
		CHECK( dies_by_sigabrt([&] {
			(void) solve<node_t>(eqs, { .type_id = tau_type_id<node_t>() });
		}) );
	}

	TEST_CASE("independent groups cannot both assign the same variable") {
		const size_t type = sbf_type_id<node_t>();
		tref x = tau::get(tau::bf, tau::build_variable(type));
		std::vector<trefs> groups(2, trefs{ tau::_T() }), asked(2);
		auto same = [x, type](tref, const trefs&) {
			result<solution<node_t>> r;
			return r.with_value(solution<node_t>{ { x, tau::_0(type) } });
		};
		CHECK( dies_by_sigabrt([&] {
			(void) solve_groups<node_t>(groups, asked, same);
		}) );
	}
#endif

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
#if defined(DEBUG) && !defined(_WIN32) && !defined(__EMSCRIPTEN__)
	TEST_CASE("an arithmetic partition checks the owner of its atoms") {
		tref eq = spec_or_fail("x:sbf = 0.");
		REQUIRE( eq != nullptr );
		equations<node_t> eqs{ eq };
		CHECK( dies_by_sigabrt([&] {
			(void) solve<node_t>(eqs, { .type_id = bv_type_id<node_t>(4) });
		}) );
	}
#endif

	// The right side fixes x to 3 even without an ordering atom.
	TEST_CASE("a bitvector equality alone is solved as written") {
		tref eq = spec_or_fail("x:bv[4] = {3}:bv[4].");
		REQUIRE( eq != nullptr );
		REQUIRE( tau::get(eq).child_is(tau::bf_eq) );
		equations<node_t> eqs{ eq };
		for (auto mode : { solver_mode::general, solver_mode::minimum,
			solver_mode::maximum }) {
			auto s = solve<node_t>(eqs, { .mode = mode,
				.type_id = find_ba_type<node_t>(eq) });
			REQUIRE( s.has_value() );
			REQUIRE( s.value().has_value() );
			auto holds = normalizer<node_t>(
				rewriter::replace<node_t>(eq, *s.value()));
			REQUIRE( holds.has_value() );
			CHECK( tau::get(holds.value()).equals_T() );
		}
	}

	TEST_CASE("one bitvector cannot equal both 2 and 3") {
		tref a = spec_or_fail("x:bv[4] = {2}:bv[4].");
		tref b = spec_or_fail("x:bv[4] = {3}:bv[4].");
		REQUIRE( a != nullptr );
		REQUIRE( b != nullptr );
		equations<node_t> eqs{ a, b };
		auto s = solve<node_t>(eqs, { .type_id = find_ba_type<node_t>(a) });
		REQUIRE( s.has_value() );
		CHECK( !s.value().has_value() );
	}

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
	// The clause names sbf alone; the carrier comes from the specification
	// it is a part of. Asked first beside a bitvector and then alone, its
	// flags are of the carrier of the question, not of the first one.
	TEST_CASE("a clause asked under two carriers") {
		// the flag tells the steps from 1 on
		tref fm = spec_or_fail("o1[0]:sbf = 0 && (always "
			"([t > 0] -> o1[t]:sbf = o1[t-1]:sbf)).");
		REQUIRE( fm != nullptr );
		auto carries = [&](const char* of) {
			const bool_carrier_scope<node_t> carrier(spec_or_fail(of));
			const size_t type
				= get_ba_type_id<node_t>(bool_carrier_type<node_t>());
			auto r = transform_to_execution<node_t>(fm);
			REQUIRE( r.has_value() );
			size_t flags = 0;
			for (tref v : io_vars_of(r.value())) {
				if (!get_var_name<node_t>(v).starts_with("_")) continue;
				++flags;
				CHECK( tau::get(v).get_ba_type() == type );
			}
			CHECK( flags > 0 );
			return type;
		};
		const size_t bv = carries("o1[0]:sbf = 0 && o2[0]:bv[8] = 0.");
		const size_t sbf = carries("o1[0]:sbf = 0.");
		CHECK( bv != sbf );
		CHECK( carries("o1[0]:sbf = 0 && o2[0]:bv[8] = 0.") == bv );
	}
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
