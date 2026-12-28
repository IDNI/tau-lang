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
// step 2"). It is then a list of what it asks, each for a number of steps in a row,
// and the last one holds from there on.
//
// The outputs a step changes are those with another value than in the nearest
// step the older rule allows for these inputs: after the values played where it
// allows one there, else after those that differ from them in the fewest.
//
// Outputs that have nothing to do with each other are revised each by itself, so
// first a rule falls into its parts: the finest groups of outputs of which each
// can be played without a look at the others. A step after which the rule cannot
// be kept is left out first: "o1 was 0 a step ago", and "o1 = 1 or o2 = 1", are
// the parts "o1 = 0" and "o2 = 1". The steps that are left count after all values
// before, also after those that no program comes to. Two groups are independent
// when each step of one goes with each step of the other for the same inputs. So
// the meaning tells the parts, and a rule written in several ways has the same.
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
//   std::optional<region> for_ever(x, y)
//                            the steps of x, and those of y that lead to a step
//                            of either, for all inputs to come; nullopt when R
//                            has no better way than one step after the other
//   order                    an order of the values before a step, the values
//                            that are left with fewer changes first; one that
//                            is new holds all of them alike
//   order  order_before(x, upto, y)
//                            of the values before the steps x, by the worst
//                            input: the steps upto[0] first, then others of
//                            upto[1], and so on, then by the order y of the
//                            values they lead to
//   region least(x, upto, y) the first ones of the steps x in that order, for
//                            the same values before and inputs
//   bool   farther(y, x, upto)
//                            y looks more steps ahead, when each is one of x;
//                            whether it tells more values apart then
//   bool   same(y, z)        of two orders
//   void   tick()            called in every loop that can be long
//   bool   failed            a question had no answer: nothing found counts

#ifndef __IDNI__TAU__REVISION_RULE_H__
#define __IDNI__TAU__REVISION_RULE_H__

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <utility>
#include <vector>

namespace idni::tau_lang {

/// The orders of a class R of regions that has no better ones: the values, those
/// before them included, from the first ones on.
template <typename R, typename region>
struct orders_by_region {
	using order = std::vector<region>;

	std::optional<region> for_ever(const region&, const region&) {
		return std::nullopt; }
	order order_before(const region& of, const std::vector<region>& upto,
		const order& after)
	{
		order out;
		region held = r().bottom();
		for (const region& x : steps(of, upto, after))
			if (region y = r().inputs(r().outputs(x, true), false);
				!r().empty(r().minus(y, held))) out.push_back(held = y);
		return out;
	}
	region least(const region& open, const std::vector<region>& upto,
		const order& after)
	{
		region left = open, out = r().bottom();
		for (const region& x : steps(open, upto, after)) {
			const region found = r().conj(left, x);
			left = r().minus(left, r().outputs(found, true));
			out = r().disj(out, found);
		}
		return out;
	}
	bool farther(order& x, const region& of, const std::vector<region>& upto) {
		order next = order_before(of, upto, x);
		std::swap(x, next);
		return x.size() > std::max<size_t>(next.size(), 1);
	}
	bool same(const order& x, const order& y) {
		return std::ranges::equal(x, y, [&](const region& a, const region& b) {
			return r().empty(r().minus(a, b)) && r().empty(r().minus(b, a)); });
	}

private:
	R& r() { return static_cast<R&>(*this); }
	// The steps `of`, each region with those that come before.
	order steps(const region& of, const std::vector<region>& upto,
		const order& after)
	{
		std::vector<region> ends;
		for (const region& x : after) ends.push_back(r().later(x));
		if (ends.empty()) ends.push_back(r().top());
		order out;
		region held = r().bottom(), less = r().bottom();
		for (const region& x : upto) {
			const region now = r().conj(of, x);
			for (const region& y : ends)
				if (region more = r().disj(less, r().conj(now, y));
					!r().empty(r().minus(more, held)))
						out.push_back(held = more);
			less = now;
		}
		return out;
	}
};

template <typename R>
class revision_rule {
public:
	using region = typename R::region;

