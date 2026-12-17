// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Regression tests for suspected defects of the LTL(ABA) layer.
//
// Each case asserts the correct behaviour.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "ltl_aba.h"
#include "algorithm_d_game.h"
#include "cpp_codegen.h"
#include "interpreter.h"
#include "preferences.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

using namespace idni::tau_lang;

// The cases spawn processes and put stub tools in spot-bin (mkdtemp,
// chmod, setenv), which neither Windows nor Emscripten offers.
#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)

#include <sys/stat.h>
#include <unistd.h>

namespace {

// The memos of the satisfiability checks exist only with TAU_CACHE, which
// the Coverage build type turns off.
#ifdef TAU_CACHE
constexpr bool memo_enabled = true;
#else
constexpr bool memo_enabled = false;
#endif

result<bool> op_realizable(const char* s) {
	tref fm = spec_main(s);
	REQUIRE(fm != nullptr);
	return is_ltl_aba_realizable<node_t>(
		flatten_always_conjuncts<node_t>(fm), 0, false);
}

std::string report_text(const report& rep) {
	std::ostringstream os;
	rep.print(os);
	return os.str();
}

double seconds_since(std::chrono::steady_clock::time_point t0) {
	return std::chrono::duration<double>(
		std::chrono::steady_clock::now() - t0).count();
}

// The path of `tool` where tau finds it: in spot-bin, the bin folder of the
// Spot store package, else on the current PATH. Empty when it is in neither.
std::string tool_path(const std::string& tool) {
	if (!spot_bin_param.empty()) {
		const std::string full = spot_bin_param + "/" + tool;
		if (access(full.c_str(), X_OK) == 0) return full;
	}
	std::string out;
	if (FILE* p = popen(("command -v " + tool).c_str(), "r")) {
		char buf[4096];
		if (fgets(buf, sizeof(buf), p)) out = buf;
		pclose(p);
	}
	while (!out.empty() && (out.back() == '\n' || out.back() == '\r'))
		out.pop_back();
	return out;
}

size_t count_lines(const std::string& path) {
	std::ifstream in(path);
	size_t n = 0;
	for (std::string l; std::getline(in, l); ) ++n;
	return n;
}

std::vector<std::string> read_lines(const std::string& path) {
	std::ifstream in(path);
	std::vector<std::string> out;
	for (std::string l; std::getline(in, l); ) out.push_back(l);
	return out;
}

// The answers of a correct ltlsynt to the probes tau makes before it trusts
// one (ltlsynt_probes in src/backends/spot/spot.tmpl.h; only they pass -f).
const char* probe_answers =
	"if [ \"$1\" = -f ]; then\n"
	"  case \"$*\" in\n"
	"  *--semantics=Moore*) echo UNREALIZABLE; exit 1 ;;\n"
	"  *--verify*) echo REALIZABLE; echo '/*Strategy was verified*/'; exit 0 ;;\n"
	"  esac\n"
	"  echo REALIZABLE; exit 0\n"
	"fi\n";

// Scripts in a folder that is spot-bin for the lifetime of the object, so tau
// finds them first; the folder spot-bin named before goes first on PATH.
// `@REAL_x@` in a script is replaced by the path `x` had before, `@DIR@` by
// the directory. An ltlsynt script answers tau's probes as a correct ltlsynt
// does before its own first line, unless `answer_probes` is false.
struct path_stubs {
	std::string dir, saved_path, saved_spot_bin;
	explicit path_stubs(const std::map<std::string, std::string>& scripts,
		bool answer_probes = true)
	{
		char tmpl[] = "/tmp/tau_ltl_op_XXXXXX";
		char* d = mkdtemp(tmpl);
		REQUIRE(d != nullptr);
		dir = d;
		auto old = test_env("PATH");
		old.print_pending();
		REQUIRE(old.has_value());
		saved_path = old.value().value_or("");
		for (const auto& [name, body] : scripts) {
			std::string text = body;
			for (const char* tool : {"ltlsynt", "ltlfilt"}) {
				const std::string key = std::string("@REAL_") + tool + "@";
				for (size_t at; (at = text.find(key)) != std::string::npos; )
					text.replace(at, key.size(), tool_path(tool));
			}
			for (size_t at; (at = text.find("@DIR@")) != std::string::npos; )
				text.replace(at, 5, dir);
			if (answer_probes && name == "ltlsynt")
				text.insert(text.find('\n') + 1, probe_answers);
			const std::string f = dir + "/" + name;
			std::ofstream(f) << text;
			chmod(f.c_str(), 0755);
		}
		saved_spot_bin = spot_bin_param;
		if (!saved_spot_bin.empty()) setenv("PATH",
			(saved_spot_bin + ":" + saved_path).c_str(), 1);
		spot_bin_param = dir;
	}
	~path_stubs() {
		spot_bin_param = saved_spot_bin;
		setenv("PATH", saved_path.c_str(), 1);
		std::error_code ec;
		std::filesystem::remove_all(dir, ec);
	}
	std::string file(const std::string& name) const { return dir + "/" + name; }
};

// PATH for the lifetime of the object.
struct path_scope {
	std::string saved;
	explicit path_scope(const char* path) {
		auto old = test_env("PATH");
		old.print_pending();
		REQUIRE(old.has_value());
		saved = old.value().value_or("");
		setenv("PATH", path, 1);
	}
	~path_scope() { setenv("PATH", saved.c_str(), 1); }
	path_scope(const path_scope&) = delete;
	path_scope& operator=(const path_scope&) = delete;
};

// A command under a time limit of @p seconds for the lifetime of the
// object; @p reached records the limit the work in it reached.
struct time_limited_command {
	size_t saved = time_limit_param;
	std::optional<limits_scope> command;
	explicit time_limited_command(size_t seconds) {
		api<node_t>::set_time_limit(seconds);
		command.emplace();
	}
	~time_limited_command() {
		command.reset();
		time_limit_param = saved;
	}
	// Runs @p f in the command; the limit it reached, none when it ended.
	template <typename F>
	limit_kind run(F&& f) {
		try { (void) f(); }
		catch (const limit_reached& e) { return e.kind; }
		return limit_kind::none;
	}
	time_limited_command(const time_limited_command&) = delete;
	time_limited_command& operator=(const time_limited_command&) = delete;
};

// Every ltlsynt call is logged, one line of arguments per call, to @DIR@/log.
const char* logging_ltlsynt =
	"#!/bin/sh\necho \"$*\" >> @DIR@/log\nexec @REAL_ltlsynt@ \"$@\"\n";

// ltlsynt that synthesizes as usual but prints no game, so no data game
// is ever built; Algorithm D's own game (outputs d_0, d_1, ...) is kept.
[[maybe_unused]] const char* no_data_game_ltlsynt =
	"#!/bin/sh\n"
	"game=0; dprops=0\n"
	"for a in \"$@\"; do\n"
	"  [ \"$a\" = \"--print-game-hoa\" ] && game=1\n"
	"  case \"$a\" in --outs=d_*) dprops=1;; esac\n"
	"done\n"
	"[ $game = 1 ] && [ $dprops = 0 ] && exit 2\n"
	"exec @REAL_ltlsynt@ \"$@\"\n";

// no_data_game_ltlsynt that also logs each call's arguments, temporary
// file paths removed, one line per call to @DIR@/log.
const char* logging_no_data_game_ltlsynt =
	"#!/bin/sh\n"
	"echo \"$*\" | sed 's#/tmp/[^ ]*##' >> @DIR@/log\n"
	"game=0; dprops=0\n"
	"for a in \"$@\"; do\n"
	"  [ \"$a\" = \"--print-game-hoa\" ] && game=1\n"
	"  case \"$a\" in --outs=d_*) dprops=1;; esac\n"
	"done\n"
	"[ $game = 1 ] && [ $dprops = 0 ] && exit 2\n"
	"exec @REAL_ltlsynt@ \"$@\"\n";

// The --ins= propositions of one logged ltlsynt call.
std::set<std::string> ins_of(const std::string& call) {
	std::set<std::string> out;
	auto at = call.find("--ins=");
	if (at == std::string::npos) return out;
	std::istringstream is(call.substr(at + 6, call.find(' ', at) - at - 6));
	for (std::string p; std::getline(is, p, ','); ) out.insert(p);
	return out;
}

// ltlsynt that never gives a verdict.
const char* mute_ltlsynt = "#!/bin/sh\nexit 2\n";

// ltlsynt that answers UNREALIZABLE and prints no game, so no data game
// can decide the abstraction's verdict.
const char* refuting_ltlsynt =
	"#!/bin/sh\n"
	"for a in \"$@\"; do [ \"$a\" = \"--print-game-hoa\" ] && exit 2; done\n"
	"echo UNREALIZABLE\nexit 1\n";

struct ltl_alg_scope {
	explicit ltl_alg_scope(const std::string& alg) {
		api<node_t>::set_ltl_algorithm(alg);
	}
	~ltl_alg_scope() { api<node_t>::set_ltl_algorithm(""); }
};

// Algorithm D's product over one memory type in which exactly the
// D-patterns of `allowed` are feasible; returns whether the system wins.
bool alg_d_product_wins(const alg_d::synth_game& g, int K,
	const std::vector<int>& allowed)
{
	std::vector<omcat::qlt_type3> T3(allowed.size());
	auto pg_r = alg_d::build_product_game(g, 1, T3, allowed, K, 0);
	REQUIRE(pg_r.has_value());
	const auto& pg = pg_r.value();
	if (pg.n_states == 0) return false;
	return alg_d::zielonka_win_player1(pg).count(pg.init) != 0;
}

} // namespace

// Sets ltl-propositions for one scope: a case that pins the atom route.
struct propositions_scope {
	std::string saved = ltl_propositions_param;
	explicit propositions_scope(const char* mode) {
		ltl_propositions_param = mode;
	}
	~propositions_scope() { ltl_propositions_param = saved; }
};

TEST_SUITE("LTL(ABA) open points: guard and HOA parsers") {

	TEST_CASE("HOA strategy with a state count beyond int is refused")
	{
		auto r = parse_hoa(
			"HOA: v1\nStates: 4294967297\nStart: 0\nAP: 0\n"
			"acc-name: all\nAcceptance: 0 t\n--BODY--\n"
			"State: 0\n[t] 0\n--END--\n");
		CHECK_FALSE(r.has_value());
	}

	TEST_CASE("HOA strategy with an out-of-range Start is refused")
	{
		auto r = parse_hoa(
			"HOA: v1\nStates: 1\nStart: 5\nAP: 0\n"
			"acc-name: all\nAcceptance: 0 t\n--BODY--\n"
			"State: 0\n[t] 0\n--END--\n");
		CHECK_FALSE(r.has_value());
	}

	TEST_CASE("an empty acceptance mark marks no state and no edge")
	{
		auto r = parse_hoa(
			"HOA: v1\nStates: 1\nStart: 0\nAP: 0\n"
			"acc-name: Buchi\nAcceptance: 1 Inf(0)\n--BODY--\n"
			"State: 0 {}\n[t] 0 {}\n--END--\n");
		REQUIRE(r.has_value());
		const auto& aut = r.value();
		CHECK_FALSE(aut.state_accepting[0]);
		REQUIRE(aut.edges[0].size() == 1);
		CHECK_FALSE(aut.edges[0][0].accepting);
	}

	TEST_CASE("HOA strategy with an unbounded AP count is refused")
	{
		auto r = parse_hoa(
			"HOA: v1\nStates: 1\nStart: 0\nAP: 1000000 \"p0\"\n"
			"acc-name: all\nAcceptance: 0 t\n--BODY--\n"
			"State: 0\n[t] 0\n--END--\n");
		CHECK_FALSE(r.has_value());
	}
}

TEST_SUITE("LTL(ABA) open points: pairwise consistency") {

	TEST_CASE("equal-meaning ground equalities are not declared infeasible") {
		tref a = parse_wff_or_fail("o1[t] = 0");
		tref b = parse_wff_or_fail("o1[t]' = 1");
		tref c = parse_wff_or_fail("0 = o1[t]");
		tref d = parse_wff_or_fail("1 = o1[t]");
		REQUIRE(a != nullptr);
		REQUIRE(b != nullptr);
		REQUIRE(c != nullptr);
		REQUIRE(d != nullptr);
		CHECK_FALSE(ground_eq_pair_syntactically_infeasible<node_t>(a, b));
		CHECK_FALSE(ground_eq_pair_syntactically_infeasible<node_t>(a, c));
		// two distinct constants are still caught, in either orientation
		CHECK(ground_eq_pair_syntactically_infeasible<node_t>(a, d));
		CHECK(ground_eq_pair_syntactically_infeasible<node_t>(d, c));
	}
}

