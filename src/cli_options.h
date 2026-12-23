// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file cli_options.h
 * @brief The options of the tau executable and of a compiled artifact's own
 * main.
 *
 * The tau executable declares @ref tau_cli_option_set and @ref tau_surfaces
 * with @ref declare_program_options. The main that `tau gen` emits
 * (tau_compile.tmpl.h) declares @ref tau_artifact_option_set and
 * @ref tau_artifact_surfaces the same way. Both parse their command line with
 * `options().parse_args()`.
 */

#ifndef __IDNI__TAU__CLI_OPTIONS_H__
#define __IDNI__TAU__CLI_OPTIONS_H__

#include <algorithm>
#include <string>
#include <utility>
#include <variant>
#include <vector>
#include <boost/log/trivial.hpp>

#include "utility/options.h"
#include "tau_diagnostics.h"

namespace idni::tau_lang {

/// The `severity` words: `trace`, `debug`, `info`, `warning` and `error`.
/// Any other word is an error. Each level reads back as its own word.
struct severity_codec {
	using level = boost::log::trivial::severity_level;
	option_value to_value(level s) const {
		switch (s) {
		case boost::log::trivial::trace: return std::string("trace");
		case boost::log::trivial::debug: return std::string("debug");
		case boost::log::trivial::info: return std::string("info");
		case boost::log::trivial::warning: return std::string("warning");
		case boost::log::trivial::error: return std::string("error");
		// fatal, the one level left, which no word sets
		default: return std::string("fatal");
		}
	}
	result<level> from_value(const option_value& v) const {
		result<level> r;
		const auto* text = std::get_if<std::string>(&v);
		if (!text) return r.with_error(code::type_error,
			parser_strings::messages::option_value_kind);
		if (*text == "trace") return r.with_value(boost::log::trivial::trace);
		if (*text == "debug") return r.with_value(boost::log::trivial::debug);
		if (*text == "info") return r.with_value(boost::log::trivial::info);
		if (*text == "warning")
			return r.with_value(boost::log::trivial::warning);
		if (*text == "error") return r.with_value(boost::log::trivial::error);
		// the refusal names the words the option takes
		return r.with_error(code::invalid_argument,
			parser_strings::messages::option_bad_value,
			{ { label::name, "severity" }, { label::value, *text },
				{ label::expected, "trace|debug|info|warning|error" } });
	}
};

/// The options of the tau executable that no library field holds. The first
/// @ref tau_artifact_shared_options of them are options of a compiled
/// artifact too. Only `color`, `cxx` and `sdk-dir` read the environment, and
/// the command line wins over it. The REPL evaluator binds the ones it shows
/// to its own fields (`repl_evaluator::bind_repl_options`).
inline const option_set tau_cli_option_set{
	{
		{ "help", "global", false, "detailed information about options",
			{}, false },
		{ "version", "global", false,
			"show the current Tau executable version", {}, false },
		{ "license", "global", false, "show license for Tau", {}, false },
		{ "severity", "ui", std::string("info"),
			"severity level (trace/debug/info/warning/error)", {}, false },
		{ "benchmarks", "run", true,
			"print benchmarks", {}, false },
		{ "quit", "cli", false, "quit when no input", {}, false },
		{ "charvar", "run", true, "read a variable as one letter and "
			"digits, so xy is x & y", {}, false },
		{ "indenting", "ui", false, "indenting of formulas", {}, false },
		{ "print-types", "ui", false, "print the type of every variable "
			"and constant that is not tau", {}, false },
		{ "highlighting", "ui", false, "syntax highlighting", {}, false },
		// raw: a REPL command keeps its quotes and its spaces
		{ "evaluate", "cli", std::string(), "REPL command to evaluate",
			{}, false, true },
		{ "legacy-repl", "cli", false,
			"use legacy terminal REPL instead of FTXUI", {}, false },
		{ "status", "ui", true, "display status", {}, false },
		{ "color", "ui", false, "use colors (enabled by default in the "
			"REPL on a terminal only)" },
		{ "error-quits", "ui", false, "quit at the first line that "
			"fails, with exit code 1", {}, false },
#ifdef DEBUG
		{ "debug", "run", true, "debug mode", {}, false },
#endif // DEBUG
		{ "experimental", "cli", false,
			"print a banner that marks the session as experimental "
			"(no feature reads it)", {}, false },
		{ "aiger", "cli", false,
			"write the AIGER circuit of a bv[1] LTL spec (<spec>.aag, "
			"or the -o path) instead of the C++ artifact", {}, false },
		{ "machine", "cli", false,
			"play ltlsynt's verified machine of a bv[1] LTL spec as a "
			"table, a controller that need not make the moves `run` "
			"makes; a spec without one follows `run`", {}, false },
		{ "output-dir", "cli", std::string(),
			"output directory (default: <spec.tau>.build; only with a "
			"single spec file)", {}, false },
		{ "output", "cli", std::string(),
			"output path: the executable of compile (default: the spec "
			"file path without extension), the spec of import-tlsf "
			"(default: stdout)", {}, false },
		{ "cxx", "cli", std::string(),
			"C++ compiler for the emitted project (default: the "
			"compiler that built the SDK; for a cross platform of "
			"--preset, the compiler of its toolchain)" },
		{ "sdk-dir", "cli", std::string(),
			"directory of the tau SDK that builds the emitted project "
			"(default: the SDK found beside this tau)" },
		{ "preset", "cli", std::string(),
			"target platform or ./dev preset name; without it tau "
			"compiles for this machine", {}, false },
		{ "define", "cli", option_list{},
			"cmake cache variable NAME=VALUE for the emitted project's "
			"configure; repeatable", {}, false },
		{ "generator", "cli", std::string(),
			"cmake generator for the emitted project's configure (the "
			"preset's generator otherwise)", {}, false },
	},
	{
		{ "gen", "generates the C++ artifact (with --aiger the "
			"circuit) of each Tau spec file given, without building "
			"it: tau gen [ options ] <specification file>..." },
		{ "codegen", "another name for gen: tau codegen [ options ] "
			"<specification file>..." },
		{ "compile", "compiles a Tau spec file into a standalone "
			"executable: tau compile [ options ] <specification file>" },
		{ "import-tlsf", "writes the Tau spec of a TLSF basic file "
			"(stdout, or the -o path): tau import-tlsf [ options ] "
			"<TLSF file>" },
	}
};

/// Where an option of the tau executable shows, with its short letter. A
/// core or BA option not named here gets its long form on the global surface.
inline const std::vector<std::pair<std::string, option_surface>> tau_surfaces{
	{ "help", { "", 'h' } }, { "help", { "gen", 'h' } },
	{ "help", { "codegen", 'h' } }, { "help", { "compile", 'h' } },
	{ "version", { "", 'v' } }, { "license", { "", 'l' } },
	{ "severity", { "", 'S' } }, { "benchmarks", { "", 'b' } },
	{ "quit", { "", 'q' } },
	{ "charvar", { "", 'V' } }, { "indenting", { "", 'I' } },
	{ "highlighting", { "", 'H' } }, { "evaluate", { "", 'e' } },
	{ "legacy-repl", { "", 'X' } }, { "status", { "", 's' } },
	{ "color", { "", 'c' } }, { "debug", { "", 'd' } },
	{ "error-quits", { "" } }, { "print-types", { "" } },
	{ "experimental", { "", 'x' } },
	{ "output-dir", { "gen", 'o' } }, { "output-dir", { "codegen", 'o' } },
	{ "aiger", { "gen" } }, { "aiger", { "codegen" } },
	{ "machine", { "gen" } }, { "machine", { "codegen" } },
	{ "machine", { "compile" } },
	{ "output", { "compile", 'o' } }, { "cxx", { "compile", 'c' } },
	{ "output", { "import-tlsf", 'o' } },
	{ "help", { "import-tlsf", 'h' } },
	{ "sdk-dir", { "compile" } },
	{ "preset", { "compile" } }, { "define", { "compile", 'D' } },
	{ "generator", { "compile", 'G' } },
	// core
	{ "preprocessing", { "", 'B' } }, { "spec-size-warn", { "", 'w' } },
	{ "pwr-semantic", { "", 'Z' } },
	{ "step-definitional-propagation", { "", 't' } },
	{ "block-max-splits", { "", 'p' } }, { "block-max-rounds", { "", 'r' } },
	{ "cqe-max-clauses", { "", 'Q' } }, { "lgrs-max-vars", { "", 'g' } },
	{ "block-squeeze-cap", { "", 'z' } },
	{ "max-def-passes", { "", 'P' } }, { "max-probe-steps", { "", 'M' } },
	{ "max-enum-steps", { "", 'E' } }, { "max-rewrite-rounds", { "", 'R' } },
	{ "max-consistency-subsets", { "", 'j' } },
	{ "max-cover-products", { "", 'n' } },
	{ "cache-bound", { "", 'A' } },
	{ "ltl-alg", { "", 'L' } },
	{ "ltl-refinement-rounds", { "", 'D' } },
	{ "ltl-window-max-paths", { "", 'O' } },
	{ "gc-min-size", { "", 'G' } }, { "gc-growth-factor", { "", 'W' } },
	// the tau algebra
	{ "ba-component-factoring", { "", 'K' } },
	{ "ba-decision-pins", { "", 'N' } },
};

/**
 * @brief The help text @p help with the retired options taken out of its
 * list and named together after it. They are accepted, so that a command line
 * written for an older version still runs, but they were nearly half of
 * the list, where a reader looks for a setting that changes something. The
 * options of a defunct algebra are among them, though its code still reads them.
 * @param help What `help()` prints: a line for each option, a tab before its
 * name and after it. A retired option says so in its description: that it has
 * no effect, is deprecated, or belongs to an algebra that is defunct.
 */
inline std::string retired_options_apart(const std::string& help) {
	std::string kept, names;
	size_t width = 0, after = std::string::npos;
	for (size_t b = 0; b < help.size(); ) {
		size_t e = help.find('\n', b);
		e = e == std::string::npos ? help.size() : e + 1;
		const std::string_view line(help.data() + b, e - b);
		b = e;
		const bool option = line.starts_with("\t--");
		if (option && (line.find("no effect") != line.npos
			|| line.find("\tdefunct: ") != line.npos
			|| line.find("\tDEPRECATED") != line.npos))
		{
			const std::string name(line.substr(1, line.find('\t', 1) - 1));
			if (width + name.size() > 72) names += "\n", width = 0;
			names += (width ? " " : "\t") + name;
			width += name.size() + 1;
		} else kept += line;
		if (option) after = kept.size();
	}
	if (!names.empty()) kept.insert(after, "\nRetired options, accepted for "
		"older command lines (`get NAME` in the REPL shows one):\n"
		+ names + "\n");
	return kept;
}

/// The program data of the tau executable for `parse_args()` and `help()`.
inline const args_config tau_args_config{
	// The help prints the header, then `[ options ] <command> ...`: a file
	// in the header read as optional for `gen`, which needs one, and the
	// command as required, while `tau` alone opens the REPL. The ways to
	// call tau are in the description instead.
	.name = "tau", .help_header = "tau",
	.description = "Tau language. Without a command, tau runs the "
		"specification file given, or opens the REPL without one: "
		"tau [ options ] [ <specification file> ]. A global option comes "
		"before the command.", .default_command = "",
	.default_command_when_inputs = "", .global_surface = "" };

/// The number of options at the start of @ref tau_cli_option_set that a
/// compiled artifact declares too.
inline constexpr std::size_t tau_artifact_shared_options = 6;

/// The options of a compiled artifact: the first options of
/// @ref tau_cli_option_set, so the help texts stay equal, and `print-spec`.
/// A program prints its benchmarks only when asked.
inline const option_set tau_artifact_option_set = [] {
	option_set set;
	set.options.assign(tau_cli_option_set.options.begin(),
		tau_cli_option_set.options.begin() + tau_artifact_shared_options);
	for (auto& o : set.options)
		if (o.name == "benchmarks")
			o.fallback = false, o.help = "print benchmarks";
	set.options.push_back({ "print-spec", "global", false,
		"print the Tau specification of this program", {}, false });
	return set;
}();

/// The surfaces of a compiled artifact. The shared options take their
/// letters from @ref tau_surfaces, so the letters stay equal.
inline const std::vector<std::pair<std::string, option_surface>>
	tau_artifact_surfaces = []
{
	std::vector<std::pair<std::string, option_surface>> surfaces;
	auto shared = [](const std::string& name) {
		return std::ranges::any_of(tau_artifact_option_set.options,
			[&](const option_spec& s) { return s.name == name; });
	};
	for (const auto& [name, surface] : tau_surfaces)
		if (surface.command.empty() && shared(name))
			surfaces.emplace_back(name, surface);
	surfaces.emplace_back("print-spec", option_surface{ "" });
	return surfaces;
}();

/// The program data of a compiled artifact for `parse_args()` and `help()`.
inline const args_config artifact_args_config{
	.name = "program", .help_header = "",
	.description = "A program compiled from a Tau specification.",
	.default_command = "", .default_command_when_inputs = "",
	.global_surface = "" };

/// Declares @p set and adds @p surfaces. Every other declared option gets
/// its long form on the global surface. Call it after `tau_init()`, so the
/// core and BA options get their surfaces too.
inline result<void> declare_program_options(options_repository& repo,
	const option_set& set,
	const std::vector<std::pair<std::string, option_surface>>& surfaces)
{
	result<void> r;
	TAU_TRY_VOID(repo.declare(set));
	for (const auto& [name, surface] : surfaces) {
		// a BA outside the pack and `debug` outside DEBUG declare nothing
		if (!repo.find(name)) continue;
		TAU_TRY_VOID(repo.add_surface(name, surface));
	}
	auto in_set = [&](const std::string& name) {
		return std::ranges::any_of(set.options,
			[&](const option_spec& s) { return s.name == name; });
	};
	auto is_global = [](const option_surface& s) { return s.command.empty(); };
	for (const std::string& name : repo.names()) {
		if (in_set(name)
			|| std::ranges::any_of(repo.find(name)->surfaces, is_global))
			continue;
		TAU_TRY_VOID(repo.add_surface(name, option_surface{ "" }));
	}
	return r;
}

/// Whether the value of the option @p name is a secret, such as an API key,
/// that no message may show.
inline bool option_value_is_secret(std::string_view name) {
	return name == "nlang-api-key";
}

/// @p rep made safe to print when it names a secret option
/// (option_value_is_secret): the options library repeats the text of a
/// value it cannot read, escapes included, so only the nodes that name the
/// option are kept, each with its value written as "(not shown)". Any other
/// report is left as it is. The report is rebuilt node by node, as
/// copy_names_renamed_back rebuilds one; call it on a report with no open
/// scope.
inline void redact_secret_option_values(report& rep) {
	const auto& nodes = rep.nodes();
	const auto& attrs = rep.attrs();
	auto names_secret = [&](const diag::node& n) {
		auto name = node_attr_text(rep, n, label::name);
		return name && option_value_is_secret(*name);
	};
	if (std::none_of(nodes.begin(), nodes.end(), names_secret)) return;
	report out;
	auto key_of = [&](idni::int_t k) {
		return k < 0 ? out.intern_dynamic(rep.str(k)) : k;
	};
	// each node that names the option, at the top level
	for (const auto& n : nodes) {
		if (!names_secret(n)) continue;
		// the texts of the attrs, alive until the node is pushed
		std::vector<std::string> texts;
		texts.reserve(n.attr_cnt);
		std::vector<diag::attr_in> extra;
		for (size_t a = n.attr_off; a < n.attr_off + n.attr_cnt; ++a) {
			const attr& at = attrs[a];
			if (idni::parser_strings::is_text_label(at.key)) {
				texts.push_back(at.key == label::value
					? std::string("(not shown)")
					: std::string(rep.str(
						static_cast<idni::int_t>(at.value))));
				extra.emplace_back(at.key,
					std::string_view(texts.back()));
			} else {
				diag::attr_in in(at);
				in.key = key_of(at.key);
				extra.push_back(in);
			}
		}
		out.push_node(n.tag, key_of(n.key), n.value, extra);
		out.pop_node();
	}
	rep = std::move(out);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__CLI_OPTIONS_H__
