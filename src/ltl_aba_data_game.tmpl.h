// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// ltl_aba_data_game.tmpl.h - The synthesis game of the skeleton played on the data

#ifndef __IDNI__TAU__LTL_ABA_DATA_GAME_TMPL_H__
#define __IDNI__TAU__LTL_ABA_DATA_GAME_TMPL_H__

#include "union_find.h"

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
// The system wins when the steps
// before step 0, each played like any other step, can reach the initial
// vertex's region (data_quantifier::reached_before_start).
//
// When every stream takes a code (a two-element type, a type read only
// through equalities or complements, one with few elements, a modular
// type, a dense order, the classes of the constants it is read against, or
// sets, see code_window, class_code and set_codes), a region is a BDD over the codes
// of the window's values (code_regions); otherwise it is a formula whose
// quantifiers
// the normalizer eliminates (formula_regions), and one it leaves standing
// makes the game undecided.
//
// No fixpoint of the game has a cap on its rounds: only the limits of the
// command end one early. Every fixpoint ends. A round of an attractor adds
// to a region only what is not empty, decided on the values (an undecided
// emptiness fails the regions), never read off the text of the formulas,
// so the rounds that do not end it grow a region as a set. A region is a
// set of valuations of the window and of the uninterpreted constants that
// the formula's constants define, and there are finitely many such sets: a
// bitvector type is finite; sbf, tau, qint and hsb are atomless Boolean
// algebras, where such a set is a Boolean combination of equations p = 0,
// p a Boolean polynomial in the window's values whose coefficients lie in
// the finite algebra the constants generate (eliminating a quantifier
// writes no coefficient outside it); qlt is a dense order without
// operations, where such a set is a union of order types of the values
// among the constants. Atoms mix types only through casts between
// bitvector widths, which are finite. So a strictly growing chain of
// regions is finite, though it can be long: an input that can be lowered
// by one at every step makes a region grow by one value per round. Only
// nlang, whose oracle need not answer as one algebra, has no such bound.

enum class data_game_verdict { realizable, unrealizable, undecided };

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
	const std::vector<std::pair<tref, std::string>>& atoms)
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
			auto cubes = hoa_label::to_dnf(guard);
			if (!cubes)
				return fail(move + " has a label that cannot be read: "
					+ truncate_for_message(guard));
			tref label = tau::_F();
			for (const auto& c : *cubes) {
				tref conj = tau::_T();
				for (const auto& l : c) {
					// a label reads the props of its player only
					if (l.ap >= atom_of.size()
						|| l.ap >= game.controllable.size())
							return fail(move + " has a label that reads "
								"the proposition " + std::to_string(l.ap)
								+ " of the " + std::to_string(
									std::min(atom_of.size(),
										game.controllable.size()))
								+ " it declares");
					if (game.controllable[l.ap] != (side == 1))
						return fail(move + " has a label that reads the "
							"proposition " + std::to_string(l.ap)
							+ ", which the "
							+ (side ? "env" : "sys") + " player owns");
					if (!atom_of[l.ap]) continue;
					conj = tau::build_wff_and(conj, l.pos ? atom_of[l.ap]
						: tau::build_wff_neg(atom_of[l.ap]));
				}
				label = tau::build_wff_or(label, conj);
			}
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

// normalizer.tmpl.h
template <NodeType node>
tref expose_closure_guards(tref fm);

