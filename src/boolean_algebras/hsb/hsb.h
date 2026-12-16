// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__HSB__HSB_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__HSB__HSB_H__

#include <algorithm>
#include <bit>
#include <cassert>
#include <cmath>
#include <limits>
#include <compare>
#include <functional>
#include <deque>
#include <map>
#include <mutex>
#include <shared_mutex>
#include <numeric>
#include <optional>
#include <sstream>
#include <unordered_map>
#include <iomanip>
#include <string>
#include <vector>

#include "tau_tree.h"
#include "splitter_types.h"
#include "backends/cvc5/cvc5.h"
#include "boolean_algebras/hsb/hsb_node.h"
#include "boolean_algebras/hsb/hsb_rational.h"

namespace idni::tau_lang {

/** @brief Type tree of the hsb type. */
template <NodeType node> tref hsb_type();
/** @brief Type id of the hsb type. */
template <NodeType node> size_t hsb_type_id();

/// Retired: bound to the option `hsb-max-dimension`, which has no effect. The
/// dimension of a half-space literal is bounded only by the size of its
/// vector, which a memory limit of the command refuses when it does not fit.
inline size_t hsb_max_dimension = 0;
/// Retired: bound to the option `hsb-max-dnf-clauses`, which has no effect.
/// A normalization or split ends by itself and stops only at the time or
/// memory limit of the command.
inline size_t hsb_max_dnf_clauses = 0;


// Type definitions for hsb — atomless BA of lex-half-open polyhedra in R^d
// (LP_d^Q). Generalizes qint from 1D to d dimensions using canonical
// halfspaces with the lex-leading sign convention.


// =============================================================================
/**
 * @brief A single canonical halfspace constraint H_{w,b} in R^d.
 *
 * The halfspace is defined by a normal vector `w ∈ R^d \ {0}` and bias `b`:
 * @code
 *   H_{w,b} = { x ∈ R^d : ⟨w,x⟩ + b ≤ 0 }   if s(w) = -1  (closed)
 *   H_{w,b} = { x ∈ R^d : ⟨w,x⟩ + b <  0 }   if s(w) = +1  (open/strict)
 * @endcode
 * where the **lex-leading sign** `s(w) = sign(w_{L(w)})` is the sign of the
 * first non-zero component of `w`.
 *
 * Strictness is canonical: it is determined by `lex_leading_sign()`, not by
 * the comparison operator that appeared in the source text.  The complement of
 * H_{w,b} is H_{-w,-b} (sign flip ⟺ open↔closed).
 *
 * Coefficients and bias are exact rationals, so equality, ordering, hashing
 * and the LRA emptiness checks never round.
 */
// =============================================================================
struct hsb_halfspace {
	std::vector<hsb_rational> w;  ///< Normal vector (d dimensions).
	hsb_rational b;               ///< Bias: ⟨w,x⟩ + b {≤,<} 0.

	/// @brief Returns the ambient dimension d.
	size_t dimension() const noexcept;

	/**
	 * @brief Returns L(w): the index of the first non-zero component of w.
	 * @returns Index in [0, d); returns d for the degenerate zero vector.
	 */
	size_t lex_leading_index() const noexcept;

	/**
	 * @brief Returns s(w) = sign(w_{L(w)}): +1 (strict), -1 (non-strict),
	 *        or 0 for the degenerate zero vector.
	 */
	int lex_leading_sign() const noexcept;

	/// @brief Returns true iff this halfspace uses strict inequality (s(w) = +1).
	bool is_strict() const noexcept;

	/// @brief Evaluates ⟨w,x⟩ + b. If the point dimension is less than w.size(),
	/// only the first x.size() components are used and the rest are treated as 0.
	hsb_rational eval(const std::vector<hsb_rational>& x) const;

	/// @brief Returns true iff x satisfies the halfspace constraint (strict
	/// or not per is_strict()); missing coordinates read as 0, see eval().
	bool contains(const std::vector<hsb_rational>& x) const;

	/**
	 * @brief Returns the complement halfspace H_{-w,-b}.
	 *
	 * The complement satisfies R^d ∖ H_{w,b} = H_{-w,-b}, with the sign of
	 * the leading component flipped (strict ↔ non-strict).
	 */
	hsb_halfspace negate() const;

	/// @brief Exact component-wise equality of w and b. Halfspaces of
	/// different dimension are unequal.
	bool operator==(const hsb_halfspace& o) const noexcept;
	/// @brief Negation of operator==.
	bool operator!=(const hsb_halfspace& o) const noexcept;

