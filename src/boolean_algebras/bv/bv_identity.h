// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#pragma once

#include <cvc5/cvc5.h>
#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <vector>

namespace idni::tau_lang::bv_identity {
using Clock = std::chrono::steady_clock;
using T = cvc5::Term;
using K = cvc5::Kind;

// Is P != Q satisfiable? Test the polynomial functions in the word ring.
// A point indexes a mixed forward difference at zero. The indices are
// downward closed, so evaluations on this same set suffice.
struct Trial {
	static constexpr unsigned variables = 8, slots = 256, points = 256;
	static constexpr unsigned max_depth = 64;
	static constexpr unsigned budget = 16384;
	using Point = std::array<uint8_t, variables>;
	using Grid = std::set<Point>;
	struct Op {
		K kind;
		unsigned twos;
		size_t a = 0, b = 0;
		uint64_t value = 0;
		size_t shared = slots;
	};
	Clock::time_point deadline;
	std::map<T, size_t> ids;
	std::vector<Op> program;
	unsigned width = 0, work = 0, visits = 0;

	// A difference at alpha is divisible by the product of alpha_i!.
	// Its valuation bound is monotone, so discarded indices can never
	// contribute to a retained sum. For width <= 64 each index is <= 65.
	bool multiply(Grid& a, const Grid& b, unsigned bits) {
		Grid result;
		for (const auto& x : a) {
			if (Clock::now() >= deadline) return false;
			for (const auto& y : b) {
				if (++work > budget) return false;
				Point z{};
				unsigned v = 0;
				for (size_t i = 0; i < ids.size(); ++i) {
					unsigned n = x[i] + y[i];
					v += n - std::popcount(n);
					z[i] = uint8_t(n);
				}
				if (v < bits) result.insert(z);
				if (result.size() > points) return false;
			}
		}
		a.swap(result);
		return true;
	}

	static bool supported_arity(K kind, size_t n) {
		return n >= 2 && (kind == K::BITVECTOR_ADD || kind == K::BITVECTOR_MULT
			|| (kind == K::BITVECTOR_SUB && n == 2));
	}

	struct Multiple {
		T base;
		size_t index;
		uint64_t factor;
	};

	Multiple multiple(const T& t, size_t i) const {
		const auto& op = program[i];
		if (op.kind == K::BITVECTOR_MULT && t.getNumChildren() == 2) {
			if (program[op.a].kind == K::CONST_BITVECTOR)
				return {t[1], op.b, program[op.a].value};
			if (program[op.b].kind == K::CONST_BITVECTOR)
				return {t[0], op.a, program[op.b].value};
		}
		return {t, i, 1};
	}

	// A scaled copy of the same term can supply a stronger bound
	// than the minimum. The program still evaluates both operands.
	void combine(const T& t, Op& op) const {
		auto x = multiple(t[0], op.a), y = multiple(t[1], op.b);
		if (x.base != y.base) return;
		auto c = op.kind == K::BITVECTOR_ADD
			? x.factor + y.factor : x.factor - y.factor;
		op.twos = std::min(width, program[x.index].twos + unsigned(std::countr_zero(c)));
		op.shared = x.index;
	}

	// Each slot records a lower bound on the common power of two in
	// its coefficients. Validate every occurrence, even under a zero.
	bool emit(const T& t, unsigned depth = 0) {
		if (depth > max_depth || ++visits > slots || program.size() >= slots
			|| Clock::now() >= deadline) return false;
		auto s = t.getSort();
		if (!s.isBitVector() || s.getBitVectorSize() != width) return false;
		auto k = t.getKind();
		if (k == K::CONST_BITVECTOR) {
			uint64_t value = 0;
			for (char c : t.getBitVectorValue(2)) value = value * 2 + (c - '0');
			auto twos = std::min(width, unsigned(std::countr_zero(value)));
			program.push_back({k, twos, 0, 0, value});
			return true;
		}
		if (k == K::CONSTANT) {
			auto id = ids.emplace(t, ids.size()).first->second;
			if (id >= variables) return false;
			program.push_back({k, 0, id});
			return true;
		}
		auto n = t.getNumChildren();
		if (k == K::BITVECTOR_NEG && n == 1) {
			if (!emit(t[0], depth + 1) || program.size() >= slots) return false;
			program.push_back({k, program.back().twos, program.size() - 1});
			return true;
		}
		if (!supported_arity(k, n)) return false;
		if (!emit(t[0], depth + 1)) return false;
		for (size_t i = 1; i < n; ++i) {
			auto a = program.size() - 1;
			if (!emit(t[i], depth + 1) || program.size() >= slots) return false;
			auto u = program[a].twos, v = program.back().twos;
			unsigned twos = k == K::BITVECTOR_MULT
				? std::min(width, u + v) : std::min(u, v);
			Op op{k, twos, a, program.size() - 1};
			if (n == 2 && k != K::BITVECTOR_MULT) combine(t, op);
			program.push_back(op);
		}
		return true;
	}

