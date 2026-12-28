// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// A hint can use the typed text, the place where the parser stopped, or
// both. A tree alone loses the fact that `eventually` was one word.

#ifndef __IDNI__TAU__PARSE_ERROR_HINT_H__
#define __IDNI__TAU__PARSE_ERROR_HINT_H__

#include <algorithm>
#include <array>
#include <cstddef>
#include <initializer_list>
#include <optional>
#include <regex>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "declared_names.h"
#include "scoped_value.h"
#include "tau_brace_body.h"

namespace idni::tau_lang {

namespace parse_hint_detail {

using declared_names_detail::back;
using declared_names_detail::digit;
using declared_names_detail::in_word;
using declared_names_detail::infix_words;
using declared_names_detail::is_space;
using declared_names_detail::letter;
using declared_names_detail::logical_binder;
using declared_names_detail::past;
using declared_names_detail::quantifier_word;
using declared_names_detail::word;

inline bool one_of(char c, std::string_view chars) { return chars.contains(c); }
inline bool one_of(std::string_view w, std::initializer_list<std::string_view> words) {
	return std::ranges::contains(words, w);
}
inline bool horizontal(char c) { return c == ' ' || c == '\t'; }
inline char byte_at(std::string_view t, size_t k) {
	return k < t.size() ? t[k] : '\0';
}

// The grammar accepts four blanks. A diagnostic may also skip other white space.
inline size_t blanks(std::string_view t, size_t k) {
	return std::min(t.find_first_not_of(" \t\r\n", k), t.size());
}
inline size_t skip_space(std::string_view t, size_t k) { return past(t, k, is_space); }
inline std::string_view trimmed_to(std::string_view t, size_t end) {
	return t.substr(0, back(t, std::min(end, t.size()), is_space));
}
inline std::string_view word_at(std::string_view t, size_t k) {
	k = skip_space(t, k);
	return word(t, k);
}

} // namespace parse_hint_detail

/// The REPL's command words of three letters or more (tau.tgf, cli_command).
/// A one- or two-letter alias (h, q, n, s, i, ...) is a variable name too,
/// so a line starting with one is as likely a term, and they are left out.
inline constexpr auto repl_command_words = std::to_array<std::string_view>({
	"clear", "cnf", "definitions", "defs", "disable", "dnf", "enable",
	"explain", "explicit", "explicit_valid", "get", "help", "hist", "history", "inst",
	"instantiate", "lgrs", "ltl", "memory", "mnf", "nnf", "normalize", "onf",
	"pnf", "qelim", "quit", "realizable", "reset", "run", "sat", "select", "set",
	"solve", "stop", "subformulas", "subst", "substitute", "toggle",
	"unrealizable", "unrealizable_core", "unsat", "valid", "version",
	"whatis" });

/// True when `a` and `b` differ by one edit: a letter added, removed or
/// replaced, or two neighbouring letters swapped.
inline bool one_edit_apart(std::string_view a, std::string_view b) {
	if (a == b) return false;
	if (a.size() > b.size()) std::swap(a, b);
	if (b.size() - a.size() > 1) return false;
	size_t i = 0;
	while (i < a.size() && a[i] == b[i]) ++i;
	if (a.size() < b.size()) return a.substr(i) == b.substr(i + 1);
	if (a.substr(i + 1) == b.substr(i + 1)) return true;
	return i + 1 < a.size() && a[i] == b[i + 1] && a[i + 1] == b[i]
		&& a.substr(i + 2) == b.substr(i + 2);
}

/// The command word one edit away from `word` (three letters or more), or ""
/// when there is none or `word` is a command word itself.
inline std::string_view near_command_word(std::string_view word) {
	if (word.size() < 3) return {};
	if (std::ranges::contains(repl_command_words, word)) return {};
	for (std::string_view w : repl_command_words)
		if (one_edit_apart(word, w)) return w;
	return {};
}

/// The first word of a command, when an argument follows it.
struct command_head {
	size_t begin = 0, end = 0; ///< the word, as offsets of the text
	bool argument = false;     ///< a space, then what can start an argument
};

/// The first word (letters and `_`) of `text`, and whether an argument
/// follows it. A word followed by an operator, as in `help = 0`, starts a
/// formula, not a command; `!` starts an argument (`sat !F`) unless it
/// spells `!=`, `!<` or `!>`.
inline command_head command_head_of(std::string_view text) {
	using namespace parse_hint_detail;
	command_head h;
	h.begin = blanks(text, 0);
	if (h.begin == text.size()) return {};
	h.end = past(text, h.begin, [](char c) { return letter(c) || c == '_'; });
	if (h.end == h.begin || !horizontal(byte_at(text, h.end))) return h;
	const size_t n = past(text, h.end, horizontal);
	if (n == text.size()) return h;
	const char c = text[n], next = byte_at(text, n + 1);
	// A possible history reference counts as an argument even when the
	// grammar reads a remainder, as in `sat %1 = 0`.
	if (c == '%') h.argument = n + 1 == text.size() || digit(next)
		|| next == '-' || horizontal(next);
	else if (c == '!') h.argument = n + 1 < text.size() && !one_of(next, "=<>");
	else h.argument = !one_of(c, "=<>&|^+-*/'.:)");
	return h;
}

/// The longest run of word characters, or of white space, in `text`.
/// std::regex matches a repeated character by recursion, one level per
/// character, so a regex over a line with a very long run (a million-letter
/// identifier, a million spaces) overflows the stack.
inline size_t longest_regex_run(const std::string& text) {
	using namespace parse_hint_detail;
	size_t best = 0;
	for (size_t i = 0; i < text.size(); ) {
		const size_t from = i;
		if (in_word(text[i])) i = past(text, i + 1, in_word);
		else if (is_space(text[i])) i = past(text, i + 1, is_space);
		else { ++i; continue; }
		best = std::max(best, i - from);
	}
	return best;
}

/// A longer run rules out the regex checks. Brackets and other advice
/// read directly from the text still apply.
inline constexpr size_t hint_regex_max_run = 256;

/// What the parser reported for the input that failed, for
/// classify_parse_error. A caller that has only the text passes none, and
/// gets the hints the text alone settles.
struct parse_failure {
	/// The offset of the byte where the parser gave up (the size of the
	/// input when it gave up at its end); npos when not known.
	size_t offset = std::string::npos;
};

/// The input as the grammar reads it between its tokens: the text of a
/// `# comment`, of a quoted string and of a `{ constant }` is written as
/// spaces (tau.tgf: comment, q_file_name and option_value, ba_constant's
/// source, where `#` and brackets are text), so what is left holds the
/// brackets and operators of Tau only. Newlines, the quotes and the braces
/// stay, and every offset is the input's.
struct live_text {
	std::string text;
	/// False when the scan cannot tell what the grammar reads: a byte that
	/// is no ASCII character, or a line whose quotes can pair in more than
	/// one way (a quoted file name may hold a quote).
	bool sure = true;
	/// The `{` of a constant that does not end, or npos.
	size_t unclosed_brace = std::string::npos;
	/// Only the first stray closing bracket can explain a parse failure.
	size_t stray_brace = std::string::npos;
};

/// @p s scanned the way the grammar reads it (live_text). A backslash in a
/// string is a character like any other (file_name => (printable & ~'"')+).
inline live_text scan_live_text(std::string_view s) {
	live_text l;
	l.text = s;
	const size_t n = s.size();
	auto blank = [&](size_t b, size_t e) {
		for (size_t k = b; k < e; ++k)
			if (l.text[k] != '\n') l.text[k] = ' ';
	};
	for (size_t i = 0; i < n; ) {
		const unsigned char c = static_cast<unsigned char>(s[i]);
		if (c >= 0x80) { l.sure = false, l.text[i++] = ' '; continue; }
		if (c == '#') {
			const size_t e = std::min(s.find('\n', i), n);
			for (size_t k = i; k < e; ++k) if (static_cast<unsigned char>(
				s[k]) >= 0x80) l.sure = false;
			blank(i, e), i = e;
		} else if (c == '"') {
			// A string needs exactly one further quote on its line
			// for its end to be certain.
			const size_t q = std::min(s.find_first_of("\"\n", i + 1), n);
			blank(i + 1, q);
			const bool closed = q < n && s[q] == '"';
			if (!closed || parse_hint_detail::byte_at(s, s.find_first_of("\"\n", q + 1)) == '"')
				l.sure = false;
			i = closed ? q + 1 : q;
		} else if (c == '{') {
			// a constant's source may hold balanced braces and quoted
			// texts (src_c)
			const size_t j = brace_group_end(s, i);
			if (j == std::string::npos)
				l.unclosed_brace = i, blank(i + 1, n), i = n;
			else blank(i + 1, j - 1), i = j;
		} else {
			if (c == '}' && l.stray_brace == s.npos) l.stray_brace = i;
			++i;
		}
	}
	return l;
}

/// The refusal of the time `t` as the value of a parameter.
inline constexpr const char* time_as_argument = "The time t cannot be an argument of "
	"a definition or a function in a value position: the time t is no value. Write a stream "
	"at it, as in f[t], or pass a read such as p(o1[t]:sbf). A time "
	"parameter used only in brackets can take t, as in off(n) := o1[n] = 0 "
	"and always off(t). A time constraint can use t directly, as in [t >= 1].";

/// The refusal of a value for a parameter or an index that is the time.
inline constexpr const char* value_as_time = "A parameter or an index in the brackets "
	"of a read or of a time constraint is the time, and takes no value. Give the time t to "
	"such a parameter, or write a fixed step into the brackets, as in o1[0].";

/// What to say about the sbf constant @p text, `{ ... }:sbf` as typed, when
/// its variables are single letters (option charvar) and it holds a word of
/// four letters or more: the word is a product of letters, so two words of the
/// same letters are one element, and a name is what was probably meant. Digits
/// belong to the letter before them: `trade1` is t & r & a & d & e1. Empty
/// for any other constant; shorter words are products somebody may have meant.
inline std::string letters_constant_note(std::string_view text) {
	const size_t open = text.find('{'), close = text.rfind('}');
	if (open == text.npos || close == text.npos || close < open) return {};
	using namespace parse_hint_detail;
	const size_t colon = blanks(text, close + 1), type = blanks(text, colon + 1);
	if (byte_at(text, colon) != ':' || text.substr(type, 3) != "sbf"
		|| blanks(text, type + 3) != text.size()) return {};
	for (size_t b = open + 1; b < close; ) {
		if (!letter(text[b])) { ++b; continue; }
		size_t e = b, row = 0, longest = 0;
		std::string product;
		for (; e < close && (letter(text[e]) || digit(text[e])); ++e) {
			row = letter(text[e]) ? row + 1 : 0;
			longest = std::max(longest, row);
			if (letter(text[e]) && e > b) product += " & ";
			product += text[e];
		}
		if (longest >= 4) return "`" + std::string(text.substr(b, e - b))
			+ "` in an sbf constant is read letter by letter, as " + product
			+ ", so another word of the same "
			+ (std::ranges::any_of(product, digit) ? "factors" : "letters")
			+ " is the same element; `set charvar off` reads a word as one "
				"name";
		b = e;
	}
	return {};
}

/// @p text with its uninterpreted constants (`<a:b>`, `<:c>`) written as
/// letters, so what stands there still reads as an operand: the hints that
/// read raw text (a final operator, a `:word` annotation) must not take
/// their `>` or `:` for syntax. Same length as @p text.
inline const std::string& mask_uconsts(const std::string& text, std::string& out) {
	if (!text.contains('<')) return text;
	// uconst (tau.tgf): '<' [chars] ':' chars '>'
	static const std::regex re_uconst(
		R"(<\s*(?:[A-Za-z]\w*\s*)?:\s*[A-Za-z]\w*\s*>)");
	std::sregex_iterator it(text.begin(), text.end(), re_uconst), end;
	if (it == end) return text;
	out = text;
	for (; it != end; ++it)
		std::fill_n(out.begin() + it->position(), it->length(), 'a');
	return out;
}

/// A word that other languages use and Tau does not, and what Tau writes
/// instead. With `charvar` on (the default) such a word is no error by
/// itself: it is read letter by letter, `and` as the product a & n & d, so
/// the error comes later and names something else.
struct word_slip {
	std::string_view word, instead;
	bool temporal = false;
	std::string note(bool sentence = false) const {
		return (sentence ? ". `" : "`") + std::string(word)
			+ "` is no word of Tau: " + std::string(instead);
	}
};
inline constexpr auto word_slips = std::to_array<word_slip>({
	{ "and", "formulas are joined by `&&`" },
	{ "or", "formulas are joined by `||`" },
	{ "not", "a formula is negated by `!`, as in `!(x = 0)`" },
	{ "xor", "exclusive or of formulas is `^^`" },
	{ "implies", "implication is `->`" },
	{ "iff", "equivalence of formulas is `<->`" },
	{ "if", "`if A then B` is written `A -> B`, and `if A then B else C` "
		"is written `A ? B : C`" },
	{ "then", "`if A then B` is written `A -> B`, and `if A then B else C` "
		"is written `A ? B : C`" },
	{ "else", "`if A then B else C` is written `A ? B : C`" },
	{ "eventually", "write `sometimes` (or `F`)", true },
	{ "finally", "write `sometimes` (or `F`)", true },
	{ "globally", "write `always` (or `G`)", true },
	{ "never", "write `always !(...)`", true },
	{ "next", "the value at the next step is a forward index, as in "
		"`o1[t+1]`", true },
	{ "previous", "the value at the previous step is a lookback, as in "
		"`o1[t-1]`", true },
	{ "prev", "the value at the previous step is a lookback, as in "
		"`o1[t-1]`", true },
	{ "unless", "write `weak_until` (or `W`)", true },
	{ "true", "the true formula is `T`, and the greatest value of a type is "
		"`1`" },
	{ "false", "the false formula is `F`, and the least value of a type is "
		"`0`" },
	{ "exists", "write `ex`, as in `ex x (x = 0)`" },
	{ "forall", "write `all`, as in `all x (x = 0)`; an `always` already "
		"speaks of every step t" },
	{ "mod", "the remainder is `%`" } });

/// The entry of word_slips for @p w, or null.
inline const word_slip* find_word_slip(std::string_view w) {
	const auto it = std::ranges::find(word_slips, w, &word_slip::word);
	return it == word_slips.end() ? nullptr : &*it;
}

/// What Tau has in place of a type @p name of other languages, as the end of
/// a message, or "".
inline std::string foreign_type_note(std::string_view name) {
	using parse_hint_detail::one_of;
	if (one_of(name, { "bool", "boolean", "Bool", "bit" }))
		return "; a yes/no value has the type bv[1]";
	if (one_of(name, { "uint", "nat", "natural", "unsigned", "byte" }))
		return "; a number of n bits has the type bv[n], or int[n] with a sign";
	if (one_of(name, { "integer", "Int" }))
		return "; a number of n bits with a sign has the type int[n]";
	return {};
}

/// What to write where a type without arithmetic is computed with, as the end
/// of a message: a type of numbers among @p types, the names of the pack. ""
/// when there is none.
template <typename names_t>
std::string number_type_note(const names_t& types) {
	for (const std::string_view t : { "int", "bv" })
		if (std::ranges::contains(types, t))
			return ": write a type of numbers, as in `x:" + std::string(t)
				+ "[8]`";
	return {};
}

/// The greatest number of @p width bits, 2^width - 1, as decimal digits.
inline std::string greatest_of_width(size_t width) {
	std::string power(1, 1);	// 2^k, the last digit first, each as its value
	for (size_t k = 0; k < width; ++k) {
		int carry = 0;
		for (char& d : power) {
			const int v = d * 2 + carry;
			d = static_cast<char>(v % 10);
			carry = v / 10;
		}
		if (carry) power.push_back(static_cast<char>(carry));
	}
	// a power of 2 ends in no 0, so nothing is borrowed (2^0 gives 0)
	--power.front();
	std::ranges::reverse(power);
	for (char& d : power) d = static_cast<char>(d + '0');
	return power;
}

/// Whether the number @p digits fits in @p width bits. Widths above 1024 are
/// not computed: a number is taken to fit there.
inline bool fits_width(std::string_view digits, size_t width) {
	digits.remove_prefix(std::min(digits.find_first_not_of('0'),
		digits.size()));
	if (width > 1024) return true;
	const std::string most = greatest_of_width(width);
	return digits.size() != most.size() ? digits.size() < most.size()
		: digits <= most;
}

/// The least of the types bv[8], bv[16], bv[32], ... that holds the number
/// @p digits.
inline std::string bv_type_for(std::string_view digits) {
	size_t width = 8;
	while (!fits_width(digits, width)) width *= 2;
	return "bv[" + std::to_string(width) + "]";
}

/// The name of @p known that the unknown type @p name was probably meant for,
/// one edit away, or with its size in brackets (`bv8` for `bv[8]`), or "".
template <typename names_t>
std::string near_type(std::string_view name, const names_t& known) {
	if (name.size() < 2) return {};
	const std::string_view family = name.substr(0,
		name.find_last_not_of("0123456789") + 1);
	if ((family == "bv" || family == "int") && name.size() > family.size()
		&& name[family.size()] != '0'
		&& std::ranges::contains(known, family))
			return std::string(family) + "["
				+ std::string(name.substr(family.size())) + "]";
	for (const auto& k : known)
		if (one_edit_apart(name, k)) return std::string(k)
			+ (k == "bv" || k == "int" ? "[n]" : k == "float" ? "[e,p]" : "");
	return {};
}

namespace parse_hint_detail {

inline std::cmatch search_text(std::string_view t, const std::regex& re) {
	std::cmatch m;
	std::regex_search(t.data(), t.data() + t.size(), m, re);
	return m;
}

inline std::string_view tail(std::string_view t, size_t n) {
	return t.substr(t.size() - std::min(t.size(), n));
}

// Only parentheses count for the extent of a call or of X and Y.
struct brackets { std::string_view open = "([", close = ")]"; };
inline constexpr brackets parentheses{ "(", ")" };

inline size_t bracket_end(std::string_view t, size_t k, brackets pair = {}) {
	for (size_t depth = 0; k < t.size(); ++k)
		if (pair.open.contains(t[k])) ++depth;
		else if (pair.close.contains(t[k]) && !depth--) break;
	return k;
}

inline bool connective(std::string_view pair) {
	return pair == "&&" || pair == "||" || pair == "^^" || pair == "->" || pair == "<-";
}

inline bool temporal_operator(std::string_view w) {
	return is_temporal_word(w) || std::ranges::contains(infix_words, w);
}

inline bool future_word(std::string_view w) {
	return one_of(w, { "G", "F", "always", "sometimes" });
}

} // namespace parse_hint_detail

/// A word of a text: its letters, digits and `_`, as offsets of the text.
struct text_word {
	size_t begin = 0, end = 0;
	explicit operator bool() const { return end != 0; }
	std::string_view in(std::string_view t) const { return t.substr(begin, end - begin); }
};

/// The words of @p t (live_text::text) that stand for a value or an
/// operator of their own: not a stream or an indexed definition (`o1[t]`), nor
/// the name in a type annotation (`:sbf`), in `<:c>`, or of a member (`x.a`).
inline text_word next_standing_word(std::string_view t, size_t& at,
	size_t end = std::string_view::npos)
{
	using namespace parse_hint_detail;
	while (at < std::min(end, t.size())) {
		if (!in_word(t[at])) { ++at; continue; }
		const size_t i = at;
		at = past(t, i, in_word); // a word starting before end counts in full
		if (!letter(t[i]) || byte_at(t, at) == '[') continue;
		const size_t p = back(t, i, horizontal);
		if (!p || (t[p - 1] != ':' && (p < i || t[p - 1] != '.')))
			return { i, at };
	}
	return {};
}

/// A variable that a quantifier binds: its name, whether a type is written
/// behind it, and the offset behind it and its type.
struct binding { std::string_view name; bool typed; size_t end; };

/// Consume a comma-separated list. A binding ends before trailing blanks.
/// A missing name ends the list and is reported to the prefix reader.
inline std::string_view read_bindings(std::string_view t, size_t& k,
	std::vector<binding>* out = nullptr)
{
	using namespace parse_hint_detail;
	for (;;) {
		const auto name = word(t, k);
		if (name.empty()) return {};
		const size_t colon = blanks(t, k);
		const bool typed = byte_at(t, colon) == ':';
		if (typed) {
			k = past(t, blanks(t, colon + 1), in_word);
			if (const size_t b = blanks(t, k); byte_at(t, b) == '[')
				k = std::min(t.find(']', b), t.size() - 1) + 1;
		}
		if (out) out->push_back({ name, typed, k });
		k = typed ? blanks(t, k) : colon;
		if (byte_at(t, k) != ',') return name;
		k = blanks(t, k + 1);
	}
}

inline std::vector<binding> bindings(std::string_view t) {
	using namespace parse_hint_detail;
	std::vector<binding> out;
	for (size_t i = 0; auto q = next_standing_word(t, i); )
		if (quantifier_word(q.in(t))) {
			size_t k = blanks(t, q.end);
			read_bindings(t, k, &out);
		}
	return out;
}

/// Whether a quantifier of the formula @p text binds the variable @p name.
inline bool binds_name(const std::string& text, std::string_view name) {
	const live_text live = scan_live_text(text);
	return std::ranges::contains(bindings(live.text), name, &binding::name);
}

/**
 * @brief The names that the text @p t (live_text::text) makes its own: a
 * variable that a quantifier binds or that is written with a type, a stream or
 * an indexed definition (`next[t]`), a definition and its parameters
 * (`f(t) := ...`), and a function of several arguments (`implies(x, y)`). Such
 * a name is no word of another language and no step t, whatever it looks like.
 */
inline std::set<std::string_view> own_names(std::string_view t,
	std::set<std::string_view>* indexed = nullptr, std::vector<binding>* bound = nullptr)
{
	std::set<std::string_view> names;
	{
		auto vars = bindings(t);
		for (const binding& b : vars) names.insert(b.name);
		if (bound) *bound = std::move(vars);
	}
	// behind a '?' a ':' with a blank beside it is the one of `C ? a : b`
	const size_t choice = t.find('?');
	using namespace parse_hint_detail;
	// Only a definition makes every word in its argument list a local name.
	// Keep possible parameters while the list is open.
	struct opened { std::string_view name; size_t first; bool several; };
	std::vector<opened> open;
	std::vector<std::string_view> args;
	const size_t last_head = t.rfind(":=") + 1; // zero if none
	std::string_view last;	// the word that ends where the scan stands
	for (size_t k = 0; k < t.size(); ) {
		const char c = t[k];
		if (in_word(c)) {
			const size_t begin = k;
			last = word(t, k);
			if (k < last_head && !open.empty()) args.push_back(last);
			const size_t colon = blanks(t, k);
			const bool typed = byte_at(t, colon) == ':' && (begin < choice
				|| (colon == k && blanks(t, k + 1) == k + 1));
			const bool index = byte_at(t, k) == '[';
			if (index && indexed) indexed->insert(last);
			if (typed || index) names.insert(last);
			continue;
		}
		if (one_of(c, "(["))
			open.push_back({ c == '(' ? last : std::string_view{}, args.size(), false });
		else if (c == ',' && !open.empty()) open.back().several = true;
		else if (one_of(c, ")]") && !open.empty()) {
			const opened o = open.back();
			open.pop_back();
			const bool head = !o.name.empty() && t.substr(blanks(t, k + 1), 2) == ":=";
			if (head || (o.several && !o.name.empty())) names.insert(o.name);
			if (head) names.insert(args.begin()
				+ static_cast<std::ptrdiff_t>(o.first), args.end());
			// A containing head already has these names.
			if (head || open.empty()) args.resize(o.first);
		}
		last = {};
		++k;
	}
	return names;
}

/// The text a command, or a specification given to the API, was read from,
/// for a message that can only be understood beside it: a tree has lost that
/// `eventually` was one word. @p is_stream tells the names of the streams the
/// session declares.
struct typed_text {
	std::string_view text;
	bool (*is_stream)(const std::string&) = nullptr;
};

/// The innermost typed text (typed_text_scope), or null. A message is made on
/// the thread that reads the text.
inline thread_local const typed_text* typed_text_now = nullptr;

/// Sets typed_text_now while alive.
struct typed_text_scope {
	const typed_text given;
	const scoped_value<const typed_text*> now{ typed_text_now, &given };
	explicit typed_text_scope(std::string_view text,
		bool (*is_stream)(const std::string&) = nullptr)
		: given{ text, is_stream } {}
};

/// The first comparison of t with a whole number without a type in @p text that
/// stands in no brackets (`t > 3`), written with them. "" when there is none, or
/// when t is a variable of the text (own_names). The text holds no run longer
/// than hint_regex_max_run.
inline std::string step_without_brackets(const std::string& text,
	const std::set<std::string_view>* own = nullptr)
{
	static const std::regex re_time(
		R"((?:^|[^\w\[.])t\s*(!?=|!?<=?|!?>=?)\s*(\d{1,9})\b(?![.:]\w))");
	std::smatch m;
	if (!std::regex_search(text, m, re_time)
		|| (own ? own->contains("t") : own_names(text).contains("t"))) return {};
	return "[t " + m[1].str() + " " + m[2].str() + "]";
}

namespace parse_hint_detail {

// A shift, arrow, definition or <> consumes both signs, even when the
// second sign is at the stop.
inline bool has_comparison(std::string_view t, size_t from, size_t to) {
	static constexpr auto pairs = std::to_array<std::string_view>({
		"<<", ">>", "->", ":=", "<>", "<-" });
	const auto part = t.substr(0, to);
	for (size_t k = from; (k = part.find_first_of("([<>=:-", k)) != part.npos; ++k) {
		if (one_of(t[k], "([")) k = bracket_end(part, k + 1);
		else if (std::ranges::contains(pairs, t.substr(k, 2))) ++k;
		else if (one_of(t[k], "=<>")) return true;
	}
	return false;
}

// A line with no candidate need not collect any names. A definition
// anywhere on the line, even after the stop, can claim a candidate.
struct hint_words {
	std::string_view t;
	std::optional<std::set<std::string_view>> own{};

