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
 * In the same way a definition with the name of a builtin operation that gives a
 * number, `abs(x:sbf) := x = 0`, wins over the builtin: the grammar reads `abs(0)`
 * as a term only, and marked it is a call as any other, which can stand for a
 * formula. The same holds for a definition whose name starts like an operator:
 * `Fun(1) = 0` calls Fun where it is defined. The number of arguments does not count
 * here, since a tuple stands for as many as it has members: the tree tells by it
 * whether `abs` is the definition or the builtin.
 *
 * A variable needs it too. A number stands without braces, so `G2 = x` could be
 * `G (2 = x)`: an operator with a number right behind it is the variable G2, as
 * it was when a number needed them, and the operator over a number takes a
 * space, `G 2 = x`. `G0` and `G1` stay the operator over a truth value of the
 * algebra. And a name that a quantifier of the text binds is that variable, or
 * the function it applies: `ex Gun Gun = 1` and `ex Gun Gun(0) = 1` speak of Gun
 * (@ref declared_names_detail::mark_variables, @ref mark_names).
 *
 * In a conditional the ':' before a type name can also introduce the last
 * operand (@ref declared_names_detail::conditional_colons).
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
#include "utility/options_types.h" // option_quote_end

namespace idni::tau_lang {

/// Whether a name is one letter with its digits (`api::set_charvar`), in what is read
/// and in what is printed. Without it `xy` is one variable, so a conjunction always
/// prints `&`. NOT thread-safe, as the other settings.
inline bool pretty_printer_charvar = true;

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
inline constexpr std::array<std::string_view, 12> value_operations{
	"abs", "rem", "fma", "sqrt", "rint", "floor", "ceil", "trunc",
	"round", "copysign", "bits", "frombits"
};
/// The letters of those words and three more signs with the mark of each, one byte
/// in the source, in one order. The marks are the terminals of the rules for
/// io_var_name and sym, and but for F and T of those for var_name, near the end of
/// parser/tau.tgf. The first t starts an ordinary name, the last t introduces a
/// type declaration. Any other '.' can end a definition, a statement or a command.
inline constexpr std::string_view originals = "FGHOSTUWRashourwtfcb.:t";
inline constexpr std::string_view marks =
	"\x01\x02\x03\x04\x05\x06\x07\x08\x0e\x0f\x10\x11\x12\x13\x14\x15\x16"
	"\x18\x19\x1a\x1c\x1d\x1e";
static_assert(originals.size() == marks.size());

inline constexpr char mark_for(char c) { return marks[originals.find(c)]; }
inline constexpr char decimal_point = mark_for('.');
inline constexpr char type_colon = mark_for(':');
inline constexpr char type_keyword = marks.back();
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
inline bool letter(char c) {
	return std::isalpha(static_cast<unsigned char>(c)) != 0;
}
inline bool is_space(char c) {
	return std::isspace(static_cast<unsigned char>(c));
}

inline bool blank(char c) { return is_space(c) || c == '~'; }
inline bool digit(char c) { return c >= '0' && c <= '9'; }

inline size_t past(std::string_view text, size_t at, auto accepts) {
	while (at < text.size() && accepts(text[at])) ++at;
	return at;
}

inline size_t back(std::string_view text, size_t at, auto accepts, size_t from = 0) {
	while (at > from && accepts(text[at - 1])) --at;
	return at;
}

inline std::string_view word(std::string_view text, size_t& at) {
	const size_t from = at;
	at = past(text, at, in_word);
	return text.substr(from, at - from);
}

inline bool logical_binder(std::string_view w) { return w == "ex" || w == "all"; }
inline bool quantifier_word(std::string_view w) {
	return logical_binder(w) || w == "fex" || w == "fall";
}

/// A text with `~` for each character of a comment, of what stands in quotes, a
/// file name or the value of an option, and of what stands in braces, the text of
/// a constant: no name in any of them is marked, and all searches see the
/// positions of the original. The text of a constant is marked when it is read on
/// its own. The original is borrowed when there is nothing to hide.
struct outside_constants {
	std::string masked;
	const std::string& text;

