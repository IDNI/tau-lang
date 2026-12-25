// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The data game over formula regions, when the normalizer leaves a
// quantifier standing and the streams have several types of one owner that
// decides closed formulas over its types together: the game is played
// again on regions that keep their quantifiers, and decided by that owner,
// group by group when streams of other owners sit beside its own.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "ltl_aba.h"

#include <algorithm>
#include <map>

using namespace idni::tau_lang;

namespace {

// The skeleton and atoms of the LTL(ABA) pipeline for the formula @p fm.
ltl_aba_solution<node_t> solution_of(tref fm) {
	REQUIRE(fm != nullptr);
	ltl_aba_solution<node_t> partial;
	auto m = solve_ltl_aba<node_t>(fm, &partial);
	REQUIRE(m.has_value());
	ltl_aba_solution<node_t> s = m.value() ? *m.value() : partial;
	REQUIRE_FALSE(s.game_skeleton.empty());
	return s;
}

// The main formula of @p spec with the warm-up markers of its written
// lookbacks pinned (pin_written_warm_ups), normalized, as the realizability
// check reads it.
tref pinned_main(const std::string& spec) {
	tau_spec<node_t> sp;
	REQUIRE(sp.parse(spec));
	sp.keep_warm_ups();
	auto built = sp.get();
	REQUIRE(built.has_value());
	auto nso_rr = get_nso_rr<node_t>(built.value());
	REQUIRE(nso_rr.has_value());
	auto nf = api<node_t>::normalize_formula(nso_rr.value().main->get());
	REQUIRE(nf.has_value());
	return nf.value();
}

// The type of each stream the atoms of @p s read, by name.
std::map<std::string, size_t> stream_types(const ltl_aba_solution<node_t>& s) {
	std::map<std::string, size_t> types;
	for (const auto& [atom, _] : s.atoms)
		for (tref v : tree<node_t>::get(atom).select_top(
			is_child<node_t, tree<node_t>::io_var>))
				types[get_var_name<node_t>(v)] = find_ba_type<node_t>(v);
	return types;
}

// The verdict of the data game over formula regions on @p s: the game over
// codes is left undecided, so the formulas decide. With @p strategy, the
// caller asks for the strategy too.
//
// The table of the game over codes has one node. The environment of this
// test sets that (tests/unit/CMakeLists.txt), under each name the hook has
// had, so that no name of its variable is written here: a branch that
// renames the variable still compiles this file. The game over codes alone
// must then be undecided, which a hook no longer read would fail.
std::optional<data_game_verdict> on_formula_regions(
	const ltl_aba_solution<node_t>& s,
	std::shared_ptr<data_game_strategy<node_t>>* strategy = nullptr)
{
	auto codes = solve_data_game<node_t>(s.game_skeleton, s.atoms,
		s.input_props, s.output_props, false);
	REQUIRE(codes.has_value());
	REQUIRE(codes.value() == data_game_verdict::undecided);
	auto v = solve_data_game<node_t>(s.game_skeleton, s.atoms,
		s.input_props, s.output_props, true, strategy);
	REQUIRE(v.has_value());
	if (v.value() == data_game_verdict::undecided) return std::nullopt;
	return v.value();
}

std::optional<data_game_verdict> on_formula_regions(const std::string& spec) {
	return on_formula_regions(solution_of(spec_main(spec)));
}

// The node table of the codes set to @p nodes for the life of the object.
struct code_table {
	const size_t saved = data_game_test_max_nodes;
	explicit code_table(size_t nodes) { data_game_test_max_nodes = nodes; }
	~code_table() { data_game_test_max_nodes = saved; }
	code_table(const code_table&) = delete;
	code_table& operator=(const code_table&) = delete;
};

// The verdict of the game on @p s in a table of @p nodes: on the codes
// alone, or on the formula regions after them with @p formulas.
data_game_verdict in_table(const ltl_aba_solution<node_t>& s, size_t nodes,
	bool formulas,
	std::shared_ptr<data_game_strategy<node_t>>* strategy = nullptr)
{
	code_table table(nodes);
	auto v = solve_data_game<node_t>(s.game_skeleton, s.atoms,
		s.input_props, s.output_props, formulas, strategy);
	REQUIRE(v.has_value());
	return v.value();
}

// The fewest nodes of a table in which the codes alone decide @p s.
size_t fewest_deciding_nodes(const ltl_aba_solution<node_t>& s) {
	size_t open = 1, decided = 2;
	REQUIRE(in_table(s, open, false) == data_game_verdict::undecided);
	while (in_table(s, decided, false) == data_game_verdict::undecided) {
		open = decided;
		decided *= 2;
		REQUIRE(decided <= (size_t{1} << 20));
	}
	while (decided - open > 1) {
		const size_t mid = open + (decided - open) / 2;
		if (in_table(s, mid, false) == data_game_verdict::undecided)
			open = mid;
		else decided = mid;
	}
	return decided;
}

// The until of the cases below, over bv[1] and bv[2], and the same or
// i1 = 0 infinitely often.
const std::string until_spec = "G((o3[t]:bv[1] = 0) U "
	"(o2[t]:bv[2] < i1[t]:bv[2])).";
const std::string until_or_spec = "G((o3[t]:bv[1] = 0) U "
	"(o2[t]:bv[2] < i1[t]:bv[2])) || G(F(i1[t]:bv[2] = {0}:bv[2])).";

// The second one with the square of o2, which is 0 or 1 at two bits: the
// normalizer leaves `ex o2 (o2 * o2 < i1)` standing, where it eliminates
// `ex o2 (o2 < i1)` to `i1 != 0`.
const std::string until_square_or_spec = "G((o3[t]:bv[1] = 0) U "
	"(o2[t]:bv[2] * o2[t]:bv[2] < i1[t]:bv[2]))"
	" || G(F(i1[t]:bv[2] = {0}:bv[2])).";

// The two above with o3 of sbf: streams of two owners, no comparison
// reading both.
const std::string two_owner_until_spec = "G((o3[t]:sbf = 0) U "
	"(o2[t]:bv[2] < i1[t]:bv[2])).";
const std::string two_owner_until_or_spec = "G((o3[t]:sbf = 0) U "
	"(o2[t]:bv[2] < i1[t]:bv[2])) || G(F(i1[t]:bv[2] = {0}:bv[2])).";

// The until of the squares against an uninterpreted constant instead of
// i1: o2 = 0 keeps it at every step when c is not 0, and nothing does when
// c is 0. And one that also needs c < i1, which the environment, keeping i1
// at 0, never lets hold.
const std::string constant_until_spec = "G((o3[t]:bv[1] = 0) U "
	"(o2[t]:bv[2] * o2[t]:bv[2] < <:c>:bv[2])).";
const std::string constant_below_input_spec = "G((o3[t]:bv[1] = 0) U "
	"(o2[t]:bv[2] < <:c>:bv[2] && <:c>:bv[2] < i1[t]:bv[2])).";

// The truth of @p cond, a condition on the uninterpreted constants, with
// every constant replaced by @p value, decided by the owner of @p tid.
std::optional<bool> condition_at(tref cond, tref value, size_t tid) {
	using tau = tree<node_t>;
	subtree_map<node_t, tref> m;
	for (tref c : tau::get(cond).select_all([](tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::bf) && t.child_is(tau::variable)
			&& tau::get(tau::trim(n)).child_is(tau::uconst_name); }))
		m.emplace(c, value);
	REQUIRE_FALSE(m.empty());
	auto v = pack_decide_closed<node_t>(tid,
		rewriter::replace<node_t>(cond, m));
	REQUIRE(v.has_value());
	return v.value();
}

} // namespace

