// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include <map>
#include <tuple>

#include "fixpoint_route.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "fixpoint_route"

namespace idni::tau_lang {

namespace fixpoint_route_detail {

using kind = fixpoint_part_kind;
using role = fixpoint_part_role;

template <NodeType node>
tref peel(tref n) {
	using tau = tree<node>;
	while (tau::get(n).child_is(tau::wff_parenthesis))
		n = tau::get(n)[0].first();
	return n;
}

// The conjuncts of @p fm, in order, with their parentheses peeled.
template <NodeType node>
trefs conjuncts(tref fm) {
	using tau = tree<node>;
	trefs out;
	for (trefs todo{ fm }; !todo.empty(); ) {
		tref n = peel<node>(todo.back());
		todo.pop_back();
		if (const auto& t = tau::get(n); t.child_is(tau::wff_and)) {
			todo.push_back(t[0].second());
			todo.push_back(t[0].first());
		} else out.push_back(n);
	}
	return out;
}

template <NodeType node>
bool has_temporal_operator(tref n) {
	using tau = tree<node>;
	return tau::get(n).find_top([](tref x) {
		return is_temporal_quantifier<node>(x)
			|| tau::get(x).is(tau::wff_once)
			|| tau::get(x).is(tau::wff_historically);
	}) != nullptr;
}

// A formula over fixed positions: no temporal operator, no time constraint
// and no stream read at a relative step.
template <NodeType node>
bool is_fixed_conjunct(tref n) {
	using tau = tree<node>;
	if (has_temporal_operator<node>(n)
		|| tau::get(n).find_top(is<node, tau::constraint>)) return false;
	for (tref v : tau::get(n).select_top(is_child<node, tau::io_var>))
		if (!is_io_initial<node>(v)) return false;
	return true;
}

// The kind and the body of the statement @p n, or nullopt when it is none
// of the route's.
template <NodeType node>
std::optional<std::pair<kind, tref>> read_part(tref n) {
	using tau = tree<node>;
	n = peel<node>(n);
	const auto& t = tau::get(n);
	auto body_ok = [](tref b) { return !has_temporal_operator<node>(b); };
	if (t.child_is(tau::wff_sometimes)) {
		tref b = t[0].first();
		if (!body_ok(b)) return std::nullopt;
		return std::make_pair(kind::sometimes, b);
	}
	if (t.child_is(tau::wff_always)) {
		tref b = peel<node>(t[0].first());
		if (const auto& bt = tau::get(b); bt.child_is(tau::wff_sometimes)) {
			tref g = bt[0].first();
			if (!body_ok(g)) return std::nullopt;
			return std::make_pair(kind::recurring, g);
		}
		if (!body_ok(b)) return std::nullopt;
		return std::make_pair(kind::always, t[0].first());
	}
	if (is_fixed_conjunct<node>(n))
		return std::make_pair(kind::fixed, n);
	return std::nullopt;
}

// The last fixed step @p f reads, -1 when it reads none.
template <NodeType node>
int_t last_fixed_step(tref f) {
	using tau = tree<node>;
	int_t last = -1;
	for (tref v : tau::get(f).select_top(is_child<node, tau::io_var>))
		if (is_io_initial<node>(v))
			last = std::max(last, get_io_time_point<node>(v));
	return last;
}

// The largest numeral of a time constraint of @p f, -1 when it has none.
template <NodeType node>
int_t last_constraint_numeral(tref f) {
	using tau = tree<node>;
	int_t last = -1;
	for (tref ctn : tau::get(f).select_all(is<node, tau::constraint>)) {
		const auto& c = tau::get(ctn);
		const bool num_left = c[0][0].is(tau::num);
		last = std::max(last, (int_t) get_payload_int<node>(
			num_left ? c[0][0] : c[0][1]));
	}
	return last;
}

// The instance of @p f at step @p t, read from step @p s >= t: its time
// constraints decided at t, a read x[t-k] spelled x[t-(s-t+k)] and a read
// x[p] of a fixed step p <= s spelled x[t-(s-p)], each stream on its side.
// The game reads it at step s, where every position it reads is known.
template <NodeType node>
tref instance_from(tref f, int_t t, int_t s) {
	using tau = tree<node>;
	subtree_map<node, tref> values;
	for (tref c : tau::get(f).select_top(is<node, tau::constraint>))
		values.emplace(c, tau::trim(ctn_holds_at<node>(c, t)
			? tau::_T() : tau::_F()));
	if (!values.empty()) f = rewriter::replace<node>(f, values);
	subtree_map<node, tref> m;
	for (tref v : tau::get(f).select_top(is_child<node, tau::io_var>)) {
		const int_t back = is_io_initial<node>(v)
			? s - get_io_time_point<node>(v)
			: get_io_var_shift<node>(v) + (s - t);
		DBG(assert(back >= 0);)
		const size_t tid = find_ba_type<node>(v);
		const std::string& name = get_var_name<node>(v);
		const bool in = is_input_stream<node>(v);
		m[v] = back == 0
			? tau::trim(in
				? tau::build_in_var_at_t(build_var_name<node>(name), tid)
				: tau::build_out_var_at_t(build_var_name<node>(name), tid))
			: tau::trim(in
				? tau::build_in_var_at_t_minus(name, (size_t)back, tid)
				: tau::build_out_var_at_t_minus(name, (size_t)back, tid));
	}
	return m.empty() ? f : rewriter::replace<node>(f, m);
}

// The predicates of one step of the game: the conjunction of the hard,
// assumed and guaranteed obligations read there, and per sometimes goal the
// disjunction of its instances read there. At the steps that repeat, also
// the bodies of the recurring goals.
template <NodeType node>
struct step_predicates {
	tref hard, assumed, guaranteed;
	trefs sometimes;
	trefs recurring_assumed, recurring_guaranteed;
};

// The control of a vertex of the game: the step (n, the first step that
// repeats, for every later one), the mode (0 no guarantee broken, 1 a
// guarantee broken, 2 an assumption broken), the recurring goal pursued,
// the recurring assumption awaited and the sometimes goals met.
struct control {
	int_t step = 0;
	int mode = 0;
	size_t goal = 0, assumed = 0;
	std::vector<bool> met;
	auto key() const { return std::tie(step, mode, goal, assumed, met); }
	bool operator<(const control& o) const { return key() < o.key(); }
};

template <NodeType node>
struct game {
	data_arena<node> arena;
	std::vector<std::pair<tref, std::string>> atoms;
};

// The game of @p s, or nullopt when the route does not take it.
template <NodeType node>
std::optional<game<node>> build_game(const fixpoint_shape<node>& s) {
	using tau = tree<node>;
	using arena_t = data_arena<node>;
	using chooser = typename arena_t::chooser;
	const auto& parts = s.parts;
	for (const auto& p : parts)
		for (tref v : tau::get(p.body).select_top(
				is_child<node, tau::io_var>))
			if (io_var_direction<node>(tau::trim(v)) == 0)
				return std::nullopt;
	// the start of each part: the deepest lookback of its clause
	std::vector<int_t> start(parts.size(), 0);
	// n: the first step from which every step reads the same predicates
	int_t n = 0;
	for (size_t i = 0; i < parts.size(); ++i) {
		const auto& p = parts[i];
		start[i] = skeleton_clause_start<node>(p.clause);
		n = std::max({ n, start[i], last_constraint_numeral<node>(p.body)
			+ 1, last_fixed_step<node>(p.body) + 1 });
	}
	// the sometimes goals, assumed and guaranteed, in the order of parts
	std::vector<size_t> sometimes_of(parts.size(), 0);
	size_t goals_f = 0;
	for (size_t i = 0; i < parts.size(); ++i)
		if (parts[i].kind == kind::sometimes) sometimes_of[i] = goals_f++;
	std::vector<step_predicates<node>> steps(static_cast<size_t>(n) + 1);
	for (auto& sp : steps) {
		sp.hard = sp.assumed = sp.guaranteed = tau::_T();
		sp.sometimes.assign(goals_f, tau::_F());
	}
	auto obligation = [&](role r, size_t at) -> tref& {
		auto& sp = steps[at];
		return r == role::hard ? sp.hard
			: r == role::assumption ? sp.assumed : sp.guaranteed;
	};
	// The instance of part i at step t, read at the step its last read
	// knows; false when the instance at a repeating step reads a fixed
	// position, which no repeating vertex can name.
	auto place = [&](size_t i, int_t t) {
		const auto& p = parts[i];
		const int_t at = std::max(t, last_fixed_step<node>(p.body));
		if (t >= n && at > t) return false;
		tref inst = instance_from<node>(p.body, t, at);
		if (t >= n && last_fixed_step<node>(inst) >= 0) return false;
		const size_t k = static_cast<size_t>(std::min(at, n));
		switch (p.kind) {
		case kind::always: case kind::fixed: {
			tref& o = obligation(p.role, k);
			o = tau::build_wff_and(o, inst);
			break;
		}
		case kind::sometimes: {
			tref& d = steps[k].sometimes[sometimes_of[i]];
			d = tau::build_wff_or(d, inst);
			break;
		}
		case kind::recurring:
			(p.role == role::assumption ? steps[k].recurring_assumed
				: steps[k].recurring_guaranteed).push_back(inst);
			break;
		}
		return true;
	};
	for (size_t i = 0; i < parts.size(); ++i) {
		const auto& p = parts[i];
		if (p.kind == kind::fixed) {
			const int_t at = std::max<int_t>(last_fixed_step<node>(p.body),
				0);
			tref& o = obligation(p.role, static_cast<size_t>(at));
			o = tau::build_wff_and(o, instance_from<node>(p.body, at, at));
			continue;
		}
		if (p.kind != kind::recurring)
			for (int_t t = start[i]; t < n; ++t) {
				check_limits();
				if (!place(i, t)) return std::nullopt;
			}
		if (!place(i, n)) return std::nullopt;
	}
	// The recurring goals and assumptions: a body read at the repeating
	// steps, or the sometimes goal met (a latch of the control).
	struct goal { tref body; size_t met; };
	std::vector<goal> gs, as;
	for (tref g : steps[n].recurring_guaranteed) gs.push_back({ g, 0 });
	for (tref a : steps[n].recurring_assumed) as.push_back({ a, 0 });
	for (size_t i = 0; i < parts.size(); ++i)
		if (parts[i].kind == kind::sometimes)
			(parts[i].role == role::assumption ? as : gs)
				.push_back({ nullptr, sometimes_of[i] });
	const size_t m = gs.size(), k = as.size();
	LOG_DEBUG << "Fixpoint route game: " << n << " first steps, "
		<< m << " recurring goals, " << k << " recurring assumptions, "
		<< goals_f << " sometimes goals";

	game<node> out;
	auto& a = out.arena;
	// the atoms: every predicate a label reads, each once
	subtree_map<node, size_t> atom_index;
	auto atom = [&](tref f) {
		const auto& t = tau::get(f);
		if (t.equals_T() || t.equals_F()) return;
		// spelled as the labels are
		f = shift_io_vars<node>(f, 0);
		if (atom_index.contains(f)) return;
		atom_index.emplace(f, out.atoms.size());
		out.atoms.emplace_back(f, "p" + std::to_string(out.atoms.size()));
	};
	for (const auto& sp : steps) {
		atom(sp.hard), atom(sp.assumed), atom(sp.guaranteed);
		for (tref f : sp.sometimes) atom(f);
		for (tref f : sp.recurring_assumed) atom(f);
		for (tref f : sp.recurring_guaranteed) atom(f);
	}
	// vertices 0 and 1 are the sinks the system and the environment win
	const size_t sys_sink = 0, env_sink = 1;
	a.v.resize(2);
	a.v[sys_sink] = { 0, 1, chooser::none, { { tau::_T(), sys_sink, false } } };
	a.v[env_sink] = { 0, 0, chooser::none, { { tau::_T(), env_sink, false } } };
	// max parity, odd for the system: a wrap of the recurring goals 3, of
	// the recurring assumptions 2, else 1 with assumptions to wait for and
	// 2 without, where every play must wrap the goals; an assumption broken
	// 1, a guarantee broken 2 with a wrap of the assumptions or without
	// assumptions, else 1
	auto priority = [&](int mode, bool gwrap, bool awrap) {
		if (mode == 2) return 1;
		if (mode == 0 && gwrap) return 3;
		if (awrap || k == 0) return 2;
		return 1;
	};
	std::map<control, size_t> sys_of;
	std::map<std::pair<control, int>, size_t> env_of;
	std::vector<control> todo;
	auto sys_vertex = [&](const control& c) {
		if (auto it = sys_of.find(c); it != sys_of.end()) return it->second;
		const size_t id = a.v.size();
		a.v.push_back({ 1, 0, chooser::outputs, {} });
		sys_of.emplace(c, id);
		todo.push_back(c);
		return id;
	};
	auto env_vertex = [&](const control& c, int prio) {
		auto key = std::make_pair(c, prio);
		if (auto it = env_of.find(key); it != env_of.end())
			return it->second;
		const size_t id = a.v.size();
		a.v.push_back({ 0, prio, chooser::inputs, {} });
		env_of.emplace(key, id);
		const size_t to = sys_vertex(c);
		a.v[id].edges.push_back({ tau::_T(), to, false });
		return id;
	};
	control init;
	init.met.assign(goals_f, false);
	a.init = env_vertex(init, priority(0, false, false));
	auto conj = [](const trefs& fs) {
		tref x = tau::_T();
		for (tref f : fs) x = tau::build_wff_and(x, f);
		return x;
	};
	while (!todo.empty()) {
		check_limits();
		const control c = todo.back();
		todo.pop_back();
		const size_t id = sys_of.at(c);
		const auto& sp = steps[static_cast<size_t>(c.step)];
		const bool repeating = c.step == n;
		control next = c;
		next.step = repeating ? n : c.step + 1;
		std::vector<typename arena_t::edge> edges;
		auto edge = [&](tref label, const control& to, int prio) {
			if (tau::get(label).equals_F()) return;
			edges.push_back({ shift_io_vars<node>(label, 0),
				env_vertex(to, prio), true });
		};
		if (c.mode == 2) {
			control w = next;
			w.goal = w.assumed = 0;
			w.met.assign(goals_f, false);
			edge(sp.hard, w, priority(2, false, false));
		} else {
			// an assumption broken: the system keeps the hard part
			{
				control w = next;
				w.mode = 2, w.goal = w.assumed = 0;
				w.met.assign(goals_f, false);
				edge(tau::build_wff_and(sp.hard,
					tau::build_wff_neg(sp.assumed)), w,
					priority(2, false, false));
			}
			// the sometimes goals the step can meet: each subset of the
			// unmet ones whose instances it reads
			std::vector<size_t> open;
			for (size_t q = 0; q < goals_f; ++q)
				if (!c.met[q] && !tau::get(sp.sometimes[q]).equals_F())
					open.push_back(q);
			for (size_t mask = 0; mask < (size_t{ 1 } << open.size());
				++mask)
			{
				trefs label{ sp.hard, sp.assumed };
				std::vector<bool> met = c.met;
				for (size_t b = 0; b < open.size(); ++b) {
					const bool yes = (mask >> b) & 1;
					tref f = sp.sometimes[open[b]];
					label.push_back(yes ? f : tau::build_wff_neg(f));
					if (yes) met[open[b]] = true;
				}
				// the guarantees kept, or broken (mode 1)
				for (int mode : { 0, 1 }) {
					if (c.mode == 1 && mode == 0) continue;
					trefs l = label;
					if (c.mode == 0) l.push_back(mode == 0 ? sp.guaranteed
						: tau::build_wff_neg(sp.guaranteed));
					// The goal and the assumption of the repeating steps:
					// a body read there (both values, as two edges), a
					// sometimes goal met, or none.
					struct option { tref label; bool holds; };
					auto options = [&](const std::vector<goal>& list,
						size_t j, bool used)
					{
						std::vector<option> o;
						if (!repeating || !used || list.empty())
							return std::vector<option>{
								{ tau::_T(), list.empty() && repeating } };
						const auto& g = list[j];
						if (!g.body) return std::vector<option>{
							{ tau::_T(), (bool) met[g.met] } };
						o.push_back({ g.body, true });
						o.push_back({ tau::build_wff_neg(g.body), false });
						return o;
					};
					for (const auto& og : options(gs, c.goal, mode == 0))
					for (const auto& oa : options(as, c.assumed, k > 0)) {
						control to = next;
						to.mode = mode, to.met = met;
						bool gwrap = false, awrap = false;
						if (repeating && mode == 0 && og.holds) {
							gwrap = m == 0 || c.goal + 1 == m;
							to.goal = m == 0 ? 0 : (c.goal + 1) % m;
						}
						if (repeating && k > 0 && oa.holds) {
							awrap = c.assumed + 1 == k;
							to.assumed = (c.assumed + 1) % k;
						}
						trefs ll = l;
						ll.push_back(og.label);
						ll.push_back(oa.label);
						edge(conj(ll), to, priority(mode, gwrap, awrap));
					}
				}
			}
		}
		// a valuation no edge admits ends the play: the system loses
		tref covered = tau::_F();
		for (const auto& e : edges)
			covered = tau::build_wff_or(covered, e.label);
		edges.push_back({ tau::build_wff_neg(covered), env_sink, true });
		a.v[id].edges = std::move(edges);
	}
	LOG_DEBUG << "Fixpoint route game: " << a.v.size() << " vertices, "
		<< out.atoms.size() << " atoms";
	return out;
}

} // namespace fixpoint_route_detail

/** @internal @copydoc fixpoint_route_shape @endinternal */
template <NodeType node>
std::optional<fixpoint_shape<node>> fixpoint_route_shape(tref fm) {
	using tau = tree<node>;
	using namespace fixpoint_route_detail;
	if (!fm || ltl_finite_routing() || has_program_set_stream<node>(fm)
		// a call hides what its definition reads
		|| tau::get(fm).find_top(is<node, tau::ref>))
		return std::nullopt;
	fixpoint_shape<node> s;
	// Adds the parts of @p f with role @p r, read in clause @p clause, or
	// of each conjunct as its own clause when @p clause is null; false
	// when one is not of the route.
	auto add = [&s](tref f, role r, tref clause) {
		for (tref c : conjuncts<node>(f)) {
			auto p = read_part<node>(c);
			if (!p) return false;
			s.parts.push_back({ p->first, r, p->second,
				clause ? clause : c });
		}
		return true;
	};
	trefs outside;
	for (tref c : conjuncts<node>(fm)) {
		if (!tau::get(c).child_is(tau::wff_imply)) {
			outside.push_back(c);
			continue;
		}
		// one implication only: two make a Streett condition
		if (s.implication) return std::nullopt;
		s.implication = true;
		const auto& t = tau::get(c);
		if (!add(t[0].first(), role::assumption, c)
			|| !add(t[0].second(), role::guarantee, c))
			return std::nullopt;
	}
	for (tref c : outside) {
		if (!add(c, s.implication ? role::hard : role::guarantee, nullptr))
			return std::nullopt;
		// Beside an implication a goal would be a second Streett pair.
		const auto& p = s.parts.back();
		if (s.implication && p.kind != kind::always
			&& p.kind != kind::fixed) return std::nullopt;
	}
	return s;
}

/** @internal @copydoc fixpoint_route_realizable @endinternal */
template <NodeType node>
result<fixpoint_verdict> fixpoint_route_realizable(tref fm,
	int_t start_time)
{
	result<fixpoint_verdict> r;
	LOG_TRACE << "fixpoint_route_realizable/fm: " << LOG_FM(fm);
	if (start_time != 0)
		return r.with_value(fixpoint_verdict::not_taken);
	auto shape = fixpoint_route_shape<node>(fm);
	if (!shape) return r.with_value(fixpoint_verdict::not_taken);
	auto g = fixpoint_route_detail::build_game<node>(*shape);
	if (!g) {
		LOG_DEBUG << "Fixpoint route: a statement read at the repeating "
			"steps reads a fixed position, or a stream is neither an "
			"input nor an output; the LTL pipeline decides";
		return r.with_value(fixpoint_verdict::not_taken);
	}
	auto _s = r.open("fixpoint_route");
	TAU_TRY(data_game_verdict v, solve_data_game_once<node>(std::string{},
		g->atoms, {}, {}, true, nullptr, nullptr, nullptr, false, false,
		true, &g->arena));
	const fixpoint_verdict out =
		v == data_game_verdict::realizable ? fixpoint_verdict::realizable
		: v == data_game_verdict::unrealizable
			? fixpoint_verdict::unrealizable
		: fixpoint_verdict::not_taken;
	if (out == fixpoint_verdict::not_taken)
		LOG_DEBUG << "Fixpoint route: the data game leaves the game "
			"undecided; the LTL pipeline decides";
	LOG_TRACE << "fixpoint_route_realizable/result: "
		<< (out == fixpoint_verdict::realizable ? "T"
			: out == fixpoint_verdict::unrealizable ? "F" : "not taken");
	return r.with_value(out);
}

} // namespace idni::tau_lang
