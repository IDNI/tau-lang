// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Library-level parse-error classifier (Q40-UX1).
//
// Post-processes a raw formula string that failed parsing to extract a
// short, actionable hint that callers can show to the user.  Pure header;
// no side effects; no dependencies beyond the standard library. A hint is
// true of the input or absent: the text is scanned the way the grammar reads
// it (comments, quoted strings and constants hold no Tau syntax), and a hint
// about a place is given only when the parser gave up there.
//
// The REPL, the tau_eval test driver, and any other consumer can call
// `tau_lang::classify_parse_error<node>(formula_text)` after `get_nso_rr` /
// parser failure to produce a human-friendly explanation alongside the raw
// parser message.  `node` supplies the configured pack's type names through
// `node::ba::type_names()` and `node::ba::types_joined()`.

#ifndef __IDNI__TAU__PARSE_ERROR_HINT_H__
#define __IDNI__TAU__PARSE_ERROR_HINT_H__

#include <algorithm>
#include <array>
#include <cctype>
#include <regex>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace idni::tau_lang {

/// The REPL's command words of three letters or more (tau.tgf, cli_command).
/// A one- or two-letter alias (h, q, n, s, i, ...) is a variable name too,
/// so a line starting with one is as likely a term, and they are left out.
inline constexpr auto repl_command_words = std::to_array<std::string_view>({
	"clear", "cnf", "definitions", "defs", "disable", "dnf", "enable",
	"explain", "explicit", "explicit_valid", "fragment", "get", "help", "hist", "history", "inst",
	"instantiate", "lgrs", "ltl", "memory", "mnf", "nnf", "normalize", "onf",
	"pnf", "qelim", "quit", "realizable", "reset", "run", "sat", "select", "set",
	"solve", "stop", "subformulas", "subst", "substitute", "toggle",
	"unrealizable", "unrealizable_core", "unsat", "valid", "version",
	"whatis" });

/// The longest command word `text` starts with, or "" when none does.
inline std::string_view command_word_prefix(std::string_view text) {
	std::string_view best;
	for (std::string_view w : repl_command_words)
		if (text.substr(0, w.size()) == w && w.size() > best.size())
			best = w;
	return best;
}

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
	if (std::ranges::find(repl_command_words, word)
		!= repl_command_words.end()) return {};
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
	command_head h;
	const size_t b = text.find_first_not_of(" \t\r\n");
	if (b == std::string_view::npos) return h;
	size_t e = b;
	while (e < text.size() && (std::isalpha(
		static_cast<unsigned char>(text[e])) || text[e] == '_')) ++e;
	h.begin = b, h.end = e;
	if (e == b || e >= text.size() || (text[e] != ' ' && text[e] != '\t'))
		return h;
	const size_t n = text.find_first_not_of(" \t", e);
	if (n == std::string_view::npos) return h;
	const char c = text[n];
	if (c == '!') h.argument = n + 1 < text.size()
		&& std::string_view("=<>").find(text[n + 1])
			== std::string_view::npos;
	// `%` followed by a digit, `-`, a blank or nothing is as likely a
	// history reference (`sat %1 = 0`, read as the remainder `s a t % 1`)
	// as a remainder: either way the line is not run as the command
	else if (c == '%') h.argument = n + 1 >= text.size()
		|| std::isdigit(static_cast<unsigned char>(text[n + 1]))
		|| text[n + 1] == '-' || text[n + 1] == ' ' || text[n + 1] == '\t';
	else h.argument = std::string_view("=<>&|^+-*/%'.:)").find(c)
		== std::string_view::npos;
	return h;
}

/// The longest run of word characters, or of white space, in `text`.
/// std::regex matches a repeated character by recursion, one level per
/// character, so a regex over a line with a very long run (a million-letter
/// identifier, a million spaces) overflows the stack.
inline size_t longest_regex_run(const std::string& text) {
	size_t best = 0, run = 0;
	int kind = 0; // 1: word characters, 2: white space, 0: neither
	for (char ch : text) {
		const unsigned char c = static_cast<unsigned char>(ch);
		const int k = (std::isalnum(c) || c == '_') ? 1
			: std::isspace(c) ? 2 : 0;
		run = (k != 0 && k == kind) ? run + 1 : (k != 0 ? 1 : 0);
		kind = k;
		best = std::max(best, run);
	}
	return best;
}

/// A run longer than this is not scanned by the regex checks of
/// classify_parse_error: the hint is a diagnostic and is left out for such a
/// line, which is far from anything a person writes.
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
	/// Each `}` that ends no constant.
	std::vector<size_t> stray_braces;
};

/// @p s scanned the way the grammar reads it (live_text). A backslash in a
/// string is a character like any other (file_name => (printable & ~'"')+).
inline live_text scan_live_text(const std::string& s) {
	live_text l;
	l.text = s;
	const size_t n = s.size();
	auto blank = [&](size_t b, size_t e) {
		for (size_t k = b; k < e && k < n; ++k)
			if (l.text[k] != '\n') l.text[k] = ' ';
	};
	for (size_t i = 0; i < n; ) {
		const unsigned char c = static_cast<unsigned char>(s[i]);
		if (c >= 0x80) { l.sure = false, l.text[i++] = ' '; continue; }
		if (c == '#') {
			size_t e = s.find('\n', i);
			if (e == std::string::npos) e = n;
			for (size_t k = i; k < e; ++k) if (static_cast<unsigned char>(
				s[k]) >= 0x80) l.sure = false;
			blank(i, e), i = e;
		} else if (c == '"') {
			// a string ends on its line; with one more quote on the line
			// it ends there, otherwise the grammar has a choice
			size_t eol = s.find('\n', i);
			if (eol == std::string::npos) eol = n;
			const size_t q = s.find('"', i + 1);
			if (q == std::string::npos || q >= eol) {
				l.sure = false, blank(i + 1, eol), i = eol;
				continue;
			}
			const size_t q2 = s.find('"', q + 1);
			if (q2 != std::string::npos && q2 < eol) l.sure = false;
			blank(i + 1, q), i = q + 1;
		} else if (c == '{') {
			// a constant's source may hold balanced braces (src_c)
			size_t depth = 1, j = i + 1;
			for (; j < n && depth; ++j)
				if (s[j] == '{') ++depth;
				else if (s[j] == '}') --depth;
			if (depth) l.unclosed_brace = i, blank(i + 1, n), i = n;
			else blank(i + 1, j - 1), i = j;
		} else {
			if (c == '}') l.stray_braces.push_back(i);
			++i;
		}
	}
	return l;
}

