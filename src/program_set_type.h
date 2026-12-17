// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file program_set_type.h
 * @brief The name of the type of sets of programs, and the reading of the
 * braces that make one.
 *
 * Braces around a closed term of type `tau` make a set of programs, an
 * element of a type of its own: `{ {A} }` is the set of programs that
 * satisfy A on every input, and its `'`, `&`, `|`, `^` are the complement,
 * intersection, union and symmetric difference of sets. The type's name is
 * provisional; it is written here and nowhere else, as is the switch that
 * says whether a set of programs is taken as a specification.
 */

#ifndef __IDNI__TAU__PROGRAM_SET_TYPE_H__
#define __IDNI__TAU__PROGRAM_SET_TYPE_H__

#include <cctype>
#include <cstddef>
#include <string>
#include <string_view>

namespace idni::tau_lang {

/// The name of the type of sets of programs (provisional: rename it here).
inline constexpr const char program_set_type_name[] = "progs";

/// Whether `realizable`, `unrealizable`, `unrealizable_core`, `ltl`, `run`
/// and `gen` take a set of programs as a specification: its compiled
/// specification is decided or played. When false they refuse it, and its
/// emptiness is asked as `sat E != 0` (provisional: switch it here).
inline constexpr bool program_set_is_a_specification = true;

/// What the body of a pair of braces is, read from its source text alone.
enum class brace_body_kind {
	/// Anything else: a formula, or the source of a constant of another
	/// type. The type's own parser decides.
	other,
	/// A closed term over constants of type tau: one or more brace groups,
	/// each without a type or typed `:tau`, joined by `'`, `&`, `|`, `^`,
	/// parentheses and the constants 0 and 1.
	lift,
	/// Such brace groups beside a name, a stream or a call: braces around
	/// a term of type tau that is not closed.
	open_lift
};

namespace program_set_type_detail {

// The end of the brace group that starts at @p i (s[i] == '{'), one past
// its closing brace; npos when it does not close.
inline size_t group_end(std::string_view s, size_t i) {
	size_t depth = 0;
	for (; i < s.size(); ++i) {
		if (s[i] == '{') ++depth;
		else if (s[i] == '}' && --depth == 0) return i + 1;
	}
	return std::string_view::npos;
}

inline bool is_name_char(char c) {
	return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
}

} // namespace program_set_type_detail

/**
 * @brief Reads the body @p body of a pair of braces: a closed term of type
 * tau (whose braces then make a set of programs), such a term that is not
 * closed, or anything else.
 *
 * Only the source text is read, so the answer is the same wherever the
 * constant stands. A formula always reads as `other`: it holds a comparison,
 * a connective of formulas or a temporal operator, none of which is left
 * once the brace groups are removed from a term. So `{ {T} = 1 }`,
 * `{ o1[t]:tau = { G p }:tau }` and `{ {x}:sbf = 0 }` stay formulas.
 */
inline brace_body_kind classify_brace_body(std::string_view body) {
	using namespace program_set_type_detail;
	size_t groups = 0;
	bool names = false;
	for (size_t i = 0; i < body.size(); ) {
		const char c = body[i];
		if (c == '{') {
			size_t e = group_end(body, i);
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
	return names ? brace_body_kind::open_lift : brace_body_kind::lift;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__PROGRAM_SET_TYPE_H__
