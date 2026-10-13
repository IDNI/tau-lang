// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// What the families share beyond the program model: the width a family's
// sums need, the state vectors of the reference models, the points around a
// threshold, and the step from a family's points to its instances.

#ifndef __IDNI__TAU__LINEAR_ARITH_BENCH__SUPPORT_H__
#define __IDNI__TAU__LINEAR_ARITH_BENCH__SUPPORT_H__

#include "families.h"

#include <iostream>
#include <optional>
#include <string>
#include <vector>

namespace la_bench {

/// The least n with `bound` < 2^n.
inline unsigned least_width(unsigned long long bound) {
	unsigned n = 1;
	while (n < 64 && (1ull << n) <= bound) ++n;
	return n;
}

/// 2^n - 1, the largest value of bv[n].
inline unsigned long long low_bits(unsigned n) {
	return n >= 64 ? ~0ull : (1ull << n) - 1;
}

/// Vectors with digit j in [0, sizes[j]), numbered 0..count() - 1.
class mixed_radix {
public:
	explicit mixed_radix(std::vector<unsigned> sizes)
		: sizes(std::move(sizes))
	{
		for (unsigned s : this->sizes) total *= s;
	}
	size_t count() const { return total; }
	bool fits(const std::vector<unsigned>& x) const {
		for (size_t j = 0; j < x.size(); ++j)
			if (x[j] >= sizes[j]) return false;
		return true;
	}
	size_t index(const std::vector<unsigned>& x) const {
		size_t i = 0;
		for (size_t j = x.size(); j-- > 0;) i = i * sizes[j] + x[j];
		return i;
	}
	std::vector<unsigned> at(size_t i) const {
		std::vector<unsigned> x(sizes.size());
		for (size_t j = 0; j < sizes.size(); ++j) {
			x[j] = static_cast<unsigned>(i % sizes[j]);
			i /= sizes[j];
		}
		return x;
	}
	/// Turns x into the vector numbered one higher; false, with x back at
	/// the vector numbered 0, after the last.
	bool next(std::vector<unsigned>& x) const {
		for (size_t j = 0; j < sizes.size(); ++j) {
			if (++x[j] < sizes[j]) return true;
			x[j] = 0;
		}
		return false;
	}
private:
	const std::vector<unsigned> sizes;
	size_t total = 1;
};

/// `from`, ..., `to`, counting up or down.
inline std::vector<unsigned> values_from(unsigned from, unsigned to) {
	std::vector<unsigned> out;
	for (unsigned v = from;; v = from < to ? v + 1 : v - 1) {
		out.push_back(v);
		if (v == to) return out;
	}
}

/// The points around a threshold: `values` runs from the hardest setting of
/// one knob to the easiest and `at(v)` is the point at v. The first value
/// `accepts` gives a T point and the value before it an F point; with none
/// accepted the easiest gives an F point. Returns the first accepted value.
template <typename Point, typename At, typename Accepts>
std::optional<unsigned> threshold(std::vector<Point>& out,
	const std::vector<unsigned>& values, At at, Accepts accepts)
{
	for (size_t i = 0; i < values.size(); ++i) {
		Point p = at(values[i]);
		if (!accepts(p)) continue;
		if (i > 0) out.push_back(at(values[i - 1]));
		out.push_back(std::move(p));
		return values[i];
	}
	if (!values.empty()) out.push_back(at(values.back()));
	return std::nullopt;
}

/// Each point at its least width and at 8, or at the given widths but those
/// below its least. A Point has `rd`, `knobs`, `T` and `least`;
/// `expected(p)` is its answer and `build(p, n)` its program at width n.
/// A Point whose answer depends on the width also has `own`; when set, the
/// point is built at `least` alone, a width the family took from the grid.
template <typename Point, typename Expected, typename Build>
std::vector<instance> at_widths(const grid& g, const std::string& family,
	const std::vector<Point>& points, Expected expected, Build build)
{
	std::vector<instance> out;
	size_t skipped = 0;
	for (const Point& p : points) {
		const char answer = expected(p);
		if constexpr (requires { p.own; }) if (p.own) {
			out.push_back({ p.rd, p.knobs, p.least, p.T, answer,
				build(p, p.least).formula(p.T, p.rd) });
			continue;
		}
		std::vector<unsigned> widths{ p.least };
		if (p.least < 8) widths.push_back(8);
		for (unsigned n : g.values("width", widths, widths)) {
			if (n < p.least) { ++skipped; continue; }
			out.push_back({ p.rd, p.knobs, n, p.T, answer,
				build(p, n).formula(p.T, p.rd) });
		}
	}
	if (skipped) std::cerr << "# family " << family << ": skipped "
		<< skipped << " points below their minimum width\n";
	return out;
}

} // namespace la_bench

#endif // __IDNI__TAU__LINEAR_ARITH_BENCH__SUPPORT_H__