	const auto& names() {
		if (!own) own = own_names(t);
		return *own;
	}

	const word_slip* foreign(text_word w) {
		const auto* s = find_word_slip(w.in(t));
		if (!s || names().contains(s->word)) return nullptr;
		// next(y) may call a definition from an earlier line, not(x = 0) cannot.
		if (byte_at(t, w.end) != '(') return s;
		const size_t end = bracket_end(t.substr(0, w.end + 1000), w.end + 1, parentheses);
		return has_comparison(t, w.end + 1, end) ? s : nullptr;
	}
};

inline std::string foreign_word_note(std::string_view t, size_t begin, size_t end) {
	hint_words words{ t };
	while (auto w = next_standing_word(t, begin, end))
		if (const auto* s = words.foreign(w)) return s->note();
	return {};
}

} // namespace parse_hint_detail

/// Whether the text @p t (live_text::text) declares the stream @p name, as in
/// `Total : sbf := out console`.
inline bool declares_stream(std::string_view t, std::string_view name) {
	using namespace parse_hint_detail;
	for (size_t p = t.find(name); p != t.npos; p = t.find(name, p + name.size())) {
		size_t k = p + name.size();
		if (in_word(byte_at(t, p - 1)) || in_word(byte_at(t, k))) continue;
		k = blanks(t, k);
		// the type, as in `: float[8,24]`
		if (t.substr(k, 1) == ":" && t.substr(k, 2) != ":=") {
			k = blanks(t, past(t, blanks(t, k + 1), in_word));
			if (t.substr(k, 1) == "[") {
				k = std::min(t.find_first_not_of("0123456789, \t", k + 1),
					t.size());
				if (t.substr(k, 1) != "]") continue;
				k = blanks(t, k + 1);
			}
		}
		if (t.substr(k, 2) != ":=") continue;
		k = blanks(t, k + 2);
		if (one_of(word(t, k), { "in", "out" })) return true;
	}
	return false;
}

/**
 * @brief The hint for a stream without its step where the parser gave up, when
 * its name holds a T or an F: in `Total = 1` and `openTime = 1` the parser
 * reads the T as the true formula. "" for a word that is no stream of the text
 * @p t (live_text::text) or of the session (typed_text_now), that a quantifier
 * binds, or that is being declared, as in `Total sbf := out console`.
 */
inline std::string stream_without_step_hint(const std::string& t, size_t stop) {
	using namespace parse_hint_detail;
	const size_t e = past(t, trimmed_to(t, stop).size(), in_word);
	const size_t b = back(t, e, in_word);
	const auto name = std::string_view(t).substr(b, e - b);
	if (name.size() < 2 || name.find_first_of("TF") == t.npos
		|| one_of(byte_at(t, e), "[(")) return {};
	const std::string w(name);
	if (!(declares_stream(t, w) || (typed_text_now
			&& typed_text_now->is_stream && typed_text_now->is_stream(w)))
		|| std::ranges::contains(bindings(t), w, &binding::name)) return {};
	// `Total sbf := out console`, `Total = in console`
	const auto line = std::string_view(t).substr(e, t.find('\n', e) - e);
	if (const size_t equal = line.find('='); equal != line.npos) {
		size_t k = blanks(line, equal + 1);
		if (one_of(word(line, k), { "in", "out" })) return {};
	}
	return "the stream " + w + " is read at a step, as " + w + "[t]";
}

/**
 * @brief What the typed text (typed_text_now) shows about the free variables
 * @p names (sorted): that they are the letters of one word, and what was
 * probably meant by it. A word of word_slips comes first, then the name of a
 * stream written without its step, then any word of four letters or more;
 * shorter ones are products somebody may have meant (`xyz`). Empty when no
 * word of the text is made of @p names alone.
 */
inline std::string free_variable_word_note(
	const std::vector<std::string>& names)
{
	if (!typed_text_now) return {};
	const live_text live = scan_live_text(typed_text_now->text);
	auto free = [&names](std::string_view n) {
		return std::ranges::contains(names, n); };
	using namespace parse_hint_detail;
	const std::string_view t = live.text;
	// the streams and indexed definitions the text itself reads: `pay[t]`
	std::set<std::string_view> read_at;
	std::vector<binding> variables;
	hint_words words{ t, own_names(t, &read_at, &variables) };
	auto is_stream = [&read_at](const std::string& w) {
		return read_at.contains(w) || (typed_text_now->is_stream
			&& typed_text_now->is_stream(w)); };
	// `ex x x.a = 0`: the member is of no tuple, so x.a is a name of its own.
	// Only a member in the scope of a quantifier that gives no type.
	for (std::set<std::string_view> seen; const binding& x : variables) {
		if (x.typed || !free(x.name) || !seen.insert(x.name).second) continue;
		const size_t end = bracket_end(t.substr(0, x.end + 4000), x.end);
		for (size_t k = x.end; k < end; ) {
			if (t[k] == '.' && !in_word(byte_at(t, k + 1))) break;
			if (!in_word(t[k])) { ++k; continue; }
			const bool member = t[k - 1] == '.';
			if (word(t, k) == x.name && !member && byte_at(t, k) == '.'
				&& in_word(byte_at(t, k + 1)))
					return "The type of a tuple is written where a quantifier "
						"binds it, as in `ex " + std::string(x.name) + ":K ...`.";
		}
	}
	std::string slip, stream, other;
	for (size_t pos = 0; auto x = next_standing_word(t, pos); ) {
		const auto token = x.in(t);
		if (token.size() < 2) continue;
		// One name (charvar off), or a letter with its digits at a time.
		const bool whole = free(token);
		bool spelled = !whole;
		for (size_t i = 0; spelled && i < token.size(); ) {
			const size_t e = past(token, i + 1, digit);
			spelled = free(token.substr(i, e - i));
			i = e;
		}
		if (!whole && !spelled) continue;
		const std::string w(token);
		// `ex x:sbf = 0`, where no formula follows the variable
		if (logical_binder(w)) {
			static const std::regex re_bound(R"(^\s+[A-Za-z]\w{0,64})"
				R"((\s{0,8}:\s{0,8}[A-Za-z]\w{0,64}(\[[\d, ]{0,32}\])?)?)");
			const auto rest = t.substr(x.end, 256);
			const auto m = search_text(rest, re_bound);
			if (m.empty()) continue;
			// what follows starts no formula: the end, `)`, an operator
			const size_t k = blanks(rest, static_cast<size_t>(m.length()));
			const char c = k == rest.size() ? ')' : rest[k];
			const char after = k + 1 < rest.size() ? rest[k + 1] : ' ';
			if (!one_of(c, ").=&|^+*/%>',?") && !(c == '!' && one_of(after, "=<>"))
				&& !(c == '<' && (after == '=' || is_space(after)))) continue;
			std::string bound = m.str();
			bound.erase(0, bound.find_first_not_of(" \t\r\n"));
			const auto name = bound.substr(0, bound.find_first_of(": \t\r\n"));
			const auto prefix = "`" + w + " " + bound;
			return prefix + "` stands without its formula, which names the variable "
				"again, as in " + prefix + " " + name + " = 0`.";
		}
		// A later binder can still take priority. Build the description
		// only for the first candidate of each kind.
		auto reading = [&] {
			return "`" + w + (whole ? "` is read as a variable"
				: "` is read letter by letter, as a product of variables (option charvar)");
		};
		if (const word_slip* s = words.foreign(x)) {
			if (slip.empty()) slip = reading() + ": " + std::string(s->instead) + ".";
		} else if (is_stream(w)) {
			if (stream.empty()) stream = reading() + ": the stream " + w
				+ " is read at a step, as " + w + "[t].";
		} else if (!whole && w.size() >= 4 && other.empty()) other = reading() + ".";
	}
	if (!slip.empty()) return slip;
	if (!stream.empty()) return stream;
	// `o1(t)` is the call of a definition, or a product, with a variable t,
	// and `t > 0` outside brackets compares a variable
	if (free("t") && longest_regex_run(live.text) <= hint_regex_max_run) {
		static const std::regex re_step(R"((\b[A-Za-z]\w{0,64})\(t[-+)])");
		std::smatch m;
		// a name such as `o1` is a stream without a declaration
		static const std::regex re_plain(R"([io]\d+)");
		if (std::regex_search(live.text, m, re_step)) {
			const auto w = m[1].str();
			return is_stream(w) || std::regex_match(w, re_plain)
				? "The value of a stream at a step is written with square brackets, as " + w + "[t]."
				: "If `" + w + "` is a stream, its value at step t is written `" + w + "[t]`.";
		}
		if (const std::string step = step_without_brackets(live.text, &words.names());
			!step.empty()) return "The step t is compared in square "
				"brackets, as in `" + step + "`.";
	}
	return other;
}

/**
 * @brief What the typed text (typed_text_now) shows about the variable
 * @p letter that stands alone where a formula or a constant is expected: the
 * word it is a letter of, when that is a word of other languages (`true`) or
 * a quantifier without its formula (`ex x. x = 0`); "" when it is neither.
 */
inline std::string term_word_note(std::string_view letter) {
	if (!typed_text_now) return {};
	const live_text live = scan_live_text(typed_text_now->text);
	const std::string_view t = live.text;
	using namespace parse_hint_detail;
	hint_words words{ t };
	for (size_t pos = 0; auto x = next_standing_word(t, pos); ) {
		const auto w = x.in(t);
		if (w.size() < 2 || w.find(letter) == std::string::npos) continue;
		if (const auto* s = words.foreign(x)) return s->note();
		if (!logical_binder(w)) continue;
		size_t end = skip_space(t, x.end);
		if (word(t, end).empty()) continue;
		const size_t next = skip_space(t, end);
		if (next == t.size() || t[next] == '.') {
			const std::string q(t.substr(x.begin, end - x.begin));
			return "`" + q + "` stands without its formula, which follows "
				"the variable without a dot, as in `" + q + " (...)`";
		}
	}
	return {};
}

/**
 * @brief What to say when a command that takes a formula was given a value, and
 * the typed text (typed_text_now) begins with operators or quantifiers over
 * it, as in `sat G o1[t]` and `sat ex x x`: that they take a formula, and how
 * to make one of the value; "" for any other text. Without a formula behind it
 * `G` is read as a variable of a product, which no message should name.
 */
inline std::string operator_on_value_note() {
	if (!typed_text_now) return {};
	const live_text live = scan_live_text(typed_text_now->text);
	const std::string_view t = live.text;
	using namespace parse_hint_detail;
	// Skip an optional command, then consume the prefix. A temporal
	// operator after a binder rules out the variable alone (`ex x G x`).
	size_t k = blanks(t, 0), begin = k, unbound = k;
	std::string_view bound;
	for (bool first = true; ; first = false) {
		size_t end = k;
		const auto w = word(t, end);
		if (future_word(w)) bound = {};
		else if (logical_binder(w)) {
			end = blanks(t, end);
			if ((bound = read_bindings(t, end)).empty()) return {};
			unbound = end;
		} else if (first) begin = unbound = blanks(t, end);
		else break;
		k = blanks(t, end);
	}
	if (k == begin || k >= t.size() || t[k] == '.') return {};
	if (auto note = foreign_word_note(t, k, t.size()); !note.empty()) return note;
	// the first stream read, whose name is no type (`x:bv[8]`), else the
	// variable bound last, else none: a free variable would be refused
	static const std::regex re_read(
		R"((?:^|[^:\s]\s{0,8})\b([A-Za-z]\w{0,64}\[[^\]]{0,32}\]))");
	const auto read = search_text(t.substr(k, 100), re_read);
	const std::string value = read.empty() ? std::string(bound) : read[1].str();
	auto head = [&](size_t from) {
		const std::string_view h = t.substr(from, k - from);
		return std::string(h.substr(0, h.find_last_not_of(" \t\r\n") + 1));
	};
	// `ex x G (x = 0)` is refused as well, `G (... = 0)` alone is not
	return "`" + head(begin) + "` takes a formula, and a value follows it: "
		"compare the value, as in `" + (value.empty()
			? head(unbound) + " (... = 0)`"
			: head(begin) + " " + value + " = 0`");
}

/**
 * @brief What the typed text (typed_text_now) shows about a time t outside
 * every temporal operator: that the only one of the text ends before a
 * connective and a time t behind it, as the `G` of `G [t > 0] -> o1[t] = 1`
 * does, or that a word of other languages stands for the operator
 * (`eventually`), as a sentence to follow another. "" with more operators than
 * one, or when a stream is read before it: then the loose part may stand
 * elsewhere.
 */
inline std::string loose_temporal_operator_note() {
	if (!typed_text_now) return {};
	using namespace parse_hint_detail;
	const live_text live = scan_live_text(typed_text_now->text);
	const std::string_view t = live.text;
	hint_words words{ t };
	// `eventually o1[t] = 0`: the words for an operator or a step alone, since
	// another one (`true`) is not why the time t is loose
	text_word only;
	bool several = false;
	for (size_t pos = 0; auto x = next_standing_word(t, pos); ) {
		if (const word_slip* s = words.foreign(x);
			s && s->temporal) return s->note(true);
		if (several) continue; // a foreign word still takes priority
		const auto w = x.in(t);
		// T can be the true formula.
		if (w == "T" || !temporal_operator(w)) continue;
		several = only || !future_word(w);
		only = x;
	}
	if (several || !only || t.substr(0, only.begin).find('[') != t.npos
		|| t.find("<>") != t.npos || t.find("[]") != t.npos) return {};
	// The first connective at this level. A choice ends the operator too.
	for (size_t k = only.end; k + 1 < t.size(); ++k) {
		const char c = t[k];
		if (one_of(c, "([")) { k = bracket_end(t, k + 1); continue; }
		if (one_of(c, ")]?") || (c == '.' && is_space(t[k + 1]))) break;
		if (!connective(t.substr(k, 2))) continue;
		const auto rest = t.substr(k, bracket_end(t, k) - k);
		for (size_t i = rest.find('['); i != rest.npos; i = rest.find('[', i + 1)) {
			if (word_at(rest, i + 1) != "t") continue;
			const std::string w(only.in(t)), op(rest.substr(0, rest.starts_with("<->") ? 3 : 2));
			return ". Here `" + w + "` ends before the `" + op + "`: `" + w
				+ " (... " + op + " ...)` covers both sides";
		}
		break;
	}
	return {};
}

namespace parse_hint_detail {

/// "line:col" of the byte at @p off, both from 1.
inline std::string position(std::string_view s, size_t off) {
	size_t line = 1, start = 0;
	for (size_t k = 0; k < off && k < s.size(); ++k)
		if (s[k] == '\n') ++line, start = k + 1;
	return std::to_string(line) + ":" + std::to_string(off - start + 1);
}

inline std::string_view last_word(std::string_view t) {
	return t.substr(back(t, t.size(), in_word));
}

// A lone capital can be a variable, % a history reference and ' a complement.
inline std::string trailing_operator(std::string_view text) {
	const auto t = trimmed_to(text, text.size());
	const auto w = last_word(t);
	if (!w.empty()) return w.size() > 1 && (temporal_operator(w) || quantifier_word(w))
		? std::string(w) : "";
	static constexpr auto signs = std::to_array<std::string_view>({
		"<->", "!<=", "!>=", "!<", "!>", "!|", "!^", "!&", "<<", ">>",
		"<=", ">=", "!=", ":=", "<>", "[]" });
	for (auto op : signs) if (t.ends_with(op)) return std::string(op);
	if (connective(tail(t, 2))) return std::string(tail(t, 2));
	if (!t.empty() && one_of(t.back(), "=<>+-*/&|^!")) return std::string(1, t.back());
	return {};
}

inline bool takes_formulas(std::string_view op) {
	return connective(op) || one_of(op, { "<->", "[]", "<>" }) || temporal_operator(op);
}

// Before a value, ! and even a single G can introduce a formula.
inline bool is_formula_operator_end(std::string_view t) {
	return t.ends_with('!') || connective(tail(t, 2)) || temporal_operator(last_word(t));
}

/// Where the statement that holds the byte before @p end starts: after the
/// last '.' before it with a space before or after it (tau.tgf cli,
/// definitions).
inline size_t statement_start(std::string_view t, size_t end) {
	for (size_t k = std::min(end, t.size()); k-- > 0; )
		if (t[k] == '.' && (is_space(byte_at(t, k + 1))
			|| is_space(byte_at(t, k - 1)))) return k + 1;
	return 0;
}

/// The innermost opening bracket at @p at and, when asked, whether its
/// contents have a comma outside any nested brackets.
inline size_t open_bracket(std::string_view t, size_t at, size_t begin,
	brackets pair = {}, bool* comma = nullptr)
{
	size_t depth = 0;
	for (size_t k = std::min(at, t.size()); k-- > begin; )
		if (pair.close.contains(t[k])) ++depth;
		else if (pair.open.contains(t[k])) {
			if (!depth) return k;
			--depth;
		} else if (comma && !depth && t[k] == ',') *comma = true;
	return std::string_view::npos;
}

/// The stream read (`pay[t]`, `pay[t-1]:bv[1]`) or the name @p t ends with,
/// or "" when it ends with something else (a bracket, a call, `x'`).
inline std::string last_operand(std::string_view t) {
	static const std::regex re(
		R"(([A-Za-z]\w*(?:\[[^\[\]]{0,32}\])?)(?::\w+(?:\[[^\[\]]{0,16}\])?)?$)");
	// an operand is short: the regex sees the end of the text alone
	return search_text(tail(t, 96), re)[1].str();
}

// Only operators at the current level divide the formula. A single
// &, | or ^ matters only in the last part, a ? anywhere at this level.
struct formula_parts {
	size_t start, choice = std::string_view::npos, joined = std::string_view::npos;
};

inline formula_parts read_formula(std::string_view t, size_t from, size_t to) {
	formula_parts f{ from };
	const auto part = t.substr(0, to);
	for (size_t k = from; k < part.size(); ) {
		const char c = t[k];
		if (one_of(c, "([")) { k = bracket_end(part, k + 1) + 1; continue; }
		if (in_word(c)) {
			const auto w = word(part, k);
			if (w != "T" && std::ranges::contains(infix_words, w)) f.start = k;
			continue;
		}
		if (c == '?') f.choice = k, f.start = k + 1;
		else if (c == ':' && f.choice != t.npos
			&& (is_space(t[k - 1]) || k + 1 == part.size() || is_space(t[k + 1])))
				f.start = k + 1;
		else if (t.substr(k, 3) == "<->") f.start = std::min(k + 3, to), k += 2;
		else if (connective(part.substr(k, 2))) f.start = k + 2, ++k;
		else if (one_of(c, "&|^")) f.joined = k;
		else if (one_of(c, ")]")) f.joined = t.npos;
		++k;
	}
	if (f.joined < f.start) f.joined = t.npos;
	return f;
}

/// The hint for a sign of printed logic (`\u2260`, `\u2200`) at @p stop, or "".
/// Not in braces: a constant has the signs of its type.
inline std::string printed_sign_hint(std::string_view t, size_t stop) {
	struct printed { std::string_view sign, typed; };
	static constexpr auto signs = std::to_array<printed>({
		{ "\u2260", "`!=`" }, { "\u2264", "`<=`" }, { "\u2265", "`>=`" },
		{ "\u2227", "`&&` between formulas, and `&` between values" },
		{ "\u2228", "`||` between formulas, and `|` between values" },
		{ "\u00ac", "`!` before a formula, and `x'` for a value x" },
		{ "\u2192", "`->`" }, { "\u21d2", "`->`" }, { "\u2194", "`<->`" },
		{ "\u21d4", "`<->`" }, { "\u2200", "`all`, as in `all x (...)`" },
		{ "\u2203", "`ex`, as in `ex x (...)`" }, { "\u25a1", "`G`" },
		{ "\u25c7", "`F`" }, { "\u25ca", "`F`" }, { "\u2212", "`-`" },
		{ "\u2013", "`-`" }, { "\u00d7", "`*`" }, { "\u2229", "`&`" },
		{ "\u222a", "`|`" }, { "\u2295", "`^`" }, { "\u2019", "`'`" } });
	stop = std::min(stop, t.size());
	const size_t brace = t.substr(0, stop).find_last_of("{}");
	if (brace != t.npos && t[brace] == '{') return {};
	for (const printed& p : signs) if (t.substr(stop).starts_with(p.sign))
		return "`" + std::string(p.sign) + "` is written "
			+ std::string(p.typed);
	return {};
}

// The parser stops at the first byte that cannot continue the reading.
// A sign may start there, end there (`==`), or straddle it (`<->`).
struct syntax_at_stop {
	std::string_view t;
	size_t stop, begin;
	char c = byte_at(t, stop), next = byte_at(t, stop + 1);
	char prev = byte_at(t, stop - 1), prev2 = byte_at(t, stop - 2);
	std::string_view pair = stop ? t.substr(stop - 1, 2) : std::string_view{};
	std::string_view before = trimmed_to(t, stop);
	// The stop can be the second byte of !=, <= or >=.
	std::string_view ahead = c == '=' && one_of(prev, "!<>")
		? trimmed_to(t, stop - 1) : before;
	std::string sign = trailing_operator(ahead);
	size_t bracket = open_bracket(t, stop, begin);
	char kind = byte_at(t, bracket);
	bool named = bracket != t.npos && in_word(byte_at(t, bracket - 1));
	size_t from = bracket == t.npos ? begin : bracket + 1;
	bool comparison = one_of(c, "=<>") || (c == '!' && one_of(next, "=<>"));

