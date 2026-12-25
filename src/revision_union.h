// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Which side of a union an update takes: `{ A } | { B }` is a program of A or one of
// B, chosen before the next input is read.
//
// The choice is one more output, which nothing that runs speaks of: it takes any value
// at the step just played and keeps it from there on, and each side asks something
// where it is chosen. What the update leaves is then told as for any rule
// (revision_rule.h), and it leaves the choices with which the least gives way.

#ifndef __IDNI__TAU__REVISION_UNION_H__
#define __IDNI__TAU__REVISION_UNION_H__

#include <bit>

#include "revision_rule_text.h"

namespace idni::tau_lang {

// Defined in interpreter.tmpl.h.
template <NodeType node>
trefs constants_of(tref fm);

/// A side of a union: whether it is chosen, by the constants the union compiles to,
/// and what it asks.
struct union_side { tref chosen, asks; };

/// The sides of @p fm, those of the constants that are 0 first.
template <NodeType node>
std::vector<union_side> sides_of_union(tref fm) {
	using tau = tree<node>;
	std::vector<union_side> sides, open{ { tau::_T(), fm } };
	while (!open.empty()) {
		const union_side side = open.back();
		open.pop_back();
		const trefs constants = constants_of<node>(side.asks);
		const auto choice = std::ranges::find_if(constants, [](tref c) {
			tref u = tau::get(c).find_top(is_uconst<node>);
			const std::string name = u ? tau::get(u).get_string() : "";
			return is_hidden_choice_constant_name(name)
				&& !is_hidden_prediction_constant_name(name);
		});
		if (choice == constants.end()) {
			sides.push_back(side);
			continue;
		}
		const tref c = *choice;
		const size_t type = tau::get(c).get_ba_type();
		auto with = [&](tref literal, tref value) {
			open.push_back({ build_wff_and<node>(side.chosen, literal),
				rewriter::replace<node>(side.asks,
					subtree_map<node, tref>{ { c, value } }) });
		};
		with(tau::build_bf_neq_0(c), tau::_1(type));
		with(tau::build_bf_eq_0(c), tau::_0(type));
	}
	return sides;
}

/// The sides of an update from step @p start on with which the least gives way of a
/// rule that asks @p older, each given by what it asks. @p played is the value of a
/// stream at a step before @p start, nullptr where the run has none. nullopt when it is
/// not decided.
template <NodeType node>
result<std::optional<std::vector<size_t>>> nearest_sides(
	const std::vector<asked_steps>& older,
	const std::vector<std::vector<asked_steps>>& sides, const int_t start,
	const std::function<tref(tref, int_t)>& played)
{
	using tau = tree<node>;
	result<std::optional<std::vector<size_t>>> r;
	auto reads = [](tref f) { return tau::get(f).select_top(
		is_child<node, tau::io_var>); };
	auto replaced = [](tref f, const subtree_map<node, tref>& by) {
		return by.empty() ? f : rewriter::replace<node>(f, by); };
	bool unknown = false;
	auto value = [&](tref v, int_t step) {
		tref x = played(v, step);
		unknown |= !x;
		return x ? x : v;
	};
	// the number of the side in bits, `back` steps ago
	const auto bits = static_cast<size_t>(std::bit_width(sides.size() - 1));
	const size_t type = get_ba_type_id<node>(bool_carrier_type<node>());
	auto number_is = [&](size_t i, size_t back) {
		trefs all;
		for (size_t b = 0; b < bits; ++b) {
			const std::string name = "_w_side" + std::to_string(b);
			tref x = build_out_var_at_t_minus<node>(name, back, type);
			all.push_back((i >> b) & 1 ? tau::build_bf_neq_0(x)
				: tau::build_bf_eq_0(x));
		}
		return build_wff_and<node>(all);
	};
	// the outputs at the step just played, and how far back an input is read
	subtree_map<node, tref> last_played;
	size_t inputs_back = 0;
	auto look = [&](const std::vector<asked_steps>& asks) {
		for (const auto& x : asks) for (tref v : reads(x.asks)) {
			const int_t back = get_io_var_shift<node>(v);
			if (is_input_stream<node>(v)) inputs_back = std::max(
				inputs_back, static_cast<size_t>(back));
			else if (back) last_played.emplace(build_out_var_at_t<node>(
				get_var_name_node<node>(v), tau::get(v).get_ba_type()),
				value(v, start - 1));
		}
	};
	look(older);
	for (const auto& side : sides) look(side);
	// What all of @p rules ask, the k-th under the k-th of @p when, after a first
	// step that asks @p first. An input that was played stands with its value.
	auto together = [&](tref first, const std::vector<std::vector<asked_steps>>& rules,
		const trefs& when, tref always)
	{
		std::vector<asked_steps> out{ { first, 1 } };
		// per rule, its stage and the steps of it that are over
		std::vector<std::pair<size_t, size_t>> at(rules.size());
		for (size_t n = 0;; ) {
			trefs all{ always };
			size_t steps = n < inputs_back ? 1 : 0;
			for (size_t i = 0; i < rules.size(); ++i) {
				const auto& [asks, times] = rules[i][at[i].first];
				subtree_map<node, tref> known;
				for (tref v : reads(asks)) if (is_input_stream<node>(v))
					if (const int_t back = get_io_var_shift<node>(v);
						back > static_cast<int_t>(n)) known.emplace(v,
							value(v, start + static_cast<int_t>(n) - back));
				all.push_back(tau::build_wff_imply(when[i],
					replaced(asks, known)));
				if (at[i].first + 1 == rules[i].size()) continue;
				const size_t left = times - at[i].second;
				steps = steps ? std::min(steps, left) : left;
			}
			out.push_back({ build_wff_and<node>(all), steps ? steps : 1 });
			if (!steps) return out;
			n += steps;
			for (size_t i = 0; i < rules.size(); ++i) {
				auto& [stage, over] = at[i];
				if (stage + 1 < rules[i].size()
					&& (over += steps) == rules[i][stage].steps)
						++stage, over = 0;
			}
		}
	};
	trefs when, kept, as_played;
	for (size_t i = 0; i < sides.size(); ++i) {
		when.push_back(number_is(i, 0));
		kept.push_back(build_wff_and<node>(when.back(), number_is(i, 1)));
	}
	for (const auto& [v, x] : last_played)
		as_played.push_back(tau::build_bf_eq(v, tau::get(tau::bf, x)));
	const auto by = together(build_wff_and<node>(as_played), sides, when,
		build_wff_or<node>(kept));
	const auto before = together(tau::_T(), { older }, { tau::_T() }, tau::_T());
	if (unknown) return r.with_value(std::nullopt);
	TAU_TRY(const auto left, rule_revised<node>(before, by, start - 1));
	if (!left) return r.with_value(std::nullopt);
	// what is left at the step just played, at the values played there
	trefs asked;
	for (const auto& rule : left->rules) asked.push_back(rule.asks.front().asks);
	const tref now = build_wff_and<node>(asked);
	std::vector<size_t> nearest;
	for (size_t i = 0; i < sides.size(); ++i) {
		subtree_map<node, tref> values;
		for (tref v : reads(now)) {
			const std::string& name = get_var_name<node>(v);
			const tref x = !name.starts_with("_w_side")
				? value(v, start - 1 - get_io_var_shift<node>(v))
				: tau::trim((i >> std::stoul(name.substr(7))) & 1
					? tau::_1(type) : tau::_0(type));
			values.emplace(v, x);
		}
		TAU_TRY(const tref holds, normalize_non_temp<node>(replaced(now, values)));
		if (unknown || !(tau::get(holds).equals_T() || tau::get(holds).equals_F()))
			return r.with_value(std::nullopt);
		if (tau::get(holds).equals_T()) nearest.push_back(i);
	}
	return r.with_value(std::optional(std::move(nearest)));
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__REVISION_UNION_H__
