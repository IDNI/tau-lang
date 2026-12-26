// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file qint_descriptor.tmpl.h
 * @brief Descriptor through which core reaches the qint Boolean algebra.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__QINT__QINT_DESCRIPTOR_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__QINT__QINT_DESCRIPTOR_TMPL_H__

#include "boolean_algebras/qint/parser/qint_parser.generated.h"
#include "boolean_algebras/ba_descriptor_named.h"
#include "boolean_algebras/ba_literal_parse.h"
#include "ba_types.h"

namespace idni::tau_lang {

/**
 * @brief The qint descriptor: finite unions of half-open rational intervals,
 * an atomless Boolean algebra written `{...}:qint`.
 * @tparam PackBAs The BAs of the configured pack.
 */
template <typename... PackBAs>
struct ba_descriptor<qint, node<PackBAs...>>
	: ba_literal_descriptor<qint, node<PackBAs...>,
		[](const auto& src) { return parse_qint<PackBAs...>(src); },
		literal_incomplete_with<qint_parser>>,
	  ba_canonical_ends<qint, is_qint_one, is_qint_zero>
{
	using node_t = node<PackBAs...>;
	using tau = tree<node_t>;
	using named = ba_descriptor_named<ba_descriptor, qint, node_t>;
	using named::bf_constant;

	static constexpr const char* type_name = "qint";

	/** @brief The 64-bit content hash: std::hash<qint> keeps 32 bits on wasm32. */
	static std::uint64_t hash_constant(const qint& x) { return qint_hash(x); }
	/// @brief qint has no atoms. Its splitter still gives an interval back
	/// unchanged when the cut does not fit 64-bit endpoints (qint_splitter).
	static constexpr bool atomless = true;
	static constexpr bool non_aba_omcat = false;

	/// @brief The literal `top`.
	static std::string literal_one(tref) { return "top"; }

	/// @brief The literal `bot`.
	static std::string literal_zero(tref) { return "bot"; }

	/// @brief Return @p x: a qint is normalized at construction.
	static result<qint> normalize(const qint& x) {
		return result<qint>{normalize_qint(x)};
	}

	/// @brief A nonempty proper part of @p x when @p x is not bottom: the cut
	/// is exact at any size; @p st is ignored (see `qint_splitter`).
	static result<qint> splitter(const qint& x, splitter_type st) {
		return result<qint>{qint_splitter(x, st)};
	}

	/// @brief The `bf` constant `[0, 1/2)`, a nonempty proper part of `top`.
	static tref splitter_one(tref) {
		return bf_constant(qint_splitter_one());
	}

	/** @brief What a constant of the type is, for a refused one. */
	static std::string constant_form(tref) {
		return "an interval of rationals such as [0, 1)";
	}

	/// @brief @p x as the text a generated program holds: its literal, which
	/// no option changes. None for a longer one than every stack can read: a
	/// character of it takes a level of the parse tree.
	static result<std::optional<std::string>> codegen_constant_text(
		const qint& x)
	{
		std::optional<std::string> text = x.to_string();
		if (text->size() > parse_tree_min_max_depth / 2) text.reset();
		return result<std::optional<std::string>>(std::move(text));
	}

	/// @brief The element codegen_constant_text wrote.
	static std::optional<qint> codegen_constant(tref,
		const std::string& text)
	{
		auto x = parse_qint_grammar<PackBAs...>(text);
		if (!x.has_value() || x.value().to_string() != text)
			return std::nullopt;
		return x.value();
	}
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__QINT__QINT_DESCRIPTOR_TMPL_H__
