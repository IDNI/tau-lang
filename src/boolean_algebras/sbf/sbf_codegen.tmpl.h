// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file sbf_codegen.tmpl.h
 * @brief The text of sbf's constants in a generated program.
 *
 * Included from sbf_descriptor.tmpl.h and nowhere else. sbf declares no
 * codegen_witness: a program solves its atoms at the step.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__SBF__SBF_CODEGEN_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__SBF__SBF_CODEGEN_TMPL_H__

#include <charconv>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "boolean_algebras/sbf/sbf_ba.h"

namespace idni::tau_lang {

// The codegen_constant_text capability: `F`, `T`, or the nodes of the BDD of
// @p v, children first, each as its variable and its two cofactors: `T`, `F`
// or the number of an earlier node. `X & Y` is `Y T F X 0 F` where X is above
// Y. The variables are named, since their numbers differ between processes.
// An error when a variable has no name in var_dict.
inline result<std::optional<std::string>> sbf_codegen_constant_text(
	const sbf_ba& v)
{
	result<std::optional<std::string>> r;
	if (v->is_zero()) return r.with_value("F");
	if (v->is_one()) return r.with_value("T");
	std::string text;
	auto cofactor = [&](long id) {
		text += ' ';
		text += id == -1 ? "F" : id == -2 ? "T" : std::to_string(id);
	};
	v->number_nodes([&](uint_t var, long high, long low) {
		auto name = var_dict(static_cast<sym_t>(var));
		if (!name.has_value()) {
			if (!r.has_error()) r.merge(std::move(name));
			return;
		}
		if (!text.empty()) text += ' ';
		text += name.value();
		cofactor(high), cofactor(low);
	});
	if (r.has_error()) return r;
	return r.with_value(std::move(text));
}

// The codegen_constant capability: the BDD sbf_codegen_constant_text wrote.
inline std::optional<sbf_ba> sbf_codegen_constant(const std::string& text) {
	using handle = bdd_handle<Bool>;
	std::vector<sbf_ba> nodes;
	auto part = [&](const std::string& s) -> std::optional<sbf_ba> {
		if (s == "F") return handle::hfalse;
		if (s == "T") return handle::htrue;
		size_t id = 0;
		auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), id);
		if (error != std::errc{} || end != s.data() + s.size()
			|| id >= nodes.size()) return std::nullopt;
		return nodes[id];
	};
	if (text == "F" || text == "T") return part(text);
	std::istringstream in(text);
	std::string name, high, low;
	while (in >> name) {
		if (!(in >> high >> low)) return std::nullopt;
		auto h = part(high), l = part(low);
		if (!h || !l) return std::nullopt;
		const auto var = static_cast<uint_t>(var_dict(name));
		nodes.push_back((handle::bit(true, var) & *h)
			| (handle::bit(false, var) & *l));
	}
	if (nodes.empty()) return std::nullopt;
	return nodes.back();
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__SBF__SBF_CODEGEN_TMPL_H__
