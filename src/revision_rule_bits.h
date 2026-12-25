// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The regions of revision_rule.h over values that are bits: each is a BDD over
// the bits of the values of a step and of the steps before it. Values of an atomless
// Boolean algebra are read through the cells of their Venn diagram (set_cells.h), a bit
// for each cell that says whether it is empty.
//
// Where no input is read, many steps are one relation between the values before
// them and the values they end with, and two of these put together make twice as
// many steps. So a counter over 32 bits is followed to its end in 32 rounds. The same
// holds where inputs are read and leave one step each: the inputs alone choose the way.

#ifndef __IDNI__TAU__REVISION_RULE_BITS_H__
#define __IDNI__TAU__REVISION_RULE_BITS_H__

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <ranges>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

#include "revision_rule.h"
#include "set_cells.h"

namespace idni::tau_lang {

/// What a region of either kind is made of: the operations that need no order.
struct step_regions {
	using region = data_bdd::id;
	struct stream {
		bool input;
		size_t bits;
		/// whether the highest bit says that a number is below 0
		bool below_0 = false;
		/// whether the bits number values that are only compared for equality: the
		/// numbers say nothing of their order, and the last ones stand for any
		/// values that no constant names
		bool numbered = false;
	};
	/// Values of an atomless algebra that comparisons relate to each other: constants,
	/// then those of `slots` (stream, steps back), and one more that no rule reads.
	struct set_values {
		set_cells cells;
		size_t constants;
		std::vector<std::pair<size_t, size_t>> slots;

		size_t spare() const { return constants + slots.size(); }
		size_t value(size_t s, size_t k) const {
			return constants + static_cast<size_t>(std::ranges::find(slots,
				std::pair{ s, k }) - slots.begin());
		}
		size_t size() const { return cells.cells(set_cells::outputs); }
		uint32_t var(size_t c) const { return cells.var(set_cells::outputs, c); }
		bool is_empty(size_t c) const { return cells.empty[c % cells.empty.size()]; }
	};

	data_bdd& bdd;
	/// a stream whose values stand in `sets` has no bits
	const std::vector<stream> streams;
	/// how many steps back a step reads, and how many values of each stream lie
	/// between two copies of a step
	const size_t depth, apart = depth + 1;
	/// the variable of a bit of a stream so many steps back
	const std::function<uint32_t(size_t, size_t, size_t)> var;
	const std::vector<set_values> sets;
	bool failed = false;

	step_regions(data_bdd& bdd, std::vector<stream> of, size_t depth,
		std::function<uint32_t(size_t, size_t, size_t)> var,
		std::vector<set_values> sets = {}, size_t copies = 1)
		: bdd(bdd), streams(std::move(of)), depth(depth), var(std::move(var)),
			sets(std::move(sets)), steps(copies * apart)
	{
		for (size_t s = 0; s < streams.size(); ++s)
			if (!streams[s].input) outs.push_back(s);
		// a cell of the constants has some part, and no other cell has
		for (const set_values& g : this->sets)
			for (size_t c = g.cells.empty.size(); c--; ) {
				const region part = some_cell(g, [&](size_t p) {
					return p % g.cells.empty.size() == c; });
				all = conj(g.is_empty(c) ? bdd.neg(part) : part, all);
			}
	}

