// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// ω-categorical type enumeration for Algorithm D (direct parity-game
// construction), the qlt LTL synthesis and the qlt semantic revision.  Standalone header with NO dependency on qlt.h — the
// full qlt.h include chain pulls in hooks.tmpl.h which requires the
// template-parameter context that only a full tau-lang TU sets up.  We
// instead use plain rationals of big_int numerator and denominator here; the
// helpers in this header are pure combinatorics over a sorted list of
// user-supplied constants.
//
// Provides:
//   - idni::tau_lang::omcat::rational                   plain rational type.
//   - idni::tau_lang::omcat::qlt_type1              1-type of (ℚ, <, Σ).
//   - enumerate_qlt_T1(constants)                  returns 2|Σ|+1 1-types.
//   - qlt_type1::realize()                          concrete rational witness.
//   - qlt_type_of(value, sorted_consts)            type of a value.
//   - qlt_type2 / enumerate_qlt_T2(constants)      2-types (m, x).
//   - qlt_type3 / enumerate_qlt_T3(constants)      3-types (m, x, y).

#ifndef __IDNI__TAU__OMCAT_TYPES_H__
#define __IDNI__TAU__OMCAT_TYPES_H__

#include <algorithm>
#include <cstdint>
#include <utility>
#include <limits>
#include <optional>
#include <vector>

#include "boolean_algebras/big_int.h"
#include "global_limits.h"

namespace idni::tau_lang::omcat {

/**
 * @brief Plain rational (p/q) of any size -- we avoid qlt_rational here to
 * keep this header free of the tau_tree template chain.  Internal use only.
 *
 * The constructor normalises the sign so that `q` is non-negative.
 */
struct rational {
	/// Numerator p and denominator q; q is never negative.
	big_int p = 0, q = 1;
	rational() = default;
	rational(big_int p_, big_int q_) : p(std::move(p_)), q(std::move(q_)) {
		if (q.sign() < 0) { p = -p; q = -q; }
	}
};

/**
 * @brief Three-way compare two rationals by their cross products, exactly.
 * @param a Left operand.
 * @param b Right operand.
 * @return -1, 0 or +1 as `a` is less than, equal to or greater than `b`.
 */
inline int cmp(const rational& a, const rational& b) {
	// a.p/a.q  vs  b.p/b.q, with a.q and b.q positive
	const big_int lhs = a.p * b.q, rhs = b.p * a.q;
	if (lhs < rhs) return -1;
	if (lhs > rhs) return +1;
	return 0;
}

/**
 * @brief A 1-type over (Q, <) with named finite constants c_0 < c_1 < ... <
 * c_{k-1}.
 *
 * Encoded as an integer position:
 *   pos = 2i       means c_{i-1} < x < c_i      (interval; i=0 ⇒ (-∞, c_0); i=k ⇒ (c_{k-1}, +∞))
 *   pos = 2i+1     means x = c_i                (point, 0 ≤ i < k)
 * Total: 2k+1 types.
 */
struct qlt_type1 {
	/// Encoded position, in 0..2k.
	int pos = 0;
	/// The named constants, sorted and deduplicated.
	std::vector<rational> constants;

	/// @brief True iff the type is a point x = c_i (odd position).
	bool is_point() const { return (pos & 1) == 1; }
	/// @brief True iff the type is an open interval (even position).
	bool is_interval() const { return !is_point(); }
	/// @brief The encoded position.
	int index() const { return pos; }
	/// @brief Number of named constants k.
	int num_constants() const { return (int)constants.size(); }

	/// @brief True iff every x of this type satisfies x < c_j.
	/// Interval pos=2i spans (c_{i-1}, c_i) (with c_{-1}=-∞, c_k=+∞).
	/// Point pos=2i+1 is x = c_i.
	/// @param j index of the named constant, 0 <= j < k.
	bool less_than(int j) const {
		const int hp = pos >> 1;
		return is_point() ? hp < j : hp <= j;
	}
	/// @brief True iff this type is the point x = c_j (@p j a constant index).
	bool equal_to(int j) const { return is_point() && (pos >> 1) == j; }
	/// @brief True iff every x of this type satisfies x > c_j (@p j a constant index).
	bool greater_than(int j) const {
		const int hp = pos >> 1;
		// interval (c_{i-1}, c_i): x > c_j iff i-1 >= j, equivalently i > j.
		return hp > j;
	}

