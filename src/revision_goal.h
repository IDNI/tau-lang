// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// A goal of an update beside its rules: something to be met once, at any step.
//
// A program that keeps only what the update asks at every step may never meet it.
// The rules of the update are then taken with the goal at one step, the first one at
// which a program can meet it whatever the inputs are, and what gives way to them is
// told as for any other rule (revision_rule.h).

#ifndef __IDNI__TAU__REVISION_GOAL_H__
#define __IDNI__TAU__REVISION_GOAL_H__

#include "revision_rule.h"

namespace idni::tau_lang {

/// What @p rule asks when its program also meets @p goal once: at the first step at
/// which it can for every input. @p begins tells whether the values played are among
/// those of a region; nullopt when no step is one.
template <typename R, typename F>
std::optional<typename revision_rule<R>::steps> rule_meeting_goal(R& r,
	const typename revision_rule<R>::steps& rule,
	const typename revision_rule<R>::steps& goal, F&& begins)
{
	using region = typename R::region;
	using steps = typename revision_rule<R>::steps;
	revision_rule<R> of(r);
	auto first_steps = [](const steps& x) {
		size_t n = 0;
		for (size_t i = 0; i + 1 < x.size(); ++i) n += x[i].times;
		return n;
	};
	auto at = [](const steps& x, size_t n) -> const region& {
		size_t i = 0;
		while (i + 1 < x.size() && n >= x[i].times) n -= x[i++].times;
		return x[i].asks;
	};
	// `rule`, and `goal` too at the n-th step
	auto met_at = [&](size_t n) {
		steps out;
		size_t i = 0, before = n;
		for (; i + 1 < rule.size() && before >= rule[i].times; ++i)
			before -= rule[i].times, out.push_back(rule[i]);
		if (before) out.emplace_back(rule[i].asks, before);
		out.emplace_back(r.conj(rule[i].asks, at(goal, n)));
		const bool last = i + 1 == rule.size();
		if (last || before + 1 < rule[i].times)
			out.emplace_back(rule[i].asks,
				last ? 1 : rule[i].times - before - 1);
		for (++i; i < rule.size(); ++i) out.push_back(rule[i]);
		return out;
	};
	const size_t first = std::max(first_steps(rule), first_steps(goal));
	// what has to be played before the step `first`; when it comes again, so
	// does all that is asked before
	std::vector<region> asked;
	for (size_t n = 0; !r.failed; ++n) {
		r.tick();
		steps out = met_at(n);
		const steps kept = of.lasting(out);
		if (begins(of.answered(kept.front().asks))) return out;
		if (n < first) continue;
		region now = of.answered(at(kept, first));
		if (std::ranges::any_of(asked, [&](const region& x) {
			return of.same(x, now); })) break;
		asked.push_back(std::move(now));
	}
	return std::nullopt;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__REVISION_GOAL_H__