	outside_constants(const outside_constants&) = delete; // text may be its own
	explicit outside_constants(const std::string& written)
		: text(written.find_first_of("#{\"") == written.npos ? written : masked)
	{
		if (&text == &written) return;
		masked = written;
		for (size_t i = 0; i < text.size(); ++i) {
			if (text[i] == '#') {
				while (i < text.size() && text[i] != '\n') masked[i++] = '~';
			} else if (text[i] == '"') {
				// not at a `\"`; without an end all is hidden
				const size_t end = std::min(text.size() + 1,
					idni::detail::option_quote_end(text, i));
				for (++i; i + 1 < end; ++i) masked[i] = '~';
			} else if (text[i] == '{') {
				const size_t end = brace_group_end(text, i);
				if (end == text.npos) continue; // no closing brace
				for (++i; i + 1 < end; ++i) masked[i] = '~';
			}
		}
	}
};

/// Whether what follows the `[` at @p open is an index and no constraint: with
/// a stream named G declared, `G[t]` is the stream and `G[t > 0]` is not.
inline bool opens_index(const std::string& text, size_t open) {
	const size_t at = text.find_first_of("]<>=!%", open + 1);
	return at != text.npos && text[at] == ']';
}

/// The last word before the type: a command can stand before it,
/// `run 2 steps Hot:sbf := out console`.
inline void add_streams(declared_name_set& out, const std::string& text) {
	for (size_t p = text.find(":="); p != text.npos; p = text.find(":=", p + 2)) {
		const size_t right = past(text, p + 2, is_space);
		const size_t length = text.compare(right, 2, "in") == 0 ? 2
			: text.compare(right, 3, "out") == 0 ? 3 : 0;
		if (!length || right + length >= text.size()
			|| !is_space(text[right + length])) continue;
		// back to the end of the line or of the statement before
		size_t left = p;
		while (left > 0 && text[left - 1] != '\n'
			&& !(text[left - 1] == '.' && is_space(text[left]))) --left;
		const size_t end = back(text, text.find(':', left), is_space, left);
		const size_t at = back(text, end, in_word, left);
		if (end > at) out.emplace(text, at, end - at);
	}
}

/// With Hot declared, `GHot[t]` is `G Hot[t]`. Only look up local declarations
/// when a stream name actually needs disambiguating.
inline void mark_streams(const std::string& text, std::string& out,
	const std::function<bool(std::string_view)>& declared)
{
	// one of these characters in the text itself is no mark: it becomes
	// another that the grammar has no place for, and is an error as before
	for (char& c : out)
		if (static_cast<unsigned char>(c) <= type_keyword && marks.contains(c)) c = foreign;
	std::optional<declared_name_set> here;
	for (size_t open = text.find('['); open != text.npos;
		open = text.find('[', open + 1))
	{
		size_t at = back(text, open, in_word);
		while (at < open && !letter(text[at])) ++at;
		while (at < open) {
			const std::string_view name(text.data() + at, open - at);
			const size_t length = operator_prefix(name);
			if (!length) break; // the grammar reads it as a name
			if (!here) add_streams(here.emplace(), text);
			if (here->contains(name) || declared(name)) {
				if (length < name.size() || opens_index(text, open))
					out[at] = mark_for(text[at]);
				break;
			}
			at += length;
		}
	}
}

/// A hint can use the name alone. Marking a declaration needs its body too.
inline std::string_view type_name_at(const std::string& text, size_t at, size_t& end) {
	end = at + 4; // past "type"
	if ((at && in_word(text[at - 1])) || !is_space(text[end])) return {};
	end = past(text, end, is_space);
	return letter(text[end]) ? word(text, end) : std::string_view{};
}

/// Type names introduced by this text, including forward declarations.
inline void add_type_names(declared_name_set& types, const std::string& text,
	std::string* marked = nullptr)
{
	for (size_t at = text.find("type"); at != text.npos;
		at = text.find("type", at + 4))
	{
		size_t end;
		const auto name = type_name_at(text, at, end);
		if (name.empty()) continue;
		const size_t body = past(text, end, is_space);
		if (text[body] == '=' || text[body] == '/' || text.compare(body, 2, "is") == 0
			|| text.compare(body, 2, "of") == 0) {
			types.emplace(name);
			if (marked) (*marked)[at] = type_keyword;
		}
	}
}

/// Skip the base and the numbers of a type, including nested function types.
inline size_t past_type(const std::string& text, size_t colon, bool comments) {
	size_t at = past(text, colon + 1, comments ? blank : is_space);
	at = past(text, past(text, at, in_word), blank);
	if (text[at] == '<') {
		size_t depth = 1;
		for (++at; at < text.size() && depth; ++at) {
			if (text[at] == '<') ++depth;
			else if (text[at] == '>' && text[at - 1] != '-') --depth;
		}
		at = past(text, at, blank);
	}
	if (text[at] != '[') return at;
	const size_t end = text.find(']', at);
	return end == text.npos ? text.size() : past(text, end + 1, blank);
}

/// The commas between these names belong to the binder even inside a call.
inline size_t past_binders(const std::string& text, size_t at, declared_name_set* names = nullptr) {
	for (;;) {
		size_t end = past(text, at, is_space);
		auto name = word(text, end);
		if (name.empty() || quantifier_word(name)) return at; // ex ex x
		if (names) names->emplace(name);
		at = end;
		end = past(text, end, is_space);
		if (text[end] == ':') end = past_type(text, end, false);
		if (text[end] != ',') return at;
		at = end + 1;
	}
}

/// The names that quantifiers bind, `x` and `Gun` in `ex x:bv[8], Gun x = Gun`.
inline declared_name_set bound_names_in(const std::string& text) {
	declared_name_set out;
	for (size_t at = 0; at < text.size(); ) {
		if (!in_word(text[at])) { ++at; continue; }
		if (quantifier_word(word(text, at))) at = past_binders(text, at, &out);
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
	if (text[at] != ':') return false;
	return text[at + 1] == '=' || text.compare(past_type(text, at, true), 2, ":=") == 0;
}

/// Whether the ':' at @p colon stands in an uninterpreted constant whose name
/// ends at @p right, `<: G2>`, `<a : G2>` or `<a :G2>`.
inline bool in_constant_name(const std::string& text, size_t colon, size_t right) {
	if (text[right] != '>') return false;
	const size_t name = back(text, colon, is_space);
	const size_t at = back(text, back(text, name, in_word), is_space);
	return at && text[at - 1] == '<';
}

/// A marked colon can only introduce a type. Keep a separator for each
/// '?' at its own depth. If even one is missing, let the grammar decide
/// among the remaining colons, where a type name can begin a formula too.
inline std::vector<bool> conditional_colons(const std::string& text,
	std::string& out, const declared_name_set& types)
{
	// Of the separators still pending, @c unsure many can be a colon that
	// also reads as that of a constant, `F ? x < y : z > w`.
	struct group { size_t pending = 0, unsure = 0; std::vector<size_t> possible; };
	std::vector<group> stack(1);
	std::vector<bool> branch(text.size());
	auto finish = [&] {
		const auto& g = stack.back();
		if (g.pending > g.unsure) for (size_t i : g.possible) {
			out[i] = ':';
			branch[i] = true;
		}
		stack.pop_back();
	};
	for (size_t i = 0; i < text.size(); ++i) {
		const char c = text[i];
		if (c == '(' || c == '[') { stack.emplace_back(); continue; }
		if (c == ')' || c == ']') {
			if (stack.size() > 1) finish();
			continue;
		}
		if (c == '.' && (blank(text[i+1]) || (i && blank(text[i-1])))) {
			finish();
			stack.emplace_back();
			continue;
		}
		auto& g = stack.back();
		if (c == '?') ++g.pending;
		if (c != ':' || text[i+1] == '=') continue;
		size_t end = past(text, i+1, is_space);
		const bool tight = end == i+1;
		const auto name = word(text, end);
		if (in_constant_name(text, i, past(text, end, is_space))) {
			const size_t left = back(text, i, is_space);
			g.unsure += left && in_word(text[left - 1]);
			continue;
		}
		if (tight && types.contains(name)) {
			// In r = {2}:bv[2] : r = {3}, bv[2] is no stream.
			out[i] = type_colon;
			if (g.pending) g.possible.push_back(i);
		} else if (g.pending) {
			branch[i] = true;
			if (!--g.pending) g.possible.clear();
		}
	}
	while (!stack.empty()) finish();
	return branch;
}

/// Puts a mark into @p out for the first
/// letter of each variable that the grammar would read as an operator: a name
/// that a quantifier of the text binds, and an operator with a number right
/// behind it where the number would start a comparison, `G2 = x` and
/// `historically12:bv[8] < x`. As in mark_streams, a word that is no such
/// name is read as operators and one where it can be, `GG2 = 1` as `G G2 = 1`.
/// With whole words for names the grammar takes a mark inside a word for a letter
/// where a term stands, so `x = HO2` has the one variable HO2.
/// A name of another kind has no mark: one of a stream or a call, which `[` or
/// `(` follows, of a type, of a constant `<:G2>`, of a member or of a step.
inline void mark_variables(const std::string& text, std::string& out,
	const declared_name_set& bound, const declared_name_set& types,
	bool conditional)
{
	const auto branch = conditional ? conditional_colons(text, out, types) : std::vector<bool>{};
	std::string_view before; // the word before
	for (size_t from = 0, end = 0; from < text.size(); from = end) {
		if (!in_word(text[from])) {
			end = from + 1;
			continue;
		}
		end = from;
		const auto previous = std::exchange(before, word(text, end));
		// A decimal point follows a whole number, not x5 or the 2 in 1.2.3.
		if (text[end] == '.' && digit(text[end + 1])
			&& (!from || out[from - 1] != decimal_point)
			&& std::ranges::all_of(before, digit)) out[end] = decimal_point;
		if (previous == "type" || text[end] == '[' || text[end] == '(') continue;
		const size_t left = back(text, from, is_space);
		const char ahead = left ? text[left - 1] : '\0';
		const bool names_type = ahead == ':' && (!conditional
			|| (left == from && left > 1 && !is_space(text[left - 2]) && !branch[left - 1]));
		if (names_type || ahead == '<'
			|| (ahead == '[' && !opens_replacement(text, left - 1))
			|| (left == from && (ahead == '.' || ahead == '$'))) continue;
		const size_t right = past(text, end, blank);
		// a declared stream, and its type in `p : H2 := in console` beside a
		// conditional
		if (states_word(text, right)
			|| (ahead == ':' && in_constant_name(text, left - 1, right)))
				continue;
		const bool compared = std::string_view("'=!<>+-*/%|^&:").contains(text[right]);
		for (size_t at = from; at < end; ) {
			const std::string_view name(text.data() + at, end - at);
			const size_t length = operator_prefix(name);
			if (!length) {
				// a variable of one letter and its number: `aG2` is `a G2`
				at = past(text, at + 1, digit);
				continue;
			}
			const auto number = name.substr(length);
			if (name[0] != 'F' && name[0] != 'T' && !number.empty()
				&& (bound.contains(name) || (compared
					&& number != "0" && number != "1"
					&& std::ranges::all_of(number, digit))))
			{
				if (out[at] == text[at])
					out[at] = mark_for(text[at]);
				break;
			}
			at += length;
		}
	}
}

} // namespace declared_names_detail

/// Whether @p name is a prefix temporal operator (temporal_word in parser/tau.tgf).
inline bool is_temporal_word(std::string_view name) {
	return std::ranges::contains(declared_names_detail::prefix_words, name);
}

/// The names @p written declares as streams: `Hot` in `Hot:sbf := out console`.
inline declared_name_set declared_names_in(const std::string& written) {
	declared_name_set out;
	using namespace declared_names_detail;
	add_streams(out, outside_constants(written).text);
	return out;
}

/// @p written with a mark for the first letter of each name of a stream that
/// starts like an operator and stands before its index. @p declared says whether
/// a name is declared before @p written; what @p written declares counts as well.
inline std::string mark_declared_names(const std::string& written,
	const std::function<bool(std::string_view)>& declared)
{
	using namespace declared_names_detail;
	std::string out = written;
	mark_streams(outside_constants(written).text, out, declared);
	return out;
}

/// Whether the grammar reads a call of @p name as something else: as a value
/// operation, or, in a term, as an operator over the rest, `Fun(1) = 0` as
/// `F un(1) = 0`. An operator word alone names no definition.
inline bool needs_definition_first(std::string_view name) {
	using namespace declared_names_detail;
	const size_t length = operator_prefix(name);
	return (length && length < name.size())
		|| std::ranges::contains(value_operations, name);
}

/// The definitions of a text or a session, by name and number of arguments, with one
/// for each member of a tuple.
using definition_names = std::set<std::pair<std::string, size_t>>;

namespace declared_names_detail {

/// Calls @p found for each call in @p text of a name that @p named accepts, with
/// the place of the name, the name, its number of arguments and whether `:=`
/// follows, so that it is the head of a definition. Report groups as they
/// close. Count only the commas of the innermost group outside binders.
inline void named_calls(const std::string& text, auto named, auto found,
	size_t until = std::string::npos) {
	if (std::string_view(text).substr(0, until).find('(') == text.npos) return;
	struct group { size_t name_end, parts = 0; };
	std::vector<group> stack;
	size_t index = text.npos;
	for (size_t i = 0; i < text.size(); ++i) {
		if (i >= until && stack.empty()) break;
		const char c = text[i];
		if (c == '(' || c == '[' || c == '{') {
			// A masked constant or an empty tuple still fills an argument.
			if (!stack.empty() && !stack.back().parts) stack.back().parts = 1;
			if (c == '[') index = i;
			// The index of a recurrence stands before the arguments.
			const size_t end = i && text[i - 1] == ']' ? index : i;
			stack.push_back({ c == '(' && i < until ? end : text.npos });
		} else if (stack.empty()) continue;
		else if (c == ')' || c == ']' || c == '}') {
			const auto [end, parts] = stack.back();
			stack.pop_back();
			if (end == text.npos) continue;
			const size_t at = back(text, end, in_word);
			const std::string_view name(text.data() + at, end - at);
			// A head may have a type: `abs(x:bv[8]):bv[8] := x`.
			if (named(name)) found(at, name, parts,
				states_word(text, past(text, i + 1, blank)));
		} else if (c == ',') ++stack.back().parts;
		else if (!stack.back().parts && !blank(c)) stack.back().parts = 1;
		if (i && letter(c) && !in_word(text[i - 1])) {
			size_t end = i;
			if (quantifier_word(word(text, end))) i = past_binders(text, end) - 1;
		}
	}
}

// Only a call before its definition needs to wait. Keep its position
// so even a forward call needs its arguments and result type read once.
inline void add_definitions(declared_name_set& names, const std::string& text,
	std::string* marked = nullptr, const declared_name_set& bound = {})
{
	const size_t last = text.rfind(":=");
	if (last == text.npos && (!marked || (names.empty() && bound.empty()))) return;
	std::vector<std::pair<size_t, std::string_view>> forward;
	named_calls(text, needs_definition_first,
		[&](size_t at, std::string_view name, size_t, bool head) {
			if (head) names.emplace(name);
			if (!marked) return;
			if (names.contains(name) || (operator_prefix(name) && bound.contains(name)))
				(*marked)[at] = mark_for(text[at]);
			else if (last != text.npos && at < last) forward.emplace_back(at, name);
		}, marked ? text.npos : last);
	for (auto [at, name] : forward)
		if (names.contains(name)) (*marked)[at] = mark_for(text[at]);
}

} // namespace declared_names_detail

/// On a line that could not be read, let a value name stand for a predicate
/// yet to be defined. Known definitions already carry their marks.
inline bool mark_pending_calls(std::string& marked) {
	using namespace declared_names_detail;
	bool changed = false;
	named_calls(outside_constants(marked).text,
		[](std::string_view name) { return std::ranges::contains(value_operations, name); },
		[&](size_t at, std::string_view name, size_t, bool head) {
			if (head) return;
			marked[at] = mark_for(name.front());
			changed = true;
		});
	return changed;
}

/// Whether @p text, a definition, calls @p name with @p arguments arguments, in a
/// constant `{ }` of it too.
inline bool definition_calls(const std::string& text, std::string_view name,
	size_t arguments)
{
	bool calls = false;
	declared_names_detail::named_calls(text,
		[&](std::string_view n) { return !calls && n == name; },
		[&](size_t, std::string_view, size_t n, bool head) {
			calls = !head && n == arguments; });
	return calls;
}

/// What a part of a text can name beside what it states itself: the whole text it
/// stands in counts, what follows the part too.
struct names_before {
	declared_name_set streams{};
	declared_name_set definitions{};
	/// The names of the types, those of the algebras and declared ones.
	declared_name_set types{};
	/// The REPL observes each Tau body as its own source.
	/// A specification gives its whole source first, then its lines and continuations.
	using reader = std::function<void(const std::string&)>;
	inline static thread_local const reader* on_source = nullptr;
	bool first = true;

