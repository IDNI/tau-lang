// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef IDNI_TAU_BV_TRANSITION_H
#define IDNI_TAU_BV_TRANSITION_H

#include "boolean_algebras/bv/bv_ba.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace idni::tau_lang {

/** One-step execution of explicit guarded assignments over wrapping words.
 * Compile the original get_spec_as_written tree in the same BV context.
 * The returned value owns its program. A refusal gives no logical verdict.
 * This helper has no interpreter, stream, authorization or metering effects.
 */
class bv_transition {
public:
	using word = std::uint64_t;
	using words = std::vector<word>;

	template<NodeType node>
	static std::optional<bv_transition> compile(tref spec);

	const auto& input_names() const { return inputs; }
	const auto& state_names() const { return outputs; }
	size_t width() const { return bits; }
	words initial() const { return seed; }

	/// Bind the two spans in the orders above. Supply every input on every
	/// tick after reset. A false result leaves the state untouched.
	bool step(std::span<word> state, std::span<const word> event) const;

private:
	bv_transition() = default;
	static constexpr size_t max_names = 32, max_tests = 32, max_nodes = 4096;
	enum class op {
		prev, input, literal, add, sub, mul, div, rem, shr, low,
		eq, ne, lt, le, emit
	};
	// Each instruction's own index names its result. Comparisons jump
	// forward on false. Every leaf ends with a simultaneous emit.
	struct instruction {
		op code;
		size_t a = 0, b = 0;
		word value = 0; // literal or first instruction of the false branch
	};
	size_t bits = 0;
	word mask = 0;
	words seed;
	std::vector<std::string> outputs, inputs;
	std::vector<instruction> code;
	using updates = std::vector<std::pair<size_t, size_t>>;
	std::vector<updates> leaves;
	// Optional index into an initial chain of same-input equality tests.
	struct dispatch {
		size_t input = 0, fallback = 0;
		std::array<size_t, max_tests> first{};
	};
	std::optional<dispatch> tags;
};

inline bool bv_transition::step(std::span<word> state,
	std::span<const word> event) const {
	auto valid = [&](auto data, size_t count) {
		return data.size() == count && std::all_of(data.begin(), data.end(),
			[&](word x) { return x <= mask; });
	};
	if (code.empty() || !valid(state, outputs.size()) || !valid(event, inputs.size()))
		return false;

	// The compiler only refers to earlier instructions that dominate the
	// use. Values in untaken branches are never read, even across a join.
	std::array<word, max_nodes> reg;
	size_t pc = 0;
	if (tags) {
		auto tag = event[tags->input];
		pc = tag < max_tests ? tags->first[tag] : tags->fallback;
	}
	while (pc < code.size()) {
		const auto& i = code[pc];
		auto& v = reg[pc++];
		switch (i.code) {
		case op::prev:    v = state[i.a]; break;
		case op::input:   v = event[i.a]; break;
		case op::literal: v = i.value; break;
		case op::add: v = (reg[i.a] + reg[i.b]) & mask; break;
		case op::sub: v = (reg[i.a] - reg[i.b]) & mask; break;
		case op::mul: v = (reg[i.a] * reg[i.b]) & mask; break;
		// SMT-LIB bvudiv and bvurem are total, including 0 / 0.
		case op::div: v = reg[i.b] ? reg[i.a] / reg[i.b] : mask; break;
		case op::rem: v = reg[i.b] ? reg[i.a] % reg[i.b] : reg[i.a]; break;
		case op::shr: v = reg[i.a] >> i.value; break;
		case op::low: v = reg[i.a] & i.value; break;
		case op::eq: if (reg[i.a] != reg[i.b]) pc = size_t(i.value); break;
		case op::ne: if (reg[i.a] == reg[i.b]) pc = size_t(i.value); break;
		case op::lt: if (reg[i.a] >= reg[i.b]) pc = size_t(i.value); break;
		case op::le: if (reg[i.a] > reg[i.b]) pc = size_t(i.value); break;
		case op::emit:
			for (auto [dest, src] : leaves[i.a]) state[dest] = reg[src];
			return true;
		}
	}
	return false;
}

} // namespace idni::tau_lang

#include "bv_transition.tmpl.h"
#endif
