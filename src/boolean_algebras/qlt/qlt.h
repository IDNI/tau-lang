// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__QLT__QLT_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__QLT__QLT_H__

#include <compare>
#include <vector>
#include <string>
#include <optional>
#include <algorithm>
#include <functional>
#include <sstream>
#include <numeric>
#include <charconv>
#include <cstdint>

#include "utility/hashing.h"
#include "boolean_algebras/big_int.h"
#include "tau_string_hash.h"


#include "tau_tree.h"
#include "ba_constants.h"
#include "splitter_types.h"
#include "boolean_algebras/qlt/parser/qlt_parser.generated.h"

namespace idni::tau_lang {

/**
 * @brief Cap on the data atoms the omcat (qlt) T3 encodings accept: the
 * A/B/D skeletons and the semantic PWR compute `1 << K` and enumerate 2^K
 * masks, so K is bounded here. Above the cap the default
 * ABA-oracle path decides instead. Bound to the option `qlt-t3-cap`;
 * clamped to 30 (a signed shift is undefined at 31); 0 = unlimited within
 * that bound.
 */
inline size_t qlt_t3_encoding_cap = 20;

/**
 * @brief Cap on the output-position combinations the constant-output fast
 * path in front of Algorithm B enumerates (LA-10): |T1|^outputs candidate
 * constant assignments, each checked with `ltlfilt`. Above it the fast
 * path declines and Algorithm B decides. Bound to the option
 * `qlt-const-output-max`; 0 = unlimited.
 */
inline size_t qlt_const_output_max = 100;

/**
 * @brief Cap on the formula instances one decision by cells evaluates (the
 * quantifier elimination, the comparisons over named endpoints and the point
 * solver); past it the decision is left open. Bound to the option
 * `qlt-cells-budget`; 0 = unlimited.
 */
inline size_t qlt_cells_budget = 1 << 16;

/**
 * @brief Cap on the other free variables, and on the named endpoints, a
 * decision by cells ranges over; above it the decision is left open. Bound
 * to the option `qlt-cells-max-params`; 0 = unlimited.
 */
inline size_t qlt_cells_max_params = 2;

/// Effective T3 atom cap: `qlt_t3_encoding_cap` bounded by 30.
inline int qlt_t3_encoding_cap_effective() {
	const size_t hard = 30;
	const size_t cap = qlt_t3_encoding_cap;
	if (cap == 0 || cap > hard) return (int) hard;
	return (int) cap;
}


/** @brief Type tree of the qlt type. */
template <NodeType node> tref qlt_type();
/** @brief Type id of the qlt type. */
template <NodeType node> size_t qlt_type_id();


// Type definitions for qlt (Q,<)


// -----------------------------------------------------------------------------
// qlt — the theory (Q, <).
//
// qlt is NOT a Boolean algebra.  It is the first-order theory of the
// dense linear order without endpoints over the rationals, which is
// ω-categorical (all countable models are isomorphic) and admits
// quantifier elimination (the latter does not follow from the former).  The project supports it because of ω-categoricity,
// not because it is a BA.  A qlt variable or stream denotes one rational
// POINT; a qlt constant denotes a definable subset of Q, held as a finite
// normalised union of intervals.  Where a term combines a variable x with
// constants, x reads as the singleton {x}: `c & x != 0` says x lies in c,
// `x = c` that c is {x}, and `x = 0`, `x = 1` never hold.  Quantifiers over
// qlt variables are eliminated by qlt_qe.tmpl.h and solved by
// qlt_solver.tmpl.h with that reading.
//
// Interval endpoints are exact rationals p/q of any size (big_int numerator,
// positive denominator, reduced by gcd), together with a bound_type flag for
// each end:
//   OPEN   — endpoint not included
//   CLOSED — endpoint included
// Additionally we allow +inf / -inf (represented with special sentinels).
// -----------------------------------------------------------------------------

/// Whether an interval endpoint belongs to the interval.
enum class qlt_bound : uint8_t { OPEN = 0, CLOSED = 1 };

/**
 * @brief A rational number endpoint for qlt intervals.
 *
 * Three kinds:
 *   - Specific rational: sym empty, not inf  (p/q in reduced form, q > 0)
 *   - ±infinity:         sym empty, pos_inf/neg_inf set
 *   - Named constant:    sym non-empty — an uninterpreted constant whose
 *                        position in Q is unknown.  Named constants are placed
 *                        AFTER +inf in the normalisation order (lex by name) so
 *                        the sorting/merging algorithm keeps symbolic pieces
 *                        isolated from specific-rational pieces.
 */
struct qlt_rational {
	/// Numerator and denominator of a specific rational.
	big_int p = 0, q = 1; // value = p/q, q > 0, normalised by gcd
	/// +inf when set (and sym is empty).
	bool pos_inf = false;
	/// -inf when set (and sym is empty).
	bool neg_inf = false;
	/// Name of a named constant; empty otherwise.
	std::string sym; // non-empty → named/uninterpreted constant