// The product game of Algorithm D, which the semantic revision reads.
TEST_SUITE("LTL(ABA) open points: Algorithm D acceptance") {

	// ltlsynt's default algorithm prints the game of `GF d_0 -> GF d_1`
	// with Streett acceptance `Fin(0) | Inf(1)`. With `d_1` infeasible on
	// data, the system wins by never raising `d_0`, a play whose edges
	// carry no colour.
	TEST_CASE("Algorithm D wins a Streett game through its uncoloured edges"
		* doctest::skip(!ltlsynt_available()))
	{
		auto g = alg_d::call_ltlsynt_game("G F d_0 -> G F d_1", {},
			{"d_0", "d_1"});
		REQUIRE(g.has_value());
		const auto& G = g.value();
		REQUIRE(G.num_states > 0);
		INFO("acc_known=" << G.acc_known << " n_colors=" << G.n_colors);
		// patterns 0b00 and 0b01 (d_0 only) are the feasible ones
		CHECK(alg_d_product_wins(G, 2, {0, 1}));
	}

	TEST_CASE("ltl-alg D realizes a spec won by never raising a premise"
		* doctest::skip(!ltlsynt_available()))
	{
		// o14 <= 0 forever falsifies the premise; the conclusion's atoms
		// can never hold together
		const char* s = "(G F (o14[t]:qlt > {0}:qlt)) -> "
			"(G F (o14[t]:qlt > {1}:qlt && o14[t]:qlt < {0}:qlt)).";
		auto control = op_realizable(s);
		REQUIRE(control.has_value());
		REQUIRE(control.value());
		ltl_alg_scope alg("D");
		auto r = op_realizable(s);
		REQUIRE(r.has_value());
		CHECK(r.value());
	}

	TEST_CASE("Algorithm D refuses a generalized Buchi game") {
		// Only colour 0 is ever seen, so Inf(1) fails and the system
		// cannot win; reading the condition as plain Buchi says it can.
		auto parsed = alg_d::parse_synth_game_hoa(
			"HOA: v1\nStates: 2\nStart: 0\nAP: 1 \"d_0\"\n"
			"acc-name: generalized-Buchi 2\n"
			"Acceptance: 2 Inf(0)&Inf(1)\n"
			"properties: trans-labels explicit-labels trans-acc\n"
			"spot-state-player: 0 1\ncontrollable-AP: 0\n--BODY--\n"
			"State: 0\n[t] 1\n"
			"State: 1\n[0] 0 {0}\n[!0] 0 {0}\n--END--\n");
		REQUIRE(parsed.has_value());
		const auto& G = parsed.value();
		REQUIRE(G.num_states == 2);
		CHECK_FALSE(G.acc_known);
		// No product game is built from it: an empty one would read as
		// "the system wins nowhere", that is UNREALIZABLE.
		std::vector<omcat::qlt_type3> T3(2);
		CHECK(alg_d::build_product_game(G, 1, T3, {0, 1}, 1, 0)
			.has_error());
	}
}

// The deprecated ltl-alg D asks the data game first: the verdicts that
// Algorithm D's gates once protected stay those of the default routing.
TEST_SUITE("LTL(ABA) open points: ltl-alg D") {

	// A single output slot would read o11 > 0 && o12 < 0 as Y > 0 && Y < 0.
	TEST_CASE("ltl-alg D keeps two output streams apart"
		* doctest::skip(!ltlsynt_available()))
	{
		for (const char* s : {
			"F (o10[t]:qlt > {0}:qlt && o12[t]:qlt < {0}:qlt).",
			"G F (o11[t]:qlt > {0}:qlt && o12[t]:qlt < {0}:qlt).",
		}) {
			const std::string text = s;
			CAPTURE(text);
			auto control = op_realizable(s);
			REQUIRE(control.has_value());
			REQUIRE(control.value());
			ltl_alg_scope alg("D");
			auto r = op_realizable(s);
			REQUIRE(r.has_value());
			CHECK(r.value());
		}
	}

	TEST_CASE("ltl-alg D does not realize a contradiction on a point"
		* doctest::skip(!ltlsynt_available()))
	{
		ltl_alg_scope alg("D");
		auto r = op_realizable(
			"F (o13[t]:qlt = {1}:qlt) && G (o13[t]:qlt != {1}:qlt).");
		REQUIRE(r.has_value());
		CHECK_FALSE(r.value());
	}
}

