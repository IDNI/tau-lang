// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include <map>
#include <set>
#include <utility>

#include "backends/bdds/data_bdd.h"
#include "fixpoint_reduction.h"
#include "fixpoint_route.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "fixpoint_route"

namespace idni::tau_lang {

namespace fixpoint_route_detail {

template <NodeType node>
bool has_temporal_operator(tref n) {
	using tau = tree<node>;
	return tau::get(n).find_top([](tref x) {
		return is_temporal_quantifier<node>(x)
			|| tau::get(x).is(tau::wff_once)
			|| tau::get(x).is(tau::wff_historically);
	}) != nullptr;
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

// The numeral of the time constraint @p c.
template <NodeType node>
int_t constraint_numeral(tref c) {
	using tau = tree<node>;
	const auto& t = tau::get(c);
	return (int_t) get_payload_int<node>(
		t[0][0].is(tau::num) ? t[0][0] : t[0][1]);
}

// The largest numeral of a time constraint of @p f, -1 when it has none.
template <NodeType node>
int_t last_constraint_numeral(tref f) {
	using tau = tree<node>;
	int_t last = -1;
	for (tref c : tau::get(f).select_all(is<node, tau::constraint>))
		last = std::max(last, constraint_numeral<node>(c));
	return last;
}

// @p f with its time constraints decided at step @p t.
template <NodeType node>
tref constraints_at(tref f, int_t t) {
	using tau = tree<node>;
	subtree_map<node, tref> values;
	for (tref c : tau::get(f).select_top(is<node, tau::constraint>))
		values.emplace(c, tau::trim(ctn_holds_at<node>(c, t)
			? tau::_T() : tau::_F()));
	return values.empty() ? f : rewriter::replace<node>(f, values);
}

// The instance at step @p t of @p f, which has no time constraint, read from
// step @p s >= t: a read x[t-k] is spelled x[t-(s-t+k)] and a read x[p] of a
// fixed step p <= s is spelled x[t-(s-p)], each stream on its side. The game
// reads it at step s, where every position it reads is known.
template <NodeType node>
tref read_from(tref f, int_t t, int_t s) {
	using tau = tree<node>;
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

// The letters of the reduction (fixpoint_reduction.h): formulas without
// temporal operator, by number. The number is the node of the formula as a
// Boolean function of its atoms, so formulas that the connectives alone make
// equal are one letter, written as the smallest formula met for it. The steps
// of the game count from the step @p from of the formulas, whose time
// constraints and fixed steps keep their own count; no formula reads a fixed
// step before @p from.
template <NodeType node>
class letters {
	using tau = tree<node>;
	const int_t from_;
	data_bdd functions_{ data_bdd::max_ids };
	uint32_t atoms_ = 0;
	enum class connective { none, neg, conj, disj, equiv };
	// a letter as a connective of letters written smaller, or as `f`; `f`
	// is built when it is asked for. One with the clock has no formula, and
	// is written with it only while no other spelling is known.
	struct spelling {
		connective k = connective::none;
		int a = 0, b = 0;
		size_t size = SIZE_MAX;
		tref f = nullptr;
		bool clock = true;
	};
	int_vector<spelling> spelled_{
		{ .size = 0, .f = tau::_F(), .clock = false },
		{ .size = 0, .f = tau::_T(), .clock = false } };
	int clock_ = -1;
	std::map<std::pair<int, bool>, int> clocked_;
	subtree_map<node, int> ids_;

	static data_bdd::id id(int l) { return static_cast<data_bdd::id>(l); }
	int spell(data_bdd::id n, const spelling& s) {
		const int l = static_cast<int>(n);
		if (n >= spelled_.size()) spelled_.resize(size_t{ n } + 1);
		if (std::pair(s.clock, s.size)
			< std::pair(spelled_[l].clock, spelled_[l].size))
				spelled_[l] = s;
		return l;
	}
	int spell(data_bdd::id n, connective k, int a, int b = 0) {
		constexpr size_t most = SIZE_MAX / 4;
		return spell(n, { k, a, b, std::min(most, spelled_[a].size
			+ (k == connective::neg ? 0 : spelled_[b].size) + 1),
			nullptr, spelled_[a].clock || spelled_[b].clock });
	}
	// a predicate, or the negation of one met before
	int atom(tref f) {
		tref no = tau::build_wff_neg(f);
		if (auto it = ids_.find(no); it != ids_.end())
			return neg(it->second);
		const uint32_t v = atoms_++;
		const int l = spell(functions_.var(v),
			{ .size = 1, .f = f, .clock = false });
		spell(functions_.var(v, false),
			{ .size = 1, .f = no, .clock = false });
		return l;
	}
	int number_new(tref f) {
		const auto& t = tau::get(f)[0];
		auto x = [&](size_t i) { return number(t.child(i)); };
		auto fold = [&](auto join) {
			int out = x(0);
			for (size_t i = 1; i < t.children_size(); ++i)
				out = join(out, x(i));
			return out;
		};
		switch (t.value.nt) {
		case tau::wff_parenthesis: return x(0);
		case tau::wff_neg: return neg(x(0));
		case tau::wff_and: return fold([&](int a, int b) {
			return conj(a, b); });
		case tau::wff_or: return fold([&](int a, int b) {
			return disj(a, b); });
		case tau::wff_imply: return disj(neg(x(0)), x(1));
		case tau::wff_rimply: return disj(x(0), neg(x(1)));
		case tau::wff_equiv: return equiv(x(0), x(1));
		case tau::wff_xor: return neg(equiv(x(0), x(1)));
		case tau::wff_conditional: {
			const int c = x(0);
			return disj(conj(c, x(1)), conj(neg(c), x(2)));
		}
		default: return atom(f);
		}
	}
	int equiv(int a, int b) {
		return spell(functions_.iff(id(a), id(b)), connective::equiv, a, b);
	}
	int last_fixed_in(tref f) const {
		const int_t last = last_fixed_step<node>(f);
		return static_cast<int>(last < 0 ? -1 : last - from_);
	}
public:
	explicit letters(int_t from) : from_(from) {}

	int number(tref f) {
		if (tau::get(f).equals_F()) return 0;
		if (tau::get(f).equals_T()) return 1;
		if (auto it = ids_.find(f); it != ids_.end()) return it->second;
		const int l = number_new(f);
		ids_.emplace(f, l);
		return l;
	}
	tref formula(int l) {
		if (spelled_[l].f) return spelled_[l].f;
		const spelling s = spelled_[l];
		tref a = formula(s.a);
		tref f = s.k == connective::neg ? tau::build_wff_neg(a)
			: s.k == connective::conj ? tau::build_wff_and(a, formula(s.b))
			: s.k == connective::disj ? tau::build_wff_or(a, formula(s.b))
			: tau::build_wff_equiv(a, formula(s.b));
		return spelled_[l].f = f;
	}

	int neg(int a) {
		return spell(functions_.neg(id(a)), connective::neg, a);
	}
	int conj(int a, int b) {
		return spell(functions_.conj(id(a), id(b)), connective::conj, a, b);
	}
	int disj(int a, int b) {
		return spell(functions_.disj(id(a), id(b)), connective::disj, a, b);
	}
	int first_steps(int l) {
		tref f = formula(l);
		return static_cast<int>(std::max({
			last_constraint_numeral<node>(f) + 1 - from_,
			int_t{ last_fixed_in(f) } + 1, body_max_lookback<node>(f) }));
	}
	void changes(int l, std::set<int>& at) {
		tref f = formula(l);
		auto named = [&](int_t step) {
			at.insert(static_cast<int>(step - from_));
			at.insert(static_cast<int>(step - from_ + 1));
		};
		for (tref v : tau::get(f).select_top(is_child<node, tau::io_var>))
			if (is_io_initial<node>(v)) named(get_io_time_point<node>(v));
		for (tref c : tau::get(f).select_all(is<node, tau::constraint>))
			named(constraint_numeral<node>(c));
	}
	int clock() {
		if (clock_ < 0) clock_ = spell(functions_.var(atoms_++),
			{ .size = 1, .clock = true });
		return clock_;
	}
	int clocked(int l, bool last) {
		if (l == clock_) return last;
		if (!spelled_[l].clock) return l;
		if (auto it = clocked_.find({ l, last }); it != clocked_.end())
			return it->second;
		const spelling s = spelled_[l];
		const int a = clocked(s.a, last);
		const int x = s.k == connective::neg ? neg(a)
			: s.k == connective::conj ? conj(a, clocked(s.b, last))
			: s.k == connective::disj ? disj(a, clocked(s.b, last))
			: equiv(a, clocked(s.b, last));
		return clocked_[{ l, last }] = x;
	}
	int last_fixed(int l, int t) {
		return last_fixed_in(constraints_at<node>(formula(l), from_ + t));
	}
	int instance(int l, int t, int at) {
		return number(read_from<node>(constraints_at<node>(formula(l),
			from_ + t), from_ + t, from_ + at));
	}
	int fixed_step(int l) {
		return std::max(last_fixed_in(formula(l)), 0);
	}
	int fixed_instance(int l) {
		const int_t at = from_ + fixed_step(l);
		return number(read_from<node>(formula(l), at, at));
	}
	void tick() const { check_limits(); }
};

// The formula of the reduction a wff says; -1 where a temporal operator
// stands under anything but the connectives and the temporal operators.
template <NodeType node>
class lowering {
	using tau = tree<node>;
	letters<node>& l_;
	fixpoint_reduction<letters<node>>& f_;
	subtree_map<node, int> done_;

	int lower_new(tref n) {
		const bool temporal = has_temporal_operator<node>(n);
		if (!temporal) {
			// a formula over fixed positions says the same at every step
			bool fixed = false, moving = tau::get(n)
				.find_top(is<node, tau::constraint>) != nullptr;
			for (tref v : tau::get(n).select_top(
					is_child<node, tau::io_var>))
				(is_io_initial<node>(v) ? fixed : moving) = true;
			if (!moving) return f_.fixed(l_.number(n));
			if (!fixed) return f_.letter(l_.number(n));
		}
		const auto& t = tau::get(n)[0];
		std::vector<int> x;
		auto operands = [&]() {
			for (tref c : t.get_children()) {
				x.push_back((*this)(c));
				if (x.back() < 0) return false;
			}
			return true;
		};
		switch (t.value.nt) {
		case tau::wff_parenthesis: case tau::wff_neg: case tau::wff_and:
		case tau::wff_or: case tau::wff_imply: case tau::wff_rimply:
		case tau::wff_equiv: case tau::wff_xor: case tau::wff_conditional:
		case tau::wff_always: case tau::wff_sometimes: case tau::wff_until:
		case tau::wff_release: case tau::wff_weak_until: case tau::wff_once:
		case tau::wff_historically: case tau::wff_since:
		case tau::wff_trigger:
			if (!operands()) return -1;
			break;
		default: return temporal ? -1 : f_.letter(l_.number(n));
		}
		auto same = [&](int a, int b) {
			return f_.disj(f_.conj(a, b), f_.conj(f_.neg(a), f_.neg(b)));
		};
		switch (t.value.nt) {
		case tau::wff_neg: return f_.neg(x[0]);
		case tau::wff_and: case tau::wff_or: {
			const bool all = t.is(tau::wff_and);
			int out = x[0];
			for (size_t i = 1; i < x.size(); ++i)
				out = all ? f_.conj(out, x[i]) : f_.disj(out, x[i]);
			return out;
		}
		case tau::wff_imply: return f_.disj(f_.neg(x[0]), x[1]);
		case tau::wff_rimply: return f_.disj(x[0], f_.neg(x[1]));
		case tau::wff_equiv: return same(x[0], x[1]);
		case tau::wff_xor: return same(x[0], f_.neg(x[1]));
		case tau::wff_conditional: return f_.disj(f_.conj(x[0], x[1]),
			f_.conj(f_.neg(x[0]), x[2]));
		case tau::wff_always: return f_.always(x[0]);
		case tau::wff_sometimes: return f_.sometimes(x[0]);
		case tau::wff_until: return f_.until(x[0], x[1]);
		case tau::wff_release: return f_.release(x[0], x[1]);
		case tau::wff_weak_until: return f_.weak_until(x[0], x[1]);
		case tau::wff_once: return f_.since(f_.letter(1), x[0]);
		case tau::wff_historically: return f_.trigger(f_.letter(0), x[0]);
		case tau::wff_since: return f_.since(x[0], x[1]);
		case tau::wff_trigger: return f_.trigger(x[0], x[1]);
		default: return x[0];
		}
	}
public:
	using clause_expr = fixpoint_reduction<letters<node>>::clause_expr;
	lowering(letters<node>& l, fixpoint_reduction<letters<node>>& f)
		: l_(l), f_(f) {}

	int operator()(tref n) {
		if (auto it = done_.find(n); it != done_.end()) return it->second;
		const int x = lower_new(n);
		done_.emplace(n, x);
		return x;
	}

	// The clauses of @p n, each asked at its own start, as the LTL
	// pipeline reads them (clause_start_of), and an always statement among
	// the top-level conjuncts at @p warm_up at the earliest.
	std::optional<clause_expr> clauses(tref n, int_t warm_up) {
		using kind = clause_expr::kind;
		const auto& t = tau::get(n);
		if (t.child_is(tau::wff_parenthesis))
			return clauses(t[0].first(), warm_up);
		if (t.child_is(tau::wff_and) || t.child_is(tau::wff_or)) {
			clause_expr out{ t.child_is(tau::wff_and) ? kind::all
				: kind::any };
			for (tref c : t[0].get_children()) {
				auto x = clauses(c,
					t.child_is(tau::wff_and) ? warm_up : 0);
				if (!x) return std::nullopt;
				out.of.push_back(std::move(*x));
			}
			return out;
		}
		const int x = (*this)(n);
		if (x < 0) return std::nullopt;
		const int_t start = std::max(skeleton_clause_start<node>(n),
			t.child_is(tau::wff_always) ? warm_up : 0);
		return clause_expr{ kind::clause,
			f_.clause(x, static_cast<int>(start)) };
	}
};

template <NodeType node>
struct game {
	data_arena<node> arena;
	std::vector<std::pair<tref, std::string>> atoms;
};

// The game of the reduction on the arena of the data game.
template <NodeType node>
game<node> game_on_formulas(const reduced_arena& a, letters<node>& l) {
	using tau = tree<node>;
	using chooser = typename data_arena<node>::chooser;
	game<node> out;
	// the atoms: every predicate a label reads, each once
	subtree_set<node> seen;
	auto atoms_in = [&](tref label) {
		for (trefs todo{ label }; !todo.empty(); ) {
			tref f = todo.back();
			todo.pop_back();
			const auto& t = tau::get(f);
			if (t.equals_T() || t.equals_F() || !seen.insert(f).second)
				continue;
			if (t.child_is(tau::wff_and) || t.child_is(tau::wff_or)
				|| t.child_is(tau::wff_neg)
				|| t.child_is(tau::wff_equiv)
				|| t.child_is(tau::wff_parenthesis))
			{
				for (tref c : t[0].get_children()) todo.push_back(c);
			} else out.atoms.emplace_back(f,
				"p" + std::to_string(out.atoms.size()));
		}
	};
	std::map<int, tref> labels;
	for (const auto& x : a.v) {
		const size_t id = out.arena.v.size();
		const bool sink = id == reduced_arena::system_wins
			|| id == reduced_arena::environment_wins;
		auto& y = out.arena.v.emplace_back(typename data_arena<node>::vertex{
			x.system ? 1 : 0, x.priority, sink ? chooser::none
				: x.system ? chooser::outputs : chooser::inputs, {} });
		for (const auto& e : x.edges) {
			auto [it, fresh] = labels.try_emplace(e.label, nullptr);
			if (fresh) {
				it->second = shift_io_vars<node>(l.formula(e.label), 0);
				atoms_in(it->second);
			}
			y.edges.push_back({ it->second, e.dst, x.system });
		}
	}
	out.arena.init = a.init;
	for (const auto& [steps, plays] : a.layers)
		out.arena.layers.push_back({ steps, plays });
	out.arena.steady = a.steady;
	return out;
}

// Why no game of the data game reads the streams of @p fm as the route
// gives them from step @p start_time on, nullptr when one does.
template <NodeType node>
const char* unplayable(tref fm, int_t start_time) {
	using tau = tree<node>;
	if (has_program_set_stream<node>(fm)) return "a program-set stream";
	// a call hides what its definition reads
	if (tau::get(fm).find_top(is<node, tau::ref>)) return "a call";
	// nobody plays a free variable that is no stream
	for (tref v : tau::get(fm).get_free_vars())
		if (!tau::get(v).child_is(tau::io_var)
			&& !tau::get(v).child_is(tau::uconst_name))
				return "a free variable";
	for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>)) {
		if (io_var_direction<node>(tau::trim(v)) == 0)
			return "a stream that is neither an input nor an output";
		if (is_io_initial<node>(v)) {
			if (get_io_time_point<node>(v) < start_time)
				return "a fixed step before the start";
		} else if (get_io_var_shift<node>(v) < 0)
			return "a step read ahead";
	}
	return nullptr;
}

// @p fm with each always statement among its top-level conjuncts holding from
// step @p from on.
template <NodeType node>
tref always_statements_from(tref fm, int_t from) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	if (t.child_is(tau::wff_parenthesis))
		return always_statements_from<node>(t[0].first(), from);
	if (t.child_is(tau::wff_and)) {
		trefs of;
		for (tref c : t[0].get_children())
			of.push_back(always_statements_from<node>(c, from));
		return tau::build_wff_and(of);
	}
	if (!t.child_is(tau::wff_always)) return fm;
	return tau::build_wff_always(tau::build_wff_or(
		tau::build_wff_ctn_lt(tau::get(tau::ctnvar, "t"),
			tau::get_num(static_cast<uint64_t>(from))), t[0].first()));
}

// The game of @p fm as asked from @p start_time, its always statements from
// @p warm_up steps later at the earliest, when the route takes it. An output
// of ltlsynt asked for beside the verdict needs its call.
template <NodeType node>
result<std::optional<game<node>>> game_of(tref fm, int_t start_time,
	int_t warm_up)
{
	using tau = tree<node>;
	result<std::optional<game<node>>> r;
	auto left = [&](const char* why) {
		LOG_DEBUG << "Fixpoint route: the LTL pipeline decides: " << why;
		return std::move(r).with_value(std::nullopt);
	};
	if (!ltl_fixpoint_route_param || start_time < 0
		|| !fm || !tau::get(fm).is(tau::wff)
		|| ltl_finite_routing() || ltlsynt_outputs_asked())
			return r.with_value(std::nullopt);
	TAU_TRY(fm, eliminate_quantifiers_over_time<node>(fm));
	// read as ltl_decided_formula reads it
	const bool future = tau::get(fm)
		.find_top(is_future_temporal_quantifier<node>) != nullptr;
	if (!future && has_past_operators<node>(fm)
		&& !ltl_compositional_part) fm = always_of_bare_conjuncts<node>(fm);
	else if (!has_temporal_operator<node>(fm))
		for (tref v : tau::get(fm).select_top(
				is_child<node, tau::io_var>))
			if (!is_io_initial<node>(v))
				return left("no temporal operator says when it holds");
	if (has_past_operators<node>(fm)) {
		if (start_time > 0 && !ltl_past_from_start_time)
			return left("a past operator over the steps before the start");
		if (warm_up > 0) {
			// a past operator sees the steps before the warm-up
			if (!ltl_past_from_start_time)
				fm = ask_root_past_at_step<node>(fm, std::max(warm_up,
					always_part_start<node>(fm)));
			fm = always_statements_from<node>(fm, start_time + warm_up);
			warm_up = 0;
		}
	}
	if (ltl_past_over_future_rewrite)
		fm = rewrite_past_over_future<node>(fm,
			start_time > 0 || !ltl_played_from_later_step);
	// The second round reads the fixed steps compared with a moving one
	// through held copies.
	for (bool held : { false, true }) {
		if (const char* why = unplayable<node>(fm, start_time))
			return left(why);
		letters<node> l(start_time);
		fixpoint_reduction<letters<node>> f(l);
		const auto clauses = lowering<node>(l, f).clauses(fm, warm_up);
		if (!clauses) return left("a temporal operator under a quantifier");
		if (const auto a = f.game(*clauses)) {
			auto g = game_on_formulas<node>(*a, l);
			LOG_DEBUG << "Fixpoint route game: " << f.steps()
				<< " first steps, " << f.flags() << " flags, "
				<< g.arena.v.size() << " vertices, " << g.atoms.size()
				<< " atoms";
			return r.with_value(std::move(g));
		}
		if (held) return left(f.refused());
		// a held copy reads its fixed step also before the warm-up
		if (warm_up > 0) fm = always_statements_from<node>(fm,
			start_time + std::exchange(warm_up, 0));
		TAU_TRY(fm, hold_fixed_steps_beside_relative<node>(fm));
	}
	return r.with_value(std::nullopt);
}

// The report of a game of @p fm that failed, as a rejected candidate: the
// pipeline answers, and says itself what it finds missing.
template <NodeType node, typename T>
void reject_game(result<T>& r, const char* why, tref fm, report&& tried) {
	hide_superseded_unknowns(tried);
	hide_replaced_route_configuration(tried);
	append_rejected_candidate(r, why, tree<node>::get(fm).to_str(),
		std::move(tried));
}

// Plays the game of @p fm. With @p strategy, a verdict of realizable comes
// with the strategy there; with @p needs_machine too, with one that has a
// machine.
template <NodeType node>
result<fixpoint_verdict> play(tref fm, int_t start_time, int_t warm_up,
	std::shared_ptr<data_game_strategy<node>>* strategy, bool needs_machine)
{
	result<fixpoint_verdict> r;
	auto made = game_of<node>(fm, start_time, warm_up);
	if (!made.has_value()) {
		reject_game<node>(r, "the game of the direct fixpoint route could "
			"not be built", fm, std::move(made).report());
		return r.with_value(fixpoint_verdict::not_taken);
	}
	const auto g = r.merge_take(std::move(made)).value();
	if (!g) return r.with_value(fixpoint_verdict::not_taken);
	auto _s = r.open("fixpoint_route");
	ltl_verdict_scope verdict_scope;
	ltl_undecided_checks_scope undecided_checks;
	// A machine is read off the first codes alone: the formula regions give
	// none, and codes without bounds can take minutes where the strategy of
	// the abstraction is a machine already.
	auto game = solve_data_game<node>(std::string{}, g->atoms, {}, {},
		!needs_machine, strategy, nullptr, false, !needs_machine,
		&g->arena);
	if (!game.has_value()) {
		if (strategy) *strategy = nullptr;
		reject_game<node>(r, "the game of the direct fixpoint route could "
			"not be decided", fm, std::move(game).report());
		return r.with_value(fixpoint_verdict::not_taken);
	}
	const data_game_verdict v = game.value();
	r.merge(std::move(game));
	if (v == data_game_verdict::unrealizable) {
		count_ltl_route("direct fixpoints");
		return r.with_value(fixpoint_verdict::unrealizable);
	}
	const bool played = !strategy
		|| (*strategy && (!needs_machine || (*strategy)->view));
	if (v == data_game_verdict::realizable && played) {
		count_ltl_route("direct fixpoints");
		return r.with_value(fixpoint_verdict::realizable);
	}
	if (strategy) *strategy = nullptr;
	LOG_DEBUG << "Fixpoint route: the data game leaves the game undecided "
		"or gives no strategy to play; the LTL pipeline decides";
	return r.with_value(fixpoint_verdict::not_taken);
}

// The values of the constants the game of @p fm is won for, and nullopt when
// it does not give them.
template <NodeType node>
result<std::optional<tref>> won_for(tref fm, bool exact) {
	using tau = tree<node>;
	result<std::optional<tref>> r;
	auto made = game_of<node>(fm, 0, 0);
	if (!made.has_value()) {
		reject_game<node>(r, "the game of the direct fixpoint route could "
			"not be built", fm, std::move(made).report());
		return r.with_value(std::nullopt);
	}
	const auto g = r.merge_take(std::move(made)).value();
	if (!g) return r.with_value(std::nullopt);
	auto _s = r.open("fixpoint_route");
	std::shared_ptr<data_game_strategy<node>> won;
	htref condition;
	auto game = solve_data_game_once<node>(std::string{}, g->atoms, {}, {},
		true, &won, &condition, nullptr, false, true, false, &g->arena);
	if (!game.has_value()) {
		reject_game<node>(r, "the game of the direct fixpoint route could "
			"not be decided", fm, std::move(game).report());
		return r.with_value(std::nullopt);
	}
	const data_game_verdict v = game.value();
	r.merge(std::move(game));
	if (v == data_game_verdict::undecided) return r.with_value(std::nullopt);
	if (v == data_game_verdict::unrealizable) return r.with_value(tau::_F());
	tref values = nullptr;
	if (condition) values = condition->get();
	else { TAU_TRY(values, won_game_condition<node>(won.get(), exact)); }
	if (!values || (!exact && tau::get(values).find_top([](tref n) {
		const auto& t = tau::get(n);
		return t.child_is(tau::wff_ex) || t.child_is(tau::wff_all); })))
			return r.with_value(std::nullopt);
	return r.with_value(values);
}

// The parts of @p fm that play a game each, one after the other, where the
// LTL pipeline takes them before the whole formula: one game over all of them
// grows exponentially with the parts. @p fm alone otherwise.
template <NodeType node>
trefs games_of(tref fm) {
	if (fm && !ltl_compositional_part && ltl_parts_first<node>(fm))
		if (trefs parts = ltl_played_parts<node>(fm); !parts.empty())
			return parts;
	return { fm };
}

// Whether each of @p games has a game of the route.
template <NodeType node>
bool every_game_made(const trefs& games, int_t start_time = 0,
	int_t warm_up = 0)
{
	return std::ranges::all_of(games, [&](tref part) {
		// a failure is reported by the decision, which asks again
		const auto g = game_of<node>(part, start_time, warm_up);
		return g.has_value() && g.value().has_value();
	});
}

inline const char* verdict_text(fixpoint_verdict v) {
	return v == fixpoint_verdict::realizable ? "T"
		: v == fixpoint_verdict::unrealizable ? "F" : "not taken";
}

} // namespace fixpoint_route_detail

