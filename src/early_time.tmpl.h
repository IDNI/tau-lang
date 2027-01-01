// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include <algorithm>
#include <map>
#include <set>
#include <unordered_map>
#include <utility>

#include "early_time.h"

namespace idni::tau_lang {

namespace early_time_detail {

// ── sets of steps ──────────────────────────────────────────────────────────

// A set of steps: sorted, disjoint, non-adjacent closed intervals [a, b];
// b == early_time_never stands for no upper end.
struct step_set {
	std::vector<std::pair<size_t, size_t>> iv;
	static step_set all() { return { { { 0, early_time_never } } }; }
	static step_set none() { return {}; }
	size_t min() const { return iv.empty() ? early_time_never : iv[0].first; }

	// All producers visit intervals in order. Only the last one can overlap.
	void add(size_t a, size_t b) {
		if (a > b) return;
		if (iv.empty() || (a && iv.back().second < a - 1)) iv.emplace_back(a, b);
		else iv.back().second = std::max(iv.back().second, b);
	}
};

inline bool has_step(const step_set& x, size_t j) {
	const auto it = std::ranges::lower_bound(x.iv, j, {}, &std::pair<size_t, size_t>::second);
	return it != x.iv.end() && it->first <= j;
}

inline step_set unite(const step_set& x, const step_set& y) {
	step_set r;
	auto a = x.iv.begin(), b = y.iv.begin();
	while (a != x.iv.end() || b != y.iv.end()) {
		auto& next = b == y.iv.end() || (a != x.iv.end() && *a < *b) ? a : b;
		r.add(next->first, next->second);
		++next;
	}
	return r;
}

inline step_set intersect(const step_set& x, const step_set& y) {
	step_set r;
	auto a = x.iv.begin(), b = y.iv.begin();
	while (a != x.iv.end() && b != y.iv.end()) {
		r.add(std::max(a->first, b->first), std::min(a->second, b->second));
		if (a->second < b->second) ++a;
		else ++b;
	}
	return r;
}

inline step_set complement(const step_set& x) {
	step_set r;
	size_t next = 0;
	for (const auto& [a, b] : x.iv) {
		if (a > next) r.iv.emplace_back(next, a - 1);
		if (b == early_time_never) return r;
		next = b + 1;
	}
	r.iv.emplace_back(next, early_time_never);
	return r;
}

// The steps that those of @p from lead to, step by step, up or down. Each step on the way is
// in @p on: with @p leaving all but the last one, else all but the first one.
inline step_set lead_to(const step_set& from, const step_set& on, bool up, bool leaving) {
	step_set all = from;
	for (auto [a, b] : on.iv) {
		if (up != leaving) { if (a) --a; }
		else if (b != early_time_never) ++b;
		const step_set met = intersect(from, { { { a, b } } });
		if (met.iv.empty()) continue;
		if (up) a = met.min();
		else b = met.iv.back().second;
		all = unite(all, { { { a, b } } });
	}
	return all;
}

// ── trees ──────────────────────────────────────────────────────────────────

using tau_lang::op_of;

// A zero sign means both polarities. Descending twice there would
// double the work at each equivalence.
template <NodeType node>
bool has_negated_sometimes(tref w, int sign) {
	using tau = tree<node>;
	const auto& t = tau::get(w);
	if (t.is(tau::wff_sometimes) && sign <= 0) return true;
	if (t.is(tau::io_var) || t.is(tau::bf) || t.is(tau::ba_constant)
		|| t.is(tau::constraint)) return false;
	for (size_t i = 0; i < t.children_size(); ++i)
		if (has_negated_sometimes<node>(t.child(i),
			sign * operand_way(t.value.nt, i))) return true;
	return false;
}

// The steps where a time constraint holds: its answer changes at its numeral and right
// after it, nowhere else.
template <NodeType node>
step_set constraint_steps(tref constraint) {
	const int_t n = constraint_numeral<node>(constraint);
	const size_t at = static_cast<size_t>(n);
	step_set steps;
	if (n > 0 && ctn_holds_at<node>(constraint, 0)) steps.add(0, at - 1);
	if (ctn_holds_at<node>(constraint, n)) steps.add(at, at);
	if (ctn_holds_at<node>(constraint, n + 1)) steps.add(at + 1, early_time_never);
	return steps;
}

template <NodeType node>
struct truth_step_sets {
	using value = std::pair<step_set, step_set>;
	static step_set all() { return step_set::all(); }
	static step_set none() { return step_set::none(); }
	static value clock(tref, tref o) {
		auto s = constraint_steps<node>(o);
		auto rest = complement(s);
		return { std::move(s), std::move(rest) };
	}
	static step_set both(const step_set& a, const step_set& b) { return intersect(a, b); }
	static step_set either(const step_set& a, const step_set& b) { return unite(a, b); }
	// With the condition open, either branch can make the conditional false.
	static value ite(const value& c, const value& x, const value& y) {
		return { unite(intersect(c.first, x.first),
				intersect(c.second, y.first)),
			unite(intersect(c.first, x.second),
				intersect(c.second, y.second)) };
	}
};

template <NodeType node>
std::pair<step_set, step_set> truth_steps(tref w) {
	return asked_of_the_step<node, truth_step_sets<node>>(w);
}

// The same with the clocks below temporal operators. With @p played, a past operator can
// have been settled before step 0.
template <NodeType node, bool played>
struct temporal_truth_step_sets : truth_step_sets<node> {
	using typename truth_step_sets<node>::value;
	static constexpr bool enters_temporal = true;

