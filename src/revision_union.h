// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Rules that leave a choice: `{ A } | { B }` is a program of A or one of B, chosen
// before the next input is read. So a specification can hold some rules in several
// ways. A run plays the first way of each, and an update meets all of them.
//
// The rules leave open which of their ways a run goes on with, also one that the steps
// played did not follow. So both choices are made at the update, and each is one more
// output that never changes from then on. What the update leaves is then told as for
// any rule (revision_rule.h).

#ifndef __IDNI__TAU__REVISION_UNION_H__
#define __IDNI__TAU__REVISION_UNION_H__

#include <bit>
#include <functional>
#include <numeric>

#include "revision_rule_text.h"

namespace idni::tau_lang {

// Defined in interpreter.tmpl.h.
template <NodeType node>
trefs constants_of(tref fm);

/// @p fm with each value of the constants that a union compiles to.
template <NodeType node>
trefs sides_of_union(tref fm) {
	using tau = tree<node>;
	for (tref c : constants_of<node>(fm)) {
		const tref u = tau::get(c).find_top(is_uconst<node>);
		const std::string name = u ? tau::get(u).get_string() : "";
		if (!is_hidden_choice_constant_name(name)
			|| is_hidden_prediction_constant_name(name)) continue;
		const size_t type = tau::get(c).get_ba_type();
		trefs out;
		for (tref x : { tau::_0(type), tau::_1(type) })
			std::ranges::copy(sides_of_union<node>(rewriter::replace<node>(
				fm, subtree_map<node, tref>{ { c, x } })),
				std::back_inserter(out));
		return out;
	}
	return { fm };
}

/// Rules of a run and those of an update that share an output with them, or with others
/// that do; one of the two asks nothing where the other one stands alone.
struct ways_meeting { rule_ways older, by; };

template <NodeType node>
std::vector<ways_meeting> ways_that_meet(const std::vector<rule_ways>& older,
	const std::vector<rule_ways>& by)
{
	std::vector<ways_meeting> out;
	rule_ways nothing;
	nothing.add<node>(tree<node>::_T());
	auto put = [&](ways_meeting one) {
		auto shares = [&](const rule_ways& x) {
			return x.shares(one.older.outputs) || x.shares(one.by.outputs); };
		std::erase_if(out, [&](const ways_meeting& x) {
			if (!shares(x.older) && !shares(x.by)) return false;
			one = { x.older.with<node>(one.older), x.by.with<node>(one.by) };
			return true;
		});
		out.push_back(std::move(one));
	};
	for (const rule_ways& x : older) put({ x, nothing });
	for (const rule_ways& x : by) put({ nothing, x });
	return out;
}

/// The value of a stream at a step before those of an update, nullptr where the run
/// has none.
using value_before = std::function<tref(tref, int_t)>;

/// What each of @p rules asks from step @p start on, at the same steps in a row, and
/// how many these are; the last ones are followed by steps like them. An input that
/// was played stands with its value, and an output too when @p outputs says so.
/// nullopt when the run has no such value.
template <NodeType node>
std::optional<std::vector<std::pair<trefs, size_t>>> side_by_side(
	const std::vector<std::vector<asked_steps>>& rules, const int_t start,
	const value_before& played, const bool outputs)
{
	using tau = tree<node>;
	auto reads = [&](tref f) {
		trefs vs = tau::get(f).select_top(is_child<node, tau::io_var>);
		std::erase_if(vs, [&](tref v) {
			return !outputs && !is_input_stream<node>(v); });
		return vs;
	};
	int_t reach = 0;
	for (const auto& rule : rules) for (const auto& x : rule)
		for (tref v : reads(x.asks))
			reach = std::max(reach, get_io_var_shift<node>(v));
	std::vector<std::pair<trefs, size_t>> out;
	// per rule, its stage and the steps of it that are over
	std::vector<std::pair<size_t, size_t>> at(rules.size());
	for (int_t n = 0;; ) {
		trefs asks;
		size_t steps = n < reach ? 1 : 0;
		for (size_t i = 0; i < rules.size(); ++i) {
			const asked_steps& x = rules[i][at[i].first];
			subtree_map<node, tref> known;
			for (tref v : reads(x.asks))
				if (const int_t back = get_io_var_shift<node>(v); back > n) {
					const tref value = played(v, start + n - back);
					if (!value) return std::nullopt;
					known.emplace(v, value);
				}
			asks.push_back(known.empty() ? x.asks
				: rewriter::replace<node>(x.asks, known));
			if (at[i].first + 1 == rules[i].size()) continue;
			const size_t left = x.steps - at[i].second;
			steps = steps ? std::min(steps, left) : left;
		}
		out.emplace_back(std::move(asks), steps ? steps : 1);
		if (!steps) return out;
		n += static_cast<int_t>(steps);
		for (size_t i = 0; i < rules.size(); ++i) {
			auto& [stage, over] = at[i];
			if (stage + 1 < rules[i].size()
				&& (over += steps) == rules[i][stage].steps)
					++stage, over = 0;
		}
	}
}

/// The update holds all along, including the equations of the memory of
/// every way. The older rule need only hold from some step on.
template <NodeType node>
tref continuation_of_way(tref older, const std::vector<asked_steps>& by,
	int_t start, const value_before& played)
{
	using tau = tree<node>;
	int_t back = 0;
	for (const auto& x : by)
		back = std::max(back, get_deepest_lookback<node>(x.asks));
	if (!back) {
		// Every window of the repeating rule can be reached afresh.
		const tref last = build_wff_and<node>(older, by.back().asks);
		const auto depth = get_deepest_lookback<node>(last);
		return tau::build_wff_always(depth ? body_asking<node>(
			{ { tau::_T(), static_cast<size_t>(depth) }, { last } }, 0) : last);
	}
	const auto rows = side_by_side<node>({ by }, start, played, true);
	if (!rows) return nullptr;
	// Start after the lookback. The first rows already have the values
	// played in place of every read before the start.
	std::vector<asked_steps> steps{ { tau::_T(), static_cast<size_t>(back) } };
	for (const auto& [asks, times] : *rows) steps.push_back({ asks.front(), times });
	return build_wff_and<node>(tau::build_wff_always(body_asking<node>(steps, 0)),
		tau::build_wff_sometimes(tau::build_wff_always(older)));
}

/// Ways of rules, each with a way of the update.
using way_pairs = std::vector<std::pair<size_t, size_t>>;

/// The ways of @p older, each with a way of @p by, that a run can go on with so that
/// the least gives way. A change of a bit of @p memory is not counted.
template <NodeType node>
result<std::optional<way_pairs>> nearest_ways(
	const std::vector<std::vector<asked_steps>>& older,
	const std::vector<std::vector<asked_steps>>& by, const int_t start,
	const value_before& played, const bits_of_memory& memory)
{
	using tau = tree<node>;
	result<std::optional<way_pairs>> r;
	const size_t type = get_ba_type_id<node>(bool_carrier_type<node>());
	// the choice `name` of one of `of` is said by outputs that hold the bits of its
	// number; the k-th of them, so many steps back, is 0
	auto is_0 = [&](const std::string& name, size_t k, size_t back) {
		return tau::build_bf_eq_0(build_out_var_at_t_minus<node>(
			name + std::to_string(k), back, type)); };
	auto digits = [](size_t of) {
		return static_cast<size_t>(std::bit_width(of - 1)); };
	auto is = [&](const std::string& name, size_t of, size_t i) {
		trefs all;
		for (size_t k = 0; k < digits(of); ++k) all.push_back(i >> k & 1
			? tau::build_wff_neg(is_0(name, k, 0)) : is_0(name, k, 0));
		return build_wff_and<node>(all);
	};
	auto one_of = [&](const std::string& name, size_t of) {
		trefs any;
		for (size_t i = 0; i < of; ++i) any.push_back(is(name, of, i));
		return build_wff_or<node>(any);
	};
	auto held = [&](const std::string& name, size_t of) {
		trefs all;
		for (size_t k = 0; k < digits(of); ++k) all.push_back(
			tau::build_wff_equiv(is_0(name, k, 0), is_0(name, k, 1)));
		return build_wff_and<node>(all);
	};
	const std::string ran = "_w_ran", side = "_w_side";
	const auto held_both = build_wff_and<node>(trefs{ held(ran, older.size()),
		held(side, by.size()) });
	// the rules by their choice, which is there from the step just played on
	auto joined = [&](const std::string& name, tref first,
		const std::vector<std::vector<asked_steps>>& rules)
		-> std::optional<std::vector<asked_steps>>
	{
		const auto rows = side_by_side<node>(rules, start, played, false);
		if (!rows) return std::nullopt;
		std::vector<asked_steps> out{ { first, 1 } };
		for (const auto& [asks, steps] : *rows) {
			trefs all{ held_both };
			for (size_t i = 0; i < asks.size(); ++i) all.push_back(
				tau::build_wff_imply(is(name, rules.size(), i), asks[i]));
			out.push_back({ build_wff_and<node>(all), steps });
		}
		return out;
	};
	// the outputs at the step just played, and at those before it that are read
	trefs just_played, seen;
	for (const auto* rules : { &older, &by }) for (const auto& rule : *rules) {
		int_t from = 0;
		for (const auto& x : rule) {
			for (tref v : tau::get(x.asks).select_top(is_child<node, tau::io_var>)) {
				if (is_input_stream<node>(v)) continue;
				for (int_t k = 0; k < get_io_var_shift<node>(v) - from; ++k) {
					const tref value = played(v, start - 1 - k);
					if (!value) return r.with_value(std::nullopt);
					const tref is_it = tau::build_bf_eq(
						build_out_var_at_t_minus<node>(get_var_name_node<node>(v),
							static_cast<size_t>(k), tau::get(v).get_ba_type()),
						tau::get(tau::bf, value));
					if (!k) just_played.push_back(is_it);
					seen.push_back(is_it);
				}
			}
			from += static_cast<int_t>(x.steps);
		}
	}
	for (tref x : { one_of(ran, older.size()), one_of(side, by.size()) })
		just_played.push_back(x);
	const auto before = joined(ran, tau::_T(), older),
		after = joined(side, build_wff_and<node>(just_played), by);
	if (!before || !after) return r.with_value(std::nullopt);
	trefs all = seen;
	for (const auto* asks : { &*before, &*after })
		for (const auto& x : *asks) all.push_back(x.asks);
	std::optional<way_pairs> left;
	on_regions<node>(all, r.report(), [&](auto& regions) {
		std::set<size_t> choices;
		for (size_t k = 0; k < regions.step_outputs(); ++k)
			if (const auto& name = regions.name_of_output(k);
				name.starts_with(ran) || name.starts_with(side))
					choices.insert(k);
		revision_rule of(regions, choices, memory.among(regions));
		auto lasting = [&](const std::vector<asked_steps>& asks) {
			typename decltype(of)::steps said;
			for (const auto& x : asks)
				said.emplace_back(regions.said(x.asks), x.steps);
			return of.lasting(said);
		};
		// a way that has no step after the values played is still open: it asks
		// nothing of the step just played
		auto older_steps = lasting(*before);
		if (older_steps.size() > 1 && !--older_steps.front().times)
			older_steps.erase(older_steps.begin());
		older_steps.emplace(older_steps.begin(), regions.top());
		auto now = regions.said(build_wff_and<node>(seen));
		for (const auto& p : of.revised(of.parts(older_steps),
			of.parts(lasting(*after))))
			now = regions.conj(now, p.asks.front().asks);
		left.emplace();
		for (size_t i = 0; i < older.size(); ++i)
			for (size_t j = 0; j < by.size(); ++j)
				if (!regions.empty(regions.conj(now, regions.said(
					build_wff_and<node>(is(ran, older.size(), i),
						is(side, by.size(), j))))))
							left->emplace_back(i, j);
		if (regions.failed) left.reset();
	});
	return r.with_value(std::move(left));
}

/// Which of @p ways a run from step @p start on plays, when all of them leave as much:
/// it goes on with their first answers in the order of choice until these differ, and
/// there, for the first values before and inputs, with the way that has the first one.
/// An answer that meets the first of @p wishes comes before the others, then one that
/// meets the next, and so on. Ways that play alike are left, and those whose answers are sets that this order does
/// not tell apart. The bits of @p memory are no answers.
template <NodeType node>
std::vector<size_t> first_answering(
	std::vector<std::vector<asked_steps>> ways, const int_t start,
	const value_before& played, const trefs& wishes,
	const bits_of_memory& memory, report& rep)
{
	std::vector<size_t> all(ways.size()), left;
	std::iota(all.begin(), all.end(), size_t{ 0 });
	for (tref wish : wishes) ways.push_back({ { wish } });
	const auto rows = side_by_side<node>(ways, start, played, true);
	if (!rows) return all;
	trefs asked;
	for (const auto& [asks, _] : *rows)
		asked.insert(asked.end(), asks.begin(), asks.end());
	on_regions<node>(asked, rep, [&](auto& r) {
		using region = decltype(r.top());
		left = all;
		std::vector<std::vector<region>> first;
		const std::set<size_t> bits = memory.among(r);
		auto without_bits = [&](region x) {
			for (size_t k : bits) x = r.output(x, k, true);
			return x;
		};
		auto answer = [&](region x, const trefs& asks) {
			for (size_t i = all.size(); i < asks.size(); ++i) {
				const region met = r.conj(x, r.said(asks[i]));
				x = r.disj(met, r.minus(x, r.outputs(met, true)));
			}
			return bits.empty() ? r.first_outputs(x) : r.conj(x,
				without_bits(r.first_outputs(without_bits(x))));
		};
		for (const auto& [asks, _] : *rows) {
			first.emplace_back();
			for (size_t i : all)
				first.back().push_back(answer(r.said(asks[i]), asks));
		}
		auto differ = [&](const std::vector<region>& x) {
			region out = r.bottom();
			for (size_t i : left) out = r.disj(out, r.disj(
				r.minus(x[i], x[left[0]]), r.minus(x[left[0]], x[i])));
			return out;
		};
		size_t telling = rows->size();
		while (telling && r.empty(differ(first[telling - 1]))) --telling;
		region before = r.top();
		for (size_t row = 0; row < telling; ++row) {
			// the last ones go on until the values before come round again
			const bool last = row + 1 == rows->size();
			region once = before;
			size_t since = 0, look = 1;
			for (size_t n = (*rows)[row].second; (last || n) && !r.failed; ) {
				r.tick();
				for (region at; !r.empty(at = r.conj(before, differ(first[row]))); )
				{
					at = r.first_met(at);
					region any = r.bottom();
					for (size_t i : left)
						any = r.disj(any, r.conj(at, first[row][i]));
					any = answer(any, (*rows)[row].first);
					if (!std::erase_if(left, [&](size_t i) {
						return r.empty(r.conj(first[row][i], any)); })) return;
				}
				if (left.size() == 1) return;
				before = r.after(r.conj(before, first[row][left[0]]));
				if (n) --n;
				++since;
				if (r.empty(r.minus(before, once)) && r.empty(r.minus(once, before)))
				{
					if (last) return;
					n %= since;
				} else if (since == look) once = before, since = 0, look *= 2;
			}
		}
	});
	return left.empty() ? all : left;
}

/// What stays of rules with several ways, the way the run goes on with first.
template <NodeType node>
struct ways_that_stay {
	std::vector<rules_that_stay<node>> ways;
	/// The way of the update that the first one keeps.
	size_t by = 0;
	/// Whether they are the ways that the older rules had.
	bool as_before = false;
};

/// Whether @p x asks all that @p y asks.
template <NodeType node>
result<bool> asks_all_of(const std::vector<asked_steps>& x,
	const std::vector<asked_steps>& y, const int_t start,
	const bits_of_memory& memory)
{
	result<bool> r;
	TAU_TRY(const auto both, rule_revised_whole<node>(x, y, start, {}, {},
		memory));
	return r.with_value(both && both->as_before);
}

/// What stays when an update with the ways @p by meets rules with the ways @p older,
/// of which the run plays the first. A way that asks all that another one asks adds
/// nothing to it. Where the update asks nothing new of any way, the run goes on with
/// the one it plays. @p wishes are asked at every step of the choice between ways that
/// leave as much. What past operators remember stands as the bits of @p memory, in the
/// ways that stay too. nullopt when it is not decided.
template <NodeType node>
result<std::optional<ways_that_stay<node>>> ways_revised(
	const std::vector<std::vector<asked_steps>>& older,
	const std::vector<std::vector<asked_steps>>& by, const int_t start,
	const value_before& played, const trefs& wishes, const bits_of_memory& memory)
{
	using tau = tree<node>;
	result<std::optional<ways_that_stay<node>>> r;
	way_pairs left{ { 0, 0 } };
	if (older.size() * by.size() > 1) {
		TAU_TRY(auto nearest, nearest_ways<node>(older, by, start, played,
			memory));
		if (!nearest || nearest->empty()) return r.with_value(std::nullopt);
		left = std::move(*nearest);
	}
	struct way {
		rules_that_stay<node> rules;
		std::vector<asked_steps> asks;
		size_t by;
	};
	std::vector<way> ways;
	std::set<size_t> unchanged;
	for (const auto& [i, j] : left) {
		// a side that no program can keep is told as a whole
		TAU_TRY(auto rules, rule_revised_whole<node>(older[i], by[j], start, {},
			{}, memory));
		if (!rules) return r.with_value(std::nullopt);
		trefs bodies;
		for (const auto& x : rules->rules) bodies.push_back(x.body);
		if (!memory.empty()) bodies.push_back(memory.rules);
		auto asks = asked_from<node>(build_wff_and<node>(bodies), start);
		if (!asks) return r.with_value(std::nullopt);
		if (rules->as_before) unchanged.insert(i);
		way one{ std::move(*rules), std::move(*asks), j };
		bool more = true;
		for (size_t k = 0; k < ways.size() && more; ++k) {
			TAU_TRY(const bool said, asks_all_of<node>(one.asks,
				ways[k].asks, start, memory));
			more = !said;
		}
		if (!more) continue;
		for (size_t k = ways.size(); k--; ) {
			TAU_TRY(const bool said, asks_all_of<node>(ways[k].asks,
				one.asks, start, memory));
			if (said) ways.erase(ways.begin() + static_cast<std::ptrdiff_t>(k));
		}
		ways.push_back(std::move(one));
	}
	ways_that_stay<node> out;
	out.as_before = unchanged.size() == older.size() && std::ranges::all_of(ways,
		[](const way& x) { return x.rules.as_before; });
	size_t first = 0;
	if (ways.size() > 1 && !out.as_before) {
		std::vector<std::vector<asked_steps>> open;
		for (const way& x : ways) open.push_back(x.asks);
		const auto same = first_answering<node>(open, start, played, wishes,
			memory, r.report());
		first = *std::ranges::min_element(same, [&](size_t x, size_t y) {
			return tau::subtree_less(ways[x].rules.statement(),
				ways[y].rules.statement()); });
	}
	std::swap(ways[0], ways[first]);
	out.by = ways[0].by;
	for (way& x : ways) out.ways.push_back(std::move(x.rules));
	return r.with_value(std::optional(std::move(out)));
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__REVISION_UNION_H__
