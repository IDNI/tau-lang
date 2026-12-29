// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file qlt_qe.tmpl.h
 * @brief Quantifier elimination for qlt, the dense linear order over rationals.
 *
 * Included from qlt_descriptor.tmpl.h and nowhere else, so it instantiates only
 * when qlt is in the pack -- which is why the interval computation needs no
 * "is qlt in the pack" guard of its own.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__QLT__QLT_QE_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__QLT__QLT_QE_TMPL_H__

#include <algorithm>
#include <functional>
#include <set>
#include <unordered_map>

#include "boolean_algebras/qlt/qlt.h"
#include "global_limits.h"
#include "tau_tree.h"

namespace idni::tau_lang {

// A point can be below, equal to or above another point. Each comparison
// allows a subset of those positions. With no constraints all three remain.
struct qlt_relation {
	bool below = true, equal = true, above = true;
};

template<NodeType node>
static std::optional<qlt_relation> qlt_relation_of(size_t op) {
	using tau = tree<node>;
	switch (qlt_positive_op<node>(op)) {
		case tau::bf_lt:   return qlt_relation{ true,  false, false };
		case tau::bf_lteq: return qlt_relation{ true,  true,  false };
		case tau::bf_eq:   return qlt_relation{ false, true,  false };
		case tau::bf_neq:  return qlt_relation{ true,  false, true  };
		case tau::bf_gteq: return qlt_relation{ false, true,  true  };
		case tau::bf_gt:   return qlt_relation{ false, false, true  };
		default: return std::nullopt;
	}
}

// The solver numbers the two sides in their written order. Elimination
// asks for var on the left, so every bound on it reads the same way.
struct qlt_atom {
	qlt_relation allows;
	tref lhs, rhs;

	bool is_eq() const { return !allows.below && !allows.above; }
	bool is_neq() const { return allows.below && allows.above; }
};

template<NodeType node>
static bool qlt_bare_var(tref side, tref var) {
	using tau = tree<node>;
	const auto& t = tau::get(side);
	return t.is(tau::bf) && t.has_child() && tau::get(t.first()) == tau::get(var);
}

template<NodeType node>
static std::optional<qlt_atom> qlt_read_atom(tref n, tref var = nullptr) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	if (!t.is(tau::wff) || !t.has_child()) return std::nullopt;
	const bool neg = t[0].is(tau::wff_neg);
	const auto& fm = neg ? tau::get(t[0].first()) : t;
	if (!fm.is(tau::wff) || !fm.has_child()) return std::nullopt;
	const auto& c = fm[0];
	auto r = qlt_relation_of<node>(c.value.get_nt());
	if (!r) return std::nullopt;
	// The negation of a comparison (`!(a < b)` is `a >= b`).
	if (neg) *r = { !r->below, !r->equal, !r->above };
	tref lhs = c.first(), rhs = c.second();
	if (var) {
		const bool left = contains<node>(lhs, var);
		if (left == contains<node>(rhs, var)) return std::nullopt;
		if (!left) {
			std::swap(lhs, rhs);
			// With the sides swapped, `a < b` is `b > a`.
			std::swap(r->below, r->above);
		}
		// A compound such as x & {3} is no bound on x.
		if (!qlt_bare_var<node>(lhs, var)) return std::nullopt;
	}
	return qlt_atom{ *r, lhs, rhs };
}

// Open and closed ends belong to elimination. Adjacent satisfying cells
// form a run whose outer ends determine the residual comparisons.
struct qlt_endpoint {
	qlt_rational val;
	qlt_bound bound;
	bool operator==(const qlt_endpoint&) const = default;
};

struct qlt_piece {
	qlt_endpoint lo, hi;
	bool operator==(const qlt_piece&) const = default;
};

// A conjunction cuts out one interval minus finitely many points. Only
// numeric bounds enter here. Free variables are handled separately below.
struct qlt_interval {
	qlt_endpoint lo{ qlt_rational::make_neg_inf(), qlt_bound::OPEN };
	qlt_endpoint hi{ qlt_rational::make_pos_inf(), qlt_bound::OPEN };
	std::set<qlt_rational> excluded;
	bool impossible = false;

	void lower(const qlt_rational& v, qlt_bound b) {
		if (lo.val < v || (lo.val == v && b == qlt_bound::OPEN))
			lo = { v, b };
	}
	void upper(const qlt_rational& v, qlt_bound b) {
		if (v < hi.val || (hi.val == v && b == qlt_bound::OPEN))
			hi = { v, b };
	}

	bool is_empty() const {
		if (impossible) return true;
		// Density leaves an interior point after any finite exclusions.
		if (lo.val != hi.val) return hi.val < lo.val;
		return lo.bound == qlt_bound::OPEN || hi.bound == qlt_bound::OPEN
			|| excluded.contains(lo.val);
	}
	bool is_full() const {
		return !impossible && lo.val.is_neg_inf() && hi.val.is_pos_inf()
			&& excluded.empty();
	}

	// Codegen takes the first gap, even if a later one has a simpler
	// point. Excluding the lower bound leaves that gap unchanged.
	std::optional<qlt_rational> witness() const {
		if (is_empty()) return std::nullopt;
		const auto& a = lo.val;
		if (a == hi.val) return a;
		const auto it = excluded.upper_bound(a);
		const auto& b = it != excluded.end() && *it < hi.val ? *it : hi.val;
		// A ray takes the point one past its endpoint.
		if (a.is_neg_inf()) return b.is_pos_inf() ? qlt_rational(0, 1)
			: b.add(qlt_rational(-1, 1));
		if (b.is_pos_inf()) return a.add(qlt_rational(1, 1));
		// Repeated picks from a narrowing gap must not double in size.
		return a.simplest_between(b);
	}
};