	std::string hint(std::string_view source, bool at_end) const {
		if (auto h = spelling(); !h.empty()) return h;
		if (auto h = tuple(); !h.empty()) return h;
		if (auto h = unary(); !h.empty()) return h;
		if (kind == '[' && named)
			if (auto h = step_multiple(); !h.empty()) return h;
		if (c == '.' || (is_space(c) && prev == '.'))
			if (auto h = binder_dot(); !h.empty()) return h;
		if (comparison || c == '[')
			if (auto h = complement(source); !h.empty()) return h;
		if (comparison && kind == '(')
			if (auto h = value_bracket(); !h.empty()) return h;
		if (auto h = declaration(); !h.empty()) return h;

		// When an operand is missing, guesses about an earlier word or
		// comparison give way. A second sign of && or -> continues it.
		const bool missing = !sign.empty() && !connective(pair);
		size_t choice = t.npos;
		if (missing) {
			if (auto h = single_sign(); !h.empty()) return h;
		} else {
			const size_t end = in_word(c) && !in_word(prev) ? stop + 1 : stop;
			if (auto h = foreign_word_note(t, begin, end); !h.empty()) return h;
			if (auto h = constraint(); !h.empty()) return h;
			if (comparison || t.find('?', from) < stop) {
				const auto part = read_formula(t, from, stop);
				if (comparison)
					if (auto h = repeated_comparison(part); !h.empty()) return h;
				choice = part.choice;
			}
			if (kind == '[' && !named && !substitution()) return step_constraint();
		}
		if (auto h = value_at_connective(); !h.empty()) return h;
		if (choice != t.npos && has_comparison(t, from, choice))
			if (auto h = conditional(choice); !h.empty()) return h;
		return at_end ? "" : operand(source);
	}

