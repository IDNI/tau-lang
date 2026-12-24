// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// What gives way when a rule is updated by a rule.
//
// A rule says which steps are allowed, a step being the values now and before.
// The update holds at every step from now on. Of the steps with which it can be
// kept, these stay, for the values played and the inputs of the step:
// 1. those the older rule allows, and can be kept after, where there are any;
// 2. else, or among them, those after which the fewest outputs have to change in
//    all, whatever the inputs will be;
// 3. of those that are left, or where no number is enough, those that change the
//    fewest outputs now, then at the next step, and so on, for the worst inputs.
// What is alike in all of this stays, all of it. The result is a rule again: it depends
// on the values played and on nothing else.
//
// A rule may ask something else at each of its first steps ("from step 3 on", "at
// step 2"). It is then a list of what it asks, one step after another, and the last
// one holds from there on.
//
// The outputs a step changes are those with another value than in the nearest
// step the older rule allows for these inputs: after the values played where it
// allows one there, else after those that differ from them in the fewest.
//
// Outputs that have nothing to do with each other are revised each by itself, so
// first a rule falls into its parts: the finest groups of outputs of which each
// can be played without a look at the others. What counts is what a program can
// promise. A step after which the rule cannot be kept belongs to no program, so
// it is left out first: "o1 was 0 a step ago", and "o1 = 1 or o2 = 1", are the
// parts "o1 = 0" and "o2 = 1". Of the steps that are left two groups are
// independent when each step of one goes with each step of the other for the
// same inputs. So the meaning tells the parts, and a rule written in several
// ways has the same.
//
// Nothing here knows a Tau type. The regions are those of a class R, over the
// values of a step and of the steps before it:
//   region top(), bottom(), conj(x, y), disj(x, y), minus(x, y)
//   bool   empty(x)
//   region later(x)          x, about the steps before one, read after a step
//   region inputs(x, some)   for some, or for all, inputs of the step
//   region outputs(x, some)  for some, or for all, outputs of the step
//   size_t step_outputs()    how many outputs a step has
//   region output(x, i, some)
//                            for some, or for all, values of the i-th of them
//   size_t past_outputs()    how many values of outputs of the steps before are
//                            read, each output at each step for itself
//   size_t past_of(i)        the output that the i-th of these is a value of
//   region past(x, i)        for some value of the i-th of these
//   region other(x, i)       for another value of the i-th output of the step
//   void   tick()            called in every loop that can be long
//   bool   failed            a question had no answer: nothing found counts

#ifndef __IDNI__TAU__REVISION_RULE_H__
#define __IDNI__TAU__REVISION_RULE_H__

#include <algorithm>
#include <cstddef>
#include <set>
#include <utility>
#include <vector>

namespace idni::tau_lang {

template <typename R>
class revision_rule {
public:
	using region = typename R::region;

	using group = std::set<size_t>;
	/// What a rule asks at its first step, at the next, and so on; the last holds
	/// at every step from there on.
	using steps = std::vector<region>;
	/// What a rule asks of the outputs of a group, while the others are as it
	/// wants them.
	struct part {
		group outputs;
		steps asks;
	};

	explicit revision_rule(R& regions) : r(regions) {}

	/// What two rules ask of outputs that one of them ties together: the older
	/// one and its update.
	struct meeting {
		group outputs;
		steps older, by;
	};

	/// The values played after which there is a step of @p x for every input.
	region answered(const region& x) {
		return r.inputs(r.outputs(x, true), false);
	}

	/// The steps of @p rule that lead to values after which it can be kept, for
	/// all inputs to come.
	steps lasting(steps rule) {
		region& last = rule.back();
		const region always = last;
		while (!r.failed) {
			region next = r.conj(always, r.later(answered(last)));
			if (r.empty(r.minus(last, next))) break;
			last = std::move(next);
		}
		for (size_t i = rule.size() - 1; i--; )
			rule[i] = r.conj(rule[i], r.later(answered(rule[i + 1])));
		return rule;
	}

	/// The steps that stay when @p by updates @p older, two rules about @p outputs.
	/// Also after values from which @p by cannot be kept, where it has a step: a
	/// later update can lead there.
	steps update(const steps& older, const steps& by, const group& outputs) {
		const steps allowed = lasting(older), can = lasting(by);
		steps out(std::max(older.size(), by.size()), r.bottom());
		std::vector<numbers> of(out.size());
		// steps that differ in other outputs alone are followed by the same
		group read_back;
		for (const steps* x : { &allowed, &can }) for (const region& y : *x)
			for (size_t k = 0; k < r.past_outputs(); ++k)
				if (!r.empty(r.minus(r.past(y, k), y)))
					read_back.insert(r.past_of(k));
		for (size_t i = out.size(); i-- && !r.failed; ) {
			const region &old = at(allowed, i), &all = at(can, i),
				keeps = r.conj(all, old), stays = r.disj(keeps,
					r.minus(all, r.outputs(keeps, true)));
			of[i].steps = all, of[i].allowed = old;
			region left = several(stays, outputs);
			out[i] = r.minus(stays, left);
			// no number is asked for where nothing is left to choose
			if (r.empty(left)) continue;
			for (size_t j = i; j < of.size() && of[j].now.empty(); ++j)
				weigh(of[j]);
			region least = r.bottom();
			auto take = [&](const region& x) {
				region best = r.conj(left, x);
				left = r.minus(left, r.outputs(best, true));
				least = r.disj(least, best);
			};
			for (size_t n = 0; !r.empty(left) && more(of, i); ++n)
				take(of[i].ever[n]);
			left = r.disj(least, left);
			do {
				least = r.bottom();
				for (const region& x : of[i].words) take(x);
				left = several(least, read_back);
				out[i] = r.disj(out[i], r.minus(least, left));
			} while (!r.empty(left) && further(of, i));
			out[i] = r.disj(out[i], left);
		}
		return out;
	}