	region top() const { return all; }
	region bottom() const { return data_bdd::F; }
	region conj(region x, region y) { return check(bdd.conj(x, y)); }
	region disj(region x, region y) { return check(bdd.disj(x, y)); }
	region neg(region x) { return conj(all, bdd.neg(x)); }
	region minus(region x, region y) { return conj(x, bdd.neg(y)); }
	bool empty(region x) const { return x == data_bdd::F; }
	region later(region x) {
		return moved(x, [&](size_t, size_t k) {
			return k % apart ? k - 1 : k; });
	}
	region inputs(region x, bool some) {
		return over(x, some, [&](size_t s, size_t k) {
			return !k && streams[s].input; });
	}
	region outputs(region x, bool some) {
		return over(x, some, [&](size_t s, size_t k) {
			return !k && !streams[s].input; });
	}
	size_t step_outputs() const { return outs.size(); }
	region output(region x, size_t i, bool some) { return at(x, i, 0, some); }
	region other(region x, size_t i) {
		for (const set_values& g : sets) {
			const size_t own = g.value(outs[i], 0);
			if (own != g.spare()) return beside(x, g, own, [&](size_t c) {
				return (c >> own & 1) != (c >> g.spare() & 1); });
		}
		region out = data_bdd::F;
		for (size_t b = 0; b < streams[outs[i]].bits; ++b) {
			// a value that has another bit here
			const uint32_t v = var(outs[i], 0, b);
			std::vector<bool> rest = bits([&](size_t s, size_t k) {
				return !k && s == outs[i]; });
			rest[v] = false;
			const region y = bdd.quantify(x, rest, true);
			std::vector<bool> own(rest.size());
			own[v] = true;
			auto with = [&](bool one) {
				return bdd.quantify(bdd.conj(y, bdd.var(v, one)), own, true); };
			out = disj(out, bdd.ite(bdd.var(v), with(false), with(true)));
		}
		return out;
	}
	size_t past_outputs() const { return outs.size() * depth; }
	size_t past_of(size_t i) const { return i / depth; }
	region past(region x, size_t i) {
		return at(x, i / depth, i % depth + 1, true); }

	/// The steps of @p x whose outputs come first in the order of choice, for the same
	/// values before and inputs. Among sets this is 0, else the least, else 1; where
	/// none of them is there, all are left.
	region first_outputs(region x) {
		std::vector<std::pair<size_t, size_t>> of;
		for (size_t s : outs) of.emplace_back(s, 0);
		return first(x, of);
	}
	/// The steps of @p x after the first values before in that order, the oldest ones
	/// first, and for the first inputs then.
	region first_met(region x) {
		std::vector<std::pair<size_t, size_t>> of;
		for (size_t k = depth + 1; k--; ) for (size_t s = 0; s < streams.size(); ++s)
			if (k || streams[s].input) of.emplace_back(s, k);
		return first(outputs(x, true), of);
	}

	/// The values before a step that a step of @p x leads to.
	region after(region x) {
		// those that nothing reads one step later are over
		auto over_then = [&](size_t s, size_t k) {
			return k == depth || std::ranges::any_of(sets, [&](const set_values& g) {
				return g.value(s, k) != g.spare() && g.value(s, k + 1) == g.spare();
			});
		};
		return moved(over(x, true, over_then), [&](size_t s, size_t k) {
			return k > depth || over_then(s, k) ? k : k + 1; });
	}

	void tick() const {}

protected:
	// the outputs, by their place among the streams
	std::vector<size_t> outs;

