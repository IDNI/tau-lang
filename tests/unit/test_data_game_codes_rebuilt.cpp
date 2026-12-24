// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The data game over codes built again. The bounds of the window and the
// table of the codes a game tries first (bits of at most 16 bits, at most 8
// bits of constants, at most four comparisons per class code, 1024
// variables, 2^23 nodes) choose a route only: when those codes leave the
// game open, and the formula regions after them do too, or none follow, the
// codes are built again without them, and only the limits of the command
// end them.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "ltl_aba.h"

using namespace idni::tau_lang;

namespace {

// The skeleton and atoms of the LTL(ABA) pipeline for @p spec.
ltl_aba_solution<node_t> solution_of(const char* spec) {
	tref fm = spec_main(spec);
	REQUIRE(fm != nullptr);
	ltl_aba_solution<node_t> partial;
	auto m = solve_ltl_aba<node_t>(fm, &partial);
	REQUIRE(m.has_value());
	ltl_aba_solution<node_t> s = m.value() ? *m.value() : partial;
	REQUIRE_FALSE(s.game_skeleton.empty());
	return s;
}

// A limit of the command set for the life of the object.
struct set_for_now {
	size_t& at;
	const size_t saved;
	set_for_now(size_t& x, size_t value) : at(x), saved(x) { at = value; }
	~set_for_now() { at = saved; }
	set_for_now(const set_for_now&) = delete;
	set_for_now& operator=(const set_for_now&) = delete;
};

// The verdict of the data game on @p s, as one command with a time limit of
// two minutes: on the codes alone with the formula regions to come
// (@p codes_only unset), or on the codes alone with nothing to follow, as
// for a program (@p codes_only). A game that reaches the time limit throws
// it, which fails the case that asked.
data_game_verdict verdict(const ltl_aba_solution<node_t>& s, bool codes_only,
	std::shared_ptr<data_game_strategy<node_t>>* strategy = nullptr)
{
	set_for_now seconds(time_limit_param, 120);
	limits_scope command;
	std::string unbuilt;
	auto v = solve_data_game<node_t>(s.game_skeleton, s.atoms,
		s.input_props, s.output_props, false, strategy, &unbuilt,
		codes_only);
	INFO(unbuilt);
	REQUIRE(v.has_value());
	return v.value();
}

} // namespace

