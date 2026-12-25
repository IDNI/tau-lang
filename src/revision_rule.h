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
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <utility>
#include <vector>

namespace idni::tau_lang {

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

	explicit revision_rule(R& regions) : r(regions) {}

	/// What @p rule asks when its program also meets @p goal once: at the first
	/// step at which it can for every input. @p begins tells whether the values
	/// played are among those of a region; nullopt when no step is one.
	template <typename F>
	std::optional<steps> once(const steps& rule, const steps& goal, F&& begins) {
		size_t first = 0;
		for (const steps* x : { &rule, &goal }) {
			size_t n = 0;
			for (const stage& s : *x) if (&s != &x->back()) n += s.times;
			first = std::max(first, n);
		}
		// what has to be played before the step `first`; when it comes again, so
		// does all that is asked before
		std::vector<region> asked;
		for (size_t n = 0; !r.failed; ++n) {
			r.tick();
			steps out = met_at(rule, goal, n);
			const steps kept = lasting(out);
			if (begins(answered(kept.front().asks))) return out;
			if (n < first) continue;
			region now = answered(at(kept, first));
			if (std::ranges::any_of(asked, [&](const region& x) {
				return same(x, now); })) break;
			asked.push_back(std::move(now));
		}
		return std::nullopt;
	}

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
	steps lasting(const steps& rule) {
		region last = rule.back().asks;
		while (!r.failed) {
			region next = r.conj(rule.back().asks, r.later(answered(last)));
			if (r.empty(r.minus(last, next))) break;
			last = std::move(next);
		}
		steps out{ last };
		for (size_t i = rule.size() - 1; i--; ) {
			bool again = false;
			for (size_t n = 0; n < rule[i].times && !r.failed; again = true) {
				r.tick();
				region here = r.conj(rule[i].asks,
					r.later(answered(out.back().asks)));
				// followed by a step like it, as all before it are then
				const size_t alike = again && same(here, out.back().asks)
					? rule[i].times - n : 1;
				add(out, std::move(here), alike);
				n += alike;
			}
		}
		return in_order(std::move(out));
	}

	/// The steps that stay when @p by updates @p older, two rules about @p outputs.
	/// Also after values from which @p by cannot be kept, where it has a step: a
	/// later update can lead there.
	steps update(const steps& older, const steps& by, const group& outputs) {
		std::vector<choice> of;
		together(lasting(older), lasting(by),
			[&](const region& x, const region& y, size_t times) {
				const region keeps = r.conj(x, y),
					stays = r.disj(keeps, r.minus(y, r.outputs(keeps, true)));
				of.push_back({ y, x, stays, several(stays, outputs), times }); });
		// steps that differ in other outputs alone are followed by the same
		group read_back;
		for (const choice& c : of) for (const region* x : { &c.allowed, &c.steps })
			for (size_t k = 0; k < r.past_outputs(); ++k)
				if (!r.empty(r.minus(r.past(*x, k), *x)))
					read_back.insert(r.past_of(k));
		// no number is asked for where nothing is left to choose
		size_t open = of.size();
		while (open && r.empty(of[open - 1].open)) --open;
		if (open) for (choice& c : of) c.now = changed(c.allowed);
		numbers last{ {}, 0, in_words(of.back(), { r.top() }) };
		while (true) {
			steps out;
			wants more = wants::nothing;
			numbers next;
			for (size_t i = of.size(); i-- && more == wants::nothing; ) {
				const choice& c = of[i];
				if (!open) {
					add(out, c.stays, c.times);
					continue;
				}
				for (size_t n = 0; n < c.times && more == wants::nothing; ) {
					r.tick();
					const bool end = i + 1 == of.size();
					const numbers here = end ? last : weigh(c, next);
					numbers before = asked_before(here);
					// numbers that all grow by the same change no choice; one that is
					// not known can grow otherwise
					auto grown = end ? std::nullopt : apart(before, next);
					if (grown && *grown && next.known != all_known) grown.reset();
					const size_t alike = grown ? c.times - n : 1;
					add(out, best(c, here, read_back, more), alike);
					if (grown) for (auto& [k, _] : before.total)
						k += *grown * (alike - 1);
					next = std::move(before), n += alike;
				}
			}
			if (more == wants::nothing || r.failed) return in_order(std::move(out));
			if (more == wants::total) count(of.back(), last);
			else compare(of.back(), last);
		}
	}

