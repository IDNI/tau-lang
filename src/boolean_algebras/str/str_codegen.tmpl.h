// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file str_codegen.tmpl.h
 * @brief The witness str contributes to a generated program, and the text of
 * its constants there.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__STR__STR_CODEGEN_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__STR__STR_CODEGEN_TMPL_H__

#include <algorithm>
#include <optional>
#include <string>
#include <utility>

#include "boolean_algebras/str/str_qe.tmpl.h"
#include "boolean_algebras/str/str_solver.tmpl.h"

namespace idni::tau_lang {

/// The codegen_constant_text capability: the literal of the string of @p x,
/// by its bytes unless each is a printable character of ASCII, so that the
/// text means the same in every source file; nullopt for a set that is no
/// one string.
inline std::optional<std::string> str_codegen_constant_text(const str_ba& x) {
	const std::string* s = x.single();
	if (!s) return std::nullopt;
	return std::ranges::all_of(*s, [](char c) { return c >= ' ' && c <= '~'; })
		? str_literal(*s) : str_hex_literal(*s);
}

/// The codegen_constant capability: the string str_codegen_constant_text wrote.
inline std::optional<str_ba> str_codegen_constant(const std::string& text) {
	str_reading x = str_read(text);
	if (!x.value) return std::nullopt;
	return str_ba::of(std::move(*x.value));
}

/// The codegen_witness capability: the string str_solve gives @p var in the
/// conjunction @p conj of comparisons with literals; nullopt when it compares
/// @p var with anything else or has no solution.
template <NodeType node>
std::optional<tref> str_codegen_witness(tref var, tref conj) {
	using tau = tree<node>;
	auto constant = [](const std::string& s) {
		return tau::get_ba_constant(typename node::constant(str_ba::of(s)),
			ba_descriptor<str_ba, node>::type_tree());
	};
	trefs atoms;
	str_conjuncts<node>(conj, atoms);
	const inequality_system<node> sys(atoms.begin(), atoms.end());
	for (tref v : get_free_vars<node>(conj))
		if (!tau::subtree_equals(v, var)) return std::nullopt;
	solver_options options;
	options.type_id = ba_type_id<str_ba, node>();
	auto model = str_solve<node>(sys, options);
	if (!model.has_value() || !model.value()) return std::nullopt;
	for (const auto& [x, v] : *model.value())
		if (tau::subtree_equals(tau::get(x).first(), var))
			return constant(*str_constant_of<node>(tau::get(v)));
	return constant(str_of_end(false));
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__STR__STR_CODEGEN_TMPL_H__
