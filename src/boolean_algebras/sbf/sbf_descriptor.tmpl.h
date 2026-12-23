// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file sbf_descriptor.tmpl.h
 * @brief Descriptor through which core reaches the SBF Boolean algebra.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__SBF__SBF_DESCRIPTOR_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__SBF__SBF_DESCRIPTOR_TMPL_H__

#include <map>
#include <optional>
#include <set>
#include <string>

#include "boolean_algebras/sbf/parser/sbf_parser.generated.h"
#include "boolean_algebras/ba_descriptor_named.h"
#include "boolean_algebras/ba_literal_parse.h"

namespace idni::tau_lang {

// Defined in sbf_codegen.tmpl.h, included at this file's end; declared here
// so the descriptor's own definition context can name it.
inline result<std::optional<std::string>> sbf_codegen_constant_text(
	const sbf_ba& v);
inline std::optional<sbf_ba> sbf_codegen_constant(const std::string& text);

/// The descriptor of the BDD-backed simple Boolean formula algebra (`sbf`).
template <typename... PackBAs>
struct ba_descriptor<sbf_ba, node<PackBAs...>>
	: ba_descriptor_named<ba_descriptor<sbf_ba, node<PackBAs...>>,
		sbf_ba, node<PackBAs...>>
{
	using node_t = node<PackBAs...>;
	using tau = tree<node_t>;
	/// The members derived from type_name (ba_descriptor_named).
	using named = ba_descriptor_named<ba_descriptor, sbf_ba, node_t>;
	using named::bf_constant;

	/// The type name, `sbf`.
	static constexpr const char* type_name = "sbf";
	/// The value order for atomless witness selection, independent of pool ids.
	static std::weak_ordering witness_order(const sbf_ba& x, const sbf_ba& y) {
		return sbf_canonical_compare(x, y) <=> 0;
	}

	/// The variables of the sbf constant @p c, each as the sbf constant of
	/// that variable, in the canonical order of sbf atoms (by name);
	/// nullopt for a node that is no sbf constant.
	static std::optional<std::vector<tref>> constant_atoms(tref c) {
		const auto& t = tau::get(c);
		const auto& x = t.is(tau::bf) && t.has_child() ? t[0] : t;
		if (!x.is_ba_constant()) return std::nullopt;
		auto v = x.get_ba_constant();
		if (!std::holds_alternative<sbf_ba>(v)) return std::nullopt;
		std::vector<tref> atoms;
		for (int_t a : sbf_canonical_atoms(std::get<sbf_ba>(v)))
			atoms.push_back(bf_constant(
				bdd_handle<Bool>::bit(true, lit_var(a))));
		return atoms;
	}

	/// Priority for the pack's default type (lower wins).
	static constexpr int default_type_priority = 1;

	/** @brief The 64-bit hash of the function by the names of its variables
	 * (bdd_handle::hash), the same in every session: std::hash keeps 32 bits
	 * on wasm32. */
	static std::uint64_t hash_constant(const sbf_ba& x) { return x->hash(); }
	/// sbf is atomless.
	static constexpr bool atomless = true;
	/// sbf is not a non-aba omega-categorical algebra.
	static constexpr bool non_aba_omcat = false;

	/** @brief sbf can carry a plain 0 or 1. */
	static constexpr bool can_host_bool = true;

	/** @brief Keep sbf's own grammar in step with core's var/charvar mode. */
	static void set_charvar(bool charvar) {
		std::set<std::string> guards{ charvar ? "charvar" : "var" };
		sbf_parser::instance().get_grammar()
			.set_enabled_productions(guards);
		sbf_charvar = charvar;
	}

	/// Whether @p x is the BDD true; BDDs are canonical, so this is also
	/// the semantic answer.
	static bool is_syntactic_one(const sbf_ba& x) { return is_sbf_one(x); }

	/// Whether @p x is the BDD false.
	static bool is_syntactic_zero(const sbf_ba& x) { return is_sbf_zero(x); }

	/// Whether @p x is one; always decided, never an error.
	static result<bool> is_one(const sbf_ba& x) { return result<bool>{is_sbf_one(x)}; }

	/// Whether @p x is zero; always decided, never an error.
	static result<bool> is_zero(const sbf_ba& x) { return result<bool>{is_sbf_zero(x)}; }

	/// The spelling of the sbf one, `1`.
	static std::string literal_one(tref) { return "1"; }

	/// The spelling of the sbf zero, `0`.
	static std::string literal_zero(tref) { return "0"; }

	/** @brief The sbf constant holding @p value (0 or 1), wrapped as a bf constant; nullptr for any other value. */
	static tref value_constant(size_t, size_t value) {
		if (value > 1) return nullptr;
		return bf_constant(value ? sbf_one() : sbf_zero());
	}

	/// The value of the bf or ba_constant @p c; none when it is no sbf constant.
	static std::optional<sbf_ba> value_of_constant(tref c) {
		const auto& t = tau::get(c);
		const auto& x = t.is(tau::bf) && t.has_child() ? t[0] : t;
		if (!x.is_ba_constant()) return std::nullopt;
		const auto v = x.get_ba_constant();
		const sbf_ba* f = std::get_if<sbf_ba>(&v);
		return f ? std::optional<sbf_ba>(*f) : std::nullopt;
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

	/// @p x unchanged: a BDD is already in normal form.
	static result<sbf_ba> normalize(const sbf_ba& x) {
		return result<sbf_ba>{normalize_sbf(x)};
	}

	/// A splitter of @p x of kind @p st (sbf_splitter).
	static result<sbf_ba> splitter(const sbf_ba& x, splitter_type st) {
		return result<sbf_ba>{sbf_splitter(x, st)};
	}

	/// A bad splitter of one, wrapped as an sbf bf constant.
	static tref splitter_one(tref) {
		return bf_constant(sbf_splitter_one());
	}

	/// @p sym unchanged: sbf has no symbol simplification.
	static tref simplify_symbol(tref sym) { return simplify_sbf_symbol(sym); }

	/// @p term unchanged: sbf has no term simplification.
	static result<tref> simplify_term(tref term) { return result<tref>{simplify_sbf_term(term)}; }

	/// Parse @p src as an sbf literal; the type tree argument is ignored.
	static result<typename node_t::constant_with_type>
	parse(const std::string& src, tref)
	{
		return parse_sbf<PackBAs...>(src);
	}

	/**
	 * @brief `true` when @p src is a truncated sbf literal, not a bad one.
	 *
	 * Distinct from `parse` failing, which cannot tell the two apart; the REPL
	 * keeps reading on truncation and stops on a genuine syntax error.
	 */
	static bool literal_incomplete(const std::string& src) {
		return literal_incomplete_with<sbf_parser>(src);
	}

	/** @brief What a constant of the type is, for a refused one. */
	static std::string constant_form(tref) {
		return "0, 1, or an expression over names such as a & b'";
	}

	/** @brief @p v as the text a generated program holds. */
	static result<std::optional<std::string>> codegen_constant_text(
		const sbf_ba& v)
	{
		return sbf_codegen_constant_text(v);
	}

	/** @brief The element codegen_constant_text wrote. */
	static std::optional<sbf_ba> codegen_constant(tref,
		const std::string& text)
	{
		return sbf_codegen_constant(text);
	}
};

} // namespace idni::tau_lang

#include "boolean_algebras/sbf/sbf_codegen.tmpl.h"

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__SBF__SBF_DESCRIPTOR_TMPL_H__
