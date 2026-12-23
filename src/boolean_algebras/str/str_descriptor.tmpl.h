// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file str_descriptor.tmpl.h
 * @brief The descriptor through which core reaches the type `str`.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__STR__STR_DESCRIPTOR_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__STR__STR_DESCRIPTOR_TMPL_H__

#include <optional>
#include <string>
#include <vector>

#include "boolean_algebras/ba_descriptor_named.h"
#include "boolean_algebras/ba_literal_parse.h"
#include "ba_types.h"
#include "solver_types.h"
#include "tau_diagnostics.h"
#include "boolean_algebras/str/str_ba_hooks_ext.tmpl.h"
#include "boolean_algebras/str/str_qe.tmpl.h"
#include "boolean_algebras/str/str_solver.tmpl.h"
#include "boolean_algebras/str/str_codegen.tmpl.h"

namespace idni::tau_lang {

/**
 * @brief The descriptor of `str`: points compared by equality alone, without
 * a Boolean operation and without an order.
 *
 * The typed 0 and 1 of core are the strings str_of_end gives. No
 * `bare_end_point` is declared, so a 0 or 1 a user writes beside a string is
 * refused instead of read as one of them.
 */
template <typename... PackBAs>
struct ba_descriptor<str_ba, node<PackBAs...>>
	: ba_descriptor_named<ba_descriptor<str_ba, node<PackBAs...>>,
		str_ba, node<PackBAs...>>
{
	using node_t = node<PackBAs...>;
	using tau = tree<node_t>;

	static constexpr const char* type_name = "str";
	static constexpr int default_type_priority = 50;
	static constexpr bool atomless = false;
	static constexpr bool non_aba_omcat = true;

	/// The order of the values for choices that must not follow pool ids.
	static std::weak_ordering witness_order(const str_ba& x, const str_ba& y) {
		return x <=> y;
	}
	static std::uint64_t hash_constant(const str_ba& x) { return str_hash(x); }

	static bool is_syntactic_one(const str_ba& x) { return x == true; }
	static bool is_syntactic_zero(const str_ba& x) { return x == false; }
	static result<bool> is_one(const str_ba& x) {
		return result<bool>{ x == true };
	}
	static result<bool> is_zero(const str_ba& x) {
		return result<bool>{ x == false };
	}
	static std::string literal_one(tref) {
		return str_literal(str_of_end(true));
	}
	static std::string literal_zero(tref) {
		return str_literal(str_of_end(false));
	}

	static result<str_ba> normalize(const str_ba& x) {
		return result<str_ba>{ x };
	}
	static result<str_ba> splitter(const str_ba& x, splitter_type) {
		return result<str_ba>{ str_splitter(x) };
	}
	/// A value of the type, since a point has no part.
	static tref splitter_one(tref) {
		return zero_constant(ba_type_id<str_ba, node_t>());
	}
	static tref simplify_symbol(tref sym) { return sym; }
	static result<tref> simplify_term(tref term) {
		return result<tref>{ term };
	}

	/// Reads the literal @p src (str_read).
	static result<typename node_t::constant_with_type>
	parse(const std::string& src, tref)
	{
		result<typename node_t::constant_with_type> r;
		str_reading x = str_read(src);
		if (!x.value) return r.with_error(code::parse_error, x.error);
		return r.with_value(typed_pack_constant<str_ba, PackBAs...>(
			str_ba::of(std::move(*x.value))));
	}
	static bool literal_incomplete(const std::string& src) {
		return str_literal_incomplete(src);
	}
	/// What a constant of the type is, for a refused one.
	static std::string constant_form(tref) {
		return "a text in double quotes such as \"yes\", or bytes, as in #x0a";
	}

	/// The empty string: what a stream holds before the first step and an
	/// output takes when nothing constrains it.
	static tref zero_constant(size_t ba_type) {
		return str_constant<node_t>(str_of_end(false), ba_type);
	}
	/// Whether @p t denotes one string whatever its variables: a variable or
	/// a literal.
	static bool term_is_domain_element(size_t, tref t) {
		const auto& x = tau::get(t);
		const auto& v = x.is(tau::bf) && x.has_child() ? x[0] : x;
		return v.is(tau::variable)
			|| (v.is_ba_constant() && str_constant_of<node_t>(v));
	}
	/// The least string different from the literals @p used; nullptr when one
	/// of them is no literal.
	static tref fresh_point(size_t ba_type, const std::vector<tref>& used) {
		std::vector<std::string> strings;
		for (tref u : used) {
			auto s = str_constant_of<node_t>(tau::get(u));
			if (!s) return nullptr;
			strings.push_back(std::move(*s));
		}
		return str_constant<node_t>(str_fresh(std::move(strings)), ba_type);
	}

	static std::optional<bool> omcat_qe(tref var, tref body) {
		return str_decide<node_t>(var, body);
	}
	static tref omcat_qe_residual(tref var, tref body) {
		return str_eliminate<node_t>(var, body);
	}
	static result<std::optional<solution<node_t>>>
		omcat_solve_inequality_system(const inequality_system<node_t>& sys,
			const solver_options& options)
	{
		return str_solve<node_t>(sys, options);
	}
	static std::optional<tref> codegen_witness(tref var, tref conj) {
		return str_codegen_witness<node_t>(var, conj);
	}
	static result<std::optional<std::string>> codegen_constant_text(
		const str_ba& x)
	{
		return result<std::optional<std::string>>(
			str_codegen_constant_text(x));
	}
	static std::optional<str_ba> codegen_constant(tref,
		const std::string& text)
	{
		return str_codegen_constant(text);
	}
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__STR__STR_DESCRIPTOR_TMPL_H__