	using group = std::set<size_t>;
	/// What a rule asks at a number of steps in a row.
	struct stage {
		region asks;
		size_t times;
		stage(region asks, size_t times = 1)
			: asks(std::move(asks)), times(times) {}
		bool operator==(const stage&) const = default;
	};
	/// What a rule asks at its first steps, at the next ones, and so on; the last
	/// stage holds at every step from there on, and its number says nothing.
	using steps = std::vector<stage>;
	/// What a rule asks of the outputs of a group, while the others are as it
	/// wants them.
	struct part {
		group outputs;
		steps asks;
	};

	/// The outputs @p fixed never change, so values before a step that have others of
	/// them are not near, however few of the rest differ. A change of the outputs
	/// @p uncounted is no change. The first @p over steps are over: nothing has to
	/// follow from them and nothing is chosen there. What a rule asked at them it still
	/// asks, but for a stage that goes on, which stays one stage.
	explicit revision_rule(R& regions, group fixed = {}, group uncounted = {},
		size_t over = 0) : r(regions), fixed(std::move(fixed)),
		uncounted(std::move(uncounted)), over(over) {}

	/// What two rules ask of outputs that one of them ties together: the older
	/// one and its update.
	struct meeting {
		group outputs;
		steps older, by;
		/// The outputs that change where the older one gives way: a step has values
		/// of theirs that it does not allow there. Outputs that it tied for the values
		/// before and the inputs there change together.
		group changed;
		/// Those that it bound and that can be anything there now.
		group free;
	};

	bool same(const region& x, const region& y) {
		return r.empty(r.minus(x, y)) && r.empty(r.minus(y, x)); }

	/// The values played after which there is a step of @p x for every input.
	region answered(const region& x) {
		return r.inputs(r.outputs(x, true), false);
	}

	/// The steps of @p rule that lead to values after which it can be kept, for
	/// all inputs to come.
	steps lasting(const steps& rule) {
		steps out{ for_ever(r.bottom(), rule.back().asks) };
		const auto gone = steps_over(rule);
		for (size_t i = rule.size() - 1; i--; ) {
			bool again = false;
			for (size_t n = gone[i]; n < rule[i].times && !r.failed; again = true) {
				r.tick();
				region here = r.conj(rule[i].asks,
					r.later(answered(out.back().asks)));
				// followed by a step like it, as all before it are then
				const size_t alike = again && same(here, out.back().asks)
					? rule[i].times - n : 1;
				add(out, std::move(here), alike);
				n += alike;
			}
			if (gone[i]) add(out, gone[i] == rule[i].times
				|| same(rule[i].asks, r.top()) ? rule[i].asks
					: region(out.back().asks), gone[i]);
		}
		return in_order(std::move(out));
	}

	/// The steps that stay when @p by updates @p older, the lasting steps of two
	/// rules about @p outputs.
	/// Also after values from which @p by cannot be kept, where it has a step: a
	/// later update can lead there.
	steps update(const steps& older, const steps& by, const group& outputs) {
		std::vector<choice> of;
		// nothing has to change after values from which both can be kept, so
		// there is nothing to weigh
		together([&](const region& x, const region& y, const region& kept,
			size_t times)
		{
			const region keeps = r.conj(x, y), free = answered(kept),
				left = r.minus(r.disj(keeps,
					r.minus(y, r.outputs(keeps, true))), free);
			of.push_back({ y, x, r.disj(r.conj(kept, free), left),
				several(left, outputs), times });
		}, older, by, lasting(both(older, by)));
		const auto gone = steps_over(of);
		for (size_t i = 0; i + 1 < of.size() && gone[i] == of[i].times; ++i) {
			of[i].open = r.bottom();
			if (same(of[i].steps, r.top())) of[i].stays = of[i].allowed;
		}
		// steps that differ in other outputs alone are followed by the same
		group read_back;
		for (const choice& c : of) for (const region* x : { &c.allowed, &c.steps })
			for (size_t k = 0; k < r.past_outputs(); ++k)
				if (!r.empty(r.minus(r.past(*x, k), *x)))
					read_back.insert(r.past_of(k));
		// no number is asked for where nothing is left to choose
		size_t open = 0;
		while (open < of.size() && r.empty(of[open].open)) ++open;
		numbers last;
		while (true) {
			steps out;
			wants more = wants::nothing;
			numbers next;
			for (size_t i = of.size(); i-- && more == wants::nothing; ) {
				choice& c = of[i];
				if (i < open) {
					add(out, c.stays, c.times);
					continue;
				}
				// the numbers after each of its steps so far, from the last one back
				std::vector<numbers> after;
				const size_t times = c.times - gone[i];
				for (size_t n = 0; n < times && more == wants::nothing; ) {
					r.tick();
					after.push_back(next);
					const numbers here = i + 1 == of.size() ? last : weigh(c, next);
					add(out, best(c, here, read_back, more), 1), ++n;
					// no step before these is chosen by its number
					if (i == open && n == times) break;
					next = asked_before(c, here);
					// when they come again, so do the steps before them; those are left
					// out where all of them stay alike
					const size_t round = static_cast<size_t>(after.end()
						- std::ranges::find_if(after, [&](const numbers& x) {
							return same(x, next); }));
					if (!round || out.back().times < round) continue;
					const size_t more_rounds = (times - n) / round * round;
					out.back().times += more_rounds, n += more_rounds;
				}
				if (more == wants::nothing) out.back().times += c.times - times;
			}
			if (more == wants::nothing || r.failed) return in_order(std::move(out));
			if (more == wants::total) count(of.back(), last);
			else compare(of.back(), last);
		}
	}