	// The steps of @p x from which it holds as far as the operator looks.
	static step_set throughout(const step_set& x, bool past) {
		if (x.iv.empty() || (!past && ltl_finite_semantics())) return x;
		const auto& end = past ? x.iv.front() : x.iv.back();
		return (past ? end.first == 0 : end.second == early_time_never)
			? step_set{ { end } } : step_set::none();
	}
	// `a U b` and `a S b` are true where a step of b is come to through steps of a, and
	// false where one without both is come to through steps without b, or none of b is come
	// to. `a R b` is `!(!a U !b)`, `G b` is `!(T U !b)`.
	static value temporal(size_t nt, size_t operands, const auto& of) {
		const bool past = is_past_op(nt), negated = keeps_going(nt, operands - 1);
		const bool weak = nt == tau_parser::wff_weak_until;
		value a{ step_set::all(), step_set::none() }, b = of(operands - 1);
		if (operands > 1) {
			a = of(0);
			if (negated) std::swap(a.first, a.second);
		}
		if (negated) std::swap(b.first, b.second);
		value is{ lead_to(b.first, a.first, past, false),
			lead_to(intersect(a.second, b.second), b.second, past, false) };
		if (weak || (past && played)) is.first = unite(is.first, throughout(a.first, past));
		if (!weak) is.second = unite(is.second, throughout(b.second, past));
		if (negated) std::swap(is.first, is.second);
		return is;
	}
};

// The steps of @p C at which the truth of operand @p i of @p op matters. An operand of
// `a && b` counts where the other one can be true, one of `a || b` where it can be false;
// `a -> b` is `!a || b`. A branch of a conditional counts where the condition can choose it.
// @p truth gives the steps at which a part can be true and those at which it can be false.
template <NodeType node>
step_set matters_at(const tree<node>& op, size_t i, const step_set& C, const auto& truth) {
	using tau = tree<node>;
	const auto nt = op.value.nt;
	if (op.is(tau::wff_conditional)) {
		if (i == 0) return C;
		const auto [yes, no] = truth(op.first());
		return intersect(C, i == 1 ? yes : no);
	}
	if (!is_connective(nt) || op.children_size() != 2 || operand_way(nt, 0) == 0) return C;
	const auto [yes, no] = truth(op.child(1 - i));
	return intersect(C, op.is(tau::wff_and) == (operand_way(nt, 1 - i) > 0) ? yes : no);
}
template <NodeType node>
step_set matters_at(const tree<node>& op, size_t i, const step_set& C) {
	return matters_at<node>(op, i, C, truth_steps<node>);
}

// Return k for `x[t-k]`, zero for other offsets and hidden program-set
// streams (w_ps...). A starred read needs no added start guard. The
// comparison already specifies its missing-step value.
template <NodeType node>
size_t lookback_of(tref io_var) {
	return is_weak_read<node>(io_var)
			|| is_program_set_stream(get_var_name<node>(io_var))
		? 0 : static_cast<size_t>(get_io_var_shift<node>(io_var));
}

// Only the right operand of S or T matters at step 0 unless a run
// already supplied the state of the preceding step.
inline size_t past_start(size_t operand, bool played = false) {
	return operand == 0 && !played ? 1 : 0;
}

// The steps at which operand @p i of the temporal operator @p op leaves it unsettled.
template <NodeType node>
step_set goes_on(const tree<node>& op, size_t i, const auto& truth) {
	const auto [yes, no] = truth(op.child(i));
	return keeps_going(op.value.nt, i) ? yes : no;
}

// Calls f(io_var, first step) on each read under n, n asked at the steps C.
// With stop_at_past, the operands of past operators are not entered. enter(w,
// C) says for each wff w, asked at the steps C, whether to go on below it. With
// @p played, steps before step 0 were played, and the left operand of a since
// or a trigger is asked at step 0 too.
template <NodeType node, typename F, typename E>
void walk(tref n, const step_set& C, bool stop_at_past, F& f, E& enter,
	bool played, const auto& truth)
{
	using tau = tree<node>;
	const auto& t = tau::get(n);
	if (t.is(tau::io_var)) { f(n, C.min()); return; }
	if (t.is(tau::ba_constant) || t.is(tau::history)
		|| t.is(tau::constraint)) return;
	auto go = [&](tref c, const step_set& steps) {
		walk<node>(c, steps, stop_at_past, f, enter, played, truth); };
	if (!t.is(tau::wff)) {
		for (tref c : t.children()) go(c, C);
		return;
	}
	if (!enter(n, C)) return;
	// A semantic operand is a specification with its own start.
	tref o = op_of<node>(n);
	if (!o || is_semantic_operator<node>(o)) return;
	const auto& op = tau::get(o);
	if (is_temporal_op(op.value.nt)) {
		const bool past = is_past_op(op.value.nt);
		if (stop_at_past && past) return;
		// From each step at which it is asked it goes on, or back, until an operand
		// settles it. The last operand is asked at all these steps, the other one where
		// the last leaves the operator open.
		const size_t last = op.children_size() - 1;
		const step_set open = goes_on<node>(op, last, truth);
		const step_set asked = lead_to(C, last
			? intersect(open, goes_on<node>(op, 0, truth)) : open, !past, true);
		const size_t from = past ? past_start(0, played) : 0;
		if (last) go(op.child(0),
			intersect(intersect(asked, open), { { { from, early_time_never } } }));
		go(op.child(last), asked);
		return;
	}
	for (size_t i = 0; i < op.children_size(); ++i)
		go(op.child(i), matters_at<node>(op, i, C, truth));
}
template <NodeType node, typename F, typename E>
void walk(tref n, const step_set& C, bool stop_at_past, F& f, E& enter,
	bool played)
{
	// A part has the same two sets wherever the walk meets it.
	std::unordered_map<tref, std::pair<step_set, step_set>> done;
	using since_played = temporal_truth_step_sets<node, true>;
	using from_the_start = temporal_truth_step_sets<node, false>;
	auto truth = [&](tref w) {
		return played ? asked_of_the_step<node, since_played>(w, done)
			: asked_of_the_step<node, from_the_start>(w, done); };
	walk<node>(n, C, stop_at_past, f, enter, played, truth);
}

// Of every read, even a covered one. No sets of steps are needed to find it.
template <NodeType node>
size_t deepest_lookback(tref n) {
	using tau = tree<node>;
	size_t k = 0;
	for (tref v : tau::get(n).select_all_until(is<node, tau::io_var>, [](tref x) {
		const auto& t = tau::get(x);
		return t.is(tau::ba_constant) || t.is(tau::history) || t.is(tau::constraint)
			|| is_semantic_operator<node>(x); }))
		k = std::max(k, lookback_of<node>(v));
	return k;
}

// The printed guard uses the first shift's clock, or t without a shift.
template <NodeType node>
std::string time_var(tref n) {
	using tau = tree<node>;
	tref sh = tau::get(n).find_top([](tref x) {
		return is<node>(x, { tau::shift, tau::fwd_shift }); });
	if (sh) {
		tref vn = tau::get(sh).find_top(is<node, tau::var_name>);
		if (vn) return tau::get(vn).get_string();
	}
	return "t";
}

template <NodeType node>
tref wff_of(typename node::type nt, const trefs& ch) {
	using tau = tree<node>;
	return tau::get(tau::wff, tau::get(nt, ch));
}

// Only write a guard where it changes what the operand can say before k.
template <NodeType node>
tref guard_for(tref body, tref statement, size_t k, bool universal) {
	const auto [yes, no] = truth_steps<node>(body);
	return (universal ? no : yes).min() >= k ? nullptr
		: step_clock<node>(tree<node>::ctn_gt, time_var<node>(statement), k - 1);
}

// Keep the written connectives, even beside T or F. An operand needed
// throughout the stretch holds before its start, a witness must wait.
// Combine premises so the printed implication parses back the same way.
template <NodeType node>
tref under_guard(tref g, tref b, bool universal) {
	using tau = tree<node>;
	if (!universal) return wff_of<node>(tau::wff_and, { g, b });
	if (tref o = op_of<node>(b); o && tau::get(o).is(tau::wff_imply)) {
		g = wff_of<node>(tau::wff_and, { g, tau::get(o).first() });
		b = tau::get(o).second();
	}
	return wff_of<node>(tau::wff_imply, { g, b });
}

// A shift moves relative reads together, including those under future
// operators. A fixed initializer must say the same at every step.
// Neither can depend on a clock, a hidden body or a past operator
// (a forward read beside S or T is refused).
enum class offsets { relative, fixed };

template <NodeType node>
bool reads_only(tref s, offsets kind) {
	using tau = tree<node>;
	return !tau::get(s).find_top([fixed = kind == offsets::fixed](tref x) {
		const auto& t = tau::get(x);
		if (t.is(tau::constraint) || t.is(tau::ref) || t.is(tau::capture)
			|| is_past_op(t.value.nt) || (fixed && is_future_op(t.value.nt))) return true;
		return t.is(tau::io_var) && t.children_size() > 1 && t[1].has_child()
			&& (t[1][0].is_integer() != fixed || t[1][0].is(tau::capture));
	});
}

// A clock in an alternative needs a relative read to carry its start
// when delayed. A fixed step or capture supplies none.
template <NodeType node>
bool unanchored_clock(tref s) {
	using tau = tree<node>;
	bool clock = false;
	auto relative = [&clock](tref x) {
		const auto& t = tau::get(x);
		if (t.is(tau::constraint)) clock = true;
		return t.is(tau::io_var) && t.children_size() > 1
			&& t[1].has_child() && !t[1][0].is_integer() && !t[1][0].is(tau::capture);
	};
	return !tau::get(s).find_top(relative) && clock;
}

// s with every read moved d steps forward. It has relative reads only (reads_only).
template <NodeType node>
tref shift_forward(tref s, size_t d) {
	return d == 0 ? s : with_reads<node>(s, [d](tref v) {
		return io_var_read_at<node>(v, step_after<node>(
			time_of_read<node>(v),
			steps_ahead<node>(v) + static_cast<int_t>(d))); });
}

// Rebuild by position. Equal operands can have different starts, and a
// formula whose operands stay put keeps its parentheses.
template <NodeType node>
tref with_operands(tref w, const tree<node>& op, const auto& rewrite) {
	using tau = tree<node>;
	trefs ch = op.get_children();
	const bool changed = rewrite_positions(ch, [&](tref c, size_t i) {
		return tau::get(c).is(tau::wff) ? rewrite(c, i) : c; });
	return changed ? wff_of<node>(op.get_type(), ch) : w;
}

// Each past operand starts at its own lookback. Inner guards must
// survive the outer rewrite.
template <NodeType node>
tref guard_past(tref w) {
	tref o = op_of<node>(w);
	if (!o || !has_past_op<node>(w)) return w;
	const auto& op = tree<node>::get(o);
	return with_operands<node>(w, op, [&](tref c, size_t i) {
		tref n = guard_past<node>(c);
		if (!is_past_op(op.value.nt)) return n;
		const size_t k = deepest_lookback<node>(n);
		if (k <= past_start(i)) return n;
		const bool every = keeps_going(op.value.nt, i);
		tref g = guard_for<node>(n, n, k, every);
		return g ? under_guard<node>(g, n, every) : n;
	});
}

// Fixed initializers in a top-level G still apply at step 0. The step
// counter of the data game cannot encode them under the guard. A constant
// that reads back was refused earlier, so `o2[0] = { 1 }:sbf` is as fixed
// as `o2[0] = 1`.
template <NodeType node>
tref always_from(tref s, size_t k, bool split = false) {
	using tau = tree<node>;
	tref b = tau::get(op_of<node>(s)).first();
	tref g = guard_for<node>(b, s, k, true);
	if (!g) return s;
	auto guarded = [g](tref x) {
		return tau::build_wff_always(under_guard<node>(g, x, true)); };
	if (!split) return guarded(b);
	trefs fixed, rest;
	for (tref c : written_conjuncts<node>(b))
		(reads_only<node>(c, offsets::fixed) ? fixed : rest).push_back(c);
	if (rest.empty()) return s;
	if (fixed.empty()) return guarded(b);
	auto all = [](const trefs& xs) {
		tref r = xs[0];
		for (size_t i = 1; i < xs.size(); ++i)
			r = wff_of<node>(tau::wff_and, { r, xs[i] });
		return r;
	};
	return wff_of<node>(tau::wff_and, {
		tau::build_wff_always(all(fixed)), guarded(all(rest)) });
}

// ── the plan of a main formula ────────────────────────────────────────────

// Across a conjunction, any alternative on one side can share a clause
// with any on the other. Across a disjunction none can. Only the extreme
// starts are needed to tell whether all the shared starts agree.
struct alternative_starts {
	size_t first = early_time_never, last = 0;
	bool empty() const { return first == early_time_never; }
};

struct plan {
	bool rebuild = false;
	size_t K = 0; // the common start of the always part
	bool has_always = false, all_shift = true, no_shift = false;
	bool shared = false, differs = false;
	void combine(alternative_starts& a, alternative_starts b, bool together) {
		if (b.empty()) return;
		const bool meet = together && !a.empty();
		a.first = std::min(a.first, b.first);
		a.last = std::max(a.last, b.last);
		if (meet) {
			shared = true;
			if (a.first != a.last) differs = true;
		}
	}
	// the statements in an alternative of a disjunction that hold a time
	// constraint and read no relative stream: the forward lowering delays
	// the constraint and has no read to delay the statement's start with
	trefs unanchored;
	std::string refused;    // why the formula is not rewritten
	void refuse(const std::string& why) { if (refused.empty()) refused = why; }
};

// A top-level conjunct can shift alone. Inside a disjunction a shift
// would delay the alternatives together.
template <NodeType node>
tref start(tref s, bool together, bool top, bool pos, const plan& p) {
	using tau = tree<node>;
	const size_t k = together ? p.K : deepest_lookback<node>(s);
	if (!k) return s;
	if (together ? p.all_shift
		: top && !p.no_shift && reads_only<node>(s, offsets::relative))
		return shift_forward<node>(s, k);
	const auto& op = tau::get(op_of<node>(s));
	if (op.is(tau::wff_always)) return always_from<node>(s, k, together && top);
	if (op.is(tau::wff_sometimes)) {
		tref b = op.first();
		tref g = guard_for<node>(b, s, k, false);
		return g ? tau::build_wff_sometimes(under_guard<node>(g, b, false)) : s;
	}
	// Under negation use G so a second rewrite still sees a goal.
	tref at_k = step_clock<node>(tau::ctn_eq, time_var<node>(s), k);
	if (!pos) return wff_of<node>(tau::wff_always, {
		wff_of<node>(tau::wff_imply, { at_k, s }) });
	return wff_of<node>(tau::wff_sometimes, { wff_of<node>(tau::wff_and,
		{ at_k, s }) });
}

// A bare conjunct can start on its own at the top or in the negation
// read by valid. Only a written top-level conjunct can shift alone.
enum class position { top, validity, joined, alternative };

// First find the common start, then write it at each occurrence.
template <NodeType node>
tref visit(tref w, bool pos, position where, plan& p,
	alternative_starts& starts)
{
	using tau = tree<node>;
	tref o = op_of<node>(w);
	if (!o) return w;
	const auto& ot = tau::get(o);
	const bool top = where == position::top, disj = where == position::alternative;
	if (!has_future_op<node>(w)) {
		if (top || where == position::validity)
			return p.rebuild ? start<node>(w, false, top, pos, p) : w;
		if (p.rebuild) return w;
		if (deepest_lookback<node>(w) > 0)
			p.refuse("a read back beside a statement, outside it");
		else if (disj) starts = { 0, 0 };
		return w;
	}
	if (is_future_op(ot.value.nt)) {
		const bool always = ot.is(pos ? tau::wff_always : tau::wff_sometimes);
		if (p.rebuild) return start<node>(w, always && !disj, top, pos, p);
		if (disj && unanchored_clock<node>(w)) p.unanchored.push_back(w);
		if (always) {
			const size_t k = deepest_lookback<node>(w);
			if (disj) starts = { k, k };
			else {
				p.has_always = true;
				p.K = std::max(p.K, k);
				p.all_shift = p.all_shift && top && ot.is(tau::wff_always)
					&& !has_future_op<node>(ot.first())
					&& reads_only<node>(w, offsets::relative);
			}
		}
		return w;
	}
	if (is_past_op(ot.value.nt)) {
		p.refuse("a statement under a past operator");
		return w;
	}
	if (operand_way(ot.value.nt, 0) == 0) {
		p.refuse("a statement under <->, ^^ or ?:");
		return w;
	}
	if (!is_connective(ot.value.nt)) {
		p.refuse("a statement under a quantifier");
		return w;
	}
	const bool conjunctive = ot.is(tau::wff_neg) || ot.is(tau::wff_and) == pos;
	if (!conjunctive) where = position::alternative;
	else if (top && !ot.is(tau::wff_and)) where = position::joined;
	if (!p.rebuild && conjunctive && disj && !ot.is(tau::wff_neg)) {
		size_t with = 0;
		for (tref c : ot.children())
			if (tau::get(c).is(tau::wff) && has_future_op<node>(c)) ++with;
		if (with > 1) p.refuse("two statements in one alternative of a "
			"disjunction");
	}
	return with_operands<node>(w, ot, [&](tref c, size_t i) {
		alternative_starts child;
		tref n = visit<node>(c, pos != (operand_way(ot.value.nt, i) < 0),
			where, p, child);
		if (!p.rebuild) p.combine(starts, child, conjunctive);
		return n;
	});
}

// fm with the start of each statement written in, or the reason it is not
// rewritten.
// guard_only: no statement is shifted, every start is written as a guard.
// types: the types of the streams by name, for a formula as written.
template <NodeType node>
std::pair<tref, std::string> rewrite_main(tref fm, bool as_valid,
	bool guard_only, const std::map<std::string, size_t>* types)
{
	using tau = tree<node>;
	// over finite traces every statement is asked from step 0 on, and each
	// comparison says itself whether the steps it reads back exist
	if (ltl_finite_semantics()) {
		trace_guards<node> guards;
		guards.past_end = false;
		guards.types = types;
		auto guarded = guard_reads_outside_trace<node>(fm, guards);
		if (guarded.has_value()) return { guarded.value(), {} };
		return { fm, "a comparison can not be read over finite traces" };
	}
	plan p;
	alternative_starts starts;
	const bool pos = !as_valid;
	const auto root = pos ? position::top : position::validity;
	visit<node>(fm, pos, root, p, starts);
	if (!p.refused.empty()) return { fm, p.refused };
	// With a binary temporal operator even a nested negated F can
	// start separately from the invariants.
	if (has_binary_temporal<node>(fm) && has_negated_sometimes<node>(fm, pos ? 1 : -1)
		&& deepest_lookback<node>(fm) > 0)
		return { fm, "a negated sometimes beside an until, release, "
			"weak_until or past operator, in a formula that reads back: "
			"today's engine does not start it with the always part" };
	if (p.has_always && !starts.empty()) p.combine(starts, { p.K, p.K }, true);
	if (p.differs) return { fm, "always statements that share a clause "
		"across a disjunction and read back to different steps: today "
		"they start together" };
	// Delaying a shared alternative can move another statement's
	// start or separate its reads from a fixed step.
	if (!starts.empty() && (p.shared || !reads_only<node>(fm, offsets::relative))
		&& tau::get(fm).find_top(is<node, tau::fwd_shift>))
		return { fm, "a forward read beside an always statement in an "
			"alternative of a disjunction: today's engine moves the start "
			"of the clause" };
	// A clock without a relative read can move without its start,
	// as in (F [t < 0]) || (F ([t < 0] && o1[t+1] = 0)). Only
	// alternatives in the same top-level conjunct move together.
	if (!p.unanchored.empty()) {
		const trefs cs = pos ? written_conjuncts<node>(fm) : trefs{ fm };
		for (tref c : cs) {
			if (!tau::get(c).find_top(is<node, tau::fwd_shift>)) continue;
			for (tref u : p.unanchored)
				if (tau::get(c).find_top([u](tref x) { return x == u; }))
					return { fm, "a forward read beside an alternative "
						"of a disjunction that holds a time constraint "
						"and reads no stream: today's engine delays the "
						"constraint and not the alternative" };
		}
	}
	// A new forward read here could make a second rewrite refuse.
	if (!starts.empty() || guard_only)
		p.all_shift = false, p.no_shift = true;
	p.rebuild = true;
	tref r = visit<node>(fm, pos, root, p, starts);
	return { guard_past<node>(r), {} };
}

// The rewrite takes only main formulas. The coverage check also takes
// definition bodies, except the ones in @p skip.
template <NodeType node>
void formulas_of(tref n, trefs& out, const std::set<tref>* skip = nullptr) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	if (t.is(tau::rec_relation)) {
		if (skip && !skip->contains(n) && t.children_size() >= 2 && t[1].is(tau::wff))
			out.push_back(t.child(1));
		return;
	}
	if (t.is(tau::wff)) { out.push_back(n); return; }
	if (t.is(tau::ba_constant) || t.is(tau::history)
		|| t.is(tau::input_def) || t.is(tau::output_def)
		|| t.is(tau::type_def)) return;
	for (tref c : t.children()) formulas_of<node>(c, out, skip);
}

// Pairs the constants of the tree as written w with those of the tree the
// type inference made of it, ty, walking both together: the inference
// types the leaves where they stand. A constant written without a type
// goes to `other` when ty types it with the type of another algebra and
// to `tau_read` otherwise; where the two trees differ in shape, the
// constants below w go to `tau_read`, so that they are read as written, as
// before. A written constant that stands in several places (equal trees
// are one node) is left to the places that read it as tau.
template <NodeType node>
void pair_inferred_constants(tref w, tref ty, std::set<tref>& other,
	std::set<tref>& tau_read, std::set<std::pair<tref, tref>>& seen)
{
	using tau = tree<node>;
	if (!seen.insert({ w, ty }).second) return;
	const auto& a = tau::get(w);
	const auto& b = tau::get(ty);
	if (a.is(tau::ba_constant) && b.is(tau::ba_constant)) {
		const size_t t = b.get_ba_type();
		if (t != 0 && t != tau_type_id<node>()
			&& t != untyped_type_id<node>()) other.insert(w);
		else tau_read.insert(w);
		return;
	}
	if (a.value.nt != b.value.nt
		|| a.children_size() != b.children_size())
	{
		for (tref c : a.select_all(is<node, tau::ba_constant>))
			tau_read.insert(c);
		return;
	}
	const trefs wc = a.get_children(), tc = b.get_children();
	for (size_t i = 0; i < wc.size(); ++i)
		pair_inferred_constants<node>(wc[i], tc[i], other, tau_read, seen);
}

// Text of another algebra, even `{ h(0) }`, holds no calls or reads.
template <NodeType node>
bool written_in_other_algebra(const tree<node>& t) {
	using tau = tree<node>;
	tref w = t.find_top(is<node, tau::typed>);
	if (!w || !tau::get(w).has_child()) return false;
	const std::string name = tau::get(w)[0].get_string();
	return name != tau::get(tau_type<node>())[0].get_string()
		&& pack_owns_ba_type_name<node>(name);
}

// A call anywhere outside a definition rules out a rewrite. Thus no
// definition body can contribute a read, even inside a constant. Keep
// looking for the first call after finding another reason to refuse.
template <NodeType node>
struct explicit_input {
	using tau = tree<node>;
	std::set<tref> other;
	bool future_in_past = false, constant_reads_back = false;

