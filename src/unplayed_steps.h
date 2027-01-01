// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__UNPLAYED_STEPS_H__
#define __IDNI__TAU__UNPLAYED_STEPS_H__

// What an update finds at the steps before it.
//
// An update starts at the next step of a run. A read of it can fall on a step before that: on a
// value that the run played, on an input that the step skipped, on a sample that the run
// forgot, or on a step that never was, one before the run or, of an output, before the run had
// the stream. What nobody knows is one unknown value for each stream and step, the same in every
// text of the update (docs/design/revision.md). One program has to do for every value of an
// input that was skipped, so that one stays a read. The others are constants here, and the
// update is taken where the set of its programs is the same for each value of them
// (interpreter::with_steps_before_).

#include <algorithm>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "definitions.h"
#include "early_time.h"
#include "pointwise_revision.h"
#include "steps.h"
#include "tau_tree.h"

namespace idni::tau_lang {

template <NodeType node>
static bool keeps_value(tref fm, bool value);

// A goal whose truth persists in both directions can be asked past
// any finite prefix. Beyond the longest shift all moving reads are
// the continuation's. A fixed read or a past operator can still
// observe that prefix however late we ask.
template <NodeType node>
static bool independent_of_prefix(tref f) {
	using tau = tree<node>;
	const auto& t = tau::get(f);
	return !ltl_finite_routing() && (t.child_is(tau::wff_sometimes)
		|| t.child_is(tau::wff_always))
		&& keeps_value<node>(f, true) && keeps_value<node>(f, false)
		&& !t.find_top(is_child_past_quantifier<node>)
		&& !any_read<node>(f, fixed_before_start<node>);
}

// Whether @p n speaks of a variable other than a stream. The `t` of `o1[t]` is none.
template <NodeType node>
bool speaks_of_variable(tref n) {
	using tau = tree<node>;
	return std::ranges::any_of(tau::get(n).select_top(is<node, tau::variable>),
		std::not_fn(is_child<node, tau::io_var>));
}

template <NodeType node>
struct unplayed_steps {
	using tau = tree<node>;

	// What a read of a step before the update finds: a value that the run played, an input
	// that the step skipped, a sample that the run forgot, or a step that never was. Of the
	// last three `value` is the read at its step of the run. `own` is a step of the update.
	enum class found { own, played, skipped, forgotten, never };
	struct sample { found kind = found::own; tref value = nullptr; };
	// A read that finds nothing, at its step of the update.
	struct open_read { tref read = nullptr; int_t step = 0; bool discarded = false; };
	// A sample that nobody knows, forgotten or of a step that never was: the text in which it
	// was met, one unknown value for every text, and another one to put in its place.
	struct unknown_sample { open_read on; tref text = nullptr, value = nullptr, other = nullptr; };

	// How many steps the run played before the update.
	int_t start = 0;
	// What the read finds at a step of the update.
	std::function<sample(tref, int_t)> read;

	// A long stretch before the run is first tried with one value per stream.
	// Agreement then proves nothing, and a difference is one (`one_for_many`). Where
	// only a few steps would share a value each gets its own at once, and so does an
	// input that was skipped, which is another one at each step (`shared`).
	bool each_step = false, one_for_many = false, shared = false;
	bool has_skips = false;
	std::vector<unknown_sample> samples;

	// Fold played factors before finding intervals. A zero obtained by
	// identifying different dates would not justify dropping a lookback.
	tref fixed_values(tref f) const {
		const use_hooks_guard<node> hooks_on(true);
		const tref x = with_reads<node>(f, [&](tref v) -> tref {
			if (!fixed_before_start<node>(v)) return nullptr;
			const auto s = read(v, 0);
			return s.kind == found::played ? tau::trim(s.value) : nullptr;
		});
		return x == f ? f : tau::reget(x);
	}

	// Each read is asked only where its enclosing clocks can ask it. A
	// shared subformula is needed on the union of those sets of steps.
	tref with_samples(tref fm) {
		using namespace early_time_detail;
		const use_hooks_guard<node> hooks_on(true);
		text = fm;
		walked.clear();
		auto enter = [&](tref n, const step_set& when) {
			poll_limits();
			if (independent_of_prefix<node>(n)) return false;
			auto [it, first] = walked.try_emplace(n);
			auto& times = it->second.when;
			if (!first) {
				auto more = unite(times, when);
				if (more.iv == times.iv) return false;
				times = std::move(more);
			} else times = when;
			return !is_read_comparison<node>(n);
		};
		auto skip = [](tref, size_t) {};
		if (get_deepest_lookback<node>(fm))
			early_time_detail::walk<node>(fm, step_set{ { { 0, 0 } } }, false, skip, enter, false);
		return walk(fm);
	}

