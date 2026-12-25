// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The regions of revision_rule.h over values that are bits: each is a BDD over
// the bits of the values of a step and of the steps before it.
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
#include <optional>
#include <ranges>
#include <unordered_map>
#include <utility>
#include <vector>

#include "backends/bdds/data_bdd.h"

namespace idni::tau_lang {

struct bit_regions {
	using region = data_bdd::id;
	struct stream { bool input; size_t bits; };
	/// An order of the values played before a step.
	struct order {
		/// the values before are no worse than those `apart` steps further back
		region before = data_bdd::T;
		/// from the values before to those further back in the fewest changes,
		/// the first ones as late as can be, as many steps as `before` looks ahead
		std::optional<region> path = {};
	};

	data_bdd& bdd;
	const std::vector<stream> streams;
	/// how many steps back a step reads, and how many values of each stream lie
	/// between two copies of a step; there are three copies
	const size_t depth, apart = depth + 1;
	static constexpr size_t copies = 3;
	/// the variable of a bit of a stream so many steps back
	const std::function<uint32_t(size_t, size_t, size_t)> var;
	bool failed = false;

	bit_regions(data_bdd& bdd, std::vector<stream> of, size_t depth,
		std::function<uint32_t(size_t, size_t, size_t)> var)
		: bdd(bdd), streams(std::move(of)), depth(depth), var(std::move(var))
	{
		for (size_t s = 0; s < streams.size(); ++s)
			if (!streams[s].input) outs.push_back(s);
	}

	region top() const { return data_bdd::T; }
	region bottom() const { return data_bdd::F; }
	region conj(region x, region y) { return check(bdd.conj(x, y)); }
	region disj(region x, region y) { return check(bdd.disj(x, y)); }
	region neg(region x) { return check(bdd.neg(x)); }
	region minus(region x, region y) { return conj(x, neg(y)); }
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

	/// The steps of @p here, and those of @p go that lead to a step of either for
	/// all inputs to come; nullopt where both the inputs and the outputs can choose.
	std::optional<region> for_ever(region here, region go) {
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

	void tick() const {}

protected:
	template <typename Which>
	std::vector<bool> bits(Which&& which) const {
		std::vector<bool> out;
		each_bit([&](size_t s, size_t k, uint32_t v, size_t) {
			if (v >= out.size()) out.resize(v + 1);
			out[v] = which(s, k);
		});
		return out;
	}

private:
	std::vector<size_t> outs;

	region check(region x) {
		failed = failed || bdd.full;
		return x;
	}
	template <typename F>
	void each_bit(F&& f) const {
		for (size_t s = 0; s < streams.size(); ++s)
			for (size_t k = 0; k < copies * apart; ++k)
				for (size_t b = 0; b < streams[s].bits; ++b) f(s, k, var(s, k, b), b);
	}
	template <typename Which>
	region over(region x, bool some, Which&& which) {
		return check(bdd.quantify(x, bits(which), some)); }
	region at(region x, size_t i, size_t back, bool some) {
		return over(x, some, [&](size_t s, size_t k) {
			return s == outs[i] && k == back; });
	}
	// The values before the copy `c` of a step taken out, and its own.
	region copy(region x, size_t c, bool every) {
		return over(x, !every, [&](size_t, size_t k) {
			return k / apart == c && k % apart; }); }
	region copy_now(region x, size_t c, bool in, bool some) {
		return over(x, some, [&](size_t s, size_t k) {
			return k == c * apart && streams[s].input == in; }); }
	bool reads_input(region x) const {
		const auto read = bdd.support(x);
		bool any = false;
		each_bit([&](size_t s, size_t, uint32_t v, size_t) {
			any = any || (streams[s].input && read.contains(v)); });
		return any;
	}

	// `x` with each value read where to(stream, steps back) says.
	template <typename To>
	region moved(region x, To&& to) {
		std::vector<uint32_t> at;
		each_bit([&](size_t s, size_t k, uint32_t v, size_t b) {
			if (v >= at.size()) at.resize(v + 1);
			at[v] = var(s, to(s, k), b);
		});
		std::unordered_map<region, region> seen;
		std::function<region(region)> go = [&](region n) -> region {
			if (n <= data_bdd::T || bdd.full) return n;
			if (auto it = seen.find(n); it != seen.end()) return it->second;
			const auto at_n = bdd.nodes[n];
			const region lo = go(at_n.lo), hi = go(at_n.hi);
			return seen[n] = bdd.ite(bdd.var(at[at_n.var]), hi, lo);
		};
		return check(go(x));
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
