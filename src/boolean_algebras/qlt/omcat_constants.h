// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Formula-level constant collection for Algorithm D / exocat reduction.
//
// Extracts the named rational constants appearing in qlt atoms of a
// formula.  These constants define the signature extension for
// enumerate_qlt_T1 / enumerate_qlt_T2: |T_k| grows with the number of
// distinct constants, so precise collection keeps the type spaces
// minimal.
//
// Depends on tau_tree.h (for tree walking) and core's omcat_types.h (for the
// rational type, which Algorithm D shares).  Reachable only with qlt in the pack,
// so it needs no guard of its own.

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__QLT__OMCAT_CONSTANTS_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__QLT__OMCAT_CONSTANTS_H__

#include <algorithm>
#include <string>
#include <vector>

#include "boolean_algebras/qlt/qlt.h"
#include "ba_types.h"
#include "omcat_types.h"
#include "tau_tree.h"

namespace idni::tau_lang::omcat {

/**
 * @brief Parses a rational literal ("1/4", "-3/7", "0.25", "1e-3" or an
 * integer) exactly, as qlt reads one (qlt_rational::parse).
 * @param src The literal's source text.
 * @return The rational, or an `invalid_argument` error when @p src is not a
 * literal of those forms (a name or an infinity included) or has a
 * denominator that is not positive.
 */
inline result<rational> parse_rat_literal(const std::string& src) {
	result<rational> r;
	qlt_rational v;
	if (!qlt_rational::parse(src, v) || !v.is_finite())
		return r.with_error(code::invalid_argument,
			"rational parse failed: '" + src + "' is not a rational "
			"literal", {{label::value, src}});
	return r.with_value(rational(std::move(v.p), std::move(v.q)));
}

/**
 * @brief Collects the finite rational endpoints of every qlt constant in a
 * formula.
 *
 * A compiled qlt constant contributes the finite endpoints of its pieces; one
 * that still carries only its source text is read with parse_rat_literal.
 * @param fm The formula; may be null.
 * @return The rationals sorted ascending and deduplicated (empty for a null
 * @p fm), or the error of a source literal that does not parse.
 */
template <NodeType node>
inline result<std::vector<rational>> collect_qlt_constants(tref fm) {
	using tau = tree<node>;
	using tt = typename tau::traverser;
	result<std::vector<rational>> r;
	std::vector<rational> out;
	if (!fm) return r.with_value(std::move(out));

	for (tref c : tau::get(fm).select_all(is<node, tau::ba_constant>)) {
		const tau& t = tau::get(c);
		// get_ba_type_name() returns ":qlt" (with leading colon); use type ID.
		if (!ba_descriptor<qlt, node>::owns_type(t.get_ba_type())) continue;
		auto cv = t.get_ba_constant();
		if (std::holds_alternative<qlt>(cv)) {
			const qlt& qba = std::get<qlt>(cv);
			// Collect all finite rational endpoints across all pieces.
			for (const auto& piece : qba.pieces) {
				if (piece.lo.val.is_finite())
					out.push_back(rational(piece.lo.val.p, piece.lo.val.q));
				if (piece.hi.val.is_finite()
				    && !(piece.lo.val.is_finite() && piece.lo.val == piece.hi.val))
					out.push_back(rational(piece.hi.val.p, piece.hi.val.q));
			}
			continue;
		}
		// Fall back to source-string for uncompiled parse-time constants.
		if (tref src = tt(c) | tau::source | tt::ref; src) {
			TAU_TRY(rational val,
				parse_rat_literal(tau::get(src).get_string()));
			out.push_back(val);
		}
	}

	// Dedup + sort.
	std::sort(out.begin(), out.end(),
	    [](const rational& a, const rational& b) { return cmp(a, b) < 0; });
	out.erase(std::unique(out.begin(), out.end(),
	    [](const rational& a, const rational& b) { return cmp(a, b) == 0; }),
	    out.end());
	return r.with_value(std::move(out));
}

} // namespace idni::tau_lang::omcat

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__QLT__OMCAT_CONSTANTS_H__