	std::string spelling() const {
		if (pair == "//" || pair == "/*" || (c == '/' && one_of(next, "/*")))
			return "a comment starts with `#`";
		if (c == ';') return "a statement ends with `.`, not with `;`";
		if (c == '}' && before.ends_with('{') && t.substr(stop, 5) == "}:str"
			&& !in_word(byte_at(t, stop + 5)))
			return "a string is missing here: write \"\" for the empty string";
		if ((pair == "=>" && prev2 == '<') || (prev == '<' && t.substr(stop, 2) == "=>"))
			return "equivalence is written `<->`, and less or equal `<=`";
		if (pair == "==" && !one_of(prev2, ":!<>"))
			return "equality is written with one `=`, as in `x = 1`";
		if (t.substr(stop, 2) == "=>" || (pair == "=>" && !one_of(prev2, "<>!")))
			return "implication is written `->`, and greater or equal `>=`";
		// In `x =< y[t]` the parser can read <y as the start of a constant.
		const auto left = back(t, stop, [](char ch) { return in_word(ch) || is_space(ch); });
		if (t.substr(0, left).ends_with("=<")) return "less or equal is written `<=`";
		if (pair == "<>")
			return "`<>` is the operator `sometimes`; not equal is written `!=`";
		if (c == '=' && is_space(prev) && one_of(sign, { "<", ">", "!", "!<", "!>" }))
			return "`" + sign + "=` is written without a blank in it";
		// `x <- y` is read to its end, as `<-` is never `<` and a minus.
		const size_t arrow = t.find("<-", begin);
		if (arrow < stop && byte_at(t, arrow + 2) != '>'
			&& !trimmed_to(t, arrow).ends_with(')') && !has_comparison(t, begin, stop))
			return "`<-` is an arrow between two formulas: less than the opposite of a "
				"value is written `x < -y`";
		return {};
	}

