// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__NLANG__NLANG_DESCRIPTOR_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__NLANG__NLANG_DESCRIPTOR_TMPL_H__

#include "boolean_algebras/ba_literal_parse.h"
#include "boolean_algebras/nlang/nlang_options.h"

namespace idni::tau_lang {

template <typename... BAs>
struct ba_descriptor<nlang_ba, node<BAs...>>
	: ba_literal_descriptor<nlang_ba, node<BAs...>,
		literal_incomplete_with<nlang_parser>>, ba_atomless,
	  ba_value_operations<nlang_ba, normalize_nlang, nlang_splitter>,
	  ba_splitter_of_one<nlang_ba, node<BAs...>, nlang_splitter_one>
{
	TAU_BA_PARSE(nlang, BAs)
	TAU_BA_LITERALS("nlang", "everything", "nothing")
	TAU_BA_OPTIONS(nlang_option_set, nlang_bind_options)

	static std::uint64_t hash_constant(const nlang_ba& x) { return nlang_hash(x); }

	// Comparing two constants can leave the process and need not be reproducible.
	static constexpr bool uses_oracle = true;

	// Past outputs cannot exhaust the choices. Even o[t] < o[t-1] can
	// continue indefinitely in this atomless algebra, so feasibility at
	// one step suffices when no input constrains the formula.
	static constexpr bool output_always_satisfiable_by_system = true;

	static bool is_syntactic_one(const nlang_ba& x) { return is_nlang_one(x); }
	static bool is_syntactic_zero(const nlang_ba& x) { return is_nlang_zero(x); }

	// Structure decides some constants. The oracle can fail on the rest.
	static result<bool> is_one(const nlang_ba& x) {
		return nlang_is_constant(x.fm, true);
	}
	static result<bool> is_zero(const nlang_ba& x) {
		return nlang_is_constant(x.fm, false);
	}
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__NLANG__NLANG_DESCRIPTOR_TMPL_H__
