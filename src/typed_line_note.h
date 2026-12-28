// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Advice about a line that was stored, a command in a file or an unknown option.

#ifndef __IDNI__TAU__TYPED_LINE_NOTE_H__
#define __IDNI__TAU__TYPED_LINE_NOTE_H__

#include "parse_error_hint.h"

namespace idni::tau_lang {

/// A word that other programs take for a command, and the command of Tau
/// that does it.
struct foreign_command { std::string_view word, command; };
inline constexpr auto foreign_commands = std::to_array<foreign_command>({
	{ "exit", "quit" }, { "bye", "quit" }, { "logout", "quit" },
	{ "check", "sat" }, { "satisfiable", "sat" }, { "prove", "valid" },
	{ "tautology", "valid" }, { "simplify", "normalize" },
	{ "execute", "run" }, { "start", "run" }, { "continue", "run" },
	{ "resume", "run" }, { "step", "run" }, { "next", "run" } });

// A three-letter word can be an ordinary term (`fun`). Only suggest
// a transposition (`sta`) or a known command from another language.
inline std::string_view meant_command(std::string_view word) {
	const auto it = std::ranges::find(foreign_commands, word, &foreign_command::word);
	if (it != foreign_commands.end()) return it->command;
	const auto guess = command_correction(word);
	if (word.size() == 3 && !std::ranges::is_permutation(word, guess)) return {};
	return guess;
}

// `satt x = 0` compares a product with zero. Suggest a command only
// for a word alone or with a possible argument, never for `sat = 0`.
inline std::string stored_line_note(std::string_view text) {
	using namespace parse_hint_detail;
	const command_head h = command_head_of(text);
	auto ends = [&](size_t i) { return text.find_first_not_of(" \t\r\n.", i) == text.npos; };
	const bool alone = ends(h.end);
	if (!h || (!h.argument && !alone)) return {};
	const auto spelling = h.in(text);
	if (!is_command_word(spelling)) {
		if (spelling == "let") return "stored as a formula or term: a definition "
			"is written `f(x) := ...`";
		const auto meant = meant_command(spelling);
		if (meant.empty()) return {};
		return "stored as a formula or term: `" + std::string(spelling)
			+ "` is no command; did you mean `" + std::string(meant) + "`?";
	}
	const std::string word(spelling);
	const std::string stored = "stored as a formula or term, not run as the "
		"command `" + word + "`: ";
	if (alone) return stored + "it takes an argument (`help " + word + "`)";
	const size_t z = past(text, h.argument, [](char c) {
		return !is_space(c) && !one_of(c, "=<>"); });
	const std::string argument(text.substr(h.argument, z - h.argument));
	const bool one_word = ends(z);
	if (word == "help") {
		if (!one_word || is_command_word(argument))
			return stored + "`help` takes one command, as in `help sat`";
		return stored + "there is no help on `" + argument + "` (`help` lists the commands)";
	}
	if (word == "set" && one_word) return stored + "`set " + argument
		+ "` gives no value, as `set " + argument + " <value>` does (`get` "
		"lists the options and their values)";
	// `sat %1 = 0` is the remainder of `sat` by 1
	if (argument.size() > 1 && argument.front() == '%' && !one_word)
		return stored + "an entry such as " + argument + " is a whole formula "
			"or argument, as in `" + word + " " + argument + "`, not a value "
			"in one";
	return stored + "its argument does not fit (`help " + word + "`)";
}

// Where the parser stopped at @p stop, or npos for a text that has parsed.
// In a parsed specification only a statement of words alone, such as
// `set charvar off`, suggests a command. `set z = 0` is a formula.
inline std::string command_in_specification_note(const std::string& text,
	size_t stop)
{
	const live_text live = scan_live_text(text);
	const std::string_view t = live.text;
	const bool known = stop < t.size();
	using namespace parse_hint_detail;
	constexpr std::string_view blank = " \t\r\n";
	// The words must not continue an expression on either side.
	auto words_alone = [&](size_t begin) {
		const size_t p = begin ? t.find_last_not_of(blank, begin - 1) : t.npos;
		if (p != t.npos && !in_word(t[p]) && !one_of(t[p], ".)]}'")) return false;
		const size_t e = past(t, begin, [](char c) { return in_word(c) || horizontal(c); });
		if (byte_at(t, e) == '.') return true;
		const size_t n = blanks(t, e);
		return n == t.size() || (n > e && (in_word(t[n]) || t[n] == '('));
	};
	auto note = [&](size_t start) -> std::string {
		const auto line = t.substr(start);
		const auto h = command_head_of(line);
		if (!h.argument || !is_command_word(h.in(line))
			|| (!known && !words_alone(start + h.begin))) return {};
		const std::string word(h.in(line));
		return "`" + word + "` is a command of the REPL, and a "
			"specification holds formulas only: " + (word == "set"
				? "an option is given beside the file, as in `tau --time-limit 5 FILE`"
				: "`tau -e \"" + word + " ...\"` runs the command");
	};
	// On failure the line takes priority over the enclosing statement.
	if (known) {
		if (auto h = note(t.substr(0, stop).rfind('\n') + 1); !h.empty()) return h;
		for (size_t i = stop; i > 1; --i)
			if (t[i - 2] == '.' && is_space(t[i - 1])) return note(i - 1);
		return note(0);
	}
	// In a parsed text try the starts in source order, skipping blank lines.
	for (size_t i = 0; i < t.size(); ) {
		i = blanks(t, i);
		if (auto h = note(i); !h.empty()) return h;
		while (i < t.size()) {
			const char c = t[i++];
			if (c == '\n' || (c == '.' && is_space(byte_at(t, i)))) break;
		}
	}
	return {};
}

// Keep the first three in display order. A close spelling wins over
// a substring, then try the parts of a name such as `time-out`.
inline std::vector<std::string> like_names(std::string_view name,
	const std::vector<std::string>& known)
{
	std::vector<std::string> out;
	auto take = [&](auto&& like) {
		for (const auto& k : known) if (like(k)) {
			out.push_back(k);
			if (out.size() == 3) break;
		}
	};
	auto containing = [&](std::string_view part) {
		take([&](const std::string& k) { return k.contains(part); });
	};
	take([&](const std::string& k) { return one_edit_apart(name, k); });
	if (out.empty() && name.size() >= 3) containing(name);
	for (size_t b = 0; out.empty() && b < name.size(); ) {
		const size_t e = std::min(name.find_first_of("-_", b), name.size());
		const std::string_view part = name.substr(b, e - b);
		if (part.size() >= 4 && part.size() < name.size()) containing(part);
		b = e + 1;
	}
	return out;
}

/// The hint after the refusal of the option name @p name: the names like it
/// (like_names), or where the names are listed.
inline std::string unknown_option_hint(std::string_view name,
	const std::vector<std::string>& known, std::string_view listed_by)
{
	std::string list;
	for (const auto& k : like_names(name, known))
		list += (list.empty() ? "`" : ", `") + k + "`";
	return list.empty() ? "`" + std::string(listed_by) + "` lists the options"
		: "did you mean " + list + "?";
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__TYPED_LINE_NOTE_H__
