// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file str_value.h
 * @brief The values of the type `str`: strings of bytes, compared with `=`
 * and `!=` only; how they are written, read and invented. It needs no tree, so
 * a generated program and a binding can use it alone.
 *
 * The theory is pure equality over a countably infinite set with a name for
 * every element. It has quantifier elimination and is omega-categorical over
 * the finitely many literals of a specification, so everything Tau decides
 * stays decidable. No operation inside a string (its length, its parts, its
 * order) belongs to the type: a program that needs one computes it outside
 * and hands the answer in on a stream of its own. The page
 * docs/design/strings.md has the reasons.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__STR__STR_VALUE_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__STR__STR_VALUE_H__

#include <algorithm>
#include <compare>
#include <cstdint>
#include <functional>
#include <iterator>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "tau_string_hash.h"

namespace idni::tau_lang {

/// The order of the strings: a shorter one first, those of one length byte by
/// byte. In it every string has finitely many below it, so there is a least
/// string outside any finite set (str_fresh). It is a choice of the
/// implementation and no relation of the type.
inline std::strong_ordering str_order(const std::string& a,
	const std::string& b)
{
	if (a.size() != b.size()) return a.size() <=> b.size();
	return a.compare(b) <=> 0;
}

/// str_order as a strict comparison.
struct str_less {
	bool operator()(const std::string& a, const std::string& b) const {
		return str_order(a, b) < 0;
	}
};

/// The string after @p s in str_order: the bytes counted up as a number, with
/// one byte more after the last string of a length.
inline std::string str_next(std::string s) {
	for (size_t i = s.size(); i-- > 0; ) {
		const auto b = static_cast<unsigned char>(s[i]);
		if (b != 0xff) {
			s[i] = static_cast<char>(b + 1);
			return s;
		}
		s[i] = '\0';
	}
	return s + '\0';
}

/// The least string that is not in @p used. Every new string of the type is
/// chosen here, by `solve`, by a run and in a compiled program, so they all
/// invent the same one: among n values present it is one of the first n + 1
/// strings, the empty string first.
inline std::string str_fresh(std::vector<std::string> used) {
	std::sort(used.begin(), used.end(), str_less{});
	std::string s;
	for (const auto& u : used)
		if (const auto c = str_order(u, s); c == 0) s = str_next(s);
		else if (c > 0) break;
	return s;
}

/// The two strings the typed 0 and 1 of core stand for, the first two in
/// str_order. A user cannot write them so (the type check refuses a bare 0 or
/// 1 beside a string); core uses them where it needs a value or two different
/// ones, as it uses the rationals 0 and 1 of qlt.
inline const std::string& str_of_end(bool one) {
	static const std::string zero, first(1, '\0');
	return one ? first : zero;
}

/// The length of the UTF-8 character that starts at @p at and is no control
/// character; 0 when the bytes there are none.
inline size_t str_text_char(std::string_view s, size_t at) {
	auto byte = [&](size_t i) { return static_cast<unsigned char>(s[i]); };
	const unsigned char b = byte(at);
	if (b < 0x80) return b < 0x20 || b == 0x7f ? 0 : 1;
	const size_t n = b >= 0xf0 ? 4 : b >= 0xe0 ? 3 : 2;
	if (b < 0xc2 || b > 0xf4 || at + n > s.size()) return 0;
	std::uint32_t c = b & (0xffu >> (n + 1));
	for (size_t i = 1; i < n; ++i) {
		if ((byte(at + i) & 0xc0) != 0x80) return 0;
		c = c << 6 | (byte(at + i) & 0x3fu);
	}
	// longer than needed, a surrogate, past the last code point, or one of
	// the control characters U+0080 to U+009F
	if ((n == 3 && c < 0x800) || (n == 4 && c < 0x10000)
		|| (c >= 0xd800 && c <= 0xdfff) || c > 0x10ffff || c < 0xa0) return 0;
	return n;
}

/// Whether @p s prints as text: UTF-8 without control characters.
inline bool str_is_text(std::string_view s) {
	for (size_t i = 0; i < s.size(); ) {
		const size_t n = str_text_char(s, i);
		if (!n) return false;
		i += n;
	}
	return true;
}

/// @p s as `#x` and its bytes in hexadecimal.
inline std::string str_hex_literal(std::string_view s) {
	static constexpr char digits[] = "0123456789abcdef";
	std::string out = "#x";
	for (char c : s) {
		const auto b = static_cast<unsigned char>(c);
		out += digits[b >> 4];
		out += digits[b & 15];
	}
	return out;
}

/// @p s as a literal: `"text"` with a quote doubled, or its bytes when it is no
/// text. str_read reads both back.
inline std::string str_literal(std::string_view s) {
	if (!str_is_text(s)) return str_hex_literal(s);
	std::string out = "\"";
	for (char c : s) {
		if (c == '"') out += '"';
		out += c;
	}
	return out + '"';
}

/// What str_read found.
struct str_reading {
	/// The string; none when the text is no literal.
	std::optional<std::string> value;
	/// What is wrong with the text when there is no value.
	std::string error;
};

/// @p s without the blanks around it.
inline std::string_view str_trimmed(std::string_view s) {
	auto blank = [](char c) {
		return c == ' ' || c == '\t' || c == '\n' || c == '\r';
	};
	while (!s.empty() && blank(s.front())) s.remove_prefix(1);
	while (!s.empty() && blank(s.back())) s.remove_suffix(1);
	return s;
}

/// Reads a literal of the type, `"text"` or `#x00ff`, alone (as on a stream)
/// or in the braces of a constant, with blanks around it. Inside the quotes
/// every character stands for itself, a backslash too, and `""` for one
/// quote. A byte that is no text is written in hexadecimal.
inline str_reading str_read(std::string_view src) {
	auto fail = [](std::string why) {
		return str_reading{ std::nullopt, std::move(why) };
	};
	src = str_trimmed(src);
	if (!src.empty() && src.front() == '{') {
		if (src.size() < 2 || src.back() != '}')
			return fail("the closing brace of the constant is missing");
		src = str_trimmed(src.substr(1, src.size() - 2));
	}
	if (src.empty()) return fail(
		"a string is missing here: write \"\" for the empty string");
	std::string out;
	if (src.front() == '"') {
		size_t i = 1;
		for (; i < src.size(); ++i) {
			if (src[i] == '"' && (i + 1 == src.size() || src[i + 1] != '"'))
				break;
			if (src[i] == '"') ++i;
			out += src[i];
		}
		if (i >= src.size()) return fail("the closing quote of the string is "
			"missing (a quote inside a string is written twice)");
		if (i + 1 != src.size()) return fail("text after the closing quote of "
			"the string (a quote inside a string is written twice)");
		if (!str_is_text(out)) return fail("a control character or a byte "
			"that is no UTF-8 text inside the quotes: write the string by "
			"its bytes, " + str_literal(out));
		return { std::move(out), {} };
	}
	if (src.front() == '#') {
		auto digit = [](char c) {
			return c >= '0' && c <= '9' ? c - '0'
				: c >= 'a' && c <= 'f' ? c - 'a' + 10
				: c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
		};
		if (src.size() < 2 || src[1] != 'x' || src.size() % 2
			|| std::ranges::any_of(src.substr(2),
				[&](char c) { return digit(c) < 0; }))
			return fail("bytes are written #x and two hexadecimal digits "
				"for each");
		for (size_t i = 2; i < src.size(); i += 2)
			out += static_cast<char>(digit(src[i]) * 16 + digit(src[i + 1]));
		return { std::move(out), {} };
	}
	const std::string text(src);
	std::string why = "a string is written in quotes: write { "
		+ str_literal(text) + " }:str for the text";
	auto letter = [](char c) {
		return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
	};
	if (letter(text.front()) && std::ranges::all_of(text, [&](char c) {
		return letter(c) || (c >= '0' && c <= '9'); }))
			why += ", or <:" + text + ">:str for a name whose value is open";
	return fail(std::move(why));
}

/// Whether @p src is the beginning of a constant that more lines may finish:
/// a brace is open and what follows it is nothing or a whole literal. A quote
/// left open is no such case, since a string has no line break inside.
inline bool str_literal_incomplete(std::string_view src) {
	src = str_trimmed(src);
	if (src.empty() || src.front() != '{') return false;
	src = str_trimmed(src.substr(1));
	return src.empty() || str_read(src).value.has_value();
}

/**
 * @brief A set of strings that is finite or has a finite complement, the
 * definable sets of the type. A value of the type is one string, held as the
 * set of it; the larger sets exist so that the operations every algebra has
 * (`&`, `|`, `~`) are right on them too.
 */
struct str_ba {
	/// The strings in the set, or those outside it when `cofinite`; sorted
	/// by str_order, without repeats.
	std::vector<std::string> strings;
	/// Whether `strings` lists what is outside.
	bool cofinite = false;