TEST_SUITE("data game: the codes built again") {

#ifdef TAU_PACK_HAS_BA_BV
	// o1 is read with i1, so its 32-bit values take no class code: the
	// first window declines, as they are wider than 16 bits. For a program
	// the codes are built again at once and decide the game on the bits
	// of the values; with the formula regions to come they wait for them.
	TEST_CASE("a game over 32-bit values read together is decided on their "
		"bits" * doctest::skip(!ltlsynt_available()))
	{
		const auto s = solution_of(
			"G(F(o1[t]:bv[32] = i1[t]:bv[32] + {1}:bv[32])).");
		CHECK(verdict(s, false) == data_game_verdict::undecided);
		CHECK(verdict(s, true) == data_game_verdict::realizable);
	}

	// A bitvector question of the command that went past its time budget
	// (bv-solve-timeout) makes the budget the command's answer: the codes
	// built again, which only a limit of the command ends, are not built,
	// and the budget stays noted for the boundary of the unit of work.
	// CONTROL: once the budget is taken, the same game is decided on the
	// bits again.
	TEST_CASE("codes are not built again once a question passed its budget"
		* doctest::skip(!ltlsynt_available()))
	{
		const auto s = solution_of(
			"G(F(o1[t]:bv[32] = i1[t]:bv[32] + {1}:bv[32])).");
		note_time_budget_exhausted("bitvector time limit reached "
			"(bv-solve-timeout, 3 s)");
		const auto spent = verdict(s, true);
		const std::string kept = take_time_budget_exhausted();
		(void) take_time_budget_report();
		CHECK(spent == data_game_verdict::undecided);
		CHECK(kept.find("bv-solve-timeout") != std::string::npos);
		CHECK(verdict(s, true) == data_game_verdict::realizable);
	}

	// CONTROL: 8-bit values fit the first window, which decides the game
	// with or without the formula regions to come.
	TEST_CASE("a game over 8-bit values is decided by the first window"
		* doctest::skip(!ltlsynt_available()))
	{
		const auto s = solution_of(
			"G(F(o1[t]:bv[8] = i1[t]:bv[8] + {1}:bv[8])).");
		CHECK(verdict(s, false) == data_game_verdict::realizable);
		CHECK(verdict(s, true) == data_game_verdict::realizable);
	}

	// A quantifier over the values of a modular type inside a proposition is
	// read on the bits of its variable, so the codes decide the game alone and
	// give a machine. It left them, and formula regions decided it, which give
	// none. The normalizer keeps each of these quantifiers: o1 * x takes every
	// value where o1 is odd, only even ones where it is even.
	TEST_CASE("a proposition with a quantifier has codes and a machine"
		* doctest::skip(!ltlsynt_available()))
	{
		const std::string odd = "(ex x:bv[6] (o1[t]:bv[6] * x = {3}:bv[6]))";
		// y + y is o1 * x for every x
		const std::string even = "(all x:bv[6] ex y:bv[6] "
			"(y * {2}:bv[6] = o1[t]:bv[6] * x))";
		auto won = [](const std::string& spec) {
			CAPTURE(spec);
			std::shared_ptr<data_game_strategy<node_t>> strategy;
			const bool yes = verdict(solution_of(spec.c_str()), false,
				&strategy) == data_game_verdict::realizable;
			if (yes) {
				CHECK(std::dynamic_pointer_cast<code_strategy<node_t>>(
					strategy) != nullptr);
				REQUIRE(strategy != nullptr);
				CHECK(strategy->view != nullptr);
			}
			return yes;
		};
		CHECK(won("G(F" + odd + ") && G(F(o1[t]:bv[6] = {2}:bv[6]))."));
		CHECK_FALSE(won("G(F(" + odd + " && o1[t]:bv[6] = {2}:bv[6]))."));
		CHECK(won("G(F(" + odd + " && o1[t]:bv[6] = {5}:bv[6]))."));
		CHECK(won("G(F" + even + ") && G(F" + odd + ")."));
		CHECK_FALSE(won("G(F(" + even + " && " + odd + "))."));
		// the environment can keep i1 even
		CHECK_FALSE(won("G(F(ex x:bv[6] (i1[t]:bv[6] * x = {3}:bv[6] "
			"&& o1[t]:bv[6] * x = {1}:bv[6])))."));
		// two streams that nothing ties, below quantifiers of one name
		CHECK(won("G(F" + odd + ") && G(F(ex x:bv[6] "
			"(o2[t]:bv[6] * x = {5}:bv[6])))."));
		// the variable is read without a stream too: 3 is no square
		CHECK(won("G(F(ex x:bv[6] (o1[t]:bv[6] * x = {3}:bv[6] "
			"&& x * x = {9}:bv[6])))."));
		CHECK_FALSE(won("G(F(ex x:bv[6] (o1[t]:bv[6] * x = {3}:bv[6] "
			"&& x * x = {3}:bv[6])))."));
	}
#endif // TAU_PACK_HAS_BA_BV

	// Five distinct comparisons read o1 alone, one more than a class code
	// of the first window tells apart. Over an atomless algebra the first
	// window reads them through the cells of the five constants and o1
	// instead, which decide the game. A program is built from codes alone,
	// without cells: the codes are built again for it, and the classes of o1
	// are the six valuations some value satisfies (o1 is at most one of the
	// five).
	TEST_CASE("five comparisons of one atomless stream are decided on cells"
		* doctest::skip(!ltlsynt_available()))
	{
		const auto s = solution_of("G(F(o1[t]:sbf = {a}:sbf)) "
			"&& G(F(o1[t]:sbf = {b}:sbf)) && G(F(o1[t]:sbf = {c}:sbf)) "
			"&& G(F(o1[t]:sbf = {d}:sbf)) && G(F(o1[t]:sbf = {e}:sbf)).");
		CHECK(verdict(s, false) == data_game_verdict::realizable);
		std::shared_ptr<data_game_strategy<node_t>> strategy;
		CHECK(verdict(s, true, &strategy) == data_game_verdict::realizable);
		CHECK(std::dynamic_pointer_cast<code_strategy<node_t>>(strategy)
			!= nullptr);
	}

#ifdef TAU_PACK_HAS_BA_BV
	// The same over bv[32], which has no cells and is too wide for codes of its
	// values: the first window declines, and the codes built again decide the
	// game too.
	TEST_CASE("five comparisons of one 32-bit stream wait for a class code"
		* doctest::skip(!ltlsynt_available()))
	{
		const auto s = solution_of("G(F(o1[t]:bv[32] = {1}:bv[32])) "
			"&& G(F(o1[t]:bv[32] = {2}:bv[32])) "
			"&& G(F(o1[t]:bv[32] = {3}:bv[32])) "
			"&& G(F(o1[t]:bv[32] = {4}:bv[32])) "
			"&& G(F(o1[t]:bv[32] = {5}:bv[32])).");
		CHECK(verdict(s, false) == data_game_verdict::undecided);
		std::shared_ptr<data_game_strategy<node_t>> strategy;
		CHECK(verdict(s, true, &strategy) == data_game_verdict::realizable);
		CHECK(std::dynamic_pointer_cast<code_strategy<node_t>>(strategy)
			!= nullptr);
	}

	// A constant of 12 bits is read bit by bit, more than the 8 bits of the
	// first window, and so are two streams: o1 = c + i1 is kept for every
	// value of c.
	TEST_CASE("a 12-bit constant is read bit by bit"
		* doctest::skip(!ltlsynt_available()))
	{
		const auto s = solution_of("G(o1[t]:bv[12] "
			"= <:c>:bv[12] + i1[t]:bv[12]).");
		CHECK(verdict(s, false) == data_game_verdict::undecided);
		CHECK(verdict(s, true) == data_game_verdict::realizable);
	}

	// The product of two 32-bit values outgrows any table a memory limit of
	// 64 MB leaves: the codes built again reach that limit, which ends the
	// command, and never leave the game undecided.
	TEST_CASE("codes built again past the memory limit reach it"
		* doctest::skip(!ltlsynt_available()))
	{
		const auto s = solution_of("G(o1[t]:bv[32] * o2[t]:bv[32] "
			"= i1[t]:bv[32]).");
		limit_kind reached = limit_kind::none;
		try {
			set_for_now megabytes(memory_limit_param, 64);
			(void) verdict(s, true);
		} catch (const limit_reached& e) { reached = e.kind; }
		CHECK(reached == limit_kind::memory);
	}
#endif // TAU_PACK_HAS_BA_BV
}