	region check(region x) {
		failed = failed || bdd.full;
		return x;
	}
	template <typename Which>
	std::vector<bool> bits(Which&& which) const {
		std::vector<bool> out;
		each_bit([&](size_t s, size_t k, uint32_t v, size_t) {
			if (v >= out.size()) out.resize(v + 1);
			out[v] = which(s, k);
		});
		return out;
	}
	template <typename F>
	void each_bit(F&& f) const {
		for (size_t s = 0; s < streams.size(); ++s)
			for (size_t k = 0; k < steps; ++k)
				for (size_t b = 0; b < streams[s].bits; ++b) f(s, k, var(s, k, b), b);
	}
	template <typename Which>
	region over(region x, bool some, Which&& which) {
		if (!some && !sets.empty()) return neg(over(neg(x), true, which));
		x = check(bdd.quantify(x, bits(which), some));
		for (const set_values& g : sets) for (const auto& [s, k] : g.slots)
			if (which(s, k)) x = for_some(x, g, g.value(s, k));
		return x;
	}
	region at(region x, size_t i, size_t back, bool some) {
		return over(x, some, [&](size_t s, size_t k) {
			return s == outs[i] && k == back; });
	}
	// `x` with each value read where to(stream, steps back) says.
	template <typename To>
	region moved(region x, To&& to) {
		std::vector<region> at = as_they_are();
		each_bit([&](size_t s, size_t k, uint32_t v, size_t b) {
			at[v] = bdd.var(var(s, to(s, k), b)); });
		for (const set_values& g : sets) read_cells(x, g, [&](size_t v) {
			const auto [s, k] = g.slots[v - g.constants];
			const size_t there = g.value(s, to(s, k));
			failed = failed || there == g.spare();
			return there;
		}, at);
		return composed(x, at);
	}
	// The first ones of `x` in the order of choice by the values `of` (stream, steps
	// back), one after the other.
	region first(region x, const std::vector<std::pair<size_t, size_t>>& of) {
		for (size_t i = 0; i < of.size(); ++i) {
			// for some values of `of` from the place `at` on
			auto any_from = [&](region y, size_t at) {
				return over(y, true, [&](size_t s, size_t k) {
					return std::find(of.begin() + static_cast<std::ptrdiff_t>(at),
						of.end(), std::pair{ s, k }) != of.end(); }); };
			auto prefer = [&](region wanted) {
				const region some = conj(x, wanted);
				x = disj(some, minus(x, any_from(some, i)));
			};
			const auto& [s, k] = of[i];
			failed = failed || streams[s].numbered;
			for (const set_values& g : sets) if (const size_t v = g.value(s, k);
				v != g.spare())
			{
				prefer(neg(some_cell(g, [&](size_t c) { return c >> v & 1; })));
				prefer(neg(beside(any_from(x, i + 1), g, v, [&](size_t c) {
					return (c >> v & 1) && !(c >> g.spare() & 1); })));
				prefer(neg(some_cell(g, [&](size_t c) { return !(c >> v & 1); })));
			}
			const size_t n = streams[s].bits;
			for (size_t b = n; b--; ) {
				const region one = bdd.var(var(s, k, b));
				prefer(streams[s].below_0 && b + 1 < n
					? bdd.iff(one, bdd.var(var(s, k, n - 1))) : bdd.neg(one));
			}
		}
		return x;
	}
	// Whether `x` hangs on a value of `g`.
	bool reads(region x, const set_values& g, size_t value) {
		return for_some(x, g, value) != x; }
	// Some cell with in(c) is not empty.
	region some_cell(const set_values& g, auto&& in) const {
		return g.cells.some(bdd, set_cells::outputs, in); }

private:
	// the cells that some values have
	region all = data_bdd::T;
	// how many steps back there are bits for
	const size_t steps;
	std::map<std::tuple<region, uint32_t, size_t>, region> without;
	// by node: the last walk of both_parts that came there, and what it found
	std::vector<std::pair<uint32_t, region>> walked;
	uint32_t walk = 0;

