// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#pragma once

#include <cvc5/cvc5.h>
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
		size_t a = 0, b = 0;
		uint64_t value = 0;
	};
	Clock::time_point deadline;
	std::map<T, size_t> ids;
	std::vector<Op> program;
	unsigned width = 0, work = 0, visits = 0;

	// A difference at alpha is divisible by the product of alpha_i!.
	// Its valuation bound is monotone, so discarded indices can never
	// contribute to a retained sum. For width <= 64 each index is <= 65.
	bool multiply(Grid& a, const Grid& b) {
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
				if (v < width) result.insert(z);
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

	// Emit postorder operations and an upper bound on the monomial
	// support, including all lower exponents. The result is the last slot.
	bool emit(const T& t, Grid& grid, unsigned depth = 0) {
		if (depth > max_depth || ++visits > slots || program.size() >= slots
			|| Clock::now() >= deadline) return false;
		auto s = t.getSort();
		if (!s.isBitVector() || s.getBitVectorSize() != width) return false;
		auto k = t.getKind();
		if (k == K::CONST_BITVECTOR) {
			uint64_t value = 0;
			for (char c : t.getBitVectorValue(2)) value = value * 2 + (c - '0');
			grid.insert(Point{});
			program.push_back({k, 0, 0, value});
			return true;
		}
		if (k == K::CONSTANT) {
			auto id = ids.emplace(t, ids.size()).first->second;
			if (id >= variables) return false;
			Point unit{};
			unit[id] = 1;
			grid.insert(Point{});
			grid.insert(unit);
			program.push_back({k, id});
			return true;
		}
		auto n = t.getNumChildren();
		if (k == K::BITVECTOR_NEG && n == 1) {
			if (!emit(t[0], grid, depth + 1) || program.size() >= slots) return false;
			program.push_back({k, program.size() - 1});
			return true;
		}
		if (!supported_arity(k, n)) return false;
		if (!emit(t[0], grid, depth + 1)) return false;
		for (size_t i = 1; i < n; ++i) {
			auto a = program.size() - 1;
			Grid right;
			if (!emit(t[i], right, depth + 1) || program.size() >= slots) return false;
			if (k == K::BITVECTOR_MULT) {
				if (!multiply(grid, right)) return false;
			} else {
				grid.merge(right);
				if (grid.size() > points) return false;
			}
			program.push_back({k, a, program.size() - 1});
		}
		return true;
	}

	std::optional<bool> different(const T& a, const T& b) {
		if (!a.getSort().isBitVector()) return std::nullopt;
		width = a.getSort().getBitVectorSize();
		if (!width || width > 64) return std::nullopt;
		Grid grid, right;
		if (!emit(a, grid)) return std::nullopt;
		const auto left = program.size() - 1;
		if (!emit(b, right)) return std::nullopt;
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
