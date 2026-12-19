// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include <algorithm>
#include <set>
#include <sstream>
#include <variant>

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
};

inline step_set normalized(std::vector<std::pair<size_t, size_t>> v) {
	std::sort(v.begin(), v.end());
	step_set r;
	for (const auto& [a, b] : v) {
		if (a > b) continue;
		if (!r.iv.empty() && (r.iv.back().second == early_time_never
			|| a <= r.iv.back().second + 1))
		{
			r.iv.back().second = std::max(r.iv.back().second, b);
		} else r.iv.push_back({ a, b });
	}
	return r;
}

inline step_set unite(const step_set& x, const step_set& y) {
	auto v = x.iv;
	v.insert(v.end(), y.iv.begin(), y.iv.end());
	return normalized(std::move(v));
}

inline step_set intersect(const step_set& x, const step_set& y) {
	std::vector<std::pair<size_t, size_t>> v;
	for (const auto& [a, b] : x.iv) for (const auto& [c, d] : y.iv) {
		const size_t lo = std::max(a, c), hi = std::min(b, d);
		if (lo <= hi) v.push_back({ lo, hi });
	}
	return normalized(std::move(v));
}

inline step_set complement(const step_set& x) {
	std::vector<std::pair<size_t, size_t>> v;
	size_t next = 0;
	bool open = true;
	for (const auto& [a, b] : x.iv) {
		if (a > next) v.push_back({ next, a - 1 });
		if (b == early_time_never) { open = false; break; }
		next = b + 1;
	}
	if (open) v.push_back({ next, early_time_never });
	return normalized(std::move(v));
}

// The steps from the first step of x on: an operator asked at a step of x
// asks its operand there and later.
inline step_set upward(const step_set& x) {
	return x.iv.empty() ? x : step_set{ { { x.min(), early_time_never } } };
}

// ── trees ──────────────────────────────────────────────────────────────────

// The operator node of the `wff` node w, through parentheses; null when w
// is no wff.
template <NodeType node>
tref op_of(tref w) {
	using tau = tree<node>;
	if (!w || !tau::get(w).is(tau::wff) || !tau::get(w).has_child())
		return nullptr;
	tref o = tau::get(w).first();
	while (tau::get(o).is(tau::wff_parenthesis)) {
		tref inner = tau::get(o).first();
		if (!tau::get(inner).has_child()) break;
		o = tau::get(inner).first();
	}
	return o;
}

template <NodeType node>
bool op_is(tref w, size_t nt) {
	tref o = op_of<node>(w);
	return o && tree<node>::get(o).is(nt);
}

template <NodeType node>
bool is_past_op(const tree<node>& t) {
	using tau = tree<node>;
	return t.is(tau::wff_since) || t.is(tau::wff_trigger)
		|| t.is(tau::wff_once) || t.is(tau::wff_historically);
}

// The operators whose presence makes a top-level conjunct a statement of
// its own (README "Lookback initialization", rule 1).
template <NodeType node>
bool is_future_op(const tree<node>& t) {
	using tau = tree<node>;
	return t.is(tau::wff_always) || t.is(tau::wff_sometimes)
		|| t.is(tau::wff_until) || t.is(tau::wff_release)
		|| t.is(tau::wff_weak_until);
}

// Whether a sometimes is read with negative polarity anywhere in w,
// inside temporal operators and quantifiers too, w read with polarity pos
// (the formula of a semantic negation `-φ` is not entered: it is a
// specification of its own):
// `G !F B` holds one. Under `<->`, `^^` and the condition of `?:` both
// polarities are read.
template <NodeType node>
bool has_negated_sometimes(tref w, bool pos) {
	using tau = tree<node>;
	const auto& t = tau::get(w);
	if (t.is(tau::wff_sometimes) && !pos) return true;
	if (t.is(tau::wff_semantic_neg)) return false;
	if (t.is(tau::io_var) || t.is(tau::bf) || t.is(tau::ba_constant)
		|| t.is(tau::constraint)) return false;
	for (size_t i = 0; i < t.children_size(); ++i) {
		tref c = t.child(i);
		const bool both = t.is(tau::wff_equiv) || t.is(tau::wff_xor)
			|| (t.is(tau::wff_conditional) && i == 0);
		const bool flip = t.is(tau::wff_neg)
			|| (t.is(tau::wff_imply) && i == 0)
			|| (t.is(tau::wff_rimply) && i == 1);
		if (has_negated_sometimes<node>(c, flip ? !pos : pos)) return true;
		if (both && has_negated_sometimes<node>(c, !pos)) return true;
	}
	return false;
}

// Whether n holds a future operator. The formula φ of a semantic negation
// `-φ` is not entered: the engine decides it on its own, so a future
// operator in it is not a statement of the formula around it.
template <NodeType node>
bool has_future_op(tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	if (is_future_op<node>(t)) return true;
	if (t.is(tau::wff_semantic_neg)) return false;
	for (tref c : t.get_children())
		if (has_future_op<node>(c)) return true;
	return false;
}

template <NodeType node>
bool has_past_op(tref n) {
	return tree<node>::get(n).find_top([](tref x) {
		return is_past_op<node>(tree<node>::get(x)); }) != nullptr;
}

// Whether n holds an until, release, weak_until or a past operator. With
// one anywhere in the specification, the engine does not start a negated
// sometimes with the always part: `!(F (o1[t-2] = 0 U o2[t] = 1)) &&
// G o3[t] = 0` starts `G o3` at step 0, `!(F o1[t-2] = 0) && G o3[t] = 0`
// at step 2, and so does `!(F o1[t-2] = 0) && G o3[t] = 0` beside any
// `U`, `R`, `W`, `S`, `T`, `H` or `O`.
template <NodeType node>
bool has_game_route_op(tref n) {
	using tau = tree<node>;
	return tau::get(n).find_top([](tref x) {
		const auto& t = tau::get(x);
		return t.is(tau::wff_until) || t.is(tau::wff_release)
			|| t.is(tau::wff_weak_until) || is_past_op<node>(t);
	}) != nullptr;
}

// The steps where the constraint `[a rel b]` holds.
template <NodeType node>
step_set constraint_steps(tref constraint) {
	using tau = tree<node>;
	const auto& c = tau::get(tau::get(constraint).first());
	if (c.children_size() != 2) return step_set::all();
	const bool num_first = c[0].is(tau::num);
	const auto& numt = num_first ? c[0] : c[1];
	if (!numt.is(tau::num)) return step_set::all();
	const size_t n = static_cast<size_t>(numt.get_num());
	enum rel { ge, gt, eq, ne, lt, le } r;
	if (c.is(tau::ctn_gteq)) r = ge;
	else if (c.is(tau::ctn_gt)) r = gt;
	else if (c.is(tau::ctn_eq)) r = eq;
	else if (c.is(tau::ctn_neq)) r = ne;
	else if (c.is(tau::ctn_lt)) r = lt;
	else if (c.is(tau::ctn_lteq)) r = le;
	else return step_set::all();
	// `[n >= t]` is `[t <= n]`
	if (num_first) r = r == ge ? le : r == le ? ge : r == gt ? lt
		: r == lt ? gt : r;
	const size_t inf = early_time_never;
	switch (r) {
	case ge: return normalized({ { n, inf } });
	case gt: return n == inf ? step_set::none() : normalized({ { n + 1, inf } });
	case eq: return normalized({ { n, n } });
	case ne: return complement(normalized({ { n, n } }));
	case lt: return n == 0 ? step_set::none() : normalized({ { 0, n - 1 } });
	case le: return normalized({ { 0, n } });
	}
	return step_set::all();
}

