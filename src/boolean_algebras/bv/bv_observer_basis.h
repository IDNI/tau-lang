// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef IDNI_TAU_BV_OBSERVER_BASIS_H
#define IDNI_TAU_BV_OBSERVER_BASIS_H

#include "bv_recurrence.h"
#include <bit>

namespace idni::tau_lang {

struct bv_recurrence::reduction {
	// Each pivot is exactly 2^order. Every entry of its profile is
	// divisible by the same power, within the pivot prefix.
	struct pivot {
		size_t index, order;
		row profile;
		word reduce(row& v) const;
	};
	static word quotient(const word& x, size_t order);
	static size_t valuation(const word& x, size_t width);
	static std::vector<pivot> basis(matrix profiles, size_t width, size_t prefix);
};

inline size_t bv_recurrence::reduction::valuation(const word& x, size_t width) {
	for (size_t i = 0; 32*i < width; ++i)
		if (x.a[i]) return std::min(width, 32*i + size_t(std::countr_zero(x.a[i])));
	return width;
}

// The caller has established divisibility. Only the low width-order
// bits of the quotient are significant.
inline bv_recurrence::word bv_recurrence::reduction::quotient(const word& x, size_t order) {
	word y;
	const size_t shift = order%32;
	for (size_t j = order/32; j < x.a.size(); ++j) {
		y.a[j-order/32] = x.a[j] >> shift;
		if (shift && j+1 < x.a.size())
			y.a[j-order/32] |= x.a[j+1] << (32-shift);
	}
	return y;
}

inline bv_recurrence::word bv_recurrence::reduction::pivot::reduce(row& v) const {
	const auto q = quotient(v[index], order);
	for (size_t i = 0; i < v.size(); ++i) v[i] = v[i] - q * profile[i];
	return q;
}

// Pivot only on the prefix. Apply the same row operations to every
// trailing coordinate so it carries a lift of the reduced row.
inline std::vector<bv_recurrence::reduction::pivot> bv_recurrence::reduction::basis(
	matrix profiles, size_t width, size_t prefix) {
	std::vector<pivot> result;
	while (!profiles.empty()) {
		size_t order = width, index = 0, which = 0;
		for (size_t i = 0; i < profiles.size() && order; ++i)
			for (size_t j = 0; j < prefix; ++j) {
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
		const auto u = inverse(quotient(v[index], order), width-order);
		for (auto& x : v) x = u * x;
		auto& p = result.emplace_back(pivot{index, order, std::move(v)});
		for (auto& other : profiles) p.reduce(other);
	}
	return result;
}

} // namespace idni::tau_lang
#endif
