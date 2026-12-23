// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The implementation of backends/spot/spot.h: the calls of the Spot tools and
// the reading of what they print. None of it depends on the tau tree or on the
// pack, so it is compiled once, here, and not in every unit that includes the
// header.

#include "backends/spot/spot_detail.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "spot"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string_view>
#include <thread>
#include "utility/temp_file.h"
#include "hoa_scan.h"

namespace idni::tau_lang {

// ── the time of a request ────────────────────────────────────────────────

// The wall-clock time of one request that starts several tools: the
// deadline of the command (limits_deadline(), global_limits.h), and the
// timeout of the request when its caller gives one. The tools of the
// request share both: spawn_capture gives each tool what is left of the
// command's time, and the watchdog of each tool is what the tools before it
// left of the timeout. A timeout <= 0 bounds nothing; tau's own requests
// give none.
struct tool_budget {
	int seconds;
	std::chrono::steady_clock::time_point end;
	explicit tool_budget(int timeout_sec) : seconds(timeout_sec),
		end(std::chrono::steady_clock::now()
			+ std::chrono::seconds(std::max(timeout_sec, 0))) {}
	// The watchdog of the next tool: the seconds left of the timeout,
	// rounded up, or 0 when it bounds nothing; nullopt once it is spent.
	// Past the deadline of the command no tool starts: the command reaches
	// its time limit, which throws limit_reached.
	std::optional<int> left() const {
		const auto now = std::chrono::steady_clock::now();
		if (const auto deadline = limits_deadline();
			deadline && now >= *deadline)
				reach_limit(limit_kind::time);
		if (seconds <= 0) return 0;
		if (now >= end) return std::nullopt;
		const auto ms = std::chrono::duration_cast<
			std::chrono::milliseconds>(end - now).count();
		// at least 1: a watchdog of 0 would bound nothing
		return static_cast<int>(std::max<decltype(ms)>(1, (ms + 999) / 1000));
	}
};

// What a request whose timeout (@p timeout_sec seconds, given by its
// caller) ran out says: the limit its caller set was reached. That is the
// answer of the request, never an undecided verdict.
static std::string request_time_limit_reached(int timeout_sec) {
	return "the time limit of the request (" + std::to_string(timeout_sec)
		+ " s) was reached";
}

// The options of every call of a Spot tool, each of which recurses on the
// formula or the automaton it reads (spawn_options::deep_stack).
static spawn_options spot_spawn_options() {
	spawn_options opts;
	opts.deep_stack = true;
	return opts;
}

// spawn_capture with the watchdog @p budget leaves. When nothing is left
// the tool does not start, and the error carries label::timeout as the
// kill of a watchdog does.
static result<std::string> spawn_within(const tool_budget& budget,
	const std::vector<std::string>& argv, std::function<bool(int)> exit_ok)
{
	const auto left = budget.left();
	// spawn_capture refuses an empty argv itself
	if (left || argv.empty())
		return spawn_capture(argv, left.value_or(0), std::move(exit_ok),
			spot_spawn_options());
	result<std::string> r;
	return r.with_error(code::runtime_error, "the command was not started: "
		+ request_time_limit_reached(budget.seconds),
		{{label::name, argv[0]}, {label::timeout, budget.seconds}});
}

// ── argv / CSV helpers ───────────────────────────────────────────────────

// ltlsynt's --ins=/--outs= take a single comma-joined argument; this is the
// only place in the backend that needs it.
static std::string csv_join(const std::vector<std::string>& v) {
	std::string s;
	for (size_t i = 0; i < v.size(); ++i) { if (i) s += ","; s += v[i]; }
	return s;
}

// Appends --ins= and --outs= to @p argv. When the two, with @p reserved
// characters of other lists, do not fit in ltlsynt_max_list_chars, only the
// shorter goes, since ltlsynt reads every other proposition of the formula
// as the other kind; an error when that one does not fit either, or is
// empty: with neither list ltlsynt sorts the propositions by their first
// letter. The calls of this backend give ltlsynt_names_for the propositions
// first, so that lists which do not fit are shortened by new names before
// this error is met.
result<void> add_proposition_lists(std::vector<std::string>& argv,
	const std::vector<std::string>& ins,
	const std::vector<std::string>& outs, size_t reserved)
{
	result<void> r;
	std::string i = ins.empty() ? "" : "--ins=" + csv_join(ins);
	std::string o = outs.empty() ? "" : "--outs=" + csv_join(outs);
	if (reserved + i.size() + o.size() > ltlsynt_max_list_chars) {
		const bool ins_shorter = i.size() < o.size();
		const std::string& shorter = ins_shorter ? i : o;
		if (shorter.empty()
			|| reserved + shorter.size() > ltlsynt_max_list_chars)
			return r.with_error(code::solver_error,
				"too many propositions for ltlsynt ("
				+ std::to_string(ins.size()) + " inputs, "
				+ std::to_string(outs.size()) + " outputs): the list "
				"ltlsynt needs is longer than a command line may be",
				{{label::limit, ltlsynt_max_list_chars}});
		(ins_shorter ? o : i).clear();
	}
	if (!i.empty()) argv.push_back(std::move(i));
	if (!o.empty()) argv.push_back(std::move(o));
	return r;
}

// add_proposition_lists, with the inputs of @p unobservable, which the
// strategy does not see, as --unobservable-ins= after the others; ltlsynt
// reads those as inputs also when --ins= is left out. That list counts
// before the longer of --ins= and --outs= is chosen to be left out, and it
// always goes. Only the inputs named in @p unobservable are hidden.
result<void> add_ltlsynt_propositions(std::vector<std::string>& argv,
	const std::vector<std::string>& ins,
	const std::vector<std::string>& outs,
	const std::vector<std::string>& unobservable)
{
	if (unobservable.empty()) return add_proposition_lists(argv, ins, outs);
	result<void> r;
	const std::set<std::string> hidden(unobservable.begin(),
		unobservable.end());
	std::vector<std::string> seen;
	for (const auto& p : ins) if (!hidden.contains(p)) seen.push_back(p);
	std::string u = "--unobservable-ins=" + csv_join(unobservable);
	if (!r.merge_ok(add_proposition_lists(argv, seen, outs, u.size())))
		return r;
	argv.push_back(std::move(u));
	return r;
}

// ── short names for propositions that do not fit a command line ──────────

// Whether a character can be part of a name written without quotes in
// Spot's formula syntax.
static bool spot_name_char(unsigned char c) {
	return std::isalnum(c) || c == '_' || c == '.';
}

// The words of Spot's syntax that no proposition is written as without
// quotes.
static bool spot_operator_word(const std::string& w) {
	return w == "U" || w == "R" || w == "W" || w == "M" || w == "G"
		|| w == "F" || w == "X" || w == "xor" || w == "true"
		|| w == "false";
}

// @p text, a formula in Spot's syntax, with each proposition that @p to
// names replaced by its value, written without quotes. A proposition is a
// run of letters, digits, '_' and '.' that starts with no digit and is no
// operator word (`Xa` is one name, not an operator and a name), or the text
// of a quoted name, whose `\"` and `\\` stand for `"` and `\`. Everything
// else stays as it is. When @p seen is given, it gets the name of every
// proposition of @p text.
std::string rename_spot_names(const std::string& text,
	const std::map<std::string, std::string>& to,
	std::set<std::string>* seen)
{
	std::string out;
	out.reserve(text.size());
	auto put = [&](const std::string& name, size_t from, size_t to_) {
		if (seen) seen->insert(name);
		const auto it = to.find(name);
		if (it != to.end()) out += it->second;
		else out.append(text, from, to_ - from);
	};
	for (size_t i = 0; i < text.size(); ) {
		const unsigned char c = (unsigned char) text[i];
		if (c == '"') {
			std::string name;
			size_t j = i + 1;
			while (j < text.size() && text[j] != '"') {
				if (text[j] == '\\' && j + 1 < text.size()) ++j;
				name += text[j++];
			}
			// a quote that is never closed is no name
			if (j >= text.size()) { out.append(text, i, std::string::npos); break; }
			put(name, i, ++j);
			i = j;
		} else if (spot_name_char(c)) {
			size_t j = i;
			while (j < text.size() && spot_name_char((unsigned char) text[j]))
				++j;
			const std::string word = text.substr(i, j - i);
			if (std::isdigit(c) || spot_operator_word(word))
				out += word;
			else put(word, i, j);
			i = j;
		} else out += text[i++];
	}
	return out;
}

// Whether @p ins, @p outs and @p unobservable, as add_ltlsynt_propositions
// writes them, fit a command line.
static bool proposition_lists_fit(const std::vector<std::string>& ins,
	const std::vector<std::string>& outs,
	const std::vector<std::string>& unobservable)
{
	std::vector<std::string> argv;
	return add_ltlsynt_propositions(argv, ins, outs, unobservable)
		.has_value();
}

// The formula and propositions to hand to ltlsynt. Unchanged when
// add_ltlsynt_propositions can write the lists. Otherwise every
// proposition of the lists gets a short name in the formula and the lists:
// `i<k>` for an input, `o<k>` for an output, `u<k>` for an input in
// @p unobservable, k counting from 0 in the order of the lists within each
// kind and skipping any name the formula or the lists already use. So a
// proposition of the formula that is in no list keeps its name, and no
// short name is another proposition's. The short lists are what must fit
// a command line: the shorter of the inputs and the outputs, and the
// hidden inputs. Whatever ltlsynt prints that names propositions
// (restore_hoa_names, restore_aiger_names) must go back to the names that
// were given. A name that is an output and also an input or a hidden input
// is an error: ltlsynt reads a proposition as one kind only.
result<ltlsynt_names> ltlsynt_names_for(const std::string& formula,
	const std::vector<std::string>& ins,
	const std::vector<std::string>& outs,
	const std::vector<std::string>& unobservable)
{
	result<ltlsynt_names> r;
	if (proposition_lists_fit(ins, outs, unobservable))
		return r.with_value(ltlsynt_names{ formula, ins, outs,
			unobservable, {} });
	const std::set<std::string> hidden(unobservable.begin(),
		unobservable.end());
	// the names the short ones must differ from
	std::set<std::string> used;
	rename_spot_names(formula, {}, &used);
	used.insert(ins.begin(), ins.end());
	used.insert(outs.begin(), outs.end());
	used.insert(unobservable.begin(), unobservable.end());
	std::map<std::string, std::string> to;
	ltlsynt_names names;
	// the next number of each kind
	std::map<char, size_t> number;
	auto shorten = [&](const std::string& name, char kind,
		std::vector<std::string>& list) -> bool
	{
		if (const auto it = to.find(name); it != to.end()) {
			// a name twice in one list is one proposition
			if (it->second.front() == kind) return true;
			return false;
		}
		std::string s;
		do s = std::string(1, kind) + std::to_string(number[kind]++);
		while (used.contains(s));
		names.original.emplace(s, name);
		list.push_back(s);
		to.emplace(name, std::move(s));
		return true;
	};
	auto refuse = [&](const std::string& name) {
		return r.with_error(code::solver_error, "the proposition "
			+ truncate_for_message(name) + " is given to ltlsynt as "
			"more than one kind of proposition (an input, an output or "
			"a hidden input), so it cannot be given short names",
			{{label::name, truncate_for_message(name)}});
	};
	for (const auto& p : unobservable)
		if (!shorten(p, 'u', names.unobservable)) return refuse(p);
	for (const auto& p : ins) {
		// the hidden ones are in the list of ins when the caller gives them
		// there too
		if (hidden.contains(p)) continue;
		if (!shorten(p, 'i', names.ins)) return refuse(p);
	}
	for (const auto& p : outs)
		if (!shorten(p, 'o', names.outs)) return refuse(p);
	names.formula = rename_spot_names(formula, to);
	return r.with_value(std::move(names));
}

// The HOA text @p hoa of ltlsynt, whose `AP:` item names propositions by
// the short names of @p original (ltlsynt_names::original), with the names
// they stand for. A name of the item that is not short stays; the rest of
// the text stays as it is. Nothing changes when @p original is empty.
result<std::string> restore_hoa_names(const std::string& hoa,
	const std::map<std::string, std::string>& original)
{
	result<std::string> r;
	if (original.empty()) return r.with_value(hoa);
	std::string out;
	out.reserve(hoa.size());
	// the lines up to `--BODY--` that are an item, a line that starts
	// with a blank continues the line before it
	size_t pos = 0;
	auto next_line = [&](size_t at, size_t& end) {
		const size_t eol = hoa.find('\n', at);
		end = eol == std::string::npos ? hoa.size() : eol + 1;
		std::string_view l(hoa.data() + at, (eol == std::string::npos
			? hoa.size() : eol) - at);
		if (!l.empty() && l.back() == '\r') l.remove_suffix(1);
		return l;
	};
	while (pos < hoa.size()) {
		size_t end;
		const auto line = next_line(pos, end);
		if (line == "--BODY--") break;
		if (line.rfind("AP:", 0) != 0) {
			out.append(hoa, pos, end - pos);
			pos = end;
			continue;
		}
		std::string item(line);
		for (size_t more = end; more < hoa.size(); ) {
			size_t e2;
			const auto cont = next_line(more, e2);
			if (cont.empty() || !hoa_scan::blank(cont[0])) break;
			const size_t b = cont.find_first_not_of(" \t");
			if (b != std::string_view::npos)
				item += " " + std::string(cont.substr(b));
			end = more = e2;
		}
		const auto ap = hoa_scan::ap_line(item);
		if (!ap || ap->first < 0 || ap->second.size() < (size_t) ap->first)
			return r.with_error(code::parse_error, "the `AP:` item of "
				"the HOA of ltlsynt is malformed",
				{{label::value, truncate_for_message(item)}});
		std::ostringstream text;
		text << "AP: " << ap->first;
		for (size_t k = 0; k < (size_t) ap->first; ++k) {
			const auto it = original.find(ap->second[k]);
			text << ' ' << std::quoted(it == original.end()
				? ap->second[k] : it->second);
		}
		out += text.str() + "\n";
		pos = end;
		break;
	}
	out.append(hoa, pos, std::string::npos);
	return r.with_value(std::move(out));
}

// The AIGER text @p aag of ltlsynt with the names of its symbol table
// (`i<k> name`, `l<k> name`, `o<k> name`) that are short names of
// @p original replaced by the names they stand for; the comment after the
// line `c` stays as it is.
std::string restore_aiger_names(const std::string& aag,
	const std::map<std::string, std::string>& original)
{
	if (original.empty()) return aag;
	std::string out;
	out.reserve(aag.size());
	bool comment = false;
	for (size_t pos = 0; pos < aag.size(); ) {
		const size_t eol = aag.find('\n', pos);
		const size_t end = eol == std::string::npos ? aag.size() : eol;
		std::string_view line(aag.data() + pos, end - pos);
		comment = comment || line == "c";
		const size_t sp = line.find(' ');
		if (!comment && sp != std::string_view::npos && sp >= 2
			&& (line[0] == 'i' || line[0] == 'l' || line[0] == 'o')
			&& std::isdigit((unsigned char) line[1]))
		{
			const auto it = original.find(std::string(line.substr(sp + 1)));
			if (it != original.end()) {
				out.append(line.substr(0, sp + 1));
				out += it->second;
				out += eol == std::string::npos ? "" : "\n";
				pos = eol == std::string::npos ? aag.size() : eol + 1;
				continue;
			}
		}
		out.append(aag, pos, (eol == std::string::npos ? aag.size()
			: eol + 1) - pos);
		pos = eol == std::string::npos ? aag.size() : eol + 1;
	}
	return out;
}

// The verdict of ltlsynt's output when its first line is a verdict word, a
// CR before the newline allowed, with the text after that line as body;
// nullopt otherwise. A line that only starts with the word, such as a
// diagnostic, is no verdict.
std::optional<verdict_line> parse_verdict_line(const std::string& out) {
	const auto nl = out.find('\n');
	std::string_view line = std::string_view(out).substr(0, nl);
	if (line.ends_with('\r')) line.remove_suffix(1);
	if (line != "REALIZABLE" && line != "UNREALIZABLE") return std::nullopt;
	return verdict_line{ line == "REALIZABLE",
		nl == std::string::npos ? std::string() : out.substr(nl + 1) };
}

// Removes the last line of @p text that is exactly @p note, and what
// follows it; false when no line is.
bool cut_at_note(std::string& text, std::string_view note) {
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

// ── the ltlsynt tau runs ─────────────────────────────────────────────────

// A call configure makes to a host ltlsynt before it keeps it
// (cmake/tau-deps.cmake), and the first line a correct ltlsynt prints.
// Spot 2.16 to 2.16.3 answers it wrongly without the patch of
// scripts/dep/common/spot/patches it names. Its arguments start with -f,
// which no other call of tau passes.
struct ltlsynt_probe {
	const char* patch;
	std::vector<std::string> args;
	const char* verdict;
};

static const std::vector<ltlsynt_probe>& ltlsynt_probes() {
	// without 0001 the strategy breaks its formula: --verify exits with 2
	static const std::vector<ltlsynt_probe> probes{
		{ "0001", { "-f", "!b & (FGb | (GFc & FG!a) | G(Fa & F!c))",
			"--outs=a,b,c", "--verify" }, "REALIZABLE" },
		{ "0002", { "-f", "Ga & !(XGa & XX(0))", "--outs=a",
			"--realizability" }, "REALIZABLE" },
		{ "0003", { "-f", "((i <-> o) & j) -> (Xj & XXj)", "--ins=i,j",
			"--outs=o", "--realizability" }, "REALIZABLE" },
		{ "0004", { "-f", "G(o <-> (i & j))", "--ins=i,j", "--outs=o",
			"--semantics=Moore", "--obligation-synthesis=no",
			"--realizability" }, "UNREALIZABLE" },
	};
	return probes;
}

// How the ltlsynt at @p exe fails the probes, which share @p budget;
// nullopt when it answers each as a correct ltlsynt does. @p timed_out is
// set when the time of the request stopped a probe, or left none for it,
// which then says nothing about the tool.
static std::optional<std::string> ltlsynt_probe_failure(
	const std::string& exe, const tool_budget& budget, bool& timed_out)
{
	timed_out = false;
	for (const auto& p : ltlsynt_probes()) {
		std::vector<std::string> argv{ exe };
		argv.insert(argv.end(), p.args.begin(), p.args.end());
		std::string asked = "`" + p.args[1] + "` with";
		for (size_t i = 2; i < p.args.size(); ++i) asked += " " + p.args[i];
		const bool verify = p.args.back() == "--verify";
		const std::string expected = ", where a correct ltlsynt answers "
			+ std::string(p.verdict) + (verify ? " and verifies its "
				"strategy" : "") + " (Spot 2.16 to 2.16.3 does not "
				"without patch " + p.patch + ")";
		auto got = spawn_within(budget, argv,
			[](int c) { return c == 0 || c == 1; });
		if (!got.has_value()) {
			timed_out = report_has_attr(got.report(), label::timeout);
			const auto code = report_attr_value(got.report(),
				label::exit_code);
			return (timed_out ? std::string("gives no answer in time")
				: code ? "exits with code " + std::to_string(*code)
					+ " and no answer"
				: std::string("does not run")) + " for " + asked
				+ expected;
		}
		std::string out = got.value();
		std::string line = out.substr(0, out.find('\n'));
		while (!line.empty() && std::isspace((unsigned char) line.back()))
			line.pop_back();
		if (line == p.verdict && (!verify
			|| cut_at_note(out, "/*Strategy was verified*/")))
				continue;
		return "answers " + (line.empty() ? std::string("nothing")
			: truncate_for_message(line)) + " for " + asked + expected;
	}
	return std::nullopt;
}

// The configuration error of an ltlsynt tau cannot run. A build with no
// process model (WebAssembly) starts no program at all, so its message names
// the build: installing Spot would not help there.
static std::string ltlsynt_missing_message() {
#if defined(__EMSCRIPTEN__)
	return "configuration error: this build of tau (WebAssembly) cannot "
		"start other programs, so it cannot run ltlsynt; a native build "
		"of tau can";
#else
	return "configuration error: ltlsynt is neither in spot-bin, nor in "
		"the Spot folder of a Tau package, nor on PATH; install the Spot "
		"of the Tau package, or set spot-bin to the folder of its tools";
#endif
}

// The ltlsynt that synthesize and synthesize_game run, when it is one tau
// trusts with a verdict: found as spawn_capture finds it, and answering
// the probes (ltlsynt_probes) as a correct ltlsynt does. Otherwise a
// configuration error (`code::not_found`) naming it. A file that answers
// the probes is trusted until it changes; one that fails them is probed
// again at the next call, so a failure that passes (a library installed, a
// short-lived fault) leaves the process no tool short. The probes share
// @p budget, the time of the request that needs the tool; a probe it
// stopped judges nothing, and the request has then reached its time limit
// (an error with `label::timeout`).
static result<void> check_ltlsynt(const tool_budget& budget) {
	result<void> r;
	const std::string exe = spot_tool_path("ltlsynt");
	if (exe.empty())
		return r.with_error(code::not_found, ltlsynt_missing_message(),
			{{label::name, "ltlsynt"}});
	// a file is judged again when it changes
	std::error_code size_ec, time_ec;
	const auto size = std::filesystem::file_size(exe, size_ec);
	const auto changed = std::filesystem::last_write_time(exe, time_ec);
	const std::string key = exe + '\n'
		+ std::to_string(size_ec ? 0 : size) + '\n'
		+ std::to_string(time_ec ? 0 : std::chrono::duration_cast<
			std::chrono::duration<long long, std::nano>>(
				changed.time_since_epoch()).count());
	// the files that answered the probes
	static std::mutex lock;
	static std::set<std::string> trusted;
	std::lock_guard guard(lock);
	if (trusted.contains(key)) return r;
	bool timed_out = false;
	auto failure = ltlsynt_probe_failure(exe, budget, timed_out);
	if (timed_out)
		return r.with_error(code::solver_error, "ltlsynt was not used: "
			+ request_time_limit_reached(budget.seconds) + " while the "
			"ltlsynt at " + exe + " was probed",
			{{label::name, "ltlsynt"}, {label::path, exe},
			 {label::timeout, budget.seconds}});
	if (failure)
		return r.with_error(code::not_found, "configuration error: tau "
			"does not run the ltlsynt at " + exe + ", which " + *failure
			+ "; set spot-bin to the folder of a patched Spot, such as the "
			"one of the Tau package", {{label::name, "ltlsynt"},
			{label::path, exe}});
	trusted.insert(key);
	return r;
}

result<void> check_ltlsynt(int timeout_sec) {
	return check_ltlsynt(tool_budget(timeout_sec));
}

// Spot allows 32 acceptance sets unless it is built with a larger
// --enable-max-accsets, and a construction of ltlsynt can need more, also
// for a small formula: lar, its default, does for
// FG p0 | (GF p0 <-> (F p1 <-> G p2)). ltlsynt then prints "Too many
// acceptance sets used.  The limit is 32." on stderr and exits 2. That is
// no fault of the tool and no verdict: another construction may decide the
// formula. The line ltlsynt printed, from what it wrote on stderr
// (@p err), or "" when it did not give up so.
static std::string ltlsynt_give_up_line(const std::string& err) {
	const size_t at = err.find("Too many acceptance sets used");
	if (at == std::string::npos) return {};
	std::string line = err.substr(at, err.find('\n', at) - at);
	while (!line.empty() && std::isspace((unsigned char) line.back()))
		line.pop_back();
	return truncate_for_message(line);
}

// The start of the file at @p path, at most @p max bytes; "" when it
// cannot be read.
static std::string file_head(const std::string& path, size_t max = 65536) {
	std::ifstream in(path, std::ios::binary);
	std::string text(max, '\0');
	in.read(text.data(), (std::streamsize) max);
	text.resize((size_t) std::max<std::streamsize>(in.gcount(), 0));
	return text;
}

// The line of a construction that gave up (ltlsynt_give_up_line), from
// the error synthesize_once or synthesize_game_once made of it in @p rep;
// nullopt when @p rep holds no such error.
static std::optional<std::string> ltlsynt_give_up(const report& rep) {
	for (const auto& n : rep.nodes())
		if (n.tag == code::unsupported_operation)
			return node_attr_text(rep, n, label::value).value_or("");
	return std::nullopt;
}

// The constructions asked, in order, after @p asked (empty: lar, the
// default of ltlsynt) gave up on a formula: acd, ps and ds. Not sd: for
// some realizable formulas Spot 2.16.3 builds with it a game the
// environment wins, and answers UNREALIZABLE, which carries no strategy to
// check.
static std::vector<std::string> constructions_after_give_up(
	const std::string& asked)
{
	const std::string gave_up = asked.empty() ? "lar" : asked;
	std::vector<std::string> next;
	for (const char* a : { "acd", "ps", "ds" })
		if (gave_up != a) next.emplace_back(a);
	return next;
}

// A construction of ltlsynt as a message names it.
static std::string construction_name(const std::string& algo) {
	return algo.empty() ? std::string("lar, its default")
		: "--algo=" + algo;
}

// The construction of the ltlsynt call @p opts of a verdict as a message
// names it, with the decomposition it asked, if any.
static std::string construction_name(const synthesis_options& opts) {
	std::string name = construction_name(opts.algo);
	if (!opts.decompose.empty())
		name += ", with --decompose=" + opts.decompose;
	return name;
}

// The warning of a call whose construction @p asked (construction_name)
// gave up on the formula (@p why, the line ltlsynt printed), and whose
// @p what (verdict, game) is that of the construction @p used.
static std::string give_up_warning(const std::string& asked,
	const std::string& why, const std::string& what,
	const std::string& used)
{
	return "ltlsynt gave up on this formula with the construction "
		+ asked + " (" + why + "), so the " + what + " is that of "
		+ used;
}

// The ltlsynt calls of a verdict after the call @p sent gave up on the
// formula: the constructions after its own (constructions_after_give_up),
// then, when @p sent turned the decomposition of ltlsynt off
// (ltl-decompose no), every construction again with it on. Decomposing
// splits the formula into conjuncts that share no output, each solved on
// its own, so each needs fewer acceptance sets than the whole; it is the
// default of ltlsynt, and the formula is realizable exactly when every
// part is, so the verdict is that of the formula. Only how the verdict
// is found changes.
static std::vector<synthesis_options> attempts_after_give_up(
	const synthesis_options& sent)
{
	std::vector<synthesis_options> attempts;
	const auto next = constructions_after_give_up(sent.algo);
	for (const auto& a : next) {
		synthesis_options again = sent;
		again.algo = a;
		attempts.push_back(std::move(again));
	}
	if (sent.decompose.empty() || sent.decompose == "yes") return attempts;
	std::vector<std::string> algos{ sent.algo };
	algos.insert(algos.end(), next.begin(), next.end());
	for (const auto& a : algos) {
		synthesis_options again = sent;
		again.algo = a;
		again.decompose = "yes";
		attempts.push_back(std::move(again));
	}
	return attempts;
}

// With --algo=sd, Spot 2.16.3 answers UNREALIZABLE for some realizable
// formulas, and builds for them a game that the environment wins. Neither
// answer carries a strategy to check, so synthesize and synthesize_game ask
// acd where sd is asked, with this warning; @p what is the verdict or the
// game. sd is still among the constructions of a strategy
// (strategy_constructions), whose strategies are checked, and where an
// UNREALIZABLE answer is a rejected candidate.
static std::string sd_not_asked_warning(const std::string& what) {
	return "the construction --algo=sd is not used: Spot 2.16.3 answers "
		"UNREALIZABLE with it for some realizable formulas, so the " + what
		+ " is that of --algo=acd";
}

// The number of acceptance sets the Spot of ltlsynt allows, from the line
// it printed when a construction gave up (ltlsynt_give_up_line): "Too many
// acceptance sets used.  The limit is 32."; 0 when the line does not say.
static size_t accsets_limit(const std::string& why) {
	const std::string key = "The limit is ";
	const size_t at = why.find(key);
	if (at == std::string::npos) return 0;
	size_t limit = 0;
	for (size_t i = at + key.size(); i < why.size()
		&& std::isdigit((unsigned char) why[i]) && limit < 1000000; ++i)
		limit = limit * 10 + (size_t) (why[i] - '0');
	return limit;
}

// The refusal of a call where every construction asked, named in
// @p names (construction_name) in the order asked, gave up on the formula
// (@p why, the line ltlsynt printed the first time). The formula needs
// more acceptance sets than the Spot that runs ltlsynt was built to
// allow: a limit of that build (its --enable-max-accsets), which no Tau
// option or construction raises, and no verdict. A code::solver_error
// with label::limit, the limit when the line says it: a refusal of the
// backend that names its cause (ltlsynt_failure_unnamed).
template <typename T>
result<T> all_gave_up_refusal(result<T>& r,
	const std::vector<std::string>& names, const std::string& why)
{
	std::string asked;
	for (const auto& n : names) asked += (asked.empty() ? "" : "; ") + n;
	const std::string msg = "ltlsynt cannot decide this formula: every "
		"construction asked (" + asked + ") needs more acceptance sets "
		"than its Spot allows (" + why + "). That limit is set when Spot "
		"is built, not by the formula, and no option of Tau raises it: a "
		"Spot with the patches of the Tau package, configured with a "
		"larger --enable-max-accsets (such as --enable-max-accsets=128) "
		"and given as spot-bin, may decide it";
	if (const size_t limit = accsets_limit(why))
		return r.with_error(code::solver_error, msg,
			{{label::limit, limit}});
	return r.with_error(code::solver_error, msg,
		{{label::name, "ltlsynt"}});
}

// ── checking a strategy against its formula ──────────────────────────────

// The tokens of `ltlfilt --lbt` output: prefix notation, a quoted atom one
// token.
std::vector<std::string> lbt_tokens(const std::string& text) {
	std::vector<std::string> tokens;
	size_t i = 0;
	while (i < text.size()) {
		if (std::isspace((unsigned char) text[i])) { ++i; continue; }
		size_t j = i + 1;
		if (text[i] == '"') {
			// size_t steps: gcc takes `? 2 : 1` for an int that may be
			// negative and reports the += under -Wsign-conversion
			while (j < text.size() && text[j] != '"')
				j += text[j] == '\\' ? size_t{ 2 } : size_t{ 1 };
			j = std::min(j + 1, text.size());
		} else while (j < text.size()
			&& !std::isspace((unsigned char) text[j])) ++j;
		tokens.push_back(text.substr(i, j - i));
		i = j;
	}
	return tokens;
}

// How many operands the LBT token takes; nullopt when it is no token.
static std::optional<int> lbt_arity(const std::string& t) {
	if (t == "!" || t == "X" || t == "F" || t == "G") return 1;
	if (t == "&" || t == "|" || t == "i" || t == "e" || t == "^"
		|| t == "U" || t == "V" || t == "W" || t == "M") return 2;
	if (t == "t" || t == "f") return 0;
	if (t.size() >= 2 && t.front() == '"' && t.back() == '"') return 0;
	if (t.size() >= 2 && t.front() == 'p' && std::all_of(t.begin() + 1,
		t.end(), [](unsigned char c) { return std::isdigit(c); }))
			return 0;
	return std::nullopt;
}

// The formulas no run of a strategy may satisfy, in LBT syntax: for the
// formula of the tokens, read as `A1 -> (... (Ak -> (C1 & ... & Cm)))`,
// one `A1 & ... & Ak & !Ci` per conjunct, a G over a conjunction giving one
// G per conjunct of it. nullopt when the tokens are not one formula.
std::optional<std::vector<std::string>> violation_formulas(
	const std::vector<std::string>& tokens)
{
	const size_t n = tokens.size();
	// end[i]: the token after the subformula that starts at i
	std::vector<size_t> end(n);
	for (size_t i = n; i-- > 0; ) {
		const auto arity = lbt_arity(tokens[i]);
		if (!arity) return std::nullopt;
		end[i] = i + 1;
		for (int k = 0; k < *arity; ++k) {
			if (end[i] >= n) return std::nullopt;
			end[i] = end[end[i]];
		}
	}
	if (n == 0 || end[0] != n) return std::nullopt;
	auto span = [&](size_t i) {
		std::string s = tokens[i];
		for (size_t j = i + 1; j < end[i]; ++j) s += " " + tokens[j];
		return s;
	};
	std::string assumed;
	size_t goal = 0;
	while (tokens[goal] == "i") {
		assumed += "& " + span(goal + 1) + " ";
		goal = end[goal + 1];
	}
	std::vector<std::string> out;
	std::set<std::string> seen;
	// subformulas still to split, with whether a G stands over them
	std::vector<std::pair<size_t, bool>> todo{ { goal, false } };
	while (!todo.empty()) {
		const auto [i, under_g] = todo.back();
		todo.pop_back();
		if (tokens[i] == "&") {
			todo.emplace_back(end[i + 1], under_g);
			todo.emplace_back(i + 1, under_g);
		} else if (tokens[i] == "G"
			&& (tokens[i + 1] == "&" || tokens[i + 1] == "G")) {
			todo.emplace_back(i + 1, true);
		} else {
			std::string f = assumed + "! "
				+ (under_g ? "G " : "") + span(i);
			if (seen.insert(f).second) out.push_back(std::move(f));
		}
	}
	return out;
}

// What the strategy checks give Spot: the graph Tau runs, and the names
// of the outputs of @p outputs that are in it.
struct strategy_check_graph {
	std::string hoa;
	std::vector<std::string> outputs;
};

// The strategy @p hoa as Tau runs it: exactly the states and edges that
// hoa_scan::scan keeps (parse_hoa gives them to the interpreter), written
// out as HOA with trivial acceptance and no other header item or mark.
// Spot reads more of the HOA syntax than the scanner (comments, indented
// edges), and reads its acceptance condition, which Tau does not: the
// raw text could make the check judge another graph. An empty guard,
// which the scanner reads as true, is written `t`. With @p outputs the
// propositions are named a0, a1, ... in the order of the `AP:` item, so
// that the projection lists depend on how many outputs the graph has,
// not on their names or on outputs it does not have. Duplicate AP names,
// invalid HOA, are refused.
static result<strategy_check_graph> graph_for_strategy_check(
	const std::string& hoa, const std::vector<std::string>* outputs = nullptr)
{
	result<strategy_check_graph> r;
	TAU_TRY(auto graph, hoa_scan::scan(hoa, "the HOA strategy"));
	strategy_check_graph checked;
	std::set<std::string> selected;
	if (outputs) selected.insert(outputs->begin(), outputs->end());
	std::ostringstream text;
	text << "HOA: v1\nStates: " << graph.num_states << "\nStart: "
		<< graph.start << "\nAP: " << graph.aps.size();
	std::set<std::string_view> seen;
	for (size_t i = 0; i < graph.aps.size(); ++i) {
		const auto& ap = graph.aps[i];
		if (!seen.insert(ap).second)
			return r.with_error(code::parse_error,
				"duplicate HOA atomic proposition", {{label::name, ap}});
		if (outputs) {
			const auto name = "a" + std::to_string(i);
			text << ' ' << std::quoted(name);
			if (selected.contains(ap)) checked.outputs.push_back(name);
		} else text << ' ' << std::quoted(ap);
	}
	text << "\nAcceptance: 0 t\n--BODY--\n";
	// parse_hoa appends the edges of every block of a state, in order
	std::vector<std::vector<const hoa_scan::state*>> blocks(
		graph.num_states);
	for (const auto& state : graph.states) blocks[state.n].push_back(&state);
	for (size_t i = 0; i < blocks.size(); ++i) {
		text << "State: " << i << '\n';
		for (const auto* block : blocks[i])
			for (const auto& edge : block->edges) {
				const std::string_view guard(edge.guard);
				text << '[' << (guard.find_first_not_of(" \t")
					== std::string_view::npos ? std::string_view("t")
					: guard) << "] " << edge.dst << '\n';
			}
	}
	text << "--END--\n";
	checked.hoa = std::move(text).str();
	return r.with_value(std::move(checked));
}

// strategy_satisfies within @p budget, which its tools share.
static result<bool> strategy_satisfies(const std::string& formula,
	const std::string& hoa, const tool_budget& budget)
{
	result<bool> r;
	auto zero = [](int c) { return c == 0; };
	TAU_TRY(auto ftmp, fs::temp_file::create("tau_lang", formula + "\n"));
	TAU_TRY(auto lbt, spawn_within(budget, {"ltlfilt", "--lbt", "-F",
		ftmp.path()}, zero));
	const auto checks = violation_formulas(lbt_tokens(lbt));
	if (!checks)
		return r.with_error(code::solver_error, "ltlfilt printed no "
			"formula the strategy check can take apart",
			{{label::value, truncate_for_message(lbt)}});
	std::string text;
	for (const auto& c : *checks) text += c + "\n";
	TAU_TRY(auto ctmp, fs::temp_file::create("tau_lang", text));
	// any automaton of the language will do, so the cheapest translation
	TAU_TRY(auto automata, spawn_within(budget, {"ltl2tgba", "--any",
		"--low", "--lbt-input", "-F", ctmp.path()}, zero));
	TAU_TRY(auto atmp, fs::temp_file::create("tau_check", automata));
	// The strategy is run as its graph: the formula Tau executes follows
	// every edge and reads no acceptance condition, so every run of the
	// graph must satisfy the formula, and the check is made on the graph
	// with trivial acceptance. Under a condition such as `Inf(0)` Spot
	// would leave out the runs that the condition rejects, which an input
	// can force.
	TAU_TRY(auto graph, graph_for_strategy_check(hoa));
	TAU_TRY(auto stmp, fs::temp_file::create("tau_strategy", graph.hoa));
	// --intersect keeps the automata that share a word with the strategy;
	// -c counts them, and exits 1 when there are none
	TAU_TRY(auto count, spawn_within(budget, {"autfilt",
		"--intersect=" + stmp.path(), "-c", atmp.path()},
		[](int c) { return c == 0 || c == 1; }));
	while (!count.empty() && std::isspace((unsigned char) count.back()))
		count.pop_back();
	if (count.empty() || !std::all_of(count.begin(), count.end(),
		[](unsigned char c) { return std::isdigit(c); }))
			return r.with_error(code::solver_error,
				"autfilt printed no count of automata",
				{{label::value, truncate_for_message(count)}});
	return r.with_value(count == "0");
}

result<bool> strategy_satisfies(const std::string& formula,
	const std::string& hoa, int timeout_sec)
{
	return strategy_satisfies(formula, hoa, tool_budget(timeout_sec));
}

// `--remove-ap=` arguments that name @p names between them, each of at
// most @p max_chars characters unless one name alone is longer.
std::vector<std::string> remove_ap_arguments(
	const std::vector<std::string>& names,
	size_t max_chars)
{
	static const std::string option = "--remove-ap=";
	std::vector<std::string> args;
	for (const auto& n : names) {
		if (args.empty() || args.back().size() + 1 + n.size() > max_chars)
			args.push_back(option + n);
		else args.back() += "," + n;
	}
	return args;
}

// strategy_answers_every_input within @p budget, which its tools share.
// @p max_chars: the longest `--remove-ap=` argument of one autfilt call.
static result<bool> strategy_answers_every_input(const std::string& hoa,
	const std::vector<std::string>& outs, const tool_budget& budget,
	size_t max_chars)
{
	result<bool> r;
	auto zero = [](int c) { return c == 0; };
	// Two kinds of call: autfilt tests --is-complete on the automaton it
	// reads, before its transformations, so the projection is made first.
	// The list of outputs must fit a command line (MAX_ARG_STRLEN on
	// Linux, the whole line on Windows), as the lists of ltlsynt must
	// (add_proposition_lists): the outputs go under short names, and a
	// list still too long for one call is projected away over several.
	TAU_TRY(auto in, graph_for_strategy_check(hoa, &outs));
	const auto lists = remove_ap_arguments(in.outputs, max_chars);
	std::string projected = std::move(in.hoa);
	size_t k = 0;
	do {
		TAU_TRY(auto stmp, fs::temp_file::create("tau_strategy",
			projected));
		std::vector<std::string> argv{ "autfilt" };
		if (k == 0) argv.push_back("--remove-unreachable-states");
		if (k < lists.size()) argv.push_back(lists[k]);
		argv.push_back(stmp.path());
		TAU_TRY(auto out, spawn_within(budget, argv, zero));
		projected = std::move(out);
	} while (++k < lists.size());
	TAU_TRY(auto ptmp, fs::temp_file::create("tau_strategy", projected));
	// --is-complete keeps a complete automaton; -c counts, and exits 1
	// when none is kept
	TAU_TRY(auto count, spawn_within(budget, { "autfilt", "--is-complete",
		"-c", ptmp.path() }, [](int c) { return c == 0 || c == 1; }));
	while (!count.empty() && std::isspace((unsigned char) count.back()))
		count.pop_back();
	if (count != "0" && count != "1")
		return r.with_error(code::solver_error,
			"autfilt printed no count of automata",
			{{label::value, truncate_for_message(count)}});
	return r.with_value(count == "1");
}

result<bool> strategy_answers_every_input(const std::string& hoa,
	const std::vector<std::string>& outs, int timeout_sec,
	size_t max_chars)
{
	return strategy_answers_every_input(hoa, outs, tool_budget(timeout_sec),
		max_chars);
}

result<bool> strategy_answers_every_input(const std::string& hoa,
	const std::vector<std::string>& outs, int timeout_sec)
{
	return strategy_answers_every_input(hoa, outs, timeout_sec,
		ltlsynt_max_list_chars);
}

// The constructions of ltlsynt (`--algo=`) in the order they are asked for
// a strategy that satisfies its formula: @p first, the one of the call,
// then the others. An empty name is the default of ltlsynt, which is `lar`.
std::vector<std::string> strategy_constructions(
	const std::string& first)
{
	std::vector<std::string> algos{ first };
	const std::string asked = first.empty() ? "lar" : first;
	for (const char* a : { "acd", "ps", "ds", "sd", "lar.old", "lar" })
		if (asked != a) algos.emplace_back(a);
	return algos;
}

// ── public surface ───────────────────────────────────────────────────────

// One ltlsynt call of `synthesize`, on the formula in the file @p path,
// without the check of `opts.check`, under a watchdog of @p watchdog
// seconds (0 for none). @p watchdog is nullopt once the time of the request,
// @p timeout_sec, is spent, and then ltlsynt does not start. Either way the
// request has reached the time limit its caller set, and the error says so
// (with `label::timeout`).
// @p exited_without_verdict is set when ltlsynt ran and exited with an
// error code, neither missing from PATH nor stopped by the watchdog.
// @p original: the names that the short names of the file, @p ins, @p outs
// and `opts.unobservable_ins` stand for (ltlsynt_names::original); the
// strategy comes back under the names they stand for.
static result<synthesis_verdict> synthesize_once(const std::string& path,
	const std::vector<std::string>& ins,
	const std::vector<std::string>& outs, std::optional<int> watchdog,
	int timeout_sec, const synthesis_options& opts,
	bool& exited_without_verdict,
	const std::map<std::string, std::string>& original = {})
{
	result<synthesis_verdict> r;
	exited_without_verdict = false;
	if (!watchdog)
		return r.with_error(code::solver_error, "ltlsynt was not started: "
			+ request_time_limit_reached(timeout_sec),
			{{label::timeout, timeout_sec}});

	std::vector<std::string> argv = {"ltlsynt", "-F", path};
	if (!r.merge_ok(add_ltlsynt_propositions(argv, ins, outs,
		opts.unobservable_ins)))
		return r.with_error(code::internal_error, "internal error: "
			"ltlsynt was not started, and gave no verdict");
	if (!opts.algo.empty()) argv.push_back("--algo=" + opts.algo);
	if (!opts.decompose.empty())
		argv.push_back("--decompose=" + opts.decompose);
	if (!opts.simplify.empty())
		argv.push_back("--simplify=" + opts.simplify);
	if (opts.moore) argv.push_back("--semantics=Moore");
	if (opts.aiger) argv.push_back("--aiger");
	if (opts.aiger || opts.verify) argv.push_back("--verify");
	// Spot 2.16's global equivalence is off in every call: it replaces an
	// output equivalent to an input without reading --unobservable-ins, so
	// G(o0 <-> h) comes out REALIZABLE with h hidden; and up to 2.16.3 it
	// reads a disjunction at the first step as one at every step, so
	// Fp & (i | p) & (!i | !p) comes out UNREALIZABLE, which the patch 0005
	// of scripts/dep/common/spot/patches fixes. The game of
	// synthesize_game turns it off too.
	argv.push_back("--global-equivalence=no");

	// Under a SAT level of --simplify, Spot 2.16 prints the verdict, warns
	// that two internal options were not used and exits 2; the verdict line
	// required below still tells that run from a failed one, and stderr a
	// construction that gave up.
	const bool sat_level = opts.simplify.find("sat") != std::string::npos;
	auto exit_ok = [sat_level](int c) {
		return c == 0 || c == 1 || (sat_level && c == 2);
	};
	// what ltlsynt writes on stderr tells a construction that gave up on
	// the formula from a tool that failed
	TAU_TRY(auto err, fs::temp_file::create("tau_lang_err", ""));
	spawn_options with_err = spot_spawn_options();
	with_err.stderr_path = err.path();
	auto spawned = spawn_capture(argv, *watchdog, exit_ok, with_err);
	if (!spawned.has_value()) {
		// spawn_capture decided the process-level fact (not found, killed,
		// exited oddly) and recorded it; this adds what that means for a
		// realizability request, on top of the merged child report.
		bool not_found = report_has_code(spawned.report(), code::not_found);
		bool timed_out = report_has_attr(spawned.report(), label::timeout);
		exited_without_verdict = !not_found && !timed_out;
		r.merge(std::move(spawned));
		if (exited_without_verdict)
			if (auto why = ltlsynt_give_up_line(file_head(err.path()));
				!why.empty())
				return r.with_error(code::unsupported_operation,
					"ltlsynt gave up on this formula with the "
					"construction " + construction_name(opts) + ": "
					+ why, {{label::value, why}});
		if (not_found)
			return r.with_error(code::solver_error,
				ltlsynt_missing_message());
		if (timed_out)
			return r.with_error(code::solver_error,
				"ltlsynt gave no verdict: "
				+ request_time_limit_reached(timeout_sec),
				{{label::timeout, timeout_sec}});
		return r.with_error(code::internal_error,
			"internal error: ltlsynt exited without a verdict");
	}

	auto verdict = parse_verdict_line(spawned.value());
	// under a SAT level, exit_ok accepts the exit 2 of a construction that
	// gave up too, and only stderr tells that run
	if (!verdict)
		if (auto why = ltlsynt_give_up_line(file_head(err.path()));
			!why.empty())
		{
			exited_without_verdict = true;
			return r.with_error(code::unsupported_operation,
				"ltlsynt gave up on this formula with the construction "
				+ construction_name(opts) + ": " + why,
				{{label::value, why}});
		}
	if (!verdict)
		return r.with_error(code::internal_error,
			"internal error: the output of ltlsynt carried no verdict "
			"line", {{label::value, truncate_for_message(
				spawned.value())}});
	if (!verdict->realizable)
		return r.with_value(synthesis_verdict{false, std::string()});
	// --verify follows the strategy with a note on a line of its own; a
	// strategy without it is one Spot did not verify.
	if (opts.aiger || opts.verify) {
		const bool circuit = opts.aiger;
		if (!cut_at_note(verdict->body, circuit ? "Circuit was verified"
			: "/*Strategy was verified*/"))
			return r.with_error(code::internal_error, circuit
				? "internal error: ltlsynt did not verify the AIGER "
					"circuit"
				: "internal error: ltlsynt did not verify the strategy",
				{{label::value, truncate_for_message(verdict->body)}});
	}
	if (original.empty())
		return r.with_value(synthesis_verdict{true,
			std::move(verdict->body)});
	// the strategy names the propositions as the caller gave them
	if (opts.aiger)
		return r.with_value(synthesis_verdict{true,
			restore_aiger_names(verdict->body, original)});
	TAU_TRY(auto strategy, restore_hoa_names(verdict->body, original));
	return r.with_value(synthesis_verdict{true, std::move(strategy)});
}

result<synthesis_verdict> synthesize(const std::string& formula,
	const std::vector<std::string>& ins,
	const std::vector<std::string>& outs, int timeout_sec,
	const synthesis_options& opts)
{
	if (opts.algo == "sd") {
		synthesis_options acd = opts;
		acd.algo = "acd";
		auto r = synthesize(formula, ins, outs, timeout_sec, acd);
		r.warning(sd_not_asked_warning("verdict"));
		return r;
	}
	result<synthesis_verdict> r;
	// the probes of ltlsynt, every ltlsynt call and every tool of a check
	// share the time of the request
	const tool_budget budget(timeout_sec);
	// no verdict of an ltlsynt that answers some formulas wrongly
	TAU_TRY_VOID(check_ltlsynt(budget));

	// -F path avoids both shell-escaping and the Linux MAX_ARG_STRLEN
	// limit (131072) that an inline --formula="..." argument hits once a
	// formula grows (a skeleton over many constants).
	// Propositions that do not fit a command line go to ltlsynt under
	// short names, and its strategy comes back under theirs. Every call
	// below sends `names` and `sent`, never the lists of the caller; the
	// check of a strategy reads it under the names of the caller.
	TAU_TRY(auto names, ltlsynt_names_for(formula, ins, outs,
		opts.unobservable_ins));
	synthesis_options sent = opts;
	sent.unobservable_ins = names.unobservable;
	TAU_TRY(auto tmp, fs::temp_file::create("tau_lang",
		names.formula + "\n"));

	bool exited = false;
	// One ltlsynt call with @p o under the watchdog @p watchdog. Spot
	// 2.16.3 decomposes some formulas, such as G(i & q) -> (Gq & Gi), into
	// a part it simplifies to true, and then exits with "access to
	// non-existing child" (the patch 0006 of scripts/dep/common/spot/patches
	// fixes it): a call that exited with no verdict, not a construction
	// that gave up, is asked once more with the decomposition off. The
	// formula is realizable exactly when every part is, so only how the
	// verdict is found changes.
	auto once = [&](const synthesis_options& o,
		std::optional<int> watchdog) -> result<synthesis_verdict>
	{
		auto got = synthesize_once(tmp.path(), names.ins, names.outs,
			watchdog, timeout_sec, o, exited, names.original);
		if (got.has_value() || !exited || o.decompose == "no"
			|| ltlsynt_give_up(got.report()))
			return got;
		synthesis_options undecomposed = o;
		undecomposed.decompose = "no";
		return synthesize_once(tmp.path(), names.ins, names.outs,
			budget.left(), timeout_sec, undecomposed, exited,
			names.original);
	};
	synthesis_options used = sent;
	auto first = once(sent, budget.left());
	// A construction that gave up on the formula for want of acceptance
	// sets (ltlsynt_give_up_line) leaves the verdict to the next one
	// (attempts_after_give_up). One asked for (ltl-synth-algo) chooses
	// how the verdict is found, not the verdict, so it is replaced too,
	// with a warning; lar, the default, gives up for small formulas, and
	// is replaced silently. A decomposition turned off (ltl-decompose no)
	// is turned on, with a warning, only once every construction gave up
	// without it. Any other failure, a call the watchdog killed included,
	// is not asked again: it is no give-up.
	if (!first.has_value())
		if (auto why = ltlsynt_give_up(first.report())) {
			// Each construction that gave up is a rejected candidate,
			// its errors warnings: left as errors, their
			// code::unsupported_operation would read as a refused shape
			// to the decision.
			const char* gave_up = "ltlsynt gave no verdict with this "
				"construction";
			std::vector<std::string> asked{ construction_name(sent) };
			append_rejected_candidate(r, gave_up, asked.back(),
				std::move(first).report());
			bool decided = false;
			for (const auto& again : attempts_after_give_up(sent)) {
				auto next = once(again, budget.left());
				asked.push_back(construction_name(again));
				if (!next.has_value() && ltlsynt_give_up(next.report())) {
					append_rejected_candidate(r, gave_up, asked.back(),
						std::move(next).report());
					continue;
				}
				if (next.has_value()) {
					used = again;
					if (!opts.algo.empty()
						|| again.decompose != sent.decompose)
						next.warning(give_up_warning(asked.front(), *why,
							"verdict", asked.back()));
					// the verdict is this construction's: why the ones
					// before it gave up stays in the report, for a
					// reprint, and no print shows it
					hide_rejected_candidates(r.report(),
						[](const std::string&) {});
				}
				first = std::move(next);
				decided = true;
				break;
			}
			if (!decided) return all_gave_up_refusal(r, asked, *why);
		}
	// ltlsynt checks an AIGER circuit, and a strategy asked with --verify,
	// itself; an unrealizable answer has no strategy
	if (!opts.check || opts.aiger || opts.verify || !first.has_value()
		|| !first.value().realizable)
	{
		auto answer = r.merge_take(std::move(first));
		if (!answer) return r;
		return r.with_value(std::move(*answer));
	}
	// The verdict is ltlsynt's, and its strategy is used only when it
	// satisfies the formula: Spot 2.16 answers some formulas REALIZABLE,
	// rightly, with a strategy of its default construction that does not.
	// A wrong strategy would be run, and the check of a strategy against
	// the data would trust it.
	const auto algos = strategy_constructions(used.algo);
	auto name = [](const std::string& a) {
		return a.empty() ? std::string("the default construction")
			: "--algo=" + a;
	};
	// The time limit of the request reached before a strategy was checked:
	// no construction was left to ask, or a check was stopped. That limit
	// is the answer, never an internal error.
	auto out_of_time = [&]() -> result<synthesis_verdict> {
		return r.with_error(code::solver_error, "ltlsynt answered "
			"REALIZABLE, and " + request_time_limit_reached(timeout_sec)
			+ " before a construction of it gave a strategy that "
			"satisfies the formula (ltl-verify-strategy)",
			{{label::timeout, timeout_sec}});
	};
	// a check that failed because the time of the request ran out
	auto stopped = [](const report& rep) {
		return report_has_attr(rep, label::timeout);
	};
	// the constructions whose strategy was not used, in order, and the
	// ones among them, sd aside, that answered UNREALIZABLE: sd answers
	// UNREALIZABLE for some realizable formulas (sd_not_asked_warning)
	std::vector<std::string> rejected, contradicting;
	for (size_t k = 0; k < algos.size(); ++k) {
		synthesis_options now = used;
		now.algo = algos[k];
		// a further construction is one more launch of ltlsynt, when the
		// time of the request leaves room for it
		const auto left = budget.left();
		if (k > 0) {
			if (!left) return out_of_time();
			r.report().count("ltlsynt_relaunches", (size_t) 1);
		}
		auto got = k == 0 ? std::move(first) : once(now, left);
		if (!got.has_value() || !got.value().realizable) {
			const bool answered = got.has_value();
			// a construction the time ran out on leaves none to the next
			const bool timed_out = !answered
				&& report_has_attr(got.report(), label::timeout);
			append_rejected_candidate(r, answered
				? "ltlsynt answered UNREALIZABLE after REALIZABLE"
				: "ltlsynt gave no strategy", name(algos[k]),
				std::move(got).report());
			if (timed_out) return out_of_time();
			rejected.push_back(name(algos[k]));
			if (answered && algos[k] != "sd")
				contradicting.push_back(name(algos[k]));
			continue;
		}
		auto checked = strategy_satisfies(formula, got.value().hoa, budget);
		if (!checked.has_value()) {
			// no rejection: the same tools would fail on the strategy
			// of another construction
			const bool limit = stopped(checked.report());
			r.append(std::move(got).report());
			r.merge(std::move(checked));
			if (limit) return out_of_time();
			return r.with_error(code::internal_error, "internal error: "
				"the strategy of ltlsynt could not be checked against "
				"its formula (ltl-verify-strategy; false uses it "
				"unchecked)");
		}
		bool satisfies = checked.value();
		r.append(std::move(checked).report());
		// its runs satisfy the formula, and it has a run for every input
		if (satisfies) {
			auto answers = strategy_answers_every_input(
				got.value().hoa, outs, budget, ltlsynt_max_list_chars);
			if (!answers.has_value()) {
				const bool limit = stopped(answers.report());
				r.append(std::move(got).report());
				r.merge(std::move(answers));
				if (limit) return out_of_time();
				return r.with_error(code::internal_error, "internal "
					"error: the strategy of ltlsynt could not be checked "
					"against its inputs (ltl-verify-strategy; false uses "
					"it unchecked)");
			}
			satisfies = answers.value();
		}
		if (satisfies) {
			synthesis_verdict v = std::move(got.value());
			r.append(std::move(got).report());
			return r.with_value(std::move(v));
		}
		r.report().count("ltlsynt_rejected_strategies", (size_t) 1);
		append_rejected_candidate(r, "the strategy does not satisfy the "
			"formula", name(algos[k]), std::move(got).report());
		rejected.push_back(name(algos[k]));
	}
	auto listed = [](const std::vector<std::string>& names) {
		std::string text;
		for (const auto& n : names) text += (text.empty() ? "" : ", ") + n;
		return text;
	};
	// No strategy is used, and the verdict stands on ltlsynt's word, as it
	// does with the check off; not when a construction contradicts it, as
	// then ltlsynt has answered both ways and neither answer is checked.
	if (!contradicting.empty())
		return r.with_error(code::internal_error, "internal error: ltlsynt "
			"answered REALIZABLE, then UNREALIZABLE with "
			+ listed(contradicting) + ", and no construction of it gave a "
			"strategy that satisfies the formula (ltl-verify-strategy)");
	// The verdict comes without a strategy: a caller that runs or refines
	// one refuses the formula (call_ltlsynt), and this warning names the
	// constructions whose strategy was rejected.
	r.warning("ltlsynt answered REALIZABLE, and no construction of it gave "
		"a strategy that satisfies the formula (ltl-verify-strategy; "
		"rejected: " + listed(rejected) + "): the verdict comes without a "
		"strategy");
	return r.with_value(synthesis_verdict{ true, std::string() });
}

result<bool> realizability(const std::string& formula,
	const std::vector<std::string>& ins,
	const std::vector<std::string>& outs, const synthesis_options& opts,
	const std::function<bool(const std::function<bool()>&)>& meanwhile)
{
	result<bool> r;
	// bounded by the limits of the command alone
	const tool_budget budget(0);
	TAU_TRY_VOID(check_ltlsynt(budget));
	TAU_TRY(auto names, ltlsynt_names_for(formula, ins, outs,
		opts.unobservable_ins));
	TAU_TRY(auto tmp, fs::temp_file::create("tau_lang",
		names.formula + "\n"));
	// as in synthesize_once
	std::vector<std::string> argv = { "ltlsynt", "-F", tmp.path(),
		"--realizability", "--global-equivalence=no" };
	if (!r.merge_ok(add_ltlsynt_propositions(argv, names.ins, names.outs,
		names.unobservable))) return r;
	// sd answers UNREALIZABLE for some realizable formulas
	// (sd_not_asked_warning)
	if (!opts.algo.empty()) argv.push_back("--algo="
		+ (opts.algo == "sd" ? "acd" : opts.algo));
	if (!opts.decompose.empty())
		argv.push_back("--decompose=" + opts.decompose);
	if (!opts.simplify.empty())
		argv.push_back("--simplify=" + opts.simplify);
	TAU_TRY(auto err, fs::temp_file::create("tau_lang_err", ""));
	spawn_options beside = spot_spawn_options();
	beside.stderr_path = err.path();
	beside.meanwhile = meanwhile;
	TAU_TRY(auto text, spawn_capture(argv, budget.left().value_or(0),
		[](int c) { return c == 0 || c == 1; }, beside));
	const auto verdict = parse_verdict_line(text);
	if (!verdict) return r.with_error(code::solver_error,
		"ltlsynt --realizability printed no verdict",
		{{label::value, truncate_for_message(text)}});
	return r.with_value(bool{ verdict->realizable });
}

// One ltlsynt call of `synthesize_game`, with the construction @p algo,
// under a watchdog of what @p budget, the time of the request, leaves.
// When it leaves nothing, or the watchdog stops ltlsynt, the request has
// reached the time limit its caller set, and the error says so (with
// `label::timeout`).
static result<std::string> synthesize_game_once(const std::string& formula,
	const std::vector<std::string>& ins,
	const std::vector<std::string>& outs, const tool_budget& budget,
	const std::string& algo,
	const std::vector<std::string>& unobservable_ins,
	const std::map<std::string, std::string>& original = {})
{
	result<std::string> r;
	const auto watchdog = budget.left();
	if (!watchdog)
		return r.with_error(code::solver_error, "ltlsynt was not started: "
			+ request_time_limit_reached(budget.seconds),
			{{label::timeout, budget.seconds}});

	TAU_TRY(auto tmp, fs::temp_file::create("tau_lang_game", formula + "\n"));

	// --polarity=no: keep the genuine arena (every sys alternative, real
	// acceptance) instead of ltlsynt's constant-output-substituted one, so
	// a re-solve under a different feasibility notion is sound (ALG-D-28).
	// --decompose=no: a decomposed spec prints one game per part; the
	// data game needs a single game carrying every atom.
	// --global-equivalence=no and --bypass=no: both preprocessings keep
	// the propositional winner but may change the letters the game reads,
	// and the data game plays those letters on the data, so it needs the
	// exact language of the skeleton.
	std::vector<std::string> argv = {
	    "ltlsynt", "-F", tmp.path(),
	    "--polarity=no", "--decompose=no", "--global-equivalence=no",
	    "--bypass=no", "--print-game-hoa"};
	if (!r.merge_ok(add_ltlsynt_propositions(argv, ins, outs,
		unobservable_ins)))
		return r.with_error(code::solver_error, "ltlsynt was not started; "
			"the parity game could not be built");
	if (!algo.empty()) argv.push_back("--algo=" + algo);

	auto exit_ok = [](int c) { return c == 0 || c == 1; };
	// as in synthesize_once: stderr tells a construction that gave up
	TAU_TRY(auto err, fs::temp_file::create("tau_lang_err", ""));
	spawn_options with_err = spot_spawn_options();
	with_err.stderr_path = err.path();
	auto spawned = spawn_capture(argv, *watchdog, exit_ok, with_err);
	if (!spawned.has_value()) {
		bool not_found = report_has_code(spawned.report(), code::not_found);
		bool timed_out = report_has_attr(spawned.report(), label::timeout);
		r.merge(std::move(spawned));
		if (!not_found && !timed_out)
			if (auto why = ltlsynt_give_up_line(file_head(err.path()));
				!why.empty())
				return r.with_error(code::unsupported_operation,
					"ltlsynt gave up on the game of this formula with the "
					"construction " + construction_name(algo) + ": " + why,
					{{label::value, why}});
		if (not_found)
			return r.with_error(code::solver_error,
				ltlsynt_missing_message());
		if (timed_out)
			return r.with_error(code::solver_error,
				"ltlsynt --print-game-hoa printed no game: "
				+ request_time_limit_reached(budget.seconds),
				{{label::timeout, budget.seconds}});
		return r.with_error(code::solver_error,
			"ltlsynt --print-game-hoa produced no game");
	}
	// the game names the propositions as the caller gave them
	TAU_TRY(auto game, restore_hoa_names(spawned.value(), original));
	return r.with_value(std::move(game));
}

result<std::string> synthesize_game(const std::string& formula,
	const std::vector<std::string>& ins,
	const std::vector<std::string>& outs, int timeout_sec,
	const std::string& algo,
	const std::vector<std::string>& unobservable_ins)
{
	if (algo == "sd") {
		auto r = synthesize_game(formula, ins, outs, timeout_sec, "acd",
			unobservable_ins);
		r.warning(sd_not_asked_warning("game"));
		return r;
	}
	// the probes of ltlsynt and every construction asked share the time
	// of the request
	const tool_budget budget(timeout_sec);
	// no game of an ltlsynt that answers some formulas wrongly
	if (result<std::string> r; !r.merge_ok(check_ltlsynt(budget))) return r;
	// as in synthesize: short names for propositions that do not fit a
	// command line, the game under the names of the caller
	result<std::string> unnamed;
	auto got = unnamed.merge_take(ltlsynt_names_for(formula, ins, outs,
		unobservable_ins));
	if (!got) return unnamed;
	const ltlsynt_names& names = *got;
	auto game = synthesize_game_once(names.formula, names.ins, names.outs,
		budget, algo, names.unobservable, names.original);
	std::optional<std::string> why;
	if (!game.has_value()) why = ltlsynt_give_up(game.report());
	if (!why) return game;
	// the construction gave up on the formula: the game is that of the
	// next one that does not, with a warning. As in synthesize, each
	// construction that gave up is a rejected candidate, its errors
	// warnings, so that a later failure (the time limit of the request, a
	// missing tool) or the give-up of every construction still tells which
	// ones refused the game and why.
	const char* gave_up = "ltlsynt gave no verdict with this construction";
	const auto next_algos = constructions_after_give_up(algo);
	result<std::string> r;
	append_rejected_candidate(r, gave_up, construction_name(algo),
		std::move(game).report());
	for (const auto& a : next_algos) {
		auto next = synthesize_game_once(names.formula, names.ins,
			names.outs, budget, a, names.unobservable, names.original);
		if (!next.has_value() && ltlsynt_give_up(next.report())) {
			append_rejected_candidate(r, gave_up, construction_name(a),
				std::move(next).report());
			continue;
		}
		if (next.has_value()) {
			next.warning(give_up_warning(construction_name(algo), *why,
				"game", construction_name(a)));
			// the game is this construction's: why the ones before it
			// gave up stays in the report, for a reprint, and no print
			// shows it
			hide_rejected_candidates(r.report(),
				[](const std::string&) {});
		}
		auto answer = r.merge_take(std::move(next));
		if (!answer) return r;
		return r.with_value(std::move(*answer));
	}
	// Every construction gave up; each one's give-up is a rejected
	// candidate of r already. The game is one game of the whole formula
	// (--decompose=no: tau reads one game), so no decomposition is asked
	// here.
	std::vector<std::string> asked{ construction_name(algo) };
	for (const auto& a : next_algos) asked.push_back(construction_name(a));
	return all_gave_up_refusal(r, asked, *why);
}

result<std::string> to_dot(const std::string& hoa_text, int timeout_sec) {
	result<std::string> r;
	TAU_TRY(auto tmp, fs::temp_file::create("tau_strategy", hoa_text));
	TAU_TRY(auto dot, spawn_capture({"autfilt", "--dot", tmp.path()},
		timeout_sec, [](int c) { return c == 0; }, spot_spawn_options()));
	return r.with_value(std::move(dot));
}

result<bool> is_tautology(const std::string& formula, int timeout_sec) {
	result<bool> r;
	// a file, as in synthesize: a long formula passed inline exceeds
	// MAX_ARG_STRLEN
	TAU_TRY(auto tmp, fs::temp_file::create("tau_lang", formula + "\n"));
	TAU_TRY(auto out, spawn_capture({"ltlfilt", "-r", "-F", tmp.path()},
		timeout_sec, [](int c) { return c == 0; }, spot_spawn_options()));
	while (!out.empty() && std::isspace((unsigned char) out.back()))
		out.pop_back();
	return r.with_value(out == "1");
}

result<std::string> from_ltlf(const std::string& formula,
	const std::string& alive, int timeout_sec)
{
	result<std::string> r;
	TAU_TRY(auto tmp, fs::temp_file::create("tau_lang", formula + "\n"));
	TAU_TRY(auto out, spawn_capture({"ltlfilt", "--from-ltlf=" + alive,
		"-F", tmp.path()}, timeout_sec, [](int c) { return c == 0; },
		spot_spawn_options()));
	while (!out.empty() && std::isspace((unsigned char) out.back()))
		out.pop_back();
	if (out.empty())
		return r.with_error(code::solver_error,
			"ltlfilt printed no formula for an LTLf formula",
			{{label::value, truncate_for_message(formula)}});
	return r.with_value(std::move(out));
}

result<std::vector<bool>> are_tautologies(
	const std::vector<std::string>& formulas, int timeout_sec)
{
	result<std::vector<bool>> r;
	if (formulas.empty()) return r.with_value(std::vector<bool>{});
	std::string text;
	for (const auto& f : formulas) text += f + "\n";
	TAU_TRY(auto tmp, fs::temp_file::create("tau_lang", text));
	TAU_TRY(auto out, spawn_capture({"ltlfilt", "-r", "-F", tmp.path()},
		timeout_sec, [](int c) { return c == 0; }, spot_spawn_options()));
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

bool available(int timeout_sec) {
	// the spot-bin the answer was probed with, and the answer
	static std::optional<std::pair<std::string, bool>> probed;
	if (probed && probed->first == spot_bin_param) return probed->second;
	auto probe = spawn_capture({"ltlsynt", "--version"}, timeout_sec,
		[](int) { return true; });
	// a tool the watchdog stopped was found
	const bool found = probe.has_value()
		|| !report_has_code(probe.report(), code::not_found);
	probed.emplace(spot_bin_param, found);
	return found;
}

} // namespace idni::tau_lang
