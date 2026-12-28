// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file tau_brace_body.h
 * @brief The reading of the body of a pair of braces from its source text,
 * and the message that refuses braces around a term of type tau.
 *
 * A value `{ A }:tau` is the set of programs that realize A, and the
 * operations of type tau (`'`, `&`, `|`, `^`) are those of sets of
 * programs. So braces around a term of type tau, `{ {A}:tau | {B}:tau }`,
 * add nothing and are not part of the language: the parse refuses them
 * with tau_term_in_braces_hint as a syntax error. The grammar cannot refuse
 * them itself, since a body may begin with a brace group legitimately
 * (`{ {A}:tau = 0 }` is a formula), so the body is classified here.
 */

#ifndef __IDNI__TAU__TAU_BRACE_BODY_H__
#define __IDNI__TAU__TAU_BRACE_BODY_H__

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <string>
#include <string_view>

namespace idni::tau_lang {

/// The hint given with the syntax error of braces around a term of type
/// tau, and with the unknown type `progs` that named such braces before.
inline constexpr const char tau_term_in_braces_hint[] =
	"`{{ ... }}` was removed: a value `{ A }:tau` is already the set of "
	"programs that realize A. Write `{ A }:tau | { B }:tau` (or "
	"`A ||| B` at the top of a specification) for the union, `&` / `&&&` "
	"for the intersection, `'` / `-` for the complement";

/**
 * @brief The end of the quoted text that stands at @p i or after white space
 * there, one past its last quote; @p i when there is none.
 *
 * A quote in the text is written twice, and the text ends before the next
 * control character other than a tab, so on its line: src_text of the grammar.
 */
inline size_t quoted_text_end(std::string_view s, size_t i) {
	const size_t start = s.find_first_not_of(" \t\r\n\v\f", i);
	size_t end = start;
	while (end < s.size() && s[end] == '"') {
		size_t e = end + 1;
		while (e < s.size() && s[e] != '"' && (s[e] == '\t'
			|| !std::iscntrl(static_cast<unsigned char>(s[e])))) ++e;
		if (e == s.size() || s[e] != '"') break;
		end = e + 1;
	}
	return end == start ? i : end;
}

/**
 * @brief The end of the brace group that starts at @p i (s[i] == '{'), one
 * past its closing brace; npos when it does not close.
 *
 * A quoted text that a group begins with (`{ "a}b" }`) is read as one unit,
 * so a brace inside it neither opens nor closes a group. Any other quote is a
 * character like the others. In a source that the grammar accepts, the group
 * ends where the grammar ends it.
 */
inline size_t brace_group_end(std::string_view s, size_t i) {
	size_t depth = 0;
	while (i < s.size()) {
		if (s[i] == '}' && --depth == 0) return i + 1;
		if (s[i++] != '{') continue;
		++depth;
		i = quoted_text_end(s, i);
	}
	return std::string_view::npos;
}

/// What the body of a pair of braces is, read from its source text alone.
enum class brace_body_kind {
	/// Anything else: a formula, or the source of a constant of another
	/// type. The type's own parser decides.
	other,
	/// A closed term over constants of type tau.
	tau_term,
	/// A term with a name, stream or uninterpreted constant.
	open_tau_term
};

// Only the source text is read, so the answer is the same wherever the constant
// stands. A brace group, typed :tau or not, or a bit typed :tau identifies the type.
// A comparison or a possible predicate call leaves the decision to the
// algebra, even in a body beginning with a group, as in `{ {T} = 1 }`.
inline brace_body_kind classify_brace_body(std::string_view body) {
	using enum brace_body_kind;
	auto spaces = [&](size_t i) {
		while (i < body.size() && std::isspace(static_cast<unsigned char>(body[i]))) ++i;
		return i;
	};
	auto name_end = [&](size_t i) {
		while (i < body.size() && (body[i] == '_'
			|| std::isalnum(static_cast<unsigned char>(body[i])))) ++i;
		return i;
	};
	bool has_tau = false, names = false;
	for (size_t i = 0; i < body.size(); ) {
		const char c = body[i];
		if (c == '#') {
			i = body.find('\n', i);
			continue;
		}
		if (body.substr(i, 2) == "<:") {
			i = body.find('>', i);
			if (i == body.npos) return other;
			++i;
			names = true;
			continue;
		}
		if (c == '{') {
			i = brace_group_end(body, i);
			if (i == body.npos) return other;
			has_tau = true;
			i = spaces(i);
		} else if (const size_t end = name_end(i); end != i) {
			// A final 0 or 1 can carry :tau even after other letters
			// (x1:tau). Those letters still make the term open.
			const bool bit = body[end - 1] == '0' || body[end - 1] == '1';
			const bool name = !bit || end > i + 1;
			i = spaces(end);
			if (name && i < body.size() && body[i] == '(') return other;
			if (name) names = true;
			if (!bit) continue;
		} else {
			if ((c == '&' || c == '|') && i + 1 < body.size() && body[i + 1] == c)
				return other;
			if (std::string_view(":[],").contains(c)) names = true;
			else if (!std::string_view("'&|^()").contains(c)
				&& !std::isspace(static_cast<unsigned char>(c))) return other;
			++i;
			continue;
		}
		// The same annotation may follow a group or a bit.
		if (i < body.size() && body[i] == ':') {
			const size_t start = spaces(i + 1);
			i = name_end(start);
			if (body.substr(start, i - start) != "tau") return other;
			has_tau = true;
		}
	}
	if (!has_tau) return other;
	return names ? open_tau_term : tau_term;
}

/// Whether a `=` stands in @p text outside its brace groups, quoted texts and comments:
/// no term holds one there, so the text is a comparison, a formula with one or a
/// definition.
inline bool is_statement(std::string_view text) {
	for (size_t i = 0; i < text.size(); ) {
		if (text[i] == '=') return true;
		const size_t past = text[i] == '{' ? brace_group_end(text, i)
			: text[i] == '"' ? quoted_text_end(text, i)
			: text[i] == '#' ? text.find('\n', i) : i;
		if (past == std::string_view::npos) return false;
		i = std::max(past, i + 1);
	}
	return false;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__TAU_BRACE_BODY_H__
