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

namespace idni::tau_lang {

// A point satisfying the conjunction of order atoms on var, if the
// interval is determined and non-empty.
template <NodeType node>
static std::optional<tref> qlt_codegen_witness(tref var, tref conj) {
	auto interval = qlt_dlo_qe_interval<node>(var, conj);
	if (!interval) return std::nullopt;
	auto witness = interval->witness();
	if (!witness) return std::nullopt;
	return tree<node>::get_ba_constant(
		typename node::constant(qlt{std::move(*witness)}),
		ba_descriptor<qlt, node>::type_tree());
}

// The codegen_constant_text capability: the rational of @p x, exact, as
// `p/q`, when it is known; nullopt otherwise.
inline std::optional<std::string> qlt_codegen_constant_text(const qlt& x) {
	if (!x.has_value() || x.value().is_sym()) return std::nullopt;
	const auto& r = x.value();
	return r.p.to_string() + "/" + r.q.to_string();
}

// The codegen_constant capability: the point qlt_codegen_constant_text wrote.
inline std::optional<qlt> qlt_codegen_constant(const std::string& text) {
	const auto slash = text.find('/');
	if (slash == std::string::npos) return std::nullopt;
	auto p = big_int::from_string(text.substr(0, slash));
	auto q = big_int::from_string(text.substr(slash + 1));
	if (!p || !q || *q <= 0) return std::nullopt;
	return qlt{qlt_rational(std::move(*p), std::move(*q))};
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__QLT__QLT_CODEGEN_TMPL_H__
