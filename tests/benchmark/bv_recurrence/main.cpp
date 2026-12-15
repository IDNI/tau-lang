// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md
#include "tau.h"
#include "tau_pack.h"
#include "boolean_algebras/bv/bv_recurrence.h"
#include <chrono>
#include <iostream>
#include <sstream>
using namespace idni::tau_lang;
using N = tau_pack::node_t;
using A = api<N>;
using Clock = std::chrono::steady_clock;
using fields = std::map<std::string, std::string>;
static auto ns(Clock::time_point start) {
	return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count();
}
struct sink : serialized_constant_output_stream {
	std::shared_ptr<serialized_constant_output_stream> rebuild() override {
		return std::make_shared<sink>();
	}
	bool put(const std::string&) override { return true; }
};
int main(int argc, char** argv) {
	if (argc != 2 && argc != 3) return 2;
	std::string mode = argv[1], s;
	if (mode != "plan" && mode != "tau" && mode != "end") return 2;
	if ((mode == "end") != (argc == 3)) return 2;
	auto init = tau_init<N>();
	init.print_pending();
	if (!init.has_value() || !std::getline(std::cin, s)) return 2;
	std::vector<fields> events;
	for (std::string line; std::getline(std::cin, line);) {
		std::istringstream row(line);
		fields event;
		for (std::string k, v; row >> k >> v;) event[k] = v;
		events.push_back(std::move(event));
	}
	auto start = Clock::now();
	auto parsed = A::get_spec_as_written(s);
	auto parse = ns(start);
	parsed.print_pending();
	if (!parsed.has_value()) return 3;
	auto spec = parsed.value();
	std::vector<fields> out;
	long long prepare = 0, run = 0;
	start = Clock::now();
	if (mode == "tau") {
		interpreter_options opts;
		trefs stack{spec};
		while (!stack.empty()) {
			auto v = stack.back();
			stack.pop_back();
			auto& t = tree<N>::get(v);
			if (t.is(tree<N>::variable) && t.child_is(tree<N>::io_var)
				&& io_var_direction<N>(t.first()) == 2)
				opts.output_remaps[get_var_name<N>(v)] = std::make_shared<sink>();
			for (auto c : t.children()) stack.push_back(c);
		}
		auto interpreter = A::get_interpreter(spec, opts);
		prepare = ns(start);
		if (!interpreter.has_value()) return 4;
		start = Clock::now();
		for (size_t tick = 0; tick <= events.size(); ++tick) {
			std::map<stream_at, std::string> assigned;
			if (tick) for (auto& [k, v] : events[tick-1]) assigned[{k, tick}] = "#b" + v;
			auto result = A::step(interpreter.value(), std::move(assigned), false);
			if (!result.has_value()) return 6;
			auto& row = out.emplace_back();
			for (auto& [at, v] : result.value()) {
				if (at.time_point != tick) return 13;
				row[at.name] = v;
			}
		}
		run = ns(start);
	} else {
		auto p = bv_recurrence::compile<N>(spec);
		prepare = ns(start);
		if (!p) return 11;
		start = Clock::now();
		out.push_back(p->initial());
		if (mode == "end") {
			if (events.size() != 1) return 2;
			auto answer = p->advance(out.back(), events[0], std::stoull(argv[2]));
			if (!answer) return 12;
			out.push_back(std::move(*answer));
		} else for (auto& event : events) {
			auto answer = p->next(out.back(), event);
			if (!answer) return 12;
			out.push_back(std::move(*answer));
		}
		run = ns(start);
	}
	std::cout << "times " << parse << ' ' << prepare << ' ' << run << '\n';
	for (auto& row : out) {
		std::cout << "out";
		for (auto& [k, v] : row) std::cout << ' ' << k << '=' << v;
		std::cout << '\n';
	}
}
