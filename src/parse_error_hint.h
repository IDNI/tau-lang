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

namespace idni::tau_lang {

/// The REPL's command words of three letters or more (tau.tgf, cli_command).
/// A one- or two-letter alias (h, q, n, s, i, ...) is a variable name too,
/// so a line starting with one is as likely a term, and they are left out.
inline constexpr auto repl_command_words = std::to_array<std::string_view>({
	"clear", "cnf", "definitions", "defs", "disable", "dnf", "enable",
	"explain", "fragment", "get", "help", "hist", "history", "inst",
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

/**
 * @brief Analyze the formula text for common mistakes and return a short
 * hint.
 *
 * Returns empty string if no specific hint applies.  The checks, in order,
 * first match wins: a bare numeral other than 0 and 1 beside a bitvector
 * operand, a first word one edit away from a REPL command and followed by an
 * argument (`sta T.`), a missing trailing `.`
 * on formula-like input (one containing `=`, `always` or `sometimes`), an
 * unknown non-numeric type annotation (against the configured pack's type
 * names). Pure: no side effects.
 * @tparam node Node type supplying `node::ba::type_names()` and
 * `node::ba::types_joined()`.
 * @param formula Raw formula text that failed to parse.
 * @return A one-line hint, or the empty string.
 */
template <typename node>
inline std::string classify_parse_error(const std::string& formula) {
	static const std::regex re_type_ann(R"([\}a-zA-Z0-9]:\s*[a-zA-Z]\w*)");
	static const std::regex re_type_extract(R"(:(\w+))");
	// a bv operand beside a bare numeral, as in `o1[t]:bv[8] = 255`
	static const std::regex re_bare_bv_numeral(
		R"(:\s*bv\s*\[\s*(\d+)\s*\]\s*(?:!?=|!?<=?|!?>=?|[-+*/%])\s*(\d+)\b)");

	// Only 0 and 1 are numerals of every algebra; another bv constant is
	// written with its type.
	{
		std::smatch m;
		if (std::regex_search(formula, m, re_bare_bv_numeral)) {
			const std::string n = m[2].str();
			if (n != "0" && n != "1")
				return "a bitvector constant other than 0 and 1 is "
					"written with its type: { " + n + " }:bv["
					+ m[1].str() + "]";
		}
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

	// Missing trailing dot, only when the input looks like a formula/spec
	// (contains '=' or a temporal keyword), so a misspelled REPL command
	// does not get this hint.
	{
		std::string trimmed = formula;
		size_t end = trimmed.find_last_not_of(" \t\r\n");
		bool formula_like = formula.find('=') != std::string::npos
			|| formula.find("always") != std::string::npos
			|| formula.find("sometimes") != std::string::npos;
		if (formula_like && end != std::string::npos
			&& trimmed[end] != '.')
			return "missing spec terminator '.' at end of formula";
	}

	// Unknown type annotation; the valid names are the configured pack's.
	// Syntax: {source}:type or variable:type — match }:word or \w:word.
	if (std::regex_search(formula, re_type_ann)) {
		constexpr auto known_types = node::ba::type_names();
		// Extract all :word occurrences and check each.
		std::string s = formula;
		auto it = std::sregex_iterator(s.begin(), s.end(), re_type_extract);
		for (; it != std::sregex_iterator(); ++it) {
			std::string t = (*it)[1].str();
			// Numeric colon uses (bv widths, offsets) are not type
			// annotations -- skip them.
			if (!t.empty() && std::isdigit(
				static_cast<unsigned char>(t[0]))) continue;
			if (std::ranges::find(known_types, t) == known_types.end())
				return "unknown type annotation ':" + t
				     + "' (valid: "
				     + std::string(node::ba::types_joined()) + ")";
		}
	}

	return "";
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__PARSE_ERROR_HINT_H__
