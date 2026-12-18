// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef IDNI_TAU_BV_RECURRENCE_H
#define IDNI_TAU_BV_RECURRENCE_H

#include "boolean_algebras/bv/bv_ba.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace idni::tau_lang {

/** An opt-in, total, one-step affine recurrence over wrapping words.
 * Compile a fresh get_spec_as_written tree in its original context. The
 * result owns its coefficients. No interpreter state or tree survives.
 * All field values and weights are exact-width binary strings, MSB first.
 * An empty optional is a refusal and gives no logical verdict.
 */
class bv_recurrence {
public:
	using fields = std::map<std::string, std::string>;
	struct invariant_result {
		bool holds;
		// On failure, replay through this tick with zero inputs except
		// for a single arithmetic one at tick 1 on the named stream.
		size_t tick = 0;
		std::optional<std::string> pulse = {};
	};

	template<NodeType node>
	static std::optional<bv_recurrence> compile(tref spec);

	/// Tick zero consumes no input.
	fields initial() const { return encode(seed); }
	std::optional<fields> next(const fields& state, const fields& inputs) const;
	/// Endpoint only. Repeat the same input for count transitions.
	std::optional<fields> advance(const fields& state, const fields& inputs,
		std::uint64_t count) const;
	/// Does weights * state == target hold at all ticks for all inputs?
	std::optional<invariant_result> check(const fields& weights,
		const std::string& target) const;

private:
	friend class bv_observer;
	friend class bv_monitor;
	struct reduction;
	bv_recurrence() = default;
	static constexpr size_t max_vars = 32, max_width = 384;

	// Reduction to the low w bits commutes with +, - and *. Work modulo
	// 2^384, or 2^64 for narrow dot products, observing only those w bits.
	struct word {
		std::array<std::uint32_t, max_width / 32> a{};
		word() = default;
		explicit word(std::uint64_t v) {
			a[0] = static_cast<std::uint32_t>(v);
			a[1] = static_cast<std::uint32_t>(v >> 32);
		}
		std::uint64_t low() const { return (std::uint64_t(a[1]) << 32) | a[0]; }
		explicit word(const std::string& s) {
			for (size_t i = 0; i < s.size(); ++i)
				a[i/32] |= std::uint32_t(s[s.size()-1-i] == '1') << (i%32);
		}
		std::string bits(size_t width) const {
			std::string s(width, '0');
			for (size_t j = 0; j < width; ++j)
				s[width-1-j] += (a[j/32] >> (j%32)) & 1u;
			return s;
		}
		bool odd() const { return a[0] & 1u; }
		bool nonzero(size_t w) const {
			for (size_t i = 0; i < w/32; ++i)
				if (a[i]) return true;
			return w%32 && (a[w/32] & ((std::uint32_t(1) << (w%32)) - 1));
		}
		friend word operator+(word x, const word& y) {
			std::uint64_t carry = 0;
			for (size_t i = 0; i < x.a.size(); ++i) {
				carry += std::uint64_t(x.a[i]) + y.a[i];
				x.a[i] = std::uint32_t(carry);
				carry >>= 32;
			}
			return x;
		}
		friend word operator-(word x, const word& y) {
			std::uint64_t borrow = 0;
			for (size_t i = 0; i < x.a.size(); ++i) {
				auto prev = x.a[i];
				auto sub = y.a[i] + borrow;
				x.a[i] = std::uint32_t(prev - sub);
				borrow = prev < sub;
			}
			return x;
		}
		friend word operator*(const word& x, const word& y) {
			word z;
			for (size_t i = 0; i < x.a.size(); ++i) if (x.a[i]) {
				std::uint64_t carry = 0;
				for (size_t j = 0; j+i < x.a.size(); ++j) {
					// (2^32-1)^2 + 2(2^32-1) fits in 64 bits.
					carry += std::uint64_t(x.a[i]) * y.a[j] + z.a[i+j];
					z.a[i+j] = std::uint32_t(carry);
					carry >>= 32;
				}
			}
			return z;
		}
	};

	using row = std::vector<word>;
	using matrix = std::vector<row>;
	using columns = std::map<std::string, size_t>;
	enum class relation { eq, ne, lt, le };
	struct condition {
		relation op;
		row lhs, rhs; // [previous state | current inputs | constant]
	};
	// Only the monitor may consume a conditional. A public recurrence
	// must never lose a guard and become an unconditional update.
	template<NodeType node>
	static std::optional<bv_recurrence> parse(tref spec, std::vector<condition>* guard);
	size_t width = 0;
	columns state_ids, input_ids;
	row seed;
	matrix step; // [A | B | c] after elimination