TEST_SUITE("LTL(ABA) open points: Spot processes") {

	TEST_CASE("tautology check takes a formula beyond the argument limit"
		* doctest::skip(!ltlsynt_available()))
	{
		std::string phi = "1";
		while (phi.size() < 200000) phi += " & 1";
		auto r = is_tautology(phi, 60);
		INFO(report_text(r.report()));
		REQUIRE(r.has_value());
		CHECK(r.value());
	}

	TEST_CASE("a child ignoring SIGTERM does not outlive the timeout")
	{
		auto t0 = std::chrono::steady_clock::now();
		auto r = spawn_capture({"sh", "-c", "trap '' TERM; sleep 12"}, 1,
			[](int) { return true; });
		const double elapsed = seconds_since(t0);
		INFO("elapsed " << elapsed << " s");
		INFO(report_text(r.report()));
		CHECK_FALSE(r.has_value());
		// the SIGKILL that follows the ignored SIGTERM is the watchdog's
		CHECK(report_has_attr(r.report(), tau_lang::label::timeout));
		CHECK(elapsed < 8.0);
	}

	TEST_CASE("a SIGTERM the watchdog did not send is not a timeout")
	{
		auto r = spawn_capture({"sh", "-c", "kill -TERM $$"}, 30,
			[](int) { return true; });
		REQUIRE_FALSE(r.has_value());
		INFO(report_text(r.report()));
		CHECK_FALSE(report_has_attr(r.report(),
			tau_lang::label::timeout));
	}

	// The probe of ltlsynt runs again when spot-bin names another folder,
	// and the time limit of the command stops one that does not answer.
	// PATH holds no Spot.
	TEST_CASE("the ltlsynt probe follows spot-bin")
	{
		{
			path_stubs found({{"ltlsynt",
				"#!/bin/sh\necho 'ltlsynt (spot) 2.16.3'\n"}});
			path_scope no_spot("/nonexistent");
			CHECK(ltlsynt_available());
		}
		{
			path_stubs none({{"autfilt", "#!/bin/sh\nexit 0\n"}});
			path_scope no_spot("/nonexistent");
			CHECK_FALSE(ltlsynt_available());
		}
		path_stubs hung({{"ltlsynt", "#!/bin/sh\nexec /bin/sleep 60\n"}});
		path_scope no_spot("/nonexistent");
		const auto t0 = std::chrono::steady_clock::now();
		limit_kind reached = limit_kind::none;
		{
			time_limited_command one_second(1);
			reached = one_second.run([] { return ltlsynt_available(); });
		}
		const double elapsed = seconds_since(t0);
		INFO("elapsed " << elapsed << " s");
		CHECK(reached == limit_kind::time);
		CHECK(elapsed < 30.0);
	}

	// Under ltl-verify-strategy one synthesis request asks the constructions
	// of ltlsynt in turn, each strategy checked by four more tools, and all
	// of them share the timeout of the request. Here every strategy fails its
	// check, which takes a second (ltlfilt), so two constructions at most
	// fit in 2 s.
	const std::map<std::string, std::string> rejected_strategy_tools{
		{"ltlsynt", "#!/bin/sh\necho call >> @DIR@/log\n"
			"printf 'REALIZABLE\\nHOA: v1\\nStates: 1\\nStart: 0\\n"
			"AP: 1 \"a\"\\nacc-name: all\\nAcceptance: 0 t\\n"
			"--BODY--\\nState: 0\\n[t] 0\\n--END--\\n'\n"},
		{"ltlfilt", "#!/bin/sh\n/bin/sleep 1\necho 'G \"a\"'\n"},
		{"ltl2tgba", "#!/bin/sh\necho automaton\n"},
		// the strategy meets a violation: it does not satisfy G a
		{"autfilt", "#!/bin/sh\nfor a in \"$@\"; do case \"$a\" in "
			"--intersect=*) echo 1; exit 0;; esac; done\n"
			"for a in \"$@\"; do f=\"$a\"; done\n/bin/cat \"$f\"\n"}};

	TEST_CASE("the constructions of a checked strategy share one timeout")
	{
		path_stubs stubs(rejected_strategy_tools);
		synthesis_options opts;
		opts.check = true;
		auto r = synthesize("G a", {}, {"a"}, 2, opts);
		INFO(report_text(r.report()));
		CHECK_FALSE(r.has_value());
		CHECK(report_has_attr(r.report(), tau_lang::label::timeout));
		// one ltlsynt call per construction, and a relaunch counted for
		// each call after the first
		const size_t calls = count_lines(stubs.file("log"));
		CHECK(calls <= 2u);
		size_t relaunches = 0;
		for (const auto& n : r.report().nodes())
			if (n.tag == code::info_count
				&& r.report().str(n.key) == "ltlsynt_relaunches")
				relaunches += static_cast<size_t>(n.value);
		CHECK(relaunches + 1 == calls);
	}

	// Inside a command they share its time limit the same way, and the
	// command reaches it.
	TEST_CASE("the constructions of a checked strategy share the time limit")
	{
		path_stubs stubs(rejected_strategy_tools);
		synthesis_options opts;
		opts.check = true;
		limit_kind reached = limit_kind::none;
		{
			time_limited_command two_seconds(2);
			reached = two_seconds.run([&] {
				return synthesize("G a", {}, {"a"}, 0, opts);
			});
		}
		CHECK(reached == limit_kind::time);
		CHECK(count_lines(stubs.file("log")) <= 2u);
	}

	// The timeout a caller gives a request is a time limit that caller set.
	// Reached at any step, it is the answer of the request, said as that
	// limit: never an undecided verdict, and never an internal error.
	static void says_the_request_time_limit(const report& rep, int seconds) {
		const std::string text = report_text(rep);
		INFO(text);
		CHECK(report_has_attr(rep, tau_lang::label::timeout));
		CHECK(text.find("the time limit of the request ("
			+ std::to_string(seconds) + " s) was reached")
				!= std::string::npos);
		CHECK(text.find("UNKNOWN") == std::string::npos);
		CHECK(text.find("internal error") == std::string::npos);
	}

	// A strategy ltlsynt does not satisfy G a: every letter is allowed.
	const char* const wrong_strategy_text =
		"printf 'REALIZABLE\\nHOA: v1\\nStates: 1\\nStart: 0\\n"
		"AP: 1 \"a\"\\nacc-name: all\\nAcceptance: 0 t\\n"
		"--BODY--\\nState: 0\\n[t] 0\\n--END--\\n'\n";

	TEST_CASE("ltlsynt stopped by the timeout of the request says so")
	{
		path_stubs stubs({{"ltlsynt", "#!/bin/sh\nexec /bin/sleep 30\n"}});
		auto r = synthesize("G a", {}, {"a"}, 1);
		REQUIRE_FALSE(r.has_value());
		says_the_request_time_limit(r.report(), 1);
	}

	// The second construction asked for a checked strategy does not answer
	// in the time the first one left.
	TEST_CASE("a checked strategy whose next construction runs out of time "
		"says so")
	{
		path_stubs stubs({
			{"ltlsynt", std::string("#!/bin/sh\n[ -s @DIR@/log ] && "
				"exec /bin/sleep 30\necho call >> @DIR@/log\n")
				+ wrong_strategy_text},
			{"ltlfilt", "#!/bin/sh\necho 'G \"a\"'\n"},
			{"ltl2tgba", "#!/bin/sh\necho automaton\n"},
			{"autfilt", "#!/bin/sh\nfor a in \"$@\"; do case \"$a\" in "
				"--intersect=*) echo 1; exit 0;; esac; done\n"
				"for a in \"$@\"; do f=\"$a\"; done\n/bin/cat \"$f\"\n"}});
		synthesis_options opts;
		opts.check = true;
		auto r = synthesize("G a", {}, {"a"}, 2, opts);
		REQUIRE_FALSE(r.has_value());
		says_the_request_time_limit(r.report(), 2);
	}

	// The check of a strategy is stopped by the timeout of the request: the
	// request has reached its limit, the check did not fail.
	TEST_CASE("a strategy check stopped by the timeout of the request says so")
	{
		path_stubs stubs({
			{"ltlsynt", std::string("#!/bin/sh\n") + wrong_strategy_text},
			{"ltlfilt", "#!/bin/sh\nexec /bin/sleep 30\n"}});
		synthesis_options opts;
		opts.check = true;
		auto r = synthesize("G a", {}, {"a"}, 1, opts);
		REQUIRE_FALSE(r.has_value());
		says_the_request_time_limit(r.report(), 1);
	}

	// Tools under which every strategy of ltlsynt fails its check at once;
	// ltlsynt logs its arguments, and @p unrealizable_with, when not empty,
	// is the construction under which it answers UNREALIZABLE.
	static std::map<std::string, std::string> failing_check_tools(
		const std::string& unrealizable_with = "")
	{
		std::string ltlsynt = "#!/bin/sh\necho \"$*\" >> @DIR@/log\n";
		if (!unrealizable_with.empty())
			ltlsynt += "case \" $* \" in *\" --algo=" + unrealizable_with
				+ " \"*) echo UNREALIZABLE; exit 1;; esac\n";
		return {
			{"ltlsynt", ltlsynt + wrong_strategy_text},
			{"ltlfilt", "#!/bin/sh\necho 'G \"a\"'\n"},
			{"ltl2tgba", "#!/bin/sh\necho automaton\n"},
			{"autfilt", "#!/bin/sh\nfor a in \"$@\"; do case \"$a\" in "
				"--intersect=*) echo 1; exit 0;; esac; done\n"
				"for a in \"$@\"; do f=\"$a\"; done\n/bin/cat \"$f\"\n"}};
	}

	// When the strategy of every construction fails its check, the verdict
	// of ltlsynt comes without a strategy, with a warning that names every
	// construction rejected: no internal error, and no UNKNOWN. sd, which
	// answers UNREALIZABLE for some realizable formulas, does not change it.
	TEST_CASE("a verdict whose every strategy fails its check comes without "
		"a strategy")
	{
		for (const char* sd : { "", "sd" }) {
			path_stubs stubs(failing_check_tools(sd));
			synthesis_options opts;
			opts.check = true;
			auto r = synthesize("G a", {}, {"a"}, 60, opts);
			const std::string text = report_text(r.report());
			INFO(sd << ": " << text);
			REQUIRE(r.has_value());
			CHECK(r.value().realizable);
			CHECK(r.value().hoa.empty());
			CHECK(count_lines(stubs.file("log")) == 6u);
			CHECK(text.find("rejected: the default construction, "
				"--algo=acd, --algo=ps, --algo=ds, --algo=sd, "
				"--algo=lar.old)") != std::string::npos);
			CHECK(text.find("internal error") == std::string::npos);
			CHECK(text.find("UNKNOWN") == std::string::npos);
		}
	}

	// A construction other than sd that answers UNREALIZABLE contradicts
	// the verdict, and no strategy shows it: no verdict is given.
	TEST_CASE("a verdict another construction contradicts, with no checked "
		"strategy, is no verdict")
	{
		path_stubs stubs(failing_check_tools("acd"));
		synthesis_options opts;
		opts.check = true;
		auto r = synthesize("G a", {}, {"a"}, 60, opts);
		const std::string text = report_text(r.report());
		INFO(text);
		REQUIRE_FALSE(r.has_value());
		CHECK(report_has_code(r.report(), code::internal_error));
		CHECK(text.find("UNREALIZABLE with --algo=acd")
			!= std::string::npos);
		CHECK(text.find("UNKNOWN") == std::string::npos);
	}

	// The probes of a new ltlsynt and the ltlsynt calls of the request share
	// its timeout: four probes of 2 s each do not fit in 3 s.
	TEST_CASE("the probes of ltlsynt share the timeout of the request")
	{
		// each probe (only they pass -f) answers as a correct ltlsynt
		// does, after 2 s
		path_stubs stubs({{"ltlsynt", std::string("#!/bin/sh\n")
			+ "[ \"$1\" = -f ] && /bin/sleep 2 >/dev/null 2>&1 </dev/null\n"
			+ probe_answers + "echo REALIZABLE\n"}}, false);
		const auto t0 = std::chrono::steady_clock::now();
		auto r = synthesize("G a", {}, {"a"}, 3);
		INFO("elapsed " << seconds_since(t0) << " s");
		REQUIRE_FALSE(r.has_value());
		says_the_request_time_limit(r.report(), 3);
	}

	// Every construction of a game gives up after 2 s: within a timeout of
	// 3 s the second one is stopped, and no third one starts.
	TEST_CASE("the constructions of a game share the timeout of the request")
	{
		path_stubs stubs({{"ltlsynt", "#!/bin/sh\necho call >> @DIR@/log\n"
			"/bin/sleep 2 >/dev/null 2>&1 </dev/null\n"
			"echo 'Too many acceptance sets used.  The limit is 32.' >&2\n"
			"exit 2\n"}});
		auto g = synthesize_game("G a", {}, {"a"}, 3);
		REQUIRE_FALSE(g.has_value());
		says_the_request_time_limit(g.report(), 3);
		CHECK(count_lines(stubs.file("log")) <= 2u);
	}

	// A game that no construction gives is told with the give-up of each
	// construction that refused it, as the verdict is: acd and ps give up
	// and ds fails otherwise, so the report names all three, and not only
	// the last.
	TEST_CASE("a game whose last construction fails otherwise keeps the "
		"give-ups before it")
	{
		path_stubs stubs({{"ltlsynt", "#!/bin/sh\n"
			"case \"$*\" in *--algo=ds*)\n"
			"echo 'ltlsynt: a failure of its own' >&2\nexit 2\n;;\nesac\n"
			"echo 'ltlsynt: Too many acceptance sets used.  The limit is "
			"32.' >&2\nexit 2\n"}});
		auto g = synthesize_game("G a", {}, {"a"}, 10, "acd");
		const std::string text = report_text(g.report());
		INFO(text);
		REQUIRE_FALSE(g.has_value());
		for (const std::string c : { "--algo=acd", "--algo=ps" })
		{
			CAPTURE(c);
			CHECK(text.find("gave up on the game of this formula with the "
				"construction " + c + ": Too many acceptance sets used")
				!= std::string::npos);
		}
		CHECK(text.find("ltlsynt --print-game-hoa produced no game")
			!= std::string::npos);
		CHECK(text.find("UNKNOWN") == std::string::npos);
	}

	// The same when the construction that follows runs out of the time of
	// the request.
	TEST_CASE("a game whose next construction runs out of time keeps the "
		"give-up before it")
	{
		path_stubs stubs({{"ltlsynt", "#!/bin/sh\n"
			"case \"$*\" in *--algo=acd*)\n"
			"echo 'ltlsynt: Too many acceptance sets used.  The limit is "
			"32.' >&2\nexit 2\n;;\nesac\n"
			"/bin/sleep 5 >/dev/null 2>&1 </dev/null\n"}});
		auto g = synthesize_game("G a", {}, {"a"}, 1, "acd");
		const std::string text = report_text(g.report());
		INFO(text);
		REQUIRE_FALSE(g.has_value());
		says_the_request_time_limit(g.report(), 1);
		CHECK(text.find("gave up on the game of this formula with the "
			"construction --algo=acd: Too many acceptance sets used")
			!= std::string::npos);
	}

	// Control: a construction that gives the game after the give-up of the
	// first still says so as a warning, and the give-up stays in the
	// report for a reprint only.
	TEST_CASE("a game of the next construction after a give-up is told with "
		"a warning")
	{
		path_stubs stubs({{"ltlsynt", "#!/bin/sh\n"
			"case \"$*\" in *--algo=acd*)\n"
			"echo 'ltlsynt: Too many acceptance sets used.  The limit is "
			"32.' >&2\nexit 2\n;;\nesac\n"
			"printf 'HOA: v1\\nStates: 4\\nStart: 0\\nAP: 1 \"a\"\\n"
			"acc-name: all\\nAcceptance: 0 t\\nproperties: trans-labels "
			"explicit-labels state-acc deterministic\\n"
			"spot-state-player: 0 0 1 1\\ncontrollable-AP: 0\\n--BODY--\\n"
			"State: 0\\n[t] 2\\nState: 1\\n[t] 3\\nState: 2\\n[0] 1\\n"
			"State: 3\\n[t] 1\\n--END--\\n'\n"}});
		auto g = synthesize_game("G a", {}, {"a"}, 10, "acd");
		const std::string text = report_text(g.report());
		INFO(text);
		REQUIRE(g.has_value());
		CHECK(text.find("so the game is that of --algo=ps")
			!= std::string::npos);
		const std::string gave_up_line = "gave up on the game of this "
			"formula with the construction --algo=acd: Too many "
			"acceptance sets used";
		CHECK(text.find(gave_up_line) == std::string::npos);
		std::ostringstream all;
		g.report().reprint(all);
		CHECK(all.str().find(gave_up_line) != std::string::npos);
	}

	// The games ltlsynt prints are kept in one cache for the process: the
	// engine runs one call at a time, from whichever thread makes it.
	TEST_CASE("a game read on one thread is not asked again on another")
	{
		// the game ltlsynt prints for d_0
		path_stubs stubs({{"ltlsynt", "#!/bin/sh\necho call >> @DIR@/log\n"
			"printf 'HOA: v1\\nStates: 4\\nStart: 0\\nAP: 1 \"d_0\"\\n"
			"acc-name: all\\nAcceptance: 0 t\\nproperties: trans-labels "
			"explicit-labels state-acc deterministic\\n"
			"spot-state-player: 0 0 1 1\\ncontrollable-AP: 0\\n--BODY--\\n"
			"State: 0\\n[t] 2\\nState: 1\\n[t] 3\\nState: 2\\n[0] 1\\n"
			"State: 3\\n[t] 1\\n--END--\\n'\n"}});
		auto ask = [] {
			return alg_d::call_ltlsynt_game("G (d_0 | X d_0)", {},
				{ "d_0" });
		};
		std::optional<result<alg_d::synth_game>> first, second;
		std::thread([&] { first.emplace(ask()); }).join();
		std::thread([&] { second.emplace(ask()); }).join();
		REQUIRE(first.has_value());
		REQUIRE(second.has_value());
		CHECK(first->has_value());
		CHECK(second->has_value());
		CHECK(count_lines(stubs.file("log")) == 1u);
	}
}

TEST_SUITE("spawn_capture failures") {

	TEST_CASE("a missing binary is not_found") {
		auto r = spawn_capture({"tau-no-such-binary"}, 5,
			[](int) { return true; });
		REQUIRE_FALSE(r.has_value());
		const auto text = report_text(r.report());
		CHECK(text.find("was not found") != std::string::npos);
		CHECK(text.find("tau-no-such-binary") != std::string::npos);
	}

	TEST_CASE("an empty argv is refused") {
		auto r = spawn_capture({}, 5, [](int) { return true; });
		REQUIRE_FALSE(r.has_value());
		CHECK(report_text(r.report()).find("non-empty argv")
			!= std::string::npos);
	}

#ifndef _WIN32
	TEST_CASE("a file with no execute permission does not run") {
		const auto path = std::filesystem::temp_directory_path()
			/ "tau_spawn_not_executable";
		{ std::ofstream f(path); f << "#!/bin/sh\n"; }
		std::filesystem::permissions(path,
			std::filesystem::perms::owner_read
				| std::filesystem::perms::owner_write);
		auto r = spawn_capture({path.string()}, 5, [](int) { return true; });
		std::filesystem::remove(path);
		REQUIRE_FALSE(r.has_value());
		CHECK(report_text(r.report()).find("failed to spawn the command")
			!= std::string::npos);
	}

	TEST_CASE("a killed child reports its signal") {
		auto r = spawn_capture({"sh", "-c", "kill -KILL $$"}, 30,
			[](int) { return true; });
		REQUIRE_FALSE(r.has_value());
		CHECK(report_text(r.report()).find("killed by a signal")
			!= std::string::npos);
	}
#endif

	TEST_CASE("an exit code the caller refuses keeps the output") {
		auto r = spawn_capture({"sh", "-c", "echo seen; exit 3"}, 30,
			[](int code) { return code == 0; });
		REQUIRE_FALSE(r.has_value());
		const auto text = report_text(r.report());
		CHECK(text.find("exited with an unexpected code") != std::string::npos);
		CHECK(text.find("seen") != std::string::npos);
	}
}