	std::string tuple() const {
		// `(x, y) & z = 0`, `f (x, y) = z`: a written tuple has been read
		const auto ends_with_tuple = [&](std::string_view left) {
			if (!left.ends_with(')')) return false;
			bool comma = false;
			const size_t open = open_bracket(t, left.size() - 1, begin, {}, &comma);
			if (!comma || open == t.npos || (open && in_word(t[open - 1]))) return false;
			return !logical_binder(last_word(trimmed_to(t, open)));
		};
		if (c != ':' && ends_with_tuple(before))
			return "a tuple as `(x, y)` is a side of `=` and `!=`, an argument or a "
				"member of another tuple: no operation takes one, and a function "
				"stands right before its parenthesis, as in `f(x, y)`";
		// `G (x, y) = z` stops at the comma, since `G(x, y) = z` holds a call, and
		// `(x, y) = z U p()` behind the equation.
		const char* in_parentheses = "beside a temporal operator an equation that begins "
			"with a tuple stands in parentheses, as in `G ((x, y) = z)`";
		if (c == ',' && kind == '(' && !named && !has_comparison(t, from, stop)) {
			const auto left = trimmed_to(t, bracket);
			const size_t after = blanks(t, bracket_end(t, stop) + 1);
			if ((temporal_operator(last_word(left))
					|| one_of(trailing_operator(left), { "[]", "<>" }))
				&& (byte_at(t, after) == '=' || t.substr(after, 2) == "!="))
				return in_parentheses;
		}
		const size_t equal = before.rfind('=');
		if (equal == t.npos || equal <= begin
			|| !ends_with_tuple(trimmed_to(t, t[equal - 1] == '!' ? equal - 1 : equal))) return {};
		for (size_t i = begin; auto w = next_standing_word(t, i, stop); )
			if (temporal_operator(w.in(t))) return in_parentheses;
		return {};
	}

