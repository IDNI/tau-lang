// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__VALUE_PARAMETERS_H__
#define __IDNI__TAU__VALUE_PARAMETERS_H__

#include "tau_tree.h"
#include "ba_reading.h"
#include "boolean_algebras/ba_descriptor.h"

namespace idni::tau_lang {

// Whether @p n is an uninterpreted constant as a literal holds it: a `bf`
// over a variable named by a uconst_name.
template <NodeType node>
bool is_parameter_constant(tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	return t.is(tau::bf) && t.child_is(tau::variable)
		&& tau::get(tau::trim(n)).child_is(tau::uconst_name);
}

// The variable of a value key: the key itself, or the variable under a
// `bf` (program_set_parameter::constant, build_bf_uconst).
template <NodeType node>
tref value_key_variable(tref key) {
	using tau = tree<node>;
	return tau::get(key).is(tau::bf) && tau::get(key).has_child()
		? tau::trim(key) : key;
}

// Apply a formula transformation inside a constant of an algebra whose
// values can read parameters. The algebra keeps the value's interpretation.
template <NodeType node, typename Transform>
tref map_value_formulas(tref b, const Transform& transform) {
	using tau = tree<node>;
	const auto& leaf = tau::get(b)[0];
	if (!leaf.is_ba_constant() || leaf.get_ba_constant_id() == 0) return b;
	return std::visit([&](const auto& x) -> tref {
		using BA = std::decay_t<decltype(x)>;
		if constexpr (ba_has_parameter_formulas<node, BA>) {
			auto y = ba_descriptor<BA, node>::map_parameter_formulas(x, transform);
			if (y) return tau::build_bf_ba_constant(
				typename node::constant(*y), leaf.get_ba_type());
		}
		return b;
	}, leaf.get_ba_constant());
}

// A value is a leaf of the surrounding syntax tree. Only named constants
// cross that boundary. Visit or replace their terms simultaneously, using
// the same walk for a decision, a program set and a solution.
//
// Inside a run's step or update (run_values_depth) the walk stays outside
// the values: the run has put in the constants it holds, and a name left in
// a value is a label of that value. As an unknown of the question it would
// be a symbol the step's solver tries to write. With @p labels these names
// are visited too, for a caller that asks only whether a value holds one.
template <NodeType node, typename Visit>
tref map_parameters(tref fm, const Visit& visit, bool inside = false,
	bool labels = false)
{
	using tau = tree<node>;
	if (!fm) return fm;
	const bool enter = labels || run_values_depth == 0;
	subtree_map<node, tref> changes;
	for (tref b : tau::get(fm).select_top([](tref n) {
		return is_parameter_constant<node>(n)
			|| tau::get(n).child_is(tau::ba_constant); }))
	{
		tref mapped = is_parameter_constant<node>(b) ? visit(b, inside)
			: !enter ? b : map_value_formulas<node>(b, [&](tref inner) {
				return map_parameters<node>(inner, visit, true, labels);
			});
		if (mapped != b) changes.emplace(b, mapped);
	}
	return changes.empty() ? fm : rewriter::replace<node>(fm, changes);
}

// The names of @p fm: each uninterpreted constant once, by name and type, as a
// `bf`, in the order of the text. A value is read as the text it stands for, so
// a definition counts where it is called. @p labels as for map_parameters.
template <NodeType node>
trefs names_of(tref fm, bool labels = false) {
	trefs names;
	subtree_set<node> seen;
	map_parameters<node>(fm, [&](tref b, bool) {
		if (seen.insert(tree<node>::trim(b)).second) names.push_back(b);
		return b;
	}, false, labels);
	return names;
}

template <NodeType node>
subtree_set<node> parameters_in_values(tref fm, bool labels = false) {
	using tau = tree<node>;
	subtree_set<node> params;
	map_parameters<node>(fm, [&](tref b, bool inside) {
		if (inside) params.insert(tau::get(tau::bf, tau::trim(b)));
		return b;
	}, false, labels);
	return params;
}

template <NodeType node>
tref bind_parameters(tref fm, const subtree_map<node, tref>& values,
	bool inside_only = false)
{
	using tau = tree<node>;
	if (values.empty()) return fm;
	subtree_map<node, tref> by_variable;
	for (const auto& [key, value] : values)
		by_variable.emplace(value_key_variable<node>(key), value);
	return map_parameters<node>(fm, [&](tref b, bool inside) {
		if (inside_only && !inside) return b;
		auto it = by_variable.find(tau::trim(b));
		return it == by_variable.end() ? b : it->second;
	});
}

// With no truth value, find a rigid predicate on the parameters inside a
// coefficient. With a truth value, specialize every such occurrence while
// keeping its original temporal and quantifier scopes. A label has none
// (map_parameters).
template <NodeType node>
tref parameter_guard(tref fm, tref& guard, tref truth,
	bool inside = false) {
	using tau = tree<node>;
	if (run_values_depth > 0) return fm;
	if (inside && !truth && !guard) {
		guard = tau::get(fm).find_top([](tref n) {
			const auto& t = tau::get(n);
			if (!is_atomic_fm<node>(n) || t.find_top([](tref m) {
				return is_io_var<node>(m) || is_temporal_quantifier<node>(m)
					|| tau::get(m).is(tau::constraint);
			})) return false;
			const auto& vars = get_free_vars<node>(n);
			return !vars.empty() && std::ranges::all_of(vars, [](tref v) {
				return tau::get(v).child_is(tau::uconst_name); });
		});
	}
	if (!truth && guard) return fm;
	if (inside && truth) fm = rewriter::replace<node>(fm, guard, truth);
	subtree_map<node, tref> changes;
	for (tref b : tau::get(fm).select_top(is_child<node, tau::ba_constant>)) {
		tref mapped = map_value_formulas<node>(b, [&](tref inner) {
			return parameter_guard<node>(inner, guard, truth, true);
		});
		if (!truth && guard) break;
		if (mapped != b) changes.emplace(b, mapped);
	}
	return changes.empty() ? fm : rewriter::replace<node>(fm, changes);
}

// A parameter can constrain the very block it appears in, as in c=A(c).
// Each branch removes its chosen predicate from all coefficient bodies.
// @p held is the conjunction of the guards chosen above (nullptr for none):
// a branch whose guard contradicts them is F, and is not built. The
// guards are conditions on the parameters alone, so n guards on one
// parameter leave at most as many branches as the regions they cut, not
// 2^n. A contradiction that stays undecided keeps its branch.
template <NodeType node>
tref expose_parameter_guards(tref fm, const std::function<bool(tref)>& impossible,
	tref held = nullptr)
{
	using tau = tree<node>;
	tref guard = nullptr;
	parameter_guard<node>(fm, guard, nullptr);
	if (!guard) return fm;
	auto branch = [&](tref chosen, tref truth) -> tref {
		tref now = held ? tau::build_wff_and(held, chosen) : chosen;
		if (held && parameters_in_values<node>(now).empty() && impossible(now))
			return tau::_F();
		return tau::build_wff_and(chosen, expose_parameter_guards<node>(
			parameter_guard<node>(fm, guard, truth), impossible, now));
	};
	return tau::build_wff_or(branch(guard, tau::_T()),
		branch(tau::build_wff_neg(guard), tau::_F()));
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__VALUE_PARAMETERS_H__