/// What to say about the sbf constant @p text, `{ ... }:sbf` as typed, when
/// its variables are single letters (option charvar) and it holds a word of
/// four letters or more: the word is a product of letters, so two words of the
/// same letters are one element, and a name is what was probably meant. Digits
/// belong to the letter before them: `trade1` is t & r & a & d & e1. Empty
/// for any other constant; shorter words are products somebody may have meant.
inline std::string letters_constant_note(std::string_view text) {
	const size_t open = text.find('{'), close = text.rfind('}');
	if (open == text.npos || close == text.npos || close < open) return {};
	const size_t colon = text.find_first_not_of(" \t\r\n", close + 1);
	if (colon == text.npos || text[colon] != ':') return {};
	const size_t type = text.find_first_not_of(" \t\r\n", colon + 1);
	if (type == text.npos || text.substr(type, 3) != "sbf"
		|| text.find_first_not_of(" \t\r\n", type + 3) != text.npos)
			return {};
	auto letter = [&text](size_t i) {
		return std::isalpha(static_cast<unsigned char>(text[i])) != 0; };
	auto digit = [&text](size_t i) {
		return std::isdigit(static_cast<unsigned char>(text[i])) != 0; };
	for (size_t b = open + 1; b < close; ) {
		if (!letter(b)) { ++b; continue; }
		size_t e = b, row = 0, longest = 0;
		std::string product;
		for (; e < close && (letter(e) || digit(e)); ++e) {
			row = letter(e) ? row + 1 : 0;
			longest = std::max(longest, row);
			if (letter(e) && e > b) product += " & ";
			product += text[e];
		}
		if (longest >= 4) return "`" + std::string(text.substr(b, e - b))
			+ "` in an sbf constant is read letter by letter, as " + product
			+ ", so another word of the same "
			+ (std::ranges::any_of(product, [](unsigned char c) {
				return std::isdigit(c) != 0; }) ? "factors" : "letters")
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
inline std::string mask_uconsts(const std::string& text) {
	// uconst (tau.tgf): '<' [chars] ':' chars '>'
	static const std::regex re_uconst(
		R"(<\s*(?:[A-Za-z]\w*\s*)?:\s*[A-Za-z]\w*\s*>)");
	std::string out;
	auto last = text.cbegin();
	for (auto it = std::sregex_iterator(text.begin(), text.end(), re_uconst);
		it != std::sregex_iterator(); ++it)
	{
		out.append(last, text.cbegin() + it->position());
		out.append(static_cast<std::string::size_type>(it->length()), 'a');
		last = text.cbegin() + it->position() + it->length();
	}
	out.append(last, text.cend());
	return out;
}

/// A word that other languages use and Tau does not, and what Tau writes
/// instead. With `charvar` on (the default) such a word is no error by
/// itself: it is read letter by letter, `and` as the product a & n & d, so
/// the error comes later and names something else.
struct word_slip { std::string_view word, instead; };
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
	{ "eventually", "write `sometimes` (or `F`)" },
	{ "finally", "write `sometimes` (or `F`)" },
	{ "globally", "write `always` (or `G`)" },
	{ "never", "write `always !(...)`" },
	{ "next", "the value at the next step is a forward index, as in "
		"`o1[t+1]`" },
	{ "previous", "the value at the previous step is a lookback, as in "
		"`o1[t-1]`" },
	{ "prev", "the value at the previous step is a lookback, as in "
		"`o1[t-1]`" },
	{ "unless", "write `weak_until` (or `W`)" },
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
	if (name == "bool" || name == "boolean" || name == "Bool" || name == "bit")
		return "; a yes/no value has the type bv[1]";
	if (name == "uint" || name == "nat" || name == "natural"
		|| name == "unsigned" || name == "byte")
			return "; a number of n bits has the type bv[n], or int[n] "
				"with a sign";
	if (name == "integer" || name == "Int")
		return "; a number of n bits with a sign has the type int[n]";
	return {};
}

/// What to write where a type without arithmetic is computed with, as the end
/// of a message: a type of numbers among @p types, the names of the pack. ""
/// when there is none.
template <typename names_t>
std::string number_type_note(const names_t& types) {
	for (const std::string_view t : { "int", "bv" })
		if (std::ranges::find(types, t) != std::ranges::end(types))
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

/// What to say about the number @p digits (no single 0 or 1) that stands bare in
/// the text @p t (live_text::text): how it is written there. Which type it has
/// is not known here: a stream may be declared on an earlier line, a cast or
/// `overflow off` gives a term another width than its variables have. So the
/// text says only what is true whatever the number is compared with, and
/// names a type where the text names none, or a single `bv[n]` that holds it.
inline std::string bare_number_note(std::string_view t,
	const std::string& digits)
{
	static const std::regex re_type(R"(:\s{0,8}([A-Za-z]\w{0,64}))"
		R"((?:\s{0,8}\[\s{0,8}(\d{1,5})\s{0,8}\])?)");
	// the types whose braces hold no number
	static constexpr auto without_numbers = std::to_array<std::string_view>({
		"sbf", "tau", "qint", "hsb" });
	std::string type, width;
	bool several = false, numbers = false;
	for (auto m = std::regex_iterator(t.begin(), t.end(), re_type);
		m != std::regex_iterator<std::string_view::const_iterator>(); ++m)
	{
		const std::string name = (*m)[1].str(), n = (*m)[2].str();
		if (!type.empty() && (type != name || width != n)) several = true;
		if (std::ranges::find(without_numbers, name) == without_numbers.end())
			numbers = true;
		type = name, width = n;
	}
	const std::string written = "only 0 and 1 are written bare: another "
		"constant is written in braces", number = "{ " + digits + " }",
		known = number + " beside a stream, a variable or a constant whose "
			"type is known";
	if (!type.empty() && !numbers)
		return "only 0 and 1 are written bare, and " + (several
			? std::string("no type named here has other numbers")
			: type + " has no other numbers") + "; a constant of another "
			"type is written in braces with its type, as " + number + ":"
			+ bv_type_for(digits);
	if (several || (!type.empty() && (type != "bv" || width.empty())))
		return written + ", as " + known;
	if (const size_t bits = width.empty() ? 0 : std::stoul(width);
		!type.empty() && !fits_width(digits, bits))
			return written + ", as " + known + " (the numbers of bv[" + width
				+ "] end at " + greatest_of_width(bits) + ")";
	return written + " with its type, as " + number + ":" + (type.empty()
		? bv_type_for(digits) : "bv[" + width + "]") + ", or as " + known;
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
		&& std::ranges::find(known, family) != known.end())
			return std::string(family) + "["
				+ std::string(name.substr(family.size())) + "]";
	for (const auto& k : known)
		if (one_edit_apart(name, k)) return std::string(k)
			+ (k == "bv" || k == "int" ? "[n]" : k == "float" ? "[e,p]" : "");
	return {};
}

/// A word of a text: its letters, digits and `_`, as offsets of the text.
struct text_word { size_t begin = 0, end = 0; };

/// The words of @p live (live_text::text) that stand for a value or an
/// operator of their own: not a stream or an indexed definition (`o1[t]`), nor
/// the name in a type annotation (`:sbf`), in `<:c>`, or of a member (`x.a`).
inline std::vector<text_word> free_standing_words(std::string_view live,
	size_t begin, size_t end)
{
	auto word_char = [](char c) {
		return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; };
	std::vector<text_word> out;
	end = std::min(end, live.size());
	for (size_t i = begin; i < end; ) {
		if (!word_char(live[i])) { ++i; continue; }
		size_t e = i;
		while (e < live.size() && word_char(live[e])) ++e;
		size_t p = i;
		while (p > 0 && (live[p - 1] == ' ' || live[p - 1] == '\t')) --p;
		const char before = p ? live[p - 1] : ' ';
		if (std::isalpha(static_cast<unsigned char>(live[i]))
			&& before != ':' && !(p == i && before == '.')
			&& (e >= live.size() || live[e] != '['))
				out.push_back({ i, e });
		i = e;
	}
	return out;
}

/// A variable that a quantifier binds: its name, whether a type is written
/// behind it, and the offset behind it and its type.
struct binding { std::string_view name; bool typed; size_t end; };

/// The variables that the quantifiers (`ex`, `all`, `fex`, `fall`) of the text
/// @p t (live_text::text) bind, as x and y of `ex x, y:sbf ...`.
inline std::vector<binding> bindings(std::string_view t) {
	std::vector<binding> out;
	auto blanks = [&t](size_t k) {
		return std::min(t.find_first_not_of(" \t\r\n", k), t.size()); };
	auto word_end = [&t](size_t k) {
		while (k < t.size() && (std::isalnum(static_cast<unsigned char>(t[k]))
			|| t[k] == '_')) ++k;
		return k;
	};
	for (const text_word& q : free_standing_words(t, 0, t.size())) {
		const std::string_view w = t.substr(q.begin, q.end - q.begin);
		if (w != "ex" && w != "all" && w != "fex" && w != "fall") continue;
		for (size_t k = blanks(q.end); k < t.size(); ) {
			const size_t e = word_end(k);
			if (e == k) break;
			out.push_back({ t.substr(k, e - k), false, e });
			k = blanks(e);
			if (k < t.size() && t[k] == ':') {
				k = word_end(blanks(k + 1));
				if (const size_t b = blanks(k); b < t.size() && t[b] == '[')
					k = std::min(t.find(']', b), t.size() - 1) + 1;
				out.back().typed = true;
				out.back().end = k;
				k = blanks(k);
			}
			if (k >= t.size() || t[k] != ',') break;
			k = blanks(k + 1);
		}
	}
	return out;
}

/// Whether a quantifier of the formula @p text binds the variable @p name.
inline bool binds_name(const std::string& text, std::string_view name) {
	const live_text live = scan_live_text(text);
	return std::ranges::any_of(bindings(live.text),
		[name](const binding& b) { return b.name == name; });
}

/**
 * @brief The names that the text @p t (live_text::text) makes its own: a
 * variable that a quantifier binds or that is written with a type, a stream or
 * an indexed definition (`next[t]`), a definition and its parameters
 * (`f(t) := ...`), and a function of several arguments (`implies(x, y)`). Such
 * a name is no word of another language and no step t, whatever it looks like.
 */
inline std::set<std::string_view> own_names(std::string_view t) {
	std::set<std::string_view> names;
	for (const binding& b : bindings(t)) names.insert(b.name);
	// behind a '?' a ':' with a blank beside it is the one of `C ? a : b`
	const size_t choice = std::min(t.find('?'), t.size());
	auto word_char = [](char c) {
		return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; };
	auto blanks = [&t](size_t k) {
		return std::min(t.find_first_not_of(" \t\r\n", k), t.size()); };
	// the brackets not closed yet: the name before each, how many names of
	// `words` came before it, and whether a ',' stands in it
	struct opened { std::string_view name; size_t words; bool several; };
	std::vector<opened> open;
	std::vector<std::string_view> words;
	std::string_view last;	// the word that ends where the scan stands
	for (size_t k = 0; k < t.size(); ) {
		const char c = t[k];
		if (word_char(c)) {
			size_t e = k;
			while (e < t.size() && word_char(t[e])) ++e;
			last = t.substr(k, e - k);
			words.push_back(last);
			const size_t colon = blanks(e);
			const bool typed = t.substr(colon, 1) == ":" && (k < choice
				|| (colon == e && blanks(e + 1) == e + 1));
			if (typed || (e < t.size() && t[e] == '[')) names.insert(last);
			k = e;
			continue;
		}
		if (c == '(' || c == '[')
			open.push_back({ c == '(' ? last : std::string_view(),
				words.size(), false });
		else if (c == ',' && !open.empty()) open.back().several = true;
		else if ((c == ')' || c == ']') && !open.empty()) {
			const opened o = open.back();
			open.pop_back();
			const bool head = t.substr(blanks(k + 1), 2) == ":=";
			if (!o.name.empty() && (o.several || head)) names.insert(o.name);
			if (!o.name.empty() && head) names.insert(words.begin()
				+ static_cast<std::ptrdiff_t>(o.words), words.end());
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
	explicit typed_text_scope(std::string_view text,
		bool (*is_stream)(const std::string&) = nullptr)
		: given{ text, is_stream }, outer(typed_text_now)
	{ typed_text_now = &given; }
	~typed_text_scope() { typed_text_now = outer; }
	typed_text_scope(const typed_text_scope&) = delete;
	typed_text_scope& operator=(const typed_text_scope&) = delete;
private:
	const typed_text given;
	const typed_text* outer;
};

/// The first comparison of t with a number in @p text that stands in no
/// brackets (`t > 3`), written with them; with @p number only the one whose
/// number stands there. "" when there is none, or when t is a variable of the
/// text (own_names). The text holds no run longer than hint_regex_max_run.
inline std::string step_without_brackets(const std::string& text,
	size_t number = std::string::npos)
{
	static const std::regex re_time(
		R"((?:^|[^\w\[.])t\s*(!?=|!?<=?|!?>=?)\s*(\d{1,9})\b)");
	for (auto m = std::sregex_iterator(text.begin(), text.end(), re_time);
		m != std::sregex_iterator(); ++m)
			if (number == std::string::npos
				|| static_cast<size_t>(m->position(2)) == number)
					return own_names(text).contains("t") ? std::string()
						: "[t " + (*m)[1].str() + " " + (*m)[2].str() + "]";
	return {};
}

namespace parse_hint_detail {
inline size_t find_comparison(std::string_view t, size_t from, size_t to);
}

/**
 * @brief The entry of word_slips for the word @p w of the text @p t
 * (live_text::text), or null when it has none, when the name is one of @p own
 * (own_names), or when it is called with values: `next(y)` may be a function
 * that an earlier line defines, while `not(x = 0)` can be none.
 */
inline const word_slip* foreign_word(std::string_view t, const text_word& w,
	const std::set<std::string_view>& own)
{
	const word_slip* s = find_word_slip(t.substr(w.begin, w.end - w.begin));
	if (!s || own.contains(s->word)) return nullptr;
	if (w.end >= t.size() || t[w.end] != '(') return s;
	const size_t last = std::min(t.size(), w.end + 1000);
	size_t k = w.end, depth = 0;
	for (; k < last; ++k)
		if (t[k] == '(') ++depth;
		else if (t[k] == ')' && !--depth) break;
	return parse_hint_detail::find_comparison(t, w.end + 1, k)
		!= std::string_view::npos ? s : nullptr;
}

/// Whether the text @p t (live_text::text) declares the stream @p name, as in
/// `Total : sbf := out console`.
inline bool declares_stream(std::string_view t, std::string_view name) {
	auto name_char = [](char c) {
		return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; };
	auto past_blanks = [&t](size_t k) {
		return std::min(t.find_first_not_of(" \t\r\n", k), t.size()); };
	for (size_t p = t.find(name); p != t.npos; p = t.find(name, p + name.size())) {
		size_t k = p + name.size();
		if ((p > 0 && name_char(t[p - 1])) || (k < t.size() && name_char(t[k])))
			continue;
		k = past_blanks(k);
		// the type, as in `: float[8,24]`
		if (t.substr(k, 1) == ":" && t.substr(k, 2) != ":=") {
			k = past_blanks(k + 1);
			while (k < t.size() && name_char(t[k])) ++k;
			k = past_blanks(k);
			if (t.substr(k, 1) == "[") {
				k = std::min(t.find_first_not_of("0123456789, \t", k + 1),
					t.size());
				if (t.substr(k, 1) != "]") continue;
				k = past_blanks(k + 1);
			}
		}
		if (t.substr(k, 2) != ":=") continue;
		const std::string_view from = t.substr(past_blanks(k + 2));
		for (const std::string_view io : { "in", "out" })
			if (from.starts_with(io) && (from.size() == io.size()
				|| !name_char(from[io.size()]))) return true;
	}
	return false;
}

/// The stream @p name as the grammar reads it before an index when it starts
/// with an operator, which takes no space after it: `H ot` for `Hot`, `always O
/// n` for `alwaysOn`. "" for a name read whole, as `Stop`, `G` alone and `F1` are:
/// what follows the operator starts a name of its own, with a letter.
inline std::string read_behind_operators(std::string_view name) {
	static constexpr auto operators = std::to_array<std::string_view>({
		"sometimes", "always", "historically", "once", "F", "G", "H", "O" });
	std::string out;
	while (true) {
		const auto op = std::ranges::find_if(operators,
			[name](std::string_view w) {
				return name.size() > w.size() && name.starts_with(w)
					&& std::isalpha(static_cast<unsigned char>(
						name[w.size()])); });
		if (op == operators.end()) break;
		out += std::string(*op) + " ";
		name.remove_prefix(op->size());
	}
	return out.empty() ? out : out + std::string(name);
}

/// What to say where a stream @p name is declared whose reads are read
/// otherwise (read_behind_operators), or "".
inline std::string stream_name_note(const std::string& name) {
	const std::string apart = read_behind_operators(name);
	return apart.empty() ? apart : "`" + name + "[t]` is read as `" + apart
		+ "[t]`, since an operator takes no space after it: give the stream a "
			"name that does not start with one";
}

/**
 * @brief The hint for a stream without its step where the parser gave up, when
 * its name holds a T or an F: in `Total = 1` and `openTime = 1` the parser
 * reads the T as the true formula. "" for a word that is no stream of the text
 * @p t (live_text::text) or of the session (typed_text_now), that a quantifier
 * binds, that is being declared, as in `Total sbf := out console`, or that
 * cannot be read at a step either (read_behind_operators).
 */
inline std::string stream_without_step_hint(const std::string& t, size_t stop) {
	auto name_char = [](char c) {
		return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; };
	size_t e = std::min(stop, t.size());
	while (e > 0 && std::isspace(static_cast<unsigned char>(t[e - 1]))) --e;
	while (e < t.size() && name_char(t[e])) ++e;
	size_t b = e;
	while (b > 0 && name_char(t[b - 1])) --b;
	const std::string w = t.substr(b, e - b);
	if (w.size() < 2 || w.find_first_of("TF") == std::string::npos
		|| (e < t.size() && (t[e] == '[' || t[e] == '('))
		|| !read_behind_operators(w).empty()
		|| !(declares_stream(t, w) || (typed_text_now
			&& typed_text_now->is_stream && typed_text_now->is_stream(w)))
		|| std::ranges::any_of(bindings(t),
			[&w](const binding& x) { return x.name == w; })) return {};
	// `Total sbf := out console`, `Total = in console`
	const std::string_view line = std::string_view(t).substr(e,
		std::min(t.find('\n', e), t.size()) - e);
	size_t k = line.find('=');
	if (k != line.npos) {
		k = std::min(line.find_first_not_of(" \t\r", k + 1), line.size());
		size_t end = k;
		while (end < line.size() && name_char(line[end])) ++end;
		if (const std::string_view next = line.substr(k, end - k);
			next == "in" || next == "out") return {};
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
	const live_text live = scan_live_text(std::string(typed_text_now->text));
	auto free = [&names](std::string_view n) {
		return std::ranges::find(names, n) != names.end(); };
	auto is_space = [](char c) {
		return std::isspace(static_cast<unsigned char>(c)) != 0; };
	const std::string_view t = live.text;
	const std::vector<text_word> words = free_standing_words(t, 0, t.size());
	auto name_char = [](char c) {
		return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; };
	// the streams and indexed definitions the text itself reads: `pay[t]`
	std::set<std::string_view> read_at;
	for (size_t k = 0; k < t.size(); ) {
		size_t e = k;
		while (e < t.size() && name_char(t[e])) ++e;
		if (e > k && e < t.size() && t[e] == '[')
			read_at.insert(t.substr(k, e - k));
		k = e + 1;
	}
	auto is_stream = [&read_at](const std::string& w) {
		return read_at.contains(w) || (typed_text_now->is_stream
			&& typed_text_now->is_stream(w)); };
	const std::set<std::string_view> own = own_names(live.text);
	// `ex x x.a = 0`: the member is of no tuple, so x.a is a name of its own.
	// Only a member in the scope of a quantifier that gives no type.
	for (std::set<std::string_view> seen; const binding& x : bindings(t)) {
		if (x.typed || !free(x.name) || !seen.insert(x.name).second) continue;
		size_t depth = 0;
		for (size_t k = x.end; k < std::min(t.size(), x.end + 4000); ++k) {
			if (t[k] == '(' || t[k] == '[') ++depth;
			else if (t[k] == ')' || t[k] == ']') { if (!depth--) break; }
			else if (t[k] == '.' && k + 1 < t.size() && !name_char(t[k + 1]))
				break;
			if (!name_char(t[k])) continue;
			size_t e = k;
			while (e < t.size() && name_char(t[e])) ++e;
			if (t.substr(k, e - k) == x.name && t[k - 1] != '.'
				&& e + 1 < t.size() && t[e] == '.' && name_char(t[e + 1]))
					return "The type of a tuple is written where a quantifier "
						"binds it, as in `ex " + std::string(x.name)
						+ ":K ...`.";
			k = e - 1;
		}
	}
	std::string slip, stream, other;
	for (const text_word& x : words) {
		const std::string w(t.substr(x.begin, x.end - x.begin));
		if (w.size() < 2) continue;
		// one name (charvar off), or a letter with its digits at a time
		bool whole = free(w), spelled = !whole;
		for (size_t i = 0; spelled && i < w.size(); ) {
			size_t e = i + 1;
			while (e < w.size() && std::isdigit(
				static_cast<unsigned char>(w[e]))) ++e;
			spelled = free(std::string_view(w).substr(i, e - i));
			i = e;
		}
		if (!whole && !spelled) continue;
		// `ex x:sbf = 0`, where no formula follows the variable
		if (w == "ex" || w == "all") {
			static const std::regex re_bound(R"(^\s+[A-Za-z]\w{0,64})"
				R"((\s{0,8}:\s{0,8}[A-Za-z]\w{0,64}(\[[\d, ]{0,32}\])?)?)");
			const std::string rest(t.substr(x.end, 256));
			std::smatch m;
			if (!std::regex_search(rest, m, re_bound)) continue;
			// what follows starts no formula: the end, `)`, an operator
			const size_t k = rest.find_first_not_of(" \t\r\n",
				static_cast<size_t>(m.length()));
			const char c = k == rest.npos ? ')' : rest[k];
			const char after = k == rest.npos || k + 1 == rest.size() ? ' '
				: rest[k + 1];
			// `ex x:int[8] -x = y`
			if (c == '-' && (name_char(after) || after == '{'))
				return "The opposite of a value is written `neg(x)`: a `-` "
					"behind `" + w + m.str() + "` subtracts.";
			if (std::string_view(").=&|^+*/%>',?").find(c)
				== std::string_view::npos && !(c == '!' && (after == '='
				|| after == '<' || after == '>')) && !(c == '<'
				&& (after == '=' || is_space(after)))) continue;
			std::string name = m.str().substr(
				m.str().find_first_not_of(" \t\r\n"));
			const std::string bound = name;
			name.resize(std::min(name.find_first_of(": \t\r\n"),
				name.size()));
			return "`" + w + " " + bound + "` stands without its formula, "
				"which names the variable again, as in `" + w + " " + bound
				+ " " + name + " = 0`.";
		}
		const std::string read = whole ? "`" + w + "` is read as a variable"
			: "`" + w + "` is read letter by letter, as a product of "
				"variables (option charvar)";
		if (const word_slip* s = foreign_word(live.text, x, own)) {
			if (slip.empty()) slip = read + ": "
				+ std::string(s->instead) + ".";
		} else if (is_stream(w)) {
			if (stream.empty()) stream = read + ": the stream " + w
				+ " is read at a step, as " + w + "[t].";
		} else if (!whole && w.size() >= 4 && other.empty())
			other = read + ".";
	}
	if (!slip.empty() || !stream.empty()) return slip.empty() ? stream : slip;
	// `o1(t)` is the call of a definition, or a product, with a variable t,
	// and `t > 0` outside brackets compares a variable
	if (free("t") && longest_regex_run(live.text) <= hint_regex_max_run) {
		static const std::regex re_step(R"((\b[A-Za-z]\w{0,64})\(t[-+)])");
		std::smatch m;
		// a name such as `o1` is a stream without a declaration
		static const std::regex re_plain(R"([io]\d+)");
		if (std::regex_search(live.text, m, re_step))
			return is_stream(m[1].str())
				|| std::regex_match(m[1].str(), re_plain)
				? "The value of a stream at a step is written with square "
					"brackets, as " + m[1].str() + "[t]."
				: "If `" + m[1].str() + "` is a stream, its value at step t "
					"is written `" + m[1].str() + "[t]`.";
		if (const std::string step = step_without_brackets(live.text);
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
	const live_text live = scan_live_text(std::string(typed_text_now->text));
	const std::string_view t = live.text;
	const auto past = [&t](size_t k, auto holds) {
		while (k < t.size() && holds(static_cast<unsigned char>(t[k]))) ++k;
		return k;
	};
	const auto blank = [](unsigned char c) { return std::isspace(c) != 0; };
	const auto in_name = [](unsigned char c) {
		return std::isalnum(c) || c == '_'; };
	const std::vector<text_word> words = free_standing_words(t, 0, t.size());
	const std::set<std::string_view> own = own_names(t);
	for (const text_word& x : words) {
		const std::string w(t.substr(x.begin, x.end - x.begin));
		if (w.size() < 2 || w.find(letter) == std::string::npos) continue;
		if (const word_slip* s = foreign_word(t, x, own))
			return "`" + w + "` is no word of Tau: " + std::string(s->instead);
		if (w != "ex" && w != "all") continue;
		const size_t name = past(x.end, blank), end = past(name, in_name);
		const size_t next = past(end, blank);
		if (end > name && (next == t.size() || t[next] == '.')) {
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
	static constexpr auto temporal = std::to_array<std::string_view>({
		"G", "F", "always", "sometimes" });
	static constexpr auto quantifiers = std::to_array<std::string_view>({
		"ex", "all" });
	const live_text live = scan_live_text(std::string(typed_text_now->text));
	const std::string_view t = live.text;
	auto one_of = [](const auto& words, std::string_view w) {
		return std::ranges::find(words, w) != words.end(); };
	auto blanks = [&t](size_t k) {
		return std::min(t.find_first_not_of(" \t\r\n", k), t.size()); };
	auto word = [&t](size_t k) {
		size_t e = k;
		while (e < t.size() && (std::isalnum(static_cast<unsigned char>(t[e]))
			|| t[e] == '_')) ++e;
		return t.substr(k, e - k);
	};
	size_t begin = blanks(0);
	if (const std::string_view w = word(begin);
		!one_of(temporal, w) && !one_of(quantifiers, w))
			begin = blanks(begin + w.size());
	// the operators and quantifiers, and the last variable they bind; none
	// when a temporal operator stands behind it, as in `ex x G x`, since that
	// variable alone under the operator is refused too
	size_t k = begin, unbound = begin;
	std::string_view bound;
	for (std::string_view w = word(k);
		one_of(temporal, w) || one_of(quantifiers, w); w = word(k))
	{
		const bool quantifier = one_of(quantifiers, w);
		if (!quantifier) bound = {};
		k = blanks(k + w.size());
		while (quantifier) {
			if ((bound = word(k)).empty()) return {};
			k = blanks(k + bound.size());
			if (k < t.size() && t[k] == ':') {
				k = blanks(k + 1);
				k = blanks(k + word(k).size());
				if (k < t.size() && t[k] == '[')
					k = blanks(std::min(t.find(']', k), t.size() - 1) + 1);
			}
			if (k >= t.size() || t[k] != ',') break;
			k = blanks(k + 1);
		}
		if (quantifier) unbound = k;
	}
	if (k == begin || k >= t.size() || t[k] == '.') return {};
	const std::set<std::string_view> own = own_names(t);
	for (const text_word& x : free_standing_words(t, k, t.size()))
		if (const word_slip* s = foreign_word(t, x, own))
				return "`" + std::string(s->word) + "` is no word of Tau: "
					+ std::string(s->instead);
	// the first stream read, whose name is no type (`x:bv[8]`), else the
	// variable bound last, else none: a free variable would be refused
	static const std::regex re_read(
		R"((?:^|[^:\s]\s{0,8})\b([A-Za-z]\w{0,64}\[[^\]]{0,32}\]))");
	const std::string rest(t.substr(k, 100));
	std::smatch read;
	const std::string value = std::regex_search(rest, read, re_read)
		? read[1].str() : bound.empty() ? std::string("...")
			: std::string(bound);
	auto head = [&](size_t from) {
		const std::string_view h = t.substr(from, k - from);
		return std::string(h.substr(0, h.find_last_not_of(" \t\r\n") + 1));
	};
	// `ex x G (x = 0)` is refused as well, `G (... = 0)` alone is not
	return "`" + head(begin) + "` takes a formula, and a value follows it: "
		"compare the value, as in `" + (value == "..."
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
	static constexpr auto others = std::to_array<std::string_view>({
		"until", "release", "weak_until", "since", "trigger", "once",
		"historically", "U", "R", "W", "S", "O", "H" });
	const live_text live = scan_live_text(std::string(typed_text_now->text));
	const std::string_view t = live.text;
	const std::vector<text_word> words = free_standing_words(t, 0, t.size());
	const std::set<std::string_view> own = own_names(t);
	// `eventually o1[t] = 0`: the words for an operator or a step alone, since
	// another one (`true`) is not why the time t is loose
	static constexpr auto of_time = std::to_array<std::string_view>({
		"eventually", "finally", "globally", "never", "next", "previous",
		"prev", "unless" });
	for (const text_word& x : words)
		if (const word_slip* s = foreign_word(t, x, own);
			s && std::ranges::find(of_time, s->word) != of_time.end())
			return ". `" + std::string(s->word) + "` is no word of Tau: "
				+ std::string(s->instead);
	text_word only;
	for (const text_word& x : words) {
		const std::string_view w = t.substr(x.begin, x.end - x.begin);
		if (std::ranges::find(others, w) != others.end()) return {};
		if (w != "G" && w != "always" && w != "F" && w != "sometimes")
			continue;
		if (only.end) return {};
		only = x;
	}
	if (!only.end || t.substr(0, only.begin).find('[') != t.npos
		|| t.find("<>") != t.npos || t.find("[]") != t.npos) return {};
	// the first connective beside it, before its bracket closes
	size_t depth = 0;
	for (size_t k = only.end; k + 1 < t.size(); ++k) {
		const char c = t[k], n = t[k + 1];
		if (c == '(' || c == '[') ++depth;
		else if (c == ')' || c == ']') { if (!depth--) break; }
		else if (depth) continue;
		// `G A ? B : C`: the operator ends before the `?`
		else if (c == '?') return {};
		else if (c == '.' && std::isspace(static_cast<unsigned char>(n)))
			break;
		else if (((c == '&' || c == '|' || c == '^') && n == c)
			|| (c == '-' && n == '>') || (c == '<' && n == '-'))
		{
			static const std::regex re_at_t(R"(\[\s*t\b)");
			size_t end = k, inner = 0;
			for (; end < t.size(); ++end)
				if (t[end] == '(' || t[end] == '[') ++inner;
				else if ((t[end] == ')' || t[end] == ']') && !inner--) break;
			if (!std::regex_search(t.begin() + static_cast<std::ptrdiff_t>(k),
				t.begin() + static_cast<std::ptrdiff_t>(end), re_at_t))
					return {};
			const std::string w(t.substr(only.begin, only.end - only.begin));
			const std::string op(t.substr(k,
				t.substr(k, 3) == "<->" ? 3 : 2));
			return ". Here `" + w + "` ends before the `" + op + "`: `" + w
				+ " (... " + op + " ...)` covers both sides";
		}
	}
	return {};
}

namespace parse_hint_detail {

/// "line:col" of the byte at @p off, both from 1.
inline std::string position(const std::string& s, size_t off) {
	size_t line = 1, start = 0;
	for (size_t k = 0; k < off && k < s.size(); ++k)
		if (s[k] == '\n') ++line, start = k + 1;
	return std::to_string(line) + ":" + std::to_string(off - start + 1);
}

/// The operator @p text ends with, the longest spelling first (tau.tgf:
/// wff, bf); "" when it ends with none. `%` also spells a history
/// reference (`hist %`), `'` ends a term, and a single capital letter (G,
/// F, U, ...) is a variable or a constant as well, so none of them is one
/// here.
inline std::string trailing_operator(const std::string& text) {
	static const std::regex re(
		R"((<->|->|<-|!<=|!>=|!<|!>|!\||!\^|!&|<<|>>|<=|>=|!=|:=|&&|\|\||\^\^|<>|\[\]|[=<>+\-*/&|^!]|\b(?:until|release|weak_until|since|trigger|always|sometimes|once|historically|ex|all|fex|fall))\s*$)");
	std::smatch m;
	if (!std::regex_search(text, m, re)) return {};
	return m[1].str();
}

inline bool is_blank(char c) {
	return std::isspace(static_cast<unsigned char>(c)) != 0;
}

/// Where the statement that holds the byte before @p end starts: after the
/// last '.' before it with a space before or after it (tau.tgf cli,
/// definitions).
inline size_t statement_start(std::string_view t, size_t end) {
	for (size_t k = std::min(end, t.size()); k-- > 0; )
		if (t[k] == '.' && ((k + 1 < t.size() && is_blank(t[k + 1]))
			|| (k > 0 && is_blank(t[k - 1])))) return k + 1;
	return 0;
}

/// The offset of the innermost bracket that is open at @p at, or npos.
inline size_t open_bracket(std::string_view t, size_t at, size_t begin) {
	size_t depth = 0;
	for (size_t k = std::min(at, t.size()); k-- > begin; )
		if (t[k] == ')' || t[k] == ']') ++depth;
		else if (t[k] == '(' || t[k] == '[') {
			if (!depth) return k;
			--depth;
		}
	return std::string_view::npos;
}

/// @p t up to @p end without the white space at its end.
inline std::string_view trimmed_to(std::string_view t, size_t end) {
	end = std::min(end, t.size());
	while (end > 0 && is_blank(t[end - 1])) --end;
	return t.substr(0, end);
}

/// The stream read (`pay[t]`, `pay[t-1]:bv[1]`) or the name @p t ends with,
/// or "" when it ends with something else (a bracket, a call, `x'`).
inline std::string last_operand(std::string_view t) {
	static const std::regex re(
		R"(([A-Za-z]\w*(?:\[[^\[\]]{0,32}\])?)(?::\w+(?:\[[^\[\]]{0,16}\])?)?$)");
	// an operand is short: the regex sees the end of the text alone
	const std::string end(t.substr(t.size() - std::min<size_t>(t.size(), 96)));
	std::smatch m;
	return std::regex_search(end, m, re) ? m[1].str() : std::string();
}

/// The first comparison of @p t at @p from or later and before @p to that
/// stands in no bracket opened there, or npos: `=`, `<`, `>` and what starts
/// with one of them or `!`, not a shift, not `<>`, `<->` or `<-` and not the
/// `:=` of a definition.
inline size_t find_comparison(std::string_view t, size_t from, size_t to) {
	size_t depth = 0;
	for (size_t k = from; k < std::min(to, t.size()); ++k) {
		const char c = t[k], n = k + 1 < t.size() ? t[k + 1] : ' ';
		if (c == '(' || c == '[') ++depth;
		else if (c == ')' || c == ']') { if (depth) --depth; }
		else if (depth) continue;
		else if ((c == '<' && n == '<') || (c == '>' && n == '>')) ++k;
		else if ((c == '-' && n == '>') || (c == ':' && n == '=')
			|| (c == '<' && (n == '>' || n == '-'))) ++k;
		else if (c == '=' || c == '<' || c == '>') return k;
	}
	return std::string_view::npos;
}

/// Where the formula starts that @p to stands in: behind the last operator
/// between formulas (`&&`, `->`, `until`, `U`, `C ? A : B`, ...) of @p t from
/// @p from on and before @p to that stands in no bracket opened there; @p from
/// when there is none. A `:` with no blank beside it gives a type.
inline size_t formula_start(std::string_view t, size_t from, size_t to) {
	static constexpr auto words = std::to_array<std::string_view>({ "until",
		"release", "weak_until", "since", "trigger", "U", "R", "W", "S" });
	size_t depth = 0, start = from;
	bool choice = false;
	to = std::min(to, t.size());
	for (size_t k = from; k < to; ++k) {
		const char c = t[k], n = k + 1 < to ? t[k + 1] : ' ';
		if (c == '(' || c == '[') ++depth;
		else if (c == ')' || c == ']') { if (depth) --depth; }
		else if (std::isalnum(static_cast<unsigned char>(c)) || c == '_') {
			size_t e = k;
			while (e < to && (std::isalnum(static_cast<unsigned char>(t[e]))
				|| t[e] == '_')) ++e;
			if (!depth && std::ranges::find(words, t.substr(k, e - k))
				!= words.end()) start = e;
			k = e - 1;
		}
		else if (depth) continue;
		else if (c == '?') choice = true, start = k + 1;
		else if (c == ':' && choice && k > from
			&& (is_blank(t[k - 1]) || is_blank(n))) start = k + 1;
		else if (t.substr(k, 3) == "<->") start = k + 3, k += 2;
		else if ((c == n && (c == '&' || c == '|' || c == '^'))
			|| (c == '-' && n == '>') || (c == '<' && n == '-'))
				start = k + 2, ++k;
	}
	return std::min(start, to);
}

/// Whether @p t ends with an operator that joins or governs formulas.
inline bool is_formula_operator_end(std::string_view t) {
	static const std::regex re(
		R"((?:->|<-|&&|\|\||\^\^|!|\b(?:always|sometimes|until|release|weak_until|since|trigger|once|historically|G|F|U|R|W|S|T|O|H))$)");
	return std::regex_search(std::string(t.substr(t.size()
		- std::min<size_t>(t.size(), 32))), re);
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

/// The place of the last `?` of @p t from @p from to before @p to that stands
/// in no bracket opened there, or npos.
inline size_t last_choice(std::string_view t, size_t from, size_t to) {
	size_t depth = 0, at = std::string_view::npos;
	for (size_t k = from; k < std::min(to, t.size()); ++k)
		if (t[k] == '(' || t[k] == '[') ++depth;
		else if (t[k] == ')' || t[k] == ']') { if (depth) --depth; }
		else if (t[k] == '?' && !depth) at = k;
	return at;
}

/**
 * @brief The hint for an operator, a word or a layout other languages have
 * and Tau has not, at the place where the parser gave up; "" when there is
 * none there.
 *
 * The parser gives up at the first byte no reading of the text goes on with,
 * so each hint follows from that byte and what stands before it: at the
 * second `=` of `x == 1`; at the `>` of `x -> y`, where `x` is a term, since
 * after a formula the `->` would have been read; at the `=` of
 * `x = 1 & y = 0`, where `1 & y` has been read as a term.
 * @param t The text the grammar reads (live_text::text), its uninterpreted
 * constants masked (mask_uconsts).
 * @param stop Where the parser gave up, the size of the text at its end.
 */
inline std::string foreign_syntax_hint(std::string_view t, size_t stop) {
	const auto at = [&t](size_t k) { return k < t.size() ? t[k] : '\0'; };
	const char c = at(stop), next = at(stop + 1);
	const char prev = stop > 0 ? t[stop - 1] : '\0';
	const char prev2 = stop > 1 ? t[stop - 2] : '\0';

	if ((c == '/' && (next == '/' || prev == '/' || next == '*'))
		|| (c == '*' && prev == '/'))
		return "a comment starts with `#`";
	if (c == ';') return "a statement ends with `.`, not with `;`";
	if (c == '>' && prev == '=' && prev2 == '<')
		return "equivalence is written `<->`, and less or equal `<=`";
	if (c == '=' && prev == '=' && prev2 != ':' && prev2 != '!'
		&& prev2 != '<' && prev2 != '>')
			return "equality is written with one `=`, as in `x = 1`";
	if ((c == '=' && next == '>') || (c == '>' && prev == '='
		&& prev2 != '<' && prev2 != '>' && prev2 != '!'))
			return "implication is written `->`, and greater or equal `>=`";
	// `x =< y[t]`: `<y` has been read as the start of a constant `<y:c>`
	{
		size_t k = stop;
		while (k > 0 && (std::isalnum(static_cast<unsigned char>(t[k - 1]))
			|| t[k - 1] == '_' || is_blank(t[k - 1]))) --k;
		if (k > 1 && t[k - 1] == '<' && t[k - 2] == '=')
			return "less or equal is written `<=`";
	}
	if (c == '>' && prev == '<')
		return "`<>` is the operator `sometimes`; not equal is written `!=`";

	const auto word_char = [](char d) {
		return std::isalnum(static_cast<unsigned char>(d)) || d == '_'; };
	const auto word_at = [&](size_t k) {
		while (k < t.size() && is_blank(t[k])) ++k;
		size_t e = k;
		while (e < t.size() && word_char(t[e])) ++e;
		return t.substr(k, e - k);
	};
	const size_t begin = statement_start(t, stop);
	const size_t bracket = open_bracket(t, stop, begin);
	// what stands before the sign at the stop
	const std::string_view ahead = trimmed_to(t, c == '=' && (prev == '!'
		|| prev == '<' || prev == '>') ? stop - 1 : stop);
	const std::string sign = trailing_operator(std::string(
		ahead.substr(ahead.size() - std::min<size_t>(ahead.size(), 32))));
	if (c == '=' && is_blank(prev) && (sign == "<" || sign == ">"
		|| sign == "!" || sign == "!<" || sign == "!>"))
			return "`" + sign + "=` is written without a blank in it";
	// An operator without its operand is the fault (the caller names it), not
	// a word or a comparison before it; the second sign of `&&`, `->` and
	// `<->` goes on with the one the parser read alone.
	const bool goes_on = (c == prev && (c == '&' || c == '|' || c == '^'))
		|| (c == '>' && prev == '-') || (c == '-' && prev == '<');
	const bool missing = !goes_on && !sign.empty();
	// `y = -x`, `abs(-x)`; in the brackets of a stream a `-` belongs to the step
	if (c == '-' && next != '>' && (bracket == std::string_view::npos
			|| t[bracket] != '[')
		&& (!sign.empty() || ahead.ends_with('(') || ahead.ends_with(',')))
	{
		size_t k = stop + 1;
		while (k < t.size() && is_blank(t[k])) ++k;
		if (k < t.size() && (word_char(t[k]) || t[k] == '{' || t[k] == '('
			|| t[k] == '<')) return "the opposite of a value is written "
				"`neg(x)`, and a negative number of a signed type `{-5}`";
	}
	// `y = !x[t]`, `~x[t]`
	const size_t behind = t.find_first_not_of(" \t\r\n", stop + 1);
	if (c == '~' || (c == '!' && behind != t.npos && (word_char(t[behind])
			|| t[behind] == '(' || t[behind] == '{')
		&& ((!sign.empty() && sign != "!") || ahead.ends_with('(')
			|| ahead.ends_with(','))))
	{
		static const std::regex re_operand(R"(^.\s{0,8}([A-Za-z]\w{0,64})"
			R"((?:\[[^\[\]]{0,32}\])?))");
		const std::string rest(t.substr(stop, 128));
		std::smatch m;
		const bool named = std::regex_search(rest, m, re_operand)
			&& at(stop + static_cast<size_t>(m.length())) != '(';
		return "the complement of a value is written `"
			+ (named ? m[1].str() : "x") + "'`, and `!` negates a formula";
	}
	// `x[2t]`, `x[t*2]`, `x[2*t]`; `x:bv[8]` and `(bv[8]) x` have a width there
	if (bracket != std::string_view::npos && t[bracket] == '[' && bracket > 0
		&& word_char(t[bracket - 1]))
	{
		size_t b = bracket;
		while (b > 0 && word_char(t[b - 1])) --b;
		const std::string_view name = t.substr(b, bracket - b);
		const bool width = trimmed_to(t, b).ends_with(':') || name == "bv"
			|| name == "int" || name == "float";
		const std::string_view inside = trimmed_to(t, stop).substr(bracket);
		const char last = inside.back();
		const bool number = std::isdigit(static_cast<unsigned char>(last)) != 0;
		if (!width && (((c == '*' || c == '/') && (number || last == 't'))
			|| (c == 't' && !word_char(next) && (number || last == '*'))))
				return "a step is a number, or `t` plus or minus a number, as "
					"in `x[t-1]`: no multiple of `t`";
	}
	// `ex x, y. x = y`, `ex x: sbf. x = 0`
	if (c == '.' || (is_blank(c) && prev == '.')) {
		static const std::string variable = R"([A-Za-z]\w{0,64})"
			R"((?:\s{0,8}:\s{0,8}[A-Za-z]\w{0,64}(?:\[[\d, ]{0,16}\])?)?)";
		static const std::regex re_bound(R"(\b((?:ex|all)\s{1,8})" + variable
			+ R"((?:\s{0,8},\s{0,8})" + variable + R"(){0,16})\s{0,8}$)");
		const size_t end = c == '.' ? stop : stop - 1,
			start = end - std::min<size_t>(end, 512);
		const std::string bound(t.substr(start, end - start));
		std::smatch m;
		if (std::regex_search(bound, m, re_bound))
			return "the formula of a quantifier follows its variables without "
				"a `.`, as in `" + m[1].str() + " (...)`";
	}
	const bool comparison = c == '=' || c == '<' || c == '>'
		|| (c == '!' && (next == '=' || next == '<' || next == '>'));

	// `x = (c = 1 ? a : b)`: a comparison inside a bracket that stands
	// where a value is expected
	if (comparison && bracket != std::string_view::npos && t[bracket] == '(') {
		static constexpr auto value_ops = std::to_array<std::string_view>({
			"=", "!=", "<", "<=", ">", ">=", "!<", "!<=", "!>", "!>=",
			"+", "-", "*", "/", "&", "|", "^" });
		const std::string_view outside = trimmed_to(t, bracket).substr(begin);
		const std::string op = trailing_operator(std::string(outside));
		// `-(o1[0] = 0)`, alone or behind the command, is the complement of a
		// specification
		std::string_view left = trimmed_to(outside,
			outside.size() - std::min(op.size(), outside.size()));
		left.remove_prefix(std::min(left.find_first_not_of(" \t\r\n"),
			left.size()));
		const bool complement = op == "-" && (left.empty()
			|| left.ends_with("(") || left == word_at(begin));
		if (!complement
			&& std::ranges::find(value_ops, op) != value_ops.end())
		{
			size_t depth = 0;
			for (size_t k = stop; k < t.size(); ++k)
				if (t[k] == '(' || t[k] == '[') ++depth;
				else if (t[k] == ')' || t[k] == ']') {
					if (!depth--) break;
				} else if (t[k] == '?' && !depth)
					return "`C ? A : B` chooses between formulas, not "
						"between values: write `(C ? x = a : x = b)`, not "
						"`x = (C ? a : b)`";
			return "a comparison is a formula, and a value is expected in "
				"the bracket after `" + op + "`";
		}
	}

	// the declaration of a stream: `x[t] := in console`, `x := console`,
	// `x := in file(data.txt)`
	if (c == '=' && prev == ':') {
		const std::string_view way = word_at(stop + 1);
		const std::string name(word_at(begin));
		const size_t end = t.find(name, begin) + name.size();
		const size_t close = t.find(']', end);
		if ((way == "in" || way == "out") && !name.empty()
			&& at(end) == '[' && close >= stop)
				return (close == t.npos ? "the '[' at "
						+ position(std::string(t), end)
						+ " is not closed, and a" : std::string("a"))
					+ " stream is declared by its name, without a step: `"
					+ name + " := " + std::string(way) + " ...`";
		if ((way == "in" || way == "out") && !name.empty()
			&& at(end) == '[')
		{
			// its type, `:sbf` or `:bv[8]`, stands behind the step
			const std::string_view declared = trimmed_to(t, stop - 1);
			const std::string type(declared.substr(
				std::min(declared.find(':', close), declared.size())));
			return "a stream is declared by its name, without a step: `"
				+ name + type + " := " + std::string(way) + " ...`";
		}
	}
	{
		const std::string_view before = trimmed_to(t, stop);
		const std::string_view w = word_at(stop);
		if (before.ends_with(":=") && (w == "console" || w == "file"))
		{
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
	}

	// A word that is an operator elsewhere is a product of letters here, or
	// a variable, and the parser gives up at what follows it. A name the text
	// gives a meaning of its own is neither. In `(x = 0) and (y = 0)` the
	// word stands where the parser gave up.
	const std::set<std::string_view> own = own_names(t);
	size_t word_end = stop;
	if (word_char(c) && !word_char(prev))
		while (word_end < t.size() && word_char(t[word_end])) ++word_end;
	if (!missing)
		for (const text_word& w : free_standing_words(t, begin, word_end))
			if (const word_slip* s = foreign_word(t, w, own))
				return "`" + std::string(s->word) + "` is no word of Tau: "
					+ std::string(s->instead);

	// `[t = 0] o1[t] = 0`: a constraint and what it is about, side by side
	if (ahead.ends_with(']') && !missing
		&& (word_char(c) || c == '(' || c == '[' || c == '!'))
	{
		const size_t open = ahead.rfind('[');
		static const std::regex re_step(
			R"(\[t\s{0,8}(?:!?=|!?<=?|!?>=?)\s{0,8}\d{1,9}\])");
		const std::string held(ahead.substr(open == ahead.npos ? 0 : open)
			.substr(0, 64));
		if (open != ahead.npos && (open == 0 || !word_char(ahead[open - 1]))
			&& std::regex_match(held, re_step))
				return "`" + held + "` is a formula of its own: what holds "
					"then follows `->`, as in `G (" + held + " -> ...)`";
	}

	// `x = 1 & y = 0`: the terms beside a single `&` have been read as one
	// side of the first comparison
	const size_t from = bracket == std::string_view::npos ? begin : bracket + 1;
	// the commands whose arguments are pairs in `[...]`, joined by `,`
	static constexpr auto with_pairs = std::to_array<std::string_view>({
		"s", "subst", "substitute", "i", "inst", "instantiate" });
	const bool pairs = std::ranges::find(with_pairs, word_at(begin))
		!= with_pairs.end();
	if (c == ',' && !missing && !(pairs && bracket == std::string_view::npos)
		&& (bracket == std::string_view::npos || (t[bracket] == '('
		&& (bracket == 0 || !word_char(t[bracket - 1]))))
		&& find_comparison(t, from, stop) != std::string_view::npos)
			return "formulas are joined by `&&` (and) or `||` (or), not by "
				"`,`";
	if (comparison && !missing) {
		const size_t part = formula_start(t, from, stop);
		size_t depth = 0, joined = std::string_view::npos;
		for (size_t k = stop; k-- > part; ) {
			const char d = t[k];
			if (d == ')' || d == ']') ++depth;
			else if (d == '(' || d == '[') --depth;
			else if (depth || (d != '&' && d != '|' && d != '^')) continue;
			else { joined = k; break; }
		}
		if (joined != std::string_view::npos) {
			// the comparison before it
			if (find_comparison(t, part, joined) != std::string_view::npos) {
				const std::string op(1, t[joined]);
				return "`" + op + "` joins the values beside it; two "
					"comparisons are joined by `" + op + op + "`";
			}
		}
	}

	// `(x = 0) & (y = 0)`: a formula stands before the single `&`
	if (missing && (ahead.ends_with("&") || ahead.ends_with("|")
		|| ahead.ends_with("^")))
	{
		const std::string op(1, ahead.back());
		const std::string_view left = trimmed_to(ahead, ahead.size() - 1);
		size_t depth = 0, open = left.size();
		while (left.ends_with(")") && open-- > begin)
			if (left[open] == ')') ++depth;
			else if (left[open] == '(' && !--depth) break;
		if (depth == 0 && open < left.size()
			&& (open == 0 || !word_char(left[open - 1]))
			&& find_comparison(t, open + 1, left.size() - 1)
				!= std::string_view::npos)
					return "`" + op + "` joins values, and a formula stands "
						"before it: formulas are joined by `" + op + op + "`";
	}

	// `T = T`, `(x = y) = (y = x)`, `x = y = z`: a formula has been read, and
	// no comparison goes on from one
	if (comparison && !missing) {
		const std::string_view before = ahead;
		const std::string_view last = before.empty() ? before
			: before.substr(before.size() - 1);
		// a word of its own, and no type (`x:T`) or member (`x.T`)
		const std::string_view left = trimmed_to(before,
			before.size() - last.size());
		const bool letter = before.size() < 2
			|| !(word_char(before[before.size() - 2])
				|| left.ends_with(":") || left.ends_with("."));
		bool formula = (last == "T" || last == "F") && letter;
		if (last == ")") {
			const size_t open = open_bracket(t, before.size() - 1, begin);
			formula = open != std::string_view::npos
				&& (open == 0 || is_blank(t[open - 1]) || t[open - 1] == '(')
				&& find_comparison(t, open + 1, before.size() - 1)
					!= std::string_view::npos;
		}
		if (formula) return "a formula stands before the comparison: two "
			"formulas are compared by `<->`, two values by `=`";
		if (find_comparison(t, formula_start(t, from, before.size()),
			before.size()) != std::string_view::npos)
				return "a comparison has two sides: `a = b = c` is written "
					"`a = b && b = c`, and `&&` joins two comparisons";
	}

	// `[t = 0 && x = 0]`, `[t]`: what stands in brackets of its own, other
	// than the pairs of a substitution
	if (bracket != std::string_view::npos && t[bracket] == '[' && !missing
		&& !pairs && (bracket == 0 || !word_char(t[bracket - 1])))
	{
		static const std::regex re_one(
			R"(\s*(t\s*(?:!?=|!?<=?|!?>=?)\s*\d{1,9})\s*)");
		const std::string inside(t.substr(bracket + 1, std::min(
			t.find(']', bracket), t.size()) - bracket - 1));
		std::smatch one;
		if (std::regex_match(inside, one, re_one))
			return "no blank stands beside the brackets of a comparison of "
				"the step: `[" + one[1].str() + "]`";
		return "`[...]` holds one comparison of the step t with a "
			"number, as in `[t > 0]`; two are joined outside, as in "
			"`[t > 0] && [t < 5]`";
	}

	// `pay[t] -> ...`, `pay[t] && ...`: the operator joins formulas, and the
	// parser would have read it after one
	std::string op;
	if (c == '>' && prev == '-') op = prev2 == '<' ? "<->" : "->";
	else if (c == '-' && prev == '<' && next == '>') op = "<->";
	else if ((c == '&' || c == '|' || c == '^') && prev == c && prev2 != c
		&& next != c) op = std::string(2, c);
	if (!op.empty()) {
		const size_t start = c == '-' ? stop - 1 : stop + 1 - op.size();
		// named only where it is the whole operand
		const std::string_view before = trimmed_to(t, start);
		std::string x = last_operand(before);
		const std::string_view head = trimmed_to(before, before.rfind(x));
		if (!x.empty() && !head.empty() && head.back() != '('
			&& !std::isalpha(static_cast<unsigned char>(head.back()))
			&& !is_formula_operator_end(head)) x.clear();
		return "`" + op + "` joins formulas, and what stands before it is a "
			"value: compare it, as in `" + (x.empty() ? "x" : x) + " = 1`"
			+ (op == "&&" || op == "||" ? ", or join values by `"
				+ op.substr(1) + "`" : "");
	}

	// `... -> pay[t])`: a value where a formula has to stand
	if (c == ')' || c == '.' || c == '\0') {
		const std::string_view before = trimmed_to(t, stop);
		const std::string x = last_operand(before);
		if (x.ends_with(']')) {
			const size_t b = before.rfind(x);
			if (const std::string_view head = trimmed_to(before, b);
				is_formula_operator_end(head))
					return "`" + x + "` is a value, and a formula is expected: "
						"compare it, as in `" + x + " = 1`"
						+ (head.ends_with("&&") || head.ends_with("||")
							? ", or join values by `" + std::string(1,
								head.back()) + "`" : "");
		}
	}

	// `(C ? 1 : 0) = x`: the branches are values; `C ? A`: one is missing
	const size_t choice = missing ? std::string_view::npos
		: last_choice(t, from, stop);
	if (choice != std::string_view::npos
		&& find_comparison(t, from, choice) != std::string_view::npos)
	{
		const std::string_view branches = t.substr(choice + 1,
			stop - choice - 1);
		const bool colon = branches.find(" :") != branches.npos
			|| branches.find(": ") != branches.npos;
		if (colon && branches.find_first_not_of(" \t\r\n"
			"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_0123456789"
			":'[]{}+-*&|^") == branches.npos
			&& free_standing_words(t, choice + 1, stop).size() <= 2)
				return "`C ? A : B` chooses between formulas, not between "
					"values: write `(C ? x = a : x = b)`";
		if (!colon && (c == ')' || c == '\0')
			&& find_comparison(t, choice + 1, stop) != std::string_view::npos)
				return "`C ? A : B` has two branches: with one alone it is "
					"written `C -> A`";
	}
	return {};
}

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
	using parse_hint_detail::is_blank;
	const auto blanks = [&t](size_t k) {
		while (k < t.size() && is_blank(t[k])) ++k;
		return k;
	};
	const auto word_end = [&t](size_t k) {
		while (k < t.size() && (std::isalnum(static_cast<unsigned char>(t[k]))
			|| t[k] == '_')) ++k;
		return k;
	};
	for (const text_word& w : free_standing_words(t, 0, end)) {
		const std::string_view q = t.substr(w.begin, w.end - w.begin);
		if (q != "ex" && q != "all" && q != "fex" && q != "fall") continue;
		size_t at = blanks(w.end), last = word_end(at);
		while (last > at && blanks(last) < t.size()
			&& t[blanks(last)] == ',')
				at = blanks(blanks(last) + 1), last = word_end(at);
		const size_t colon = blanks(last);
		if (last == at || colon + 1 >= end || t[colon] != ':'
			|| !(is_blank(t[colon + 1]) || t[colon + 1] == '(')) continue;
		const size_t next = blanks(colon + 1);
		const std::string_view name = t.substr(next, word_end(next) - next);
		if (is_type(name)) continue;
		size_t behind = blanks(next + name.size());
		if (behind < t.size() && t[behind] == '[')
			behind = blanks(std::min(t.find(']', behind), t.size() - 1) + 1);
		static constexpr auto operators = std::to_array<std::string_view>({
			"G", "F", "T", "always", "sometimes", "once", "historically",
			"ex", "all", "fex", "fall" });
		const std::string_view bound = t.substr(w.end, last - w.end);
		if (!name.empty() && behind > next + name.size() && behind < t.size()
			&& (std::isalpha(static_cast<unsigned char>(t[behind]))
				|| t[behind] == '(')
			&& std::ranges::find(operators, name) == operators.end()
			&& !find_word_slip(name)
			&& std::ranges::none_of(free_standing_words(bound, 0,
				bound.size()), [&](const text_word& x) {
					return bound.substr(x.begin, x.end - x.begin) == name; }))
						continue;
		return "the formula of a quantifier follows its variables without a "
			"`:`, as in `" + std::string(t.substr(w.begin, last - w.begin))
			+ " (...)`";
	}
	return {};
}

/**
 * @brief Analyze the formula text for common mistakes and return a short
 * hint.
 *
 * A hint is given only when it is true of the input as the grammar reads it
 * (scan_live_text: comments, quoted strings and `{ constants }` hold no Tau
 * syntax) and, when the parser's report is passed, of the place where the
 * parser gave up; otherwise the result is empty. The checks, in order,
 * first match wins: a bare numeral other than 0 and 1 beside a bitvector
 * operand, a first word one edit away from a REPL command and followed by an
 * argument (`sta T.`), a bracket that is not closed (the parser stopped at
 * the end) or closes nothing (the parser stopped at it), input that ends
 * with an operator (the parser stopped at the end), an unknown non-numeric
 * type annotation (against the configured pack's type names and the
 * declared ones), and an operand missing right where the parser stopped
 * inside the input (`(x=)`), and a command (a word or a history reference)
 * or, after a definition, a formula in brackets right after a '.' that has
 * no space on either side (`sat x = 0.q`, `sat f(x) := x.(f(y))`), which
 * ends no command. A missing `.` gets no hint: every start symbol that
 * reaches here takes the final `.` as optional, so it never causes a parse
 * error. Pure: no side effects.
 * @tparam node Node type supplying `node::ba::type_names()` and
 * `node::ba::types_joined()`.
 * @param formula Raw formula text that failed to parse.
 * @param declared_types Names of the types the session declared with
 * `type` (aliases, ADTs); they are valid annotations beside the pack's.
 * @param failure Where the parser gave up, when the caller has it.
 * @return A one-line hint, or the empty string.
 */
template <typename node>
inline std::string classify_parse_error(const std::string& formula,
	const std::vector<std::string>& declared_types = {},
	const parse_failure& failure = {})
{
	using parse_hint_detail::position;
	using parse_hint_detail::trailing_operator;
	static const std::regex re_type_ann(R"([\]\}a-zA-Z0-9]:\s*[a-zA-Z]\w*)");
	static const std::regex re_type_extract(R"(:(\w+))");
	// a bv operand beside a bare numeral, as in `o1[t]:bv[8] = 255`
	static const std::regex re_bare_bv_numeral(
		R"(:\s*bv\s*\[\s*(\d+)\s*\]\s*(?:!?=|!?<=?|!?>=?|[-+*/%])\s*(\d+)\b)");

	// The input as the grammar reads it: the text of comments, strings and
	// constants is blank, so a `#` or a bracket inside a constant is no
	// syntax. Hand-scanned, no regex.
	const live_text live = scan_live_text(formula);

	// The regex checks below recurse once per character of a repeated run, so
	// they are skipped for a line with an extreme run (blanking a comment or
	// a constant makes a run of spaces); the checks that scan the line by
	// hand still apply.
	const bool regex_ok = longest_regex_run(formula) <= hint_regex_max_run
		&& longest_regex_run(live.text) <= hint_regex_max_run;
	// The checks that read raw text must not take the `>` closing `<a:b>`
	// or the `:` inside it for syntax. mask_uconsts runs a regex too.
	const std::string code = regex_ok ? mask_uconsts(live.text) : live.text;

	// where the parser gave up, when it said so
	const bool located = failure.offset != std::string::npos;
	const size_t stop = located ? std::min(failure.offset, formula.size())
		: formula.size();
	// trailing whitespace and comments are no input the parser stops at
	const bool at_end = !located || stop >= formula.size()
		|| live.text.find_first_not_of(" \t\r\n", stop) == std::string::npos;

	// Only 0 and 1 are numerals of every algebra; another bv constant is
	// written with its type. Where the parser stopped at a number (behind the
	// 1 of `10`), it is that one.
	if (regex_ok) for (auto it = std::sregex_iterator(code.begin(),
		code.end(), re_bare_bv_numeral);
		it != std::sregex_iterator(); ++it)
	{
		const std::string n = (*it)[2].str();
		const size_t at = static_cast<size_t>(it->position(2));
		if (!at_end && std::isdigit(static_cast<unsigned char>(
			live.text[stop])) && (stop < at || stop >= at + n.size()))
				continue;
		if (n != "0" && n != "1")
		{
			const std::string width = (*it)[1].str();
			if (width.size() < 6 && !fits_width(n, std::stoul(width)))
				return bare_number_note(live.text, n);
			return "a bitvector constant other than 0 and 1 is "
				"written with its type: { " + n + " }:bv[" + width + "]";
		}
	}

	// A misspelled command: the first word is one edit away from a command
	// word and an argument follows it (command_head_of: a word followed by
	// an operator, as in `sta = 0`, starts a formula, not a command; `!F`
	// is an argument). Only where the parser gave up in that first
	// statement: in `sta x = 0. sat T T.` the error is the second one's.
	// An argument that names an option (`ltl-timeout`) asks for `set`.
	{
		const command_head h = command_head_of(formula);
		const bool first_statement = !located
			|| live.text.find('.', h.end) >= stop;
		if (h.argument && first_statement) {
			const std::string word = formula.substr(h.begin,
				h.end - h.begin);
			std::string_view w = near_command_word(word);
			const size_t a = formula.find_first_not_of(" \t", h.end);
			size_t z = a;
			while (z < formula.size() && (std::isalnum(
				static_cast<unsigned char>(formula[z]))
				|| formula[z] == '-')) ++z;
			const std::string_view arg(formula.data() + a, z - a);
			// `ltl-timeout 30`, not the difference in `sta x-y = 0`
			const size_t after = formula.find_first_not_of(" \t", z);
			const bool option_name = arg.find('-') != std::string_view::npos
				&& std::isalpha(static_cast<unsigned char>(arg.front()))
				&& std::isalpha(static_cast<unsigned char>(arg.back()))
				&& (after == std::string::npos || std::string_view(
					"=<>!&|^+*/%'").find(formula[after])
						== std::string_view::npos);
			if (!w.empty() && option_name && word != "set"
				&& one_edit_apart(word, "set")) w = "set";
			if (word == "let") return "a definition is written without "
				"`let`, as in `f(x) := ...`";
			if (!w.empty())
				return "`" + word + "` is not a command; did you mean `"
					+ std::string(w) + "`?";
		}
	}

	// a sign of printed logic: it makes the scan unsure, and the parser stops
	// right at it
	if (located)
		if (std::string h = parse_hint_detail::printed_sign_hint(formula,
			stop); !h.empty()) return h;

	// `run 3 G (...)`: the number of steps without the word
	if (located && live.sure) {
		using parse_hint_detail::is_blank;
		const std::string& text = live.text;
		const size_t begin = parse_hint_detail::statement_start(text, stop);
		size_t k = begin;
		while (k < stop && is_blank(text[k])) ++k;
		const size_t word = k;
		while (k < stop && std::isalpha(static_cast<unsigned char>(text[k])))
			++k;
		const std::string_view w(text.data() + word, k - word);
		while (k < stop && is_blank(text[k])) ++k;
		const size_t number = k;
		while (k < stop && std::isdigit(static_cast<unsigned char>(text[k])))
			++k;
		const std::string n = text.substr(number, k - number);
		while (k < stop && is_blank(text[k])) ++k;
		const char c = stop < text.size() ? text[stop] : '(';
		if ((w == "run" || w == "r") && !n.empty() && k == stop
			&& (std::isalpha(static_cast<unsigned char>(c))
				|| std::string_view("([{!.").find(c) != std::string_view::npos))
			return "the number of steps is followed by the word `steps`: `run "
				+ n + " steps ...`";
	}

	// The parser stopped inside parentheses opened right after a lone `X`
	// or `Y`, as in `G (i1[t] = 1 -> X (o1[t] = 1))`: Tau has no next or
	// previous operator, and `X (` reads as the start of a call, whose
	// argument is no formula. (Without the parentheses, `X o1[t]` reads as
	// a variable conjoined with o1[t]: warn_next_operator_names.)
	if (located && live.sure && stop <= live.text.size()) {
		const std::string& text = live.text;
		std::vector<size_t> open;
		for (size_t i = 0; i < stop; ++i)
			if (text[i] == '(') open.push_back(i);
			else if (text[i] == ')' && !open.empty()) open.pop_back();
		auto word_char = [](char c) {
			return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
		};
		for (auto it = open.rbegin(); it != open.rend(); ++it) {
			size_t k = *it;
			while (k > 0 && (text[k - 1] == ' ' || text[k - 1] == '\t'))
				--k;
			if (k == 0) continue;
			const char op = text[k - 1];
			if ((op != 'X' && op != 'Y')
				|| (k >= 2 && word_char(text[k - 2]))) continue;
			return op == 'X'
				? "X is not an operator: the value of a stream at the "
					"next step is a forward index such as o1[t+1]"
				: "Y is not an operator: the value of a stream at the "
					"previous step is a lookback such as o1[t-1]";
		}
	}

	// A bare numeral other than 0 and 1 where the parser stopped (after the
	// misspelled command: `sot ltl-timeout 30` asks for `set`), with no
	// bitvector operand beside it to give its type (a call's argument, as
	// in `h(1, 2)`): only 0 and 1 are numerals of every algebra. The parser
	// takes the 1 of `10` and stops behind it. Digits inside a name (`x2`,
	// `2x`) are no numeral, and inside an index or `[t > 0]` they stand bare.
	if (located && !at_end && stop < live.text.size()
		&& std::isdigit(static_cast<unsigned char>(live.text[stop])))
	{
		auto digit = [&](size_t k) { return std::isdigit(
			static_cast<unsigned char>(live.text[k])) != 0; };
		size_t b = stop, e = stop;
		while (b > 0 && digit(b - 1)) --b;
		while (e < live.text.size() && digit(e)) ++e;
		// `05` is the number 5
		size_t first = b;
		while (first + 1 < e && live.text[first] == '0') ++first;
		const size_t open = live.text.find_last_of("[]", b);
		const bool in_brackets = open != std::string::npos
			&& live.text[open] == '[';
		auto word_char = [](char c) {
			return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
		};
		const std::string n = live.text.substr(first, e - first);
		if ((b == 0 || !word_char(live.text[b - 1]))
			&& (e >= live.text.size() || !word_char(live.text[e]))
			// `01` is no numeral either
			&& (e - b > 1 || (n != "0" && n != "1")) && !in_brackets)
		{
			if (const std::string step = !regex_ok ? std::string()
				: step_without_brackets(live.text, b); !step.empty())
					return "the step t is compared in square brackets, as in "
						"`" + step + "`";
			// `x mod 3`: the word before the number
			const std::set<std::string_view> own = own_names(live.text);
			if (const auto before = free_standing_words(live.text,
				b - std::min<size_t>(b, 64), b); !before.empty())
					if (const word_slip* s = foreign_word(live.text,
						before.back(), own); s && live.text.find_first_not_of(
							" \t\r\n", before.back().end) == b)
								return "`" + std::string(s->word)
									+ "` is no word of Tau: "
									+ std::string(s->instead);
			return bare_number_note(live.text, n);
		}
	}

	// A bracket that is not closed, or that closes nothing: the parser
	// reports where it gave up (often the end of the input), not where the
	// bracket is. Only the brackets the grammar reads as brackets count
	// (live.text), only when the scan is sure of them, and only when the
	// parser gave up where the bracket makes it give up: at a bracket that
	// closes nothing, or at the end for one that is not closed.
	if (live.sure) {
		const std::string& text = live.text;
		struct opened { char c; size_t at; };
		std::vector<opened> stack;
		// the bracket that closes nothing, or npos
		size_t stray = std::string::npos;
		char wanted = 0;
		for (size_t i = 0; i < text.size() && stray == std::string::npos;
			++i)
		{
			const char c = text[i];
			if (c == '(' || c == '[' || (c == '{'
				&& i == live.unclosed_brace)) stack.push_back({ c, i });
			else if (c == ')' || c == ']') {
				wanted = c == ')' ? '(' : '[';
				if (stack.empty() || stack.back().c != wanted) stray = i;
				else stack.pop_back();
			} else if (c == '}' && std::ranges::find(live.stray_braces, i)
				!= live.stray_braces.end()) wanted = '{', stray = i;
		}
		if (stray != std::string::npos) {
			if (!located || stop == stray)
				return std::string("the '") + text[stray] + "' at "
					+ position(formula, stray) + " closes no '" + wanted
					+ "'";
		} else if (!stack.empty() && at_end)
			return std::string("the '") + stack.back().c + "' at "
				+ position(formula, stack.back().at) + " is not closed";
	}

	// Input that ends with an operator: its operand is missing, and the
	// parser gives up at the end. A trailing ' is the complement, which
	// takes no operand after it.
	if (regex_ok && live.sure && at_end)
		if (const std::string op = trailing_operator(code); !op.empty())
			return "the input ends with '" + op
				+ "', which needs an operand after it";

	// the types the session declared, and those this very text declares
	std::vector<std::string> declared = declared_types;
	if (regex_ok) {
		static const std::regex re_type_decl(R"(\btype\s+([A-Za-z]\w*))");
		for (auto d = std::sregex_iterator(code.begin(), code.end(),
			re_type_decl); d != std::sregex_iterator(); ++d)
				declared.push_back((*d)[1].str());
	}
	// a `:` before the formula of a quantifier; a word that is a type, or was
	// meant for one, makes it a type annotation
	if (located && live.sure) {
		constexpr auto known = node::ba::type_names();
		const auto is_type = [&](std::string_view n) {
			return std::ranges::find(known, n) != known.end()
				|| std::ranges::find(declared, n) != declared.end()
				|| !foreign_type_note(n).empty()
				|| !near_type(n, known).empty()
				|| !near_type(n, declared).empty();
		};
		if (std::string h = quantifier_colon_note(live.text, stop, is_type);
			!h.empty()) return h;
	}

	// Unknown type annotation; the valid names are the configured pack's and
	// the session's declared types, or one declared in this very text.
	// Syntax: {source}:type, variable:type or stream[offset]:type — match
	// }:word, \w:word or ]:word.
	if (regex_ok && std::regex_search(code, re_type_ann)) {
		constexpr auto known_types = node::ba::type_names();
		// Extract all :word occurrences and check each.
		const std::string& s = code;
		auto it = std::sregex_iterator(s.begin(), s.end(), re_type_extract);
		for (; it != std::sregex_iterator(); ++it) {
			std::string t = (*it)[1].str();
			// Numeric colon uses (bv widths, offsets) are not type
			// annotations -- skip them.
			if (!t.empty() && std::isdigit(
				static_cast<unsigned char>(t[0]))) continue;
			if (std::ranges::find(known_types, t) == known_types.end()
				&& std::ranges::find(declared, t) == declared.end())
			{
				std::string near = near_type(t, declared);
				if (near.empty()) near = near_type(t, known_types);
				return "unknown type annotation ':" + t
				     + "' (valid: "
				     + std::string(node::ba::types_joined()) + ")"
				     + (near.empty() ? foreign_type_note(t)
					: "; did you mean " + near + "?");
			}
		}
	}

	if (live.sure && located)
		if (std::string h = stream_without_step_hint(live.text, stop);
			!h.empty()) return h;

	// A word, an operator or a layout of other languages (foreign_syntax_hint)
	if (regex_ok && live.sure && located)
		if (std::string h = parse_hint_detail::foreign_syntax_hint(code, stop);
			!h.empty()) return h;

	// An operand missing inside the input, as in `(x=)`: the parser gave up
	// right after an operator, at a token no operand starts with. A `.`
	// added at the end does not help, so this hint names what is expected
	// and where.
	if (regex_ok && live.sure && located && !at_end) {
		if (const std::string op = trailing_operator(code.substr(0, stop));
			!op.empty())
		{
			static constexpr auto formula_ops = std::to_array<
				std::string_view>({ "&&", "||", "^^", "->", "<->", "<-",
				"[]", "<>", "until", "release", "weak_until", "since",
				"trigger", "always", "sometimes", "once", "historically" });
			static constexpr auto binder_ops = std::to_array<
				std::string_view>({ "ex", "all", "fex", "fall" });
			const bool logical = std::ranges::find(formula_ops, op)
				!= formula_ops.end();
			const bool binder = std::ranges::find(binder_ops, op)
				!= binder_ops.end();
			// A semantic operator as the operand of a formula operator,
			// as in `a && -(b)`: the grammar takes `-`, `&&&` and `|||`
			// only at the top of a specification (`-5` is a literal).
			const auto at = [&](std::string_view w) {
				return code.compare(stop, w.size(), w) == 0; };
			if (logical && ((at("-") && stop + 1 < code.size()
					&& !std::isdigit(static_cast<unsigned char>(
						code[stop + 1])))
				|| at("&&&") || at("|||")))
				return "the semantic operators -, &&& and ||| are "
					"allowed only at the top level of a specification, "
					"not as an operand of '" + op + "' at "
					+ position(formula, stop);
			const std::string what = binder ? "a variable"
				: logical ? "a formula"
				: op == "!" || op == ":=" ? "an operand" : "a term";
			return what + " is expected after '" + op + "' at "
				+ position(formula, stop);
		}
	}

	// A '.' with no space before or after it ends no command (tau.tgf cli;
	// directly before a letter it starts a member path, `x.a`): a command
	// written right after it, as in `sat x = 0.q`, is no part of the term
	// before it, and the parser gives up at its first character. Only a
	// letter (a command word or a name) or a '%' (a history reference) is
	// taken for the start of such a command, and a '(' after a ':=' (the
	// main formula after a definition, `sat f(x) := x.(f(y))`): at a digit
	// (`sat x.1 = 0`), a '(' with no ':=' before it in its command (`x.(a)`,
	// `f(x) := x. x.(a)`) or after a second '.' (`x..a`) the '.' was not
	// meant to end a command, and a space would not mend the line.
	const auto starts_command = [](char c) {
		return std::isalpha(static_cast<unsigned char>(c)) || c == '%';
	};
	const auto is_space = [](char c) {
		return std::isspace(static_cast<unsigned char>(c)) != 0;
	};
	// Where the command (or definition) that holds the byte before @p end
	// starts: after the last '.' before it with a space before or after
	// it, which ends a command or a definition (tau.tgf cli, definitions).
	const auto command_start = [&](size_t end) {
		const std::string& t = live.text;
		for (size_t k = std::min(end, t.size()); k-- > 0; )
			if (t[k] == '.' && ((k + 1 < t.size() && is_space(t[k + 1]))
				|| (k > 0 && is_space(t[k - 1])))) return k + 1;
		return size_t{ 0 };
	};
	if (live.sure && located && !at_end && stop >= 2
		&& stop < live.text.size() && live.text[stop - 1] == '.'
		&& (starts_command(live.text[stop])
			|| (live.text[stop] == '('
				&& live.text.find(":=", command_start(stop - 1))
					< stop))
		&& live.text[stop - 2] != '.'
		&& !std::isspace(static_cast<unsigned char>(live.text[stop - 2])))
			return "the '.' at " + position(formula, stop - 1)
				+ " ends no command: a '.' with no space before or "
				"after it never does (before a letter it starts a "
				"member path, as in x.a); write a space after a '.' "
				"that ends a command";

	return "";
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__PARSE_ERROR_HINT_H__