	enum class place { outer, past, constant };

	tref first_call(tref n, place where = place::outer) {
		const auto& t = tau::get(n);
		if (t.is(tau::rec_relation)) return nullptr;
		if (t.is(tau::ref)) return n;
		if (t.is(tau::ba_constant))
			return where != place::constant && other.contains(t.get())
				? nullptr : call_in_constant(t);
		if (where == place::constant) {
			if (t.is(tau::io_var) && lookback_of<node>(n)) constant_reads_back = true;
		} else if (is_past_op(t.value.nt)) where = place::past;
		else if (where == place::past && is_future_op(t.value.nt)) future_in_past = true;
		for (tref c : t.children())
			if (tref r = first_call(c, where)) return r;
		return nullptr;
	}

	// Only the outer text was paired with its inferred types. A stored
	// constant can have both a main formula and the term it came from.
	tref call_in_constant(const tau& t) {
		const size_t ty = t.get_ba_type();
		if (ty && ty != tau_type_id<node>() && ty != untyped_type_id<node>())
			return nullptr;
		if (written_in_other_algebra<node>(t)) return nullptr;
		if (tref src = t.find_top(is<node, tau::source>)) {
			tref text = nullptr;
			typename tau::get_options opts{ .infer_ba_types = false,
				.reget_with_hooks = false, .as_written = &text };
			auto parsed = tau::get(tau::get(src).get_string(), opts);
			return parsed.has_value() && text ? first_call(text, place::constant) : nullptr;
		}
		if (!t.get_ba_constant_id()) return nullptr;
		return with_spec<tref>(t, [&](const auto& v) {
			if (v.nso_rr.main)
				if (tref c = first_call(v.nso_rr.main->get(), place::constant)) return c;
			return v.term ? first_call(v.term->get(), place::constant) : nullptr;
		});
	}
};

} // namespace early_time_detail