	/// The rational 0.
	qlt_rational() = default;
	/// The rational p_/q_, normalised; q_ must not be 0.
	qlt_rational(big_int p_, big_int q_)
		: p(std::move(p_)), q(std::move(q_)) { normalise(); }

	/// +inf.
	static qlt_rational make_pos_inf() { qlt_rational r; r.pos_inf = true; return r; }
	/// -inf.
	static qlt_rational make_neg_inf() { qlt_rational r; r.neg_inf = true; return r; }
	/// The named constant @p name.
	static qlt_rational make_sym(const std::string& name) {
		qlt_rational r; r.sym = name; return r;
	}

	/// True for a named constant.
	bool is_sym()     const { return !sym.empty(); }
	/// True for +inf.
	bool is_pos_inf() const { return pos_inf && sym.empty(); }
	/// True for -inf.
	bool is_neg_inf() const { return neg_inf && sym.empty(); }
	/// True for a specific rational.
	bool is_finite()  const { return !pos_inf && !neg_inf && sym.empty(); }

	/// Make q positive and reduce p/q by their gcd; a named constant is left
	/// as is.
	void normalise();

	/// Equal names for named constants, equal infinities, or equal p/q.
	bool operator==(const qlt_rational& o) const;
	/// Negation of operator==.
	bool operator!=(const qlt_rational& o) const { return !(*this == o); }

	/// Total order for normalisation: -inf < finite < +inf < sym (lex).
	/// For symbolic endpoints this is purely a canonical order — it does NOT
	/// imply a semantic ordering relative to specific rationals.  Use
	/// `qlt_sem_cmp` (below) wherever the *semantic* order is meant: read as
	/// semantic, this one makes `{c} & ~{c}` evaluate to `(c,+inf)`. Finite
	/// values compare exactly, by their cross products.
	bool operator<(const qlt_rational& o) const;
	/// Canonical order, see operator<.
	bool operator<=(const qlt_rational& o) const { return !(o < *this); }
	/// Canonical order, see operator<.
	bool operator>(const qlt_rational& o) const  { return o < *this; }
	/// Canonical order, see operator<.
	bool operator>=(const qlt_rational& o) const { return !(*this < o); }

	/// Midpoint between two finite rationals: (p1/q1 + p2/q2) / 2, exactly.
	qlt_rational midpoint(const qlt_rational& o) const;
	/// The simplest rational strictly between two finite rationals, this
	/// one below @p o: the one of least denominator, which is the integer
	/// nearest to 0 when integers lie there and else the fraction their
	/// continued fractions give. A point taken this way stays small when a
	/// gap is narrowed step after step, where a midpoint doubles its
	/// denominator each time. Iterative, one division per partial quotient.
	/// nullopt when this is not below @p o or either is not finite.
	std::optional<qlt_rational> simplest_between(const qlt_rational& o) const;
	/// Sum of two finite rationals, exactly.
	qlt_rational add(const qlt_rational& o) const;

	/// The name, `+inf`, `-inf`, `p` or `p/q`.
	std::string to_string() const;

	/// Parse a rational from a string: integer, p/q, decimal (`0.45`, `.5`,
	/// `5.`), +inf/inf/-inf, or identifier. Identifiers (letter/underscore
	/// start, alnum/underscore body) are parsed as named (uninterpreted)
	/// constants. Surrounding whitespace is ignored.
	/// @return Whether @p s parsed; @p out is written only on success.
	static bool parse(const std::string& s, qlt_rational& out);
};

/// An endpoint of an interval: a rational with open/closed bound
struct qlt_endpoint {
	/// The endpoint's value.
	qlt_rational val;
	/// Whether the endpoint belongs to the interval.
	qlt_bound    bound; // OPEN or CLOSED

	/// The open endpoint at 0.
	qlt_endpoint() : val(), bound(qlt_bound::OPEN) {}
	/// The endpoint @p v with bound @p b.
	qlt_endpoint(qlt_rational v, qlt_bound b) : val(v), bound(b) {}