// Every ltlsynt outcome that is not a verdict names its cause: a missing or
// untrusted ltlsynt is a configuration error, an ltlsynt that answers
// nothing tau reads an internal error. None is UNKNOWN, and no option
// turns a verdict into one.
TEST_SUITE("ltlsynt outcomes") {

	// The emptiness of a tau constant is a decision of its own: with no
	// ltlsynt, a comparison that reads the constant fails with the
	// configuration error, as the same question at the top level does,
	// never with UNKNOWN (the comparison hook leaves the atom undecided
	// and keeps only a nested tau refusal of the failure).
	TEST_CASE("a missing ltlsynt under a tau constant is the configuration "
		"error")
	{
		path_stubs none({{"autfilt", "#!/bin/sh\nexit 0\n"}});
		path_scope no_spot("/nonexistent");
		auto r = api<node_t>::sat("{ always o131[t]:bv[1] = 1 "
			"|| always i131[t]:bv[1] = 0 }:tau != 0");
		const std::string text = report_text(r.report());
		INFO(text);
		REQUIRE_FALSE(r.has_value());
		CHECK(report_has_code(r.report(), code::not_found));
		CHECK(text.find("configuration error: ltlsynt is neither in "
			"spot-bin") != std::string::npos);
		CHECK(text.find("UNKNOWN") == std::string::npos);
	}

	// The control: with ltlsynt the same comparison is decided. Its own
	// streams, so that no answer of the case above is reused.
	TEST_CASE("a tau constant compared with 0 is decided with ltlsynt"
		* doctest::skip(!ltlsynt_available()))
	{
		auto r = api<node_t>::sat("{ always o132[t]:bv[1] = 1 "
			"|| always i132[t]:bv[1] = 0 }:tau != 0");
		INFO(report_text(r.report()));
		REQUIRE(r.has_value());
		CHECK(r.value());
	}

	// an ltlsynt that answers UNREALIZABLE to every question, the probes
	// tau asks before it trusts one included
	TEST_CASE("an ltlsynt that answers the probes wrongly is not run") {
		path_stubs stubs({{"ltlsynt", "#!/bin/sh\necho UNREALIZABLE\n"
			"exit 1\n"}}, false);
		auto r = api<node_t>::realizable(
			"G (i81[t]:bv[1] = 1 -> F (o81[t]:bv[1] = 1))");
		const std::string text = report_text(r.report());
		INFO(text);
		REQUIRE_FALSE(r.has_value());
		CHECK(report_has_code(r.report(), code::not_found));
		CHECK(text.find("configuration error") != std::string::npos);
		CHECK(text.find(stubs.file("ltlsynt")) != std::string::npos);
		// the question, the answer it got and the patch that fixes it
		CHECK(text.find("answers UNREALIZABLE for `!b & (FGb | (GFc & "
			"FG!a) | G(Fa & F!c))`") != std::string::npos);
		CHECK(text.find("without patch 0001") != std::string::npos);
		CHECK(text.find("UNKNOWN") == std::string::npos);
	}

	TEST_CASE("an ltlsynt that exits without a verdict is an internal error")
	{
		path_stubs stubs({{"ltlsynt",
			"#!/bin/sh\necho \"$*\" >> @DIR@/log\nexit 2\n"}});
		auto r = api<node_t>::realizable(
			"G (i82[t]:bv[1] = 1 -> F (o82[t]:bv[1] = 1))");
		const std::string text = report_text(r.report());
		INFO(text);
		REQUIRE_FALSE(r.has_value());
		CHECK(report_has_code(r.report(), code::internal_error));
		CHECK(text.find("UNKNOWN") == std::string::npos);
		// it was asked, and as it printed no give-up, no other
		// construction is asked
		const auto calls = read_lines(stubs.file("log"));
		CHECK_FALSE(calls.empty());
		for (const auto& line : calls)
			if (line.find("--print-game-hoa") == std::string::npos)
				CHECK_MESSAGE(line.find("--algo=") == std::string::npos,
					line);
	}

	// What Spot's ltlsynt prints on stderr when a construction needs more
	// acceptance sets than Spot allows, and its exit code.
	const char* give_up =
		"echo 'ltlsynt: Too many acceptance sets used.  The limit is 32.' >&2\n"
		"exit 2\n";

	// ltl-synth-algo chooses how a verdict is found, not the verdict
	TEST_CASE("an asked construction that gives up leaves the verdict to the "
		"next, with a warning" * doctest::skip(!ltlsynt_available()))
	{
		path_stubs stubs({{"ltlsynt", std::string("#!/bin/sh\n"
			"case \"$*\" in *--algo=lar*)\n") + give_up + ";;\nesac\n"
			"exec @REAL_ltlsynt@ \"$@\"\n"}});
		const std::string saved = ltl_synth_algo_param;
		ltl_synth_algo_param = "lar";
		auto r = api<node_t>::realizable(
			"G (i86[t]:bv[1] = 1 -> F (o86[t]:bv[1] = 1))");
		ltl_synth_algo_param = saved;
		const std::string text = report_text(r.report());
		INFO(text);
		REQUIRE(r.has_value());
		CHECK(r.value());
		CHECK(text.find("with the construction --algo=lar (Too many "
			"acceptance sets used") != std::string::npos);
		CHECK(text.find("so the verdict is that of --algo=acd")
			!= std::string::npos);
		CHECK(text.find("internal error") == std::string::npos);
		CHECK(text.find("UNKNOWN") == std::string::npos);
	}

	// The limit is one of how Spot was built: a refusal that names it and
	// the build option that raises it, no internal error
	TEST_CASE("every construction giving up is a refusal that names the "
		"limit of Spot")
	{
		path_stubs stubs({{"ltlsynt", std::string("#!/bin/sh\n") + give_up}});
		auto r = api<node_t>::realizable(
			"G (i87[t]:bv[1] = 1 -> F (o87[t]:bv[1] = 1))");
		const std::string text = report_text(r.report());
		INFO(text);
		REQUIRE_FALSE(r.has_value());
		CHECK(report_has_code(r.report(), code::solver_error));
		CHECK_FALSE(report_has_code(r.report(), code::internal_error));
		CHECK(report_has_attr(r.report(), tau_lang::label::limit));
		CHECK(text.find("ltlsynt cannot decide this formula: every "
			"construction asked (lar, its default; --algo=acd; --algo=ps; "
			"--algo=ds) needs more acceptance sets than its Spot allows "
			"(Too many acceptance sets used.  The limit is 32.)")
			!= std::string::npos);
		CHECK(text.find("--enable-max-accsets=128") != std::string::npos);
		CHECK(text.find("spot-bin") != std::string::npos);
		CHECK(text.find("internal error") == std::string::npos);
		CHECK(text.find("UNKNOWN") == std::string::npos);
	}

	// ltl-decompose no: every construction gives up on the formula as a
	// whole, and each is asked again with the decomposition of ltlsynt on
	// before the refusal; the verdict is that of the decomposed call, with
	// a warning
	TEST_CASE("a decomposition turned off is turned on before every "
		"construction gives up" * doctest::skip(!ltlsynt_available()))
	{
		path_stubs stubs({{"ltlsynt", std::string("#!/bin/sh\n"
			"case \"$*\" in *--print-game-hoa*) ;;\n"
			"*--decompose=no*)\n") + give_up + ";;\nesac\n"
			"exec @REAL_ltlsynt@ \"$@\"\n"}});
		const std::string saved = ltl_decompose_param;
		ltl_decompose_param = "no";
		auto r = api<node_t>::realizable(
			"G (i90[t]:bv[1] = 1 -> F (o90[t]:bv[1] = 1))");
		ltl_decompose_param = saved;
		const std::string text = report_text(r.report());
		INFO(text);
		REQUIRE(r.has_value());
		CHECK(r.value());
		CHECK(text.find("with the construction lar, its default, with "
			"--decompose=no (Too many acceptance sets used")
			!= std::string::npos);
		CHECK(text.find("so the verdict is that of lar, its default, "
			"with --decompose=yes") != std::string::npos);
		CHECK(text.find("internal error") == std::string::npos);
		CHECK(text.find("UNKNOWN") == std::string::npos);
	}

	// with the decomposition on as well, every call gives up: the refusal
	// names the eight calls asked
	TEST_CASE("every construction giving up with and without the "
		"decomposition is a refusal")
	{
		path_stubs stubs({{"ltlsynt", std::string("#!/bin/sh\n"
			"echo \"$*\" >> @DIR@/log\n") + give_up}});
		const std::string saved = ltl_decompose_param;
		ltl_decompose_param = "no";
		auto r = api<node_t>::realizable(
			"G (i91[t]:bv[1] = 1 -> F (o91[t]:bv[1] = 1))");
		ltl_decompose_param = saved;
		const std::string text = report_text(r.report());
		INFO(text);
		REQUIRE_FALSE(r.has_value());
		CHECK(report_has_code(r.report(), code::solver_error));
		CHECK(text.find("every construction asked (lar, its default, with "
			"--decompose=no; --algo=acd, with --decompose=no; --algo=ps, "
			"with --decompose=no; --algo=ds, with --decompose=no; lar, its "
			"default, with --decompose=yes; --algo=acd, with "
			"--decompose=yes; --algo=ps, with --decompose=yes; --algo=ds, "
			"with --decompose=yes)") != std::string::npos);
		size_t decomposed = 0;
		for (const auto& line : read_lines(stubs.file("log")))
			if (line.find("--decompose=yes") != std::string::npos)
				++decomposed;
		CHECK(decomposed >= 4u);
		CHECK(text.find("internal error") == std::string::npos);
		CHECK(text.find("UNKNOWN") == std::string::npos);
	}

	// every construction asked is a rejected candidate of the error, and
	// its give-up, a warning, tells why
	TEST_CASE("the give-up of every construction asked stays in the report") {
		path_stubs stubs({{"ltlsynt", std::string("#!/bin/sh\n") + give_up}});
		auto r = api<node_t>::realizable(
			"G (i88[t]:bv[1] = 1 -> F (o88[t]:bv[1] = 1))");
		const std::string text = report_text(r.report());
		INFO(text);
		REQUIRE_FALSE(r.has_value());
		for (const std::string c : { "lar, its default", "--algo=acd",
			"--algo=ps", "--algo=ds" })
		{
			CAPTURE(c);
			CHECK(text.find("gave up on this formula with the construction "
				+ c + ": Too many acceptance sets used")
				!= std::string::npos);
		}
	}

	// lar, the default, gives up and acd decides: the give-up of lar stays
	// in the report as a rejected candidate, which only a reprint shows
	TEST_CASE("a construction that gave up stays in the report of the "
		"verdict" * doctest::skip(!ltlsynt_available()))
	{
		path_stubs stubs({{"ltlsynt", std::string("#!/bin/sh\n"
			"case \"$*\" in *--algo=*) ;; *)\n") + give_up + ";;\nesac\n"
			"exec @REAL_ltlsynt@ \"$@\"\n"}});
		auto r = api<node_t>::realizable(
			"G (i89[t]:bv[1] = 1 -> F (o89[t]:bv[1] = 1))");
		const std::string text = report_text(r.report());
		INFO(text);
		REQUIRE(r.has_value());
		CHECK(r.value());
		const report& rep = r.report();
		bool rejected = false;
		for (const auto& n : rep.nodes())
			if (rep.str(n.key) == "ltlsynt gave no verdict with this "
				"construction" && node_attr_text(rep, n,
					tau_lang::label::value) == "lar, its default")
				rejected = true;
		CHECK(rejected);
		const std::string gave_up_line = "gave up on this formula with "
			"the construction lar, its default: Too many acceptance sets";
		CHECK(text.find(gave_up_line) == std::string::npos);
		std::ostringstream all;
		rep.reprint(all);
		CHECK(all.str().find(gave_up_line) != std::string::npos);
	}

	TEST_CASE("a strategy with a garbled state count is an internal error")
	{
		path_stubs stubs({{"ltlsynt", "#!/bin/sh\necho REALIZABLE\n"
			"printf 'HOA: v1\\nStates: 4294967297\\nStart: 0\\n"
			"AP: 1 \"p0\"\\nacc-name: all\\nAcceptance: 0 t\\n"
			"--BODY--\\nState: 0\\n[t] 0\\n--END--\\n'\n"}});
		auto r = api<node_t>::realizable(
			"G (i83[t]:bv[1] = 1 -> F (o83[t]:bv[1] = 1))");
		const std::string text = report_text(r.report());
		INFO(text);
		REQUIRE_FALSE(r.has_value());
		CHECK(report_has_code(r.report(), code::internal_error));
		CHECK(text.find("UNKNOWN") == std::string::npos);
	}

	// the strategy of two states alternates o84 and o85 independently
	TEST_CASE("a strategy above ltl-strategy-max-states keeps its verdict"
		* doctest::skip(!ltlsynt_available()))
	{
		api<node_t>::set_ltl_strategy_max_states(1);
		auto r = api<node_t>::realizable(
			"G (o84[t]:bv[1] = 1 -> F (o84[t]:bv[1] = 0)) && "
			"G (o84[t]:bv[1] = 0 -> F (o84[t]:bv[1] = 1)) && "
			"G (o85[t]:bv[1] = 1 -> F (o85[t]:bv[1] = 0)) && "
			"G (o85[t]:bv[1] = 0 -> F (o85[t]:bv[1] = 1))");
		api<node_t>::set_ltl_strategy_max_states(0);
		const std::string text = report_text(r.report());
		INFO(text);
		REQUIRE(r.has_value());
		CHECK(r.value());
		CHECK(text.find("above ltl-strategy-max-states (1)")
			!= std::string::npos);
	}
}

