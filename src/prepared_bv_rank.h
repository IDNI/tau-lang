// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__PREPARED_BV_RANK_H__
#define __IDNI__TAU__PREPARED_BV_RANK_H__

#include "prepared_bv_program.h"
#include <numeric>
#include <optional>

namespace idni::tau_lang::prepared_bv_detail {

// A packed comparison against each row, followed by a sum of masked digits.
struct rank_block {
	index begin, end, guard;
	word threshold;
	std::vector<index> keys, results, order;

	bool contains(index j) const { return begin <= j && j < end; }

	template <typename Emit>
	bool run(const std::vector<word>& values, Emit emit) {
		if (values[guard] != 1) return true;
		for (auto slot : keys) if (values[slot] >= threshold) return false;
		std::sort(order.begin(), order.end(), [&](index i, index j) {
			return values[keys[i]] < values[keys[j]];
		});
		index first = 0;
		for (index i = 0; i < order.size(); ++i) {
			if (i && values[keys[order[i]]] != values[keys[order[i - 1]]]) first = i;
			emit(results[order[i]], word(first));
		}
		return true;
	}
};

// First infer a possible layout, then replay its complete instruction pattern.
// A failed match leaves the ordinary dependency graph intact.
inline std::optional<rank_block> find_rank_block(const program& p) {
	const auto& ops = p.ops;
	const auto& v = p.values;
	const auto limit = p.limit();
	auto fixed = [&](index id, const word& x) { return id >= limit && v[id] == x; };
	auto power = [](const word& x) { return mpz_popcount(x.get_mpz_t()) == 1; };
	std::vector<index> ends;
	word G, D;
	for (index j = 1; j < ops.size(); ++j) {
		const auto& x = ops[j - 1];
		const auto& y = ops[j];
		if (x.op != '%' || y.op != '/' || y.a != x.dst
			|| x.b < limit || y.b < limit || v[y.b] <= 1
			|| !power(v[y.b]) || !power(v[x.b] + 1)) continue;
		if (ends.empty()) { G = v[y.b]; D = v[x.b] + 1; }
		if (G != v[y.b] || D != v[x.b] + 1) return {};
		ends.push_back(j + 1);
	}
	const index n = index(ends.size());
	if (n < 2 || n * G >= D - 1) return {};
	const index span = ends[1] - ends[0];
	if (span < 6 || span % 3 || span > ends[0]) return {};
	const index rows = span / 3 - 1, first = ends[0] - span;
	if (rows > n || first + uint64_t(n) * span != ends.back()) return {};
	const auto& mul = ops[first + 1];
	if (mul.op != '*' || (mul.a < limit) == (mul.b < limit)) return {};
	const word& repeat = v[mul.a < limit ? mul.b : mul.a];
	const index lanes = index(mpz_popcount(repeat.get_mpz_t()));
	const index stride = index(mpz_scan1(D.get_mpz_t(), 0));
	if (lanes < 2 || lanes > n || uint64_t(lanes) * stride > p.shape.bits
		|| (n + lanes - 1) / lanes != rows) return {};
	const index setup = 2 * (n - rows) + (n % lanes != 0);
	if (first < setup) return {};
	rank_block block{first - setup, ends.back(), limit, G, {}, {}, {}};
	std::vector<index> def(limit, index(ops.size()));
	for (index j = 0; j < ops.size(); ++j) {
		if (block.contains(j) && ops[j].dst < p.shape.inputs + p.shape.visible) return {};
		def[ops[j].dst] = j;
	}
	auto prior = [&](index id) { return id < p.shape.inputs || (id < limit && def[id] < block.begin); };
	auto hidden = [&](index id) { return id < limit && block.contains(def[id]); };
	for (index i = 0; i < n; ++i) {
		const auto& x = ops[first + i * span];
		if (x.op != '+' || (!fixed(x.a, G - 1) && !fixed(x.b, G - 1))) return {};
		index key = fixed(x.a, G - 1) ? x.b : x.a;
		if (!prior(key)) return {};
		block.keys.push_back(key);
	}

	// The cursor never uses a failed match as an operand index.
	index j = block.begin;
	bool ok = true;
	auto consume = [&](char op, index a, index b, const word* literal) -> index {
		if (!ok || j >= block.end) { ok = false; return 0; }
		const auto& x = ops[j++];
		auto same = [&](index l, index r) {
			return l == a && (literal ? fixed(r, *literal) : r == b);
		};
		bool commutes = op == '+' || op == '*' || op == '&';
		ok = x.op == op && (same(x.a, x.b) || (commutes && same(x.b, x.a)));
		return x.dst;
	};
	auto binary = [&](char op, index a, const word& b) { return consume(op, a, 0, &b); };
	auto sum = [&](std::vector<index> u) {
		while (u.size() > 1) {
			size_t count = 0;
			for (size_t i = 0; i < u.size(); i += 2)
				u[count++] = i + 1 == u.size() ? u[i] : consume('+', u[i], u[i + 1], nullptr);
			u.resize(count);
		}
		return u.front();
	};
	word expected = 0;
	for (index i = 0; i < lanes; ++i) expected += word(1) << (i * stride);
	if (expected != repeat) return {};
	std::vector<index> packed;
	for (index i = 0; i < n; i += lanes) {
		std::vector<index> digits{block.keys[i]};
		for (index k = 1; k < lanes && i + k < n; ++k)
			digits.push_back(binary('*', block.keys[i + k], word(1) << (k * stride)));
		if (n - i < lanes) {
			word pad = 0;
			for (index k = n - i; k < lanes; ++k) pad += (G - 1) << (k * stride);
			auto it = std::find(v.begin() + limit, v.end(), pad);
			if (it == v.end()) return {};
			digits.push_back(index(it - v.begin()));
		}
		packed.push_back(sum(std::move(digits)));
	}
	if (!ok || j != first) return {};
	std::map<index, index> uses;
	for (index i = 0; i < n; ++i) {
		index spread = binary('*', binary('+', block.keys[i], G - 1), repeat);
		std::vector<index> masks;
		for (index row : packed)
			masks.push_back(binary('&', consume('-', spread, row, nullptr), G * repeat));
		index result = binary('/', binary('%', sum(std::move(masks)), D - 1), G);
		if (!ok || j != ends[i]) return {};
		block.results.push_back(result);
		uses.emplace(result, 0);
	}

	// Only the true arms of a common enable may read a rank. No other
	// value in the interval may escape, even through a predicate.
	for (index k = 0; k < ops.size(); ++k) {
		if (block.contains(k)) continue;
		const auto& x = ops[k];
		if (hidden(x.a) || (x.op != 'C' && hidden(x.b))) return {};
		if (!x.select()) continue;
		if (hidden(x.no)) return {};
		if (!hidden(x.yes)) continue;
		if (x.op != '=' || !uses.contains(x.yes) || (!fixed(x.a, 1) && !fixed(x.b, 1))) return {};
		index guard = fixed(x.a, 1) ? x.b : x.a;
		if (!prior(guard) || (block.guard != limit && block.guard != guard)) return {};
		block.guard = guard;
		++uses[x.yes];
	}
	for (auto [id, count] : uses) if (count != 1) return {};
	block.order.resize(n);
	std::iota(block.order.begin(), block.order.end(), 0u);
	return block;
}

} // namespace idni::tau_lang::prepared_bv_detail

#endif
