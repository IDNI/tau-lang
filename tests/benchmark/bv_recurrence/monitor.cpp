// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "tau.h"
#include "tau_pack.h"
#include "boolean_algebras/bv/bv_monitor.h"
#include "boolean_algebras/bv/bv_observer.h"
#include <chrono>
#include <iostream>

using namespace idni::tau_lang;
using N = tau_pack::node_t;
using clock_type = std::chrono::steady_clock;
using fields = bv_recurrence::fields;
using values = std::vector<std::string>;

static auto ns(clock_type::time_point start) {
	return std::chrono::duration_cast<std::chrono::nanoseconds>(
		clock_type::now()-start).count();
}

static std::uint64_t number(const std::string& s) {
	std::uint64_t result = 0;
	for (char c : s) result = 2*result + (c == '1');
	return result;
}

int main(int argc, char** argv) {
	if (argc != 5) return 2;
	const std::string mode = argv[1], kind = argv[2];
	const size_t n = std::stoul(argv[3]), w = std::stoul(argv[4]);
	const bool balance = kind == "transfer", all = kind == "all";
	const bool guarded = balance || kind == "cap";
	if (!guarded && !all && kind != "pool") return 2;
	if (w < 2 || w > 384 || n < 2 || n > 32 || (balance && n != 2)) return 2;
	if ((mode == "words" || !balance) && w > 64) return 2;
	if (mode == "scalar" && guarded) return 2;
	auto init = tau_init<N>();
	init.print_pending();
	std::string spec, line;
	if (!init.has_value() || !std::getline(std::cin, spec)) return 2;
	std::vector<fields> events;
	while (std::getline(std::cin, line)) {
		if (line.size() != w || line.find_first_not_of("01") != std::string::npos) return 2;
		events.push_back({{"i1",line}});
	}
	auto bits = [w](std::uint64_t x) {
		std::string s(w, '0');
		for (size_t i = 0; i < w; ++i) s[w-i-1] += (x >> i) & 1;
		return s;
	};
	std::vector<std::pair<bool,values>> out;
	out.reserve(events.size()+1);
	auto start = clock_type::now();
	auto parsed = api<N>::get_spec_as_written(spec);
	parsed.print_pending();
	if (!parsed.has_value()) return 3;
	const auto parse = ns(start);
	start = clock_type::now();
	std::vector<std::string> keys;
	for (size_t i = 1; i <= n; ++i) keys.push_back("o"+std::to_string(i));
	size_t retained = 0;
	std::int64_t setup = 0, run = 0;
	auto begin = [&] { setup = ns(start); start = clock_type::now(); };
	const bool share = mode == "full-share";
	if (mode == "full" || share) {
		// Give the baseline the straight-line update and hand-written
		// guard and projections. A hold needs no recurrence call.
		auto p = bv_recurrence::compile<N>(parsed.value());
		if (!p) return 4;
		auto state = p->initial();
		retained = n*w;
		const std::string max(w,'1');
		auto emit = [&](bool applied) {
			auto& v = out.emplace_back(applied, values{}).second;
			if (balance || all) {
				v.reserve(keys.size());
				for (const auto& k : keys) v.push_back(state.at(k));
			} else {
				std::uint64_t y = 0;
				for (size_t j = 1; j < n; ++j) y += number(state.at(keys[j]));
				const auto& x = state.at("o1");
				v = {x,bits(y),bits(number(x)+y),bits(2*y)};
			}
		};
		begin();
		emit(false);
		for (const auto& e : events) {
			const auto& u = e.at("i1");
			bool take = true;
			if (balance) {
				auto room = state.at("o2");
				for (auto& c : room) c = c == '1' ? '0' : '1';
				take = u <= state.at("o1") && u <= room;
			} else if (guarded) take = u.front() == '0' && state.at("o1") != max;
			if (take) {
				auto next = p->next(state, e);
				if (!next) return 5;
				state = std::move(*next);
			}
			if (take) emit(true);
			else if (share) out.emplace_back();
			else out.emplace_back(false, out.back().second); // reuse the previous projection
		}
		run = ns(start);
	} else {
		std::vector<fields> weights(balance || all ? n : 4);
		for (size_t i = 0; i < weights.size(); ++i)
			for (size_t j = 0; j < n; ++j) {
				unsigned a = (balance || all) ? (i == j)
					: i == 0 ? j == 0 : i == 1 ? j != 0 : i == 2 ? 1 : 2*(j != 0);
				auto& l = weights[i][keys[j]];
				l.assign(w,'0');
				if (a) l[w-a] = '1'; // weights are 0, 1 or 2
			}
		std::optional<bv_recurrence> p;
		if (!guarded) {
			p = bv_recurrence::compile<N>(parsed.value());
			if (!p) return 4;
		}
		if (mode == "scalar") {
			std::vector<bv_observer> observers;
			std::vector<bv_observer::sample> states;
			for (const auto& l : weights) {
				auto a = bv_observer::compile(*p, l);
				if (!a) return 6;
				retained += a->state_bits();
				observers.push_back(std::move(*a));
				states.push_back(observers.back().initial());
			}
			begin();
			auto emit = [&](bool applied) {
				auto& v = out.emplace_back(applied, values{}).second;
				v.reserve(states.size());
				for (auto& a : states) v.push_back(std::move(a.value));
			};
			emit(false);
			for (const auto& e : events) {
				for (size_t j = 0; j < states.size(); ++j) {
					auto a = observers[j].next(states[j].state, e);
					if (!a) return 7;
					states[j] = std::move(*a);
				}
				emit(true);
			}
			run = ns(start);
		} else {
			auto m = guarded ? bv_monitor::compile_guarded<N>(parsed.value(), weights)
				: bv_monitor::compile(*p, weights);
			if (!m) return 8;
			retained = m->state_bits();
			if (mode == "joint") {
				auto s = m->initial();
				begin();
				out.emplace_back(false, std::move(s.values));
				for (const auto& e : events) {
					auto t = m->next(s.state, e);
					if (!t) return 9;
					s = std::move(*t);
					out.emplace_back(s.applied, std::move(s.values));
				}
			} else if (mode == "trace") {
				begin();
				auto log = m->replay(events);
				if (!log) return 9;
				out.resize(events.size()+1);
				for (auto& row : *log)
					out[row.tick] = {row.tick != 0, std::move(row.values)};
			} else if (mode == "words") {
				if (m->input_names() != values{"i1"}) return 10;
				auto s = m->initial_words();
				if (!s) return 11;
				auto emit = [&] {
					auto& v = out.emplace_back(s->applied, values{}).second;
					v.reserve(s->values.size());
					for (auto x : s->values) v.push_back(bits(x));
				};
				begin();
				emit();
				for (const auto& e : events) {
					std::uint64_t u[] = {number(e.at("i1"))};
					if (!m->step_words(*s, u)) return 12;
					emit();
				}
			} else return 2;
			run = ns(start);
		}
	}
	// Charge both sharing modes for resolving every held row before I/O.
	std::vector<const values*> rows;
	if (share || mode == "trace") {
		start = clock_type::now();
		rows.reserve(out.size());
		for (const auto& [a,v] : out) {
			if (v.empty() && (a || rows.empty())) return 13;
			rows.push_back(v.empty() ? rows.back() : &v);
		}
		run += ns(start);
	}
	std::cout << "times " << parse << ' ' << setup << ' ' << run << ' ' << retained << '\n';
	for (size_t i = 0; i < out.size(); ++i) {
		std::cout << "out " << out[i].first;
		for (const auto& x : rows.empty() ? out[i].second : *rows[i])
			std::cout << ' ' << x;
		std::cout << '\n';
	}
}
