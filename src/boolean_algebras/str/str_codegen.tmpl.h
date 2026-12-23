// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file str_codegen.tmpl.h
 * @brief How a string is spelled in a generated C++ program.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__STR__STR_CODEGEN_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__STR__STR_CODEGEN_TMPL_H__

#include <optional>
#include <string>

#include "boolean_algebras/str/str_qe.tmpl.h"
#include "boolean_algebras/str/str_solver.tmpl.h"

namespace idni::tau_lang {

/// @p s as a C++ expression of type std::string. Every byte is three octal
/// digits and the length is given, so no byte of a string can end the literal,
/// begin a trigraph or an escape, or be cut at a zero, whatever a
/// specification writes.
inline std::string str_cpp_literal(const std::string& s) {
	std::string out = "::std::string(\"";
	for (char c : s) {
		const auto b = static_cast<unsigned char>(c);
		out += '\\';
		out += static_cast<char>('0' + (b >> 6));
		out += static_cast<char>('0' + (b >> 3 & 7));
		out += static_cast<char>('0' + (b & 7));
	}
	return out + "\", " + std::to_string(s.size()) + ")";
}

/// A C++ expression of type tref that builds the constant @p s through the
/// pool of the generated program.
inline std::string str_constant_expr(const std::string& s) {
	return "[]() -> ::idni::tref {\n"
		"\t\t\t\tusing node_t = ::idni::tau_lang::tau_pack::node_t;\n"
		"\t\t\t\t::idni::tau_lang::tree<node_t>::constant c = "
		"::idni::tau_lang::str_ba::of(" + str_cpp_literal(s) + ");\n"
		"\t\t\t\t::idni::tref raw = "
		"::idni::tau_lang::ba_constants<node_t>::get(c, "
		"::idni::tau_lang::ba_descriptor<::idni::tau_lang::str_ba, node_t>"
		"::type_tree());\n"
		"\t\t\t\treturn ::idni::tau_lang::tree<node_t>::get("
		"::idni::tau_lang::tree<node_t>::bf, raw);\n"
		"\t\t\t}()";
}

/// The codegen_witness capability: the string str_solve gives @p var in the
/// conjunction @p conj of comparisons with literals; nullopt when it compares
/// @p var with anything else or has no solution.
template <NodeType node>
std::optional<std::string> str_codegen_witness(tref var, tref conj) {
	using tau = tree<node>;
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
			return str_constant_expr(*str_constant_of<node>(tau::get(v)));
	return str_constant_expr(str_of_end(false));
}

/// The codegen_constant_expr capability: the string of the constant @p cst.
template <NodeType node>
result<std::optional<std::string>> str_codegen_constant_expr(tref cst) {
	result<std::optional<std::string>> r;
	const auto s = str_constant_of<node>(tree<node>::get(cst));
	if (!s) return r.with_value(std::nullopt);
	return r.with_value(str_constant_expr(*s));
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__STR__STR_CODEGEN_TMPL_H__