	std::string unary() const {
		const bool operand_here = !sign.empty() || ahead.ends_with('(') || ahead.ends_with(',');
		// `y = --x` stops here, and `x--y` where the term ends. With nothing between
		// them, `--` begins an option of solve.
		const bool here = c == '-' && prev == '-';
		const size_t two = here ? stop - 1 : t.find("--", begin);
		if (two < stop && kind != '[' && (here || (in_word(byte_at(t, two + 2))
				&& last_word(trimmed_to(t, two)) != "solve")))
			return "two `-` before a value do not touch: write `- -x` or `-(-x)`";
		const char after = byte_at(t, blanks(t, stop + 1));
		if (c == '~' || (c == '!' && operand_here && sign != "!"
			&& (in_word(after) || one_of(after, "({"))))
		{
			static const std::regex re_operand(R"(^.\s{0,8}([A-Za-z]\w{0,64})"
				R"((?:\[[^\[\]]{0,32}\])?))");
			const auto m = search_text(t.substr(stop, 128), re_operand);
			const bool show_name = !m.empty()
				&& byte_at(t, stop + static_cast<size_t>(m.length())) != '(';
			return "the complement of a value is written `"
				+ (show_name ? m[1].str() : "x") + "'`, and `!` negates a formula";
		}
		return {};
	}

	std::string step_multiple() const {
		// `x:bv[8]` and `(bv[8]) x` have a width where `x[t*2]` has a step.
		const size_t b = back(t, bracket, in_word);
		const std::string_view name = t.substr(b, bracket - b);
		const bool width = trimmed_to(t, b).ends_with(':')
			|| one_of(name, { "bv", "int", "float" });
		const char last = before.back();
		if (!width && ((one_of(c, "*/") && (digit(last) || last == 't'))
			|| (c == 't' && !in_word(next) && (digit(last) || last == '*'))))
				return "a step is a number, or `t` plus or minus a number, as "
					"in `x[t-1]`: no multiple of `t`";
		return {};
	}

	std::string binder_dot() const {
		static const std::string variable = R"([A-Za-z]\w{0,64})"
			R"((?:\s{0,8}:\s{0,8}[A-Za-z]\w{0,64}(?:\[[\d, ]{0,16}\])?)?)";
		static const std::regex re_bound(R"(\b((?:ex|all)\s{1,8})" + variable
			+ R"((?:\s{0,8},\s{0,8})" + variable + R"(){0,16})\s{0,8}$)");
		const auto bound = tail(t.substr(0, c == '.' ? stop : stop - 1), 512);
		if (const auto m = search_text(bound, re_bound); !m.empty())
			return "the formula of a quantifier follows its variables without "
				"a `.`, as in `" + m[1].str() + " (...)`";
		return {};
	}

	std::string value_bracket() const {
		static constexpr auto value_ops = std::to_array<std::string_view>({
			"=", "!=", "<", "<=", ">", ">=", "!<", "!<=", "!>", "!>=",
			"+", "-", "*", "/", "&", "|", "^" });
		const auto outside = trimmed_to(t, bracket).substr(begin);
		const std::string op = trailing_operator(outside);
		// `-(o1[0] = 0)`, alone or behind the command, is the complement of a
		// specification
		auto left = trimmed_to(outside, outside.size() - op.size());
		left.remove_prefix(blanks(left, 0));
		const bool complement = op == "-" && (left.empty()
			|| left.ends_with("(") || left == word_at(t, begin));
		if (!complement && std::ranges::contains(value_ops, op)) {
			if (read_formula(t, stop, bracket_end(t, stop)).choice != t.npos)
				return "`C ? A : B` chooses between formulas, not "
					"between values: write `(C ? x = a : x = b)`, not "
					"`x = (C ? a : b)`";
			return "a comparison is a formula, and a value is expected in "
				"the bracket after `" + op + "`";
		}
		return {};
	}

