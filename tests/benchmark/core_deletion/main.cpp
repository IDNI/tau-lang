// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "tau.h"
#include "tau_pack.h"
#include <chrono>
#include <iostream>
#include <string>

int main(int argc, char** argv) {
	using namespace idni::tau_lang;
	using node_type = tau_pack::node_t;
	using timer = std::chrono::steady_clock;
	if (argc != 3) return 2;
	const std::string mode = argv[1], kind = argv[2];
	if ((mode != "off" && mode != "on") || (kind != "sat" && kind != "real")) return 2;
	auto init = tau_init<node_type>();
	init.print_pending();
	if (!init.has_value()) return 2;
	auto& opts = idni::options();
	if (opts.find("core-batch-deletion")) {
		auto flag = opts.set_text("core-batch-deletion", mode == "on" ? "true" : "false");
		flag.print_pending();
		if (!flag.has_value()) return 2;
	} else if (mode != "off") return 2;

	std::string text;
	if (!std::getline(std::cin, text)) return 2;
	const auto start = timer::now();
	auto r = api<node_type>::unsat_core(text, kind == "real");
	const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(
		timer::now() - start).count();
	const auto& rep = r.report();
	long long checks = 0, volume = 0, warnings = 0;
	for (const auto& n : rep.nodes()) {
		if (n.tag == code::warning) ++warnings;
		if (n.tag != code::info_count) continue;
		if (rep.str(n.key) == "unsat_core checks") checks = n.value;
		if (rep.str(n.key) == "unsat_core check") volume += n.value;
	}
	r.print_pending();
	std::cout << "core " << elapsed << ' ' << checks << ' ' << volume
		<< ' ' << warnings << ' ' << (r.has_value() ? "ok" : "error") << '\n';
	if (r.has_value())
		for (const auto& s : r.value()) std::cout << s << '\n';
}