// DLO interval computation for (Q,<).
// Collects the satisfying interval I for ∃var. body where body is a
// conjunction of DLO comparison atoms "var op {c}:qlt" (c finite singleton).
// Returns the interval if determined, nullopt if undetermined. A conjunct
// that does not mention var is the caller's when it has a free variable and
// declines the whole computation when it has none: a closed conjunct (a
// nested binder, an unfolded constant atom) may be false.
//   ∃var. body satisfiable  ↔  !result.is_empty()
//   ∀var. body tautology    ->  result.is_full()
// The converse needs *symbolic false: when set, a conjunct bounds var by, or
// is about, another variable, and the interval does not read it. *foreign is
// set when a conjunct without var was passed over: then a non-empty result
// says nothing of ∃var. body either, since that conjunct may be false.
template<NodeType node>
std::optional<qlt_interval> qlt_dlo_qe_interval(tref var, tref body,
	bool* symbolic = nullptr, bool* foreign = nullptr)
{
	using tau = tree<node>;
	qlt_interval acc;
	bool undetermined = false;
	// Free-variable endpoint bounds (symbolic DLO reasoning).
	// Used to detect contradictions like (a < var && var < a) where a is free.
	// Keys: the RHS tree (the free-var side of the constraint).
	subtree_unordered_map<node, qlt_relation> possible;
	bool lower = false, upper = false, equation = false;
	bool contradiction = false;
	std::function<void(tref)> collect = [&](tref n) {
		if (!n || undetermined || acc.is_empty()) return;
		const auto& t = tau::get(n);
		if (t.equals_T()) return;
		if (t.equals_F()) { acc.impossible = true; return; }
		if (!t.is(tau::wff)) { undetermined = true; return; }
		if (!t.has_child()) return;
		if (t[0].is(tau::wff_and)) {
			collect(t[0].first());
			collect(t[0].second());
			return;
		}
		if (!contains<node>(n, var)) {
			if (get_free_vars<node>(n).empty()) undetermined = true;
			else {
				if (symbolic) *symbolic = true;
				if (foreign) *foreign = true;
			}
			return;
		}
		auto atom = qlt_read_atom<node>(n, var);
		if (!atom) { undetermined = true; return; }
		const auto& r = atom->allows;
		const tref other = atom->rhs;
		const auto& c = tau::get(other)[0];
		if (!c.is_ba_constant() && !c.is(tau::bf_f) && !c.is(tau::bf_t)) {
			if (symbolic) *symbolic = true;
			// A disequality excludes at most one point. Other bounds
			// must be variables to detect cycles through a free point.
			if (!c.is(tau::variable)
				&& (!atom->is_neq() || t[0].is(tau::wff_neg))) {
				undetermined = true;
				return;
			}
			auto& p = possible[other];
			p.below &= r.below;
			p.equal &= r.equal;
			p.above &= r.above;
			if (!p.below && !p.equal && !p.above) contradiction = true;
			if (atom->is_eq()) equation = true;
			else if (!r.above) upper = true;
			else if (!r.below) lower = true;
			return;
		}
		auto v = qlt_rational_of<node>(c);
		if (!v) { undetermined = true; return; }
		const auto bound = r.equal ? qlt_bound::CLOSED : qlt_bound::OPEN;
		if (!r.above) acc.upper(*v, bound);
		if (!r.below) acc.lower(*v, bound);
		if (atom->is_neq()) acc.excluded.insert(std::move(*v));
	};
	collect(body);
	// Symbolic contradiction detection via free-variable endpoints.
	// (fv < var && var < fv)  → empty (fv < fv impossible).
	// (fv <= var && var < fv) → empty (fv <= var < fv impossible).
	// (fv < var && var <= fv) → empty.
	// (var = fv && var < fv) → empty.
	// (var = fv && var > fv) → empty.
	// (var = fv && var != fv), (fv <= var <= fv && var != fv) → empty.
	if (contradiction) acc.impossible = true;
	// If we already derived an empty interval symbolically, prefer that
	// (it is a definitive answer; the BA fallback would wrongly say SAT).
	if (acc.is_empty()) return acc;
	if (undetermined) return std::nullopt;
	if (possible.empty()) return acc;
	// AN-1: symbolic endpoints are recorded above but never
	// intersected into `acc`, so a non-empty verdict is sound only
	// when they cannot shrink the interval to empty. A one-sided
	// symbolic bound is harmless over (Q,<) iff `acc` is unbounded
	// on that side (a point beyond any finite set of free endpoints
	// always exists). Anything whose truth depends on the ORDER of
	// free endpoints -- bounds on both sides, or an equality
	// combined with any other constraint -- is undetermined, not T:
	// `ex x (a < x && x < b)` is `a < b`, false at a = b.
	// A disequality sets none of equation, lower and upper. With every
	// contradiction gone, one name bounded on both sides is a <= x <= a.
	if (equation && (lower || upper)) return std::nullopt;
	if (equation || (lower && upper)) {
		// Two different free variables may or may not have the same value.
		// Exception: a non-strict cycle through one shared endpoint
		// (fv <= var && var <= fv) is satisfied by var := fv for ANY fv,
		// provided nothing else restricts var. Any other two-sided
		// combination depends on the free endpoints' order.
		if (possible.size() != 1 || !acc.is_full()) return std::nullopt;
	} else if (lower && !acc.hi.val.is_pos_inf()) return std::nullopt;
	else if (upper && !acc.lo.val.is_neg_inf()) return std::nullopt;
	// A symbolic disequality removes one point: it cannot empty a set with
	// an interior point, but it can empty a point (an equality, the
	// non-strict cycle through one endpoint, or a constant singleton).
	// At a numeric singleton even one symbolic constraint can decide it.
	// Only disequalities reach here then: every other case above needs the
	// full interval or an infinite end, and a numeric bound is finite.
	if (acc.lo.val == acc.hi.val) return std::nullopt;
	return acc;
}

// The finite endpoints of the constants of a formula cut Q into cells: each
// endpoint, each open gap between consecutive endpoints and the two rays. An
// order automorphism of Q that fixes every endpoint fixes every constant, and
// one such automorphism maps any point of a gap onto any other point of it, so
// every point of a cell gives the formula the same truth. Values already given
// to other variables count as endpoints too. One point per cell thus decides a
// quantifier exactly: `ex` is the disjunction over the cells, `all` the
// conjunction.