	/// The parts of @p rule that ask something, in the order of their first
	/// outputs.
	std::vector<part> parts(const steps& rule) {
		const steps leads = lasting(rule);
		std::vector<group> found;
		for (const region& x : leads) for (group& own : apart(x)) {
			std::erase_if(found, [&](const group& g) {
				if (std::ranges::none_of(g, [&](size_t k) {
					return own.contains(k); })) return false;
				own.insert(g.begin(), g.end());
				return true;
			});
			found.push_back(std::move(own));
		}
		std::ranges::sort(found);
		std::vector<part> out;
		for (group& g : found) {
			const group others = without(all(), g);
			steps asks;
			bool some = false;
			for (const region& x : leads) {
				const region kept = answered(x);
				// a step that broke this part changes nothing in what it asks
				// next, so its own values before need not be such that it can be
				// kept
				asks.push_back(for_some(r.conj(for_some(kept, g), x), others));
				some = some || !r.empty(r.minus(for_some(kept, others),
					asks.back()));
			}
			while (asks.size() > 1 && r.empty(r.minus(asks.back(),
				asks[asks.size() - 2])) && r.empty(r.minus(
				asks[asks.size() - 2], asks.back()))) asks.pop_back();
			if (some) out.push_back({ std::move(g), std::move(asks) });
		}
		return out;
	}

	/// The parts of the older rule revised by the parts of the update: those that
	/// share no output with the update stay as they are, the others are revised
	/// together with what ties them, and go to @p met as they were.
	std::vector<part> revised(const std::vector<part>& older,
		const std::vector<part>& by, std::vector<meeting>* met = nullptr)
	{
		struct joined { group outputs; steps older, by; bool touched, asked; };
		std::vector<joined> all;
		auto put = [&](joined one) {
			std::erase_if(all, [&](const joined& x) {
				if (std::ranges::none_of(x.outputs, [&](size_t k) {
					return one.outputs.contains(k); })) return false;
				one.outputs.insert(x.outputs.begin(), x.outputs.end());
				one.older = both(one.older, x.older);
				one.by = both(one.by, x.by);
				one.touched |= x.touched, one.asked |= x.asked;
				return true;
			});
			all.push_back(std::move(one));
		};
		for (const part& p : older)
			put({ p.outputs, p.asks, { r.top() }, false, true });
		for (const part& p : by)
			put({ p.outputs, { r.top() }, p.asks, true, false });
		std::ranges::sort(all, {}, &joined::outputs);
		std::vector<part> out;
		for (joined& x : all) {
			if (!x.touched || !x.asked) {
				out.push_back({ std::move(x.outputs),
					x.touched ? x.by : x.older });
				continue;
			}
			// what the update has tied can fall apart again
			for (part& p : parts(update(x.older, x.by, x.outputs)))
				out.push_back(std::move(p));
			if (met) met->push_back({ std::move(x.outputs),
				std::move(x.older), std::move(x.by) });
		}
		std::ranges::sort(out, {}, &part::outputs);
		return out;
	}

private:
	R& r;

	group all() const {
		group g;
		for (size_t k = 0; k < r.step_outputs(); ++k) g.insert(k);
		return g;
	}
	static group without(group x, const group& g) {
		for (size_t k : g) x.erase(k);
		return x;
	}
	// x for some values of the outputs of `g`, now and before.
	region for_some(region x, const group& g) {
		for (size_t k : g) x = r.output(x, k, true);
		for (size_t i = 0; i < r.past_outputs(); ++i)
			if (g.contains(r.past_of(i))) x = r.past(x, i);
		return x;
	}

	// The steps of @p x beside which it has another one, with another value of one
	// of `g`, for the same values before and the same inputs.
	region several(const region& x, const group& g) {
		region out = r.bottom();
		for (size_t k : g) {
			region one = x;
			for (size_t j : without(all(), { k })) one = r.output(one, j, true);
			out = r.disj(out, r.conj(x, r.other(one, k)));
		}
		return out;
	}