	std::vector<region> as_they_are() const {
		std::vector<region> at;
		auto add = [&](uint32_t v) {
			if (v >= at.size()) at.resize(v + 1, data_bdd::F);
			at[v] = bdd.var(v);
		};
		each_bit([&](size_t, size_t, uint32_t v, size_t) { add(v); });
		for (const set_values& g : sets)
			for (size_t c = 0; c < g.size(); ++c) add(g.var(c));
		return at;
	}
	// `x` with the region at[v] for each variable v.
	region composed(region x, const std::vector<region>& at) {
		std::unordered_map<region, region> seen;
		std::function<region(region)> go = [&](region n) -> region {
			if (n <= data_bdd::T || bdd.full) return n;
			if (auto it = seen.find(n); it != seen.end()) return it->second;
			const auto at_n = bdd.nodes[n];
			const region lo = go(at_n.lo), hi = go(at_n.hi);
			return seen[n] = bdd.ite(at[at_n.var], hi, lo);
		};
		return check(go(x));
	}
	// Where `x` holds with another value in place of `own`, and some cell with in(c),
	// which reads the other one as the spare value, is not empty.
	region beside(region x, const set_values& g, size_t own, auto&& in) {
		std::vector<region> to = as_they_are();
		read_cells(x, g, [&](size_t v) { return v == own ? g.spare() : v; }, to);
		return for_some(conj(composed(x, to), some_cell(g, in)), g, g.spare());
	}
	// `x` for some value of `g`. The value cuts each cell of the others in two, and that
	// cell is empty where both parts are.
	region for_some(region x, const set_values& g, size_t value) {
		const auto key = std::tuple{ x, g.var(0), value };
		if (auto it = without.find(key); it != without.end()) return it->second;
		for (size_t c = 0; c < g.size() && !bdd.full; ++c) if (!(c >> value & 1)) {
			const auto [first, second] = std::minmax({ g.var(c),
				g.var(c | size_t{ 1 } << value) });
			if (!++walk) walked.clear(), ++walk;
			x = both_parts(x, first, second);
		}
		return bdd.full ? check(x) : without[key] = x;
	}
	// `x` where the variables `first` and `second` say of the two parts of a cell whether
	// they are empty, with `first` and `second` both saying it of the cell. It is asked
	// thousands of times of small regions, so what a walk found stands by node.
	region both_parts(region x, uint32_t first, uint32_t second) {
		const auto [v, lo, hi] = bdd.nodes[x];
		if (x <= data_bdd::T || v > second) return x;
		if (x < walked.size() && walked[x].first == walk) return walked[x].second;
		region out = x;
		if (v < first) {
			const region none = both_parts(lo, first, second),
				one = both_parts(hi, first, second);
			if (none != lo || one != hi) out = bdd.mk(v, none, one);
		} else {
			const auto [neither, last] = given(v == first ? lo : x, second);
			const auto [other, both] = given(v == first ? hi : x, second);
			const region some = bdd.disj(last, bdd.disj(other, both));
			out = bdd.mk(first, bdd.ite(bdd.var(second), some, neither), some);
		}
		if (x >= walked.size()) walked.resize(bdd.nodes.size());
		walked[x] = { walk, out };
		return out;
	}
	// `x` where the variable `v` is 0, and where it is 1.
	std::pair<region, region> given(region x, uint32_t v) {
		std::unordered_map<region, std::pair<region, region>> seen;
		std::function<std::pair<region, region>(region)> go = [&](region n) {
			const auto [at, lo, hi] = bdd.nodes[n];
			if (n <= data_bdd::T || at > v) return std::pair{ n, n };
			if (at == v) return std::pair{ lo, hi };
			if (auto it = seen.find(n); it != seen.end()) return it->second;
			const auto [a, b] = go(lo);
			const auto [c, d] = go(hi);
			return seen[n] = { bdd.mk(at, a, c), bdd.mk(at, b, d) };
		};
		return go(x);
	}
	// Reads each value of `g` that `x` hangs on as the value to(value): a cell of `x` is
	// all the cells inside the same values then, and one inside a value that `x` does
	// not hang on is empty, as if that value were 0.
	template <typename To>
	void read_cells(region x, const set_values& g, To&& to, std::vector<region>& at) {
		std::vector<std::pair<size_t, size_t>> read;
		for (size_t v = 0; v < g.spare(); ++v)
			if (v < g.constants) read.emplace_back(v, v);
			else if (reads(x, g, v)) read.emplace_back(v, to(v));
		for (size_t c = 0; c < g.size(); ++c) at[g.var(c)] = data_bdd::F;
		for (size_t p = g.size(); p--; ) {
			size_t c = 0;
			for (const auto& [v, as] : read) c |= (p >> as & 1) << v;
			at[g.var(c)] = bdd.disj(at[g.var(c)], bdd.var(g.var(p)));
		}
	}
};

/// Over values of an atomless algebra, and over bits beside them, one step after the other.
struct cell_regions : step_regions, orders_by_region<cell_regions, step_regions::region> {
	using region = step_regions::region;
	using step_regions::step_regions;
};

/// Over bits alone.
struct bit_regions : step_regions {
	/// An order of the values played before a step.
	struct order {
		/// the values before are no worse than those `apart` steps further back
		region before = data_bdd::T;
		/// from the values before to those further back in the fewest changes,
		/// the first ones as late as can be, as many steps as `before` looks ahead
		std::optional<region> path = {};
	};
	static constexpr size_t copies = 3;

	bit_regions(data_bdd& bdd, std::vector<stream> of, size_t depth,
		std::function<uint32_t(size_t, size_t, size_t)> var,
		std::vector<set_values> = {})
		: step_regions(bdd, std::move(of), depth, std::move(var), {}, copies) {}