	/// The parts of a rule that ask something, in the order of their first
	/// outputs. @p leads are its lasting steps.
	std::vector<part> parts(const steps& leads) {
		std::vector<group> found;
		for (const stage& x : leads) for (group& own : apart(x.asks,
			[&](const region& y, const group& g) { return for_some(y, g); })) {
			std::erase_if(found, [&](const group& g) {
				if (std::ranges::none_of(g, [&](size_t k) {
					return own.contains(k); })) return false;
				own.insert(g.begin(), g.end());
				return true;
			});
			found.push_back(std::move(own));
		}
		// With no outputs the sole projection still restricts the inputs
		// or the values before the first step. The test below drops T.
		if (found.empty()) found.emplace_back();
		std::ranges::sort(found);
		std::vector<part> out;
		for (group& g : found) {
			const group others = without(all(), g);
			steps asks;
			bool some = false;
			for (const stage& x : leads) {
				region own = for_some(x.asks, others);
				some = some || !r.empty(r.minus(r.top(), own));
				add(asks, std::move(own), x.times);
			}
			asks.back().times = 1;
			if (some) out.push_back({ std::move(g), std::move(asks) });
		}
		return out;
	}

	/// The parts of the older rule revised by the parts of the update: those that
	/// share no output with the update stay as they are, the others are revised
	/// together with what ties them, and go to @p met as they were where the older
	/// one gives way.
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
			const steps now = update(x.older, x.by, x.outputs);
			if (met) {
				meeting m{ x.outputs, std::move(x.older), std::move(x.by), {}, {} };
				tell_changes(m, now);
				if (!m.changed.empty()) met->push_back(std::move(m));
			}
			// what the update has tied can fall apart again
			for (part& p : parts(now)) out.push_back(std::move(p));
		}
		std::ranges::sort(out, {}, &part::outputs);
		return out;
	}

	/// Whether @p now asks what @p older does after every value played before, also
	/// one after which the older one has no step: an update can lead there.
	bool same_after_all(const std::vector<part>& older, const std::vector<part>& now) {
		return std::ranges::equal(older, now, [&](const part& x, const part& y) {
			return x.outputs == y.outputs && same_steps(x.asks, y.asks); });
	}

	/// What @p p asks, with the stages of @p given at the steps at which it asks @p leads,
	/// the lasting steps of @p given, both as they speak of the outputs of @p p. nullopt
	/// unless that takes fewer stages, and what @p p asks is what lasts of it.
	std::optional<steps> as_given(const part& p, const steps& given,
		const steps& leads)
	{
		const group others = without(all(), p.outputs);
		steps out;
		together([&](const region& x, const region& y, const region& as, size_t n) {
			r.tick();
			add(out, same(x, for_some(y, others)) ? for_some(as, others) : x, n);
		}, p.asks, leads, given);
		if (out.size() >= p.asks.size() || !same_steps(lasting(out), p.asks))
			return std::nullopt;
		return out;
	}