// The steps where w may be true and where it may be false, as far as its
// time constraints say: exact for a Boolean combination of constraints,
// every step for anything else.
template <NodeType node>
std::pair<step_set, step_set> truth_steps(tref w) {
	using tau = tree<node>;
	tref o = op_of<node>(w);
	if (!o) return { step_set::all(), step_set::all() };
	const auto& t = tau::get(o);
	auto c = [&](size_t i) {
		return i < t.children_size() ? truth_steps<node>(t.child(i))
			: std::pair{ step_set::all(), step_set::all() };
	};
	if (t.is(tau::constraint)) {
		step_set s = constraint_steps<node>(o);
		return { s, complement(s) };
	}
	if (t.is(tau::wff_neg)) { auto [T, F] = c(0); return { F, T }; }
	if (t.is(tau::wff_and)) {
		auto [Ta, Fa] = c(0); auto [Tb, Fb] = c(1);
		return { intersect(Ta, Tb), unite(Fa, Fb) };
	}
	if (t.is(tau::wff_or)) {
		auto [Ta, Fa] = c(0); auto [Tb, Fb] = c(1);
		return { unite(Ta, Tb), intersect(Fa, Fb) };
	}
	// a -> b is !a || b; b <- a the same with the sides swapped
	if (t.is(tau::wff_imply) || t.is(tau::wff_rimply)) {
		const size_t a = t.is(tau::wff_imply) ? 0 : 1;
		auto [Ta, Fa] = c(a); auto [Tb, Fb] = c(1 - a);
		return { unite(Fa, Tb), intersect(Ta, Fb) };
	}
	if (t.is(tau::wff_equiv) || t.is(tau::wff_xor)) {
		auto [Ta, Fa] = c(0); auto [Tb, Fb] = c(1);
		step_set same = unite(intersect(Ta, Tb), intersect(Fa, Fb));
		step_set diff = unite(intersect(Ta, Fb), intersect(Fa, Tb));
		return t.is(tau::wff_equiv) ? std::pair{ same, diff }
			: std::pair{ diff, same };
	}
	if (t.is(tau::wff_conditional)) {
		auto [Tc, Fc] = c(0); auto [Tx, Fx] = c(1); auto [Ty, Fy] = c(2);
		return { unite(intersect(Tc, Tx), intersect(Fc, Ty)),
			unite(intersect(Tc, Fx), intersect(Fc, Fy)) };
	}
	if (t.is(tau::wff_t)) return { step_set::all(), step_set::none() };
	if (t.is(tau::wff_f)) return { step_set::none(), step_set::all() };
	// the steps do not depend on the quantified variable
	if ((t.is(tau::wff_all) || t.is(tau::wff_ex)) && t.children_size())
		return c(t.children_size() - 1);
	return { step_set::all(), step_set::all() };
}

template <NodeType node>
step_set true_steps(tref w) { return truth_steps<node>(w).first; }
template <NodeType node>
step_set false_steps(tref w) { return truth_steps<node>(w).second; }

// The lookback k of the read `x[t-k]`, 0 for any other offset. A lag on a
// program set's hidden stream (w_ps...) is 0: the system chose that value
// before the step it is read at, so it starts no statement later (as in
// body_max_lookback), and the user cannot write such a stream anyway.
template <NodeType node>
size_t lookback_of(tref io_var) {
	using tau = tree<node>;
	const auto& v = tau::get(io_var);
	if (v.children_size() < 2) return 0;
	if (is_program_set_stream(get_var_name<node>(io_var))) return 0;
	const auto& off = v[1];
	if (!off.has_child() || !off[0].is(tau::shift)) return 0;
	const auto& sh = off[0];
	if (sh.children_size() < 2 || !sh[1].is(tau::num)) return 0;
	return static_cast<size_t>(sh[1].get_num());
}

// Calls f(io_var, first step) on each read under n, n asked at the steps C.
// With stop_at_past, the operands of past operators are not entered. The
// operand of a semantic negation `-φ` is not entered either: φ is decided
// as a specification of its own, started at its own deepest lookback, so
// its reads neither depend on the steps n is asked at nor move the start
// of the statement around it (sat of `(G (o2[t] = 0 && -(G i1[t-1] = 0)))
// && F ([t = 0] && o2[t] = 1)` is F: the always part starts at step 0).
template <NodeType node, typename F>
void walk(tref n, const step_set& C, bool stop_at_past, F& f) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	if (t.is(tau::io_var)) { f(n, C.min()); return; }
	if (t.is(tau::ba_constant) || t.is(tau::history)
		|| t.is(tau::constraint)) return;
	if (t.is(tau::wff)) {
		tref o = op_of<node>(n);
		if (!o) return;
		const auto& ot = tau::get(o);
		if (ot.is(tau::wff_semantic_neg)) return;
		auto go = [&](size_t i, const step_set& s) {
			if (i < ot.children_size())
				walk<node>(ot.child(i), s, stop_at_past, f);
		};
		auto T = [&](size_t i) {
			return i < ot.children_size() ? true_steps<node>(ot.child(i))
				: step_set::all();
		};
		auto F_ = [&](size_t i) {
			return i < ot.children_size() ? false_steps<node>(ot.child(i))
				: step_set::all();
		};
		if (is_past_op<node>(ot)) {
			if (stop_at_past) return;
			// the tester of `a S b` is `b || (a && the state one step
			// back)`, and that state is false before step 0: `a` is never
			// asked at step 0, so it is asked from step 1 on; the same for
			// the left of `a T b`, which is `!(!a S !b)`
			// An operand is asked at the steps up to the latest the
			// operator is asked at: `[t = 0] -> (a S b)` asks only b, at 0.
			const bool left_from_1 = ot.is(tau::wff_since)
				|| ot.is(tau::wff_trigger);
			const size_t last = C.iv.empty() ? 0 : C.iv.back().second;
			for (size_t i = 0; i < ot.children_size(); ++i) {
				const size_t first = left_from_1 && i == 0 ? 1 : 0;
				go(i, C.iv.empty() || first > last ? step_set::none()
					: step_set{ { { first, last } } });
			}
		} else if (is_future_op<node>(ot)) {
			for (size_t i = 0; i < ot.children_size(); ++i)
				go(i, upward(C));
		} else if (ot.is(tau::wff_and)) {
			go(0, intersect(C, T(1)));
			go(1, intersect(C, T(0)));
		} else if (ot.is(tau::wff_or)) {
			go(0, intersect(C, F_(1)));
			go(1, intersect(C, F_(0)));
		} else if (ot.is(tau::wff_imply)) {
			go(0, intersect(C, F_(1)));
			go(1, intersect(C, T(0)));
		} else if (ot.is(tau::wff_rimply)) {
			// `phi <- guard`
			go(0, intersect(C, T(1)));
			go(1, intersect(C, F_(0)));
		} else if (ot.is(tau::wff_conditional)) {
			go(0, C);
			go(1, intersect(C, T(0)));
			go(2, intersect(C, F_(0)));
		} else for (size_t i = 0; i < ot.children_size(); ++i) go(i, C);
		return;
	}
	for (tref c : t.get_children()) walk<node>(c, C, stop_at_past, f);
}

// The conjuncts of w, through `&&` and parentheses.
template <NodeType node>
void conjuncts(tref w, trefs& out) {
	using tau = tree<node>;
	if (op_is<node>(w, tau::wff_and)) {
		const auto& o = tau::get(op_of<node>(w));
		conjuncts<node>(o.child(0), out);
		conjuncts<node>(o.child(1), out);
	} else out.push_back(w);
}

// The disjuncts of w, through `||` and parentheses.
template <NodeType node>
void disjuncts(tref w, trefs& out) {
	using tau = tree<node>;
	if (op_is<node>(w, tau::wff_or)) {
		const auto& o = tau::get(op_of<node>(w));
		disjuncts<node>(o.child(0), out);
		disjuncts<node>(o.child(1), out);
	} else out.push_back(w);
}

// The deepest lookback read under n, outside semantic negations (walk): the
// lookback that starts n today.
template <NodeType node>
size_t deepest_lookback(tref n) {
	size_t k = 0;
	auto f = [&](tref v, size_t) { k = std::max(k, lookback_of<node>(v)); };
	walk<node>(n, step_set::all(), false, f);
	return k;
}

// Whether a read under n looks back, inside semantic negations too.
template <NodeType node>
bool reads_back(tref n) {
	using tau = tree<node>;
	return tau::get(n).find_top([](tref x) {
		return tau::get(x).is(tau::io_var) && lookback_of<node>(x) > 0;
	}) != nullptr;
}

// The name of the time variable of the first relative read under n, `t`
// when there is none.
template <NodeType node>
std::string time_var(tref n) {
	using tau = tree<node>;
	tref sh = tau::get(n).find_top([](tref x) {
		const auto& t = tau::get(x);
		return t.is(tau::shift) || t.is(tau::fwd_shift);
	});
	if (sh) {
		tref vn = tau::get(sh).find_top(is<node, tau::var_name>);
		if (vn) return tau::get(vn).get_string();
	}
	return "t";
}

template <NodeType node>
tref ctn(typename node::type rel, const std::string& v, size_t n) {
	using tau = tree<node>;
	return tau::get(tau::wff, tau::get(tau::constraint,
		tau::get(rel, { tau::get(tau::ctnvar, v), tau::get_num(n) })));
}