	/// The steps of @p here, and those of @p go that lead to a step of either for
	/// all inputs to come; nullopt where both the inputs and the outputs can choose,
	/// and where no step reads one before: every step is followed by the same ones then.
	std::optional<region> for_ever(region here, region go) {
		auto before = [](size_t, size_t k) { return k > 0; };
		if (!reads_some(here, before) && !reads_some(go, before))
			return std::nullopt;
		if (reads_input(here) || reads_input(go)) {
			const region on = minus(go, outputs(here, true));
			if (!one_each(on)) return std::nullopt;
			region ends = neg(inputs(outputs(disj(here, go), true), false)),
				many = inputs(path(on), true);
			while (grows(ends, many) && !failed) many = joined(many, many);
			return disj(here, conj(go, later(neg(ends))));
		}
		region many = path(go), ends = outputs(here, true);
		auto lasts = [&] { return disj(ends, copy(many, 1, false)); };
		for (region all = lasts(); !failed; ) {
			ends = disj(ends, copy(conj(many, put(ends, 1, 1)), 1,
				false));
			many = joined(many, many);
			const region next = lasts();
			if (next == all) return disj(here, conj(go, later(all)));
			all = next;
		}
		return data_bdd::F;
	}

	/// The order of the values before the steps @p of, for the worst inputs, by
	/// what is changed now (the steps of upto[k] change no more than k outputs, or
	/// all the more) and then by the order @p after of the values they lead to.
	order order_before(region of, const std::vector<region>& upto, const order& after) {
		auto other = [&](size_t, size_t k) { return k % apart + apart; };
		const region there = moved(of, other),
			none = copy_now(neg(there), 1, false, false);
		region x = conj(of, copy_now(disj(neg(there), no_worse(upto,
			later(after.before), other)), 1, false, false));
		x = disj(copy_now(x, 0, false, true), none);
		return { copy_now(copy_now(x, 0, true, false), 1, true, true) };
	}
	/// The steps of @p open that are the least in that order for the same values
	/// before and inputs.
	region least(region open, const std::vector<region>& upto, const order& after) {
		// the other step differs in its outputs alone
		auto beside = [&](size_t s, size_t k) {
			return k || streams[s].input ? k : apart; };
		const region follow = moved(after.before, [&](size_t s, size_t k) {
			return k < apart ? k - 1 : beside(s, k - apart - 1); });
		return conj(open, copy_now(disj(neg(moved(open, beside)),
			no_worse(upto, follow, beside)), 1, false, false));
	}
	/// Makes the order @p x of the values after the steps @p of, followed by steps
	/// like them, look more steps ahead: twice as many where no input is read.
	/// Whether it tells more values apart then. The first change comes first in the
	/// order, so where the inputs alone choose until then, it is looked for at once.
	bool farther(order& x, region of, const std::vector<region>& upto) {
		const region was = x.before;
		if (was == data_bdd::T && !x.path)
			if (x.before = by_first_change(conj(of, upto[0])); x.before != was)
				return true;
		if (!x.path) {
			order next = order_before(of, upto, x);
			if (was == data_bdd::T && !reads_input(of)
				&& std::ranges::none_of(upto, [&](region y) {
					return reads_input(y); }))
						next.path = path(least(of, upto, x));
			x = std::move(next);
			return x.before != was;
		}
		// the ends that are followed by the least, then twice the way
		const region all = *x.path, best = conj(all, copy(
			disj(neg(put(all, 0, 2)), put(was, 1, 2)), 2, true));
		// from the first values, some best end no worse than one further back
		const region meets = copy(conj(best, put(was, 1, 2)), 1, false);
		const region alike = copy(conj(meets, put(best, 1, 2)), 2, false);
		const region back = put(was, 1, 0);
		const region ended = neg(put(copy(all, 1, false), 1, 1));
		x.before = conj(was, disj(neg(back), disj(alike, ended)));
		x.path = joined(best, all);
		return x.before != was;
	}
	bool same(const order& x, const order& y) const {
		return x.before == y.before; }

private:
	// The values before the copy `c` of a step taken out, and its own.
	region copy(region x, size_t c, bool every) {
		return over(x, !every, [&](size_t, size_t k) {
			return k / apart == c && k % apart; }); }
	region copy_now(region x, size_t c, bool in, bool some) {
		return over(x, some, [&](size_t s, size_t k) {
			return k == c * apart && streams[s].input == in; }); }
	// Whether `x` hangs on a value with which(stream, steps back).
	template <typename Which>
	bool reads_some(region x, Which&& which) const {
		const auto read = bdd.support(x);
		bool any = false;
		each_bit([&](size_t s, size_t k, uint32_t v, size_t) {
			any = any || (which(s, k) && read.contains(v)); });
		return any;
	}
	bool reads_input(region x) const {
		return reads_some(x, [&](size_t s, size_t) { return streams[s].input; });
	}