	/**
	 * @brief Phase-1 normalization: divides w and b by |w[highest-indexed non-zero]|
	 *        so that the coefficient of the highest-indexed variable is exactly ±1.
	 *
	 * Preserves `is_strict()` (scaling by a positive divisor keeps all signs).
	 * Returns `*this` unchanged if w is the zero vector.
	 */
	hsb_halfspace normalize() const;

	/// @brief Lexicographic ordering on (w, b), missing components read as 0
	/// — used to sort boundary expressions and as the pool's map order.
	bool operator<(const hsb_halfspace& o) const;

	/// @brief Returns a string like "2*x[0] - 1/3*x[1] + 0.5 < 0": each
	/// value prints as hsb_rational::to_string(), so the text parses back to
	/// the same halfspace.
	std::string to_string() const;
};

// =============================================================================
// hsb_halfspace_pool — append-only interned pool of hsb_halfspace values
// =============================================================================

/// @cond INTERNAL
/// Index 0 is reserved (hsb_node uses data = 0 as the "no data" sentinel):
/// real halfspaces are 1-indexed; slot 0 holds an inert dummy entry.
struct hsb_halfspace_pool {
	/// Insert h, its trailing zero coefficients trimmed, and return its
	/// pool index: a halfspace has one dimension and one hash however it
	/// was written. An existing index is returned only for a structurally
	/// equal halfspace. NOTE:
	/// no normalization happens here -- normalize_all_leaves runs later,
	/// so scalar multiples of one constraint (x[0]<0 vs 2x[0]<0) intern
	/// separately and the pool-index complement shortcuts miss them
	/// (semantics stay correct via the LRA fallback; trees just grow).
	static size_t insert(const hsb_halfspace& h);

	/// Retrieve a halfspace by pool index; an index past the pool returns an
	/// empty halfspace (and asserts in DEBUG).
	static const hsb_halfspace& get(size_t idx);

	/// Return the pool index of the complement (~h), inserting if needed.
	/// As in get(), an index past the pool reads as the empty halfspace
	/// (and asserts in DEBUG).
	static size_t complement_index(size_t idx);

	/// Number of interned halfspaces (excludes the reserved sentinel entry).
	static size_t size();

private:
	// A deque keeps the references get() hands out valid while the pool
	// grows; the lock makes the pool safe for two interpreters on two
	// threads (the bindings).
	inline static std::deque<hsb_halfspace> pool_;
	inline static std::map<hsb_halfspace, size_t> index_;
	inline static std::shared_mutex mutex_;
};
/// @endcond

// =============================================================================
/**
 * @brief Atomless Boolean algebra of lex-half-open polyhedra in R^d (LP_d^Q).
 *
 * Generalises `qint` (1D half-open intervals) to d dimensions.  Elements are
 * Boolean combinations of canonical halfspaces, stored as interned formula
 * trees (lcrs_tree<hsb_node>).
 *
 * **Boolean operations carry structural short-circuit simplifications:**
 *   - `A & bot = bot`,  `A & top = A`,  `A & A = A`,  `A & ~A = bot`
 *   - `A | bot = A`,   `A | top = top`, `A | A = A`,  `A | ~A = top`
 *   - `~~A = A`,  `~H_{w,b} = H_{-w,-b}`
 */
// =============================================================================
struct hsb {
	// ── Kind ─────────────────────────────────────────────────────────────────

	/// @brief Tag identifying the kind of a formula-tree node.
	/// Values match hsb_parser::nonterminal for seamless conversion.
	enum class kind : uint8_t {
		bot       = hsb_parser::hsb_bot,
		top       = hsb_parser::hsb_top,
		halfspace = hsb_parser::hsb_hs,
		and_      = hsb_parser::hsb_and,
		or_       = hsb_parser::hsb_or,
		not_      = hsb_parser::hsb_not
	};

	// ── Root ─────────────────────────────────────────────────────────────────

	htref root;  ///< GC-safe handle into the lcrs_tree<hsb_node> store.
	/// Cached content_hash(); 0 means not computed yet.
	mutable std::uint64_t content_hash_cache = 0;

	/// @brief The bottom element.
	hsb();
	/// @brief Wrap the formula tree @p r; bottom when @p r is null.
	explicit hsb(tref r);
	/// @brief Wrap the handle @p h; bottom when @p h is null.
	explicit hsb(htref h);

	// ── Internal tref access ─────────────────────────────────────────────────

	/// Returns the raw tref of the root node.
	tref root_ref() const noexcept { return root ? root->get() : nullptr; }

	// ── Node factories (return tref for use in tree construction) ────────────