	// A monomial below this slot already has width - bits factors of
	// two from enclosing products. Send each operand its sibling's
	// guaranteed factors before constructing either grid.
	bool support(size_t i, unsigned bits, Grid& grid) {
		if (Clock::now() >= deadline) return false;
		const auto& op = program[i];
		if (op.twos >= bits) return true;
		if (op.shared != slots) {
			auto shift = op.twos - program[op.shared].twos;
			return support(op.shared, bits - shift, grid);
		}
		if (op.kind == K::CONST_BITVECTOR || op.kind == K::CONSTANT) {
			grid.insert(Point{});
			if (op.kind == K::CONSTANT) {
				Point unit{};
				unit[op.a] = 1;
				grid.insert(unit);
			}
			return true;
		}
		if (op.kind == K::BITVECTOR_NEG) return support(op.a, bits, grid);
		Grid right;
		if (op.kind == K::BITVECTOR_MULT) {
			// op.twos < bits implies both subtractions are safe.
			return support(op.a, bits - program[op.b].twos, grid)
				&& support(op.b, bits - program[op.a].twos, right)
				&& multiply(grid, right, bits - op.twos);
		}
		if (!support(op.a, bits, grid) || !support(op.b, bits, right)) return false;
		grid.merge(right);
		return grid.size() <= points;
	}

	std::optional<bool> different(const T& a, const T& b) {
		if (!a.getSort().isBitVector()) return std::nullopt;
		width = a.getSort().getBitVectorSize();
		if (!width || width > 64) return std::nullopt;
		if (!emit(a)) return std::nullopt;
		const auto left = program.size() - 1;
		if (!emit(b)) return std::nullopt;
		Grid grid, right;
		if (!support(left, width, grid)
			|| !support(program.size() - 1, width, right)) return std::nullopt;
		grid.merge(right);
		if (grid.size() > points || grid.size() * program.size() > budget) return std::nullopt;
		return differs_on_grid(grid, left);
	}

	std::optional<bool> differs_on_grid(const Grid& grid, size_t left) const {
		// Reducing modulo 2^64 and then taking the low w bits is exact.
		const uint64_t mask = ~uint64_t(0) >> (64 - width);
		std::array<uint64_t, slots> values{};
		for (const auto& x : grid) {
			if (Clock::now() >= deadline) return std::nullopt;
			size_t i = 0;
			for (const auto& op : program) {
				uint64_t v;
				switch (op.kind) {
				case K::CONSTANT: v = x[op.a]; break;
				case K::CONST_BITVECTOR: v = op.value; break;
				case K::BITVECTOR_NEG: v = 0 - values[op.a]; break;
				case K::BITVECTOR_ADD: v = values[op.a] + values[op.b]; break;
				case K::BITVECTOR_SUB: v = values[op.a] - values[op.b]; break;
				case K::BITVECTOR_MULT: v = values[op.a] * values[op.b]; break;
				default: return std::nullopt;
				}
				values[i++] = v;
			}
			if ((values[left] ^ values[i-1]) & mask) return true;
		}
		return false;
	}
};

inline std::optional<bool> decide(const T& q, Clock::time_point deadline) {
	auto t = q;
	if (q.getKind() == K::NOT && q.getNumChildren() == 1 && q[0].getKind() == K::EQUAL)
		t = q[0];
	else if (q.getKind() != K::DISTINCT) return std::nullopt;
	if (t.getNumChildren() != 2) return std::nullopt;
	Trial trial{};
	trial.deadline = deadline;
	auto result = trial.different(t[0], t[1]);
	if (Clock::now() >= deadline) return std::nullopt;
	return result;
}
} // namespace idni::tau_lang::bv_identity