/** @internal @copydoc fixpoint_route_plays @endinternal */
template <NodeType node>
bool fixpoint_route_plays(tref fm) {
	if (!realizability_has_game_operators<node>(fm)) return false;
	namespace fr = fixpoint_route_detail;
	const trefs games = fr::games_of<node>(inputs_before_start_as_outputs<node>(
		flatten_always_conjuncts<node>(fm)));
	const ltl_part_scope parts(games.size() > 1);
	return fr::every_game_made<node>(games);
}

/** @internal @copydoc fixpoint_route_realizable @endinternal */
template <NodeType node>
result<fixpoint_verdict> fixpoint_route_realizable(tref fm,
	int_t start_time, int_t warm_up)
{
	result<fixpoint_verdict> r;
	LOG_TRACE << "fixpoint_route_realizable/fm: " << LOG_FM(fm);
	namespace fr = fixpoint_route_detail;
	const trefs games = fr::games_of<node>(fm);
	const ltl_part_scope parts(games.size() > 1);
	fixpoint_verdict v = fixpoint_verdict::realizable;
	if (games.size() > 1) {
		LOG_DEBUG << "Fixpoint route: " << games.size()
			<< " parts sharing no output, each a game of its own";
		// no game is played when the pipeline decides one of the parts
		if (!fr::every_game_made<node>(games, start_time, warm_up))
			v = fixpoint_verdict::not_taken;
	}
	// the conjunction is realizable exactly when every part is
	for (tref part : games) {
		if (v != fixpoint_verdict::realizable) break;
		TAU_TRY(v, fr::play<node>(part, start_time, warm_up, nullptr,
			false));
	}
	if (games.size() > 1 && v != fixpoint_verdict::not_taken)
		r.report().count("ltl_compositional_parts", games.size());
	LOG_TRACE << "fixpoint_route_realizable/result: "
		<< fixpoint_route_detail::verdict_text(v);
	return r.with_value(v);
}