template <NodeType node>
tref wff_of(typename node::type nt, const trefs& ch) {
	using tau = tree<node>;
	return tau::get(tau::wff, tau::get(nt, ch));
}

// `[t > k-1]`, the guard of a read k steps back.
template <NodeType node>
tref guard(const std::string& v, size_t k) {
	return ctn<node>(tree<node>::ctn_gt, v, k - 1);
}

// `g -> b`, or `(g && a) -> c` when b is `a -> c`, so that no `->` nests
// in its right side.
template <NodeType node>
tref imply_guard(tref g, tref b) {
	using tau = tree<node>;
	if (op_is<node>(b, tau::wff_imply)) {
		const auto& o = tau::get(op_of<node>(b));
		return wff_of<node>(tau::wff_imply, { wff_of<node>(tau::wff_and,
			{ g, o.child(0) }), o.child(1) });
	}
	return wff_of<node>(tau::wff_imply, { g, b });
}

// Whether every stream offset of s can move forward: no time constraint,
// no fixed position, no past operator (a forward read beside S or T is
// refused), no A or E, no definition call (its body is not seen here), no
// semantic negation (its formula is a specification of its own, which a
// shift would change).
template <NodeType node>
bool shiftable(tref s) {
	using tau = tree<node>;
	return !tau::get(s).find_top([](tref x) {
		const auto& t = tau::get(x);
		if (t.is(tau::constraint) || t.is(tau::ref) || t.is(tau::capture)
			|| t.is(tau::wff_A) || t.is(tau::wff_E)
			|| t.is(tau::wff_semantic_neg)
			|| is_past_op<node>(t)) return true;
		if (t.is(tau::io_var) && t.children_size() > 1
			&& t[1].has_child() && (t[1][0].is(tau::integer)
				|| t[1][0].is(tau::capture))) return true;
		return false;
	});
}

// Whether s reads no stream at a relative position (`x[t]`, `x[t-k]`,
// `x[t+k]`); fixed positions `x[3]` do not count.
template <NodeType node>
bool reads_no_relative_stream(tref s) {
	using tau = tree<node>;
	return !tau::get(s).find_top([](tref x) {
		const auto& t = tau::get(x);
		return t.is(tau::io_var) && t.children_size() > 1
			&& t[1].has_child() && !t[1][0].is(tau::integer)
			&& !t[1][0].is(tau::capture);
	});
}

// s with every relative stream offset moved d steps forward.
template <NodeType node>
tref shift_forward(tref s, size_t d) {
	using tau = tree<node>;
	if (d == 0) return s;
	subtree_map<node, tref> m;
	for (tref v : tau::get(s).select_all(is<node, tau::io_var>)) {
		const auto& vt = tau::get(v);
		if (vt.children_size() < 2 || !vt[1].has_child()) continue;
		const auto& off = vt[1];
		const auto& c = off[0];
		tref var; long long back;
		if (c.is(tau::shift)) var = c.first(),
			back = static_cast<long long>(c[1].get_num());
		else if (c.is(tau::fwd_shift)) var = c.first(),
			back = -static_cast<long long>(c[1].get_num());
		else if (c.is(tau::variable)) var = c.get(), back = 0;
		else continue;
		const long long nb = back - static_cast<long long>(d);
		tref oc = nb > 0 ? tau::get(tau::shift, var, tau::get_num(
				static_cast<uint64_t>(nb)))
			: nb == 0 ? var
			: tau::get(tau::fwd_shift, var, tau::get_num(
				static_cast<uint64_t>(-nb)));
		tref noff = tau::get(off.value, trefs{ oc });
		m[v] = tau::get(vt.value, trefs{ vt.first(), noff });
	}
	return m.empty() ? s : rewriter::replace<node>(s, m);
}

// w with each operand of a past operator in it asked from the operand's
// deepest lookback k on, as today: `[t > k-1] -> x` where the operand is
// asked at every step (left of S, right of T), `[t > k-1] && x` where at
// some step (right of S, left of T). `H x` is `!(T S !x)`, so it becomes
// `H ([t > k-1] -> x)`; `O x` is `T S x` and becomes `O ([t > k-1] && x)`.
// Inner operators first. The operator decides, not the position, so the
// subtrees are replaced by value.
template <NodeType node>
tref guard_past(tref w) {
	using tau = tree<node>;
	tref o = op_of<node>(w);
	if (!o || !has_past_op<node>(w)) return w;
	const auto& ot = tau::get(o);
	// the formula of `-φ` is rewritten on its own
	// (rewrite_semantic_negations)
	if (ot.is(tau::wff_semantic_neg)) return w;
	trefs ch = ot.get_children();
	bool changed = false;
	for (size_t i = 0; i < ch.size(); ++i) {
		if (!tau::get(ch[i]).is(tau::wff)) continue;
		tref n = guard_past<node>(ch[i]);
		if (is_past_op<node>(ot)) {
			const bool universal = ot.is(tau::wff_since) ? i == 0
				: ot.is(tau::wff_trigger) ? i == 1
				: ot.is(tau::wff_historically);
			const size_t k = deepest_lookback<node>(n);
			// the left operand of S and T is asked from step 1 on (walk)
			const size_t from = (ot.is(tau::wff_since)
				|| ot.is(tau::wff_trigger)) && i == 0 ? 1 : 0;
			if (k > from && (universal
				? false_steps<node>(n).min() < k
				: true_steps<node>(n).min() < k))
			{
				tref g = guard<node>(time_var<node>(n), k);
				n = universal ? imply_guard<node>(g, n)
					: wff_of<node>(tau::wff_and, { g, n });
			}
		}
		if (n != ch[i]) ch[i] = n, changed = true;
	}
	return changed ? wff_of<node>(ot.get_type(), ch) : w;
}

// The body a statement asks at each step: B of `G B`, the bare conjunct.
template <NodeType node>
tref always_body(tref s) {
	using tau = tree<node>;
	return op_is<node>(s, tau::wff_always) ? tau::get(op_of<node>(s)).first()
		: s;
}

// Whether a conjunct reads no relative stream and no time constraint, so
// that it says the same at every step (a fixed initializer `o2[0] = 0`).
// A `{ }` constant is a value, the same at every step: `o2[0] = { 1 }:sbf`
// is a fixed initializer as `o2[0] = 1` is, and the engine asks both during
// the warm-up (a constant that reads back is refused before).
template <NodeType node>
bool step_free(tref w) {
	using tau = tree<node>;
	return !tau::get(w).find_top([](tref x) {
		const auto& t = tau::get(x);
		if (t.is(tau::constraint) || t.is(tau::ref) || t.is(tau::capture)
			|| is_future_op<node>(t) || is_past_op<node>(t)) return true;
		return t.is(tau::io_var) && t.children_size() > 1
			&& t[1].has_child() && !t[1][0].is(tau::integer);
	});
}

// `G B` (or the bare B) asked from step k on: `G ([t > k-1] -> B)`; kept
// when B already holds before k. With split, the conjuncts of B that say
// the same at every step (fixed initializers) stay in an always statement
// of their own, `G A && G ([t > k-1] -> B')`: rule 5 of "Lookback
// initialization" asks them during the warm-up too, and the step counter
// of the data game cannot encode them under the guard.
template <NodeType node>
tref always_from(tref s, size_t k, bool split = false) {
	using tau = tree<node>;
	tref b = always_body<node>(s);
	if (false_steps<node>(b).min() >= k) return s;
	const std::string v = time_var<node>(s);
	if (split) {
		trefs cs, fixed, rest;
		conjuncts<node>(b, cs);
		for (tref c : cs) (step_free<node>(c) ? fixed : rest).push_back(c);
		// all of it says the same at every step: kept, so that the
		// rewrite of the split form is the split form
		if (rest.empty()) return s;
		if (!fixed.empty()) {
			auto all = [](const trefs& xs) {
				tref r = xs[0];
				for (size_t i = 1; i < xs.size(); ++i)
					r = wff_of<node>(tau::wff_and, { r, xs[i] });
				return r;
			};
			return wff_of<node>(tau::wff_and, {
				wff_of<node>(tau::wff_always, { all(fixed) }),
				wff_of<node>(tau::wff_always, { imply_guard<node>(
					guard<node>(v, k), all(rest)) }) });
		}
	}
	return wff_of<node>(tau::wff_always,
		{ imply_guard<node>(guard<node>(v, k), b) });
}

