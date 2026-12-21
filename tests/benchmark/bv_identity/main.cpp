// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "tau.h"
#include "tau_pack.h"
#include <chrono>
#include <iostream>
#include <string>

int main(int argc, char** argv) {
	using namespace idni::tau_lang;
	using clock_type = std::chrono::steady_clock;
	using node_type = tau_pack::node_t;
	if (argc != 2) return 2;
	const std::string mode = argv[1];
	if (mode != "off" && mode != "on") return 2;

	auto init = tau_init<node_type>();
	init.print_pending();
	if (!init.has_value() || bv_polynomial_identities) return 2;
	auto& repo = idni::options();
	auto flag = repo.set_text("bv-polynomial-identities", mode == "on" ? "true" : "false");
	flag.print_pending();
	auto budget = repo.set_text("bv-solve-timeout", "15");
	budget.print_pending();
	if (!flag.has_value() || !budget.has_value() || bv_solve_timeout != 15 ||
		bv_polynomial_identities != (mode == "on")) return 2;

	std::string source;
	if (!std::getline(std::cin, source)) return 2;
	const auto start = clock_type::now();
	auto result = api<node_type>::sat(source);
	const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(
		clock_type::now() - start);
	result.print_pending();
	const char* answer = result.has_value() ? (result.value() ? "sat" : "unsat") : "unanswered";
	std::cout << answer << ' ' << elapsed.count() << ' ' << bv_identity_decisions << '\n';
}
