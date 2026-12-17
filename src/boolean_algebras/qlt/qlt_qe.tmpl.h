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

#include <limits>

#include "boolean_algebras/exact_rational.h"
#include "boolean_algebras/qlt/qlt.h"
#include "global_limits.h"
#include "tau_tree.h"

namespace idni::tau_lang {

/// The positive comparison a negated one `bf_n<op>` stands for (`!<` is
/// `>=`); any other @p op as is.
template<NodeType node>
static size_t qlt_positive_op(size_t op) {
	using tau = tree<node>;
	if (op == tau::bf_nlt)   return tau::bf_gteq;
	if (op == tau::bf_ngt)   return tau::bf_lteq;
	if (op == tau::bf_ngteq) return tau::bf_lt;
	if (op == tau::bf_nlteq) return tau::bf_gt;
	return op;
}

/// True for the six comparisons <, <=, >, >=, = and !=.
template<NodeType node>
static bool qlt_is_comparison_op(size_t op) {
	using tau = tree<node>;
	return op == tau::bf_lt || op == tau::bf_lteq || op == tau::bf_gt
		|| op == tau::bf_gteq || op == tau::bf_eq || op == tau::bf_neq;
}

/// The comparison with its sides swapped (`a < b` is `b > a`); = and !=
/// and any other @p op as is.
template<NodeType node>
static size_t qlt_swapped_op(size_t op) {
	using tau = tree<node>;
	if (op == tau::bf_lt)   return tau::bf_gt;
	if (op == tau::bf_gt)   return tau::bf_lt;
	if (op == tau::bf_lteq) return tau::bf_gteq;
	if (op == tau::bf_gteq) return tau::bf_lteq;
	return op;
}

/// The negation of a comparison (`!(a < b)` is `a >= b`); any other @p op
/// as is.
template<NodeType node>
static size_t qlt_negated_op(size_t op) {
	using tau = tree<node>;
	if (op == tau::bf_lt)   return tau::bf_gteq;
	if (op == tau::bf_gt)   return tau::bf_lteq;
	if (op == tau::bf_lteq) return tau::bf_gt;
	if (op == tau::bf_gteq) return tau::bf_lt;
	if (op == tau::bf_eq)   return tau::bf_neq;
	if (op == tau::bf_neq)  return tau::bf_eq;
	return op;
}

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
static std::optional<qlt> qlt_dlo_qe_interval(tref var, tref body,
	bool* symbolic = nullptr, bool* foreign = nullptr)
{
	using tau = tree<node>;
	qlt acc = qlt::top();
	bool undetermined = false;
	// Free-variable endpoint bounds (symbolic DLO reasoning).
	// Used to detect contradictions like (a < var && var < a) where a is free.
	// Keys: the RHS tree (the free-var side of the constraint).
	subtree_set<node> lower_strict;    // { fv : fv < var }
	subtree_set<node> lower_nonstrict; // { fv : fv <= var }
	subtree_set<node> upper_strict;    // { fv : var < fv }
	subtree_set<node> upper_nonstrict; // { fv : var <= fv }
	subtree_set<node> eq_free;         // { fv : var = fv }
	subtree_set<node> neq_free;        // { fv : var != fv }
	std::function<void(tref)> collect = [&](tref n) {
		if (!n || undetermined || acc.is_empty()) return;
		const auto& t = tau::get(n);
		if (t.equals_T()) return;
		if (t.equals_F()) { acc = qlt::bottom(); return; }
		if (!t.is(tau::wff)) { undetermined = true; return; }
		if (!t.has_child()) return;
		size_t op = t[0].value.get_nt();
		if (op == tau::wff_and) {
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
		// raw_op read as `var op other`: swapped when var is on the right,
		// negated under a negation.
		auto orient = [](size_t raw_op, bool var_in_rhs, bool negate) {
			size_t op = var_in_rhs ? qlt_swapped_op<node>(raw_op) : raw_op;
			return negate ? qlt_negated_op<node>(op) : op;
		};
		// Helper lambda: given (raw_op, lhs, rhs, negate), accumulate the
		// corresponding DLO interval into acc. raw_op is the comparison
		// operator before direction-flip and optional negation.
		auto accumulate_interval = [&](size_t raw_op, tref lhs_t, tref rhs_t, bool negate) {
			bool var_in_lhs = contains<node>(lhs_t, var);
			bool var_in_rhs = contains<node>(rhs_t, var);
			if (var_in_lhs && var_in_rhs) { undetermined = true; return; }
			// The side holding var must be var itself: a compound such
			// as `x & {3}` is no bound on x.
			const auto& var_side = tau::get(var_in_lhs ? lhs_t : rhs_t);
			if (!var_side.is(tau::bf) || !var_side.has_child()
				|| tau::get(var_side.first()) != tau::get(var)) {
				undetermined = true; return;
			}
			const auto& cst = tau::get(var_in_lhs ? rhs_t : lhs_t)[0];
			// the typed 0 and 1 are the rationals 0 and 1
			const bool end = cst.is(tau::bf_f) || cst.is(tau::bf_t);
			if (!cst.is_ba_constant() && !end) {
				// ∃x.(x ≠ free_var) ≡ T over DLO for any free_var.
				// bf_neq is symmetric so direction flip doesn't change it.
				if (symbolic) *symbolic = true;
				if (raw_op == tau::bf_neq && !negate) {
					neq_free.insert(var_in_lhs ? rhs_t
						: lhs_t);
					return;
				}
				// Only a variable is a symbolic endpoint: another term
				// (`y & {3}`) need not denote a point.
				if (!cst.is(tau::variable)) { undetermined = true; return; }
				// Symbolic free-variable endpoints: classify into lower/upper
				// bounds so we can detect contradictions like a<var && var<a.
				// Determine effective direction (normalise to var <op> fv).
				tref fv_tree = var_in_lhs ? rhs_t : lhs_t;
				const size_t eff_op = orient(raw_op, var_in_rhs, negate);
				// eff_op is now in "var <op> fv" form.
				if      (eff_op == tau::bf_lt)    upper_strict.insert(fv_tree);
				else if (eff_op == tau::bf_lteq)  upper_nonstrict.insert(fv_tree);
				else if (eff_op == tau::bf_gt)    lower_strict.insert(fv_tree);
				else if (eff_op == tau::bf_gteq)  lower_nonstrict.insert(fv_tree);
				else if (eff_op == tau::bf_eq)    eq_free.insert(fv_tree);
				else if (eff_op == tau::bf_neq)   neq_free.insert(fv_tree);
				else { undetermined = true; }
				return;
			}
			const auto point = qlt_rational_of<node>(cst);
			if (!point) { undetermined = true; return; }
			const qlt_rational& c = *point;
			const size_t eff_op = orient(raw_op, var_in_rhs, negate);
			qlt interval;
			auto neg_inf = qlt_rational::make_neg_inf();
			auto pos_inf = qlt_rational::make_pos_inf();
			qlt_piece p;
			if (eff_op == tau::bf_lt) {
				p.lo = qlt_endpoint{neg_inf, qlt_bound::OPEN};
				p.hi = qlt_endpoint{c, qlt_bound::OPEN};
				interval = qlt{{p}};
			} else if (eff_op == tau::bf_lteq) {
				p.lo = qlt_endpoint{neg_inf, qlt_bound::OPEN};
				p.hi = qlt_endpoint{c, qlt_bound::CLOSED};
				interval = qlt{{p}};
			} else if (eff_op == tau::bf_gt) {
				p.lo = qlt_endpoint{c, qlt_bound::OPEN};
				p.hi = qlt_endpoint{pos_inf, qlt_bound::OPEN};
				interval = qlt{{p}};
			} else if (eff_op == tau::bf_gteq) {
				p.lo = qlt_endpoint{c, qlt_bound::CLOSED};
				p.hi = qlt_endpoint{pos_inf, qlt_bound::OPEN};
				interval = qlt{{p}};
			} else if (eff_op == tau::bf_eq) {
				p.lo = qlt_endpoint{c, qlt_bound::CLOSED};
				p.hi = qlt_endpoint{c, qlt_bound::CLOSED};
				interval = qlt{{p}};
			} else if (eff_op == tau::bf_neq) {
				qlt_piece p1, p2;
				p1.lo = qlt_endpoint{neg_inf, qlt_bound::OPEN};
				p1.hi = qlt_endpoint{c, qlt_bound::OPEN};
				p2.lo = qlt_endpoint{c, qlt_bound::OPEN};
				p2.hi = qlt_endpoint{pos_inf, qlt_bound::OPEN};
				interval = qlt{{p1, p2}};
			} else { undetermined = true; return; }
			acc = acc & interval;
		};
		// Handle negated comparison: ¬(var op c) → var op' c
		if (op == tau::wff_neg) {
			tref inner = t[0].first();
			const auto& ti = tau::get(inner);
			if (!ti.is(tau::wff) || !ti.has_child()) {
				undetermined = true; return;
			}
			const size_t iop = qlt_positive_op<node>(ti[0].value.get_nt());
			if (!qlt_is_comparison_op<node>(iop)) {
				undetermined = true; return;
			}
			accumulate_interval(iop, ti[0].first(), ti[0].second(), true);
			return;
		}
		// NNF converts ¬(x op c) to bf_nXxx(x,c).
		op = qlt_positive_op<node>(op);
		if (!qlt_is_comparison_op<node>(op)) {
			undetermined = true; return;
		}
		// Comparison atom: wff(bf_op(lhs_bf, rhs_bf))
		accumulate_interval(op, t[0].first(), t[0].second(), false);
	};
	collect(body);
	// Symbolic contradiction detection via free-variable endpoints.
	// (fv < var && var < fv)  → empty (fv < fv impossible).
	// (fv <= var && var < fv) → empty (fv <= var < fv impossible).
	// (fv < var && var <= fv) → empty.
	// (var = fv1 && var = fv2) with fv1 != fv2 syntactically → empty.
	// (var = fv && var < fv) → empty.
	// (var = fv && var > fv) → empty.
	// (var = fv && var != fv), (fv <= var <= fv && var != fv) → empty.
	auto has_same = [](const subtree_set<node>& a, const subtree_set<node>& b) {
		for (tref t : a) if (b.contains(t)) return true;
		return false;
	};
	auto pinned_and_excluded = [&] {
		for (tref t : neq_free)
			if (eq_free.contains(t) || (lower_nonstrict.contains(t)
				&& upper_nonstrict.contains(t))) return true;
		return false;
	};
	if (has_same(lower_strict, upper_strict)
	 || has_same(lower_strict, upper_nonstrict)
	 || has_same(lower_nonstrict, upper_strict)
	 || has_same(lower_strict, eq_free)
	 || has_same(upper_strict, eq_free)
	 || pinned_and_excluded())
		acc = qlt::bottom();
	// Two distinct equalities to different free vars → contradictory iff
	// we can't prove they're equal. Stay undetermined in this case.
	if (eq_free.size() > 1) undetermined = true;
	// AN-1: symbolic endpoints are recorded above but never
	// intersected into `acc`, so a non-empty verdict is sound only
	// when they cannot shrink the interval to empty. A one-sided
	// symbolic bound is harmless over (Q,<) iff `acc` is unbounded
	// on that side (a point beyond any finite set of free endpoints
	// always exists). Anything whose truth depends on the ORDER of
	// free endpoints -- bounds on both sides, or an equality
	// combined with any other constraint -- is undetermined, not T:
	// `ex x (a < x && x < b)` is `a < b`, false at a = b.
	if (!undetermined && !acc.is_empty()) {
		const bool has_lower = !lower_strict.empty()
					|| !lower_nonstrict.empty();
		const bool has_upper = !upper_strict.empty()
					|| !upper_nonstrict.empty();
		if (!eq_free.empty()) {
			if (has_lower || has_upper || !acc.is_full())
				undetermined = true;
		} else if (has_lower && has_upper) {
			// Exception: a non-strict cycle through one
			// shared endpoint (fv <= var && var <= fv) is
			// satisfied by var := fv for ANY fv, provided
			// nothing else restricts var. Any other
			// two-sided combination depends on the free
			// endpoints' order.
			if (!(lower_strict.empty()
				&& upper_strict.empty()
				&& lower_nonstrict.size() == 1
				&& upper_nonstrict.size() == 1
				&& upper_nonstrict.contains(
					*lower_nonstrict.begin())
				&& acc.is_full()))
				undetermined = true;
		}
		else if (has_lower && !acc.pieces.back()
					.hi.val.is_pos_inf())
			undetermined = true;
		else if (has_upper && !acc.pieces.front()
					.lo.val.is_neg_inf())
			undetermined = true;
	}
	// A symbolic disequality removes one point: it cannot empty a set with
	// an interior point, but it can empty a point (an equality, the
	// non-strict cycle through one endpoint, or a constant singleton).
	if (!undetermined && !acc.is_empty() && !neq_free.empty()) {
		const bool pinned_sym = !eq_free.empty()
			|| (!lower_nonstrict.empty() && !upper_nonstrict.empty());
		bool has_interior = false;
		for (const auto& piece : acc.pieces)
			if (qlt_sem_cmp(piece.lo.val, piece.hi.val)
				== std::partial_ordering::less)
				has_interior = true;
		if (pinned_sym || !has_interior) undetermined = true;
	}
	if (undetermined) {
		// If we already derived an empty interval symbolically, prefer that
		// (it is a definitive answer; the BA fallback would wrongly say SAT).
		if (acc.is_empty()) return acc;
		return std::nullopt;
	}
	return acc;
}

// qlt variables denote points and qlt constants sets of points. Where a term
// combines a variable x with constants, x reads as the singleton {x}: so
// `c & x != 0` says that x lies in c, `x = c` that c is {x}, and `x = 0`,
// `x = 1` never hold. `<`, `<=`, `>` and `>=` compare points, the typed 0 and
// 1 standing below and above every point.
//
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

// A point strictly between lo and hi (lo < hi), either of which may be
// missing: 0 when it lies there, else the integer nearest to 0, else the
// midpoint.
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

// The simplest rational strictly between lo and hi, either of which may be
// missing, in the order of `simpler` (the least denominator, then the least
// magnitude): 0 when it lies there; else, on the positive side, the least
// integer above lo when it lies below hi, else n + 1/y for n = floor(lo)
// and y the simplest rational between 1/(hi - n) and 1/(lo - n) (the
// Stern-Brocot descent); the negative side is the mirror. Over a
// representation of 64-bit numerators and denominators the descent computes
// in exact_rational::int128 (the 128-bit type that gcc's -Wpedantic and
// clang-cl accept), and nullopt is the result that does not fit one; over a
// representation of exact integers (big_int) it computes in those. A
// template, so that only the branch of the representation at hand is
// compiled.
template <typename rep = decltype(qlt_rational::p)>
inline std::optional<qlt_rational> simplest_between(
	const std::optional<qlt_rational>& lo,
	const std::optional<qlt_rational>& hi)
{
	using num = std::conditional_t<std::is_integral_v<rep>,
		exact_rational::int128, rep>;
	struct frac { num p, q; }; // q > 0
	// the simplest rational of (lo, hi) for 0 <= lo < hi, hi missing for
	// +inf. A loop, not a recursion: the descent takes one round per partial
	// quotient the two ends share, which no bound short of the size of the
	// ends limits (the Fibonacci ratios share one per index), so a depth
	// cap would end a supported request in a refusal. The quotients are kept
	// and folded back once the integer at the bottom is found.
	auto positive = [&](frac l, std::optional<frac> h) -> frac {
		std::vector<num> quotients;
		frac r{ num(0), num(1) };
		for (;;) {
			const num n = l.p / l.q; // floor, l >= 0
			if (!h || (n + 1) * h->q < h->p) {
				r = frac{ n + 1, num(1) };
				break;
			}
			// l and h lie in [n, n + 1]: the answer is n + 1/y
			quotients.push_back(n);
			const frac h_n{ h->p - n * h->q, h->q }; // h - n, in (0, 1]
			const frac l_n{ l.p - n * l.q, l.q };    // l - n, in [0, 1)
			std::optional<frac> y_hi;
			if (l_n.p != num(0)) y_hi = frac{ l_n.q, l_n.p };
			l = frac{ h_n.q, h_n.p };
			h = y_hi;
		}
		for (auto it = quotients.rbegin(); it != quotients.rend(); ++it)
			r = frac{ *it * r.p + r.q, r.p };
		return r;
	};
	auto as_frac = [](const qlt_rational& r) {
		return frac{ num(r.p), num(r.q) };
	};
	const qlt_rational zero(0, 1);
	if ((!lo || *lo < zero) && (!hi || zero < *hi)) return zero;
	std::optional<frac> s;
	bool negative = false;
	if (lo && !(*lo < zero)) {
		s = positive(as_frac(*lo), hi ? std::optional<frac>(as_frac(*hi))
			: std::nullopt);
	} else {
		// hi <= 0: the mirror of (-hi, -lo)
		negative = true;
		const frac mh{ -num(hi->p), num(hi->q) };
		s = positive(mh, lo ? std::optional<frac>(frac{
			-num(lo->p), num(lo->q) }) : std::nullopt);
	}
	if (!s) return std::nullopt;
	const num p = negative ? -s->p : s->p;
	if constexpr (std::is_integral_v<rep>) {
		auto fits = [](num v) {
			return v >= std::numeric_limits<rep>::min()
				&& v <= std::numeric_limits<rep>::max();
		};
		if (!fits(p) || !fits(s->q)) return std::nullopt;
		return qlt_rational((rep) p, (rep) s->q);
	} else return qlt_rational(p, s->q);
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
	const big_int ma = abs(a.p), mb = abs(b.p);
	if (a.q != b.q) return a.q < b.q;
	if (ma != mb) return ma < mb;
	return a.p > b.p;
}

// The qlt constant {v}.
inline qlt point_set(const qlt_rational& v) {
	return qlt{ { { { v, qlt_bound::CLOSED }, { v, qlt_bound::CLOSED } } } };
}

} // namespace qlt_cells_detail

/**
 * @brief The truth of a qlt formula under point values of its variables.
 *
 * Reads Boolean connectives, quantifiers over qlt variables (decided by
 * cells), `=` and `!=` between Boolean combinations of qlt constants,
 * variables and the typed 0 and 1, and the order atoms between variables,
 * constants and the typed 0 and 1 (every point of one side below every point
 * of the other, see qlt_order_holds). A named endpoint is read
 * through its value in @ref named. Anything else, a variable or a name
 * without a value is nullopt.
 */
template<NodeType node>
class qlt_point_eval {
	using tau = tree<node>;
public:
	/// The values of the variables, innermost binding last.
	std::vector<std::pair<tref, qlt_rational>> env;
	/// The values given to named endpoints.
	std::vector<std::pair<std::string, qlt_rational>> named;