	/**
	 * @brief A concrete rational witness of this type, exactly.
	 *
	 * The interior witness is the MEDIANT (a.p+b.p)/(a.q+b.q), which lies
	 * strictly between a < b for positive denominators.
	 * @pre pos lies in 0..2k.
	 * @return The constant itself for a point type; c_0 - 1, c_{k-1} + 1
	 * or the mediant of the two bounding constants for an interval, and 0
	 * when there are no constants at all.
	 */
	rational realize() const {
		const size_t k = constants.size();
		// A 1-type position encodes a constant count, so the half it names
		// is always a valid constant index.
		const size_t i = (size_t)(pos >> 1);
		if (is_point()) return constants[i];
		if (i == 0) {
			if (k == 0) return rational(0, 1);
			const rational& c = constants[0];
			// c - 1 as p/q - 1 = (p - q)/q.
			return reduced(c.p - c.q, c.q);
		}
		if (i == k) {
			const rational& c = constants[k - 1];
			return reduced(c.p + c.q, c.q);
		}
		const rational& a = constants[i - 1], & b = constants[i];
		return reduced(a.p + b.p, a.q + b.q);
	}

private:
	/// @brief num/den reduced by their gcd; @p den is positive.
	static rational reduced(big_int num, big_int den) {
		if (big_int g = gcd(num, den); g > 1) num /= g, den /= g;
		return rational(std::move(num), std::move(den));
	}
public:
};

/**
 * @brief Enumerate the 2k+1 1-types of (Q, <) over the given constants.
 *
 * The constants are sorted and deduplicated first; every returned type
 * carries that normalised list.
 * @param constants Named constants (any order, duplicates allowed).
 * @return The 1-types in position order 0..2k.
 */
inline std::vector<qlt_type1> enumerate_qlt_T1(std::vector<rational> constants) {
	std::sort(constants.begin(), constants.end(),
	    [](const rational& a, const rational& b) { return cmp(a, b) < 0; });
	constants.erase(std::unique(constants.begin(), constants.end(),
	    [](const rational& a, const rational& b) { return cmp(a, b) == 0; }),
	    constants.end());
	const int k = (int)constants.size();
	std::vector<qlt_type1> out;
	out.reserve(2 * constants.size() + 1);
	for (int pos = 0; pos <= 2 * k; ++pos) {
		qlt_type1 t;
		t.pos = pos;
		t.constants = constants;
		out.push_back(std::move(t));
	}
	return out;
}

/**
 * @brief The 1-type position of a value against sorted constants.
 * @param v Value to classify.
 * @param sorted_consts Sorted, deduplicated constants.
 * @return 2i for c_{i-1} < v < c_i, 2i+1 for v = c_i, 2k when v exceeds
 * every constant.
 */
inline int qlt_type_of(const rational& v, const std::vector<rational>& sorted_consts) {
	int i = 0;
	for (const rational& cst : sorted_consts) {
		int c = cmp(v, cst);
		if (c < 0)  return 2 * i;
		if (c == 0) return 2 * i + 1;
		++i;
	}
	return 2 * i;
}

/// @brief Order relation between two free variables.
enum class relation : uint8_t { LT = 0, EQ = 1, GT = 2 };

/**
 * @brief A 2-type over (Q, <) with finite constants: the order of two free
 * variables m, x among themselves and against the named constants.
 *
 * Encoded as (pos_m, pos_x, rel) where rel ∈ {LT, EQ, GT} describes the
 * order relation between m and x.  This is the natural exocat T_2 for
 * (memory, input) at a single time step.
 */
struct qlt_type2 {
	/// 1-type position of m.
	int pos_m = 0;
	/// 1-type position of x.
	int pos_x = 0;
	/// Order of m against x.
	relation rel = relation::LT;
	/// The named constants, sorted and deduplicated.
	std::vector<rational> constants;

