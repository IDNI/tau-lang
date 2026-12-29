// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// ltl_aba_synthesis.tmpl.h - HOA parsing and the tau-lang side of ltlsynt
// calls. The Spot tool calls (argv, tempfiles, the exit-code convention)
// live in backends/spot/spot.h, the spawn in spawn_capture.h; call_ltlsynt builds
// the request, calls the backend, and interprets the verdict.

#ifndef __IDNI__TAU__LTL_ABA_SYNTHESIS_TMPL_H__
#define __IDNI__TAU__LTL_ABA_SYNTHESIS_TMPL_H__

#include "backends/spot/spot.h"
#include "reset_hooks.h"
#include "ltl_strategy_minimize.h"
#include "hoa_scan.h"
#include <algorithm>
#include <iomanip>
#include <sstream>
#include <cctype>
#include <cerrno>
#include <climits>
#include <string_view>

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "ltl_aba"

namespace idni::tau_lang {

// An ltlsynt call gets what is left of the time limit of the command, and
// its memory counts in the command's memory limit (spawn_capture,
// global_limits.h); no call has a bound of its own.

// ltlsynt_available() is declared in ltl_aba.h and used throughout the test
// suites as a doctest::skip() gate; it delegates to the backend's one probe,
// which runs again when spot-bin changes. Like every ltlsynt call it has no
// bound of its own.
/** @internal @copydoc ltlsynt_available @endinternal */
inline bool ltlsynt_available() { return available(0); }

// The ltlsynt options of a verdict, from ltl-synth-algo, ltl-decompose,
// ltl-simplification and ltl-verify-strategy.
inline synthesis_options ltlsynt_options() {
	synthesis_options opts{ ltl_synth_algo_param, ltl_decompose_param,
		ltl_simplification_param };
	opts.check = ltl_verify_strategy_param;
	return opts;
}

// ltlsynt_options() for a game over @p input_props: the testers among them
// that the system does not see (hidden_tester_props) go as
// `--unobservable-ins=`.
inline synthesis_options ltlsynt_options(
	const std::vector<std::string>& input_props)
{
	synthesis_options opts = ltlsynt_options();
	opts.unobservable_ins = hidden_tester_props(input_props);
	return opts;
}

// The constructions a parity game is asked with, in order: ltl-synth-algo
// first, then acd, which usually gives the smallest parity game, then ps and
// ds, which translate to a parity automaton. sd is asked only as
// ltl-synth-algo: Spot 2.16.3 builds a game the system loses for some
// realizable formulas with it, and nothing checks the winner of a game.
inline std::vector<std::string> ltlsynt_game_algorithms() {
	std::vector<std::string> algos;
	if (!ltl_synth_algo_param.empty()) algos.push_back(ltl_synth_algo_param);
	for (const char* a : { "acd", "ps", "ds" })
		if (ltl_synth_algo_param != a) algos.emplace_back(a);
	return algos;
}

// ── stderr side channels (opt-in debug output; no report, no return value) ─

// The counter-strategy of ltl-witness and `explain` is evidence for an
// UNREALIZABLE verdict, and ltlsynt finds it on the propositional
// abstraction, which the data game or a refinement may still overturn:
// `realizable F i[t]:bv[8] <= i[t-1]` has one (the byte rising forever) and
// is realizable. So within a decision (ltl_witness_attempt) the evidence
// waits in the hold of the decision, the latest route's replacing the
// earlier, a nested decision (a part of a conjunction) hands its own up only
// with an UNREALIZABLE verdict, and the outermost decision shows it, on
// stderr and in its report, only with an UNREALIZABLE verdict it shows. A
// call outside any decision (the trace of `ltl`) shows it at once.
struct ltl_witness_hold {
	// what ltl-witness prints to stderr, empty when nothing
	std::string printed;
	// `printed` is an automaton of ltlsynt, not the reason there is none
	bool has_strategy = false;
	// the report entry `explain` reads (report_env_counter_strategy)
	report entry;
	// how many times evidence was held, so that a route can tell whether
	// the routes it asked left some (reports_env_counter_strategy)
	size_t count = 0;
};
inline thread_local ltl_witness_hold* ltl_witness_held = nullptr;

// Where the report entry of the latest route goes: the hold of the current
// decision, whose earlier entry it replaces, or @p rep outside a decision.
inline report& env_counter_strategy_report(report& rep) {
	if (!ltl_witness_held) return rep;
	ltl_witness_held->entry = report{};
	++ltl_witness_held->count;
	return ltl_witness_held->entry;
}

// The stderr text of ltl-witness: held within a decision, printed outside.
inline void env_counter_strategy_print(std::string text, bool has_strategy) {
	if (ltl_witness_held) {
		ltl_witness_held->printed = ltl_witness_param ? std::move(text)
			: std::string();
		ltl_witness_held->has_strategy = has_strategy;
	} else if (ltl_witness_param) std::fputs(text.c_str(), stderr);
}

// How many times the current decision held evidence (0 outside one).
inline size_t env_counter_strategies_held() {
	return ltl_witness_held ? ltl_witness_held->count : 0;
}

// One decision of realizability: while it lives, the evidence of its routes
// goes to its own hold. `close` passes it on with the verdict.
struct ltl_witness_attempt {
	ltl_witness_hold held;
	ltl_witness_hold* const outer = ltl_witness_held;
	bool open = ltl_witness_param || ltl_witness_into_report;
	ltl_witness_attempt() { if (open) ltl_witness_held = &held; }
	~ltl_witness_attempt() { end(); }
	void end() {
		if (open) ltl_witness_held = outer;
		open = false;
	}
	// The decision ended: @p unrealizable with an F, @p undecided with no
	// verdict, @p shown when its verdict is the one printed (output), @p rep
	// its report. An F hands the evidence to the decision around it, or,
	// outermost and shown, renders it. Outermost, shown and undecided, an
	// automaton the data did not confirm is named in one line, no more.
	void close(report& rep, bool unrealizable, bool undecided, bool shown) {
		if (!open) return;
		end();
		if (unrealizable && held.count) {
			if (outer) {
				const size_t count = outer->count + 1;
				*outer = std::move(held);
				outer->count = count;
			} else if (shown) {
				if (!held.printed.empty())
					std::fputs(held.printed.c_str(), stderr);
				rep.append(std::move(held.entry));
			}
		} else if (undecided && !outer && shown && ltl_witness_param
			&& held.has_strategy)
			std::fputs("=== ENV COUNTER-STRATEGY (UNREAL witness) === none: "
				"the counter-strategy of the abstraction was not confirmed "
				"on the data, and the verdict is UNKNOWN\n", stderr);
	}
	ltl_witness_attempt(const ltl_witness_attempt&) = delete;
	ltl_witness_attempt& operator=(const ltl_witness_attempt&) = delete;
};

// ltl-witness: on UNREALIZABLE, print the environment's winning
// strategy. By determinacy of ω-regular two-player games, UNREAL means
// ∃env.∀sys.¬φ, so swapping ins/outs and negating the formula turns the
// environment into "sys" of a new, REALIZABLE-iff-witness game. The
// system of the original game reads the inputs of a step before it picks
// its outputs (Mealy), so the environment picks the inputs without seeing
// those outputs: the dual game is Moore. The witness also goes into the
// report, with the atom each prop stands for; when there is none, the
// reason takes its place, so `ltl-witness` and `explain` never go silent.
// A game whose loss decides nothing (ltl_witness_suppressed) shows none.
inline void print_env_counter_strategy_witness(report& rep,
	const std::string& ltl_formula,
	const std::vector<std::string>& input_props,
	const std::vector<std::string>& output_props,
	const ltlsynt_legend& legend, int timeout_sec)
{
	if (ltl_witness_suppressed
		|| (!ltl_witness_param && !ltl_witness_into_report)) return;
	auto moore = ltlsynt_options();
	moore.moore = true;
	// a side channel: the counter-strategy is printed, never run
	moore.check = false;
	auto neg = synthesize("!(" + ltl_formula + ")",
		output_props, input_props, timeout_sec, moore);
	if (!neg.has_value() || !neg.value().realizable) {
		std::string reason =
			neg.has_value() ? "ltlsynt found the dual game unrealizable"
			: report_has_attr(neg.report(), label::timeout)
				? "ltlsynt was stopped before it solved the dual game"
			: "ltlsynt did not solve the dual game, which runs "
				"--semantics=Moore (Spot >= 2.16)";
		env_counter_strategy_print("=== ENV COUNTER-STRATEGY (UNREAL "
			"witness) ===\nnone: " + reason + "\n", false);
		// a side channel: its failure decides nothing
		append_rejected_candidate(env_counter_strategy_report(rep),
			"no environment counter-strategy", reason,
			std::move(neg).report());
		return;
	}
	std::string props;
	for (const auto& [p, text] : legend)
		props += "  " + p + " := " + text + "\n";
	env_counter_strategy_print("=== ENV COUNTER-STRATEGY (UNREAL witness) "
		"===\n" + props + neg.value().hoa + "\n", true);
	env_counter_strategy_report(rep).info("environment counter-strategy",
		{{label::value, props + neg.value().hoa}});
}

// For `explain`: the counter-strategy of an unrealizable verdict that the
// ltlsynt game above did not give (@p found, with @p text the strategy), or
// why the route that gave the verdict has none (@p text the reason). Only
// the report takes it: ltl-witness prints the counter-strategies of ltlsynt
// alone (README). The route that decides a verdict reports after every
// attempt it replaced, so `explain` reads the last such node of the report.
inline void report_env_counter_strategy(report& rep, bool found,
	const std::string& text)
{
	if (ltl_witness_suppressed || !ltl_witness_into_report) return;
	const std::string_view key = found ? "environment counter-strategy"
		: "no environment counter-strategy";
	env_counter_strategy_report(rep).info(key, {{label::value, text}});
}

// Whether @p rep holds a counter-strategy of the environment, or why there
// is none (print_env_counter_strategy_witness, report_env_counter_strategy).
inline bool reports_env_counter_strategy(const report& rep) {
	for (const auto& d : rep.nodes()) {
		const auto& k = rep.str(d.key);
		if (k == "environment counter-strategy"
			|| k == "no environment counter-strategy") return true;
	}
	return false;
}

// The counter-strategy of a specification with no model: whatever the
// inputs, no outputs satisfy it, so any play of the environment wins.
inline void report_counter_strategy_of_no_model(report& rep) {
	report_env_counter_strategy(rep, true, "any inputs: the specification "
		"is unsatisfiable, so no outputs satisfy it whatever inputs the "
		"environment gives");
}

/** @internal @copydoc mealy_dot @endinternal */
inline std::string mealy_dot(const hoa_automaton& aut) {
	auto escape = [](const std::string& s) {
		std::string out;
		out.reserve(s.size() + 8);
		for (char c : s) {
			if (c == '"' || c == '\\') out.push_back('\\');
			out.push_back(c);
		}
		return out;
	};

	std::stringstream ss;
	ss << "digraph mealy {\n";
	ss << "  rankdir=LR;\n";
	ss << "  node [shape=circle];\n";
	// Invisible initial-state pointer.
	ss << "  __init [shape=none, label=\"\"];\n";
	ss << "  __init -> " << aut.initial_state << ";\n";
	for (size_t s = 0; s < aut.num_states; ++s) {
		ss << "  " << s << " [label=\"q" << s;
		if (s < aut.state_accepting.size()
		    && aut.state_accepting[s])
			ss << " (acc)";
		ss << "\"];\n";
	}
	// AP legend as a comment so consumers know what the guard tokens
	// "0", "1", "2" reference.
	if (!aut.aps.empty()) {
		ss << "  // APs:";
		for (size_t i = 0; i < aut.aps.size(); ++i)
			ss << " " << i << "=" << aut.aps[i];
		ss << "\n";
	}
	for (size_t s = 0; s < aut.edges.size(); ++s) {
		for (const auto& e : aut.edges[s]) {
			ss << "  " << s << " -> " << e.dst << " [label=\""
			   << escape(e.guard_label);
			if (e.accepting) ss << " (acc)";
			ss << "\"];\n";
		}
	}
	ss << "}\n";
	return ss.str();
}

// The machine @p hoa in Graphviz dot, whose legend names each proposition by
// the comparison a header `tau-atom:` gives for it, where there is one.
inline result<std::string> strategy_dot(const std::string& hoa) {
	result<std::string> r;
	TAU_TRY(auto aut, parse_hoa(hoa));
	std::istringstream in(hoa);
	const std::string tag = "tau-atom: ";
	for (std::string l; std::getline(in, l) && l != "--BODY--"; ) {
		if (!l.starts_with(tag)) continue;
		// `tau-atom: "p0" "o1[t] = 1"`
		std::istringstream fields(l.substr(tag.size()));
		std::string prop, text;
		if (fields >> std::quoted(prop) >> std::quoted(text))
			std::ranges::replace(aut.aps, prop, prop + ": " + text);
	}
	return r.with_value(mealy_dot(aut));
}

// ltl-export-strategy hoa|dot: print the winning strategies to stderr.
// ltl-export-strategy-file <path>: also write their HOA text to that
// (persistent, user-named) path; a write failure is a report warning, not
// a silently dropped error. A verdict can rest on several strategies (the
// parts of a conjunction decided part by part): the file is written once,
// with all of them in the order printed (a HOA stream holds several
// automata), so that it keeps every part's strategy, not the last alone.
// No strategy writes no file.
inline void export_strategies(report& rep,
	const std::vector<std::string>& strategies)
{
	if (!ltl_decision_output_on || strategies.empty()) return;
	const std::string& fmt = ltl_export_strategy_param;
	const std::string& path = ltl_export_strategy_file_param;

	std::string all;
	for (const auto& hoa : strategies) {
		if (!all.empty() && all.back() != '\n') all += '\n';
		all += hoa;
		if (hoa.empty()) continue;
		if (fmt == "hoa") {
			std::fprintf(stderr, "=== STRATEGY HOA ===\n%s\n", hoa.c_str());
		} else if (fmt == "dot") {
			auto dot = strategy_dot(hoa);
			rep.append(dot.report());
			if (dot.has_value())
				std::fprintf(stderr, "=== STRATEGY DOT ===\n%s\n",
					dot.value().c_str());
		}
	}
	if (!path.empty()) {
#ifdef _MSC_VER
		// the MSVC CRT marks fopen unsafe and asks for fopen_s
		FILE* f = nullptr;
		if (fopen_s(&f, path.c_str(), "w") != 0) f = nullptr;
#else
		FILE* f = std::fopen(path.c_str(), "w");
#endif
		// fwrite buffers, so a write failure can surface only at the
		// flush that fclose does.
		bool ok = f
			&& std::fwrite(all.data(), 1, all.size(), f) == all.size();
		if (f && std::fclose(f) != 0) ok = false;
		if (!ok) rep.warning("failed to write the strategy export file",
			{{label::path, path}});
	}
}

inline void export_strategy(report& rep, const std::string& hoa) {
	export_strategies(rep, { hoa });
}

// A decision exports the strategy of its verdict, not every strategy it
// tried: the abstract strategy of the skeleton is checked against the data
// afterwards, and a refinement that blocks what the data refuses may end
// UNREALIZABLE, with the strategy first exported refuted. Within a
// decision (strategy_export_scope) call_ltlsynt keeps the strategies it
// would export, in order, and the decision exports them when its verdict
// is REALIZABLE; any other end drops them. A call outside a decision
// exports at once. api::decide_realizable and api::decide_sat open the
// outermost scope: their self-check can still withdraw a T the decision
// inside gave, and the strategies wait for the verdict they return.
inline thread_local std::vector<std::string> ltl_pending_strategy_exports;
inline thread_local size_t ltl_strategy_export_depth = 0;

struct strategy_export_scope {
	const size_t mark = ltl_pending_strategy_exports.size();
	bool committed = false;
	strategy_export_scope() { ++ltl_strategy_export_depth; }
	~strategy_export_scope() {
		--ltl_strategy_export_depth;
		auto& pending = ltl_pending_strategy_exports;
		if (!committed && pending.size() > mark)
			pending.erase(pending.begin() + static_cast<std::ptrdiff_t>(mark), pending.end());
	}
	strategy_export_scope(const strategy_export_scope&) = delete;
	strategy_export_scope& operator=(const strategy_export_scope&) = delete;

