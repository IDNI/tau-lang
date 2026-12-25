// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file declared_names.h
 * @brief The names a text gives to its own things and the grammar reads otherwise.
 *
 * An operator takes no space after it: `Go1[t] = 1` is `G o1[t] = 1`. So the
 * grammar alone reads a stream `Hot` in `G Hot[t] = 1` as `H ot[t]`, and `Sink`
 * after a bare F as `F S ink[t]`. A name the text or the session declares wins
 * over that reading: before the parse the first letter of each such name is
 * replaced by a character no text holds, a mark that stands for the letter
 * (@ref mark_declared_names), and the grammar reads a word with a mark as the
 * name of a stream only (the last rules of parser/tau.tgf). A mark is one character,
 * so every position in the text stays. Whoever takes a string from the parse
 * tree, or an error from the parser, puts the letters back (@ref unmarked).
 * `H ot[t]`, written with the space, is the operator as before.
 *
 * In the same way a definition with the name and the number of arguments of a
 * builtin operation that gives a number, `neg(x:sbf) := x = 0`, wins over the
 * builtin: the grammar reads `neg(0)` as a term only, and marked it is a call as
 * any other, which can stand for a formula. The same holds for a definition whose
 * name starts like an operator: `Fun(1) = 0` calls Fun where it is defined.
 *
 * A variable needs it too. A number stands without braces, so `G2 = x` could be
 * `G (2 = x)`: an operator with a number right behind it is the variable G2, as
 * it was when a number needed them, and the operator over a number takes a
 * space, `G 2 = x`. `G0` and `G1` stay the operator over a truth value of the
 * algebra. And a name that a quantifier of the text binds is that variable:
 * `ex Gun Gun = 1` speaks of Gun (@ref mark_variables).
 *
 * And in a text with a conditional the ':' before the name of a type, one of an
 * algebra or a declared one, is that of the type (@ref mark_type_colons).
 */

#ifndef __IDNI__TAU__DECLARED_NAMES_H__
#define __IDNI__TAU__DECLARED_NAMES_H__

#include <algorithm>
#include <array>
#include <cctype>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "tau_brace_body.h"

