// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_bool_only_helpers.h"

bool fp_test(const char* sample, typename node_t::type nt, bool expect_fail = false) {
	return normalize_and_check(sample, nt, expect_fail);
}

bool fp_test_F(const char* sample) {
	return fp_test(sample, tau::wff_f);
}

bool fp_test_T(const char* sample) {
	return fp_test(sample, tau::wff_t);
}

bool fp_test_fail(const char* sample, typename node_t::type nt) {
	return fp_test(sample, nt, true);
}

bool fp_test_fail(const char* sample) {
	return fp_test_fail(sample, tau::wff_f);
}

TEST_SUITE("rec relations fixed point") {

	TEST_CASE("loop default fallback (F)") {
		const char* sample =
			"g[n](x) := !g[n-1](x)."
			"g[0](x) := T."
			"g(x).";
		CHECK( fp_test_F(sample) );
	}

	TEST_CASE("loop fallback T") {
		logging::trace();
		const char* sample =
			"g[n](x) := !g[n-1](x)."
			"g[0](x) := T."
			"g(x) fallback T.";
		CHECK( fp_test_T(sample) );
		logging::info();
	}

	TEST_CASE("loop fallback last") {
		const char* sample =
			"g[n](x) := !g[n-1](x)."
			"g[0](x) := T."
			"g(x) fallback last.";
		CHECK( fp_test_F(sample) );
	}

	TEST_CASE("loop fallback first") {
		const char* sample =
			"g[n](x) := !g[n-1](x)."
			"g[0](x) := T."
			"g(x) fallback first.";
		CHECK( fp_test_T(sample) );
	}

	TEST_CASE("referring itself") {
		const char* sample =
			"f[n](x) := f[n-1](x) && x = 1."
			"f[0](x) := T."
			"f(x).";
		CHECK( fp_test(sample, tau::bf_eq) );
	}

	TEST_CASE("multiple") {
		const char* sample =
			"f[0](x) := T."
			"g[0](x) := F."
			"f[n](x) := f[n-1](x) || g[n](x)."
			"g[n](x) := !g[n-1](x)."
			"f(x).";
		CHECK( fp_test_T(sample) );
	}

	TEST_CASE("no initial condition") {
		const char* sample =
			"f[n](x) := f[n-1](x) && T."
			"f(x).";
		CHECK( fp_test(sample, tau::wff_ref) );
	}

	TEST_CASE("with initial conditions") {
		const char* sample =
			"f[0](x) := F."
			"f[2](x) := F."
			"f[4](x) := F."
			"f[8](x) := F."
			"f[n](x) := T."
			"f(x).";
		CHECK( fp_test_T(sample) );
	}

	// A bf-only operator such as postfix `'` (the tau-BA complement) types
	// the whole recurrence relation as bf, so it is exercised directly
	// through calculate_fixed_point (as its own doc comment does) rather
	// than through a top-level ".tau" spec: a bare "g(x):tau fallback ..."
	// call site is itself always parsed as wff, which made every bf-typed
	// relation using `'` silently mismatch the call site (see the next
	// test case) instead of ever reaching this resolution path.
	TEST_CASE("postfix negation (bf) resolves to its fallback on a loop") {
		auto nso_rr = get_bf_nso_rr(
			"h[n](X):tau := h[n - 1](X)'."
			"h[0](X):tau := X.", "h(Y)").value();
		auto rr_captures = transform_ref_args_to_captures<node_t>(nso_rr);
		tref main = rr_captures.main->get();
		auto fp = calculate_fixed_point<node_t>(rr_captures, main, tau::bf, 1,
			tau::_0(tau_type_id<node_t>()));
		REQUIRE( fp.has_value() );
		CHECK( tau::get(fp.value()).to_str() == "0" );
	}

	// Regression: nt disagreeing with the relation's own (bf) type used to
	// go undetected, so `current` (built/compared at nt) could never
	// structurally match any rule -- calculate_fixed_point spun silently
	// until max_enum_steps instead of failing fast. Same relation as above,
	// just asked for at the wrong nt.
	TEST_CASE("postfix negation (bf) rejected when call site type disagrees") {
		auto nso_rr = get_bf_nso_rr(
			"h[n](X):tau := h[n - 1](X)'."
			"h[0](X):tau := X.", "h(Y)").value();
		auto rr_captures = transform_ref_args_to_captures<node_t>(nso_rr);
		tref main = rr_captures.main->get();
		auto fp = calculate_fixed_point<node_t>(rr_captures, main, tau::wff,
			1, tau::_F());
		CHECK( !fp.has_value() );
		CHECK( report_has_code(fp.report(), code::type_error) );
	}

	TEST_CASE("cross-family type-blocked mutual recursion") {
		// Each family is internally consistent on its own (validate_rr_
		// case_types, 2a, passes both -- a single case per family has
		// nothing to disagree with): `a`'s one case requires its
		// argument :bool, `b`'s requires :tau. A same-index mutual
		// reference here (`a[n](x):=b[n](x)`, `b[n](x):=a[n](x)`, no
		// "-1") would be rejected earlier by the PRE-EXISTING
		// is_well_founded cyclic check -- see "detect cycle indirect"
		// above, which is exactly that shape -- so this uses a
		// decreasing (well-founded) mutual reference instead: `a[n]`
		// hands off to `b[n-1]`, `b[n]` hands off to `a[n-1]`, well-
		// founded because a genuinely decreasing offset never adds an
		// edge to is_well_founded's same-index dependency graph (see
		// get_ref_info/is_well_founded above). Enumerating `a(x)`:
		// steps 0 and 1 dead-end on the shift itself (index 0 has
		// nowhere to decrement to, both typed and untyped -- the same
		// "no initial condition" shape above, legitimately
		// uninterpreted, not an error); step 2 reaches `a[2](x)` ->
		// `b[1](x)` where `b[n]`'s pattern DOES structurally cover the
		// position (its own decrement, 1-1=0, is valid) but x's type
		// (:bool, from `a`) blocks `b[n]`'s (:tau) pattern -- exactly
		// the defect calculate_fixed_point's residual-ref guard (2b)
		// exists to catch. The call-type check of the definitions
		// (validate_rr_call_types) rejects such a pair before any
		// expansion. The whole binary is
		// TIMEOUT-bounded at the ctest level
		// (tests/integration/CMakeLists.txt) so a regression that made
		// this hang would fail by timeout rather than hanging ctest,
		// mirroring how the REPL tests bound their own pre-fix-hang
		// reproducers.
		const char* sample =
			"a[n](x:bool) := b[n-1](x)."
			"b[n](x:tau) := a[n-1](x)."
			"a(x).";
		auto r = get_nso_rr(sample);
		CHECK( !r.has_value() );
		CHECK( report_fails_only_with(r.report(), code::type_error) );
		CHECK( fp_test_fail(sample) );
	}
}