// `F B` asked from step k on: `F ([t > k-1] && B)`; kept when B holds only
// from k on.
template <NodeType node>
tref sometimes_from(tref s, size_t k) {
	using tau = tree<node>;
	tref b = tau::get(op_of<node>(s)).first();
	if (true_steps<node>(b).min() >= k) return s;
	return wff_of<node>(tau::wff_sometimes, { wff_of<node>(tau::wff_and,
		{ guard<node>(time_var<node>(s), k), b }) });
}

// ── the plan of a main formula ────────────────────────────────────────────

// How today starts a statement.
enum class start_kind {
	always,      // with the always part, at its deepest lookback K
	own,         // a clause of its own, at its own deepest lookback
	alternative  // an alternative of a disjunction: also at its own
};

template <NodeType node>
struct plan {
	bool finite = false;
	bool rebuild = false;   // the second pass: build the result
	size_t K = 0;           // the start of the always part
	bool all_shift = true;  // every member of the always part shifts
	// a sometimes read with negative polarity: the rewrite puts it into
	// the always part
	bool negated_sometimes = false;
	// no statement is shifted forward: beside an always statement in an
	// alternative the forward read would make the rewrite refuse its own
	// output (third review: F (o1[t-1] = o1[t]) && ((G o3[t] = 0) ||
	// (G o2[t] = 0)) was shifted to F (o1[t] = o1[t+1]) && ...)
	bool no_shift = false;
	// The always statements inside a disjunction (G read positively, F read
	// negatively, a bare formula), each with the disjunctions above it
	// (id, side) and its deepest lookback.
	using path_t = std::vector<std::pair<size_t, size_t>>;
	struct alternative { path_t path; size_t lookback; };
	std::vector<alternative> alternatives;
	// the statements in an alternative of a disjunction that hold a time
	// constraint and read no relative stream: the forward lowering delays
	// the constraint and has no read to delay the statement's start with
	trefs unanchored;
	path_t path;            // of the node visited (first pass)
	size_t next_disj = 0;
	std::string refused;    // why the formula is not rewritten
	void refuse(const std::string& why) { if (refused.empty()) refused = why; }
};

// Under finite semantics a trace can end before the guard of a statement
// opens, and the guard then drops its fixed initializers (`o1[0] = 0`),
// which rule 5 of "Lookback initialization" asks during the warm-up too.
// A top-level always keeps them in an always of its own (always_from with
// split). r is the guarded form of s, another always statement, or a
// sometimes read negatively (negated): it is refused when s holds one.
template <NodeType node>
tref without_initializers(tref s, tref r, bool negated, plan<node>& p) {
	using tau = tree<node>;
	if (!p.finite || r == s) return r;
	// the conjuncts of the body; of a negated sometimes, the disjuncts
	// of its operand, which are the conjuncts of its negation
	trefs cs;
	if (negated) disjuncts<node>(tau::get(op_of<node>(s)).first(), cs);
	else conjuncts<node>(always_body<node>(s), cs);
	for (tref c : cs)
		if (step_free<node>(c) && tau::get(c).find_top(is<node, tau::io_var>))
		{
			p.refuse("a fixed initializer in an always statement that is"
				" not a top-level always under finite semantics");
			break;
		}
	return r;
}

// s started as today; pos is the polarity s is read with.
template <NodeType node>
tref start_as_today(tref s, start_kind kind, bool top, bool pos,
	plan<node>& p)
{
	using tau = tree<node>;
	const bool is_g = op_is<node>(s, tau::wff_always) || !has_future_op<node>(s);
	const bool is_f = op_is<node>(s, tau::wff_sometimes);
	if (kind == start_kind::always) {
		if (p.K == 0) return s;
		if (p.all_shift) return shift_forward<node>(s, p.K);
		if (is_f) return without_initializers<node>(s,
			sometimes_from<node>(s, p.K), true, p);
		if (top) return always_from<node>(s, p.K, true);
		return without_initializers<node>(s, always_from<node>(s, p.K),
			false, p);
	}
	const size_t k = deepest_lookback<node>(s);
	if (k == 0) return s;
	// a top-level conjunct of its own is delayed alone by the forward
	// shift; inside a disjunction the shift would delay the alternatives
	// together, and on a finite trace it moves the end
	if (kind == start_kind::own && top && !p.finite && !p.no_shift
		&& shiftable<node>(s))
		return shift_forward<node>(s, k);
	// a G read positively, or an F read negatively, in an alternative
	if (is_g) return pos ? without_initializers<node>(s,
		always_from<node>(s, k), false, p) : always_from<node>(s, k);
	if (is_f) return pos ? sometimes_from<node>(s, k)
		: without_initializers<node>(s, sometimes_from<node>(s, k), true, p);
	if (p.finite) {
		p.refuse("an until, release or weak_until statement that reads back"
			" under finite semantics");
		return s;
	}
	// S asked at step k. Read with negative polarity it is written
	// `G ([t = k] -> S)`, so that the negation around it gives a sometimes
	// (`!G ...`), as the U it replaces is: `!F ([t = k] && S)` would be a
	// negated sometimes, which a second rewrite would take into the always
	// part (review c14-05).
	tref at_k = ctn<node>(tau::ctn_eq, time_var<node>(s), k);
	if (!pos) return wff_of<node>(tau::wff_always, {
		wff_of<node>(tau::wff_imply, { at_k, s }) });
	return wff_of<node>(tau::wff_sometimes, { wff_of<node>(tau::wff_and,
		{ at_k, s }) });
}

// Whether w, read with polarity pos, holds a path operator that a guard
// written around it could leave without its reduction (start): with
// universal_only, only an `A` read positively or an `E` read negatively
// (`!E χ` is `A !χ`); without it, any `A` or `E`. Only the outermost path
// operators count: below one, the context of the next is the same with
// the guard and without it. The formula φ of a semantic negation `-φ` is
// not entered: the engine folds every `-φ` to `T` or `F`, deciding φ on
// its own, before it reads `A` and `E` (resolve_semantic_negations). Under
// `<->`, `^^` and the condition of `?:` both polarities are read.
template <NodeType node>
bool has_guarded_path_op(tref w, bool pos, bool universal_only) {
	using tau = tree<node>;
	const auto& t = tau::get(w);
	if (t.is(tau::wff_A)) return pos || !universal_only;
	if (t.is(tau::wff_E)) return !pos || !universal_only;
	if (t.is(tau::wff_semantic_neg) || t.is(tau::io_var) || t.is(tau::bf)
		|| t.is(tau::ba_constant) || t.is(tau::constraint)) return false;
	for (size_t i = 0; i < t.children_size(); ++i) {
		tref c = t.child(i);
		const bool both = t.is(tau::wff_equiv) || t.is(tau::wff_xor)
			|| (t.is(tau::wff_conditional) && i == 0);
		const bool flip = t.is(tau::wff_neg)
			|| (t.is(tau::wff_imply) && i == 0)
			|| (t.is(tau::wff_rimply) && i == 1);
		if (has_guarded_path_op<node>(c, flip ? !pos : pos, universal_only))
			return true;
		if (both && has_guarded_path_op<node>(c, !pos, universal_only))
			return true;
	}
	return false;
}

// s started as today (start_as_today), or refused when that leaves a path
// operator without its reduction. A statement with `A` or `E` is never
// shifted (shiftable), so a start written into it is a guard, which puts
// the operator under `->` or `&&`:
// - the engine reduces `A` only where every operator above it is `&&`, `G`
//   or `A`: `A o1[t-1] = 0`, a bare conjunct, becomes `o1[t-1] = 0`, but
//   `G ([t > 0] -> A o1[t-1] = 0)` and `G ([t > 0] -> !E o1[t-1] = 0)`
//   have no reduction. So an `A` read positively, or an `E` read
//   negatively, is refused.
// - an `E` read positively, or an `A` read negatively (`E !`), is reduced
//   in any context, and its encoding depends only on whether it is asked
//   at more than one step, which a guard inside a `G` or an `F` keeps:
//   `G (o2[t] = 0 && E F o1[t] = 1)` and `G ([t > 0] -> o2[t] = 0 && E F
//   o1[t] = 1)` are reduced alike. The guard of any other statement, a
//   bare conjunct or an until, can wrap a `G` around the operator
//   (`G ([t > K-1] -> B)`, `G ([t = k] -> S)`), so there every path
//   operator is refused.
// An `A` or `E` inside a semantic negation `-φ` is decided with φ, before
// the guard is read, so it is kept. The rewrite keeps the verdict or
// refuses.
template <NodeType node>
tref start(tref s, start_kind kind, bool top, bool pos, plan<node>& p) {
	using tau = tree<node>;
	tref r = start_as_today<node>(s, kind, top, pos, p);
	const bool g_or_f = op_is<node>(s, tau::wff_always)
		|| op_is<node>(s, tau::wff_sometimes);
	if (r != s && has_guarded_path_op<node>(s, pos, g_or_f))
		p.refuse("a path operator A or E in a statement that starts after "
			"step 0: its guard would put the operator under ->");
	return r;
}

