// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__BV_BA_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__BV_BA_TMPL_H__

#include "boolean_algebras/bv/bv_ba.h" // Only for IDE resolution, not really needed.
#include "boolean_algebras/bv/parser/bitvector_parser.generated.h"
#include "tau_diagnostics.h"
#include "heuristics/normalize_arith.h"
#include "boolean_algebras/bv/float/float_text.h"
#include "boolean_algebras/bv/float/float_words.h"

#include <optional>
#include <sstream>

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "bv_ba"

namespace idni::tau_lang {

using namespace cvc5;
using namespace idni;

// get_bv_size and get_bv_width read the same subtype node for the width, so
// this is the one implementation; the traversal filters for the num child
// instead of trusting the first child.
template<NodeType node>
result<size_t> get_bv_size(const tref t) {
	return get_bv_width<node>(t);
}

// The constant of the digits @p str read in @p base at the width @p bv_size.
// Both readers of a literal (the parse tree and the direct one below) give
// it, so they agree on the value and on the report of a literal that does
// not fit.
inline result<bv> bv_constant_from_digits(size_t bv_size,
		const std::string& str, size_t base) {
	result<bv> r;
	if (!bitvector_literal_fits(bv_size, str, base))
		return r.with_error(code::parse_error,
			str + ": the value does not fit in the width",
			{{label::width, bv_size}});
	return r.with_value(make_bitvector_value(bv_size, str, base));
}

template<typename ... BAs> requires BAsPack<BAs...>
result<bv> bv_constant_from_parse_tree(tref parse_tree, tref type_tree) {
	using tt = bitvector_parser::tree::traverser;
	using bv_parser = bitvector_parser::nonterminal;

	result<bv> r;
	if (!parse_tree) return r;
	auto t = bitvector_parser::tree::traverser(parse_tree)
					| bitvector_parser::bitvector;

	auto type = t | tt::only_child | tt::nonterminal;
	size_t base;
	switch (type) {
		case bv_parser::decimal: { base = 10; break; }
		case bv_parser::binary: { base = 2; break; }
		case bv_parser::hexadecimal: { base = 16; break; }
		default: {
			DBG(assert(false);)
			return r;
		}
	}
	DBG(assert(base > 0 );)
	TAU_TRY(size_t bv_size, get_bv_size<node<BAs...>>(type_tree));
	auto str = t | tt::terminals;
	return bv_constant_from_digits(bv_size, str, base);
}

// the grammar's `space`: what std::isspace accepts in the C locale
inline constexpr const char* bv_literal_space = " \t\n\v\f\r";

/**
 * @internal
 * @brief The parts of @p src when it is a literal of the grammar (`#b`, `#x`
 * or decimal digits, with white space around it): its prefix (`#b`, `#x` or
 * empty), its base and its digits as written, leading zeros included.
 * @endinternal
 */
struct bv_literal_parts {
	std::string prefix;
	size_t base = 10;
	std::string digits;
};

inline std::optional<bv_literal_parts> split_bv_literal(const std::string& src) {
	const auto first = src.find_first_not_of(bv_literal_space);
	if (first == std::string::npos) return std::nullopt;
	const auto last = src.find_last_not_of(bv_literal_space);
	const std::string s = src.substr(first, last - first + 1);
	bv_literal_parts p;
	size_t at = 0;
	if (s.size() >= 2 && s[0] == '#' && (s[1] == 'b' || s[1] == 'x'))
		at = 2, p.base = s[1] == 'b' ? 2 : 16, p.prefix = s.substr(0, 2);
	if (at == s.size()) return std::nullopt;
	for (size_t i = at; i < s.size(); ++i) {
		const char c = s[i];
		const bool ok = p.base == 2 ? (c == '0' || c == '1')
			: p.base == 10 ? (c >= '0' && c <= '9')
			: std::isxdigit(static_cast<unsigned char>(c)) != 0;
		if (!ok) return std::nullopt;
	}
	p.digits = s.substr(at);
	return p;
}

/**
 * @internal
 * @brief The spelling of a bitvector literal the parser is given: @p src
 * without the white space around it and without the leading zeros of its
 * digits,
 * when it is a literal of the grammar (`#b`, `#x` or decimal digits);
 * otherwise @p src unchanged.
 *
 * The width comes from the type and the value does not depend on leading
 * zeros, so the canonical spelling denotes the same constant. A literal of
 * the grammar is not parsed at all (see parse_bv_spelling); the canonical
 * spelling tells the spellings of one value apart from other values.
 * @endinternal
 */
inline std::string canonical_bv_literal(const std::string& src) {
	const auto p = split_bv_literal(src);
	if (!p) return src;
	size_t z = 0;
	while (z + 1 < p->digits.size() && p->digits[z] == '0') ++z;
	return p->prefix + p->digits.substr(z);
}

// The constant of a literal of the grammar, as bv_constant_from_parse_tree
// gives it for the tree of the same text, without building the tree.
template<typename ... BAs> requires BAsPack<BAs...>
result<bv> bv_constant_from_literal(const bv_literal_parts& lit, tref type_tree) {
	result<bv> r;
	TAU_TRY(size_t bv_size, get_bv_size<node<BAs...>>(type_tree));
	return bv_constant_from_digits(bv_size, lit.digits, lit.base);
}

/// The value @p v, read in two's complement, in decimal.
inline std::string signed_decimal(const bv& v) {
	const std::string bits = v.getBitVectorValue(2);
	const size_t n = v.getSort().getBitVectorSize();
	if (bits.size() < n || bits.front() != '1') return v.getBitVectorValue(10);
	// the magnitude of the least value is its own negative modulo 2^n, read
	// unsigned
	return "-" + normalize_bv(make_bitvector_sub(
		make_bitvector_bottom_elem(n), v)).getBitVectorValue(10);
}

/// The value of the format @p f that the bits of @p v are, as text that
/// float_core::read_float reads back.
inline std::string float_text(const bv& v, const float_core::format& f) {
	std::string bits = v.getBitVectorValue(2);
	if (bits.size() < f.width())
		bits.insert(0, f.width() - bits.size(), '0');
	return float_core::print_float(float_core::numbers::of_digits(bits), f);
}

/**
 * @internal
 * @brief The constant of the floating-point type @p type_tree spelled @p src
 * (float_core::read_float); a report names the type and what is written.
 * @endinternal
 */
template<typename...BAs>
requires BAsPack<BAs...>
result<typename node<BAs...>::constant_with_type> parse_float(
		const std::string& src, tref type_tree) {
	using constant_t = typename node<BAs...>::constant_with_type;
	result<constant_t> r;
	const auto f = float_format<node<BAs...>>(type_tree);
	if (!f) return r.with_error(code::parse_error, "a floating-point "
		"constant needs a type with its format, such as f32 or float[4,4]",
		{{label::value, src}});
	std::string_view text = src;
	const auto first = text.find_first_not_of(bv_literal_space);
	const auto last = text.find_last_not_of(bv_literal_space);
	text = first == std::string_view::npos ? std::string_view()
		: text.substr(first, last - first + 1);
	const auto c = float_core::read_float(text, *f);
	if (!c.value) return r.with_error(code::parse_error, c.error,
		{{label::value, src}});
	TAU_TRY(bv v, bv_constant_from_digits(f->width(),
		float_core::numbers::digits(*c.value), 2));
	return r.with_value(constant_t{ v, type_tree });
}

/**
 * @internal
 * @brief The constant of `int[n]` spelled @p src: a decimal, with a sign
 * before it when negative, is the number and must be from -2^(n - 1) to
 * 2^(n - 1) - 1; `#b` and `#x` (or `0b`, `0x`) digits are the n bits.
 * @endinternal
 */
template<typename...BAs>
requires BAsPack<BAs...>
result<typename node<BAs...>::constant_with_type> parse_int(
		const std::string& src, const std::string& normalized,
		tref type_tree) {
	using constant_t = typename node<BAs...>::constant_with_type;
	result<constant_t> r;
	TAU_TRY(const size_t n, get_bv_size<node<BAs...>>(type_tree));
	std::string text = normalized;
	const auto at = text.find_first_not_of(bv_literal_space);
	const bool negative = at != std::string::npos && text[at] == '-';
	if (negative) text = text.substr(at + 1);
	const auto lit = split_bv_literal(canonical_bv_literal(text));
	if (!lit || (negative && (lit->base != 10
		|| text.find_first_of(bv_literal_space) == 0)))
		return r.with_error(code::parse_error,
			"not a number an integer type can hold: a decimal, with a "
			"minus sign when negative, or the bits, #b... or #x...",
			{{label::value, src}});
	TAU_TRY(bv v, bv_constant_from_digits(n, lit->digits, lit->base));
	if (lit->base == 10) {
		// the magnitude m fits n bits: with a sign, m may be up to
		// 2^(n - 1), where only the least value has the top bit set
		const std::string bits = v.getBitVectorValue(2);
		const bool top = bits.size() == n && bits.front() == '1';
		const bool least = top && bits.find('1', 1) == std::string::npos;
		if (top && !(negative && least))
			return r.with_error(code::parse_error,
				"the number is out of the range of the integer type"
				+ (least ? ": its least value is {-" + lit->digits + "}"
					: std::string()),
				{{label::value, src}, {label::width, n}});
		if (negative) v = normalize_bv(make_bitvector_sub(
			make_bitvector_bottom_elem(n), v));
	}
	return r.with_value(constant_t{ v, type_tree });
}

template<typename...BAs>
requires BAsPack<BAs...>
result<typename node<BAs...>::constant_with_type> parse_bv(const std::string& src,
		tref type_tree) {
	if (is_float_type_family<node<BAs...>>(type_tree))
		return parse_float<BAs...>(src, type_tree);
	// A prefix starts at the first non-space, just like #x or #b.
	// Keep the original positions for diagnostics on malformed input.
	std::string normalized = src;
	const auto at = src.find_first_not_of(bv_literal_space);
	if (at != std::string::npos && at + 1 < src.size() && src[at] == '0') {
		const char base = src[at + 1];
		if (base == 'x' || base == 'X' || base == 'b' || base == 'B') {
			normalized[at] = '#';
			normalized[at + 1] = base == 'b' || base == 'B' ? 'b' : 'x';
		}
	}

	if (is_int_type_family<node<BAs...>>(type_tree))
		return parse_int<BAs...>(src, normalized, type_tree);

	// The canonical spelling first; a literal it does not give a constant
	// for is read as written, so that its report names it as written.
	if (std::string canonical = canonical_bv_literal(normalized);
		canonical != normalized)
	{
		auto r = parse_bv_spelling<BAs...>(src, canonical, type_tree);
		if (r.has_value()) return r;
	}
	return parse_bv_spelling<BAs...>(src, normalized, type_tree);
}

template<typename...BAs>
requires BAsPack<BAs...>
result<typename node<BAs...>::constant_with_type> parse_bv_spelling(
		const std::string& src, const std::string& normalized,
		tref type_tree) {
	using constant_t = typename node<BAs...>::constant_with_type;
	result<constant_t> r;
	// The constant of the child result, or the error it reports.
	auto finish = [&](result<bv> bv_child) -> result<constant_t> {
		const bool bv_child_well_formed = bv_child.is_well_formed();
		auto bv_cte_opt = r.merge_take(std::move(bv_child));
		if (!bv_cte_opt && !bv_child_well_formed && !r.has_error()) {
			r.error(code::parse_error,
				"failed to parse a bitvector constant",
				{{label::value, src}});
		}
		if (!bv_cte_opt) return std::move(r);
		bv cte = std::move(*bv_cte_opt);
		return r.with_value(constant_t{ cte, type_tree });
	};
	// A literal of the grammar is read directly: the parser keeps the tree
	// of every text it is given for the rest of the process, so parsing
	// each distinct value would grow the memory of a run with its inputs.
	// The digits and the base are those the parse tree would give.
	if (const auto lit = split_bv_literal(normalized))
		return finish(bv_constant_from_literal<BAs...>(*lit, type_tree));
	auto parsed = bitvector_parser::instance().parse(normalized.c_str(), normalized.size());
	if (!parsed.found) {
		r.error(code::parse_error, parsed.parse_error
			.to_str(bitvector_parser::error::info_lvl::INFO_BASIC));
		return r;
	}
	// TAU_TRY_OR_ATTR evaluates its attr list before the call, so it would
	// intern the source text on every successful parse. Attach it by hand,
	// only in the error branch.
	return finish(bv_constant_from_parse_tree<BAs...>(
		parsed.get_shaped_tree2(), type_tree));
}

} // namespace idni::tau_lang

// Definitions of the bool comparisons declared in namespace cvc5 by bv_ba.h;
// the helpers they call stay in idni::tau_lang and so are qualified.
namespace cvc5 {

bool operator==(const Term& lhs, const bool& rhs) {
	auto bv_size = lhs.getSort().getBitVectorSize();
	return (rhs)
		? idni::tau_lang::normalize_bv(lhs)
			== idni::tau_lang::make_bitvector_top_elem(bv_size)
		: idni::tau_lang::normalize_bv(lhs)
			== idni::tau_lang::make_bitvector_bottom_elem(bv_size);
}

bool operator==(const bool& lhs, const Term& rhs) { return rhs == lhs; }

bool operator!=(const Term& lhs, const bool& rhs) { return !(lhs == rhs); }

bool operator!=(const bool& lhs, const Term& rhs) { return !(rhs == lhs); }

} // namespace cvc5

namespace idni::tau_lang {

template <NodeType node> tref syntactic_path_simplification(tref fm);

template<NodeType node>
result<tref> simplify_bv_term(tref term) {
	return result<tref>{ normalize_arith<node>(term,
		syntactic_path_simplification<node>) };
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__BV_BA_TMPL_H__