	/// The parts of @p rule that ask something, in the order of their first
	/// outputs.
	std::vector<part> parts(const steps& rule) {
		const steps leads = lasting(rule);
		std::vector<group> found;
		for (const stage& x : leads) for (group& own : apart(x.asks)) {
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
			for (const stage& x : leads) {
				const region kept = answered(x.asks);
				// a step that broke this part changes nothing in what it asks
				// next, so its own values before need not be such that it can be
				// kept
				region own = for_some(r.conj(for_some(kept, g), x.asks), others);
				some = some || !r.empty(r.minus(for_some(kept, others), own));
				add(asks, std::move(own), x.times);
			}
			asks.back().times = 1;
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

	bool same(const region& x, const region& y) {
		return r.empty(r.minus(x, y)) && r.empty(r.minus(y, x)); }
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
	// What a rule asks at its n-th step.
	static const region& at(const steps& x, size_t n) {
		size_t i = 0;
		while (i + 1 < x.size() && n >= x[i].times) n -= x[i++].times;
		return x[i].asks;
	}
	// `rule`, and `goal` too at the n-th step.
	steps met_at(const steps& rule, const steps& goal, size_t n) {
		steps out;
		size_t i = 0, before = n;
		for (; i + 1 < rule.size() && before >= rule[i].times; ++i)
			before -= rule[i].times, out.push_back(rule[i]);
		if (before) out.emplace_back(rule[i].asks, before);
		out.emplace_back(r.conj(rule[i].asks, at(goal, n)));
		if (i + 1 == rule.size() || before + 1 < rule[i].times)
			out.emplace_back(rule[i].asks, i + 1 == rule.size() ? 1
				: rule[i].times - before - 1);
		for (++i; i < rule.size(); ++i) out.push_back(rule[i]);
		return out;
	}
	// Calls `f` with what each rule asks, for as many steps in a row as neither
	// asks something else.
	template <typename F>
	static void together(const steps& x, const steps& y, F&& f) {
		size_t i = 0, j = 0, gone_x = 0, gone_y = 0;
		while (true) {
			const bool last_x = i + 1 == x.size(), last_y = j + 1 == y.size();
			const size_t n = std::min(
				last_x ? SIZE_MAX : x[i].times - gone_x,
				last_y ? SIZE_MAX : y[j].times - gone_y);
			f(x[i].asks, y[j].asks, last_x && last_y ? 1 : n);
			if (last_x && last_y) return;
			if (!last_x && (gone_x += n) == x[i].times) ++i, gone_x = 0;
			if (!last_y && (gone_y += n) == y[j].times) ++j, gone_y = 0;
		}
	}
	steps both(const steps& x, const steps& y) {
		steps out;
		together(x, y, [&](const region& a, const region& b, size_t n) {
			out.emplace_back(r.conj(a, b), n); });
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

	// A stage of the update: its steps, those the older rule allows, what stays of
	// them without a number, and what of it leaves a choice.
	struct choice {
		region steps, allowed, stays, open;
		size_t times;
		// per number, the steps that change no more outputs than that
		std::vector<region> now = {};
	};
	// How many outputs steps change with those after them, and the values played
	// before such steps.
	struct numbers {
		// in the order of the numbers, what needs no more in all than each
		std::vector<std::pair<size_t, region>> total = {};
		// the numbers below this are known
		size_t known = 0;
		// in the order of what is changed now, at the next step, and so on; each
		// region holds those before it
		std::vector<region> words = {};
		// whether more steps ahead tell no two of them apart
		bool settled = false;
	};
	static constexpr size_t all_known = SIZE_MAX;
	enum class wants { nothing, total, words };

	// Those of the steps of a stage, when `next` are the numbers after them.
	numbers weigh(const choice& c, const numbers& next) {
		numbers out{ {}, next.known, in_words(c, next.words), next.settled };
		std::map<size_t, region> found;
		for (const auto& [n, x] : next.total) {
			const region then = r.later(x);
			for (size_t k = 0; k < c.now.size() && n + k < next.known; ++k) {
				region y = r.conj(c.steps, r.conj(c.now[k], then));
				if (auto [at, fresh] = found.emplace(n + k, y); !fresh)
					at->second = r.disj(at->second, y);
			}
		}
		region upto = r.bottom();
		for (const auto& [n, x] : found) {
			if (r.empty(r.minus(x, upto))) continue;
			upto = r.disj(upto, x);
			out.total.emplace_back(n, upto);
		}
		return out;
	}

	// The steps of a stage in the order of what they change now, and those that are
	// alike in it in the order `then` of the values they lead to.
	std::vector<region> in_words(const choice& c, const std::vector<region>& then) {
		std::vector<region> after, out;
		for (const region& x : then) after.push_back(r.later(x));
		region upto = r.bottom();
		for (size_t k = 0; k <= c.now.size(); ++k) {
			const region x = k < c.now.size() ? r.conj(c.steps, c.now[k]) : c.steps,
				before = k ? r.conj(c.steps, c.now[k - 1]) : r.bottom();
			for (const region& y : after) {
				region more = r.disj(before, r.conj(x, y));
				if (r.empty(r.minus(more, upto))) continue;
				out.push_back(upto = std::move(more));
			}
		}
		return out;
	}

	// The numbers of the values played before the steps `x` is about.
	numbers asked_before(const numbers& x) {
		numbers out{ {}, x.known, {}, x.settled };
		region upto = r.bottom();
		for (const auto& [n, y] : x.total)
			if (region w = answered(y); !r.empty(r.minus(w, upto)))
				out.total.emplace_back(n, upto = std::move(w));
		upto = r.bottom();
		for (const region& y : x.words)
			if (region w = answered(y); !r.empty(r.minus(w, upto)))
				out.words.push_back(upto = std::move(w));
		return out;
	}

	// By how much each number of `x` is above the one of `y`, where it is the same
	// for all.
	std::optional<size_t> apart(const numbers& x, const numbers& y) {
		if (x.total.size() != y.total.size() || x.words.size() != y.words.size())
			return std::nullopt;
		const size_t by = x.total.empty() ? 0
			: x.total[0].first - y.total[0].first;
		for (size_t i = 0; i < x.total.size(); ++i)
			if (x.total[i].first - y.total[i].first != by
				|| !same(x.total[i].second, y.total[i].second))
					return std::nullopt;
		for (size_t i = 0; i < x.words.size(); ++i)
			if (!same(x.words[i], y.words[i])) return std::nullopt;
		return by;
	}

	// The steps of a stage that stay, by their numbers `x`; sets `more` when they do
	// not tell it.
	region best(const choice& c, const numbers& x, const group& read_back,
		wants& more)
	{
		region left = c.open, least = r.bottom();
		auto take = [&](const region& y) {
			region found = r.conj(left, y);
			left = r.minus(left, r.outputs(found, true));
			least = r.disj(least, found);
		};
		for (const auto& [_, y] : x.total) take(y);
		if (!r.empty(left) && x.known != all_known) more = wants::total;
		left = r.disj(std::exchange(least, r.bottom()), left);
		for (const region& y : x.words) take(y);
		if (more == wants::nothing && !x.settled
			&& !r.empty(several(least, read_back))) more = wants::words;
		return r.disj(r.minus(c.stays, c.open), least);
	}

	// Asks for twice as many numbers of the last stage, whose steps are followed by
	// steps like them.
	void count(const choice& c, numbers& x) {
		const size_t most = c.now.size() - 1;
		auto upto = [&](size_t n) {
			region y = r.bottom();
			for (const auto& [k, z] : x.total) if (k <= n) y = z;
			return y;
		};
		for (size_t n = x.known, end = 2 * n + 1; n < end && !r.failed; ++n) {
			// the next ones are made of these alone
			if (n > most && (x.total.empty() || x.total.back().first < n - most)) {
				x.known = all_known;
				return;
			}
			region dear = r.bottom(), all = c.steps;
			for (size_t k = 1; k <= std::min(n, most); ++k)
				dear = r.disj(dear, r.conj(c.steps, r.conj(c.now[k],
					r.later(answered(upto(n - k))))));
			while (!r.failed) {
				region next = r.disj(dear, r.conj(c.steps,
					r.conj(c.now[0], r.later(answered(all)))));
				if (r.empty(r.minus(all, next))) break;
				all = std::move(next);
			}
			if (!r.empty(r.minus(all, upto(n)))) x.total.emplace_back(n, all);
			x.known = n + 1;
		}
	}

	// Compares the steps of the last stage by twice as many steps ahead.
	void compare(const choice& c, numbers& x) {
		for (size_t n = x.words.size() + 1; n-- && !x.settled && !r.failed; ) {
			auto finer = in_words(c, asked_before(x).words);
			x.settled = finer.size() == x.words.size();
			x.words = std::move(finer);
		}
	}
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__REVISION_RULE_H__