	// @p text as its first step asks it: a past operator that is asked there alone is its
	// right operand at that step, for it begins there and has seen nothing. The rest stays
	// as it is written.
	static tref at_first_step(tref text) {
		const use_hooks_guard<node> hooks_off(false);
		// An unsettled operator can ask its children at other steps.
		auto at_it = [](tref n) { return visit_wff<node>(n)
			&& !is_temporal_quantifier<node>(n); };
		auto there = [](tref n) {
			while (is_child_past_quantifier<node>(n)) n = tau::get(n)[0].second();
			if (!is_read_comparison<node>(n) && !tau::get(n).child_is(tau::constraint))
				return n;
			return with_reads<node>(constraints_at<node>(n, 0), [](tref v) {
				return is_io_initial<node>(v) ? nullptr
					: read_at_step<node>(v, steps_ahead<node>(v)); });
		};
		auto first = [&](tref n) { return is_child_past_quantifier<node>(n)
			? pre_order<node>(n).apply_unique(there, at_it) : n; };
		return pre_order<node>(text).apply_unique(first, at_it);
	}

	// @p text where an always statement that its clocks ask at
	// step zero alone, as `G ([t = 0] -> O a && b)`, asks its past operators there too.
	static tref past_at_only_step(tref text) {
		const use_hooks_guard<node> hooks_on(true);
		text = at_first_step(text);
		subtree_map<node, tref> asked;
		for (tref s : tau::get(text).select_top(is_child_temporal_quantifier<node>)) {
			if (!tau::get(s).child_is(tau::wff_always)) continue;
			const tref body = tau::trim2(s);
			const auto fails = early_time_detail::truth_steps<node>(body).second;
			if (fails.iv.empty() || !fails.iv.back().second)
				asked.emplace(s, tau::build_wff_always(at_first_step(body)));
		}
		return asked.empty() ? text : rewriter::replace<node>(text, asked);
	}

	// What the clocks of @p text alone say on every trace, nullopt where they do not decide.
	static std::optional<bool> decided_by_clocks(tref text) {
		using namespace early_time_detail;
		if (refused_by_clocks(text)) return false;
		text = at_first_step(text);
		subtree_map<node, tref> held;
		for (tref s : tau::get(text).select_top(is_child_temporal_quantifier<node>)) {
			if (!tau::get(s).child_is(tau::wff_always)
				|| !truth_steps<node>(tau::trim2(s)).second.iv.empty()) return std::nullopt;
			held.emplace(s, tau::_T());
		}
		if (!held.empty()) text = rewriter::replace<node>(text, held);
		if (has_step(truth_steps<node>(text).second, 0)) return std::nullopt;
		return true;
	}

	// The first step at which the clocks of @p text alone make it F, where they make it F on
	// every trace: an always statement is, where they make its body F at some step.
	static std::optional<size_t> refused_by_clocks(tref text) {
		using namespace early_time_detail;
		auto holds_at_0 = [](tref n) { return has_step(truth_steps<node>(n).first, 0); };
		text = at_first_step(text);
		subtree_map<node, tref> broken;
		size_t first = early_time_never;
		for (tref s : tau::get(text).select_top(is_child_temporal_quantifier<node>))
			if (tau::get(s).child_is(tau::wff_always)) {
				const tref body = tau::trim2(s);
				const size_t no = !holds_at_0(at_first_step(body)) ? 0
					: complement(truth_steps<node>(body).first).min();
				if (no == early_time_never) continue;
				broken.emplace(s, tau::_F());
				first = std::min(first, no);
			}
		const use_hooks_guard<node> hooks_on(true);
		if (!broken.empty()) text = rewriter::replace<node>(text, broken);
		if (holds_at_0(text)) return std::nullopt;
		return broken.empty() ? 0 : first;
	}

private:
	tref text = nullptr;
	struct part {
		early_time_detail::step_set when = early_time_detail::step_set::all();
		tref value = nullptr;
	};
	subtree_map<node, part> walked;
	subtree_map<node, size_t> unknown;

