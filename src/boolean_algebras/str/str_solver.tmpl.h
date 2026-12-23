// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file str_solver.tmpl.h
 * @brief A model of a system of equalities and disequalities of strings.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__STR__STR_SOLVER_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__STR__STR_SOLVER_TMPL_H__

#include <algorithm>
#include <numeric>
#include <optional>
#include <string>
#include <vector>

#include "solver_types.h"
#include "tau_diagnostics.h"
#include "boolean_algebras/str/str_ba_hooks_ext.tmpl.h"

namespace idni::tau_lang {

/// The string @p s as a term of the type @p type_id.
template <NodeType node>
tref str_constant(const std::string& s, size_t type_id) {
	using tau = tree<node>;
	const typename tau::constant c = str_ba::of(s);
	return tau::get(tau::bf, ba_constants<node>::get(c, type_id));
}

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
	struct term {
		tref t;                             // the bf node
		std::optional<std::string> literal;
		std::string name;                   // of a variable
	};
	std::vector<term> terms;
	std::vector<std::pair<size_t, size_t>> equal, unequal;
	auto index_of = [&](tref t) -> std::optional<size_t> {
		const auto& b = tau::get(t);
		auto literal = str_constant_of<node>(b);
		if (!literal && !(b.is(tau::bf) && b.has_child()
			&& b[0].is(tau::variable))) return std::nullopt;
		for (size_t i = 0; i < terms.size(); ++i)
			if (literal ? terms[i].literal == literal
				: tau::subtree_equals(terms[i].t, t)) return i;
		std::string name = literal ? std::string{}
			: tau::get(untype<node>(b.first())).to_str();
		terms.push_back({ t, std::move(literal), std::move(name) });
		return terms.size() - 1;
	};
	for (tref atom : sys) {
		tref a = atom;
		bool positive = true;
		while (tau::get(a).is(tau::wff) && tau::get(a).has_child()
			&& tau::get(a)[0].is(tau::wff_neg))
				a = tau::get(a)[0].first(), positive = !positive;
		const auto& t = tau::get(a);
		if (t.equals_T() || t.equals_F()) {
			if (t.equals_T() == positive) continue;
			return r.with_value(std::nullopt);
		}
		std::optional<size_t> x, y;
		if (t.is(tau::wff) && t.has_child()
			&& (t[0].is(tau::bf_eq) || t[0].is(tau::bf_neq)))
				x = index_of(t[0].first()), y = index_of(t[0].second());
		if (!x || !y) {
			if (tref ref = t.find_top(is<node, tau::ref>))
				return r.with_error(code::not_found, "unresolved function or "
					"predicate symbol: no definition applies to it",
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
	const size_t n = terms.size();
	std::vector<size_t> up(n);
	std::iota(up.begin(), up.end(), size_t{0});
	auto root = [&](size_t i) {
		while (up[i] != i) i = up[i] = up[up[i]];
		return i;
	};
	for (auto [a, b] : equal) up[root(a)] = root(b);
	std::vector<std::optional<std::string>> value(n);
	std::vector<const std::string*> name(n, nullptr);
	for (size_t i = 0; i < n; ++i) {
		const size_t c = root(i);
		if (terms[i].literal) {
			if (value[c] && value[c] != terms[i].literal)
				return r.with_value(std::nullopt);
			value[c] = terms[i].literal;
		} else if (!name[c] || terms[i].name < *name[c])
			name[c] = &terms[i].name;
	}
	std::vector<std::vector<size_t>> apart(n);
	for (auto [a, b] : unequal) {
		a = root(a), b = root(b);
		if (a == b) return r.with_value(std::nullopt);
		apart[a].push_back(b);
		apart[b].push_back(a);
	}
	std::vector<size_t> open;
	for (size_t i = 0; i < n; ++i)
		if (root(i) == i && !value[i]) open.push_back(i);
	std::ranges::sort(open, [&](size_t a, size_t b) {
		return *name[a] < *name[b]; });
	for (size_t c : open) {
		std::vector<std::string> used;
		for (size_t d : apart[c]) if (value[d]) used.push_back(*value[d]);
		value[c] = str_fresh(std::move(used));
	}
	solution<node> model;
	for (size_t i = 0; i < n; ++i)
		if (!terms[i].literal) model[terms[i].t] = str_constant<node>(
			*value[root(i)], options.type_id);
	return r.with_value(std::move(model));
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__STR__STR_SOLVER_TMPL_H__