TEST_SUITE("LTL(ABA) open points: budgets and memos") {

	TEST_CASE("a repeated full-LTL satisfiability query runs no ltlsynt"
		* doctest::skip(!ltlsynt_available() || !memo_enabled))
	{
		// flatten_always_conjuncts merges the two always parts, so the
		// formula the memo stores differs from the one it is asked.
		tref fm = spec_main("always (o16[t] = 0) && always (o17[t] = 1) && "
			"((o18[t] = 0) until (o18[t] = 1)).");
		REQUIRE(fm != nullptr);
		REQUIRE(flatten_always_conjuncts<node_t>(fm) != fm);
		path_stubs stubs({{"ltlsynt", logging_ltlsynt}});
		auto first = is_tau_formula_sat<node_t>(fm, 0, false);
		REQUIRE(first.has_value());
		const size_t n1 = count_lines(stubs.file("log"));
		auto second = is_tau_formula_sat<node_t>(fm, 0, false);
		REQUIRE(second.has_value());
		const size_t n2 = count_lines(stubs.file("log")) - n1;
		CHECK(first.value() == second.value());
		INFO("first query: " << n1 << " calls, second: " << n2);
		REQUIRE(n1 > 0);
		CHECK(n2 == 0);
	}

	// A tau block that reads a qlt constant and an sbf constant at every
	// step under a path quantifier: no decision computes its condition (the
	// path E picks is not held to one value of the sbf constant).
	TEST_CASE("an undecided atom is feasible, not infeasible") {
		tref fm = spec_main("F (o19[t]:tau & { E(G(i1[t]:qlt"
			" > <:c>:qlt && i3[t]:sbf & <:d>:sbf = 0)) }:tau != 0).");
		REQUIRE(fm != nullptr);
		auto atoms = extract_data_atoms<node_t>(fm);
		REQUIRE(atoms.size() == 1);
		tref atom = atoms[0].first;
		auto sat = is_non_temp_nso_satisfiable<node_t>(atom);
		REQUIRE_FALSE(sat.has_value());
		ltl_verdict_undecided = false;
		auto existential = aba_existential_feasible<node_t>(atom);
		REQUIRE(existential.has_value());
		CHECK(existential.value());
		CHECK(ltl_verdict_undecided);
		ltl_verdict_undecided = false;
		auto synthesis = aba_synthesis_feasible<node_t>(atom);
		REQUIRE(synthesis.has_value());
		CHECK(synthesis.value());
		CHECK(ltl_verdict_undecided);
		// an edge is accepted only on a proven answer
		ltl_verdict_undecided = false;
		auto proven = aba_existential_proven_feasible<node_t>(atom);
		REQUIRE(proven.has_value());
		CHECK_FALSE(proven.value());
		CHECK(ltl_verdict_undecided);
		ltl_verdict_undecided = false;
	}

	// A rational between two named points: some values of the points
	// (c < d) leave room for it, so the atom is feasible and proven so.
	TEST_CASE("an atom between two named points is feasible") {
		tref fm = spec_main("F (o19[t]:qlt > {c}:qlt"
			" && o19[t]:qlt < {d}:qlt).");
		REQUIRE(fm != nullptr);
		auto atoms = extract_data_atoms<node_t>(fm);
		REQUIRE(atoms.size() == 1);
		tref atom = atoms[0].first;
		auto sat = is_non_temp_nso_satisfiable<node_t>(atom);
		REQUIRE(sat.has_value());
		CHECK(sat.value());
		ltl_verdict_undecided = false;
		auto proven = aba_existential_proven_feasible<node_t>(atom);
		REQUIRE(proven.has_value());
		CHECK(proven.value());
		CHECK_FALSE(ltl_verdict_undecided);
		ltl_verdict_undecided = false;
	}

	// A functional quantifier over bitvector arithmetic is decided bit by
	// bit: o19 = 1 makes x * o19 take every value, so the join is 1.
	TEST_CASE("an atom with a functional quantifier over arithmetic is decided") {
		tref fm = spec_main("F ((fex x (x * o19[t]:bv[4])) = 1).");
		REQUIRE(fm != nullptr);
		auto atoms = extract_data_atoms<node_t>(fm);
		REQUIRE(atoms.size() == 1);
		tref atom = atoms[0].first;
		auto sat = is_non_temp_nso_satisfiable<node_t>(atom);
		REQUIRE(sat.has_value());
		CHECK(sat.value());
		ltl_verdict_undecided = false;
		auto proven = aba_existential_proven_feasible<node_t>(atom);
		REQUIRE(proven.has_value());
		CHECK(proven.value());
		CHECK_FALSE(ltl_verdict_undecided);
		ltl_verdict_undecided = false;
	}
}

TEST_SUITE("LTL(ABA) open points: consistency constraints") {

	TEST_CASE("a recorded implication does not subsume a k-ary forbid")
	{
		// each comparison under its own F is a proposition of its own
		tref fm = spec_main("G (F (o21[t]:qlt > o22[t]:qlt) && "
			"F (o22[t]:qlt > o23[t]:qlt) && F (o23[t]:qlt > o21[t]:qlt)).");
		REQUIRE(fm != nullptr);
		auto atoms = extract_data_atoms<node_t>(fm);
		REQUIRE(atoms.size() == 3);
		auto forbids_all = [&](const std::string& skel) {
			for (const auto& [_, p] : atoms)
				if (skel.find(p) == std::string::npos) return false;
			return skel.find("G(!(") != std::string::npos;
		};
		{
			std::string skel = "base";
			std::vector<std::string> out;
			extend_consistency_positive_k_ary<node_t>(atoms, skel, &out);
			INFO(skel);
			REQUIRE(forbids_all(skel));
		}
		std::string skel = "base";
		std::vector<std::string> out = {
			"G(" + atoms[0].second + " -> " + atoms[1].second + ")" };
		extend_consistency_positive_k_ary<node_t>(atoms, skel, &out);
		INFO(skel);
		CHECK(forbids_all(skel));
	}

	// A named point {c}:qlt is the constant symbol <:c>
	// (constants_as_symbols), and the skeleton reads a comparison of
	// constants as one rigid proposition, so `{c}:qlt > {0}:qlt` is no
	// stream-free residue: it was refused while {c} was a value.
	TEST_CASE("a comparison of a named point is a proposition of its constant") {
		tref fm = spec_main("F (o24[t]:qlt = {0}:qlt) && "
			"G (o24[t]:qlt = {0}:qlt || {c}:qlt > {0}:qlt).");
		REQUIRE(fm != nullptr);
		auto atoms = extract_data_atoms<node_t>(fm);
		auto skel = ltl_skeleton_with_testers<node_t>(fm, atoms);
		INFO("skeleton: " << (skel.has_value() ? skel.value().first : ""));
		CHECK(skel.has_value());
	}
}

TEST_SUITE("LTL(ABA) open points: validity") {

	// valid reads i29 as an output; its new name must not be o_in_i29
	TEST_CASE("valid keeps an input apart from an output named after it") {
		auto safety = api<node_t>::valid("always (o_in_i29[t] = i29[t])");
		REQUIRE(safety.has_value());
		CHECK_FALSE(safety.value());
		auto ltl = api<node_t>::valid("G F (o_in_i29[t] = i29[t])");
		REQUIRE(ltl.has_value());
		CHECK_FALSE(ltl.value());
	}
}

