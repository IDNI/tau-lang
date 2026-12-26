// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__QLT__QLT_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__QLT__QLT_H__

#include <compare>
#include <vector>
#include <string>
#include <optional>
#include <algorithm>
#include <functional>
#include <ostream>
#include <utility>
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
 * @brief Retired: bound to the option `qlt-t3-cap`, which has no effect.
 * The semantic revision it capped is gone; the option keeps its range
 * (0..30) so scripts that set it keep running.
 */
inline size_t qlt_t3_encoding_cap = 20;

/**
 * @brief Retired: bound to the option `qlt-const-output-max`, which has no
 * effect. The data game decides qlt and gives its strategy, and nothing
 * enumerates constant outputs.
 */
inline size_t qlt_const_output_max = 100;

/**
 * @brief Retired: bound to the option `qlt-cells-budget`, which has no
 * effect. A decision by cells visits finitely many cells and stops at the
 * time or memory limit of the command, never at a count.
 */
inline size_t qlt_cells_budget = 0;

/**
 * @brief Retired: bound to the option `qlt-cells-max-params`, which has no
 * effect. A decision by cells ranges over any number of other free
 * variables and named endpoints.
 */
inline size_t qlt_cells_max_params = 0;


/** @brief Type tree of the qlt type. */
template <NodeType node> tref qlt_type();
/** @brief Type id of the qlt type. */
template <NodeType node> size_t qlt_type_id();


// (Q,<) is a dense linear order without endpoints. It admits quantifier
// elimination and is ω-categorical, which is why the pack supports it.
// A variable, stream or constant denotes one point. Sets belong to qint.

/// Whether an interval endpoint belongs to the interval.
enum class qlt_bound : uint8_t { OPEN = 0, CLOSED = 1 };

/**
 * @brief Exact arithmetic and order for qlt. A name stands for an unknown
 * rational. The parser and elimination also use infinities for unbounded
 * ends. Neither infinity is a value of qlt.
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
	/// semantic, this one would put every name above every number. Finite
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

/// Semantic order of two endpoint values, as opposed to the canonical order of
/// `qlt_rational::operator<`.  A named constant denotes an unknown rational, so
/// only three facts about it are decidable: it is above -inf, below +inf, and
/// equal to itself.  Everything else -- a named constant against a specific
/// rational, or against a differently-named constant -- is genuinely unknown
/// and is reported as `unordered`.
std::partial_ordering qlt_sem_cmp(const qlt_rational& a, const qlt_rational& b);

/// One rational or named point. The pack's Boolean operations can also
/// return no value. Such a result cannot enter the constant pool.
struct qlt {
	qlt() = default;
	explicit qlt(qlt_rational v) {
		if (v.is_sym() || (v.is_finite() && v.q.sign() > 0))
			point.emplace(std::move(v));
	}

	/// The point of an interned constant (see tau_constant_is_value).
	const qlt_rational& value() const { return point.value(); }
	bool has_value() const { return point.has_value(); }
	std::string to_string() const { return point ? point->to_string() : ""; }

	bool operator==(const qlt&) const = default;
	bool operator<(const qlt& o) const { return point < o.point; }
	std::strong_ordering operator<=>(const qlt& o) const;

	// variant_ba visits every alternative. In particular tau_term_bdd::add
	// tries a complement to see if two leaves can share a node. No Boolean
	// fold gives a qlt value, so folds_exactly must decline it.
	bool operator==(bool) const { return false; }
	qlt operator~() const { return {}; }
	qlt operator&(const qlt&) const { return {}; }
	qlt operator|(const qlt&) const { return {}; }
	qlt operator^(const qlt&) const { return {}; }

private:
	std::optional<qlt_rational> point;
};

/// The pool checks both the value and its type, including a retagged id.
inline bool tau_constant_is_value(const qlt& q) { return q.has_value(); }

/// The rational when its value is known.
inline std::optional<qlt_rational> qlt_point_of(const qlt& q) {
	if (!q.has_value() || q.value().is_sym()) return std::nullopt;
	return q.value();
}

// --- stream output ---
/// Print `q.to_string()` to @p os.
std::ostream& operator<<(std::ostream& os, const qlt& q);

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

// A point is neither Boolean end, including the numbers 0 and 1.
inline bool is_qlt_zero(const qlt&) { return false; }
inline bool is_qlt_one(const qlt&) { return false; }
// A point is already normalised and has no smaller part to split off.
inline qlt normalize_qlt(const qlt& x) { return x; }
inline qlt qlt_splitter(const qlt& x, splitter_type) { return x; }
inline qlt qlt_splitter_one() { return qlt{qlt_rational(1, 2)}; }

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

/// Keep the hash of [v,v]. Tree order, hence printed order and witness
/// choices, depends on mixing the value twice and both closed bounds.
inline std::uint64_t qlt_hash(const qlt& q) {
	if (!q.has_value()) return 0;
	const auto h = qlt_rational_hash(q.value());
	const auto closed = idni::portable_hash(qlt_bound::CLOSED);
	return (h * 2654435761ULL) ^ (h * 2246822519ULL)
		^ (closed * 7) ^ (closed * 13);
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
