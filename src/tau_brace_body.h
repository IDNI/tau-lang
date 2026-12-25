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
	/// A closed term over constants of type tau: one or more brace groups,
	/// each without a type or typed `:tau`, joined by `'`, `&`, `|`, `^`,
	/// parentheses and the constants 0 and 1. Braces around it are a
	/// syntax error (tau_term_in_braces_hint).
	tau_term,
	/// Such brace groups beside a name, a stream or a call: braces around
	/// a term of type tau that is not closed, a syntax error as well.
	open_tau_term
};

namespace tau_brace_body_detail {

inline bool is_name_char(char c) {
	return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
}

} // namespace tau_brace_body_detail

/**
 * @brief Reads the body @p body of a pair of braces: a closed term of type
 * tau, such a term that is not closed (both refused by the parse of the
 * constant), or anything else.
 *
 * Only the source text is read, so the answer is the same wherever the
 * constant stands. A formula always reads as `other`: it holds a comparison,
 * a connective of formulas or a temporal operator, none of which is left
 * once the brace groups are removed from a term. So `{ {T} = 1 }`,
 * `{ o1[t]:tau = { G p }:tau }` and `{ {x}:sbf = 0 }` stay formulas.
 */
inline brace_body_kind classify_brace_body(std::string_view body) {
	using namespace tau_brace_body_detail;
	size_t groups = 0;
	bool names = false;
	for (size_t i = 0; i < body.size(); ) {
		const char c = body[i];
		if (c == '{') {
			size_t e = brace_group_end(body, i);
			if (e == std::string_view::npos) return brace_body_kind::other;
			i = e;
			// an annotation of the group: only tau makes it a term of
			// type tau
			size_t j = i;
			while (j < body.size() && std::isspace(
				static_cast<unsigned char>(body[j]))) ++j;
			if (j < body.size() && body[j] == ':') {
				++j;
				while (j < body.size() && std::isspace(
					static_cast<unsigned char>(body[j]))) ++j;
				size_t k = j;
				while (k < body.size() && is_name_char(body[k])) ++k;
				if (body.substr(j, k - j) != "tau")
					return brace_body_kind::other;
				i = k;
			}
			++groups;
			continue;
		}
		// the operators of formulas: a conjunction or disjunction of
		// formulas, a comparison, a negation, an implication
		if (body.substr(i, 2) == "&&" || body.substr(i, 2) == "||")
			return brace_body_kind::other;
		// a comment runs to the end of its line
		if (c == '#') {
			size_t e = body.find('\n', i);
			if (e == std::string_view::npos) break;
			i = e + 1;
			continue;
		}
		// an uninterpreted constant: a name
		if (body.substr(i, 2) == "<:") {
			size_t e = body.find('>', i);
			if (e == std::string_view::npos)
				return brace_body_kind::other;
			names = true;
			i = e + 1;
			continue;
		}
		if (std::isspace(static_cast<unsigned char>(c)) || c == '\''
			|| c == '&' || c == '|' || c == '^' || c == '('
			|| c == ')') { ++i; continue; }
		if (c == '=' || c == '!' || c == '<' || c == '>' || c == '-'
			|| c == '?' || c == '.' || c == '%' || c == '+'
			|| c == '*' || c == '/' || c == '"' || c == '$')
			return brace_body_kind::other;
		// 0 and 1 alone, possibly typed :tau; typed, a closed term of
		// type tau like a brace group
		if ((c == '0' || c == '1')
			&& (i + 1 == body.size() || !is_name_char(body[i + 1])))
		{
			++i;
			size_t j = i;
			while (j < body.size() && std::isspace(
				static_cast<unsigned char>(body[j]))) ++j;
			if (j < body.size() && body[j] == ':') {
				size_t k = j + 1;
				while (k < body.size() && std::isspace(
					static_cast<unsigned char>(body[k]))) ++k;
				size_t e = k;
				while (e < body.size() && is_name_char(body[e])) ++e;
				if (body.substr(k, e - k) != "tau")
					return brace_body_kind::other;
				i = e;
				++groups;
			}
			continue;
		}
		// a call: of a predicate the body is a formula, of a function
		// the term is not closed; the parser of the type decides
		{
			size_t k = i;
			while (k < body.size() && is_name_char(body[k])) ++k;
			if (k > i) {
				size_t j = k;
				while (j < body.size() && std::isspace(
					static_cast<unsigned char>(body[j]))) ++j;
				if (j < body.size() && body[j] == '(')
					return brace_body_kind::other;
			}
		}
		// a name, a stream, a call, a keyword: skip the word and the
		// brackets, annotations and arguments after it
		if (is_name_char(c) || c == ':' || c == '[' || c == ']'
			|| c == ',')
		{
			names = true;
			++i;
			continue;
		}
		return brace_body_kind::other;
	}
	if (groups == 0) return brace_body_kind::other;
	return names ? brace_body_kind::open_tau_term
		: brace_body_kind::tau_term;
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
