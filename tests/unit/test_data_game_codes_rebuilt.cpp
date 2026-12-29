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

// Reads what the moves of a strategy on codes leave to one output.
struct left_values : code_strategy<node_t> {
	static result<tref> of(code_strategy<node_t>& st, size_t i,
		const std::vector<std::vector<tref>>& window, size_t s, tref x)
	{
		return (st.*&left_values::values_left)(i, window, s, x);
	}
};

// What the moves of the game of @p spec leave to o1 next to i1, and to o2
// next to i1 and the value of o1, asked for each of @p values by its place:
// @p first and @p second say what is right. The spec has a goal, on an output
// that nothing ties to these. The game is asked as for a run: a program plays
// no cells of sets.
void leaves(const std::string& spec, const std::vector<std::string>& values,
	const std::function<bool(size_t, size_t)>& first,
	const std::function<bool(size_t, size_t, size_t)>& second)
{
	CAPTURE(spec);
	std::shared_ptr<data_game_strategy<node_t>> strategy;
	REQUIRE(verdict(solution_of((spec
		+ " && G (F (o9[t]:sbf = 1)).").c_str()), false, &strategy)
			== data_game_verdict::realizable);
	auto st = std::dynamic_pointer_cast<code_strategy<node_t>>(strategy);
	REQUIRE(st != nullptr);
	const size_t i1 = st->index.at("i1"), o1 = st->index.at("o1"),
		o2 = st->index.at("o2");
	std::vector<htref> of;
	for (const auto& x : values) {
		of.push_back(tree<node_t>::geth(parse_bf_or_fail(x)));
		REQUIRE(of.back()->get() != nullptr);
	}
	std::vector<std::vector<tref>> window(st->streams.size(),
		std::vector<tref>(st->depth + 1, nullptr));
	size_t vertices = 0;
	for (size_t i = 0; i < st->v.size(); ++i) if (st->v[i].picks == 1) {
		auto left = [&](size_t s, size_t c) {
			auto f = left_values::of(*st, i, window, s, of[c]->get());
			REQUIRE(f.has_value());
			auto n = normalize_non_temp<node_t>(f.value());
			REQUIRE(n.has_value());
			REQUIRE((tree<node_t>::get(n.value()).equals_T()
				|| tree<node_t>::get(n.value()).equals_F()));
			return tree<node_t>::get(n.value()).equals_T();
		};
		++vertices;
		for (size_t a = 0; a < of.size(); ++a) {
			window[i1][0] = of[a]->get();
			for (size_t b = 0; b < of.size(); ++b) {
				CAPTURE(values[a]);
				CAPTURE(values[b]);
				CHECK(left(o1, b) == first(a, b));
				if (!first(a, b)) continue;
				window[o1][0] = of[b]->get();
				for (size_t c = 0; c < of.size(); ++c) {
					CAPTURE(values[c]);
					CHECK(left(o2, c) == second(a, b, c));
				}
				window[o1][0] = nullptr;
			}
		}
	}
	CHECK(vertices > 0);
}

} // namespace

