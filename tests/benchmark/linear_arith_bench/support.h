// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// What the families share beyond the program model: the width a family's
// sums need, the state vectors of the reference models, the points around a
// threshold, the step from a family's points to its instances, and the
// conditions a parametric instance expects with the step to those instances.

#ifndef __IDNI__TAU__LINEAR_ARITH_BENCH__SUPPORT_H__
#define __IDNI__TAU__LINEAR_ARITH_BENCH__SUPPORT_H__

#include "families.h"

#include <algorithm>
#include <functional>
#include <iostream>
#include <optional>
#include <stdexcept>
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

/// A term over the parameter of a parametric instance at width n: its Tau
/// text and its value at each value of the parameter, wrapping mod 2^n as
/// bv[n] does.
struct param_term {
	std::string text;
	std::function<unsigned long long(unsigned long long)> at;
	unsigned width;
};

/// A condition over the parameter: its Tau text and its truth at each value.
struct param_cond {
	std::string text;
	std::function<bool(unsigned long long)> at;
};

/// The parameter `name` of type bv[n], as the program writes it.
inline param_term parameter_term(const std::string& name, unsigned n) {
	return { name + ":bv[" + std::to_string(n) + "]",
		[](unsigned long long v) { return v; }, n };
}

/// The constant `value` of type bv[n]; throws when it does not fit.
inline param_term constant_term(unsigned long long value, unsigned n) {
	if (value > low_bits(n)) throw std::logic_error(std::to_string(value)
		+ " does not fit bv[" + std::to_string(n) + "]");
	return { "{ " + std::to_string(value) + " }:bv[" + std::to_string(n)
		+ "]", [value](unsigned long long) { return value; }, n };
}

namespace detail {

using value_op = unsigned long long (*)(unsigned long long,
	unsigned long long);

inline param_term combine(const std::string& text, param_term a,
	param_term b, value_op op)
{
	const unsigned long long mask = low_bits(a.width);
	return { text, [x = std::move(a.at), y = std::move(b.at), op, mask](
		unsigned long long v) { return op(x(v), y(v)) & mask; }, a.width };
}

using order_op = bool (*)(unsigned long long, unsigned long long);

inline param_cond compare(const std::string& sign, param_term a,
	param_term b, order_op op)
{
	return { "(" + a.text + " " + sign + " " + b.text + ")",
		[x = std::move(a.at), y = std::move(b.at), op](unsigned long long v) {
			return op(x(v), y(v)); } };
}

} // namespace detail

inline param_term operator+(param_term a, param_term b) {
	const std::string text = "(" + a.text + " + " + b.text + ")";
	return detail::combine(text, std::move(a), std::move(b),
		[](unsigned long long x, unsigned long long y) { return x + y; });
}

inline param_term operator+(param_term a, unsigned long long c) {
	const unsigned n = a.width;
	return std::move(a) + constant_term(c, n);
}

inline param_term operator+(unsigned long long c, param_term a) {
	const unsigned n = a.width;
	return constant_term(c, n) + std::move(a);
}

inline param_term operator-(param_term a, param_term b) {
	const std::string text = "(" + a.text + " - " + b.text + ")";
	return detail::combine(text, std::move(a), std::move(b),
		[](unsigned long long x, unsigned long long y) { return x - y; });
}

inline param_term operator-(param_term a, unsigned long long c) {
	const unsigned n = a.width;
	return std::move(a) - constant_term(c, n);
}

/// The constant multiple; 1 a is a itself.
inline param_term operator*(unsigned long long c, param_term a) {
	if (c == 1) return a;
	param_term k = constant_term(c, a.width);
	const std::string text = "(" + k.text + " * " + a.text + ")";
	return detail::combine(text, std::move(k), std::move(a),
		[](unsigned long long x, unsigned long long y) { return x * y; });
}

/// The shift right by a constant; by 0 a itself.
inline param_term operator>>(param_term a, unsigned shift) {
	if (shift == 0) return a;
	param_term s = constant_term(shift, a.width);
	const std::string text = "(" + a.text + " >> " + s.text + ")";
	return detail::combine(text, std::move(a), std::move(s),
		[](unsigned long long x, unsigned long long y) { return x >> y; });
}

inline param_term minimum(param_term a, unsigned long long c) {
	param_term k = constant_term(c, a.width);
	const std::string text = "min(" + a.text + ", " + k.text + ")";
	return detail::combine(text, std::move(a), std::move(k),
		[](unsigned long long x, unsigned long long y) {
			return std::min(x, y); });
}

inline param_term maximum(param_term a, unsigned long long c) {
	param_term k = constant_term(c, a.width);
	const std::string text = "max(" + a.text + ", " + k.text + ")";
	return detail::combine(text, std::move(a), std::move(k),
		[](unsigned long long x, unsigned long long y) {
			return std::max(x, y); });
}

inline param_cond operator<=(param_term a, param_term b) {
	return detail::compare("<=", std::move(a), std::move(b),
		[](unsigned long long x, unsigned long long y) { return x <= y; });
}

inline param_cond operator<(param_term a, param_term b) {
	return detail::compare("<", std::move(a), std::move(b),
		[](unsigned long long x, unsigned long long y) { return x < y; });
}

inline param_cond operator==(param_term a, param_term b) {
	return detail::compare("=", std::move(a), std::move(b),
		[](unsigned long long x, unsigned long long y) { return x == y; });
}

inline param_cond operator<=(param_term a, unsigned long long c) {
	const unsigned n = a.width;
	return std::move(a) <= constant_term(c, n);
}