	/**
	 * @brief The finite endpoints of the qlt constants @p fm holds, sorted
	 * and without repeats; nullopt when one is inexact or, unless
	 * @p skip_names, a named endpoint, whose position in Q is unknown.
	 */
	static std::optional<std::vector<qlt_rational>> ends_of(tref fm,
		bool skip_names = false)
	{
		std::vector<qlt_rational> ends;
		const bool whole = each_constant(fm, [&](const qlt& q) {
			if (q.inexact) return false;
			for (const auto& piece : q.pieces)
				for (const auto& e : { piece.lo.val, piece.hi.val }) {
					if (e.is_sym() && !skip_names) return false;
					if (e.is_finite()) ends.push_back(e);
				}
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
		each_constant(fm, [&](const qlt& q) {
			for (const auto& piece : q.pieces)
				for (const auto& e : { piece.lo.val, piece.hi.val })
					if (e.is_sym()) names.push_back(e.sym);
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
		std::vector<qlt_rational> pts(ends);
		for (const auto& [_, v] : env) pts.push_back(v);
		for (const auto& [_, v] : named) pts.push_back(v);
		std::sort(pts.begin(), pts.end());
		pts.erase(std::unique(pts.begin(), pts.end()), pts.end());
		return qlt_cells_detail::cells_of(pts);
	}

	/// The truth of @p fm under @ref env and @ref named; nullopt when a
	/// part of it is not read (see the class comment).
	std::optional<bool> holds(tref fm) {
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
		if (op == tau::wff_and || op == tau::wff_or) {
			const bool unit = op == tau::wff_or;
			auto a = holds(c.first());
			if (a && *a == unit) return a;
			auto b = holds(c.second());
			if (b && *b == unit) return b;
			if (!a || !b) return std::nullopt;
			return !unit;
		}
		if (op == tau::wff_imply || op == tau::wff_equiv
			|| op == tau::wff_xor)
		{
			auto a = holds(c.first());
			auto b = holds(c.second());
			if (op == tau::wff_imply && ((a && !*a) || (b && *b)))
				return true;
			if (!a || !b) return std::nullopt;
			if (op == tau::wff_imply) return !*a || *b;
			return (*a == *b) == (op == tau::wff_equiv);
		}
		if (op == tau::wff_ex || op == tau::wff_all)
			return quantified(c.first(), c.second(),
				op == tau::wff_all);
		return compare(static_cast<size_t>(op), c.first(), c.second());
	}

	/// The comparison @p op between the terms @p lhs and @p rhs.
	std::optional<bool> compare(size_t op, tref lhs, tref rhs) const {
		if (op == tau::bf_eq || op == tau::bf_neq) {
			auto a = term(lhs), b = term(rhs);
			if (!a || !b) return std::nullopt;
			const qlt d = *a ^ *b;
			if (d.inexact) return std::nullopt;
			return d.is_empty() == (op == tau::bf_eq);
		}
		bool strict, swap;
		if (op == tau::bf_lt || op == tau::bf_nlt) strict = true, swap = false;
		else if (op == tau::bf_lteq || op == tau::bf_nlteq)
			strict = false, swap = false;
		else if (op == tau::bf_gt || op == tau::bf_ngt)
			strict = true, swap = true;
		else if (op == tau::bf_gteq || op == tau::bf_ngteq)
			strict = false, swap = true;
		else return std::nullopt;
		const bool negate = op == tau::bf_nlt || op == tau::bf_nlteq
			|| op == tau::bf_ngt || op == tau::bf_ngteq;
		auto a = operand(lhs), b = operand(rhs);
		if (!a || !b) return std::nullopt;
		auto h = swap ? qlt_order_holds(*b, *a, strict)
			: qlt_order_holds(*a, *b, strict);
		if (!h) return std::nullopt;
		return *h != negate;
	}

	/// `all var body` when @p universal, `ex var body` otherwise.
	std::optional<bool> quantified(tref var, tref body, bool universal) {
		if (!is_point_var(var)) return std::nullopt;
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

	/**
	 * @brief Calls @p f once per joint position of @p vars over the
	 * endpoints, with a point of it in @ref env; stops when @p f returns
	 * false.
	 * @param vars The qlt variables to place.
	 * @param i Index of the first variable not yet placed (0 from a caller).
	 * @param f Callback returning whether to continue.
	 * @return False when @p f stopped the walk.
	 */
	template <typename F>
	bool each_position(const trefs& vars, size_t i, F&& f) {
		return each_cell(vars, i, env, f);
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
			auto v = tau::get(k).get_ba_constant();
			if (std::holds_alternative<qlt>(v)
				&& !f(std::get<qlt>(v))) return false;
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

	// The innermost value bound to var in env, nullopt when unbound.
	std::optional<qlt_rational> value_of(tref var) const {
		for (auto it = env.rbegin(); it != env.rend(); ++it)
			if (tau::subtree_equals(it->first, var)) return it->second;
		return std::nullopt;
	}

	// e itself, or the value of the named endpoint it names; nullopt for
	// a name without a value.
	std::optional<qlt_rational> value_of(const qlt_rational& e) const {
		if (!e.is_sym()) return e;
		for (const auto& [name, v] : named) if (name == e.sym) return v;
		return std::nullopt;
	}

	// q with each named endpoint at its value.
	std::optional<qlt> resolved(const qlt& q) const {
		bool sym = false;
		for (const auto& p : q.pieces)
			sym = sym || p.lo.val.is_sym() || p.hi.val.is_sym();
		if (!sym) return q;
		qlt r = qlt::bottom();
		for (const auto& p : q.pieces) {
			auto lo = value_of(p.lo.val), hi = value_of(p.hi.val);
			if (!lo || !hi) return std::nullopt;
			if (*hi < *lo) continue;
			r = r | qlt{ { { { *lo, p.lo.bound }, { *hi, p.hi.bound } } } };
		}
		if (r.inexact) return std::nullopt;
		return r;
	}

	// The qlt set a term denotes under env and named; nullopt for a
	// shape not read or an inexact result.
	std::optional<qlt> term(tref n) const {
		const auto& t = tau::get(n);
		if (!t.is(tau::bf) || !t.has_child()) return std::nullopt;
		const auto& c = t[0];
		// the typed 0 and 1 are the rationals 0 and 1
		if (c.is(tau::bf_t)) return qlt_cells_detail::point_set(
			qlt_rational(1, 1));
		if (c.is(tau::bf_f)) return qlt_cells_detail::point_set(
			qlt_rational(0, 1));
		if (c.is(tau::variable)) {
			auto v = value_of(t.first());
			if (!v) return std::nullopt;
			return qlt_cells_detail::point_set(*v);
		}
		if (c.is_ba_constant()) {
			auto v = c.get_ba_constant();
			if (!std::holds_alternative<qlt>(v)) return std::nullopt;
			const qlt& q = std::get<qlt>(v);
			if (q.inexact) return std::nullopt;
			return resolved(q);
		}
		std::optional<qlt> r;
		if (c.is(tau::bf_neg)) {
			if (auto a = term(c.first())) r = ~*a;
		} else if (c.is(tau::bf_and) || c.is(tau::bf_or)
			|| c.is(tau::bf_xor))
		{
			auto a = term(c.first()), b = term(c.second());
			if (a && b) r = c.is(tau::bf_and) ? *a & *b
				: c.is(tau::bf_or) ? *a | *b : *a ^ *b;
		}
		if (!r || r->inexact) return std::nullopt;
		return r;
	}

	// A side of an order atom: the typed 0 or 1, a variable as the set
	// holding its point, a constant with its named endpoints valued, or any
	// other term as the set it denotes, the empty and the full set being
	// the typed 0 and 1 they equal.
	std::optional<qlt_order_side> operand(tref n) const {
		const auto& t = tau::get(n);
		if (!t.is(tau::bf) || !t.has_child()) return std::nullopt;
		const auto& c = t[0];
		if (c.is(tau::variable)) {
			auto v = value_of(t.first());
			if (!v) return std::nullopt;
			return qlt_order_side{ 0,
				qlt_cells_detail::point_set(*v) };
		}
		auto side = qlt_constant_side<node>(c);
		if (!side) {
			auto q = term(n);
			if (!q) return std::nullopt;
			if (q->is_empty()) return qlt_order_side{ -1, {} };
			if (q->is_full()) return qlt_order_side{ 1, {} };
			return qlt_order_side{ 0, std::move(*q) };
		}
		if (side->end) return side;
		auto q = resolved(side->points);
		if (!q) return std::nullopt;
		return qlt_order_side{ 0, std::move(*q) };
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

// body with each meet of two qlt variables compared with 0 read for points:
// `x & y' = 0` is `x = y`, `x & y = 0` is `x != y` and `x' & y' = 0` is F,
// their disequalities the negations.
template<NodeType node>
static tref qlt_point_meets(tref body) {
	using tau = tree<node>;
	// (the variable's bf, complemented) of a bare or complemented variable
	auto operand = [](tref n) -> std::optional<std::pair<tref, bool>> {
		const auto& t = tau::get(n);
		if (!t.is(tau::bf) || !t.has_child()) return std::nullopt;
		bool neg = false;
		tref v = n;
		if (t[0].is(tau::bf_neg)) neg = true, v = t[0].first();
		const auto& vt = tau::get(v);
		if (!vt.is(tau::bf) || !vt.child_is(tau::variable)
			|| !qlt_point_eval<node>::is_point_var(vt.first()))
			return std::nullopt;
		return std::pair{ v, neg };
	};
	subtree_map<node, tref> changes;
	for (tref a : tau::get(body).select_all([](tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::wff) && t.has_child()
			&& (t[0].is(tau::bf_eq) || t[0].is(tau::bf_neq)); }))
	{
		const auto& at = tau::get(a)[0];
		tref l = at.first(), rr = at.second();
		if (tau::get(l).child_is(tau::bf_f)) std::swap(l, rr);
		if (!tau::get(rr).child_is(tau::bf_f)
			|| !tau::get(l).child_is(tau::bf_and)) continue;
		const auto& m = tau::get(l)[0];
		auto u = operand(m.first()), v = operand(m.second());
		if (!u || !v) continue;
		const bool eq = at.is(tau::bf_eq);
		tref out;
		if (u->second && v->second) out = eq ? tau::_F() : tau::_T();
		else if (u->second == v->second)
			out = eq ? tau::build_bf_neq(u->first, v->first)
				: tau::build_bf_eq(u->first, v->first);
		else out = eq ? tau::build_bf_eq(u->first, v->first)
				: tau::build_bf_neq(u->first, v->first);
		changes.emplace(a, out);
	}
	if (changes.empty()) return body;
	return rewriter::replace<node>(body, changes);
}

// `ex var body` (`all var body` when universal) decided by cells, when it has
// the same truth for every value of the other free variables of body and for
// every position of its named endpoints; nullopt otherwise.
template<NodeType node>
static std::optional<bool> qlt_cells_qe(tref var, tref body, bool universal) {
	auto ends = qlt_point_eval<node>::ends_of(body, true);
	if (!ends) return std::nullopt;
	auto params = qlt_point_params<node>(var, body);
	const auto names = qlt_point_eval<node>::names_of(body);
	if (!params) return std::nullopt;
	qlt_point_eval<node> ev(std::move(*ends));
	std::optional<bool> verdict;
	bool decided = true;
	ev.each_naming(names, 0, [&] {
		return ev.each_position(*params, 0, [&] {
			auto v = ev.quantified(var, body, universal);
			if (!v || (verdict && *verdict != *v))
				return decided = false;
			verdict = v;
			return true;
		});
	});
	if (!decided) return std::nullopt;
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

// `ex var body` with one other free variable y, as a formula over y: the
// disjunction, over the maximal runs of cells of y where body holds, of the
// comparisons of y with the run's ends (`a < y && y <= b`, `y = a` for one
// point, no comparison with an infinity). With named endpoints the ends are
// spelled with the names, and the formula stands only when it is spelled the
// same for every position of the names among the finite endpoints. nullptr
// when body has another shape, a cell is undecided or the runs depend on
// where the names lie.
template<NodeType node>
static tref qlt_cells_residual(tref var, tref body) {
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
		return tau::get(tau::bf, { tau::get_ba_constant(
			typename tau::constant(qlt_cells_detail::point_set(v)), type) });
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

// The truth of the comparison op between two terms without variables that
// hold named endpoints, when it is the same for every position of the names
// among the finite endpoints; nullopt otherwise, or when no name occurs.
template<NodeType node>
static std::optional<bool> qlt_named_ground_truth(size_t op, tref lhs,
	tref rhs)
{
	using eval = qlt_point_eval<node>;
	if (!get_free_vars<node>(lhs).empty()
		|| !get_free_vars<node>(rhs).empty()) return std::nullopt;
	auto names = eval::names_of(lhs);
	for (auto& n : eval::names_of(rhs)) names.push_back(std::move(n));
	std::sort(names.begin(), names.end());
	names.erase(std::unique(names.begin(), names.end()), names.end());
	if (names.empty()) return std::nullopt;
	auto l = eval::ends_of(lhs, true), r = eval::ends_of(rhs, true);
	if (!l || !r) return std::nullopt;
	l->insert(l->end(), r->begin(), r->end());
	std::sort(l->begin(), l->end());
	l->erase(std::unique(l->begin(), l->end()), l->end());
	eval ev(std::move(*l));
	std::optional<bool> verdict;
	bool decided = true;
	ev.each_naming(names, 0, [&] {
		auto v = ev.compare(op, lhs, rhs);
		if (!v || (verdict && *verdict != *v)) return decided = false;
		verdict = v;
		return true;
	});
	if (!decided) return std::nullopt;
	return verdict;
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

// True when body is a conjunction of disequations `var != t` with t free of
// var. Such a body excludes finitely many points from infinitely many, so
// `ex var body` holds.
template<NodeType node>
static bool qlt_only_excludes(tref var, tref body) {
	using tau = tree<node>;
	auto is_bare_var = [&](tref side) {
		const auto& t = tau::get(side);
		return t.child_is(tau::variable)
			&& tau::get(t.first()) == tau::get(var);
	};
	bool any = false;
	std::function<bool(tref)> check = [&](tref n) {
		const auto& t = tau::get(n);
		if (t.equals_T()) return true;
		if (!t.is(tau::wff) || !t.has_child()) return false;
		if (t[0].is(tau::wff_and))
			return check(t[0].first()) && check(t[0].second());
		const tree<node>* at = &t[0];
		if (t[0].is(tau::wff_neg)) {
			const auto& ti = tau::get(t[0].first());
			if (!ti.is(tau::wff) || !ti.has_child()
				|| !ti[0].is(tau::bf_eq)) return false;
			at = &ti[0];
		} else if (!t[0].is(tau::bf_neq)) return false;
		tref lhs = at->first(), rhs = at->second();
		const bool in_l = contains<node>(lhs, var);
		const bool in_r = contains<node>(rhs, var);
		if (in_l == in_r || !is_bare_var(in_l ? lhs : rhs)) return false;
		return any = true;
	};
	return check(body) && any;
}

// The omcat_qe capability: answers satisfiability rather than handing core the
// interval, which stays qlt's own. body is either a bare existential scoped
// conjunction or a wff_ex/wff_all node binding var, whose quantifier decides
// which end of the interval is asked about; a binder of another variable is
// a conjunct of the former. Without a determined interval the cells decide
// (see qlt_point_eval); nullopt means the truth depends on the other
// variables in a way neither reads.
template<NodeType node>
static std::optional<bool> qlt_omcat_qe(tref var, tref body) {
	bool universal = false;
	tref inner = qlt_binder_body<node>(var, body, &universal);
	inner = qlt_point_meets<node>(inner);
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
	if (auto r = qlt_cells_qe<node>(var, inner, universal)) return r;
	if (!universal && qlt_only_excludes<node>(var, inner)) return true;
	return std::nullopt;
}

// True when term denotes a point: a variable, a constant (a rational or a
// named point), or the typed 0 or 1 (the rationals 0 and 1).
template<NodeType node>
static bool qlt_is_point_term(tref term) {
	using tau = tree<node>;
	const auto& t = tau::get(term);
	if (!t.is(tau::bf) || !t.has_child()) return false;
	if (t[0].is(tau::variable)) return true;
	if (qlt_rational_of<node>(t[0]).has_value()) return true;
	if (!t[0].is_ba_constant()) return false;
	auto v = t[0].get_ba_constant();
	if (!std::holds_alternative<qlt>(v)) return false;
	const auto& ps = std::get<qlt>(v).pieces;
	return ps.size() == 1 && ps[0].lo == ps[0].hi
		&& ps[0].lo.bound == qlt_bound::CLOSED
		&& ps[0].lo.val.is_sym();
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
	std::vector<std::pair<tref, bool>> lower, upper; // (term, strict)
	auto is_bare_var = [&](tref side) {
		const auto& st = tau::get(side);
		return st.is(tau::bf) && st.has_child()
			&& tau::get(st.first()) == tau::get(var);
	};
	auto is_point = [](tref term) { return qlt_is_point_term<node>(term); };
	// A bound on var read off one atom, normalised to `var op other` with
	// op among <, <=, >, >= and =; nullopt for any other atom. A
	// bound must be a point: against a constant holding several points the
	// order reads every one of them.
	struct bound { typename node::T op; tref other; };
	auto read_bound = [&](tref n) -> std::optional<bound> {
		const auto& t = tau::get(n);
		if (!t.is(tau::wff) || !t.has_child()) return std::nullopt;
		size_t op = t[0].value.get_nt();
		bool negate = false;
		const tree<node>* at = &t[0];
		if (op == tau::wff_neg) {
			const auto& ti = tau::get(t[0].first());
			if (!ti.is(tau::wff) || !ti.has_child()) return std::nullopt;
			at = &ti[0];
			op = ti[0].value.get_nt();
			negate = true;
		}
		op = qlt_positive_op<node>(op);
		if (op == tau::bf_eq && negate) return std::nullopt;
		if (op != tau::bf_lt && op != tau::bf_lteq && op != tau::bf_eq
			&& op != tau::bf_gt && op != tau::bf_gteq) return std::nullopt;
		tref lhs = at->first(), rhs = at->second();
		const bool in_l = contains<node>(lhs, var);
		const bool in_r = contains<node>(rhs, var);
		if (in_l == in_r) return std::nullopt;
		if (!is_bare_var(in_l ? lhs : rhs)) return std::nullopt;
		tref other = in_l ? rhs : lhs;
		if (!is_point(other)) return std::nullopt;
		// Normalise to `var op other`.
		if (in_r) op = qlt_swapped_op<node>(op);
		if (negate) op = qlt_negated_op<node>(op);
		return bound{ static_cast<size_t>(op), other };
	};
	trefs conjs;
	std::function<void(tref)> flatten = [&](tref n) {
		const auto& t = tau::get(n);
		if (t.is(tau::wff) && t.has_child()
			&& t[0].value.nt == tau::wff_and)
			flatten(t[0].first()), flatten(t[0].second());
		else conjs.push_back(n);
	};
	flatten(inner);
	// ex var (var = t && phi) == phi[var := t], and t <= var <= t is var = t.
	// The pin must not be rebound inside the scope, or substituting it there
	// would capture it. Nor may it read a stream at the current step (`o1[t]`)
	// when var occurs under a temporal operator of the scope, which binds the
	// time anew: there `t` names another step. Nor any stream when var occurs
	// under `A` or `E`, which read it on another path, and no pin is put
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
	trefs le, ge;
	for (tref c : conjs) {
		auto b = read_bound(c);
		if (!b) continue;
		tref pin = nullptr;
		if (b->op == tau::bf_eq) pin = b->other;
		else if (b->op == tau::bf_lteq) {
			for (tref g : ge) if (tau::get(g) == tau::get(b->other)) pin = g;
			le.push_back(b->other);
		} else if (b->op == tau::bf_gteq) {
			for (tref l : le) if (tau::get(l) == tau::get(b->other)) pin = l;
			ge.push_back(b->other);
		}
		if (pin && is_point(pin) && !rebinds(pin)
			&& !moves_witness_out_of_context<node>(var, pin, inner))
		{
			subtree_map<node, tref> changes;
			for (tref occ : tau::get(inner).select_all(is_bare_var))
				changes.emplace(occ, pin);
			return rewriter::replace<node>(inner, changes);
		}
	}
	// The c of a disequality `var != c`, spelled `var != c` or `!(var = c)`.
	auto read_excluded = [&](tref n) -> tref {
		const auto& t = tau::get(n);
		if (!t.is(tau::wff) || !t.has_child()) return nullptr;
		const tree<node>* at = &t[0];
		if (t[0].is(tau::wff_neg)) {
			const auto& ti = tau::get(t[0].first());
			if (!ti.is(tau::wff) || !ti.has_child()
				|| !ti[0].is(tau::bf_eq)) return nullptr;
			at = &ti[0];
		} else if (!t[0].is(tau::bf_neq)) return nullptr;
		tref lhs = at->first(), rhs = at->second();
		const bool in_l = contains<node>(lhs, var);
		const bool in_r = contains<node>(rhs, var);
		if (in_l == in_r || !is_bare_var(in_l ? lhs : rhs)) return nullptr;
		return in_l ? rhs : lhs;
	};
	trefs excluded;
	for (tref c : conjs) {
		if (tau::get(c).equals_T()) continue;
		if (auto b = read_bound(c); b && b->op != tau::bf_eq) {
			if (b->op == tau::bf_lt || b->op == tau::bf_lteq)
				upper.emplace_back(b->other, b->op == tau::bf_lt);
			else lower.emplace_back(b->other, b->op == tau::bf_gt);
			continue;
		}
		tref e = read_excluded(c);
		if (!e) return nullptr;
		excluded.push_back(e);
	}
	// Bounds on one side only: the order has no ends, so infinitely many
	// points satisfy them, whatever finitely many points are excluded.
	if (lower.empty() || upper.empty()) return tau::_T();
	if (!excluded.empty()) {
		// With every bound of one side strict the interval is open there,
		// so it is empty or infinite and the excluded points do not matter.
		const bool open_side = std::ranges::all_of(lower,
				[](const auto& b) { return b.second; })
			|| std::ranges::all_of(upper,
				[](const auto& b) { return b.second; });
		if (open_side && (lower.size() > 1 || upper.size() > 1)) {
			trefs out;
			for (const auto& [l, ls] : lower)
				for (const auto& [u, us] : upper)
					out.push_back(tau::build_bf_lt(l, u));
			return tau::build_wff_and(out);
		}
		// One side a single closed bound p: the interval is non-empty
		// when every bound of the other side is below p (strictly for a
		// strict one), and it holds more than p when every one is
		// strictly below p; with only p left, p must not be excluded.
		auto single_closed = [&](const auto& one, const auto& many,
			bool one_is_upper) -> tref
		{
			const auto& [p, ps] = one.front();
			trefs nonempty, wide, kept;
			for (const auto& [q, qs] : many) {
				nonempty.push_back(one_is_upper
					? (qs ? tau::build_bf_lt(q, p)
						: tau::build_bf_lteq(q, p))
					: (qs ? tau::build_bf_lt(p, q)
						: tau::build_bf_lteq(p, q)));
				wide.push_back(one_is_upper ? tau::build_bf_lt(q, p)
					: tau::build_bf_lt(p, q));
			}
			for (tref e : excluded) kept.push_back(tau::build_bf_neq(p, e));
			return tau::build_wff_and(tau::build_wff_and(nonempty),
				tau::build_wff_or(tau::build_wff_and(wide),
					tau::build_wff_and(kept)));
		};
		if (upper.size() == 1 && !upper.front().second
			&& lower.size() > 1)
			return single_closed(upper, lower, true);
		if (lower.size() == 1 && !lower.front().second
			&& upper.size() > 1)
			return single_closed(lower, upper, false);
		if (lower.size() != 1 || upper.size() != 1) return nullptr;
		const auto& [l, ls] = lower.front();
		const auto& [u, us] = upper.front();
		if (ls || us) return tau::build_bf_lt(l, u);
		// L = U is the single-point case: L must be a point for `L != c`
		// to be all it takes.
		const auto& lt = tau::get(l);
		if (!lt.is(tau::bf) || !lt.has_child()
			|| !(lt[0].is(tau::variable) || lt[0].is_ba_constant()))
			return nullptr;
		trefs point{ tau::build_bf_eq(l, u) };
		for (tref e : excluded) point.push_back(tau::build_bf_neq(l, e));
		return tau::build_wff_or(tau::build_bf_lt(l, u),
			tau::build_wff_and(point));
	}
	trefs out;
	for (const auto& [l, ls] : lower)
		for (const auto& [u, us] : upper)
			out.push_back(ls || us ? tau::build_bf_lt(l, u)
				: tau::build_bf_lteq(l, u));
	return tau::build_wff_and(out);
}

// Test-point (Ferrante-Rackoff) elimination for the dense order without
// endpoints: the complete procedure behind the fast paths above, so that an
// existential over points never stays standing for want of a rule. For body
// a Boolean combination of formulas without var and of atoms `var op r`
// (op among <, <=, >, >=, =, != and their negations, r a point other than
// var, see qlt_is_point_term), with T the set of those r,
//   ex var phi  ==  phi[-inf]  \/  \/_{t in T} (phi[t] \/ phi[t+])
// A witness lies below every term, at a term t, or in the open gap just
// above some term t and below the next one; every atom has one truth on
// each of these, and density with the absence of endpoints makes each
// non-empty. At -inf `var < r` holds and `var > r` and `var = r` do not;
// at t+ `var < r` reads `t < r`, `var > r` reads `r <= t` and `var = r` is
// F; at t an atom reads `t op r`. Conjuncts without var are kept once
// outside the disjunction. nullptr when var occurs anywhere else: under a
// binder or a temporal operator (whose terms read other scopes or steps), in
// a compound term, or beside a term that is no point (against a set the
// order reads every one of its points, so its truth changes at two ends).
template<NodeType node>
static tref qlt_test_point_residual(tref var, tref body) {
	using tau = tree<node>;
	tref inner = qlt_binder_body<node>(var, body);
	auto is_bare_var = [&](tref side) {
		const auto& st = tau::get(side);
		return st.is(tau::bf) && st.has_child()
			&& tau::get(st.first()) == tau::get(var);
	};
	auto same = [](tref a, tref b) { return tau::get(a) == tau::get(b); };
	// The atom n as (op, r) for `var op r`, op positive; nullopt when n is
	// no comparison or var is not one bare side of it.
	auto read_atom = [&](tref n) -> std::optional<std::pair<size_t, tref>> {
		const auto& t = tau::get(n);
		if (!t.is(tau::wff) || !t.has_child()) return std::nullopt;
		size_t op = qlt_positive_op<node>(t[0].value.get_nt());
		if (!qlt_is_comparison_op<node>(op)) return std::nullopt;
		tref lhs = t[0].first(), rhs = t[0].second();
		const bool in_l = contains<node>(lhs, var);
		const bool in_r = contains<node>(rhs, var);
		if (in_l == in_r || !is_bare_var(in_l ? lhs : rhs))
			return std::nullopt;
		tref other = in_l ? rhs : lhs;
		if (!qlt_is_point_term<node>(other)) return std::nullopt;
		if (in_r) op = qlt_swapped_op<node>(op);
		return std::pair{ op, other };
	};
	auto is_connective = [](size_t op) {
		return op == tau::wff_and || op == tau::wff_or
			|| op == tau::wff_neg || op == tau::wff_imply
			|| op == tau::wff_rimply || op == tau::wff_equiv
			|| op == tau::wff_xor || op == tau::wff_conditional;
	};
	trefs terms;
	std::function<bool(tref)> scan = [&](tref n) {
		if (!contains<node>(n, var)) return true;
		const auto& t = tau::get(n);
		if (!t.is(tau::wff) || !t.has_child()) return false;
		if (is_connective(t[0].value.get_nt())) {
			for (tref c : t[0].get_children())
				if (!scan(c)) return false;
			return true;
		}
		auto a = read_atom(n);
		if (!a) return false;
		if (std::ranges::none_of(terms,
			[&](tref u) { return same(u, a->second); }))
			terms.push_back(a->second);
		return true;
	};
	trefs conjs, keep, mine;
	std::function<void(tref)> flatten = [&](tref n) {
		const auto& t = tau::get(n);
		if (t.is(tau::wff) && t.has_child()
			&& t[0].value.nt == tau::wff_and)
			flatten(t[0].first()), flatten(t[0].second());
		else conjs.push_back(n);
	};
	flatten(inner);
	for (tref c : conjs)
		(contains<node>(c, var) ? mine : keep).push_back(c);
	for (tref c : mine) if (!scan(c)) return nullptr;
	// The test point: -inf, a term t, or t+ just above it.
	enum class at { minus_inf, term, above };
	auto neg = [](tref a) {
		if (a == tau::_T()) return tau::_F();
		if (a == tau::_F()) return tau::_T();
		return tau::build_wff_neg(a);
	};
	auto atom_at = [&](size_t op, tref r, at where, tref t) -> tref {
		const bool below = op == tau::bf_lt || op == tau::bf_lteq;
		if (where == at::minus_inf) {
			if (below || op == tau::bf_neq) return tau::_T();
			return tau::_F();
		}
		if (where == at::above) {
			if (op == tau::bf_eq) return tau::_F();
			if (op == tau::bf_neq) return tau::_T();
			if (below) return same(t, r) ? tau::_F()
				: tau::build_bf_lt(t, r);
			return same(t, r) ? tau::_T() : tau::build_bf_lteq(r, t);
		}
		if (same(t, r)) return (op == tau::bf_lteq || op == tau::bf_gteq
			|| op == tau::bf_eq) ? tau::_T() : tau::_F();
		if (op == tau::bf_lt) return tau::build_bf_lt(t, r);
		if (op == tau::bf_lteq) return tau::build_bf_lteq(t, r);
		if (op == tau::bf_gt) return tau::build_bf_lt(r, t);
		if (op == tau::bf_gteq) return tau::build_bf_lteq(r, t);
		if (op == tau::bf_eq) return tau::build_bf_eq(t, r);
		return tau::build_bf_neq(t, r);
	};
	// n with var at the test point, read through the connectives scan
	// accepted.
	std::function<tref(tref, at, tref)> subst = [&](tref n, at where,
		tref t) -> tref
	{
		if (!contains<node>(n, var)) return n;
		const auto& c = tau::get(n)[0];
		const auto op = c.value.get_nt();
		if (!is_connective(op)) {
			auto a = read_atom(n);
			return atom_at(a->first, a->second, where, t);
		}
		if (op == tau::wff_neg) return neg(subst(c.first(), where, t));
		tref a = subst(c.first(), where, t);
		tref b = subst(c.second(), where, t);
		if (op == tau::wff_and) return tau::build_wff_and(a, b);
		if (op == tau::wff_or) return tau::build_wff_or(a, b);
		if (op == tau::wff_imply) return tau::build_wff_or(neg(a), b);
		if (op == tau::wff_rimply) return tau::build_wff_or(a, neg(b));
		if (op == tau::wff_conditional) {
			tref e = subst(c.third(), where, t);
			return tau::build_wff_or(tau::build_wff_and(a, b),
				tau::build_wff_and(neg(a), e));
		}
		tref same_truth = tau::build_wff_or(tau::build_wff_and(a, b),
			tau::build_wff_and(neg(a), neg(b)));
		return op == tau::wff_equiv ? same_truth : neg(same_truth);
	};
	auto phi_at = [&](at where, tref t) {
		trefs out;
		for (tref c : mine) out.push_back(subst(c, where, t));
		return tau::build_wff_and(out);
	};
	trefs cases{ phi_at(at::minus_inf, nullptr) };
	for (tref t : terms) {
		cases.push_back(phi_at(at::term, t));
		cases.push_back(phi_at(at::above, t));
	}
	keep.push_back(tau::build_wff_or(cases));
	return tau::build_wff_and(keep);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__QLT__QLT_QE_TMPL_H__