#ifdef TAU_PACK_HAS_BA_BV
TEST_SUITE("data game: a machine must win on its own arena") {

	// Either bit is possible. Always playing 1 meets the goal.
	// A winning machine gives the moves of the game, including its view.
	TEST_CASE("an independent letter still needs winning moves"
		* doctest::skip(!ltlsynt_available()))
	{
		const scoped_value route(ltl_fixpoint_route_param, false);
		const tref fm = spec_main("G F (o1[t]:bv[1] = 1).");
		REQUIRE(fm);
		std::shared_ptr<data_game_strategy<node_t>> strategy;
		auto full = ltl_to_safety_formula_full<node_t>(fm, &strategy, true);
		REQUIRE(full.has_value());
		REQUIRE(strategy);
		REQUIRE(strategy->view);
		CHECK(strategy->view->data_game);
	}

	// Supply a different parsed reply to the same synthesis question.
	// The first step always has a move, but its target has none, so neither
	// its moves nor its encoding are a program. This refutes only the
	// machine: playing 1 forever wins, and the game of the formula finds
	// that, where the caller has a place for the moves.
	TEST_CASE("an independent machine stuck after one step is no program"
		* doctest::skip(!ltlsynt_available()))
	{
		const scoped_value route(ltl_fixpoint_route_param, false);
		const scoped_value restore(last_hoa_parse, std::nullopt);
		const tref fm = spec_main("G F (o1[t]:bv[1] = 1).");
		REQUIRE(fm);
		auto solved = solve_ltl_aba<node_t>(fm, nullptr);
		REQUIRE(solved.has_value());
		REQUIRE(solved.value());
		REQUIRE(last_hoa_parse);
		auto& aut = last_hoa_parse->aut;
		aut.num_states = 2;
		aut.initial_state = 0;
		aut.edges = { { hoa_edge{ "t", 1 } }, {} };
		aut.state_accepting = { false, false };
		for (bool moves : { true, false }) {
			CAPTURE(moves);
			std::shared_ptr<data_game_strategy<node_t>> strategy;
			bool lost = false;
			auto full = ltl_to_safety_formula_full<node_t>(fm,
				moves ? &strategy : nullptr, true, &lost);
			REQUIRE(full.has_value());
			REQUIRE(last_hoa_parse);
			REQUIRE(last_hoa_parse->aut.num_states == 2);
			CHECK(bool(strategy) == moves);
			if (strategy && strategy->view)
				CHECK(std::ranges::none_of(strategy->view->aut.edges,
					[](const auto& es) { return es.empty(); }));
			CHECK_FALSE(full.value().first);
			CHECK_FALSE(full.value().second);
			CHECK_FALSE(lost);
		}
	}
}
#endif // TAU_PACK_HAS_BA_BV

TEST_SUITE("data game: what the moves leave to one output") {

	// one of them alone does not show that the other finds no value: o1 may
	// not take the last value, since o2 is above it
	TEST_CASE("two outputs above each other"
		* doctest::skip(!ltlsynt_available()))
	{
#ifdef TAU_PACK_HAS_BA_BV
		std::vector<std::string> numbers;
		for (int n = 0; n < 8; ++n)
			numbers.push_back("{" + std::to_string(n) + "}:bv[3]");
		leaves("G (i1[t]:bv[3] < {6}:bv[3] -> (o1[t]:bv[3] > i1[t]:bv[3] "
			"&& o2[t]:bv[3] > o1[t]:bv[3]))", numbers,
			[](size_t a, size_t b) { return a >= 6 || (b > a && b < 7); },
			[](size_t a, size_t b, size_t c) { return a >= 6 || c > b; });
#endif
#ifdef TAU_PACK_HAS_BA_QLT
		leaves("G (i1[t]:qlt < {3}:qlt -> (o1[t]:qlt > i1[t]:qlt "
			"&& o2[t]:qlt > o1[t]:qlt && o2[t]:qlt < {3}:qlt))",
			{ "{0}:qlt", "{1}:qlt", "{2}:qlt", "{3}:qlt", "{4}:qlt" },
			[](size_t a, size_t b) { return a >= 3 || (b > a && b < 3); },
			[](size_t a, size_t b, size_t c) {
				return a >= 3 || (c > b && c < 3); });
#endif
	}

	// over sets a value between 0 and 1 is left where 0 and 1 are not
	TEST_CASE("two sets that part a third"
		* doctest::skip(!ltlsynt_available()))
	{
		const std::vector<std::string> sets{ "0:sbf", "1:sbf", "{a}:sbf",
			"{a'}:sbf", "{a & b}:sbf", "{a & b'}:sbf" };
		// the cells ab, ab', a' each set holds
		const std::vector<int> has{ 0, 7, 3, 4, 1, 2 };
		leaves("G (o1[t]:sbf | o2[t]:sbf = i1[t]:sbf "
			"&& o1[t]:sbf & o2[t]:sbf = 0 "
			"&& (i1[t]:sbf != 0 -> o1[t]:sbf != 0 && o2[t]:sbf != 0))", sets,
			[&](size_t a, size_t b) {
				return !has[a] ? !has[b] : has[b] && (has[b] & ~has[a]) == 0
					&& has[b] != has[a]; },
			[&](size_t a, size_t b, size_t c) {
				return has[c] == (has[a] & ~has[b]); });
	}

	TEST_CASE("three values that differ" * doctest::skip(!ltlsynt_available()))
	{
		leaves("G (o1[t]:sbf != i1[t]:sbf && o2[t]:sbf != i1[t]:sbf "
			"&& o2[t]:sbf != o1[t]:sbf && o1[t]:sbf != 0)",
			{ "0:sbf", "1:sbf", "{a}:sbf", "{b}:sbf" },
			[](size_t a, size_t b) { return b != a && b != 0; },
			[](size_t a, size_t b, size_t c) { return c != a && c != b; });
	}
}