TEST_SUITE("LTL(ABA) open points: execution") {

	// The safety route refutes the spec of the two counter-route cases
	// (o32[1] = 1, yet o32[1] = o31[0] = 0), whose temporal part reads
	// fixed steps: the counter route is tried after it.
	TEST_CASE("the counter route reports an undecided spec as unknown") {
		path_stubs stubs({{"ltlsynt", mute_ltlsynt}});
		io_context<node_t> ctx;
		auto nso = get_nso_rr<node_t>(ctx, tau::get("always o32[1] = 1 && "
			"o32[0] = 0 && o32[t] = o31[t-1] && o31[t-1] = 0.")
			.value_or(nullptr));
		REQUIRE(nso.has_value());
		auto i = interpreter<node_t>::make_interpreter(
			nso.value().main->get(), ctx);
		REQUIRE_FALSE(i.has_value());
		const std::string text = report_text(i.report());
		INFO(text);
		CHECK(text.find("Tau specification is unsat") == std::string::npos);
	}

	// Only the data game refutes on the default path: an abstraction that
	// is unrealizable while no data game decides is undecided.
	TEST_CASE("the counter route reports an undecided refutation as unknown") {
		path_stubs stubs({{"ltlsynt", refuting_ltlsynt}});
		io_context<node_t> ctx;
		auto nso = get_nso_rr<node_t>(ctx, tau::get("always o32[1] = 1 && "
			"o32[0] = 0 && o32[t] = o31[t-1] && o31[t-1] = 0.")
			.value_or(nullptr));
		REQUIRE(nso.has_value());
		auto i = interpreter<node_t>::make_interpreter(
			nso.value().main->get(), ctx);
		REQUIRE_FALSE(i.has_value());
		const std::string text = report_text(i.report());
		INFO(text);
		CHECK(text.find("Tau specification is unsat") == std::string::npos);
		CHECK(text.find("UNKNOWN") != std::string::npos);
	}

	TEST_CASE("execution stops once the data game refutes the spec"
		* doctest::skip(!ltlsynt_available()))
	{
		// o43 is o41 two steps back, which the abstraction's windows miss
		tref fm = spec_main("G (o42[t]:bv[1] = o41[t-1]:bv[1]) && "
			"G (o43[t]:bv[1] = o42[t-1]:bv[1]) && "
			"G (F (o43[t]:bv[1] != o41[t-2]:bv[1])).");
		REQUIRE(fm != nullptr);
		path_stubs stubs({{"ltlsynt", logging_ltlsynt}});
		std::shared_ptr<data_game_strategy<node_t>> ds;
		bool unrealizable = false;
		(void) ltl_to_safety_formula_full<node_t>(fm, &ds, false,
			&unrealizable);
		auto calls = read_lines(stubs.file("log"));
		size_t game = calls.size(), after = 0;
		for (size_t k = 0; k < calls.size(); ++k)
			if (calls[k].find("--print-game-hoa") != std::string::npos)
				{ game = k; break; }
		for (size_t k = game + 1; k < calls.size(); ++k) ++after;
		INFO("calls: " << calls.size() << ", after the game: " << after);
		REQUIRE(unrealizable);
		CHECK(after == 0);
	}

	TEST_CASE("run follows realizable for CTL* specifications"
		* doctest::skip(!ltlsynt_available()))
	{
		for (const char* spec_text : {
			"A G F (o51[t] = 1)",
			"A (G F o51[t] = 1) && E (F o52[t] = 1)",
			"!(E F o51[t] = 1)",
			"A ((o51[t] = 1) until (o52[t] = 1)) && "
				"A G (o51[t] = 1 || o51[t] = 0)",
			"!!(A F o51[t] = 1)",
			"A (F o51[t] = 1 && (o52[t] = 0 || o52[t] != 0))",
		}) {
			const std::string s = spec_text;
			CAPTURE(s);
			auto rz = api<node_t>::realizable(s);
			INFO(report_text(rz.report()));
			REQUIRE(rz.has_value());
			REQUIRE(rz.value());
			io_context<node_t> ctx;
			auto nso = get_nso_rr<node_t>(ctx,
				tau::get(s + ".").value_or(nullptr));
			REQUIRE(nso.has_value());
			auto i = interpreter<node_t>::make_interpreter(
				nso.value().main->get(), ctx);
			INFO(report_text(i.report()));
			CHECK(i.has_value());
		}
	}

	// A self-check that cannot start proves nothing. The stub answers the
	// first two ltlsynt calls, enough for the verdict (the game the capped
	// data game reads on codes alone, and the strategy of the abstraction),
	// and refuses every later one, so the program the check makes has no
	// strategy ("no strategy was synthesised"): Tau contradicts itself, and
	// realizable is an internal error saying the program could not be
	// built. Before, the check found
	// nothing and the verdict was T. o121 is typed here only: a stream's
	// type holds for the whole process.
	TEST_CASE("realizable is an internal error when its check cannot build "
		"the program" * doctest::skip(!ltlsynt_available()))
	{
		const char* refusing_after_two =
			"#!/bin/sh\n"
			"n=$(cat @DIR@/count 2>/dev/null || echo 0)\n"
			"n=$((n + 1)); echo $n > @DIR@/count\n"
			"[ $n -gt 2 ] && exit 2\n"
			"exec @REAL_ltlsynt@ \"$@\"\n";
		path_stubs stubs({{"ltlsynt", refusing_after_two}});
		const size_t saved = data_game_test_max_nodes;
		data_game_test_max_nodes = 16;
		data_game_test_no_formulas = true;
		auto rz = api<node_t>::realizable(std::string(
			"G F (o121[t]:sbf = {a}:sbf) && G F (o121[t-1]:sbf = {b}:sbf)"));
		data_game_test_max_nodes = saved;
		data_game_test_no_formulas = false;
		const std::string text = report_text(rz.report());
		INFO(text);
		const auto calls = read_lines(stubs.file("count"));
		INFO("ltlsynt calls: " << (calls.empty() ? "none" : calls.front()));
		CHECK_FALSE(rz.has_value());
		CHECK(report_has_code(rz.report(), code::internal_error));
		CHECK(text.find("Tau contradicts itself: it found this "
			"specification realizable, but the program of that verdict "
			"could not be built: ") != std::string::npos);
	}

	// A time limit the user set, met while the check builds its program,
	// shows nothing against the verdict: it is not the internal error of a
	// finding, but the limit's own answer. The stub answers the first two
	// ltlsynt calls, as above, and sleeps through every later one, so the
	// limit is met in the check, which makes the third call. Before, the
	// check named the timeout only in the text of an UNKNOWN. o122 is typed
	// here only. The case above leaves the games of the same formula, but
	// for the name of the stream, in the synthesis cache, which would spare
	// the calls this case counts: the reset empties it first.
	TEST_CASE("a time limit met in the check is no finding"
		* doctest::skip(!ltlsynt_available()))
	{
		api<node_t>::reset();
		const char* sleeping_after_two =
			"#!/bin/sh\n"
			"n=$(cat @DIR@/count 2>/dev/null || echo 0)\n"
			"n=$((n + 1)); echo $n > @DIR@/count\n"
			"[ $n -gt 2 ] && exec sleep 60\n"
			"exec @REAL_ltlsynt@ \"$@\"\n";
		path_stubs stubs({{"ltlsynt", sleeping_after_two}});
		const size_t saved = data_game_test_max_nodes;
		const size_t saved_limit = time_limit_param;
		data_game_test_max_nodes = 16;
		data_game_test_no_formulas = true;
		api<node_t>::set_time_limit(10);
		auto rz = api<node_t>::realizable(std::string(
			"G F (o122[t]:sbf = {a}:sbf) && G F (o122[t-1]:sbf = {b}:sbf)"));
		time_limit_param = saved_limit;
		data_game_test_max_nodes = saved;
		data_game_test_no_formulas = false;
		const std::string text = report_text(rz.report());
		INFO(text);
		const auto calls = read_lines(stubs.file("count"));
		INFO("ltlsynt calls: " << (calls.empty() ? "none" : calls.front()));
		REQUIRE_FALSE(calls.empty());
		CHECK(std::stoi(calls.front()) > 2);
		CHECK_FALSE(rz.has_value());
		CHECK(text.find("time limit reached") != std::string::npos);
		CHECK_FALSE(report_has_code(rz.report(), code::internal_error));
		CHECK(text.find("contradicts itself") == std::string::npos);
	}

	// A reset restarts the revised spec, so its fixed step stays at 6.
	TEST_CASE("a revised data-game run keeps its fixed steps after reset"
		* doctest::skip(!ltlsynt_available()))
	{
		io_context<node_t> ctx;
		auto nso = get_nso_rr<node_t>(ctx,
			tau::get("always F (o71[t]:bv[1] = 0).").value_or(nullptr));
		REQUIRE(nso.has_value());
		auto made = interpreter<node_t>::make_interpreter(
			nso.value().main->get(), ctx);
		REQUIRE(made.has_value());
		auto& i = made.value();
		REQUIRE(i.plays_data_game());
		std::map<std::string, std::string> values;
		auto run = [&](int steps) {
			values.clear();
			for (int k = 0; k < steps; ++k) {
				auto sr = i.step();
				REQUIRE(sr.has_value());
				if (const auto& out = sr.value().first)
					for (const auto& [var, val] : *out)
						values[tau::get(var).to_str()] =
							tau::get(val).to_str();
			}
		};
		run(2);
		// made at step 2, the update's fixed step 4 is step 6
		auto psi = api<node_t>::get_formula("o71[4]:bv[1] = 1");
		REQUIRE(psi.has_value());
		auto accepted = i.update(psi.value());
		REQUIRE(accepted.has_value());
		REQUIRE(accepted.value());
		REQUIRE(i.plays_data_game());
		run(5);
		REQUIRE(values["o71[6]:bv[1]"] == "1");
		i.reset();
		run(7);
		INFO("o71[4] = " << values["o71[4]:bv[1]"]);
		CHECK(values["o71[6]:bv[1]"] == "1");
	}

	// The update names a stream the running spec does not, with no type.
	TEST_CASE("a data-game run accepts an update on a new untyped stream"
		* doctest::skip(!ltlsynt_available()))
	{
		io_context<node_t> ctx;
		auto nso = get_nso_rr<node_t>(ctx,
			tau::get("always F (o1[t] = 0).").value_or(nullptr));
		REQUIRE(nso.has_value());
		auto made = interpreter<node_t>::make_interpreter(
			nso.value().main->get(), ctx);
		REQUIRE(made.has_value());
		auto& i = made.value();
		REQUIRE(i.plays_data_game());
		REQUIRE(i.step().has_value());
		auto psi = api<node_t>::get_formula("always F (o2[t] = 1)");
		REQUIRE(psi.has_value());
		auto accepted = i.update(psi.value());
		REQUIRE(accepted.has_value());
		CHECK(accepted.value());
		CHECK(i.step().has_value());
	}

	// An untyped stream of the update named like a running one takes its
	// type, so its values are the running stream's.
	TEST_CASE("an untyped update of a running stream takes its type"
		* doctest::skip(!ltlsynt_available()))
	{
		io_context<node_t> ctx;
		auto nso = get_nso_rr<node_t>(ctx,
			tau::get("always F (o1[t]:bv[8] = 0).").value_or(nullptr));
		REQUIRE(nso.has_value());
		auto made = interpreter<node_t>::make_interpreter(
			nso.value().main->get(), ctx);
		REQUIRE(made.has_value());
		auto& i = made.value();
		REQUIRE(i.plays_data_game());
		REQUIRE(i.step().has_value());
		auto psi = api<node_t>::get_formula("o1[3] = {7}");
		REQUIRE(psi.has_value());
		auto accepted = i.update(psi.value());
		REQUIRE(accepted.has_value());
		REQUIRE(accepted.value());
		std::map<std::string, std::string> values;
		for (int k = 0; k < 4; ++k) {
			auto sr = i.step();
			REQUIRE(sr.has_value());
			if (const auto& out = sr.value().first)
				for (const auto& [var, val] : *out)
					values[tau::get(var).to_str()] =
						tau::get(val).to_str();
		}
		// made at step 1, the update's fixed step 3 is step 4
		CHECK(values["o1[4]:bv[8]"] == "{ 7 }:bv[8]");
	}

	TEST_CASE("an update giving a running stream another type is refused"
		* doctest::skip(!ltlsynt_available()))
	{
		io_context<node_t> ctx;
		auto nso = get_nso_rr<node_t>(ctx,
			tau::get("always F (o1[t]:bv[8] = 0).").value_or(nullptr));
		REQUIRE(nso.has_value());
		auto made = interpreter<node_t>::make_interpreter(
			nso.value().main->get(), ctx);
		REQUIRE(made.has_value());
		auto& i = made.value();
		REQUIRE(i.plays_data_game());
		REQUIRE(i.step().has_value());
		auto psi = api<node_t>::get_formula("o1[3]:sbf = 1");
		REQUIRE(psi.has_value());
		auto accepted = i.update(psi.value());
		REQUIRE(accepted.has_value());
		CHECK_FALSE(accepted.value());
		CHECK(i.step().has_value());
	}

	TEST_CASE("codegen refuses a strategy edge whose guard does not parse"
		* doctest::skip(!ltlsynt_available()))
	{
		auto fm = api<node_t>::get_formula("G(o81[t]:qlt > {1/2}:qlt)");
		REQUIRE(fm.has_value());
		auto solved = solve_ltl_aba<node_t>(fm.value());
		REQUIRE(solved.has_value());
		REQUIRE(solved.value().has_value());
		auto sol = *solved.value();
		REQUIRE(sol.aut.num_states > 0);
		REQUIRE(!sol.aut.edges[0].empty());
		sol.aut.edges[0][0].guard_label = "0 &";
		auto d = build_program_desc<node_t>(sol, "garbled_guard");
		CHECK_FALSE(d.has_value());
	}

	TEST_CASE("preferences keep a realizable CTL* strengthening"
		* doctest::skip(!ltlsynt_available()))
	{
		auto both = api<node_t>::realizable(
			std::string("A (G F (o91[t] = 1)) && G (o92[t] = 0)"));
		REQUIRE(both.has_value());
		REQUIRE(both.value());
		auto spec = api<node_t>::get_formula("A (G F (o91[t] = 1))");
		REQUIRE(spec.has_value());
		preference_order po;
		po.entries.push_back({"o92", "0"});
		auto out = apply_preferences<node_t>(spec.value(), po);
		REQUIRE(out.has_value());
		CHECK(out.value() != spec.value());
	}
}

TEST_SUITE("LTL(ABA) open points: sound abstraction") {

	// a stream named like an input is the environment's even before its
	// direction is resolved: the E witness gets a direction output for it
	TEST_CASE("an unresolved input stream gets a direction output") {
		tref fm = parse_wff_or_fail("always E (F (i43[t]:bv[1] = 1))");
		REQUIRE(fm != nullptr);
		auto red = reduce_ctl_star_to_ltl<node_t>(fm);
		REQUIRE(red.has_value());
		CHECK(std::ranges::any_of(red.value().witnesses,
			[](const std::string& w) {
				return w.find("_d_i43") != std::string::npos; }));
	}

	// Realizable: o101[1] = i101[0] meets the right-hand side at step 1. With
	// no data game, the refined abstraction has no strategy and the
	// answer is settled on the observed abstraction, whose input twin
	// stands for the past-reading input atom i101[t-1] = 1.
	// a U (b || c || d), spelled as (a U b) || (a U c) || (a U d) so that
	// each comparison is a proposition of its own
	const char* past_input_until =
		"((o101[t]:bv[1] = 0) until (i101[t-1]:bv[1] = 1)) || "
		"((o101[t]:bv[1] = 0) until (i101[t]:bv[1] = 0)) || "
		"((o101[t]:bv[1] = 0) until (o101[t]:bv[1] = i101[t-1]:bv[1])).";

	// The call of the sound abstraction: the first one with more inputs
	// than the default abstraction's.
	size_t sound_call(const std::vector<std::string>& calls) {
		REQUIRE(!calls.empty());
		const auto base = ins_of(calls[0]);
		for (size_t k = 1; k < calls.size(); ++k)
			if (ins_of(calls[k]).size() > base.size()) return k;
		return calls.size();
	}

	// Every ltlsynt call after the sound one keeps its input twins.
	TEST_CASE("the sound abstraction keeps its input twins when it observes"
		* doctest::skip(!ltlsynt_available()))
	{
		path_stubs stubs({{"ltlsynt", logging_no_data_game_ltlsynt}});
		tref fm = spec_main(past_input_until);
		REQUIRE(fm != nullptr);
		auto r = is_ltl_aba_realizable<node_t>(fm, 0, false);
		auto calls = read_lines(stubs.file("log"));
		const size_t k = sound_call(calls);
		REQUIRE(k < calls.size());
		const auto twins = ins_of(calls[k]);
		for (size_t j = k + 1; j < calls.size(); ++j) {
			CAPTURE(calls[j]);
			const auto ins = ins_of(calls[j]);
			CHECK(std::includes(ins.begin(), ins.end(),
				twins.begin(), twins.end()));
		}
		if (r.has_value()) CHECK(r.value());
	}

	// The sound abstraction's solution is an observed one, so its first
	// refinement adds observations.
	TEST_CASE("the sound abstraction's first refinement adds observations"
		* doctest::skip(!ltlsynt_available()))
	{
		path_stubs stubs({{"ltlsynt", logging_no_data_game_ltlsynt}});
		tref fm = spec_main(past_input_until);
		REQUIRE(fm != nullptr);
		(void) is_ltl_aba_realizable<node_t>(fm, 0, false);
		auto calls = read_lines(stubs.file("log"));
		const size_t k = sound_call(calls);
		REQUIRE(k < calls.size());
		if (k + 1 < calls.size()) {
			CAPTURE(calls[k]);
			CAPTURE(calls[k + 1]);
			CHECK(ins_of(calls[k + 1]).size() > ins_of(calls[k]).size());
		}
	}
}

TEST_SUITE("LTL(ABA) open points: initial memory") {

	// The default path plays the steps before 0 with values of its own, and
	// so does the data game the deprecated ltl-alg D asks first. On a step-0
	// read of o[t-1] the two must agree, and a realizable verdict must be
	// one run can execute. Every statement of a decided formula starts at
	// step 0, and a read of o[t-1] at step 0 reads a missing sample: where
	// the value it gets there can change the truth of the statement (G B or
	// F B with B reading o[t-1]), both paths refuse the formula, naming the
	// read; G F B does not depend on it and is decided.
	TEST_CASE("ltl-alg D and the default path agree on a first step "
		"reading the past" * doctest::skip(!ltlsynt_available()))
	{
		struct { const char* text; bool refused; } cases[] = {
			{ "G (o111[t-1]:qlt = {1}:qlt) && F (o111[t]:qlt > {0}:qlt)",
				true },
			{ "G F (o112[t-1]:qlt = {1}:qlt && o112[t]:qlt > {0}:qlt)",
				false },
			{ "F (o113[t-1]:qlt = {1}:qlt)", true },
			{ "G (o114[t-1]:qlt = {1}:qlt || o114[t]:qlt = {5}:qlt) && "
				"F (o114[t]:qlt < {0}:qlt)", true },
		};
		for (const auto& c : cases) {
			const std::string s = c.text;
			CAPTURE(s);
			std::map<std::string, std::optional<bool>> verdict;
			std::string refusal;
			for (const char* alg : {"", "D"}) {
				ltl_alg_scope scope(alg);
				auto r = api<node_t>::realizable(s);
				verdict[alg] = r.has_value()
					? std::optional<bool>(r.value()) : std::nullopt;
				if (!r.has_value() && std::string(alg).empty()) {
					std::ostringstream msg;
					r.report().print(msg);
					refusal = msg.str();
				}
			}
			if (c.refused) {
				INFO(refusal);
				CHECK_FALSE(verdict[""].has_value());
				CHECK_FALSE(verdict["D"].has_value());
				CHECK(refusal.find("before step 0") != std::string::npos);
				continue;
			}
			REQUIRE(verdict[""].has_value());
			CHECK(verdict["D"] == verdict[""]);
			io_context<node_t> ctx;
			auto nso = get_nso_rr<node_t>(ctx,
				tau::get(s + ".").value_or(nullptr));
			REQUIRE(nso.has_value());
			auto i = interpreter<node_t>::make_interpreter(
				nso.value().main->get(), ctx);
			CHECK(i.has_value() == *verdict[""]);
			if (i.has_value()) CHECK(i.value().step().has_value());
		}
	}
}



