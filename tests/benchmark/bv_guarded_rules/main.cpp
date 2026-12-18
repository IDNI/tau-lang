// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md
#include "tau.h"
#include "tau_pack.h"
#include "boolean_algebras/bv/bv_guarded_rules.h"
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
	if (argc < 3 || argc > 4) return 2;
	std::string mode = argv[1], op = argv[2], s;
	if (mode != "plan" && mode != "tau") return 2;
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
	interpreter_options opts;
	auto start = Clock::now();
	auto parsed = A::get_spec_as_written(s);
	auto parse = ns(start);
	parsed.print_pending();
	if (!parsed.has_value()) return 3;
	auto spec = parsed.value();
	std::vector<fields> out;
	std::vector<size_t> ids;
	long long prepare = 0, run = 0;
	start = Clock::now();
	if (mode == "plan") {
		auto p = bv_guarded_rules::compile<N>(spec);
		prepare = ns(start);
		if (!p) return 11;
		auto& conflict = p->disagreement();
		if (op == "real") ids.push_back(!conflict);
		else if (op == "core") {
			if (conflict) {
				ids = {conflict->first, conflict->second};
				std::cout << "witness";
				for (auto& [k, v] : conflict->inputs) std::cout << ' ' << k << '=' << v;
				std::cout << '\n';
			}
		} else if (op == "step") {
			start = Clock::now();
			for (auto& event : events) {
				auto answer = argc == 4 ? p->evaluate(event, argv[3])
					: p->evaluate(event);
				if (!answer) return 12;
				out.push_back(std::move(*answer));
			}
			run = ns(start);
		} else return 10;
	} else if (op == "step") {
		trefs stack{spec};
		while (!stack.empty()) {
			auto v = stack.back();
			stack.pop_back();
			auto& t = tree<N>::get(v);
			if (t.is(tree<N>::variable) && t.child_is(tree<N>::io_var) && io_var_direction<N>(t.first()) == 2)
				opts.output_remaps[get_var_name<N>(v)] = std::make_shared<sink>();
			for (auto c : t.children()) stack.push_back(c);
		}
		start = Clock::now();
		auto interpreter = A::get_interpreter(spec, opts);
		prepare = ns(start);
		if (!interpreter.has_value()) return 4;
		start = Clock::now();
		for (auto& e : events) {
			std::map<stream_at, std::string> assigned;
			for (auto& [k, v] : e) assigned[{k, out.size()}] = "#b" + v;
			auto result = A::step(interpreter.value(), std::move(assigned), false);
			if (!result.has_value()) return 6;
			auto& row = out.emplace_back();
			for (auto& [at, v] : result.value()) {
				if (at.time_point + 1 != out.size()) return 13;
				if (argc != 4 || at.name == argv[3]) row[at.name] = v;
			}
		}
		run = ns(start);
	} else if (op == "real") {
		auto result = A::realizable(spec);
		prepare = ns(start);
		if (!result.has_value()) return 7;
		ids.push_back(result.value());
	} else if (op == "core") {
		auto result = A::unsat_core(spec, true);
		prepare = ns(start);
		if (!result.has_value()) return 8;
		using T = tree<N>;
		using tt = T::traverser;
		trefs clauses;
		collect_core_conjuncts<N>(tt(spec) | T::main | T::wff | tt::ref, clauses);
		size_t i = 0;
		for (auto c : result.value()) {
			while (i < clauses.size() && T::get(clauses[i]).to_str() != T::get(c).to_str()) ++i;
			if (i == clauses.size()) return 9;
			ids.push_back(i++);
		}
	} else return 10;
	std::cout << "times " << parse << ' ' << prepare << ' ' << run << "\nanswer";
	for (auto i : ids) std::cout << ' ' << i;
	std::cout << '\n';
	for (auto& e : out) {
		for (auto& [k, v] : e) std::cout << k << '=' << v << ' ';
		std::cout << '\n';
	}
}