	static const region& at(const steps& x, size_t i) {
		return x[std::min(i, x.size() - 1)]; }
	steps both(const steps& x, const steps& y) {
		steps out;
		for (size_t i = 0; i < std::max(x.size(), y.size()); ++i)
			out.push_back(r.conj(at(x, i), at(y, i)));
		return out;
	}

	// The finest groups of outputs that are independent in the steps @p leads. The
	// outputs come in one after the other. The groups of those before stay groups or
	// are joined by the new one: what of them is independent beside it was so
	// without it.
	std::vector<group> apart(const region& leads) {
		const region steps = r.conj(answered(leads), leads);
		std::vector<group> found;
		group later = all(), so_far;
		for (size_t k : all()) {
			later.erase(k), so_far.insert(k);
			const region known = for_some(steps, later);
			group own{ k };
			std::erase_if(found, [&](const group& g) {
				r.tick();
				if (r.empty(r.minus(r.conj(for_some(known, g),
					for_some(known, without(so_far, g))), known))) return false;
				own.insert(g.begin(), g.end());
				return true;
			});
			found.push_back(std::move(own));
		}
		return found;
	}

	// Per number, the steps that change no more outputs than that.
	std::vector<region> changed(const region& allowed) {
		region close = allowed, pasts = allowed;
		for (size_t n = r.past_outputs(); n--; ) {
			region more = r.bottom();
			for (size_t i = 0; i < r.past_outputs(); ++i)
				more = r.disj(more, r.past(pasts, i));
			pasts = std::move(more);
			close = r.disj(close, r.minus(pasts, r.outputs(close, true)));
		}
		std::vector<region> out{ std::move(close) };
		for (size_t n = r.step_outputs(); n--; ) {
			region more = r.bottom();
			for (size_t i = 0; i < r.step_outputs(); ++i)
				more = r.disj(more, r.output(out.back(), i, true));
			out.push_back(std::move(more));
		}
		return out;
	}

	// How many outputs the steps change, for one step of the rule.
	struct numbers {
		region steps, allowed;
		// per number, those that change no more now; empty as long as none is asked
		std::vector<region> now;
		// per number, those after which, with what they change themselves, no more
		// have to change; the last ones are the same when it has `ended`
		std::vector<region> ever;
		bool ended = false;
		// the steps in the order of what they and those after them change, step by
		// step, as far as it was asked: each region holds those before it
		std::vector<region> words;
	};

	void weigh(numbers& x) {
		x.now = changed(x.allowed);
		for (const region& y : x.now) x.words.push_back(r.conj(x.steps, y));
		x.words.push_back(x.steps);
	}

	// The steps of @p x that change `least` outputs or more and no more than `most`
	// in all, when `ever` says it of the steps after them.
	region no_more(const numbers& x, size_t least, size_t most,
		const std::vector<region>& ever)
	{
		region out = r.bottom();
		for (size_t k = least; k < x.now.size() && k <= most; ++k)
			out = r.disj(out, r.conj(x.now[k], r.later(answered(
				ever[std::min(most - k, ever.size() - 1)]))));
		return r.conj(x.steps, out);
	}

	// Finds the steps for one number more; false when no other step has a number.
	bool more(std::vector<numbers>& of, size_t i) {
		numbers& x = of[i];
		if (x.ended || r.failed) return false;
		const size_t n = x.ever.size();
		if (i + 1 < of.size()) {
			const numbers& next = of[i + 1];
			while (next.ever.size() <= n && more(of, i + 1));
			x.ended = next.ended && n + 2 > x.now.size() + next.ever.size();
			if (!x.ended) x.ever.push_back(no_more(x, 0, n, next.ever));
			return !x.ended;
		}
		// the steps after these are steps like them
		x.ended = n >= x.now.size() && r.empty(r.minus(x.ever[n - 1],
			x.ever[n - x.now.size()]));
		if (x.ended) return false;
		const region dear = no_more(x, 1, n, x.ever);
		region all = x.steps;
		while (!r.failed) {
			region next = r.disj(dear, r.conj(x.steps,
				r.conj(x.now[0], r.later(answered(all)))));
			if (r.empty(r.minus(all, next))) break;
			all = std::move(next);
		}
		x.ever.push_back(std::move(all));
		return true;
	}

	// Compares the words from step `i` on by one step more; false when that tells
	// no two steps apart.
	bool further(std::vector<numbers>& of, size_t i) {
		bool told = false;
		for (; i < of.size() && !r.failed; ++i) {
			std::vector<region> after, finer;
			for (const region& x : of[std::min(i + 1, of.size() - 1)].words)
				after.push_back(r.later(answered(x)));
			region before = r.bottom();
			for (const region& x : of[i].words) {
				const size_t had = finer.size();
				for (const region& y : after) {
					region upto = r.disj(before, r.conj(x, y));
					if (r.empty(r.minus(upto,
						finer.empty() ? before : finer.back()))) continue;
					finer.push_back(std::move(upto));
				}
				told |= finer.size() > had + 1;
				before = x;
			}
			of[i].words = std::move(finer);
		}
		return told && !r.failed;
	}
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__REVISION_RULE_H__