private:
	R& r;
	const group fixed;
	const group uncounted;
	const size_t over;

	// What gives way of the older rule `m` where the steps `now` are left.
	void tell_changes(meeting& m, const steps& now) {
		group bound;
		together([&](const region& older, const region& left, size_t) {
			const region lost = r.conj(r.minus(left, older),
				r.outputs(older, true));
			if (r.empty(lost)) return;
			auto any = [&](region x, const group& g) {
				for (size_t k : g) x = r.output(x, k, true);
				return x;
			};
			const region there = r.outputs(lost, true),
				before = r.conj(older, there), after = r.conj(left, there);
			for (const group& g : apart(before, any))
				if (!r.empty(r.minus(lost, any(before, without(m.outputs, g)))))
					m.changed.insert(g.begin(), g.end());
			for (size_t k : m.outputs) {
				if (!same(before, any(before, { k }))) m.free.insert(k);
				if (!same(after, any(after, { k }))) bound.insert(k);
			}
		}, m.older, now);
		m.free = without(m.free, bound);
	}

	// The steps `here`, and those of `go` that lead to a step of either for all
	// inputs to come. First one step after the other, as many as there are values
	// before one: a value that is only handed on is gone by then, while a relation
	// of many such steps can take a table that doubles with each of them. What still
	// changes after that, as a counter does, may need as many steps as it has values:
	// there `r` is asked for a better way.
	region for_ever(const region& here, const region& go) {
		region all = r.disj(here, go);
		for (size_t n = 0; !r.failed; ++n) {
			if (n == r.past_outputs() + 1)
				if (auto x = r.for_ever(here, go)) return *x;
			region next = r.disj(here, r.conj(go, r.later(answered(all))));
			if (r.empty(r.minus(all, next))) break;
			all = std::move(next);
		}
		return all;
	}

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

	// Adds steps after those of `x`, to its last stage where they ask the same.
	void add(steps& x, region asks, size_t times) {
		if (!x.empty() && same(x.back().asks, asks)) x.back().times += times;
		else x.emplace_back(std::move(asks), times);
	}
	// Steps that were added from the last one back.
	static steps in_order(steps x) {
		std::ranges::reverse(x);
		if (!x.empty()) x.back().times = 1;
		return x;
	}
	// Calls `f` with what each rule asks, for as many steps in a row as neither
	// asks something else.
	template <typename F, typename... S>
	static void together(F&& f, const S&... rules) {
		const std::array<const steps*, sizeof...(S)> x{ &rules... };
		std::array<size_t, sizeof...(S)> at{}, gone{};
		while (true) {
			size_t n = SIZE_MAX;
			for (size_t i = 0; i < x.size(); ++i)
				if (at[i] + 1 < x[i]->size())
					n = std::min(n, (*x[i])[at[i]].times - gone[i]);
			const bool last = n == SIZE_MAX;
			[&]<size_t... I>(std::index_sequence<I...>) {
				f((*x[I])[at[I]].asks..., last ? 1 : n);
			}(std::index_sequence_for<S...>{});
			if (last) return;
			for (size_t i = 0; i < x.size(); ++i)
				if (at[i] + 1 < x[i]->size()
					&& (gone[i] += n) == (*x[i])[at[i]].times)
						++at[i], gone[i] = 0;
		}
	}
	bool same_steps(const steps& x, const steps& y) {
		bool alike = true;
		together([&](const region& a, const region& b, size_t) {
			alike = alike && same(a, b); }, x, y);
		return alike;
	}
	steps both(const steps& x, const steps& y) {
		steps out;
		together([&](const region& a, const region& b, size_t n) {
			out.emplace_back(r.conj(a, b), n); }, x, y);
		return out;
	}

	// How many steps of each stage are over; the last one goes on.
	std::vector<size_t> steps_over(const auto& stages) const {
		std::vector<size_t> out(stages.size());
		for (size_t i = 0, left = over; left && i + 1 < stages.size(); ++i)
			left -= out[i] = std::min(left, stages[i].times);
		return out;
	}

	// The finest groups of outputs that are independent in @p steps. The outputs
	// come in one after the other. A new one joins the groups it is tied to.
	// any(x, g) is `x` with every value of the outputs `g`.
	template <typename Any>
	std::vector<group> apart(const region& steps, Any&& any) {
		std::vector<group> found;
		group later = all(), so_far;
		for (size_t k : all()) {
			later.erase(k), so_far.insert(k);
			const region known = any(steps, later);
			group own{ k };
			std::erase_if(found, [&](const group& g) {
				r.tick();
				if (r.empty(r.minus(r.conj(any(known, g),
					any(known, without(so_far, g))), known))) return false;
				own.insert(g.begin(), g.end());
				return true;
			});
			found.push_back(std::move(own));
		}
		return found;
	}

	// A stage of the update: its steps, those the older rule allows, what stays of
	// them without a number, and what of it leaves a choice.
	struct choice {
		region steps, allowed, stays, open;
		size_t times;
		// per number, the steps that change no more outputs than that, as far as
		// they were asked for (changes)
		std::vector<region> now = {};
	};
	// The steps that change no more outputs than `n`.
	const region& changes(choice& c, size_t n) {
		if (c.now.empty()) {
			region close = c.allowed, pasts = c.allowed;
			for (size_t k = r.past_outputs(); k--; ) {
				const region none = r.minus(r.top(), r.outputs(close, true));
				if (r.empty(none)) break;
				region more = r.bottom();
				for (size_t i = 0; i < r.past_outputs(); ++i)
					if (!fixed.contains(r.past_of(i)))
						more = r.disj(more, r.past(pasts, i));
				pasts = std::move(more);
				close = r.disj(close, r.conj(pasts, none));
			}
			for (size_t k : uncounted) close = r.output(close, k, true);
			c.now.push_back(std::move(close));
		}
		while (c.now.size() <= std::min(n, r.step_outputs())) {
			region more = r.bottom();
			for (size_t i = 0; i < r.step_outputs(); ++i)
				more = r.disj(more, r.output(c.now.back(), i, true));
			c.now.push_back(std::move(more));
		}
		return c.now[std::min(n, r.step_outputs())];
	}
	// Whether each of the values before and inputs of the steps `x` has one of the
	// steps `y`.
	bool covers(const region& y, const region& x) {
		return r.empty(r.minus(x, r.outputs(y, true))); }
	// How many outputs steps change with those after them, and the values played
	// before such steps.
	struct numbers {
		// in the order of the numbers, what needs no more in all than each
		std::vector<std::pair<size_t, region>> total = {};
		// the numbers below this are known
		size_t known = 0;
		// the values after the steps by what is changed now, at the next step, and
		// so on; of the values before them once they are asked for (asked_before)
		typename R::order words = {};
		// how many steps ahead `words` looks, and whether more tell no two apart
		size_t ahead = 0;
		bool settled = false;
		size_t most() const { return total.empty() ? 0 : total.back().first; }
	};
	static constexpr size_t all_known = SIZE_MAX;
	enum class wants { nothing, total, words };

	// Those of the steps of a stage, when `next` are the numbers after them.
	numbers weigh(choice& c, const numbers& next) {
		numbers out{ {}, next.known, next.words, next.ahead, next.settled };
		if (next.total.empty()) return out;
		std::map<size_t, region> found;
		const auto& [far, all] = next.total.back();
		const region some = r.conj(c.steps, r.later(all));
		region any = r.bottom();
		// a step that changes more than one which is there and all that
		// can follow it is not the least
		for (size_t k = 0, most = r.step_outputs(); k <= most; ++k) {
			const region now = r.conj(c.steps, changes(c, k));
			for (const auto& [n, x] : next.total) {
				if (n + k >= next.known) break;
				region y = r.conj(now, r.later(x));
				any = r.disj(any, y);
				if (auto [at, fresh] = found.emplace(n + k, y); !fresh)
					at->second = r.disj(at->second, y);
			}
			if (most == r.step_outputs() && covers(any, some))
				most = std::min(most, k + far);
		}
		region upto = r.bottom();
		for (const auto& [n, x] : found) {
			if (r.empty(r.minus(x, r.outputs(upto, true)))) continue;
			upto = r.disj(upto, x);
			out.total.emplace_back(n, upto);
		}
		return out;
	}

	// The steps of a stage by what they change, each with those that change less.
	// Those that change more than `most` and more than another one for the same
	// values before and the same input are not told apart.
	std::vector<region> by_changes(choice& c, size_t most) {
		std::vector<region> out;
		for (size_t k = 0; k <= r.step_outputs(); ++k) {
			if (k > most && covers(out.back(), c.steps)) break;
			out.push_back(r.conj(c.steps, changes(c, k)));
		}
		out.push_back(c.steps);
		return out;
	}

	// The numbers of the values played before the steps `x` is about, less the
	// smallest of them: only what one is above another counts.
	numbers asked_before(choice& c, const numbers& x) {
		numbers out{ {}, x.known, r.order_before(c.steps, by_changes(c, x.most()),
			x.words), x.ahead + 1, x.settled };
		region upto = r.bottom();
		for (const auto& [n, y] : x.total)
			if (region w = answered(y); !r.empty(r.minus(w, upto)))
				out.total.emplace_back(n, upto = std::move(w));
		const size_t least = out.total.empty() ? 0 : out.total[0].first;
		for (auto& [n, _] : out.total) n -= least;
		if (out.known != all_known) out.known -= least;
		return out;
	}

	bool same(const numbers& x, const numbers& y) {
		return x.known == y.known && r.same(x.words, y.words)
			&& std::ranges::equal(x.total, y.total,
				[&](const auto& a, const auto& b) {
					return a.first == b.first && same(a.second, b.second); });
	}

	// The steps of a stage that stay, by their numbers `x`; sets `more` when they do
	// not tell it.
	region best(choice& c, const numbers& x, const group& read_back, wants& more) {
		region left = c.open, least = r.bottom();
		for (const auto& [_, y] : x.total) {
			const region found = r.conj(left, y);
			left = r.minus(left, r.outputs(found, true));
			least = r.disj(least, found);
		}
		if (!r.empty(left) && x.known != all_known) more = wants::total;
		least = r.least(r.disj(least, left), by_changes(c, x.most()), x.words);
		if (more == wants::nothing && !x.settled
			&& !r.empty(several(least, read_back))) more = wants::words;
		return r.disj(r.minus(c.stays, c.open), least);
	}

	// Asks for twice as many numbers of the last stage, whose steps are followed by
	// steps like them.
	void count(choice& c, numbers& x) {
		auto upto = [&](size_t n) {
			region y = r.bottom();
			for (const auto& [k, z] : x.total) if (k <= n) y = z;
			return y;
		};
		for (size_t n = x.known, end = 2 * n + 1; n < end && !r.failed; ++n) {
			region dear = r.bottom();
			for (size_t k = 1; k <= std::min(n, r.step_outputs()); ++k)
				if (const region less = upto(n - k); !r.empty(less))
					dear = r.disj(dear, r.conj(c.steps, r.conj(changes(c, k),
						r.later(answered(less)))));
			region all = for_ever(dear, r.conj(c.steps, changes(c, 0)));
			// no step leads from other values to these
			x.known = covers(all, r.conj(c.steps, r.later(answered(all))))
				? all_known : n + 1;
			if (!r.empty(r.minus(all, upto(n))))
				x.total.emplace_back(n, std::move(all));
			if (x.known == all_known) break;
		}
		x.words = {}, x.ahead = 0, x.settled = false;
	}

	// Compares the steps of the last stage by twice as many steps ahead.
	void compare(choice& c, numbers& x) {
		const auto upto = by_changes(c, x.most());
		for (const size_t end = 2 * x.ahead + 1;
			x.ahead < end && !x.settled && !r.failed; ++x.ahead)
				x.settled = !r.farther(x.words, c.steps, upto);
	}
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__REVISION_RULE_H__