inline param_cond operator<=(unsigned long long c, param_term a) {
	const unsigned n = a.width;
	return constant_term(c, n) <= std::move(a);
}

inline param_cond operator<(param_term a, unsigned long long c) {
	const unsigned n = a.width;
	return std::move(a) < constant_term(c, n);
}

inline param_cond operator<(unsigned long long c, param_term a) {
	const unsigned n = a.width;
	return constant_term(c, n) < std::move(a);
}

inline param_cond operator==(param_term a, unsigned long long c) {
	const unsigned n = a.width;
	return std::move(a) == constant_term(c, n);
}

inline param_cond operator&&(param_cond a, param_cond b) {
	return { "(" + a.text + " && " + b.text + ")",
		[x = std::move(a.at), y = std::move(b.at)](unsigned long long v) {
			return x(v) && y(v); } };
}

inline param_cond operator||(param_cond a, param_cond b) {
	return { "(" + a.text + " || " + b.text + ")",
		[x = std::move(a.at), y = std::move(b.at)](unsigned long long v) {
			return x(v) || y(v); } };
}

inline param_cond truth(bool holds) {
	return { holds ? "T" : "F", [holds](unsigned long long) { return holds; } };
}

/// The conjunction of `parts`, T for none.
inline param_cond all_of(std::vector<param_cond> parts) {
	if (parts.empty()) return truth(true);
	param_cond out = std::move(parts.front());
	for (size_t i = 1; i < parts.size(); ++i)
		out = std::move(out) && std::move(parts[i]);
	return out;
}

/// The disjunction of `parts`, F for none.
inline param_cond any_of(std::vector<param_cond> parts) {
	if (parts.empty()) return truth(false);
	param_cond out = std::move(parts.front());
	for (size_t i = 1; i < parts.size(); ++i)
		out = std::move(out) || std::move(parts[i]);
	return out;
}

/// A condition that, over the values 0..holds.size() - 1, is true exactly
/// at those v with holds[v] set: the runs of them, as `(a <= p) && (p <= b)`
/// joined by `||`, a run's bound at either end of the range left out.
inline param_cond tabulated(const param_term& p,
	const std::vector<char>& holds)
{
	if (std::ranges::all_of(holds, [](char h) { return h != 0; }))
		return truth(true);
	const unsigned long long last = holds.size() - 1;
	std::vector<param_cond> runs;
	for (unsigned long long a = 0; a <= last; ++a) {
		if (!holds[a]) continue;
		unsigned long long b = a;
		while (b < last && holds[b + 1]) ++b;
		runs.push_back(a == b ? p == a : a == 0 ? p <= b
			: b == last ? a <= p : (a <= p) && (p <= b));
		a = b;
	}
	return any_of(std::move(runs));
}

/// What a parametric point expects at a width: its parameter ranges over
/// 0..top, and the formula holds exactly where `condition` does. Set in
/// `looked_up`, a value whose answer came from the reference model.
struct open_answer {
	unsigned long long top;
	param_cond condition;
	std::vector<char> looked_up;   // empty when none did
};

/// The widths a parametric point is built at: its least, or the given widths
/// but those below its least, which count in `skipped`; a Point whose width
/// is its own (`own` set) at its least alone.
template <typename Point>
std::vector<unsigned> open_widths(const grid& g, const Point& p,
	size_t& skipped)
{
	if constexpr (requires { p.own; }) if (p.own) return { p.least };
	std::vector<unsigned> out;
	for (unsigned n : g.values("width", { p.least }, { p.least }))
		if (n < p.least) ++skipped;
		else out.push_back(n);
	return out;
}

/// The parametric instances of `points`, open in the parameter `name`. A
/// Point has `rd`, `knobs`, `T` and `least`; `answer(p, n)` is its
/// open_answer and `build(p, n)` its program at width n.
template <typename Point, typename Answer, typename Build>
std::vector<instance> open_at_widths(const grid& g, const std::string& family,
	const std::string& name, const std::vector<Point>& points, Answer answer,
	Build build)
{
	std::vector<instance> out;
	size_t skipped = 0;
	for (const Point& p : points)
		for (unsigned n : open_widths(g, p, skipped)) {
			const open_answer a = answer(p, n);
			out.push_back({ p.rd, p.knobs, n, p.T, '-',
				build(p, n).formula(p.T, p.rd), name, a.top,
				a.top < low_bits(n) ? (parameter_term(name, n) <= a.top).text
					: "", a.condition.text });
		}
	if (skipped) std::cerr << "# family " << family << ": skipped "
		<< skipped << " parametric points below their minimum width\n";
	return out;
}

/// Each parametric point's condition beside `reference(p, v)`, the reference
/// model with the parameter at v, at every value v of its range, at the
/// widths open_at_widths builds it at.
template <typename Point, typename Answer, typename Reference>
std::vector<validation> validate_open(const grid& g, const std::string& name,
	const std::vector<Point>& points, Answer answer, Reference reference)
{
	std::vector<validation> out;
	size_t skipped = 0;
	for (const Point& p : points)
		for (unsigned n : open_widths(g, p, skipped)) {
			const open_answer a = answer(p, n);
			for (unsigned long long v = 0;; ++v) {
				out.push_back({ p.rd, p.knobs + ";bv=" + std::to_string(n)
					+ ";" + name + "=" + std::to_string(v), p.T,
					a.condition.at(v) ? 'T' : 'F', reference(p, v), false,
					!a.looked_up.empty() && a.looked_up[v] });
				if (v == a.top) break;
			}
		}
	return out;
}

} // namespace la_bench

#endif // __IDNI__TAU__LINEAR_ARITH_BENCH__SUPPORT_H__
