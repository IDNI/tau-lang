// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef IDNI_TAU_BV_OBSERVER_H
#define IDNI_TAU_BV_OBSERVER_H

#include "bv_recurrence.h"
#include <bit>

namespace idni::tau_lang {

/** Stream one fixed modular linear observation of a compiled recurrence.
 * Start at initial() and pass only this observer's memory to next().
 * The current value is already emitted and need not be retained.
 */
class bv_observer {
public:
	using fields = bv_recurrence::fields;
	using memory = std::vector<std::uint8_t>;
	struct sample {
		std::string value;
		memory state;
	};
	static std::optional<bv_observer> compile(const bv_recurrence& plan,
		const fields& weights);
	size_t state_bits() const { return bits; }
	sample initial() const { return {reset, memory((bits+7)/8)}; }
	std::optional<sample> next(const memory& state, const fields& inputs) const;

private:
	using plan = bv_recurrence;
	using word = plan::word;
	using row = plan::row;
	using matrix = plan::matrix;

	bv_observer() = default;
	size_t width = 0, bits = 0;
	std::string reset;
	plan::columns input_ids;
	std::vector<size_t> sizes;
	row output;
	matrix update;

	// Each pivot is exactly 2^order. Every entry of its profile is
	// divisible by the same power, including the extra shift coordinate.
	struct pivot {
		size_t index, order;
		row profile;
		word reduce(row& v) const;
	};
	static word quotient(const word& x, size_t order);
	static size_t valuation(const word& x, size_t width);
	static std::vector<pivot> basis(matrix profiles, size_t width);
};

inline size_t bv_observer::valuation(const word& x, size_t width) {
	for (size_t i = 0; 32*i < width; ++i)
		if (x.a[i]) return std::min(width, 32*i + size_t(std::countr_zero(x.a[i])));
	return width;
}

// The caller has established divisibility. Only the low width-order
// bits of the quotient are significant.
inline bv_observer::word bv_observer::quotient(const word& x, size_t order) {
	word y;
	const size_t shift = order%32;
	for (size_t j = order/32; j < x.a.size(); ++j) {
		y.a[j-order/32] = x.a[j] >> shift;
		if (shift && j+1 < x.a.size())
			y.a[j-order/32] |= x.a[j+1] << (32-shift);
	}
	return y;
}

inline bv_observer::word bv_observer::pivot::reduce(row& v) const {
	const auto q = quotient(v[index], order);
	for (size_t i = 0; i < v.size(); ++i) v[i] = v[i] - q * profile[i];
	return q;
}

inline std::vector<bv_observer::pivot> bv_observer::basis(
	matrix profiles, size_t width) {
	std::vector<pivot> result;
	while (!profiles.empty()) {
		size_t order = width, index = 0, which = 0;
		for (size_t i = 0; i < profiles.size() && order; ++i)
			for (size_t j = 0; j+1 < profiles[i].size(); ++j) {
				const auto e = valuation(profiles[i][j], width);
				if (e >= order) continue;
				order = e;
				index = j;
				which = i;
				if (!order) break;
			}
		if (order == width) break;
		auto v = std::move(profiles[which]);
		if (which+1 < profiles.size()) profiles[which] = std::move(profiles.back());
		profiles.pop_back();
		const auto u = plan::inverse(quotient(v[index], order), width-order);
		for (auto& x : v) x = u * x;
		auto& p = result.emplace_back(pivot{index, order, std::move(v)});
		for (auto& other : profiles) p.reduce(other);
	}
	return result;
}

inline std::optional<bv_observer> bv_observer::compile(
	const bv_recurrence& p, const fields& weights) {
	row r;
	if (!plan::decode(weights, p.state_ids, r, p.width)) return {};
	bv_observer o;
	o.width = p.width;
	o.input_ids = p.input_ids;
	const size_t n = p.seed.size(), m = p.input_ids.size();
	const auto initial = plan::dot(r, p.seed, p.width);
	o.reset = initial.bits(p.width);

	// Center at the reset. H[j] = L A^j [B | A seed + c - seed].
	row x = p.seed;
	x.resize(n+m);
	x.emplace_back(1);
	auto drift = plan::apply(p.step, x, p.width);
	for (size_t i = 0; i < n; ++i) drift[i] = drift[i] - p.seed[i];
	matrix h;
	for (size_t j = 0; j <= 2*n; ++j) {
		auto t = plan::left(r, p.step, p.width);
		auto& response = h.emplace_back(t.begin()+row::difference_type(n), t.end());
		response.back() = plan::dot(r, drift, p.width);
		t.resize(n);
		r.swap(t);
	}

	// One profile per input or drift, for each possible age below n.
	// Coordinate zero concerns the NEXT tick. The extra entry lets us
	// advance a profile without computing the characteristic polynomial.
	matrix profiles;
	for (size_t age = 0; age < n; ++age)
		for (size_t k = 0; k <= m; ++k) {
			auto& v = profiles.emplace_back(n+1);
			for (size_t i = 0; i <= n; ++i) v[i] = h[age+1+i][k];
		}
	auto b = basis(std::move(profiles), p.width);
	const size_t rank = b.size();
	o.update.assign(rank, row(rank+m+1));
	for (const auto& a : b) {
		o.output.push_back(a.profile.front());
		o.sizes.push_back(p.width-a.order);
		o.bits += o.sizes.back();
	}
	o.output.insert(o.output.end(), h[0].begin(), h[0].end());
	o.output.back() = o.output.back() + initial;

	// Encode each shifted basis vector and each fresh impulse. Require
	// exact reconstruction, even when the basis is empty.
	for (size_t j = 0; j < rank+m+1; ++j) {
		row v(n);
		for (size_t i = 0; i < n; ++i)
			v[i] = j < rank ? b[j].profile[i+1] : h[1+i][j-rank];
		for (size_t i = 0; i < rank; ++i) {
			if (valuation(v[b[i].index], p.width) < b[i].order) return {};
			o.update[i][j] = b[i].reduce(v);
		}
		for (const auto& a : v) if (a.nonzero(p.width)) return {};
	}
	return o;
}

inline std::optional<bv_observer::sample> bv_observer::next(
	const memory& state, const fields& inputs) const {
	if (state.size() != (bits+7)/8 || (bits%8 && state.back() >> (bits%8)))
		return {};
	row x;
	x.reserve(sizes.size()+input_ids.size()+1);
	size_t offset = 0;
	for (auto size : sizes) {
		auto& a = x.emplace_back();
		for (size_t j = 0; j < size; ++j, ++offset)
			a.a[j/32] |= std::uint32_t((state[offset/8] >> (offset%8)) & 1) << (j%32);
	}
	if (!plan::decode(inputs, input_ids, x, width)) return {};
	x.emplace_back(1);
	sample result{plan::dot(output, x, width).bits(width), memory(state.size())};
	offset = 0;
	for (size_t i = 0; i < update.size(); ++i) {
		auto a = plan::dot(update[i], x, width);
		for (size_t j = 0; j < sizes[i]; ++j, ++offset)
			result.state[offset/8] |= ((a.a[j/32] >> (j%32)) & 1u) << (offset%8);
	}
	return result;
}

} // namespace idni::tau_lang
#endif
