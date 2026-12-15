// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef IDNI_TAU_BV_OBSERVER_H
#define IDNI_TAU_BV_OBSERVER_H

#include "bv_observer_basis.h"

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
};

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
	auto b = plan::reduction::basis(std::move(profiles), p.width, n);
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
			if (plan::reduction::valuation(v[b[i].index], p.width) < b[i].order) return {};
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