/** @internal @copydoc fixpoint_route_strategy @endinternal */
template <NodeType node>
result<fixpoint_verdict> fixpoint_route_strategy(tref fm,
	std::shared_ptr<data_game_strategy<node>>& strategy, bool needs_machine)
{
	result<fixpoint_verdict> r;
	LOG_TRACE << "fixpoint_route_strategy/fm: " << LOG_FM(fm);
	strategy = nullptr;
	TAU_TRY(const fixpoint_verdict v, fixpoint_route_detail::play<node>(fm,
		0, 0, &strategy, needs_machine));
	LOG_TRACE << "fixpoint_route_strategy/result: "
		<< fixpoint_route_detail::verdict_text(v);
	return r.with_value(v);
}

/** @internal @copydoc fixpoint_route_constants @endinternal */
template <NodeType node>
result<std::optional<tref>> fixpoint_route_constants(tref fm, bool exact) {
	using tau = tree<node>;
	result<std::optional<tref>> r;
	LOG_TRACE << "fixpoint_route_constants/fm: " << LOG_FM(fm);
	namespace fr = fixpoint_route_detail;
	const trefs games = fr::games_of<node>(fm);
	const ltl_part_scope parts(games.size() > 1);
	std::optional<tref> values;
	// a value wins the conjunction exactly when it wins every part
	if (games.size() == 1 || fr::every_game_made<node>(games)) {
		values = tau::_T();
		for (tref part : games) {
			TAU_TRY(const auto won, fr::won_for<node>(part, exact));
			if (!won) { values = std::nullopt; break; }
			values = tau::build_wff_and(*values, *won);
			if (tau::get(*values).equals_F()) break;
		}
	}
	LOG_TRACE << "fixpoint_route_constants/result: "
		<< LOG_FM(values.value_or(nullptr));
	return r.with_value(values);
}

} // namespace idni::tau_lang