	/// @brief Restriction onto the m-component: just the 1-type of m.
	qlt_type1 restrict_m() const {
		qlt_type1 t;
		t.pos = pos_m;
		t.constants = constants;
		return t;
	}
	/// @brief Restriction onto the x-component: just the 1-type of x.
	qlt_type1 restrict_x() const {
		qlt_type1 t;
		t.pos = pos_x;
		t.constants = constants;
		return t;
	}
};

/**
 * @brief The order relation two 1-types force between their elements.
 *
 * Returns -1 if both 1-types lie in the same interval (free ordering),
 * otherwise the forced relation: 0=LT, 1=EQ, 2=GT.
 * @param ta First 1-type.
 * @param tb Second 1-type.
 * @return -1, or the forced relation as an int.
 */
inline int forced_rel_between(const qlt_type1& ta, const qlt_type1& tb) {
	if (ta.is_interval() && tb.is_interval() && ta.pos == tb.pos) return -1;
	// Positions are ordered and disjoint, so they order their elements.
	return ta.pos < tb.pos ? 0 : (ta.pos == tb.pos ? 1 : 2);
}

/**
 * @brief Enumerate the 2-types of (Q, <) with the given named constants.
 *
 * Not every (pos_m, pos_x, rel) is admissible: if m's 1-type and x's
 * 1-type already fix their relative order (e.g., m = c_0 and x = c_1 with
 * c_0 < c_1 implies rel must be LT), we emit only the consistent triples.
 * @param constants Named constants (any order, duplicates allowed).
 * @return The admissible 2-types, ordered by (pos_m, pos_x, rel).
 */
inline std::vector<qlt_type2> enumerate_qlt_T2(const std::vector<rational>& constants) {
	auto t1 = enumerate_qlt_T1(constants);
	std::vector<qlt_type2> out;
	for (const auto& tm : t1) {
		for (const auto& tx : t1) {
			// The types are not tree nodes, so the store never polls the
			// limits for them: the enumeration polls them itself, or a
			// time or memory limit could not stop it.
			poll_limits();
			int f = forced_rel_between(tm, tx);
			// The same interval (dense, no constant inside) admits all
			// three relations; any other pair forces one.
			if (f < 0) {
				for (auto r : {relation::LT, relation::EQ, relation::GT}) {
					qlt_type2 s{tm.pos, tx.pos, r, tm.constants};
					out.push_back(std::move(s));
				}
				continue;
			}
			qlt_type2 s{tm.pos, tx.pos, (relation)f, tm.constants};
			out.push_back(std::move(s));
		}
	}
	return out;
}

// ── 3-types (m, x, y) for the T_3 encoding of Algorithm D. ──────────────

/**
 * @brief Transitivity check for a (r_mx, r_xy, r_my) triple.
 * @param r_mx Relation between m and x.
 * @param r_xy Relation between x and y.
 * @param r_my Relation between m and y.
 * @return `true` iff the triple is consistent with a linear order.
 */
inline bool rel3_consistent(relation r_mx, relation r_xy, relation r_my) {
	if (r_mx == relation::LT && r_xy == relation::LT) return r_my == relation::LT;
	if (r_mx == relation::LT && r_xy == relation::EQ) return r_my == relation::LT;
	if (r_mx == relation::EQ && r_xy == relation::LT) return r_my == relation::LT;
	if (r_mx == relation::EQ && r_xy == relation::EQ) return r_my == relation::EQ;
	if (r_mx == relation::EQ && r_xy == relation::GT) return r_my == relation::GT;
	if (r_mx == relation::GT && r_xy == relation::EQ) return r_my == relation::GT;
	if (r_mx == relation::GT && r_xy == relation::GT) return r_my == relation::GT;
	return true; // (LT,GT) or (GT,LT): any r_my consistent
}

/// @brief 3-type of (memory m, input x, output y) over (Q, <, Sigma).
struct qlt_type3 {
	/// 1-type positions of m, x and y.
	int pos_m = 0, pos_x = 0, pos_y = 0;
	/// Pairwise order of m, x and y.
	relation rel_mx = relation::LT, rel_my = relation::LT, rel_xy = relation::LT;
	/// The named constants, sorted and deduplicated.
	std::vector<rational> constants;

	/// @brief The 1-type of m.
	qlt_type1 restrict_m() const { qlt_type1 t; t.pos = pos_m; t.constants = constants; return t; }
	/// @brief The 1-type of x.
	qlt_type1 restrict_x() const { qlt_type1 t; t.pos = pos_x; t.constants = constants; return t; }
	/// @brief The 1-type of y.
	qlt_type1 restrict_y() const { qlt_type1 t; t.pos = pos_y; t.constants = constants; return t; }
};

/**
 * @brief Enumerate all 3-types for (Q, <) with the given named constants.
 *
 * Filters the T_1^3 product by forced-relation consistency and transitivity.
 * The count grows cubically in the number of constants.
 * @param constants Named constants (any order, duplicates allowed).
 * @return The admissible 3-types.
 */
inline std::vector<qlt_type3> enumerate_qlt_T3(const std::vector<rational>& constants) {
	auto t1 = enumerate_qlt_T1(constants);
	std::vector<qlt_type3> out;
	for (const auto& tm : t1) {
		for (const auto& tx : t1) {
			for (const auto& ty : t1) {
				// Cubic in the constants and each type copies them (see
				// enumerate_qlt_T2 on why the enumeration polls).
				poll_limits();
				int f_mx = forced_rel_between(tm, tx);
				int f_my = forced_rel_between(tm, ty);
				int f_xy = forced_rel_between(tx, ty);
				for (int i_mx = 0; i_mx < 3; ++i_mx) {
					if (f_mx >= 0 && i_mx != f_mx) continue;
					for (int i_xy = 0; i_xy < 3; ++i_xy) {
						if (f_xy >= 0 && i_xy != f_xy) continue;
						for (int i_my = 0; i_my < 3; ++i_my) {
							if (f_my >= 0 && i_my != f_my) continue;
							relation r_mx = (relation)i_mx, r_xy = (relation)i_xy, r_my = (relation)i_my;
							if (rel3_consistent(r_mx, r_xy, r_my)) {
								qlt_type3 s;
								s.pos_m = tm.pos; s.pos_x = tx.pos; s.pos_y = ty.pos;
								s.rel_mx = r_mx; s.rel_my = r_my; s.rel_xy = r_xy;
								s.constants = tm.constants;
								out.push_back(std::move(s));
							}
						}
					}
				}
			}
		}
	}
	return out;
}

} // namespace idni::tau_lang::omcat

#endif // __IDNI__TAU__OMCAT_TYPES_H__
