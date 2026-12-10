// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Test stub standing in for Spot's ltlsynt: every synthesis call answers
// UNREALIZABLE at once, and every --print-game-hoa call outlasts any small
// time limit, so the data game is never built. With an input atom reading
// several steps, no check can then decide the spec within the limit. A
// program and not a script, so a Windows build starts it as ltlsynt.exe.

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>

// TAU_TEST_SPOT_OUTCOME makes the stub fail as an ltlsynt can, on every
// host: wrong_probe answers UNREALIZABLE to every call, the probes
// included; quiet_exit exits 2 and prints nothing; garbled answers
// REALIZABLE with a strategy whose state count is beyond any; all_give_up
// says on stderr that the construction needs more acceptance sets than
// Spot allows, and exits 2.
int main(int argc, char** argv) {
	const char* set = std::getenv("TAU_TEST_SPOT_OUTCOME");
	const std::string outcome = set ? set : "";
	if (outcome == "wrong_probe") {
		std::puts("UNREALIZABLE");
		return 1;
	}
	// The probes tau makes before it trusts an ltlsynt (ltlsynt_probes in
	// src/backends/spot/spot.tmpl.h; only they pass -f) get the answers of
	// a correct ltlsynt.
	if (argc > 1 && std::strcmp(argv[1], "-f") == 0) {
		bool moore = false, verify = false;
		for (int i = 2; i < argc; ++i) {
			if (std::strcmp(argv[i], "--semantics=Moore") == 0) moore = true;
			if (std::strcmp(argv[i], "--verify") == 0) verify = true;
		}
		if (moore) { std::puts("UNREALIZABLE"); return 1; }
		std::puts("REALIZABLE");
		if (verify) std::puts("/*Strategy was verified*/");
		return 0;
	}
	if (outcome == "quiet_exit") return 2;
	if (outcome == "garbled") {
		std::puts("REALIZABLE\nHOA: v1\nStates: 4294967297\nStart: 0\n"
			"AP: 1 \"p0\"\nacc-name: all\nAcceptance: 0 t\n--BODY--\n"
			"State: 0\n[t] 0\n--END--");
		return 0;
	}
	if (outcome == "all_give_up") {
		std::fputs("ltlsynt: Too many acceptance sets used.  "
			"The limit is 32.\n", stderr);
		return 2;
	}
	for (int i = 1; i < argc; ++i)
		if (std::strcmp(argv[i], "--print-game-hoa") == 0) {
			std::this_thread::sleep_for(std::chrono::seconds(60));
			return 0;
		}
	std::puts("UNREALIZABLE");
	return 1;
}
