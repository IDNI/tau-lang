// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file str_solver.tmpl.h
 * @brief A model of a system of equalities and disequalities of strings.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__STR__STR_SOLVER_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__STR__STR_SOLVER_TMPL_H__

#include <algorithm>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "solver_types.h"
#include "tau_diagnostics.h"
#include "union_find.h"
#include "boolean_algebras/str/str_ba_hooks_ext.tmpl.h"

namespace idni::tau_lang {

/// The string @p s as a term of the type @p type_id.
template <NodeType node>
tref str_constant(const std::string& s, size_t type_id) {
	using tau = tree<node>;
	const typename tau::constant c = str_ba::of(s);
	return tau::get(tau::bf, ba_constants<node>::get(c, type_id));
}

// Number both kinds of terms in encounter order. Two spellings of a
// literal name the same bytes. Only the typed tree identifies a variable.
template <NodeType node>
struct str_terms {
	struct variable {
		tref term;         // the bf node
		size_t index;
		std::string name;  // of a variable
	};
	std::vector<variable> variables;
	std::map<std::string, size_t> literals;
	subtree_map<node, size_t> indices;

	std::optional<size_t> index_of(tref t) {
		using tau = tree<node>;
		const size_t next = variables.size() + literals.size();
		const auto& b = tau::get(t);
		if (auto s = str_constant_of<node>(b))
			return literals.try_emplace(std::move(*s), next).first->second;
		if (!b.is(tau::bf) || !b.child_is(tau::variable)) return std::nullopt;
		const auto [it, fresh] = indices.try_emplace(t, next);
		if (fresh) variables.push_back({ t, next,
			tau::get(untype<node>(b.first())).to_str() });
		return it->second;
	}
};

/**
 * @brief The omcat_solve_inequality_system capability: strings for the
 * variables of @p sys that meet all its atoms.
 *
 * The equalities put the terms into classes. A class with two different
 * literals, or an atom `a != b` inside one class, refutes the system, and
 * nothing else does, since there are always more strings. A class with a
 * literal takes it. The others are taken in the order of their least variable
 * name, and each gets the least string (str_fresh) that no class it must
 * differ from has yet: `x != y` gives the empty string and `#x00`, two
 * variables that nothing separates may get the same one.
 * @return The model; an empty optional when there is none; an error for an
 * atom that is no comparison of variables and literals.
 */
template <NodeType node>
result<std::optional<solution<node>>> str_solve(
	const inequality_system<node>& sys, const solver_options& options)
{
	using tau = tree<node>;
	result<std::optional<solution<node>>> r;
	str_terms<node> terms;
	std::vector<std::pair<size_t, size_t>> equal, unequal;
	for (tref atom : sys) {
		tref a = atom;
		bool positive = true;
		while (tau::get(a).is(tau::wff) && tau::get(a).child_is(tau::wff_neg))
			a = tau::trim2(a), positive = !positive;
		const auto& t = tau::get(a);
		if (t.equals_T() || t.equals_F()) {
			if (t.equals_T() == positive) continue;
			return r.with_value(std::nullopt);
		}
		std::optional<size_t> x, y;
		if (t.is(tau::wff) && (t.child_is(tau::bf_eq) || t.child_is(tau::bf_neq))) {
			x = terms.index_of(t[0].first());
			y = terms.index_of(t[0].second());
		}
		if (!x || !y) {
			if (tref ref = t.find_top(is<node, tau::ref>))
				return r.with_error(code::not_found, messages::no_definition,
					{{label::value, truncate_for_message(
						tau::get(ref).to_str())}});
			return r.with_error(code::internal_error, "the str solver met "
				"an atom that compares no variables and literals",
				{{label::value, truncate_for_message(
					tau::get(atom).to_str())}});
		}
		(t[0].is(tau::bf_eq) == positive ? equal : unequal)
			.emplace_back(*x, *y);
	}
	const size_t n = terms.variables.size() + terms.literals.size();
	index_groups same(n);
	for (auto [a, b] : equal) same.join(a, b);
	std::vector<std::optional<std::string>> value(n);
	for (const auto& [s, i] : terms.literals) {
		auto& slot = value[same.root(i)];
		if (slot) return r.with_value(std::nullopt);
		slot = s;
	}
	std::vector<const std::string*> name(n, nullptr);
	for (const auto& v : terms.variables) {
		auto& least = name[same.root(v.index)];
		if (!least || v.name < *least) least = &v.name;
	}
	std::vector<std::vector<size_t>> apart(n);
	for (auto [a, b] : unequal) {
		a = same.root(a), b = same.root(b);
		if (a == b) return r.with_value(std::nullopt);
		apart[a].push_back(b);
		apart[b].push_back(a);
	}
	std::vector<size_t> open;
	for (size_t i = 0; i < n; ++i)
		if (same.root(i) == i && !value[i]) open.push_back(i);
	std::ranges::sort(open, [&](size_t a, size_t b) {
		return *name[a] < *name[b]; });
	for (size_t c : open) {
		std::vector<std::string> used;
		for (size_t d : apart[c]) if (value[d]) used.push_back(*value[d]);
		value[c] = str_fresh(std::move(used));
	}
	solution<node> model;
	for (const auto& v : terms.variables)
		model[v.term] = str_constant<node>(
			*value[same.root(v.index)], options.type_id);
	return r.with_value(std::move(model));
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__STR__STR_SOLVER_TMPL_H__