TEST_SUITE("LTL(ABA) open points: mixed algebras") {

	TEST_CASE("a quantifier prefix over two algebras is decided") {
		tref sat = spec_main("ex x:sbf ex y:tau "
			"((x = 0 || y = 0) && (x != 0 || y != 0)).");
		tref unsat = spec_main("ex x:sbf ex y:qlt (x != 0 && "
			"y > {0}:qlt && (x = 0 || y < {0}:qlt)).");
		REQUIRE(sat != nullptr);
		REQUIRE(unsat != nullptr);
		auto r1 = normalizer<node_t>(sat);
		auto r2 = normalizer<node_t>(unsat);
		REQUIRE(r1.has_value());
		REQUIRE(r2.has_value());
		CHECK(tau::get(r1.value()).equals_T());
		CHECK(tau::get(r2.value()).equals_F());
	}

	// o2 takes a class code, so the game on codes keeps the code of o3.
	TEST_CASE("an uncodable stream leaves the other streams their codes"
		* doctest::skip(!ltlsynt_available()))
	{
		// o2 is read against the sbf constant X, which no code stands for
		tref fm = spec_main("G (F (o3[t]:bv[1] != o3[t-1]:bv[1])) && "
			"G (F (o2[t]:sbf = {X}:sbf)).");
		REQUIRE(fm != nullptr);
		ltl_aba_solution<node_t> partial;
		auto m = solve_ltl_aba<node_t>(fm, &partial);
		REQUIRE(m.has_value());
		const ltl_aba_solution<node_t> s = m.value() ? *m.value() : partial;
		REQUIRE_FALSE(s.game_skeleton.empty());
		auto on_formulas = solve_data_game<node_t>(s.game_skeleton, s.atoms,
			s.input_props, s.output_props, true);
		auto on_codes = solve_data_game<node_t>(s.game_skeleton, s.atoms,
			s.input_props, s.output_props, false);
		REQUIRE(on_formulas.has_value());
		REQUIRE(on_codes.has_value());
		CHECK(on_formulas.value() == data_game_verdict::realizable);
		CHECK(on_codes.value() == data_game_verdict::realizable);
	}

	// The environment keeps i2 = X, which forces o3 = 1 at every step: the
	// game on codes reads i2 through the class of its value.
	TEST_CASE("an input of a class code is read through its class"
		* doctest::skip(!ltlsynt_available()))
	{
		tref fm = spec_main("G (F (o3[t]:bv[1] != o3[t-1]:bv[1])) && "
			"G (i2[t]:sbf = {X}:sbf -> o3[t]:bv[1] = 1).");
		REQUIRE(fm != nullptr);
		ltl_aba_solution<node_t> partial;
		auto m = solve_ltl_aba<node_t>(fm, &partial);
		REQUIRE(m.has_value());
		const ltl_aba_solution<node_t> s = m.value() ? *m.value() : partial;
		REQUIRE_FALSE(s.game_skeleton.empty());
		auto on_codes = solve_data_game<node_t>(s.game_skeleton, s.atoms,
			s.input_props, s.output_props, false);
		REQUIRE(on_codes.has_value());
		CHECK(on_codes.value() == data_game_verdict::unrealizable);
	}

	// A won game on class codes plays them: the strategy is on codes and
	// its Mealy view reads o2 through the formula of a class.
	TEST_CASE("a strategy on class codes has a Mealy view"
		* doctest::skip(!ltlsynt_available()))
	{
		tref fm = spec_main("G (F (o3[t]:bv[1] != o3[t-1]:bv[1])) && "
			"G (F (o2[t]:sbf = {X}:sbf)).");
		REQUIRE(fm != nullptr);
		ltl_aba_solution<node_t> partial;
		auto m = solve_ltl_aba<node_t>(fm, &partial);
		REQUIRE(m.has_value());
		const ltl_aba_solution<node_t> s = m.value() ? *m.value() : partial;
		std::shared_ptr<data_game_strategy<node_t>> st;
		auto on_codes = solve_data_game<node_t>(s.game_skeleton, s.atoms,
			s.input_props, s.output_props, false, &st);
		REQUIRE(on_codes.has_value());
		REQUIRE(on_codes.value() == data_game_verdict::realizable);
		REQUIRE(std::dynamic_pointer_cast<code_strategy<node_t>>(st)
			!= nullptr);
		REQUIRE(st->view != nullptr);
		bool o2 = false;
		for (const auto& [a, _] : st->view->atoms)
			o2 = o2 || tau::get(a).to_str().find("o2[t]")
				!= std::string::npos;
		CHECK(o2);
	}
}

TEST_SUITE("LTL(ABA) open points: qlt data game and arena") {

	// The default path decides these: a constant output above 0 wins each,
	// a formula over one data subformula under `subformulas` included,
	// where the two copies of i1 > 0 are one leaf.
	TEST_CASE("a qlt formula a constant output wins is realizable"
		* doctest::skip(!ltlsynt_available()))
	{
		auto r = op_realizable(
			"G (i1[t]:qlt > {0}:qlt -> o1[t]:qlt > {0}:qlt).");
		INFO(report_text(r.report()));
		REQUIRE(r.has_value());
		CHECK(r.value());
		propositions_scope route("subformulas");
		for (const char* body : {
			"i1[t]:qlt > {0}:qlt || o1[t]:qlt > {0}:qlt",
			"!(i1[t]:qlt > {0}:qlt && o1[t]:qlt < {0}:qlt)",
			"i1[t]:qlt > {0}:qlt <-> (i1[t]:qlt > {0}:qlt && "
				"o1[t]:qlt > {0}:qlt)",
			"i1[t]:qlt > {0}:qlt ^^ (!(i1[t]:qlt > {0}:qlt) && "
				"o1[t]:qlt > {0}:qlt)",
			"o1[t]:qlt > {0}:qlt <- i1[t]:qlt > {0}:qlt",
			"i1[t]:qlt > {0}:qlt ? o1[t]:qlt > {0}:qlt : "
				"!(o1[t]:qlt < {0}:qlt)",
			// o1 has to follow i1: no constant wins, a strategy does
			"i1[t]:qlt > {0}:qlt <-> o1[t]:qlt > {0}:qlt" })
		{
			const std::string spec = "G (" + std::string(body) + ").";
			INFO(spec);
			auto rb = op_realizable(spec.c_str());
			INFO(report_text(rb.report()));
			REQUIRE(rb.has_value());
			CHECK(rb.value());
		}
	}

	TEST_CASE("a refused step of a strategy with no skeleton is undecided "
		"without a synthesis call")
	{
		tref gt = parse_wff_or_fail("o1[t]:qlt > {0}:qlt");
		tref lt = parse_wff_or_fail("o1[t]:qlt < {0}:qlt");
		REQUIRE(gt != nullptr);
		REQUIRE(lt != nullptr);
		ltl_aba_solution<node_t> sol;
		sol.atoms = { { gt, "d_0" }, { lt, "d_1" } };
		sol.output_props = { "d_0", "d_1" };
		auto aut = parse_hoa("HOA: v1\nStates: 1\nStart: 0\n"
			"AP: 2 \"d_0\" \"d_1\"\nacc-name: all\nAcceptance: 0 t\n"
			"--BODY--\nState: 0\n[0&1] 0\n--END--\n");
		REQUIRE(aut.has_value());
		sol.aut = aut.value();
		path_stubs stubs({{"ltlsynt", "#!/bin/sh\necho call >> @DIR@/log\n"
			"exit 2\n"}});
		auto r = refine_ltl_aba_solution<node_t>(sol, false);
		const std::string text = report_text(r.report());
		INFO(text);
		CHECK_FALSE(r.has_value());
		CHECK(text.find("keeps no skeleton") != std::string::npos);
		CHECK(count_lines(stubs.file("log")) == 0u);
	}

	// The trace line of an attempt the refinement leaves open is printed
	// as it ends, before a later route (the data game played again, another
	// part of a conjunction) may decide the formula, and a printed line
	// cannot be taken back: it names a candidate set aside, never UNKNOWN.
	// The attempt itself stays undecided, its UNKNOWN in the report.
	TEST_CASE("an undecided refinement prints a candidate set aside, not "
		"UNKNOWN")
	{
		tref gt = parse_wff_or_fail("o1[t]:qlt > {0}:qlt");
		tref lt = parse_wff_or_fail("o1[t]:qlt < {0}:qlt");
		REQUIRE(gt != nullptr);
		REQUIRE(lt != nullptr);
		ltl_aba_solution<node_t> sol;
		sol.atoms = { { gt, "d_0" }, { lt, "d_1" } };
		sol.output_props = { "d_0", "d_1" };
		auto aut = parse_hoa("HOA: v1\nStates: 1\nStart: 0\n"
			"AP: 2 \"d_0\" \"d_1\"\nacc-name: all\nAcceptance: 0 t\n"
			"--BODY--\nState: 0\n[0&1] 0\n--END--\n");
		REQUIRE(aut.has_value());
		sol.aut = aut.value();
		path_stubs stubs({{"ltlsynt", "#!/bin/sh\necho call >> @DIR@/log\n"
			"exit 2\n"}});
		// info lines go to std::cout: held at info, they alone are kept
		struct info_capture {
			boost::log::trivial::severity_level level = logging::level();
			std::ostringstream oss;
			std::streambuf* saved = std::cout.rdbuf(oss.rdbuf());
			info_capture() { logging::info(); }
			~info_capture() {
				std::cout.rdbuf(saved);
				logging::set_filter(level);
			}
		};
		std::string printed;
		auto r = [&] {
			info_capture out;
			auto v = refine_ltl_aba_solution<node_t>(sol, true);
			printed = out.oss.str();
			return v;
		}();
		const std::string text = report_text(r.report());
		INFO(printed);
		INFO(text);
		CHECK(printed.find("UNKNOWN") == std::string::npos);
		CHECK(printed.find("[ltl_aba] candidate set aside: the strategy "
			"takes a step the data refuses") != std::string::npos);
		// the answer is unchanged: no verdict, its UNKNOWN in the report
		CHECK_FALSE(r.has_value());
		CHECK(text.find("UNKNOWN: the strategy takes a step the data "
			"refuses") != std::string::npos);
		CHECK(count_lines(stubs.file("log")) == 0u);
	}

	TEST_CASE("a game in which env and sys do not alternate builds no "
		"arena, and the error names the move")
	{
		auto game = [](size_t sys_next) {
			alg_d::synth_game g;
			g.num_states = 2;
			g.init = 0;
			g.player = { 0, 1 };
			g.aps = { "p0" };
			g.controllable = { false };
			g.state_color = { -1, -1 };
			g.state_priority = { 1, 1 };
			g.trans = { { { "t", 1, -1 } }, { { "t", sys_next, -1 } } };
			g.edge_priority = { { -1 }, { -1 } };
			g.acc_known = true;
			return g;
		};
		data_arena<node_t> a;
		CHECK(build_data_arena<node_t>(a, game(0), {}).has_value());
		data_arena<node_t> b;
		auto r = build_data_arena<node_t>(b, game(1), {});
		const std::string text = report_text(r.report());
		INFO(text);
		CHECK_FALSE(r.has_value());
		CHECK(report_has_code(r.report(), code::internal_error));
		CHECK(text.find("env and sys do not alternate: the move from sys "
			"vertex 1 to vertex 1") != std::string::npos);
	}

	// Each invariant of ltlsynt's games is named by its own error.
	TEST_CASE("a game that breaks another invariant names it") {
		auto base = [] {
			alg_d::synth_game g;
			g.num_states = 2;
			g.init = 0;
			g.player = { 0, 1 };
			g.aps = { "p0" };
			g.controllable = { false };
			g.state_color = { -1, -1 };
			g.state_priority = { 1, 1 };
			g.trans = { { { "t", 1, -1 } }, { { "t", 0, -1 } } };
			g.edge_priority = { { -1 }, { -1 } };
			g.acc_known = true;
			return g;
		};
		auto text_of = [&](const alg_d::synth_game& g) {
			data_arena<node_t> a;
			auto r = build_data_arena<node_t>(a, g, {});
			CHECK_FALSE(r.has_value());
			CHECK(report_has_code(r.report(), code::internal_error));
			return report_text(r.report());
		};
		auto g = base();
		g.acc_known = false;
		CHECK(text_of(g).find("its acceptance is not a parity condition")
			!= std::string::npos);
		g = base();
		g.multi_colored = true;
		CHECK(text_of(g).find("for any order of its colours")
			!= std::string::npos);
		g = base();
		g.init = 1;
		CHECK(text_of(g).find("its initial vertex 1 is not an environment "
			"vertex") != std::string::npos);
		g = base();
		g.trans[0][0] = { "t", 5, -1 };
		CHECK(text_of(g).find("the move from env vertex 0 to vertex 5 "
			"leads to no vertex") != std::string::npos);
		g = base();
		g.trans[0][0] = { "0 &", 1, -1 };
		CHECK(text_of(g).find("the move from env vertex 0 to vertex 1 has "
			"a label that cannot be read") != std::string::npos);
		g = base();
		g.trans[0][0] = { "0", 1, -1 };
		g.controllable = { true };
		CHECK(text_of(g).find("which the sys player owns")
			!= std::string::npos);
	}

	// ltlsynt prints, for every construction, a game in which the
	// environment moves to an environment vertex: no arena is read, and the
	// game is not left undecided but fails with the invariant named.
	TEST_CASE("a data game no construction gives an arena for is an "
		"internal error, not undecided")
	{
		path_stubs stubs({{"ltlsynt", "#!/bin/sh\ncat <<'EOF'\n"
			"HOA: v1\nStates: 2\nStart: 0\nAP: 2 \"p0\" \"p1\"\n"
			"acc-name: all\nAcceptance: 0 t\n"
			"spot-state-player: 0 0\ncontrollable-AP: 0\n"
			"--BODY--\nState: 0\n[t] 1\nState: 1\n[t] 0\n--END--\n"
			"EOF\n"}});
		auto r = solve_data_game<node_t>("G(F(p0))", {}, { "p1" },
			{ "p0" }, true);
		const std::string text = report_text(r.report());
		INFO(text);
		CHECK_FALSE(r.has_value());
		CHECK(report_has_code(r.report(), code::internal_error));
		CHECK(text.find("env and sys do not alternate: the move from env "
			"vertex 0 to vertex 1") != std::string::npos);
		CHECK(text.find("UNKNOWN") == std::string::npos);
		// the callers that can decide without the data game (the
		// constants condition falls back on the abstraction) read it as
		// the old undecided result; any other error is not that
		CHECK(data_game_gave_no_arena(r.report()));
		result<int> other;
		other.error(code::internal_error, "another internal error");
		CHECK_FALSE(data_game_gave_no_arena(other.report()));
		result<int> missing;
		missing.error(code::not_found, "ltlsynt is missing");
		CHECK_FALSE(data_game_gave_no_arena(missing.report()));
		CHECK_FALSE(data_game_gave_no_arena(report{}));
	}

	// A label is read whole, however many cubes it has. The environment
	// splits on the parity of 11 inputs, so that each of its labels is a
	// sum of 1024 products as ltlsynt prints it; the arena is built, with
	// both labels and the edge to the sink.
	TEST_CASE("a game whose labels have more than 512 cubes builds an arena")
	{
		std::string odd, even;
		for (size_t bits = 0; bits < (size_t{ 1 } << 11); ++bits) {
			std::string cube;
			bool parity = false;
			for (size_t ap = 0; ap < 11; ++ap) {
				const bool on = (bits >> ap) & 1;
				parity = parity != on;
				cube += (ap ? "&" : "") + std::string(on ? "" : "!")
					+ std::to_string(ap);
			}
			std::string& label = parity ? odd : even;
			label += (label.empty() ? "" : " | ") + cube;
		}
		alg_d::synth_game g;
		g.num_states = 3;
		g.init = 0;
		g.player = { 0, 1, 1 };
		for (size_t ap = 0; ap <= 11; ++ap)
			g.aps.push_back("p" + std::to_string(ap));
		g.controllable = std::vector<bool>(11, false);
		g.controllable.push_back(true);
		g.state_color = { -1, -1, -1 };
		g.state_priority = { 1, 1, 1 };
		g.trans = { { { odd, 1, -1 }, { even, 2, -1 } },
			{ { "11", 0, -1 } }, { { "!11", 0, -1 } } };
		g.edge_priority = { { -1, -1 }, { -1 }, { -1 } };
		g.acc_known = true;
		data_arena<node_t> a;
		REQUIRE(build_data_arena<node_t>(a, g, {}).has_value());
		CHECK(a.v[0].edges.size() == 3);
	}

	// sd names a parity condition of two colours Rabin 1 (for F G p0): the
	// arena is read, the rejecting colour above the accepting one
	TEST_CASE("a game whose parity condition is named Rabin 1 builds an "
		"arena")
	{
		auto g = alg_d::parse_synth_game_hoa("HOA: v1\nStates: 2\n"
			"Start: 0\nAP: 1 \"p0\"\nacc-name: Rabin 1\n"
			"Acceptance: 2 Fin(0) & Inf(1)\nspot-state-player: 0 1\n"
			"controllable-AP: 0\n--BODY--\nState: 0\n[t] 1\nState: 1\n"
			"[0] 0 {0}\n[!0] 0 {1}\n--END--\n");
		REQUIRE(g.has_value());
		data_arena<node_t> a;
		REQUIRE(build_data_arena<node_t>(a, g.value(), {}).has_value());
		int rejecting = -1, accepting = -1;
		for (const auto& v : a.v)
			if (v.priority > 1)
				(v.priority % 2 ? accepting : rejecting) = v.priority;
		CHECK(rejecting > accepting);
		CHECK(accepting % 2 == 1);
	}

	// The pipeline reads every fixed step through a stream of its own
	// before the game; an atom that still reads one is a gap of the
	// pipeline, an internal error.
	TEST_CASE("an atom at a fixed step is an internal error of the data "
		"game")
	{
		auto atom = api<node_t>::get_formula("o1[0]:bv[1] = 1");
		REQUIRE(atom.has_value());
		const std::vector<std::pair<tref, std::string>> atoms{
			{ atom.value(), "p0" } };
		auto r = solve_data_game<node_t>("G(F(p0))", atoms, {}, { "p0" },
			true);
		CHECK_FALSE(r.has_value());
		CHECK(report_has_code(r.report(), code::internal_error));
	}
}