	bool solve();
	static word inverse(const word& a, size_t width) {
		// For an odd pivot a, 1 - a*u*(2-a*u) = (1-a*u)^2.
		word u(1);
		for (size_t bits = 1; bits < width; bits *= 2)
			u = u * (word(2) - a * u);
		return u;
	}
	static bool valid(const std::string& s, size_t width) {
		return s.size() == width && s.find_first_not_of("01") == std::string::npos;
	}
	static bool decode(const fields& src, const columns& ids, row& dst, size_t width) {
		if (src.size() != ids.size()) return false;
		const auto base = dst.size();
		dst.resize(base + ids.size());
		for (const auto& [name, i] : ids) {
			auto p = src.find(name);
			if (p == src.end() || !valid(p->second, width)) return false;
			dst[base+i] = word(p->second);
		}
		return true;
	}
	fields encode(const row& x) const {
		fields result;
		for (const auto& [name, i] : state_ids)
			result.emplace(name, x[i].bits(width));
		return result;
	}
	// For w <= 64 the low w bits factor through unsigned 64-bit arithmetic.
	static word dot(const row& x, const row& y, size_t w) {
		if (w <= 64) {
			std::uint64_t sum = 0;
			for (size_t i = 0; i < x.size(); ++i) sum += x[i].low() * y[i].low();
			return word(sum);
		}
		word total;
		for (size_t i = 0; i < x.size(); ++i) total = total + x[i] * y[i];
		return total;
	}
	static row apply(const matrix& m, const row& x, size_t w) {
		row y;
		y.reserve(m.size());
		for (const auto& r : m) y.push_back(dot(r, x, w));
		return y;
	}
	// With z = x - seed, the recurrence is z' = A z + B u + reset_drift().
	row reset_drift() const {
		row x = seed;
		x.resize(seed.size() + input_ids.size());
		x.emplace_back(1);
		auto drift = apply(step, x, width);
		for (size_t i = 0; i < seed.size(); ++i) drift[i] = drift[i] - seed[i];
		return drift;
	}
	static row left(const row& x, const matrix& m, size_t w) {
		row y(m.front().size());
		if (w <= 64) {
			for (size_t j = 0; j < y.size(); ++j) {
				std::uint64_t sum = 0;
				for (size_t i = 0; i < x.size(); ++i) sum += x[i].low() * m[i][j].low();
				y[j] = word(sum);
			}
			return y;
		}
		for (size_t i = 0; i < x.size(); ++i)
			for (size_t j = 0; j < y.size(); ++j) y[j] = y[j] + x[i] * m[i][j];
		return y;
	}
};

inline bool bv_recurrence::solve() {
	const auto n = seed.size();
	// M x' = P x + Q u + b. Require a surviving lag in each equation
	// on both sides of elimination to keep the warm-up boundary explicit.
	auto has_lag = [&](const row& r) {
		for (size_t j = n; j < 2*n; ++j)
			if (r[j].nonzero(width)) return true;
		return false;
	};
	for (auto& r : step) {
		if (!has_lag(r)) return false;
		for (size_t j = n; j < r.size(); ++j) r[j] = word() - r[j];
	}
	for (size_t i = 0; i < n; ++i) {
		size_t p = i;
		while (p < n && !step[p][i].odd()) ++p;
		if (p == n) return false;
		if (p != i) step[i].swap(step[p]);
		if ((step[i][i] - word(1)).nonzero(width)) {
			const auto u = inverse(step[i][i], width);
			for (auto& v : step[i]) v = v * u;
		}
		for (size_t k = 0; k < n; ++k) if (k != i) {
			auto factor = step[k][i];
			if (!factor.nonzero(width)) continue;
			for (size_t j = i; j < step[k].size(); ++j)
				step[k][j] = step[k][j] - factor * step[i][j];
		}
	}
	for (auto& r : step) {
		if (!has_lag(r)) return false;
		r.erase(r.begin(), r.begin()+row::difference_type(n));
	}
	return true;
}

inline std::optional<bv_recurrence::fields> bv_recurrence::next(
	const fields& state, const fields& inputs) const {
	row x;
	if (!decode(state, state_ids, x, width) || !decode(inputs, input_ids, x, width)) return {};
	x.emplace_back(1);
	return encode(apply(step, x, width));
}

inline std::optional<bv_recurrence::fields> bv_recurrence::advance(
	const fields& state, const fields& inputs, std::uint64_t count) const {
	row x, fixed(seed.size());
	if (!decode(state, state_ids, x, width) || !decode(inputs, input_ids, fixed, width)) return {};
	fixed.emplace_back(1);
	x.emplace_back(1);
	// Homogeneous coordinates for x -> A*x + (B*u+c), with fixed u.
	const size_t n = seed.size();
	matrix power = step;
	for (auto& r : power) {
		auto offset = dot(r, fixed, width);
		r.resize(n+1);
		r[n] = offset;
	}
	power.emplace_back(n+1);
	power.back().back() = word(1);
	for (; count; count >>= 1) {
		if (count & 1) x = apply(power, x, width);
		if (count == 1) break;
		matrix square;
		for (const auto& r : power) square.push_back(left(r, power, width));
		power.swap(square);
	}
	return encode(x);
}

inline std::optional<bv_recurrence::invariant_result> bv_recurrence::check(
	const fields& weights, const std::string& target) const {
	row r;
	if (!decode(weights, state_ids, r, width) || !valid(target, width)) return {};
	if ((dot(r, seed, width) - word(target)).nonzero(width)) return invariant_result{false};
	const size_t n = seed.size();
	const auto drift = reset_drift();
	// r = L*A^j. Test the zero-input drift before the independent
	// impulses. Cayley-Hamilton over Z/(2^w) covers all later powers.
	for (size_t j = 0; j < n; ++j) {
		if (dot(r, drift, width).nonzero(width)) return invariant_result{false, j+1};
		auto product = left(r, step, width);
		for (const auto& [name, k] : input_ids)
			if (product[n+k].nonzero(width)) return invariant_result{false, j+1, name};
		product.resize(n);
		r.swap(product);
	}
	return invariant_result{true};
}

} // namespace idni::tau_lang

#include "bv_recurrence.tmpl.h"
#endif