// One pass over w, read with polarity pos. conj: every operator above w is
// a conjunction once negations are pushed inward; disj: some operator above
// is a disjunction; top: w is reached from the root through `&&` only.
// clause: w is a conjunct of the clause valid reads, the negation of the
// root, so every operator above w is a conjunction once negations are
// pushed inward (a bare read back there is a top-level always statement,
// as in a sat formula); only seeded for valid.
// The first pass (p.rebuild false) collects the always part, the second
// builds the result by position: one subtree may stand at two places (hash
// consing makes them one tref), so statements are not replaced by value.
template <NodeType node>
tref visit(tref w, bool pos, bool disj, bool top, bool clause, plan<node>& p,
	std::vector<std::pair<tref, bool>>& always_members)
{
	using tau = tree<node>;
	tref o = op_of<node>(w);
	if (!o) return w;
	const auto& ot = tau::get(o);
	if (!has_future_op<node>(w)) {
		// a bare top-level conjunct is an always statement
		if (top || (clause && deepest_lookback<node>(w) > 0)) {
			if (!p.rebuild) {
				always_members.push_back({ w, true });
				return w;
			}
			return start<node>(w, start_kind::always, true, pos, p);
		}
		if (deepest_lookback<node>(w) > 0)
			p.refuse("a read back beside a statement, outside it");
		else if (disj && !p.rebuild) p.alternatives.push_back({ p.path, 0 });
		return w;
	}
	if (is_future_op<node>(ot)) {
		if (!pos && ot.is(tau::wff_sometimes)) p.negated_sometimes = true;
		const bool always = !disj && (pos ? ot.is(tau::wff_always)
			: ot.is(tau::wff_sometimes));
		const start_kind kind = disj ? start_kind::alternative
			: always ? start_kind::always : start_kind::own;
		if (!p.rebuild) {
			// an alternative with a clock and no relative read (fifth
			// review); a formula with a call is refused before
			// (rewrite_explicit_time), so no clock hides in a definition
			if (disj && reads_no_relative_stream<node>(w)
				&& tau::get(w).find_top(is<node, tau::constraint>))
				p.unanchored.push_back(w);
			if (disj && (pos ? ot.is(tau::wff_always)
				: ot.is(tau::wff_sometimes)))
				p.alternatives.push_back({ p.path,
					deepest_lookback<node>(w) });
			if (always) always_members.push_back({ w, top
				&& ot.is(tau::wff_always) && !has_future_op<node>(
					ot.first()) });
			return w;
		}
		return start<node>(w, kind, top, pos, p);
	}
	if (is_past_op<node>(ot)) {
		p.refuse("a statement under a past operator");
		return w;
	}
	if (ot.is(tau::wff_equiv) || ot.is(tau::wff_xor)
		|| ot.is(tau::wff_conditional))
	{
		p.refuse("a statement under <->, ^^ or ?:");
		return w;
	}
	if (!(ot.is(tau::wff_neg) || ot.is(tau::wff_and) || ot.is(tau::wff_or)
		|| ot.is(tau::wff_imply) || ot.is(tau::wff_rimply)))
	{
		p.refuse("a statement under a quantifier or a path operator");
		return w;
	}
	const bool conjunctive = ot.is(tau::wff_neg) ? true
		: ot.is(tau::wff_and) ? pos : !pos;
	if (conjunctive && disj && !ot.is(tau::wff_neg)) {
		size_t with = 0;
		for (tref c : ot.get_children())
			if (tau::get(c).is(tau::wff) && has_future_op<node>(c)) ++with;
		if (with > 1) p.refuse("two statements in one alternative of a "
			"disjunction");
	}
	trefs ch = ot.get_children();
	bool changed = false;
	// a disjunction: its alternatives never share a clause
	const bool splits = !conjunctive && !p.rebuild;
	const size_t id = splits ? p.next_disj++ : 0;
	for (size_t i = 0; i < ch.size(); ++i) {
		if (!tau::get(ch[i]).is(tau::wff)) continue;
		const bool flip = ot.is(tau::wff_neg)
			|| (ot.is(tau::wff_imply) && i == 0)
			|| (ot.is(tau::wff_rimply) && i == 1);
		if (splits) p.path.push_back({ id, i });
		tref n = visit<node>(ch[i], flip ? !pos : pos,
			disj || !conjunctive,
			top && ot.is(tau::wff_and) && pos, clause && conjunctive, p,
			always_members);
		if (splits) p.path.pop_back();
		if (n != ch[i]) ch[i] = n, changed = true;
	}
	return changed ? wff_of<node>(ot.get_type(), ch) : w;
}

// fm with the start of each statement written in, or the reason it is not
// rewritten.
// game_route: the specification holds an operator of has_game_route_op.
// guard_only: no statement is shifted, every start is written as a guard.
template <NodeType node>
std::pair<tref, std::string> rewrite_main(tref fm, bool as_valid,
	bool game_route, bool guard_only = false)
{
	using tau = tree<node>;
	plan<node> p;
	p.finite = ltl_finite_semantics();
	std::vector<std::pair<tref, bool>> members;
	const bool pos = !as_valid;
	visit<node>(fm, pos, false, pos, as_valid, p, members);
	if (!p.refused.empty()) return { fm, p.refused };
	// The rewrite reads a negated sometimes as an always statement (README
	// "Lookback initialization"); beside an operator of the game route the
	// engine does not, and where it starts it there is not read here. So
	// such a formula is refused, not guessed: the rewrite must keep the
	// verdicts of today.
	// A negated sometimes nested in a statement counts too: `(G !F B) &&
	// (G o3[t] = 0) && F ([t = 0] && o3[t] = 1)`, B with U and a read
	// back, is F today and T after a rewrite that guards the G statements.
	if (game_route && (p.negated_sometimes
			|| has_negated_sometimes<node>(fm, pos))
		&& deepest_lookback<node>(fm) > 0)
		return { fm, "a negated sometimes beside an until, release, "
			"weak_until or past operator, in a formula that reads back: "
			"today's engine does not start it with the always part" };
	for (const auto& [m, simple] : members) {
		p.K = std::max(p.K, deepest_lookback<node>(m));
		p.all_shift = p.all_shift && simple && shiftable<node>(m);
	}
	// Today the always statements of one clause start together, at the
	// deepest lookback of them all, and a clause takes one alternative of
	// each disjunction besides the top-level statements. The rewrite starts
	// an alternative at its own lookback and the top-level always part at
	// K: that is today's start only when every always statement it can
	// share a clause with starts there too. `((G o3[t] = 0) || (G o2[t] =
	// 0)) && (G o1[t-2] = 0) && ...` starts `G o3` at step 2 today.
	auto share = [](const typename plan<node>::path_t& a,
		const typename plan<node>::path_t& b)
	{
		for (const auto& [i, s] : a) for (const auto& [j, t] : b)
			if (i == j && s != t) return false;
		return true;
	};
	for (size_t x = 0; x < p.alternatives.size(); ++x) {
		const auto& a = p.alternatives[x];
		bool differs = !members.empty() && a.lookback != p.K;
		for (size_t y = 0; !differs && y < p.alternatives.size(); ++y)
			differs = y != x && share(a.path, p.alternatives[y].path)
				&& a.lookback != p.alternatives[y].lookback;
		if (differs) return { fm, "always statements that share a clause "
			"across a disjunction and read back to different steps: today "
			"they start together" };
	}
	// A forward read moves the start of today's clause: in `((G o3[t] = 0)
	// || (G o2[t] = 0)) && (G o1[t+2] = 0) && F ([t = 0] && o3[t] = 1 &&
	// o2[t] = 1)` every written lookback is 0, yet the clause starts later
	// today (T), and the formula kept as it is means F from step 0. How far
	// the forward reads move the start of each clause is not read here.
	// Only where an always statement can share its clause with another:
	// `(G o1[t+1] = 0) || (G o2[t] = 0)` keeps its meaning.
	bool shared = !members.empty() && !p.alternatives.empty();
	for (size_t x = 0; !shared && x < p.alternatives.size(); ++x)
		for (size_t y = x + 1; !shared && y < p.alternatives.size(); ++y)
			shared = share(p.alternatives[x].path,
				p.alternatives[y].path);
	// Nor where the formula holds a time constraint, a fixed position or
	// another part the forward lowering cannot move with the reads
	// (shiftable): in `(G [t >= 0]) || (G ([t < 5] && o1[t+1] = 0))`, F
	// today, the lowering delays the alternatives but not their
	// constraints, and the formula kept as it is means T from step 0
	// (fourth review).
	if (!p.alternatives.empty() && (shared || !shiftable<node>(fm))
		&& tau::get(fm).find_top(is<node, tau::fwd_shift>))
		return { fm, "a forward read beside an always statement in an "
			"alternative of a disjunction: today's engine moves the start "
			"of the clause" };
	// Nor where an alternative holds a time constraint and no relative
	// read, whatever the other alternatives are: in `(F [t < 0]) || (F
	// ([t < 0] && o1[t+1] = 0))` the lowering delays the clause by one
	// step, turns the first alternative into `F [t < 1]` and has no read
	// in it to start it later: T today, F from step 0 (fifth review).
	// Only where the forward read and such an alternative are in one
	// top-level conjunct: the lowering delays each clause of the
	// conjunctive normal form by its own forward reads, and a clause
	// takes its parts from one top-level conjunct. `((F [t = 0]) || (F
	// [t = 1])) && F (o1[t] = o1[t+1])` keeps its meaning (sixth review:
	// the rewrite shifted F (o1[t-1] = o1[t]) to that formula, then
	// refused it). Read as valid, the formula is negated, and every
	// part is taken as one conjunct.
	if (!p.unanchored.empty()) {
		trefs cs;
		if (pos) conjuncts<node>(fm, cs);
		else cs.push_back(fm);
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
	// a shifted top-level statement beside a guarded alternative would
	// still start with it today, and a forward read written there would
	// make a second rewrite refuse: guard, do not shift
	if (!p.alternatives.empty() || guard_only)
		p.all_shift = false, p.no_shift = true;
	p.all_shift = p.all_shift && !p.finite;
	p.rebuild = true;
	tref r = visit<node>(fm, pos, false, pos, as_valid, p, members);
	if (!p.refused.empty()) return { fm, p.refused };
	return { guard_past<node>(r), {} };
}

// The outermost semantic negations `-φ` under n, outside { } constants.
template <NodeType node>
void semantic_negations(tref n, trefs& out) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	if (t.is(tau::wff_semantic_neg)) { out.push_back(n); return; }
	if (t.is(tau::ba_constant) || t.is(tau::io_var)) return;
	for (tref c : t.get_children()) semantic_negations<node>(c, out);
}