namespace qlt_cells_detail {

// The greatest integer not above the finite rational r.
inline qlt_rational floor_of(const qlt_rational& r) {
	return qlt_rational(r.p / r.q - (r.p < 0 && r.p % r.q != 0 ? 1 : 0), 1);
}

// The least integer not below the finite rational r.
inline qlt_rational ceil_of(const qlt_rational& r) {
	const qlt_rational f = floor_of(r);
	return f == r ? f : qlt_rational(f.p + 1, 1);
}

// The simplest point strictly between lo and hi (lo < hi), either of which
// may be missing, in the order of `simpler`: 0 when it lies there, else the
// integer nearest to 0 when one lies there, else the point of least
// denominator (qlt_rational::simplest_between, a loop over the terms of a
// continued fraction in exact integers, with no bound on their number).
inline qlt_rational between(const std::optional<qlt_rational>& lo,
	const std::optional<qlt_rational>& hi)
{
	const qlt_rational zero(0, 1);
	auto inside = [&](const qlt_rational& r) {
		return (!lo || *lo < r) && (!hi || r < *hi);
	};
	if (inside(zero)) return zero;
	// 0 is outside, so a side is given: lo >= 0 or hi <= 0
	const auto c = lo && !(*lo < zero)
		? floor_of(*lo).add(qlt_rational(1, 1))
		: ceil_of(*hi).add(qlt_rational(-1, 1));
	if (inside(c)) return c;
	// c is outside only when the other side is given too
	return *lo->simplest_between(*hi);
}

// One cell: an endpoint, an open gap or a ray, with a representative point.
struct cell {
	qlt_piece piece;
	qlt_rational point; // a point of piece
};

// The cells of Q cut by pts, which is sorted and free of repeats.
inline std::vector<cell> cells_of(const std::vector<qlt_rational>& pts) {
	const qlt_endpoint below{ qlt_rational::make_neg_inf(), qlt_bound::OPEN };
	const qlt_endpoint above{ qlt_rational::make_pos_inf(), qlt_bound::OPEN };
	std::vector<cell> out;
	std::optional<qlt_rational> lo;
	auto gap = [&](const std::optional<qlt_rational>& hi) {
		out.push_back({ { lo ? qlt_endpoint{ *lo, qlt_bound::OPEN } : below,
			hi ? qlt_endpoint{ *hi, qlt_bound::OPEN } : above },
			between(lo, hi) });
	};
	for (const auto& p : pts) {
		gap(p);
		out.push_back({ { { p, qlt_bound::CLOSED }, { p, qlt_bound::CLOSED } },
			p });
		lo = p;
	}
	gap(std::nullopt);
	return out;
}

// Smaller denominators first, then smaller magnitudes, a positive before its
// negative: the order in which a model prefers its values.
inline bool simpler(const qlt_rational& a, const qlt_rational& b) {
	if (a.q != b.q) return a.q < b.q;
	const big_int ma = abs(a.p), mb = abs(b.p);
	if (ma != mb) return ma < mb;
	return a.p > b.p;
}

} // namespace qlt_cells_detail

// True when term denotes a point: a variable, a constant (a rational or a
// named point), or the typed 0 or 1 (the rationals 0 and 1).
template<NodeType node>
static bool qlt_is_point_term(tref term) {
	using tau = tree<node>;
	const auto& t = tau::get(term);
	if (!t.is(tau::bf) || !t.has_child()) return false;
	return t[0].is(tau::variable) || qlt_constant_side<node>(t[0]).has_value();
}

/**
 * @brief The truth of a qlt formula under point values of its variables.
 *
 * Reads Boolean connectives, quantifiers over qlt variables (decided by
 * cells), and comparisons of points. A named point is read
 * through its value in @ref named. Anything else, a variable or a name
 * without a value is nullopt. What the values given settle is an answer all the
 * same, and it holds for every value of the rest.
 */
template<NodeType node>
class qlt_point_eval {
	using tau = tree<node>;
public:
	/// The values of the variables, innermost binding last.
	std::vector<std::pair<tref, qlt_rational>> env;
	/// The values given to named endpoints.
	std::vector<std::pair<std::string, qlt_rational>> named;
	/// The variables without a value that an unsettled @ref holds waits for,
	/// one for each comparison and each once. A settled part leaves them as
	/// they were.
	trefs open;

	/**
	 * @brief The numeric points of @p fm, sorted and without repeats.
	 * A named point has unknown position, so decline unless @p skip_names.
	 */
	static std::optional<std::vector<qlt_rational>> ends_of(tref fm,
		bool skip_names = false)
	{
		std::vector<qlt_rational> ends;
		const bool whole = each_constant(fm, [&](const qlt_rational& v) {
			if (v.is_sym()) return skip_names;
			ends.push_back(v);
			return true;
		});
		if (!whole) return std::nullopt;
		// term() reads every 0 and 1, typed or not, as the rational 0
		// or 1: each is a cell end too, or a cell would hold both sides
		// of it (an untyped 1 in `{c} < 1` was missed, and c = 0 decided
		// it). An end of another type only cuts a cell more.
		for (tref k : tau::get(fm).select_all([](tref n) {
			const auto& t = tau::get(n);
			return t.is(tau::bf) && t.has_child()
				&& (t[0].is(tau::bf_f) || t[0].is(tau::bf_t)); }))
			ends.push_back(qlt_rational(
				tau::get(k)[0].is(tau::bf_t) ? 1 : 0, 1));
		return sorted_unique(std::move(ends));
	}

	/// The names of the named endpoints of the qlt constants @p fm holds.
	static std::vector<std::string> names_of(tref fm) {
		std::vector<std::string> names;
		each_constant(fm, [&](const qlt_rational& v) {
			if (v.is_sym()) names.push_back(v.sym);
			return true;
		});
		return sorted_unique(std::move(names));
	}

