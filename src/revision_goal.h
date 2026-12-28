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
	using revision = revision_rule<R>;
	using steps = typename revision::steps;
	revision of(r);
	auto first_steps = [](const steps& x) {
		size_t n = 0;
		for (size_t i = 0; i + 1 < x.size(); ++i) n += x[i].times;
		return n;
	};
	// `rule`, and `goal` too at the n-th step
	auto met_at = [&](size_t n) {
		const rule_cursor here(rule, n);
		steps out(rule.begin(), here.at);
		const region& asks = here.at->asks;
		if (here.used) out.emplace_back(asks, here.used);
		out.emplace_back(r.conj(asks, rule_cursor(goal, n).at->asks));
		if (here.at == here.last) out.emplace_back(asks);
		else if (here.left() > 1) out.emplace_back(asks, here.left() - 1);
		out.insert(out.end(), std::next(here.at), rule.end());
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
		region now = of.answered(rule_cursor(kept, first).at->asks);
		if (std::ranges::any_of(asked, [&](const region& x) {
			return of.same(x, now); })) break;
		asked.push_back(std::move(now));
	}
	return std::nullopt;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__REVISION_GOAL_H__