	/// Structural equality of value and bound.
	bool operator==(const qlt_endpoint& o) const {
		return val == o.val && bound == o.bound;
	}
};

/// A single interval piece
struct qlt_piece {
	/// Lower and upper endpoint.
	qlt_endpoint lo, hi;
	/// Structural equality of both endpoints.
	bool operator==(const qlt_piece& o) const {
		return lo == o.lo && hi == o.hi;
	}
};

// --- free function declarations ---

/// Semantic order of two endpoint values, as opposed to the canonical order of
/// `qlt_rational::operator<`.  A named constant denotes an unknown rational, so
/// only three facts about it are decidable: it is above -inf, below +inf, and
/// equal to itself.  Everything else -- a named constant against a specific
/// rational, or against a differently-named constant -- is genuinely unknown
/// and is reported as `unordered`.
std::partial_ordering qlt_sem_cmp(const qlt_rational& a, const qlt_rational& b);
/// True when @p x is above the lower endpoint @p lo (on it, if closed);
/// false whenever a named constant is involved.
bool qlt_above_lo(const qlt_endpoint& lo, const qlt_rational& x);
/// True when @p x is below the upper endpoint @p hi (on it, if closed);
/// false whenever a named constant is involved.
bool qlt_below_hi(const qlt_endpoint& hi, const qlt_rational& x);
/// True when upper endpoint @p a is semantically below @p b, or at the same
/// value but open where @p b is closed; false when undecidable.
bool qlt_hi_less(const qlt_endpoint& a, const qlt_endpoint& b);
/// The intersection endpoints: the tighter lower (qlt_lo_max) or upper
/// (qlt_hi_min) endpoint.  `nullopt` means the two endpoints are not
/// semantically comparable (see qlt_sem_cmp), so no exact answer exists;
/// callers over-approximate rather than invent one.
std::optional<qlt_endpoint> qlt_lo_max(const qlt_endpoint& a, const qlt_endpoint& b);
/// See qlt_lo_max.
std::optional<qlt_endpoint> qlt_hi_min(const qlt_endpoint& a, const qlt_endpoint& b);
/// The looser of two upper endpoints (for a union); @p a when undecidable.
qlt_endpoint qlt_hi_max(const qlt_endpoint& a, const qlt_endpoint& b);
/// True when @p p is provably empty; a piece whose emptiness is undecidable
/// counts as non-empty (over-approximation).
bool qlt_piece_empty(const qlt_piece& p);
/// True when the pieces provably share a point; undecidable is false.
bool qlt_pieces_overlap(const qlt_piece& a, const qlt_piece& b);
/// True when @p a ends where @p b starts, at the same value, with at least
/// one of the two touching endpoints closed.
bool qlt_pieces_adjacent(const qlt_piece& a, const qlt_piece& b);
/// True when the pieces overlap or are adjacent and their union is
/// representable (both lower and both upper endpoints comparable).
bool qlt_pieces_mergeable(const qlt_piece& a, const qlt_piece& b);
/// Union of two mergeable pieces (see qlt_pieces_mergeable).
qlt_piece qlt_merge(const qlt_piece& a, const qlt_piece& b);
/// Intersection of two pieces; `nullopt` when the result is empty.  When the
/// endpoints are not comparable the intersection is over-approximated by the
/// symbolic operand (see the definition in qlt.cpp).
std::optional<qlt_piece> qlt_piece_intersect(const qlt_piece& a, const qlt_piece& b);

// -----------------------------------------------------------------------------
// qlt: finite normalised union of intervals
// -----------------------------------------------------------------------------

/**
 * @brief A qlt constant: a definable subset of Q held as a finite
 * normalised union of interval pieces.
 */
struct qlt {
	/// The interval pieces.
	std::vector<qlt_piece> pieces; // sorted by lo, disjoint, normalised
	/// Set when `pieces` OVER-approximates the true set: an intersection
	/// whose endpoint comparison was undecidable kept a whole operand
	/// (qlt_piece_intersect), or a piece's emptiness is undecidable
	/// (qlt_piece_empty). The flag propagates through `|` and `&`, and
	/// `operator~` returns `top` for an inexact value: complementing an
	/// over-approximation exactly would UNDER-approximate, so that
	/// `x = {c} && ~({c} & [0,1])` would reach a wrong UNSAT. Structural
	/// equality ignores the flag (it compares the representation).
	bool inexact = false;

	/// The empty set.
	static qlt bottom() { return {}; }
	/// All of Q, the single piece (-inf, +inf).
	static qlt top();

