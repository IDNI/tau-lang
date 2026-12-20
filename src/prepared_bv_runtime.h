// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__PREPARED_BV_RUNTIME_H__
#define __IDNI__TAU__PREPARED_BV_RUNTIME_H__

#include "prepared_bv_rank.h"

namespace idni::tau_lang::prepared_bv_detail {

class runtime {
	program p;
	std::optional<rank_block> block;
	std::vector<std::vector<index>> users;
	std::vector<uint64_t> pending;
	std::vector<std::string> printed;
	word tmp, ones;
	bool cold = true;

	void assign(index slot, const word& value) {
		auto& dst = p.values[slot];
		if (!cold && dst == value) return;
		if (&value == &tmp) dst.swap(tmp);
		else dst = value;
		if (slot >= p.shape.inputs && slot < p.shape.inputs + p.shape.visible)
			printed[slot - p.shape.inputs] = dst.get_str();
		if (cold) return;
		for (index j : users[slot])
			pending[j / 64] |= uint64_t(1) << (j % 64);
	}

	void apply(index j) {
		const auto& x = p.ops[j];
		const auto& a = p.values[x.a];
		const auto& b = p.values[x.b];
		switch (x.op) {
		case 'C': return assign(x.dst, a);
		case '=': return assign(x.dst, p.values[a == b ? x.yes : x.no]);
		case '<': return assign(x.dst, p.values[a < b ? x.yes : x.no]);
		case '/':
			if (b == 0) return assign(x.dst, ones);
			tmp = a / b;
			break;
		case '%':
			if (b == 0) return assign(x.dst, a);
			tmp = a % b;
			break;
		case '&': tmp = a & b; break;
		case '|': tmp = a | b; break;
		case '+': tmp = a + b; break;
		case '-': tmp = a - b; break;
		case '*': tmp = a * b; break;
		}
		if (x.op == '+' || x.op == '-' || x.op == '*')
			mpz_fdiv_r_2exp(tmp.get_mpz_t(), tmp.get_mpz_t(), p.shape.bits);
		assign(x.dst, tmp);
	}

	void run(index j) {
		if (!block || j != block->begin) return apply(j);
		auto emit = [&](index id, const word& x) { assign(id, x); };
		if (!block->run(p.values, emit))
			for (index i = block->begin; i < block->end; ++i) apply(i);
	}

public:
	explicit runtime(program compiled) : p(std::move(compiled)),
		block(find_rank_block(p)), users(p.limit()), pending((p.ops.size() + 63) / 64),
		printed(p.shape.visible), ones((word(1) << p.shape.bits) - 1)
	{
		for (index j = 0; j < p.ops.size(); ++j) {
			if (block && block->contains(j)) continue;
			p.ops[j].operands([&](index slot) {
				if (slot < p.limit()) users[slot].push_back(j);
			});
		}
		if (block) {
			for (auto key : block->keys) users[key].push_back(block->begin);
			users[block->guard].push_back(block->begin);
		}
	}

	const layout& shape() const { return p.shape; }
	const std::vector<std::string>& outputs() const { return printed; }

	void seed(const std::vector<word>& input) {
		cold = true;
		std::fill(printed.begin(), printed.end(), "0");
		for (index i = 0; i < p.shape.states; ++i)
			assign(p.shape.inputs + i, input[i]);
	}

	void advance(const std::vector<word>& input) {
		const auto& s = p.shape;
		for (index i = 0; i < s.states; ++i) assign(i, p.values[s.inputs + i]);
		for (index i = s.states; i < s.inputs; ++i) assign(i, input[i - s.states]);
		if (cold) {
			for (index j = 0; j < p.ops.size(); ++j) {
				run(j);
				if (block && j == block->begin) j = block->end - 1;
			}
			cold = false;
			return;
		}
		// Every consumer follows its producer, possibly in the same word.
		for (index k = 0; k < pending.size(); ++k)
			while (uint64_t bits = pending[k]) {
				pending[k] = bits & (bits - 1);
				run(k * 64 + std::countr_zero(bits));
			}
	}
};

} // namespace idni::tau_lang::prepared_bv_detail

#endif
