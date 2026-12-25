// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The regions of src/revision_rule.h over finitely many values, each listed: a
// step is a number, and a region the steps it holds. What the steps before
// played is the place a step starts from.

#ifndef __IDNI__TAU__TESTS__FINITE_REGIONS_H__
#define __IDNI__TAU__TESTS__FINITE_REGIONS_H__

#include <algorithm>
#include <cstddef>
#include <vector>

#include "revision_rule.h"

struct finite_regions : idni::tau_lang::orders_by_region<finite_regions,
	std::vector<bool>>
{
	struct step { size_t from, in, to; };
	using region = std::vector<bool>;

	std::vector<step> steps;
	std::vector<size_t> first; // some step from each place
	// Where a step has several outputs, how many values each has: a place is
	// then their values in a row, the last output counting fastest.
	std::vector<size_t> sizes;
	bool failed = false;

	// Every step from each of `places` places to each with each input.
	finite_regions(size_t places, size_t inputs) {
		for (size_t p = 0; p < places; ++p) {
			first.push_back(steps.size());
			for (size_t i = 0; i < inputs; ++i)
				for (size_t q = 0; q < places; ++q) steps.push_back({ p, i, q });
		}
	}

	size_t n() const { return steps.size(); }
	template <typename F>
	region map(F f) const {
		region x(n());
		for (size_t s = 0; s < n(); ++s) x[s] = f(s);
		return x;
	}
	// The steps for which f(from, in, to) holds.
	template <typename F>
	region where(F f) const {
		return map([&](size_t s) {
			return f(steps[s].from, steps[s].in, steps[s].to); });
	}
	template <typename F>
	region two(const region& x, const region& y, F f) const {
		return map([&](size_t s) { return f(x[s], y[s]); });
	}

	region top() const { return region(n(), true); }
	region bottom() const { return region(n(), false); }
	region conj(const region& x, const region& y) const {
		return two(x, y, [](bool a, bool b) { return a && b; }); }
	region disj(const region& x, const region& y) const {
		return two(x, y, [](bool a, bool b) { return a || b; }); }
	region minus(const region& x, const region& y) const {
		return two(x, y, [](bool a, bool b) { return a && !b; }); }
	bool empty(const region& x) const {
		return std::ranges::none_of(x, [](bool b) { return b; }); }
	region later(const region& x) const {
		return map([&](size_t s) { return x[first[steps[s].to]]; });
	}
	template <typename Same>
	region over(const region& x, bool some, Same same) const {
		return map([&](size_t s) {
			for (size_t o = 0; o < n(); ++o)
				if (same(steps[s], steps[o]) && x[o] == some) return some;
			return !some; });
	}
	region outputs(const region& x, bool some) const {
		return over(x, some, [](const step& a, const step& b) {
			return a.from == b.from && a.in == b.in; });
	}
	size_t step_outputs() const { return sizes.empty() ? 1 : sizes.size(); }
	// The place `to` with the value of output i left out.
	size_t others(size_t to, size_t i) const {
		if (sizes.empty()) return 0;
		size_t below = 1;
		for (size_t j = i + 1; j < sizes.size(); ++j) below *= sizes[j];
		return to - to / below % sizes[i] * below;
	}
	region output(const region& x, size_t i, bool some) const {
		return over(x, some, [&](const step& a, const step& b) {
			return a.from == b.from && a.in == b.in
				&& others(a.to, i) == others(b.to, i); });
	}
	region other(const region& x, size_t i) const {
		return over(x, true, [&](const step& a, const step& b) {
			return a.from == b.from && a.in == b.in && a.to != b.to
				&& others(a.to, i) == others(b.to, i); });
	}
	size_t past_outputs() const { return step_outputs(); }
	size_t past_of(size_t i) const { return i; }
	region past(const region& x, size_t i) const {
		return over(x, true, [&](const step& a, const step& b) {
			return a.in == b.in && a.to == b.to
				&& others(a.from, i) == others(b.from, i); });
	}
	region inputs(const region& x, bool some) const {
		return over(x, some, [](const step& a, const step& b) {
			return a.from == b.from; });
	}

	void tick() const {}
};

#endif // __IDNI__TAU__TESTS__FINITE_REGIONS_H__
