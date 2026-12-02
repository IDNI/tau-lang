// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include <algorithm>
#include <sstream>

#include "early_time.h"

namespace idni::tau_lang {

namespace early_time_detail {

inline size_t at_least(size_t a, size_t b) { return a > b ? a : b; }
inline size_t at_most(size_t a, size_t b) { return a < b ? a : b; }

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

// The bound a constraint `[a rel b]` gives when it holds or fails.
template <NodeType node>
size_t constraint_bound(tref constraint, bool holds) {
	using tau = tree<node>;
	const auto& c = tau::get(tau::get(constraint).first());
	if (c.children_size() != 2) return 0;
	const bool num_first = c[0].is(tau::num);
	const auto& numt = num_first ? c[0] : c[1];
	if (!numt.is(tau::num)) return 0;
	const size_t n = static_cast<size_t>(numt.get_num());
	enum rel { ge, gt, eq, ne, lt, le } r;
	if (c.is(tau::ctn_gteq)) r = ge;
	else if (c.is(tau::ctn_gt)) r = gt;
	else if (c.is(tau::ctn_eq)) r = eq;
	else if (c.is(tau::ctn_neq)) r = ne;
	else if (c.is(tau::ctn_lt)) r = lt;
	else if (c.is(tau::ctn_lteq)) r = le;
	else return 0;
	// `[n >= t]` is `[t <= n]`
	if (num_first) r = r == ge ? le : r == le ? ge : r == gt ? lt
		: r == lt ? gt : r;
	// a failed constraint is its complement
	if (!holds) r = r == ge ? lt : r == lt ? ge : r == gt ? le
		: r == le ? gt : r == eq ? ne : eq;
	switch (r) {
	case ge: case eq: return n;
	case gt: return n == early_time_never ? n : n + 1;
	case lt: return n == 0 ? early_time_never : 0;
	case ne: return n == 0 ? 1 : 0;
	case le: return 0;
	}
	return 0;
}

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

// Calls f(io_var, bound) on each read under n, n asked with bound L. With
// stop_at_past, the operands of past operators are not entered.
template <NodeType node, typename F>
void walk(tref n, size_t L, bool stop_at_past, F& f) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	if (t.is(tau::io_var)) { f(n, L); return; }
	if (t.is(tau::ba_constant) || t.is(tau::history)
		|| t.is(tau::constraint)) return;
	if (t.is(tau::wff)) {
		tref o = op_of<node>(n);
		if (!o) return;
		const auto& ot = tau::get(o);
		auto go = [&](size_t i, size_t l) {
			if (i < ot.children_size())
				walk<node>(ot.child(i), l, stop_at_past, f);
		};
		auto gb = [&](size_t i, bool h) {
			return i < ot.children_size()
				? early_time_guard_bound<node>(ot.child(i), h) : 0;
		};
		if (is_past_op<node>(ot)) {
			if (stop_at_past) return;
			for (size_t i = 0; i < ot.children_size(); ++i) go(i, 0);
		} else if (ot.is(tau::wff_and)) {
			go(0, at_least(L, gb(1, true)));
			go(1, at_least(L, gb(0, true)));
		} else if (ot.is(tau::wff_or)) {
			go(0, at_least(L, gb(1, false)));
			go(1, at_least(L, gb(0, false)));
		} else if (ot.is(tau::wff_imply)) {
			go(0, at_least(L, gb(1, false)));
			go(1, at_least(L, gb(0, true)));
		} else if (ot.is(tau::wff_rimply)) {
			// `phi <- guard`
			go(0, at_least(L, gb(1, true)));
			go(1, at_least(L, gb(0, false)));
		} else if (ot.is(tau::wff_conditional)) {
			go(0, L);
			go(1, at_least(L, gb(0, true)));
			go(2, at_least(L, gb(0, false)));
		} else for (size_t i = 0; i < ot.children_size(); ++i) go(i, L);
		return;
	}
	for (tref c : t.get_children()) walk<node>(c, L, stop_at_past, f);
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
	auto f = [&](tref v, size_t) { k = at_least(k, lookback_of<node>(v)); };
	walk<node>(n, 0, false, f);
	return k;
}

// The deepest lookback of the reads under w that a bound L leaves
// uncovered (0 when none); with stop_at_past, not under past operators.
template <NodeType node>
size_t deepest_uncovered(tref w, size_t L, bool stop_at_past) {
	size_t k = 0;
	auto f = [&](tref v, size_t l) {
		const size_t lb = lookback_of<node>(v);
		if (lb > l) k = at_least(k, lb);
	};
	walk<node>(w, L, stop_at_past, f);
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

template <NodeType node>
tref guard_remaining(tref w, size_t L, bool universal);

// w with each past operator in it given guards of its own
// (guard_remaining from 0).
template <NodeType node>
tref guard_past(tref w) {
	using tau = tree<node>;
	tref o = op_of<node>(w);
	if (!o) return w;
	const auto& ot = tau::get(o);
	if (is_past_op<node>(ot)) return guard_remaining<node>(w, 0, true);
	if (!tau::get(w).find_top([](tref x) {
		return is_past_op<node>(tree<node>::get(x)); })) return w;
	trefs ch = ot.get_children();
	bool changed = false;
	for (size_t i = 0; i < ch.size(); ++i) {
		if (!tau::get(ch[i]).is(tau::wff)) continue;
		tref n = guard_past<node>(ch[i]);
		if (n != ch[i]) ch[i] = n, changed = true;
	}
	return changed ? wff_of<node>(ot.get_type(), ch) : w;
}

// w with a guard of its own on each read it leaves uncovered from L, as
// low as the past operators require: `g -> w` where w is asked at every
// step of its operator (universal: the left of S, the right of T, the top
// of a statement), `g && w` where at some step (the right of S, the left
// of T). Today a past operator asks its operand only from the operand's
// deepest lookback on, which is what these guards spell out: `H` is
// `!(T S !w)`, so `H w` becomes `H ([t > k-1] -> w)`, and `O w`,
// `T S w`, becomes `O ([t > k-1] && w)`.
template <NodeType node>
tref guard_remaining(tref w, size_t L, bool universal) {
	using tau = tree<node>;
	if (deepest_uncovered<node>(w, L, false) == 0) return w;
	tref o = op_of<node>(w);
	if (!o) return w;
	const auto& ot = tau::get(o);
	if (is_past_op<node>(ot)) {
		trefs ch = ot.get_children();
		for (size_t i = 0; i < ch.size(); ++i) {
			if (!tau::get(ch[i]).is(tau::wff)) continue;
			// S: left universal, right existential; T: the dual;
			// H universal, O existential
			const bool u = ot.is(tau::wff_since) ? i == 0
				: ot.is(tau::wff_trigger) ? i == 1
				: ot.is(tau::wff_historically);
			ch[i] = guard_remaining<node>(ch[i], 0, u);
		}
		return wff_of<node>(ot.get_type(), ch);
	}
	tref w2 = guard_past<node>(w);
	const size_t k = deepest_uncovered<node>(w2, L, true);
	if (k == 0) return w2;
	tref gd = guard<node>(time_var<node>(w2), k);
	return universal ? imply_guard<node>(gd, w2)
		: wff_of<node>(tau::wff_and, { gd, w2 });
}

// One statement of a main formula and the step it starts at today.
template <NodeType node>
struct member {
	tref stmt;
	bool always;  // part of the always part
	bool simple;  // a top-level bare conjunct or `G B`, B temporal-free
};

template <NodeType node>
bool has_future_op(tref n) {
	return tree<node>::get(n).find_top([](tref x) {
		return is_future_op<node>(tree<node>::get(x)); }) != nullptr;
}

// The top-most statements under the Boolean structure of w, read with
// the polarity `positive`: a `G` read positively and an `F` read
// negatively belong to the always part (README "Lookback initialization":
// `valid` reads a clause under a negation with its own warm-up), any other
// statement starts at its own lookback. The two sides of `<->` and `^^`
// are read positively (both polarities hold there; not classified).
template <NodeType node>
void statements_under(tref w, std::vector<member<node>>& out, bool positive) {
	using tau = tree<node>;
	tref o = op_of<node>(w);
	if (!o) return;
	const auto& ot = tau::get(o);
	if (is_future_op<node>(ot)) {
		const bool always = positive ? ot.is(tau::wff_always)
			: ot.is(tau::wff_sometimes);
		out.push_back({ w, always, false });
		return;
	}
	for (size_t i = 0; i < ot.children_size(); ++i) {
		tref c = ot.child(i);
		if (!tau::get(c).is(tau::wff)) continue;
		bool p = positive;
		if (ot.is(tau::wff_neg) || (ot.is(tau::wff_imply) && i == 0)
			|| (ot.is(tau::wff_rimply) && i == 1)) p = !positive;
		statements_under<node>(c, out, p);
	}
}

template <NodeType node>
std::vector<member<node>> members_of(tref fm) {
	using tau = tree<node>;
	std::vector<member<node>> ms;
	trefs cs;
	conjuncts<node>(fm, cs);
	for (tref c : cs) {
		tref o = op_of<node>(c);
		if (!has_future_op<node>(c)) ms.push_back({ c, true, true });
		else if (o && tau::get(o).is(tau::wff_always))
			ms.push_back({ c, true,
				!has_future_op<node>(tau::get(o).first()) });
		else statements_under<node>(c, ms, true);
	}
	return ms;
}

// The body a statement asks at each step: B of `G B`, the bare conjunct.
template <NodeType node>
tref always_body(tref s) {
	using tau = tree<node>;
	return op_is<node>(s, tau::wff_always) ? tau::get(op_of<node>(s)).first()
		: s;
}

// `G B` (or the bare B) asked from step k on: `G ([t > k-1] -> B)`; kept
// when B already holds before k.
template <NodeType node>
tref always_from(tref s, size_t k) {
	using tau = tree<node>;
	tref b = always_body<node>(s);
	if (early_time_guard_bound<node>(b, false) >= k) return s;
	return wff_of<node>(tau::wff_always,
		{ imply_guard<node>(guard<node>(time_var<node>(s), k), b) });
}

// `F B` asked from step k on: `F ([t > k-1] && B)`; kept when B holds only
// from k on.
template <NodeType node>
tref sometimes_from(tref s, size_t k) {
	using tau = tree<node>;
	tref b = tau::get(op_of<node>(s)).first();
	if (early_time_guard_bound<node>(b, true) >= k) return s;
	return wff_of<node>(tau::wff_sometimes, { wff_of<node>(tau::wff_and,
		{ guard<node>(time_var<node>(s), k), b }) });
}

// s, a member of the always part, started at K.
template <NodeType node>
tref start_always(tref s, size_t K, bool shift) {
	using tau = tree<node>;
	if (K == 0) return s;
	if (shift) return shift_forward<node>(s, K);
	if (op_is<node>(s, tau::wff_sometimes)) return sometimes_from<node>(s, K);
	return always_from<node>(s, K);
}

// s, a statement of its own, started at its deepest lookback.
template <NodeType node>
tref start_other(tref s) {
	using tau = tree<node>;
	const size_t k = deepest_lookback<node>(s);
	if (k == 0) return s;
	if (shiftable<node>(s)) return shift_forward<node>(s, k);
	if (op_is<node>(s, tau::wff_sometimes)) return sometimes_from<node>(s, k);
	if (op_is<node>(s, tau::wff_always)) return always_from<node>(s, k);
	return wff_of<node>(tau::wff_sometimes, { wff_of<node>(tau::wff_and,
		{ ctn<node>(tau::ctn_eq, time_var<node>(s), k), s }) });
}

// w rebuilt with each statement started as today, by position: one
// subtree may stand at two places with two polarities (hash-consing makes
// them one tref), so the statements are not replaced by value. top: w is a
// top-level conjunct or a conjunction of them.
template <NodeType node>
tref start_statements(tref w, bool top, bool positive, size_t K,
	bool all_shift)
{
	using tau = tree<node>;
	tref o = op_of<node>(w);
	if (!o) return w;
	const auto& ot = tau::get(o);
	if (top && !ot.is(tau::wff_and) && !has_future_op<node>(w))
		return start_always<node>(w, K, all_shift);
	if (is_future_op<node>(ot)) {
		const bool always = positive ? ot.is(tau::wff_always)
			: ot.is(tau::wff_sometimes);
		return always ? start_always<node>(w, K, all_shift)
			: start_other<node>(w);
	}
	trefs ch = ot.get_children();
	bool changed = false;
	for (size_t i = 0; i < ch.size(); ++i) {
		if (!tau::get(ch[i]).is(tau::wff)) continue;
		bool p = positive;
		if (ot.is(tau::wff_neg) || (ot.is(tau::wff_imply) && i == 0)
			|| (ot.is(tau::wff_rimply) && i == 1)) p = !positive;
		tref n = start_statements<node>(ch[i], top && ot.is(tau::wff_and),
			p, K, all_shift);
		if (n != ch[i]) ch[i] = n, changed = true;
	}
	return changed ? wff_of<node>(ot.get_type(), ch) : w;
}

template <NodeType node>
tref rewrite_main(tref fm, bool as_valid) {
	auto ms = as_valid ? std::vector<member<node>>{} : members_of<node>(fm);
	if (as_valid) statements_under<node>(fm, ms, false);
	size_t K = 0;
	bool all_shift = true;
	for (const auto& m : ms) if (m.always) {
		K = at_least(K, deepest_lookback<node>(m.stmt));
		all_shift = all_shift && m.simple && shiftable<node>(m.stmt);
	}
	tref r = start_statements<node>(fm, !as_valid, !as_valid, K, all_shift);
	return guard_remaining<node>(r, 0, true);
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

} // namespace early_time_detail

template <NodeType node>
size_t early_time_guard_bound(tref fm, bool holds) {
	using tau = tree<node>;
	using namespace early_time_detail;
	tref o = op_of<node>(fm);
	if (!o) return 0;
	const auto& t = tau::get(o);
	auto b = [&](size_t i, bool h) {
		return i < t.children_size()
			? early_time_guard_bound<node>(t.child(i), h) : 0;
	};
	if (t.is(tau::constraint)) return constraint_bound<node>(o, holds);
	if (t.is(tau::wff_neg)) return b(0, !holds);
	if (t.is(tau::wff_and)) return holds ? at_least(b(0, true), b(1, true))
		: at_most(b(0, false), b(1, false));
	if (t.is(tau::wff_or)) return holds ? at_most(b(0, true), b(1, true))
		: at_least(b(0, false), b(1, false));
	// a -> b is !a || b; b <- a the same with the sides swapped
	if (t.is(tau::wff_imply) || t.is(tau::wff_rimply)) {
		const size_t a = t.is(tau::wff_imply) ? 0 : 1, c = 1 - a;
		return holds ? at_most(b(a, false), b(c, true))
			: at_least(b(a, true), b(c, false));
	}
	if (t.is(tau::wff_equiv) || t.is(tau::wff_xor)) {
		const bool same = t.is(tau::wff_equiv) == holds;
		return same ? at_most(at_least(b(0, true), b(1, true)),
				at_least(b(0, false), b(1, false)))
			: at_most(at_least(b(0, true), b(1, false)),
				at_least(b(0, false), b(1, true)));
	}
	if (t.is(tau::wff_conditional))
		return at_most(at_least(b(0, true), b(1, holds)),
			at_least(b(0, false), b(2, holds)));
	if (t.is(tau::wff_t)) return holds ? 0 : early_time_never;
	if (t.is(tau::wff_f)) return holds ? early_time_never : 0;
	// the bound does not depend on the quantified variable
	if ((t.is(tau::wff_all) || t.is(tau::wff_ex)) && t.children_size())
		return b(t.children_size() - 1, holds);
	return 0;
}

template <NodeType node>
std::string early_time_str(tref n) {
	// a tree as written carries no inferred type: its constants print
	// as `{ c }:untyped:T`
	std::string s = tree<node>::get(n).to_str();
	static const std::string u = ":untyped";
	for (size_t at; (at = s.find(u)) != std::string::npos; ) s.erase(at, u.size());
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
			size_t L = 0;
			for (size_t j = 0; j < cs.size(); ++j) if (j != i)
				L = at_least(L, early_time_guard_bound<node>(
					cs[j], true));
			tref st = cs[i];
			auto f = [&](tref v, size_t l) {
				const size_t k = lookback_of<node>(v);
				if (k > l) out.push_back({ v, st, k, l });
			};
			walk<node>(st, L, false, f);
		}
	}
	return out;
}

template <NodeType node>
result<tref> rewrite_explicit_time(tref spec, bool as_valid) {
	using namespace early_time_detail;
	result<tref> r;
	if (!spec) return r.with_value(spec);
	use_hooks_guard<node> hooks_off(false);
	std::vector<std::pair<tref, bool>> fms;
	formulas_of<node>(spec, fms);
	subtree_map<node, tref> m;
	for (const auto& [fm, body] : fms) {
		tref n = body ? guard_remaining<node>(fm, 0, true)
			: rewrite_main<node>(fm, as_valid);
		if (n != fm) m[fm] = n;
	}
	tref out = m.empty() ? spec : rewriter::replace<node>(spec, m);
	if (auto left = early_time_uncovered_reads<node>(out); !left.empty())
		return r.with_error(code::internal_error,
			"the rewrite_explicit_time left a read uncovered",
			{{ label::value, early_time_read_str<node>(
				left.front().read) + " in " + TAU_TO_STR(out) }});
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
	guarded = guard_remaining<node>(guarded, 0, true);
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
