// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// ltl_aba_data_game.tmpl.h - The synthesis game of the skeleton played on the data

#ifndef __IDNI__TAU__LTL_ABA_DATA_GAME_TMPL_H__
#define __IDNI__TAU__LTL_ABA_DATA_GAME_TMPL_H__

#include "early_time.h"
#include "fixpoint_reduction.h"
#include "heuristics/normalize_arith.h"
#include "independent_parts.h"
#include "partition_refinement.h"
#include "union_find.h"
#include "value_parameters.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "ltl_aba"

namespace idni::tau_lang {

// solver.tmpl.h
template <NodeType node>
std::weak_ordering atomless_value_order(const typename node::constant& a,
	const typename node::constant& b);

// ── The data game ────────────────────────────────────────────────────────────
//
// `ltlsynt --print-game-hoa` gives the parity game of the plain skeleton, or
// the direct fixpoint route builds one from the formula
// (fixpoint_reduction.h): an environment vertex reads the input props, a
// system vertex the output props,
// and the edges of each vertex cover every valuation of its props. Here that
// game is played on the data instead of on the props. A vertex's region is a
// set of values of the last L steps of every stream (L = the deepest lookback
// of the atoms) and, at a system vertex, of the inputs of the current step:
// the environment picks the inputs of a step after the history is fixed, the
// system then picks the outputs, and the atoms of an edge label are
// evaluated on those values. A prop that is no atom (a step counter bit, a
// step guard, a past tester) is the system's to set, so it is quantified
// away inside each cube of a label.
//
// Regions are computed with Zielonka's algorithm, every attractor a fixpoint
// of the controllable predecessor. A predecessor quantifies the choosing
// player's current values: ex for the player it attracts for, all for the
// other one, whose moves out of the subgame do not count. A valuation no
// edge admits ends the play: the one to move loses, which two sink
// vertices of the right parity model. A game on runs (run_product.h) has no
// such sinks: where the system has no move, the vertex has an even priority.
// The initial region is read at the values already played. Without a given
// window the steps before step 0 are played like any other step to reach it
// (data_quantifier::reached_before_start).
//
// code_regions represents a region by a BDD when the window admits
// finite codes (code_window). formula_regions uses a formula instead.
// A quantifier the normalizer leaves standing there can leave the game
// undecided.
//
// Only a nonempty difference grows an attractor. See
// docs/design/temporal_decisions.md for termination and the choice of regions.

using game_atoms = std::vector<std::pair<tref, std::string>>;
enum class data_game_verdict { realizable, unrealizable, undecided };

// While a move is being chosen, an update can ask for steps which the
// strategy itself never reads. The interpreter supplies them on demand.
// The reader returns a literal on the update's own clock, or null when
// the run has no value for a read.
template <NodeType node>
inline thread_local const std::function<tref(tref)>* update_at_step = nullptr;

// A revision borrows the same reader that starts the winning strategy.
// Inner questions (in particular the meaning of a value of type tau) start
// on their own clock.
template <NodeType node>
struct data_game_start_scope {
	using reader = std::function<std::optional<std::vector<std::vector<tref>>>(
		const data_game_strategy<node>&)>;
	static inline thread_local const reader* current = nullptr;
	const reader read;
	const scoped_value<const reader*> in_force{ current, &read };
	explicit data_game_start_scope(reader f) : read(std::move(f)) {}
	static const reader* given() {
		return ltl_played_from_later_step ? current : nullptr;
	}
};

// One assignment of the slots before the first move. Formulas substitute
// it directly. The codes of the same equalities name its region.
template <NodeType node>
struct data_game_start {
	subtree_map<node, tref> values;
	tref matches = nullptr;

	tref at(tref f) const { return rewriter::replace<node>(f, values); }
	static std::optional<data_game_start> of(
		const game_atoms& atoms);
};

// The arena: the game vertices, two sinks and a vertex per coloured target.
// A label is a formula over the atoms of one step. Who moves (`mover`) and what
// the move chooses (`picks`) are independent: where a run is searched for
// (run_product.h), the system picks the inputs too.
template <NodeType node>
struct data_arena {
	enum class chooser { none, inputs, outputs };
	struct edge { tref label; size_t dst; bool shift; };
	struct vertex {
		int mover = 0;        // 0 environment, 1 system
		int priority = 0;     // max parity, odd favours the system
		chooser picks = chooser::none;
		std::vector<edge> edges;
	};
	std::vector<vertex> v;
	size_t init = 0;
	// Steps played in a row from the first one: a play that stands at an
	// environment vertex of `plays` moves at each of them as the vertex it
	// names, whose one edge leads to the system vertex after it. After the
	// last layer, and elsewhere, a vertex plays itself.
	struct layer {
		int steps = 0;
		std::map<size_t, size_t> plays;
	};
	std::vector<layer> layers;
	// with layers: the vertices no layer matters to any more
	std::vector<bool> steady;
	// the rules the game is made of, where a strategy is to read which outputs they
	// name together (read_compared_points); without them it is one rule
	trefs rules;
	const data_game_start<node>* start = nullptr;
	// Whether a play can stay at vertex `i` with no step taken, as at the two
	// vertices where a player has lost.
	bool rests(size_t i) const {
		return std::ranges::any_of(v[i].edges, [i](const auto& e) {
			return e.dst == i && !e.shift; });
	}
};

// The start of the message of the internal error build_data_arena gives.
static constexpr std::string_view data_arena_invariant_message =
	"the game of ltlsynt breaks an invariant of its output: ";

// Whether `rep` fails only because the games ltlsynt gave are no arena
// (build_data_arena): every error of it is such an invariant error. A
// caller that can decide without the data game reads this as the old
// undecided result; any other error (ltlsynt missing, a time limit) stays
// an error.
static inline bool data_game_gave_no_arena(const report& rep) {
	bool found = false;
	const auto& nodes = rep.nodes();
	for (const auto& n : nodes) {
		if (!diag::is_error(n.tag)) continue;
		if (n.tag != code::internal_error
			|| !rep.str(n.key).starts_with(data_arena_invariant_message))
				return false;
		found = true;
	}
	return found;
}

// Builds the arena of `game` over `atoms`. A game that breaks an invariant
// of the games ltlsynt prints (a parity acceptance, a start at an
// environment vertex, env and sys moves that alternate, labels that read
// the propositions of their player) is no arena: the result is an internal error
// that names the invariant and the vertices it fails at.
template <NodeType node>
static result<void> build_data_arena(data_arena<node>& a,
	const synth_game& game,
	const game_atoms& atoms)
{
	using tau = tree<node>;
	using arena = data_arena<node>;
	using chooser = typename arena::chooser;
	result<void> bad;
	auto fail = [&](const std::string& why) -> result<void> {
		return bad.with_error(code::internal_error,
			std::string(data_arena_invariant_message) + why);
	};
	if (game.num_states == 0)
		return fail("it has no vertex");
	if (!game.acc_known)
		return fail("its acceptance is not a parity condition");
	if (game.multi_colored)
		return fail("its acceptance is not a parity condition for any "
			"order of its colours");
	if (game.player.size() != game.num_states)
		return fail("it gives a player to " + std::to_string(game.player.size())
			+ " vertices of " + std::to_string(game.num_states));
	if (game.init >= game.num_states)
		return fail("its initial vertex " + std::to_string(game.init)
			+ " is not one of its " + std::to_string(game.num_states)
			+ " vertices");
	if (game.player[game.init] != 0)
		return fail("its initial vertex " + std::to_string(game.init)
			+ " is not an environment vertex");
	const std::vector<tref> atom_of = ap_atoms(game.aps, atoms);
	// Colours sit two above the priority of a run that sees none.
	const int uncolored = game.acc_accepts_uncolored ? 1 : 0;
	auto prio = [&](int color, int priority) {
		return color < 0 ? uncolored : priority + 2;
	};
	const size_t n = game.num_states;
	const size_t sys_sink = n, env_sink = n + 1;
	// one vertex per coloured target: it reads its target's region
	std::map<std::pair<size_t, int>, size_t> colored;
	a.v.resize(n + 2);
	a.init = game.init;
	a.v[sys_sink] = { 0, 1, chooser::none, { { tau::_T(), sys_sink, false } } };
	a.v[env_sink] = { 0, 0, chooser::none, { { tau::_T(), env_sink, false } } };
	for (size_t q = 0; q < n; ++q) {
		const int side = game.player[q] == 1 ? 1 : 0;
		a.v[q].mover = side;
		a.v[q].priority = prio(game.state_color[q], game.state_priority[q]);
		a.v[q].picks = side ? chooser::outputs : chooser::inputs;
		const bool shift = side == 1;
		tref covered = tau::_F();
		for (size_t j = 0; j < game.trans[q].size(); ++j) {
			const auto& [guard, next, color] = game.trans[q][j];
			const std::string move = "the move from "
				+ std::string(side ? "sys" : "env") + " vertex "
				+ std::to_string(q) + " to vertex " + std::to_string(next);
			if (next >= n)
				return fail(move + " leads to no vertex of the " +
					std::to_string(n) + " it has");
			// The step shift assumes env and sys alternate; a move to a
			// vertex of the same player would read a step before step 0.
			if ((game.player[next] == 1 ? 1 : 0) == side)
				return fail("env and sys do not alternate: " + move
					+ ", both of the " + (side ? "sys" : "env")
					+ " player");
			const auto parsed = hoa_label::read(guard);
			if (!parsed)
				return fail(move + " has a label that cannot be read: "
					+ truncate_for_message(guard));
			tref label = tau::_F();
			std::string wrong;
			hoa_label::for_each_cube(*parsed, [&](const hoa_label::cube& c) {
				tref conj = tau::_T();
				for (const auto& [ap, pos] : c) {
					// a label reads the props of its player only; one
					// that stands in a contradiction alone is not read
					if (ap >= atom_of.size() || ap >= game.controllable.size())
						wrong = std::to_string(ap) + " of the "
							+ std::to_string(std::min(atom_of.size(),
								game.controllable.size()))
							+ " it declares";
					else if (game.controllable[ap] != (side == 1))
						wrong = std::to_string(ap) + ", which the "
							+ (side ? "env" : "sys") + " player owns";
					if (!wrong.empty()) return false;
					if (tref atom = atom_of[ap]) conj = tau::build_wff_and(
						conj, pos ? atom : tau::build_wff_neg(atom));
				}
				label = tau::build_wff_or(label, conj);
				return true;
			});
			if (!wrong.empty()) return fail(move
				+ " has a label that reads the proposition " + wrong);
			label = shift_io_vars<node>(label, 0);
			covered = tau::build_wff_or(covered, label);
			size_t dst = next;
			const int ep = game.edge_priority[q][j];
			if (color >= 0 && ep >= 0) {
				auto [it, fresh] = colored.emplace(
					std::pair{ next, ep }, a.v.size());
				if (fresh) a.v.push_back({ 0, prio(color, ep),
					chooser::none, { { tau::_T(), next, false } } });
				dst = it->second;
			}
			a.v[q].edges.push_back({ label, dst, shift });
		}
		a.v[q].edges.push_back({ tau::build_wff_neg(covered),
			side ? env_sink : sys_sink, shift });
	}
	return bad.with_value();
}

// `f` with each uninterpreted constant it reads bound by a quantifier, ex
// when `exists` and all otherwise. The constants are bound in the order of
// their printed form, each by a variable of its type.
template <NodeType node>
tref close_over_constants(tref f, bool exists) {
	using tau = tree<node>;
	std::vector<std::pair<std::string, tref>> named;
	for (tref c : names_of<node>(f)) named.emplace_back(
		tau::get(tau::trim(c)).to_str(), tau::trim(c));
	std::ranges::stable_sort(named, {},
		&std::pair<std::string, tref>::first);
	subtree_map<node, tref> m;
	trefs vars;
	for (size_t i = 0; i < named.size(); ++i) {
		tref v = tau::build_variable("_c" + std::to_string(i),
			find_ba_type<node>(named[i].second));
		m.emplace(named[i].second, v);
		vars.push_back(v);
	}
	tref body = rewriter::replace<node>(f, m);
	if (vars.empty()) return body;
	return exists ? tau::build_wff_ex_many(vars, body)
		: tau::build_wff_all_many(vars, body);
}

// The group of a closed decision that a variable of type `tid` falls in:
// the owner of the type, and the type too when the owner does not decide a
// formula over several of its types at once. nullopt for a type no owner
// holds.
using closed_group = std::pair<size_t, size_t>;
template <NodeType node>
static std::optional<closed_group> closed_group_of(size_t tid) {
	const auto o = pack_owner_index<node>(tid);
	if (!o) return std::nullopt;
	return closed_group{ *o,
		pack_type_decides_closed_across_types<node>(tid) ? 0 : tid + 1 };
}

// Whether every variable of `f`, bound or free, is of one group; `g` then
// takes it, nullopt when `f` has no variable. The time variable in the
// offset of a stream is no variable of the formula: it has no owner.
template <NodeType node>
static bool one_closed_group(tref f,
	std::optional<closed_group>* g = nullptr)
{
	using tau = tree<node>;
	std::optional<closed_group> one;
	for (tref v : tau::get(f).select_top(is<node, tau::variable>)) {
		const auto x = closed_group_of<node>(find_ba_type<node>(v));
		if (!x || (one && *one != *x)) return false;
		one = x;
	}
	if (g) *g = one;
	return true;
}

// With `to_the_end` the decision loop goes on with what normalization leaves open.
template <NodeType node>
static std::optional<bool> normalized_truth(tref f, auto& rep, bool to_the_end = false)
{
	using tau = tree<node>;
	auto n = to_the_end ? decision_loop::verdict<node>(f) : normalize_non_temp<node>(f);
	std::optional<bool> out;
	if (n.has_value() && n.value()) {
		if (tau::get(n.value()).equals_T()) out = true;
		else if (tau::get(n.value()).equals_F()) out = false;
	}
	rep.append(std::move(n).report());
	return out;
}

// A connected region can still use several owners, for instance
// ex x ((A(x) || B) && (C(x) || D)). Distribute only across a mixed
// member that reads x. The dual for all exchanges the two junctions.
// The result is a Boolean combination of single-group questions. Its
// truth, including any independent parts, is decided by ANTI_PRENEX.
template <NodeType node>
static tref separate_groups(tref f) {
	using tau = tree<node>;
	using namespace anti_prenexing;
	check_limits();
	if (one_closed_group<node>(f)) return f;
	if (is_child<node>(f, tau::wff_and) || is_child<node>(f, tau::wff_or)) {
		trefs cs = members<node>(f);
		for (tref& c : cs) if (!(c = separate_groups<node>(c))) return nullptr;
		return is_child<node>(f, tau::wff_and)
			? tau::build_wff_and(cs) : tau::build_wff_or(cs);
	}
	if (!is_child_quantifier<node>(f)) return nullptr;
	const tref body = separate_groups<node>(binder_body<node>(f));
	if (!body) return nullptr;
	const block x{ tau::trim_right_sibling(binder_var<node>(f)) };
	const bool ex = is_child<node>(f, tau::wff_ex);
	const auto over = ex ? tau::wff_or : tau::wff_and;
	auto join = [ex](const trefs& cs) {
		return ex ? tau::build_wff_and(cs) : tau::build_wff_or(cs); };
	auto bind = [&](auto&& self, tref m) -> tref {
		check_limits();
		if (!fv_meets<node>(m, x)) return m;
		if (one_closed_group<node>(m))
			return rewrap<node>(m, x, binder_kind<node>(f));
		trefs rest, reads;
		tref fork = nullptr;
		for (tref c : get_leaves<node>(m, ex ? tau::wff_and : tau::wff_or)) {
			if (!fv_meets<node>(c, x)) rest.push_back(c);
			else if (!fork && !one_closed_group<node>(c)) fork = c;
			else reads.push_back(c);
		}
		if (!fork) rest.push_back(rewrap<node>(join(reads), x, binder_kind<node>(f)));
		else {
			if (!is_child<node>(fork, over)) return nullptr;
			trefs branches;
			const tref common = join(reads);
			for (tref c : members<node>(fork)) {
				tref v = self(self, join({ common, c }));
				if (!v) return nullptr;
				branches.push_back(v);
			}
			rest.push_back(ex ? tau::build_wff_or(branches) : tau::build_wff_and(branches));
		}
		return join(rest);
	};
	return bind(bind, body);
}

// The truth of the closed question `q`, nullopt when undecided. With `owned`
// the owner of the region's type is asked first, for each connected part
// whole: a game asks hundreds of different questions, and eliminating in each
// would ask the owner about every clause. In a bounded pass, with
// `quick_left`, each part takes one of the questions left and little work.
// Normalization holds the same fold and eliminates: it comes first for other
// questions, and here for what the owner leaves open. The decision loop is last, and
// can take long: only with `to_the_end`, where nothing else answers any more.
template <NodeType node>
static std::optional<bool> region_truth(tref q, report& rep,
	bool owned = false, size_t* quick_left = nullptr, bool to_the_end = true)
{
	using tau = tree<node>;
	using namespace anti_prenexing;
	if (quick_left) to_the_end = false;
	if (!q || !get_free_vars<node>(q).empty()) return std::nullopt;
	if (!owned) {
		const bool one = one_closed_group<node>(q);
		const auto v = normalized_truth<node>(q, rep, one && to_the_end);
		if (one || v || rep.has_error() || !time_budget_exhausted().empty()) return v;
	}
	if (!one_closed_group<node>(q)) {
		const tref apart = separate_groups<node>(
			to_nnf<node>(canonicalise_binder_ids<node>(q)));
		if (!apart) return to_the_end ? normalized_truth<node>(q, rep, true)
			: std::nullopt;
		q = apart;
		if (!owned) return normalized_truth<node>(q, rep, to_the_end);
	}
	report why;
	const auto ask_part = [&](tref c) {
		const auto tid = anti_prenex_detail::closed_owner<node>(c);
		if (!tid || (quick_left && !*quick_left)) return c;
		if (quick_left) --*quick_left;
		auto v = pack_decide_closed<node>(tid, c, quick_left
			? closed_decision::quick : closed_decision::plain);
		if (!v.has_value()) why.append(std::move(v).report());
		else if (v.value()) return *v.value() ? tau::_T() : tau::_F();
		return c;
	};
	const tref v = anti_prenex_detail::fold_closed<node>(
		in_independent_parts<node>(canonicalise_binder_ids<node>(q)), ask_part);
	if (tau::get(v).equals_T()) return true;
	if (tau::get(v).equals_F()) return false;
	std::optional<bool> out;
	if (!quick_left && time_budget_exhausted().empty())
		out = normalized_truth<node>(q, rep, to_the_end);
	// A failed owner matters only where normalization leaves the question open.
	if (!out) rep.append(std::move(why));
	return out;
}

// The comparisons `v[t] < v[t-1]` and `v[t] > v[t-1]` of the streams v of a
// wide modular type that an edge label reads at two steps: a quantity
// that a play may only lower or only raise, and so not for ever
// (data_game_solver::attractor).
template <NodeType node>
trefs falling_comparisons(const data_arena<node>& a) {
	using tau = tree<node>;
	std::map<std::string, std::pair<tref, bool>> read;
	subtree_set<node> seen;
	for (const auto& x : a.v) for (const auto& e : x.edges)
		for (tref c : tau::get(e.label).select_top(is_aba_comparison<node>)) {
			if (!seen.insert(c).second) continue;
			std::map<std::string, int_t> first;
			for (tref v : tau::get(c).select_top(is_child<node, tau::io_var>))
				if (!is_io_initial<node>(v)
					&& pack_modular_width<node>(find_ba_type<node>(v)) > 4)
				{
					const auto& name = get_var_name<node>(v);
					auto& [slot, changes] = read[name];
					slot = v;
					const int_t k = get_io_var_shift<node>(v);
					if (first.try_emplace(name, k).first->second != k) changes = true;
				}
		}
	trefs out;
	for (const auto& [name, x] : read) {
		const auto& [v, changes] = x;
		if (!changes) continue;
		const size_t type = find_ba_type<node>(v);
		const bool in = is_input_stream<node>(v);
		tref now = in ? tau::build_in_var_at_t(build_var_name<node>(name), type)
			: tau::build_out_var_at_t(build_var_name<node>(name), type);
		tref before = shift_io_vars<node>(now, -1);
		out.push_back(tau::build_bf_lt(now, before));
		out.push_back(tau::build_bf_gt(now, before));
	}
	return out;
}

// Regions as formulas over the io_vars of the window.
//
// With `closed_type`, a type whose owner decides closed formulas over it
// whatever their quantifier prefix (pack_decide_closed)
// (closed_decision_type), a region keeps its quantifiers and is never
// normalized: its emptiness is the truth of its existential closure, and
// the steps before step 0 are decided the same way. Every question such
// regions ask is one such decision, whose missing answer fails the
// regions: by that owner whole when the question reads its group alone,
// and group by group (separate_groups) when it reads others. An
// uninterpreted constant the atoms read stays free in every such region,
// as a stream whose value is chosen before step 0 and that no step moves
// or quantifies: a position is a window and a value of the constants, and
// those closures close over the constants too. The steps before step 0
// then reach the initial region for the values of `won_for`.
//
// A region is written twice. A step whose edges fix the next value of a
// stream, as `o1[t] = o1[t-1] * {0.5}:f32` does, asks `ex v (v = e && R(v))`:
// that is R(e), and `all v (v = e -> R(v))` is too. With e put in (`asked`)
// the solver of the type computes the value; with v bound (`shown`) it
// searches for it, through one more multiplier with each pass. The questions
// of the game read `asked`. The moves of a run read `shown`: a step may leave
// an output free, the value the solver then gives depends on the text it
// reads, and that text does not depend on what the game asks. The two are one
// formula where no edge fixes a value.
template <NodeType node>
struct formula_regions {
	using tau = tree<node>;
	struct region {
		tref asked = nullptr, shown = nullptr;
		bool at_step = false;
		bool one() const { return asked == shown; }
		bool operator==(const region& x) const {
			return asked == x.asked; }
		bool operator<(const region& x) const { return asked < x.asked; }
	};
	using arena = data_arena<node>;
	const arena& a;
	// When the game on arbitrary inputs was too strong, leave the
	// original comparisons in the moves for formula_strategy::at_step.
	bool keep_moves = false;
	bool failed = false;
	data_quantifier<node> dq;
	// Reports of the checks that answer through `failed`; merged by the caller.
	report rep;
	std::map<tref, tref> normal;
	// the closed regions known to hold no position, or some
	std::map<tref, bool> no_position;
	std::optional<size_t> closed_type;
	// With `closed_type`, how many questions may still be asked in a turn, each
	// of them quick (closed_decision::quick); without a value all are asked to
	// their end.
	std::optional<size_t> quick_left;
	// What the owner of the type and normalization leave open goes on to the
	// decision loop (region_truth); `open` says that a question stayed so.
	bool to_the_end = false, open = false;
	// The nodes the largest term of an edge may have with the values put in,
	// each use of a shared term counted: a value read twice doubles with each
	// pass. Past it the next value is bound.
	static constexpr size_t most_term_nodes = 4096;
	// With `closed_type`, once reached() has read a region that reads
	// uninterpreted constants: the condition on them under which the steps
	// before step 0 reach it, a formula over the constants alone.
	tref won_for = nullptr;
	// The regions count their own work for a turn (solve_data_game):
	// the size of each formula given to an elimination or an emptiness
	// check, and of each result, a shared part once for each place it stands
	// in, as the disjunctive forms the eliminations work on write it. It is
	// counted once per formula, so a turn that goes on where the last one
	// ended does not pay again, and it reads neither a clock nor a memo of
	// the session: the same game counts the same work everywhere. Past
	// `most` the regions fail with `over` set. A formula that quantifiers of
	// two values are written out in counts after each of them. The check comes
	// before an elimination, never inside one, so one elimination runs to its
	// end; a formula that would exceed the budget by its size alone is not
	// begun.
	//
	// The work counted so far, the most of it, and whether that ended the
	// regions; without a bound nothing is counted.
	size_t work = 0, most = SIZE_MAX;
	bool over = false;
	std::set<tref> counted; // by charge_once()

	// `closed`: the type whose closed formulas decide the regions (see
	// above); nullopt to normalize every region instead.
	explicit formula_regions(const arena& ar,
		std::optional<size_t> closed = std::nullopt)
		: a(ar), closed_type(closed) {}

	// Counts `f`; false, failing the regions, past `most`.
	bool charge(tref f) {
		if (most == SIZE_MAX) return true;
		for (trefs todo{ f }; !todo.empty() && work <= most; ++work) {
			tref x = todo.back();
			todo.pop_back();
			for (tref c : tau::get(x).children()) todo.push_back(c);
		}
		if (work > most) failed = over = true;
		return !over;
	}
	// The same for a formula that comes again when a turn goes on.
	bool charge_once(tref f) {
		return most == SIZE_MAX || !counted.insert(f).second || charge(f);
	}
	// Goes on after a turn, or begins the first one, with the bound `bound`.
	void resume(size_t bound) {
		most = bound;
		failed = over = false;
	}
	void unbounded() {
		resume(SIZE_MAX);
		quick_left.reset();
	}

	// A failed attempt at an early win can leave the ordinary rounds
	// open. Resetting that failure cannot restore an answer already
	// missing at the command boundary.
	bool stopped() {
		if (!time_budget_exhausted().empty()) failed = true;
		return failed;
	}

	// `f` with its quantifiers eliminated, cached in `normal`; `f` itself
	// with `closed_type`. `F` once the regions failed, and `F`, failing
	// them, when the elimination fails.
	tref norm(tref f) {
		if (stopped()) return tau::_F();
		check_limits();
		const auto& t = tau::get(f);
		if (t.equals_T() || t.equals_F()) return f;
		if (auto it = normal.find(f); it != normal.end()) return it->second;
		if (closed_type) return f;
		if (!charge(f)) return tau::_F();
		tref n = dq.eliminate(f);
		rep.append(std::move(dq.rep));
		dq.rep.clear();
		if (!n) { failed = true; return tau::_F(); }
		normal.emplace(f, n);
		return charge(n) ? n : tau::_F();
	}

	// `var`, a stream read at the current step, bound in `body` under the
	// number of its binder: a region that keeps its quantifiers is read one
	// step later by the predecessor, which moves every stream it names, and
	// a bound one must stay where it is.
	tref bind(tref var, tref body, bool exists) {
		return exists ? tau::build_wff_ex(var, body)
			: tau::build_wff_all(var, body);
	}

	std::optional<bool> decide(tref q) {
		const auto v = region_truth<node>(q, rep, closed_type.has_value(),
			quick_left ? &*quick_left : nullptr, to_the_end);
		open = open || !v;
		return v;
	}
	// `op` on both texts of its regions, once where they are one. A
	// recorded move keeps its comparisons when restricted to a region
	// or joined to the moves of another round.
	template <typename Op>
	region both(const region& x, const region& y, Op&& op, bool question = false) {
		if (!question && (x.at_step || y.at_step)) {
			const use_hooks_guard<node> keep(false);
			const tref f = op(x.shown, y.shown);
			return { f, f, true };
		}
		auto combine = [&](tref a, tref b) {
			const tref f = op(a, b);
			return !question && (f == a || f == b) ? f : norm(f);
		};
		tref asked = combine(x.asked, y.asked);
		return { asked, x.one() && y.one() ? asked : combine(x.shown, y.shown) };
	}

	// The region operations data_game_solver calls: every position, none,
	// intersection, union and difference, each result normalized.
	region top() { return { tau::_T(), tau::_T() }; }
	region bottom() { return { tau::_F(), tau::_F() }; }
	region conj(const region& a, const region& b) {
		return both(a, b, [](tref x, tref y) -> tref {
			if (tau::get(x).equals_T() || tau::subtree_equals(x, y))
				return y;
			if (tau::get(y).equals_T()) return x;
			return tau::build_wff_and(x, y);
		});
	}
	region disj(const region& a, const region& b) {
		return both(a, b, [](tref x, tref y) -> tref {
			if (tau::get(x).equals_F() || tau::subtree_equals(x, y))
				return y;
			if (tau::get(y).equals_F()) return x;
			return tau::build_wff_or(x, y);
		});
	}
	region minus(const region& a, const region& b) {
		// Differences are questions about regions, even when comparing
		// moves for an early stop (same_region).
		return both(a, b, [](tref x, tref y) {
			return tau::build_wff_and(x, tau::build_wff_neg(y)); }, true);
	}

	// Whether region `f` holds no position. An undecided check fails the
	// regions and answers true.
	bool empty(const region& x) {
		if (stopped()) return true;
		const tref f = x.asked;
		const auto& t = tau::get(f);
		if (t.equals_F()) return true;
		if (t.equals_T()) return false;
		check_limits();
		if (closed_type) {
			if (auto it = no_position.find(f); it != no_position.end())
				return it->second;
			tref q = close_over_constants<node>(f, true);
			for (tref v : tau::get(q).get_free_vars())
				q = tau::build_wff_ex(v, q, false);
			auto sat = decide(q);
			if (!sat) { failed = true; return true; }
			no_position.emplace(f, !*sat);
			return !*sat;
		}
		if (qlt_order_conj_unsat<node>(f)) return true;
		if (!charge_once(f)) return true;
		// an undecided check is no emptiness: the game fails instead
		auto sat = is_non_temp_nso_satisfiable<node>(f);
		if (!sat.has_value()) {
			failed = true;
			rep.append(std::move(sat).report());
			return true;
		}
		bool empty = !sat.value();
		rep.append(std::move(sat).report());
		return empty;
	}
	// Whether the steps before step 0 can reach region `x` of the initial
	// vertex (data_quantifier::reached_before_start); nullopt when
	// undecided.
	std::optional<bool> reached(const region& x) {
		if (stopped()) return std::nullopt;
		// the condition won_for is shown
		tref f = reads_constant<node>(x.asked) ? x.shown : x.asked;
		if (a.start) f = a.start->at(f);
		if (!closed_type) {
			auto v = dq.reached_before_start(f);
			rep.append(std::move(dq.rep));
			dq.rep.clear();
			return v;
		}
		tref q = dq.before_start(f, true);
		rep.append(std::move(dq.rep));
		dq.rep.clear();
		if (!q) return std::nullopt;
		if (!reads_constant<node>(q)) return decide(q);
		// The streams before step 0 are bound in q; under fresh names the
		// condition reads no stream.
		const fresh_name_scope<node> names({ q });
		subtree_map<node, tref> fresh;
		for (tref v : tau::get(q).select_top(is_child<node, tau::io_var>))
			if (!fresh.contains(v)) fresh.emplace(v,
				tau::build_variable(find_ba_type<node>(v)));
		won_for = rewriter::replace<node>(q, fresh);
		return decide(close_over_constants<node>(q, true));
	}
	// The target of an edge, including a fall into C. No quantity falls
	// at a sink where no further step is taken.
	tref target(const typename arena::edge& e, tref to, tref region::* text,
		const std::vector<region>* C, const region& falls)
	{
		if (e.shift) to = shift_io_vars<node>(to, 1);
		if (!C) return to;
		tref c = (*C)[e.dst].*text;
		if (e.shift) c = tau::build_wff_and(falls.*text, shift_io_vars<node>(c, 1));
		else if (a.rests(e.dst)) c = tau::_F();
		return tau::build_wff_or(to, c);
	}

	region move(size_t i, size_t j, const std::vector<region>& Y,
		const std::vector<region>* C = nullptr,
		const region& falls = { nullptr, nullptr })
	{
		const auto& e = a.v[i].edges[j];
		auto of = [&](tref region::* text) {
			return tau::build_wff_and(e.label,
				target(e, Y[e.dst].*text, text, C, falls));
		};
		if (keep_moves && !closed_type) {
			const use_hooks_guard<node> keep(false);
			const tref f = of(&region::shown);
			return { f, f, true };
		}
		tref asked = norm(of(&region::asked));
		return { asked, Y[e.dst].one()
			&& (!C || ((*C)[e.dst].one() && falls.one()))
				? asked : norm(of(&region::shown)) };
	}

	// The nodes of the largest term of `f`, each use of a shared one counted,
	// or more than `most_term_nodes`.
	static size_t largest_term(tref f) {
		subtree_map<node, size_t> size;
		size_t largest = 0;
		auto count = [&](tref x) {
			const auto& t = tau::get(x);
			size_t s = 1;
			for (tref c : t.children()) {
				auto it = size.find(c);
				s = std::min(most_term_nodes + 1,
					s + (it == size.end() ? 1 : it->second));
			}
			size.insert_or_assign(x, s);
			if (t.is(tau::bf)) largest = std::max(largest, s);
			return true;
		};
		post_order<node>(f).search_unique(count);
		return largest;
	}

	// The condition of an edge with `label` on the next region `to`: `label
	// && to`, or `label -> to` where the other player picks. A stream of
	// `picked`, read at the current step, that the label gives a value, as in
	// `o1[t] = e` with no o1[t] in e, is that value in both, and is no longer
	// read.
	tref along(tref label, tref to, const trefs& picked, bool mine) {
		auto edge = [mine](tref l, tref r) {
			return mine ? tau::build_wff_and(l, r)
				: tau::build_wff_or(tau::build_wff_neg(l), r); };
		tref f = edge(label, to);
		if (!closed_type || picked.empty()) return f;
		auto is_picked = [&](tref v) {
			return std::ranges::any_of(picked, [&](tref w) {
				return tau::subtree_equals(w, v); }); };
		// the variable a side of an equation is, alone
		auto alone = [&](tref side) -> tref {
			const auto& t = tau::get(side);
			return t.is(tau::bf) && t.child_is(tau::variable)
				&& is_picked(t.first()) ? t.first() : nullptr;
		};
		for (bool put = true; put; ) {
			put = false;
			trefs parts, todo{ label };
			while (!todo.empty()) {
				const auto& t = tau::get(todo.back());
				tref x = todo.back();
				todo.pop_back();
				if (t.is(tau::wff) && t.child_is(tau::wff_and)) {
					todo.push_back(t[0].second());
					todo.push_back(t[0].first());
				} else parts.push_back(tau::trim_right_sibling(x));
			}
			for (size_t k = 0; k < parts.size() && !put; ++k) {
				const auto& t = tau::get(parts[k]);
				if (!t.is(tau::wff) || !t.child_is(tau::bf_eq)) continue;
				for (size_t s = 0; s < 2 && !put; ++s) {
					tref v = alone(t[0].child(s));
					tref e = tau::trim_right_sibling(t[0].child(1 - s));
					if (!v || tau::get(e).find_top([&](tref x) {
						return tau::subtree_equals(x, v); })) continue;
					const subtree_map<node, tref> value{
						{ v, tau::trim(e) } };
					tref rest = tau::_T();
					for (size_t m = 0; m < parts.size(); ++m)
						if (m != k) rest = tau::build_wff_and(rest,
							parts[m]);
					rest = rewriter::replace<node>(rest, value);
					tref next = rewriter::replace<node>(to, value);
					tref g = edge(rest, next);
					if (largest_term(g) > most_term_nodes) continue;
					label = rest, to = next, f = g, put = true;
				}
			}
		}
		return f;
	}
	// What a step may meet that no play meets for ever (falling_comparisons).
	std::vector<region> falling() {
		std::vector<region> found;
		for (tref f : falling_comparisons<node>(a))
			found.push_back({ f, f });
		return found;
	}

	// The controllable predecessor of `Y` at vertex `i` for player `p`:
	// the positions from which some edge (at p's vertex) or every edge (at
	// the other player's) leads into `Y`, a move of the other player out of
	// the subgame `G` not counting. The values the vertex picks are
	// quantified: ex at p's vertex, all at the other's. With `fixed`, the
	// values the edges fix are put in first (along). With `C` too, those from
	// which it leads into `Y`, or into `C` where the step meets `falls`.
	tref pre_text(int p, size_t i, const std::vector<region>& Y,
		const std::vector<region>& G, tref region::* text, bool fixed,
		const std::vector<region>* C, const region& falls)
	{
		const auto& x = a.v[i];
		const bool mine = x.mover == p;
		auto picks = [&](tref f) -> trefs {
			if (x.picks == arena::chooser::none) return {};
			auto [ins, outs] = data_quantifier<node>::current_vars(f);
			return x.picks == arena::chooser::inputs ? ins : outs;
		};
		tref body = mine ? tau::_F() : tau::_T();
		for (const auto& e : x.edges) {
			tref tgt = mine ? Y[e.dst].*text : tau::build_wff_or(
				Y[e.dst].*text, tau::build_wff_neg(G[e.dst].*text));
			tgt = target(e, tgt, text, C, falls);
			tref step = along(e.label, tgt,
				fixed ? picks(e.label) : trefs{}, mine);
			body = mine ? tau::build_wff_or(body, step)
				: tau::build_wff_and(body, step);
		}
		trefs vars = picks(body);
		if (!closed_type) {
			// A stream with two values is read at both in the parts that
			// read it. So those go first, by how many comparisons they
			// stand in: each copy of a part copies the streams still in it.
			subtree_map<node, size_t> uses;
			for (tref c : tau::get(body).select_top(is_atomic_fm<node>))
				for (tref v : tau::get(c).select_top(is_child<node, tau::io_var>))
					++uses[v];
			auto place = [&](tref v) { return dq.is_two_element(v)
				? uses[v] : std::numeric_limits<size_t>::max(); };
			std::ranges::stable_sort(vars, {}, place);
		}
		bool first = true;
		for (tref var : vars) {
			// each value of a two-element type taken out doubles the text;
			// norm() counts the last one
			if (!closed_type && !first && !charge_once(body))
				return tau::_F();
			first = false;
			body = closed_type ? bind(var, body, mine)
				: dq.quantify(var, body, mine);
		}
		return norm(body);
	}
	region pre(int p, size_t i, const std::vector<region>& Y,
		const std::vector<region>& G, const std::vector<region>* C = nullptr,
		const region& falls = { nullptr, nullptr })
	{
		if (!closed_type) {
			tref f = pre_text(p, i, Y, G, &region::shown, false, C, falls);
			return { f, f };
		}
		return { pre_text(p, i, Y, G, &region::asked, true, C, falls),
			pre_text(p, i, Y, G, &region::shown, false, C, falls) };
	}
};

// A slot is one value of a stream at one step back. Its code must
// decide every comparison of the slot and leave exactly the choices
// possible beside the values already played.
//
// make_code_window collects the comparisons per type (type_use). Their
// demands decide which distinctions the game must keep.
//
//   * Two elements take one bit. A modular word takes its own bits when
//     the operations can run as circuits. A small word also has a table.
//   * Equality needs numbers only. Reserve the names the comparisons
//     know, then enough fresh numbers for a window (codes_realized).
//     With complements, number pairs instead. Pair zero is {0, 1} and
//     the high bit selects the other member of each pair.
//   * A table lists either every element (finite_elements) or every
//     possible answer to the comparisons of one slot (class_code).
//     The latter works even for a large domain with few relevant cuts.
//     A class may require a condition on constants chosen once per play.
//   * Dense orders have no distinguished endpoints. Two bits per related
//     pair of points say less, equal or greater. For sets that comparisons
//     can split, set_codes records which cells of the group are nonempty.
//     Both describe a group directly, with no bits per slot.
//
// layout keeps related streams together, the same bit of their values
// in one row and the steps of each stream adjacent within it. This
// keeps equality small even when many streams retain their values. Where
// a rule moves bits to other places, a row has those that meet (bit_rows).
// Quantified words share the rows of their atom and lose their bits
// inside it. Rigid conditions survive every shift and move.
//
// A new table needs rows and their tests. Other representations must
// also tell code_regions how to read a label and code_strategy how to
// encode a window, decode a move and describe it to mealy_builder.
// A group representation needs its legal moves and shift as well.
struct code_window {
	// Number terms by first occurrence, comparing their content as the
	// same constant can be read from several parts of a formula.
	template <NodeType node>
	static size_t term_index(const std::vector<htref>& terms, tref x) {
		for (size_t i = 0; i < terms.size(); ++i)
			if (tree<node>::subtree_equals(terms[i]->get(), x)) return i;
		return terms.size();
	}

	// Each row gives either a value or a predicate on class_var. A small
	// modular stream also has a table in case a circuit misses a comparison.
	struct value_table {
		std::vector<htref> rows;
		htref class_var{};
		std::vector<htref> shapes;
		std::vector<std::vector<bool>> holds; // per class, which shapes hold
		// Empty if all classes are unconditional, otherwise one index
		// per row with SIZE_MAX for an unconditional class.
		std::vector<size_t> condition;

		// The shortest code (at least one bit) has at most twice as many
		// patterns as rows. Spare patterns start again at the first row.
		size_t row(size_t c) const {
			return c < rows.size() ? c : c - rows.size();
		}
		// A comparison has the same shape at every step back.
		template <NodeType node>
		tref shape(tref f, tref slot) const {
			return rewriter::replace<node>(f, subtree_map<node, tref>{
				{ slot, tree<node>::trim(class_var->get()) } });
		}
		template <NodeType node>
		tref at(tref f, tref x) const {
			return rewriter::replace<node>(f, subtree_map<node, tref>{
				{ tree<node>::trim(class_var->get()), tree<node>::trim(x) } });
		}
		template <NodeType node>
		tref test(size_t c, tref x) const {
			tref e = rows[row(c)]->get();
			return class_var ? at<node>(e, x) : tree<node>::build_bf_eq(x, e);
		}
	};
	struct stream {
		std::string name;
		bool input = false;
		bool two = false;       // a two-element type, one bit
		uint8_t comparisons = 0; // equalities on this output at t, up to two
		size_t complement_bit = 0; // high bit of an orbit, zero for singletons
		value_table table;
		size_t modular = 0;     // the width of a modular type, see above
		bool order = false;     // read through the order relations
		size_t width = 1;
		size_t tid = 0;
		size_t reach = 0;       // the deepest step back it is read at
		size_t set = SIZE_MAX;  // its group in code_window::sets
		// the first stream of its group (see above), and the variables of the
		// bits of its values (code_window::var), per bit those of each step back
		size_t group = 0;
		std::vector<uint32_t> vars;
		// Points and sets have group variables instead of a code per slot.
		bool individual() const { return !order && set == SIZE_MAX; }
		// A code with a meaning independent of the other slots.
		bool finite() const {
			return two || modular || !table.rows.empty();
		}
		bool numbered() const { return individual() && !finite(); }
		bool blasted() const { return modular && table.rows.empty(); }
		static size_t bits_for(size_t count) {
			return count <= 2 ? 1 : static_cast<size_t>(std::bit_width(count - 1));
		}
		// Only for codes small enough to enumerate. A word can fill size_t.
		size_t patterns() const { return size_t{1} << width; }
		size_t pair_of(size_t c) const { return c & ~complement_bit; }
		size_t code_for_name(size_t n) const {
			if (!complement_bit) return n;
			return n == 1 ? complement_bit : 0;
		}
		// A named value is copied only as written, never by complementing
		// another slot. An unnamed pair can be read from either member.
		bool can_copy(size_t c, size_t other, bool fixed) const {
			return c == other || (!fixed && pair_of(c) == pair_of(other));
		}
	};
	// A point of the order relations: a slot (stream s, step back k) or a
	// constant.
	struct point {
		size_t s = SIZE_MAX, k = 0, tid = 0;
		htref constant;
		bool slot() const { return s != SIZE_MAX; }
	};
	// A group of sets. Its constants cut 1 into atoms; the values `cells` numbers
	// are the few that tell these apart, bit i of the number of an atom saying
	// whether it lies inside value i, and then its slots (stream, step back).
	struct set_group {
		// the constants that comparisons name, bf nodes, each with the atoms in it
		std::vector<std::pair<htref, std::vector<bool>>> named;
		// by their numbers, none for a number that is left over
		std::vector<htref> atoms;
		size_t constants = 0;
		std::vector<std::pair<size_t, size_t>> slots;
		set_cells cells;
		// the number of the value of a slot
		size_t value(size_t s, size_t k) const {
			return constants + static_cast<size_t>(
				std::ranges::find(slots, std::pair{ s, k })
				- slots.begin());
		}
	};
	// The variable of a quantifier over a modular type inside an atom, see
	// above: its bits, with the variables `vars`, stand in the rows of the group of
	// `stream`, a stream its atom reads.
	struct bound_value {
		htref var;
		size_t width = 0, stream = 0;
		std::vector<uint32_t> vars{};
	};
	std::vector<stream> streams;
	std::vector<bound_value> bound;
	std::vector<set_group> sets;
	std::map<std::string, size_t> index;

	template <NodeType node>
	size_t stream_of(tref v) const { return index.at(get_var_name<node>(v)); }
	// per equality-only type, the points of codes 0, 1, 2, ..., the ones
	// the atoms name after the first two and in the type's order
	std::map<size_t, std::vector<htref>> named;
	// Where the step only copies sets, their names stand for the texts
	// copied. No decision about the programs in a text is needed.
	size_t copy_type = SIZE_MAX;
	// The types and those of their constants 0 and 1 that an equality of the atoms
	// names. The others are values like any other to the game.
	std::set<std::pair<size_t, size_t>> compared;
	size_t depth = 0;
	// Per group of streams, by its first one, the greatest number that divides the
	// distance of any two steps some atom reads together. With o1[t], o1[t-24] and
	// o1[t-48] that is 24: the steps of a day are 24 chains of their own, and each
	// stands together (layout).
	std::map<size_t, size_t> apart;
	// Whether the rows go from the highest bit to the lowest: the sum
	// of two floating-point values is small only when their exponents, the
	// high bits, are known before the digits they line up.
	bool highest_first = false;
	// The bits (stream, bit) that stand side by side.
	using bit_row = std::vector<std::pair<size_t, size_t>>;
	// Per group whose rows are not the bits 0, 1, 2, ... its rows (bit_rows).
	std::map<size_t, std::vector<bit_row>> rows;
	// Whether a stream is a bit the game remembers what is asked in
	bool remembers_bits = false;
	std::vector<point> points;
	// per constant point, the groups with a stream compared with it
	std::map<size_t, std::set<size_t>> met_by;
	// per code variable, its slot (stream, step back)
	std::vector<std::pair<size_t, size_t>> slot_of;
	// the first variable (lt) of the relation of an ordered pair of
	// points; eq follows it
	std::map<std::pair<size_t, size_t>, uint32_t> rel;
	// per relation variable pair, its points
	std::vector<std::pair<size_t, size_t>> rel_points;
	// the order of two constants, -1, 0 or 1
	std::map<std::pair<size_t, size_t>, int> fixed;
	std::vector<uint32_t> shift;
	// whether a class code reads an uninterpreted constant, and the
	// conditions of its classes, formulas over the constants alone: the
	// class of condition i exists exactly when it holds, which the rigid
	// variable cond_var(i) stands for (class_code)
	bool constants = false;
	std::vector<htref> conditions;
	// per uninterpreted constant a comparison over modular streams reads
	// (its bf node), the conditions of its bits, least significant first
	std::vector<std::pair<htref, std::vector<size_t>>> constant_bits;

	// Classes, comparisons and bits of constants share rigid variables.
	template <NodeType node>
	size_t condition(tref e) {
		const size_t i = term_index<node>(conditions, e);
		if (i == conditions.size()) conditions.push_back(tree<node>::geth(e));
		return i;
	}

	// The order of the variables also decides the printed condition, so it is
	// the same in every session (docs/design/same_answer.md).
	template <NodeType node>
	void order_conditions() {
		if (conditions.size() < 2) return;
		std::vector<size_t> order(conditions.size()), rank(conditions.size());
		std::iota(order.begin(), order.end(), size_t{0});
		std::ranges::sort(order, [&](size_t i, size_t j) {
			return tree<node>::subtree_less(conditions[i]->get(), conditions[j]->get()); });
		std::vector<htref> sorted;
		sorted.reserve(order.size());
		for (size_t i : order) {
			rank[i] = sorted.size();
			sorted.push_back(std::move(conditions[i]));
		}
		conditions = std::move(sorted);
		for (auto& x : streams)
			for (size_t& c : x.table.condition) if (c != SIZE_MAX) c = rank[c];
		for (auto& [_, bits] : constant_bits)
			for (size_t& c : bits) c = rank[c];
	}

	// The number of codes of type `tid`, no orbit codes, that stand for one
	// value each.
	size_t named_count(size_t tid) const {
		auto it = named.find(tid);
		return it == named.end() ? 2 : it->second.size();
	}
	// Pair zero holds both 0 and 1. Singletons reserve one code per name.
	size_t first_free(const stream& x) const {
		return x.complement_bit ? 1 : named_count(x.tid);
	}
	size_t name_of(const stream& x, size_t c) const {
		if (x.two) return c;
		if (x.pair_of(c) >= first_free(x)) return SIZE_MAX;
		return x.complement_bit ? size_t{c != 0} : c;
	}
	// The value of the code `c` below named_count(tid).
	template <NodeType node>
	tref named_value(size_t tid, size_t c) const {
		auto it = named.find(tid);
		return it != named.end() ? it->second[c]->get()
			: c ? build_bf_t_type<node>(tid) : build_bf_f_type<node>(tid);
	}
	// The code of the constant `x` of the equality-only type `tid`.
	template <NodeType node>
	std::optional<int> named_code(size_t tid, tref x) const {
		auto it = named.find(tid);
		if (it == named.end()) return std::nullopt;
		const size_t c = term_index<node>(it->second, x);
		if (c < it->second.size()) return (int)c;
		return std::nullopt;
	}

	// Ties the streams `ss`: their groups become one, named by its first
	// stream.
	void tie(const std::vector<size_t>& ss) {
		for (size_t s : ss) {
			const size_t a = streams[s].group, b = streams[ss[0]].group;
			if (a == b) continue;
			for (auto& x : streams)
				if (x.group == std::max(a, b)) x.group = std::min(a, b);
		}
	}
	// The variable of bit b of stream s at step t-k.
	uint32_t var(size_t s, size_t k, size_t b) const {
		return streams[s].vars[b * (depth + 1) + k];
	}
	// The place in `bound` of the variable `v` of a quantifier in an atom that
	// reads the group `g`; SIZE_MAX when it has no bits.
	template <NodeType node>
	size_t bound_at(size_t g, tref v) const {
		for (size_t i = 0; i < bound.size(); ++i)
			if (streams[bound[i].stream].group == g
				&& tree<node>::subtree_equals(bound[i].var->get(), v))
					return i;
		return SIZE_MAX;
	}
	// The variable of bit b of the bound variable at place i.
	uint32_t bound_var(size_t i, size_t b) const { return bound[i].vars[b]; }
	// The stream and the step back of a code bit variable; none of a bit of a
	// bound variable, which no region reads.
	std::pair<size_t, size_t> slot(uint32_t x) const {
		return slot_of[x];
	}
	// The number of code bit variables; the relation variables follow.
	uint32_t code_vars() const { return (uint32_t)slot_of.size(); }
	// The first variable of the cells of the sets; they follow the
	// relations.
	uint32_t cell_vars() const {
		return code_vars() + (uint32_t)(2 * rel_points.size());
	}
	uint64_t cell_count() const {
		uint64_t n = 0;
		for (const auto& g : sets) n += g.cells.size();
		return n;
	}
	// The variable of condition i; the conditions follow the cells.
	uint32_t cond_var(size_t i) const {
		return cell_vars() + (uint32_t)(cell_count() + i);
	}
	// All variables: the code bits, then `lt` and `eq` per relation, then
	// the cells, then the conditions.
	uint32_t vars() const { return cond_var(conditions.size()); }
	// Whether some group relates points p and q: two slots of one group, or
	// a slot and a constant its group is compared with. A slot further back
	// than its stream is read has no point (slot_point gives SIZE_MAX), so
	// nothing is related to it, and it takes any value.
	bool in_one_group(size_t p, size_t q) const {
		if (p >= points.size() || q >= points.size()) return false;
		if (!points[p].slot()) std::swap(p, q);
		if (p == q || !points[p].slot()) return false;
		const size_t g = streams[points[p].s].group;
		if (points[q].slot()) return streams[points[q].s].group == g;
		auto it = met_by.find(q);
		return it != met_by.end() && it->second.contains(g);
	}
	// Counting and laying out the relations must visit exactly the same pairs.
	void each_relation(auto&& visit) const {
		for (size_t p = 0; p < points.size(); ++p)
			for (size_t q = p + 1; q < points.size(); ++q)
				if (in_one_group(p, q)) visit(p, q);
	}
	// The number vars() has once layout() has placed them, counted before it
	// on 64 bits.
	uint64_t var_count() const {
		uint64_t n = cell_count() + conditions.size();
		for (const auto& x : streams) n += uint64_t{ x.width } * (depth + 1);
		for (const auto& x : bound) n += x.width;
		each_relation([&](size_t, size_t) { n += 2; });
		return n;
	}
	// Whether the window codes any order relation.
	bool has_order() const { return !rel_points.empty(); }
	// The point of slot (stream s, step back k); SIZE_MAX when none.
	size_t slot_point(size_t s, size_t k) const {
		for (size_t p = 0; p < points.size(); ++p)
			if (points[p].s == s && points[p].k == k) return p;
		return SIZE_MAX;
	}
	// The first variable of the relation of points p and q, and whether it
	// relates them as (q, p); nullopt for two constants or p == q.
	std::optional<std::pair<uint32_t, bool>> relation(size_t p, size_t q)
		const
	{
		if (auto it = rel.find({ p, q }); it != rel.end())
			return std::pair{ it->second, false };
		if (auto it = rel.find({ q, p }); it != rel.end())
			return std::pair{ it->second, true };
		return std::nullopt;
	}
	// How point p compares with point q in `bits`: -1 below, 0 equal, 1
	// above; 0 too for two points no group relates.
	int compare(const std::vector<int>& bits, size_t p, size_t q) const {
		if (auto r = relation(p, q)) {
			const auto [v, flip] = *r;
			const int c = bits[v] > 0 ? -1 : bits[v + 1] > 0 ? 0 : 1;
			return flip ? -c : c;
		}
		auto it = fixed.find({ p, q });
		return it != fixed.end() ? it->second : 0;
	}
	// Writes that comparison into `bits`.
	void compare_as(std::vector<int>& bits, size_t p, size_t q, int c) const {
		if (auto r = relation(p, q)) {
			const auto [v, flip] = *r;
			if (flip) c = -c;
			bits[v] = c < 0;
			bits[v + 1] = c == 0;
		}
	}
	// `at`, points compared with each other, in classes of points equal in
	// `bits`, the lowest first.
	std::vector<std::vector<size_t>> classes_of(const std::vector<int>& bits,
		const std::vector<size_t>& at) const
	{
		std::vector<std::vector<size_t>> cs;
		for (size_t p : at) {
			size_t i = 0;
			while (i < cs.size() && compare(bits, cs[i][0], p) < 0) ++i;
			if (i < cs.size() && compare(bits, cs[i][0], p) == 0)
				cs[i].push_back(p);
			else cs.insert(cs.begin() + (std::ptrdiff_t)i,
				std::vector<size_t>{ p });
		}
		return cs;
	}

	// Lays out the code bits group by group and the relations of `points`
	// after them, and fills `shift`: a variable of a region over the next
	// step's window renamed to the variable of the same value as the current
	// step reads it.
	// With @p one_row the groups of one bit a value stand in one row together, in
	// the order of the streams: `i2 = 1 -> o2 = o1`, `i3 = 1 -> o3 = o2`, ... then
	// takes a few nodes for each rule. With the inputs, each a group of its own,
	// behind all outputs a region remembers which outputs are equal, 2^n nodes.
	using stream_rank = std::pair<size_t, size_t>;
	void layout(bool one_row = false, const std::vector<stream_rank>& rank = {}) {
		slot_of.clear();
		// Collect each group by its first stream. A bound word needs the
		// rows of its own group even when all its streams have one bit.
		struct group {
			std::vector<size_t> members, within;
			size_t bits = 0;
			bool can_share = false;
		};
		std::vector<group> groups(streams.size());
		for (size_t s = 0; s < streams.size(); ++s) {
			auto& x = streams[s];
			x.vars.resize(x.width * (depth + 1));
			auto& g = groups[x.group];
			if (s == x.group) g.can_share = one_row && apart[s] <= 1;
			g.bits = std::max(g.bits, x.width);
			if (x.width != 1) g.can_share = false;
		}
		for (size_t i = 0; i < bound.size(); ++i) {
			auto& x = bound[i];
			x.vars.resize(x.width);
			auto& g = groups[streams[x.stream].group];
			g.within.push_back(i);
			g.bits = std::max(g.bits, x.width);
			g.can_share = false;
		}
		// Interleave the groups sharing one row in stream order.
		size_t row = SIZE_MAX;
		for (size_t s = 0; s < streams.size(); ++s) {
			size_t g = streams[s].group;
			if (groups[g].can_share) g = row = std::min(row, g);
			groups[g].members.push_back(s);
		}
		for (size_t g = 0; g < groups.size(); ++g) {
			auto& members = groups[g].members;
			if (members.empty()) continue;
			if (!rank.empty() && groups[g].bits == 1)
				std::ranges::stable_sort(members, {}, [&](size_t s) { return rank[s]; });
			const size_t bits = groups[g].bits;
			const size_t chains = std::max<size_t>(1, apart[g]);
			auto place = [&](const bit_row& x) {
				for (size_t first = 0; first < chains; ++first)
					for (const auto& [s, b] : x)
						for (size_t k = first; k <= depth; k += chains)
							streams[s].vars[b * (depth + 1) + k] = code_vars(),
								slot_of.emplace_back(s, k);
			};
			// one row for all has no bits to move
			if (const auto own = rows.find(g); bits > 1 && own != rows.end()) {
				for (const bit_row& x : own->second) place(x);
				continue;
			}
			for (size_t i = 0; i < bits; ++i) {
				const size_t b = highest_first ? bits - 1 - i : i;
				bit_row x;
				for (size_t s : members)
					if (b < streams[s].width) x.emplace_back(s, b);
				place(x);
				for (size_t j : groups[g].within) if (b < bound[j].width)
					bound[j].vars[b] = code_vars(), slot_of.emplace_back(SIZE_MAX, 0);
			}
		}
		// a pair is oriented by (step back, stream) of its points, a slot
		// before a constant; the key orders the relations so that moving
		// both points one step changes only the second component. The
		// relations to one constant sit side by side, the lowest constant
		// first, as the bits of one row do
		using key = std::tuple<size_t, size_t, int, size_t, size_t, size_t>;
		std::vector<std::pair<key, std::pair<size_t, size_t>>> pairs;
		auto position = [](const point& x) { return std::tuple{ !x.slot(), x.k, x.s }; };
		// per constant, how many constants are below it
		std::vector<size_t> below(points.size(), 0);
		for (const auto& [pq, c] : fixed) if (c < 0) ++below[pq.second];
		each_relation([&](size_t p, size_t q) {
			if (position(points[q]) < position(points[p])) std::swap(p, q);
			const auto& a = points[p];
			const auto& b = points[q];
			const size_t g = streams[a.s].group;
			const key order = b.slot() ? key{ g, a.k, 1, b.k - a.k, a.s, b.s }
				: key{ g, a.k, 0, below[q], a.s, q };
			pairs.push_back({ order, { p, q } });
		});
		std::sort(pairs.begin(), pairs.end());
		rel.clear();
		rel_points.clear();
		for (auto& [_, pq] : pairs) {
			rel.emplace(pq, code_vars() + 2 * (uint32_t)rel_points.size());
			rel_points.push_back(pq);
		}
		uint32_t next = cell_vars();
		for (auto& g : sets) {
			g.cells.layout(next);
			next += (uint32_t)g.cells.size();
		}
		// a cell is no cell of the step before it (code_regions::shifted)
		shift.assign(vars(), data_bdd::leaf);
		for (size_t s = 0; s < streams.size(); ++s)
			for (size_t k = 1; k <= depth; ++k)
				for (size_t b = 0; b < streams[s].width; ++b)
					shift[var(s, k, b)] = var(s, k - 1, b);
		auto back = [&](size_t p) {
			const auto& a = points[p];
			return !a.slot() ? p : a.k ? slot_point(a.s, a.k - 1)
				: SIZE_MAX;
		};
		for (size_t i = 0; i < rel_points.size(); ++i) {
			auto [p, q] = rel_points[i];
			const size_t p2 = back(p), q2 = back(q);
			if (p2 == SIZE_MAX || q2 == SIZE_MAX) continue;
			const uint32_t v = code_vars() + 2 * (uint32_t)i;
			const uint32_t v2 = rel.at({ p2, q2 });
			shift[v] = v2;
			shift[v + 1] = v2 + 1;
		}
		// a condition is rigid: every step reads it as it is, and the
		// renaming keeps the order, as the conditions come last
		for (size_t i = 0; i < conditions.size(); ++i)
			shift[cond_var(i)] = cond_var(i);
	}
};

// One side of an equality read on codes: an io_var (its variable node), the
// constant 0 or 1, or a constant of an equality-only type (its bf node).
template <NodeType node>
struct code_side { tref var = nullptr; int constant = -1; tref point = nullptr; };

// The sides of `cmp` when it is an equality or a disequality between io_vars,
// the constants 0 and 1 and the constants of an equality-only type, else
// nullopt; `equal` tells which. A
// complement is read off: x' = c is x = c', and x' = y' is x = y; `flip`
// tells an equality of one variable with the complement of the other. With
// @p any_constant a constant of any type is a side.
template <NodeType node>
static std::optional<std::array<code_side<node>, 2>> code_equality(tref cmp,
	bool& equal, bool& flip, bool any_constant = false)
{
	using tau = tree<node>;
	flip = false;
	const auto& t = tau::get(cmp);
	if (!t.has_child()) return std::nullopt;
	const auto nt = t[0].value.nt;
	if ((nt != tau::bf_eq && nt != tau::bf_neq) || t[0].children_size() != 2)
		return std::nullopt;
	equal = nt == tau::bf_eq;
	std::array<code_side<node>, 2> sides;
	bool complement[2] = { false, false };
	auto var_of = [](const tree<node>& b) -> tref {
		return b.children_size() == 1 && is_child<node, tau::io_var>(b.first())
			? b.first() : nullptr;
	};
	for (size_t i = 0; i < 2; ++i) {
		const auto& x = tau::get(t[0].child(i));
		if (x.equals_0()) { sides[i].constant = 0; continue; }
		if (x.equals_1()) { sides[i].constant = 1; continue; }
		if ((sides[i].var = var_of(x))) continue;
		if (x.children_size() != 1) return std::nullopt;
		if (tau::get(x.first()).is_ba_constant()
			&& (any_constant || pack_type_is_equality_only<node>(
				x.get_ba_type())))
		{
			sides[i].point = t[0].child(i);
			continue;
		}
		const auto& n = tau::get(x.first());
		if (!n.is(tau::bf_neg) || n.children_size() != 1
			|| !(sides[i].var = var_of(tau::get(n.first()))))
				return std::nullopt;
		complement[i] = true;
	}
	if (sides[0].var && sides[1].var) {
		flip = complement[0] != complement[1];
		return sides;
	}
	for (size_t i = 0; i < 2; ++i) if (complement[i]) {
		// the complement of another constant is no constant that is named
		if (sides[1 - i].point) return std::nullopt;
		sides[1 - i].constant = 1 - sides[1 - i].constant;
	}
	return sides;
}

// The cells of a Venn diagram, `n` of them, that lie inside the set the term
// `t` stands for. `leaf` gives those inside a stream or a constant, a bf node;
// nullopt when it gives none or `t` has another operator.
template <NodeType node>
static std::optional<std::vector<bool>> set_term(tref t, size_t n,
	const std::function<std::optional<std::vector<bool>>(tref)>& leaf)
{
	using tau = tree<node>;
	const auto& b = tau::get(t);
	if (!b.is(tau::bf) || b.children_size() != 1) return std::nullopt;
	if (b.equals_0()) return std::vector<bool>(n, false);
	if (b.equals_1()) return std::vector<bool>(n, true);
	const auto& op = tau::get(b.first());
	if (is_child<node, tau::io_var>(b.first()) || op.is_ba_constant())
		return leaf(t);
	const auto nt = op.value.nt;
	if (op.children_size() == 1 && nt == tau::bf_parenthesis)
		return set_term<node>(op.child(0), n, leaf);
	if (op.children_size() == 1 && nt == tau::bf_neg) {
		auto x = set_term<node>(op.child(0), n, leaf);
		if (x) x->flip();
		return x;
	}
	if (op.children_size() != 2) return std::nullopt;
	auto x = set_term<node>(op.child(0), n, leaf);
	if (!x) return std::nullopt;
	auto y = set_term<node>(op.child(1), n, leaf);
	if (!y) return std::nullopt;
	for (size_t i = 0; i < n; ++i) {
		const bool p = (*x)[i], q = (*y)[i];
		switch (nt) {
		case tau::bf_and: (*x)[i] = p && q; break;
		case tau::bf_or: (*x)[i] = p || q; break;
		case tau::bf_xor: (*x)[i] = p != q; break;
		case tau::bf_nand: (*x)[i] = !(p && q); break;
		case tau::bf_nor: (*x)[i] = !(p || q); break;
		case tau::bf_xnor: (*x)[i] = p == q; break;
		default: return std::nullopt;
		}
	}
	return x;
}

// The comparison `cmp` as a statement on cells: `differ` is set to the cells,
// of `n`, whose emptiness it asks, and `none` to whether they must all be
// empty or some must not. False when it is no such comparison.
template <NodeType node>
static bool set_comparison(tref cmp, size_t n,
	const std::function<std::optional<std::vector<bool>>(tref)>& leaf,
	std::vector<bool>& differ, bool& none)
{
	using tau = tree<node>;
	const auto& t = tau::get(cmp);
	if (!t.has_child() || t[0].children_size() != 2) return false;
	const auto nt = t[0].value.nt;
	const bool equal = nt == tau::bf_eq || nt == tau::bf_neq;
	if (!equal && nt != tau::bf_lteq && nt != tau::bf_nlteq) return false;
	none = nt == tau::bf_eq || nt == tau::bf_lteq;
	auto x = set_term<node>(t[0].child(0), n, leaf);
	auto y = x ? set_term<node>(t[0].child(1), n, leaf) : std::nullopt;
	if (!y) return false;
	differ.assign(n, false);
	for (size_t i = 0; i < n; ++i)
		differ[i] = equal ? (*x)[i] != (*y)[i] : (*x)[i] && !(*y)[i];
	return true;
}

// The most values of one group of sets, in the first window and in the one
// built again: a group has a variable for each cell of its values, and their
// number doubles with each value.
inline constexpr size_t max_set_values = 8, max_set_values_again = 16;

// A bf node with a constant other than 0 and 1.
template <NodeType node>
static bool is_set_constant(tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	return t.is(tau::bf) && t.children_size() == 1
		&& tau::get(t.first()).is_ba_constant()
		&& !t.equals_0() && !t.equals_1();
}

/// Give 0, 1 and the constants of @p read a code each for equality over @p tid.
/// False when it is not decided that no two constants are equal. For
/// copies different texts already have different names.
template <NodeType node>
bool number_values(code_window& w, size_t tid, const trefs& read,
	report& rep)
{
	using tau = tree<node>;
	trefs values{ build_bf_f_type<node>(tid), build_bf_t_type<node>(tid) };
	for (tref cmp : read) for (tref c : tau::get(cmp).select_top(is_set_constant<node>)) {
		if (std::ranges::any_of(values, [&](tref x) {
			return tau::subtree_equals(x, c); })) continue;
		if (tid != w.copy_type) {
			for (tref x : values) {
				auto same = normalize_non_temp<node>(tau::build_bf_eq(x, c));
				const bool other = same.has_value() && same.value()
					&& tau::get(same.value()).equals_F();
				rep.append(std::move(same).report());
				if (!other) return false;
			}
		}
		values.push_back(c);
	}
	auto& named = w.named[tid];
	for (tref x : values) named.push_back(tau::geth(x));
	return true;
}

// Gives the group `g`, whose slots are known, the constants of type `tid` in the
// comparisons `read`. False with more than `most` values in all, or when it is not
// decided which parts of its atoms are empty.
template <NodeType node>
static bool set_constants(code_window::set_group& g, const trefs& read, size_t tid,
	size_t most, report& rep)
{
	using tau = tree<node>;
	// what of `atom` lies inside `x`, nullptr for nothing
	auto part = [&](const htref& atom, tref x) -> std::optional<tref> {
		check_limits();
		tref inside = tau::build_bf_and(atom->get(), x);
		if (auto short_form = normalize_ba<node>(inside); short_form.has_value())
			inside = short_form.value();
		auto empty = normalized_truth<node>(tau::build_bf_eq_0(inside), rep);
		if (!empty) return std::nullopt;
		return *empty ? nullptr : inside;
	};
	auto too_many = [&] {
		g.constants = static_cast<size_t>(std::bit_width(g.atoms.size() - 1));
		return g.constants + g.slots.size() > most;
	};
	g.atoms = { tau::geth(build_bf_t_type<node>(tid)) };
	for (tref cmp : read) for (tref c : tau::get(cmp).select_top(is_set_constant<node>)) {
		if (std::ranges::any_of(g.named, [&](const auto& x) {
			return tau::subtree_equals(x.first->get(), c); })) continue;
		std::vector<bool> in;
		for (size_t a = 0, n = g.atoms.size(); a < n; ++a) {
			const auto inner = part(g.atoms[a], c),
				outer = part(g.atoms[a], tau::build_bf_neg(c));
			if (!inner || !outer) return false;
			in.push_back(*inner != nullptr);
			if (!*inner || !*outer) continue;
			g.atoms[a] = tau::geth(*inner);
			g.atoms.push_back(tau::geth(*outer));
			for (auto& [_, other] : g.named) other.push_back(other[a]);
		}
		g.named.emplace_back(tau::geth(c), std::move(in));
		for (auto& [_, atoms] : g.named) atoms.resize(g.atoms.size());
		if (too_many()) return false;
	}
	if (too_many()) return false;
	g.atoms.resize(size_t{ 1 } << g.constants);
	for (auto& [_, atoms] : g.named) atoms.resize(g.atoms.size());
	g.cells.empty.clear();
	for (const htref& a : g.atoms) g.cells.empty.push_back(!a);
	return true;
}

// Gives the streams of type `tid` that comparisons read as sets their groups
// (code_window::sets), each with the streams comparisons relate it to. The
// streams only equalities relate keep the codes of values. False when some
// comparison is none on cells, or a group has too many values.
template <NodeType node>
static bool set_codes(code_window& w, size_t tid,
	const game_atoms& atoms, report& rep,
	bool preferred)
{
	using tau = tree<node>;
	if (!pack_type_is_atomless<node>(tid)) return false;
	index_groups group(w.streams.size());
	std::vector<std::pair<size_t, tref>> read;   // a stream, a comparison
	std::set<size_t> as_sets;
	for (auto& [atom, _] : atoms)
		for (tref c : tau::get(atom).select_all(is_aba_comparison<node>)) {
			auto vars = tau::get(c).select_top(is_child<node, tau::io_var>);
			if (vars.empty()) continue;
			const size_t s = w.stream_of<node>(vars[0]);
			if (w.streams[s].tid != tid) continue;
			for (tref v : vars) group.join(w.stream_of<node>(v), s);
			read.emplace_back(s, c);
			bool equal, flip, none;
			std::vector<bool> differ;
			if (code_equality<node>(c, equal, flip)) continue;
			if (!set_comparison<node>(c, 1, [](tref) {
				return std::optional(std::vector<bool>(1)); }, differ, none))
					return false;
			as_sets.insert(s);
		}
	std::set<size_t> roots;
	for (size_t s : as_sets) roots.insert(group.root(s));
	for (size_t at : roots) {
		code_window::set_group g;
		auto& n = g.cells.values;
		auto add = [&](bool now, bool input) {
			for (size_t s = 0; s < w.streams.size(); ++s) {
				const auto& x = w.streams[s];
				if (x.tid != tid || group.root(s) != at) continue;
				if (!now) for (size_t k = 1; k <= x.reach; ++k)
					g.slots.emplace_back(s, k);
				else if (x.input == input) g.slots.emplace_back(s, 0);
			}
			return g.slots.size();
		};
		n[set_cells::kept] = add(false, false);
		n[set_cells::inputs] = add(true, true);
		n[set_cells::outputs] = add(true, false);
		trefs own;
		for (auto& [s, c] : read) if (group.root(s) == at) own.push_back(c);
		if (!set_constants<node>(g, own, tid,
			preferred ? max_set_values : max_set_values_again, rep))
				return false;
		for (size_t& x : n) x += g.constants;
		for (auto& [s, k] : g.slots) w.streams[s].set = w.sets.size();
		w.sets.push_back(std::move(g));
	}
	return !roots.empty();
}

// An open question can rule out a code but cannot rule out a value.
// Keep the report in either case, including on a retry with another code.
template <NodeType node>
static std::optional<bool> code_satisfiable(tref f, report& rep) {
	auto sat = is_non_temp_nso_satisfiable<node>(f);
	std::optional<bool> some;
	if (sat.has_value()) some = sat.value();
	rep.append(std::move(sat).report());
	return some;
}

// Whether a window of `n` values of type `tid` realizes every pattern its
// codes can take: `n` values distinct from 0, 1 and one another, and with
// `orbits` from each other's complements, none its own complement.
template <NodeType node>
bool codes_realized(size_t tid, size_t n, bool orbits, report& rep) {
	using tau = tree<node>;
	auto var = [&](size_t j) {
		return build_out_var_at_t<node>(build_var_name<node>(
			"o__code" + std::to_string(j)), tid);
	};
	auto decided_false = [&](tref f) {
		check_limits();
		return code_satisfiable<node>(f, rep) == false;
	};
	if (orbits) {
		tref x = var(0);
		if (!decided_false(tau::build_bf_eq(x, tau::build_bf_neg(x)))
			|| !decided_false(tau::build_bf_neq(x, tau::build_bf_neg(
				tau::build_bf_neg(x))))
			|| !decided_false(tau::build_bf_neq(build_bf_t_type<node>(tid),
				tau::build_bf_neg(build_bf_f_type<node>(tid)))))
				return false;
	}
	// Where the size of the type is known, counting answers: splitting 1
	// often enough gives an atomless Boolean algebra any number of such
	// values, and an algebra of m atoms has 2^m values, 0 and 1 among them.
	// The question below holds a comparison for every pair of values, and a
	// specification of a hundred streams has five thousand of them.
	if (pack_type_is_atomless<node>(tid)) return true;
	if (const size_t m = pack_modular_width<node>(tid)) {
		const size_t needed = (orbits ? 2 * n : n) + 2;
		return m >= 8 * sizeof(size_t) || (size_t{1} << m) >= needed;
	}
	tref all = tau::_T();
	trefs fresh;
	for (size_t j = 0; j < n; ++j) {
		tref x = var(j);
		all = tau::build_wff_and(all, tau::build_wff_and(
			tau::build_bf_neq(x, build_bf_f_type<node>(tid)),
			tau::build_bf_neq(x, build_bf_t_type<node>(tid))));
		for (tref y : fresh) {
			all = tau::build_wff_and(all, tau::build_bf_neq(x, y));
			if (orbits) all = tau::build_wff_and(all,
				tau::build_bf_neq(x, tau::build_bf_neg(y)));
		}
		fresh.push_back(x);
	}
	return code_satisfiable<node>(all, rep).value_or(false);
}

// The elements of type `tid` when it has at most `max` of them, a power of
// two, and its constants of the values 0, 1, ... name them: element 0 is 0,
// no two are equal and no other value exists.
template <NodeType node>
std::optional<trefs> finite_elements(size_t tid, size_t max,
	report& rep)
{
	using tau = tree<node>;
	// the number of elements per type and bound, 0 for too many; the
	// checks call the solver, whose answers the LTL(ABA) budgets and the
	// algebras' options steer, so a change of either drops the entries
	static std::mutex known_mutex;
	static std::map<std::pair<std::string, size_t>, size_t> known;
	static uint64_t known_budget = ltl_verdict_budget_fingerprint(
		ba_options_fingerprint());
	static const bool reset_registered = (on_reset([] {
		std::lock_guard lock(known_mutex);
		known.clear();
	}), true);
	(void)reset_registered;
	auto type_name = get_ba_type_name<node>(tid);
	if (!type_name.has_value()) {
		rep.append(std::move(type_name).report());
		return std::nullopt;
	}
	const std::string name = type_name.value();
	rep.append(std::move(type_name).report());
	auto elements = [&](size_t n) {
		trefs els;
		for (size_t v = 0; v < n; ++v)
			els.push_back(pack_value_constant<node>(tid, v));
		return els;
	};
	{
		std::lock_guard lock(known_mutex);
		if (const uint64_t fp = ltl_verdict_budget_fingerprint(
				ba_options_fingerprint());
			fp != known_budget) { known.clear(); known_budget = fp; }
		if (auto it = known.find({ name, max }); it != known.end()) {
			if (!it->second) return std::nullopt;
			return elements(it->second);
		}
	}
	// a check the solver leaves open decides nothing, so its answer is
	// not remembered
	bool undecided = false;
	auto remember = [&](std::optional<trefs> els) {
		if (!undecided) {
			std::lock_guard lock(known_mutex);
			known.emplace(std::pair{ name, max }, els ? els->size() : 0);
		}
		return els;
	};
	auto decided_false = [&](tref f) {
		check_limits();
		auto sat = code_satisfiable<node>(f, rep);
		if (!sat) undecided = true;
		return sat == false;
	};
	trefs els;
	for (size_t n = 2; n <= max; n *= 2) {
		while (els.size() < n) {
			tref e = pack_value_constant<node>(tid, els.size());
			if (!e) return remember(std::nullopt);
			for (tref d : els)
				if (!decided_false(tau::build_bf_eq(e, d)))
					return remember(std::nullopt);
			els.push_back(e);
		}
		if (!decided_false(tau::build_bf_neq(els[0],
			build_bf_f_type<node>(tid)))) return remember(std::nullopt);
		tref x = build_out_var_at_t<node>(build_var_name<node>("o__code"),
			tid);
		tref other = tau::_T();
		for (tref e : els)
			other = tau::build_wff_and(other, tau::build_bf_neq(x, e));
		if (decided_false(other)) return remember(els);
	}
	return remember(std::nullopt);
}

// Only the first window has route bounds. They choose which route is tried
// first and never end a game. A wider word needs a class
// code there unless the comparison costs little at any width. A program
// reads a code as a size_t and modular constants as at most 64 bits.
// A comparison of a stream with a constant read as bits grows with 2 to the
// width: with such constants over bv[12] a game took some 50 times as long as
// without, and the formula regions decide it sooner.
inline constexpr size_t max_blasted_width = 16;
inline constexpr size_t max_code_width =
	std::min<size_t>(64, std::numeric_limits<size_t>::digits);
inline constexpr size_t max_constant_bits = 8;
inline constexpr size_t max_class_shapes = 4;
inline constexpr size_t max_window_vars = 1024;

template <NodeType node>
static std::optional<bool> decide_closed_formula(tref q, report& rep) {
	return region_truth<node>(q, rep);
}

// The condition of the class `f`, a conjunction of comparisons over the
// placeholder `ph` of a stream of type `tid` and uninterpreted constants:
// E(p) = ex u f(u, p), with the quantifier eliminated when the normalizer
// can. T when every value of the constants satisfies it, which is only
// asked when the normalizer leaves a formula over them; nullopt when the
// normalizer fails.
template <NodeType node>
static std::optional<tref> class_condition(tref f, tref ph, size_t tid,
	report& rep)
{
	using tau = tree<node>;
	tref u = tau::build_variable("u", tid);
	tref body = rewriter::replace<node>(f,
		subtree_map<node, tref>{ { tau::trim(ph), u } });
	auto n = normalize_non_temp<node>(tau::build_wff_ex(u, body, true));
	tref e = n.has_value() ? n.value() : nullptr;
	rep.append(std::move(n).report());
	if (!e) return std::nullopt;
	const auto& t = tau::get(e);
	if (t.equals_T() || t.equals_F()) return e;
	// a condition that every value of the constants meets needs no variable; an
	// undecided check keeps it, which costs only a variable: no work to the end
	if (region_truth<node>(close_over_constants<node>(e, false), rep, false,
		nullptr, false) == std::optional<bool>{ true }) return tau::_T();
	return e;
}

// A class records a valuation of comparisons on a single slot. A
// quantified letter counts as one comparison. Where a class requires
// particular constants, its condition must hold for the entire play.
template <NodeType node>
bool class_code(code_window& w, size_t s,
	const game_atoms& atoms, report& rep,
	bool preferred)
{
	using tau = tree<node>;
	auto& x = w.streams[s];
	tref ph = build_out_var_at_t<node>(build_var_name<node>("o__class"),
		x.tid);
	auto& table = x.table;
	table.class_var = tau::geth(ph);
	auto& shapes = table.shapes;
	for (auto& [atom, _] : atoms)
		for (tref c : tau::get(atom).select_top(is_data_letter<node>)) {
			tref slot = nullptr;
			bool alone = true;
			for (tref v : tau::get(c).select_top(is_child<node, tau::io_var>))
			{
				if (get_var_name<node>(v) != x.name) alone = false;
				else if (slot && !tau::subtree_equals(slot, v)) alone = false;
				else slot = v;
			}
			if (!slot) continue;
			if (!alone) return false;
			tref shape = table.template shape<node>(c, slot);
			if (code_window::term_index<node>(shapes, shape) == shapes.size())
				shapes.push_back(tau::geth(shape));
			if (preferred && shapes.size() > max_class_shapes) return false;
		}
	const bool constants = std::ranges::any_of(shapes,
		[](const htref& sh) { return reads_constant<node>(sh->get()); });
	// The valuation `h` of every comparison, a class when some value
	// satisfies it; false when the solver or the normalizer leaves it open.
	auto valuation = [&](const std::vector<bool>& h) {
		tref f = tau::_T();
		for (size_t i = 0; i < shapes.size(); ++i) {
			tref sh = shapes[i]->get();
			f = tau::build_wff_and(f, h[i] ? sh : tau::build_wff_neg(sh));
		}
		check_limits();
		auto some = code_satisfiable<node>(f, rep);
		if (!some) return false;
		if (!*some) return true;
		size_t cond = SIZE_MAX;
		if (constants && reads_constant<node>(f)) {
			auto e = class_condition<node>(f, ph, x.tid, rep);
			if (!e) return false;
			if (tau::get(*e).equals_F()) return true;
			if (!tau::get(*e).equals_T()) cond = w.condition<node>(*e);
		}
		table.rows.push_back(tau::geth(f));
		table.holds.push_back(h);
		if (constants) table.condition.push_back(cond);
		return true;
	};
	// Visit class numbers in increasing order. Only the wider window
	// prunes by a prefix, built in reverse order to the final row.
	std::vector<bool> h(shapes.size(), false);
	auto valuations = [&](auto&& self, size_t i, tref part) -> bool {
		if (i == 0) return valuation(h);
		for (bool v : { false, true }) {
			h[i - 1] = v;
			tref next = part;
			if (!preferred && i > 1) {
				tref sh = shapes[i - 1]->get();
				next = tau::build_wff_and(part, v ? sh : tau::build_wff_neg(sh));
				check_limits();
				auto some = code_satisfiable<node>(next, rep);
				if (!some) return false;
				if (!*some) continue;
			}
			if (!self(self, i - 1, next)) return false;
		}
		return true;
	};
	if (!valuations(valuations, shapes.size(), tau::_T()) || table.rows.empty()) return false;
	if (std::ranges::all_of(table.condition, [](size_t i) { return i == SIZE_MAX; }))
		table.condition.clear();
	w.constants |= constants;
	return true;
}

// Whether the comparisons of @p atoms ask of the values of type @p tid only
// whether two of them are equal and how one lies to a constant. The constants cut
// the type into a few ranges, so a game over such values takes as many rounds in a
// wide type as in a narrow one, and the diagram of a comparison has a few nodes for
// each bit.
template <NodeType node>
static bool width_does_not_matter(const code_window& w, size_t tid,
	const game_atoms& atoms)
{
	using tau = tree<node>;
	auto as_it_stands = [](tref x) {
		const auto& b = tau::get(x);
		return b.is(tau::bf) && b.children_size() == 1
			&& (b.equals_0() || b.equals_1()
				|| is_child<node, tau::io_var>(b.first())
				|| tau::get(b.first()).is_ba_constant());
	};
	for (const auto& [atom, _] : atoms)
		for (tref c : tau::get(atom).select_top(is_data_letter<node>)) {
			const trefs read = tau::get(c).select_top(
				is_child<node, tau::io_var>);
			if (std::ranges::none_of(read, [&](tref v) {
				return w.streams[w.stream_of<node>(v)].tid
					== tid; })) continue;
			bool equal, flip;
			if (code_equality<node>(c, equal, flip, true)) continue;
			if (!is_aba_comparison<node>(c) || read.size() > 1
				|| !std::ranges::all_of(tau::get(c)[0].get_children(),
					as_it_stands)) return false;
		}
	return true;
}

// The point of `w` an operand of an order comparison stands for: a slot of
// an order stream or a constant of the same type; SIZE_MAX for anything
// else.
template <NodeType node>
static size_t order_point(const code_window& w, tref operand) {
	using tau = tree<node>;
	const auto& b = tau::get(operand);
	if (!b.is(tau::bf) || b.children_size() != 1) return SIZE_MAX;
	if (is_child<node, tau::io_var>(b.first())) {
		tref v = b.first();
		auto it = w.index.find(get_var_name<node>(v));
		if (it == w.index.end() || !w.streams[it->second].order)
			return SIZE_MAX;
		return w.slot_point(it->second, (size_t)get_io_var_shift<node>(v));
	}
	if (!tau::get(b.first()).is_ba_constant()) return SIZE_MAX;
	for (size_t p = 0; p < w.points.size(); ++p) {
		const auto& x = w.points[p];
		if (x.slot()) continue;
		auto c = pack_dense_order_compare<node>(x.tid, x.constant->get(),
			operand);
		if (c && *c == 0) return p;
	}
	return SIZE_MAX;
}

// Whether the comparison @p c, in the scope of a quantifier, reads the variable
// of one.
template <NodeType node>
static bool reads_bound_value(tref c) {
	using tau = tree<node>;
	return std::ranges::any_of(tau::get(c).get_free_vars(), [](tref v) {
		return !tau::get(v).child_is(tau::io_var)
			&& !tau::get(v).child_is(tau::uconst_name); });
}

// The bits of a value of stream `s` in the circuits of code_regions, 0 for none.
// A value of one bit is its code, but while widening is active a comparison may
// still have to be computed wider than its type (make_code_window).
template <NodeType node>
static size_t circuit_width(const code_window::stream& s) {
	return !s.two ? s.modular : pack_widening_active<node>() ? 0
		: pack_modular_width<node>(s.tid);
}

// Bit layout and evaluation read the same word. A cast can give the sides
// of a comparison a type of their own, different from the first stream's.
template <NodeType node>
struct circuit_type {
	size_t tid, width;

	static bool literal(const tree<node>& op) {
		using tau = tree<node>;
		return op.is_ba_constant() || op.is(tau::bf_t) || op.is(tau::bf_f);
	}
	static circuit_type of(tref term) {
		const size_t tid = tree<node>::get(term).get_ba_type();
		return { tid, pack_modular_width<node>(tid) };
	}
	static circuit_type comparison(const tree<node>& op,
		const code_window::stream* first)
	{
		for (tref side : op.children())
			if (auto type = of(side); type.width) return type;
		if (!first) return {};
		return { first->tid, circuit_width<node>(*first) };
	}
};

// Circuits may read a 64-bit constant even on a host with narrower slots.
template <NodeType node>
static std::optional<uint64_t> modular_code(size_t tid, tref x) {
	const auto digits = pack_modular_bits<node>(tid, x);
	if (!digits || digits->size() > 64) return std::nullopt;
	uint64_t word;
	bits_to_words(*digits, { &word, 1 });
	return word;
}

// The rows of the groups whose comparisons do no more with bits than move them, by a
// shift, and join those at one place. The bits that meet stand together then. In their
// own order `o1 = (i1 << 9) | (i1 >> 9)` over 18 bits has 2^18 cases to remember: nine
// bits of each value come before any that goes with them. A carry goes from each bit to
// the next, so a group with a sum keeps its own order, and so do one with a comparison
// that is not read here and one with a quantifier. A row holds bits that a comparison
// joins, not the first of each word: in `o1 = (o1[t-1] << 1) ^ ((i1 >> 24) << 24)` over 48
// bits only the high half of i1 meets o1, and its lowest bit there stands by the middle.
template <NodeType node>
struct bit_rows {
	using tau = tree<node>;
	// per bit of a term those it is made of; bit b of stream s is number b * n + s
	using places = std::vector<std::vector<size_t>>;
	code_window& w;
	const size_t n = w.streams.size();
	index_groups meet{}, row{};    // the bits that meet, and those of one row
	std::vector<places::value_type> in_row{}; // by the root in `row`
	std::vector<std::pair<size_t, size_t>> met{}; // each two bits that meet
	bool moves = false;

	// @p comparisons are those of the window, whose widths are known.
	void order(const trefs& comparisons) {
		if (w.highest_first) return;
		size_t bits = 0;
		for (const auto& x : w.streams) bits = std::max(bits, x.width);
		row = meet = index_groups(bits * n);
		for (size_t i = 0; i < bits * n; ++i) in_row.push_back({ i });
		std::set<size_t> as_they_are;
		for (const auto& x : w.bound) as_they_are.insert(w.streams[x.stream].group);
		for (tref c : comparisons) {
			const trefs vars = tau::get(c).select_top(is_child<node, tau::io_var>);
			if (vars.empty()) continue;
			const auto& x = w.streams[w.stream_of<node>(vars[0])];
			if (!as_they_are.contains(x.group) && !compared(c, x))
				as_they_are.insert(x.group);
		}
		if (!moves) return;
		// bits that meet stand together, and where they cannot be in one row their rows do
		const std::vector<size_t> of = meet.numbers(), at = row.numbers();
		std::vector<code_window::bit_row> rows(1 + *std::ranges::max_element(at));
		std::vector<size_t> rank(rows.size());
		for (size_t i = 0; i < of.size(); ++i) {
			const size_t s = i % n, b = i / n;
			rank[at[i]] = of[i];
			if (b < w.streams[s].width && !as_they_are.contains(w.streams[s].group))
				rows[at[i]].emplace_back(s, b);
		}
		std::vector<std::set<size_t>> links(rows.size());
		for (const auto& [i, j] : met) if (at[i] != at[j])
			links[at[i]].insert(at[j]), links[at[j]].insert(at[i]);
		for (size_t r : linked_side_by_side(links, rank)) if (!rows[r].empty())
			w.rows[w.streams[rows[r][0].first].group].push_back(rows[r]);
	}

private:
	// Joins the bits that @p c compares, whose first stream is @p x; false where it
	// does more with them.
	bool compared(tref c, const code_window::stream& x) {
		const auto& op = tau::get(c)[0];
		const auto type = circuit_type<node>::comparison(op, &x);
		if (!type.width) return false;
		places all(type.width);
		for (tref side : op.children()) {
			const auto y = read(side, type, ~uint64_t{ 0 });
			if (!y) return false;
			join(all, *y);
		}
		return true;
	}
	void join(places& x, const places& y) {
		for (size_t b = 0; b < x.size(); ++b) for (size_t j : y[b]) {
			for (size_t i : x[b])
				met.emplace_back(i, j), meet.join(i, j), side_by_side(i, j);
			if (std::ranges::find(x[b], j) == x[b].end()) x[b].push_back(j);
		}
	}
	// Puts the rows of the bits @p i and @p j into one, unless that has two bits of one
	// stream then: the first bits to meet stand in one row, and others near them.
	void side_by_side(size_t i, size_t j) {
		i = row.root(i), j = row.root(j);
		auto &a = in_row[i], &b = in_row[j];
		if (i == j || std::ranges::any_of(a, [&](size_t x) {
			return std::ranges::any_of(b, [&](size_t y) { return x % n == y % n; }); }))
				return;
		row.join(i, j);
		b.insert(b.end(), a.begin(), a.end());
	}
	// The bits of @p term, of the type @p type, at the places @p asked. What
	// stands around it decides the others: `& {1}` asks for bit 0 alone.
	std::optional<places> read(tref term, circuit_type<node> type, uint64_t asked) {
		const size_t width = type.width;
		const auto& t = tau::get(term);
		if (!width || !t.is(tau::bf) || t.children_size() != 1) return std::nullopt;
		if (width < 64) asked &= (uint64_t{ 1 } << width) - 1;
		if (is_child<node, tau::io_var>(t.first())) {
			const size_t s = w.stream_of<node>(t.first());
			if (w.streams[s].width != width
				|| circuit_width<node>(w.streams[s]) != width) return std::nullopt;
			places out(width);
			for (size_t b = 0; b < width; ++b) if ((asked >> b) & 1) out[b] = { b * n + s };
			return out;
		}
		const auto& op = tau::get(t.first());
		auto constant = [tid = type.tid](tref x) -> std::optional<uint64_t> {
			return circuit_type<node>::literal(tau::get(x)[0])
				? modular_code<node>(tid, x) : std::nullopt; };
		if (constant(term)) return places(width);
		if (op.is(tau::bf_parenthesis) || op.is(tau::bf_neg))
			return read(op.first(), type, asked);
		if (op.is(tau::bf_cast)) {
			auto x = read(op.first(), circuit_type<node>::of(op.first()), asked);
			if (x) x->resize(width);
			return x;
		}
		if (is_arith_boolean_operator<node>(op.value.nt)) {
			// `&` with a 0 of a constant leaves nothing at a place, and `|` with a 1
			const bool any = op.is(tau::bf_or) || op.is(tau::bf_nor);
			if (any || op.is(tau::bf_and) || op.is(tau::bf_nand))
				for (tref side : op.children()) if (const auto c = constant(side))
					asked &= any ? ~*c : *c;
			auto x = read(op.first(), type, asked);
			if (!x) return std::nullopt;
			const auto y = read(op.second(), type, asked);
			if (!y) return std::nullopt;
			join(*x, *y);
			return x;
		}
		// @p x with each bit @p by places higher, or lower
		auto moved = [&](tref x, uint64_t by, bool higher) -> std::optional<places> {
			auto from = read(x, type, by >= 64 ? 0 : higher ? asked >> by : asked << by);
			if (!from) return std::nullopt;
			moves = true;
			places out(width);
			for (size_t b = 0; by < width && b < width - by; ++b)
				out[higher ? b + by : b] = std::move((*from)[higher ? b : b + by]);
			return out;
		};
		if (op.is(tau::bf_shl) || op.is(tau::bf_shr)) {
			const auto by = constant(op.second());
			return by ? moved(op.first(), *by, op.is(tau::bf_shl)) : std::nullopt;
		}
		// a product with a power of two is a shift
		if (op.is(tau::bf_mul)) for (const bool second : { false, true })
			if (const auto by = constant(op.child(second)); by && std::has_single_bit(*by))
				return moved(op.child(!second),
					static_cast<uint64_t>(std::countr_zero(*by)), true);
		return std::nullopt;
	}
};

// The codes, the strategy and the history given to it number streams by
// first occurrence. A later read can extend the window.
template <NodeType node>
static std::pair<size_t, bool> index_stream(auto& w, tref v, size_t k) {
	w.depth = std::max(w.depth, k);
	auto [it, fresh] = w.index.try_emplace(get_var_name<node>(v), w.streams.size());
	if (fresh) {
		auto& x = w.streams.emplace_back();
		x.name = it->first;
		x.input = is_input_stream<node>(v);
		x.tid = find_ba_type<node>(v);
	}
	return { it->second, fresh };
}

// Equality alone can number the values of a type. A comparison that
// looks inside one of them can change the code of every stream of that
// type. A dense order has no distinguished 0 and 1, so it needs relations even
// for equality. Resolve those choices before laying out any variables.
template <NodeType node>
struct window_builder {
	using tau = tree<node>;
	code_window& w;
	const game_atoms& atoms;
	report& rep;
	bool preferred;
	struct type_use {
		std::vector<size_t> streams;
		trefs compared_sets;
		// Complement pairs suffice for equality. Other operations need
		// values, with bits taking precedence when a circuit reads them.
		bool pairs = false, values = false, bits = false;
	};
	std::map<size_t, type_use> types{};
	bool widening = false;

	bool streams(data_quantifier<node>& dq) {
		for (auto& [atom, _] : atoms) {
			w.highest_first = w.highest_first
				|| tau::get(atom).find_top(is<node, tau::bf_float_op>);
			for (tref v : tau::get(atom).select_top(is_child<node, tau::io_var>)) {
				if (is_io_initial<node>(v)) return false;
				const size_t k = (size_t)get_io_var_shift<node>(v);
				const auto [i, fresh] = index_stream<node>(w, v, k);
				auto& s = w.streams[i];
				s.reach = std::max(s.reach, k);
				if (!fresh) continue;
				s.group = i;
				s.two = dq.is_two_element(v);
				if (!s.two) {
					s.order = pack_type_is_dense_order<node>(s.tid);
					types[s.tid].streams.push_back(i);
				}
				w.remembers_bits = w.remembers_bits || is_remembered_bit_name(s.name);
			}
		}
		return true;
	}

	// Raw atoms under widening need more than the type's own bits.
	size_t arithmetic_width(size_t tid, size_t limit) const {
		const size_t n = pack_modular_width<node>(tid);
		return n && n <= limit && !widening && pack_type_has_arith_ops<node>(tid)
			? n : 0;
	}
	std::vector<size_t> streams_read(const trefs& vars) const {
		std::vector<size_t> read;
		read.reserve(vars.size());
		for (tref v : vars) read.push_back(w.stream_of<node>(v));
		return read;
	}

	void comparison(tref c) {
		const auto vars = tau::get(c).select_top(is_child<node, tau::io_var>);
		const std::vector<size_t> read = streams_read(vars);
		w.tie(read);
		if (std::ranges::all_of(read, [&](size_t s) {
			return w.streams[s].two; })) return;
		bool equal, flip;
		const size_t tid = w.streams[read.front()].tid;
		const auto sides = code_equality<node>(c, equal, flip,
			tid == w.copy_type || (pack_type_is_atomless<node>(tid)
				&& !is_spec_type<node>(tid)));
		if (!sides) {
			for (size_t i : read) {
				const auto& s = w.streams[i];
				if (s.two || s.order) continue;
				auto& use = types.at(s.tid);
				if (arithmetic_width(s.tid, max_blasted_width)) use.bits = true;
				else use.values = true;
			}
			return;
		}
		for (size_t i = 0; i < vars.size(); ++i) {
			auto& s = w.streams[read[i]];
			if (!s.input && s.comparisons < 2 && !get_io_var_shift<node>(vars[i]))
				++s.comparisons;
		}
		if (((*sides)[0].point || (*sides)[1].point)
			&& !pack_type_is_equality_only<node>(tid))
				types[tid].compared_sets.push_back(c);
		for (const auto& side : *sides) if (side.constant >= 0)
			w.compared.emplace(find_ba_type<node>(vars[0]), side.constant);
		if (flip) types[find_ba_type<node>(vars[0])].pairs = true;
	}

	// A circuit for a quantified atom needs bits even for streams whose
	// other comparisons read whole values.
	void quantified(tref q) {
		const std::vector<size_t> read = streams_read(tau::get(q).select_top(
			is_child<node, tau::io_var>));
		const trefs qs = tau::get(q).select_all(is_quantifier<node>);
		size_t widest = 0, least = SIZE_MAX;
		auto take = [&](size_t tid) {
			const size_t n = arithmetic_width(tid, max_code_width);
			widest = std::max(widest, n);
			least = std::min(least, n);
		};
		for (tref x : qs) take(find_ba_type<node>(tau::get(x).first()));
		// a two-element stream has its one bit, whatever its type
		for (size_t s : read) if (!w.streams[s].two) take(w.streams[s].tid);
		if (read.empty() || !least
			|| (preferred && widest > max_blasted_width)) return;
		w.tie(read);
		if (widest <= max_blasted_width) for (size_t s : read)
			if (!w.streams[s].two) types.at(w.streams[s].tid).bits = true;
		for (tref x : qs) {
			tref v = tau::get(x).first();
			if (w.bound_at<node>(w.streams[read[0]].group, v)
				== SIZE_MAX) w.bound.push_back({ .var = tau::geth(v),
					.width = pack_modular_width<node>(
						find_ba_type<node>(v)),
					.stream = read[0] });
		}
	}

	void names() {
		// A comparison of whole sets needs only their names. A complement
		// relates names in pairs and a set operation can split them.
		for (auto& [tid, use] : types)
			if (!use.values && !use.compared_sets.empty())
				use.values = use.pairs || !number_values<node>(w, tid, use.compared_sets, rep);
		trefs read;
		for (auto& s : w.streams) {
			if (!pack_type_is_equality_only<node>(s.tid)
				|| w.named.contains(s.tid)) continue;
			if (read.empty()) for (auto& [atom, _] : atoms) read.push_back(atom);
			trefs points = equality_points<node>(s.tid, read);
			points.pop_back();
			std::sort(points.begin() + 2, points.end(), [](tref a, tref b) {
				return atomless_value_order<node>(
					tau::get(a)[0].get_ba_constant(),
					tau::get(b)[0].get_ba_constant()) < 0; });
			for (tref p : points) w.named[s.tid].push_back(tau::geth(p));
		}
	}

	// Small words also have a table for comparisons the circuits miss.
	bool modular_type(size_t tid, size_t width) {
		std::vector<htref> rows;
		if (width <= 4) for (size_t v = 0; v < (size_t{1} << width); ++v) {
			tref e = pack_value_constant<node>(tid, v);
			if (!e) return false;
			rows.push_back(tau::geth(e));
		}
		const auto& use = types.at(tid);
		for (size_t s : use.streams) {
			auto& x = w.streams[s];
			if (use.bits) x.order = false;
			x.modular = width;
			x.table.rows = rows;
		}
		return true;
	}

	// Try the elements, then classes for every stream. A failed class
	// attempt owns only this type's tables and a suffix of the conditions.
	bool value_codes(size_t tid, bool try_sets) {
		const auto& members = types.at(tid).streams;
		if (auto els = finite_elements<node>(tid, 16, rep)) {
			for (size_t s : members)
				for (tref e : *els) w.streams[s].table.rows.push_back(tau::geth(e));
			return true;
		}
		const size_t start = w.conditions.size();
		const bool constants = w.constants;
		for (size_t s : members) {
			if (class_code<node>(w, s, atoms, rep, preferred)) continue;
			for (size_t i : members) w.streams[i].table = {};
			w.conditions.resize(start);
			w.constants = constants;
			const size_t m = pack_modular_width<node>(tid);
			if (m && m <= max_code_width && (!preferred
				|| width_does_not_matter<node>(w, tid, atoms))
				&& modular_type(tid, m)) return true;
			return try_sets && set_codes<node>(w, tid, atoms, rep, preferred);
		}
		return true;
	}

	bool order_points() {
		for (size_t s = 0; s < w.streams.size(); ++s)
			if (w.streams[s].order)
				for (size_t k = 0; k <= w.streams[s].reach; ++k)
					w.points.push_back({ s, k, w.streams[s].tid, {} });
		const size_t first_constant = w.points.size();
		if (!first_constant) return true;
		for (auto& [atom, _] : atoms)
			for (tref c : tau::get(atom).select_all(is_aba_comparison<node>)) {
				auto vars = tau::get(c).select_top(is_child<node, tau::io_var>);
				if (vars.empty()) continue;
				const auto& read = w.streams[w.stream_of<node>(vars[0])];
				if (!read.order) continue;
				const size_t tid = read.tid;
				const auto& op = tau::get(c)[0];
				for (size_t i = 0; i < op.children_size(); ++i) {
					tref x = op.child(i);
					size_t p = order_point<node>(w, x);
					if (p == SIZE_MAX) {
						const auto& b = tau::get(x);
						if (!b.is(tau::bf) || b.children_size() != 1
							|| !tau::get(b.first()).is_ba_constant()
							|| !pack_dense_order_compare<node>(tid, x, x))
								return false;
						p = w.points.size();
						w.points.push_back({ SIZE_MAX, 0, tid, tau::geth(x) });
					}
					if (!w.points[p].slot()) w.met_by[p].insert(read.group);
				}
			}
		for (size_t p = first_constant; p < w.points.size(); ++p)
			for (size_t q = first_constant; q < w.points.size(); ++q) {
				const auto& a = w.points[p];
				const auto& b = w.points[q];
				if (p == q || a.tid != b.tid) continue;
				auto c = pack_dense_order_compare<node>(a.tid,
					a.constant->get(), b.constant->get());
				if (!c) return false;
				w.fixed[{ p, q }] = *c;
			}
		return true;
	}

	bool widths(bool sets) {
		for (const auto& [tid, use] : types)
			if (use.bits && !modular_type(tid, pack_modular_width<node>(tid)))
				return false;
		for (const auto& [tid, use] : types)
			if (use.values && !use.bits && !value_codes(tid, sets)) return false;
		if (!order_points()) return false;
		// An equality type needs a fresh value (or pair) for each slot.
		// Named points always leave room. A smaller type needs its actual values.
		for (const auto& [tid, use] : types) {
			size_t slots = 0;
			for (size_t s : use.streams)
				if (w.streams[s].numbered()) slots += w.depth + 1;
			if (slots && !w.named.contains(tid)
				&& !codes_realized<node>(tid, slots, use.pairs, rep))
			{
				const size_t m = arithmetic_width(tid, max_blasted_width);
				const bool fit = m ? modular_type(tid, m) : value_codes(tid, false);
				if (!fit) return false;
			}
			for (size_t s : use.streams) {
				auto& x = w.streams[s];
				if (!x.individual()) x.width = 0;
				else if (x.modular) x.width = x.modular;
				else if (!x.table.rows.empty()) x.width = x.bits_for(x.table.rows.size());
				else if (use.pairs) {
					x.width = x.bits_for(slots + 1) + 1;
					x.complement_bit = size_t{1} << (x.width - 1);
				} else x.width = x.bits_for(slots + w.named_count(tid));
			}
		}
		return true;
	}

	// Each bit of an uninterpreted word is a condition fixed for the play.
	bool constant_bits(tref c) {
		for (tref b : tau::get(c).select_all([](tref n) {
			const auto& t = tau::get(n);
			return t.is(tau::bf) && t.children_size() == 1
				&& tau::get(t.first()).is(tau::variable)
				&& tau::get(t.first()).child_is(tau::uconst_name); }))
		{
			const size_t tid = find_ba_type<node>(b);
			const size_t width = pack_modular_width<node>(tid);
			if (!width
				|| std::ranges::any_of(w.constant_bits, [&](auto& x) {
					return tau::subtree_equals(x.first->get(), b); }))
						continue;
			if (width > (preferred ? max_constant_bits : max_code_width))
				return false;
			std::vector<size_t> bits;
			for (size_t i = 0; i < width; ++i) {
				tref k = pack_value_constant<node>(tid, size_t{1} << i);
				if (!k) return false;
				bits.push_back(w.condition<node>(tau::build_bf_eq(
					tau::build_bf_and(b, k), k)));
			}
			w.constants = true;
			w.constant_bits.emplace_back(tau::geth(b), std::move(bits));
		}
		return true;
	}

	bool conditions() {
		size_t stream = SIZE_MAX;
		bool several = false;
		for (auto& [atom, _] : atoms) {
			// With a bound variable the entire proposition is rigid,
			// whereas an individual comparison in it need not be.
			if (!reads_constant<node>(atom)) continue;
			if (!has_io_var<node>(atom) && tau::get(atom).find_top([](tref n) {
					return is_quantifier<node>(n) || is_functional_quantifier<node>(n); }))
			{
				w.constants = true;
				w.condition<node>(atom);
				continue;
			}
			for (tref c : tau::get(atom).select_all(is_aba_comparison<node>)) {
				if (!reads_constant<node>(c)) continue;
				const bool bound = reads_bound_value<node>(c);
				if (!bound && !has_io_var<node>(c)) {
					w.constants = true;
					w.condition<node>(c);
					continue;
				}
				bool on_bits = false;
				for (tref v : tau::get(bound ? atom : c)
					.select_top(is_child<node, tau::io_var>)) {
					const size_t at = w.stream_of<node>(v);
					if (circuit_width<node>(w.streams[at])) on_bits = true;
					if (!w.streams[at].modular) continue;
					several |= stream != SIZE_MAX && stream != at;
					stream = at;
				}
				if (on_bits && !constant_bits(c)) return false;
			}
		}
		// The diagram can grow with the product of constants and streams.
		if (!preferred) return true;
		size_t bits = 0;
		for (const auto& [_, bs] : w.constant_bits) bits += bs.size();
		return !several && bits <= max_constant_bits;
	}

	bool build(data_quantifier<node>& dq, bool sets) {
		if (!streams(dq)) return false;
		widening = pack_widening_active<node>();
		trefs comparisons;
		for (auto& [atom, _] : atoms)
			for (tref c : tau::get(atom).select_all(is_aba_comparison<node>))
				comparison(c), comparisons.push_back(c);
		for (auto& [atom, _] : atoms)
			for (tref q : tau::get(atom).select_top(is_child_quantifier<node>))
				quantified(q);
		names();
		if (!widths(sets) || !conditions()) return false;
		w.order_conditions<node>();
		const uint64_t n = w.var_count();
		// A variable of the BDD is a 32-bit word below the two its nodes keep.
		if (n >= data_bdd::freed || (preferred && n > max_window_vars)) return false;
		for (auto& [atom, _] : atoms) {
			std::map<size_t, size_t> met; // per group, a step the atom reads
			for (tref v : tau::get(atom).select_top(is_child<node, tau::io_var>)) {
				const size_t g = w.streams[w.stream_of<node>(v)].group;
				const size_t k = static_cast<size_t>(get_io_var_shift<node>(v));
				const size_t one = met.try_emplace(g, k).first->second;
				w.apart[g] = std::gcd(w.apart[g], std::max(k, one)
					- std::min(k, one));
			}
		}
		bit_rows<node>{ w }.order(comparisons);
		w.layout(true);
		return true;
	}
};

// A program needs a window without cells. Only the first window keeps
// to the bounds that choose between codes and formula regions.
template <NodeType node>
std::optional<code_window> make_code_window(const game_atoms& atoms,
	report& rep, bool preferred, bool sets, size_t copy_type)
{
	code_window w;
	w.copy_type = copy_type;
	data_quantifier<node> dq;
	window_builder<node> builder{ w, atoms, rep, preferred };
	const bool ok = builder.build(dq, sets);
	rep.append(std::move(dq.rep));
	if (!ok) return std::nullopt;
	return w;
}

template <NodeType node>
std::optional<code_window> make_code_window(const game_atoms& atoms,
	report& rep, bool preferred, bool sets = true)
{
	return make_code_window<node>(atoms, rep, preferred, sets, SIZE_MAX);
}

// Points p and q of `w` in relation r: -1 p below q, 0 equal, 1 above. Every
// value of the two variables is one of the three (code_window::compare).
inline data_bdd::id order_literal(const code_window& w, data_bdd& bdd,
	size_t p, size_t q, int r)
{
	if (p == q) return r == 0 ? data_bdd::T : data_bdd::F;
	auto rel = w.relation(p, q);
	if (!rel) {
		if (auto it = w.fixed.find({ p, q }); it != w.fixed.end())
			return it->second == r ? data_bdd::T : data_bdd::F;
		return data_bdd::F;
	}
	auto [v, flip] = *rel;
	if (flip) r = -r;
	if (r == -1) return bdd.var(v);
	return bdd.conj(bdd.var(v, false), bdd.var(v + 1, r == 0));
}

// What the place of point x beside the points a and b says of these two:
// a < x <= b and a <= x < b need a < b, x = a and x = b need a = b, and so
// on. x above both, or below both, says nothing.
inline data_bdd::id order_triangle(const code_window& w, data_bdd& bdd,
	size_t a, size_t x, size_t b)
{
	data_bdd::id all = data_bdd::T;
	for (int l : { -1, 0, 1 })
		for (int r : { -1, 0, 1 }) {
			if (l * r < 0) continue;
			const data_bdd::id placed = bdd.conj(
				order_literal(w, bdd, a, x, l),
				order_literal(w, bdd, x, b, r));
			all = bdd.conj(all, bdd.disj(bdd.neg(placed),
				order_literal(w, bdd, a, b, l ? l : r)));
		}
	return all;
}

// What quantify_slots remembers per slot and quantifier: the variables of the
// slot's relations, the op code of their quantification, and the one of
// quantify_slot.
struct slot_quantifier {
	std::vector<bool> vars;
	uint32_t relations = 0, slot = 0;
};
using slot_quantifiers = std::map<std::pair<size_t, bool>, slot_quantifier>;

// `f` with slot x of an order stream quantified over the values of the order.
// f reads x through its relations to other points. A choice of these
// relations is a place of x exactly when every two of the points agree with it
// (order_triangle): the order is dense and has no endpoints, so whatever lies
// strictly between the points below x and those above it is a value. The
// points x is not related to have no say, and no point has to be known to lie
// in one order with the others.
//
// The quantifier passes a variable that is none of x's relations, so below
// each such branch only the points still read there are asked: with all of
// them at once "when i, n outputs go up" pays for n points also where i does
// not hold.
inline data_bdd::id quantify_slot(const code_window& w, data_bdd& bdd,
	slot_quantifiers& known, data_bdd::id f, size_t x, bool exists)
{
	using id = data_bdd::id;
	auto [it, fresh] = known.try_emplace({ x, exists });
	auto& q = it->second;
	if (fresh) {
		q.vars.assign(w.vars(), false);
		for (size_t i = 0; i < w.rel_points.size(); ++i)
			if (w.rel_points[i].first == x || w.rel_points[i].second == x) {
				const size_t v = w.code_vars() + 2 * i;
				q.vars[v] = q.vars[v + 1] = true;
			}
		q.relations = bdd.quantify_op(q.vars, exists);
		q.slot = bdd.caller_op();
	}
	if (const id* r = bdd.recall(q.slot, f, data_bdd::F)) return *r;
	auto relates = [&](uint32_t v) { return v < q.vars.size() && q.vars[v]; };
	// the points a node relates x to, each set kept once
	using point_set = std::set<size_t>;
	std::set<point_set> sets;
	const point_set* none = &*sets.emplace().first;
	std::unordered_map<id, const point_set*> read;
	std::function<const point_set*(id)> beside = [&](id n) {
		if (n <= data_bdd::T) return none;
		if (auto r = read.find(n); r != read.end()) return r->second;
		const data_bdd::nd y = bdd.nodes[n];
		const point_set* lo = beside(y.lo);
		const point_set* hi = beside(y.hi);
		const bool mine = relates(y.var);
		if (lo != hi || mine) {
			point_set all = *lo;
			all.insert(hi->begin(), hi->end());
			if (mine) {
				const auto& r = w.rel_points[(y.var - w.code_vars()) / 2];
				all.insert(r.first == x ? r.second : r.first);
			}
			lo = &*sets.insert(std::move(all)).first;
		}
		read.emplace(n, lo);
		return lo;
	};
	// `n`, whose top variable is a relation of x
	auto here = [&](id n) {
		const point_set& ps = *beside(n);
		for (auto a = ps.begin(); a != ps.end(); ++a)
			for (auto b = std::next(a); b != ps.end(); ++b) {
				const id t = order_triangle(w, bdd, *a, x, *b);
				n = exists ? bdd.conj(n, t) : bdd.disj(n, bdd.neg(t));
			}
		return bdd.quantify_kept(n, q.vars, exists, q.relations);
	};
	std::function<id(id)> go = [&](id n) -> id {
		if (n <= data_bdd::T) return n;
		if (bdd.full) return data_bdd::F;
		if (const id* r = bdd.recall(q.slot, n, data_bdd::F)) return *r;
		if (beside(n)->empty()) return n;
		const data_bdd::nd y = bdd.nodes[n];
		id r;
		if (relates(y.var)) r = here(n);
		else {
			// what x's place says of two points may read variables before y's
			const id lo = go(y.lo), hi = go(y.hi);
			r = y.var < std::min(bdd.nodes[lo].var, bdd.nodes[hi].var)
				? bdd.mk(y.var, lo, hi)
				: bdd.ite(bdd.var(y.var), hi, lo);
		}
		if (!bdd.full) bdd.remember(q.slot, n, data_bdd::F, r);
		return r;
	};
	const id r = go(f);
	// also when f does not read x, which go() finds by a walk of f
	if (!bdd.full) bdd.remember(q.slot, f, data_bdd::F, r);
	return r;
}

// `f` with the slots `chosen` picks quantified, one after the other, the one
// related to the fewest points first and among equals the last: a slot leaves
// the points it is related to related to each other.
template <typename Chosen>
data_bdd::id quantify_slots(const code_window& w, data_bdd& bdd,
	slot_quantifiers& known, data_bdd::id f, Chosen&& chosen, bool exists)
{
	// per point, the points f may relate it to
	std::map<size_t, std::set<size_t>> related;
	for (uint32_t v : bdd.support(f)) {
		// the relation variables only: the conditions on the constants come
		// after them and read no point
		if (v < w.code_vars() || v >= w.cell_vars()) continue;
		const auto [p, q] = w.rel_points[(v - w.code_vars()) / 2];
		related[p].insert(q);
		related[q].insert(p);
	}
	while (!bdd.full) {
		size_t x = SIZE_MAX;
		for (const auto& [p, ps] : related)
			if (chosen(p) && (x == SIZE_MAX
				|| ps.size() <= related.at(x).size())) x = p;
		if (x == SIZE_MAX) break;
		f = quantify_slot(w, bdd, known, f, x, exists);
		const std::set<size_t> beside = std::move(related.at(x));
		related.erase(x);
		for (size_t p : beside) {
			auto& ps = related[p];
			ps.insert(beside.begin(), beside.end());
			ps.erase(p);
			ps.erase(x);
		}
	}
	return f;
}

// An equality involving an output of the step can be read as one test.
// Its variable follows the window, and its definition reads the ordinary
// bits of the codes. Only labels and moves keep these variables.
struct code_equalities {
	using id = data_bdd::id;
	struct test {
		id definition;
		// One bit of each slot. A slot is always taken out as a whole.
		uint32_t a, b;
	};
	std::vector<test> tests;
	std::optional<uint32_t> separation;

	// Substitute the tests in by. An empty map unfolds every definition.
	id expand(data_bdd& bdd, uint32_t base, id f,
		const std::map<uint32_t, id>& by = {}) const
	{
		return bdd.composed(f, [&](uint32_t v) {
			if (by.empty() && v >= base) return tests[v - base].definition;
			const auto at = by.find(v);
			return at == by.end() ? bdd.var(v) : at->second;
		});
	}

	// Tests sharing a slot are one group. If f reads only whether some
	// test of each group holds, its tests can be quantified as bits.
	// Fresh codes miss them all, and an open slot can meet any one.
	// A group also read bit by bit needs its definitions.
	id separate(data_bdd& bdd, const code_window& w, id f) {
		if (tests.empty() || f <= data_bdd::T || bdd.full) return f;
		if (!separation) separation = bdd.caller_op();
		if (const id* r = bdd.recall(*separation, f, data_bdd::F)) return *r;
		const uint32_t base = w.vars();
		const auto used = bdd.support(f);
		if (used.empty() || *used.rbegin() < base) return f;
		union_find_by_less<uint32_t> slots;
		for (uint32_t v : used) if (v >= base) {
			const auto& t = tests[v - base];
			slots.merge(t.a, t.b);
		}
		std::set<uint32_t> bits;
		std::map<uint32_t, std::vector<uint32_t>> groups;
		for (uint32_t v : used) {
			if (v >= base) groups[slots.root(tests[v - base].a)].push_back(v);
			else if (v < w.code_vars()) {
				const auto [s, k] = w.slot(v);
				const uint32_t a = w.var(s, k, 0);
				if (slots.contains(a)) bits.insert(slots.root(a));
			}
		}
		std::map<uint32_t, id> coupled;
		for (const auto& [g, vs] : groups) {
			if (!bits.contains(g)) {
				if (vs.size() == 1) continue;
				// Give the first test the union, the others false.
				id any = data_bdd::F;
				std::map<uint32_t, id> by;
				for (auto it = vs.rbegin(); it != vs.rend(); ++it) {
					any = bdd.mk(*it, any, data_bdd::T);
					by[*it] = data_bdd::F;
				}
				by[vs.front()] = any;
				if (expand(bdd, base, f, by) == f) continue;
			}
			for (uint32_t v : vs) coupled[v] = tests[v - base].definition;
		}
		const id out = coupled.empty() ? f : expand(bdd, base, f, coupled);
		if (!bdd.full) bdd.remember(*separation, f, data_bdd::F, out);
		return out;
	}

	void mark(std::vector<bool>& open) const {
		if (tests.empty()) return;
		const size_t base = open.size();
		open.resize(base + tests.size());
		for (size_t i = 0; i < tests.size(); ++i)
			open[base + i] = open[tests[i].a] || open[tests[i].b];
	}
};

// Regions as BDDs over the codes of a code_window.
// With formula regions to follow (`route`), codes that need more than
// 2^23 nodes leave the game to them. The codes built again and a program
// that needs codes alone have no such bound. A full memo is emptied,
// which costs recomputation only. In a bounded trial (data_game_work_scope)
// the bound of 2^23 nodes holds whether or not formula regions follow, the
// memo is bounded by the work the trial is given, and a full memo gives the
// codes up.
// The command checks its limits as the BDD grows. Reaching the time or
// memory limit of the command ends the command.
// A turn of the codes (solve_data_game) also bounds how often its table is
// collected, 0 for no bound: from the second time on at least an eighth of
// the table was made anew in between, so a turn makes a bounded number of nodes
// and does not go round in a table that is just large enough.
struct data_game_bdd_size {
	size_t nodes, memo;
	size_t collections = 0;
	// whether a full memo gives the codes up instead (data_game_work_scope)
	bool memo_bound = false;
};
// Sets data_game_most_work while it lives.
struct data_game_work_scope : scoped_value<size_t> {
	explicit data_game_work_scope(size_t most)
		: scoped_value(data_game_most_work, most) {}
};
// While alive, the next game solved on this thread, and no game inside it, has
// another way to its winner, true for the system: it is asked where neither the
// codes nor formulas without quantifiers found one (solve_data_game).
using data_game_question = std::function<std::optional<bool>()>;
inline thread_local const data_game_question* data_game_asked = nullptr;
struct data_game_question_scope : scoped_value<const data_game_question*> {
	explicit data_game_question_scope(const data_game_question& question)
		: scoped_value(data_game_asked, question ? &question : nullptr) {}
};
inline data_game_bdd_size data_game_bdd_caps(bool route) {
	constexpr size_t default_nodes = size_t{1} << 23;
	constexpr size_t default_memo = size_t{1} << 25;
	if (data_game_test_max_nodes)
		return { data_game_test_max_nodes, default_memo };
	if (data_game_most_work)
		return { default_nodes, data_game_most_work, 0, true };
	return { route ? default_nodes : 0, default_memo };
}

template <NodeType node>
struct code_regions {
	using tau = tree<node>;
	using region = data_bdd::id;
	using arena = data_arena<node>;
	const arena& a;
	const code_window& w;
	data_bdd bdd;
	// failed, for a reason other than a full table
	bool declined = false;
	bool failed = false;
	// gave up for want of nodes, with the table full
	bool ran_out = false;
	// Whether the codes gave up for want of nodes.
	bool out_of_room() const { return ran_out || (failed && !declined); }
	// Reports of the checks that answer through `failed`; merged by the caller.
	report rep;
	std::vector<region> labels;           // per vertex, per edge
	std::vector<size_t> edge_base;
	// The regions of the parts of labels read so far, while init() reads
	// them: labels share most of their parts, and a comparison may cost a
	// normalization per value.
	subtree_unordered_map<node, region> parts_read;
	code_equalities equalities;
	std::map<region, uint32_t> test_of;
	bool defer_equalities = false;
	// whether some comparison is read otherwise when they are deferred
	bool two_readings = false;
	// the slots of order streams quantified so far (quantify_slots)
	slot_quantifiers slots;
	// per slot (stream, step back) of a class code with conditions, the
	// codes whose class the constants let exist (availability)
	std::map<std::pair<size_t, size_t>, region> available;
	// per (step back, inputs, exists) of quantify_step: step_vars and the
	// op code its quantification is remembered under, and the op code of
	// renaming by w.shift. pre() quantifies and renames by them at every
	// vertex of every round, and the lookup of a code reads its whole key.
	std::map<std::tuple<size_t, bool, bool>,
		std::pair<std::vector<bool>, uint32_t>> step_ops;
	std::optional<uint32_t> shift_op;
	// of the sets: per group and stage, its cells as parts of those of the
	// stage before; per variable of a cell of the values kept, what says at
	// this step that it is not empty at the next one; and the regions
	// shifted() has moved since the last collect()
	std::map<std::pair<size_t, int>, region> set_parts;
	std::map<uint32_t, region> next_cells;
	std::unordered_map<region, region> moved;

	// whether formula regions follow (below)
	bool route;
	// whether they follow in the same call of solve_data_game, which
	// builds the codes again without bounds, or has its caller do so, when
	// they leave the game open
	bool formulas_next = false;
	// the most value combinations `tabulate` substitutes for a comparison
	size_t tabulate_max;
	// a bound of the route gave the codes up: a comparison of more value
	// combinations than tabulate_max, or a product, a quotient or a quantifier
	// past its share of the table
	bool bounded_out = false;
	// while a quantifier in an atom is read (quantified), the group whose
	// layers hold the bits of its variable
	std::optional<size_t> bound_group;

	// 0 for either cap is no bound; for the nodes, as many as an id names.
	// With `on_route`, formula regions follow, a comparison of more than
	// data_game_tabulate_max value combinations is left to them, and so is
	// a product or a quotient that grows past a quarter of the table.
	code_regions(const arena& ar, const code_window& win, size_t max_nodes,
		size_t max_memo, bool on_route, bool memo_bound = false)
		: a(ar), w(win), bdd(max_nodes && max_nodes < data_bdd::max_ids
			? max_nodes : data_bdd::max_ids, max_memo,
			memo_bound ? data_bdd::memo_policy::give_up
				: data_bdd::memo_policy::clear),
		route(on_route),
		tabulate_max(route ? data_game_tabulate_max : SIZE_MAX) {}

	// The most nodes live while a product or a quotient is built: on the
	// route, a quarter of the table more than now, as either may grow the
	// BDD exponentially; else the table alone bounds it.
	size_t product_cap() const {
		return route ? bdd.size() + bdd.max_nodes / 4 : SIZE_MAX;
	}
	// The same for x * y (`product`), x / y or x % y. Formula regions ask
	// cvc5 about two wide values at once, in less time than it takes to fill
	// a quarter of the table. A call that asks for the codes alone, for a
	// machine say, has no formulas to turn to and keeps the quarter.
	size_t product_cap(const bit_circuits::bits& x,
		const bit_circuits::bits& y, bool product) const
	{
		return formulas_next ? bdd.size() + bit_circuits::worthwhile_nodes(
			x, y, product, bdd.max_nodes / 4) : product_cap();
	}

	// The region operations data_game_solver calls, as in formula_regions.
	region top() { return data_bdd::T; }
	region bottom() { return data_bdd::F; }
	region conj(region x, region y) { return check(bdd.conj(x, y)); }
	region disj(region x, region y) { return check(bdd.disj(x, y)); }
	region minus(region x, region y) {
		return check(bdd.conj(x, bdd.neg(y)));
	}
	bool empty(region r) { return r == data_bdd::F; }
	// `r`, failing the regions when the table is full.
	region check(region r) {
		if (bdd.full) failed = true;
		return r;
	}

	// Whether the last work failed only for want of nodes, so that it may
	// be redone after a collect() that makes room for it.
	bool out_of_nodes() const { return bdd.full && !declined; }
	bool wants_collect() const { return bdd.wants_collect(); }

	// Frees the nodes that neither the labels nor the regions `each_root`
	// marks reach. After a full table the kept conditions of the classes go
	// too, as they may have been computed while full, and `failed` is cleared:
	// the caller redoes the work that ran out, or fails.
	template <typename Roots>
	void collect(Roots&& each_root) {
		parts_read.clear();
		if (bdd.full) {
			available.clear();
			set_parts.clear();
			next_cells.clear();
			failed = declined;
		}
		moved.clear();
		bdd.collect([&](auto&& mark) {
			for (region l : labels) mark(l);
			for (const auto& t : equalities.tests) mark(t.definition);
			for (const auto& [_, c] : available) mark(c);
			for (const auto& [_, c] : set_parts) mark(c);
			for (const auto& [_, c] : next_cells) mark(c);
			each_root(mark);
		});
	}

	// Extend a cube one bit at a time, in the order of the code.
	region with_code(region cube, size_t s, size_t k, size_t c) {
		for (size_t b = 0; b < w.streams[s].width; ++b)
			cube = bdd.conj(cube, bdd.var(w.var(s, k, b), c >> b & 1));
		return cube;
	}

	// A move quantifies over every bit pattern, including spare ones.
	region on_classes(size_t s, size_t k, const auto& when) {
		const auto& x = w.streams[s];
		region r = data_bdd::F;
		for (size_t c = 0; c < x.patterns(); ++c) {
			const region f = when(x.table.row(c));
			if (f != data_bdd::F) r = bdd.disj(r, with_code(f, s, k, c));
		}
		return r;
	}

	region availability(size_t s, size_t k) {
		if (auto it = available.find({ s, k }); it != available.end())
			return it->second;
		const region r = on_classes(s, k, [&](size_t row) {
			const size_t i = w.streams[s].table.condition[row];
			return i == SIZE_MAX ? data_bdd::T : bdd.var(w.cond_var(i));
		});
		if (!bdd.full) available.emplace(std::pair{ s, k }, r);
		return r;
	}

	// Whether point p is a slot of the chooser's streams at step t-k.
	bool chosen(size_t p, size_t k, bool inputs) const {
		const auto& x = w.points[p];
		return x.slot() && x.k == k && w.streams[x.s].input == inputs;
	}

	// The bits of the chooser's streams at step t-k.
	std::vector<bool> step_vars(size_t k, bool inputs) const {
		std::vector<bool> qs(w.vars(), false);
		for (size_t s = 0; s < w.streams.size(); ++s)
			if (w.streams[s].input == inputs)
				for (size_t b = 0; b < w.streams[s].width; ++b)
					qs[w.var(s, k, b)] = true;
		const auto st = inputs ? set_cells::inputs : set_cells::outputs;
		if (!k) for (const auto& g : w.sets) g.cells.mark_new(st, qs);
		if (!k && !inputs) equalities.mark(qs);
		return qs;
	}

	// `body` with the chooser's values at step t-k quantified: over the
	// codes, or, for order streams, over the places of their slots among the
	// points `body` relates them to (quantify_slots). A class code
	// with conditions is quantified over the codes whose class exists:
	// ex code (exists && body), all code (exists -> body). A slot `body`
	// does not read needs none, since for every value of the constants
	// some class exists. The sets of a step are quantified over the ways to
	// part the cells of the values known before them.
	region quantify_step(region body, size_t k, bool inputs, bool exists) {
		const auto st = inputs ? set_cells::inputs : set_cells::outputs;
		if (!w.sets.empty() && !k) {
			const auto used = bdd.support(body);
			for (size_t i = 0; i < w.sets.size(); ++i) {
				const auto& g = w.sets[i];
				bool read = false;
				for (size_t c = 0; g.cells.adds_values(st) && !read
					&& c < g.cells.cells(st); ++c)
						read = used.contains(g.cells.var(st, c));
				if (!read) continue;
				auto it = set_parts.find({ i, st });
				if (it == set_parts.end()) it = set_parts.emplace(
					std::pair{ i, static_cast<int>(st) },
					g.cells.parts(bdd, st)).first;
				body = exists ? bdd.conj(body, it->second)
					: bdd.disj(bdd.neg(it->second), body);
			}
		}
		if (!w.conditions.empty()) {
			const auto used = bdd.support(body);
			for (size_t s = 0; s < w.streams.size(); ++s) {
				const auto& x = w.streams[s];
				if (x.input != inputs || x.table.condition.empty()) continue;
				bool read = false;
				for (size_t b = 0; b < x.width && !read; ++b)
					read = used.contains(w.var(s, k, b));
				if (!read) continue;
				const region e = availability(s, k);
				body = exists ? bdd.conj(body, e)
					: bdd.disj(bdd.neg(e), body);
			}
		}
		auto it = step_ops.find({ k, inputs, exists });
		if (it == step_ops.end()) {
			std::vector<bool> qs = step_vars(k, inputs);
			const uint32_t op = bdd.quantify_op(qs, exists);
			it = step_ops.emplace(std::tuple{ k, inputs, exists },
				std::pair{ std::move(qs), op }).first;
		}
		if (!k && !inputs) body = equalities.separate(bdd, w, body);
		body = bdd.quantify_kept(body, it->second.first, exists,
			it->second.second);
		if (!w.has_order()) return body;
		return quantify_slots(w, bdd, slots, body, [&](size_t p) {
			return chosen(p, k, inputs); }, exists);
	}

	// `r` with every variable moved by w.shift, as data_bdd::rename_kept. A
	// cell of the values a step keeps is a union of cells of the step before.
	region shifted(region r, bool& ok) {
		if (!w.sets.empty()) return shifted_sets(r, ok);
		if (!shift_op) shift_op = bdd.rename_op(w.shift);
		return bdd.rename_kept(r, w.shift, ok, *shift_op);
	}

	region shifted_sets(region r, bool& ok) {
		if (next_cells.empty()) for (const auto& g : w.sets) {
			// the values kept, by the numbers they have a step earlier
			std::vector<size_t> from;
			for (size_t i = 0; i < g.cells.values[set_cells::kept]; ++i) {
				if (i < g.constants) { from.push_back(i); continue; }
				auto [s, k] = g.slots[i - g.constants];
				from.push_back(g.value(s, k - 1));
			}
			for (size_t c = 0; c < g.cells.cells(set_cells::kept); ++c)
				next_cells[g.cells.var(set_cells::kept, c)] = g.cells.some(
					bdd, set_cells::outputs, [&](size_t p) {
						for (size_t i = 0; i < from.size(); ++i)
							if ((p >> from[i] & 1) != (c >> i & 1))
								return false;
						return true; });
		}
		const region out = bdd.composed(r, [&](uint32_t v) {
			if (auto it = next_cells.find(v); it != next_cells.end())
				return it->second;
			return w.shift[v] == data_bdd::leaf ? data_bdd::leaf
				: bdd.var(w.shift[v]);
		}, moved);
		ok = ok && out != data_bdd::leaf;
		return ok ? out : data_bdd::F;
	}

	// A comparison of the sets of group `g`.
	std::optional<region> compare_sets(tref cmp,
		const code_window::set_group& g)
	{
		auto at = set_cells::kept;
		size_t n = 0;
		auto leaf = [&](tref b) -> std::optional<std::vector<bool>> {
			std::vector<bool> in(n);
			tref v = tau::get(b).first();
			if (!is_child<node, tau::io_var>(v)) {
				const auto it = std::ranges::find_if(g.named, [&](const auto& x) {
					return tau::subtree_equals(x.first->get(), b); });
				if (it == g.named.end()) return std::nullopt;
				for (size_t c = 0; c < n; ++c)
					in[c] = it->second[c % g.atoms.size()];
				return in;
			}
			const size_t i = g.value(w.stream_of<node>(v),
				static_cast<size_t>(get_io_var_shift<node>(v)));
			if (i >= g.constants + g.slots.size()) return std::nullopt;
			while (g.cells.values[at] <= i)
				at = static_cast<set_cells::stage>(at + 1);
			for (size_t c = 0; c < n; ++c) in[c] = c >> i & 1;
			return in;
		};
		std::vector<bool> differ;
		bool none;
		// first the stage that knows every value it reads, then its cells
		if (!set_comparison<node>(cmp, 0, leaf, differ, none))
			return std::nullopt;
		n = g.cells.cells(at);
		if (!set_comparison<node>(cmp, n, leaf, differ, none))
			return std::nullopt;
		const region r = g.cells.some(bdd, at,
			[&](size_t c) { return differ[c]; });
		return none ? bdd.neg(r) : r;
	}

	// The value of io_var `v` equals the constant `c`, or the value of io_var
	// `u`, or its complement with `flip`.
	region code_eq(tref v, int c, tref u, bool flip = false) {
		const size_t s = w.stream_of<node>(v);
		const size_t k = (size_t)get_io_var_shift<node>(v);
		const size_t s2 = u ? w.stream_of<node>(u) : s;
		const size_t k2 = u ? (size_t)get_io_var_shift<node>(u) : k;
		const auto& x = w.streams[s];
		region r = data_bdd::T;
		if (!u) r = with_code(r, s, k, x.code_for_name(static_cast<size_t>(c)));
		else for (size_t b = 0; b < x.width; ++b) {
			const region p = bdd.var(w.var(s, k, b));
			const region q = bdd.var(w.var(s2, k2, b), !(flip && b + 1 == x.width));
			r = bdd.conj(r, bdd.disj(bdd.conj(p, q),
				bdd.conj(bdd.neg(p), bdd.neg(q))));
		}
		// A forced copy reads its name straight from the bits (first_number).
		if (bdd.full || r <= data_bdd::T || x.tid == w.copy_type
			|| ((k || x.comparisons < 2) && (k2 || w.streams[s2].comparisons < 2)))
				return r;
		two_readings = true;
		if (!defer_equalities) return r;
		const uint32_t base = w.vars();
		if (equalities.tests.size() >= data_bdd::freed - base) return r;
		const uint32_t next = base + (uint32_t)equalities.tests.size();
		auto [it, fresh] = test_of.try_emplace(r, next);
		if (fresh) equalities.tests.push_back(
			{ r, w.var(s, k, 0), w.var(s2, k2, 0) });
		return bdd.var(it->second);
	}

	// A comparison over streams whose codes are their values, tabulated by
	// substituting each combination of values and normalizing; nullopt
	// past tabulate_max combinations, where the game takes formula regions
	// instead (bounded_out).
	std::optional<region> tabulate(tref cmp, const trefs& vs) {
		struct slot { tref var; size_t s, k; trefs values; };
		std::vector<slot> vars;
		size_t combinations = 1;
		for (tref v : vs) {
			if (std::any_of(vars.begin(), vars.end(),
				[&](auto& x) { return tau::subtree_equals(x.var, v); }))
					continue;
			const size_t s = w.stream_of<node>(v);
			const auto& table = w.streams[s].table;
			if (table.class_var) return class_comparison(cmp, vs);
			const size_t tid = find_ba_type<node>(v);
			slot x{ v, s, (size_t)get_io_var_shift<node>(v), {} };
			if (w.streams[s].two) x.values = { build_bf_f_type<node>(tid),
				build_bf_t_type<node>(tid) };
			else for (const auto& e : table.rows)
				x.values.push_back(e->get());
			if (x.values.empty()) return std::nullopt;
			if (combinations > tabulate_max / x.values.size()) {
				bounded_out = true;
				return std::nullopt;
			}
			combinations *= x.values.size();
			vars.push_back(std::move(x));
		}
		region r = data_bdd::F;
		for (size_t val = 0; val < combinations; ++val) {
			check_limits();
			subtree_map<node, tref> m;
			region cube = data_bdd::T;
			size_t rest = val;
			for (const auto& x : vars) {
				const size_t c = rest % x.values.size();
				rest /= x.values.size();
				m.emplace(x.var, tau::trim(x.values[c]));
				cube = with_code(cube, x.s, x.k, c);
			}
			auto holds = normalized_truth<node>(rewriter::replace<node>(cmp, m), rep);
			if (!holds) return std::nullopt;
			if (*holds) r = bdd.disj(r, cube);
		}
		return r;
	}

	// A comparison reading one slot of a class-coded stream: true on the
	// codes of the classes it holds in.
	std::optional<region> class_comparison(tref cmp, const trefs& vs) {
		for (tref v : vs)
			if (!tau::subtree_equals(v, vs[0])) return std::nullopt;
		const size_t s = w.stream_of<node>(vs[0]);
		const size_t k = (size_t)get_io_var_shift<node>(vs[0]);
		const auto& table = w.streams[s].table;
		const size_t i = code_window::term_index<node>(table.shapes,
			table.template shape<node>(cmp, vs[0]));
		if (i == table.shapes.size()) return std::nullopt;
		return on_classes(s, k, [&](size_t row) {
			return table.holds[row][i] ? data_bdd::T : data_bdd::F;
		});
	}

	using bits = bit_circuits::bits;

	// The bits of `term`, a term over streams of modular type `type` and
	// width `n`, least significant first; nullopt for an operator the
	// circuits do not cover, or a product or a quotient that outgrows its
	// share of the BDD.
	std::optional<bits> blast(tref term, circuit_type<node> type) {
		const size_t n = type.width;
		const auto& b = tau::get(term);
		if (!n || !b.is(tau::bf) || b.children_size() != 1) return std::nullopt;
		auto word = [n](auto digit) {
			bits out(n);
			for (size_t i = 0; i < n; ++i) out[i] = digit(i);
			return out;
		};
		if (is_child<node, tau::io_var>(b.first())) {
			tref v = b.first();
			auto it = w.index.find(get_var_name<node>(v));
			if (it == w.index.end()) return std::nullopt;
			if (circuit_width<node>(w.streams[it->second]) != n)
				return std::nullopt;
			const size_t k = (size_t)get_io_var_shift<node>(v);
			return word([&](size_t i) { return bdd.var(w.var(it->second, k, i)); });
		}
		const auto& op = tau::get(b.first());
		const auto nt = op.value.nt;
		// the variable of a quantifier around the comparison
		if (op.is(tau::variable) && bound_group) {
			const size_t i = w.template bound_at<node>(*bound_group,
				b.first());
			if (i != SIZE_MAX) {
				if (w.bound[i].width != n) return std::nullopt;
				return word([&](size_t j) { return bdd.var(w.bound_var(i, j)); });
			}
		}
		// an uninterpreted constant: the variables of its bits' conditions
		if (op.is(tau::variable) && op.child_is(tau::uconst_name)) {
			for (const auto& [c, cs] : w.constant_bits) {
				if (!tau::subtree_equals(c->get(), term) || cs.size() != n)
					continue;
				return word([&](size_t i) { return bdd.var(w.cond_var(cs[i])); });
			}
			return std::nullopt;
		}
		if (circuit_type<node>::literal(op)) {
			const auto c = modular_code<node>(type.tid, term);
			if (!c) return std::nullopt;
			return word([&](size_t i) { return *c >> i & 1 ? data_bdd::T : data_bdd::F; });
		}
		// A floating-point operation: its operands have types of their own.
		if (nt == tau::bf_float_op) {
			std::vector<bits> xs;
			for (tref c : op.children()) {
				auto x = blast(c, circuit_type<node>::of(c));
				if (!x) return std::nullopt;
				xs.push_back(std::move(*x));
			}
			auto out = float_core::circuit(bdd, float_core::call::unpack(
				op.value.data), xs, product_cap());
			if (!out && !bdd.full) bounded_out = true;
			return out;
		}
		if (op.children_size() == 1) {
			// A cast drops the high bits or adds zeros: one that copies the top
			// bit of a signed value is written with others (bv_lowering.h).
			const tref c = op.first();
			if (nt == tau::bf_cast) {
				auto x = blast(c, circuit_type<node>::of(c));
				if (x) x->resize(n, data_bdd::F);
				return x;
			}
			if (nt == tau::bf_parenthesis) return blast(c, type);
			if (nt != tau::bf_neg) return std::nullopt;
			auto x = blast(c, type);
			if (x) for (auto& e : *x) e = bdd.neg(e);
			return x;
		}
		if (op.children_size() != 2) return std::nullopt;
		auto x = blast(op.first(), type);
		if (!x) return std::nullopt;
		auto y = blast(op.second(), type);
		if (!y) return std::nullopt;
		auto bitwise = [&](auto f) {
			for (size_t i = 0; i < n; ++i) (*x)[i] = f((*x)[i], (*y)[i]);
			return std::move(*x);
		};
		switch (nt) {
		case tau::bf_and: return bitwise([&](region p, region q) {
			return bdd.conj(p, q); });
		case tau::bf_or: return bitwise([&](region p, region q) {
			return bdd.disj(p, q); });
		case tau::bf_xor: return bitwise([&](region p, region q) {
			return bdd.exor(p, q); });
		case tau::bf_nand: return bitwise([&](region p, region q) {
			return bdd.neg(bdd.conj(p, q)); });
		case tau::bf_nor: return bitwise([&](region p, region q) {
			return bdd.neg(bdd.disj(p, q)); });
		case tau::bf_xnor: return bitwise([&](region p, region q) {
			return bdd.iff(p, q); });
		case tau::bf_add: return bit_circuits::add(bdd, *x, *y);
		case tau::bf_sub: return bit_circuits::sub(bdd, *x, *y);
		case tau::bf_mul:
		case tau::bf_div:
		case tau::bf_mod: {
			bits out, rest;
			const bool product = nt == tau::bf_mul;
			const size_t cap = product_cap(*x, *y, product);
			const bool fit = product ? bit_circuits::mul(bdd, *x, *y, cap, out)
				: bit_circuits::divide(bdd, *x, *y, cap, out, rest);
			if (!fit) {
				if (!bdd.full) bounded_out = true;
				return std::nullopt;
			}
			if (nt == tau::bf_mod) return rest;
			return out;
		}
		case tau::bf_shl:
		case tau::bf_shr: return bit_circuits::shifted(bdd, *x, *y, nt == tau::bf_shl);
		case tau::bf_min:
		case tau::bf_max: {
			const region take_y = nt == tau::bf_min ? bit_circuits::less(bdd, *y, *x)
				: bit_circuits::less(bdd, *x, *y);
			return bit_circuits::select(bdd, take_y, *y, *x);
		}
		default: return std::nullopt;
		}
	}

	// Both representations have a strict comparison and equality.
	// For <=, a circuit can negate the reverse comparison, whereas a
	// relation reads the two cases directly. Ask only for the sign needed.
	std::optional<region> comparison(const auto& op, const auto& literal,
		const auto& at_most)
	{
		const auto nt = op.value.nt;
		if (nt == tau::bf_interval) {
			if (op.children_size() != 3) return std::nullopt;
			return bdd.conj(at_most(0, 1), at_most(1, 2));
		}
		if (op.children_size() != 2) return std::nullopt;
		switch (nt) {
		case tau::bf_eq: return literal(0);
		case tau::bf_neq: return bdd.neg(literal(0));
		case tau::bf_lt: return literal(-1);
		case tau::bf_nlt: return bdd.neg(literal(-1));
		case tau::bf_gt: return literal(1);
		case tau::bf_ngt: return bdd.neg(literal(1));
		case tau::bf_lteq: return at_most(0, 1);
		case tau::bf_nlteq: return at_most(0, 1, true);
		case tau::bf_gteq: return at_most(1, 0);
		case tau::bf_ngteq: return at_most(1, 0, true);
		default: return std::nullopt;
		}
	}

	// A comparison over streams of one modular type as a circuit.
	std::optional<region> blast_comparison(tref cmp, const trefs& vars) {
		if (vars.empty() && !bound_group) return std::nullopt;
		const auto& op = tau::get(cmp)[0];
		const auto type = circuit_type<node>::comparison(op,
			vars.empty() ? nullptr : &w.streams[w.stream_of<node>(vars[0])]);
		if (!type.width) return std::nullopt;
		std::vector<bits> xs;
		xs.reserve(op.children_size());
		for (tref side : op.children()) {
			auto x = blast(side, type);
			if (!x || bdd.full) return std::nullopt;
			xs.push_back(std::move(*x));
		}
		auto literal = [&](int r) {
			if (!r) return bit_circuits::same(bdd, xs[0], xs[1]);
			return r < 0 ? bit_circuits::less(bdd, xs[0], xs[1])
				: bit_circuits::less(bdd, xs[1], xs[0]);
		};
		return comparison(op, literal, [&](size_t i, size_t j, bool negate = false) {
			const region greater = bit_circuits::less(bdd, xs[j], xs[i]);
			return negate ? greater : bdd.neg(greater);
		});
	}

	// An order comparison over order streams and constants.
	std::optional<region> order_comparison(tref cmp) {
		const auto& op = tau::get(cmp)[0];
		std::vector<size_t> ps;
		ps.reserve(op.children_size());
		for (size_t i = 0; i < op.children_size(); ++i) {
			const size_t p = order_point<node>(w, op.child(i));
			if (p == SIZE_MAX) return std::nullopt;
			ps.push_back(p);
		}
		auto lit = [&](size_t i, size_t j, int r) {
			return order_literal(w, bdd, ps[i], ps[j], r);
		};
		return comparison(op, [&](int r) { return lit(0, 1, r); },
			[&](size_t i, size_t j, bool negate = false) {
				const region le = bdd.disj(lit(i, j, -1), lit(i, j, 0));
				return negate ? bdd.neg(le) : le;
			});
	}

	// The atom, or the part of one, `f` whose head is a quantifier over the
	// values of a modular type: its scope read with the bits of the variable as
	// variables of the BDD, and quantified over them; nullopt when the variable
	// has no bits, or the scope is no combination of comparisons the circuits
	// read. What the scope reads of such a variable is remembered while the
	// outermost quantifier of an atom is read and no longer: the same text in an
	// atom over another group reads other bits.
	//
	// Where formula regions follow, one that grows past a bound is left to them:
	// a product of two bound values, say, which a solver may see through at once.
	std::optional<region> quantified(tref f) {
		if (w.bound.empty()) return std::nullopt;
		if (!bound_group) {
			tref v = tau::get(f).find_top(is_child<node, tau::io_var>);
			if (!v) return std::nullopt;
			struct atom_scope {
				code_regions& c;
				subtree_unordered_map<node, region> read;
				size_t limit;
				~atom_scope() {
					c.bound_group.reset();
					c.parts_read = std::move(read);
					c.bdd.limit = limit;
				}
			} scope{ *this, std::exchange(parts_read, {}), bdd.limit };
			bound_group = w.streams[w.stream_of<node>(v)].group;
			if (route) bdd.limit = std::min(bdd.limit, bdd.size()
				+ (formulas_next ? size_t{1} << 18 : bdd.max_nodes / 4));
			const bool was_full = bdd.full;
			auto r = quantified(f);
			if (bdd.full && !was_full && bdd.limit < bdd.max_nodes
				&& bdd.size() >= bdd.limit)
			{
				bdd.full = false;
				bounded_out = true;
				return std::nullopt;
			}
			return r;
		}
		const auto& q = tau::get(f)[0];
		const size_t i = w.template bound_at<node>(*bound_group, q.first());
		if (i == SIZE_MAX) return std::nullopt;
		auto scope = eval(q.second());
		if (!scope || bdd.full) return std::nullopt;
		std::vector<bool> chosen(w.vars(), false);
		for (size_t b = 0; b < w.bound[i].width; ++b)
			chosen[w.bound_var(i, b)] = true;
		return bdd.quantify(*scope, chosen, q.is(tau::wff_ex));
	}

	// A label: a Boolean combination of comparisons and of quantifiers.
	std::optional<region> eval(tref f) {
		const auto& t = tau::get(f);
		if (t.equals_T()) return data_bdd::T;
		if (t.equals_F()) return data_bdd::F;
		if (!t.has_child()) return std::nullopt;
		if (auto it = parts_read.find(f); it != parts_read.end())
			return it->second;
		auto r = eval_new(f);
		// A full table has no value for any part. Reading on would keep none
		// either, and read a shared part again at each place it stands at.
		if (bdd.full) return std::nullopt;
		if (r) parts_read.emplace(f, *r);
		return r;
	}

	// A label with a child that parts_read does not hold.
	std::optional<region> eval_new(tref f) {
		const auto& t = tau::get(f);
		const auto nt = t[0].value.nt;
		const auto& op = t[0];
		auto sub = [&](size_t i) { return eval(op.child(i)); };
		if (nt == tau::wff_parenthesis) return sub(0);
		// A label disjoins its cubes one nesting level each, so a chain of
		// one operator is walked with a stack: recursion on it overflows
		// the call stack for a game of many props.
		if (nt == tau::wff_and || nt == tau::wff_or) {
			// With no stream or condition there is one valuation.
			// Keep the binders together for the normalizer: a false
			// conjunct or a true disjunct can decide the whole label.
			if (w.streams.empty() && w.conditions.empty()
				&& t.find_top(is_logical_or_functional_quant<node>))
			{
				if (auto holds = decide_closed_formula<node>(f, rep))
					return *holds ? data_bdd::T : data_bdd::F;
				if (rep.has_error() || !time_budget_exhausted().empty())
					return std::nullopt;
			}
			region acc = nt == tau::wff_and ? data_bdd::T : data_bdd::F;
			auto join = [&](region x, region y) {
				return nt == tau::wff_and ? bdd.conj(x, y) : bdd.disj(x, y);
			};
			std::vector<region> tests;
			std::vector<tref> todo;
			for (size_t i = op.children_size(); i-- > 0; )
				todo.push_back(op.child(i));
			while (!todo.empty()) {
				tref c = todo.back();
				todo.pop_back();
				const auto& ct = tau::get(c);
				if (ct.has_child() && ct[0].value.nt == nt
					&& !parts_read.contains(c))
				{
					const auto& cop = ct[0];
					for (size_t i = cop.children_size(); i-- > 0; )
						todo.push_back(cop.child(i));
					continue;
				}
				auto x = eval(c);
				if (!x) return std::nullopt;
				if (!equalities.tests.empty() && *x > data_bdd::T
					&& bdd.nodes[*x].var >= w.vars()) tests.push_back(*x);
				else acc = join(acc, *x);
			}
			if (tests.empty()) return acc;
			// Build from the last variable back. Appending each test to
			// the end of a chain copies the prefix at every addition.
			std::ranges::sort(tests, std::ranges::greater{},
				[&](region x) { return bdd.nodes[x].var; });
			region tail = tests.front();
			for (size_t i = 1; i < tests.size(); ++i) tail = join(tail, tests[i]);
			return join(acc, tail);
		}
		if (is_connective(nt)) {
			std::vector<region> x;
			for (size_t i = 0; i < op.children_size(); ++i) {
				const auto v = sub(i);
				if (!v) return std::nullopt;
				x.push_back(*v);
			}
			return connective_value(nt, bdd, [&](size_t i) { return x[i]; });
		}
		++data_game_comparisons_read;
		// what a bound gives up here the values below may still tabulate
		const bool bounded = bounded_out;
		if (nt == tau::wff_ex || nt == tau::wff_all) {
			if (auto r = quantified(f)) return r;
			if (bdd.full) return std::nullopt;
		}
		const auto vars = t.select_top(is_child<node, tau::io_var>);
		// the circuits alone read the variable of a quantifier
		if (bound_group && reads_bound_value<node>(f))
			return blast_comparison(f, vars);
		// a comparison of constants alone is the variable of its condition
		if (vars.empty() && reads_constant<node>(f)) {
			const size_t i = code_window::term_index<node>(w.conditions, f);
			if (i < w.conditions.size()) return bdd.var(w.cond_var(i));
			return std::nullopt;
		}
		bool finite = true, circuit = true, order = true;
		for (tref v : vars) {
			const auto& x = w.streams[w.stream_of<node>(v)];
			if (x.set != SIZE_MAX) return compare_sets(f, w.sets[x.set]);
			finite = finite && x.finite();
			circuit = circuit && circuit_width<node>(x) != 0;
			order = order && x.order;
		}
		if (finite) {
			if (circuit) if (auto r = blast_comparison(f, vars)) return r;
			if (bdd.full) return std::nullopt;
			auto r = tabulate(f, vars);
			// a product past its share that the values tabulate gave
			// nothing up
			if (r) bounded_out = bounded;
			return r;
		}
		if (order) return order_comparison(f);
		bool equal, flip;
		auto sides = code_equality<node>(f, equal, flip, true);
		if (!sides) return std::nullopt;
		auto& [l, rr] = *sides;
		// only orbit codes tell the complement of a value
		if (flip && !w.streams[w.stream_of<node>(l.var)].complement_bit)
			return std::nullopt;
		for (auto* x : { &l, &rr })
			if (x->point) {
				auto c = w.template named_code<node>(
					find_ba_type<node>(x->point), x->point);
				if (!c) return std::nullopt;
				x->constant = *c;
			}
		region r;
		if (l.var && rr.var) r = code_eq(l.var, -1, rr.var, flip);
		else if (l.var) r = code_eq(l.var, rr.constant, nullptr);
		else if (rr.var) r = code_eq(rr.var, l.constant, nullptr);
		else r = l.constant == rr.constant ? data_bdd::T : data_bdd::F;
		return equal ? r : bdd.neg(r);
	}

	// Evaluates the label of every edge; false when one is not a Boolean
	// combination of comparisons the window reads.
	bool init() {
		if (!w.sets.empty() && !in_stages()) return false;
		for (const auto& x : a.v) {
			edge_base.push_back(labels.size());
			for (const auto& e : x.edges) {
				check_limits();
				std::optional<region> r;
				for (;;) {
					const size_t room = bdd.room();
					r = eval(e.label);
					if (r && !equalities.tests.empty()
						&& x.picks != arena::chooser::outputs)
							r = equalities.expand(bdd, w.vars(), *r);
					if (!out_of_nodes()) break;
					collect([](auto&&) {});
					if (!bdd.worth_redoing(room)) {
						ran_out = !declined;
						return false;
					}
				}
				if (bdd.full && !declined) ran_out = true;
				if (!r || bdd.full) return false;
				if (*r != data_bdd::T && *r != data_bdd::F)
					++data_game_labels_read;
				labels.push_back(*r);
			}
		}
		parts_read = {};
		test_of.clear();
		defer_equalities = false;
		return true;
	}

	// Whether every play chooses the inputs of a step, then its outputs, then
	// goes to the next step, as the stages of the sets do.
	bool in_stages() const {
		using chooser = typename arena::chooser;
		std::vector<std::optional<size_t>> known(a.v.size());
		std::vector<size_t> todo;
		auto reach = [&](size_t x, size_t stage) {
			if (!known[x]) known[x] = stage, todo.push_back(x);
			return *known[x] == stage;
		};
		bool ok = reach(a.init, set_cells::kept);
		for (const auto& l : a.layers)
			for (const auto& [x, y] : l.plays)
				ok = ok && reach(y, set_cells::kept);
		while (ok && !todo.empty()) {
			const auto& x = a.v[todo.back()];
			size_t at = *known[todo.back()];
			todo.pop_back();
			if (x.picks != chooser::none
				&& ++at != (x.picks == chooser::inputs ? set_cells::inputs
					: set_cells::outputs)) return false;
			for (const auto& e : x.edges) {
				// a sink, which a play never leaves, stands for every stage
				const auto& to = a.v[e.dst].edges;
				if (to.size() == 1 && to[0].dst == e.dst && !to[0].shift)
					continue;
				if (e.shift && at != set_cells::outputs) return false;
				ok = ok && reach(e.dst, e.shift ? size_t{ set_cells::kept } : at);
			}
		}
		return ok;
	}

	// A shift the table cannot rename declines the regions.
	std::optional<region> target(const typename arena::edge& e, region to,
		const std::vector<region>* C, region falls)
	{
		bool ok = true;
		if (e.shift) to = shifted(to, ok);
		if (!ok) { failed = declined = true; return std::nullopt; }
		if (!C) return to;
		region c = (*C)[e.dst];
		if (e.shift) {
			c = shifted(c, ok);
			if (!ok) failed = declined = true;
			c = ok ? bdd.conj(falls, c) : data_bdd::F;
		} else if (a.rests(e.dst)) c = data_bdd::F;
		return bdd.disj(to, c);
	}

	region pre(int p, size_t i, const std::vector<region>& Y,
		const std::vector<region>& G,
		const std::vector<region>* C = nullptr, region falls = data_bdd::F)
	{
		const auto& x = a.v[i];
		const bool mine = x.mover == p;
		region body = mine ? data_bdd::F : data_bdd::T;
		for (size_t j = 0; j < x.edges.size(); ++j) {
			const auto& e = x.edges[j];
			auto tgt = target(e, mine ? Y[e.dst] : bdd.disj(Y[e.dst],
				bdd.neg(G[e.dst])), C, falls);
			if (!tgt) return data_bdd::F;
			const region l = labels[edge_base[i] + j];
			body = mine ? bdd.disj(body, bdd.conj(l, *tgt))
				: bdd.conj(body, bdd.disj(bdd.neg(l), *tgt));
		}
		if (x.picks != arena::chooser::none)
			body = quantify_step(body, 0,
				x.picks == arena::chooser::inputs, mine);
		return check(body);
	}

	// The positions from which edge `j` of vertex `i` is taken into `Y`.
	region move(size_t i, size_t j, const std::vector<region>& Y,
		const std::vector<region>* C = nullptr, region falls = data_bdd::F)
	{
		const auto& e = a.v[i].edges[j];
		auto tgt = target(e, Y[e.dst], C, falls);
		if (!tgt) return data_bdd::F;
		return check(bdd.conj(labels[edge_base[i] + j], *tgt));
	}
	// As formula_regions::falling, of the streams whose codes are their bits.
	std::vector<region> falling() {
		std::vector<region> out;
		for (tref f : falling_comparisons<node>(a)) {
			const auto& s = w.streams[w.stream_of<node>(
				tau::get(f).find_top(is_child<node, tau::io_var>))];
			if (!s.blasted()) continue;
			if (auto x = eval(f); x && !bdd.full) out.push_back(*x);
		}
		return out;
	}

	// With the window given, membership is a nonempty intersection with
	// its codes. Otherwise every input must have a reply at each past step.
	// Only the conditions on constants remain.
	std::optional<region> before_start(region r) {
		if (a.start) {
			const auto here = eval(a.start->matches);
			if (!here || bdd.full) {
				if (bdd.full) ran_out = !declined;
				return std::nullopt;
			}
			r = bdd.conj(r, *here);
		}
		// Without a given window, leave a region that tells the earlier
		// sets apart to the formula regions.
		for (const auto& g : w.sets) {
			std::vector<bool> qs(w.vars(), false);
			for (size_t c = 0; c < g.cells.cells(set_cells::kept); ++c)
				qs[g.cells.var(set_cells::kept, c)] = true;
			const region p = g.cells.possible(bdd);
			const region some = bdd.quantify(bdd.conj(p, r), qs, true);
			const region every = a.start ? some
				: bdd.quantify(bdd.disj(bdd.neg(p), r), qs, false);
			if (bdd.full) {
				ran_out = !declined;
				return std::nullopt;
			}
			if (some != every) return std::nullopt;
			r = some;
		}
		for (size_t k = 1; k <= w.depth; ++k) {
			r = quantify_step(r, k, false, true);
			r = quantify_step(r, k, true, a.start != nullptr);
		}
		if (bdd.full) {
			ran_out = !declined;
			return std::nullopt;
		}
		return r;
	}
	// Whether the start reaches region `r`; nullopt when undecided.
	std::optional<bool> reached(region r) {
		auto q = before_start(r);
		if (!q) return std::nullopt;
		return *q != data_bdd::F;
	}

	// The formula over the uninterpreted constants that `r`, a region over
	// the conditions alone, stands for: each variable read as its
	// condition. nullptr when `r` reads a code.
	tref condition_formula(region r) {
		std::map<region, tref> memo;
		std::function<tref(region)> go = [&](region n) -> tref {
			if (n == data_bdd::T) return tau::_T();
			if (n == data_bdd::F) return tau::_F();
			if (auto it = memo.find(n); it != memo.end()) return it->second;
			const auto x = bdd.nodes[n];
			if (x.var < w.cond_var(0) || x.var >= w.vars()) return nullptr;
			tref lo = go(x.lo);
			tref hi = go(x.hi);
			if (!lo || !hi) return nullptr;
			tref e = w.conditions[x.var - w.cond_var(0)]->get();
			auto part = [](tref c, tref f) {
				if (tau::get(f).equals_F()) return tau::_F();
				if (tau::get(f).equals_T()) return c;
				return tau::build_wff_and(c, f);
			};
			tref a = part(e, hi), b = part(tau::build_wff_neg(e), lo);
			tref out = tau::get(a).equals_F() ? b : tau::get(b).equals_F()
				? a : tau::build_wff_or(a, b);
			memo.emplace(n, out);
			return out;
		};
		return go(r);
	}
};

// Zielonka's algorithm over the regions of `R`. With `record` set, it also
// keeps a winning strategy of the system: for each system vertex and edge,
// the positions (history, inputs and the outputs chosen) from which the
// system takes that edge. The strategy is positional and composed as in
// the proof of Zielonka's algorithm: in an attractor of the system, the
// moves into the part attracted earlier (a rank that decreases); in the
// vertices of the top priority when it is odd and the system wins the whole
// subgame, any move staying in the subgame; elsewhere the strategies of the
// subgames solved recursively. The domains of these pieces are disjoint, so
// their union is one strategy.
//
// The question is who wins the play from its start, not every position. Over
// bv[32] a stream that adds 3 at each step takes a given value from every
// position, the farthest 2^32 steps away, and an attractor adds one step a
// pass. So after 8, 16, 32, ... passes of an attractor of the whole game the
// start is asked for among the positions found so far (settles), and the game
// ends there when that settles it. Where the solver of the type answers every
// question of a pass (formula_regions::closed_type), a pass asks for a
// position from which some play of so many steps gets there, which is harder
// with each pass, and the start asks for one play: 0.4 s against 18 s after 8
// steps that halve a float. A verdict there asks after 1, 2 and 4 passes too.
// A strategy does not: it holds the moves of the passes made, and with fewer
// of them the solver may give another value to an output a step leaves free.
template <typename R>
struct data_game_solver {
	using region = typename R::region;
	using moves_t = std::vector<std::vector<region>>;
	R& r;
	size_t n;
	bool record;
	std::vector<std::vector<size_t>> preds;
	const typename R::arena& a;
	// Whether the game may end once its start is won.
	bool early;
	// whether it did: the regions solve_all() gives then settle the start,
	// and say nothing about the other positions
	bool settled = false;
	// the positions of the whole game known to be won by the environment and
	// by the system, before the attractor under way
	std::vector<region> sure[2];
	// All recursive subgames have the same vertices. The opening
	// layers are played separately, outside the steady game.
	std::vector<region> none, steady;
	// how often settles() may still look for a smaller set of goals, and how
	// often when asked before the eighth pass
	size_t trims = 4, first_trims = 4;
	// the deadline of the command: past it the command reaches its time
	// limit
	std::optional<std::chrono::steady_clock::time_point> deadline;
	// data_game_bdd_size::collections
	size_t most_collections = 0;

	// `keep_strategy` records the system's strategy. With `to_the_start` the
	// game may end once its start is won, for a caller that asks for nothing
	// else of the regions.
	data_game_solver(R& regions, bool keep_strategy,
		std::optional<std::chrono::steady_clock::time_point> until = {},
		bool to_the_start = false)
		: r(regions), n(regions.a.v.size()), record(keep_strategy), preds(n),
		a(regions.a),
		early(to_the_start && !data_game_test_whole_game), deadline(until)
	{
		none.assign(n, r.bottom());
		for (auto& x : sure) x = none;
		steady.assign(n, r.top());
		for (size_t i = 0; i < a.steady.size(); ++i)
			if (!a.steady[i]) steady[i] = r.bottom();
		for (size_t i = 0; i < n; ++i) {
			// i grows, so a repeated edge of i can only have left i as
			// the last entry; a scan of the whole list was quadratic in a
			// target many states share
			for (const auto& e : a.v[i].edges)
				if (preds[e.dst].empty() || preds[e.dst].back() != i)
					preds[e.dst].push_back(i);
		}
	}

	// The moves of the steps of a layer: with `left` steps of it to come
	// after a step, moves[at(left)] holds, for each vertex the layer plays
	// and each edge of its system vertex, in this order, the positions that
	// take the edge. From `from` on they come again every `period` steps,
	// when it is not 0.
	struct layer_moves {
		std::vector<std::vector<region>> moves;
		size_t from = 0, period = 0;
		size_t at(size_t left) const {
			return left < moves.size() ? left
				: from + (left - from) % period;
		}
	};
	// Without layers, `env` and `sys` are the regions of the vertices. With
	// layers, `sys` holds those of the system at the first step, and `env`
	// says nothing about a vertex that is not steady.
	struct won {
		std::vector<region> env, sys;
		moves_t moves;   // of the system, over its region
		std::vector<layer_moves> layers = {};
	};

	// Regions whose nodes can be freed: code_regions.
	static constexpr bool collects = requires (R& x) { x.out_of_nodes(); };

	// The regions the frames of solve() still need; each frame pushes its
	// own and pops them when it returns.
	std::vector<const std::vector<region>*> held;
	std::vector<const moves_t*> held_moves;
	struct frame {
		data_game_solver& s;
		size_t regions, moves;
		~frame() {
			s.held.resize(regions);
			s.held_moves.resize(moves);
		}
	};
	// Each search holds its own roots across calls to other searches.
	void hold(const std::vector<region>& x) { held.push_back(&x); }
	void hold(const moves_t& m) { held_moves.push_back(&m); }
	frame enter(const auto&... roots) {
		const size_t xs = held.size(), ms = held_moves.size();
		if constexpr (collects) (hold(roots), ...);
		return { *this, xs, ms };
	}

	void collect() {
		if constexpr (collects) {
			r.collect([&](auto&& mark) {
				auto all = [&](const std::vector<region>& X) {
					for (region x : X) mark(x);
				};
				for (const auto& x : sure) all(x);
				for (const auto* x : held) all(*x);
				for (const auto* m : held_moves)
					for (const auto& row : *m) all(row);
				if (falling) all(*falling);
			});
			if (most_collections && r.bdd.collections > most_collections)
				r.failed = true;
		}
	}

	// Empty moves for every edge of every system vertex when recording.
	moves_t no_moves() const {
		if (!record) return {};
		moves_t m(n);
		for (size_t i = 0; i < n; ++i)
			if (a.v[i].mover == 1) m[i].assign(a.v[i].edges.size(), r.bottom());
		return m;
	}
	// Adds the moves of `from` to those of `to`, edge by edge.
	void add_moves(moves_t& to, const moves_t& from) {
		for (size_t i = 0; i < from.size(); ++i)
			for (size_t j = 0; j < from[i].size(); ++j)
				to[i][j] = r.disj(to[i][j], from[i][j]);
	}

	// Whether every region of `X` is empty.
	bool empty(const std::vector<region>& X) {
		for (const auto& x : X) if (!r.empty(x)) return false;
		return true;
	}

	// What a step may meet that no play meets for ever, asked for once.
	std::optional<std::vector<region>> falling;

	// Many positions of an attractor at once. Where player `p` can force each
	// play from `C` into `Y`, or to stay in `C` with a quantity that falls at
	// each step, the play is in `Y` some day, since the quantity falls only so
	// often: `C` belongs to the attractor, however many steps that takes. The
	// largest such `C` is a fixpoint of its own, taken a round at a time in
	// turn with those of the attractor, for one quantity after the other. It
	// may be empty, or a part of the attractor only, so it never ends it.
	struct falling_part {
		std::vector<region> C;
		size_t of = 0, useless = 0, wait = 8;
	};
	// One round; whether `Y` grew.
	bool fall(int p, std::vector<region>& Y, const std::vector<region>& G,
		moves_t* moves, falling_part& f)
	{
		if (f.wait > 0) return --f.wait, false;
		if (!falling) {
			falling = r.falling();
			if constexpr (collects) if (r.out_of_nodes())
				falling->clear(), collect();
		}
		if (falling->empty() || r.failed) return false;
		// what does not fit leaves the attractor to its own rounds
		auto too_large = [&] {
			if constexpr (collects) if (r.declined) return false;
			r.failed = false, f.C.clear(), f.wait = SIZE_MAX;
			return false;
		};
		const size_t k = f.of % falling->size();
		if (f.C.empty()) f.C = G;
		bool stable = true;
		for (size_t i = 0; i < n; ++i) {
			if (r.empty(f.C[i])) continue;
			region x;
			const region gone = roomy([&] {
				x = r.conj(f.C[i], r.disj(Y[i],
					r.pre(p, i, Y, G, &f.C, (*falling)[k])));
				return r.minus(f.C[i], x);
			});
			const bool same = r.empty(gone);
			if (r.failed) return too_large();
			if (same) continue;
			f.C[i] = x, stable = false;
		}
		if (!stable) return false;
		bool grew = false;
		std::vector<region> after = Y;
		moves_t taken = moves ? *moves : moves_t{};
		auto held_here = enter(after, taken);
		for (size_t i = 0; i < n; ++i) {
			after[i] = roomy([&] { return r.disj(Y[i], f.C[i]); });
			if (r.failed) return too_large();
			const bool same = r.empty(roomy([&] {
				return r.minus(after[i], Y[i]); }));
			if (r.failed) return too_large();
			if (same) continue;
			grew = true;
			if (moves) for (size_t j = 0; j < taken[i].size(); ++j)
				taken[i][j] = roomy([&] { return r.disj(taken[i][j],
					r.conj(r.minus(f.C[i], Y[i]),
						r.move(i, j, Y, &f.C, (*falling)[k]))); });
			if (r.failed) return too_large();
		}
		Y = std::move(after);
		if (moves) *moves = std::move(taken);
		f.C.clear(), ++f.of;
		// quantities that say nothing are asked for less and less
		f.useless = grew ? 0 : f.useless + 1;
		if (f.useless >= falling->size())
			f.wait = size_t{ 8 } << std::min<size_t>(f.useless, 40);
		return grew;
	}

	// The passes after which an attractor is first asked for the start.
	size_t first_ask() const {
		if constexpr (requires { r.closed_type; })
			if (r.closed_type && !record) return 1;
		return 8;
	}

	// The attractor of `Y` for player `p` in the subgame `G`; with `moves`,
	// the system's moves of each position it adds into the part added
	// before it. Between the steps of a vertex, the nodes nothing needs
	// are freed once the table fills, and a step that runs out of nodes is
	// redone after freeing them when that more than doubled its room.
	// Only an attractor of the whole game can settle the start. A search
	// inside settles() gets as many passes as the attractor has made.
	std::vector<region> attractor(int p, std::vector<region> Y,
		const std::vector<region>& G, moves_t* moves, bool whole,
		const std::vector<region>* goal = nullptr, size_t most = SIZE_MAX)
	{
		std::vector<bool> dirty(n, true);
		// the moves of a search that ends by itself stay those of its rounds
		falling_part part;
		if (moves) {
			*moves = no_moves();
			part.wait = 1024;
		}
		// solve holds the subgame and its moves across both attractors.
		auto held_here = enter(Y, part.C);
		for (size_t pass = 0, next = first_ask(); !r.failed && pass < most;
			++pass)
		{
			if (whole && early && pass == next) {
				if (ends_with(p, goal, Y, G, pass)) break;
				next *= 2;
			}
			bool changed = ltl_falling_quantity_param
				&& fall(p, Y, G, moves, part);
			if (changed) dirty.assign(n, true);
			for (size_t i = 0; i < n && !r.failed; ++i) {
				if (!dirty[i]) continue;
				dirty[i] = false;
				if (r.empty(G[i])) continue;
				// the deadline is the command's: the command ends
				if (deadline && std::chrono::steady_clock::now() >= *deadline)
					reach_limit(limit_kind::time);
				auto* row = moves && a.v[i].mover == 1 ? &(*moves)[i] : nullptr;
				bool grows = false;
				region grown = roomy([&] {
					region extended = r.disj(Y[i], r.conj(G[i], r.pre(p, i, Y, G)));
					const region added = r.minus(extended, Y[i]);
					grows = !r.empty(added);
					if (grows && row)
						for (size_t j = 0; j < row->size(); ++j)
							(*row)[j] = r.disj((*row)[j],
								r.conj(added, r.move(i, j, Y)));
					return extended;
				}, row);
				if (!grows || r.failed) continue;
				Y[i] = std::move(grown);
				changed = true;
				for (size_t j : preds[i]) dirty[j] = true;
			}
			if (!changed) break;
		}
		return Y;
	}

	void join(std::vector<region>& X, const std::vector<region>& Y) {
		for (size_t i = 0; i < n; ++i) X[i] = r.disj(X[i], Y[i]);
	}

	std::vector<region> minus(const std::vector<region>& X, std::vector<region> Y) {
		for (size_t i = 0; i < n; ++i) Y[i] = r.minus(X[i], Y[i]);
		return Y;
	}

	// For an early verdict give p the attractor and its earlier wins.
	// Give every other position to the opponent.
	std::vector<region> system_from(int p, std::vector<region> Y) {
		join(Y, sure[p]);
		if (!p) return minus(steady, std::move(Y));
		return Y;
	}

	// Whether the system wins from the start when it wins from `sys`, the
	// regions after the layers, and from no other position; nullopt, failing
	// the regions, when that is not decided.
	std::optional<bool> start_won(const std::vector<region>& sys) {
		region start = sys[a.init];
		if (!a.layers.empty()) {
			scoped_value verdict_only(record, false);
			won w{ {}, sys, {} };
			play_layers(w);
			if (r.failed) return std::nullopt;
			start = w.sys[a.init];
		}
		const auto won_there = r.reached(start);
		if (!won_there) r.failed = true;
		return won_there;
	}

	// Whether every move of the system from the start through the layers,
	// and the positions before it, are the same with `sys` as with every
	// position of the game. They are then the same with any set between the
	// two, so with all the positions the system wins from.
	bool same_opening(const std::vector<region>& sys) {
		if (a.layers.empty()) return same_region(sys[a.init], steady[a.init]) && !r.failed;
		won some{ {}, sys, {} }, every{ {}, steady, {} };
		play_layers(some);
		auto held_here = enter(some.sys);
		if constexpr (collects) for (const auto& l : some.layers) hold(l.moves);
		play_layers(every);
		if (r.failed) return false;
		for (size_t l = 0; l < some.layers.size(); ++l) {
			const auto& x = some.layers[l];
			const auto& y = every.layers[l];
			// lists that go round alike are compared once round; others
			// step by step, when the layer is not long
			const size_t steps = static_cast<size_t>(a.layers[l].steps);
			const bool alike = x.moves.size() == y.moves.size()
				&& x.from == y.from && x.period == y.period;
			if (!alike && steps > 1024) return false;
			for (size_t left = 0;
				left < (alike ? x.moves.size() : steps); ++left)
					if (!same(x.moves[x.at(left)], y.moves[y.at(left)]))
						return false;
		}
		return same_region(some.sys[a.init], every.sys[a.init]) && !r.failed;
	}

	// Test the start against the attractor so far. Trim goals that
	// cannot return to it. A play that comes back to the goals for ever is won
	// by p, so the start is won once every goal left can move into the
	// attractor again. Recording also requires unchanged moves
	// at the goals and throughout the opening layers: then every position
	// that a play from the start reaches has the moves of the whole game.
	bool settles(int p, const std::vector<region>* goal,
		std::vector<region> Y, const std::vector<region>& G, size_t passes)
	{
		if (record && !p) return false;
		std::vector<region> goals, sys;
		auto held_here = enter(Y, goals, sys);
		auto wins_start = [&] {
			sys = system_from(p, Y);
			return !r.failed && start_won(sys) == (p == 1);
		};
		if (!wins_start()) return false;
		if (goal) goals = *goal;
		for (bool whole = false; goal && !whole; ) {
			whole = true;
			for (size_t i = 0; i < n && !r.failed; ++i) {
				if (r.empty(goals[i])) continue;
				const region stay = roomy([&] {
					return r.conj(goals[i], r.pre(p, i, Y, G)); });
				if (r.failed || r.empty(r.minus(goals[i], stay))) continue;
				goals[i] = stay;
				whole = false;
			}
			size_t& left = passes < 8 ? first_trims : trims;
			if (r.failed || (!whole && (record || !left))) return false;
			if (whole) break;
			--left;
			Y = attractor(p, goals, G, /*moves=*/nullptr, /*whole=*/false,
				/*goal=*/nullptr, passes);
			if (r.failed || !wins_start()) return false;
		}
		if (!record) return !r.failed;
		if (goal) for (size_t i = 0; i < n; ++i) {
			const auto& v = a.v[i];
			if (v.mover != 1 || v.edges.empty() || r.empty((*goal)[i])) continue;
			for (size_t j = 0; j < v.edges.size(); ++j) {
				const region in = roomy([&] { return r.move(i, j, Y); });
				if (r.failed) return false;
				if (!same_region(in, r.move(i, j, G)) || r.failed) return false;
			}
		}
		return same_opening(sys) && !r.failed;
	}

	// settles(), which leaves the regions as it found them when it gives no
	// answer: a table it filled, or a question it could not decide, is not
	// the game's.
	bool ends_with(int p, const std::vector<region>* goal,
		const std::vector<region>& Y, const std::vector<region>& G,
		size_t passes)
	{
		auto rep = std::exchange(r.rep, {});
		settled = settles(p, goal, Y, G, passes);
		if (settled) {
			LOG_DEBUG << "Data game: the start is won by the "
				<< (p ? "system" : "environment") << " in the positions "
				"of " << passes << " passes, the others are not solved";
			++data_game_early_stops;
			rep.append(std::move(r.rep));
		}
		r.rep = std::move(rep);
		if (!settled && r.failed) {
			// what failed here would only fail again
			early = false;
			r.failed = false;
			if constexpr (collects) {
				collect();
				r.ran_out = false;
			}
		}
		return settled;
	}

	// The regions of the subgame `G` won by the environment and by the
	// system, with the system's strategy when recording. `whole` says that
	// who wins a position of `G` wins it in the whole game: `G` is all of it
	// but positions already won.
	won solve(const std::vector<region>& G, bool whole = false) {
		int top = -1;
		for (size_t i = 0; i < n; ++i)
			if (!r.empty(G[i])) top = std::max(top, a.v[i].priority);
		if (top < 0 || r.failed) return { none, none, no_moves() };
		const int p = top & 1;
		auto U = none;
		for (size_t i = 0; i < n; ++i)
			if (a.v[i].priority == top) U[i] = G[i];
		// The two attractors have opposite players. Only the system's
		// fills this table, held across the recursive solves.
		moves_t attracted;
		auto* first = record && p ? &attracted : nullptr;
		auto* second = record && !p ? &attracted : nullptr;
		auto held_here = enter(G, U, attracted);
		auto A = attractor(p, U, G, first, whole, &U);
		// the moves of the system from the goals, into any position of `G`;
		// a vertex of the environment has no list of them
		auto from_goals = [&](moves_t& to) {
			for (size_t i = 0; i < to.size(); ++i)
				if (!to[i].empty() && !r.empty(U[i]))
					for (size_t j = 0; j < to[i].size(); ++j)
						to[i][j] = r.disj(to[i][j],
							r.conj(U[i], r.move(i, j, G)));
		};
		if (settled) {
			won out{ none, system_from(p, std::move(A)), std::move(attracted) };
			if (first) from_goals(out.moves);
			return out;
		}
		auto sub = solve(minus(G, std::move(A)));
		if (r.failed) return { none, none, no_moves() };
		auto& lost = p ? sub.env : sub.sys;
		if (empty(lost)) {
			if (!p) return { G, none, no_moves() };
			won all{ none, G, std::move(sub.moves) };
			if (first) {
				add_moves(all.moves, attracted);
				from_goals(all.moves);
			}
			return all;
		}
		auto held_sub = enter(sub.env, sub.sys, sub.moves);
		auto B = attractor(1 - p, lost, G, second, whole);
		if (settled) {
			won out{ none, system_from(1 - p, std::move(B)), std::move(sub.moves) };
			if (second) add_moves(out.moves, attracted);
			return out;
		}
		if constexpr (collects) hold(B);
		if (whole) join(sure[1 - p], B);
		auto rest = solve(minus(G, B), whole);
		if (r.failed) return { none, none, no_moves() };
		if (!settled) join(p ? rest.env : rest.sys, B);
		if (second) {
			add_moves(rest.moves, sub.moves);
			add_moves(rest.moves, attracted);
		}
		return rest;
	}

	// The solution of the whole game, or of its start when `settled`; nullopt
	// when undecided.
	std::optional<won> solve_all() {
		auto w = solve(steady, true);
		if (!a.layers.empty() && !r.failed) play_layers(w);
		if (r.failed) return std::nullopt;
		return w;
	}

	// Retry a step only if collection made room. Roll back its moves
	// first so that partial results cannot keep nodes alive.
	region roomy(auto&& f, std::vector<region>* row = nullptr) {
		if constexpr (!collects) return f();
		else {
			if (r.wants_collect()) collect();
			std::vector<region> before;
			if (row) before = *row;
			for (;;) {
				const size_t room = r.bdd.room();
				const region x = f();
				if (!r.out_of_nodes()) return x;
				if (row) *row = before;
				collect();
				if (r.bdd.worth_redoing(room)) continue;
				r.failed = true;
				return r.bottom();
			}
		}
	}
	bool same_region(const region& x, const region& y) {
		if constexpr (collects) return x == y; // one name per region
		else return x == y || (r.empty(r.minus(x, y)) && r.empty(r.minus(y, x)));
	}
	bool same(const std::vector<region>& X, const std::vector<region>& Y) {
		for (size_t i = 0; i < X.size(); ++i)
			if (!same_region(X[i], Y[i])) return false;
		return !r.failed;
	}

	// Takes `w` from the regions after the layers back to those of the first
	// step. A step takes the regions after it to those before it, the same
	// way at each step of a layer, so once the regions of a layer are those
	// of an earlier step of it again, they go round, and the steps left are
	// those past the last whole round. There are finitely many regions
	// (docs/design/temporal_decisions.md), so that happens in a layer long
	// enough.
	void play_layers(won& w) {
		const auto& layers = a.layers;
		const std::vector<region> all(n, r.top());
		// the regions of the system before the step met last, of its system
		// vertices, and before the step the later ones are compared with
		std::vector<region> before = std::move(w.sys);
		std::vector<region> chosen(n, r.bottom()), marked;
		auto held_here = enter(before, chosen, marked, w.moves);
		w.layers.resize(layers.size());
		if constexpr (collects) for (auto& layer : w.layers) hold(layer.moves);
		for (size_t l = layers.size(); l-- > 0 && !r.failed; ) {
			const auto& plays = layers[l].plays;
			auto& kept = w.layers[l];
			// `marked` is the list after `mark` steps, taken anew after
			// 1, 3, 7, ... of them
			size_t mark = 0, ahead = 1;
			marked = before;
			size_t left = static_cast<size_t>(layers[l].steps);
			for (size_t done = 0; left > 0 && !r.failed; --left) {
				if (deadline && std::chrono::steady_clock::now() >= *deadline)
					reach_limit(limit_kind::time);
				const bool recorded = record && !kept.period;
				if (recorded) kept.moves.emplace_back();
				for (const auto& [_, y] : plays) {
					const size_t s = y + 1;
					chosen[s] = roomy([&] {
						return r.pre(1, s, before, all); });
					if (recorded) for (size_t j = 0; j < a.v[s].edges.size(); ++j)
						kept.moves.back().push_back(roomy([&] {
							return r.move(s, j, before); }));
				}
				for (const auto& [_, y] : plays) chosen[y] = roomy([&] {
					return r.pre(1, y, chosen, all); });
				for (const auto& [x, y] : plays) before[x] = chosen[y];
				if (kept.period || r.failed || left == 1) continue;
				++done;
				if (same(before, marked)) {
					kept.from = mark, kept.period = done - mark;
					left = (left - 1) % kept.period + 1;
				} else if (done - mark == ahead)
					marked = before, mark = done, ahead *= 2;
			}
		}
		w.sys = std::move(before);
	}
};

// The Boolean 0 need not be a value of the stream. In a dense order
// the point {0} is a value, but the bottom below all points is not.
template <NodeType node>
static tref typed_default_constant(size_t tid, bool use_constant = true) {
	tref zero = use_constant ? pack_zero_constant<node>(tid) : nullptr;
	return zero ? zero : build_bf_f_type<node>(tid);
}

template <NodeType node>
static tref input_before_start(size_t tid) {
	return typed_default_constant<node>(tid, pack_type_is_dense_order<node>(tid));
}

// A free output must still be a point even when the move tests no order.
template <NodeType node>
static tref free_output_value(size_t tid) {
	return typed_default_constant<node>(tid, pack_type_is_non_aba_omcat<node>(tid));
}

// The value `x` of the type `tid`, whose values only equality tells apart, as a
// constant, the typed 0 and 1 as the points they stand for; nullptr for a term that is
// no constant.
template <NodeType node>
tref point_as_constant(size_t tid, tref x) {
	using tau = tree<node>;
	const auto& t = tau::get(x);
	tref zero = pack_fresh_point<node>(tid, {});
	if (t.equals_0()) return zero;
	if (t.equals_1()) return pack_fresh_point<node>(tid, { zero });
	return t.has_child() && t[0].is_ba_constant() ? x : nullptr;
}

// ── A strategy of the data game ──────────────────────────────────────────────
//
// data_game_solver's moves, played one step at a time. The memory is the
// game vertex, an environment vertex when a step starts, and the last
// `depth` values of every stream, which the caller keeps. A step follows the
// edge the inputs take to a system vertex, asks a solver for outputs in one
// of that vertex's moves, and follows the edge those outputs take. The
// values of the steps before step 0 are the strategy's own, and the outputs
// are chosen so that the initial vertex is won, which the system can do
// whatever the inputs of those steps are. Unless start_from supplies
// them, the inputs before step 0 take their zero (input_before_start).
template <NodeType node>
struct data_game_strategy {
	using tau = tree<node>;
	using values = subtree_map<node, tref>;
	// Solves a formula over the outputs of absolute step `t`; nullopt when
	// it has no solution.
	using solver_fn = std::function<result<std::optional<values>>(tref, int_t)>;
	// The value of a stream (name, type, input) at an absolute step >= 0,
	// or nullptr when there is none.
	using value_fn = std::function<tref(const std::string&, size_t, bool,
		int_t)>;

	// `own`: a stream the strategy keeps to itself, a bit in which the game
	// remembers what is asked (is_remembered_bit_name) or an input that stands
	// for a value of the rules (is_written_value_name), which is `written`
	struct stream {
		std::string name;
		size_t tid = 0;
		bool input = false, own = false;
		htref written{};
	};
	struct vertex { int picks = -1; std::vector<size_t> dst; };

	std::vector<stream> streams;
	std::map<std::string, size_t> index;
	size_t depth = 0;
	// The streams an equality of the specification names beside a
	// stream: named[s] holds (s2, back, flip) for an atom `s = s2` (the
	// complement of s2 with flip) that reads s2 `back` steps further back
	// than s, in the order the atoms state them (describe_strategy). An
	// output whose code another value of the window shares takes the
	// value of such a stream first: values with one code are equal, but
	// the output keeps the value the specification names, as written
	// (code_strategy::decode, build_mealy).
	struct named_slot { size_t s = 0; int_t back = 0; bool flip = false; };
	std::vector<std::vector<named_slot>> named;
	// Whether named[s] names slot (s2, k2) beside slot (s, k).
	bool names(size_t s, size_t k, size_t s2, size_t k2) const {
		if (s >= named.size()) return false;
		for (const auto& n : named[s])
			if (n.s == s2 && (int_t)k + n.back == (int_t)k2) return true;
		return false;
	}
	// What the rules compare of the streams whose values only equality tells apart
	// (points_in_order), by the groups of outputs that rules name together, directly
	// or through others. An input ties nothing.
	struct compared_points {
		// the group of each output
		std::vector<size_t> group;
		// the streams that the rules of a group compare, and how many steps back
		std::map<std::pair<size_t, size_t>, size_t> reach;
		// the points that the rules of a group name, the least first
		std::vector<std::pair<size_t, htref>> named;
	} points;
	// picks 0: the environment chooses the inputs, 1: the system the
	// outputs, -1: nobody (a coloured vertex or a sink)
	std::vector<vertex> v;
	size_t init = 0;
	// The steps in layers from the first one played on (data_arena): with
	// `left` steps of the layer to come after it, a step that starts at x
	// is played from plays[at(left)] of x, a vertex of `v` of its own.
	struct layer {
		size_t steps = 0, from = 0, period = 0;
		std::vector<std::map<size_t, size_t>> plays;
		size_t at(size_t left) const {
			return left < plays.size() ? left
				: from + (left - from) % period;
		}
	};
	std::vector<layer> layers;
	// Reports of the checks that answer through a value; merged by the caller.
	report rep;

	// The Mealy view, when built for display or export.
	std::shared_ptr<ltl_aba_solution<node>> view;

	virtual ~data_game_strategy() = default;

	// Where a play of the game is: all that a step changes. A strategy is
	// the solved game and stays as it is, so several runs can play one; each
	// player keeps its own place (data_game_step_provider).
	struct place {
		size_t at = 0;
		size_t played = 0; // the steps played
		// whether the values before the first step are known
		bool ready = false;
		// before[s][k-1]: the value of stream s at step -k
		std::vector<std::vector<htref>> before;
		// kept[s][k-1]: the value of a stream of its own k steps back
		std::map<size_t, std::vector<htref>> kept;
		// the inputs that the step played last did not ask for (known_at)
		std::set<size_t> unasked = {};
	};

	// Where a play starts: at the initial vertex, from the values start_from
	// was given, or, without them, from values the first step chooses.
	place opening() const {
		return { init, 0, before_given.has_value(),
			before_given.value_or(std::vector<std::vector<htref>>{}), {}, {} };
	}

	// Starts every play from `prior` instead of values of its own:
	// prior[s][k-1] is the value of stream s k steps before the first step
	// played. False means the initial vertex is lost. Missing values and
	// undecided positions are errors. It changes the strategy (its view
	// starts from the values), so it comes before anybody plays it.
	result<bool> start_from(const std::vector<std::vector<tref>>& prior) {
		result<bool> r;
		window win(streams.size(), std::vector<tref>(depth + 1, nullptr));
		for (size_t s = 0; s < streams.size(); ++s)
			for (size_t k = 1; k <= depth; ++k) {
				if (s >= prior.size() || k > prior[s].size()
					|| !prior[s][k - 1])
					return r.with_error(code::invalid_argument,
						"a value the data game needs before its first "
						"step is missing", {{label::name, streams[s].name}});
				win[s][k] = prior[s][k - 1];
			}
		TAU_TRY(auto won, won_from(win));
		if (!won) return r.with_error(code::solver_error,
			"the data game cannot decide whether it wins from the supplied "
			"values before its first step");
		if (!*won) return r.with_value(false);
		TAU_TRY(bool view_ok, restart_view(win));
		(void)view_ok;
		keep_history(before_given.emplace(), win);
		return r.with_value(true);
	}

	// The value of stream `s` `k` steps before the first step played,
	// nullptr before the play at `p` has started.
	static tref value_before(const place& p, size_t s, size_t k) {
		if (!p.ready || s >= p.before.size() || k == 0
			|| k > p.before[s].size()) return nullptr;
		return p.before[s][k - 1]->get();
	}

	// Number the initial vertex 0.
	size_t state(const place& p) const {
		return p.at == init ? 0 : p.at + (p.at < init);
	}

	// The names of the input streams whose values at step `t`, the one after
	// `p`, can matter: at a later step, or at that one with the values that
	// `get` has of the steps before it. Without `get` those do not count.
	std::set<std::string> reads(const place& p, const value_fn& get = {},
		int_t t = 0)
	{
		std::set<std::string> names;
		window w(streams.size(), std::vector<tref>(depth + 1, nullptr));
		if (get) for (size_t s = 0; s < streams.size(); ++s)
			for (size_t k = 1; k <= depth; ++k)
				w[s][k] = value_at(p, get, s, k, t);
		const auto asked = inputs_asked(p, [&](size_t i) {
			return get ? reads_now(i, w)
				: std::vector<bool>(streams.size(), true); });
		for (size_t s = 0; s < streams.size(); ++s)
			if (asked[s] && !streams[s].own) names.insert(streams[s].name);
		return names;
	}

	// All winning moves at the very position step() will play. Keep
	// the output slots together, before projecting onto any one of
	// them. The caller can intersect this with a condition on several
	// outputs, then let step() play a witness. Queries leave p alone.
	result<tref> moves_at(place p, const value_fn& get, int_t t,
		const solver_fn& solve)
	{
		[[maybe_unused]] pack_own_width_scopes<node> widths;
		result<tref> r;
		TAU_TRY(window w, known_at(p, get, t, solve));
		if (v[p.at].picks != 1) return r.with_value(tau::_T());
		TAU_TRY(tref moves, values_left(p.at, w, SIZE_MAX, nullptr));
		return r.with_value(moves);
	}

	// The outputs of absolute step `t`, keyed like the solver keys them,
	// played from `p`, which moves on. After an error `p` can be anywhere
	// between: the player goes back to a copy. `wishes` are values for
	// outputs of the step: each is taken where a move is left with it and
	// with those before it.
	result<values> step(place& p, const value_fn& get, int_t t,
		const solver_fn& solve,
		const std::vector<std::pair<std::string, tref>>& wishes = {},
		const values* required = nullptr)
	{
		// The game's atoms already have their widths. Keep them through
		// the choice of each value and the check of the resulting move.
		[[maybe_unused]] pack_own_width_scopes<node> widths;
		result<values> r;
		TAU_TRY(window w, known_at(p, get, t, solve));
		size_t& at = p.at;
		// at a sink the play is decided and every value keeps it won
		const bool sink = v[at].picks != 1;
		// Coordinates of a witness of moves_at() are already joint
		// choices. Complete the move around them, including own bits.
		if (required) for (size_t s : outputs_in_order()) {
			if (streams[s].own) continue;
			if (auto it = required->find(asked_output(s)); it != required->end())
				w[s][0] = it->second;
		}
		// what a move leaves to output `s` beside the values `w` has, and to the
		// outputs after it, `wish` for s where that is no nullptr
		auto left = [&](size_t s, tref wish) -> result<std::optional<values>> {
			result<std::optional<values>> r;
			const tref x = asked_output(s);
			TAU_TRY(const tref open, values_left(at, w, s, x));
			return solve(wish ? tau::build_wff_and(open,
				tau::build_bf_eq(x, wish)) : open, 0);
		};
		for (const auto& [name, x] : wishes) {
			const auto it = index.find(name);
			if (it == index.end()) continue;
			const size_t s = it->second;
			if (streams[s].input || streams[s].own || w[s][0]) continue;
			if (!sink) {
				auto trial = left(s, x);
				if (update_at_step<node> && !trial.has_value()) continue;
				TAU_TRY(const auto kept, std::move(trial));
				if (!kept) continue;
			}
			w[s][0] = x;
		}
		const auto& outputs = outputs_in_order();
		// What is chosen at a vertex hangs on the values it reads alone, but for
		// a wish and a rule that reads the number of the step (own_rule). So what
		// was chosen there is not asked for again.
		choice now{ at, {}, {} };
		const bool same = !sink && !required && !update_at_step<node> && wishes.empty()
			&& std::ranges::none_of(outputs,
			[&](size_t s) { return own_rule(s); });
		if (same) {
			const auto& read = slots_at(at);
			for (size_t i = 0; i < read.size(); ++i) if (read[i]) {
				tref x = w[i / (depth + 1)][i % (depth + 1)];
				now.read.push_back(x ? tau::geth(x) : nullptr);
			}
		}
		const auto before = !same ? choices.end() : std::ranges::find_if(choices,
			[&](const choice& c) { return c.at == at && std::ranges::equal(
				c.read, now.read, [](const htref& a, const htref& b) {
					return a == b || (a && b
						&& tau::subtree_equals(a->get(), b->get())); }); });
		const bool again = before != choices.end();
		if (again) for (size_t i = 0; i < outputs.size(); ++i)
			w[outputs[i]][0] = before->chosen[i]->get();
		values out;
		for (size_t s : outputs) {
			if (w[s][0]) continue;
			if (sink) {
				w[s][0] = free_output_value<node>(streams[s].tid);
				continue;
			}
			TAU_TRY(w[s][0], first_number(at, w, s));
			if (w[s][0]) continue;
			std::optional<values> sol;
			for (tref point : points_in_order(p, w, s, t)) {
				TAU_TRY(sol, left(s, point));
				if (sol) break;
			}
			if (!sol) {
				TAU_TRY(sol, left(s, nullptr));
			}
			if (!sol) return r.with_error(code::internal_error,
				"the data game strategy has no outputs in its move");
			// A point has a rule of its own. Only a joint solution
			// for the other types fixes the remaining outputs too.
			if (!together() || own_rule(s))
				w[s][0] = output_value(*sol, asked_output(s), streams[s].tid);
			else for (size_t j : outputs) if (!w[j][0])
				w[j][0] = output_value(*sol, asked_output(j), streams[j].tid);
		}
		if (same && !again) {
			for (size_t s : outputs) now.chosen.push_back(tau::geth(w[s][0]));
			choices.push_back(std::move(now));
			if (choices.size() > most_choices) choices.pop_front();
		}
		for (size_t s = 0; s < streams.size(); ++s) {
			if (streams[s].input) continue;
			tref key = build_out_var_at_n<node>(streams[s].name, t,
				streams[s].tid);
			if (!streams[s].own) {
				out.insert_or_assign(key, w[s][0]);
				continue;
			}
			auto& kept = p.kept[s];
			kept.insert(kept.begin(), tau::geth(w[s][0]));
			if (kept.size() > depth) kept.pop_back();
			out.erase(key);
		}
		if (!sink) {
			TAU_TRY_VOID(take_edge(at, w));
			++p.played;
		}
		return r.with_value(std::move(out));
	}

	// List at most `most` choices at step `t` from `p`. Enumerate values of
	// required unknown inputs before the outputs. Follow outputs_in_order,
	// varying the last choice first. With inputs fixed and no output-prefer,
	// the first answer agrees with step().
	result<std::vector<values>> admissible(place p, const value_fn& get, int_t t,
		const solver_fn& solve, size_t most)
	{
		result<std::vector<values>> r;
		std::vector<size_t> open;
		TAU_TRY(window w, known_at(p, get, t, solve, &open));
		const size_t inputs = open.size();
		for (size_t s : outputs_in_order())
			if (!streams[s].own && !is_reserved_stream_name(streams[s].name))
				open.push_back(s);
		std::vector<values> all;
		values chosen;
		// Each choice can reach a different vertex with the same history.
		auto from = [&](auto&& self, size_t i, size_t at) -> result<void> {
			result<void> r;
			if (i == inputs && v[at].picks == 0) TAU_TRY_VOID(take_edge(at, w));
			if (i == open.size()) return all.push_back(chosen), r.with_value();
			const auto& of = streams[open[i]];
			tref& value = w[open[i]][0];
			const tref x = asked_output(open[i]), key = of.input
				? build_in_var_at_n<node>(of.name, t, of.tid)
				: build_out_var_at_n<node>(of.name, t, of.tid);
			tref rest = tau::_T();
			trefs first;
			if (!of.input && v[at].picks == 1) {
				TAU_TRY(rest, values_left(at, w, open[i], x));
				first = points_in_order(p, w, open[i], t);
			}
			size_t next = 0;
			while (all.size() < most) {
				poll_limits();
				const bool by_rule = next < first.size();
				TAU_TRY(const auto sol, solve(by_rule ? tau::build_wff_and(rest,
					tau::build_bf_eq(x, first[next++])) : rest, 0));
				if (!sol && by_rule) continue;
				if (!sol) break;
				value = output_value(*sol, x, of.tid);
				chosen.insert_or_assign(key, value);
				rest = tau::build_wff_and(rest, tau::build_wff_neg(
					tau::build_bf_eq(x, value)));
				TAU_TRY_VOID(self(self, i + 1, at));
			}
			value = nullptr;
			return r.with_value();
		};
		TAU_TRY_VOID(from(from, 0, p.at));
		return r.with_value(std::move(all));
	}

protected:
	// w[s][k]: the value of stream s at step t-k, nullptr for an output of
	// step t before it is chosen
	using window = std::vector<std::vector<tref>>;

	static void keep_history(std::vector<std::vector<htref>>& before,
		const window& win)
	{
		before.assign(win.size(), {});
		for (size_t s = 0; s < win.size(); ++s)
			for (size_t k = 1; k < win[s].size(); ++k)
				before[s].push_back(tau::geth(win[s][k]));
	}

	// The value that stream `s` had `k` steps before step `t` of a play at `p`,
	// nullptr where it is not known.
	tref value_at(const place& p, const value_fn& get, size_t s, size_t k,
		int_t t) const
	{
		if (streams[s].written) return streams[s].written->get();
		const int_t time = t - (int_t)k;
		if (time < 0) return p.ready
			? p.before[s][(size_t)(-time - 1)]->get() : nullptr;
		if (!streams[s].own) return get(streams[s].name, streams[s].tid,
			streams[s].input, time);
		const auto kept = p.kept.find(s);
		return kept == p.kept.end() || kept->second.size() < k ? nullptr
			: kept->second[k - 1]->get();
	}

	// The values a play at `p` knows at step `t` before an output is chosen, `p`
	// moved to the vertex the step is played from. An input of the step that is
	// read and has no value goes to `unknown`, and is an error where nobody asks
	// for it.
	result<window> known_at(place& p, const value_fn& get, int_t t,
		const solver_fn& solve, std::vector<size_t>* unknown = nullptr)
	{
		result<window> r;
		if (!p.ready) {
			// each value before step 0 is 0 where that leaves an answer, so
			// they are chosen one by one only where 0 for all does not
			window zeros(streams.size(), std::vector<tref>(depth + 1, nullptr));
			for (size_t s = 0; s < streams.size(); ++s)
				std::fill(zeros[s].begin() + 1, zeros[s].end(),
					input_before_start<node>(streams[s].tid));
			TAU_TRY(const auto won, won_from(zeros));
			if (won && *won) keep_history(p.before, zeros);
			else {
				TAU_TRY(bool chosen, choose_before(p, solve));
				if (!chosen) return r.with_error(code::internal_error,
					"the data game strategy found no values before "
					"step 0");
			}
			p.ready = true;
		}
		p.at = now_at(p.at, p.played);
		window w(streams.size(), std::vector<tref>(depth + 1, nullptr));
		const auto d = direct_reads(p);
		auto missing = [&](size_t s, size_t k) -> std::string {
			return "the data game strategy reads the unknown value of "
				+ streams[s].name + " at step "
				+ std::to_string(t - (int_t)k); };
		for (size_t s = 0; s < streams.size(); ++s)
			for (size_t k = 1; k <= depth; ++k)
				if (!(w[s][k] = value_at(p, get, s, k, t))
					&& d.slots[s * (depth + 1) + k]) return r.with_error(
						code::internal_error, missing(s, k));
		p.unasked.clear();
		std::optional<std::vector<bool>> matters;
		for (size_t s = 0; s < streams.size(); ++s) {
			if (!streams[s].input || (w[s][0] = value_at(p, get, s, 0, t))
				|| !d.slots[s * (depth + 1)]) continue;
			// An input that does not matter beside those values was not asked
			// for (reads): any value does for it.
			if (!matters) {
				// The input request saw only the preceding steps.
				window past = w;
				for (size_t j = 0; j < s; ++j) past[j][0] = nullptr;
				matters = read_by(d.now, [&](size_t i) { return reads_now(i, past); });
			}
			if (!(*matters)[s]) {
				p.unasked.insert(s);
				w[s][0] = input_before_start<node>(streams[s].tid);
			}
			else if (unknown) unknown->push_back(s);
			else return r.with_error(code::internal_error, missing(s, 0));
		}
		// admissible() still has to choose the missing inputs. Otherwise
		// both a query and a play start at the same system vertex.
		if (!unknown && v[p.at].picks == 0) TAU_TRY_VOID(take_edge(p.at, w));
		return r.with_value(std::move(w));
	}

	// Edge order breaks ties for both players. Inputs follow labels,
	// outputs follow the recorded winning moves.
	result<void> take_edge(size_t& at, const window& w) {
		result<void> r;
		const bool output = v[at].picks == 1;
		for (size_t j = 0; j < v[at].dst.size(); ++j) {
			TAU_TRY(auto holds, holds_edge(at, j, w));
			if (!holds) return r.with_error(code::solver_error, output
				? "the data game strategy cannot read a move"
				: "the data game strategy cannot read an edge label");
			if (*holds) return at = follow(v[at].dst[j]), r.with_value();
		}
		return r.with_error(code::internal_error, output
			? "the outputs take no move of the data game strategy"
			: "the data game strategy has no edge for the inputs");
	}

	// the values before the first step start_from was given, as
	// place::before
	std::optional<std::vector<std::vector<htref>>> before_given;

	// The vertex a step that starts at `x` after `step` others is played from:
	// `x`, or the one its layer plays in its place.
	size_t now_at(size_t x, size_t step) const {
		for (const auto& l : layers) {
			if (step >= l.steps) { step -= l.steps; continue; }
			const auto& plays = l.plays[l.at(l.steps - 1 - step)];
			const auto it = plays.find(x);
			return it == plays.end() ? x : it->second;
		}
		return x;
	}

	// whether the initial vertex is won from the values of `w` before the
	// first step
	virtual result<std::optional<bool>> won_from(const window& w) = 0;
	// rebuilds the Mealy view, if any, to start from the values of `w`
	virtual result<bool> restart_view(const window& w)
		{ (void)w; return result<bool>{true}; }
	virtual result<std::optional<bool>> holds_edge(size_t i, size_t j,
		const window& w) = 0;
	// Stream `s` in the questions of a step: the same name at every step, so what a
	// step asks as one before it did is answered already.
	tref asked_output(size_t s) const {
		return build_out_var_at_n<node>(streams[s].name, 0, streams[s].tid); }
	// The values the moves of system vertex `i` leave to output `s` of the step,
	// said of `x`, asked_output(s): some move is left for just these,
	// the values `w` has, and some values of the outputs it has none for. Where
	// the strategy speaks of the outputs `together`, the formula names the
	// others too, and its solutions are the moves. With s == SIZE_MAX
	// every strategy keeps all outputs, named by asked_output.
	virtual result<tref> values_left(size_t i, const window& w, size_t s,
		tref x) = 0;
	virtual bool together() const { return true; }
	// The first number among them (nearest_number), or the name of a
	// copy, where the strategy knows it without a solver, else nullptr.
	virtual result<tref> first_number(size_t, const window&, size_t) {
		return result<tref>{ tref{} }; }
	// Whether the values of stream `s` are points that only equality tells apart.
	// Such an output has a rule of its own (docs/design/strings.md, "Which string a
	// program gives") and is chosen before the others, the shorter name first.
	bool own_rule(size_t s) const {
		return pack_type_is_equality_only<node>(streams[s].tid); }
	// The points that rule tries for output `s` of step `t`, in their order; none for
	// an output of another type. `w` has the values chosen before it. First come the
	// points not beside it: the first of all points, the second, then one that is
	// neither named nor held; after one that no output of the step has yet the others
	// differ in nothing. Then the points beside it. So among streams the choice
	// follows where a value stands and not its text.
	trefs points_in_order(const place& p, const window& w, size_t s, int_t t)
		const
	{
		if (!own_rule(s)) return {};
		const size_t tid = streams[s].tid;
		std::map<std::pair<size_t, std::string>, size_t> by_name;
		for (size_t s2 = 0; s2 < streams.size(); ++s2)
			if (streams[s2].tid == tid) {
				const std::string& name = streams[s2].name;
				by_name.emplace(std::pair{ name.size(), name }, s2);
			}
		auto among = [](const trefs& those, tref x) {
			return std::ranges::any_of(those, [&](tref y) {
				return tau::subtree_equals(x, y); }); };
		const size_t group = points.group[s];
		size_t back = 0;
		for (const auto& [of, k] : points.reach)
			if (of.first == group) back = std::max(back, k);
		trefs beside, held, given;
		auto add = [&](tref value, bool read) {
			tref x = value ? point_as_constant<node>(tid, value) : nullptr;
			if (!x) return;
			held.push_back(x);
			if (read && !among(beside, x)) beside.push_back(x);
		};
		for (const auto& [of, x] : points.named)
			if (of == group && find_ba_type<node>(x->get()) == tid)
				add(x->get(), true);
		for (const auto& [_, s2] : by_name)
			if (streams[s2].input && points.reach.contains({ group, s2 }))
				add(w[s2][0], !p.unasked.contains(s2));
		for (const auto& [_, s2] : by_name)
			if (const auto it = points.reach.find({ group, s2 });
				it != points.reach.end())
					for (size_t k = 1; k <= back; ++k) add(w[s2][k],
						k <= it->second
						// what start_from gives was played, by the run before
						&& ((int_t)k <= t || before_given.has_value()));
		trefs copies = beside;
		for (const auto& [_, s2] : by_name)
			if (!streams[s2].input && w[s2][0] && points.group[s2] == group)
				if (tref x = point_as_constant<node>(tid, w[s2][0]))
					given.push_back(x), copies.push_back(x);
		trefs tried, taken;
		auto ended = [&] {
			return !tried.empty() && !among(given, tried.back()); };
		for (int i = 0; !ended(); ++i) {
			if (i == 2) taken.insert(taken.end(), held.begin(), held.end());
			tref x = pack_fresh_point<node>(tid, taken);
			taken.push_back(x);
			if (i >= 2 || !among(beside, x)) tried.push_back(x);
		}
		tried.insert(tried.end(), copies.begin(), copies.end());
		return tried;
	}
	// Put strategy streams last. Within each group, choose equality-only
	// outputs such as strings first, by name length then lexically. Order
	// the remaining outputs lexically.
	std::vector<size_t> output_order;
	const std::vector<size_t>& outputs_in_order() {
		if (!output_order.empty()) return output_order;
		std::map<std::tuple<bool, bool, size_t, std::string_view>, size_t> sorted;
		for (size_t s = 0; s < streams.size(); ++s) if (!streams[s].input) {
			const auto& x = streams[s];
			const bool own = own_rule(s);
			sorted.emplace(std::tuple{ x.own, !own, own ? x.name.size() : 0,
				std::string_view{x.name} }, s);
		}
		output_order.reserve(sorted.size());
		for (const auto& [_, s] : sorted) output_order.push_back(s);
		return output_order;
	}
	// fills `before`
	virtual result<bool> choose_before(place& p, const solver_fn& solve) = 0;

	// Whether the labels and moves of vertex `i` depend on slot (s, k), at
	// s * (depth + 1) + k; each vertex is looked at once.
	const std::vector<bool>& slots_at(size_t i) const {
		auto [at, fresh] = slots_of_vertex.try_emplace(i);
		if (fresh) at->second = find_slots(i);
		return at->second;
	}
	virtual std::vector<bool> find_slots(size_t i) const = 0;
	mutable std::map<size_t, std::vector<bool>> slots_of_vertex;

	// The last choices of step(): the vertex, the values it reads and those of the
	// outputs, in their order.
	struct choice {
		size_t at;
		std::vector<htref> read, chosen;
	};
	std::deque<choice> choices;
	static constexpr size_t most_choices = 64;

	// Per stream, whether the labels and moves of vertex `i` depend on the value it
	// has at a step, with the values before it that `w` has.
	virtual std::vector<bool> reads_now(size_t i, const window& w) = 0;
	// The same of some vertices, of each `read(i)`.
	template <typename Read>
	std::vector<bool> read_by(const std::vector<size_t>& vertices, Read&& read)
		const
	{
		std::vector<bool> out(streams.size());
		for (size_t i : vertices) {
			const std::vector<bool> of = read(i);
			for (size_t s = 0; s < of.size(); ++s) if (of[s]) out[s] = true;
		}
		return out;
	}

	// The slots of the current vertices and the streams whose current
	// value a reachable vertex can read later.
	struct slot_reads {
		std::vector<bool> slots, later;
		std::vector<size_t> now = {};
	};
	template <typename Read>
	std::vector<bool> inputs_asked(const place& p, Read&& read) const {
		const auto d = direct_reads(p);
		std::vector<bool> asked(streams.size());
		std::optional<std::vector<bool>> now;
		for (size_t s = 0; s < streams.size(); ++s) if (streams[s].input) {
			if (d.later[s]) asked[s] = true;
			else if (d.slots[s * (depth + 1)]) {
				if (!now) now = read_by(d.now, read);
				asked[s] = (*now)[s];
			}
		}
		return asked;
	}
	slot_reads direct_reads(const place& p) const {
		const size_t row = depth + 1;
		slot_reads d{ std::vector<bool>(streams.size() * row),
			std::vector<bool>(streams.size()) };
		std::set<size_t> from{ p.at };
		for (size_t ahead = 0; ahead < row && !from.empty(); ++ahead) {
			auto read = [&](size_t i) {
				const auto& of = slots_at(i);
				if (ahead) {
					for (size_t s = 0; s < streams.size(); ++s)
						if (of[s * row + ahead]) d.later[s] = true;
					return;
				}
				d.now.push_back(i);
				for (size_t x = 0; x < of.size(); ++x)
					if (of[x]) d.slots[x] = true;
			};
			std::set<size_t> system, next;
			for (size_t x : from) {
				const size_t at = now_at(x, p.played + ahead);
				if (v[at].picks == 1) system.insert(at);
				if (v[at].picks != 0) continue;
				read(at);
				for (size_t y : v[at].dst)
					if (const size_t n = follow(y); v[n].picks == 1)
						system.insert(n);
			}
			for (size_t x : system) {
				read(x);
				for (size_t y : v[x].dst) next.insert(follow(y));
			}
			from = std::move(next);
		}
		return d;
	}

	// The first vertex from `x` on that somebody picks at, following the
	// single edge of the vertices nobody picks at.
	size_t follow(size_t x) const {
		while (v[x].picks < 0 && v[x].dst.size() == 1 && v[x].dst[0] != x)
			x = v[x].dst[0];
		return x;
	}

	// Fresh names for the outputs before step 0 while they are solved.
	static tref before_var(size_t s, size_t k, size_t tid) {
		return build_out_var_at_n<node>("o__dg_before" + std::to_string(s)
			+ "_" + std::to_string(k), 0, tid);
	}
public:
	// An unspecified output of an ordered type still has to be a point.
	static tref output_value(const values& sol, tref var, size_t tid) {
		auto it = sol.find(var);
		return it != sol.end() ? it->second : free_output_value<node>(tid);
	}
protected:
	// The auxiliary variables before step zero default to bottom.
	static tref value_before_start(const values& sol, tref var, size_t tid) {
		auto it = sol.find(var);
		return it != sol.end() ? it->second : build_bf_f_type<node>(tid);
	}
};

// The strategy of a game played on code_regions.
template <NodeType node>
struct code_strategy : data_game_strategy<node> {
	using base = data_game_strategy<node>;
	using tau = tree<node>;
	using typename base::window;
	using typename base::values;
	using typename base::solver_fn;
	using base::streams;
	using base::rep;

	code_window w;
	// find_slots() asks it questions, which add nodes
	mutable data_bdd bdd;
	code_equalities equalities;
	slot_quantifiers taken_out;
	std::vector<std::vector<data_bdd::id>> labels, moves;
	data_bdd::id won_init = data_bdd::F;

	// The strategy over window `win`, its regions held in `b`.
	code_strategy(code_window win, data_bdd b)
		: w(std::move(win)), bdd(std::move(b)) {}

	// Whether the Mealy view is the strategy a program is built from: it
	// then has no bound of its own, and takes all the room of the table.
	bool unbounded_view = false;
	// With a played window, start_from supplies the first state of the
	// machine. There need not be a winning state with zero inputs.
	bool deferred_view = false;
	size_t view_max_states() const {
		return unbounded_view ? SIZE_MAX : data_game_mealy_states;
	}
	size_t view_max_edges() const {
		return unbounded_view ? SIZE_MAX : data_game_mealy_edges;
	}

	// Builds the Mealy view; see the comment at its definition.
	bool build_mealy(size_t max_states, size_t max_edges,
		const std::vector<int>* from = nullptr);

	// Makes the vertices from which the play goes on alike one, and the labels and
	// moves that lead to one vertex one. An input that only tells such vertices apart
	// is then not read, and the view has no states for them.
	void merge_places() {
		auto& v = this->v;
		using edge_list = std::vector<std::pair<size_t, data_bdd::id>>;
		std::vector<size_t> of(v.size());
		// Only the signature ignores edge order. Play keeps the order of the moves.
		auto edges = [&](size_t i, bool signature = true) {
			edge_list out;
			for (size_t j = 0; j < v[i].dst.size(); ++j) {
				const data_bdd::id f = v[i].picks < 0 ? data_bdd::T
					: (v[i].picks ? moves : labels)[i][j];
				if (f == data_bdd::F) continue;
				const auto same = std::ranges::find(out, of[v[i].dst[j]],
					&std::pair<size_t, data_bdd::id>::first);
				if (same == out.end()) out.emplace_back(of[v[i].dst[j]], f);
				else same->second = bdd.disj(same->second, f);
			}
			if (!equalities.tests.empty()) {
				for (auto& [_, f] : out) f = equalities.separate(bdd, w, f);
				std::erase_if(out, [](const auto& e) { return e.second == data_bdd::F; });
			}
			if (signature) std::ranges::sort(out);
			return out;
		};
		// at first one class for each player, and each sink by itself
		for (size_t i = 0; i < v.size(); ++i) of[i] = v[i].picks < 0
			&& this->follow(i) == i ? 3 + i : static_cast<size_t>(v[i].picks + 1);
		if (!refine_by_moves(of, 0, edges, false, bdd.full)) return;
		std::vector<edge_list> all;
		for (size_t i = 0; i < v.size(); ++i) all.push_back(edges(i, false));
		for (size_t i = 0; i < v.size(); ++i) {
			v[i].dst.clear();
			std::vector<data_bdd::id> fs;
			for (const auto& [x, f] : all[i])
				v[i].dst.push_back(x), fs.push_back(f);
			// a step of the system goes by its moves alone
			if (v[i].picks >= 0) labels[i] = fs;
			if (v[i].picks > 0) moves[i] = std::move(fs);
		}
		this->init = of[this->init];
	}

protected:

	struct mealy_builder;

	// Which functions of the strategy values_read asks: those of one vertex,
	// won_init, or all of them.
	static constexpr size_t before_start = SIZE_MAX, anywhere = SIZE_MAX - 1;
	// by vertex, output and the slots without a value (left_to)
	std::map<std::tuple<size_t, size_t, std::vector<bool>>, data_bdd::id>
		regions_left;

	// The functions of `which`.
	std::vector<data_bdd::id> functions(size_t which) const {
		std::vector<data_bdd::id> out;
		if (which == before_start || which == anywhere) out.push_back(won_init);
		for (const auto* rows : { &labels, &moves }) {
			if (which == anywhere)
				for (const auto& fs : *rows) out.insert(out.end(), fs.begin(), fs.end());
			else if (which < rows->size()) {
				const auto& fs = (*rows)[which];
				out.insert(out.end(), fs.begin(), fs.end());
			}
		}
		return out;
	}

	// A full walk marks the table. Beside known bits a step may see only
	// one path, so the caller marks just the nodes it visits.
	template <typename First, typename Read>
	void walk_variables(std::vector<data_bdd::id>& todo, First first,
		Read read, const int* bits = nullptr) const
	{
		while (!todo.empty()) {
			const auto n = todo.back();
			todo.pop_back();
			if (n <= data_bdd::T || !first(n)) continue;
			const auto& x = bdd.nodes[n];
			const int bit = bits ? bits[x.var] : -1;
			if (bit < 0) read(x.var);
			if (bit <= 0) todo.push_back(x.lo);
			if (bit) todo.push_back(x.hi);
		}
	}

	// Calls say(s, k) for the slots variable `x` of the codes or of the
	// relations tells about.
	template <typename Say>
	void slots_of(uint32_t x, Say&& say) const {
		if (x < w.code_vars()) {
			auto [s, k] = w.slot(x);
			say(s, k);
		} else if (x < w.cell_vars()) {
			auto [p, q] = w.rel_points[(x - w.code_vars()) / 2];
			for (size_t i : { p, q }) if (w.points[i].slot())
				say(w.points[i].s, w.points[i].k);
		} else if (!equalities.tests.empty() && x >= w.vars()) {
			const auto& t = equalities.tests[x - w.vars()];
			for (uint32_t v : { t.a, t.b }) {
				const auto [s, k] = w.slot(v);
				say(s, k);
			}
		}
	}

	// Where `f` depends on value `i` of group `g`, one of an input of the
	// step or of a step before. The cells `f` reads are cut by that value too,
	// so the variables do not tell. With 0 in place of the value a cell inside
	// it is empty and the one beside it takes what it had; `f` does not depend
	// on the value when that changes `f` for no cells that are parts of each
	// other.
	data_bdd::id depends_on(data_bdd::id f, const code_window::set_group& g, size_t i)
		const
	{
		const size_t inside = size_t{ 1 } << i;
		std::vector<bool> one(w.vars(), false);
		auto given = [&](data_bdd::id h, uint32_t x, bool holds) {
			one[x] = true;
			const data_bdd::id r = bdd.quantify(
				bdd.conj(h, bdd.var(x, holds)), one, true);
			one[x] = false;
			return r;
		};
		data_bdd::id without = f;
		for (auto st : { set_cells::inputs, set_cells::outputs }) {
			if (st == set_cells::outputs && !g.cells.adds_values(st)) continue;
			for (size_t c = 0; c < g.cells.cells(st); ++c) {
				if (c & inside) continue;
				const uint32_t in = g.cells.var(st, c | inside);
				const data_bdd::id empty = given(without, in, false);
				without = bdd.ite(bdd.var(in),
					given(empty, g.cells.var(st, c), true), empty);
			}
		}
		const data_bdd::id cells = bdd.conj(
			g.cells.parts(bdd, set_cells::inputs),
			g.cells.parts(bdd, set_cells::outputs));
		const data_bdd::id apart = bdd.conj(cells, bdd.exor(f, without));
		return bdd.full ? data_bdd::T : apart;
	}

	// The conditions for reading a set at this step, by vertex and input.
	mutable std::map<size_t, std::vector<std::pair<size_t, data_bdd::id>>>
		set_reads;

	std::vector<bool> find_slots(size_t i) const override {
		const size_t row = this->depth + 1;
		std::vector<bool> read(streams.size() * row, false);
		{
			auto todo = functions(i);
			std::vector<bool> seen(bdd.nodes.size());
			walk_variables(todo, [&](auto n) {
				if (seen[n]) return false;
				seen[n] = true;
				return true;
			}, [&](uint32_t x) {
				slots_of(x, [&](size_t s, size_t k) { read[s * row + k] = true; });
			});
		}
		// A restarted view keeps a value until its last later read.
		if (i == anywhere)
			for (size_t s = 0; s < streams.size(); ++s)
				for (size_t k = row - 1; k > 1; --k)
					if (read[s * row + k]) read[s * row + k - 1] = true;
		if (i == anywhere || i == before_start || w.sets.empty()) return read;
		const auto fs = functions(i);
		const std::set<data_bdd::id> all(fs.begin(), fs.end());
		for (const auto& g : w.sets) for (auto [s, k] : g.slots) {
			if (!k && !streams[s].input) continue;
			const size_t value = g.value(s, k);
			for (data_bdd::id f : all) {
				if (f <= data_bdd::T) continue;
				const auto where = depends_on(f, g, value);
				if (where == data_bdd::F) continue;
				read[s * row + k] = true;
				if (k) break;
				set_reads[i].emplace_back(s, where);
				if (where == data_bdd::T) break;
			}
		}
		return read;
	}

	// `win` with 0 for each value of a set that the step does not read and
	// that is not known: no answer depends on it, and the cells need a value.
	window with_unread_sets(window win, size_t checking = anywhere) const {
		for (const auto& g : w.sets) for (auto [s, k] : g.slots) {
			if (win[s][k] || (!k && !streams[s].input)) continue;
			if (checking != anywhere && (!k
				|| this->slots_at(checking)[s * (this->depth + 1) + k])) continue;
			win[s][k] = build_bf_f_type<node>(streams[s].tid);
		}
		return win;
	}

	// Coding a tau value can decide a whole specification. Only order
	// relations and cells need the other slots even when unread.
	window values_read(window win, size_t which) {
		if (std::ranges::none_of(w.streams, &code_window::stream::individual))
			return win;
		const size_t row = w.depth + 1;
		const auto& read = this->slots_at(which);
		for (size_t s = 0; s < win.size(); ++s) if (w.streams[s].individual())
			for (size_t k = 0; k < win[s].size(); ++k)
				if (!read[s * row + k]) win[s][k] = nullptr;
		return win;
	}

	result<std::optional<bool>> won_from(const window& win) override {
		result<std::optional<bool>> r;
		TAU_TRY(auto bits, encode(values_read(win, before_start), true));
		if (!bits) return r.with_value(std::nullopt);
		return r.with_value(eval(won_init, *bits));
	}

	result<bool> restart_view(const window& win) override {
		result<bool> r;
		if (!this->view && !deferred_view) return r.with_value(true);
		this->view = nullptr;
		TAU_TRY(auto bits, encode(values_read(win, anywhere), true));
		if (bits) {
			for (auto& b : *bits) if (b < 0) b = 0;
			build_mealy(view_max_states(), view_max_edges(), &*bits);
		}
		return r.with_value(true);
	}

	// Whether two values are equal; nullopt when undecided.
	std::optional<bool> same(tref x, tref y) {
		if (tau::subtree_equals(x, y)) return true;
		if (w.copy_type != SIZE_MAX && find_ba_type<node>(x) == w.copy_type) return false;
		return normalized_truth<node>(tau::build_bf_eq(x, y), rep);
	}

	// Whether the moves can tell the constant `c`, 0 or 1, from the other values
	// that stream `s` has codes for.
	bool constant_counts(size_t s, size_t c) const {
		const auto& x = w.streams[s];
		return x.two || x.complement_bit || w.named.contains(x.tid)
			|| w.compared.contains({ x.tid, c });
	}

	// The complement of value `x`, normalized.
	static result<tref> complement(tref x) {
		return normalize_ba<node>(tau::build_bf_neg(x));
	}

	// The cells of group `g` at stage `st` in `win`: the value of each that
	// is not empty, nullptr for the others. Without a value when `win` lacks
	// one of the values or a cell is not decided empty or not.
	result<std::optional<trefs>> cell_values(const code_window::set_group& g,
		set_cells::stage st, const window& win)
	{
		result<std::optional<trefs>> r;
		trefs cells(g.cells.cells(st), nullptr);
		for (size_t c = 0; c < g.atoms.size(); ++c)
			if (g.atoms[c]) cells[c] = g.atoms[c]->get();
		for (size_t i = g.constants; i < g.cells.values[st]; ++i) {
			auto [s, k] = g.slots[i - g.constants];
			tref x = k < win[s].size() ? win[s][k] : nullptr;
			if (!x) return r.with_value(std::nullopt);
			for (size_t c = 0; c < size_t{ 1 } << i; ++c) {
				tref whole = cells[c];
				if (!whole) continue;
				for (bool in : { true, false }) {
					TAU_TRY(tref part, normalize_ba<node>(
						tau::build_bf_and(whole,
							in ? x : tau::build_bf_neg(x))));
					auto none = same(part, build_bf_f_type<node>(
						streams[g.slots[0].first].tid));
					if (!none) {
						r.append(std::move(rep)), rep.clear();
						return r.with_value(std::nullopt);
					}
					cells[c | size_t{ in } << i] = *none ? nullptr : part;
				}
			}
		}
		return r.with_value(std::move(cells));
	}

	// The value of point p of the order relations in `win`, nullptr when
	// unknown.
	tref point_value(size_t p, const window& win) const {
		const auto& x = w.points[p];
		if (!x.slot()) return x.constant->get();
		return x.k < win[x.s].size() ? win[x.s][x.k] : nullptr;
	}

	void set_code(std::vector<int>& bits, size_t s, size_t k, size_t c) const {
		for (size_t b = 0; b < w.streams[s].width; ++b)
			bits[w.var(s, k, b)] = (int)(c >> b & 1);
	}

	// The bits of the known values of `win`, -1 for an unknown one. A
	// value of a coded stream gets code 0 when it is 0, 1 when it is 1, the
	// code of the named point it is (code_window::named), and otherwise the
	// code of the first equal value met or a new one; a value of an
	// orbit-coded stream gets the pair of the first value met it equals or
	// complements, or a new one. A relation of two known points of an order
	// gets their order.
	//
	// Whether a value of type tau is 0 or 1 is a question about all runs of a
	// specification. A step asks it only of the constants that count
	// (constant_counts): where the moves compare a value only with other values,
	// one that is 0 may as well have a code of its own. The start of a game and
	// the states of a machine give 0 and 1 their codes, and are `exact`.
	result<std::optional<std::vector<int>>> encode(const window& win,
		bool exact = false)
	{
		result<std::optional<std::vector<int>>> r;
		// `same` answers through a value; its report is merged here.
		auto undecided = [&] {
			r.append(std::move(rep));
			rep.clear();
			return r.with_value(std::nullopt);
		};
		std::vector<int> bits(w.vars(), -1);
		std::map<size_t, trefs> seen;
		// a game that names no stream has no values
		for (size_t k = 0; !win.empty() && k < win[0].size(); ++k)
			for (size_t s = 0; s < streams.size(); ++s) {
				tref x = win[s][k];
				if (!x) continue;
				const size_t tid = streams[s].tid;
				const auto& ws = w.streams[s];
				if (!ws.individual()) continue;
				if (ws.modular) {
					const auto c = modular_code<node>(tid, x);
					if (!c) return r.with_value(std::nullopt);
					set_code(bits, s, k, static_cast<size_t>(*c));
					continue;
				}
				const auto& table = ws.table;
				if (table.class_var) {
					// the class: which of its comparisons the value holds
					std::vector<bool> h;
					for (const auto& sh : table.shapes) {
						auto holds = normalized_truth<node>(
							table.template at<node>(sh->get(), x), r);
						if (!holds) return r.with_value(std::nullopt);
						h.push_back(*holds);
					}
					const auto it = std::ranges::find(table.holds, h);
					if (it == table.holds.end()) return r.with_value(std::nullopt);
					set_code(bits, s, k, static_cast<size_t>(it - table.holds.begin()));
					continue;
				}
				// A value table is exhaustive. Named points leave room for
				// the other values encountered in this window.
				const auto named = table.rows.empty() ? w.named.find(tid) : w.named.end();
				const auto& rows = named == w.named.end() ? table.rows : named->second;
				size_t c = 0;
				for (; c < rows.size(); ++c) {
					auto eq = same(x, rows[c]->get());
					if (!eq) return undecided();
					if (*eq) break;
				}
				if (c < rows.size()) {
					set_code(bits, s, k, c);
					continue;
				}
				if (!table.rows.empty()) return r.with_value(std::nullopt);
				auto is = [&](size_t v, tref k) -> std::optional<bool> {
					if (!exact && !constant_counts(s, v)) return false;
					return same(x, k);
				};
				auto one = is(1, build_bf_t_type<node>(tid));
				if (!one) return undecided();
				if (ws.two || *one) {
					set_code(bits, s, k, ws.code_for_name(*one));
					continue;
				}
				auto zero = is(0, build_bf_f_type<node>(tid));
				if (!zero) return undecided();
				if (*zero) {
					set_code(bits, s, k, 0);
					continue;
				}
				// The first value seen in a pair has the low side.
				auto& reps = seen[tid];
				size_t j = 0, side = 0;
				for (; j < reps.size(); ++j) {
					auto eq = same(x, reps[j]);
					if (!eq) return undecided();
					if (*eq) break;
					if (!ws.complement_bit) continue;
					TAU_TRY(tref y, complement(reps[j]));
					auto opposite = same(x, y);
					if (!opposite) return undecided();
					if (*opposite) { side = ws.complement_bit; break; }
				}
				if (j == reps.size()) reps.push_back(x);
				set_code(bits, s, k, (w.first_free(ws) + j) | side);
			}
		for (size_t i = 0; i < w.rel_points.size(); ++i) {
			auto [p, q] = w.rel_points[i];
			tref x = point_value(p, win), y = point_value(q, win);
			if (!x || !y) continue;
			auto c = pack_dense_order_compare<node>(w.points[p].tid, x, y);
			if (!c) return r.with_value(std::nullopt);
			bits[w.code_vars() + 2 * i] = *c < 0;
			bits[w.code_vars() + 2 * i + 1] = *c == 0;
		}
		for (const auto& g : w.sets)
			for (auto st : { set_cells::kept, set_cells::inputs,
				set_cells::outputs })
			{
				bool known = true;
				for (size_t i = g.constants; i < g.cells.values[st]; ++i) {
					auto [s, k] = g.slots[i - g.constants];
					known = known && k < win[s].size() && win[s][k];
				}
				if (!known) break;
				TAU_TRY(auto cells, cell_values(g, st, win));
				if (!cells) return r.with_value(std::nullopt);
				for (size_t c = 0; c < cells->size(); ++c)
					bits[g.cells.var(st, c)] = (*cells)[c] != nullptr;
			}
		read_equalities(bits);
		return r.with_value(std::move(bits));
	}

	void read_equalities(std::vector<int>& bits) {
		if (equalities.tests.empty()) return;
		const size_t base = w.vars();
		bits.resize(base + equalities.tests.size());
		for (size_t i = 0; i < equalities.tests.size(); ++i) {
			const auto holds = eval(equalities.tests[i].definition, bits);
			bits[base + i] = holds ? (int)*holds : -1;
		}
	}

	// Whether `bits` make `n` true; nullopt when it reads an unknown one,
	// with its variable in `*met`.
	std::optional<bool> eval(data_bdd::id n, const std::vector<int>& bits,
		uint32_t* met = nullptr)
	{
		while (n > data_bdd::T) {
			const auto& x = bdd.nodes[n];
			if (bits[x.var] < 0) {
				if (met) *met = x.var;
				return std::nullopt;
			}
			n = bits[x.var] ? x.hi : x.lo;
		}
		return n == data_bdd::T;
	}

	// Gives the unknown bits of `bits` on a path of `n` to true the values it
	// takes, 0 before 1. A search that meets an unknown variable `stop` flags
	// ends there, false, with that variable in `*met`.
	bool pick(data_bdd::id n, std::vector<int>& bits,
		const std::vector<bool>* stop = nullptr, uint32_t* met = nullptr)
	{
		std::set<data_bdd::id> dead;
		bool ended = false;
		std::function<bool(data_bdd::id)> go = [&](data_bdd::id m) {
			if (m <= data_bdd::T) return m == data_bdd::T;
			if (dead.contains(m)) return false;
			const auto x = bdd.nodes[m];
			if (bits[x.var] >= 0) return go(bits[x.var] ? x.hi : x.lo);
			if (stop && (*stop)[x.var]) {
				*met = x.var;
				ended = true;
				return false;
			}
			for (int b : { 0, 1 }) {
				bits[x.var] = b;
				if (go(b ? x.hi : x.lo)) return true;
				if (ended) return false;
			}
			bits[x.var] = -1;
			dead.insert(m);
			return false;
		};
		return go(n);
	}

	// A slot of an order stream that a move places, and the points it is
	// placed among: `bits` knows how these compare with each other.
	struct order_slot {
		size_t slot;
		std::vector<size_t> beside;
	};

	// Places `x` where `f` holds; false when it holds nowhere, or when it
	// reads an unknown bit, whose variable is then in `*met`, and `bits` then
	// hold some place that is none. Of several
	// places the first in the order of the variables, 0 before 1, as pick()
	// takes them: so above an earlier value rather than at it, and at it
	// rather than below.
	bool place_slot(data_bdd::id f, std::vector<int>& bits,
		const order_slot& x, uint32_t* met)
	{
		const auto cs = w.classes_of(bits, x.beside);
		// the relations of x to these points in the order of the variables:
		// the first variable, whether it has x as its second point, and the
		// class of the other one. A machine places its outputs at every edge,
		// so a place is these variables only and no copy of all bits.
		struct related { uint32_t v; bool flip; size_t c; };
		std::vector<related> mine;
		for (size_t c = 0; c < cs.size(); ++c)
			for (size_t p : cs[c])
				if (auto r = w.relation(x.slot, p))
					mine.push_back({ r->first, r->second, c });
		std::ranges::sort(mine, {}, &related::v);
		// the gap below class g (2 g), or class g itself (2 g + 1)
		std::vector<std::vector<int>> places;
		for (size_t i = 0; i <= 2 * cs.size(); ++i) {
			auto& at = places.emplace_back();
			for (const auto& r : mine) {
				const int c = r.c < i / 2 ? 1 : r.c == i / 2 && i % 2 ? 0 : -1;
				at.push_back((r.flip ? -c : c) < 0);
				at.push_back(c == 0);
			}
		}
		std::ranges::sort(places);
		for (const auto& at : places) {
			for (size_t i = 0; i < mine.size(); ++i) {
				bits[mine[i].v] = at[2 * i];
				bits[mine[i].v + 1] = at[2 * i + 1];
			}
			auto holds = eval(f, bits, met);
			if (!holds) return false;
			if (*holds) return true;
		}
		return false;
	}

	// Completes the unknown bits of `bits` so that `f` holds; false when no
	// values do. `mine` are the order slots to place, in that order. They are
	// taken out of f one at a time, the last one first (quantify_slot), the
	// bits of what is left are picked, and then each slot is placed: the region
	// it was taken out of reads the slots before it only, which have their
	// places, and by the elimination it holds at some place of this one. One
	// condition that all slots are in order would grow like a factorial with
	// their number. `choose` picks the bits of what is left, as pick() or
	// as_a_run. A search that meets an unknown variable `stop` flags
	// ends there, false, with that variable in `*met`.
	template <typename Choose>
	bool settle(data_bdd::id f, std::vector<int>& bits,
		const std::vector<order_slot>& mine, Choose&& choose,
		const std::vector<bool>* stop = nullptr, uint32_t* met = nullptr)
	{
		std::vector<data_bdd::id> regions(mine.size());
		for (size_t i = mine.size(); i-- > 0;) {
			regions[i] = f;
			f = quantify_slot(w, bdd, taken_out, f, mine[i].slot, true);
		}
		if (bdd.full || !choose(f, bits)) return false;
		for (uint32_t v = 0; v < bits.size(); ++v)
			if (bits[v] < 0 && !(stop && (*stop)[v])) bits[v] = 0;
		uint32_t unknown = data_bdd::leaf;
		for (size_t i = 0; i < mine.size(); ++i)
			if (!place_slot(regions[i], bits, mine[i], met ? met : &unknown))
				return false;
		for (auto& b : bits) if (b < 0) b = 0;
		return true;
	}

	// The order slots `win` gives no value, the inputs first, each with the
	// points of its group that have one or come before it. An input nothing
	// reads may have no value; it needs a place all the same, since taking a
	// slot out compares all points some branch of the region reads.
	std::vector<order_slot> open_slots(const window& win) const {
		std::vector<size_t> known, mine;
		for (size_t p = 0; p < w.points.size(); ++p)
			(point_value(p, win) ? known : mine).push_back(p);
		std::ranges::stable_sort(mine, std::ranges::greater{}, [&](size_t p) {
			return streams[w.points[p].s].input; });
		std::vector<order_slot> out;
		for (size_t x : mine) {
			order_slot o{ x, {} };
			for (size_t p : known)
				if (w.in_one_group(x, p)) o.beside.push_back(p);
			out.push_back(std::move(o));
			known.push_back(x);
		}
		return out;
	}

	// The code of stream `s` at step back `k` in `bits`; an unknown bit
	// reads as 0.
	size_t code_of(const std::vector<int>& bits, size_t s, size_t k) const {
		size_t c = 0;
		for (size_t b = 0; b < w.streams[s].width; ++b)
			if (bits[w.var(s, k, b)] > 0) c |= size_t{1} << b;
		return c;
	}

	// Whether stream s has codes that name values of type `tid`.
	bool coded_beside(size_t s, size_t tid) const {
		return streams[s].tid == tid && !w.streams[s].two
			&& w.streams[s].set == SIZE_MAX;
	}

	// `x`, of code `c`, is none of the values of `win` with another one that names
	// a value of its type.
	tref unlike_others(const window& win, const std::vector<int>& bits,
		size_t tid, tref x, size_t c) const
	{
		tref f = tau::_T();
		for (size_t s = 0; s < streams.size(); ++s) if (coded_beside(s, tid))
			for (size_t k = 0; k < win[s].size(); ++k)
				if (win[s][k] && code_of(bits, s, k) != c) f =
					tau::build_wff_and(f, tau::build_bf_neq(x, win[s][k]));
		return f;
	}

	// A program keeps its spelling even when equal to 0 or 1. Prefer a
	// window value the rule names, then (for unnamed codes) an earlier
	// slot it names, then the first matching window value.
	result<tref> value_of_code(const std::vector<int>& bits, const window& win,
		size_t s, size_t k, size_t c,
		const std::vector<std::tuple<size_t, size_t, tref>>& slots, size_t before)
	{
		result<tref> r;
		const auto& ws = w.streams[s];
		const size_t tid = streams[s].tid;
		const size_t name = w.name_of(ws, c);
		const bool fixed = name != SIZE_MAX;
		tref known = fixed ? w.template named_value<node>(tid, name) : nullptr;
		if (fixed && (ws.two || !is_tau_type<node>(tid))) return r.with_value(known);
		tref first = nullptr;
		bool flip = false, named = false;
		for (size_t t = 0; t < streams.size() && !named; ++t) {
			if (!coded_beside(t, tid)) continue;
			for (size_t j = 0; j < win[t].size() && !named; ++j) {
				if (!win[t][j]) continue;
				const size_t other = code_of(bits, t, j);
				if (!ws.can_copy(c, other, fixed)) continue;
				named = this->names(s, k, t, j);
				if (first && !named) continue;
				first = win[t][j];
				flip = c != other;
			}
		}
		if (!fixed && !named) for (size_t j = 0; j < before; ++j) {
			auto [t, back, y] = slots[j];
			if (!coded_beside(t, tid) || !this->names(s, k, t, back)) continue;
			const size_t other = code_of(bits, t, back);
			if (ws.can_copy(c, other, false))
				return r.with_value(c == other ? y : tau::build_bf_neg(y));
		}
		if (flip) return complement(first);
		return r.with_value(first ? first : known);
	}

	// The formula giving each of `slots` (stream, step back, variable) the
	// value its code in `bits` stands for, next to the known values of
	// `win`.
	result<tref> decode(const std::vector<int>& bits, const window& win,
		const std::vector<std::tuple<size_t, size_t, tref>>& slots)
	{
		result<tref> r;
		tref f = tau::_T();
		// the value decoded for each slot of an order stream
		std::vector<tref> placed(slots.size(), nullptr);
		for (size_t i = 0; i < slots.size(); ++i) {
			auto [s, k, x] = slots[i];
			const size_t tid = streams[s].tid;
			const auto& ws = w.streams[s];
			if (ws.set != SIZE_MAX) continue;
			const size_t c = code_of(bits, s, k);
			if (ws.order) {
				// the point the relations to every known point and earlier
				// slot place it at: equal to one, else between the
				// greatest below it and the least above it
				const size_t me = w.slot_point(s, k);
				auto cmp = [&](tref a, tref b) {
					return pack_dense_order_compare<node>(tid, a, b)
						.value_or(0);
				};
				tref same = nullptr, lo = nullptr, hi = nullptr;
				for (size_t p = 0; p < w.points.size(); ++p) {
					if (p == me || w.points[p].tid != tid) continue;
					tref y = point_value(p, win);
					for (size_t i2 = 0; i2 < i && !y; ++i2)
						if (w.slot_point(std::get<0>(slots[i2]),
							std::get<1>(slots[i2])) == p)
								y = placed[i2];
					if (!y || !w.in_one_group(me, p)) continue;
					const int r = w.compare(bits, me, p);
					if (r == 0) same = y;
					else if (r < 0) { if (!hi || cmp(y, hi) < 0) hi = y; }
					else if (!lo || cmp(y, lo) > 0) lo = y;
				}
				placed[i] = same ? same
					: pack_dense_order_between<node>(tid, lo, hi);
				f = tau::build_wff_and(f, placed[i]
					? tau::build_bf_eq(x, placed[i]) : tau::_F());
				continue;
			}
			if (ws.modular) {
				tref e = pack_value_constant<node>(tid, c);
				f = tau::build_wff_and(f, e ? tau::build_bf_eq(x, e)
					: tau::_F());
				continue;
			}
			if (!ws.table.rows.empty()) {
				f = tau::build_wff_and(f, ws.table.template test<node>(c, x));
				continue;
			}
			TAU_TRY(tref known, value_of_code(bits, win, s, k, c, slots, i));
			if (known) {
				f = tau::build_wff_and(f, tau::build_bf_eq(x, known));
				// No value of the window was asked whether it is this constant.
				if (w.name_of(ws, c) != SIZE_MAX && !constant_counts(s, c))
					f = tau::build_wff_and(f, unlike_others(win, bits, tid, known, c));
				continue;
			}
			// a value none of the window holds, nor its complement
			for (size_t j = 0; j < w.named_count(tid); ++j)
				f = tau::build_wff_and(f, tau::build_bf_neq(x,
					w.template named_value<node>(tid, j)));
			f = tau::build_wff_and(f, unlike_others(win, bits, tid, x, c));
			for (size_t s2 = 0; s2 < streams.size() && ws.complement_bit; ++s2)
				if (coded_beside(s2, tid))
					for (tref y : win[s2]) if (y) {
						TAU_TRY(tref cy, complement(y));
						f = tau::build_wff_and(f, tau::build_bf_neq(x, cy));
					}
			for (size_t i2 = 0; i2 < i; ++i2) {
				auto [s2, k2, y] = slots[i2];
				if (!coded_beside(s2, tid)) continue;
				const size_t c2 = code_of(bits, s2, k2);
				if (ws.can_copy(c, c2, false))
					f = tau::build_wff_and(f, tau::build_bf_eq(x,
						c2 == c ? y : tau::build_bf_neg(y)));
				else {
					f = tau::build_wff_and(f, tau::build_bf_neq(x, y));
					if (ws.complement_bit) f = tau::build_wff_and(f,
						tau::build_bf_neq(x, tau::build_bf_neg(y)));
				}
			}
		}
		return r.with_value(f);
	}

	// The values with which vertex i has some move.
	data_bdd::id some_move(size_t i) {
		data_bdd::id any = data_bdd::F;
		for (auto m : moves[i]) any = bdd.disj(any, m);
		return any;
	}

	// some_move(i) for some values of the slots without one in `win`, output
	// `s` of the step left out. The table of a strategy is never cleaned, so
	// what `win` holds is not put in: a run then makes each region once.
	data_bdd::id left_to(size_t i, size_t s, const window& win) {
		const size_t row = w.depth + 1;
		std::vector<bool> open(streams.size() * row, false);
		for (size_t s2 = 0; s2 < streams.size(); ++s2)
			for (size_t k = 0; k < row; ++k)
				open[s2 * row + k] = !win[s2][k] && (s2 != s || k);
		auto [it, fresh] = regions_left.try_emplace({ i, s, open }, data_bdd::F);
		if (!fresh) return it->second;
		data_bdd::id f = quantify_slots(w, bdd, taken_out, some_move(i),
			[&](size_t p) { return w.points[p].slot()
				&& open[w.points[p].s * row + w.points[p].k]; }, true);
		std::vector<bool> gone(w.vars(), false);
		for (uint32_t v = 0; v < w.code_vars(); ++v) {
			// a bit of a bound variable belongs to no stream
			const auto [s2, k] = w.slot(v);
			gone[v] = s2 < streams.size() && open[s2 * row + k];
		}
		// A whole group is projected onto the input cells. Where an
		// output stays, the cells are read from actual sets and already
		// partition the input cells. Each open output splits them in two.
		std::vector<std::pair<const set_cells*, size_t>> partial;
		for (const auto& g : w.sets) {
			const size_t from = g.cells.values[set_cells::inputs];
			const size_t count = g.cells.values[set_cells::outputs];
			auto is_open = [&](size_t value) {
				const auto [s2, k] = g.slots[value - g.constants];
				return open[s2 * row + k]; };
			size_t first = from;
			while (first < count && is_open(first)) ++first;
			if (first == count) {
				f = bdd.conj(f, g.cells.parts(bdd, set_cells::outputs));
				g.cells.mark_new(set_cells::outputs, gone);
			} else for (size_t v = from; v < count; ++v)
				if (is_open(v)) partial.emplace_back(&g.cells, v);
		}
		equalities.mark(gone);
		f = bdd.quantify(equalities.separate(bdd, w, f), gone, true);
		for (auto [cells, v] : partial) f = cells->for_some(bdd, f, v);
		// With several symbolic outputs even a deferred equality can
		// read two unknown codes. Translate its definition with them.
		if (s == SIZE_MAX && !equalities.tests.empty() && !bdd.full)
			f = equalities.expand(bdd, w.vars(), f);
		if (bdd.full) regions_left.erase(it);
		else it->second = f;
		return f;
	}

	// Whether variable `v` is a bit of a code that is no number.
	bool codes(uint32_t v) const {
		return v < w.code_vars() && !w.streams[w.slot(v).first].modular;
	}

	// What variable `v`, which `win` does not decide, says of `x`, the value of
	// output `s` of the step, next to the values of `win`.
	result<tref> says(uint32_t v, const window& win, size_t s, tref x) {
		result<tref> r;
		auto value = [&](size_t s2, size_t k) {
			return s2 == s && !k ? x : win[s2][k]; };
		if (v < w.code_vars()) {
			if (s == SIZE_MAX) {
				s = w.slot(v).first;
				x = win[s][0];
			}
			size_t b = 0;
			while (w.var(s, 0, b) != v) ++b;
			const auto& ws = w.streams[s];
			if (ws.two) return r.with_value(tau::build_bf_neq_0(x));
			if (!ws.modular && !ws.table.rows.empty()) {
				// The row predicates already partition the values. Use
				// the first code of each row for its bits.
				tref bit = tau::_F();
				for (size_t j = 0; j < ws.table.rows.size(); ++j)
					if (j >> b & 1) bit = tau::build_wff_or(bit,
						ws.table.template test<node>(j, x));
				return r.with_value(bit);
			}
			tref one = pack_value_constant<node>(streams[s].tid, size_t{1} << b);
			return r.with_value(one ? tau::build_bf_neq_0(
				tau::build_bf_and(x, one)) : tau::_F());
		}
		if (v < w.cell_vars()) {
			auto at = [&](size_t p) {
				const auto& y = w.points[p];
				return y.slot() ? value(y.s, y.k) : y.constant->get(); };
			const uint32_t n = v - w.code_vars();
			auto [p, q] = w.rel_points[n / 2];
			return r.with_value(n % 2 ? tau::build_bf_eq(at(p), at(q))
				: tau::build_bf_lt(at(p), at(q)));
		}
		for (size_t i = 0; i < w.conditions.size(); ++i)
			if (w.cond_var(i) == v) return r.with_value(w.conditions[i]->get());
		return r.with_error(code::internal_error,
			"the data game strategy has a condition that reads no value");
	}

	// `f` where `bits` holds, the variables `bits` does not know as `said`.
	tref in_words(data_bdd::id f, const std::vector<int>& bits,
		const std::map<uint32_t, tref>& said) const
	{
		std::unordered_map<data_bdd::id, tref> seen{
			{ data_bdd::F, tau::_F() }, { data_bdd::T, tau::_T() } };
		std::function<tref(data_bdd::id)> go = [&](data_bdd::id n) -> tref {
			if (auto it = seen.find(n); it != seen.end()) return it->second;
			const auto x = bdd.nodes[n];
			tref r;
			if (bits[x.var] >= 0) r = go(bits[x.var] ? x.hi : x.lo);
			else {
				tref when = said.at(x.var), hi = go(x.hi), lo = go(x.lo);
				r = tau::subtree_equals(hi, lo) ? hi : tau::build_wff_or(
					tau::build_wff_and(when, hi),
					tau::build_wff_and(tau::build_wff_neg(when), lo));
			}
			return seen.emplace(n, r).first->second;
		};
		return go(f);
	}

	std::vector<bool> reads_now(size_t i, const window& win) override {
		// A gap in the past that nothing reads can be filled. The
		// current inputs must still be free to split the cells.
		auto known = encode(with_unread_sets(values_read(win, i), i));
		if (!known.has_value() || !known.value())
			return std::vector<bool>(streams.size(), true);
		return reads_beside(i, *known.value());
	}
	// The same with the values of the window as `bits`, -1 for an unknown one. Each
	// function is read again with the known bits in place, equal parts as one, so that
	// a variable counts only where its two sides still differ. The table does not grow
	// for it. The last answers are kept: steps come back to the same places.
	std::vector<bool> reads_beside(size_t i, const std::vector<int>& bits) {
		if (const auto it = read_beside_bits.find({ i, bits });
			it != read_beside_bits.end()) return it->second;
		std::map<std::array<size_t, 3>, size_t> made;
		std::unordered_map<data_bdd::id, size_t> seen{
			{ data_bdd::F, data_bdd::F }, { data_bdd::T, data_bdd::T } };
		std::vector<bool> read(streams.size());
		bool any_split = false;
		const std::function<size_t(data_bdd::id)> go = [&](data_bdd::id n)
			-> size_t
		{
			if (auto it = seen.find(n); it != seen.end()) return it->second;
			const auto x = bdd.nodes[n];
			size_t part;
			if (bits[x.var] >= 0) part = go(bits[x.var] ? x.hi : x.lo);
			else if (any_split) part = go(x.hi) != data_bdd::F
				|| go(x.lo) != data_bdd::F ? data_bdd::T : data_bdd::F;
			else if (const size_t hi = go(x.hi), lo = go(x.lo); hi == lo)
				part = hi;
			else {
				part = made.try_emplace({ x.var, lo, hi }, made.size() + 2)
					.first->second;
				slots_of(x.var, [&](size_t of, size_t k) {
					if (!k) read[of] = true; });
			}
			return seen.emplace(n, part).first->second;
		};
		if (w.cell_vars()) for (const data_bdd::id f : functions(i)) go(f);
		// For the sets only emptiness matters. Stop at the first way
		// to split the known cells that distinguishes two moves.
		any_split = true;
		if (auto at = set_reads.find(i); at != set_reads.end())
			for (auto [s, where] : at->second)
				if (!read[s] && go(where) != data_bdd::F) read[s] = true;
		if (read_beside_bits.size() == this->most_choices) read_beside_bits.clear();
		return read_beside_bits.emplace(std::pair{ i, bits }, std::move(read))
			.first->second;
	}
	std::map<std::pair<size_t, std::vector<int>>, std::vector<bool>>
		read_beside_bits;

	result<std::optional<bool>> holds_edge(size_t i, size_t j, const window& win)
		override
	{
		result<std::optional<bool>> r;
		TAU_TRY(auto bits, encode(values_read(with_unread_sets(win), i)));
		if (!bits) return r.with_value(std::nullopt);
		return r.with_value(eval((this->v[i].picks == 1 ? moves : labels)[i][j], *bits));
	}

	// The error of a step that cannot tell the values of @p win apart: of the value that
	// has no verdict of its own, where there is one.
	template <typename T>
	static result<T> not_compared(result<T> r, const window& win) {
		for (const auto& values : win) for (tref x : values)
			if (x && merge_constant_failure<node>(x, r)) return r;
		return r.with_error(code::solver_error,
			"the data game strategy cannot compare the values");
	}

	// The variables that `f` reads beside those `bits` know, -1 for an unknown one:
	// of a table that remembers forty values a step looks at one way through it.
	std::set<uint32_t> read_beside(data_bdd::id f, const std::vector<int>& bits)
		const
	{
		std::set<uint32_t> out;
		std::unordered_set<data_bdd::id> seen;
		std::vector<data_bdd::id> todo{ f };
		walk_variables(todo, [&](auto n) { return seen.insert(n).second; },
			[&](uint32_t x) { out.insert(x); }, bits.data());
		return out;
	}

	// left_to(i, s, win) with `bits` in place, what they do not know said of `x`,
	// output `s` of the step.
	result<tref> left_in_words(size_t i, const window& win, size_t s, tref x,
		const std::vector<int>& bits)
	{
		result<tref> r;
		const data_bdd::id f = left_to(i, s, win);
		if (bdd.full) return r.with_error(code::internal_error,
			"the data game strategy has no room to choose a move");
		std::map<uint32_t, tref> said;
		auto read = read_beside(f, bits);
		// Each group with some outputs still open can leave cells
		// to read. Compute its common input partition once.
		for (const auto& g : w.sets) {
			if (read.empty()) break;
			const size_t count = g.cells.cells(set_cells::outputs);
			const auto first = read.lower_bound(g.cells.var(set_cells::outputs, 0));
			if (first == read.end()
				|| *first > g.cells.var(set_cells::outputs, count - 1)) continue;
			TAU_TRY(auto known, cell_values(g, set_cells::inputs, win));
			if (!known) return not_compared(std::move(r), win);
			const size_t from = g.cells.values[set_cells::inputs];
			for (size_t c = 0; c < count; ++c) {
				const auto v = g.cells.var(set_cells::outputs, c);
				if (!read.erase(v)) continue;
				tref part = (*known)[c & (known->size() - 1)];
				for (size_t j = from; part && j < g.cells.values[set_cells::outputs]; ++j) {
					auto [s2, k] = g.slots[j - g.constants];
					tref y = s2 == s && !k ? x : win[s2][k];
					// An open output was taken out of the cells.
					if (y) part = tau::build_bf_and(part,
						c >> j & 1 ? y : tau::build_bf_neg(y));
				}
				said.emplace(v, part ? tau::build_bf_neq_0(part) : tau::_F());
			}
		}
		for (uint32_t v : read) if (s == SIZE_MAX || !codes(v)) {
			TAU_TRY(tref what, says(v, win, s, x));
			said.emplace(v, what);
		}
		return r.with_value(in_words(f, bits, said));
	}
	// The values the moves of vertex i leave to output `s` of the step, said of
	// `x` alone: some move is left for just these and some values of the
	// outputs that `all` has no value for. A stream that the moves read bit by
	// bit is said bit by bit. For moves_at (SIZE_MAX) all the output
	// variables stay in the same relation.
	bool together() const override { return false; }
	result<tref> values_left(size_t i, const window& all, size_t s, tref x)
		override
	{
		result<tref> r;
		const window win = values_read(with_unread_sets(all), i);
		TAU_TRY(auto known, encode(win));
		if (!known) return not_compared(std::move(r), win);
		// A slot containing its own variable stays in left_to. Encode
		// only the known values, then read the relation with these
		// variables in place. Words, order relations, set cells and
		// predicate tables translate directly. Only equality codes
		// depend on how the other slots are named.
		window named;
		std::vector<std::tuple<size_t, size_t, tref>> slots;
		if (s == SIZE_MAX) {
			named = win;
			const auto& read = this->slots_at(i);
			for (size_t j = 0; j < streams.size(); ++j) {
				if (streams[j].input) continue;
				named[j][0] = this->asked_output(j);
				if (w.streams[j].numbered() && read[j * (w.depth + 1)])
					slots.emplace_back(j, 0, named[j][0]);
			}
		} else if (!w.streams[s].modular && w.streams[s].individual())
			slots.emplace_back(s, 0, x);
		const auto& beside = s == SIZE_MAX ? named : win;
		if (slots.empty()) return left_in_words(i, beside, s, x, *known);
		tref any = tau::_F();
		subtree_set<node> seen;
		auto visit = [&](auto&& self, size_t at) -> result<void> {
			result<void> r;
			if (at < slots.size()) {
				const size_t of = std::get<0>(slots[at]);
				for (size_t c = 0; c < w.streams[of].patterns(); ++c) {
					poll_limits();
					set_code(*known, of, 0, c);
					TAU_TRY_VOID(self(self, at + 1));
				}
				return r.with_value();
			}
			read_equalities(*known);
			TAU_TRY(const tref when, left_in_words(i, beside, s, x, *known));
			if (tau::get(when).equals_F()) return r.with_value();
			TAU_TRY(const tref is, decode(*known, win, slots));
			// all codes that no value of the window has say the same
			tref one = tau::build_wff_and(when, is);
			if (seen.insert(one).second) any = tau::build_wff_or(any, one);
			return r.with_value();
		};
		TAU_TRY_VOID(visit(visit, 0));
		return r.with_value(any);
	}

	// Told from the bits: from the highest one down each is 0 where that leaves an
	// answer, and below 0 it is 1. nullptr where the moves read more than the bits of
	// `s` beside what is known, and for a float, whose bits do not count up.
	// A copy takes the name itself, before normalization at commit can
	// change its spelling. If no equation binds it, code zero is free.
	result<tref> first_number(size_t i, const window& all, size_t s) override {
		result<tref> r;
		const size_t tid = streams[s].tid;
		const bool copy = tid == w.copy_type;
		const size_t n = copy ? w.streams[s].width : w.streams[s].modular;
		const bool below_0 = n && !copy && has_signed_reading<node>(tid);
		if (!n || (below_0 && pack_type_of_reading<node>(tid, true,
			static_cast<unsigned short>(n)) != tid)) return r.with_value(nullptr);
		const window win = values_read(with_unread_sets(all), i);
		TAU_TRY(auto bits, encode(win));
		const data_bdd::id f = left_to(i, s, win);
		if (!bits || bdd.full || std::ranges::any_of(read_beside(f, *bits),
			[&](uint32_t x) { return x >= w.code_vars()
				|| w.slot(x) != std::pair{ s, size_t{0} }; }))
					return r.with_value(nullptr);
		size_t c = 0;
		for (size_t b = n; b--; ) {
			int& bit = (*bits)[w.var(s, 0, b)];
			bit = below_0 && c >> (n - 1) & 1;
			if (auto some = *bits; !pick(f, some)) bit = !bit;
			c |= static_cast<size_t>(bit) << b;
		}
		if (!eval(f, *bits).value_or(false)) return r.with_value(nullptr);
		if (copy) {
			TAU_TRY(const tref value, value_of_code(*bits, win, s, 0, c, {}, 0));
			return r.with_value(value);
		}
		return r.with_value(c ? pack_value_constant<node>(tid, c)
			: free_output_value<node>(tid));
	}

	// The initial region cannot distinguish earlier sets (code_regions::before_start).
	window initial_window() const {
		window win(streams.size(), std::vector<tref>(w.depth + 1, nullptr));
		for (size_t s = 0; s < streams.size(); ++s) {
			const auto& x = streams[s];
			if (!x.input && w.streams[s].set == SIZE_MAX) continue;
			for (size_t k = 1; k <= w.depth; ++k)
				win[s][k] = x.input ? typed_default_constant<node>(x.tid, w.streams[s].order)
					: build_bf_f_type<node>(x.tid);
		}
		return win;
	}

	bool settle_start(std::vector<int>& bits, const std::vector<order_slot>& slots) {
		return settle(won_init, bits, slots,
			[&](data_bdd::id rest, std::vector<int>& b) { return pick(rest, b); });
	}

	result<bool> choose_before(typename base::place& p,
		const solver_fn& solve) override
	{
		result<bool> r;
		window win = initial_window();
		std::vector<std::tuple<size_t, size_t, tref>> slots;
		for (size_t s = 0; s < win.size(); ++s)
			for (size_t k = 1; k <= w.depth; ++k) if (!win[s][k])
				slots.emplace_back(s, k, this->before_var(s, k, streams[s].tid));
		TAU_TRY(auto codes, encode(win, true));
		if (!codes) return not_compared(std::move(r), win);
		if (!settle_start(*codes, open_slots(win))) return r.with_value(false);
		if (!slots.empty()) {
			TAU_TRY(tref win_bits, decode(*codes, win, slots));
			TAU_TRY(auto sol, solve(win_bits, 0));
			if (!sol) return r.with_value(false);
			for (auto [s, k, x] : slots)
				win[s][k] = this->value_before_start(*sol, x, streams[s].tid);
		}
		this->keep_history(p.before, win);
		return r.with_value(true);
	}
};

// The outputs that a run takes for the formula @p fm over them (interpreter.tmpl.h).
template <NodeType node>
result<std::optional<subtree_map<node, tref>>> nearest_step_outputs(tref fm,
	int_t t);

// A state holds a game vertex and the parts of the window future steps
// read. Intern equality codes up to renaming, modular values by their live
// bits and order points by their necessary comparisons. Discover states in
// input case order, then refine blocks by the inputs asked and labelled edges.
// Unless machine_chooses, one move has to agree with a run on the whole case.
template <NodeType node>
struct code_strategy<node>::mealy_builder {
	code_strategy& game;
	const size_t max_states, max_edges;
	const code_window& w = game.w;
	data_bdd& bdd = game.bdd;
	const std::vector<typename base::stream>& streams = game.streams;
	const std::vector<typename base::vertex>& vs = game.v;
	const size_t S = streams.size(), d = w.depth;
	const uint32_t V = w.vars();
	using slot_list = std::vector<std::pair<size_t, size_t>>;
	mealy_builder(code_strategy& g, size_t state_limit, size_t edge_limit)
		: game(g), max_states(state_limit), max_edges(edge_limit),
		  reach(S), read0(S), read(V), later(V), start(V) {}

	bool ordered(size_t s) { return w.streams[s].order; }
	// reach[s] is the deepest step back at which a label or a move reads
	// stream s, read0[s] whether a move reads its current value, and read[x]
	// whether either reads variable x.
	std::vector<size_t> reach;
	std::vector<bool> read0, read, later;
	void scan_reads() {
		std::set<data_bdd::id> seen;
		std::vector<data_bdd::id> todo;
		auto mark = [&](uint32_t x) {
			read[x] = true;
			game.slots_of(x, [&](size_t s, size_t k) {
				if (k) reach[s] = std::max(reach[s], k);
				else read0[s] = true;
			});
		};
		for (const auto* rows : { &game.labels, &game.moves })
			for (const auto& row : *rows) for (auto f : row) {
				todo.push_back(f);
				game.walk_variables(todo,
					[&](auto n) { return seen.insert(n).second; }, mark);
			}
		// later[x]: bit x of a modular stream, at step back k >= 1, is read at
		// that step back or deeper
		for (size_t s = 0; s < S; ++s)
			if (w.streams[s].blasted())
				for (size_t b = 0; b < w.streams[s].width; ++b)
					for (size_t k = d; k >= 1; --k)
						later[w.var(s, k, b)] = read[w.var(s, k, b)]
							|| (k < d && later[w.var(s, k + 1, b)]);
	}
	bool kept(size_t s, size_t k) { return k >= 1 && k <= reach[s]; }
	// Whether the machine asks of a value of stream s if it is the constant c. Of a
	// program it asks only what a run does: that is a question about all its runs. An
	// output is no such constant there then, but one of the values a step has.
	bool counts(size_t s, size_t c) {
		return !is_tau_type<node>(streams[s].tid) || game.constant_counts(s, c);
	}
	// how many named values the codes of an equality or orbit code have
	size_t constants(size_t s) {
		return w.streams[s].complement_bit ? 2 : w.named_count(w.streams[s].tid);
	}
	// A point of the order relations the window keeps: a constant, or a
	// slot the state holds.
	bool held(size_t p) {
		const auto& x = w.points[p];
		return !x.slot() || kept(x.s, x.k);
	}
	// Close the comparisons under time shift and under placement. Points
	// that can bound the same gap must be ordered with respect to each
	// other. Storing unrelated comparisons would give factorially many states.
	const size_t P = w.points.size();
	std::vector<std::vector<bool>> compared;
	void find_comparisons() {
		compared.assign(P, std::vector<bool>(P, false));
		bool grew = true;
		auto add = [&](size_t p, size_t q) {
			if (compared[p][q]) return;
			compared[p][q] = true;
			compared[q][p] = true;
			grew = true;
		};
		for (size_t i = 0; i < w.rel_points.size(); ++i) {
			const size_t v = w.code_vars() + 2 * i;
			if (read[v] || read[v + 1])
				add(w.rel_points[i].first, w.rel_points[i].second);
		}
		// what is compared with slot `me` and may be placed before it
		auto placed_against = [&](size_t me, const std::vector<bool>& after) {
			std::vector<size_t> ps;
			for (size_t p = 0; p < P; ++p)
				if (compared[me][p] && !after[p]) ps.push_back(p);
			for (size_t a = 0; a < ps.size(); ++a)
				for (size_t b = a + 1; b < ps.size(); ++b)
					add(ps[a], ps[b]);
		};
		while (grew) {
			grew = false;
			std::vector<bool> after(P, false);
			for (size_t s = S; s-- > 0;)
				if (ordered(s) && !streams[s].input) {
					after[w.slot_point(s, 0)] = true;
					placed_against(w.slot_point(s, 0), after);
				}
			for (size_t s = 0; s < S; ++s)
				if (ordered(s) && streams[s].input)
					placed_against(w.slot_point(s, 0), after);
			for (size_t i = 0; i < w.rel_points.size(); ++i) {
				const uint32_t v = w.shift[w.code_vars() + 2 * i];
				const auto& [p, q] = w.rel_points[i];
				if (v == data_bdd::leaf || !compared[p][q]) continue;
				const auto& [p2, q2] = w.rel_points[(v - w.code_vars()) / 2];
				add(p2, q2);
			}
		}
	}
	// The points a step places slot `me` among: those the window holds, then
	// the current slots of the streams `current`, as far as they are compared
	// with it, and so with each other.
	std::vector<size_t> placed_before(size_t me, const std::vector<bool>& current,
		size_t end) {
		std::vector<size_t> out;
		for (size_t p = 0; p < P; ++p)
			if (compared[me][p] && held(p)) out.push_back(p);
		for (size_t s = 0; s < end; ++s)
			if (current[s] && ordered(s) && compared[me][w.slot_point(s, 0)])
				out.push_back(w.slot_point(s, 0));
		return out;
	}
	// Renames the codes of the window's slots 1 .. d canonically, keeps
	// the bits and relations the steps to come read, and clears every
	// other variable. On a move read the preceding slot directly. The
	// shift of a retained relation keeps its two bits side by side.
	std::vector<int> canonical(const std::vector<int>& bits, bool advance = false) {
		std::vector<int> out(V, 0);
		std::map<size_t, std::map<size_t, size_t>> ren;
		for (size_t k = 1; k <= d; ++k)
			for (size_t s = 0; s < S; ++s) {
				if (!kept(s, k) || ordered(s)) continue;
				const auto& x = w.streams[s];
				size_t c = game.code_of(bits, s, k - size_t{advance});
				if (x.numbered() && w.name_of(x, c) == SIZE_MAX) {
					// The first member seen takes the low side of its new pair.
					auto& m = ren[x.tid];
					const size_t side = c & x.complement_bit;
					auto it = m.try_emplace(x.pair_of(c),
						(w.first_free(x) + m.size()) | side).first;
					c = it->second ^ side;
				}
				game.set_code(out, s, k, c);
				if (x.blasted())
					for (size_t b = 0; b < x.width; ++b)
						if (!later[w.var(s, k, b)]) out[w.var(s, k, b)] = 0;
			}
		for (size_t i = 0; i < w.rel_points.size(); ++i) {
			auto [p, q] = w.rel_points[i];
			if (!held(p) || !held(q) || !compared[p][q]) continue;
			const uint32_t v = w.code_vars() + 2 * (uint32_t)i;
			const uint32_t from = advance ? w.shift[v] : v;
			if (from == data_bdd::leaf) continue;
			out[v] = bits[from] > 0;
			out[v + 1] = bits[from + 1] > 0;
		}
		return out;
	}
	tref term(size_t s, size_t k) {
		const auto& x = streams[s];
		if (k == 0) return x.input
			? tau::build_in_var_at_t(build_var_name<node>(x.name), x.tid)
			: tau::build_out_var_at_t(build_var_name<node>(x.name), x.tid);
		return x.input ? tau::build_in_var_at_t_minus(x.name, k, x.tid)
			: tau::build_out_var_at_t_minus(x.name, k, x.tid);
	}
	tref zero(size_t s) { return build_bf_f_type<node>(streams[s].tid); }
	tref named(size_t s, size_t val) {
		return w.template named_value<node>(streams[s].tid, val);
	}

	// Keep atom numbers in first encounter order.
	enum atom_kind { named_value, element, equal_slot, opposite, set_bit,
		modular_value, below, above, equal_point, order_zero };
	using akey = std::tuple<bool, atom_kind, size_t, size_t, size_t, size_t>;
	std::map<akey, size_t> atom_index;
	std::vector<akey> atom_key;
	game_atoms atoms;
	std::vector<bool> atom_input;
	// a constant of a modular or an order type the type does not give
	bool missing = false;
	static tref order_test(atom_kind kind, tref x, tref p) {
		return kind == below ? tau::build_bf_lt(x, p)
			: kind == above ? tau::build_bf_lt(p, x) : tau::build_bf_eq(x, p);
	}
	size_t atom(bool eq, atom_kind kind, size_t s, size_t s2, size_t k2,
		size_t val)
	{
		akey key{ eq, kind, s, s2, k2, val };
		auto [it, fresh] = atom_index.try_emplace(key, atoms.size());
		if (!fresh) return it->second;
		const size_t tid = streams[s].tid;
		tref x = term(s, 0), a;
		const auto& ws = w.streams[s];
		if (kind == element) a = ws.table.template test<node>(val, x);
		else if (kind == named_value || kind == equal_slot || kind == opposite) {
			tref other = kind == named_value ? named(s, val)
				: kind == equal_slot ? term(s2, k2)
				: tau::build_bf_neg(term(s2, k2));
			a = eq ? tau::build_bf_eq(x, other) : tau::build_bf_neq(x, other);
		} else if (kind == set_bit || kind == modular_value || kind == order_zero) {
			tref c = kind == order_zero ? pack_zero_constant<node>(tid)
				: pack_value_constant<node>(tid,
					kind == set_bit ? size_t{1} << val : val);
			if (!c) missing = true, c = zero(s);
			a = kind == set_bit ? tau::build_bf_neq(tau::build_bf_and(x, c),
				zero(s)) : tau::build_bf_eq(x, c);
		} else {
			tref p = s2 == SIZE_MAX ? w.points[val].constant->get()
				: term(s2, k2);
			a = order_test(kind, x, p);
		}
		atom_key.push_back(key);
		atoms.emplace_back(a, "p" + std::to_string(atoms.size()));
		atom_input.push_back(streams[s].input);
		return atoms.size() - 1;
	}
	size_t point_atom(atom_kind kind, size_t s, size_t p) {
		const auto& x = w.points[p];
		return x.slot() ? atom(true, kind, s, x.s, x.k, 0)
			: atom(true, kind, s, SIZE_MAX, 0, p);
	}
	// The slots an input or an output of the step is compared with: the
	// window's kept slots, then the current values met before it.
	slot_list partners(size_t s, const std::vector<bool>& current, size_t end) {
		slot_list ps;
		const size_t tid = streams[s].tid;
		for (size_t k = 1; k <= d; ++k)
			for (size_t s2 = 0; s2 < S; ++s2)
				if (kept(s2, k) && streams[s2].tid == tid && w.streams[s2].numbered())
					ps.emplace_back(s2, k);
		for (size_t s2 = 0; s2 < end; ++s2)
			if (current[s2] && streams[s2].tid == tid && w.streams[s2].numbered()
				&& (streams[s2].input != streams[s].input || s2 < s))
					ps.emplace_back(s2, 0);
		return ps;
	}
	// Prefer the partner named by the specification, as in decode.
	slot_list named_first(size_t s, const std::vector<bool>& current) {
		auto ps = partners(s, current, S);
		std::stable_partition(ps.begin(), ps.end(), [&](const auto& p) {
			return game.names(s, 0, p.first, p.second); });
		return ps;
	}
	// The order slots a step that reads the inputs `current` places, each with
	// the points it is placed among: the inputs it does not read (open_slots),
	// then the outputs.
	std::vector<order_slot> step_slots(std::vector<bool> current) {
		std::vector<order_slot> out;
		for (bool input : { true, false })
			for (size_t s = 0; s < S; ++s) {
				if (!ordered(s) || streams[s].input != input || current[s])
					continue;
				const size_t me = w.slot_point(s, 0);
				out.push_back({ me, placed_before(me, current, S) });
				current[s] = true;
			}
		return out;
	}
	// The positions some move of system vertex u is taken from.
	std::map<size_t, data_bdd::id> any_of;
	data_bdd::id any_move(size_t u) {
		auto [it, fresh] = any_of.emplace(u, data_bdd::F);
		if (fresh) it->second = game.some_move(u);
		return it->second;
	}

	// Each query costs a run step. Beyond this budget a run chooses its
	// outputs at execution time.
	size_t asked = 0;
	static constexpr size_t most_asked = 64;
	// what a run gives output s where `left`, said of game.asked_output(s), is left to it
	tref taken(size_t s, tref left) {
		if (++asked > most_asked) return nullptr;
		auto chosen = nearest_step_outputs<node>(left, 0);
		if (!chosen.has_value() || !chosen.value()) return nullptr;
		const auto it = chosen.value()->find(game.asked_output(s));
		return it == chosen.value()->end() ? zero(s) : it->second;
	}
	bool choose_listed(size_t s, std::vector<int>& b, uint32_t& split,
		const auto& left)
	{
		const auto& table = w.streams[s].table;
		std::vector<size_t> codes;
		tref any = tau::_F();
		for (size_t c = 0; c < table.rows.size(); ++c) {
			if (left(c)) codes.push_back(c),
				any = tau::build_wff_or(any, table.template test<node>(c, game.asked_output(s)));
			if (split != data_bdd::leaf) return false;
		}
		const tref value = codes.size() < 2 ? nullptr : taken(s, any);
		if (value) std::erase_if(codes, [&](size_t c) {
			auto is = normalize_non_temp<node>(table.template test<node>(c, value));
			return !is.has_value() || !is.value()
				|| !tau::get(is.value()).equals_T(); });
		if (codes.size() != 1) return false;
		game.set_code(b, s, 0, codes[0]);
		return true;
	}

	bool choose_equality(size_t s, std::vector<int>& b, uint32_t& split,
		const auto& left)
	{
		const auto& x = w.streams[s];
		// whether a value kept or an input of the step has code c
		auto held = [&](size_t c) {
			for (size_t s2 = 0; s2 < S; ++s2)
				for (size_t k = 0; k <= d; ++k)
					if (streams[s2].tid == streams[s].tid && w.streams[s2].numbered()
						&& (k ? kept(s2, k) : streams[s2].input
							&& b[w.var(s2, 0, 0)] >= 0)
						&& game.code_of(b, s2, k) == c) return true;
			return false;
		};
		// A value without a name is left, so all but finitely many are: of
		// an algebra without atoms none of them is the least, and 1 is next.
		if (!x.two && !x.complement_bit && counts(s, 1) && left(1)
			&& pack_type_is_atomless<node>(streams[s].tid))
		{
			size_t other = constants(s);
			while (held(other)) ++other;
			if (other < x.patterns() && left(other)) {
				game.set_code(b, s, 0, 1);
				return true;
			}
		}
		if (split != data_bdd::leaf) return false;
		std::optional<size_t> only;
		tref choices = nullptr;
		for (size_t c = 0; c < x.patterns(); ++c) {
			const bool some = left(c);
			if (split != data_bdd::leaf) return false;
			if (!some) continue;
			if (!only) { only = c; continue; }
			// All values left have names. Their code order says
			// nothing about which of them the run takes.
			if (game.own_rule(s) || x.complement_bit || c >= constants(s))
				return false;
			if (!choices) choices = tau::build_bf_eq(game.asked_output(s),
				named(s, *only));
			choices = tau::build_wff_or(choices,
				tau::build_bf_eq(game.asked_output(s), named(s, c)));
		}
		if (choices) {
			const tref value = taken(s, choices);
			if (!value) return false;
			std::optional<size_t> code = w.template named_code<node>(x.tid, value);
			for (size_t j = 0; !code && j < constants(s); ++j)
				if (game.same(value, named(s, j)).value_or(false)) code = j;
			if (!code || !left(*code) || split != data_bdd::leaf)
				return false;
			only = *code;
		}
		if (!only) return false;
		const size_t name = w.name_of(x, *only);
		if ((name == SIZE_MAX || !counts(s, name)) && !held(*only)) return false;
		game.set_code(b, s, 0, *only);
		return true;
	}

	bool choose_modular(size_t s, data_bdd::id rest, std::vector<int>& b,
		const std::vector<bool>& open, uint32_t& split)
	{
		const auto& x = w.streams[s];
		std::vector<bool> gone(V, false);
		for (uint32_t v = 0; v < V; ++v) gone[v] = b[v] < 0 && !open[v]
			&& !(v < w.code_vars() && w.slot(v) == std::pair{ s, size_t{ 0 } });
		// the bits the case knows go in first: the whole table of a product of
		// two inputs, walked for each of its cases, would take minutes
		const data_bdd::id f = bdd.quantify(rest, gone, true, &b);
		if (bdd.full) return false;
		for (uint32_t v : game.read_beside(f, b)) if (open[v]) {
			split = v;
			return false;
		}
		// one value that is left is no choice
		std::vector<int> one = b;
		if (!game.pick(f, one, &open, &split)) return false;
		data_bdd::id other = data_bdd::F;
		for (size_t i = 0; i < x.width; ++i) {
			const uint32_t v = w.var(s, 0, i);
			other = bdd.disj(other, bdd.var(v, one[v] <= 0));
		}
		std::vector<int> two = b;
		const bool choice = game.pick(bdd.conj(f, other), two, &open, &split);
		if (bdd.full || split != data_bdd::leaf) return false;
		if (!choice) {
			for (size_t i = 0; i < x.width; ++i)
				b[w.var(s, 0, i)] = one[w.var(s, 0, i)] > 0;
			return true;
		}
		std::map<uint32_t, tref> said;
		for (size_t i = 0; i < x.width; ++i) {
			auto what = game.says(w.var(s, 0, i), {}, s, game.asked_output(s));
			if (!what.has_value()) return false;
			said.emplace(w.var(s, 0, i), what.value());
		}
		const tref chosen = taken(s, game.in_words(f, b, said));
		const auto value = !chosen ? std::nullopt
			: modular_code<node>(streams[s].tid, chosen);
		if (!value) return false;
		game.set_code(b, s, 0, static_cast<size_t>(*value));
		return true;
	}

	bool as_a_run(data_bdd::id rest, std::vector<int>& b,
		const std::vector<bool>& open, uint32_t& split)
	{
		for (size_t s : game.outputs_in_order()) {
			const auto& x = w.streams[s];
			if (x.order) continue;
			auto left = [&](size_t c) {
				std::vector<int> with = b;
				game.set_code(with, s, 0, c);
				return game.pick(rest, with, &open, &split);
			};
			if (!game.own_rule(s) && x.table.rows.empty()
				&& counts(s, 0) && left(0))
			{
				game.set_code(b, s, 0, 0);
				continue;
			}
			if (split != data_bdd::leaf) return false;
			if (!x.table.rows.empty()) {
				if (!choose_listed(s, b, split, left)) return false;
			} else if (!x.blasted()) {
				if (!choose_equality(s, b, split, left)) return false;
			} else if (!choose_modular(s, rest, b, open, split)) return false;
		}
		return true;
	}

	struct medge {
		std::map<size_t, int8_t> guard;  // input atom -> 1 or -1
		std::vector<size_t> out;         // output atoms, all positive
		size_t dst = 0;
	};
	using skey = std::pair<size_t, std::vector<int>>;
	std::map<skey, size_t> state_of;
	std::vector<skey> states;
	std::vector<std::vector<medge>> edges;
	size_t edge_count = 0;
	size_t state(size_t vx, std::vector<int> bits) {
		if (vs[vx].picks != 0) bits.assign(V, 0);
		skey key{ vx, std::move(bits) };
		auto [it, fresh] = state_of.emplace(key, states.size());
		if (fresh) states.push_back(it->first), edges.emplace_back();
		return it->second;
	}
	std::vector<std::vector<bool>> asked_at; // per state, by stream
	std::vector<int> start;
	size_t first = 0;
	// the start: the codes `from` gives, else inputs 0 before step 0,
	// outputs and the order of the kept slots as won_init allows
	bool start_at(const std::vector<int>* from) {
		std::vector<order_slot> start_slots;
		if (from) start = *from;
		else if (w.has_order()) {
			const auto win = game.initial_window();
			auto known = game.encode(win, true);
			const bool have = known.has_value() && known.value();
			if (have) start = std::move(*known.value());
			game.rep.append(std::move(known).report());
			if (!have) return false;
			start_slots = game.open_slots(win);
		} else {
			for (size_t s = 0; s < S; ++s)
				if (!streams[s].input)
					for (size_t k = 1; k <= d; ++k)
						if (kept(s, k))
							for (size_t b = 0; b < w.streams[s].width; ++b)
								start[w.var(s, k, b)] = -1;
		}
		if (bdd.full || !game.settle_start(start, start_slots)) return false;
		// A run chooses the values before step 0 one by one where 0 for all of them
		// does not win.
		if (!from && !machine_chooses) for (uint32_t v = 0; v < w.code_vars(); ++v)
			if (start[v] > 0) return false;
		first = state(game.follow(game.init), canonical(start));
		return true;
	}

	// What the inputs of one step are in state q, a window over vertex vx.
	struct input_case {
		size_t q, vx;
		const std::vector<bool>& need; // by stream, the inputs a run asks for
		std::vector<size_t> ins;       // the same as a list
		std::vector<order_slot> slots; // the order slots the step places
		std::vector<bool> open;        // the input bits a case may split on
		std::vector<int> bits;         // the codes, -1 where not known
		// by order input, the atoms that place it among the points before it
		std::vector<std::vector<size_t>> placed;
	};

	bool discover_states() {
		for (size_t q = 0; q < states.size(); ++q) {
			if (states.size() > max_states || edge_count > max_edges)
				return false;
			const size_t vx = states[q].first;
			asked_at.emplace_back(S, false);
			if (vs[vx].picks != 0) {
				// a sink: the play is decided
				edges[q].push_back({ {}, {}, q });
				++edge_count;
				continue;
			}
			// the inputs that a run asks for here
			typename base::place here;
			here.at = vx;
			std::vector<int> before = states[q].second;
			for (uint32_t x = 0; x < w.cell_vars(); ++x)
				game.slots_of(x, [&](size_t, size_t k) { if (!k) before[x] = -1; });
			auto& need = asked_at.back();
			need = game.inputs_asked(here, [&](size_t i) { return game.reads_beside(i, before); });
			// Discovering a successor can reallocate states. Keep an independent window.
			input_case in{ q, vx, need, {}, step_slots(need), std::vector<bool>(V),
				states[q].second, std::vector<std::vector<size_t>>(S) };
			for (size_t s = 0; s < S; ++s) if (need[s]) {
				in.ins.push_back(s);
				if (!w.streams[s].blasted()) continue;
				for (size_t b = 0; b < w.streams[s].width; ++b) {
					in.open[w.var(s, 0, b)] = true;
					in.bits[w.var(s, 0, b)] = -1;
				}
			}
			if (!enumerate_inputs(in, 0) || missing) return false;
		}
		return states.size() <= max_states && edge_count <= max_edges;
	}

	// every choice of codes for the inputs read
	bool enumerate_inputs(input_case& in, size_t i) {
		if (i == in.ins.size()) return add_case(in);
		const size_t s = in.ins[i];
		const auto& x = w.streams[s];
		if (x.blasted()) return enumerate_inputs(in, i + 1);
		if (x.order) {
			// every place among the points before it that it is compared
			// with: the gap below class g (even 2g) or class g itself
			// (odd 2g + 1)
			const size_t me = w.slot_point(s, 0);
			// Inputs are visited by increasing stream number.
			const auto cs = w.classes_of(in.bits, placed_before(me, in.need, s));
			const std::vector<int> saved = in.bits;
			for (size_t pos = 0; pos <= 2 * cs.size(); ++pos) {
				const size_t g = pos / 2;
				const bool on = pos % 2;
				in.placed[s].clear();
				for (size_t c = 0; c < cs.size(); ++c)
					for (size_t p : cs[c])
						w.compare_as(in.bits, me, p, c < g ? 1
							: on && c == g ? 0 : -1);
				if (on) in.placed[s].push_back(point_atom(equal_point, s, cs[g][0]));
				else {
					if (g > 0) in.placed[s].push_back(
						point_atom(above, s, cs[g - 1][0]));
					if (g < cs.size()) in.placed[s].push_back(
						point_atom(below, s, cs[g][0]));
				}
				if (!enumerate_inputs(in, i + 1)) return false;
				in.bits = saved;
			}
			in.placed[s].clear();
			return true;
		}
		std::vector<size_t> codes;
		if (x.finite()) {
			codes.resize(x.two ? 2 : x.table.rows.size());
			std::iota(codes.begin(), codes.end(), size_t{0});
		} else {
			std::set<size_t> held_codes;
			for (auto [s2, k2] : partners(s, in.need, s)) {
				const size_t c2 = game.code_of(in.bits, s2, k2);
				if (w.name_of(x, c2) == SIZE_MAX || !counts(s, c2))
					held_codes.insert(x.pair_of(c2));
			}
			size_t fresh = w.first_free(x);
			while (held_codes.contains(fresh)) ++fresh;
			held_codes.insert(fresh);
			for (size_t n = 0; n < constants(s); ++n)
				if (counts(s, n)) codes.push_back(x.code_for_name(n));
			// A fresh pair has no orientation yet.
			const size_t limit = x.complement_bit ? x.complement_bit : x.patterns();
			for (size_t p : held_codes) {
				if (p >= limit) return false;
				codes.push_back(p);
				if (x.complement_bit && p != fresh) codes.push_back(p | x.complement_bit);
			}
		}
		for (size_t c : codes) {
			game.set_code(in.bits, s, 0, c);
			if (!enumerate_inputs(in, i + 1)) return false;
		}
		game.set_code(in.bits, s, 0, 0);
		return true;
	}

	void open_outputs(std::vector<int>& full) {
		for (size_t s = 0; s < S; ++s)
			if (!streams[s].input)
				for (size_t b = 0; b < w.streams[s].width; ++b)
					full[w.var(s, 0, b)] = -1;
		for (size_t i = 0; i < w.rel_points.size(); ++i) {
			auto [p, p2] = w.rel_points[i];
			for (size_t r : { p, p2 }) {
				const auto& x = w.points[r];
				if (x.slot() && x.k == 0 && !streams[x.s].input)
					full[w.code_vars() + 2 * i]
						= full[w.code_vars() + 2 * i + 1] = -1;
			}
		}
	}

	// whether an order output has the value of a point, and no move gives
	// it another one: a constant, a value of a step before or an input
	// that is asked for
	bool only_place(const input_case& in, const order_slot& x, data_bdd::id any,
		const std::vector<int>& full, const std::vector<int>& unchosen, uint32_t& split)
	{
		const auto p = std::ranges::find_if(x.beside, [&](size_t q) {
			const auto& at = w.points[q];
			return (!at.slot() || at.k || in.need[at.s])
				&& w.relation(x.slot, q)
				&& !w.compare(full, x.slot, q); });
		if (p == x.beside.end()) return false;
		std::vector<int> two = unchosen;
		return !game.settle(bdd.conj(any, bdd.var(
			w.relation(x.slot, *p)->first + 1, false)), two, in.slots,
			[&](data_bdd::id rest, std::vector<int>& b) {
				return game.pick(rest, b, &in.open, &split); },
			&in.open, &split);
	}

	// whether the order outputs @p loose can have any values with this move, each
	// whatever the others have, and no later step reads them: a run takes 0
	// then. The other outputs stay where @p full has them.
	bool any_place(const input_case& in, const std::vector<size_t>& loose,
		size_t next, size_t move, const std::vector<int>& full, uint32_t& split)
	{
		if (std::ranges::any_of(loose, [&](size_t x) { return reach[w.points[x].s]; }))
			return false;
		auto somewhere = [&](data_bdd::id f) {
			for (size_t x : loose)
				f = quantify_slot(w, bdd, game.taken_out, f, x, true);
			uint32_t met = data_bdd::leaf;
			const auto holds = game.eval(f, full, &met);
			if (!holds && in.open[met]) split = met;
			return holds.value_or(true);
		};
		for (size_t j = 0; j < move; ++j)
			if (somewhere(game.moves[next][j])) return false;
		return !somewhere(bdd.neg(game.moves[next][move]));
	}

	// Both players take the first satisfied edge. An unknown bit stops
	// this search only if it is an input on which the case can split.
	size_t first_match(size_t vx, const std::vector<data_bdd::id>& tests,
		const std::vector<int>& bits, const std::vector<bool>& open, uint32_t& split)
	{
		for (size_t j = 0; j < vs[vx].dst.size(); ++j) {
			uint32_t met = data_bdd::leaf;
			if (game.eval(tests[j], bits, &met).value_or(false)) return j;
			if (met != data_bdd::leaf && open[met]) { split = met; break; }
		}
		return SIZE_MAX;
	}

	bool add_case(input_case& in) {
		uint32_t split = data_bdd::leaf;
		auto branch = [&]() {
			const uint32_t u = split;
			for (int b : { 0, 1 }) {
				in.bits[u] = b;
				if (!add_case(in)) return false;
			}
			in.bits[u] = -1;
			return true;
		};
		const size_t j = first_match(in.vx, game.labels[in.vx], in.bits, in.open, split);
		if (split != data_bdd::leaf) return branch();
		if (j == SIZE_MAX) return false;
		const size_t next = game.follow(vs[in.vx].dst[j]);
		if (vs[next].picks == 0) return false;
		std::vector<int> full = in.bits;
		size_t after = SIZE_MAX;
		std::vector<bool> any_value(S, false);
		if (vs[next].picks == 1) {
			open_outputs(full);
			const data_bdd::id any = any_move(next);
			if (bdd.full) return false;
			const std::vector<int> unchosen = full;
			auto choose_codes = [&](data_bdd::id rest, std::vector<int>& b) {
				return (machine_chooses || as_a_run(rest, b, in.open, split))
					&& game.pick(rest, b, &in.open, &split); };
			if (!game.settle(any, full, in.slots, choose_codes, &in.open, &split)) {
				if (bdd.full) return false;
				if (split != data_bdd::leaf) return branch();
				return false;
			}
			for (uint32_t x = 0; x < V; ++x)
				if (in.open[x] && in.bits[x] < 0) full[x] = -1;
			const size_t move = first_match(next, game.moves[next], full, in.open, split);
			if (split != data_bdd::leaf) return branch();
			if (move == SIZE_MAX) return false;
			after = game.follow(vs[next].dst[move]);
			if (vs[after].picks != 0 && vs[after].picks != -1) return false;
			std::vector<size_t> loose;
			if (!machine_chooses) for (const order_slot& x : in.slots) {
				const size_t s = w.points[x.slot].s;
				if (streams[s].input) continue;
				const bool only = only_place(in, x, any, full, unchosen, split);
				if (bdd.full) return false;
				if (split != data_bdd::leaf) return branch();
				if (only) continue;
				loose.push_back(x.slot);
				any_value[s] = true;
			}
			if (!loose.empty()) {
				const bool placed = any_place(in, loose, next, move, full, split);
				if (bdd.full) return false;
				if (split != data_bdd::leaf) return branch();
				if (!placed) return false;
			}
			// the open bits the next state keeps
			for (uint32_t x = 0; x < V; ++x)
				if (const uint32_t now = w.shift[x]; later[x]
					&& now != data_bdd::leaf && in.open[now]
					&& in.bits[now] < 0)
				{
					split = now;
					return branch();
				}
		}
		medge e;
		write_guard(e, in);
		if (vs[next].picks != 1) e.dst = state(next, {});
		else {
			write_outputs(e, in.need, full, any_value);
			e.dst = state(after, canonical(full, true));
			// An order output is solved after the outputs it is placed against.
			if (!w.has_order()) std::sort(e.out.begin(), e.out.end());
		}
		edges[in.q].push_back(std::move(e));
		return ++edge_count <= max_edges;
	}

	// the guard: every atom of an input read
	void write_guard(medge& e, const input_case& in) {
		for (size_t s : in.ins) {
			const auto& x = w.streams[s];
			const size_t c = game.code_of(in.bits, s, 0);
			if (x.blasted()) {
				for (size_t b = 0; b < x.width; ++b)
					if (in.bits[w.var(s, 0, b)] >= 0)
						e.guard[atom(true, set_bit, s, 0, 0, b)]
							= in.bits[w.var(s, 0, b)] ? 1 : -1;
			} else if (x.order)
				for (size_t a : in.placed[s]) e.guard[a] = 1;
			else if (x.two) e.guard[atom(true, named_value, s, 0, 0, 1)]
				= c ? 1 : -1;
			else if (!x.table.rows.empty()) {
				const size_t val = x.table.row(c);
				for (size_t i = 0; i < x.table.rows.size(); ++i)
					e.guard[atom(true, element, s, 0, 0, i)] = val == i ? 1 : -1;
			} else {
				const size_t name = w.name_of(x, c);
				for (size_t val = 0; val < constants(s); ++val)
					if (counts(s, val)) e.guard[atom(true, named_value, s, 0, 0, val)]
						= name == val ? 1 : -1;
				for (auto [s2, k2] : partners(s, in.need, S)) {
					const size_t c2 = game.code_of(in.bits, s2, k2);
					e.guard[atom(true, equal_slot, s, s2, k2, 0)]
						= c == c2 ? 1 : -1;
					if (x.complement_bit) e.guard[atom(true, opposite, s, s2,
						k2, 0)] = (c ^ c2) == x.complement_bit ? 1 : -1;
				}
			}
		}
	}

	// Use the first equal point, or the tightest bounds in encounter order.
	// An empty set of points leaves the value at zero.
	bool describe_order(size_t me, const std::vector<int>& bits,
		const std::vector<size_t>& points, const auto& emit)
	{
		size_t lo = SIZE_MAX, hi = SIZE_MAX;
		for (size_t p : points) {
			const int r = w.compare(bits, me, p);
			if (!r) return emit(equal_point, p);
			if (r > 0) {
				if (lo == SIZE_MAX || w.compare(bits, p, lo) > 0) lo = p;
			} else if (hi == SIZE_MAX || w.compare(bits, p, hi) < 0) hi = p;
		}
		if (lo == SIZE_MAX && hi == SIZE_MAX) return emit(order_zero, 0);
		return (lo == SIZE_MAX || emit(above, lo)) && (hi == SIZE_MAX || emit(below, hi));
	}

	// Prefer a partner to a named tau value in an output so the program
	// keeps its written form. An unnamed code with no partner is fresh.
	void describe_code(size_t s, size_t back, size_t c, const std::vector<int>& bits,
		const auto& partners_of, const auto& value, const auto& slot)
	{
		const auto& x = w.streams[s];
		const size_t name = w.name_of(x, c);
		if (name != SIZE_MAX && (back || !is_tau_type<node>(streams[s].tid)))
			return value(true, name);
		const auto& ps = partners_of();
		for (auto [other, k] : ps) {
			if (back && streams[other].tid != streams[s].tid) continue;
			const size_t code = game.code_of(bits, other, k);
			if (x.can_copy(c, code, name != SIZE_MAX))
				return slot(true, other, k, c != code);
		}
		if (name != SIZE_MAX) return value(true, name);
		for (size_t v = 0; v < constants(s); ++v) value(false, v);
		for (auto [other, k] : ps)
			if (!back || streams[other].tid == streams[s].tid) slot(false, other, k, false);
	}

	void write_outputs(medge& e, const std::vector<bool>& need,
		const std::vector<int>& full, const std::vector<bool>& any_value)
	{
		std::vector<bool> current = need;
		for (size_t s = 0; s < S; ++s) {
			if (streams[s].input) continue;
			const auto& x = w.streams[s];
			auto add = [&](atom_kind kind, size_t v) {
				e.out.push_back(atom(true, kind, s, 0, 0, v));
			};
			if (any_value[s]) { add(order_zero, 0); continue; }
			if (x.order) {
				const size_t me = w.slot_point(s, 0);
				describe_order(me, full, placed_before(me, current, S), [&](atom_kind kind, size_t p) {
					if (kind == order_zero) add(order_zero, 0);
					else e.out.push_back(point_atom(kind, s, p));
					return true;
				});
			} else {
				if (!read0[s] && !reach[s]) continue;
				const size_t c = game.code_of(full, s, 0);
				if (x.blasted()) add(modular_value, c);
				else if (x.two) add(named_value, c);
				else if (!x.table.rows.empty()) add(element, x.table.row(c));
				else describe_code(s, 0, c, full, [&] { return named_first(s, current); },
					[&](bool eq, size_t v) { e.out.push_back(atom(eq, named_value, s, 0, 0, v)); },
					[&](bool eq, size_t t, size_t k, bool flip) {
						e.out.push_back(atom(eq, flip ? opposite : equal_slot, s, t, k, 0));
						if (!eq && x.complement_bit) e.out.push_back(atom(false, opposite, s, t, k, 0));
					});
			}
			current[s] = true;
		}
	}

	// minimization: states that ask for the same inputs, with the same edges into
	// the same blocks
	size_t minimize(std::vector<size_t>& block) {
		const size_t askings = initial_blocks(block,
			[&](size_t q) -> const auto& { return asked_at[q]; });
		using guard = std::vector<std::pair<size_t, int8_t>>;
		return refine_by_moves(block, askings, [&](size_t q) {
			std::vector<std::tuple<guard, std::vector<size_t>, size_t>> sig;
			for (const auto& e : edges[q])
				sig.emplace_back(guard(e.guard.begin(), e.guard.end()), e.out, block[e.dst]);
			std::ranges::sort(sig);
			return sig;
		});
	}

	struct mealy_edge {
		std::vector<std::pair<size_t, int8_t>> guard;
		std::vector<size_t> out;
		size_t dst = 0;
	};
	using medges = std::vector<mealy_edge>;
	// Whether atom `a` reads the current value of input `s`.
	bool reads_input(size_t a, size_t s) {
		const auto& [eq, kind, s1, s2, k2, val] = atom_key[a];
		const bool slot = kind == equal_slot || kind == opposite
			|| kind == below || kind == above || kind == equal_point;
		return s1 == s || (slot && k2 == 0 && s2 == s);
	}
	// Split on the first unread input equal to zero. This names all inputs
	// a run asks for with only one extra edge per input.
	bool include_unread(std::vector<medges>& machine,
		const std::vector<size_t>& representative)
	{
		for (size_t q = 0; q < machine.size(); ++q) {
			std::vector<size_t> unread;
			for (size_t s = 0; s < S; ++s) {
				if (!asked_at[representative[q]][s]) continue;
				bool here = false;
				for (const auto& e : machine[q]) {
					for (auto g : e.guard)
						here = here || reads_input(g.first, s);
					for (size_t a : e.out)
						here = here || reads_input(a, s);
				}
				if (here) continue;
				// whether a program is 0 is a question about all its runs
				if (is_tau_type<node>(streams[s].tid)) return false;
				unread.push_back(atom(true, ordered(s) ? order_zero : named_value, s, 0, 0,
					w.streams[s].two));
			}
			if (unread.empty()) continue;
			medges split;
			for (const auto& e : machine[q])
				for (size_t i = 0; i <= unread.size(); ++i) {
					auto m = e;
					for (size_t j = 0; j < i; ++j)
						m.guard.emplace_back(unread[j], int8_t{ -1 });
					if (i < unread.size())
						m.guard.emplace_back(unread[i], int8_t{ 1 });
					split.push_back(std::move(m));
				}
			machine[q] = std::move(split);
		}
		return !missing;
	}

	void write_automaton(ltl_aba_solution<node>& sol, const std::vector<medges>& machine) {
		sol.atoms = std::move(atoms);
		std::vector<int> ap_of(sol.atoms.size());
		for (bool input : { true, false })
			for (size_t i = 0; i < sol.atoms.size(); ++i) if (atom_input[i] == input) {
				ap_of[i] = (int)sol.aut.aps.size();
				sol.aut.aps.push_back(sol.atoms[i].second);
				(input ? sol.input_props : sol.output_props).push_back(sol.atoms[i].second);
			}
		for (size_t q = 0; q < machine.size(); ++q)
			for (const auto& e : machine[q]) {
				std::string label;
				auto lit = [&](size_t a, bool pos) {
					if (!label.empty()) label += "&";
					label += (pos ? "" : "!") + std::to_string(ap_of[a]);
				};
				for (auto [a, g] : e.guard) lit(a, g > 0);
				for (size_t a : e.out) lit(a, true);
				sol.aut.edges[q].push_back({ label.empty() ? "t" : label,
					e.dst, false });
			}
	}

	// the values before step 0: 0 for the inputs, the start's codes for
	// the outputs, and for the order streams points placed as the start
	// orders them, each against the constants and the slots before it
	bool write_history(ltl_aba_solution<node>& sol) {
		auto at = [&](size_t s, size_t k) {
			const auto& x = streams[s];
			return x.input ? build_in_var_at_n<node>(x.name, -(int_t)k, x.tid)
				: build_out_var_at_n<node>(x.name, -(int_t)k, x.tid);
		};
		auto point_at = [&](size_t p) {
			const auto& x = w.points[p];
			return x.slot() ? at(x.s, x.k) : x.constant->get();
		};
		slot_list met;
		std::vector<size_t> met_points;
		for (size_t k = 1; k <= d; ++k)
			for (size_t s = 0; s < S; ++s) {
				if (!kept(s, k)) continue;
				const auto& x = w.streams[s];
				const size_t c = game.code_of(start, s, k);
				tref v = at(s, k);
				if (x.order) {
					const size_t me = w.slot_point(s, k);
					std::vector<size_t> known;
					for (size_t p = 0; p < w.points.size(); ++p)
						if (!w.points[p].slot() && w.in_one_group(me, p))
							known.push_back(p);
					for (size_t p : met_points)
						if (w.in_one_group(me, p)) known.push_back(p);
					if (!describe_order(me, start, known, [&](atom_kind kind, size_t p) {
						tref y = kind == order_zero ? pack_zero_constant<node>(streams[s].tid)
							: point_at(p);
						if (!y) return false;
						sol.history.push_back(order_test(kind, v, y));
						return true;
					})) return false;
					met_points.push_back(me);
					continue;
				}
				if (x.blasted()) {
					tref e = pack_value_constant<node>(streams[s].tid, c);
					if (!e) return false;
					sol.history.push_back(tau::build_bf_eq(v, e));
				} else if (!x.table.rows.empty())
					sol.history.push_back(x.table.template test<node>(c, v));
				else {
					auto compare = [&](bool eq, tref y) {
						sol.history.push_back(eq ? tau::build_bf_eq(v, y) : tau::build_bf_neq(v, y));
					};
					describe_code(s, k, c, start, [&]() -> const slot_list& { return met; },
						[&](bool eq, size_t val) { compare(eq, named(s, val)); },
						[&](bool eq, size_t t, size_t back, bool flip) {
							tref y = at(t, back);
							compare(eq, flip ? tau::build_bf_neg(y) : y);
							if (!eq && x.complement_bit) compare(false, tau::build_bf_neg(y));
						});
				}
				if (x.numbered()) met.emplace_back(s, k);
			}
		return true;
	}

	bool publish() {
		std::vector<size_t> block(states.size());
		const size_t blocks = minimize(block);
		auto view = std::make_shared<ltl_aba_solution<node>>();
		auto& sol = *view;
		sol.data_game = true;
		sol.lookback = (int_t)d;
		sol.aut.num_states = blocks;
		sol.aut.initial_state = block[first];
		sol.aut.edges.resize(blocks);
		sol.aut.state_accepting.assign(blocks, false);
		std::vector<medges> machine(blocks);
		std::vector<size_t> representative(blocks, SIZE_MAX);
		for (size_t q = 0; q < states.size(); ++q) {
			if (representative[block[q]] != SIZE_MAX) continue;
			representative[block[q]] = q;
			for (const auto& e : edges[q])
				machine[block[q]].push_back({ { e.guard.begin(), e.guard.end() },
					e.out, block[e.dst] });
		}
		if (!include_unread(machine, representative)) return false;
		write_automaton(sol, machine);
		if (!write_history(sol)) return false;
		game.view = std::move(view);
		return true;
	}
};

// Makes the view from the codes before step 0 when given. Leaves it
// unchanged when the machine needs more than
// `max_states`, `max_edges` or the room of the table, or when a case has no one
// move that plays it.
template <NodeType node>
bool code_strategy<node>::build_mealy(size_t max_states, size_t max_edges,
	const std::vector<int>* from)
{
	// a machine has no place for a value that its reader does not supply
	if (!max_states || std::ranges::any_of(this->streams, [](const auto& s) {
		return is_written_value_name(s.name); })) return false;
	// Leave room for moves after a failed view. A program needs the view
	// itself and can use all remaining nodes.
	struct room_guard {
		data_bdd& b;
		const bool was_full;
		const size_t limit;
		~room_guard() { b.limit = limit; if (!was_full) b.full = false; }
	} guard{ bdd, bdd.full, bdd.limit };
	bdd.grow_at_most(unbounded_view ? bdd.room() : bdd.room() / 2);
	mealy_builder build(*this, max_states, max_edges);
	build.scan_reads();
	build.find_comparisons();
	if (!build.start_at(from) || !build.discover_states()) return false;
	return build.publish();
}

// The strategy of a game played on formula_regions.
template <NodeType node>
struct formula_strategy : data_game_strategy<node> {
	using base = data_game_strategy<node>;
	using tau = tree<node>;
	using typename base::window;
	using typename base::values;
	using typename base::solver_fn;
	using base::streams;
	using base::index;
	using base::rep;

	std::vector<std::vector<htref>> labels, moves;
	htref won_init;

protected:

	// Every question about the current step uses the same output names.
	tref at_step(tref f, const window& win) {
		subtree_map<node, tref> m;
		for (tref x : tau::get(f).select_top(is_child<node, tau::io_var>)) {
			const size_t s = index.at(get_var_name<node>(x));
			const size_t k = (size_t)get_io_var_shift<node>(x);
			tref val = win[s][k];
			m.emplace(x, tau::trim(val ? val : this->asked_output(s)));
		}
		return rewriter::replace<node>(f, m);
	}

	virtual std::optional<bool> decide(tref q) {
		return normalized_truth<node>(q, rep);
	}

	result<std::optional<bool>> truth(tref f, const window& win) {
		result<std::optional<bool>> r;
		auto v = decide(at_step(f, win));
		r.append(std::move(rep));
		rep.clear();
		return r.with_value(v);
	}

	// A value that is not known counts as one that can be any, so what reads one
	// from before the step reads the input as well.
	std::vector<bool> reads_now(size_t i, const window& win) override {
		std::vector<bool> out(streams.size());
		// marks the streams that `f` reads at the step
		auto mark = [&](tref f) {
			for (tref x : tau::get(f).select_top(is_child<node, tau::io_var>))
				if (!get_io_var_shift<node>(x))
					out[index.at(get_var_name<node>(x))] = true;
		};
		for (const auto* fs : { &labels[i], &moves[i] })
			for (const auto& f : *fs) {
				bool known = true;
				subtree_map<node, tref> m;
				for (tref x : tau::get(f->get()).select_top(
					is_child<node, tau::io_var>))
				{
					const size_t of = index.at(get_var_name<node>(x));
					const size_t k = (size_t)get_io_var_shift<node>(x);
					if (k && win[of][k]) m.emplace(x, tau::trim(win[of][k]));
					else if (k) known = false;
				}
				mark(known ? rewriter::replace<node>(f->get(), m) : f->get());
			}
		return out;
	}

	result<std::optional<bool>> won_from(const window& win) override {
		return truth(won_init->get(), win);
	}

	std::vector<bool> find_slots(size_t i) const override {
		std::vector<bool> read(streams.size() * (this->depth + 1), false);
		for (const auto* fs : { &labels[i], &moves[i] })
			for (const auto& f : *fs) for (tref x : tau::get(f->get())
				.select_top(is_child<node, tau::io_var>))
				if (auto it = index.find(get_var_name<node>(x));
					it != index.end()) read[it->second * (this->depth + 1)
						+ (size_t)get_io_var_shift<node>(x)] = true;
		return read;
	}

	result<std::optional<bool>> holds_edge(size_t i, size_t j, const window& win)
		override
	{
		return truth((this->v[i].picks == 1 ? moves : labels)[i][j]->get(), win);
	}

	result<tref> values_left(size_t i, const window& win, size_t, tref) override {
		tref any = tau::_F();
		for (const auto& m : moves[i])
			any = tau::build_wff_or(any, m->get());
		return result<tref>{}.with_value(at_step(any, win));
	}

	result<bool> choose_before(typename base::place& p,
		const solver_fn& solve) override
	{
		return choose_initial<false>(p, [&](tref q) { return solve(q, 0); });
	}

	template <bool verify, typename Solve>
	result<bool> choose_initial(typename base::place& p, Solve solve) {
		result<bool> r;
		auto& before = p.before;
		const size_t n = streams.size();
		subtree_map<node, tref> m;
		for (tref x : tau::get(won_init->get()).select_top(
			is_child<node, tau::io_var>))
		{
			const size_t s = index.at(get_var_name<node>(x));
			const size_t k = (size_t)get_io_var_shift<node>(x);
			const size_t tid = streams[s].tid;
			m.emplace(x, tau::trim(streams[s].input
				? input_before_start<node>(tid)
				: this->before_var(s, k, tid)));
		}
		TAU_TRY(auto sol, solve(rewriter::replace<node>(won_init->get(), m)));
		if (!sol) return r.with_value(false);
		window win;
		if constexpr (verify)
			win.assign(n, std::vector<tref>(this->depth + 1, nullptr));
		before.assign(n, {});
		for (size_t s = 0; s < n; ++s)
			for (size_t k = 1; k <= this->depth; ++k) {
				const size_t tid = streams[s].tid;
				tref x = streams[s].input
					? input_before_start<node>(tid)
					: this->value_before_start(*sol, this->before_var(s, k, tid), tid);
				before[s].push_back(tau::geth(x));
				if constexpr (verify) win[s][k] = x;
			}
		if constexpr (verify) {
			TAU_TRY(auto won, won_from(win));
			if (!won) return r.with_error(code::solver_error,
				"the data game strategy cannot decide whether its values "
				"before step 0 reach the region it has won");
			if (!*won) return r.with_error(code::internal_error,
				"the values the data game strategy chose before step 0 do "
				"not reach the region it has won");
		}
		return r.with_value(true);
	}
};

// Whether the regions that keep their quantifiers over `tid`
// (formula_regions::closed_type) give moves to play: the algebra of the type
// decides their closed questions (pack_decide_closed) and its own `solve`
// gives a model of a formula with quantifiers, as bv's does through cvc5.
// An algebra without both keeps such regions without moves.
template <NodeType node>
static bool closed_regions_give_moves(size_t tid) {
	return pack_type_decides_closed<node>(tid)
		&& pack_owner_apply<node>(tid, [&]<typename BA>()
			-> std::optional<bool> {
				if constexpr (ba_has_solve<node, BA>) return true;
				return std::nullopt;
			}).value_or(false);
}

// The owner decides the closed questions of a step. Keep its model of
// the initial region and check that choice against the region too.
template <NodeType node>
struct closed_formula_strategy : formula_strategy<node> {
	using base = formula_strategy<node>;
	using tau = tree<node>;
	using typename base::values;
	using typename base::solver_fn;
	using base::rep;

	size_t closed_type = 0;

	explicit closed_formula_strategy(size_t tid) : closed_type(tid) {}

protected:

	std::optional<bool> decide(tref q) override {
		poll_limits();
		return region_truth<node>(q, rep, true);
	}

	// A model of `q`, whose free variables are outputs, from the solver of
	// the algebra; nullopt when `q` has none. A question that ran out of its
	// budget, or that reached a limit of the command, is no "none".
	result<std::optional<values>> model(tref q) {
		result<std::optional<values>> r;
		poll_limits();
		if (tau::get(q).get_free_vars().empty()) {
			auto holds = decide(q);
			r.append(std::move(rep));
			rep.clear();
			if (!holds) return r.with_error(code::solver_error,
				"the data game strategy cannot decide a question of "
				"its regions");
			if (!*holds) return r.with_value(std::nullopt);
			return r.with_value(std::optional<values>(values{}));
		}
		auto solved = pack_solve<node, values>(closed_type, q);
		TAU_TRY(auto sol, std::move(solved));
		if (!sol) {
			check_limits();
			if (!time_budget_exhausted().empty())
				return r.with_error(code::solver_error,
					"the data game strategy ran out of time on a "
					"question of its regions: "
					+ time_budget_exhausted());
		}
		return r.with_value(std::move(sol));
	}

	result<bool> choose_before(typename base::place& p, const solver_fn&) override {
		return this->template choose_initial<true>(p,
			[&](tref q) { return model(q); });
	}
};

// Only equality-only outputs choose by the points beside them. A rule
// connects all its outputs, including those of other types. Without
// separate rules, every atom belongs to the same one.
template <NodeType node>
void read_compared_points(data_game_strategy<node>& st, const trefs& rules,
	const game_atoms& atoms)
{
	using tau = tree<node>;
	if (std::ranges::none_of(st.streams, [](const auto& x) {
		return !x.input && pack_type_is_equality_only<node>(x.tid); })) return;
	auto& [group, reach, named] = st.points;
	group.resize(st.streams.size());
	std::iota(group.begin(), group.end(), size_t{0});
	reach.clear(), named.clear();
	auto each_rule = [&](auto&& visit) {
		if (rules.empty()) for (auto& [f, _] : atoms) visit(0, f);
		else for (size_t i = 0; i < rules.size(); ++i) visit(i, rules[i]);
	};
	auto streams_of = [&](tref f, auto&& visit) {
		for (tref x : tau::get(f).select_top(is_child<node, tau::io_var>))
			if (auto it = st.index.find(get_var_name<node>(x)); it != st.index.end())
				visit(it->second, x);
	};
	std::vector<size_t> first(rules.empty() ? 1 : rules.size(), SIZE_MAX);
	each_rule([&](size_t i, tref f) {
		streams_of(f, [&](size_t s, tref) {
			if (st.streams[s].input) return;
			if (first[i] == SIZE_MAX) first[i] = s;
			const size_t a = group[first[i]], b = group[s];
			if (a != b) std::ranges::replace(group, std::max(a, b), std::min(a, b));
		});
	});
	each_rule([&](size_t i, tref f) {
		if (first[i] == SIZE_MAX) return;
		const size_t g = group[first[i]];
		for (tref c : tau::get(f).select_all(is_aba_comparison<node>)) {
			const size_t tid = find_ba_type<node>(c);
			if (!pack_type_is_equality_only<node>(tid)) continue;
			streams_of(c, [&](size_t s, tref x) {
				size_t& k = reach[{ g, s }];
				k = std::max(k, (size_t)get_io_var_shift<node>(x));
			});
			for (size_t side = 0; side < 2; ++side)
				if (tref x = point_as_constant<node>(tid, tau::get(c)[0].child(side)))
					named.emplace_back(g, tau::geth(x));
		}
	});
	std::ranges::stable_sort(named, [](const auto& a, const auto& b) {
		return atomless_value_order<node>(
			tau::get(a.second->get())[0].get_ba_constant(),
			tau::get(b.second->get())[0].get_ba_constant()) < 0; });
}

// The same window, in atom order, for the game and the strategy read off it.
template <NodeType node>
void describe_streams(data_game_strategy<node>& st,
	const game_atoms& atoms, auto&& slot)
{
	using tau = tree<node>;
	for (auto& [atom, _] : atoms)
		for (tref x : tau::get(atom).select_top(is_child<node, tau::io_var>)) {
			const size_t k = (size_t)get_io_var_shift<node>(x);
			const auto [s, fresh] = index_stream<node>(st, x, k);
			if (fresh) st.streams[s].own = is_remembered_bit_name(st.streams[s].name)
				|| is_written_value_name(st.streams[s].name);
			slot(s, k);
		}
}

// A read k steps back can see each of the last k values in turn.
// The other slots of the rectangular strategy window need no equality.
template <NodeType node>
std::optional<data_game_start<node>> data_game_start<node>::of(
	const game_atoms& atoms)
{
	using tau = tree<node>;
	const auto* read = data_game_start_scope<node>::given();
	if (!read) return std::nullopt;
	formula_strategy<node> shape;
	std::vector<size_t> reach;
	describe_streams<node>(shape, atoms, [&](size_t s, size_t k) {
		if (s == reach.size()) reach.push_back(k);
		else reach[s] = std::max(reach[s], k);
	});
	if (!shape.depth) return std::nullopt;
	const auto prior = (*read)(shape);
	if (!prior) return std::nullopt;
	data_game_start<node> start;
	trefs matches;
	for (size_t s = 0; s < reach.size(); ++s) {
		const auto& x = shape.streams[s];
		const tref name = build_var_name<node>(x.name);
		for (size_t k = 1; k <= reach[s]; ++k) {
			const tref slot = stream_steps_back<node>(name, x.tid, x.input, k);
			const tref value = (*prior)[s][k - 1];
			start.values.emplace(tau::trim(slot), tau::trim(value));
			matches.push_back(tau::build_bf_eq(slot, value));
		}
	}
	start.matches = tau::build_wff_and(matches);
	return start;
}

// The streams, depth and vertices of a strategy of `arena` over `atoms`.
template <NodeType node>
void describe_strategy(data_game_strategy<node>& st,
	const data_arena<node>& arena,
	const game_atoms& atoms)
{
	using tau = tree<node>;
	using chooser = typename data_arena<node>::chooser;
	describe_streams<node>(st, atoms, [](size_t, size_t) {});
	read_compared_points<node>(st, arena.rules, atoms);
	// the equalities of two streams the atoms state, either way round
	st.named.assign(st.streams.size(), {});
	for (auto& [atom, _] : atoms)
		for (tref c : tau::get(atom).select_all(is_aba_comparison<node>)) {
			bool equal = false, flip = false;
			auto sides = code_equality<node>(c, equal, flip);
			if (!sides || !equal || !(*sides)[0].var || !(*sides)[1].var)
				continue;
			tref a = (*sides)[0].var, b = (*sides)[1].var;
			auto ia = st.index.find(get_var_name<node>(a));
			auto ib = st.index.find(get_var_name<node>(b));
			if (ia == st.index.end() || ib == st.index.end()
				|| ia->second == ib->second) continue;
			const int_t ka = get_io_var_shift<node>(a);
			const int_t kb = get_io_var_shift<node>(b);
			auto add = [&](size_t s, size_t s2, int_t back) {
				for (const auto& n : st.named[s])
					if (n.s == s2 && n.back == back && n.flip == flip)
						return;
				st.named[s].push_back({ s2, back, flip });
			};
			add(ia->second, ib->second, kb - ka);
			add(ib->second, ia->second, ka - kb);
		}
	st.layers.clear();
	for (const auto& x : arena.v) {
		typename data_game_strategy<node>::vertex y;
		y.picks = x.picks == chooser::inputs ? 0
			: x.picks == chooser::outputs ? 1 : -1;
		for (const auto& e : x.edges) y.dst.push_back(e.dst);
		st.v.push_back(std::move(y));
	}
	st.init = arena.init;
}

// The strategy that meets @p rule, which reads no other step, at every step.
template <NodeType node>
std::shared_ptr<data_game_strategy<node>> strategy_of_step(tref rule) {
	using tau = tree<node>;
	auto st = std::make_shared<formula_strategy<node>>();
	data_arena<node> arena;
	arena.rules = get_cnf_wff_clauses<node>(rule);
	describe_strategy<node>(*st, arena,
		game_atoms{ { rule, "" } });
	const htref any = tau::geth(tau::_T());
	st->v.resize(2);
	st->v[0] = { 0, { 1 } }, st->v[1] = { 1, { 0 } };
	st->labels = { { any }, {} };
	st->moves = { {}, { tau::geth(rule) } };
	st->won_init = any;
	return st;
}

// Defined in ltl_aba_builders.tmpl.h.
template <NodeType node>
tref build_balanced(std::vector<tref> fms, bool conj);

// State q takes the inputs at q and chooses outputs at states + q. Any
// valuation no edge covers goes to the losing sink. The system must be
// able to stay on the machine forever, starting at its initial state.
template <NodeType node>
result<void> game_of_machine(const ltl_aba_solution<node>& sol, data_arena<node>& g) {
	using tau = tree<node>;
	using chooser = typename data_arena<node>::chooser;
	result<void> r;
	const auto& edges = sol.aut.edges;
	const size_t states = edges.size();
	const size_t lost = 2 * states;
	g.v.resize(lost + 1);
	g.init = sol.aut.initial_state;
	for (size_t q = 0; q < states; ++q) {
		const size_t at = states + q;
		g.v[q] = { 0, 1, chooser::inputs, { { tau::_T(), at, false } } };
		auto& outputs = g.v[at];
		outputs.priority = outputs.mover = 1;
		outputs.picks = chooser::outputs;
		outputs.edges.reserve(edges[q].size() + 1);
		std::vector<tref> guards;
		guards.reserve(edges[q].size());
		for (const auto& e : edges[q]) {
			TAU_TRY(tref move, guard_to_aba<node>(e.guard_label,
				sol.aut.aps, sol.atoms));
			move = shift_io_vars<node>(move, 0);
			guards.push_back(move);
			outputs.edges.push_back({ move, e.dst, true });
		}
		const tref covered = build_balanced<node>(std::move(guards), false);
		outputs.edges.push_back({ tau::build_wff_neg(covered), lost, true });
	}
	g.v[lost].edges.push_back({ tau::_T(), lost, false });
	return r;
}

// Gives the strategy `st` of `arena`, whose vertices, labels and moves are
// those of the arena, the vertices of the steps in layers, with their moves
// in `won` as `kept` keeps them.
template <typename Strategy, typename Arena, typename Won, typename Keep>
static void describe_layers(Strategy& st, const Arena& arena, const Won& won,
	const Keep& kept)
{
	for (size_t l = 0; l < arena.layers.size(); ++l) {
		const auto& played = won.layers[l];
		auto& layer = st.layers.emplace_back();
		layer.steps = static_cast<size_t>(arena.layers[l].steps);
		layer.from = played.from, layer.period = played.period;
		for (const auto& moves : played.moves) {
			auto& plays = layer.plays.emplace_back();
			size_t next = 0;
			for (const auto& [x, y] : arena.layers[l].plays) {
				const size_t id = st.v.size();
				plays.emplace(x, id);
				for (size_t of : { y, y + 1 }) {
					st.v.push_back(st.v[of]);
					st.labels.push_back(st.labels[of]);
					st.moves.emplace_back();
				}
				st.v[id].dst = { id + 1 };
				for (size_t j = 0; j < st.v[id + 1].dst.size(); ++j)
					st.moves.back().push_back(kept(moves[next++]));
			}
		}
	}
}

// The streams and uninterpreted constants `atoms` read.
template <NodeType node>
trefs atom_streams_and_constants(
	const game_atoms& atoms)
{
	using tau = tree<node>;
	trefs vs;
	for (auto& [atom, _] : atoms) {
		auto read = tau::get(atom).select_top([](tref n) {
			return is_child<node, tau::io_var>(n)
				|| is_child<node, tau::uconst_name>(n); });
		vs.insert(vs.end(), read.begin(), read.end());
	}
	return vs;
}

// Only one group can give a strategy or answer quick questions. Several
// groups can still decide a verdict if every comparison separates.
struct region_types {
	bool one_group = true;
	std::optional<size_t> closed;
};

template <NodeType node>
static region_types game_types(const game_atoms& atoms) {
	region_types types;
	std::optional<closed_group> first;
	for (tref v : atom_streams_and_constants<node>(atoms)) {
		const size_t t = find_ba_type<node>(v);
		const auto group = closed_group_of<node>(t);
		if (!group) return { false, std::nullopt };
		if (!first) first = group;
		else if (first != group) types.one_group = false;
		if (!types.closed && pack_type_decides_closed<node>(t)) types.closed = t;
	}
	return types;
}

// The type whose solver decides every closed formula over the atoms: also one
// over several of its types, as bv over several widths. An uninterpreted
// constant the atoms read counts as a stream of its type.
template <NodeType node>
static std::optional<size_t> closed_decision_type(const game_atoms& atoms,
	const region_types* known = nullptr)
{
	const auto types = known ? *known : game_types<node>(atoms);
	if (types.closed && !types.one_group)
		for (auto& [atom, _] : atoms)
			if (!separate_groups<node>(to_nnf<node>(atom))) return std::nullopt;
	return types.closed;
}

// Whether some value of the uninterpreted constants satisfies `cond`, a
// formula over them alone: the truth of its existential closure
// (decide_closed_formula); nullopt when undecided.
template <NodeType node>
static std::optional<bool> some_constants_satisfy(tref cond, report& rep) {
	using tau = tree<node>;
	const auto& t = tau::get(cond);
	if (t.equals_T()) return true;
	if (t.equals_F()) return false;
	return decide_closed_formula<node>(close_over_constants<node>(cond, true),
		rep);
}

// Whether the work of the formula regions of a game over `w` shows in the
// formulas (formula_regions::charge). An elimination over a dense order, an
// atomless algebra or a two-element type only rewrites formulas. Not so over a
// type with arithmetic, whose questions go to a bitvector solver, over tau,
// where an emptiness check is a realizability decision, and over a type whose
// oracle answers from outside: there a small formula can take for ever, so the
// formula regions get no turn before the codes had all of theirs.
template <NodeType node>
static bool formula_work_shows(const code_window& w) {
	return std::ranges::all_of(w.streams, [](const auto& s) {
		return s.two || (!pack_type_has_arith_ops<node>(s.tid)
			&& !is_tau_type<node>(s.tid)
			&& !pack_type_output_always_satisfiable<node>(s.tid)); });
}

// A rejected construction is a warning once another gives an arena.
template <NodeType node>
static bool ltlsynt_arena(data_arena<node>& arena, const std::string& skeleton,
	const game_atoms& atoms, const std::vector<std::string>& input_props,
	const std::vector<std::string>& output_props, result<data_game_verdict>& r)
{
	bool built = false;
	struct rejected { std::string why, algo; report rep; };
	std::vector<rejected> failed;
	for (const auto& algo : ltlsynt_game_algorithms()) {
		auto game = call_ltlsynt_game(skeleton, input_props,
			output_props, algo);
		if (!game.has_value()) {
			LOG_DEBUG << "Data game: ltlsynt --algo=" << algo
				<< " gives no game";
			// without ltlsynt no construction gives a game
			const bool missing = report_has_code(game.report(),
				code::not_found);
			failed.push_back({ "ltlsynt gave no game with this "
				"construction", algo, std::move(game).report() });
			if (missing) break;
			continue;
		}
		// A construction that ltlsynt gave up on (ltlsynt_give_up_line)
		// gives the game of the next one (synthesize_game), with a warning
		// that names both: it is kept, as the report of a failed one is.
		auto read = r.merge_take(std::move(game));
		auto made = build_data_arena<node>(arena, *read, atoms);
		if ((built = made.has_value())) break;
		// the next construction may give a game that is read
		arena = {};
		failed.push_back({ "the game of this ltlsynt construction is no "
			"arena", algo, std::move(made).report() });
	}
	for (auto& [why, algo, rep] : failed)
		append_rejected_candidate(r, why, "--algo=" + algo,
			std::move(rep), built);
	return built;
}

// All attempts at one arena share the verdict. A win can still need
// moves, except when the answer is a condition on constants. The moves
// then belong to the game with the chosen constants put in.
template <NodeType node>
struct data_game_search {
	using tau = tree<node>;
	const data_arena<node>& arena;
	const game_atoms& atoms;
	bool formulas, codes_only;
	std::shared_ptr<data_game_strategy<node>>* strategy;
	htref* constants_condition;
	result<data_game_verdict>& r;
	report& drops;
	bool keep_moves = false;
	bool copies_may_conflict = false;
	const decltype(limits_deadline()) deadline = limits_deadline();
	const bool atoms_read_constants = std::ranges::any_of(atoms,
		[](const auto& a) { return reads_constant<node>(a.first); });
	const region_types types = game_types<node>(atoms);
	std::optional<bool> wins{};
	bool have_strategy = false, constants_won = false, only_solve = true;
	std::string missing{};
	// the regions that keep their quantifiers, with what they have decided
	std::optional<formula_regions<node>> closed_regions{};

	bool needs_moves() const {
		return strategy && wins == true && !have_strategy && !constants_won;
	}
	bool moves_on(size_t type) const {
		return !atoms_read_constants && types.one_group && closed_regions_give_moves<node>(type);
	}
	void note_missing(const std::string& why) {
		if (missing.find(why) == std::string::npos)
			missing += (missing.empty() ? "" : "; ") + why;
	}
	// The benchmarks count retries and the work of the preceding attempts.
	void count_solve(bool by_codes, size_t amount) {
		if (!wins || !only_solve) r.report().count(by_codes
			? wins ? "data_game_codes_decided" : "data_game_codes_gave_up"
			: wins ? "data_game_formulas_decided"
				: "data_game_formulas_gave_up", amount);
		only_solve = false;
	}

	// Eliminate the choices before step 0, keeping the constants free.
	tref condition(tref f, [[maybe_unused]] const char* message) {
		if (!f) return nullptr;
		if (!tau::get(f).equals_T() && !tau::get(f).equals_F()) {
			auto n = normalize_non_temp<node>(f);
			if (n.has_value() && n.value()) f = n.value();
			drops.append(std::move(n).report());
		}
		LOG_DEBUG << message << LOG_FM(f);
		if (constants_condition) *constants_condition = tau::geth(f);
		return f;
	}

	// Only the initial region survives the verdict pass. Drop the
	// other positions before recording any moves.
	template <typename Regions>
	std::optional<typename Regions::region> initial(Regions& regions,
		bool early, size_t collections = 0) const
	{
		data_game_solver solver(regions, false, deadline, early);
		solver.most_collections = collections;
		auto w = solver.solve_all();
		if (!w) return std::nullopt;
		return w->sys[arena.init];
	}

	// Recording can fill a table that held the verdict. A question that
	// exhausts its budget here fails only the strategy.
	auto build(auto& regions, auto&& other) {
		time_budget_handled budget;
		data_game_solver solver(regions, true, deadline, !atoms_read_constants);
		auto b = solver.solve_all();
		std::string why;
		if (budget.ran_out()) why = time_budget_exhausted();
		else if (!b || !regions.reached(b->sys[arena.init]).value_or(false))
			why = other();
		if (!why.empty()) {
			b.reset();
			LOG_DEBUG << "Data game won, but its strategy could not be "
				"built: " << why;
			note_missing(why);
		}
		return b;
	}

	// A move over sets of programs must use the values as written.
	void code_moves(code_regions<node>& codes, bool view) {
		const auto& win = codes.w;
		if (std::ranges::any_of(win.sets, [&](const auto& g) {
			return is_tau_type<node>(win.streams[g.slots[0].first].tid); })) return;
		if (data_game_test_exhaust_moves && codes.route)
			codes.failed = codes.ran_out = true;
		auto b = build(codes, [&] { return codes.declined
			? "a move reads past the code window"
			: "the node table of the codes is full"; });
		if (!b) return;
		// A run can grow the table past the bound of the route.
		codes.bdd.max_nodes = data_bdd::max_ids;
		codes.bdd.grow_freely();
		auto st = std::make_shared<code_strategy<node>>(win, std::move(codes.bdd));
		st->equalities = std::move(codes.equalities);
		describe_strategy<node>(*st, arena, atoms);
		st->moves = std::move(b->moves);
		auto next = codes.labels.begin();
		for (const auto& v : arena.v) {
			const auto end = next + static_cast<std::ptrdiff_t>(v.edges.size());
			st->labels.emplace_back(next, end);
			next = end;
		}
		describe_layers(*st, arena, *b, [](data_bdd::id m) { return m; });
		st->won_init = b->sys[arena.init];
		st->unbounded_view = codes_only;
		if (arena.layers.empty()) st->merge_places();
		else if (!st->equalities.tests.empty())
			for (auto* fs : { &st->labels, &st->moves })
				for (auto& row : *fs) for (auto& f : row)
					f = st->equalities.separate(st->bdd, win, f);
		if (view && arena.start) st->deferred_view = true;
		else if (view) st->build_mealy(st->view_max_states(), st->view_max_edges());
		*strategy = std::move(st);
		have_strategy = true;
		r.report().count("ltl_moves_codes", size_t{1});
	}

	void play_codes(code_regions<node>& codes, size_t collections, bool view, bool bits) {
		if (!codes.init()) return;
		const bool rigid = codes.w.constants;
		const auto start = initial(codes, !rigid, collections);
		if (!start) return;
		if (!rigid) {
			wins = codes.reached(*start);
			if (copies_may_conflict && wins == false) wins.reset();
			if (strategy && wins == true && (bits || !view)) code_moves(codes, view);
			return;
		}
		auto won = codes.before_start(*start);
		if (!won) return;
		constants_won = true;
		tref cond = condition(codes.condition_formula(*won),
			"Data game over class codes with conditions on the constants: won exactly for ");
		if (!cond) return;
		wins = some_constants_satisfy<node>(cond, drops);
		if (!wins) drops.error(code::solver_error,
			"Cannot decide whether some value of the uninterpreted constants "
			"satisfies the condition the data game is won for",
			{{ label::value, truncate_for_message(tau::get(cond).to_str()) }});
	}

	// Whether a bound on the codes can have kept the game open.
	// A view needs bits. Otherwise try an equality as one test first.
	bool on_codes(const code_window& win, const data_game_bdd_size& size,
		bool route, bool for_moves = false)
	{
		const bool view = strategy && arena.layers.empty() && win.sets.empty()
			&& !win.remembers_bits && (codes_only || data_game_mealy_states);
		for (bool bits = view; ; bits = !bits) {
			code_regions<node> codes(arena, win, size.nodes, size.memo, route,
				size.memo_bound);
			codes.formulas_next = route && formulas;
			codes.defer_equalities = !bits;
			play_codes(codes, size.collections, view, bits);
			const bool full = codes.out_of_room();
			if (strategy && !wins && full) note_missing("the node table of the codes is full");
			drops.append(std::move(codes.rep));
			if (bits == view && codes.two_readings && !wins && (codes.bounded_out || full))
				continue;
			// No limit of the command sets the number of ids of one table.
			if (!for_moves && !size.nodes && !wins && full)
				drops.error(code::out_of_range, "The data game over codes "
					"needs more BDD nodes than one table can name");
			return codes.bounded_out || (size.nodes && full);
		}
	}

	void on_formulas(formula_regions<node>& regions, bool moves_only) {
		const auto mode = regions.closed_type;
		const bool rigid = mode && atoms_read_constants;
		const bool closed_moves = mode && moves_on(*mode);
		const bool loss_only = mode && !rigid && strategy;
		if (!moves_only) {
			const auto start = initial(regions, !atoms_read_constants);
			if (start && regions.charge(start->asked)) wins = regions.reached(*start);
			// quick questions settle what every value of the constants wins
			if (regions.quick_left && regions.won_for)
				regions.won_for = nullptr, wins.reset();
			// an initial region that reads no constant is won for every
			// value or for none
			if (rigid && start && (regions.won_for || wins))
				condition(regions.won_for ? regions.won_for : *wins ? tau::_T() : tau::_F(),
					"Data game on regions that keep their quantifiers and hold the "
					"constants rigid: won exactly for ");
			if (loss_only && !closed_moves && wins == true) wins.reset();
			count_solve(false, regions.work);
		}
		// Only a rigid win can stand without moves here. A retry for
		// moves already requires a type that can give them.
		if (!strategy || wins != true || (mode && !closed_moves)) return;
		regions.unbounded();
		regions.keep_moves = keep_moves;
		auto b = build(regions, [&] { return mode
			? "the moves could not be read on the regions that "
				"keep their quantifiers"
			: "the moves could not be read on the formula regions"; });
		// a win on closed regions with no moves to play is no win for a
		// caller that needs them; a verdict given before stands
		if (!b) {
			if (loss_only && !moves_only) wins.reset();
			return;
		}
		std::shared_ptr<formula_strategy<node>> st;
		if (mode) st = std::make_shared<closed_formula_strategy<node>>(*mode);
		else st = std::make_shared<formula_strategy<node>>();
		describe_strategy<node>(*st, arena, atoms);
		for (size_t i = 0; i < arena.v.size(); ++i) {
			st->labels.emplace_back();
			for (const auto& e : arena.v[i].edges)
				st->labels.back().push_back(tau::geth(e.label));
			st->moves.emplace_back();
			for (const auto& m : b->moves[i])
				st->moves.back().push_back(tau::geth(m.shown));
		}
		describe_layers(*st, arena, *b,
			[](const auto& m) { return tau::geth(m.shown); });
		const tref first = b->sys[arena.init].shown;
		// won_game_condition closes this region over any remaining
		// history. An executable keeps the whole region for start_from.
		st->won_init = tau::geth(arena.start && atoms_read_constants
			? arena.start->at(first) : first);
		*strategy = std::move(st);
		have_strategy = true;
		r.report().count("ltl_moves_formulas", size_t{1});
	}

	// Alternate increasing tables with increasing budgets on the same
	// formula regions. A quick closed question gets just one turn.
	// As in on_codes, return whether the codes hit a bound.
	bool first_table(const code_window& win, const data_game_bdd_size& size) {
		std::optional<bool> bounded;
		// a win of a small table that has no room for its moves
		std::optional<bool> known;
		const bool shows = formula_work_shows<node>(win);
		const auto closed = !shows && formulas && types.one_group
			? types.closed : std::nullopt;
		if (!codes_only && (formulas || !strategy) && !data_game_test_max_nodes
			&& !data_game_most_work && (shows ? !atoms_read_constants
				: closed && pack_type_decides_closed_quickly<node>(
					*closed)))
		{
			formula_regions<node> regions(arena, closed);
			auto turn = data_game_turns;
			// questions to a solver can take a second in all, and the
			// second table fills in less
			if (closed) turn.nodes *= turn.growth;
			for (bool more = true; more && turn.nodes < size.nodes; ) {
				bounded = on_codes(win, { turn.nodes, size.memo,
					data_game_turn_collections }, true);
				count_solve(true, turn.nodes);
				if (needs_moves())
					std::swap(known, wins), bounded = true;
				// Codes that decline the game do so in any table. A circuit past
				// its share of a small one, as a sum of floats, can fit a large one.
				if (wins || !*bounded || !formulas) break;
				bounded.reset();
				time_budget_handled budget;
				if (closed) regions.quick_left = data_game_quick_questions;
				regions.resume(turn.work);
				on_formulas(regions, false);
				if (budget.ran_out()) wins.reset();
				if (wins) {
					drops.append(std::move(regions.rep));
					break;
				}
				// Regions that failed for another reason than their work
				// would fail again: what they say comes from the formula
				// regions after the codes, which meet the same. Quick
				// questions get one turn, as another would ask the same.
				more = regions.over && !closed;
				turn.nodes *= turn.growth, turn.work *= turn.growth;
			}
		}
		if (!wins && !bounded.has_value()) {
			bounded = on_codes(win, size, !codes_only);
			count_solve(true, size.nodes);
		}
		if (!wins) wins = known;
		return bounded.value_or(false);
	}

	// Normalization first, then whole closed questions. A question of the
	// caller can settle the verdict before the expensive second pass.
	// A turn does not end by an exception out of the normalizer: the memos of
	// the session would have to be emptied then, for the work of an interrupted
	// elimination may sit in any of them. A quick game keeps to its bound here
	// too, and regions that keep their quantifiers count no work.
	void formula_passes(const data_game_question* question) {
		const auto closed = closed_decision_type<node>(atoms, &types);
		for (bool bind : { false, true }) {
			if (bind && (!closed || data_game_most_work)) break;
			const auto mode = bind ? closed : std::nullopt;
			const bool moves_only = needs_moves();
			if (!formulas || (wins && !moves_only) || !time_budget_exhausted().empty())
				break;
			if (mode && !wins && question) {
				const auto won = (*question)();
				if (won && (!*won || !strategy)) {
					LOG_DEBUG << "Data game decided by the question of its "
						"caller: " << (*won ? "won" : "lost");
					wins = won;
					break;
				}
			}
			if (moves_only && mode && !moves_on(*mode)) break;
			std::optional<formula_regions<node>> eliminated;
			auto& regions = (mode ? closed_regions : eliminated)
				.emplace(arena, mode);
			if (data_game_most_work) regions.resume(data_game_most_work);
			on_formulas(regions, moves_only);
			tell(regions);
		}
	}

	void tell(formula_regions<node>& regions) {
		drops.append(std::move(regions.rep));
		regions.rep.clear();
	}

	// The last way: the regions that keep their quantifiers go on where a question
	// stayed open, now with the decision loop.
	void to_the_end() {
		if (!closed_regions || !closed_regions->open || (wins && !needs_moves())
			|| !time_budget_exhausted().empty()) return;
		closed_regions->unbounded();
		closed_regions->to_the_end = true;
		on_formulas(*closed_regions, needs_moves());
		tell(*closed_regions);
	}

	void rebuild(const code_window& win, bool for_moves) {
		if (for_moves) {
			LOG_DEBUG << "Data game won with no strategy: its codes are "
				"built again without the bounds of the first table for its "
				"moves";
		} else {
			LOG_DEBUG << "Data game open: its codes are built again without "
				"the bounds of the first table";
			missing.clear();
		}
		const data_game_bdd_size size = data_game_bdd_caps(false);
		(void) on_codes(win, size, false, for_moves);
		if (for_moves) wins = true;
		else count_solve(true, size.nodes);
	}
};

// Keep a quantified relation one proposition until its step is played.
// In the game the same proposition, wherever an edge reads it, is the
// conjunction (or disjunction) of its rows. In particular no diagram
// first has to represent a lookup with every data bit before the address.
template <NodeType node>
struct step_relations {
	using tau = tree<node>;
	using corners = independent_parts_detail::corner_parts<node>;
	subtree_map<node, tref> changes;
	std::vector<corners> relations;
	game_atoms separated;

	// A label can stand on many edges. Reuse its new spelling there
	// and when it occurs inside another label.
	tref label(tref f) {
		if (auto it = changes.find(f); it != changes.end()) return it->second;
		const use_hooks_guard<node> keep(false);
		const tref out = rewriter::replace<node>(f, changes);
		changes.emplace(f, out);
		return out;
	}

	const game_atoms& read(const game_atoms& atoms) {
		for (const auto& [atom, _] : atoms) {
			if (is_aba_comparison<node>(atom)) continue;
			for (tref q : tau::get(atom).select_top(is_child_quantifier<node>)) {
				if (changes.contains(q)) continue;
				corners parts;
				const tref f = independent_step_rows<node>(q, parts, true);
				if (!f) continue;
				changes.emplace(q, f);
				relations.push_back(std::move(parts));
			}
		}
		if (changes.empty()) return atoms;
		for (const auto& [a, name] : atoms)
			separated.emplace_back(label(a), name);
		return separated;
	}

	// In each connected set of relations, read bits common to different
	// rows (address, enable, payload) first. Then keep the private bits
	// of each row together across steps. Independent relations must not
	// have to remember one another's inputs.
	void order(code_window& w, const game_atoms& atoms) const {
		// Copies in a separate group can have several bits. Only the
		// streams of the relation itself need to fit in one row.
		if (!std::ranges::all_of(w.streams, [&](const auto& s) {
			return s.width == 1 || s.tid == w.copy_type; })) return;
		const size_t n = w.streams.size();
		std::vector<code_window::stream_rank> rank(n);
		if (!relations.empty()) order_by_rows(w, rank);
		order_by_links(w, atoms, rank);
		if (!std::ranges::is_sorted(rank)) w.layout(true, rank);
	}

private:
	void order_by_rows(const code_window& w, std::vector<code_window::stream_rank>& rank) const {
		const size_t n = w.streams.size();
		index_groups component(n), groups(n);
		std::vector<bool> common(n);
		for (const auto& relation : relations) {
			size_t head = SIZE_MAX;
			for (tref part : relation.rows) {
				size_t first = SIZE_MAX;
				for (tref v : get_free_vars<node>(part)) {
					if (!tau::get(v).child_is(tau::io_var)) continue;
					const size_t s = w.stream_of<node>(v);
					if (head == SIZE_MAX) head = s;
					else component.join(s, head);
					if (relation.uses.at(v) > 1) common[s] = true;
					else if (first == SIZE_MAX) first = s;
					else groups.join(s, first);
				}
			}
		}
		const auto set = component.numbers(), row = groups.numbers();
		for (size_t s = 0; s < n; ++s)
			rank[s] = { set[s], common[s] ? 0 : row[s] + 1 };
	}

	// A normal form says a relation entry by entry, `o1.b0000 = o2.b0000 && ...`. Bits that
	// one comparison reads are linked, and a diagram remembers each bit until the last one
	// linked to it: with all of o1 before o2 that is 2^16 cases for 16 entries. The bits that
	// the most comparisons read, such as an address, stand first here, as many of them
	// as leave the fewest to remember at once, and the others follow their links. All
	// streams keep their places unless that is at most half of what these remember.
	void order_by_links(const code_window& w, const game_atoms& atoms,
		std::vector<code_window::stream_rank>& rank) const
	{
		const size_t n = w.streams.size();
		std::vector<std::set<size_t>> links(n);
		std::vector<size_t> reads(n);
		size_t longest = 0;
		// A game can contain both spellings. A row is one test,
		// including the guard that selects it. A comparison beside
		// it can link two tables otherwise ordered separately.
		auto link = [&](tref test) {
			std::set<size_t> bits;
			for (tref v : tau::get(test).select_top(is_child<node, tau::io_var>))
				bits.insert(w.stream_of<node>(v));
			for (size_t s : bits) ++reads[s], links[s].insert(bits.begin(), bits.end());
			longest = std::max(longest, bits.size());
		};
		for (const auto& [atom, _] : atoms) {
			for (tref test : tau::get(atom).select_top(is_data_letter<node>)) {
				if (is_child_quantifier<node>(test)) {
					const auto it = changes.find(test);
					if (it != changes.end() && !tau::subtree_equals(it->second, test)) continue;
				}
				// A union equal to zero (dually an intersection
				// equal to one) tests its members independently.
				const auto& t = tau::get(test);
				if ((t.child_is(tau::bf_eq) || t.child_is(tau::bf_neq))
					&& t[0].children_size() == 2) {
					const auto& op = t[0];
					const bool one = op[1].child_is(tau::bf_t);
					if ((one || op[1].child_is(tau::bf_f))
						&& op[0].child_is(one ? tau::bf_and : tau::bf_or)) {
						const use_hooks_guard<node> keep(false);
						for (tref m : independent_parts_detail::members_of<node>(op.first(), one))
							link(m);
						continue;
					}
				}
				link(test);
			}
		}
		// With no other links the order by rows already has them all.
		if (longest < 2) return;
		for (const auto& r : relations)
			for (tref row : r.rows) link(row);
		for (size_t s = 0; s < n; ++s) links[s].erase(s);
		// the most bits at one place of `order` that are linked to a later one
		auto remembered = [&](const std::vector<size_t>& order) {
			std::vector<size_t> at(n), opened(n), closed(n);
			for (size_t i = 0; i < n; ++i) at[order[i]] = i;
			for (size_t s = 0; s < n; ++s) {
				size_t last = at[s];
				for (size_t x : links[s]) last = std::max(last, at[x]);
				++opened[at[s]], ++closed[last];
			}
			size_t most = 0, open = 0;
			for (size_t i = 0; i < n; ++i)
				most = std::max(most, open = open + opened[i] - closed[i]);
			return most;
		};
		std::vector<size_t> as_they_are(n);
		std::iota(as_they_are.begin(), as_they_are.end(), size_t{ 0 });
		if (!relations.empty())
			std::ranges::stable_sort(as_they_are, {}, [&](size_t s) { return rank[s]; });
		size_t fewest = remembered(as_they_are) / 2 + 1;
		// every order remembers all bits of the longest comparison but one
		if (longest > fewest) return;
		for (size_t most : std::set<size_t, std::greater<>>(reads.begin(), reads.end())) {
			std::vector<size_t> later(n);
			for (size_t s = 0; s < n; ++s) later[s] = reads[s] <= most;
			const auto order = linked_side_by_side(links, later);
			const size_t count = remembered(order);
			if (count >= fewest) continue;
			fewest = count;
			for (size_t i = 0; i < n; ++i) rank[order[i]] = { i, 0 };
		}
	}
};

template <NodeType node>
static bool is_carried_constant(tref b) {
	if (!is_set_constant<node>(b)) return false;
	const auto& c = tree<node>::get(b)[0];
	return is_spec_type<node>(c.get_ba_type()) && c.get_ba_constant_id()
		&& with_spec<bool>(c, [](const auto& x) { return x.run_update; });
}

// The constants of @p atoms that an update carries (tau_ba::run_update), each once.
template <NodeType node>
trefs carried_constants(const game_atoms& atoms) {
	using tau = tree<node>;
	subtree_set<node> found;
	for (const auto& [atom, _] : atoms)
		for (tref b : tau::get(atom).select_top(is_carried_constant<node>))
			found.insert(tau::trim_right_sibling(b));
	return { found.begin(), found.end() };
}

// unplayed_steps.h includes the game through satisfiability.h.
template <NodeType node> struct unplayed_steps;
template <NodeType node> static bool is_clock_of_run(tref n);
// interpreter.tmpl.h
template <NodeType node>
static std::set<std::string> update_carrying_streams(tref fm, bool* compares = nullptr);
template <NodeType node> static tref with_updates_marked(tref fm, tref beside);
template <NodeType node> void quoted_update_input_reads(tref fm, trefs& reads);
// ltl_aba_compositional.tmpl.h
template <NodeType node>
static void conjuncts_under_time(tref fm, const trefs& time, trefs& out);

// Two equations can inspect the same written value only where both
// constrain the same sample. Prove this absence before opening any
// quotation. As in step_names_its_sets, require positive copies. A fixed
// read names one sample even when the equation is under G.
template <NodeType node>
static bool disjoint_update_copies(tref fm, const std::set<std::string>& carriers) {
	using tau = tree<node>;
	using namespace early_time_detail;
	auto carries = [&](tref v) {
		return is_child<node, tau::io_var>(v) && carriers.contains(get_var_name<node>(v));
	};
	std::map<std::string, step_set> written;
	for (tref part : written_conjuncts<node>(fm)) {
		if (!tau::get(part).find_top(carries)) continue;
		trefs clauses;
		const tref op = op_of<node>(part);
		if (op && tau::get(op).is(tau::wff_always))
			conjuncts_under_time<node>(tau::get(op).first(), {}, clauses);
		else clauses.push_back(part);
		for (tref clause : clauses) {
			if (!tau::get(clause).find_top(carries)) continue;
			trefs any;
			quantifiers_over_time_detail::chain_operands<node>(clause, tau::wff_or, any);
			tref target = nullptr;
			for (tref x : any) {
				const auto& t = tau::get(x);
				if (!t.find_top(carries)) {
					if (t.find_top(is<node, tau::variable>) || has_temporal<node>(x)
						|| t.find_top(is_clock_of_run<node>)) return false;
					for (tref c : t.select_top(is<node, tau::constraint>)) {
						const int_t k = constraint_numeral<node>(c);
						if (k < 0 || k == last_time_point) return false;
					}
					continue;
				}
				bool equal, flip;
				const auto sides = code_equality<node>(x, equal, flip, true);
				if (target || !sides || !equal || flip) return false;
				for (const auto& side : *sides) if (side.var) {
					if (target || is_input_stream<node>(side.var)) return false;
					target = side.var;
				}
			}
			if (!target || is_weak_read<node>(target)) return false;
			step_set when;
			if (is_io_initial<node>(target)) {
				const int_t k = get_io_time_point<node>(target);
				if (k < 0 || k == last_time_point) return false;
				when.add(static_cast<size_t>(k), static_cast<size_t>(k));
			} else {
				if (steps_ahead<node>(target)) return false;
				// The copy can matter only where every other disjunct
				// can be false. Unknown guards keep all possible dates.
				when = truth_steps<node>(clause).second;
			}
			auto& previous = written[get_var_name<node>(target)];
			if (!intersect(previous, when).iv.empty()) return false;
			previous = unite(previous, when);
		}
	}
	return !written.empty();
}

// The first local step of a value written at s is step s+1 of the
// run. Use the same origin for every literal of the question. Once
// the last run-clock boundary has passed the answer stays put. For
// an expression in the run clock alone, repeats of a step do not
// matter (no next, local clock or stream positions), so ask just
// once between successive changes of the clock predicates.
template <NodeType node>
static result<tref> written_at_starts(tref at, const trefs& texts, const auto& ask) {
	using tau = tree<node>;
	result<tref> r;
	std::set<int_t> changes;
	bool clock = false, repeats = true;
	for (tref f : texts) {
		if (has_io_var<node>(f)) repeats = false;
		for (tref c : tau::get(f).select_top(is<node, tau::constraint>)) {
			if (!tau::get(c).find_top(is_clock_of_run<node>)) {
				repeats = false;
				continue;
			}
			clock = true;
			if (constraint_numeral<node>(c) == last_time_point) return r.with_value(nullptr);
			for (int_t k : constraint_changes<node>(c)) changes.insert(k);
		}
	}
	if (!clock) return ask(0);
	const bool fixed = is_io_initial<node>(at);
	const int_t base = fixed ? get_io_time_point<node>(at) : steps_ahead<node>(at);
	if (base < 0 || base == last_time_point) return r.with_value(nullptr);
	const int_t first = base + 1;
	if (fixed || changes.empty() || *changes.rbegin() <= first) return ask(first);
	const std::string time = relative_time_variable<node>(at);
	trefs cases;
	for (int_t start = first; ; ) {
		poll_limits();
		TAU_TRY(tref answer, ask(start));
		if (!answer) return r.with_value(nullptr);
		const auto next = changes.upper_bound(start);
		const int_t end = next == changes.end() ? 0 : repeats ? *next : start + 1;
		if (start > first) answer = tau::build_wff_and(
			step_clock<node>(tau::ctn_gteq, time, start - first), answer);
		if (end) answer = tau::build_wff_and(
			step_clock<node>(tau::ctn_lt, time, end - first), answer);
		cases.push_back(answer);
		if (!end) break;
		start = end;
	}
	return r.with_value(zero_balanced<node>(cases, true));
}

// The set and fixpoint headers include this game before defining these.
template <NodeType node> struct api;
template <NodeType node> result<tref> fixpoint_input(tref);
template <NodeType node> struct program_set_expr;
template <NodeType node> struct program_set_compiled;
template <NodeType node> result<program_set_expr<node>> program_set_of_term(tref);
template <NodeType node> result<std::vector<program_set_part>> program_set_parts(
	const program_set_expr<node>&, size_t);
template <NodeType node> result<program_set_compiled<node>> compile_program_set_to_decide(
	const program_set_expr<node>&);
namespace program_set_detail {
	template <NodeType node> result<tref> expand_literal(tref);
	template <NodeType node> result<program_set_expr<node>> map_literals(
		const program_set_expr<node>&, const std::function<result<tref>(tref)>&);
	template <NodeType node> std::optional<program_set_expr<node>> with_fewer_literals(
		const program_set_expr<node>&);
}
namespace tau_ba_detail {
	template <typename node> struct own_question_scope;
	template <typename node> struct literal_stream_types_scope;
}
namespace fixpoint_route_detail {
	template <NodeType node> struct game;
	template <NodeType node> result<std::optional<game<node>>> game_on_runs(
		const std::vector<program_set_part>&, const trefs&, const char*&);
	template <NodeType node> result<std::optional<tref>> condition_of(const game<node>&);
}

// For which values of the samples is there a program in this set?
// In the game on runs the samples are rigid even across the different
// input paths witnessing complements. The compiled game does the same
// with selectors and predictions.
template <NodeType node>
static result<tref> written_set_region(const program_set_expr<node>& set) {
	namespace fr = fixpoint_route_detail;
	using tau = tree<node>;
	result<tref> r;
	if (set.op == program_set_expr<node>::kind::literal
		&& (tau::get(set.spec).equals_T() || tau::get(set.spec).equals_F()))
		return r.with_value(set.spec);
	const tau_ba_detail::literal_stream_types_scope<node> types(set);
	const program_set_decision_scope decision;
	const ltl_verdict_scope verdict;
	auto on_runs = [&]() -> result<tref> {
		result<tref> r;
		TAU_TRY(auto parts, program_set_parts<node>(set,
			std::max(program_set_max_disjuncts_param, size_t{ 1 })));
		if (parts.empty()) return r.with_value(nullptr);
		// As in api::prepared_parts, a private stream of a literal
		// must not become a way to break it in the game on runs.
		auto hidden = [](tref v) {
			if (!is_child<node, tau::io_var>(v)) return false;
			const auto& name = get_var_name<node>(v);
			return is_reserved_stream_name(name) || is_engine_hidden_stream_name(name);
		};
		trefs formulas;
		for (auto& part : parts)
			for (trefs* fs : { &part.realized, &part.broken })
				for (tref& f : *fs) {
					if (tau::get(f).find_top(hidden)) return r.with_value(nullptr);
					TAU_TRY(f, api<node>::prepare_decision(f));
					TAU_TRY(f, fixpoint_input<node>(f));
					if (tau::get(f).find_top(hidden)) return r.with_value(nullptr);
					formulas.push_back(f);
				}
		const ltl_semantics_scope infinite;
		const bool_carrier_scope<node> carrier(formulas);
		const char* why = nullptr;
		TAU_TRY(auto g, fr::game_on_runs<node>(parts, formulas, why));
		if (!g) return r.with_value(nullptr);
		TAU_TRY(auto won, fr::condition_of<node>(*g));
		return r.with_value(won.value_or(nullptr));
	};
	if (ltl_fixpoint_route_param && !ltl_finite_routing()) {
		auto won = on_runs();
		if (won.has_value() && won.value() && !has_io_var<node>(won.value())) return won;
		if (won.has_error()) append_rejected_candidate(r, "game on runs of a written set",
			"the condition on the samples", std::move(won).report());
	}
	TAU_TRY(auto compiled, compile_program_set_to_decide<node>(set));
	TAU_TRY(tref f, ltl_constants_condition<node>(compiled.formula));
	return r.with_value(f);
}

// A sample is a parameter of the whole set, including both sides of
// a difference. Bind it to the outer move only after solving the inner
// game. Any other constants belong to the witnessing program alone.
template <NodeType node>
struct written_sets {
	using tau = tree<node>;
	const std::function<tref(tref, int_t, tref)> at_move;
	const subtree_map<node, tref>& samples;
	const bool& complete;
	subtree_map<node, subtree_map<node, tref>> by_date{};

	result<tref> is_empty(tref term, tref at) {
		result<tref> r;
		if (tau::get(term).equals_0()) return r.with_value(tau::_T());
		if (tau::get(term).equals_1()) return r.with_value(tau::_F());
		auto& empty = by_date[step_of_read<node>(at)];
		if (auto it = empty.find(term); it != empty.end()) return r.with_value(it->second);
		const tau_ba_detail::own_question_scope<node> own;
		const tau_constant_traces_scope traces;
		// Read the Boolean operations without folding the constants
		// of the term together before they have their samples.
		auto bare = [](tref x) {
			return tau::get(x).child_is(tau::bf_parenthesis) ? tau::trim2(x) : x;
		};
		TAU_TRY(auto expr, program_set_of_term<node>(
			post_order<node>(term).apply_unique(bare)));
		const use_hooks_guard<node> fold(true);
		trefs texts;
		TAU_TRY(auto raw, program_set_detail::map_literals<node>(expr, [&](tref f) -> result<tref> {
			result<tref> r;
			TAU_TRY(tref body, program_set_detail::expand_literal<node>(f));
			texts.push_back(body);
			return r.with_value(body);
		}));
		auto decide = [&](int_t start) -> result<tref> {
			result<tref> r;
			TAU_TRY(auto set, program_set_detail::map_literals<node>(raw, [&](tref f) {
				return result<tref>{}.with_value(at_move(f, start, at));
			}));
			if (!complete) return r.with_value(nullptr);
			if (auto fewer = program_set_detail::with_fewer_literals<node>(set))
				set = std::move(*fewer);
			TAU_TRY(tref won, written_set_region<node>(set));
			if (!won || has_io_var<node>(won)) return r.with_value(nullptr);
			return r.with_value(tau::build_wff_neg(close_over_constants<node>(
				bind_parameters<node>(won, samples), true)));
		};
		TAU_TRY(tref answer, written_at_starts<node>(at, texts, decide));
		empty.emplace(term, answer);
		return r.with_value(answer);
	}

	// A comparison is a zero test or its negation. A strict order
	// combines inclusion and disequality.
	struct comparison {
		tref atom, at, left, right;
		bool equal, strict, negative;
		comparison(tref a, tref v, tref question) : atom(a), at(v) {
			const auto& op = tau::get(question)[0];
			left = op.first(), right = op.second();
			if (op.is(tau::bf_gteq) || op.is(tau::bf_ngteq)
				|| op.is(tau::bf_gt) || op.is(tau::bf_ngt)) std::swap(left, right);
			equal = op.is(tau::bf_eq) || op.is(tau::bf_neq);
			strict = op.is(tau::bf_lt) || op.is(tau::bf_nlt)
				|| op.is(tau::bf_gt) || op.is(tau::bf_ngt);
			negative = op.is(tau::bf_neq) || op.is(tau::bf_nlteq)
				|| op.is(tau::bf_ngteq) || op.is(tau::bf_nlt) || op.is(tau::bf_ngt);
		}
	};

	static tref difference(tref l, tref h, bool eq) {
		if (tau::get(h).equals_0()) return l;
		if (tau::get(l).equals_0()) return eq ? h : l;
		if (eq && tau::get(h).equals_1()) return tau::build_bf_neg(l);
		if (tau::get(l).equals_1()) return tau::build_bf_neg(h);
		// In both directions equality asks the same inner game.
		if (eq && subtree_less<node>{}(h, l)) std::swap(l, h);
		return eq ? tau::build_bf_xor(l, h) : tau::build_bf_and(l, tau::build_bf_neg(h));
	}

	// Any collection of zero tests P(u) = 0 leaves the interval
	// join P(0) <= u <= meet P(1)'. Taking the lower end on one
	// side of a fresh split and the upper on the other also meets
	// every disequation that any member of the interval meets.
	struct choice { tref low, high; };

	// With several independent sets, restrict every stream to each
	// cell cut out by the literals. On a nonempty cell the literals
	// are bits and the streams can split the cell arbitrarily. This
	// is the same atomless-set argument as set_codes. There is one
	// restriction per stream and cell, shared across *all* its tests.
	// An offer is chosen before the outputs, so its partition must
	// already be known when the inputs arrive.
	result<tref> joint(tref fm, tref at, const std::set<std::string>& carriers) {
		result<tref> r;
		auto carries = [&](tref v) {
			return is_child<node, tau::io_var>(v) && carriers.contains(get_var_name<node>(v));
		};
		trefs literals, streams;
		std::vector<comparison> atoms;
		subtree_set<node> seen;
		bool offer = false;
		for (tref a : tau::get(fm).select_top(is_read_comparison<node>)) {
			if (!tau::get(a).find_top(carries)) continue;
			if (!is_atomic_fm<node>(a)) return r.with_value(nullptr);
			for (tref v : tau::get(a).select_top(is<node, tau::variable>)) {
				if (!carries(v) || is_weak_read<node>(v)
					|| !tau::subtree_equals(step_of_read<node>(v), step_of_read<node>(at)))
					return r.with_value(nullptr);
				if (seen.insert(v).second) streams.push_back(v);
				offer |= is_input_stream<node>(v);
			}
			for (tref b : tau::get(a).select_top(is_set_constant<node>))
				if (seen.insert(b).second) literals.push_back(tau::trim_right_sibling(b));
			if (seen.insert(a).second) atoms.emplace_back(a, at, a);
		}
		auto late = [&] {
			return std::ranges::any_of(samples, [&](const auto& p) {
				const tref v = tau::trim(p.second);
				return carries(v) || (offer && !is_input_stream<node>(v));
			});
		};
		if (atoms.empty() || literals.empty() || late()) return r.with_value(nullptr);
		const size_t tid = find_ba_type<node>(at);
		const tref none = build_bf_f_type<node>(tid), all = build_bf_t_type<node>(tid);
		subtree_map<node, tref> parts;
		trefs equal(atoms.size(), tau::_T()), below = equal;
		size_t next = 0;
		auto visit = [&](auto&& self, size_t i, tref cell) -> result<bool> {
			result<bool> r;
			poll_limits();
			if (i < literals.size()) {
				const tref b = literals[i];
				for (bool inside : { false, true }) {
					const tref factor = inside ? b : tau::build_bf_neg(b);
					parts[b] = inside ? all : none;
					TAU_TRY(bool ok, self(self, i + 1,
						cell ? tau::build_bf_and(cell, factor) : factor));
					if (!ok) return r.with_value(false);
				}
				return r.with_value(true);
			}
			TAU_TRY(tref empty, is_empty(cell, at));
			// Even a cell which is *always* nonempty can change its
			// members when an output changes. Check its samples too.
			if (!empty || late() || tau::get(empty).find_top(carries)) return r.with_value(false);
			if (tau::get(empty).equals_T()) return r.with_value(true);
			const use_hooks_guard<node> fold(true);
			for (tref v : streams) {
				const bool input = is_input_stream<node>(v);
				const tref key = build_var_name<node>((input ? "i__written" : "w_written_")
					+ std::to_string(next++));
				parts[v] = tau::trim(build_io_var_at<node>(input ? node::input_variable()
					: node::output_variable(), key, step_of_read<node>(v), tid));
			}
			for (size_t j = 0; j < atoms.size(); ++j) {
				const auto& a = atoms[j];
				const tref x = rewriter::replace<node>(a.left, parts);
				const tref y = rewriter::replace<node>(a.right, parts);
				auto require = [&](tref& test, tref holds) {
					test = tau::build_wff_and(test, tau::build_wff_or(empty, holds));
				};
				if (!a.equal) require(below[j], tau::build_bf_lteq(x, y));
				if (a.equal || a.strict) require(equal[j], tau::build_bf_eq(x, y));
			}
			return r.with_value(true);
		};
		TAU_TRY(bool ok, visit(visit, 0, nullptr));
		if (!ok || !complete) return r.with_value(nullptr);
		subtree_map<node, tref> changes;
		for (size_t i = 0; i < atoms.size(); ++i) {
			const auto& a = atoms[i];
			tref holds = a.equal ? equal[i] : below[i];
			if (a.strict) holds = tau::build_wff_and(holds, tau::build_wff_neg(equal[i]));
			changes.emplace(a.atom, a.negative ? tau::build_wff_neg(holds) : holds);
		}
		const tref answer = rewriter::replace<node>(fm, changes);
		return r.with_value(tau::get(answer).find_top(carries) ? nullptr : answer);
	}

	// At a step constrained only by positive bounds the greatest
	// choice is the meet of the active upper bounds. The lower bounds
	// must be included in it. A copy contributes both bounds. Keep
	// alternatives in the user's vocabulary, including the empty
	// update on a step without a rule.
	result<tref> bounds_at_step(tref fm, tref u, tref at, bool play,
		const auto& reads, const auto& current) {
		result<tref> r;
		struct bound { tref guard, low, high; bool nonempty = false; };
		std::vector<bound> rules;
		trefs rest;
		const size_t tid = find_ba_type<node>(at);
		const tref none = build_bf_f_type<node>(tid), all = build_bf_t_type<node>(tid);
		for (tref part : written_conjuncts<node>(fm)) {
			if (!tau::get(part).find_top(reads)) { rest.push_back(part); continue; }
			const tref op = op_of<node>(part);
			if (!op || !tau::get(op).is(tau::wff_always)) return r.with_value(nullptr);
			for (tref c : written_conjuncts<node>(tau::get(op).first())) {
				if (!tau::get(c).find_top(reads)) {
					rest.push_back(tau::build_wff_always(c));
					continue;
				}
				tref test = c, guard = tau::_T();
				const tref e = op_of<node>(c);
				if (e && tau::get(e).is(tau::wff_imply)) {
					guard = tau::get(e).first();
					test = tau::get(e).second();
				} else if (e && tau::get(e).is(tau::wff_or)) {
					const auto& either = tau::get(e);
					const size_t i = tau::get(either.first()).find_top(reads) ? 0 : 1;
					test = either.child(i);
					guard = tau::build_wff_neg(either.child(1 - i));
				}
				if (tau::get(guard).find_top(reads)) return r.with_value(nullptr);
				while (tau::get(test).child_is(tau::wff_parenthesis)) test = tau::trim2(test);
				if (!is_atomic_fm<node>(test)) return r.with_value(nullptr);
				comparison a(test, at, test);
				const bool left = current(a.left);
				if (!left && !current(a.right)) {
					// P(u) = 0 leaves exactly P(0) <= u <= P(1)'.
					if (a.strict || a.negative) return r.with_value(nullptr);
					const tref p = difference(a.left, a.right, a.equal);
					auto end = [&](tref v) {
						return rewriter::replace<node>(p, subtree_map<node, tref>{ { u, v } });
					};
					const tref l = end(none), h = end(all);
					if (has_io_var<node>(l) || has_io_var<node>(h)) return r.with_value(nullptr);
					rules.push_back({ guard, l, tau::build_bf_neg(h) });
					continue;
				}
				const tref term = tau::trim_right_sibling(left ? a.right : a.left);
				if (tau::get(term).find_top(is<node, tau::variable>)) return r.with_value(nullptr);
				// Requiring a nonempty set is monotone. It can be
				// met in the interval exactly when the top meets it.
				if (tau::get(term).equals_0() && ((a.equal && a.negative)
					|| (!left && a.strict && !a.negative))) {
					rules.push_back({ guard, nullptr, all, true });
					continue;
				}
				if (a.strict || a.negative) return r.with_value(nullptr);
				rules.push_back({ guard, a.equal || !left ? term : nullptr,
					a.equal || left ? term : nullptr });
			}
		}
		if (rules.empty()) return r.with_value(nullptr);
		// In a dispatch on a data word each distinct key can fire
		// alone. No pair of right sides needs a game, at any width.
		tref key = nullptr;
		std::set<std::string> words;
		trefs values;
		auto distinct = [&](const bound& b) {
			tref g = b.guard;
			bool negative = false;
			while (tau::get(g).child_is(tau::wff_parenthesis)
				|| tau::get(g).child_is(tau::wff_neg)) {
				negative ^= tau::get(g).child_is(tau::wff_neg);
				g = tau::trim2(g);
			}
			bool equal, flip;
			auto sides = code_equality<node>(g, equal, flip, true);
			if (!sides || equal == negative || flip) return false;
			const auto& v = (*sides)[(*sides)[0].var ? 0 : 1];
			const auto& c = (*sides)[(*sides)[0].var ? 1 : 0];
			if (!v.var || c.var || is_spec_type<node>(tau::get(v.var).get_ba_type()))
				return false;
			if (!key) key = v.var;
			if (!tau::subtree_equals(key, v.var)) return false;
			const size_t type = find_ba_type<node>(v.var);
			const use_hooks_guard<node> fold(true);
			const tref value = c.point ? tau::reget(c.point) : c.constant
				? build_bf_t_type<node>(type) : build_bf_f_type<node>(type);
			// Different spellings of a constant may denote the same
			// key. Only the data algebra can certify disjointness.
			if (pack_modular_width<node>(type)) {
				const auto bits = pack_modular_bits<node>(type, value);
				return bits && words.insert(*bits).second;
			}
			for (tref seen : values)
				if (!tau::get(tau::build_bf_eq(seen, value)).equals_F()) return false;
			values.push_back(value);
			return true;
		};
		const bool exclusive = std::ranges::none_of(rules, [](const bound& b) {
			return b.low && b.high && b.low != b.high;
		}) && (rules.size() == 1 || std::ranges::all_of(rules, distinct));
		if (exclusive && std::ranges::all_of(rules, [](const bound& b) {
			return b.low == b.high;
		})) return r.with_value(fm);
		if (!play) return r.with_value(nullptr);
		auto write = [&](tref v) { return tau::build_bf_eq(u, v); };
		if (exclusive && rules.size() == 1 && tau::get(rules.front().guard).equals_T()) {
			const tref high = rules.front().high;
			rest.push_back(tau::build_wff_always(write(high ? high : all)));
		} else if (exclusive) {
			trefs guards;
			for (const auto& b : rules) {
				guards.push_back(b.guard);
				rest.push_back(tau::build_wff_always(tau::build_wff_imply(
					b.guard, write(b.high ? b.high : all))));
			}
			rest.push_back(tau::build_wff_always(tau::build_wff_or(
				zero_balanced<node>(guards, true), write(none))));
		} else {
			auto choose = [&](auto&& self, size_t i, tref low, tref high,
				bool nonempty) -> result<tref> {
				result<tref> r;
				poll_limits();
				if (i == rules.size()) {
					if (!low && !high) return r.with_value(write(none));
					const tref value = high ? high : all;
					tref step = write(value);
					if (low && high && !tau::subtree_equals(low, high)) {
						TAU_TRY(tref ok, is_empty(difference(low, high, false), at));
						if (!ok) return r.with_value(nullptr);
						step = tau::build_wff_and(ok, step);
					}
					if (nonempty) {
						TAU_TRY(tref empty, is_empty(value, at));
						if (!empty) return r.with_value(nullptr);
						step = tau::build_wff_and(tau::build_wff_neg(empty), step);
					}
					return r.with_value(step);
				}
				const auto& b = rules[i];
				const tref l = !low ? b.low : b.low ? tau::build_bf_or(low, b.low) : low;
				tref h = high;
				if (b.high && (!h || h == all)) h = b.high;
				else if (b.high && b.high != all) h = tau::build_bf_and(h, b.high);
				TAU_TRY(tref yes, self(self, i + 1, l, h, nonempty || b.nonempty));
				if (!yes || tau::get(b.guard).equals_T()) return r.with_value(yes);
				TAU_TRY(tref no, self(self, i + 1, low, high, nonempty));
				return r.with_value(no ? tau::build_wff_conditional(b.guard, yes, no) : nullptr);
			};
			TAU_TRY(tref step, choose(choose, 0, nullptr, nullptr, false));
			if (!step) return r.with_value(nullptr);
			rest.push_back(tau::build_wff_always(step));
		}
		return r.with_value(zero_balanced<node>(rest));
	}

	result<tref> rewrite(tref fm, tref at, bool program) {
		result<tref> r;
		const std::string name = get_var_name<node>(at);
		const size_t tid = find_ba_type<node>(at);
		const tref now = read_steps_back<node>(at, 0);
		const tref u = tau::get(tau::bf, now);
		const tref none = build_bf_f_type<node>(tid), all = build_bf_t_type<node>(tid);
		// Copies between outputs on every move give names to the
		// same choice. Keep the copy equations for the run and for
		// a verdict that can still negate the question.
		trefs equations, aliases;
		for (tref part : written_conjuncts<node>(fm)) {
			const tref op = op_of<node>(part);
			if (!op || !tau::get(op).is(tau::wff_always)) continue;
			for (tref c : written_conjuncts<node>(tau::get(op).first())) {
				const tref e = op_of<node>(c);
				if (e && tau::get(e).is(tau::bf_eq)) equations.push_back(c);
			}
		}
		std::set<std::string> names{ name };
		auto reads = [&](tref v) {
			return is_child<node, tau::io_var>(v) && names.contains(get_var_name<node>(v));
		};
		auto current_output = [&](tref side) -> tref {
			while (tau::get(side).child_is(tau::bf_parenthesis)) side = tau::trim2(side);
			const tref v = tau::trim(side);
			return is_child<node, tau::io_var>(v) && !is_input_stream<node>(v)
				&& !is_io_initial<node>(v) && !steps_ahead<node>(v)
				&& !is_weak_read<node>(v) ? v : nullptr;
		};
		for (bool grew = true; grew;) {
			grew = false;
			for (tref c : equations) {
				const auto& e = tau::get(op_of<node>(c));
				const tref x = current_output(e.first()), y = current_output(e.second());
				if (!x || !y || reads(x) == reads(y)) continue;
				names.insert(get_var_name<node>(reads(x) ? y : x));
				aliases.push_back(c);
				grew = true;
			}
		}
		std::vector<comparison> atoms;
		subtree_set<node> seen;
		for (tref a : tau::get(fm).select_top(is_read_comparison<node>)) {
			if (!tau::get(a).find_top(reads)) {
				if (tau::get(a).find_top(is_carried_constant<node>)) return r.with_value(nullptr);
				continue;
			}
			if (!seen.insert(a).second) continue;
			if (!is_atomic_fm<node>(a)) return r.with_value(nullptr);
			tref date = nullptr;
			for (tref v : tau::get(a).select_top(is<node, tau::variable>)) {
				if (!reads(v) || is_weak_read<node>(v)) return r.with_value(nullptr);
				if (date && !tau::subtree_equals(step_of_read<node>(v),
					step_of_read<node>(date))) return r.with_value(nullptr);
				date = v;
			}
			if (!date) return r.with_value(nullptr);
			atoms.emplace_back(a, date, with_reads<node>(a, [&](tref) { return now; }));
		}
		if (atoms.empty() || is_input_stream<node>(at)) return r.with_value(nullptr);
		// Substituting a member of the interval presupposes that
		// its defining sets do not themselves depend on the choice.
		// Sample-only feedback stays in the outer game below.
		if (std::ranges::any_of(samples, [&](const auto& sample) {
			return reads(tau::trim(sample.second));
		})) return r.with_value(nullptr);
		auto current = [&](tref side) {
			const tref v = current_output(side);
			return v && reads(v);
		};
		auto copy = [&](tref l, tref h) -> tref {
			if (current(l) && !tau::get(h).find_top(reads)) return tau::trim_right_sibling(h);
			if (current(h) && !tau::get(l).find_top(reads)) return tau::trim_right_sibling(l);
			return nullptr;
		};
		// A compulsory equality leaves a single choice. Keep its
		// text for revision. A verdict may negate the question, so
		// retain the possibility of breaking the equality as well.
		tref required = nullptr;
		for (tref c : equations) {
			const auto& e = tau::get(op_of<node>(c));
			required = copy(e.first(), e.second());
			if (required) break;
		}
		if (!required && aliases.empty() && !is_io_initial<node>(at) && !steps_ahead<node>(at)) {
			TAU_TRY(tref bounded, bounds_at_step(fm, u, at, program, reads, current));
			if (bounded) return r.with_value(bounded);
		}
		auto put = [&](tref x, tref v) {
			if (current(x)) return v;
			if (!tau::get(x).find_top(reads)) return tau::trim_right_sibling(x);
			return rewriter::replace<node>(x, subtree_map<node, tref>{ { u, v } });
		};
		std::vector<choice> choices;
		if (required) choices.push_back({ required, required });
		else {
			trefs bounds;
			subtree_set<node> copies;
			// The interval representatives are for a decision only.
			// A player needs the actual step relation, including the
			// preference for u and the original text of each update.
			if (program) return r.with_value(fm);
			if (ltlsynt_outputs_asked()) return r.with_value(nullptr);
			for (const auto& a : atoms) {
				if (tau::subtree_equals(a.left, a.right)) continue;
				if (!a.equal) bounds.push_back(difference(a.left, a.right, false));
				if (!a.equal && !a.strict) continue;
				const tref c = copy(a.left, a.right);
				if (!c) bounds.push_back(difference(a.left, a.right, true));
				else if (copies.insert(c).second) choices.push_back({ c, c });
			}
			// A true equality is covered above. Otherwise choose the
			// interval of the remaining positive tests. Even inconsistent
			// bounds give an actual value whose tests are checked below.
			subtree_set<node> used;
			choices.push_back({ none, all });
			for (tref p : bounds) {
				if (!used.insert(p).second) continue;
				const tref lo = put(p, none), hi = tau::build_bf_neg(put(p, all));
				const size_t n = choices.size();
				for (size_t i = copies.size(); i < n; ++i) {
					poll_limits();
					choices.push_back({ tau::build_bf_or(choices[i].low, lo),
						tau::build_bf_and(choices[i].high, hi) });
				}
			}
		}
		subtree_map<node, tref> changes;
		trefs selectors;
		const size_t bit = get_ba_type_id<node>(formula_bool_carrier_type<node>(fm));
		for (size_t n = choices.size() - 1; n; n >>= 1) {
			const use_hooks_guard<node> fold(true);
			const tref key = build_var_name<node>("w_written_" + std::to_string(selectors.size()));
			selectors.push_back(tau::build_bf_neq_0(build_io_var_at<node>(
				node::output_variable(), key, step_of_read<node>(at), bit)));
		}
		auto select = [&](trefs& values, tref date) {
			for (tref s : selectors) {
				if (!tau::subtree_equals(date, step_of_read<node>(at)))
					s = with_reads<node>(s, [&](tref v) { return io_var_read_at<node>(v, date); });
				size_t out = 0;
				for (size_t i = 0; i < values.size(); i += 2)
					values[out++] = i + 1 == values.size()
						|| tau::subtree_equals(values[i], values[i + 1])
						? values[i] : tau::build_wff_conditional(s, values[i + 1], values[i]);
				values.resize(out);
			}
			return values.front();
		};
		for (const auto& a : atoms) {
			trefs answers;
			for (const auto& [low, high] : choices) {
				auto zero = [&](bool eq) -> result<tref> {
					result<tref> r;
					if (eq && low == none && high == all && copy(a.left, a.right))
						return r.with_value(tau::_F());
					tref both = tau::_T();
					for (tref end : { low, high }) {
						const tref x = put(a.left, end), y = put(a.right, end);
						if (!tau::subtree_equals(x, y)) {
							TAU_TRY(tref holds, is_empty(difference(x, y, eq), a.at));
							if (!holds) return r.with_value(nullptr);
							const use_hooks_guard<node> fold(true);
							both = tau::build_wff_and(both, holds);
						}
						if (low == high || tau::get(both).equals_F()) break;
					}
					return r.with_value(both);
				};
				TAU_TRY(tref test, zero(a.equal));
				if (!test) return r.with_value(nullptr);
				tref same = tau::_F();
				if (a.strict) {
					TAU_TRY(same, zero(true));
					if (!same) return r.with_value(nullptr);
				}
				const use_hooks_guard<node> fold(true);
				if (a.strict) test = tau::build_wff_and(test, tau::build_wff_neg(same));
				if (a.negative) test = tau::build_wff_neg(test);
				answers.push_back(test);
			}
			// A fixed and a moving occurrence can name the very same
			// move. Read its selectors and samples at that date alike.
			const use_hooks_guard<node> fold(true);
			tref answer = select(answers, step_of_read<node>(a.at));
			if (tau::get(answer).find_top(reads)) return r.with_value(nullptr);
			changes.emplace(a.atom, answer);
		}
		tref body = rewriter::replace<node>(fm, changes);
		if (tau::get(body).find_top(reads)) return r.with_value(nullptr);
		if (!aliases.empty()) body = tau::build_wff_and(body,
			tau::build_wff_always(zero_balanced<node>(aliases)));
		// Keep the actual compulsory write, also for an exported
		// strategy. Only the other comparisons have been answered.
		if (required) body = tau::build_wff_and(body,
			tau::build_wff_always(tau::build_bf_eq(u, required)));
		return r.with_value(body);
	}
};

// A value on the other side of a copy belongs to its destination.
// In u[1] = o4[0] & C the old factor o4[0] supplies a set, not the
// date of C. In a test with no destination use the common date.
template <NodeType node>
static tref written_target(tref atom, const std::set<std::string>& carriers) {
	using tau = tree<node>;
	auto carrier = [&](tref v) {
		return is_child<node, tau::io_var>(v) && carriers.contains(get_var_name<node>(v));
	};
	const auto& op = tau::get(atom)[0];
	for (tref side : { op.first(), op.second() }) {
		while (tau::get(side).child_is(tau::bf_parenthesis)) side = tau::trim2(side);
		const tref v = tau::trim(side);
		if (carrier(v) && !is_input_stream<node>(v)
			&& (op.is(tau::bf_eq) || op.is(tau::bf_neq) || get_var_name<node>(v) == "u"))
			return v;
	}
	tref at = nullptr;
	for (tref v : tau::get(atom).select_top(carrier)) {
		if (at && !tau::subtree_equals(step_of_read<node>(at), step_of_read<node>(v)))
			return nullptr;
		at = v;
	}
	return at;
}

// Both a program and a verdict need the relation between the written
// values and the move before separating streams, eliminating outputs
// or renaming inputs for a counterexample. A program already has the
// marks. A verdict supplies a marked copy beside the original question.
// As in choose_update_move_, use a parameter per sample, shared by every
// literal. A comparison of samples alone takes just two branches, even
// for an infinite type, however many there are. Where one comparison
// also reads the new program, solve the sets together at the move.
template <NodeType node>
static tref written_values_at_step(tref fm, tref marked = nullptr) {
	using tau = tree<node>;
	using steps = unplayed_steps<node>;
	const bool program = !marked;
	if (program) marked = fm;
	if (!tau::get(marked).find_top(is_set_constant<node>)) return fm;
	const use_hooks_guard<node> keep(false);
	// A decision can still have the wrapper of a specification. Only
	// its main formula has moves. In particular a conjunction added by
	// the projection must be inside the main, next to its definitions.
	if (tau::get(marked).is(tau::spec)) {
		using tt = typename tau::traverser;
		const tref main = tt(fm) | tau::main | tau::wff | tt::ref;
		const tref rule = tt(marked) | tau::main | tau::wff | tt::ref;
		if (!main || !rule) return fm;
		const tref body = written_values_at_step<node>(main, program ? nullptr : rule);
		if (!body || body == main) return body ? fm : nullptr;
		return rewrite_children<node>(fm, [&](tref c, size_t) {
			return tau::get(c).is(tau::main) ? tau::get(tau::main, body) : c;
		});
	}
	// A zero or one test of a quotation asks for a decision about
	// the program inside it. Give its rule its own moves before the
	// algebra normalizes it. No samples cross a quotation boundary.
	// A comparison between two programs needs their actual members,
	// so it cannot use a projection that preserves only the verdict.
	subtree_map<node, tref> questions;
	bool refused = false;
	for (tref a : tau::get(marked).select_top(is_atomic_fm<node>)) {
		const auto& op = tau::get(a)[0];
		if (!op.is(tau::bf_eq) && !op.is(tau::bf_neq)) continue;
		for (size_t i = 0; i < 2; ++i) {
			if (!op[i].equals_0() && !op[i].equals_1()) continue;
			const tref b = op.child(1 - i);
			if (!is_set_constant<node>(b)) continue;
			const auto& t = tau::get(b)[0];
			if (!t.get_ba_constant_id() || !is_spec_type<node>(t.get_ba_type())) continue;
			with_spec(t, [&](const auto& x) {
				if (x.is_term_form() || !x.nso_rr.main) return;
				if (!tau::get(x.nso_rr.main->get()).find_top(is_set_constant<node>)) return;
				auto changed = with_formula_changed(x, [&](tref f) {
					tref inner = written_values_at_step<node>(f, with_updates_marked<node>(f, nullptr));
					if (!inner) refused = true;
					return inner ? inner : f;
				});
				if (!changed) return;
				const tref value = build_bf_ba_constant<node>(
					typename node::constant(*changed), t.get_ba_type());
				questions.emplace(a, rewriter::replace<node>(a,
					subtree_map<node, tref>{ { b, value } }));
			});
		}
		if (refused) return program ? fm : nullptr;
	}
	if (!questions.empty()) {
		fm = rewriter::replace<node>(fm, questions);
		marked = program ? fm : rewriter::replace<node>(marked, questions);
	}
	if (!tau::get(marked).find_top(is_carried_constant<node>)) return fm;
	bool compares;
	const auto carriers = update_carrying_streams<node>(marked, &compares);
	// A null decision input is refused by api::infer. The pending
	// diagnostic carries the actual question to the command. An
	// interpreter can still compare the marked texts at the live move.
	auto unresolved = [&](tref atom, const char* why) -> tref {
		if (program) return fm;
		pending_report().error(code::unsupported_operation,
			std::string("Cannot decide the written sets at their writing step. ") + why,
			{{ label::value, truncate_for_message(TAU_TO_STR(atom)) }});
		return nullptr;
	};
	// A verdict can still negate the question. Only a program is
	// committed to these copies in their present polarity.
	const bool copies = !compares || (program && disjoint_update_copies<node>(marked, carriers));
	std::map<std::string, tref> streams;
	for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>))
		streams.emplace(get_var_name<node>(v), v);
	// Fixed negative input reads subscribe the run to that input.
	// Establish this before reading any of the moving occurrences.
	trefs inputs;
	quoted_update_input_reads<node>(marked, inputs);
	for (tref v : inputs)
		streams.try_emplace(get_var_name<node>(v), read_steps_back<node>(v, 0));
	// Keep the equations in the game. Where they force a data sample
	// to a constant we can put it straight into every quotation, even
	// in a comparison with an offer whose members are unknown.
	std::map<std::string, tref> always, copied_inputs;
	subtree_map<node, tref> initial;
	auto given = [&](tref c, bool every) {
		const tref e = op_of<node>(c);
		if (!e || !tau::get(e).is(tau::bf_eq)) return;
		for (size_t i = 0; i < 2; ++i) {
			const tref v = tau::trim(tau::get(e).child(i));
			if (!is_child<node, tau::io_var>(v) || is_weak_read<node>(v)
				|| is_spec_type<node>(tau::get(v).get_ba_type())) continue;
			const tref b = tau::trim_right_sibling(tau::get(e).child(1 - i));
			const tref from = tau::trim(b);
			if (every && !is_input_stream<node>(v) && !is_io_initial<node>(v)
				&& !steps_ahead<node>(v) && is_child<node, tau::io_var>(from)
				&& is_input_stream<node>(from) && !is_io_initial<node>(from)
				&& !steps_ahead<node>(from) && !is_weak_read<node>(from))
				copied_inputs.emplace(get_var_name<node>(v), from);
			if (!tau::get(b).equals_0() && !tau::get(b).equals_1()
				&& !is_set_constant<node>(b)) continue;
			if (is_io_initial<node>(v)) {
				if (!every && get_io_time_point<node>(v) >= 0) initial.emplace(v, b);
			} else if (every && !steps_ahead<node>(v)) always.emplace(get_var_name<node>(v), b);
		}
	};
	// With a single destination keep even a forced word symbolic
	// through the bound calculation. The run can then copy the
	// greatest allowed update in the user's own terms.
	if (!program || carriers.size() > 1) for (tref part : written_conjuncts<node>(marked)) {
		const tref op = op_of<node>(part);
		if (op && tau::get(op).is(tau::wff_always)) {
			for (tref c : written_conjuncts<node>(tau::get(op).first())) given(c, true);
		} else given(part, false);
	}
	subtree_map<node, tref> changes;
	for (tref a : tau::get(marked).select_top(is_atomic_fm<node>)) {
		const auto written = tau::get(a).select_top(is_carried_constant<node>);
		if (written.empty()) continue;
		const tref at = written_target<node>(a, carriers);
		if (!at) return unresolved(a, "The comparison has no single writing date.");
		// Even a lone equation can test its destination, either
		// explicitly (u = E(u)) or through a sample in E.
		const auto& op = tau::get(a)[0];
		bool copy = copies && op.is(tau::bf_eq);
		if (copy) {
			const tref source = tau::subtree_equals(tau::trim(op.first()), at)
				? op.second() : op.first();
			if (tau::get(source).find_top([&](tref x) {
				return is_child<node, tau::io_var>(x)
					&& get_var_name<node>(x) == get_var_name<node>(at);
			})) copy = false;
		}
		tref origin = at;
		subtree_map<node, tref> samples;
		trefs sampled_outputs;
		bool complete = true, mixed = false;
		steps ask;
		ask.read = [&](tref v, int_t j) -> typename steps::sample {
			const int_t when = is_io_initial<node>(v) ? get_io_time_point<node>(v)
				: j - get_io_var_shift<node>(v);
			if (when >= 0) return {};
			const auto& name = get_var_name<node>(v);
			auto s = streams.find(name);
			const size_t tid = tau::get(v).get_ba_type();
			// A moving read of an input is also a read of the new
			// program. With no subscription the prefix remains free,
			// shared by the literals. Still put the other samples in.
			if (s == streams.end() && !is_io_initial<node>(v)
				&& is_input_stream<node>(v) && name != "this") return {};
			const bool fixed = is_io_initial<node>(origin);
			const int_t base = fixed ? get_io_time_point<node>(origin) : steps_ahead<node>(origin);
			// A value can be the sole mention of a stream, also
			// when it reaches u through another output. The step
			// reads a named input and chooses a sampled output.
			// In a verdict this includes the ordinary input "this".
			if (when == -1 && name == get_var_name<node>(origin)) copy = false;
			if (s == streams.end() && ((base >= -(when + 1) && io_var_direction<node>(tau::trim(v)) == 2)
				|| (is_io_initial<node>(v) && is_input_stream<node>(v)
					&& (!program || name != "this"))))
				s = streams.emplace(name, read_steps_back<node>(v, 0)).first;
			if (s == streams.end() || tau::get(s->second).get_ba_type() != tid
				|| (when < -1 && base < -(when + 1))) {
				complete = false;
				return {};
			}
			// The update starts one step after its carrier is written.
			const int_t offset = base + (when + 1);
			const auto known = copied_inputs.find(name);
			const tref source = known == copied_inputs.end() ? s->second : known->second;
			const tref read = io_var_read_at<node>(source, fixed
				? tau::get_integer(offset) : step_after<node>(time_of_read<node>(origin), offset));
			if (offset >= 0) {
				if (auto p = always.find(name); p != always.end())
					return { steps::found::played, p->second };
				if (auto p = initial.find(read); fixed && p != initial.end())
					return { steps::found::played, p->second };
			}
			const tref key = tau::build_bf_uconst("", name + "[" + std::to_string(when)
				+ "]", tid);
			if (samples.insert_or_assign(tau::trim(key), tau::get(tau::bf, read)).second
				&& !is_input_stream<node>(read))
				sampled_outputs.push_back(read);
			return { steps::found::played, key };
		};
		// The texts of the written values with their samples as constants.
		trefs texts, originals;
		subtree_map<node, size_t> place;
		auto at_move = [&](tref f, int_t start, tref date = nullptr) -> tref {
			if (!complete) return f;
			const bool clock = tau::get(f).find_top(is_clock_of_run<node>) != nullptr;
			if (holds_past_operator<node>(f)) {
				complete = false;
				return f;
			}
			// The initial pass is common to all start times of this
			// atom. An inner game can ask for a different date. Bind
			// again there, including the offsets of older samples.
			if (date || (start && clock)) {
				origin = date ? date : at;
				ask.start = start ? start : get_deepest_lookback<node>(f);
				return tau::trim_right_sibling(ask.with_some_values(f));
			}
			const auto [it, first] = place.try_emplace(f, texts.size());
			if (!first) return texts[it->second];
			// First expose all samples with the clock still on the
			// run. written_at_starts then supplies the actual origin.
			ask.start = get_deepest_lookback<node>(f);
			const tref here = tau::trim_right_sibling(ask.with_some_values(f, clock));
			originals.push_back(f);
			texts.push_back(here);
			if (!mixed && !samples.empty())
				for (tref p : tau::get(here).select_top(is_read_comparison<node>)) {
					const auto vars = tau::get(p).select_top(is<node, tau::variable>);
					auto sample = [&](tref v) { return samples.contains(v); };
					if (std::ranges::any_of(vars, sample) && !std::ranges::all_of(vars, sample)) {
						mixed = true;
						break;
					}
				}
			return here;
		};
		// Read the literals of a union or complement, even if its
		// trace formula has already lost an operand. Keep the term
		// until the last substitution, with the hooks still off.
		trefs literals;
		subtree_map<node, tref> terms;
		auto open = [&](auto&& self, tref c) -> tref {
			const auto& t = tau::get(c)[0];
			if (!t.get_ba_constant_id()) { complete = false; return c; }
			return with_spec<tref>(t, [&](const auto& x) -> tref {
				if (!x.is_term_form()) {
					literals.push_back(c);
					with_formula_changed(x, [&](tref f) { return at_move(f, 0); });
					return c;
				}
				const tref term = x.term->get();
				subtree_map<node, tref> inner;
				for (tref b : tau::get(term).select_top(is_set_constant<node>))
					if (tref v = self(self, b); v != b) inner.emplace(b, v);
				return inner.empty() ? term : rewriter::replace<node>(term, inner);
			});
		};
		for (tref c : written)
			if (tref term = open(open, c); term != c) terms.emplace(c, term);
		if (copy) continue;
		// An offer from outside is opened by the interpreter at
		// the step it arrives. Its comparison with a clocked rule
		// needs that same step on both sides, including after revision.
		if (program && is_input_stream<node>(at)
			&& std::ranges::any_of(originals, [](tref f) {
				return tau::get(f).find_top(is_clock_of_run<node>) != nullptr;
			})) continue;
		// The other comparisons of this output can be in other
		// atoms, including ones with no sample of their own.
		if (complete && mixed) {
			// Each inner question has its own date. A fixed observation
			// of u[1] can name both move 1 and move 0, even when the
			// first atom visited was the moving copy of u[t].
			written_sets<node> sets{ at_move, samples, complete };
			auto rewritten = sets.rewrite(marked, at, program);
			if (rewritten.has_value() && !rewritten.value() && complete
				&& !program && !ltlsynt_outputs_asked())
				rewritten = sets.joint(marked, at, carriers);
			if (!rewritten.has_value() || !rewritten.value()) {
				const bool failed = rewritten.has_error();
				note_pending_failure(std::move(rewritten));
				if (failed || !complete) return unresolved(a,
					"The inner game did not give a condition on the samples.");
				if (ltlsynt_outputs_asked()) return unresolved(a,
					"The choices of the sets cannot be exported as a strategy.");
				if (std::ranges::any_of(samples, [&](const auto& p) {
					return carriers.contains(get_var_name<node>(tau::trim(p.second)));
				})) return unresolved(a,
					"The set being chosen is itself a sample in a comparison with the new program.");
				if (std::ranges::any_of(samples, [](const auto& p) {
					return !is_input_stream<node>(tau::trim(p.second));
				}) && tau::get(marked).find_top([&](tref v) {
					return is_child<node, tau::io_var>(v) && is_input_stream<node>(v)
						&& carriers.contains(get_var_name<node>(v));
				})) return unresolved(a,
					"The offer arrives before the output that determines its partition.");
				return unresolved(a, "The set streams do not have a common partition at one date.");
			}
			tref rule = rewritten.value();
			// A region may be the whole domain. Even then the run
			// must play the sampled output for the text it copies.
			// collect_streams reads the rule before the hooks fold it.
			if (program) for (tref v : sampled_outputs) {
				if (tau::get(rule).find_top([&](tref x) {
					return is_child<node, tau::io_var>(x)
						&& get_var_name<node>(x) == get_var_name<node>(v);
				})) continue;
				const tref out = tau::get(tau::bf, read_steps_back<node>(v, 0));
				rule = tau::build_wff_and(rule, tau::build_wff_always(tau::build_bf_eq(out, out)));
			}
			return rule;
		}
		const tref question = terms.empty() ? a : rewriter::replace<node>(a, terms);
		// The literal @p c with the samples and the clock in @p parts.
		auto written_value = [&](tref c, const trefs& parts) -> tref {
			const auto& t = tau::get(c)[0];
			return with_spec<tref>(t, [&](const auto& x) -> tref {
				auto changed = with_formula_changed(x, [&](tref f) {
					const auto it = place.find(f);
					if (it != place.end()) return parts[it->second];
					complete = false;
					return f;
				});
				if (!complete) return nullptr;
				// The text restored by revision must have this origin
				// too, or the same sample could be taken a second time.
				const htref text = changed && changed->before_folding
					? changed->nso_rr.main : htref{};
				if (!changed) changed.emplace(x);
				using BA = std::decay_t<decltype(x)>;
				const BA here(*changed, false, changed->written_relative, text);
				const size_t tid = t.get_ba_type();
				if (here.nso_rr.main) {
					const auto& body = tau::get(here.nso_rr.main->get());
					// Left with the clock alone, as `always [t > 0]`,
					// the value is 0 or 1 too.
					const bool closed = !body.find_top(is<node, tau::variable>);
					if (body.equals_T() || (closed && here == true))
						return build_bf_t_type<node>(tid);
					if (body.equals_F() || (closed && here == false))
						return build_bf_f_type<node>(tid);
				}
				return build_bf_ba_constant<node>(typename node::constant(here), tid);
			});
		};
		// The comparison where the texts are @p parts by now. Equal parts are
		// answered once, so a conjunction of tests costs its length.
		std::map<trefs, tref> answered;
		auto split = [&](auto&& self, const trefs& parts) -> tref {
			if (const auto it = answered.find(parts); it != answered.end())
				return it->second;
			poll_limits();
			tref test = nullptr;
			for (tref part : parts) {
				for (tref p : tau::get(part).select_top(is_read_comparison<node>)) {
					const auto vars = tau::get(p).select_top(is<node, tau::variable>);
					if (vars.empty()) continue;
					if (std::ranges::all_of(vars, [&](tref v) { return samples.contains(v); })) {
						test = p;
						break;
					}
				}
				if (test) break;
			}
			auto with = [&](tref is) -> tref {
				const use_hooks_guard<node> fold(true);
				const subtree_map<node, tref> known{ { test, is } };
				trefs next;
				for (tref part : parts) next.push_back(tau::trim_right_sibling(
					rewriter::replace<node>(part, known)));
				if (next == parts) return nullptr;
				const use_hooks_guard<node> unfolded(false);
				return self(self, next);
			};
			tref answer = nullptr;
			if (test) {
				const tref yes = with(tau::_T());
				const tref no = yes ? with(tau::_F()) : nullptr;
				if (!no) return nullptr;
				answer = tau::build_wff_conditional(
					bind_parameters<node>(test, samples), yes, no);
			} else {
				subtree_map<node, tref> values;
				for (tref c : literals) {
					const tref value = written_value(c, parts);
					if (!value) return nullptr;
					values.emplace(c, value);
				}
				// A value that is 0 or 1 now folds what it stands in:
				// no decision reads `x & 1'`.
				const use_hooks_guard<node> fold(true);
				answer = rewriter::replace<node>(question, values);
			}
			return answered.emplace(parts, answer).first->second;
		};
		if (!complete) return unresolved(a,
			"A past operator or an earlier step needs history unavailable at this write.");
		auto answer = written_at_starts<node>(at, originals, [&](int_t start) -> result<tref> {
			trefs parts = texts;
			if (start) for (size_t i = 0; i < parts.size(); ++i)
				parts[i] = at_move(originals[i], start);
			return result<tref>{}.with_value(complete ? split(split, parts) : nullptr);
		});
		if (!answer.has_value() || !answer.value()) return unresolved(a,
			"The writing date or the condition on its samples could not be determined.");
		changes.emplace(a, answer.value());
	}
	return changes.empty() ? fm : rewriter::replace<node>(marked, changes);
}

// The question @p fm of a decision, with the sets it writes for u compared at the steps
// that write them. It has the verdict of @p fm and not its programs. An error where a
// comparison cannot be read at its step.
template <NodeType node>
result<tref> with_writes_decided(tref fm) {
	result<tref> r;
	if (!fm || !tree<node>::get(fm).find_top(is_set_constant<node>)) return r.with_value(fm);
	const use_hooks_guard<node> keep(false);
	const scoped_value waiting{ pending_report(), report{} };
	if (tref asked = written_values_at_step<node>(fm, with_updates_marked<node>(fm, nullptr)))
		return r.with_value(asked);
	r.append(take_pending_report());
	return r;
}

// Whether a step asks of the sets only what each of them is: given what is known
// before its outputs are chosen, certain equalities such as `u[t] = {...}` have to
// hold, whatever the other outputs are. A move copying whole texts then
// stays a move when two different texts denote the same set. A single
// positive copy always has a solution. Only simultaneous equations
// (u = C && u = 1) can lose on names and still win on values.
template <NodeType node>
bool step_names_its_sets(const data_arena<node>& arena, const game_atoms& atoms,
	bool& copies_may_conflict) {
	using tau = tree<node>;
	using chooser = typename data_arena<node>::chooser;
	auto current = [](tref v) {
		return !is_input_stream<node>(v) && get_io_var_shift<node>(v) == 0; };
	// The diagram reads what is known, then the equalities, then the other outputs.
	trefs known, named, chosen;
	// A letter can still contain a guard and both of its branches.
	// Give each predicate the same variable everywhere in the arena.
	subtree_set<node> seen;
	for (const auto& [atom, _] : atoms)
	for (tref f : tau::get(atom).select_top(is_data_letter<node>)) {
		if (!seen.insert(f).second) continue;
		const auto& t = tau::get(f);
		if (t.find_top([](tref n) {
			const auto& x = tau::get(n);
			return (x.is(tau::variable) || x.is_ba_constant())
				&& is_spec_type<node>(x.get_ba_type()); }))
		{
			bool equal, flip;
			const auto sides = code_equality<node>(f, equal, flip, true);
			if (!sides || flip) return false;
			if (std::ranges::none_of(*sides, [&](const auto& s) {
				return s.var && current(s.var); })) return false;
			named.push_back(f);
		}
		else (std::ranges::any_of(t.select_top(is_child<node, tau::io_var>), current)
			? chosen : known).push_back(f);
	}
	data_bdd bdd(size_t{ 1 } << 16);
	subtree_map<node, data_bdd::id> value;
	uint32_t vars = 0;
	std::vector<bool> sets(known.size() + named.size() + chosen.size());
	std::fill_n(sets.begin() + (std::ptrdiff_t)known.size(), named.size(), true);
	for (const trefs* part : { &known, &named, &chosen })
		for (tref f : *part) value.emplace(f, bdd.var(vars++,
			part != &named || tau::get(f).child_is(tau::bf_eq)));
	// a label can nest too deep for a recursion
	auto read = [&](tref label) {
		for (trefs todo{ label }; !todo.empty() && !bdd.full; ) {
			const tref f = todo.back();
			const auto& t = tau::get(f);
			if (value.contains(f)) { todo.pop_back(); continue; }
			if (t.equals_T() || t.equals_F()) {
				value.emplace(f, t.equals_T() ? data_bdd::T : data_bdd::F);
				continue;
			}
			const bool group = t.child_is(tau::wff_parenthesis);
			if (!group && (!t.has_child() || !is_connective(t[0].value.nt)))
				return false;
			const size_t before = todo.size();
			for (tref c : t[0].get_children())
				if (!value.contains(c)) todo.push_back(c);
			if (todo.size() == before) value.emplace(f, group
				? value.at(t[0].first()) : connective_value(t[0].value.nt, bdd,
					[&](size_t i) { return value.at(t[0].child(i)); }));
		}
		return !bdd.full;
	};
	auto without_sets = [&](data_bdd::id x) { return bdd.quantify(x, sets, true); };
	bool together = false;
	for (const auto& v : arena.v) {
		const bool moves = v.mover == 1 && v.picks == chooser::outputs;
		data_bdd::id all = data_bdd::F;
		std::vector<data_bdd::id> each;
		for (const auto& e : v.edges) {
			// the system never moves to where it has lost
			if (moves && arena.rests(e.dst) && arena.v[e.dst].priority % 2 == 0)
				continue;
			if (!read(e.label)) return false;
			each.push_back(value.at(e.label));
			all = bdd.disj(all, each.back());
		}
		bool holds = true;
		if (moves) bdd.each_node(all, [&](const auto& n) {
			if (!sets[n.var]) return;
			holds = holds && n.lo == data_bdd::F;
			// All set variables are consecutive in this order. A
			// second required equality must follow the first directly.
			if (n.hi > data_bdd::T && sets[bdd.nodes[n.hi].var]) together = true;
		});
		// every move asks for the same equalities, and nothing else asks for one
		for (data_bdd::id x : each) holds = holds && x == (moves
			? bdd.conj(all, without_sets(x)) : without_sets(x));
		if (!holds || bdd.full) return false;
	}
	copies_may_conflict = together;
	return true;
}

// With codes_only, even a declined window has to be tried without
// route bounds. A caller with another route can defer that retry by
// clearing codes_again: for a game that has turns it gets the first one of the
// codes, and the next call begins with it. The direct route already has its
// arena. A caller that asks for the strategy gets no win without one, and moves
// that fit no program leave the verdict as it is; unbuilt says what stopped
// them. constants_condition takes the condition on the constants the game is
// won for, also when it is left undecided whether some value satisfies it.
template <NodeType node>
result<data_game_verdict> solve_data_game(
	const std::string& skeleton,
	const game_atoms& given,
	const std::vector<std::string>& input_props,
	const std::vector<std::string>& output_props, bool formulas,
	std::shared_ptr<data_game_strategy<node>>* strategy = nullptr,
	std::string* unbuilt = nullptr, bool codes_only = false,
	bool codes_again = true, const data_arena<node>* direct = nullptr,
	htref* constants_condition = nullptr)
{
	using tau = tree<node>;
	result<data_game_verdict> r;
	if (data_game_test_no_formulas) formulas = false;
	const data_game_question* question = std::exchange(data_game_asked,
		nullptr);
	// A game called directly has no command to hold its spent questions.
	// Give it a scope without imposing a command deadline on its caller.
	std::optional<limits_scope> standalone;
	if (!limits().depth) standalone.emplace(limits_state::clock::time_point::max());
	// A handled probe restores its caller's budget. A timeout still
	// pending here already determines the result of this unit of work.
	check_limits();
	if (!time_budget_exhausted().empty())
		return r.with_value(data_game_verdict::undecided);
	// Every stream an atom reads is an input or an output, read at the step
	// t or so many back: the pipeline reads a fixed step through a stream of
	// its own before the game (the step counter and its latches, the holds
	// of hold_fixed_steps_beside_relative).
	for (auto& [atom, _] : given)
		for (tref var : tau::get(atom).select_top(is_child<node, tau::io_var>))
			if (is_io_initial<node>(var) || get_io_var_shift<node>(var) < 0
				|| io_var_direction<node>(tau::trim(var)) == 0)
					return r.with_error(code::internal_error,
						"the data game was given an atom that reads a "
						"fixed step, a step ahead or a stream that is "
						"neither an input nor an output",
						{{label::value, truncate_for_message(
							tau::get(atom).to_str())}});
	step_relations<node> relations;
	const auto& atoms = relations.read(given);
	// Reports of the deciders this call tries; a caller that decides demotes
	// the rest to warnings.
	report drops;
	// A code must distinguish the values played even when no label names
	// them. The equality is read only at entry, never on a later move.
	const auto start = ltl_played_from_later_step
		? data_game_start<node>::of(atoms) : std::nullopt;
	game_atoms with_start;
	if (start) {
		with_start = atoms;
		with_start.emplace_back(start->matches, "");
	}
	const auto& comparisons = start ? with_start : atoms;
	// Decide this before building even the first window. A class of one
	// output fixes the answers to *all* its tests just as surely as a
	// numbered constant or a cell does, including tests on other edges.
	trefs written;
	if constexpr (pack_has_tau_ba_v<node>)
		written = carried_constants<node>(atoms);
	size_t copy_type = SIZE_MAX;
	auto window_for = [&](bool preferred) -> std::optional<code_window> {
		if (!written.empty() && copy_type == SIZE_MAX) return std::nullopt;
		auto w = make_code_window<node>(comparisons, drops, preferred, !codes_only,
			copy_type);
		// A sufficient condition on rigid constants cannot replace
		// the exact condition asked of the original game.
		if (w && w->constants && copy_type != SIZE_MAX) return std::nullopt;
		// Read each separated relation from its rows, the rest from
		// the original predicates, even if folding joined their terms.
		if (w) relations.order(*w, given);
		return w;
	};
	std::optional<code_window> window;
	bool has_first_window = false;
	auto first_window = [&] {
		window = window_for(true);
		has_first_window = window.has_value();
		if (!window && codes_only) window = window_for(false);
		return window || formulas;
	};
	if (written.empty() && !first_window()) {
		LOG_DEBUG << "Data game undecided: the atoms have no code window "
			"and the formula regions are not asked for";
		r.append(std::move(drops));
		if (r.report().has_error()) return r;
		return r.with_value(data_game_verdict::undecided);
	}
	data_arena<node> made;
	if (!direct && !ltlsynt_arena<node>(made, skeleton, atoms, input_props,
		output_props, r)) {
		LOG_DEBUG << "Data game: no ltlsynt game construction gives an "
			"arena the solver reads";
		r.append(std::move(drops));
		// every construction failed with an error that says why; none
		// leaves the game undecided
		if (r.report().has_error()) return r;
		return r.with_error(code::internal_error,
			"no ltlsynt game construction was tried for the data game");
	}
	// The ltlsynt arena was built from the separated atoms above.
	// An arena supplied by the caller already has its edge labels.
	if (direct && (start || !relations.changes.empty())) {
		made = *direct;
		if (!relations.changes.empty())
			for (auto& v : made.v) for (auto& e : v.edges)
				e.label = relations.label(e.label);
		direct = &made;
	}
	if (start) made.start = &*start;
	const auto& arena = direct ? *direct : made;
	// The same game with each value of `written` read through an input of its
	// own. A win supplies a move for each value. When a value reads
	// outputs of that move the interpreter checks their agreement.
	// A loss says nothing, nor does a win for some values of the
	// constants where the caller asks for all of them.
	auto won_through_inputs = [&] {
		step_relations<node> inputs;
		auto name_of = [](size_t i) { return "i__written" + std::to_string(i); };
		for (size_t i = 0; i < written.size(); ++i)
			inputs.changes.emplace(written[i], tau::build_in_var_at_t(
				build_var_name<node>(name_of(i)), find_ba_type<node>(written[i])));
		game_atoms read;
		for (const auto& [f, name] : atoms)
			read.emplace_back(inputs.label(f), name);
		data_arena<node> through = arena;
		through.start = nullptr;
		for (auto& v : through.v) for (auto& e : v.edges)
			e.label = inputs.label(e.label);
		// Inherit the caller's turn, including an unbounded rebuild.
		std::shared_ptr<data_game_strategy<node>> candidate;
		htref condition;
		auto won = solve_data_game<node>(skeleton, read, input_props, output_props,
			formulas, strategy || constants_condition ? &candidate : nullptr,
			nullptr, codes_only, codes_again, &through,
			constants_condition ? &condition : nullptr);
		if (!won.has_value() || won.value() != data_game_verdict::realizable
			|| (strategy && !candidate)) return false;
		if (constants_condition) {
			if (!condition && candidate) if (auto c = won_game_condition(candidate.get());
				c.has_value() && c.value()) condition = tau::geth(c.value());
			if (!condition || !tau::get(condition).equals_T()) return false;
			*constants_condition = condition;
		}
		if (strategy) {
			for (size_t i = 0; i < written.size(); ++i)
				if (const auto s = candidate->index.find(name_of(i)); s != candidate->index.end())
					candidate->streams[s->second].written = tau::geth(written[i]);
			*strategy = std::move(candidate);
		}
		r.append(std::move(won).report());
		return true;
	};
	// A step that only asks for copies can win by copying their texts.
	// Otherwise play the texts as supplied values in every pass. Only
	// the original formulas may follow an inconclusive input game.
	bool copies_may_conflict = false;
	if (!written.empty()) {
		if (step_names_its_sets<node>(arena, atoms, copies_may_conflict)) {
			copy_type = find_ba_type<node>(written.front());
			if (!first_window()) return r.with_value(data_game_verdict::undecided);
		} else if (won_through_inputs())
			return r.with_value(data_game_verdict::realizable);
		else if (!formulas || codes_only)
			return r.with_value(data_game_verdict::undecided);
	}
	LOG_DEBUG << "Data game arena built from "
		<< (direct ? "the formula" : "the ltlsynt game") << ": "
		<< arena.v.size() << " vertices, solved over "
		<< (window ? "BDD codes" : "formula regions")
		<< (formulas && has_first_window ? ", then formula regions" : "");

	data_game_search<node> game{ arena, atoms, formulas, codes_only,
		strategy, constants_condition, r, drops, !written.empty(), copies_may_conflict };
	const bool again = !has_first_window
		|| game.first_table(*window, data_game_bdd_caps(!codes_only));
	game.formula_passes(question);
	const auto& wins = game.wins;
	// A win may still need a table large enough to hold its moves.
	const bool for_moves = game.needs_moves() && !game.atoms_read_constants
		&& !(has_first_window && codes_only);
	if (time_budget_exhausted().empty() && ((formulas && codes_again) || codes_only)
		&& (for_moves || (!wins && again && !data_game_most_work)))
	{
		if (!has_first_window && !codes_only) window = window_for(false);
		if (window) game.rebuild(*window, for_moves);
	}
	game.to_the_end();
	if (unbuilt && strategy && wins == true && !game.have_strategy)
		*unbuilt = game.missing;
	LOG_DEBUG << "Data game solved on " << arena.v.size() << " vertices: "
		<< (wins ? (*wins ? "system wins" : "environment wins")
			: "undecided");
	if (!wins) {
		r.append(std::move(drops));
		if (r.report().has_error()) return r;
		return r.with_value(data_game_verdict::undecided);
	}
	// the game is decided: a decider that lost is only history
	append_as_warnings(r, std::move(drops));
	// The counts of the reduction go into the report of its game's result,
	// when it has a strategy or is lost, so that they are kept or dropped
	// with it: a trial that gives way to a strategy of one step drops its
	// whole report.
	const auto* choices = reduction_choices::current;
	if (direct && strategy && choices && choices->arena
		&& (game.have_strategy || !*wins)) {
		r.report().count(choices->arena, size_t{1});
		if (choices->rules)
			r.report().count("ltl_reduction_rules", choices->rules);
		if (choices->tracked)
			r.report().count("ltl_reduction_tracked", choices->tracked);
	}
	return r.with_value(*wins ? data_game_verdict::realizable
		: data_game_verdict::unrealizable);
}

// The values of the uninterpreted constants a game with the strategy @p won
// is won for, of a game solve_data_game gave no condition with. nullptr
// when the strategy does not say.
template <NodeType node>
result<tref> won_game_condition(data_game_strategy<node>* won) {
	using tau = tree<node>;
	result<tref> r;
	// won over BDD codes that read no constant: the game is won for every
	// value of the constants
	const auto* st = dynamic_cast<formula_strategy<node>*>(won);
	if (!st) return r.with_value(tau::_T());
	// won on regions that keep their quantifiers and give moves, which
	// they do only over atoms that read no constant: won for every value
	if (dynamic_cast<const closed_formula_strategy<node>*>(st))
		return r.with_value(tau::_T());
	if (!st->won_init) return r.with_value(nullptr);
	data_quantifier<node> dq;
	tref q = dq.before_start(st->won_init->get());
	tref condition = q ? dq.eliminate(q) : nullptr;
	r.append(std::move(dq.rep));
	if (condition) LOG_DEBUG << "The values of the constants the game is "
		"won for: " << LOG_FM(condition);
	return r.with_value(condition);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__LTL_ABA_DATA_GAME_TMPL_H__