TEST_SUITE("rec relations well foundedness") {

	TEST_CASE("shift in header") {
		const char* sample =
			"f[n-1](x) := f[n-2](x)."
			"f(x).";
		CHECK( fp_test_fail(sample) );
	}

	TEST_CASE("left fixed, right relative") {
		const char* sample =
			"f[0](x) := f[n](x)."
			"f(x).";
		CHECK( fp_test_fail(sample) );
	}

	TEST_CASE("left < right") {
		const char* sample =
			"f[1](x) := f[2](x)."
			"f(x).";
		CHECK( fp_test_fail(sample) );
	}

	TEST_CASE("detect cycle direct") {
		const char* sample =
			"f[0](x) := T."
			"f[n](x) := f[n](x)."
			"f(x).";
		CHECK( fp_test_fail(sample) );
	}

	TEST_CASE("detect cycle indirect") {
		const char* sample =
			"f[n](x) := g[n](x)."
			"g[n](x) := f[n](x)."
			"g(x).";
		CHECK( fp_test_fail(sample) );
	}

	TEST_CASE("no rule") {
		const char* sample =
			"g[0](Y) := T."
			"g[1](Y) := T."
			"g(Y).";
		CHECK( fp_test_fail(sample) );
	}

	// This test fails as type inference fails (see test case
	// "nso_rr_fixed_point/fallback type mismatch" in
	// test_integration-ba_types_inference.cpp). however there is no simple
	// way to catch failed assertions in doctest...so we commented out until
	// that is possible.
	/*TEST_CASE("fallback type mismatch") {
		logging::trace();
		const char* sample =
			"g[n](Y) := T."
			"g(Y) fallback 1.";
		CHECK_THROWS( fp_test_fail(sample) );
		logging::trace();
	}*/
}

// A call that its definition can never match for the types of its arguments
// is an error that names the call and the definition.
TEST_SUITE("a definition that never matches its call names the right case") {

	std::string report_str(const auto& r) {
		std::ostringstream os;
		os << r.report();
		return os.str();
	}

	// The rules of spec @p s, which must be valid on its own.
	rewriter::rules rules_of(const char* s) {
		auto part = get_nso_rr(s);
		REQUIRE( part.has_value() );
		return part.value().rec_relations;
	}

	// The family's first case, read without type inference, pins no type
	// for its parameter; the second gives it bool. The message names the
	// case that gives the type, never the first one.
	TEST_CASE("the call-type check names the case that types the parameter") {
		typename tau::get_options raw;
		raw.parse.start = tau::rec_relation;
		raw.infer_ba_types = false;
		raw.reget_with_hooks = false;
		raw.use_default_types = false;
		auto base = tau::get("ct_q[0](x) := T", raw);
		REQUIRE( base.has_value() );
		REQUIRE( base.value() );
		const auto& b = tau::get(base.value());
		rr<node_t> defs(rewriter::rules{
			{ tau::geth(b.first()), tau::geth(b.second()) } },
			(htref) nullptr);
		for (const auto& rule : rules_of(
			"ct_q[n](x:bool) := ct_q[n-1](x). ct_q(z:bool)."))
				defs.rec_relations.push_back(rule);
		auto main = get_nso_rr("ct_q(y:tau).");
		REQUIRE( main.has_value() );
		defs.main = main.value().main;
		auto r = validate_rr_call_types<node_t>(defs);
		const std::string text = report_str(r);
		INFO(text);
		CHECK( !r.has_value() );
		CHECK( report_fails_only_with(r.report(), code::type_error) );
		CHECK( text.find("the call ct_q(y) with an argument of type tau "
			"where the definition ct_q[n](x) := ct_q[n-1](x) takes bool")
			!= std::string::npos );
		CHECK( text.find("ct_q[0](x) := T") == std::string::npos );
	}
}
