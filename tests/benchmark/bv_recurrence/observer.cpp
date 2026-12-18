// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "tau.h"
#include "tau_pack.h"
#include "boolean_algebras/bv/bv_observer.h"
#include <chrono>
#include <iostream>
#include <sstream>

using namespace idni::tau_lang;
using N = tau_pack::node_t;
using clock_type = std::chrono::steady_clock;
using fields = bv_recurrence::fields;

static auto elapsed(clock_type::time_point start) {
	return std::chrono::duration_cast<std::chrono::nanoseconds>(
		clock_type::now()-start).count();
}

// Read the same observable after a full state update.
static std::string project(const fields& state, const std::string& kind) {
	if (kind == "last") return state.at("o3");
	auto x = state.at("o1");
	if (kind == "first") return x;
	if (kind == "parity") {
		std::string y(x.size(), '0');
		y.front() += x.back() != state.at("o2").back();
		return y;
	}
	for (auto key : {"o2", "o3"}) {
		const auto& y = state.at(key);
		unsigned carry = 0;
		for (size_t j = x.size(); j-- > 0;) {
			carry += (x[j]-'0') + (y[j]-'0');
			x[j] = '0' + (carry & 1);
			carry >>= 1;
		}
		if (kind == "pair") break;
	}
	return x;
}

int main(int argc, char** argv) {
	if (argc != 3) return 2;
	const std::string mode = argv[1], kind = argv[2];
	if (mode != "full" && mode != "observe") return 2;
	if (kind != "first" && kind != "last" && kind != "pair"
		&& kind != "total" && kind != "parity") return 2;
	auto init = tau_init<N>();
	init.print_pending();
	std::string spec, line;
	if (!init.has_value() || !std::getline(std::cin, spec)) return 2;
	std::vector<fields> events;
	while (std::getline(std::cin, line)) {
		std::istringstream row(line);
		auto& input = events.emplace_back();
		for (std::string k, v; row >> k >> v;) input[k] = v;
	}
	std::vector<std::string> out;
	out.reserve(events.size()+1);
	auto start = clock_type::now();
	auto parsed = api<N>::get_spec_as_written(spec);
	parsed.print_pending();
	if (!parsed.has_value()) return 3;
	auto p = bv_recurrence::compile<N>(parsed.value());
	if (!p) return 4;
	auto common = elapsed(start);
	start = clock_type::now();
	size_t bits = 0;
	std::int64_t setup = 0;
	auto initial = p->initial();
	if (!initial.count("o1") || (kind != "first" && initial.size() != 3)) return 5;
	if (mode == "full") {
		bits = initial.size()*initial.begin()->second.size();
		setup = elapsed(start);
		start = clock_type::now();
		out.emplace_back(project(initial, kind));
		for (auto& input : events) {
			auto next = p->next(initial, input);
			if (!next) return 6;
			initial = std::move(*next);
			out.emplace_back(project(initial, kind));
		}
	} else {
		for (auto& [key, value] : initial) {
			value.assign(value.size(), '0');
			if (kind == "parity") value.front() += key != "o3";
			else if (kind == "first") value.back() += key == "o1";
			else if (kind == "last") value.back() += key == "o3";
			else value.back() += kind == "total" || key != "o3";
		}
		auto o = bv_observer::compile(*p, initial);
		if (!o) return 7;
		bits = o->state_bits();
		auto state = o->initial();
		setup = elapsed(start);
		start = clock_type::now();
		out.emplace_back(std::move(state.value));
		for (auto& input : events) {
			auto next = o->next(state.state, input);
			if (!next) return 6;
			state = std::move(*next);
			out.emplace_back(std::move(state.value));
		}
	}
	auto run = elapsed(start);
	std::cout << "times " << common << ' ' << setup << ' ' << run << ' ' << bits << '\n';
	for (auto& value : out) std::cout << "out " << value << '\n';
}