	/// True when @p var is a variable of the qlt type.
	static bool is_point_var(tref var) {
		const auto& t = tau::get(var);
		return t.is(tau::variable)
			&& ba_descriptor<qlt, node>::owns_type(t.get_ba_type());
	}

	/// @brief Evaluate over the finite endpoints @p ends (sorted, without
	/// repeats). The cells are finite, so a walk ends by itself; the
	/// limits of the command stop it earlier (see @ref spend).
	explicit qlt_point_eval(std::vector<qlt_rational> ends)
		: ends(std::move(ends)) {}

	/// Accounts for one cell visit: the only bound on the walk is the
	/// time or memory limit of the command, which this polls.
	void spend() { poll_limits(); }

	/// The cells cut by the endpoints and by the values in @ref env.
	std::vector<qlt_cells_detail::cell> cells() {
		// ends is sorted and without repeats already
		if (env.empty() && named.empty())
			return qlt_cells_detail::cells_of(ends);
		std::vector<qlt_rational> pts(ends);
		for (const auto& [_, v] : env) pts.push_back(v);
		for (const auto& [_, v] : named) pts.push_back(v);
		return qlt_cells_detail::cells_of(sorted_unique(std::move(pts)));
	}

	/// The truth of @p fm under @ref env and @ref named; nullopt when a
	/// part of it is not read (see the class comment).
	std::optional<bool> holds(tref fm) {
		const size_t before = open.size();
		const auto v = truth(fm);
		if (v) open.resize(before);
		return v;
	}

	/// @ref holds, with the variables of settled parts still in @ref open.
	std::optional<bool> truth(tref fm) {
		const auto& t = tau::get(fm);
		if (t.equals_T()) return true;
		if (t.equals_F()) return false;
		if (!t.is(tau::wff) || !t.has_child()) return std::nullopt;
		const auto& c = t[0];
		const auto op = c.value.nt;
		if (op == tau::wff_neg) {
			auto a = holds(c.first());
			if (!a) return std::nullopt;
			return !*a;
		}
		if (op == tau::wff_and || op == tau::wff_or
			|| op == tau::wff_imply)
		{
			const bool unit = op != tau::wff_and;
			auto a = holds(c.first());
			// `a -> b` is `!a || b`.
			if (a && op == tau::wff_imply) a = !*a;
			if (a && *a == unit) return a;
			auto b = holds(c.second());
			if (b && *b == unit) return b;
			if (!a || !b) return std::nullopt;
			return !unit;
		}
		if (op == tau::wff_equiv || op == tau::wff_xor) {
			auto a = holds(c.first());
			if (!a) return std::nullopt;
			auto b = holds(c.second());
			if (!b) return std::nullopt;
			return (*a == *b) == (op == tau::wff_equiv);
		}
		if (op == tau::wff_ex || op == tau::wff_all)
			return quantified(c.first(), c.second(),
				op == tau::wff_all);
		return compare(static_cast<size_t>(op), c.first(), c.second());
	}

	/// The comparison @p op between the terms @p lhs and @p rhs; nullopt
	/// for any other node, whose children need not be terms. An end of the
	/// order lies on one side of every point, known or not.
	std::optional<bool> compare(size_t op, tref lhs, tref rhs) {
		if (!qlt_relation_of<node>(op)) return std::nullopt;
		auto a = term(lhs), b = term(rhs);
		auto beside = [](const auto& end, auto& other, tref n) {
			if (!other && end && is_end(*end) && qlt_is_point_term<node>(n))
				other = qlt_rational(0, 1);
		};
		beside(a, b, rhs), beside(b, a, lhs);
		if (!a || !b) {
			const auto& t = tau::get(a ? rhs : lhs);
			if (t.has_child() && t[0].is(tau::variable)
				&& std::ranges::none_of(open, [&](tref v) {
					return tau::subtree_equals(v, t.first()); }))
						open.push_back(t.first());
			return std::nullopt;
		}
		return qlt_comparison<node>(op, *a, *b);
	}

	/// `all var body` when @p universal, `ex var body` otherwise. Beside an end
	/// of the order it is not read: `ex z z < x` fails there and at no point x.
	std::optional<bool> quantified(tref var, tref body, bool universal) {
		if (!is_point_var(var) || std::ranges::any_of(env,
			[](const auto& e) { return is_end(e.second); })) return std::nullopt;
		bool unknown = false;
		const auto cs = cells();
		for (const auto& c : cs) {
			spend();
			env.emplace_back(var, c.point);
			auto v = holds(body);
			env.pop_back();
			if (!v) unknown = true;
			else if (*v != universal) return v;
		}
		if (unknown) return std::nullopt;
		return universal;
	}

	/**
	 * @brief Calls @p f once per joint position of the named endpoints
	 * @p names over the endpoints, with a value of each in @ref named;
	 * stops when @p f returns false.
	 * @param names The names to place.
	 * @param i Index of the first name not yet placed (0 from a caller).
	 * @param f Callback returning whether to continue.
	 * @return False when @p f stopped the walk.
	 */
	template <typename F>
	bool each_naming(const std::vector<std::string>& names, size_t i,
		F&& f)
	{
		return each_cell(names, i, named, f);
	}

private:
	// Calls f once per joint position of keys[i..] over the cells, each
	// key bound to a point of its cell in into; see each_naming.
	template <typename K, typename F>
	bool each_cell(const std::vector<K>& keys, size_t i,
		std::vector<std::pair<K, qlt_rational>>& into, F& f)
	{
		if (i == keys.size()) return f();
		const auto cs = cells();
		for (const auto& c : cs) {
			spend();
			into.emplace_back(keys[i], c.point);
			const bool go = each_cell(keys, i + 1, into, f);
			into.pop_back();
			if (!go) return false;
		}
		return true;
	}

	// Calls f on each qlt constant of fm; false as soon as f is.
	template <typename F>
	static bool each_constant(tref fm, F&& f) {
		for (tref k : tau::get(fm).select_all(
			is<node, tau::ba_constant>))
		{
			auto v = tau::get(k).get_ba_constant_shared();
			if (auto q = std::get_if<qlt>(v.get()); q && !f(q->value()))
				return false;
		}
		return true;
	}