// fm with the formula φ of each semantic negation `-φ` in it rewritten as a
// specification of its own, or the reason one is not rewritten. The engine
// decides `-φ` apart, by the realizability of φ started at φ's own deepest
// lookback (resolve_semantic_negations), so φ gets the starts rewrite_main
// writes into a specification. Each start is written as a guard: a shift
// would put forward reads into φ, which the formula around it would read
// as its own. φ is read as on the game route (realizability), so a negated
// sometimes in a φ that reads back is refused. The rewrite of φ does not
// depend on where `-φ` stands, so `-φ` is replaced by value; the
// negations inside φ are rewritten with it. rewrite_main never changes a
// `-φ` (walk and visit do not enter it, shiftable keeps it whole), so fm
// may be its result.
template <NodeType node>
std::pair<tref, std::string> rewrite_semantic_negations(tref fm) {
	using tau = tree<node>;
	trefs xs;
	semantic_negations<node>(fm, xs);
	subtree_map<node, tref> m;
	for (tref x : xs) {
		const auto& t = tau::get(x);
		if (m.find(x) != m.end() || !t.has_child()
			|| !t[0].is(tau::wff)) continue;
		tref phi = t.first();
		// a φ that reads nothing back, outside the negations inside it,
		// starts at step 0 under both rules: kept as it is
		tref n = phi;
		if (deepest_lookback<node>(phi) > 0) {
			auto [rw, why] = rewrite_main<node>(phi, false, true, true);
			if (!why.empty()) return { fm, why };
			n = rw;
		}
		auto [inner, why_inner] = rewrite_semantic_negations<node>(n);
		if (!why_inner.empty()) return { fm, why_inner };
		if (inner == phi) continue;
		trefs ch = t.get_children();
		ch[0] = inner;
		m[x] = tau::get(t.get_type(), ch);
	}
	return { m.empty() ? fm : rewriter::replace<node>(fm, m), {} };
}

// The main formulas (is_body false) and definition bodies under n, but
// for the bodies of the definitions in skip.
template <NodeType node>
void formulas_of(tref n, std::vector<std::pair<tref, bool>>& out,
	const std::set<tref>* skip = nullptr)
{
	using tau = tree<node>;
	const auto& t = tau::get(n);
	if (t.is(tau::rec_relation)) {
		if (skip && skip->contains(n)) return;
		if (t.children_size() >= 2 && t[1].is(tau::wff))
			out.push_back({ t.child(1), true });
		return;
	}
	if (t.is(tau::wff)) { out.push_back({ n, false }); return; }
	if (t.is(tau::ba_constant) || t.is(tau::history)
		|| t.is(tau::input_def) || t.is(tau::output_def)
		|| t.is(tau::type_def)) return;
	for (tref c : t.get_children()) formulas_of<node>(c, out, skip);
}

// The symbol named by a `ref` node.
template <NodeType node>
std::string ref_name(tref r) {
	using tau = tree<node>;
	tref s = tau::get(r).find_top(is<node, tau::sym>);
	return s ? tau::get(s).get_string() : std::string();
}

// The `{ }` constants of the specification as written that type inference
// typed with the type of an algebra other than tau, though they are written
// without a type (`{ h(0) }` compared with an nlang stream): read as
// written they are tau, and their text, which is no specification, would be
// read as one. Set for the length of a rewrite (inferred_constants_scope);
// null reads every untyped constant as tau, as before.
inline thread_local const std::set<tref>* inferred_other_algebra = nullptr;

struct inferred_constants_scope {
	explicit inferred_constants_scope(const std::set<tref>* s)
		: previous_(inferred_other_algebra) { inferred_other_algebra = s; }
	~inferred_constants_scope() { inferred_other_algebra = previous_; }
	inferred_constants_scope(const inferred_constants_scope&) = delete;
	inferred_constants_scope& operator=(const inferred_constants_scope&) =
		delete;
private:
	const std::set<tref>* previous_;
};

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

// Whether the `{ }` constant t is written with the type of an algebra of
// the pack other than tau (`{ h(0) }:nlang`, as written, before type
// inference), or is written without a type and inferred as one
// (inferred_other_algebra): its text is no specification, so it holds no
// call and reads no stream.
template <NodeType node>
bool written_in_other_algebra(const tree<node>& t) {
	using tau = tree<node>;
	if (inferred_other_algebra
		&& inferred_other_algebra->contains(t.get())) return true;
	tref w = t.find_top(is<node, tau::typed>);
	if (!w || !tau::get(w).has_child()) return false;
	const std::string name = tau::get(w)[0].get_string();
	return name != tau::get(tau_type<node>())[0].get_string()
		&& pack_owns_ba_type_name<node>(name);
}