	/// The set of the one string @p s.
	static str_ba of(std::string s) { return { { std::move(s) }, false }; }
	/// The set of all strings (@p all) or of none.
	static str_ba constant(bool all) { return { {}, all }; }

	/// The string of a set of one string, else nullptr.
	const std::string* single() const {
		return !cofinite && strings.size() == 1 ? &strings.front() : nullptr;
	}

	bool operator==(const str_ba& o) const = default;
	/// Whether the set is all strings (@p b) or none.
	bool operator==(bool b) const { return cofinite == b && strings.empty(); }
	/// The finite sets first, then by the strings listed.
	std::strong_ordering operator<=>(const str_ba& o) const {
		if (cofinite != o.cofinite) return cofinite <=> o.cofinite;
		if (strings.size() != o.strings.size())
			return strings.size() <=> o.strings.size();
		for (size_t i = 0; i < strings.size(); ++i)
			if (auto c = str_order(strings[i], o.strings[i]); c != 0)
				return c;
		return std::strong_ordering::equal;
	}

	/// Complement.
	str_ba operator~() const { return { strings, !cofinite }; }
	/// Union.
	str_ba operator|(const str_ba& o) const { return ~(~*this & ~o); }
	/// Intersection.
	str_ba operator&(const str_ba& o) const {
		str_ba r;
		auto into = std::back_inserter(r.strings);
		const auto& a = strings;
		const auto& b = o.strings;
		if (cofinite && o.cofinite) {
			r.cofinite = true;
			std::set_union(a.begin(), a.end(), b.begin(), b.end(), into,
				str_less{});
		} else if (cofinite)
			std::set_difference(b.begin(), b.end(), a.begin(), a.end(), into,
				str_less{});
		else if (o.cofinite)
			std::set_difference(a.begin(), a.end(), b.begin(), b.end(), into,
				str_less{});
		else std::set_intersection(a.begin(), a.end(), b.begin(), b.end(),
				into, str_less{});
		return r;
	}
	/// Symmetric difference.
	str_ba operator^(const str_ba& o) const {
		return (*this & ~o) | (~*this & o);
	}
};

/// Whether @p x is a value a variable of the type can take: one string (the
/// constant pool asserts it on every interning).
inline bool tau_constant_is_value(const str_ba& x) { return x.single(); }

/// The literal of a value; a larger set as its strings joined by ` | `, under
/// `~` when they are the ones outside.
inline std::ostream& operator<<(std::ostream& os, const str_ba& x) {
	if (x.strings.empty()) return os << (x.cofinite ? "~{}" : "{}");
	if (x.cofinite) os << "~(";
	for (size_t i = 0; i < x.strings.size(); ++i)
		os << (i ? " | " : "") << str_literal(x.strings[i]);
	return x.cofinite ? os << ")" : os;
}

/// The content hash, the same on every platform.
inline std::uint64_t str_hash(const str_ba& x) {
	std::uint64_t h = x.cofinite ? 0x9e3779b97f4a7c15ULL : 0;
	for (const auto& s : x.strings)
		h = (h ^ tau_string_hash(s)) * 1099511628211ULL + 1;
	return h;
}

/// A part of @p x that is neither empty nor all of it when there is one: the
/// first half of a finite set, one string of an infinite one. A set of one
/// string has no such part and comes back as it is.
inline str_ba str_splitter(const str_ba& x) {
	if (x.cofinite) return str_ba::of(str_fresh(x.strings));
	if (x.strings.size() < 2) return x;
	return { { x.strings.begin(), x.strings.begin()
		+ static_cast<std::ptrdiff_t>(x.strings.size() / 2) }, false };
}

} // namespace idni::tau_lang

/// Hash specialization for str_ba.
template <>
struct std::hash<idni::tau_lang::str_ba> {
	size_t operator()(const idni::tau_lang::str_ba& x) const noexcept {
		return static_cast<size_t>(idni::tau_lang::str_hash(x));
	}
};

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__STR__STR_VALUE_H__