	template <typename T>
	static std::vector<T> sorted_unique(std::vector<T> xs) {
		std::sort(xs.begin(), xs.end());
		xs.erase(std::unique(xs.begin(), xs.end()), xs.end());
		return xs;
	}

	std::vector<qlt_rational> ends;

	static bool is_end(const qlt_rational& v) {
		return v.is_neg_inf() || v.is_pos_inf();
	}

	// The innermost value bound to var in env, nullopt when unbound.
	std::optional<qlt_rational> value_of(tref var) const {
		for (auto it = env.rbegin(); it != env.rend(); ++it)
			if (tau::subtree_equals(it->first, var)) return it->second;
		return std::nullopt;
	}

	// Typing refuses Boolean operations on points. Only a variable,
	// a number (including bare 0 and 1) or a name can stand here.
	std::optional<qlt_rational> term(tref n) const {
		const auto& t = tau::get(n);
		if (!t.is(tau::bf) || !t.has_child()) return std::nullopt;
		if (t[0].is(tau::variable)) return value_of(t.first());
		auto point = qlt_constant_side<node>(t[0]);
		if (!point || !point->is_sym()) return point;
		for (const auto& [name, v] : named)
			if (name == point->sym) return v;
		return std::nullopt;
	}
};

// The free variables of body other than var, nullopt when one is not a qlt
// variable.
template<NodeType node>
static std::optional<trefs> qlt_point_params(tref var, tref body) {
	using tau = tree<node>;
	trefs params;
	for (tref v : get_free_vars<node>(body)) {
		if (tau::subtree_equals(v, var)) continue;
		if (!qlt_point_eval<node>::is_point_var(v)) return std::nullopt;
		params.push_back(v);
	}
	return params;
}

// `ex var body` (`all var body` when universal) decided by cells, when it has
// the same truth for every value of the other free variables of body and for
// every position of its named endpoints; nullopt otherwise. Another variable takes
// its points only where the truth waits for it: what the values given settle holds
// for all points of the rest, so `a < x && x < b` beside n rules on x with a
// variable of its own each asks for a and b alone. Of several that it waits for,
// the one whose points leave the fewest unsettled goes first; a poor choice costs
// a factor for each further variable.
template<NodeType node>
static std::optional<bool> qlt_cells_qe(tref var, tref body, bool universal) {
	auto ends = qlt_point_eval<node>::ends_of(body, true);
	if (!ends) return std::nullopt;
	auto params = qlt_point_params<node>(var, body);
	const auto names = qlt_point_eval<node>::names_of(body);
	if (!params) return std::nullopt;
	qlt_point_eval<node> ev(std::move(*ends));
	std::optional<bool> verdict;
	auto agrees = [&](bool v) {
		if (!verdict) verdict = v;
		return *verdict == v;
	};
	// False once two truths are met, or one that no value settles.
	auto walk = [&](auto& self) -> bool {
		ev.open.clear();
		if (const auto v = ev.quantified(var, body, universal))
			return agrees(*v);
		const trefs waiting = ev.open;
		tref next = nullptr;
		std::vector<qlt_rational> left;
		for (tref p : waiting) {
			std::vector<qlt_rational> unsettled;
			for (const auto& c : ev.cells()) {
				ev.env.emplace_back(p, c.point);
				const auto v = ev.quantified(var, body, universal);
				ev.env.pop_back();
				if (!v) unsettled.push_back(c.point);
				else if (!agrees(*v)) return false;
			}
			if (unsettled.empty()) return true;
			if (!next || unsettled.size() < left.size())
				next = p, left = std::move(unsettled);
		}
		if (!next) return false;
		for (const auto& point : left) {
			ev.env.emplace_back(next, point);
			const bool go = self(self);
			ev.env.pop_back();
			if (!go) return false;
		}
		return true;
	};
	if (!ev.each_naming(names, 0, [&] { return walk(walk); }))
		return std::nullopt;
	return verdict;
}

// The body under body's top binder when that binder binds var, its kind in
// *universal (an `all var` binder is only read when universal is given);
// body itself otherwise. A binder of another variable is a quantifier the
// body states, as a block left standing inside it does: read as var's own,
// `ex var all z psi` would be decided as `all var psi`, and the conjuncts
// of `ex var ex z psi` would lose z's binder.
template<NodeType node>
static tref qlt_binder_body(tref var, tref body, bool* universal = nullptr) {
	using tau = tree<node>;
	const auto& t = tau::get(body);
	if (!t.has_child()) return body;
	const auto op = t[0].value.nt;
	if (op != tau::wff_ex && (op != tau::wff_all || !universal)) return body;
	if (!tau::subtree_equals(t[0].first(), var)) return body;
	if (op == tau::wff_all) *universal = true;
	return t[0].second();
}

// A point as a bf, for both residual formulas and models.
template <NodeType node>
static tref qlt_point_constant(const qlt_rational& v, size_t type_id) {
	using tau = tree<node>;
	return tau::get(tau::bf, ba_descriptor<qlt, node>::point_constant(type_id, v));
}