	// The verdict is REALIZABLE. An inner decision (a part of a
	// conjunction) leaves its strategies to the decision around it, whose
	// verdict may still be a loss.
	void commit(report& rep) {
		committed = true;
		if (ltl_strategy_export_depth != 1) return;
		auto pending = std::move(ltl_pending_strategy_exports);
		ltl_pending_strategy_exports.clear();
		export_strategies(rep, pending);
	}
};

// ── strategy size ───────────────────────────────────────────────────────

// The last strategy parse_hoa read. The strategy a verdict sizes
// (bound_strategy) is parsed again by its caller, and a large one takes
// seconds to parse.
struct hoa_parse_memo {
	std::string text;
	hoa_automaton aut;
};
inline thread_local std::optional<hoa_parse_memo> last_hoa_parse;

// The strategy text of @p hoa, minimised when ltl-minimize-strategy is set.
// Returns its state count, or nullopt when the text does not parse (the
// caller's parse_hoa then reports it).
inline std::optional<size_t> minimized_strategy(std::string& hoa) {
	auto aut = parse_hoa(hoa);
	if (!aut.has_value()) return std::nullopt;
	if (!ltl_minimize_strategy_param) return aut.value().num_states;
	hoa_automaton q = minimize_strategy(aut.value());
	if (q.num_states < aut.value().num_states)
		if (auto text = hoa_text_of(q, hoa)) {
			LOG_DEBUG << "Strategy minimised from "
				<< aut.value().num_states << " to " << q.num_states
				<< " states";
			hoa = std::move(*text);
			last_hoa_parse = hoa_parse_memo{ hoa, q };
		}
	return q.num_states;
}

// Applies ltl-minimize-strategy and ltl-strategy-max-states to the strategy
// @p hoa of a REALIZABLE verdict. A strategy above the bound is asked again
// with the SAT minimisation of ltlsynt, and the smaller one is kept. The
// bound chooses how hard a small strategy is looked for, never the verdict:
// a strategy still above it is used, with a warning.
inline result<void> bound_strategy(std::string& hoa,
	const std::string& ltl_formula,
	const std::vector<std::string>& input_props,
	const std::vector<std::string>& output_props, int timeout_sec)
{
	result<void> r;
	const size_t bound = ltl_strategy_max_states();
	if (!ltl_minimize_strategy_param && bound == 0) return r;
	auto states = minimized_strategy(hoa);
	if (!states || bound == 0 || *states <= bound) return r;
	if (ltl_simplification_param.find("sat") == std::string::npos) {
		synthesis_options opts = ltlsynt_options(input_props);
		opts.simplify = "bwoa-sat";
		auto again = synthesize(ltl_formula, input_props, output_props,
			timeout_sec, opts);
		std::optional<size_t> fewer;
		if (again.has_value() && again.value().realizable)
			fewer = minimized_strategy(again.value().hoa);
		if (fewer && *fewer < *states) {
			hoa = std::move(again.value().hoa);
			states = fewer;
			r.append(std::move(again).report());
		} else append_rejected_candidate(r, "no smaller strategy",
			"--simplify=bwoa-sat", std::move(again).report());
	}
	if (*states <= bound) return r;
	r.warning("the strategy has " + std::to_string(*states) + " states, "
		"above ltl-strategy-max-states (" + std::to_string(bound) + "), "
		"and is used: no smaller one was found");
	return r;
}

// ── call_ltlsynt ─────────────────────────────────────────────────────────

// Whether a failed ltlsynt call still needs the error that names its
// cause: a missing or refused ltlsynt (`code::not_found`, a configuration
// error), an internal error and a stopped watchdog (`label::timeout`)
// name theirs, and so do the refusals of the backend before a start: a
// proposition list over the command-line limit (`label::limit`) and a
// proposition given as two kinds (`label::name`), both `code::solver_error`.
// A call of a decision never fails as UNKNOWN.
inline bool ltlsynt_failure_unnamed(const report& rep) {
	for (const auto& n : rep.nodes())
		if (n.tag == code::solver_error
			&& (node_attr_value(rep, n, label::limit)
				|| node_attr_value(rep, n, label::name)))
			return false;
	return !report_has_code(rep, code::not_found)
		&& !report_has_code(rep, code::internal_error)
		&& !report_has_attr(rep, label::timeout);
}

// The refusal of call_ltlsynt when ltlsynt answered REALIZABLE and
// ltl-verify-strategy rejected the strategy of every construction; a
// decision that decides on a route of its own (the data game) knows it by
// this message, and hides it alone (ltlsynt_strategy_refusals_hidden).
inline constexpr std::string_view ltlsynt_no_checked_strategy_message =
	"ltlsynt answered REALIZABLE, but gave no strategy that satisfies the "
	"formula, and tau decides and runs this formula from a strategy: the "
	"formula is refused (with ltl-verify-strategy false the strategy of "
	"ltlsynt is used unchecked)";

// Keep out of the prints of @p rep the refusals of call_ltlsynt for want
// of a strategy that passes ltl-verify-strategy, once a route of its own
// has decided the formula; every other line of @p rep, the warning that
// names the rejected constructions and any other refusal among them,
// still prints.
inline void ltlsynt_strategy_refusals_hidden(const report& rep) {
	for (const auto& n : rep.nodes())
		if (n.tag == code::unsupported_operation
			&& rep.str(n.key) == ltlsynt_no_checked_strategy_message)
				n.printed = true;
}

// While alive, a larger formula is not given to ltlsynt on this thread: a question
// asked beside another is worth a bounded work only. ltlsynt counts no work, and the
// automaton it starts from can grow exponentially with the formula and with its
// propositions, so the bound is on what it is asked. It holds before the cache of the
// games is read, or the answer would depend on what the session asked before.
struct ltlsynt_question_size {
	size_t parts = 0, words = 0, propositions = 0;
};
// what a question about a formula with undecided parts is worth
// (with_undecided_parts_as)
inline constexpr ltlsynt_question_size ltlsynt_side_question{
	256, size_t{1} << 16, 32 };
inline thread_local ltlsynt_question_size ltlsynt_largest_question{};
struct ltlsynt_question_scope {
	ltlsynt_question_size outer = ltlsynt_largest_question;
	explicit ltlsynt_question_scope(ltlsynt_question_size most) {
		ltlsynt_largest_question = most; }
	~ltlsynt_question_scope() { ltlsynt_largest_question = outer; }
	ltlsynt_question_scope(const ltlsynt_question_scope&) = delete;
	ltlsynt_question_scope& operator=(const ltlsynt_question_scope&) = delete;
};
// The size of the LTL text @p formula: its different parts in parentheses, a part
// being the names, operators and parts in it in any order, and its names and
// operators as they stand in it. A rule written twice, the order of two rules and the
// length of a name leave the parts as they are, or nearly, where they change the
// length of the text. The words bound a text that few parts write out long, as one
// equivalence in another does.
inline ltlsynt_question_size ltl_formula_size(const std::string& formula) {
	size_t words = 0;
	std::map<std::vector<std::string>, size_t> known;
	std::vector<std::vector<std::string>> open(1);
	auto of_name = [](char c) {
		return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
			|| (c >= '0' && c <= '9') || c == '_';
	};
	for (size_t i = 0; i < formula.size(); ) {
		const char c = formula[i];
		if (of_name(c)) {
			const size_t from = i;
			while (i < formula.size() && of_name(formula[i])) ++i;
			open.back().push_back(formula.substr(from, i - from));
			++words;
			continue;
		}
		if (c == '(') open.emplace_back();
		else if (c == ')' && open.size() > 1) {
			std::vector<std::string> part = std::move(open.back());
			open.pop_back();
			std::ranges::sort(part);
			const size_t id = known.size();
			open.back().push_back("#" + std::to_string(
				known.emplace(std::move(part), id).first->second));
		}
		else if (c != ' ') {
			open.back().push_back(std::string(1, c));
			++words;
		}
		++i;
	}
	return { known.size(), words, 0 };
}
inline bool ltlsynt_question_too_large(const std::string& formula,
	const std::vector<std::string>& ins, const std::vector<std::string>& outs)
{
	const auto& most = ltlsynt_largest_question;
	if (!most.propositions) return false;
	if (ins.size() + outs.size() > most.propositions) return true;
	const auto size = ltl_formula_size(formula);
	return size.parts > most.parts || size.words > most.words;
}
inline constexpr std::string_view ltlsynt_question_too_large_message =
	"not decided: the formula ltlsynt would be asked is larger than this "
	"question is worth";

/** @internal @copydoc call_ltlsynt @endinternal */
inline result<std::pair<bool, std::string>> call_ltlsynt(
    const std::string& ltl_formula,
    const std::vector<std::string>& input_props,
    const std::vector<std::string>& output_props,
    const ltlsynt_legend& legend)
{
	result<std::pair<bool, std::string>> r;
	if (ltlsynt_question_too_large(ltl_formula, input_props, output_props))
		return r.with_error(code::unsupported_operation,
			std::string(ltlsynt_question_too_large_message));
	// bounded by the limits of the command alone
	const int timeout_sec = 0;

	// One ltlsynt process per call. The count rides the report, so a caller
	// that memoises queries (pointwise revision) can measure how many ran.
	r.report().count("ltlsynt_calls", (size_t) 1);
	LOG_TRACE << "call_ltlsynt/ltl_formula: " << ltl_formula;

	// LT-7: a backend failure (not on PATH, timeout watchdog,
	// usage error, no recognized verdict line) is forwarded as an error
	// here, never read as a decided UNREALIZABLE.
	const synthesis_options opts = ltlsynt_options(input_props);
	auto asked = synthesize(ltl_formula, input_props, output_props,
		timeout_sec, opts);
	const bool unnamed = !asked.has_value()
		&& ltlsynt_failure_unnamed(asked.report());
	auto verdict_opt = r.merge_take(std::move(asked));
	if (!verdict_opt) {
		if (!unnamed) return r;
		return r.with_error(code::internal_error,
			"internal error: ltlsynt gave no verdict");
	}
	auto& verdict = *verdict_opt;

	if (!verdict.realizable) {
		LOG_DEBUG << "The ltlsynt verdict: UNREALIZABLE, no strategy for the "
			"skeleton";
		print_env_counter_strategy_witness(r.report(), ltl_formula,
			input_props, output_props, legend, timeout_sec);
		return r.with_value(std::make_pair(false, std::string()));
	}

	// REALIZABLE with no strategy: ltl-verify-strategy rejected the
	// strategy of every construction (synthesize warns which). Every
	// caller reads the strategy of this call (it is parsed, then run or
	// checked against the data), so the formula is refused, and the
	// strategy ltlsynt gave is not used unchecked. A decision with a route
	// of its own still decides: is_ltl_aba_realizable plays the data game,
	// which takes from ltlsynt the game arena alone, solves it and builds
	// its own strategy, and so answers `realizable G(F(o1[t]:bv[1] = 1))`
	// T with this refusal kept out of its print
	// (ltlsynt_strategy_refusals_hidden). A run can use the same fallback
	// after exact synthesis fails (data_game_attempts::select).
	if (opts.check && verdict.hoa.empty())
		return r.with_error(code::unsupported_operation,
			std::string(ltlsynt_no_checked_strategy_message));

	TAU_TRY_VOID(bound_strategy(verdict.hoa, ltl_formula, input_props,
		output_props, timeout_sec));
	if (ltl_strategy_export_depth == 0)
		export_strategy(r.report(), verdict.hoa);
	else if (ltl_decision_output_on && (!ltl_export_strategy_param.empty()
		|| !ltl_export_strategy_file_param.empty()))
			ltl_pending_strategy_exports.push_back(verdict.hoa);

	if (auto pos = verdict.hoa.find("States:"); pos != std::string::npos) {
		auto eol = verdict.hoa.find('\n', pos);
		LOG_DEBUG << "The ltlsynt verdict: REALIZABLE, strategy "
			<< verdict.hoa.substr(pos, eol - pos);
	}

	return r.with_value(std::make_pair(true, std::move(verdict.hoa)));
}

inline result<std::pair<bool, std::string>> call_ltlsynt(
    const std::string& ltl_formula,
    const std::vector<std::string>& input_props,
    const std::vector<std::string>& output_props)
{
	return call_ltlsynt(ltl_formula, input_props, output_props, {});
}

// ── HOA parser ────────────────────────────────────────────────────────────────

/**
 * @brief Parse Spot's HOA text of a strategy automaton.
 *
 * The text is read by `hoa_scan::scan`. State-based acceptance marks are
 * propagated to the incoming edges.
 * @param hoa_text The HOA text, `--BODY--` included.
 * @return The automaton, or the `code::parse_error` of `hoa_scan::scan`
 * under a `code::internal_error`.
 */
inline result<hoa_automaton> parse_hoa(const std::string& hoa_text) {
	result<hoa_automaton> r;
	auto& last = last_hoa_parse;
	if (last && last->text == hoa_text)
		return r.with_value(hoa_automaton(last->aut));
	// every text read here is a strategy ltlsynt printed, or tau's
	// rewriting of one
	auto scanned_opt = r.merge_take(hoa_scan::scan(hoa_text,
		"the HOA strategy"));
	if (!scanned_opt) return r.with_error(code::internal_error,
		"internal error: the strategy ltlsynt printed is not one tau "
		"reads");
	auto& scanned = *scanned_opt;

	hoa_automaton aut;
	aut.num_states = scanned.num_states;
	aut.initial_state = scanned.start;
	aut.aps = std::move(scanned.aps);
	aut.edges.assign(aut.num_states, {});
	aut.state_accepting.assign(aut.num_states, false);
	for (auto& st : scanned.states) {
		if (hoa_scan::marked(st.acc)) aut.state_accepting[st.n] = true;
		for (auto& ed : st.edges)
			aut.edges[st.n].push_back(hoa_edge{ std::move(ed.guard),
				ed.dst, hoa_scan::marked(ed.acc) });
	}

	// Propagate state-based acceptance to edges (for Büchi with state marks)
	for (size_t s = 0; s < aut.edges.size(); ++s)
		for (auto& e : aut.edges[s])
			if (aut.state_accepting[e.dst])
				e.accepting = true;

	last = hoa_parse_memo{ hoa_text, aut };
	return r.with_value(std::move(aut));
}

// ── ltlsynt → parity game ────────────────────────────────────────────────────
//
// Declared in ltl_synth_game.h and defined here so it can use the same
// backend `call_ltlsynt` uses. The formula goes in a file (`-F path`), not
// in an argument: a single argument is capped at the Linux MAX_ARG_STRLEN
// of 131072, which a grown skeleton (the data game's) exceeds.

// The errors of call_ltlsynt_game when ltlsynt ran and printed no game tau
// reads: a call with the same skeleton fails the same way again.
inline constexpr std::string_view ltlsynt_no_game_message =
	"internal error: ltlsynt printed no game";
inline constexpr std::string_view ltlsynt_unread_game_message =
	"internal error: the game ltlsynt printed is not one tau reads";

// Whether @p rep holds an error of an ltlsynt that printed no game tau
// reads (call_ltlsynt_game).
inline bool ltlsynt_gave_no_game(const report& rep) {
	for (const auto& n : rep.nodes())
		if (n.tag == code::internal_error
			&& (rep.str(n.key) == ltlsynt_no_game_message
				|| rep.str(n.key) == ltlsynt_unread_game_message))
				return true;
	return false;
}

inline result<synth_game> call_ltlsynt_game(
	const std::string& phi_prop,
	const std::vector<std::string>& ins,
	const std::vector<std::string>& outs,
	const std::string& algo)
{
	// ltlsynt's default construction may give a condition that is no
	// parity condition.
	if (algo.empty()) {
		result<synth_game> game;
		for (const auto& a : ltlsynt_game_algorithms()) {
			game = call_ltlsynt_game(phi_prop, ins, outs, a);
			if (!game.has_value() || (game.value().acc_known
				&& !game.value().multi_colored)) break;
		}
		return game;
	}
	result<synth_game> r;
	if (ltlsynt_question_too_large(phi_prop, ins, outs))
		return r.with_error(code::unsupported_operation,
			std::string(ltlsynt_question_too_large_message));

	// Cache: avoid re-running the ltlsynt of one spot-bin on identical
	// (formula, ins, outs), parsed under the same state cap.
	// A bounded_cache in runtime-bound mode (`set cache-bound`, 0 =
	// unbounded, FIFO eviction). Callers get their own copy of the
	// cached entry. One cache for the process, read and written without a
	// lock: the engine runs one call at a time, whichever thread makes it
	// (api.h), and api::reset empties it through the hook below.
	// An entry keeps the warnings of the call that made it (a construction
	// replaced by another, or one that gave up), so a hit reports as the
	// miss did.
	struct cached_game { synth_game game; report warnings; };
	static bounded_cache<std::string, cached_game> cache{&cache_bound};
	static const bool reset_registered =
		(on_reset([] { cache.clear(); }), true);
	(void)reset_registered;
	// '\x1e' (record separator) cannot occur in an LTL formula or an AP
	// name, and the folder stands last, so the concatenation is injective.
	// Local to this cache key -- the backend's own comma-joiner formats an
	// argv flag, a different job.
	auto csv = [](const std::vector<std::string>& v) {
		std::string s;
		for (size_t i = 0; i < v.size(); ++i) { if (i) s += ","; s += v[i]; }
		return s;
	};
	const std::string key = phi_prop + '\x1e' + csv(ins) + '\x1e' + csv(outs)
		+ '\x1e' + algo + '\x1e' + spot_bin_param;
	if (auto it = cache.find(key); it != cache.end()) {
		// a copy: the entry keeps its warnings for the next hit
		r.append(report(it->second.warnings));
		return r.with_value(it->second.game);
	}

	// bounded by the limits of the command alone
	const int timeout_sec = 0;

	// A timeout, a missing binary or a usage error is a backend error, not
	// an empty game a caller would read as UNREALIZABLE. Nothing transient
	// is cached.
	auto asked = synthesize_game(phi_prop, ins, outs, timeout_sec, algo,
		hidden_tester_props(ins));
	const bool unnamed = !asked.has_value()
		&& ltlsynt_failure_unnamed(asked.report());
	// one process, counted as call_ltlsynt counts its own; a cache hit
	// starts none, so the count stays out of the cached entry. A failure
	// counts it before its errors, which then stay on adjacent lines.
	auto spawned = [&r] { r.report().count("ltlsynt_calls", (size_t) 1); };
	if (!asked.has_value()) spawned();
	auto hoa_opt = r.merge_take(std::move(asked));
	if (!hoa_opt) {
		if (!unnamed) return r;
		return r.with_error(code::internal_error,
			std::string(ltlsynt_no_game_message));
	}
	auto& hoa = *hoa_opt;

	// Insert-then-copy: the freshly inserted entry is the newest in FIFO
	// order, so an eviction triggered by this insert can only remove
	// OLDER entries (bound >= 1) — reading it back right after is safe.
	// A rejected header (bad counts, too many APs, a decomposed
	// multi-game text) is a parser error; like a spot failure that is no
	// verdict, not an UNREALIZABLE one, so refuse here instead of caching
	// it.
	auto parsed = parse_synth_game_hoa(hoa);
	if (!parsed.has_value()) spawned();
	auto game_opt = r.merge_take(std::move(parsed));
	if (!game_opt) return r.with_error(code::internal_error,
		std::string(ltlsynt_unread_game_message));
	auto& game = *game_opt;
	auto [it, inserted] = cache.emplace(key,
		cached_game{ std::move(game), r.report() });
	(void) inserted;  // the find above missed, so this always inserts
	spawned();
	return r.with_value(it->second.game);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__LTL_ABA_SYNTHESIS_TMPL_H__