TEST_SUITE("data game: closed regions") {

	// The normalizer leaves `ex b (b < i1)` standing. The streams are of
	// bv[1] and bv[2], two types of bv, which decides closed formulas over
	// both at once. The environment keeps i1 at 0, so o2 < i1 never holds
	// and the until fails.
	TEST_CASE("two bv widths: an unrealizable game is decided"
		* doctest::skip(!ltlsynt_available()))
	{
		auto v = on_formula_regions(until_spec);
		REQUIRE(v.has_value());
		CHECK(v.value() == data_game_verdict::unrealizable);
	}

	// The same until, or i1 = 0 infinitely often. With o2 = 0 and o3 = 0
	// at every step, either i1 is 0 infinitely often, or from some step on
	// it is never 0 and o2 < i1 holds at every step.
	TEST_CASE("two bv widths: a realizable game is decided"
		* doctest::skip(!ltlsynt_available()))
	{
		auto v = on_formula_regions(until_or_spec);
		REQUIRE(v.has_value());
		CHECK(v.value() == data_game_verdict::realizable);
	}

	// Every stream the specification writes is of bv[2]. Its second clause
	// reads i1 two steps back and holds for every bv[2] value, so
	// normalization folds it away, and pin_written_warm_ups keeps its
	// warm-up in Tau's marker o__warmup, a stream of the Boolean carrier
	// type bv[1]. The marker is what makes the atoms read two types of bv;
	// the game is the unrealizable until of the first case.
	TEST_CASE("a lookback that folds away leaves the marker, and the game "
		"is decided" * doctest::skip(!ltlsynt_available()))
	{
		const auto s = solution_of(pinned_main("G((o3[t]:bv[2] = 0) U "
			"(o2[t]:bv[2] < i1[t]:bv[2])) && "
			"G(i1[t-2]:bv[2] <= {3}:bv[2])."));
		const auto types = stream_types(s);
		const auto marker = std::ranges::find_if(types, [](const auto& p) {
			return p.first.starts_with("o__warmup"); });
		REQUIRE(marker != types.end());
		REQUIRE(types.contains("i1"));
		CHECK(marker->second != types.at("i1"));
		// bv says that it decides a formula over several of its types
		CHECK(pack_type_decides_closed_across_types<node_t>(types.at("i1")));
		CHECK(closed_decision_type<node_t>(s.atoms).has_value());
		auto v = on_formula_regions(s);
		REQUIRE(v.has_value());
		CHECK(v.value() == data_game_verdict::unrealizable);
	}

	// The until of the first case with o3 of sbf: no one owner holds the
	// types of the streams, but no comparison reads two of them. The
	// regions keep their quantifiers, and each question is decided group
	// by group: the parts over bv by bv whole, those over sbf by the
	// normalizer. The environment keeps i1 at 0, so the game is lost.
	TEST_CASE("streams of two owners: an unrealizable game is decided "
		"group by group" * doctest::skip(!ltlsynt_available()))
	{
		const auto s = solution_of(spec_main(two_owner_until_spec));
		const auto types = stream_types(s);
		REQUIRE(types.contains("o3"));
		REQUIRE(types.contains("i1"));
		CHECK(pack_owner_index<node_t>(types.at("o3"))
			!= pack_owner_index<node_t>(types.at("i1")));
		CHECK(closed_decision_type<node_t>(s.atoms).has_value());
		auto v = on_formula_regions(s);
		REQUIRE(v.has_value());
		CHECK(v.value() == data_game_verdict::unrealizable);
	}

	// Control: the same or i1 = 0 infinitely often, won with o2 = 0 and
	// o3 = 0 at every step, as over bv alone.
	TEST_CASE("streams of two owners: a realizable game is decided group "
		"by group" * doctest::skip(!ltlsynt_available()))
	{
		auto v = on_formula_regions(two_owner_until_or_spec);
		REQUIRE(v.has_value());
		CHECK(v.value() == data_game_verdict::realizable);
	}

	// Regions decided group by group give no moves to play: a caller that
	// needs the strategy gets no win without one, and none played online.
	TEST_CASE("streams of two owners: a won game gives no closed strategy"
		* doctest::skip(!ltlsynt_available()))
	{
		const auto s = solution_of(spec_main(two_owner_until_or_spec));
		std::shared_ptr<data_game_strategy<node_t>> strategy;
		auto v = on_formula_regions(s, &strategy);
		if (v.has_value()) CHECK(strategy != nullptr);
		CHECK(dynamic_cast<closed_formula_strategy<node_t>*>(
			strategy.get()) == nullptr);
	}

	// The time variable in the offset of a stream has no owner, and is no
	// variable of the question: a bv question that reads a stream at two
	// steps is of the group of bv.
	TEST_CASE("a question reading a stream at two steps is of one group") {
		using tau = tree<node_t>;
		tref q = spec_main(
			"ex x:bv[2] (o2[t]:bv[2] < x && x < o2[t-1]:bv[2]).");
		REQUIRE(q != nullptr);
		const auto streams = tau::get(q).select_top(
			is_child<node_t, tau::io_var>);
		REQUIRE_FALSE(streams.empty());
		std::optional<closed_group> g;
		CHECK(one_closed_group<node_t>(q, &g));
		CHECK(g == closed_group_of<node_t>(
			find_ba_type<node_t>(streams.front())));
	}

	// For the same reason a bv quantifier over streams is one proposition
	// of the skeleton.
	TEST_CASE("a bv quantifier over streams is one proposition") {
		tref q = spec_main(
			"all x:bv[8] (o1[t]:bv[8] * x = i1[t]:bv[8] * x).");
		REQUIRE(q != nullptr);
		tref p = tree<node_t>::get(q).find_top(is_child_quantifier<node_t>);
		REQUIRE(p != nullptr);
		CHECK(is_closed_quantified_proposition<node_t>(p));
	}

	// The closed regions are bounded as the rest of the game, by the limits
	// of the command: past its deadline the game reaches the time limit.
	TEST_CASE("the closed regions end at the time limit of the command"
		* doctest::skip(!ltlsynt_available()))
	{
		const auto s = solution_of(spec_main(until_or_spec));
		limit_kind reached = limit_kind::none;
		{
			limits_scope command;
			limits().deadline = limits_state::clock::now()
				- std::chrono::seconds(1);
			try { (void) on_formula_regions(s); }
			catch (const limit_reached& e) { reached = e.kind; }
		}
		CHECK(reached == limit_kind::time);
	}

	// A region that keeps quantifiers is played online. A caller that
	// needs the strategy, as the execution of a specification does, gets
	// either one it can play or no verdict; asked for the verdict alone,
	// even where won games keep their strategies, the game is decided.
	TEST_CASE("a won game on closed regions gives a strategy or is not won "
		"for a caller that needs one" * doctest::skip(!ltlsynt_available()))
	{
		const auto s = solution_of(spec_main(until_or_spec));
		std::shared_ptr<data_game_strategy<node_t>> strategy;
		auto v = on_formula_regions(s, &strategy);
		CHECK((v.has_value() ? *v == data_game_verdict::realizable
			&& strategy != nullptr : strategy == nullptr));
		data_game_reuse_scope<node_t> scope;
		auto w = on_formula_regions(s);
		REQUIRE(w.has_value());
		CHECK(w.value() == data_game_verdict::realizable);
	}

	// The strategy of a game won on regions that keep their quantifiers is
	// played online: each step, a model of the closed question of its
	// moves, checked against them. The environment keeps i1 at 3, never 0,
	// so the until must hold, and at each step o2 * o2 < i1 or o3 = 0: any
	// other outputs fail it whatever the inputs that follow.
	TEST_CASE("a won game on closed bv regions is played step by step"
		* doctest::skip(!ltlsynt_available()))
	{
		using tau = tree<node_t>;
		const auto s = solution_of(spec_main(until_square_or_spec));
		const auto types = stream_types(s);
		REQUIRE(types.contains("i1"));
		REQUIRE(types.contains("o2"));
		REQUIRE(types.contains("o3"));
		REQUIRE(closed_decision_type<node_t>(s.atoms).has_value());
		std::shared_ptr<data_game_strategy<node_t>> strategy;
		auto v = on_formula_regions(s, &strategy);
		REQUIRE(v.has_value());
		CHECK(v.value() == data_game_verdict::realizable);
		REQUIRE(strategy != nullptr);
		CHECK(dynamic_cast<closed_formula_strategy<node_t>*>(
			strategy.get()) != nullptr);
		const size_t bv2 = types.at("i1");
		const htref three = tau::geth(build_bf_t_type<node_t>(bv2));
		const htref zero1 = tau::geth(build_bf_f_type<node_t>(
			types.at("o3")));
		std::map<std::pair<std::string, int_t>, htref> played;
		auto get = [&](const std::string& name, size_t tid, bool input,
			int_t t) -> tref
		{
			if (input) return name == "i1" ? three->get()
				: build_bf_f_type<node_t>(tid);
			auto it = played.find({ name, t });
			return it == played.end() ? nullptr : it->second->get();
		};
		auto solve = [&](tref fm, int_t) {
			return pack_solve<node_t, subtree_map<node_t, tref>>(bv2, fm);
		};
		// without a wish, and with one for o3 that asks o2 to keep the
		// until at every step; o2 = 2, whose square is 0, is wished after it
		using wish_list = std::vector<std::pair<std::string, tref>>;
		const htref one1 = tau::geth(build_bf_t_type<node_t>(
			types.at("o3")));
		const htref two = tau::geth(pack_value_constant<node_t>(bv2, 2));
		for (const wish_list& wishes : { wish_list{},
			wish_list{ { "o3", one1->get() }, { "o2", two->get() } } }) {
			played.clear();
			auto at = strategy->opening();
			for (int_t t = 0; t < 6; ++t) {
				auto out = strategy->step(at, get, t, solve, wishes);
				REQUIRE(out.has_value());
				tref o[2] = { nullptr, nullptr };
				for (const char* name : { "o2", "o3" }) {
					auto it = out.value().find(build_out_var_at_n<node_t>(
						name, t, types.at(name)));
					REQUIRE(it != out.value().end());
					played[{ name, t }] = tau::geth(it->second);
					o[name[1] == '2' ? 0 : 1] = it->second;
				}
				auto kept = normalize_non_temp<node_t>(tau::build_wff_or(
					tau::build_bf_lt(tau::build_bf_mul(o[0], o[0]),
						three->get()),
					tau::build_bf_eq(o[1], zero1->get())));
				REQUIRE(kept.has_value());
				REQUIRE(kept.value() != nullptr);
				CHECK(tau::get(kept.value()).equals_T());
				if (wishes.empty()) continue;
				CHECK(tau::subtree_equals(o[1], one1->get()));
				CHECK(tau::subtree_equals(o[0], two->get()));
			}
		}
	}

	// The codes decide the game in the fewest nodes they need. Exhaust
	// the table for the moves independently of whether the BDD can reuse
	// the nodes of the verdict. The normalizer leaves a quantifier standing, so
	// the moves are read on the regions that keep it, and the game comes
	// with the strategy of those regions.
	TEST_CASE("a game won on codes too small for its moves gives a strategy"
		* doctest::skip(!ltlsynt_available()))
	{
		const auto s = solution_of(spec_main(until_or_spec));
		const size_t nodes = fewest_deciding_nodes(s);
		struct exhaust_moves {
			bool saved = data_game_test_exhaust_moves;
			exhaust_moves() { data_game_test_exhaust_moves = true; }
			~exhaust_moves() { data_game_test_exhaust_moves = saved; }
		} exhaust;
		std::shared_ptr<data_game_strategy<node_t>> strategy;
		REQUIRE(in_table(s, nodes, false, &strategy)
			== data_game_verdict::realizable);
		REQUIRE(strategy == nullptr);
		CHECK(in_table(s, nodes, true, &strategy)
			== data_game_verdict::realizable);
		REQUIRE(strategy != nullptr);
		CHECK(dynamic_cast<code_strategy<node_t>*>(strategy.get())
			== nullptr);
	}

	// CONTROL: a table that holds the moves gives the strategy of the
	// codes, with or without the formula regions to follow.
	TEST_CASE("a game won on codes that hold its moves gives their strategy"
		* doctest::skip(!ltlsynt_available()))
	{
		const auto s = solution_of(spec_main(until_or_spec));
		for (bool formulas : { false, true }) {
			std::shared_ptr<data_game_strategy<node_t>> strategy;
			CHECK(in_table(s, size_t{1} << 20, formulas, &strategy)
				== data_game_verdict::realizable);
			CHECK(dynamic_cast<code_strategy<node_t>*>(strategy.get())
				!= nullptr);
		}
	}

	// An uninterpreted constant the atoms read is a stream of its type for
	// the closed regions, fixed before step 0 and moved by no step. The
	// normalizer leaves `ex o2 (o2 * o2 < c)` standing, as it leaves the one
	// over i1 above. The game is won for every c but 0, and so for some value:
	// realizable, with the condition on c the regions give.
	TEST_CASE("a constant is held rigid by the closed regions"
		* doctest::skip(!ltlsynt_available()))
	{
		const auto s = solution_of(spec_main(constant_until_spec));
		const auto types = stream_types(s);
		REQUIRE(types.contains("o2"));
		CHECK(closed_decision_type<node_t>(s.atoms).has_value());
		auto v = on_formula_regions(s);
		REQUIRE(v.has_value());
		CHECK(v.value() == data_game_verdict::realizable);
		htref cond;
		auto once = solve_data_game_once<node_t>(s.game_skeleton, s.atoms,
			s.input_props, s.output_props, true, nullptr, &cond);
		REQUIRE(once.has_value());
		CHECK(once.value() == data_game_verdict::realizable);
		REQUIRE(cond);
		const size_t bv2 = types.at("o2");
		CHECK(condition_at(cond->get(), build_bf_f_type<node_t>(bv2), bv2)
			== std::optional<bool>(false));
		CHECK(condition_at(cond->get(), build_bf_t_type<node_t>(bv2), bv2)
			== std::optional<bool>(true));
	}

	// Control: a constant the environment keeps the until away from for
	// every value. The game is lost, and its condition is F.
	TEST_CASE("a constant held rigid does not win a game lost for every "
		"value" * doctest::skip(!ltlsynt_available()))
	{
		const auto s = solution_of(spec_main(constant_below_input_spec));
		CHECK(closed_decision_type<node_t>(s.atoms).has_value());
		auto v = on_formula_regions(s);
		REQUIRE(v.has_value());
		CHECK(v.value() == data_game_verdict::unrealizable);
	}

	// A game won for some values of a constant has no strategy until the
	// values are chosen, as one decided on class codes that read a
	// constant: a caller that needs the strategy gets the verdict without
	// one, and a run plays the game with the chosen values in it.
	TEST_CASE("a game won for some values of a constant gives no strategy"
		* doctest::skip(!ltlsynt_available()))
	{
		const auto s = solution_of(spec_main(constant_until_spec));
		std::shared_ptr<data_game_strategy<node_t>> strategy;
		auto v = on_formula_regions(s, &strategy);
		REQUIRE(v.has_value());
		CHECK(v.value() == data_game_verdict::realizable);
		CHECK(strategy == nullptr);
	}

	// The environment's win on the regions that keep quantifiers needs no
	// move of the system: a caller that needs the strategy takes it, and the
	// game is decided for it as for a caller that asks for the verdict
	// alone. Execution then answers that the specification is unrealizable.
	TEST_CASE("an environment's win on closed regions decides the game for "
		"a caller that needs the strategy"
		* doctest::skip(!ltlsynt_available()))
	{
		const auto s = solution_of(spec_main(until_spec));
		std::shared_ptr<data_game_strategy<node_t>> strategy;
		auto v = on_formula_regions(s, &strategy);
		REQUIRE(v.has_value());
		CHECK(v.value() == data_game_verdict::unrealizable);
		CHECK(strategy == nullptr);
	}
}
