// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file str_ba_hooks_ext.tmpl.h
 * @brief The hooks that decide `=` and `!=` between two known strings.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__STR__STR_BA_HOOKS_EXT_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__STR__STR_BA_HOOKS_EXT_TMPL_H__

#include <optional>
#include <string>
#include <variant>

#include "boolean_algebras/ba_descriptor.h"

namespace idni::tau_lang {

/**
 * @brief The string the term @p t names: a constant, or the typed 0 or 1 of
 * core (str_of_end); nullopt for anything else. @p t is the term's node, with
 * or without its `bf` around it.
 */
template <NodeType node>
std::optional<std::string> str_constant_of(const tree<node>& t) {
	using tau = tree<node>;
	const auto& c = t.is(tau::bf) && t.has_child() ? t[0] : t;
	if (c.is(tau::bf_f) || c.is(tau::bf_t))
		return str_of_end(c.is(tau::bf_t));
	if (!c.is_ba_constant()) return std::nullopt;
	const auto v = c.get_ba_constant();
	if (!std::holds_alternative<str_ba>(v)) return std::nullopt;
	const std::string* s = std::get<str_ba>(v).single();
	return s ? std::optional<std::string>(*s) : std::nullopt;
}

/// The comparison hooks of `str`. An order comparison never reaches them: the
/// type check refuses it.
template <typename... PackBAs>
struct ba_wff_hooks<str_ba, node<PackBAs...>> {
	using node_t = node<PackBAs...>;
	using tau = tree<node_t>;

	/// The comparison @p r with the children @p ch as T or F when both sides
	/// are known strings; nullptr leaves it as an atom.
	static tref eq(const tref* ch, tref r, bool equal) {
		const tau& a = tau::get(ch[0])[0];
		const tau& b = tau::get(ch[0])[1];
		const size_t ta = a[0].get_ba_type(), tb = b[0].get_ba_type();
		// two types are a type error, which the type check reports
		if (ta && tb && ta != tb) return nullptr;
		const auto x = str_constant_of<node_t>(a);
		const auto y = str_constant_of<node_t>(b);
		if (!x || !y) return nullptr;
		return tau::get((*x == *y) == equal ? tau::_T() : tau::_F(), r);
	}
	static tref wff_eq(const tref* ch, tref r) { return eq(ch, r, true); }
	static tref wff_neq(const tref* ch, tref r) { return eq(ch, r, false); }
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__STR__STR_BA_HOOKS_EXT_TMPL_H__