// `ex var body` with one other free variable y, as a formula over y: the
// disjunction, over the maximal runs of cells of y where body holds, of the
// comparisons of y with the run's ends (`a < y && y <= b`, `y = a` for one
// point, no comparison with an infinity). With named endpoints the ends are
// spelled with the names, and the formula stands only when it is spelled the
// same for every position of the names among the finite endpoints. nullptr
// when body has another shape, a cell is undecided or the runs depend on
// where the names lie.
template<NodeType node>
tref qlt_cells_residual(tref var, tref body) {
	using tau = tree<node>;
	body = qlt_binder_body<node>(var, body);
	auto ends = qlt_point_eval<node>::ends_of(body, true);
	if (!ends) return nullptr;
	const auto names = qlt_point_eval<node>::names_of(body);
	auto params = qlt_point_params<node>(var, body);
	if (!params || params->size() != 1) return nullptr;
	const tref y = params->front();
	qlt_point_eval<node> ev(std::move(*ends));
	// an endpoint at a name's value, spelled as the name
	auto spelled = [&](qlt_endpoint e) {
		if (e.val.is_finite())
			for (const auto& [name, v] : ev.named)
				if (v == e.val) {
					e.val = qlt_rational::make_sym(name);
					break;
				}
		return e;
	};
	std::optional<std::vector<qlt_piece>> sat;
	bool decided = true;
	ev.each_naming(names, 0, [&] {
		std::vector<qlt_piece> pieces;
		bool open = false; // the last piece may still grow
		for (const auto& c : ev.cells()) {
			ev.env.emplace_back(y, c.point);
			auto v = ev.quantified(var, body, false);
			ev.env.pop_back();
			if (!v) return decided = false;
			if (!*v) { open = false; continue; }
			if (open) pieces.back().hi = spelled(c.piece.hi);
			else pieces.push_back({ spelled(c.piece.lo),
				spelled(c.piece.hi) });
			open = true;
		}
		if (sat && *sat != pieces) return decided = false;
		sat = std::move(pieces);
		return true;
	});
	if (!decided || !sat) return nullptr;
	const size_t type = tau::get(y).get_ba_type();
	auto point = [&](const qlt_rational& v) {
		return qlt_point_constant<node>(v, type);
	};
	const tref yb = tau::get(tau::bf, y);
	trefs runs;
	for (const auto& p : *sat) {
		const bool closed = p.lo.bound == qlt_bound::CLOSED
			&& p.hi.bound == qlt_bound::CLOSED;
		if (closed && p.lo.val == p.hi.val) {
			runs.push_back(tau::build_bf_eq(yb, point(p.lo.val)));
			continue;
		}
		trefs run;
		if (!p.lo.val.is_neg_inf()) run.push_back(
			p.lo.bound == qlt_bound::CLOSED
				? tau::build_bf_lteq(point(p.lo.val), yb)
				: tau::build_bf_lt(point(p.lo.val), yb));
		if (!p.hi.val.is_pos_inf()) run.push_back(
			p.hi.bound == qlt_bound::CLOSED
				? tau::build_bf_lteq(yb, point(p.hi.val))
				: tau::build_bf_lt(yb, point(p.hi.val)));
		// a run from -inf to +inf: body holds for every y
		if (run.empty()) return tau::_T();
		runs.push_back(tau::build_wff_and(run));
	}
	if (runs.empty()) return tau::_F();
	return tau::build_wff_or(runs);
}

// The truth of a formula without variables, when it is the same for every
// position of its named endpoints among the finite endpoints; nullopt
// otherwise.
template<NodeType node>
static std::optional<bool> qlt_ground_truth(tref fm) {
	using eval = qlt_point_eval<node>;
	const auto names = eval::names_of(fm);
	auto ends = eval::ends_of(fm, true);
	if (!ends) return std::nullopt;
	eval ev(std::move(*ends));
	std::optional<bool> verdict;
	bool decided = true;
	ev.each_naming(names, 0, [&] {
		auto v = ev.holds(fm);
		if (!v || (verdict && *verdict != *v)) return decided = false;
		verdict = v;
		return true;
	});
	if (!decided) return std::nullopt;
	return verdict;
}

// `ex var body` holds where body holds beyond all points it names, below them or
// above them, and `all var body` fails where body fails there: the order has no least
// and no greatest point, and so far out an atom with var hangs on no value of another
// variable. So `ex x (x < a1 || x < b1) && ... && (x < an || x < bn)`, or n rules
// `x = ai -> phi_i`, take two passes and no order of the points (qlt_cells_qe is
// exponential in the variables). nullopt where neither end decides.
template<NodeType node>
static std::optional<bool> qlt_ends_qe(tref var, tref body, bool universal) {
	for (const bool below : { true, false }) {
		qlt_point_eval<node> ev(std::vector<qlt_rational>{});
		ev.env.emplace_back(var, below ? qlt_rational::make_neg_inf()
			: qlt_rational::make_pos_inf());
		if (const auto v = ev.holds(body); v && *v != universal) return v;
	}
	return std::nullopt;
}

// The omcat_qe capability: answers satisfiability rather than handing core the
// interval, which stays qlt's own. body is either a bare existential scoped
// conjunction or a wff_ex/wff_all node binding var, whose quantifier decides
// which end of the interval is asked about; a binder of another variable is
// a conjunct of the former. Without a determined interval the cells decide
// (see qlt_point_eval); nullopt means the truth depends on the other
// variables in a way neither reads.
template<NodeType node>
std::optional<bool> qlt_omcat_qe(tref var, tref body) {
	bool universal = false;
	tref inner = qlt_binder_body<node>(var, body, &universal);
	bool symbolic = false, foreign = false;
	if (auto interval = qlt_dlo_qe_interval<node>(var, inner, &symbolic,
		&foreign))
	{
		// An empty interval refutes `ex` whatever the other variables are;
		// a non-empty one proves it only when no conjunct without var was
		// passed over: `ex x (x > 3 && all z z < y)` is F for every y.
		if (!universal && (interval->is_empty() || !foreign))
			return !interval->is_empty();
		// An interval short of Q refutes `all` whatever the other variables
		// are; a full one says nothing about their conjuncts.
		if (universal && (!interval->is_full() || !symbolic))
			return interval->is_full();
	}
	if (auto r = qlt_ends_qe<node>(var, inner, universal)) return r;
	return qlt_cells_qe<node>(var, inner, universal);
}

