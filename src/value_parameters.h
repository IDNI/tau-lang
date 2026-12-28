// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__VALUE_PARAMETERS_H__
#define __IDNI__TAU__VALUE_PARAMETERS_H__

#include "tau_tree.h"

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

// One name per variable at this depth. All literals of a set share
// the same names. A value inside one of them has its own signature.
template <NodeType node>
void for_each_parameter(tref fm, subtree_set<node>& seen, const auto& add) {
	using tau = tree<node>;
	if (!fm) return;
	for (tref b : tau::get(fm).select_top(is_parameter_constant<node>))
		if (tref v = tau::trim(b); seen.insert(v).second) add(b, v);
}

template <NodeType node>
trefs names_of(tref fm) {
	trefs names;
	subtree_set<node> seen;
	for_each_parameter<node>(fm, seen, [&](tref b, tref) { names.push_back(b); });
	return names;
}

// The library can fix parameters of a program set before deciding it.
// Replace all their occurrences simultaneously, at the literal's depth.
template <NodeType node>
tref bind_parameters(tref fm, const subtree_map<node, tref>& values) {
	using tau = tree<node>;
	if (!fm || values.empty()) return fm;
	subtree_map<node, tref> by_variable, changes;
	for (const auto& [key, value] : values)
		by_variable.emplace(value_key_variable<node>(key), value);
	for (tref b : tau::get(fm).select_top(is_parameter_constant<node>))
		if (auto it = by_variable.find(tau::trim(b)); it != by_variable.end())
			changes.emplace(b, it->second);
	return changes.empty() ? fm : rewriter::replace<node>(fm, changes);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__VALUE_PARAMETERS_H__