TEST_SUITE("data game: the codes built again") {

	// A limit may end the command. Even when it leaves less than a full
	// first table would take, the route and the last try keep their sizes.
	TEST_CASE("a memory limit chooses neither the code table nor its memo") {
		const set_for_now nodes(data_game_test_max_nodes, 0);
		const data_game_work_scope work(0);
		for (size_t mb : { 0u, 64u, 500u }) {
			CAPTURE(mb);
			const set_for_now megabytes(memory_limit_param, mb);
			limits_scope command;
			REQUIRE(limits_memory() == (uint64_t{mb} << 20));
			for (bool route : { true, false }) {
				CAPTURE(route);
				const auto size = data_game_bdd_caps(route);
				CHECK(size.nodes == (route ? 1u << 23 : 0u));
				CHECK(size.memo == (1u << 25));
			}
		}
	}

#ifdef TAU_PACK_HAS_BA_BV
	TEST_CASE("an independent part decides a closed edge label in either order") {
		const set_for_now seconds(bv_solve_timeout, 1);
		const std::string product = "(ex a:bv[128], b:bv[128] (a * b = "
			"{170141183460469231731687303715884105727}:bv[128] && "
			"(a >> {64}:bv[128]) = 0 && (b >> {64}:bv[128]) = 0))";
		// x = 1 refutes the conjunction. Choosing y = x witnesses
		// the disjunction. Both proofs fit on the bits of two words.
		for (bool all : { true, false }) for (bool first : { true, false }) {
			CAPTURE(all);
			CAPTURE(first);
			const std::string easy = all
				? "(all x:bv[1] ex y:bv[1] (y = x && y = 0))"
				: "(all x:bv[1] ex y:bv[1] y = x)";
			const tref f = spec_main((first ? product : easy)
				+ (all ? " && " : " || ") + (first ? easy : product) + ".");
			REQUIRE(f);
			limits_scope command;
			time_budget_handled budget;
			data_arena<node_t> arena;
			code_window window;
			code_regions<node_t> codes(arena, window, 0, 0, true);
			const auto before = cvc5_solvers_created.load();
			const auto value = codes.eval(f);
			CHECK_FALSE(budget.ran_out());
			CHECK(value == (all ? data_bdd::F : data_bdd::T));
			CHECK(cvc5_solvers_created.load() == before);
		}
	}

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
		{
			// A required answer is already missing. Even a winning
			// strategy here cannot give this command a verdict.
			time_budget_handled budget;
			note_time_budget_exhausted("earlier");
			CHECK(verdict(s, false) == data_game_verdict::undecided);
			CHECK(time_budget_exhausted() == "earlier");
		}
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
	// The same over bv[32], which has no cells: the values are only compared
	// with constants, so their width does not matter, and the first window reads
	// their bits. The codes built again decide the game too.
	TEST_CASE("five comparisons of one 32-bit stream are decided at once"
		* doctest::skip(!ltlsynt_available()))
	{
		const auto s = solution_of("G(F(o1[t]:bv[32] = {1}:bv[32])) "
			"&& G(F(o1[t]:bv[32] = {2}:bv[32])) "
			"&& G(F(o1[t]:bv[32] = {3}:bv[32])) "
			"&& G(F(o1[t]:bv[32] = {4}:bv[32])) "
			"&& G(F(o1[t]:bv[32] = {5}:bv[32])).");
		CHECK(verdict(s, false) == data_game_verdict::realizable);
		std::shared_ptr<data_game_strategy<node_t>> strategy;
		CHECK(verdict(s, true, &strategy) == data_game_verdict::realizable);
		CHECK(std::dynamic_pointer_cast<code_strategy<node_t>>(strategy)
			!= nullptr);
	}

	// Values of 40 bits that are compared with each other for equality and with
	// constants for their order have codes in the first window. Compared with each
	// other for their order they have none there: such a value can go through all
	// that its type has, one a step.
	TEST_CASE("wide values that lie between constants have codes at once"
		* doctest::skip(!ltlsynt_available()))
	{
		const std::string ranges = "(o1[t]:bv[40] = i1[t]:bv[40] "
			"|| o1[t]:bv[40] > {1000}:bv[40] "
			"&& o1[t]:bv[40] <= {2000}:bv[40])";
		const std::string apart = " && G(i1[t]:bv[40] >= {3000}:bv[40] "
			"-> o1[t]:bv[40] != i1[t]:bv[40])";
		CHECK(verdict(solution_of(("G" + ranges + apart + ".").c_str()),
			false) == data_game_verdict::realizable);
		CHECK(verdict(solution_of(("G" + ranges + apart
			+ " && G(F(o1[t]:bv[40] > {2000}:bv[40])).").c_str()), false)
				== data_game_verdict::unrealizable);
		CHECK(verdict(solution_of("G(o1[t]:bv[40] > i1[t]:bv[40])."), false)
			== data_game_verdict::undecided);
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

	// The product of two 32-bit values needs more than 64 MB. Growing the
	// table reaches the actual limit, which ends the command.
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

#ifdef TAU_PACK_HAS_BA_SBF
TEST_SUITE("data game: what the report counts") {

	// Alternation wins. In the middle question only the verdict fits in
	// the table. Count the moves that the program gets, once per question.
	TEST_CASE("the report names the regions that supplied the moves") {
		const scoped_value direct(ltl_fixpoint_route_param, true);
		const scoped_value enabled(data_game_test_no_formulas, false);
		const set_for_now nodes(data_game_test_max_nodes, 1u << 16);
		const tref fm = spec_main(
			"(G F (o1[t]:sbf = 0)) && (G F (o1[t]:sbf = 1)).");
		REQUIRE(fm);
		for (bool formulas : { false, true, false }) {
			CAPTURE(formulas);
			const scoped_value fill(data_game_test_exhaust_moves, formulas);
			std::shared_ptr<data_game_strategy<node_t>> strategy;
			auto full = ltl_to_safety_formula_full<node_t>(fm, &strategy, true);
			REQUIRE(full.has_value());
			REQUIRE(strategy);
			CHECK((dynamic_cast<formula_strategy<node_t>*>(strategy.get())
				!= nullptr) == formulas);
			size_t codes = 0, regions = 0, own = 0;
			const auto& rep = full.report();
			for (const auto& n : rep.nodes()) if (n.tag == code::info_count) {
				const auto name = rep.str(n.key);
				const size_t count = static_cast<size_t>(n.value);
				if (name == "ltl_moves_codes") codes += count;
				if (name == "ltl_moves_formulas") regions += count;
				if (name == "ltl_game_own") own += count;
			}
			CHECK(codes == (formulas ? 0u : 1u));
			CHECK(regions == (formulas ? 1u : 0u));
			CHECK(own == 1);
		}
	}
}
#endif // TAU_PACK_HAS_BA_SBF
