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
/// same letters are one element, and a name is what was probably meant. Empty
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
	for (size_t b = open + 1; b < close; ) {
		if (!letter(b)) { ++b; continue; }
		size_t e = b;
		while (e < close && letter(e)) ++e;
		if (e - b >= 4) {
			const std::string word(text.substr(b, e - b));
			std::string product;
			for (char c : word)
				product += (product.empty() ? "" : " & ") + std::string(1, c);
			return "`" + word + "` in an sbf constant is read letter by "
				"letter, as " + product + ", so another word of the same "
				"letters is the same element; `set charvar off` reads a "
				"word as one name";
		}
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
	// the declarations of the text itself: `pay : bv[1] := in console`
	auto reads_or_declares = [&live](const std::string& w) {
		const std::string_view t = live.text;
		for (size_t at = t.find(w); at != t.npos; at = t.find(w, at + 1)) {
			const size_t e = at + w.size();
			if (at > 0 && (std::isalnum(static_cast<unsigned char>(
				t[at - 1])) || t[at - 1] == '_')) continue;
			if (e < t.size() && t[e] == '[') return true;
		}
		return false;
	};
	std::string slip, stream, other;
	for (const text_word& x : free_standing_words(live.text, 0,
		live.text.size()))
	{
		const std::string w = live.text.substr(x.begin, x.end - x.begin);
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
		const std::string read = whole ? "`" + w + "` is read as a variable"
			: "`" + w + "` is read letter by letter, as a product of "
				"variables (option charvar)";
		if (const word_slip* s = find_word_slip(w)) {
			if (slip.empty()) slip = read + ": "
				+ std::string(s->instead) + ".";
		} else if (reads_or_declares(w) || (typed_text_now->is_stream
			&& typed_text_now->is_stream(w)))
		{
			if (stream.empty()) stream = read + ": the stream " + w
				+ " is read at a step, as " + w + "[t].";
		} else if (!whole && w.size() >= 4 && other.empty())
			other = read + ".";
	}
	if (!slip.empty() || !stream.empty()) return slip.empty() ? stream : slip;
	// `o1(t)` is the call of a definition, or a product, with a variable t
	if (free("t")) {
		static const std::regex re_step(R"((\b[A-Za-z]\w{0,64})\(t[-+)])");
		std::smatch m;
		if (longest_regex_run(live.text) <= hint_regex_max_run
			&& std::regex_search(live.text, m, re_step))
				return "The value of a stream at a step is written with "
					"square brackets, as " + m[1].str() + "[t].";
	}
	return other;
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
/// with one of them or `!`, not a shift.
inline size_t find_comparison(std::string_view t, size_t from, size_t to) {
	size_t depth = 0;
	for (size_t k = from; k < std::min(to, t.size()); ++k) {
		const char c = t[k], n = k + 1 < t.size() ? t[k + 1] : ' ';
		if (c == '(' || c == '[') ++depth;
		else if (c == ')' || c == ']') { if (depth) --depth; }
		else if (depth) continue;
		else if ((c == '<' && n == '<') || (c == '>' && n == '>')) ++k;
		else if ((c == '-' && n == '>')) ++k;
		else if (c == '=' || c == '<' || c == '>') return k;
	}
	return std::string_view::npos;
}

/// Whether @p t ends with an operator that joins or governs formulas.
inline bool is_formula_operator_end(std::string_view t) {
	static const std::regex re(
		R"((?:->|<-|&&|\|\||\^\^|!|\b(?:always|sometimes|until|release|weak_until|since|trigger|once|historically|G|F|U|R|W|S|T|O|H))$)");
	return std::regex_search(std::string(t.substr(t.size()
		- std::min<size_t>(t.size(), 32))), re);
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

	if ((c == '/' && (next == '/' || prev == '/')))
		return "a comment starts with `#`";
	if (c == ';') return "a statement ends with `.`, not with `;`";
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

	const size_t begin = statement_start(t, stop);
	const size_t bracket = open_bracket(t, stop, begin);
	const bool comparison = c == '=' || c == '<' || c == '>'
		|| (c == '!' && (next == '=' || next == '<' || next == '>'));

	// `x = (c = 1 ? a : b)`: a comparison inside a bracket that stands
	// where a value is expected
	if (comparison && bracket != std::string_view::npos && t[bracket] == '(') {
		static constexpr auto value_ops = std::to_array<std::string_view>({
			"=", "!=", "<", "<=", ">", ">=", "!<", "!<=", "!>", "!>=",
			"+", "-", "*", "/", "&", "|", "^" });
		const std::string op = trailing_operator(
			std::string(trimmed_to(t, bracket).substr(begin)));
		if (std::ranges::find(value_ops, op) != value_ops.end()) {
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

	// A word that is an operator elsewhere is a product of letters here, or
	// a variable, and the parser gives up at what follows it.
	for (const text_word& w : free_standing_words(t, begin, stop))
		if (const word_slip* s = find_word_slip(
			t.substr(w.begin, w.end - w.begin)))
				return "`" + std::string(s->word) + "` is no word of Tau: "
					+ std::string(s->instead);

	// `x = 1 & y = 0`: the terms beside a single `&` have been read as one
	// side of the first comparison
	const size_t from = bracket == std::string_view::npos ? begin : bracket + 1;
	if (comparison) {
		size_t depth = 0, joined = std::string_view::npos;
		for (size_t k = stop; k-- > from; ) {
			const char d = t[k];
			if (d == ')' || d == ']') ++depth;
			else if (d == '(' || d == '[') --depth;
			else if (depth || (d != '&' && d != '|' && d != '^')) continue;
			else if (k > from && t[k - 1] == d) break; // `&&`, `||`, `^^`
			else { joined = k; break; }
		}
		if (joined != std::string_view::npos) {
			// the comparison before it, after the last connective
			size_t part = from;
			for (size_t k = joined; k-- > from + 1; )
				if ((t[k] == t[k - 1] && (t[k] == '&' || t[k] == '|'
						|| t[k] == '^'))
					|| (t[k] == '>' && t[k - 1] == '-')) {
						part = k + 1; break; }
			if (find_comparison(t, part, joined) != std::string_view::npos) {
				const std::string op(1, t[joined]);
				return "`" + op + "` joins the values beside it; two "
					"comparisons are joined by `" + op + op + "`";
			}
		}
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
			"value: compare it, as in `" + (x.empty() ? "x" : x) + " = 1`";
	}

	// `... -> pay[t])`: a value where a formula has to stand
	if (c == ')' || c == '.' || c == '\0') {
		const std::string_view before = trimmed_to(t, stop);
		const std::string x = last_operand(before);
		if (x.ends_with(']')) {
			const size_t b = before.rfind(x);
			if (is_formula_operator_end(trimmed_to(before, b)))
				return "`" + x + "` is a value, and a formula is expected: "
					"compare it, as in `" + x + " = 1`";
		}
	}
	return {};
}

} // namespace parse_hint_detail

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
	// written with its type.
	if (regex_ok) for (auto it = std::sregex_iterator(code.begin(),
		code.end(), re_bare_bv_numeral);
		it != std::sregex_iterator(); ++it)
	{
		const std::string n = (*it)[2].str();
		if (n != "0" && n != "1")
			return "a bitvector constant other than 0 and 1 is "
				"written with its type: { " + n + " }:bv["
				+ (*it)[1].str() + "]";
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
			if (!w.empty())
				return "`" + word + "` is not a command; did you mean `"
					+ std::string(w) + "`?";
		}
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
	// in `h(1, 2)`): only 0 and 1 are numerals of every algebra. Digits
	// inside a name (`x2`, `2x`) are no numeral.
	if (located && !at_end && stop < live.text.size()
		&& std::isdigit(static_cast<unsigned char>(live.text[stop])))
	{
		size_t e = stop;
		while (e < live.text.size() && std::isdigit(
			static_cast<unsigned char>(live.text[e]))) ++e;
		auto word_char = [](char c) {
			return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
		};
		const std::string n = live.text.substr(stop, e - stop);
		if ((stop == 0 || !word_char(live.text[stop - 1]))
			&& (e >= live.text.size() || !word_char(live.text[e]))
			&& n != "0" && n != "1")
				return "only 0 and 1 are written bare: another constant "
					"is written in braces with its type, as { " + n
					+ " }:bv[8], or as { " + n + " } beside a "
					"stream or a constant whose type is known";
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

	// Unknown type annotation; the valid names are the configured pack's and
	// the session's declared types, or one declared in this very text.
	// Syntax: {source}:type, variable:type or stream[offset]:type — match
	// }:word, \w:word or ]:word.
	if (regex_ok && std::regex_search(code, re_type_ann)) {
		constexpr auto known_types = node::ba::type_names();
		// Extract all :word occurrences and check each.
		static const std::regex re_type_decl(R"(\btype\s+([A-Za-z]\w*))");
		std::vector<std::string> declared = declared_types;
		for (auto d = std::sregex_iterator(code.begin(), code.end(),
			re_type_decl); d != std::sregex_iterator(); ++d)
				declared.push_back((*d)[1].str());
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
				return "unknown type annotation ':" + t
				     + "' (valid: "
				     + std::string(node::ba::types_joined()) + ")"
				     + foreign_type_note(t);
		}
	}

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