template <NodeType node>
std::string early_time_str(tref n) {
	// a tree as written carries no inferred type: its constants print
	// as `{ c }:untyped:T`
	std::string s = tree<node>::get(n).to_str();
	static const std::string u = "}:untyped";
	for (size_t at; (at = s.find(u)) != std::string::npos; )
		s.erase(at + 1, u.size() - 1);
	return s;
}

template <NodeType node>
std::string early_time_read_str(tref io_var) {
	return tree<node>::get(io_var).to_str();
}

namespace early_time_detail {

// The reads of spec that stay uncovered (early_time_uncovered_reads), but
// for those in the definitions in skip.
template <NodeType node>
std::vector<early_time_read> uncovered_reads(tref spec,
	const std::set<tref>& skip)
{
	std::vector<early_time_read> out;
	if (!spec) return out;
	trefs fms;
	formulas_of<node>(spec, fms, &skip);
	for (tref fm : fms) {
		const trefs cs = written_conjuncts<node>(fm);
		// Each conjunct assumes all the others. Keep the suffixes and
		// accumulate the prefix as we report reads in written order.
		const size_t m = cs.size();
		std::vector<step_set> own, suffix(m + 1);
		own.reserve(m);
		for (tref c : cs) {
			poll_limits();
			own.push_back(truth_steps<node>(c).first);
		}
		suffix[m] = step_set::all();
		for (size_t j = m; j-- > 0; ) {
			poll_limits();
			suffix[j] = intersect(suffix[j + 1], own[j]);
		}
		step_set prefix = step_set::all();
		for (size_t i = 0; i < m; ++i) {
			poll_limits();
			tref st = cs[i];
			auto f = [&](tref v, size_t first) {
				const size_t k = lookback_of<node>(v);
				if (k > 0 && first < k)
					out.push_back({ v, st, k, first });
			};
			auto enter = [](tref, const step_set&) { return true; };
			walk<node>(st, intersect(prefix, suffix[i + 1]), false, f, enter, false);
			poll_limits();
			prefix = intersect(prefix, own[i]);
		}
	}
	return out;
}

} // namespace early_time_detail

