// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Library-level parse-error classifier (Q40-UX1).
//
// Post-processes a raw formula string that failed parsing to extract a
// short, actionable hint that callers can show to the user.  Pure header;
// no side effects; no dependencies beyond <algorithm>, <regex>, <string>.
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
	"qelim", "quit", "realizable", "reset", "run", "sat", "select", "set",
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

/// @p text with its strings, # comments and uninterpreted constants
/// (`<a:b>`, `<:c>`) blanked: a comment becomes spaces, a string or a
/// constant becomes letters, so what stands there still reads as an operand.
/// The hints that read raw text (a final operator, a `:word` annotation) must
/// not take a `>` or a `:` of those for syntax. Same length as @p text.
inline std::string mask_literals(std::string text) {
	bool in_string = false, in_comment = false;
	for (size_t i = 0; i < text.size(); ++i) {
		const char c = text[i];
		if (c == '\n') { in_comment = false; continue; }
		if (in_comment) { text[i] = ' '; continue; }
		if (in_string) {
			if (c == '\\' && i + 1 < text.size() && text[i + 1] != '\n')
				text[i] = text[i + 1] = 'a', ++i;
			else {
				if (c == '"') in_string = false;
				text[i] = 'a';
			}
			continue;
		}
		if (c == '"') { in_string = true; text[i] = 'a'; }
		else if (c == '#') { in_comment = true; text[i] = ' '; }
	}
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

/**
 * @brief Analyze the formula text for common mistakes and return a short
 * hint.
 *
 * Returns empty string if no specific hint applies.  The checks, in order,
 * first match wins: a bare numeral other than 0 and 1 beside a bitvector
 * operand, a first word one edit away from a REPL command and followed by an
 * argument (`sta T.`), a bracket that is not closed or closes nothing, input
 * that ends with an operator, an unknown non-numeric type annotation
 * (against the configured pack's type names and the declared ones). A
 * missing `.` gets no hint: every start symbol that reaches here takes the
 * final `.` as optional, so it never causes a parse error. Pure: no side
 * effects.
 * @tparam node Node type supplying `node::ba::type_names()` and
 * `node::ba::types_joined()`.
 * @param formula Raw formula text that failed to parse.
 * @param declared_types Names of the types the session declared with
 * `type` (aliases, ADTs); they are valid annotations beside the pack's.
 * @return A one-line hint, or the empty string.
 */
template <typename node>
inline std::string classify_parse_error(const std::string& formula,
	const std::vector<std::string>& declared_types = {})
{
	static const std::regex re_type_ann(R"([\}a-zA-Z0-9]:\s*[a-zA-Z]\w*)");
	static const std::regex re_type_extract(R"(:(\w+))");
	// a bv operand beside a bare numeral, as in `o1[t]:bv[8] = 255`
	static const std::regex re_bare_bv_numeral(
		R"(:\s*bv\s*\[\s*(\d+)\s*\]\s*(?:!?=|!?<=?|!?>=?|[-+*/%])\s*(\d+)\b)");

	// The regex checks below recurse once per character of a repeated run, so
	// they are skipped for a line with an extreme run; the checks that scan
	// the line by hand still apply.
	const bool regex_ok = longest_regex_run(formula) <= hint_regex_max_run;

	// Only 0 and 1 are numerals of every algebra; another bv constant is
	// written with its type.
	if (regex_ok) for (auto it = std::sregex_iterator(formula.begin(),
		formula.end(), re_bare_bv_numeral);
		it != std::sregex_iterator(); ++it)
	{
		const std::string n = (*it)[2].str();
		if (n != "0" && n != "1")
			return "a bitvector constant other than 0 and 1 is "
				"written with its type: { " + n + " }:bv["
				+ (*it)[1].str() + "]";
	}

	// A misspelled command: the first word is one edit away from a command
	// word and an argument follows it. A word followed by an operator, as in
	// `sta = 0`, starts a formula, not a command.
	{
		const size_t b = formula.find_first_not_of(" \t\r\n");
		size_t e = b;
		while (e < formula.size() && (std::isalpha(
			static_cast<unsigned char>(formula[e])) || formula[e] == '_'))
				++e;
		const size_t n = e < formula.size()
			? formula.find_first_not_of(" \t", e) : std::string::npos;
		const bool argument = b != std::string::npos && e > b
			&& e < formula.size() && (formula[e] == ' ' || formula[e] == '\t')
			&& n != std::string::npos
			&& std::string_view("=!<>&|^+-*/%'.:)").find(formula[n])
				== std::string_view::npos;
		if (argument) {
			const std::string word = formula.substr(b, e - b);
			if (auto w = near_command_word(word); !w.empty())
				return "`" + word + "` is not a command; did you mean `"
					+ std::string(w) + "`?";
		}
	}

	// A bracket that is not closed, or that closes nothing: the parser
	// reports where it gave up (often the end of the input), not where the
	// bracket is. Strings and # comments are skipped.
	{
		struct opened { char c; size_t line, col; };
		std::vector<opened> stack;
		size_t line = 1, col = 0;
		bool in_string = false, in_comment = false;
		auto at = [](size_t l, size_t c) {
			return std::to_string(l) + ":" + std::to_string(c);
		};
		for (size_t i = 0; i < formula.size(); ++i) {
			const char c = formula[i];
			if (c == '\n') { ++line, col = 0, in_comment = false; continue; }
			++col;
			if (in_comment) continue;
			if (in_string) {
				if (c == '\\') ++i, ++col;
				else if (c == '"') in_string = false;
				continue;
			}
			if (c == '"') { in_string = true; continue; }
			if (c == '#') { in_comment = true; continue; }
			if (c == '(' || c == '[' || c == '{')
				stack.push_back({ c, line, col });
			else if (c == ')' || c == ']' || c == '}') {
				const char want = c == ')' ? '(' : c == ']' ? '[' : '{';
				if (stack.empty() || stack.back().c != want)
					return std::string("the '") + c + "' at "
						+ at(line, col) + " closes no '" + want + "'";
				stack.pop_back();
			}
		}
		if (!stack.empty())
			return std::string("the '") + stack.back().c + "' at "
				+ at(stack.back().line, stack.back().col)
				+ " is not closed";
	}

	// The checks below read raw text: a `>` closing `<a:b>`, a `:` inside it
	// or in a string, an operator ending a comment are not syntax.
	// mask_literals runs a regex too, so an extreme run skips it.
	const std::string code = regex_ok ? mask_literals(formula) : formula;

	// Input that ends with an operator: its operand is missing. A trailing
	// ' is the complement, which takes no operand after it.
	{
		static const std::regex re_trailing_op(
			R"((<->|->|<<|>>|<=|>=|!=|:=|&&|\|\||\^\^|[=<>+\-*/%&|^!]|\b(?:until|release|weak_until|since|trigger|always|sometimes|ex|all|fex|fall))\s*$)");
		std::smatch m;
		if (regex_ok && std::regex_search(code, m, re_trailing_op))
			return "the input ends with '" + m[1].str()
				+ "', which needs an operand after it";
	}

	// Unknown type annotation; the valid names are the configured pack's and
	// the session's declared types, or one declared in this very text.
	// Syntax: {source}:type or variable:type — match }:word or \w:word.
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
				     + std::string(node::ba::types_joined()) + ")";
		}
	}

	return "";
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__PARSE_ERROR_HINT_H__