	std::string declaration() const {
		// the declaration of a stream: `x[t] := in console`, `x := console`,
		// `x := in file(data.txt)`
		if (pair == ":=") {
			const auto way = word_at(t, stop + 1);
			size_t end = skip_space(t, begin);
			const auto name = word(t, end);
			if (one_of(way, { "in", "out" }) && !name.empty() && byte_at(t, end) == '[') {
				const size_t close = t.find(']', end);
				const auto declared = close < stop
					? trimmed_to(t, stop - 1) : std::string_view{};
				const size_t colon = declared.find(':', close);
				const auto type = declared.substr(std::min(colon, declared.size()));
				return (close == t.npos ? "the '[' at " + position(t, end)
						+ " is not closed, and a" : std::string("a"))
					+ " stream is declared by its name, without a step: `"
					+ std::string(name) + std::string(type)
					+ " := " + std::string(way) + " ...`";
			}
		}
		if (const auto w = word_at(t, stop);
			before.ends_with(":=") && one_of(w, { "console", "file" })) {
			const std::string what(w == "console" ? "console"
				: "file(\"data.txt\")");
			return "a stream is declared with its direction, as in `x := in "
				+ what + "` or `x := out " + what + "`";
		}
		const std::string_view head = before.ends_with("(")
			? trimmed_to(before, before.size() - 1) : before;
		if (head.ends_with(" file") && head.find(":=", begin) != head.npos)
			return "the name of a file is written in double quotes, as in "
				"`file(\"data.txt\")`";
		return {};
	}

	// These commands take comma-separated pairs in brackets.
	bool substitution() const {
		return one_of(word_at(t, begin),
			{ "s", "subst", "substitute", "i", "inst", "instantiate" });
	}

	std::string constraint() const {
		// `[t = 0] o1[t] = 0`: a constraint and what it is about, side by side
		if (ahead.ends_with(']') && (in_word(c) || one_of(c, "([!")))
		{
			const size_t open = ahead.rfind('[');
			static const std::regex re_step(
				R"(\[t\s{0,8}(?:!?=|!?<=?|!?>=?)\s{0,8}\d{1,9}\])");
			const std::string held(ahead.substr(open == ahead.npos ? 0 : open)
				.substr(0, 64));
			if (open != ahead.npos && (open == 0 || !in_word(ahead[open - 1]))
				&& std::regex_match(held, re_step))
					return "`" + held + "` is a formula of its own: what holds "
						"then follows `->`, as in `G (" + held + " -> ...)`";
		}

		if (c == ',' && (bracket == t.npos ? !substitution() : kind == '(' && !named)
			&& has_comparison(t, from, stop))
			return "formulas are joined by `&&` (and) or `||` (or), not by `,`";
		return {};
	}

	std::string single_sign() const {
		if (!one_of(ahead.back(), "&|^")) return {};
		const std::string op(1, ahead.back());
		const std::string_view left = trimmed_to(ahead, ahead.size() - 1);
		const size_t open = left.ends_with(')')
			? open_bracket(left, left.size() - 1, begin, parentheses) : t.npos;
		if (open != t.npos && !in_word(byte_at(t, open - 1))
			&& has_comparison(t, open + 1, left.size() - 1))
			return "`" + op + "` joins values, and a formula stands "
				"before it: formulas are joined by `" + op + op + "`";
		return {};
	}

	std::string repeated_comparison(const formula_parts& part) const {
		if (part.joined != t.npos && has_comparison(t, part.start, part.joined)) {
			const std::string op(1, t[part.joined]);
			return "`" + op + "` joins the values beside it; two "
				"comparisons are joined by `" + op + op + "`";
		}
		// A formula before a comparison, or a chain like x = y = z.
		// A word of its own, and no type (`x:T`) or member (`x.T`).
		const auto w = last_word(ahead);
		bool formula = false;
		if (w == "T" || w == "F") {
			const auto left = trimmed_to(ahead, ahead.size() - 1);
			formula = !left.ends_with(':') && !left.ends_with('.');
		} else if (ahead.ends_with(')')) {
			const size_t open = open_bracket(t, ahead.size() - 1, begin);
			formula = open != t.npos
				&& (!open || is_space(t[open - 1]) || t[open - 1] == '(')
				&& has_comparison(t, open + 1, ahead.size() - 1);
		}
		if (formula) return "a formula stands before the comparison: two "
			"formulas are compared by `<->`, two values by `=`";
		const size_t start = ahead.size() == before.size() ? part.start
			: read_formula(t, from, ahead.size()).start;
		if (has_comparison(t, start, ahead.size()))
			return "a comparison has two sides: `a = b = c` is written "
				"`a = b && b = c`, and `&&` joins two comparisons";
		return {};
	}

	std::string step_constraint() const {
		static const std::regex re_one(
			R"(\s*(t\s*(?:!?=|!?<=?|!?>=?)\s*\d{1,9})\s*)");
		const auto inside = t.substr(bracket + 1, std::min(
			t.find(']', bracket), t.size()) - bracket - 1);
		std::cmatch one;
		if (std::regex_match(inside.data(), inside.data() + inside.size(), one, re_one))
			return "no blank stands beside the brackets of a comparison of "
				"the step: `[" + one[1].str() + "]`";
		return "`[...]` holds one comparison of the step t with a "
			"number, as in `[t > 0]`; two are joined outside, as in "
			"`[t > 0] && [t < 5]`";
	}

	std::string value_at_connective() const {
		// `pay[t] -> ...`, `pay[t] && ...`: the operator joins formulas, and the
		// parser would have read it after one
		std::string op;
		if (pair == "->") op = prev2 == '<' ? "<->" : "->";
		else if (pair == "<-" && next == '>') op = "<->";
		else if (one_of(c, "&|^") && prev == c && prev2 != c
			&& next != c) op = std::string(2, c);
		const bool ending = c == ')' || c == '.' || c == '\0';
		if (op.empty() && !ending) return {};
		const size_t start = op.empty() ? stop : c == '-' ? stop - 1 : stop + 1 - op.size();
		const auto left = trimmed_to(t, start);
		std::string x = last_operand(left);
		const auto head = trimmed_to(left, left.rfind(x));
		std::string reason;
		if (!op.empty()) {
			// Name the value only when it is the whole operand.
			if (x.empty() || (!head.empty() && head.back() != '('
				&& !letter(head.back()) && !is_formula_operator_end(head))) x = "x";
			reason = "`" + op + "` joins formulas, and what stands before it is a value";
		} else {
			if (!x.ends_with(']') || !is_formula_operator_end(head)) return {};
			op = tail(head, 2);
			reason = "`" + x + "` is a value, and a formula is expected";
		}
		return reason + ": compare it, as in `" + x + " = 1`"
			+ (op == "&&" || op == "||" ? ", or join values by `" + op.substr(1) + "`" : "");
	}

	std::string conditional(size_t choice) const {
		const auto branches = t.substr(choice + 1, stop - choice - 1);
		const bool colon = branches.contains(" :") || branches.contains(": ");
		if (colon && branches.find_first_not_of(" \t\r\n"
			"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_0123456789"
			":'[]{}+-*&|^") == branches.npos) {
			size_t i = choice + 1, count = 0;
			while (count < 3 && next_standing_word(t, i, stop)) ++count;
			if (count <= 2) return "`C ? A : B` chooses between formulas, not between "
				"values: write `(C ? x = a : x = b)`";
		}
		if (!colon && (c == ')' || c == '\0')
			&& has_comparison(t, choice + 1, stop))
				return "`C ? A : B` has two branches: with one alone it is "
					"written `C -> A`";
		return {};
	}

	/// `a && -(b = 0)`: the `-` reads as that of a term up to the formula in
	/// the brackets behind it.
	std::string complement(std::string_view source) const {
		for (size_t b = bracket; b != t.npos; b = open_bracket(t, b, begin)) {
			const auto left = trimmed_to(t, b);
			if (!left.ends_with('-')) continue;
			const size_t minus = left.size() - 1;
			if (const auto op = trailing_operator(t.substr(0, minus)); takes_formulas(op))
				return semantic_operand(op, source, minus);
		}
		return {};
	}

	/// The grammar takes `-`, `&&&` and `|||` between formulas only at the top
	/// of a specification; at @p at one is an operand of @p op.
	static std::string semantic_operand(const std::string& op,
		std::string_view source, size_t at)
	{
		return "the semantic operators -, &&& and ||| are allowed only at the "
			"top level of a specification, not as an operand of '" + op
			+ "' at " + position(source, at);
	}