TEST_SUITE("LTL(ABA) open points: feasibility helpers") {

	// !>=, !> and !<= are the strict, non-strict and strict orders they
	// negate, so o31 < o32 <= o33 < o31 closes a strict cycle.
	TEST_CASE("the order check reads negated comparisons as written") {
		use_hooks_guard<node_t> hooks_off(false);
		tref cycle = parse_wff_or_fail("o31[t]:qlt !>= o32[t]:qlt && "
			"o32[t]:qlt !> o33[t]:qlt && o31[t]:qlt !<= o33[t]:qlt");
		tref chain = parse_wff_or_fail("o31[t]:qlt !>= o32[t]:qlt && "
			"o32[t]:qlt !> o33[t]:qlt");
		REQUIRE(cycle != nullptr);
		REQUIRE(chain != nullptr);
		CHECK(qlt_order_conj_unsat<node_t>(cycle));
		CHECK_FALSE(qlt_order_conj_unsat<node_t>(chain));
	}

	TEST_CASE("a conjunction over two algebras is checked per algebra") {
		tref above = parse_wff_or_fail("o34[t]:qlt > {0}:qlt");
		tref below = parse_wff_or_fail("o34[t]:qlt < {0}:qlt");
		tref nonzero = parse_wff_or_fail("o35[t]:sbf != 0");
		REQUIRE(above != nullptr);
		REQUIRE(below != nullptr);
		REQUIRE(nonzero != nullptr);
		auto both = guard_conj_feasible<node_t>(trefs{ above, nonzero },
			false);
		REQUIRE(both.has_value());
		CHECK(both.value());
		auto clash = guard_conj_feasible<node_t>(
			trefs{ above, nonzero, below }, false);
		REQUIRE(clash.has_value());
		CHECK_FALSE(clash.value());
	}

	// the order check proves the transitivity cycle infeasible for every
	// input, before the quantified question reaches a solver
	TEST_CASE("the synthesis check catches a joint order contradiction") {
		use_hooks_guard<node_t> hooks_off(false);
		tref cycle = parse_wff_or_fail("o41[t]:qlt !>= o42[t]:qlt && "
			"o42[t]:qlt !> i41[t]:qlt && o41[t]:qlt !<= i41[t]:qlt");
		REQUIRE(cycle != nullptr);
		REQUIRE(qlt_order_conj_unsat<node_t>(cycle));
		auto feasible = aba_synthesis_feasibility<node_t>(cycle);
		REQUIRE(feasible.has_value());
		REQUIRE(feasible.value().has_value());
		CHECK_FALSE(*feasible.value());
	}

	TEST_CASE("the plain closure binds each stream instance once") {
		tref fm = parse_wff_or_fail("o37[t-1]:qlt > i37[t-1]:qlt && "
			"o37[t-1]:qlt < {5}:qlt");
		tref fixed = parse_wff_or_fail("o37[2]:qlt > {5}:qlt");
		REQUIRE(fm != nullptr);
		REQUIRE(fixed != nullptr);
		data_quantifier<node_t> dq;
		tref q = dq.before_start(fm, true);
		REQUIRE(q != nullptr);
		CHECK(tau::get(q).select_all(is<node_t, tau::wff_ex>).size() == 1);
		CHECK(tau::get(q).select_all(is<node_t, tau::wff_all>).size() == 1);
		// a stream read at a fixed step has no play before step 0
		CHECK(dq.before_start(fixed, true) == nullptr);
	}
}

namespace {

// The bit formula of an atom parsed as written, with no hook rewriting its
// comparison or its terms.
result<std::string> raw_bit_atom(const char* s) {
	use_hooks_guard<node_t> hooks_off(false);
	tref atom = parse_wff_or_fail(s);
	REQUIRE(atom != nullptr);
	aiger_detail::bits b;
	return aiger_detail::bit_atom<node_t>(atom, b);
}

} // namespace

TEST_SUITE("LTL(ABA) open points: AIGER bit formulas") {

	TEST_CASE("a parenthesized term and the constant 1 become bits") {
		auto r = raw_bit_atom("(o36[t]:bv[1]) <= {1}:bv[1]");
		INFO(report_text(r.report()));
		REQUIRE(r.has_value());
		CHECK(r.value() == "(!\"o36\" | 1)");
	}

	// the printed constant carries its type, bv[1], so its value is
	// decided, not read off the digits of the text
	TEST_CASE("the constant 0 becomes the bit 0") {
		auto r = raw_bit_atom("o36[t]:bv[1] = {0}:bv[1]");
		INFO(report_text(r.report()));
		REQUIRE(r.has_value());
		CHECK(r.value() == "(\"o36\" <-> 0)");
	}

	TEST_CASE("the order comparisons of bits as written") {
		auto gt = raw_bit_atom("o36[t]:bv[1] > i36[t]:bv[1]");
		auto gteq = raw_bit_atom("o36[t]:bv[1] >= i36[t]:bv[1]");
		auto nlteq = raw_bit_atom("o36[t]:bv[1] !<= i36[t]:bv[1]");
		REQUIRE(gt.has_value());
		REQUIRE(gteq.has_value());
		REQUIRE(nlteq.has_value());
		CHECK(gt.value() == "(\"o36\" & !\"i36\")");
		CHECK(gteq.value() == "(\"o36\" | !\"i36\")");
		CHECK(nlteq.value() == "(\"o36\" & !\"i36\")");
	}

	TEST_CASE("an interval of bits is refused") {
		auto r = raw_bit_atom("{0}:bv[1] <= o36[t]:bv[1] <= i36[t]:bv[1]");
		const std::string text = report_text(r.report());
		INFO(text);
		CHECK_FALSE(r.has_value());
		CHECK(text.find("the AIGER export takes comparisons of bits only")
			!= std::string::npos);
	}

	// ltlsynt lowercases the names of its --ins and --outs lists: a stream
	// whose name holds an uppercase letter is a proposition of Tau's own,
	// numbered as the bits meet such names
	TEST_CASE("a stream named with an uppercase letter is a proposition of "
		"Tau's own")
	{
		auto r = raw_bit_atom("oRead[t]:bv[1] > iWrite[t]:bv[1]");
		INFO(report_text(r.report()));
		REQUIRE(r.has_value());
		CHECK(r.value() == "(\"_u0\" & !\"_u1\")");
	}
}

#endif // !_WIN32 && !__EMSCRIPTEN__

// The time limit of the command bounds every step of a data game, not only
// the attractor: a region check past the deadline ends the command.
TEST_SUITE("data game deadline") {
	TEST_CASE("past the time limit a region check ends the command") {
		auto f = api<node_t>::get_formula("o1[t]:sbf = 0 && i1[t]:sbf = 0");
		REQUIRE(f.has_value());
		data_arena<node_t> arena;
		formula_regions<node_t> regions(arena);
		limit_kind reached = limit_kind::none;
		{
			limits_scope command;
			limits().deadline = std::chrono::steady_clock::now()
				- std::chrono::seconds(1);
			try { (void) regions.empty(f.value()); }
			catch (const limit_reached& e) { reached = e.kind; }
		}
		CHECK(reached == limit_kind::time);
	}
}