// `f` with each uninterpreted constant it reads bound by a quantifier, ex
// when `exists` and all otherwise. The constants are bound in the order of
// their printed form, each by a variable of its type.
template <NodeType node>
tref close_over_constants(tref f, bool exists) {
	using tau = tree<node>;
	// Renaming the visible occurrences alone would give the game a
	// second choice of the same name. Leave the question undecided if
	// a parameter is still hidden after the case split. In a run's step
	// the hidden ones are labels (map_parameters).
	if (run_values_depth == 0 && reads_constant_in_block<node>(f)) {
		f = expose_closure_guards<node>(f);
		if (reads_constant_in_block<node>(f)) return nullptr;
	}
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

// A closed formula whose variables fall in several groups, decided group
// by group. Each quantifier is pushed into the parts of its own group, so
// the formula becomes a Boolean combination of closed parts of one group
// each, and each part is decided alone: by its owner whatever its
// quantifier prefix (pack_decide_closed) where the owner decides closed
// formulas, by the normalizer otherwise. This needs each atom to read one
// group; a node that reads several and is no Boolean connective or
// quantifier leaves the formula undecided.
template <NodeType node>
struct closed_group_split {
	using tau = tree<node>;
	report& rep;

	// The connective of the wff `f` and its operands, the bound variable
	// and the body of a quantifier; a kind of none of these, nullptr
	// operands, otherwise. Read before any node is built.
	struct node_parts { typename node::type kind; tref a, b; };
	static node_parts parts(tref f) {
		const auto& c = tau::get(f)[0];
		for (auto k : { tau::wff_neg, tau::wff_and, tau::wff_or,
			tau::wff_ex, tau::wff_all })
			if (c.is(k)) return { k, c.first(),
				k == tau::wff_neg ? nullptr : c.second() };
		return { tau::wff, nullptr, nullptr };
	}

	// `f` as a combination by !, && and || of formulas of one group each;
	// nullptr when a node of several groups is none of those or a
	// quantifier.
	tref separate(tref f) {
		check_limits();
		if (one_closed_group<node>(f)) return f;
		const auto [k, a, b] = parts(f);
		if (k == tau::wff_neg) {
			tref s = separate(a);
			return s ? tau::build_wff_neg(s) : nullptr;
		}
		if (k == tau::wff_and || k == tau::wff_or) {
			tref l = separate(a);
			tref r = l ? separate(b) : nullptr;
			if (!r) return nullptr;
			return k == tau::wff_and ? tau::build_wff_and(l, r)
				: tau::build_wff_or(l, r);
		}
		if (k != tau::wff_ex && k != tau::wff_all) return nullptr;
		const bool ex = k == tau::wff_ex;
		tref body = separate(b);
		// all x b is !(ex x !b)
		tref n = body ? nnf(body, !ex) : nullptr;
		tref e = n ? exists(a, n) : nullptr;
		if (!e) return nullptr;
		return ex ? e : tau::build_wff_neg(e);
	}

	// `f`, a result of separate, or its negation with `neg`, with each !
	// on a formula of one group.
	tref nnf(tref f, bool neg) {
		if (one_closed_group<node>(f)) return neg ? tau::build_wff_neg(f) : f;
		const auto [k, a, b] = parts(f);
		if (k == tau::wff_neg) return nnf(a, !neg);
		if (k != tau::wff_and && k != tau::wff_or) return nullptr;
		tref l = nnf(a, neg);
		tref r = l ? nnf(b, neg) : nullptr;
		if (!r) return nullptr;
		return (k == tau::wff_and) != neg ? tau::build_wff_and(l, r)
			: tau::build_wff_or(l, r);
	}

	static bool mentions(tref f, tref x) {
		return tau::get(f).find_top([&](tref n) {
			return tau::subtree_equals(n, x); }) != nullptr;
	}

	// The conjuncts of `f` down to formulas of one group.
	static void conjuncts(tref f, trefs& out) {
		const auto [k, a, b] = parts(f);
		if (k == tau::wff_and && !one_closed_group<node>(f)) {
			conjuncts(a, out);
			conjuncts(b, out);
		} else out.push_back(f);
	}

	// ex x f, for `f` a result of nnf: x bound in the formulas of one
	// group that read it, over the disjuncts that tell them apart.
	tref exists(tref x, tref f) {
		check_limits();
		if (!mentions(f, x)) return f;
		if (one_closed_group<node>(f)) return tau::build_wff_ex(x, f, false);
		const auto [k, a, b] = parts(f);
		if (k == tau::wff_or) {
			tref l = exists(x, a);
			tref r = l ? exists(x, b) : nullptr;
			return r ? tau::build_wff_or(l, r) : nullptr;
		}
		if (k != tau::wff_and) return nullptr;
		trefs all, reads, rest;
		conjuncts(f, all);
		tref mixed = nullptr;
		for (tref c : all) {
			if (!mentions(c, x)) rest.push_back(c);
			else if (!mixed && !one_closed_group<node>(c)) mixed = c;
			else reads.push_back(c);
		}
		tref out = nullptr;
		if (!mixed) out = tau::build_wff_ex(x, tau::build_wff_and(reads),
			false);
		else {
			// ex x (m && (d1 || d2)) is ex x (m && d1) || ex x (m && d2)
			const auto [dk, d1, d2] = parts(mixed);
			if (dk != tau::wff_or) return nullptr;
			tref m = tau::build_wff_and(reads);
			tref l = exists(x, tau::build_wff_and(m, d1));
			tref r = l ? exists(x, tau::build_wff_and(m, d2)) : nullptr;
			if (!r) return nullptr;
			out = tau::build_wff_or(l, r);
		}
		return tau::build_wff_and(out, tau::build_wff_and(rest));
	}

	// The truth of a closed formula of one group.
	std::optional<bool> decide_part(tref f) {
		const auto& t = tau::get(f);
		if (t.equals_T()) return true;
		if (t.equals_F()) return false;
		if (!t.get_free_vars().empty()) return std::nullopt;
		report why;
		const auto vars = t.select_top(is<node, tau::variable>);
		if (!vars.empty()) {
			const size_t tid = find_ba_type<node>(vars.front());
			if (pack_type_decides_closed<node>(tid)) {
				auto v = pack_decide_closed<node>(tid, f);
				if (v.has_value() && v.value()) return v.value();
				// The cause of a failed decision (a refusal, a
				// translation error) is reported unless the normalizer
				// decides the part instead.
				if (!v.has_value()) why = std::move(v).report();
				if (t.find_top(is_quantifier<node>)) {
					rep.append(std::move(why));
					return std::nullopt;
				}
			}
		}
		auto n = normalize_non_temp<node>(f);
		std::optional<bool> out;
		if (n.has_value() && n.value()) {
			if (tau::get(n.value()).equals_T()) out = true;
			else if (tau::get(n.value()).equals_F()) out = false;
		}
		if (!out) rep.append(std::move(why));
		rep.append(std::move(n).report());
		return out;
	}

	// The truth of `f`, a closed result of separate.
	std::optional<bool> eval(tref f) {
		check_limits();
		if (one_closed_group<node>(f)) return decide_part(f);
		const auto [k, a, b] = parts(f);
		if (k == tau::wff_neg) {
			auto v = eval(a);
			if (!v) return std::nullopt;
			return !*v;
		}
		if (k != tau::wff_and && k != tau::wff_or) return std::nullopt;
		// a side that decides the connective alone decides it
		const bool conj = k == tau::wff_and;
		const auto l = eval(a);
		if (l == std::optional<bool>{ !conj }) return !conj;
		const auto r = eval(b);
		if (r == std::optional<bool>{ !conj }) return !conj;
		if (!l || !r) return std::nullopt;
		return conj;
	}
};

// The truth of the closed formula `q` decided group by group
// (closed_group_split); nullopt when undecided.
template <NodeType node>
static std::optional<bool> decide_closed_by_groups(tref q, report& rep) {
	closed_group_split<node> s{ rep };
	tref f = s.separate(q);
	if (!f) return std::nullopt;
	return s.eval(f);
}

// The comparisons `v[t] < v[t-1]` and `v[t] > v[t-1]` of the streams v of a
// wide modular type that an atom of @p labels reads at two steps: a quantity
// that a play may only lower or only raise, and so not for ever
// (data_game_solver::attractor).
template <NodeType node>
trefs falling_comparisons(const trefs& labels) {
	using tau = tree<node>;
	std::map<std::string, std::pair<tref, std::set<int_t>>> read;
	subtree_set<node> seen;
	for (tref l : labels)
		for (tref c : tau::get(l).select_top(is_aba_comparison<node>)) {
			if (!seen.insert(c).second) continue;
			std::map<std::string, std::set<int_t>> steps;
			for (tref v : tau::get(c).select_top(is_child<node, tau::io_var>))
				if (!is_io_initial<node>(v)
					&& pack_modular_width<node>(find_ba_type<node>(v)) > 4)
				{
					const std::string name = get_var_name<node>(v);
					steps[name].insert(get_io_var_shift<node>(v));
					read[name].first = v;
				}
			for (const auto& [name, at] : steps)
				if (at.size() > 1) read[name].second.insert(at.begin(),
					at.end());
		}
	trefs out;
	for (const auto& [name, x] : read) {
		const auto& [v, at] = x;
		if (at.empty()) continue;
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
// and group by group (closed_group_split) when it reads others. An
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
		bool one() const { return asked == shown; }
		bool operator==(const region& x) const {
			return asked == x.asked; }
		bool operator<(const region& x) const { return asked < x.asked; }
	};
	using arena = data_arena<node>;
	const arena& a;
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
	// The nodes the largest term of an edge may have with the values put in,
	// each use of a shared term counted: a value read twice doubles with each
	// pass. Past it the next value is bound.
	static constexpr size_t most_term_nodes = 4096;
	// With `closed_type`, once reached() has read a region that reads
	// uninterpreted constants: the condition on them under which the steps
	// before step 0 reach it, a formula over the constants alone.
	tref won_for = nullptr;
	// The regions count their own work for a turn (solve_data_game_once):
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

	// `f` with its quantifiers eliminated, cached in `normal`; `f` itself
	// with `closed_type`. `F` once the regions failed, and `F`, failing
	// them, when the elimination fails.
	tref norm(tref f) {
		if (failed) return tau::_F();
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

	// `var`, a stream read at the current step, bound in `body` under a
	// fresh name: a region that keeps its quantifiers is read one step
	// later by the predecessor, which moves every stream it names, and a
	// bound one must stay where it is.
	tref bind(tref var, tref body, bool exists) {
		tref fresh = tau::build_variable(find_ba_type<node>(var));
		body = rewriter::replace<node>(body,
			subtree_map<node, tref>{ { var, fresh } });
		return exists ? tau::build_wff_ex(fresh, body, false)
			: tau::build_wff_all(fresh, body, false);
	}

	// The truth of the closed formula `q`, when decided: by the owner of
	// `closed_type` whole, or group by group when it reads another group.
	// The cause of a failed decision (a refusal, a translation error) goes
	// to `rep`, so the regions it fails report it rather than an undecided
	// game.
	std::optional<bool> decide(tref q) {
		if (!q) return std::nullopt;
		const auto& t = tau::get(q);
		if (t.equals_T()) return true;
		if (t.equals_F()) return false;
		std::optional<closed_group> g;
		if (one_closed_group<node>(q, &g)
			&& (!g || *g == closed_group_of<node>(*closed_type)))
		{
			if (quick_left && !*quick_left) return std::nullopt;
			if (quick_left) --*quick_left;
			auto v = pack_decide_closed<node>(*closed_type, q, quick_left
				? closed_decision::quick : closed_decision::plain);
			if (v.has_value()) return v.value();
			rep.append(std::move(v).report());
			return std::nullopt;
		}
		return decide_closed_by_groups<node>(q, rep);
	}
	// `op` on both texts of its regions, once where they are one.
	template <typename Op>
	region both(const region& x, const region& y, Op&& op) {
		tref asked = op(x.asked, y.asked);
		return { asked, x.one() && y.one() ? asked : op(x.shown, y.shown) };
	}

	// The region operations data_game_solver calls: every position, none,
	// intersection, union and difference, each result normalized.
	region top() { return { tau::_T(), tau::_T() }; }
	region bottom() { return { tau::_F(), tau::_F() }; }
	region conj(const region& a, const region& b) {
		return both(a, b, [this](tref x, tref y) -> tref {
			if (tau::get(x).equals_T() || tau::subtree_equals(x, y))
				return y;
			if (tau::get(y).equals_T()) return x;
			return norm(tau::build_wff_and(x, y));
		});
	}
	region disj(const region& a, const region& b) {
		return both(a, b, [this](tref x, tref y) -> tref {
			if (tau::get(x).equals_F() || tau::subtree_equals(x, y))
				return y;
			if (tau::get(y).equals_F()) return x;
			return norm(tau::build_wff_or(x, y));
		});
	}
	region minus(const region& a, const region& b) {
		return both(a, b, [this](tref x, tref y) {
			return norm(tau::build_wff_and(x, tau::build_wff_neg(y))); });
	}

	// Whether region `f` holds no position. An undecided check fails the
	// regions and answers true.
	bool empty(const region& x) {
		const tref f = x.asked;
		const auto& t = tau::get(f);
		if (t.equals_F()) return true;
		if (t.equals_T()) return false;
		check_limits();
		if (closed_type) {
			if (auto it = no_position.find(f); it != no_position.end())
				return it->second;
			tref q = close_over_constants<node>(f, true);
			if (!q) { failed = true; return true; }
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
		// the condition won_for is shown
		const tref f = reads_constant<node>(x.asked) ? x.shown : x.asked;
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
		if (!reads_constant<node>(q) && !reads_constant_in_block<node>(q))
			return decide(q);
		// The streams before step 0 are bound in q; under fresh names the
		// condition reads no stream.
		subtree_map<node, tref> fresh;
		for (tref v : tau::get(q).select_top(is_child<node, tau::io_var>))
			if (!fresh.contains(v)) fresh.emplace(v,
				tau::build_variable(find_ba_type<node>(v)));
		won_for = rewriter::replace<node>(q, fresh);
		return decide(close_over_constants<node>(q, true));
	}
	// The positions from which the chooser of vertex `i` takes edge `j`
	// into `Y`.
	// With `C` too, those from which it leads into `C` where the step meets
	// `falls`.
	region move(size_t i, size_t j, const std::vector<region>& Y) {
		return move(i, j, Y, nullptr, bottom());
	}
	region move(size_t i, size_t j, const std::vector<region>& Y,
		const std::vector<region>* C, const region& falls)
	{
		const auto& e = a.v[i].edges[j];
		auto of = [&](tref region::* text) {
			tref to = Y[e.dst].*text;
			if (e.shift) to = shift_io_vars<node>(to, 1);
			if (C) to = tau::build_wff_or(to,
				falling_into(e, *C, falls, text));
			return norm(tau::build_wff_and(e.label, to));
		};
		tref asked = of(&region::asked);
		return { asked, Y[e.dst].one()
			&& (!C || ((*C)[e.dst].one() && falls.one()))
				? asked : of(&region::shown) };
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
		post_order<node>(f).search(count);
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
	tref falling_into(const auto& e, const std::vector<region>& C,
		const region& falls, tref region::* text)
	{
		// no quantity falls where no step is taken any more
		if (!e.shift) return a.rests(e.dst) ? tau::_F() : C[e.dst].*text;
		return tau::build_wff_and(falls.*text,
			shift_io_vars<node>(C[e.dst].*text, 1));
	}
	// What a step may meet that no play meets for ever (falling_comparisons).
	std::vector<region> falling() {
		trefs labels;
		for (const auto& x : a.v) for (const auto& e : x.edges)
			labels.push_back(e.label);
		std::vector<region> found;
		for (tref f : falling_comparisons<node>(labels))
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
			if (e.shift) tgt = shift_io_vars<node>(tgt, 1);
			if (C) tgt = tau::build_wff_or(tgt,
				falling_into(e, *C, falls, text));
			tref step = along(e.label, tgt,
				fixed ? picks(e.label) : trefs{}, mine);
			body = mine ? tau::build_wff_or(body, step)
				: tau::build_wff_and(body, step);
		}
		bool first = true;
		for (tref var : picks(body)) {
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
		const std::vector<region>& G)
	{
		return pre(p, i, Y, G, nullptr, bottom());
	}
	region pre(int p, size_t i, const std::vector<region>& Y,
		const std::vector<region>& G, const std::vector<region>* C,
		const region& falls)
	{
		if (!closed_type) {
			tref f = pre_text(p, i, Y, G, &region::shown, false, C, falls);
			return { f, f };
		}
		return { pre_text(p, i, Y, G, &region::asked, true, C, falls),
			pre_text(p, i, Y, G, &region::shown, false, C, falls) };
	}
};

// The window of code_regions. A stream of a two-element type takes one bit;
// a stream of another type read only through equalities with its own type,
// 0 and 1 takes a code of `width` bits, code 0 standing for 0, code 1 for
// 1 and every other code for a value distinct from both and from the other
// codes. Only equalities read the values, so a history counts only through
// which of its values are equal (its equality type); the codes realize
// every such type of a window, and so does the type when it has as many
// elements as a window has values plus 0 and 1 (make_code_window checks
// it), which makes the game on the codes the game on the data.
//
// A stream also compared with the complement of another (x = y') takes an
// orbit code instead: in a Boolean algebra no value is its own complement,
// so the values fall into pairs {v, v'}, {0, 1} among them. The code is the
// pair (bits 0 .. width-2, pair 0 for {0, 1}) and which of the two it is
// (the last bit, 1 for 1 and for the complement of the value first met).
// Equalities and complements read the values only through these pairs, and
// the type realizes every such pattern of a window when it has as many
// values, none equal to another or to its complement, as the window holds
// (make_code_window checks it).
//
// A stream of a type with few elements (at most 16, a power of two) read
// in any other way takes a value code: code c is the c-th element,
// values[c], element 0 being 0. The code then is the value, and each
// comparison is tabulated over the values of its streams.
//
// A stream of a type none of these codes fits, which every comparison
// reads alone, at one step back, against constants, takes a class code:
// the comparisons read a value only through which of them it satisfies,
// so code c stands for one satisfiable valuation of them, classes[c], and
// every value lies in exactly one class. The codes past the classes
// repeat them up to a power of two (class_of). A comparison is then true
// on the codes of the classes it holds in, and an output takes any value
// of its class (class_code).
//
// The points of a type that only equality compares
// (pack_type_is_equality_only) have no complement and no value apart from
// the others but the ones the comparisons name: such a type gets a code per
// named point, 0 and 1 for the points its typed 0 and 1 name, the constants
// after them (code_window::named), and the values no comparison names take
// the codes after these.
//
// A stream of an arithmetic type (pack_type_has_arith_ops) whose values are
// the integers below 2^n (pack_modular_width), with no widening active, takes
// its n bits as its code, and a comparison over such streams becomes a circuit
// on the bits (code_regions::blast): the code is the value.
//
// A stream of a dense linear order without endpoints (pack_type_is_dense_
// order) read through order comparisons takes no bits of its own. What the
// comparisons read of a window is its order type: how its values and the
// constants of the atoms compare, and every order type of such a window is
// realized by the order, and any two windows of one order type are carried
// onto each other by an automorphism fixing the constants. So a window is
// coded by one relation per pair of points (a slot of a stream at a step
// back, or a constant): two variables, `lt` (the first point is below the
// second) and `eq`, read only when `lt` is not set; neither means above. An
// assignment that is no weak order codes no window; from a window every move
// leads to a window (quantify_slots), so the positions that are none form a
// part of the game no play enters.
//
// A comparison ties the streams it reads, and streams tied to a common one
// form a group. A region is a Boolean combination of conditions that read one
// group each: the labels are, and neither a step back nor a quantifier over a
// value of one group brings two groups together. So the variables go group by
// group, and points of two groups have no relation: what a region tells of n
// groups then adds up in the BDD. With one layout for all streams "each of n
// streams changes" remembers in every layer which of them already did, 2^n
// nodes, and one order of all values is a choice among more than n! orders.
// Two groups that many conditions read together multiply instead: a region
// remembers what they read of the first before it reads the second.
//
// In a group the same bit of every value sits in one layer (var), so an
// equality of two values stays small in the BDD, and the steps of one stream
// sit side by side in it.
// "Every output keeps its value", o_i[t] = o_i[t-1] for n outputs, then has
// about 3 n nodes; with all streams of one step before those of the next it has
// 2^n. The unknown bits of a move are those of step t alone, in the order of the
// streams, so the values a move takes (settle) do not depend on where the steps
// before stand. The relations follow the bits, those of a group side by side,
// ordered by the step of their more recent point first. Reading a
// region of the next step at the current one renames each variable to the
// same bit, or the same relation, one step closer (shift).
//
// A comparison may also read uninterpreted constants, which have one value
// for the whole play, chosen before it. A class C(u, p), u the stream's
// value and p the constants, then exists exactly for the constants that
// satisfy its condition E(p) = ex u C(u, p). A class whose condition is
// neither T nor F gets a rigid variable of the BDD that stands for it: no
// step shifts it and no move quantifies it. A move to such a class needs
// the variable when its chooser wins by it (ex code: E && successor) and
// assumes it otherwise (all code: E -> successor). A comparison of the
// constants alone (`<:x> = {a}`) is rigid the same way and is the variable
// of its own condition, and a constant that a comparison over modular
// streams reads is its bits, bit i the condition (c & 2^i) = 2^i, which
// the circuits read. The region the steps before step 0 reach from the
// initial vertex is then a BDD over these variables alone, and with each
// read as its condition it is W(p), the condition on the constants the
// game is won for: the game is won when some p satisfies W
// (solve_data_game_once). The variables of the conditions follow the
// relations, and the shift leaves each as it is. A comparison that reads
// a constant together with another stream or another step of its stream
// gives no class code: such a game is left to the formula regions.
//
// A quantifier over the values of a modular type inside an atom
// (`ex x (o1[t] * x = {3})`) reads as any operation on bits does: the bits of its
// variable are variables of the BDD too, side by side with those of the streams
// of its atom, and the diagram of its scope is quantified over them
// (code_regions::quantified). So such an atom is one more function of the codes,
// for the verdict, a run and a machine alike, and no elimination and no solver
// is asked. No region reads the bits of a bound variable, and two quantifiers of
// one variable share them, in one group, as the inner one has taken them out
// before the outer one is read. A quantifier over a type that takes no bits
// leaves its atom one comparison whole, of which a class code can tell the values
// apart (is_data_letter).
//
// Streams of an atomless Boolean algebra that some comparison reads through
// `&`, `|`, `'` or a constant beside other values (`o1[t] = o1[t-1] | i1[t]`)
// take no bits of their own either: with the streams that comparisons relate
// them to they are one group of sets, read through the cells of their Venn
// diagram, one variable a cell (set_cells). The groups follow the relations.
struct code_window {
	struct stream {
		std::string name;
		bool input = false;
		bool two = false;       // a two-element type, one bit
		bool orbit = false;     // an orbit code, see above
		uint8_t comparisons = 0; // equalities on this output at t, up to two
		std::vector<htref> values;   // a value code: the elements
		size_t modular = 0;     // the width of a modular type, see above
		bool order = false;     // read through the order relations
		// a class code, see above: the comparisons that read the stream,
		// over class_var; per code, its class, which comparisons hold in
		// it and the first code of the same class
		htref class_var;
		std::vector<htref> shapes, classes;
		std::vector<std::vector<bool>> holds;
		std::vector<size_t> class_of;
		// per class of a class code over comparisons that read uninterpreted
		// constants, its condition in code_window::conditions; SIZE_MAX
		// for a class some value lies in whatever the constants are
		std::vector<size_t> condition;
		size_t width = 1;
		size_t tid = 0;
		size_t reach = 0;       // the deepest step back it is read at
		size_t set = SIZE_MAX;  // its group in code_window::sets
		// the first stream of its group (see above), and where the bits of
		// its values are (code_window::var): the first variable of the group,
		// the variables of one of its layers, its layers, and per step back
		// the place in a layer
		size_t group = 0;
		uint32_t base = 0, across = 0, layers = 0;
		std::vector<uint32_t> places;
		// whether the stream's values are the codes themselves
		bool finite() const {
			return two || !values.empty() || modular || !classes.empty();
		}
		// the distinct classes of a class code
		size_t class_count() const {
			size_t n = 0;
			for (size_t c = 0; c < class_of.size(); ++c)
				if (class_of[c] == c) ++n;
			return n;
		}
		// whether a class of the code exists only for some values of the
		// constants (class_code)
		bool conditioned() const {
			return std::ranges::any_of(condition,
				[](size_t i) { return i != SIZE_MAX; });
		}
		// `f` with class_var read as the value or variable `x`
		template <NodeType node>
		tref at(tref f, tref x) const {
			subtree_map<node, tref> m;
			m.emplace(tree<node>::trim(class_var->get()),
				tree<node>::trim(x));
			return rewriter::replace<node>(f, m);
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
	// above: its bits stand in the layers of the group of `stream`, a stream
	// its atom reads.
	struct bound_value {
		htref var;
		size_t width = 0, stream = 0;
		uint32_t base = 0, across = 0, layers = 0, column = 0;
	};
	std::vector<stream> streams;
	std::vector<bound_value> bound;
	std::vector<set_group> sets;
	std::map<std::string, size_t> index;
	// per equality-only type, the points of codes 0, 1, 2, ..., the ones
	// the atoms name after the first two and in the type's order
	std::map<size_t, std::vector<htref>> named;
	// The types and those of their constants 0 and 1 that an equality of the atoms
	// names. The others are values like any other to the game.
	std::set<std::pair<size_t, size_t>> compared;
	size_t depth = 0;
	// Per group of streams, by its first one, the greatest number that divides the
	// distance of any two steps some atom reads together. With o1[t], o1[t-24] and
	// o1[t-48] that is 24: the steps of a day are 24 chains of their own, and each
	// stands together (layout).
	std::map<size_t, size_t> apart;
	// Whether the bit layers go from the highest bit to the lowest: the sum
	// of two floating-point values is small only when their exponents, the
	// high bits, are known before the digits they line up.
	bool highest_first = false;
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

	// The number of codes of type `tid`, no orbit codes, that stand for one
	// value each.
	size_t named_count(size_t tid) const {
		auto it = named.find(tid);
		return it == named.end() ? 2 : it->second.size();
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
		if (it != named.end())
			for (size_t c = 0; c < it->second.size(); ++c)
				if (tree<node>::subtree_equals(it->second[c]->get(), x))
					return (int)c;
		return std::nullopt;
	}

	// Ties the streams `ss`: their groups become one, named by its first
	// stream.
	void tie(const std::vector<size_t>& ss) {
		for (size_t s : ss) {
			const size_t a = streams[s].group, b = streams[ss[0]].group;
			for (auto& x : streams)
				if (x.group == a || x.group == b) x.group = std::min(a, b);
		}
	}
	// The variable of bit b of stream s at step t-k.
	uint32_t var(size_t s, size_t k, size_t b) const {
		const auto& x = streams[s];
		const size_t layer = highest_first ? x.layers - 1 - b : b;
		return (uint32_t)(x.base + layer * x.across + x.places[k]);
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
	uint32_t bound_var(size_t i, size_t b) const {
		const auto& x = bound[i];
		return (uint32_t)(x.base + (highest_first ? x.layers - 1 - b : b)
			* x.across + x.column);
	}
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
	// The number vars() has once layout() has placed them, counted before it
	// on 64 bits.
	uint64_t var_count() const {
		std::map<size_t, std::pair<uint64_t, uint64_t>> groups;
		for (const auto& x : streams) {
			auto& [layers, across] = groups[x.group];
			layers = std::max(layers, uint64_t{ x.width });
			across += depth + 1;
		}
		for (const auto& x : bound) {
			auto& [layers, across] = groups[streams[x.stream].group];
			layers = std::max(layers, uint64_t{ x.width });
			++across;
		}
		uint64_t n = cell_count() + conditions.size();
		for (const auto& [_, g] : groups) n += g.first * g.second;
		for (size_t p = 0; p < points.size(); ++p)
			for (size_t q = p + 1; q < points.size(); ++q)
				if (in_one_group(p, q)) n += 2;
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
	// With @p one_row the groups of one bit a value stand in one layer together, in
	// the order of the streams: `i2 = 1 -> o2 = o1`, `i3 = 1 -> o3 = o2`, ... then
	// takes a few nodes for each rule. With the inputs, each a group of its own,
	// behind all outputs a region remembers which outputs are equal, 2^n nodes.
	void layout(bool one_row = false) {
		slot_of.clear();
		// per stream, the first one of those it is laid out with
		std::vector<size_t> with(streams.size());
		size_t row = SIZE_MAX;
		for (size_t s = 0; s < streams.size(); ++s) {
			const size_t g = streams[s].group;
			const bool one_bit = one_row && apart[g] <= 1
				&& std::ranges::all_of(streams, [&](const stream& x) {
					return x.group != g || x.width == 1; })
				&& std::ranges::none_of(bound, [&](const auto& x) {
					return streams[x.stream].group == g; });
			with[s] = !one_bit ? g : row = std::min(row, s);
		}
		for (size_t g = 0; g < streams.size(); ++g) {
			if (with[g] != g) continue;
			std::vector<size_t> members;
			size_t layers = 0;
			for (size_t s = g; s < streams.size(); ++s)
				if (with[s] == g) {
					members.push_back(s);
					layers = std::max(layers, streams[s].width);
				}
			std::vector<size_t> within;
			for (size_t i = 0; i < bound.size(); ++i)
				if (streams[bound[i].stream].group == g) {
					within.push_back(i);
					layers = std::max(layers, bound[i].width);
				}
			const size_t steps = members.size() * (depth + 1);
			const uint32_t base = code_vars();
			for (size_t s : members) {
				auto& x = streams[s];
				x.base = base;
				x.across = (uint32_t)(steps + within.size());
				x.layers = (uint32_t)layers;
				x.places.assign(depth + 1, 0);
			}
			const size_t chains = std::max<size_t>(1, apart[g]);
			std::vector<std::pair<size_t, size_t>> layer;
			for (size_t first = 0; first < chains; ++first)
				for (size_t s : members)
					for (size_t k = first; k <= depth; k += chains)
						streams[s].places[k] = (uint32_t)layer.size(),
							layer.emplace_back(s, k);
			for (size_t i = 0; i < within.size(); ++i) {
				auto& x = bound[within[i]];
				x.base = base;
				x.across = (uint32_t)(steps + within.size());
				x.layers = (uint32_t)layers;
				x.column = (uint32_t)(steps + i);
			}
			layer.insert(layer.end(), within.size(), { SIZE_MAX, 0 });
			for (size_t l = 0; l < layers; ++l)
				slot_of.insert(slot_of.end(), layer.begin(), layer.end());
		}
		// a pair is oriented by (step back, stream) of its points, a slot
		// before a constant; the key orders the relations so that moving
		// both points one step changes only the second component. The
		// relations to one constant sit side by side, the lowest constant
		// first, as the bits of one layer do
		using key = std::tuple<size_t, size_t, int, size_t, size_t, size_t>;
		std::vector<std::pair<key, std::pair<size_t, size_t>>> pairs;
		auto before = [&](size_t p, size_t q) {
			const auto& a = points[p];
			const auto& b = points[q];
			return std::pair{ a.k, a.s } < std::pair{ b.k, b.s };
		};
		// per constant, how many constants are below it
		std::vector<size_t> below(points.size(), 0);
		for (const auto& [pq, c] : fixed) if (c < 0) ++below[pq.second];
		for (size_t p = 0; p < points.size(); ++p)
			for (size_t q = 0; q < points.size(); ++q) {
				const auto& a = points[p];
				const auto& b = points[q];
				if (!a.slot() || !in_one_group(p, q)) continue;
				const size_t g = streams[a.s].group;
				if (b.slot()) {
					if (!before(p, q)) continue;
					pairs.push_back({ key{ g, a.k, 1, b.k - a.k, a.s, b.s },
						{ p, q } });
				} else pairs.push_back({ key{ g, a.k, 0, below[q], a.s, q },
					{ p, q } });
			}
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
/// False when it is not decided that no two constants are equal.
template <NodeType node>
bool number_values(code_window& w, size_t tid, const trefs& read,
	report& rep)
{
	using tau = tree<node>;
	trefs values{ build_bf_f_type<node>(tid), build_bf_t_type<node>(tid) };
	for (tref cmp : read) for (tref c : tau::get(cmp).select_top(is_set_constant<node>)) {
		if (std::ranges::any_of(values, [&](tref x) {
			return tau::subtree_equals(x, c); })) continue;
		for (tref x : values) {
			auto same = normalize_non_temp<node>(tau::build_bf_eq(x, c));
			const bool other = same.has_value() && same.value()
				&& tau::get(same.value()).equals_F();
			rep.append(std::move(same).report());
			if (!other) return false;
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
		auto none = normalize_non_temp<node>(tau::build_bf_eq_0(inside));
		const bool known = none.has_value() && none.value();
		const bool yes = known && tau::get(none.value()).equals_T(),
			no = known && tau::get(none.value()).equals_F();
		rep.append(std::move(none).report());
		if (!yes && !no) return std::nullopt;
		return yes ? nullptr : inside;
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
	const std::vector<std::pair<tref, std::string>>& atoms, report& rep,
	bool preferred)
{
	using tau = tree<node>;
	if (!pack_type_is_atomless<node>(tid)) return false;
	std::vector<size_t> group(w.streams.size());
	std::iota(group.begin(), group.end(), size_t{ 0 });
	auto root = [&](size_t s) {
		while (group[s] != s) s = group[s];
		return s;
	};
	auto stream_of = [&](tref v) {
		return w.index.at(get_var_name<node>(v)); };
	std::vector<std::pair<size_t, tref>> read;   // a stream, a comparison
	std::set<size_t> as_sets;
	for (auto& [atom, _] : atoms)
		for (tref c : tau::get(atom).select_all(is_aba_comparison<node>)) {
			auto vars = tau::get(c).select_top(is_child<node, tau::io_var>);
			if (vars.empty() || w.streams[stream_of(vars[0])].tid != tid)
				continue;
			const size_t s = stream_of(vars[0]);
			for (tref v : vars) group[root(stream_of(v))] = root(s);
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
	for (size_t s : as_sets) roots.insert(root(s));
	for (size_t at : roots) {
		code_window::set_group g;
		auto& n = g.cells.values;
		auto add = [&](bool now, bool input) {
			for (size_t s = 0; s < w.streams.size(); ++s) {
				const auto& x = w.streams[s];
				if (x.tid != tid || root(s) != at) continue;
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
		for (auto& [s, c] : read) if (root(s) == at) own.push_back(c);
		if (!set_constants<node>(g, own, tid,
			preferred ? max_set_values : max_set_values_again, rep))
				return false;
		for (size_t& x : n) x += g.constants;
		for (auto& [s, k] : g.slots) w.streams[s].set = w.sets.size();
		w.sets.push_back(std::move(g));
	}
	return !roots.empty();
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
		auto sat = is_non_temp_nso_satisfiable<node>(f);
		bool decided = sat.has_value();
		bool value = decided && !sat.value();
		rep.append(std::move(sat).report());
		return value;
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
	auto sat = is_non_temp_nso_satisfiable<node>(all);
	bool decided = sat.has_value();
	bool value = decided && sat.value();
	rep.append(std::move(sat).report());
	return value;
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
		auto sat = is_non_temp_nso_satisfiable<node>(f);
		if (!sat.has_value()) undecided = true;
		bool value = sat.has_value() && !sat.value();
		rep.append(std::move(sat).report());
		return value;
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

// The bounds below, and those of the table (data_game_bdd_caps), hold for
// the first window of a game, the one tried before the formula regions:
// they choose which route is tried first and never end a game. When the
// formula regions leave the game open, or none follow, the codes are built
// again on a window without them (`preferred` unset in make_code_window and
// class_code), and only the limits of the command end those codes
// (solve_data_game_once).

// The widest modular type whose streams take their bits as codes in the
// first window. A wider one takes a class code there when its comparisons
// allow one; the window built again gives the bits of a modular type of at
// most max_code_width bits to its streams when they take no class code.
inline constexpr size_t max_blasted_width = 16;

// The widest modular type whose values are codes at all: a code is read as
// a size_t (code_strategy), and an algebra gives the value of a modular
// constant as 64 bits (pack_modular_value). A wider type takes class codes,
// or its game is left to the formula regions.
inline constexpr size_t max_code_width =
	std::min<size_t>(64, std::numeric_limits<size_t>::digits);

// The widest modular type a constant of which is read bit by bit in the
// first window, each bit a condition of the code game. The conditions come
// after every code and relation variable of the BDD, so a comparison of a
// stream with such a constant grows with 2 to the width: over bv[12] or
// bv[16] a game took some 50 times as long as without. A wider constant
// makes the first window decline, and the formula regions decide the game,
// or the window built again.
inline constexpr size_t max_constant_bits = 8;

// The most comparisons a class code tells apart in the first window: 2^4
// valuations.
inline constexpr size_t max_class_shapes = 4;

// The most variables of the BDD of the first window.
inline constexpr size_t max_window_vars = 1024;

// The truth of `q`, a formula without free variables, streams or
// constants: the normalizer's T or F, or else the closed decision of the
// owner of its variables when they fall in one group (closed_group_of)
// whose owner decides such formulas, or else its decision group by group
// when they fall in several; nullopt when none decides it.
template <NodeType node>
static std::optional<bool> decide_closed_formula(tref q, report& rep) {
	using tau = tree<node>;
	if (!q) return std::nullopt;
	auto n = normalize_non_temp<node>(q);
	tref out = n.has_value() ? n.value() : nullptr;
	rep.append(std::move(n).report());
	if (out && tau::get(out).equals_T()) return true;
	if (out && tau::get(out).equals_F()) return false;
	if (!one_closed_group<node>(q))
		return decide_closed_by_groups<node>(q, rep);
	const auto vars = tau::get(q).select_top(is<node, tau::variable>);
	if (vars.empty()) return std::nullopt;
	const size_t tid = find_ba_type<node>(vars.front());
	if (!pack_type_decides_closed<node>(tid)) return std::nullopt;
	// the cause of a failed decision goes to `rep` for the caller to report
	auto v = pack_decide_closed<node>(tid, q);
	if (v.has_value()) return v.value();
	rep.append(std::move(v).report());
	return std::nullopt;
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
	if (!n.has_value() || !n.value()) {
		rep.append(std::move(n).report());
		return std::nullopt;
	}
	tref e = n.value();
	rep.append(std::move(n).report());
	const auto& t = tau::get(e);
	if (t.equals_T() || t.equals_F()) return e;
	// a condition that every value of the constants meets needs no
	// variable; an undecided check keeps it, which costs only a variable
	if (decide_closed_formula<node>(close_over_constants<node>(e, false), rep)
		== std::optional<bool>{ true }) return tau::_T();
	return e;
}

// Gives stream `s` of `w` a class code over the comparisons of `atoms`
// that read it, a quantifier in an atom one of them whole (is_data_letter);
// false when one also reads another stream or another step
// back, when the solver leaves a valuation open, or, in the first window
// (`preferred`), when more than max_class_shapes distinct comparisons read
// it. A comparison may read uninterpreted constants: a class is then a
// valuation that some value of the constants and of the stream satisfies,
// and one that exists only for some values of the constants gets a
// condition in `w` (see the codes above); false when the normalizer fails
// on one.
template <NodeType node>
bool class_code(code_window& w, size_t s,
	const std::vector<std::pair<tref, std::string>>& atoms, report& rep,
	bool preferred)
{
	using tau = tree<node>;
	auto& x = w.streams[s];
	tref ph = build_out_var_at_t<node>(build_var_name<node>("o__class"),
		x.tid);
	trefs shapes;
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
			subtree_map<node, tref> m;
			m.emplace(slot, tau::trim(ph));
			tref shape = rewriter::replace<node>(c, m);
			if (std::none_of(shapes.begin(), shapes.end(), [&](tref y) {
				return tau::subtree_equals(y, shape); }))
					shapes.push_back(shape);
			if (preferred && shapes.size() > max_class_shapes) return false;
		}
	// A class is a valuation some value satisfies, asked with the constants
	// free in it, so that it is one class for every value of them; which
	// values it needs is its condition. A class read with a constant as if
	// it were chosen per class (`o1 = <:c>` with `o1 = 0` one class and with
	// `o1 = 1` another) would let the constant take two values in one play.
	//
	// A constant a `{ }` block of a comparison reads is read the same way
	// (`o1 & { G(i1 & <:c> = 0) }:tau != 0`), but a closure over the
	// variables of the valuation does not bind it, so whether some value
	// satisfies the valuation is no question the normalizer decides: it
	// leaves the condition the block places on the constant
	// (`<:c> = 0`). Such a valuation is read by that condition alone, a
	// formula over the constants like the condition of any class.
	const bool in_block = std::ranges::any_of(shapes,
		[](tref sh) { return reads_constant_in_block<node>(sh); });
	const bool constants = in_block || std::ranges::any_of(shapes,
		[](tref sh) { return reads_constant<node>(sh); });
	std::vector<htref> classes;
	std::vector<std::vector<bool>> holds;
	std::vector<size_t> conditions;
	// The valuation `h` of every comparison, a class when some value
	// satisfies it; false when the solver or the normalizer leaves it open.
	auto valuation = [&](const std::vector<bool>& h) {
		tref f = tau::_T();
		for (size_t i = 0; i < shapes.size(); ++i)
			f = tau::build_wff_and(f, h[i] ? shapes[i]
				: tau::build_wff_neg(shapes[i]));
		check_limits();
		// the condition of a valuation that reads a block's constant,
		// when the normalizer gives one over the constants alone
		std::optional<tref> by_block;
		if (in_block && reads_constant_in_block<node>(f)) {
			report tried;
			auto e = class_condition<node>(f, ph, x.tid, tried);
			// The condition is a formula over the constants alone: no
			// block, no stream and no free variable is left in it.
			auto over_constants = [](tref c) {
				return !tau::get(c).find_top([](tref n) {
					const auto& t = tau::get(n);
					return (t.is_ba_constant()
							&& is_spec_type<node>(t.get_ba_type()))
						|| is_io_var<node>(n)
						|| is_temporal_quantifier<node>(n)
						|| t.is(tau::constraint);
				}) && std::ranges::all_of(tau::get(c).get_free_vars(),
					[](tref v) {
						return tau::get(v).child_is(tau::uconst_name);
					});
			};
			if (e && over_constants(*e)) {
				by_block = *e;
				rep.append(std::move(tried));
			// otherwise the satisfiability below is asked, and its
			// answer, or why it gives none, is the valuation's
			} else append_rejected_candidate(rep, "the normalizer gives "
				"no condition over the constants alone for this class",
				TAU_TO_STR(f), std::move(tried));
		}
		if (!by_block) {
			auto sat = is_non_temp_nso_satisfiable<node>(f);
			if (!sat.has_value()) {
				rep.append(std::move(sat).report());
				return false;
			}
			const bool some = sat.value();
			rep.append(std::move(sat).report());
			if (!some) return true;
		}
		size_t cond = SIZE_MAX;
		if (by_block || (constants && reads_constant<node>(f))) {
			auto e = by_block ? by_block
				: class_condition<node>(f, ph, x.tid, rep);
			if (!e) return false;
			if (tau::get(*e).equals_F()) return true;
			if (!tau::get(*e).equals_T()) {
				// one variable per condition, shared by the classes,
				// of any stream, that have the same one
				auto& cs = w.conditions;
				cond = 0;
				while (cond < cs.size()
					&& !tau::subtree_equals(cs[cond]->get(), *e)) ++cond;
				if (cond == cs.size()) cs.push_back(tau::geth(*e));
			}
		}
		classes.push_back(tau::geth(f));
		holds.push_back(h);
		conditions.push_back(cond);
		return true;
	};
	// The valuations in the order of their index, comparison i its bit i:
	// the comparisons from the last one down, each false before true. The
	// first window asks every valuation. The window built again asks a part
	// of one first, the comparisons set so far, and skips every valuation
	// of a part no value satisfies, so that many comparisons of few classes
	// (equalities with distinct constants) ask few questions.
	std::vector<bool> h(shapes.size(), false);
	std::function<bool(size_t, tref)> valuations = [&](size_t i, tref part)
		-> bool
	{
		if (i == 0) return valuation(h);
		for (bool v : { false, true }) {
			h[i - 1] = v;
			tref next = tau::build_wff_and(part, v ? shapes[i - 1]
				: tau::build_wff_neg(shapes[i - 1]));
			// a whole valuation is asked by `valuation`, which alone
			// reads a block's constant
			if (!preferred && i > 1 && !in_block) {
				check_limits();
				auto sat = is_non_temp_nso_satisfiable<node>(next);
				const bool decided = sat.has_value();
				const bool some = decided && sat.value();
				rep.append(std::move(sat).report());
				if (!decided) return false;
				if (!some) continue;
			}
			if (!valuations(i - 1, next)) return false;
		}
		return true;
	};
	if (!valuations(shapes.size(), tau::_T())) return false;
	if (classes.empty()) return false;
	const size_t n = classes.size();
	size_t codes = 2;
	while (codes < n) codes *= 2;
	x.class_var = tau::geth(ph);
	for (tref sh : shapes) x.shapes.push_back(tau::geth(sh));
	for (size_t c = 0; c < codes; ++c) {
		x.classes.push_back(classes[c % n]);
		x.holds.push_back(holds[c % n]);
		x.class_of.push_back(c % n);
	}
	if (constants) {
		w.constants = true;
		x.condition = std::move(conditions);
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

// The code window of `atoms`, when every stream has a two-element type, is
// read only through equalities and complements, has few elements, a
// modular type of at most max_blasted_width bits, a dense order read
// through order comparisons, is read alone against constants (a class
// code), or belongs to a group of sets (set_codes), unless `sets` is unset. The first window (`preferred`) also keeps to the other bounds
// above, at most max_window_vars variables among them. The window built
// again keeps to none of them: it takes groups of more sets, reads every comparison a class code
// reads, every constant bit by bit, and gives a modular type of at most
// max_code_width bits whose streams take no class code their bits. Either
// has fewer variables than the ids of the BDD name (data_bdd::freed).
template <NodeType node>
std::optional<code_window> make_code_window(
	const std::vector<std::pair<tref, std::string>>& atoms, report& rep,
	bool preferred, bool sets = true)
{
	using tau = tree<node>;
	data_quantifier<node> dq;
	// The window's checks answer through `nullopt`; their reports merge here.
	auto fail = [&]() -> std::optional<code_window> {
		rep.append(std::move(dq.rep));
		return std::nullopt;
	};
	code_window w;
	for (auto& [atom, _] : atoms)
		w.highest_first = w.highest_first
			|| tau::get(atom).find_top(is<node, tau::bf_float_op>);
	for (auto& [atom, _] : atoms)
		for (tref v : tau::get(atom).select_top(is_child<node, tau::io_var>)) {
			if (is_io_initial<node>(v)) return fail();
			const size_t k = (size_t)get_io_var_shift<node>(v);
			w.depth = std::max(w.depth, k);
			auto [it, fresh] = w.index.emplace(get_var_name<node>(v),
				w.streams.size());
			if (fresh) {
				code_window::stream s;
				s.name = it->first;
				s.input = is_input_stream<node>(v);
				s.two = dq.is_two_element(v);
				s.tid = find_ba_type<node>(v);
				s.group = w.streams.size();
				w.remembers_bits = w.remembers_bits
					|| is_remembered_bit_name(s.name);
				w.streams.push_back(s);
			}
			auto& s = w.streams[it->second];
			s.reach = std::max(s.reach, k);
		}
	// A stream of another type is read only through equalities, or has few
	// elements, a modular type or a dense order; the types some complement
	// relates take orbit codes.
	std::set<size_t> orbit_types, value_types, modular_types, order_types;
	std::map<size_t, trefs> compared_sets;
	// The circuits compute at the type's width, which raw atoms under
	// widening do not.
	const bool widening = pack_widening_active<node>();
	for (auto& [atom, _] : atoms)
		for (tref c : tau::get(atom).select_all(is_aba_comparison<node>)) {
			auto vars = tau::get(c).select_top(is_child<node, tau::io_var>);
			std::vector<size_t> read;
			for (tref v : vars)
				read.push_back(w.index.at(get_var_name<node>(v)));
			w.tie(read);
			if (std::ranges::all_of(read, [&](size_t s) {
				return w.streams[s].two; })) continue;
			bool equal, flip;
			const size_t tid = w.streams[read.front()].tid;
			const auto sides = code_equality<node>(c, equal, flip,
				pack_type_is_atomless<node>(tid) && !is_spec_type<node>(tid));
			if (sides) for (size_t i = 0; i < vars.size(); ++i) {
				auto& s = w.streams[read[i]];
				if (!s.input && s.comparisons < 2 && !get_io_var_shift<node>(vars[i]))
					++s.comparisons;
			}
			if (sides && ((*sides)[0].point || (*sides)[1].point)
				&& !pack_type_is_equality_only<node>(tid))
					compared_sets[tid].push_back(c);
			if (sides) for (const auto& side : *sides) if (side.constant >= 0)
				w.compared.emplace(find_ba_type<node>(vars[0]),
					side.constant);
			if (!sides) {
				for (tref v : vars) {
					const auto& s = w.streams[w.index.at(
						get_var_name<node>(v))];
					if (s.two) continue;
					const size_t n = pack_modular_width<node>(s.tid);
					if (pack_type_is_dense_order<node>(s.tid))
						order_types.insert(s.tid);
					else if (n && n <= max_blasted_width && !widening
						&& pack_type_has_arith_ops<node>(s.tid))
							modular_types.insert(s.tid);
					else value_types.insert(s.tid);
				}
			} else if (flip) orbit_types.insert(find_ba_type<node>(vars[0]));
		}
	// The variables of the quantifiers in the atoms. The streams of such an
	// atom take their bits where the first window gives any, also those that
	// the rest of it reads through equalities alone.
	for (auto& [atom, _] : atoms)
		for (tref q : tau::get(atom).select_top(is_child_quantifier<node>)) {
			std::vector<size_t> read;
			for (tref v : tau::get(q).select_top(is_child<node, tau::io_var>))
				read.push_back(w.index.at(get_var_name<node>(v)));
			const trefs qs = tau::get(q).select_all(is_quantifier<node>);
			auto width = [&](size_t tid) {
				const size_t n = pack_modular_width<node>(tid);
				return !widening && pack_type_has_arith_ops<node>(tid)
					&& n <= max_code_width ? n : 0;
			};
			size_t widest = 0, least = SIZE_MAX;
			auto take = [&](size_t n) {
				widest = std::max(widest, n), least = std::min(least, n); };
			for (tref x : qs) take(width(find_ba_type<node>(
				tau::get(x).first())));
			// a two-element stream has its one bit, whatever its type
			for (size_t s : read) if (!w.streams[s].two)
				take(width(w.streams[s].tid));
			if (read.empty() || !least
				|| (preferred && widest > max_blasted_width)) continue;
			w.tie(read);
			if (widest <= max_blasted_width) for (size_t s : read)
				if (!w.streams[s].two)
					modular_types.insert(w.streams[s].tid);
			for (tref x : qs) {
				tref v = tau::get(x).first();
				if (w.template bound_at<node>(w.streams[read[0]].group, v)
					== SIZE_MAX) w.bound.push_back({ .var = tau::geth(v),
						.width = pack_modular_width<node>(
							find_ba_type<node>(v)),
						.stream = read[0] });
			}
		}
	// A comparison of whole sets needs only their names. A complement
	// relates names in pairs and a set operation can split them.
	for (const auto& [tid, read] : compared_sets) {
		if (value_types.contains(tid)) continue;
		if (orbit_types.contains(tid) || !number_values<node>(w, tid, read, rep))
			value_types.insert(tid);
	}
	// A dense order has no element for the codes of 0 and 1 to stand
	// for: its streams take order-type codes even when only equalities
	// read them.
	for (auto& s : w.streams)
		if (!s.two && pack_type_is_dense_order<node>(s.tid))
			order_types.insert(s.tid);
	trefs read;
	for (auto& [atom, _] : atoms) read.push_back(atom);
	for (auto& s : w.streams) {
		if (!pack_type_is_equality_only<node>(s.tid)
			|| w.named.contains(s.tid)) continue;
		trefs points = equality_points<node>(s.tid, read);
		points.pop_back();
		std::sort(points.begin() + 2, points.end(), [](tref a, tref b) {
			return atomless_value_order<node>(
				tau::get(a)[0].get_ba_constant(),
				tau::get(b)[0].get_ba_constant()) < 0; });
		for (tref p : points) w.named[s.tid].push_back(tau::geth(p));
	}
	for (auto& s : w.streams) {
		if (s.two) continue;
		if (modular_types.contains(s.tid)) {
			s.modular = pack_modular_width<node>(s.tid);
			// few enough values to tabulate what the circuits miss
			if (s.modular <= 4)
				for (size_t v = 0; v < (size_t{1} << s.modular); ++v) {
					tref e = pack_value_constant<node>(s.tid, v);
					if (!e) return fail();
					s.values.push_back(tau::geth(e));
				}
		} else if (order_types.contains(s.tid)) s.order = true;
	}
	// A type with neither few elements nor a code of its own gives its
	// streams class codes. In the window built again, a modular type of at
	// most max_code_width bits whose streams take none gives them their
	// bits instead, as a narrower one does in the first window.
	auto class_codes = [&](size_t tid) {
		const code_window before = w;
		bool all = true;
		for (size_t s = 0; s < w.streams.size() && all; ++s)
			if (w.streams[s].tid == tid && !w.streams[s].two)
				all = class_code<node>(w, s, atoms, rep, preferred);
		if (all) return true;
		const size_t m = pack_modular_width<node>(tid);
		if (preferred || !m || m > max_code_width) return false;
		// the class codes given before one failed go, with their conditions
		w = before;
		for (auto& s : w.streams) {
			if (s.tid != tid || s.two) continue;
			s.modular = m;
			if (m <= 4)
				for (size_t v = 0; v < (size_t{1} << m); ++v) {
					tref e = pack_value_constant<node>(tid, v);
					if (!e) return false;
					s.values.push_back(tau::geth(e));
				}
		}
		return true;
	};
	for (size_t tid : value_types) {
		if (modular_types.contains(tid)) continue;
		auto els = finite_elements<node>(tid, 16, rep);
		if (!els) {
			code_window before = w;
			if (class_codes(tid)) continue;
			w = std::move(before);
			if (!sets || !set_codes<node>(w, tid, atoms, rep, preferred))
				return fail();
			continue;
		}
		for (auto& s : w.streams)
			if (s.tid == tid && !s.two)
				for (tref e : *els) s.values.push_back(tau::geth(e));
	}
	// The points of the order relations: every slot of an order stream and
	// every constant its comparisons name, which must be order
	// comparisons of such slots and constants.
	for (size_t s = 0; s < w.streams.size(); ++s)
		if (w.streams[s].order)
			for (size_t k = 0; k <= w.streams[s].reach; ++k)
				w.points.push_back({ s, k, w.streams[s].tid, {} });
	for (auto& [atom, _] : atoms)
		for (tref c : tau::get(atom).select_all(is_aba_comparison<node>)) {
			auto vars = tau::get(c).select_top(is_child<node, tau::io_var>);
			if (vars.empty()) continue;
			const auto& read = w.streams[w.index.at(
				get_var_name<node>(vars[0]))];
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
							return fail();
					p = w.points.size();
					w.points.push_back({ SIZE_MAX, 0, tid, tau::geth(x) });
				}
				if (!w.points[p].slot()) w.met_by[p].insert(read.group);
			}
		}
	for (size_t p = 0; p < w.points.size(); ++p)
		for (size_t q = 0; q < w.points.size(); ++q) {
			const auto& a = w.points[p];
			const auto& b = w.points[q];
			if (p == q || a.slot() || b.slot() || a.tid != b.tid) continue;
			auto c = pack_dense_order_compare<node>(a.tid,
				a.constant->get(), b.constant->get());
			if (!c) return fail();
			w.fixed[{ p, q }] = *c;
		}
	// Each other type needs as many values as a window holds, plus 0 and 1
	// or the points its constants name.
	// A type with too few takes the codes of a modular type, or value
	// codes, as when a comparison other than an equality reads it.
	std::map<size_t, size_t> slots;
	for (auto& s : w.streams)
		if (!s.finite() && !s.order && s.set == SIZE_MAX)
			slots[s.tid] += w.depth + 1;
	std::map<size_t, size_t> width;
	for (auto& [tid, n] : slots) {
		const bool orbits = orbit_types.contains(tid);
		// the named codes and n more, or pairs 0 .. n and the bit telling
		// the value
		size_t bits = 1;
		while ((size_t{1} << bits)
			< n + (orbits ? 1 : w.named_count(tid))) ++bits;
		width[tid] = bits + (orbits ? 1 : 0);
		// any finite set of points leaves another one (fresh_point)
		if (w.named.contains(tid)) continue;
		if (codes_realized<node>(tid, n, orbits, rep)) continue;
		if (const size_t m = pack_modular_width<node>(tid);
			m && m <= max_blasted_width && !widening
				&& pack_type_has_arith_ops<node>(tid))
		{
			for (auto& s : w.streams) {
				if (s.tid != tid || s.two) continue;
				s.modular = m;
				if (m <= 4)
					for (size_t v = 0; v < (size_t{1} << m); ++v) {
						tref e = pack_value_constant<node>(tid, v);
						if (!e) return fail();
						s.values.push_back(tau::geth(e));
					}
			}
			continue;
		}
		auto els = finite_elements<node>(tid, 16, rep);
		if (!els) {
			if (!class_codes(tid)) return fail();
			continue;
		}
		for (auto& s : w.streams)
			if (s.tid == tid && !s.two)
				for (tref e : *els) s.values.push_back(tau::geth(e));
	}
	for (auto& x : w.streams) {
		const bool bare = x.order || x.set != SIZE_MAX;
		x.orbit = !x.finite() && !bare && orbit_types.contains(x.tid);
		if (bare) x.width = 0;
		else if (x.modular) x.width = x.modular;
		else if (!x.classes.empty())
			for (x.width = 0; (size_t{1} << x.width) < x.classes.size();)
				++x.width;
		else if (x.values.empty()) x.width = x.two ? 1 : width[x.tid];
		else for (x.width = 0; (size_t{1} << x.width) < x.values.size();)
			++x.width;
	}
	// the index of condition `e`, added when new
	auto condition = [&](tref e) {
		size_t i = 0;
		while (i < w.conditions.size()
			&& !tau::subtree_equals(w.conditions[i]->get(), e)) ++i;
		if (i == w.conditions.size()) w.conditions.push_back(tau::geth(e));
		return i;
	};
	// the modular streams whose comparisons read a constant bit by bit
	std::set<size_t> bit_streams;
	// A comparison that reads constants and no stream (`<:x> = {a}`, as
	// the normalizer may write `o1 = <:x> && o1 = {a}`) has one truth value
	// for the whole play: it is a condition itself (code_regions::eval).
	// A constant a comparison over modular streams reads is its n bits, each
	// rigid the same way: bit i is the condition (c & 2^i) = 2^i, which the
	// circuits read (code_regions::blast).
	for (auto& [atom, _] : atoms) {
		// A quantifier over constants alone (`ex x x * x = <:c>`, a
		// residue the skeleton holds rigid) is one condition whole: its
		// comparisons read a bound variable, and code_regions::eval reads
		// the atom as its condition.
		if (is_constant_proposition<node>(atom)
			&& tau::get(atom).find_top([](tref n) {
				return is_quantifier<node>(n)
					|| is_functional_quantifier<node>(n); }))
		{
			w.constants = true;
			condition(atom);
			continue;
		}
		for (tref c : tau::get(atom).select_all(is_aba_comparison<node>)) {
			// one that reads the variable of a quantifier has no one
			// truth value, and reads all that its atom does
			const bool bound = reads_bound_value<node>(c);
			if (!bound && is_constant_comparison<node>(c)) {
				w.constants = true;
				condition(c);
				continue;
			}
			auto vars = tau::get(bound ? atom : c)
				.select_top(is_child<node, tau::io_var>);
			if (vars.empty() || !reads_constant<node>(c)) continue;
			const auto& s = w.streams[w.index.at(get_var_name<node>(vars[0]))];
			if (!s.modular) continue;
			if (preferred && s.modular > max_constant_bits) return fail();
			for (tref v : vars)
				if (size_t at = w.index.at(get_var_name<node>(v));
					w.streams[at].modular) bit_streams.insert(at);
			for (tref b : tau::get(c).select_all([](tref n) {
				const auto& t = tau::get(n);
				return t.is(tau::bf) && t.children_size() == 1
					&& tau::get(t.first()).is(tau::variable)
					&& tau::get(t.first()).child_is(tau::uconst_name); }))
			{
				if (find_ba_type<node>(b) != s.tid
					|| std::ranges::any_of(w.constant_bits, [&](auto& x) {
						return tau::subtree_equals(x.first->get(), b); }))
							continue;
				std::vector<size_t> bits;
				for (size_t i = 0; i < s.modular; ++i) {
					tref k = pack_value_constant<node>(s.tid, size_t{1} << i);
					if (!k) return fail();
					bits.push_back(condition(tau::build_bf_eq(
						tau::build_bf_and(b, k), k)));
				}
				w.constants = true;
				w.constant_bits.emplace_back(tau::geth(b), std::move(bits));
			}
		}
	}
	// The bits of the constants come below every code variable, so a
	// comparison over them grows with the product of the bits and the
	// codes of the streams that read them: two bv[8] constants, or one read
	// by three streams, took 30 to 90 s where the formula regions take 1 s.
	// In the first window at most max_constant_bits bits in all, read by one
	// stream; past that it declines, as for a wider constant.
	if (preferred) {
		size_t bits = 0;
		for (const auto& [_, bs] : w.constant_bits) bits += bs.size();
		if (bits > max_constant_bits || bit_streams.size() > 1)
			return fail();
	}
	// the conditions in the order of their printed form, which the
	// variables of the BDD follow. For sbf a printed form follows the
	// session, so this order is not a function of the text; it decides
	// only the size of the BDD and the grouping of W, never a value: a
	// run takes the least model of W (choose_constant_values).
	if (!w.conditions.empty()) {
		std::vector<std::pair<std::string, size_t>> named;
		for (size_t i = 0; i < w.conditions.size(); ++i)
			named.emplace_back(tau::get(w.conditions[i]->get()).to_str(), i);
		std::ranges::stable_sort(named, {},
			&std::pair<std::string, size_t>::first);
		std::vector<size_t> rank(named.size());
		std::vector<htref> sorted;
		for (size_t i = 0; i < named.size(); ++i) {
			rank[named[i].second] = i;
			sorted.push_back(w.conditions[named[i].second]);
		}
		w.conditions = std::move(sorted);
		for (auto& x : w.streams)
			for (size_t& c : x.condition) if (c != SIZE_MAX) c = rank[c];
		for (auto& [_, bits] : w.constant_bits)
			for (size_t& c : bits) c = rank[c];
	}
	// a variable of the BDD is a 32-bit word below the two its nodes keep
	if (const uint64_t n = w.var_count();
		n >= data_bdd::freed || (preferred && n > max_window_vars))
			return fail();
	for (auto& [atom, _] : atoms) {
		std::map<size_t, size_t> met; // per group, a step the atom reads
		for (tref v : tau::get(atom).select_top(is_child<node, tau::io_var>)) {
			const size_t g = w.streams[w.index.at(
				get_var_name<node>(v))].group;
			const size_t k = static_cast<size_t>(get_io_var_shift<node>(v));
			const size_t one = met.try_emplace(g, k).first->second;
			w.apart[g] = std::gcd(w.apart[g], std::max(k, one)
				- std::min(k, one));
		}
	}
	w.layout(true);
	rep.append(std::move(dq.rep));
	return w;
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
// The nodes and the memo entries the BDD of a data game over codes may
// hold, whether a full table is the memory limit reached, and whether the
// memory limit made the table smaller than the route bound. When formula
// regions follow (`route`), at most 2^23 nodes, as on devel: codes that need
// more leave the game to the formula regions, and when those leave it open,
// to the codes built again with no such bound, so the bound is a choice of
// method that never ends a game or a command (a table that grows past it on
// gigabytes ends no sooner for any limit). When no route follows (the codes
// built again, or a program's strategy), no such bound: only the limits of
// the command end them. Under
// a memory limit, fewer nodes when the limit leaves less: three quarters of
// what it leaves when the game starts for the nodes and their table (48
// bytes a node, with room to double), a quarter for the memo (48 bytes an
// entry). A table full at that size is the memory limit reached: at once
// with no route to fall back to, and when the formula regions leave the
// game undecided otherwise. A full memo is emptied, which costs
// recomputation only.
// A turn of the codes (solve_data_game_once) also bounds how often its table is
// collected, 0 for no bound: from the second time on at least an eighth of
// the table was made anew in between, so a turn makes a bounded number of nodes
// and does not go round in a table that is just large enough.
struct data_game_bdd_size {
	size_t nodes, memo;
	bool memory_bound, memory_capped;
	size_t collections = 0;
	// whether a full memo gives the codes up instead (data_game_work_scope)
	bool memo_bound = false;
};
// While alive, a game on this thread is given up past so much work, memo entries
// of the codes or nodes of the formula regions: a game asked for its winner only where that is quickly known.
inline thread_local size_t data_game_most_work = 0;
struct data_game_work_scope {
	size_t outer = data_game_most_work;
	explicit data_game_work_scope(size_t most) { data_game_most_work = most; }
	~data_game_work_scope() { data_game_most_work = outer; }
	data_game_work_scope(const data_game_work_scope&) = delete;
	data_game_work_scope& operator=(const data_game_work_scope&) = delete;
};
// While alive, the next game solved on this thread, and no game inside it, has
// another way to its winner, true for the system: it is asked where neither the
// codes nor formulas without quantifiers found one (solve_data_game_once).
using data_game_question = std::function<std::optional<bool>()>;
inline thread_local const data_game_question* data_game_asked = nullptr;
struct data_game_question_scope {
	const data_game_question* outer = data_game_asked;
	explicit data_game_question_scope(const data_game_question& question) {
		data_game_asked = question ? &question : nullptr; }
	~data_game_question_scope() { data_game_asked = outer; }
	data_game_question_scope(const data_game_question_scope&) = delete;
	data_game_question_scope& operator=(const data_game_question_scope&)
		= delete;
};
inline data_game_bdd_size data_game_bdd_caps(bool route) {
	constexpr size_t default_nodes = size_t{1} << 23;
	constexpr size_t default_memo = size_t{1} << 25;
	if (data_game_test_max_nodes)
		return { data_game_test_max_nodes, default_memo, false, false };
	if (data_game_most_work)
		return { default_nodes, data_game_most_work, false, false, 0, true };
	if (!limits_memory())
		return { route ? default_nodes : 0, default_memo, false, false };
	// what the command may still add
	const uint64_t room = limits_memory_left();
	const uint64_t nodes = room / 4 * 3 / 48, memo = room / 4 / 48;
	const size_t fit = (size_t)std::clamp<uint64_t>(nodes, 1024,
		data_bdd::max_ids - 1);
	return { route ? std::min(fit, default_nodes) : fit,
		(size_t)std::clamp<uint64_t>(memo, 1024, default_memo), !route,
		route && fit < default_nodes };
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
	// whether they follow in the same call of solve_data_game_once, which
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

	// The codes of stream s at step t-k whose class exists: per code, the
	// variable of its class's condition, or every code of a class with
	// none.
	region availability(size_t s, size_t k) {
		if (auto it = available.find({ s, k }); it != available.end())
			return it->second;
		const auto& x = w.streams[s];
		region r = data_bdd::F;
		for (size_t c = 0; c < x.class_of.size(); ++c) {
			const size_t i = x.condition[x.class_of[c]];
			region cube = i == SIZE_MAX ? data_bdd::T
				: bdd.var(w.cond_var(i));
			for (size_t b = 0; b < x.width; ++b)
				cube = bdd.conj(cube, bdd.var(w.var(s, k, b), c >> b & 1));
			r = bdd.disj(r, cube);
		}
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
				if (x.input != inputs || !x.conditioned()) continue;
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
			const size_t i = g.value(w.index.at(get_var_name<node>(v)),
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
		const size_t s = w.index.at(get_var_name<node>(v));
		const size_t k = (size_t)get_io_var_shift<node>(v);
		const size_t s2 = u ? w.index.at(get_var_name<node>(u)) : s;
		const size_t k2 = u ? (size_t)get_io_var_shift<node>(u) : k;
		const auto& x = w.streams[s];
		// the last bit of an orbit code tells the value of its pair
		const size_t last = x.orbit ? x.width - 1 : x.width;
		region r = data_bdd::T;
		for (size_t b = 0; b < x.width; ++b) {
			region bit;
			if (u) {
				region p = bdd.var(w.var(s, k, b));
				region q = bdd.var(w.var(s2, k2, b), !(flip && b == last));
				bit = bdd.disj(bdd.conj(p, q),
					bdd.conj(bdd.neg(p), bdd.neg(q)));
			} else if (x.orbit)
				bit = bdd.var(w.var(s, k, b), b == last && c == 1);
			else bit = bdd.var(w.var(s, k, b), (c >> b) & 1);
			r = bdd.conj(r, bit);
		}
		if (!defer_equalities || bdd.full || r <= data_bdd::T
			|| ((k || x.comparisons < 2) && (k2 || w.streams[s2].comparisons < 2)))
				return r;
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
	std::optional<region> tabulate(tref cmp) {
		if (auto vs = tau::get(cmp).select_top(is_child<node, tau::io_var>);
			!vs.empty() && !w.streams[w.index.at(get_var_name<node>(vs[0]))]
				.classes.empty()) return class_comparison(cmp, vs);
		struct slot { tref var; size_t s, k; trefs values; };
		std::vector<slot> vars;
		size_t combinations = 1;
		for (tref v : tau::get(cmp).select_top(is_child<node, tau::io_var>)) {
			if (std::any_of(vars.begin(), vars.end(),
				[&](auto& x) { return tau::subtree_equals(x.var, v); }))
					continue;
			const size_t s = w.index.at(get_var_name<node>(v));
			const size_t tid = find_ba_type<node>(v);
			slot x{ v, s, (size_t)get_io_var_shift<node>(v), {} };
			if (w.streams[s].two) x.values = { build_bf_f_type<node>(tid),
				build_bf_t_type<node>(tid) };
			else for (const auto& e : w.streams[s].values)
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
				for (size_t b = 0; b < w.streams[x.s].width; ++b)
					cube = bdd.conj(cube, bdd.var(w.var(x.s, x.k, b),
						c >> b & 1));
			}
			auto n = normalize_non_temp<node>(rewriter::replace<node>(cmp, m));
			if (!n.has_value() || !n.value()) {
				rep.append(std::move(n).report());
				return std::nullopt;
			}
			tref normed = n.value();
			rep.append(std::move(n).report());
			const auto& t = tau::get(normed);
			if (!t.equals_T() && !t.equals_F()) return std::nullopt;
			if (t.equals_T()) r = bdd.disj(r, cube);
		}
		return r;
	}

	// A comparison reading one slot of a class-coded stream: true on the
	// codes of the classes it holds in.
	std::optional<region> class_comparison(tref cmp, const trefs& vs) {
		for (tref v : vs)
			if (!tau::subtree_equals(v, vs[0])) return std::nullopt;
		const size_t s = w.index.at(get_var_name<node>(vs[0]));
		const size_t k = (size_t)get_io_var_shift<node>(vs[0]);
		const auto& x = w.streams[s];
		subtree_map<node, tref> m;
		m.emplace(vs[0], tau::trim(x.class_var->get()));
		tref shape = rewriter::replace<node>(cmp, m);
		size_t i = 0;
		while (i < x.shapes.size()
			&& !tau::subtree_equals(x.shapes[i]->get(), shape)) ++i;
		if (i == x.shapes.size()) return std::nullopt;
		region r = data_bdd::F;
		for (size_t c = 0; c < x.classes.size(); ++c) {
			if (!x.holds[c][i]) continue;
			region cube = data_bdd::T;
			for (size_t b = 0; b < x.width; ++b)
				cube = bdd.conj(cube, bdd.var(w.var(s, k, b), c >> b & 1));
			r = bdd.disj(r, cube);
		}
		return r;
	}

	using bits = bit_circuits::bits;

	// The circuits of bit_circuits, built on this BDD.
	bits add(const bits& x, const bits& y) {
		return bit_circuits::add(bdd, x, y);
	}
	region less(const bits& x, const bits& y) {
		return bit_circuits::less(bdd, x, y);
	}
	region same(const bits& x, const bits& y) {
		return bit_circuits::same(bdd, x, y);
	}
	bits select(region c, const bits& x, const bits& y) {
		return bit_circuits::select(bdd, c, x, y);
	}
	bits shifted(const bits& x, const bits& y, bool left) {
		return bit_circuits::shifted(bdd, x, y, left);
	}

	// The bits of `term`, a term over streams of modular type `tid` and
	// width `n`, least significant first; nullopt for an operator the
	// circuits do not cover, or a product or a quotient that outgrows its
	// share of the BDD.
	std::optional<bits> blast(tref term, size_t tid, size_t n) {
		const auto& b = tau::get(term);
		if (!b.is(tau::bf) || b.children_size() != 1) return std::nullopt;
		if (is_child<node, tau::io_var>(b.first())) {
			tref v = b.first();
			auto it = w.index.find(get_var_name<node>(v));
			if (it == w.index.end()) return std::nullopt;
			const auto& x = w.streams[it->second];
			// a value of one bit is its code
			if ((x.two ? pack_modular_width<node>(x.tid) : x.modular) != n)
				return std::nullopt;
			const size_t k = (size_t)get_io_var_shift<node>(v);
			bits out(n);
			for (size_t i = 0; i < n; ++i)
				out[i] = bdd.var(w.var(it->second, k, i));
			return out;
		}
		const auto& op = tau::get(b.first());
		const auto nt = op.value.nt;
		// the variable of a quantifier around the comparison
		if (op.is(tau::variable) && bound_group) {
			const size_t i = w.template bound_at<node>(*bound_group,
				b.first());
			if (i != SIZE_MAX) {
				if (w.bound[i].width != n) return std::nullopt;
				bits out(n);
				for (size_t j = 0; j < n; ++j)
					out[j] = bdd.var(w.bound_var(i, j));
				return out;
			}
		}
		// an uninterpreted constant: the variables of its bits' conditions
		if (op.is(tau::variable) && op.child_is(tau::uconst_name)) {
			for (const auto& [c, cs] : w.constant_bits) {
				if (!tau::subtree_equals(c->get(), term) || cs.size() != n)
					continue;
				bits out(n);
				for (size_t i = 0; i < n; ++i)
					out[i] = bdd.var(w.cond_var(cs[i]));
				return out;
			}
			return std::nullopt;
		}
		if (op.is_ba_constant() || nt == tau::bf_t || nt == tau::bf_f) {
			auto digits = pack_modular_bits<node>(tid, term);
			if (!digits || digits->size() > 64) return std::nullopt;
			uint64_t c;
			bits_to_words(*digits, { &c, 1 });
			bits out(n);
			for (size_t i = 0; i < n; ++i)
				out[i] = c >> i & 1 ? data_bdd::T : data_bdd::F;
			return out;
		}
		if (nt == tau::bf_parenthesis && op.children_size() == 1)
			return blast(op.child(0), tid, n);
		// A cast drops the high bits or adds zeros: one that copies the top
		// bit of a signed value is written with others (bv_lowering.h).
		if (nt == tau::bf_cast && op.children_size() == 1) {
			const size_t from = tau::get(op.child(0)).get_ba_type();
			const size_t m = from ? pack_modular_width<node>(from) : 0;
			if (!m) return std::nullopt;
			auto x = blast(op.child(0), from, m);
			if (x) x->resize(n, data_bdd::F);
			return x;
		}
		// A floating-point operation: its operands have types of their own.
		if (nt == tau::bf_float_op) {
			std::vector<bits> xs;
			for (tref c : op.children()) {
				const size_t own = tau::get(c).get_ba_type();
				const size_t m = own ? pack_modular_width<node>(own) : 0;
				auto x = m ? blast(c, own, m) : std::nullopt;
				if (!x) return std::nullopt;
				xs.push_back(std::move(*x));
			}
			auto out = float_core::circuit(bdd, float_core::call::unpack(
				op.value.data), xs, product_cap());
			if (!out && !bdd.full) bounded_out = true;
			return out;
		}
		if (nt == tau::bf_neg && op.children_size() == 1) {
			auto x = blast(op.child(0), tid, n);
			if (!x) return std::nullopt;
			for (auto& e : *x) e = bdd.neg(e);
			return x;
		}
		if (op.children_size() != 2) return std::nullopt;
		auto x = blast(op.child(0), tid, n);
		if (!x) return std::nullopt;
		auto y = blast(op.child(1), tid, n);
		if (!y) return std::nullopt;
		bits out(n);
		auto bitwise = [&](auto f) {
			for (size_t i = 0; i < n; ++i) out[i] = f((*x)[i], (*y)[i]);
			return out;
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
		case tau::bf_add: return add(*x, *y);
		case tau::bf_sub: return bit_circuits::sub(bdd, *x, *y);
		case tau::bf_mul: {
			// a product may grow the BDD exponentially (product_cap)
			if (!bit_circuits::mul(bdd, *x, *y,
				product_cap(*x, *y, true), out))
			{
				if (!bdd.full) bounded_out = true;
				return std::nullopt;
			}
			return out;
		}
		case tau::bf_div:
		case tau::bf_mod: {
			// so may a quotient
			bits rest;
			if (!bit_circuits::divide(bdd, *x, *y,
				product_cap(*x, *y, false), out, rest))
			{
				if (!bdd.full) bounded_out = true;
				return std::nullopt;
			}
			if (nt == tau::bf_mod) return rest;
			return out;
		}
		case tau::bf_shl: return shifted(*x, *y, true);
		case tau::bf_shr: return shifted(*x, *y, false);
		case tau::bf_min: return select(less(*y, *x), *y, *x);
		case tau::bf_max: return select(less(*x, *y), *y, *x);
		default: return std::nullopt;
		}
	}

	// A comparison over streams of one modular type as a circuit.
	std::optional<region> blast_comparison(tref cmp) {
		const auto& t = tau::get(cmp);
		auto vars = t.select_top(is_child<node, tau::io_var>);
		if (vars.empty() && !bound_group) return std::nullopt;
		const auto& op = t[0];
		size_t tid = 0, n = 0;
		if (!vars.empty()) {
			const auto& s = w.streams[w.index.at(
				get_var_name<node>(vars[0]))];
			tid = s.tid, n = s.modular;
		}
		// The sides have a type of their own where a cast stands over the
		// streams.
		for (tref side : op.children())
			if (const size_t own = tau::get(side).get_ba_type(); own)
				if (const size_t m = pack_modular_width<node>(own); m) {
					tid = own, n = m;
					break;
				}
		if (!n) return std::nullopt;
		std::vector<bits> xs;
		for (size_t i = 0; i < op.children_size(); ++i) {
			auto x = blast(op.child(i), tid, n);
			if (!x || bdd.full) return std::nullopt;
			xs.push_back(std::move(*x));
		}
		const auto nt = op.value.nt;
		if (nt == tau::bf_interval) {
			if (xs.size() != 3) return std::nullopt;
			return bdd.conj(bdd.neg(less(xs[1], xs[0])),
				bdd.neg(less(xs[2], xs[1])));
		}
		if (xs.size() != 2) return std::nullopt;
		const bits& x = xs[0];
		const bits& y = xs[1];
		switch (nt) {
		case tau::bf_eq: return same(x, y);
		case tau::bf_neq: return bdd.neg(same(x, y));
		case tau::bf_lt: return less(x, y);
		case tau::bf_nlt: return bdd.neg(less(x, y));
		case tau::bf_lteq: return bdd.neg(less(y, x));
		case tau::bf_nlteq: return less(y, x);
		case tau::bf_gt: return less(y, x);
		case tau::bf_ngt: return bdd.neg(less(y, x));
		case tau::bf_gteq: return bdd.neg(less(x, y));
		case tau::bf_ngteq: return less(x, y);
		default: return std::nullopt;
		}
	}

	// An order comparison over order streams and constants.
	std::optional<region> order_comparison(tref cmp) {
		const auto& op = tau::get(cmp)[0];
		std::vector<size_t> ps;
		for (size_t i = 0; i < op.children_size(); ++i) {
			const size_t p = order_point<node>(w, op.child(i));
			if (p == SIZE_MAX) return std::nullopt;
			ps.push_back(p);
		}
		auto lit = [&](size_t i, size_t j, int r) {
			return order_literal(w, bdd, ps[i], ps[j], r);
		};
		auto at_most = [&](size_t i, size_t j) {
			return bdd.disj(lit(i, j, -1), lit(i, j, 0));
		};
		const auto nt = op.value.nt;
		if (nt == tau::bf_interval) {
			if (ps.size() != 3) return std::nullopt;
			return bdd.conj(at_most(0, 1), at_most(1, 2));
		}
		if (ps.size() != 2) return std::nullopt;
		switch (nt) {
		case tau::bf_eq: return lit(0, 1, 0);
		case tau::bf_neq: return bdd.neg(lit(0, 1, 0));
		case tau::bf_lt: return lit(0, 1, -1);
		case tau::bf_nlt: return bdd.neg(lit(0, 1, -1));
		case tau::bf_lteq: return at_most(0, 1);
		case tau::bf_nlteq: return bdd.neg(at_most(0, 1));
		case tau::bf_gt: return lit(0, 1, 1);
		case tau::bf_ngt: return bdd.neg(lit(0, 1, 1));
		case tau::bf_gteq: return at_most(1, 0);
		case tau::bf_ngteq: return bdd.neg(at_most(1, 0));
		default: return std::nullopt;
		}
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
			bound_group = w.streams[w.index.at(get_var_name<node>(v))].group;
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
		if (r && !bdd.full) parts_read.emplace(f, *r);
		return r;
	}

	// A label with a child that parts_read does not hold.
	std::optional<region> eval_new(tref f) {
		const auto& t = tau::get(f);
		const auto nt = t[0].value.nt;
		const auto& op = t[0];
		auto sub = [&](size_t i) { return eval(op.child(i)); };
		if (nt == tau::wff_parenthesis) return sub(0);
		if (nt == tau::wff_neg) {
			auto x = sub(0);
			if (!x) return std::nullopt;
			return bdd.neg(*x);
		}
		// A label disjoins its cubes one nesting level each, so a chain of
		// one operator is walked with a stack: recursion on it overflows
		// the call stack for a game of many props.
		if (nt == tau::wff_and || nt == tau::wff_or) {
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
		if (nt == tau::wff_imply || nt == tau::wff_rimply
			|| nt == tau::wff_equiv || nt == tau::wff_xor)
		{
			if (op.children_size() != 2) return std::nullopt;
			auto x = sub(0), y = sub(1);
			if (!x || !y) return std::nullopt;
			if (nt == tau::wff_imply) return bdd.disj(bdd.neg(*x), *y);
			if (nt == tau::wff_rimply) return bdd.disj(*x, bdd.neg(*y));
			region same = bdd.disj(bdd.conj(*x, *y),
				bdd.conj(bdd.neg(*x), bdd.neg(*y)));
			return nt == tau::wff_equiv ? same : bdd.neg(same);
		}
		if (nt == tau::wff_conditional) {
			auto c = sub(0), x = sub(1), y = sub(2);
			if (!c || !x || !y) return std::nullopt;
			return bdd.ite(*c, *x, *y);
		}
		++data_game_comparisons_read;
		// what a bound gives up here the values below may still tabulate
		const bool bounded = bounded_out;
		if (nt == tau::wff_ex || nt == tau::wff_all) {
			if (auto r = quantified(f)) return r;
			if (bdd.full) return std::nullopt;
		}
		// the circuits alone read the variable of a quantifier
		if (bound_group && reads_bound_value<node>(f))
			return blast_comparison(f);
		auto vars = t.select_top(is_child<node, tau::io_var>);
		// a comparison of constants alone is the variable of its condition
		if (vars.empty() && reads_constant<node>(f)) {
			for (size_t i = 0; i < w.conditions.size(); ++i)
				if (tau::subtree_equals(w.conditions[i]->get(), f))
					return bdd.var(w.cond_var(i));
			return std::nullopt;
		}
		auto all = [&](auto pred) {
			return std::all_of(vars.begin(), vars.end(), [&](tref v) {
				return pred(w.streams[w.index.at(get_var_name<node>(v))]);
			});
		};
		for (tref v : vars)
			if (const size_t g = w.streams[w.index.at(
				get_var_name<node>(v))].set; g != SIZE_MAX)
					return compare_sets(f, w.sets[g]);
		if (all([](const auto& s) { return s.finite(); })) {
			// the bits of a modular type, a value of one bit among them
			auto has_bits = [](const auto& s) { return s.modular > 0
				|| (s.two && pack_modular_width<node>(s.tid) == 1); };
			if (all(has_bits) && !all([](const auto& s) { return s.two; }))
				if (auto r = blast_comparison(f)) return r;
			if (bdd.full) return std::nullopt;
			auto r = tabulate(f);
			// a product past its share that the values tabulate gave
			// nothing up
			if (r) bounded_out = bounded;
			return r;
		}
		if (all([](const auto& s) { return s.order; }))
			return order_comparison(f);
		bool equal, flip;
		auto sides = code_equality<node>(f, equal, flip, true);
		if (!sides) return std::nullopt;
		auto& [l, rr] = *sides;
		// only orbit codes tell the complement of a value
		if (flip && !w.streams[w.index.at(get_var_name<node>(l.var))].orbit)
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

	// The controllable predecessor, as formula_regions::pre. A shift the
	// BDD cannot rename declines the regions.
	region pre(int p, size_t i, const std::vector<region>& Y,
		const std::vector<region>& G,
		const std::vector<region>* C = nullptr, region falls = data_bdd::F)
	{
		const auto& x = a.v[i];
		const bool mine = x.mover == p;
		region body = mine ? data_bdd::F : data_bdd::T;
		for (size_t j = 0; j < x.edges.size(); ++j) {
			const auto& e = x.edges[j];
			region tgt = mine ? Y[e.dst] : bdd.disj(Y[e.dst], bdd.neg(G[e.dst]));
			if (e.shift) {
				bool ok = true;
				tgt = shifted(tgt, ok);
				if (!ok) { failed = declined = true; return data_bdd::F; }
			}
			if (C) tgt = bdd.disj(tgt, falling_into(e, *C, falls));
			const region l = labels[edge_base[i] + j];
			body = mine ? bdd.disj(body, bdd.conj(l, tgt))
				: bdd.conj(body, bdd.disj(bdd.neg(l), tgt));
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
		region tgt = Y[e.dst];
		if (e.shift) {
			bool ok = true;
			tgt = shifted(tgt, ok);
			if (!ok) { failed = declined = true; return data_bdd::F; }
		}
		if (C) tgt = bdd.disj(tgt, falling_into(e, *C, falls));
		return check(bdd.conj(labels[edge_base[i] + j], tgt));
	}
	region falling_into(const auto& e, const std::vector<region>& C,
		region falls)
	{
		if (!e.shift) return a.rests(e.dst) ? data_bdd::F : C[e.dst];
		bool ok = true;
		const region to = shifted(C[e.dst], ok);
		if (!ok) failed = declined = true;
		return ok ? bdd.conj(falls, to) : data_bdd::F;
	}
	// As formula_regions::falling, of the streams whose codes are their bits.
	std::vector<region> falling() {
		trefs all;
		for (const auto& x : a.v) for (const auto& e : x.edges)
			all.push_back(e.label);
		std::vector<region> out;
		for (tref f : falling_comparisons<node>(all)) {
			const auto& s = w.streams[w.index.at(get_var_name<node>(
				tau::get(f).find_top(is_child<node, tau::io_var>)))];
			if (!s.modular || !s.values.empty()) continue;
			if (auto x = eval(f); x && !bdd.full) out.push_back(*x);
		}
		return out;
	}

	// The region of the values before the play from which, at each step
	// before step 0 and whatever its inputs, some outputs reach region `r`:
	// a region over the conditions alone; nullopt when the table fills.
	std::optional<region> before_start(region r) {
		// The values the sets have before step 0 decide nothing unless the
		// formula reads them there: a region that tells them apart is left
		// to the formula regions.
		for (const auto& g : w.sets) {
			std::vector<bool> qs(w.vars(), false);
			for (size_t c = 0; c < g.cells.cells(set_cells::kept); ++c)
				qs[g.cells.var(set_cells::kept, c)] = true;
			const region p = g.cells.possible(bdd);
			const region some = bdd.quantify(bdd.conj(p, r), qs, true);
			const region every = bdd.quantify(
				bdd.disj(bdd.neg(p), r), qs, false);
			if (bdd.full) {
				ran_out = !declined;
				return std::nullopt;
			}
			if (some != every) return std::nullopt;
			r = some;
		}
		for (size_t k = 1; k <= w.depth; ++k) {
			r = quantify_step(r, k, false, true);
			r = quantify_step(r, k, true, false);
		}
		if (bdd.full) {
			ran_out = !declined;
			return std::nullopt;
		}
		return r;
	}
	// Whether, at each step before step 0 and whatever its inputs, some
	// outputs reach region `r`; nullopt when the table fills.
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
	std::vector<int> priority, mover;
	std::vector<size_t> edges;
	std::vector<typename R::arena::layer> layers;
	std::vector<bool> steady;
	// the initial vertex, and whether the game may end once its start is won
	size_t init;
	bool early;
	// whether it did: the regions solve_all() gives then settle the start,
	// and say nothing about the other positions
	bool settled = false;
	// the positions of the whole game known to be won by the environment and
	// by the system, before the attractor under way
	std::vector<region> sure[2];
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
	data_game_solver(R& regions, const auto& arena,
		bool keep_strategy = false,
		std::optional<std::chrono::steady_clock::time_point> until = {},
		bool to_the_start = false)
		: r(regions), n(arena.v.size()), record(keep_strategy), preds(n),
		layers(arena.layers), steady(arena.steady), init(arena.init),
		early(to_the_start && !data_game_test_whole_game), deadline(until)
	{
		for (auto& x : sure) x.assign(n, r.bottom());
		for (size_t i = 0; i < n; ++i) {
			priority.push_back(arena.v[i].priority);
			mover.push_back(arena.v[i].mover);
			edges.push_back(arena.v[i].edges.size());
			// i grows, so a repeated edge of i can only have left i as
			// the last entry; a scan of the whole list was quadratic in a
			// target many states share
			for (const auto& e : arena.v[i].edges)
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
	// A frame that drops, when it closes, what was held after it opened.
	frame enter() { return { *this, held.size(), held_moves.size() }; }

	// Frees the nodes that neither the held regions nor those of the
	// attractor under way reach.
	void collect(const std::vector<region>& Y, const std::vector<region>& G,
		const moves_t* moves)
	{
		if constexpr (collects) r.collect([&](auto&& mark) {
			auto all = [&](const std::vector<region>& X) {
				for (region x : X) mark(x);
			};
			auto all_moves = [&](const moves_t& m) {
				for (const auto& x : m) all(x);
			};
			for (const auto* X : held) all(*X);
			for (const auto* m : held_moves) all_moves(*m);
			if (falling) all(*falling);
			all(Y);
			all(G);
			if (moves) all_moves(*moves);
		});
		if constexpr (collects)
			if (most_collections && r.bdd.collections > most_collections)
				r.failed = true;
	}

	// Empty moves for every edge of every system vertex when recording.
	moves_t no_moves() const {
		moves_t m(n);
		if (record) for (size_t i = 0; i < n; ++i)
			if (mover[i] == 1) m[i].assign(edges[i], r.bottom());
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
		auto held_here = enter();
		held.push_back(&Y), held.push_back(&G), held.push_back(&f.C);
		if (moves) held_moves.push_back(moves);
		if (!falling) {
			falling = r.falling();
			if constexpr (collects) if (r.out_of_nodes())
				falling->clear(), collect({}, {}, nullptr);
		}
		if (falling->empty() || r.failed) return false;
		held.push_back(&*falling);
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
		held.push_back(&after), held_moves.push_back(&taken);
		for (size_t i = 0; i < n; ++i) {
			after[i] = roomy([&] { return r.disj(Y[i], f.C[i]); });
			if (r.failed) return too_large();
			const bool same = r.empty(roomy([&] {
				return r.minus(after[i], Y[i]); }));
			if (r.failed) return too_large();
			if (same) continue;
			grew = true;
			if (moves && mover[i] == 1) for (size_t j = 0; j < edges[i]; ++j)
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
	// The rounds end with the first one in which no region grows, and
	// only then: a region grows only by what is not empty, so the regions
	// grow as sets and cannot cycle, and there are finitely many (see the
	// top of this file). The limits of the command bound them. `ask` is
	// called with the regions after 8, 16, 32, ... passes over the vertices
	// (first_ask) and ends the rounds when it holds, and `most` passes end
	// them as well.
	std::vector<region> attractor(int p, std::vector<region> Y,
		const std::vector<region>& G, moves_t* moves = nullptr,
		const std::function<bool(const std::vector<region>&, size_t)>& ask
			= {},
		size_t most = SIZE_MAX)
	{
		std::vector<bool> dirty(n, true);
		// the moves of a search that ends by itself stay those of its rounds
		falling_part part;
		if (moves) part.wait = 1024;
		// its set lives from round to round, so no collection may free it
		auto held_here = enter();
		held.push_back(&part.C);
		for (size_t pass = 0, next = first_ask(); !r.failed && pass < most;
			++pass)
		{
			if (ask && pass == next) {
				if (ask(Y, pass)) break;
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
				const bool recorded = moves && mover[i] == 1;
				std::vector<region> before;
				if constexpr (collects) {
					if (r.wants_collect()) collect(Y, G, moves);
					if (recorded) before = (*moves)[i];
				}
				region grown, added;
				for (;;) {
					size_t room = 0;
					if constexpr (collects) room = r.bdd.room();
					grown = r.disj(Y[i],
						r.conj(G[i], r.pre(p, i, Y, G)));
					added = r.minus(grown, Y[i]);
					if (!r.empty(added) && recorded)
						for (size_t j = 0; j < edges[i]; ++j)
							(*moves)[i][j] = r.disj((*moves)[i][j],
								r.conj(added, r.move(i, j, Y)));
					if constexpr (collects) {
						if (r.out_of_nodes()) {
							if (recorded) (*moves)[i] = before;
							collect(Y, G, moves);
							if (r.bdd.worth_redoing(room)) continue;
							// the step's regions may name freed nodes
							r.failed = true;
							added = r.bottom();
						}
					}
					break;
				}
				if (r.empty(added)) continue;
				Y[i] = std::move(grown);
				changed = true;
				for (size_t j : preds[i]) dirty[j] = true;
			}
			if (!changed) break;
		}
		return Y;
	}

	// The union of `X` and `Y`, vertex by vertex.
	std::vector<region> join(const std::vector<region>& X,
		const std::vector<region>& Y)
	{
		std::vector<region> out;
		for (size_t i = 0; i < n; ++i) out.push_back(r.disj(X[i], Y[i]));
		return out;
	}

	// Every position of the game after the layers.
	std::vector<region> everything() {
		std::vector<region> all(n, r.top());
		for (size_t i = 0; i < steady.size(); ++i)
			if (!steady[i]) all[i] = r.bottom();
		return all;
	}

	// Whether the system wins from the start when it wins from `sys`, the
	// regions after the layers, and from no other position; nullopt, failing
	// the regions, when that is not decided.
	std::optional<bool> start_won(std::vector<region> sys) {
		won w{ {}, std::move(sys), no_moves() };
		auto held_here = enter();
		held.push_back(&w.sys);
		if (!layers.empty()) {
			const bool recorded = std::exchange(record, false);
			play_layers(w);
			record = recorded;
		}
		if (r.failed) return std::nullopt;
		const auto won_there = r.reached(w.sys[init]);
		if (!won_there) r.failed = true;
		return won_there;
	}

	// Whether every move of the system from the start through the layers,
	// and the positions before it, are the same with `sys` as with every
	// position of the game. They are then the same with any set between the
	// two, so with all the positions the system wins from.
	bool same_opening(const std::vector<region>& sys) {
		won some{ {}, sys, no_moves() },
			every{ {}, everything(), no_moves() };
		auto held_here = enter();
		held.push_back(&some.sys);
		held.push_back(&every.sys);
		if (!layers.empty()) {
			play_layers(some);
			for (const auto& l : some.layers) held_moves.push_back(&l.moves);
			play_layers(every);
			for (const auto& l : every.layers)
				held_moves.push_back(&l.moves);
		}
		if (r.failed) return false;
		for (size_t l = 0; l < some.layers.size(); ++l) {
			const auto& x = some.layers[l];
			const auto& y = every.layers[l];
			// lists that go round alike are compared once round; others
			// step by step, when the layer is not long
			const size_t steps = static_cast<size_t>(layers[l].steps);
			const bool alike = x.moves.size() == y.moves.size()
				&& x.from == y.from && x.period == y.period;
			if (!alike && steps > 1024) return false;
			for (size_t left = 0;
				left < (alike ? x.moves.size() : steps); ++left)
					if (!same(x.moves[x.at(left)], y.moves[y.at(left)]))
						return false;
		}
		return same({ some.sys[init] }, { every.sys[init] });
	}

	// Whether the start is won by player `p` in the positions `Y` an
	// attractor of `p` in the subgame `G` of the whole game has found after
	// `passes` passes. `goal` is what it attracts to: the positions of the
	// top priority of `G`, which is p's, or null for positions p wins from
	// anyway. A play that comes back to the goal for ever is won by p, so all
	// of `Y` is when p can move from each goal into `Y` again; the goals it
	// cannot do that from are dropped, and `Y` is what reaches the others in
	// as many passes.
	// The strategy of a game that ends here is that of the whole game, at
	// every position the play from the start reaches: the attractor would
	// have given the positions of `Y` the same moves, no goal is dropped, and
	// the moves from the goals and those of the opening are the same with `Y`
	// as with all of `G`, so with the positions the system wins from, which
	// lie between them. When they are not, the game is solved to its end.
	bool settles(int p, const std::vector<region>* goal,
		std::vector<region> Y, const std::vector<region>& G, size_t passes)
	{
		if (record && !p) return false;
		auto held_here = enter();
		std::vector<region> goals, all, sys;
		for (const auto* X : { &Y, &goals, &all, &sys }) held.push_back(X);
		// the system's positions when those of `Y` are p's and no other is
		// known to be won
		auto with = [&](const std::vector<region>& won_now) {
			sys = join(won_now, sure[p]);
			if (!p) sys = minus(all, sys);
			return !r.failed;
		};
		all = everything();
		if (!with(Y) || start_won(sys) != (p == 1)) return false;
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
			Y = attractor(p, goals, G, nullptr, {}, passes);
			if (r.failed || !with(Y) || start_won(sys) != (p == 1))
				return false;
		}
		if (!record) return !r.failed;
		// the edges of the system's vertices are those with a list of moves
		const moves_t plays = no_moves();
		if (goal) for (size_t i = 0; i < n; ++i) {
			if (plays[i].empty() || r.empty((*goal)[i])) continue;
			for (size_t j = 0; j < plays[i].size(); ++j) {
				const region in = roomy([&] { return r.move(i, j, Y); });
				if (r.failed || !same({ in }, { r.move(i, j, G) }))
					return false;
			}
		}
		return same_opening(sys) && !r.failed;
	}

	// settles(), which leaves the regions as it found them when it gives no
	// answer: a table it filled, or a question it could not decide, is not
	// the game's.
	bool ends_with(int p, const std::vector<region>* goal,
		const std::vector<region>& Y, const std::vector<region>& G,
		const moves_t* moves, size_t passes)
	{
		auto held_here = enter();
		for (const auto* X : { &Y, &G }) held.push_back(X);
		for (const auto& x : sure) held.push_back(&x);
		if (moves) held_moves.push_back(moves);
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
				collect({}, {}, nullptr);
				r.ran_out = false;
			}
		}
		return settled;
	}

	// `X` minus `Y`, vertex by vertex.
	std::vector<region> minus(const std::vector<region>& X,
		const std::vector<region>& Y)
	{
		std::vector<region> out;
		for (size_t i = 0; i < n; ++i) out.push_back(r.minus(X[i], Y[i]));
		return out;
	}

	// The regions of the subgame `G` won by the environment and by the
	// system, with the system's strategy when recording. `whole` says that
	// who wins a position of `G` wins it in the whole game: `G` is all of it
	// but positions already won.
	won solve(const std::vector<region>& G, bool whole = false) {
		auto held_here = enter();
		held.push_back(&G);
		const std::vector<region> none(n, r.bottom());
		int top = -1;
		for (size_t i = 0; i < n; ++i)
			if (!r.empty(G[i])) top = std::max(top, priority[i]);
		if (top < 0 || r.failed) return { none, none, no_moves() };
		const int p = top & 1;
		std::vector<region> U(n, r.bottom());
		for (size_t i = 0; i < n; ++i)
			if (priority[i] == top) U[i] = G[i];
		moves_t attracted = no_moves();
		held.push_back(&U);
		held_moves.push_back(&attracted);
		using ask_t = std::function<bool(const std::vector<region>&, size_t)>;
		moves_t* const into_top = record && p ? &attracted : nullptr;
		auto A = attractor(p, U, G, into_top, whole && early
			? ask_t([&](const std::vector<region>& Y, size_t passes) {
				return early && ends_with(p, &U, Y, G, into_top, passes); })
			: ask_t{});
		// the moves of the system from the goals, into any position of `G`;
		// a vertex of the environment has no list of them
		auto from_goals = [&](moves_t& to) {
			for (size_t i = 0; i < n; ++i)
				if (!to[i].empty() && !r.empty(U[i]))
					for (size_t j = 0; j < to[i].size(); ++j)
						to[i][j] = r.disj(to[i][j],
							r.conj(U[i], r.move(i, j, G)));
		};
		if (settled) {
			won out{ none, none, std::move(attracted) };
			out.sys = p ? join(A, sure[1])
				: minus(everything(), join(A, sure[0]));
			if (record) from_goals(out.moves);
			return out;
		}
		auto sub = solve(minus(G, A));
		if (r.failed) return { none, none, no_moves() };
		held.push_back(&sub.env);
		held.push_back(&sub.sys);
		held_moves.push_back(&sub.moves);
		auto& lost = p ? sub.env : sub.sys;
		if (empty(lost)) {
			if (!p) return { G, none, no_moves() };
			won all{ none, G, std::move(sub.moves) };
			if (record) {
				add_moves(all.moves, attracted);
				from_goals(all.moves);
			}
			return all;
		}
		moves_t kept = no_moves();
		held_moves.push_back(&kept);
		moves_t* const into_lost = record && !p ? &kept : nullptr;
		auto B = attractor(1 - p, lost, G, into_lost, whole && early
			? ask_t([&](const std::vector<region>& Y, size_t passes) {
				return early && ends_with(1 - p, nullptr, Y, G, into_lost,
					passes); })
			: ask_t{});
		if (settled) {
			won out{ none, none, std::move(sub.moves) };
			out.sys = !p ? join(B, sure[1])
				: minus(everything(), join(B, sure[0]));
			if (into_lost) add_moves(out.moves, kept);
			return out;
		}
		held.push_back(&B);
		if (whole) sure[1 - p] = join(sure[1 - p], B);
		auto rest = solve(minus(G, B), whole);
		if (r.failed) return { none, none, no_moves() };
		if (settled) {
			if (record && !p) {
				add_moves(rest.moves, sub.moves);
				add_moves(rest.moves, kept);
			}
			return rest;
		}
		auto& theirs = p ? rest.env : rest.sys;
		for (size_t i = 0; i < n; ++i) theirs[i] = r.disj(theirs[i], B[i]);
		if (record && !p) {
			add_moves(rest.moves, sub.moves);
			add_moves(rest.moves, kept);
		}
		return rest;
	}

	// The solution of the whole game, or of its start when `settled`; nullopt
	// when undecided.
	std::optional<won> solve_all() {
		const std::vector<region> all = everything();
		for (const auto& x : sure) held.push_back(&x);
		auto w = solve(all, true);
		if (!layers.empty() && !r.failed) play_layers(w);
		if (r.failed) return std::nullopt;
		return w;
	}

	// What `f` gives, asked again after the nodes nothing holds are freed
	// when it ran out of them.
	region roomy(auto&& f) {
		if constexpr (!collects) return f();
		else for (;;) {
			if (r.wants_collect()) collect({}, {}, nullptr);
			const size_t room = r.bdd.room();
			const region x = f();
			if (!r.out_of_nodes()) return x;
			collect({}, {}, nullptr);
			if (r.bdd.worth_redoing(room)) continue;
			r.failed = true;
			return r.bottom();
		}
	}
	// Whether two lists of regions hold the same positions.
	bool same(const std::vector<region>& X, const std::vector<region>& Y) {
		for (size_t i = 0; i < X.size(); ++i) {
			if (X[i] == Y[i]) continue;
			// a region over codes has one name
			if constexpr (collects) return false;
			else if (!r.empty(r.minus(X[i], Y[i]))
				|| !r.empty(r.minus(Y[i], X[i]))) return false;
		}
		return !r.failed;
	}

	// Takes `w` from the regions after the layers back to those of the first
	// step. A step takes the regions after it to those before it, the same
	// way at each step of a layer, so once the regions of a layer are those
	// of an earlier step of it again, they go round, and the steps left are
	// those past the last whole round. There are finitely many regions (see
	// the top of this file), so that happens in a layer long enough.
	void play_layers(won& w) {
		auto held_here = enter();
		const std::vector<region> all(n, r.top());
		// the regions of the system before the step met last, of its system
		// vertices, and before the step the later ones are compared with
		std::vector<region> before = std::move(w.sys);
		std::vector<region> chosen(n, r.bottom()), marked;
		held.push_back(&before);
		held.push_back(&chosen);
		held.push_back(&marked);
		held_moves.push_back(&w.moves);
		w.layers.resize(layers.size());
		for (auto& layer : w.layers) held_moves.push_back(&layer.moves);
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
					if (recorded) for (size_t j = 0; j < edges[s]; ++j)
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

// The value an input stream of type `tid` takes before step 0: 0, which
// for a stream read through an order (`order`) is its zero constant, since
// an order has no 0 below its points.
template <NodeType node>
static tref input_before_start(size_t tid, bool order) {
	tref zero = order ? pack_zero_constant<node>(tid) : nullptr;
	return zero ? zero : build_bf_f_type<node>(tid);
}

// The value an output stream of type `tid` takes at a step whose move leaves
// it free (the solution of the move's constraint gives it none, or the play
// is at a sink): 0, which for a type whose values are the points of an
// order (qlt) is its zero constant. The typed 0 is no point there:
// `o1[t]:qlt != 0` folds to T and is no part of the constraint, so nothing
// else keeps the output off it.
template <NodeType node>
static tref free_output_value(size_t tid) {
	tref zero = pack_type_is_non_aba_omcat<node>(tid)
		? pack_zero_constant<node>(tid) : nullptr;
	return zero ? zero : build_bf_f_type<node>(tid);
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
// whatever the inputs of those steps are. Without a view every such input is
// 0 (input_before_start); the Mealy view (play) takes them from a solution of
// its history, which for a class-coded input states only its class, so
// there an input before step 0 is some value of the start's code.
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

	// `own`: a bit in which the game remembers what is asked
	// (is_remembered_bit_name), which the strategy keeps to itself
	struct stream {
		std::string name;
		size_t tid = 0;
		bool input = false, own = false;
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

	// The Mealy view (code_strategy::build_mealy), which `step` then
	// plays: a machine over the atoms of the view, each edge a guard on
	// the atoms of the inputs, the atoms the outputs meet and the next
	// state; null when no view was built.
	struct mealy_edge {
		std::vector<std::pair<size_t, int8_t>> guard;
		std::vector<size_t> out;
		size_t dst = 0;
	};
	std::shared_ptr<ltl_aba_solution<node>> view;
	std::vector<std::vector<mealy_edge>> machine;
	// The strategy is the machine of the view itself: vertex q, where a step
	// starts, is its state q (strategy_of_machine).
	bool vertex_is_state = false;

	virtual ~data_game_strategy() = default;

	// Where a play of the game is: all that a step changes. A strategy is
	// the solved game and stays as it is, so several runs can play one; each
	// player keeps its own place (data_game_step_provider).
	struct place {
		size_t at = 0;
		size_t played = 0; // the steps played
		// whether the values before the first step are known
		bool ready = false;
		// of the Mealy view, where the play goes by it
		std::optional<size_t> state;
		// before[s][k-1]: the value of stream s at step -k
		std::vector<std::vector<htref>> before;
		// kept[s][k-1]: the value of a stream of its own k steps back
		std::map<size_t, std::vector<htref>> kept;
		// the inputs that the step played last did not ask for (known_at)
		std::set<size_t> unasked = {};
	};

	// Where a play starts: at the initial vertex, from the values start_from
	// was given, or, without them, from values the first step chooses. It goes
	// by the Mealy view, when there is one and not @p by_moves: the view has one
	// move for each case, so a play with wishes chooses among the moves.
	place opening(bool by_moves = false) const {
		return { init, 0, before_given.has_value(),
			!by_moves && !machine.empty()
				? std::optional(view->aut.initial_state) : std::nullopt,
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
		before_given.emplace(streams.size());
		for (size_t s = 0; s < streams.size(); ++s)
			for (size_t k = 1; k <= depth; ++k)
				(*before_given)[s].push_back(tau::geth(win[s][k]));
		return r.with_value(true);
	}

	// The value of stream `s` `k` steps before the first step played,
	// nullptr before the play at `p` has started.
	static tref value_before(const place& p, size_t s, size_t k) {
		if (!p.ready || s >= p.before.size() || k == 0
			|| k > p.before[s].size()) return nullptr;
		return p.before[s][k - 1]->get();
	}

	// The name of the place that a play stands at, 0 at the start: a state of the
	// Mealy view where the play goes by it, else a vertex of the game.
	size_t state(const place& p) const {
		return p.state ? *p.state : vertex_is_state ? p.at
			: p.at == init ? 0 : p.at + (p.at < init);
	}

	// The names of the input streams whose values at step `t`, the one after
	// `p`, can matter: at a later step, or at that one with the values that
	// `get` has of the steps before it. Without `get` those do not count.
	std::set<std::string> reads(const place& p, const value_fn& get = {},
		int_t t = 0)
	{
		using tau = tree<node>;
		std::set<std::string> names;
		if (!p.state) {
			window w(streams.size(), std::vector<tref>(depth + 1, nullptr));
			if (get) for (size_t s = 0; s < streams.size(); ++s)
				for (size_t k = 1; k <= depth; ++k)
					w[s][k] = value_at(p, get, s, k, t);
			const auto asked = inputs_asked(p, [&](size_t i) {
				return get ? reads_now(i, w)
					: std::vector<bool>(streams.size(), true); });
			for (size_t s = 0; s < streams.size(); ++s)
				if (asked[s]) names.insert(streams[s].name);
			return names;
		}
		// many edges read few atoms
		std::vector<bool> read(view->atoms.size());
		for (const auto& e : machine[*p.state]) {
			for (auto [a, _] : e.guard) read[a] = true;
			for (size_t a : e.out) read[a] = true;
		}
		for (size_t a = 0; a < read.size(); ++a) if (read[a])
			for (tref x : tau::get(view->atoms[a].first).select_top(
				is_child<node, tau::io_var>))
				if (get_io_var_shift<node>(x) == 0) {
					auto it = index.find(get_var_name<node>(x));
					if (it != index.end() && streams[it->second].input)
						names.insert(it->first);
				}
		return names;
	}

	// The outputs of absolute step `t`, keyed like the solver keys them,
	// played from `p`, which moves on. After an error `p` can be anywhere
	// between: the player goes back to a copy. `wishes` are values for
	// outputs of the step: each is taken where a move is left with it and
	// with those before it. A play by the Mealy view takes none (opening).
	result<values> step(place& p, const value_fn& get, int_t t,
		const solver_fn& solve,
		const std::vector<std::pair<std::string, tref>>& wishes = {})
	{
		// The game's atoms already have their widths. Keep them through
		// the choice of each value and the check of the resulting move.
		[[maybe_unused]] pack_own_width_scopes<node> widths;
		if (p.state) return play(p, get, t, solve);
		result<values> r;
		TAU_TRY(window w, known_at(p, get, t, solve));
		TAU_TRY_VOID(take_inputs(p, w));
		size_t& at = p.at;
		// at a sink the play is decided and every value keeps it won
		const bool sink = v[at].picks != 1;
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
				TAU_TRY(const auto kept, left(s, x));
				if (!kept) continue;
			}
			w[s][0] = x;
		}
		const auto outputs = outputs_in_order();
		// What is chosen at a vertex hangs on the values it reads alone, but for
		// a wish and a rule that reads the number of the step (own_rule). So what
		// was chosen there is not asked for again.
		choice now{ at, {}, {} };
		const bool same = !sink && wishes.empty() && std::ranges::none_of(outputs,
			[&](size_t s) { return own_rule(s); });
		if (same) for (size_t i = 0; i < slots_at(at).size(); ++i)
			if (tref x = w[i / (depth + 1)][i % (depth + 1)]; slots_at(at)[i])
				now.read.push_back(x ? tau::geth(x) : nullptr);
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
			if (!sink) {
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
				// an output with a rule of its own is not taken from the others
				for (size_t s2 : outputs) {
					if (w[s2][0] || (s2 != s && (!together() || own_rule(s))))
						continue;
					const auto it = sol->find(asked_output(s2));
					if (it != sol->end()) w[s2][0] = it->second;
					else w[s2][0] = free_output_value<node>(streams[s2].tid);
				}
			}
			else w[s][0] = free_output_value<node>(streams[s].tid);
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
		if (sink) return r.with_value(std::move(out));
		for (size_t j = 0; j < v[at].dst.size(); ++j) {
			TAU_TRY(auto holds, holds_move(at, j, w));
			if (!holds) return r.with_error(code::solver_error,
				"the data game strategy cannot read a move");
			if (*holds) {
				at = follow(v[at].dst[j]);
				++p.played;
				return r.with_value(std::move(out));
			}
		}
		return r.with_error(code::internal_error,
			"the outputs take no move of the data game strategy");
	}

	// The outputs that the moves leave at step `t` to a play that stands at `p`,
	// at most `most` answers. Each output that a user can see runs through its
	// values in the order of choice, the one with the last name first, so the first
	// answer is the one step() plays without a wish. An input that the step reads and
	// `get` has no value of runs through its values as well, before the outputs.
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
		// the values of open[i] and of those after it
		const std::function<result<void>(size_t, place)> from =
			[&](size_t i, place at) -> result<void>
		{
			result<void> r;
			if (i == inputs) TAU_TRY_VOID(take_inputs(at, w));
			if (i == open.size()) return all.push_back(chosen), r.with_value();
			const auto& of = streams[open[i]];
			tref& value = w[open[i]][0];
			const tref x = asked_output(open[i]), key = of.input
				? build_in_var_at_n<node>(of.name, t, of.tid)
				: build_out_var_at_n<node>(of.name, t, of.tid);
			tref rest = tau::_T();
			trefs first;
			if (!of.input && v[at.at].picks == 1) {
				TAU_TRY(rest, values_left(at.at, w, open[i], x));
				first = points_in_order(at, w, open[i], t);
			}
			std::ranges::reverse(first);
			while (all.size() < most) {
				poll_limits();
				const bool by_rule = !first.empty();
				TAU_TRY(const auto sol, solve(by_rule ? tau::build_wff_and(rest,
					tau::build_bf_eq(x, first.back())) : rest, 0));
				if (by_rule) first.pop_back();
				if (!sol && by_rule) continue;
				if (!sol) break;
				const auto it = sol->find(x);
				value = it != sol->end() ? it->second
					: free_output_value<node>(of.tid);
				chosen.insert_or_assign(key, value);
				rest = tau::build_wff_and(rest, tau::build_wff_neg(
					tau::build_bf_eq(x, value)));
				TAU_TRY_VOID(from(i + 1, at));
			}
			value = nullptr;
			return r.with_value();
		};
		TAU_TRY_VOID(from(0, std::move(p)));
		return r.with_value(std::move(all));
	}

protected:
	// w[s][k]: the value of stream s at step t-k, nullptr for an output of
	// step t before it is chosen
	using window = std::vector<std::vector<tref>>;

	// The value that stream `s` had `k` steps before step `t` of a play at `p`,
	// nullptr where it is not known.
	tref value_at(const place& p, const value_fn& get, size_t s, size_t k,
		int_t t) const
	{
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
		auto& before = p.before;
		if (!p.ready) {
			// each value before step 0 is 0 where that leaves an answer, so
			// they are chosen one by one only where 0 for all does not
			window zeros(streams.size(), std::vector<tref>(depth + 1, nullptr));
			for (size_t s = 0; s < streams.size(); ++s)
				std::fill(zeros[s].begin() + 1, zeros[s].end(),
					input_before_start<node>(streams[s].tid,
						pack_type_is_dense_order<node>(streams[s].tid)));
			TAU_TRY(const auto won, won_from(zeros));
			if (won && *won) {
				before.assign(streams.size(), {});
				for (size_t s = 0; s < streams.size(); ++s)
					for (size_t k = 1; k <= depth; ++k)
						before[s].push_back(tau::geth(zeros[s][k]));
			} else {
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
		const window from_before = w;
		p.unasked.clear();
		std::optional<std::vector<bool>> matters;
		for (size_t s = 0; s < streams.size(); ++s) {
			if (!streams[s].input || (w[s][0] = value_at(p, get, s, 0, t))
				|| !d.slots[s * (depth + 1)]) continue;
			// An input that does not matter beside those values was not asked
			// for (reads): any value does for it.
			if (!matters) matters = read_by(d.now, [&](size_t i) {
				return reads_now(i, from_before); });
			if (!(*matters)[s]) {
				p.unasked.insert(s);
				w[s][0] = input_before_start<node>(streams[s].tid,
					pack_type_is_dense_order<node>(streams[s].tid));
			}
			else if (unknown) unknown->push_back(s);
			else return r.with_error(code::internal_error, missing(s, 0));
		}
		return r.with_value(std::move(w));
	}

	// Moves `p` along the edge that the inputs in `w` take.
	result<void> take_inputs(place& p, const window& w) {
		result<void> r;
		if (v[p.at].picks != 0) return r.with_value();
		for (size_t j = 0; j < v[p.at].dst.size(); ++j) {
			TAU_TRY(auto holds, holds_label(p.at, j, w));
			if (!holds) return r.with_error(code::solver_error,
				"the data game strategy cannot read an edge label");
			if (*holds) return p.at = follow(v[p.at].dst[j]), r.with_value();
		}
		return r.with_error(code::internal_error,
			"the data game strategy has no edge for the inputs");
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

	// One step of the Mealy view: the values before step 0 solve the
	// view's history, the first edge whose guard the inputs meet gives
	// the atoms the outputs are solved for.
	result<values> play(place& p, const value_fn& get, int_t t,
		const solver_fn& solve)
	{
		using tau = tree<node>;
		result<values> r;
		auto& before = p.before;
		if (!p.ready) {
			before.assign(streams.size(), {});
			for (size_t s = 0; s < streams.size(); ++s)
				for (size_t k = 1; k <= depth; ++k)
					before[s].push_back(tau::geth(
						build_bf_f_type<node>(streams[s].tid)));
			if (!view->history.empty()) {
				TAU_TRY(auto sol, solve(tau::build_wff_and(view->history), 0));
				if (!sol) return r.with_error(code::internal_error,
					"the data game strategy found no values before "
					"step 0");
				for (size_t s = 0; s < streams.size(); ++s)
					for (size_t k = 1; k <= depth; ++k) {
						const auto& x = streams[s];
						tref key = x.input ? build_in_var_at_n<node>(
							x.name, -(int_t)k, x.tid)
							: build_out_var_at_n<node>(x.name,
								-(int_t)k, x.tid);
						if (auto it = sol->find(key); it != sol->end())
							before[s][k - 1] = tau::geth(it->second);
					}
			}
			p.state = view->aut.initial_state;
			p.ready = true;
		}
		// an atom with every value of the window in place, the outputs of
		// step t left as the variables of that step
		std::string missing;
		auto ground = [&](tref f) -> tref {
			subtree_map<node, tref> m;
			for (tref x : tau::get(f).select_top(
				is_child<node, tau::io_var>))
			{
				const size_t s = index.at(get_var_name<node>(x));
				const auto& st = streams[s];
				const int_t time = t - get_io_var_shift<node>(x);
				tref val = time < 0 ? before[s][(size_t)(-time - 1)]->get()
					: time == t && !st.input ? build_out_var_at_n<node>(
						st.name, t, st.tid)
					: get(st.name, st.tid, st.input, time);
				if (!val) { missing = st.name; return nullptr; }
				m.emplace(x, tau::trim(val));
			}
			return rewriter::replace<node>(f, m);
		};
		std::map<size_t, bool> truth;
		for (const auto& e : machine[*p.state]) {
			bool holds = true;
			for (auto [a, sign] : e.guard) {
				auto it = truth.find(a);
				if (it == truth.end()) {
					tref g = ground(view->atoms[a].first);
					if (!g) return r.with_error(code::internal_error,
						"the data game strategy reads the unknown value "
						"of " + missing);
					auto n = normalize_non_temp<node>(g);
					if (!n.has_value() || !n.value()
						|| (!tau::get(n.value()).equals_T()
						&& !tau::get(n.value()).equals_F()))
					{
						r.merge(std::move(n));
						return r.with_error(code::solver_error,
							"the data game strategy cannot compare "
							"the values");
					}
					bool is_t = tau::get(n.value()).equals_T();
					r.append(std::move(n).report());
					it = truth.emplace(a, is_t).first;
				}
				if (it->second != (sign > 0)) { holds = false; break; }
			}
			if (!holds) continue;
			values out;
			trefs parts;
			if (!e.out.empty()) {
				for (size_t a : e.out) {
					tref g = ground(view->atoms[a].first);
					if (!g) return r.with_error(code::internal_error,
						"the data game strategy reads the unknown value "
						"of " + missing);
					parts.push_back(g);
				}
				TAU_TRY(auto sol, solve(tau::build_wff_and(parts), t));
				if (!sol) return r.with_error(code::internal_error,
					"the data game strategy has no outputs in its move");
				out = std::move(*sol);
			}
			bool filled = false;
			for (size_t s = 0; s < streams.size(); ++s)
				if (!streams[s].input) {
					tref key = build_out_var_at_n<node>(streams[s].name, t,
						streams[s].tid);
					if (!out.contains(key)) {
						out.emplace(key,
							free_output_value<node>(streams[s].tid));
						filled = true;
					}
				}
			// the value an output the solution leaves free takes must
			// keep the atoms of the move, as the solved values do
			if (filled && !parts.empty()) {
				auto n = normalize_non_temp<node>(rewriter::replace<node>(
					tau::build_wff_and(parts), out));
				const bool kept = n.has_value() && n.value()
					&& tau::get(n.value()).equals_T();
				if (!kept) {
					r.merge(std::move(n));
					return r.with_error(code::internal_error,
						"the data game strategy gives an output its "
						"move leaves free a value the move excludes");
				}
				r.append(std::move(n).report());
			}
			p.state = e.dst;
			return r.with_value(std::move(out));
		}
		return r.with_error(code::internal_error,
			"the data game strategy has no edge for the inputs");
	}
	// whether the initial vertex is won from the values of `w` before the
	// first step
	virtual result<std::optional<bool>> won_from(const window& w) = 0;
	// rebuilds the Mealy view, if any, to start from the values of `w`
	virtual result<bool> restart_view(const window& w)
		{ (void)w; return result<bool>{true}; }
	// whether the label of edge `j` of environment vertex `i` holds
	virtual result<std::optional<bool>> holds_label(size_t i, size_t j,
		const window& w) = 0;
	// whether move `j` of system vertex `i` holds
	virtual result<std::optional<bool>> holds_move(size_t i, size_t j,
		const window& w) = 0;
	// Stream `s` in the questions of a step: the same name at every step, so what a
	// step asks as one before it did is answered already.
	tref asked_output(size_t s) const {
		return build_out_var_at_n<node>(streams[s].name, 0, streams[s].tid); }
	// The values the moves of system vertex `i` leave to output `s` of the step,
	// said of `x`, asked_output(s): some move is left for just these,
	// the values `w` has, and some values of the outputs it has none for. Where
	// the strategy speaks of the outputs `together`, the formula names the
	// others too, and its solutions are the moves.
	virtual result<tref> values_left(size_t i, const window& w, size_t s,
		tref x) = 0;
	virtual bool together() const { return true; }
	// The first number among them, of 0, 1, 2, ... and then -1, -2, ...
	// (nearest_number), where the strategy knows it without a solver, else nullptr.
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
	// The outputs in the order in which a step chooses them: by their names, a
	// stream of the strategy's own last.
	std::vector<size_t> outputs_in_order() const {
		std::map<std::tuple<bool, bool, size_t, std::string>, size_t> sorted;
		for (size_t s = 0; s < streams.size(); ++s) if (!streams[s].input) {
			const auto& x = streams[s];
			const bool own = own_rule(s);
			sorted.emplace(std::tuple{ x.own, !own, own ? x.name.size() : 0,
				x.name }, s);
		}
		std::vector<size_t> out;
		for (const auto& [_, s] : sorted) out.push_back(s);
		return out;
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

	// What is read without a view: `slots` by the step after `p`, asked[s],
	// whether that step or one it can lead to reads the value stream s has at
	// it, and later[s], whether a later one does; `now`, the vertices of the
	// step.
	struct slot_reads {
		std::vector<bool> slots, asked, later;
		std::vector<size_t> now = {};
	};
	// Per stream, whether it is an input that the step after `p` asks for: a later
	// step reads it, or this one, where `read(i)` says that vertex i does.
	template <typename Read>
	std::vector<bool> inputs_asked(const place& p, Read&& read) const {
		const auto d = direct_reads(p);
		std::vector<bool> asked(streams.size()), here(streams.size());
		for (size_t s = 0; s < streams.size(); ++s) if (streams[s].input)
			asked[s] = d.later[s], here[s] = d.asked[s] && !d.later[s];
		if (std::ranges::find(here, true) == here.end()) return asked;
		const auto now = read_by(d.now, read);
		for (size_t s = 0; s < streams.size(); ++s)
			if (here[s] && now[s]) asked[s] = true;
		return asked;
	}
	slot_reads direct_reads(const place& p) const {
		const size_t row = depth + 1;
		slot_reads d{ std::vector<bool>(streams.size() * row),
			std::vector<bool>(streams.size()),
			std::vector<bool>(streams.size()) };
		std::set<size_t> from{ p.at };
		for (size_t ahead = 0; ahead < row && !from.empty(); ++ahead) {
			auto read = [&](size_t i) {
				const auto& of = slots_at(i);
				for (size_t s = 0; s < streams.size(); ++s)
					if (of[s * row + ahead]) {
						d.asked[s] = true;
						if (ahead) d.later[s] = true;
					}
				if (ahead) return;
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
	// The value `sol` gives `var`, 0 when it gives none.
	static tref value_of(const values& sol, tref var, size_t tid) {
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
		// the edges of a vertex by the class they lead to, in their order
		auto edges = [&](size_t i) {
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
			return out;
		};
		// at first one class for each player, and each sink by itself
		for (size_t i = 0; i < v.size(); ++i) of[i] = v[i].picks < 0
			&& this->follow(i) == i ? 3 + i : static_cast<size_t>(v[i].picks + 1);
		for (size_t classes = 0; ; ) {
			std::map<std::pair<size_t, edge_list>, size_t> ids;
			std::vector<size_t> next(v.size());
			for (size_t i = 0; i < v.size(); ++i) {
				edge_list to = edges(i);
				std::ranges::sort(to);
				next[i] = ids.try_emplace({ of[i], std::move(to) }, i)
					.first->second;
			}
			if (bdd.full) return;
			of = std::move(next);
			if (ids.size() == classes) break;
			classes = ids.size();
		}
		// a class is named by its first vertex now
		std::vector<edge_list> all;
		for (size_t i = 0; i < v.size(); ++i) all.push_back(edges(i));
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
	// by vertex or one of the two above, whether they read slot (s, k), at
	// s * (depth + 1) + k
	std::map<size_t, std::vector<bool>> slots_read;
	// by vertex, output and the slots without a value (left_to)
	std::map<std::tuple<size_t, size_t, std::vector<bool>>, data_bdd::id>
		regions_left;

	// The functions of `which`.
	std::vector<data_bdd::id> functions(size_t which) const {
		std::vector<data_bdd::id> out;
		auto add = [&](const std::vector<data_bdd::id>& fs) {
			out.insert(out.end(), fs.begin(), fs.end()); };
		if (which == before_start || which == anywhere)
			out.push_back(won_init);
		if (which == anywhere) {
			for (const auto& fs : labels) add(fs);
			for (const auto& fs : moves) add(fs);
		} else if (which != before_start) {
			if (which < labels.size()) add(labels[which]);
			if (which < moves.size()) add(moves[which]);
		}
		return out;
	}

	// The variables the functions of `which` read, each node walked once.
	std::set<uint32_t> variables_read(size_t which) const {
		std::set<uint32_t> out;
		std::vector<bool> seen(bdd.nodes.size(), false);
		std::vector<data_bdd::id> todo = functions(which);
		while (!todo.empty()) {
			const data_bdd::id n = todo.back();
			todo.pop_back();
			if (n <= data_bdd::T || seen[n]) continue;
			seen[n] = true;
			const auto& x = bdd.nodes[n];
			out.insert(x.var);
			todo.push_back(x.lo), todo.push_back(x.hi);
		}
		return out;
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
		for (uint32_t x : variables_read(i)) slots_of(x,
			[&](size_t s, size_t k) { read[s * row + k] = true; });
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

	// `win` without the values that no function of `which` reads. What code a value
	// has is asked by comparing it with the others: a rule that looks a hundred steps
	// back has five thousand pairs, also at a step where it says nothing. And whether a
	// value of type tau is 0, 1 or equal to another is a question about all runs of a
	// specification, which can take any time: the updates a run was given are such
	// values, and few games compare them. The places in an order and the cells of sets
	// are told by all their values.
	window values_read(const window& win, size_t which) {
		auto asks = [&](size_t s) { return !w.streams[s].order
			&& w.streams[s].set == SIZE_MAX; };
		bool any = false;
		for (size_t s = 0; s < streams.size(); ++s) any = any || asks(s);
		if (!any) return win;
		const size_t row = w.depth + 1;
		auto [at, fresh] = slots_read.try_emplace(which);
		if (fresh) {
			at->second.assign(streams.size() * row, false);
			for (uint32_t x : variables_read(which)) slots_of(x,
				[&](size_t s, size_t k) { at->second[s * row + k] = true; });
			// a value read further back at a later step is kept until then
			if (which == anywhere)
				for (size_t s = 0; s < streams.size(); ++s)
					for (size_t k = row - 1; k > 1; --k)
						if (at->second[s * row + k])
							at->second[s * row + k - 1] = true;
		}
		window out = win;
		for (size_t s = 0; s < out.size(); ++s) if (asks(s))
			for (size_t k = 0; k < out[s].size(); ++k)
				if (!at->second[s * row + k]) out[s][k] = nullptr;
		return out;
	}

	result<std::optional<bool>> won_from(const window& win) override {
		result<std::optional<bool>> r;
		TAU_TRY(auto bits, encode(values_read(win, before_start), true));
		if (!bits) return r.with_value(std::nullopt);
		return r.with_value(eval(won_init, *bits));
	}

	result<bool> restart_view(const window& win) override {
		result<bool> r;
		if (!this->view) return r.with_value(true);
		this->view = nullptr;
		this->machine.clear();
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
		auto n = normalize_non_temp<node>(tau::build_bf_eq(x, y));
		if (!n.has_value() || !n.value()) {
			rep.append(std::move(n).report());
			return std::nullopt;
		}
		const auto& t = tau::get(n.value());
		std::optional<bool> out;
		if (t.equals_T()) out = true;
		else if (t.equals_F()) out = false;
		rep.append(std::move(n).report());
		return out;
	}

	// Whether the moves can tell the constant `c`, 0 or 1, from the other values
	// that stream `s` has codes for.
	bool constant_counts(size_t s, size_t c) const {
		const auto& x = w.streams[s];
		return x.two || x.orbit || w.named.contains(x.tid)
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
		auto drop = [&]() { r.append(std::move(rep)); rep.clear(); };
		std::vector<int> bits(w.vars(), -1);
		std::map<size_t, std::vector<std::pair<tref, size_t>>> seen;
		// a game that names no stream has no values
		for (size_t k = 0; !win.empty() && k < win[0].size(); ++k)
			for (size_t s = 0; s < streams.size(); ++s) {
				tref x = win[s][k];
				if (!x) continue;
				const size_t tid = streams[s].tid;
				const auto& ws = w.streams[s];
				size_t c;
				if (ws.order || ws.set != SIZE_MAX) continue;
				if (ws.modular) {
					auto digits = pack_modular_bits<node>(tid, x);
					if (!digits || digits->size() > 64)
						return r.with_value(std::nullopt);
					uint64_t v;
					bits_to_words(*digits, { &v, 1 });
					for (size_t b = 0; b < ws.width; ++b)
						bits[w.var(s, k, b)] = (int)(v >> b & 1);
					continue;
				}
				if (!ws.classes.empty()) {
					// the class: which of its comparisons the value holds
					std::vector<bool> h;
					for (const auto& sh : ws.shapes) {
						auto n = normalize_non_temp<node>(
							ws.template at<node>(sh->get(), x));
						if (!n.has_value() || !n.value()) {
							r.append(std::move(n).report());
							return r.with_value(std::nullopt);
						}
						const auto& t = tau::get(n.value());
						const bool known = t.equals_T() || t.equals_F();
						h.push_back(t.equals_T());
						r.append(std::move(n).report());
						if (!known) return r.with_value(std::nullopt);
					}
					c = 0;
					while (c < ws.holds.size() && ws.holds[c] != h) ++c;
					if (c == ws.holds.size()) return r.with_value(std::nullopt);
					for (size_t b = 0; b < ws.width; ++b)
						bits[w.var(s, k, b)] = (int)(c >> b & 1);
					continue;
				}
				if (!ws.values.empty()) {
					c = ws.values.size();
					for (size_t j = 0; j < ws.values.size(); ++j) {
						auto eq = same(x, ws.values[j]->get());
						if (!eq) { drop(); return r.with_value(std::nullopt); }
						if (*eq) { c = j; break; }
					}
					if (c == ws.values.size()) return r.with_value(std::nullopt);
					for (size_t b = 0; b < ws.width; ++b)
						bits[w.var(s, k, b)] = (int)(c >> b & 1);
					continue;
				}
				std::optional<size_t> point;
				if (w.named.contains(tid))
					for (size_t j = 0; j < w.named_count(tid) && !point; ++j) {
						auto eq = same(x,
							w.template named_value<node>(tid, j));
						if (!eq) { drop(); return r.with_value(std::nullopt); }
						if (*eq) point = j;
					}
				if (point) {
					for (size_t b = 0; b < ws.width; ++b)
						bits[w.var(s, k, b)] = (int)(*point >> b & 1);
					continue;
				}
				auto is = [&](size_t v, tref k) -> std::optional<bool> {
					if (!exact && !constant_counts(s, v)) return false;
					return same(x, k);
				};
				auto one = is(1, build_bf_t_type<node>(tid));
				if (!one) { drop(); return r.with_value(std::nullopt); }
				if (ws.two) c = *one ? 1 : 0;
				else if (*one) c = ws.orbit ? size_t{1} << (ws.width - 1) : 1;
				else {
					auto zero = is(0, build_bf_f_type<node>(tid));
					if (!zero) { drop(); return r.with_value(std::nullopt); }
					if (*zero) c = 0;
					else {
						auto& reps = seen[tid];
						const size_t fresh = reps.size()
							+ (ws.orbit ? 1 : w.named_count(tid));
						c = fresh;
						for (auto& [y, cy] : reps) {
							auto eq = same(x, y);
							if (!eq) { drop(); return r.with_value(std::nullopt); }
							if (*eq) { c = cy; break; }
							if (!ws.orbit) continue;
							TAU_TRY(tref neg_y, complement(y));
							auto neq = same(x, neg_y);
							if (!neq) { drop(); return r.with_value(std::nullopt); }
							if (*neq) {
								c = cy | size_t{1} << (ws.width - 1);
								break;
							}
						}
						if (c == fresh) reps.emplace_back(x, c);
					}
				}
				for (size_t b = 0; b < ws.width; ++b)
					bits[w.var(s, k, b)] = (int)(c >> b & 1);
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
			// an orbit code: the pair and the value in it
			const size_t side = ws.orbit ? c >> (ws.width - 1) : 0;
			const size_t pair = ws.orbit
				? c & ((size_t{1} << (ws.width - 1)) - 1) : c;
			auto as = [&](tref y, size_t other) -> result<tref> {
				result<tref> ar;
				if (!ws.orbit || side == other)
					return ar.with_value(y);
				return complement(y);
			};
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
			if (!ws.classes.empty()) {
				f = tau::build_wff_and(f,
					ws.template at<node>(ws.classes[c]->get(), x));
				continue;
			}
			if (!ws.values.empty()) {
				f = tau::build_wff_and(f, tau::build_bf_eq(x,
					ws.values[c]->get()));
				continue;
			}
			if (ws.two || (ws.orbit ? pair == 0 : c < w.named_count(tid))) {
				tref v = w.template named_value<node>(tid,
					ws.orbit ? side : c);
				// Code 1 or 0 of type tau (the value is the set of all
				// programs, or none): played as a value of the window
				// with that code, as written, whatever its form (a
				// literal `{ S }:tau` or an expression): the commit keeps
				// every value as written, and a value is never replaced
				// by another element, T or F among them, because a test
				// says it is equal. A value the specification equates the
				// slot with (an atom `o3 = i1`) first; else the first
				// value of the window with the code. Only a code no
				// window value has is played as the constant 1 or 0 of
				// type tau, which is that element itself.
				if (!ws.two && is_tau_type<node>(tid)) {
					tref first = nullptr, named = nullptr;
					for (size_t s2 = 0; s2 < streams.size() && !named; ++s2)
						if (coded_beside(s2, tid))
							for (size_t k2 = 0; k2 < win[s2].size(); ++k2)
								if (win[s2][k2]
									&& code_of(bits, s2, k2) == c)
								{
									if (!first) first = win[s2][k2];
									if (this->names(s, k, s2, k2)) {
										named = win[s2][k2];
										break;
									}
								}
					if (named) v = named;
					else if (first) v = first;
				}
				f = tau::build_wff_and(f, tau::build_bf_eq(x, v));
				// no value of the window was asked whether it is this one
				if (!constant_counts(s, c)) f = tau::build_wff_and(f,
					unlike_others(win, bits, tid, v, c));
				continue;
			}
			auto same_pair = [&](size_t c2) {
				return ws.orbit ? (c2 & ((size_t{1} << (ws.width - 1)) - 1))
					== pair : c2 == c;
			};
			auto side_of = [&](size_t c2) {
				return ws.orbit ? c2 >> (ws.width - 1) : 0;
			};
			// The value of the code: first a value of the window the
			// specification equates the slot with (an atom `o3 = i1`), as
			// written; then an earlier slot it equates the slot with,
			// whose value this one copies; then the first value of the
			// window with the code. Values with one code are equal, but
			// the output keeps the value the specification names, not
			// another input's that the window happens to list first.
			tref known = nullptr;
			for (bool any : { false, true }) {
				for (size_t s2 = 0; s2 < streams.size() && !known; ++s2)
					if (coded_beside(s2, tid))
						for (size_t k2 = 0; k2 < win[s2].size(); ++k2)
							if (win[s2][k2]
								&& (any || this->names(s, k, s2, k2))
								&& same_pair(code_of(bits, s2, k2)))
							{
								TAU_TRY(tref known_v, as(win[s2][k2],
									side_of(code_of(bits, s2, k2))));
								known = known_v;
								break;
							}
				if (known || any) break;
				for (size_t i2 = 0; i2 < i && !known; ++i2) {
					auto [s2, k2, y] = slots[i2];
					if (!coded_beside(s2, tid)
						|| !this->names(s, k, s2, k2)) continue;
					const size_t c2 = code_of(bits, s2, k2);
					if (same_pair(c2)) known = side_of(c2) == side ? y
						: tau::build_bf_neg(y);
				}
			}
			if (known) {
				f = tau::build_wff_and(f, tau::build_bf_eq(x, known));
				continue;
			}
			// a value none of the window holds, nor its complement
			for (size_t j = 0; j < w.named_count(tid); ++j)
				f = tau::build_wff_and(f, tau::build_bf_neq(x,
					w.template named_value<node>(tid, j)));
			f = tau::build_wff_and(f, unlike_others(win, bits, tid, x, c));
			for (size_t s2 = 0; s2 < streams.size() && ws.orbit; ++s2)
				if (coded_beside(s2, tid))
					for (tref y : win[s2]) if (y) {
						TAU_TRY(tref cy, complement(y));
						f = tau::build_wff_and(f, tau::build_bf_neq(x, cy));
					}
			for (size_t i2 = 0; i2 < i; ++i2) {
				auto [s2, k2, y] = slots[i2];
				if (!coded_beside(s2, tid)) continue;
				const size_t c2 = code_of(bits, s2, k2);
				if (same_pair(c2))
					f = tau::build_wff_and(f, tau::build_bf_eq(x,
						side_of(c2) == side ? y : tau::build_bf_neg(y)));
				else {
					f = tau::build_wff_and(f, tau::build_bf_neq(x, y));
					if (ws.orbit) f = tau::build_wff_and(f,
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
			size_t b = 0;
			while (w.var(s, 0, b) != v) ++b;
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

	result<std::optional<bool>> holds_label(size_t i, size_t j, const window& win)
		override
	{
		result<std::optional<bool>> r;
		TAU_TRY(auto bits, encode(values_read(with_unread_sets(win), i)));
		if (!bits) return r.with_value(std::nullopt);
		return r.with_value(eval(labels[i][j], *bits));
	}

	result<std::optional<bool>> holds_move(size_t i, size_t j, const window& win)
		override
	{
		result<std::optional<bool>> r;
		TAU_TRY(auto bits, encode(values_read(with_unread_sets(win), i)));
		if (!bits) return r.with_value(std::nullopt);
		return r.with_value(eval(moves[i][j], *bits));
	}

	// The variables that `f` reads beside those `bits` know, -1 for an unknown one:
	// of a table that remembers forty values a step looks at one way through it.
	std::set<uint32_t> read_beside(data_bdd::id f, const std::vector<int>& bits)
		const
	{
		std::set<uint32_t> out;
		std::unordered_set<data_bdd::id> seen;
		std::vector<data_bdd::id> todo{ f };
		while (!todo.empty()) {
			const data_bdd::id n = todo.back();
			todo.pop_back();
			if (n <= data_bdd::T || !seen.insert(n).second) continue;
			const auto& x = bdd.nodes[n];
			if (bits[x.var] < 0) out.insert(x.var);
			if (bits[x.var] <= 0) todo.push_back(x.lo);
			if (bits[x.var]) todo.push_back(x.hi);
		}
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
			if (!known) return r.with_error(code::solver_error,
				"the data game strategy cannot compare the values");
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
		for (uint32_t v : read) if (!codes(v)) {
			TAU_TRY(tref what, says(v, win, s, x));
			said.emplace(v, what);
		}
		return r.with_value(in_words(f, bits, said));
	}
	// The values the moves of vertex i leave to output `s` of the step, said of
	// `x` alone: some move is left for just these and some values of the
	// outputs that `all` has no value for. A stream that the moves read bit by
	// bit is said bit by bit.
	bool together() const override { return false; }
	result<tref> values_left(size_t i, const window& all, size_t s, tref x)
		override
	{
		result<tref> r;
		const window win = values_read(with_unread_sets(all), i);
		TAU_TRY(auto known, encode(win));
		if (!known) return r.with_error(code::solver_error,
			"the data game strategy cannot compare the values");
		const auto& ws = w.streams[s];
		if (ws.modular || ws.order || ws.set != SIZE_MAX)
			return left_in_words(i, win, s, x, *known);
		tref any = tau::_F();
		const size_t count = !ws.values.empty() ? ws.values.size()
			: !ws.classes.empty() ? ws.classes.size() : size_t{1} << ws.width;
		subtree_set<node> seen;
		for (size_t c = 0; c < count; ++c) {
			for (size_t b = 0; b < ws.width; ++b)
				(*known)[w.var(s, 0, b)] = (int)(c >> b & 1);
			read_equalities(*known);
			TAU_TRY(const tref when, left_in_words(i, win, s, x, *known));
			if (tau::get(when).equals_F()) continue;
			TAU_TRY(const tref is, decode(*known, win, {{ s, 0, x }}));
			// all codes that no value of the window has say the same
			tref one = tau::build_wff_and(when, is);
			if (seen.insert(one).second) any = tau::build_wff_or(any, one);
		}
		return r.with_value(any);
	}

	// Told from the bits: from the highest one down each is 0 where that leaves an
	// answer, and below 0 it is 1. nullptr where the moves read more than the bits of
	// `s` beside what is known, and for a float, whose bits do not count up.
	result<tref> first_number(size_t i, const window& all, size_t s) override {
		result<tref> r;
		const size_t n = w.streams[s].modular, tid = streams[s].tid;
		const bool below_0 = n && has_signed_reading<node>(tid);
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
		return r.with_value(c ? pack_value_constant<node>(tid, c)
			: free_output_value<node>(tid));
	}

	result<bool> choose_before(typename base::place& p,
		const solver_fn& solve) override
	{
		result<bool> r;
		auto& before = p.before;
		const size_t n = streams.size(), d = w.depth;
		window win(n, std::vector<tref>(d + 1, nullptr));
		for (size_t s = 0; s < n; ++s)
			for (size_t k = 1; k <= d; ++k)
				if (streams[s].input)
					win[s][k] = input_before_start<node>(streams[s].tid,
						w.streams[s].order);
				// the start does not tell the sets before it apart
				// (code_regions::before_start)
				else if (w.streams[s].set != SIZE_MAX)
					win[s][k] = build_bf_f_type<node>(streams[s].tid);
		std::vector<std::tuple<size_t, size_t, tref>> slots;
		for (size_t s = 0; s < n; ++s)
			for (size_t k = 1; k <= d; ++k)
				if (!win[s][k])
					slots.emplace_back(s, k,
						this->before_var(s, k, streams[s].tid));
		TAU_TRY(auto codes, encode(win, true));
		if (!codes) return r.with_error(code::solver_error,
			"the data game strategy cannot compare the values");
		std::vector<int> bits = std::move(*codes);
		if (!settle(won_init, bits, open_slots(win), [&](data_bdd::id rest,
			std::vector<int>& b) { return pick(rest, b); }))
			return r.with_value(false);
		values sol;
		if (!slots.empty()) {
			TAU_TRY(tref win_bits, decode(bits, win, slots));
			TAU_TRY(auto got, solve(win_bits, 0));
			if (!got) return r.with_value(false);
			sol = std::move(*got);
		}
		before.assign(n, {});
		for (size_t s = 0; s < n; ++s)
			for (size_t k = 1; k <= d; ++k)
				before[s].push_back(tau::geth(win[s][k]
					? win[s][k] : this->value_of(sol, this->before_var(
						s, k, streams[s].tid), streams[s].tid)));
		return r.with_value(true);
	}
};

// The outputs that a run takes for the formula @p fm over them (interpreter.tmpl.h).
template <NodeType node>
result<std::optional<subtree_map<node, tref>>> nearest_step_outputs(tref fm,
	int_t t);

// ── The Mealy view of a code_strategy ────────────────────────────────────────
//
// A state is a game vertex where a step starts and what the last `depth`
// values of every stream hold for the steps to come: the codes of the
// streams read through equalities, renamed canonically (the regions do not
// tell apart two codes of distinct values, nor the two values of a pair),
// the bits of a modular stream that a label or a move reads at that step
// back or deeper, and how those slots of the order streams and constants
// compare whose comparison a later step needs (`compared`). A step reads
// the inputs through atoms: an input read through equalities is compared
// with 0, 1, the values of its type, the window and the inputs before it; a
// modular input is read bit by bit, `(x & 2^b) != 0`, only as far as the
// step's labels and moves and the next state read its bits; an order input
// by where it falls among the window's slots, the constants and the order
// inputs before it that it is compared with (`x < p`, `p < x` or `x = p`, p
// standing for its class of equal points). The outputs the strategy picks
// are a cube over the same terms: equalities, `x = c` for a modular output,
// and for an order output the point it equals, else the points right below
// and above it, of those it is compared with. A slot of the window that no
// label or move reads is left out of the state, and a step reads the
// inputs that a run asks for there (inputs_asked): one that no guard names is compared
// with 0, so that its own step reads it. The machine found is minimized. Every case
// plays what a run
// plays there: where one move for the case cannot, there is no machine (as_a_run),
// unless the machine makes choices of its own (machine_chooses).
// It becomes `view`, a
// solution over those atoms, read at the absolute step played, with
// `history` giving the values before step 0; false, and no view, when it
// exceeds `max_states` or `max_edges`; with `unbounded_view` only the room
// of the table and the limits of the command end it.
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
	using slots = std::vector<std::pair<size_t, size_t>>;
	mealy_builder(code_strategy& g, size_t states, size_t edges)
		: game(g), max_states(states), max_edges(edges) {}

	// a modular stream coded by its bits, with no element table
	bool blasted(size_t s) {
		return w.streams[s].modular && w.streams[s].values.empty();
	}
	bool ordered(size_t s) { return w.streams[s].order; }
	// The slots (stream, step back) variable x reads: the slot of a bit,
	// the slots among the two points of a relation.
	slots slots_of(uint32_t x) {
		std::vector<std::pair<size_t, size_t>> out;
		if (x < w.code_vars()) {
			out.push_back(w.slot(x));
		} else if (x < w.cell_vars()) {
			// a condition on the constants reads no slot
			auto [p, q] = w.rel_points[(x - w.code_vars()) / 2];
			for (size_t r : { p, q })
				if (w.points[r].slot())
					out.emplace_back(w.points[r].s, w.points[r].k);
		}
		return out;
	}
	// reach[s]: the deepest step back at which a label or a move reads s;
	// read0[s]: whether a move reads s at the current step; read[x]:
	// whether a label or a move reads variable x
	std::vector<size_t> reach;
	std::vector<bool> read0, read, later;
	void scan_reads() {
		reach.assign(S, 0);
		read0.assign(S, false);
		read.assign(V, false);
		{
			std::set<data_bdd::id> seen;
			std::function<void(data_bdd::id)> scan = [&](data_bdd::id n) {
				if (n <= data_bdd::T || !seen.insert(n).second) return;
				const uint32_t x = bdd.nodes[n].var;
				read[x] = true;
				for (auto [s, k] : slots_of(x))
					if (k) reach[s] = std::max(reach[s], k);
					else read0[s] = true;
				scan(bdd.nodes[n].lo);
				scan(bdd.nodes[n].hi);
			};
			for (auto& ls : game.labels) for (auto l : ls) scan(l);
			for (auto& ms : game.moves) for (auto m : ms) scan(m);
		}
		// later[x]: bit x of a modular stream, at step back k >= 1, is read at
		// that step back or deeper
		later.assign(V, false);
		for (size_t s = 0; s < S; ++s)
			if (blasted(s))
				for (size_t b = 0; b < w.streams[s].width; ++b)
					for (size_t k = d; k >= 1; --k)
						later[w.var(s, k, b)] = read[w.var(s, k, b)]
							|| (k < d && later[w.var(s, k + 1, b)]);
	}
	bool kept(size_t s, size_t k) { return k >= 1 && k <= reach[s]; }
	void set_code(std::vector<int>& bits, size_t s, size_t k,
		size_t c)
	{
		for (size_t b = 0; b < w.streams[s].width; ++b)
			bits[w.var(s, k, b)] = (int)(c >> b & 1);
	}
	size_t pair_mask(size_t s) {
		return (size_t{1} << (w.streams[s].width - 1)) - 1;
	}
	// whether two orbit codes stand for complementary values
	bool complements(size_t s, size_t c1, size_t c2) {
		return w.streams[s].orbit && c1 != c2
			&& (c1 & pair_mask(s)) == (c2 & pair_mask(s));
	}
	bool coded(size_t s) {   // an equality or an orbit code
		return !w.streams[s].finite() && !w.streams[s].order;
	}
	// the number of the named value a code stands for: 0, 1 or a further
	// point (code_window::named), else -1
	auto constant(size_t s, size_t c) -> int {
		const auto& x = w.streams[s];
		if (x.two) return (int)c;
		if (!x.values.empty() || !x.classes.empty()) return -1;
		if (x.orbit) return (c & pair_mask(s)) ? -1
			: (int)(c >> (x.width - 1));
		return c < w.named_count(x.tid) ? (int)c : -1;
	}
	// Whether the machine asks of a value of stream s if it is the constant c. Of a
	// program it asks only what a run does: that is a question about all its runs. An
	// output is no such constant there then, but one of the values a step has.
	bool counts(size_t s, size_t c) {
		return !is_tau_type<node>(streams[s].tid) || game.constant_counts(s, c); }
	// how many named values the codes of an equality or orbit code have
	size_t constants(size_t s) {
		return w.streams[s].orbit ? size_t{ 2 }
			: w.named_count(w.streams[s].tid);
	}
	// A point of the order relations the window keeps: a constant, or a
	// slot the state holds.
	bool held(size_t p) {
		const auto& x = w.points[p];
		return !x.slot() || kept(x.s, x.k);
	}
	// Which points of the order are compared: a label or a move reads how
	// they compare, or a later step does (w.shift), or a step places a slot
	// against both and needs their order to know the gaps between them. A
	// step places the inputs before the outputs, the outputs in the order of
	// the streams; an input it does not read is placed after those it reads,
	// so an input may be placed after any other. How any other two points
	// compare breaks no rule, since the order is dense and without ends: a
	// slot placed among the points it is compared with lies somewhere among
	// all others. A state without these comparisons stands for all orders
	// that differ in them only, whose number grows like a factorial.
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
	std::vector<size_t> placed_before(size_t me, const std::vector<bool>& current) {
		std::vector<size_t> out;
		for (size_t p = 0; p < P; ++p)
			if (compared[me][p] && held(p)) out.push_back(p);
		for (size_t s = 0; s < S; ++s)
			if (current[s] && ordered(s) && compared[me][w.slot_point(s, 0)])
				out.push_back(w.slot_point(s, 0));
		return out;
	}
	// Renames the codes of the window's slots 1 .. d canonically, keeps
	// the bits and relations the steps to come read, and clears every
	// other variable.
	std::vector<int> canonical(const std::vector<int>& bits) {
		std::vector<int> out(V, 0);
		std::map<size_t, std::map<size_t, std::pair<size_t, size_t>>> ren;
		std::map<size_t, size_t> next;
		for (size_t k = 1; k <= d; ++k)
			for (size_t s = 0; s < S; ++s) {
				if (!kept(s, k) || ordered(s)) continue;
				const auto& x = w.streams[s];
				size_t c = game.code_of(bits, s, k);
				if (coded(s) && constant(s, c) < 0) {
					const size_t tid = streams[s].tid;
					const size_t p = x.orbit ? c & pair_mask(s) : c;
					const size_t side = x.orbit ? c >> (x.width - 1) : 0;
					auto& m = ren[tid];
					auto it = m.find(p);
					if (it == m.end()) {
						auto [nx, _] = next.emplace(tid,
							x.orbit ? 1 : constants(s));
						it = m.emplace(p, std::pair{ nx->second++, side })
							.first;
					}
					c = it->second.first;
					if (x.orbit) c |= (side ^ it->second.second)
						<< (x.width - 1);
				}
				set_code(out, s, k, c);
				if (blasted(s))
					for (size_t b = 0; b < x.width; ++b)
						if (!later[w.var(s, k, b)]) out[w.var(s, k, b)] = 0;
			}
		for (size_t i = 0; i < w.rel_points.size(); ++i) {
			auto [p, q] = w.rel_points[i];
			if (!held(p) || !held(q) || !compared[p][q]) continue;
			const uint32_t v = w.code_vars() + 2 * (uint32_t)i;
			out[v] = bits[v] > 0;
			out[v + 1] = bits[v + 1] > 0;
		}
		return out;
	}
	auto term(size_t s, size_t k) -> tref {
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

	// The atoms, each kept once: the current value of stream s compared,
	// equal or not, with its named value `val` (kind 0), an element of its type
	// (1), a slot (s2, k2) (2) or its complement (3); bit `val` of s set
	// (4); s the value `val` of its modular type (5); s below (6), above
	// (7) or equal to (8) a slot (s2, k2) or, with s2 = SIZE_MAX, the
	// constant point `val`; s the zero constant of its order (9).
	using akey = std::tuple<bool, int, size_t, size_t, size_t, size_t>;
	std::map<akey, size_t> atom_index;
	std::vector<akey> atom_key;
	std::vector<std::pair<tref, std::string>> atoms;
	std::vector<bool> atom_input;
	// a constant of a modular or an order type the type does not give
	bool missing = false;
	auto atom(bool eq, int kind, size_t s, size_t s2, size_t k2,
		size_t val) -> size_t
	{
		akey key{ eq, kind, s, s2, k2, val };
		if (auto it = atom_index.find(key); it != atom_index.end())
			return it->second;
		const size_t tid = streams[s].tid;
		tref x = term(s, 0), a;
		const auto& ws = w.streams[s];
		if (kind == 1 && !ws.classes.empty())
			a = ws.template at<node>(ws.classes[val]->get(), x);
		else if (kind <= 3) {
			tref other = kind == 0 ? named(s, val)
				: kind == 1 ? w.streams[s].values[val]->get()
				: kind == 2 ? term(s2, k2)
				: tau::build_bf_neg(term(s2, k2));
			a = eq ? tau::build_bf_eq(x, other) : tau::build_bf_neq(x, other);
		} else if (kind == 4 || kind == 5 || kind == 9) {
			tref c = kind == 9 ? pack_zero_constant<node>(tid)
				: pack_value_constant<node>(tid,
					kind == 4 ? size_t{1} << val : val);
			if (!c) missing = true, c = zero(s);
			a = kind == 4 ? tau::build_bf_neq(tau::build_bf_and(x, c),
				zero(s)) : tau::build_bf_eq(x, c);
		} else {
			tref p = s2 == SIZE_MAX ? w.points[val].constant->get()
				: term(s2, k2);
			a = kind == 6 ? tau::build_bf_lt(x, p)
				: kind == 7 ? tau::build_bf_lt(p, x)
				: tau::build_bf_eq(x, p);
		}
		atom_index.emplace(key, atoms.size());
		atom_key.push_back(key);
		atoms.emplace_back(a, "p" + std::to_string(atoms.size()));
		atom_input.push_back(streams[s].input);
		return atoms.size() - 1;
	}
	// the atom of `kind` (6, 7 or 8) comparing stream s with point p
	size_t point_atom(int kind, size_t s, size_t p) {
		const auto& x = w.points[p];
		return x.slot() ? atom(true, kind, s, x.s, x.k, 0)
			: atom(true, kind, s, SIZE_MAX, 0, p);
	}
	// The slots an input or an output of the step is compared with: the
	// window's kept slots, then the current values met before it.
	slots partners(size_t s, const std::vector<bool>& current) {
		std::vector<std::pair<size_t, size_t>> ps;
		const size_t tid = streams[s].tid;
		for (size_t k = 1; k <= d; ++k)
			for (size_t s2 = 0; s2 < S; ++s2)
				if (kept(s2, k) && streams[s2].tid == tid && coded(s2))
					ps.emplace_back(s2, k);
		for (size_t s2 = 0; s2 < S; ++s2)
			if (current[s2] && streams[s2].tid == tid && coded(s2)
				&& (streams[s2].input != streams[s].input || s2 < s))
					ps.emplace_back(s2, 0);
		return ps;
	}
	// partners(s, current) with the slots an equality of the
	// specification names beside s first (data_game_strategy::named), the
	// order of each part kept
	slots named_first(size_t s, const std::vector<bool>& current) {
		auto ps = partners(s, current);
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
				out.push_back({ me, placed_before(me, current) });
				current[s] = true;
			}
		return out;
	}
	// The positions some move of system vertex u is taken from.
	std::map<size_t, data_bdd::id> any_of;
	data_bdd::id any_move(size_t u) {
		auto [it, fresh] = any_of.emplace(u, data_bdd::F);
		if (fresh)
			for (auto m : game.moves[u]) it->second = bdd.disj(it->second, m);
		return it->second;
	}

	// Gives the outputs of a case in `b` the values that a run takes where the
	// moves `rest` are left; false where the case has no such value for all of its
	// inputs, or where one hangs on an input bit that is split on first (`split`).
	// A number, a choice of named sets and a value told by a list or a class
	// are asked of the operation that chooses for a run. Any other output is 0 where that is
	// left, as in a run, 1 where any value but finitely many is, and is else known only
	// where nothing but one value is left. An
	// output with a rule of its own (own_rule) is known there alone: that rule reads
	// the values of the run. One of an order type is looked at when it has its place
	// (only_place, any_place). More cases with a value to choose than `most_asked` make
	// no machine: the question of each takes about as long as a step, and the program
	// asks for its steps when it runs.
	size_t asked = 0;
	static constexpr size_t most_asked = 64;
	tref out_of(size_t s) { return build_out_var_at_n<node>(
		streams[s].name, 0, streams[s].tid); }
	// what a run gives output s where `left`, said of out_of(s), is left to it
	auto taken(size_t s, tref left) -> tref {
		if (++asked > most_asked) return nullptr;
		auto chosen = nearest_step_outputs<node>(left, 0);
		if (!chosen.has_value() || !chosen.value()) return nullptr;
		const auto it = chosen.value()->find(out_of(s));
		return it == chosen.value()->end()
			? build_bf_f_type<node>(streams[s].tid) : it->second;
	}
	bool choose_listed(size_t s, std::vector<int>& b, uint32_t& split,
		const auto& left)
	{
		const auto& x = w.streams[s];
		auto says = [&](size_t c, tref y) { return x.classes.empty()
			? tau::build_bf_eq(y, x.values[c]->get())
			: x.template at<node>(x.classes[c]->get(), y); };
		std::vector<size_t> codes;
		tref any = tau::_F();
		for (size_t c = 0; c < (x.classes.empty() ? x.values.size()
			: x.classes.size()); ++c)
		{
			if (!x.classes.empty() && x.class_of[c] != c) continue;
			if (left(c)) codes.push_back(c),
				any = tau::build_wff_or(any, says(c, out_of(s)));
			if (split != data_bdd::leaf) return false;
		}
		const tref value = codes.size() < 2 ? nullptr : taken(s, any);
		if (value) std::erase_if(codes, [&](size_t c) {
			auto is = normalize_non_temp<node>(says(c, value));
			return !is.has_value() || !is.value()
				|| !tau::get(is.value()).equals_T(); });
		if (codes.size() != 1) return false;
		set_code(b, s, 0, codes[0]);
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
					if (streams[s2].tid == streams[s].tid && coded(s2)
						&& (k ? kept(s2, k) : streams[s2].input
							&& b[w.var(s2, 0, 0)] >= 0)
						&& game.code_of(b, s2, k) == c) return true;
			return false;
		};
		// A value without a name is left, so all but finitely many are: of
		// an algebra without atoms none of them is the least, and 1 is next.
		if (!x.two && !x.orbit && counts(s, 1) && left(1)
			&& pack_type_is_atomless<node>(streams[s].tid))
		{
			size_t other = constants(s);
			while (held(other)) ++other;
			if (other < size_t{1} << x.width && left(other)) {
				set_code(b, s, 0, 1);
				return true;
			}
		}
		if (split != data_bdd::leaf) return false;
		std::optional<size_t> only;
		tref choices = nullptr;
		for (size_t c = 0; c < size_t{1} << x.width; ++c) {
			const bool some = left(c);
			if (split != data_bdd::leaf) return false;
			if (!some) continue;
			if (!only) { only = c; continue; }
			// All values left have names. Their code order says
			// nothing about which of them the run takes.
			if (game.own_rule(s) || x.orbit || c >= constants(s))
				return false;
			if (!choices) choices = tau::build_bf_eq(out_of(s),
				named(s, *only));
			choices = tau::build_wff_or(choices,
				tau::build_bf_eq(out_of(s), named(s, c)));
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
		const bool named = only && constant(s, *only) >= 0
			&& counts(s, static_cast<size_t>(constant(s, *only)));
		if (!named && !(only && held(*only))) return false;
		set_code(b, s, 0, *only);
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
			auto what = game.says(w.var(s, 0, i), {}, s, out_of(s));
			if (!what.has_value()) return false;
			said.emplace(w.var(s, 0, i), what.value());
		}
		const tref chosen = taken(s, game.in_words(f, b, said));
		const auto digits = !chosen ? std::nullopt
			: pack_modular_bits<node>(streams[s].tid, chosen);
		if (!digits || digits->size() > 64) return false;
		uint64_t value;
		bits_to_words(*digits, { &value, 1 });
		set_code(b, s, 0, value);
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
				set_code(with, s, 0, c);
				return game.pick(rest, with, &open, &split);
			};
			if (!game.own_rule(s) && x.values.empty() && x.classes.empty()
				&& counts(s, 0) && left(0))
			{
				set_code(b, s, 0, 0);
				continue;
			}
			if (split != data_bdd::leaf) return false;
			if (!x.values.empty() || !x.classes.empty()) {
				if (!choose_listed(s, b, split, left)) return false;
			} else if (!blasted(s)) {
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
		start.assign(V, 0);
		std::vector<order_slot> start_slots;
		if (from) start = *from;
		else if (w.has_order()) {
			// as the moves played without a view start: the inputs 0 (an
			// order's zero constant), the outputs as won_init allows, over the
			// relations of the points these values place
			window win(S, std::vector<tref>(d + 1, nullptr));
			for (size_t s = 0; s < S; ++s)
				for (size_t k = 1; k <= d; ++k)
					if (streams[s].input) win[s][k] = input_before_start<node>(
						streams[s].tid, ordered(s));
			auto known = game.encode(win, true);
			const bool have = known.has_value() && known.value();
			if (have) start = *known.value();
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
		if (bdd.full || !game.settle(game.won_init, start, start_slots, [&](
			data_bdd::id rest, std::vector<int>& b) { return game.pick(rest, b); }))
				return false;
		// A run chooses the values before step 0 one by one where 0 for all of them
		// does not win.
		if (!from && !machine_chooses) for (uint32_t v = 0; v < w.code_vars(); ++v)
			if (start[v] > 0) return false;
		first = state(game.follow(game.init), canonical(start));
		return true;
	}

	struct input_case {
		size_t q, vx;
		const std::vector<bool>& need;
		const std::vector<size_t>& ins;
		const std::vector<order_slot>& slots;
		const std::vector<bool>& open;
		std::vector<int>& bits;
		std::vector<std::vector<size_t>>& placed;
	};

	bool discover_states() {
		for (size_t q = 0; q < states.size(); ++q) {
			if (states.size() > max_states || edge_count > max_edges)
				return false;
			const size_t vx = states[q].first;
			std::vector<int> cbits = states[q].second;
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
			std::vector<int> before = cbits;
			for (uint32_t x = 0; x < V; ++x) for (auto [s, k] : slots_of(x))
				if (!k) before[x] = -1;
			const std::vector<bool> need = game.inputs_asked(here,
				[&](size_t i) { return game.reads_beside(i, before); });
			asked_at.back() = need;
			std::vector<size_t> ins;
			for (size_t s = 0; s < S; ++s) if (need[s]) ins.push_back(s);
			const std::vector<order_slot> slots = step_slots(need);
			// the bits of modular inputs, split only as far as the step reads
			// them
			std::vector<bool> open(V, false);
			std::vector<int> bits = cbits;
			for (size_t s : ins)
				if (blasted(s))
					for (size_t b = 0; b < w.streams[s].width; ++b) {
						open[w.var(s, 0, b)] = true;
						bits[w.var(s, 0, b)] = -1;
					}
			// per order input, the atoms placing it among the points before it
			std::vector<std::vector<size_t>> placed(S);
			input_case in{ q, vx, need, ins, slots, open, bits, placed };
			if (!choose(in, 0) || missing) return false;
		}
		if (states.size() > max_states || edge_count > max_edges)
			return false;
		return true;
	}

	// every choice of codes for the inputs read
	bool choose(input_case& in, size_t i) {
		if (i == in.ins.size()) return leaf(in);
		const size_t s = in.ins[i];
		const auto& x = w.streams[s];
		if (blasted(s)) return choose(in, i + 1);
		if (x.order) {
			// every place among the points before it that it is compared
			// with: the gap below class g (even 2g) or class g itself
			// (odd 2g + 1)
			const size_t me = w.slot_point(s, 0);
			std::vector<bool> current(S, false);
			for (size_t j = 0; j < i; ++j) current[in.ins[j]] = true;
			const auto cs = w.classes_of(in.bits, placed_before(me, current));
			const std::vector<int> saved = in.bits;
			for (size_t pos = 0; pos <= 2 * cs.size(); ++pos) {
				const size_t g = pos / 2;
				const bool on = pos % 2;
				in.placed[s].clear();
				for (size_t c = 0; c < cs.size(); ++c)
					for (size_t p : cs[c])
						w.compare_as(in.bits, me, p, c < g ? 1
							: on && c == g ? 0 : -1);
				if (on) in.placed[s].push_back(point_atom(8, s, cs[g][0]));
				else {
					if (g > 0) in.placed[s].push_back(
						point_atom(7, s, cs[g - 1][0]));
					if (g < cs.size()) in.placed[s].push_back(
						point_atom(6, s, cs[g][0]));
				}
				if (!choose(in, i + 1)) return false;
				in.bits = saved;
			}
			in.placed[s].clear();
			return true;
		}
		std::vector<size_t> codes;
		if (x.two) codes = { 0, 1 };
		else if (!x.classes.empty())
			for (size_t c = 0; c < x.class_count(); ++c)
				codes.push_back(c);
		else if (!x.values.empty())
			for (size_t c = 0; c < x.values.size(); ++c)
				codes.push_back(c);
		else {
			std::set<size_t> held_codes;
			std::vector<bool> before_s(S, false);
			for (size_t j = 0; j < i; ++j) before_s[in.ins[j]] = true;
			for (auto [s2, k2] : partners(s, before_s)) {
				const size_t c2 = game.code_of(in.bits, s2, k2);
				if (constant(s, c2) < 0 || !counts(s, c2))
					held_codes.insert(x.orbit ? c2 & pair_mask(s) : c2);
			}
			size_t fresh = x.orbit ? 1 : constants(s);
			while (held_codes.contains(fresh)) ++fresh;
			held_codes.insert(fresh);
			if (x.orbit) {
				const size_t high = size_t{1} << (x.width - 1);
				codes = { 0, high };
				for (size_t p : held_codes) {
					if (p >= high) return false;
					codes.push_back(p);
					if (p != fresh) codes.push_back(p | high);
				}
			} else {
				for (size_t c = 0; c < constants(s); ++c)
					if (counts(s, c)) codes.push_back(c);
				for (size_t c : held_codes) {
					if (c >> x.width) return false;
					codes.push_back(c);
				}
			}
		}
		for (size_t c : codes) {
			set_code(in.bits, s, 0, c);
			if (!choose(in, i + 1)) return false;
		}
		set_code(in.bits, s, 0, 0);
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

	// whether an order output can have any value with this move, and no
	// later step reads it: a run takes 0 then
	bool any_place(const order_slot& x, size_t next, size_t move,
		const std::vector<int>& full, uint32_t& split)
	{
		if (reach[w.points[x.slot].s]) return false;
		auto somewhere = [&](data_bdd::id f) {
			std::vector<int> there = full;
			return game.place_slot(f, there, x, &split)
				|| split != data_bdd::leaf;
		};
		for (size_t j = 0; j < move; ++j)
			if (somewhere(game.moves[next][j])) return false;
		return !somewhere(bdd.neg(game.moves[next][move]));
	}

	// One edge for the codes in `bits`; an open bit the edge reads
	// is split on first.
	bool leaf(input_case& in) {
		uint32_t split = data_bdd::leaf;
		auto ev = [&](data_bdd::id n, const std::vector<int>& b)
			-> std::optional<bool>
		{
			while (n > data_bdd::T) {
				const auto& x = bdd.nodes[n];
				if (b[x.var] < 0) {
					if (in.open[x.var]) split = x.var;
					return std::nullopt;
				}
				n = b[x.var] ? x.hi : x.lo;
			}
			return n == data_bdd::T;
		};
		auto branch = [&]() {
			const uint32_t u = split;
			for (int b : { 0, 1 }) {
				in.bits[u] = b;
				if (!leaf(in)) return false;
			}
			in.bits[u] = -1;
			return true;
		};
		size_t next = SIZE_MAX;
		for (size_t j = 0; j < vs[in.vx].dst.size() && next == SIZE_MAX;
			++j)
		{
			auto holds = ev(game.labels[in.vx][j], in.bits);
			if (split != data_bdd::leaf) return branch();
			if (holds.value_or(false))
				next = game.follow(vs[in.vx].dst[j]);
		}
		if (next == SIZE_MAX || vs[next].picks == 0) return false;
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
			size_t move = 0;
			for (; move < vs[next].dst.size(); ++move) {
				auto holds = ev(game.moves[next][move], full);
				if (split != data_bdd::leaf) return branch();
				if (holds.value_or(false)) break;
			}
			if (move < vs[next].dst.size())
				after = game.follow(vs[next].dst[move]);
			if (after == SIZE_MAX || (vs[after].picks != 0
				&& vs[after].picks != -1)) return false;
			if (!machine_chooses) for (const order_slot& x : in.slots) {
				const size_t s = w.points[x.slot].s;
				if (streams[s].input) continue;
				const bool only = only_place(in, x, any, full, unchosen, split);
				if (split == data_bdd::leaf && !only)
					any_value[s] = any_place(x, next, move, full, split);
				if (bdd.full) return false;
				if (split != data_bdd::leaf) return branch();
				if (!only && !any_value[s]) return false;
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
		if (vs[next].picks != 1) {
			e.dst = state(next, {});
			edges[in.q].push_back(std::move(e));
			return ++edge_count <= max_edges;
		}
		write_outputs(e, in.need, full, any_value);
		e.dst = successor(after, full);
		// an order output is solved after the outputs it is placed
		// against, so its atoms keep the order of the outputs
		if (!w.has_order()) std::sort(e.out.begin(), e.out.end());
		edges[in.q].push_back(std::move(e));
		return ++edge_count <= max_edges;
	}

	// the guard: every atom of an input read
	void write_guard(medge& e, const input_case& in) {
		for (size_t s : in.ins) {
			const auto& x = w.streams[s];
			const size_t c = game.code_of(in.bits, s, 0);
			if (blasted(s)) {
				for (size_t b = 0; b < x.width; ++b)
					if (in.bits[w.var(s, 0, b)] >= 0)
						e.guard[atom(true, 4, s, 0, 0, b)]
							= in.bits[w.var(s, 0, b)] ? 1 : -1;
			} else if (x.order)
				for (size_t a : in.placed[s]) e.guard[a] = 1;
			else if (x.two) e.guard[atom(true, 0, s, 0, 0, 1)]
				= c ? 1 : -1;
			else if (!x.classes.empty())
				for (size_t val = 0; val < x.class_count(); ++val)
					e.guard[atom(true, 1, s, 0, 0, val)]
						= x.class_of[c] == val ? 1 : -1;
			else if (!x.values.empty())
				for (size_t val = 0; val < x.values.size(); ++val)
					e.guard[atom(true, 1, s, 0, 0, val)]
						= c == val ? 1 : -1;
			else {
				for (size_t val = 0; val < constants(s); ++val)
					if (counts(s, val)) e.guard[atom(true, 0, s, 0, 0, val)]
						= constant(s, c) == (int)val ? 1 : -1;
				for (auto [s2, k2] : partners(s, in.need)) {
					const size_t c2 = game.code_of(in.bits, s2, k2);
					e.guard[atom(true, 2, s, s2, k2, 0)]
						= c == c2 ? 1 : -1;
					if (x.orbit) e.guard[atom(true, 3, s, s2,
						k2, 0)] = complements(s, c, c2) ? 1 : -1;
				}
			}
		}
	}

	// the outputs: a cube of equalities, or of order comparisons
	void write_outputs(medge& e, const std::vector<bool>& need,
		const std::vector<int>& full, const std::vector<bool>& any_value)
	{
		std::vector<bool> current = need;
		for (size_t s = 0; s < S; ++s) {
			if (streams[s].input) continue;
			const auto& x = w.streams[s];
			const size_t tid = streams[s].tid;
			if (any_value[s]) {
				e.out.push_back(atom(true, 9, s, 0, 0, 0));
				continue;
			}
			if (x.order) {
				// the point it equals, else its neighbours among the
				// points placed before it that it is compared with
				const size_t me = w.slot_point(s, 0);
				size_t same = SIZE_MAX, lo = SIZE_MAX, hi = SIZE_MAX;
				for (size_t p : placed_before(me, current)) {
					const int r = w.compare(full, me, p);
					if (r == 0) { same = p; break; }
					if (r > 0) {
						if (lo == SIZE_MAX || w.compare(full, p, lo) > 0)
							lo = p;
					} else if (hi == SIZE_MAX
						|| w.compare(full, p, hi) < 0) hi = p;
				}
				if (same != SIZE_MAX)
					e.out.push_back(point_atom(8, s, same));
				else if (lo == SIZE_MAX && hi == SIZE_MAX)
					e.out.push_back(atom(true, 9, s, 0, 0, 0));
				else {
					if (lo != SIZE_MAX)
						e.out.push_back(point_atom(7, s, lo));
					if (hi != SIZE_MAX)
						e.out.push_back(point_atom(6, s, hi));
				}
				current[s] = true;
				continue;
			}
			if (!read0[s] && !reach[s]) continue;
			const size_t c = game.code_of(full, s, 0);
			if (blasted(s)) e.out.push_back(atom(true, 5, s, 0, 0, c));
			else if (x.two) e.out.push_back(atom(true, 0, s, 0, 0, c));
			else if (!x.classes.empty())
				e.out.push_back(atom(true, 1, s, 0, 0, x.class_of[c]));
			else if (!x.values.empty())
				e.out.push_back(atom(true, 1, s, 0, 0, c));
			else if (constant(s, c) >= 0) {
				// Code 1 or 0 of type tau (all programs, or none):
				// played as a partner with that code when there is
				// one, as decode plays it, so that the output is that
				// value as written (a literal or an expression); the
				// constant atom plays the constant 1 or 0 of type
				// tau, the same element in another form.
				// A partner the specification equates the output
				// with comes first (named_first), as in decode.
				size_t a = SIZE_MAX;
				if (is_tau_type<node>(tid))
					for (auto [s2, k2] : named_first(s, current))
						if (game.code_of(full, s2, k2) == c) {
							a = atom(true, 2, s, s2, k2, 0);
							break;
						}
				e.out.push_back(a != SIZE_MAX ? a : atom(true, 0, s,
					0, 0, (size_t)constant(s, c)));
			} else {
				// the partner the specification equates the output
				// with first: its value as written, not another
				// value with the same code
				auto ps = named_first(s, current);
				bool found = false;
				for (auto [s2, k2] : ps) {
					const size_t c2 = game.code_of(full, s2, k2);
					if (c2 == c || complements(s, c, c2)) {
						e.out.push_back(atom(true,
							c2 == c ? 2 : 3, s, s2, k2, 0));
						found = true;
						break;
					}
				}
				if (!found) {
					for (size_t val = 0; val < constants(s); ++val)
						e.out.push_back(atom(false, 0, s, 0, 0,
							val));
					for (auto [s2, k2] : ps) {
						e.out.push_back(atom(false, 2, s, s2, k2,
							0));
						if (x.orbit) e.out.push_back(atom(false,
							3, s, s2, k2, 0));
					}
				}
			}
			current[s] = true;
		}
	}

	// the window of the next step
	size_t successor(size_t after, const std::vector<int>& full) {
		std::vector<int> shifted(V, 0);
		for (size_t s = 0; s < S; ++s)
			for (size_t k = 0; k < d; ++k)
				if (kept(s, k + 1))
					set_code(shifted, s, k + 1, game.code_of(full, s, k));
		for (uint32_t v = w.code_vars(); v < V; ++v)
			if (w.shift[v] != data_bdd::leaf)
				shifted[v] = full[w.shift[v]] > 0;
		return state(after, canonical(shifted));
	}

	// minimization: states that ask for the same inputs, with the same edges into
	// the same blocks
	std::vector<size_t> minimize() {
		std::vector<size_t> block(states.size(), 0);
		std::map<std::vector<bool>, size_t> askings;
		for (size_t q = 0; q < states.size(); ++q)
			block[q] = askings.emplace(asked_at[q], askings.size()).first->second;
		for (size_t blocks = askings.size();;) {
			using sig_t = std::vector<std::tuple<std::vector<std::pair<size_t,
				int8_t>>, std::vector<size_t>, size_t>>;
			std::map<std::pair<size_t, sig_t>, size_t> ids;
			std::vector<size_t> nb(states.size());
			for (size_t q = 0; q < states.size(); ++q) {
				sig_t sig;
				for (const auto& e : edges[q])
					sig.emplace_back(std::vector<std::pair<size_t, int8_t>>(
						e.guard.begin(), e.guard.end()), e.out, block[e.dst]);
				std::sort(sig.begin(), sig.end());
				auto [it, _] = ids.emplace(std::pair{ block[q], std::move(sig) },
					ids.size());
				nb[q] = it->second;
			}
			block = std::move(nb);
			if (ids.size() == blocks) break;
			blocks = ids.size();
		}
		return block;
	}

	using medges = std::vector<typename base::mealy_edge>;
	// Whether atom `a` reads the current value of input `s`.
	bool reads_input(size_t a, size_t s) {
		const auto& [eq, kind, s1, s2, k2, val] = atom_key[a];
		const bool slot = kind == 2 || kind == 3 || kind == 6 || kind == 7
			|| kind == 8;
		return s1 == s || (slot && k2 == 0 && s2 == s);
	}
	// A step asks for the inputs its atoms name (reads), which are to be those a run
	// asks for: also one that only a later step reads, and one whose value makes no
	// difference once the outputs are chosen, which a run cannot know before. The
	// edges of a state are split by the first of these inputs that is 0, if one is,
	// which names them all with one edge more for each. Split by every one of them
	// they would double each time.
	bool include_unread(std::vector<medges>& machine,
		const std::vector<std::vector<bool>>& inputs_of_block)
	{
		for (size_t q = 0; q < machine.size(); ++q) {
			std::vector<size_t> unread;
			for (size_t s = 0; s < S; ++s) {
				if (!inputs_of_block[q][s]) continue;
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
				unread.push_back(atom(true, ordered(s) ? 9 : 0, s, 0, 0,
					w.streams[s].two));
			}
			if (unread.empty()) continue;
			medges split;
			for (const auto& e : machine[q])
				for (size_t i = 0; i <= unread.size(); ++i) {
					typename base::mealy_edge m = e;
					for (size_t j = 0; j < i; ++j)
						m.guard.emplace_back(unread[j], int8_t{ -1 });
					if (i < unread.size())
						m.guard.emplace_back(unread[i], int8_t{ 1 });
					split.push_back(std::move(m));
				}
			machine[q] = std::move(split);
		}
		if (missing) return false;
		return true;
	}

	void write_automaton(ltl_aba_solution<node>& sol, const std::vector<medges>& machine) {
		sol.atoms = atoms;
		std::vector<int> ap_of(atoms.size());
		for (size_t i = 0; i < atoms.size(); ++i)
			if (atom_input[i]) {
				ap_of[i] = (int)sol.aut.aps.size();
				sol.aut.aps.push_back(atoms[i].second);
				sol.input_props.push_back(atoms[i].second);
			}
		for (size_t i = 0; i < atoms.size(); ++i)
			if (!atom_input[i]) {
				ap_of[i] = (int)sol.aut.aps.size();
				sol.aut.aps.push_back(atoms[i].second);
				sol.output_props.push_back(atoms[i].second);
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
		std::vector<std::pair<size_t, size_t>> met;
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
					size_t same = SIZE_MAX, lo = SIZE_MAX, hi = SIZE_MAX;
					for (size_t p : known) {
						const int r = w.compare(start, me, p);
						if (r == 0) { same = p; break; }
						if (r > 0) {
							if (lo == SIZE_MAX || w.compare(start, p, lo) > 0)
								lo = p;
						} else if (hi == SIZE_MAX || w.compare(start, p, hi) < 0)
							hi = p;
					}
					if (same != SIZE_MAX)
						sol.history.push_back(tau::build_bf_eq(v,
							point_at(same)));
					else if (lo == SIZE_MAX && hi == SIZE_MAX) {
						tref z = pack_zero_constant<node>(streams[s].tid);
						if (!z) return false;
						sol.history.push_back(tau::build_bf_eq(v, z));
					} else {
						if (lo != SIZE_MAX) sol.history.push_back(
							tau::build_bf_lt(point_at(lo), v));
						if (hi != SIZE_MAX) sol.history.push_back(
							tau::build_bf_lt(v, point_at(hi)));
					}
					met_points.push_back(me);
					continue;
				}
				if (blasted(s)) {
					tref e = pack_value_constant<node>(streams[s].tid, c);
					if (!e) return false;
					sol.history.push_back(tau::build_bf_eq(v, e));
				} else if (!x.classes.empty())
					sol.history.push_back(x.template at<node>(
						x.classes[c]->get(), v));
				else if (!x.values.empty())
					sol.history.push_back(tau::build_bf_eq(v,
						x.values[c]->get()));
				else if (constant(s, c) >= 0)
					sol.history.push_back(tau::build_bf_eq(v,
						named(s, (size_t)constant(s, c))));
				else {
					bool found = false;
					for (auto [s2, k2] : met) {
						if (streams[s2].tid != streams[s].tid) continue;
						const size_t c2 = game.code_of(start, s2, k2);
						if (c2 == c || complements(s, c, c2)) {
							tref y = at(s2, k2);
							sol.history.push_back(tau::build_bf_eq(v, c2 == c
								? y : tau::build_bf_neg(y)));
							found = true;
							break;
						}
					}
					if (!found) {
						for (size_t val = 0; val < constants(s); ++val)
							sol.history.push_back(
								tau::build_bf_neq(v, named(s, val)));
						for (auto [s2, k2] : met) {
							if (streams[s2].tid != streams[s].tid) continue;
							tref y = at(s2, k2);
							sol.history.push_back(tau::build_bf_neq(v, y));
							if (x.orbit) sol.history.push_back(
								tau::build_bf_neq(v, tau::build_bf_neg(y)));
						}
					}
				}
				if (coded(s)) met.emplace_back(s, k);
			}
		return true;
	}

	bool publish(const std::vector<size_t>& block) {
		auto view = std::make_shared<ltl_aba_solution<node>>();
		auto& sol = *view;
		sol.data_game = true;
		sol.lookback = (int_t)d;
		size_t blocks = 0;
		for (size_t b : block) blocks = std::max(blocks, b + 1);
		sol.aut.num_states = blocks;
		sol.aut.initial_state = block[first];
		sol.aut.edges.resize(blocks);
		sol.aut.state_accepting.assign(blocks, false);
		std::vector<bool> done(blocks, false);
		std::vector<medges> machine(blocks);
		std::vector<std::vector<bool>> inputs_of_block(blocks);
		for (size_t q = 0; q < states.size(); ++q) {
			if (done[block[q]]) continue;
			done[block[q]] = true;
			inputs_of_block[block[q]] = asked_at[q];
			for (const auto& e : edges[q])
				machine[block[q]].push_back({ { e.guard.begin(), e.guard.end() },
					e.out, block[e.dst] });
		}
		if (!include_unread(machine, inputs_of_block)) return false;
		write_automaton(sol, machine);
		if (!write_history(sol)) return false;
		game.view = std::move(view);
		game.machine = std::move(machine);
		return true;
	}
};

template <NodeType node>
bool code_strategy<node>::build_mealy(size_t max_states, size_t max_edges,
	const std::vector<int>* from)
{
	if (!max_states) return false;
	// The view's nodes take at most half the room left (all of it for a
	// program's strategy, which has no moves to fall back to), and a table
	// the view fills is usable again afterwards: the moves are then played
	// without a view, on the same table.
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
	return build.publish(build.minimize());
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

	// `f` with each io_var replaced by its value in `win`; an output of
	// step t with no value becomes the output variable of absolute step
	// `t`.
	tref at_step(tref f, const window& win, int_t t) {
		subtree_map<node, tref> m;
		for (tref x : tau::get(f).select_top(is_child<node, tau::io_var>)) {
			const size_t s = index.at(get_var_name<node>(x));
			const size_t k = (size_t)get_io_var_shift<node>(x);
			tref val = win[s][k];
			m.emplace(x, tau::trim(val ? val : build_out_var_at_n<node>(
				streams[s].name, t, streams[s].tid)));
		}
		return rewriter::replace<node>(f, m);
	}

	// The truth of `f` at the values of `win`; nullopt when the normalizer
	// leaves it open.
	std::optional<bool> truth(tref f, const window& win) {
		auto n = normalize_non_temp<node>(at_step(f, win, 0));
		if (!n.has_value() || !n.value()) {
			rep.append(std::move(n).report());
			return std::nullopt;
		}
		const auto& t = tau::get(n.value());
		std::optional<bool> out;
		if (t.equals_T()) out = true;
		else if (t.equals_F()) out = false;
		rep.append(std::move(n).report());
		return out;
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
		result<std::optional<bool>> r;
		auto v = truth(won_init->get(), win);
		r.append(std::move(rep));
		rep.clear();
		return r.with_value(v);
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

	result<std::optional<bool>> holds_label(size_t i, size_t j, const window& win)
		override
	{
		result<std::optional<bool>> r;
		auto v = truth(labels[i][j]->get(), win);
		r.append(std::move(rep));
		rep.clear();
		return r.with_value(v);
	}

	result<std::optional<bool>> holds_move(size_t i, size_t j, const window& win)
		override
	{
		result<std::optional<bool>> r;
		auto v = truth(moves[i][j]->get(), win);
		r.append(std::move(rep));
		rep.clear();
		return r.with_value(v);
	}

	result<tref> values_left(size_t i, const window& win, size_t, tref) override {
		tref any = tau::_F();
		for (const auto& m : moves[i])
			any = tau::build_wff_or(any, m->get());
		return result<tref>{}.with_value(at_step(any, win, 0));
	}

	result<bool> choose_before(typename base::place& p,
		const solver_fn& solve) override
	{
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
				? input_before_start<node>(tid,
					pack_type_is_dense_order<node>(tid))
				: this->before_var(s, k, tid)));
		}
		TAU_TRY(auto sol, solve(rewriter::replace<node>(won_init->get(), m), 0));
		if (!sol) return r.with_value(false);
		before.assign(n, {});
		for (size_t s = 0; s < n; ++s)
			for (size_t k = 1; k <= this->depth; ++k) {
				const size_t tid = streams[s].tid;
				before[s].push_back(tau::geth(streams[s].input
					? input_before_start<node>(tid,
						pack_type_is_dense_order<node>(tid))
					: this->value_of(*sol, this->before_var(s, k, tid),
						tid)));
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

// The strategy of a game won on formula_regions that keep their quantifiers,
// played online. Its labels and moves are those regions, never normalized:
// with the values of the window in place, each question of a step is a
// closed formula over the type that its algebra decides whole, and the
// outputs of a move are a model the algebra's solver gives of the existential
// question "some outputs keep the move" (closed_regions_give_moves). Each
// choice, the outputs of a step and the values before step 0, is decided
// against its region again before it is played: a choice that does not keep
// the region is an internal error, never an output.
template <NodeType node>
struct closed_formula_strategy : formula_strategy<node> {
	using base = formula_strategy<node>;
	using tau = tree<node>;
	using typename base::window;
	using typename base::values;
	using typename base::solver_fn;
	using base::streams;
	using base::rep;
	using base::moves;
	using base::won_init;

	// the type whose algebra decides and solves the regions
	size_t closed_type = 0;

	explicit closed_formula_strategy(size_t tid) : closed_type(tid) {}

protected:

	// The truth of the closed formula `q`; nullopt when it is not closed (a
	// value it reads is missing) or undecided. One without quantifiers the
	// algebra does not read (a comparison of 0 and 1 alone names no constant
	// of the type) is the normalizer's.
	std::optional<bool> decide(tref q) {
		poll_limits();
		const auto& t = tau::get(q);
		if (t.equals_T()) return true;
		if (t.equals_F()) return false;
		if (!t.get_free_vars().empty()) return std::nullopt;
		auto v = pack_decide_closed<node>(closed_type, q);
		if (v.has_value() && v.value()) return v.value();
		// The cause of a failed decision (a refusal, a translation error)
		// is reported unless the normalizer decides the question instead.
		report why;
		if (!v.has_value()) why = std::move(v).report();
		if (t.find_top(is_quantifier<node>)) {
			rep.append(std::move(why));
			return std::nullopt;
		}
		auto n = normalize_non_temp<node>(q);
		std::optional<bool> out;
		if (n.has_value() && n.value()) {
			if (tau::get(n.value()).equals_T()) out = true;
			else if (tau::get(n.value()).equals_F()) out = false;
		}
		if (!out) rep.append(std::move(why));
		rep.append(std::move(n).report());
		return out;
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

	result<std::optional<bool>> won_from(const window& win) override {
		result<std::optional<bool>> r;
		auto v = decide(this->at_step(won_init->get(), win, 0));
		r.append(std::move(rep));
		rep.clear();
		return r.with_value(v);
	}

	result<std::optional<bool>> holds_label(size_t i, size_t j,
		const window& win) override
	{
		result<std::optional<bool>> r;
		auto v = decide(this->at_step(this->labels[i][j]->get(), win, 0));
		r.append(std::move(rep));
		rep.clear();
		return r.with_value(v);
	}

	result<std::optional<bool>> holds_move(size_t i, size_t j,
		const window& win) override
	{
		result<std::optional<bool>> r;
		auto v = decide(this->at_step(moves[i][j]->get(), win, 0));
		r.append(std::move(rep));
		rep.clear();
		return r.with_value(v);
	}

	// The values before step 0: the inputs 0, as for formula_strategy,
	// and the outputs a model of the initial region with those inputs.
	result<bool> choose_before(typename base::place& p, const solver_fn&)
		override
	{
		result<bool> r;
		auto& before = p.before;
		const size_t n = streams.size();
		subtree_map<node, tref> m;
		for (tref x : tau::get(won_init->get()).select_top(
			is_child<node, tau::io_var>))
		{
			const size_t s = this->index.at(get_var_name<node>(x));
			const size_t k = (size_t)get_io_var_shift<node>(x);
			const size_t tid = streams[s].tid;
			m.emplace(x, tau::trim(streams[s].input
				? input_before_start<node>(tid,
					pack_type_is_dense_order<node>(tid))
				: this->before_var(s, k, tid)));
		}
		TAU_TRY(auto sol, model(rewriter::replace<node>(won_init->get(), m)));
		if (!sol) return r.with_value(false);
		window win(n, std::vector<tref>(this->depth + 1, nullptr));
		before.assign(n, {});
		for (size_t s = 0; s < n; ++s)
			for (size_t k = 1; k <= this->depth; ++k) {
				const size_t tid = streams[s].tid;
				tref x = streams[s].input
					? input_before_start<node>(tid,
						pack_type_is_dense_order<node>(tid))
					: this->value_of(*sol, this->before_var(s, k, tid),
						tid);
				before[s].push_back(tau::geth(x));
				win[s][k] = x;
			}
		TAU_TRY(auto won, won_from(win));
		if (!won) return r.with_error(code::solver_error,
			"the data game strategy cannot decide whether its values "
			"before step 0 reach the region it has won");
		if (!*won) return r.with_error(code::internal_error,
			"the values the data game strategy chose before step 0 do "
			"not reach the region it has won");
		return r.with_value(true);
	}
};

// What `rules`, each the formulas of one, compare of the streams of `st` whose values
// only equality tells apart (data_game_strategy::points_in_order).
template <NodeType node>
void read_compared_points(data_game_strategy<node>& st,
	const std::vector<trefs>& rules)
{
	using tau = tree<node>;
	auto& [group, reach, named] = st.points;
	group.resize(st.streams.size());
	std::iota(group.begin(), group.end(), size_t{ 0 });
	reach.clear(), named.clear();
	auto streams_of = [&](tref f) {
		std::vector<size_t> out;
		for (tref x : tau::get(f).select_top(is_child<node, tau::io_var>))
			if (const auto it = st.index.find(get_var_name<node>(x));
				it != st.index.end()) out.push_back(it->second);
		return out;
	};
	std::vector<std::optional<size_t>> names(rules.size()); // an output of each
	for (size_t i = 0; i < rules.size(); ++i)
		for (tref f : rules[i]) for (size_t s : streams_of(f)) {
			if (st.streams[s].input) continue;
			if (!names[i]) names[i] = s;
			const size_t a = group[*names[i]], b = group[s];
			for (size_t& g : group) if (g == a || g == b) g = std::min(a, b);
		}
	for (size_t i = 0; i < rules.size(); ++i) if (names[i])
		for (tref f : rules[i])
			for (tref c : tau::get(f).select_all(is_aba_comparison<node>)) {
				const size_t tid = find_ba_type<node>(c), g = group[*names[i]];
				if (!pack_type_is_equality_only<node>(tid)) continue;
				for (tref x : tau::get(c).select_top(
					is_child<node, tau::io_var>))
						for (size_t s : streams_of(x)) {
							size_t& k = reach[{ g, s }];
							k = std::max(k, (size_t)get_io_var_shift<node>(x));
						}
				for (size_t side = 0; side < 2; ++side)
					if (tref x = point_as_constant<node>(tid,
						tau::get(c)[0].child(side)))
							named.emplace_back(g, tau::geth(x));
			}
	std::ranges::stable_sort(named, [](const auto& a, const auto& b) {
		return atomless_value_order<node>(
			tau::get(a.second->get())[0].get_ba_constant(),
			tau::get(b.second->get())[0].get_ba_constant()) < 0; });
}

// The streams, depth and vertices of a strategy of `arena` over `atoms`.
template <NodeType node>
void describe_strategy(data_game_strategy<node>& st,
	const data_arena<node>& arena,
	const std::vector<std::pair<tref, std::string>>& atoms)
{
	using tau = tree<node>;
	using chooser = typename data_arena<node>::chooser;
	for (auto& [atom, _] : atoms)
		for (tref x : tau::get(atom).select_top(is_child<node, tau::io_var>)) {
			st.depth = std::max(st.depth, (size_t)get_io_var_shift<node>(x));
			auto [it, fresh] = st.index.emplace(get_var_name<node>(x),
				st.streams.size());
			if (fresh) st.streams.push_back({ it->first,
				find_ba_type<node>(x), is_input_stream<node>(x),
				is_remembered_bit_name(it->first) });
		}
	std::vector<trefs> rules;
	for (tref rule : arena.rules) rules.push_back({ rule });
	if (rules.empty()) for (rules.emplace_back(); const auto& [atom, _] : atoms)
		rules.back().push_back(atom);
	read_compared_points<node>(st, rules);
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
		std::vector<std::pair<tref, std::string>>{ { rule, "" } });
	const htref any = tau::geth(tau::_T());
	st->v.resize(2);
	st->v[0] = { 0, { 1 } }, st->v[1] = { 1, { 0 } };
	st->labels = { { any }, {} };
	st->moves = { {}, { tau::geth(rule) } };
	st->won_init = any;
	return st;
}

// The machine of @p sol as a strategy that plays its moves. A state is two
// vertices: the one a step starts at, whatever the inputs are, and the one the
// outputs are chosen at, whose moves are the edges of the state. For an exact
// abstraction (abstraction_is_exact): each proposition tests a stream of its
// own at the step played, so every edge has outputs, and the start is won
// whatever came before it.
template <NodeType node>
result<std::shared_ptr<data_game_strategy<node>>> strategy_of_machine(
	const ltl_aba_solution<node>& sol)
{
	using tau = tree<node>;
	result<std::shared_ptr<data_game_strategy<node>>> r;
	auto st = std::make_shared<formula_strategy<node>>();
	describe_strategy<node>(*st, data_arena<node>{}, sol.atoms);
	const htref any = tau::geth(tau::_T());
	const auto& edges = sol.aut.edges;
	// a machine without a state asks nothing of any step
	const size_t states = std::max<size_t>(edges.size(), 1);
	st->v.resize(2 * states);
	st->labels.resize(2 * states), st->moves.resize(2 * states);
	for (size_t q = 0; q < states; ++q) {
		const size_t outputs = states + q;
		st->v[q] = { 0, { outputs } }, st->v[outputs].picks = 1;
		st->labels[q].push_back(any);
		if (edges.empty()) st->v[outputs].dst.push_back(q),
			st->moves[outputs].push_back(any);
		else for (const auto& e : edges[q]) {
			TAU_TRY(tref move, guard_to_aba<node>(e.guard_label,
				sol.aut.aps, sol.atoms));
			st->v[outputs].dst.push_back(e.dst);
			st->moves[outputs].push_back(tau::geth(move));
		}
	}
	st->init = edges.empty() ? 0 : sol.aut.initial_state;
	st->won_init = any;
	st->view = std::make_shared<ltl_aba_solution<node>>(sol);
	st->vertex_is_state = true;
	return r.with_value(std::move(st));
}

// The game on the machine of @p sol: a step takes an edge of the state it begins in,
// and the system loses where the values leave it none.
template <NodeType node>
result<data_arena<node>> arena_of_machine(const ltl_aba_solution<node>& sol) {
	using tau = tree<node>;
	using arena = data_arena<node>;
	result<arena> r;
	arena a;
	const auto& edges = sol.aut.edges;
	// a machine without a state asks nothing of any step
	const size_t states = std::max<size_t>(edges.size(), 1);
	const size_t lost = 2 * states;
	a.v.resize(2 * states + 1);
	a.init = edges.empty() ? 0 : sol.aut.initial_state;
	for (size_t q = 0; q < states; ++q) {
		auto& step = a.v[q];
		auto& outputs = a.v[states + q];
		step.priority = outputs.priority = 1;
		step.picks = arena::chooser::inputs;
		step.edges.push_back({ tau::_T(), states + q, false });
		outputs.mover = 1, outputs.picks = arena::chooser::outputs;
		tref covered = edges.empty() ? tau::_T() : tau::_F();
		if (edges.empty()) outputs.edges.push_back({ covered, q, true });
		else for (const auto& e : edges[q]) {
			TAU_TRY(tref move, guard_to_aba<node>(e.guard_label,
				sol.aut.aps, sol.atoms));
			move = shift_io_vars<node>(move, 0);
			covered = tau::build_wff_or(covered, move);
			outputs.edges.push_back({ move, e.dst, true });
		}
		outputs.edges.push_back({ tau::build_wff_neg(covered), lost, true });
	}
	a.v[lost].edges.push_back({ tau::_T(), lost, false });
	return r.with_value(std::move(a));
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
	const std::vector<std::pair<tref, std::string>>& atoms)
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

// Whether the streams and constants `atoms` read fall in one group
// (closed_group_of).
template <NodeType node>
static bool atoms_in_one_closed_group(
	const std::vector<std::pair<tref, std::string>>& atoms)
{
	std::optional<closed_group> one;
	for (tref v : atom_streams_and_constants<node>(atoms)) {
		const auto g = closed_group_of<node>(find_ba_type<node>(v));
		if (!g || (one && *one != *g)) return false;
		one = g;
	}
	return true;
}

// A type of the streams the atoms read whose owner decides closed
// formulas over it (formula_regions::closed_type). Its owner decides the
// questions over its group (closed_group_of) whole: over all its types
// when it decides a formula over several of them at once, as bv does over
// several widths. Streams of other groups may sit beside
// them when no comparison reads two groups: the regions then decide each
// question group by group (closed_group_split), and give no moves to
// play. An uninterpreted constant the atoms read counts as a stream of
// its type: the regions hold it rigid (formula_regions).
template <NodeType node>
static std::optional<size_t> closed_decision_type(
	const std::vector<std::pair<tref, std::string>>& atoms)
{
	std::optional<size_t> tid;
	for (tref v : atom_streams_and_constants<node>(atoms)) {
		const size_t t = find_ba_type<node>(v);
		if (!pack_owner_index<node>(t)) return std::nullopt;
		if (!tid && pack_type_decides_closed<node>(t)) tid = t;
	}
	if (!tid || atoms_in_one_closed_group<node>(atoms)) return tid;
	report none;
	closed_group_split<node> split{ none };
	for (auto& [atom, _] : atoms)
		if (!split.separate(atom)) return std::nullopt;
	return tid;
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

// Decides the realizability of `skeleton` over `atoms` on the data; over
// formula regions only when `formulas` is set. With `strategy`, a won game
// also gives the system's strategy there. The strategy is built after the
// verdict, so the verdict is the same whether one is asked for or not,
// `needs_strategy` aside (below). Moves that do not fit the table that
// decided are built on the formula regions, then on the regions that keep
// their quantifiers where those give moves, then on the codes built again
// (below); moves that fit none leave the verdict as it is, and `unbuilt`
// then says what stopped them.
// When class codes that read uninterpreted constants decide the game, or
// regions that keep their quantifiers over atoms that read them, it has no
// strategy, and `constants_condition` takes the condition on the
// constants it is won for: W(p), set also when the question whether some
// value satisfies it is left undecided. With `codes_only`, no formula
// regions follow, in this call or after it (a program's strategy). With
// `needs_strategy` too, a verdict that comes with no
// strategy is not given: the regions that keep their quantifiers give moves
// only where their algebra gives models of their questions (closed_regions_
// give_moves), so elsewhere, and where those moves are not built, only the
// environment's win there decides the game.
//
// The codes are tried first on the first window and table, whose bounds
// (max_blasted_width and the others, data_game_bdd_caps) choose the route
// only. When they leave the game open, and the formula regions after them
// do too (or none follow: `codes_only`), the codes are built again on the
// window without those bounds, in a table that only the limits of the
// command bound, with no tabulation or product given up: they decide every
// game whose atoms that window reads and whose labels it evaluates, or
// reach a limit. A caller with a cheaper route of its own to try after the
// formula regions unsets `codes_again`, tries that route, and builds the
// codes again last, with `codes_only`.
//
// Turns. Neither the codes nor the formula regions are the faster way for every
// game, and the slower one can be slower without bound. The codes of a dense
// order take two variables for each pair of points and fill any table where a
// step compares many points with each other, which the formula regions can
// answer at once. Counters, water tanks and arbiters take the codes
// milliseconds, and the formula regions minutes or all the memory. No sign read
// off the formula tells the two apart surely, but nearly every game that suits
// the codes fits a small table. So before the first table of full size the two
// take turns (data_game_turns): the codes with a small table, then the formula
// regions with a small budget of work, then both with `growth` times as much,
// until the table would have its full size; from there on all goes as said
// above. The codes begin each turn anew, the formula regions go on where they
// ended. When each turn is four times the one before, those before the last sum
// to a third of it, so a game costs a small multiple of its faster way, unless
// one single elimination is long, which no budget ends.
// - No verdict depends on the turns: both ways are exact, a turn that ends
//   without a verdict decides nothing, and after the last one the same work is
//   done as without turns.
// - The order is the same on every machine: the budgets count nodes of a table
//   of the game's own and sizes of formulas (formula_regions), never time or
//   memory, nor whether a memo of the session had an answer.
// - A turn does not end by an exception out of the normalizer. The memos of the
//   session would have to be emptied then, as after a limit, for the work of an
//   interrupted elimination may sit in any of them.
// - Where the work of the formula regions does not show (formula_work_shows), and
//   the owner of the type decides closed questions quickly, as bv does, the turn
//   goes to the regions that keep their quantifiers, with a bound on the number
//   of questions and on the work of each. They get one: another would ask the
//   same. It is enough for a step that can be answered whatever came before,
//   as ten outputs that all differ, whose codes fill any table.
// - A caller that asks for the strategy has turns as well. The rule for the values
//   of a run chooses among all winning moves, and both ways give those. A win
//   of a small table that does not hold its moves is no end of the turns.
// A caller that asks for the codes alone, with the formula regions to come in
// a call of their own (`formulas` and `codes_only` unset), gets the first turn
// of the codes only, for a game that has turns: the next call begins with it.
template <NodeType node>
result<data_game_verdict> solve_data_game_once(
	const std::string& skeleton,
	const std::vector<std::pair<tref, std::string>>& atoms,
	const std::vector<std::string>& input_props,
	const std::vector<std::string>& output_props, bool formulas,
	std::shared_ptr<data_game_strategy<node>>* strategy = nullptr,
	htref* constants_condition = nullptr,
	std::string* unbuilt = nullptr, bool codes_only = false,
	bool needs_strategy = true, bool codes_again = true,
	const data_arena<node>* direct = nullptr)
{
	using tau = tree<node>;
	result<data_game_verdict> r;
	if (data_game_test_no_formulas) formulas = false;
	const data_game_question* question = std::exchange(data_game_asked,
		nullptr);
	// Every stream an atom reads is an input or an output, read at the step
	// t or so many back: the pipeline reads a fixed step through a stream of
	// its own before the game (the step counter and its latches, the holds
	// of hold_fixed_steps_beside_relative).
	for (auto& [atom, _] : atoms)
		for (tref var : tau::get(atom).select_top(is_child<node, tau::io_var>))
			if (is_io_initial<node>(var) || get_io_var_shift<node>(var) < 0
				|| io_var_direction<node>(tau::trim(var)) == 0)
					return r.with_error(code::internal_error,
						"the data game was given an atom that reads a "
						"fixed step, a step ahead or a stream that is "
						"neither an input nor an output",
						{{label::value, truncate_for_message(
							tau::get(atom).to_str())}});
	// Reports of the deciders this call tries; a caller that decides demotes
	// the rest to warnings.
	report drops;
	// A program is built from the machine of the codes, and the cells of
	// sets give none (code_strategy::build_mealy).
	const auto window = make_code_window<node>(atoms, drops, true,
		!codes_only);
	// The window of the codes built again (above) when the first one
	// declines, without its bounds; built when it is needed, which with no
	// route but the codes is at once.
	std::optional<code_window> wide;
	bool wide_made = false;
	auto make_wide = [&] {
		if (!wide_made) wide = make_code_window<node>(atoms, drops, false,
			!codes_only);
		wide_made = true;
	};
	if (!window && codes_only) make_wide();
	if (!window && !wide && !formulas) {
		LOG_DEBUG << "Data game undecided: the atoms have no code window "
			"and the formula regions are not asked for";
		r.append(std::move(drops));
		if (r.report().has_error()) return r;
		return r.with_value(data_game_verdict::undecided);
	}
	// A construction that fails, times out, or gives a game no arena is
	// read from leaves the game to the next one. Each failed construction
	// is a rejected candidate: a warning once an arena is built, an error
	// of the game when none is.
	data_arena<node> arena;
	bool built = false;
	struct rejected { std::string why, algo; report rep; };
	std::vector<rejected> failed;
	// An arena built from the formula (the direct fixpoint route) needs no
	// ltlsynt: the skeleton and the props are not read.
	if (direct) arena = *direct, built = true;
	else for (const auto& algo : ltlsynt_game_algorithms()) {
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
	if (!built) {
		LOG_DEBUG << "Data game: no ltlsynt game construction gives an "
			"arena the solver reads";
		r.append(std::move(drops));
		// every construction failed with an error that says why; none
		// leaves the game undecided
		if (r.report().has_error()) return r;
		return r.with_error(code::internal_error,
			"no ltlsynt game construction was tried for the data game");
	}
	// the time limit of the command bounds the solving in tau as it bounds
	// the ltlsynt child (global_limits.h): the window, the labels, every
	// region operation and the attractor check it
	const std::optional<std::chrono::steady_clock::time_point> deadline =
		limits_deadline();
	LOG_DEBUG << "Data game arena built from "
		<< (direct ? "the formula" : "the ltlsynt game") << ": "
		<< arena.v.size() << " vertices, solved over "
		<< (window || wide ? "BDD codes" : "formula regions")
		<< (formulas && window ? ", then formula regions" : "");
	// The verdict is decided without the system's moves: they hold nodes
	// and formulas of their own, which a game that fits without them can
	// run out of. A strategy asked for is built after the verdict, by
	// solving the won game again with the moves recorded, so whether one
	// is asked for, or fits, changes no verdict.
	const bool keep = strategy != nullptr;
	bool have_strategy = false;
	// what kept the strategy of a won game from being built
	std::string missing;
	auto note_missing = [&](const std::string& why) {
		if (missing.find(why) == std::string::npos)
			missing += (missing.empty() ? "" : "; ") + why;
	};
	const bool atoms_read_constants = std::ranges::any_of(atoms,
		[](const auto& a) { return reads_constant<node>(a.first); });
	// The won game solved again on `regions` with the moves recorded;
	// nullopt when they do not fit, after saying what stopped them
	// (`other` when no bound did). The build runs under the limits of the
	// command, as the verdict does; the budget of a question it asks that
	// runs out fails the strategy, not the verdict.
	auto build = [&](auto& regions, auto&& other) {
		time_budget_handled budget;
		data_game_solver solver(regions, arena, true, deadline,
			!atoms_read_constants);
		auto b = solver.solve_all();
		std::string why;
		if (budget.ran_out()) why = time_budget_exhausted();
		else if (!b) why = other();
		// the moves of a build that does not reach the start play nothing
		else if (!regions.reached(b->sys[arena.init])) why = other();
		if (!why.empty()) {
			b.reset();
			LOG_DEBUG << "Data game won, but its strategy could not be "
				"built: " << why;
			note_missing(why);
		}
		return b;
	};
	std::optional<bool> wins;
	// whether class codes that read a constant decided the game
	bool constants_won = false;
	// the codes ran out of a table the memory limit made smaller than the
	// bound of the route
	bool codes_capped_out = false;
	// What ended the codes of one table: whether a bound of the route or of
	// the memory limit gave them up (a table, a tabulation, a product or a
	// quotient past it), and whether they ran out of nodes.
	struct codes_end { bool bounded = false, full = false; };
	// whether codes without the bounds of the route were played
	bool codes_unbounded = false;
	// The game played on the codes of `win` in a table of `size`, with the
	// bounds of the route when `route`: it sets `wins` when they decide it,
	// and the strategy of a won game when one is asked for and fits. With
	// `for_moves` the game is decided already and played for its strategy
	// alone: a table the memory limit fills stops that strategy, not the
	// command.
	auto on_codes = [&](const code_window& win,
		const data_game_bdd_size& size, bool route,
		bool for_moves = false) -> codes_end
	{
		// Codes without the bounds of the route end only at a limit of the
		// command, and their table never reads the time of a bitvector
		// question. Once one went past its time budget (bv-solve-timeout),
		// the unit of work answers with that budget whatever they decide
		// (with_budget): they are not built, or with no limit of the
		// command they would keep it from that answer without end.
		if (!route && !time_budget_exhausted().empty()) {
			LOG_DEBUG << "Data game: a bitvector question went past its "
				"time budget, the codes are not built again";
			return {};
		}
		codes_unbounded = codes_unbounded || !route;
		code_regions<node> codes(arena, win, size.nodes, size.memo, route,
			size.memo_bound);
		codes.formulas_next = route && formulas;
		// A Mealy view chooses the bits of a move directly.
		const bool view = arena.layers.empty() && win.sets.empty()
			&& !win.remembers_bits && (codes_only || data_game_mealy_states);
		codes.defer_equalities = !keep || !view;
		bool decided = false;
		if (codes.init()) {
			// a class code that reads a constant gives no strategy: its
			// classes and moves are played with the constants' values in
			// them, a game of its own (ltl_constants_condition)
			// A value of type tau is played as the specification names it,
			// never as another value with the same cells.
			const bool keep_codes = keep && !win.constants
				&& std::ranges::none_of(win.sets, [&](const auto& g) {
					return is_tau_type<node>(
						win.streams[g.slots[0].first].tid); });
			data_game_solver solver(codes, arena, false, deadline,
				!win.constants);
			solver.most_collections = size.collections;
			auto w = solver.solve_all();
			std::optional<data_bdd::id> won;
			if (w && !win.constants) {
				wins = codes.reached(w->sys[arena.init]);
				decided = wins.has_value();
			} else if (w) won = codes.before_start(w->sys[arena.init]);
			if (won) {
				// the values of the constants the game is won for
				tref cond = codes.condition_formula(*won);
				if (cond && !tau::get(cond).equals_T()
					&& !tau::get(cond).equals_F())
				{
					auto n = normalize_non_temp<node>(cond);
					if (n.has_value() && n.value()) cond = n.value();
					drops.append(std::move(n).report());
				}
				if (cond) {
					LOG_DEBUG << "Data game over class codes with "
						"conditions on the constants: won exactly for "
						<< LOG_FM(cond);
					if (constants_condition)
						*constants_condition = tau::geth(cond);
					wins = some_constants_satisfy<node>(cond, drops);
					decided = wins.has_value();
					if (!wins) drops.error(code::solver_error,
						"Cannot decide whether some value of the "
						"uninterpreted constants satisfies the condition "
						"the data game is won for",
						{ { label::value, truncate_for_message(
							tau::get(cond).to_str()) } });
				}
			}
			// such a game is won with no strategy, and is not solved again
			// on the formulas for one
			if (won) constants_won = true;
			if (data_game_test_exhaust_moves && route && keep_codes
				&& decided && *wins)
				codes.failed = codes.ran_out = true;
			auto b = keep_codes && decided && *wins
				? build(codes, [&] { return codes.declined
					? "a move reads past the code window"
					: "the node table of the codes is full"; })
				: std::nullopt;
			if (b) {
				// the plays of the strategy grow the table past the
				// bound of the route: only the limits end them
				codes.bdd.max_nodes = data_bdd::max_ids;
				codes.bdd.grow_freely();
				auto st = std::make_shared<code_strategy<node>>(
					win, std::move(codes.bdd));
				st->equalities = std::move(codes.equalities);
				describe_strategy<node>(*st, arena, atoms);
				for (size_t i = 0; i < arena.v.size(); ++i) {
					st->labels.emplace_back(
						codes.labels.begin()
							+ static_cast<std::ptrdiff_t>(codes.edge_base[i]),
						codes.labels.begin()
							+ static_cast<std::ptrdiff_t>(codes.edge_base[i]
								+ arena.v[i].edges.size()));
					st->moves.push_back(b->moves[i]);
				}
				describe_layers(*st, arena, *b,
					[](data_bdd::id m) { return m; });
				st->won_init = b->sys[arena.init];
				// a program is written out from its view, which is not
				// bounded but by the room of the table and the limits
				st->unbounded_view = codes_only;
				// the view would hold every step of the layers
				if (arena.layers.empty()) st->merge_places();
				else if (!st->equalities.tests.empty())
					for (auto* fs : { &st->labels, &st->moves })
						for (auto& row : *fs) for (auto& f : row)
							f = st->equalities.separate(st->bdd, win, f);
				if (view) st->build_mealy(
					st->view_max_states(), st->view_max_edges());
				*strategy = st;
				have_strategy = true;
			}
		}
		// codes that ran out of nodes before a verdict leave the strategy
		// to the formula regions
		if (keep && !wins && codes.out_of_room())
			note_missing("the node table of the codes is full");
		drops.append(std::move(codes.rep));
		// with no route to fall back to, a table full at the size the
		// memory limit left it is that limit reached
		if (size.memory_bound && codes.out_of_room()) {
			if (!for_moves) reach_limit(limit_kind::memory);
			note_missing("the memory limit of the command was reached");
		}
		// with no memory limit, a table bounded by nothing but the ids of
		// its nodes that fills them before a verdict has outgrown what one
		// table holds, which no limit of the command sets
		if (!for_moves && !size.nodes && !wins && codes.out_of_room())
			drops.error(code::out_of_range, "The data game over codes "
				"needs more BDD nodes than one table can name");
		return { codes.bounded_out || (size.nodes && codes.out_of_room()),
			codes.out_of_room() };
	};
	// whether the codes built again may decide what the first codes left
	// open: the first window declined, or a bound gave its codes up
	bool again = !window;
	// Counts a solve that ended, for the benchmarks: which way it went, whether
	// it decided, and the nodes its table could have (0 without a bound) or the
	// work its formulas took (0 when none is counted). Nothing is said of a
	// game its first solve decides, as most are.
	bool only_solve = true;
	auto count_solve = [&](bool by_codes, size_t amount) {
		if (!wins || !only_solve) r.report().count(by_codes
			? wins ? "data_game_codes_decided" : "data_game_codes_gave_up"
			: wins ? "data_game_formulas_decided"
				: "data_game_formulas_gave_up", amount);
		only_solve = false;
	};
	// Regions that keep quantifiers give moves to play only where their
	// algebra gives models of their questions (closed_regions_give_moves), and
	// not where they are decided group by group. Elsewhere, for a caller that
	// needs the strategy, only the environment's win there decides the game, as
	// it decides the verdict of a caller that asks for no strategy.
	// Regions that hold constants rigid are won for the values of a
	// condition, as class codes that read constants are: such a game
	// has no strategy until the values are chosen.
	const bool one_group = atoms_in_one_closed_group<node>(atoms);
	auto moves_on = [&](size_t closed_type) {
		return !atoms_read_constants && one_group
			&& closed_regions_give_moves<node>(closed_type); };
	// The game played on `regions`: it sets `wins` when they decide it, and
	// the strategy of a won game when one is asked for and its moves are read
	// there. With `moves_only` the game is won already and played for its
	// strategy alone.
	auto on_formulas = [&](formula_regions<node>& regions, bool moves_only) {
		const auto mode = regions.closed_type;
		const bool rigid = mode && atoms_read_constants;
		const bool closed_moves = mode && moves_on(*mode);
		const bool loss_only = mode && !rigid && keep && needs_strategy;
		if (!moves_only) {
			data_game_solver solver(regions, arena, false, deadline,
				!atoms_read_constants);
			auto w = solver.solve_all();
			if (w && regions.charge(w->sys[arena.init].asked))
				wins = regions.reached(w->sys[arena.init]);
			// quick questions settle what every value of the constants wins
			if (regions.quick_left && regions.won_for)
				regions.won_for = nullptr, wins.reset();
			// an initial region that reads no constant is won for every
			// value or for none
			if (rigid && w && (regions.won_for || wins)) {
				tref cond = regions.won_for ? regions.won_for
					: *wins ? tau::_T() : tau::_F();
				// the quantifiers of the steps before step 0 are
				// eliminated where the normalizer can, as on class codes;
				// those it leaves stand
				if (!tau::get(cond).equals_T()
					&& !tau::get(cond).equals_F())
				{
					auto n = normalize_non_temp<node>(cond);
					if (n.has_value() && n.value()) cond = n.value();
					drops.append(std::move(n).report());
				}
				LOG_DEBUG << "Data game on regions that keep their "
					"quantifiers and hold the constants rigid: won "
					"exactly for " << LOG_FM(cond);
				if (constants_condition)
					*constants_condition = tau::geth(cond);
			}
			if (loss_only && !closed_moves && wins && *wins) wins.reset();
			count_solve(false, regions.work);
		}
		if (!keep || !wins || !*wins) return;
		// so a game won there has no strategy, whatever stopped the codes
		// and the regions before
		if (mode && !closed_moves) {
			if (!rigid) note_missing("the game was won on regions that keep "
				"their quantifiers, which give no moves to play");
			return;
		}
		// The verdict stands, so its bound on the work does not stop the
		// moves. The build reads the eliminations of the verdict's regions
		// back, or the closed regions as they are.
		regions.unbounded();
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
		// closed regions are played online, each move a model of
		// its closed question
		std::shared_ptr<formula_strategy<node>> st = closed_moves
			? std::shared_ptr<formula_strategy<node>>(std::make_shared<
				closed_formula_strategy<node>>(*mode))
			: std::make_shared<formula_strategy<node>>();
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
		st->won_init = tau::geth(b->sys[arena.init].shown);
		*strategy = st;
		have_strategy = true;
	};
	if (window) {
		const data_game_bdd_size size = data_game_bdd_caps(!codes_only);
		std::optional<codes_end> end;
		// a win of a small table that has no room for its moves
		std::optional<bool> known;
		const bool shows = formula_work_shows<node>(*window);
		const auto closed = !shows && formulas && one_group
			? closed_decision_type<node>(atoms) : std::nullopt;
		if (!codes_only && (formulas || !keep) && !data_game_test_max_nodes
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
				end = on_codes(*window, { turn.nodes, size.memo, false,
					false, data_game_turn_collections }, true);
				count_solve(true, turn.nodes);
				if (keep && wins && *wins && !have_strategy && !constants_won)
					std::swap(known, wins), end->full = true;
				// Codes that decline the game do so in any table. A circuit past
				// its share of a small one, as a sum of floats, can fit a large one.
				if (wins || !(end->full || end->bounded) || !formulas) break;
				end.reset();
				time_budget_handled budget;
				if (closed) regions.quick_left = data_game_quick_questions;
				regions.resume(turn.work);
				on_formulas(regions, false);
				if (budget.ran_out()) wins.reset();
				if (wins) drops.append(std::move(regions.rep));
				if (wins) break;
				// Regions that failed for another reason than their work
				// would fail again: what they say comes from the formula
				// regions after the codes, which meet the same. Quick
				// questions get one turn, as another would ask the same.
				more = regions.over && !closed;
				turn.nodes *= turn.growth, turn.work *= turn.growth;
			}
		}
		if (!wins && !end) {
			end = on_codes(*window, size, !codes_only);
			count_solve(true, size.nodes);
		}
		if (!wins) wins = known;
		again = end && end->bounded;
		codes_capped_out = size.memory_capped && end && end->full;
	}
	// codes the first table cannot hold leave the game to the formulas, and
	// those with quantifiers the normalizer leaves standing to a type whose
	// owner decides them whole, the parts of other groups decided apart
	std::vector<std::optional<size_t>> modes{ std::nullopt };
	if (auto t = closed_decision_type<node>(atoms)) modes.push_back(t);
	for (auto mode : modes) {
		// a quick game (data_game_work_scope) keeps to its bound here too, and
		// regions that keep their quantifiers count no work
		if (mode && data_game_most_work) break;
		// a game won whose strategy did not fit the codes, or could not be
		// read on the normalized formulas, is solved again for its moves
		// alone: on the normalized formulas, then on regions that keep
		// quantifiers where those give moves
		const bool moves_only = wins && *wins && keep && !have_strategy
			&& !constants_won;
		if (!formulas || (wins && !moves_only)) break;
		// Regions that keep quantifiers ask whether one is another or lies
		// in it, and each holds the whole step again, below more of them. A
		// caller that knows one question for the game asks that first. A win
		// it gives has no moves, so it is no win for one that asks for them.
		if (mode && !wins && question) {
			const auto won = (*question)();
			if (won && (!*won || !keep)) {
				LOG_DEBUG << "Data game decided by the question of its "
					"caller: " << (*won ? "won" : "lost");
				wins = won;
				break;
			}
		}
		if (moves_only && mode && !moves_on(*mode)) break;
		// The questions of closed regions are bounded as all others: by
		// the limits of the command.
		formula_regions<node> regions(arena, mode);
		if (data_game_most_work) regions.resume(data_game_most_work);
		on_formulas(regions, moves_only);
		drops.append(std::move(regions.rep));
	}
	// The game is still open, after the formula regions or with none to
	// follow, and a bound of the first codes, or of their window, kept them
	// from it: the codes are built again with none of those bounds, and only
	// the limits of the command end them (on_codes). A caller that asks for
	// the codes alone (`formulas` and `codes_only` unset) has the formula
	// regions to come, and they come first; one that unsets `codes_again`
	// builds the codes again later itself.
	if (!wins && ((formulas && codes_again) || codes_only) && again
		&& !data_game_most_work)
	{
		if (!window) make_wide();
		if (const code_window* win = window ? &*window
			: wide ? &*wide : nullptr)
		{
			LOG_DEBUG << "Data game open: its codes are built again without "
				"the bounds of the first table";
			// what stopped the strategy of the first codes stops none now
			missing.clear();
			const data_game_bdd_size size = data_game_bdd_caps(false);
			(void) on_codes(*win, size, false);
			count_solve(true, size.nodes);
		}
	}
	// A game won with no strategy, its moves past the bounds of the first
	// codes and unread on the formula regions: the codes are built again
	// without those bounds for its moves alone, as above, and its verdict
	// stands whatever they give.
	if (keep && wins && *wins && !have_strategy && !constants_won
		&& !atoms_read_constants && !codes_unbounded
		&& ((formulas && codes_again) || codes_only))
	{
		if (!window) make_wide();
		if (const code_window* win = window ? &*window
			: wide ? &*wide : nullptr)
		{
			LOG_DEBUG << "Data game won with no strategy: its codes are "
				"built again without the bounds of the first table for its "
				"moves";
			const std::optional<bool> verdict = wins;
			(void) on_codes(*win, data_game_bdd_caps(false), false, true);
			wins = verdict;
		}
	}
	if (unbuilt && keep && wins && *wins && !have_strategy)
		*unbuilt = missing;
	// the memory limit kept the codes from the game, and the formula
	// regions did not decide it: that limit is reached, not UNKNOWN
	if (!wins && formulas && codes_capped_out)
		reach_limit(limit_kind::memory);
	LOG_DEBUG << "Data game solved on " << arena.v.size() << " vertices: "
		<< (wins ? (*wins ? "system wins" : "environment wins")
			: "undecided");
	if (!wins) {
		r.append(std::move(drops));
		if (r.report().has_error()) return r;
		return r.with_value(data_game_verdict::undecided);
	}
	// the game is decided: a decider that lost is only history
	drops.demote_errors_to_warnings();
	r.append(std::move(drops));
	return r.with_value(*wins ? data_game_verdict::realizable
		: data_game_verdict::unrealizable);
}

// A won data game and its strategy, kept by a data_game_reuse_scope; with
// no strategy, `unbuilt` says what kept it from being built.
template <NodeType node>
struct won_data_game {
	std::string skeleton;
	std::vector<std::pair<htref, std::string>> atoms;
	std::vector<std::string> input_props, output_props;
	bool formulas = false;
	std::shared_ptr<data_game_strategy<node>> strategy;
	std::string unbuilt;
	// the arena a caller built, with handles that keep its labels
	std::optional<data_arena<node>> direct = std::nullopt;
	std::vector<htref> labels = {};
};

// Whether two arenas are the same game: the same vertices, owners,
// priorities, choosers and edges, the labels compared as trees.
template <NodeType node>
static bool same_data_arena(const data_arena<node>& a,
	const data_arena<node>& b)
{
	if (a.init != b.init || a.v.size() != b.v.size()
		|| a.steady != b.steady
		|| !std::ranges::equal(a.layers, b.layers,
			[](const auto& x, const auto& y) {
				return x.steps == y.steps && x.plays == y.plays; }))
		return false;
	for (size_t i = 0; i < a.v.size(); ++i) {
		const auto& [xp, xprio, xpicks, xedges] = a.v[i];
		const auto& [yp, yprio, ypicks, yedges] = b.v[i];
		if (xp != yp || xprio != yprio || xpicks != ypicks
			|| xedges.size() != yedges.size())
			return false;
		for (size_t j = 0; j < xedges.size(); ++j) {
			const auto& e = xedges[j];
			const auto& f = yedges[j];
			if (e.dst != f.dst || e.shift != f.shift
				|| !tree<node>::subtree_equals(e.label, f.label))
				return false;
		}
	}
	return true;
}

template <NodeType node>
std::vector<won_data_game<node>>*& won_data_games() {
	static thread_local std::vector<won_data_game<node>>* games = nullptr;
	return games;
}

// While a scope is open, a won data game keeps its strategy, and a later
// call that asks the same game for its strategy takes it instead of solving
// the game again. api::realizable opens one, so that its self-check plays
// the strategy of the verdict. A strategy is handed out once: a run plays
// it, and a played strategy holds the state of its play. A won game whose
// strategy could not be built is kept without one, with what stopped it.
template <NodeType node>
struct data_game_reuse_scope {
	std::vector<won_data_game<node>> games;
	std::vector<won_data_game<node>>* outer = won_data_games<node>();
	data_game_reuse_scope() { won_data_games<node>() = &games; }
	~data_game_reuse_scope() { won_data_games<node>() = outer; }
	data_game_reuse_scope(const data_game_reuse_scope&) = delete;
	data_game_reuse_scope& operator=(const data_game_reuse_scope&) = delete;
	// What kept the strategy of a game won in this scope from being
	// built; empty when every won game has its strategy.
	std::string unbuilt() const {
		for (const auto& g : games)
			if (!g.strategy && !g.unbuilt.empty()) return g.unbuilt;
		return {};
	}
};

// solve_data_game_once, except that inside a data_game_reuse_scope a game
// won before is not solved again.
template <NodeType node>
result<data_game_verdict> solve_data_game(const std::string& skeleton,
	const std::vector<std::pair<tref, std::string>>& atoms,
	const std::vector<std::string>& input_props,
	const std::vector<std::string>& output_props, bool formulas,
	std::shared_ptr<data_game_strategy<node>>* strategy = nullptr,
	std::string* unbuilt = nullptr, bool codes_only = false,
	bool codes_again = true, const data_arena<node>* direct = nullptr)
{
	auto* games = won_data_games<node>();
	if (!games) return solve_data_game_once<node>(skeleton, atoms,
		input_props, output_props, formulas, strategy, nullptr, unbuilt,
		codes_only, true, codes_again, direct);
	auto same = [&](const won_data_game<node>& g) {
		if (g.direct.has_value() != (direct != nullptr)
			|| (direct && !same_data_arena<node>(*g.direct, *direct)))
			return false;
		return g.formulas == formulas && g.skeleton == skeleton
			&& g.input_props == input_props
			&& g.output_props == output_props
			&& std::ranges::equal(g.atoms, atoms,
				[](const auto& kept, const auto& asked) {
					return kept.first->get() == asked.first
						&& kept.second == asked.second;
				});
	};
	if (auto it = std::ranges::find_if(*games, same); it != games->end()) {
		result<data_game_verdict> r;
		r.report().count("data_games_reused", (size_t) 1);
		LOG_DEBUG << "Data game won before in this scope: its strategy "
			"is reused";
		if (strategy) {
			*strategy = std::move(it->strategy);
			if (unbuilt) *unbuilt = it->unbuilt;
			games->erase(it);
		}
		return r.with_value(data_game_verdict::realizable);
	}
	std::shared_ptr<data_game_strategy<node>> won;
	std::string why;
	// The strategy of a game won here is kept for a later caller, which
	// needs it; this call needs it only when it asks for it.
	auto verdict = solve_data_game_once<node>(skeleton, atoms, input_props,
		output_props, formulas, &won, nullptr, &why, codes_only,
		strategy != nullptr, codes_again, direct);
	if (strategy) {
		*strategy = std::move(won);
		if (unbuilt) *unbuilt = std::move(why);
	} else if (won || !why.empty()) {
		won_data_game<node> g{ skeleton, {}, input_props, output_props,
			formulas, std::move(won), std::move(why) };
		for (const auto& [atom, prop] : atoms)
			g.atoms.emplace_back(tree<node>::geth(atom), prop);
		if (direct) {
			g.direct = *direct;
			for (const auto& x : direct->v)
				for (const auto& e : x.edges)
					g.labels.push_back(tree<node>::geth(e.label));
		}
		games->push_back(std::move(g));
	}
	return verdict;
}

// The values of the uninterpreted constants a game with the strategy @p won
// is won for, of a game solve_data_game_once gave no condition with. nullptr
// when the strategy does not say; with @p exact, also where it says only that
// every value wins the game it was read from.
template <NodeType node>
result<tref> won_game_condition(data_game_strategy<node>* won,
	bool exact)
{
	using tau = tree<node>;
	result<tref> r;
	// won over BDD codes that read no constant: the game is won for every
	// value of the constants
	const auto* st = dynamic_cast<formula_strategy<node>*>(won);
	if (!st) return r.with_value(exact ? nullptr : tau::_T());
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
