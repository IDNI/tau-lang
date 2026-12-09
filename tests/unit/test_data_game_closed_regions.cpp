// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The data game over formula regions, when the normalizer leaves a
// quantifier standing and the streams have several types of one owner that
// decides closed formulas: the game is played again on regions that keep
// their quantifiers, and decided by that owner.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "ltl_aba.h"

using namespace idni::tau_lang;

namespace {

// The verdict of the data game over formula regions on @p spec: the game
// over codes is left undecided, so the formulas decide.
//
// The table of the game over codes has one node. The environment of this
// test sets that (tests/unit/CMakeLists.txt), under each name the hook has
// had, so that no name of its variable is written here: a branch that
// renames the variable still compiles this file. The game over codes alone
// must then be undecided, which a hook no longer read would fail.
std::optional<data_game_verdict> on_formula_regions(const std::string& spec) {
	tref fm = spec_main(spec);
	REQUIRE(fm != nullptr);
	ltl_aba_solution<node_t> partial;
	auto m = solve_ltl_aba<node_t>(fm, &partial);
	REQUIRE(m.has_value());
	const ltl_aba_solution<node_t> s = m.value() ? *m.value() : partial;
	REQUIRE_FALSE(s.game_skeleton.empty());
	auto codes = solve_data_game<node_t>(s.game_skeleton, s.atoms,
		s.input_props, s.output_props, false);
	REQUIRE(codes.has_value());
	REQUIRE(codes.value() == data_game_verdict::undecided);
	auto v = solve_data_game<node_t>(s.game_skeleton, s.atoms,
		s.input_props, s.output_props, true);
	REQUIRE(v.has_value());
	if (v.value() == data_game_verdict::undecided) return std::nullopt;
	return v.value();
}

} // namespace

TEST_SUITE("data game: closed regions over one owner") {

	// The normalizer leaves `ex b (b < i1)` standing. The streams are of
	// bv[1] and bv[2], two types of bv, which decides closed formulas over
	// both at once. The environment keeps i1 at 0, so o2 < i1 never holds
	// and the until fails.
	TEST_CASE("two bv widths: an unrealizable game is decided"
		* doctest::skip(!ltlsynt_available()))
	{
		auto v = on_formula_regions("G((o3[t]:bv[1] = 0) U "
			"(o2[t]:bv[2] < i1[t]:bv[2])).");
		REQUIRE(v.has_value());
		CHECK(v.value() == data_game_verdict::unrealizable);
	}

	// The same until, or i1 = 0 infinitely often. With o2 = 0 and o3 = 0
	// at every step, either i1 is 0 infinitely often, or from some step on
	// it is never 0 and o2 < i1 holds at every step.
	TEST_CASE("two bv widths: a realizable game is decided"
		* doctest::skip(!ltlsynt_available()))
	{
		auto v = on_formula_regions("G((o3[t]:bv[1] = 0) U "
			"(o2[t]:bv[2] < i1[t]:bv[2])) || G(F(i1[t]:bv[2] = {0}:bv[2])).");
		REQUIRE(v.has_value());
		CHECK(v.value() == data_game_verdict::realizable);
	}
}
