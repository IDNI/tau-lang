// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "tau.h"
#include "tau_pack.h"
#include "boolean_algebras/bv/bv_transition.h"
#include <bitset>
#include <charconv>
#include <chrono>
#include <iostream>
#include <sstream>
#include <string_view>

using namespace idni::tau_lang;
using N = tau_pack::node_t;
using A = api<N>;
using clock_type = std::chrono::steady_clock;
using word = bv_transition::word;
using words = bv_transition::words;

static auto ns(clock_type::time_point t) {
	return std::chrono::duration_cast<std::chrono::nanoseconds>(
		clock_type::now()-t).count();
}

struct sink : serialized_constant_output_stream {
	std::shared_ptr<serialized_constant_output_stream> rebuild() override {
		return std::make_shared<sink>();
	}
	bool put(const std::string&) override { return true; }
};

static std::optional<word> decimal(std::string_view s) {
	word value;
	if (s.empty()) return {};
	auto end = s.data()+s.size();
	auto [ptr, ec] = std::from_chars(s.data(), end, value);
	if (ec != std::errc{} || ptr != end) return {};
	return value;
}

// Positional input for the replay examples only, in i1, i2, ... order.
static std::optional<size_t> position(std::string_view name, char prefix) {
	if (name.size() < 2 || name[0] != prefix || name[1] == '0') return {};
	auto index = decimal(name.substr(1));
	if (!index || *index > SIZE_MAX) return {};
	return size_t(*index)-1;
}

int main(int argc, char** argv) {
	if (argc != 3) return 2;
	const std::string mode = argv[1];
	auto bits = decimal(argv[2]);
	if (!bits || !*bits || *bits > 64 || (mode != "plan" && mode != "tau")) return 2;
	const auto width = size_t(*bits);
	auto init = tau_init<N>();
	init.print_pending();
	std::string source;
	if (!init.has_value() || !std::getline(std::cin, source)) return 3;
	std::vector<words> events;
	for (std::string line; std::getline(std::cin, line);) {
		std::istringstream row(line);
		words e;
		for (std::string s; row >> s;) {
			auto v = decimal(s);
			if (!v || (width < 64 && (*v >> width))) return 4;
			e.push_back(*v);
		}
		events.push_back(std::move(e));
	}
	auto start = clock_type::now();
	auto parsed = A::get_spec_as_written(source);
	const auto parse = ns(start);
	parsed.print_pending();
	if (!parsed.has_value()) return 5;
	std::int64_t setup, run;
	std::vector<words> out;
	out.reserve(events.size()+1);
	start = clock_type::now();
	if (mode == "plan") {
		auto p = bv_transition::compile<N>(parsed.value());
		if (!p || p->width() != width) return 6;
		std::vector<size_t> order;
		for (const auto& name : p->input_names()) {
			auto pos = position(name, 'i');
			if (!pos || *pos >= p->input_names().size()) return 7;
			order.push_back(*pos);
		}
		for (size_t i = 0; i < p->state_names().size(); ++i)
			if (p->state_names()[i] != "o"+std::to_string(i+1)) return 7;
		words input(order.size()), state = p->initial();
		setup = ns(start);
		start = clock_type::now();
		out.push_back(state);
		for (const auto& e : events) {
			if (e.size() != order.size()) return 8;
			for (size_t i = 0; i < e.size(); ++i) input[i] = e[order[i]];
			if (!p->step(state, input)) return 8;
			out.push_back(state);
		}
		run = ns(start);
	} else {
		interpreter_options opts;
		trefs stack{parsed.value()};
		while (!stack.empty()) {
			auto v = stack.back();
			stack.pop_back();
			const auto& t = tree<N>::get(v);
			if (t.is(tree<N>::variable) && t.child_is(tree<N>::io_var)
				&& io_var_direction<N>(t.first()) == 2)
				opts.output_remaps[get_var_name<N>(v)] = std::make_shared<sink>();
			for (auto c : t.children()) stack.push_back(c);
		}
		const auto count = opts.output_remaps.size();
		auto interp = A::get_interpreter(parsed.value(), opts);
		interp.print_pending();
		if (!interp.has_value()) return 9;
		setup = ns(start);
		start = clock_type::now();
		for (size_t tick = 0; tick <= events.size(); ++tick) {
			std::map<stream_at, std::string> assigned;
			if (tick) {
				const auto& e = events[tick-1];
				for (size_t j = 0; j < e.size(); ++j)
					assigned[{"i"+std::to_string(j+1),tick}] =
						"#b"+std::bitset<64>(e[j]).to_string().substr(64-width);
			}
			auto answer = A::step(interp.value(), std::move(assigned), false);
			answer.print_pending();
			if (!answer.has_value() || answer.value().size() != count) return 10;
			auto& row = out.emplace_back(count);
			for (const auto& [at, v] : answer.value()) {
				auto pos = position(at.name, 'o');
				auto value = decimal(v);
				if (!pos || *pos >= count || at.time_point != tick || !value) return 10;
				row[*pos] = *value;
			}
		}
		run = ns(start);
	}
	std::cout << "times " << parse << ' ' << setup << ' ' << run << '\n';
	for (const auto& row : out) {
		std::cout << "out";
		for (auto value : row) std::cout << ' ' << value;
		std::cout << '\n';
	}
}
