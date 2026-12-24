// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Unit tests for src/anti_prenex/driver/foreign.h: §5 SPLIT_FOREIGN_PARTS, the
// units over a finite block that a comparison of another algebra keeps every
// finite query out of, split over that comparison.
//
// The cases give one whole `anti_prenex` call a formula and compare what comes
// out with the answer worked out by hand. The units are over bv[3], whose squares
// are 0, 1 and 4, and their foreign parts are comparisons of sbf.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "anti_prenex/anti_prenex.h"
#include "test_anti_prenex_helpers.h"

#include <span>
#include <string>
#include <utility>

using namespace idni::tau_lang;
namespace ap = idni::tau_lang::anti_prenexing;

namespace {

/// A formula in which `$` stands for `:bv[3]` and `%` for `:sbf`.
tref spelled(std::string q) {
	for (const auto& [mark, type] : { std::pair{ '$', ":bv[3]" },
		std::pair{ '%', ":sbf" } })
			for (size_t i; (i = q.find(mark)) != std::string::npos;)
				q.replace(i, 1, type);
	auto rr = get_nso_rr((q + ".").c_str());
	REQUIRE(rr.has_value());
	return rr.value().main->get();
}

tref pushed(tref phi) {
	auto r = ap::anti_prenex<node_t>(phi);
	REQUIRE(r.has_value());
	return r.value();
}

size_t binder_count(tref n) {
	return tau::get(n).select_all(is_child_quantifier<node_t>).size();
}

struct row { const char* q; const char* want; };

void check_rows(std::span<const row> rows) {
	for (const row& r : rows) {
		INFO(std::string(r.q));
		const tref got = pushed(spelled(r.q));
		INFO("got ", tau::get(got).to_str());
		CHECK(matches_tree_mod_and_or(got, pushed(spelled(r.want))));
	}
}

/// `split_world_max` (§1) for one scope.
struct worlds_guard {
	const size_t worlds = ap::split_world_max;
	explicit worlds_guard(size_t n) { ap::split_world_max = n; }
	~worlds_guard() { ap::split_world_max = worlds; }
};

} // namespace

TEST_SUITE("anti_prenex/foreign") {

#ifdef TAU_PACK_HAS_BA_BV

TEST_CASE("F1: a closed question with a foreign part has an answer") {
	const row rows[] = {
		// 7 is above every even number.
		{ "all z ex u all a (a$ + a$ < u$ || z% = 0 && a$ = { 1 }$)", "T" },
		// Unless z = 0, u has to be 5 at least; else 0 will do.
		{ "all z ex u all a (u$ < { 5 }$ && (a$ * a$ < u$ "
			"|| z% = 0 && a$ !< u$))", "F" },
		{ "ex z ex u all a (u$ < { 5 }$ && (a$ * a$ < u$ "
			"|| z% = 0 && a$ !< u$))", "T" },
		{ "ex u ex z all a (u$ < { 5 }$ && (a$ * a$ < u$ "
			"|| z% = 0 && a$ !< u$))", "T" },
		{ "ex u all z all a (u$ < { 5 }$ && (a$ * a$ < u$ "
			"|| z% = 0 && a$ !< u$))", "F" },
		{ "ex u all a ex z (u$ < { 5 }$ && (a$ * a$ < u$ "
			"|| z% = 0 && a$ !< u$))", "T" },
		// 2 is no square, and the first quantifier takes it.
		{ "all v all z ex a (a$ * a$ = v$ || z% = 0 && a$ = { 1 }$)", "F" },
		{ "all v ex z ex a (a$ * a$ = v$ || z% = 0 && a$ = { 1 }$)", "T" }
	};
	check_rows(rows);
}

TEST_CASE("F2: a unit becomes a formula over its foreign parts") {
	const row rows[] = {
		{ "ex u all a (u$ < { 5 }$ && (a$ * a$ < u$ "
			"|| z% = 0 && a$ !< u$))", "z% = 0" },
		{ "ex u all a ((a$ * a$ < u$ || z% = 0 && a$ !< u$) "
			"&& (u$ < { 5 }$ || w% = 0))", "z% = 0 || w% = 0" },
		// The two foreign members of the conjunction are one part.
		{ "ex u all a (u$ < { 5 }$ && (a$ * a$ < u$ "
			"|| z% = 0 && w% = 0 && a$ !< u$))", "z% = 0 && w% = 0" },
		// Below another binder: 2 is no square, and b := 0 where z = 0.
		{ "all a ex u (u$ * u$ = a$ || z% = 0 && (ex b (b$ * b$ = a$ + u$ "
			"&& (w% = 0 || b$ < a$))))", "z% = 0" },
		// Where z ≠ 0 the inner unit loses a, and 2 breaks it; else a := 5.
		{ "ex a (a$ * a$ = { 1 }$ && (all b (b$ * b$ < { 4 }$ "
			"|| z% = 0 && b$ * b$ < a$)))", "z% = 0" }
	};
	check_rows(rows);
}

TEST_CASE("F3: a question that would stay open is not asked, nor one too many") {
	// v is free beside the foreign part: no split leaves a closed question.
	const char* open = "all z all a (a$ * a$ < v$ || z% = 0 && a$ !< v$)";
	size_t worlds = 0;
	const tref left = pushed(spelled(open));
	CHECK(binder_count(left) > 0);
	CHECK(ap::split_foreign_parts<node_t>(ap::to_canonically_factored_nnf<
		node_t>(ap::normalize_operators<node_t>(left)), worlds) == nullptr);
	CHECK(worlds == 0);
	// The first world, then z = 0 and z ≠ 0. A formula it could not split
	// comes back as it was left.
	const char* closed = "ex u all a (u$ < { 5 }$ && (a$ * a$ < u$ "
		"|| z% = 0 && a$ !< u$))";
	for (const size_t most : { 0u, 1u, 2u, 3u }) {
		CAPTURE(most);
		const worlds_guard g(most);
		const tref got = pushed(spelled(closed));
		CHECK((binder_count(got) == 0) == (most == 3));
	}
	// No foreign part, no split.
	worlds = 0;
	CHECK(ap::split_foreign_parts<node_t>(spelled(
		"ex a (a$ * a$ = v$)"), worlds) == nullptr);
	CHECK(worlds == 0);
}

#endif // TAU_PACK_HAS_BA_BV

} // TEST_SUITE