	/// @cond INTERNAL
	/// The interned `bot` node.
	static tref mk_bot();
	/// The interned `top` node.
	static tref mk_top();
	/// A halfspace leaf for @p h, interned AS-IS in hsb_halfspace_pool.
	static tref mk_hs(const hsb_halfspace& h);
	/// A halfspace leaf for an existing pool index.
	static tref mk_hs_by_index(size_t pool_idx);
	/// An `and` node over @p l and @p r, with no simplification.
	static tref mk_and(tref l, tref r);
	/// An `or` node over @p l and @p r, with no simplification.
	static tref mk_or(tref l, tref r);
	/// A `not` node over @p inner, with no simplification.
	static tref mk_not(tref inner);
	/// @endcond

	// ── Element factories ────────────────────────────────────────────────────

	/// @brief Returns the bottom element (empty set ∅).
	static hsb bottom();

	/// @brief Returns the top element (full space R^d).
	static hsb top();

	/**
	 * @brief Constructs an hsb from a single halfspace constraint.
	 * @param h  The halfspace H_{w,b} to wrap.
	 */
	static hsb from_halfspace(const hsb_halfspace& h);

	// ── Tree accessor helpers ─────────────────────────────────────────────────

	/// Returns the kind of the root node (bot for a null root).
	kind root_kind() const noexcept;

	/// Returns the halfspace stored at the root (valid only if root_kind() == kind::halfspace).
	const hsb_halfspace& root_halfspace() const;

	/// Returns the left (first) child as an hsb (valid for and_/or_ nodes).
	hsb lhs() const;

	/// Returns the right (second) child as an hsb (valid for and_/or_ nodes).
	hsb rhs() const;

	/// Returns the inner (first) child as an hsb (valid for not_ nodes).
	hsb inner() const;

	// ── Boolean operations ───────────────────────────────────────────────────

	/**
	 * @brief Conjunction with structural short-circuit simplifications.
	 *
	 * Applies: `bot & _ = bot`, `top & A = A`, `A & A = A`, `A & ~A = bot`.
	 */
	hsb operator&(const hsb& o) const;

	/**
	 * @brief Disjunction with structural short-circuit simplifications.
	 *
	 * Applies: `bot | A = A`, `top | _ = top`, `A | A = A`, `A | ~A = top`.
	 */
	hsb operator|(const hsb& o) const;

	/**
	 * @brief Complement with structural simplifications.
	 *
	 * Applies: `~~A = A`, `~H_{w,b} = H_{-w,-b}` (single halfspace).
	 */
	hsb operator~() const;

	/**
	 * @brief Symmetric difference: `(A | B) & ~(A & B)`.
	 * @param o  Right operand.
	 */
	hsb operator^(const hsb& o) const;

	// ── Comparisons ──────────────────────────────────────────────────────────

	/// @brief Structural equality (O(1) tref pointer comparison after interning).
	bool operator==(const hsb& o) const noexcept;

	/// Hash of the formula and its halfspace values, not of a pool index or
	/// a pointer, so the order is the same on every run and platform.
	/// Computed once and cached in content_hash_cache.
	std::uint64_t content_hash() const;
	/// @brief Negation of operator==(const hsb&).
	bool operator!=(const hsb& o) const noexcept;

	/// @brief Compares with a bool: `true` iff the root is the top node,
	/// `false` iff it is the bot node. Structural: an unsimplified formula
	/// equivalent to top or bot does not compare equal.
	bool operator==(bool b) const;
	/// @brief Negation of operator==(bool).
	bool operator!=(bool b) const;

	/// @brief Orders by `to_string()` output, then structurally (node kind,
	/// halfspace values, children) for distinct elements that print alike.
	bool operator<(const hsb& o) const;
	/// @brief Three-way form of operator<; equal only for the same root.
	std::strong_ordering operator<=>(const hsb& o) const;

	// ── Serialisation ────────────────────────────────────────────────────────

	/// @brief Returns a human-readable string, e.g. `"(x[0] < 0 | -x[1] <= 0)"`.
	std::string to_string() const;

};

/// @brief Stream output operator for hsb.
std::ostream& operator<<(std::ostream& os, const hsb& h);

} // namespace idni::tau_lang

#include "boolean_algebras/hsb/hsb.tmpl.h"
#include "boolean_algebras/hsb/hsb_splitter.tmpl.h"
#include "boolean_algebras/hsb/hsb_normalizer.tmpl.h"
// after the three above: the descriptor names what they define
#include "boolean_algebras/hsb/hsb_descriptor.tmpl.h"
namespace idni::tau_lang {
/** @internal @copydoc hsb_type @endinternal */
template <NodeType node> tref hsb_type() { return ba_type_tree<hsb, node>(); }
/** @internal @copydoc hsb_type_id @endinternal */
template <NodeType node> size_t hsb_type_id() { return ba_type_id<hsb, node>(); }
} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__HSB__HSB_H__
