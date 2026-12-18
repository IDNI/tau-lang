// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md
// Control for --endpoints. Retain only the final state in both paths.
#include "tau.h"
#include "tau_pack.h"
#include "boolean_algebras/bv/bv_recurrence.h"
#include <bitset>
#include <chrono>
#include <iostream>

using namespace idni::tau_lang;
using N = tau_pack::node_t;
using fields = bv_recurrence::fields;
using clock_type = std::chrono::steady_clock;

int main() {
	auto init = tau_init<N>();
	if (!init.has_value()) return 2;
	auto s = api<N>::get_spec_as_written(
		"o1[0]:bv[24] = {2}:bv[24] && o2[0]:bv[24] = {5}:bv[24] && "
		"always (o1[t]:bv[24] = o1[t-1]:bv[24] - i1[t]:bv[24] && "
		"o2[t]:bv[24] = o2[t-1]:bv[24] + i1[t]:bv[24]).");
	if (!s.has_value()) return 3;
	auto p = bv_recurrence::compile<N>(s.value());
	if (!p) return 4;
	auto bits = [](std::uint32_t x) { return std::bitset<24>(x).to_string(); };
	fields event{{"i1", bits(3)}};
	std::cout << "count,pair,mode,ns\n";
	for (unsigned n : {1u, 32u, 65536u}) {
		std::vector<std::uint32_t> payments(n, 3);
		const fields expected{{"o1", bits(2-3*n)}, {"o2", bits(5+3*n)}};
		for (unsigned i = 0; i < 6; ++i) {
			for (unsigned j = 0; j < 3; ++j) {
				unsigned mode = (i%2 ? 2-j : j);
				auto start = clock_type::now();
				std::optional<fields> state;
				if (mode == 0) {
					state = p->initial();
					for (unsigned k = 0; k < n && state; ++k)
						state = p->next(*state, event);
				} else if (mode == 1) {
					state = p->advance(p->initial(), event, n);
				} else {
					// A hand-written 24-bit loop for scale. It has no
					// parsing, per-step field validation or generality.
					std::uint32_t x = 2, y = 5;
					for (auto u : payments) {
						x = (x-u) & 0xffffff;
						y = (y+u) & 0xffffff;
					}
					state = fields{{"o1", bits(x)}, {"o2", bits(y)}};
				}
				auto dt = clock_type::now() - start;
				if (state != expected) return 5;
				auto name = mode == 0 ? "next" : mode == 1 ? "advance" : "raw";
				std::cout << n << ',' << i << ',' << name << ','
					<< std::chrono::duration_cast<std::chrono::nanoseconds>(dt).count() << '\n';
			}
		}
	}
}
