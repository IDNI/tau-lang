// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// A strategy over bits as an AIGER circuit (ASCII, `aag`).
//
// The strategy is a machine: in each state its edges say, by a label over
// propositions, which outputs meet which inputs, and where the next state is.
// A proposition is a formula over the bits of the streams at the step played
// and at steps before it. The circuit has a latch for each bit of the number
// of the state and one for each bit read back, and its gates are the nodes of
// the decision diagrams of its functions, shared between all of them.
//
// A label can leave an output free. The circuit fixes it: it takes the first
// edge that some outputs can play, and each output is 0 where it can be, as in
// the table a program plays.

#ifndef __IDNI__TAU__MACHINE_CIRCUIT_H__
#define __IDNI__TAU__MACHINE_CIRCUIT_H__

#include <bit>
#include <cstdint>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "backends/bdds/data_bdd.h"
#include "global_limits.h"
#include "hoa_label.h"

namespace idni::tau_lang {

/// A machine over the bits of streams.
struct bit_machine {
	/// A bit: the value of stream `stream` (inputs first, then outputs), read
	/// `back` steps before the step played.
	struct bit {
		size_t stream = 0, back = 0;
		auto operator<=>(const bit&) const = default;
	};
	struct edge {
		hoa_label::expr label;  ///< over the propositions
		size_t dst = 0;
	};
	std::vector<std::string> inputs, outputs;  ///< the names of the streams
	std::vector<bit> bits;                     ///< the bits it reads
	std::vector<hoa_label::expr> propositions; ///< over the indices of `bits`
	std::vector<std::vector<edge>> states;
	size_t initial = 0;
	/// Values before step 0: that of `{s, k}` is the value of stream s at
	/// step -k. A bit with none here is 0 there.
	std::map<bit, bool> before;
};

/**
 * @brief The circuit of @p m.
 * @return The circuit, or nullopt when an input finds no outputs to answer it.
 */
inline std::optional<std::string> machine_circuit(const bit_machine& m) {
	using id = data_bdd::id;
	using bit = bit_machine::bit;
	data_bdd b{ data_bdd::max_ids };
	const size_t I = m.inputs.size(), O = m.outputs.size();
	const size_t code_bits = m.states.empty() ? 0
		: static_cast<size_t>(std::bit_width(m.states.size() - 1));

	// The variables of the diagrams: the bits of the state, the inputs, the
	// bits read back in the order they are met, the outputs of the step last,
	// so that an output is chosen by what stands above it.
	std::map<bit, uint32_t> read_back;
	std::vector<bit> past;
	// Each read extends a stream's chain through all intervening steps.
	for (const bit& x : m.bits)
		for (size_t k = 1; k <= x.back; ++k) {
			const bit at{ x.stream, k };
			const auto v = static_cast<uint32_t>(code_bits + I + past.size());
			if (read_back.try_emplace(at, v).second) past.push_back(at);
		}
	const size_t first_output = code_bits + I + past.size();
	// a formula whose atoms are the functions `of`
	auto function = [&](const hoa_label::expr& e, const std::vector<id>& of) {
		return hoa_label::fold<id>(e,
			[&](const hoa_label::node& n, std::vector<id>& v) -> id {
				switch (n.k) {
				case hoa_label::kind::tt: return 1;
				case hoa_label::kind::ff: return 0;
				case hoa_label::kind::ap: return of.at(n.ap);
				case hoa_label::kind::neg: return b.neg(v[n.lhs]);
				case hoa_label::kind::conj:
					return b.conj(v[n.lhs], v[n.rhs]);
				case hoa_label::kind::disj:
					return b.disj(v[n.lhs], v[n.rhs]);
				}
				return 0;
			});
	};
	std::vector<id> bits, props;
	for (const bit& x : m.bits) {
		const size_t v = x.stream < I ? code_bits + x.stream
			: first_output + (x.stream - I);
		bits.push_back(b.var(x.back ? read_back.at(x) : static_cast<uint32_t>(v)));
	}
	for (const auto& p : m.propositions) props.push_back(function(p, bits));

	// the number of state q: the initial state is 0
	auto code = [&](size_t q) {
		return q == m.initial ? 0 : q == 0 ? m.initial : q; };
	// Per state, the outputs that can still be played, and the functions of
	// the outputs and of the next state, joined over the states.
	std::vector<id> output(O, 0), next(code_bits, 0);
	for (size_t q = 0; q < m.states.size(); ++q) {
		check_limits();
		id here = 1;
		for (size_t j = 0; j < code_bits; ++j)
			here = b.conj(here, b.var(static_cast<uint32_t>(j), (code(q) >> j) & 1));
		// where no edge before this one could be played
		id open = 1;
		for (const auto& e : m.states[q]) {
			id plays = function(e.label, props);
			std::vector<bool> later(first_output + O);
			for (size_t o = 0; o < O; ++o) later[first_output + o] = true;
			const id can = b.conj(open, b.quantify(plays, later, true));
			if (can == 0) continue;
			open = b.conj(open, b.neg(can));
			const id taken = b.conj(here, can);
			std::vector<bool> current(O ? later.size() : 0);
			for (size_t o = 0; o < O; ++o) {
				// 1 where no values of the later outputs go with 0
				const auto v = static_cast<uint32_t>(first_output + o);
				later[v] = false;
				current[v] = true;
				const id rest = b.quantify(plays, later, true);
				const id one = b.neg(b.quantify(b.conj(rest,
					b.var(v, false)), current, true));
				output[o] = b.disj(output[o], b.conj(taken, one));
				// the outputs after this one see its value
				plays = b.quantify(b.conj(plays, b.iff(b.var(v), one)), current, true);
				current[v] = false;
			}
			for (size_t j = 0; j < code_bits; ++j)
				if ((code(e.dst) >> j) & 1)
					next[j] = b.disj(next[j], taken);
		}
		if (open != 0) return std::nullopt;
	}

	// Literals of AIGER: 0 is false, 1 true, 2v a variable, one more its
	// negation. Inputs first, then latches, then gates.
	const size_t latches = code_bits + past.size();
	const size_t first_gate = I + latches + 1;
	std::vector<std::pair<size_t, size_t>> gates;
	std::map<std::pair<size_t, size_t>, size_t> known;
	auto conj = [&](size_t x, size_t y) -> size_t {
		if (x < y) std::swap(x, y);
		if (y == 0 || (x ^ 1) == y) return 0;
		if (y == 1 || x == y) return x;
		auto [it, fresh] = known.try_emplace({ x, y }, 2 * (first_gate + gates.size()));
		if (fresh) gates.push_back(it->first);
		return it->second;
	};
	auto disj = [&](size_t x, size_t y) { return conj(x ^ 1, y ^ 1) ^ 1; };
	// a latch starts at 0, so one of a bit that is 1 holds its negation
	auto starts_at_one = [&](size_t j) {
		auto it = m.before.find(past[j]);
		return it != m.before.end() && it->second;
	};
	auto literal = [&](uint32_t v) -> size_t {
		if (v < code_bits) return 2 * (I + v + 1);
		if (v < code_bits + I) return 2 * (v - code_bits + 1);
		const size_t j = v - code_bits - I;
		return 2 * (I + code_bits + j + 1) + (starts_at_one(j) ? 1 : 0);
	};
	std::map<id, size_t> built{ { 0, 0 }, { 1, 1 } };
	auto gate_of = [&](id root) {
		std::vector<id> todo{ root };
		while (!todo.empty()) {
			const id n = todo.back();
			if (built.contains(n)) { todo.pop_back(); continue; }
			const auto [v, lo, hi] = b.nodes[n];
			const auto l = built.find(lo), h = built.find(hi);
			if (l != built.end() && h != built.end()) {
				const size_t x = literal(v);
				// beside a 1, x' | x & h is x' | h, one gate less
				built[n] = l->second == 1 ? disj(x ^ 1, h->second)
					: h->second == 1 ? disj(x, l->second)
					: disj(conj(x, h->second), conj(x ^ 1, l->second));
				todo.pop_back();
				continue;
			}
			if (l == built.end()) todo.push_back(lo);
			if (h == built.end()) todo.push_back(hi);
		}
		return built.at(root);
	};
	std::vector<size_t> out_lits, next_lits;
	for (id o : output) out_lits.push_back(gate_of(o));
	for (id n : next) next_lits.push_back(gate_of(n));
	for (size_t j = 0; j < past.size(); ++j) {
		const bit x = past[j];
		const size_t v = x.back > 1 ? literal(read_back.at(
				{ x.stream, x.back - 1 }))
			: x.stream < I ? 2 * (x.stream + 1) : out_lits[x.stream - I];
		next_lits.push_back(v ^ (starts_at_one(j) ? 1 : 0));
	}
	std::ostringstream out;
	out << "aag " << I + latches + gates.size() << " " << I << " "
		<< latches << " " << O << " " << gates.size() << "\n";
	for (size_t i = 0; i < I; ++i) out << 2 * (i + 1) << "\n";
	for (size_t j = 0; j < latches; ++j)
		out << 2 * (I + j + 1) << " " << next_lits[j] << "\n";
	for (size_t x : out_lits) out << x << "\n";
	size_t g = first_gate;
	for (const auto& [x, y] : gates)
		out << 2 * g++ << " " << x << " " << y << "\n";
	for (size_t i = 0; i < I; ++i) out << "i" << i << " " << m.inputs[i] << "\n";
	for (size_t o = 0; o < O; ++o) out << "o" << o << " " << m.outputs[o] << "\n";
	return out.str();
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__MACHINE_CIRCUIT_H__
