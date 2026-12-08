// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Regression tests for suspected defects of the LTL(ABA) layer.
//
// Each case asserts the correct behaviour.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "ltl_aba.h"
#include "cpp_codegen.h"
#include "interpreter.h"
#include "preferences.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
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

// Scripts in a folder that is spot-bin for the lifetime of the object, so tau
// finds them first; the folder spot-bin named before goes first on PATH.
// `@REAL_x@` in a script is replaced by the path `x` had before, `@DIR@` by
// the directory.
struct path_stubs {
	std::string dir, saved_path, saved_spot_bin;
	explicit path_stubs(const std::map<std::string, std::string>& scripts) {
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

// Every ltlsynt call is logged, one line of arguments per call, to @DIR@/log.
const char* logging_ltlsynt =
	"#!/bin/sh\necho \"$*\" >> @DIR@/log\nexec @REAL_ltlsynt@ \"$@\"\n";

// ltlsynt that never gives a verdict.
const char* mute_ltlsynt = "#!/bin/sh\nexit 2\n";

// ltlsynt that answers UNREALIZABLE and prints no game, so no data game
// can decide.
const char* refuting_ltlsynt =
	"#!/bin/sh\n"
	"for a in \"$@\"; do [ \"$a\" = \"--print-game-hoa\" ] && exit 2; done\n"
	"echo UNREALIZABLE\nexit 1\n";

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

	TEST_CASE("guard DNF with cap 0 is unlimited") {
		const size_t saved = ltl_guard_max_cubes_param;
		api<node_t>::set_ltl_guard_max_cubes(0);
		auto conj = hoa_label::to_dnf("0 & 1");
		auto disj = hoa_label::to_dnf("0 | 1");
		auto neg  = hoa_label::to_dnf("!0");
		ltl_guard_max_cubes_param = saved;
		CHECK(conj.has_value());
		CHECK(disj.has_value());
		CHECK(neg.has_value());
	}

	TEST_CASE("HOA strategy with a state count beyond int is refused")
	{
		const size_t saved = ltl_hoa_max_states_param;
		api<node_t>::set_ltl_hoa_max_states(0);
		auto r = parse_hoa(
			"HOA: v1\nStates: 4294967297\nStart: 0\nAP: 0\n"
			"acc-name: all\nAcceptance: 0 t\n--BODY--\n"
			"State: 0\n[t] 0\n--END--\n");
		ltl_hoa_max_states_param = saved;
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

TEST_SUITE("LTL(ABA) open points: synthesis game reader") {

	// ltlsynt's default algorithm prints the game of `GF d_0 -> GF d_1`
	// with Streett acceptance `Fin(0) | Inf(1)`, a condition the reader
	// knows.
	TEST_CASE("the game of a Streett condition is read"
		* doctest::skip(!ltlsynt_available()))
	{
		auto g = call_ltlsynt_game("G F d_0 -> G F d_1", {},
			{"d_0", "d_1"});
		REQUIRE(g.has_value());
		const auto& G = g.value();
		CHECK(G.num_states > 0);
		INFO("acc_known=" << G.acc_known << " n_colors=" << G.n_colors);
		CHECK(G.acc_known);
	}

	// o14 <= 0 forever falsifies the premise; the conclusion's atoms can
	// never hold together.
	TEST_CASE("a spec won by never raising a premise is realizable"
		* doctest::skip(!ltlsynt_available()))
	{
		auto r = op_realizable("(G F (o14[t]:qlt > {0}:qlt)) -> "
			"(G F (o14[t]:qlt > {1}:qlt && o14[t]:qlt < {0}:qlt)).");
		REQUIRE(r.has_value());
		CHECK(r.value());
	}

	// The two output streams stay apart: o11 > 0 && o12 < 0 is not
	// Y > 0 && Y < 0.
	TEST_CASE("two output streams stay apart"
		* doctest::skip(!ltlsynt_available()))
	{
		for (const char* s : {
			"F (o10[t]:qlt > {0}:qlt && o12[t]:qlt < {0}:qlt).",
			"G F (o11[t]:qlt > {0}:qlt && o12[t]:qlt < {0}:qlt).",
		}) {
			const std::string text = s;
			CAPTURE(text);
			auto r = op_realizable(s);
			REQUIRE(r.has_value());
			CHECK(r.value());
		}
	}

	TEST_CASE("a contradiction on top is not realizable"
		* doctest::skip(!ltlsynt_available()))
	{
		auto r = op_realizable(
			"F (o13[t]:qlt = {top}:qlt) && G (o13[t]:qlt != {top}:qlt).");
		REQUIRE(r.has_value());
		CHECK_FALSE(r.value());
	}

	// Only colour 0 is ever seen, so Inf(1) fails; reading the condition as
	// plain Buchi would let the system win.
	TEST_CASE("a generalized Buchi game is not read as plain Buchi") {
		auto parsed = parse_synth_game_hoa(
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
		CHECK_FALSE(r.has_value());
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

TEST_SUITE("LTL(ABA) open points: budgets and memos") {

	TEST_CASE("the constant size budget is part of the options fingerprint")
	{
		const size_t saved = max_constant_size;
		const uint64_t before = api_detail::semantic_options_fingerprint<node_t>();
		api<node_t>::set_max_constant_size(saved + 17);
		const uint64_t after = api_detail::semantic_options_fingerprint<node_t>();
		api<node_t>::set_max_constant_size(saved);
		CHECK(before != after);
	}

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

	TEST_CASE("an undecided atom is feasible, not infeasible") {
		tref fm = spec_main("F ((fex x (x * o19[t]:bv[4])) = 1).");
		REQUIRE(fm != nullptr);
		auto atoms = extract_data_atoms<node_t>(fm);
		REQUIRE(atoms.size() == 1);
		tref atom = atoms[0].first;
		auto sat = is_non_temp_nso_satisfiable<node_t>(atom);
		REQUIRE_FALSE(sat.has_value());
		auto existential = aba_existential_feasible<node_t>(atom);
		REQUIRE(existential.has_value());
		CHECK(existential.value());
		// an edge is accepted only on a proven answer
		auto proven = aba_existential_proven_feasible<node_t>(atom);
		REQUIRE(proven.has_value());
		CHECK_FALSE(proven.value());
	}
}

TEST_SUITE("LTL(ABA) open points: consistency constraints") {

	TEST_CASE("a stream-free residue in the skeleton is refused") {
		tref fm = spec_main("F (o24[t]:qlt = {0}:qlt) && "
			"G (o24[t]:qlt = {0}:qlt || {c}:qlt > {0}:qlt).");
		REQUIRE(fm != nullptr);
		auto atoms = extract_data_atoms<node_t>(fm);
		auto skel = ltl_skeleton_with_testers<node_t>(fm, atoms);
		INFO("skeleton: " << (skel.has_value() ? skel.value().first : ""));
		CHECK_FALSE(skel.has_value());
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

	TEST_CASE("the counter route reports an undecided spec as unknown") {
		path_stubs stubs({{"ltlsynt", mute_ltlsynt}});
		io_context<node_t> ctx;
		auto nso = get_nso_rr<node_t>(ctx, tau::get("always o32[1] = 1 && "
			"o32[0] = 0 && o32[t] = o31[t-1] && o31[t-1] = 1.")
			.value_or(nullptr));
		REQUIRE(nso.has_value());
		auto i = interpreter<node_t>::make_interpreter(
			nso.value().main->get(), ctx);
		REQUIRE_FALSE(i.has_value());
		const std::string text = report_text(i.report());
		INFO(text);
		CHECK(text.find("Tau specification is unsat") == std::string::npos);
	}

	// Only the data game refutes: a skeleton that is unrealizable while no
	// data game decides is undecided.
	TEST_CASE("the counter route reports an undecided refutation as unknown") {
		path_stubs stubs({{"ltlsynt", refuting_ltlsynt}});
		io_context<node_t> ctx;
		auto nso = get_nso_rr<node_t>(ctx, tau::get("always o32[1] = 1 && "
			"o32[0] = 0 && o32[t] = o31[t-1] && o31[t-1] = 1.")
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
		// o43 is o41 two steps back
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
		tref out = apply_preferences<node_t>(spec.value(), po);
		CHECK(out != spec.value());
	}
}

TEST_SUITE("LTL(ABA) open points: inputs read in the past") {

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

	// Realizable: o101[1] = i101[0] meets the right-hand side at step 1.
	// a U (b || c || d), spelled as (a U b) || (a U c) || (a U d) so that
	// each comparison is a proposition of its own; the data game decides
	// it, with the past-reading input atom i101[t-1] = 1 among them.
	TEST_CASE("an until over a past input is decided by the data game"
		* doctest::skip(!ltlsynt_available()))
	{
		auto r = op_realizable(
			"((o101[t]:bv[1] = 0) until (i101[t-1]:bv[1] = 1)) || "
			"((o101[t]:bv[1] = 0) until (i101[t]:bv[1] = 0)) || "
			"((o101[t]:bv[1] = 0) until "
			"(o101[t]:bv[1] = i101[t-1]:bv[1])).");
		REQUIRE(r.has_value());
		CHECK(r.value());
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
		auto built = build_ltl_skeleton<node_t>(fm);
		REQUIRE(built.has_value());
		const auto& s = built.value();
		REQUIRE_FALSE(s.skeleton.empty());
		auto on_formulas = solve_data_game<node_t>(s.skeleton, s.atoms,
			s.input_props, s.output_props, true);
		auto on_codes = solve_data_game<node_t>(s.skeleton, s.atoms,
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
		auto built = build_ltl_skeleton<node_t>(fm);
		REQUIRE(built.has_value());
		const auto& s = built.value();
		REQUIRE_FALSE(s.skeleton.empty());
		auto on_codes = solve_data_game<node_t>(s.skeleton, s.atoms,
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
		auto built = build_ltl_skeleton<node_t>(fm);
		REQUIRE(built.has_value());
		const auto& s = built.value();
		std::shared_ptr<data_game_strategy<node_t>> st;
		auto on_codes = solve_data_game<node_t>(s.skeleton, s.atoms,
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

TEST_SUITE("LTL(ABA) open points: qlt fast path and data game arena") {

	TEST_CASE("a game in which env and sys do not alternate builds no "
		"arena")
	{
		auto game = [](size_t sys_next) {
			synth_game g;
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
		CHECK(build_data_arena<node_t>(a, game(0), {}));
		data_arena<node_t> b;
		CHECK_FALSE(build_data_arena<node_t>(b, game(1), {}));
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
}

#endif // !_WIN32 && !__EMSCRIPTEN__
