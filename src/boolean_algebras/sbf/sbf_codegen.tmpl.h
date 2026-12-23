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
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "boolean_algebras/sbf/sbf_ba.h"

namespace idni::tau_lang {

// The codegen_constant_text capability: `F`, `T`, or the BDD of @p v: how many
// variables it has, their names in its order, and its nodes, children first,
// each as the place of its variable and its two cofactors: `T`, `F` or the
// number of an earlier node. `X & Y` is `2 X Y 1 T F 0 0 F` where X is above Y.
// The names, since the numbers of the variables differ between processes; the
// order, since a BDD can be exponentially larger in another one. An error when
// a variable has no name in var_dict.
inline result<std::optional<std::string>> sbf_codegen_constant_text(
	const sbf_ba& v)
{
	result<std::optional<std::string>> r;
	if (v->is_zero()) return r.with_value("F");
	if (v->is_one()) return r.with_value("T");
	struct bdd_node { uint_t var; long high, low; };
	std::vector<bdd_node> nodes;
	// the order of a BDD is that of the numbers of its variables
	std::map<uint_t, size_t> place;
	v->number_nodes([&](uint_t var, long high, long low) {
		nodes.push_back({ var, high, low });
		place.emplace(var, 0);
	});
	std::string text = std::to_string(place.size());
	size_t next = 0;
	for (auto& [var, at] : place) {
		TAU_TRY(std::string name, var_dict(static_cast<sym_t>(var)));
		text += ' ' + name;
		at = next++;
	}
	auto cofactor = [&](long id) {
		text += id == -1 ? " F" : id == -2 ? " T" : ' ' + std::to_string(id);
	};
	for (const auto& n : nodes) {
		text += ' ' + std::to_string(place.at(n.var));
		cofactor(n.high), cofactor(n.low);
	}
	return r.with_value(std::move(text));
}

// The codegen_constant capability: the BDD sbf_codegen_constant_text wrote.
// Its variables are interned in the order written, so that a process that has
// none of them yet builds the BDD in that order.
inline std::optional<sbf_ba> sbf_codegen_constant(const std::string& text) {
	using handle = bdd_handle<Bool>;
	if (text == "F") return handle::hfalse;
	if (text == "T") return handle::htrue;
	std::istringstream in(text);
	std::string word;
	// the next word as a number below @p bound
	auto number = [](const std::string& s, size_t bound)
		-> std::optional<size_t>
	{
		size_t n = 0;
		auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), n);
		if (error != std::errc{} || end != s.data() + s.size() || n >= bound)
			return std::nullopt;
		return n;
	};
	if (!(in >> word)) return std::nullopt;
	const auto count = number(word, text.size());
	if (!count) return std::nullopt;
	std::vector<uint_t> vars;
	while (vars.size() < *count) {
		if (!(in >> word)) return std::nullopt;
		vars.push_back(static_cast<uint_t>(var_dict(word)));
	}
	std::vector<sbf_ba> nodes;
	auto cofactor = [&]() -> std::optional<sbf_ba> {
		if (!(in >> word)) return std::nullopt;
		if (word == "F") return handle::hfalse;
		if (word == "T") return handle::htrue;
		const auto id = number(word, nodes.size());
		if (!id) return std::nullopt;
		return nodes[*id];
	};
	while (in >> word) {
		const auto var = number(word, vars.size());
		if (!var) return std::nullopt;
		const auto high = cofactor(), low = cofactor();
		if (!high || !low) return std::nullopt;
		nodes.push_back((handle::bit(true, vars[*var]) & *high)
			| (handle::bit(false, vars[*var]) & *low));
	}
	if (nodes.empty()) return std::nullopt;
	return nodes.back();
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__SBF__SBF_CODEGEN_TMPL_H__