	// `x` with the values of its first copy read in the copy `first`, and those of
	// its second one in `second`.
	region put(region x, size_t first, size_t second) {
		return moved(x, [&](size_t, size_t k) {
			return k % apart + (k < apart ? first : second) * apart; }); }

	// From the values before a step of `x` to those after it, one copy further.
	region path(region x) {
		region out = x;
		const auto read = bdd.support(x);
		for (size_t s = 0; s < streams.size(); ++s) {
			// an input matters for as many steps as it is read after
			size_t back = depth;
			if (streams[s].input) while (back && std::ranges::none_of(
				std::views::iota(size_t(0), streams[s].bits), [&](size_t b) {
					return read.contains(var(s, back, b)); })) --back;
			for (size_t k = back; k; --k) for (size_t b = streams[s].bits; b--; )
				out = conj(out, bdd.iff(bdd.var(var(s, apart + k, b)),
					bdd.var(var(s, k - 1, b))));
		}
		return outputs(out, true);
	}
	// Whether there is one step of `x` at most for the same values before and inputs.
	bool one_each(region x) {
		const region two = conj(x, moved(x, [&](size_t s, size_t k) {
			return k || streams[s].input ? k : apart; }));
		region same = data_bdd::T;
		for (size_t s : outs) for (size_t b = streams[s].bits; b--; )
			same = conj(same, bdd.iff(bdd.var(var(s, 0, b)),
				bdd.var(var(s, apart, b))));
		return empty(minus(two, same));
	}
	// Adds to the values `ends` those from which a way of `many` leads to them;
	// whether there are any.
	bool grows(region& ends, region many) {
		const region was = ends;
		ends = disj(ends, copy(conj(many, put(ends, 1, 1)), 1, false));
		return ends != was;
	}
	// The order of the values before the steps `of`, which change nothing, by how
	// long the inputs can be kept from ending them: the longest first. T where the
	// outputs have a choice too, or no input is read.
	region by_first_change(region of) {
		if (!reads_input(of) || !one_each(of)) return data_bdd::T;
		region ends = neg(inputs(outputs(of, true), false)),
			many = inputs(path(of), true),
			before = disj(neg(ends), put(ends, 1, 1));
		for (region was = ends; grows(ends, many) && !failed; was = ends) {
			// where neither ends before: each way from the one leads to values
			// that are no worse than some to which the other one can be led
			const region led = copy(conj(put(many, 1, 0), put(before, 2, 0)), 0,
				false), no_worse = copy(disj(neg(put(many, 0, 2)), led), 2, true);
			const region other = put(was, 1, 1);
			before = bdd.ite(other, before, conj(neg(was), no_worse));
			many = joined(many, many);
		}
		return before;
	}
	// The way x, then the way y.
	region joined(region x, region y) {
		return copy(conj(put(x, 0, 2), put(y, 2, 1)), 2, false);
	}
	// Whether a step is no worse than another one, which stands at `other`, when
	// `after` tells it of the values they lead to.
	template <typename Other>
	region no_worse(const std::vector<region>& upto, region after, Other&& other) {
		region out = data_bdd::F, less = data_bdd::F;
		for (region x : upto) {
			const region now = minus(x, less);
			out = disj(out, conj(now, disj(neg(moved(x, other)),
				conj(moved(now, other), after))));
			less = x;
		}
		return out;
	}
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__REVISION_RULE_BITS_H__