	/// True when there is no piece.
	bool is_empty() const { return pieces.empty(); }
	/// True when the value is the single piece (-inf, +inf).
	///
	/// Structural, so it can under-report.  With symbolic endpoints
	/// `normalise` cannot always merge (the union of two pieces whose relative
	/// order is unknown is not representable), so a value covering all of Q may
	/// still be held as several pieces.  For the same reason `==` and hence
	/// associativity of `|` are structural, not semantic, once named constants
	/// are involved.
	bool is_full() const;

	/// Structural equality of the pieces; ignores `inexact`.
	bool operator==(const qlt& o) const { return pieces == o.pieces; }
	/// Negation of operator==.
	bool operator!=(const qlt& o) const { return !(*this == o); }
	/// Against `true`: is_full(); against `false`: is_empty().
	bool operator==(bool b) const { return b ? is_full() : is_empty(); }
	/// Negation of operator==(bool).
	bool operator!=(bool b) const { return !(*this == b); }
	/// Canonical order: by piece count, then piece by piece in the canonical
	/// endpoint order; ignores `inexact`.
	bool operator<(const qlt& o) const;
	/// Three-way form of operator== and operator<.
	std::strong_ordering operator<=>(const qlt& o) const;

	/// Union, normalised; inexact if either operand is.
	qlt operator|(const qlt& o) const;
	/// Pairwise intersection of the pieces, normalised; inexact if either
	/// operand is or an intersection had to be over-approximated.
	qlt operator&(const qlt& o) const;
	/// Complement; an inexact `top` for an inexact value and when the pieces
	/// cannot be placed in the order of Q (qlt_pieces_unordered).
	qlt operator~() const;
	/// Symmetric difference, `(a | b) & ~(a & b)`.
	qlt operator^(const qlt& o) const;
	/// `bot`, `top`, or the pieces joined by ` | ` (a closed singleton as its
	/// value alone).
	std::string to_string() const;

private:
	/// Drop the empty pieces, sort, and merge what is mergeable.
	static qlt normalise(std::vector<qlt_piece> ps);
};

/// True when the emptiness of @p p cannot be decided (a symbolic endpoint
/// against an incomparable one); such a piece is kept as non-empty, which
/// over-approximates (see qlt_piece_empty).
bool qlt_piece_emptiness_undecidable(const qlt_piece& p);

/// True when the pieces of @p q cannot be placed in the order of Q: a piece's
/// emptiness, or the order of two consecutive pieces, depends on a named
/// endpoint. Such a value is exact as a set but cannot be complemented.
bool qlt_pieces_unordered(const qlt& q);

/// The rational of @p q when @p q is exactly one closed, finite point;
/// nullopt otherwise. An inexact value is refused: it over-approximates its
/// set, so the one point it holds may stand for the empty set
/// (`~([a,a] | 0) & 3` is the point 3 unless a is 3).
inline std::optional<qlt_rational> qlt_point_of(const qlt& q) {
	if (q.inexact || q.pieces.size() != 1) return std::nullopt;
	const qlt_piece& p = q.pieces[0];
	if (!p.lo.val.is_finite() || p.lo.val != p.hi.val
		|| p.lo.bound != qlt_bound::CLOSED
		|| p.hi.bound != qlt_bound::CLOSED) return std::nullopt;
	return p.lo.val;
}

/// True when @p q is a value of the type qlt: one closed point, a rational
/// or a named point (the constant pool asserts it on every interning).
inline bool tau_constant_is_value(const qlt& q) {
	return !q.inexact && q.pieces.size() == 1
		&& q.pieces[0].lo == q.pieces[0].hi
		&& q.pieces[0].lo.bound == qlt_bound::CLOSED
		&& (q.pieces[0].lo.val.is_finite() || q.pieces[0].lo.val.is_sym());
}

// --- stream output ---
/// Print `q.to_string()` to @p os.
std::ostream& operator<<(std::ostream& os, const qlt& q);

// --- parsing helpers (called from templates in qlt.tmpl.h) ---
/// The rational a numeral stands for: an integer, a fraction `p/q`, a
/// decimal or an exponent form, with an optional sign, exact at any size
/// (`3`, `-1/2`, `0.45`, `2e-3`); nullopt for any other text, a name or an
/// infinity included. The entry point for a numeral written without braces.
std::optional<qlt_rational> qlt_rational_from_numeral(const std::string& text);

/// The point the qlt solvers give a variable strictly inside (lo, hi),
/// either side optional, that is not in @p used: the first integer past
/// lo (or, with hi alone, the last one before hi; 0 with neither) that is
/// inside and free, else the simplest rational of the gap
/// (qlt_rational::simplest_between) and, when that is in use, of each part
/// beside it, breadth first. nullopt when the gap is empty, every
/// candidate is used, or a bound or a value in @p used is not a known
/// rational (a named point, an infinity). The one function that picks a qlt value: the order
/// solver and the data game (dense_order_between) both call it.
std::optional<qlt_rational> qlt_pick_point(
	const std::optional<qlt_rational>& lo,
	const std::optional<qlt_rational>& hi,
	const std::vector<qlt_rational>& used = {});

/// Why a literal that is not one rational (an interval, a union, top or
/// bot) is refused as a qlt constant.
extern const char* const qlt_not_a_point_message;
/// The value of a `qlt` parse node: one rational or one name. A parse error
/// (qlt_not_a_point_message) for top, bot, an interval or a union, and for
/// a singleton that is no rational or name; an internal error for an
/// unknown node.
result<qlt> qlt_eval_parse_tree(
	const qlt_parser::tree::traverser& t);

// --- free functions expected by the dispatcher ---

/// True when @p x is the empty set.
bool is_qlt_zero(const qlt& x);
/// True when @p x is structurally all of Q (see qlt::is_full).
bool is_qlt_one(const qlt& x);
/// Identity: a qlt value is kept normalised by construction.
qlt normalize_qlt(const qlt& x);
/// Identity: qlt has no symbol simplification.
tref simplify_qlt_symbol(tref sym);
/// Identity: qlt has no term simplification.
tref simplify_qlt_term(tref t);
/// Return a non-empty part of the first piece of @p x: (-1, 0) for all of
/// Q, the lower half (by midpoint, or one unit wide toward an infinite
/// side) otherwise; bottom for bottom.
///
/// Contract note: unlike sbf_splitter (which honors every
/// splitter_type and always makes progress), this splitter ignores @p st
/// and MAY RETURN @p x UNCHANGED when the element is atomic/degenerate
/// (e.g. a singleton piece). Callers looping "split until proper subset"
/// must guard against a fixpoint.
qlt qlt_splitter(const qlt& x, splitter_type st);
/// The fixed value the descriptor's splitter_one gives: the point 1/2.
qlt qlt_splitter_one();

/// Content hashes in uint64_t, the same on every platform.
inline std::uint64_t qlt_rational_hash(const qlt_rational& r) {
	if (!r.sym.empty()) return tau_string_hash(r.sym) * 17239ULL;
	if (r.pos_inf) return UINT64_MAX;
	if (r.neg_inf) return UINT64_MAX - 1;
	// a part that fits a long long hashes as the 64-bit endpoints did, so
	// the orders that follow hashes stay as they were
	auto part = [](const big_int& v) {
		return v.fits_long_long() ? idni::portable_hash(v.to_long_long())
			: v.hash();
	};
	std::uint64_t h = part(r.p);
	h ^= part(r.q) * 2654435761ULL;
	return h;
}

/// Content hash of the pieces (endpoints and bounds); ignores `inexact`.
inline std::uint64_t qlt_hash(const qlt& q) {
	std::uint64_t h = 0;
	for (auto& p : q.pieces) {
		h ^= qlt_rational_hash(p.lo.val) * 2654435761ULL;
		h ^= qlt_rational_hash(p.hi.val) * 2246822519ULL;
		h ^= (idni::portable_hash(p.lo.bound) * 7)
			^ (idni::portable_hash(p.hi.bound) * 13);
	}
	return h;
}

} // namespace idni::tau_lang

/// Hash specialization for qlt_rational
template<>
struct std::hash<idni::tau_lang::qlt_rational> {
	size_t operator()(const idni::tau_lang::qlt_rational& r) const noexcept {
		return static_cast<size_t>(idni::tau_lang::qlt_rational_hash(r));
	}
};

/// Hash specialization for qlt
template<>
struct std::hash<idni::tau_lang::qlt> {
	size_t operator()(const idni::tau_lang::qlt& q) const noexcept {
		return static_cast<size_t>(idni::tau_lang::qlt_hash(q));
	}
};

#include "boolean_algebras/qlt/qlt.tmpl.h"
#include "boolean_algebras/qlt/qlt_descriptor.tmpl.h"
namespace idni::tau_lang {
/** @internal @copydoc qlt_type @endinternal */
template <NodeType node> tref qlt_type() { return ba_type_tree<qlt, node>(); }
/** @internal @copydoc qlt_type_id @endinternal */
template <NodeType node> size_t qlt_type_id() { return ba_type_id<qlt, node>(); }
} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__QLT__QLT_H__