	/// Adds what @p written states.
	void add(const std::string& written) {
		using namespace declared_names_detail;
		const outside_constants source(written);
		if (on_source && std::exchange(first, false)) (*on_source)(source.text);
		add_streams(streams, source.text);
		add_definitions(definitions, source.text);
		add_type_names(types, source.text);
	}
};

/// Mark names known from the session, or defined or bound anywhere in this text.
/// Whose call one with the name of a builtin operation is, the tree tells
/// (with_operations, tau_tree_from_parser.tmpl.h).
/// In a command prefer type declarations to products before a separator.
inline std::string mark_names(const std::string& written,
	const std::function<bool(std::string_view)>& declared,
	names_before before, bool cli = false)
{
	using namespace declared_names_detail;
	const outside_constants source(written);
	const auto& text = source.text;
	std::string out = written;
	mark_streams(text, out, [&](std::string_view name) {
		return before.streams.contains(name) || declared(name); });
	cli = cli && written.find('.') != written.npos;
	const bool conditional = text.find('?') != text.npos;
	if (cli || conditional)
		add_type_names(before.types, text, cli ? &out : nullptr);
	const auto bound = bound_names_in(text);
	mark_variables(text, out, bound, before.types, conditional);
	add_definitions(before.definitions, text, &out, bound);
	return out;
}

/// @p text with the character of each mark.
inline std::string unmarked(std::string text) {
	using namespace declared_names_detail;
	for (char& c : text)
		if (const size_t i = marks.find(c); i != marks.npos) c = originals[i];
	return text;
}

// The parser quotes a control byte in lowercase hexadecimal. Invalid
// UTF-8 bytes in an excerpt must be shown in the same form.
inline std::string escaped_byte(unsigned char byte) {
	constexpr std::string_view hex = "0123456789abcdef";
	return { '\\', 'x', hex[byte >> 4], hex[byte & 15] };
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
		return "'" + escaped_byte(u) + "'";
	};
	const std::string lead = "Unexpected ";
	const size_t at = msg.find(lead);
	if (at == msg.npos) return out;
	for (char m : std::string(marks) + foreign) {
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