	std::string operand(std::string_view source) const {
		// In <= the sign before the stop alone may still need an operand.
		const auto op = ahead.size() == before.size() ? sign : trailing_operator(before);
		if (op.empty()) return {};
		const bool logical = takes_formulas(op);
		const bool binder = quantifier_word(op);
		const auto rest = t.substr(stop);
		if (logical && ((rest.starts_with('-') && rest.size() > 1
			&& !digit(rest[1]))
			|| rest.starts_with("&&&") || rest.starts_with("|||")))
			return semantic_operand(op, source, stop);
		const std::string what = binder ? "a variable"
			: logical ? "a formula"
			: op == "!" || op == ":=" ? "an operand" : "a term";
		return what + " is expected after '" + op + "' at "
			+ position(source, stop);
	}
};

} // namespace parse_hint_detail

/**
 * @brief The hint for a quantifier of @p t before @p end with a `:` between
 * its variables and its formula, as other notations write it (`ex x, y: x =
 * y`): the `:` reads as the start of a type annotation. "" when there is
 * none; @p is_type tells the names of types, for `ex x: sbf x = 0`. A name
 * with the start of a formula behind it stands where a type does (`ex x: Pf
 * x.a = 0`), unless it is an operator, a word of other languages (`not`) or
 * a variable of the quantifier.
 */
template <typename is_type_t>
std::string quantifier_colon_note(std::string_view t, size_t end,
	const is_type_t& is_type)
{
	using namespace parse_hint_detail;
	for (size_t i = 0; auto w = next_standing_word(t, i, end); ) {
		if (!quantifier_word(w.in(t))) continue;
		size_t last = skip_space(t, w.end), colon = t.npos;
		while (!word(t, last).empty()) {
			colon = skip_space(t, last);
			if (byte_at(t, colon) != ',') break;
			last = skip_space(t, colon + 1);
		}
		if (byte_at(t, colon) != ':' || colon + 1 >= end
			|| !(is_space(t[colon + 1]) || t[colon + 1] == '(')) continue;
		size_t next = skip_space(t, colon + 1);
		const auto name = word(t, next);
		if (is_type(name)) continue;
		size_t behind = skip_space(t, next);
		if (byte_at(t, behind) == '[')
			behind = skip_space(t, std::min(t.find(']', behind), t.size() - 1) + 1);
		const std::string_view bound = t.substr(w.end, last - w.end);
		if (!name.empty() && behind > next && behind < t.size()
			&& (letter(t[behind]) || t[behind] == '(')
			&& !quantifier_word(name) && !future_word(name)
			&& !one_of(name, { "T", "once", "historically" })
			&& !find_word_slip(name))
		{
			bool named = false;
			for (size_t j = 0; auto x = next_standing_word(bound, j); )
				if (x.in(bound) == name) { named = true; break; }
			if (!named) continue;
		}
		return "the formula of a quantifier follows its variables without a "
			"`:`, as in `" + std::string(t.substr(w.begin, last - w.begin))
			+ " (...)`";
	}
	return {};
}

namespace parse_hint_detail {

inline std::string command_hint(std::string_view raw, std::string_view text, size_t offset) {
	const auto h = command_head_of(raw);
	if (!h.argument || (offset != text.npos && text.find('.', h.end) < offset)) return {};
	const auto first = raw.substr(h.begin, h.end - h.begin);
	if (first == "let") return "a definition is written without `let`, as in `f(x) := ...`";
	auto meant = near_command_word(first);
	if (meant.empty()) return {};
	// `sot ltl-timeout 30` asks for set, `sot x-y = 0` for sat.
	if (one_edit_apart(first, "set")) {
		const size_t a = past(raw, h.end, horizontal);
		const size_t z = past(raw, a, [](char c) { return letter(c) || digit(c) || c == '-'; });
		const auto arg = raw.substr(a, z - a);
		if (arg.contains('-') && letter(arg.front()) && letter(arg.back())
			&& !one_of(byte_at(raw, past(raw, z, horizontal)), "=<>!&|^+*/%'")) meant = "set";
	}
	return "`" + std::string(first) + "` is not a command; did you mean `" + std::string(meant) + "`?";
}

inline std::string temporal_hint(std::string_view text, size_t begin, size_t stop) {
	// The command may run straight into the digits, as in run3.
	const auto prefix = text.substr(0, stop);
	const auto line = prefix.substr(skip_space(prefix, begin));
	const size_t run = line.starts_with("run") ? 3 : line.starts_with('r') ? 1 : 0;
	const char c = byte_at(text, stop);
	if (run && (stop == text.size() || letter(c) || one_of(c, "([{!."))) {
		const size_t number = skip_space(line, run), k = past(line, number, digit);
		if (k > number && skip_space(line, k) == line.size())
			return "the number of steps is followed by the word `steps`: `run "
				+ std::string(line.substr(number, k - number)) + " steps ...`";
	}
	// The innermost unmatched parenthesis with a lone X or Y.
	for (size_t i = stop; (i = open_bracket(text, i, 0, parentheses)) != text.npos; ) {
		const size_t k = back(text, i, horizontal);
		const char op = byte_at(text, k - 1);
		if (!one_of(op, "XY") || in_word(byte_at(text, k - 2))) continue;
		return op == 'X'
			? "X is not an operator: the value of a stream at the "
				"next step is a forward index such as o1[t+1]"
			: "Y is not an operator: the value of a stream at the "
				"previous step is a lookback such as o1[t-1]";
	}
	return {};
}

inline std::string bracket_hint(const live_text& live, size_t offset, bool at_end) {
	const auto& t = live.text;
	if (!at_end && !one_of(t[offset], ")]") && offset != live.stray_brace) return {};
	std::vector<size_t> stack;
	for (size_t i = 0; i < t.size(); ++i) {
		const char c = t[i];
		if (one_of(c, "([") || i == live.unclosed_brace) stack.push_back(i);
		else if (one_of(c, ")]") || i == live.stray_brace) {
			const char wanted = c == ')' ? '(' : c == ']' ? '[' : '{';
			if (!stack.empty() && t[stack.back()] == wanted) { stack.pop_back(); continue; }
			// Only the first mismatch counts, even when the parser stopped elsewhere.
			if (offset != t.npos && offset != i) return {};
			return std::string("the '") + c + "' at " + position(t, i)
				+ " closes no '" + wanted + "'";
		}
	}
	if (at_end && !stack.empty())
		return std::string("the '") + t[stack.back()] + "' at "
			+ position(t, stack.back()) + " is not closed";
	return {};
}

template <typename node>
std::string type_hint(std::string_view text, const std::string& code, size_t end,
	const std::vector<std::string>& session)
{
	if (!text.contains(':')) return {};
	// A partial declaration suffices for advice. Keep session names first
	// because the first name one edit away wins.
	std::vector<std::string_view> declared(session.begin(), session.end());
	for (size_t i = 0, at; (at = code.find("type", i)) != code.npos; ) {
		auto name = declared_names_detail::type_name_at(code, at, i);
		if (!name.empty()) declared.push_back(name);
	}
	constexpr auto known = node::ba::type_names();
	const auto names_type = [&](std::string_view n) {
		return n == "bf" || std::ranges::contains(known, n)
			|| std::ranges::contains(declared, n);
	};
	// A colon followed by a likely type does belong to the variable.
	auto likely = [&](std::string_view n) {
		return names_type(n) || !foreign_type_note(n).empty()
			|| !near_type(n, known).empty() || !near_type(n, declared).empty();
	};
	if (auto h = quantifier_colon_note(text, end, likely); !h.empty()) return h;

	// One annotation licenses checking every adjacent :word in the text.
	// Masking adjacent constants can produce a word of arbitrary length.
	static const std::regex annotation(R"([\]\}a-zA-Z0-9]:\s*[a-zA-Z])");
	if (code.empty() || !std::regex_search(code, annotation)) return {};
	for (size_t i = 0; (i = code.find(':', i)) != code.npos; ) {
		const auto name = word(code, ++i);
		if (name.empty() || digit(name.front()) || names_type(name)) continue;
		const std::string note = foreign_type_note(name);
		std::string suggestion = near_type(name, declared);
		if (suggestion.empty() && note.empty()) suggestion = near_type(name, known);
		return "unknown type annotation ':" + std::string(name) + "' (valid: "
			+ std::string(node::ba::types_joined()) + ")"
			+ (suggestion.empty() ? note : "; did you mean " + suggestion + "?");
	}
	return {};
}

} // namespace parse_hint_detail

/// The first hint that applies. Without a stop only the text can decide.
/// The pack supplies the type names, the session its declared types.
template <typename node>
inline std::string classify_parse_error(const std::string& formula,
	const std::vector<std::string>& declared_types = {},
	const parse_failure& failure = {})
{
	using namespace parse_hint_detail;
	const live_text live = scan_live_text(formula);
	const std::string_view text = live.text;
	const bool located = failure.offset != text.npos;
	const size_t stop = std::min(failure.offset, text.size());
	const bool at_end = blanks(text, stop) == text.size();
	const bool local = located && live.sure;

	// Blanking a comment can itself create a long run. A long run leaves
	// the handwritten checks on the live text available.
	const bool regex_ok = longest_regex_run(formula) <= hint_regex_max_run
		&& longest_regex_run(live.text) <= hint_regex_max_run;
	std::string masked;
	const std::string& code = regex_ok ? mask_uconsts(live.text, masked) : masked;
	if (auto h = command_hint(formula, text, failure.offset); !h.empty()) return h;
	// A printed sign can itself make the live scan unsure.
	if (located)
		if (auto h = printed_sign_hint(formula, stop); !h.empty()) return h;
	const size_t begin = local ? statement_start(text, stop) : 0;
	if (local)
		if (auto h = temporal_hint(text, begin, stop); !h.empty()) return h;
	if (live.sure) {
		if (auto h = bracket_hint(live, failure.offset, at_end); !h.empty()) return h;
		if (regex_ok && at_end)
			if (auto op = trailing_operator(code); !op.empty())
				return "the input ends with '" + op + "', which needs an operand after it";
	}
	if (auto h = type_hint<node>(text, code, local ? stop : 0, declared_types); !h.empty())
		return h;
	if (!local) return {};
	if (auto h = stream_without_step_hint(live.text, stop); !h.empty()) return h;
	if (regex_ok)
		if (auto h = syntax_at_stop{ code, stop, begin }.hint(text, at_end); !h.empty()) return h;

	// A tight dot can start a member. A parenthesis starts the next
	// statement only after a definition in this command.
	if (!at_end && stop >= 2 && text[stop - 1] == '.' && text[stop - 2] != '.'
		&& !is_space(text[stop - 2]) && (letter(text[stop]) || text[stop] == '%'
			|| (text[stop] == '(' && text.find(":=", begin) < stop)))
		return "the '.' at " + position(text, stop - 1)
			+ " ends no command: a '.' with no space before or "
			"after it never does (before a letter it starts a "
			"member path, as in x.a); write a space after a '.' "
			"that ends a command";
	return {};
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__PARSE_ERROR_HINT_H__
