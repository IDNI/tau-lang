// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "backends/spot/spot.h" // Only for IDE resolution, not really needed.

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "spot"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <optional>
#include <string_view>
#include <thread>

#include "utility/temp_file.h"

namespace idni::tau_lang {

// ── argv / CSV helpers ───────────────────────────────────────────────────

// ltlsynt's --ins=/--outs= take a single comma-joined argument; this is the
// only place in the backend that needs it.
inline std::string csv_join(const std::vector<std::string>& v) {
	std::string s;
	for (size_t i = 0; i < v.size(); ++i) { if (i) s += ","; s += v[i]; }
	return s;
}

// The longest command line, in characters, that the proposition lists may
// take: Linux caps one argument at MAX_ARG_STRLEN (32 pages, 131072 bytes
// with its NUL), Windows a whole command line at 32767 characters.
#ifdef _WIN32
inline constexpr size_t ltlsynt_max_list_chars = 30000;
#else
inline constexpr size_t ltlsynt_max_list_chars = 131000;
#endif

// Appends --ins= and --outs= to @p argv. When the two do not fit in
// ltlsynt_max_list_chars, only the shorter goes, since ltlsynt reads every
// other proposition of the formula as the other kind; an error when even
// that one does not fit.
inline result<void> add_proposition_lists(std::vector<std::string>& argv,
	const std::vector<std::string>& ins,
	const std::vector<std::string>& outs)
{
	result<void> r;
	std::string i = ins.empty() ? "" : "--ins=" + csv_join(ins);
	std::string o = outs.empty() ? "" : "--outs=" + csv_join(outs);
	if (i.size() + o.size() > ltlsynt_max_list_chars) {
		std::string& longer = i.size() < o.size() ? o : i;
		longer.clear();
		if (i.size() + o.size() > ltlsynt_max_list_chars)
			return r.with_error(code::solver_error,
				"too many propositions for ltlsynt ("
				+ std::to_string(ins.size()) + " inputs, "
				+ std::to_string(outs.size()) + " outputs): even the "
				"shorter list is longer than a command line may be",
				{{label::limit, ltlsynt_max_list_chars}});
	}
	if (!i.empty()) argv.push_back(std::move(i));
	if (!o.empty()) argv.push_back(std::move(o));
	return r;
}

// A verdict line is "REALIZABLE\n<hoa>" or "UNREALIZABLE\n", anywhere else
// there is no verdict. Used only by `synthesize`.
struct verdict_line { bool realizable; std::string body; };

// The verdict of ltlsynt's output when it starts with a verdict word, with
// the text after the first newline as body; nullopt otherwise.
inline std::optional<verdict_line> parse_verdict_line(const std::string& out) {
	auto body = [&] {
		auto nl = out.find('\n');
		return nl == std::string::npos ? std::string() : out.substr(nl + 1);
	};
	if (out.compare(0, 12, "UNREALIZABLE") == 0)
		return verdict_line{false, body()};
	if (out.compare(0, 10, "REALIZABLE") == 0)
		return verdict_line{true, body()};
	return std::nullopt;
}

// Removes the last line of @p text that is exactly @p note, and what
// follows it; false when no line is.
inline bool cut_at_note(std::string& text, std::string_view note) {
	for (size_t at = text.rfind(note); at != std::string::npos;
		at = at ? text.rfind(note, at - 1) : std::string::npos)
	{
		const size_t end = at + note.size();
		if ((at == 0 || text[at - 1] == '\n') && (end == text.size()
			|| text[end] == '\n' || text[end] == '\r'))
		{
			text.erase(at);
			return true;
		}
	}
	return false;
}

// ── public surface ───────────────────────────────────────────────────────

// One ltlsynt call of `synthesize`, on the formula in the file @p path.
// @p exited_without_verdict is set when ltlsynt ran and exited with an
// error code, neither missing from PATH nor killed by the watchdog.
inline result<synthesis_verdict> synthesize_once(const std::string& path,
	const std::vector<std::string>& ins,
	const std::vector<std::string>& outs, int timeout_sec,
	const synthesis_options& opts, bool& exited_without_verdict)
{
	result<synthesis_verdict> r;
	exited_without_verdict = false;

	std::vector<std::string> argv = {"ltlsynt", "-F", path};
	if (!r.merge_ok(add_proposition_lists(argv, ins, outs)))
		return r.with_error(code::solver_error, "ltlsynt was not started; "
			"the realizability of this specification is UNKNOWN");
	if (!opts.algo.empty()) argv.push_back("--algo=" + opts.algo);
	if (!opts.decompose.empty())
		argv.push_back("--decompose=" + opts.decompose);
	if (!opts.simplify.empty())
		argv.push_back("--simplify=" + opts.simplify);
	if (opts.moore) argv.push_back("--semantics=Moore");
	if (opts.aiger) argv.push_back("--aiger");
	if (opts.aiger || opts.verify) argv.push_back("--verify");

	// Under a SAT level of --simplify, Spot 2.16 prints the verdict, warns
	// that two internal options were not used and exits 2; the verdict line
	// required below still tells that run from a failed one.
	const bool sat_level = opts.simplify.find("sat") != std::string::npos;
	auto exit_ok = [sat_level](int c) {
		return c == 0 || c == 1 || (sat_level && c == 2);
	};
	auto spawned = spawn_capture(argv, timeout_sec, exit_ok);
	if (!spawned.has_value()) {
		// spawn_capture decided the process-level fact (not found, killed,
		// exited oddly) and recorded it; this adds what that means for a
		// realizability request, on top of the merged child report.
		bool not_found = report_has_code(spawned.report(), code::not_found);
		bool timed_out = report_has_attr(spawned.report(), label::timeout);
		exited_without_verdict = !not_found && !timed_out;
		r.merge(std::move(spawned));
		if (not_found)
			return r.with_error(code::solver_error,
				"ltlsynt not found on PATH; install Spot (>= 2.16) -- "
				"realizability is UNKNOWN");
		if (timed_out)
			return r.with_error(code::solver_error,
				"ltlsynt produced no verdict, killed by the ltl-timeout "
				"watchdog (--ltl-timeout / `set ltl-timeout` / "
				"TAU_LTL_TIMEOUT); the realizability of this "
				"specification is UNKNOWN");
		return r.with_error(code::solver_error,
			"ltlsynt produced no verdict; the realizability of this "
			"specification is UNKNOWN");
	}

	auto verdict = parse_verdict_line(spawned.value());
	if (!verdict)
		return r.with_error(code::solver_error,
			"ltlsynt output carried no verdict line");
	if (!verdict->realizable)
		return r.with_value(synthesis_verdict{false, std::string()});
	// --verify follows the strategy with a note on a line of its own; a
	// strategy without it is one Spot did not verify.
	if (opts.aiger || opts.verify) {
		const bool circuit = opts.aiger;
		if (!cut_at_note(verdict->body, circuit ? "Circuit was verified"
			: "/*Strategy was verified*/"))
			return r.with_error(code::solver_error, circuit
				? "ltlsynt did not verify the AIGER circuit"
				: "ltlsynt did not verify the strategy",
				{{label::value, truncate_for_message(verdict->body)}});
	}
	return r.with_value(synthesis_verdict{true, std::move(verdict->body)});
}

inline result<synthesis_verdict> synthesize(const std::string& formula,
	const std::vector<std::string>& ins,
	const std::vector<std::string>& outs, int timeout_sec,
	const synthesis_options& opts)
{
	result<synthesis_verdict> r;

	// -F path avoids both shell-escaping and the Linux MAX_ARG_STRLEN
	// limit (131072) that an inline --formula="..." argument hits once a
	// formula grows (Algorithm B with many constants).
	TAU_TRY(auto tmp, fs::temp_file::create("tau_lang", formula + "\n"));

	bool exited = false;
	auto first = synthesize_once(tmp.path(), ins, outs, timeout_sec, opts,
		exited);
	// ltlsynt's default construction, lar, can need more acceptance sets
	// than Spot allows (32), also for a small formula such as
	// FG p0 | (GF p0 <-> (F p1 <-> G p2)): ltlsynt then prints "Too many
	// acceptance sets used" and exits 2 without a verdict. acd and sd build
	// the automaton another way and decide it; the parity game of the data
	// game is asked the same way (ltlsynt_game_algorithms). A construction
	// asked for (ltl-synth-algo) is kept, and a call the watchdog killed is
	// not repeated.
	if (first.has_value() || !exited || !opts.algo.empty()) return first;
	for (const char* algo : { "acd", "sd" }) {
		synthesis_options again = opts;
		again.algo = algo;
		auto next = synthesize_once(tmp.path(), ins, outs, timeout_sec,
			again, exited);
		if (next.has_value() || !exited) return next;
	}
	return first;
}

inline result<std::string> synthesize_game(const std::string& formula,
	const std::vector<std::string>& ins,
	const std::vector<std::string>& outs, int timeout_sec,
	const std::string& algo)
{
	result<std::string> r;

	TAU_TRY(auto tmp, fs::temp_file::create("tau_lang_game", formula + "\n"));

	// --polarity=no: keep the genuine arena (every sys alternative, real
	// acceptance) instead of ltlsynt's constant-output-substituted one, so
	// a re-solve under a different feasibility notion is sound (ALG-D-28).
	// --decompose=no: a decomposed spec prints one game per part; the
	// product game needs a single game carrying every atom.
	// --global-equivalence=no and --bypass=no: both preprocessings keep
	// the propositional winner but may change the letters the game reads,
	// and the data game plays those letters on the data, so it needs the
	// exact language of the skeleton.
	std::vector<std::string> argv = {
	    "ltlsynt", "-F", tmp.path(),
	    "--polarity=no", "--decompose=no", "--global-equivalence=no",
	    "--bypass=no", "--print-game-hoa"};
	if (!r.merge_ok(add_proposition_lists(argv, ins, outs)))
		return r.with_error(code::solver_error, "ltlsynt was not started; "
			"the parity game could not be built");
	if (!algo.empty()) argv.push_back("--algo=" + algo);

	auto exit_ok = [](int c) { return c == 0 || c == 1; };
	auto spawned = spawn_capture(argv, timeout_sec, exit_ok);
	if (!spawned.has_value()) {
		bool not_found = report_has_code(spawned.report(), code::not_found);
		bool timed_out = report_has_attr(spawned.report(), label::timeout);
		r.merge(std::move(spawned));
		if (not_found)
			return r.with_error(code::solver_error,
				"ltlsynt not found on PATH; install Spot (>= 2.16) -- "
				"the parity game could not be built");
		if (timed_out)
			return r.with_error(code::solver_error,
				"ltlsynt --print-game-hoa produced no game, killed by "
				"the ltl-timeout watchdog (--ltl-timeout / "
				"`set ltl-timeout` / TAU_LTL_TIMEOUT)");
		return r.with_error(code::solver_error,
			"ltlsynt --print-game-hoa produced no game");
	}
	return r.with_value(std::move(spawned.value()));
}

inline result<std::string> to_dot(const std::string& hoa_text, int timeout_sec) {
	result<std::string> r;
	TAU_TRY(auto tmp, fs::temp_file::create("tau_strategy", hoa_text));
	TAU_TRY(auto dot, spawn_capture({"autfilt", "--dot", tmp.path()},
		timeout_sec, [](int c) { return c == 0; }));
	return r.with_value(std::move(dot));
}

inline result<bool> is_tautology(const std::string& formula, int timeout_sec) {
	result<bool> r;
	// a file, as in synthesize: a long formula passed inline exceeds
	// MAX_ARG_STRLEN
	TAU_TRY(auto tmp, fs::temp_file::create("tau_lang", formula + "\n"));
	TAU_TRY(auto out, spawn_capture({"ltlfilt", "-r", "-F", tmp.path()},
		timeout_sec, [](int c) { return c == 0; }));
	while (!out.empty() && std::isspace((unsigned char) out.back()))
		out.pop_back();
	return r.with_value(out == "1");
}

inline result<std::string> from_ltlf(const std::string& formula,
	const std::string& alive, int timeout_sec)
{
	result<std::string> r;
	TAU_TRY(auto tmp, fs::temp_file::create("tau_lang", formula + "\n"));
	TAU_TRY(auto out, spawn_capture({"ltlfilt", "--from-ltlf=" + alive,
		"-F", tmp.path()}, timeout_sec, [](int c) { return c == 0; }));
	while (!out.empty() && std::isspace((unsigned char) out.back()))
		out.pop_back();
	if (out.empty())
		return r.with_error(code::solver_error,
			"ltlfilt printed no formula for an LTLf formula",
			{{label::value, truncate_for_message(formula)}});
	return r.with_value(std::move(out));
}

inline result<std::vector<bool>> are_tautologies(
	const std::vector<std::string>& formulas, int timeout_sec)
{
	result<std::vector<bool>> r;
	if (formulas.empty()) return r.with_value(std::vector<bool>{});
	std::string text;
	for (const auto& f : formulas) text += f + "\n";
	TAU_TRY(auto tmp, fs::temp_file::create("tau_lang", text));
	TAU_TRY(auto out, spawn_capture({"ltlfilt", "-r", "-F", tmp.path()},
		timeout_sec, [](int c) { return c == 0; }));
	std::vector<bool> taut;
	taut.reserve(formulas.size());
	size_t start = 0;
	while (start < out.size()) {
		size_t end = out.find('\n', start);
		if (end == std::string::npos) end = out.size();
		std::string line = out.substr(start, end - start);
		while (!line.empty() && std::isspace((unsigned char) line.back()))
			line.pop_back();
		taut.push_back(line == "1");
		start = end + 1;
	}
	if (taut.size() != formulas.size())
		return r.with_error(code::solver_error,
			"ltlfilt printed a line count other than the number of "
			"formulas", {{label::expected, std::to_string(formulas.size())},
			{label::actual, taut.size()}});
	return r.with_value(std::move(taut));
}

inline bool available() {
	static const bool avail = [] {
		auto probe = spawn_capture({"ltlsynt", "--version"}, 0,
			[](int) { return true; });
		return probe.has_value() ||
			!report_has_code(probe.report(), code::not_found);
	}();
	return avail;
}

} // namespace idni::tau_lang