template <NodeType node>
std::vector<early_time_read> early_time_uncovered_reads(tref spec) {
	return early_time_detail::uncovered_reads<node>(spec, {});
}

template <NodeType node>
result<tref> rewrite_explicit_time(tref spec, bool as_valid, tref inferred) {
	using namespace early_time_detail;
	result<tref> r;
	if (!spec) return r.with_value(spec);
	// Inference can make an untyped `{ h(0) }` an nlang value,
	// which holds no specification.
	explicit_input<node> input;
	std::set<tref> tau_read;
	std::map<std::string, size_t> types;
	if (inferred) {
		for (tref v : tree<node>::get(inferred).select_all(
			is_child<node, tree<node>::io_var>))
				types.emplace(get_var_name<node>(v),
					tree<node>::get(v).get_ba_type());
		std::set<std::pair<tref, tref>> seen;
		pair_inferred_constants<node>(spec, inferred, input.other, tau_read, seen);
		for (tref c : tau_read) input.other.erase(c);
	}
	auto refused = [&r](const std::string& why) {
		return r.with_error(code::unsupported_operation,
			"not rewritten: " + why);
	};
	use_hooks_guard<node> hooks_off(false);
	if (tref c = input.first_call(spec))
		return refused("explicit does not rewrite a formula with "
			"definition calls (" + early_time_str<node>(c) + "): expand "
			"them by hand, or write the formula without them");
	if (input.future_in_past) return refused("a statement under a past operator");
	if (input.constant_reads_back) return refused("a { } constant that reads back");
	auto uncovered = [&](tref w, tref read) {
		return r.with_error(code::unsupported_operation,
			"not rewritten: a read stays uncovered",
			{{ label::value, early_time_read_str<node>(read)
				+ " in " + early_time_str<node>(w) }});
	};
	trefs fms;
	subtree_map<node, tref> m;
	// The operands of a semantic operator are specifications of their
	// own, each started on its own (walk): the rewrite of the formula
	// around them would read them as one formula. The operand of `-` is
	// the only one there, and gets its starts as guards.
	tref op = tree<node>::get(spec).find_top(is_semantic_operator<node>);
	if (op) {
		tref operand = tree<node>::get(op).first();
		if (!tree<node>::get(op).is(tree<node>::wff_semantic_neg)
			|| tree<node>::get(operand).find_top(is_semantic_operator<node>)
			|| ltl_finite_semantics())
			return refused("explicit does not rewrite a specification "
				"written with &&& or |||, or under another -, or with "
				"- over finite traces: rewrite each operand on its own");
		fms.push_back(operand);
	} else formulas_of<node>(spec, fms);
	for (tref fm : fms) {
		auto [n, why] = rewrite_main<node>(fm, !op && as_valid, op != nullptr, &types);
		if (!why.empty()) return refused(why);
		if (op) {
			auto left = uncovered_reads<node>(n, {});
			if (!left.empty()) return uncovered(n, left.front().read);
		}
		if (n != fm) m[fm] = n;
	}
	// a definition is not rewritten: a formula equal to a main formula in
	// its body stays as written
	const auto is_def = [](tref n) {
		return tree<node>::get(n).is(tree<node>::rec_relation); };
	tref out = m.empty() ? spec
		: tree<node>::get(spec).replace_until(m, is_def);
	// With no calls, every definition stays as written, including its reads.
	const trefs defs = tree<node>::get(out).select_all(is_def);
	auto left = uncovered_reads<node>(out, std::set<tref>(defs.begin(), defs.end()));
	if (!left.empty()) return uncovered(out, left.front().read);
	return r.with_value(out);
}

} // namespace idni::tau_lang
