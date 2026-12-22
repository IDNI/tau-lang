// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Every (solver_placement x preprocess_placement x preprocess_method) combination must
// normalize a bv formula to an equivalent result. The default combination
// (eager/per_leaf/anti_prenex_result) is the baseline; the others were
// measured fully untested (antiprenexing.tmpl.h:1271-1369, :176-207,
// normalizer.tmpl.h:261-265).

#include "test_init.h"
#include "test_tau_helpers.h"

namespace {

using tau_api = api<node_t>;

// Sets the placements through the api and puts back the values it found.
// The normalizer's memo and the other tree caches are keyed on the formula
// alone, and the setters empty them only when a semantic option changed, so
// the scope empties them itself as well: every configuration is computed,
// never read from the memo of the one before.
struct placement_scope {
	solver_site  sp = solver_placement;
	preprocess_site   bp = preprocess_placement;
	preprocess_mode   bm = preprocess_method;
	bool         bb = preprocessing;
	size_t       rd = max_blast_reentry_depth;
	placement_scope(solver_site s, preprocess_site p, preprocess_mode m,
		bool blasting)
	{
		set(s, p, m, blasting);
		tau::clear_caches();
	}
	~placement_scope() {
		set(sp, bp, bm, bb);
		tau_api::set_max_blast_reentry_depth(rd);
		tau::clear_caches();
	}
	placement_scope(const placement_scope&) = delete;
	placement_scope& operator=(const placement_scope&) = delete;
	// The blast re-entry depth cap, set the same way.
	void reentry_depth(size_t depth) {
		tau_api::set_max_blast_reentry_depth(depth);
		tau::clear_caches();
	}
	static void set(solver_site s, preprocess_site p, preprocess_mode m,
		bool blasting)
	{
		tau_api::set_solver_placement(static_cast<int>(s));
		tau_api::set_preprocess_placement(static_cast<int>(p));
		tau_api::set_preprocess_method(static_cast<int>(m));
		tau_api::set_preprocessing(blasting);
	}
};

tref parse(const char* sample) {
	return get_nso_rr(sample).value().main->get();
}

tref norm_under(const char* sample, solver_site sp, preprocess_site bp,
	preprocess_mode bm, bool blasting)
{
	placement_scope scope(sp, bp, bm, blasting);
	auto r = normalizer<node_t>(parse(sample));
	return r.has_value() ? r.value() : nullptr;
}

} // namespace

