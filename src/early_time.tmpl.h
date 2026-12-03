// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include <algorithm>
#include <regex>
#include <set>
#include <sstream>

#include "early_time.h"
#include "nso_rr.h"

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
// inside temporal operators and quantifiers too, w read with polarity pos:
// `G !F B` holds one. Under `<->`, `^^` and the condition of `?:` both
// polarities are read.
template <NodeType node>
bool has_negated_sometimes(tref w, bool pos) {
	using tau = tree<node>;
	const auto& t = tau::get(w);
	if (t.is(tau::wff_sometimes) && !pos) return true;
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

template <NodeType node>
bool has_future_op(tref n) {
	return tree<node>::get(n).find_top([](tref x) {
		return is_future_op<node>(tree<node>::get(x)); }) != nullptr;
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

// The lookback k of the read `x[t-k]`, 0 for any other offset.
template <NodeType node>
size_t lookback_of(tref io_var) {
	using tau = tree<node>;
	const auto& v = tau::get(io_var);
	if (v.children_size() < 2) return 0;
	const auto& off = v[1];
	if (!off.has_child() || !off[0].is(tau::shift)) return 0;
	const auto& sh = off[0];
	if (sh.children_size() < 2 || !sh[1].is(tau::num)) return 0;
	return static_cast<size_t>(sh[1].get_num());
}

// Calls f(io_var, first step) on each read under n, n asked at the steps C.
// With stop_at_past, the operands of past operators are not entered.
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

// The deepest lookback read anywhere under n.
template <NodeType node>
size_t deepest_lookback(tref n) {
	size_t k = 0;
	auto f = [&](tref v, size_t) { k = std::max(k, lookback_of<node>(v)); };
	walk<node>(n, step_set::all(), false, f);
	return k;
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
// refused), no A or E, no definition call (its body is not seen here).
template <NodeType node>
bool shiftable(tref s) {
	using tau = tree<node>;
	return !tau::get(s).find_top([](tref x) {
		const auto& t = tau::get(x);
		if (t.is(tau::constraint) || t.is(tau::ref) || t.is(tau::capture)
			|| t.is(tau::wff_A) || t.is(tau::wff_E)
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
template <NodeType node>
bool step_free(tref w) {
	using tau = tree<node>;
	return !tau::get(w).find_top([](tref x) {
		const auto& t = tau::get(x);
		if (t.is(tau::constraint) || t.is(tau::ref) || t.is(tau::capture)
			|| t.is(tau::ba_constant) || is_future_op<node>(t)
			|| is_past_op<node>(t)) return true;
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

// s started as today; pos is the polarity s is read with.
template <NodeType node>
tref start(tref s, start_kind kind, bool top, bool pos, plan<node>& p) {
	using tau = tree<node>;
	const bool is_g = op_is<node>(s, tau::wff_always) || !has_future_op<node>(s);
	const bool is_f = op_is<node>(s, tau::wff_sometimes);
	if (kind == start_kind::always) {
		if (p.K == 0) return s;
		if (p.all_shift) return shift_forward<node>(s, p.K);
		if (is_f) return sometimes_from<node>(s, p.K);
		return always_from<node>(s, p.K, top && !p.finite);
	}
	const size_t k = deepest_lookback<node>(s);
	if (k == 0) return s;
	// a top-level conjunct of its own is delayed alone by the forward
	// shift; inside a disjunction the shift would delay the alternatives
	// together, and on a finite trace it moves the end
	if (kind == start_kind::own && top && !p.finite && !p.no_shift
		&& shiftable<node>(s))
		return shift_forward<node>(s, k);
	if (is_g) return always_from<node>(s, k);
	if (is_f) return sometimes_from<node>(s, k);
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

// One pass over w, read with polarity pos. conj: every operator above w is
// a conjunction once negations are pushed inward; disj: some operator above
// is a disjunction; top: w is reached from the root through `&&` only.
// The first pass (p.rebuild false) collects the always part, the second
// builds the result by position: one subtree may stand at two places (hash
// consing makes them one tref), so statements are not replaced by value.
template <NodeType node>
tref visit(tref w, bool pos, bool disj, bool top, plan<node>& p,
	std::vector<std::pair<tref, bool>>& always_members)
{
	using tau = tree<node>;
	tref o = op_of<node>(w);
	if (!o) return w;
	const auto& ot = tau::get(o);
	if (!has_future_op<node>(w)) {
		// a bare top-level conjunct is an always statement
		if (top) {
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
			// every call is expanded before (rewrite_explicit_time), so a
			// clock a definition holds is seen here (eighth review: reading
			// a call through its definitions missed five such clocks)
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
			top && ot.is(tau::wff_and) && pos, p, always_members);
		if (splits) p.path.pop_back();
		if (n != ch[i]) ch[i] = n, changed = true;
	}
	return changed ? wff_of<node>(ot.get_type(), ch) : w;
}

// fm with the start of each statement written in, or the reason it is not
// rewritten.
// game_route: the specification holds an operator of has_game_route_op.
template <NodeType node>
std::pair<tref, std::string> rewrite_main(tref fm, bool as_valid,
	bool game_route)
{
	using tau = tree<node>;
	plan<node> p;
	p.finite = ltl_finite_semantics();
	std::vector<std::pair<tref, bool>> members;
	const bool pos = !as_valid;
	visit<node>(fm, pos, false, pos, p, members);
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
	if (!p.alternatives.empty()) p.all_shift = false, p.no_shift = true;
	p.all_shift = p.all_shift && !p.finite;
	p.rebuild = true;
	tref r = visit<node>(fm, pos, false, pos, p, members);
	if (!p.refused.empty()) return { fm, p.refused };
	return { guard_past<node>(r), {} };
}

// The main formulas (is_body false) and definition bodies under n.
template <NodeType node>
void formulas_of(tref n, std::vector<std::pair<tref, bool>>& out) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	if (t.is(tau::rec_relation)) {
		if (t.children_size() >= 2 && t[1].is(tau::wff))
			out.push_back({ t.child(1), true });
		return;
	}
	if (t.is(tau::wff)) { out.push_back({ n, false }); return; }
	if (t.is(tau::ba_constant) || t.is(tau::history)
		|| t.is(tau::input_def) || t.is(tau::output_def)
		|| t.is(tau::type_def)) return;
	for (tref c : t.get_children()) formulas_of<node>(c, out);
}

// The symbol named by a `ref` node.
template <NodeType node>
std::string ref_name(tref r) {
	using tau = tree<node>;
	tref s = tau::get(r).find_top(is<node, tau::sym>);
	return s ? tau::get(s).get_string() : std::string();
}

// The signature a `ref` node calls or defines: its name and its number of
// arguments, `g/1`. Definitions are told apart by it: a definition of
// `g(x, z)` does not hide one of `g(y)`.
template <NodeType node>
std::string ref_key(tref r) {
	using tau = tree<node>;
	tref a = tau::get(r).find_top(is<node, tau::ref_args>);
	return ref_name<node>(r) + "/" + std::to_string(
		a ? tau::get(a).children_size() : 0);
}

// Why spec cannot be rewritten as a whole, "" when it can: a definition
// that reads back or holds a past operator (its literals are simplified
// when it is defined, before a call expands it), a call with no definition
// of its name and number of arguments, a `{ }` constant that reads back,
// whose formula is text here, and a future operator under a past one.
template <NodeType node>
std::string refusal_of(tref spec, const trefs& session_defs) {
	using tau = tree<node>;
	std::set<std::string> defined;
	trefs defs = tau::get(spec).select_all(is<node, tau::rec_relation>);
	defs.insert(defs.end(), session_defs.begin(), session_defs.end());
	for (tref d : defs) {
		const auto& t = tau::get(d);
		if (t.children_size() < 2) continue;
		if (deepest_lookback<node>(t.child(1)) > 0)
			return "a definition that reads back, "
				+ ref_name<node>(t.child(0));
		if (has_past_op<node>(t.child(1)))
			return "a definition with a past operator, "
				+ ref_name<node>(t.child(0));
		defined.insert(ref_key<node>(t.child(0)));
	}
	trefs refs = tau::get(spec).select_all(is<node, tau::ref>);
	for (tref d : session_defs) {
		trefs more = tau::get(d).select_all(is<node, tau::ref>);
		refs.insert(refs.end(), more.begin(), more.end());
	}
	for (tref r : refs)
		if (!defined.contains(ref_key<node>(r)))
			return "a call that cannot be expanded, "
				+ early_time_str<node>(r) + ": no definition of "
				+ ref_name<node>(r) + " with its number of arguments";
	for (tref x : tau::get(spec).select_all([](tref y) {
		return is_past_op<node>(tree<node>::get(y)); }))
		if (has_future_op<node>(x))
			return "a statement under a past operator";
	static const std::regex lag(R"(\[\s*[A-Za-z_]\w*\s*-\s*[0-9])");
	for (tref c : tau::get(spec).select_all(is<node, tau::ba_constant>))
		if (std::regex_search(tau::get(c).to_str(), lag))
			return "a { } constant that reads back";
	return {};
}

// The definitions of session_defs that spec may call, directly or through
// another of them. Only calls count, not the heads of definitions (fourth
// review: a stored g(y) that reads back refused `explicit g(x, z) := x = z.
// T`, which calls nothing). A call can match every stored head with its name
// and its number of arguments: which one depends on offsets and argument
// patterns (`g[0](y)`, `h(0)`), and a definition of the specification does
// not hide a stored one of another head; that match is not decided here,
// so every such candidate is inspected.
template <NodeType node>
trefs called_session_defs(tref spec, const trefs& session_defs) {
	using tau = tree<node>;
	trefs out;
	std::set<std::string> seen;
	trefs todo;
	std::vector<std::pair<tref, bool>> fms;
	formulas_of<node>(spec, fms);
	for (const auto& [fm, body] : fms) {
		trefs calls = tau::get(fm).select_all(is<node, tau::ref>);
		todo.insert(todo.end(), calls.begin(), calls.end());
	}
	// formulas_of keeps only the bodies that are formulas: a term-valued
	// body `f(x) := h(x)` calls h too (fifth review); its head is no call
	for (tref d : tau::get(spec).select_all(is<node, tau::rec_relation>)) {
		const auto& t = tau::get(d);
		if (t.children_size() < 2 || t[1].is(tau::wff)) continue;
		trefs calls = tau::get(t.child(1)).select_all(is<node, tau::ref>);
		todo.insert(todo.end(), calls.begin(), calls.end());
	}
	while (!todo.empty()) {
		const std::string key = ref_key<node>(todo.back());
		todo.pop_back();
		if (!seen.insert(key).second) continue;
		for (tref d : session_defs) {
			const auto& t = tau::get(d);
			if (!t.is(tau::rec_relation) || t.children_size() < 2
				|| ref_key<node>(t.child(0)) != key) continue;
			out.push_back(d);
			trefs more = tau::get(t.child(1)).select_all(is<node, tau::ref>);
			todo.insert(todo.end(), more.begin(), more.end());
		}
	}
	return out;
}


// ── calls expanded ────────────────────────────────────────────────────────

// The child of n of type nt, or nullptr.
template <NodeType node>
tref child_of_type(tref n, size_t nt) {
	for (tref c : tree<node>::get(n).get_children())
		if (tree<node>::get(c).is(nt)) return c;
	return nullptr;
}

// The calls in n: each formula or term that is a call (`h(x)` as a wff
// or a bf), outermost first.
template <NodeType node>
trefs calls_in(tref n) {
	using tau = tree<node>;
	return tau::get(n).select_top([](tref x) {
		const auto& t = tau::get(x);
		return (t.is(tau::wff) && t.child_is(tau::wff_ref))
			|| (t.is(tau::bf) && t.child_is(tau::bf_ref));
	});
}

// The rules of the definitions defs, in their order, as get_rec_relations
// builds them: the head and the body of each.
template <NodeType node>
rewriter::rules rules_of(const trefs& defs) {
	using tau = tree<node>;
	rewriter::rules rs;
	for (tref d : defs) {
		const auto& t = tau::get(d);
		if (!t.is(tau::rec_relation) || t.children_size() < 2) continue;
		rs.emplace_back(tau::geth(t.child(0)), tau::geth(t.child(1)));
	}
	return rs;
}

// Whether one of the rules defines a recurrence (`h[n](x) := ...`).
template <NodeType node>
bool has_recurrence(const rewriter::rules& rs) {
	using tau = tree<node>;
	for (const auto& [h, b] : rs)
		if (tref hr = tau::get(h->get()).find_top(is<node, tau::ref>);
			hr && tau::get(hr).find_top(is<node, tau::offsets>))
				return true;
	return false;
}

// fm with every call expanded by Tau's own expansion (nso_rr_apply), as
// sat, run and the other commands expand it. A recurrence steps its index
// down through the construction hook of `shift` (`h[n-1]` at n = 1 is
// `h[0]`, and no rule applies below 0): without the hooks its expansion
// never ends. So the hooks are on where the rules define one, and off
// elsewhere, which keeps the literals as written.
template <NodeType node>
result<tref> expanded(const rewriter::rules& rs, tref fm) {
	use_hooks_guard<node> hooks(has_recurrence<node>(rs));
	return nso_rr_apply<node>(rr<node>(rs, tree<node>::geth(fm)));
}

// The main formula of spec (a spec or a formula), or nullptr.
template <NodeType node>
tref main_formula_of(tref spec) {
	using tau = tree<node>;
	if (!spec) return nullptr;
	if (tau::get(spec).is(tau::wff)) return spec;
	tref m = tau::get(spec).find_top(is<node, tau::main>);
	return m && tau::get(m).first() && tau::get(tau::get(m).first())
		.is(tau::wff) ? tau::get(m).first() : nullptr;
}

// The parts the parse prepares before a formula is decided: nested always
// statements apart, bare conjuncts in always, and forward reads lowered
// clause by clause (tau_tree_from_parser, api::get_spec).
template <NodeType node>
result<tref> lowered(tref x) {
	x = unnest_nested_always<node>(x);
	x = scope_bare_clauses<node>(x);
	return shift_forward_references<node>(x);
}

// The reads back in n, `o1[t-1]` each, as many times as they occur.
template <NodeType node>
std::multiset<std::string> lookbacks_of(tref n) {
	using tau = tree<node>;
	std::multiset<std::string> out;
	for (tref v : tau::get(n).select_all(is<node, tau::io_var>)) {
		const auto& t = tau::get(v);
		if (t.children_size() < 2 || !t[1].has_child()
			|| !t[1][0].is(tau::shift)) continue;
		std::string s = t.to_str();
		if (auto at = s.find(':'); at != std::string::npos) s.erase(at);
		out.insert(s);
	}
	return out;
}

// The names of the free term variables of n (`x` in `x = 0`, a variable as
// a term): no stream, no time variable, and no variable a quantifier binds
// anywhere in n.
template <NodeType node>
std::set<std::string> free_variables_of(tref n) {
	using tau = tree<node>;
	std::set<std::string> bound, out;
	for (tref q : tau::get(n).select_all([](tref x) {
		const auto& t = tau::get(x);
		return t.is(tau::wff_ex) || t.is(tau::wff_all); }))
		for (tref v : tau::get(q).get_children())
			if (tau::get(v).is(tau::variable) && tau::get(v).has_child())
				bound.insert(tau::get(tau::get(v).first()).get_string());
	for (tref b : tau::get(n).select_all(is<node, tau::bf>)) {
		const auto& t = tau::get(b);
		if (!t.has_child() || !t[0].is(tau::variable)
			|| !t[0].has_child() || !t[0][0].is(tau::var_name)) continue;
		if (!bound.contains(t[0][0].get_string()))
			out.insert(t[0][0].get_string());
	}
	return out;
}

// The main formula fm of spec (as written) with every call expanded, or why
// it is not: by Tau's own expansion, with the definitions of spec and the
// stored ones it calls (used). today is spec as the engine reads it (types
// inferred, forward reads lowered), and today_defs the stored definitions
// it calls. Refused, naming the call:
// - a call that cannot be expanded to a closed formula: an indexed family
//   called without a fixed index (its fixed point), an expansion that fails
//   or leaves a call, or one that leaves a parameter of a definition free
//   (`p(x:sbf) := x = 0` does not match the call `p(o1[t])`, and its body
//   came in with x);
// - a call in a clause that reads forward: today the clause is lowered
//   before the call is expanded, so the body of the definition is not
//   delayed with it; refused when lowering the expansion differs from
//   expanding the lowered formula (eighth review: `h(x) := [t < 0] &&
//   o2[t] = x. (F h(0)) || (F ([t < 0] && o1[t+1] = 0))` and four more);
// - a call whose expansion reads other streams today than the printed
//   expansion does: the engine simplifies a definition when it is defined
//   (`h(x) := x = x` is `h(x) := T`) and a call when it is expanded, and a
//   read it drops there no longer delays its statement.
template <NodeType node>
std::pair<tref, std::string> expand_main(tref spec, tref fm,
	const trefs& used, tref today, const trefs& today_defs)
{
	using tau = tree<node>;
	const trefs calls = calls_in<node>(fm);
	if (calls.empty()) return { fm, {} };
	auto refuse = [](tref c, const std::string& why)
		-> std::pair<tref, std::string>
	{
		return { nullptr, "a call that cannot be expanded, "
			+ early_time_str<node>(c) + ": " + why };
	};
	auto differs = [](tref c, const std::string& why)
		-> std::pair<tref, std::string>
	{
		return { nullptr, "a call whose expansion the engine does not "
			"decide today, " + early_time_str<node>(c) + ": " + why };
	};
	trefs defs = tau::get(spec).select_all(is<node, tau::rec_relation>);
	defs.insert(defs.end(), used.begin(), used.end());
	const rewriter::rules rs = rules_of<node>(defs);
	// a call of a family defined with an index (`g[n](x) := ...`) that
	// gives no fixed index: its fixed point, an unbounded expansion
	for (tref c : tau::get(fm).select_all(is<node, tau::ref>)) {
		tref offs = child_of_type<node>(c, tau::offsets);
		bool fixed = true;
		if (offs) for (tref o : tau::get(offs).get_children())
			fixed = fixed && tau::get(o).has_child()
				&& tau::get(o)[0].is(tau::integer);
		bool indexed = false;
		for (const auto& [h, b] : rs)
			if (tref hr = tau::get(h->get()).find_top(is<node, tau::ref>);
				hr && child_of_type<node>(hr, tau::offsets)
				&& ref_key<node>(hr) == ref_key<node>(c)) indexed = true;
		if (!fixed || (!offs && indexed))
			return refuse(c, "a recurrence called without a fixed index");
	}
	auto e = expanded<node>(rs, fm);
	if (!e.has_value()) {
		for (tref c : calls)
			if (!expanded<node>(rs, c).has_value())
				return refuse(c, "Tau's expansion of it fails");
		return refuse(calls.front(), "Tau's expansion of the formula fails");
	}
	tref out = e.value();
	if (tref left = tau::get(out).find_top(is<node, tau::ref>))
		return refuse(left, "its expansion leaves a call");
	// a parameter the expansion did not replace (its definition expects
	// another type than the call gives, say) stays free in the result
	{
		const auto before = free_variables_of<node>(fm);
		for (const auto& v : free_variables_of<node>(out))
			if (!before.contains(v))
				return refuse(calls.front(), "its expansion leaves the "
					"variable " + v + " of a definition free");
	}
	// The parse lowers the forward reads before the engine expands a call
	// (tau_tree_from_parser): the lowered formula expanded is what the
	// engine decides, the expansion lowered is what it decides for the
	// printed expansion.
	auto low = lowered<node>(spec);
	tref lm = low.has_value() ? main_formula_of<node>(low.value()) : nullptr;
	if (!lm) return refuse(calls.front(), "its formula cannot be lowered "
		"as the engine lowers it");
	trefs ldefs = tau::get(low.value()).select_all(
		is<node, tau::rec_relation>);
	ldefs.insert(ldefs.end(), used.begin(), used.end());
	const rewriter::rules lrs = rules_of<node>(ldefs);
	auto fwd = [](tref x) {
		return tau::get(x).find_top(is<node, tau::fwd_shift>) != nullptr;
	};
	if (fwd(spec) || fwd(out)) {
		auto later = lowered<node>(out);
		auto first = expanded<node>(lrs, lm);
		if (!later.has_value() || !first.has_value()
			|| first.value() != later.value())
			return differs(calls.front(), "it stands in a clause that "
				"reads forward, and the engine delays the clause before "
				"it expands the call, the body of the definition not");
	}
	// The engine simplifies a definition when it is defined (`h(x) := x =
	// x` is `h(x) := T`) and a call when it expands it, and a read back it
	// drops there no longer delays the start of its statement; the printed
	// expansion keeps the read. So each call expands to the same reads
	// back today (the engine's own tree, simplified) as here.
	tref tm = main_formula_of<node>(today);
	if (!tm) return refuse(calls.front(), "the specification as the "
		"engine reads it has no main formula");
	trefs tdefs = tau::get(today).select_all(is<node, tau::rec_relation>);
	tdefs.insert(tdefs.end(), today_defs.begin(), today_defs.end());
	std::multiset<std::string> now, here;
	bool failed = false;
	{
		use_hooks_guard<node> hooks_on(true);
		rewriter::rules trs;
		for (const auto& [h, b] : rules_of<node>(tdefs))
			trs.emplace_back(tau::geth(tau::reget(h->get())),
				tau::geth(tau::reget(b->get())));
		for (tref c : calls_in<node>(tau::reget(tm))) {
			auto x = nso_rr_apply<node>(rr<node>(trs, tau::geth(c)));
			if (!x.has_value()) { failed = true; break; }
			now.merge(lookbacks_of<node>(x.value()));
		}
	}
	if (failed) return refuse(calls.front(), "the engine cannot expand it");
	for (tref c : calls_in<node>(lm)) {
		auto x = expanded<node>(lrs, c);
		if (!x.has_value()) return refuse(c, "Tau's expansion of it fails");
		here.merge(lookbacks_of<node>(x.value()));
	}
	if (now != here)
		return differs(calls.front(), "the engine simplifies the "
			"definition or the call, and a read back it drops no longer "
			"delays its statement");
	return { out, {} };
}


// spec without its definitions (rec_relation): they are expanded at their
// calls. Stream and type definitions stay.
template <NodeType node>
tref without_definitions(tref root) {
	using tau = tree<node>;
	tref spec = tau::get(root).is(tau::spec) ? root
		: tau::get(root).find_top(is<node, tau::spec>);
	if (!spec) return root;
	const auto& t = tau::get(spec);
	trefs ch;
	bool changed = false;
	for (tref c : t.get_children()) {
		if (!tau::get(c).is(tau::definitions)) { ch.push_back(c); continue; }
		trefs keep;
		for (tref d : tau::get(c).get_children())
			if (!tau::get(d).is(tau::rec_relation)) keep.push_back(d);
		if (keep.size() == tau::get(c).children_size()) {
			ch.push_back(c);
			continue;
		}
		changed = true;
		if (!keep.empty()) ch.push_back(tau::get(tau::definitions, keep));
	}
	if (!changed) return root;
	tref out = tau::get(tau::spec, ch);
	return spec == root ? out : rewriter::replace<node>(root, spec, out);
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

template <NodeType node>
std::vector<early_time_read> early_time_uncovered_reads(tref spec) {
	using namespace early_time_detail;
	std::vector<early_time_read> out;
	if (!spec) return out;
	std::vector<std::pair<tref, bool>> fms;
	formulas_of<node>(spec, fms);
	for (const auto& [fm, body] : fms) {
		trefs cs;
		conjuncts<node>(fm, cs);
		for (size_t i = 0; i < cs.size(); ++i) {
			// the other top-level conjuncts guard this one
			step_set C = step_set::all();
			for (size_t j = 0; j < cs.size(); ++j) if (j != i)
				C = intersect(C, true_steps<node>(cs[j]));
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

template <NodeType node>
result<tref> rewrite_explicit_time(tref spec, bool as_valid,
	const trefs& session_defs, tref today)
{
	using tau = tree<node>;
	using namespace early_time_detail;
	result<tref> r;
	if (!spec) return r.with_value(spec);
	auto refused = [&r](const std::string& why) {
		return r.with_error(code::unsupported_operation,
			"not rewritten: " + why);
	};
	const trefs used = called_session_defs<node>(spec, session_defs);
	bool calls = false;
	{
		std::vector<std::pair<tref, bool>> fms;
		formulas_of<node>(spec, fms);
		for (const auto& [fm, body] : fms)
			calls = calls || (!body && !calls_in<node>(fm).empty());
	}
	// the specification as the engine reads it; a caller without it (a
	// unit test) gets it parsed from the text, with the stored definitions
	// the specification calls written before it
	trefs today_defs = used;
	if (calls && !today) {
		std::string text;
		for (tref d : used) text += tau::get(d).to_str() + " ";
		text += early_time_str<node>(spec);
		auto parsed = tau::get(text);
		if (!parsed.has_value()) return refused("a call, and the "
			"specification as the engine reads it cannot be built");
		today = parsed.value();
		today_defs = {};
	}
	use_hooks_guard<node> hooks_off(false);
	// bound variables numbered apart, as the engine numbers them, so that
	// an expanded body binds none of the names its arguments use
	if (calls) spec = canonize_quantifier_ids<node>(spec);
	if (auto why = refusal_of<node>(spec, used); !why.empty())
		return refused(why);
	std::vector<std::pair<tref, bool>> fms;
	formulas_of<node>(spec, fms);
	subtree_map<node, tref> m;
	for (const auto& [fm, body] : fms) {
		if (body) continue;
		// every call expanded (eighth review): the analysis below reads
		// the formula the engine decides, with the clocks and the reads
		// of the definitions in it
		auto [e, why] = expand_main<node>(spec, fm, used, today,
			today_defs);
		if (!why.empty()) return refused(why);
		auto [n, why2] = rewrite_main<node>(e, as_valid,
			has_game_route_op<node>(e));
		if (!why2.empty()) return refused(why2);
		if (n != fm) m[fm] = n;
	}
	tref out = m.empty() ? spec : rewriter::replace<node>(spec, m);
	// the definitions are expanded at their calls: the result is the
	// expanded formula alone
	out = without_definitions<node>(out);
	if (tref left = tau::get(out).find_top(is<node, tau::ref>))
		return refused("a call that cannot be expanded, "
			+ early_time_str<node>(left) + ": it stands outside a formula");
	if (auto left = early_time_uncovered_reads<node>(out); !left.empty())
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