// The first call of a definition in n, outside the definitions themselves
// (a head is no call), or nullptr.
template <NodeType node>
tref first_call(tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	if (t.is(tau::rec_relation)) return nullptr;
	if (t.is(tau::ref)) return n;
	// a `{ }` constant of type tau holds a specification as text: read as
	// written, its calls count too, in its own constants as well (tenth
	// review: `{{h(x):=x=0. h(0).}:tau != 0.}:tau` was rewritten). Text
	// that does not parse holds no call, and neither does the text of a
	// constant of another algebra, written with its type or typed so by
	// inference (written_in_other_algebra), as constant_reads_back reads
	// it. A constant that holds its value, as in a history entry, is read
	// from the value, as constant_reads_back reads it: its main formula
	// and the program-set term it came from (a stored `{ h(x) := x = 0.
	// h(0). }:tau` was rewritten, the same constant written was refused).
	if (t.is(tau::ba_constant)) {
		const size_t ty = t.get_ba_type();
		if (ty != 0 && ty != tau_type_id<node>()
			&& ty != untyped_type_id<node>()) return nullptr;
		if (written_in_other_algebra<node>(t)) return nullptr;
		tref src = t.find_top(is<node, tau::source>);
		if (!src) {
			if (t.get_ba_constant_id() == 0) return nullptr;
			// the value is no tree of the specification: no type was
			// inferred for the constants it holds
			inferred_constants_scope nested(nullptr);
			tref r = nullptr;
			std::visit([&](const auto& v) {
				using BA = std::decay_t<decltype(v)>;
				if constexpr (is_tau_ba_v<BA>) {
					if (v.nso_rr.main)
						r = first_call<node>(v.nso_rr.main->get());
					if (!r && v.term) r = first_call<node>(v.term->get());
				}
			}, t.get_ba_constant());
			return r;
		}
		tref aw = nullptr;
		typename tau::get_options opts{ .infer_ba_types = false,
			.reget_with_hooks = false, .as_written = &aw };
		auto parsed = tau::get(tau::get(src).get_string(), opts);
		// the text is no tree of the specification: no type was
		// inferred for the constants it holds
		inferred_constants_scope nested(nullptr);
		return parsed.has_value() && aw ? first_call<node>(aw) : nullptr;
	}
	for (tref c : t.get_children())
		if (tref r = first_call<node>(c)) return r;
	return nullptr;
}

template <NodeType node>
bool constant_reads_back(tref c);

// Whether a specification reads a stream before the current step, a read
// `x[t-k]` with k > 0, covered or not: in its main formula m, in a
// definition that m calls, directly or through other definitions (defs
// holds the head and the body of each), or in a `{ }` constant inside them.
// A call is matched to a definition as the api matches them (defines_call):
// the same name and number of arguments, and the same number of offsets or
// none. A definition that no call reaches reads nothing, and the offset of
// a call such as `f[n-1](x)` indexes a recurrence: it reads no stream.
template <NodeType node>
bool spec_reads_back(tref m, const std::vector<std::pair<tref, tref>>& defs)
{
	using tau = tree<node>;
	std::vector<bool> joined(defs.size(), false);
	std::set<rr_sig> seen;
	trefs todo{ m };
	for (size_t i = 0; i < todo.size(); ++i) {
		const tref n = todo[i];
		if (reads_back<node>(n)) return true;
		for (tref c : tau::get(n).select_all(is<node, tau::ba_constant>))
			if (constant_reads_back<node>(c)) return true;
		for (tref r : tau::get(n).select_all(is<node, tau::ref>)) {
			const rr_sig call = get_rr_sig<node>(r);
			if (!seen.insert(call).second) continue;
			for (size_t j = 0; j < defs.size(); ++j) {
				tref h = tau::get(defs[j].first).find_top(
					is<node, tau::ref>);
				if (joined[j] || !h) continue;
				const rr_sig head = get_rr_sig<node>(h);
				if (head.name != call.name
					|| head.arg_arity != call.arg_arity
					|| (head.offset_arity != call.offset_arity
						&& call.offset_arity != 0)) continue;
				joined[j] = true;
				todo.push_back(defs[j].second);
			}
		}
	}
	return false;
}

// Whether the `{ }` constant c reads back: the specification it holds reads
// a stream before the current step (spec_reads_back). A constant of type
// tau holds one, and so does a constant written without a type that
// inference types as tau, read as first_call reads it; the text of a
// constant of another algebra, written with its type or typed so by
// inference, reads no stream (`{ o1[t-1] = 0 }:nlang`). Written text
// is read as written, and text that does not parse reads nothing. A
// constant that holds its value, as in a history entry, is read from the
// value: its main formula with its definitions, and the program-set term it
// came from.
template <NodeType node>
bool constant_reads_back(tref c) {
	using tau = tree<node>;
	const auto& t = tau::get(c);
	const size_t ty = t.get_ba_type();
	if (ty != 0 && ty != tau_type_id<node>()
		&& ty != untyped_type_id<node>()) return false;
	std::vector<std::pair<tref, tref>> defs;
	if (tref src = t.find_top(is<node, tau::source>)) {
		if (written_in_other_algebra<node>(t)) return false;
		tref aw = nullptr;
		typename tau::get_options opts{ .infer_ba_types = false,
			.reget_with_hooks = false, .as_written = &aw };
		auto parsed = tau::get(tau::get(src).get_string(), opts);
		if (!parsed.has_value() || !aw) return false;
		// the text is no tree of the specification: no type was
		// inferred for the constants it holds
		inferred_constants_scope nested(nullptr);
		for (tref d : tau::get(aw).select_all(is<node, tau::rec_relation>))
			if (tau::get(d).children_size() >= 2)
				defs.emplace_back(tau::get(d).child(0),
					tau::get(d).child(1));
		tref m = tau::get(aw).find_top(is<node, tau::main>);
		return spec_reads_back<node>(m ? m : aw, defs);
	}
	if (t.get_ba_constant_id() == 0) return false;
	bool found = false;
	std::visit([&](const auto& v) {
		using BA = std::decay_t<decltype(v)>;
		if constexpr (is_tau_ba_v<BA>) {
			for (const auto& [head, body] : v.nso_rr.rec_relations)
				if (head && body)
					defs.emplace_back(head->get(), body->get());
			found = (v.nso_rr.main && spec_reads_back<node>(
					v.nso_rr.main->get(), defs))
				|| (v.term && spec_reads_back<node>(
					v.term->get(), defs));
		}
	}, t.get_ba_constant());
	return found;
}

// The definitions of spec that no call reaches. A call is matched to a
// definition as spec_reads_back matches them (defines_call), from the calls
// outside the definitions and then from the bodies of the definitions
// reached; a call in the text or the value of a `{ }` constant outside
// them (first_call) is taken to reach every definition. A definition that
// no call reaches reads nothing and changes no verdict: it is kept as
// written, whatever it reads.
template <NodeType node>
std::set<tref> uncalled_definitions(tref spec) {
	using tau = tree<node>;
	const trefs defs = tau::get(spec).select_all(is<node, tau::rec_relation>);
	std::set<tref> uncalled(defs.begin(), defs.end());
	if (uncalled.empty()) return uncalled;
	const auto is_def = [](tref n) {
		return tree<node>::get(n).is(tree<node>::rec_relation); };
	for (tref c : tau::get(spec).select_all_until(
			is<node, tau::ba_constant>, is_def))
		if (first_call<node>(c)) return {};
	std::set<rr_sig> seen;
	trefs todo{ spec };
	for (size_t i = 0; i < todo.size() && !uncalled.empty(); ++i) {
		const trefs calls = i == 0
			? tau::get(todo[i]).select_all_until(is<node, tau::ref>, is_def)
			: tau::get(todo[i]).select_all(is<node, tau::ref>);
		for (tref r : calls) {
			const rr_sig call = get_rr_sig<node>(r);
			if (!seen.insert(call).second) continue;
			for (tref d : defs) {
				const auto& t = tau::get(d);
				if (!uncalled.contains(d) || t.children_size() < 2)
					continue;
				tref h = tau::get(t.child(0)).find_top(is<node, tau::ref>);
				if (!h || !defines_call(get_rr_sig<node>(h), call))
					continue;
				uncalled.erase(d);
				todo.push_back(t.child(1));
			}
		}
	}
	return uncalled;
}

// Whether n is a definition in skip.
template <NodeType node>
auto in_definitions(const std::set<tref>& skip) {
	return [&skip](tref n) {
		return tree<node>::get(n).is(tree<node>::rec_relation)
			&& skip.contains(n);
	};
}

