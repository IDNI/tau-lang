// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// What gives way when a rule is updated by a rule.
//
// A rule says which steps are allowed, a step being the values now and before.
// The update holds at every step from now on. Of the steps with which it can be
// kept, these stay, for the values played and the inputs of the step:
// 1. those the older rule allows, and can be kept after, where there are any;
// 2. else, or among them, those after which the fewest outputs have to change in
//    all, whatever the inputs will be;
// 3. where no number is enough, those that change the fewest outputs now.
// What is alike in this stays, all of it. The result is a rule again: it depends
// on the values played and on nothing else.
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
	/// What a rule asks of the outputs of a group, while the others are as it
	/// wants them.
	struct part {
		group outputs;
		region asks;
	};

	explicit revision_rule(R& regions) : r(regions) {}

	/// What two rules ask of outputs that one of them ties together: the older
	/// one and its update.
	struct meeting {
		group outputs;
		region older, by;
	};

	/// The values played after which there is one of @p steps for every input.
	region answered(const region& steps) {
		return r.inputs(r.outputs(steps, true), false);
	}

	/// The steps of @p rule that lead to values after which it can be kept, for
	/// all inputs to come.
	region lasting(const region& rule) {
		region steps = rule;
		while (!r.failed) {
			region next = r.conj(rule, r.later(answered(steps)));
			if (r.empty(r.minus(steps, next))) break;
			steps = std::move(next);
		}
		return steps;
	}

	/// The steps that stay when @p by updates @p older, for the values played
	/// after which @p by can be kept.
	region revised(const region& older, const region& by) {
		const region allowed = lasting(older), steps = lasting(by),
			keeps = r.conj(steps, allowed);
		const std::vector<region> now = changed(allowed),
			ever = in_all(steps, now);
		region left = r.disj(keeps, r.minus(steps, r.outputs(keeps, true))),
			stays = r.bottom();
		for (const auto* order : { &ever, &now }) for (const region& x : *order) {
			region best = r.conj(left, x);
			left = r.minus(left, r.outputs(best, true));
			stays = r.disj(stays, best);
		}
		return r.conj(stays, answered(steps));
	}

	/// The parts of @p rule that ask something, in the order of their first
	/// outputs.
	std::vector<part> parts(const region& rule) {
		const region leads = lasting(rule), kept = answered(leads),
			steps = r.conj(kept, leads);
		// The outputs come in one after the other. The groups of those before stay
		// groups or are joined by the new one: what of them is independent beside
		// it was so without it.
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
		std::ranges::sort(found);
		std::vector<part> out;
		for (group& g : found) {
			const group others = without(all(), g);
			// a step that broke this part changes nothing in what it asks next,
			// so its own values before need not be such that it can be kept
			region asks = for_some(r.conj(for_some(kept, g), leads), others);
			if (!r.empty(r.minus(for_some(kept, others), asks)))
				out.push_back({ std::move(g), std::move(asks) });
		}
		return out;
	}

	/// The parts of the older rule revised by the parts of the update: those that
	/// share no output with the update stay as they are, the others are revised
	/// together with what ties them, and go to @p met as they were.
	std::vector<part> revised(const std::vector<part>& older,
		const std::vector<part>& by, std::vector<meeting>* met = nullptr)
	{
		struct joined { group outputs; region older, by; bool touched, asked; };
		std::vector<joined> all;
		auto put = [&](joined one) {
			std::erase_if(all, [&](const joined& x) {
				if (std::ranges::none_of(x.outputs, [&](size_t k) {
					return one.outputs.contains(k); })) return false;
				one.outputs.insert(x.outputs.begin(), x.outputs.end());
				one.older = r.conj(one.older, x.older);
				one.by = r.conj(one.by, x.by);
				one.touched |= x.touched, one.asked |= x.asked;
				return true;
			});
			all.push_back(std::move(one));
		};
		for (const part& p : older)
			put({ p.outputs, p.asks, r.top(), false, true });
		for (const part& p : by)
			put({ p.outputs, r.top(), p.asks, true, false });
		std::ranges::sort(all, {}, &joined::outputs);
		std::vector<part> out;
		for (joined& x : all) {
			if (!x.touched || !x.asked) {
				out.push_back({ std::move(x.outputs),
					x.touched ? x.by : x.older });
				continue;
			}
			// what the update has tied can fall apart again
			for (part& p : parts(revised(x.older, x.by)))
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

	// Per number, the steps after which, with what they change themselves, no more
	// outputs than that have to change, up to the last number that adds a step.
	std::vector<region> in_all(const region& steps, const std::vector<region>& now)
	{
		std::vector<region> out;
		for (size_t same = 0; same < now.size() && !r.failed; ) {
			region dear = r.bottom();
			for (size_t k = 1; k < now.size() && k <= out.size(); ++k)
				dear = r.disj(dear, r.conj(now[k],
					r.later(answered(out[out.size() - k]))));
			region all = steps;
			while (!r.failed) {
				region next = r.conj(steps, r.disj(dear,
					r.conj(now[0], r.later(answered(all)))));
				if (r.empty(r.minus(all, next))) break;
				all = std::move(next);
			}
			same = out.empty() || !r.empty(r.minus(all, out.back()))
				? 1 : same + 1;
			out.push_back(std::move(all));
		}
		return out;
	}
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__REVISION_RULE_H__
