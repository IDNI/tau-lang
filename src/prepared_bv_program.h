// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__PREPARED_BV_PROGRAM_H__
#define __IDNI__TAU__PREPARED_BV_PROGRAM_H__

#include <algorithm>
#include <bit>
#include <charconv>
#include <cstdint>
#include <gmpxx.h>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace idni::tau_lang::prepared_bv_detail {

using index = uint32_t;
using word = mpz_class;

struct layout {
	index bits, states, inputs, outputs, visible;
};

struct instruction {
	char op = 'C';
	index dst = 0, a = 0, b = 0, yes = 0, no = 0;
	bool select() const { return op == '=' || op == '<'; }
	template <typename F> void operands(F f) const {
		f(a);
		if (op != 'C') f(b);
		if (select()) { f(yes); f(no); }
	}
};

struct program {
	layout shape;
	std::vector<instruction> ops;
	std::vector<word> values;
	index limit() const { return shape.inputs + shape.outputs; }
};

// Match only the fully typed, parenthesized form used by generators.
// Each tree level pairs adjacent clauses. The last odd clause carries over.
class reader {
	using view = std::string_view;
	view text;
	program& p;
	const layout& s;
	const std::string type;
	std::vector<bool> defined, used;
	std::map<std::string, index> literals;

	bool eat(view token) {
		if (!text.starts_with(token)) return false;
		text.remove_prefix(token.size());
		return true;
	}

	template <typename F>
	bool tree(index n, F& leaf) {
		if (n == 1) return leaf();
		index left = std::bit_floor(n - 1);
		return eat("(") && tree(left, leaf) && eat(" && ")
			&& tree(n - left, leaf) && eat(")");
	}

	bool number(index& id, index bound) {
		if (text.empty() || text.front() == '0') return false;
		auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), id);
		if (ec != std::errc{} || !id || id > bound) return false;
		text.remove_prefix(end - text.data());
		--id;
		return true;
	}

	bool literal(index& slot) {
		bool hex = eat("#x");
		size_t digits = hex ? s.bits / 4 : 1;
		auto value = text.substr(0, digits);
		if (value.size() != digits || value.find_first_not_of("0123456789ABCDEF") != view::npos)
			return false;
		if (!hex && value != "0" && value != "1")
			return false;
		text.remove_prefix(digits);
		if (!eat(" }") || !eat(type)) return false;
		auto [it, added] = literals.try_emplace(std::string(value), index(p.values.size()));
		if (added) {
			p.values.emplace_back();
			if (p.values.back().set_str(it->first, 16)) return false;
		}
		slot = it->second;
		return true;
	}

	bool operand(index& slot) {
		if (eat("{ ")) return literal(slot);
		if (eat("i")) {
			if (!number(slot, s.inputs) || slot < s.states || !eat("[t]")) return false;
		} else if (eat("o") && number(slot, s.outputs)) {
			if (eat("[t-1]")) {
				if (slot >= s.states) return false;
			} else {
				if (!eat("[t]") || !defined[slot]) return false;
				slot += s.inputs;
			}
		} else return false;
		if (slot < s.inputs) used[slot] = true;
		return eat(type);
	}

	bool lhs(index& slot) {
		if (!eat("(o") || !number(slot, s.outputs) || defined[slot]) return false;
		slot += s.inputs;
		return eat("[t]") && eat(type) && eat(" = ");
	}

	bool binary(instruction& x, view allowed) {
		if (!operand(x.a) || !eat(" ") || text.empty()) return false;
		x.op = text.front();
		text.remove_prefix(1);
		return allowed.find(x.op) != view::npos && eat(" ") && operand(x.b) && eat(")");
	}

	bool equation() {
		instruction x;
		if (eat("((")) {
			index other;
			if (!binary(x, "<=") || !eat(" ? ") || !lhs(x.dst) || !operand(x.yes)
				|| !eat(") : ") || !lhs(other) || other != x.dst
				|| !operand(x.no) || !eat("))")) return false;
		} else {
			if (!lhs(x.dst)) return false;
			if (eat("(") ? !binary(x, "+-*/%&|") : !operand(x.a)) return false;
			if (!eat(")")) return false;
		}
		defined[x.dst - s.inputs] = true;
		p.ops.push_back(x);
		return true;
	}

public:
	reader(view src, program& dest) : text(src), p(dest), s(p.shape),
		type(":bv[" + std::to_string(s.bits) + "]") {}

	bool read() {
		// Bound the slot sum including up to four new literals per equation.
		if (!s.bits || s.bits % 4 || s.bits > 4096 || !s.states || s.states >= s.inputs
			|| s.states > s.visible || s.visible > s.outputs
			|| uint64_t(s.inputs) + 5ULL * s.outputs > UINT32_MAX
			|| s.inputs > 4ULL * s.outputs || s.outputs > text.size() / 16) return false;
		index j = 0;
		auto seed = [&]() {
			auto port = std::to_string(++j) + "[0]" + type;
			return eat("(o" + port + " = i" + port + ")");
		};
		if (!tree(s.states, seed) || !eat(" && (always ")) return false;
		defined.resize(s.outputs);
		used.resize(s.inputs);
		p.values.resize(p.limit());
		auto next = [&]() { return equation(); };
		return tree(s.outputs, next) && eat(").") && (text.empty() || text == "\n")
			&& std::ranges::all_of(used, [](bool v) { return v; });
	}
};

} // namespace idni::tau_lang::prepared_bv_detail

#endif