namespace idni::tau_lang {

/// A set of names that is asked for parts of a text.
using declared_name_set = std::set<std::string, std::less<>>;

namespace declared_names_detail {

/// The words of the grammar that read as an operator, or as a truth value
/// before one, also where a letter follows. A longer one stands before those
/// it starts with.
inline constexpr std::array<std::string_view, 8> prefix_words{
	"sometimes", "always", "historically", "once", "F", "G", "H", "O"
};
// In production order, the two spellings of each wff_tight_op together.
inline constexpr std::array<std::string_view, 10> infix_words{
	"U", "until", "R", "release", "W", "weak_until", "S", "since", "T", "trigger"
};
/// The builtin operations that give a number: the grammar reads a call of one as
/// a term, never as a formula.
inline constexpr std::array<std::string_view, 13> value_operations{
	"neg", "abs", "rem", "fma", "sqrt", "rint", "floor", "ceil", "trunc",
	"round", "copysign", "bits", "frombits"
};
/// The letters all those words start with, and the mark of each, in one order. The
/// marks are the terminals of the rules for io_var_name and sym, and but for F and
/// T of those for var_name, near the end of parser/tau.tgf.
inline constexpr std::string_view letters = "FGHOSTUWRashourwtnfcb";
inline constexpr std::string_view marks =
	"\x01\x02\x03\x04\x05\x06\x07\x08\x0e\x0f\x10\x11\x12\x13\x14\x15\x16"
	"\x17\x18\x19\x1a";
static_assert(letters.size() == marks.size());
/// The mark of the '.' in a number that stands without braces, `0.5`: any other
/// '.' can end a definition, a statement or a command.
inline constexpr char decimal_point = '\x1c';
/// The mark of a ':' that a type follows, in a text with a conditional.
inline constexpr char type_colon = '\x1d';
/// The first letter of a type declaration in a command argument.
inline constexpr char type_keyword = '\x1e';
static_assert(marks.find(decimal_point) == marks.npos
	&& marks.find(type_colon) == marks.npos
	&& marks.find(type_keyword) == marks.npos);
/// What stands for a mark that the text itself holds.
inline constexpr char foreign = '\x7f';

/// The length of the operator word @p name starts with, 0 for none.
inline size_t operator_prefix(std::string_view name) {
	for (std::string_view w : prefix_words)
		if (name.starts_with(w)) return w.size();
	for (std::string_view w : infix_words)
		if (name.starts_with(w)) return w.size();
	return 0;
}

inline bool in_word(char c) {
	return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
}
inline bool is_space(char c) {
	return std::isspace(static_cast<unsigned char>(c));
}

/// @p text with `~` for each character of a comment and of what stands in braces,
/// the text of a constant: no name in either is marked. The text of a constant
/// takes printable characters only, and is marked when it is read on its own.
inline std::string outside_constants(const std::string& text) {
	std::string out = text;
	for (size_t i = 0; i < text.size(); ++i) {
		if (text[i] == '#') {
			for (; i < text.size() && text[i] != '\n'; ++i) out[i] = '~';
			continue;
		}
		if (text[i] != '{') continue;
		const size_t end = brace_group_end(text, i);
		if (end == text.npos) continue; // no constant: it does not close
		for (++i; i + 1 < end; ++i) out[i] = '~';
	}
	return out;
}

/// Whether what follows the `[` at @p open is an index and no constraint: with
/// a stream named G declared, `G[t]` is the stream and `G[t > 0]` is not.
inline bool opens_index(const std::string& text, size_t open) {
	const size_t at = text.find_first_of("]<>=!%", open + 1);
	return at != text.npos && text[at] == ']';
}

} // namespace declared_names_detail

/// Whether @p word is an operator over one formula, a temporal_word of
/// parser/tau.tgf.
inline bool is_temporal_word(std::string_view word) {
	using declared_names_detail::prefix_words;
	return std::ranges::find(prefix_words, word) != prefix_words.end();
}

/// The names @p written declares as streams: `Hot` in `Hot:sbf := out console`.
inline declared_name_set declared_names_in(const std::string& written) {
	using namespace declared_names_detail;
	const std::string text = outside_constants(written);
	declared_name_set out;
	for (size_t p = text.find(":="); p != text.npos; p = text.find(":=", p + 2)) {
		size_t right = p + 2;
		while (right < text.size() && is_space(text[right])) ++right;
		const size_t length = text.compare(right, 2, "in") == 0 ? 2
			: text.compare(right, 3, "out") == 0 ? 3 : 0;
		if (!length || right + length >= text.size()
			|| !is_space(text[right + length])) continue;
		// back to the end of the line or of the statement before
		size_t left = p;
		while (left > 0 && text[left - 1] != '\n'
			&& !(text[left - 1] == '.' && is_space(text[left]))) --left;
		// the last word before the type: a command can stand before it,
		// `run 2 steps Hot:sbf := out console`
		size_t end = std::min(text.find(':', left), p);
		while (end > left && is_space(text[end - 1])) --end;
		size_t at = end;
		while (at > left && in_word(text[at - 1])) --at;
		if (end > at) out.emplace(text, at, end - at);
	}
	return out;
}

/**
 * @brief @p written with a mark for the first letter of each name of a declared
 * stream that starts like an operator and stands before its index.
 *
 * A word that is no declared name is read as operators and a declared name
 * where it can be: with Hot declared `GHot[t]` is `G Hot[t]`.
 * @param written The text to parse.
 * @param declared Whether a name is declared before @p written. The names
 * @p written declares itself count as well.
 */
inline std::string mark_declared_names(const std::string& written,
	const std::function<bool(std::string_view)>& declared)
{
	using namespace declared_names_detail;
	const std::string text = outside_constants(written);
	std::string out = written;
	// one of these characters in the text itself is no mark: it becomes
	// another that the grammar has no place for, and is an error as before
	for (size_t i = out.find_first_of(marks); i != out.npos;
		i = out.find_first_of(marks, i + 1)) out[i] = foreign;
	for (char& c : out)
		if (c == decimal_point || c == type_colon || c == type_keyword)
			c = foreign;
	std::optional<declared_name_set> here;
	for (size_t open = text.find('['); open != text.npos;
		open = text.find('[', open + 1))
	{
		size_t at = open;
		while (at > 0 && in_word(text[at - 1])) --at;
		while (at < open && !std::isalpha(static_cast<unsigned char>(text[at])))
			++at;
		while (at < open) {
			const std::string_view name(text.data() + at, open - at);
			const size_t length = operator_prefix(name);
			if (!length) break; // the grammar reads it as a name
			if (!here) here = declared_names_in(written);
			if (here->contains(name) || declared(name)) {
				if (length < name.size() || opens_index(text, open))
					out[at] = marks[letters.find(text[at])];
				break;
			}
			at += length;
		}
	}
	return out;
}

/// Puts the mark @ref declared_names_detail::decimal_point into @p out, a copy of
/// @p written with other marks, for each '.' between two digits before which only
/// digits stand: `0.5` and `10.25`, not `x5.1`, `T.1` or the second one of
/// `1.2.3`. Constants, comments and quoted texts have none.
inline void mark_decimal_points(const std::string& written, std::string& out) {
	using namespace declared_names_detail;
	auto is_digit = [](char c) { return c >= '0' && c <= '9'; };
	const std::string text = outside_constants(written);
	bool quoted = false;
	for (size_t i = 0; i + 1 < text.size(); ++i) {
		if (text[i] == '"') quoted = !quoted;
		if (quoted || text[i] != '.' || !is_digit(text[i + 1])) continue;
		size_t at = i;
		while (at > 0 && in_word(text[at - 1])) --at;
		if (at < i && std::all_of(text.data() + at, text.data() + i, is_digit)
			&& !(at > 0 && out[at - 1] == decimal_point))
				out[i] = decimal_point;
	}
}

/// Type names introduced by this text, including forward declarations.
inline void add_type_names(declared_name_set& types, const std::string& written,
	std::string* marked = nullptr)
{
	using namespace declared_names_detail;
	if (written.find("type") == written.npos) return;
	const auto text = outside_constants(written);
	bool quoted = false;
	size_t pos = 0;
	for (size_t at = text.find("type"); at != text.npos;
		at = text.find("type", at + 4))
	{
		for (; pos < at; ++pos) if (text[pos] == '"') quoted = !quoted;
		size_t first = at + 4;
		if (quoted || (at && in_word(text[at - 1])) || first == text.size()
			|| !is_space(text[first])) continue;
		while (first < text.size() && is_space(text[first])) ++first;
		if (first == text.size()
			|| !std::isalpha(static_cast<unsigned char>(text[first]))) continue;
		size_t end = first;
		while (end < text.size() && in_word(text[end])) ++end;
		size_t body = end;
		while (body < text.size() && is_space(text[body])) ++body;
		if (body < text.size()
			&& (text[body] == '=' || text[body] == '/'
				|| text.compare(body, 2, "is") == 0
				|| text.compare(body, 2, "of") == 0)) {
			types.emplace(text, first, end - first);
			if (marked) (*marked)[at] = type_keyword;
		}
	}
}

/// Puts the mark @ref declared_names_detail::type_colon into @p out, a copy of
/// @p written with other marks, for each ':' directly before one of the names
/// @p types or of a type that @p written declares. A conditional `a ? b : c` has a
/// ':' of its own, and what follows the one of a type can be read as its last part:
/// in `a ? r = {2}:bv[2] : r = {3}` the stream `bv` at step 2, of a type `r`. Only a
/// text with a '?' is marked. `<a:sbf>` is the name of a constant.
inline void mark_type_colons(const std::string& written, std::string& out,
	const declared_name_set& types)
{
	using namespace declared_names_detail;
	const std::string text = outside_constants(written);
	if (text.find('?') == text.npos) return;
	for (size_t at = text.find(':'); at != text.npos;
		at = text.find(':', at + 1))
	{
		size_t from = at, end = at + 1;
		while (end < text.size() && in_word(text[end])) ++end;
		if (!types.contains(std::string_view(text).substr(at + 1,
			end - at - 1))) continue;
		while (from > 0 && in_word(text[from - 1])) --from;
		while (from > 0 && is_space(text[from - 1])) --from;
		while (end < text.size() && is_space(text[end])) ++end;
		if (from > 0 && text[from - 1] == '<' && end < text.size()
			&& text[end] == '>') continue;
		out[at] = type_colon;
	}
}

namespace declared_names_detail {

/// Whether @p s is a number that stands without braces: 0 and 1 alone are the
/// bottom and the top of an algebra, which an operator took before as well.
inline bool is_bare_number(std::string_view s) {
	return !s.empty() && s != "0" && s != "1"
		&& std::ranges::all_of(s, [](char c) { return c >= '0' && c <= '9'; });
}

/// Skip the base and the numbers of a type, including nested function types.
inline void skip_type_parameters(const std::string& text, size_t& at) {
	auto blanks = [&] {
		while (at < text.size() && (is_space(text[at]) || text[at] == '~')) ++at;
	};
	blanks();
	if (at < text.size() && text[at] == '<') {
		size_t depth = 1;
		for (++at; at < text.size() && depth; ++at) {
			if (text[at] == '<') ++depth;
			else if (text[at] == '>' && text[at - 1] != '-') --depth;
		}
		blanks();
	}
	if (at < text.size() && text[at] == '[') {
		const size_t end = text.find(']', at);
		at = end == text.npos ? text.size() : end + 1;
		blanks();
	}
}

/// The names that the quantifiers of @p text bind, `x` and `Gun` in
/// `ex x:bv[8], Gun x = Gun`. @p text is one of outside_constants.
inline declared_name_set bound_names_in(const std::string& text) {
	declared_name_set out;
	size_t at = 0;
	auto skip_space = [&] {
		while (at < text.size() && is_space(text[at])) ++at; };
	auto word = [&] {
		const size_t from = at;
		while (at < text.size() && in_word(text[at])) ++at;
		return std::string_view(text).substr(from, at - from);
	};
	while (at < text.size()) {
		if (!in_word(text[at])) { ++at; continue; }
		const std::string_view w = word();
		if (w != "ex" && w != "all" && w != "fex" && w != "fall") continue;
		for (bool more = true; more; ) {
			skip_space();
			const size_t from = at;
			const std::string_view name = word();
			if (name.empty()) break;
			// `ex ex x`: the second word is a quantifier again
			if (name == "ex" || name == "all" || name == "fex"
				|| name == "fall") { at = from; break; }
			out.emplace(name);
			const size_t after = at;
			skip_space();
			if (at < text.size() && text[at] == ':') {
				++at;
				skip_space();
				word();
				skip_type_parameters(text, at);
			}
			more = at < text.size() && text[at] == ',';
			if (more) ++at;
			else at = after;
		}
	}
	return out;
}

/// Whether the bracket that opens at @p open holds a replacement, as in
/// `subst G2 = x [G2 = x / T]`, and no step and no time constraint.
inline bool opens_replacement(const std::string& text, size_t open) {
	size_t depth = 0;
	for (size_t i = open; i < text.size(); ++i) {
		if (text[i] == '[') ++depth;
		else if (text[i] == ']') { if (--depth == 0) return false; }
		else if (text[i] == '/' && depth == 1) return true;
	}
	return false;
}

/// Whether `:=` stands at @p at in @p text, or a type and then `:=`: the word before
/// @p at is what a declaration or a definition is about, as in
/// `oG2:bv[8] := out console`.
inline bool states_word(const std::string& text, size_t at) {
	auto skip = [&](auto of_kind) {
		while (at < text.size() && of_kind(text[at])) ++at; };
	auto blank = [](char c) { return is_space(c) || c == '~'; };
	if (text.compare(at, 2, ":=") == 0) return true;
	if (at >= text.size() || text[at] != ':') return false;
	++at;
	skip(blank);
	skip(in_word);
	skip_type_parameters(text, at);
	return text.compare(at, 2, ":=") == 0;
}

/// Whether the ':' at @p colon stands in an uninterpreted constant whose name
/// ends at @p right, `<: G2>` or `<a : G2>`.
inline bool in_constant_name(const std::string& text, size_t colon, size_t right) {
	if (right >= text.size() || text[right] != '>') return false;
	size_t at = colon;
	while (at > 0 && is_space(text[at - 1])) --at;
	while (at > 0 && in_word(text[at - 1])) --at;
	while (at > 0 && is_space(text[at - 1])) --at;
	return at > 0 && text[at - 1] == '<';
}

} // namespace declared_names_detail

/// Puts a mark into @p out, a copy of @p written with other marks, for the first
/// letter of each variable that the grammar would read as an operator: a name
/// that a quantifier of the text binds, and an operator with a number right
/// behind it where the number would start a comparison, `G2 = x` and
/// `historically12:bv[8] < x`. As in mark_declared_names, a word that is no such
/// name is read as operators and one where it can be, `GG2 = 1` as `G G2 = 1`.
/// With whole words for names the grammar takes a mark inside a word for a letter
/// where a term stands, so `x = HO2` has the one variable HO2.
/// A name of another kind has no mark: one of a stream or a call, which `[` or
/// `(` follows, of a type, of a constant `<:G2>`, of a member or of a step.
inline void mark_variables(const std::string& written, std::string& out) {
	using namespace declared_names_detail;
	const std::string text = outside_constants(written);
	const declared_name_set bound = bound_names_in(text);
	auto starts_variable = [](char c) { // no variable starts with F or T
		return c != 'F' && c != 'T'; };
	const bool conditional = text.find('?') != text.npos;
	bool quoted = false;
	std::string_view before; // the word before
	for (size_t from = 0, end = 0; from < text.size(); from = end) {
		if (!in_word(text[from])) {
			if (text[from] == '"') quoted = !quoted;
			end = from + 1;
			continue;
		}
		for (end = from; end < text.size() && in_word(text[end]); ) ++end;
		const std::string_view previous = std::exchange(before,
			std::string_view(text).substr(from, end - from));
		if (quoted || previous == "type") continue;
		size_t left = from;
		while (left > 0 && is_space(text[left - 1])) --left;
		const char ahead = left ? text[left - 1] : '\0';
		// `x:G2` and `<:G2>`, but the last part of a conditional in
		// `a ? b : G2 = 1` and `a ? b: G2 = 1`
		const bool names_type = ahead == ':' && (!conditional
			|| (left == from && left > 1 && !is_space(text[left - 2])));
		if (names_type || ahead == '<'
			|| (ahead == '[' && !opens_replacement(text, left - 1))
			|| (left == from && (ahead == '.' || ahead == '$'))) continue;
		if (end < text.size() && (text[end] == '[' || text[end] == '('))
			continue;
		size_t right = end; // past a comment too
		while (right < text.size()
			&& (is_space(text[right]) || text[right] == '~')) ++right;
		// a declared stream, and its type in `p : H2 := in console` beside a
		// conditional
		if (states_word(text, right)
			|| (ahead == ':' && in_constant_name(text, left - 1, right)))
				continue;
		const bool compared = right < text.size()
			&& std::string_view("'=!<>+-*/%|^&:").contains(text[right]);
		for (size_t at = from; at < end; ) {
			const std::string_view name(text.data() + at, end - at);
			const size_t length = operator_prefix(name);
			if (!length) {
				// a variable of one letter and its number: `aG2` is `a G2`
				for (++at; at < end && std::isdigit(
					static_cast<unsigned char>(text[at])); ) ++at;
				continue;
			}
			if (starts_variable(name[0]) && length < name.size()
				&& (bound.contains(name) || (compared
					&& is_bare_number(name.substr(length)))))
			{
				if (out[at] == text[at])
					out[at] = marks[letters.find(text[at])];
				break;
			}
			at += length;
		}
	}
}

/// The definitions of a text or a session, by name and number of arguments.
using definition_names = std::set<std::pair<std::string, size_t>>;

namespace declared_names_detail {

/// The end of the group in brackets that opens at @p open, one past its closing
/// bracket, and the number of its parts between commas; the end is npos where
/// the group does not close. A comment or a quoted text counts as written.
inline std::pair<size_t, size_t> group(const std::string& text, size_t open) {
	size_t depth = 0, parts = 0;
	for (size_t i = open; i < text.size(); ++i) switch (text[i]) {
	case '(': case '[': case '{': ++depth; break;
	case ')': case ']': case '}': if (--depth == 0) return { i + 1, parts }; break;
	case ',': if (depth == 1) ++parts; break;
	default: if (!parts && !is_space(text[i])) parts = 1;
	}
	return { std::string::npos, parts };
}

/// Whether the grammar reads a call of @p name as something else: as a value
/// operation, or, in a term, as an operator over the rest, `Fun(1) = 0` as
/// `F un(1) = 0`. An operator word alone names no definition.
inline bool read_otherwise(std::string_view name) {
	const size_t length = operator_prefix(name);
	return (length && length < name.size())
		|| std::ranges::find(value_operations, name)
			!= value_operations.end();
}

/// Calls @p found for each call in @p text of a name that @p named accepts, with
/// the place of the name, the name, its number of arguments and whether `:=`
/// follows, so that it is the head of a definition.
template <typename named_t, typename found_t>
void named_calls(const std::string& text, named_t named, found_t found) {
	for (size_t open = text.find('('); open != text.npos;
		open = text.find('(', open + 1))
	{
		// the index of a recurrence stands before the arguments
		size_t name_end = open;
		if (open > 0 && text[open - 1] == ']') {
			name_end = text.rfind('[', open);
			if (name_end == text.npos) continue;
		}
		size_t at = name_end;
		while (at > 0 && in_word(text[at - 1])) --at;
		const std::string_view name(text.data() + at, name_end - at);
		if (!named(name)) continue;
		auto [end, arguments] = group(text, open);
		if (end == text.npos) continue;
		// a head may have a type: `neg(x:bv[8]):bv[8] := x`
		size_t p = end;
		auto skip = [&](auto of_kind) {
			while (p < text.size() && of_kind(text[p])) ++p; };
		skip(is_space);
		if (p < text.size() && text[p] == ':'
			&& text.compare(p, 2, ":=") != 0)
		{
			++p;
			skip(is_space);
			skip(in_word);
			if (p < text.size() && text[p] == '[') {
				p = group(text, p).first;
				if (p == text.npos) continue;
			}
			skip(is_space);
		}
		found(at, name, arguments, text.compare(p, 2, ":=") == 0);
	}
}

/// @ref named_calls outside the constants of @p written, for the names that the
/// grammar reads otherwise. A constant is marked when its own text is read.
template <typename found_t>
void calls_read_otherwise(const std::string& written, found_t found) {
	named_calls(outside_constants(written), read_otherwise, found);
}

} // namespace declared_names_detail

/// On a line that could not be read, let a value name stand for a predicate
/// yet to be defined. Known definitions already carry their marks.
inline bool mark_pending_calls(std::string& marked) {
	using namespace declared_names_detail;
	bool changed = false;
	calls_read_otherwise(marked, [&](size_t at, std::string_view name,
		size_t, bool head) {
		if (head || !std::ranges::contains(value_operations, name)) return;
		marked[at] = marks[letters.find(name.front())];
		changed = true;
	});
	return changed;
}

/// Whether the grammar reads a call of @p name as an operator or a builtin where
/// no definition of that name is known.
inline bool needs_definition_first(std::string_view name) {
	return declared_names_detail::read_otherwise(name);
}

/// Whether @p text, a definition, calls @p name with @p arguments arguments, in a
/// constant `{ }` of it too.
inline bool definition_calls(const std::string& text, std::string_view name,
	size_t arguments)
{
	bool calls = false;
	declared_names_detail::named_calls(text,
		[name](std::string_view n) { return n == name; },
		[&](size_t, std::string_view, size_t n, bool head) {
			calls = calls || (!head && n == arguments); });
	return calls;
}

/// The definitions @p text states whose calls the grammar reads otherwise.
inline definition_names value_definitions_in(const std::string& text) {
	definition_names out;
	declared_names_detail::calls_read_otherwise(text, [&](size_t,
		std::string_view name, size_t arguments, bool head) {
			if (head) out.emplace(name, arguments); });
	return out;
}

/// What a part of a text can name beside what it states itself: the whole text it
/// stands in counts, what follows the part too.
struct names_before {
	declared_name_set streams{};
	definition_names definitions{};
	/// The names of the types, those of the algebras and declared ones.
	declared_name_set types{};