// Fourier-Motzkin elimination for the dense order without
// endpoints that qlt_dlo_qe_interval reasons in. For body a conjunction of
// atoms `L op var` / `var op U` (op among <, <=, >, >= and their negations)
// whose var side is var itself and whose other side does not mention var,
//   ex var (/\ L_i <_i var  /\  var <_j U_j)  ==  /\ L_i <_ij U_j
// where <_ij is strict iff either bound is strict. Density gives a point
// strictly between L and U, and the absence of endpoints the one-sided case
// (which qlt_dlo_qe_interval already decides, so only the two-sided case is
// answered here). A variable pinned to one point t, a variable or a
// single-point constant -- by `var = t` or by `t <= var && var <= t` -- is
// eliminated by substituting t, whatever the other conjuncts are. Disequalities `var != c_k` beside one lower bound L
// and one upper bound U are eliminated by density: an interval with an
// interior point is not exhausted by finitely many points, so
//   ex var (L <  var ... var <  U && /\ var != c_k)  ==  L < U  (either strict)
//   ex var (L <= var && var <= U && /\ var != c_k)
//       ==  L < U || (L = U && /\ L != c_k)
// (L a variable or a constant; the typed 0 and 1 are the rationals 0 and 1).
// Anything else -- a disequality beside several bounds, a compound term --
// returns nullptr, and qlt_test_point_residual eliminates what is left.
template<NodeType node>
static tref qlt_dlo_fm_residual(tref var, tref body) {
	using tau = tree<node>;
	tref inner = qlt_binder_body<node>(var, body);
	// ex var (var = t && phi) == phi[var := t], and t <= var <= t is var = t.
	// The pin must not be rebound inside the scope, or substituting it there
	// would capture it. Nor may it read a stream at the current step (`o1[t]`)
	// when var occurs under a temporal operator of the scope, which binds the
	// time anew: there `t` names another step. And no pin is put
	// under `-`, whose operand is its own game.
	auto rebinds = [&](tref term) {
		for (tref v : get_free_vars<node>(term))
			if (tau::get(inner).find_top([&](tref m) {
				return is_quantifier<node>(m)
					&& tau::get(tau::get(m)[0].first())
						== tau::get(v); }))
				return true;
		return false;
	};
	std::vector<std::pair<tref, bool>> lower, upper; // (term, strict)
	subtree_unordered_map<node, tref> closed_upper, closed_lower;
	trefs excluded;
	// A later pin can still eliminate var when a conjunct is no bound.
	bool only_bounds = true;
	for (tref c : get_cnf_wff_clauses<node>(inner)) {
		if (tau::get(c).equals_T()) continue;
		auto b = qlt_read_atom<node>(c, var);
		if (!b) { only_bounds = false; continue; }
		if (b->is_neq()) { excluded.push_back(b->rhs); continue; }
		// Only a direct equality pins var here. Leave a negated
		// disequality for the general test-point pass.
		if ((b->is_eq() && tau::get(c).child_is(tau::wff_neg))
			|| !qlt_is_point_term<node>(b->rhs)) {
			only_bounds = false;
			continue;
		}
		tref pin = b->rhs;
		if (b->is_eq()) only_bounds = false;
		else {
			const bool below = b->allows.below;
			(below ? upper : lower).emplace_back(pin, !b->allows.equal);
			if (!b->allows.equal) continue;
			// Substitute the last matching occurrence on the other side.
			(below ? closed_upper : closed_lower)[pin] = pin;
			const auto& opposite = below ? closed_lower : closed_upper;
			auto match = opposite.find(pin);
			if (match == opposite.end()) continue;
			pin = match->second;
		}
		if (!rebinds(pin)
			&& !moves_witness_out_of_context<node>(var, pin, inner))
		{
			subtree_map<node, tref> changes;
			for (tref occ : tau::get(inner).select_all(
				[&](tref x) { return qlt_bare_var<node>(x, var); }))
				changes.emplace(occ, pin);
			return rewriter::replace<node>(inner, changes);
		}
	}
	if (!only_bounds) return nullptr;
	// Bounds on one side only: the order has no ends, so infinitely many
	// points satisfy them, whatever finitely many points are excluded.
	if (lower.empty() || upper.empty()) return tau::_T();
	if (!excluded.empty() && lower.size() == 1 && upper.size() == 1) {
		const auto& [l, ls] = lower.front();
		const auto& [u, us] = upper.front();
		if (ls || us) return tau::build_bf_lt(l, u);
		// L = U is the single-point case: L must be a point for `L != c`
		// to be all it takes.
		const auto& lt = tau::get(l)[0];
		if (!lt.is(tau::variable) && !lt.is_ba_constant()) return nullptr;
		trefs point{ tau::build_bf_eq(l, u) };
		for (tref e : excluded) point.push_back(tau::build_bf_neq(l, e));
		return tau::build_wff_or(tau::build_bf_lt(l, u),
			tau::build_wff_and(point));
	}
	// With every bound of one side strict (no closed bound on that side)
	// the interval is open there, so it is empty or infinite and the
	// excluded points do not matter: p stays null.
	tref p = nullptr;
	if (!excluded.empty() && !closed_upper.empty() && !closed_lower.empty()) {
		// One side a single closed bound p: the interval is non-empty
		// when every lower bound meets every upper one, and it holds
		// more than p when every pair is strictly ordered. With only
		// p left, p must not be excluded. Both sides have a closed bound,
		// so the single bound of a side is the closed one.
		if (upper.size() == 1) p = upper.front().first;
		else if (lower.size() == 1) p = lower.front().first;
		else return nullptr;
	}
	trefs nonempty, wide, kept;
	for (const auto& [l, ls] : lower)
		for (const auto& [u, us] : upper) {
			const bool strict = ls || us;
			const tref meet = strict ? tau::build_bf_lt(l, u)
				: tau::build_bf_lteq(l, u);
			nonempty.push_back(meet);
			if (p) wide.push_back(strict ? meet : tau::build_bf_lt(l, u));
		}
	if (!p) return tau::build_wff_and(nonempty);
	for (tref e : excluded) kept.push_back(tau::build_bf_neq(p, e));
	return tau::build_wff_and(tau::build_wff_and(nonempty),
		tau::build_wff_or(tau::build_wff_and(wide),
			tau::build_wff_and(kept)));
}

