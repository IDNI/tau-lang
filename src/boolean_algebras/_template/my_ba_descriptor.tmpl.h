// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS___TEMPLATE__MY_BA_DESCRIPTOR_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS___TEMPLATE__MY_BA_DESCRIPTOR_TMPL_H__

#include "boolean_algebras/ba_descriptor_named.h"

namespace idni::tau_lang {

inline bool is_my_ba_one(const my_ba& x) { return x.value; }
inline bool is_my_ba_zero(const my_ba& x) { return !x.value; }

template <typename... BAs>
struct ba_descriptor<my_ba, node<BAs...>>
	: ba_descriptor_named<ba_descriptor<my_ba, node<BAs...>>, my_ba, node<BAs...>>,
	  ba_canonical_ends<my_ba, is_my_ba_one, is_my_ba_zero>,
	  ba_atomless
{
	TAU_BA_LITERALS("my_ba", "1", "0")
	static constexpr int default_type_priority = 50;

	// Placeholder for an atomless algebra. Supply a proper split with
	// your value type, or choose the matching classification instead.
	static result<my_ba> normalize(const my_ba& x) { return result<my_ba>{x}; }
	static result<my_ba> splitter(const my_ba& x, splitter_type) {
		return result<my_ba>{x};
	}
	static tref splitter_one(tref) { return nullptr; }

	static tref simplify_symbol(tref sym) { return sym; }
	static result<tref> simplify_term(tref term) { return result<tref>{term}; }

	static result<typename node<BAs...>::constant_with_type>
	parse(const std::string& src, tref) {
		return parse_my_ba<BAs...>(src);
	}
};

} // namespace idni::tau_lang

// Omit the hooks header if the algebra has no rewrite hooks.
#include "boolean_algebras/_template/my_ba_ba_hooks_ext.tmpl.h"

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS___TEMPLATE__MY_BA_DESCRIPTOR_TMPL_H__