	/// Adds what @p text states.
	void add(const std::string& text) {
		streams.merge(declared_names_in(text));
		definitions.merge(value_definitions_in(text));
		add_type_names(types, text);
	}
};

/**
 * @brief @p text with a mark for the first letter of each declared stream's name
 * that starts like an operator (@ref mark_declared_names) and of each call of a
 * definition that has the name of a value operation, and for the '.' of each
 * number (@ref mark_decimal_points), the ':' of a type in a conditional
 * (@ref mark_type_colons) and the variables that start like an operator
 * (@ref mark_variables).
 * @param text The text to parse.
 * @param declared Whether a stream is declared before @p text.
 * @param before What else the text can name.
 * @param cli Prefer type declarations to products before a command separator.
 */
inline std::string mark_names(const std::string& text,
	const std::function<bool(std::string_view)>& declared,
	names_before before, bool cli = false)
{
	using namespace declared_names_detail;
	std::string out = mark_declared_names(text, [&](std::string_view name) {
		return before.streams.contains(name) || declared(name); });
	mark_decimal_points(text, out);
	const bool conditional = text.find('?') != text.npos;
	cli = cli && text.find('.') != text.npos;
	if (conditional || cli)
		add_type_names(before.types, text, cli ? &out : nullptr);
	if (conditional) mark_type_colons(text, out, before.types);
	mark_variables(text, out);
	const definition_names here = value_definitions_in(text);
	if (here.empty() && before.definitions.empty()) return out;
	calls_read_otherwise(text, [&](size_t at, std::string_view name,
		size_t arguments, bool)
	{
		const std::pair<std::string, size_t> call{ name, arguments };
		if (here.contains(call) || before.definitions.contains(call))
			out[at] = marks[letters.find(text[at])];
	});
	return out;
}

/// @p text with the character of each mark.
inline std::string unmarked(std::string text) {
	using namespace declared_names_detail;
	for (char& c : text)
		if (const size_t i = marks.find(c); i != marks.npos) c = letters[i];
		else if (c == decimal_point) c = '.';
		else if (c == type_colon) c = ':';
		else if (c == type_keyword) c = 't';
	return text;
}

/// @p msg, the parser's report of an error at byte @p loc of a marked text, as it
/// is for @p written, the text without the marks. The parser quotes the character
/// it stopped at, escaped when it does not print, and ends its excerpt with it. A
/// mark there is the letter it stands for, and what stands for a character that is
/// a mark is that character again: a Ctrl-V typed is reported as '\x16'.
inline std::string unmarked_error(const std::string& msg,
	const std::string& written, size_t loc)
{
	using namespace declared_names_detail;
	std::string out = unmarked(msg);
	if (loc >= written.size()) return out;
	auto quoted = [](char c) -> std::string {
		if (c == '\a') return "'\\a'";
		if (c == '\b') return "'\\b'";
		const unsigned char u = static_cast<unsigned char>(c);
		if (u >= 0x20 && u != 0x7f) return { '\'', c, '\'' };
		constexpr std::string_view hex = "0123456789abcdef";
		return { '\'', '\\', 'x', hex[u >> 4], hex[u & 15], '\'' };
	};
	const std::string lead = "Unexpected ";
	const size_t at = msg.find(lead);
	if (at == msg.npos) return out;
	std::string put(marks);
	put += { decimal_point, type_colon, type_keyword, foreign };
	for (char m : put) {
		// before the quote no character changes its place
		const std::string mark = quoted(m);
		if (out.compare(at + lead.size(), mark.size(), mark) != 0) continue;
		out.replace(at + lead.size(), mark.size(), quoted(written[loc]));
		break;
	}
	if (out.back() == foreign) out.back() = written[loc];
	return out;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__DECLARED_NAMES_H__
