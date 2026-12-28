// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__QINT__QINT_DESCRIPTOR_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__QINT__QINT_DESCRIPTOR_TMPL_H__

#include "boolean_algebras/ba_literal_parse.h"

namespace idni::tau_lang {

/// Finite unions of half-open rational intervals.
template <typename... BAs>
struct ba_descriptor<qint, node<BAs...>>
	: ba_literal_descriptor<qint, node<BAs...>,
		literal_incomplete_with<qint_parser>>, ba_atomless,
	  ba_canonical_ends<qint, is_qint_one, is_qint_zero>,
	  ba_value_operations<qint, normalize_qint, qint_splitter>,
	  ba_splitter_of_one<qint, node<BAs...>, qint_splitter_one>
{
	TAU_BA_PARSE(qint, BAs)
	TAU_BA_LITERALS("qint", "top", "bot", "an interval of rationals such as [0, 1)")

	static std::uint64_t hash_constant(const qint& x) { return qint_hash(x); }

	// Each character takes a level of the parse tree. A generated program
	// must be able to read its literals on every supported stack.
	static result<std::optional<std::string>> codegen_constant_text(const qint& x) {
		std::optional<std::string> text = x.to_string();
		if (text->size() > parse_tree_min_max_depth / 2) text.reset();
		return result<std::optional<std::string>>(std::move(text));
	}

	static std::optional<qint> codegen_constant(tref, const std::string& text) {
		auto x = parse_qint_grammar<BAs...>(text);
		if (!x.has_value() || x.value().to_string() != text)
			return std::nullopt;
		return x.value();
	}
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__QINT__QINT_DESCRIPTOR_TMPL_H__