TEST_SUITE("placement matrix") {

	// What makes the cases below compare: the normalization of a formula
	// holding a Tau constant decides the constant, and
	// tau_ba_predicate_misses counts the decisions made rather than read
	// from a memo. The second configuration decides it again, so it is not
	// read from the memo of the first.
	TEST_CASE("each configuration normalizes afresh") {
		static constexpr const char* with_constant =
			"{ o1[t] = 1 }:tau != 0.";
		const size_t before = tau_ba_predicate_misses;
		REQUIRE( norm_under(with_constant, solver_site::eager,
			preprocess_site::per_leaf,
			preprocess_mode::anti_prenex_result, false) != nullptr );
		const size_t first = tau_ba_predicate_misses;
		CHECK( first > before );
		REQUIRE( norm_under(with_constant, solver_site::per_closed_block,
			preprocess_site::per_leaf,
			preprocess_mode::anti_prenex_result, false) != nullptr );
		CHECK( tau_ba_predicate_misses > first );
	}

	// Closed bv formulas with a definite verdict: T and F must come out
	// identically under every placement.
	static constexpr const char* closed_sat =
		"ex x : bv[8] x = { 1 }:bv[8].";
	static constexpr const char* closed_unsat =
		"ex x : bv[8] (x = { 0 }:bv[8] && x = { 1 }:bv[8]).";
	// An alternation the solver sites treat differently from the leaves.
	static constexpr const char* alternating =
		"all x : bv[8] ex y : bv[8] x + y = { 0 }:bv[8].";

	TEST_CASE("solver placements agree, blasting off") {
		for (const char* s : { closed_sat, closed_unsat, alternating }) {
			tref base = norm_under(s, solver_site::eager,
				preprocess_site::per_leaf,
				preprocess_mode::anti_prenex_result, false);
			for (solver_site sp : { solver_site::per_closed_block,
						solver_site::per_formula }) {
				tref r = norm_under(s, sp, preprocess_site::per_leaf,
					preprocess_mode::anti_prenex_result, false);
				REQUIRE( r != nullptr );
				CHECK( are_nso_equivalent<node_t>(r, base).value() );
			}
		}
	}

	TEST_CASE("blast placements and modes agree, blasting on") {
		for (const char* s : { closed_sat, closed_unsat, alternating }) {
			tref base = norm_under(s, solver_site::eager,
				preprocess_site::per_leaf,
				preprocess_mode::anti_prenex_result, true);
			for (preprocess_site bp : { preprocess_site::per_block,
						preprocess_site::per_formula })
				for (preprocess_mode bm : {
					preprocess_mode::anti_prenex_result,
					preprocess_mode::defer }) {
				tref r = norm_under(s, solver_site::eager,
					bp, bm, true);
				REQUIRE( r != nullptr );
				CHECK( are_nso_equivalent<node_t>(r, base).value() );
			}
			// defer at the default site too (per_leaf x defer).
			tref r = norm_under(s, solver_site::eager,
				preprocess_site::per_leaf, preprocess_mode::defer, true);
			REQUIRE( r != nullptr );
			CHECK( are_nso_equivalent<node_t>(r, base).value() );
		}
	}

	// Nonlinear bv blocks (x*x is not invertible by trivial Skolem) cross
	// the placements on formulas the resolve passes cannot finish alone.
	// NOTE: even these leave `blk.displaced` empty -- the trailing
	// blasteable-segment handling of resolve_ex_block
	// (antiprenexing.tmpl.h ~1494-1512) stayed unreached by every probe
	// tried (2026-08-31 coverage pass) and remains untested.
	static constexpr const char* nonlinear =
		"ex x : bv[8] x * x = { 4 }:bv[8].";
	static constexpr const char* nonlinear_pair =
		"ex x : bv[8] ex y : bv[8] (x * y = { 6 }:bv[8]"
		" && x > { 1 }:bv[8]).";

	TEST_CASE("nonlinear blocks agree across solver placements") {
		for (const char* s : { nonlinear, nonlinear_pair }) {
			tref base = norm_under(s, solver_site::eager,
				preprocess_site::per_leaf,
				preprocess_mode::anti_prenex_result, false);
			for (solver_site sp : { solver_site::per_closed_block,
						solver_site::per_formula }) {
				tref r = norm_under(s, sp, preprocess_site::per_leaf,
					preprocess_mode::anti_prenex_result, false);
				REQUIRE( r != nullptr );
				CHECK( are_nso_equivalent<node_t>(r, base).value() );
			}
			// per_closed_block with blasting on per_block
			tref r = norm_under(s, solver_site::per_closed_block,
				preprocess_site::per_block,
				preprocess_mode::anti_prenex_result, true);
			REQUIRE( r != nullptr );
			CHECK( are_nso_equivalent<node_t>(r, base).value() );
		}
	}

	TEST_CASE("blast re-entry depth cap keeps the result sound") {
		placement_scope scope(solver_site::eager, preprocess_site::per_leaf,
			preprocess_mode::anti_prenex_result, true);
		scope.reentry_depth(1);
		auto capped_r = normalizer<node_t>(parse(alternating));
		scope.reentry_depth(0);
		auto uncapped_r = normalizer<node_t>(parse(alternating));
		REQUIRE( capped_r.has_value() );
		REQUIRE( uncapped_r.has_value() );
		tref capped = capped_r.value();
		tref uncapped = uncapped_r.value();
		REQUIRE( capped != nullptr );
		CHECK( are_nso_equivalent<node_t>(capped, uncapped).value() );
	}
}
