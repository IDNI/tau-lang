// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__SBF__SBF_DESCRIPTOR_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__SBF__SBF_DESCRIPTOR_TMPL_H__

#include <map>
#include <optional>
#include <set>
#include <string>

#include "boolean_algebras/ba_literal_parse.h"
#include "boolean_algebras/sbf/parser/sbf_parser.generated.h"
#include "boolean_algebras/sbf/sbf_codegen.tmpl.h"

namespace idni::tau_lang {

template <typename... BAs>
struct ba_descriptor<sbf_ba, node<BAs...>>
	: ba_literal_descriptor<sbf_ba, node<BAs...>,
		literal_incomplete_with<sbf_parser>>, ba_atomless,
	  ba_canonical_ends<sbf_ba, is_sbf_one, is_sbf_zero>,
	  ba_value_operations<sbf_ba, normalize_sbf, sbf_splitter>,
	  ba_splitter_of_one<sbf_ba, node<BAs...>, sbf_splitter_one>,
	  ba_codegen_constants<sbf_ba, sbf_codegen_constant_text, sbf_codegen_constant>
{
	TAU_BA_PARSE(sbf, BAs)
	using ba_descriptor_named<ba_descriptor, sbf_ba, node<BAs...>>::bf_constant;

	TAU_BA_LITERALS("sbf", "1", "0",
		"0, 1, or an expression over names such as a & b'")
	static constexpr int default_type_priority = 1;
	static constexpr bool can_host_bool = true;

	// Both choices depend on variable names, independently of pool ids.
	static std::uint64_t hash_constant(const sbf_ba& x) { return x->hash(); }
	static std::weak_ordering witness_order(const sbf_ba& x, const sbf_ba& y) {
		return sbf_canonical_compare(x, y) <=> 0;
	}

	/** @brief Keep sbf's own grammar in step with core's var/charvar mode. */
	static void set_charvar(bool charvar) {
		std::set<std::string> guards{ charvar ? "charvar" : "var" };
		sbf_parser::instance().get_grammar()
			.set_enabled_productions(guards);
		sbf_charvar = charvar;
	}

	static tref value_constant(size_t, size_t value) {
		if (value > 1) return nullptr;
		return bf_constant(value ? sbf_one() : sbf_zero());
	}

	/// The value of the bf or ba_constant @p c; none when it is no sbf constant.
	static std::optional<sbf_ba> value_of_constant(tref c) {
		return ba_operand_value<sbf_ba, tree<node<BAs...>>>(c);
	}

	/// The sbf that is the letter @p name.
	static sbf_ba letter_value(const std::string& name) {
		sbf_one(); // sets the engine up
		return bdd_handle<Bool>::bit(true, lit_var(var_dict(name)));
	}

	/// The sbf constant @p c with its letters x1 .. xk replaced by 0 or 1 as
	/// @p bits say: the value of the function `c` at a point of {0, 1}^k.
	static tref constant_at_letters(tref c, const std::vector<bool>& bits) {
		const auto f = value_of_constant(c);
		if (!f) return c;
		std::map<int_t, sbf_ba> letters;
		for (size_t i = 0; i < bits.size(); ++i)
			letters.emplace(var_dict("x" + std::to_string(i + 1)),
				bits[i] ? sbf_one() : sbf_zero());
		return bf_constant((*f)->compose(letters));
	}

	/// The names of the letters the sbf constant @p c depends on.
	static std::set<std::string> constant_letters(tref c) {
		std::set<std::string> names;
		const auto f = value_of_constant(c);
		if (!f) return names;
		for (int_t v : (*f)->get_vars()) {
			if (auto n = var_dict(v); n.has_value()) names.insert(n.value());
			else note_pending_failure(std::move(n));
		}
		return names;
	}

	/// The sbf constant that is the letter @p name.
	static tref letter_constant(const std::string& name) {
		return bf_constant(letter_value(name));
	}

	/// The sbf constant @p c with the letters renamed as @p to says.
	static tref constant_with_letters(tref c,
		const std::map<std::string, std::string>& to)
	{
		const auto f = value_of_constant(c);
		if (!f) return c;
		std::map<int_t, sbf_ba> letters;
		for (const auto& [from, name] : to)
			letters.emplace(var_dict(from), letter_value(name));
		return bf_constant((*f)->compose(letters));
	}
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__SBF__SBF_DESCRIPTOR_TMPL_H__
