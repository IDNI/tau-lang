// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// What to say to a user whose line Tau took for something else than was
// meant: a line stored as a formula because no command is spelled that way,
// and a name that no option has. Pure functions of the text, like the hints of
// parse_error_hint.h.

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

/// The command that @p word, which is none, was probably meant for, or "".
inline std::string_view meant_command(std::string_view word) {
	const auto it = std::ranges::find(foreign_commands, word,
		&foreign_command::word);
	return it != foreign_commands.end() ? it->command
		: near_command_word(word);
}

/**
 * @brief What to say about the line @p text that was stored as a formula or a
 * term although its first word is a command, or nearly one; "" for a line
 * that begins with neither.
 *
 * Such a line is a formula: `satt x = 0` compares a product of variables with
 * 0. Only a first word that stands alone, or is followed by what can start
 * an argument (command_head_of), was probably meant for a command: `sat = 0`
 * and `set' & x` are not.
 */
inline std::string stored_line_note(std::string_view text) {
	const command_head h = command_head_of(text);
	const std::string word(text.substr(h.begin, h.end - h.begin));
	const bool alone = text.find_first_not_of(" \t\r\n.", h.end)
		== std::string_view::npos;
	if (word.empty() || (!h.argument && !alone)) return {};
	if (std::ranges::find(repl_command_words, word)
		== repl_command_words.end())
	{
		std::string meant(meant_command(word));
		// a word of three letters is a term somebody may have meant (`fun`),
		// unless it is the command with its letters swapped (`sta`)
		if (word.size() == 3 && std::ranges::find(foreign_commands, word,
			&foreign_command::word) == foreign_commands.end()
			&& !std::ranges::is_permutation(word, meant)) meant.clear();
		if (word == "let") return "stored as a formula or term: a definition "
			"is written `f(x) := ...`";
		return meant.empty() ? std::string() : "stored as a formula or term: `"
			+ word + "` is no command; did you mean `" + meant + "`?";
	}
	const std::string stored = "stored as a formula or term, not run as the "
		"command `" + word + "`: ";
	if (alone) return stored + "it takes an argument (`help " + word + "`)";
	const size_t a = text.find_first_not_of(" \t", h.end);
	size_t z = a;
	while (z < text.size() && !std::isspace(static_cast<unsigned char>(
		text[z])) && text[z] != '=' && text[z] != '<' && text[z] != '>')
			++z;
	const std::string argument(text.substr(a, z - a));
	const bool one_word = text.find_first_not_of(" \t\r\n.", z)
		== std::string_view::npos;
	if (word == "help" && (!one_word || std::ranges::find(
		repl_command_words, argument) != repl_command_words.end()))
			return stored + "`help` takes one command, as in `help sat`";
	if (word == "help") return stored + "there is no help on `" + argument
		+ "` (`help` lists the commands)";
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

/**
 * @brief The hint for a specification that was refused because the line or
 * the statement at @p stop is a command of the REPL, as `sat G (...)` in a
 * file is; "" when it is none. When @p stop is npos the text has parsed, and
 * `set z = 0` in it is a formula: then a line is a command only when it is a
 * statement of words alone, as `set charvar off`, a product of variables.
 */
inline std::string command_in_specification_note(const std::string& text,
	size_t stop)
{
	const live_text live = scan_live_text(text);
	const std::string_view t = live.text;
	const bool known = stop < t.size();
	const std::string_view before = t.substr(0, known ? stop : t.size());
	std::vector<size_t> starts{ 0 };
	for (size_t k = 0; k + 1 < before.size(); ++k)
		if ((t[k] == '.' && std::isspace(static_cast<unsigned char>(t[k + 1])))
			|| (!known && t[k] == '\n')) starts.push_back(k + 1);
	if (known) starts = { before.rfind('\n') + 1, starts.back() };
	static constexpr std::string_view blank = " \t\r\n";
	auto word_char = [](char c) {
		return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; };
	// neither what stands before the line nor what follows it goes on with it
	auto words_alone = [&](size_t begin) {
		const size_t p = begin ? t.find_last_not_of(blank, begin - 1)
			: std::string_view::npos;
		if (p != std::string_view::npos && !word_char(t[p])
			&& std::string_view(".)]}'").find(t[p]) == std::string_view::npos)
				return false;
		size_t e = begin;
		while (e < t.size() && (word_char(t[e]) || t[e] == ' '
			|| t[e] == '\t')) ++e;
		if (e < t.size() && t[e] == '.') return true;
		const size_t n = t.find_first_not_of(blank, e);
		return n == std::string_view::npos
			|| (n > e && (word_char(t[n]) || t[n] == '('));
	};
	for (const size_t from : starts) {
		const std::string_view at = t.substr(from);
		const command_head h = command_head_of(at);
		const std::string word(at.substr(h.begin, h.end - h.begin));
		if (word.size() > 2 && h.argument && std::ranges::find(
			repl_command_words, word) != repl_command_words.end()
			&& (known || words_alone(from + h.begin)))
				return "`" + word + "` is a command of the REPL, and a "
					"specification holds formulas only: " + (word == "set"
						? "an option is given beside the file, as in "
							"`tau --time-limit 5 FILE`"
						: "`tau -e \"" + word + " ...\"` runs the command");
	}
	return {};
}

/**
 * @brief The names of @p known that @p name, which is none of them, may have
 * been meant for, at most three: those one edit away, else those that hold
 * the name, else a part of it of four letters or more (`time-out`).
 * @param known The names there are, in the order they are shown.
 */
inline std::vector<std::string> like_names(std::string_view name,
	const std::vector<std::string>& known)
{
	std::vector<std::string> out;
	auto take = [&](auto&& like) {
		for (const auto& k : known) if (out.size() < 3 && like(k))
			out.push_back(k);
	};
	take([&](const std::string& k) { return one_edit_apart(name, k); });
	if (out.empty() && name.size() >= 3) take([&](const std::string& k) {
		return k.find(name) != std::string::npos; });
	for (size_t b = 0; out.empty() && b < name.size(); ) {
		const size_t e = std::min(name.find_first_of("-_", b), name.size());
		const std::string_view part = name.substr(b, e - b);
		if (part.size() >= 4 && part.size() < name.size())
			take([&](const std::string& k) {
				return k.find(part) != std::string::npos; });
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