// Why spec cannot be rewritten as a whole, "" when it can: a definition
// that a call reaches (uncalled_definitions) and that reads back or holds
// a past operator, a `{ }` constant that reads back (constant_reads_back),
// and a future operator under a past one. A definition that no call
// reaches is kept as written, and so is what it holds.
template <NodeType node>
std::string refusal_of(tref spec) {
	using tau = tree<node>;
	const std::set<tref> uncalled = uncalled_definitions<node>(spec);
	const auto skipped = in_definitions<node>(uncalled);
	for (tref d : tau::get(spec).select_all(is<node, tau::rec_relation>)) {
		const auto& t = tau::get(d);
		if (t.children_size() < 2 || uncalled.contains(d)) continue;
		// a read in the formula of a semantic negation counts too: a
		// definition is not rewritten (rewrite_semantic_negations)
		trefs negs;
		semantic_negations<node>(t.child(1), negs);
		if (deepest_lookback<node>(t.child(1)) > 0
			|| std::ranges::any_of(negs, [](tref x) {
				return reads_back<node>(x); }))
			return "a definition that reads back, "
				+ ref_name<node>(t.child(0));
		if (has_past_op<node>(t.child(1)))
			return "a definition with a past operator, "
				+ ref_name<node>(t.child(0));
	}
	for (tref x : tau::get(spec).select_all_until([](tref y) {
		return is_past_op<node>(tree<node>::get(y)); }, skipped))
		if (has_future_op<node>(x))
			return "a statement under a past operator";
	// The formula in a `{ }` constant is not rewritten, so a constant that
	// reads back is refused. Today its specification starts at its deepest
	// read: `{ o1[t-1] = 0 }:tau != 0` is T today and F under the early-time
	// rule, and so is `{ { o1[t-1] = 0 }:tau != 0. }:tau != 0`. A covered
	// read counts too, since it moves the start of the rest of the
	// specification and of what the constant is combined with: `({ G o1[t]
	// = 0 }:tau & { G ([t > 0] -> o2[t-1] = 0) }:tau & { F ([t = 0] &&
	// o1[t] = 1) }:tau) != 0` is T today and F under the early-time rule.
	for (tref c : tau::get(spec).select_all_until(
			is<node, tau::ba_constant>, skipped))
		if (constant_reads_back<node>(c))
			return "a { } constant that reads back";
	// The formula φ of `-φ` is decided as a specification of its own, which
	// today starts at its deepest read: `-(o1[t-1] = 0)` is F today (o1[t-1]
	// = 0 is realizable from step 1) and T under the early-time rule (it is
	// false at step 0). In a main formula φ is rewritten on its own
	// (rewrite_semantic_negations); in a definition, which is not
	// rewritten, a read back in φ is refused above (reads_back).
	return {};
}

} // namespace early_time_detail

template <NodeType node>
size_t early_time_guard_bound(tref fm, bool holds) {
	using namespace early_time_detail;
	auto [T, F] = truth_steps<node>(fm);
	return (holds ? T : F).min();
}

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
	using tau = tree<node>;
	std::vector<early_time_read> out;
	if (!spec) return out;
	std::vector<std::pair<tref, bool>> fms;
	formulas_of<node>(spec, fms, &skip);
	// the formula of each semantic negation `-φ` is a specification of its
	// own, which walk does not enter: checked from L = 0 as well
	for (tref x : tau::get(spec).select_all_until(
			is<node, tau::wff_semantic_neg>, in_definitions<node>(skip)))
		if (tau::get(x).has_child() && tau::get(x)[0].is(tau::wff))
			fms.push_back({ tau::get(x).first(), false });
	for (const auto& [fm, body] : fms) {
		trefs cs;
		conjuncts<node>(fm, cs);
		// the steps each conjunct is true on, once; the steps the others
		// guard one conjunct on are the intersection of those before it
		// (pre) and those after it (suf), not a pass over all the others
		const size_t m = cs.size();
		std::vector<step_set> pre(m + 1, step_set::all()),
			suf(m + 1, step_set::all());
		std::vector<step_set> own;
		own.reserve(m);
		for (size_t j = 0; j < m; ++j) {
			poll_limits();
			own.push_back(true_steps<node>(cs[j]));
		}
		for (size_t j = 0; j < m; ++j) {
			poll_limits();
			pre[j + 1] = intersect(pre[j], own[j]);
		}
		for (size_t j = m; j-- > 0; ) {
			poll_limits();
			suf[j] = intersect(suf[j + 1], own[j]);
		}
		for (size_t i = 0; i < m; ++i) {
			poll_limits();
			// the other top-level conjuncts guard this one
			step_set C = intersect(pre[i], suf[i + 1]);
			tref st = cs[i];
			auto f = [&](tref v, size_t first) {
				const size_t k = lookback_of<node>(v);
				if (k > 0 && first < k)
					out.push_back({ v, st, k, first });
			};
			walk<node>(st, C, false, f);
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
	// A constant written without a type has the type inference gives it,
	// not tau: `{ h(0) }` beside an nlang stream holds no specification.
	std::set<tref> other, tau_read;
	if (inferred) {
		std::set<std::pair<tref, tref>> seen;
		pair_inferred_constants<node>(spec, inferred, other, tau_read,
			seen);
		for (tref c : tau_read) other.erase(c);
	}
	inferred_constants_scope typed(other.empty() ? nullptr : &other);
	auto refused = [&r](const std::string& why) {
		return r.with_error(code::unsupported_operation,
			"not rewritten: " + why);
	};
	use_hooks_guard<node> hooks_off(false);
	// A call of a definition is refused (ninth review): reading it through
	// its definitions (rounds 6 and 7) and expanding it (round 8) each
	// changed a verdict somewhere, through the printer, the types, the
	// choice of a rule or the simplification the engine applies when it
	// expands a call. The rewrite keeps the verdict or refuses.
	if (tref c = first_call<node>(spec))
		return refused("explicit does not rewrite a formula with "
			"definition calls (" + early_time_str<node>(c) + "): expand "
			"them by hand, or write the formula without them");
	if (auto why = refusal_of<node>(spec); !why.empty())
		return refused(why);
	std::vector<std::pair<tref, bool>> fms;
	formulas_of<node>(spec, fms);
	subtree_map<node, tref> m;
	for (const auto& [fm, body] : fms) {
		if (body) continue;
		auto [n, why] = rewrite_main<node>(fm, as_valid,
			has_game_route_op<node>(fm));
		if (!why.empty()) return refused(why);
		auto [out, why_neg] = rewrite_semantic_negations<node>(n);
		if (!why_neg.empty()) return refused(why_neg
			+ ", in the formula of a semantic negation -");
		if (out != fm) m[fm] = out;
	}
	// a definition is not rewritten: a formula equal to a main formula in
	// its body stays as written
	const auto is_def = [](tref n) {
		return tree<node>::get(n).is(tree<node>::rec_relation); };
	tref out = m.empty() ? spec
		: tree<node>::get(spec).replace_until(m, is_def);
	// a definition that no call reaches reads nothing (refusal_of): its
	// reads are kept as written
	if (auto left = uncovered_reads<node>(out,
		uncalled_definitions<node>(out)); !left.empty())
		return r.with_error(code::unsupported_operation,
			"not rewritten: a read stays uncovered",
			{{ label::value, early_time_read_str<node>(
				left.front().read) + " in " + early_time_str<node>(out) }});
	return r.with_value(out);
}

template <NodeType node>
std::string early_time_warning(tref spec) {
	using tau = tree<node>;
	using namespace early_time_detail;
	auto reads = early_time_uncovered_reads<node>(spec);
	if (reads.empty()) return {};
	const auto& rd = reads.front();
	use_hooks_guard<node> hooks_off(false);
	// The statement alone, started at its own deepest lookback k: an
	// always statement (bare, or `G B`) guarded inside, `F B` as
	// `F ([t > k-1] && B)`, any other asked at step k.
	tref st = rd.statement;
	const size_t k = deepest_lookback<node>(st);
	const std::string v = time_var<node>(st);
	tref guarded;
	if (!has_future_op<node>(st) || op_is<node>(st, tau::wff_always))
		guarded = always_from<node>(st, k);
	else if (op_is<node>(st, tau::wff_sometimes))
		guarded = sometimes_from<node>(st, k);
	else guarded = wff_of<node>(tau::wff_sometimes, { wff_of<node>(
		tau::wff_and, { ctn<node>(tau::ctn_eq, v, k), st }) });
	guarded = guard_past<node>(guarded);
	std::stringstream ss;
	ss << early_time_read_str<node>(rd.read) << " is read at step "
		<< rd.bound << ", where it does not exist; the atom is false "
		"there.\n  If you mean it from step " << k << " on, write: "
		<< early_time_str<node>(guarded);
	if (shiftable<node>(st))
		ss << "\n  or shifted forward: "
			<< early_time_str<node>(shift_forward<node>(st, k));
	return ss.str();
}

} // namespace idni::tau_lang
