// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file qlt_codegen.tmpl.h
 * @brief The witness qlt contributes to a generated program, and the text of
 * its constants there.
 *
 * Included from qlt_descriptor.tmpl.h and nowhere else.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__QLT__QLT_CODEGEN_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__QLT__QLT_CODEGEN_TMPL_H__

#include <optional>
#include <string>

#include "boolean_algebras/qlt/qlt.h"
#include "boolean_algebras/qlt/qlt_qe.tmpl.h"
#include "boolean_algebras/qlt/qlt_solver.tmpl.h"

namespace idni::tau_lang {

// The one point @p r as an element of qlt.
inline qlt qlt_point(const qlt_rational& r) {
	qlt_piece p;
	p.lo = qlt_endpoint{ r, qlt_bound::CLOSED };
	p.hi = p.lo;
	return qlt{{ p }};
}

// The codegen_witness capability: a point satisfying the conjunction of
// ordering atoms on var; nullopt when the
// elimination cannot determine the interval or none of its pieces holds a
// rational, which the emitter reports as unsupported.
template <NodeType node>
static std::optional<tref> qlt_codegen_witness(tref var, tref conj) {
	auto interval = qlt_dlo_qe_interval<node>(var, conj);
	if (!interval) return std::nullopt;
	auto witness = qlt_pick_witness<node>(*interval);
	if (!witness) return std::nullopt;
	return tree<node>::get_ba_constant(
		typename node::constant(qlt_point(*witness)),
		ba_descriptor<qlt, node>::type_tree());
}

// The codegen_constant_text capability: the rational of @p x, exact, as
// `p/q`, when it is one closed, finite point; nullopt otherwise.
inline std::optional<std::string> qlt_codegen_constant_text(const qlt& x) {
	auto r = qlt_point_of(x);
	if (!r) return std::nullopt;
	return r->p.to_string() + "/" + r->q.to_string();
}

// The codegen_constant capability: the point qlt_codegen_constant_text wrote.
inline std::optional<qlt> qlt_codegen_constant(const std::string& text) {
	const auto slash = text.find('/');
	if (slash == std::string::npos) return std::nullopt;
	auto p = big_int::from_string(text.substr(0, slash));
	auto q = big_int::from_string(text.substr(slash + 1));
	if (!p || !q || *q <= 0) return std::nullopt;
	return qlt_point(qlt_rational(*p, *q));
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__QLT__QLT_CODEGEN_TMPL_H__