// Test-point elimination for the dense order without
// endpoints: the complete procedure behind the fast paths above, so that an
// existential over points never stays standing for want of a rule. For body
// a Boolean combination of formulas without var and of atoms `var op r`
// (op among <, <=, >, >=, =, != and their negations, r a point, see
// qlt_is_point_term; `var op var` has one truth and asks for no place),
//   ex var phi  ==  phi[-inf]  \/  \/_{t in E} phi[t]  \/  \/_{t in L} phi[t+]
// with E the terms of `=` and `>=`, and L those of `>` and `>=`, an atom that
// phi falls with (operand_way) read as the opposite one. From a witness that is
// no term of E, go down to just above the greatest term of L below it, or below
// every term when there is none: a bound from below that held still holds, so
// does one from above, and `var != r` holds off its term. So an atom that
// allows the points below its term asks for no place of its own (Loos and
// Weispfenning). Where an atom counts with both signs, as under `<->`, it must
// keep its truth on the way down, so its term is in E or L where being at it or
// above it says something else than being below it. Density and the absence of
// endpoints make each place non-empty. At -inf `var < r` holds and `var > r`
// and `var = r` do not; at t+ `var < r` reads `t < r`, `var > r` reads `r <= t`
// and `var = r` is F; at t an atom reads `t op r`. Conjuncts without var are
// kept once outside the disjunction. nullptr when var occurs anywhere else:
// under a binder or a temporal operator (whose terms read other scopes or
// steps), in a compound term, or beside a term that is no point.
template<NodeType node>
tref qlt_test_point_residual(tref var, tref body) {
	using tau = tree<node>;
	tref inner = qlt_binder_body<node>(var, body);
	struct place { tref term; bool at = false, above = false; };
	std::vector<place> places;
	auto place_of = [&](tref r) -> place& {
		for (place& p : places) if (tau::subtree_equals(p.term, r)) return p;
		return places.emplace_back(place{ r });
	};
	// At each test point the same leaves are substituted: an atom, or else
	// what stands there at every place. A subtree without var is one
	// unchanged leaf, whatever its connectives.
	struct leaf { std::optional<qlt_atom> atom; tref fixed = nullptr; };
	std::unordered_map<tref, leaf> leaves;
	// way: 1 where the body grows with n, -1 where it falls, 0 for either.
	std::function<bool(tref, int)> scan = [&](tref n, int way) {
		if (!contains<node>(n, var)) {
			leaves.emplace(n, leaf{ std::nullopt, n });
			return true;
		}
		const auto& t = tau::get(n);
		if (!t.is(tau::wff) || !t.has_child()) return false;
		const auto& c = t[0];
		if (const auto op = c.value.get_nt(); is_connective(op)) {
			for (size_t i = 0, end = c.children_size(); i < end; ++i)
				if (!scan(c.child(i), way * operand_way(op, i))) return false;
			return true;
		}
		const auto a = qlt_read_atom<node>(n, var);
		if (!a) {
			const auto self = qlt_read_atom<node>(n);
			if (!self || !qlt_bare_var<node>(self->lhs, var)
				|| !qlt_bare_var<node>(self->rhs, var)) return false;
			leaves.emplace(n, leaf{ std::nullopt,
				self->allows.equal ? tau::_T() : tau::_F() });
			return true;
		}
		if (!qlt_is_point_term<node>(a->rhs)) return false;
		const auto& r = a->allows;
		auto lost_below = [&](bool here) {
			return here != r.below && (way == 0 || here == (way > 0)); };
		if (lost_below(r.equal)) place_of(a->rhs).at = true;
		if (lost_below(r.above)) place_of(a->rhs).above = true;
		leaves.emplace(n, leaf{ a });
		return true;
	};
	trefs keep, mine;
	for (tref c : get_cnf_wff_clauses<node>(inner))
		(contains<node>(c, var) ? mine : keep).push_back(c);
	for (tref c : mine) if (!scan(c, 1)) return nullptr;
	// The test point: -inf, a term t, or t+ just above it.
	enum class at { minus_inf, term, above };
	auto atom_at = [](const qlt_atom& a, at where, tref t) -> tref {
		const auto& p = a.allows;
		if (where == at::minus_inf) return p.below ? tau::_T() : tau::_F();
		// Moving from t to t+ changes only the case t = r into t+ > r:
		// at t+ the position above stands where equal stood at t.
		const bool symmetric = p.below == p.above;
		if (where == at::above && symmetric)
			return p.above ? tau::_T() : tau::_F();
		const bool equal = where == at::term ? p.equal : p.above;
		tref r = a.rhs;
		if (tau::subtree_equals(t, r)) return equal ? tau::_T() : tau::_F();
		if (symmetric)
			return p.equal ? tau::build_bf_eq(t, r) : tau::build_bf_neq(t, r);
		if (p.above) std::swap(t, r);
		return equal ? tau::build_bf_lteq(t, r) : tau::build_bf_lt(t, r);
	};
	// n with var at the test point, read through the connectives scan
	// accepted.
	std::function<tref(tref, at, tref)> subst = [&](tref n, at where,
		tref t) -> tref
	{
		if (auto i = leaves.find(n); i != leaves.end())
			return i->second.atom ? atom_at(*i->second.atom, where, t)
				: i->second.fixed;
		const auto& c = tau::get(n)[0];
		return connective_value(c.value.get_nt(), formula_algebra<node>{},
			[&](size_t i) { return subst(c.child(i), where, t); });
	};
	auto phi_at = [&](at where, tref t) {
		trefs out;
		for (tref c : mine) out.push_back(subst(c, where, t));
		return tau::build_wff_and(out);
	};
	trefs cases;
	// One place where the body holds for all values makes the rest idle.
	auto settles = [&](at where, tref t) {
		cases.push_back(phi_at(where, t));
		return tau::get(cases.back()).equals_T();
	};
	if (!settles(at::minus_inf, nullptr)
		&& std::ranges::none_of(places, [&](const place& p) {
			return (p.at && settles(at::term, p.term))
				|| (p.above && settles(at::above, p.term)); }))
		keep.push_back(tau::build_wff_or(cases));
	return tau::build_wff_and(keep);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__QLT__QLT_QE_TMPL_H__