	tref walk(tref n) {
		auto& p = walked[n];
		if (p.value) return p.value;
		poll_limits();
		const auto& t = tau::get(n);
		if (independent_of_prefix<node>(n) || t.is(tau::bf) || t.is(tau::variable))
			return p.value = n;
		if (is_read_comparison<node>(n)) {
			const tref both = t.child_is(tau::bf_interval) ? comparisons_of_interval<node>(n) : nullptr;
			return p.value = comparison(both ? both : n, p.when);
		}
		return p.value = rewrite_children<node>(n, [&](tref c, size_t) { return walk(c); });
	}

	// What stands for the sample @p v, a read at a step of the run, that nobody knows.
	tref value_of(tref v, bool skipped, const open_read& on) {
		const size_t type = tau::get(v).get_ba_type();
		if (skipped) {
			has_skips = true;
			return tau::get(tau::bf, read_at_step<node>(v, get_io_time_point<node>(v) - start));
		}
		const bool group = !each_step && get_io_time_point<node>(v) < 0;
		const auto [it, first] = unknown.try_emplace(
			group ? read_at_step<node>(v, -1) : v, samples.size());
		if (first) {
			// A sample predates every input path, even under a complement.
			auto fresh = [&, n = samples.size()](const char* which) {
				return tau::build_bf_uconst("", "sample_" + std::to_string(n) + which, type); };
			samples.push_back({ on, text, fresh("[past]"), fresh("[other past]") });
		} else if (group) {
			auto& known = samples[it->second];
			shared |= known.on.step != on.step || !tau::subtree_equals(known.on.read, on.read);
			// The stretch is named, not a fixed step that happens to be read beside it.
			if (is_io_initial<node>(known.on.read) && !is_io_initial<node>(on.read))
				known.on = on, known.text = text;
		}
		return samples[it->second].value;
	}

	// The comparison @p a with what its reads find at each step.
	tref comparison(tref a, const early_time_detail::step_set& when) {
		const trefs reads = tau::get(a).select_top(is_child<node, tau::io_var>);
		// @p a where its reads @p vs are asked at the step @p j of the update
		auto at_step = [&](const trefs& vs, int_t j) {
			subtree_map<node, tref> values;
			for (tref v : vs) if (const sample s = read(v, j); s.kind != found::own)
				values.emplace(tau::get(tau::bf, v), s.kind == found::played ? s.value
					: value_of(s.value, s.kind == found::skipped,
						{ v, j, s.kind == found::forgotten }));
			// (a comparison that can stay is read again, which folds `x = x`)
			return values.empty() ? tau::reget(a) : rewriter::replace<node>(a, values);
		};
		if (when.iv.empty()) return tau::_T();
		if (when.iv.size() == 1 && when.min() == when.iv.front().second
			&& std::in_range<int_t>(when.min()))
			return at_step(reads, static_cast<int_t>(when.min()));
		trefs fixed = reads, relative = reads;
		std::erase_if(fixed, [](tref v) { return !is_io_initial<node>(v); });
		std::erase_if(relative, is_io_initial<node>);
		const int_t k = get_max_shift<node>(relative);
		const tref later = at_step(fixed, 0);
		if (std::cmp_greater_equal(when.min(), k)) return later;
		// Split only intervals the clocks can reach. From k on, all
		// relative reads belong to the continuation.
		const std::string t = relative_time_variable<node>(a);
		trefs cases;
		for (const auto& [lo, hi] : when.iv) {
			if (std::cmp_greater_equal(lo, k)) break;
			const int_t first = static_cast<int_t>(lo);
			const int_t end = std::cmp_less(hi, k) ? static_cast<int_t>(hi) + 1 : k;
			std::set<int_t> begins{ first, end };
			for (tref v : relative) {
				const int_t back = get_io_var_shift<node>(v);
				for (int_t j = each_step ? first : std::max(first, back - start);
					j <= back && j < end; ++j) poll_limits(), begins.insert(j);
			}
			for (auto it = begins.begin(); *it < end;) {
				poll_limits();
				const int_t j = *it++, last = *it - 1;
				if (j != last) (last - j < 16 ? shared : one_for_many) = true;
				const tref here = j == last ? step_clock<node>(tau::ctn_eq, t, j)
					: tau::build_wff_and(step_clock<node>(tau::ctn_gteq, t, j),
						step_clock<node>(tau::ctn_lteq, t, last));
				cases.push_back(tau::build_wff_and(here, at_step(reads, j)));
			}
		}
		if (std::cmp_greater_equal(when.iv.back().second, k))
			cases.push_back(tau::build_wff_and(step_clock<node>(tau::ctn_gteq, t, k), later));
		return tau::build_wff_or(cases);
	}

};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__UNPLAYED_STEPS_H__
